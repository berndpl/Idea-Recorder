#!/usr/bin/env python3
"""Tests tools/performance.py: it must notice a planted slowdown, stay silent about noise, and never mix kinds of runs.
    python3 tests/performance_history.py [--page FILE]     --page writes the page of the invented history, to look at"""
import json, pathlib, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import performance as P  # noqa: E402

bad = 0
def check(ok, what):
    global bad
    bad += not ok
    print("ok  " if ok else "FAIL", what)


folder = pathlib.Path(tempfile.mkdtemp(prefix="performance-"))
history, page = folder / "h.jsonl", folder / "page.html"
START = {"press.settings_open_battery": 665, "press.note_open_visual": 1065, "press.note_page_turn": 666, "memory_free": 184311, "memory_lowest": 151300, "image": 1517680, "memory_fixed": 46656, "wav_rate": 400}
OLD = {"old": True, "date": "2026-01-01", "note": "invented", "values": {"press.settings_open_battery": 1310, "press.settings_open_storage": 6291, "press.note_page_turn": 688}}


def row(day, good=True, **changes):
    return {"date": f"2026-01-{day:02} 10:00", "version": "0.0.0", "commit": f"c{day:06}", "source": "s", "good": good, "simulated": False,
            "values": {**START, **{k.replace("__", "."): v for k, v in changes.items()}}}


def keys(rows, new):
    return [k for k, _ in P.slower([OLD, *rows], new)]


# --- What counts as slower
check(keys([], row(2)) == [], "nothing to compare with: no warning, and the old firmware is not taken for a check")
check(keys([row(2)], row(3, press__settings_open_battery=1300)) == ["press.settings_open_battery"], "Battery at 1300 instead of 665 ms, though faster than the old firmware")
check(keys([row(2)], row(3, press__settings_open_battery=695)) == [], "30 ms more is still noise")
check(keys([row(2)], row(3, press__settings_open_battery=696)) == ["press.settings_open_battery"], "31 ms more is not")
check(keys([row(2)], row(3, press__note_open_visual=1107)) == [], "a long press: 4 % allowed")
check(keys([row(2)], row(3, press__note_open_visual=1108)) == ["press.note_open_visual"], "a long press: more than 4 % is not")
check(keys([row(2)], row(3, memory_free=184311 - 4096, memory_lowest=151300 - 4097)) == ["memory_lowest"], "less free memory is worse, from 4 KB on")
check(keys([row(2)], row(3, memory_free=250000, image=900000, wav_rate=900, press__settings_open_battery=300)) == [], "better values never warn")
check(keys([row(2)], row(3, image=1517680 + 32769, memory_fixed=46656 + 1025, wav_rate=299)) == ["memory_fixed", "image", "wav_rate"], "a larger image, more fixed memory, a slower transfer")
check(keys([row(2 + i, press__settings_open_battery=665 + 10 * i) for i in range(4)], row(9, press__settings_open_battery=705)) == ["press.settings_open_battery"], "small steps add up")
check(keys([row(2)] + [row(3 + i, press__settings_open_battery=800) for i in range(5)], row(9, press__settings_open_battery=800)) == [], "an accepted slowdown stops warning after 5 checks")
check(keys([row(2), row(3, good=False, press__settings_open_battery=100)], row(4)) == [], "a failed check is no measure for others")

# --- Reading reports
def report(name, results=("PASS",), simulated=False, **bench):
    f = folder / name
    f.mkdir()
    (f / "report.json").write_text(json.dumps({"simulated": simulated, "checks": [{"name": "presses", "result": r, "words": "private words"} for r in results],
                                               "values": [["heap", {"internal_free": "184000", "internal_min": "151000"}], ["transfer", {"wav_rate": 410}]]}))
    if bench:
        (f / "bench.json").write_text(json.dumps({"interactions": bench}))
    return f


ink = lambda m, **more: {"ink_ms": {"n": 10, "median": m}, "missed": 0, "skipped": [], **more}
first = report("20260110-101112", note_page_turn=ink(666), actions_next=ink(600, skipped=["x"]), actions_back=ink(600, missed=1), open_settings={"ink_ms": None})
said = P.add(first, "nobody", history, page, folder)
line = json.loads(history.read_text())
check(line["date"] == "2026-01-10 10:11" and line["good"] and line["values"] == {"press.note_page_turn": 666, "memory_free": 184000, "memory_lowest": 151000, "wav_rate": 410}, "a report becomes one line; presses not fully measured are left out")
check("private words" not in history.read_text() + page.read_text(), "no text of a report gets into the history or the page")
check("no earlier" in said[0], "the first check says that there is nothing to compare with")
check("already" in P.add(first, "nobody", history, page, folder)[0] and len(P.load(history)) == 1, "the same check is entered once")
said = P.add(report("20260111-101112", ("PASS", "FAIL"), note_page_turn=ink(900)), "nobody", history, page, folder)
check(said[0].startswith("SLOWER") and "900 ms instead of 666" in said[0] and not P.load(history)[1]["good"], "a slower, failed check says so and is marked")
empty = folder / "20260112-101112"
empty.mkdir(), (empty / "report.json").write_text(json.dumps({"simulated": False, "checks": [], "values": []}))
check("Nothing was measured" in P.add(empty, "nobody", history, page, folder)[0] and len(P.load(history)) == 2, "a check without measurements adds nothing")
kit = folder / "build-release"
kit.mkdir(), (kit / "kit.json").write_text(json.dumps({"source": "other"}))
check(P.sizes("this", folder) == {}, "sizes of an image from other source are not used")
r = subprocess.run([sys.executable, str(ROOT / "tools/performance.py"), "add", str(report("20260113-101112", simulated=True, note_page_turn=ink(1)))], capture_output=True, text=True)
check(r.returncode != 0 and "real Recorder" in r.stderr, "a rehearsal cannot be added to the real history")

# --- The page
import random
chance = random.Random(3)
rows = [OLD]
for i in range(9):
    values = {k: round(v + chance.randint(-3, 3)) for k, v in START.items()}
    values.update({f"press.{k}": 665 + chance.randint(-4, 4) for k in P.PRESSES if f"press.{k}" not in START})
    if i < 3: del values["wav_rate"]
    if i == 8: values["press.settings_open_battery"] = 742
    rows.append({**row(2 + i, good=i != 5), "values": values})
P.write_page(rows, page)
text = page.read_text()
check(text.count("⚠ Open Battery") == 1 and "742 ms instead of" in text, "the page names the planted slowdown")
check("old firmware far above" in text and "http" not in text, "a far away old value is said in words; the page loads nothing from the network")
P.write_page([], page), P.write_page([OLD], page)
check("No full check yet" in page.read_text(), "an empty history gives a page too")
if "--page" in sys.argv:
    P.write_page(rows, pathlib.Path(sys.argv[sys.argv.index("--page") + 1]))
real = P.load(P.HISTORY)
check(bool(real) and real[0].get("old") and all(set(r["values"]) <= set(P.VALUES) for r in real) and not any(r.get("simulated") for r in real), "docs/performance.jsonl can be read and holds only known values of real checks")
sys.exit(bool(bad))
