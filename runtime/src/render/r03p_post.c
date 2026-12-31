/* render/r03p_post.c — 화면 후처리 (GL · WebGL2 같은 셰이더 글 · render.c 의 r03f · r03g 가 포함)
 *   차례: 빛줄기 (opx.setGodRay) → 시간 누적 계단 없애기 (oje.setAntiAliasing(2)) → 초점 흐림 (oje.setFocus) → 움직임
 *     흐림 (oje.setMotionBlur)
 *         → 블룸 → 톤매핑 → FXAA (oje.setAntiAliasing(1))
 *   움직임 = 깊이로 되살린 자리를 지난 프레임의 카메라로 다시 비춤 · 움직인 물체 (여덟 개까지 · 화면에서 큰 것부터)
 *     는 그 물체의 상자 안 자리를 지난 프레임의 물체 자세로
 *   px_* = 얇은 그리기 층 (네이티브 = 아래 · 웹 = wasm/jbw/) — 무엇을 어떤 차례로 그릴지는 여기 C 한 곳에서 정함 */
enum {
    PX_GOD,
    PX_GODC,
    PX_TAA,
    PX_COPY,
    PX_COC,
    PX_GATH,
    PX_DOFC,
    PX_VEL,
    PX_MB,
    PX_FXAA,
    PX_LZG,
    PX_LZU,
    PX_LZB,
    PX_LZC,
    PX_WTR,
    PX_SGI,
    PX_SGB,
    PX_NP
};

/* 판: 화면 사본 · 빛줄기 (반) · 누적 두 장 · 초점 (반) 두 장 · 속도 (반) · 마지막 그림 */
enum {
    PXT_S,
    PXT_G,
    PXT_H0,
    PXT_H1,
    PXT_C,
    PXT_B,
    PXT_V,
    PXT_F,
    PXT_LG,
    PXT_LB,
    PXT_LH,
    PXT_SI,
    PXT_SJ,
    PXT_GI,
    PXT_N,
    PXT_NONE = -1,
    PXT_DEPTH = 100,
    PXT_SHADOW = 101
};

#define PX_SCR (-1)
#define PX_OBJ 8
static const char *PX_COM =
    /* uV: 0 = 그리는 판 (너비 · 높이 · 1/너비 · 1/높이) · 1 = 깊이 A · B · 초점 거리 (px) · 잡음 · 2 = 화면 (너비 ·
     * 높이 · 1/) · 3 ~ 5 = 지난 카메라로 · 6 = 물체 수 */
    "uniform vec4 uV[32], uO[48];\n"
    "float lz(float d) { return uV[1].y / ((2.0 * d - 1.0) - uV[1].x); }\n"
    "vec3 vpos(vec2 uv, float d) { float z = lz(d); if (d >= 0.99999) z *= 1e4; "
    "return vec3((uv - 0.5) * uV[2].xy / uV[1].z * z, z); }\n"
    "float ign(vec2 p) { return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))) + uV[1].w); }\n"
    "vec2 prevUV(vec2 uv, float d) { vec4 v = vec4(vpos(uv, d), 1.0); vec3 p = vec3(dot(uV[3], v), dot(uV[4], v), dot(uV[5], v));\n"
    "  for (int k = 0; k < 8; k++) { if (float(k) >= uV[6].x) break; "
    "vec3 b = abs(vec3(dot(uO[k * 6], v), dot(uO[k * 6 + 1], v), dot(uO[k * 6 + 2], v))); "
    "if (max(b.x, max(b.y, b.z)) <= 1.0) { "
    "p = vec3(dot(uO[k * 6 + 3], v), dot(uO[k * 6 + 4], v), dot(uO[k * 6 + 5], v)); break; } }\n"
    "  if (p.z < 1e-3) return vec2(-9.0); return p.xy / p.z * uV[1].z * uV[2].zw + 0.5; }\n";
static const char *PX_FS[PX_NP] = {
    /* 빛줄기: 시선을 따라 32 걸음 — 걸음마다 해 그림자 지도에서 빛이 닿는지 · 7 = 눈 · 8 ~ 10 = 카메라 축 · 11 ~ 14 =
     * 그림자 축 · 해 쪽 · 15 ~ 20 = 지도 세 장 (자리 · 초점 거리 · 가운데 · 반지름) · 21 = 칸 · 1/지도 · 세기 · 22 =
     * 깊이 식 · 재는 거리 */
    "float sm(vec3 w, vec4 E, vec2 o) { vec3 d = w - E.xyz; float cz = dot(d, uV[13].xyz); "
    "vec2 p = vec2(dot(d, uV[11].xyz), dot(d, uV[12].xyz)) * E.w / cz + 0.5 * uV[21].x; "
    "if (min(p.x, p.y) < 1.0 || max(p.x, p.y) > uV[21].x - 1.0) return 1.0;\n"
    "  return (uV[22].y / cz + uV[22].x + 1.0) * 0.5 <= TX(uB, (p + o) * uV[21].yz).r + 2e-5 ? 1.0 : 0.0; }\n"
    "bool ins(vec3 w, vec4 C) { vec3 h = w - C.xyz; return C.w > 0.0 && length(h - uV[14].xyz * dot(h, uV[14].xyz)) < C.w * 0.95; }\n"
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw; float d = TX(uA, uv).r; vec3 v = vpos(uv, d); "
    "vec3 r = uV[8].xyz * v.x + uV[9].xyz * v.y + uV[10].xyz * v.z; float L = length(r); r /= L; "
    "float z0 = lz(d); L = min(L, uV[22].z);\n"
    "  vec2 g4 = mod(floor(gl_FragCoord.xy), 4.0); "
    "float a = 0.0, j = fract((g4.x * 4.0 + g4.y) * 0.4375 + 0.03125 + uV[1].w), t0 = 0.0; "
    "for (int i = 0; i < 32; i++) { float q = (float(i) + 1.0) / 32.0, t1 = L * q * q, t = mix(t0, t1, "
    "j); vec3 w = uV[7].xyz + r * t; float s = 1.0;\n"
    "    if (ins(w, uV[18])) s = sm(w, uV[17], vec2(uV[21].x, 0.0)); "
    "else if (ins(w, uV[16])) s = sm(w, uV[15], vec2(0.0)); "
    "else if (ins(w, uV[20])) s = sm(w, uV[19], vec2(0.0, uV[21].x)); a += s * (t1 - t0); t0 = t1; }\n"
    "  float c = dot(r, uV[14].xyz), h = 0.51 / pow(max(1.49 - 1.4 * c, 1e-3), 1.5); "
    "float p = 0.4 + 0.6 * min(h / 3.0, 2.5), m = min(0.85, 0.3 * p * uV[21].w); "
    "a = m * (1.0 - exp(-a * 0.16 * p * uV[21].w / m));\n"
    "  float ez = clamp(log2(z0 + 1.0) / 14.0, 0.0, 0.999) * 255.0; OUT = vec4(a, floor(ez) / 255.0, fract(ez), 1.0); }\n",
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw; "
    "float z = lz(TX(uB, uv).r), e0 = clamp(log2(z + 1.0) / 14.0, 0.0, 0.999) * 255.0, sw = 1e-4, "
    "sa = 0.0, nw = 1e-4, na = 0.0; vec2 S = uV[7].xy, b = floor(uv * S - 1.5);\n"
    "  for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) { "
    "vec3 t = TX(uA, (b + vec2(float(i), float(j)) + 0.5) / S).rgb; "
    "float w = max(0.0, 1.0 - abs(t.g * 255.0 + t.b - e0) * 0.8); sw += w; sa += w * t.r; nw += 1.0; "
    "na += t.r; }\n"
    "  float a = sw > 0.01 ? sa / sw : na / nw; OUT = vec4(uV[8].rgb, a); }\n",
    /* 시간 누적: 지난 그림을 움직임만큼 옮겨 와 둘레 3 × 3 의 색 범위로 자르고 섞음 · 7 = 지난 그림 있음 */
    "vec3 yc(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, "
    "vec3(-0.25, 0.5, -0.25))); }\nvec3 cy(vec3 c) { float t = c.x - c.z; "
    "return vec3(t + c.y, c.x + c.z, t - c.y); }\n"
    "vec3 his(vec2 uv) { vec2 p = uv * uV[2].xy, c = floor(p - 0.5) + 0.5, f = p - c, "
    "w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), "
    "w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f), g = w1 + w2, a = (c - 1.0) "
    "* uV[2].zw, b = (c + w2 / g) * uV[2].zw, d = (c + 2.0) * uV[2].zw;\n"
    "  vec4 s = vec4(TX(uB, vec2(b.x, a.y)).rgb, 1.0) * g.x * w0.y + vec4(TX(uB, vec2(a.x, b.y)).rgb, "
    "1.0) * w0.x * g.y + vec4(TX(uB, b).rgb, 1.0) * g.x * g.y + vec4(TX(uB, vec2(d.x, b.y)).rgb, 1.0) "
    "* w3.x * g.y + vec4(TX(uB, vec2(b.x, d.y)).rgb, 1.0) * g.x * w3.y; "
    "return max(s.rgb / s.a, vec3(0.0)); }\n"
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw, o = uV[2].zw; vec3 c = TX(uA, uv).rgb; "
    "if (uV[7].x < 0.5) { OUT = vec4(c, 1.0); return; }\n"
    "  vec3 m1 = vec3(0.0), m2 = vec3(0.0), lo = vec3(1e9), hi = vec3(-1e9); float dm = 1.0; "
    "vec2 bo = vec2(0.0); for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { "
    "vec2 q = vec2(float(x), float(y)); vec3 s = yc(TX(uA, uv + q * o).rgb); m1 += s; m2 += s * s; "
    "lo = min(lo, s); hi = max(hi, s); float d = TX(uC, uv + q * o).r; if (d < dm) { dm = d; bo = q; } }\n"
    "  vec2 w = uv + bo * o, pv = uv + prevUV(w, dm) - w; "
    "if (min(pv.x, pv.y) < 0.0 || max(pv.x, pv.y) > 1.0) { OUT = vec4(c, 1.0); return; }\n"
    "  m1 /= 9.0; vec3 sd = sqrt(max(m2 / 9.0 - m1 * m1, vec3(0.0))) * 1.25; lo = max(lo, m1 - sd); "
    "hi = min(hi, m1 + sd); vec3 h = yc(his(pv)), hc = clamp(h, lo, hi), e = yc(c); "
    "float mv = length((pv - uv) * uV[2].xy), k = mix(0.07, 0.2, clamp(mv / 8.0, 0.0, 1.0));\n"
    "  float a = k / (1.0 + max(e.x, 0.0)), b = (1.0 - k) / (1.0 + max(hc.x, 0.0)); "
    "OUT = vec4(max(cy((e * a + hc * b) / (a + b)), vec3(0.0)), 1.0); }\n",
    "void main() { OUT = vec4(TX(uA, gl_FragCoord.xy * uV[0].zw).rgb, 1.0); }\n",
    /* 초점: 7 = 초점의 깊이 · 흐림 배수 (px) · 가장 큰 반지름 (px) — 알파 = 흐림 반지름 (0.5 = 또렷 · 작으면 앞 · 크면 뒤) */
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw, h = uV[2].zw * 0.5; "
    "float z = lz(TX(uC, uv).r), c = clamp(uV[7].y * (z - uV[7].x) / z, -uV[7].z, uV[7].z);\n"
    "  OUT = vec4(min(0.25 * (TX(uA, uv + h).rgb + TX(uA, uv - h).rgb + TX(uA, uv + vec2(h.x, "
    "-h.y)).rgb + TX(uA, uv - vec2(h.x, -h.y)).rgb), vec3(64.0)), 0.5 + 0.5 * c / uV[7].z); }\n",
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw; vec4 s0 = TX(uA, uv); "
    "float M = uV[7].z, c0 = (s0.a * 2.0 - 1.0) * M, n = 1.0, fg = 0.0, "
    "an = 6.2831853 * ign(gl_FragCoord.xy); vec3 c = s0.rgb;\n"
    "  for (int i = 0; i < 48; i++) { float r = sqrt((float(i) + 0.5) / 48.0) * M, g = an + float(i) "
    "* 2.3999632; vec4 s = TX(uA, uv + vec2(cos(g), sin(g)) * r * uV[2].zw); "
    "float cs = (s.a * 2.0 - 1.0) * M, z = abs(cs); if (cs > c0) z = min(z, abs(c0) * 2.0);\n"
    "    float m = smoothstep(r - 1.5, r + 1.5, z); c += mix(c / n, s.rgb, m); n += 1.0; "
    "if (cs < -1.0) fg += m; } OUT = vec4(c / n, clamp(fg / 48.0 * 3.0, 0.0, 1.0)); }\n",
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw; "
    "float z = lz(TX(uC, uv).r), c = abs(uV[7].y * (z - uV[7].x) / z); vec2 o = uV[2].zw; "
    "vec4 b = 0.25 * (TX(uB, uv + o) + TX(uB, uv - o) + TX(uB, uv + vec2(o.x, -o.y)) + TX(uB, "
    "uv - vec2(o.x, -o.y)));\n"
    "  OUT = vec4(b.rgb, max(smoothstep(0.6, 2.5, min(c, uV[7].z)), b.a)); }\n",
    /* 움직임: 속도 (px · 셔터 배수를 곱함) 와 깊이 → 둘레에서 가장 빠른 쪽을 따라 13 번 · 7 = 배수 · 가장 긴 줄 (px) */
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw; float d = TX(uC, uv).r; "
    "vec2 p = prevUV(uv, d), v = p.x < -8.0 ? vec2(0.0) : (uv - p) * uV[2].xy * uV[7].x; "
    "float l = length(v); if (l > uV[7].y) v *= uV[7].y / l; OUT = vec4(v, min(lz(d), 6e4), 1.0); }\n",
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw; vec3 c0 = TX(uA, uv).rgb; "
    "vec3 V0 = TX(uB, uv).xyz; vec2 vm = V0.xy; float R = uV[7].y * 0.5, j = ign(gl_FragCoord.xy);\n"
    "  for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) { "
    "vec2 q = (vec2(float(x), float(y)) + (j - 0.5) * 0.6) * 0.5 * R; "
    "vec2 s = TX(uB, uv + q * uV[2].zw).xy; "
    "if (dot(s, s) > dot(vm, vm) && abs(dot(q, vec2(-s.y, s.x))) < 6.0 * length(s) && length(q) "
    "< length(s) * 0.5 + 4.0) vm = s; }\n"
    "  if (dot(vm, vm) < 0.25) { OUT = vec4(c0, 1.0); return; } vec3 c = c0; float n = 1.0; "
    "for (int i = 0; i < 13; i++) { float t = (float(i) + j) / 13.0 - 0.5; "
    "vec2 q = vm * t, u = uv + q * uV[2].zw; vec3 s = TX(uB, u).xyz; float D = length(q);\n"
    "    float f = clamp((V0.z - s.z) / (0.02 * V0.z + 0.05) + 0.5, 0.0, 1.0), "
    "w = max(f * smoothstep(D - 1.5, D + 0.5, length(s.xy) * 0.5), smoothstep(D - 1.5, D + 0.5, "
    "length(V0.xy) * 0.5)); c += TX(uA, u).rgb * w; n += w; } OUT = vec4(c / n, 1.0); }\n",
    "float lu(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw, o = uV[2].zw; vec3 m = TX(uA, uv).rgb; "
    "float M = lu(m), a = lu(TX(uA, uv + vec2(-0.5, -0.5) * o).rgb), b = lu(TX(uA, uv + vec2(0.5, -0.5) "
    "* o).rgb), c = lu(TX(uA, uv + vec2(-0.5, 0.5) * o).rgb), e = lu(TX(uA, uv + vec2(0.5, 0.5) "
    "* o).rgb), lo = min(M, min(min(a, b), min(c, e))), hi = max(M, max(max(a, b), max(c, e)));\n"
    "  if (hi - lo < max(0.03, hi * 0.08)) { OUT = vec4(m, 1.0); return; } "
    "vec2 d = vec2(-((a + b) - (c + e)), (a + c) - (b + e)); "
    "float r = max((a + b + c + e) * 0.03125, 0.0078125), k = 1.0 / (min(abs(d.x), abs(d.y)) + r); "
    "d = clamp(d * k, vec2(-8.0), vec2(8.0)) * o;\n"
    "  vec3 A = 0.5 * (TX(uA, uv + d * (1.0 / 3.0 - 0.5)).rgb + TX(uA, uv + d * (2.0 / 3.0 - 0.5)).rgb), "
    "B = A * 0.5 + 0.25 * (TX(uA, uv - d * 0.5).rgb + TX(uA, uv + d * 0.5).rgb); float l = lu(B); "
    "OUT = vec4(l < lo || l > hi ? A : B, 1.0); }\n",
    /* 레이저 격자: 번진 빛 (흐린 몫) 을 시선으로 적분 — 심프슨 3/8 · 24 칸 · 7 = 눈 (격자 칸 단위) · 8 ~ 10 = 카메라
     * 축 (칸 단위) · 11 = 칸 수 · 층 줄 수 · 12 = 세기 · 줄어듦 (단위 거리) */
    "vec3 gz(vec3 p, float k) { float x = mod(k, 8.0), y = floor(k / 8.0); "
    "return TX(uB, vec2((x * uV[11].x + p.x + 0.5) / (8.0 * uV[11].x), (y * uV[11].y + p.y + 0.5) "
    "/ (uV[11].w * uV[11].y))).rgb; }\n"
    "vec3 gs(vec3 p) { vec3 n = uV[11].xyz - 1.0; p = clamp(p, vec3(0.0), n); "
    "float k = floor(min(p.z, n.z - 0.001)); vec3 e = min(p, n - p) / (0.12 * n); "
    "float f = clamp(min(e.x, min(e.y, e.z)), 0.0, 1.0); "
    "return mix(gz(p, k), gz(p, k + 1.0), p.z - k) * f * f * (3.0 - 2.0 * f); }\n"
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw; vec3 v = vpos(uv, TX(uA, uv).r); "
    "float L = length(v); v /= L; vec3 r = uV[8].xyz * v.x + uV[9].xyz * v.y + uV[10].xyz * v.z, "
    "o = uV[7].xyz, iv = 1.0 / (r + (vec3(1.0) - abs(sign(r))) * 1e-9), a = -o * iv, "
    "b = (uV[11].xyz - 1.0 - o) * iv, lo = min(a, b), hi = max(a, b);\n"
    "  float t0 = max(0.0, max(lo.x, max(lo.y, lo.z))), t1 = min(L, min(hi.x, min(hi.y, hi.z))); "
    "OUT = vec4(0.0, 0.0, 0.0, min(L, 3e4)); if (t1 <= t0) return; float h = (t1 - t0) / 24.0; "
    "vec3 s = vec3(0.0);\n"
    "  for (int i = 0; i <= 24; i++) { float t = t0 + h * float(i), w = (i == 0 || i == 24) "
    "? 1.0 : mod(float(i), 3.0) < 0.5 ? 2.0 : 3.0; s += w * gs(o + r * t) * exp(-uV[12].y * t); } "
    "OUT = vec4(s * h * 0.375 * uV[12].x, min(L, 3e4)); }\n",
    /* 절반 크기의 번짐을 거리 (알파) 가 비슷한 것끼리 섞어 키움 — 13 = 절반 판의 크기 */
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw, p = uv * uV[13].xy - 0.5, b = floor(p), "
    "f = p - b; float L = min(length(vpos(uv, TX(uA, uv).r)), 3e4), W = 1e-6; vec3 c = vec3(0.0);\n"
    "  for (int i = 0; i < 4; i++) { vec2 o = vec2(mod(float(i), 2.0), float(i / 2)); "
    "vec4 t = TX(uB, (b + o + 0.5) * uV[13].zw); "
    "float w = (abs(o.x - 1.0 + f.x) + 0.01) * (abs(o.y - 1.0 + f.y) + 0.01) / (0.02 + abs(t.a - L) "
    "/ max(L, 0.01)); c += t.rgb * w; W += w; } OUT = vec4(c / W, 1.0); }\n",
    /* 레이저 한 토막 (두 가장자리 사이의 부채꼴 · 카메라 공간): uO 0 = a0 · 굵기 · 1 = b0 · 닿은 자리 세기 · 2 = a1 ·
     * 시작 몫 · 3 = b1 · 끝 몫 · 6 = 끝의 굵기 (퍼지는 빛) · 4 = 색 · 빛줄기 세기 · 5 = R · 번짐 세기 · 줄어듦 · 안개
     * 몫 */
    "float ef(float x) { float a = abs(x), "
    "t = 1.0 + a * (0.278393 + a * (0.230389 + a * (0.000972 + a * 0.078108))); t *= t; t *= t; "
    "return sign(x) * (1.0 - 1.0 / t); }\n"
    "float ah(float x) { return sign(x) * log(abs(x) + sqrt(x * x + 1.0)); }\n"
    "float F0(float x, float d2, float R) { float e = d2 / (R * R), y = x * x / (R * R); "
    "return ah(x / sqrt(d2)) - x / R * (3.75 - 5.0 * (e + y / 3.0) "
    "+ 2.25 * (e * e + 2.0 * e * y / 3.0 + y * y / 5.0)); }\n"
    "float F1(float x, float d2, float R) { float u = (d2 + x * x) / (R * R); "
    "return sqrt(d2 + x * x) - R * u * (1.875 - 1.25 * u + 0.375 * u * u); }\n"
    "float gw(vec3 p) { vec3 n = uV[11].xyz - 1.0, e = min(p, n - p) / (0.12 * n); "
    /* 격자의 몫 (밖 = 0) — 보정도 같은 몫만 */
    "float f = clamp(min(e.x, min(e.y, e.z)), 0.0, 1.0); return f * f * (3.0 - 2.0 * f); }\n"
    "vec4 ln(vec3 r, vec3 a, vec3 b) { vec3 u = normalize(b - a), n = cross(r, u); "
    "float s2 = max(dot(n, n), 1e-6), c = dot(r, u), ra = dot(r, a), ua = dot(u, a); "
    /* 부호 있는 거리 · 시선의 자리 · 빛의 자리 · sin */
    "return vec4(dot(a, n) / sqrt(s2), (ra - ua * c) / s2, (ra * c - ua) / s2, sqrt(s2)); }\n"
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw; vec3 v = vpos(uv, TX(uA, uv).r); "
    "float L = length(v); vec3 r = v / L, a0 = uO[0].xyz, b0 = uO[1].xyz, a1 = uO[2].xyz, "
    "b1 = uO[3].xyz; float w = uO[0].w; OUT = vec4(0.0); vec3 e = b1 - b0; "
    "float l2 = dot(e, e), wb = uO[6].x, rs = max(1.5 * wb, 1.2 * L / uV[1].z), I = 0.0;\n"
    "  if (uO[1].w > 0.0) { vec3 s = v - b0 - e * (l2 > 1e-10 ? clamp(dot(v - b0, e) / l2, 0.0, 1.0) "
    ": 0.0); I = uO[1].w * exp(-dot(s, s) / (2.0 * rs * rs)) * 2.5 * wb / (sqrt(l2) + 2.5 * wb); }\n"
    "  float d1 = ln(r, a0, b0).x, d2 = ln(r, a1, b1).x, q = abs(d1 - d2) > 1e-5 ? clamp(d1 / (d1 - d2), "
    "0.0, 1.0) : 0.5; vec3 A = mix(a0, a1, q), B = mix(b0, b1, q); vec4 g = ln(r, A, B); "
    "float len = length(B - A), sa = max(g.w, 0.04), t = g.y;\n"
    "  w = mix(w, uO[6].x, clamp(g.z / len, 0.0, 1.0)); "
    "float we = max(w, 0.55 * max(t, 0.0) / uV[1].z), k2 = 1.41421356 * we, dm = abs(d1 - d2);\n"
    "  if (uO[4].w > 0.0 && t > -4.0 * we && (d1 * d2 < 0.0 || min(abs(d1), abs(d2)) < 4.5 * we)) { "
    "float p = dm < 0.05 * we ? exp(-g.x * g.x / (2.0 * we * we)) "
    ": 1.2533141 * we / dm * abs(ef(d1 / k2) - ef(d2 / k2)); "
    "I += p * sqrt(w / we) * uO[0].w / w * 0.25 * (1.0 + ef((L - t) * sa / k2)) "
    "* (1.0 + ef(t * sa / k2)) * 0.5 * (ef(g.z / k2) - ef((g.z - len) / k2)) * mix(uO[2].w, uO[3].w, "
    "clamp(g.z / len, 0.0, 1.0)) * min(1.0 / sa, 4.0) * exp(-uO[5].z * max(t, 0.0)) * uO[4].w; }\n"
    "  float G = 0.0, R = uO[5].x; if (uO[5].y > 0.0) { A = (a0 + a1) * 0.5; B = (b0 + b1) * 0.5; "
    "g = ln(r, A, B); len = length(B - A); sa = max(g.w, 0.04); "
    "float hw = uO[5].w, dd = g.x * g.x + we * we + 0.35 * hw * hw; if (dd < R * R) { "
    "float X = sqrt(R * R - dd), x0 = clamp(-g.y * sa, -X, X), x1 = clamp((L - g.y) * sa, -X, X), "
    "c = dot(r, (B - A) / len) / sa; vec3 rg = uV[8].xyz * r.x + uV[9].xyz * r.y + uV[10].xyz * r.z;\n"
    "    if (x1 > x0) { float xa = x0, fa = 0.0; for (int i = 0; i <= 4; i++) { "
    "float x = i == 2 ? clamp(0.0, x0, x1) : i == 0 ? x0 : i == 4 ? x1 : i == 1 ? mix(x0, clamp(0.0, x0, "
    "x1), 0.6) : mix(x1, clamp(0.0, x0, x1), 0.6), h = sqrt(dd + x * x), z = g.z + x * c, "
    "f = (atan((len - z) / h) + atan(z / h)) * exp(-uO[5].z * max(g.y + x / sa, 0.0)) "
    "* gw(uV[7].xyz + rg * max(g.y + x / sa, 0.0));\n"
    "      if (i > 0 && x - xa > 1e-6) { float b = (f - fa) / (x - xa), a = fa - b * xa; "
    "G += a * (F0(x, dd, R) - F0(xa, dd, R)) + b * (F1(x, dd, R) - F1(xa, dd, R)); } xa = x; fa = f; } "
    "G *= uO[5].y / sa * (uO[2].w + uO[3].w) * 0.5; } } }\n"
    "  OUT = vec4(uO[4].rgb * (I + G), 1.0); }\n",
    /* 모은 레이저 빛을 화면에 더함 — 넘치는 밝기는 흰 쪽으로 · 7 = 안개 색 */
    "void main() { vec3 c = max(TX(uA, gl_FragCoord.xy * uV[0].zw).rgb, vec3(0.0)), e = max(c - 1.0, "
    "vec3(0.0)); c += (e.r + e.g + e.b) * 0.18; "
    "OUT = vec4(max(c + (ign(gl_FragCoord.xy) - 0.5) / 255.0 * step(0.001, max(c.r, max(c.g, c.b))), "
    "vec3(0.0)), 1.0); }\n",
    /* 물속 빛기둥: 수면 (사인 파의 합) 에서 꺾인 햇빛이 모이는 정도 = 1 / |det(1 + 깊이 · κ · 휨)| 를 시선으로 적분 —
     *   무작위 없음 · 색마다 κ 가 조금 달라 가장자리에 무지개
     *   7 = 눈 · 8 ~ 10 = 카메라 축 · 11 = 물속 햇빛이 내려가는 기울기 (x, z) · 모이는 깊이 · 파 수 · 12 = 수면 ·
     *     뿌연 정도 · 세기 · 13 = 절반 판 · 14 = 물색 */
    "vec3 cau(vec2 p, float d) { float e = uV[11].z * (1.0 - exp(-d / uV[11].z)); "
    "vec2 q = p - uV[11].xy * d; for (int k = 0; k < 2; k++) { vec2 g = vec2(0.0); for (int i = 0; "
    "i < 10; i++) { if (float(i) >= uV[11].w) break; vec4 W = uO[i]; "
    "g += W.xy * W.w * cos(dot(W.xy, q) + W.z); } q = p - uV[11].xy * d - 0.25 * e * g; }\n"
    "  vec3 H = vec3(0.0); for (int i = 0; i < 10; i++) { if (float(i) >= uV[11].w) break; "
    "vec4 W = uO[i]; H -= W.w * sin(dot(W.xy, q) + W.z) * vec3(W.x * W.x, W.y * W.y, W.x * W.y); } "
    "vec3 k = e * vec3(0.23, 0.25, 0.275); "
    "return 1.0 / max(abs((1.0 + k * H.x) * (1.0 + k * H.y) - k * k * H.z * H.z), vec3(0.14)); }\n"
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw; vec3 v = vpos(uv, TX(uA, uv).r); "
    "float L = length(v); v /= L; vec3 r = uV[8].xyz * v.x + uV[9].xyz * v.y + uV[10].xyz * v.z; "
    "float s = uV[12].y, D = uV[12].x - uV[7].y, t1 = min(min(L, 3e4), 3.5 / s); "
    "if (r.y > 1e-4) t1 = min(t1, D / r.y); vec3 a = vec3(0.0);\n"
    "  float u1 = 1.0 - exp(-s * t1), j = ign(gl_FragCoord.xy); for (int i = 0; i < 44; i++) { "
    "float u = u1 * (float(i) + j) / 44.0, t = -log(1.0 - u) / s, ds = u1 / (44.0 * s * (1.0 - u)) "
    "* length(r.xz); vec3 p = uV[7].xyz + r * t; float d = max(uV[12].x - p.y, 0.0); "
    "a += max(mix(vec3(1.0), cau(p.xz, d), 1.0 / (1.0 + 12.0 * ds * ds * ds)) - 0.55, vec3(0.0)) "
    "* exp(-0.6 * s * d) * (1.0 - exp(-1.5 * d)); }\n"
    "  a *= u1 / 44.0 * uV[12].z; OUT = vec4(a * mix(uV[14].rgb, vec3(1.0), 0.45), min(L, 3e4)); }\n",
    /* 화면 공간 간접광 (반 크기): 점마다 여덟 방향으로 짧게 나아가 화면에 보이는 가까운 면을 찾음 → rgb = 그 면의 빛
     * (선형) · a = 가린 몫 · 7 = 거리 · 두께 · 세기 */
    "vec3 vn(vec2 uv, vec3 p) { vec2 e = uV[2].zw; vec3 l = p - vpos(uv - vec2(e.x, 0.0), TX(uA, uv - vec2(e.x, 0.0)).r), "
    "r = vpos(uv + vec2(e.x, 0.0), TX(uA, uv + vec2(e.x, 0.0)).r) - p, "
    "b = p - vpos(uv - vec2(0.0, e.y), TX(uA, uv - vec2(0.0, e.y)).r), "
    "t = vpos(uv + vec2(0.0, e.y), TX(uA, uv + vec2(0.0, e.y)).r) - p; "
    "vec3 n = normalize(cross(abs(l.z) < abs(r.z) ? l : r, abs(b.z) < abs(t.z) ? b : t)); return dot(n, p) > 0.0 ? -n : n; }\n"
    "void main() { vec2 g = floor(gl_FragCoord.xy), uv = (g * 2.0 + 0.5) * uV[2].zw; float d = TX(uA, uv).r; "
    "if (d >= 0.99999) { OUT = vec4(0.0); return; } vec3 p = vpos(uv, d), n = vn(uv, p), "
    "t = normalize(abs(n.y) < 0.9 ? cross(n, vec3(0.0, 1.0, 0.0)) : cross(n, vec3(1.0, 0.0, 0.0))), b = cross(n, t);\n"
    "  vec2 g4 = mod(g, 4.0); float k = g4.x * 4.0 + g4.y, r1 = fract(k * 0.4375 + 0.03125), r2 = fract(k * 0.61803399), "
    "R = uV[7].x; vec4 s = vec4(0.0); p += n * (0.002 * p.z + 0.004 * R);\n"
    "  for (int i = 0; i < 8; i++) { float u = (float(i) + r1) / 8.0, a = 6.2831853 * fract(float(i) * 0.61803399 + r2); "
    "vec3 v = n * sqrt(1.0 - u) + (t * cos(a) + b * sin(a)) * sqrt(u);\n"
    "    for (int j = 0; j < 9; j++) { float l = (float(j) + 0.4 + 0.6 * r2) / 9.0; l *= l; vec3 q = p + v * R * l; "
    "if (q.z < 0.05) break; vec2 h = q.xy / q.z * uV[1].z * uV[2].zw + 0.5; "
    "if (min(h.x, h.y) < 0.0 || max(h.x, h.y) > 1.0) break; float z = q.z - lz(TX(uA, h).r); "
    "if (z > 0.001 * q.z && z < uV[7].y * (0.3 + l)) { float w = 1.0 - l * l; "
    "s += vec4(pow(clamp(TX(uB, h).rgb, 0.0, 4.0), vec3(2.2)) * uV[7].z, 1.0) * w; break; } } }\n"
    "  OUT = s / 8.0; }\n",
    /* 그것을 흐리게 — 같은 평면에 있는 이웃끼리만 · 7 = 걸음 (그림 좌표) · 8 = 재는 거리 */
    "void main() { vec2 uv = gl_FragCoord.xy * uV[0].zw; float d = TX(uA, uv).r; if (d >= 0.99999) { OUT = vec4(0.0); return; } "
    "vec3 p = vpos(uv, d); vec2 e = uV[2].zw; vec3 l = p - vpos(uv - vec2(e.x, 0.0), TX(uA, uv - vec2(e.x, 0.0)).r), "
    "r = vpos(uv + vec2(e.x, 0.0), TX(uA, uv + vec2(e.x, 0.0)).r) - p, "
    "b = p - vpos(uv - vec2(0.0, e.y), TX(uA, uv - vec2(0.0, e.y)).r), "
    "t = vpos(uv + vec2(0.0, e.y), TX(uA, uv + vec2(0.0, e.y)).r) - p; "
    "vec3 n = normalize(cross(abs(l.z) < abs(r.z) ? l : r, abs(b.z) < abs(t.z) ? b : t)); vec4 s = vec4(0.0); float sw = 0.0;\n"
    "  for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) { vec2 o = uv + vec2(float(x), float(y)) * uV[7].xy; "
    "if (min(o.x, o.y) < 0.0 || max(o.x, o.y) > 1.0) continue; float c = TX(uA, o).r; if (c >= 0.99999) continue; "
    "vec3 q = vpos(o, c) - p; float w = exp(-abs(dot(n, q)) * uV[8].x / (1.0 + 0.02 * p.z)) + 1e-5; s += TX(uB, o) * w; sw += w; }\n"
    "  OUT = sw > 0.0 ? s / sw : TX(uB, uv); }\n",
};
#ifdef JB_WASM
#define PXI(n) __attribute__((import_module("jbwg"), import_name(n)))
PXI("pxp") int px_prog(int k, const char *com, const char *fs);
PXI("pxb") int px_begin(int w, int h, int depth);
PXI("pxt") int px_tex(int i, int w, int h, int fmt);
PXI("pxc") void px_copy(int i, int w, int h);
PXI("pxd")
void px_draw(int k, int a, int b, int c, int dst, int w, int h, int bl, const float *V, const float *O, int nO);
PXI("pxe") void px_end(void);
PXI("pxu") void px_up(int i, int w, int h, const float *v);
PXI("pxr") void px_rect(int x, int y, int w, int h);
PXI("pxbl") void px_bloom(int w, int h);
static int PIPDRAW;
#else
static int PIPDRAW;
static GLuint PXP[PX_NP], PXT[PXT_N], pxFb, pxOf;

static struct {
    int w, h, f;
} PXS[PXT_N];

static GLboolean pxSc;
static GLint pxUl[PX_NP][5];

static int px_prog(int k, const char *com, const char *fs) {
    if (!rtGLInit()) return 0;
    char *s = jb_alloc(strlen(com) + strlen(fs) + 200);
    sprintf(s, "#version 120\n#define TX texture2D\n#define OUT gl_FragColor\nuniform sampler2D uA, uB, uC;\n%s%s", com,
            fs);
    PXP[k] = rtProg("#version 120\nattribute vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n", s, 1);
    free(s);
    if (!PXP[k]) return 0;
    static const char *nm[5] = {"uA", "uB", "uC", "uV", "uO"};
    for (int i = 0; i < 5; i++) pxUl[k][i] = G.GetUniformLocation(PXP[k], nm[i]);
    return 1;
}

static int px_begin(int w, int h, int depth) {
    if (!rtGLInit()) return 0;
    GLint of;
    G.GetIntegerv(0x8CA6, &of);
    pxOf = (GLuint)of;
    if (depth) dpCopy(w, h);
    if (!pxFb) {
        GX.GenFramebuffers(1, &pxFb);
        GX.GenTextures(PXT_N, PXT);
    }
    pxSc = G.IsEnabled(GL_SCISSOR_TEST);
    G.Disable(GL_SCISSOR_TEST);
    G.Disable(GL_DEPTH_TEST);
    G.Disable(GL_BLEND);
    G.DepthMask(GL_FALSE);
    G.BindBuffer(GL_ARRAY_BUFFER, rtQb);
    G.EnableVertexAttribArray(1);
    G.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
    return 1;
}

static int px_tex(int i, int w, int h, int fmt) { /* fmt 0 = RGBA8 · 1 = RGBA16F · 2 = 화면과 같은 것 */
    if (fmt == 2) fmt = hdOn;
    if (PXS[i].w == w && PXS[i].h == h && PXS[i].f == fmt) return 0;
    PXS[i].w = w;
    PXS[i].h = h;
    PXS[i].f = fmt;
    G.ActiveTexture(GL_TEXTURE0);
    G.BindTexture(GL_TEXTURE_2D, PXT[i]);
    G.TexImage2D(GL_TEXTURE_2D, 0, fmt ? 0x881A : GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    GLint fl = i == PXT_G ? GL_NEAREST : GL_LINEAR;
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fl);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fl);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return 1;
}

static void px_copy(int i, int w, int h) {
    GX.BindFramebuffer(0x8D40, pxOf);
    G.ActiveTexture(GL_TEXTURE0);
    G.BindTexture(GL_TEXTURE_2D, PXT[i]);
    GX.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
}

static void px_draw(int k, int a, int b, int c, int dst, int w, int h, int bl, const float *V, const float *O, int nO) {
    int t[3] = {a, b, c};
    for (int i = 2; i >= 0; i--)
        if (t[i] != PXT_NONE) {
            G.ActiveTexture(GL_TEXTURE0 + (GLenum)i);
            G.BindTexture(GL_TEXTURE_2D, t[i] == PXT_DEPTH ? dpT : t[i] == PXT_SHADOW ? shT[0] : PXT[t[i]]);
        }
    G.ActiveTexture(GL_TEXTURE0);
    if (dst < 0) GX.BindFramebuffer(0x8D40, pxOf);
    else {
        GX.BindFramebuffer(0x8D40, pxFb);
        GX.FramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, PXT[dst], 0);
    }
    if (bl) {
        G.Enable(GL_BLEND);
        if (bl == 2) G.BlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
        else G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
    } else G.Disable(GL_BLEND);
    G.Viewport(0, 0, w, h);
    G.UseProgram(PXP[k]);
    for (int i = 0; i < 3; i++) G.Uniform1i(pxUl[k][i], i);
    G.Uniform4fv(pxUl[k][3], 32, V);
    if (nO) G.Uniform4fv(pxUl[k][4], nO, O);
    G.DrawArrays(GL_TRIANGLES, 0, 3);
}

static void px_up(int i, int w, int h, const float *v) { /* 실수 그림 올리기 (16 비트 판) */
    PXS[i].w = w;
    PXS[i].h = h;
    PXS[i].f = 1;
    G.ActiveTexture(GL_TEXTURE0);
    G.BindTexture(GL_TEXTURE_2D, PXT[i]);
    GLint rl = 0, al = 4;
    G.GetIntegerv(0x0CF2, &rl);
    G.GetIntegerv(GL_UNPACK_ALIGNMENT, &al);
    G.PixelStorei(0x0CF2, 0);
    G.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
    G.TexImage2D(GL_TEXTURE_2D, 0, 0x881A, w, h, 0, GL_RGBA, GL_FLOAT, v);
    G.PixelStorei(0x0CF2, rl);
    G.PixelStorei(GL_UNPACK_ALIGNMENT, al);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    G.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

/* 그릴 칸 · 0 = 전체 */
static void px_rect(int x, int y, int w, int h) {
    if (w > 0) {
        G.Enable(GL_SCISSOR_TEST);
        G.Scissor(x, y, w, h);
    } else G.Disable(GL_SCISSOR_TEST);
}

static void px_end(void) {
    for (int i = 2; i >= 0; i--) {
        G.ActiveTexture(GL_TEXTURE0 + (GLenum)i);
        G.BindTexture(GL_TEXTURE_2D, 0);
    }
    GX.BindFramebuffer(0x8D40, pxOf);
    G.DisableVertexAttribArray(1);
    G.Enable(GL_DEPTH_TEST);
    G.Enable(GL_BLEND);
    G.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    if (pxSc) G.Enable(GL_SCISSOR_TEST);
}
#endif
static int pxPr(int k) {
    static signed char ok[PX_NP];
    if (!ok[k]) {
        ok[k] = px_prog(k, PX_COM, PX_FS[k]) ? 1 : -1;
        if (ok[k] < 0) rt_sys("obJector: 화면 효과 셰이더를 만들지 못해 그 효과 없이 그립니다");
    }
    return ok[k] > 0;
}

static int pxOff(void) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOPOST") != NULL;
    return off || MIRP || ENV_CAP || !GLON;
}

static int pxTAA(void) { return OJE_AA == 2 && !pxOff() && !PIPDRAW; }
#ifdef JB_WASM
static float PXJ[2];
#endif
static int pxFr; /* 프레임 번호 */

static void pxJit(int w, int h) { /* 3D 를 그리기 전에: 시간 누적이면 화소 안의 여덟 자리를 돌아감 */
    PXJ[0] = PXJ[1] = 0;
    if (!pxTAA() || w < 16 || h < 16) return;
    static const float H[8][2] = {{0, -0.16667f},     {-0.25f, 0.16667f},   {0.25f, -0.38889f}, {-0.375f, -0.05556f},
                                  {0.125f, 0.27778f}, {-0.125f, -0.27778f}, {0.375f, 0.05556f}, {-0.4375f, 0.38889f}};
    const float *q = H[pxFr & 7];
    PXJ[0] = 2 * q[0] / (float)w;
    PXJ[1] = 2 * q[1] / (float)h;
}

/* 3 × 4 아핀 (행마다 회전 3 · 옮김 1) */
typedef double Aff[12];

static void affMul(const double *a, const double *b, double *o) {
    Aff r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++)
            r[i * 4 + j] =
                a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + (j == 3 ? a[i * 4 + 3] : 0);
    memcpy(o, r, sizeof r);
}

typedef struct {
    Aff inv, prv;
    double c[3], h[3], big;
} PvO;

static PvO PVO[64];
static int nPVO;
static unsigned PVF = 1;

static int pvWant(void) { return (OJE_MBLUR > 0 || OJE_AA == 2) && !pxOff() && !PIPDRAW; }

/* 물체를 그릴 때 (세계 = Mm (열 = 축) · (s · 자리) + P): 지난 프레임과 자세가 다르면 움직인 물체로 적음 */
static void pvNote(M3 *m, const Model3 *md, const double *Mm, const double *s, const double *P, double grow) {
    if (m->pvF == PVF) return;
    Aff A;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) A[i * 4 + j] = Mm[j * 3 + i] * s[j];
        A[i * 4 + 3] = P[i];
    }
    int was = m->pvF == PVF - 1, mv = 0;
    if (was)
        for (int i = 0; i < 12 && !mv; i++) mv = fabs(A[i] - m->pvM[i]) > 1e-5 * (1 + fabs(A[i]));
    if (mv && s[0] && s[1] && s[2] && md->nv > 0) {
        PvO *o = nPVO < 64 ? &PVO[nPVO++] : NULL;
        double lo[3], hi[3];
        if (o) {
            memcpy(lo, md->v[0], sizeof lo);
            memcpy(hi, lo, sizeof hi);
            int st = 1 + md->nv / 4096;
            if (st > 1) grow *= 1.05;
            for (int k = st; k < md->nv; k += st)
                for (int q = 0; q < 3; q++) {
                    if (md->v[k][q] < lo[q]) lo[q] = md->v[k][q];
                    if (md->v[k][q] > hi[q]) hi[q] = md->v[k][q];
                }
            double R = 0;
            for (int q = 0; q < 3; q++) {
                o->c[q] = (lo[q] + hi[q]) / 2;
                double e = (hi[q] - lo[q]) / 2 * grow, w = 0.01 / fabs(s[q]);
                o->h[q] = e * 1.01 + (w < e * 0.05 ? w : e * 0.05) + 1e-6;
                R = fmax(R, e * fabs(s[q]));
            }
            for (int i = 0; i < 3; i++) {
                double t = 0;
                for (int j = 0; j < 3; j++) {
                    o->inv[i * 4 + j] = Mm[i * 3 + j] / s[i];
                    t += Mm[i * 3 + j] * P[j];
                }
                o->inv[i * 4 + 3] = -t / s[i];
            }
            for (int q = 0; q < 12; q++) o->prv[q] = m->pvM[q];
            double d = 0;
            for (int q = 0; q < 3; q++) d += (P[q] - C3E[q]) * C3F[q];
            o->big = R / fmax(0.1, d);
        }
    }
    for (int q = 0; q < 12; q++) m->pvM[q] = (float)A[q];
    m->pvF = PVF;
}

static int pvCmp(const void *a, const void *b) {
    double x = ((const PvO *)a)->big, y = ((const PvO *)b)->big;
    return x < y ? 1 : x > y ? -1 : 0;
}

static float PXV[32 * 4], PXO[48 * 4];
static int pxNO;
static Aff PXW;
static double pxE[3], pxF3[3];
static int pxHis, pxHi, pxCamOK, pxMv;

static void pxDst(int w, int h) {
    PXV[0] = (float)w;
    PXV[1] = (float)h;
    PXV[2] = 1.f / (float)w;
    PXV[3] = 1.f / (float)h;
}

static void pxV(int i, double a, double b, double c, double d) {
    PXV[i * 4] = (float)a;
    PXV[i * 4 + 1] = (float)b;
    PXV[i * 4 + 2] = (float)c;
    PXV[i * 4 + 3] = (float)d;
}

static void pxCam(int w, int h, double n, double f) { /* 이번 · 지난 카메라 · 움직인 물체 → 셰이더 값 */
    memset(PXV, 0, sizeof PXV);
    pxV(1, (f + n) / (f - n), -2 * f * n / (f - n), C3f,
        pxTAA() ? (pxFr & 7) * 0.61803399 - floor((pxFr & 7) * 0.61803399) : 0);
    pxV(2, w, h, 1.0 / w, 1.0 / h);
    Aff v2w, w2v;
    for (int q = 0; q < 3; q++) {
        v2w[q * 4] = C3R[q];
        v2w[q * 4 + 1] = C3U[q];
        v2w[q * 4 + 2] = C3F[q];
        v2w[q * 4 + 3] = C3E[q];
        w2v[q] = C3R[q];
        w2v[4 + q] = C3U[q];
        w2v[8 + q] = C3F[q];
    }
    w2v[3] = -dot3(C3R, C3E);
    w2v[7] = -dot3(C3U, C3E);
    w2v[11] = -dot3(C3F, C3E);
    if (!pvWant()) {
        pxCamOK = 0;
        nPVO = 0;
        pxNO = 0;
        return;
    }
    /* 장면이 바뀜 · 카메라가 건너뜀 = 처음부터 */
    double d[3] = {C3E[0] - pxE[0], C3E[1] - pxE[1], C3E[2] - pxE[2]};
    if (!pxCamOK || dot3(d, d) > 400 || dot3(C3F, pxF3) < 0.6) {
        memcpy(PXW, w2v, sizeof w2v);
        pxHis = 0;
    }
    Aff M;
    affMul(PXW, v2w, M);
    for (int q = 0; q < 12; q++) PXV[12 + q] = (float)M[q];
    pxMv = 0;
    for (int q = 0; q < 12; q++)
        if (fabs(M[q] - (q % 5 == 0)) > 1e-7) pxMv = 1;
    if (nPVO > PX_OBJ) qsort(PVO, (size_t)nPVO, sizeof(PvO), pvCmp);
    pxNO = nPVO > PX_OBJ ? PX_OBJ : nPVO;
    if (pxNO) pxMv = 1;
    for (int k = 0; k < pxNO; k++) {
        const PvO *o = &PVO[k];
        Aff L, B, Q;
        affMul(o->inv, v2w, L);
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 4; j++) B[i * 4 + j] = (L[i * 4 + j] - (j == 3 ? o->c[i] : 0)) / o->h[i];
        affMul(o->prv, L, Q);
        affMul(PXW, Q, Q);
        for (int q = 0; q < 12; q++) {
            PXO[k * 24 + q] = (float)B[q];
            PXO[k * 24 + 12 + q] = (float)Q[q];
        }
    }
    PXV[24] = (float)pxNO;
    memcpy(PXW, w2v, sizeof w2v);
    memcpy(pxE, C3E, sizeof pxE);
    memcpy(pxF3, C3F, sizeof pxF3);
    pxCamOK = 1;
    nPVO = 0;
    PVF++;
}

/* 레이저를 화소마다 그릴 수 있음 */
static int lzPx(void) { return !pxOff() && pxPr(PX_LZG) && pxPr(PX_LZU) && pxPr(PX_LZB) && pxPr(PX_LZC); }

/* 화면 공간 간접광: 이번 그림에서 재어 다음 그림의 셰이더가 씀 (r03h 의 uGiS) */
static double SSc[12]; /* 잰 때의 카메라: 자리 · 오른쪽 · 위 · 앞 */
static float SSs[3]; /* 화면 크기 · 초점 거리 */
static int giSSok, giSSn; /* 쓸 수 있음 · 바뀐 뒤에 다시 그린 장 수 */
#define GI_SSN 8
static double giStep(void);

static int giSSon(void) { return GION && !PIPDRAW && !pxOff(); }

static void ssGL(int w, int h) {
    if (!giSSon() || !pxPr(PX_SGI) || !pxPr(PX_SGB)) {
        giSSok = 0;
        return;
    }
    int lw = (w + 1) / 2, lh = (h + 1) / 2;
    double R = giStep() * 1.5, c[12];
    for (int q = 0; q < 3; q++) {
        c[q] = C3E[q];
        c[3 + q] = C3R[q];
        c[6 + q] = C3U[q];
        c[9 + q] = C3F[q];
    }
    if (!giSSok || memcmp(c, SSc, sizeof c) || SSs[0] != (float)w || SSs[1] != (float)h) giSSn = 0;
    px_tex(PXT_S, w, h, 2);
    px_tex(PXT_SI, lw, lh, 1);
    px_tex(PXT_SJ, lw, lh, 1);
    px_tex(PXT_GI, w, h, 1);
    px_copy(PXT_S, w, h);
    pxV(7, R, R * 0.25, fmax(1, OPX_GI), 0);
    pxDst(lw, lh);
    px_draw(PX_SGI, PXT_DEPTH, PXT_S, PXT_NONE, PXT_SI, lw, lh, 0, PXV, NULL, 0);
    pxV(7, 1.0 / lw, 1.0 / lh, 0, 0);
    pxV(8, 12 / R, 0, 0, 0);
    px_draw(PX_SGB, PXT_DEPTH, PXT_SI, PXT_NONE, PXT_SJ, lw, lh, 0, PXV, NULL, 0);
    pxDst(w, h);
    px_draw(PX_SGB, PXT_DEPTH, PXT_SJ, PXT_NONE, PXT_GI, w, h, 0, PXV, NULL, 0);
    memcpy(SSc, c, sizeof c);
    SSs[0] = (float)w;
    SSs[1] = (float)h;
    SSs[2] = (float)C3f;
    giSSok = 1;
}

static int nLZS;
static void lzGL(int w, int h);

static int pxAny(void) {
    return !pxOff() &&
           (giSSon() || nLZS > 0 || OPX_GOD > 0 || (OPX_WRAY > 0 && WUND >= 0) || OJE_AA == 2 || OJE_FOCB > 0 || OJE_MBLUR > 0);
}

static void wrGL(int w, int h) {
    extern int sea_rays(const double *eye, float *O, double *W);
    float O[64];
    double W[6];
    memset(O, 0, sizeof O);
    int n = sea_rays(C3E, O, W);
    if (!n) return;
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}, l = sqrt(dot3(L, L));
    if (l < 1e-9 || L[1] <= 0.02 * l) return;
    for (int q = 0; q < 3; q++) L[q] /= l;
    double c = sqrt(1 - (1 - L[1] * L[1]) / (1.33 * 1.33)), k = fmin(1, L[1] * 3);
    int lw = (w + 1) / 2, lh = (h + 1) / 2;
    px_tex(PXT_LB, w, h, 1);
    px_tex(PXT_LH, lw, lh, 1);
    pxV(7, C3E[0], C3E[1], C3E[2], 0);
    pxV(8, C3R[0], C3R[1], C3R[2], 0);
    pxV(9, C3U[0], C3U[1], C3U[2], 0);
    pxV(10, C3F[0], C3F[1], C3F[2], 0);
    pxV(11, -L[0] / 1.33 / c, -L[2] / 1.33 / c, W[2], n);
    pxV(12, W[0], W[1], OPX_WRAY * 0.5 * k, 0);
    pxV(13, lw, lh, 1.0 / lw, 1.0 / lh);
    pxV(14, W[3], W[4], W[5], 0);
    pxDst(lw, lh);
    px_draw(PX_WTR, PXT_DEPTH, PXT_NONE, PXT_NONE, PXT_LH, lw, lh, 0, PXV, O, 10);
    pxDst(w, h);
    px_draw(PX_LZU, PXT_DEPTH, PXT_LH, PXT_NONE, PXT_LB, w, h, 0, PXV, NULL, 0);
    px_draw(PX_LZC, PXT_LB, PXT_NONE, PXT_NONE, PX_SCR, w, h, 2, PXV, NULL, 0);
}

/* 블룸 앞의 효과들 (HDR 판 · 화면 어느 쪽이든 지금 그리는 곳에) */
static void pxGL(int w, int h, double n, double f) {
    if (!pxAny() || w < 16 || h < 16) {
        if (!pxOff()) {
            pxHis = pxCamOK = giSSok = 0;
            nPVO = 0;
        }
        return;
    }
    pxCam(w, h, n, f);
    if (!px_begin(w, h, 1)) return;
    ssGL(w, h);
    int hw = (w + 1) / 2, hh = (h + 1) / 2, god = OPX_GOD > 0 && OPX_SHADOW && SHU[0] > 0;
    if (god && pxPr(PX_GOD) && pxPr(PX_GODC)) {
        const float *u = SHU;
        pxV(7, WOF(C3E[0], 0), C3E[1], WOF(C3E[2], 2), 0);
        pxV(8, C3R[0], C3R[1], C3R[2], 0);
        pxV(9, C3U[0], C3U[1], C3U[2], 0);
        pxV(10, C3F[0], C3F[1], C3F[2], 0);
        pxV(11, u[11], u[12], u[13], 0);
        pxV(12, u[14], u[15], u[16], 0);
        pxV(13, u[17], u[18], u[19], 0);
        pxV(14, u[23], u[24], u[25], 0);
        pxV(15, u[8], u[9], u[10], u[3]);
        pxV(16, u[20], u[21], u[22], u[2]);
        pxV(17, u[35], u[36], u[37], u[33]);
        pxV(18, u[38], u[39], u[40], u[32]);
        pxV(19, u[44], u[45], u[46], u[42]);
        pxV(20, u[47], u[48], u[49], u[41]);
        double L = fmax(u[2], u[41]) * 1.6;
        pxV(21, u[1], 1.0 / u[27], 1.0 / u[28], OPX_GOD);
        pxV(22, u[4], u[5], L, 0);
        px_tex(PXT_G, hw, hh, 0);
        pxDst(hw, hh);
        px_draw(PX_GOD, PXT_DEPTH, PXT_SHADOW, PXT_NONE, PXT_G, hw, hh, 0, PXV, NULL, 0);
        double g = fmin(1.3, 0.55 + 0.6 * u[7]);
        pxV(7, hw, hh, 0, 0);
        pxV(8, g, g * 0.93, g * 0.78, 0);
        pxDst(w, h);
        px_draw(PX_GODC, PXT_G, PXT_DEPTH, PXT_NONE, PX_SCR, w, h, 1, PXV, NULL, 0);
    }
    if (OPX_WRAY > 0 && WUND >= 0 && pxPr(PX_WTR) && pxPr(PX_LZU) && pxPr(PX_LZC)) wrGL(w, h);
    if (nLZS > 0 && lzPx()) lzGL(w, h);
    if (pxTAA() && pxPr(PX_TAA) && pxPr(PX_COPY)) {
        px_tex(PXT_S, w, h, 2);
        if (px_tex(PXT_H0, w, h, 1) | px_tex(PXT_H1, w, h, 1)) pxHis = 0;
        px_copy(PXT_S, w, h);
        pxV(7, pxHis, 0, 0, 0);
        pxDst(w, h);
        px_draw(PX_TAA, PXT_S, PXT_H0 + pxHi, PXT_DEPTH, PXT_H0 + !pxHi, w, h, 0, PXV, PXO, pxNO * 6);
        pxHi = !pxHi;
        pxHis = 1;
        px_draw(PX_COPY, PXT_H0 + pxHi, PXT_NONE, PXT_NONE, PX_SCR, w, h, 0, PXV, NULL, 0);
        pxFr++;
    } else pxHis = 0;
    if (OJE_FOCB > 0 && pxPr(PX_COC) && pxPr(PX_GATH) && pxPr(PX_DOFC)) {
        double z = OJE_FOCD, p[3];
        if (OJE_FOCID[0] && gfx_obj_pos3(OJE_FOCID, p)) {
            for (int q = 0; q < 3; q++) p[q] -= C3E[q];
            z = dot3(p, C3F);
        }
        z = fmax(0.05, z);
        px_tex(PXT_S, w, h, 2);
        px_tex(PXT_C, hw, hh, 1);
        px_tex(PXT_B, hw, hh, 1);
        px_copy(PXT_S, w, h);
        pxV(7, z, OJE_FOCB * 0.022 * h, fmax(2, fmin(OJE_FOCB, 2) * 0.022 * h), 0);
        pxDst(hw, hh);
        px_draw(PX_COC, PXT_S, PXT_NONE, PXT_DEPTH, PXT_C, hw, hh, 0, PXV, NULL, 0);
        px_draw(PX_GATH, PXT_C, PXT_NONE, PXT_NONE, PXT_B, hw, hh, 0, PXV, NULL, 0);
        pxDst(w, h);
        px_draw(PX_DOFC, PXT_NONE, PXT_B, PXT_DEPTH, PX_SCR, w, h, 1, PXV, NULL, 0);
    }
    if (OJE_MBLUR > 0 && pvWant() && pxMv && pxPr(PX_VEL) && pxPr(PX_MB)) {
        px_tex(PXT_S, w, h, 2);
        px_tex(PXT_V, hw, hh, 1);
        px_copy(PXT_S, w, h);
        pxV(7, OJE_MBLUR, 0.06 * h, 0, 0);
        pxDst(hw, hh);
        px_draw(PX_VEL, PXT_NONE, PXT_NONE, PXT_DEPTH, PXT_V, hw, hh, 0, PXV, PXO, pxNO * 6);
        pxDst(w, h);
        px_draw(PX_MB, PXT_S, PXT_V, PXT_NONE, PX_SCR, w, h, 0, PXV, NULL, 0);
    }
    px_end();
    /* 화면은 바뀔 때만 다시 그리므로: 움직임이 멎은 뒤의 한 장 · 시간 누적이 다 모일 때까지 (열여섯 장) 를 더 그림 */
    static int req, cnt;
    if (req) cnt++;
    else cnt = 0;
    req = (OJE_MBLUR > 0 && pxMv) || (pxTAA() && cnt < 16) || (giSSon() && giSSn++ < GI_SSN);
    if (req) jdh__redraw();
}

/* 톤매핑까지 끝난 그림의 모서리를 부드럽게 (2D 장면의 3D 칸은 시간 누적 대신 이것) */
static void pxFxaa(int w, int h) {
    if (!(OJE_AA == 1 || (OJE_AA == 2 && PIPDRAW)) || pxOff() || w < 16 || h < 16 || !pxPr(PX_FXAA) ||
        !px_begin(w, h, 0))
        return;
    memset(PXV, 0, sizeof PXV);
    pxDst(w, h);
    pxV(2, w, h, 1.0 / w, 1.0 / h);
    px_tex(PXT_F, w, h, 2);
    px_copy(PXT_F, w, h);
    px_draw(PX_FXAA, PXT_F, PXT_NONE, PXT_NONE, PX_SCR, w, h, 0, PXV, NULL, 0);
    px_end();
}
