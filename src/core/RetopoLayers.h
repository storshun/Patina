#pragma once
// Retopology, 1.2.21 (Outside only): the quads cover what is seen from outside the model. Generated models
// (TRELLIS, Pixal3D...) are often a thin shell all round: every surface is two walls a few millimeters apart,
// the inside one never seen. And a layer lying on another surface (a tie over a shirt, a collar flap, a
// skirt's front over the legs) is a thin sheet whose back faces what it lies on. Covered whole, the hidden
// walls take half the quads, and where front and back are closer than a quad, QuadriFlow's grid runs
// round the edge within one quad and takes them as one: the layer folds flat into the surface beside it
// and its colors tear in the bake. Left out, each layer is one open sheet the quads follow on their own.
#include <cstdint>
#include <vector>

#include "core/Math.h"

namespace patina {
struct Mesh;
class Bvh;
}

namespace patina::retopo {

struct OutsideOnly {
  size_t hidden = 0;     // triangles left out: seen from nowhere outside (the inside of a hollow model)
  size_t backs = 0;      // triangles left out: a layer's back, hidden against what it lies on
  size_t kept = 0;
  double hiddenArea = 0, keptArea = 0;
};

// (1.2.21) Which working triangles the quads should cover: those seen from outside the model. A triangle
// is seen when some of the rays out from it (over its half of the sky) leave the model. A hollow model's
// inside (generated models are often a thin shell all round) is seen from nowhere; a layer's back (the
// inner wall of a collar flap or a skirt lying over the legs) less than its front
// just in front of it (closer than `thinner` quads): both are left out, so each layer is one sheet the
// quads cover on its own. keep: per triangle, 1 to keep. faceSize: per triangle the quads' size there.
OutsideOnly outsideOnly(const std::vector<vec3>& pos, const std::vector<glm::uvec3>& tri, const Mesh& high, const Bvh& bvh,
                        const std::vector<float>& faceSize, float thinner, std::vector<char>& keep);

// The same over the high-poly's own faces, with quads of size quadSize: leftOut, per face, 1 where it is left out
// (a face is left out when all its triangles are). kept counts faces; hidden and backs, triangles.
OutsideOnly outsideFaces(const Mesh& high, const Bvh& bvh, float quadSize, float thinner, std::vector<uint8_t>& leftOut);

}  // namespace patina::retopo
