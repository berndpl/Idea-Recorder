#!/usr/bin/env python3
"""tools/download.py and the installer as a stranger gets them: packed from a throwaway copy, unpacked, used with the pretend board.

The images are the small stand-ins of tests/deploy/run.py. Opens no serial device. The planted secrets are invented and put together
while running, so that this file itself passes the scan."""
import json, os, pathlib, shutil, subprocess, sys, tempfile, zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOP = ROOT.parent.parent
sys.path.insert(0, str(ROOT / "tests/deploy"))
import run as deploy_tests
failed = 0


def check(ok, what, out=""):
    global failed
    failed += not ok
    print("ok  " if ok else "FAIL", what, "" if ok else f"\n{out[-900:]}")


with tempfile.TemporaryDirectory() as t:
    t = pathlib.Path(t)
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_") and k != "REHEARSAL_IMAGES"} | {"GIT_CONFIG_GLOBAL": "/dev/null", "GIT_CONFIG_SYSTEM": "/dev/null"}

    def go(*a, cwd):
        r = subprocess.run([str(x) for x in a], cwd=cwd, env=env, capture_output=True, text=True, timeout=120)
        return r.returncode, r.stdout + r.stderr

    copy = t / "project"
    names = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "Device/Firmware", ".gitignore"], cwd=TOP, capture_output=True, check=True).stdout.decode().split("\0")
    for name in names:
        if name and (TOP / name).is_file():
            (copy / name).parent.mkdir(parents=True, exist_ok=True), shutil.copy2(TOP / name, copy / name)
    go("git", "init", "-q", cwd=copy), go("git", "add", "-A", cwd=copy)
    go("git", "-c", "user.name=Test", "-c", "user.email=test@example.com", "commit", "-qm", "All", cwd=copy)
    here = copy / "Device/Firmware"
    pack = lambda: go(sys.executable, "tools/download.py", "firmware", cwd=here)
    file = here / "out/downloads/Idea-Recorder-firmware.zip"

    code, out = pack()
    check(code != 0 and "no finished release image" in out, "without a build there is no download", out)
    deploy_tests.stand_ins(here)
    code, out = pack()
    check(code != 0 and "not made from this source" in out, "images of another source are refused", out)
    source = go(sys.executable, "tools/size_gate.py", "--source", cwd=here)[1].strip()
    for kind in ("release", "selftest"):
        kit = here / f"build-{kind}/kit.json"
        kit.write_text(json.dumps(json.loads(kit.read_text()) | {"source": source}))
    code, out = pack()
    check(code == 0 and file.exists(), "a download is made", out)
    first = file.read_bytes()
    pack()
    check(file.read_bytes() == first, "the same source gives the same download")
    (here / "version.txt").write_text("9.9.9\n")
    code, out = pack()
    check(code != 0 and "not committed" in out, "changes that are not committed are refused", out)

    (t / "first.zip").write_bytes(first)
    with zipfile.ZipFile(t / "first.zip") as z: z.extractall(t / "unpacked")
    kit = t / "unpacked/Idea-Recorder-firmware"
    inside = {str(p.relative_to(kit)) for p in kit.rglob("*") if p.is_file()}
    check({"INSTALL.md", "LICENSE", "NOTICES.md", "licenses/lwip.txt", "build-release/recorder.bin", "build-selftest/recorder.bin"} <= inside and not any("build-dev" in n for n in inside),
          "it holds guide, licenses and the two images", str(sorted(inside)))

    # The pretend board is no part of the download.
    (kit / "tests/deploy").mkdir(parents=True), shutil.copy2(ROOT / "tests/deploy/pretend_board.py", kit / "tests/deploy")
    board = t / "board"
    step = lambda *a: go(sys.executable, "tools/deploy.py", *a, "--rehearse", board, cwd=kit)
    code, out = step("check")
    check(code == 0 and "Next: python3 tools/deploy.py backup" in out, "check works without the development image", out)
    code, out = step("backup")
    check(code == 0 and "ORIGINAL" in out, "backup", out)
    code, out = step("install", "release")
    check(code != 0 and "self-test has not passed" in out, "install waits for the self-test", out)
    state = board / "backups/020000000001.json"          # the self-test itself needs the simulator, see docs/DEPLOY.md
    state.write_text(json.dumps(json.loads(state.read_text()) | {"selftest": {"passed": True, "card": "empty"}}))
    code, out = step("install", "release")
    data = (kit / "build-release/recorder.bin").read_bytes()
    check(code == 0 and (board / "flash.bin").read_bytes()[0x20000:0x20000 + len(data)] == data, "install writes the image of the download", out)
    for words in (("install", "dev"), ("verify",)):
        code, out = step(*words)
        check(code != 0 and "build.sh" not in out, f"{' '.join(words)} says that it is not in the download", out)
    code, out = step("restore")
    check(code == 0 and "old state is back" in out, "restore", out)
    (kit / "build-release/recorder.bin").write_bytes(data[:-1] + b"x")
    code, out = step("check")
    check(code != 0 and "Unpack the download again" in out, "a damaged download is refused", out)

    planted = {"a key": b"\0sk-" + b"Zq7" * 12, "a home folder": b"\0/Users" + b"/somebody/x\0", "an e-mail address": b"somebody" + b"@" + b"mailhost.com"}
    for what, data in planted.items():
        with zipfile.ZipFile(t / "planted.zip", "w") as z: z.writestr("App/LICENSE.txt", "x"), z.writestr("App/program", data)
        code, out = go(sys.executable, "tools/download.py", "look", t / "planted.zip", cwd=here)
        check(code != 0 and "App/program" in out and data.strip(b"\0").decode() not in out, f"{what} in a download is found and not repeated", out)
    for name in ("App/._program", "App/x.p12"):
        with zipfile.ZipFile(t / "planted.zip", "w") as z: z.writestr("App/LICENSE.txt", "x"), z.writestr(name, "x")
        check(go(sys.executable, "tools/download.py", "look", t / "planted.zip", cwd=here)[0] != 0, f"{name} is found")

print(f"{failed} failed")
sys.exit(bool(failed))
