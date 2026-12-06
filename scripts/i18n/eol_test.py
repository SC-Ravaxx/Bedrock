# wrap.py keeps each file's own line ends: every LF file of a tree is made CRLF, the tree wrapped, and the
# result held against the LF tree's result.
#   python3 eol_test.py <unwrapped copy to spoil> <wrapped tree to hold against> <wrap.py>
import os, subprocess, sys
root, ref_root, wrap = sys.argv[1:4]
def files():
    for base in ('src', 'include'):
        for d, _, fs in os.walk(os.path.join(root, base)):
            for f in sorted(fs):
                if f.endswith(('.cpp', '.h')):
                    yield os.path.join(d, f)
made, had = 0, []
for p in files():
    b = open(p, 'rb').read()
    if b'\r' in b:
        had.append(os.path.relpath(p, root))
        continue
    open(p, 'wb').write(b.replace(b'\n', b'\r\n'))
    made += 1
print('files made CRLF:', made, '| files that had a CR already:', had)
r = subprocess.run([sys.executable, wrap, root], capture_output=True, text=True)
print('wrap exit', r.returncode, [l.strip() for l in r.stdout.split('\n') if 'files changed' in l or 'tr() put' in l])
lone = same = differ = 0
for p in files():
    b = open(p, 'rb').read()
    rel = os.path.relpath(p, root)
    ref = open(os.path.join(ref_root, rel), 'rb').read()
    if rel in had:
        same += b == ref
        differ += b != ref
        continue
    if b.count(b'\n') != b.count(b'\r\n') or b.count(b'\r') != b.count(b'\r\n'):
        lone += 1
    if b.replace(b'\r\n', b'\n') == ref:
        same += 1
    else:
        differ += 1
print('after wrapping: files with a line end that is not CRLF:', lone, '| equal to the LF result but for the line ends:', same, '| not equal:', differ)
r = subprocess.run([sys.executable, wrap, '--check', root], capture_output=True, text=True)
print('second run --check exit', r.returncode)
