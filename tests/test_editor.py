# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Producer side of the P1 editor contract. Always inspect the original bytes."""
import hashlib
import json
import unittest
from harness import ROOT, CliTestCase, ids

SAMPLES = ROOT / 'tests/editor'


def digest(data):
    return hashlib.sha256(data).hexdigest()


def config_digest(r):
    settings = {name: r[name] for name in ['tool', 'profile', 'configuration']}
    return digest(json.dumps(settings, sort_keys=True, ensure_ascii=False,
                             separators=(',', ':')).encode())


def span(raw, loc):
    lines = raw.splitlines(keepends=True)
    def at(line, col):
        return sum(map(len, lines[:line - 1])) + col - 1
    return raw[at(loc['line'], loc['column']):at(loc['endLine'], loc['endColumn'])].decode()


class EditorTest(CliTestCase):
    def test_navigation_inside_macro_arguments(self):
        src = ('`define SAY(x) $display(x)\n`define MSG(y) `SAY(y)\n'
               'module m(input bit sel); initial `MSG($sformatf("🤖 %s %s",\n'
               ' sel ? "YES" : "NO", sel ? "x" : "yz")); endmodule')
        report = self.check(0, '--profile', 'tb', self.write(src))
        self.assertEqual(ids(report), ['KL-TB-003', 'KL-TB-003'])
        links = []
        for finding in report['findings']:
            self.assertEqual(finding['location']['unmappedReason'], 'macro')
            op, spec = finding['relatedLocations']
            self.assertEqual(span(src.encode(), op), '?')
            self.assertEqual(span(src.encode(), spec), '%s')
            self.assertEqual((op['line'], spec['line']), (4, 3))
            links.append((op['column'], spec['column']))
        self.assertLess(links[0][0], links[1][0])
        self.assertLess(links[0][1], links[1][1])
        for macro in ['`define F(fmt,x) $display("%s",x)',
                      '`define F(fmt,x) $display(`"fmt`",x)']:
            body = macro + '\nmodule m(input bit sel); initial `F(%s, sel ? "YES" : "NO"); endmodule'
            f, = self.check(0, '--profile', 'tb', self.write(body))['findings']
            op, spec = f['relatedLocations']
            self.assertEqual(span(body.encode(), op), '?')
            self.assertEqual(spec['unmappedReason'], 'macro')

    def test_macro_argument_range_is_not_an_edit(self):
        src = ('`define PASS(x) x\nmodule m; logic a,b; '
               'initial `PASS(if (a != b) $error;) endmodule')
        f, = self.check(1, '--profile', 'tb', self.write(src))['findings']
        self.assertEqual(f['location']['unmappedReason'], 'macro')
        self.assertNotIn('remedies', f)
        self.assertEqual(span(src.encode(), f['relatedLocations'][0]), '!=')

    def test_display_argument_and_specifier_ranges(self):
        source = ('module m(input bit sel); int a[int]; string s; '
                  'initial s = $sformatf(FMT, sel ? "YES" : "NO", (a.exists(1))); endmodule')
        for first, second in [('%s', '%b'), ('%S', '%B'), (r'\x25s', r'%\142'),
                              (r'\045\x73', r'\x25\142'), ('%\\\r\ns', '%\\\r\nb')]:
            with self.subTest(first=first, second=second):
                fmt = f'("正常🎲 %m %% {first} {second}")'
                raw = source.replace('FMT', fmt).encode()
                (self.work / 'input.sv').write_bytes(raw)
                r = self.check(0, '--profile', 'tb', 'input.sv')
                self.assertEqual(ids(r), ['KL-TB-003', 'KL-TB-002'])
                for f, expr, spec in zip(r['findings'], ['?', 'a.exists(1)'], [first, second]):
                    self.assertEqual(span(raw, f['location']), expr)
                    link, = f['relatedLocations']
                    self.assertEqual(span(raw, link), spec)
        macro = '`define FMT "%s %b"\n' + source.replace('FMT', '`FMT')
        report = self.check(0, '--profile', 'tb', self.write(macro))
        self.assertEqual(ids(report), ['KL-TB-003', 'KL-TB-002'])
        for f in report['findings']:
            link, = f['relatedLocations']
            self.assertEqual(link['unmappedReason'], 'macro')
            self.assertNotIn('endColumn', link)

    def test_std_randomize_with_constraint(self):
        call = 'std::randomize(\r\n    v)'
        code = ('\ufeffmodule m; bit v; initial /* 🎲 */ assert (' + call +
                ' with { v == 0; }); endmodule')
        (self.work / 'input.sv').write_bytes(code.encode())
        f, = self.check(1, '--profile', 'tb', 'input.sv')['findings']
        self.assertEqual(f['ruleId'], 'KL-RAND-001')
        self.assertEqual(span(code.encode(), f['location']), call)
        macro = '`define RND(v) std::randomize(v)\n' + code.lstrip('\ufeff').replace(call, '`RND(v)')
        f, = self.check(1, '--profile', 'tb', self.write(macro))['findings']
        self.assertEqual(f['location']['unmappedReason'], 'macro')
        self.assertNotIn('endColumn', f['location'])

    def test_shared_cases(self):
        for profile, name, rule, expression in [
                ('tb', 'tb/check.sv', 'KL-TB-001', 'got != exp'),
                ('rtl', 'rtl/shift.sv', 'KL-RTL-001', 'sample[7:0]')]:
            path = self.write((SAMPLES / name).read_text(), name)
            raw = (self.work / name).read_bytes()
            for lang in ['ja', 'en']:
                r = self.check(1, '--profile', profile, '--lang', lang, path)
                self.assertEqual(ids(r), [rule])
                self.assertEqual(r['configSha256'], config_digest(r))
                self.assertEqual(r['inputs'], [dict(path=name, sha256=digest(raw))])
                f, = r['findings']
                self.assertEqual(span(raw, f['location']), expression)
                self.assertIn('example', f['evidence'])
                self.assertTrue(f['summary'])
                if profile == 'tb':
                    self.assertEqual(f['location'], dict(path=name, line=3, column=9,
                                                         endLine=3, endColumn=19))
                    self.assertEqual(digest(raw), '6de8102efe7e6f506e4dce370bd6e0b53de7f6a834a69d3c131c0d88106f049f')
                else:
                    self.assertIn('sample', [span(raw, loc) for loc in f['relatedLocations']])

    def test_literal_and_related_ranges(self):
        template = "module m(input logic [7:0] x, output logic y); assign y = x >= VALUE; endmodule"
        for literal in ["7'd4", "7'h0_4", "7 'd 4"]:
            with self.subTest(literal=literal):
                body = template.replace('VALUE', literal)
                r = self.check(0, '--check', 'KL-RTL-011', self.write(body))
                f, = r['findings']
                self.assertEqual(span(body.encode(), f['location']), literal)
        body = "module m; logic [3:0] x; initial if (4'b1?01 ==? x) $display; endmodule"
        r = self.check(0, '--profile', 'tb', '--check', 'KL-TB-007', self.write(body))
        f, = r['findings']
        self.assertEqual(span(body.encode(), f['relatedLocations'][0]), "4'b1?01")

    def test_history_call(self):
        expression = '$past(b, 2)'
        body = ('module m(input logic clk,a,b); '
                'assert property (@(posedge clk) a == ' + expression + '); endmodule')
        f, = self.check(0, '--profile', 'tb', '--check', 'KL-SVA-001',
                        self.write(body))['findings']
        self.assertEqual(span(body.encode(), f['location']), expression)

    def test_bytes_and_multiline(self):
        for bom in ['', '\ufeff']:
            for newline in ['\n', '\r\n']:
                for middle in [' ', newline+'\t']:
                    prefix = bom+'module m; logic a,b; initial /* 注意 🐈 */ if ('
                    expr = 'a !='+middle+'b'
                    raw = (prefix+expr+') $error; endmodule'+newline).encode()
                    (self.work/'input.sv').write_bytes(raw)
                    r = self.check(1, '--profile', 'tb', 'input.sv')
                    f, = r['findings']
                    self.assertEqual(f['location']['column'], len(prefix.encode())+1)
                    self.assertEqual(span(raw, f['location']), expr)
                    self.assertEqual(r['inputs'][0]['sha256'], digest(raw))

    def test_include_and_config(self):
        src = self.write('`include "defs.svh"\nmodule top; endmodule\n')
        header = self.write('// テスト\n', 'lib/defs.svh')
        args = ('-Ilib', '--top', 'top', '-DMSG="あ"', src)
        r = self.check(0, *args)
        self.assertEqual(r['inputs'], [
            dict(path=src, sha256=digest((self.work/src).read_bytes()),
                 includes=[dict(name='defs.svh', path=header)]),
            dict(path=header, sha256=digest((self.work/header).read_bytes()))])
        self.assertEqual(r['configSha256'], config_digest(r))
        self.write('// changed\n', header)
        changed = self.check(0, *args, '--lang', 'ja')
        self.assertNotEqual(changed['inputs'], r['inputs'])
        self.assertEqual(changed['configSha256'], r['configSha256'])
        altered = self.check(0, *args, '-DOTHER=1')
        self.assertNotEqual(altered['configSha256'], r['configSha256'])

    def test_policy_identity_is_separate_from_fingerprints(self):
        name = self.write((SAMPLES / 'rtl/shift.sv').read_text())
        raw = self.invoke('--format', 'baseline', name).stdout
        base = self.write(raw, 'base.json')
        plain = self.check(1, name)
        r = self.check(0, name, '--baseline', base)
        self.assertEqual(r['configuration']['policyFiles']['baseline'],
                         dict(path=base, sha256=digest(raw.encode())))
        self.assertEqual(r['configSha256'], config_digest(r))
        self.assertNotEqual(plain['configSha256'], r['configSha256'])
        self.write(raw + '\n', base)
        changed = self.check(0, name, '--baseline', base)
        self.assertNotEqual(changed['configSha256'], r['configSha256'])
        self.assertEqual(changed['findings'], r['findings'])
        self.assertEqual(r['findings'][0]['status'], 'known-debt')

    def test_physical_paths_and_macros(self):
        s = ('`line 500 "not_the_source.sv" 0\n'
             '`define CHECK(x,y) if (x != y) $error;\n'
             'module m; logic a,b; initial `CHECK(a,b) endmodule\n')
        path = self.write(s)
        f, = self.check(1, '--profile', 'tb', path)['findings']
        self.assertEqual(f['location']['path'], path)
        self.assertEqual(f['location']['line'], 3)
        self.assertNotIn('endColumn', f['location'])
        self.assertEqual(f['location']['unmappedReason'], 'macro')
        self.assertEqual(f['relatedLocations'][0]['line'], 2)


if __name__ == '__main__':
    unittest.main()
