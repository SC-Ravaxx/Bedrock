#!/usr/bin/env python3
"""The text check's findings per window, for a language against English.

    python3 scripts/i18n/window_report.py <english shots.log> <language shots.log> [<out.md>]

Both logs as linux_runs.sh's shots step writes them (BEDROCK_TEXT_CHECK=1). A picture's findings are those
scripts/text_check_report.py gives it (the last painting of its size); a window is the picture's name up
to its first "_" (settings_rocks_off.png -> settings), so a window's pictures are added up. Counts are
findings in pictures (one text cut in 7 pictures counts 7); "new" is the language's count minus English's,
window by window and kind by kind - what the translation added, as far as the two runs draw the same.
The row "all" gives two sums per kind, the windows with more findings and those with fewer, apart: a
language can lose findings English has (letters that no longer reach out of their box) while it adds
others, and one net figure would hide them. Under the table, per window and kind, the texts English's
same window does not have; then the findings of paintings that belong to no picture, each text once.
Exit 1 when the two runs do not hold the same pictures.
"""
import collections
import os
import re
import sys

sys.dont_write_bytecode = True   # no __pycache__ in the repository
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import text_check_report as tcr  # noqa: E402

KINDS = ('CUT', 'CLIPPED', 'OVERLAP', 'SPLIT')


def per_window(log):
    pictures, apart, _ = tcr.read(log)
    counts = collections.defaultdict(collections.Counter)
    texts = collections.defaultdict(lambda: collections.defaultdict(set))
    for name, picture in pictures.items():
        window = re.split(r'[_.]', name, maxsplit=1)[0]
        for f in picture['findings']:
            counts[window][f['kind']] += 1
            texts[window][f['kind']].add(f['text'])
        counts[window]['pictures'] += 1
    loose = {(f['kind'], f['text']) for findings in apart.values() for f in findings}
    return counts, texts, loose, set(pictures)


def main(argv):
    if len(argv) not in (3, 4):
        print(__doc__)
        return 2
    en, en_texts, en_loose, en_pictures = per_window(argv[1])
    lang, texts, loose, pictures = per_window(argv[2])
    if en_pictures != pictures:
        for name in sorted(en_pictures - pictures):
            print('only in the English run: ' + name)
        for name in sorted(pictures - en_pictures):
            print('only in the language run: ' + name)
        print('the two runs do not hold the same pictures')
        return 1
    rows = []
    for window in sorted(set(en) | set(lang)):
        new = {k: lang[window][k] - en[window][k] for k in KINDS}
        rows.append((window, lang[window]['pictures'], new, lang[window], en[window]))
    out = ['| window | pictures | ' + ' | '.join(f'{k} new (lang / en)' for k in KINDS) + ' |',
           '|---|---|' + '---|' * len(KINDS)]
    more, fewer = collections.Counter(), collections.Counter()
    for window, pics, new, lc, ec in rows:
        if not any(new.values()) and not any(lc[k] for k in KINDS):
            continue
        out.append(f'| {window} | {pics} | ' + ' | '.join(f'{new[k]:+d} ({lc[k]} / {ec[k]})' for k in KINDS) + ' |')
        for k in KINDS:
            (more if new[k] > 0 else fewer)[k] += new[k]
    out.append('| all: windows with more / with fewer | | ' + ' | '.join(f'{more[k]:+d} / {fewer[k]:+d}' for k in KINDS) + ' |')
    fresh = sorted(loose - en_loose)
    out.append('| not in a picture (each text once) | | '
               + ' | '.join(f'{sum(1 for kind, _ in fresh if kind == k):+d}' for k in KINDS) + ' |')
    out.append('')
    for window, _, new, _, _ in rows:
        for k in KINDS:
            added = sorted(texts[window][k] - en_texts[window][k])
            if added:
                out.append(f'- {window} {k}: ' + '; '.join(f'`{t[:70]}`' for t in added[:6])
                           + (f' (and {len(added) - 6} more)' if len(added) > 6 else ''))
    for kind, text in fresh:
        out.append(f'- not in a picture, {kind}: `{text[:70]}`')
    text = '\n'.join(out) + '\n'
    if len(argv) == 4:
        open(argv[3], 'w', encoding='utf-8', newline='\n').write(text)
    print(text)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
