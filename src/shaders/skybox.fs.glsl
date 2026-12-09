// Viewport background: dark studio blurred environment with subtle radial vignette, or clean studio gradient.
#include "common.glsl"
in vec2 vUV;
out vec4 oColor;
uniform mat4 uInvViewProj;
uniform samplerCube uEnvSpec;
uniform mat3 uEnvRot;
uniform float uBlurLod;
uniform float uExposure;
uniform float uEnvIntensity;
uniform int uMode;  // 0 env, 1 gradient
uniform vec3 uTop;
uniform vec3 uBottom;
vec3 acesFilm(vec3 x) { return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
void main() {
  vec2 centered = vUV - vec2(0.5, 0.52);
  float vig = 1.0 - smoothstep(0.18, 0.92, length(centered)) * 0.38;
  if (uMode == 1) {
    oColor = vec4(mix(uBottom, uTop, vUV.y) * vig, 1.0);
    return;
  }
  vec4 p = uInvViewProj * vec4(vUV * 2.0 - 1.0, 1.0, 1.0);
  vec4 o = uInvViewProj * vec4(vUV * 2.0 - 1.0, -1.0, 1.0);
  vec3 d = normalize(p.xyz / p.w - o.xyz / o.w);
  vec3 c = textureLod(uEnvSpec, uEnvRot * d, max(uBlurLod, 3.2)).rgb * uEnvIntensity * 0.18 + vec3(0.018, 0.020, 0.024);
  oColor = vec4(linearToSrgb(acesFilm(c * uExposure)) * vig, 1.0);
}
