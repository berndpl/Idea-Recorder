#!/usr/bin/env python3
"""What a busy board or computer does to the console, and the device checks must stand: an answer cut in the middle (USB drops the
rest), and an answer that takes longer than the time after which a question is asked again."""
import pathlib, sys, time
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import device_checks

WHOLE = "[Status] version=0.1.0 place=2 notes=12 address=-"
CUT = ["[Status] version=0.1.0 place=2 notes=1", "[Status] ver", "[Status]", "[Status] version=0.1.0 pl[Card] ready", "[Status] version=0.1.0 no[Status] version=0.1.0 place=2 notes=12 address=-"]


class Link(device_checks.Link):
    def __init__(self, answers): self.answers, self.asked = list(answers), 0
    def ask(self, line, start, seconds=5):
        self.asked += 1
        return self.answers.pop(0) if self.answers else None


for cut in CUT:
    link = Link([cut, WHOLE])
    assert link.status() == {"version": "0.1.0", "place": "2", "notes": "12", "address": "-"} and link.asked == 2, cut
try:
    Link([]).status(0.2)
    sys.exit("a silent board went unnoticed")
except AssertionError as e:
    assert "does not answer" in str(e)


class Board:
    """Answers NOTES and TAP only after 2.4 s, as a loaded one may."""
    def __init__(self): self.out, self.got, self.made = [(0, "[Status] old=1 address=-")], [], False
    @property
    def in_waiting(self): return sum(t <= time.time() for t, _ in self.out)
    def write(self, data):
        line, now = data.decode().strip(), time.time()
        self.got.append(line)
        if line.startswith("NOTES"): self.out.append((now + 2.4, "ERR the card is missing or holds notes" if self.made else "OK")); self.made = True
        elif line.startswith("TAP"): self.out.append((now + 2.4, "OK"))
        else: self.out.append((now + 2.2, "[Status] notes=24 address=-"))
    def read(self, _):
        time.sleep(0.01)
        ready, self.out = [x for t, x in self.out if t <= time.time()], [(t, x) for t, x in self.out if t > time.time()]
        return "".join(x + "\n" for x in ready).encode()


link = object.__new__(device_checks.Link)
link.port, link.rest = Board(), b""
link.ok("NOTES 24", 40), link.ok("TAP select")
assert link.status(8) == {"notes": "24", "address": "-"}
assert link.port.got.count("NOTES 24") == 1 and link.port.got.count("TAP select") == 1, link.port.got


class Script(Board):
    """Answers each question with the next of its texts, all of it at once, as the board does."""
    def __init__(self, *texts): self.out, self.got, self.texts = [], [], list(texts)
    def write(self, data): self.got.append(data), self.out.append((0, self.texts.pop(0) if len(self.texts) > 1 else self.texts[0]))


def linked(*texts):
    link = object.__new__(device_checks.Link)
    link.port, link.rest = Script(*texts), b""
    return link


def fails(work, words):
    try: work()
    except AssertionError as e: assert words in str(e), e
    else: sys.exit(f"went unnoticed: {words}")


# The start report comes in one piece. Every part must be read, and a missing one is not a good one.
def start(silent=None, parts=device_checks.START_PARTS): return "\n".join(f"[Start] {p} {'SILENT' if p == silent else 'ok'} 3 ms" for p in parts)
class World: rehearsal = False
def check(link): return device_checks.Checks(link, World, None).start()
assert check(linked(start())) == "no part is silent"
assert check(linked(start(parts=device_checks.START_PARTS[:4]) + "\n[Start] clo", start())) == "no part is silent"
for part in device_checks.START_PARTS: fails(lambda: check(linked(start(silent=part))), f"{part} SILENT")
short = linked(start(parts=device_checks.START_PARTS[:-1]))
fails(lambda: short.report("START?", "[Start]", device_checks.START_PARTS, 1), "lacks: memory")

# A picture has 5000 bytes. A cut one is asked for again, and never compared.
assert linked("SCREEN " + "ff" * 600, "SCREEN " + "ff" * 5000).screen() == b"\xff" * 5000
fails(linked("SCREEN " + "ff" * 600).screen, "no complete picture")


# A board that goes on running is not one that restarted.
class Running:
    began = time.time() - 60
    def send(self, line): pass
    def lines(self, seconds): return []
    def started(self, seconds=4): return True
    def status(self, seconds=5): return {"uptime": str(int((time.time() - self.began) * 1000))}
    def until(self, what, seconds, **wanted): return self.status()
fails(device_checks.Checks(Running(), World, None).restarts, "did not restart")


# After a restart nothing may be sent before the board has reported its start: it can hang the USB part of the chip.
class Starting:
    def __init__(self): self.said, self.sent = ["ESP-ROM", "[Start] battery hold ok 0 ms", "[Start] version 0.1.0 development"], []
    def send(self, line): self.sent.append((line, len(self.said)))
    def lines(self, seconds): return [self.said.pop(0)] if self.sent and self.said else []
    started = device_checks.Link.started
    def status(self, seconds=5): self.send("STATUS?")
early = Starting()
device_checks.Checks(early, World, None).restart()
assert early.sent == [("RESTART", 3), ("STATUS?", 0)], early.sent
print(f"{len(CUT)} cut answers noticed, and the start report, pictures and restarts are read in full")
