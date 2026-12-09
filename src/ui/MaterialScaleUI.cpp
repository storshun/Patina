// (1.2.22) Under the paint material's Scale: how big one repeat of the pattern is on the model, how many texels of the
// texture it gets, how much of its detail those keep, a button for the finest Scale the texture keeps sharp, and the
// pin that keeps the material shown on the whole model (the brush circle shows it on its own; dragging Scale or
// Rotation shows it on the whole model until the slider is let go).
#include <algorithm>
#include <cmath>
#include <cstdio>

#include <imgui.h>

#include "ui/App.h"

namespace patina {

// a length in world units (meters) as people say it
static std::string lengthText(float m) {
  char b[48];
  if (m >= 1.f) std::snprintf(b, sizeof b, "%.2f m", m);
  else if (m >= 0.01f) std::snprintf(b, sizeof b, "%.1f cm", m * 100.f);
  else std::snprintf(b, sizeof b, "%.1f mm", m * 1000.f);
  return b;
}

bool App::materialScaleReadout(MaterialRef& m, bool dragging, bool paintMaterial) {
  Engine::MaterialPreview& mp = engine.matPreview;
  bool changed = false;
  ImGui::PushID(paintMaterial ? "paint" : "layer");
  if (paintMaterial) {
    if (dragging) mp.hold = true;  // the whole model shows it while the slider is held
    float h = ImGui::GetFrameHeight();
    if (iconButton("props.material_pin", mp.pinned ? "pin" : "unpin", T_("Show on the whole model"),
                   mp.pinned ? ui::IconState::On : ui::IconState::Normal, h,
                   T_("Shows the paint material on the whole model, as a stroke would lay it down,\n"
                      "until you click again. Without it the brush circle shows it, and the whole model\n"
                      "does while you drag Scale or Rotation.")))
      mp.pinned = !mp.pinned;
    {
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects["props.material_pin"] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
    }
    ImGui::SameLine();
  }
  // (a fill layer shows itself on the model as it is set; its numbers are over the whole layout)
  std::vector<uint32_t> at;
  if (paintMaterial && mp.face >= 0) at.push_back(uint32_t(mp.face));
  const Engine::MaterialScaleInfo s = engine.materialScaleInfo(m, at);
  if (!s.ok) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", m.id.empty() ? T_("A flat material has no pattern to scale")
                                           : T_("Needs a model with a UV layout to measure the scale"));
    ImGui::PopID();
    return false;
  }
  ImGui::BeginGroup();
  char buf[256];
  std::snprintf(buf, sizeof buf, T_("One repeat: %s on the model, %.0f texels across"), lengthText(s.repeatSize).c_str(),
                s.texelsPerRepeat);
  ImGui::TextUnformatted(buf);
  int pct = int(std::round(s.detailKept * 100.f));
  ImVec4 col = s.detailKept >= Engine::kMaterialSharpDetail ? ImVec4(0.55f, 0.85f, 0.55f, 1.f)
             : s.detailKept >= 0.5f                         ? ImVec4(0.95f, 0.8f, 0.4f, 1.f)
                                                            : ImVec4(1.f, 0.5f, 0.42f, 1.f);
  std::snprintf(buf, sizeof buf, T_("Keeps %d%% of the material's detail"), pct);
  ImGui::TextColored(col, "%s", buf);
  ImGui::EndGroup();
  if (ImGui::IsItemHovered()) {
    std::snprintf(buf, sizeof buf, "%.0f", s.texelsPerUnit);
    ImGui::SetTooltip(
        T_("Measured %s: %s texels a meter.\n"
           "The material has %d texels across one repeat; this texture gives it %.0f, so the paint reads\n"
           "it %s. Below about 80%% the pattern paints as a blur: a larger Scale\n"
           "value makes it finer still, a smaller one makes it bigger and sharper, more texels help too."),
        s.atFace ? T_("under the brush") : T_("over the UV layout"), buf, s.materialTexels, s.texelsPerRepeat,
        s.level < 0.05f ? T_("at full detail") : T_("averaged down"));
  }
  if (s.fitScale > 0.f) {
    float fit = std::clamp(s.fitScale, 0.05f, 20.f);
    std::snprintf(buf, sizeof buf, T_("Sharpest Scale: %.2f##matfit"), fit);
    bool sharpNow = s.detailKept >= Engine::kMaterialSharpDetail;
    if (ImGui::SmallButton(buf)) m.scale = fit, changed = true;
    if (paintMaterial) {
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects["props.material_fit"] = {a.x, a.y, b.x - a.x, b.y - a.y};  // (for tests)
    }
    if (ImGui::IsItemHovered())
      ImGui::SetTooltip(T_("The finest pattern this texture keeps sharp here: one repeat %s across.\n"
                           "Any Scale at or below it paints sharp%s."),
                        lengthText(s.fitRepeatSize).c_str(), sharpNow ? T_(" (as it does now)") : "");
  }
  ImGui::PopID();
  return changed;
}

}  // namespace patina
