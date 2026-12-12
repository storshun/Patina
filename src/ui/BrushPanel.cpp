// (1.2.25) The Brush / Properties panel: every setting that changes how the brush paints, in one clean two-column
// studio inspector (left-aligned labels that never clip off the right edge, right-aligned full-width sliders with
// progress fills, and refined card previews for the brush tip and active paint material).
#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "core/Paths.h"
#include "ui/App.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace patina {

static ImTextureID texId(GLuint t) { return (ImTextureID)(intptr_t)t; }
static void helpMarker(const char* text) {
  ImGui::SameLine();
  ImGui::TextDisabled("(?)");
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", text);
}

// ---- Keep the stroke inside: the choices, their names and keys

const char* App::strokeLimitLabel(StrokeLimit l) {
  switch (l) {
    case StrokeLimit::Connected: return N_("Connected part");
    case StrokeLimit::Island: return N_("UV island");
    case StrokeLimit::TextureSet: return N_("Texture set");
    case StrokeLimit::FaceSet: return N_("Face set");
    default: return N_("Nothing (anywhere)");
  }
}

const char* App::strokeLimitKey(StrokeLimit l) {
  switch (l) {
    case StrokeLimit::Connected: return "brush.lock_topology";
    case StrokeLimit::Island: return "brush.lock_island";
    case StrokeLimit::TextureSet: return "brush.lock_set";
    default: return nullptr;
  }
}

std::vector<StrokeLimit> App::strokeLimitsShown(const Mesh& m) const {
  std::vector<StrokeLimit> v = {StrokeLimit::None, StrokeLimit::Connected, StrokeLimit::Island};
  const StrokeLimit cur = engine.painter.limit;
  if ((engine.features.on("texture_set_tools") && (m.tiles.active() || m.materialNames.size() > 1)) || cur == StrokeLimit::TextureSet)
    v.push_back(StrokeLimit::TextureSet);
  if ((engine.features.on("face_sets") && !engine.doc.faceSets.empty()) || cur == StrokeLimit::FaceSet)
    v.push_back(StrokeLimit::FaceSet);
  return v;
}

void App::toggleStrokeLimit(StrokeLimit l) {
  StrokeLimit& cur = engine.painter.limit;
  cur = cur == l ? StrokeLimit::None : l;
  if (cur == StrokeLimit::None) setStatus(T_("Strokes paint anywhere"));
  else setStatus(F_("Strokes stay inside the %s they start on", T_(strokeLimitLabel(cur))));
}

// ---- the panel

void App::drawProperties() {
  beginPanel(L_("Properties"));
  Painter& P = engine.painter;
  BrushPreset& b = P.brush;
  const ui::Theme& th = ui::theme();

  auto section = [&](const char* label, const char* key, bool open) {
    bool shown = ui::sectionHeader(label, open);
    if (key) {
      ImVec2 ra = ImGui::GetItemRectMin(), rb = ImGui::GetItemRectMax();
      engine.uiRects[key] = {ra.x, ra.y, rb.x - ra.x, rb.y - ra.y};
    }
    return shown;
  };
  auto rect = [&](const char* key) {
    ImVec2 a = ImGui::GetItemRectMin(), c = ImGui::GetItemRectMax();
    engine.uiRects[key] = {a.x, a.y, c.x - a.x, c.y - a.y};
  };

  // ---- Brush: the preset and its tip
  if (section(L_("Brush"), "props.brush_header", true)) {
    if (engine.features.on("tool_brushes")) {
      static const char* kSlotTools[] = {N_("Paint"), N_("Erase"), N_("Blur"), N_("Clone"), N_("Smudge")};
      ImGui::TextColored(th.accentLight, "%s",
                         F_("The %s tool's brush", T_(kSlotTools[std::clamp(engine.brushSlot, 0, 4)])).c_str());
      ImGui::SetItemTooltip("%s", T_("Each brush tool keeps its own brush (Preferences > Features > A brush for each tool)"));
    }

    // Brush tip card: dark recessed swatch box + Tip shape & Seed alongside
    const float cardS = std::round(58.f * uiScale);
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, p0 + ImVec2(cardS, cardS), IM_COL32(12, 14, 18, 235), ImGui::GetStyle().FrameRounding);
    GLuint prev = engine.brushes.previewTexture(b);
    ImGui::Image(texId(prev), ImVec2(cardS, cardS));
    dl->AddRect(p0, p0 + ImVec2(cardS, cardS), ui::themeColor(th.border, 0.85f), ImGui::GetStyle().FrameRounding);
    if (!prev && !b.alpha.image.empty()) ui::loadingSpinner(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());

    ImGui::SameLine(0, 8.f * uiScale);
    ImGui::BeginGroup();
    std::string presetDisp = !b.name.empty() ? b.name : (engine.selectedBrushId.empty() ? std::string(T_("Custom")) : engine.selectedBrushId);
    ImGui::Text("%s", presetDisp.c_str());
    auto shapes = engine.brushes.shapes();
    int si = (int)(std::find(shapes.begin(), shapes.end(), b.alpha.shape) - shapes.begin());
    ImGui::SetNextItemWidth(std::max(80.f, ImGui::GetContentRegionAvail().x - 76.f * uiScale));
    if (ImGui::BeginCombo("##tipshape", b.alpha.image.empty() ? b.alpha.shape.c_str() : T_("image"))) {
      for (int i = 0; i < (int)shapes.size(); ++i)
        if (ImGui::Selectable(shapes[i].c_str(), i == si)) b.alpha.shape = shapes[i], b.alpha.image.clear();
      ImGui::EndCombo();
    }
    ImGui::SetItemTooltip("%s", T_("Brush tip shape"));
    ImGui::SameLine();
    if (ImGui::Button(L_("Image..."))) openFileDialog(DialogPurpose::BrushImage);
    ImGui::SetItemTooltip("%s", T_("Load a custom image as the brush tip"));
    ImGui::EndGroup();

    // Integrated Quick Brush Preset Strip (unifies brush picking + brush settings into one Brush Studio;
    // omitted only in Guided Paint where the full Brushes panel already sits directly above this tab).
    if (!guidedOn()) {
      ImGui::PushID("##studio_presets");
      // Collect distinct preset categories
      std::vector<std::string> cats;
      for (const auto& pr : engine.brushes.presets())
        if (!pr.category.empty() && std::find(cats.begin(), cats.end(), pr.category) == cats.end())
          cats.push_back(pr.category);
      if (!quickBrushCat.empty() && std::find(cats.begin(), cats.end(), quickBrushCat) == cats.end())
        quickBrushCat.clear();

      // Compact category filter row + Expand All toggle + Import button
      static bool s_expandAllPresets = false;
      int matchCount = 0;
      for (const auto& pr : engine.brushes.presets())
        if (quickBrushCat.empty() || pr.category == quickBrushCat) ++matchCount;

      const float impW = ImGui::CalcTextSize("+").x + ImGui::GetStyle().FramePadding.x * 2.2f;
      const std::string moreLbl = s_expandAllPresets ? std::string(T_("Less")) : F_("All (%d)", matchCount);
      const float moreW = ImGui::CalcTextSize(moreLbl.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.2f;
      const float spItem = ImGui::GetStyle().ItemSpacing.x;
      ImGui::SetNextItemWidth(std::max(68.f, ImGui::GetContentRegionAvail().x - moreW - impW - spItem * 2.f));
      const std::string catLabel = quickBrushCat.empty() ? std::string(T_("All presets")) : quickBrushCat;
      if (ImGui::BeginCombo("##qcat", catLabel.c_str())) {
        if (ImGui::Selectable(L_("All presets"), quickBrushCat.empty())) quickBrushCat.clear();
        for (const auto& c : cats)
          if (ImGui::Selectable(c.c_str(), quickBrushCat == c)) quickBrushCat = c;
        ImGui::EndCombo();
      }
      ImGui::SetItemTooltip("%s", T_("Filter brush presets by category right inside the Brush Studio"));
      ImGui::SameLine();
      if (ui::pillButton((moreLbl + "###qexpand").c_str(), s_expandAllPresets, ImVec2(moreW, 0)))
        s_expandAllPresets = !s_expandAllPresets;
      ImGui::SetItemTooltip("%s", T_("Show all matching brush presets inline, or compact to 2 quick-pick rows"));
      ImGui::SameLine();
      if (ImGui::Button("+##impbrush", ImVec2(impW, 0))) openFileDialog(DialogPurpose::ImportBrushes);
      ImGui::SetItemTooltip("%s", T_("Import custom brush tip images or Photoshop .abr brush packs"));

      // Inline visual stroke-preview preset grid (never traps outer mouse-wheel scrolling!)
      ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::themeColor(th.child, 0.85f));
      ImGui::BeginChild("##qgrid", ImVec2(0, 0),
                        ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding,
                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
      const float pCell = std::round(38.f * uiScale);
      const float pPad = 2.f * uiScale;
      const float pTileW = pCell + pPad * 2.f;
      const float spX = std::round(4.f * uiScale);
      const int pCols = std::max(1, int((ImGui::GetContentRegionAvail().x + spX) / (pTileW + spX)));
      const int maxShown = s_expandAllPresets ? 9999 : pCols * 2;
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(pPad, pPad));
      ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spX, spX));
      int idx = 0;
      for (const auto& pr : engine.brushes.presets()) {
        if (!quickBrushCat.empty() && pr.category != quickBrushCat) continue;
        if (idx >= maxShown) break;
        if (idx % pCols) ImGui::SameLine();
        ImGui::PushID(pr.id.c_str());
        const bool isSel = engine.selectedBrushId == pr.id;
        const bool vis = ImGui::IsRectVisible(ImVec2(pTileW, pTileW));
        const GLuint pTex = vis ? engine.brushes.previewTexture(pr) : 0;
        ImGui::PushStyleColor(ImGuiCol_Button, isSel ? ui::themeColor(th.accentDim) : ui::themeColor(th.frame, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, th.frameHovered);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, th.frameActive);
        const bool picked = pTex ? ImGui::ImageButton("##qp", texId(pTex), ImVec2(pCell, pCell))
                                 : ImGui::Button("##qp", ImVec2(pTileW, pTileW));
        ImGui::PopStyleColor(3);
        if (picked) engine.selectBrush(pr.id);
        {
          ImVec2 qa = ImGui::GetItemRectMin(), qb = ImGui::GetItemRectMax();
          ImGui::GetWindowDrawList()->AddRect(qa, qb,
                                              isSel ? ui::themeColor(th.accent) : ui::themeColor(th.border, 0.7f),
                                              ImGui::GetStyle().FrameRounding, 0, isSel ? 1.8f : 1.f);
          if (!pTex && vis) ui::loadingSpinner(qa, qb);
        }
        if (ImGui::IsItemHovered())
          ImGui::SetTooltip("%s  (%s · %.0f px)", pr.name.c_str(), pr.category.c_str(), pr.size);
        ImGui::PopID();
        ++idx;
      }
      ImGui::PopStyleVar(2);
      ImGui::EndChild();
      ImGui::PopStyleColor();
      ImGui::PopID();
    }

    ui::propDragFloat(L_("Seed"), &b.alpha.seed, 0.1f, 0.f, 100.f, "%.1f");
    ui::propSliderFloat(L_("Roundness"), &b.roundness, 0.05f, 1.f, "%.2f");
    ImGui::SetItemTooltip("%s", T_("1 is the tip's own shape; lower squashes it flat"));

    static std::string newId;
    const float saveBtnW = ImGui::CalcTextSize(T_("Save preset")).x + ImGui::GetStyle().FramePadding.x * 2.f + 4.f;
    ImGui::SetNextItemWidth(std::max(80.f, ImGui::GetContentRegionAvail().x - saveBtnW - ImGui::GetStyle().ItemSpacing.x));
    ImGui::InputTextWithHint("##presetid", T_("Save as new preset..."), &newId);
    ImGui::SameLine();
    if (ImGui::Button(L_("Save preset")) && !newId.empty()) {
      BrushPreset p = b;
      p.id = "user_" + paths::sanitizeFileName(newId);
      p.name = newId;
      p.category = "User";
      std::string err;
      if (engine.brushes.saveUserPreset(p, &err)) setStatus(F_("Saved brush preset %s", newId.c_str())), newId.clear();
      else setStatus(err);
    }
    ImGui::SetItemTooltip("%s", T_("Keeps every setting in this panel's brush sections as a preset of your own"));
  }

  // ---- Size and strength
  if (section(L_("Size and strength"), "props.strength_header", true)) {
    ui::propSliderFloat(L_("Size"), &b.size, 1.f, 1000.f, T_("%.0f px"), ImGuiSliderFlags_Logarithmic);
    rect("props.size");
    ImGui::SetItemTooltip("%s", T_("The brush's width on screen, in pixels. In the view: Ctrl+wheel or [ and ];\n"
                                   "Ctrl+right-drag sets size (sideways) and hardness (up and down)."));
    ui::propSliderFloat(L_("Hardness"), &b.hardness, 0.f, 1.f, "%.2f");
    rect("props.hardness");
    ImGui::SetItemTooltip("%s", T_("How much of the brush paints at full strength before its edge fades:\n"
                                   "1 is a crisp edge, 0 is soft all the way."));
    ui::propSliderFloat(L_("Opacity"), &b.opacity, 0.f, 1.f, "%.2f");
    ImGui::SetItemTooltip("%s", T_("The most one stroke can cover, however many times it goes over a spot"));
    ui::propSliderFloat(L_("Flow"), &b.flow, 0.01f, 1.f, "%.2f");
    ImGui::SetItemTooltip("%s", T_("How much paint the brush lays down each time it touches a spot: with low flow\n"
                                   "the paint builds up where the stroke goes over itself"));
    ui::propSliderFloat(L_("Spacing"), &b.spacing, 0.01f, 3.f, "%.2f", ImGuiSliderFlags_Logarithmic);
    ImGui::SetItemTooltip("%s", T_("How far apart the brush's prints are along a stroke, in brush widths:\n"
                                   "small gives a smooth line, large a row of separate prints"));
    if (tool == ViewportTool::Blur) ui::propSliderFloat(L_("Blur radius"), &P.blurRadius, 1.f, 32.f, T_("%.0f texels"));
    if (tool == ViewportTool::Blur || tool == ViewportTool::Smudge) {
      ImGui::Checkbox(L_("Across UV seams"), &P.seamAware);
      helpMarker(T_("Blur and smudge carry on over UV seams onto the matching side of the neighboring island"));
    }
    if (tool == ViewportTool::Clone) {
      ImGui::Checkbox(L_("Aligned clone"), &P.cloneAligned);
      ImGui::SetItemTooltip("%s", T_("Aligned: the source keeps its offset across strokes.\nOff: every stroke starts sampling at the source point."));
      if (P.hasCloneSource)
        ImGui::TextDisabled(T_("Source UV %.3f, %.3f (Ctrl+click to move)"), P.cloneSourceUV.x, P.cloneSourceUV.y);
      else
        ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "%s", T_("Ctrl+click on the model or UV view to set the source"));
    }
  }

  // ---- Material: what the brush paints with
  if (section(L_("Material"), "props.material_header", true)) {
    MaterialRef& m = P.material;
    auto* e = m.id.empty() ? nullptr : engine.materials.find(m.id);
    if (e) {
      GLuint mth = engine.materials.thumbnail(*e, engine.env, false);
      if (mth && std::abs(m.rotationDeg) > 0.05f && e->def.type != MaterialType::Flat) {
        char key[160];
        std::snprintf(key, sizeof key, "%s|%.1f|%d|%u", e->def.id.c_str(), m.rotationDeg, e->gpu.bakedSize,
                      e->gpu.color.id());
        if (paintBallKey != key && engine.materials.turnedThumbnail(*e, engine.env, m.rotationDeg, paintBallTurned)) {
          std::snprintf(key, sizeof key, "%s|%.1f|%d|%u", e->def.id.c_str(), m.rotationDeg, e->gpu.bakedSize,
                        e->gpu.color.id());
          paintBallKey = key;
        }
        if (paintBallTurned.valid()) mth = paintBallTurned.id();
      }
      const float ballS = std::round(56.f * uiScale);
      const ImVec2 p0 = ImGui::GetCursorScreenPos();
      ImGui::GetWindowDrawList()->AddRectFilled(p0, p0 + ImVec2(ballS, ballS), ui::themeColor(th.child), ImGui::GetStyle().FrameRounding);
      ImGui::Image(texId(mth), ImVec2(ballS, ballS));
      rect("props.material_ball");
      if (!mth) ui::loadingSpinner(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
      ImGui::SameLine(0, 8.f * uiScale);
      ImGui::BeginGroup();
      ImGui::Text("%s", e->def.name.c_str());
      ImGui::TextDisabled("%s", e->def.category.c_str());
      if (ImGui::SmallButton(L_("Use flat color instead"))) m.id.clear(), engine.selectedMaterialId.clear();
      ImGui::EndGroup();
    } else {
      ImGui::TextDisabled("%s", T_("Flat values (pick a library material to paint textures)"));
    }
    if (!e || e->def.type == MaterialType::Flat) {
      ui::propColorEdit3(L_("Base color"), &m.flat.color.x);
      ui::propSliderFloat(L_("Roughness"), &m.flat.roughness, 0.f, 1.f);
      ui::propSliderFloat(L_("Metallic"), &m.flat.metallic, 0.f, 1.f);
      ui::propSliderFloat(L_("Height"), &m.flat.height, 0.f, 1.f);
      ui::propColorEdit3(L_("Emissive"), &m.flat.emissive.x);
    }
    engine.upgradeScale(m);
    int mp = m.mapping;
    if (ui::propCombo(L_("Pattern##mat"), &mp, Z_("Tri-planar\0UV\0From the view\0"))) m.mapping = mp;
    rect("props.material_pattern");
    ImGui::SetItemTooltip("%s", T_("How the material's pattern is laid on the model (not where the brush paints):\n"
                                   "Tri-planar: from three sides, whatever the UV layout.\n"
                                   "UV: along the UV islands, so it follows seams and the unwrap.\n"
                                   "From the view: flat from the camera, like a projector."));
    ui::propSliderFloat(L_("Scale##mat"), &m.scale, std::min(0.01f, m.scale), std::max(100.f, m.scale), "%.3g",
                        ImGuiSliderFlags_Logarithmic);
    m.scale = std::max(m.scale, 1e-4f);
    bool dragging = ImGui::IsItemActive();
    if (engine.features.on("material_preview")) materialScaleReadout(m, dragging, true);
    // (1.2.28) where the pattern sits, in repeats (a whole repeat over is the same pattern, so it stays within half)
    ui::propSliderFloat2(L_("Position##mat"), &m.offset.x, -0.5f, 0.5f, "%.2f");
    rect("props.material_position");
    ImGui::SetItemTooltip("%s", T_("Slides the material's pattern on the model, across and up, in repeats of the pattern:\n"
                                   "0.5 moves it half a repeat. With the Fill tool you can also do this by hand: start a\n"
                                   "drag on the model, then hold Alt and move the pattern where you want it."));
    if (engine.materials.isNeutral(m.id)) {
      // (1.2.26) a neutral material is gray, made to be colored: its Tint is the color it comes out
      ui::propColorEdit3(L_("Color##neutral"), &m.tint.x);
      rect("props.material_color");
      ImGui::SetItemTooltip("%s", T_("This material is neutral gray, made to be colored. The color you pick here is the color "
                                     "it comes out, on average: the weave, fibers and shading stay as they are."));
    }
    if (ImGui::TreeNode(L_("Adjust"))) {
      ui::propColorEdit3(L_("Tint"), &m.tint.x);
      ui::propSliderFloat(L_("Rough scale"), &m.roughnessScale, 0.f, 2.f);
      ui::propSliderFloat(L_("Rough offset"), &m.roughnessOffset, -1.f, 1.f);
      ui::propSliderFloat(L_("Metal override"), &m.metallicOverride, -1.f, 1.f, m.metallicOverride < 0 ? T_("off") : "%.2f");
      ui::propSliderFloat(L_("Height scale"), &m.heightScale, 0.f, 4.f);
      ui::propSliderFloat(L_("Height offset"), &m.heightOffset, -0.5f, 0.5f);
      ui::propSliderFloat(L_("Normal strength"), &m.normalStrength, 0.f, 4.f);
      ui::propSliderFloat(L_("Emissive strength"), &m.emissiveStrength, 0.f, 4.f);
      ui::propSliderFloat(L_("Tri-planar blend"), &m.triplanarSharpness, 1.f, 16.f);
      {
        static const char* modes[] = {N_("Smooth cross-fade"), N_("By height (crisp)")};
        const char* shown[] = {T_(modes[0]), T_(modes[1])};
        ui::propCombo(L_("Tri-planar seams"), &m.triplanarBlend, shown, 2);
        if (ImGui::IsItemHovered())
          ImGui::SetTooltip("%s", T_("Where the three projections meet on curved surfaces.\n"
                                     "By height: the raised parts of one projection win, so patterns don't show through\n"
                                     "each other (no ghosting). Smooth: a soft cross-fade, which can show a double pattern."));
      }
      ImGui::TreePop();
    }
  }

  // ---- Rotation: the brush tip's and the material's, side by side
  if (section(L_("Rotation"), "props.rotation_header", true)) {
    MaterialRef& m = P.material;
    if (ImGui::BeginTable("##rotation", 2, ImGuiTableFlags_SizingStretchSame)) {
      ImGui::TableNextColumn();
      ImGui::TextDisabled("%s", T_("Brush angle"));
      ImGui::SetNextItemWidth(-FLT_MIN);
      ImGui::SliderFloat("##brush_angle", &b.angleDeg, -180.f, 180.f, T_("%.0f deg"));
      ui::drawSliderFill((b.angleDeg + 180.f) / 360.f);
      rect("props.brush_angle");
      ImGui::SetItemTooltip("%s", T_("Turns the brush tip. It changes the shape the brush prints,\nnot the material's pattern."));
      ImGui::TableNextColumn();
      ImGui::TextDisabled("%s", T_("Material angle"));
      ImGui::SetNextItemWidth(-FLT_MIN);
      ImGui::SliderFloat("##material_angle", &m.rotationDeg, -180.f, 180.f, T_("%.0f deg"));
      ui::drawSliderFill((m.rotationDeg + 180.f) / 360.f);
      rect("props.material_angle");
      ImGui::SetItemTooltip("%s", T_("Turns the material's pattern on the model. The brush tip doesn't turn."));
      ImGui::TableNextColumn();
      ImGui::Checkbox(L_("Brush rotation"), &b.followPath);
      rect("props.brush_rotation");
      ImGui::SetItemTooltip("%s", T_("Turns the brush tip to point the way your stroke is moving, on top of the\n"
                                     "Brush angle. The material's pattern does not turn. Useful for tips that\n"
                                     "aren't round, such as a flat marker or a leaf."));
      ImGui::TableNextColumn();
      ImGui::Checkbox(L_("Material rotation"), &P.materialFollow);
      rect("props.material_follow");
      ImGui::SetItemTooltip("%s", T_("Turns the material's pattern to run along your stroke, like stripes that\n"
                                     "follow a curve, on top of the Material angle. The brush tip does not turn.\n"
                                     "Smoothing (Pen and smoothing) makes the turns smoother."));
      ImGui::EndTable();
    }
  }

  // ---- Where it paints
  if (section(L_("Where it paints"), "props.where_header", true)) {
    {
      int pj = b.projection == BrushProjection::Surface ? 1 : 0;
      if (ui::propCombo(L_("Projection"), &pj, Z_("From the view\0On the surface\0")))
        b.projection = pj ? BrushProjection::Surface : BrushProjection::Screen;
      rect("props.projection");
      ImGui::SetItemTooltip("%s", T_("How the brush is placed on the model in the 3D view.\n"
                                     "From the view: the brush paints the model as the camera sees it, onto the UVs.\n"
                                     "On the surface: a ball the size of the brush sits on the surface under the cursor\n"
                                     "and paints what it touches.\n"
                                     "Strokes in the UV editor always paint the UV layout directly."));
    }
    if (tool == ViewportTool::Island && engine.features.on("island_reach")) {
      ImGui::TextDisabled("%s", T_("The Island tool takes"));
      int r = std::clamp(islandReach, 0, 1);
      if (ImGui::RadioButton(L_("The faces you see in the circle"), r == 0)) islandReach = 0;
      rect("props.island_reach_screen");
      ImGui::SetItemTooltip("%s", T_("Every face you see inside the brush circle: a surface seen edge-on gives a long strip"));
      if (ImGui::RadioButton(L_("The faces along the surface"), r == 1)) islandReach = 1;
      rect("props.island_reach_surface");
      ImGui::SetItemTooltip("%s", T_("The faces within the brush's size along the surface from the cursor, whatever the\n"
                                     "angle; never a layer behind (a cloth with thickness) or a part only near in space"));
    }
    {
      int h = (int)b.hidden;
      if (ui::propCombo(L_("Paint hidden surfaces"), &h, Z_("No\0Behind folds\0All the way through\0")))
        b.hidden = (HiddenSurfaces)std::clamp(h, 0, 2);
      rect("props.hidden_surfaces");
      ImGui::SetItemTooltip("%s", T_("Whether the brush paints surfaces it passes over that the camera can't see.\n"
                                     "No: only what the camera sees, turned toward it.\n"
                                     "Behind folds: also surfaces hidden close behind the one in front, like the\n"
                                     "inside of pleats and folds. Fold depth sets how far behind.\n"
                                     "All the way through: everything under the brush, front and back."));
      if (b.hidden == HiddenSurfaces::BehindFolds) {
        ui::propSliderFloat(L_("Fold depth"), &b.foldDepth, 0.05f, 20.f, T_("%.2f brush widths"), ImGuiSliderFlags_Logarithmic);
        rect("props.fold_depth");
        ImGui::SetItemTooltip("%s", T_("How far behind the surface in front the brush still paints, in brush widths.\n"
                                       "Too much reaches the far side of the model."));
      }
    }
    {
      std::vector<StrokeLimit> limits = strokeLimitsShown(engine.doc.mesh);
      if (ui::propBeginCombo(L_("Keep the stroke inside"), T_(strokeLimitLabel(P.limit)))) {
        for (StrokeLimit l : limits)
          if (ImGui::Selectable(T_(strokeLimitLabel(l)), P.limit == l)) P.limit = l;
        ImGui::EndCombo();
      }
      rect("props.keep_inside");
      ImGui::SetItemTooltip("%s", T_("A stroke only paints the part of the model it starts on: the connected part, the\n"
                                     "UV island, the texture set or the face set. That part is then all the brush sees:\n"
                                     "other mesh in front of it doesn't hide it and takes no paint."));
    }
    ui::propSliderFloat(L_("Edge fade"), &b.angleFalloff, 0.f, 0.8f, b.angleFalloff <= 0.f ? T_("off") : "%.2f");
    rect("props.edge_fade");
    ImGui::SetItemTooltip("%s", T_("Fades the paint on surfaces the camera sees nearly edge-on, so strokes don't end\n"
                                   "in a hard line where the surface turns away. 0 is off."));
  }

  // ---- Symmetry
  if (section(L_("Symmetry"), "props.symmetry_header", true)) {
    static const char* kAxis[] = {"X", "Y", "Z"};
    const float pw = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 2.f) / 3.f);
    for (int i = 0; i < 3; ++i) {
      if (i) ImGui::SameLine();
      std::string label = F_("Mirror %s", kAxis[i]);
      if (ui::pillButton(label.c_str(), P.symmetry[i], ImVec2(pw, 0))) P.symmetry[i] = !P.symmetry[i];
      engine.uiRects[std::string("props.mirror_") + "xyz"[i]] = {ImGui::GetItemRectMin().x, ImGui::GetItemRectMin().y,
                                                                 ImGui::GetItemRectSize().x, ImGui::GetItemRectSize().y};
      std::string tip = F_("Mirror painting across the object's %s axis (combine axes freely)", kAxis[i]);
      ImGui::SetItemTooltip("%s", tip.c_str());
    }
    ui::propSliderInt(L_("Radial copies"), &P.radialCount, 1, 32, P.radialCount <= 1 ? T_("off") : "%d");
    ImGui::SetItemTooltip("%s", T_("Repeats every stroke around an axis through the object's origin. 1 is off.\n"
                                   "Works together with the mirrors."));
    if (P.radialCount > 1) ui::propCombo(L_("Radial axis"), &P.radialAxis, "X\0Y\0Z\0");
  }

  // ---- Channels
  if (section(L_("Channels"), "props.channels_header", true)) {
    // Quick channel preset pills at the top
    if (ui::pillButton(L_("All"), P.channelMask == kAllChannels)) P.channelMask = kAllChannels;
    ImGui::SameLine();
    if (ui::pillButton(L_("Color only"), P.channelMask == 1)) P.channelMask = 1;
    ImGui::SameLine();
    if (ui::pillButton(L_("Height only"), P.channelMask == 8)) P.channelMask = 8;
    ImGui::SameLine();
    if (ui::pillButton(L_("Rough+Metal"), P.channelMask == 6)) P.channelMask = 6;

    if (ImGui::BeginTable("##channels_grid", 3, ImGuiTableFlags_SizingStretchSame)) {
      for (int c = 0; c < kChannelCount; ++c) {
        if (isExtraChannel(c) && !engine.features.on("more_channels")) continue;
        ImGui::TableNextColumn();
        bool on = P.channelMask & (1 << c);
        if (ImGui::Checkbox(L_((std::string(channelInfo((Channel)c).label) + "##pc").c_str()), &on))
          P.channelMask = on ? P.channelMask | (1 << c) : P.channelMask & ~(1 << c);
      }
      ImGui::EndTable();
    }
    ui::propCombo(L_("Height mode"), &P.heightMode, Z_("Replace\0Add\0Max\0"));
    if (const Layer* sl = engine.doc.selectedLayer(); sl && sl->isBaked())
      ui::propSliderFloat(L_("Map value"), &P.maskValue, 0.f, 1.f);
    else if (engine.doc.editMask || (sl && sl->masksOnly()))
      ui::propSliderFloat(L_("Mask value"), &P.maskValue, 0.f, 1.f);
  }

  // ---- Pen and smoothing
  if (section(L_("Pen and smoothing"), "props.pen_header", false)) {
    ui::propSliderFloat(L_("Smoothing"), &b.lazyRadius, 0.f, 200.f, b.lazyRadius <= 0.f ? T_("off") : T_("%.0f px"));
    rect("props.smoothing");
    ImGui::SetItemTooltip("%s", T_("The stroke trails the cursor by this many pixels, so lines come out smooth even\n"
                                   "with a mouse. Material rotation turns more smoothly with more of it.\n"
                                   "A dashed ring round the cursor shows the slack; while you paint, the brush\n"
                                   "circle sits where the paint lands, on a line to the cursor."));
    ui::propSliderFloat(L_("Angle jitter"), &b.angleJitter, 0.f, 1.f);
    ImGui::SetItemTooltip("%s", T_("Turns each print of the tip by a random amount: 1 is any angle"));
    ui::propSliderFloat(L_("Size jitter"), &b.sizeJitter, 0.f, 1.f);
    ui::propSliderFloat(L_("Flow jitter"), &b.flowJitter, 0.f, 1.f);
    ui::propSliderFloat(L_("Scatter"), &b.scatter, 0.f, 3.f);
    ImGui::SetItemTooltip("%s", T_("Moves each print sideways by a random amount, in brush widths"));
    ImGui::Checkbox(L_("Pressure: size"), &b.pressureSize);
    ImGui::SameLine();
    ImGui::Checkbox(L_("flow"), &b.pressureFlow);
    ImGui::SameLine();
    ImGui::Checkbox(L_("opacity"), &b.pressureOpacity);
    ImGui::Checkbox(L_("Pen tilt turns the tip"), &b.tiltAngle);
    ImGui::SetItemTooltip("%s", T_("The tip points the way the pen leans (pens with tilt: Wacom Pro Pen, most Huion and XP-Pen pens)"));
    if (ImGui::SmallButton(L_("Pen tablet settings..."))) showPenTest = true;
  }

  drawStencilSection();
  endPanel();
}

}  // namespace patina
