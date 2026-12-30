#!/usr/bin/env python3
"""Bake one-bit glyph tables from the publishers' font files.

Why baked: the screen has one bit per pixel. Drawing fonts at run time would need a font engine and could differ
between the simulator and the device.
Why FreeType's automatic one-bit hinting: it snaps every stem of a text to the same whole number of pixels. Averaging
an enlarged glyph and cutting at a threshold, which this script did first, gave stems of one and of two pixels in one word.
How the settings were found: weight, size and hinting were fitted to the letters of the owner's reference captures.
Barlow Semi Condensed Medium at 20 px reproduces 14 of 17 letters exactly and the word CONNECT without one wrong pixel;
SemiBold at 27 px is the title and at 34 px the battery number. Tradeoff: letters look a little less like the outline
font, which nobody can see at this size.

Regenerate (needs FreeType, which is used only here and not by the build; made with 2.15.0, others may move single pixels):
    python3 tools/bake_fonts.py --fonts <folder with the TTF files> [--freetype <library file>]
Sources, commits and digests of the inputs: core/font/SOURCES.md
"""
import argparse, collections, ctypes as C, ctypes.util, hashlib, os, sys, unicodedata

# name, file, pixel size
FACES = [
    ("barlow_l", "BarlowSemiCondensed-Medium.ttf", 20),
    ("barlow_m", "BarlowSemiCondensed-Medium.ttf", 16),
    ("mono_l", "IBMPlexMono-Medium.ttf", 16),
    ("mono_m", "IBMPlexMono-Regular.ttf", 14),
    ("jetbrains_l", "JetBrainsMono-Medium.ttf", 16),
    ("jetbrains_m", "JetBrainsMono-Regular.ttf", 13),
    ("atkinson_l", "AtkinsonHyperlegible-Regular.ttf", 18),
    ("atkinson_m", "AtkinsonHyperlegible-Regular.ttf", 16),
    ("title_l", "BarlowSemiCondensed-SemiBold.ttf", 27),
    ("title_m", "BarlowSemiCondensed-SemiBold.ttf", 22),
    ("strong", "BarlowSemiCondensed-SemiBold.ttf", 20),
    ("numeral", "BarlowSemiCondensed-SemiBold.ttf", 34),
    ("label", "BarlowSemiCondensed-SemiBold.ttf", 16),
]
# What the faces above lack: the characters of the standard JIS X 0208 (kana, 6355 Kanji, Greek, Cyrillic, signs), for notes
# spoken in Japanese. One upright style for all faces, in two sizes; 16 px is the smallest at which dense Kanji stay readable.
# Chosen: SemiBold, because Regular loses strokes. In a file of its own, core/font/japanese.cpp.
MORE = [("japanese_l", "KleeOne-SemiBold.ttf", 18), ("japanese_m", "KleeOne-SemiBold.ttf", 16)]
MEDIUM = {"barlow_m", "mono_m", "jetbrains_m", "atkinson_m", "label", "numeral"}          # these take the smaller one
def jis():
    pairs = ((a, b) for a in range(0xA1, 0xFF) for b in range(0xA1, 0xFF) if not a == 0xA8)      # row 8: lines for tables
    signs = {ord(s) for a, b in pairs if len(s := bytes((a, b)).decode("euc_jp", "ignore")) == 1}
    return sorted(c for c in signs if 0x180 <= c < 0x10000 and c not in CHARS)
# Measured on the captures over all letters: the engine of the owner's interface rounds these four one pixel wider.
SHIFT = {("barlow_l", "A"): (0, 11), ("barlow_l", "V"): (0, 11), ("barlow_l", "X"): (0, 11), ("barlow_l", "c"): (0, 10)}  # left edge moved by, advance
CHARS = [*range(0x20, 0x7F), *range(0xA1, 0x180), 0x2013, 0x2014, 0x2018, 0x2019, 0x201A,
         0x201C, 0x201D, 0x201E, 0x2022, 0x2026, 0x2039, 0x203A, 0x20AC]
CHARS.remove(0xAD)

FORCE_AUTOHINT, TARGET_MONO, RENDER_MONO = 0x20, 2 << 16, 2
Long, Int, Ptr = C.c_long, C.c_int, C.c_void_p


class Generic(C.Structure): _fields_ = [("data", Ptr), ("end", Ptr)]
class Vector(C.Structure): _fields_ = [("x", Long), ("y", Long)]
class Bitmap(C.Structure):
    _fields_ = [("rows", C.c_uint), ("width", C.c_uint), ("pitch", Int), ("buffer", Ptr), ("grays", C.c_ushort),
                ("mode", C.c_ubyte), ("palette_mode", C.c_ubyte), ("palette", Ptr)]
class Slot(C.Structure):  # FT_GlyphSlotRec, https://freetype.org/freetype2/docs/reference/ft2-glyph_retrieval.html
    _fields_ = [("library", Ptr), ("face", Ptr), ("next", Ptr), ("index", C.c_uint), ("generic", Generic), ("metrics", Long * 8),
                ("linear_h", Long), ("linear_v", Long), ("advance", Vector), ("format", Int), ("bitmap", Bitmap), ("left", Int), ("top", Int)]
class Face(C.Structure):  # FT_FaceRec up to the glyph slot
    _fields_ = [("counts", Long * 5), ("family", Ptr), ("style", Ptr), ("sizes", Int), ("strikes", Ptr), ("maps", Int), ("charmaps", Ptr),
                ("generic", Generic), ("bbox", Long * 4), ("units", C.c_ushort), ("vertical", C.c_short * 7), ("glyph", C.POINTER(Slot))]


class Font:
    def __init__(self, ft, library, path, size):
        self.ft, self.face = ft, C.POINTER(Face)()
        if ft.FT_New_Face(library, path.encode(), Long(0), C.byref(self.face)) or ft.FT_Set_Char_Size(self.face, Long(0), Long(size * 64), 72, 72):
            sys.exit(f"cannot open {path}")

    def glyph(self, code):
        """(w, h, dx, dy, advance, rows of 0 and 1), or None if the face has no such character"""
        if code != 0x20 and not self.ft.FT_Get_Char_Index(self.face, C.c_ulong(code)): return None
        if self.ft.FT_Load_Char(self.face, C.c_ulong(code), Int(FORCE_AUTOHINT | TARGET_MONO)): return None
        slot = self.face.contents.glyph
        self.ft.FT_Render_Glyph(slot, Int(RENDER_MONO))
        s, b = slot.contents, slot.contents.bitmap
        raw = C.string_at(b.buffer, b.rows * b.pitch) if b.rows else b""
        rows = [[raw[y * b.pitch + (x >> 3)] >> (7 - (x & 7)) & 1 for x in range(b.width)] for y in range(b.rows)]
        return b.width, b.rows, s.left, -s.top, round(s.advance.x / 64), rows


def open_dots(font, code, g):
    """At the Medium sizes the two dots of an umlaut run together and read as a line. Keep both ends of that line."""
    parts = unicodedata.normalize("NFD", chr(code))
    if len(parts) != 2 or parts[1] != "\u0308": return g
    base = font.glyph(ord(parts[0]))
    if not base: return g
    for y, row in enumerate(g[5]):
        on = [x for x, v in enumerate(row) if v]
        if g[3] + y >= base[3] or not on or on[-1] - on[0] + 1 != len(on) or len(on) < 4: continue
        keep = max(1, (len(on) - 2) // 2)
        for x in on[keep:len(on) - keep]: row[x] = 0
    return g


def stems(font):
    """Widths of the upright strokes of letters that have nothing else at half height."""
    seen = collections.Counter()
    for ch in "HIMNLilhnmu":
        g = font.glyph(ord(ch))
        row, run = g[5][g[1] * (2 if ch == "H" else 5) // 8], 0
        first = next(i for i, v in enumerate(row) if v)
        while first + run < len(row) and row[first + run]: run += 1
        seen[run] += 1
    return seen


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--fonts", required=True)
    ap.add_argument("--freetype", default=ctypes.util.find_library("freetype") or "/opt/homebrew/lib/libfreetype.dylib")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "core", "font"))
    a = ap.parse_args()
    ft, library = C.CDLL(a.freetype), Ptr()
    ft.FT_Init_FreeType(C.byref(library))
    v = [Int(), Int(), Int()]
    ft.FT_Library_Version(library, *map(C.byref, v))
    print("FreeType " + ".".join(str(x.value) for x in v))
    write(a, ft, library, "faces.cpp", FACES, CHARS)
    write(a, ft, library, "japanese.cpp", MORE, jis())
    for file in sorted({x[1] for x in FACES + MORE}):
        print(file, hashlib.sha256(open(os.path.join(a.fonts, file), "rb").read()).hexdigest())


def write(a, ft, library, target, faces, chars):
    out = ["// Generated by tools/bake_fonts.py. Do not edit. Sources: SOURCES.md",
           '#include "core/font/font.h"', "", "namespace font {", ""]
    for name, file, size in faces:
        f = Font(ft, library, os.path.join(a.fonts, file), size)
        blob, rows = bytearray(), []
        for code in chars:
            g = f.glyph(code)
            if not g: continue
            w, h, dx, dy, advance, pixels = open_dots(f, code, g)
            move = SHIFT.get((name, chr(code)))
            if move: dx, advance = dx + move[0], move[1]
            rows.append((len(blob), code, w, h, dx, dy, advance))
            for r in pixels:
                for x in range(0, w, 8): blob.append(sum(1 << (7 - i) for i, v in enumerate(r[x:x + 8]) if v))
        cap = f.glyph(ord("H"))[1]
        times = 2 if name == "numeral" else 1                                  # 16 px twice, beside capitals of 24
        more = "nullptr" if faces is MORE else "&japanese_m" if name in MEDIUM else "&japanese_l"
        out.append(f"static const uint8_t {name}_bits[] = {{")
        out += ["  " + ",".join(str(b) for b in blob[i:i + 24]) + "," for i in range(0, len(blob), 24)]
        out += ["};", f"static const Glyph {name}_glyphs[] = {{"]
        out += ["  {%d,%d,%d,%d,%d,%d,%d}," % r for r in rows]
        out += ["};", f"const Face {name} = {{{name}_bits, {name}_glyphs, {len(rows)}, {size}, {cap}, {more}, {times}}};", ""]
        print(f"{name}: {len(rows)} glyphs, {len(blob)} bytes, capitals {cap}, stems {dict(stems(f))}")
    out.append("}  // namespace font")
    with open(os.path.join(a.out, target), "w") as f:
        f.write("\n".join(out) + "\n")


if __name__ == "__main__":
    main()
