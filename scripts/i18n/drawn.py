# The texts a shot run drew (BEDROCK_TEXT_CHECK=1 BEDROCK_TEXT_LIST=1), sorted by what the language layer did
# with them.
#   python drawn.py pseudo <shots.log> <source root> <out.md>
#       under BEDROCK_LANG=pseudo: marked, or where the letters that are not marked come from - a name from
#       the game's data, the shot run's made-up data, a literal the rules leave, or a narrow literal of the code
#       (a text the wrapping does not reach: it handles wide literals)
#   python drawn.py lang <shots.log> <source root> <out.md> [<language file>]
#       under a real language: translated, or still English
import collections
import os
import re
import sys

sys.dont_write_bytecode = True   # no __pycache__ in the repository
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from texts import scan_tree, source_files, LETTER, PRINTF  # noqa: E402
from cpplex import tokenize, code_tokens  # noqa: E402

TEXT = re.compile(r'^TEXTCHECK TEXT (\d+x\d+) (-?\d+,-?\d+,-?\d+,-?\d+) "(.*)"\s*$')
PNG = re.compile(r'^([\w.\-]+\.png): (\d+)x(\d+)')
OPEN, CLOSE = '\u00AB', '\u00BB'
MARKED = re.compile(OPEN + '[^' + OPEN + CLOSE + ']*' + CLOSE)
CJK = re.compile('[\u2E80-\u9FFF\uF900-\uFAFF]')
LATIN = re.compile(r'[A-Za-z]{2,}')
SPLIT = re.compile(r'\s+\u00B7\s+|\s+-\s+|\s+\u2013\s+|:\s+|,\s+|\s+\(|\)\s*|\n|\s{2,}|\s+\u00D7|\s+/\s+|\s+\|\s+')
DATA_FILES = re.compile(r'Data|Embedded|Mining|Location|Hardware|NavPlaces|Crafting|Refin|Cargo|GameText|Bands|'
                        r'Blueprint|Ship|Item|Ore|Signature|Places|Gadget|Module|Laser|Contract|Commodit')
ORDER = ['narrow', 'twin', 'left', 'other', 'shot', 'game']
NAMES = {
    'narrow': 'NOT REACHED: a narrow literal of the code (std::string), made wide at the drawing',
    'twin': 'TO LOOK AT: the words of a wrapped text, drawn from somewhere else',
    'left': 'left by rule',
    'other': 'data put together at run time (in no literal: file names, handles, figures with units)',
    'shot': 'data made up by the shot run (src/dev, src/selftest)',
    'game': 'data: a name from the game (a narrow literal of a data table)',
}


def unquote(s):
    out = []
    i = 0
    while i < len(s):
        if s[i] == '\\' and i + 1 < len(s):
            out.append('\n' if s[i + 1] == 'n' else s[i + 1])
            i += 2
        else:
            out.append(s[i])
            i += 1
    return ''.join(out)


def drawn(path):
    """{text: [pictures]} in drawing order; {text: it was only ever a line of a marked text broken into
    lines}; the paintings' sizes; the number of drawn texts."""
    texts = collections.OrderedDict()
    inside_of = {}
    pending = []
    per_paint = []
    count = 0
    depth = 0
    with open(path, 'r', encoding='utf-8', errors='replace') as f:
        for line in f:
            line = line.rstrip('\n')
            if line.startswith('TEXTCHECK PASS'):
                m = re.search(r'texts=(\d+)', line)
                per_paint.append(int(m.group(1)) if m else 0)
                depth = 0
                continue
            m = TEXT.match(line)
            if m:
                text = unquote(m.group(3))
                opens, closes = text.count(OPEN), text.count(CLOSE)
                inside = depth > 0 or opens != closes
                depth = max(0, depth + opens - closes)
                inside_of[text] = inside_of.get(text, True) and inside
                pending.append(text)
                count += 1
                continue
            m = PNG.match(line)
            if m:
                for t in pending:
                    texts.setdefault(t, [])
                    if m.group(1) not in texts[t]:
                        texts[t].append(m.group(1))
                pending = []
    for t in pending:
        texts.setdefault(t, []).append('(no picture)')
    return texts, inside_of, per_paint, count


def norm(text):
    return re.sub(r'\s+', ' ', text).strip().casefold()


class Sources:
    def __init__(self, root):
        self.left = {}      # wide literals of the app the rules leave: text -> reason
        self.patterns = []  # the same with placeholders: (regex, reason)
        self.wrapped = set()
        self.shot = set()
        self.narrow = collections.defaultdict(set)
        scans, _, _ = scan_tree(root)
        for scan in scans:
            for lit in scan.lits:
                if not LETTER.search(lit.value):
                    continue
                key = norm(lit.value)
                if lit.wrapped in ('tr', 'TR_NOOP') and lit.cls != 'd':
                    self.wrapped.add(key)
                elif lit.file.startswith(('src/dev/', 'src/selftest/')):
                    self.shot.add(key)
                else:
                    reason = lit.kind + (f' ({lit.reason})' if lit.reason else '')
                    self.left.setdefault(key, reason)
                    if PRINTF.search(lit.value):
                        parts = [re.escape(norm(p)) for p in PRINTF.split(lit.value)]
                        if sum(len(p) for p in parts) >= 4:
                            self.patterns.append((re.compile('.+?'.join(parts), re.S), reason))
        for rel in source_files(root):
            with open(os.path.join(root, rel), 'r', encoding='utf-8', errors='replace', newline='') as f:
                toks = code_tokens(tokenize(f.read()))
            k = 0
            while k < len(toks):
                if toks[k].kind != 'str':
                    k += 1
                    continue
                e = k
                while e + 1 < len(toks) and toks[e + 1].kind == 'str':
                    e += 1
                if not any(t.wide for t in toks[k:e + 1]):
                    value = ''.join(t.value for t in toks[k:e + 1])
                    if len(value) >= 2 and LETTER.search(value):
                        self.narrow[norm(value)].add(rel)
                k = e + 1

    def narrow_kind(self, key):
        files = self.narrow[key]
        if any(DATA_FILES.search(os.path.basename(f)) and not f.startswith('src/gui/') for f in files):
            return 'game', ''
        app = sorted(f for f in files if not f.startswith(('src/dev/', 'src/selftest/')))
        if app:
            return 'narrow', app[0]
        return 'shot', ''

    def one(self, piece):
        key = norm(piece)
        if not key or not LETTER.search(key):
            return None
        if key in self.left:
            return 'left', self.left[key]
        if key in self.wrapped:
            return 'twin', ''
        if key in self.shot:
            return 'shot', ''
        if key in self.narrow:
            return self.narrow_kind(key)
        for pattern, reason in self.patterns:
            if pattern.fullmatch(key):
                return 'left', reason
        return 'other', ''

    def of(self, piece):
        """The kinds of a piece that is not marked: whole, else part by part."""
        whole = self.one(piece)
        if whole is None:
            return []
        if whole[0] != 'other':
            return [whole + (piece,)]
        found = []
        for part in SPLIT.split(piece):
            part = part.strip(' .:;,()[]"\'')
            got = self.one(part)
            if got is None:
                continue
            if got[0] == 'other':
                bare = re.sub(r'^[\d.,%+\-\s\u00D7x]+|[\d.,%+\-\s\u00D7]+$', '', part)
                again = self.one(bare) if bare != part else None
                if again is not None:
                    got = again
                    part = bare
                elif bare != part and not LETTER.search(bare):
                    continue
            found.append(got + (part,))
        return found or [whole + (piece,)]


def pseudo(log, root, out):
    texts, inside_of, per_paint, count = drawn(log)
    sources = Sources(root)
    groups = collections.defaultdict(list)
    detail = collections.Counter()
    for text, pics in texts.items():
        if inside_of.get(text):
            groups['marked: a line of a marked text that was broken into lines'].append((text, pics, ''))
            continue
        partly = OPEN in text or CLOSE in text
        rest = MARKED.sub('\x00', text).replace(OPEN, '\x00').replace(CLOSE, '\x00')
        pieces = [p for p in rest.split('\x00') if LETTER.search(p)]
        if not pieces:
            groups['marked' if partly else 'figures and signs alone'].append((text, pics, ''))
            continue
        kinds = []
        for piece in pieces:
            kinds.extend(sources.of(piece))
        worst = min(kinds, key=lambda k: ORDER.index(k[0]))
        name = NAMES[worst[0]]
        if worst[0] == 'left':
            name += ': ' + worst[1]
        if worst[0] == 'narrow':
            detail[worst[1]] += 1
        groups[name].append((text, pics, worst[2] if worst[2] != text else ''))
    ordered = sorted(groups.items(), key=lambda x: -len(x[1]))
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write(f'# Drawn texts under the pseudo language: {os.path.basename(os.path.dirname(log))}\n\n')
        f.write(f'{len(per_paint)} paintings, {count} texts drawn, {len(texts)} distinct; the busiest painting drew '
                f'{max(per_paint)} texts, the median {sorted(per_paint)[len(per_paint) // 2]}.\n\n')
        f.write('| distinct texts | of them partly marked | what |\n|---|---|---|\n')
        for kind, items in ordered:
            part = sum(1 for t, _, _ in items if OPEN in t or CLOSE in t)
            f.write(f'| {len(items)} | {"" if kind.startswith(("marked", "figures")) else part} | {kind} |\n')
        if detail:
            f.write('\nNarrow literals that reach the screen, by the file of the literal:\n\n')
            for rel, n in detail.most_common():
                f.write(f'- {rel}: {n}\n')
        for kind, items in ordered:
            if kind.startswith(('marked', 'figures')):
                continue
            f.write(f'\n## {kind} ({len(items)})\n\n')
            for text, pics, piece in items[:600]:
                shown = text.replace('\n', '\\n')
                f.write(f'- `{shown[:160]}`' + (f'  [{piece[:60]}]' if piece else '') + f'  - {pics[0]}' +
                        (f' (+{len(pics) - 1})' if len(pics) > 1 else '') + '\n')
    for kind, items in ordered:
        part = sum(1 for t, _, _ in items if OPEN in t or CLOSE in t)
        print(f'{len(items):6d} {part:5d}  {kind}')
    for rel, n in detail.most_common():
        print(f'        narrow: {rel}: {n}')
    print(f'{len(per_paint)} paintings, {count} texts drawn, {len(texts)} distinct, busiest {max(per_paint)}')
    return 0


def language(log, root, out, table):
    texts, _, per_paint, count = drawn(log)
    english = {}
    if table:
        with open(table, 'r', encoding='utf-8-sig', newline='') as f:
            for line in f.read().split('\n'):
                cols = line.rstrip('\r').split('\t')
                if len(cols) >= 2 and not line.startswith('#'):
                    english.setdefault(norm(cols[-2]), cols[-1])
    sources = Sources(root)
    groups = collections.defaultdict(list)
    for text, pics in texts.items():
        if not LETTER.search(text):
            kind = 'figures and signs alone'
        elif CJK.search(text) and not LATIN.search(text):
            kind = 'translated'
        elif CJK.search(text):
            kind = 'translated in part: Latin words beside the Chinese (data, or a piece that stayed English)'
        else:
            key = norm(text)
            if key in sources.wrapped:
                kind = 'ENGLISH: a wrapped text ' + ('the table has no line for' if key not in english
                                                     else 'whose line was not used')
            else:
                got = sources.of(text)
                worst = min(got, key=lambda k: ORDER.index(k[0])) if got else ('other', '', text)
                kind = {'narrow': 'ENGLISH: a narrow literal of the code (not reached)',
                        'twin': 'ENGLISH: a wrapped text\'s words with data around them',
                        'left': 'English by rule: ' + worst[1]}.get(worst[0],
                                                                    'data (names, figures with units, made-up data)')
        groups[kind].append((text, pics))
    ordered = sorted(groups.items(), key=lambda x: -len(x[1]))
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write(f'# Drawn texts under a language: {os.path.basename(os.path.dirname(log))}\n\n')
        f.write(f'{len(per_paint)} paintings, {count} texts drawn, {len(texts)} distinct.\n\n')
        f.write('| distinct texts | what |\n|---|---|\n')
        for kind, items in ordered:
            f.write(f'| {len(items)} | {kind} |\n')
        for kind, items in ordered:
            if kind in ('translated', 'figures and signs alone'):
                continue
            f.write(f'\n## {kind} ({len(items)})\n\n')
            for text, pics in items[:600]:
                shown = text.replace('\n', '\\n')
                f.write(f'- `{shown[:160]}`  - {pics[0]}' + (f' (+{len(pics) - 1})' if len(pics) > 1 else '') + '\n')
    for kind, items in ordered:
        print(f'{len(items):6d}  {kind}')
    print(f'{len(per_paint)} paintings, {count} texts drawn, {len(texts)} distinct')
    return 0


def main(argv):
    if len(argv) < 5 or argv[1] not in ('pseudo', 'lang'):
        print('usage: drawn.py pseudo|lang <shots.log> <source root> <out.md> [<language file>]')
        return 2
    if argv[1] == 'pseudo':
        return pseudo(argv[2], argv[3], argv[4])
    return language(argv[2], argv[3], argv[4], argv[5] if len(argv) > 5 else None)


if __name__ == '__main__':
    sys.exit(main(sys.argv))
