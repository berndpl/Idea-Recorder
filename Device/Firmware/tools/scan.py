#!/usr/bin/env python3
"""SCAN: looks for secrets, personal data, MP3 encoders, missing licenses and dangerous commands.

    tools/scan.py [--words FILE] [build-release build-dev build-selftest]
    tools/scan.py --staged | --message FILE        what is about to be committed (called by .githooks)

Reads every file under version control, every commit (messages and all versions of all files) and the finished images.
--words: a private list, one word per line, kept outside the repository: names, addresses, places, networks, devices. The
names of this computer and of its user are always looked for, and the words in .local/private-words.txt if there is one. A finding is shown by its place, never by its content.
"""
import argparse, base64, getpass, hashlib, math, os, pathlib, re, socket, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
# Well-known forms of credentials, as published by their makers, and generic ones.
SECRETS = {
    "OpenAI-style key": rb"\bsk-(?!invented|test|example|\.\.\.)[A-Za-z0-9_-]{20,}", "GitHub token": rb"\bgh[pousr]_[A-Za-z0-9]{30,}",
    "AWS key": rb"\bAKIA[0-9A-Z]{16}\b", "Google key": rb"\bAIza[0-9A-Za-z_-]{35}\b", "Slack token": rb"\bxox[abprs]-[0-9A-Za-z-]{10,}",
    "private key": rb"-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----\s+[A-Za-z0-9+/=]{30}", "bearer": rb"[Bb]earer [A-Za-z0-9._-]{30,}",
    "password in an address": rb"\b[a-z]+://[^/\s:@\"'{}<>]+:[^/\s:@\"'{}<>]{4,}@[a-z0-9]",
}
PERSONAL = {
    "home folder": rb"/Users/(?!\.\.\.|<|name\b|\*)[A-Za-z][\w.-]+", "private folder": rb"~/(?:PARA|Documents|Desktop|Projects|Developer|Dropbox)[\w./-]*", "hardware address": rb"\b(?:[0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}\b",
    "e-mail address": rb"\b[A-Za-z0-9._%+-]+@(?!example\.)[A-Za-z0-9-]+\.(?:com|de|org|net|io|me)\b",
    "device name with its number": rb"\b(?:[Ii]deas|[Rr]ecorder)-[0-9A-Fa-f]{4,6}\b(?!-)", "private network address": rb"\b(?:192\.168|10\.\d{1,3})\.\d{1,3}\.\d{1,3}\b",
}
# Names that only an MP3 encoder has. minimp3 is a decoder.
ENCODER = rb"lame_init|lame_encode|shine_encode|shine_initialise|\bSHINE_|LAME3\.|mp3enc|libmp3lame\.|twolame|psymodel|quantize_pvt|blade_?enc"
# Invented on purpose, in tests and documentation. Each is safe because of the reason beside it.
ALLOWED = [
    (rb"02:00:00:|0[2468ace]:[0-9A-F]{2}:", "a locally administered hardware address: no real device has it"),
    (rb"noreply@anthropic\.com|@example\.|user@|name@", "no person"),
    (rb"192\.168\.(?:7|4|1|0)\.\d+|10\.0\.0\.\d+", "a usual example; 192.168.7 is the invented network of the simulator"),
    (rb"A1B2C3|a1b2c3", "the example number of a device name"),
    (rb"TRM 10\.3\.4\.4", "a section of the chip's manual"),
]
# Two old versions of docs/DEPLOY.md name the owner's project folder. Harmless; the owner decides whether the history is
# published at all. Only these two versions are let through.
KNOWN = {("private folder", "1c524a9a1b"), ("private folder", "d97e1b20ce")}
# Files that have no place in a public repository, whatever they contain. Recordings: only invented sound, made by code, is used here.
PRIVATE_FILES = re.compile(r"(?i)(?:^|/)(?:References|\.local|backups|Recorder-Backups)/|(?:^|/)\.env(?:\.|$)|\.(?:env|p8|p12|pfx|pem|key|cer|mobileprovision|provisionprofile|keychain(?:-db)?|wav|m4a|mp3|caf|aac|flac|qta)$")
bad = []


def git(*a):
    return subprocess.run(["git", *a], cwd=ROOT, capture_output=True, check=True).stdout


def finding(kind, where):
    bad.append(kind), print(f"FOUND {kind}: {where}")


def look(data, where, words, rules):
    for kind, form in rules.items():
        for m in re.finditer(form, data):
            around = data[max(0, m.start() - 4):m.end() + 3]
            if any(re.search(a, around) for a, _ in ALLOWED): continue
            if kind == "e-mail address" and "licenses/" in where: continue   # authors, as their licenses demand
            if any(kind == k and f"({v})" in where for k, v in KNOWN): continue
            finding(kind, f"{where} line {data.count(10, 0, m.start()) + 1}")
    small = data.lower()
    for w in words:
        for m in re.finditer(rb"(?<![a-z0-9])" + re.escape(w.lower()) + rb"(?![a-z0-9])", small):
            finding("a private word", f"{where} line {small.count(10, 0, m.start()) + 1}")
            break


# What a build, a package manager or a download makes again has no place in Git; docs/GUIDE.md, chapter 2, says how to get it. The limit
# is just above the largest source file, the character table of FatFs (1.9 MB).
REBUILT = re.compile(r"(?i)(?:^|/)(?:node_modules|managed_components|__pycache__|DerivedData|\.tools|build(?:-[^/]*)?)/|\.(?:o|a|so|dylib|elf|bin|pyc|profraw|profdata|log|zip|tar|t?gz|xz|dmg|pkg|ttf|otf)$")
LARGEST = 2 * 1024 * 1024


def rebuilt(f, size):
    if REBUILT.search(f): finding("a file that can be made or downloaded again", f)
    elif size > LARGEST: finding("a file over 2 MB", f)


# Code that names somebody else's work has to be listed in NOTICES.md by its path. Work borrowed without a word is not found.
CREDIT = re.compile(rb"(?i)copyright|SPDX-|public domain|creative commons|licen[sc]ed under|(?:adapted|ported|copied|borrowed|translated) from|(?:github|gitlab|stackoverflow)\.com/")
CODE = re.compile(r"\.(?:c|cc|cpp|h|hpp|m|mm|swift|py|sh|js|mjs|ts|metal|cmake)$")
NOT_CREDITS = ("tools/scan.py", "tests/commit_hooks.py")     # they contain these words as patterns


def uncredited(data, f, notices):
    """`f` may start at this folder or at the top of the repository."""
    f = f.removeprefix("Device/Firmware/")
    if not CODE.search(f) or f in NOT_CREDITS or f.startswith("third_party/") or f"`{f}`" in notices: return
    m = CREDIT.search(data)
    if m: finding("a credit that NOTICES.md does not list", f"{f} line {data.count(10, 0, m.start()) + 1}")


def staged(words, rules):
    """The content in the index, which may differ from the file on disk. Names are relative to the top of the repository."""
    names = [f for f in git("diff", "--cached", "--name-only", "--no-renames", "--diff-filter=ACMT", "-z").decode().split("\0") if f]
    notices = subprocess.run(["git", "show", ":Device/Firmware/NOTICES.md"], cwd=ROOT, capture_output=True).stdout.decode()
    # Allowed by the owner on 2026-12-30: a file of such a kind that is in the last commit may move, if it stays the same to the last byte.
    # The old name must be of such a kind too, so that nothing can enter under a harmless name first.
    change = git("diff", "--cached", "--name-status", "-M100%", "--diff-filter=R", "-z").decode().split("\0")
    moved = {new for old, new in zip(change[1::3], change[2::3]) if PRIVATE_FILES.search(old)}
    for f in names:
        if PRIVATE_FILES.search(f) and f not in moved: finding("a private kind of file", f)
        for w in words:
            if re.search(rb"(?<![a-z0-9])" + re.escape(w.lower()) + rb"(?![a-z0-9])", f.lower().encode()): finding("a private word in a file name", "a staged file")
        entry = git("ls-files", "-s", "-z", "--", f":(top){f}").split(b" ", 1)[0]
        if entry != b"160000":
            data = git("cat-file", "blob", f":{f}")
            look(data, f, words, rules), uncredited(data, f, notices), rebuilt(f, len(data))
    return len(names)


def private_words(file=None):
    """The names of this computer and its user, and the owner's private list."""
    words = {getpass.getuser(), socket.gethostname().split(".")[0]}
    kept = ROOT.parent.parent / ".local/private-words.txt"
    for f in [file] if file else [kept] if kept.exists() else []: words |= {w.strip() for w in open(f) if w.strip()}
    return [w.encode() for w in words if len(w) > 3 and w.lower() not in ("root", "localhost", "recorder", "user", "admin")]


def main():
    a = argparse.ArgumentParser()
    a.add_argument("builds", nargs="*"), a.add_argument("--words"), a.add_argument("--staged", action="store_true"), a.add_argument("--message")
    a = a.parse_args()
    words = private_words(a.words)
    both = {**SECRETS, **PERSONAL}
    if a.staged or a.message:
        if a.staged: staged(words, both)
        else: look(pathlib.Path(a.message).read_bytes(), "commit message", words, both)
        if bad: print("Commit stopped: this repository is treated as public (AGENTS.md). Remove the finding (what can be recreated is described in docs/GUIDE.md instead), or add a missing credit to NOTICES.md, then commit again.")
        sys.exit(bool(bad))

    files = [f for f in git("ls-files", "-z").decode().split("\0") if f]
    new = [f for f in git("ls-files", "-z", "--others", "--exclude-standard").decode().split("\0") if f]
    for f in files + new:
        p = ROOT / f
        if p.is_file(): look(p.read_bytes(), f, words, both), rebuilt(f, p.stat().st_size)
    # The rest of the repository, such as the app. Names are relative to its top.
    top = pathlib.Path(git("rev-parse", "--show-toplevel").decode().strip())
    outside = [f for f in subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], cwd=top, capture_output=True, check=True).stdout.decode().split("\0")
               if f and (top / f).is_file() and ROOT not in (top / f).parents]
    for f in outside:
        if PRIVATE_FILES.search(f): finding("a private kind of file", f)
        look((top / f).read_bytes(), f, words, both), rebuilt(f, (top / f).stat().st_size)
    # Every version of every file that was ever committed, once, and every message.
    seen, blobs = set(), git("rev-list", "--objects", "--all").decode().splitlines()
    reader = subprocess.Popen(["git", "cat-file", "--batch"], cwd=ROOT, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    versions = 0
    for line in blobs:
        name, _, path = line.partition(" ")
        if name in seen: continue
        seen.add(name)
        reader.stdin.write(name.encode() + b"\n"), reader.stdin.flush()
        _, kind, size = reader.stdout.readline().split()
        data = reader.stdout.read(int(size))
        reader.stdout.read(1)
        if kind == b"blob":
            versions += 1
            look(data, f"history: {path} ({name[:10]})", words, both)
        elif kind in (b"commit", b"tag"): look(data.split(b"\n\n", 1)[-1], f"message of {name[:10]}", words, both)
    reader.stdin.close()
    authors = len(set(git("log", "--all", "--format=%ae").split()))

    # Private references must never have been committed, under whatever name.
    private = ROOT.parent.parent / ".local/References"
    if private.exists():
        for p in private.rglob("*"):
            if p.is_file() and p.suffix.lower() in (".png", ".json", ".wav", ".jpg") and hashlib.sha1(b"blob %d\0" % p.stat().st_size + p.read_bytes()).hexdigest() in seen:
                finding("a private reference", str(p.relative_to(private)))

    for f in files + new:
        if f in ("tools/scan.py", "docs/RUBRIC.md") or not (ROOT / f).exists(): continue
        data = (ROOT / f).read_bytes()
        if re.search(ENCODER, data) and not f.startswith(("docs/", "tests/")): finding("an MP3 encoder", f)
        if re.search(rb"esp_efuse_(?:write|set|batch_write)|espefuse|burn_(?:key|efuse|bit)", data) and f not in ("tools/rules.py", "docs/HARDWARE-FACTS.md") and not f.startswith("tests/"): finding("an eFuse command", f)
    for f in ("LICENSE", "NOTICES.md"):
        if not (ROOT / f).exists(): finding("a missing file", f)
    # The license stands twice: at the top, where people and websites look, and here, where the image is built.
    copy = top / "LICENSE"
    if copy.exists() and copy.read_bytes() != (ROOT / "LICENSE").read_bytes(): finding("two different licenses", "LICENSE")
    if (ROOT / "NOTICES.md").exists():
        notices = (ROOT / "NOTICES.md").read_text()
        for d in [p.name for p in (ROOT / "third_party").iterdir() if p.is_dir()] + re.findall(r"^  (\S+):$", (ROOT / "dependencies.lock").read_text(), re.M):
            if d.split("/")[-1].lower() not in notices.lower() and d not in ("idf",): finding("no notice", d)
        for f in files + new:
            if (ROOT / f).is_file(): uncredited((ROOT / f).read_bytes(), f, notices)
        for f in outside: uncredited((top / f).read_bytes(), f, notices)
        texts, linked = {p.name for p in (ROOT / "licenses").iterdir()}, set(re.findall(r"\(licenses/([^)]+)\)", notices))
        for f in texts - linked: finding("a license text that NOTICES.md does not link", f)
        for f in linked - texts: finding("a missing license text", f)
        # A path that is listed but gone is an outdated notice.
        for f in re.findall(r"`((?:[\w.-]+/)+[\w.-]+\.(?:cpp|h|mm|py|md|mp3))`", notices):
            if not f.startswith("device/es8311/") and not (ROOT / f).exists() and not (ROOT.parent.parent / f).exists(): finding("a notice for a file that is gone", f)

    images = 0
    for b in a.builds or [f"build-{k}" for k in ("release", "dev", "selftest")]:
        p = ROOT / b
        if not (p / "recorder.bin").exists(): continue
        images += 1
        data = (p / "recorder.bin").read_bytes()
        look(data, f"{b}/recorder.bin", words, {**SECRETS, "home folder": PERSONAL["home folder"], "e-mail address": PERSONAL["e-mail address"], "device name with its number": PERSONAL["device name with its number"]})
        if re.search(ENCODER, data) or re.search(ENCODER, (p / "recorder.map").read_bytes()): finding("an MP3 encoder", b)
        if b == "build-release":
            for command in (b"SCREEN?", b"STATUS?", b"HEAP?", b"TAP select", b"VIEW record", b"NOTES <", b"SIGNAL 0", b"BATTERY <", b"CLOCK <", b"RESTART", b"CRASH"):
                if command in data: finding("a development command", f"{b}: {command.decode()}")
    print(f"{len(files + new + outside)} files, {versions} versions of files in all commits, {images} images, {len(words)} private words, {authors} author address(es) in the history: {len(bad)} findings")
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
