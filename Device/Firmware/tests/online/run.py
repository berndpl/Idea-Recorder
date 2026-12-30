#!/usr/bin/env python3
"""Runs the online services against the stand-in servers and prints a JSON report.

    python3 tests/online/run.py [build-host/online_driver] [--only TEXT]

All times inside the driver are simulated: 40 times faster, and pauses are skipped. The provider
and the radio station are servers of servers.py on 127.0.0.1; the driver's network
knows no other address. No account, key or outside connection is used.

tone-440hz.mp3 is a calculated tone, made with ffmpeg 8 and LAME:
    ffmpeg -f lavfi -i "sine=frequency=440:sample_rate=44100:duration=1" -ac 2 -c:a libmp3lame -b:a 128k \
        -write_xing 0 -id3v2_version 0 -map_metadata -1 -bitexact -f mp3 tone-440hz.mp3
"""
import json
import os
import subprocess
import sys
import time

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import servers  # noqa: E402

args = [a for a in sys.argv[1:] if not a.startswith("--")]
only = sys.argv[sys.argv.index("--only") + 1] if "--only" in sys.argv else ""
if only:
    args = [a for a in args if a != only]
DRIVER = args[0] if args else os.path.join(HERE, "..", "..", "build-host", "online_driver")
results = []


def drive(*command):
    p = subprocess.run([DRIVER, *map(str, command)], capture_output=True, text=True, timeout=60)
    if p.returncode:
        raise AssertionError("driver ended with %d: %s" % (p.returncode, p.stderr[-600:]))
    return json.loads(p.stdout)


def case(name):
    def add(f):
        if only not in name:
            return f
        start, problems = time.time(), []
        try:
            f(lambda ok, text: ok or problems.append(text))
        except Exception as e:  # a crash is a failed case, not the end of the report
            problems.append("%s: %s" % (type(e).__name__, e))
        results.append({"id": name, "result": "FAIL" if problems else "PASS", "problems": problems, "seconds": round(time.time() - start, 2)})
        return f
    return add


def marks(seconds):
    return " ".join("s%d" % i for i in range(seconds))


def uploads(s):
    return sum(1 for path, _ in s.log if "audio" in path)


# state after the first answer, events that must occur, state in the end, uploads in the end
MODES = {
    "success": ("done", "ready", 1), "silence": ("nospeech", "nospeech", 1), "401": ("waiting", "failed key", 1), "401-early": ("waiting", "failed key", 1),
    "429-load": ("done", "failed busy", 2), "429-credit": ("done", "failed credit", 2), "500": ("done", "failed busy", 2), "timeout": ("done", "failed busy", 2),
    "trickle": ("done", "failed busy", 2), "cut:300000": ("done", "failed offline", 2), "cut-reply": ("done", "failed offline", 2),
    "model-gone": ("failed", "failed model", 1), "broken": ("done", "failed broken", 2), "huge": ("done", "failed broken", 2),
}
for mode, (state, event, count) in MODES.items():
    @case("AC-ONL-1 " + mode if mode != "model-gone" else "AC-ONL-9 model-gone")
    def run(check, mode=mode, state=state, event=event, count=count):
        s = servers.provider([mode], chunked=mode == "success")
        r = drive("provider", s.port, 20, 30)
        check(r["state"] == state, "state %s, expected %s" % (r["state"], state))
        check(event in r["events"], "no event %r in %s" % (event, r["events"]))
        check(uploads(s) == count, "%d uploads" % uploads(s))
        check(r["audioUnchanged"], "audio changed")
        check(not s.problems, str(s.problems))
        check(r["text"] == (marks(20) if state == "done" else ""), "text")
        check(r["stored"] == (["text 1", "insights 1", "formatted 1"] if state == "done" else []), "stored %s" % r["stored"])
        if state == "done":
            check(r["insights"]["madeBy"] == s.text_model and r["insights"]["reflection"]["perspective"] == "pressure-test", "insights")
            check(abs(r["insights"]["estimatedCostUSD"] - 0.00035) < 1e-9, "cost")
            check([n for n, _ in s.sent] == ["insights", "formatted"], "text requests")

for minutes in (4, 12, 14, 19, 21, 60):
    @case("AC-ONL-5 %d minutes" % minutes)
    def run(check, minutes=minutes):
        s = servers.provider()
        r = drive("provider", s.port, minutes * 60, 240)
        check(r["text"] == marks(minutes * 60), "the transcript misses or repeats something")
        check(s.position == minutes * 60 * servers.RATE and s.crc == r["crc"], "the parts are not the recording")
        check(not s.problems, str(s.problems[:5]))
        lengths = [n / servers.RATE for _, n, _ in s.parts]
        if minutes <= 4:
            check(len(lengths) == 1, "a short note was cut")
        else:
            check(all(165 <= n <= 195 for n in lengths[:-1]) and lengths[-1] <= 240, "lengths %s" % lengths)
        check(all(quiet for _, _, quiet in s.parts[:-1]), "not cut at a quiet point")


@case("AC-ONL-5 no pause anywhere")
def run(check):
    s = servers.provider()
    r = drive("provider", s.port, 600, 240, "relentless")
    check(r["text"] == marks(600) and s.crc == r["crc"] and not s.problems, "incomplete %s" % s.problems[:3])


for part in (1, 2, 3, 4):
    @case("AC-ONL-6 cut in part %d" % part)
    def run(check, part=part):
        modes = ["success"] * (part - 1) + ["cut:2000000"]
        once = servers.provider(modes)
        r = drive("provider", once.port, 750, 1)
        check(r["state"] == "waiting" and r["text"] == "" and r["stored"] == [], "something incomplete was stored")
        s = servers.provider(modes)
        r = drive("provider", s.port, 750, 30)
        check(r["text"] == marks(750) and s.crc == r["crc"], "the retry did not complete the note")
        check(uploads(s) == len(s.parts) + 1, "a finished part was paid for twice")
        check(not s.problems, str(s.problems[:3]))


@case("AC-ONL-6 reply lost in part 3")
def run(check):
    s = servers.provider(["success", "success", "cut-reply"])
    r = drive("provider", s.port, 750, 30)
    check(r["text"] == marks(750) and s.crc == r["crc"] and not s.problems, "text %s" % s.problems[:3])


@case("ONL insights fail, transcript stays")
def run(check):
    s = servers.provider(text_modes=["500"])
    r = drive("provider", s.port, 10, 30)
    check(r["state"] == "done" and r["text"] == marks(10), "transcript")
    check(uploads(s) == 1, "the recording was sent again")
    check(r["insights"] is not None, "insights were not tried again")


@case("RADIO stream with titles")
def run(check):
    with open(os.path.join(HERE, "tone-440hz.mp3"), "rb") as f:
        s = servers.radio(f.read(), 8)
    r = drive("radio", s.port)
    check(r["states"] == [1, 2, 3, 1, 4], "states %s" % r["states"])  # connects again after the end, then unavailable
    check(7.5 < r["seconds"] < 8.5, "%s s of sound" % r["seconds"])
    check(not s.problems, str(s.problems))


failed = [r for r in results if r["result"] == "FAIL"]
print(json.dumps({"suite": "online, simulated", "passed": len(results) - len(failed), "failed": len(failed), "cases": results}, indent=1))
sys.exit(1 if failed or not results else 0)
