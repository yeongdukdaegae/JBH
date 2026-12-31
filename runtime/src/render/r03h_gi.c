/* render/r03h_gi.c — 간접광 (opx.setIndirect): 격자의 크기와 GL 셰이더
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) · 웹은 이 글을 그대로 받아 씀 (r03g_web.c gis) */
#define GI_NX 16
#define GI_NY 8
#define GI_NZ 16
#define GI_N (GI_NX * GI_NY * GI_NZ)
#define GI_LV 2
#define GI_COL 64 /* 한 줄 = 한 번에 재고 올리는 점의 수 */
#define GI_ROW (GI_N / GI_COL) /* 단계 하나의 줄 수 */
/* 그림 한 장 (1024 × 768): 위 = 거리 (칸 16 · 점 둘이 RG · BA 를 나눠 씀) · 아래 = 받는 빛 (칸 8 · 알파 = 쓸 수 있음)
 * · 칸의 둘레 한 줄 = 이어지는 반대쪽 */
#define GI_TI 8
#define GI_TD 16
#define GI_W 1024
#define GI_HD 512
#define GI_H 768
#define GI_RAYS 64
#define GI_OFF 0.37 /* 점은 정수 자리의 벽에 걸리지 않게 비켜 놓음 */

#define GI_RT (GI_ROW * GI_LV)

static float *GIA; /* 그림 (GI_W × GI_H × 4) */
static double GI_A; /* 하늘빛 (선형) */
static int GION; /* 이 그림에 간접광을 씀 */
static unsigned char GIUP[GI_RT]; /* GPU 에 다시 올릴 줄 */
/* 셰이더 값: 단계마다 (첫 점의 자리 (칸 · 그리는 자리 기준), 1/간격) · (첫 점의 번호 % 칸 수) | (amb, A, 섞는 몫, 화면
 * 공간) | 해 | 지난 카메라 (자리 · 오른쪽 · 위 · 앞) | 지난 화면 (너비, 높이, 초점, 0) */
static float GIU[11 * 4];

#ifndef JB_WASM
#define GI_UNIT 16 /* 16 = 격자 · 17 = 화면 공간 */
#endif
static const char *GIG =
    "uniform int uGiOn; uniform sampler2D uGiT, uGiS; uniform vec4 uGi[11];\n"
    "vec2 giO(vec3 d) { d /= abs(d.x) + abs(d.y) + abs(d.z); vec2 p = d.xz; if (d.y < 0.0) p = (1.0 - abs(p.yx)) "
    "* vec2(p.x < 0.0 ? -1.0 : 1.0, p.y < 0.0 ? -1.0 : 1.0); return p * 0.5 + 0.5; }\n"
    /* 단계 하나 (r05g1 giLevel 과 같은 식) — 알파 = 쓸 몫 · 음수 = 안쪽인데 쓸 점이 없음 */
    "vec4 giV(vec4 L, vec4 M, float lv, vec3 w, vec3 n) { vec3 p = w * L.w - L.xyz + n * 0.25, "
    "e = min(p, vec3(15.0, 7.0, 15.0) - p); float ed = min(e.x, min(e.y, e.z)); if (ed <= 0.0) return vec4(0.0); "
    "vec3 b = floor(p), a = p - b, s = vec3(0.0); vec2 nu = giO(n) * 6.0 + 1.0; float sw = 0.0;\n"
    "  for (int k = 0; k < 8; k++) { float fk = float(k); vec3 c = vec3(mod(fk, 2.0), mod(floor(fk * 0.5), 2.0), "
    "floor(fk * 0.25)), q = mod(M.xyz + b + c, vec3(16.0, 8.0, 16.0)); "
    "float i = lv + (q.y * 16.0 + q.z) * 16.0 + q.x; "
    "vec4 v = texture2D(uGiT, (vec2(mod(i, 128.0), floor(i / 128.0) + 64.0) * 8.0 + nu) / vec2(1024.0, 768.0)); "
    "if (v.a < 0.5) continue;\n"
    "    vec3 d = a - c, t = mix(1.0 - a, a, c); float r = length(d), dn = -dot(d, n), "
    "f = r > 1e-4 ? 0.5 + 0.5 * dn / r : 1.0, g = t.x * t.y * t.z * (f * f + 0.05) "
    "* clamp((dn + 0.25) * 4.0, 1e-5, 1.0);\n"
    "    if (r > 1e-4) { float h = floor(i * 0.5); vec4 m4 = texture2D(uGiT, (vec2(mod(h, 64.0), floor(h / 64.0)) "
    "* 16.0 + giO(d) * 14.0 + 1.0) / vec2(1024.0, 768.0)); vec2 m = mod(i, 2.0) > 0.5 ? m4.ba : m4.rg; "
    "if (r > m.x) { float z = min(8e-3, abs(m.y - m.x * m.x) + 1e-3), x = r - m.x, "
    "y = max(0.0, z / (z + x * x) * 1.4 - 0.4), l = 1.0 + 2000.0 * x * x; g *= max(y * y * y, 1e-4 / (l * l)); } }\n"
    "    g = max(g, 1e-12); s += v.rgb * g; sw += g; }\n"
    "  if (sw <= 0.0) return vec4(0.0, 0.0, 0.0, -1.0); return vec4(s / sw, min(ed, 1.0)); }\n"
    /* 받는 간접광 (선형) — 화면 공간 몫이 있으면 가까운 물체에 가린 만큼 빼고 그 물체의 빛으로 */
    "vec3 giG(vec3 w, vec3 n) { vec4 a = giV(uGi[0], uGi[1], 0.0, w, n), "
    "b = a.w < 1.0 ? giV(uGi[2], uGi[3], 2048.0, w, n) : vec4(0.0); vec3 g = vec3(uGi[4].y); "
    "if (a.w > 0.0 || b.w >= 0.0) { g = mix(g, b.rgb, max(b.w, 0.0)); g = mix(g, a.rgb, max(a.w, 0.0)); }\n"
    "  if (uGi[4].w > 0.5) { vec3 d = w - uGi[6].xyz; float z = dot(d, uGi[9].xyz); if (z > 0.05) { "
    "vec2 q = vec2(dot(d, uGi[7].xyz), dot(d, uGi[8].xyz)) * uGi[10].z / (z * uGi[10].xy) + 0.5; "
    "vec2 k = smoothstep(vec2(0.0), vec2(0.03), min(q, 1.0 - q)); if (k.x * k.y > 0.0) { "
    "vec4 s = texture2D(uGiS, q) * k.x * k.y; g = g * (1.0 - min(s.a, 1.0)) + s.rgb; } } }\n"
    "  return mix(vec3(uGi[4].y), g, uGi[4].z); }\n"
    "float giT0(vec3 n) { return uGi[4].x + (1.0 - uGi[4].x) * max(0.0, dot(n, uGi[5].xyz)); }\n"
    /* 예전 빛 T (감마) 로 칠한 색에 곱할 값 */
    "vec3 giK(vec3 w, vec3 n, vec3 T) { return pow(max(1.0 + (giG(w, n) - uGi[4].y) "
    "/ pow(max(T, 0.02), vec3(2.2)), 0.0), vec3(1.0 / 2.2)); }\n";
/* 흘려 그리는 삼각형은 optix 빛이 꼭짓점 색에 이미 들어 있음 → 그 몫을 다시 셈 */
static const char *GIG1 =
    "uniform int uGiN; uniform vec4 uGiLp[16], uGiLc[16], uGiLd[16];\n"
    "vec3 giLc(vec3 w, vec3 n) { vec3 lc = vec3(0.0); for (int k = 0; k < 16; k++) { if (k >= uGiN) break; "
    "vec3 d = uGiLp[k].xyz - w; float dd = dot(d, d); if (dd > uGiLp[k].w) continue; "
    "float dl = sqrt(dd), f = dl < 1e-6 ? 1.0 : max(0.0, dot(n, d) / dl), kk = 1.0 - dd / uGiLp[k].w; "
    "f *= 2.4 * uGiLc[k].w / (1.0 + dd / (16.0 * uGiLc[k].w)) * kk * kk; "
    "if (uGiLd[k].w > -1.5 && dl > 1e-6) f *= smoothstep(uGiLd[k].w, cos(acos(uGiLd[k].w) * 0.7), "
    "-dot(d, uGiLd[k].xyz) / dl); lc += f * uGiLc[k].rgb; } return lc; }\n";
