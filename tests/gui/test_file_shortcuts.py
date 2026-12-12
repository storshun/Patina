#!/usr/bin/env python3
"""Standard File menu shortcuts (Ctrl+N/O/S/E/Alt+E/Q) and modal prompt shortcuts (S/Enter Save, D/N Don't Save,
C/Esc Cancel), plus ensuring app shortcuts do not bleed through open modal dialogs.

    python3 tests/gui/test_file_shortcuts.py [path/to/patina]
"""
import os
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "scripts"))
import manual_shots  # noqa: E402
from manual_scenes import layout  # noqa: E402

BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "patina")
failures = []


def check(cond, what):
    print(("  ok   " if cond else "  FAIL ") + what)
    if not cond:
        failures.append(what)


def found(s, key):
    return s("ui_rect", name=key).get("found", False)


def chord(s, key, ctrl=False, alt=False, shift=False):
    mods = []
    if ctrl:
        mods.append("Control_L")
    if alt:
        mods.append("Alt_L")
    if shift:
        mods.append("Shift_L")
    for m in mods:
        s.x.key(m, True)
    s.x.key(key)
    for m in reversed(mods):
        s.x.key(m, False)


def main():
    tmp = tempfile.mkdtemp(prefix="patina_file_shortcuts_")
    s = manual_shots.Session(BIN, tmp, display=":95", port=7893)
    try:
        s("new_project", primitive="sphere", resolution=256)
        layout(s)
        s("set_tool", tool="paint")
        time.sleep(0.3)

        # Make the project dirty with an undoable change
        s("add_layer", name="Test Paint")
        time.sleep(0.3)
        st = s("get_state")
        check(st["unsaved_changes"], "project is dirty after adding a layer")

        # Ctrl+N opens the Unsaved changes prompt
        chord(s, "n", ctrl=True)
        time.sleep(0.4)
        check(found(s, "replace.save") and found(s, "replace.discard") and found(s, "replace.cancel"),
              "Ctrl+N on unsaved work opens the Unsaved changes prompt")

        # App shortcuts must NOT fire behind an open modal
        s.x.key("p")
        time.sleep(0.2)
        check(s("get_state")["window_tool"] == "paint", "single-key shortcut (P) does not fire behind modal")

        # C cancels the prompt
        s.x.key("c")
        time.sleep(0.3)
        check(not found(s, "replace.save") and s("get_state")["unsaved_changes"], "C cancels the Unsaved changes prompt")

        # Ctrl+N again, Esc cancels
        chord(s, "n", ctrl=True)
        time.sleep(0.4)
        check(found(s, "replace.save"), "Ctrl+N opens prompt again")
        s.x.key("Escape")
        time.sleep(0.3)
        check(not found(s, "replace.save") and s("get_state")["unsaved_changes"], "Esc cancels the Unsaved changes prompt")

        # Ctrl+Q opens the same Unsaved changes prompt; C cancels without quitting
        chord(s, "q", ctrl=True)
        time.sleep(0.4)
        check(found(s, "replace.save") and found(s, "replace.discard"), "Ctrl+Q opens the unified Unsaved changes prompt")
        s.x.key("c")
        time.sleep(0.3)
        check(not found(s, "replace.save") and s("get_state")["unsaved_changes"], "C cancels Quit prompt without quitting")

        # Ctrl+N then D discards and creates a fresh project
        chord(s, "n", ctrl=True)
        time.sleep(0.4)
        check(found(s, "replace.discard"), "Ctrl+N prompt open before D")
        s.x.key("d")
        time.sleep(0.5)
        st = s("get_state")
        check(not found(s, "replace.discard") and all(l["name"] != "Test Paint" for l in st["layers"]),
              "D chooses Don't Save and starts a clean new project")

        # Save a project, dirty it, then Ctrl+N -> S saves and starts a new project
        proj = os.path.join(tmp, "saved.patina")
        s("save_project", path=proj)
        time.sleep(0.3)
        t0 = os.path.getmtime(proj)
        time.sleep(0.1)
        s("add_layer", name="Unsaved Edit")
        time.sleep(0.3)
        check(s("get_state")["unsaved_changes"], "saved project is dirty after edit")
        chord(s, "n", ctrl=True)
        time.sleep(0.4)
        check(found(s, "replace.save"), "Ctrl+N prompt open on dirty saved project")
        s.x.key("s")
        time.sleep(0.6)
        st = s("get_state")
        check(not found(s, "replace.save") and st["project"] == "" and
              all(l["name"] != "Unsaved Edit" for l in st["layers"]) and os.path.getmtime(proj) > t0,
              "S saves the project to disk and starts a new project")

        # Ctrl+E opens Export Textures, Esc closes it
        chord(s, "e", ctrl=True)
        time.sleep(0.4)
        check(found(s, "window.Export Textures"), "Ctrl+E opens Export Textures")
        s.x.key("Escape")
        time.sleep(0.3)
        check(not found(s, "window.Export Textures"), "Esc closes Export Textures")

        # Ctrl+Alt+E opens Export Model, Esc closes it
        chord(s, "e", ctrl=True, alt=True)
        time.sleep(0.4)
        check(found(s, "window.Export model"), "Ctrl+Alt+E opens Export model")
        s.x.key("Escape")
        time.sleep(0.3)
        check(not found(s, "window.Export model"), "Esc closes Export model")
    finally:
        s.close()
    print("file_shortcuts: %d failed" % len(failures) if failures else "file_shortcuts: all checks passed")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
