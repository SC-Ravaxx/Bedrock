#!/usr/bin/env python3
"""The text check's findings per window, for a language against English.

    python3 scripts/i18n/window_report.py <english shots.log> <language shots.log> [<out.md>]

Both logs as linux_runs.sh's shots step writes them (BEDROCK_TEXT_CHECK=1). A picture's findings are those
scripts/text_check_report.py gives it (the last painting of its size); a window is the picture's name up
to its first "_" (settings_rocks_off.png -> settings), so a window's pictures are added up. Counts are
findings in pictures (one text cut in 7 pictures counts 7); "new" is the language's count minus English's,
window by window and kind by kind - what the translation added, as far as the two runs draw the same.
"""
import collections
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import text_check_report as tcr  # noqa: E402

KINDS = ('CUT', 'CLIPPED', 'OVERLAP', 'SPLIT')


def per_window(log):
    pictures, _, _ = tcr.read(log)
    counts = collections.defaultdict(collections.Counter)
    texts = collections.defaultdict(lambda: collections.defaultdict(set))
    for name, picture in pictures.items():
        window = re.split(r'[_.]', name, maxsplit=1)[0]
        for f in picture['findings']:
            counts[window][f['kind']] += 1
            texts[window][f['kind']].add(f['text'])
        counts[window]['pictures'] += 1
    return counts, texts


def main(argv):
    if len(argv) not in (3, 4):
        print(__doc__)
        return 2
    en, _ = per_window(argv[1])
    lang, texts = per_window(argv[2])
    rows = []
    for window in sorted(set(en) | set(lang)):
        new = {k: lang[window][k] - en[window][k] for k in KINDS}
        rows.append((window, lang[window]['pictures'] or en[window]['pictures'], new, lang[window], en[window]))
    out = ['| window | pictures | ' + ' | '.join(f'{k} new (lang / en)' for k in KINDS) + ' |',
           '|---|---|' + '---|' * len(KINDS)]
    total = collections.Counter()
    for window, pics, new, lc, ec in rows:
        if not any(new.values()) and not any(lc[k] for k in KINDS):
            continue
        out.append(f'| {window} | {pics} | ' + ' | '.join(f'{new[k]:+d} ({lc[k]} / {ec[k]})' for k in KINDS) + ' |')
        for k in KINDS:
            total[k] += new[k]
    out.append('| all | | ' + ' | '.join(f'{total[k]:+d}' for k in KINDS) + ' |')
    out.append('')
    for window, _, new, _, _ in rows:
        for k in KINDS:
            if new[k] > 0:
                shown = sorted(texts[window][k])[:6]
                out.append(f'- {window} {k}: ' + '; '.join(f'`{t[:70]}`' for t in shown))
    text = '\n'.join(out) + '\n'
    if len(argv) == 4:
        open(argv[3], 'w', encoding='utf-8').write(text)
    print(text)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
