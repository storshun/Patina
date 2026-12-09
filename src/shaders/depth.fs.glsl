// Depth-only pass (color writes disabled by the caller)
flat in uint vFlags;
out vec4 oColor;
uniform uint uLockFlag;  // (1.2.25) != 0: only the faces of the part the stroke is kept inside hide anything
void main() {
  if ((vFlags & 32u) != 0u) discard;  // (1.2) a hidden face set's faces hide nothing
  if (uLockFlag != 0u && (vFlags & uLockFlag) == 0u) discard;
  oColor = vec4(1.0);
}
