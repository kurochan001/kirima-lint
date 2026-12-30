# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Generate small RTL, comparison and constrained randomization fixtures."""
from itertools import product


def configurations(full):
    if full:
        return product((1, 2, 8, 17, 65), ('ja', 'en'), (True, False), ('\n', '\r\n', '\r'),
                       ('plain', 'macro', 'header', 'control'))
    return [(1, 'en', False, '\n', 'plain'), (17, 'ja', True, '\r\n', 'macro'),
            (65, 'ja', True, '\r', 'header'), (8, 'en', False, '\r\n', 'control')]


def examples(width, lang, bom, newline, variant):
    macro = variant == 'macro'
    control = variant == 'control'
    prefix = '`define IN(x) x\n`define OUT(x) `IN(x)\n' if macro else ''
    comment = '/* 試験 🎯 */\t'

    def wrap(expr):
        return f'`OUT({expr})' if macro else expr

    def case(profile, body, rules):
        source = prefix + 'module top #(parameter int W=3)' + body + 'endmodule\n'
        raw = (('\ufeff' if bom else '') + source.replace('\n', newline)).encode()
        args = ('--profile', profile, '--top', 'top', f'-GW={width}', '--lang', lang)
        return args, raw, rules

    shift = wrap('x[W-1:0] ' + ('>>' if control else '>>>') + ' 1')
    rules = [] if control else ['KL-RTL-001']
    if width == 1:
        rules.append('slang/shift-count-overflow')
    yield case('rtl', '(input logic signed [2*W-1:0] x, output logic [W-1:0] out);\n'
               f' assign out = {comment}{shift};\n', rules)

    cmp = wrap('got !== exp' if control else 'got !=\n\t exp')
    yield case('tb', ';\n task automatic check(input logic [W-1:0] got,exp);\n'
               f' {comment}if ({cmp}) $error;\n endtask\n', [] if control else ['KL-TB-001'])

    call = wrap('tr.randomize()')
    equality = wrap('this.addr == local::addr' if control else 'addr == addr')
    expr = f'{call} with {{ {comment}{equality}; }}'
    statement = f'if (!{expr}) $fatal(1);' if control else f'assert ({expr});'
    yield case('tb', ';\n class item;\n rand bit [W-1:0] addr;\n endclass\n'
               ' initial begin\n automatic item tr=new();\n automatic bit [W-1:0] addr;\n'
               f' {comment}{statement}\n end\n', [] if control else ['KL-RAND-001', 'KL-RAND-002'])
