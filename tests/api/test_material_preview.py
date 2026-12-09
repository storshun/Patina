#!/usr/bin/env python3
"""The paint material before it is painted (1.2.22) against a real headless Patina (`patina run`).

paint_material_scale says how the paint material's Scale plays out on the model: the size of one repeat, the texels it
gets and the detail those keep, and the finest Scale the texture keeps sharp (fit). set_paint_material
preview_on_model shows the material on the whole model as a stroke would lay it down: the picture must match the
model painted all over with it, at a Scale too fine for the texture (an even blur) and at the fitted one (the pattern).

    PATINA_BIN=build/patina python3 tests/api/test_material_preview.py
"""
import base64
import json
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from test_material_mip_edges import png_rgb  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
SAMPLE = os.path.join(HERE, "..", "..", "samples", "Suzanne.glb")
PATINA = os.environ.get("PATINA_BIN", os.path.join(HERE, "..", "..", "build", "patina"))
VIEW = {"width": 256, "height": 256, "camera": {"view": "front", "frame": True}}

failures = []


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what)
    if not cond:
        failures.append(what)


def run(steps, tmp, tag):
    path = os.path.join(tmp, tag + ".json")
    report = os.path.join(tmp, tag + "_report.json")
    json.dump({"name": tag, "steps": steps}, open(path, "w"), indent=1)
    p = subprocess.run([PATINA, "run", path, "--no-server", "--report", report, "--resolution", "1024"],
                       capture_output=True, text=True, timeout=600)
    try:
        r = json.load(open(report))
    except (OSError, ValueError):
        r = {}
    if p.returncode != 0 or not r.get("ok"):
        print(p.stdout[-3000:], p.stderr[-3000:])
    return p.returncode, r


def image(res, tmp, name):
    for v in res.values():
        if isinstance(v, str) and len(v) > 1000:
            path = os.path.join(tmp, name + ".png")
            open(path, "wb").write(base64.b64decode(v))
            return png_rgb(path)[2]
    return None


def lum_rows(rows):
    return [[0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2] for p in r] for r in rows]


def box(img, r):
    """Mean over a (2r+1)^2 window (clamped at the borders)."""
    h, w = len(img), len(img[0])
    out = [[0.0] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            s = n = 0
            for yy in range(max(0, y - r), min(h, y + r + 1)):
                row = img[yy]
                for xx in range(max(0, x - r), min(w, x + r + 1)):
                    s += row[xx]
                    n += 1
            out[y][x] = s / n
    return out


def compare(a, b, mask):
    """How a looks against b where the model is: the mean difference of their tone (blurred, 0..255) and the
    ratio of their fine detail (the rms of each image less its own blur). A pattern filtered from the material
    straight to the pixel and one baked into texels first differ pixel by pixel; tone and detail are what the
    preview promises."""
    A, B = lum_rows(a), lum_rows(b)
    bA, bB = box(A, 3), box(B, 3)
    fA, fB = box(A, 2), box(B, 2)
    n = 0
    tone = dA = dB = 0.0
    for y, row in enumerate(mask):
        for x, m in enumerate(row):
            if not m:
                continue
            n += 1
            tone += abs(bA[y][x] - bB[y][x])
            dA += (A[y][x] - fA[y][x]) ** 2
            dB += (B[y][x] - fB[y][x]) ** 2
    return tone / max(n, 1), (dA / max(dB, 1e-9)) ** 0.5


def main():
    tmp = tempfile.mkdtemp(prefix="patina_matpreview_")
    print("Material preview in", tmp)
    all_faces = list(range(3936))
    steps = [
        {"cmd": "open_mesh", "args": {"path": SAMPLE}},
        {"cmd": "set_paint_material", "args": {"id": "patina_sequins_gold", "scale": 85, "mapping": "triplanar",
                                               "rotation": 0}},
        {"cmd": "paint_material_scale", "args": {}},                       # 2
        {"cmd": "paint_material_scale", "args": {"faces": [10, 11, 12]}},  # 3
        {"cmd": "render_view", "args": VIEW},                              # 4 plain
        {"cmd": "set_paint_material", "args": {"preview_on_model": True}},
        {"cmd": "get_state", "args": {}},                                  # 6
        {"cmd": "render_view", "args": VIEW},                              # 7 preview, Scale 85
        {"cmd": "paint_material_scale", "args": {"fit": True}},            # 8
        {"cmd": "render_view", "args": VIEW},                              # 9 preview, fitted
        {"cmd": "set_paint_material", "args": {"preview_on_model": False}},
        {"cmd": "fill", "args": {"mode": "face", "faces": all_faces}},
        {"cmd": "render_view", "args": VIEW},                              # 12 painted, fitted
        {"cmd": "set_paint_material", "args": {"scale": 85}},
        {"cmd": "add_layer", "args": {}},
        {"cmd": "fill", "args": {"mode": "face", "faces": all_faces}},
        {"cmd": "render_view", "args": VIEW},                              # 16 painted, Scale 85
    ]
    code, r = run(steps, tmp, "job")
    check(code == 0 and r.get("ok"), "the job ran (exit %s)" % code)
    if failures:
        return 1
    res = [s.get("result") or {} for s in r["steps"]]
    lay, at = res[2], res[3]
    print("  layout:", {k: round(v, 3) if isinstance(v, float) else v for k, v in lay.items()})
    # (1.2.25) Scale in texels: one repeat is 1 / (Scale x default scale) of the UV square at the layout's density,
    # 1024 / (85 x 2) texels of this 1024 texture
    check(abs(lay["texels_per_repeat"] - 1024 / 170.0) < 0.05,
          "Scale 85 of Sequins (default 2) is a repeat 6 texels wide (%.2f)" % lay["texels_per_repeat"])
    check(lay["measured_on"] == "layout" and at["measured_on"] == "faces", "measured on the layout, or on faces")
    check(abs(at["texels_per_repeat"] - at["texels_per_m"] * at["repeat_size_m"]) < 0.01 * at["texels_per_repeat"],
          "texels per repeat = texels per meter x repeat size")
    check(not lay["sharp"] and lay["detail_kept"] < 0.2,
          "at 6 texels a repeat the pattern keeps little detail (%.0f%%)" % (lay["detail_kept"] * 100))
    check(0.05 <= lay["fit_scale"] < 85, "a sharp Scale is suggested (%.2f)" % lay["fit_scale"])
    fit = res[8]
    check(fit["fitted"] and abs(fit["scale"] - lay["fit_scale"]) < 1e-3, "fit sets the Scale")
    check(fit["sharp"] and fit["detail_kept"] >= 0.79, "and keeps the detail (%.0f%%)" % (fit["detail_kept"] * 100))
    check(res[6].get("material", {}).get("preview_on_model") is True, "get_state shows the preview pinned")

    plain, prev20, prevFit = image(res[4], tmp, "plain"), image(res[7], tmp, "prev20"), image(res[9], tmp, "prevfit")
    paintFit, paint20 = image(res[12], tmp, "paintfit"), image(res[16], tmp, "paint20")
    check(all(x is not None for x in (plain, prev20, prevFit, paintFit, paint20)), "every view rendered")
    if failures:
        return 1
    P, Q = lum_rows(plain), lum_rows(prev20)
    mask = [[abs(p - q) > 8 for p, q in zip(rp, rq)] for rp, rq in zip(P, Q)]
    covered = sum(sum(r) for r in mask) / float(len(mask) * len(mask[0]))
    check(covered > 0.1, "the preview shows the material on the model (%.0f%% of the view changed)" % (covered * 100))
    for tag, prev, paint in (("the fitted Scale", prevFit, paintFit), ("Scale 85", prev20, paint20)):
        tone, detail = compare(prev, paint, mask)
        print("  %s: tone off by %.2f, detail %.2f of the painted" % (tag, tone, detail))
        check(tone < 3, "at %s the preview has the painted model's tone" % tag)
        check(0.75 < detail < 1.25, "and as much of its detail (%.2f)" % detail)
    return 1 if failures else 0


if __name__ == "__main__":
    rc = main()
    print("FAILED: %d" % len(failures) if failures else "all passed")
    sys.exit(rc)
