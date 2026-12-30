#!/usr/bin/env python3
"""Stands in for esptool in rehearsals: pretend_board.py FOLDER --chip auto --port P [options] command ...

FOLDER holds board.json (what the board claims to be), flash.bin, calls.log, and optionally fault.json:
{"call": 3, "how": "error" | "hang" | "cut"} for the third call from now. Output lines follow esptool 5.6.
"""
import json, pathlib, sys, time

folder = pathlib.Path(sys.argv[1])
args = sys.argv[2:]
board = json.loads((folder / "board.json").read_text())
flash = folder / "flash.bin"
with open(folder / "calls.log", "a") as f:
    f.write(" ".join(a.replace(str(folder), "FOLDER") for a in args) + "\n")
how = None
if (folder / "fault.json").exists():
    fault = json.loads((folder / "fault.json").read_text())
    fault["call"] -= 1
    if fault["call"] == 0:
        how = fault["how"]
        (folder / "fault.json").unlink()
    else:
        (folder / "fault.json").write_text(json.dumps(fault))
if board.get("busy"):
    sys.exit(f"A fatal error occurred: Could not open {args[3]}, the port is busy or doesn't exist.")
if how == "hang":
    time.sleep(600)
if how == "error":
    sys.exit("A fatal error occurred: Failed to connect to ESP32-S3: No serial data received.")
names = ("flash-id", "get-security-info", "read-flash", "write-flash", "verify-flash", "erase-region")
at = next(i for i, a in enumerate(args) if a in names)
command, rest = args[at], [a for a in args[at + 1:] if a != "--no-progress"]
while rest and rest[0].startswith("--"):
    rest = rest[2:]
number = lambda s: int(s, 0)
data = bytearray(flash.read_bytes())
print(f"Connected to ESP32-S3 on {args[3]}:\nChip type:          {board['chip']} (LGA56) (revision v0.2)\n"
      f"Features:           Wi-Fi, BT 5 (LE), Dual Core + LP Core, 240MHz, {board['psram']}\nMAC:                {board['mac']}")
if command == "flash-id":
    print("Manufacturer: 20\nDevice: 4017\nDetected flash size: " + board["flash"])
elif command == "get-security-info":
    print("Secure Boot: %s\nFlash Encryption: %s" % (("Enabled",) * 2 if board.get("locked") else ("Disabled",) * 2))
elif command == "read-flash":
    part = bytearray(data[number(rest[0]):number(rest[0]) + number(rest[1])])
    if board.get("unsteady"):                        # a bad cable: another byte is wrong each time
        part[time.time_ns() % len(part)] ^= 1
    if board.get("short"):
        part = part[:-4096]
    pathlib.Path(rest[2]).write_bytes(part[:len(part) // 2] if how == "cut" else part)
elif command == "erase-region":
    size = number(rest[1]) // (2 if how == "cut" else 1)
    data[number(rest[0]):number(rest[0]) + size] = b"\xff" * size
    flash.write_bytes(data)
else:
    for offset, name in zip(rest[::2], rest[1::2]):
        new, start = pathlib.Path(name).read_bytes(), number(offset)
        if command == "verify-flash" and data[start:start + len(new)] != new:
            sys.exit("A fatal error occurred: Verification failed (digest mismatch).")
        if command == "write-flash":
            new = new[:len(new) // 2] if how == "cut" else new
            data[start:start + len(new)] = new
            flash.write_bytes(data)
            if how == "cut":
                break
if how == "cut":
    sys.exit("A fatal error occurred: The chip stopped responding.")
