// (0.46) The Guided layout: the work in five steps along the top (Model, UVs, Bake, Paint, Export), each a screen of
// its own with what that step needs in front, over the same document, panels and commands as the Full layout (the
// docked layout of before). Every step can be chosen at any time; each shows whether it is done, needs a look or is
// still to do, and names the next one. A tool chosen from another step (its key, a menu, the palette) goes to its
// step, so no tool is ever chosen but out of sight; retopology lives in the Full layout.
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <stdexcept>

#include "core/MeshCheck.h"
#include "core/Paths.h"
#include "core/UVIsland.h"
#include "ui/App.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

namespace fs = std::filesystem;

namespace patina {

namespace {

const ImU32 kCopper = IM_COL32(232, 133, 44, 255);
const ImU32 kDone = IM_COL32(110, 196, 120, 255);
const ImU32 kLook = IM_COL32(240, 172, 60, 255);
const ImU32 kTodo = IM_COL32(128, 130, 136, 255);
const ImVec4 kDoneText(0.55f, 0.85f, 0.58f, 1.f);
const ImVec4 kLookText(1.f, 0.75f, 0.35f, 1.f);

struct StepInfo {
  App::GuidedStep step;
  const char* id;    // guided.step.<id> in uiRects, the `guided` command's step names
  const char* name;  // on the bar
  const char* next;  // the Next button that leads here
  const char* tip;
};
const StepInfo kSteps[] = {
    {App::GuidedStep::Model, "model", N_("Model"), N_("Next: the model"),
     N_("Bring in your model from Blender or a file, check it for problems, and check its size and which way is up.")},
    {App::GuidedStep::UVs, "uvs", N_("UVs"), N_("Next: lay out UVs"),
     N_("Cut seams or unwrap the whole model in one go, flatten the islands without stretch, line them up with the handles in the UV editor, and pack them.")},
    {App::GuidedStep::Bake, "bake", N_("Texture & Bake"), N_("Next: texture space & bake"),
     N_("Choose the texture size and whether each material slot or UDIM tile gets its own texture, then bake the occlusion, curvature and thickness maps.")},
    {App::GuidedStep::Paint, "paint", N_("Paint"), N_("Next: paint materials"),
     N_("Brushes and their settings on the left, materials along the bottom, layers on the right.")},
    {App::GuidedStep::Export, "export", N_("Export"), N_("Next: export"),
     N_("Send the textures back to Blender, or write them for Unreal, Unity, Godot or glTF. Save the project too.")},
};

const StepInfo& info(App::GuidedStep s) { return kSteps[std::clamp((int)s, 0, (int)App::GuidedStep::Count - 1)]; }

bool paintTool(ViewportTool t) {
  return t == ViewportTool::Paint || t == ViewportTool::Erase || t == ViewportTool::Blur || t == ViewportTool::Smudge ||
         t == ViewportTool::Clone || t == ViewportTool::Fill || t == ViewportTool::Picker || t == ViewportTool::Note;
}
bool uvTool(ViewportTool t) { return t == ViewportTool::SelectFaces || t == ViewportTool::Seams || t == ViewportTool::Island; }
bool retopologyTool(ViewportTool t) {
  return t == ViewportTool::ZoneLine || t == ViewportTool::Patch || t == ViewportTool::Flow || t == ViewportTool::Density;
}

// a step's title (in its color) and what it is for
void header(const char* title, const char* what, ImVec4 color) {
  ImGui::SetWindowFontScale(1.3f);
  ImGui::TextColored(ImVec4(0.55f + color.x * 0.45f, 0.55f + color.y * 0.45f, 0.55f + color.z * 0.45f, 1.f), "%s", title);
  ImGui::SetWindowFontScale(1.f);
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::TextWrapped("%s", what);
  ImGui::PopStyleColor();
  ImGui::Spacing();
}

// a line of the step's checks: a colored mark, then the text
void checkLine(int state, const std::string& text) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  float h = ImGui::GetTextLineHeight();
  ImVec2 p = ImGui::GetCursorScreenPos();
  ImVec2 c(p.x + h * 0.5f, p.y + h * 0.5f);
  float r = h * 0.32f;
  if (state == 1) {
    dl->AddCircleFilled(c, r, kDone, 16);
  } else if (state == 2) {
    dl->AddCircleFilled(c, r, kLook, 16);
  } else {
    dl->AddCircle(c, r, kTodo, 16, 1.5f);
  }
  ImGui::Dummy(ImVec2(h, h));
  ImGui::SameLine();
  ImGui::PushTextWrapPos(0.f);
  if (state == 2) ImGui::TextColored(kLookText, "%s", text.c_str());
  else ImGui::TextUnformatted(text.c_str());
  ImGui::PopTextWrapPos();
}

ImVec4 g_primary(0.91f, 0.52f, 0.17f, 1.f);  // the primary buttons' color: the step's (set by drawGuided)

bool wideButton(const char* label, bool primary = false) {
  if (primary) {
    const ImVec4 dark(0.13f, 0.13f, 0.15f, 1.f);
    ImGui::PushStyleColor(ImGuiCol_Button, App::mixColor(dark, g_primary, 0.62f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, App::mixColor(dark, g_primary, 0.78f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, App::mixColor(dark, g_primary, 0.9f));
  }
  bool r = ImGui::Button(label, ImVec2(-FLT_MIN, ImGui::GetFrameHeight() * 1.35f));
  if (primary) ImGui::PopStyleColor(3);
  return r;
}

void tip(const char* text) {
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip("%s", text);
}

}  // namespace

// ------------------------------------------------------------------ panels as regions of the guided screen

bool App::beginPanel(const char* label, ImGuiWindowFlags flags) {
  if (!panelEmbedded) {
    int pushed = pushPanelColors(label);  // (the tab's colors are taken when the window begins)
    bool open = ImGui::Begin(label, nullptr, flags);
    ImGui::PopStyleColor(pushed);
    return open;
  }
  // (the English name: what the docked window is called in uiRects, and the child's ID in every language)
  const char* id = std::strstr(label, "###");
  std::string name = id ? id + 3 : label;
  flags &= ~(ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse);
  ImGui::BeginChild(name.c_str(), panelEmbedSize, ImGuiChildFlags_AlwaysUseWindowPadding, flags);
  ImVec2 p = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
  embeddedRects.push_back({"window." + name, ImVec4(p.x, p.y, s.x, s.y)});
  return true;
}

bool App::panelHovered(const char* name, bool exact) const {
  ImGuiWindow* h = ImGui::GetCurrentContext()->HoveredWindow;
  if (!h) return false;
  if (ImGuiWindow* w = ImGui::FindWindowByName(name); w && w->Active && (h == w || (!exact && h->RootWindow == w))) return true;
  // (a region of the Guided layout: a child window, named "<parent>/<name>_<id>")
  std::string tag = std::string("/") + name + "_";
  for (ImGuiWindow* x = h; x; x = exact ? nullptr : x->ParentWindow)
    if (std::strstr(x->Name, tag.c_str())) return true;
  return false;
}

void App::endPanel() {
  if (panelEmbedded) ImGui::EndChild();
  else ImGui::End();
}

void App::embedPanel(void (App::*draw)(), ImVec2 pos, ImVec2 size) {
  if (pos.x >= 0.f) ImGui::SetCursorScreenPos(pos);
  panelEmbedded = true;
  panelEmbedSize = ImVec2(std::max(size.x, 16.f), std::max(size.y, 16.f));
  (this->*draw)();
  panelEmbedded = false;
}

// ------------------------------------------------------------------ the steps' colors

ImVec4 App::stepColor(GuidedStep s) {
  auto rgb = [](int r, int g, int b) { return ImVec4(r / 255.f, g / 255.f, b / 255.f, 1.f); };
  switch (s) {
    case GuidedStep::Model: return rgb(90, 142, 216);    // blue: the model as it comes
    case GuidedStep::UVs: return rgb(44, 178, 166);      // teal: laid flat
    case GuidedStep::Bake: return rgb(154, 114, 218);    // violet: measured
    case GuidedStep::Paint: return rgb(232, 133, 44);    // copper: Patina's own
    case GuidedStep::Export: return rgb(98, 184, 98);    // green: out the door
    default: return rgb(150, 152, 158);
  }
}

App::GuidedStep App::panelStep(const char* name) {
  static const struct {
    const char* name;
    GuidedStep step;
  } kPanels[] = {{"UV Editor", GuidedStep::UVs},      {"UV Toolkit", GuidedStep::UVs},     {"Layers", GuidedStep::Paint},
                 {"Properties", GuidedStep::Paint},   {"Materials", GuidedStep::Paint},    {"Brushes", GuidedStep::Paint},
                 {"Colors", GuidedStep::Paint},       {"Texture Set", GuidedStep::Bake},   {"Retopology", GuidedStep::Model},
                 {"Blender Link", GuidedStep::Export}};
  for (auto& p : kPanels)
    if (std::strcmp(p.name, name) == 0) return p.step;
  return GuidedStep::Count;
}

ImU32 App::mixColor(ImVec4 a, ImVec4 b, float t, float alpha) {
  return ImGui::ColorConvertFloat4ToU32(ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, alpha));
}

void App::applyStepTint() {
  // Keep panel surfaces neutral and color-accurate for texture painting; only subtle tab overlines reflect step color.
  ImVec4 want = guidedOn() ? stepColor(guidedStep) : ImVec4(tintNow.x, tintNow.y, tintNow.z, 0.f);
  want.w = guidedOn() ? 1.f : 0.f;
  float k = 1.f - std::exp(-ImGui::GetIO().DeltaTime * 12.f);
  if (tintNow.w <= 0.001f && want.w > 0.f) tintNow = ImVec4(want.x, want.y, want.z, tintNow.w);
  tintNow = ImVec4(tintNow.x + (want.x - tintNow.x) * k, tintNow.y + (want.y - tintNow.y) * k, tintNow.z + (want.z - tintNow.z) * k,
                   std::fabs(want.w - tintNow.w) < 0.002f ? want.w : tintNow.w + (want.w - tintNow.w) * k);
  ImGuiStyle& st = ImGui::GetStyle();
  std::copy(std::begin(baseColors), std::end(baseColors), std::begin(st.Colors));
  if (tintNow.w > 0.001f) {
    const ImVec4& b = baseColors[ImGuiCol_TabSelectedOverline];
    st.Colors[ImGuiCol_TabSelectedOverline] =
        ImVec4(b.x + (tintNow.x - b.x) * tintNow.w, b.y + (tintNow.y - b.y) * tintNow.w, b.z + (tintNow.z - b.z) * tintNow.w, 1.f);
  }
}

int App::pushPanelColors(const char* label) {
  // Keep docked panel tabs sleek and unified; only tint the active tab's 2px overline with its step accent
  const char* id = std::strstr(label, "###");
  GuidedStep s = panelStep(id ? id + 3 : label);
  if (s == GuidedStep::Count || guidedOn() || blenderOn() || !engine.features.on("guided_layout")) return 0;
  ImVec4 c = stepColor(s);
  ImGui::PushStyleColor(ImGuiCol_TabSelectedOverline, ImGui::ColorConvertFloat4ToU32(c));
  return 1;
}

// ------------------------------------------------------------------ the layout

bool App::guidedOn() const { return layoutMode == LayoutMode::Guided && engine.features.on("guided_layout") && !distractionFree; }

bool App::blenderOn() const { return layoutMode == LayoutMode::Blender && !distractionFree; }

void App::setLayoutMode(LayoutMode m) {
  if (m == LayoutMode::Guided && !engine.features.on("guided_layout")) m = LayoutMode::Full;
  if (m == layoutMode) return;
  layoutMode = m;
  if (m == LayoutMode::Guided) {
    // the step the work is at
    Document& d = engine.doc;
    bool started = d.hasMesh() && !d.startupScene;
    // (the step it was at, unless that step has tools and the tool chosen meanwhile is another step's)
    bool fits = guidedStep == GuidedStep::Paint ? paintTool(tool) : guidedStep == GuidedStep::UVs ? uvTool(tool) : true;
    GuidedStep s = !started ? GuidedStep::Model : fits ? guidedStep : paintTool(tool) ? GuidedStep::Paint : uvTool(tool) ? GuidedStep::UVs : guidedStep;
    if (retopologyTool(tool)) selectTool(ViewportTool::Paint), s = GuidedStep::Paint;
    guidedStep = GuidedStep::Count;  // (so the step is entered: its tool chosen)
    setGuidedStep(s);
    setStatus(T_("Guided layout: the work in five steps along the top. The Full layout is at the right of the menu bar."));
  } else if (m == LayoutMode::Blender) {
    viewOnly = false;
    setBlenderStep(guidedStep);  // (the step's tools and Properties tab)
    setStatus(T_("Blender layout: the steps are workspace tabs, the Outliner and the Properties editor at the right. Full "
                 "or Guided at the right of the menu bar."));
  } else {
    viewOnly = false;
    setStatus(T_("Full layout: every panel, docked. Guided brings back the steps."));
  }
  saveSession(true);
}

void App::setThemeUI(ui::ThemeId t) {
  if (t == ui::themeId()) return;
  ui::setTheme(t);
  pendingUiScale = userUiScale;  // (setupStyle again before the next frame, as for a new UI scale)
  saveSession(true);
}

void App::setGuidedStep(GuidedStep s) {
  if (s == GuidedStep::Count) return;
  if (s != guidedStep) {
    // a view mode the step chose (a bake, the UV checker) goes back when the step is left, if it still shows
    if (stepChangedView && engine.viewOptions.mode == stepViewMode) engine.viewOptions.mode = viewBeforeStep;
    stepChangedView = false;
  }
  guidedStep = s;
  if (s == GuidedStep::UVs) uvBesideView = true;  // (1.2.24: and it stays on the Paint step until closed)
  if (s == GuidedStep::UVs && !uvTool(tool)) selectTool(ViewportTool::SelectFaces);
  if (s == GuidedStep::Paint && !paintTool(tool)) selectTool(ViewportTool::Paint);
  guidedLastTool = tool;
  toolPicked = false;
}

void App::stepView(ViewMode m) {
  if (!stepChangedView) viewBeforeStep = engine.viewOptions.mode;
  engine.viewOptions.mode = m;
  stepViewMode = m;
  stepChangedView = m != viewBeforeStep;
}

App::StepState App::guidedStatus(GuidedStep s) {
  Document& d = engine.doc;
  StepState st;
  const bool started = d.hasMesh() && !d.startupScene;
  switch (s) {
    case GuidedStep::Model:
      if (!started) st = {0, T_("Open your model, or try the sample")};
      else st = {1, d.bridge.active ? F_("%s, from Blender", d.mesh.name.c_str()) : F_("%s is open", d.mesh.name.c_str())};
      break;
    case GuidedStep::UVs: {
      if (!started) {
        st = {0, T_("No model yet")};
        break;
      }
      size_t ov = overlappingIslandCount();  // (also the faces with no UV area; both kept until the UVs change)
      if (d.mesh.islandCount == 0) st = {2, T_("The model has no UVs")};
      else if (ov) st = {2, F_(P_("%zu island overlaps another", "%zu islands overlap others", (long)ov), ov)};
      else if (!uvCollapsed.empty())
        st = {2, F_(P_("%zu face has no UV area", "%zu faces have no UV area", (long)uvCollapsed.size()), uvCollapsed.size())};
      else st = {1, F_(P_("%u UV island, no overlaps", "%u UV islands, no overlaps", (long)d.mesh.islandCount), d.mesh.islandCount)};
      break;
    }
    case GuidedStep::Bake: {
      if (!started) {
        st = {0, T_("No model yet")};
        break;
      }
      int out = d.bakesOutOfDate();
      if (out) st = {2, T_("Out of date: the UVs changed since the bake")};
      else if (d.tex.hasAO() && d.tex.hasCurvature()) st = {1, T_("Baked")};
      else if (d.tex.hasAO() || d.tex.hasCurvature()) st = {2, T_("Partly baked")};
      else st = {0, T_("Not baked yet")};
      break;
    }
    case GuidedStep::Paint: {
      int content = 0;
      for (auto& l : d.layers) {
        if (l->isBaked() || l->isFolder()) continue;
        bool has = l->type != LayerType::Paint;
        for (int c = 0; c < kChannelCount && !has; ++c) has = l->hasChannel(c);
        content += has;
      }
      if (content && started) st = {1, F_(P_("%d layer with paint or a material", "%d layers with paint or materials", content), content)};
      else st = {0, T_("Nothing painted yet")};
      break;
    }
    case GuidedStep::Export:
      if (d.hasLastExport && started) st = {1, F_("Exported to %s", d.lastExport.directory.c_str())};
      else if (d.bridge.active) st = {0, T_("Send the textures to Blender, or export them")};
      else st = {0, T_("Not exported yet")};
      break;
    default: break;
  }
  return st;
}

json App::layoutCommand(const json& a) {
  if (!engine.features.on("guided_layout") && (a.value("mode", std::string()) == "guided" || a.contains("step")))
    throw std::runtime_error("the Guided layout is switched off (features: guided_layout)");
  if (a.contains("theme")) setThemeUI(ui::themeFromId(a.at("theme").get<std::string>()));
  if (a.contains("mode")) {
    std::string mode = a.at("mode");
    setLayoutMode(mode == "guided" ? LayoutMode::Guided : mode == "blender" ? LayoutMode::Blender : LayoutMode::Full);
  }
  if (a.contains("step")) {
    std::string want = a.at("step");
    for (auto& si : kSteps) {
      if (want != si.id) continue;
      if (blenderOn()) setBlenderStep(si.step);  // (1.2.7: its workspace tab)
      else setLayoutMode(true), setGuidedStep(si.step);
    }
  }
  // (1.2.10) the Blender layout's Properties tab, and its pin
  static const char* kProps[] = {"step", "object", "layer", "texture_set", "face_sets", "retopology", "history", "notes", "console"};
  static_assert(sizeof kProps / sizeof *kProps == (size_t)PropsTab::Count);
  if (a.contains("properties_tab")) {
    std::string want = a.at("properties_tab");
    auto it = std::find(std::begin(kProps), std::end(kProps), want);
    if (it == std::end(kProps)) throw std::runtime_error("properties_tab: no tab called '" + want + "'");
    blui.props = (PropsTab)(it - std::begin(kProps));
  }
  if (a.contains("pin_properties")) blui.propsPinned = a.at("pin_properties").get<bool>(), saveSession(true);
  json steps = json::array();
  static const char* kState[] = {"todo", "done", "look"};
  for (auto& si : kSteps) {
    StepState st = guidedStatus(si.step);
    steps.push_back({{"step", si.id}, {"state", kState[std::clamp(st.state, 0, 2)]}, {"why", st.text}});
  }
  const bool guided = layoutMode == LayoutMode::Guided && engine.features.on("guided_layout");
  return json{{"layout", guided ? "guided" : layoutMode == LayoutMode::Blender ? "blender" : "full"},
              {"theme", ui::theme().id},
              {"step", info(guidedStep).id},
              {"steps", steps},
              {"properties_tab", kProps[(int)blui.props]},
              {"pin_properties", blui.propsPinned}};
}

void App::layoutSwitch() {
  // Cohesive segmented pill switcher at the right end of the menu bar: [ Guided | Full | Blender ]
  const bool withGuided = engine.features.on("guided_layout");
  const char* g = L_("Guided");
  const char* f = L_("Full");
  const char* bl = L_("Blender##layout");
  const float padX = std::round(9.f * uiScale), fh = ImGui::GetFrameHeight();
  const float pillH = std::max(18.f, fh - std::round(4.f * uiScale));
  const float gw = withGuided ? ImGui::CalcTextSize(g, nullptr, true).x + padX * 2.f : 0.f;
  const float fw = ImGui::CalcTextSize(f, nullptr, true).x + padX * 2.f;
  const float bw = ImGui::CalcTextSize(bl, nullptr, true).x + padX * 2.f;
  const float totalW = gw + fw + bw + (withGuided ? 4.f : 2.f) * uiScale;

  const float startX = std::max(ImGui::GetCursorPosX() + 10.f, ImGui::GetWindowWidth() - totalW - 8.f * uiScale);
  ImGui::SetCursorPosX(startX);
  const ImVec2 groupOrigin = ImGui::GetCursorScreenPos() + ImVec2(0.f, (fh - pillH) * 0.5f);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ui::Theme& th = ui::theme();
  const float r = ImGui::GetStyle().FrameRounding;
  dl->AddRectFilled(groupOrigin - ImVec2(2.f, 1.f), groupOrigin + ImVec2(totalW + 2.f, pillH + 1.f),
                    ui::themeColor(th.bar, 0.92f), r + 1.f);
  dl->AddRect(groupOrigin - ImVec2(2.f, 1.f), groupOrigin + ImVec2(totalW + 2.f, pillH + 1.f),
              ui::themeColor(th.border, 0.7f), r + 1.f);

  float curX = groupOrigin.x;
  auto seg = [&](const char* label, float sw, bool on, const char* key, const char* tipText) {
    ImGui::SetCursorScreenPos(ImVec2(curX, groupOrigin.y));
    bool clicked = ImGui::InvisibleButton(label, ImVec2(sw, pillH));
    const bool hov = ImGui::IsItemHovered();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    if (on) {
      dl->AddRectFilled(a, b, ui::themeColor(th.accentDeep), r);
    } else if (hov) {
      dl->AddRectFilled(a, b, ui::themeColor(th.frameHovered, 0.7f), r);
    }
    const char* end = ImGui::FindRenderedTextEnd(label);
    const ImVec2 ts = ImGui::CalcTextSize(label, end);
    dl->AddText(ImVec2(std::round(a.x + (sw - ts.x) * 0.5f), std::round(a.y + (pillH - ts.y) * 0.5f)),
                on ? ui::themeColor(th.onAccent) : ImGui::GetColorU32(hov ? ImGuiCol_Text : ImGuiCol_TextDisabled),
                label, end);
    engine.uiRects[key] = {a.x, a.y, b.x - a.x, b.y - a.y};
    tip(tipText);
    curX += sw + 2.f * uiScale;
    return clicked;
  };
  const bool guided = layoutMode == LayoutMode::Guided && withGuided;
  if (withGuided && seg(g, gw, guided, "layout.guided",
                        T_("Guided layout: the work in five steps (Model, UVs, Bake, Paint, Export), each with what it needs in front")))
    setLayoutMode(LayoutMode::Guided);
  if (seg(f, fw, !guided && layoutMode != LayoutMode::Blender, "layout.full",
          T_("Full layout: every panel docked, arranged as you like (View > Reset layout)")))
    setLayoutMode(LayoutMode::Full);
  if (seg(bl, bw, layoutMode == LayoutMode::Blender, "layout.blender",
          T_("Blender layout: arranged as Blender is. The steps are workspace tabs, the tools stand beside the 3D view "
             "with its sidebar, the Outliner (objects, texture sets, layers) and the Properties editor are at the right, "
             "and the asset shelf is under the 3D view")))
    setLayoutMode(LayoutMode::Blender);
}

void App::guidedStepBar(float h) {
  // Modern Studio Pipeline Bar: sleek rounded step pills connected by subtle chevrons, with clear status badges and a
  // search command pill on the right.
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImVec2 p0 = ImGui::GetCursorScreenPos();
  const float W = ImGui::GetContentRegionAvail().x;
  const ui::Theme& th = ui::theme();
  dl->AddRectFilled(p0, ImVec2(p0.x + W, p0.y + h), ui::themeColor(th.menuBar));
  dl->AddLine(ImVec2(p0.x, p0.y + h - 1.f), ImVec2(p0.x + W, p0.y + h - 1.f), ui::themeColor(th.border, 0.85f), 1.f);

  const float pillH = std::round(h - 12.f * uiScale);
  const float pillY = std::round(p0.y + (h - pillH) * 0.5f);
  const float r = ImGui::GetStyle().FrameRounding + 1.f;
  const float badgeR = std::round(8.5f * uiScale), markW = std::round(14.f * uiScale), padX = std::round(11.f * uiScale);
  const float connW = std::round(16.f * uiScale);
  float x = p0.x + std::round(10.f * uiScale);

  for (int k = 0; k < (int)GuidedStep::Count; ++k) {
    const StepInfo& si = kSteps[k];
    const StepState st = guidedStatus(si.step);
    const std::string label = T_(si.name);
    const ImVec2 ts = ImGui::CalcTextSize(label.c_str());
    const float w = padX + badgeR * 2.f + std::round(7.f * uiScale) + ts.x + std::round(8.f * uiScale) + markW + padX;
    const bool chosen = guidedStep == si.step;

    ImGui::SetCursorScreenPos(ImVec2(x, pillY));
    ImGui::PushID(si.id);
    if (ImGui::InvisibleButton("##step", ImVec2(w, pillH))) setGuidedStep(si.step);
    const bool hov = ImGui::IsItemHovered();
    ImGui::PopID();
    if (hov) ImGui::SetTooltip("%s\n%s\n\n%s", T_(si.name), T_(si.tip), st.text.c_str());
    engine.uiRects[std::string("guided.step.") + si.id] = {x, pillY, w, pillH};

    const ImVec2 a(x, pillY), b(x + w, pillY + pillH);
    const ImVec4 sc = stepColor(si.step);
    if (chosen) {
      dl->AddRectFilled(a, b, mixColor(th.frame, sc, 0.24f), r);
      dl->AddRect(a, b, ui::themeColor(sc, 0.95f), r, 0, std::max(1.2f, 1.5f * uiScale));
      dl->AddRectFilled(ImVec2(a.x + r, b.y - 2.f * uiScale), ImVec2(b.x - r, b.y), ui::themeColor(sc), 1.f);
    } else {
      dl->AddRectFilled(a, b, hov ? ui::themeColor(th.frameHovered, 0.85f) : ui::themeColor(th.window, 0.9f), r);
      dl->AddRect(a, b, ui::themeColor(th.border, hov ? 0.9f : 0.55f), r);
    }

    const float cy = std::round((a.y + b.y) * 0.5f);
    const float cx = a.x + padX + badgeR;
    dl->AddCircleFilled(ImVec2(cx, cy), badgeR, chosen ? ui::themeColor(sc) : mixColor(th.frame, sc, 0.45f), 20);
    char num[4];
    std::snprintf(num, sizeof num, "%d", k + 1);
    const ImVec2 ns = ImGui::CalcTextSize(num);
    dl->AddText(ImVec2(std::round(cx - ns.x * 0.5f), std::round(cy - ns.y * 0.5f)),
                chosen ? IM_COL32(16, 18, 22, 255) : IM_COL32(236, 239, 244, 240), num);

    const float tx = cx + badgeR + std::round(7.f * uiScale);
    dl->AddText(ImVec2(tx, std::round(cy - ts.y * 0.5f)),
                chosen ? ui::themeColor(th.text) : ImGui::GetColorU32(hov ? ImGuiCol_Text : ImGuiCol_TextDisabled),
                label.c_str());

    const ImVec2 m(tx + ts.x + std::round(8.f * uiScale) + markW * 0.5f, cy);
    const float mr = markW * 0.36f;
    if (st.state == 1) {
      dl->AddCircleFilled(m, mr * 1.25f, IM_COL32(58, 168, 92, 55), 16);
      const ImU32 cc = IM_COL32(106, 218, 128, 255);
      dl->AddLine(ImVec2(m.x - mr, m.y), ImVec2(m.x - mr * 0.22f, m.y + mr * 0.72f), cc, 1.8f * uiScale);
      dl->AddLine(ImVec2(m.x - mr * 0.22f, m.y + mr * 0.72f), ImVec2(m.x + mr, m.y - mr * 0.78f), cc, 1.8f * uiScale);
    } else if (st.state == 2) {
      ImVec2 ta(m.x, m.y - mr * 1.1f), tb(m.x + mr * 1.1f, m.y + mr * 0.9f), tc(m.x - mr * 1.1f, m.y + mr * 0.9f);
      dl->AddTriangleFilled(ta, tb, tc, IM_COL32(246, 178, 56, 255));
      dl->AddLine(ImVec2(m.x, m.y - mr * 0.4f), ImVec2(m.x, m.y + mr * 0.22f), IM_COL32(32, 22, 6, 255), 1.5f * uiScale);
      dl->AddCircleFilled(ImVec2(m.x, m.y + mr * 0.55f), 1.0f * uiScale, IM_COL32(32, 22, 6, 255), 6);
    } else {
      dl->AddCircle(m, mr * 0.78f, ui::themeColor(th.textDisabled, 0.55f), 14, 1.3f * uiScale);
    }

    if (k + 1 < (int)GuidedStep::Count) {
      const float ax = b.x + connW * 0.5f, as = 3.2f * uiScale;
      const ImU32 ac = ui::themeColor(th.textDisabled, 0.45f);
      dl->AddLine(ImVec2(ax - as * 0.5f, cy - as), ImVec2(ax + as * 0.5f, cy), ac, 1.4f * uiScale);
      dl->AddLine(ImVec2(ax + as * 0.5f, cy), ImVec2(ax - as * 0.5f, cy + as), ac, 1.4f * uiScale);
    }
    x += w + connW;
  }

  // Command search pill on the right
  if (engine.features.on("command_palette")) {
    const char* key = keyLabel("app.palette");
    std::string sl = T_("Search everything");
    const ImVec2 slSz = ImGui::CalcTextSize(sl.c_str());
    const ImVec2 kSz = key ? ImGui::CalcTextSize(key) : ImVec2(0, 0);
    const float sw = slSz.x + (key ? kSz.x + 22.f * uiScale : 0.f) + 24.f * uiScale;
    const float sx = std::max(x + 8.f * uiScale, p0.x + W - sw - 10.f * uiScale);
    const float sh = ImGui::GetFrameHeight();
    const float sy = std::round(p0.y + (h - sh) * 0.5f);
    ImGui::SetCursorScreenPos(ImVec2(sx, sy));
    if (ImGui::InvisibleButton("###guided_search", ImVec2(sw, sh))) openCommandPalette();
    const bool hov = ImGui::IsItemHovered();
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    dl->AddRectFilled(a, b, ui::themeColor(hov ? th.frameHovered : th.child), ImGui::GetStyle().FrameRounding);
    dl->AddRect(a, b, ui::themeColor(hov ? th.accent : th.border, hov ? 0.75f : 0.7f), ImGui::GetStyle().FrameRounding);
    dl->AddText(ImVec2(a.x + 10.f * uiScale, std::round(a.y + (sh - slSz.y) * 0.5f)),
                ui::themeColor(hov ? th.text : th.textDisabled), sl.c_str());
    if (key) {
      const ImVec2 ka(b.x - kSz.x - 14.f * uiScale, a.y + 3.f * uiScale);
      const ImVec2 kb(b.x - 5.f * uiScale, b.y - 3.f * uiScale);
      dl->AddRectFilled(ka, kb, ui::themeColor(th.frame, 0.9f), 3.f * uiScale);
      dl->AddText(ImVec2(std::round((ka.x + kb.x - kSz.x) * 0.5f), std::round((a.y + b.y - kSz.y) * 0.5f)),
                  ui::themeColor(th.textDisabled, 0.9f), key);
    }
    tip(T_("Every action, panel, material, brush and file: type a few letters. Everything in the Full layout is here too."));
    engine.uiRects["guided.search"] = {a.x, a.y, b.x - a.x, b.y - a.y};
  }
  ImGui::SetCursorScreenPos(ImVec2(p0.x, p0.y + h));
}

void App::guidedNextButton() {
  int k = (int)guidedStep + 1;
  if (k >= (int)GuidedStep::Count) return;
  ImGui::Spacing();
  ImGui::Separator();
  ImGui::Spacing();
  std::string label = std::string(T_(kSteps[k].next)) + "  >###guided_next";
  ImVec4 keep = g_primary;
  g_primary = stepColor(kSteps[k].step);  // (in the color of the step it leads to)
  if (wideButton(label.c_str(), true)) blenderOn() ? setBlenderStep(kSteps[k].step) : setGuidedStep(kSteps[k].step);
  g_primary = keep;
  ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  engine.uiRects["guided.next"] = {a.x, a.y, b.x - a.x, b.y - a.y};
}

// (1.2.7) the Blender layout's Properties editor: the step's own panel, as the Guided layout shows it beside the 3D
// view, with its Next button
void App::stepGuidePanel() {
  g_primary = stepColor(guidedStep);
  const bool hasNext = ((int)guidedStep + 1) < (int)GuidedStep::Count;
  const float footerH = hasNext ? std::round(ImGui::GetFrameHeight() * 2.15f) : 0.f;
  ImGui::BeginChild("##step_guide_body", ImVec2(0, footerH > 0.f ? -footerH : 0.f), ImGuiChildFlags_None);
  switch (guidedStep) {
    case GuidedStep::Model: guidedModelPanel(); break;
    case GuidedStep::UVs: guidedUVPanel(); break;
    case GuidedStep::Bake: guidedBakePanel(); break;
    case GuidedStep::Export: guidedExportPanel(); break;
    default: {
      header(T_("4  Paint Studio"), T_(info(GuidedStep::Paint).tip), stepColor(GuidedStep::Paint));
      StepState st = guidedStatus(GuidedStep::Paint);
      checkLine(st.state, st.text);
      ImGui::Spacing();
      ImGui::PushTextWrapPos(0.f);
      ImGui::BulletText("%s", T_("Left: the tools, the brushes and every brush setting, and the colors."));
      ImGui::BulletText("%s", T_("Bottom: the materials. Click one to paint with it, or hover it for +Fill and +Mask. Smart materials and masks are here too."));
      ImGui::BulletText("%s", T_("Right: the layers, and below them the settings of the selected layer or mask."));
      ImGui::PopTextWrapPos();
      break;
    }
  }
  ImGui::EndChild();
  guidedNextButton();
}

// (1.2.7) the Blender layout: a tool chosen from another step (its key, a menu, the palette, a command) brings that
// step's workspace up, as a mode brings up its tools in Blender; a retopology tool, the Retopology tab
void App::blenderFollowTool() {
  if (tool == guidedLastTool && !toolPicked) return;
  toolPicked = false;
  guidedLastTool = tool;
  if (retopologyTool(tool)) {
    if (guidedStep != GuidedStep::Model) setGuidedStep(GuidedStep::Model);
    guidedLastTool = tool;
    if (!blui.propsPinned) blui.props = PropsTab::Retopology;
  } else if (paintTool(tool) && guidedStep != GuidedStep::Paint) {
    setBlenderStep(GuidedStep::Paint);
  } else if (uvTool(tool) && guidedStep != GuidedStep::UVs) {
    setBlenderStep(GuidedStep::UVs);
  }
}

void App::setBlenderStep(GuidedStep s) {
  setGuidedStep(s);  // (its tools; a view mode the last step chose goes back)
  if (!blui.propsPinned) blui.props = s == GuidedStep::Paint ? PropsTab::Layer : PropsTab::Step;  // (1.2.10: unless pinned)
}

void App::drawGuided() {
  // a tool chosen from another step (its key, a menu, the palette, a command) goes to that step
  if (tool != guidedLastTool || toolPicked) {
    toolPicked = false;
    guidedLastTool = tool;
    if (retopologyTool(tool)) {
      setLayoutMode(false);
      showRetopoWindow();
      setStatus(T_("Retopology is in the Full layout: its tools, the Retopology panel. Guided brings back the steps."));
      return;
    }
    if (paintTool(tool) && guidedStep != GuidedStep::Paint) setGuidedStep(GuidedStep::Paint);
    else if (uvTool(tool) && guidedStep != GuidedStep::UVs) setGuidedStep(GuidedStep::UVs);
  }
  const bool objectOnModel = guidedStep == GuidedStep::Model && tool == ViewportTool::Object && engine.features.on("scene_objects");
  viewOnly = (guidedStep == GuidedStep::Model && !objectOnModel) || guidedStep == GuidedStep::Bake || guidedStep == GuidedStep::Export;
  g_primary = stepColor(guidedStep);
  guidedToolGroups = guidedStep == GuidedStep::UVs ? 2 : guidedStep == GuidedStep::Paint ? (1 | 8 | 16 | 32) : 0;
  if (guidedStep == GuidedStep::Model && engine.features.on("scene_objects")) guidedToolGroups = 32;  // (1.2) the Object tool

  ImGuiViewport* vp = ImGui::GetMainViewport();
  const float statusH = ImGui::GetFrameHeight();
  ImVec2 pos = vp->WorkPos, size(vp->WorkSize.x, vp->WorkSize.y - statusH);
  ImGui::SetNextWindowPos(pos);
  ImGui::SetNextWindowSize(size);
  ImGui::SetNextWindowViewport(vp->ID);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
  ImGui::Begin("##Guided", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavFocus);
  ImGui::PopStyleVar(2);
  const float barH = std::round(46.f * uiScale);
  guidedStepBar(barH);
  const float gap = std::round(3.f * uiScale);
  const float top = pos.y + barH + gap, H = size.y - barH - gap;
  const bool tools = guidedToolGroups != 0;
  const float toolsW = tools ? std::round(std::max(84.f * uiScale, toolbarNamesW)) : 0.f;  // (1.2.8: room for the names)
  const float rightW = std::round(std::clamp(390.f * uiScale, 280.f, size.x * 0.36f));
  const float cx0 = pos.x + (tools ? toolsW + gap : 0.f), cx1 = pos.x + size.x - rightW - gap;
  const ImVec2 right(cx1 + gap, top), rightSize(rightW, H);
  if (tools) embedPanel(&App::drawToolbar, ImVec2(pos.x, top), ImVec2(toolsW, H));
  auto viewport = [&](ImVec2 p, ImVec2 s) {
    ImGui::SetCursorScreenPos(p);
    panelEmbedded = true;
    panelEmbedSize = s;
    drawViewport(false);
    panelEmbedded = false;
  };
  auto stepPanel = [&](void (App::*fn)()) {
    ImGui::SetCursorScreenPos(right);
    ImGui::BeginChild("##guided_step", rightSize, ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_Borders);
    ImVec2 p = ImGui::GetWindowPos(), s = ImGui::GetWindowSize();
    embeddedRects.push_back({"window.Step", ImVec4(p.x, p.y, s.x, s.y)});
    const bool hasNext = ((int)guidedStep + 1) < (int)GuidedStep::Count;
    const float footerH = hasNext ? std::round(ImGui::GetFrameHeight() * 2.15f) : 0.f;
    ImGui::BeginChild("##guided_step_body", ImVec2(0, footerH > 0.f ? -footerH : 0.f), ImGuiChildFlags_None);
    (this->*fn)();
    ImGui::EndChild();
    guidedNextButton();
    ImGui::EndChild();
  };
  switch (guidedStep) {
    case GuidedStep::UVs: {
      float w = cx1 - cx0, vw = std::round(w * 0.52f);
      viewport(ImVec2(cx0, top), ImVec2(vw, H));
      embedPanel(&App::drawUVEditor, ImVec2(cx0 + vw + gap, top), ImVec2(w - vw - gap, H));
      stepPanel(&App::guidedUVPanel);
      break;
    }
    case GuidedStep::Paint: {
      // Cohesive Left -> Center -> Right Paint Studio:
      // Left: Tools rail + Brush Studio (Brushes preset grid on top, Brush/Colors/History/Scene tabs below)
      // Center: 3D Viewport (+ optional UV Editor) + full-width Materials & Smart Surface Shelf below
      // Right: Dedicated full-height Layer Stack + Selected Layer / Mask Inspector
      const float totalMidW = cx1 - cx0;
      const float brushW = std::round(std::clamp(286.f * uiScale, 220.f, totalMidW * 0.28f));
      const float brushesH = std::round(std::clamp(H * 0.34f, 160.f * uiScale, 290.f * uiScale));
      embedPanel(&App::drawBrushes, ImVec2(cx0, top), ImVec2(brushW, brushesH));

      ImGui::SetCursorScreenPos(ImVec2(cx0, top + brushesH + gap));
      ImGui::BeginChild("##paint_side", ImVec2(brushW, H - brushesH - gap), ImGuiChildFlags_Borders);
      if (ImGui::BeginTabBar("##paint_tabs")) {
        int k = 0;
        auto tab = [&](const char* label, const char* key, void (App::*draw)()) {
          bool open = ImGui::BeginTabItem(label, nullptr, guidedPaintTab == k++ ? ImGuiTabItemFlags_SetSelected : 0);
          ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
          engine.uiRects[key] = {a.x, a.y, b.x - a.x, b.y - a.y};
          if (open) {
            embedPanel(draw, ImVec2(-1.f, 0.f), ImGui::GetContentRegionAvail());
            ImGui::EndTabItem();
          }
        };
        tab(L_("Brush"), "guided.tab.properties", &App::drawProperties);
        tab(L_("Colors"), "guided.tab.colors", &App::drawColors);
        tab(L_("History"), "guided.tab.history", &App::drawHistory);
        bool scene = ImGui::BeginTabItem(L_("Scene"), nullptr, guidedPaintTab == 3 ? ImGuiTabItemFlags_SetSelected : 0);
        {
          ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
          engine.uiRects["guided.tab.scene"] = {a.x, a.y, b.x - a.x, b.y - a.y};
        }
        if (scene) {
          ImGui::BeginChild("Scene", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
          sceneUI();
          ImGui::EndChild();
          ImGui::EndTabItem();
        }
        guidedPaintTab = -1;
        ImGui::EndTabBar();
      }
      ImGui::EndChild();

      const float centerX = cx0 + brushW + gap;
      const float centerW = std::max(120.f, cx1 - centerX);
      const float shelfH = std::round(std::clamp(H * 0.28f, 175.f * uiScale, 310.f * uiScale));
      const float vh = H - shelfH - gap;
      if (uvBesideView) {
        const float vw = std::round(centerW * 0.54f);
        viewport(ImVec2(centerX, top), ImVec2(vw, vh));
        uvEditorClosable = true;
        embedPanel(&App::drawUVEditor, ImVec2(centerX + vw + gap, top), ImVec2(centerW - vw - gap, vh));
        uvEditorClosable = false;
      } else {
        viewport(ImVec2(centerX, top), ImVec2(centerW, vh));
      }
      embedPanel(&App::drawMaterials, ImVec2(centerX, top + vh + gap), ImVec2(centerW, shelfH));

      ImGui::SetCursorScreenPos(right);
      guidedPaintPanel(rightSize);
      break;
    }
    default:
      viewport(ImVec2(cx0, top), ImVec2(cx1 - cx0, H));
      stepPanel(guidedStep == GuidedStep::Model ? &App::guidedModelPanel
                : guidedStep == GuidedStep::Bake ? &App::guidedBakePanel
                                                 : &App::guidedExportPanel);
      break;
  }
  ImGui::End();
}

// ------------------------------------------------------------------ 1. Model

void App::guidedModelPanel() {
  Document& d = engine.doc;
  header(T_("1  Model"), T_("The model you texture. Open its file, or send it from Blender with the Patina add-on."), stepColor(GuidedStep::Model));
  const bool started = d.hasMesh() && !d.startupScene;
  if (!started) {
    if (wideButton(L_("Open a model or project..."), true))
      replaceProject(T_("open another file"), [this] { openFileDialog(DialogPurpose::OpenFile); });
    fs::path sample = paths::dataDir() / "samples" / "Suzanne.glb";
    std::error_code ec;
    if (fs::exists(sample, ec) && wideButton(L_("Open the sample (Suzanne)")))
      replaceProject(T_("open the sample"), [this, sample] {
        std::string err;
        if (!engine.openFile(sample.string(), &err)) showError(T_("Could not open the sample"), err);
      });
    ImGui::TextDisabled("%s", T_("Or drop a file on the window: .obj .fbx .glb .gltf .stl .ply .3mf .patina"));
    ImGui::SeparatorText(T_("From Blender"));
    ImGui::TextWrapped("%s", T_("Install the Patina Bridge add-on that comes with Patina. In Blender's 3D view, press N, open the "
                                "Patina tab and press Send to Patina. The model opens here, and its textures go back with one "
                                "click."));
    ImGui::SeparatorText(T_("A shape to try things on"));
    const char* names[] = {N_("Sphere"), N_("Cube"), N_("Plane"), N_("Torus")};
    const char* prims[] = {"sphere", "cube", "plane", "torus"};
    for (int i = 0; i < 4; ++i) {
      if (i) ImGui::SameLine();
      if (ImGui::Button(L_(names[i]))) {
        std::string p = prims[i];
        replaceProject(T_("start a new project"), [this, p] { runCommand("new_project", {{"primitive", p}}); });
      }
    }
    int shown = 0;
    for (auto& f : recentFiles) {
      if (shown >= 6) break;
      if (!fs::exists(f, ec)) continue;
      if (!shown++) ImGui::SeparatorText(T_("Recent"));
      std::string label = fs::path(f).filename().string() + "##" + f;
      if (ImGui::Selectable(label.c_str())) {
        std::string path = f;
        replaceProject(T_("open another file"), [this, path] {
          std::string err;
          if (engine.openFile(path, &err)) setStatus(F_("Opened %s", path.c_str()));
          else showError(F_("Could not open %s", fs::path(path).filename().string().c_str()), err);
        });
      }
      tip(f.c_str());
    }
    return;
  }
  // ---- the model that is open
  ImGui::Text("%s", d.mesh.name.c_str());
  std::string from = d.bridge.active          ? F_("From Blender: %s", d.bridge.object.c_str())
                     : !d.projectPath.empty() ? fs::path(d.projectPath).filename().string()
                     : !d.meshPath.empty()    ? fs::path(d.meshPath).filename().string()
                                              : std::string(T_("Made in Patina, not saved yet"));
  ImGui::TextDisabled("%s", from.c_str());
  {
    size_t slots = std::max<size_t>(1, d.mesh.materialNames.size());
    ImGui::TextDisabled(T_("%zu vertices, %u faces, %u UV islands"), d.mesh.positions.size(), d.mesh.faceCount(), d.mesh.islandCount);
    ImGui::TextDisabled(P_("%zu material slot", "%zu material slots", (long)slots), slots);
  }
  if (ImGui::Button(L_("Open another...")))
    replaceProject(T_("open another file"), [this] { openFileDialog(DialogPurpose::OpenFile); });
  if (engine.features.on("scene_objects")) {
    // (1.2) the scene: its other parts as objects of their own
    ImGui::SameLine();
    if (ImGui::Button(L_("Add a model to the scene..."))) openFileDialog(DialogPurpose::AddObject);
    {
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects["guided.add_model"] = {a.x, a.y, b.x - a.x, b.y - a.y};
    }
    tip(T_("A character's clothes, eyes or hair from their own files: each an object with its own layers, "
           "where its file puts it. The Object tool moves, turns and scales them."));
    if (engine.objectCount() > 1) {
      ImGui::SeparatorText(T_("Objects"));
      for (int i = 0; i < engine.objectCount(); ++i) {
        Document& o = engine.object(i);
        ImGui::PushID(i);
        std::string label = o.displayName() + "  " + F_("(%u faces)", o.mesh.faceCount());
        if (ImGui::Selectable(label.c_str(), i == engine.activeObject())) selectObjectUI(i);
        ImGui::PopID();
      }
      ImGui::TextDisabled("%s", T_("The one chosen is the one the other steps work on."));
    }
  }
  if (!d.meshPath.empty() && !d.bridge.active) {
    const float relW = ImGui::CalcTextSize(T_("Reload from its file")).x + ImGui::GetStyle().FramePadding.x * 2.f;
    if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + relW <=
        ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x)
      ImGui::SameLine();
    if (ImGui::Button(L_("Reload from its file"))) {
      json r;
      if (runCommand("reload_mesh", json::object(), &r)) setStatus(F_("Reloaded %s", d.meshPath.c_str()));
    }
    tip(T_("The model's file changed (you edited it elsewhere): load it again and keep the layers"));
  }
  // ---- what is wrong with it
  if (engine.features.on("mesh_check")) {
    if (ui::sectionHeader(L_("Mesh Health"), true)) {
      const MeshCheckReport& r = d.meshCheck();
      int problems = 0, warnings = 0;
      for (auto& p : r.problems) (p.severity >= 2 ? problems : p.severity == 1 ? warnings : problems) += p.severity >= 1;
      if (!problems && !warnings) {
        checkLine(1, T_("No problems found. Ready for UVs"));
      } else {
        int shown = 0;
        for (auto& p : r.problems) {
          if (p.severity < 1 || shown >= 4) continue;
          ++shown;
          checkLine(2, F_("%s: %zu", p.name.c_str(), p.count));
          tip(p.what.c_str());
        }
        bool on = engine.viewOptions.mode == ViewMode::MeshCheck;
        if (ImGui::Checkbox(L_("Highlight issues on 3D model"), &on)) {
          if (on) stepView(ViewMode::MeshCheck);
          else engine.viewOptions.mode = stepChangedView ? viewBeforeStep : ViewMode::Material, stepChangedView = false;
        }
        if (ImGui::Button(L_("Fix everything automatically"))) {
          json res;
          if (runCommand("mesh_fix", {{"all", true}}, &res)) setStatus(describeMeshFix(res));
        }
        tip(T_("Closes open seams, removes empty and doubled faces and stray specks, and turns inside-out faces the right way."));
        ImGui::SameLine();
        if (ImGui::Button(L_("Details..."))) showMeshCheck = true;
      }
    }
  }
  // ---- scale, orientation & preparation tools
  if (ui::sectionHeader(L_("Scale, Orientation & Prep"), true)) {
    const vec3 ext = d.mesh.bounds.size();
    ImGui::TextDisabled(T_("Dimensions: %.2f × %.2f × %.2f units"), ext.x, ext.y, ext.z);
    const float sp = ImGui::GetStyle().ItemSpacing.x;
    const float w2 = std::max(40.f, std::floor((ImGui::GetContentRegionAvail().x - sp) * 0.5f));
    if (engine.features.on("recipes") && ImGui::Button(L_("Scale & Transform..."), ImVec2(w2, 0)) && d.hasMesh())
      showTransform = true;
    tip(T_("Adjust units, physical dimensions, rotation, origin, or snap the model onto the ground plane"));
    if (engine.features.on("mesh_reduce")) {
      ImGui::SameLine();
      if (ImGui::Button(L_("Reduce Polygons..."), ImVec2(w2, 0)) && d.hasMesh()) showReduce = true;
      tip(T_("Fewer faces for a dense sculpt, keeping its outline and UV seams"));
    }
    if (engine.features.on("retopology")) {
      if (blenderOn()) {
        if (ImGui::Button(L_("Retopology Tools..."), ImVec2(w2, 0))) blui.props = PropsTab::Retopology;
      } else {
        if (ImGui::Button(L_("Retopology (Full)..."), ImVec2(w2, 0))) {
          setLayoutMode(false);
          showRetopoWindow();
        }
      }
    }
    if (engine.features.on("collision")) {
      if (engine.features.on("retopology")) ImGui::SameLine();
      if (ImGui::Button(L_("Collision & Lightmap..."), ImVec2(w2, 0)) && d.hasMesh()) showCollisionWindow = true;
    }
  }
  // Quick pointer to Texture Space in Step 3 so returning artists know right where it lives
  ImGui::Spacing();
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::TextWrapped(T_("The texture is %d × %d px (%s). You can change this in step 3, after the UVs."),
                     d.tileRes(), d.tileRes(),
                     d.mesh.tiles.active() ? F_("%d sets", d.mesh.tiles.count()).c_str() : T_("1 set"));
  ImGui::PopStyleColor();
}

// ------------------------------------------------------------------ 2. UVs

void App::guidedUVPanel() {
  uvToolkitBody(true);
}

// ------------------------------------------------------------------ 3. Texture Space & Bake

void App::guidedBakePanel() {
  Document& d = engine.doc;
  const ui::Theme& th = ui::theme();
  header(T_("3  Texture Space & Bake"),
         T_("Choose the texture size and whether each material slot or UDIM tile gets its own texture. Then bake the "
            "surface maps, so smart materials and masks follow every crease, edge and thin part of the model."),
         stepColor(GuidedStep::Bake));
  if (!d.hasMesh()) {
    ImGui::TextDisabled("%s", T_("Open a model first (Step 1)."));
    return;
  }

  // 1. Texture Space Setup (Resolution pills + Material Slot / UDIM spaces)
  if (ui::sectionHeader(L_("1. Texture Space"), true)) {
    textureSetupUI();
  }

  // 2. Surface Map Baker (with live grayscale thumbnails & 1-click 3D preview toggles)
  if (ui::sectionHeader(L_("2. Surface Map Baker"), true)) {
    thumbBudget = std::max(thumbBudget, 3);
    const int out = d.bakesOutOfDate();
    struct M {
      const char* name;
      const char* sub;
      const char* what;
      bool baked;
      ViewMode view;
    };
    const M maps[3] = {
        {N_("Ambient Occlusion"), N_("Crease & contact shadows"),
         N_("How much ambient light reaches each spot: drives dirt in recesses and contact shadows"), d.tex.hasAO(), ViewMode::AO},
        {N_("Curvature"), N_("Convex edges & cavities"),
         N_("Bright on exposed edges, dark in cavities: drives edge wear, highlights, and grime"), d.tex.hasCurvature(),
         ViewMode::Curvature},
        {N_("Thickness"), N_("Thin vs thick volume"),
         N_("How thick the model is under each texel: thin parts such as ears, cloth and leaves let light through"), d.tex.hasThickness(),
         ViewMode::Thickness}};

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float thumbSz = std::round(32.f * uiScale);
    for (int k = 0; k < 3; ++k) {
      ImGui::PushID(k);
      const ImVec2 rowStart = ImGui::GetCursorScreenPos();

      // Live baked map thumbnail (or crisp placeholder tile)
      GLuint tid = 0;
      if (maps[k].baked) {
        d.syncBakedLayers();
        if (Layer* bl = d.bakedLayer(k)) {
          const LayerThumb& lt = layerThumb(*bl);
          if (lt.hasContent && lt.content.valid()) tid = lt.content.id();
        }
      }
      const ImVec2 ta = rowStart, tb(rowStart.x + thumbSz, rowStart.y + thumbSz);
      dl->AddRectFilled(ta, tb, ui::themeColor(th.frame), 4.f * uiScale);
      if (tid) {
        dl->AddImageRounded((ImTextureID)(uintptr_t)tid, ta + ImVec2(1, 1), tb - ImVec2(1, 1), ImVec2(0, 1), ImVec2(1, 0),
                            IM_COL32_WHITE, 3.f * uiScale);
      } else {
        const ImVec2 tc((ta.x + tb.x) * 0.5f, (ta.y + tb.y) * 0.5f);
        dl->AddCircle(tc, thumbSz * 0.24f, ui::themeColor(th.textDisabled, 0.45f), 14, 1.2f);
      }
      dl->AddRect(ta, tb, ui::themeColor(maps[k].baked ? th.accent : th.border, maps[k].baked ? 0.65f : 0.7f), 4.f * uiScale);
      ImGui::Dummy(ImVec2(thumbSz, thumbSz));
      tip(T_(maps[k].what));

      // Checkbox + Map Title & Status
      ImGui::SameLine(0, 8.f * uiScale);
      ImGui::BeginGroup();
      ImGui::Checkbox(L_(maps[k].name), &bakeWant[k]);
      tip(T_(maps[k].what));
      ImGui::SameLine();
      if (out & (1 << k)) ImGui::TextColored(kLookText, "%s", T_("· out of date"));
      else if (maps[k].baked) ImGui::TextColored(kDoneText, "%s", T_("· baked"));
      else ImGui::TextDisabled("%s", T_("· unbaked"));

      if (maps[k].baked) {
        const bool showing = engine.viewOptions.mode == maps[k].view;
        ImGui::SameLine();
        const char* vText = showing ? T_("Viewing") : T_("View");
        const float pw = ImGui::CalcTextSize(vText).x + ImGui::GetStyle().FramePadding.x * 2.5f;
        if (ImGui::GetContentRegionAvail().x > pw)
          ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - pw);
        if (ui::pillButton(showing ? L_("Viewing##map") : L_("View##map"), showing)) {
          if (showing) engine.viewOptions.mode = stepChangedView ? viewBeforeStep : ViewMode::Material, stepChangedView = false;
          else stepView(maps[k].view);
        }
        tip(T_("Preview this baked surface map directly on the 3D model"));
      }
      ImGui::EndGroup();
      ImGui::PopID();
    }

    ui::propSliderInt(L_("AO Quality"), &d.aoSamples, 8, 512, T_("%d rays"));
    tip(T_("How many rays each texel sends out for the occlusion map: 64 is quick, 128 to 256 is smoother"));

    const bool any = bakeWant[0] || bakeWant[1] || bakeWant[2];
    const bool all = (!bakeWant[0] || d.tex.hasAO()) && (!bakeWant[1] || d.tex.hasCurvature()) && (!bakeWant[2] || d.tex.hasThickness());
    ImGui::BeginDisabled(!any);
    if (wideButton(all && !out ? L_("Re-Bake Surface Maps") : L_("Bake Surface Maps"), !all || out)) {
      d.rebakeMeshMaps(bakeWant[0], bakeWant[1], bakeWant[2]);
      setStatus(T_("Baked surface maps"));
    }
    ImGui::EndDisabled();
    {
      ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
      engine.uiRects["guided.bake"] = {a.x, a.y, b.x - a.x, b.y - a.y};
    }
    if (out) ImGui::TextColored(kLookText, "%s", T_("The UVs changed since the last bake. Bake again so the masks match the new layout."));

    // High-Poly & Low-Poly Bake Workflows side-by-side
    ImGui::Spacing();
    const float sp = ImGui::GetStyle().ItemSpacing.x;
    const bool hasBakeDown = engine.features.on("bake_down");
    const float wHalf = hasBakeDown ? std::max(40.f, std::floor((ImGui::GetContentRegionAvail().x - sp) * 0.5f)) : -FLT_MIN;
    if (ImGui::Button(L_("High-Poly Normal..."), ImVec2(wHalf, 0))) showHighPoly = true;
    tip(T_("Transfer sculpted surface detail from a high-poly mesh into this model's normal & AO maps"));
    if (hasBakeDown) {
      ImGui::SameLine();
      if (ImGui::Button(L_("Bake Down to Low-Poly..."), ImVec2(wHalf, 0))) showBakeDown = true;
      {
        ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
        engine.uiRects["guided.bake_down"] = {a.x, a.y, b.x - a.x, b.y - a.y};
      }
      tip(T_("Transfer all painted layers from a high-poly sculpt onto a low-poly game mesh"));
    }
    if (d.tex.hasHighNormal()) ImGui::TextColored(kDoneText, "%s", T_("Using the detail baked from the high-poly model"));
    if (hasBakeDown && d.bakeDownCurrent()) bakeDownReportUI(true);
  }

  // 3. Base Surface & Seam Dilation (collapsed by default to keep Baker crisp, 1-click open)
  if (ui::sectionHeader(L_("3. Base Surface & Lighting"), false)) {
    baseMaterialUI();
  }
}

// ------------------------------------------------------------------ 4. Paint

void App::guidedPaintPanel(ImVec2 size) {
  Document& d = engine.doc;
  const float gap = std::round(3.f * uiScale);
  ImVec2 p = ImGui::GetCursorScreenPos();
  // Quick onboarding hint while nothing is painted yet; disappears once a layer has content
  float hintH = 0.f;
  if (guidedStatus(GuidedStep::Paint).state == 0 && d.hasMesh()) {
    hintH = std::round(ImGui::GetTextLineHeightWithSpacing() * 3.1f);
    ImGui::BeginChild("##paint_hint", ImVec2(size.x, hintH), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_Borders);
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(kLookText, "%s", T_("Ready to paint"));
    ImGui::TextUnformatted(T_("Pick a brush on the left, hover a material below for +Fill and +Mask, and arrange the layers here."));
    ImGui::PopTextWrapPos();
    ImGui::EndChild();
    hintH += gap;
  }
  embedPanel(&App::drawLayers, ImVec2(p.x, p.y + hintH), ImVec2(size.x, std::max(64.f, size.y - hintH)));
}

// ------------------------------------------------------------------ 5. Export

void App::guidedExportPanel() {
  Document& d = engine.doc;
  header(T_("5  Export"), T_("Send the textures back to Blender, or write them as image files for your engine. Save the project too: "
                             "the exported images are flat, the project keeps every layer."), stepColor(GuidedStep::Export));
  if (!d.hasMesh()) {
    ImGui::TextDisabled("%s", T_("Open a model first (step 1)."));
    return;
  }
  ImGui::SeparatorText(T_("Blender"));
  if (d.bridge.active) {
    if (wideButton(L_("Send the textures to Blender"), true)) {
      std::string err;
      if (engine.pushToBlender(&err)) setStatus(T_("Sent textures to Blender"));
      else showError(T_("The textures were NOT sent"), err);
    }
    ImGui::Checkbox(L_("Send them after every change"), &engine.autoPushToBlender);
    ImGui::TextDisabled(T_("Linked to %s"), d.bridge.object.c_str());
  } else {
    ImGui::TextWrapped("%s", T_("Not linked. To texture a Blender object, send it from Blender (N panel > Patina > Send to Patina): "
                                "its textures then come back with one click."));
    if (engine.features.on("model_export") && ImGui::Button(L_("Send this model to Blender as a new object"))) {
      json r;
      if (runCommand("send_model_to_blender", json::object(), &r))
        setStatus(F_("Sent the model to Blender as %s: Patina is linked to it now", r.value("object", std::string()).c_str()));
    }
    tip(T_("Blender must be running with the Patina Bridge add-on"));
  }
  ImGui::SeparatorText(T_("Texture files"));
  if (exportDir.empty()) exportDir = (paths::homeDir() / "patina_export").string();
  float w = ImGui::GetContentRegionAvail().x * 0.62f;
  ImGui::SetNextItemWidth(w);
  ImGui::Combo(L_("For"), &exportPresetIdx, Z_("Blender (Principled BSDF)\0glTF (metallicRoughness)\0Unreal (ORM, DirectX normal)\0Unity (MaskMap)\0"));
  tip(T_("Which maps are written and how they are packed: each engine wants its own (Unreal packs occlusion, roughness and "
         "metallic in one image and wants DirectX normals)"));
  ImGui::SetNextItemWidth(w);
  ImGui::Combo(L_("Size"), &exportSizeIdx, Z_("Texture set\0" "512\0" "1024\0" "2048\0" "4096\0" "8192\0" "16384\0" "32768\0"));
  ImGui::SetNextItemWidth(w);
  ImGui::InputText(L_("Folder"), &exportDir);
  ImGui::SameLine();
  if (ImGui::Button("...##guided_dir")) openFileDialog(DialogPurpose::ExportDir);
  exportPlanUI(12);
  if (wideButton(L_("Export the textures"), !d.bridge.active)) exportTexturesNow();
  {
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    engine.uiRects["guided.export"] = {a.x, a.y, b.x - a.x, b.y - a.y};
  }
  if (ImGui::Button(L_("Every export option..."))) exportWhat = 0, showExport = true;
  tip(T_("File names, layered PSD files, one layer or its mask, the baked maps"));
  if (d.hasLastExport) {
    ImGui::SameLine();
    if (ImGui::Button(L_("Export again"))) exportAgain();
    ImGui::TextDisabled(T_("Last: %s (%s)"), d.lastExport.directory.c_str(), exportPresetName(d.lastExport.preset));
  }
  ImGui::SeparatorText(T_("The project"));
  if (ImGui::Button(d.projectPath.empty() ? L_("Save the project...") : L_("Save the project"))) saveProject(false);
  ImGui::SameLine();
  if (ImGui::Button(L_("Save as..."))) saveProject(true);
  ImGui::SeparatorText(T_("More"));
  if (engine.features.on("model_export") && ImGui::Button(L_("The model with its textures (.glb, .obj...)..."))) showModelExport = true;
  if (ImGui::Button(L_("Render an image..."))) showRender = true;
}

// ------------------------------------------------------------------ unsaved work

void App::replaceProject(const std::string& what, std::function<void()> action) {
  Document& d = engine.doc;
  // (a model just opened, or the start's sphere, with nothing done to it: nothing to lose; 1.2: in any object)
  bool work = engine.sceneDirty() && (!d.projectPath.empty() || engine.sceneChanged);
  for (int i = 0; i < engine.objectCount() && !work; ++i) work = engine.object(i).dirty && engine.object(i).undo.canUndo();
  if (!work) {
    action();
    return;
  }
  pendingReplace = std::move(action);
  pendingReplaceWhat = what;
  replaceAsked = true;
}

void App::drawReplacePrompt() {
  if (replaceAsked) ImGui::OpenPopup("###replace_prompt"), replaceAsked = false;
  std::string title = std::string(T_("Unsaved changes")) + "###replace_prompt";
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    engine.uiRects.erase("replace.save");
    engine.uiRects.erase("replace.discard");
    engine.uiRects.erase("replace.cancel");
    return;
  }
  Document& d = engine.doc;
  std::string name = d.projectPath.empty() ? std::string(T_("untitled")) : fs::path(d.projectPath).filename().string();
  ImGui::Text(T_("Save the changes to %s before you %s?"), name.c_str(), pendingReplaceWhat.c_str());
  ImGui::TextDisabled("%s", T_("Without saving, they are lost."));
  ImGui::Spacing();
  auto rectOf = [this](const char* key) {
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    engine.uiRects[key] = {a.x, a.y, b.x - a.x, b.y - a.y};
  };
  const bool ready = !ImGui::IsWindowAppearing();
  const ImGuiKeyChord mods = ImGui::GetIO().KeyMods;
  const bool plainOrAlt = mods == 0 || mods == ImGuiMod_Alt;
  auto hit = [&](ImGuiKey k) { return ready && plainOrAlt && ImGui::IsKeyPressed(k, false); };
  const bool enterDefault = ready && mods == 0 && !ImGui::IsAnyItemFocused() &&
                            (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
  bool save = ImGui::Button(L_("Save (S)"), ImVec2(120 * uiScale, 0));
  ImGui::SetItemDefaultFocus();
  rectOf("replace.save");
  ImGui::SameLine();
  bool discard = ImGui::Button(L_("Don't Save (D)"), ImVec2(130 * uiScale, 0));
  rectOf("replace.discard");
  ImGui::SameLine();
  bool cancel = ImGui::Button(L_("Cancel (Esc)"), ImVec2(120 * uiScale, 0));
  rectOf("replace.cancel");
  if (save || enterDefault || hit(ImGuiKey_S) || (ready && mods == ImGuiMod_Ctrl && ImGui::IsKeyPressed(ImGuiKey_S, false))) {
    auto act = std::move(pendingReplace);
    pendingReplace = nullptr;
    ImGui::CloseCurrentPopup();
    if (d.projectPath.empty()) {
      afterSave = std::move(act);  // (Save As first; the action once the project is written)
      saveProject(true);
    } else {
      saveProject(false);
      if (!d.dirty && act) act();
    }
  } else if (discard || hit(ImGuiKey_D) || hit(ImGuiKey_N)) {
    auto act = std::move(pendingReplace);
    pendingReplace = nullptr;
    ImGui::CloseCurrentPopup();
    if (act) act();
  } else if (cancel || (ready && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) || hit(ImGuiKey_C)) {
    pendingReplace = nullptr;
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
}

}  // namespace patina
