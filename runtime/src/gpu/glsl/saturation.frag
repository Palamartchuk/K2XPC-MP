#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// SATURATION (saturation.cpp): the picture as it goes to the screen, scaled as the blit it stands in for would, its colours stronger or weaker. aa: the top left corner on the screen, flags and bit: the size there;
// color.xy: the size of what is shown of the image, in its pixels, color.z: 1 leaves the colours as they are, 0 is grey. The brightness (BT.709) stays. color.w: 1 hands alpha on (hdr.cpp).
layout(set = 1, binding = 0) uniform sampler2D src;
layout(location = 0) out vec4 o;
void main() {
  vec2 at = (gl_FragCoord.xy - vec2(aa)) / vec2(flags, bit) * color.xy;
  vec4 t = textureLod(src, clamp(at, vec2(0.5), color.xy - 0.5) / vec2(textureSize(src, 0)), 0.0); vec3 c = t.rgb;
  float y = dot(c, vec3(0.2126, 0.7152, 0.0722));
  vec3 d = (c - y) * color.z; // a colour the screen cannot show is not cut off channel by channel, which would change its hue and brightness, but taken only as far as it goes
  vec3 room = mix(vec3(1.0 - y), vec3(y), lessThan(d, vec3(0.0))) / max(abs(d), vec3(1e-6));
  o = vec4(y + d * min(1.0, min(room.x, min(room.y, room.z))), color.w != 0.0 ? t.a : 1.0);
}
