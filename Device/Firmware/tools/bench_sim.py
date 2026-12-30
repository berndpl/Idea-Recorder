#!/usr/bin/env python3
"""Runs the owner's unchanged bench.py against the simulator, never against a device.

    tools/bench_sim.py [--runs 10] [--shards 8] [--out FILE]

bench.py looks for a real Recorder when nothing tells it otherwise, on USB and on the network. So this wrapper
  - starts the simulator itself and takes the pseudo terminal that this very process created,
  - refuses any other port, --boot, --host and an inherited port variable,
  - always passes 127.0.0.1 as the host,
  - runs bench.py in a macOS sandbox that cannot open /dev/cu.* or /dev/tty.* and cannot connect beyond this Mac.
Shards run different presses at the same time, each against a simulator of its own. All numbers are simulated.
"""
import argparse, hashlib, json, os, pathlib, shutil, stat, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
BENCH = ROOT.parent.parent / ".local/References/Performance/bench.py"
SIM = ROOT / "build-host/recorder_sim"
PYTHON = ROOT / ".tools/pyenv/bin/python"
# Pseudo terminals on macOS are /dev/ttysNNN; USB ports are /dev/cu.* and /dev/tty.*.
SANDBOX = """(version 1)(allow default)
(deny network*) (allow network-outbound (remote ip "localhost:*"))
(deny file-read* file-write* (regex #"^/dev/(cu|tty)\\."))"""
PRESSES = ["home_focus_newest", "home_row_next", "home_page_next", "open_settings", "note_open_visual", "note_visual_to_text",
           "note_page_turn", "note_open_actions", "actions_next", "actions_back", "note_go_home", "details_open_reader",
           "settings_row_next", "settings_open_battery", "settings_open_storage", "settings_open_sleep"]


def pseudo_terminal(path):
    name = path.removeprefix("/dev/ttys")
    return path != name and name.isdigit() and stat.S_ISCHR(os.stat(path).st_mode)


def start(program, only, runs, out):
    sim = subprocess.Popen([program, "--real", "--no-window", "--script", "-", "--setup", "owner", "--notes", "24"],
                           stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    line = sim.stdout.readline().split()
    if len(line) != 2 or line[0] != "terminal" or not pseudo_terminal(line[1]):
        sim.kill()
        sys.exit("The simulator gave no pseudo terminal. Nothing was run.")
    env = {k: v for k, v in os.environ.items() if k not in ("RECORDER_PORT",)}
    env["RECORDER_PORT"] = line[1]
    sim.stdin.write("switch\nwait 3000\n"), sim.stdin.flush()     # clears the notice "Development build"
    sim.stdout.readline(), sim.stdout.readline()
    log = open(str(out) + ".log", "w")
    command = ["sandbox-exec", "-p", SANDBOX, str(PYTHON), str(BENCH), "--runs", str(runs), "--host", "127.0.0.1",
               "--only", ",".join(only), "--out", str(out)]
    return sim, subprocess.Popen(command, env=env, stdout=log, stderr=log), log


def main():
    a = argparse.ArgumentParser(allow_abbrev=False)
    a.add_argument("--runs", type=int, default=10)
    a.add_argument("--shards", type=int, default=8)
    a.add_argument("--only", default=",".join(PRESSES))
    a.add_argument("--out", default=str(ROOT / "out/bench-sim.json"))
    args, rest = a.parse_known_args()
    if rest:
        sys.exit(f"Refused: {' '.join(rest)}. Only the simulator can be measured here; see docs/DEPLOY.md for a device.")
    if os.environ.get("RECORDER_PORT"):
        sys.exit("Refused: RECORDER_PORT is set. This wrapper chooses the port itself.")
    if not BENCH.exists():
        sys.exit("bench.py is private and not in this folder: nothing to run.")
    names = args.only.split(",")
    pathlib.Path(args.out).parent.mkdir(parents=True, exist_ok=True)
    folder = tempfile.mkdtemp(prefix="bench-sim-")
    program = shutil.copy2(SIM, folder)                          # a build during the run must not change what is measured
    jobs = []
    for i in range(min(args.shards, len(names))):
        jobs.append((*start(program, names[i::args.shards], args.runs, f"{folder}/{i}.json"), f"{folder}/{i}.json"))
    result, good = {"simulated": True, "bench_sha256": hashlib.sha256(BENCH.read_bytes()).hexdigest(), "shards": []}, True
    for sim, bench, log, out in jobs:
        good = bench.wait() == 0 and good
        sim.stdin.close(), sim.wait(), log.close()
        text = open(out + ".log").read()
        if not os.path.exists(out):
            print(text), sys.exit(1)
        result["shards"].append(json.load(open(out)))
    json.dump(result, open(args.out, "w"), indent=1)
    shutil.rmtree(folder)
    print(f"SIMULATED numbers, written to {args.out}")
    limits = {}
    base = BENCH.parent / "baseline.json"
    if base.exists():
        limits = json.load(open(base)).get("interactions", {})
    for shard in result["shards"]:
        for name, r in shard.get("interactions", {}).items():
            ink, was = r.get("ink_ms") or {}, (limits.get(name, {}).get("ink_ms") or {})
            ok = ink.get("n") == args.runs and not r.get("missed") and not r.get("skipped") and ink["median"] <= was.get("median", 1 << 30)
            good = good and ok
            print(f"{'ok  ' if ok else 'FAIL'} {name:24} median {ink.get('median')} (baseline {was.get('median')}) n {ink.get('n')} missed {r.get('missed')} skipped {r.get('skipped')}")
    sys.exit(0 if good else 1)


if __name__ == "__main__":
    main()
