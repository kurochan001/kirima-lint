# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import unittest

from harness import CASES, CliTestCase, ids
from test_saved import selection, verify


MIXED = ('--profile', 'mixed')
BOTH = (*MIXED, '--rtl-dir', 'rtl', '--tb-dir', 'tb')


def roles(report):
    return {item['path']: item['role'] for item in report['inputs']}


class MixedTest(CliTestCase):
    def test_classification(self):
        sources = [
            self.write((CASES / 'shift.sv').read_text(), 'rtl/shift.sv'),
            self.write((CASES / 'compare.sv').read_text(), 'tb/check.sv')]
        basic = self.check(1, *MIXED, *sources)
        self.assertEqual(ids(basic), ['slang/unsigned-arith-shift'])
        self.assertEqual(set(roles(basic).values()), {'unclassified'})
        self.assertEqual(basic['checks']['rules'], 'disabled')
        verify(basic, selection(basic), self.work)
        r = self.check(1, *BOTH, *sources)
        self.assertEqual(ids(r), ['KL-RTL-001', 'KL-TB-001'])
        self.assertEqual([f['role'] for f in r['findings']], ['rtl', 'tb'])
        self.assertEqual(r['checks']['rules'], 'complete')
        self.assertEqual(r['configuration']['roleDirs'], {'rtl': 'rtl', 'tb': 'tb'})
        verify(r, selection(r), self.work)
        swapped = self.check(1, *MIXED, '--rtl-dir', 'tb', '--tb-dir', 'rtl', *sources)
        self.assertEqual(ids(swapped), ['slang/unsigned-arith-shift'])
        self.assertNotEqual(swapped['configSha256'], r['configSha256'])
        self.assertRaises(ValueError, verify, swapped, selection(r), self.work)

    def test_directory_boundaries(self):
        sources = []
        expected = {'tb': 'tb', 'tb/sub': 'shared', 'tb/sub/rtl': 'rtl',
                    'tb/vendor': 'external', 'tb2': 'unclassified'}
        for n, directory in enumerate(expected):
            src = f'module m{n}; logic a,b; initial if (a != b) $fatal; endmodule'
            sources.append(self.write(src, f'{directory}/m.sv'))
        args = (*MIXED, '--tb-dir', 'tb', '--external-dir', 'tb/vendor',
                '--rtl-dir', 'tb/sub/rtl', '--shared-dir', 'tb/sub', *sources)
        r = self.check(1, *args)
        self.assertEqual(roles(r), {f'{p}/m.sv': role for p, role in expected.items()})
        self.assertEqual(ids(r), ['KL-TB-001'])
        self.assertEqual(r['findings'][0]['location']['path'], 'tb/m.sv')
        self.assertIn('Unclassified (common checks only): tb2/m.sv', self.invoke(*args).stdout)

    def test_headers_and_macro_calls(self):
        head = self.write('`define CHECK(a,b) if (a != b) $error;\n'
                          'task automatic other(input logic x,y); if (x != y) $error; endtask\n',
                          'shared/common.svh')
        s = self.write('module t;\n`include "common.svh"\n'
                       'logic a,b; initial `CHECK(a,b) endmodule', 'tb/test.sv')
        r = self.check(1, *MIXED, '--tb-dir', '.', '--shared-dir', 'shared', '-Ishared', s)
        self.assertEqual(roles(r), {s: 'tb', head: 'shared'})
        f, = r['findings']
        self.assertEqual(f['role'], 'tb')
        self.assertEqual(f['location']['path'], s)
        self.assertEqual(f['relatedLocations'][0]['path'], head)
        self.assertNotIn('remedies', f)

    def test_synthesis_and_optional(self):
        body = ("module NAME(input logic [7:0] a,b, output logic y); "
                "assign y = a+b >= 7'd5; initial #1 $display; endmodule")
        src = [self.write(body.replace('NAME', x), f'{x}/m.sv') for x in ('rtl', 'tb')]
        src.append(self.write((CASES / 'cross.sv').read_text(), 'tb/cross.sv'))
        args = (*BOTH, '--check', 'KL-RTL-011', '--check', 'KL-COV-001',
                '--synthesis', 'portable', *src)
        r = self.check(1, *args)
        self.assertCountEqual(ids(r), ['KL-RTL-011', 'KL-SYNTH-001', 'KL-COV-001'])
        for f in r['findings']:
            self.assertEqual(f['role'], 'tb' if f['ruleId'] == 'KL-COV-001' else 'rtl')

    def test_retargeted_profile_directories(self):
        sources = [self.write('module a; endmodule\n', 'a/check.sv'),
                   self.write((CASES / 'compare.sv').read_text(), 'b/check.sv')]
        selected = self.work / 'selected'
        for old, new, flags in [('a', 'b', ('--tb-dir', 'selected/')),
                                ('b', 'a', ('--tb-dir', '.', '--external-dir', 'selected'))]:
            with self.subTest(flags=flags):
                selected.symlink_to(old, target_is_directory=True)
                args = (*MIXED, *flags, *sources)
                good = self.check(0, *args)
                self.assertEqual(good['configuration']['directoryAliases'], {'selected': old})
                verify(good, selection(good), self.work)
                selected.unlink()
                selected.symlink_to(new, target_is_directory=True)
                with self.assertRaisesRegex(ValueError, 'directory alias changed'):
                    verify(good, selection(good), self.work)
                fresh = self.check(1, *args)
                self.assertEqual(ids(fresh), ['KL-TB-001'])
                self.assertNotEqual(fresh['configSha256'], good['configSha256'])
                verify(fresh, selection(fresh), self.work)
                selected.unlink()

    def test_check_reported_scope(self):
        src = self.write((CASES / 'shift.sv').read_text(), 'rtl/core/a.sv')
        r = self.check(1, *MIXED, '--tb-dir', '.', '--rtl-dir', 'rtl',
                       '--external-dir', 'rtl/core', src,
                       self.write('module t; endmodule\n', 't.sv'),
                       self.write('module r; endmodule\n', 'rtl/r.sv'))
        verify(r, selection(r), self.work)
        f, = r['findings']
        self.assertEqual(f['scope'], 'external')
        f['scope'] = 'project'
        r['counts'] = {'project': 1, 'external': 0}
        with self.assertRaisesRegex(ValueError, 'finding scope'):
            verify(r, selection(r), self.work)

    def test_partial_output_driver_roles(self):
        entries = ('rtl', 'tb', 'shared', 'vendor', 'other')
        flags = (*BOTH, '--shared-dir', 'shared', '--external-dir', 'vendor')
        source = 'module m_{}(input logic a, output logic [1:0] q); {} endmodule\n'
        paths = [self.write(source.format(d, 'assign q[0] = a;'), d + '/m.sv') for d in entries]
        self.assertTrue(self.check(0, *MIXED, *paths)['clean'])
        r = self.check(1, *flags, *paths)
        self.assertEqual(ids(r), ['slang/partially-undriven-port'])
        f, = r['findings']
        self.assertEqual(f['location']['path'], 'rtl/m.sv')
        self.assertEqual(f['role'], 'rtl')
        self.assertIn('[1]', f['message'])
        for d in entries:
            self.write(source.format(d, ''), d + '/m.sv')
        undriven = self.check(1, *flags, *paths)
        self.assertEqual(ids(undriven), ['slang/undriven-port'] * len(entries))
        self.assertEqual(undriven['counts'], dict(project=4, external=1))

    def test_generate_drives_one_instance(self):
        dut = self.write('''module maybe_driven #(parameter bit DRIVE = 1)(input logic a, output logic q);
  if (DRIVE) begin : gen_drive
    assign q = a;
  end
endmodule
''', 'rtl/dut.sv')
        top = self.write('''module top(input logic a, output logic x,y);
  maybe_driven #(.DRIVE(1)) present(.a, .q(x));
  maybe_driven #(.DRIVE(0)) absent(.a, .q(y));
endmodule
''', 'tb/top.sv')
        for args in [('--profile', 'rtl'), BOTH]:
            with self.subTest(args=args):
                r = self.check(1, *args, dut, top)
                self.assertEqual(ids(r), ['slang/undriven-port-instance'])
                f, = r['findings']
                self.assertEqual(f['location']['path'], dut)
                self.assertEqual(f['instances'], ['top.absent'])
        self.assertTrue(self.check(0, *MIXED, '--rtl-dir', 'tb', '--tb-dir', 'rtl', dut, top)['clean'])

    def test_errors_stay_visible(self):
        s = self.write('module m; no_such dut(); endmodule', 'vendor/m.sv')
        broken = self.check(2, *MIXED, '--external-dir', 'vendor', '--rtl-dir', '.', s)
        self.assertEqual(broken['gate'], 'incomplete')
        self.assertTrue(any(f.get('role') == 'external' and f['severity'] == 'error'
                            for f in broken['findings']))
        self.write('module m; endmodule', s)
        for args in [
                ('--tb-dir', 'vendor'), (*MIXED, '--shared-dir', 'missing'),
                (*MIXED, '--tb-dir', 'vendor', '--rtl-dir', './vendor'),
                (*MIXED, '--external-dir', 'vendor', '--rtl-dir', '.'),
                (*MIXED, '--tb-dir', '.', '--check', 'KL-RTL-011'),
                (*MIXED, '--rtl-dir', '.', '--check', 'KL-COV-001')]:
            with self.subTest(args=args):
                self.check(2, *args, s)


if __name__ == '__main__':
    unittest.main()
