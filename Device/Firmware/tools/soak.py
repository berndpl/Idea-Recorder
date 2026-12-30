#!/usr/bin/env python3
"""SOAK: seven simulated days with sleep, and seven rounds of the same use without, side by side. tools/soak.py"""
import pathlib, subprocess, sys, os
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import capture  # noqa: E402

env = {**os.environ, **capture.start()}
runs = [(kind, subprocess.Popen([capture.ROOT / "build-host/soak", kind], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)) for kind in ("sleep", "awake")]
bad = 0
(capture.ROOT / "out").mkdir(exist_ok=True)
for kind, run in runs:
    text = run.communicate()[0]
    (capture.ROOT / f"out/soak-{kind}.log").write_text(text)
    print(f"== {kind}\n" + "\n".join(text.splitlines()[-16:]))
    bad += run.returncode != 0
sys.exit(bad != 0)
