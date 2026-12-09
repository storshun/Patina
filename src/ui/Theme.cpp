#include "ui/Theme.h"

#include <algorithm>

namespace patina::ui {

namespace {

constexpr ImVec4 rgb(int r, int g, int b, float a = 1.f) { return ImVec4(r / 255.f, g / 255.f, b / 255.f, a); }

const Theme kThemes[] = {
    {
        // Patina Studio: warm dark obsidian & slate hierarchy with burnished copper accent
        "patina",
        /* menuBar */ rgb(18, 19, 22), /* window */ rgb(26, 28, 32), /* child */ rgb(20, 22, 26), /* popup */ rgb(23, 25, 29, 0.98f),
        /* border */ rgb(48, 52, 60), /* frame */ rgb(36, 39, 45), rgb(47, 51, 59), rgb(56, 61, 70),
        /* button */ rgb(42, 45, 52), rgb(55, 59, 68), /* header */ rgb(40, 43, 50), rgb(52, 56, 65),
        /* tab */ rgb(22, 24, 28), rgb(46, 50, 58), rgb(34, 37, 43), rgb(20, 21, 25), rgb(29, 31, 37),
        /* scrollbar */ rgb(19, 20, 24), rgb(58, 62, 72), /* text */ rgb(232, 235, 240), rgb(140, 146, 158),
        /* accent */ rgb(236, 138, 52), rgb(196, 108, 34), rgb(70, 49, 32), rgb(248, 168, 92),
        /* onAccent */ rgb(255, 248, 240), rgb(52, 28, 12), /* iconBase */ rgb(216, 220, 228),
        /* plate */ rgb(24, 26, 31, 0.94f), /* bar */ rgb(14, 15, 18), /* uvBackdrop */ rgb(16, 17, 20), rgb(226, 145, 62), 5.f,
    },
    {
        // Vivid Dark Studio: deep midnight navy hierarchy with crisp electric cyan accent
        "vivid_dark",
        /* menuBar */ rgb(12, 17, 27), /* window */ rgb(18, 25, 38), /* child */ rgb(14, 20, 31), /* popup */ rgb(17, 24, 37, 0.98f),
        /* border */ rgb(38, 52, 78), /* frame */ rgb(27, 37, 56), rgb(36, 49, 73), rgb(44, 59, 88),
        /* button */ rgb(31, 42, 64), rgb(42, 56, 84), /* header */ rgb(30, 41, 63), rgb(41, 55, 82),
        /* tab */ rgb(15, 21, 33), rgb(38, 51, 77), rgb(25, 35, 53), rgb(13, 19, 29), rgb(21, 30, 45),
        /* scrollbar */ rgb(14, 20, 31), rgb(48, 64, 96), /* text */ rgb(226, 233, 243), rgb(134, 148, 172),
        /* accent */ rgb(18, 184, 222), rgb(8, 136, 168), rgb(16, 56, 76), rgb(104, 220, 246),
        /* onAccent */ rgb(255, 255, 255), rgb(6, 28, 38), /* iconBase */ rgb(214, 224, 236),
        /* plate */ rgb(19, 27, 42, 0.94f), /* bar */ rgb(10, 14, 22), /* uvBackdrop */ rgb(12, 17, 27), rgb(56, 188, 224), 5.f,
    },
    {
        // Graphite Studio: neutral cool charcoal & cobalt blue accent (Blender 4.x / Substance feel)
        "graphite",
        /* menuBar */ rgb(16, 17, 20), /* window */ rgb(24, 26, 30), /* child */ rgb(18, 20, 24), /* popup */ rgb(22, 24, 28, 0.98f),
        /* border */ rgb(46, 50, 58), /* frame */ rgb(34, 37, 44), rgb(44, 48, 57), rgb(52, 57, 68),
        /* button */ rgb(40, 44, 52), rgb(52, 57, 67), /* header */ rgb(38, 42, 50), rgb(50, 55, 65),
        /* tab */ rgb(20, 22, 26), rgb(44, 48, 57), rgb(32, 35, 42), rgb(18, 20, 23), rgb(27, 30, 36),
        /* scrollbar */ rgb(18, 19, 23), rgb(56, 61, 72), /* text */ rgb(232, 235, 242), rgb(138, 145, 158),
        /* accent */ rgb(78, 146, 248), rgb(52, 112, 208), rgb(26, 48, 82), rgb(134, 184, 255),
        /* onAccent */ rgb(255, 255, 255), rgb(12, 26, 48), /* iconBase */ rgb(216, 222, 232),
        /* plate */ rgb(22, 24, 29, 0.94f), /* bar */ rgb(13, 14, 17), /* uvBackdrop */ rgb(15, 16, 19), rgb(92, 156, 248), 5.f,
    },
};
static_assert(sizeof kThemes / sizeof kThemes[0] == (size_t)ThemeId::Count);

ThemeId current = ThemeId::Patina;

}  // namespace

const Theme& theme() { return kThemes[(int)current]; }
ThemeId themeId() { return current; }
void setTheme(ThemeId id) { current = id < ThemeId::Count ? id : ThemeId::Patina; }

ThemeId themeFromId(const std::string& id) {
  for (int i = 0; i < (int)ThemeId::Count; ++i)
    if (id == kThemes[i].id) return (ThemeId)i;
  return ThemeId::Patina;
}

ImU32 themeColor(const ImVec4& c, float alpha) {
  return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, std::clamp(c.w * alpha, 0.f, 1.f)));
}

void loadingSpinner(ImVec2 a, ImVec2 b) {
  const ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
  const float r = std::min(b.x - a.x, b.y - a.y) * 0.2f;
  if (r < 2.f) return;
  const float t = float(ImGui::GetTime()) * 6.f;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->PathArcTo(c, r, t, t + 4.5f, 24);
  dl->PathStroke(themeColor(theme().accent, 0.9f), ImDrawFlags_None, std::max(1.5f, r * 0.2f));
}

}  // namespace patina::ui
