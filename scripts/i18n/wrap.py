# Puts tr() around the wide literals that reach the screen and TR_NOOP() around those in static tables, with
# tr() where a table's text is read (tables.tsv); keys and the developer's texts stay as they are (texts.py
# has the rules, never.tsv the list). Run again it changes nothing.
#   python scripts/i18n/wrap.py <source root>            rewrite the files, print the counts
#   python scripts/i18n/wrap.py <source root> --check    change nothing; exit 1 when a run would
#   ... --list <file>    every literal with its class, action and reason, tab separated
import collections
import os
import re
import sys

sys.dont_write_bytecode = True   # no __pycache__ in the repository
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from texts import scan_tree, enclosing, KEY_CALLS, written  # noqa: E402
from cpplex import tokenize  # noqa: E402

INCLUDE = re.compile(r'#\s*include\b')
HAS_LANG = re.compile(r'#\s*include\s*"Lang\.h"')


def match_read(toks, i, pattern):
    """The index of the last token of `pattern` matched at token i, or -1. '*' stands for one bracket's
    whole content."""
    j = i
    p = 0
    n = len(toks)
    while p < len(pattern):
        if j >= n:
            return -1
        want = pattern[p]
        if want == '*':
            # up to the bracket that closes the one before
            depth = 0
            while j < n:
                t = toks[j]
                if t.kind == 'punct' and t.text in ('[', '(', '{'):
                    depth += 1
                elif t.kind == 'punct' and t.text in (']', ')', '}'):
                    if depth == 0:
                        break
                    depth -= 1
                j += 1
            p += 1
            continue
        if toks[j].text != want or toks[j].kind == 'str':
            return -1
        j += 1
        p += 1
    return j - 1


def table_reads(scan, tables, counts):
    toks = scan.toks
    edits = []
    rows = tables.reads_in(scan.rel)
    if not rows:
        return edits
    n = len(toks)
    taken = -1
    for i in range(n):
        if i <= taken or toks[i].kind != 'id':
            continue
        for row in rows:
            for pattern in row['reads']:
                if toks[i].text != pattern[0]:
                    continue
                last = match_read(toks, i, pattern)
                if last < 0:
                    continue
                before = toks[i - 1].text if i > 0 else ''
                after = toks[last + 1].text if last + 1 < n else ''
                if before in ('.', '->', '::') or after in ('=', '(', '[', '.', '->'):
                    continue
                if i + 2 <= last and toks[i + 1].text == '[' and toks[i + 2].text == ']':
                    continue   # the table's own declaration
                if i >= 2 and before == '(' and toks[i - 2].text == 'tr' and after == ')':
                    counts['reads already wrapped'] += 1
                    taken = last
                    continue
                name, argno, _, okind = enclosing(toks, i)
                if before in ('==', '!=') or after in ('==', '!=') or \
                        (okind == '(' and name in KEY_CALLS and (KEY_CALLS[name] is None or argno in KEY_CALLS[name])):
                    counts['reads left: the table used as a key'] += 1
                    taken = last
                    continue
                edits.append((toks[i].pos, toks[last].end))
                row['wrapped'] += 1
                counts['table reads wrapped'] += 1
                taken = last
                break
            if taken >= i:
                break
    return edits


def include_place(src):
    """Where #include "Lang.h" goes: after the file's first #include that no #if encloses."""
    depth = 0
    first = None
    for t in tokenize(src):
        if t.kind != 'pp':
            continue
        m = re.match(r'#\s*(\w+)', t.text)
        word = m.group(1) if m else ''
        if word in ('if', 'ifdef', 'ifndef'):
            depth += 1
        elif word == 'endif':
            depth -= 1
        elif word == 'include':
            if first is None:
                first = t
            if depth == 0:
                return t.end
    return first.end if first is not None else None


def main(argv):
    if len(argv) < 2:
        print(__doc__ or 'usage: wrap.py <source root> [--check] [--list <file>]')
        return 2
    plain = [a for i, a in enumerate(argv) if i > 0 and not a.startswith('--') and argv[i - 1] != '--list']
    if not plain:
        print('usage: wrap.py <source root> [--check] [--list <file>]')
        return 2
    root = plain[0]
    check = '--check' in argv
    listing = argv[argv.index('--list') + 1] if '--list' in argv else None
    scans, never, tables = scan_tree(root)
    counts = collections.Counter()
    left = collections.Counter()
    changed = []
    rows = []
    for scan in scans:
        edits = []
        for lit in scan.lits:
            rows.append(lit)
            if lit.wrapped:
                counts['already ' + lit.wrapped + '()'] += 1
                if lit.kind == 'narrow':
                    counts['of them narrow, looked up where made wide'] += 1
                elif lit.action == 'leave' and lit.cls == 'd':
                    counts["of them the developer's own (not in the catalogue)"] += 1
                elif lit.action == 'leave':
                    counts['wrapped against the rules (' + lit.kind + ')'] += 1
                continue
            if lit.action == 'tr':
                edits.append((lit.pos, lit.end, 'tr('))
                counts['tr() put around a literal'] += 1
            elif lit.action == 'noop':
                edits.append((lit.pos, lit.end, 'TR_NOOP('))
                counts['TR_NOOP() put around a literal'] += 1
            else:
                left[(lit.cls, lit.kind)] += 1
        for pos, end in table_reads(scan, tables, counts):
            edits.append((pos, end, 'tr('))
        uses = edits or any(lit.wrapped for lit in scan.lits)
        src = scan.src
        if edits:
            for pos, end, opener in sorted(edits, reverse=True):
                src = src[:pos] + opener + src[pos:end] + ')' + src[end:]
        if uses and not HAS_LANG.search(src):
            at = include_place(src)
            eol = '\r\n' if '\r\n' in src else '\n'   # the file's own line end
            if at is None:
                at = 0
                src = '#include "Lang.h"' + eol + src
            else:
                while at > 0 and src[at - 1] == '\r':
                    at -= 1
                src = src[:at] + eol + '#include "Lang.h"' + src[at:]
            counts['#include "Lang.h" added'] += 1
        if src != scan.src:
            changed.append(scan.rel)
            if not check:
                with open(os.path.join(root, scan.rel), 'w', encoding='utf-8', errors='surrogateescape',
                          newline='') as f:
                    f.write(src)
    for key in sorted(counts):
        print(f'{counts[key]:6d}  {key}')
    print(f'{len(changed):6d}  files {"would change" if check else "changed"}')
    print('left as they are:')
    for (cls, kind), n in sorted(left.items(), key=lambda x: (x[0][0], -x[1])):
        print(f'{n:6d}  ({cls}) {kind}')
    for row in tables.rows:
        if row['literals'] and not row['wrapped'] and not counts['reads already wrapped']:
            print(f'tables.tsv:{row["no"]}: {row["table"]} has {row["literals"]} literals and no read was found')
    unused = [row for row in never.rows if row[3] == 0]
    for row in unused:
        print(f'never.tsv:{row[4]}: names nothing in the code any more')
    if listing:
        with open(listing, 'w', encoding='utf-8', newline='\n') as f:
            f.write('file\tline\tfunction\tclass\taction\tkind\treason\ttravels\ttext\n')
            for lit in rows:
                f.write('\t'.join([lit.file, str(lit.line), lit.func, lit.cls, lit.wrapped or lit.action, lit.kind,
                                   lit.reason, lit.how, written(lit.value)]) + '\n')
    if check and changed:
        print('a run would change: ' + ' '.join(changed[:12]) + (' ...' if len(changed) > 12 else ''))
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
