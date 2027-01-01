# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Compare one optional check with the default findings for the same source."""
from harness import CliTestCase


class SemanticsCase(CliTestCase):
    profile = 'tb'

    def lint(self, source, rule, count=0, *args):
        args = ('--profile', self.profile, *args, self.write(source))
        code = self.invoke(*args).returncode
        self.assertLess(code, 2, self.invoke(*args).stdout)
        before = self.check(code, *args)['findings']
        findings = self.check(code, '--check', rule, *args)['findings']
        added = [f for f in findings if f['ruleId'] == rule]
        # The fingerprint also depends on the selected checks.
        for item in before + findings:
            item.pop('fingerprint')
        self.assertEqual([f for f in findings if f['ruleId'] != rule], before)
        self.assertEqual(len(added), count, [f['location'] for f in added])
        for item in added:
            self.assertEqual(item['severity'], 'advice')
        return source.encode(), added

    def related(self, source, item):
        """The source text from each related location to the end of its line."""
        lines = source.decode().splitlines()
        return [lines[r['line'] - 1][r['column'] - 1:] for r in item['relatedLocations']]
