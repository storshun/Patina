#!/usr/bin/env python3
"""A polygon fill after a Follow Stroke stroke (1.2.23) against a real headless Patina (`patina run`).

With the material set to follow the stroke, a paint stroke records where each texel lies along its path (the ribbon). A
polygon fill afterward kept that ribbon on, so inside the last stroke's footprint the fill laid the material along a
path that wasn't there: a burst of hyper-stretched pattern in the middle of an otherwise even fill. A fill has no path;
now it lays the material the way the mapping says, everywhere.

Fills the same faces twice, once straight away and once after a Follow Stroke stroke on a layer below, and checks the
two fills match texel for texel.

    PATINA_BIN=build/patina python3 tests/api/test_fill_after_follow.py
"""
import os
import sys
import tempfile

from test_material_mip_edges import SAMPLE, png_rgb, run

failures = []


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what)
    if not cond:
        failures.append(what)


def job(tmp, tag, stroke):
    out = os.path.join(tmp, tag)
    steps = [
        {"cmd": "open_mesh", "args": {"path": SAMPLE}},
        {"cmd": "set_paint_material", "args": {"id": "patina_breton_stripes", "scale": 4, "mapping": "triplanar",
                                               "rotation": 0, "follow_stroke": stroke}},
    ]
    if stroke:
        steps.append({"cmd": "paint_stroke", "args": {"points": [[0.3 + i / 50, 0.45 + i / 200] for i in range(21)],
                                                      "brush": {"size": 160, "spacing": 5}}})
    steps += [
        {"cmd": "add_layer", "args": {"type": "paint"}},
        {"cmd": "fill", "args": {"mode": "mesh", "faces": [0]}},
        {"cmd": "export_textures", "args": {"directory": out, "base_name": "m"}},
    ]
    code, r = run({"name": "fill after follow " + tag, "steps": steps}, tmp, tag)
    check(code == 0 and r.get("ok"), "the %s job ran (exit %s)" % (tag, code))
    return os.path.join(out, "m_basecolor.png")


def main():
    tmp = tempfile.mkdtemp(prefix="patina_fillfollow_")
    print("Fill after Follow Stroke in", tmp)
    plain = job(tmp, "plain", False)
    after = job(tmp, "after", True)
    if failures:
        return 1
    w, h, a = png_rgb(plain)
    _, _, b = png_rgb(after)
    diff = sum(1 for y in range(h) for x in range(w) if max(abs(a[y][x][k] - b[y][x][k]) for k in range(3)) > 8)
    share = diff / float(w * h)
    print("  texels that differ: %d (%.3f%%)" % (diff, share * 100))
    check(diff < 20, "the fill after a Follow Stroke stroke matches the plain fill (%.3f%% differ)" % (share * 100))
    return 1 if failures else 0


if __name__ == "__main__":
    rc = main()
    print("FAILED: %d" % len(failures) if failures else "all passed")
    sys.exit(rc)
