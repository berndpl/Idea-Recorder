#!/usr/bin/env python3
"""Shows the choices made in Settings on a connected Recorder, over USB.

    tools/read_settings.py --real [--port PORT]

The release image does not talk over USB, so this reads the flash. The same partition holds Wi-Fi passwords and the API key. So
it is not read as a whole: the tool goes from entry to entry, reads only the 32 bytes that name each one, steps over the content,
and fetches the content of the one entry called "settings". Nothing is written, neither to the Recorder nor to a file.
The Recorder restarts twice: into its loader and back.

Format: NVS of ESP-IDF 6.1.1, components/nvs_flash/README.rst, "Internals" (pages of 4096 bytes, entries of 32).
"""
import argparse, pathlib, struct, sys, zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
PAGE, ENTRY, FIRST, ENTRIES = 4096, 32, 64, 126
IN_USE = (0xFFFFFFFE, 0xFFFFFFFC, 0xFFFFFFF8)                # active, full, being freed
STRINGS = (0x21, 0x41, 0x42)                                 # types whose content follows in the next entries


def partition():
    for line in (ROOT / "partitions.csv").read_text().splitlines():
        cells = [c.strip() for c in line.split(",")]
        if cells[0] == "settings": return int(cells[3], 0), int(cells[4], 0)
    sys.exit("partitions.csv names no settings partition")


def find(read, size, key="settings", space="recorder"):
    """`read(offset, length)` gives bytes of the partition. Returns the text of one entry, or None."""
    spaces, index, chunks = {}, None, {}
    for page in range(0, size, PAGE):
        head = read(page, FIRST)
        if struct.unpack_from("<I", head)[0] not in IN_USE: continue
        written = [(head[32 + i // 4] >> (i % 4 * 2)) & 3 == 2 for i in range(ENTRIES)]
        i = 0
        while i < ENTRIES:
            if not written[i]:
                i += 1
                continue
            at = page + FIRST + i * ENTRY
            e = read(at, ENTRY)
            if zlib.crc32(e[:4] + e[8:], 0xFFFFFFFF) != struct.unpack_from("<I", e, 4)[0]: raise ValueError("a damaged entry; nothing was read")
            ns, kind, span, chunk = e[:4]
            name = e[8:24].split(b"\0")[0].decode("ascii", "replace")
            if ns == 0: spaces[name] = e[24]
            elif name == key and kind == 0x48: index = (ns, *struct.unpack_from("<IBB", e, 24))
            elif name == key and kind == 0x42:
                length, crc = struct.unpack_from("<H2xI", e, 24)
                chunks[ns, chunk] = (at + ENTRY, length, crc)
            i += max(1, span if kind in STRINGS else 1)
    if index is None or index[0] != spaces.get(space): return None
    ns, length, count, start = index
    out = b""
    for c in range(start, start + count):
        at, n, crc = chunks[ns, c]
        data = read(at, n)
        if zlib.crc32(data, 0xFFFFFFFF) != crc: raise ValueError("the settings do not match their checksum")
        out += data
    if len(out) != length: raise ValueError("the settings are incomplete")
    return out.decode()


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--real", action="store_true", help="needed: the Recorder restarts"), a.add_argument("--port")
    a = a.parse_args()
    if not a.real: sys.exit("This restarts a connected Recorder. Say so: tools/read_settings.py --real")
    from serial.tools import list_ports
    import esptool
    ports = sorted(p.device for p in list_ports.comports() if p.vid == 0x303A and "/tty." not in p.device)
    if a.port and a.port not in ports or not a.port and len(ports) != 1: sys.exit(f"Connect one Recorder, awake, or name its --port. Found: {', '.join(ports) or 'none'}")
    begin, size = partition()
    with esptool.cmds.detect_chip(a.port or ports[0]) as chip:
        try:
            if chip.CHIP_NAME != "ESP32-S3": sys.exit(f"This is a {chip.CHIP_NAME}, no Recorder.")
            chip = chip.run_stub()
            esptool.cmds.attach_flash(chip)
            text = find(lambda at, n: chip.read_flash(begin + at, n), size)
        finally:
            chip.hard_reset()
    print("\n== Settings\n" + (text or "none stored: everything is at its default"))


if __name__ == "__main__":
    main()
