<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/readme/patina-logo-dark.png">
    <img src="docs/readme/patina-logo-light.png" alt="Patina" width="380">
  </picture>
</p>

<h3 align="center">Post-process your models the way you would a photo.</h3>
<p align="center">Non-destructive, layered, and scriptable.</p>

<p align="center">
  <a href="https://github.com/storshun/Patina/releases/latest"><img alt="Download" src="https://img.shields.io/github/v/release/storshun/Patina?label=download&color=b5835a"></a>
  <img alt="Linux and Windows" src="https://img.shields.io/badge/Linux%20%7C%20Windows-x64-2b6f73">
  <img alt="Blender bridge" src="https://img.shields.io/badge/Blender-bridge-e87d0d?logo=blender&logoColor=white">
  <img alt="MCP ready" src="https://img.shields.io/badge/MCP-ready-6b5b95">
</p>

<p align="center">
  <a href="https://github.com/storshun/Patina/releases/latest"><b>Download</b></a> ·
  <a href="#install">Install</a> ·
  <a href="#your-first-texture">Your first texture</a> ·
  <a href="#how-to">How-to</a> ·
  <a href="#whats-new">What's new</a> ·
  <a href="docs/FEATURES.md">Every feature</a>
</p>

![The Patina window: layers, smart masks, UVs, bakes and the material library in one window](docs/readme/app.jpg)

Patina is a desktop app for Linux and Windows that finishes 3D models. Paint materials straight onto a model, fix
its UVs, bake its maps, mend its mesh and export it ready for a game, a render or the web. It works hand in hand with
Blender, and any MCP agent can drive it.

## What it does

- **Paint materials, not colors.** One stroke lays down color, roughness, metal, height and normal at once, straight
  across UV seams. Pick from 351 materials made by 76 procedural generators and 22 smart materials, or use your own
  scans. Tablet pressure works on both systems.
- **Layers and smart masks.** Paint, fill and adjustment layers, folders and blend modes. Masks come from the shape of
  the model: worn edges, dirty cavities, dust on top. Every step can be undone, and the History panel jumps back to
  any of them.
- **UVs in the same window.** Paint over a part with the Island brush and press Enter: it becomes one clean UV island.
  Unwrap, pack, relax and edit seams. The paint you already have moves to the new layout.
- **Bakes.** Ambient occlusion, curvature and thickness are layers you can fix by hand. Bake from a high-poly, or
  paint the sculpt and bake every layer down onto its low-poly version.
- **Retopology.** Clean quads over a sculpt or a scan, steered by lines, zones, flow strokes and a density brush.
- **Scenes.** A character with its clothes, eyes and hair: each part is an object with its own layers.
- **Game-ready output.** Mesh Check finds and mends holes and flipped faces. Reduce polygons, make levels of detail,
  collision shapes and lightmap UVs. Export presets for Blender, glTF, Unreal and Unity.
- **Develop textures like photos.** Exposure, white balance, highlights and shadows on an adjustment layer, de-lighting
  for scans, and a check for colors no real material has.
- **Path traced renders** of your model and its textures, in the 3D view or as an image.
- **The Blender bridge.** Send a mesh from Blender, paint it, and the textures come back as a Principled BSDF material.
- **Patina Web.** A lighter version of the painter that runs in any browser, offline.
- **Automation.** An MCP server with nearly 200 commands, an HTTP API, and recipes that finish a whole folder of models.

<table>
  <tr>
    <td width="50%"><img src="docs/readme/paint.jpg" alt="Paint materials, not colors: 351 materials, 22 smart materials, tablet pressure"></td>
    <td width="50%"><img src="docs/readme/develop.jpg" alt="Develop textures like photos: a scan as captured and developed"></td>
  </tr>
</table>

## Download

Get the newest version from the [releases page](https://github.com/storshun/Patina/releases/latest).

| File | What it is |
|---|---|
| `patina-<version>-windows-x64.zip` | Patina for Windows 10 and 11 (x64) |
| `patina-<version>-linux-x86_64.tar.gz` | Patina for Linux (x86-64), built on Fedora 44 |
| `patina_bridge-<version>.zip` | The Blender add-on. It is also inside both downloads. |
| `patina-<version>-web-library.7z` | The newest material library for Patina Web |
| `patina-<version>-SHA256SUMS.txt` | Checksums of the files |

You need a graphics driver with **OpenGL 4.5**. Any NVIDIA, AMD or Intel GPU from about the last ten years has one.

## Install

### Windows 10 and 11

1. Unzip `patina-<version>-windows-x64.zip` anywhere, for example in your Downloads folder.
2. Right-click `install.ps1` and choose **Run with PowerShell**. It copies Patina to
   `%LOCALAPPDATA%\Programs\Patina` and adds a Start menu entry. It needs no administrator rights.
3. Start **Patina** from the Start menu.

You can also run `patina.exe` straight from the unzipped folder. The folder is portable.

- **"Windows protected your PC":** the download is not code-signed. Click **More info › Run anyway**.
- **PowerShell refuses the script:** run `powershell -ExecutionPolicy Bypass -File install.ps1`.
- **Remote Desktop and virtual machines** often offer only OpenGL 1.1, and Patina can't start there. Run it on the
  machine itself.

### Linux

```sh
tar xf patina-*-linux-x86_64.tar.gz
cd patina-*-linux-x86_64
./install.sh                  # installs to ~/.local, no root needed
# PREFIX=/opt/patina ./install.sh   to put it somewhere else
# ./install.sh --uninstall          to remove it again
```

Then start **Patina** from your application menu, or run `patina`. You can also run `./bin/patina` in place.

The prebuilt download needs glibc 2.43 or newer and SDL 3, as on Fedora 44. `install.sh` checks both and names
what is missing:

```sh
sudo dnf install SDL3 mesa-dri-drivers libglvnd-egl libglvnd-glx libX11 libXi zenity
```

On an older system or another distribution, [build Patina from source](#build-from-source). It takes a few minutes.
The prebuilt binary uses X11, so on a Wayland desktop it runs through XWayland. A build from source supports Wayland
directly.

### The Blender add-on

The add-on is `patina_bridge.zip`, next to the installer in both downloads.

- **Blender 4.2 and newer:** *Edit › Preferences › Get Extensions*, then the **⌄** menu at the top right, then
  **Install from Disk…**, and pick the zip.
- **Blender 3.6 to 4.1:** *Edit › Preferences › Add-ons › Install…*, pick the zip, and enable
  **Import-Export: Patina Bridge**.

Then open the **Patina** tab in the 3D view's sidebar (press **N**).

## Your first texture

A new Patina opens in the **Guided layout**. It splits the work into five steps along the top, each in its own
color: **Model, UVs, Bake, Paint** and **Export**. The button at the bottom of each step leads to the next one.

![The Guided layout's Paint step: the library, the brush and the layers](docs/manual/img/guided_paint.png)

1. **Model.** Open your model (glTF, GLB, FBX, OBJ, STL, 3MF or PLY), or try the sample Suzanne. You can also drop a
   file on the window. The step shows what the mesh check found, and **Fix everything that can be fixed** mends it.
2. **UVs.** Patina paints across the surface, so most models paint well whatever their UVs. The step marks what the
   exported textures need fixed, such as overlapping islands, and fixes it in one click.
3. **Bake.** Bake the mesh maps. Smart masks use them to find edges and cavities.
4. **Paint.** Pick a material and paint, or drop a smart material on the model. Add a fill layer and give it a smart
   mask for worn edges or dirt.
5. **Export.** Pick a preset (Blender, glTF, Unreal or Unity) and a folder. The step lists every file it writes.

**Full** at the right of the menu bar shows every panel at once. Both layouts work on the same project, so you can
switch at any time. Press **F1** for the keys, and open the manual with *Help › Manual*.

## How-to

### Paint a model from Blender and get the textures back

1. Install the add-on (above). In the **Patina** tab, click **Launch Patina**.
2. Select your mesh and click **Send to Patina**. Several selected meshes go as a scene, each where Blender has it.
3. Paint in Patina. Press **Ctrl+B** (or click **Pull Textures** in Blender) to bring the textures back.

The textures arrive in a Principled BSDF material, and UVs you edited in Patina come back too. Keep modeling after you
paint: **Update Mesh** keeps the layers, even when the topology changed. *Auto-send after changes* keeps Blender up to
date while you paint.

### Dress a character: body, clothes, eyes and hair

- **File › Add a Model to the Scene** (Ctrl+Shift+I) adds a model as an object of its own. A file with several meshes
  opens as one object each.
- The **Objects** list at the top of the Layers panel shows them. Click an object to paint it. The layers below it,
  the UV editor and the bakes are that object's.
- **Double-click** another object in the 3D view to paint it instead. **/** shows only the object you paint.
- The **Object tool (W)** moves, turns and scales objects. *Export Model* writes the whole scene into one file.

![A scene of two objects: Suzanne and a hat, each with its own layers](docs/manual/img/scene_objects.png)

### Paint the sculpt, then bake it down to the low-poly

1. Open the high-poly model and paint it, where the detail is.
2. Make a low-poly with Patina's retopology (the **Retopo** tools on the left), or bring your own.
3. **Bake › Bake Down to a Low-Poly Model…** moves every layer onto the low-poly. The high-poly's shape goes into the
   normal map and the ambient occlusion.
4. The **Bake-Down Check** view marks the places worth a second look.

### Use your own brushes and materials

- **Brushes:** put images (PNG, JPEG, TGA, BMP, GIF, PSD or EXR) or Photoshop `.abr` files in your brushes folder.
  Each folder inside it becomes a group in the Brushes panel. New files show up by themselves within a few seconds.
  **Import brushes…** on the Brushes panel copies files there for you.
- **Scanned materials:** *File › Import Material Folder…*, or drop a folder on the window. Patina knows the file names
  of ambientCG, Poly Haven, Quixel and Substance exports.

| | Linux | Windows |
|---|---|---|
| Your materials and brushes | `~/.local/share/patina/user` | `%LOCALAPPDATA%\Patina\user` |
| Settings and window layout | `~/.config/patina` | `%APPDATA%\Patina` |
| Autosaves and the Blender exchange | `~/.cache/patina` | `%LOCALAPPDATA%\Patina\cache` |

### Make a model game-ready

![From download to game-ready: Mesh Check, collision and lightmap UVs](docs/readme/game-ready.jpg)

- **Mesh › Check Mesh…** finds holes, flipped faces, open seams and loose parts, then mends them in one click.
- **Mesh › Reduce Polygons…** lowers the triangle count without breaking the textures, and makes levels of detail.
- **Mesh › Collision…** and **Mesh › Lightmap UVs…** make collision shapes and a second UV map for baked lighting.
- **File › Export Textures…** (Ctrl+E) has presets for Blender, glTF, Unreal (ORM, DirectX normal) and Unity (mask map).
- **File › Batch Process…** runs a recipe on a whole folder of models in the background: mend, reduce, texture and
  export. The originals are never changed.

### Use Patina Web

Open it with *Help › Patina Web*, or open `web/index.html` from the download (on Linux after `install.sh`:
`~/.local/share/patina/web/index.html`). It needs no server and no internet connection. To put it online, copy the
`web` folder to any static web host.

To get the newest material library, extract `patina-<version>-web-library.7z` into the folder that holds Patina's
`web` folder, over the old one.

### Let an AI agent drive Patina

Patina is MCP ready. An agent can open models, paint, bake, fix UVs, render and export, in the window you are watching
or in a hidden Patina.

```sh
# Claude Code on Linux
claude mcp add patina -- ~/.local/bin/patina --mcp
# Claude Code on Windows (PowerShell)
claude mcp add patina -- "$env:LOCALAPPDATA\Programs\Patina\patina-cli.exe" --mcp
# the Claude desktop app (then restart it; on Windows: patina-cli.exe --setup-claude)
patina --setup-claude
```

Other MCP clients take the same command in their JSON configuration:

```json
{ "mcpServers": { "patina": { "command": "/home/you/.local/bin/patina", "args": ["--mcp"] } } }
```

The same commands work as JSON lines on `127.0.0.1:7860`, in the in-app Console, and over HTTP
(`patina --headless --http`). [docs/COMMANDS.md](docs/COMMANDS.md) lists all of them.

```
patina [model or project]             # open a model (.glb .gltf .fbx .obj .stl .3mf .ply) or a .patina project
patina --headless [--port 7860]       # the command server, no window
patina --mcp                          # MCP over standard input and output
patina run job.json --set name=value  # run a job file, then exit
patina call get_state                 # one command
```

On Windows, use `patina-cli.exe` for these. It is the same program as a console app.

## Gallery

<table>
  <tr>
    <td width="33%"><img src="docs/manual/img/island_made.png" alt="The Island brush"><br><sub><b>The Island brush.</b> Paint a part, press Enter, and it is one UV island.</sub></td>
    <td width="33%"><img src="docs/manual/img/bakedown_compare.png" alt="Bake down"><br><sub><b>Bake down.</b> The painted high-poly and the low-poly it was baked onto.</sub></td>
    <td width="33%"><img src="docs/manual/img/pt_traced.png" alt="Path traced view"><br><sub><b>Path traced view.</b> Polished gold, with real reflections.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/manual/img/retopo_preview.png" alt="Retopology"><br><sub><b>Retopology.</b> A preview of the quads before you make them.</sub></td>
    <td><img src="docs/manual/img/face_sets_view.png" alt="Face sets"><br><sub><b>Face sets.</b> Named groups of faces to hide, fill, mask or paint inside.</sub></td>
    <td><img src="docs/manual/img/model_textures.png" alt="Textures from the model"><br><sub><b>Textures from the model.</b> A model opens with the textures it came with, as a layer.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/manual/img/smart_materials.png" alt="Smart materials"><br><sub><b>Smart materials.</b> Rust, moss, worn paint and more in one drop.</sub></td>
    <td><img src="docs/manual/img/blender_material_library.png" alt="Blender library"><br><sub><b>In Blender.</b> The material library in Blender's Asset Browser.</sub></td>
    <td><img src="docs/manual/img/web_overview.png" alt="Patina Web"><br><sub><b>Patina Web.</b> The painter in a browser, offline.</sub></td>
  </tr>
</table>

## What's new

The full list of changes is in [CHANGELOG.md](CHANGELOG.md), and *Help › What's New* shows it in the app.

<!-- changelog: filled from CHANGELOG.md by scripts/readme_changelog.py -->
### 1.2.29 (2026-12-12)

#### Added

- **Standard File menu shortcuts.** `Ctrl+N` starts a new project (with the primitive shapes under `File › New Shape`),
  `Ctrl+Alt+E` opens `Export Model...`, and `Ctrl+R` reloads the mesh from disk while keeping your layers. Modifier-key
  File shortcuts (`Ctrl+N`, `Ctrl+O`, `Ctrl+S`, `Ctrl+Shift+S`, `Ctrl+Alt+S`, `Ctrl+E`, `Ctrl+Shift+E`, `Ctrl+Alt+E`,
  `Ctrl+R`, `F12`, `Ctrl+Q`) now also work while a non-modal text box (such as a search field) has focus.
- **Keyboard shortcuts in confirmation prompts.** In the unsaved-changes prompt (`New`, `Open`, `Quit`...), press `S`,
  `Ctrl+S` or `Enter` to **Save**, `D` or `N` for **Don't Save**, and `C` or `Esc` to **Cancel**. Confirmation dialogs
  across mesh reload (`U` / `N` / `A`), autosave recovery (`R` / `S` / `D`), removing an object (`R` / `C`), dropping a
  model (`A` / `O` / `C`), retopology (`U` / `C`), errors (`Enter` / `Esc`) and saving a smart material (`Enter` / `Esc`)
  all accept keyboard shortcuts too.

#### Fixed

- Quitting with unsaved changes now uses the same centered prompt as `New` and `Open`, and finishes quitting after
  `Save As` on an untitled project.
- App shortcuts no longer fire behind an open modal dialog, duplicate native file dialogs cannot be opened on top of one
  another, opening or starting a project closes the Welcome window, and `Esc` closes `Export Model` and `Batch Process`.

<details>
<summary><b>1.2.28 (2026-12-12)</b></summary>

#### Added

- **Size and move the pattern while you fill.** With the Fill tool, hold Shift while you drag to size the material's
  pattern instead of turning it: drag to the right to make it bigger, to the left to make it smaller. Hold Alt during
  the drag to move the pattern: the part under the pointer moves with it. You can switch between turning, sizing and
  moving as you drag, and each picks up where the last left off. Turning and sizing keep the pattern still where you
  pressed. Ctrl gives steps in each. Esc puts all three back.
- **Position** under Scale in the brush panel: where the pattern sits, in repeats.
- **MCP:** `fill` takes `drag_sets` (`rotation`, `scale` or `position`) with `drag_to`. `set_paint_material` lists
  `offset`, the Position.

#### Fixed

- While a pie menu is open, Esc closes only the pie without dismissing floating windows behind it; hover, scroll wheel,
  global shortcuts and right-click slider typing stay paused, and pressing another pie's key switches straight to it.
- In the Guided and Blender layouts, the mode pie highlights only the current step's mode, leaves distraction-free mode
  when switching to UV Edit, Texture & Bake or Retopology, and keeps the Object gizmo active in Object Mode on the Model
  step.

</details>

<details>
<summary><b>1.2.27 (2026-12-09)</b></summary>

#### Added

- **Ctrl+Tab, the mode pie, as in Blender.** Hold Ctrl+Tab, point and let go, or tap it and click, to switch what you
  are working on: Object Mode (left), UV Edit (right), Texture Paint (up), Texture & Bake (down), Polygon Fill, UV Seams,
  Retopology and UV Island. It opens wherever the pointer is, over the UV editor or the layers too, and a click on one
  of its items never reaches the panel under it. In the Guided and Blender layouts each mode goes to its step. Ctrl+Tab
  no longer moves between the docked panels.
- **V selects faces in the Blender keymap.** Select faces had no key there, because S samples the color. Saved
  keymaps that still have it unset get V; the UV Toolkit's Select, Seams and Island buttons show their keys too.
- **MCP:** `pie_menus` lists the mode pie (`mode`) and its key; its items are `workmode.*`.

#### Fixed

- In the Patina keymap, a Tab let go after Ctrl no longer stays held down inside the app.

</details>

<details>
<summary><b>1.2.26 (2026-12-09)</b></summary>

#### Added

- **Cotton and wool, yarn by yarn.** A new cloth generator draws woven and knitted fabric one yarn at a time: plain
  weave, oxford, twill, herringbone, hopsack, felt, jersey knit and rib knit, with the twist of each yarn, a brushed nap
  and heathered flecks. Nineteen new materials use it: cotton poplin, muslin, oxford, chambray, twill, duck canvas,
  flannel, jersey and rib knit, and wool suiting, flannel, herringbone and Donegal tweed, melton, felt and merino
  jersey.
- **Hair, strand by strand.** A new hair generator draws each strand, in locks: straight, wavy, curly (spiral
  ringlets) and coily (tight coils with frizz), with lighter ends and evenly scattered gray strands. Eleven new hair
  materials use it (black, dark brown, platinum, chestnut, auburn, honey blonde, salt and pepper, ombre, red and brown
  curls, black coils), and two fine hair cards have twice the strands.
- **Neutral materials: the exact color you pick.** 49 materials now come in a gray Neutral version made to be
  colored: 40 fabrics, the hair, the hair cards and satin. With a Neutral material, the paint material settings show
  **Color** at the top instead of Tint, and the material comes out the color you pick, on average, with its own
  light and dark parts around it. Patina measures each material's brightness and makes up for it, so ordinary colors
  match within a few levels out of 255. Very light colors come out a little darker than picked.
- **Sharper fine materials.** A material can bake at a larger size than the library's usual 1024 pixels. The new
  cloth and hair materials bake at 2048, so the yarns and strands stay sharp.
- **MCP:** `create_material` takes `neutral` (show Color and match it) and `bake_size` (up to 4096).

</details>

<details>
<summary><b>1.2.25 (2026-12-09)</b></summary>

#### Added

- **Aim a fill by dragging.** With the Fill tool, press on the model and drag: the material turns so its pattern runs
  along the drag, and the faces show the material exactly as the fill will lay it down while you drag. Let go to fill.
  Hold Ctrl to turn in steps of 15°, and press Esc or right-click to stop without filling. A plain click fills as
  before. This works with every Pattern (UV, Tri-planar and From the view).
- **You can see Smoothing on the cursor.** With Smoothing on, the paint trails the pointer, and the cursor used to stay
  on the pointer, so the paint seemed to lag for no reason. Now, between strokes, a dashed ring round the pointer shows
  the Smoothing distance. During a stroke the brush circle sits where the paint actually lands, with a line from it to
  the pointer, like a rope you pull. This works in the 3D view and in the UV editor.
- **The model's swatches.** Every material setup you paint or fill with is kept with the model: the material, its
  Pattern, Scale, Rotation and whether it follows the stroke, or the flat color. They are in the material library's
  new **This model** tab, newest first. Click one to paint with it exactly as it was, or right-click it to add it as a
  fill layer or forget it. The same setup used again moves to the front instead of being added twice. The swatches are
  saved with the project.
- **Five steps in the Guided layout.** The steps are now Model, UVs, **Texture & Bake**, Paint and Export. *Texture &
  Bake* is where you choose the texture size and whether each material slot or UDIM tile gets its own texture, then
  bake the surface maps. In the Paint step the brushes and every brush setting are on the left, the materials along
  the bottom and the layers on the right.
- **The UV Toolkit.** The UVs step (and the UV Toolkit panel in the other layouts) has every UV tool in four sections:
  *Cut & Seams*, *Unwrap & Flatten*, *Orient, Align & Pins* and *Pack & Texel Density*, with a summary at the top (the
  islands, the seams, how much of the square is used, overlaps and faces without UVs). New tools line islands up
  (left, right, top, bottom, center) and space them out evenly across or down.
- **Handles in the UV editor.** Turn on *Handles* to move, turn and scale the selected islands by dragging, with a
  readout of the change. Ctrl turns in steps of 15°, and right-click or Esc cancels.
- **The Blender layout's left side panel.** A side panel on the left has tabs for the Brush Studio, Colors, the scene
  and lighting, the Blender link and the material editor.
- **+Fill and +Mask on the materials.** Hover a material in the library to add it as a fill layer or as a mask in one
  click.
- **The status bar shows the shortcuts** for the tool you are using, and the tool strip can show only the tools for
  the step you are on in the Blender layout (right-click the strip and choose *Only the Tools for This Step*).
- **The Graphite theme**, a neutral charcoal theme with a blue accent (Edit › Preferences › Display › Theme).

#### Changed

- **Every brush setting is in one place.** Settings that change how the brush paints used to be spread over the bar
  above the 3D view, the tool strip and several parts of Properties, and some of them overlapped. Now they are all in
  one brush panel, in the order you need them: *Brush*, *Size and strength*, *Material*, *Rotation*, *Where it paints*,
  *Symmetry*, *Channels*, *Pen and smoothing* and *Stencil*. The panel is **Properties** in the Full layout, **Brush
  Studio** on the left in the Blender layout, and the left column of the Paint step in the Guided layout. It also has
  the brush presets at the top, so picking a brush and setting it up happen in the same place. The bar above the 3D
  view keeps only the chosen tool's own controls, Solo, the view mode and the overlays. Hover over a setting to see
  what it does.
- **Brush rotation and Material rotation, side by side.** *Follow path* is now **Brush rotation** (the tip turns along
  the stroke) and *Follow the stroke* is now **Material rotation** (the material's pattern is laid along the stroke).
  They sit next to each other in the *Rotation* section, each with its angle, and each explains itself on hover.
  Material rotation's *Rope* and the brush's *Lazy mouse* were the same thing; they are now one setting, **Smoothing**.
- **Where the brush paints is three plain questions.** *Projection* is **From the view** or **On the surface** (the UV
  projection was the same as painting in the UV editor and is gone from the 3D view; older presets that used it paint
  from the view). **Paint hidden surfaces** replaces *Occlusion* and *Backface culling*: **No**, **Behind folds** (also
  surfaces just behind the one in front, up to **Fold depth** brush widths, such as the inside of pleats) or **All the
  way through**. **Keep the stroke inside** replaces the topology, island, texture set and face set locks, which could
  be on together and fight: it holds one choice, the part, the UV island, the texture set or the face set.
- **A stroke kept inside a UV island paints the whole island.** Other mesh in front of the island no longer blocks the
  brush or takes paint: the stroke stays on the first island the brush hits, even where more of the model is in front.
- **One Scale for every pattern.** A material's Scale used to mean repeats per object unit in Tri-planar, per UV square
  in UV and per view height when projected from the view, so the same number gave three different sizes. Now Scale 1
  is one repeat as wide as the whole UV square at the model's average texel density, in all three, and a pattern keeps
  its size when the texture resolution changes. Scale has no upper limit any more: drag up to 100 or Ctrl+click and type
  any number. Projects, smart materials and presets from before are converted when they are opened, so they look the
  same as before, and the conversion is not an undo step.
- **The layer and mask panels use the same words.** Their *Projection* (Tri-planar, UV, Screen) is now *Pattern*
  (Tri-planar, UV, From the view), as in Properties.

#### Fixed

- A fill with the From the view Pattern used the view of the last brush stroke instead of the current view, so its
  pattern could come out fanned or stretched.

#### MCP

- `set_brush`: `hidden_surfaces` (`no`, `behind_folds`, `through`), `fold_depth`, and `keep_inside` (`none`,
  `connected`, `island`, `texture_set`, `face_set`). The old `occlusion` and `lock_*` arguments still
  work and map onto these; replies still include `lock_topology`, `lock_island`, `lock_set` and `lock_face_set`.
  `projection` is `screen` or `surface` (`uv` is read as `screen`). `lazy_radius` is the Smoothing.
- `set_paint_material`: `scale` is in the new meaning and has no upper limit. `follow_rope` sets the brush's
  Smoothing.
- New brush preset `behind_folds`; the `uv_brush` preset is gone.
- `fill`: `drag_to` [x, y] (with `point`) aims the fill as a drag from `point` to `drag_to` does, and the reply gives the
  `rotation` it used.
- New `model_swatches`: lists the model's swatches; `use` paints with one and `forget` removes one.

</details>

<details>
<summary><b>1.2.24 (2026-12-07)</b></summary>

#### Changed

- **The UV editor stays open while you paint.** In the Guided and Blender layouts, picking a paint tool after a UV
  tool used to take the UV editor away. Now it stays beside the 3D view on the Paint step, so you can watch the
  texture while you paint on the model. A small close button in its top right corner takes it away; *UV › Keep the UV
  Editor While Painting* brings it back, and Patina remembers your choice. MCP: `open_window {window: "uv_editor"}`.

</details>

<details>
<summary><b>1.2.23 (2026-12-07)</b></summary>

#### Fixed

- **Stretched burst in a polygon fill after a Follow Stroke stroke.** With the paint material set to follow the
  stroke, a polygon fill made after a paint stroke laid the material along that stroke's path wherever the stroke had
  been, so a burst of hyper-stretched pattern showed in the middle of an otherwise even fill. A fill has no path: it
  now lays the material the way its mapping says, everywhere.

</details>

<details>
<summary><b>1.2.22 (2026-12-06)</b></summary>

#### Added

- **See the paint material before you paint.** With the Paint tool over the model, the brush circle shows the paint
  material as the stroke would lay it down there: its pattern at the Scale and Rotation you set, and only as sharp as
  the texture can hold it. A pattern too fine for the texture shows as the blur it would paint as. While you drag
  **Scale** or **Rotation**, the whole model shows it until you let go, and the new **pin** beside them keeps it on
  the whole model. Under Scale, a readout says how big one repeat of the pattern is on the model, how many texels of
  the texture it gets (measured under the brush) and how much of the material's detail those keep. **Sharpest
  Scale** sets the finest Scale the texture still keeps sharp. A fill layer's settings show the same numbers. On by
  default (Preferences › Features: *See the paint material before painting*). MCP: `paint_material_scale {faces,
  selection, fit}` reads the numbers (and with `fit` sets the Scale), and `set_paint_material {preview_on_model}`
  pins the preview, so `render_view` shows it.

#### Fixed

- **Speckled lines along stroke, fill and island edges with a fine pattern.** Paint, fill layers and mask effects
  picked the material's level of detail from the GPU's own derivatives, which are undefined beside texels that skip
  the work. Along the edge of a stroke, a polygon fill or a UV island, a texel could then read the pattern at full
  detail inside an even blur, which left a dotted streak. Each texel now takes its level of detail from its own
  footprint on the surface, so the edge looks like the inside.

</details>

<details>
<summary><b>1.2.21 (2026-11-30)</b></summary>

#### Added

- **Retopology: Outside only.** For models made by AI generators (TRELLIS, Pixal3D and the like), which are often a
  thin shell all round, and for layered clothing. A new **Outside only** check box in the Retopology window makes the
  quads cover only what is seen from outside: the hidden inside of a hollow model and the back of each layer lying on
  another surface (a tie over a shirt, a collar flap, a skirt over the legs) are left out. Each layer then gets quads
  of its own and keeps its edge, instead of folding flat into what it lies on and tearing its colors in the bake.
  **Use as Model** bakes from the kept faces only, and takes the outermost layer where two lie within the bake's
  reach. The quads go to half as much surface, so ask for about twice the quads per m² for the same count; they have
  open edges where the left-out parts were. **Layer gap** (1 quad by default, 0.1 to 4) sets how thick a layer can be.
  Off by default; kept with the model. MCP: `retopo_outside_only {on, layer_gap}`.

</details>

<details>
<summary><b>1.2.20 (2026-11-25)</b></summary>

#### Added

- **Curvature map export.** Once curvature is baked (Bake menu, or `bake_mesh_maps`), Export Textures writes it as
  `<name>_curvature.png` (`Curvature` for the Unreal and Unity presets), next to the AO. It's an 8-bit grayscale data
  map, not sRGB (set it to Non-Color in Blender): 0.5 is flat, lighter is convex edges, darker is concave creases.
  A new **Curvature** check box in the export window turns it off. Export Model writes `<name>_curvature.png` beside
  the .obj, .gltf or .glb too (glTF has no place for curvature, so a .glb keeps it as a file beside it).
  MCP: `export_textures {include_curvature}` (default true).

</details>

<details>
<summary><b>1.2.19 (2026-11-14)</b></summary>

#### Added

- **Solo: show one piece of the model alone, and paint only it.** Hover over a piece and press **Shift+H** to show it
  alone (press again to show everything). **H** hides the piece under the pointer and **Alt+H** shows everything, as
  in Blender's sculpt mode. The **Solo** button on the viewport bar turns on a picker: the piece under the pointer
  lights up, a click shows it alone, Shift+click shows it too and Ctrl+click hides it (Esc when you're done). A piece
  is a UV island by default, or a connected part, a material slot or a face set, chosen in the bar over the 3D view.
  That bar also has Invert and Show All.
  Hidden faces take no paint from any brush, projection mode or fill. They don't block the brush from what's behind
  them, so lashes, hair cards, the inside of a collar or a sleeve's underside are easy to reach. Renders and exports
  keep every face. What's hidden is one undo step and is saved with the project. Islands stacked on the same texels
  still share paint there, since the pixels are the same. MCP: `solo` (and `solo_pieces` in `get_state`).

</details>

<details>
<summary><b>1.2.18 (2026-11-01)</b></summary>

#### Changed

- **Follow the stroke works in every projection mode.** With **Surface 3D sphere** the material follows the stroke
  along the model's surface, so it reaches into cracks and under other parts. With **UV space**, and in the UV
  editor, it follows the stroke across the texture. It was Screen only.

</details>

<details>
<summary><b>1.2.17 (2026-11-01)</b></summary>

#### Fixed

- **Follow the stroke turns smoothly.** The pattern stepped at every dab round a turn, even a long sweeping one, which
  showed as stairs in a material with many lines. Each texel now takes its place from the nearest point on the
  stroke's path, so lines run on smoothly round a curve. The stroke's end no longer smears into one stretched stripe.

</details>

<details>
<summary><b>1.2.16 (2026-11-01)</b></summary>

#### Added

- **Follow the stroke.** In the Brush panel's **Paint material** section, this lays the material along the stroke like
  a ribbon. Where the stroke turns on screen, the pattern turns with it, so stripes, planks or stitches follow a curve.
  The stroke trails the cursor on a rope (a lazy mouse) so the turns stay smooth, and **Rope** sets how far it trails.
  **Rotation** turns the pattern on top. It works with the Paint tool and the Screen projection. MCP:
  `set_paint_material` `follow_stroke` and `follow_rope`.

#### Changed

- **The material ball turns with the Rotation.** The Paint material's ball shows the pattern turned as the Rotation
  slider turns it, so you see which way it will lie before you paint.
- **Send to Blender and Auto-Send are on the menu bar.** They were in the Blender menu. **Auto-Send** is filled while
  it is on. Both work once a Blender object is linked.

</details>

<details>
<summary><b>1.2.15 (2026-10-31)</b></summary>

#### Fixed

- **Opening the Paint workspace no longer freezes the window.** The shelf's pictures are read in the background now,
  and a tile shows a spinner until its picture is ready. Before, the shelf read every brush image in one frame: a
  brushes folder of 610 images froze Patina for about 9 seconds. Big image materials froze it too, because each map
  was read whole for a small picture, two at a time: frames of over a second each.
  - Only the tiles on screen are read.
  - A brush's picture is a small copy (128 pixels). 610 brush images take about 13 MB of graphics memory instead of
    about 820 MB. The full tip is read when you paint with it.
  - The same goes for the Materials, Smart and Brushes panels of the other layouts, the Paint material and fill
    material pictures, a Pattern mask's material, and the layer thumbnails.

#### Changed

- **The asset shelf's catalog list can be made wider.** In the Blender layout, drag the border between the catalogs
  and the tiles. Patina remembers the width.

</details>

<details>
<summary><b>1.2.14 (2026-10-27)</b></summary>

#### Changed

- **The brush cursor shows the opacity.** The dots inside the tip's outline thin out with the brush's opacity: at 0.2
  a fifth of the dots it shows at 1. With **Pressure: opacity** on, they thin out as you press lighter. The outline
  stays at any opacity. Also in the UV editor's paint mode.
- **The dials draw the brush's tip, not a circle.** With the Blender keymap, **F** draws the tip's outline at the size
  you set, **Ctrl+F** turns it as you go round, and **Shift+F** thins its dots as you lower the opacity, all live. The
  value now sits under the tip, so a small brush isn't hidden behind it. **Preferences › Features › The brush cursor
  shows the tip** off brings back the circles.

</details>

<details>
<summary><b>1.2.13 (2026-10-27)</b></summary>

#### Added

- **A brush for each tool.** Paint, Erase, Blur, Clone and Smudge each keep their own brush: its tip, size, hardness,
  flow, spacing and dynamics. A jar or grunge tip on Paint no longer comes along when you switch to Erase.
  - A tool used the first time starts from a plain round brush (Basic Hard; Basic Soft for Blur and Smudge) at the
    size of the brush you had.
  - The pen's eraser end erases with the Erase brush.
  - The Brush panel says whose brush it shows ("The Erase tool's brush"). Patina remembers every tool's brush.
  - It is on by default. **Preferences › Features › A brush for each tool** turns it off: one brush for every tool,
    as before.
  - MCP: `set_brush` `tool` changes another tool's brush, `get_state` `tool_brushes` lists them, and `paint_stroke`
    `tool` uses that tool's brush.
- **The brush cursor shows the tip.** Over the 3D view and the UV editor's paint mode, the cursor is the outline of the
  brush's tip, turned and squashed as the dabs are, instead of a circle. Inside it, a dither shows where the brush
  paints and how it fades: a soft brush thins out toward its rim, a hard one stays dense to the edge. A thin dark ring
  keeps the outline readable on light models. **Preferences › Features › The brush cursor shows the tip** brings back
  the circle.

</details>

<details>
<summary><b>1.2.12 (2026-10-25)</b></summary>

#### Added

- **Patina in 5 Minutes**, a guided tutorial that comes with Patina. It has sixteen short chapters with real
  screenshots: connect Blender and Claude, import, add objects, unwrap, bake, paint layers, brushes, your own materials,
  smart materials and export. Each chapter shows the long way and the pie, and Play runs it like a short video.
  - The welcome window has one button that opens it in your browser. The **x** beside the button hides it for good.
  - It is always in **Help › Patina in 5 Minutes (Tutorial)** and in the command palette.
  - The manual's first page links to it. MCP: `open_window` `tutorial`.

</details>

<details>
<summary><b>1.2.11 (2026-10-25)</b></summary>

#### Added

- **Frame the selection in the 3D view**, as Blender's View Selected: the selected faces fill the view, or the whole
  model when nothing is selected. It's **Shift+F** in the Patina keymap and **Numpad .** in the Blender keymap
  (Numpad . framed the whole model before). It's also in the view pie (**Z**, down right) and the View menu, as
  **Frame the Selection**. MCP: `frame_object` `selection`.

#### Changed

- The view pie's down-right item is now Frame selection. The retopology preview it had is still on the bar over the
  3D view and in the View menu.
- The manual's pie menus section now says "radial menus" too, so a search for either finds it.

</details>

<details>
<summary><b>1.2.10 (2026-10-25)</b></summary>

#### Added

- **A pin for the Properties tabs** (Blender layout): the pin above the tabs keeps the tab you chose when you pick a
  tool or a workspace. Unpinned, as before, the Select tool shows the Step tab and the Paint tool the Layer tab. MCP:
  `layout` `pin_properties` and `properties_tab`.
- **A** selects every face, or none when some are selected, in the 3D view with any tool, as in the UV editor.
  Before, it worked in the 3D view only with the Select and Island tools.

#### Changed

- **The Face Sets panel works like Blender's vertex groups.** A click on a set makes it the active set. Under the
  list, **Add Selection** and **Remove Selection** change its faces, and **Select**, **Deselect** and
  **Deselect All** change the selection. Each row has a trash button that deletes the set.
- A set whose faces all move to another set now stays, empty, with its name and color. Before, it disappeared, so
  **Create from Selection** seemed to rename and recolor it.
- Clearer names: **Create from Selection**, **Create Sets From...**, **Show by Color**, **Lock Face Sets** and
  **Show Only These Faces**. **Show All** is always under the Create buttons, and in each set's right-click menu too.
  MCP: `use_face_set` `deselect`.

#### Fixed

- **Linux install:** `install.sh` now installs every shipped data folder. Before, it copied only materials, the
  Blender add-on, Patina Web and the samples, so an installed Patina had no built-in smart materials, recipes, fonts
  or translations. Running the new `install.sh` adds them; your own library is left alone.

</details>

<details>
<summary><b>1.2.9 (2026-10-24)</b></summary>

#### Added

- **Red marks** (Retopology window › Show, and the arrow beside the Retopology preview button) hides the red crosses
  over the quads. Its tooltip says what they mark: parts too thin for the quads, tight spots patched where zones meet,
  and, with Mirror on, places where the two sides of the model differ. MCP: `retopo_view` `marks`.

#### Fixed

- **Retopology could take all the memory and close Patina.** A zone set to a high resolution over most of a big
  model (a million quads asked for) ran six tries side by side, each of up to 25 GB, and the live preview started it
  by itself when a project opened. The tries now share a memory budget: only as many run at once as fit, and a zone
  that can't fit at all is not tried; the window says why. A zone asking for more than 250,000 quads isn't tried
  either (QuadriFlow ran 20 minutes on one asking for a million and gave none): the window says to lower its
  resolution. The live preview doesn't start for more than 150,000
  quads (Make quads still makes them), and the window warns when the settings ask for that many. Memory freed after
  a build goes back to the system. MCP: `retopo_info` `quads_asked`.
- **The camera didn't move with the Note tool.** A middle drag, Alt + drag and the wheel did nothing while it was
  chosen. Now only a click on the model or on a pin goes to the notes.

</details>

<details>
<summary><b>1.2.8 (2026-10-24)</b></summary>

#### Changed

- **The bar over the 3D view is easier to read.** Each brush setting is one field with its icon inside it, filled up
  to its value, as Blender's sliders are; thin lines part the groups (the brush, its projection, the locks, the view).
  The icons stood apart from their sliders, so which icon went with which slider was hard to see.
- **Fields are narrower.** A slider or drop-down is at most about 13 characters wide, so its label sits beside it in
  wide panels (they took 65% of a panel's width).
- **The Blender layout's workspace tabs have their steps' colors again**, as the Guided layout's steps, and so do the
  tool groups in its tool strip.
- **Material Edit** is a tab of the Blender layout's sidebar, beside Brush, Colors, View and Blender. The Material
  Editor's window opened behind the layout there.
- With names beside the icons, the tool strip of the Blender and Guided layouts is as wide as the names need. A
  docked strip that is narrower shows the icons alone instead of names too small to read.
- The Outliner says the layers are the object's, for all of its texture sets (each layer paints every set).

#### Fixed

- **The layer buttons ran off the panel** with names beside the icons. They go on to a new row now.
- **Retopology: a change remade the whole model.** "Only the quads near a change" made new quads on the whole model,
  then kept them only near the change, so every edit cost a full build (19 s on a head, up to a minute and more on a
  body). The new quads are now made only on the part of the model round the change: on a 190,000-face character, a
  zone line drawn after the first build updates in about 1 second instead of 21. Builds also ask for the number of
  quads that worked last time, so most need one pass instead of two.

</details>

<details>
<summary><b>1.2.7 (2026-10-24)</b></summary>

#### New

- **A Blender layout.** Besides Guided and Full, the switch at the right of the menu bar (and *Edit › Preferences ›
  Display*, the Welcome window, the command palette) has *Blender*: Patina arranged as Blender arranges its editors,
  with every panel and button of the Full layout.
  - The five steps are workspace tabs in the menu bar, each with its mark (done, needs a look, to do). A step brings
    up its tools and its own panel; UVs puts the UV editor beside the 3D view, as Blender's UV Editing workspace, and
    Paint the asset shelf under it, as Texture Paint. A tool of another step brings that step up.
  - The tools stand at the 3D view's left. Its sidebar is at its right, with vertical tabs as Blender's N panel:
    Brush, Colors, View (the base material and the lighting) and Blender. The chosen tab again closes it.
  - At the right, the Outliner: the objects, and under the active one its texture sets (a click shows one in the UV
    editor) and its layers, with the layer buttons, folders, drag and drop and a search. (The layers paint every
    texture set of their object, so they sit beside the sets, not in each one.)
  - Under it, the Properties editor, with a column of icon tabs: the step's own panel (the Guided layout's, with its
    Next button), Object, Layer (the selected layer's settings), Texture Set, Face Sets, Retopology, History, Notes and
    Console.
  - The asset shelf lists its catalogs at its left: the material categories, the smart materials and masks, the
    brush categories.
  - The borders between the areas are dragged to resize them, and the sizes and tabs are kept. The Full layout's own
    arrangement is left as it was. Claude uses `layout` with `mode: "blender"`; `step` then picks the workspace tab.
- **A Vivid Dark theme.** *Edit › Preferences › Display › Theme*: Patina's own gray and copper, or Vivid Dark, the navy
  and cyan of KDE Plasma's Vivid-Dark-Global-6, with rounder corners. It matches the "Vivid Dark" Blender theme, so
  Patina and Blender look alike side by side. The chosen tool, icons, pie menus, the brush size circle, selections and
  drop marks follow the theme, and so does the UV editor round the texture. Claude uses `layout` with `theme`.

#### Changed

- **One UV menu, the same everywhere.** UV in the menu bar, the UV editor's More button and its right-click menu
  had grown apart: the same command had another name or place in each, and some were only in one. Now all three are
  the same menu, in the same order, with the same names (the right-click menu adds Move, Rotate and Scale at the
  top). With faces selected, the commands work on their islands; with nothing selected, on every island.
- **The same menu everywhere, for the other menus too.** The menu bar's View and the 3D view's right-click View
  are now one menu (they named the same commands differently, "Frame mesh" and "Frame the model", and each had
  options the other didn't). The new-layer list is the same in Edit › New Layer, the Layers panel's right-click
  menus and the Add menu: five lists had grown apart, some with the adjustment layer, the white mask, baked maps or
  smart materials and some without. The 3D view's right-click menu had two Select menus; now it has one, with the
  same items as the UV editor's Select. Menu items are in Title Case everywhere, as in the menu bar and Blender.
- **Mirrored Halves › Mirror the Selection's UVs (X)**: with faces selected, Mirror UVs stacks only their halves.

- **Undo keeps much more, in less memory.** Older undo steps are now compressed into RAM, while the latest ones stay
  on the graphics card for instant undo. *Edit › Preferences › Undo* sets the number of steps, the RAM undo may use
  (default: a quarter of your computer's memory, 1 to 8 GB), and how much stays on the graphics card. Past the RAM
  limit, the oldest steps are dropped. Undo is never written to disk, to spare your SSD. Claude uses
  `undo_settings`.

#### Fixed

- **On a big model, only the latest UV edit could be undone.** With "Keep paint" on, a UV edit copies every layer:
  4.9 GB for a character with seven texture sets. Each object's history could hold 1 GB on the graphics card, so every
  UV edit pushed out the one before. Now that copy is compressed to about 131 MB, and the steps before it stay. The
  limit also covered each object separately, so a scene of eight objects could hold 8 GB of graphics memory; it now
  covers them all together.
- **"Select the Other Half" was grayed out for a face unwrapped in two halves.** It only knew halves stacked on each
  other. Now it adds the mirror image of the selection by the model's symmetry, wherever it is in the layout (whole
  islands when you selected whole islands). It is also in Select › The Other Half. Claude uses `select_faces` with
  `mode: "mirror"`.
- **UV commands that changed nothing said they had done it.** Orient Upright on an island that was already upright
  said "Oriented upright", and Relax on a relaxed island said "Relaxed". Now they say "Already upright: nothing
  turned" or "Already relaxed", and make no undo step (with "Keep paint" on, each step copied every layer).
  `uv_orient` and `uv_relax` return `changed`.

- `patina --mcp` ignored the stop signal (SIGTERM, or Ctrl+C) while it waited for its client. Only closing its input
  or a forced kill ended it. Now the stop signal ends it too, with its own hidden Patina and when it drives a window. It also ends while its hidden Patina is
  still starting (which can wait a long time when the graphics driver is busy).

#### Blender add-on 0.14.1

- **"Send to Blender" was refused after the mesh changed in Blender, even when Patina hadn't changed a UV.** The
  add-on said "Patina changed its UVs ... Patina sent 60930 loops but ... has 60916" and kept the old textures. Now,
  when Patina sends back the UVs it was given, the textures load: they fit every face you didn't change. A warning
  says the mesh changed, and that sending it to Patina again paints the changed faces too (the paint carries over).
  When Patina did change the UVs, the textures still wait, as before.

</details>

<details>
<summary><b>1.2.6 (2026-10-23)</b></summary>

#### Fixed

- **Blender got another model's UVs, and textures sent from Patina never arrived.** When Claude Desktop (or another
  MCP client) started `patina --mcp` before any Patina window was open, that hidden Patina took port 7860. A Patina
  window opened afterward moved to 7861, which is the port Blender's add-on listens on. So Blender's requests went to
  the hidden Patina, which answered with its startup sphere: "Patina sent 8064 loops but ... has 60993". And the
  window's "Send to Blender" reached itself: "unknown command 'patina_textures_updated'". Now:
  - the hidden Patina of `patina --mcp` leaves the port free, and its tools switch to a Patina window as soon as one
    is open;
  - a window that finds its port busy never takes 7861;
  - a Patina asked for an object it has no link to says so, instead of sending its own object's textures and UVs.
- The manual's tip for two windows suggested `--port 7861`, Blender's port. It says `--port 7862` now.

</details>

<details>
<summary><b>1.2.5 (2026-10-23)</b></summary>

#### Fixed

- **A brush set to UV projection could stop painting.** After a few strokes, or after the camera moved, strokes
  in the 3D view put nothing on the layer, and the status line said "Nothing to paint". A fill or a Screen stroke
  made it work again until the next camera move. Such a brush checks which spots the camera sees, but Patina drew
  the picture of the view it checks against only for Screen brushes, so it used an old one. It draws it for these
  brushes too now.
- **Symmetry needed the camera to see both sides.** With a Screen or UV brush, a mirrored copy the camera couldn't
  see (facing away, or off screen) was left out, or it landed on whatever the view showed at that spot, like an
  eyelid's copy on the nose. Those copies now go straight onto the model's surface, so the mirror follows the model,
  not the view.
- "Nothing to paint" no longer shows after a stroke that did paint with a library material.

</details>

<details>
<summary><b>1.2.4 (2026-10-22)</b></summary>

#### Fixed

- **The path tracer showed the triangles of smooth models where light grazes them.** Under a hard light, the line
  between light and shadow on a nose, a cheek or a shoulder ran in triangle-shaped steps, though the Lit view and
  Blender's viewport were smooth. This is the "shadow terminator" problem. Light was cut off at each flat triangle's
  own horizon, and shadow rays leaving the flat triangles hit their neighbors. Now light fades out at the smooth
  surface's horizon, and rays leave from the smooth surface the normals describe, as Blender's Cycles does. A normal
  map's light fades out smoothly too. Renders under soft light don't change.

</details>

<details>
<summary><b>1.2.3 (2026-10-22)</b></summary>

#### New

- **G, R and S in the Object tool**, as in Blender's Object Mode. With the pointer over the 3D view, G moves the
  object, R turns it about the line of sight and S scales it evenly. There's no handle to hit. X, Y or Z keeps to
  one axis, a typed number sets the amount (S 0.5 halves it), and Ctrl snaps. A click or Enter keeps the change as
  one undo step, and a right-click or Esc puts it back. The keys are in *Edit › Keyboard Shortcuts* for both keymaps.
  In the Object tool they come first: S doesn't pick the Select tool there.
- **A list view for materials**: a small picture, the name, and the category and library of each, in the
  Materials and Smart materials tabs.
- **A size slider for the material tiles** (Ctrl+mouse wheel over them does it too). Patina remembers the view and
  the size.

#### Fixed

- **Adding a model could replace the one you had.** After you opened a project, Patina still took it for the sphere
  it starts with. *Add a Model to the Scene* then put the new model in place of a one-object project, and a model
  dropped on the window opened instead of asking. Blender's *Add to the Patina Scene* replaced the scene too. Now
  only the untouched starting sphere gives way.
- **Material tiles ran off the side of the panel.** The panel didn't count the space around each tile or the
  scrollbar, so at some widths the last column was cut off. A long name could also widen its tile. The tiles fit now,
  and long names end with "...". The same fix applies to the smart materials, smart masks and brushes.

</details>

<details>
<summary><b>1.2.2 (2026-10-22)</b></summary>

#### Fixed

- **Hair cards, leaves and lace from OBJ and FBX files came in solid.** Many game assets keep their cut-outs only in
  the color texture's alpha, and their file says nothing about opacity. Patina now makes that alpha the Opacity
  channel of the layer *From the model* when it has see-through and solid parts, and the status line says so. An
  alpha that is even all over is left out, because some assets keep gloss there. For a model you already brought in,
  select it and use *File › Bring In the Model's Textures* again.
- **See-through parts drew in the wrong order.** Back layers of hair cards could land on top of front ones, and an
  object that was not the one you paint lost its see-through parts in front of the one you do. Every object's opaque
  parts are drawn first now, then the see-through parts, and the nearest layer of cards hides the ones behind it.

#### Changed

- The layer's *Opacity* channel box and its *Channel opacity › Opacity* slider explain themselves: the see-through
  channel and its strength, not the slider that says how strongly the whole layer shows.
- `import_model_textures` takes `color_alpha`: `"opacity"` always uses the color texture's alpha, `"ignore"` never.

</details>

<details>
<summary><b>1.2.1 (2026-10-22)</b></summary>

#### Fixed

- **Saving could close Patina.** A paint layer with clearcoat (painted with car paint, lacquer or another material
  that has it) made every save and every autosave stop the app.
- **Paint in the opacity, sheen and subsurface channels was lost on saving.** Since 0.26, a save wrote those channels
  of paint layers as empty images, so they were gone when the project was opened again ("could not restore channel
  sheen"). They are saved now. Paint saved that way before 1.2.1 can't come back; fill layers keep theirs, because
  they come from their material.
- A save that fails says why instead of closing Patina, and the autosave tries again later.

#### Changed

- Patina Web's material library is baked again with every build. 1.2.0's downloads had the library of 0.26, with its
  British names; 1.2.1's has the current one.
- The Linux download's `INSTALL.txt` names what the build needs: its glibc version and SDL 3. `install.sh` checks for
  SDL 3, and says so when the system's glibc is too old for the build.
- The install notes and the manual no longer name version 0.2.0 in their file names.
- A new README: download, install, your first texture, how-tos, and this change log from 1.0.0 on. The list of every
  feature moved to `docs/FEATURES.md`.

</details>

<details>
<summary><b>1.2.0 (2026-10-21)</b></summary>

#### New

- **Objects in a scene.** A project can hold several models, each an object with its own layers, texture set and
  undo history: a body, its clothes, its eyes, its hair. The **Objects** list over the layers shows them. Click one
  to paint it, and the layers below, the UV editor and the bakes are that object's.
- **File › Add a Model to the Scene** (Ctrl+Shift+I) adds a model file as an object of its own, where the file
  puts it. Its texture set gets as many texels per meter as the object already open, so small parts like eyes get
  smaller textures.
- **Files with several meshes** (glTF, FBX, OBJ) open as an object each. Files with more than 24 meshes (kits of
  many small parts) still open as one. The MCP command `open_mesh` takes `separate` to choose.
- **The Object tool** (W) moves, turns and scales objects with a gizmo in the 3D view. Arrows move along an axis,
  rings turn, handles scale, and Ctrl snaps. Press W again for the next of the three. Each drag is one undo step in
  that object's history. A click on another object picks it. *On the ground* and *Where it came in* are on the
  tool's bar.
- **Double-click another object** in the 3D view to paint it. A brush stroke that starts on another object does
  nothing and says which object it is. Objects in front of the one you paint hide it from the brush.
- **Local view** (/) shows only the object you paint. Each object can also be hidden from its row in the list.
- **The object's placement** (location, rotation, scale) can be typed in under the Objects list. Right-click a
  row to rename, copy, remove, frame or hide an object.
- **Blender: several objects at once.** With add-on 0.14, *Send to Patina* sends every selected mesh. The active
  one starts the scene and the others come in beside it. *Add to the Patina Scene* adds them to what is open.
  Objects come in where Blender has them (their `matrix_world`). Updates go to their own object, and *Send
  Textures to Blender* sends every linked object's textures.
- **Exports of the whole scene.** *Export Model* writes every object shown into one file. glTF gets a node per
  object, where it is. OBJ, STL and PLY get the objects' vertices moved into the scene. *Export Textures* can
  write every object's maps, each set named after its object.
- **The path tracer renders every object**, with each one's own textures, in the Path traced view and in renders.
- **Select faces in batches** with the Select tool, in the 3D view and the UV editor:
  - **Alt+click** by an edge selects the loop of quads across it (Blender's face loop).
  - **Ctrl+Alt+click** selects the ring along it. Shift adds to the selection.
  - **Connected** grows the selection to the whole connected parts.
  - **Flat region** grows it over the surface where it bends less than an angle you set.
  - Right-click › **Select** offers all of these, plus the UV island and the material slot, from the face under
    the pointer.
- **Face sets**: named, colored groups of faces, kept in the project, like Blender's sculpt face sets. The **Face
  Sets** panel (UV › Face Sets) has them:
  - **New from the selection**, or a set for each material slot, UV island or connected part.
  - **Click** a set to select its faces. The **eye** hides them from the 3D view, the brush and picking (renders and
    exports keep them).
  - Right-click a set to **show it alone**, **fill** it with the paint material, or **mask** the selected layer
    with it.
  - The **Face set lock** keeps a stroke inside the set it starts on. The **Face Sets** view shows each set in its
    color, on the model and on the UV layout.
  - Face sets follow their faces through a bake-down, a reduction and a remodeled mesh. Blender's sculpt face sets
    come in with the model (add-on 0.14).
- **Your own brushes.** Every image in your brushes folder becomes a brush: PNG, JPEG, TGA, BMP, GIF, PSD or EXR.
  Each folder inside it is a group in the Brushes panel, at the top. Photoshop brush files (`.abr`) there give a brush for each
  of their tips. Patina looks at the folder every few seconds, so a file you add shows up by itself.
  - **Import brushes...** on the Brushes panel, or a drop on it, copies files into the folder.
  - Tips are read the right way round: a dark shape on a light ground paints with the shape, as Photoshop, GIMP and
    Krita tips are made. So do a light shape on a dark ground and an image with transparency.
- **MCP:** `list_objects`, `add_object`, `select_object`, `set_object`, `remove_object`, `duplicate_object`,
  `isolate_object`, `frame_object`, `pick_object`, `select_loop`, `select_linked`, `list_face_sets`,
  `make_face_set`, `edit_face_set`, `delete_face_set`, `use_face_set`, `reload_brushes`, `import_brushes`.
  `export_model` and `export_textures` take `objects`, `send_to_blender` takes `objects`, and `set_brush` takes
  `lock_face_set`. New feature switches: `scene_objects` and `face_sets`.

#### Changed

- A project with several objects is saved in one `.patina` file. Patina 1.1 and older open its first object only.
- A model dropped on the window while one is open asks whether to add it to the scene or open it instead. Drop it
  on the Objects list to add it right away.
- Objects you are not painting free their compositing memory until they are painted or exported again.
- The status bar names the object you paint when there are several.
- An image tip drawn small is smoother: its mip levels are made now.
- An image dropped on the Brushes panel becomes a brush of its own, kept in your brushes folder. It used to change
  only the current brush's tip.
- Help › What's New opens this list in the manual.

#### Blender add-on 0.14.0

- *Send to Patina* sends every selected mesh, and the new *Add to the Patina Scene* adds them beside what Patina
  has.
- Each object's placement goes along. The automatic mesh sync only updates objects Patina's scene has.
- The sculpt face sets go along, for Patina's face sets.

</details>

<details>
<summary><b>1.1.0 (2026-10-21)</b></summary>

#### New

- **Bake down from the high-poly.** Paint the sculpt, then bake every layer down onto its low-poly version, with
  *Bake › Bake Down to a Low-Poly Model* or *Use the Quads as the Model* after Patina's retopology. The low-poly
  becomes the model and the whole layer stack comes along.
  - Paint, masks and fixes are measured at up to 16 points per texel, each looking along the low-poly's normal for
    the high-poly's surface.
  - Painted normals are turned to fit the new surface. The high-poly's shape goes into the normal map and the
    ambient occlusion.
- **The Bake-Down Check view** marks where the transfer had to take the nearest point (amber) or guess (red), and
  where the low-poly faces away from the high-poly (magenta).
- **The compare view** can put the high-poly as it was beside the result.

#### Changed

- *Bake from a high-poly mesh* uses the same rays: 4 points per texel, with the distance measured from the two
  models.
- Retopology quads face outward when they are used as the model, sent to Blender or exported.

</details>

<details>
<summary><b>1.0.0 (2026-10-21)</b></summary>

The first stable release. It has the **Guided layout** for a first project (Model, UVs, Bake, Paint and Export, each
step in its own color) and the **Full layout** with every panel at once. Projects, presets, keys and layouts from the
0.x versions open as they were.

</details>
<!-- /changelog -->

## Build from source

Fedora:

```sh
./scripts/build-fedora.sh     # installs the build tools with dnf, builds, runs the tests, installs to ~/.local
```

By hand, on any Linux with CMake, Ninja, a C++20 compiler, SDL 3 and the OpenGL and EGL headers:

```sh
sudo dnf install gcc-c++ cmake ninja-build SDL3-devel mesa-libGL-devel mesa-libEGL-devel zenity
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/patina
```

Without an SDL 3 package, CMake downloads and builds SDL 3 itself. Every other library is in `third_party/`.

- **Tests:** `ctest --test-dir build` runs the core and GPU tests, which paint across seams and check undo, masks,
  UVs, projects and the Blender bridge. `scripts/run_gui_tests.py` runs the window tests on hidden displays.
- **Windows:** cross-compile it on Linux with [llvm-mingw](https://github.com/mstorsjo/llvm-mingw):
  `LLVM_MINGW=/opt/llvm-mingw scripts/build-windows.sh`.
- **Packages:** `scripts/package-release.sh build-release dist` makes the Linux download and the source tarball.
- **Patina Web:** `python3 scripts/build_web.py --patina build/patina` writes it to `web/dist/`.
- **The Blender add-on:** `blender/make_zip.sh` writes `blender/dist/patina_bridge.zip`.

<details>
<summary>Where things are in the source</summary>

```
src/core       the mesh, file formats, BVH, UV and selection algorithms, images
src/gfx        OpenGL wrappers
src/shaders    GLSL, embedded at build time
src/engine     texture sets, layers, the compositor, painter, materials, brushes,
               renderer, path tracer, undo, scenes, and the commands (the automation API)
src/platform   the headless EGL context, the TCP JSON-lines server and client
src/mcp        the MCP server
src/ui         the SDL 3 and Dear ImGui application
blender/       the Blender add-on (Python)
materials/     the built-in material library (JSON)
smart_materials/  the built-in smart materials
recipes/       the built-in batch recipes
docs/          the manual (docs/manual), the command reference, the bridge protocol, the roadmap
web/           Patina Web (three.js)
samples/       Suzanne.glb (CC0)
packaging/     install scripts, the desktop entry, Windows resources
```

</details>

## Documentation

- **The manual:** *Help › Manual* in the app, or [docs/manual](docs/manual/index.html) in the source. It has a
  page of gotchas and every shortcut.
- **[Every feature](docs/FEATURES.md)**, with the version it came in.
- **[Commands](docs/COMMANDS.md)** for MCP, TCP, HTTP and the Console.
- **[The Blender bridge](blender/README.md)** and its [protocol](docs/BRIDGE.md).
- **[The roadmap](docs/ROADMAP.md)** and the **[change log](CHANGELOG.md)**.

Found a bug or have a wish? Open an [issue](https://github.com/storshun/Patina/issues).

## Credits

The material library is made by Patina's own procedural generators, so it carries no third-party licenses. The
libraries Patina is built with, and their licenses, are listed in
[third_party/LICENSES.md](third_party/LICENSES.md). The Suzanne sample is CC0. Fonts are DejaVu.
