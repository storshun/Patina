// Unified UV Layout Studio Toolkit (UVToolkit.cpp): brings every UV workflow stage —
// Health & Overlays, Cut & Seams (with Live Unwrap), Unwrap & Flatten (including 1-click Auto By Parts,
// Relax Stretch, and Straighten Quads), Orient & Multi-Island Align/Distribute, and Pack & Texel Density —
// into one cohesive, artist-friendly panel shared across Guided, Blender, and Full layouts.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include "core/UVIsland.h"
#include "core/UVOps.h"
#include "ui/App.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace patina {

namespace {

void tkTip(const char* text, const char* key = nullptr) {
  if (!text || !*text || !ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) return;
  if (key) ImGui::SetTooltip("%s\n%s: %s", text, T_("Key"), key);  // (1.2.27) the tool's key, as on the tool rail
  else ImGui::SetTooltip("%s", text);
}

bool accentButton(const char* label, ImVec2 size, ImVec4 accent) {
  const ImVec4 dark(0.11f, 0.12f, 0.14f, 1.f);
  ImGui::PushStyleColor(ImGuiCol_Button, App::mixColor(dark, accent, 0.58f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, App::mixColor(dark, accent, 0.74f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, App::mixColor(dark, accent, 0.88f));
  bool clicked = ImGui::Button(label, size);
  ImGui::PopStyleColor(3);
  return clicked;
}

// Replicates UVEditor.cpp's unpinned + mirror-linked loop expansion for discrete transforms.
std::vector<uint32_t> unpinnedLinkedLoops(App& app, const std::vector<uint32_t>& sel, bool* pinnedHit) {
  Document& d = app.engine.doc;
  const Mesh& m = d.mesh;
  std::vector<uint8_t> in(m.loopCount(), 0);
  for (uint32_t l : sel)
    if (l < in.size()) in[l] = 1;
  const uv::MirrorLinks& L = d.mirrorLinks();
  if (!L.empty() && L.source.size() == in.size()) {
    for (uint32_t l = 0; l < in.size(); ++l)
      if (in[l] && L.source[l] != l) in[L.source[l]] = 1;
    for (uint32_t l = 0; l < in.size(); ++l)
      if (L.source[l] != l && in[L.source[l]]) in[l] = 1;
  }
  if (pinnedHit) *pinnedHit = false;
  for (uint32_t f = 0; f < m.faceCount(); ++f)
    if (uv::isPinned(m, f))
      for (uint32_t l = m.faceStart[f]; l < m.faceStart[f + 1]; ++l)
        if (in[l]) {
          in[l] = 0;
          if (pinnedHit) *pinnedHit = true;
        }
  std::vector<uint32_t> out;
  out.reserve(sel.size());
  for (uint32_t l = 0; l < in.size(); ++l)
    if (in[l]) out.push_back(l);
  return out;
}

}  // namespace

void App::triggerLiveUnwrap() {
  Document& d = engine.doc;
  if (!d.hasMesh() || d.mesh.faceCount() == 0 || d.mesh.faceCount() > 60000) return;
  cancelUVTransform();
  uvRunOnSelection("uv_unwrap", {{"method", "lscm"}, {"selection", false}, {"reproject", reprojectOnUVEdit}},
                   T_("Live unwrapped along seams"));
}

void App::uvCutSelectionToIsland() {
  if (!engine.doc.hasMesh() || engine.doc.selectedFaces().empty()) {
    uvToast(T_("Select faces on the model or in the UV editor first, then make them an island"));
    return;
  }
  cancelUVTransform();
  makeIslandFromSelection();
}

void App::uvAlignIslands(int mode) {
  Document& d = engine.doc;
  if (!d.hasMesh()) return;
  cancelUVTransform();
  Mesh& m = d.mesh;
  if (m.loopIsland.size() != m.loopCount()) m.computeUVTopology();

  const auto selLoops = uvSelectedLoops();
  if (selLoops.empty()) {
    uvToast(T_("Select UV islands or points to line up"));
    return;
  }

  // Vertex alignment mode (Left/CenterU/Right/Bottom/CenterV/Top) snaps selected unpinned vertices directly.
  if (uvSelectMode == UVSelectMode::Vertex && mode >= 0 && mode < 6) {
    bool pinned = false;
    auto loops = unpinnedLinkedLoops(*this, selLoops, &pinned);
    if (loops.empty()) {
      uvToast(pinned ? T_("Selected UV vertices belong to pinned islands (Alt+P unpins)") : T_("Select UV vertices first"));
      return;
    }
    Rect2 b = uv::boundsOfLoops(m, loops);
    Mesh work = m;
    for (uint32_t l : loops) {
      if (mode == 0) work.loopUV[l].x = b.lo.x;
      else if (mode == 1) work.loopUV[l].x = b.center().x;
      else if (mode == 2) work.loopUV[l].x = b.hi.x;
      else if (mode == 3) work.loopUV[l].y = b.lo.y;
      else if (mode == 4) work.loopUV[l].y = b.center().y;
      else if (mode == 5) work.loopUV[l].y = b.hi.y;
    }
    d.applyUVs(work.loopUV, reprojectOnUVEdit, "Align UV vertices");
    return;
  }

  // Island / Face alignment & distribution: move each selected unpinned primary island rigidly
  // (keeping any stacked mirror copy locked to its primary half).
  std::vector<uint32_t> selFaces = d.selectedFaces();
  if (selFaces.empty() && uvSelectMode == UVSelectMode::Vertex) {
    for (uint32_t f = 0; f < m.faceCount(); ++f)
      for (uint32_t l = m.faceStart[f]; l < m.faceStart[f + 1]; ++l)
        if (l < uvLoopSel.size() && uvLoopSel[l]) {
          selFaces.push_back(f);
          break;
        }
  }
  if (selFaces.empty()) {
    uvToast(T_("Select UV islands first"));
    return;
  }

  const uv::MirrorLinks& L = d.mirrorLinks();
  std::vector<uint8_t> wantPrimaryIsland(m.islandCount + 1, 0);
  bool pinnedSkipped = false;
  for (uint32_t f : selFaces) {
    if (f >= m.faceCount() || !m.faceSize(f)) continue;
    uint32_t pf = (f < L.primary.size() && L.primary[f] >= 0) ? (uint32_t)L.primary[f] : f;
    if (uv::isPinned(m, pf) || uv::isPinned(m, f)) {
      pinnedSkipped = true;
      continue;
    }
    uint32_t isl = m.loopIsland[m.faceStart[pf]];
    if (isl < m.islandCount) wantPrimaryIsland[isl] = 1;
  }

  struct IslandGroup {
    uint32_t id = 0;
    std::vector<uint32_t> faces;
    std::vector<uint32_t> loops;
    Rect2 box;
  };
  std::map<uint32_t, IslandGroup> groupsMap;
  for (uint32_t f = 0; f < m.faceCount(); ++f) {
    if (!m.faceSize(f)) continue;
    uint32_t pf = (f < L.primary.size() && L.primary[f] >= 0) ? (uint32_t)L.primary[f] : f;
    uint32_t isl = m.loopIsland[m.faceStart[pf]];
    if (isl >= m.islandCount || !wantPrimaryIsland[isl]) continue;
    if (uv::isPinned(m, f) || uv::isPinned(m, pf)) continue;
    auto& g = groupsMap[isl];
    g.id = isl;
    g.faces.push_back(f);
  }

  std::vector<IslandGroup> groups;
  groups.reserve(groupsMap.size());
  Rect2 total;
  for (auto& [id, g] : groupsMap) {
    g.loops = uv::loopsOfFaces(m, g.faces);
    g.box = uv::boundsOfLoops(m, g.loops);
    if (!g.loops.empty() && g.box.valid()) {
      total.add(g.box.lo);
      total.add(g.box.hi);
      groups.push_back(std::move(g));
    }
  }

  if (groups.empty()) {
    uvToast(pinnedSkipped ? T_("Pinned islands stay in place (Alt+P unpins)") : T_("Select UV islands first"));
    return;
  }

  if (mode >= 6 && groups.size() < 3) {
    uvToast(T_("Select at least three UV islands to space them out"));
    return;
  }

  // With 1 island selected, align to the current 0..1 UV tile (with island padding); with 2+, align to selection bounds.
  if (groups.size() == 1 && mode < 6) {
    const TileLayout& tl = m.tiles;
    vec2 tileOrigin(0.f);
    if (tl.active()) {
      int tile = std::clamp(engine.uvOptions.tile, 0, tl.count() - 1);
      tileOrigin = vec2(tl.uvOrigin(tile));
    }
    const float pad = std::clamp(uvPackMarginPx / float(std::max(256, d.tileRes())), 0.f, 0.1f);
    total = Rect2();
    total.add(tileOrigin + vec2(pad));
    total.add(tileOrigin + vec2(1.f - pad));
  }

  Mesh work = m;
  bool moved = false;
  if (mode < 6) {
    for (auto& g : groups) {
      vec2 delta(0.f);
      if (mode == 0) delta.x = total.lo.x - g.box.lo.x;
      else if (mode == 1) delta.x = total.center().x - g.box.center().x;
      else if (mode == 2) delta.x = total.hi.x - g.box.hi.x;
      else if (mode == 3) delta.y = total.lo.y - g.box.lo.y;
      else if (mode == 4) delta.y = total.center().y - g.box.center().y;
      else if (mode == 5) delta.y = total.hi.y - g.box.hi.y;
      if (glm::length(delta) > 1e-6f) {
        uv::translate(work, g.loops, delta);
        moved = true;
      }
    }
  } else {
    const int ax = (mode == 6) ? 0 : 1;
    std::sort(groups.begin(), groups.end(), [ax](const IslandGroup& a, const IslandGroup& b) {
      float ca = ax == 0 ? a.box.center().x : a.box.center().y;
      float cb = ax == 0 ? b.box.center().x : b.box.center().y;
      return ca < cb;
    });
    const float lo = ax == 0 ? total.lo.x : total.lo.y;
    const float hi = ax == 0 ? total.hi.x : total.hi.y;
    float sumSpan = 0.f;
    for (const auto& g : groups) sumSpan += (ax == 0 ? g.box.size().x : g.box.size().y);
    const float gap = ((hi - lo) - sumSpan) / float(groups.size() - 1);
    float cursor = lo;
    for (size_t i = 0; i < groups.size(); ++i) {
      const float curLo = ax == 0 ? groups[i].box.lo.x : groups[i].box.lo.y;
      const float span = ax == 0 ? groups[i].box.size().x : groups[i].box.size().y;
      const float targetLo = (i == 0) ? lo : (i + 1 == groups.size()) ? (hi - span) : cursor;
      vec2 delta(0.f);
      if (ax == 0) delta.x = targetLo - curLo;
      else delta.y = targetLo - curLo;
      if (glm::length(delta) > 1e-6f) {
        uv::translate(work, groups[i].loops, delta);
        moved = true;
      }
      cursor = targetLo + span + gap;
    }
  }

  if (moved) {
    d.applyUVs(work.loopUV, reprojectOnUVEdit, mode >= 6 ? "Distribute UV islands" : "Align UV islands");
    uvToast(mode >= 6 ? T_("Spaced the selected islands out evenly") : T_("Lined up the selected islands"));
  } else {
    uvToast(T_("They are already lined up"));
  }
}

void App::uvToolkitBody(bool showHeader) {
  Document& d = engine.doc;
  const ui::Theme& th = ui::theme();
  const ImVec4 uvAccent = stepColor(GuidedStep::UVs);

  ImGui::PushID("##uvtk");
  if (showHeader) {
    ImGui::SetWindowFontScale(1.25f);
    ImGui::TextColored(ImVec4(0.50f + uvAccent.x * 0.50f, 0.50f + uvAccent.y * 0.50f, 0.50f + uvAccent.z * 0.50f, 1.f),
                       "%s", T_("2  UV Layout Studio"));
    ImGui::SetWindowFontScale(1.f);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", T_("Cut seams or unwrap the whole model in one go, flatten without stretch, line islands up with the handles in the UV editor, and pack them into the UV square."));
    ImGui::PopStyleColor();
    ImGui::Spacing();
  }

  if (!d.hasMesh()) {
    ImGui::TextDisabled("%s", T_("Open a model first (Step 1: Model) to inspect or lay out its UVs."));
    ImGui::PopID();
    return;
  }

  Mesh& m = d.mesh;
  const auto selFaces = d.selectedFaces();
  const auto selLoops = uvSelectedLoops();
  const bool hasSel = !selFaces.empty();
  const bool hasAnyUVSel = !selLoops.empty();
  const float marginUV = std::clamp(uvPackMarginPx / float(std::max(256, d.tileRes())), 0.f, 0.1f);
  const size_t overlaps = overlappingIslandCount();  // also updates uvCollapsed

  // Cached UV fill % & seam edge count (recomputed only when UVs or mesh undo version changes).
  static uint64_t s_metricsKey = ~0ull;
  static float s_coverage = 0.f;
  static size_t s_seamEdges = 0;
  static float s_layoutTexels = 0.f;
  const uint64_t mk = uv::uvHash(m) ^ (uint64_t(m.faceCount()) << 36) ^ (d.undo.version() << 1) ^ uint64_t(d.tileRes());
  if (mk != s_metricsKey) {
    s_metricsKey = mk;
    s_coverage = m.islandCount > 0 ? uv::coverage(m, 128) : 0.f;
    s_seamEdges = 0;
    for (uint8_t ef : m.edgeFlags) s_seamEdges += (ef & EdgeSeam) ? 1 : 0;
    s_layoutTexels = m.islandCount > 0 ? uv::texelDensity(m) * float(d.tileRes()) : 0.f;
  }

  // ---- Top Health, Scope & Overlay Card
  {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::themeColor(th.child, 0.92f));
    ImGui::BeginChild("##uv_health_card", ImVec2(0, 0),
                      ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_Borders);

    // Row 1: Island count, Seam count, and Active Scope badge
    ImGui::Text(T_("%u islands  ·  %zu seams"), m.islandCount, s_seamEdges);
    if (hasSel) {
      ImGui::SameLine();
      ImGui::TextColored(uvAccent, T_("·  %zu faces selected"), selFaces.size());
      ImGui::SameLine();
      if (ImGui::SmallButton(L_("Clear##uvsel"))) {
        runCommand("select_faces", {{"mode", "clear"}});
      }
      tkTip(T_("Clear the face selection, so the UV tools act on the whole model"));
    } else {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", T_("·  Target: Whole mesh"));
    }

    // Row 2: UV 0..1 Space Fill meter + Texel density readout
    {
      const float availW = ImGui::GetContentRegionAvail().x;
      const float barH = std::round(15.f * uiScale);
      char covBuf[96];
      if (s_layoutTexels > 0.5f)
        std::snprintf(covBuf, sizeof covBuf, T_("UV Fill %.0f%%  ·  %.0f px/unit"), s_coverage * 100.f, s_layoutTexels);
      else
        std::snprintf(covBuf, sizeof covBuf, T_("UV Fill %.0f%%"), s_coverage * 100.f);
      ImGui::PushStyleColor(ImGuiCol_PlotHistogram, App::mixColor(th.frame, uvAccent, 0.62f));
      ImGui::ProgressBar(std::clamp(s_coverage, 0.f, 1.f), ImVec2(availW, barH), covBuf);
      ImGui::PopStyleColor();
      tkTip(T_("How much of the UV square the islands cover, and how many texture pixels fall on one unit of the model, on average."));
    }

    // Row 3: Live Diagnostics (Overlaps & Zero-area faces) with instant 1-click fixes
    const ImVec4 okCol(0.46f, 0.82f, 0.52f, 1.f);
    const ImVec4 warnCol(1.0f, 0.72f, 0.30f, 1.f);
    if (m.islandCount == 0) {
      ImGui::TextColored(warnCol, "%s", T_("! The model has no UVs yet. Unwrap it below"));
    } else {
      if (overlaps > 0) {
        ImGui::TextColored(warnCol, F_("! %zu overlapping island(s)", overlaps).c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton(L_("Fix Overlaps"))) {
          cancelUVTransform();
          uvRunOnSelection("uv_fix_overlaps", {{"reproject", reprojectOnUVEdit}}, T_("Overlaps fixed"));
        }
        tkTip(T_("Separates overlapping islands into free space while keeping intentionally stacked mirror halves"));
      } else {
        ImGui::TextColored(okCol, "%s", T_("No overlaps"));
      }

      if (!uvCollapsed.empty()) {
        ImGui::SameLine(0, 12.f * uiScale);
        ImGui::TextColored(warnCol, F_("! %zu zero-area", uvCollapsed.size()).c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton(L_("Unwrap##zero"))) {
          cancelUVTransform();
          d.faceSelection.assign(m.faceCount(), 0);
          for (uint32_t f : uvCollapsed) d.faceSelection[f] = 1;
          d.updateSelectionFlags();
          uvRunOnSelection("uv_unwrap", {{"method", "smart"}, {"selection", true}, {"reproject", reprojectOnUVEdit}},
                           T_("Unwrapped zero-area faces"));
        }
        tkTip(T_("Selects and unwraps faces whose UVs collapsed to zero area so they can receive paint"));
      } else if (overlaps == 0) {
        ImGui::SameLine(0, 12.f * uiScale);
        ImGui::TextColored(okCol, "%s", T_("Every face has UVs"));
      }
    }

    // Row 4: Quick 1-click Viewport & UV Canvas diagnostic pills
    ImGui::Spacing();
    const bool checkerOn = engine.viewOptions.mode == ViewMode::UVChecker;
    if (ui::pillButton(L_("3D Checker"), checkerOn)) {
      if (checkerOn) {
        engine.viewOptions.mode = stepChangedView ? viewBeforeStep : ViewMode::Material;
        stepChangedView = false;
      } else {
        stepView(ViewMode::UVChecker);
      }
    }
    tkTip(T_("Preview a numbered UV checker grid on the 3D model to inspect texel scale and stretch"));
    ImGui::SameLine(0, 4.f * uiScale);
    if (ui::pillButton(L_("2D Stretch"), engine.uvOptions.distortion))
      engine.uvOptions.distortion = !engine.uvOptions.distortion;
    tkTip(T_("Colors the islands in the UV editor by how much they are stretched or squashed compared with the model"));
    ImGui::SameLine(0, 4.f * uiScale);
    const bool seamsShown = engine.viewOptions.seams;
    if (ui::pillButton(L_("Seams##pill"), seamsShown)) {
      engine.viewOptions.seams = !seamsShown;
      engine.uvOptions.seams = engine.viewOptions.seams;
    }
    tkTip(T_("Highlight UV seam edges on both the 3D model and 2D UV canvas"));
    ImGui::SameLine(0, 4.f * uiScale);
    if (ui::pillButton(L_("Tint##pill"), engine.viewOptions.islandTint))
      engine.viewOptions.islandTint = !engine.viewOptions.islandTint;
    tkTip(T_("Tint each UV island with a distinct color on the 3D model"));
    ImGui::SameLine(0, 4.f * uiScale);
    if (ui::pillButton(L_("Handles##pill"), uvShowGizmo)) uvShowGizmo = !uvShowGizmo;
    tkTip(T_("Handles round the selected islands in the UV editor, to move, scale and turn them"));

    ImGui::EndChild();
    ImGui::PopStyleColor();
  }

  const float sp = ImGui::GetStyle().ItemSpacing.x;
  auto colW = [&](int cols) {
    return std::max(24.f, std::floor((ImGui::GetContentRegionAvail().x - sp * float(cols - 1)) / float(cols)));
  };

  // =========================================================================
  // 1. CUT & SEAMS
  // =========================================================================
  if (ui::sectionHeader(L_("1. Cut & Seams"), true)) {
    // 3D UV Tool switchers right where seam editing lives
    const float w3 = colW(3);
    if (ui::pillButton(L_("Select Tool"), tool == ViewportTool::SelectFaces, ImVec2(w3, 0)))
      selectTool(ViewportTool::SelectFaces);
    tkTip(T_("Click or drag on the 3D model to select islands or faces (Shift add, Ctrl remove)"), keyLabel("tool.select"));
    ImGui::SameLine();
    if (ui::pillButton(L_("Seams Brush"), tool == ViewportTool::Seams, ImVec2(w3, 0))) {
      selectTool(ViewportTool::Seams);
      engine.viewOptions.seams = true;
    }
    tkTip(T_("Drag along 3D edges to cut UV seams (Ctrl+drag clears seams, Shift+click connects shortest path)"), keyLabel("tool.seams"));
    ImGui::SameLine();
    if (ui::pillButton(L_("Island Brush"), tool == ViewportTool::Island, ImVec2(w3, 0)))
      selectTool(ViewportTool::Island);
    tkTip(T_("Paint over a region in 3D and press Enter to cut, unwrap, orient, and place it as one clean UV island"), keyLabel("tool.island"));

    const bool canLive = m.faceCount() <= 60000;
    ImGui::BeginDisabled(!canLive);
    if (ImGui::Checkbox(L_("Live Unwrap when cutting seams"), &uvLiveUnwrap) && uvLiveUnwrap) {
      engine.viewOptions.seams = true;
      triggerLiveUnwrap();
    }
    ImGui::EndDisabled();
    tkTip(canLive ? T_("Unwraps again each time you mark or clear a seam on the model")
                  : T_("Off on models with more than 60,000 faces, so marking seams stays quick"));

    // Cut Selection to Island (1-click Island maker!)
    ImGui::BeginDisabled(!hasSel);
    if (ImGui::Button(L_("Cut Selection into UV Island"), ImVec2(-FLT_MIN, 0))) uvCutSelectionToIsland();
    ImGui::EndDisabled();
    tkTip(T_("Marks seams around the selected faces, clears the seams inside them, unwraps them, stands the island upright and puts it in free space"));

    // Mark Seams by Angle (inline slider + button)
    const float btnW = std::round(76.f * uiScale);
    ImGui::SetNextItemWidth(std::max(60.f, ImGui::GetContentRegionAvail().x - btnW - sp));
    ImGui::SliderFloat("##seam_ang", &uvSeamAngle, 15.f, 120.f, T_("Sharpness %.0f°"));
    ui::drawSliderFill((uvSeamAngle - 15.f) / (120.f - 15.f));
    tkTip(T_("Edges where the surface bends more than this angle become seams"));
    ImGui::SameLine();
    if (ImGui::Button(L_("By Angle"), ImVec2(btnW, 0))) {
      cancelUVTransform();
      engine.viewOptions.seams = true;
      if (uvRunOnSelection("uv_seams", {{"mode", "by_angle"}, {"angle", uvSeamAngle}}, T_("Marked seams on sharp edges")) &&
          uvLiveUnwrap)
        triggerLiveUnwrap();
    }
    tkTip(T_("Mark edges sharper than the angle threshold as UV seams"));

    const float w2 = colW(2);
    if (ImGui::Button(L_("Seams from Islands"), ImVec2(w2, 0))) {
      cancelUVTransform();
      engine.viewOptions.seams = true;
      uvRunOnSelection("uv_seams", {{"mode", "from_islands"}}, T_("Marked seams along current UV island borders"));
    }
    tkTip(T_("Sync 3D seam edges to match the borders of existing UV islands"));
    ImGui::SameLine();
    if (ImGui::Button(L_("Clear All Seams"), ImVec2(w2, 0))) {
      cancelUVTransform();
      uvRunOnSelection("uv_seams", {{"mode", "clear"}}, T_("Cleared all UV seams"));
    }
    tkTip(T_("Remove all seam markers from the mesh"));
  }

  // =========================================================================
  // 2. UNWRAP & FLATTEN
  // =========================================================================
  if (ui::sectionHeader(hasSel ? L_("2. Unwrap & Flatten (Selection)###sec_unwrap")
                               : L_("2. Unwrap & Flatten (Whole Mesh)###sec_unwrap"),
                        true)) {
    const float w2 = colW(2);
    if (accentButton(L_("Unwrap Along Seams"), ImVec2(w2, ImGui::GetFrameHeight() * 1.18f), uvAccent)) {
      cancelUVTransform();
      uvRunOnSelection("uv_unwrap",
                       {{"method", "lscm"}, {"selection", hasSel}, {"margin", marginUV}, {"reproject", reprojectOnUVEdit}},
                       hasSel ? T_("Unwrapped selected faces along seams") : T_("Unwrapped along the seams"));
    }
    tkTip(T_("Flattens each piece between the seams, keeping its shapes. Best for characters, cloth and other organic models."));

    ImGui::SameLine();
    if (accentButton(L_("Auto Unwrap Parts"), ImVec2(w2, ImGui::GetFrameHeight() * 1.18f), uvAccent)) {
      cancelUVTransform();
      if (hasSel) {
        makeIslandFromSelection();
      } else {
        // Query mesh_parts (Face Sets / Material Slots / Semantic Regions / Disconnected Pieces) and unwrap each cleanly!
        json partsArg = json::array();
        try {
          json mp = engine.execute("mesh_parts", json::object());
          const auto& plist = mp.value("parts", json::array());
          for (const char* kind : {"group", "slot", "region", "piece"}) {
            json found = json::array();
            for (const auto& p : plist)
              if (p.value("kind", "") == kind && found.size() < 15) found.push_back(p.at("id"));
            if (found.size() >= 2 || (std::string(kind) == "region" && !found.empty())) {
              partsArg = std::move(found);
              break;
            }
          }
        } catch (...) {
        }
        if (partsArg.size() < 16) partsArg.push_back("all");
        if (uvRunOnSelection("uv_island_per_part",
                             {{"parts", partsArg}, {"pack", true}, {"margin", marginUV}, {"reproject", reprojectOnUVEdit}})) {
          engine.viewOptions.seams = true;
          uvToast(F_("Auto-unwrapped into %u clean islands", m.islandCount));
        }
      }
    }
    tkTip(T_("Unwraps the whole model in one go: splits it into parts (face sets, material slots or connected pieces), "
             "cuts closed tubes open along their back, flattens each part with as little stretch as it can, and packs them all "
             "at the same texel density."));

    // Smart Angle Project row
    const float smartBtnW = std::round(118.f * uiScale);
    if (ImGui::Button(L_("Smart Project"), ImVec2(smartBtnW, 0))) {
      cancelUVTransform();
      uvRunOnSelection("uv_unwrap",
                       {{"method", "smart"},
                        {"angle", uvSmartAngle},
                        {"selection", hasSel},
                        {"margin", marginUV},
                        {"reproject", reprojectOnUVEdit}},
                       T_("Smart Project done"));
    }
    tkTip(T_("Splits the model where the surface bends more than the angle, and lays each piece flat. Good for hard-surface props."));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::SliderFloat("##smart_ang", &uvSmartAngle, 15.f, 89.f, T_("Angle %.0f°"));
    ui::drawSliderFill((uvSmartAngle - 15.f) / (89.f - 15.f));
    tkTip(T_("Where Smart Project splits: a lower angle makes more, smaller pieces; a higher one keeps bigger pieces together"));

    // Geometric Projections (Box / Cylinder / Sphere / From View)
    const float w4 = colW(4);
    const struct {
      const char* label;
      const char* method;
      const char* tip;
    } kProjs[4] = {
        {N_("Box"), "box", N_("Projects from the six sides of a box, then packs into the UV square")},
        {N_("Cylinder"), "cylinder", N_("Unrolls cylindrical limbs, pipes, or barrels around their longest axis")},
        {N_("Sphere"), "sphere", N_("Latitude/longitude unwrap around the vertical axis")},
        {N_("From View"), "planar", N_("Projects faces flat from the current 3D camera direction")},
    };
    for (int i = 0; i < 4; ++i) {
      if (i) ImGui::SameLine();
      if (ImGui::Button(L_(kProjs[i].label), ImVec2(w4, 0))) {
        cancelUVTransform();
        uvRunOnSelection("uv_unwrap",
                         {{"method", kProjs[i].method},
                          {"selection", hasSel},
                          {"margin", marginUV},
                          {"reproject", reprojectOnUVEdit}},
                         F_("Projected (%s)", T_(kProjs[i].label)).c_str());
      }
      tkTip(T_(kProjs[i].tip));
    }

    // Refine Distortion: Relax Stretch & Straighten Quads
    if (ImGui::Button(L_("Relax Stretch"), ImVec2(w2, 0))) {
      cancelUVTransform();
      uint64_t v0 = d.undo.version();
      if (uvRunOnSelection("uv_relax", {{"selection", hasSel}, {"reproject", reprojectOnUVEdit}}))
        uvToast(d.undo.version() != v0 ? T_("Relaxed island distortion while keeping positions")
                                       : T_("Already relaxed: there is almost no stretch"));
    }
    tkTip(T_("Flattens each island again to remove stretch, keeping where it is, its angle and its size"));

    ImGui::SameLine();
    if (ImGui::Button(L_("Straighten Quads"), ImVec2(w2, 0))) {
      cancelUVTransform();
      try {
        json r = engine.execute("uv_rectify", {{"selection", hasSel}, {"reproject", reprojectOnUVEdit}});
        int rect = r.value("rectified", 0);
        uvToast(rect > 0 ? F_("Straightened %d quad-strip island(s) into clean grids", rect)
                         : std::string(T_("No pure quad-grid islands found in target")));
      } catch (std::exception& e) {
        uvToast(e.what());
      }
    }
    tkTip(T_("Turns strips and grids of four-sided faces (belts, trims, pipes, straps) into straight, even rectangles"));
  }

  // =========================================================================
  // 3. ORIENT, ALIGN & SYMMETRY
  // =========================================================================
  if (ui::sectionHeader(L_("3. Orient, Align & Pins"), true)) {
    auto applyLoopEdit = [&](const char* undoLabel, const std::function<void(Mesh&, const std::vector<uint32_t>&, vec2)>& fn) {
      cancelUVTransform();
      bool pinned = false;
      auto tl = unpinnedLinkedLoops(*this, selLoops, &pinned);
      if (tl.empty()) {
        uvToast(pinned ? T_("Pinned islands stay in place (Alt+P unpins)") : T_("Select UV islands or vertices first"));
        return;
      }
      Mesh work = m;
      fn(work, tl, uv::boundsOfLoops(m, selLoops).center());
      d.applyUVs(work.loopUV, reprojectOnUVEdit, undoLabel);
    };

    // Quick Rotate & Flip strip (5 compact buttons)
    ImGui::BeginDisabled(!hasAnyUVSel);
    const float w5 = colW(5);
    if (ImGui::Button(L_("Left 90°"), ImVec2(w5, 0)))
      applyLoopEdit("Rotate UVs", [](Mesh& w, const auto& l, vec2 p) { uv::rotate(w, l, 1.57079632679f, p); });
    tkTip(T_("Rotate selected UVs 90° counter-clockwise"));
    ImGui::SameLine();
    if (ImGui::Button(L_("Right 90°"), ImVec2(w5, 0)))
      applyLoopEdit("Rotate UVs", [](Mesh& w, const auto& l, vec2 p) { uv::rotate(w, l, -1.57079632679f, p); });
    tkTip(T_("Rotate selected UVs 90° clockwise"));
    ImGui::SameLine();
    if (ImGui::Button("180°##rot180", ImVec2(w5, 0)))
      applyLoopEdit("Rotate UVs", [](Mesh& w, const auto& l, vec2 p) { uv::rotate(w, l, 3.14159265359f, p); });
    tkTip(T_("Rotate selected UVs 180°"));
    ImGui::SameLine();
    if (ImGui::Button(L_("Flip U"), ImVec2(w5, 0)))
      applyLoopEdit("Flip UVs", [](Mesh& w, const auto& l, vec2) { uv::flip(w, l, true); });
    tkTip(T_("Mirror selected UVs horizontally"));
    ImGui::SameLine();
    if (ImGui::Button(L_("Flip V"), ImVec2(w5, 0)))
      applyLoopEdit("Flip UVs", [](Mesh& w, const auto& l, vec2) { uv::flip(w, l, false); });
    tkTip(T_("Mirror selected UVs vertically"));
    ImGui::EndDisabled();

    // Auto-Orient (acts on selection or whole mesh!) + Stitch/Weld
    const float w3 = colW(3);
    if (ImGui::Button(L_("Orient Upright"), ImVec2(w3, 0))) {
      cancelUVTransform();
      uvRunOnSelection("uv_orient", {{"mode", "upright"}, {"selection", hasSel}, {"reproject", reprojectOnUVEdit}},
                       T_("Stood the islands upright"));
    }
    tkTip(T_("Turns each island so the model's up points up in the texture"));
    ImGui::SameLine();
    if (ImGui::Button(L_("Longest Axis"), ImVec2(w3, 0))) {
      cancelUVTransform();
      uvRunOnSelection("uv_orient", {{"mode", "longest_axis"}, {"selection", hasSel}, {"reproject", reprojectOnUVEdit}},
                       T_("Aligned islands along their longest axis"));
    }
    tkTip(T_("Turns each island so its longest side lies across"));
    ImGui::SameLine();
    ImGui::BeginDisabled(!hasAnyUVSel);
    if (ImGui::Button(L_("Stitch / Weld"), ImVec2(w3, 0)))
      applyLoopEdit("Weld UVs", [](Mesh& w, const auto& l, vec2) { uv::weld(w, l); });
    ImGui::EndDisabled();
    tkTip(T_("Joins the selected UV points that are the same point on the model, across a seam"));

    // Multi-Island Align & Distribute (2 clean 4-column rows)
    ImGui::BeginDisabled(!hasAnyUVSel);
    const float w4 = colW(4);
    if (ImGui::Button(L_("Left##aln"), ImVec2(w4, 0))) uvAlignIslands(0);
    tkTip(T_("Lines up the left edges of the selected islands. With one island, moves it to the left edge of the UV square."));
    ImGui::SameLine();
    if (ImGui::Button(L_("Center U##aln"), ImVec2(w4, 0))) uvAlignIslands(1);
    tkTip(T_("Lines up the centers of the selected islands across. With one island, centers it across the UV square."));
    ImGui::SameLine();
    if (ImGui::Button(L_("Right##aln"), ImVec2(w4, 0))) uvAlignIslands(2);
    tkTip(T_("Lines up the right edges of the selected islands. With one island, moves it to the right edge of the UV square."));
    ImGui::SameLine();
    if (ImGui::Button(L_("Space Out U"), ImVec2(w4, 0))) uvAlignIslands(6);
    tkTip(T_("Spaces three or more selected islands evenly from left to right"));

    if (ImGui::Button(L_("Top##aln"), ImVec2(w4, 0))) uvAlignIslands(5);
    tkTip(T_("Lines up the top edges of the selected islands. With one island, moves it to the top of the UV square."));
    ImGui::SameLine();
    if (ImGui::Button(L_("Center V##aln"), ImVec2(w4, 0))) uvAlignIslands(4);
    tkTip(T_("Lines up the centers of the selected islands up and down. With one island, centers it up and down in the UV square."));
    ImGui::SameLine();
    if (ImGui::Button(L_("Bottom##aln"), ImVec2(w4, 0))) uvAlignIslands(3);
    tkTip(T_("Lines up the bottom edges of the selected islands. With one island, moves it to the bottom of the UV square."));
    ImGui::SameLine();
    if (ImGui::Button(L_("Space Out V"), ImVec2(w4, 0))) uvAlignIslands(7);
    tkTip(T_("Spaces three or more selected islands evenly from top to bottom"));
    ImGui::EndDisabled();

    // Pins & Mirror Symmetry
    ImGui::BeginDisabled(!hasAnyUVSel);
    if (ImGui::Button(L_("Pin##uvtk"), ImVec2(w4, 0))) uvPinSelection(true);
    tkTip(T_("Lock selected islands in place so Unwrap and Pack arrange everything else around them (P)"));
    ImGui::SameLine();
    if (ImGui::Button(L_("Unpin##uvtk"), ImVec2(w4, 0))) uvPinSelection(false);
    tkTip(T_("Unlock selected pinned islands (Alt+P)"));
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button(L_("Mirror X"), ImVec2(w4, 0))) {
      cancelUVTransform();
      json r;
      if (runCommand("uv_mirror", {{"axes", {"x"}}, {"selection", hasSel}, {"reproject", reprojectOnUVEdit}}, &r)) {
        int n = r.value("mirrored_faces", 0);
        uvToast(n ? F_("Stacked %d mirrored -X faces onto +X UVs", n)
                  : std::string(T_("The model has no matching left and right halves")));
      }
    }
    tkTip(T_("Lays the UVs of the model's left half on top of the right half's, so both halves share the same texture and paint"));
    ImGui::SameLine();
    ImGui::BeginDisabled(!hasSel);
    if (ImGui::Button(L_("Other Half"), ImVec2(w4, 0))) selectOtherHalf();
    ImGui::EndDisabled();
    tkTip(T_("Adds the matching faces on the other side of the model to the selection"));
  }

  // =========================================================================
  // 4. PACK & TEXEL DENSITY
  // =========================================================================
  if (ui::sectionHeader(L_("4. Pack & Texel Density"), true)) {
    ui::propSliderFloat(L_("Island Padding"), &uvPackMarginPx, 0.f, 64.f, T_("%.0f px"));
    tkTip(T_("The gap between packed islands, in pixels of the current texture, so paint on one doesn't bleed onto the next"));

    // Packing options pills
    if (ui::pillButton(L_("Rotate to Fit"), uvPackRotate)) uvPackRotate = !uvPackRotate;
    tkTip(T_("Lets packing turn islands, so they cover more of the UV square"));
    ImGui::SameLine(0, 4.f * uiScale);
    if (ui::pillButton(L_("Equalize Density"), uvPackEqualize)) uvPackEqualize = !uvPackEqualize;
    tkTip(T_("Scale every island proportionally to its 3D surface area so texel resolution is uniform everywhere"));
    ImGui::SameLine(0, 4.f * uiScale);
    if (ui::pillButton(L_("Outline Nest"), uvPackOutline)) uvPackOutline = !uvPackOutline;
    tkTip(T_("Packs by each island's real outline, so small islands fit into the gaps of bigger ones"));

    if (accentButton(hasSel ? L_("Pack Selected Islands###pack_main") : L_("Pack UV Layout###pack_main"),
                     ImVec2(-FLT_MIN, ImGui::GetFrameHeight() * 1.25f), uvAccent)) {
      cancelUVTransform();
      json args = {{"margin", marginUV},
                   {"rotate", uvPackRotate},
                   {"normalize_density", uvPackEqualize},
                   {"quality", uvPackOutline ? "tight" : "fast"},
                   {"reproject", reprojectOnUVEdit}};
      if (hasSel) args["faces"] = selFaces;
      if (uvRunOnSelection("uv_pack", args))
        uvToast(hasSel ? T_("Packed selected islands")
                       : (uv::pinnedFaceCount(m) ? T_("Packed around pinned islands") : T_("Packed UV layout into 0-1")));
    }
    tkTip(T_("Packs islands into the 0-1 square using the padding, rotation, density, and nesting options above"));

    if (hasSel) {
      const float w2 = colW(2);
      if (ImGui::Button(L_("Place in Free Space"), ImVec2(w2, 0))) {
        cancelUVTransform();
        uvRunOnSelection("uv_pack", {{"faces", selFaces}, {"free_space", true}, {"margin", marginUV}, {"reproject", reprojectOnUVEdit}},
                         T_("Moved selected islands into free UV space"));
      }
      tkTip(T_("Moves only the selected islands into unused 0-1 space without disturbing other islands"));
      ImGui::SameLine();
      if (ImGui::Button(L_("New Texture Set..."), ImVec2(w2, 0))) openNewTextureSet();
      tkTip(T_("Give the selected faces their own dedicated texture space / material slot (e.g. Head vs Body)"));
    }

    // Quick Texel Density presets
    ImGui::Spacing();
    ImGui::TextDisabled("%s", T_("Texel Density"));
    const float w4 = colW(4);
    const struct {
      const char* label;
      const char* mode;
      const char* tip;
    } kDens[3] = {
        {N_("Match"), "layout", N_("Scales the islands to the texel density most of the layout already has")},
        {N_("Fit 0-1"), "fit", N_("Scales the islands so the whole model fills the UV square")},
        {N_("1:1 View"), "screen", N_("Scales the islands to about one texel per screen pixel, with the model filling a 1080p view")},
    };
    for (int i = 0; i < 3; ++i) {
      if (i) ImGui::SameLine();
      if (ImGui::Button(L_(kDens[i].label), ImVec2(w4, 0))) {
        cancelUVTransform();
        uvRunOnSelection("uv_density", {{"set", kDens[i].mode}, {"selection", hasSel}, {"reproject", reprojectOnUVEdit}},
                         T_("Texel density updated"));
      }
      tkTip(T_(kDens[i].tip));
    }
    ImGui::SameLine();
    if (ImGui::Button(L_("Inspector..."), ImVec2(w4, 0))) showDensity = true;
    tkTip(T_("Opens Texel density, to measure it and to set your own pixels per meter"));

    ImGui::Spacing();
    ImGui::Checkbox(L_("Reproject existing paint when UVs change"), &reprojectOnUVEdit);
    tkTip(T_("Automatically transfers painted layers onto the new UV coordinates so you can adjust UVs even after painting"));
  }

  ImGui::PopID();
}

void App::drawUVToolkit() {
  if (!beginPanel(L_("UV Toolkit"))) {
    endPanel();
    return;
  }
  uvToolkitBody(false);
  endPanel();
}

}  // namespace patina
