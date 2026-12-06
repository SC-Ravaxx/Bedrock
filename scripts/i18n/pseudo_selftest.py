# The self-test under the pseudo language held against the English run: which checks fail only with the
# texts marked, and whether each is known.
#   python scripts/i18n/pseudo_selftest.py <english log> <pseudo log> [--known scripts/i18n/pseudo_known.tsv]
# A check that fails only under BEDROCK_LANG=pseudo saw a text that tr() gave back marked. Either the check
# compares a text shown on the screen with its English wording (known: listed in pseudo_known.tsv, label
# <TAB> the reason) or a key was wrapped by mistake (not known: exit 1; put it right in never.tsv or the
# rules, never in the check). Exit 1 too when a log holds no check, the two runs do not hold the same number
# of checks (a run that ended early), or the English run fails one.
import re
import sys

MASK = re.compile(r'[0-9a-fA-F]*\d[0-9a-fA-F]*')
MARKS = re.compile('[\u00AB\u00BB]')


def labels(path):
    out = []
    with open(path, encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.strip()
            if line.startswith(('[PASS]', '[FAIL]')):
                out.append((line[:6], MASK.sub('#', MARKS.sub('', line[6:].strip()))))
    return out


def main(argv):
    if len(argv) < 3:
        print('usage: pseudo_selftest.py <english log> <pseudo log> [--known <tsv>]...')
        return 2
    known = []
    # --known may be given more than once (a test language with longer texts: pseudo_known.tsv and
    # long_known.tsv)
    for at, arg in enumerate(argv):
        if arg != '--known' or at + 1 >= len(argv):
            continue
        with open(argv[at + 1], encoding='utf-8', newline='') as f:
            for line in f.read().split('\n'):
                if line.strip() and not line.startswith('#'):
                    known.append(MASK.sub('#', line.split('\t')[0].strip()))
    english, pseudo = labels(argv[1]), labels(argv[2])
    print(f'English run: {len(english)} checks, {sum(1 for s, _ in english if s == "[FAIL]")} failed; '
          f'pseudo run: {len(pseudo)} checks, {sum(1 for s, _ in pseudo if s == "[FAIL]")} failed')
    if not english or len(english) != len(pseudo) or any(s == '[FAIL]' for s, _ in english):
        print('the two runs do not hold the same checks, or the English run fails some')
        return 1
    fresh = []
    old = 0
    for state, label in pseudo:
        if state != '[FAIL]':
            continue
        if any(k and label.startswith(k[:60]) for k in known):
            old += 1
            continue
        fresh.append(label)
    print(f'failing under pseudo: {old} known, {len(fresh)} not known')
    for label in fresh:
        print('  NOT KNOWN: ' + label[:200])
    return 1 if fresh else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
