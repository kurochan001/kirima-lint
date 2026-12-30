# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""End-to-end CLI and report contract tests. No network access required."""
import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

try:
    from jsonschema import Draft202012Validator
except ImportError:
    Draft202012Validator = None

ROOT = Path(__file__).resolve().parents[1]
CASES = ROOT / 'tests/cases'
CLI = Path(os.environ.get('KL_BIN', ROOT / 'build/kirima-lint')).resolve()
WITH_TIDY = os.environ.get('KL_TIDY', '1') == '1'
SCHEMA = json.loads((ROOT / 'schemas/report.schema.json').read_text())
if Draft202012Validator:
    Draft202012Validator.check_schema(SCHEMA)
    VALIDATOR = Draft202012Validator(SCHEMA)


def ids(result):
    return [f['ruleId'] for f in result['findings']]


class CliTestCase(unittest.TestCase):
    def setUp(self):
        working = tempfile.TemporaryDirectory()
        self.addCleanup(working.cleanup)
        self.work = Path(working.name)

    def write(self, body, name='input.sv'):
        f = self.work / name
        f.parent.mkdir(exist_ok=True, parents=True)
        f.write_text(body, encoding='utf-8')
        return name

    def invoke(self, *args):
        return subprocess.run([CLI, *args], cwd=self.work, stdin=subprocess.DEVNULL,
                              capture_output=True, text=True, timeout=15)

    def check(self, code, *args):
        p = self.invoke(*args, '--format', 'json')
        self.assertEqual(p.returncode, code, (p.stdout, p.stderr))
        self.assertEqual(p.stderr, '')
        obj = json.loads(p.stdout)
        if Draft202012Validator:
            VALIDATOR.validate(obj)
        self.assertEqual(obj['schema'], 'kirima-lint.report/1')
        self.assertEqual(obj['exitCode'], code)
        self.assertEqual(obj['complete'], code < 2)
        self.assertEqual(obj['clean'], code < 2 and not obj['findings'])
        self.assertEqual(obj['gate'], ['pass', 'fail', 'incomplete', 'incomplete'][code])
        for scope in ['project', 'external']:
            self.assertEqual(obj['counts'][scope], sum(f['scope'] == scope for f in obj['findings']))
        return obj
