#!/usr/bin/env python3
"""Takes all screens listed in tests/scenes: tools/capture.py [--only text] [--out out/captures] [scene files]

Starts the stand-in servers of tests/online/servers.py on 127.0.0.1, then runs build-host/captures in parts side by side,
each scene on a freshly started simulated Recorder. Prints failed scenes and ends with 1 if there are any.
"""
import argparse, os, pathlib, shutil, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tests/online"))
import servers  # noqa: E402


def start():
    env = {}
    for mode in ("success", "slow", "silence", "401", "429-load", "429-credit", "500", "timeout", "cut-reply", "model-gone"):
        many = [mode] * 10000
        env["ONLINE_" + mode] = servers.provider(many, sentence="An invented thought about the garden wall.").port
    mixed = ["success", "success", "500", "success", "cut-reply", "success", "429-load", "silence"] * 500
    env["ONLINE_mixed"] = servers.provider(mixed, sentence="An invented thought about the garden wall.").port
    env["ONLINE_slow-text"] = servers.provider(text_modes=["slow"] * 10000, sentence="An invented thought about the garden wall.").port
    tone = ROOT / "tests/online/tone-440hz.mp3"
    if tone.exists():
        env["RADIO_success"] = servers.radio(tone.read_bytes(), 60, again=True).port
        env["RADIO_stall"] = servers.radio(tone.read_bytes(), 6, again=True, stalls=True).port
    return {k.upper().replace("-", "_"): str(v) for k, v in env.items()}


def main():
    a = argparse.ArgumentParser()
    a.add_argument("files", nargs="*"), a.add_argument("--only", default=""), a.add_argument("--parts", type=int, default=6)
    a.add_argument("--out", default=str(ROOT / "out/captures"))
    a = a.parse_args()
    files = a.files or sorted(str(f) for f in (ROOT / "tests/scenes").glob("*.txt"))
    if not a.only: shutil.rmtree(a.out, ignore_errors=True)
    os.makedirs(a.out, exist_ok=True)
    env = {**os.environ, **start()}
    runs = [subprocess.Popen([ROOT / "build-host/captures", "--part", f"{i + 1}/{a.parts}", "--only", a.only, a.out, *files],
                             env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True) for i in range(a.parts)]
    bad = 0
    for r in runs:
        out, _ = r.communicate()
        bad += r.returncode != 0
        print("\n".join(line for line in out.splitlines()[:40] if "0 failed" not in line or r.returncode), end="")
    count = sum(1 for f in pathlib.Path(a.out).glob("captures-*.jsonl") for _ in open(f))
    if not count: print("\nNo scene was run."), sys.exit(1)
    names = len(list(pathlib.Path(a.out).glob("*.png")))
    print(f"\n{count} scenes, {names} pictures in {a.out}, {'some scenes FAILED' if bad else 'no scene failed'}")
    sys.exit(bad != 0)


if __name__ == "__main__":
    main()
