#!/usr/bin/env python3
"""tools/read_settings.py against partitions made by ESP-IDF's own generator: finds the settings, never fetches a secret."""
import csv, os, pathlib, random, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import read_settings as R  # noqa: E402

SIZE, SECRET = R.partition()[1], b"invented-secret-"
TEXT = "face=2\nsize=1\nvolume=60\npage=\nperspective=classic\n"
folder, bad = pathlib.Path(tempfile.mkdtemp()), 0


def check(ok, what):
    global bad
    bad += not ok
    print("ok  " if ok else "FAIL", what)


def partition(rows):
    for i, (k, v) in enumerate(rows): (folder / f"{i}").write_bytes(v)
    with open(folder / "in.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(("key", "type", "encoding", "value")), w.writerow(("recorder", "namespace", "", ""))
        for i, (k, _) in enumerate(rows): w.writerow((k, "file", "binary", folder / f"{i}"))
    r = subprocess.run([sys.executable, "-m", "esp_idf_nvs_partition_gen", "generate", str(folder / "in.csv"), str(folder / "out.bin"), hex(SIZE)], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr
    return (folder / "out.bin").read_bytes()


def look(image):
    got = []
    def read(at, n):
        got.append(image[at:at + n])
        return got[-1]
    return R.find(read, SIZE), b"".join(got)


chance = random.Random(4)
for turn in range(6):                                # secrets before, after and across pages
    rows = [(f"net{i}", SECRET * chance.randint(1, 60)) for i in range(turn * 3)]
    rows.insert(chance.randint(0, len(rows)), ("settings", TEXT.encode()))
    text, fetched = look(partition(rows))
    check(text == TEXT and SECRET[:8] not in fetched, f"{len(rows) - 1} other entries: settings found, no byte of a secret fetched")
check(look(partition([("networks", SECRET)]))[0] is None, "no settings stored")
check(look(b"\xff" * SIZE)[0] is None, "an empty partition")
image = bytearray(partition([("settings", TEXT.encode())]))
image[image.index(b"volume")] ^= 1
try: look(bytes(image)), check(False, "a changed byte is noticed")
except ValueError: check(True, "a changed byte is noticed")
r = subprocess.run([sys.executable, str(ROOT / "tools/read_settings.py")], capture_output=True, text=True)
check(r.returncode != 0 and "--real" in r.stderr, "without --real no port is opened")
sys.exit(bool(bad))
