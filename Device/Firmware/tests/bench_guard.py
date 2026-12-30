#!/usr/bin/env python3
"""Attacks tools/bench_sim.py (rubric P-31): it must never reach a real Recorder. No real port is opened here:
the USB paths are invented, and the sandbox refuses them before the system looks for them."""
import errno, os, pathlib, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import bench_sim  # noqa: E402

bad = 0
def check(ok, what):
    global bad
    bad += not ok
    print("ok  " if ok else "FAIL", what)

folder = pathlib.Path(tempfile.mkdtemp(prefix="guard-"))
ran = folder / "ran"
fake_bench = folder / "bench.py"                      # stands in for bench.py: leaves a mark if it is ever started
fake_bench.write_text(f"open({str(ran)!r}, 'w').write('x')")

def wrapper(args=(), says=None, **env):
    """Runs the wrapper with a simulator that claims to own the port `says`."""
    ran.unlink(missing_ok=True)
    code = f"import sys, pathlib; sys.path.insert(0, {str(ROOT / 'tools')!r}); import bench_sim as b; b.BENCH = pathlib.Path({str(fake_bench)!r})\n"
    if says is not None:
        sim = folder / "sim"
        sim.write_text(f"#!/bin/sh\necho '{says}'\ncat >/dev/null\n"), sim.chmod(0o755)
        code += f"b.SIM = pathlib.Path({str(sim)!r})\n"
    code += "b.main()"
    r = subprocess.run([sys.executable, "-c", code, *args], capture_output=True, text=True, timeout=30, env={**{k: v for k, v in os.environ.items() if k != "RECORDER_PORT"}, **env})
    return r.returncode != 0 and not ran.exists()

check(wrapper(RECORDER_PORT="/dev/cu.usbmodem-invented"), "an inherited port variable is refused")
for args in (["--boot"], ["--boo"], ["--host", "192.0.2.1"], ["--port", "/dev/cu.usbmodem-invented"], ["/dev/cu.usbmodem-invented"]):
    check(wrapper(args), f"refuses {' '.join(args)}")
for says in ("", "terminal", "terminal /dev/cu.usbmodem-invented", "terminal /dev/tty.usbmodem-invented", "terminal /dev/ttys99999", "terminal /dev/null", "terminal /dev/ttys001/../cu.usbmodem-invented"):
    check(wrapper(says=says), f"refuses a simulator that says '{says}'")
text = pathlib.Path(bench_sim.__file__).read_text()
check('"--host", "127.0.0.1"' in text and "--boot" not in text.split("command = ")[1].split("\n    return")[0], "always passes a loopback host and never --boot")

def boxed(code):
    return subprocess.run(["sandbox-exec", "-p", bench_sim.SANDBOX, sys.executable, "-c", code], capture_output=True, text=True, timeout=30).stdout.strip()
reach = "import socket\ns=socket.socket(socket.AF_INET, socket.SOCK_{0}); s.settimeout(2)\ntry: s.{1}; print('reached')\nexcept OSError as e: print(e.errno)"
check(boxed(reach.format("STREAM", "connect(('192.0.2.1', 80))")) == str(errno.EPERM), "no connection beyond this Mac")
check(boxed(reach.format("DGRAM", "sendto(b'x', ('192.0.2.1', 53))")) == str(errno.EPERM), "no datagram beyond this Mac")
# Existing entries are only looked at with stat, which opens nothing. The same rule covers opening them.
ports = [f"/dev/{n}" for n in os.listdir("/dev") if n.startswith(("cu.", "tty."))]
look = "import os\ntry: os.stat({!r}); print('seen')\nexcept OSError as e: print(e.errno)"
check(ports and all(boxed(look.format(p)) == str(errno.EPERM) for p in ports), f"the sandbox hides all {len(ports)} serial ports of this Mac")
check(boxed(look.format("/dev/null")) == "seen", "and nothing else")
print("no attack succeeded" if not bad else f"{bad} FAILED")
sys.exit(bad != 0)
