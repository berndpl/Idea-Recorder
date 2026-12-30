#!/usr/bin/env python3
"""Compares captures of the simulator (or a device) with the owner's reference captures and writes a local gallery.

    tools/compare.py <new folder> [--reference ../../.local/References/States] [--out out/gallery]

Needs only Python. The references hold private notes: the gallery goes to out/, which Git ignores, and must not be shared.
References are the 200x200 screen enlarged three times; every third pixel is taken, nothing is smoothed or shifted
(docs/RUBRIC.md 5.1). For each state it measures the focus box, the symbols in the side column or header, and the first
and last inked row and column of each line, in both pictures. Limit: 1 pixel. Texts of notes are invented, so for those
only positions count; FIXED states consist of the product's own words and are also compared pixel for pixel.
Numbers only point to where to look. The decision is made by looking at the gallery.
"""
import argparse, base64, html, json, pathlib, re, struct, subprocess, sys, zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
FIXED = {"settings", "settings-text-focus", "settings-deleteall-focus", "deleteall-confirm", "text", "layout", "layout-focus", "sound",
         "sound-focus", "sleep-settings", "sleep-settings-focus", "actions-back", "actions-play", "actions-details", "actions-delete",
         "playing", "untranscribed-actions", "details-list", "details-transcript-focus"}


def read_png(data):
    """Rows of 0 (black) and 1 (white), for the simple PNGs we meet: 1 or 8 bits, grey, palette or RGB(A)."""
    at, body, palette = 8, b"", None
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        part = data[at + 8:at + 8 + size]
        if kind == b"IHDR":
            w, h, depth, color = struct.unpack(">IIBB", part[:10])
        elif kind == b"PLTE":
            palette = part
        elif kind == b"IDAT":
            body += part
        at += 12 + size
    raw, channels = zlib.decompress(body), {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color]
    bpp, stride = max(1, channels * depth // 8), (w * channels * depth + 7) // 8
    rows, before, at = [], bytearray(stride), 0
    for _ in range(h):
        f, line = raw[at], bytearray(raw[at + 1:at + 1 + stride])
        at += 1 + stride
        for i in range(stride if f else 0):
            a, b, c = line[i - bpp] if i >= bpp else 0, before[i], before[i - bpp] if i >= bpp else 0
            if f == 1: p = a
            elif f == 2: p = b
            elif f == 3: p = (a + b) // 2
            else:
                e = a + b - c
                p = min((abs(e - a), 0, a), (abs(e - b), 1, b), (abs(e - c), 2, c))[2]
            line[i] = (line[i] + p) & 255
        before = line
        if depth == 1:
            row = [line[x >> 3] >> (7 - (x & 7)) & 1 for x in range(w)]
            rows.append([palette[v * 3] > 127 for v in row] if palette else row)
        else:
            row = line[::channels]
            rows.append([(palette[v * 3] if palette else v) > 127 for v in row])
    return [[int(v) for v in r] for r in rows]


def load(path):
    p = read_png(path.read_bytes())
    step = len(p) // 200
    assert len(p) == 200 * step and len(p[0]) == 200 * step, f"{path.name} is no whole multiple of 200x200"
    return [r[::step] for r in p[::step]]


def write_png(rows, scale=2):
    """rows of (r, g, b)"""
    raw = b"".join((b"\0" + b"".join(bytes(p) * scale for p in r)) * scale for r in rows)
    n = len(rows) * scale
    chunk = lambda k, d: struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def runs(flags, gap=0):
    out, start, last = [], None, None
    for i, f in enumerate(flags):
        if f:
            if start is None: start = i
            elif i - last > gap + 1: out.append((start, last)); start = i
            last = i
    if start is not None: out.append((start, last))
    return out


def box(p, x0, x1, y0, y1, ink=0):
    xs = [x for y in range(y0, y1 + 1) for x in range(x0, x1 + 1) if p[y][x] == ink]
    return (min(xs), max(xs)) if xs else (0, 0)


def measure(p, top):
    m = {}
    if top:
        m["header"] = [(a, b) for a, b in runs([any(p[y][x] == 0 for y in range(0, 20)) for x in range(200)], 2)]
        area, y0 = (0, 199), 22
    else:
        m["side"] = [(a, b, *box(p, 0, 21, a, b)) for a, b in runs([any(p[y][x] == 0 for x in range(22)) for y in range(200)])]
        area, y0 = (24, 199), 0
    solid = [y >= y0 and sum(p[y][40:190].count(0) for _ in (0,)) > 127 for y in range(200)]
    m["focus"] = [(a, b, *box(p, *area, (a + b) // 2, (a + b) // 2)) for a, b in runs(solid, 14) if b - a > 12]
    inside = lambda y: any(a <= y <= b for a, b, *_ in m["focus"])
    m["lines"] = [(a, b, box(p, *area, a, b)[0]) for a, b in runs([y >= y0 and not inside(y) and any(v == 0 for v in p[y][area[0]:]) for y in range(200)])]
    return m


def offset(a, b):
    """Largest difference of paired elements, or None when their number differs."""
    if len(a) != len(b): return None
    return max((abs(x - y) for p, q in zip(a, b) for x, y in zip(p, q)), default=0)


def main():
    arg = argparse.ArgumentParser()
    arg.add_argument("new"), arg.add_argument("--reference", default=str(ROOT.parent.parent / ".local/References/States"))
    arg.add_argument("--out", default=str(ROOT / "out/gallery"))
    a = arg.parse_args()
    ref = pathlib.Path(a.reference)
    if not (ref / "states.js").exists(): sys.exit("The references are private and not in this folder: nothing to compare.")
    names = re.findall(r'^\s*\["([a-z0-9-]+)", "([^"]*)", "[^"]*", "(tap|render)"', (ref / "states.js").read_text(), re.M)
    how = {}
    for f in pathlib.Path(a.new).glob("captures-*.jsonl"):
        for line in f.read_text().splitlines():
            r = json.loads(line); how[r["name"]] = r["how"]
    commit = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--short", "HEAD"], capture_output=True, text=True).stdout.strip()
    out = pathlib.Path(a.out); out.mkdir(parents=True, exist_ok=True)
    table, cards, missing = [], [], 0
    uri = lambda rows: "data:image/png;base64," + base64.b64encode(write_png(rows)).decode()
    grey = lambda p: [[(255,) * 3 if v else (0,) * 3 for v in r] for r in p]
    for name, title, route in names:
        path = pathlib.Path(a.new) / (name + ".png")
        if not path.exists(): missing += 1; print(f"MISSING {name}"); continue
        old, new = load(ref / "screens" / (name + ".png")), load(path)
        top = name.startswith("top-")
        x, y = measure(old, top), measure(new, top)
        off = {k: offset(x[k], y[k]) for k in x}
        pixels = sum(o != n for r, s in zip(old, new) for o, n in zip(r, s))
        diff = [[(255, 255, 255) if o and n else (0, 0, 0) if not o and not n else (220, 0, 0) if o else (0, 90, 255) for o, n in zip(r, s)] for r, s in zip(old, new)]
        row = {"state": name, "reached": how.get(name, "?"), "reference_route": route, "offsets": off, "different_pixels": pixels, "fixed": name in FIXED, "reference": x, "new": y}
        table.append(row)
        words = ", ".join(f"{k} {'count differs' if v is None else v}" for k, v in off.items())
        print(f"{name:26} {words}; {pixels} pixels{' (fixed text)' if name in FIXED else ''}")
        cards.append(f"<section><h2>{html.escape(name)} <small>{html.escape(title)} · simulated, reached by {how.get(name, '?')}</small></h2><p>{words}; {pixels} pixels differ</p>"
                     f"<img src='{uri(grey(old))}' alt='reference'><img src='{uri(grey(new))}' alt='new'><img src='{uri(diff)}' alt='difference'></section>")
    (out / "compare.json").write_text(json.dumps({"commit": commit, "states": table}, indent=1))
    (out / "index.html").write_text("<!doctype html><meta charset=utf-8><title>Recorder screens</title><style>body{font:14px system-ui;margin:24px;background:#eee}img{margin:0 12px 12px 0;image-rendering:pixelated}"
        f"small{{font-weight:400}}</style><h1>Reference, new, difference</h1><p>Commit {commit}. Private: do not share or commit. Red: only in the new picture. Blue: only in the reference.</p>" + "".join(cards))
    print(f"{len(table)} of {len(names)} states compared, {missing} missing. Gallery: {out / 'index.html'}")
    sys.exit(1 if missing else 0)


main()
