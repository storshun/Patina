#!/usr/bin/env python3
"""The model's swatches (1.2.25), in the real window: every paint material setup a stroke or a fill lays on the model is
kept, with all its settings, in the material library's "This model" tab, so a look can be picked up again exactly.
- a stroke and a fill each add theirs; the same setup again doesn't add a second, it moves to the front;
- a click on a tile paints with it exactly as it was (the material, Pattern, Scale, Rotation, Follow the stroke);
- the project keeps them.

    python3 tests/gui/test_model_swatches.py [path/to/patina]
"""
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import manual_shots  # noqa: E402
from manual_scenes import click, reveal  # noqa: E402

BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "patina")
OUT = os.environ.get("PATINA_TEST_OUT") or os.path.join("/tmp", "patina_model_swatches_test")
failures = []
STROKE = [[0.35 + i / 40.0, 0.5] for i in range(13)]


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what)
    if not cond:
        failures.append(what)


def swatches(s):
    return s("model_swatches")["swatches"]


def material(s):
    return s("get_state")["material"]


def main():
    s = manual_shots.Session(BIN, OUT, display=":98", port=7934)
    try:
        s("new_project", primitive="cube", resolution=512)
        s("set_camera", view="front", frame=True)
        s("add_layer", type="paint")
        check(swatches(s) == [], "a new model has none")
        stripes = {"id": "patina_breton_stripes", "mapping": "uv", "scale": 4, "rotation": 30}
        s("set_paint_material", **stripes)
        s("paint_stroke", points=STROKE, brush={"size": 40})
        s("fill", mode="face", faces=[0], material={"id": "", "color": [0.8, 0.1, 0.1]})
        s("set_paint_material", **stripes)
        s("paint_stroke", points=[[x, y + 0.1] for x, y in STROKE], brush={"size": 40})
        sw = swatches(s)
        names = [w["name"] for w in sw]
        check(len(sw) == 2, "a stroke and a fill: two swatches, the second stroke's the same as the first (%s)" % names)
        check(sw and sw[0]["material"]["id"] == "patina_breton_stripes" and abs(sw[0]["material"]["rotation"] - 30) < 1e-3
              and abs(sw[0]["material"]["scale"] - 4) < 1e-3, "the latest first, with its settings")
        check(len(sw) > 1 and sw[1]["material"]["id"] == "" and sw[1]["name"].startswith("Color #"), "and the color (%s)" % names[-1:])

        print("-- the This model tab")
        s("set_paint_material", id="patina_iron_raw", mapping="triplanar", scale=1, rotation=0)
        reveal(s, "materials.tab:model", window="window.Materials")
        click(s, "materials.tab:model")
        s.settle(4, 0.5)
        s.shot("this_model_tab")
        click(s, "swatches.tile:1")
        m = material(s)
        check(m["id"] == "" and abs(m["flat"]["color"][0] - 0.8) < 1e-3, "a click on the color paints with it (%s)" % m["flat"]["color"])
        click(s, "swatches.tile:0")
        m = material(s)
        check(m["id"] == "patina_breton_stripes" and m["mapping"] == 1 and abs(m["scale"] - 4) < 1e-3
              and abs(m["rotation"] - 30) < 1e-3, "a click on the stripes: back exactly as they were (%s %s %s %s)"
              % (m["id"], m["mapping"], m["scale"], m["rotation"]))

        print("-- the project keeps them")
        path = os.path.join(s.home, "swatches.patina")
        s("save_project", path=path)
        s("new_project", primitive="sphere", resolution=512)
        check(swatches(s) == [], "another model starts with none")
        s("open_file", path=path)
        check(len(swatches(s)) == 2, "the saved project brings them back (%d)" % len(swatches(s)))
        s("model_swatches", forget=1)
        check(len(swatches(s)) == 1, "forget removes one")
    finally:
        s.close()
    return 1 if failures else 0


if __name__ == "__main__":
    rc = main()
    print("FAILED: %d" % len(failures) if failures else "all passed")
    sys.exit(rc)
