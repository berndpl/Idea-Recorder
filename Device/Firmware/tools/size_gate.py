#!/usr/bin/env python3
"""Measures a finished image itself and fails if it is too large. Prints and records what it was built from.

Limits: image 2,890,816 bytes, .dram0.data + .dram0.bss 126,900 bytes (rubric S1-07). The sizes come from the image file
and from the section table of the ELF file (ELF32, little endian, tool interface standard 1.2), not from a build report.
Usage: tools/size_gate.py build-release
"""
import hashlib
import json
import pathlib
import re
import struct
import subprocess
import sys

IMAGE_LIMIT, MEMORY_LIMIT = 2_890_816, 126_900
ROOT = pathlib.Path(__file__).resolve().parent.parent


def sections(elf: bytes) -> dict[str, int]:
    if elf[:6] != b"\x7fELF\x01\x01":
        sys.exit("not a 32-bit little endian ELF file")
    table, = struct.unpack_from("<I", elf, 0x20)
    size, count, names = struct.unpack_from("<HHH", elf, 0x2E)
    rows = [struct.unpack_from("<IIIIII", elf, table + i * size) for i in range(count)]
    strings = rows[names][4]
    return {elf[strings + r[0]:elf.index(b"\0", strings + r[0])].decode(): r[5] for r in rows}


def partition_size(name: str) -> int:
    for line in (ROOT / "partitions.csv").read_text().splitlines():
        cells = [c.strip() for c in line.split(",")]
        if cells[0] == name:
            return int(cells[4], 0)
    sys.exit(f"no partition {name}")


def versions(build: pathlib.Path) -> dict[str, str]:
    """Everything the image was made from, from the files the build used."""
    out = {}
    project = json.loads((build / "project_description.json").read_text())
    out["recorder"] = project["project_version"]
    out["compiler"] = re.search(r"esp-[\d.]+_\d+", project["c_compiler"]).group(0)
    lock = (ROOT / "dependencies.lock").read_text()
    for name, version in re.findall(r"^  (\S+):\n(?:    .*\n|      .*\n)*?    version: (\S+)", lock, re.M):
        out[name] = version.strip("'\"")
    log = (build / "CMakeCache.txt").read_text()
    ninja = re.search(r"^CMAKE_MAKE_PROGRAM:\w+=(.+)$", log, re.M).group(1)
    out["ninja"] = subprocess.run([ninja, "--version"], capture_output=True, text=True, check=True).stdout.strip()
    # The Python that ran the build, with every package in it: tools/python-packages.txt is the set of the released images.
    python = re.search(r"^(?:PYTHON|_Python3_EXECUTABLE):\w+=(.+)$", log, re.M).group(1)
    listing = "import sys,importlib.metadata as m; print('Python', sys.version.split()[0]); [print(d.name, d.version) for d in m.distributions()]"
    for line in subprocess.run([python, "-c", listing], capture_output=True, text=True, check=True).stdout.splitlines():
        name, version = line.rsplit(" ", 1)
        out["python" if name == "Python" else "python: " + name.lower().replace("_", "-")] = version
    for name, version in re.findall(r"^\| ((?:Barlow|IBM Plex|JetBrains|Atkinson|Klee)[^|]*) \| ([^|]+) \|", (ROOT / "NOTICES.md").read_text(), re.M):
        out["font: " + name.strip()] = version.strip()
    out["cmake"] = ".".join(re.findall(r"CMAKE_CACHE_(?:MAJOR|MINOR|PATCH)_VERSION:INTERNAL=(\d+)", log))
    return out


def source_digest():
    """One value for all source both images share. The release image may only follow a development image of the same source."""
    h = hashlib.sha256()
    for name in ("app", "boards/waveshare_154", "core", "firmware", "platform", "services", "third_party", "bootloader_components",
                 "CMakeLists.txt", "dependencies.lock", "partitions.csv", "sdkconfig.defaults", "version.txt"):
        top = ROOT / name
        for f in sorted(top.rglob("*")) if top.is_dir() else [top]:
            if f.is_file() and not f.name.startswith("."):
                h.update(f"{f.relative_to(ROOT)}\0".encode() + hashlib.sha256(f.read_bytes()).digest())
    return h.hexdigest()


def main() -> None:
    if sys.argv[1:] == ["--source"]: return print(source_digest())
    if sys.argv[2] != source_digest(): sys.exit("The source changed during the build. Build again.")
    build = pathlib.Path(sys.argv[1])
    image = (build / "recorder.bin").read_bytes()
    # Image header: magic E9, chip number at byte 12, 9 = ESP32-S3 (esptool documentation, firmware image format).
    if image[0] != 0xE9 or struct.unpack_from("<H", image, 12)[0] != 9:
        sys.exit("recorder.bin is not an image for the ESP32-S3")
    s = sections((build / "recorder.elf").read_bytes())
    memory = s[".dram0.data"] + s[".dram0.bss"]
    settings = (build / "sdkconfig").read_text()
    mp3 = "not included"
    if "CONFIG_RECORDER_MP3=y" in settings:
        mp3 = (ROOT / "external/mp3_encoder/encoder.txt").read_text().strip()
    record = versions(build) | {
        "kind": "development" if "CONFIG_RECORDER_DEVELOPMENT=y" in settings else "release",
        "MP3 encoder": mp3,
    }
    print(f"{sum(n.startswith('python: ') for n in record)} Python packages: see versions.json")
    for name, version in record.items():
        if name.startswith("python: "):
            continue
        print(f"{name}: {version}")
    (build / "versions.json").write_text(json.dumps(record, indent=2, sort_keys=True) + "\n")
    # What tools/deploy.py may install, and the only content it accepts.
    flash = json.loads((build / "flasher_args.json").read_text())
    files = [{"offset": o, "file": f, "sha256": hashlib.sha256((build / f).read_bytes()).hexdigest()} for o, f in flash["flash_files"].items()]
    kind = "selftest" if "CONFIG_RECORDER_SELFTEST=y" in settings else "dev" if "CONFIG_RECORDER_DEVELOPMENT=y" in settings else "release"
    (build / "kit.json").write_text(json.dumps({"kind": kind, "chip": "ESP32-S3", "project": "recorder", "version": record["recorder"], "source": sys.argv[2], "files": files}, indent=1) + "\n")
    good = True
    for what, value, limit in (
        ("image", len(image), min(IMAGE_LIMIT, partition_size("ota_0"))),
        ("fixed internal memory", memory, MEMORY_LIMIT),
    ):
        ok = value <= limit
        good &= ok
        print(f"{what}: {value:,} of {limit:,} bytes{'' if ok else '  TOO LARGE'}")
    if not good:
        sys.exit(1)


if __name__ == "__main__":
    main()
