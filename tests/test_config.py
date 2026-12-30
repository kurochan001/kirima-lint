# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
import unittest

from harness import CliTestCase, ids
from test_editor import SAMPLES, digest
from test_saved import selection, verify


class ConfigTest(CliTestCase):
    def test_duplicate_and_unused_parameters(self):
        self.write('module top #(parameter int W=4)(); endmodule')
        body = 'version = 1\nparameters = ["W=4"]\nsources = ["input.sv"]\n'
        config = self.write(body, 'lint.toml')
        self.check(0, '--config', config)
        flags = self.write('-GW=8\n', 'args.f')
        for args in [('--config', config, '-GW=8'), ('-GW=8', '--config', config),
                     ('--config', config, '-f', flags)]:
            with self.subTest(args=args):
                self.assertEqual(ids(self.check(2, *args)), ['KL-INPUT'])
        self.write(body.replace('W=4', 'WIDTH=4'), config)
        self.assertEqual(ids(self.check(2, '--config', config)), ['KL-ELAB'])

    def test_same_settings(self):
        config = self.write((SAMPLES / 'lint.toml').read_text(), 'design/lint.toml')
        rtl = self.write((SAMPLES / 'rtl/shift.sv').read_text(), 'design/rtl/shift.sv')
        tb = self.write((SAMPLES / 'tb/check.sv').read_text(), 'design/tb/check.sv')
        project = self.check(1, '--config', config)
        explicit = self.check(1, '--profile', 'mixed', '--rtl-dir', 'design/rtl',
                              '--tb-dir', 'design/tb', rtl, tb)
        selected = selection(project)
        with self.assertRaises(ValueError):
            verify(project, selected, self.work)
        selected['setupFiles'] = project['setupFiles']
        verify(project, selected, self.work)
        self.assertEqual(project.pop('setupFiles'), [
            dict(path=config, sha256=digest((self.work / config).read_bytes()))])
        self.assertEqual(project, explicit)

    def test_nested_lists_and_setup_change(self):
        cfg = '''version = 1
profile = "rtl"
standard = "1800-2017"
singleUnit = true
timescale = "1ns/1ps"
includeDirs = ["headers"]
defines = ["N=8"]
parameters = ["SIZE=4"]
fileLists = ["files/all.f"]
sources = ["top.sv"]
top = "top"
optionalChecks = ["KL-RTL-011"]
'''
        project = self.write(cfg, 'project/lint.toml')
        outer = self.write('-f inner.f\n', 'project/files/all.f')
        inner = self.write('"lib unit.sv"\n', 'project/files/inner.f')
        lib = self.write('module m; endmodule\n', 'project/files/lib unit.sv')
        self.write('`define VALID\n', 'project/headers/defs.svh')
        top = self.write('`include "defs.svh"\n`ifdef VALID\n'
                         'module top #(parameter int SIZE=1); m u(); endmodule\n`endif',
                         'project/top.sv')
        r = self.check(0, '--config', project)
        self.assertEqual(r['configuration']['sources'], [lib, top])
        self.assertEqual([entry['path'] for entry in r['setupFiles']], sorted([project, inner, outer]))
        cli = self.check(0, '--top', 'top', '--std', '1800-2017', '--single-unit',
                         '--timescale', '1ns/1ps', '-Iproject/headers', '-DN=8',
                         '-GSIZE=4', '--check', 'KL-RTL-011', lib, top)
        self.assertEqual(r['configSha256'], cli['configSha256'])
        selected = dict(selection(r), setupFiles=r['setupFiles'])
        verify(r, selected, self.work)
        self.write('# new comment\n"lib unit.sv"\n', inner)
        self.assertRaises(ValueError, verify, r, selected, self.work)
        changed = self.check(0, '--config', project)
        self.assertEqual(changed['configSha256'], r['configSha256'])
        self.assertNotEqual(changed['setupFiles'], r['setupFiles'])
        self.write(cfg.replace('SIZE=4', 'SIZE=3'), project)
        updated = self.check(0, '--config', project)
        self.assertNotEqual(updated['configSha256'], r['configSha256'])

    def test_overrides_and_positional_names(self):
        self.write((SAMPLES / 'tb/check.sv').read_text(), 'project/--help')
        cfg = self.write('version = 1\nprofile = "rtl"\nsources = ["--help"]\n', 'project/lint.toml')
        self.check(0, '--config', cfg)
        for flags in [('--profile', 'tb', '--config', cfg), ('--config', cfg, '--profile', 'tb')]:
            self.assertEqual(ids(self.check(1, *flags)), ['KL-TB-001'])
        self.write('module literal; endmodule', '--config')
        p = self.invoke('--', '--config')
        self.assertEqual(p.returncode, 0, p)

    def test_unknown_or_invalid_settings(self):
        self.write('module m; endmodule')
        for bad in ['version = 2', 'version = true', 'version = "1"', 'version = 1.0',
                    'version = 1\nversion = 1', 'version = 1\nfileList = "design.f"',
                    'version = 1\nsources = "input.sv"', 'version = 1\nsingleUnit = 0',
                    'version = 1\ndefines = [3]', 'version = 1\nsources = ["" ]',
                    'version = 1\nwaivers = "foreign.json"', 'version = 1\nformat = "text"',
                    'version = 1\nconfig = "input.toml"', 'version = 1\ntop = "--help"',
                    'version = 1\ntop = "\\u0000"', 'version = 1\nbroken = [']:
            with self.subTest(bad=bad):
                f = self.write(bad, 'input.toml')
                r = self.check(2, '--config', f, 'input.sv')
                self.assertEqual(ids(r), ['KL-INPUT'])
        self.check(2, '--config', 'missing.toml')
        self.check(2, '--config', self.write('version = 1', 'input.toml'),
                   '--config', 'input.toml', 'input.sv')
        self.check(2, '-f', self.write('--config input.toml', 'files.f'))
        self.check(2, '-f', self.write('input.sv\x00extra', 'files.f'))


if __name__ == '__main__':
    unittest.main()
