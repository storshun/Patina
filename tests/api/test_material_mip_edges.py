#!/usr/bin/env python3
"""Material mip levels at fill and stroke edges (1.2.22) against a real headless Patina (`patina run`).

Paint, fill layers and mask effects sample the material texel by texel over the texture. They used the GPU's own
derivatives for the mip level, which are undefined beside texels that skip the work, so along the edge of a polygon
fill (or a stroke, or an island) a texel could read the material at its sharpest level: with a pattern far finer than
the texels (Sequins at Scale 85 on Suzanne at 512; Scale 20 before 1.2.25) the fill's inside is an even blur, and its edge was a line of
full-detail speckles. Now every texel takes its level from its own footprint on the surface.

Fills every other face of the model's first 600 with that pattern and checks the filled texels: the edge texels
(those with a neighbor the fill didn't change) look like the inside, with almost no speckles.

    PATINA_BIN=build/patina python3 tests/api/test_material_mip_edges.py
"""
import json
import os
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
SAMPLE = os.path.join(HERE, "..", "..", "samples", "Suzanne.glb")
PATINA = os.environ.get("PATINA_BIN", os.path.join(HERE, "..", "..", "build", "patina"))

failures = []


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what)
    if not cond:
        failures.append(what)


def png_rgb(path):
    """(width, height, rows of (r, g, b)) of a non-interlaced 8-bit PNG."""
    data = open(path, "rb").read()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    i, idat, ihdr = 8, b"", None
    while i < len(data):
        n = struct.unpack(">I", data[i:i + 4])[0]
        t = data[i + 4:i + 8]
        if t == b"IHDR":
            ihdr = struct.unpack(">IIBBBBB", data[i + 8:i + 8 + 13])
        elif t == b"IDAT":
            idat += data[i + 8:i + 8 + n]
        i += 12 + n
    w, h, bits, ctype = ihdr[0], ihdr[1], ihdr[2], ihdr[3]
    assert bits == 8
    ch = {0: 1, 2: 3, 4: 2, 6: 4}[ctype]
    raw = zlib.decompress(idat)
    stride = w * ch
    rows, prev, p = [], bytearray(stride), 0
    for _ in range(h):
        f = raw[p]
        line = bytearray(raw[p + 1:p + 1 + stride])
        p += 1 + stride
        for x in range(stride):
            a = line[x - ch] if x >= ch else 0
            b = prev[x]
            c = prev[x - ch] if x >= ch else 0
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + b) & 255
            elif f == 3:
                line[x] = (line[x] + ((a + b) >> 1)) & 255
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append([tuple(line[x * ch:x * ch + 3]) for x in range(w)])
        prev = line
    return w, h, rows


def run(job, tmp, tag):
    path = os.path.join(tmp, tag + ".json")
    report = os.path.join(tmp, tag + "_report.json")
    json.dump(job, open(path, "w"), indent=1)
    p = subprocess.run([PATINA, "run", path, "--no-server", "--report", report, "--resolution", "512"],
                       capture_output=True, text=True, timeout=600)
    try:
        r = json.load(open(report))
    except (OSError, ValueError):
        r = {}
    if p.returncode != 0 or not r.get("ok"):
        print(p.stdout[-3000:], p.stderr[-3000:])
    return p.returncode, r


def lum(c):
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]


def main():
    tmp = tempfile.mkdtemp(prefix="patina_mipedge_")
    print("Material mip edges in", tmp)
    before, after = os.path.join(tmp, "before"), os.path.join(tmp, "after")
    job = {"name": "material mip edges", "steps": [
        {"cmd": "open_mesh", "args": {"path": SAMPLE}},
        {"cmd": "set_paint_material", "args": {"id": "patina_sequins_gold", "scale": 85, "mapping": "triplanar",
                                               "rotation": 0}},
        {"cmd": "export_textures", "args": {"directory": before, "base_name": "m"}},
        {"cmd": "fill", "args": {"mode": "face", "faces": list(range(0, 600, 2))}},
        {"cmd": "export_textures", "args": {"directory": after, "base_name": "m"}},
    ]}
    code, r = run(job, tmp, "job")
    check(code == 0 and r.get("ok"), "the job ran (exit %s)" % code)
    if failures:
        return 1
    w, h, a = png_rgb(os.path.join(before, "m_basecolor.png"))
    _, _, b = png_rgb(os.path.join(after, "m_basecolor.png"))
    changed = [[max(abs(b[y][x][k] - a[y][x][k]) for k in range(3)) > 3 for x in range(w)] for y in range(h)]
    filled = [(x, y) for y in range(h) for x in range(w) if changed[y][x]]
    check(len(filled) > 2000, "the fill changed %d texels" % len(filled))
    if not filled:
        return 1
    ls = sorted(lum(b[y][x]) for x, y in filled)
    med = ls[len(ls) // 2]

    def edge(x, y):
        return any(0 <= x + dx < w and 0 <= y + dy < h and not changed[y + dy][x + dx]
                   for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))

    edges = [(x, y) for x, y in filled if edge(x, y)]
    inside = [(x, y) for x, y in filled if not edge(x, y)]
    far = 30.0  # luminance steps (of 255) from the fill's median: a speckle of the sharp pattern

    def share(ts):
        return sum(1 for x, y in ts if abs(lum(b[y][x]) - med) > far) / max(1, len(ts))

    se, si = share(edges), share(inside)
    print("  edge texels %d, speckled %.2f%%; inside %d, speckled %.2f%%" % (len(edges), se * 100, len(inside), si * 100))
    check(len(edges) > 500, "the fill has edges inside the islands (%d texels)" % len(edges))
    check(si < 0.01, "the fill's inside is an even blur of the too-fine pattern (%.2f%% speckled)" % (si * 100))
    check(se < 0.01, "its edges are too: no line of full-detail speckles (%.2f%% speckled)" % (se * 100))
    return 1 if failures else 0


if __name__ == "__main__":
    rc = main()
    print("FAILED: %d" % len(failures) if failures else "all passed")
    sys.exit(rc)
