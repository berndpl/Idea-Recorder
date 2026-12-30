#!/usr/bin/env python3
"""The commit hooks of this repository, in a throwaway repository: private things are stopped, ordinary changes pass.

The planted secrets are invented and put together while running, so that this file itself passes the scan."""
import os, pathlib, shutil, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
TOP = ROOT.parent.parent
failed = 0


def check(ok, what):
    global failed
    failed += not ok
    print("ok  " if ok else "FAIL", what)


with tempfile.TemporaryDirectory() as t:
    t = pathlib.Path(t)
    # GIT_*: inside a hook these point at the real repository, which must stay out of this test.
    env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")} | {"GIT_CONFIG_GLOBAL": "/dev/null", "GIT_CONFIG_SYSTEM": "/dev/null"}
    git = lambda *a: subprocess.run(["git", "-c", "user.name=Test", "-c", "user.email=test@example.com", *a], cwd=t, env=env, capture_output=True, text=True)
    git("init", "-q")
    shutil.copytree(TOP / ".githooks", t / ".githooks")
    (t / "Device/Firmware/tools").mkdir(parents=True)
    shutil.copy2(ROOT / "tools/scan.py", t / "Device/Firmware/tools/scan.py")
    git("config", "core.hooksPath", ".githooks")

    def commit(files, message="Change"):
        for name, text in files.items():
            (t / name).parent.mkdir(parents=True, exist_ok=True), (t / name).write_text(text)
        git("add", "-f", *files)
        r = git("commit", "-m", message)
        git("reset", "-q")
        for name in files: (t / name).unlink(missing_ok=True)
        if r.returncode == 0: git("checkout", "--", ".")
        return r.returncode == 0, r.stdout + r.stderr

    check(commit({"notes.md": "An invented note about a lighthouse.\n"})[0], "an ordinary change passes")
    key = "sk-" + "Zq7" * 12
    planted = {"an API key": f"key = {key}\n", "a home folder": "/Users" + "/somebody/x\n", "an e-mail address": "somebody" + "@" + "mailhost.com\n",
               "a device address": ":".join(["7C", "DF", "A1", "12", "34", "56"]) + "\n", "a private network address": "10.44" + ".3.9\n"}
    for what, text in planted.items():
        ok, out = commit({"a folder/file é.txt": text})
        check(not ok and "Commit stopped" in out, f"{what} is stopped, also in a name with a space and an accent")
        check(text.strip() not in out, f"{what} is not repeated in the output")
    for name in ("References/x.md", ".local/test.env", "take.wav", "app/dist.p12", "app/.env", "Voice.M4A"):
        check(not commit({name: "x\n"})[0], f"{name} is stopped by its name, even when added by force")
    for name in ("build-dev/x.txt", "app/recorder.bin", "node_modules/a/index.js", "run.log", "fonts/Some.ttf"):
        check(not commit({name: "x\n"})[0], f"{name} is stopped: it can be made or downloaded again")
    check(not commit({"large.txt": "invented\n" * 250000})[0], "a file over 2 MB is stopped")
    check(commit({"docs/rebuild.md": "x\n", "core/binary.cpp": "int x;\n"})[0], "source with a similar name passes")
    check(not commit({"b.md": "fine\n"}, f"Use {key}")[0], "a key in the commit message is stopped")
    borrowed = {"Device/Firmware/core/x.cpp": "// Adapted from an invented library\nint x;\n"}
    ok, out = commit(borrowed)
    check(not ok and "NOTICES.md does not list: core/x.cpp line 1" in out, "code with a credit that the notices do not list is stopped")
    check(commit(borrowed | {"Device/Firmware/NOTICES.md": "| Someone | `core/x.cpp` |\n"})[0], "the same code passes together with its notice")
    check(commit({"y.md": "Adapted from an invented text\n"})[0], "the check for credits looks at code only")
    (t / ".local").mkdir(exist_ok=True), (t / ".local/private-words.txt").write_text("Quillfeather\n")
    check(not commit({"c.md": "Lunch with Quillfeather\n"})[0], "a word from the private list is stopped")
    (t / "d.md").write_text(key), git("add", "d.md"), (t / "d.md").write_text("clean again\n")
    check(git("commit", "-m", "x").returncode != 0, "what is staged counts, not what is on disk")
    git("reset", "-q"), (t / "d.md").unlink()
    # An old sound file from before the hooks may move, and nothing else gets in that way.
    (t / "old").mkdir(), (t / "old/tone.mp3").write_text("an invented tone\n" * 20), (t / "old/harmless.txt").write_text("other content\n" * 20)
    git("add", "-f", "old"), git("-c", "core.hooksPath=/dev/null", "commit", "-qm", "Before the hooks")

    def move(change):
        change(), git("add", "-A", "-f", "old", "new")
        r = git("commit", "-m", "Move")
        if r.returncode: git("reset", "-q", "--hard")
        shutil.rmtree(t / "new", ignore_errors=True) if r.returncode else None
        return r.returncode == 0

    def to(old, new, more=""):
        (t / "new").mkdir(exist_ok=True), shutil.move(t / old, t / new)
        if more: (t / new).write_text((t / new).read_text() + more)
    check(not move(lambda: to("old/tone.mp3", "new/tone.mp3", "changed\n")), "a sound file that moves and changes is stopped")
    check(not move(lambda: to("old/harmless.txt", "new/voice.wav")), "a file that becomes a sound file by its new name is stopped")
    check(not move(lambda: ((t / "new").mkdir(exist_ok=True), shutil.copy(t / "old/tone.mp3", t / "new/copy.mp3"))), "a copy of a sound file is stopped")
    check(not move(lambda: (to("old/tone.mp3", "new/tone.mp3"), (t / "new/voice.m4a").write_text("a new recording\n"))), "a new recording next to a moved file is stopped")
    check(move(lambda: to("old/tone.mp3", "new/tone.mp3")), "a sound file that only moves passes")
    git("rm", "-q", "notes.md")
    check(git("commit", "-m", "Remove").returncode == 0, "deleting a file passes")
print(f"{failed} failed")
sys.exit(bool(failed))
