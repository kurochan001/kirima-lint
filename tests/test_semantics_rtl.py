# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Streaming concatenations assigned to wider targets."""
import unittest

from semantics_case import SemanticsCase
from test_editor import span

STREAM = 'KL-RTL-063'


class SemanticsRtlTest(SemanticsCase):
    profile = 'rtl'

    def stream(self, body, count=0):
        return self.lint(f'''module m(input logic [7:0] data, input logic [31:0] wide,
         output logic [31:0] word, output logic [7:0] narrow);
  {body}
endmodule''', STREAM, count)

    def test_padded_stream(self):
        for text, where in (('{<<{data}}', 'assign word = {};'), ('{>>{data}}', 'assign word = {};'),
                            ('{<<4{data}}', 'always_comb word = {};'),
                            ('{<<{data}}', "assign word = 32'({});")):
            with self.subTest(text=text):
                source, (item,) = self.stream(where.replace('{}', text), 1)
                self.assertEqual(item['evidence'],
                                 {'streamWidth': 8, 'targetWidth': 32, 'zeroBits': 24})
                self.assertEqual(span(source, item['location']), text)

    def test_matching_or_unpacked_stream(self):
        for body in ('assign narrow = {<<{data}};', 'assign word = {<<8{wide}};',
                     'logic [7:0] r; assign r = {<<{data}}; assign word = r;',
                     'assign word = {24\'b0, data};',
                     'logic [3:0] a, b; always_comb {>>{a, b}} = data;',
                     'assign word = {<<8{data, data, data, data}};'):
            with self.subTest(body=body):
                self.stream(body)

    def test_dynamic_stream_and_target(self):
        self.stream('''byte q[$]; int v;
  initial begin
    v = {>>{q}};
    q = {<<8{wide}};
  end''')


if __name__ == '__main__':
    unittest.main()
