// GLSL for the world, the sky and the HUD. Written in the common subset of GLSL 3.30 and
// GLSL ES 3.00; each platform puts its own #version (and precision) line in front.
//
// Frame uniforms uF[i]:
//   0 camera position, time        1 sun (or moon) direction, night 0..1
//   2 sun colour, fog density      3 sky ambient, exposure
//   4 ground ambient, wetness      5 fog tint, street lights 0..1
//   6 horizon colour, cloud cover  7 zenith colour, -
//   8 flash (explosions) colour, - 9 -
// Materials (vertex attribute): see MAT_* in render3d.h.

#include "render3d.h"

#define COMMON                                                                                      \
    "uniform vec4 uF[10];\n"                                                                        \
    "float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }\n"         \
    "float noise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);\n"        \
    "  return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)),\n"    \
    "             hash(i + vec2(1.0, 1.0)), f.x), f.y); }\n"                                       \
    "float fbm(vec2 p) { float s = 0.0, a = 0.5; for (int i = 0; i < 4; i++) {\n"                  \
    "  s += a * noise(p); p *= 2.03; a *= 0.5; } return s; }\n"                                    \
    "vec3 skyColor(vec3 d, bool clouds) {\n"                                                        \
    "  vec3 sun = uF[1].xyz; float night = uF[1].w;\n"                                             \
    "  float h = clamp(d.y, 0.0, 1.0);\n"                                                          \
    "  vec3 c = mix(uF[6].rgb, uF[7].rgb, pow(h, 0.45));\n"                                        \
    "  if (d.y < 0.0) c = mix(uF[6].rgb, uF[4].rgb * 0.5, clamp(-d.y * 4.0, 0.0, 1.0));\n"         \
    "  float s = max(dot(d, sun), 0.0);\n"                                                         \
    "  c += uF[2].rgb * (pow(s, 6.0) * 0.30 + pow(s, 48.0) * 0.6);\n"                              \
    "  if (clouds) c += uF[2].rgb * smoothstep(0.9990, 0.9996, s) * (night > 0.5 ? 2.0 : 10.0);\n"             \
    "  if (clouds && d.y > 0.01) {\n"                                                              \
    "    vec2 p = d.xz / (d.y + 0.08) * 1.6 + vec2(uF[0].w * 0.01, 0.0);\n"                        \
    "    float cl = smoothstep(1.0 - uF[6].w, 1.15 - uF[6].w * 0.6, fbm(p));\n"                    \
    "    vec3 lit = mix(vec3(1.0), uF[2].rgb * 1.4 + uF[6].rgb * 0.4, 0.6) * (0.25 + 0.75 * (1.0 - night * 0.85));\n" \
    "    float edge = pow(s, 3.0);\n"                                                              \
    "    vec3 cc = mix(uF[3].rgb * 1.6, lit, 0.55 + edge * 0.45);\n"                               \
    "    c = mix(c, cc, cl * smoothstep(0.01, 0.12, d.y) * 0.9);\n"                                \
    "  }\n"                                                                                        \
    "  if (night > 0.0 && d.y > 0.0) {\n"                                                          \
    "    vec2 g = floor(d.xz / (d.y + 0.3) * 300.0);\n"                                            \
    "    c += vec3(step(0.9975, hash(g)) * night * 0.9);\n"                                        \
    "  }\n"                                                                                        \
    "  return c;\n"                                                                                \
    "}\n"                                                                                          \
    "vec3 grade(vec3 c) {\n"                                                                       \
    "  c *= uF[3].w;\n"                                                                            \
    "  c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);\n" /* ACES fit */             \
    "  c = clamp(c, 0.0, 1.0);\n"                                                                  \
    "  float l = dot(c, vec3(0.299, 0.587, 0.114));\n"                                             \
    "  c = clamp(mix(vec3(l), c, 1.32), 0.0, 1.0);\n" /* more saturated */                         \
    "  c = c * c * (3.0 - 2.0 * c) * 0.25 + c * 0.75;\n" /* and a little more contrast */          \
    "  c = sqrt(max(c, 0.0));\n"                                                                   \
    "  return c;\n"                                                                                \
    "}\n"

const char* const SHADER_WORLD_VS =
    "layout(location = 0) in vec3 aPos;\n"
    "layout(location = 1) in vec3 aNor;\n"
    "layout(location = 2) in vec4 aCol;\n"
    "layout(location = 3) in float aMat;\n"
    "uniform mat4 uVP;\n"
    "uniform mat4 uModel;\n"
    "out vec3 vPos;\n"
    "out vec3 vNor;\n"
    "out vec4 vCol;\n"
    "out float vMat;\n"
    "void main() {\n"
    "  vec4 w = uModel * vec4(aPos, 1.0);\n"
    "  vPos = w.xyz;\n"
    "  vNor = mat3(uModel) * aNor;\n"
    "  vCol = aCol;\n"
    "  vMat = aMat;\n"
    "  gl_Position = uVP * w;\n"
    "}\n";

const char* const SHADER_WORLD_FS =
    COMMON
    "uniform vec4 uTint;\n"
    "uniform mat4 uLightVP;\n"
    "uniform highp sampler2DShadow uShadow;\n"
    "float sunShadow(vec3 p, vec3 n) {\n"
    "  vec4 l = uLightVP * vec4(p + n * 0.6, 1.0);\n"
    "  vec3 q = l.xyz / l.w * 0.5 + 0.5;\n"
    "  if (q.x < 0.0 || q.y < 0.0 || q.x > 1.0 || q.y > 1.0 || q.z > 1.0) return 1.0;\n"
    "  float s = 0.0, t = 1.0 / 2048.0;\n"
    "  s += texture(uShadow, vec3(q.xy + vec2(-t, -t), q.z - 0.0015));\n"
    "  s += texture(uShadow, vec3(q.xy + vec2( t, -t), q.z - 0.0015));\n"
    "  s += texture(uShadow, vec3(q.xy + vec2(-t,  t), q.z - 0.0015));\n"
    "  s += texture(uShadow, vec3(q.xy + vec2( t,  t), q.z - 0.0015));\n"
    "  float edge = smoothstep(0.0, 0.08, min(min(q.x, q.y), min(1.0 - q.x, 1.0 - q.y)));\n"
    "  return mix(1.0, s * 0.25, edge);\n"
    "}\n"
    "in vec3 vPos;\n"
    "in vec3 vNor;\n"
    "in vec4 vCol;\n"
    "in float vMat;\n"
    "out vec4 oCol;\n"
    "void main() {\n"
    "  int m = int(vMat + 0.5);\n"
    "  vec3 n = normalize(vNor);\n"
    "  vec3 V = normalize(uF[0].xyz - vPos);\n"
    "  vec3 L = uF[1].xyz;\n"
    "  float night = uF[1].w, wet = uF[4].w;\n"
    "  vec3 base = vCol.rgb * vCol.rgb;\n"
    "  float alpha = vCol.a * uTint.a;\n" /* sRGB-ish to linear */
    "  vec3 tint = uTint.rgb * uTint.rgb;\n"
    "  float spec = 0.0, gloss = 24.0;\n"
    "  vec3 emis = vec3(0.0);\n"
    "  float refl = 0.0;\n"
    "  if (m == 7) { base = tint * max(vCol.r, 0.2); spec = 0.8; gloss = 90.0; refl = 0.18; }\n"
    "  if (m == 4) base *= tint;\n"
    "  if (m == 1 || (m >= 12 && m <= 17)) {\n" /* facades: plaster, brick, glass, panel, industrial, stone */
    "    vec2 t = abs(n.x) > abs(n.z) ? vec2(vPos.z, vPos.y) : vec2(vPos.x, vPos.y);\n"
    "    float bld = hash(floor(vPos.xz / 96.0));\n"
    "    vec2 cell = m == 13 ? vec2(6.0, 15.8) : m == 14 ? vec2(14.0, 14.0) : m == 15 ? vec2(22.0, 32.0) : vec2(15.0, 15.8);\n"
    "    vec2 g = t / cell, f = fract(g), id = floor(g);\n"
    "    bool ground = vPos.y < 17.0 && vPos.y > 2.0;\n"
    "    if (m == 13) {\n" /* a glass curtain wall with thin mullions; offices lit floor by floor */
    "      if (f.x < 0.06 || f.y < 0.05) { base = vec3(0.32, 0.34, 0.36); spec = 0.4; }\n"
    "      else {\n"
    "        base *= 0.35; refl = 0.6; spec = 1.0; gloss = 240.0;\n"
    "        float lit = step(0.55, hash(vec2(id.y, bld * 13.0))) * step(0.35, hash(id)) * (0.4 + 0.6 * hash(id * 1.7));\n"
    "        emis = mix(vec3(0.75, 0.85, 1.0), vec3(1.0, 0.85, 0.6), step(0.6, hash(vec2(id.y, 3.0)))) * lit * night * 0.32;\n"
    "      }\n"
    "    } else {\n"
    "      vec4 w = m == 14 ? vec4(0.3, 0.7, 0.38, 0.75) : m == 15 ? vec4(0.04, 0.96, 0.74, 0.86)\n"
    "             : m == 16 ? vec4(0.36, 0.64, 0.18, 0.86) : vec4(0.28, 0.72, 0.22, 0.8);\n"
    "      bool win = f.x > w.x && f.x < w.y && f.y > w.z && f.y < w.w && vPos.y > 18.0;\n"
    "      bool frame = win && (f.x < w.x + 0.03 || f.x > w.y - 0.03 || f.y < w.z + 0.03 || f.y > w.w - 0.03 ||\n"
    "                            abs(f.x - (w.x + w.y) * 0.5) < 0.012);\n"
    "      if (ground && m != 14 && m != 15 && m != 17 && f.x > 0.12 && f.x < 0.88 && hash(vec2(id.x, 7.0) + bld) > 0.35) {\n" /* shop fronts */
    "        base = vec3(0.03, 0.035, 0.045); refl = 0.15; spec = 0.8; gloss = 120.0;\n"
    "        emis = mix(vec3(1.0, 0.7, 0.4), vec3(0.5, 0.8, 1.0), step(0.7, hash(id + 9.1))) * step(0.5, hash(id + 3.7)) * night * 0.55;\n"
    "      } else if (frame && m != 15) {\n"
    "        base = m == 12 || m == 1 || m == 17 ? vec3(0.9, 0.9, 0.88) : vec3(0.3, 0.3, 0.32);\n"
    "      } else if (win) {\n"
    "        float lit = step(0.62 + 0.2 * bld, hash(id + bld * 91.0)) * (0.5 + 0.5 * hash(id * 0.7 + 1.3));\n"
    "        base = vec3(0.04, 0.05, 0.07); refl = 0.22; spec = 0.6; gloss = 160.0;\n"
    "        vec3 warm = mix(vec3(1.0, 0.72, 0.4), vec3(0.75, 0.85, 1.0), step(0.8, hash(id * 1.3)));\n"
    "        emis = warm * lit * night * 0.75;\n"
    "      } else if (m == 12) {\n" /* brick: courses and mortar, fading to an even colour far away */
    "        float row = floor(t.y / 0.75);\n"
    "        vec2 b = vec2(fract((t.x + row * 1.15) / 2.3), fract(t.y / 0.75));\n"
    "        float near = 1.0 - smoothstep(60.0, 220.0, length(uF[0].xyz - vPos));\n"
    "        base *= mix(0.92, 0.85 + 0.25 * hash(vec2(floor((t.x + row * 1.15) / 2.3), row)), near);\n"
    "        if (b.x < 0.06 || b.y < 0.14) base = mix(base, vec3(0.62, 0.6, 0.56), 0.6 * near);\n"
    "        else base = mix(base, mix(base, vec3(0.62, 0.6, 0.56), 0.2), 1.0 - near);\n"
    "      } else if (m == 14) {\n" /* Plattenbau panels */
    "        base *= 0.92 + 0.12 * hash(id);\n"
    "        if (f.x < 0.025 || f.y < 0.025) base *= 0.7;\n"
    "      } else if (m == 15) {\n" /* corrugated cladding */
    "        base *= 0.86 + 0.14 * sin(t.x * 2.6);\n"
    "      } else if (m == 16) {\n" /* stone: ashlar courses and a ledge at each floor */
    "        base *= 0.9 + 0.15 * noise(t * 0.4);\n"
    "        if (fract(t.y / 3.2) < 0.06 || f.y < 0.05) base *= 0.78;\n"
    "      } else {\n" /* plaster: a cornice at each floor, sills under the windows */
    "        base *= 0.88 + 0.2 * noise(t * 0.35);\n"
    "        if (f.y < 0.06) base *= 0.8;\n"
    "        if (f.y > w.z - 0.06 && f.y < w.z && f.x > w.x - 0.04 && f.x < w.y + 0.04 && vPos.y > 18.0) base = mix(base, vec3(0.95), 0.5);\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "  if (m == 2) {\n"
    "    base *= 0.8 + 0.35 * noise(vPos.xz * 0.6) * noise(vPos.xz * 0.05 + 3.0);\n"
    "    spec = 0.1 + wet * 0.8; gloss = 30.0 + wet * 200.0; refl = wet * 0.35;\n"
    "  }\n"
    "  if (m == 9) {\n"
    "    vec2 f = fract(vPos.xz / 6.0);\n"
    "    base *= (min(f.x, f.y) < 0.05 ? 0.78 : 1.0) * (0.92 + 0.12 * hash(floor(vPos.xz / 6.0)));\n"
    "    spec = wet * 0.6; refl = wet * 0.2;\n"
    "  }\n"
    "  if (m == 5) base *= 0.7 + 0.55 * fbm(vPos.xz * 0.2);\n"
    "  if (m == 10) { base *= 0.75 + 0.5 * noise(vPos.xz * 0.9 + vPos.y); }\n"
    "  if (m == 6) {\n" /* roofs: flat ones mottled, sloping ones in rows of tiles */
    "    base *= 0.85 + 0.25 * noise(vPos.xz * 0.15); spec = 0.1;\n"
    "    if (n.y < 0.97) base *= 0.82 + 0.18 * step(0.3, fract(vPos.y * 0.9));\n"
    "  }\n"
    "  if (m == 8) { base = vec3(0.02, 0.03, 0.05); spec = 1.0; gloss = 200.0; refl = 0.55; }\n"
    "  if (m == 3) {\n"
    "    float tt = uF[0].w;\n"
    "    vec2 p = vPos.xz * 0.04;\n"
    "    float a = noise(p + vec2(tt * 0.3, tt * 0.2)), b = noise(p * 2.3 - vec2(tt * 0.25, -tt * 0.1));\n"
    "    n = normalize(vec3((a - 0.5) * 0.35 + (b - 0.5) * 0.2, 1.0, (b - 0.5) * 0.35));\n"
    "    vec3 r = reflect(-V, n);\n"
    "    float fres = 0.04 + 0.6 * pow(1.0 - max(dot(n, V), 0.0), 5.0);\n"
    "    vec3 deep = vec3(0.01, 0.05, 0.09);\n"
    "    vec3 c = mix(deep, skyColor(r, false), fres);\n"
    "    vec3 H = normalize(L + V);\n"
    "    c += uF[2].rgb * pow(max(dot(n, H), 0.0), 300.0) * 3.0;\n"
    "    float d = length(uF[0].xyz - vPos);\n"
    "    float fog = 1.0 - exp(-pow(d * uF[2].w, 1.6));\n"
    "    c = mix(c, skyColor(-V, false) * uF[5].rgb, fog);\n"
    "    oCol = vec4(grade(c), 1.0);\n"
    "    return;\n"
    "  }\n"
    "  if (m == 4) {\n" /* lights: headlights, lamps, signs */
    "    vec3 c = base * (1.2 + night * 3.0);\n"
    "    float d = length(uF[0].xyz - vPos);\n"
    "    float fog = 1.0 - exp(-pow(d * uF[2].w, 1.6));\n"
    "    oCol = vec4(grade(mix(c, skyColor(-V, false) * uF[5].rgb, fog * 0.7)), alpha);\n"
    "    return;\n"
    "  }\n"
    "  float ndl = max(dot(n, L), 0.0);\n"
    "  if (ndl > 0.0) ndl *= sunShadow(vPos, n);\n"
    "  vec3 amb = mix(uF[4].rgb, uF[3].rgb, n.y * 0.5 + 0.5);\n"
    "  float ao = 1.0;\n"
    "  if (m == 1 || m >= 11) ao = clamp(0.5 + vPos.y / 70.0, 0.5, 1.0);\n"
    "  vec3 c = base * (amb * ao + uF[2].rgb * ndl);\n"
    "  vec3 H = normalize(L + V);\n"
    "  c += uF[2].rgb * spec * pow(max(dot(n, H), 0.0), gloss) * ndl;\n"
    "  if (refl > 0.0) {\n"
    "    float fres = refl + (1.0 - refl) * pow(1.0 - max(dot(n, V), 0.0), 5.0) * 0.6;\n"
    "    c = mix(c, skyColor(reflect(-V, n), false) * 0.8, fres * refl * 1.5);\n"
    "  }\n"
    "  c += emis;\n"
    "  c += uF[8].rgb * max(n.y, 0.3);\n" /* explosions light everything up */
    "  float d = length(uF[0].xyz - vPos);\n"
    "  float fog = 1.0 - exp(-pow(d * uF[2].w, 1.6));\n"
    "  c = mix(c, skyColor(-V, false) * uF[5].rgb, fog);\n"
    "  oCol = vec4(grade(c), alpha);\n"
    "}\n";

const char* const SHADER_SKY_VS =
    "out vec2 vNdc;\n"
    "void main() {\n"
    "  vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);\n"
    "  vNdc = p;\n"
    "  gl_Position = vec4(p, 0.9999, 1.0);\n"
    "}\n";

const char* const SHADER_SKY_FS =
    COMMON
    "uniform mat4 uInvVP;\n"
    "in vec2 vNdc;\n"
    "out vec4 oCol;\n"
    "void main() {\n"
    "  vec4 p = uInvVP * vec4(vNdc, 1.0, 1.0);\n"
    "  vec3 d = normalize(p.xyz / p.w - uF[0].xyz);\n"
    "  oCol = vec4(grade(skyColor(d, true)), 1.0);\n"
    "}\n";

const char* const SHADER_UI_VS =
    "out vec2 vUv;\n"
    "void main() {\n"
    "  vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);\n"
    "  vUv = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5);\n"
    "  gl_Position = vec4(p, 0.0, 1.0);\n"
    "}\n";

// The HUD texture is premultiplied; a soft vignette darkens the corners of the scene.
const char* const SHADER_UI_FS =
    "uniform sampler2D uTex;\n"
    "in vec2 vUv;\n"
    "out vec4 oCol;\n"
    "void main() {\n"
    "  vec4 u = texture(uTex, vUv);\n"
    "  vec2 q = vUv - 0.5;\n"
    "  float vig = smoothstep(0.35, 0.85, length(q * vec2(1.0, 0.8))) * 0.45;\n"
    "  oCol = vec4(u.rgb, u.a + (1.0 - u.a) * vig);\n"
    "}\n";

// The shadow map only needs depth.
const char* const SHADER_SHADOW_VS =
    "layout(location = 0) in vec3 aPos;\n"
    "uniform mat4 uVP;\n"
    "uniform mat4 uModel;\n"
    "void main() { gl_Position = uVP * uModel * vec4(aPos, 1.0); }\n";

const char* const SHADER_SHADOW_FS =
    "void main() {}\n";
