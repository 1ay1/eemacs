#!/usr/bin/env python3
"""Writes math_glyphs.inc: the letters and signs math.cpp draws a formula with.

    python3 math_glyphs.py FONT.otf > math_glyphs.inc       (needs fontTools)

FONT is STIX Two Math (github.com/stipub/stixfonts), under the SIL Open Font
License 1.1: math_glyphs.OFL.txt beside this file. What is written is a part of
it (outlines and the numbers of its MATH table), under that same licence and,
as it asks, not under the font's name.
"""

import sys
import unicodedata

from fontTools.pens.basePen import BasePen
from fontTools.pens.boundsPen import BoundsPen
from fontTools.ttLib import TTFont

font = TTFont(sys.argv[1])
glyphs = font.getGlyphSet()
cmap = font.getBestCmap()
math = font["MATH"].table


def span(a, b):
    return range(a, b + 1)


WANTED = [
    span(0x20, 0x7E), span(0xA0, 0x17F), [0x192, 0x1B5, 0x237],
    span(0x300, 0x30C), [0x327, 0x328, 0x330, 0x331, 0x332, 0x338],
    span(0x391, 0x3C9), [0x3D1, 0x3D5, 0x3D6, 0x3DC, 0x3DD, 0x3F0, 0x3F1, 0x3F4, 0x3F5, 0x3F6],
    span(0x410, 0x44F), [0x401, 0x451],
    span(0x2010, 0x2027), span(0x2030, 0x2037), [0x2039, 0x203A, 0x2057, 0x20AC],
    [0x20D6, 0x20D7, 0x20DB, 0x20DC, 0x20E1, 0x20EE, 0x20EF],
    span(0x2100, 0x214F), span(0x2190, 0x21FF), span(0x2200, 0x22FF),
    span(0x2308, 0x230B), span(0x231C, 0x231F), [0x2322, 0x2323], span(0x239B, 0x23AE), [0x23B0, 0x23B1],
    span(0x23B4, 0x23B5), span(0x23DC, 0x23E1), [0x24C8, 0x24C7],
    [0x25A0, 0x25A1, 0x25AA, 0x25AB, 0x25AE, 0x25B2, 0x25B3, 0x25B4, 0x25B5, 0x25B6, 0x25B7, 0x25B8, 0x25B9, 0x25BC, 0x25BD, 0x25BE, 0x25BF],
    [0x25C0, 0x25C1, 0x25C2, 0x25C3, 0x25C6, 0x25C7, 0x25CA, 0x25CB, 0x25CF, 0x25EF, 0x25FB, 0x25FC],
    [0x2605, 0x2606], span(0x2660, 0x2667), [0x266D, 0x266E, 0x266F, 0x2713, 0x2717, 0x2720, 0x2571, 0x2572],
    span(0x27C2, 0x27C3), [0x27D5, 0x27D6, 0x27D7], span(0x27E6, 0x27EF), span(0x27F0, 0x27FF),
    [0x290E, 0x290F, 0x2910, 0x2933, 0x294E, 0x2950, 0x2983, 0x2984, 0x2985, 0x2986, 0x29B5, 0x29C4, 0x29EB, 0x29F5, 0x29F8, 0x29F9],
    span(0x2A00, 0x2A06), [0x2A09, 0x2A0C, 0x2A1D, 0x2A2F, 0x2A3F, 0x2A5E, 0x2A74, 0x2A75, 0x2A7D, 0x2A7E],
    span(0x2A85, 0x2A8C), span(0x2A95, 0x2A96), span(0x2AAF, 0x2ABA), span(0x2AC5, 0x2AC6), span(0x2ACB, 0x2ACC),
    span(0x1D400, 0x1D755), span(0x1D7CA, 0x1D7FF),
]
LETTERS = set(span(0x1D434, 0x1D467)) | {0x210E} | set(span(0x1D6E2, 0x1D71B)) | set(span(0x30, 0x39)) | set(span(0x41, 0x5A)) | set(span(0x61, 0x7A))


def substitutes(tag):
    gsub, out = font["GSUB"].table, {}
    wanted = {i for r in gsub.FeatureList.FeatureRecord if r.FeatureTag == tag for i in r.Feature.LookupListIndex}
    for i in sorted(wanted):
        for st in gsub.LookupList.Lookup[i].SubTable:
            st = getattr(st, "ExtSubTable", st)
            out.update(getattr(st, "mapping", None) or {})
            out.update({k: v[0] for k, v in (getattr(st, "alternates", None) or {}).items()})
    return out


class Compact(BasePen):
    """Relative path data in whole font units, no byte more than it needs."""

    def __init__(self):
        super().__init__(glyphs)
        self.out, self.at, self.last = [], (0, 0), ""

    def put(self, cmd, nums):
        text = "" if cmd == self.last and cmd != "M" else cmd
        for i, n in enumerate(nums):
            text += str(n) if n < 0 or (i == 0 and text) else " " + str(n)
        self.out.append(text)
        self.last = cmd

    def rel(self, *pts):
        x, y = self.at
        pts = [(round(a), round(b)) for a, b in pts]
        self.at = pts[-1]
        return [v for a, b in pts for v in (a - x, b - y)]

    def _moveTo(self, p):
        self.at = (round(p[0]), round(p[1]))
        self.put("M", self.at)

    def _lineTo(self, p):
        dx, dy = self.rel(p)
        if dy == 0:
            self.put("h", [dx]) if dx else None
        elif dx == 0:
            self.put("v", [dy])
        else:
            self.put("l", [dx, dy])

    def _curveToOne(self, a, b, c):
        self.put("c", self.rel(a, b, c))

    def _closePath(self):
        self.out.append("z")
        self.last = ""


script, dotless, roundhand = substitutes("ssty"), substitutes("dtls"), substitutes("ss01")
small = {0x2205: "uni2205.var", 0x2216: "uni2216.var"}   # \varnothing, \smallsetminus
info, variants = math.MathGlyphInfo, math.MathVariants
italic = dict(zip(info.MathItalicsCorrectionInfo.Coverage.glyphs, (r.Value for r in info.MathItalicsCorrectionInfo.ItalicsCorrection)))
accent = dict(zip(info.MathTopAccentAttachment.TopAccentCoverage.glyphs, (r.Value for r in info.MathTopAccentAttachment.TopAccentAttachment)))
kerns = dict(zip(info.MathKernInfo.MathKernCoverage.glyphs, info.MathKernInfo.MathKernInfoRecords))

def composed(c):
    """A letter that is another and an accent: math.cpp puts those together."""
    d = unicodedata.normalize("NFD", chr(c))
    return 0xC0 <= c <= 0x17F and len(d) == 2 and ord(d[0]) in cmap and ord(d[1]) in cmap


coded = sorted({c for part in WANTED for c in part if c in cmap and not composed(c)})
names = [cmap[c] for c in coded]
index = {}
for i, n in enumerate(names):
    index.setdefault(n, i)
codes = list(coded)


def need(name):
    if name not in index:
        index[name] = len(names)
        names.append(name)
        codes.append(0)
    return index[name]


others = []   # (which, glyph, the one drawn in its place)
for c in coded:
    n = cmap[c]
    if n in script and (c in LETTERS or 0x2032 <= c <= 0x2057):
        others.append(("s", index[n], need(script[n])))
    if n in dotless:
        others.append(("d", index[n], need(dotless[n])))
    if n in roundhand and (0x1D49C <= c <= 0x1D4B5 or c in (0x210B, 0x2110, 0x2112, 0x211B, 0x212C, 0x2130, 0x2131, 0x2133)):
        others.append(("c", index[n], need(roundhand[n])))
    if c in small:
        others.append(("v", index[n], need(small[c])))


def stretches(coverage, constructions):
    rows = []
    for name, con in zip(coverage.glyphs, constructions):
        if name not in index or codes[index[name]] == 0:
            continue
        sizes = [need(v.VariantGlyph) for v in con.MathGlyphVariantRecord]
        parts = []
        if con.GlyphAssembly:
            for p in con.GlyphAssembly.PartRecords:
                parts.append((need(p.glyph), p.StartConnectorLength, p.EndConnectorLength, p.FullAdvance, p.PartFlags & 1))
        rows.append((index[name], sizes, parts))
    return sorted(rows)


tall = stretches(variants.VertGlyphCoverage, variants.VertGlyphConstruction)
wide = stretches(variants.HorizGlyphCoverage, variants.HorizGlyphConstruction)

out = [
    "// Made by math_glyphs.py from STIX Two Math; don't edit. Copyright 2001-2021 The",
    "// STIX Fonts Project Authors, SIL Open Font License 1.1: math_glyphs.OFL.txt.",
    "// Lengths are thousandths of an em.",
    "",
    "constexpr struct {",
]
for name, v in math.MathConstants.__dict__.items():
    out.append(f"    int {name} = {getattr(v, 'Value', v)};")
out += ["} kMath;", f"constexpr int kMinOverlap = {variants.MinConnectorOverlap};", f"constexpr int kCoded = {len(coded)};   // the glyphs with a code point, in its order; then the rest", ""]

out += ["// code, advance, left, bottom, right, top, italic correction, where an accent goes (9999: not said), outline", "const Glyph kGlyphs[] = {"]
for c, n in zip(codes, names):
    pen, box = Compact(), BoundsPen(glyphs)
    glyphs[n].draw(pen)
    glyphs[n].draw(box)
    x0, y0, x1, y1 = (round(v) for v in box.bounds or (0, 0, 0, 0))
    out.append(f"{{{c},{round(glyphs[n].width)},{x0},{y0},{x1},{y1},{italic.get(n, 0)},{accent.get(n, 9999)},\"{''.join(pen.out)}\"}},")
out += ["};", ""]

for which, table in (("Script", "s"), ("Dotless", "d"), ("Roundhand", "c"), ("Small", "v")):
    out += [f"const Other k{which}[] = {{", "".join(f"{{{a},{b}}}," for t, a, b in sorted(others) if t == table), "};"]

sizes, parts = [], []
for which, rows in (("Tall", tall), ("Wide", wide)):
    out.append(f"const Stretch k{which}[] = {{")
    line = ""
    for g, s, p in rows:
        line += f"{{{g},{len(sizes)},{len(s)},{len(parts)},{len(p)}}},"
        sizes += s
        parts += p
    out += [line, "};"]
out += ["const std::uint16_t kSizes[] = {" + ",".join(map(str, sizes)) + "};"]
out += ["const Part kParts[] = {" + ",".join("{%d,%d,%d,%d,%d}" % p for p in parts) + "};"]

# how far a script may move in under the letter: the kern below each height, then above the last
steps, rows = [], []
for g, n in enumerate(names):
    r = kerns.get(n)
    for corner, k in ((0, r and r.TopRightMathKern), (1, r and r.BottomRightMathKern)):
        if k:
            heights = [h.Value for h in k.CorrectionHeight] + [32767]
            rows.append((g, corner, len(steps), len(heights)))
            steps += list(zip(heights, (v.Value for v in k.KernValue)))
out += ["const Kern kKerns[] = {" + ",".join("{%d,%d,%d,%d}" % r for r in rows) + "};"]
out += ["const KernStep kKernSteps[] = {" + ",".join("{%d,%d}" % s for s in steps) + "};"]

# a letter and its accent, a sign and the slash through it, as one code point
pairs, struck = [], []
for c in list(span(0xC0, 0x17F)) + list(span(0x1E00, 0x1EF9)) + list(span(0x1CD, 0x233)):
    d = unicodedata.normalize("NFD", chr(c))
    if len(d) == 2:
        pairs.append((c, ord(d[0]), ord(d[1])))
for c in coded:
    d = unicodedata.normalize("NFD", chr(c))
    if len(d) == 2 and ord(d[1]) == 0x338:
        struck.append((ord(d[0]), c))
out += ["const Composed kComposed[] = {" + ",".join("{%d,%d,%d}" % p for p in sorted(pairs)) + "};"]
out += ["const Struck kStruck[] = {" + ",".join("{%d,%d}" % p for p in sorted(struck)) + "};"]
print("\n".join(out))
