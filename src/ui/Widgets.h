#pragma once
// Studio UI building blocks: clean two-column property inspector rows (left-aligned label, right-aligned full-width
// control with progress fill bars on sliders, preserving exact L_() widget IDs across translations), refined section
// headers, vector eye visibility toggles, and compact pill toggles.

#include <imgui.h>

#include <string>

namespace patina::ui {

// Converts an L_("Label") / "Label##sub" / "Translated###Label" string into a zero-visible-text "###..." ID that hashes
// to the exact same ImGuiID in every language.
std::string hiddenPropId(const char* label);

// Draws the left-column property label (~37% width, muted text, elided cleanly if narrow) and prepares the right-column
// full-width widget (`SetNextItemWidth(-FLT_MIN)`). Returns `hiddenPropId(label)` for the widget call.
std::string propBegin(const char* label, float ratio = 0.37f);

// Refined collapsible inspector section header with subtle spacing and clean elevation.
bool sectionHeader(const char* label, bool defaultOpen = true);

// Draws a subtle studio accent progress fill + bottom 2px accent track inside the last-drawn slider item.
void drawSliderFill(float norm);

// Two-column property inspector controls (drop-in replacements for ImGui::SliderFloat, Combo, etc.).
bool propSliderFloat(const char* label, float* v, float vMin, float vMax, const char* format = "%.2f",
                     ImGuiSliderFlags flags = 0);
bool propSliderFloat2(const char* label, float v[2], float vMin, float vMax, const char* format = "%.2f");
bool propSliderInt(const char* label, int* v, int vMin, int vMax, const char* format = "%d",
                   ImGuiSliderFlags flags = 0);
bool propDragFloat(const char* label, float* v, float speed = 1.f, float vMin = 0.f, float vMax = 0.f,
                   const char* format = "%.3f");
bool propDragFloatRange2(const char* label, float* vCurrentMin, float* vCurrentMax, float vSpeed = 1.f,
                         float vMin = 0.f, float vMax = 0.f, const char* format = "%.2f");
bool propCombo(const char* label, int* currentItem, const char* itemsSeparatedByZeros);
bool propCombo(const char* label, int* currentItem, const char* const items[], int itemsCount);
bool propBeginCombo(const char* label, const char* previewValue, ImGuiComboFlags flags = 0);
bool propInputText(const char* label, std::string* str, ImGuiInputTextFlags flags = 0);
bool propInputTextWithHint(const char* label, const char* hint, std::string* str, ImGuiInputTextFlags flags = 0);
bool propColorEdit3(const char* label, float col[3], ImGuiColorEditFlags flags = ImGuiColorEditFlags_NoInputs);

// Crisp geometric eye visibility toggle button (bright eye when visible, dimmed slashed eye when hidden, golden ring
// when soloed). Returns true when clicked.
bool eyeToggle(const char* id, bool* visible, bool soloed = false, float size = 0.f);

// Compact rounded pill toggle button.
bool pillButton(const char* label, bool active, ImVec2 size = ImVec2(0, 0));

}  // namespace patina::ui
