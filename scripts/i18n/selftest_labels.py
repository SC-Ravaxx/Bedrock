#!/usr/bin/env python3
"""Two self-test logs: the same checks passed and failed?

    python3 scripts/i18n/selftest_labels.py <log a> <log b>

A check's label is its line without the measured part at its end - the last
"(...)" (times, ports, tokens, the clock) - which differs between two runs of
one binary; in the line of the lookup cost, and only there, every number is
read as "#". Prints the counts of both logs and every label one of them has
more often than the other; exit 0 when both pass and fail the same checks,
each as often, 1 otherwise or when a log holds no check.
"""
import collections
import re
import sys

LINE = re.compile(r'^\s*\[(PASS|FAIL)\]\s*(.*?)\s*$')


def label(text):
    # the last bracketed part at the end, with what it holds nested
    if text.endswith(')'):
        depth = 0
        for i in range(len(text) - 1, -1, -1):
            if text[i] == ')':
                depth += 1
            elif text[i] == '(':
                depth -= 1
                if depth == 0:
                    text = text[:i].rstrip()
                    break
    # only the measured figures: the lookup cost
    return re.sub(r'\d+(?:\.\d+)?', '#', text) if text.startswith('Language: a lookup costs') else text


def checks(path):
    out = []
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            m = LINE.match(line)
            if m:
                out.append((m.group(1), label(m.group(2))))
    return out


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    a, b = checks(sys.argv[1]), checks(sys.argv[2])
    for name, c in ((sys.argv[1], a), (sys.argv[2], b)):
        print(f"{name}: {sum(1 for s, _ in c if s == 'PASS')} passed, {sum(1 for s, _ in c if s == 'FAIL')} failed")
    ca, cb = collections.Counter(a), collections.Counter(b)
    only_a = sorted((ca - cb).elements())
    only_b = sorted((cb - ca).elements())
    if not a or not b:
        print('a log without a check')
        return 1
    for s, t in only_a:
        print(f"  only in a: [{s}] {t}")
    for s, t in only_b:
        print(f"  only in b: [{s}] {t}")
    print("same checks" if not only_a and not only_b else f"{len(only_a)} only in a, {len(only_b)} only in b")
    return 0 if not only_a and not only_b else 1


if __name__ == '__main__':
    sys.exit(main())
