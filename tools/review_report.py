#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
"""Prepare one local review from a verified lint report. Never apply a change."""
import argparse
import json
from pathlib import Path
import sys

from verify_report import check_bytes, read_verified, sha256


# Only structured evidence from the four prototype rules is in scope. Never
# forward arbitrary messages, configuration values, reviewer names or snippets.
FIELDS = {
    'KL-RTL-001': ('operator', 'sourceType', 'selectedType', 'effectiveType'),
    'KL-TB-001': ('operator', 'fourState', 'leftType', 'rightType'),
    'KL-RAND-001': ('call', 'condition'),
    'KL-RAND-002': ('member', 'operator'),
}
COORDINATES = ('path', 'line', 'column', 'endLine', 'endColumn', 'unmappedReason')


def select(obj, fields):
    return {k: obj[k] for k in fields if k in obj}


def facts(finding):
    evidence = finding['evidence']
    rule = finding['ruleId']
    result = select(evidence, FIELDS[rule])
    if len(result) != len(FIELDS[rule]) or any(type(v) not in (str, bool) for v in result.values()):
        raise ValueError('missing or malformed evidence')
    if 'example' in evidence:
        fields = ('input', 'result', 'signedResult') if rule == 'KL-RTL-001' else (
            'leftValue', 'rightValue', 'result')
        example = select(evidence['example'], fields)
        if len(example) != len(fields) or not all(isinstance(v, str) for v in example.values()):
            raise ValueError('malformed example')
        result['example'] = example
    return result


def review(finding, language):
    def local(en, ja):
        return ja if language == 'ja' else en

    rule = finding['ruleId']
    if finding['scope'] != 'project':
        return {'mode': 'manual', 'reason': 'external'}
    if finding['status'] != 'new':
        return {'mode': 'manual', 'reason': finding['status']}
    if rule not in FIELDS or finding['origin'] != 'kirima-lint':
        return {'mode': 'manual', 'reason': 'unsupported-rule'}
    if not finding['location'] or 'unmappedReason' in finding['location']:
        return {'mode': 'manual', 'reason': 'unmapped-location'}

    evidence = facts(finding)
    options = []

    def choice(key, intent, effect):
        options.append({'id': key, 'intent': local(*intent), 'sideEffect': local(*effect)})

    if rule == 'KL-TB-001':
        question = local('Should any unknown bit fail the comparison?',
                         'X/Z が一つでもあれば不合格にしますか。')
        test = local('Exercise equal, unequal, matching X/Z and one-sided X/Z inputs.',
                     '既知値の一致・不一致、同じ X/Z、片側だけの X/Z を試してください。')
        previews = {x['id'] for x in finding.get('remedies', [])}
        if 'reject-unknown' in previews:
            choice('reject-unknown', ('Check both operands for X/Z.', '両辺の X/Z を検査します。'),
                   ('Even matching unknowns fail.', '同じ X/Z も不合格になります。'))
        if 'match-unknown' in previews:
            choice('match-unknown', ('Compare with case inequality.', 'ケース不等演算子で比較します。'),
                   ('Matching uninitialized bits can pass.', '同じ未初期化値を見逃す可能性があります。'))
    elif rule == 'KL-RTL-001':
        question = local('Should the slice sign-extend or shift in zeros?',
                         '部分選択した値を符号拡張しますか。ゼロで埋めますか。')
        test = local('Check both values of the slice MSB and the signedness of the destination.',
                     '選択範囲の最上位ビットが 0 と 1 の場合と、代入先の符号を確認してください。')
        choice('signed-slice', ('Cast the slice with $signed before shifting.', 'シフト前に $signed を使います。'),
               ('This can change the value and assignment conversion.',
                '結果の値や代入時の型変換が変わる場合があります。'))
        choice('zero-fill', ('Use a logical right shift.', '論理右シフトを使います。'),
               ('The sign bit is discarded.', '符号ビットは保持されません。'))
    elif rule == 'KL-RAND-001':
        question = local('Must stimulus be generated when assertions are disabled?',
                         'アサーションの評価を止めても刺激を生成する必要がありますか。')
        test = local('Check generation counts with assertions enabled and disabled. Force a failed constraint.',
                     '評価の有無で生成回数を比較し、制約が成立しない場合も試してください。')
        choice('separate-generation', ('Generate before the assertion and check the return value.',
                                       '生成を式の外に移し、戻り値を確認します。'),
               ('The random stream can change when assertions are disabled.',
                '評価を止めた場合の乱数列が変わり得ます。'))
    else:
        question = local('Which operand should refer to the caller?',
                         '呼び出し元の変数を参照するのはどちらの辺ですか。')
        test = local('Use distinct caller and member values and verify the constrained result.',
                     '呼び出し元とメンバーに異なる値を用意して制約結果を確認してください。')
        choice('qualify-caller', ('Qualify the caller name with local::.',
                                   '呼び出し元の名前を local:: で修飾します。'),
               ('The constraint can conflict with existing constraints.',
                '既存の制約と衝突する場合があります。'))

    return {'mode': 'confirm-intent' if options else 'manual', 'evidence': evidence,
            'question': question, 'choices': options,
            'checks': [local('Rerun lint with identical settings.', '同じ構成で lint を再実行してください。'),
                       test]}


def compare(before, finding, root, after):
    """Recognize exact, previously verified previews. A pass alone proves no fix."""
    config = dict(before['configuration'])
    other = dict(after['configuration'])
    policy = config.pop('policyFiles', {})
    updated = other.pop('policyFiles', {})
    if config != other or any(before[k] != after[k] for k in ('tool', 'profile')):
        return 'configuration-changed'
    if policy != updated:
        return 'policy-changed'
    if before.get('setupFiles') != after.get('setupFiles'):
        return 'setup-changed'
    inputs = {i['path']: i for i in before['inputs']}
    changed = {i['path']: i for i in after['inputs']}
    if inputs == changed:
        return 'unchanged-inputs'
    if not finding.get('remedies'):
        return 'manual'
    loc = finding['location']
    path = loc['path']
    if inputs.keys() != changed.keys() or any(
            inputs[k] != changed[k] for k in inputs if k != path):
        return 'other-input-changed'
    raw = check_bytes(root.resolve(strict=True), inputs[path])
    start = sum(map(len, raw.splitlines(keepends=True)[:loc['line'] - 1])) + loc['column'] - 1
    end = start + loc['endColumn'] - loc['column']
    for preview in finding['remedies']:
        expected = raw[:start] + preview['replacement'].encode() + raw[end:]
        if sha256(expected) == changed[path]['sha256']:
            return preview['id']
    return 'other-edit'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', required=True, type=Path)
    parser.add_argument('--selected', required=True, type=Path)
    parser.add_argument('--finding', required=True, type=int, help='one-based index in findings')
    parser.add_argument('--lang', choices=['en', 'ja'], default='en')
    parser.add_argument('--after-run', type=Path)
    parser.add_argument('--after-root', type=Path)
    parser.add_argument('report', type=Path)
    args = parser.parse_args()
    if bool(args.after_run) != bool(args.after_root):
        parser.error('provide both --after-run and --after-root')
    try:
        report, _, digest = read_verified(args.report, args.selected, args.root,
                                          require_receipt=bool(args.after_run))
        if not 1 <= args.finding <= len(report['findings']):
            raise ValueError('finding number out of range')
        f = report['findings'][args.finding - 1]
        item = select(f, ('ruleId', 'severity', 'confidence', 'status', 'scope'))
        item['location'] = select(f['location'], COORDINATES) if f['location'] else None
        item['relatedLocations'] = [select(loc, COORDINATES) for loc in f['relatedLocations']]
        data = dict(schema='kirima-lint.review/1', reportSha256=digest,
                    configSha256=report['configSha256'], gate=report['gate'], checks=report['checks'],
                    finding=item, review=review(f, args.lang))
        if args.after_run:
            after, _, after_hash = read_verified(args.after_run / 'report.json',
                                                  args.after_run / 'selected.json',
                                                  args.after_root, require_receipt=True)
            data['comparison'] = dict(change=compare(report, f, args.root, after),
                                      gate=after['gate'], reportSha256=after_hash,
                                      behaviorVerified=False)
    except (ImportError, OSError, ValueError, KeyError, TypeError, AttributeError, RuntimeError) as exc:
        parser.error(str(exc))
    print(json.dumps(data, ensure_ascii=False, indent=2))


if __name__ == '__main__':
    main()
