#include "ui/Widgets.h"

#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "ui/Theme.h"

namespace patina::ui {

namespace {

float sliderNorm(float v, float lo, float hi, ImGuiSliderFlags flags) {
  if (hi <= lo) return 0.f;
  v = std::clamp(v, lo, hi);
  if ((flags & ImGuiSliderFlags_Logarithmic) && lo > 0.f && hi > lo) {
    return std::clamp((std::log(v) - std::log(lo)) / (std::log(hi) - std::log(lo)), 0.f, 1.f);
  }
  return std::clamp((v - lo) / (hi - lo), 0.f, 1.f);
}

}  // namespace

std::string hiddenPropId(const char* label) {
  if (!label) return "###prop";
  if (const char* triple = std::strstr(label, "###")) return std::string(triple);
  return std::string("###") + label;
}

std::string propBegin(const char* label, float ratio) {
  const char* end = ImGui::FindRenderedTextEnd(label);
  const float fullW = ImGui::GetContentRegionAvail().x;
  const float startX = ImGui::GetCursorPosX();
  const float labelW = std::clamp(std::round(fullW * ratio), 68.f, std::max(72.f, fullW - 100.f));
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  const float fh = ImGui::GetFrameHeight();
  const float th = ImGui::GetTextLineHeight();

  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->PushClipRect(p0, ImVec2(p0.x + labelW - 6.f, p0.y + fh), true);
  dl->AddText(ImVec2(p0.x + 2.f, std::round(p0.y + (fh - th) * 0.5f)),
              ImGui::GetColorU32(ImGuiCol_Text, 0.86f), label, end);
  dl->PopClipRect();

  ImGui::Dummy(ImVec2(labelW, fh));
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) {
    const float tw = ImGui::CalcTextSize(label, end).x;
    if (tw > labelW - 6.f) ImGui::SetTooltip("%.*s", int(end - label), label);
  }
  ImGui::SameLine(startX + labelW, 0.f);
  ImGui::SetNextItemWidth(-FLT_MIN);
  return hiddenPropId(label);
}

bool sectionHeader(const char* label, bool defaultOpen) {
  const Theme& th = theme();
  if (ImGui::GetCursorPosY() > ImGui::GetStyle().WindowPadding.y + 4.f) {
    ImGui::Dummy(ImVec2(0.f, 2.f));
  }
  ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(th.frame.x, th.frame.y, th.frame.z, 0.55f));
  ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(th.frameHovered.x, th.frameHovered.y, th.frameHovered.z, 0.80f));
  ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(th.frameActive.x, th.frameActive.y, th.frameActive.z, 0.95f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                      ImVec2(ImGui::GetStyle().FramePadding.x, std::round(ImGui::GetStyle().FramePadding.y * 1.05f)));
  bool open = ImGui::CollapsingHeader(label, defaultOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0);
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(3);
  if (open) {
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    ImGui::GetWindowDrawList()->AddRectFilled(
        ImVec2(a.x, a.y + 3.f), ImVec2(a.x + 3.f, b.y - 3.f), themeColor(th.accent, 0.9f), 1.5f);
    ImGui::Dummy(ImVec2(0.f, 1.f));
  }
  return open;
}

void drawSliderFill(float norm) {
  ImGuiID id = ImGui::GetItemID();
  if (ImGui::TempInputIsActive(id)) return;
  norm = std::clamp(norm, 0.f, 1.f);
  if (norm <= 0.002f) return;
  const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  const float w = (b.x - a.x) * norm;
  if (w < 2.f) return;
  const Theme& th = theme();
  const float r = ImGui::GetStyle().FrameRounding;
  const bool active = ImGui::IsItemActive(), hov = ImGui::IsItemHovered();
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->PushClipRect(a, ImVec2(a.x + w, b.y), true);
  dl->AddRectFilled(a, b, themeColor(th.accent, active ? 0.24f : hov ? 0.19f : 0.14f), r);
  dl->AddRectFilled(ImVec2(a.x, b.y - 2.f), b, themeColor(th.accent, active ? 0.95f : 0.72f), r);
  dl->PopClipRect();
}

bool propSliderFloat(const char* label, float* v, float vMin, float vMax, const char* format, ImGuiSliderFlags flags) {
  std::string id = propBegin(label);
  bool ch = ImGui::SliderFloat(id.c_str(), v, vMin, vMax, format, flags);
  drawSliderFill(sliderNorm(*v, vMin, vMax, flags));
  return ch;
}

bool propSliderFloat2(const char* label, float v[2], float vMin, float vMax, const char* format) {
  std::string id = propBegin(label);
  return ImGui::SliderFloat2(id.c_str(), v, vMin, vMax, format);
}

bool propSliderInt(const char* label, int* v, int vMin, int vMax, const char* format, ImGuiSliderFlags flags) {
  std::string id = propBegin(label);
  bool ch = ImGui::SliderInt(id.c_str(), v, vMin, vMax, format, flags);
  drawSliderFill(sliderNorm(float(*v), float(vMin), float(vMax), flags));
  return ch;
}

bool propDragFloat(const char* label, float* v, float speed, float vMin, float vMax, const char* format) {
  std::string id = propBegin(label);
  return ImGui::DragFloat(id.c_str(), v, speed, vMin, vMax, format);
}

bool propDragFloatRange2(const char* label, float* vCurrentMin, float* vCurrentMax, float vSpeed, float vMin,
                         float vMax, const char* format) {
  std::string id = propBegin(label);
  return ImGui::DragFloatRange2(id.c_str(), vCurrentMin, vCurrentMax, vSpeed, vMin, vMax, format);
}

bool propCombo(const char* label, int* currentItem, const char* itemsSeparatedByZeros) {
  std::string id = propBegin(label);
  return ImGui::Combo(id.c_str(), currentItem, itemsSeparatedByZeros);
}

bool propCombo(const char* label, int* currentItem, const char* const items[], int itemsCount) {
  std::string id = propBegin(label);
  return ImGui::Combo(id.c_str(), currentItem, items, itemsCount);
}

bool propBeginCombo(const char* label, const char* previewValue, ImGuiComboFlags flags) {
  std::string id = propBegin(label);
  return ImGui::BeginCombo(id.c_str(), previewValue, flags);
}

bool propInputText(const char* label, std::string* str, ImGuiInputTextFlags flags) {
  std::string id = propBegin(label);
  return ImGui::InputText(id.c_str(), str, flags);
}

bool propInputTextWithHint(const char* label, const char* hint, std::string* str, ImGuiInputTextFlags flags) {
  std::string id = propBegin(label);
  return ImGui::InputTextWithHint(id.c_str(), hint, str, flags);
}

bool propColorEdit3(const char* label, float col[3], ImGuiColorEditFlags flags) {
  std::string id = propBegin(label);
  return ImGui::ColorEdit3(id.c_str(), col, flags | ImGuiColorEditFlags_DisplayHex);
}

bool eyeToggle(const char* id, bool* visible, bool soloed, float size) {
  if (size <= 0.f) size = ImGui::GetFrameHeight();
  bool clicked = ImGui::InvisibleButton(id, ImVec2(size, size));
  if (clicked && visible) *visible = !*visible;
  const bool hov = ImGui::IsItemHovered();
  const bool on = visible ? *visible : true;
  const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  const ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const Theme& th = theme();

  if (hov || soloed) {
    dl->AddRectFilled(a + ImVec2(1.f, 1.f), b - ImVec2(1.f, 1.f),
                      soloed ? IM_COL32(245, 185, 45, 48) : ImGui::GetColorU32(ImGuiCol_FrameBgHovered, 0.65f),
                      ImGui::GetStyle().FrameRounding);
  }
  if (soloed) {
    dl->AddRect(a + ImVec2(0.5f, 0.5f), b - ImVec2(0.5f, 0.5f), IM_COL32(250, 196, 58, 235),
                ImGui::GetStyle().FrameRounding, 0, 1.5f);
  }

  const float rx = size * 0.34f, ry = size * 0.20f;
  const float stroke = std::max(1.2f, size * 0.065f);
  const ImU32 col = soloed ? IM_COL32(255, 214, 92, 255)
                  : on     ? themeColor(th.iconBase, hov ? 1.f : 0.88f)
                           : ImGui::GetColorU32(ImGuiCol_TextDisabled, hov ? 0.78f : 0.48f);

  // Upper and lower almond arcs of the eye
  constexpr int kSegs = 12;
  ImVec2 topPts[kSegs + 1], botPts[kSegs + 1];
  for (int k = 0; k <= kSegs; ++k) {
    float t = float(k) / float(kSegs);
    float x = c.x + (t * 2.f - 1.f) * rx;
    float arch = std::sin(t * IM_PI) * ry;
    topPts[k] = ImVec2(x, c.y - arch);
    botPts[k] = ImVec2(x, c.y + arch);
  }
  dl->AddPolyline(topPts, kSegs + 1, col, ImDrawFlags_None, stroke);
  dl->AddPolyline(botPts, kSegs + 1, col, ImDrawFlags_None, stroke);

  if (on) {
    dl->AddCircleFilled(c, std::max(1.8f, size * 0.115f), soloed ? col : themeColor(th.accent, hov ? 1.f : 0.92f), 16);
  } else {
    dl->AddLine(ImVec2(c.x - rx * 0.85f, c.y + ry * 1.25f), ImVec2(c.x + rx * 0.85f, c.y - ry * 1.25f), col,
                stroke * 1.05f);
  }
  return clicked;
}

bool pillButton(const char* label, bool active, ImVec2 size) {
  const Theme& th = theme();
  int colors = 0;
  if (active) {
    ImGui::PushStyleColor(ImGuiCol_Button, th.accentDeep);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, th.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, th.accent);
    ImGui::PushStyleColor(ImGuiCol_Text, th.onAccent);
    colors = 4;
  }
  bool clicked = ImGui::Button(label, size);
  if (colors) ImGui::PopStyleColor(colors);
  return clicked;
}

}  // namespace patina::ui
