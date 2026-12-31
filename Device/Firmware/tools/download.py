#!/usr/bin/env python3
"""DOWNLOAD: makes the ready-made firmware download, and looks into any finished download for private things. Publishes nothing.

    tools/download.py firmware          from build-release and build-selftest: out/downloads/Idea-Recorder-firmware.zip
    tools/download.py look FILE.zip     looks into a download, such as the one of the app

The steps around it, up to the owner's yes, are in docs/RELEASE.md. The download holds the two images, the tool that installs them, the
short guide, and the licenses of everything in the image (NOTICES.md): whoever passes on an image has to pass these on as well.
"""
import hashlib, json, pathlib, re, subprocess, sys, zipfile

import scan, size_gate

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "out/downloads/Idea-Recorder-firmware.zip"
TOP = "Idea-Recorder-firmware"
TOOLS = ["tools/deploy.py", "tools/device_checks.py", "tools/python-packages.txt"]
# What scan.py looks for in an image. The other patterns find hardware and network addresses by chance in compiled code.
IN_PROGRAMS = {**scan.SECRETS, **{k: scan.PERSONAL[k] for k in ("home folder", "private folder", "e-mail address", "device name with its number")}}


def look(path):
    """Every file in the download, as it leaves this computer. True if nothing was found."""
    before, words = len(scan.bad), scan.private_words()
    with zipfile.ZipFile(path) as z:
        entries = [i for i in z.infolist() if not i.is_dir()]
        for i in entries:
            name = i.filename
            if scan.PRIVATE_FILES.search(name): scan.finding("a private kind of file", name)
            # Made by a Mac for its own file system. Unpacked by another program they lie inside the app and break its signature.
            if "__MACOSX/" in name or name.rsplit("/", 1)[-1].startswith(("._", ".DS_Store")): scan.finding("a leftover of the Finder", name)
            data = z.read(i)
            text = b"\0" not in data
            scan.look(data, name, words, {**scan.SECRETS, **scan.PERSONAL} if text else IN_PROGRAMS)
        if not any(re.search(r"(?:^|/)LICENSE(?:\.txt)?$", i.filename) for i in entries): scan.finding("a missing file", "LICENSE")
    found = len(scan.bad) - before
    print(f"{path}: {len(entries)} files, {found} findings")
    return not found


def image(kind, source):
    """The files of one build, only if they are what the build made from the source as it is now."""
    folder = ROOT / f"build-{kind}"
    try: kit = json.loads((folder / "kit.json").read_text())
    except (OSError, ValueError): sys.exit(f"There is no finished {kind} image. Run: tools/build.sh {kind}")
    if kit["kind"] != kind or kit["source"] != source: sys.exit(f"build-{kind} was not made from this source. Run: tools/build.sh {kind}")
    for f in kit["files"]:
        if hashlib.sha256((folder / f["file"]).read_bytes()).hexdigest() != f["sha256"]: sys.exit(f"{f['file']} in build-{kind} was changed. Run: tools/build.sh {kind}")
    return [f"build-{kind}/kit.json", *(f"build-{kind}/{f['file']}" for f in kit["files"])]


def firmware():
    if subprocess.run(["git", "status", "--porcelain", "--", "."], cwd=ROOT, capture_output=True, check=True, text=True).stdout.strip():
        sys.exit("There are changes that are not committed. A download must come from a commit that others can see.")
    source = size_gate.source_digest()
    names = {n: n for n in [*image("release", source), *image("selftest", source), *TOOLS, "LICENSE", "NOTICES.md", "version.txt"]}
    names |= {f"licenses/{p.name}": f"licenses/{p.name}" for p in (ROOT / "licenses").iterdir()}
    names["docs/INSTALL.md"] = "INSTALL.md"
    OUT.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(OUT, "w", zipfile.ZIP_DEFLATED) as z:
        for name, inside in sorted(names.items()):
            # One fixed date and one kind of rights: the same source gives the same download, and no time zone of the owner.
            i = zipfile.ZipInfo(f"{TOP}/{inside}", (2026, 1, 1, 0, 0, 0))
            i.external_attr, i.compress_type = (0o755 if name == "tools/deploy.py" else 0o644) << 16, zipfile.ZIP_DEFLATED
            z.writestr(i, (ROOT / name).read_bytes())
    if not look(OUT):
        OUT.unlink()
        sys.exit("NOT READY: the download was deleted.")
    print(f"SHA-256 {hashlib.sha256(OUT.read_bytes()).hexdigest()}\nReady, not published. Next: docs/RELEASE.md")


if __name__ == "__main__":
    if sys.argv[1:] == ["firmware"]: firmware()
    elif len(sys.argv) == 3 and sys.argv[1] == "look": sys.exit(not look(sys.argv[2]))
    else: sys.exit(__doc__)
