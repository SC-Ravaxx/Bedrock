#!/usr/bin/env python3
"""Test languages made from the catalogue, to show that no language file can harm the app.

    python3 scripts/i18n/test_langs.py <catalogue.tsv> <out dir>

<catalogue.tsv> is catalogue.py's list. Writes into <out dir>:
  long.tsv     every text three times its length: the text, then its words twice more without the
               placeholders, so that every printf format is still taken
  hostile.tsv  every text replaced by one of a set of hostile translations, in turn: placeholders that would
               read another argument or show a number otherwise (the app must refuse them), words of 300
               letters with no space, line breaks and tabs, combining marks, right-to-left text, signs outside
               the BMP, a lone surrogate, U+FFFF, the pseudo marks; and before them lines of bytes that are no UTF-8,
               a NUL, lone CRs and a line of 100,000 letters
Used as lang/long.tsv and lang/hostile.tsv beside the program, with BEDROCK_LANG=long or =hostile.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from texts import placeholders  # noqa: E402

PLACEHOLDER = re.compile(r'%%|%[-+#0]*\*?\d*(?:\.\*?\d*)?[hlLzjt]*[diouxXeEfgGcsp]')


def read_catalogue(path):
    keys = []
    with open(path, encoding='utf-8-sig') as f:
        for line in f:
            line = line.rstrip('\n').rstrip('\r')
            if not line or line.startswith('#') or '\t' not in line:
                continue
            keys.append(line.split('\t')[0])
    return keys


def unescape(written):
    # as Lang::unescaped reads it, for the few escapes the catalogue writes
    out, i = [], 0
    while i < len(written):
        c = written[i]
        if c == '\\' and i + 1 < len(written):
            e = written[i + 1]
            if e in 'nts\\':
                out.append({'n': '\n', 't': '\t', 's': ' ', '\\': '\\'}[e])
                i += 2
                continue
            if e == 'u' and re.fullmatch(r'[0-9a-fA-F]{4}', written[i + 2:i + 6] or ''):
                out.append(chr(int(written[i + 2:i + 6], 16)))
                i += 6
                continue
        out.append(c)
        i += 1
    return ''.join(out)


def escape(text):
    out = text.replace('\\', '\\\\').replace('\n', '\\n').replace('\t', '\\t')
    lead = len(out) - len(out.lstrip(' '))
    trail = len(out) - len(out.rstrip(' '))
    core = out.strip(' ')
    return '\\s' * lead + core + '\\s' * trail if core else '\\s' * len(out)


def longer(text):
    core = text.strip(' ')
    lead = text[:len(text) - len(text.lstrip(' '))]
    trail = text[len(text.rstrip(' ')):]
    words = PLACEHOLDER.sub('', core).replace('%', '').strip()
    if not words:
        words = 'Wwww'
    return lead + core + ' ' + words + ' ' + words + trail


HOSTILE = [
    lambda t, h: '%n %s %ls %999999999d %*d %1$s' + (' %d' if not h else ''),
    lambda t, h: 'W' * 300,
    lambda t, h: 'Line\none\ttab\nthree\nfour\nfive\nsix\nseven\neight',
    lambda t, h: 'a\u0301\u0302\u0303\u0304\u0305\u0306\u0307\u0308' * 20,
    lambda t, h: '\u202e\u05e9\u05dc\u05d5\u05dd \u0645\u0631\u062d\u0628\u0627 ' + t,
    lambda t, h: '\U0001F600\U0001F680\U00020000\U0002A6D6 ' * 10,
    lambda t, h: '\\uD800 lone surrogate \\uDFFF',
    lambda t, h: '\uffff\ufffe\u00ab\u00bb\u200b' * 30,
    lambda t, h: ' '.join(['%%'] * 40) if not h else t,
    lambda t, h: '',
]


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    keys = read_catalogue(sys.argv[1])
    os.makedirs(sys.argv[2], exist_ok=True)
    head = '# a test language made by scripts/i18n/test_langs.py - never shipped\n'
    with open(os.path.join(sys.argv[2], 'long.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(head)
        for key in keys:
            f.write(key + '\t' + escape(longer(unescape(key))) + '\n')
    with open(os.path.join(sys.argv[2], 'hostile.tsv'), 'wb') as f:
        f.write(head.encode())
        # the file's own faults first: the first line of a key is the one taken
        f.write(b'Settings\t\xff\xfe\xc0\x80 \xed\xa0\x80 \xf4\x90\x80\x80 \xe8\x88\n')
        f.write(b'Edit ship\tA\x00B\n')
        f.write(b'Rows\tR\rLine\tL\r\n')
        f.write(b'\xef\xbb\xbfOre Finder\t\\u12\\\n\t\t\t\n\t\n')
        f.write(b'Close\t' + b'W' * 100000 + b'\n')
        for n, key in enumerate(keys):
            text = unescape(key)
            hostile = HOSTILE[n % len(HOSTILE)](text, bool(placeholders(text)))
            f.write((key + '\t').encode('utf-8') + escape(hostile).replace('\\\\uD800', '\\uD800')
                    .replace('\\\\uDFFF', '\\uDFFF').encode('utf-8', 'surrogatepass') + b'\n')
    print(f'{len(keys)} texts: long.tsv, hostile.tsv in {sys.argv[2]}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
