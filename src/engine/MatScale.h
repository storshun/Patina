#pragma once
// (1.2.25) What a material's Scale is measured against: the model's UV layout. Scale 1 lays one repeat of the pattern
// over the width of the UV square at the layout's texel density, in every mapping. It is measured on a kScaleTexels
// reference texture, not the current resolution, so a pattern keeps its size on the model when the resolution changes.
namespace patina {

struct MatScaleContext {
  float texelsPerUnit = 0.f;  // reference texels per object unit at the UV layout's density (0: no model)
  float tileRes = 0.f;        // reference texels across one UV tile (kScaleTexels)
  float viewHeight = 2.f;     // object units the screen mapping's view spans at its target
  bool valid() const { return texelsPerUnit > 0.f && tileRes > 0.f; }
};
inline constexpr float kScaleTexels = 1024.f;  // the reference texture: Scale 1 is one repeat over this many of its texels

}  // namespace patina
