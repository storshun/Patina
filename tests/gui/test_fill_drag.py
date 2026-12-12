#!/usr/bin/env python3
"""Aiming a fill by dragging (1.2.25), in the real window: with the Fill tool, a press on the model and a drag turns
the paint material so its pattern runs along the drag, and the faces show the material as the fill will lay it down;
letting go fills.
- a click (no drag) fills as before and keeps the Rotation;
- mid-drag the faces show the material (the 3D view changes) before anything is painted (no new undo step);
- letting go fills, once, at the dragged Rotation;
- a drag across and a drag up give Rotations a quarter turn apart;
- Ctrl while dragging: steps of 15 degrees;
- Esc mid-drag: no fill, the Rotation back as it was.
(1.2.28) Shift and Alt:
- Shift held from the press: the drag sets the Scale (to the right the pattern grows, a smaller Scale), not the Rotation;
  Ctrl with it: round numbers;
- Alt pressed mid-drag: the drag slides the pattern instead (the pattern under the pointer moves with it), keeping the
  Rotation the drag set; the view doesn't orbit; letting go fills once;
- Esc: the Scale and Position back too.

    python3 tests/gui/test_fill_drag.py [path/to/patina]
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import manual_shots  # noqa: E402
from manual_scenes import rect  # noqa: E402

BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "patina")
OUT = os.environ.get("PATINA_TEST_OUT") or os.path.join("/tmp", "patina_fill_drag_test")
failures = []


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what)
    if not cond:
        failures.append(what)


def steps(s):
    return s("history")["position"]


def rotation(s):
    return s("get_state")["material"].get("rotation", 0.0)


def diff(a, b, box):
    """share of the pixels in box that changed between two screenshots"""
    a, b = a.crop(box).convert("RGB"), b.crop(box).convert("RGB")
    pa, pb = a.load(), b.load()
    n = changed = 0
    for y in range(0, a.height, 2):
        for x in range(0, a.width, 2):
            n += 1
            if max(abs(pa[x, y][k] - pb[x, y][k]) for k in range(3)) > 12:
                changed += 1
    return changed / float(n)


def mean_diff(a, b, box):
    """the average change of a channel in box, 0-255 (the fill is the texture's texels, a touch softer at the
    stripes' edges than the preview, which reads the material for each screen pixel)"""
    a, b = a.crop(box).convert("RGB"), b.crop(box).convert("RGB")
    pa, pb = a.load(), b.load()
    t = n = 0
    for y in range(a.height):
        for x in range(a.width):
            t += sum(abs(pa[x, y][k] - pb[x, y][k]) for k in range(3)) / 3.0
            n += 1
    return t / n


def stripe_run(im, box):
    """how much the image changes across x and across y in box: stripes that run across the screen change along y"""
    g = im.crop(box).convert("L")
    p = g.load()
    dx = sum(abs(p[x + 1, y] - p[x, y]) for y in range(g.height) for x in range(g.width - 1))
    dy = sum(abs(p[x, y + 1] - p[x, y]) for y in range(g.height - 1) for x in range(g.width))
    return dx, dy


def material_of(s):
    return s("get_state")["material"]


def shift_match(a, b, box, d):
    """the average change between box in a and box moved by d in b, 0-255: small when b is a moved by d"""
    return mean_diff(a.crop(box), b.crop((box[0] + d[0], box[1] + d[1], box[2] + d[0], box[3] + d[1])),
                     (0, 0, box[2] - box[0], box[3] - box[1]))


def press_drag(s, a, b, n=10):
    """press at a, move to b in n steps, and keep the button down"""
    s.x.move(*a)
    s.x.pause(0.2)
    s.x.button(1, True)
    s.x.pause(0.15)
    for i in range(1, n + 1):
        s.x.move(a[0] + (b[0] - a[0]) * i // n, a[1] + (b[1] - a[1]) * i // n)
        s.x.pause(0.05, 1)
    s.settle(4, 0.5)


def release(s, away=None):
    s.x.button(1, False)
    if away:  # (the pointer off the model: no hover highlight on the face)
        s.x.move(*away)
    s.settle(4, 0.6)


def main():
    s = manual_shots.Session(BIN, OUT, display=":98", port=7932)
    try:
        s("new_project", primitive="cube", resolution=1024)
        s("set_camera", view="front", frame=True)
        s("set_paint_material", id="patina_breton_stripes", mapping="uv", rotation=0, scale=4)
        s("add_layer", type="paint")
        s("set_tool", tool="fill", fill_mode="face")
        s.settle()
        x0, y0, x1, y1 = rect(s, "viewport.image")
        c = ((x0 + x1) // 2, (y0 + y1) // 2)
        box = (c[0] - 60, c[1] - 60, c[0] + 60, c[1] + 60)
        away = (x0 + 10, y1 - 10)
        s.x.move(*away)
        before = s.shot("0_before")

        print("-- a drag, held")
        n0 = steps(s)
        press_drag(s, c, (c[0] + 90, c[1] - 90))
        mid = s.shot("1_middrag")
        r = rotation(s)
        check(abs(r) > 1, "the drag turns the material (Rotation %.1f)" % r)
        check(steps(s) == n0, "nothing is painted yet (undo steps %d, were %d)" % (steps(s), n0))
        check(diff(before, mid, box) > 0.2, "the face shows the material mid-drag (%.0f%% of it changed)"
              % (100 * diff(before, mid, box)))
        release(s, away)
        after = s.shot("2_after")
        check(steps(s) == n0 + 1, "letting go fills, once (undo steps %d)" % steps(s))
        check(abs(rotation(s) - r) < 0.01, "at the dragged Rotation (%.1f)" % rotation(s))
        clear = (c[0] + 10, c[1] + 10, c[0] + 70, c[1] + 70)  # (below the arrow drawn from the press, on the face)
        check(mean_diff(mid, after, clear) < 10, "the fill looks like its preview (average change %.1f of 255)" % mean_diff(mid, after, clear))
        s("undo")

        print("-- across, then up")
        press_drag(s, c, (c[0] + 120, c[1]))
        across = rotation(s)
        release(s)
        s("undo")
        press_drag(s, c, (c[0], c[1] - 120))
        up = rotation(s)
        release(s)
        s("undo")
        turn = (up - across) % 180
        check(abs(turn - 90) < 3, "a drag across and a drag up are a quarter turn apart (%.1f and %.1f)" % (across, up))

        print("-- the pattern runs along the drag in every mapping")
        face = (c[0] - 40, c[1] - 40, c[0] + 40, c[1] + 40)
        for mapping in ("uv", "triplanar", "screen"):
            s("set_paint_material", mapping=mapping, rotation=0)
            for way, to in (("across", (c[0] + 120, c[1])), ("up", (c[0], c[1] - 120))):
                press_drag(s, c, to)
                release(s, away)
                im = s.shot("4_%s_%s" % (mapping, way))
                s("undo")
                dx, dy = stripe_run(im, face)
                ok = dy > 1.5 * dx if way == "across" else dx > 1.5 * dy
                check(ok, "%s: a drag %s lays the stripes %s (change across x %d, across y %d)"
                      % (mapping, way, "across" if way == "across" else "up", dx, dy))
        s("set_paint_material", mapping="uv")

        print("-- Ctrl: steps of 15 degrees")
        s.x.key("Control_L", True)
        press_drag(s, c, (c[0] + 100, c[1] - 37))
        snapped = rotation(s)
        release(s)
        s.x.key("Control_L", False)
        s("undo")
        check(abs(snapped / 15.0 - round(snapped / 15.0)) < 1e-3, "Ctrl gives a multiple of 15 (%.2f)" % snapped)

        print("-- Esc stops it")
        s("set_paint_material", rotation=10)
        n1 = steps(s)
        press_drag(s, c, (c[0] - 80, c[1] + 50))
        s.x.key("Escape")
        s.settle(3, 0.4)
        release(s, away)
        check(steps(s) == n1, "no fill after Esc (undo steps %d, were %d)" % (steps(s), n1))
        check(abs(rotation(s) - 10) < 0.01, "and the Rotation is back (%.1f)" % rotation(s))
        gone = s.shot("3_after_esc")
        check(diff(before, gone, box) < 0.05, "and the preview is gone (%.1f%% differ)" % (100 * diff(before, gone, box)))

        print("-- Shift: the Scale")
        s("set_paint_material", rotation=0, scale=4, offset=[0, 0])
        n2 = steps(s)
        s.x.key("Shift_L", True)
        press_drag(s, c, (c[0] + 120, c[1]))
        s.shot("5_shift_scale")
        grown = material_of(s)
        release(s)
        s.x.key("Shift_L", False)
        check(steps(s) == n2 + 1, "a Shift drag fills once (undo steps %d)" % steps(s))
        check(grown["scale"] < 3.5 and abs(grown["rotation"]) < 0.01,
              "a Shift drag to the right: a smaller Scale (a bigger pattern), the Rotation as it was (Scale %.2f, Rotation %.1f)"
              % (grown["scale"], grown["rotation"]))
        s("undo")
        s("set_paint_material", scale=4)
        s.x.key("Shift_L", True)
        press_drag(s, c, (c[0] - 120, c[1]))
        shrunk = material_of(s)["scale"]
        release(s)
        s("undo")
        s("set_paint_material", scale=4)
        s.x.key("Control_L", True)
        press_drag(s, c, (c[0] + 77, c[1]))
        snapped_scale = material_of(s)["scale"]
        release(s)
        s.x.key("Control_L", False)
        s.x.key("Shift_L", False)
        s("undo")
        check(shrunk > 4.5, "to the left: a bigger Scale (%.2f)" % shrunk)
        check(abs(snapped_scale * 4 - round(snapped_scale * 4)) < 1e-3, "Ctrl+Shift: a round Scale (%.3f)" % snapped_scale)

        print("-- Alt mid-drag: the Position")
        s("set_paint_material", rotation=0, scale=4, offset=[0, 0])
        n3 = steps(s)
        press_drag(s, c, (c[0] + 60, c[1]))
        turned = rotation(s)
        before_alt = s.shot("6_before_alt")
        s.x.key("Alt_L", True)
        s.x.pause(0.1)
        for i in range(1, 7):
            s.x.move(c[0] + 60, c[1] + i * 5)
            s.x.pause(0.05, 1)
        s.settle(4, 0.5)
        slid = s.shot("7_alt_slid")
        m = material_of(s)
        check(abs(m["rotation"] - turned) < 0.01, "Alt keeps the Rotation the drag set (%.1f, was %.1f)" % (m["rotation"], turned))
        check(abs(m["offset"][0]) + abs(m["offset"][1]) > 0.01, "and slides the pattern (Position %.3f, %.3f)" % tuple(m["offset"]))
        side = (c[0] - 70, c[1] - 60, c[0] - 10, c[1] - 10)  # (on the face, clear of the arrows and the label)
        moved = shift_match(before_alt, slid, side, (0, 30))
        still = shift_match(before_alt, slid, side, (0, 0))
        check(moved < 8 and moved < still * 0.5,
              "the pattern follows the pointer, 30 px down (%.1f against itself moved, %.1f unmoved)" % (moved, still))
        release(s, away)
        s.x.key("Alt_L", False)
        s.settle(3, 0.4)
        check(steps(s) == n3 + 1, "letting go fills once (undo steps %d)" % steps(s))
        s("undo")

        print("-- Esc puts the Scale and Position back")
        s("set_paint_material", rotation=10, scale=4, offset=[0.1, 0.2])
        s.x.key("Shift_L", True)
        press_drag(s, c, (c[0] + 90, c[1]))
        s.x.key("Shift_L", False)
        s.x.key("Alt_L", True)
        press_drag_more = [(c[0] + 90, c[1] + 20 + 5 * i) for i in range(5)]
        for q in press_drag_more:
            s.x.move(*q)
            s.x.pause(0.05, 1)
        s.settle(3, 0.4)
        s.x.key("Escape")
        s.settle(3, 0.4)
        release(s, away)
        s.x.key("Alt_L", False)
        m = material_of(s)
        check(abs(m["scale"] - 4) < 1e-3 and abs(m["offset"][0] - 0.1) < 1e-3 and abs(m["offset"][1] - 0.2) < 1e-3
              and abs(m["rotation"] - 10) < 0.01, "after Esc: Scale %.2f, Position %.2f, %.2f, Rotation %.1f"
              % (m["scale"], m["offset"][0], m["offset"][1], m["rotation"]))
        s("set_paint_material", offset=[0, 0])

        print("-- a click fills as before")
        press_drag(s, c, c, n=1)
        release(s)
        check(steps(s) == n1 + 1 and abs(rotation(s) - 10) < 0.01, "a click fills and keeps the Rotation (%.1f)" % rotation(s))
    finally:
        s.close()
    return 1 if failures else 0


if __name__ == "__main__":
    rc = main()
    print("FAILED: %d" % len(failures) if failures else "all passed")
    sys.exit(rc)
