# The numbers of a tree's wide literals by class, file and the way they travel to the screen, and a
# translator's table held against them.
#   python scripts/i18n/count.py <source root> [<table.tsv>] [--keys <out.tsv>]
import collections
import os
import sys

sys.dont_write_bytecode = True   # no __pycache__ in the repository
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from texts import scan_tree, written, read_back  # noqa: E402

NAMES = {'a': '(a) reaches the screen as it stands', 'b': '(b) a piece of a composed text',
         '-': '(-) no letter in it (separator, number format, empty)', 'c': '(c) a key',
         'd': '(d) developer, log or self-test'}


def table_rows(path):
    rows = []
    with open(path, 'r', encoding='utf-8-sig', newline='') as f:
        for line in f.read().split('\n'):
            line = line.rstrip('\r')
            if not line or line.startswith('#'):
                continue
            cols = line.split('\t')
            if len(cols) >= 3:
                rows.append((cols[0], read_back(cols[1]), read_back(cols[2])))
            elif len(cols) == 2:
                rows.append(('', read_back(cols[0]), read_back(cols[1])))
    return rows


def main(argv):
    root = argv[1]
    table = argv[2] if len(argv) > 2 and not argv[2].startswith('--') else None
    keys_out = argv[argv.index('--keys') + 1] if '--keys' in argv else None
    scans, never, tables = scan_tree(root)
    lits = [lit for s in scans for lit in s.lits]
    # a narrow literal inside TR_NOOP is listed with a file's literals (it is a text of the catalogue) and
    # counted apart here: the first line is of wide literals
    narrow = sum(1 for lit in lits if lit.kind == 'narrow')
    wide = [lit for lit in lits if lit.kind != 'narrow']
    parts = sum(lit.parts for lit in wide)
    print(f'wide literals: {parts} tokens, {len(wide)} once adjacent ones are joined '
          f'({sum(1 for lit in wide if lit.parts > 1)} joined groups); '
          f'{sum(s.macro_wide for s in scans)} more in macro lines; and {narrow} narrow in TR_NOOP')
    gui = [lit for lit in lits if lit.file.startswith('src/gui/')]
    print(f'under src/gui: {sum(lit.parts for lit in gui)} tokens, {len(gui)} joined')
    by_cls = collections.Counter(lit.cls for lit in lits)
    print('\nby class (joined literals):')
    for cls in 'ab-cd':
        act = collections.Counter(lit.wrapped or lit.action for lit in lits if lit.cls == cls)
        print(f'  {by_cls[cls]:5d}  {NAMES[cls]}: ' + ', '.join(f'{k} {v}' for k, v in sorted(act.items())))
    print('\nby reason:')
    kinds = collections.Counter((lit.cls, lit.kind) for lit in lits)
    for (cls, kind), n in sorted(kinds.items(), key=lambda x: (x[0][0], -x[1])):
        print(f'  {n:5d}  ({cls}) {kind}')
    print('\nstatic tables without a line in tables.tsv:')
    for (f, t), n in sorted(collections.Counter((lit.file, lit.reason) for lit in lits
                                                if 'static table' in lit.kind).items()):
        print(f'  {n:4d}  {f}  {t}')
    print('\nhow the texts of (a) and (b) travel to the drawing call:')
    how = collections.Counter(lit.how for lit in lits if lit.cls in 'ab')
    for k, n in how.most_common():
        print(f'  {n:5d}  {k}')
    print('\nper file (a / b / - / c / d):')
    per = collections.defaultdict(collections.Counter)
    for lit in lits:
        per[lit.file][lit.cls] += 1
    for f in sorted(per, key=lambda f: -sum(per[f].values())):
        c = per[f]
        print(f'  {c["a"]:4d} {c["b"]:4d} {c["-"]:4d} {c["c"]:4d} {c["d"]:4d}  {f}')
    if keys_out:
        with open(keys_out, 'w', encoding='utf-8', newline='\n') as f:
            f.write('place\trule\tdetail\ttext\tstatement\n')
            for lit in lits:
                if lit.cls == 'c':
                    f.write('\t'.join([lit.where(), lit.kind, lit.reason, written(lit.value), lit.stmt[:160]]) + '\n')
        print(f'\nkeys with their places: {keys_out}')
    if table:
        rows = table_rows(table)
        ui = [r for r in rows if r[0] != 'data']
        values = collections.defaultdict(set)
        for lit in lits:
            values[lit.value].add(lit.cls)
        screen = {v for v, c in values.items() if c & {'a', 'b'}}
        ui_keys = {r[1] for r in ui}
        both = ui_keys & screen
        only_table = ui_keys - screen
        only_code = screen - ui_keys
        print(f'\ntable {os.path.basename(table)}: {len(rows)} rows, {len(ui)} ui ({len(ui_keys)} distinct), '
              f'{len(rows) - len(ui)} data')
        print(f'  code (a)+(b): {len(screen)} distinct texts')
        print(f'  in both: {len(both)}   only in the table: {len(only_table)}   only in the code: {len(only_code)}')
        elsewhere = collections.Counter()
        for k in only_table:
            if k in values:
                elsewhere['in the code as class ' + '/'.join(sorted(values[k]))] += 1
            else:
                elsewhere['not a wide literal of this tree'] += 1
        for k, n in elsewhere.most_common():
            print(f'    only in the table, {k}: {n}')
        wrapped = {lit.value for lit in lits if lit.cls in 'ab' and (lit.wrapped or lit.action in ('tr', 'noop'))}
        print(f'  of the {len(both)} in both, wrapped or to be wrapped: {len(both & wrapped)}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
