// (1.2.22) How a paint material's Scale plays out on the model: see Engine::MaterialScaleInfo.
#include <algorithm>
#include <cmath>

#include "core/UVIsland.h"
#include "engine/Engine.h"

namespace patina {

// paint texels per object unit over the layout, at the current resolution (the Scale's context is at kScaleTexels)
float Engine::layoutTexelsPerUnit() { return doc.matScaleContext().texelsPerUnit * float(doc.tileRes()) / kScaleTexels; }

// (1.2.25) a Scale from before 1.2.25 read against this model and view, so a panel shows the number it paints with
bool Engine::upgradeScale(MaterialRef& ref) {
  if (!ref.legacyScale || !doc.hasMesh()) return false;
  const Camera oc = objectCamera();
  const float viewH = 2.f * oc.eyeDistance() * std::tan(oc.fovY * 0.5f);
  return materials.upgradeScale(ref, doc.matScaleContext(viewH));
}

// The pattern's plane (material.glsl): UV mapping the authored UV, tri-planar the plane of the axis the face turns to
// most, From the view the screen (y up). The drag, carried from the screen onto that plane through the hit
// triangle's own screen-to-plane mapping, gives the direction the pattern's first axis should run (the axis a
// stroke's path takes with Material rotation). matTap turns the plane by R(rotation) before it reads the pattern,
// so that axis runs at -rotation on the plane.
float Engine::fillDragRotation(const RayHit& hit, vec2 from, vec2 to, const MaterialRef& ref) const {
  const vec2 drag = to - from;
  if (glm::length(drag) < 4.f) return std::nanf("");
  vec2 dir(drag.x, -drag.y);  // (screen pixels have y down; every plane here has y up)
  const Mesh& m = doc.mesh;
  if (ref.mapping != 2 && hit.hit && hit.tri < m.tris.size()) {
    const Camera cam = objectCamera();
    const mat4 vp = cam.viewProj(viewportSize.x / std::max(viewportSize.y, 1.f));
    const glm::uvec3 t = m.tris[hit.tri];
    const vec3 n = glm::abs(hit.faceNormal);
    const int axis = n.x >= n.y && n.x >= n.z ? 0 : n.y >= n.z ? 1 : 2;
    vec2 S[3], Q[3];
    for (int i = 0; i < 3; ++i) {
      const vec3 p = m.positions[m.loopVert[t[i]]];
      const vec4 c = vp * vec4(p, 1.f);
      S[i] = vec2(c.x, c.y) / std::max(std::abs(c.w), 1e-6f) * 0.5f * viewportSize;  // (pixels, y up)
      Q[i] = ref.mapping == 1 ? m.loopUV[t[i]] : axis == 0 ? vec2(p.z, p.y) : axis == 1 ? vec2(p.x, p.z) : vec2(p.x, p.y);
    }
    const glm::mat2 E(S[1] - S[0], S[2] - S[0]), F(Q[1] - Q[0], Q[2] - Q[0]);
    if (std::abs(glm::determinant(E)) > 1e-3f) {
      const vec2 d = F * glm::inverse(E) * dir;
      if (glm::length(d) > 0.f) dir = d;
    }
  }
  float deg = -glm::degrees(std::atan2(dir.y, dir.x));
  return std::remainder(deg, 360.f);
}

// (1.2.28) matTap (material.glsl) reads the texture at R(rotation) * u + offset, where u is the mapping's plane
// position times the shader's Scale: the authored UV (UV), the plane of the axis the face turns to most
// (tri-planar), or the view (From the view, centered, plus 0.5). On the hit triangle the plane position is an affine
// function of the view point, so a point off the triangle is read on the triangle's plane.
vec2 Engine::fillDragPattern(const RayHit& hit, vec2 at, const MaterialRef& ref) {
  const Camera cam = objectCamera();
  const float viewH = 2.f * cam.eyeDistance() * std::tan(cam.fovY * 0.5f);
  const float S = materials.shaderScale(ref, doc.matScaleContext(viewH));
  const vec2 vs = glm::max(viewportSize, vec2(1.f));
  const vec2 s(at.x - vs.x * 0.5f, vs.y * 0.5f - at.y);  // (pixels from the view's center, y up)
  vec2 u(0.f);
  if (ref.mapping == 2) {
    const MaterialLibrary::Entry* e = ref.id.empty() ? nullptr : materials.find(ref.id);
    const float imageAspect = e && e->gpu.aspect > 0.f ? e->gpu.aspect : 1.f;
    const vec2 ndc = s / (vs * 0.5f);
    u = vec2(ndc.x * (vs.x / vs.y) / imageAspect, ndc.y) * 0.5f * S + 0.5f;
  } else {
    const Mesh& m = doc.mesh;
    if (!hit.hit || hit.tri >= m.tris.size()) return ref.offset;
    const mat4 vp = cam.viewProj(vs.x / vs.y);
    const glm::uvec3 t = m.tris[hit.tri];
    const vec3 n = glm::abs(hit.faceNormal);
    const int axis = n.x >= n.y && n.x >= n.z ? 0 : n.y >= n.z ? 1 : 2;
    vec2 P[3], Q[3];
    for (int i = 0; i < 3; ++i) {
      const vec3 p = m.positions[m.loopVert[t[i]]];
      const vec4 c = vp * vec4(p, 1.f);
      P[i] = vec2(c.x, c.y) / std::max(std::abs(c.w), 1e-6f) * 0.5f * vs;
      Q[i] = ref.mapping == 1 ? m.loopUV[t[i]] : axis == 0 ? vec2(p.z, p.y) : axis == 1 ? vec2(p.x, p.z) : vec2(p.x, p.y);
    }
    const glm::mat2 E(P[1] - P[0], P[2] - P[0]), F(Q[1] - Q[0], Q[2] - Q[0]);
    if (std::abs(glm::determinant(E)) < 1e-3f) return ref.offset;  // (seen edge-on)
    u = (Q[0] + F * glm::inverse(E) * (s - P[0])) * S;
  }
  const float a = glm::radians(ref.rotationDeg), c = std::cos(a), sn = std::sin(a);
  return glm::mat2(c, sn, -sn, c) * u + ref.offset;
}

static vec2 wrapOffset(vec2 o) { return o - glm::round(o); }  // (a whole repeat over is the same pattern)

void Engine::fillDragKeepPivot(const RayHit& hit, vec2 pivot, const MaterialRef& from, MaterialRef& to) {
  to.offset = from.offset;
  to.offset = wrapOffset(to.offset + fillDragPattern(hit, pivot, from) - fillDragPattern(hit, pivot, to));
}

void Engine::fillDragSlide(const RayHit& hit, vec2 a, vec2 b, MaterialRef& ref) {
  ref.offset = wrapOffset(ref.offset + fillDragPattern(hit, a, ref) - fillDragPattern(hit, b, ref));
}

Engine::MaterialScaleInfo Engine::materialScaleInfo(const MaterialRef& ref, const std::vector<uint32_t>& faces) {
  MaterialScaleInfo r;
  r.mapping = ref.mapping;
  if (!doc.hasMesh() || ref.id.empty()) return r;
  MaterialLibrary::Entry* e = materials.find(ref.id);
  if (!e || e->def.type == MaterialType::Flat) return r;
  const std::vector<float>& curve = materials.detailCurve(*e);
  if (curve.empty()) return r;
  const int matRes = std::max(1, e->gpu.color.width());

  // paint texels per object unit: on the faces asked about (the one under the pointer), else the layout's typical
  float tpu = 0.f;
  std::vector<uint32_t> fs;
  for (uint32_t f : faces)
    if (f < doc.mesh.faceCount()) fs.push_back(f);
  if (!fs.empty()) {
    tpu = uv::areaDensity(doc.mesh, fs) * float(doc.tileRes());
    r.atFace = tpu > 0.f;
  }
  if (tpu <= 0.f) tpu = layoutTexelsPerUnit();
  if (tpu <= 0.f) return r;
  const Camera oc = objectCamera();
  const float unitWorld = oc.spaceScale;  // one object unit in world units (the object's scale)
  // (1.2.25) the shader's repeats per unit (per tile, per view height), as the mapping reads them, from the Scale
  const float viewH = 2.f * oc.eyeDistance() * std::tan(oc.fovY * 0.5f);
  const float S = std::max(materials.shaderScale(ref, doc.matScaleContext(viewH)), 1e-6f);

  // one repeat in object units, and the paint texels across it
  float repeatObj = 0.f, texPerRepeat = 0.f;
  if (ref.mapping == 1) {  // UV: S repeats per UV unit (one tile); a tile is tileRes texels
    texPerRepeat = float(doc.tileRes()) / S;
    repeatObj = texPerRepeat / tpu;
  } else if (ref.mapping == 2) {  // screen: S repeats per view height, at the view's target
    float viewH = 2.f * oc.eyeDistance() * std::tan(oc.fovY * 0.5f);
    repeatObj = viewH / S;
    texPerRepeat = repeatObj * tpu;
  } else {  // tri-planar: S repeats per object unit
    repeatObj = 1.f / S;
    texPerRepeat = repeatObj * tpu;
  }
  r.repeatSize = repeatObj * unitWorld;
  r.texelsPerUnit = tpu / unitWorld;
  r.texelsPerRepeat = texPerRepeat;
  r.materialTexels = matRes;

  // the mip level: the material's texels per paint texel (as the footprint picks it), and the detail it keeps
  auto keptAt = [&](float lvl) {
    lvl = std::clamp(lvl, 0.f, float(curve.size() - 1));
    int a = int(std::floor(lvl));
    int b = std::min(a + 1, int(curve.size()) - 1);
    return curve[a] + (curve[b] - curve[a]) * (lvl - float(a));
  };
  r.level = std::max(0.f, std::log2(float(matRes) / std::max(texPerRepeat, 1e-6f)));
  r.detailKept = keptAt(r.level);

  // the finest Scale still sharp: the deepest level that keeps kMaterialSharpDetail of the detail. A repeat then
  // spans matRes / 2^level paint texels; the Scale follows from the mapping.
  float sharp = 0.f;
  for (float l = 0.f; l <= float(curve.size() - 1) + 1e-4f; l += 0.05f) {
    if (keptAt(l) < kMaterialSharpDetail) break;
    sharp = l;
  }
  float fitTexels = float(matRes) / std::exp2(sharp);
  float fitS = 0.f;
  if (ref.mapping == 1) fitS = float(doc.tileRes()) / fitTexels;
  else if (ref.mapping == 2) fitS = 2.f * oc.eyeDistance() * std::tan(oc.fovY * 0.5f) * tpu / fitTexels;
  else fitS = tpu / fitTexels;
  r.fitScale = ref.scale * fitS / S;  // (the shader's scale grows with the Scale, in every mapping)
  r.fitRepeatSize = r.repeatSize * (S / std::max(fitS, 1e-9f));
  r.ok = true;
  return r;
}

}  // namespace patina
