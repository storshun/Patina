#!/usr/bin/env python3
"""The brush cursor shows Smoothing (1.2.25), in the real window. With Smoothing the paint trails the pointer on a rope;
the cursor used to stay on the pointer, so the paint seemed to lag for no reason.
- between strokes, a dashed ring round the pointer at the Smoothing distance (none with Smoothing off);
- mid-stroke, the brush circle sits where the paint lands, behind the pointer, on a line to it.

    python3 tests/gui/test_smoothing_cursor.py [path/to/patina]
"""
import math
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import manual_shots  # noqa: E402
from manual_scenes import rect  # noqa: E402

BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "patina")
OUT = os.environ.get("PATINA_TEST_OUT") or os.path.join("/tmp", "patina_smoothing_cursor_test")
failures = []
LAZY = 80


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what)
    if not cond:
        failures.append(what)


def ring(im, c, r):
    """the brightest-against-darkest change along a circle of radius r round c: a drawn ring stands out"""
    g = im.convert("L").load()
    vals = [g[int(c[0] + r * math.cos(a)), int(c[1] + r * math.sin(a))] for a in [i * math.pi / 90 for i in range(180)]]
    return sum(abs(vals[i] - vals[i - 1]) for i in range(len(vals))) / len(vals)


def main():
    s = manual_shots.Session(BIN, OUT, display=":98", port=7933)
    try:
        s("new_project", primitive="cube", resolution=1024)
        s("set_camera", view="front", frame=True)
        s("set_paint_material", id="")  # (a flat color: no material preview in the circle)
        s("set_brush", size=30, lazy_radius=0)
        s("set_tool", tool="paint")
        x0, y0, x1, y1 = rect(s, "viewport.image")
        c = ((x0 + x1) // 2 - 40, (y0 + y1) // 2)
        s.x.move(*c)
        off = s.shot("0_off")
        s("set_brush", lazy_radius=LAZY)
        s.x.move(c[0] + 1, c[1])
        s.x.move(*c)
        on = s.shot("1_ring")
        check(ring(on, c, LAZY) > ring(off, c, LAZY) + 8,
              "a dashed ring at the Smoothing distance between strokes (%.1f, %.1f without)" % (ring(on, c, LAZY), ring(off, c, LAZY)))

        # mid-stroke: drag 200 px to the right and hold; the paint lands LAZY px behind the pointer
        s.x.button(1, True)
        s.x.pause(0.15)
        for i in range(1, 21):
            s.x.move(c[0] + i * 10, c[1])
            s.x.pause(0.04, 1)
        mid = s.shot("2_midstroke")
        s.x.button(1, False)
        s.settle(3, 0.4)
        g = mid.convert("L").load()
        end = (c[0] + 200, c[1])
        # the rope: the line from the landing point to the pointer, on the stroke's row between them
        row = [g[x, end[1]] for x in range(end[0] - LAZY + 20, end[0] - 6)]
        line = sum(1 for v in row if v > 150) / float(len(row))
        check(line > 0.6, "mid-stroke, a line from where the paint lands to the pointer (%.0f%% of it drawn)" % (100 * line))
        land = (end[0] - LAZY, end[1])
        check(ring(mid, land, 15) > ring(mid, end, 15) + 5,
              "and the brush circle where the paint lands, %d px behind (%.1f there, %.1f at the pointer)"
              % (LAZY, ring(mid, land, 15), ring(mid, end, 15)))
    finally:
        s.close()
    return 1 if failures else 0


if __name__ == "__main__":
    rc = main()
    print("FAILED: %d" % len(failures) if failures else "all passed")
    sys.exit(rc)
