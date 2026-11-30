#include "core/RetopoLayers.h"

#include <algorithm>
#include <cmath>
#include <array>
#include <unordered_map>

#include "core/Bvh.h"
#include "core/Mesh.h"
#include "core/Parallel.h"

namespace patina::retopo {

namespace {
using EdgeKey = uint64_t;
inline EdgeKey ekey(uint32_t a, uint32_t b) { return (uint64_t(std::min(a, b)) << 32) | std::max(a, b); }
}  // namespace

OutsideOnly outsideOnly(const std::vector<vec3>& pos, const std::vector<glm::uvec3>& tri, const Mesh& high, const Bvh& bvh,
                        const std::vector<float>& faceSize, float thinner, std::vector<char>& keep) {
  OutsideOnly out;
  const uint32_t T = (uint32_t)tri.size();
  keep.assign(T, 1);
  if (T < 8) return out;
  const float far = 4.f * high.boundingRadius + 1e-6f;
  // rays over a half sky: a spiral of directions round +z, turned onto each normal (a turn per triangle,
  // so neighbors look different ways)
  constexpr int K = 40;
  std::array<vec3, K> dirs;
  for (int i = 0; i < K; ++i) {
    float z = 1.f - (i + 0.5f) / K, r = std::sqrt(std::max(0.f, 1.f - z * z)), a = 2.39996323f * i;
    dirs[i] = vec3(r * std::cos(a), r * std::sin(a), z);
  }
  auto seen = [&](const vec3& p, const vec3& n, float eps, uint32_t salt) {
    vec3 t = std::abs(n.x) < 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    vec3 b1 = glm::normalize(glm::cross(n, t)), b2 = glm::cross(n, b1);
    float turn = float(salt * 2654435761u % 6283) * 1e-3f, c = std::cos(turn), s = std::sin(turn);
    vec3 u1 = c * b1 + s * b2, u2 = -s * b1 + c * b2;
    int out = 0;
    for (auto& d : dirs) {
      vec3 w = d.x * u1 + d.y * u2 + d.z * n;
      if (!bvh.raycast(high, p + n * eps, w, far).hit) ++out;
    }
    return float(out) / K;
  };
  std::vector<float> vis(T, 0.f), backVis(T, -1.f), area(T);
  parallelFor(T, [&](size_t f) {
    const auto& t = tri[f];
    vec3 n = glm::cross(pos[t.y] - pos[t.x], pos[t.z] - pos[t.x]);
    float l = glm::length(n);
    area[f] = 0.5f * l;
    if (l <= 0) return;
    n /= l;
    vec3 c = (pos[t.x] + pos[t.y] + pos[t.z]) / 3.f;
    float L = faceSize.size() == T ? faceSize[f] : 0.01f, eps = 1e-3f * L;
    vis[f] = seen(c, n, eps, (uint32_t)f);
    // the wall just behind it, facing the other way: a layer's other side
    RayHit h = bvh.raycast(high, c - n * eps, -n, thinner * L);
    if (h.hit && glm::dot(h.faceNormal, n) < -0.5f) backVis[f] = seen(h.position, h.faceNormal, eps, (uint32_t)f + 77u);
  });
  // a little smoothing over neighbors (the rays are few)
  std::unordered_map<EdgeKey, std::array<int64_t, 2>> edgeTris;
  edgeTris.reserve(T * 2);
  for (uint32_t t = 0; t < T; ++t)
    for (int k = 0; k < 3; ++k) {
      auto [it, fresh] = edgeTris.emplace(ekey(tri[t][k], tri[t][(k + 1) % 3]), std::array<int64_t, 2>{t, -1});
      if (!fresh) it->second[1] = t;
    }
  auto across = [&](uint32_t t, int k) -> int64_t {
    auto it = edgeTris.find(ekey(tri[t][k], tri[t][(k + 1) % 3]));
    if (it == edgeTris.end()) return -1;
    return it->second[0] == t ? it->second[1] : it->second[0];
  };
  for (int pass = 0; pass < 2; ++pass) {
    std::vector<float> nv = vis, nb = backVis;
    parallelFor(T, [&](size_t f) {
      float s = vis[f], w = 1, sb = backVis[f] >= 0 ? backVis[f] : 0, wb = backVis[f] >= 0 ? 1.f : 0.f;
      for (int k = 0; k < 3; ++k)
        if (int64_t u = across((uint32_t)f, k); u >= 0) {
          s += vis[u], w += 1;
          if (backVis[u] >= 0) sb += backVis[u], wb += 1;
        }
      nv[f] = s / w;
      if (backVis[f] >= 0) nb[f] = sb / wb;
    });
    vis = std::move(nv), backVis = std::move(nb);
  }
  // of a thin sheet's two sides, the one seen less is its back (measured over the outfits: leaving out every less-seen
  // side tore fewer pixels than keeping the doubtful ones)
  for (uint32_t f = 0; f < T; ++f) {
    if (vis[f] < 0.02f) keep[f] = 0, ++out.hidden;
    else if (backVis[f] >= 0 && backVis[f] > vis[f]) keep[f] = 0, ++out.backs;
  }
  // left-out bits smaller than about a quad, among kept ones, are kept (a crease, a fold's bottom)
  {
    std::vector<int> comp(T, -1);
    std::vector<uint32_t> q;
    for (uint32_t s = 0; s < T; ++s) {
      if (keep[s] || comp[s] >= 0) continue;
      q.assign(1, s), comp[s] = (int)s;
      double a = 0, L2 = 0;
      for (size_t i = 0; i < q.size(); ++i) {
        uint32_t t = q[i];
        a += area[t];
        float L = faceSize.size() == T ? faceSize[t] : 0.01f;
        L2 = std::max(L2, double(L) * L);
        for (int k = 0; k < 3; ++k)
          if (int64_t u = across(t, k); u >= 0 && !keep[u] && comp[u] < 0) comp[u] = (int)s, q.push_back((uint32_t)u);
      }
      if (a < 1.0 * L2)
        for (uint32_t t : q) keep[t] = 1;
    }
  }
  out.hidden = out.backs = 0;
  for (uint32_t f = 0; f < T; ++f) {
    if (keep[f]) ++out.kept, out.keptArea += area[f];
    else {
      out.hiddenArea += area[f];
      if (vis[f] < 0.02f) ++out.hidden;
      else ++out.backs;
    }
  }
  return out;
}

OutsideOnly outsideFaces(const Mesh& high, const Bvh& bvh, float quadSize, float thinner, std::vector<uint8_t>& leftOut) {
  std::vector<glm::uvec3> tri(high.tris.size());
  for (size_t t = 0; t < tri.size(); ++t)
    tri[t] = {high.loopVert[high.tris[t].x], high.loopVert[high.tris[t].y], high.loopVert[high.tris[t].z]};
  std::vector<char> keep;
  std::vector<float> size(tri.size(), quadSize);
  OutsideOnly tris = outsideOnly(high.positions, tri, high, bvh, size, thinner, keep), out;
  out.hidden = tris.hidden, out.backs = tris.backs;
  leftOut.assign(high.faceCount(), 1);
  for (size_t t = 0; t < tri.size(); ++t)
    if (keep[t]) leftOut[high.triFace[t]] = 0;
  for (uint32_t f = 0; f < high.faceCount(); ++f) {
    double a = high.faceArea3D(f);
    if (!leftOut[f]) ++out.kept, out.keptArea += a;
    else out.hiddenArea += a;
  }
  return out;
}

}  // namespace patina::retopo
