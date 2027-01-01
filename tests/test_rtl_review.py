# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Run the review workflow on a disposable mixed project without UVM or network."""
from copy import deepcopy
import sys
import unittest

from harness import CLI, ROOT, CliTestCase

sys.path.insert(0, str(ROOT / 'tools'))
import rtl_review as review


class ReviewTest(CliTestCase):
    def setUp(self):
        super().setUp()
        self.write('''module rack(input logic [7:0] flags, input logic [1:0] i,
            output logic y, bit_out);
  always_comb if (~flags) y = 1; else y = 0;
  assign bit_out = flags[i];
endmodule
''', 'rtl/rack.sv')
        self.cfg = self.write('''version = 1
profile = "mixed"
rtlDirs = ["rtl"]
top = "rack"
optionalChecks = ["KL-RTL-011"]
sources = ["rtl/rack.sv"]
''', 'lint.toml')
        self.before = self.check(1, '--config', self.cfg)

    def measure(self, cli, root, extra):
        self.assertEqual((cli, root), (CLI, self.work))
        report = self.check(1, '--config', self.cfg, *extra)
        if review.PROBE in extra:
            self.bound = report
            self.source = (root / review.PROBE).read_bytes()
        return report, 0, 0

    def run_review(self):
        return review.review(CLI, self.work, self.before, self.measure)

    def test_project_and_probe_are_separate(self):
        result = self.run_review()
        self.assertFalse((self.work / review.PROBE).exists())
        project, probe = result['comparison'], result['probe']
        self.assertEqual(project['before']['findings'], 1)
        self.assertEqual(project['after']['findings'], 2)
        self.assertEqual(set(project['byRule']), set(review.RULES))
        self.assertEqual([(c['ruleId'], c['delta']) for c in project['changedSites']],
                         [('KL-RTL-028', 1), ('KL-RTL-030', 1), ('slang/int-bool-conv', -1)])
        for rule, row in project['byRule'].items():
            count = int(rule in ('KL-RTL-028', 'KL-RTL-030'))
            self.assertEqual(row, dict(before=0, after=count, added=count, removed=0))
        self.assertEqual(probe['untested'], [])
        self.assertEqual(probe['totals'], dict(actionable=18, intentional=4, missed=0,
                                               quietControl=16, controlHit=0, quietIntentional=0))
        self.assertEqual(set(probe['byRule']), set(review.RULES))
        for rule, row in probe['byRule'].items():
            with self.subTest(rule=rule):
                self.assertEqual(len(row['actionable']), 2 if rule[-3:] in ('017', '020') else 1)
                self.assertEqual(len(row['quietControl']), 1)
                self.assertEqual(len(row['intentional']), int(rule[-3:] in ('017', '018', '026', '030')))
                self.assertEqual(row['missed'], [])
                self.assertEqual(row['controlHit'], [])
                self.assertEqual(row['quietIntentional'], [])
        self.assertEqual(self.before, self.check(1, '--config', self.cfg))

    def test_comparison_requires_same_inputs_and_only_requested_checks(self):
        enabled = self.measure(CLI, self.work, review.OPTIONS)[0]
        for field in ('inputs', 'setupFiles', 'tool', 'profile'):
            bad = deepcopy(enabled)
            bad[field] = None
            with self.assertRaisesRegex(ValueError, field):
                review.compare(self.before, bad)
        for field, value in [('top', 'other'), ('optionalChecks', list(review.RULES))]:
            bad = deepcopy(enabled)
            bad['configuration'][field] = value
            with self.assertRaisesRegex(ValueError, 'only the 16'):
                review.compare(self.before, bad)
        enabled['complete'] = False
        with self.assertRaisesRegex(ValueError, 'incomplete'):
            review.compare(self.before, enabled)

    def test_site_moves_and_duplicates_do_not_cancel(self):
        enabled = self.measure(CLI, self.work, review.OPTIONS)[0]
        enabled['findings'] = deepcopy(self.before['findings'])
        enabled['findings'][0]['location']['column'] += 1
        changes = review.compare(self.before, enabled)['changedSites']
        self.assertCountEqual([item['delta'] for item in changes], [-1, 1])
        enabled['findings'] = self.before['findings'] * 2
        change, = review.compare(self.before, enabled)['changedSites']
        self.assertEqual(change['delta'], 1)

    def test_matching_requires_exact_token_instance_and_source(self):
        self.run_review()
        hit = next(f for f in self.bound['findings'] if f['ruleId'] == 'KL-RTL-017')
        for change in ('wrong token', 'wrong instance', 'duplicate', 'wrong severity'):
            with self.subTest(change=change):
                bad = deepcopy(self.bound)
                f = bad['findings'][self.bound['findings'].index(hit)]
                if change == 'wrong token':
                    f['location']['endColumn'] += 1
                elif change == 'wrong instance':
                    f['instances'] = ['rack.kl_review_impostor']
                elif change == 'wrong severity':
                    f['severity'] = 'warning'
                else:
                    bad['findings'].append(f)
                with self.assertRaisesRegex(ValueError, 'unexpected'):
                    review.score(bad, self.source, 'rack.kl_review_i')
        with self.assertRaisesRegex(ValueError, 'changed'):
            review.score(self.bound, self.source + b' ', 'rack.kl_review_i')
        for line in (b'x = x; // review 021 action x', b'x; // review 015 maybe x',
                     b'x; // review 999 action x', b'x; // review 016 action y'):
            with self.assertRaises(ValueError):
                review.labels(line)

    def test_no_positive_case_is_untested_not_a_miss(self):
        self.run_review()
        source = self.source.replace(b'review 015 action', b'review 015 control')
        entry, = [i for i in self.bound['inputs'] if i['path'] == review.PROBE]
        entry['sha256'] = review.sha256(source)
        result = review.score(self.bound, source, 'rack.kl_review_i')
        self.assertEqual(result['untested'], ['KL-RTL-015'])
        self.assertEqual(result['totals']['controlHit'], 1)
        self.assertEqual(result['totals']['missed'], 0)

    def test_probe_cleanup_and_collisions(self):
        def fail_on_probe(cli, root, extra):
            if review.PROBE in extra:
                raise ValueError('failed measurement')
            return self.measure(cli, root, extra)
        with self.assertRaisesRegex(ValueError, 'failed measurement'):
            review.review(CLI, self.work, self.before, fail_on_probe)
        path = self.work / review.PROBE
        self.assertFalse(path.exists())
        path.write_text('original')
        with self.assertRaises(FileExistsError):
            self.run_review()
        self.assertEqual(path.read_text(), 'original')


if __name__ == '__main__':
    unittest.main()
