#!/usr/bin/env python3
"""Tests tools/deploy.py against the pretend board: right cases, wrong cases, and every call to the board failing once.

    python3 tests/deploy/run.py [part of a name] [--parts 8]        rubric S8-02, S8-03, S8-05, S8-07, S8-08

Needs build-host/recorder_sim. The images are small stand-ins, made here. Opens no serial device: every scenario has its own
folder with its own pretend board. The long steps with the running simulator are the rehearsal in docs/DEPLOY.md.
"""
import argparse, concurrent.futures, hashlib, importlib.util, json, os, pathlib, random, re, shutil, stat, subprocess, sys, tempfile, time

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
if not (ROOT / ".tools/pyenv/bin/python").exists():    # which tools/deploy.py takes by itself
    for name in ("esptool", "serial"):
        if importlib.util.find_spec(name) is None: sys.exit(f"This Python lacks {name}. Start this from a shell in which ESP-IDF is active (docs/GUIDE.md).")
sys.path.insert(0, str(ROOT / "tools"))
CASES = {}


def case(f):
    CASES[f.__name__] = f
    return f


class Bench:
    """One pretend board and the steps taken with it."""

    def __init__(self, folder, **board):
        self.f = folder
        self.log = []
        self.run("check")                            # makes the board
        self.set(**board)

    def set(self, **changes):
        p = self.f / "board.json"
        p.write_text(json.dumps({k: v for k, v in {**json.loads(p.read_text()), **changes}.items() if v is not None}))

    def run(self, *step, env=None, tool=ROOT / "tools/deploy.py"):
        r = subprocess.run([sys.executable, str(tool), *step, "--rehearse", str(self.f)], capture_output=True, text=True, timeout=120, env=env)
        self.log.append((step, r.returncode, r.stdout + r.stderr))
        assert "Traceback" not in r.stderr, r.stderr[-600:]
        return r.returncode, r.stdout

    def good(self, *step, **k):
        code, out = self.run(*step, **k)
        assert code == 0, f"{step} should succeed: {out}"
        return out

    def stops(self, words, *step, **k):
        code, out = self.run(*step, **k)
        assert code != 0 and "STOPPED" in out + "STOPPED" * ("Another program" in out), f"{step} should stop: {code} {out}"
        assert re.search(words, out, re.S), f"{step}: expected /{words}/ in: {out}"
        return out

    def calls(self):
        return (self.f / "calls.log").read_text().splitlines()

    def writes(self):
        return [c for c in self.calls() if re.search(r"write-flash|erase|burn|efuse", c)]

    def flash(self):
        return (self.f / "flash.bin").read_bytes()

    def state(self, **changes):
        p = self.f / "backups/020000000001.json"
        p.write_text(json.dumps({**json.loads(p.read_text()), **changes}))

    def tested(self, **more):
        """As after a good self-test; the test itself is a scenario of its own."""
        self.state(selftest={"passed": True, "card": "empty"}, **({"verifiedSource": "s1"} if more.get("verified") else {}), **more)

    def backups(self):
        return sorted((self.f / "backups").glob("*.bin"))


# ---- S8-02 -------------------------------------------------------------------------------------------------------------
@case
def check_finds_one(b):
    out = b.good("check")
    assert "02:00:00:00:00:01" in out and "8 MB flash" in out and not b.writes()

@case
def check_no_board(b): b.set(ports=[]), b.stops("No Recorder found", "check")

@case
def check_two_boards(b):
    b.set(ports=["/dev/cu.a", "/dev/cu.b"])
    before = len(b.calls())
    b.stops("do not choose", "check"), b.stops("do not choose", "restore"), b.stops("not a connected", "check", "--port", "/dev/cu.c")
    assert len(b.calls()) == before, "something was asked of a board that nobody chose"
    b.good("check", "--port", "/dev/cu.b")
    assert "/dev/cu.b" in b.calls()[-1]

@case
def check_wrong_chip(b): b.set(chip="ESP32-C6"), b.stops("ESP32-C6", "check")
def check_other_s3_board(b): b.set(chip="ESP32-S3"), b.stops("A Recorder has an ESP32-S3-PICO-1", "check")
@case
def check_small_flash(b): b.set(flash="4MB"), b.stops("4MB", "check")
@case
def check_no_psram(b): b.set(psram="No PSRAM"), b.stops("PSRAM", "check")
@case
def check_port_in_use(b): b.set(busy=True), b.stops("another program", "check")
@case
def check_locked_board(b): b.set(locked=True), b.stops("signed or encrypted", "check")

@case
def one_user_at_a_time(b):
    (b.f / "lock").write_text(f"{os.getpid()} somebody\n")
    b.stops("Another program", "check")
    (b.f / "lock").write_text("999999 gone\n")
    b.good("check")


# ---- S8-03 -------------------------------------------------------------------------------------------------------------
@case
def backup_normal(b):
    b.good("check")
    out = b.good("backup")
    file, = b.backups()
    assert file.read_bytes() == b.flash() and "ORIGINAL" in file.name and "ORIGINAL" in out and "passwords" in out
    for p in (file, pathlib.Path(f"{file}.json")): assert stat.S_IMODE(p.stat().st_mode) == 0o600, p
    assert stat.S_IMODE((b.f / "backups").stat().st_mode) == 0o700
    assert sum("read-flash" in c for c in b.calls()) == 2 and not b.writes()
    time.sleep(1.1)
    b.good("backup")
    assert len(b.backups()) == 2 and sum("ORIGINAL" in x.name for x in b.backups()) == 1 and file.read_bytes() == b.flash()

@case
def backup_needs_check(b):
    (b.f / "backups/020000000001.json").unlink()
    b.stops("deploy.py check", "backup")

@case
def backup_readings_differ(b): b.set(unsteady=True), b.stops("differ", "backup"), no_rest(b)
@case
def backup_too_short(b): b.set(short=True), b.stops("too short", "backup"), no_rest(b)

@case
def backup_disk_full(b):
    # A small disk image would need rights of the system; a tool that sees no space takes the same path in the program.
    b.stops("free space", "backup", tool=changed(b, "shutil.disk_usage(folder).free", "0")), no_rest(b)
    b.stops("No space left", "backup", tool=changed(b, 'board.esptool("--after", "no-reset" if not i', 'raise OSError(28, "No space left on device"); board.esptool("--after", "no-reset" if not i')), no_rest(b)

@case
def backup_after_our_image_is_not_the_original(b):
    b.good("backup"), b.tested()
    b.run("install", "release")                      # refused, nothing written
    b.state(ours=True)
    for x in b.backups(): x.unlink()
    out = b.good("backup")
    assert "ORIGINAL" not in out and "ORIGINAL" not in b.backups()[0].name
    b.stops("ORIGINAL backup is damaged or missing", "restore")

def no_rest(b):
    left = [p.name for p in (b.f / "backups").iterdir() if p.name != "020000000001.json"]
    assert not left, left

def changed(b, old, new):
    """The tool with one line replaced, beside the real one so that its paths stay right."""
    text = (ROOT / "tools/deploy.py").read_text()
    assert old in text
    p = b.f / f"tools-{abs(hash(new))}" / "deploy.py"
    p.parent.mkdir(exist_ok=True)
    p.write_text(text.replace(old, new, 1).replace("pathlib.Path(__file__).resolve().parent.parent", f"pathlib.Path({str(ROOT)!r})").replace("import argparse,", f"import sys; sys.path.insert(0, {str(ROOT / 'tools')!r})\nimport argparse,", 1))
    return p


# ---- S8-05 -------------------------------------------------------------------------------------------------------------
@case
def nothing_is_written_out_of_order(b):
    b.stops("deploy.py backup", "selftest"), b.stops("deploy.py backup", "install", "dev"), b.stops("deploy.py backup", "restore")
    b.good("backup")
    b.stops("deploy.py selftest", "install", "dev"), b.stops("deploy.py selftest", "install", "release"), b.stops("install dev", "verify")
    b.state(selftest={"passed": False, "card": "empty"}), b.stops("has not passed", "install", "dev")
    b.state(selftest={"passed": True, "card": "files"}), b.stops("files on the card", "install", "dev")
    b.tested(), b.stops("Say which image", "install")
    assert not b.writes()

@case
def a_version_goes_straight_to_the_recorder(b):
    """Without the development image and its checks, and it says so. Only the program is written, never the settings or the card."""
    b.good("backup"), b.tested(ours=True)
    before = len(b.writes())
    out = b.good("install", "release")
    assert "not checked on a Recorder" in out and "card stay" in out, out
    written = b.writes()[before:]
    assert len(written) == 1 and "write-flash" in written[0] and "0x9000" not in written[0], written

@case
def another_board_has_its_own_steps(b):
    b.good("backup"), b.tested()
    b.set(mac="02:00:00:00:00:02")
    b.stops("deploy.py backup", "install", "dev"), b.stops("deploy.py check", "backup"), b.stops("deploy.py backup", "restore")
    b.stops("deploy.py backup", "restore", "--backup", str(b.backups()[0]))
    b.good("check"), b.good("backup")
    other = next(x for x in b.backups() if "000001" in x.name)
    b.stops("not an undamaged backup of this board", "restore", "--backup", str(other))
    assert not b.writes()

@case
def wrong_or_changed_images(b):
    import deploy
    before, real, deploy.IMAGES = deploy.IMAGES, pathlib.Path(os.environ["REHEARSAL_IMAGES"]), b.f / "copy"
    try:
        for kind, file in (("dev", "recorder.bin"), ("dev", "bootloader/bootloader.bin"), ("release", "recorder.bin")):
            shutil.rmtree(deploy.IMAGES, ignore_errors=True)
            for k in ("dev", "release"):
                kit = json.loads((real / f"build-{k}/kit.json").read_text())
                for name in ["kit.json", *(x["file"] for x in kit["files"])]:
                    (deploy.IMAGES / f"build-{k}" / name).parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy(real / f"build-{k}" / name, deploy.IMAGES / f"build-{k}" / name)
            assert len(deploy.image(kind)) == 4
            p = deploy.IMAGES / f"build-{kind}" / file
            data = bytearray(p.read_bytes()); data[len(data) // 2] ^= 1; p.write_bytes(data)
            refused(deploy, kind, "not the file the build made")
            p.unlink(), refused(deploy, kind, "not the file the build made")
        shutil.copy(deploy.IMAGES / "build-dev/kit.json", deploy.IMAGES / "build-release/kit.json"), refused(deploy, "release", "another kind")
        (deploy.IMAGES / "build-dev/kit.json").write_text("{"), refused(deploy, "dev", "no finished")
        # A kit that agrees with itself but holds a program for another chip.
        kit = json.loads((real / "build-dev/kit.json").read_text())
        p = deploy.IMAGES / "build-dev/recorder.bin"
        data = bytearray((real / "build-dev/recorder.bin").read_bytes()); data[12] = 5; p.write_bytes(data)
        shutil.copy(real / "build-dev/bootloader/bootloader.bin", deploy.IMAGES / "build-dev/bootloader/bootloader.bin")
        for x in kit["files"]:
            if x["file"] == "recorder.bin": x["sha256"] = deploy.digest(p)
        (deploy.IMAGES / "build-dev/kit.json").write_text(json.dumps(kit)), refused(deploy, "dev", "not an image of this project")
    finally:
        deploy.IMAGES = before

def refused(deploy, kind, words):
    try: deploy.image(kind)
    except deploy.Stop as e: assert words in str(e), e
    else: raise AssertionError(f"{kind} image was accepted")

@case
def no_command_can_burn_a_fuse(b):
    for f in ("tools/deploy.py", "tools/device_checks.py"):
        assert not re.search(r"espefuse|burn", (ROOT / f).read_text()), f


# ---- S8-07 -------------------------------------------------------------------------------------------------------------
@case
def restore_normal(b):
    b.good("backup")
    old = b.flash()
    (b.f / "flash.bin").write_bytes(b"\x55" * len(old)), b.state(ours=True, running="dev", dev="x")
    assert "byte for byte" in b.good("restore")
    assert b.flash() == old
    assert not list((b.f / "backups").glob("*.part*"))
    b.stops("install dev", "verify")

@case
def restore_damaged_backup(b):
    b.good("backup")
    file, = b.backups()
    data = bytearray(file.read_bytes()); data[5_000_000] ^= 1; file.write_bytes(data)
    b.stops("no complete backup", "restore"), b.stops("no complete backup", "restore", "--backup", str(file))
    file.write_bytes(data[:-1]), b.stops("no complete backup", "restore")
    b.tested(), b.stops("no complete backup", "install", "dev")
    assert not b.writes()


@case
def a_later_backup_never_becomes_the_original(b):
    b.good("backup")
    file, = b.backups()
    file.write_bytes(b"")                            # damaged after our firmware went in
    b.state(ours=True)
    b.stops("would not contain the old one", "restore")
    b.good("backup")
    later, = [x for x in b.backups() if "ORIGINAL" not in x.name]
    out = b.good("restore", "--backup", str(later))
    assert "not the ORIGINAL" in out and "old state" not in out
    time.sleep(1.1)                                  # the names of backups count seconds
    assert "ORIGINAL" not in b.good("backup")


# ---- S8-08: every call to the board fails once, in each way ------------------------------------------------------------
def prepare(b, step):
    b.good("check")
    if step == ("backup",): return
    b.good("backup"), b.tested(dev="x", verified="x")
    if step == ("selftest",): b.state(selftest=None)

NEXT = {("check",): None, ("backup",): ("selftest",), ("selftest",): ("install", "dev"), ("install", "dev"): ("verify",), ("install", "release"): ("verify",), ("restore",): ("install", "dev")}
COUNT = {("check",): 2, ("backup",): 3, ("selftest",): 4, ("install", "dev"): 4, ("install", "release"): 4, ("restore",): 3}

def broken(step, call, how):
    def f(b):
        prepare(b, step)
        old = b.flash()
        if step == ("check",): (b.f / "backups/020000000001.json").unlink()
        (b.f / "fault.json").write_text(json.dumps({"call": call, "how": how}))
        first = len(b.calls())
        out = b.stops(r"[Rr]epeat this step|this step again", *step)
        assert not (b.f / "fault.json").exists(), "the fault was not reached"
        assert len(b.calls()) == first + call, "it went on after the failure"
        assert not (b.f / "lock").exists()
        if step == ("check",):
            b.stops("deploy.py check", "backup")
        elif step == ("backup",):
            no_rest(b), b.stops("deploy.py backup", "selftest")
        else:
            b.stops("deploy.py|install dev", *NEXT[step]) if step == ("selftest",) or call > 1 else None      # the first call only looks: nothing has changed yet
        # Again, and to the end where no running board is needed; the old state is always one step away.
        if step in (("check",), ("backup",), ("restore",)): b.good(*step)
        if step != ("check",) and step != ("backup",):
            b.good("restore")
            assert b.flash() == old
    f.__name__ = f"broken_{'_'.join(step)}_{call}_{how}"
    return f

for step, count in COUNT.items():
    for call in range(1, count + 1):
        for how in ("error", "hang", "cut"):
            case(broken(step, call, how))


@case
def the_number_of_calls_is_known(b):
    """So that a new call cannot go untested."""
    for step, count in COUNT.items():
        if step in (("selftest",), ("install", "dev"), ("install", "release")): continue
        b.good("check") if step != ("check",) else None
        before = len(b.calls())
        b.good(*step)
        assert len(b.calls()) == before + count, f"{step}: {len(b.calls()) - before} calls"
    b.tested(dev="x", verified="x"), b.state(ours=None)
    before = len(b.calls())
    b.good("install", "release")
    assert len(b.calls()) == before + 4
    assert b.calls()[-3].split()[-3:] == ["erase-region", "0x9000", "0x10000"]
    assert "erase" not in " ".join(b.calls()[-2:])

@case
def every_step_can_be_repeated(b):
    b.good("backup"), b.tested(dev="x", verified="x", ours=True)
    for _ in range(3): b.good("install", "release")
    b.stops("install dev", "verify")                     # the release image cannot be verified ...
    b.good("install", "dev")
    assert "not checked on a Recorder" in b.good("install", "release")   # ... and a new development image starts without a result

@case
def only_the_checked_source_counts_as_checked(b):
    b.good("backup"), b.tested(dev="x", verified="x", ours=True), b.state(verifiedSource="another")
    said = "passed the checks on a Recorder"
    assert said not in b.good("install", "release")
    b.state(verifiedSource="unknown")
    assert said not in b.good("install", "release", tool=changed(b, '.get("source", "unknown")', '.get("nothing", "unknown")'))
    b.state(verifiedSource="s1")
    assert said in b.good("install", "release")
    # A development image that is written but does not answer is still the one on the board: what is checked next is its source.
    b.state(source="another", verifiedSource="another"), b.stops("does not answer|no pseudo terminal", "install", "dev", tool=changed(b, 'link.ask("STATUS?", "[Status]", 30)', "None"))
    now = json.loads((b.f / "backups/020000000001.json").read_text())
    assert now["source"] == "s1" and "verified" not in now and "verifiedSource" not in now

@case
def commands_run_as_the_page_says(b):
    root = pathlib.Path(__file__).resolve().parents[2]
    page = (root / "docs/DEPLOY.md").read_text() + (root / "docs/VALIDATE.md").read_text() + (root / "docs/GUIDE.md").read_text()
    for name in sorted(set(re.findall(r"(?<![\w/-])tools/[a-z_/]+\.(?:py|sh)", page))):
        assert re.search(r"(python3?|\$P|bash) " + re.escape(name), page) or os.access(root / name, os.X_OK), f"{name} cannot be started"
    said = page + (root / "tools/deploy.py").read_text() + (root / "tools/device_checks.py").read_text()
    assert "press RESET" not in said, "the board has no such button"

@case
def a_script_must_say_that_it_means_a_real_recorder(b):
    # The answer comes before any port is listed; an empty home folder shows that nothing else was made either.
    r = subprocess.run([sys.executable, str(ROOT / "tools/deploy.py"), "check"], capture_output=True, text=True, timeout=60, stdin=subprocess.DEVNULL, env={**os.environ, "HOME": str(b.f)})
    assert r.returncode == 1 and "no person sits at this terminal" in r.stdout, r.stdout + r.stderr
    assert not (b.f / "Recorder-Backups").exists()


@case
def missing_tools_are_named_first(b):
    (b.f / "lean").mkdir()
    copy = changed(b, 'importlib.util.find_spec(n) is None', 'n == "serial"')
    b.stops("lacks serial.*come with ESP-IDF", "check", tool=copy)
    b.stops("no finished dev image", "check", tool=changed(b, 'for kind in ("selftest", "dev", "release"):', 'IMAGES_GONE = globals().update(IMAGES=pathlib.Path("/nowhere"))\n    for kind in ("dev",):'))
    assert not b.writes()


@case
def a_silent_board_during_verify(b):
    b.good("backup"), b.tested(running="dev", dev="now")
    b.stops("did not do what was expected: the board does not answer.*Wait 10 seconds", "verify", tool=changed(b, "        path, bad, skipped = device_checks.run(link, board.world, only=args.only, short=not args.full)", "        raise AssertionError('the board does not answer')"))
    b.stops("No such check", "verify", tool=changed(b, "        path, bad, skipped = device_checks.run(link, board.world, only=args.only, short=not args.full)", "        raise SystemExit('No such check. There are: start')"))
    assert "not checked on a Recorder" in b.good("install", "release")


@case
def advice_for_the_long_check(b):
    """The short check says when a part changed that it cannot judge."""
    root = b.f / "advice"
    program = """
import pathlib, subprocess, sys
sys.path.insert(0, sys.argv[1]); root = pathlib.Path(sys.argv[2]); root.mkdir()
import deploy, performance
git = lambda *a: subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@example.com", "-c", "core.hooksPath=/dev/null", *a], cwd=root, check=True, capture_output=True, text=True).stdout.strip()
def put(name, text): (root / name).parent.mkdir(parents=True, exist_ok=True); (root / name).write_text(text)
git("init", "-q"); put("app/rest.cpp", "1"); put("core/ui/home.cpp", "1"); git("add", "."); git("commit", "-qm", "1"); commit = git("rev-parse", "--short", "HEAD")
rows = []; performance.load = lambda path: rows
assert "none has passed" in deploy.long_check_advised(root)[0]
rows.append({"good": True, "commit": commit, "short": True, "date": "d"}); assert "none has passed" in deploy.long_check_advised(root)[0]
rows.append({"good": True, "commit": commit, "date": "d"}); assert deploy.long_check_advised(root) == []
put("core/ui/home.cpp", "2"); assert deploy.long_check_advised(root) == []
put("app/rest.cpp", "2"); assert "app/rest.cpp" in "".join(deploy.long_check_advised(root))
rows[-1]["commit"] = "0000000"; assert "no longer knows" in deploy.long_check_advised(root)[0]
"""
    r = subprocess.run([sys.executable, "-c", program, str(ROOT / "tools"), str(root)], capture_output=True, text=True)
    assert r.returncode == 0, r.stderr[-600:]


@case
def silent_board_after_installation(b):
    b.good("backup"), b.tested()
    b.stops("does not answer|no pseudo terminal", "install", "dev", tool=changed(b, 'link.ask("STATUS?", "[Status]", 30)', "None"))
    b.stops("went silent", "selftest", tool=changed(b, "quiet = time.time() + 90\n        while", "quiet = 0\n        while"))
    b.stops("has not passed", "install", "dev")


def stand_ins(root):
    """The three kits as tools/build.sh leaves them, with random content behind a correct header."""
    chance = random.Random(2)
    for kind in ("dev", "release", "selftest"):
        files = []
        for offset, name, size in (("0x0", "bootloader/bootloader.bin", 21000), ("0x8000", "partition_table/partition-table.bin", 3072),
                                   ("0xf000", "ota_data_initial.bin", 8192), ("0x20000", "recorder.bin", 300000)):
            data = bytearray(chance.randbytes(size))
            if name == "recorder.bin":
                data[0], data[12:14], data[80:112] = 0xE9, (9).to_bytes(2, "little"), b"recorder".ljust(32, b"\0")
            p = root / f"build-{kind}" / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(data)
            files.append({"offset": offset, "file": name, "sha256": hashlib.sha256(data).hexdigest()})
        (root / f"build-{kind}/kit.json").write_text(json.dumps({"kind": kind, "chip": "ESP32-S3", "project": "recorder", "version": "0.0.0", "source": "s1", "files": files}))


def main():
    a = argparse.ArgumentParser()
    a.add_argument("only", nargs="?", default="")
    a.add_argument("--parts", type=int, default=6)
    args = a.parse_args()
    begun, bad = time.time(), 0
    images = pathlib.Path(tempfile.mkdtemp(prefix="deploy-images-"))
    os.environ["REHEARSAL_IMAGES"] = str(images)
    stand_ins(images)
    def one(name):
        folder = pathlib.Path(tempfile.mkdtemp(prefix="deploy-"))
        try:
            CASES[name](Bench(folder))
            return name, None
        except (AssertionError, Exception) as e:
            return name, f"{e.__class__.__name__}: {e}"
        finally:
            shutil.rmtree(folder, ignore_errors=True)
    names = [n for n in CASES if args.only in n]
    with concurrent.futures.ThreadPoolExecutor(args.parts) as pool:
        for name, error in pool.map(one, names):
            if error: bad += 1
            print(f"{'FAIL' if error else 'PASS'} {name}" + (f"\n     {error[:900]}" if error else ""))
    shutil.rmtree(images, ignore_errors=True)
    print(f"{len(names)} scenarios, {bad} failed, {time.time() - begun:.0f} s")
    return 1 if bad or not names else 0


if __name__ == "__main__":
    sys.exit(main())
