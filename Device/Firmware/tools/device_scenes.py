"""Plays the scenes of tests/scenes on a Recorder with the development image, press by press over USB.

The same files run in the simulator (tools/sim/script.cpp), where they can also change the battery, the card, the
network and the clock. Here only presses, waiting and looking exist. Scenes that need more, or a waiting time over
two minutes, are left out and named in the report: they are not passed.
"""
import pathlib, re, time

SCENES = pathlib.Path(__file__).resolve().parent.parent / "tests/scenes"
PLACES = ("home explain note menu playing details part sheet battery storage deleteall ask reset resetcard resetend "
          "connect radio nocard charge unsupported").split()
KNOWN = {"around", "on", "select", "switch", "double", "both", "down", "up", "wait", "settle", "until", "expect", "times", "either"}
KEYS = {"place", "sheet", "position", "focus", "page", "notes", "recording", "held", "moment", "undo", "shots", "settled"}


class CannotPlay(Exception):
    """This scene needs more than buttons."""


class Differs(Exception):
    """The Recorder did something else."""


def read(name):
    """The scenes of a file: name, header values, lines."""
    out = []
    for line in (SCENES / name).read_text().splitlines():
        head = re.match(r"\[([^\]]+)\](.*)", line)
        if head:
            out.append((head[1], dict(x.split("=", 1) for x in head[2].split()), []))
        elif line.strip() and not line.startswith("#") and out:
            out[-1][2].append(line.strip())
    return out


OTHERWISE = {"home-note-third--": "a note without text at the third place", "T-delete-all": "deletes all notes, which the check does at its end anyway"}


def reason(name, header, lines):
    """Why this scene cannot be played with presses alone, or None."""
    for start, why in OTHERWISE.items():
        if name.startswith(start):
            return why
    if header.get("setup", "D") != "D":
        return "another setup"
    if header.get("notes") == "0":
        return "an empty card"
    for line in lines:
        for one in re.split(r"&&|\|\|", re.sub(r"^(either|times \d+) ", "", line)):
            w = one.split()
            if w[0] not in KNOWN or w[0] in ("around", "on") and len(w) > 1:
                return " ".join(w[:2])
            if w[0] in ("expect", "until") and not set(w[1::2][:1] if w[0] == "until" else w[1::2]) <= KEYS:
                return "looks at " + " ".join(w[1::2])
            if w[0] == "wait" and int(w[1]) > 120000:
                return "a long wait"
    return None


LIBRARY = 26                                          # notes in the simulator's library "L", for which the scenes were written


class Player:
    """The card holds other notes than the simulator's, so numbers of notes and rows near the end are compared with what
    was there when the scene began. Recordings that a scene made are deleted before the next one."""

    def __init__(self, link):
        self.link, self.shots, self.count, self.release = link, 0, 0, 0.0
        self.mine = int(link.status(15)["notes"])     # everything above this was recorded by a scene

    def play(self, name, lines):
        if name == "AC-UI-3":                         # 200 presses go round the list: Record and all notes
            lines = lines[:-1] + [f"expect position {200 % (self.fresh() + 1) - 1}"]
            self.count = LIBRARY
        for i, line in enumerate(lines):
            self.obey(line, lines[i + 1:])

    def value(self, s, key):
        n = int(s[key])
        if key == "shots":                            # counted since the device started
            return n - self.shots
        return n + LIBRARY - self.count if key == "notes" or key == "position" and n > LIBRARY - 6 - (LIBRARY - self.count) else n

    def number(self, key, text):
        return PLACES.index(text) if key == "place" and text in PLACES else int(text)

    def tap(self, button, ms=60):
        self.link.ok(f"TAP {button} {ms}")

    def obey(self, line, after=()):
        what, *w = line.split()
        if what in ("around", "on"):
            self.home()
        elif what in ("select", "switch"):
            ms = int(w[0]) if w else 60
            self.tap(what, ms), time.sleep(ms / 1000)
        elif what == "double":
            self.tap(w[0]), time.sleep(0.12), self.tap(w[0])
        elif what == "both":
            ms = int(w[0]) if w else 300
            self.tap("select", ms), self.tap("switch", ms), time.sleep(ms / 1000)
        elif what == "down":                          # one press as long as all waiting until the matching "up"
            held, looks = 0, False
            for x in after:
                p = x.split()
                if p[0] == "up" and p[1:] == w:
                    break
                looks = looks or p[0] == "expect"
                held += {"wait": lambda: int(p[1]), "select": lambda: 60, "switch": lambda: 60}.get(p[0], lambda: 0)()
            held += 1500 if looks else 0               # asking takes time too
            self.release = time.time() + held / 1000
            self.tap(w[0], max(60, held))
        elif what == "up":
            time.sleep(max(0.05, self.release - time.time() + 0.05))
        elif what == "wait":
            time.sleep(int(w[0]) / 1000)
        elif what == "settle":
            self.link.until("a quiet screen", 20, settled=1)
        elif what == "until":
            end, want = time.time() + (int(w[2]) if len(w) > 2 else 60000) / 1000 + 2, self.number(w[0], w[1])
            while (got := self.value(self.link.status(), w[0])) != want:
                if time.time() > end:
                    raise Differs(f"{w[0]} is {got}, expected {w[1]}")
                time.sleep(0.1)
        elif what == "expect":
            end = time.time() + 2                     # a real screen and card are a little later than the simulated ones
            while True:
                s = self.link.status()
                bad = [f"{k} is {self.value(s, k)}, expected {v}" for k, v in zip(w[::2], w[1::2]) if self.value(s, k) != self.number(k, v)]
                if not bad:
                    return
                if time.time() > end:
                    raise Differs(", ".join(bad))
                time.sleep(0.2)
        elif what == "times":
            for _ in range(int(w[0])):
                self.obey(" ".join(w[1:])), time.sleep(0.7)
        elif what == "either":
            why = []
            for way in " ".join(w).split("||"):
                try:
                    return [self.obey(x.strip()) for x in way.split("&&")]
                except Differs as e:
                    why.append(str(e))
            raise Differs(" / ".join(why))
        else:
            raise CannotPlay(what)

    def fresh(self):
        return self.home()

    def remove_newest(self):
        """Deletes one recording of ours by its menu, whose last row is Delete."""
        self.link.ok("VIEW actions"), self.link.until("the menu", 8, place=3, settled=1)
        last = 0
        for _ in range(9):
            self.tap("switch"), time.sleep(0.6)
            focus = int(self.link.status()["focus"])
            if focus < last:
                break
            last = focus
        for _ in range(9):
            if int(self.link.status()["focus"]) == last:
                break
            self.tap("switch"), time.sleep(0.6)
        self.tap("select"), self.link.until("Deleted", 5, undo=1)
        self.tap("switch"), self.link.until("gone", 8, undo=0)

    def home(self):
        """The start of every scene: Home with Record focused, nothing waiting, nothing playing."""
        for _ in range(4):
            s = self.link.status(15)
            if s["recording"] == "1" or s["place"] in ("4", "16"):          # recording, playing, radio: any press ends it
                self.tap("select"), time.sleep(3)
                continue
            if s["undo"] == "1":
                self.tap("select"), time.sleep(1.5)                          # takes the deleted note back
            if self.link.ask("VIEW record", "OK", 8) == "OK":
                self.link.until("Record", 15, place=0, position=-1, recording=0, undo=0, settled=1)
                time.sleep(0.7)
                s = self.link.status()
                if int(s["notes"]) > self.mine:
                    for _ in range(int(s["notes"]) - self.mine):
                        self.remove_newest()
                    return self.home()
                self.shots, self.count = int(s["shots"]), int(s["notes"])
                self.mine = min(self.mine, self.count)
                return self.count
            time.sleep(1)
        raise Differs("Home was not reached")


def play_all(link, files, say=lambda *_: None, only=""):
    """Every scene of these files. Returns passed names, failures and left out ones, each with a reason."""
    player, passed, failed, left = Player(link), [], [], []
    for name, header, lines in (x for f in files for x in read(f)):
        if only and only not in name:
            continue
        why = reason(name, header, lines)
        if why:
            left.append((name, why))
            continue
        try:
            player.play(name, lines)
            passed.append(name)
        except (Differs, AssertionError) as e:
            failed.append((name, str(e)))
            say(f"         differs: {name}: {e}")
        except CannotPlay as e:
            left.append((name, str(e)))
    try:
        player.home()                                 # the checks after this one begin on Home
    except (Differs, AssertionError) as e:
        failed.append(("back Home at the end", str(e)))
    return passed, failed, left
