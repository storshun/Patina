// The toolbars with icons: the tools strip on the left (grouped by job, with optional names + keycap badges), and the
// bar across the top of the 3D view (the chosen tool's own controls, then Solo, the view mode and the overlays on the
// right). Brush settings are not here: they all live in the brush panel (BrushPanel.cpp).
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "ui/App.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace patina {

using ui::IconState;


static float iconPad(float h, float uiScale) { return std::max(2.5f * uiScale, h * 0.15f); }

float App::iconButtonWidth(const char* name, float h, bool withName) const {
  const bool icons = toolbarIcons();
  // `toolbarNames` only expands the left vertical Tools strip (which passes `withName` explicitly); compact panel/header
  // icon toolbars stay icon-sized so they never overflow or clip.
  const bool names = !icons || withName;
  if (!names) return h;
  float pad = iconPad(h, uiScale), fx = ImGui::GetStyle().FramePadding.x;
  return (icons ? pad + (h - 2.f * pad) + 6.f * uiScale : fx) + ImGui::CalcTextSize(name, nullptr, true).x + fx;
}

bool App::iconButton(const char* id, const char* icon, const char* name, IconState state, float h, const char* tip,
                     const char* keyId, bool withName, float w) {
  const bool icons = toolbarIcons();
  const bool names = !icons || withName;
  const bool disabled = (GImGui->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
  const float pad = iconPad(h, uiScale), isz = std::round(h - 2.f * pad);
  if (w <= 0.f) w = iconButtonWidth(name, h, withName);

  const ui::Theme& th = ui::theme();
  int pushed = 0;
  if (state == IconState::Chosen) {
    ImGui::PushStyleColor(ImGuiCol_Button, ui::themeColor(th.accentDeep));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mixColor(th.accentDeep, th.accent, 0.38f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, mixColor(th.accentDeep, th.accent, 0.72f));
    pushed = 3;
  } else if (state == IconState::On) {
    ImGui::PushStyleColor(ImGuiCol_Button, ui::themeColor(th.accentDim));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mixColor(th.accentDim, th.accent, 0.16f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, mixColor(th.accentDim, th.accent, 0.28f));
    pushed = 3;
  }
  ImGui::PushID(id);
  bool clicked = ImGui::Button("##b", ImVec2(w, h));
  ImGui::PopStyleColor(pushed);

  ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  engine.uiRects[std::string("btn.") + id] = {a.x, a.y, b.x - a.x, b.y - a.y};
  ImDrawList* dl = ImGui::GetWindowDrawList();

  if (state == IconState::On || state == IconState::Chosen) {
    float t = std::max(1.f, 1.35f * uiScale);
    ImU32 ringCol = state == IconState::Chosen ? ui::themeColor(th.accent, disabled ? 0.4f : 0.9f)
                                               : ui::themeColor(th.accent, disabled ? 0.43f : 0.85f);
    dl->AddRect(a + ImVec2(t * 0.5f, t * 0.5f), b - ImVec2(t * 0.5f, t * 0.5f), ringCol,
                ImGui::GetStyle().FrameRounding, 0, t);
  }

  ui::IconColors col = ui::iconColors(disabled ? IconState::Disabled : state);
  if (disabled && state != IconState::Normal) col.alpha = 0.45f;
  float textX = a.x + ImGui::GetStyle().FramePadding.x;
  if (icons) {
    ImVec2 ip = names ? ImVec2(a.x + pad + 1.f * uiScale, a.y + pad) : ImVec2(a.x + std::round((w - isz) * 0.5f), a.y + pad);
    ui::drawIcon(dl, icon, ip, isz, col);
    textX = ip.x + isz + 6.f * uiScale;
  }
  if (names) {
    const char* end = ImGui::FindRenderedTextEnd(name);
    ImVec2 ts = ImGui::CalcTextSize(name, end);
    if (!icons) textX = a.x + std::max(ImGui::GetStyle().FramePadding.x, (w - ts.x) * 0.5f);
    ImU32 tc = state == IconState::Normal ? ImGui::GetColorU32(ImGuiCol_Text)
                                          : ui::themeColor(th.onAccent, disabled ? 0.47f : 1.f);
    ImGui::PushClipRect(a, b, true);
    dl->AddText(ImVec2(textX, std::round(a.y + (h - ts.y) * 0.5f)), tc, name, end);
    ImGui::PopClipRect();
  }
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
    const char* k = keyId ? keyLabel(keyId) : nullptr;
    std::string t(name, ImGui::FindRenderedTextEnd(name));
    if (k) t += std::string("  (") + k + ")";
    if (tip && *tip) t += std::string("\n") + tip;
    ImGui::SetTooltip("%s", t.c_str());
  }
  if (keyId && contextMenus() && ImGui::BeginPopupContextItem("##shortcut")) {
    shortcutMenu(keyId, name);
    ImGui::EndPopup();
  }
  ImGui::PopID();
  return clicked;
}

void App::shortcutMenu(const char* keyId, const char* name) {
  ImGui::TextDisabled("%.*s", int(ImGui::FindRenderedTextEnd(name) - name), name);
  ImGui::Separator();
  const char* k = keyLabel(keyId);
  ImGui::MenuItem(k ? F_("Shortcut: %s", k).c_str() : L_("No Shortcut"), nullptr, false, false);
  if (ImGui::MenuItem(L_("Change Shortcut..."))) showKeymap = true, keymapCapture = keyId, keymapScrollTo = true;
  for (auto& a : keymap)
    if (keyId == std::string(a.id) && a.chord != a.defaultChord && ImGui::MenuItem(L_("Reset Shortcut"))) {
      a.chord = a.defaultChord;
      saveKeymap();
    }
  ImGui::Separator();
  favoriteMenuItems(keyId);
  if (toolbarIcons() && ImGui::MenuItem(L_("Show Names Beside Icons"), nullptr, toolbarNames)) toolbarNames = !toolbarNames, saveSession(true);
}

void App::selectTool(ViewportTool t) {
  tool = t, quickPickActive = false;
  toolPicked = true;
  if (retopoTool()) showRetopo = true;
}

void App::drawToolbar() {
  ImGui::SetNextWindowSizeConstraints(ImVec2(std::max(44.f, toolbarNamesW), 100), ImVec2(std::max(260.f, toolbarNamesW), 10000));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.f * uiScale, 7.f * uiScale));
  beginPanel(L_("Tools"), ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar);
  ImGui::PopStyleVar();
  struct T {
    ViewportTool t;
    const char* icon;
    const char* label;
    const char* tip;
    const char* key;
  };
  struct G {
    const char* name;
    std::vector<T> tools;
  };
  std::vector<G> groups = {
      {N_("Paint"),
       {{ViewportTool::Paint, "paint", N_("Paint"), N_("Paint material"), "tool.paint"},
        {ViewportTool::Erase, "erase", N_("Erase"), N_("Erase paint"), "tool.erase"},
        {ViewportTool::Blur, "blur", N_("Blur"), N_("Blur / soften paint (reaches across UV seams)"), "tool.blur"},
        {ViewportTool::Smudge, "smudge", N_("Smudge"), N_("Drag the paint under the brush along the stroke.\n"
                                                         "Flow and pressure set how far it carries."), "tool.smudge"},
        {ViewportTool::Clone, "clone", N_("Clone"), N_("Clone stamp: Ctrl+click sets the source"), "tool.clone"},
        {ViewportTool::Fill, "fill", N_("Fill"), N_("Polygon fill: face / UV island / connected / mesh.\nAlt+click erases."), "tool.fill"},
        {ViewportTool::Picker, "pick", N_("Pick"), N_("Pick color & values from the model.\nHold the key for a quick pick while painting."), "tool.picker"}}},
      {N_("UV"),
       {{ViewportTool::SelectFaces, "select", N_("Select"), N_("Select faces / islands for UV editing"), "tool.select"},
        {ViewportTool::Seams, "seams", N_("Seams"), N_("Seam brush: drag along the model to lay a seam along its edges (Ctrl clears).\n"
                                                      "A click toggles one edge; Shift+click continues from the last seam's end."), "tool.seams"},
        {ViewportTool::Island, "island", N_("Island"), N_("Island brush: paint over a part of the model, then press the Make-island\n"
                                                         "key (or the button) to unwrap it as one upright UV island at the right\n"
                                                         "texel density, placed in free space. Ctrl+drag removes faces."), "tool.island"}}}};
  if (engine.features.on("retopology"))
    groups.push_back(
        {N_("Retopo"),
         {{ViewportTool::ZoneLine, "zone_lines", N_("Lines"), N_("Retopology zone lines: draw on the model where the edge flow changes (round the\n"
                                                                "eyes, the mouth, the cranium...). Each line becomes an edge loop and splits the\n"
                                                                "model into zones. Start or end near another line (a white ring shows) to meet\n"
                                                                "it exactly; end where you began to close it. Ctrl+click takes a line away."), "tool.zone_line"},
          {ViewportTool::Patch, "zone", N_("Zone"), N_("Retopology zones: click a zone to choose it and set its resolution\n"
                                                      "(how many quads per m² it gets, compared with the rest)."), "tool.patch"},
          {ViewportTool::Flow, "flow", N_("Flow"), N_("Retopology flow: a stroke inside a zone sets which way its quads run.\n"
                                                     "Ctrl+click on a stroke takes it away."), "tool.flow"},
          {ViewportTool::Density, "density", N_("Density"), N_("Retopology density brush: fine-tunes the resolution where you paint,\n"
                                                              "within a zone. Ctrl: back to normal."), "tool.density"}}});

  const bool icons = toolbarIcons();
  bool names = !icons || toolbarNames;
  const float avail = ImGui::GetContentRegionAvail().x, sp = std::round(3.f * uiScale);
  {
    float widest = ImGui::CalcTextSize(T_("Object")).x;
    for (auto& g : groups)
      for (auto& t : g.tools) widest = std::max(widest, ImGui::CalcTextSize(T_(t.label)).x);
    float bhN = std::round(31.f * uiScale);
    toolbarNamesW = names ? (icons ? bhN : 0.f) + widest + ImGui::GetStyle().FramePadding.x * 2.f + 36.f * uiScale
                          : 0.f;
    if (names && icons && avail + 12.f * uiScale < toolbarNamesW) names = false;
  }

  int cols = 1;
  float bw = avail, bh = std::round(31.f * uiScale);
  if (!names) {
    cols = avail >= 2.f * 26.f * uiScale + sp ? 2 : 1;
    bw = std::floor(std::min(38.f * uiScale, (avail - sp * (cols - 1)) / cols));
    bh = bw;
  } else if (!icons) {
    bh = std::round(28.f * uiScale);
  }

  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(sp, sp));
  int gi = 0;
  const bool stepColors = engine.features.on("guided_layout");
  float groupY0 = 0.f;
  ImVec4 groupColor(0, 0, 0, 0);
  auto endGroup = [&] {
    if (groupColor.w <= 0.f) return;
    float y1 = ImGui::GetItemRectMax().y, x = ImGui::GetWindowPos().x + std::round(1.5f * uiScale);
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(x, groupY0), ImVec2(x + std::round(2.5f * uiScale), y1),
                                              mixColor(groupColor, groupColor, 0.f, 0.72f), 1.5f * uiScale);
    groupColor.w = 0.f;
  };
  auto header = [&](const char* name, GuidedStep step) {
    endGroup();
    if (gi++) ImGui::Dummy(ImVec2(0, 3.f * uiScale));
    groupY0 = ImGui::GetCursorScreenPos().y;
    groupColor = stepColors ? stepColor(step) : ImVec4(0, 0, 0, 0);
    ImGui::SetWindowFontScale(0.76f);
    float tw = ImGui::CalcTextSize(name).x;
    if (tw <= avail) {
      ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_TextDisabled));
      ImGui::TextUnformatted(name);
      ImGui::PopStyleColor();
    } else {
      ImGui::Separator();
    }
    ImGui::SetWindowFontScale(1.f);
  };
  auto drawKeyHint = [&](const char* keyId, bool activeTool) {
    if (!names || !keyId) return;
    const char* k = keyLabel(keyId);
    if (!k || std::strlen(k) > 2) return;
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImGui::SetWindowFontScale(0.76f);
    ImVec2 ks = ImGui::CalcTextSize(k);
    if (b.x - a.x > 82.f * uiScale) {
      ImU32 kc = activeTool ? ui::themeColor(ui::theme().onAccent, 0.72f) : ImGui::GetColorU32(ImGuiCol_TextDisabled, 0.65f);
      ImGui::GetWindowDrawList()->AddText(ImVec2(b.x - ks.x - 6.f * uiScale, std::round((a.y + b.y - ks.y) * 0.5f)), kc, k);
    }
    ImGui::SetWindowFontScale(1.f);
  };
  auto place = [&](int k) {
    if (k % cols) ImGui::SameLine(0, sp);
  };
  int blenderGroups = ~0;
  if (blenderOn() && blenderFilterTools) {
    switch (guidedStep) {
      case GuidedStep::Model: blenderGroups = 4 | 32; break;       // Retopo + Scene Object
      case GuidedStep::UVs: blenderGroups = 2; break;              // Select + Seams + Island
      case GuidedStep::Paint: blenderGroups = 1 | 16 | 32; break;  // Paint tools + Notes + Object
      default: blenderGroups = 32; break;                          // Bake & Export: Scene Object
    }
  }
  const int shown = guidedOn() ? guidedToolGroups : (blenderOn() ? blenderGroups : ~0);
  for (size_t gk = 0; gk < groups.size(); ++gk) {
    auto& g = groups[gk];
    if (!(shown & (1 << gk))) continue;
    header(T_(g.name), gk == 0 ? GuidedStep::Paint : gk == 1 ? GuidedStep::UVs : GuidedStep::Model);
    for (size_t k = 0; k < g.tools.size(); ++k) {
      const T& t = g.tools[k];
      const char* label = T_(t.label);
      place((int)k);
      float room = bw - (icons ? bh : 0.f) - ImGui::GetStyle().FramePadding.x * 2.f, tw = ImGui::CalcTextSize(label).x;
      bool shrink = names && tw > room && room > 8.f;
      if (shrink) ImGui::SetWindowFontScale(std::max(0.65f, room / tw));
      ImGui::BeginDisabled(!engine.doc.hasMesh() && (t.t == ViewportTool::ZoneLine || t.t == ViewportTool::Patch ||
                                                       t.t == ViewportTool::Flow || t.t == ViewportTool::Density));
      const bool isCur = tool == t.t;
      if (iconButton(t.key, t.icon, label, isCur ? IconState::Chosen : IconState::Normal, bh, T_(t.tip), t.key, names, bw))
        selectTool(t.t);
      ImGui::EndDisabled();
      if (shrink) ImGui::SetWindowFontScale(1.f);
      drawKeyHint(t.key, isCur);
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects[std::string("tools.") + t.key] = {a.x, a.y, b.x - a.x, b.y - a.y};
    }
  }
  if ((shown & 32) && engine.features.on("scene_objects")) {
    header(T_("Scene"), GuidedStep::Model);
    const bool isCur = tool == ViewportTool::Object;
    if (iconButton("tool.object", "move", T_("Object"), isCur ? IconState::Chosen : IconState::Normal, bh,
                   T_("Object tool: click an object to paint it; drag the gizmo to move, turn or scale it\n"
                      "(the key again: the next of the three). Ctrl snaps; Esc or a right-click while dragging cancels."),
                   "tool.object", names, bw))
      selectTool(ViewportTool::Object);
    drawKeyHint("tool.object", isCur);
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    engine.uiRects["tools.tool.object"] = {a.x, a.y, b.x - a.x, b.y - a.y};
  }
  if (shown & 16) {
    header(T_("Notes"), GuidedStep::Paint);
    const bool isCur = tool == ViewportTool::Note;
    if (iconButton("tool.note", "note", T_("Note"), isCur ? IconState::Chosen : IconState::Normal, bh,
                   T_("Notes: click on the model to pin a comment; click a pin to edit it.\nNotes are saved in the project (Notes panel)."),
                   "tool.note", names, bw))
      selectTool(ViewportTool::Note);
    drawKeyHint("tool.note", isCur);
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    engine.uiRects["tools.tool.note"] = {a.x, a.y, b.x - a.x, b.y - a.y};
  }
  endGroup();
  iconAccent = ImVec4(0, 0, 0, 0);
  if (blenderOn()) {
    ImGui::Dummy(ImVec2(0, 4.f * uiScale));
    ImGui::SetWindowFontScale(0.78f);
    if (ui::pillButton(blenderFilterTools ? L_("All##alltools") : L_("Focus##alltools"), !blenderFilterTools, ImVec2(avail, 0))) {
      blenderFilterTools = !blenderFilterTools;
    }
    ImGui::SetWindowFontScale(1.f);
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip("%s", blenderFilterTools ? T_("Showing the tools for this step. Click to show all tools")
                                                 : T_("Showing all tools. Click to show only the tools for this step"));
  }
  ImGui::PopStyleVar();
  if (contextMenus() && ImGui::BeginPopupContextWindow("##toolsctx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
    if (blenderOn() && ImGui::MenuItem(L_("Only the Tools for This Step"), nullptr, blenderFilterTools))
      blenderFilterTools = !blenderFilterTools;
    if (ImGui::MenuItem(L_("Show Names Beside Icons"), nullptr, toolbarNames, toolbarIcons())) toolbarNames = !toolbarNames, saveSession(true);
    if (ImGui::MenuItem(L_("Keyboard Shortcuts..."))) showKeymap = true;
    ImGui::EndPopup();
  }
  endPanel();
}

// ------------------------------------------------------------------ the contextual header bar over the 3D view

void App::viewportBar() {
  Painter& P = engine.painter;
  const ui::Theme& th = ui::theme();
  const bool icons = toolbarIcons();
  const float fh = ImGui::GetFrameHeight();
  const ImVec2 winPos = ImGui::GetWindowPos();
  const float barStartY = ImGui::GetCursorScreenPos().y;
  const float winW = ImGui::GetWindowWidth();

  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.f * uiScale, 4.f * uiScale));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(5.f * uiScale, 4.f * uiScale));
  ImGui::SetCursorPos(ImVec2(7.f * uiScale, 5.f * uiScale) + ImGui::GetCursorPos());
  const float barX = ImGui::GetCursorPosX();
  bool first = true, wide = false;

  auto next = [&](float w) {
    float spacing = ImGui::GetStyle().ItemSpacing.x * (wide ? 2.2f : 1.f);
    wide = false;
    if (first) {
      first = false;
      return;
    }
    float right = ImGui::GetItemRectMax().x + spacing + w;
    if (right <= winPos.x + ImGui::GetWindowContentRegionMax().x - 6.f) ImGui::SameLine(0, spacing);
    else ImGui::SetCursorPosX(barX);
  };
  auto gap = [&] {
    wide = true;
    if (first) return;
    ImVec2 r = ImGui::GetItemRectMax();
    float x = std::round(r.x + ImGui::GetStyle().ItemSpacing.x * 1.1f);
    ImGui::GetWindowDrawList()->AddLine(ImVec2(x, r.y - fh + 4.f * uiScale), ImVec2(x, r.y - 4.f * uiScale),
                                        ui::themeColor(th.border, 0.75f), std::max(1.f, uiScale));
  };
  auto segmented = [&](int n, const char* const* ids, const char* const* iconNames, const char* const* nameList,
                       const char* const* tips, int chosen) {
    float total = 0;
    for (int i = 0; i < n; ++i) total += iconButtonWidth(T_(nameList[i]), fh) + (i ? 1.f : 0.f);
    next(total);
    int clicked = -1;
    for (int i = 0; i < n; ++i) {
      if (i) ImGui::SameLine(0, 1.f);
      if (iconButton(ids[i], iconNames[i], T_(nameList[i]), chosen == i ? IconState::Chosen : IconState::Normal, fh, T_(tips[i])))
        clicked = i;
    }
    return clicked;
  };
  auto toggle = [&](const char* id, const char* icon, const char* name, bool& v, const char* tip, const char* keyId) {
    next(iconButtonWidth(name, fh));
    if (iconButton(id, icon, name, v ? IconState::On : IconState::Normal, fh, tip, keyId)) v = !v;
  };


  // ---- 2. Tool-specific controls (Fill, Island, Retopo, Object, SelectFaces)
  const size_t pinnedSel = (!viewOnly && (tool == ViewportTool::SelectFaces || tool == ViewportTool::Island)) ? pinnedSelectedFaces() : 0;
  auto unpinButton = [&](const char* id) {
    ImGui::BeginDisabled(pinnedSel == 0);
    next(iconButtonWidth(T_("Unpin"), fh));
    if (iconButton(id, "unpin", T_("Unpin"), IconState::Normal, fh,
                   T_("Unpin the selected islands, so UV edits can move them again.\n"
                      "Pinned islands have blue stripes on the model while this tool is chosen."),
                   "uv.unpin"))
      uvPinSelection(false, false);
    ImGui::EndDisabled();
  };
  auto facesText = [&](size_t nsel) {
    std::string txt = pinnedSel ? F_("%zu faces, %zu pinned", nsel, pinnedSel) : F_("%zu faces", nsel);
    next(ImGui::CalcTextSize(txt.c_str()).x + 6.f);
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", txt.c_str());
  };

  if (!viewOnly) {
    if (tool == ViewportTool::Fill) {
      next(124 * uiScale);
      ImGui::SetNextItemWidth(124 * uiScale);
      int fm = (int)P.fillMode;
      if (ImGui::Combo("##fillmode", &fm, Z_("Face\0UV Island\0Connected\0Whole Mesh\0Selection\0Material slot\0"))) P.fillMode = (FillMode)fm;
      if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T_("What a click fills: the face, its UV island, the connected part, the whole mesh, the selected\n"
                                   "faces, or every face of its material slot (the same Blender material)"));
    }
    if (tool == ViewportTool::Island) {
      size_t nsel = engine.doc.selectedFaces().size();
      ImGui::BeginDisabled(nsel == 0);
      next(iconButtonWidth(T_("Make island"), fh, true));
      if (iconButton("island.make", "make_island", T_("Make island"), IconState::Chosen, fh,
                     T_("Unwrap the painted faces as one upright UV island at the right texel density, placed in free space"),
                     "island.make", true))
        makeIslandFromSelection();
      ImGui::EndDisabled();
      next(iconButtonWidth(T_("Clear"), fh));
      if (iconButton("island.clear", "deselect", T_("Clear"), IconState::Normal, fh, T_("Clear the painted faces"))) {
        std::fill(engine.doc.faceSelection.begin(), engine.doc.faceSelection.end(), 0);
        engine.doc.updateSelectionFlags();
      }
      next(126 * uiScale);
      ImGui::SetNextItemWidth(126 * uiScale);
      ImGui::Combo("##islorient", &islandOrient, Z_("Keep orientation\0Upright\0Longest side\0"));
      next(144 * uiScale);
      ImGui::SetNextItemWidth(144 * uiScale);
      ImGui::Combo("##isldens", &islandDensityMode,
                   Z_("Density: automatic\0Density: layout\0Density: fit texture\0Density: 1 texel/px\0Density: custom\0"));
      next(iconButtonWidth(T_("Texel density"), fh));
      if (iconButton("island.density", "more", T_("Texel density"), IconState::Normal, fh, T_("Texel density targets"))) showDensity = true;
      next(iconButtonWidth(T_("Pin"), fh));
      if (iconButton("island.pin", "pin", T_("Pin"), islandPinNew ? IconState::On : IconState::Normal, fh,
                     T_("Pin the islands this makes, so later UV edits (moving, packing, unwrapping, fixing\n"
                        "overlaps) leave them where they are. P / Alt+P in the UV editor pin and unpin.")))
        islandPinNew = !islandPinNew;
      if (engine.features.on("viewport_pins")) unpinButton("island.unpin");
      facesText(nsel);
    }
    retopoContextBar();
    if (tool == ViewportTool::Object) {
      static const char* kIds[] = {"object.move", "object.turn", "object.scale"};
      static const char* kIcon[] = {"move", "radial", "size"};
      static const char* kName[] = {N_("Move"), N_("Turn"), N_("Scale")};
      static const char* kTip[] = {N_("Arrows: along an axis. The middle square: in the view's plane."),
                                   N_("Rings: about an axis. The outer ring: about the line of sight."),
                                   N_("Handles: along the object's own axes. The middle square: evenly.")};
      int c = segmented(3, kIds, kIcon, kName, kTip, gizmoMode);
      if (c >= 0) gizmoMode = c;
      gap();
      next(iconButtonWidth(T_("On the ground"), fh, true));
      if (iconButton("object.ground", "frame", T_("On the ground"), IconState::Normal, fh,
                     T_("Moved up or down so its lowest point is at height 0"), nullptr, true))
        runCommand("set_object", {{"on_ground", true}});
      ImGui::BeginDisabled(!engine.doc.placement.moved());
      next(iconButtonWidth(T_("Where it came in"), fh, true));
      if (iconButton("object.reset", "view_back", T_("Where it came in"), IconState::Normal, fh,
                     T_("Back to where its file or Blender put it"), nullptr, true))
        runCommand("set_object", {{"reset", true}});
      ImGui::EndDisabled();
      std::string name = engine.doc.displayName();
      next(ImGui::CalcTextSize(name.c_str()).x);
      ImGui::AlignTextToFramePadding();
      ImGui::TextDisabled("%s", name.c_str());
    }
    if (tool == ViewportTool::SelectFaces) {
      static const char* kIcon[] = {"sel_face", "sel_island"};
      static const char* kName[] = {N_("Faces"), N_("Islands")};
      static const char* kTipLoops[] = {N_("A click or drag selects faces.\nAlt+click by an edge: the loop of quads across it; Ctrl+Alt+click: the ring along it; Shift adds."),
                                        N_("A click or drag selects whole UV islands")};
      int c = segmented(2, kIcon, kIcon, kName, kTipLoops, std::min((int)uvSelectMode, 1));
      if (c >= 0) uvSelectMode = (UVSelectMode)c;
      {
        const bool any = !engine.doc.selectedFaces().empty();
        ImGui::BeginDisabled(!any);
        next(iconButtonWidth(T_("Connected"), fh, true));
        if (iconButton("select.linked", "sel_island", T_("Connected"), IconState::Normal, fh,
                       T_("The selection grown to the whole connected parts its faces are in"), nullptr, true))
          runCommand("select_linked", {{"by", "connected"}, {"mode", "add"}});
        next(iconButtonWidth(T_("Flat region"), fh, true) + 58 * uiScale);
        if (iconButton("select.flat", "sel_face", T_("Flat region"), IconState::Normal, fh,
                       T_("The selection grown over the surface where it bends less than the angle beside it\n"
                          "from face to face (a box's side, a panel, a flat part of armor)"), nullptr, true))
          runCommand("select_linked", {{"by", "flat"}, {"angle", selectFlatAngle}, {"mode", "add"}});
        ImGui::EndDisabled();
        ImGui::SameLine(0, 2);
        ImGui::SetNextItemWidth(54 * uiScale);
        ImGui::DragFloat("##flatangle", &selectFlatAngle, 0.25f, 0.5f, 90.f, "%.0f°");
        ImGui::SetItemTooltip("%s", T_("Flat region: the most the surface may bend from one face to the next"));
      }
      if (engine.features.on("select_visible")) {
        next(iconButtonWidth(T_("Visible only"), fh));
        if (iconButton("select.visible", "view", T_("Visible only"), selectVisible ? IconState::On : IconState::Normal, fh,
                       T_("Islands: take only the faces the camera sees (turned toward you, on screen, not hidden\n"
                          "behind other faces). An island that wraps inside the model, or a skin under clothes,\n"
                          "gives just what you see. Turn the view to reach the rest.")))
          selectVisible = !selectVisible;
      }
      if (engine.features.on("viewport_pins")) {
        gap();
        size_t nsel = engine.doc.selectedFaces().size();
        ImGui::BeginDisabled(nsel == 0);
        next(iconButtonWidth(T_("Pin"), fh));
        if (iconButton("select.pin", "pin", T_("Pin"), IconState::Normal, fh,
                       T_("Pin the selected islands, so later UV edits (moving, packing, unwrapping, fixing\n"
                          "overlaps) leave them where they are. Pinned islands have blue stripes on the model.")))
          uvPinSelection(true, false);
        ImGui::EndDisabled();
        unpinButton("select.unpin");
        facesText(nsel);
      }
    }
  }

  // ---- 3. Right-aligned View & Overlay Cluster (Solo, View Mode, Wireframe, Seams, Retopo Preview, Sidebar toggle)
  const float cw = std::round((icons ? 126.f : 112.f) * uiScale);
  const bool hasSolo = !viewOnly && engine.doc.hasMesh();
  const bool hasPt = engine.viewOptions.mode == ViewMode::PathTraced;
  const bool hasRetopoBtn = engine.features.on("retopology") && engine.features.on("retopo_preview_toggle") && engine.doc.hasMesh();
  const float aw = std::round(fh * 0.58f);
  const float sp = ImGui::GetStyle().ItemSpacing.x;
  float rightClusterW = cw + iconButtonWidth(T_("Wireframe"), fh) + iconButtonWidth(T_("Seams"), fh) + sp * 2.f;
  if (hasSolo) rightClusterW += iconButtonWidth(T_("Solo"), fh) + sp;
  if (hasPt) rightClusterW += iconButtonWidth(T_("Path tracing"), fh) + sp;
  if (hasRetopoBtn) rightClusterW += iconButtonWidth(T_("Retopology preview"), fh) + 1.f + aw + sp;
  if (blenderOn()) rightClusterW += iconButtonWidth(T_("Brush & View Sidebar"), fh) + sp;

  if (!first) {
    const float curRight = ImGui::GetItemRectMax().x - winPos.x;
    const float maxRightLocal = ImGui::GetWindowContentRegionMax().x - 6.f;
    const float targetX = std::floor(maxRightLocal - rightClusterW);
    if (targetX > curRight + 12.f * uiScale) {
      ImGui::SameLine(targetX);
      first = true;  // start right cluster cleanly at targetX
    } else {
      gap();
    }
  }

  if (hasSolo) {
    bool on = engine.soloPicking;
    next(iconButtonWidth(T_("Solo"), fh));
    if (iconButton("solo", "solo", T_("Solo"), on || engine.doc.pieceHiddenCount() ? IconState::On : IconState::Normal, fh,
                   T_("Show one piece of the model alone: the hair, the lashes, a sleeve. Click a piece to show it\n"
                      "alone, Shift+click to show it too, Ctrl+click to hide it; what is hidden takes no paint.\n"
                      "Over the model: Shift+H shows the piece under the pointer alone, H hides it, Alt+H shows everything."),
                   "solo.pick"))
      engine.soloPicking = !on;
  }
  {
    next(cw);
    const ImVec2 cp = ImGui::GetCursorScreenPos();
    ImDrawList* barDl = ImGui::GetWindowDrawList();
    if (icons) ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(fh - 2.f * uiScale, ImGui::GetStyle().FramePadding.y));
    ImGui::SetNextItemWidth(cw);
    int vm = (int)engine.viewOptions.mode;
    bool open = ImGui::BeginCombo("##view", T_(viewModeLabel(std::clamp(vm, 0, (int)ViewMode::Count - 1))));
    if (icons) {
      ImGui::PopStyleVar();
      float isz = std::round(fh - 2.f * iconPad(fh, uiScale));
      ui::drawIcon(barDl, "view", cp + ImVec2(std::round(3.f * uiScale), (fh - isz) * 0.5f), isz, ui::iconColors(IconState::Normal));
    }
    if (open) {
      for (int m = 0; m < (int)ViewMode::Count; ++m) {
        if (!viewModeAvailable((ViewMode)m)) continue;
        if (ImGui::Selectable(L_(viewModeLabel(m)), m == vm)) engine.viewOptions.mode = (ViewMode)m;
      }
      ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
      ImGui::SetTooltip("%s", T_("View mode\nWhat the 3D view shows: the material, one channel, a bake, a check..."));
  }
  if (hasPt) {
    next(iconButtonWidth(T_("Path tracing"), fh));
    if (iconButton("path_trace", "path_trace", T_("Path tracing"), IconState::On, fh,
                   T_("The path tracer's settings: how many samples, light bounces, the ground's shadow.\n"
                      "The picture gets cleaner the longer nothing changes.")))
      ImGui::OpenPopup("##path_trace");
    ImVec2 a = ImGui::GetItemRectMin(), bPt = ImGui::GetItemRectMax();
    ImGui::SetNextWindowPos(ImVec2(a.x, bPt.y + 2.f), ImGuiCond_Appearing);
    if (ImGui::BeginPopup("##path_trace")) {
      pathTraceSettingsUI();
      ImGui::EndPopup();
    }
  }
  toggle("wire", "wire", T_("Wireframe"), engine.viewOptions.wireframe, T_("Draw the mesh's edges over the model"), "view.wireframe");
  toggle("seams_show", "seams_show", T_("Seams"), engine.viewOptions.seams, T_("Show the UV seams in red"), "view.seams");
  if (hasRetopoBtn) {
    ViewportOptions& vo = engine.viewOptions;
    const char* name = T_("Retopology preview");
    next(iconButtonWidth(name, fh) + 1.f + aw);
    if (iconButton("retopo_preview", "retopo_view", name, vo.retopoPreview ? IconState::On : IconState::Normal, fh,
                   T_("Show the retopology on the model: the zones (or the density) and the quads, kept up to date\n"
                      "with a quick preview as you change them. The retopology tools show them while chosen."),
                   "view.retopo_preview"))
      vo.retopoPreview = !vo.retopoPreview;
    ImGui::SameLine(0, 1.f);
    ImGui::PushID("retopo_preview.more");
    if (vo.retopoPreview) {
      ImGui::PushStyleColor(ImGuiCol_Button, ui::themeColor(th.accentDim));
      ImGui::PushStyleColor(ImGuiCol_ButtonHovered, mixColor(th.accentDim, th.accent, 0.16f));
      ImGui::PushStyleColor(ImGuiCol_ButtonActive, mixColor(th.accentDim, th.accent, 0.28f));
    }
    bool open = ImGui::Button("##arrow", ImVec2(aw, fh));
    if (vo.retopoPreview) ImGui::PopStyleColor(3);
    ImVec2 a = ImGui::GetItemRectMin(), bRt = ImGui::GetItemRectMax();
    engine.uiRects["btn.retopo_preview.more"] = {a.x, a.y, bRt.x - a.x, bRt.y - a.y};
    const float fs = ImGui::GetFontSize();
    ImGui::RenderArrow(ImGui::GetWindowDrawList(), ImVec2((a.x + bRt.x) * 0.5f - fs * 0.45f, (a.y + bRt.y) * 0.5f - fs * 0.35f),
                       ImGui::GetColorU32(ImGuiCol_Text), ImGuiDir_Down, 0.65f);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("%s", T_("What the retopology preview shows"));
    if (open) ImGui::OpenPopup("##retopo_show");
    ImGui::SetNextWindowPos(ImVec2(a.x, bRt.y + 2.f), ImGuiCond_Appearing);
    if (ImGui::BeginPopup("##retopo_show")) {
      ImGui::TextDisabled("%s", T_("Retopology preview"));
      ImGui::Separator();
      retopoShowSettings(true);
      ImGui::EndPopup();
    }
    ImGui::PopID();
  }
  if (blenderOn()) {
    next(fh);
    if (iconButton("vp.sidebar_toggle", "paint", T_("Brush & View Sidebar"), blui.sideOpen ? IconState::On : IconState::Normal, fh,
                   blui.sideOpen ? T_("Hide the 3D view's Brush / Colors / Scene sidebar")
                                 : T_("Open the 3D view's Brush / Colors / Scene sidebar"))) {
      blui.sideOpen = !blui.sideOpen;
      saveSession(true);
    }
  }

  ImGui::PopStyleVar(2);
  ImGui::Dummy(ImVec2(0.f, 2.f * uiScale));
  const float barEndY = ImGui::GetCursorScreenPos().y;
  ImGui::GetWindowDrawList()->AddLine(ImVec2(winPos.x, barEndY - 1.f), ImVec2(winPos.x + winW, barEndY - 1.f),
                                      ui::themeColor(th.border, 0.7f), 1.f);
  (void)barStartY;
}

}  // namespace patina
