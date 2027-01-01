#!/usr/bin/env python3
"""Brings the firmware to one Recorder, step by step. See docs/DEPLOY.md.

    First installation on a board:  tools/deploy.py check | backup | selftest | install release
    Every later version:            tools/deploy.py install release
    Only when wanted:               tools/deploy.py install dev | verify | restore

An installation writes only the program: notes and other files on the card stay. The checks on a real Recorder (install dev, then
verify) are a separate choice, not a condition. The owner decided so on 2026-12-26: a Recorder in use never has an empty card.

Every step checks the one before it, says in plain words what happened, and ends with an error code if anything is wrong.
Running a step again is safe. Options: --port (only if several boards are connected), --backup FILE (restore),
--full (verify: 40 minutes instead of about 5; verify says when it is advised). With notes on the card, verify runs only what writes
nothing there.
--rehearse FOLDER uses a pretend board in that folder (tests/deploy/pretend_board.py) and the simulator: no real port is
listed or opened. A real Recorder is used only for a person at a terminal; a script must say --real.

Backups go to ~/Recorder-Backups, outside every Git folder, readable by the owner only: they contain passwords.
Nothing here writes an eFuse, and nothing but `selftest`, `install` and `restore` writes to the board.
"""
import argparse, hashlib, importlib.util, json, os, pathlib, random, re, shutil, socket, stat, struct, subprocess, sys, time

ROOT = pathlib.Path(__file__).resolve().parent.parent
PYTHON = ROOT / ".tools/pyenv/bin/python"            # has esptool and pyserial, pinned
if PYTHON.exists() and pathlib.Path(sys.prefix).resolve() != (ROOT / ".tools/pyenv").resolve():
    os.execv(PYTHON, [str(PYTHON), *sys.argv])
FLASH = 8 << 20
MEBI = 1 << 20
FIRST_WRITE = (0x9000, 0x10000)                      # settings of another firmware lie where ours will be

# The name esptool gives to the chip of this board, version V2 (docs/HARDWARE-FACTS.md; read from a real one on 2026-12-24).
# Exactly this one: another ESP32-S3 with the same memory is another board, with other parts on its pins.
CHIP = "ESP32-S3-PICO-1"
NEW_BOARD = {"ports": ["/dev/cu.pretend"], "chip": CHIP, "flash": "8MB", "psram": "Embedded PSRAM 8MB (AP_3v3)", "mac": "02:00:00:00:00:01"}


# The ready-made download (tools/download.py) has finished images and no source. Nothing can be built there, and it leaves out the
# development image, so the steps name other ways on.
DOWNLOAD = not (ROOT / "CMakeLists.txt").exists()


class Stop(Exception):
    """Ends the step. The text says what happened and what to do."""


def say(text):
    # In a download, a file that a Mac marked as coming from the internet runs more reliably through python3.
    print(re.sub(r"(?<!python3 )tools/deploy\.py", "python3 tools/deploy.py", text) if DOWNLOAD else text, flush=True)


def digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while part := f.read(MEBI):
            h.update(part)
    return h.hexdigest()


def save(path, data):
    """Old or new, never half; for the owner only."""
    new = path.with_suffix(".new")
    with open(os.open(new, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as f:
        json.dump(data, f, indent=1), f.flush(), os.fsync(f.fileno())
    os.replace(new, path)


# ---- The outside world: a real board, or the pretend one ---------------------------------------------------------------
class Real:
    rehearsal = False
    folder = pathlib.Path.home() / "Recorder-Backups"
    lock = pathlib.Path("/tmp/ideas-recorder-device.lock")
    tool = [sys.executable, "-m", "esptool"]
    limits = {"short": 60, "long": 900, "console": 40}

    def ports(self):
        from serial.tools import list_ports          # only lists, opens nothing
        # 0x303A is Espressif's USB number. A Mac shows each port twice; "cu" is the one to use.
        return sorted(p.device for p in list_ports.comports() if p.vid == 0x303A and "/tty." not in p.device)

    def console(self, port, kind):
        return port


class Pretend(Real):
    rehearsal = True
    limits = {"short": 6, "long": 12, "console": 40}

    def __init__(self, folder):
        global IMAGES                                 # so that the tests of this tool need no firmware build
        IMAGES = pathlib.Path(os.environ.get("REHEARSAL_IMAGES", ROOT))
        self.board = folder.resolve()
        if not (self.board / "board.json").exists():  # a new folder: a board as it should be, with some old firmware
            if self.board.exists() and any(self.board.iterdir()):
                sys.exit(f"{self.board} holds other files. Name a new or empty folder for the rehearsal.")
            self.board.mkdir(mode=0o700, parents=True, exist_ok=True)
            (self.board / "flash.bin").write_bytes(random.Random(1).randbytes(FLASH))
            (self.board / "board.json").write_text(json.dumps(NEW_BOARD, indent=1))
        self.folder, self.lock = self.board / "backups", self.board / "lock"
        self.tool = [sys.executable, str(ROOT / "tests/deploy/pretend_board.py"), str(self.board)]
        self.simulator = None

    def ports(self):
        return json.loads((self.board / "board.json").read_text())["ports"]

    def console(self, port, kind):
        """The simulator runs what was installed; its pseudo terminal takes the place of the port."""
        setup = json.loads((self.board / "board.json").read_text())
        self.close()
        with socket.socket() as free:                # the simulated network of the pretend board: this computer only
            free.bind(("127.0.0.1", 0))
            self.http = free.getsockname()[1]
        folder = self.board / "run"
        folder.mkdir(exist_ok=True)
        (folder / "recorder_sim").unlink(missing_ok=True)   # macOS ends a program whose file is overwritten while it runs
        program = shutil.copy2(ROOT / "build-host/recorder_sim", folder)
        command = [program, "--real", "--no-window", "--script", "-", "--notes", str(setup.get("notes", 0)), "--http", str(self.http)]
        command += ["--selftest", "--answer"] if kind == "selftest" else []
        command += ["--break", setup["broken"]] if setup.get("broken") else []
        self.simulator = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        line = self.simulator.stdout.readline().split()
        if len(line) != 2 or not re.fullmatch(r"/dev/ttys\d+", line[1]):
            raise Stop("The simulator gave no pseudo terminal.")
        return line[1]

    def tell(self, line):
        """A command for the simulator itself, such as a network that comes into range."""
        self.simulator.stdin.write(line + "\n"), self.simulator.stdin.flush()

    def close(self):
        if self.simulator:
            self.simulator.stdin.close()
            self.simulator.wait(30)
            self.simulator = None


# The board has two buttons and none for a reset. The chip looks at BOOT only when it gets power.
BY_HAND = ("unplug the cable, disconnect the battery for 10 seconds, hold the upper button (BOOT), connect the cable, let go.\n"
           "Then repeat this step. Connect the battery again at the end.")


WRONG = "Nothing was changed.\nUnplug it, connect the Recorder and run check again. If this is the Recorder, stop here: this firmware is not for it."


# ---- One board ------------------------------------------------------------------------------------------------------------
class Board:
    def __init__(self, world, port):
        self.world, self.mac = world, None
        ports = world.ports()
        if port:
            if port not in ports:
                raise Stop(f"{port} is not a connected Recorder. Found: {', '.join(ports) or 'none'}.")
        elif not ports:
            raise Stop("No Recorder found. Connect it with a USB cable that carries data. If it stays invisible, it may be asleep:\n"
                       "press the lower button once and repeat this step. Still nothing:\n" + BY_HAND)
        elif len(ports) > 1:
            raise Stop("Several boards are connected. I do not choose for you. Unplug the others, or name one:\n  " + "\n  ".join(f"--port {p}" for p in ports))
        self.port = port or ports[0]

    def esptool(self, *args, limit="short", what):
        command = [*self.world.tool, "--chip", "auto", "--port", self.port, *map(str, args)]
        try:
            r = subprocess.run(command, capture_output=True, text=True, timeout=self.world.limits[limit])
        except subprocess.TimeoutExpired:
            raise Stop(f"{what}: no end after {self.world.limits[limit]} seconds, so I stopped. Unplug the Recorder, connect it again and repeat this step.")
        if r.returncode:
            text = (r.stdout + r.stderr).lower()
            if "busy" in text or "could not open" in text:
                raise Stop(f"{what}: another program uses the port. Close serial monitors and development tools, then repeat this step.")
            last = [x for x in (r.stdout + r.stderr).splitlines() if x.strip()][-1:] or ["no message"]
            raise Stop(f"{what} failed: {last[0].strip()[:200]}\nCheck the cable and repeat this step. If it fails again:\n{BY_HAND}")
        return r.stdout

    def identify(self):
        text = self.esptool("flash-id", what="Talking to the board")
        def find(pattern, words):
            m = re.search(pattern, text)
            if not m:
                raise Stop(f"The board did not tell its {words}. Repeat this step; if it stays so, this is not a Recorder I know.")
            return m.group(1)
        chip, flash, mac = find(r"Chip type:\s+(\S+)", "chip"), find(r"Detected flash size:\s+(\S+)", "flash size"), find(r"\bMAC:\s+([0-9a-f:]{17})", "address")
        if chip != CHIP:
            raise Stop(f"The chip of this board is {chip}. A Recorder has an {CHIP}. {WRONG}")
        if flash != "8MB":
            raise Stop(f"This board has {flash} of flash. The Recorder needs 8MB. {WRONG}")
        if "PSRAM 8MB" not in text:
            raise Stop(f"This board does not report 8 MB of external memory (PSRAM). {WRONG}")
        self.mac = mac.replace(":", "").upper()
        return mac

    def folder(self):
        f = self.world.folder
        f.mkdir(mode=0o700, parents=True, exist_ok=True)
        os.chmod(f, 0o700)
        for above in (f.resolve(), *f.resolve().parents):
            if (above / ".git").exists() and not self.world.rehearsal:
                raise Stop(f"{f} lies inside a Git folder. Backups contain passwords and must not.")
        return f

    # What was done with this board so far.
    def state(self):
        try:
            return json.loads((self.folder() / f"{self.mac}.json").read_text())
        except (FileNotFoundError, ValueError):
            return {}

    def remember(self, **changes):
        save(self.folder() / f"{self.mac}.json", {k: v for k, v in {**self.state(), **changes}.items() if v is not None})

    def backups(self):
        """Backups of this board whose content is unchanged, oldest first."""
        good = []
        for note in sorted(self.folder().glob("*.bin.json")):
            try:
                b = json.loads(note.read_text())
                file = note.with_suffix("")
                if b["mac"] == self.mac and file.stat().st_size == FLASH and digest(file) == b["sha256"]:
                    good.append({**b, "file": str(file)})
            except (OSError, ValueError, KeyError):
                continue
        return good

    def install(self, kind):
        files = image(kind)
        state = self.state()
        if not state.get("ours"):
            say("First installation: clearing the area where the old firmware kept its settings (they are in your backup) ...")
            self.esptool("--after", "no-reset", "erase-region", hex(FIRST_WRITE[0]), hex(FIRST_WRITE[1]), what="Clearing the settings")
        # From here on the board may hold half an image: remembered first, so that nothing later believes otherwise.
        self.remember(ours=True, running=None, **({} if kind == "release" else {"verified": None, "verifiedSource": None, "source": source(kind)}))
        # A release image keeps the record of the checks, so that its installation can be repeated.
        say(f"Installing the {kind} image ...")
        pairs = [x for offset, file in files for x in (offset, file)]
        self.esptool("--after", "no-reset", "write-flash", *pairs, limit="long", what="Installing")
        self.esptool("--after", "hard-reset", "verify-flash", *pairs, limit="long", what="Checking what was written")
        self.remember(running=kind)
        say("Written and checked.")

    def link(self, kind):
        """The running board's console. The port vanishes for a moment while the board starts."""
        from device_checks import Link
        end = time.time() + self.world.limits["console"]
        path = self.world.console(self.port, kind)
        while True:
            try:
                link = Link(path)
                if kind == "dev" and not self.world.rehearsal:
                    link.started()                   # it was reset a moment ago: do not talk into its start
                return link
            except OSError as e:
                if time.time() > end:
                    raise Stop(f"The board does not come back on {path} after the installation ({e.__class__.__name__}).\n"
                               f"Repeat this step, or run tools/deploy.py restore. If the board is not found then:\n{BY_HAND}")
                time.sleep(0.5)


IMAGES = ROOT                                      # a rehearsal may use stand-ins, see Pretend


def image(kind):
    """Files of a build and where they go; refuses anything that is not exactly what the build made for this board."""
    folder = IMAGES / f"build-{kind}"
    build = "Unpack the download again." if DOWNLOAD else f"Run: tools/build.sh {kind}"
    try:
        kit = json.loads((folder / "kit.json").read_text())
    except (OSError, ValueError):
        raise Stop(f"There is no finished {kind} image. {build}")
    if kit.get("kind") != kind or kit.get("chip") != "ESP32-S3" or kit.get("project") != "recorder":
        raise Stop(f"build-{kind} holds an image of another kind or for another board. {build}")
    out = []
    for f in kit["files"]:
        path = folder / f["file"]
        if not path.exists() or digest(path) != f["sha256"]:
            raise Stop(f"{path.name} in build-{kind} is not the file the build made. {build}")
        if f["file"] == "recorder.bin":
            head = path.read_bytes()[:112]
            if head[0] != 0xE9 or struct.unpack_from("<H", head, 12)[0] != 9 or head[80:88] != b"recorder":
                raise Stop(f"{path.name} is not an image of this project for the ESP32-S3. {build}")
        out.append((f["offset"], str(path)))
    return out


def source(kind):
    """Which source a build was made from. image() has already checked the build itself."""
    return json.loads((IMAGES / f"build-{kind}" / "kit.json").read_text()).get("source", "unknown")


# ---- Steps ----------------------------------------------------------------------------------------------------------------
def check(board, args):
    mac = board.identify()
    security = board.esptool("get-security-info", what="Reading the protection of the board")
    for kind in ("selftest", "dev", "release"):      # better now than after the first installation
        if not (DOWNLOAD and kind == "dev"): image(kind)
    if "Secure Boot: Disabled" not in security or "Flash Encryption: Disabled" not in security:
        raise Stop("This board only accepts signed or encrypted programs. I leave it alone. "
                   + WRONG)
    board.remember(checked=time.strftime("%Y-%m-%d %H:%M"))
    say(f"One Recorder found on {board.port}.\n  Address {mac}\n  ESP32-S3, 8 MB flash, 8 MB external memory, not locked\n"
        "Only the chip can be recognized, not the case around it: the self-test looks at the parts.\n"
        "Nothing was changed; the Recorder restarted once. Next: tools/deploy.py backup")


def backup(board, args):
    board.identify()
    if not board.state().get("checked"):
        raise Stop("This board was not checked yet. Run first: tools/deploy.py check")
    folder = board.folder()
    if shutil.disk_usage(folder).free < 20 * FLASH:
        raise Stop(f"Not enough free space for a backup in {folder}. Free at least 200 MB, then repeat this step.")
    # "Original" is only what was read before anything of ours was written, however many files were lost since.
    first = not board.state().get("ours") and not any(b.get("original") for b in board.backups())
    name = folder / f"{board.mac}-{time.strftime('%Y%m%d-%H%M%S')}{'-ORIGINAL' if first else ''}.bin"
    parts = [name.with_suffix(f".part{i}") for i in (1, 2)]
    try:
        for i, part in enumerate(parts):
            os.close(os.open(part, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600))
            say(f"Reading all 8 MB, {'first' if not i else 'second'} time ...")
            # The board stays in its loader between the two: a running firmware would change its settings.
            board.esptool("--after", "no-reset" if not i else "hard-reset", "read-flash", "--no-progress", 0, FLASH, part, limit="long", what="Reading the flash")
            if part.stat().st_size != FLASH:
                raise Stop("The backup came out too short. Repeat this step.")
        a, b = map(digest, parts)
        if a != b:
            raise Stop("The two readings differ, so I trust neither. Use another cable or USB port and repeat this step.")
        if name.exists():
            raise Stop("A backup with this name exists. Repeat this step in a second.")
        # The note first: a file without its note is never used, and a note without its file neither.
        save(pathlib.Path(f"{name}.json"), {"mac": board.mac, "sha256": a, "time": time.strftime("%Y-%m-%d %H:%M:%S"), "original": first})
        os.replace(parts[0], name)
    finally:
        for part in parts:
            part.unlink(missing_ok=True)
    say(f"Backup complete: {name}\n  Read twice, both times the same. Only you can read it. It contains passwords: do not share or open it.")
    if first:
        say("  This is the ORIGINAL with your old firmware. Keep it: no later backup contains it.")
    say("Next: tools/deploy.py selftest")


def need_backup(board):
    good = board.backups()
    if not good and board.state().get("ours"):
        raise Stop(f"No undamaged backup of this board is left in {board.folder()}. This Recorder already has the new firmware: a new\n"
                   "backup would not contain the old one. Look for a copy of the two files with ORIGINAL in their names first (Time Machine).\n"
                   "To go on without the old firmware: tools/deploy.py backup")
    if not good:
        raise Stop("There is no complete backup of this board. Run first: tools/deploy.py backup")
    return good


def selftest(board, args):
    board.identify()
    need_backup(board), image("selftest")
    board.remember(selftest=None)
    board.install("selftest")
    say("\nThe Recorder now tries its parts one by one. Look at its screen, listen, and answer with its two buttons.\n")
    link = board.link("selftest")
    try:
        end, results, done = time.time() + 600, [], None
        clock_deadline = time.time() + 5
        clock_sent = False
        quiet = time.time() + 90
        while not done and time.time() < end and time.time() < quiet:
            for line in link.lines(1.0):
                quiet = time.time() + 90
                # Sending bytes while the chip sets up its clocks can hang USB Serial/JTAG.
                if not clock_sent and line.startswith(("[Test] ", "[Ask] ")):
                    link.send(f"TIME {int(time.time())}")
                    clock_sent = True
                if line.startswith("[Ask] "):
                    say("  > " + line[6:])
                elif line.startswith("[Test] DONE"):
                    done = dict(x.split("=") for x in line.split()[2:])
                elif line.startswith("[Test] "):
                    results.append(line[7:]), say("  " + line[7:])
            if not clock_sent and time.time() >= clock_deadline:
                link.send(f"TIME {int(time.time())}")
                clock_sent = True
    finally:
        link.close(), board.world_close()
    if not done:
        raise Stop("The self-test went silent before its end. Disconnect and connect the Recorder, then repeat this step.\n"
                   "If it happens again at the same part, that part is the problem. Your old firmware: tools/deploy.py restore")
    failed = [r.split()[0] for r in results if " FAIL " in r]
    board.remember(selftest={"passed": not failed and done["fail"] == "0" and int(done["pass"]) >= 12, "card": done["card"], "time": time.strftime("%Y-%m-%d %H:%M"), "results": results})
    if failed or done["fail"] != "0" or int(done["pass"]) < 12:
        raise Stop(f"Failed: {', '.join(failed) or 'a part whose message was lost'}. STOP here: do not install.\n"
                   "Repeat this step once. If it fails again, bring back the old firmware: tools/deploy.py restore")
    if done["card"] != "empty":
        raise Stop("All parts work. But the card in the Recorder holds files. STOP: take it out and keep it, insert an empty FAT32 card,\nthen repeat this step. Nothing was written to the card.")
    say("\nAll parts work and the card is empty. You can continue. Next: tools/deploy.py install " + ("release" if DOWNLOAD else "dev"))


def need_selftest(board):
    t = board.state().get("selftest") or {}
    if not t.get("passed"):
        raise Stop("The self-test has not passed on this board. Run first: tools/deploy.py selftest")
    if t.get("card") != "empty":
        raise Stop("The self-test saw files on the card. Insert an empty FAT32 card and run again: tools/deploy.py selftest")


def install(board, args):
    if DOWNLOAD and args.kind != "release":
        raise Stop("This download holds only the image for daily use. Run: tools/deploy.py install release")
    if args.kind not in ("dev", "release"):
        raise Stop("Say which image: tools/deploy.py install dev, or later: tools/deploy.py install release")
    board.identify()
    need_backup(board), need_selftest(board)
    state = board.state()
    if args.kind == "release":
        image("release")
        passed = state.get("verified") and source("release") != "unknown" and source("release") == state.get("verifiedSource")
        say("This version passed the checks on a Recorder." if passed else
            "The page you downloaded this from says whether this version was checked on a Recorder." if DOWNLOAD else
            "This version was not checked on a Recorder, only on the computer. To check one: tools/deploy.py install dev, then verify.")
    say("Notes and other files on the card stay as they are.")
    board.install(args.kind)
    if args.kind == "dev":
        link = board.link("dev")
        try:
            status = link.ask("STATUS?", "[Status]", 30)
        finally:
            link.close(), board.world_close()
        if not status:
            raise Stop("The image is installed, but the Recorder does not answer. Look at its screen, then repeat this step.\n"
                       "Your old firmware: tools/deploy.py restore")
        board.remember(dev=time.strftime("%Y-%m-%d %H:%M"))
        say("The Recorder has started and answers. Its screen says \"Development build\". Next: tools/deploy.py verify")
    else:
        say("Now look at the Recorder: it should show Record. The release image shows nothing of itself over USB, so only you can see this.\n"
            "If it shows nothing after 10 seconds, restart it with: tools/deploy.py check. Your old firmware: tools/deploy.py restore")


def remember_performance(board, folder, checked):
    """Adds a full check to the history. A rehearsal has its own, so that simulated times never mix with real ones."""
    import performance
    try:
        own = {"history": board.world.board / "performance.jsonl", "page": board.world.board / "performance.html"} if board.world.rehearsal else {}
        for line in performance.add(folder, checked, **own):
            say(line)
        if not own:
            say("Keep the history: commit docs/performance.jsonl.")
    except Exception as e:                           # the result of the check counts, also when its history cannot be written
        say(f"The performance history could not be written ({e.__class__.__name__}: {e}). Later: tools/performance.py add {folder}")


# What the short check cannot judge: parts that decide about sleep, starting, timing of the hardware and memory over many restarts.
LONG_CHECK_FOR = ("boards/waveshare_154/", "platform/", "firmware/", "sdkconfig", "app/rest.cpp", "partitions", "third_party/")


def long_check_advised(root=ROOT):
    """Says so if such a part changed since the last full check that passed. Advice, not a lock: a person decides."""
    import performance
    full = [r for r in performance.load(performance.HISTORY) if r.get("good") and r.get("commit") and not r.get("short") and not r.get("old")]
    if not full:
        return ["LONG CHECK ADVISED: none has passed yet. tools/deploy.py verify --full (40 min)"]
    r = subprocess.run(["git", "diff", "--name-only", "--relative", full[-1]["commit"], "--", "."], cwd=root, capture_output=True, text=True)
    if r.returncode:
        return [f"LONG CHECK ADVISED: Git no longer knows the version of the last one ({full[-1]['commit']}). tools/deploy.py verify --full (40 min)"]
    touched = [f for f in r.stdout.split() if f.startswith(LONG_CHECK_FOR)]
    if not touched:
        return []
    return [f"LONG CHECK ADVISED: since the last one ({full[-1]['date']}) these parts changed, which the short check does not fully cover:",
            *(f"  {f}" for f in touched[:8]), "  When there is time: tools/deploy.py install dev, then tools/deploy.py verify --full (40 min)"]


def verify(board, args):
    if DOWNLOAD:
        raise Stop("The checks need the development image, which is not in this download. See docs/GUIDE.md of the project.")
    import device_checks
    board.identify()
    state = board.state()
    if state.get("running") != "dev":
        raise Stop("The checks need the development image. Run first: tools/deploy.py install dev")
    need_selftest(board)
    board.remember(verified=None)
    link = board.link("dev")
    try:
        path, bad, skipped = device_checks.run(link, board.world, only=args.only, short=not args.full)
    finally:
        link.close(), board.world_close()
    say(f"Report: {path}")
    beside = json.loads((path.parent / "report.json").read_text()).get("kept", 0)
    if not args.only and not beside:
        remember_performance(board, path.parent, state.get("source"))
    if bad:
        raise Stop(f"{bad} checks failed. The report says which, and what each one means.\nRun verify once more. If a check fails again: tools/deploy.py restore, and keep the report.")
    if args.only:
        return say("No check failed among these.")
    if beside:
        return say(f"No check failed, and the {beside} notes on the card are still there. Not checked, because it needs an empty card: recording,\n"
                   "screens, press times and transfer. Next: tools/deploy.py install release")
    for line in [] if args.full or board.world.rehearsal else long_check_advised():
        say(line)
    board.remember(verified=time.strftime("%Y-%m-%d %H:%M"), verifiedSource=state.get("source"))
    say(f"No check failed; {skipped} could not run here and do not count as passed. Next: tools/deploy.py install release")


def restore(board, args):
    board.identify()
    good = need_backup(board)
    if args.backup:
        wanted = pathlib.Path(args.backup).resolve()
        chosen = [b for b in good if pathlib.Path(b["file"]).resolve() == wanted]
        if not chosen:
            raise Stop("That file is not an undamaged backup of this board. Nothing was changed.")
        b = chosen[0]
    else:
        original = [b for b in good if b.get("original")]
        if not original:
            raise Stop("The ORIGINAL backup is damaged or missing. Later backups exist, but without the old firmware. Choose one yourself:\n  "
                       + "\n  ".join(f"--backup '{b['file']}'" for b in good))
        b = original[0]
    say(f"Bringing back {pathlib.Path(b['file']).name} ({b['time']}). This replaces everything on the Recorder except the card ...")
    board.remember(selftest=None, dev=None, verified=None, source=None, verifiedSource=None, running=None, ours=True)
    # "keep": the file goes back byte for byte; otherwise esptool adjusts the header.
    board.esptool("--after", "no-reset", "write-flash", "--flash-mode", "keep", "--flash-freq", "keep", "--flash-size", "keep", 0, b["file"], limit="long", what="Restoring")
    back = board.folder() / "check.part"
    try:
        back.unlink(missing_ok=True)
        os.close(os.open(back, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600))
        board.esptool("--after", "hard-reset", "read-flash", "--no-progress", 0, FLASH, back, limit="long", what="Reading back")
        if digest(back) != b["sha256"]:
            raise Stop("What I read back differs from the backup. The backup itself is fine. Repeat this step.")
    finally:
        back.unlink(missing_ok=True)
    if not b.get("original"):                        # this may be our own firmware: the next backup must not pass for the original
        return say("The state of that backup is back and was compared byte for byte. It is not the ORIGINAL with your old firmware.\n"
                   "The card was not touched.")
    board.remember(ours=None)
    say("The old state is back and was compared byte for byte. The card was not touched. You can put your old card back in.")


STEPS = {"check": check, "backup": backup, "selftest": selftest, "install": install, "verify": verify, "restore": restore}


def main():
    a = argparse.ArgumentParser(allow_abbrev=False, description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("step", choices=STEPS)
    a.add_argument("kind", nargs="?", default="")
    a.add_argument("--port")
    a.add_argument("--backup")
    a.add_argument("--only", help="verify: only these checks, names with commas between")
    a.add_argument("--full", action="store_true", help="verify: also the slow parts, 40 minutes instead of about 5")
    a.add_argument("--rehearse", type=pathlib.Path, metavar="FOLDER")
    a.add_argument("--real", action="store_true", help="a real Recorder, also when no person sits at this terminal")
    args = a.parse_args()
    if not args.rehearse and not args.real and not (sys.stdin.isatty() and sys.stdout.isatty()):
        say("STOPPED. This would use a real Recorder, but no person sits at this terminal. Nothing was opened.\n"
            "To practice: --rehearse FOLDER. To mean it: --real.")
        return 1
    missing = [n for n in ("serial", "esptool") if importlib.util.find_spec(n) is None]
    if missing:
        say(f"STOPPED. This Python lacks {' and '.join(missing)}. Nothing was opened.\nRun the two setup commands of INSTALL.md in this window, then repeat the step." if DOWNLOAD else
            f"STOPPED. This Python lacks {' and '.join(missing)}, which come with ESP-IDF. Nothing was opened.\n"
            "Run in this window, then repeat the step:  . ~/esp-idf-6.1.1/export.sh   (docs/GUIDE.md, chapter 2)")
        return 1
    world = Pretend(args.rehearse) if args.rehearse else Real()
    if world.rehearsal:
        say("REHEARSAL with a pretend board. No port is opened.")
    Board.world_close = lambda self: getattr(world, "close", lambda: None)()
    try:                                             # one user of the board at a time
        with open(os.open(world.lock, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), "w") as f:
            f.write(f"{os.getpid()} deploy {args.step} {time.strftime('%H:%M:%S')}\n")
    except FileExistsError:
        try:
            owner = int(world.lock.read_text().split()[0])
            os.kill(owner, 0)
        except (ValueError, IndexError, ProcessLookupError):
            world.lock.unlink(missing_ok=True)       # left behind by a program that is gone
            os.execv(sys.executable, [sys.executable, *sys.argv])
        except PermissionError:
            pass
        say(f"Another program works with the Recorder: {world.lock.read_text().strip()}. Wait for it, then repeat this step.")
        return 1
    try:
        STEPS[args.step](Board(world, args.port), args)
        return 0
    except Stop as e:
        say(f"\nSTOPPED. {e}")
    except AssertionError as e:                      # a check of tools/device_checks.py, outside its own report
        say(f"\nSTOPPED. The Recorder did not do what was expected: {e}.\n"
            "Wait 10 seconds and repeat this step. If it stops here again: tools/deploy.py restore")
    except SystemExit as e:
        if e.code and not isinstance(e.code, int):
            say(f"\nSTOPPED. {e.code}")
        else:
            raise
    except KeyboardInterrupt:
        say("\nSTOPPED by you. Running this step again is safe.")
    except OSError as e:
        say(f"\nSTOPPED. The Mac reported: {e.strerror or e}. Running this step again is safe.")
    finally:
        getattr(world, "close", lambda: None)()
        world.lock.unlink(missing_ok=True)
    return 1


if __name__ == "__main__":
    sys.exit(main())
