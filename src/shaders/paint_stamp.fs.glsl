// Accumulates brush dabs into the per-stroke coverage mask (texture space).
// Blend state: glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR) -> a' = s + a(1-s)
#include "common.glsl"

in vec3 vPos;
in vec3 vNormal;
in vec4 vTangent;
in vec2 vUV;
in vec4 vAux;
flat in uint vFlags;
flat in uint vFace;

layout(location = 0) out vec4 oMask;
layout(location = 1) out vec2 oRibbon;  // (1.2.16) the material follows the stroke: along / across it, pixels
layout(location = 2) out float oRibbonDist;  // (1.2.17) ... and how far the texel is from that place on the path

#define MAX_STAMPS 64
uniform int uMode;            // 0 screen projection, 1 3D surface sphere, 2 UV space, 3 face-flag fill, 4 mirror copies
                              // on the surface (1.2.25)
uniform int uStampCount;
uniform vec4 uStampA[MAX_STAMPS];  // screen/uv: xy center, z radius, w angle | surface: xyz center, w radius
uniform vec4 uStampB[MAX_STAMPS];  // x flow, y roundness, z angle (surface), w unused
uniform vec4 uStampN[MAX_STAMPS];  // surface: brush normal xyz
uniform sampler2D uAlpha;
uniform float uHardness;      // 0 soft .. 1 hard
uniform int uAlphaIsRound;    // 1 = procedural round falloff only

// screen mode
uniform mat4 uViewProj;       // object -> clip of the painting camera
uniform vec3 uCamPos;         // object space
uniform vec2 uViewport;       // pixels
uniform sampler2D uDepth;     // viewport depth buffer of the painting camera
uniform float uNear;
uniform float uFar;
uniform int uOrtho;
uniform float uPixelWorld;    // world size of one pixel at distance 1 (persp) or absolute (ortho)
// (1.2.25) Paint hidden surfaces, the same for the Screen and Surface brushes: uCamTests 1 = surfaces hidden from the
// camera by more than uFoldDepth take no paint (object units). 0: only what it sees, and nothing turned away from it;
// more = Behind folds, both sides within that depth. 0 = Through: everything under the brush. A surface stroke's mirror copies the camera
// can't see have no camera tests: they keep to the surfaces facing their own brush normal.
uniform int uCamTests;
uniform float uFoldDepth;
uniform float uAngleFalloff;  // Edge fade: 0 = none; otherwise cos of the grazing limit
uniform uint uFillFlag;
uniform uint uLockFlag;       // != 0: only faces with this loop flag (topology / island lock)
uniform int uRibbon;          // (1.2.16) 1: oRibbon gets the texel's place on the stroke
uniform sampler2D uRibbonPrev;  // (1.2.17) the ribbon so far (the texture written: read before the write, own texel)
uniform sampler2D uRibbonDistPrev;
uniform vec4 uStampP[MAX_STAMPS];  // (1.2.18) the ribbon: the dab's segment of the path, its start xyz and along

float linearDepth(float d) {
  if (uOrtho == 1) return uNear + d * (uFar - uNear);
  float z = d * 2.0 - 1.0;
  return 2.0 * uNear * uFar / (uFar + uNear - z * (uFar - uNear));
}

// the camera tests of a surface point (object space): the weight it takes (Edge fade), < 0 when it takes no paint
float cameraWeight(vec3 pos, vec3 N) {
  vec4 clip = uViewProj * vec4(pos, 1.0);
  if (clip.w <= 0.0) return -1.0;
  vec3 ndc = clip.xyz / clip.w;
  vec3 V = uOrtho == 1 ? normalize(uCamPos) : normalize(uCamPos - pos);
  float ndv = dot(N, V);
  float w = 1.0;
  if (uAngleFalloff > 0.0) w = smoothstep(uAngleFalloff, min(uAngleFalloff + 0.25, 1.0), abs(ndv));
  if (uCamTests == 0) return w;
  // only what the camera sees: nothing turned away from it. Behind folds: a fold's far side is turned away (the half of
  // a pleat that leans back), so both sides, within the depth
  if (uFoldDepth <= 0.0 && ndv <= 0.0) return -1.0;
  if (any(greaterThan(abs(ndc.xy), vec2(1.0)))) return w;  // (off screen: nothing there hides it)
  float sceneD = linearDepth(texture(uDepth, ndc.xy * 0.5 + 0.5).r);
  float selfD = linearDepth(ndc.z * 0.5 + 0.5);
  float footprint = (uOrtho == 1 ? uPixelWorld : uPixelWorld * selfD) * 3.0 / max(abs(ndv), 0.15);
  if (selfD > sceneD + max(footprint, selfD * 0.002) + uFoldDepth) return -1.0;
  return w;
}

float dab(vec2 d, float angle, float roundness) {
  // d: offset from the dab center in units of radius
  d = rot2(-angle) * d;
  d.y /= max(roundness, 0.01);
  float r = length(d);
  if (r >= 1.0) return 0.0;
  float edge = clamp(uHardness, 0.0, 0.999);
  float fall = 1.0 - smoothstep(edge, 1.0, r);
  if (uAlphaIsRound == 1) return fall;
  float a = texture(uAlpha, d * 0.5 + 0.5).r;
  return a * fall;
}

float accumulateScreen(vec2 sp) {
  float keep = 1.0;
  for (int i = 0; i < uStampCount; ++i) {
    vec4 A = uStampA[i];
    vec4 B = uStampB[i];
    vec2 d = (sp - A.xy) / A.z;
    if (dot(d, d) >= 1.0 / max(B.y * B.y, 1e-4) + 1.0) continue;
    keep *= 1.0 - clamp(dab(d, A.w, B.y) * B.x, 0.0, 1.0);
  }
  return 1.0 - keep;
}

// (1.2.17) the texel's place on the stroke's center line: along = how far along the path its nearest point is, across =
// how far to the side. Each dab carries its segment of the path from the dab before (uStampP: the start and its along;
// a path's first dab, a short one behind it the way the stroke goes). The nearest segment wins, the value already here
// included, so the pattern runs on smoothly round a turn (the latest dab's own frame made a step at every dab). A
// segment much further along than the value here is the stroke coming back over it: that one wins. (1.2.18) In all
// three modes: q and the path in screen pixels, object space on the surface (sides in the brush's plane), or UV.
void ribbon(vec3 q) {
  ivec2 at = ivec2(gl_FragCoord.xy);
  vec2 cur = texelFetch(uRibbonPrev, at, 0).rg;
  bool have = cur.x < 1e29;
  float bestD = have ? texelFetch(uRibbonDistPrev, at, 0).r : 1e30;
  for (int i = 0; i < uStampCount; ++i) {
    bool surface = uMode == 1 || uMode == 4;
    vec3 b = surface ? uStampA[i].xyz : vec3(uStampA[i].xy, 0.0);
    float radius = surface ? uStampA[i].w : uStampA[i].z;
    vec3 a = uStampP[i].xyz;
    float a0 = uStampP[i].w;
    vec3 ab = b - a;
    float len = length(ab);
    if (len < 1e-9) continue;
    vec3 dir = ab / len;
    vec3 side = surface ? cross(normalize(uStampN[i].xyz), dir) : vec3(-dir.y, dir.x, 0.0);
    float tr = dot(q - a, dir), t = clamp(tr, 0.0, len);
    float d = length(q - (a + dir * t));
    if (d > radius * 1.5 / max(uStampB[i].y, 0.05)) continue;  // (not this dab's)
    // past the segment's end the pattern runs on (a later segment, nearer, takes over as the stroke goes on); before
    // the path's first segment too, so its start is no stretched stripe either
    float along = a0 + (a0 < 0.0 ? tr : max(t, tr));
    float across = dot(q - a, side);
    if (!have || d < bestD || along - cur.x > 3.0 * radius) {
      cur = vec2(along, across);
      bestD = d;
      have = true;
    }
  }
  oRibbon = have ? cur : vec2(1e30);
  oRibbonDist = have ? min(bestD, 60000.0) : 60000.0;
}

void main() {
  vec3 rq = vec3(0.0);  // (screen mode: the texel's place on screen, for the ribbon)
  if ((vFlags & 32u) != 0u) discard;  // (1.2) a hidden face set's faces take no paint
  if (uLockFlag != 0u && (vFlags & uLockFlag) == 0u) discard;
  float s = 0.0;
  if (uMode == 3) {
    s = (vFlags & uFillFlag) != 0u ? 1.0 : 0.0;
  } else if (uMode == 2) {
    float keep = 1.0;
    for (int i = 0; i < uStampCount; ++i) {
      vec4 A = uStampA[i];
      vec4 B = uStampB[i];
      vec2 d = (vUV - A.xy) / A.z;
      keep *= 1.0 - clamp(dab(d, A.w, B.y) * B.x, 0.0, 1.0);
    }
    s = 1.0 - keep;
  } else if (uMode == 1 || uMode == 4) {
    // (1.2.25) 1: the Surface brush, under the camera tests as the Screen brush is; 4: a screen or surface stroke's
    // mirror copies on the surface the camera may not see: only the surfaces facing their own brush normal
    vec3 N = normalize(vNormal);
    float camW = 1.0;
    if (uMode == 1) {
      camW = cameraWeight(vPos, N);
      if (camW <= 0.0) discard;
    }
    float keep = 1.0;
    for (int i = 0; i < uStampCount; ++i) {
      vec4 A = uStampA[i];
      vec4 B = uStampB[i];
      vec3 bn = normalize(uStampN[i].xyz);
      vec3 off = vPos - A.xyz;
      float r = A.w;
      if (dot(off, off) > r * r) continue;
      float facing = dot(N, bn);
      if (uMode == 4 && facing <= 0.05) continue;
      // brush plane frame
      vec3 up = abs(bn.y) < 0.99 ? vec3(0, 1, 0) : vec3(1, 0, 0);
      vec3 tx = normalize(cross(up, bn));
      vec3 ty = cross(bn, tx);
      vec2 d = vec2(dot(off, tx), dot(off, ty)) / r;
      float a = dab(d, B.z, B.y) * (uMode == 4 ? smoothstep(0.05, 0.35, facing) : 1.0);
      keep *= 1.0 - clamp(a * B.x, 0.0, 1.0);
    }
    s = (1.0 - keep) * camW;
  } else {
    vec4 clip = uViewProj * vec4(vPos, 1.0);
    if (clip.w <= 0.0) discard;
    vec3 ndc = clip.xyz / clip.w;
    if (any(greaterThan(abs(ndc.xy), vec2(1.02)))) discard;
    vec2 sp = (ndc.xy * 0.5 + 0.5) * uViewport;
    rq = vec3(sp, 0.0);
    // facing, visibility against the viewport depth buffer, Edge fade
    float facingW = cameraWeight(vPos, normalize(vNormal));
    if (facingW <= 0.0) discard;
    // 2x2 supersampling inside the texel footprint for clean edges
    vec2 dx = dFdx(sp) * 0.25, dy = dFdy(sp) * 0.25;
    if (length(dx) + length(dy) > 4.0) {
      s = accumulateScreen(sp);
    } else {
      s = 0.25 * (accumulateScreen(sp + dx + dy) + accumulateScreen(sp - dx + dy) +
                  accumulateScreen(sp + dx - dy) + accumulateScreen(sp - dx - dy));
    }
    s *= facingW;
  }
  if (s <= 0.0) discard;
  oMask = vec4(s);
  if (uRibbon == 1) ribbon(uMode == 1 || uMode == 4 ? vPos : uMode == 2 ? vec3(vUV, 0.0) : rq);
}
