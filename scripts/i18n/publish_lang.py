#!/usr/bin/env python3
"""Signs language files for the server's lang/ folder, which Bedrock reads (include/LangFeed.h).

    python scripts/i18n/publish_lang.py <repo> <out folder> [code...] [--key <private key file>]

Without codes, every <repo>/lang/<code>.tsv. For each, <repo>/lang/<code>.tsv must carry its "# Date: YYYY-MM-DD HH:MM" line (UTC) and pass
check.py with 0 faults against the repo's code. Signs with the "Bedrock plugin key" in 1Password's SSH
agent (1Password asks once a file); --key signs with a private key file instead (tests). Writes
<code>.tsv, <code>.tsv.sig and index.json into <out folder>, and nothing when one of the codes fails.
The index names the codes taken: codes given leave the others out. <out folder> keeps the last
publish's index.json, and a file that changed since then without a later date is refused: Bedrock
would never fetch it. Uploads nothing.
"""
import argparse
import datetime
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
NAMESPACE = "bedrock-language"
# Lang::FILE_LIMIT, LangFeed::ENTRY_LIMIT and INDEX_LIMIT: what Bedrock reads
FILE_LIMIT = 4 << 20
ENTRY_LIMIT = 64
INDEX_LIMIT = 64 << 10


def keygen():
    windows = r"C:\Windows\System32\OpenSSH\ssh-keygen.exe"   # the one that reaches 1Password's agent
    return windows if os.path.exists(windows) else "ssh-keygen"


def date_of(data):
    """The "# Date:" line at the head of a file, as LangFeed::dateIn reads it; "" where there is none."""
    for number, line in enumerate(data.decode("utf-8-sig").split("\n")):
        if not line:
            continue
        if not line.startswith("#"):
            break
        words = line[1:].lstrip(" \t")
        if words[:5].lower() == "date:":
            return words[5:].strip(" \t")
    return ""


def read_language(repo, code):
    """The bytes and date of <repo>/lang/<code>.tsv, or an exit that says what is wrong with it."""
    if not re.fullmatch(r"[A-Za-z0-9_-]{1,24}", code) or code == "en":
        sys.exit(f"{code}: not a language code")
    path = os.path.join(repo, "lang", code + ".tsv")
    with open(path, "rb") as f:
        data = f.read()
    if b"\r" in data:
        sys.exit(f"{code}: CR line ends; the server's file is LF")
    if len(data) > FILE_LIMIT:
        sys.exit(f"{code}: larger than Bedrock reads")
    try:
        date = date_of(data)
    except UnicodeDecodeError:
        sys.exit(f"{code}: not UTF-8")
    try:
        written = datetime.datetime.strptime(date, "%Y-%m-%d %H:%M").strftime("%Y-%m-%d %H:%M")
    except ValueError:
        written = ""
    if not date or written != date:
        sys.exit(f"{code}: no \"# Date: YYYY-MM-DD HH:MM\" line (UTC) at its head")
    check = subprocess.run([sys.executable, os.path.join(HERE, "check.py"), repo, path])
    if check.returncode != 0:
        sys.exit(f"{code}: check.py finds faults")
    return data, date


def codes_of(repo):
    """The code of every <repo>/lang/<code>.tsv."""
    return [name[:-4] for name in os.listdir(os.path.join(repo, "lang")) if name.endswith(".tsv")]


def check_dates_grew(out, languages):
    """Exits where a file changed since the last publish in `out` and its date did not grow."""
    path = os.path.join(out, "index.json")
    if not os.path.exists(path):
        return
    with open(path, encoding="utf-8") as f:
        published = {entry["code"]: entry for entry in json.load(f)["languages"]}
    for code, (data, date) in languages.items():
        last = published.get(code)
        if last and hashlib.sha256(data).hexdigest() != last["sha256"] and date <= last["date"]:
            sys.exit(f"{code}: changed since the publish of {last['date']} and its # Date: line did not grow; "
                     "Bedrock would never fetch it")


def signed_text(code, date, data):
    return f"Bedrock language 1\ncode {code}\ndate {date}\nsha512 {hashlib.sha512(data).hexdigest()}\n".encode()


def sign(text, key, public_line, folder):
    """The SSH signature of `text`, checked with ssh-keygen -Y verify against `public_line`."""
    signed = os.path.join(folder, "signed")
    signers = os.path.join(folder, "allowed_signers")
    with open(signed, "wb") as f:
        f.write(text)
    with open(signers, "w", newline="\n") as f:
        f.write("bedrock " + public_line + "\n")
    if os.path.exists(signed + ".sig"):
        os.remove(signed + ".sig")
    subprocess.run([keygen(), "-Y", "sign", "-f", key, "-n", NAMESPACE, "-O", "hashalg=sha512", signed], check=True)
    subprocess.run([keygen(), "-Y", "verify", "-f", signers, "-I", "bedrock", "-n", NAMESPACE, "-s",
                    signed + ".sig"], input=text, check=True)
    with open(signed + ".sig", "rb") as f:
        return f.read()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("repo")
    parser.add_argument("out")
    parser.add_argument("codes", nargs="*")
    parser.add_argument("--key", help="a private key file to sign with (tests)")
    args = parser.parse_args()
    repo = os.path.abspath(args.repo)
    codes = sorted(set(args.codes or codes_of(repo)))
    if not codes:
        sys.exit("no lang/<code>.tsv in the repo")
    if len(codes) > ENTRY_LIMIT:
        sys.exit("more languages than Bedrock reads")
    languages = {code: read_language(repo, code) for code in codes}
    check_dates_grew(args.out, languages)   # before 1Password is asked

    if args.key:
        key = os.path.abspath(args.key)
        public_line = subprocess.run([keygen(), "-y", "-f", key], capture_output=True, text=True,
                                     check=True).stdout.strip()
    else:
        key = os.path.join(repo, "plugins", "tools", "bedrock-plugin-key.pub")
        with open(key, encoding="ascii") as f:
            public_line = f.read().strip()

    files, entries = {}, []
    with tempfile.TemporaryDirectory() as folder:
        for code, (data, date) in languages.items():
            name = code + ".tsv"
            files[name] = data
            files[name + ".sig"] = sign(signed_text(code, date, data), key, public_line, folder)
            entries.append({"code": code, "date": date, "file": name, "sig": name + ".sig", "size": len(data),
                            "sha256": hashlib.sha256(data).hexdigest()})
    index = (json.dumps({"languages": entries}, indent=1) + "\n").encode()
    if len(index) > INDEX_LIMIT:
        sys.exit("the index is larger than Bedrock reads")

    os.makedirs(args.out, exist_ok=True)
    for name, data in list(files.items()) + [("index.json", index)]:   # the index last: it names the rest
        with open(os.path.join(args.out, name), "wb") as f:
            f.write(data)
    for entry in entries:
        print(f"{entry['code']}  {entry['date']}  {entry['size']} bytes")
    print(f"{len(entries)} languages -> {os.path.abspath(args.out)}")


if __name__ == "__main__":
    main()
