#!/usr/bin/env python3
"""One command per check of docs/RUBRIC.md, see docs/VALIDATE.md.

    tools/validate.py test            everything that runs on the computer alone, in under two minutes
    tools/validate.py list            all checks, with what they do
    tools/validate.py <check> ...     one or several, one after the other
    tools/validate.py all             every check that needs no private file and no device

Output goes to the terminal and to out/validation/<commit>/<check>/. Exit code 0 only if every step passed.
No check opens a serial port or needs a network. Only `compare` and `bench-sim` read files outside this folder.
"""
import json, os, pathlib, platform, shutil, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
PY = sys.executable


def tools_env():
    """The pinned tools of this project or of a folder above; otherwise what the shell offers."""
    for folder in (ROOT, *ROOT.parents):
        script = folder / ".tools/env.sh"
        if script.exists():
            text = subprocess.run(["bash", "-c", '. "$1" && env -0', "-", str(script)], capture_output=True, text=True).stdout
            return dict(x.split("=", 1) for x in text.split("\0") if "=" in x)
    return dict(os.environ)


ENV = tools_env()
IDF_PY = str(pathlib.Path(ENV["IDF_PYTHON_ENV_PATH"]) / "bin/python") if "IDF_PYTHON_ENV_PATH" in ENV else PY


def part(program, i, n):
    return (f"{program}-{i + 1}", ["env", f"PART={i + 1}/{n}", f"build-host/{program}"])


def host(*targets, folder="build-host", sanitize="address,undefined"):
    return [("configure", ["cmake", "-G", "Ninja", "-S", "tests", "-B", folder, f"-DSANITIZE={sanitize}"]), ("build", ["ninja", "-C", folder, *targets])]


# Each check: what it does, then stages. The commands of a stage run side by side; a failed stage ends the check.
CONTRACT = ("contract", [PY, "tests/contract/run.py", "build-host/contract_server"])
ONLINE = ("online", [PY, "tests/online/run.py"])
JOURNEYS = ("journeys", [PY, "tools/capture.py", "--parts", "8", "--out", "out/journeys", "tests/scenes/journeys.txt", "tests/scenes/gestures.txt"])
CAPTURE = ("capture", [PY, "tools/capture.py", "--parts", "10"])
CHECKS = {
    "test": ("TEST: all tests with memory and undefined-behavior checks, the contract and online clients, the deployment tool's tests, the dependency rules",
             [[s] for s in host()] + [[part("tests", i, 4) for i in range(4)] + [part("device_tests", i, 3) for i in range(3)] + [("glue_tests", ["build-host/glue_tests"])]
              + [JOURNEYS, CONTRACT, ONLINE, ("rules", [PY, "tools/rules.py"]), ("bench-guard", [PY, "tests/bench_guard.py"]), ("performance", [PY, "tests/performance_history.py"]), ("cut-answers", [IDF_PY, "tests/cut_answers.py"]), ("read-settings", [IDF_PY, "tests/read_settings.py"]), ("commit-hooks", [PY, "tests/commit_hooks.py"]), ("deploy-tool", [IDF_PY, "tests/deploy/run.py"]), ("download", [IDF_PY, "tests/download.py"])]]),
    "build-dev": ("BUILD-DEV: the development image, its size and fixed memory", [[("build", ["bash", "tools/build.sh", "dev"])]]),
    "build-release": ("BUILD-REL: the release image, its size and fixed memory", [[("build", ["bash", "tools/build.sh", "release"])]]),
    "build-selftest": ("The self-test image", [[("build", ["bash", "tools/build.sh", "selftest"])]]),
    "journeys": ("JOURNEYS: the journeys of spec section 2 and all cells of the gesture table",
                 [[s] for s in host("captures")] + [[JOURNEYS]]),
    "capture": ("CAPTURE: every screen, as pictures in out/captures", [[s] for s in host("captures")] + [[CAPTURE]]),
    "compare": ("COMPARE: the pictures of `capture` with the owner's private references; gallery in out/gallery", [[("compare", [PY, "tools/compare.py", "out/captures"])]]),
    "faults": ("FAULTS: a power cut at every sector write, and card faults", [[s] for s in host("faults")] + [[("faults", ["build-host/faults", "--out", "out/faults.json"])]]),
    "contract": ("CONTRACT: the clients for Wi-Fi, Bluetooth and the settings extension", [[s] for s in host("contract_server")] + [[CONTRACT]]),
    "online": ("ONLINE: transcription and radio against stand-in servers", [[s] for s in host("online_driver")] + [[ONLINE]]),
    "budget": ("BUDGET: refreshes, card reads and estimated time of every press, with 10, 100 and 1000 notes", [[s] for s in host("budget")] + [[("budget", ["build-host/budget", "--out", "out/budget.json"])]]),
    "soak": ("SOAK: seven simulated days with sleep, and more than 24 hours awake (about 6 minutes)", [[s] for s in host("soak")] + [[("soak", [PY, "tools/soak.py"])]]),
    "busy": ("Recording while card, screen, network and app are busy, on real threads with the race checker",
             [[s] for s in host("busy", "tests", folder="build-tsan", sanitize="thread")]
             + [[("short", ["build-tsan/busy", "8", "3"]), ("minute", ["build-tsan/busy", "62", "1"]), ("recorder", ["build-tsan/tests", "recording"])]]),
    "bench-sim": ("BENCH-SIM: the owner's unchanged bench.py against the simulator", [[s] for s in host("recorder_sim")] + [[("bench", [PY, "tools/bench_sim.py", "--runs", "10", "--out", "out/bench-sim-10.json"])]]),
    "fuzz": ("Long random input for everything that reads foreign data", [[s] for s in host("fuzz")] + [[(f"fuzz-{i}", ["build-host/fuzz", "50", str(100 + i)]) for i in (1, 2, 3)]]),
    "scan": ("SCAN: secrets, personal data, encoder, licenses, eFuse commands", [[("scan", [PY, "tools/scan.py"])]]),
    "mutate": ("Changes 15 of 52 limits of the spec in copies, one at a time: the tests must notice each", [[("mutate", [PY, "tools/mutate.py"])]]),
    "drivers": ("Makes 23 mistakes in the drivers in copies, one at a time: the tests must notice each", [[("drivers", [PY, "tools/mutate.py", "--drivers"])]]),
    "alarms": ("Puts three memory errors into copies: the tests must report each", [[("alarms", [PY, "tools/mutate.py", "--alarms"])]]),
    "device-tools": ("The checks for a real Recorder, against the simulator: every scene that presses alone can play, transcription, 1 minute of endurance",
                     [[s] for s in host("recorder_sim")] + [[("scenes", [IDF_PY, "tests/device_scenes_check.py"])] + [(n, ["bash", "-ec",
                      f'd=out/device-tools-{n}; rm -rf $d; for s in check backup selftest "install dev" "verify --only {n}"; do "$0" tools/deploy.py --rehearse $d $s; done', IDF_PY])
                      for n in ("standin", "endurance")]]),
    "mp3": ("The build switch for an MP3 encoder, with a stand-in", [[("mp3", ["bash", "tests/mp3_switch.sh"])]]),
    "deploy": ("DEPLOY: every step of docs/DEPLOY.md with a pretend board",
               [[(f"{i}-{s.replace(' ', '-')}", [IDF_PY, "tools/deploy.py", "--rehearse", "out/rehearsal", *s.split()])]
                for i, s in enumerate(("check", "backup", "selftest", "install dev", "verify", "install release", "restore"), 1)]
               + [[("notes-stay", ["bash", "-ec", """d=out/rehearsal-notes; rm -rf $d
for s in check backup selftest "install dev"; do "$0" tools/deploy.py --rehearse $d $s; done
"$0" -c 'import json, sys; p = sys.argv[1]; b = json.load(open(p)); b["notes"] = 5; json.dump(b, open(p, "w"))' $d/board.json
"$0" tools/deploy.py --rehearse $d verify | tee $d/said.txt
grep -q "notes_stay: 5 of 5" $d/said.txt
! grep -qE "PASS +(notes|recording|clean):" $d/said.txt
! "$0" tools/deploy.py --rehearse $d verify --only recording
"$0" tools/deploy.py --rehearse $d install release""", IDF_PY])]]),
}
ORDER = ["test", "scan", "build-dev", "build-release", "build-selftest", "capture", "budget", "faults", "journeys", "fuzz", "busy", "deploy", "device-tools", "mp3", "mutate", "drivers", "alarms", "soak"]


def commit():
    def git(*a): return subprocess.run(["git", *a], cwd=ROOT, capture_output=True, text=True)
    r = git("rev-parse", "--short=12", "HEAD")
    if r.returncode: return "no-git"
    return r.stdout.strip() + ("-changed" if git("status", "--porcelain", "--", ".").stdout.strip() else "")


def run(name, base):
    what, stages = CHECKS[name]
    folder = base / name
    shutil.rmtree(folder, ignore_errors=True), folder.mkdir(parents=True)
    print(f"== {name}: {what}", flush=True)
    if name == "deploy": shutil.rmtree(ROOT / "out/rehearsal", ignore_errors=True)
    began, steps = time.time(), []

    def one(step):
        label, command = step
        t = time.time()
        with open(folder / f"{label}.log", "w") as log:
            log.write("$ " + " ".join(command) + "\n"), log.flush()
            code = subprocess.run(command, cwd=ROOT, env={**ENV, "PYTHONDONTWRITEBYTECODE": "1"}, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL).returncode
        return {"step": label, "command": " ".join(command), "exit": code, "seconds": round(time.time() - t, 1)}

    for stage in stages:
        with ThreadPoolExecutor(len(stage)) as pool: done = list(pool.map(one, stage))
        steps += done
        for s in done:
            lines = [x for x in (folder / f"{s['step']}.log").read_text(errors="replace").splitlines() if x.strip()]
            print(f"   {'ok  ' if not s['exit'] else 'FAIL'} {s['step']} ({s['seconds']} s)  {lines[-1][:150] if len(lines) > 1 else ''}", flush=True)
            if s["exit"]: print("\n".join("        " + x[:220] for x in lines[-25:]), flush=True)
        if any(s["exit"] for s in done): break
    good = all(not s["exit"] for s in steps) and len(steps) == sum(map(len, stages))
    result = {"check": name, "result": "PASS" if good else "FAIL", "simulated": True, "seconds": round(time.time() - began, 1), "commit": base.name,
              "date": time.strftime("%Y-%m-%dT%H:%M:%S%z"), "computer": platform.platform(), "steps": steps}
    (folder / "result.json").write_text(json.dumps(result, indent=1) + "\n")
    print(f"   {result['result']} {name} in {result['seconds']} s, evidence in {folder.relative_to(ROOT)}", flush=True)
    return good


def main():
    names = sys.argv[1:]
    if not names or names == ["list"] or any(n not in CHECKS and n != "all" for n in names):
        for name, (what, _) in CHECKS.items(): print(f"{name:15} {what}")
        sys.exit(names != ["list"])
    if "all" in names: names = ORDER
    base = ROOT / "out/validation" / commit()
    bad = [n for n in names if not run(n, base)]
    if len(names) > 1: print(f"\n{len(names) - len(bad)} of {len(names)} checks passed" + (", FAILED: " + ", ".join(bad) if bad else ""))
    sys.exit(bool(bad))


if __name__ == "__main__":
    main()
