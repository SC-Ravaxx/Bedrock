# The English list a translator gets: every text the code looks up - tr() and TR_NOOP() literals - once,
# with the files and functions it stands in, in the form a language file has.
#   python scripts/i18n/catalogue.py <source root> <out.tsv>
import collections
import os
import sys

sys.dont_write_bytecode = True   # no __pycache__ in the repository
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from texts import scan_tree, written, placeholders  # noqa: E402

HEAD = """\
# Bedrock language file. Save it as lang/<code>.tsv (zh-CN.tsv, de.tsv) in Bedrock's data folder, UTF-8,
# and choose it in Settings (the LANGUAGE card is there once a file is; the choice applies at the next
# start) - or put language=<code> into region_config.txt there.
#
# One text per line: the English text, a tab, the translation. A line that starts with # is a comment.
# A text without a translation stays English, and so does one this file has no line for.
# With three columns the first is a note (where the text belongs) and is not read.
#
# Written inside a text:
#   \\n  a line break        \\t  a tab        \\\\  a backslash
#   \\s  a space at the very start or the very end of a text. Many texts are pieces ("done in\\s" is put in
#       front of a time): keep the \\s where the English has one, or the words run together. An editor that
#       strips spaces at the ends of lines cannot remove it.
#   \\uXXXX  a character by its number (\\u00A0 is a no-break space)
# Placeholders (%d, %ls, %.1f, %%) stay as they are and in their order: a translation that changes their
# kind, order, flags, width or digits is not used (%.1f stays %.1f: Bedrock prints each number as the
# English text does). Write no digit of your own directly beside a placeholder.
# {0}, {1} ... stand for words or numbers Bedrock puts in. They may change places, but each must be there
# as often as in the English text: a translation that drops, adds or doubles one is not used. Where a
# number decides between two texts ("1 day ago", "{0} days ago"), the first is shown for 1 and the
# second for every other number.
# A text of more than 4096 signs is not used.
# A text that starts with # is written \\u0023 (a line that starts with # is a comment).
#
# The comment above a text names the files and functions it stands in.
"""


def collect(root):
    scans, _, _ = scan_tree(root)
    texts = collections.OrderedDict()
    for scan in scans:
        for lit in scan.lits:
            if lit.wrapped not in ('tr', 'TR_NOOP') or lit.cls == 'd':
                continue   # (the self-test calls tr() on texts of its own)
            place = lit.file + '  ' + (lit.func or lit.table or 'file scope')
            texts.setdefault(lit.value, collections.OrderedDict())[place] = True
    return texts


def main(argv):
    if len(argv) != 3:
        print('usage: catalogue.py <source root> <out.tsv>')
        return 2
    texts = collect(argv[1])
    with open(argv[2], 'w', encoding='utf-8', newline='\n') as f:
        f.write(HEAD)
        f.write(f'#\n# {len(texts)} texts.\n')
        for value, places in texts.items():
            shown = list(places)
            f.write('\n# ' + '; '.join(shown[:3]) + (f'; and {len(shown) - 3} more' if len(shown) > 3 else '') + '\n')
            f.write(written(value) + '\t\n')
    with_holders = sum(1 for v in texts if any(p not in ('%', '%%') for p in placeholders(v)))
    print(f'{len(texts)} texts, {sum(len(v.split()) for v in texts)} words; {with_holders} with placeholders, '
          f'{sum(1 for v in texts if v[:1] == " " or v[-1:] == " ")} with a space at an end')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
