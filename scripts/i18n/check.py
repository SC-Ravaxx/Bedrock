# A language file held against the texts the code looks up.
#   python scripts/i18n/check.py <source root> <lang.tsv> [--list <report.txt>]
# Faults (exit 1): a translation whose placeholders differ from its key's in kind or order, or whose {0} {1}
# ... are not the key's (Bedrock does not use it), a line without a tab. To look at: spaces at the start or end that differ from the key's
# (pieces run together - wanted in a language that writes without spaces). Counted: keys the code does
# not have, texts without a translation, keys twice.
import collections
import os
import sys

sys.dont_write_bytecode = True   # no __pycache__ in the repository
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from texts import read_back, placeholders, slots, written  # noqa: E402
from catalogue import collect  # noqa: E402


TEXT_LIMIT = 4096   # Lang.cpp: a longer key or translation is not taken


def same(a, b):
    """Bedrock takes a translation only when this holds (Lang::use): the printf placeholders and the {n},
    and neither text longer than a text may be"""
    return placeholders(a) == placeholders(b) and slots(a) == slots(b) and max(len(a), len(b)) <= TEXT_LIMIT


def read_language(path):
    """The file as Lang::use reads it: [(line number, area, english, translation)], lines without a tab."""
    rows, no_tab = [], []
    # bytes that are no UTF-8 are read as U+FFFD, as Bedrock reads them
    with open(path, 'r', encoding='utf-8-sig', errors='replace', newline='') as f:
        for no, line in enumerate(f.read().split('\n'), 1):
            line = line.rstrip('\r')
            if not line or line.startswith('#'):
                continue
            cols = line.split('\t')
            if len(cols) < 2:
                no_tab.append(no)
                continue
            first = 1 if len(cols) >= 3 else 0
            # a text ends at its first NUL, as Lang::use cuts it
            rows.append((no, cols[0] if first else '', read_back(cols[first]).split('\0')[0],
                         read_back(cols[first + 1]).split('\0')[0]))
    return rows, no_tab


def edge(text):
    lead = len(text) - len(text.lstrip(' '))
    trail = len(text) - len(text.rstrip(' '))
    return lead, trail


def main(argv):
    if len(argv) < 3:
        print('usage: check.py <source root> <lang.tsv> [--list <report.txt>]')
        return 2
    report = argv[argv.index('--list') + 1] if '--list' in argv else None
    catalogue = collect(argv[1])
    rows, no_tab = read_language(argv[2])
    seen = {}
    twice, unknown, empty, holders, spaces = [], [], [], [], []
    areas = collections.Counter()
    for no, area, english, translation in rows:
        if not english:
            continue
        if english in seen:
            twice.append((no, english))
            continue
        seen[english] = translation
        areas[area] += 1
        if english not in catalogue:
            unknown.append((no, area, english))
        if not translation:
            empty.append((no, english))
            continue
        if not same(english, translation):
            holders.append((no, english, translation))
        elif edge(english) != edge(translation):
            spaces.append((no, english, translation))
    missing = [k for k in catalogue if not seen.get(k)]
    used = [k for k in catalogue if seen.get(k) and same(k, seen[k])]
    print(f'{os.path.basename(argv[2])}: {len(rows)} lines with a tab ({dict(areas) if any(areas) else "two columns"}), '
          f'{len(no_tab)} without')
    refused = len(catalogue) - len(used) - len(missing)
    print(f'the code looks up {len(catalogue)} texts: {len(used)} have a translation Bedrock uses, '
          f'{len(catalogue) - len(used)} stay English'
          + (f' ({len(missing)} without a translation, {refused} with one Bedrock refuses)' if refused else ''))
    print(f'keys the code does not have: {len(unknown)}'
          + (' (' + ', '.join(f'{a or "-"} {n}' for a, n in collections.Counter(u[1] for u in unknown).items()) + ')'
             if unknown else ''))
    print(f'empty translations: {len(empty)}; keys twice: {len(twice)}')
    print(f'FAULT placeholders not the same: {len(holders)}'
          + (f' ({sum(1 for h in holders if len(h[2]) > TEXT_LIMIT)} of them longer than {TEXT_LIMIT} signs)'
             if any(len(h[2]) > TEXT_LIMIT for h in holders) else ''))
    print(f'LOOK  spaces at the start or end not the same: {len(spaces)}')
    print(f'FAULT lines without a tab: {len(no_tab)}')
    if report:
        with open(report, 'w', encoding='utf-8', errors='backslashreplace', newline='\n') as f:
            for title, items in (('PLACEHOLDERS', holders), ('SPACES', spaces)):
                f.write(f'== {title} ({len(items)})\n')
                for no, english, translation in items:
                    f.write(f'{no}\t{written(english)}\t{written(translation)}\n')
            f.write(f'== UNKNOWN KEYS ({len(unknown)})\n')
            for no, area, english in unknown:
                f.write(f'{no}\t{area}\t{written(english)}\n')
            f.write(f'== STAY ENGLISH ({len(missing)})\n')
            for k in missing:
                f.write(written(k) + '\t' + '; '.join(list(catalogue[k])[:2]) + '\n')
            f.write(f'== TWICE ({len(twice)})\n')
            for no, english in twice:
                f.write(f'{no}\t{written(english)}\n')
    return 1 if holders or no_tab else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
