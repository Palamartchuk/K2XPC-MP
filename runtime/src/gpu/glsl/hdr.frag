#version 450
// HDR (hdr.cpp): the finished picture for a screen in HDR10. What is not brighter than KNEE looks as it does without HDR: gamma 2.2, white at the brightness of the desktop's white. Only what shines in
// the scene goes on from there up to the screen's peak, all three colours by the same factor, so no hue changes. Where the HUD lies over the scene (its cover is in alpha) nothing is made brighter.
layout(push_constant) uniform P { ivec2 at; ivec2 size; vec4 src; vec4 light; }; // at, size: where the picture lies on the screen; src.xy: how large it is in its image, in pixels, src.z: SATURATION; light: white in nits, peak / white, 1: alpha is the HUD's cover (0: no scene, a menu or a film), noise's place
layout(set = 1, binding = 0) uniform sampler2D tex;
layout(location = 0) out vec4 o;
const float KNEE = 0.6, CURVE = 3.0;
const vec3 LUMA = vec3(0.2126, 0.7152, 0.0722);
const mat3 TO_2020 = mat3(0.6274, 0.0691, 0.0164, 0.3293, 0.9195, 0.0880, 0.0433, 0.0114, 0.8956); // BT.709's colours in BT.2020, by columns
float shine(vec3 c) { return 0.5 * dot(c, LUMA) + 0.5 * max(c.r, max(c.g, c.b)); } // a red or blue lamp shines as well, though its brightness alone is low
vec3 pq(vec3 nits) { vec3 p = pow(nits / 10000.0, vec3(0.1593017578125)); return pow((0.8359375 + 18.8515625 * p) / (1.0 + 18.6875 * p), vec3(78.84375)); } // SMPTE ST 2084
void main() {
  vec4 t = textureLod(tex, clamp((gl_FragCoord.xy - vec2(at)) / vec2(size) * src.xy, vec2(0.5), src.xy - 0.5) / vec2(textureSize(tex, 0)), 0.0); vec3 c = t.rgb;
  if (src.z != 1.0) { // as in saturation.frag
    float y = dot(c, LUMA); vec3 d = (c - y) * src.z, room = mix(vec3(1.0 - y), vec3(y), lessThan(d, vec3(0.0))) / max(abs(d), vec3(1e-6)); c = y + d * min(1.0, min(room.x, min(room.y, room.z)));
  }
  float gain = 1.0;
  if (light.z != 0.0) {
    float open = 1.0 - t.a, v = shine(c);
    // The picture has 256 steps, which the curve pulls apart: half a step of noise each way, only where it does, keeps a bright sky smooth
    float n = fract(52.9829189 * fract(dot(gl_FragCoord.xy + light.w * vec2(47.0, 17.0), vec2(0.06711056, 0.00583715)))) - 0.5; c = clamp(c + n / 255.0 * open * smoothstep(KNEE, KNEE + 0.2, v), 0.0, 1.0);
    gain += (light.y - 1.0) * open * pow(max(shine(c) - KNEE, 0.0) / (1.0 - KNEE), CURVE);
  }
  o = vec4(pq(max(TO_2020 * pow(c, vec3(2.2)), 0.0) * light.x * gain), 1.0);
}
