# The English proof on the texts: two shot runs with BEDROCK_TEXT_CHECK=1 BEDROCK_TEXT_LIST=1, picture by
# picture - every text the picture's painting drew, with its rectangle, must be the same in both.
#   python text_proof.py <shots.log before> <shots.log after> <out.md>
# A picture's painting is the last one of its size before the picture is saved (as text_check_report.py reads
# the log). Dates and the run's own folder are evened out: they differ between two runs of one binary too.
import re
import sys

TEXT = re.compile(r'^TEXTCHECK TEXT (\d+x\d+) (-?\d+,-?\d+,-?\d+,-?\d+) "(.*)"\s*$')
PASS = re.compile(r'^TEXTCHECK PASS (\d+)x(\d+) texts=(\d+)')
PNG = re.compile(r'^([\w.\-]+\.png): (\d+)x(\d+)')
DATE = re.compile(r'\d{4}-\d{2}-\d{2}(?: \d{2}:\d{2}(?::\d{2})?)?')
FOLDER = re.compile(r'^data folder: (.+?)[/\\]data\s*$')


def pictures(path):
    out = {}
    paintings = []
    current = []
    run = None   # the run's own folder, from the log's line "data folder: <run>/data"
    with open(path, 'r', encoding='utf-8', errors='replace') as f:
        for line in f:
            if run is None:
                m = FOLDER.match(line)
                if m:
                    run = m.group(1)
                    continue
            m = TEXT.match(line)
            if m:
                text = DATE.sub('<date>', m.group(3))
                if run:
                    text = text.replace(run, '<run>').replace(re.split(r'[/\\]', run)[-1], '<run>')
                current.append((m.group(2), text))
                continue
            m = PASS.match(line)
            if m:
                paintings.append(((m.group(1), m.group(2)), current))
                current = []
                continue
            m = PNG.match(line)
            if m:
                size = (m.group(2), m.group(3))
                mine = [p for s, p in paintings if s == size]
                out[m.group(1)] = mine[-1] if mine else None
                paintings = []
    return out


before, after = pictures(sys.argv[1]), pictures(sys.argv[2])
same, differ, none = 0, [], 0
texts = 0
for name in sorted(before):
    a, b = before[name], after.get(name)
    if a is None or b is None:
        none += 1
        continue
    if a == b:
        same += 1
        texts += len(a)
        continue
    where = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
    differ.append((name, len(a), len(b), a[where] if where < len(a) else None, b[where] if where < len(b) else None))
with open(sys.argv[3], 'w', encoding='utf-8', newline='\n') as f:
    f.write(f'{len(before)} pictures: in {same} every text and its rectangle are the same ({texts} texts), '
            f'{len(differ)} differ, {none} without a painting of their size in one of the runs.\n\n')
    for name, la, lb, x, y in differ:
        f.write(f'- {name}: {la} texts before, {lb} after; first difference: {x} -> {y}\n')
print(f'{len(before)} pictures: same {same} ({texts} texts), differ {len(differ)}, no painting {none}')
for name, la, lb, x, y in differ[:30]:
    print(f'  {name}: {la} -> {lb}; {str(x)[:90]} -> {str(y)[:90]}')
