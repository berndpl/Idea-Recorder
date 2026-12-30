"""Automatic checks of a Recorder with the development image: tools/deploy.py verify.

The same checks run against the simulator in a rehearsal. Everything here is seen from outside: commands over USB, the
screen's picture, and Wi-Fi. A check ends as PASS, FAIL or CANNOT (with the reason); CANNOT never counts as passed.
On an empty card everything runs, and what is deleted at the end is the checks' own. With notes on the card only BESIDE_NOTES runs:
checks that write nothing there, and the notes are counted again at the end.
Rubric items (docs/RUBRIC.md) stand beside each check; docs/VALIDATE.md lists what else phase 2 needs.
"""
import json, os, pathlib, re, socket, struct, subprocess, sys, time, zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
PRIVATE = ROOT.parent.parent                         # holds .local/References/, if this is the owner's folder


class Cannot(Exception):
    """This check cannot run here."""


# The parts that boards/waveshare_154/idf/board.cpp reports, in its order (tools/rules.py compares them).
START_PARTS = ["battery hold", "tasks", "buttons", "buses", "clock", "settings", "battery", "sound", "screen", "memory"]


class Link:
    """Lines over USB, or over the simulator's pseudo terminal."""

    def __init__(self, path):
        import serial
        try:
            self.path, self.port, self.rest = path, serial.Serial(path, 115200, timeout=0.05, write_timeout=5), b""
        except serial.SerialException as e:
            raise OSError(str(e))

    def close(self):
        try:
            self.port.close()
        except OSError:
            pass

    def send(self, line):
        self.port.write(line.encode() + b"\n")

    def lines(self, seconds):
        """Whole lines that arrive within this time; returns early once there are some and it is quiet."""
        import serial
        end, out = time.time() + seconds, []
        while time.time() < end:
            try:
                part = self.port.read(65536)
            except (serial.SerialException, OSError):
                raise OSError("the port has gone")
            self.rest += part
            *whole, self.rest = self.rest.split(b"\n")
            out += [w.decode("utf-8", "replace").strip() for w in whole if w.strip()]
            if out and not part:
                break
        return out

    def started(self, seconds=4):
        """Listens until the board says that it has started. Nothing may be sent before: data that arrives while the chip sets
        up its clocks can hang its USB part until the next power-off or sleep (seen on a real board, 2026-12-24)."""
        end = time.time() + seconds
        while time.time() < end:
            if any(x.startswith("[Start] version") for x in self.lines(0.2)):
                return True
        return False

    def ask(self, line, start, seconds=5):
        """The answer beginning with `start`, or None. A question is asked again each 2 s: a starting board loses what comes
        early. A command goes out once: a second TAP would be a second press, and the late answer to a second NOTES an error
        that the next question takes for its own."""
        again_after = 2 if line.endswith("?") else seconds
        while self.port.in_waiting: self.port.read(65536)
        self.rest = b""                              # what came before belongs to something else
        end = time.time() + seconds
        while time.time() < end:
            self.send(line)
            again = min(end, time.time() + again_after)
            while time.time() < again:
                for x in self.lines(0.5):
                    if x.startswith(start) or (x.startswith("ERR") and not start.startswith("ERR")):
                        return x
        return None

    def ok(self, line, seconds=12):
        answer = self.ask(line, "OK", seconds)
        assert answer == "OK", f"{line.split()[0]}: {answer or 'no answer'}"

    def status(self, seconds=5):
        return self.values("STATUS?", "[Status]", "address", seconds)

    def values(self, line, start, last, seconds=5):
        """The answer as names and values. USB drops the rest of a line when the computer is too busy to read: such an answer
        lacks its last value, or runs into the next line. Then this asks again."""
        end = time.time() + seconds
        while time.time() < end:
            text = self.ask(line, start, max(0.1, end - time.time())) or ""
            parts = [x.split("=", 1) for x in text.split()[1:]]
            if text.count("[") == 1 and all(len(x) == 2 for x in parts) and parts and parts[-1][0] == last:
                return dict(parts)
        raise AssertionError("the board does not answer" + (", or only in part" if text else ""))

    def report(self, line, start, parts, seconds=20):
        """An answer of several lines, one for each part. All must be there: a missing line is not a good one."""
        end, seen = time.time() + seconds, []
        while time.time() < end:
            while self.port.in_waiting: self.port.read(65536)
            self.rest, seen, quiet = b"", [], min(end, time.time() + 3)
            self.send(line)
            while time.time() < quiet:
                seen += [x for x in self.lines(0.5) if x.startswith(start)]
                if all(any(x.startswith(f"{start} {p} ") and x.endswith(" ms") for x in seen) for p in parts):
                    return seen
        raise AssertionError("no start report" if not seen else "the start report lacks: " + ", ".join(p for p in parts if not any(x.startswith(f"{start} {p} ") for x in seen)))

    def until(self, what, seconds, **wanted):
        end, s = time.time() + seconds, {}
        while time.time() < end:
            s = self.status(max(1, end - time.time()))
            if all(s.get(k) == str(v) for k, v in wanted.items()):
                return s
            time.sleep(0.2)
        raise AssertionError(f"{what}: expected {wanted}, found { {k: s.get(k) for k in wanted} } after {seconds} s")

    def screen(self):
        text = None
        for _ in range(4):                           # the longest answer, so the likeliest to be cut
            text = self.ask("SCREEN?", "SCREEN ", 10)
            if text and re.fullmatch("SCREEN [0-9A-Fa-f]{10000}", text):
                return bytes.fromhex(text[7:])
        raise AssertionError("no picture" if not text else "no complete picture in 4 attempts")


def png(bits):
    """200 x 200, one bit, 1 is white: as the device keeps it."""
    def part(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    rows = b"".join(b"\0" + bits[y * 25:y * 25 + 25] for y in range(200))
    return b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">IIBBBBB", 200, 200, 1, 0, 0, 0, 0)) + part(b"IDAT", zlib.compress(rows)) + part(b"IEND", b"")


class Checks:
    def __init__(self, link, world, folder):
        self.link, self.world, self.folder, self.address, self.recorded, self.short = link, world, folder, None, [], False
        self.count, self.kept, self.own = 24, 0, False   # notes expected; notes of the owner; the notes on the card are ours

    # ---- Order matters: later checks use the notes made by earlier ones. ----
    def start(self):
        """S7, R-DEV-1: every part was found at the start"""
        if self.world.rehearsal:
            raise Cannot("the start report comes from the real board's drivers")
        report = self.link.report("START?", "[Start]", START_PARTS)
        silent = [x for x in report if "SILENT" in x or "minimal" in x]
        assert not silent, "; ".join(silent)
        return "no part is silent"

    def version(self):
        """S1: the installed image is the one that was built"""
        want, got = (ROOT / "version.txt").read_text().split()[0], self.link.status()["version"]
        assert got == want, f"{got} instead of {want}"
        return got

    def card(self):
        """Whose notes are on the card decides which checks may run"""
        # Just after a start the board says 0 notes until it has read the card (seen on a real board, 2026-12-25).
        # "clean" deletes everything at the end, so this answer must be the final one.
        end = time.time() + 40
        while int((s := self.link.status())["uptime"]) < 12000 and s["notes"] == "0":
            assert time.time() < end, "the board does not stay on long enough to read its card"
            time.sleep(1)
        self.count = self.kept = int(s["notes"])
        return f"{self.kept} notes, which stay: only checks that write nothing to the card" if self.kept else "no notes"

    def notes_stay(self):
        """The owner's notes are all still there"""
        assert self.kept and self.link.until("notes", 20, notes=self.kept)
        return f"{self.kept} of {self.kept}"

    def notes(self):
        """24 invented notes"""
        self.link.ok(f"CLOCK {int(time.time())}")
        assert not self.kept, "the card holds notes"
        self.own, self.count = True, 24
        self.link.ok("NOTES 24", 40)
        assert self.link.status()["notes"] == "24"
        return "made"

    def restarts(self):
        """G3-01: restarts reach Home, notes stay"""
        n = 3 if self.world.rehearsal else 5 if self.short else 20
        for i in range(n):
            began = time.time()
            self.restart()
            s = self.link.until(f"restart {i + 1}", 20, place=0, position=-1, notes=self.count, wake=3)
            # Its clock counts from the start: a board that went on running shows more than the time since the command.
            assert int(s["uptime"]) <= (time.time() - began) * 1000 + 500, f"restart {i + 1}: it did not restart"
        return f"{n} of {n}"

    def restart(self):
        self.link.lines(0.1)                         # an old report must not pass for the new one
        self.link.send("RESTART")
        try:
            assert self.link.started(12 if not self.world.rehearsal else 1) or self.world.rehearsal, "no sign of a start after RESTART"
        except OSError:
            pass
        self.reopen()

    def reopen(self, seconds=20):
        end = time.time() + seconds
        while True:
            try:
                self.link.lines(0.1)
                self.link.status(max(1, end - time.time()))          # commands go out only once: wait until it listens
                return
            except OSError:
                self.link.close()
            while True:
                try:
                    self.link.__init__(self.link.path)
                    self.link.started()              # it may be starting right now
                    break
                except OSError:
                    assert time.time() < end, "the port did not come back"
                    time.sleep(0.3)

    def memory(self):
        """P-23, S1-07: free internal memory, compared with the old firmware"""
        got = self.link.values("HEAP?", "[Heap]", "psram_free")
        self.recorded.append(("heap", got))
        base = PRIVATE / ".local/References/Performance/baseline.json"
        limits = json.loads(base.read_text())["device"]["heap"] if base.exists() else {"internal_free": 38960, "internal_min": 22028}
        low = [f"{k} {got[k]} below {limits[k]}" for k in ("internal_free", "internal_min") if int(got[k]) < limits[k]]
        assert not low, "; ".join(low)
        return f"{got['internal_free']} bytes free, lowest {got['internal_min']}"

    def stacks(self):
        """Every task had room to spare in everything done since the last restart"""
        if self.world.rehearsal:
            raise Cannot("the simulator's tasks have other stacks")
        got = self.link.values("STACKS?", "[Stacks]", "end")
        self.recorded.append(("stacks", got))
        ours = {k: [int(x) for x in v.split("/")] for k, v in got.items() if "/" in v}
        # 1 KB, or a quarter of a small stack: interrupts and rarer paths need it too.
        low = [f"{k} has {free} of {size} left" for k, (free, size) in ours.items() if free < min(1024, size // 4)]
        assert ours and not low, "; ".join(low) or "no answer"
        return ", ".join(f"{k} {free}" for k, (free, _) in sorted(ours.items(), key=lambda x: x[1][0])[:4]) + " bytes left at least"

    def screens(self):
        """S4, G5: pictures of the glass, compared with the simulator showing the same"""
        twin, line = None, None
        program = ROOT / "build-host/recorder_sim"
        if program.exists():
            twin = subprocess.Popen([program, "--real", "--no-window", "--script", "-", "--notes", "0"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
            line = Link(twin.stdout.readline().split()[1])
        try:
            now = int(time.time())
            if line:
                line.ask("STATUS?", "[Status]", 15), line.ok(f"CLOCK {now}"), line.ok("NOTES 24", 40)
            different, drawing = [], "drawing"
            for view in ("record", "note", "notepage", "actions", "details", "settings"):
                pictures = []
                for side in filter(None, (self.link, line)):
                    side.ok("BATTERY 4000"), side.ok(f"VIEW {view}")
                    side.until(view, 15, settled=1)
                    time.sleep(0.3)
                    side.until(view, 15, settled=1)
                    pictures.append(side.screen())
                (self.folder / f"{view}.png").write_bytes(png(pictures[0]))
                black = sum(8 - bin(b).count("1") for b in pictures[0])
                assert 200 < black < 30000, f"{view} is nearly empty or nearly black"
                if len(pictures) == 2:
                    (self.folder / f"{view}-simulator.png").write_bytes(png(pictures[1]))
                    other = sum(bin(a ^ b).count("1") for a, b in zip(*pictures))
                    # The drawing of a topic depends on the number of its note, and a used Recorder counts on after deleted
                    # notes. Then only the bar's two buttons can be compared: the drawing fills the rest, and the marks below
                    # move with the state of the board. The simulator's own tests cover every kind of drawing.
                    if view == "note" and other > 1200:
                        bar = {"1": range(22, 25), "2": range(0, 3)}.get(self.link.status()["layout"], range(25))   # 3 bytes: 24 pixels
                        rows = range(24 if len(bar) == 25 else 72)
                        off = sum(bin(pictures[0][y * 25 + x] ^ pictures[1][y * 25 + x]).count("1") for y in rows for x in bar)
                        other, drawing = 1200 * off // 300, "bar only for the drawing"
                    # Numbers of notes, the time and the state of the network may differ; the layout may not.
                    if other > 1200:
                        different.append(f"{view}: {other} of 40000 pixels")
            assert not different, "differs from the simulator: " + ", ".join(different)
            return "6 views" + (f", as in the simulator ({drawing})" if line else "; no simulator to compare with")
        finally:
            self.link.ok("BATTERY real")
            if twin:
                line.close(), twin.stdin.close(), twin.wait(30)

    def presses(self):
        """G6-01, P-01 to P-16: the owner's bench.py against the old firmware's numbers"""
        bench = PRIVATE / ".local/References/Performance/bench.py"
        if not bench.exists():
            raise Cannot("bench.py is private and not in this folder")
        out = self.folder / "bench.json"
        command = [sys.executable, str(bench), "--runs", "1" if self.world.rehearsal else "10", "--host", self.address or "127.0.0.1", "--out", str(out)]
        if self.short and not self.world.rehearsal:
            command[command.index("--runs") + 1] = "3"
            command += ["--only", ",".join(SHORT_PRESSES)]
        if self.world.rehearsal:
            from bench_sim import SANDBOX
            command = ["sandbox-exec", "-p", SANDBOX, *command, "--only", "home_focus_newest,settings_row_next"]
        # The old firmware was measured with the bar at the left and large text; bench.py knows the rows of Settings only so.
        before, size = self.layout(2), self.size(1)
        path = self.link.path
        self.link.close()
        try:
            r = subprocess.run(command, env={**os.environ, "RECORDER_PORT": path}, capture_output=True, text=True, timeout=2400)   # about 23 minutes
        finally:
            self.reopen_after_bench()
            self.layout(before), self.size(size)
        assert out.exists(), "bench.py gave no result: " + (r.stdout + r.stderr)[-300:]
        new, old = json.loads(out.read_text())["interactions"], json.loads((bench.parent / "baseline.json").read_text())["interactions"]
        slow = []
        for name, x in new.items():
            seen = x.get("seen_ms") or {}                # until the change is on the screen: P-01 to P-16 of docs/RUBRIC.md
            if x.get("missed") or x.get("skipped") or not seen.get("n"):
                slow.append(f"{name}: not measured")
            elif seen["median"] > old[name]["seen_ms"]["median"]:
                slow.append(f"{name}: {seen['median']} ms instead of {old[name]['seen_ms']['median']}")
        assert not slow, "slower than the old firmware: " + "; ".join(slow)
        return f"{len(new)} presses, none slower" + (" (simulated)" if self.world.rehearsal else "")

    def layout(self, wanted):
        """Layout, Navigation: 0 top, 1 right, 2 left. Returns what it was."""
        return self.setting("layout", wanted, ("switch", "switch", "switch", "select", "switch", "select"))

    def size(self, wanted):
        """Text, Size: 0 medium, 1 large. Returns what it was."""
        return self.setting("size", wanted, ("switch", "switch", "select", "switch", "switch", "select"))

    def setting(self, name, wanted, steps):
        """Changes a setting on the Recorder itself, with presses: each round through the steps gives the next value."""
        was = int(self.link.status()[name])
        for _ in range(3):
            if int(self.link.status()[name]) == wanted:
                break
            self.link.ok("VIEW settings")
            for step in steps:
                self.link.until("Settings", 15, settled=1), time.sleep(0.6)
                self.link.ok(f"TAP {step}")
                time.sleep(0.4)
            self.link.until("Settings", 15, settled=1)
        assert int(self.link.status()[name]) == wanted, f"the setting {name} could not be changed"
        self.link.ok("VIEW record")
        return was

    def reopen_after_bench(self):
        self.link.__init__(self.link.path)
        self.link.status(15)

    def record(self, seconds):
        self.link.ok("VIEW record")
        self.link.until("Record", 15, place=0, position=-1, settled=1)
        time.sleep(11)                               # a new notice is explained by the first press within 10 s
        before = int(self.link.status()["notes"])
        self.link.ok("TAP select")
        self.link.until("recording", 5, recording=1)
        time.sleep(seconds)
        self.link.ok("TAP select")
        self.link.until("saved", 20, recording=0, notes=before + 1)

    def recording(self):
        """G4-01, S6: a known sound is recorded and saved"""
        self.link.ok("SIGNAL 1")
        try:
            self.record(8 if self.world.rehearsal else 30)
        finally:
            self.link.ok("SIGNAL 0")
        self.signal = True
        return "saved; its samples are checked over Wi-Fi below"

    def dead_screen(self):
        """R-PWR-9: a recording needs no screen"""
        self.link.ok("PANEL busy")
        try:
            self.link.ok("VIEW record")
            time.sleep(12)
            before = int(self.link.status()["notes"])
            self.link.ok("TAP select"), time.sleep(8), self.link.ok("TAP select")
            self.link.until("saved", 20, recording=0, notes=before + 1)
        finally:
            self.link.ok("PANEL ok")
            self.restart()
        return "saved"

    def low_battery(self):
        """R-PWR-5: Charge now at an empty battery, and back"""
        self.link.ok("BATTERY 3300")
        try:
            end = time.time() + 75                   # the level is looked at once a minute
            while "low=1" not in (self.link.ask("BATTERY?", "[Battery]") or ""):
                assert time.time() < end, "the low level was not noticed"
                time.sleep(2)
        finally:
            self.link.ok("BATTERY real")
        return "noticed"

    def wifi(self):
        """G7: joins the test network"""
        file = ROOT / ".local/test.env"
        if self.world.rehearsal:
            name, password = "Harbour", "invented-password"
            self.world.tell(f"air {name} {password}")
        elif not file.exists():
            raise Cannot(".local/test.env is missing (optional, see docs/VALIDATE.md, chapter 2)")
        else:
            env = dict(x.strip().split("=", 1) for x in file.read_text().splitlines() if "=" in x)
            name, password = env["TEST_WIFI_SSID"], env["TEST_WIFI_PASSWORD"]
        self.link.ok(f"NETWORK {name}|{password}")
        self.restart()
        self.address = self.link.until("Wi-Fi", 60, wifi=1)["address"]
        if self.world.rehearsal:
            self.address = f"127.0.0.1:{self.world.http}"
        return "joined"

    def transfer(self):
        """G7, P-18 to P-21: list and recording as the Ideas app reads them; no sample is missing"""
        if not self.address:
            self.wifi()
        sys.path.insert(0, str(ROOT / "tests/contract"))
        from urllib.request import urlopen
        begun = time.time()
        rows = json.load(urlopen(f"http://{self.address}/api/notes?offset=0&limit=50", timeout=20))
        first = (time.time() - begun) * 1000
        rows = rows["items"]
        gaps = None
        for row in rows[:4]:
            begun = time.time()
            wav = urlopen(f"http://{self.address}/wav?num={row['num']}", timeout=120).read()
            rate = len(wav) / 1024 / (time.time() - begun)
            at = 12
            while wav[at:at + 4] != b"data":         # other chunks may come first
                at += 8 + struct.unpack("<I", wav[at + 4:at + 8])[0]
            sound = wav[at + 8:at + 8 + struct.unpack("<I", wav[at + 4:at + 8])[0]]
            s = struct.unpack(f"<{len(sound) // 2}h", sound)
            steps = sum((b - a) & 0xFFFF != 1 for a, b in zip(s, s[1:]))
            if steps < len(s) // 10:                 # the counting recording
                gaps = steps
                break
        if gaps is None and not getattr(self, "signal", False):
            raise Cannot("the check `recording` did not run before")
        assert gaps is not None, "the recording with the known sound is not among the newest"
        (self.folder / "signal.wav").write_bytes(wav)
        assert gaps == 0, f"{gaps} gaps in the recording"
        self.recorded.append(("transfer", {"wav_rate": round(rate)}))     # for tools/performance.py
        return f"list {first:.0f} ms, {rate:.0f} KiB/s, {len(s)} samples without a gap"

    def contract(self):
        """G7, S6: the strict client of section 10 over Wi-Fi"""
        if not self.address:
            self.wifi()
        sys.path.insert(0, str(ROOT / "tests/contract"))
        import http_client
        host, _, port = self.address.partition(":")
        c = http_client.Client(int(port or 80), host)
        c.device()
        rows = c.notes()
        with_text = [r for r in rows if r["hasText"]]
        for r in with_text[:3]:
            assert c.text(r["num"])                   # the invented notes have no formatted text
        for r in rows[:3]:
            assert c.wav(r["num"])[:4] == b"RIFF"
        try:                                         # a browser finds no page to change settings with (RD-10)
            c.success("GET", "/", "text/html")
        except http_client.Status as e:
            assert e.code == 404
        else:
            raise AssertionError("there is a page at /")
        for name in c.screenshots()[:1]:
            assert c.screenshot(name)[1:4] == b"PNG"
        return f"{len(rows)} notes, texts, sound and device details in the form the app reads"

    def standin(self):
        """R-ONL-1, R-PRV-2, R-PRV-7: transcription by a stand-in provider on this computer, and nothing before a yes"""
        if not self.address:
            self.wifi()
        sys.path[:0] = [str(ROOT / "tests/contract"), str(ROOT / "tests/online")]
        host, _, port = self.address.partition(":")
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:    # sends nothing; tells which address of this computer the Recorder reaches
            s.connect((host, 9))
            mine = s.getsockname()[0]
        os.environ["STAND_IN_ADDRESS"] = mine
        import http_client, servers
        provider = servers.provider(["success"] * 100, sentence="An invented thought about the garden wall.")
        if self.world.rehearsal:
            self.world.tell(f"server {mine}:{provider.port} {provider.port}")
        self.link.ok(f"HOST api.openai.com={mine}:{provider.port}")
        c = http_client.Client(int(port or 80), host)
        self.link.ok("SIGNAL 1")
        try:
            self.record(6)
            c.save_key("sk-invented-0123456789abcdef")
            self.link.ok("VIEW record")
            self.link.until("the question", 40, place=11)
            before = [x for x in provider.log if "audio" in str(x)]
            assert not before, "a recording was sent before the answer"
            for _ in range(8):                       # reads all pages; the last one has Yes
                if self.link.status()["place"] != "11":
                    break
                self.link.ok("TAP switch"), time.sleep(0.7), self.link.ok("TAP select"), time.sleep(1)
            end = time.time() + 120
            while not (rows := c.notes())[0]["hasText"]:
                assert time.time() < end, f"no text after 2 minutes; the provider saw {len(provider.log)} requests"
                time.sleep(2)
            assert "garden wall" in c.text(rows[0]["num"])
            assert not provider.problems, "; ".join(provider.problems[:3])
            return f"asked, sent only after yes, text stored; {len(provider.log)} requests"
        finally:
            self.link.ok("SIGNAL 0"), c.remove_key()

    def gestures(self):
        """R-UI-1 to R-UI-9, R-BTN, S3-04: the scenes of tests/scenes, press by press"""
        import device_scenes
        files = ("gestures.txt",) if self.world.rehearsal else ("gestures.txt", "journeys.txt")
        passed, failed, left = device_scenes.play_all(self.link, files, print, os.environ.get("SCENE", ""))
        self.recorded.append(("scenes", {"passed": passed, "failed": failed, "left out": left}))
        assert passed or failed, "no such scene"
        assert not failed, f"{len(failed)} of {len(passed) + len(failed)} differ: " + "; ".join(f"{n}: {w}" for n, w in failed[:8])
        return f"{len(passed)} scenes; {len(left)} need more than presses and are left out"

    def endurance(self):
        """G3-02: 8 hours of use without a crash, a restart or shrinking memory"""
        hours = float(os.environ.get("HOURS", "0.01" if self.world.rehearsal else "8"))
        self.link.ok("BATTERY 4000")
        begun, up, idle, rounds = time.time(), 0, [], 0
        try:
            while time.time() < begun + hours * 3600 or len(idle) < 4:
                for view in ("note", "notepage", "details", "settings", "record"):
                    self.link.ok(f"VIEW {view}"), time.sleep(1.5)
                    for _ in range(4):
                        self.link.ok("TAP switch"), time.sleep(0.8)
                if rounds % 20 == 0:
                    self.record(5)
                self.link.ok("VIEW record"), time.sleep(3)
                s = self.link.status(20)
                assert int(s["uptime"]) > up, "it restarted"
                up, rounds = int(s["uptime"]), rounds + 1
                idle.append((time.time() - begun, int(self.link.values("HEAP?", "[Heap]", "psram_free")["internal_free"])))
        finally:
            self.link.ok("BATTERY real")
        rest = idle[len(idle) // 8:]                 # the first eighth fills buffers that are kept
        mt, mv = sum(t for t, _ in rest) / len(rest), sum(v for _, v in rest) / len(rest)
        slope = sum((t - mt) * (v - mv) for t, v in rest) / max(1e-9, sum((t - mt) ** 2 for t, _ in rest)) * 3600
        self.recorded.append(("idle memory", idle))
        assert self.world.rehearsal or slope > -64, f"free memory falls by {-slope:.0f} bytes an hour"
        return f"{rounds} rounds in {(time.time() - begun) / 3600:.2f} hours, free memory changes by {slope:+.0f} bytes an hour"

    def bluetooth(self):
        """G7, R-APP-2: the strict client over real Bluetooth. A person accepts what macOS asks."""
        sys.path.insert(0, str(ROOT / "tests/contract"))
        import ble_client, extension_client
        if self.world.rehearsal:
            raise Cannot("the simulator has no radio; the same client runs in tools/validate.py contract")
        folder = ROOT / "tools/mac"
        program = self.folder / "bridge"
        built = subprocess.run(["swiftc", "-O", str(folder / "bluetooth_bridge.swift"), "-o", str(program), "-Xlinker", "-sectcreate", "-Xlinker", "__TEXT",
                                "-Xlinker", "__info_plist", "-Xlinker", str(folder / "Info.plist")], capture_output=True, text=True)
        if built.returncode:
            raise Cannot("the Bluetooth helper cannot be built: " + built.stderr[-200:])
        self.link.ok("VIEW record")
        for button in ("select", "switch"):          # both for 3 seconds: Connect, the only place where a new Mac may pair
            self.link.ok(f"TAP {button} 3400")
        self.link.until("Connect", 10, place=15)
        print("         macOS may ask twice now: for Bluetooth, and to pair with RecDev. Please allow both.", flush=True)
        bridge = subprocess.Popen([program, "5E1D40A9-2B77-4C0A-9D31-6F04B852C71E", "RecDev"], stdout=subprocess.PIPE, text=True)
        phone = None
        try:
            word = bridge.stdout.readline().split()
            if not word or word[0] != "ready":
                raise Cannot("Bluetooth: " + " ".join(word[1:]))
            phone = ble_client.Phone(int(word[1]), "mac", timeout=60)
            assert phone.pair() == 0, "pairing failed. Remove RecDev from the Mac's Bluetooth settings and repeat"
            phone.open()
            listed = phone.list()
            count = int(self.link.status()["notes"])
            assert len(listed) == count, f"{len(listed)} notes listed, {count} on the Recorder"
            number, size, created, _ = next(x for x in listed if x[3])
            assert "invented" in phone.text(number)
            begun = time.time()
            whole = phone.audio(number, "best")
            seconds = time.time() - begun
            half = phone.audio(number, "best", whole.bytes // 2)       # as after a lost link
            assert whole.payload[whole.bytes // 2:] == half.payload, "the second half differs after resuming"
            settings = extension_client.Settings(phone)
            assert settings.read()["version"] == "1"
            assert settings.write("time", time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())) == "ok"
            phone.delete(number, created)
            assert number not in [x[0] for x in phone.list()], "the deleted note is still listed"
            return f"{count} notes, text, {whole.kind} {whole.bytes / 1024 / seconds:.0f} KiB/s, resuming, settings, deleting; packets of {phone.mtu}"
        finally:
            if phone:
                phone.close()
            bridge.terminate(), bridge.wait(10)
            self.link.ask("VIEW record", "OK", 10)

    def sleep(self):
        """R-DEV-1, R-PWR-1: sleeps by itself, and is back within 2 minutes"""
        self.restart()
        self.link.until("Home", 20, place=0)
        if self.world.rehearsal:
            raise Cannot("the simulator's terminal stays while it sleeps")
        end = time.time() + 660                      # with a computer attached it stays awake for 600 s
        try:
            while time.time() < end:                 # only listening: a question would not keep it awake, but be sure
                self.link.lines(2)
            raise AssertionError("did not sleep within 660 s")
        except OSError:
            pass
        gone = time.time()
        self.reopen(130)
        assert self.link.status(15)["wake"] in ("1", "2"), "woke for another reason"
        return f"back after {time.time() - gone:.0f} s"

    def clean(self):
        """G8-03: the card is left without test notes"""
        assert self.own and not self.kept, "these notes are not mine to delete"
        if not self.link.port.is_open:               # a check before this one lost the board, which may be asleep
            self.reopen(130)
        self.link.ok("VIEW settings"), time.sleep(1.5)
        for _ in range(12):                          # Delete all is the last row; the list does not wrap by one press
            s = self.link.status()
            if s["place"] == "7" and self.last_row(s):
                break
            self.link.ok("TAP switch"), time.sleep(1.2)
        self.link.ok("TAP select"), time.sleep(1.5)
        s = self.link.status()
        assert s["place"] == "10", f"Delete all was not reached (place {s['place']})"
        self.link.ok("TAP switch"), time.sleep(1.2), self.link.ok("TAP select")
        self.link.until("delete all", 60, notes=0)
        return "no notes left"

    def last_row(self, s):
        return s["focus"] == "10"


ORDER = ("start", "version", "card", "notes", "restarts", "memory", "screens", "presses", "recording", "dead_screen", "low_battery", "wifi", "transfer",
         "contract", "stacks", "sleep", "clean")
# The short check leaves out the long wait for sleep and measures the presses used most, 3 times each instead of 10.
SHORT = tuple(n for n in ORDER if n != "sleep")
# With the owner's notes on the card. Each of these only reads, restarts or waits; anything new must do so too.
BESIDE_NOTES = ("start", "version", "card", "restarts", "memory", "stacks", "sleep")
SHORT_PRESSES = ("home_focus_newest", "home_row_next", "open_settings", "note_open_visual", "note_page_turn")
EXTRA = ("standin", "gestures", "endurance", "bluetooth")      # long, or a person must be there: only with --only


def run(link, world, only=None, short=False):
    """Returns the report's path, the number of failures and of checks that could not run."""
    stamp = time.strftime("%Y%m%d-%H%M%S")
    folder = (world.board if world.rehearsal else ROOT / "out") / "device" / stamp
    folder.mkdir(parents=True)
    c = Checks(link, world, folder)
    c.short = short and not only
    assert link.ask("STATUS?", "[Status]", 30), "the board does not answer"
    rows, bad, skipped = [], 0, 0
    wanted = set((only or "").split(","))
    if only and wanted - {*ORDER, *EXTRA}:
        raise SystemExit("No such check. There are: " + ", ".join((*ORDER, *EXTRA)))
    chosen = [n for n in (SHORT if c.short else ORDER) if not only or n in wanted or n in ("card", "notes", "clean")]
    if only:
        chosen[-1:-1] = [n for n in EXTRA if n in wanted]               # before "clean"
    while chosen:
        name, begun = chosen.pop(0), time.time()
        try:
            result, words = "PASS", getattr(c, name)()
        except Cannot as e:
            result, words, skipped = "CANNOT", str(e), skipped + 1
        except SystemExit as e:
            print(f"  STOPPED {e}")
            rows.append((name, "FAIL", str(e), 0))
            bad += 1
            break
        except Exception as e:                       # one broken check must not hide the others
            result, words, bad = "FAIL", f"{e}" or e.__class__.__name__, bad + 1
        rows.append((name, result, words, time.time() - begun))
        print(f"  {result:6} {name}: {words}", flush=True)
        if name == "notes" and result == "FAIL":     # the card was empty just before, so what is there now is ours
            try:
                c.reopen(), c.clean()
            except Exception as e:
                print(f"         Invented notes may be left on the card ({e}). Delete them on the Recorder before you repeat this step.")
        if name in ("card", "notes") and result == "FAIL":
            break
        if name == "card" and c.kept:
            if refused := [n for n in chosen if n in wanted and n not in BESIDE_NOTES]:
                raise SystemExit(f"The card holds {c.kept} notes, which I do not touch. {', '.join(refused)} can only run on an empty card.")
            chosen = [n for n in chosen if n in BESIDE_NOTES] + ["notes_stay"]
    text = [f"# Device checks {stamp}", "", "**SIMULATED: a rehearsal, no device.**" if world.rehearsal else "Real device, development image.", "",
            *([f"**Beside {c.kept} notes of the owner:** only checks that write nothing to the card.", ""] if c.kept else []),
            *(["**Short check:** without the wait for sleep, fewer restarts and presses.", ""] if c.short else []),
            f"{sum(r[1] == 'PASS' for r in rows)} passed, {bad} failed, {skipped} could not run and do not count as passed.", "",
            "| Check | Result | What was seen | Meaning | Seconds |", "|---|---|---|---|---|"]
    text += [f"| {n} | {r} | {w} | {(getattr(Checks, n).__doc__ or '').strip()} | {t:.0f} |" for n, r, w, t in rows]
    path = folder / "report.md"
    path.write_text("\n".join(text) + "\n")
    (folder / "report.json").write_text(json.dumps({"simulated": world.rehearsal, "short": c.short, "kept": c.kept, "checks": [{"name": n, "result": r, "words": w} for n, r, w, _ in rows], "values": c.recorded}, indent=1))
    return path, bad, skipped
