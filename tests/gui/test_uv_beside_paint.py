#!/usr/bin/env python3
"""The UV editor stays beside the 3D view while painting (1.2.24), in the real window, in the Blender and Guided layouts:
- the UVs step shows the UV editor; a paint tool (the Paint step) used to take it away, now it stays;
- there, a close button in its top right corner takes it away; the UVs step doesn't have one (it is that step's own);
- with it closed, the Paint step has no UV editor; open_window uv_editor (and the UV menu's toggle) brings it back;
- it is the same after a restart (session.json "uv_beside").

    python3 tests/gui/test_uv_beside_paint.py [path/to/patina]
"""
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import manual_shots  # noqa: E402
from manual_scenes import click  # noqa: E402

BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "patina")
OUT = os.environ.get("PATINA_TEST_OUT") or os.path.join("/tmp", "patina_uv_beside_test")
failures = []


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what)
    if not cond:
        failures.append(what)


def shown(s, name="window.UV Editor"):
    return s("ui_rect", name=name).get("found", False)


def close_shown(s):
    """the close button drawn this frame: inside the UV editor's rect (uv.close stays as it was last drawn)"""
    r, w = s("ui_rect", name="uv.close"), s("ui_rect", name="window.UV Editor")
    if not (r.get("found") and w.get("found")):
        return False
    return w["x"] <= r["x"] and r["x"] + r["w"] <= w["x"] + w["w"] + 1 and w["y"] <= r["y"] <= w["y"] + 40


def main():
    s = manual_shots.Session(BIN, OUT, display=":98", port=7919, session=False)
    try:
        s("new_project", primitive="cube", resolution=512)
        for mode in ("blender", "guided"):
            print("-- the %s layout" % mode)
            s("layout", mode=mode, step="uvs")
            s.settle()
            check(s("layout")["step"] == "uvs" and shown(s), "the UVs step shows the UV editor")
            s("ui_rect", name="uv.close")
            check(not close_shown(s) or s("layout")["step"] != "uvs", "with no close button on the UVs step")
            s("set_tool", tool="paint")
            s.settle()
            check(s("layout")["step"] == "paint", "a paint tool goes to the Paint step (%s)" % s("layout")["step"])
            check(shown(s), "and the UV editor stays beside the 3D view")
            check(shown(s, "viewport.image"), "with the 3D view still there")
            check(close_shown(s), "with a close button in its top right corner")
            click(s, "uv.close")
            s.settle()
            check(not shown(s), "the close button takes it away")
            check(s("layout")["step"] == "paint" and s("get_state")["brush"]["tool"] == "paint", "and the paint tool stays")
            s("set_tool", tool="erase")
            s.settle()
            check(not shown(s), "another paint tool doesn't bring it back")
            s("open_window", window="uv_editor")
            s.settle()
            check(shown(s) and s("layout")["step"] == "paint", "open_window uv_editor brings it back on the Paint step")
            click(s, "uv.close")
            s.settle()
            s("set_tool", tool="select")
            s.settle()
            check(s("layout")["step"] == "uvs" and shown(s), "a UV tool goes back to the UVs step, with it")
        s("set_tool", tool="paint")
        s.settle()
        check(shown(s), "it is kept while painting")
        s("layout", pin_properties=False)  # (saves the session)
        s.settle()
        saved = json.load(open(os.path.join(s.home, ".config", "patina", "session.json")))
        check(saved.get("uv_beside") is True, "the session keeps it (uv_beside %s)" % saved.get("uv_beside"))
    finally:
        s.close()
    # the same after a restart
    saved["show_welcome"] = False
    s = manual_shots.Session(BIN, OUT, display=":98", port=7919, session=saved)
    try:
        s("new_project", primitive="cube", resolution=512)
        s("set_tool", tool="paint")
        s.settle()
        check(s("layout")["step"] == "paint" and shown(s), "after a restart it is still beside the 3D view while painting")
    finally:
        s.close()
    return 1 if failures else 0


if __name__ == "__main__":
    rc = main()
    print("FAILED: %d" % len(failures) if failures else "all passed")
    sys.exit(rc)
