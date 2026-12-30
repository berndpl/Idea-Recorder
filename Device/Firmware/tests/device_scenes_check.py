"""Plays the scenes that tools/device_scenes.py can play against simulators in real time, many at once.

It proves the player, not a Recorder: the same scenes already pass in the simulator's own time.
"""
import pathlib, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import device_checks, device_scenes                                    # noqa: E402

every = [(f, x) for f in ("gestures.txt", "journeys.txt") for x in device_scenes.read(f)]
can = [x[1] for x in every if not device_scenes.reason(*x[1]) and (len(sys.argv) < 2 or sys.argv[1] in x[1][0])]
LANES = 24


def lane(i):
    twin = subprocess.Popen([ROOT / "build-host/recorder_sim", "--real", "--no-window", "--script", "-", "--notes", "0"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    link = device_checks.Link(twin.stdout.readline().split()[1])
    bad = []
    try:
        link.status(20), link.ok(f"CLOCK {int(time.time())}"), link.ok("NOTES 24", 60), link.ok("BATTERY 4000")
        player = device_scenes.Player(link)
        for name, _, lines in can[i::LANES]:
            try:
                player.play(name, lines)
            except (device_scenes.Differs, AssertionError) as e:
                bad.append(f"{name}: {e}")
    finally:
        link.close(), twin.stdin.close(), twin.wait(30)
    return bad


with ThreadPoolExecutor(LANES) as pool:
    bad = sum(pool.map(lane, range(LANES)), [])
print("\n".join(bad))
print(f"{len(can)} of {len(every)} scenes can be played with presses alone, {len(bad)} differ")
sys.exit(bool(bad) or not can)
