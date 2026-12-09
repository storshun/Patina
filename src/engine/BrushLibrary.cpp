#include "engine/BrushLibrary.h"

#include <stb_image_resize2.h>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <mutex>

#include "core/Image.h"
#include "core/Jobs.h"
#include "core/Log.h"
#include "core/Paths.h"
#include "engine/BrushImport.h"
#include "gfx/Shader.h"

namespace patina {

namespace fs = std::filesystem;

// (1.2.15) what the worker threads hand back: the tips' pictures they have read (empty: unreadable)
struct BrushLibrary::PreviewInbox {
  struct Done {
    std::string key;
    Image img;
    int generation = 0;
  };
  std::mutex m;
  std::vector<Done> done;
  std::atomic<bool> any{false};
};

static const std::vector<std::string> kShapes = {"round",  "square",  "star",   "splatter", "noise", "scratches",
                                                 "grunge", "dots",    "hatch",  "cracks",   "bristle", "spray",
                                                 "leaf",   "ring",    "cloud",  "rust"};

std::vector<std::string> BrushLibrary::shapes() const { return kShapes; }

const char* hiddenSurfacesName(HiddenSurfaces h) {
  return h == HiddenSurfaces::Through ? "through" : h == HiddenSurfaces::BehindFolds ? "behind_folds" : "no";
}

bool hiddenSurfacesFromName(const std::string& s, HiddenSurfaces& out) {
  if (s == "no" || s == "visible") out = HiddenSurfaces::No;
  else if (s == "behind_folds") out = HiddenSurfaces::BehindFolds;
  else if (s == "through") out = HiddenSurfaces::Through;
  else return false;
  return true;
}

json BrushPreset::toJson() const {
  return {{"id", id},
          {"name", name},
          {"category", category},
          {"alpha", {{"shape", alpha.shape}, {"image", alpha.image}, {"seed", alpha.seed}, {"param", alpha.param},
                     {"image_mode", alpha.imageMode}}},
          {"size", size},
          {"hardness", hardness},
          {"opacity", opacity},
          {"flow", flow},
          {"spacing", spacing},
          {"angle", angleDeg},
          {"angle_jitter", angleJitter},
          {"follow_path", followPath},
          {"tilt_angle", tiltAngle},
          {"size_jitter", sizeJitter},
          {"flow_jitter", flowJitter},
          {"scatter", scatter},
          {"roundness", roundness},
          {"pressure_size", pressureSize},
          {"pressure_flow", pressureFlow},
          {"pressure_opacity", pressureOpacity},
          {"projection", projection == BrushProjection::Surface ? "surface" : "screen"},
          {"hidden_surfaces", hiddenSurfacesName(hidden)},
          {"fold_depth", foldDepth},
          {"angle_falloff", angleFalloff},
          {"lazy_radius", lazyRadius}};
}

void BrushPreset::fromJson(const json& j) {
  id = j.value("id", id);
  name = j.value("name", name.empty() ? id : name);
  category = j.value("category", category);
  if (j.contains("alpha")) {
    auto& a = j["alpha"];
    if (a.is_string()) alpha.shape = a.get<std::string>();
    else {
      alpha.shape = a.value("shape", alpha.shape);
      alpha.image = a.value("image", alpha.image);
      alpha.seed = a.value("seed", alpha.seed);
      alpha.param = a.value("param", alpha.param);
      alpha.imageMode = a.value("image_mode", alpha.imageMode);
    }
  }
  size = j.value("size", size);
  hardness = j.value("hardness", hardness);
  opacity = j.value("opacity", opacity);
  flow = j.value("flow", flow);
  spacing = j.value("spacing", spacing);
  angleDeg = j.value("angle", angleDeg);
  angleJitter = j.value("angle_jitter", angleJitter);
  followPath = j.value("follow_path", followPath);
  tiltAngle = j.value("tilt_angle", tiltAngle);
  sizeJitter = j.value("size_jitter", sizeJitter);
  flowJitter = j.value("flow_jitter", flowJitter);
  scatter = j.value("scatter", scatter);
  roundness = j.value("roundness", roundness);
  pressureSize = j.value("pressure_size", pressureSize);
  pressureFlow = j.value("pressure_flow", pressureFlow);
  pressureOpacity = j.value("pressure_opacity", pressureOpacity);
  std::string p = j.value("projection", std::string());
  if (p == "screen") projection = BrushProjection::Screen;
  else if (p == "surface") projection = BrushProjection::Surface;
  else if (p == "uv") projection = BrushProjection::Screen;  // (1.2.25: in the 3D view it always painted as Screen)
  if (j.contains("hidden_surfaces") && j["hidden_surfaces"].is_string()) {
    hiddenSurfacesFromName(j["hidden_surfaces"].get<std::string>(), hidden);
  } else if (j.contains("occlusion") && !j.value("occlusion", true)) {
    hidden = HiddenSurfaces::Through;  // (1.2.25) before: Occlusion off painted through to hidden surfaces
  } else if (projection == BrushProjection::Surface) {
    hidden = HiddenSurfaces::BehindFolds;  // (before 1.2.25 the Surface brush painted inside its sphere, seen or not)
  } else if (j.contains("occlusion")) {
    hidden = HiddenSurfaces::No;
  }
  foldDepth = std::clamp(j.value("fold_depth", foldDepth), 0.05f, 20.f);
  angleFalloff = j.value("angle_falloff", angleFalloff);
  lazyRadius = j.value("lazy_radius", lazyRadius);
}

// Built-in presets: a varied starter kit. Users add more as JSON files.
static std::vector<BrushPreset> builtinPresets() {
  std::vector<BrushPreset> v;
  auto add = [&](const char* id, const char* name, const char* cat, json j) {
    BrushPreset p;
    p.id = id;
    p.name = name;
    p.category = cat;
    p.fromJson(j);
    v.push_back(p);
  };
  add("basic_hard", "Basic Hard", "Basic", {{"hardness", 0.92}, {"spacing", 0.08}});
  add("basic_soft", "Basic Soft", "Basic", {{"hardness", 0.0}, {"spacing", 0.08}, {"flow", 0.6}});
  add("airbrush", "Airbrush", "Basic", {{"hardness", 0.0}, {"flow", 0.08}, {"spacing", 0.05}, {"size", 90}, {"pressure_flow", true}, {"pressure_size", false}});
  add("square_hard", "Square", "Basic", {{"alpha", "square"}, {"hardness", 0.95}, {"spacing", 0.06}, {"follow_path", true}});
  add("pencil", "Pencil", "Basic", {{"hardness", 0.95}, {"size", 6}, {"spacing", 0.05}, {"pressure_flow", true}});
  add("marker", "Marker", "Basic", {{"alpha", "square"}, {"roundness", 0.35}, {"angle", 45}, {"hardness", 0.85}, {"spacing", 0.04}, {"size", 30}, {"flow", 0.85}});
  add("ink", "Ink Pen", "Basic", {{"hardness", 0.98}, {"size", 10}, {"spacing", 0.03}, {"lazy_radius", 14}});
  add("chalk", "Chalk", "Artistic", {{"alpha", {{"shape", "noise"}, {"param", 10}}}, {"hardness", 0.6}, {"spacing", 0.15}, {"angle_jitter", 1.0}, {"size", 45}});
  add("dry_brush", "Dry Brush", "Artistic", {{"alpha", "bristle"}, {"hardness", 0.5}, {"spacing", 0.05}, {"follow_path", true}, {"size", 70}, {"flow", 0.7}});
  add("hatching", "Hatching", "Artistic", {{"alpha", "hatch"}, {"hardness", 0.7}, {"spacing", 0.5}, {"size", 60}});
  add("stipple", "Stipple", "Artistic", {{"alpha", "dots"}, {"hardness", 0.8}, {"spacing", 0.6}, {"angle_jitter", 1.0}, {"size", 60}});
  add("spray", "Spray Can", "Artistic", {{"alpha", "spray"}, {"hardness", 0.7}, {"spacing", 0.1}, {"angle_jitter", 1.0}, {"size", 80}, {"flow", 0.6}});
  add("splatter", "Splatter", "Artistic", {{"alpha", "splatter"}, {"hardness", 0.8}, {"spacing", 1.2}, {"angle_jitter", 1.0}, {"size_jitter", 0.4}, {"scatter", 0.6}, {"size", 90}});
  add("leaves", "Leaves", "Artistic", {{"alpha", "leaf"}, {"hardness", 0.9}, {"spacing", 0.9}, {"angle_jitter", 1.0}, {"size_jitter", 0.5}, {"scatter", 1.0}, {"size", 50}});
  add("stamp_star", "Star Stamp", "Stamps", {{"alpha", "star"}, {"hardness", 0.95}, {"spacing", 2.0}, {"size", 60}});
  add("stamp_ring", "Ring Stamp", "Stamps", {{"alpha", "ring"}, {"hardness", 0.95}, {"spacing", 1.5}, {"size", 60}});
  add("grunge", "Grunge Dirt", "Weathering", {{"alpha", "grunge"}, {"hardness", 0.5}, {"spacing", 0.35}, {"angle_jitter", 1.0}, {"size_jitter", 0.3}, {"flow", 0.7}, {"size", 120}});
  add("scratches", "Scratches", "Weathering", {{"alpha", "scratches"}, {"hardness", 0.9}, {"spacing", 0.7}, {"angle_jitter", 0.15}, {"size_jitter", 0.3}, {"size", 110}});
  add("cracks", "Cracks", "Weathering", {{"alpha", "cracks"}, {"hardness", 0.8}, {"spacing", 0.8}, {"angle_jitter", 1.0}, {"size", 120}});
  add("rust_spots", "Rust Spots", "Weathering", {{"alpha", "rust"}, {"hardness", 0.6}, {"spacing", 0.45}, {"angle_jitter", 1.0}, {"size_jitter", 0.4}, {"scatter", 0.3}, {"size", 100}});
  add("dust_cloud", "Dust Cloud", "Weathering", {{"alpha", "cloud"}, {"hardness", 0.2}, {"spacing", 0.25}, {"angle_jitter", 1.0}, {"flow", 0.25}, {"size", 160}});
  add("edge_wear", "Edge Wear", "Weathering", {{"alpha", {{"shape", "noise"}, {"param", 14}}}, {"hardness", 0.7}, {"spacing", 0.2}, {"angle_jitter", 1.0}, {"size", 35}, {"angle_falloff", 0.0}});
  add("surface_sphere", "3D Surface Brush", "Projection", {{"projection", "surface"}, {"hardness", 0.6}, {"spacing", 0.1}, {"size", 10}});
  add("grazing_soft", "Soft (Angle Falloff)", "Projection", {{"hardness", 0.2}, {"angle_falloff", 0.25}, {"spacing", 0.08}, {"size", 70}});
  add("behind_folds", "Behind Folds", "Projection", {{"hardness", 0.7}, {"hidden_surfaces", "behind_folds"}, {"spacing", 0.08}, {"size", 60}});
  add("paint_through", "Paint Through", "Projection", {{"hardness", 0.7}, {"hidden_surfaces", "through"}, {"spacing", 0.08}, {"size", 60}});
  add("blur_soft", "Blur", "Utility", {{"hardness", 0.3}, {"flow", 0.6}, {"spacing", 0.1}, {"size", 80}});
  return v;
}

void BrushLibrary::loadAll() {
  presets_ = builtinPresets();
  for (auto dir : {paths::dataDir() / "brushes", paths::userDataDir() / "brushes"}) {
    std::error_code ec;
    if (!fs::exists(dir, ec)) continue;
    for (auto& e : fs::directory_iterator(dir, ec)) {
      if (e.path().extension() != ".json") continue;
      try {
        json j = json::parse(paths::readFile(e.path()));
        std::vector<json> list = j.contains("brushes") ? j["brushes"].get<std::vector<json>>() : std::vector<json>{j};
        for (auto& bj : list) {
          BrushPreset p;
          p.fromJson(bj);
          if (p.id.empty()) continue;
          if (!p.alpha.image.empty() && fs::path(p.alpha.image).is_relative())
            p.alpha.image = (e.path().parent_path() / p.alpha.image).string();
          auto it = std::find_if(presets_.begin(), presets_.end(), [&](auto& q) { return q.id == p.id; });
          if (it != presets_.end()) *it = p;
          else presets_.push_back(p);
        }
      } catch (std::exception& ex) {
        PLOG_W("Brush file %s: %s", e.path().string().c_str(), ex.what());
      }
    }
  }
  // (1.2) a brush for each image (and each tip of an .abr file) in the user's folder and its folders, unless a preset
  // there uses it already
  std::vector<BrushPreset> found;
  std::error_code ec;
  fs::path user = userDir();
  if (fs::exists(user, ec)) {
    std::vector<std::string> used;
    for (auto& p : presets_)
      if (!p.alpha.image.empty()) used.push_back(fs::weakly_canonical(p.alpha.image, ec).string());
    auto opts = fs::directory_options::skip_permission_denied;
    for (auto it = fs::recursive_directory_iterator(user, opts, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
      const fs::path& path = it->path();
      if (path.filename().string().rfind('.', 0) == 0) {  // (hidden files and folders)
        if (it->is_directory(ec)) it.disable_recursion_pending();
        continue;
      }
      if (!it->is_regular_file(ec)) continue;
      std::string ext = path.extension().string();
      for (auto& ch : ext) ch = (char)std::tolower((unsigned char)ch);
      const bool abr = ext == ".abr";
      if (!abr && !isBrushImage(path)) continue;
      fs::path rel = fs::relative(path, user, ec);
      std::string folder = rel.parent_path().generic_string();
      std::string stem = path.stem().string();
      std::string nice = stem;
      for (auto& ch : nice)
        if (ch == '_' || ch == '-') ch = ' ';
      BrushPreset base;
      base.size = 80.f, base.hardness = 1.f, base.spacing = 0.15f, base.followPath = false;
      if (abr) {
        std::string why;
        auto tips = brushimport::abrTipFiles(path.string(), &why);
        if (tips.empty() && !why.empty()) PLOG_W("Brushes: %s", why.c_str());
        for (size_t k = 0; k < tips.size(); ++k) {
          BrushPreset b = base;
          b.id = "file:" + rel.generic_string() + "#" + std::to_string(k + 1);
          b.name = nice + " " + std::to_string(k + 1);
          b.category = "Yours: " + (folder.empty() ? nice : folder + " / " + nice);
          b.alpha.image = tips[k];
          b.alpha.imageMode = "light";  // (Photoshop's tips: the amount of paint)
          found.push_back(b);
        }
        continue;
      }
      if (std::find(used.begin(), used.end(), fs::weakly_canonical(path, ec).string()) != used.end()) continue;
      BrushPreset b = base;
      b.id = "file:" + rel.generic_string();
      b.name = nice;
      b.category = folder.empty() ? std::string("Yours") : "Yours: " + folder;
      b.alpha.image = path.string();
      found.push_back(b);
    }
  }
  std::stable_sort(found.begin(), found.end(), [](const BrushPreset& a, const BrushPreset& b) {
    return a.category != b.category ? a.category < b.category : a.name < b.name;
  });
  // (the brushes of your own first in the Brushes panel)
  presets_.erase(std::remove_if(presets_.begin(), presets_.end(),
                                [&](const BrushPreset& q) {
                                  return std::any_of(found.begin(), found.end(), [&](const BrushPreset& b) { return b.id == q.id; });
                                }),
                 presets_.end());
  presets_.insert(presets_.begin(), found.begin(), found.end());
  folderSignature_ = signature();
  PLOG_I("Brush library: %zu presets (%zu from your brushes folder's images)", presets_.size(), found.size());
}

fs::path BrushLibrary::userDir() { return paths::userDataDir() / "brushes"; }

bool BrushLibrary::isBrushImage(const fs::path& p) {
  std::string ext = p.extension().string();
  for (auto& ch : ext) ch = (char)std::tolower((unsigned char)ch);
  for (const char* e : {".png", ".jpg", ".jpeg", ".tga", ".bmp", ".gif", ".psd", ".exr"})
    if (ext == e) return true;
  return false;
}

std::string BrushLibrary::signature() const {
  std::string sig;
  std::error_code ec;
  fs::path user = userDir();
  if (!fs::exists(user, ec)) return sig;
  for (auto it = fs::recursive_directory_iterator(user, fs::directory_options::skip_permission_denied, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (!it->is_regular_file(ec)) continue;
    auto t = fs::last_write_time(it->path(), ec).time_since_epoch().count();
    sig += it->path().generic_string() + ":" + std::to_string(it->file_size(ec)) + ":" + std::to_string((long long)t) + "\n";
  }
  return sig;
}

bool BrushLibrary::userFolderChanged() { return signature() != folderSignature_; }

int BrushLibrary::rescan() {
  int before = (int)presets_.size();
  alphas_.clear();  // (an image changed in place makes its tip again)
  previews_.clear(), ++previewGeneration_;
  loadAll();
  return (int)presets_.size() - before;
}

std::vector<std::string> BrushLibrary::importFiles(const std::vector<std::string>& files, const std::string& category,
                                                   std::string* err) {
  std::vector<std::string> ids;
  std::error_code ec;
  fs::path dir = paths::ensureDir(category.empty() ? userDir() : userDir() / paths::sanitizeFileName(category));
  std::vector<fs::path> copied;
  for (auto& f : files) {
    fs::path src(f);
    std::string ext = src.extension().string();
    for (auto& ch : ext) ch = (char)std::tolower((unsigned char)ch);
    if (!isBrushImage(src) && ext != ".abr") {
      if (err) *err = src.filename().string() + ": not an image or a Photoshop brush file (.abr)";
      continue;
    }
    fs::path to = dir / src.filename();
    if (fs::exists(to, ec) && fs::equivalent(src, to, ec)) {
      copied.push_back(to);  // (already in the folder)
      continue;
    }
    for (int k = 2; fs::exists(to, ec) && k < 1000; ++k) to = dir / (src.stem().string() + "_" + std::to_string(k) + src.extension().string());
    fs::copy_file(src, to, ec);
    if (ec) {
      if (err) *err = "Could not copy " + src.string() + " into " + dir.string();
      continue;
    }
    copied.push_back(to);
  }
  rescan();
  for (auto& c : copied) {
    std::string rel = "file:" + fs::relative(c, userDir(), ec).generic_string();
    for (auto& p : presets_)
      if (p.id == rel || p.id.rfind(rel + "#", 0) == 0) ids.push_back(p.id);
  }
  return ids;
}

const BrushPreset* BrushLibrary::find(const std::string& id) const {
  for (auto& p : presets_)
    if (p.id == id) return &p;
  return nullptr;
}

bool BrushLibrary::saveUserPreset(const BrushPreset& p, std::string* err) {
  fs::path dir = paths::ensureDir(paths::userDataDir() / "brushes");
  fs::path file = dir / (paths::sanitizeFileName(p.id) + ".json");
  if (!paths::writeFileAtomic(file, p.toJson().dump(2))) {
    if (err) *err = "Could not write " + file.string();
    return false;
  }
  auto it = std::find_if(presets_.begin(), presets_.end(), [&](auto& q) { return q.id == p.id; });
  if (it != presets_.end()) *it = p;
  else presets_.push_back(p);
  return true;
}

const Image* BrushLibrary::alphaPixels(const BrushAlpha& a) {
  if (a.image.empty() && a.shape == "round") return nullptr;
  if (!alphaTexture(a)) return nullptr;
  for (auto& c : alphas_) {
    if (!(c->key == a)) continue;
    if (c->cpu.empty() && c->tex.valid()) {
      int level = 0;  // (a big image: a mip level near 256 pixels)
      while ((c->tex.width() >> level) > 256 && level + 1 < c->tex.levels()) ++level;
      c->cpu = c->tex.download(1, level);
    }
    return c->cpu.empty() ? nullptr : &c->cpu;
  }
  return nullptr;
}

// An image tip's paint (1 paints, 0 doesn't) from its RGBA pixels. (1.2) Which part paints: its transparency, or (an
// opaque image) the dark shape on a light ground (Photoshop, GIMP and Krita tips) or the light one on a dark ground, as
// the border shows. (Safe on a worker thread.)
static Image tipMask(const Image& rgba, std::string mode) {
  const size_t N = size_t(rgba.width) * rgba.height;
  if (mode == "auto") {
    size_t clear = 0;
    for (size_t i = 0; i < N; ++i) clear += rgba.pixels[i * 4 + 3] < 0.98f;
    if (clear > N / 100) {
      mode = "alpha";
    } else {
      double border = 0;
      size_t n = 0;
      for (int x = 0; x < rgba.width; ++x)
        for (int y : {0, rgba.height - 1}) border += rgba.at(x, y)[0] + rgba.at(x, y)[1] + rgba.at(x, y)[2], ++n;
      for (int y = 0; y < rgba.height; ++y)
        for (int x : {0, rgba.width - 1}) border += rgba.at(x, y)[0] + rgba.at(x, y)[1] + rgba.at(x, y)[2], ++n;
      mode = n && border / (3.0 * n) > 0.5 ? "dark" : "light";
    }
  }
  Image img;
  img.resize(rgba.width, rgba.height, 1);
  for (size_t i = 0; i < N; ++i) {
    const float* p = &rgba.pixels[i * 4];
    float lum = 0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2];
    img.pixels[i] = mode == "alpha" ? p[3] : mode == "dark" ? (1.f - lum) * p[3] : lum * p[3];
  }
  return img;
}

GLuint BrushLibrary::alphaTexture(const BrushAlpha& a) {
  if (a.image.empty() && a.shape == "round") return 0;
  for (auto& c : alphas_)
    if (c->key == a) return c->tex.id();
  auto c = std::make_unique<Cached>();
  c->key = a;
  const int S = 256;
  if (!a.image.empty()) {
    Image rgba;
    if (loadImage(a.image, rgba, 4)) {
      Image img = tipMask(rgba, a.imageMode);
      c->tex.create(img.width, img.height, GL_R8, 0);
      c->tex.upload(img);
      c->tex.generateMips();  // (a big image drawn small: its mip levels)
    }
  }
  if (!c->tex.valid()) {
    c->tex.create(S, S, GL_R8, 0);
    Framebuffer fbo;
    fbo.attach(0, c->tex);
    fbo.setDrawBuffers(1);
    gl::FramebufferScope fs(fbo.id());
    gl::ViewportScope vp(0, 0, S, S);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    Shader& s = ShaderCache::get("fullscreen.vs.glsl", "brush_alpha.fs.glsl");
    int shape = (int)(std::find(kShapes.begin(), kShapes.end(), a.shape) - kShapes.begin());
    if (shape >= (int)kShapes.size()) shape = 0;
    s.set("uShape", shape);
    s.set("uSeed", a.seed);
    s.set("uParams", vec4(a.param, 0, 0, 0));
    s.use();
    drawFullscreenTriangle();
    c->tex.generateMips();
  }
  c->tex.setWrap(GL_CLAMP_TO_BORDER, GL_CLAMP_TO_BORDER);
  float border[4] = {0, 0, 0, 0};
  glTextureParameterfv(c->tex.id(), GL_TEXTURE_BORDER_COLOR, border);
  GLuint id = c->tex.id();
  alphas_.push_back(std::move(c));
  return id;
}

static uint32_t previewHashStep(uint32_t& s) {
  s ^= s << 13;
  s ^= s >> 17;
  s ^= s << 5;
  return s;
}

static float previewRand01(uint32_t& s) {
  return float(previewHashStep(s) & 0x00FFFFFFu) / float(0x01000000u);
}

static Image renderStrokePreview(BrushLibrary& lib, const BrushPreset& p) {
  constexpr int S = 64;
  Image out;
  out.resize(S, S, 1);
  std::fill(out.pixels.begin(), out.pixels.end(), 0.f);

  const bool isTexturedTip = !(p.alpha.image.empty() && (p.alpha.shape == "round" || p.alpha.shape == "square"));
  const Image* tip = (p.alpha.image.empty() && p.alpha.shape == "round") ? nullptr : lib.alphaPixels(p.alpha);
  const float hard = std::clamp(p.hardness, 0.f, 0.99f);
  const float roundness = std::clamp(p.roundness, 0.12f, 1.f);

  auto sampleTip = [&](float u, float v) -> float {
    // u, v in [-1, 1]
    float r = std::sqrt(u * u + v * v);
    if (!tip || tip->empty()) {
      if (r >= 1.f) return 0.f;
      if (r <= hard) return 1.f;
      float t = (r - hard) / std::max(1e-4f, 1.f - hard);
      float sm = 1.f - t * t * (3.f - 2.f * t);
      return hard < 0.25f ? sm * sm : sm;
    }
    if (std::abs(u) > 1.f || std::abs(v) > 1.f) return 0.f;
    float fx = (u * 0.5f + 0.5f) * float(tip->width - 1);
    float fy = (v * 0.5f + 0.5f) * float(tip->height - 1);
    int x0 = std::clamp(int(fx), 0, tip->width - 1), x1 = std::min(x0 + 1, tip->width - 1);
    int y0 = std::clamp(int(fy), 0, tip->height - 1), y1 = std::min(y0 + 1, tip->height - 1);
    float tx = fx - float(x0), ty = fy - float(y0);
    float a00 = tip->pixels[size_t(y0) * tip->width + x0];
    float a10 = tip->pixels[size_t(y0) * tip->width + x1];
    float a01 = tip->pixels[size_t(y1) * tip->width + x0];
    float a11 = tip->pixels[size_t(y1) * tip->width + x1];
    float a = (a00 * (1.f - tx) + a10 * tx) * (1.f - ty) + (a01 * (1.f - tx) + a11 * tx) * ty;
    if (hard < 0.85f && r > hard) {
      float t = std::clamp((r - hard) / std::max(1e-4f, 1.15f - hard), 0.f, 1.f);
      a *= 1.f - t * t * (3.f - 2.f * t);
    }
    return a;
  };

  auto stampDab = [&](float cx, float cy, float rad, float angRad, float dabAlpha) {
    if (rad < 1.0f || dabAlpha <= 1e-4f) return;
    const float ca = std::cos(angRad), sa = std::sin(angRad);
    const float bound = rad * 1.05f;
    const int x0 = std::max(0, int(std::floor(cx - bound)));
    const int x1 = std::min(S - 1, int(std::ceil(cx + bound)));
    const int y0 = std::max(0, int(std::floor(cy - bound)));
    const int y1 = std::min(S - 1, int(std::ceil(cy + bound)));
    for (int y = y0; y <= y1; ++y) {
      for (int x = x0; x <= x1; ++x) {
        float dx = (float(x) + 0.5f - cx) / rad;
        float dy = (float(y) + 0.5f - cy) / rad;
        float rx = dx * ca + dy * sa;
        float ry = (-dx * sa + dy * ca) / roundness;
        float m = sampleTip(rx, ry) * dabAlpha;
        if (m <= 1e-4f) continue;
        float& dst = out.pixels[size_t(y) * S + x];
        dst = dst + m * (1.f - dst);
      }
    }
  };

  // Stamps (spacing >= 1.35): large hero stamp + smaller secondary impression
  if (p.spacing >= 1.35f) {
    float ang = p.angleDeg * 3.14159265f / 180.f;
    stampDab(S * 0.42f, S * 0.54f, S * 0.34f, ang, 1.f);
    stampDab(S * 0.77f, S * 0.25f, S * 0.15f, ang + 0.35f, 0.82f);
  } else {
    // Expressive diagonal S-curve stroke reflecting size, hardness, roundness, angle, spacing, scatter & flow
    const float szNorm = std::sqrt(std::clamp(p.size, 5.f, 160.f) / 90.f);
    float baseRad = S * std::clamp(0.068f + 0.155f * szNorm, 0.095f, 0.24f);
    if (isTexturedTip) baseRad = std::clamp(baseRad * 1.55f, S * 0.22f, S * 0.34f);
    const float sp = isTexturedTip ? std::clamp(p.spacing, 0.05f, 0.42f) : std::clamp(p.spacing, 0.035f, 1.25f);
    const float stepPx = std::max(1.0f, baseRad * 2.f * sp);

    auto curvePos = [&](float t) -> std::pair<float, float> {
      float x = S * (0.15f + 0.70f * t);
      float y = S * (0.78f - 0.56f * t - 0.105f * std::sin(t * 6.2831853f));
      return {x, y};
    };

    const float approxLen = S * 0.96f;
    const int steps = std::clamp(int(std::ceil(approxLen / stepPx)), 6, 96);
    uint32_t rng = 0x9E3779B9u;
    for (char ch : p.id) rng = (rng ^ uint8_t(ch)) * 16777619u;
    if (rng == 0) rng = 1;

    for (int i = 0; i <= steps; ++i) {
      float t = float(i) / float(steps);
      auto [cx, cy] = curvePos(t);
      auto [nx, ny] = curvePos(std::min(1.f, t + 0.01f));
      auto [px, py] = curvePos(std::max(0.f, t - 0.01f));
      float pathAng = std::atan2(ny - py, nx - px);

      // Pressure simulation along the S-stroke
      float env = std::sin(std::clamp(t, 0.f, 1.f) * 3.14159265f);
      float pressure = p.pressureSize ? ((isTexturedTip ? 0.50f : 0.24f) + (isTexturedTip ? 0.50f : 0.76f) * std::pow(env, 0.65f)) : 1.f;
      if (p.lazyRadius > 4.f) pressure = 0.18f + 0.88f * std::pow(env, 0.85f);  // calligraphic ink swell

      float rad = baseRad * pressure;
      if (p.sizeJitter > 0.f) rad *= std::max(0.35f, 1.f - p.sizeJitter * 0.55f * previewRand01(rng));

      if (p.scatter > 0.f) {
        float sc = std::min(p.scatter, 0.55f) * baseRad * 0.85f;
        cx = std::clamp(cx + (previewRand01(rng) * 2.f - 1.f) * sc, 6.f, float(S - 6));
        cy = std::clamp(cy + (previewRand01(rng) * 2.f - 1.f) * sc, 6.f, float(S - 6));
      }

      float ang = p.angleDeg * 3.14159265f / 180.f;
      if (p.followPath) ang += pathAng;
      if (p.angleJitter > 0.f) ang += (previewRand01(rng) * 2.f - 1.f) * p.angleJitter * 3.14159265f;

      float dabFlow = std::clamp(p.flow, 0.08f, 1.f);
      if (p.flow < 0.25f) dabFlow = std::clamp(p.flow * 1.75f, 0.12f, 0.60f);
      if (isTexturedTip) dabFlow = std::max(dabFlow, 0.75f);
      if (p.pressureFlow) dabFlow *= (0.35f + 0.65f * env);
      if (p.flowJitter > 0.f) dabFlow *= std::max(0.25f, 1.f - p.flowJitter * 0.55f * previewRand01(rng));
      dabFlow *= std::clamp(p.opacity, 0.45f, 1.f);

      stampDab(cx, cy, rad, ang, dabFlow);
    }
  }

  auto countInteriorBright = [&]() {
    int n = 0;
    for (int y = 4; y < S - 4; ++y)
      for (int x = 4; x < S - 4; ++x) n += out.pixels[size_t(y) * S + x] >= 0.84f;
    return n;
  };

  // Normalize peak and ensure fine textured tips (stipple, scratches, cracks, spray, leaves) stay bright and legible
  const int targetBright = int((S - 8) * (S - 8) * 0.075f);  // >= 7.5% bright interior pixels
  for (int pass = 0; pass < 4; ++pass) {
    float peak = 0.f;
    for (float v : out.pixels) peak = std::max(peak, v);
    if (peak <= 1e-4f) break;
    const float invPeak = peak < 0.96f ? (1.f / peak) : 1.f;
    const float gamma = pass == 0 ? 1.f : 0.62f;
    for (float& v : out.pixels) {
      v = std::clamp(v * invPeak, 0.f, 1.f);
      if (gamma != 1.f && v > 0.f) v = std::pow(v, gamma);
    }
    if (countInteriorBright() >= targetBright) break;
    // Softly thicken hair-thin dots/scratches/cracks by 0.5px so they read crisply on 64x64 studio cards
    std::vector<float> tmp = out.pixels;
    for (int y = 1; y < S - 1; ++y) {
      for (int x = 1; x < S - 1; ++x) {
        float nb = std::max({tmp[size_t(y - 1) * S + x], tmp[size_t(y + 1) * S + x],
                             tmp[size_t(y) * S + x - 1], tmp[size_t(y) * S + x + 1]});
        out.pixels[size_t(y) * S + x] = std::max(tmp[size_t(y) * S + x], nb * 0.88f);
      }
    }
  }

  // Flip vertically so OpenGL UV (0,0)=bottom-left displays top-to-bottom as drawn
  for (int y = 0; y < S / 2; ++y) {
    for (int x = 0; x < S; ++x) {
      std::swap(out.pixels[size_t(y) * S + x], out.pixels[size_t(S - 1 - y) * S + x]);
    }
  }
  return out;
}

GLuint BrushLibrary::previewTexture(const BrushPreset& p) {
  if (p.alpha.image.empty()) {
    char keyBuf[256];
    std::snprintf(keyBuf, sizeof keyBuf,
                  "stroke|%s|%s|%.2f|%.2f|%.1f|%.2f|%.2f|%.2f|%.3f|%.1f|%.2f|%d|%.2f|%.2f|%.2f|%.2f|%d|%d|%.1f",
                  p.id.c_str(), p.alpha.shape.c_str(), p.alpha.seed, p.alpha.param, p.size, p.hardness, p.opacity,
                  p.flow, p.spacing, p.angleDeg, p.angleJitter, p.followPath ? 1 : 0, p.sizeJitter, p.flowJitter,
                  p.scatter, p.roundness, p.pressureSize ? 1 : 0, p.pressureFlow ? 1 : 0, p.lazyRadius);
    Preview& pv = previews_[keyBuf];
    if (pv.tex.valid()) return pv.tex.id();
    Image img = renderStrokePreview(*this, p);
    pv.tex.create(img.width, img.height, GL_R8, 1);
    pv.tex.upload(img);
    return pv.tex.id();
  }
  for (auto& c : alphas_)
    if (c->key == p.alpha) return c->tex.id();  // (the tip itself is loaded: painted with)
  // (1.2.15) an image: a small copy, read on a worker thread (a folder of hundreds of tips held the window for seconds)
  collectPreviews();
  const std::string key = p.alpha.imageMode + "|" + p.alpha.image;
  Preview& pv = previews_[key];
  if (pv.tex.valid()) return pv.tex.id();
  if (pv.failed) return alphaTexture(p.alpha);  // (unreadable: the tip's own fallback)
  if (!pv.pending) {
    pv.pending = true;
    if (!inbox_) inbox_ = std::make_shared<PreviewInbox>();
    pictureJobs().run([inbox = inbox_, key, path = p.alpha.image, mode = p.alpha.imageMode, gen = previewGeneration_] {
      PreviewInbox::Done d{key, Image(), gen};
      Image rgba;
      if (loadImage(path, rgba, 4)) {
        Image m = tipMask(rgba, mode);
        const int big = std::max(m.width, m.height), S = 128;
        if (big > S) {
          const int w = std::max(1, m.width * S / big), h = std::max(1, m.height * S / big);
          d.img.resize(w, h, 1);
          stbir_resize_float_linear(m.pixels.data(), m.width, m.height, 0, d.img.pixels.data(), w, h, 0, STBIR_1CHANNEL);
        } else {
          d.img = std::move(m);
        }
      }
      std::lock_guard<std::mutex> l(inbox->m);
      inbox->done.push_back(std::move(d));
      inbox->any = true;
    });
  }
  return 0;
}

// (1.2.15) the pictures the worker threads have read, onto the GPU
void BrushLibrary::collectPreviews() {
  if (!inbox_ || !inbox_->any) return;
  std::vector<PreviewInbox::Done> done;
  {
    std::lock_guard<std::mutex> l(inbox_->m);
    done.swap(inbox_->done);
    inbox_->any = false;
  }
  for (auto& d : done) {
    auto it = previews_.find(d.key);
    if (d.generation != previewGeneration_ || it == previews_.end()) continue;
    Preview& pv = it->second;
    pv.pending = false;
    if (d.img.empty()) {
      pv.failed = true;
      continue;
    }
    pv.tex.create(d.img.width, d.img.height, GL_R8, 0);
    pv.tex.upload(d.img);
    pv.tex.generateMips();
  }
}

}  // namespace patina
