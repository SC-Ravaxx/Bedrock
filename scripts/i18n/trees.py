#!/usr/bin/env python3
"""The two trees a proof builds: a commit as it is, and the same commit wrapped.

    python3 scripts/i18n/trees.py <repo> <commit> <plain dir> <wrapped dir>

Exports <commit> of <repo> with git archive, brings <plain dir> to it and
<wrapped dir> to wrap.py's result on it (the wrap.py of that commit), then
runs wrap.py --check on the wrapped tree. A file is only written when its
bytes differ and a file the commit lacks is removed, so a build folder
configured on either tree rebuilds only what changed. Prints everything
wrap.py says (its warnings too: a row of never.tsv that names nothing any
more, a table no read was found for). A tree's folder is emptied of what the
commit lacks, so only an empty folder or an earlier export is taken - never
the repository, a folder inside it or one that holds it.
"""
import filecmp
import io
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile

ENV = dict(os.environ, PYTHONDONTWRITEBYTECODE="1")


def export(repo, commit, into):
    data = subprocess.run(["git", "-C", repo, "archive", "--format=tar", commit],
                          check=True, stdout=subprocess.PIPE).stdout
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        tar.extractall(into, filter="data") if hasattr(tarfile, "data_filter") else tar.extractall(into)


def sync(source, target):
    written = removed = 0
    os.makedirs(target, exist_ok=True)
    for root, dirs, files in os.walk(source):
        rel = os.path.relpath(root, source)
        if os.path.isfile(os.path.join(target, rel)):
            os.remove(os.path.join(target, rel))   # a file where the commit has a folder
        os.makedirs(os.path.join(target, rel), exist_ok=True)
        for name in files:
            s = os.path.join(root, name)
            t = os.path.join(target, rel, name)
            if os.path.isdir(t) and not os.path.islink(t):
                shutil.rmtree(t)                   # a folder where the commit has a file
            if not os.path.isfile(t) or not filecmp.cmp(s, t, shallow=False):
                shutil.copy2(s, t)
                os.utime(t)  # newer than any object built from the old one
                written += 1
    for root, dirs, files in os.walk(target, topdown=False):
        rel = os.path.relpath(root, target)
        for name in files:
            if not os.path.exists(os.path.join(source, rel, name)):
                os.remove(os.path.join(root, name))
                removed += 1
        if not os.path.exists(os.path.join(source, rel)):
            shutil.rmtree(root, ignore_errors=True)
    return written, removed


def main():
    if len(sys.argv) != 5:
        print(__doc__)
        return 2
    repo, commit, plain, wrapped = sys.argv[1:]
    repo_real = os.path.realpath(repo)
    for d in (plain, wrapped):
        real = os.path.realpath(d)
        if real.startswith(repo_real + os.sep) or real == repo_real or repo_real.startswith(real + os.sep):
            print("a tree inside the repository, or around it:", d)
            return 2
        earlier = os.path.isfile(os.path.join(d, "CMakeLists.txt")) and \
            os.path.isfile(os.path.join(d, "scripts", "i18n", "wrap.py"))
        if os.path.isdir(d) and os.listdir(d) and not earlier:
            print("neither empty nor an earlier export (it would be emptied of what the commit lacks):", d)
            return 2
    with tempfile.TemporaryDirectory() as tmp:
        fresh = os.path.join(tmp, "plain")
        export(repo, commit, fresh)
        w, r = sync(fresh, plain)
        print(f"plain   {plain}: {w} written, {r} removed")
        wrap = os.path.join(fresh, "scripts", "i18n", "wrap.py")
        run = subprocess.run([sys.executable, wrap, fresh], stdout=subprocess.PIPE, text=True, env=ENV)
        lines = run.stdout.strip().splitlines()
        print("\n".join("  wrap.py: " + l for l in lines) if lines else "wrap.py: no output")
        if run.returncode != 0:
            print(run.stdout)
            return 1
        w, r = sync(fresh, wrapped)
        print(f"wrapped {wrapped}: {w} written, {r} removed")
    check = subprocess.run([sys.executable, os.path.join(wrapped, "scripts", "i18n", "wrap.py"), "--check", wrapped],
                           stdout=subprocess.PIPE, text=True, env=ENV)
    for line in check.stdout.strip().splitlines():
        print("  wrap.py --check: " + line)
    print("wrap.py --check on the wrapped tree: exit", check.returncode)
    return check.returncode


if __name__ == "__main__":
    sys.exit(main())
