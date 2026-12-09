// (1.2.7) The Blender layout: Patina arranged as Blender arranges its editors, over the same panels as the Full and
// Guided layouts, with balanced viewport proportions (Tools anchored stably on the far left, guaranteed 3D Viewport
// minimum width even when UV Editor and Sidebar are both open, clean panel headers, and compact Outliner indentation).
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/Log.h"
#include "ui/App.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace patina {

namespace {

using GuidedStep = App::GuidedStep;
using PropsTab = App::PropsTab;
using SideTab = App::SideTab;
using ShelfKind = App::ShelfKind;
using ui::IconState;

struct StepTab {
  GuidedStep step;
  const char* id;
  const char* name;
  const char* icon;
};
const StepTab kStepTabs[] = {{GuidedStep::Model, "model", N_("Model"), "object"},
                             {GuidedStep::UVs, "uvs", N_("UVs"), "uv_edit"},
                             {GuidedStep::Bake, "bake", N_("Texture & Bake"), "channel_ao"},
                             {GuidedStep::Paint, "paint", N_("Paint"), "paint"},
                             {GuidedStep::Export, "export", N_("Export"), "render"}};

const char* stepIcon(GuidedStep s) {
  for (auto& t : kStepTabs)
    if (t.step == s) return t.icon;
  return "star";
}

ImU32 stateColor(int state) {
  return state == 1 ? IM_COL32(104, 214, 126, 255) : state == 2 ? IM_COL32(246, 178, 56, 255) : IM_COL32(128, 134, 146, 200);
}

bool splitter(const char* id, ImVec2 pos, ImVec2 size, bool across, float& value, float sign, float lo, float hi, float scale) {
  ImGui::SetCursorScreenPos(pos);
  ImGui::InvisibleButton(id, ImVec2(std::max(size.x, 1.f), std::max(size.y, 1.f)));
  const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
  if (hot) ImGui::SetMouseCursor(across ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
  if (ImGui::IsItemActive()) {
    float d = across ? ImGui::GetIO().MouseDelta.x : ImGui::GetIO().MouseDelta.y;
    value = std::clamp(value + sign * d / scale, lo, hi);
  }
  ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (hot) {
    dl->AddRectFilled(a, b, ui::themeColor(ui::theme().accent, ImGui::IsItemActive() ? 0.85f : 0.48f));
  } else {
    // Subtle center grip dot line
    ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    if (across) dl->AddLine(ImVec2(c.x, c.y - 12.f * scale), ImVec2(c.x, c.y + 12.f * scale), ui::themeColor(ui::theme().border, 0.7f), 1.f);
    else dl->AddLine(ImVec2(c.x - 12.f * scale, c.y), ImVec2(c.x + 12.f * scale, c.y), ui::themeColor(ui::theme().border, 0.7f), 1.f);
  }
  return ImGui::IsItemDeactivated();
}

// Vertical tab on the 3D view's right edge (Blender N-panel rail)
bool sideTab(const char* id, const char* label, bool on, float w, float scale) {
  const ImVec2 ts = ImGui::CalcTextSize(label, nullptr, true);
  const bool clicked = ImGui::InvisibleButton(id, ImVec2(w, std::round(ts.x + 20.f * scale)));
  const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  const bool hov = ImGui::IsItemHovered();
  const ui::Theme& th = ui::theme();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float r = ImGui::GetStyle().FrameRounding;
  dl->AddRectFilled(a, b,
                    on  ? ui::themeColor(th.accentDim)
                    : hov ? ui::themeColor(th.frameHovered)
                          : ui::themeColor(th.window),
                    r);
  dl->AddRect(a, b, ui::themeColor(on ? th.accent : th.border, on ? 0.9f : 0.6f), r);
  if (on) {
    dl->AddRectFilled(ImVec2(a.x, a.y + 3.f * scale), ImVec2(a.x + 2.5f * scale, b.y - 3.f * scale), ui::themeColor(th.accent), 1.5f);
  }
  const ImVec2 c(std::round((a.x + b.x) * 0.5f), std::round((a.y + b.y) * 0.5f));
  const int v0 = dl->VtxBuffer.Size;
  dl->PushClipRectFullScreen();
  dl->AddText(ImVec2(std::round(c.x - ts.x * 0.5f), std::round(c.y - ts.y * 0.5f)),
              on ? ui::themeColor(th.text) : ImGui::GetColorU32(hov ? ImGuiCol_Text : ImGuiCol_TextDisabled), label,
              ImGui::FindRenderedTextEnd(label));
  dl->PopClipRect();
  for (int i = v0; i < dl->VtxBuffer.Size; ++i) {
    ImVec2& p = dl->VtxBuffer[i].pos;
    const ImVec2 d(p.x - c.x, p.y - c.y);
    p = ImVec2(c.x + d.y, c.y - d.x);
  }
  return clicked;
}

int treeRow(const char* id, int depth, int open, const char* icon, const std::string& name, const std::string& note,
            bool selected, bool dim, float rightW) {
  const float fh = ImGui::GetFrameHeight(), ind = std::round(fh * 0.65f) * depth;
  const ImVec2 p = ImGui::GetCursorScreenPos();
  const float w = ImGui::GetContentRegionAvail().x;
  int r = 0;
  if (ImGui::Selectable(id, selected, ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_AllowOverlap, ImVec2(w, fh)))
    r = ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) ? 2 : 1;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (selected) {
    dl->AddRectFilled(ImVec2(p.x, p.y + 2.f), ImVec2(p.x + 2.5f, p.y + fh - 2.f), ui::themeColor(ui::theme().accent), 1.5f);
  }
  const ImU32 text = ImGui::GetColorU32(dim ? ImGuiCol_TextDisabled : ImGuiCol_Text);
  const float th = ImGui::GetTextLineHeight();
  float x = p.x + ind + 4.f;
  if (open >= 0)
    ImGui::RenderArrow(dl, ImVec2(x, p.y + (fh - th) * 0.5f + th * 0.15f), ImGui::GetColorU32(ImGuiCol_TextDisabled),
                       open ? ImGuiDir_Down : ImGuiDir_Right, 0.68f);
  x += std::round(fh * 0.68f);
  if (icon) {
    const float isz = std::round(fh * 0.74f);
    ui::IconColors c = ui::iconColors(selected ? IconState::On : IconState::Normal);
    if (dim) c.alpha = 0.5f;
    ui::drawIcon(dl, icon, ImVec2(x, std::round(p.y + (fh - isz) * 0.5f)), isz, c);
    x += isz + std::round(fh * 0.25f);
  }
  const float right = p.x + w - rightW;
  float noteW = note.empty() ? 0.f : ImGui::CalcTextSize(note.c_str()).x;
  dl->PushClipRect(ImVec2(x, p.y), ImVec2(std::max(x, right - noteW - 6.f), p.y + fh), true);
  dl->AddText(ImVec2(x, std::round(p.y + (fh - th) * 0.5f)), text, name.c_str());
  dl->PopClipRect();
  if (!note.empty())
    dl->AddText(ImVec2(right - noteW - 4.f, std::round(p.y + (fh - th) * 0.5f)), ImGui::GetColorU32(ImGuiCol_TextDisabled), note.c_str());
  return r;
}

}  // namespace

// ------------------------------------------------------------------ the screen

void App::drawBlenderLayout() {
  blenderFollowTool();
  ImGuiViewport* vp = ImGui::GetMainViewport();
  const float statusH = ImGui::GetFrameHeight();
  const ImVec2 pos = vp->WorkPos, size(vp->WorkSize.x, vp->WorkSize.y - statusH);
  const float s = uiScale, gap = std::round(4.f * s), fh = ImGui::GetFrameHeight();
  ImGui::SetNextWindowPos(pos);
  ImGui::SetNextWindowSize(size);
  ImGui::SetNextWindowViewport(vp->ID);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::theme().bar);
  ImGui::Begin("##Blender", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavFocus);
  ImGui::PopStyleColor();
  ImGui::PopStyleVar(2);
  bool keep = false;

  // ---- Right column: Outliner over Properties Editor
  // On Paint, Outliner shows the full Layer Stack; on Model / UVs / Texture & Bake / Export, Outliner compacts
  // to a concise Scene & Texture Sets header so the active stage toolkit in Properties Editor gets ~80% height.
  const bool paintStep = guidedStep == GuidedStep::Paint;
  const float rightW = std::round(std::clamp(blui.rightW * s, 260.f * s, size.x * 0.42f));
  const float rx = pos.x + size.x - rightW;
  const float rawOutH = std::round(std::clamp(blui.outlinerH * s, 128.f * s, size.y - 220.f * s));
  const float outH = paintStep ? rawOutH : std::min(rawOutH, std::round(std::clamp(size.y * 0.19f, 128.f * s, 168.f * s)));
  keep |= splitter("##split_right", ImVec2(rx - gap, pos.y), ImVec2(gap, size.y), true, blui.rightW, -1.f, 260.f, 1600.f, s);
  if (paintStep) {
    keep |= splitter("##split_outliner", ImVec2(rx, pos.y + outH), ImVec2(rightW, gap), false, blui.outlinerH, 1.f, 128.f, 4000.f, s);
  } else {
    ImDrawList* bdl = ImGui::GetWindowDrawList();
    bdl->AddLine(ImVec2(rx, pos.y + outH + gap * 0.5f), ImVec2(rx + rightW, pos.y + outH + gap * 0.5f),
                 ui::themeColor(ui::theme().border, 0.7f), 1.f);
  }

  ImGui::SetCursorScreenPos(pos + ImVec2(size.x - rightW, 0.f));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::theme().window);
  ImGui::BeginChild("##outliner", ImVec2(rightW, outH), ImGuiChildFlags_AlwaysUseWindowPadding);
  {
    ImVec2 a = ImGui::GetWindowPos(), b = ImGui::GetWindowSize();
    embeddedRects.push_back({"window.Outliner", ImVec4(a.x, a.y, b.x, b.y)});
  }
  drawOutliner();
  ImGui::EndChild();

  ImGui::SetCursorScreenPos(ImVec2(rx, pos.y + outH + gap));
  ImGui::BeginChild("##properties_editor", ImVec2(rightW, size.y - outH - gap), ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  {
    ImVec2 a = ImGui::GetWindowPos(), b = ImGui::GetWindowSize();
    embeddedRects.push_back({"window.Properties Editor", ImVec4(a.x, a.y, b.x, b.y)});
  }
  drawPropertiesEditor();
  ImGui::EndChild();
  ImGui::PopStyleColor();

  // ---- Cohesive Left -> Center -> Right workspace choreography:
  // Left Zone: Focused Stage Tools + Brush & Color Studio (auto-tucked on non-Paint stages unless opened there)
  // Center Zone: 3D Viewport (+ UV Editor right beside the UV Toolkit) + Materials & Smart Surface Shelf below
  const float cx0 = pos.x, cw = size.x - rightW - gap;
  const bool shelf = paintStep;
  const bool uvStep = guidedStep == GuidedStep::UVs;
  const bool uv = uvStep || (shelf && uvBesideView);
  const float shelfH = shelf ? std::round(std::clamp(blui.shelfH * s, 130.f * s, size.y * 0.52f)) : 0.f;
  const float viewH = size.y - (shelf ? shelfH + gap : 0.f);

  // Track if the user explicitly opened the Brush tab while on a non-Paint stage
  static GuidedStep s_lastStage = GuidedStep::Count;
  static bool s_manualBrushHere = false;
  if (guidedStep != s_lastStage) {
    s_lastStage = guidedStep;
    s_manualBrushHere = false;
  }
  const bool showSideBody = blui.sideOpen && (paintStep || blui.side != SideTab::Brush || s_manualBrushHere);

  // 1. Far-left Tools rail (height = viewH)
  float x = cx0;
  const float toolsW = std::round(std::max(78.f * s, toolbarNamesW));
  embedPanel(&App::drawToolbar, ImVec2(x, pos.y), ImVec2(toolsW, viewH));
  x += toolsW + gap;

  // 2. Left Brush & Color Studio + slim vertical tab rail right next to Tools
  const float tabW = std::round(fh * 1.02f);
  const float remainAfterTools = std::max(96.f, cx0 + cw - x - tabW);
  const float minViewW = std::min(340.f * s, remainAfterTools * 0.42f);
  float sideW = 0.f;
  if (showSideBody) {
    const float maxSide = uv ? std::max(220.f * s, (remainAfterTools - minViewW) * 0.46f) : remainAfterTools * 0.50f;
    sideW = std::round(std::clamp(blui.sidebarW * s, 220.f * s, std::max(220.f * s, maxSide)));
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::theme().window);
    ImGui::BeginChild("##view_sidebar", ImVec2(sideW, viewH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    {
      ImVec2 a = ImGui::GetWindowPos(), b = ImGui::GetWindowSize();
      embeddedRects.push_back({"window.Sidebar", ImVec4(a.x, a.y, b.x, b.y)});
    }
    drawViewSidebar();
    ImGui::EndChild();
    ImGui::PopStyleColor();
    keep |= splitter("##split_side", ImVec2(x + sideW, pos.y), ImVec2(gap, viewH), true, blui.sidebarW, 1.f, 220.f, 1200.f, s);
    x += sideW + gap;
  }

  ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
  ImGui::BeginChild("##sidebar_tabs", ImVec2(tabW, viewH), ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
  {
    static const char* kSideNames[] = {N_("Brush"), N_("Colors"), N_("Scene"), N_("Blender"), N_("Material Edit")};
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, std::round(3.f * s)));
    ImGui::Dummy(ImVec2(0, 2.f * s));
    for (int t = 0; t < (int)SideTab::Count; ++t) {
      const bool on = showSideBody && (int)blui.side == t;
      if (sideTab((std::string("##side") + kSideNames[t]).c_str(), T_(kSideNames[t]), on, tabW, s)) {
        if (on) {
          blui.sideOpen = false;
          s_manualBrushHere = false;
        } else {
          blui.side = (SideTab)t;
          blui.sideOpen = true;
          if (!paintStep && (SideTab)t == SideTab::Brush) s_manualBrushHere = true;
        }
        keep = true;
      }
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects[std::string("blender.side.") + kSideNames[t]] = {a.x, a.y, b.x - a.x, b.y - a.y};
    }
    ImGui::PopStyleVar();
  }
  ImGui::EndChild();
  x += tabW + std::round(2.f * s);

  // 3. Center Canvas: 3D Viewport on left, 2D UV Editor directly adjacent to the right-hand UV Toolkit!
  const float canvasW = std::max(64.f, (cx0 + cw) - x);
  if (uv) {
    const float maxUv = std::max(170.f * s, canvasW - minViewW - gap);
    const float uvW = std::round(std::clamp(blui.uvShare * canvasW, 170.f * s, maxUv));
    const float viewW = std::max(32.f, canvasW - uvW - gap);

    ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
    panelEmbedded = true;
    panelEmbedSize = ImVec2(viewW, viewH);
    drawViewport(false);
    panelEmbedded = false;

    float sharePx = uvW;
    if (splitter("##split_uv", ImVec2(x + viewW, pos.y), ImVec2(gap, viewH), true, sharePx, -1.f, 170.f * s,
                 std::max(170.f * s, maxUv), 1.f)) {
      blui.uvShare = std::clamp(sharePx / std::max(canvasW, 1.f), 0.20f, 0.72f);
      keep = true;
    } else if (ImGui::IsItemActive()) {
      blui.uvShare = std::clamp(sharePx / std::max(canvasW, 1.f), 0.20f, 0.72f);
    }

    uvEditorClosable = !uvStep;
    embedPanel(&App::drawUVEditor, ImVec2(x + viewW + gap, pos.y), ImVec2(uvW, viewH));
    uvEditorClosable = false;
  } else {
    ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
    panelEmbedded = true;
    panelEmbedSize = ImVec2(canvasW, viewH);
    drawViewport(false);
    panelEmbedded = false;
  }

  // 4. Bottom Materials & Smart Surface Shelf (on Paint workspace)
  if (shelf) {
    keep |= splitter("##split_shelf", ImVec2(cx0, pos.y + viewH), ImVec2(cw, gap), false, blui.shelfH, -1.f, 130.f, 4000.f, s);
    ImGui::SetCursorScreenPos(ImVec2(cx0, pos.y + viewH + gap));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::theme().window);
    ImGui::BeginChild("##asset_shelf", ImVec2(cw, shelfH), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    {
      ImVec2 a = ImGui::GetWindowPos(), b = ImGui::GetWindowSize();
      embeddedRects.push_back({"window.Asset Shelf", ImVec4(a.x, a.y, b.x, b.y)});
    }
    drawAssetShelf();
    ImGui::EndChild();
    ImGui::PopStyleColor();
  }

  ImGui::End();
  if (keep) saveSession(true);
}

// ------------------------------------------------------------------ the steps, as workspace tabs in the menu bar

void App::blenderStepTabs() {
  const float s = uiScale, th = ImGui::GetTextLineHeight(), fh = ImGui::GetFrameHeight();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ui::Theme& t = ui::theme();
  ImGui::SameLine(0, 12.f * s);
  {
    ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddLine(ImVec2(p.x - 6.f * s, p.y + 4.f * s), ImVec2(p.x - 6.f * s, p.y + fh - 4.f * s),
                ui::themeColor(t.border, 0.8f));
  }
  for (auto& st : kStepTabs) {
    const StepState state = guidedStatus(st.step);
    const char* name = T_(st.name);
    const float dot = std::round(th * 0.30f), padX = std::round(10.f * s);
    const ImVec2 ts = ImGui::CalcTextSize(name);
    const ImVec2 sz(padX * 2.f + dot * 2.f + std::round(6.f * s) + ts.x, fh);
    ImGui::PushID(st.id);
    const bool clicked = ImGui::InvisibleButton("##step", sz);
    const bool on = guidedStep == st.step, hov = ImGui::IsItemHovered();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    engine.uiRects[std::string("blender.step.") + st.id] = {a.x, a.y, b.x - a.x, b.y - a.y};

    const float r = ImGui::GetStyle().FrameRounding;
    if (on) {
      dl->AddRectFilled(a + ImVec2(0, 2.f * s), b - ImVec2(0, 2.f * s), ui::themeColor(t.accentDim, 0.95f), r);
      dl->AddRect(a + ImVec2(0, 2.f * s), b - ImVec2(0, 2.f * s), ui::themeColor(t.accent, 0.85f), r);
      dl->AddRectFilled(ImVec2(a.x + 5.f * s, b.y - 2.5f * s), ImVec2(b.x - 5.f * s, b.y - 0.5f * s), ui::themeColor(t.accent), 1.f);
    } else if (hov) {
      dl->AddRectFilled(a + ImVec2(0, 2.f * s), b - ImVec2(0, 2.f * s), ui::themeColor(t.frameHovered, 0.65f), r);
    }

    const ImVec2 c(a.x + padX + dot, std::round((a.y + b.y) * 0.5f));
    if (state.state == 0) dl->AddCircle(c, dot * 0.85f, stateColor(0), 16, std::max(1.f, 1.3f * s));
    else dl->AddCircleFilled(c, dot, stateColor(state.state), 16);
    dl->AddText(ImVec2(c.x + dot + std::round(6.f * s), std::round(c.y - ts.y * 0.5f)),
                on ? ui::themeColor(t.text) : ImGui::GetColorU32(hov ? ImGuiCol_Text : ImGuiCol_TextDisabled), name);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("%s\n%s", name, state.text.c_str());
    if (clicked) setBlenderStep(st.step);
    ImGui::PopID();
    ImGui::SameLine(0, std::round(3.f * s));
  }
}

// ------------------------------------------------------------------ the Outliner

void App::drawOutliner() {
  Document& d = engine.doc;
  const float fh = ImGui::GetFrameHeight(), s = uiScale;
  const bool objects = engine.features.on("scene_objects");

  ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - (objects ? fh + 6.f * s : 0.f));
  ImGui::InputTextWithHint("##outliner_search", T_("Search layers..."), &blui.outlinerFilter);
  if (objects) {
    ImGui::SameLine(0, 6.f * s);
    if (iconButton("objects.add", "add_object", T_("Add a model"), IconState::Normal, fh,
                   T_("Add a model file to the scene as an object of its own (a character's clothes, eyes or hair),\n"
                      "where the file puts it, with its own layers"),
                   "file.add_model"))
      openFileDialog(DialogPurpose::AddObject);
  }
  ImGui::Spacing();

  const int n = engine.objectCount(), act = engine.activeObject();
  const float rowStep = fh + ImGui::GetStyle().ItemSpacing.y;
  for (int i = 0; i < n; ++i) {
    Document& o = engine.object(i);
    const bool active = i == act;
    ImGui::PushID(i);
    const ImVec2 rowPos = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    int r = treeRow("##object", 0, active ? 1 : 0, "object", o.displayName(), o.bridge.active ? T_("from Blender") : "", active,
                    o.objectHidden, fh + 2.f);
    {
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects["objects.row." + o.displayName()] = {a.x, a.y, b.x - a.x, b.y - a.y};
    }
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
      ImGui::SetTooltip("%s", F_("%u faces, %zu layers, %d x %d texture set%s", o.mesh.faceCount(), o.layers.size(), o.tileRes(),
                                 o.tileRes(), o.bridge.active ? ("\n" + F_("Linked to Blender's %s", o.bridge.object.c_str())).c_str() : "")
                                  .c_str());
    if (objects && ImGui::BeginPopupContextItem("##objctx")) objectMenu(i), ImGui::EndPopup();
    if (r == 2 && objects) objectRename = i, objectRenameText = o.displayName(), objectRenameOpen = true;
    else if (r == 1 && !active) selectObjectUI(i);
    if (objects) {
      ImGui::SetCursorScreenPos(ImVec2(rowPos.x + w - fh, rowPos.y));
      bool vis = !o.objectHidden;
      if (ui::eyeToggle("##eye", &vis, false, fh)) runCommand("set_object", {{"object", i}, {"visible", vis}});
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("%s", T_("Shown in the 3D view, renders and exports, or hidden"));
    }
    ImGui::PopID();
    if (!active) continue;

    const TileLayout& tl = d.mesh.tiles;
    const std::string res = F_("%d px", d.tileRes());
    if (tl.active()) {
      if (treeRow("##sets", 1, blui.setsOpen ? 1 : 0, "uv_checker", T_("Texture sets"), F_("%d · %s", tl.count(), res.c_str()),
                  false, false, 0.f))
        blui.setsOpen = !blui.setsOpen;
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        ImGui::SetTooltip("%s", T_("One texture per material slot or UDIM tile. The layers below paint all of them;\n"
                                   "click one to see it in the UV editor (the UVs step)."));
      if (blui.setsOpen)
        for (int k = 0; k < tl.count() && k < (int)tl.tiles.size(); ++k) {
          const TileInfo& ti = tl.tiles[k];
          std::string name = !ti.name.empty() ? ti.name : (tl.mode & TileByUdim) ? udimName(ti.udim) : F_("Set %d", k + 1);
          ImGui::PushID(k);
          if (treeRow("##set", 2, -1, nullptr, name, res, engine.uvOptions.tile == k, false, 0.f)) engine.uvOptions.tile = k;
          ImGui::PopID();
        }
    } else if (treeRow("##set", 1, -1, "uv_checker", T_("Texture set"), res, blui.props == PropsTab::TextureSet, false, 0.f)) {
      blui.props = PropsTab::TextureSet;
    }

    size_t count = 0;
    for (auto& l : d.layers) count += !l->isBaked() && !l->isFolder();
    std::string info = tl.active() ? F_("%zu · all %d sets", count, tl.count()) : std::to_string(count);
    if (treeRow("##layers", 1, blui.layersOpen ? 1 : 0, "add_folder", T_("Layers"), info, false, false, 0.f))
      blui.layersOpen = !blui.layersOpen;
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
      ImGui::SetTooltip("%s", T_("The object's layers. Each one paints every texture set."));
    if (!blui.layersOpen) continue;

    // Compact 6px indent instead of 36px so layer rows have full room for names, thumbnails, and mask icons
    const float ind = std::round(6.f * s);
    ImGui::Indent(ind);
    thumbBudget = 3;
    layersButtons();
    const float rest = ImGui::GetContentRegionAvail().y - (n - i - 1) * rowStep - 2.f * s;
    outlinerDrawing = true;
    layersTree(std::max(rest, 5.f * rowStep));
    outlinerDrawing = false;
    ImGui::Unindent(ind);
  }
  objectPopups();
}

// ------------------------------------------------------------------ the Properties editor

void App::drawPropertiesEditor() {
  struct Tab {
    PropsTab tab;
    const char* icon;
    const char* name;
    bool on;
  };
  const Tab tabs[] = {
      {PropsTab::Step, stepIcon(guidedStep), N_("Step"), true},
      {PropsTab::Object, "object", N_("Object"), true},
      {PropsTab::Layer, "opacity", N_("Layer"), true},
      {PropsTab::TextureSet, "uv_checker", N_("Texture Set"), true},
      {PropsTab::FaceSets, "face_sets", N_("Face Sets"), engine.features.on("face_sets")},
      {PropsTab::Retopology, "quads", N_("Retopology"), engine.features.on("retopology")},
      {PropsTab::History, "view_back", N_("History"), true},
      {PropsTab::Notes, "note", N_("Notes"), true},
      {PropsTab::Console, "more", N_("Console"), true},
  };
  const char* activeTitle = N_("Properties");
  const char* activeIcon = "more";
  for (auto& t : tabs) {
    if (t.tab == blui.props && !t.on) blui.props = PropsTab::Step;
    if (t.tab == blui.props) activeTitle = t.name, activeIcon = t.icon;
  }

  const ui::Theme& th = ui::theme();
  const float s = uiScale, fh = ImGui::GetFrameHeight(), bw = std::round(fh * 1.25f), pad = std::round(4.f * s);
  const ImVec2 avail = ImGui::GetContentRegionAvail();

  // ---- Vertical icon tab rail on the left
  ImGui::PushStyleColor(ImGuiCol_ChildBg, th.menuBar);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad * 1.5f));
  ImGui::BeginChild("##props_tabs", ImVec2(bw + 2.f * pad, avail.y), ImGuiChildFlags_AlwaysUseWindowPadding,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, std::round(3.f * s)));
  if (iconButton("props.pin", blui.propsPinned ? "pin" : "unpin", T_("Keep This Tab"),
                 blui.propsPinned ? IconState::On : IconState::Normal, bw,
                 blui.propsPinned ? T_("Pinned: the tab stays as it is when you choose a tool or a workspace. Click to unpin.")
                                  : T_("Unpinned: choosing a tool or a workspace shows its tab (Select: the Step tab, Paint: "
                                       "the Layer tab). Click to keep the tab you choose."),
                 nullptr, false, bw)) {
    blui.propsPinned = !blui.propsPinned;
    saveSession(true);
  }
  ImGui::Dummy(ImVec2(0, pad));
  ImGui::Separator();
  ImGui::Dummy(ImVec2(0, pad));
  for (auto& t : tabs) {
    if (!t.on) continue;
    std::string tip = t.tab == PropsTab::Step ? F_("%s: %s", T_(t.name), T_(kStepTabs[(int)guidedStep].name)) : std::string(T_(t.name));
    const bool isSel = blui.props == t.tab;
    if (iconButton((std::string("props.tab.") + t.name).c_str(), t.icon, tip.c_str(), isSel ? IconState::Chosen : IconState::Normal,
                   bw, nullptr, nullptr, false, bw)) {
      blui.props = t.tab;
      saveSession(true);
    }
    if (t.tab == PropsTab::Step || t.tab == PropsTab::Retopology) {
      ImGui::Dummy(ImVec2(0, pad * 0.5f));
      ImGui::Separator();
      ImGui::Dummy(ImVec2(0, pad * 0.5f));
    }
  }
  ImGui::PopStyleVar();
  ImGui::EndChild();
  ImGui::PopStyleColor();
  ImGui::SameLine(0, 0);

  // ---- Active tab title header + panel body
  const ImVec2 rightAvail = ImGui::GetContentRegionAvail();
  ImGui::BeginChild("##props_right_wrap", rightAvail, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
  {
    const float hdrH = std::round(fh + 6.f * s);
    const ImVec2 hp = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(hp, ImVec2(hp.x + rightAvail.x, hp.y + hdrH), ui::themeColor(th.menuBar, 0.7f));
    dl->AddLine(ImVec2(hp.x, hp.y + hdrH - 1.f), ImVec2(hp.x + rightAvail.x, hp.y + hdrH - 1.f), ui::themeColor(th.border, 0.75f));
    const float isz = std::round(fh * 0.74f);
    ui::drawIcon(dl, activeIcon, ImVec2(hp.x + 10.f * s, std::round(hp.y + (hdrH - isz) * 0.5f)), isz, ui::iconColors(IconState::Normal));
    std::string hdrText = blui.props == PropsTab::Step ? F_("%s: %s", T_(activeTitle), T_(kStepTabs[(int)guidedStep].name))
                                                       : std::string(T_(activeTitle));
    dl->AddText(ImVec2(hp.x + 14.f * s + isz, std::round(hp.y + (hdrH - ImGui::GetTextLineHeight()) * 0.5f)),
                ui::themeColor(th.text), hdrText.c_str());

    // Smart 1-click stage jump pill when Properties is pinned/focused on another tab than this workspace's primary one
    const PropsTab stageHome = (guidedStep == GuidedStep::Paint) ? PropsTab::Layer : PropsTab::Step;
    if (blui.props != stageHome) {
      const char* jumpLbl = guidedStep == GuidedStep::UVs    ? L_("UV Toolkit##jmp")
                          : guidedStep == GuidedStep::Bake   ? L_("Baker##jmp")
                          : guidedStep == GuidedStep::Paint  ? L_("Layer##jmp")
                                                             : L_("Step##jmp");
      const float jw = ImGui::CalcTextSize(jumpLbl, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2.2f;
      if (rightAvail.x > jw + 110.f * s) {
        ImGui::SetCursorScreenPos(ImVec2(hp.x + rightAvail.x - jw - 6.f * s, std::round(hp.y + (hdrH - fh) * 0.5f)));
        if (ui::pillButton(jumpLbl, false)) {
          blui.props = stageHome;
          saveSession(true);
        }
        if (ImGui::IsItemHovered())
          ImGui::SetTooltip("%s", T_("Show the panel for the step you are on"));
      }
    }
    ImGui::SetCursorScreenPos(ImVec2(hp.x, hp.y + hdrH));
  }
  const ImVec2 cs = ImGui::GetContentRegionAvail();
  auto region = [&](const char* id, auto&& body) {
    ImGui::BeginChild(id, cs, ImGuiChildFlags_AlwaysUseWindowPadding);
    body();
    ImGui::EndChild();
  };
  switch (blui.props) {
    case PropsTab::Step: region("##props_step", [&] { stepGuidePanel(); }); break;
    case PropsTab::Object:
      region("##props_object", [&] {
        Document& d = engine.doc;
        ImGui::SeparatorText(d.displayName().c_str());
        if (d.hasMesh()) {
          ImGui::Text(T_("%zu vertices  ·  %u faces  ·  %zu triangles  ·  %u UV islands"), d.mesh.positions.size(), d.mesh.faceCount(),
                      d.mesh.tris.size(), d.mesh.islandCount);
          ImGui::TextDisabled(T_("%d × %d texture set (%d total)"), d.tileRes(), d.tileRes(), d.mesh.tiles.count());
        }
        if (d.bridge.active) ImGui::TextDisabled(T_("Linked to Blender's %s"), d.bridge.object.c_str());
        if (engine.features.on("scene_objects")) objectPlacementUI();
      });
      break;
    case PropsTab::Layer: region("##props_layer", [&] { layerProperties(); }); break;
    case PropsTab::TextureSet: embedPanel(&App::drawTextureSet, ImVec2(-1.f, 0.f), cs); break;
    case PropsTab::FaceSets: region("##props_facesets", [&] { faceSetsPanel(); }); break;
    case PropsTab::Retopology:
      region("##props_retopo", [&] {
        retopoShown = true;
        engine.retopo().wantPreviewAt = nowSeconds();
        retopoPanel();
      });
      break;
    case PropsTab::History: embedPanel(&App::drawHistory, ImVec2(-1.f, 0.f), cs); break;
    case PropsTab::Notes: embedPanel(&App::drawNotes, ImVec2(-1.f, 0.f), cs); break;
    default: embedPanel(&App::drawConsole, ImVec2(-1.f, 0.f), cs); break;
  }
  ImGui::EndChild();
}

// ------------------------------------------------------------------ the 3D view's sidebar

void App::drawViewSidebar() {
  static const char* kSideTitles[] = {N_("Brush Studio"), N_("Colors"), N_("Scene & Lighting"), N_("Blender Link"), N_("Material Editor")};
  const ui::Theme& th = ui::theme();
  const float s = uiScale, fh = ImGui::GetFrameHeight(), hdrH = std::round(fh + 4.f * s);
  const ImVec2 avail = ImGui::GetContentRegionAvail(), hp = ImGui::GetCursorScreenPos();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(hp, ImVec2(hp.x + avail.x, hp.y + hdrH), ui::themeColor(th.menuBar, 0.75f));
  dl->AddLine(ImVec2(hp.x, hp.y + hdrH - 1.f), ImVec2(hp.x + avail.x, hp.y + hdrH - 1.f), ui::themeColor(th.border, 0.75f));
  const char* title = T_(kSideTitles[std::clamp((int)blui.side, 0, (int)SideTab::Count - 1)]);
  dl->AddText(ImVec2(hp.x + 10.f * s, std::round(hp.y + (hdrH - ImGui::GetTextLineHeight()) * 0.5f)), ui::themeColor(th.text), title);

  const float cbS = std::round(fh * 0.8f);
  ImGui::SetCursorScreenPos(ImVec2(hp.x + avail.x - cbS - 6.f * s, hp.y + (hdrH - cbS) * 0.5f));
  if (ImGui::InvisibleButton("##side_close", ImVec2(cbS, cbS))) {
    blui.sideOpen = false;
    saveSession(true);
  }
  {
    const bool hov = ImGui::IsItemHovered();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(), c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    if (hov) dl->AddRectFilled(a, b, ui::themeColor(th.frameHovered), 3.f);
    const float r = cbS * 0.22f;
    const ImU32 col = ImGui::GetColorU32(hov ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    dl->AddLine(ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r), col, 1.4f * s);
    dl->AddLine(ImVec2(c.x - r, c.y + r), ImVec2(c.x + r, c.y - r), col, 1.4f * s);
    if (hov) ImGui::SetTooltip("%s", T_("Fold the side panel away"));
  }
  ImGui::SetCursorScreenPos(ImVec2(hp.x, hp.y + hdrH));

  const ImVec2 cs = ImGui::GetContentRegionAvail();
  switch (blui.side) {
    case SideTab::Brush: embedPanel(&App::drawProperties, ImVec2(-1.f, 0.f), cs); break;
    case SideTab::Colors: embedPanel(&App::drawColors, ImVec2(-1.f, 0.f), cs); break;
    case SideTab::View:
      ImGui::BeginChild("##side_view", cs, ImGuiChildFlags_AlwaysUseWindowPadding);
      sceneUI();
      ImGui::EndChild();
      break;
    case SideTab::MaterialEdit:
      ImGui::BeginChild("##side_material_edit", cs, ImGuiChildFlags_AlwaysUseWindowPadding);
      materialEditorBody();
      ImGui::EndChild();
      break;
    default: embedPanel(&App::drawBlender, ImVec2(-1.f, 0.f), cs); break;
  }
}

// ------------------------------------------------------------------ the asset shelf

void App::drawAssetShelf() {
  const float s = uiScale;
  const ImVec2 avail = ImGui::GetContentRegionAvail(), origin = ImGui::GetCursorScreenPos();
  const float catW = std::round(std::clamp(blui.shelfCatalogW * s, 100.f * s, std::max(100.f * s, avail.x * 0.55f)));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::theme().menuBar);
  ImGui::BeginChild("##shelf_catalogs", ImVec2(catW, avail.y), ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleColor();
  auto item = [&](const std::string& label, bool sel, const char* key) {
    bool r = ImGui::Selectable(label.c_str(), sel);
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    if (sel) {
      ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(a.x, a.y + 2.f), ImVec2(a.x + 2.5f, b.y - 2.f),
                                                ui::themeColor(ui::theme().accent), 1.5f);
    }
    engine.uiRects[std::string("shelf.") + key] = {a.x, a.y, b.x - a.x, b.y - a.y};
    if (r) saveSession(true);
    return r;
  };
  const int kind = blui.shelf == ShelfKind::Materials ? 0 : blui.shelf == ShelfKind::Brushes ? 2 : 1;
  {
    static const char* kKinds[] = {N_("Materials"), N_("Smart"), N_("Brushes")};
    static const ShelfKind kFirst[] = {ShelfKind::Materials, ShelfKind::SmartMaterials, ShelfKind::Brushes};
    const float rowAvail = ImGui::GetContentRegionAvail().x - 4.f * s;
    float tw[3], twSum = 0.f;
    for (int k = 0; k < 3; ++k) {
      tw[k] = ImGui::CalcTextSize(T_(kKinds[k])).x + 6.f * s;
      twSum += tw[k];
    }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(2.f * s, 2.f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.f * s, ImGui::GetStyle().FramePadding.y));
    float usedW = 0.f;
    for (int k = 0; k < 3; ++k) {
      if (k) ImGui::SameLine();
      const float bw = (k == 2) ? std::max(18.f, rowAvail - usedW)
                                : std::floor(rowAvail * (tw[k] / std::max(1.f, twSum)));
      usedW += bw;
      const bool on = kind == k;
      if (ui::pillButton((std::string(T_(kKinds[k])) + "##shelfkind").c_str(), on, ImVec2(bw, 0)) && !on)
        blui.shelf = kFirst[k], saveSession(true);
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects[std::string("shelf.kind.") + kKinds[k]] = {a.x, a.y, b.x - a.x, b.y - a.y};
    }
    ImGui::PopStyleVar(2);
  }
  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();
  ImGui::BeginChild("##shelf_catalog_list", ImVec2(0, 0));
  if (kind == 0) {
    // (1.2.25) the model's swatches first: what this model was painted with
    if (item(std::string(T_("This model")) + "##mat_model", modelSwatchesShown, "materials:model")) modelSwatchesShown = true;
    if (item(std::string(T_("All")) + "##mat_all", !modelSwatchesShown && materialCategory.empty(), "materials"))
      materialCategory.clear(), modelSwatchesShown = false;
    for (auto& c : engine.materials.categories())
      if (item(c + "##mat_" + c, !modelSwatchesShown && materialCategory == c, ("materials:" + c).c_str()))
        materialCategory = c, modelSwatchesShown = false;
  } else if (kind == 1) {
    if (item(std::string(T_("Smart materials")) + "##smart", blui.shelf == ShelfKind::SmartMaterials, "smart_materials"))
      blui.shelf = ShelfKind::SmartMaterials;
    if (item(std::string(T_("Smart masks")) + "##masks", blui.shelf == ShelfKind::SmartMasks, "smart_masks"))
      blui.shelf = ShelfKind::SmartMasks;
  } else {
    if (item(std::string(T_("All")) + "##brush_all", blui.brushCategory.empty(), "brushes")) blui.brushCategory.clear();
    std::string last;
    for (auto& p : engine.brushes.presets()) {
      if (p.category == last) continue;
      last = p.category;
      if (item(p.category + "##brush_" + p.category, blui.brushCategory == p.category, ("brushes:" + p.category).c_str()))
        blui.brushCategory = p.category;
    }
  }
  ImGui::EndChild();
  ImGui::EndChild();
  const float gap = std::round(4.f * s);
  if (splitter("##split_shelf_catalogs", ImVec2(origin.x + catW, origin.y), ImVec2(gap, avail.y), true,
               blui.shelfCatalogW, 1.f, 100.f, 2000.f, s))
    saveSession(true);
  {
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    engine.uiRects["shelf.border"] = {a.x, a.y, b.x - a.x, b.y - a.y};
  }
  ImGui::SetCursorScreenPos(ImVec2(origin.x + catW + gap, origin.y));
  const ImVec2 cs = ImGui::GetContentRegionAvail();
  if (blui.shelf == ShelfKind::Brushes) {
    brushCategoryOnly = true;
    brushCategoryShown = blui.brushCategory;
    embedPanel(&App::drawBrushes, ImVec2(-1.f, 0.f), cs);
    brushCategoryOnly = false;
  } else {
    materialsTabShown = (int)blui.shelf;
    embedPanel(&App::drawMaterials, ImVec2(-1.f, 0.f), cs);
    materialsTabShown = -1;
  }
}

// ------------------------------------------------------------------ open_window, and the session

bool App::blenderOpenWindow(const std::string& w) {
  if (w == "properties") blui.side = SideTab::Brush, blui.sideOpen = true;
  else if (w == "colors") blui.side = SideTab::Colors, blui.sideOpen = true;
  else if (w == "blender") blui.side = SideTab::Blender, blui.sideOpen = true;
  else if (w == "material_editor") blui.side = SideTab::MaterialEdit, blui.sideOpen = true;
  else if (w == "layers") blui.props = PropsTab::Layer;
  else if (w == "materials") setBlenderStep(GuidedStep::Paint), blui.shelf = ShelfKind::Materials;
  else if (w == "brushes") setBlenderStep(GuidedStep::Paint), blui.shelf = ShelfKind::Brushes;
  else if (w == "texture_set") blui.props = PropsTab::TextureSet;
  else if (w == "face_sets") blui.props = PropsTab::FaceSets;
  else if (w == "retopology") blui.props = PropsTab::Retopology;
  else if (w == "history") blui.props = PropsTab::History;
  else if (w == "notes") blui.props = PropsTab::Notes;
  else if (w == "console") blui.props = PropsTab::Console;
  else return false;
  return true;
}

void App::blenderSessionLoad(const json& j) {
  if (!j.is_object()) return;
  blui.rightW = j.value("right", blui.rightW);
  blui.outlinerH = j.value("outliner", blui.outlinerH);
  blui.shelfH = j.value("shelf", blui.shelfH);
  blui.sidebarW = j.value("sidebar", blui.sidebarW);
  blui.shelfCatalogW = j.value("shelf_catalogs", blui.shelfCatalogW);
  blui.uvShare = std::clamp(j.value("uv_share", blui.uvShare), 0.15f, 0.75f);
  blui.props = (PropsTab)std::clamp(j.value("properties_tab", (int)blui.props), 0, (int)PropsTab::Count - 1);
  blui.side = (SideTab)std::clamp(j.value("sidebar_tab", (int)blui.side), 0, (int)SideTab::Count - 1);
  blui.sideOpen = j.value("sidebar_open", blui.sideOpen);
  blui.propsPinned = j.value("properties_pinned", blui.propsPinned);
  blui.shelf = (ShelfKind)std::clamp(j.value("shelf_catalog", (int)blui.shelf), 0, (int)ShelfKind::Brushes);
  blui.brushCategory = j.value("brush_category", blui.brushCategory);
  blui.setsOpen = j.value("sets_open", blui.setsOpen);
  blui.layersOpen = j.value("layers_open", blui.layersOpen);
}

json App::blenderSessionSave() const {
  return json{{"right", blui.rightW},          {"outliner", blui.outlinerH},   {"shelf", blui.shelfH},
              {"sidebar", blui.sidebarW},      {"uv_share", blui.uvShare},     {"properties_tab", (int)blui.props},
              {"sidebar_tab", (int)blui.side}, {"sidebar_open", blui.sideOpen}, {"shelf_catalog", (int)blui.shelf},
              {"brush_category", blui.brushCategory}, {"sets_open", blui.setsOpen}, {"layers_open", blui.layersOpen},
              {"properties_pinned", blui.propsPinned}, {"shelf_catalogs", blui.shelfCatalogW}};
}

}  // namespace patina
