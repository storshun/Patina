// Side panels, menus and dialogs.
#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "core/Log.h"
#include "core/Paths.h"
#include "core/UVOps.h"
#include "mcp/ClaudeSetup.h"
#include "engine/SmartMaterial.h"
#include "ui/App.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace patina {

namespace fs = std::filesystem;

static ImTextureID texId(GLuint t) { return (ImTextureID)(intptr_t)t; }

static void helpMarker(const char* text) {
  ImGui::SameLine();
  ImGui::TextDisabled("(?)");
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
}

static bool colorEdit(const char* label, vec3& c) { return ui::propColorEdit3(label, &c.x); }

// (1.2.3) Tiles that fit the panel: as many columns as the width inside the scrolling child really holds. A tile is its
// picture with the button's frame padding on both sides, and tiles have the item spacing between them. (The panels
// counted 8 pixels for both, and the width outside the child's scrollbar, so the last column could run off the side.)
static int tileColumns(float tileW) {
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  return std::max(1, int((ImGui::GetContentRegionAvail().x + gap) / (tileW + gap)));
}

// (1.2.3) the rects kept for tests under `prefix`, dropped before a list draws them again: only this frame's stay
static void forgetRects(std::map<std::string, std::array<float, 4>>& rects, const std::string& prefix) {
  auto it = rects.lower_bound(prefix);
  while (it != rects.end() && it->first.compare(0, prefix.size(), prefix) == 0) it = rects.erase(it);
}

// `s` cut to `w` pixels, with "..." when it doesn't fit
static std::string fitText(const std::string& s, float w) {
  if (ImGui::CalcTextSize(s.c_str()).x <= w) return s;
  std::string t = s;
  while (!t.empty() && ImGui::CalcTextSize((t + "...").c_str()).x > w) {
    do t.pop_back();
    while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80);  // (a whole UTF-8 letter)
  }
  return t + "...";
}

// (1.2.3) A name under a tile: its words on at most `maxLines` lines as wide as the tile, the rest cut with "...". (A
// word longer than the tile made it wider and pushed the row off the side.)
static void tileName(const std::string& name, float width, bool selected = false, int maxLines = 2) {
  std::vector<std::string> lines;
  std::string cur;
  size_t i = 0;
  while (i < name.size()) {
    size_t j = name.find(' ', i);
    if (j == std::string::npos) j = name.size();
    std::string word = name.substr(i, j - i);
    i = j + 1;
    if (word.empty()) continue;
    std::string wider = cur.empty() ? word : cur + " " + word;
    if (cur.empty() || ImGui::CalcTextSize(wider.c_str()).x <= width || (int)lines.size() + 1 >= maxLines)
      cur = wider;  // (the last line takes the rest, cut below)
    else
      lines.push_back(cur), cur = word;
  }
  if (!cur.empty()) lines.push_back(cur);
  const ui::Theme& th = ui::theme();
  ImGui::PushStyleColor(ImGuiCol_Text, selected ? th.accentLight : ImVec4(th.text.x, th.text.y, th.text.z, 0.86f));
  const float baseX = ImGui::GetCursorPosX();
  for (auto& l : lines) {
    std::string fit = fitText(l, width);
    float tw = ImGui::CalcTextSize(fit.c_str()).x;
    if (tw < width) ImGui::SetCursorPosX(baseX + std::floor((width - tw) * 0.5f));
    ImGui::TextUnformatted(fit.c_str());
  }
  ImGui::PopStyleColor();
}

// ------------------------------------------------------------------ menus

// a menu of the menu bar; where it is goes in uiRects as menu.<key> (tests and the manual's screenshots)
bool menuHeader(Engine& engine, const char* key, const char* label) {
  bool open = ImGui::BeginMenu(label);
  ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  engine.uiRects[std::string("menu.") + key] = {a.x, a.y, b.x - a.x, b.y - a.y};
  return open;
}

void App::drawMenuBar() {
  if (!ImGui::BeginMainMenuBar()) return;
  Document& d = engine.doc;
  if (menuHeader(engine, "file", L_("File"))) {
    if (ImGui::MenuItem(L_("New"), keyLabel("file.new")))
      replaceProject(T_("start a new project"), [this] {
        engine.execute("new_project", {{"primitive", "sphere"}});
        showWelcome = false;
      });
    if (ImGui::BeginMenu(L_("New Shape"))) {
      auto make = [&](const char* p) {
        std::string prim = p;
        replaceProject(T_("start a new project"), [this, prim] {
          engine.execute("new_project", {{"primitive", prim}});
          showWelcome = false;
        });
      };
      if (ImGui::MenuItem(L_("Sphere"))) make("sphere");
      if (ImGui::MenuItem(L_("Cube"))) make("cube");
      if (ImGui::MenuItem(L_("Plane"))) make("plane");
      if (ImGui::MenuItem(L_("Torus"))) make("torus");
      ImGui::EndMenu();
    }
    if (ImGui::MenuItem(L_("Open..."), keyLabel("file.open")))
      replaceProject(T_("open another file"), [this] { openFileDialog(DialogPurpose::OpenFile); });
    if (engine.features.on("scene_objects") &&
        ImGui::MenuItem(L_("Add a Model to the Scene..."), keyLabel("file.add_model"), false, engine.doc.hasMesh()))
      openFileDialog(DialogPurpose::AddObject);
    if (engine.features.on("scene_objects") && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
      ImGui::SetTooltip("%s", T_("A model file as another object in this project (a character's clothes, eyes, hair),\n"
                                 "where the file puts it, with its own layers and texture set"));
    if (ImGui::BeginMenu(L_("Open Recent"), !recentFiles.empty())) {
      std::string open;
      for (auto& f : recentFiles) {
        std::error_code ec;
        bool exists = fs::exists(f, ec);
        std::string label = fs::path(f).filename().string() + "##" + f;
        if (ImGui::MenuItem(label.c_str(), nullptr, false, exists)) open = f;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s%s", f.c_str(), exists ? "" : T_("\n(missing)"));
      }
      ImGui::Separator();
      if (ImGui::MenuItem(L_("Clear the List"))) recentFiles.clear(), saveSession(true);
      ImGui::EndMenu();
      if (!open.empty())
        replaceProject(T_("open another file"), [this, open] {
          std::string err;
          if (engine.openFile(open, &err)) setStatus(F_("Opened %s", open.c_str()));
          else showError(F_("Could not open %s", fs::path(open).filename().string().c_str()), err);
        });
    }
    {
      std::string autosave = (paths::cacheDir() / "autosave.patina").string();
      std::error_code ec;
      if (ImGui::MenuItem(L_("Open Autosave"), nullptr, false, fs::exists(autosave, ec)))
        replaceProject(T_("open the autosave"), [this, autosave] {
          std::string err;
          if (engine.openFile(autosave, &err)) {
            for (int i = 0; i < engine.objectCount(); ++i) engine.object(i).projectPath.clear();
            engine.doc.dirty = true;
            setStatus(T_("Recovered the autosave - use Save As to keep it"));
          } else {
            setStatus(err);
          }
        });
    }
    if (ImGui::MenuItem(L_("Save"), keyLabel("file.save"))) saveProject(false);
    if (ImGui::MenuItem(L_("Save As..."), keyLabel("file.save_as"))) saveProject(true);
    if (ImGui::MenuItem(L_("Save Incremental"), keyLabel("file.save_incremental"))) saveIncremental();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("Saves the next version next to the project: name_v002.patina, _v003..."));
    ImGui::Separator();
    if (ImGui::MenuItem(L_("Import Material Folder..."))) openFileDialog(DialogPurpose::ImportMaterial);
    if (engine.features.on("model_textures")) {
      if (ImGui::MenuItem(L_("Bring In the Model's Textures"), nullptr, false, d.hasMesh() && !d.meshPath.empty())) {
        json r;
        if (runCommand("import_model_textures", json::object(), &r)) noteModelTextures();
      }
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T_("The textures and colors of each material slot in the model's file, as a paint layer at "
                                   "the bottom of the stack (opening a textured model does this by itself)"));
    }
    if (ImGui::MenuItem(L_("Export Textures..."), keyLabel("file.export"))) exportWhat = 0, showExport = true;
    if (ImGui::MenuItem(L_("Export Again"), keyLabel("file.export_again"), false, d.hasLastExport)) exportAgain();
    if (ImGui::IsItemHovered() && d.hasLastExport)
      ImGui::SetTooltip("%s (%s)", d.lastExport.directory.c_str(), exportPresetName(d.lastExport.preset));
    if (engine.features.on("model_export")) {
      if (ImGui::MenuItem(L_("Export Model..."), keyLabel("file.export_model"), false, d.hasMesh())) showModelExport = true;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("The model with its textures: .glb, .gltf, .obj or .stl"));
    }
    if (engine.features.on("recipes")) {
      if (ImGui::MenuItem(L_("Batch Process..."))) showBatch = true;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("Recipes (mend, reduce, texture, export) on the open model or on many files"));
    }
    if (ImGui::MenuItem(L_("Render Image..."), keyLabel("file.render"))) showRender = true;
    ImGui::Separator();
    if (ImGui::MenuItem(L_("Reload Mesh (Keep Layers)"), keyLabel("file.reload_mesh"), false, !d.meshPath.empty())) {
      json r;
      if (runCommand("reload_mesh", json::object(), &r)) setStatus(F_("Reloaded %s", d.meshPath.c_str()));
    }
    ImGui::MenuItem(L_("Reload Automatically When the Mesh Changes"), nullptr, &autoReloadMesh);
    ImGui::Separator();
    if (ImGui::MenuItem(L_("Quit"), keyLabel("file.quit"))) {
      SDL_Event q;
      q.type = SDL_EVENT_QUIT;
      SDL_PushEvent(&q);
    }
    ImGui::EndMenu();
  }
  if (menuHeader(engine, "edit", L_("Edit"))) {
    std::string u = F_("Undo %s", d.undo.undoLabel().c_str()) + "###undo", r = F_("Redo %s", d.undo.redoLabel().c_str()) + "###redo";
    if (ImGui::MenuItem(u.c_str(), keyLabel("edit.undo"), false, d.undo.canUndo())) doUndo();
    if (ImGui::MenuItem(r.c_str(), keyLabel("edit.redo"), false, d.undo.canRedo())) doRedo();
    if (engine.features.on("command_palette") && ImGui::MenuItem(L_("Search Everything..."), keyLabel("app.palette")))
      openCommandPalette();
    ImGui::Separator();
    if (ImGui::BeginMenu(L_("New Layer"))) {  // (1.2.7) the same list as the Layers panel's
      newLayerItems([](std::function<void()> f) { f(); });
      ImGui::EndMenu();
    }
    if (engine.features.on("auto_texture")) {
      if (ImGui::MenuItem(L_("Auto Texture from Material Slots..."), nullptr, false, d.hasMesh())) openAutoTexture();
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T_("A library material for each Blender material slot, guessed from its name\n(Skin, Jeans, Boots_Leather...), as fill layers you can change"));
    }
    if (ImGui::MenuItem(L_("Group Selected into Folder"), keyLabel("layer.group"), false, d.selected >= 0)) groupSelectedIntoFolder();
    if (engine.features.on("macro_recorder")) {
      ImGui::Separator();
      if (ImGui::MenuItem(engine.macro.recording ? L_("Stop Recording Macro") : L_("Record Macro"), keyLabel("macro.record"))) {
        if (engine.macro.recording) engine.macro.recording = false;
        else engine.macro.start(false);
      }
      if (ImGui::MenuItem(L_("Play Macro"), keyLabel("macro.play"), false, !engine.macroSteps().empty())) playMacro(json::object());
      if (ImGui::MenuItem(L_("Macro Recorder..."))) showMacros = true;
    }
    if (engine.features.on("patina_assistant")) {
      ImGui::Separator();
      if (ImGui::MenuItem(L_("Assistant..."))) openAssistant();
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("Say what you want in plain words; a small model on this computer makes it a plan"));
    }
    ImGui::Separator();
    if (ImGui::MenuItem(L_("Keyboard Shortcuts..."))) showKeymap = true;
    if (ImGui::MenuItem(L_("Preferences..."))) showPreferences = true;
    ImGui::EndMenu();
  }
  if (menuHeader(engine, "view", L_("View"))) {
    viewMenuItems();  // (1.2.7) the same menu as the 3D view's right-click View
    if (std::getenv("PATINA_DEV")) ImGui::MenuItem("ImGui demo", nullptr, &showDemo);  // (for Patina's developers)
    ImGui::EndMenu();
  }
  if (engine.features.on("mesh_check") && menuHeader(engine, "mesh", L_("Mesh"))) {
    if (ImGui::MenuItem(L_("Check Mesh..."), nullptr, false, d.hasMesh())) showMeshCheck = true;
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T_("What the model is made of and what is wrong with it: holes, flipped faces, open seams, specks..."));
    if (ImGui::MenuItem(L_("Fix Everything That Can Be Fixed"), nullptr, false, d.hasMesh())) {
      json res;
      if (runCommand("mesh_fix", {{"all", true}}, &res)) setStatus(describeMeshFix(res));
    }
    if (engine.features.on("recipes")) {
      if (ImGui::MenuItem(L_("Transform..."), nullptr, false, d.hasMesh())) showTransform = true;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("Units, size, turn, origin, stand it on the ground"));
    }
    if (engine.features.on("collision")) {
      if (ImGui::MenuItem(L_("Collision..."), nullptr, false, d.hasMesh())) showCollisionWindow = true;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("Boxes, hulls or convex pieces for game engines"));
    }
    if (engine.features.on("lightmap_uvs")) {
      if (ImGui::MenuItem(L_("Lightmap UVs..."), nullptr, false, d.hasMesh())) showLightmapWindow = true;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("A second UV map for baked lighting in game engines"));
    }
    if (engine.features.on("mesh_reduce")) {
      if (ImGui::MenuItem(L_("Reduce Polygons..."), nullptr, false, d.hasMesh())) showReduce = true;
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("Fewer triangles, keeping the UVs: the textures fit as they are"));
    }
    const char* back = d.lastMeshChange() == "reduction"   ? L_("Back to Before the Reduction")
                       : d.lastMeshChange() == "transform" ? L_("Back to Before the Transform")
                                                           : L_("Back to Before the Fix");
    if (ImGui::MenuItem(back, nullptr, false, d.canRevertMeshFix())) runCommand("mesh_fix_revert", json::object());
    ImGui::EndMenu();
  }
  retopoMenu();
  // (0.47) the menus of the work in the order of the Guided layout's steps: Mesh and Retopology (Model), UV, Bake,
  // Blender (Export)
  if (menuHeader(engine, "uv", L_("UV"))) {
    // (1.2.24) the Guided and Blender layouts: the UV editor beside the 3D view on the Paint step too
    if (guidedOn() || blenderOn()) {
      ImGui::MenuItem(L_("Keep the UV Editor While Painting"), nullptr, &uvBesideView);
      ImGui::Separator();
    }
    // (1.2.7) the same menu as the UV editor's More button and right-click menu (UVEditor.cpp)
    uvOpsMenu(UVMenuFrom::Bar);
    ImGui::EndMenu();
  }
  if (menuHeader(engine, "bake", L_("Bake"))) {
    if (ImGui::MenuItem(L_("Ambient Occlusion"))) {
      d.tex.bakeAO(d.mesh, d.gpu, d.aoSamples);
      d.markComposite();
    }
    if (ImGui::MenuItem(L_("Curvature"))) {
      d.tex.bakeCurvature(d.mesh, d.gpu, &d.bvh);
      d.markComposite();
    }
    if (ImGui::MenuItem(L_("Thickness"))) {
      d.tex.bakeThickness(d.mesh, d.bvh, d.thicknessRays);
      d.markComposite();
    }
    if (ImGui::MenuItem(L_("All Mesh Maps"))) d.rebakeMeshMaps(true, true, true);
    ImGui::Separator();
    if (ImGui::MenuItem(L_("From a High-Poly Mesh..."))) showHighPoly = true;
    if (ImGui::MenuItem(L_("Remove the High-Poly Bake"), nullptr, false, d.tex.hasHighNormal()))
      runCommand("bake_from_high_poly", {{"clear", true}});
    if (engine.features.on("bake_down")) {
      ImGui::Separator();
      if (ImGui::MenuItem(L_("Bake Down to a Low-Poly Model..."))) showBakeDown = true;
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T_("Painted the high-poly? Every layer moves onto its low-poly version, which becomes the model"));
      bool cur = d.bakeDownCurrent();
      if (ImGui::MenuItem(L_("Bake-Down Check"), nullptr, engine.viewOptions.mode == ViewMode::BakeCheck, cur))
        engine.viewOptions.mode = engine.viewOptions.mode == ViewMode::BakeCheck ? ViewMode::Material : ViewMode::BakeCheck;
    }
    ImGui::EndMenu();
  }
  if (menuHeader(engine, "blender", L_("Blender"))) {
    bool linked = d.bridge.active;
    // (1.2.16) Send Textures to Blender and Auto-Send After Changes are buttons on the menu bar (menuBarBlenderButtons)
    if (engine.features.on("model_export")) {
      if (ImGui::MenuItem(L_("Send Model to Blender as a New Object"), nullptr, false, d.hasMesh())) {
        json r;
        if (runCommand("send_model_to_blender", json::object(), &r))
          setStatus(F_("Sent the model to Blender as %s: Patina is linked to it now", r.value("object", std::string()).c_str()));
      }
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T_("The model as it is in Patina (mended, its UVs and slots) becomes a Blender object, next to\n"
                                   "the linked one, with its textures. Patina links to it from then on."));
      if (ImGui::MenuItem(L_("Replace the Linked Object's Mesh"), nullptr, false, linked)) {
        json r;
        if (runCommand("send_model_to_blender", {{"replace", true}}, &r)) setStatus(F_("Replaced the mesh of %s", d.bridge.object.c_str()));
      }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("Blender's object takes Patina's mesh (its modifiers stay). Undo in Blender goes back."));
    }
    ImGui::Separator();
    ImGui::TextDisabled("%s", linked ? F_("Linked: %s", d.bridge.object.c_str()).c_str() : T_("Not linked - use 'Send to Patina' in Blender"));
    ImGui::EndMenu();
  }
  if (menuHeader(engine, "help", L_("Help"))) {
    if (ImGui::MenuItem(L_("Patina in 5 Minutes (Tutorial)"))) openLocalPage("tutorial");  // (1.2.12)
    if (ImGui::MenuItem(L_("Manual (Opens in Your Browser)"))) openLocalPage("manual");
    if (ImGui::MenuItem(L_("What's New (The Change Log)"))) openLocalPage("manual:changes");  // (1.2)
    if (ImGui::MenuItem(L_("Shortcuts & Usage"), "F1")) showHelp = true;
    if (ImGui::MenuItem(L_("Patina Web (Browser Painter)"))) openLocalPage("web");
    if (ImGui::MenuItem(L_("Welcome Window"))) showWelcome = true;
    if (ImGui::MenuItem(L_("Pen Tablet Test..."))) showPenTest = true;
    ImGui::Separator();
    if (ImGui::MenuItem(L_("About Patina"))) showAbout = true;
    ImGui::EndMenu();
  }
  menuBarBlenderButtons();
  if (blenderOn()) blenderStepTabs();  // (1.2.7) the steps as workspace tabs
  layoutSwitch();  // (0.46) Guided | Full; (1.2.7) | Blender
  ImGui::EndMainMenuBar();
}

// (1.2.16) on the menu bar, one click away: send the textures to Blender, and switch sending after every change on or
// off (filled while it is on). Only with a Blender object linked.
void App::menuBarBlenderButtons() {
  const bool linked = engine.doc.bridge.active;
  const float s = uiScale;
  const ui::Theme& th = ui::theme();
  ImGui::SameLine(0, 8.f * s);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, std::round(4.f * s));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(std::round(7.f * s), std::round(2.f * s)));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(std::round(3.f * s), 0.f));
  ImGui::BeginDisabled(!linked);
  auto rect = [&](const char* key) {
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    engine.uiRects[key] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
  };
  if (ImGui::Button(L_("Send to Blender"))) {
    std::string err;
    if (engine.pushToBlender(&err)) setStatus(T_("Sent textures to Blender"));
    else setStatus(F_("Send failed: %s", err.c_str()));
  }
  rect("menubar.blender_send");
  const char* unlinked = T_("Not linked: use 'Send to Patina' in Blender first");
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("%s", linked ? F_("Send the textures to Blender (%s)", keyLabel("blender.send")).c_str() : unlinked);
  const bool autoOn = engine.autoPushToBlender;
  if (autoOn) {
    ImGui::PushStyleColor(ImGuiCol_Button, th.accentDeep);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, th.accent);
    ImGui::PushStyleColor(ImGuiCol_Text, th.onAccent);
  }
  if (ImGui::Button(L_("Auto-Send"))) {
    engine.autoPushToBlender = !engine.autoPushToBlender;
    setStatus(engine.autoPushToBlender ? T_("The textures go to Blender after every change")
                                       : T_("The textures go to Blender only when you send them"));
  }
  if (autoOn) ImGui::PopStyleColor(3);
  rect("menubar.blender_auto");
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    ImGui::SetTooltip("%s", !linked ? unlinked
                            : autoOn ? T_("On: the textures go to Blender after every change. Click to turn it off.")
                                     : T_("Off: click to send the textures to Blender after every change."));
  ImGui::EndDisabled();
  ImGui::PopStyleVar(3);
}

void App::handleShortcuts() {
  ImGuiIO& io = ImGui::GetIO();
  if (!keymapCapture.empty() || pie.open || ImGui::GetTopMostAndVisiblePopupModal()) return;
  Document& d = engine.doc;
  // Standard File shortcuts (Ctrl+N/O/S/E/R/Q, F12) work even while a non-modal text box has focus,
  // unless the user rebound them to a bare letter without modifiers.
  auto fileKey = [&](const char* id) {
    if (!io.WantTextInput || forcedAction == id) return keyPressed(id);
    for (auto& a : keymap)
      if (!std::strcmp(a.id, id)) {
        ImGuiKey k = (ImGuiKey)(a.chord & ~ImGuiMod_Mask_);
        bool safeInText = (a.chord & (ImGuiMod_Ctrl | ImGuiMod_Alt)) != 0 || (k >= ImGuiKey_F1 && k <= ImGuiKey_F12);
        return safeInText && keyPressed(id);
      }
    return false;
  };
  if (fileKey("file.new"))
    replaceProject(T_("start a new project"), [this] {
      engine.execute("new_project", {{"primitive", "sphere"}});
      showWelcome = false;
    });
  if (fileKey("file.save")) saveProject(false);
  if (fileKey("file.save_as")) saveProject(true);
  if (fileKey("file.open")) replaceProject(T_("open another file"), [this] { openFileDialog(DialogPurpose::OpenFile); });
  if (fileKey("file.add_model") && engine.features.on("scene_objects") && engine.doc.hasMesh()) openFileDialog(DialogPurpose::AddObject);
  if (fileKey("file.export")) exportWhat = 0, showExport = true;
  if (fileKey("file.export_again")) exportAgain();
  if (fileKey("file.export_model") && engine.features.on("model_export") && d.hasMesh()) showModelExport = true;
  if (fileKey("file.save_incremental")) saveIncremental();
  if (fileKey("file.reload_mesh") && !d.meshPath.empty()) {
    json r;
    if (runCommand("reload_mesh", json::object(), &r)) setStatus(F_("Reloaded %s", d.meshPath.c_str()));
  }
  if (fileKey("file.render")) showRender = true;
  if (fileKey("file.quit")) {
    SDL_Event q;
    q.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&q);
  }
  if (io.WantTextInput) return;
  if (keyPressed("app.palette") || keyPressed("app.palette_alt")) openCommandPalette();
  if (keyPressed("edit.undo", true)) doUndo();
  if (keyPressed("edit.redo", true) || keyPressed("edit.redo_alt", true)) doRedo();
  if (keyPressed("view.local") && engine.features.on("scene_objects") && engine.objectCount() > 1) {
    engine.isolateActive = !engine.isolateActive;
    setStatus(engine.isolateActive ? F_("Only %s is shown (%s: all of them again)", engine.doc.displayName().c_str(), keyLabel("view.local"))
                                   : std::string(T_("Every object is shown")));
  }
  soloKeys();  // (1.2.19)
  if (keyPressed("layer.new_paint")) d.addPaintLayer();
  if (keyPressed("layer.add_menu")) openAddLayerMenu = true;
  if (keyPressed("layer.group")) groupSelectedIntoFolder();
  if (keyPressed("layer.duplicate") && d.selected >= 0) d.duplicateLayer(d.selected);
  if (keyPressed("layer.instance") && d.selected >= 0) d.addInstance(d.selected);
  if (keyPressed("layer.solo") && d.selectedLayer()) {
    d.soloUid = d.soloUid == d.selectedLayer()->uid ? 0 : d.selectedLayer()->uid;
    d.compositeDirty = true;
  }
  if (keyPressed("blender.send") && d.bridge.active) {
    std::string err;
    if (engine.pushToBlender(&err)) setStatus(T_("Sent textures to Blender"));
    else showError(T_("Could not send the textures to Blender"), err);
  }
  if (keyPressed("view.help")) showHelp = !showHelp;
  if (keyPressed("view.focus")) distractionFree = !distractionFree, distractionFreeSince = nowSeconds();
  // (0.40) the view pie's items as shortcut actions too (no keys by default)
  for (const char* id : {"view.lit", "view.solid", "view.unlit", "view.path_traced", "view.wireframe", "view.seams"})
    if (keyPressed(id)) runPieItem(id);
  // Escape closes the floating windows (help, about, export) unless a text field has focus
  if (ImGui::IsKeyPressed(ImGuiKey_Escape) && !uvXform.active && objectModal < 0 && objectModalEndFrame != ImGui::GetFrameCount() &&
      (showHelp || showAbout || showExport || showModelExport || showBatch || showKeymap || showMaterialEditor || showPreferences ||
       showDensity || showSymmetry || showAutoTexture || showMacros || showRender || showHighPoly || showWelcome || showPenTest ||
       showBakeDown) && !radialEdit) {
    showHelp = showAbout = showExport = showModelExport = showBatch = showKeymap = showMaterialEditor = showPreferences = false;
    showDensity = showSymmetry = showAutoTexture = showMacros = showRender = showHighPoly = showWelcome = showPenTest = false;
    showBakeDown = false;
  }
  // tool keys only when the UV editor is not the hovered transform target
  bool uvHovered = false;
  uvHovered = panelHovered("UV Editor", true);
  bool layersHovered = panelHovered("Layers", false);
  if (keyPressed("layer.delete") && d.selected >= 0 && (layersHovered || !uvHovered)) d.removeLayer(d.selected);
  if (uvXform.active || uvHovered) return;
  if (keyPressed("tool.paint")) selectTool(ViewportTool::Paint);
  if (keyPressed("tool.erase")) selectTool(ViewportTool::Erase);
  if (keyPressed("tool.blur")) selectTool(ViewportTool::Blur);
  if (keyPressed("tool.clone")) selectTool(ViewportTool::Clone);
  if (keyPressed("tool.smudge")) selectTool(ViewportTool::Smudge);
  if (keyPressed("tool.fill")) selectTool(ViewportTool::Fill);
  if (keyPressed("tool.select")) selectTool(ViewportTool::SelectFaces);
  if (keyPressed("tool.seams")) selectTool(ViewportTool::Seams);
  if (keyPressed("tool.island")) selectTool(ViewportTool::Island);
  if (keyPressed("tool.note")) selectTool(ViewportTool::Note);
  if (keyPressed("tool.object") && engine.features.on("scene_objects")) {
    // (again: the next of move, turn, scale)
    if (tool == ViewportTool::Object) gizmoMode = (gizmoMode + 1) % 3;
    selectTool(ViewportTool::Object);
  }
  if (engine.features.on("retopology") && d.hasMesh()) {
    if (keyPressed("tool.zone_line")) tool = ViewportTool::ZoneLine, showRetopoWindow();
    if (keyPressed("tool.patch")) tool = ViewportTool::Patch, showRetopoWindow();
    if (keyPressed("tool.flow")) tool = ViewportTool::Flow, showRetopoWindow();
    if (keyPressed("tool.density")) tool = ViewportTool::Density, showRetopo = true;
  }
  bool faceTool = tool == ViewportTool::Island || tool == ViewportTool::SelectFaces;
  if (keyPressed("island.make") && faceTool && !d.selectedFaces().empty()) makeIslandFromSelection();
  auto sel = [&](const char* mode) {
    try {
      engine.execute("select_faces", {{"mode", mode}});
    } catch (std::exception&) {
    }
  };
  // (1.2.10) A with any tool, as in the UV editor and Blender: everything, or nothing when some faces are selected
  if (keyPressed("select.all") && d.hasMesh()) sel(d.selectedFaces().empty() ? "all" : "clear");
  if (keyPressed("select.none") && d.hasMesh()) sel("clear");
  if (keyPressed("select.grow", true)) sel("grow");
  if (keyPressed("select.shrink", true)) sel("shrink");
  // (0.37.1) Alt+P unpins here too, not only in the UV editor
  if (engine.features.on("viewport_pins") && d.hasMesh() && keyPressed("uv.unpin")) uvPinSelection(false, false);
  // the picker key: tap = picker tool, hold = quick pick that returns to the previous tool
  for (auto& a : keymap)
    if (!std::strcmp(a.id, "tool.picker") && a.chord) {
      ImGuiKey k = (ImGuiKey)(a.chord & ~ImGuiMod_Mask_);
      if (keyPressed("tool.picker") && !quickPickActive && tool != ViewportTool::Picker) {
        quickPickActive = true;
        quickPickUsed = false;
        quickPickReturn = tool;
        tool = ViewportTool::Picker;
      }
      if (quickPickActive && !ImGui::IsKeyDown(k)) {
        quickPickActive = false;
        if (quickPickUsed || ImGui::GetKeyData(k)->DownDurationPrev > 0.35f) tool = quickPickReturn;
      }
    }
  if (pen.takeUndo()) doUndo();
  if (keyPressed("color.swap") || pen.takeSwapColors()) {
    Painter& P = engine.painter;
    std::swap(P.material.flat.color, secondaryColor);
    if (!P.material.id.empty()) P.material.id.clear(), engine.selectedMaterialId.clear();
    setStatus(T_("Swapped primary and secondary color"));
  }
  if (keyPressed("brush.lock_topology")) toggleStrokeLimit(StrokeLimit::Connected);
  if (engine.features.on("macro_recorder")) {
    if (keyPressed("macro.record")) {
      if (engine.macro.recording) engine.macro.recording = false;
      else engine.macro.start(false);
      setStatus(engine.macro.recording ? std::string(T_("Recording a macro: menu actions and commands are kept"))
                                       : F_("Macro stopped: %zu steps", engine.macroSteps().size()));
    }
    if (keyPressed("macro.play") && !engine.macroSteps().empty()) playMacro(json::object());
  } else {
    engine.macro.recording = false;
  }
  if (keyPressed("brush.lock_set") && engine.features.on("texture_set_tools")) toggleStrokeLimit(StrokeLimit::TextureSet);
  if (keyPressed("view.isolate_set") && engine.features.on("texture_set_tools")) {
    engine.viewOptions.isolateSet = !engine.viewOptions.isolateSet;
    setStatus(engine.viewOptions.isolateSet ? T_("Showing only the current texture set") : T_("Showing every texture set"));
  }
  if (keyPressed("view.retopo_preview") && engine.features.on("retopology") && engine.features.on("retopo_preview_toggle")) {
    engine.viewOptions.retopoPreview = !engine.viewOptions.retopoPreview;
    setStatus(engine.viewOptions.retopoPreview ? T_("Retopology preview on") : T_("Retopology preview off"));
  }
  if (keyPressed("brush.lock_island")) toggleStrokeLimit(StrokeLimit::Island);
  if (keyPressed("sym.x")) {
    engine.painter.symmetry[0] = !engine.painter.symmetry[0];
    setStatus(engine.painter.symmetry[0] ? T_("X mirror on") : T_("X mirror off"));
  }
  if (!io.KeyCtrl && !io.KeyAlt)
    for (int k = 0; k < 9; ++k)
      if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + k)) && k < (int)ViewMode::Count) engine.viewOptions.mode = (ViewMode)k;
}

// (1.2.25) the Brush panel (App::drawProperties) is in BrushPanel.cpp

// ------------------------------------------------------------------ library panels

// (1.2.25) The model's swatches: each material setup a stroke or a fill laid on this model, newest first, as a tile
// with the material's picture turned by its Rotation (or the color), its name, and its Pattern, Scale and Rotation
// under it. A click paints with it exactly as it was; the menu adds it as a fill layer or forgets it.
void App::drawModelSwatches() {
  Document& d = engine.doc;
  Painter& P = engine.painter;
  const ui::Theme& th = ui::theme();
  if (!d.hasMesh()) {
    ImGui::TextDisabled("%s", T_("Open a model first."));
    return;
  }
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::TextWrapped("%s", T_("Every material and color painted or filled on this model, with its settings. Click one to paint with it again."));
  ImGui::PopStyleColor();
  ImGui::Separator();
  if (d.swatches.empty()) {
    ImGui::TextWrapped("%s", T_("Nothing yet. Each stroke or fill you paint adds its material here, with the Pattern, Scale, "
                                "Rotation and other settings it had, and the project keeps them."));
    return;
  }
  const float cell = std::round(materialTile * uiScale), tileW = cell + 2.f * ImGui::GetStyle().FramePadding.x;
  ImGui::BeginChild("##model_swatches", ImVec2(0, 0));
  materialTileZoom();
  forgetRects(engine.uiRects, "swatches.tile:");
  const int cols = tileColumns(tileW);
  static const char* kMapping[] = {N_("Tri-planar"), N_("UV"), N_("From the view")};
  int pictures = 0;
  long forget = -1;
  for (size_t i = 0; i < d.swatches.size(); ++i) {
    const Document::ModelSwatch& s = d.swatches[i];
    const MaterialRef& m = s.material;
    if (i % cols) ImGui::SameLine();
    ImGui::PushID(int(i));
    ImGui::BeginGroup();
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton("##sw", ImVec2(tileW, tileW));
    const bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pa = a + ImGui::GetStyle().FramePadding, pb = pa + ImVec2(cell, cell);
    auto* e = m.id.empty() ? nullptr : engine.materials.find(m.id);
    if (e) {
      // the picture turned as the pattern lies (made on screen only, one a frame)
      char key[160];
      std::snprintf(key, sizeof key, "%s|%.1f", m.id.c_str(), m.rotationDeg);
      Texture2D& pic = swatchPics[key];
      if (!pic.valid() && ImGui::IsItemVisible() && pictures < 1) {
        engine.materials.turnedThumbnail(*e, engine.env, m.rotationDeg, pic);
        ++pictures;
      }
      GLuint t = pic.valid() ? pic.id() : e->gpu.thumbnail.id();
      if (t) dl->AddImage(texId(t), pa, pb, ImVec2(0, 0), ImVec2(1, 1), ImGui::ColorConvertFloat4ToU32(ImVec4(m.tint.x, m.tint.y, m.tint.z, 1.f)));
      else ui::loadingSpinner(pa, pb);
    } else {
      const vec3 c = m.flat.color;
      dl->AddRectFilled(pa, pb, ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, 1.f)), ImGui::GetStyle().FrameRounding);
    }
    const bool same = m.id == P.material.id && Document::ModelSwatch{P.material, P.materialFollow && !m.id.empty(), ""}.same(s);
    dl->AddRect(a, a + ImVec2(tileW, tileW), same ? ui::themeColor(th.accent) : hov ? ui::themeColor(th.accentDim) : ui::themeColor(th.border, 0.85f),
                ImGui::GetStyle().FrameRounding, 0, same ? 2.f : 1.f);
    engine.uiRects["swatches.tile:" + std::to_string(i)] = {a.x, a.y, tileW, tileW};  // (for tests)
    std::string how = e ? F_("%s  %.3g  %.0f°", T_(kMapping[std::clamp(m.mapping, 0, 2)]), m.scale, m.rotationDeg) : std::string(T_("Flat color"));
    if (e && s.follow) how = F_("%s  %.3g  follows the stroke", T_(kMapping[std::clamp(m.mapping, 0, 2)]), m.scale);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + tileW);
    ImGui::TextUnformatted(fitText(s.name, tileW).c_str());
    ImGui::PopTextWrapPos();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::SetWindowFontScale(0.85f);
    ImGui::TextUnformatted(fitText(how, tileW / 0.85f).c_str());
    ImGui::SetWindowFontScale(1.f);
    ImGui::PopStyleColor();
    ImGui::EndGroup();
    if (clicked) {
      engine.useSwatch(i);
      setStatus(F_("Painting with %s as it was on this model", s.name.c_str()));
    }
    if (hov) {
      std::string tip = s.name + "\n";
      if (e) {
        tip += F_("Pattern: %s\nScale: %.4g\nRotation: %.1f°", T_(kMapping[std::clamp(m.mapping, 0, 2)]), m.scale, m.rotationDeg);
        if (s.follow) tip += std::string("\n") + T_("Follows the stroke");
        if (m.tint != vec3(1.f)) tip += "\n" + F_("Tint: %.2f %.2f %.2f", m.tint.x, m.tint.y, m.tint.z);
      } else {
        tip += F_("Roughness %.2f  Metallic %.2f", m.flat.roughness, m.flat.metallic);
      }
      tip += std::string("\n\n") + T_("Click to paint with it exactly as it was. Right-click for more.");
      ImGui::SetTooltip("%s", tip.c_str());
    }
    if (ImGui::BeginPopupContextItem("##swmenu")) {
      ImGui::TextDisabled("%s", s.name.c_str());
      ImGui::Separator();
      if (ImGui::MenuItem(L_("Paint with This"))) engine.useSwatch(i);
      if (ImGui::MenuItem(L_("Add as Fill Layer"))) d.addFillLayer(m, s.name);
      if (ImGui::MenuItem(L_("Forget This One"))) forget = long(i);
      ImGui::EndPopup();
    }
    ImGui::PopID();
  }
  if (forget >= 0) {
    d.swatches.erase(d.swatches.begin() + forget);
    d.dirty = true;
  }
  ImGui::EndChild();
}

void App::drawMaterials() {
  beginPanel(L_("Materials"));
  // (0.22.5) the materials, the smart materials and the smart masks, each to click or to drag onto the
  // layer stack
  int tab = 0;
  if (materialsTabShown >= 0) tab = materialsTabShown;  // (1.2.7: the Blender layout's shelf chose it, at its left)
  else if (ImGui::BeginTabBar("##assets")) {
    auto item = [&](const char* label, int k, const char* key, const char* tip) {
      bool open = ImGui::BeginTabItem(label);
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects[key] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
      if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
      if (open) tab = k, ImGui::EndTabItem();
    };
    item(L_("Materials"), 0, "materials.tab:materials", T_("Click one to paint with it, use +Fill / +Mask on hover, or drag onto the layer stack."));
    item(L_("Smart materials"), 1, "materials.tab:smart", T_("Ready-made layer stacks. Click one to add it, or drag it into the layer stack."));
    item(L_("Smart masks"), 2, "materials.tab:masks", T_("Masks that follow the model's shape. Click one to give it to the selected layer,\nor drag it onto a layer."));
    item(L_("Swatches"), 3, "materials.tab:colors", T_("Flat colors, recent colors, and saved color swatches for brush or fill painting."));
    item(L_("This model"), 4, "materials.tab:model",
         T_("Every material and color painted or filled on this model, with the settings it had.\nClick one to paint with it again exactly."));
    ImGui::EndTabBar();
  }
  if (tab == 4 || (tab == 0 && materialsTabShown >= 0 && modelSwatchesShown)) {
    drawModelSwatches();
    endPanel();
    return;
  }
  if (tab == 1) drawSmartMaterialTiles();
  if (tab == 2) drawSmartMaskTiles();
  if (tab == 3) {
    ImGui::PushID("##mat_swatches");
    Painter& P = engine.painter;
    MaterialRef& mr = P.material;
    auto setPrim = [&](vec3 c) {
      if (!mr.id.empty()) mr.id.clear(), engine.selectedMaterialId.clear();
      mr.flat.color = c;
    };
    vec3 col = mr.flat.color;
    if (ui::propColorEdit3(L_("Active color"), &col.x, 0)) setPrim(col);
    ImGui::SameLine();
    if (ImGui::SmallButton(L_("+ Color Fill Layer"))) {
      setPrim(mr.flat.color);
      addFillLayerUI(-1.f);
    }
    const float sw = ImGui::GetFrameHeight() * 1.15f;
    const int sCols = std::max(1, int(ImGui::GetContentRegionAvail().x / (sw + 5.f * uiScale)));
    ImGui::TextDisabled("%s", T_("Swatches & Recent"));
    int k = 0;
    for (size_t si = 0; si < swatches.size(); ++si, ++k) {
      if (k % sCols) ImGui::SameLine(0, 4.f * uiScale);
      ImGui::PushID((int)si);
      vec3 sc = swatches[si];
      if (ImGui::ColorButton("##msw", ImVec4(sc.x, sc.y, sc.z, 1.f), 0, ImVec2(sw, sw))) setPrim(sc);
      ImGui::PopID();
    }
    if (k % sCols) ImGui::SameLine(0, 4.f * uiScale);
    if (ImGui::Button("+##addsw", ImVec2(sw, sw))) swatches.push_back(mr.flat.color);
    for (size_t ri = 0; ri < recentColors.size(); ++ri) {
      ImGui::SameLine(0, 4.f * uiScale);
      ImGui::PushID(2000 + (int)ri);
      vec3 rc = recentColors[ri];
      if (ImGui::ColorButton("##mrc", ImVec4(rc.x, rc.y, rc.z, 1.f), 0, ImVec2(sw, sw))) setPrim(rc);
      ImGui::PopID();
    }
    ImGui::PopID();
  }
  if (tab != 0) {
    endPanel();
    return;
  }
  ImGui::SetNextItemWidth(150 * uiScale);
  ImGui::InputTextWithHint("##search", T_("search"), &materialFilter);
  ImGui::SameLine();
  if (materialsTabShown < 0) {  // (the shelf lists the categories itself)
    ImGui::SetNextItemWidth(135 * uiScale);
    if (ImGui::BeginCombo("##cat", materialCategory.empty() ? T_("All categories") : materialCategory.c_str())) {
      if (ImGui::Selectable(L_("All categories"), materialCategory.empty())) materialCategory.clear();
      for (auto& c : engine.materials.categories())
        if (ImGui::Selectable(c.c_str(), c == materialCategory)) materialCategory = c;
      ImGui::EndCombo();
    }
    ImGui::SameLine();
  }
  if (ImGui::Button(L_("Import folder..."))) openFileDialog(DialogPurpose::ImportMaterial);
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s", T_("A folder of texture maps: base color, roughness, metallic, normal, height...\n"
                               "Substance exports work too (packed ORM / MaskMap maps, several texture sets, EXR).\n"
                               "You can also drag and drop the folder onto the window."));
  ImGui::SameLine();
  if (ImGui::Button(L_("New procedural..."))) {
    editMaterial = MaterialDef();
    editMaterial.id = "user_material";
    editMaterial.name = T_("My Material");
    editMaterial.category = "User";
    editMaterial.proc.generator = 1;
    editMaterialDirty = true;
    showMaterialEditor = true;
  }
  {
    const float viewW = (materialList ? 0.f : 128.f * uiScale + ImGui::GetStyle().ItemSpacing.x) +
                        2.f * ImGui::GetFrameHeight() + 6.f * uiScale;
    const float rightEdge = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    if (ImGui::GetItemRectMax().x + 10.f * uiScale + viewW <= rightEdge) {
      ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - viewW);
    }
  }
  materialViewControls();
  ImGui::Separator();
  const ui::Theme& th = ui::theme();
  const bool list = materialList;
  const float cell = std::round(materialTile * uiScale), tileW = cell + 2.f * ImGui::GetStyle().FramePadding.x;
  ImGui::BeginChild("##matgrid", ImVec2(0, 0), ImGuiChildFlags_None,
                    ImGui::GetIO().KeyCtrl && !list ? ImGuiWindowFlags_NoScrollWithMouse : ImGuiWindowFlags_None);
  materialTileZoom();
  forgetRects(engine.uiRects, "materials.tile:");
  const int cols = tileColumns(tileW);
  const float rowH = std::round(34.f * uiScale);  // (the list's small pictures)
  int i = 0;
  int bakesThisFrame = 0;
  std::string removeId;
  std::string filter = materialFilter;
  std::transform(filter.begin(), filter.end(), filter.begin(), ::tolower);
  for (auto& ep : engine.materials.entries()) {
    auto& e = *ep;
    if (e.transient) continue;
    if (!materialCategory.empty() && e.def.category != materialCategory) continue;
    if (!filter.empty()) {
      std::string n = e.def.name + " " + e.def.category + " " + e.def.id + " " + e.def.description;
      for (auto& t : e.def.tags) n += " " + t;
      std::transform(n.begin(), n.end(), n.begin(), ::tolower);
      if (n.find(filter) == std::string::npos) continue;
    }
    if (!list && i % cols) ImGui::SameLine();
    ImGui::PushID(e.def.id.c_str());
    // (only the pictures on screen are baked; two a frame)
    const bool onScreen = ImGui::IsRectVisible(ImVec2(tileW, list ? rowH : tileW));
    GLuint t = e.gpu.thumbnail.id();
    if (!t && onScreen && bakesThisFrame < 2) {  // spread procedural bakes over frames
      t = engine.materials.thumbnail(e, engine.env, false);  // (1.2.15: an image material's maps: read on a worker thread)
      ++bakesThisFrame;
    }
    bool sel = engine.painter.material.id == e.def.id;
    if (list) {
      // (1.2.3) the list: a small picture, the name, and its category and library under it
      ImVec2 p0 = ImGui::GetCursorScreenPos();
      if (ImGui::Selectable("##row", sel, ImGuiSelectableFlags_None, ImVec2(0, rowH))) engine.selectMaterial(e.def.id);
      ImDrawList* dl = ImGui::GetWindowDrawList();
      float pic = rowH - 2.f * uiScale;
      ImVec2 a = p0 + ImVec2(2.f * uiScale, (rowH - pic) * 0.5f);
      if (t) dl->AddImage(texId(t), a, a + ImVec2(pic, pic));
      else dl->AddRectFilled(a, a + ImVec2(pic, pic), ImGui::GetColorU32(ImGuiCol_FrameBg), 3.f * uiScale);
      if (!t && onScreen) ui::loadingSpinner(a, a + ImVec2(pic, pic));
      float tx = a.x + pic + 8.f * uiScale, room = ImGui::GetItemRectMax().x - tx - 4.f * uiScale;
      float lh = ImGui::GetTextLineHeight();
      ImVec2 top(tx, p0.y + rowH * 0.5f - lh);
      dl->AddText(top, ImGui::GetColorU32(ImGuiCol_Text), fitText(e.def.name, room).c_str());
      std::string sub = e.def.category + "  |  " + (e.def.builtin ? T_("Patina default library") : T_("your library"));
      dl->AddText(top + ImVec2(0, lh), ImGui::GetColorU32(ImGuiCol_TextDisabled), fitText(sub, room).c_str());
    } else {
      ImGui::BeginGroup();
      ImGui::PushStyleColor(ImGuiCol_Button, sel ? ImVec4(th.accentDeep.x * 0.35f + th.child.x * 0.65f,
                                                          th.accentDeep.y * 0.35f + th.child.y * 0.65f,
                                                          th.accentDeep.z * 0.35f + th.child.z * 0.65f, 1.f)
                                                 : th.child);
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, th.frameHovered);
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, th.frameActive);
      const bool tileClicked = ImGui::ImageButton("##t", texId(t), ImVec2(cell, cell));
      ImGui::PopStyleColor(3);
      int hoverAction = 0;  // 0 paint, 1 +Fill, 2 +Mask
      {
        ImVec2 ta = ImGui::GetItemRectMin(), tb = ImGui::GetItemRectMax();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float r = ImGui::GetStyle().FrameRounding;
        const bool tileHov = ImGui::IsItemHovered() && !ImGui::GetDragDropPayload();
        if (tileHov && cell >= 56.f * uiScale && engine.doc.hasMesh()) {
          const float barH = std::round(17.f * uiScale);
          const ImVec2 ba(ta.x + 2.f * uiScale, tb.y - barH - 2.f * uiScale);
          const ImVec2 bb(tb.x - 2.f * uiScale, tb.y - 2.f * uiScale);
          const float midX = std::round((ba.x + bb.x) * 0.5f);
          const ImVec2 mp = ImGui::GetIO().MousePos;
          if (mp.y >= ba.y && mp.y <= bb.y && mp.x >= ba.x && mp.x <= bb.x) {
            hoverAction = mp.x < midX ? 1 : 2;
          }
          const ImRect fRect(ba, ImVec2(midX - 1.f, bb.y));
          const ImRect mRect(ImVec2(midX + 1.f, ba.y), bb);
          dl->AddRectFilled(fRect.Min, fRect.Max,
                            hoverAction == 1 ? ui::themeColor(th.accentDeep, 0.96f) : ui::themeColor(th.plate, 0.90f),
                            2.5f * uiScale);
          dl->AddRectFilled(mRect.Min, mRect.Max,
                            hoverAction == 2 ? ui::themeColor(th.accentDeep, 0.96f) : ui::themeColor(th.plate, 0.90f),
                            2.5f * uiScale);
          ImGui::SetWindowFontScale(0.78f);
          const char* fLbl = T_("+Fill");
          const char* mLbl = T_("+Mask");
          const ImVec2 fs = ImGui::CalcTextSize(fLbl), ms = ImGui::CalcTextSize(mLbl);
          dl->AddText(ImVec2(std::round((fRect.Min.x + fRect.Max.x - fs.x) * 0.5f),
                             std::round((fRect.Min.y + fRect.Max.y - fs.y) * 0.5f)),
                      hoverAction == 1 ? ui::themeColor(th.onAccent) : ui::themeColor(th.text, 0.92f), fLbl);
          dl->AddText(ImVec2(std::round((mRect.Min.x + mRect.Max.x - ms.x) * 0.5f),
                             std::round((mRect.Min.y + mRect.Max.y - ms.y) * 0.5f)),
                      hoverAction == 2 ? ui::themeColor(th.onAccent) : ui::themeColor(th.text, 0.92f), mLbl);
          ImGui::SetWindowFontScale(1.f);
        }
        dl->AddRect(ta, tb, sel ? ui::themeColor(th.accent) : ui::themeColor(th.border, 0.85f), r, 0, sel ? 2.f : 1.f);
      }
      if (tileClicked) {
        engine.selectMaterial(e.def.id);
        if (hoverAction == 1) {
          addFillLayerUI(-1.f);
          setStatus(F_("Added Fill layer: %s", e.def.name.c_str()));
        } else if (hoverAction == 2) {
          addFillLayerUI(0.f);
          engine.painter.maskValue = 1.f;
          if (tool != ViewportTool::Paint) selectTool(ViewportTool::Paint);
          setStatus(F_("Added %s with a black mask: paint on the model to show it", e.def.name.c_str()));
        }
      }
      if (!t && onScreen) ui::loadingSpinner(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    }
    if (ImGui::IsItemVisible()) {
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects["materials.tile:" + e.def.id] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
    }
    // (0.22.5) dragged onto the layer stack: onto a fill layer it replaces the material, elsewhere it
    // makes a fill layer
    if (engine.features.on("drag_drop") && ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload("PATINA_MATERIAL", e.def.id.c_str(), e.def.id.size() + 1);
      ImGui::Image(texId(t), ImVec2(40, 40) * uiScale);
      ImGui::SameLine();
      ImGui::BeginGroup();
      ImGui::TextUnformatted(e.def.name.c_str());
      ImGui::TextDisabled("%s", dropHint.empty() ? T_("Drop on a fill layer to use it there") : dropHint.c_str());
      ImGui::EndGroup();
      dropHint.clear();
      ImGui::EndDragDropSource();
    }
    if (!e.def.builtin && !list) {
      // Subtle badge only for custom user materials (keeping the 80 built-in tiles clean)
      ImVec2 a = ImGui::GetItemRectMin() + ImVec2(4, 4) * uiScale;
      ImVec2 sz = ImGui::CalcTextSize("U") + ImVec2(6, 2) * uiScale;
      ImDrawList* dl = ImGui::GetWindowDrawList();
      dl->AddRectFilled(a, a + sz, ui::themeColor(th.accentDeep, 0.88f), 3.f * uiScale);
      dl->AddText(a + ImVec2(3, 1) * uiScale, ui::themeColor(th.onAccent), "U");
    }
    if (ImGui::IsItemHovered() && !ImGui::GetDragDropPayload())
      ImGui::SetTooltip(T_("%s\n%s  |  %s\n%s\nid: %s\n\nClick to paint with it. Drag it onto a fill layer to use it there."), e.def.name.c_str(),
                        e.def.category.c_str(), e.def.builtin ? T_("Patina default library") : T_("your library"), e.def.description.c_str(),
                        e.def.id.c_str());
    if (ImGui::BeginPopupContextItem()) {
      if (contextMenus()) ImGui::TextDisabled("%s", e.def.name.c_str()), ImGui::Separator();
      if (ImGui::MenuItem(L_("Paint with This"))) engine.selectMaterial(e.def.id);
      if (ImGui::MenuItem(L_("Add as Fill Layer"))) {
        MaterialRef r = engine.painter.material;
        r.id = e.def.id;
        engine.doc.addFillLayer(r, e.def.name);
      }
      if (contextMenus()) {
        Layer* fl = engine.doc.selectedLayer();
        if (ImGui::MenuItem(L_("Use on the Selected Fill Layer"), nullptr, false, fl && fl->type == LayerType::Fill)) {
          MaterialRef r = fl->material;
          std::string oldName;
          if (auto* oe = engine.materials.find(r.id)) oldName = oe->def.name;
          r.id = e.def.id;
          engine.doc.replaceFillMaterial(engine.doc.selected, r, oldName, e.def.name);
        }
        if (ImGui::MenuItem(L_("Copy Its ID"))) ImGui::SetClipboardText(e.def.id.c_str());
      }
      if (e.def.type == MaterialType::Procedural && ImGui::MenuItem(L_("Edit / Duplicate..."))) {
        editMaterial = e.def;
        if (e.def.builtin) {
          editMaterial.id = "user_" + e.def.id;
          editMaterial.name = F_("%s (custom)", e.def.name.c_str());
          editMaterial.category = "User";
        }
        editMaterialDirty = true;
        showMaterialEditor = true;
      }
      if (e.def.type == MaterialType::Image && !e.def.builtin && e.def.maps.count("normal")) {
        bool dx = e.def.normalDirectX;
        if (ImGui::MenuItem(L_("Normal Map Is DirectX (Green Down)"), nullptr, dx)) {
          pendingMaterialSave = std::make_unique<MaterialDef>(e.def);
          pendingMaterialSave->normalDirectX = !dx;
        }
        if (ImGui::IsItemHovered())
          ImGui::SetTooltip("%s", T_("Tick when bumps look like dents. Unreal and DirectX exports use this convention."));
      }
      if (!e.def.builtin && ImGui::MenuItem(L_("Delete from Library"))) removeId = e.def.id;
      ImGui::EndPopup();
    }
    if (!list) {
      tileName(e.def.name, tileW, sel);
      ImGui::EndGroup();
    }
    ImGui::PopID();
    ++i;
  }
  // (after the loop: the list it walks stays whole)
  if (!removeId.empty()) engine.materials.removeUserMaterial(removeId);
  if (contextMenus() && ImGui::BeginPopupContextWindow("##matsctx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
    materialsEmptyMenu(), ImGui::EndPopup();
  ImGui::EndChild();
  endPanel();
  if (pendingMaterialSave) {
    std::string err;
    std::string id = pendingMaterialSave->id;
    if (engine.materials.saveUserMaterial(*pendingMaterialSave, &err)) {
      if (auto* e = engine.materials.find(id)) engine.materials.rebake(*e), e->gpu.thumbnail = Texture2D();
      engine.markSceneComposite();  // (1.2) every object that fills with it
      setStatus(F_("Updated material %s", pendingMaterialSave->name.c_str()));
    } else {
      showError(T_("Could not update the material"), err);
    }
    pendingMaterialSave.reset();
  }
}

// (0.22.5) the smart materials as tiles: click to add one above the selection, or drag it into the stack
void App::drawSmartMaterialTiles() {
  Document& d = engine.doc;
  const ui::Theme& th = ui::theme();
  ImGui::SetNextItemWidth(160 * uiScale);
  ImGui::InputTextWithHint("##smartsearch", T_("search"), &materialFilter);
  {
    const float viewW = (materialList ? 0.f : 128.f * uiScale + ImGui::GetStyle().ItemSpacing.x) +
                        2.f * ImGui::GetFrameHeight() + 6.f * uiScale;
    const char* hint = T_("Click to add one above the selected layer, or drag it to where you want it in the stack.");
    const float rightEdge = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    if (ImGui::GetItemRectMax().x + 24.f * uiScale + ImGui::CalcTextSize(hint).x + viewW <= rightEdge) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", hint);
    }
    if (ImGui::GetItemRectMax().x + 10.f * uiScale + viewW <= rightEdge) {
      ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - viewW);
    }
  }
  materialViewControls();
  ImGui::Separator();
  std::string filter = materialFilter;
  std::transform(filter.begin(), filter.end(), filter.begin(), ::tolower);
  const bool list = materialList;
  const float cell = std::round(materialTile * uiScale), tileW = cell + 2.f * ImGui::GetStyle().FramePadding.x;
  const float rowH = std::round(34.f * uiScale);
  ImGui::BeginChild("##smartgrid", ImVec2(0, 0), ImGuiChildFlags_None,
                    ImGui::GetIO().KeyCtrl && !list ? ImGuiWindowFlags_NoScrollWithMouse : ImGuiWindowFlags_None);
  materialTileZoom();
  forgetRects(engine.uiRects, "smart.tile:");
  const int cols = tileColumns(tileW);
  int i = 0, bakes = 0;
  // (the files read again now and then: one saved shows up)
  if (nowSeconds() - smartListAt > 4.0) smartList = listSmartMaterials(), smartListAt = nowSeconds();
  for (auto& m : smartList) {
    if (!filter.empty()) {
      std::string n = m.name + " " + m.description + " " + m.id;
      std::transform(n.begin(), n.end(), n.begin(), ::tolower);
      if (n.find(filter) == std::string::npos) continue;
    }
    if (!list && i % cols) ImGui::SameLine();
    GLuint t = 0;
    bool waiting = false;  // (1.2.15: its picture is still being made)
    if (auto* e = m.tileMaterial.empty() ? nullptr : engine.materials.find(m.tileMaterial)) {
      t = e->gpu.thumbnail.id();
      const bool onScreen = ImGui::IsRectVisible(ImVec2(tileW, list ? rowH : tileW));
      if (!t && bakes < 2 && onScreen)
        t = engine.materials.thumbnail(*e, engine.env, false), ++bakes;
      waiting = !t && onScreen;
    }
    ImGui::PushID(m.path.c_str());
    bool clicked = false;
    if (list) {
      // (1.2.3) the list: a small picture, the name, and where it comes from
      ImVec2 p0 = ImGui::GetCursorScreenPos();
      clicked = ImGui::Selectable("##row", false, ImGuiSelectableFlags_None, ImVec2(0, rowH));
      ImDrawList* dl = ImGui::GetWindowDrawList();
      float pic = rowH - 2.f * uiScale;
      ImVec2 a = p0 + ImVec2(2.f * uiScale, (rowH - pic) * 0.5f);
      if (t) dl->AddImage(texId(t), a, a + ImVec2(pic, pic));
      else dl->AddRectFilled(a, a + ImVec2(pic, pic), ImGui::GetColorU32(ImGuiCol_FrameBg), 3.f * uiScale);
      if (waiting) ui::loadingSpinner(a, a + ImVec2(pic, pic));
      float tx = a.x + pic + 8.f * uiScale, room = ImGui::GetItemRectMax().x - tx - 4.f * uiScale;
      float lh = ImGui::GetTextLineHeight();
      ImVec2 top(tx, p0.y + rowH * 0.5f - lh);
      dl->AddText(top, ImGui::GetColorU32(ImGuiCol_Text), fitText(m.name, room).c_str());
      dl->AddText(top + ImVec2(0, lh), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                  fitText(m.builtin ? T_("Patina default library") : T_("your library"), room).c_str());
    } else {
      ImGui::BeginGroup();
      ImGui::PushStyleColor(ImGuiCol_Button, th.child);
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, th.frameHovered);
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, th.frameActive);
      clicked = t ? ImGui::ImageButton("##t", texId(t), ImVec2(cell, cell)) : ImGui::Button("##t", ImVec2(tileW, cell + 2.f * ImGui::GetStyle().FramePadding.y));
      ImGui::PopStyleColor(3);
      {
        ImVec2 ta = ImGui::GetItemRectMin(), tb = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRect(ta, tb, ui::themeColor(th.border, 0.85f), ImGui::GetStyle().FrameRounding, 0, 1.f);
      }
      if (waiting) ui::loadingSpinner(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    }
    if (ImGui::IsItemVisible()) {
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects["smart.tile:" + m.id] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
    }
    if (!list) {
      ImVec2 a = ImGui::GetItemRectMin() + ImVec2(4, 4) * uiScale;
      ImVec2 sz = ImGui::CalcTextSize("S") + ImVec2(6, 2) * uiScale;
      ImDrawList* dl = ImGui::GetWindowDrawList();
      dl->AddRectFilled(a, a + sz, m.builtin ? ui::themeColor(th.accentDeep, 0.88f) : IM_COL32(60, 140, 190, 230), 3.f * uiScale);
      dl->AddText(a + ImVec2(3, 1) * uiScale, ui::themeColor(th.onAccent), "S");
    }
    if (contextMenus() && ImGui::BeginPopupContextItem("##smartctx")) {
      ImGui::TextDisabled("%s", m.name.c_str());
      ImGui::Separator();
      if (ImGui::MenuItem(L_("Add Above the Selected Layer"))) clicked = true;
      if (ImGui::MenuItem(L_("Copy Its ID"))) ImGui::SetClipboardText(m.id.c_str());
      ImGui::Separator();
      if (ImGui::MenuItem(L_("Open the Smart Materials Folder"))) {
#ifdef _WIN32
        std::string url = "file:///" + paths::ensureDir(paths::userDataDir() / "smart_materials").generic_string();
#else
        std::string url = "file://" + paths::ensureDir(paths::userDataDir() / "smart_materials").generic_string();
#endif
        SDL_OpenURL(url.c_str());
      }
      ImGui::EndPopup();
    }
    if (clicked) {
      std::string err;
      if (applySmartMaterial(d, m.path, &err) < 0) showError(T_("Could not apply the smart material"), err);
      else setStatus(F_("Added the smart material %s", m.name.c_str()));
    }
    if (engine.features.on("drag_drop") && ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload("PATINA_SMART", m.path.c_str(), m.path.size() + 1);
      if (t) ImGui::Image(texId(t), ImVec2(40, 40) * uiScale), ImGui::SameLine();
      ImGui::BeginGroup();
      ImGui::TextUnformatted(m.name.c_str());
      ImGui::TextDisabled("%s", dropHint.empty() ? T_("Drop it in the layer stack") : dropHint.c_str());
      ImGui::EndGroup();
      dropHint.clear();
      ImGui::EndDragDropSource();
    }
    if (ImGui::IsItemHovered() && !ImGui::GetDragDropPayload())
      ImGui::SetTooltip(T_("%s\n%s%s\n\nClick to add it above the selected layer, or drag it into the layer stack."), m.name.c_str(),
                        m.description.c_str(), m.hasPaint ? T_("\n(includes painted textures)") : "");
    if (!list) {
      tileName(m.name, tileW);
      ImGui::EndGroup();
    }
    ImGui::PopID();
    ++i;
  }
  ImGui::EndChild();
}

// (0.22.5) the smart masks as tiles: click to give one to the selected layer, or drag it onto a layer
void App::drawSmartMaskTiles() {
  Document& d = engine.doc;
  static const char* kWhat[MaskGenerator::Count] = {
      "",
      N_("The sharp, outward edges: worn paint, scuffs"),
      N_("Creases and dents: dirt and grime gather there"),
      N_("Where light hardly reaches: dust, dark corners"),
      N_("From the bottom up: dirt from the ground, damp"),
      N_("Random patches: breaks up wear and color"),
      N_("Surfaces facing one way (up at first): dust, snow, moss"),
      N_("One material slot from Blender: a part of the model"),
      N_("Thin parts where light shines through: ears, fingers, leaves"),
      N_("Dark to light across the model, the way you choose: fades, two-tone parts"),
      N_("Streaks running down the sides: rain marks, rust runs, leaks"),
  };
  static const char* kName[MaskGenerator::Count] = {"",
                                                    N_("Edges"),
                                                    N_("Cavity"),
                                                    N_("Occlusion"),
                                                    N_("Height gradient"),
                                                    N_("Noise"),
                                                    N_("Facing up"),
                                                    N_("Material slot"),
                                                    N_("Thin parts"),
                                                    N_("Gradient"),
                                                    N_("Drips")};
  static_assert(MaskGenerator::Count == 11, "a name and a line for every smart mask");
  int shown = engine.features.on("more_procedural") ? (int)MaskGenerator::Count : (int)MaskGenerator::Gradient;
  const Layer* sel = d.selectedLayer();
  ImGui::TextDisabled("%s", sel ? F_("Click to give the selected layer (%s) a smart mask, or drag one onto any layer.", sel->name.c_str()).c_str()
                                : T_("Drag a smart mask onto a layer."));
  ImGui::Separator();
  float w = 150.f * uiScale, h = 58.f * uiScale;
  ImGui::BeginChild("##maskgrid");
  const int cols = tileColumns(w);
  for (int t = 1, i = 0; t < shown; ++t, ++i) {
    if (i % cols) ImGui::SameLine();
    ImGui::PushID(t);
    bool give = ImGui::Button(L_(kName[t]), ImVec2(w, h));
    if (contextMenus() && ImGui::BeginPopupContextItem("##smctx")) {
      if (ImGui::MenuItem(L_("Give It to the Selected Layer"), nullptr, false, sel != nullptr)) give = true;
      if (ImGui::MenuItem(L_("New Fill Layer with This Mask"))) {
        addFillLayerUI(-1);
        if (d.selectedLayer()) d.addSmartMask(d.selected, t), d.editMask = false;
        give = false;
        sel = d.selectedLayer();
      }
      ImGui::EndPopup();
    }
    if (give && sel) d.addSmartMask(d.selected, t), d.editMask = false, setStatus(F_("Smart mask on %s", sel->name.c_str()));
    {
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects[std::string("smartmask.tile:") + maskGeneratorName(t)] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
    }
    if (engine.features.on("drag_drop") && ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload("PATINA_SMARTMASK", &t, sizeof t);
      ImGui::Text(T_("Smart mask: %s"), T_(kName[t]));
      ImGui::TextDisabled("%s", dropHint.empty() ? T_("Drop it on a layer") : dropHint.c_str());
      dropHint.clear();
      ImGui::EndDragDropSource();
    }
    if (ImGui::IsItemHovered() && !ImGui::GetDragDropPayload()) ImGui::SetTooltip(T_("%s\n\nClick: on the selected layer. Drag: onto any layer."), T_(kWhat[t]));
    ImGui::PopID();
  }
  ImGui::EndChild();
}

// (1.2.3) How the materials (and smart materials) show: tiles, as big as the slider says, or a list of names with a small
// picture each
void App::materialViewControls() {
  const float h = ImGui::GetFrameHeight();
  using ui::IconState;
  if (iconButton("materials.view_tiles", "view_grid", T_("Tiles"), materialList ? IconState::Normal : IconState::Chosen, h,
                 T_("Pictures in a grid")))
    materialList = false;
  ImGui::SameLine(0, 2.f * uiScale);
  if (iconButton("materials.view_list", "view_list", T_("List"), materialList ? IconState::Chosen : IconState::Normal, h,
                 T_("Names in a list, each with a small picture")))
    materialList = true;
  if (!materialList) {
    ImGui::SameLine();
    ImGui::SetNextItemWidth(124 * uiScale);
    ImGui::SliderFloat("##tilesize", &materialTile, 48.f, 192.f, T_("Size %.0f"));
    {
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects["materials.tile_size"] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
    }
    ui::drawSliderFill((materialTile - 48.f) / (192.f - 48.f));
    ImGui::SetItemTooltip("%s", T_("How big the pictures are (Ctrl+mouse wheel over them does it too)"));
  }
}

void App::materialTileZoom() {
  ImGuiIO& io = ImGui::GetIO();
  if (!materialList && io.KeyCtrl && io.MouseWheel != 0.f && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))
    materialTile = std::clamp(std::round(materialTile * (io.MouseWheel > 0.f ? 1.12f : 1.f / 1.12f)), 48.f, 192.f);
}

// the material editor's live sphere and tile, through a temporary library entry
void App::editorPreview(const MaterialDef& m, float size) {
  if (editMaterialDirty) {
    MaterialDef tmp = m;
    tmp.id = "__preview__";
    tmp.type = MaterialType::Procedural;
    editPreviewEntry = engine.materials.upsertTransient(tmp);
    editMaterialDirty = false;
  }
  if (editPreviewEntry) {
    GLuint t = engine.materials.thumbnail(*editPreviewEntry, engine.env);
    ImGui::Image(texId(t), ImVec2(size, size) * uiScale);
    ImGui::SameLine();
    ImGui::Image(texId(editPreviewEntry->gpu.color.id()), ImVec2(size, size) * uiScale);
  }
}

void App::drawMaterialEditor() {
  if (!showMaterialEditor) return;
  // (1.2.8) the Blender layout shows it in the sidebar's Material Edit tab (as a window it hid behind the layout)
  if (blenderOn()) {
    showMaterialEditor = false;
    blui.side = SideTab::MaterialEdit, blui.sideOpen = true;
    return;
  }
  ImGui::SetNextWindowSize(ImVec2(440, 760) * uiScale, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin(L_("Material Editor"), &showMaterialEditor)) {
    ImGui::End();
    return;
  }
  materialEditorBody();
  ImGui::End();
}

void App::materialEditorBody() {
  MaterialDef& m = editMaterial;
  ProcParams& p = m.proc;
  bool ch = false;
  ui::propInputText(L_("Id"), &m.id);
  ui::propInputText(L_("Name"), &m.name);
  ui::propInputText(L_("Category"), &m.category);
  bool labeled = engine.features.on("more_procedural");
  if (labeled) editorPreview(m, 120.f);  // at the top, where it stays in view
  auto gens = generatorNames();
  const GeneratorInfo& gi = generatorInfo(p.generator);
  if (!labeled) {
    if (ui::propBeginCombo(L_("Generator"), gens[std::clamp(p.generator, 0, (int)gens.size() - 1)].c_str())) {
      for (int i = 0; i < (int)gens.size(); ++i)
        if (ImGui::Selectable(gens[i].c_str(), i == p.generator)) p.generator = i, ch = true;
      ImGui::EndCombo();
    }
  } else if (ui::propBeginCombo(L_("Generator"), T_(gi.name), ImGuiComboFlags_HeightLarge)) {
    // grouped, by name
    std::vector<std::string> groups;
    for (int i = 0; i < (int)gens.size(); ++i)
      if (std::find(groups.begin(), groups.end(), generatorInfo(i).group) == groups.end()) groups.push_back(generatorInfo(i).group);
    for (auto& g : groups) {
      ImGui::SeparatorText(T_(g.c_str()));
      for (int i = 0; i < (int)gens.size(); ++i) {
        const GeneratorInfo& o = generatorInfo(i);
        if (g != o.group) continue;
        ImGui::PushID(i);
        if (ImGui::Selectable(L_(o.name), i == p.generator)) p.generator = i, ch = true;
        if (i == p.generator) ImGui::SetItemDefaultFocus();
        ImGui::SetItemTooltip("%s", o.id);
        ImGui::PopID();
      }
    }
    ImGui::EndCombo();
  }
  // what colors A, B and C are for; an unused one is hidden
  std::string colorFor[3] = {L_("Color A"), L_("Color B"), L_("Color C")};
  bool colorUsed[3] = {true, true, true};
  if (labeled) {
    std::string c = T_(gi.colors);  // (a translation keeps the '|'s)
    for (int k = 0; k < 3; ++k) {
      size_t bar = c.find('|');
      std::string part = c.substr(0, bar);
      colorUsed[k] = !part.empty();
      colorFor[k] = part + " (" + char('A' + k) + ")###color";
      c = bar == std::string::npos ? "" : c.substr(bar + 1);
    }
  }
  vec3* cols[3] = {&p.colorA, &p.colorB, &p.colorC};
  for (int k = 0; k < 3; ++k)
    if (colorUsed[k]) {
      ImGui::PushID(k);
      ch |= ui::propColorEdit3(colorFor[k].c_str(), &cols[k]->x);
      ImGui::PopID();
    }
  ch |= ui::propSliderFloat2(L_("Roughness A/B"), &p.roughness.x, 0.f, 1.f);
  ch |= ui::propSliderFloat2(L_("Metallic A/B"), &p.metallic.x, 0.f, 1.f);
  ch |= ui::propSliderFloat(L_("Pattern scale"), &p.scale, 1.f, 32.f, "%.0f");
  ch |= ui::propSliderFloat(L_("Detail"), &p.detail, 1.f, 8.f, "%.0f");
  ch |= ui::propSliderFloat(L_("Seed"), &p.seed, 0.f, 100.f);
  ch |= ui::propSliderFloat(L_("Height"), &p.heightAmp, 0.f, 1.f);
  ch |= ui::propSliderFloat(L_("Variation"), &p.variation, 0.f, 1.f);
  ch |= ui::propSliderFloat(L_("Normal strength"), &p.normalStrength, 0.f, 4.f);
  if (!labeled) {
    ch |= ImGui::SliderFloat4(L_("Extra"), &p.extra.x, 0.f, 4.f);
    helpMarker(T_("Generator specific: rust/chipped paint x = coverage; tiles x = mortar, y = aspect, z = brick offset;\n"
                  "scratched metal x = scratch count; two-tone x = bias, y = softness"));
  } else {
    bool any = false;
    for (int k = 0; k < 4; ++k) any |= gi.extra[k].label != nullptr;
    if (any) ImGui::SeparatorText(T_(gi.name));
    for (int k = 0; k < 4; ++k) {
      const GeneratorSetting& st = gi.extra[k];
      if (!st.label) continue;
      float& v = p.extra[k];
      ImGui::PushID(100 + k);
      if (st.options) {
        std::vector<std::string> opts;
        std::string o = T_(st.options);  // (a translation keeps the '|'s)
        for (size_t a = 0;;) {
          size_t b = o.find('|', a);
          opts.push_back(o.substr(a, b == std::string::npos ? std::string::npos : b - a));
          if (b == std::string::npos) break;
          a = b + 1;
        }
        int cur = std::clamp((int)std::floor(v + 0.5f), 0, (int)opts.size() - 1);
        if (ui::propBeginCombo(L_(st.label), opts[cur].c_str())) {
          for (int i = 0; i < (int)opts.size(); ++i)
            if (ImGui::Selectable(opts[i].c_str(), i == cur)) v = (float)i, ch = true;
          ImGui::EndCombo();
        }
      } else {
        // 0 stands for the default where there is one: the slider says so
        char fmt[48];
        if (st.def > 0.f && v == 0.f) std::snprintf(fmt, sizeof fmt, T_("default (%g)"), st.def);
        else std::snprintf(fmt, sizeof fmt, "%%.%df", st.hi - st.lo > 3.f ? 1 : 2);
        ch |= ui::propSliderFloat(L_(st.label), &v, st.lo, st.hi, fmt);
      }
      if (st.help) ImGui::SetItemTooltip("%s", T_(st.help));
      {
        ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        engine.uiRects["editor.extra:" + std::to_string(k)] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
      }
      ImGui::PopID();
    }
    ImGui::SeparatorText(T_("Wear and wobble"));
    ch |= ui::propSliderFloat(L_("Grime"), &p.grime, 0.f, 1.f);
    ImGui::SetItemTooltip("%s", T_("Dirt settles in the low parts: grout, gaps, grooves, cracks"));
    if (p.grime > 0.f) ch |= ui::propColorEdit3(L_("Grime color"), &p.grimeColor.x);
    ch |= ui::propSliderFloat(L_("Worn edges"), &p.wear, 0.f, 1.f);
    ImGui::SetItemTooltip("%s", T_("Raised edges wear to a lighter color and get a little smoother"));
    if (p.wear > 0.f) ch |= ui::propColorEdit3(L_("Edge color"), &p.wearColor.x);
    ch |= ui::propSliderFloat(L_("Warp"), &p.warp, 0.f, 1.f);
    ImGui::SetItemTooltip("%s", T_("Wobbles the pattern: wavy stripes, uneven bricks, hand-drawn lines"));
    if (p.warp > 0.f) ch |= ui::propSliderFloat(L_("Warp size"), &p.warpScale, 1.f, 16.f, "%.0f");
    ImGui::Separator();
  }
  if (engine.features.on("more_channels")) {
    ImGui::SeparatorText(T_("Surface"));
    if (generatorHasHoles(p.generator)) {
      ch |= ImGui::Checkbox(L_("Cut out holes"), &p.cutout);
      ImGui::SetItemTooltip("%s", T_("The pattern's holes are see-through (opacity 0): nets, lace, leaves, hair cards, grilles"));
      {
        ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        engine.uiRects["editor.cutout"] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
      }
    }
    ch |= ui::propSliderFloat(L_("Opacity"), &p.opacity, 0.f, 1.f);
    ImGui::SetItemTooltip("%s", T_("1 is solid; lower lets what is behind show through (chiffon, glass, ghosts)"));
    ch |= ui::propSliderFloat(L_("Sheen"), &p.sheen, 0.f, 1.f);
    ImGui::SetItemTooltip("%s", T_("A soft light at grazing angles: velvet, satin, fur, peach skin"));
    ch |= ui::propSliderFloat(L_("Clearcoat"), &p.coat, 0.f, 1.f);
    ImGui::SetItemTooltip("%s", T_("A smooth varnish on top: car paint, lacquered wood, nail polish"));
    ch |= ui::propSliderFloat(L_("Subsurface"), &p.subsurface, 0.f, 1.f);
    ImGui::SetItemTooltip("%s", T_("Light that goes in and comes out softer: skin, wax, leaves, marble"));
  }
  ch |= ui::propColorEdit3(L_("Emissive"), &p.emissive.x);
  ch |= ui::propSliderFloat(L_("Default scale"), &m.defaultScale, 0.05f, 10.f, "%.2f", ImGuiSliderFlags_Logarithmic);
  if (ch) editMaterialDirty = true;  // (the preview at the top catches up next frame)
  if (!engine.features.on("more_procedural")) editorPreview(m, 160.f);
  if (ImGui::Button(L_("Save to library"))) {
    m.type = MaterialType::Procedural;
    std::string err;
    if (auto* e = engine.materials.saveUserMaterial(m, &err)) {
      engine.selectMaterial(e->def.id);
      setStatus(F_("Saved material %s", m.name.c_str()));
    } else {
      setStatus(err);
    }
  }
  ImGui::SameLine();
  if (ImGui::Button(L_("Paint with preview")) && editPreviewEntry) engine.selectMaterial("__preview__");
}

void App::drawBrushes() {
  beginPanel(L_("Brushes"));
  const ui::Theme& th = ui::theme();
  // (1.2) brushes of your own: images or Photoshop .abr files, copied into your brushes folder
  if (ImGui::SmallButton(L_("Import brushes..."))) openFileDialog(DialogPurpose::ImportBrushes);
  ImGui::SetItemTooltip("%s", T_("Brush images (PNG, JPEG, TGA, PSD...) or Photoshop brushes (.abr): each becomes a brush.\n"
                                 "They are copied into your brushes folder. You can also drop them on this panel."));
  ImGui::SameLine();
  if (ImGui::SmallButton(L_("Open the folder"))) openFolder(paths::ensureDir(BrushLibrary::userDir()));
  ImGui::SetItemTooltip("%s", T_("Images and .abr files put in it, or in folders inside it (a group each), become brushes by themselves"));
  float cell = 64.f * uiScale, tileW = cell + 2.f * ImGui::GetStyle().FramePadding.x;
  const float tileH = cell + 2.f * ImGui::GetStyle().FramePadding.y;
  int cols = tileColumns(tileW);
  forgetRects(engine.uiRects, "brushes.tile:");
  std::string lastCat;
  int i = 0;
  for (auto& p : engine.brushes.presets()) {
    if (brushCategoryOnly && !brushCategoryShown.empty() && p.category != brushCategoryShown) continue;  // (1.2.7: the shelf's)
    if (p.category != lastCat) {
      ImGui::SeparatorText(p.category.c_str());
      lastCat = p.category;
      i = 0;
    }
    if (i % cols) ImGui::SameLine();
    ImGui::PushID(p.id.c_str());
    ImGui::BeginGroup();
    bool sel = engine.selectedBrushId == p.id;
    ImGui::PushStyleColor(ImGuiCol_Button, sel ? ImVec4(th.accentDeep.x * 0.30f + th.child.x * 0.70f,
                                                        th.accentDeep.y * 0.30f + th.child.y * 0.70f,
                                                        th.accentDeep.z * 0.30f + th.child.z * 0.70f, 1.f)
                                               : th.child);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, th.frameHovered);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, th.frameActive);
    // (1.2.15) only the tiles on screen ask for their pictures, which are read on worker threads (a spinner till then):
    // every tip's image was read at once, in one frame, and a folder of hundreds held the window for seconds
    const bool onScreen = ImGui::IsRectVisible(ImVec2(tileW, tileH + 2.f * ImGui::GetTextLineHeightWithSpacing()));
    const GLuint prev = onScreen ? engine.brushes.previewTexture(p) : 0;
    if (prev ? ImGui::ImageButton("##b", texId(prev), ImVec2(cell, cell)) : ImGui::Button("##b", ImVec2(tileW, tileH)))
      engine.selectBrush(p.id);
    ImGui::PopStyleColor(3);
    {
      ImVec2 ta = ImGui::GetItemRectMin(), tb = ImGui::GetItemRectMax();
      ImGui::GetWindowDrawList()->AddRect(ta, tb, sel ? ui::themeColor(th.accent) : ui::themeColor(th.border, 0.85f),
                                          ImGui::GetStyle().FrameRounding, 0, sel ? 2.f : 1.f);
    }
    if (!prev && onScreen) ui::loadingSpinner(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    if (ImGui::IsItemVisible()) {
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      ImVec2 cMin = ImGui::GetWindowDrawList()->GetClipRectMin(), cMax = ImGui::GetWindowDrawList()->GetClipRectMax();
      if (a.y >= cMin.y - 2.f && b.y <= cMax.y + 2.f) {
        engine.uiRects["brushes.tile:" + p.id] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
      }
    }
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s  (%.0f px · %.0f%%)", p.name.c_str(), p.size, p.flow * 100.f);
    if (contextMenus() && ImGui::BeginPopupContextItem("##brushctx")) {
      ImGui::TextDisabled("%s", p.name.c_str());
      ImGui::Separator();
      if (ImGui::MenuItem(L_("Paint with This Brush"))) engine.selectBrush(p.id);
      if (ImGui::MenuItem(L_("Copy Its ID"))) ImGui::SetClipboardText(p.id.c_str());
      ImGui::Separator();
      brushesEmptyMenu();
      ImGui::EndPopup();
    }
    tileName(p.name, tileW, sel);
    ImGui::EndGroup();
    ImGui::PopID();
    ++i;
  }
  if (contextMenus() && ImGui::BeginPopupContextWindow("##brushesctx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
    brushesEmptyMenu(), ImGui::EndPopup();
  endPanel();
}

// ------------------------------------------------------------------ texture set / environment

// (0.46) the texture set's resolution and how the model's faces share textures: the Texture Set panel and the Guided
// layout's Model step
void App::textureSetupUI() {
  Document& d = engine.doc;
  ImGui::PushID("##tex_setup");
  const int sizes[] = {512, 1024, 2048, 4096};
  const char* sizeLabels[] = {"512", "1024", "2048", "4096"};
  int cur = 2;
  for (int i = 0; i < 4; ++i)
    if (sizes[i] == d.tileRes()) cur = i;

  // 1-click segmented resolution pills (512 | 1024 | 2048 | 4096)
  {
    ui::propBegin(L_("Resolution"));
    const float sp = std::round(3.f * uiScale);
    const float avail = ImGui::GetContentRegionAvail().x;
    const float pw = std::max(28.f, std::floor((avail - sp * 3.f) / 4.f));
    for (int i = 0; i < 4; ++i) {
      if (i) ImGui::SameLine(0, sp);
      if (ui::pillButton(sizeLabels[i], cur == i, ImVec2(pw, 0)) && cur != i) {
        std::string why;
        if (!Document::atlasFits(sizes[i], d.mesh.tiles.grid, &why)) {
          setStatus(why);
        } else {
          d.changeResolution(sizes[i]);
          setStatus(d.mesh.tiles.active() ? F_("Texture set resolution: %d px per tile", sizes[i])
                                          : F_("Texture set resolution: %d × %d px", sizes[i], sizes[i]));
        }
      }
      if (d.mesh.tiles.active() && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T_("Each texture set / UDIM tile gets this resolution"));
    }
  }

  // ---- texture tiles: a texture set per material slot, UDIM tiles
  {
    const TileLayout& tl = d.mesh.tiles;
    static const char* modes[] = {N_("One texture"), N_("Per material slot"), N_("UDIM tiles"), N_("Per slot and UDIM")};
    static const char* cmdModes[] = {"single", "material_slots", "udim", "material_slots_udim"};
    const char* shownModes[] = {T_(modes[0]), T_(modes[1]), T_(modes[2]), T_(modes[3])};
    int m = tl.mode & 3;
    if (ui::propCombo(L_("Texture space"), &m, shownModes, 4) && d.hasMesh()) {
      json r;
      if (runCommand("texture_tiles", {{"mode", cmdModes[m]}}, &r))
        setStatus(m == 0   ? std::string(T_("One texture for the whole model"))
                  : m == 2 ? F_("%d UDIM tiles, %d px each", d.mesh.tiles.count(), d.tileRes())
                           : F_("%d texture sets, %d px each", d.mesh.tiles.count(), d.tileRes()));
    }
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T_("One texture: every face shares one 0-1 texture space.\n"
                                 "Per material slot: each Blender material gets its own 0-1 texture space\n"
                                 "(body, clothes, hair...). UDIM tiles: UVs beyond 0-1 (1001, 1002...) each get a tile.\n"
                                 "One layer stack paints seamlessly across all sets."));

    // Concise live texture space summary + New Set action on one row
    const int setCount = tl.active() ? tl.count() : 1;
    ImGui::TextDisabled(setCount > 1 ? T_("%d sets × %d px") : T_("%d set · %d × %d px"),
                        setCount, d.tileRes(), d.tileRes());
    ImGui::SameLine();
    const bool hasSel = d.hasMesh() && !d.selectedFaces().empty();
    const float btnW = ImGui::CalcTextSize(T_("Split Selection to Set...")).x + ImGui::GetStyle().FramePadding.x * 2.f;
    if (ImGui::GetContentRegionAvail().x > btnW)
      ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - btnW);
    if (ImGui::SmallButton(L_("Split Selection to Set...")) && d.hasMesh()) openNewTextureSet();
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", hasSel ? T_("Give the selected faces their own dedicated texture space (e.g. Head vs Body)")
                                     : T_("Open the New Texture Set dialog to split a mesh part or selection into its own texture set"));

    if (tl.active() && engine.features.on("texture_set_tools")) {
      int& curTile = engine.uvOptions.tile;
      curTile = std::clamp(curTile, 0, tl.count() - 1);
      if (ui::propBeginCombo(L_("Active set"), tl.tiles[curTile].name.c_str())) {
        for (int t = 0; t < tl.count(); ++t)
          if (ImGui::Selectable(tl.tiles[t].name.c_str(), t == curTile)) curTile = t;
        ImGui::EndCombo();
      }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("The texture set shown in the UV editor and isolated in 3D"));
      if (ui::pillButton(L_("Isolate in 3D"), engine.viewOptions.isolateSet))
        engine.viewOptions.isolateSet = !engine.viewOptions.isolateSet;
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T_("Dims other texture sets in 3D and restricts strokes to the active set"));
      ImGui::SameLine(0, 4.f * uiScale);
      if (ImGui::SmallButton(L_("Select Faces"))) {
        d.faceSelection.assign(d.mesh.faceCount(), 0);
        for (uint32_t f = 0; f < d.mesh.faceCount(); ++f) d.faceSelection[f] = d.mesh.faceTile(f) == curTile;
        d.updateSelectionFlags();
        setStatus(F_("Selected the faces of %s", tl.tiles[curTile].name.c_str()));
      }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("Select all faces belonging to the active texture set"));
    } else if (tl.active()) {
      std::string names;
      for (int t = 0; t < tl.count() && t < 6; ++t) names += (t ? ", " : "") + tl.tiles[t].name;
      if (tl.count() > 6) names += ", ...";
      ImGui::TextDisabled("%d: %s", tl.count(), names.c_str());
    } else if (d.hasMesh()) {
      static uint64_t sugKey = 0;
      static uint8_t sug = 0;
      uint64_t key = uv::uvHash(d.mesh) ^ d.mesh.faceMaterial.size();
      if (key != sugKey) sugKey = key, sug = Document::detectTileMode(d.mesh);
      if (sug) {
        ImGui::TextColored(ImVec4(1, 0.72f, 0.35f, 1), "%s",
                           (sug & TileBySlot) ? T_("! Material slots overlap in the UV square. Set Texture space to 'Per material slot'")
                                              : T_("! The UVs reach into more than one UDIM tile. Set Texture space to 'UDIM tiles'"));
      }
    }
  }
  ImGui::PopID();
}

// (0.46) the base material under every layer and the 3D view's lighting: the Texture Set panel and the Guided layout's
// Paint step (its Scene tab)
void App::baseMaterialUI() {
  Document& d = engine.doc;
  bool ch = false;
  ImGui::SeparatorText(T_("Base material (below all layers)"));
  ch |= colorEdit(L_("Base color"), d.tex.base.color);
  ch |= ui::propSliderFloat(L_("Roughness"), &d.tex.base.roughness, 0.f, 1.f);
  ch |= ui::propSliderFloat(L_("Metallic"), &d.tex.base.metallic, 0.f, 1.f);
  if (engine.features.on("more_channels")) {
    ch |= ui::propSliderFloat(L_("Opacity"), &d.tex.base.opacity, 0.f, 1.f);
    ch |= ui::propSliderFloat(L_("Sheen"), &d.tex.base.sheen, 0.f, 1.f);
    ch |= ui::propSliderFloat(L_("Clearcoat"), &d.tex.base.coat, 0.f, 1.f);
    ch |= ui::propSliderFloat(L_("Subsurface"), &d.tex.base.subsurface, 0.f, 1.f);
  }
  ch |= ui::propSliderFloat(L_("Height->normal"), &d.tex.heightNormalStrength, 0.f, 30.f);
  ch |= ImGui::Checkbox(L_("Dilate seams (gutter fill)"), &d.tex.dilate);
  if (ch) d.markComposite();
}

void App::lightingUI() {
  ImGui::SeparatorText(T_("Lighting"));
  ui::propSliderFloat(L_("Intensity"), &engine.env.intensity, 0.f, 4.f);
  float rot = glm::degrees(engine.env.rotation);
  if (ui::propSliderFloat(L_("Rotation"), &rot, -180.f, 180.f)) engine.env.rotation = glm::radians(rot);
  ui::propSliderFloat(L_("Exposure"), &engine.env.exposure, 0.1f, 4.f);
  ui::propSliderFloat(L_("Background blur"), &engine.viewOptions.backgroundBlur, 0.f, 5.f);
  if (ImGui::Button(L_("Load HDR..."))) openFileDialog(DialogPurpose::LoadHDR);
  ImGui::SameLine();
  if (ImGui::Button(L_("Studio"))) engine.env.initStudio();
  ImGui::TextDisabled(T_("Environment: %s"), engine.env.name.c_str());
}

void App::drawTextureSet() {
  beginPanel(L_("Texture Set"));
  Document& d = engine.doc;
  textureSetupUI();
  baseMaterialUI();
  ImGui::SeparatorText(T_("Mesh maps"));
  ui::propSliderInt(L_("AO samples"), &d.aoSamples, 8, 512);
  if (ImGui::Button(L_("Bake AO"))) {
    d.tex.bakeAO(d.mesh, d.gpu, d.aoSamples);
    d.markComposite();
  }
  ImGui::SameLine();
  if (ImGui::Button(L_("Bake curvature"))) {
    d.tex.bakeCurvature(d.mesh, d.gpu, &d.bvh);
    d.markComposite();
  }
  ui::propSliderInt(L_("rays##thick"), &d.thicknessRays, 8, 128);
  if (ImGui::Button(L_("Bake thickness"))) {
    d.tex.bakeThickness(d.mesh, d.bvh, d.thicknessRays);
    d.markComposite();
  }
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip(T_("How thick the model is under each texel (casts %d rays per texel).\n"
                         "Thin parts (ears, fins, cloth) for the Thin parts smart mask, subsurface and translucency."),
                      d.thicknessRays);
  ImGui::TextDisabled(T_("AO + bent normals: %s   Curvature: %s%s   Thickness: %s"), d.tex.hasAO() ? T_("baked") : "-",
                      d.tex.hasCurvature() ? T_("baked") : "-", d.tex.curvatureHasDetail() ? T_(" (+ normal map)") : "",
                      d.tex.hasThickness() ? T_("baked") : "-");
  if (ImGui::Button(L_("Bake from high-poly..."))) showHighPoly = true;
  if (d.tex.hasHighNormal()) {
    ImGui::SameLine();
    ImGui::TextDisabled(T_("normal detail from %s"), d.highPolyPath.empty() ? T_("a high-poly mesh") : fs::path(d.highPolyPath).filename().string().c_str());
  }
  lightingUI();
  ImGui::SeparatorText(T_("Mesh"));
  if (d.hasMesh()) {
    ImGui::Text("%s", d.mesh.name.c_str());
    ImGui::Text(T_("%zu vertices  %u faces  %zu triangles  %u UV islands"), d.mesh.positions.size(), d.mesh.faceCount(), d.mesh.tris.size(),
                d.mesh.islandCount);
    ImGui::TextDisabled(T_("Undo memory: %.0f MB on the graphics card, %.0f MB compressed"), d.undo.bytes() / 1048576.0,
                        d.undo.ramBytes() / 1048576.0);
  }
  endPanel();
}

// ------------------------------------------------------------------ Blender

void App::drawBlender() {
  beginPanel(L_("Blender Link"));
  Document& d = engine.doc;
  ImGui::Text(T_("Command server: %s"), serverPort ? ("127.0.0.1:" + std::to_string(serverPort)).c_str() : T_("off"));
  ImGui::Text(T_("Connections: %d"), server.connectionCount());
  ImGui::Separator();
  if (d.bridge.active) {
    ImGui::Text(T_("Linked object: %s"), d.bridge.object.c_str());
    ImGui::Text(T_("Blender port: %d"), d.bridge.blenderPort);
    ImGui::TextWrapped(T_("Exchange: %s"), d.bridge.exchangeDir.c_str());
    if (d.bridge.uvsEdited) ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "%s", T_("UVs edited - they will be sent back"));
    if (d.bridge.slotsEdited)
      ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "%s", T_("Texture sets changed - Blender gets the material slots with the next send"));
    if (ImGui::Button(L_("Send textures to Blender"), ImVec2(-1, 0))) {
      std::string err;
      if (engine.pushToBlender(&err)) setStatus(T_("Sent textures to Blender"));
      else setStatus(F_("Send failed: %s", err.c_str()));
    }
    ImGui::Checkbox(L_("Auto-send after changes"), &engine.autoPushToBlender);
    if (ImGui::Button(L_("Unlink"))) d.bridge.active = false;
  } else {
    ImGui::TextWrapped(
        "%s", T_("Not linked. In Blender: install the Patina Bridge add-on (blender/patina_bridge), then press 'Send to "
                 "Patina' in the 3D view sidebar (N panel > Patina). The mesh opens here with its UVs; painted textures and "
                 "UV edits flow back with 'Send textures to Blender'."));
  }
  if (engine.features.on("blender_library")) {
    ImGui::SeparatorText(T_("Materials in Blender"));
    ImGui::TextWrapped("%s", T_("Every Patina material in Blender's Asset Browser, ready to drag onto objects."));
    ImGui::SetNextItemWidth(110 * uiScale);
    ImGui::Combo(L_("Map size"), &blenderLibSize, "512\0" "1024\0" "2048\0");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(150 * uiScale);
    ImGui::Combo(L_("Mapping"), &blenderLibMapping, Z_("Box (like Patina)\0UV\0"));
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T_("Box: projected from the sides, top and front, so no UVs are needed (tiles per meter).\n"
                                 "UV: follows the object's UV map, with Patina's normal maps."));
    if (ImGui::Button(L_("Add Patina's materials to Blender"), ImVec2(-1, 0))) {
      static const int sizes[] = {512, 1024, 2048};
      try {
        json r = engine.execute("blender_material_library", {{"size", sizes[blenderLibSize]},
                                                              {"mapping", blenderLibMapping ? "uv" : "box"}});
        blenderLibStatus = F_("Blender is building the library in %s. It shows in the Asset Browser as Patina Materials.",
                              r.value("directory", std::string("Documents")).c_str());
      } catch (std::exception& ex) {
        blenderLibStatus = ex.what();
      }
      setStatus(blenderLibStatus);
    }
    {
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects["blender.material_library"] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
    }
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T_("Blender needs the Patina Bridge add-on 0.8 or newer with its live link on.\n"
                                 "Run it again to update the library (new materials, your own materials)."));
    if (!blenderLibStatus.empty()) ImGui::TextWrapped("%s", blenderLibStatus.c_str());
  }
  ImGui::Separator();
  ImGui::SeparatorText(T_("Claude"));
  {
    // whether the Claude desktop app starts this Patina (checked now and then: cheap file read)
    static double lastCheck = -10;
    static bool has = false;
    static std::string result;
    double now = ImGui::GetTime();
    if (now - lastCheck > 5) has = mcp::claudeDesktopHasPatina(), lastCheck = now;
    if (has) ImGui::TextColored(ImVec4(0.5f, 0.85f, 0.5f, 1), "%s", T_("The Claude app can drive this window."));
    else ImGui::TextWrapped("%s", T_("Let Claude in the desktop app paint, unwrap and export here (MCP)."));
    if (ImGui::Button(has ? L_("Set up again") : L_("Connect to Claude app"))) {
      auto r = mcp::setupClaudeDesktop();
      result = r.message;
      setStatus(r.ok ? std::string(T_("Patina added to the Claude app: restart the app")) : r.message);
      lastCheck = -10;
    }
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip(T_("Adds Patina to the MCP servers in the Claude app's claude_desktop_config.json\n"
                           "(a backup of the old file is kept). Command: %s --mcp\n"
                           "Claude Code: claude mcp add patina -- <that command> --mcp"),
                        mcp::mcpCommand().string().c_str());
    if (!result.empty()) ImGui::TextWrapped("%s", result.c_str());
  }
  endPanel();
}

// ------------------------------------------------------------------ console

void App::drawConsole() {
  beginPanel(L_("Console"));  // (1.2.7: also a Properties tab of the Blender layout)
  ImGui::BeginChild("##log", ImVec2(0, -ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_None);
  static uint64_t lastCount = 0;
  for (auto& e : Log::snapshot(400)) {
    ImVec4 col = e.level == LogLevel::Error ? ImVec4(1, 0.4f, 0.4f, 1)
               : e.level == LogLevel::Warn  ? ImVec4(1, 0.8f, 0.4f, 1)
                                            : ImVec4(0.8f, 0.8f, 0.82f, 1);
    ImGui::TextColored(col, "%s", e.text.c_str());
  }
  if (Log::counter() != lastCount) {
    ImGui::SetScrollHereY(1.f);
    lastCount = Log::counter();
  }
  if (contextMenus() && ImGui::BeginPopupContextWindow("##logctx")) consoleContextMenu(), ImGui::EndPopup();
  ImGui::EndChild();
  ImGui::SetNextItemWidth(-1);
  if (ImGui::InputTextWithHint("##cmd", T_("command {json args}   e.g.  set_brush {\"size\": 50}   |   list_commands"), &consoleInput,
                               ImGuiInputTextFlags_EnterReturnsTrue)) {
    std::string line = consoleInput;
    consoleInput.clear();
    auto sp = line.find(' ');
    std::string cmd = line.substr(0, sp);
    json args = json::object();
    try {
      if (sp != std::string::npos) args = json::parse(line.substr(sp + 1));
      json r = engine.execute(cmd, args);
      std::string s = r.dump(1);
      if (s.size() > 4000) s = s.substr(0, 4000) + "...";
      PLOG_I("%s -> %s", cmd.c_str(), s.c_str());
    } catch (std::exception& e) {
      PLOG_E("%s: %s", cmd.c_str(), e.what());
    }
    ImGui::SetKeyboardFocusHere(-1);
  }
  endPanel();
}

// ------------------------------------------------------------------ export dialog

void App::drawExportDialog() {
  if (!showExport) return;
  ImGui::SetNextWindowSize(ImVec2(600, 660) * uiScale, ImGuiCond_FirstUseEver);  // (0.47: room for the files' list)
  if (!ImGui::Begin(L_("Export Textures"), &showExport)) {
    ImGui::End();
    return;
  }
  Document& d = engine.doc;
  if (exportDir.empty()) exportDir = (paths::homeDir() / "patina_export").string();
  {
    std::string fid = ui::propBegin(L_("Folder"));
    const float btnW = ImGui::CalcTextSize("...").x + ImGui::GetStyle().FramePadding.x * 2.f + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(std::max(80.f, ImGui::GetContentRegionAvail().x - btnW));
    ImGui::InputText(fid.c_str(), &exportDir);
    ImGui::SameLine();
    if (ImGui::Button("...")) openFileDialog(DialogPurpose::ExportDir);
  }
  ui::propInputTextWithHint("$mesh", d.mesh.name.c_str(), &exportBaseName);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("Value of $mesh in the file names (empty = the mesh name)"));
  ui::propCombo(L_("Preset"), &exportPresetIdx, Z_("Blender (Principled BSDF)\0glTF (metallicRoughness)\0Unreal (ORM, DirectX normal)\0Unity (MaskMap)\0"));
  ui::propCombo(L_("Format"), &exportFormatIdx, Z_("PNG\0Layered PSD (Photoshop, Krita, GIMP)\0"));
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip("%s", T_("Layered PSD: one file per map (base color, roughness, metallic, height, normal, emission),\n"
                               "with a layer per Patina layer, its mask, opacity and blend mode. At the texture set size.\n"
                               "Texture sets and UDIM tiles get a set of files each, named like the PNG maps."));
  ImGui::BeginDisabled(exportFormatIdx == 1);
  ui::propCombo(L_("Size"), &exportSizeIdx, Z_("Texture set\0" "512\0" "1024\0" "2048\0" "4096\0" "8192\0" "16384\0" "32768\0"));
  ImGui::EndDisabled();
  {
    const int szs[] = {0, 512, 1024, 2048, 4096, 8192, 16384, 32768};
    int want = szs[std::clamp(exportSizeIdx, 0, 7)];
    if (exportFormatIdx == 0 && want > d.tileRes())
      ImGui::TextDisabled(T_("Above the texture set (%d): rendered in tiles, materials and smart masks at full detail;\n"
                             "painted layers are scaled up. %s"), d.tileRes(),
                          want >= 16384 ? T_("Large: this takes a while and needs room on disk.") : "");
  }
  ImGui::Checkbox(L_("AO"), &exportAO);
  ImGui::SameLine();
  ImGui::BeginDisabled(!d.tex.hasCurvature());
  ImGui::Checkbox(L_("Curvature"), &exportCurvature);
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(!d.tex.hasThickness());
  ImGui::Checkbox(L_("Thickness"), &exportThickness);
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(!d.tex.hasBentNormals());
  ImGui::Checkbox(L_("Bent normals"), &exportBent);
  ImGui::EndDisabled();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", T_("Baked maps are written when they are baked (Bake menu)"));
  Layer* sel = d.selectedLayer();
  std::string selName = sel ? sel->name : std::string(T_("(none)"));
  std::string whatItems = std::string(T_("All layers")) + '\0' + F_("Only the selected layer: %s", selName.c_str()) + '\0' +
                          T_("The selected layer's mask") + '\0' + '\0';
  ui::propCombo(L_("Export##what"), &exportWhat, whatItems.c_str());  // (not "Export": the button below)
  if (exportWhat == 1) ImGui::TextDisabled("%s", T_("Exports the maps as they look with this layer (or folder) soloed."));
  if (exportWhat == 2 && (!sel || !sel->mask)) ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "%s", T_("The selected layer has no painted mask."));
  // (1.2) a scene: the active object's maps, or every object's (each set named after its object)
  if (engine.features.on("scene_objects") && engine.objectCount() > 1 && exportWhat == 0) {
    int all = exportAllObjects ? 1 : 0;
    ImGui::RadioButton((F_("The maps of %s", d.displayName().c_str()) + "###texexp_one").c_str(), &all, 0);
    ImGui::SameLine();
    ImGui::RadioButton((F_("Every object's (%d)", engine.objectCount()) + "###texexp_all").c_str(), &all, 1);
    ImGui::SetItemTooltip("%s", T_("A set of maps for each object shown, named after it ($mesh is the object's name)"));
    exportAllObjects = all == 1;
  }
  {
    std::string tid = ui::propBegin(L_("File names"));
    const float btnW = ImGui::CalcTextSize(T_("default")).x + ImGui::GetStyle().FramePadding.x * 2.f + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(std::max(80.f, ImGui::GetContentRegionAvail().x - btnW));
    ImGui::InputText(tid.c_str(), &exportTemplate);
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", T_("Tokens: $mesh  $project  $map  $size  $preset  $layer\nExample: T_$mesh_$map  or  $project/$layer_$map is not allowed (no folders)"));
    ImGui::SameLine();
    if (ImGui::SmallButton(L_("default"))) exportTemplate = "$mesh_$map";
  }
  {
    // live preview of the first file name
    const int sz[] = {0, 512, 1024, 2048, 4096, 8192, 16384, 32768};
    std::map<std::string, std::string> vars = {
        {"mesh", paths::sanitizeFileName(exportBaseName.empty() ? d.mesh.name : exportBaseName)},
        {"project", d.projectPath.empty() ? std::string("untitled") : fs::path(d.projectPath).stem().string()},
        {"map", exportWhat == 2 ? "mask" : exportPresetIdx == 0 ? "basecolor" : exportPresetIdx == 1 ? "baseColor"
                                         : exportPresetIdx == 2 ? "BaseColor" : "BaseMap"},
        {"size", std::to_string(sz[exportSizeIdx] ? sz[exportSizeIdx] : d.tileRes())},
        {"preset", exportPresetName((ExportPreset)exportPresetIdx)},
        {"layer", exportWhat && sel ? paths::sanitizeFileName(sel->name) : std::string("all")}};
    ImGui::TextDisabled(T_("e.g. %s.%s"), paths::sanitizeFileName(expandExportName(exportTemplate, vars)).c_str(),
                        exportFormatIdx == 1 ? "psd" : "png");
  }
  ImGui::Separator();
  exportPlanUI(0);
  if (ImGui::Button(L_("Export"), ImVec2(120 * uiScale, 0)) && exportTexturesNow()) showExport = false;
  ImGui::End();
}

ExportOptions App::exportOptions() {
  Document& d = engine.doc;
  if (exportDir.empty()) exportDir = (paths::homeDir() / "patina_export").string();
  Layer* sel = d.selectedLayer();
  ExportOptions o;
  o.directory = exportDir;
  o.baseName = exportBaseName;
  o.preset = (ExportPreset)exportPresetIdx;
  const int sz[] = {0, 512, 1024, 2048, 4096, 8192, 16384, 32768};
  o.size = exportFormatIdx == 1 ? 0 : sz[std::clamp(exportSizeIdx, 0, 7)];
  o.psd = exportFormatIdx == 1;
  o.includeAO = exportAO;
  o.includeCurvature = exportCurvature;
  o.includeThickness = exportThickness;
  o.includeBentNormal = exportBent;
  o.nameTemplate = exportTemplate;
  if (exportWhat && sel) o.layerUid = sel->uid;
  o.maskOnly = exportWhat == 2;
  return o;
}

// (0.47) the files an export would write: name, what is in them, bits, color space (the dialog, the Export step)
void App::exportPlanUI(int maxRows) {
  Document& d = engine.doc;
  if (!d.hasMesh()) return;
  ExportOptions o = exportOptions();
  std::vector<ExportPlanFile> plan = d.exportPlan(o);
  if (plan.empty()) return;
  // with texture sets / UDIM tiles: the first one's files, and how many sets more
  const TileLayout& tl = d.mesh.tiles;
  int sets = 1;
  if (tl.active()) {
    std::vector<ExportPlanFile> first;
    for (auto& f : plan)
      if (f.key.size() > 2 && f.key.compare(f.key.size() - 2, 2, "@0") == 0) first.push_back(f);
    if (!first.empty()) sets = (int)(plan.size() / first.size()), plan.swap(first);
  }
  ImGui::TextDisabled(P_("It writes %d file:", "It writes %d files:", (long)(plan.size() * sets)), (int)(plan.size() * sets));
  if (ImGui::BeginTable("##export_plan", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerH)) {
    ImGui::TableSetupColumn(T_("File"), ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn(T_("What is in it"), ImGuiTableColumnFlags_WidthStretch, 1.4f);
    ImGui::TableSetupColumn(T_("Kind"), ImGuiTableColumnFlags_WidthStretch, 0.7f);
    ImGui::TableHeadersRow();
    int row = 0;
    for (auto& f : plan) {
      if (maxRows > 0 && row++ >= maxRows) break;
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      std::string name = fs::path(f.file).filename().string();
      ImGui::TextUnformatted(name.c_str());
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", f.file.c_str());
      ImGui::TableNextColumn();
      ImGui::PushTextWrapPos(0.f);
      ImGui::TextUnformatted(f.contents.c_str());
      ImGui::PopTextWrapPos();
      ImGui::TableNextColumn();
      const char* chans = f.channels == 1 ? T_("gray") : f.channels == 4 ? "RGBA" : "RGB";
      ImGui::Text("%s %d", chans, f.bits);
      if (ImGui::IsItemHovered()) ImGui::SetTooltip(T_("%d bits a channel"), f.bits);
      ImGui::TextDisabled("%s", f.srgb ? T_("sRGB") : T_("Non-Color"));
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", f.srgb ? T_("A color map: Blender's Color Space sRGB, an engine's sRGB on")
                                       : T_("A data map: Blender's Color Space Non-Color, an engine's sRGB off"));
    }
    ImGui::EndTable();
  }
  if (maxRows > 0 && (int)plan.size() > maxRows) ImGui::TextDisabled(T_("... and %d more"), (int)plan.size() - maxRows);
  if (sets > 1) ImGui::TextDisabled(P_("The same for each texture set (%d set)", "The same for each texture set (%d sets)", (long)sets), sets);
  ImGui::TextDisabled(T_("Size: %d x %d. Files that are there are replaced."), plan[0].size, plan[0].size);
}

bool App::exportTexturesNow() {
  Document& d = engine.doc;
  Layer* sel = d.selectedLayer();
  ExportOptions o = exportOptions();
  std::map<std::string, std::string> files;
  std::string err;
  d.updateComposite(engine.materials);
  if (exportWhat && !sel) {
    showError(T_("Nothing to export"), T_("Select a layer first."));
    return false;
  }
  const bool all = exportAllObjects && !exportWhat && engine.objectCount() > 1 && engine.features.on("scene_objects");
  if (!engine.exportSceneTextures(o, all, &files, nullptr, &err)) {
    showError(T_("The textures were NOT exported"), err);
    return false;
  }
  setStatus(F_("Exported %zu file(s) to %s", files.size(), exportDir.c_str()));
  saveSession(true);
  return true;
}

// ------------------------------------------------------------------ help / status

void App::drawHelp() {
  if (!showHelp) return;
  ImGui::SetNextWindowSize(ImVec2(820, 640) * uiScale, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin(L_("Patina Help"), &showHelp)) {
    ImGui::End();
    return;
  }
  ImGui::Text(T_("Keymap: %s"), keymapPresetName(keymapPreset));
  ImGui::SameLine();
  if (ImGui::SmallButton(keymapPreset == KeymapPreset::Blender ? L_("Switch to the Patina keymap") : L_("Switch to the Blender keymap")))
    applyKeymapPreset(keymapPreset == KeymapPreset::Blender ? KeymapPreset::Patina : KeymapPreset::Blender, true);
  ImGui::SameLine();
  if (ImGui::SmallButton(L_("Edit..."))) showKeymap = true;
  if (ImGui::CollapsingHeader(L_("All keyboard shortcuts"), ImGuiTreeNodeFlags_DefaultOpen)) {
    if (ImGui::BeginTable("##allkeys", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
      const char* group = "";
      for (auto& a : keymap) {
        if (!a.chord) continue;
        if (std::strcmp(group, a.group)) {
          group = a.group;
          ImGui::TableNextRow();
          ImGui::TableSetColumnIndex(0);
          ImGui::TextDisabled("%s", T_(group));
        }
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::TextUnformatted(T_(a.label));
        ImGui::TableSetColumnIndex(1);
        ImGui::TextUnformatted(chordName(a.chord, true).c_str());
      }
      ImGui::EndTable();
    }
  }
  ImGui::TextDisabled("%s", T_("Every shortcut can be changed in Edit > Keyboard shortcuts."));
  if (engine.features.on("slider_typing"))
    ImGui::TextDisabled("%s", T_("Right-click any slider to type its value (Enter keeps it, Esc goes back)."));
  ImGui::SeparatorText(T_("Navigation (3D view)"));
  ImGui::BulletText("%s", T_(navPresetName(navPreset)));
  ImGui::BulletText("%s", T_("Other presets (Blender, Maya, ZBrush style) in View > Navigation; the wheel always zooms"));
  ImGui::BulletText("%s", T_("Numpad 1/3/7 front/right/top (Ctrl = opposite), Numpad 5 ortho; frame the mesh: see the table"));
  ImGui::SeparatorText(T_("Painting"));
  ImGui::BulletText("%s", T_("Tools: see the table above. Clone: Ctrl+click sets the source"));
  ImGui::BulletText("%s", T_("Ctrl + wheel: brush size, Ctrl + RMB drag: size (x) / hardness (y)"));
  ImGui::BulletText("%s", T_("Shift + click: straight line from the last stroke    Radial symmetry: tool strip"));
  ImGui::BulletText(T_("Topology lock (%s) / Island lock (%s) on the brush bar: strokes stay on the piece / UV island they start on"),
                    keyLabel("brush.lock_topology") ? keyLabel("brush.lock_topology") : "-",
                    keyLabel("brush.lock_island") ? keyLabel("brush.lock_island") : "-");
  ImGui::BulletText(T_("Stencil: hold %s and drag to move, Shift+drag to rotate, wheel to scale; %s turns it on / off"),
                    keyLabel("stencil.edit") ? keyLabel("stencil.edit") : "-",
                    keyLabel("stencil.toggle") ? keyLabel("stencil.toggle") : "-");
  ImGui::BulletText(T_("Compare view: %s on / off, %s takes a snapshot; drag the divider"),
                    keyLabel("view.compare") ? keyLabel("view.compare") : "-",
                    keyLabel("view.compare_snapshot") ? keyLabel("view.compare_snapshot") : "-");
  if (engine.features.on("view_pie") && engine.features.on("pie_menus"))
    ImGui::BulletText(T_("Pie menus over the 3D view (hold, point, let go): %s view, %s channels, %s edit modes, %s Quick Favorites"),
                      keyLabel("view.pie") ? keyLabel("view.pie") : "-", keyLabel("view.pie_channels") ? keyLabel("view.pie_channels") : "-",
                      keyLabel("tool.pie") ? keyLabel("tool.pie") : "-", keyLabel("app.favorites") ? keyLabel("app.favorites") : "-");
  ImGui::BulletText(T_("Notes (%s): click the model to pin a note, click a pin to edit it"),
                    keyLabel("tool.note") ? keyLabel("tool.note") : "-");
  if (engine.features.on("scene_objects") && engine.features.on("object_keys"))  // (1.2.3)
    ImGui::BulletText(T_("Object tool (%s): %s moves, %s turns, %s scales the object with the mouse; X / Y / Z one axis, "
                         "a number for an exact amount, a click keeps it"),
                      keyLabel("tool.object"), keyLabel("object.move"), keyLabel("object.turn"), keyLabel("object.scale"));
  if (keymapPreset == KeymapPreset::Blender)
    ImGui::BulletText("%s", T_("S samples the color under the cursor. F / Shift+F: move the mouse to set brush size / opacity, "
                               "G / Shift+G flow / hardness, Ctrl+F the angle; click to confirm"));
  else
    ImGui::BulletText("%s", T_("Hold I over the model: quick color pick, release to keep painting. Alt + right-click picks too"));
  if (ctrlPaintsSecondary) ImGui::BulletText("%s", T_("Hold Ctrl while painting to paint with the secondary color"));
  ImGui::BulletText("%s", T_("Colors panel: primary / secondary color, recent colors and swatches"));
  ImGui::BulletText("%s", T_("Fill tool: click fills, Alt + click erases"));
  ImGui::BulletText("%s", T_("Paint layers store paint; fill layers cover the mesh with a material, shaped by a mask"));
  ImGui::BulletText("%s", T_("Adjustment layers shift hue / saturation / brightness / contrast and roughness / metallic / height below them"));
  ImGui::BulletText("%s", T_("Click 'Mask' on a layer to paint its mask; smart masks use baked AO/curvature"));
  ImGui::BulletText("%s", T_("Folders: + Folder, or group the selection; drag layers onto a folder. Alt+click an eye: solo"));
  ImGui::BulletText("%s", T_("Smart... adds a ready-made smart material; right-click a layer to save one, copy/paste settings, export it"));
  ImGui::BulletText("%s", T_("Every change is in the History panel (sliders too); click a step to go back to it"));
  ImGui::BulletText("%s", T_("Materials are projected tri-planar by default: paint looks right regardless of UVs"));
  ImGui::BulletText("%s", T_("Pen tablets: pressure (size / flow / opacity in Dynamics), eraser end, tilt; Help > Pen Tablet Test"));
  ImGui::SeparatorText(T_("UV Editor"));
  ImGui::BulletText("%s", T_("Click select, Shift add, Ctrl remove, drag empty space for box select"));
  ImGui::BulletText("%s", T_("Drag a selection to move it; G/R/S move/rotate/scale (Ctrl snaps); A select all"));
  ImGui::BulletText("%s", T_("Unwrap / Pack / Seams menus; existing paint is reprojected onto edited UVs"));
  ImGui::BulletText("%s", T_("Seams tool (M): drag along the model to lay a seam, Shift+click continues it, Ctrl clears"));
  ImGui::BulletText("%s", T_("UV > Unwrap > Cylinder / Sphere Project for limbs and balls; UV > Relax Islands removes stretch in place"));
  ImGui::BulletText("%s", T_("Selection combo: Faces / Islands / Vertices; More > Weld / stitch and Align work on UV vertices"));
  ImGui::BulletText("%s", T_("Paint mode paints directly in texture space with the current brush"));
  ImGui::SeparatorText(T_("Files"));
  ImGui::BulletText("%s", T_("Drop meshes (.obj .gltf .glb .fbx .stl .3mf .ply), projects (.patina), material folders, .hdr or brush images"));
  ImGui::BulletText("%s", T_("1-9 view modes; File > Open Recent; Edit > Preferences: keymap, navigation, UI scale"));
  if (engine.features.on("command_palette"))
    ImGui::BulletText(T_("%s: command palette, type to find any action, window, material, brush, layer or file"),
                      keyLabel("app.palette") ? keyLabel("app.palette") : "Ctrl+Shift+P");
  ImGui::BulletText("%s", T_("Edit > Preferences > Features switches newer features (palette, symmetry, macros...) on or off"));
  if (engine.features.on("symmetry_check"))
    ImGui::BulletText("%s", T_("UV > Mirrored Halves > Check Mesh Symmetry: how far the halves of the model differ, with a heat map"));
  if (engine.features.on("macro_recorder"))
    ImGui::BulletText("%s", T_("Edit > Record Macro: replay what you did on another model, or save it for 'patina run'"));
  ImGui::BulletText("%s", T_("Save Incremental keeps numbered versions; Export Again repeats the last export; F12 renders an image"));
  ImGui::BulletText("%s", T_("A changed mesh file on disk can be reloaded with the layers kept (File > Reload Mesh)"));
  ImGui::SeparatorText(T_("Island brush and texel density"));
  ImGui::BulletText(T_("Island tool (L): paint a part of the model, then %s: seams, unwrap, upright, right density, free space"),
                    keymapPreset == KeymapPreset::Blender ? "U" : "Enter");
  ImGui::BulletText("%s", T_("Ctrl removes from the painted area; Ctrl+Numpad +/- grows / shrinks; A all, Alt+A none"));
  ImGui::BulletText("%s", T_("UV > Islands > Texel Density: targets (fit, 1 texel per pixel, layout, custom) and heat maps"));
  ImGui::BulletText("%s", T_("Shift + right drag in the viewport rotates the lighting"));
  ImGui::SeparatorText(T_("Automation"));
  ImGui::TextWrapped(T_("Command server on 127.0.0.1:%d (JSON lines). Blender add-on and 'patina --mcp' use it. "
                        "The Console accepts the same commands, e.g.  list_commands"), serverPort);
  ImGui::End();
}

void App::drawStatusBar() {
  ImGuiViewport* vp = ImGui::GetMainViewport();
  const ui::Theme& th = ui::theme();
  float h = ImGui::GetFrameHeight();
  ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x, vp->WorkPos.y + vp->WorkSize.y - h));
  ImGui::SetNextWindowSize(ImVec2(vp->WorkSize.x, h));
  ImGui::PushStyleColor(ImGuiCol_WindowBg, th.menuBar);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(std::round(10.f * uiScale), std::round((h - ImGui::GetTextLineHeight()) * 0.5f)));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
  ImGui::Begin("##status", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();

  ImDrawList* dl = ImGui::GetWindowDrawList();
  ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
  dl->AddLine(wp, ImVec2(wp.x + ws.x, wp.y), ui::themeColor(th.border, 0.85f), 1.f);

  Document& d = engine.doc;
  ImGui::Text("%s%s", d.projectPath.empty() ? T_("untitled") : fs::path(d.projectPath).filename().string().c_str(),
              engine.sceneDirty() ? " *" : "");
  if (engine.objectCount() > 1) {  // (1.2) the object painted
    ImGui::SameLine(0, 14.f * uiScale);
    ImGui::TextColored(th.accentLight, T_("%s (%d of %d objects)"), d.displayName().c_str(), engine.activeObject() + 1,
                       engine.objectCount());
  }
  if (engine.macro.recording) {
    ImGui::SameLine(0, 14.f * uiScale);
    bool blink = std::fmod(nowSeconds(), 1.0) < 0.6;
    ImGui::TextColored(ImVec4(1, blink ? 0.3f : 0.55f, 0.3f, 1), T_("REC macro: %zu steps"), engine.macroSteps().size());
    if (ImGui::IsItemClicked()) showMacros = true;
  }

  // Build right-aligned telemetry string first so middle hints/status know how much horizontal space remains
  std::string rightInfo;
  if (d.mesh.tiles.active()) {
    rightInfo = F_((d.mesh.tiles.mode & TileBySlot) ? T_("%dpx x %d sets | %zu layers | %.0f fps")
                                                    : T_("%dpx x %d tiles | %zu layers | %.0f fps"),
                   d.tileRes(), d.mesh.tiles.count(), d.layers.size(), ImGui::GetIO().Framerate);
  } else {
    rightInfo = F_(T_("%dpx | %zu layers | %.0f fps"), d.tileRes(), d.layers.size(), ImGui::GetIO().Framerate);
  }
  std::string blenderInfo = d.bridge.active ? F_(T_("Blender: %s"), d.bridge.object.c_str())
                                            : std::string(T_("Blender: not linked"));
  const float rightGap = 14.f * uiScale;
  const float rightTotalW = ImGui::CalcTextSize(blenderInfo.c_str()).x + rightGap +
                            ImGui::CalcTextSize(rightInfo.c_str()).x + 12.f * uiScale;
  const float leftUsedX = ImGui::GetItemRectMax().x - wp.x;
  const float midAvailW = ws.x - rightTotalW - leftUsedX - 24.f * uiScale;

  if (midAvailW > 100.f * uiScale) {
    ImGui::SameLine(0, 16.f * uiScale);
    if (!statusText.empty() && nowSeconds() - statusTime < 8.0) {
      std::string msg = fitText(statusText, midAvailW);
      ImGui::TextColored(th.accentLight, "%s", msg.c_str());
    } else {
      // what the chosen tool does with the mouse; keys that the keymap sets come from it (Patina and Blender keys differ)
      auto key = [&](const char* id, const char* text) {
        const char* k = keyLabel(id);
        return k && k[0] ? F_("  ·  %s: %s", k, text) : std::string();
      };
      std::string hint;
      switch (tool) {
        case ViewportTool::Paint:
        case ViewportTool::Erase:
        case ViewportTool::Blur:
        case ViewportTool::Smudge:
          hint = std::string(T_("Drag to paint  ·  Shift+click: a straight line from the last stroke  ·  Ctrl+wheel or Ctrl+right-drag: size")) +
                 key("color.sample", T_("take the color under the pointer"));
          break;
        case ViewportTool::Clone:
          hint = T_("Ctrl+click: where to copy from  ·  Drag to paint the copy  ·  Ctrl+wheel: size");
          break;
        case ViewportTool::Fill:
          hint = T_("Click: fill  ·  Drag: turn the pattern, then fill  ·  Shift: size  ·  Alt mid-drag: position  ·  Alt+click: erase the fill");
          break;
        case ViewportTool::Picker:
          hint = T_("Click: take the material or color under the pointer");
          break;
        case ViewportTool::SelectFaces:
          hint = std::string(T_("Click or drag: select faces  ·  Ctrl: deselect")) + key("select.all", T_("all or none"));
          break;
        case ViewportTool::Seams:
          hint = T_("Drag along edges: mark a seam  ·  Shift+click: continue from the last seam  ·  Ctrl: clear seams");
          break;
        case ViewportTool::Island:
          hint = std::string(T_("Paint over the faces for one island  ·  Ctrl: unpaint")) + key("island.make", T_("make the island"));
          break;
        case ViewportTool::Note:
          hint = T_("Click the model: pin a note  ·  Click a pin: edit it");
          break;
        case ViewportTool::Object:
          hint = T_("Drag the handles  ·  G: move  ·  R: turn  ·  S: scale  ·  X, Y or Z: one axis only");
          break;
        default:
          break;
      }
      if (!hint.empty()) {
        std::string fit = fitText(hint, midAvailW);
        ImGui::TextDisabled("%s", fit.c_str());
      }
    }
  }

  // Right-aligned Blender status + project telemetry
  const float rightStartX = std::max(leftUsedX + 16.f * uiScale, ws.x - rightTotalW);
  ImGui::SameLine(rightStartX);
  if (d.bridge.active) ImGui::TextColored(ImVec4(0.45f, 0.82f, 1.f, 1.f), "%s", blenderInfo.c_str());
  else ImGui::TextDisabled("%s", blenderInfo.c_str());
  ImGui::SameLine(0, rightGap);
  ImGui::TextDisabled("%s", rightInfo.c_str());
  ImGui::End();
}

void App::watchBrushFolder() {
  // (1.2) images or .abr files put in the brushes folder become brushes by themselves
  static double lastLook = 0;
  if (nowSeconds() - lastLook < 3.0 || engine.painter.active()) return;
  lastLook = nowSeconds();
  if (!engine.brushes.userFolderChanged()) return;
  int change = engine.brushes.rescan();
  if (!engine.brushes.find(engine.selectedBrushId)) engine.selectedBrushId.clear();  // (the brush stays as it is)
  if (change > 0) setStatus(F_("%d new brushes from your brushes folder (the Brushes panel)", change));
  else if (change < 0) setStatus(F_("%d brushes went with their files from your brushes folder", -change));
}

void App::importBrushesUI(const std::vector<std::string>& files) {
  std::string err;
  auto ids = engine.brushes.importFiles(files, "", &err);
  if (ids.empty()) {
    showError(T_("No brush came of that"), err);
    return;
  }
  engine.selectBrush(ids[0]);
  setStatus(ids.size() == 1 ? F_("A new brush: %s (kept in your brushes folder)", engine.brushes.find(ids[0])->name.c_str())
                            : F_("%d new brushes (kept in your brushes folder)", (int)ids.size()));
}

bool App::confirmDiscard() { return !engine.sceneDirty(); }

// Opens the offline manual, (1.2.12) the Patina in 5 Minutes tutorial or Patina Web in the system browser (file:// URL).
// With PATINA_NO_BROWSER set (the window tests) the page is only found and noted (Engine::lastOpenedPage).
void App::openLocalPage(const std::string& which) {
  fs::path d = paths::dataDir();
  std::vector<fs::path> cands;
  if (which == "tutorial") {
    cands = {d / "docs" / "tutorial" / "index.html", d / ".." / "doc" / "patina" / "tutorial" / "index.html",
             d / "tutorial" / "index.html"};
  } else if (which.rfind("manual", 0) == 0) {
    // "manual" or "manual:<page>" (a page of it, such as manual:translating)
    std::string page = which.size() > 7 ? which.substr(7) + ".html" : std::string("index.html");
    cands = {d / "docs" / "manual" / page, d / ".." / "doc" / "patina" / "manual" / page, d / "manual" / page};
  } else
    cands = {d / "web" / "index.html", d / "web" / "dist" / "index.html"};
  for (auto& c : cands) {
    std::error_code ec;
    if (!fs::exists(c, ec)) continue;
    std::string p = fs::weakly_canonical(c, ec).generic_string();
#ifdef _WIN32
    std::string url = "file:///" + p;
#else
    std::string url = "file://" + p;
#endif
    for (size_t i = 0; i < url.size(); ++i)
      if (url[i] == ' ') url.replace(i, 1, "%20");
    engine.lastOpenedPage = p;
    if (std::getenv("PATINA_NO_BROWSER")) setStatus(F_("Opened %s in your browser", p.c_str()));
    else if (SDL_OpenURL(url.c_str())) setStatus(F_("Opened %s in your browser", p.c_str()));
    else setStatus(F_("Could not open a browser: %s  (%s)", SDL_GetError(), p.c_str()));
    return;
  }
  engine.lastOpenedPage.clear();
  setStatus(which == "tutorial"               ? T_("The tutorial was not found (expected docs/tutorial/index.html next to the materials)")
            : which.rfind("manual", 0) == 0 ? T_("Manual not found (expected docs/manual/index.html next to the materials)")
                                            : T_("Patina Web not found (build it with scripts/build_web.py)"));
}

void App::drawAbout() {
  if (!showAbout) return;
  ImGui::SetNextWindowSize(ImVec2(560, 0) * uiScale, ImGuiCond_Appearing);
  if (ImGui::Begin(L_("About Patina"), &showAbout, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
    ImGui::Text("Patina %s", PATINA_VERSION);
    ImGui::TextWrapped("%s", T_("Texture painter: paint materials straight onto 3D models regardless of their UVs, edit UVs, "
                                "and round-trip with Blender. Automate it from any MCP agent."));
    ImGui::Separator();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped(T_("OpenGL: %s"), (const char*)glGetString(GL_RENDERER));
    ImGui::TextWrapped(T_("Data: %s"), paths::dataDir().string().c_str());
    ImGui::TextWrapped(T_("Your library: %s"), paths::userDataDir().string().c_str());
    ImGui::TextWrapped(T_("Settings: %s"), paths::configDir().string().c_str());
    ImGui::PopStyleColor();
    ImGui::TextDisabled(T_("Command server: 127.0.0.1:%d"), engine.serverPort);
    ImGui::Separator();
    ImGui::TextWrapped("%s", T_("Built with Dear ImGui, SDL3, glm, stb, cgltf, tinyobjloader, MikkTSpace, nlohmann/json, "
                                "portable-file-dialogs and llama.cpp (see the licenses in the source tree)."));
    ImGui::TextWrapped("%s", T_("The Patina Assistant's model is a fine-tune of Qwen3 1.7B by the Qwen team (Apache 2.0, "
                                "https://huggingface.co/Qwen/Qwen3-1.7B), downloaded separately."));
  }
  ImGui::End();
}

}  // namespace patina
