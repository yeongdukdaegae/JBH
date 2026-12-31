  function g3Init() {
    if (g3.prog) return true;
    if (!gl || !g3.v2) return false;
    const VS =
      '#version 300 es\nlayout(location=0) in vec3 aP; layout(location=1) in vec4 aC; layout(location=2) in vec2 aT; layout(location=3) in vec4 aF; layout(location=4) in vec3 aW; uniform vec2 uVp, uJt; uniform vec4 uPj; out vec4 vC; out vec2 vT; out vec4 vF; out vec3 vW;\n' +
      'void main() { float z = aP.z; gl_Position = vec4((aP.x / uVp.x * 2.0 - 1.0) * z, (1.0 - aP.y / uVp.y * 2.0) * z, z * uPj.x + uPj.y, z); gl_Position.xy += uJt * z; vC = aC; vT = aT; vF = aF; vW = aW; }\n';
    const FS =
      '#version 300 es\nprecision highp float; in vec4 vC; in vec2 vT; in vec4 vF; in vec3 vW; out vec4 oC; uniform sampler2D uS; uniform int uTex; uniform vec2 uTz; uniform float uLb, uDf;\n#define DFX 0.0\n#define CIN vC\n' +
      'uniform int uWn, uWu; uniform vec3 uEye; uniform vec4 uWb[4]; uniform vec4 uWl[4]; uniform vec3 uWc[4];\n' +
      'uniform int uTdN; uniform sampler2D uTL0, uTL1, uTL2, uTL3, uTL4, uTL5, uTL6, uTL7, uTW0, uTW1; uniform vec4 uTdO, uTdH, uTdT[8]; uniform float uTdB;\n' + // (0.10.2) 가까운 땅 직접 칠하기 — 네이티브 GL 과 같은 식
      'vec3 tdet() { vec3 dx = dFdx(vW), dy = dFdy(vW), an = abs(cross(dx, dy)); bool top = an.y >= max(an.x, an.z), sx = an.x > an.z;\n' +
      '  vec2 p = top ? vW.xz : (sx ? vec2(vW.z, -vW.y) : vec2(vW.x, -vW.y)), px = top ? dx.xz : (sx ? vec2(dx.z, -dx.y) : vec2(dx.x, -dx.y)), py = top ? dy.xz : (sx ? vec2(dy.z, -dy.y) : vec2(dy.x, -dy.y)); float m2 = max(dot(px, px), dot(py, py));\n' +
      '  float dist = length(vW - uEye); if (dist > uTdH.z) return vec3(1.0); vec2 wu = vec2((vW.x - uTdO.x) * uTdO.z, (vW.z - uTdO.y) * uTdO.w); if (uTdH.x < 0.0) { vec2 nn = 0.5 / -uTdH.xy; wu = (floor(wu * nn) + 0.5) / nn; } else wu += uTdH.xy; vec4 w0 = texture(uTW0, wu), w1 = texture(uTW1, wu); vec3 hi = vec3(0.0), lo = vec3(0.0);\n' +
      '#define TL(k, S, W) if (uTdT[k].y > 0.0 && W > 0.004) { vec2 uv = p * uTdT[k].x + (top ? uTdT[k].zw : vec2(sx ? uTdT[k].w : uTdT[k].z, 0.0)); float al = 0.5 * log2(max(m2 * uTdT[k].x * uTdT[k].x * uTdT[k].y * uTdT[k].y, 1e-10)), lb = log2(max(uTdT[k].y * uTdT[k].x / uTdB, 1e-6)); vec3 h = texture(S, uv).rgb; hi += W * h; lo += W * (lb > al + 0.2 ? texture(S, uv, lb - al).rgb : h); }\n' +
      '  TL(0, uTL0, w0.r) TL(1, uTL1, w0.g) TL(2, uTL2, w0.b) TL(3, uTL3, w0.a) TL(4, uTL4, w1.r) TL(5, uTL5, w1.g) TL(6, uTL6, w1.b) TL(7, uTL7, w1.a)\n' +
      '#undef TL\n' +
      '  float lh = dot(hi, vec3(0.299, 0.587, 0.114)), ll = dot(lo, vec3(0.299, 0.587, 0.114)); if (ll < 0.02) return vec3(1.0); float lr = clamp(lh / ll, 0.3, 2.5); vec3 r = mix(vec3(lr), clamp(hi / max(lo, vec3(0.04)), 0.5, 2.0), 0.25); return mix(vec3(1.0), r, 1.0 - smoothstep(0.6 * uTdH.z, uTdH.z, dist)); }\n' +
      'uniform vec4 uWq, uWk[4]; vec4 wK = vec4(1.0, 0.0, 0.0, 0.0); float wS = 1.0;\n' +
      'vec2 wqH(vec2 c, float n) { c = mod(c, n); vec3 q = fract(vec3(c.xyx) * vec3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return fract((q.xx + q.yz) * q.zy); }\n' +
      'float wqN(vec2 p, float n) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); return mix(mix(wqH(i, n).x, wqH(i + vec2(1.0, 0.0), n).x, f.x), mix(wqH(i + vec2(0.0, 1.0), n).x, wqH(i + vec2(1.0, 1.0), n).x, f.x), f.y); }\n' +
      'float wqE(vec2 p, float n, float t) { vec2 i = floor(p), f = p - i; float a = 9.0, b = 9.0; for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 g = vec2(float(x), float(y)), h = wqH(i + g, n), d = g + 0.5 + 0.42 * sin(t + 6.2831853 * h) - f; float m = length(d); if (m < a) { b = a; a = m; } else if (m < b) b = m; } return b - a; }\n' +
      'float wqNet(vec2 p, float soft) { float t = wK.y, px = max(length(dFdx(p)), length(dFdy(p))); p += 0.9 * (vec2(wqN(p / 4.0 + vec2(0.09 * t, 0.0), 512.0), wqN(p / 4.0 + vec2(37.0, 0.09 * t), 512.0)) - 0.5) * 2.0 + 0.95 * (vec2(wqN(p, 2048.0), wqN(p + 19.0, 2048.0)) - 0.5) + 0.42 * sin(p.yx * 1.69961 + vec2(0.31, -0.27) * t + vec2(0.0, 1.7)) + 0.17 * sin(p.yx * 3.89937 + vec2(-0.6, 0.5) * t);\n' +
      '  float k = px / 2.0, fk = 1.0 - smoothstep(0.012, 0.075, k), e = wqE(p / 2.0, 1024.0, 0.8 * t), w = 0.03 + soft + 2.0 * k; return (1.0 - smoothstep(0.0, w, e)) * (0.03 + soft) / w * fk; }\n' +
      'vec3 wqT(vec3 wc, float x) { float m = max(wc.r, max(wc.g, wc.b)); vec3 r = 1.0 - wc / max(m, 0.02); return exp(-x * (0.5 + 1.7 * r * sqrt(r))); } vec3 wqS(vec3 wc, float d) { vec3 t = wqT(wc, 1.0); return mix(wc, t * 0.84 / max(t.r, max(t.g, t.b)), 0.8 * exp(-0.55 * d)); }\n' +
      'void wqSurf(inout vec4 c) { float bd = 1e9; for (int k = 0; k < 4; k++) if (k < uWn && uWl[k].z > 0.5 && vW.x >= uWb[k].x && vW.x <= uWb[k].y && vW.z >= uWb[k].z && vW.z <= uWb[k].w && abs(vW.y - uWl[k].x) < bd) { bd = abs(vW.y - uWl[k].x); wK = uWk[k]; wS = uWl[k].w; } if (bd > 1e8 || wK.x <= 0.0) return;\n' +
      '  vec2 p = vW.xz * wS + wK.zw; float br = smoothstep(0.38, 0.72, 0.6 * wqN(p / 2.0 + vec2(0.10 * wK.y, 7.0), 1024.0) + 0.4 * wqN(p * 1.0 + vec2(3.0, -0.16 * wK.y), 2048.0)); float n = min(1.0, 1.3 * wqNet(p, 0.0)) * br * 0.8 + 0.10 * wqNet(p, 0.22) * br; n = min(0.95, n * wK.x); float l = clamp(dot(c.rgb, vec3(0.4)) + 0.55, 0.0, 1.0); c.rgb = mix(c.rgb, vec3(0.86, 0.97, 0.97) * l, n); c.a = max(c.a, n); }\n' +
      'uniform vec4 uWf[24];\n' +
      'void wqWake(inout vec4 c) { float f = 0.0, g = 0.0; for (int i = 0; i < 24; i++) { vec4 w = uWf[i]; if (w.w <= 0.0) break; vec2 d = vW.xz - w.xy; float q = dot(d, d) / (w.z * w.z); if (q < 9.0) { f += w.w * exp(-2.0 * q); float e = (sqrt(q) - 1.6) / 0.17; g += w.w * exp(-e * e); } }\n' +
      '  if (f + g < 0.01) return; f = 1.0 - exp(-1.3 * f); vec2 p = vW.xz + uWq.zw; float t = uWq.y, n = 0.4 * wqN(p * 3.0 + vec2(0.35 * t, 0.0), 6144.0) + 0.35 * wqN(p * 7.0 - vec2(0.0, 0.5 * t), 14336.0) + 0.25 * wqN(p * 17.0 + vec2(0.4 * t), 34816.0);\n' +
      '  float fo = smoothstep(0.66, 1.25, f * 0.75 + n * 0.75) * min(1.0, 2.0 * f) * 0.8, mk = (uWq.x > 2.5 ? 0.62 : 0.3) * f, rg = uWq.x > 2.5 ? 0.4 * min(1.0, g) * smoothstep(0.3, 0.7, n) : 0.0, l = clamp(dot(c.rgb, vec3(0.4)) + 0.55, 0.0, 1.0);\n' +
      '  c.rgb = mix(c.rgb, vec3(0.60, 0.93, 0.90) * l, mk); fo = max(fo, rg); c.rgb = mix(c.rgb, vec3(0.95, 1.0, 1.0) * l, fo); c.a = max(c.a, max(fo, mk)); }\n' +
      'vec3 wat(inout vec4 c, out vec3 wc) { wc = vec3(0.0); if (uWn == 0) return vec3(0.0); if (uWq.x > 1.5 && uTex == 0 && vT.x > 8000.0) { wqSurf(c); wqWake(c); } vec3 d = vW - uEye; float dist = length(d), L = 0.0, lv = 0.0, ka = 0.0, wq = 0.0; int j = uWu;\n' +
      '  if (j < 0) for (int k = 0; k < 4; k++) if (j < 0 && k < uWn && vW.x >= uWb[k].x && vW.x <= uWb[k].y && vW.z >= uWb[k].z && vW.z <= uWb[k].w && vW.y < uWl[k].x) j = k;\n' +
      '  if (j < 0) return vec3(0.0);\n' +
      '  for (int k = 0; k < 4; k++) if (k == j) { lv = uWl[k].x; ka = uWl[k].y; wq = uWl[k].z; wS = uWl[k].w; wK = uWk[k]; wc = uWc[k]; }\n' +
      '  if (uWu < 0) { float dy = uEye.y - vW.y; L = dy > 1e-6 ? dist * (lv - vW.y) / dy : dist; }\n' +
      '  else { float dy = vW.y - uEye.y; L = (vW.y < lv || dy <= 0.661 * dist) ? dist : dist * (lv - uEye.y) / dy; }\n' +
      '  L = clamp(L, 0.0, dist); if (uWq.x < 0.5 || wq < 0.5) return vec3(1.0 - exp(-ka * L)); vec2 p = vW.xz + uWq.zw;\n' +
      '  if (uWq.x > 2.5) ka *= 0.55 + 0.9 * smoothstep(0.25, 0.75, 0.65 * wqN(p / 32.0, 64.0) + 0.35 * wqN(p / 8.0 + 5.0, 256.0));\n' +
      '  float dp = lv - vW.y; if (uWq.x > 1.5 && dp > 0.0 && wK.x > 0.0) c.rgb *= 1.0 + 0.45 * wK.x * wqNet((vW.xz + 0.35 * dp) * wS + wK.zw, 0.16) * smoothstep(0.3, 0.7, wqN((vW.xz * wS + wK.zw) / 4.0 + vec2(11.0, 0.05 * wK.y), 512.0)) * exp(-0.5 * ka * dp) * smoothstep(0.0, 0.4, dp); vec3 T = wqT(wc, ka * L); wc = wqS(wc, ka * max(dp, 0.0)); return 1.0 - T; }\n' +
      'uniform int uBm; uniform sampler2D uBd; uniform vec2 uBv;\n' + // (0.10.2) 섞기 방식 (opx.setBlendMode) — 네이티브 GL 과 같은 식
      'vec4 bmo(vec4 c) { if (uBm <= 0) return c; if (uBm == 1 || uBm == 3 || uBm == 5) return vec4(c.rgb * c.a, c.a); if (uBm == 2) return vec4(mix(vec3(1.0), c.rgb, c.a), 1.0);\n' +
      '  vec3 d = texture(uBd, gl_FragCoord.xy / uBv).rgb, s = c.rgb, r; vec3 Y = vec3(0.299, 0.587, 0.114); float ld = dot(d, Y), ls = dot(s, Y);\n' +
      '  if (uBm == 4) r = mix(2.0 * d * s, 1.0 - 2.0 * (1.0 - d) * (1.0 - s), step(0.5, d)); else if (uBm == 6) r = s + (ld - ls); else r = d + (ls - ld);\n' +
      '  return vec4(clamp(r, 0.0, 1.0), c.a); }\n' +
      'vec4 fin(vec4 c) { float s = c.r + c.g + c.b + c.a; return s > -1e6 && s < 1e6 ? c : vec4(0.0); }\n' +
      'void main() { float df_ = uDf + DFX; if (df_ != 0.0) { float dh = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); if (df_ > 0.0 ? dh >= df_ : dh < -df_) discard; }\n' +
      '  vec4 c = CIN; if (uTex >= 1) c *= texture(uS, vT, uTex == 2 ? uLb + 0.75 : uLb); if (uTex == 2) { vec2 g = vT * uTz; float md = max(dot(dFdx(g), dFdx(g)), dot(dFdy(g), dFdy(g))), lod = max(0.0, 0.5 * log2(max(md, 1e-8)) + 0.75); c.a *= 1.0 + lod * 0.25; if (c.a < 0.5) discard; c.a = 1.0; } if (uTdN > 0 && uTex == 1) c.rgb *= tdet(); if (c.a < 0.004) discard; vec3 wc; vec3 w = wat(c, wc); if (uWu >= 0) c.rgb = mix(mix(c.rgb, vF.rgb, vF.a), wc, w); else c.rgb = mix(mix(c.rgb, wc, w), vF.rgb, vF.a); oC = fin(bmo(c)); }\n';
    const sh = (t, src) => {
      const x = gl.createShader(t);
      gl.shaderSource(x, src);
      gl.compileShader(x);
      if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) {
        console.warn('GLManager 셰이더:', gl.getShaderInfoLog(x));
        return null;
      }
      return x;
    };
    const SHG =
      '' + // 그림자 지도 읽기 (해 세 장 · 빛 칸 · 거리에 따른 번짐) — render.c SHG 와 같은 글
      'uniform int uShOn; uniform highp sampler2D uShM; uniform vec3 uShE, uShR, uShU, uShF, uShL, uShC, uSnE, uSnC; uniform vec4 uShP, uShQ; uniform vec3 uSnP;\n' +
      'uniform vec3 uSfE, uSfC, uSfP; uniform vec4 uShA; uniform int uLsN; uniform vec4 uLsP[4], uLsZ[4]; uniform vec3 uLsR[4], uLsU[4];\n' +
      'float shB(vec2 p, vec2 o, float dr) { vec2 b = floor(p), f = p - b; float v = 0.0;\n' +
      '  for (int j = 0; j < 4; j++) { float wy = j == 0 ? 1.0 - f.y : j == 3 ? f.y : 1.0; for (int i = 0; i < 4; i++) { float wx = i == 0 ? 1.0 - f.x : i == 3 ? f.x : 1.0; if (dr <= texture(uShM, (b + vec2(float(i) - 0.5, float(j) - 0.5) + o) * uShA.xy).r) v += wx * wy; } }\n' +
      '  return v / 9.0; }\n' +
      'float shP(vec2 p, vec2 o, float S, float cz, float dr, vec2 ab, float ppm, vec3 k, float tn) { float no = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))), R = clamp(k.z * ppm, 2.0, 28.0), zs = 0.0, c = 0.0;\n' +
      '  for (int i = 0; i < 10; i++) { float r = sqrt((float(i) + 0.5) / 10.0) * R, a = float(i) * 2.3999632 + no; vec2 q = clamp(p + 0.5 + vec2(cos(a), sin(a)) * r, vec2(1.0), vec2(S - 1.0)); float zb = ab.y / (texture(uShM, (q + o) * uShA.xy).r * 2.0 - 1.0 - ab.x); if (zb < cz - (r + 1.0) * tn / ppm) { zs += zb; c += 1.0; } }\n' +
      '  float h = shB(p, o, dr); if (c < 0.5) return h; zs /= c; float w = min((k.x + k.y / zs) * (cz - zs) * ppm, 32.0); if (w < 1.5) return h; float v = 0.0;\n' +
      '  for (int i = 0; i < 24; i++) { float r = sqrt((float(i) + 0.5) / 24.0) * w, a = float(i) * 2.3999632 + no; vec2 q = clamp(p + 0.5 + vec2(cos(a), sin(a)) * r, vec2(1.0), vec2(S - 1.0)); float z = cz - r * tn / ppm; if ((ab.y / z + ab.x + 1.0) * 0.5 <= texture(uShM, (q + o) * uShA.xy).r) v += 1.0; }\n' +
      '  return mix(h, v / 24.0, clamp((w - 1.5) / 1.5, 0.0, 1.0)); }\n' +
      'float shT(vec3 w, vec3 E, float fl, vec2 o, float nl) { vec3 d = w - E; float S = uShP.x, cz = dot(d, uShF); vec2 p = vec2(dot(d, uShR), dot(d, uShU)) * fl / cz + 0.5 * S - 0.5; if (p.x < 2.0 || p.y < 2.0 || p.x > S - 4.0 || p.y > S - 4.0) return 1.0;\n' +
      '  float dr = (uShQ.w / cz + uShQ.z + 1.0) * 0.5; if (uShA.z > 2.5) return shP(p, o, S, cz, dr, uShQ.zw, fl / cz, vec3(0.018, 0.0, 0.45), min(4.0, sqrt(max(0.0, 1.0 - nl * nl)) / max(nl, 0.05))); return shB(p, o, dr); }\n' +
      'float shV(vec3 w, vec3 n) { float nl = dot(n, uShL); if (nl <= 0.0) return 1.0; float sn = 0.6 + 2.6 * sqrt(max(0.0, 1.0 - nl * nl)); vec3 hd = w - uShC; float ed = smoothstep(0.75, 1.0, length(hd - uShL * dot(hd, uShL)) / uShP.z), en = 1.0, v = 1.0;\n' +
      '  if (uSnP.x > 0.0) { vec3 h2 = w - uSnC; en = smoothstep(0.75, 0.95, length(h2 - uShL * dot(h2, uShL)) / uSnP.x); if (en < 1.0) v = shT(w + n * (uSnP.z * sn), uSnE, uSnP.y, vec2(uShP.x, 0.0), nl); }\n' +
      '  if (en > 0.0) { float vz = 1.0; if (uSfP.x > 0.0 && ed > 0.0) { vec3 h3 = w - uSfC; float e3 = smoothstep(0.75, 1.0, length(h3 - uShL * dot(h3, uShL)) / uSfP.x); if (e3 < 1.0) vz = mix(shT(w + n * (uSfP.z * sn), uSfE, uSfP.y, vec2(0.0, uShP.x), nl), 1.0, e3); }\n' +
      '    float vf = ed < 1.0 ? mix(shT(w + n * (uShP.w * sn), uShE, uShP.y, vec2(0.0), nl), vz, ed) : vz; v = mix(v, vf, en); } return v; }\n' +
      'float lsV(int k, vec3 lp, vec3 ld, vec3 w, vec3 n) { vec4 P = uLsP[k], Z = uLsZ[k]; vec3 d = w - lp; float dl = length(d), nl = max(-dot(n, d) / max(dl, 1e-4), 0.05), st = sqrt(max(0.0, 1.0 - nl * nl)); d += n * (dl / Z.z * (0.8 + 2.6 * st)); vec2 p, o = P.xy; float cz;\n' +
      '  if (Z.w > 0.5) { cz = dot(d, ld); p = vec2(dot(d, uLsR[k]), dot(d, uLsU[k])); } else { vec3 a = abs(d); if (a.x >= a.y && a.x >= a.z) { float s = d.x > 0.0 ? 1.0 : -1.0; cz = a.x; p = vec2(s * d.z, d.y); o.x += s > 0.0 ? 0.0 : P.z; }\n' +
      '    else if (a.y >= a.z) { float s = d.y > 0.0 ? 1.0 : -1.0; cz = a.y; p = vec2(s * d.x, d.z); o += vec2(s > 0.0 ? 0.0 : P.z, P.z); } else { float s = d.z > 0.0 ? 1.0 : -1.0; cz = a.z; p = vec2(-s * d.x, d.y); o += vec2(s > 0.0 ? 0.0 : P.z, 2.0 * P.z); } }\n' +
      '  if (cz < 0.02) return 1.0; p = clamp(p * Z.z / cz + 0.5 * P.z - 0.5, vec2(1.0), vec2(P.z - 3.0)); float dr = (Z.y / cz + Z.x + 1.0) * 0.5, v = uShA.z > 2.5 ? shP(p, o, P.z, cz, dr, Z.xy, Z.z / cz, vec3(0.0, 0.07, 0.12), min(4.0, st / nl)) : shB(p, o, dr); return mix(1.0, v, P.w); }\n' +
      'float shK(vec3 w, vec3 n) { float v = shV(w, n); if (v >= 0.999) return 1.0; float k = uShQ.y * max(dot(n, uShL), 0.0); return clamp((uShQ.x + (1.0 - uShQ.x) * k * v) / max(1e-3, uShQ.x + (1.0 - uShQ.x) * k), 0.0, 1.0); }\n' +
      'vec3 shFN(vec3 w, vec3 eye) { vec3 n = normalize(cross(dFdx(w), dFdy(w))); return dot(n, eye - w) < 0.0 ? -n : n; }\n';
    const GI = g3.gg || ['', '']; // 간접광 (render/r03h_gi.c 의 글)
    const FSp = FS.replace('#define CIN vC', 'vec3 SK_ = vec3(1.0);\n#define CIN vec4(vC.rgb * SK_, vC.a)').replace(
      'void main() { float df_ = uDf + DFX;',
      SHG +
        GI[0] +
        GI[1] +
        'uniform int uRtM; uniform sampler2D uRtD; uniform vec2 uRtV; uniform vec3 uCe, uCr, uCu, uCf, uCv;\nvoid main() { SK_ = vec3(1.0); if ((uShOn > 0 || uGiOn > 0) && vC.a > 0.98) { float z = 1.0 / gl_FragCoord.w; vec2 q = (gl_FragCoord.xy - uCv.xy * 0.5) / uCv.z * z; vec3 w = uCe + uCr * q.x + uCu * q.y + uCf * z, n = shFN(w, uCe); float sk = uShOn > 0 ? shK(w, n) : 1.0; SK_ = vec3(sk); if (uGiOn > 0) SK_ *= giK(w, n, (vec3(giT0(n)) + giLc(w, n)) * sk); } if (uRtM > 0) { float zf = texture(uRtD, gl_FragCoord.xy / uRtV).b; bool fr = zf > 0.0 && 1.0 / gl_FragCoord.w < zf * 0.9999; if ((uRtM == 1 && fr) || (uRtM == 2 && !fr)) discard; } float df_ = uDf + DFX;',
    ); // (0.10.2) 투명체 앞 / 뒤 반투명 나눔
    const v = sh(gl.VERTEX_SHADER, VS),
      f = v && sh(gl.FRAGMENT_SHADER, FSp);
    if (!f) return false;
    const p = gl.createProgram();
    gl.attachShader(p, v);
    gl.attachShader(p, f);
    gl.linkProgram(p);
    if (!gl.getProgramParameter(p, gl.LINK_STATUS)) {
      console.warn('GLManager 링크:', gl.getProgramInfoLog(p));
      return false;
    }
    for (const n of [
      'uVp',
      'uJt',
      'uPj',
      'uS',
      'uTex',
      'uTz',
      'uLb',
      'uDf',
      'uWn',
      'uWu',
      'uEye',
      'uWb',
      'uWl',
      'uWc',
      'uWq',
      'uWk',
      'uWf',
      'uRtM',
      'uRtD',
      'uRtV',
      'uBm',
      'uBd',
      'uBv',
      'uCe',
      'uCr',
      'uCu',
      'uCf',
      'uCv',
      'uShOn',
      'uShM',
      'uShE',
      'uShR',
      'uShU',
      'uShF',
      'uShL',
      'uShC',
      'uShP',
      'uShQ',
      'uSnE',
      'uSnC',
      'uSnP',
      'uSfE',
      'uSfC',
      'uSfP',
      'uShA',
      'uLsN',
      'uLsP',
      'uLsZ',
      'uLsR',
      'uLsU',
      'uGiOn',
      'uGi',
      'uGiN',
      'uGiLp',
      'uGiLc',
      'uGiLd',
    ])
      g3.U[n] = gl.getUniformLocation(p, n);
    g3.vao = gl.createVertexArray();
    gl.bindVertexArray(g3.vao);
    g3.vb = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, g3.vb);
    const A = (l, n, t, nm, o) => {
      gl.enableVertexAttribArray(l);
      gl.vertexAttribPointer(l, n, t, nm, 40, o);
    };
    A(0, 3, gl.FLOAT, false, 0);
    A(1, 4, gl.UNSIGNED_BYTE, true, 12);
    A(2, 2, gl.FLOAT, false, 16);
    A(3, 4, gl.UNSIGNED_BYTE, true, 24);
    A(4, 3, gl.FLOAT, false, 28);
    gl.bindVertexArray(null);
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.useProgram(p);
    gl.uniform1i(g3.U.uS, 0);
    gl.uniform1i(g3.U.uRtD, 3);
    gl.uniform1i(g3.U.uShM, 9);
    gl.uniform1i(g3.U.uShOn, 0);
    gl.uniform1i(g3.U.uRtM, 0);
    giTx(p);
    gl.uniform1i(g3.U.uBd, 7);
    gl.uniform1i(g3.U.uBm, 0);
    gl.useProgram(prog);
    const ae = gl.getExtension('EXT_texture_filter_anisotropic');
    if (ae) g3.an = Math.min(8, gl.getParameter(ae.MAX_TEXTURE_MAX_ANISOTROPY_EXT));
    // 붙박이 지형: 조각 꼭짓점 (세계 자리 · 빛 · 먼 풀밭색 · 28 바이트) 은 GPU 버퍼에 그대로 · 카메라 · 안개는 uniform (render.c glDrawRet 와 같은 식)
    // 붙박이 모델 (uMd 1): 모델 공간 꼭짓점 · aC = 면 법선 · aF = 부드러운 법선 (바이트) · 빛은 여기서 (render.c VS2 와 같은 식)
    const VS2 =
      '#version 300 es\ninvariant gl_Position;\nlayout(location=0) in vec3 aP; layout(location=1) in vec4 aC; layout(location=2) in vec2 aT; layout(location=3) in vec4 aF; uniform vec2 uVp, uJt; uniform vec4 uPj; uniform vec3 uE, uR, uU, uFw; uniform float uFl; uniform vec4 uCol;\n' +
      'uniform int uMd; uniform highp sampler2D uPal; uniform vec2 uPl; uniform mat3 uM; uniform vec3 uMs, uMp, uGl, uLt; uniform float uAmb, uSky, uSm; uniform vec4 uUv, uIm;\n' +
      // 꼭짓점 빛 (광원 오브젝트 · optix · 거울 속 금속) — render.c VS2 vtxL · vmtl 과 같은 식 (FS 의 uLn 과 정밀도가 달라 이름을 따로)
      'uniform vec4 uMt; uniform int uVLon, uVx, uVLn; uniform vec4 uVLp[16], uVLc[16], uVLd[16], uVLo[16], uVLoC[16]; uniform vec3 uMk, uMg; uniform float uPbV;\n' +
      'vec3 vtxL(vec3 n, vec3 w) { vec3 lc = vec3(0.0); for (int k = 0; k < 16; k++) { if (k >= uVLn) break; vec3 d = uVLp[k].xyz - w; float dd = dot(d, d); if (dd > uVLp[k].w) continue; float dl = sqrt(dd), f = dl < 1e-6 ? 1.0 : max(0.0, dot(n, d) / dl); if (f <= 0.0) continue;\n' +
      '    float kk = 1.0 - dd / uVLp[k].w; f *= 2.4 * uVLc[k].w / (1.0 + dd / (16.0 * uVLc[k].w)) * kk * kk; if (uVLd[k].w > -1.5 && dl > 1e-6) { float ca = -dot(d, uVLd[k].xyz) / dl, c0 = uVLd[k].w; if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } } lc += f * uVLc[k].rgb; }\n' +
      '  for (int k = 0; k < 16; k++) { if (k >= uVLon) break; vec3 d = uVLo[k].xyz - w; float dd = dot(d, d), dl = sqrt(dd), f = dl < 1e-9 ? 1.0 : max(0.0, dot(n, d) / dl); lc += f * uVLo[k].w / (1.0 + dd / 16.0) * uVLoC[k].rgb; } return lc; }\n' +
      'vec3 vmtl(vec3 n, vec3 w, vec3 base) { vec3 v = normalize(w - uE), r = reflect(v, n); float t = clamp((r.y + 0.6) / 1.0, 0.0, 1.0); t = t * t * (3.0 - 2.0 * t);\n' +
      '  float rl = max(0.0, dot(r, uLt)), r2 = rl * rl, r4 = r2 * r2, sp = (rl > 0.85 ? pow(rl, 60.0) * 320.0 : 0.0) + r4 * r4 * 40.0; float q = clamp((uMt.w - 0.9) / 0.1, 0.0, 1.0), ex = 300.0 + 2700.0 * q, ka = 2.5 * (1.0 + 5.0 * q), kb = 0.4 * (1.0 - 0.9 * q); vec3 lg = vec3(0.0);\n' +
      '  for (int k = 0; k < 16; k++) { if (k >= uVLn) break; vec3 dl = uVLp[k].xyz - w; float dd = dot(dl, dl), R2 = 576.0 * uVLc[k].w; if (dd > R2 || dd < 1e-10) continue; float s2 = dot(r, dl) / sqrt(dd); if (s2 <= 0.6) continue; float kk = 1.0 - dd / R2;\n' +
      '    lg += uVLc[k].rgb * uVLc[k].w * (pow(s2, ex) * ka + pow(s2, 24.0) * kb) * kk * kk / (1.0 + dd * 0.05) * 3.0; }\n' +
      '  return min(vec3(1.0), base * (1.0 - uMt.w) + uMt.rgb * (mix(uMg, uMk, t) + vec3(sp / 255.0) + lg) * uMt.w); }\n' +
      'layout(location=4) in vec3 iM0; layout(location=5) in vec3 iM1; layout(location=6) in vec3 iM2; layout(location=7) in vec3 iS; layout(location=8) in vec3 iP; layout(location=9) in vec4 iC; layout(location=10) in vec4 iG; layout(location=11) in vec4 iU;\n' +
      // uMd 5 = 뼈가 있는 모델 (render.c VS2 와 같은 식): iC = 팔레트 번호 · iU = 무게 · uPl.x = 첫 칸
      'vec4 palT(float k) { int q = int(k + uPl.x + 0.5); return texelFetch(uPal, ivec2(q % 1024, q / 1024), 0); }\n' +
      'out vec4 vC; out vec2 vT; out vec3 vW; out vec4 vG; out vec3 vL; out float vDf; out vec3 vN; out vec4 vB; out vec4 vK; out float vPx; uniform int uPx;\n' +
      'void main() { vDf = 0.0; vN = vec3(0.0); vB = vec4(0.0); vK = vec4(0.0); vPx = 0.0; float iLi = 1.0; vec2 iT = vec2(0.0); mat3 M_ = uM; vec3 S_ = uMs, P_ = uMp, G_ = uGl; vec4 C_ = uCol, U_ = uUv; float K_ = uSky; if (uMd == 3) { M_ = mat3(iM0, iM1, iM2); S_ = iS; P_ = iP; C_ = iC; G_ = iG.rgb; K_ = iG.a; U_ = iU; } vec3 wp = aP, nc_ = aC.xyz * 2.0 - 1.0, nq_ = aF.xyz * 2.0 - 1.0; bool m1_ = uMd == 1 || uMd == 3 || uMd == 5;\n' +
      '  if (uMd == 5) { vec4 r0 = vec4(0.0), r1 = r0, r2 = r0; for (int k = 0; k < 4; k++) { float w = iU[k], j = iC[k] * 3.0; if (w <= 0.0) continue; r0 += w * palT(j); r1 += w * palT(j + 1.0); r2 += w * palT(j + 2.0); }\n' +
      '    vec4 p4 = vec4(aP, 1.0); wp = vec3(dot(r0, p4), dot(r1, p4), dot(r2, p4)); nc_ = vec3(dot(r0.xyz, nc_), dot(r1.xyz, nc_), dot(r2.xyz, nc_)); nq_ = vec3(dot(r0.xyz, nq_), dot(r1.xyz, nq_), dot(r2.xyz, nq_)); }\n' +
      '  if (m1_) wp = M_ * (wp * S_) + P_;\n' +
      // uMd 4 = 먼 나무 그림 한 번에 (render.c VS2 와 같은 식 · 나무마다 iP 자리 · iS (가로 · 세로 배율 · y 회전) · uIm = 반지름 · 가운데 높이 · 칸 수 · 0 가까운 칸 / 1 이웃 칸)
      '  if (uMd == 4) { vec3 c = iP + vec3(0.0, uIm.y * iS.y, 0.0); vec3 dw = normalize(uE - c); float cr = cos(iS.z), sr = sin(iS.z);\n' +
      '    vec3 dm = vec3(dw.x * cr - dw.z * sr, dw.y, dw.x * sr + dw.z * cr); float ss = max(abs(dm.x) + max(dm.y, 0.0) + abs(dm.z), 1e-6); vec2 pp = dm.xz / ss;\n' +
      '    vec2 g = clamp((vec2(pp.x + pp.y, pp.x - pp.y) + 1.0) * 0.5 * uIm.z - 0.5, 0.0, uIm.z - 1.0), n = clamp(floor(g + 0.5), 0.0, uIm.z - 1.0), f = g - n, cl = n; float wn = 1.0 - max(abs(f.x), abs(f.y));\n' +
      '    if (uIm.w > 0.5) { vec2 sd = abs(f.x) > abs(f.y) ? vec2(sign(f.x), 0.0) : vec2(0.0, sign(f.y)); cl = clamp(n + sd, 0.0, uIm.z - 1.0); vDf = (cl.x == n.x && cl.y == n.y) ? -1.0 : -wn; } else vDf = wn > 0.999 ? 0.0 : wn;\n' +
      '    vec2 cu = (cl + 0.5) / uIm.z * 2.0 - 1.0; float ex = (cu.x + cu.y) * 0.5, ez = (cu.x - cu.y) * 0.5; vec3 e = normalize(vec3(ex, max(0.0, 1.0 - abs(ex) - abs(ez)), ez));\n' +
      '    vec3 up = abs(e.y) > 0.999 ? vec3(0.0, 0.0, -1.0) : vec3(0.0, 1.0, 0.0), ux = normalize(cross(up, e)), uy = normalize(cross(e, ux));\n' +
      '    vec3 ew = vec3(e.x * cr + e.z * sr, e.y, -e.x * sr + e.z * cr), uxw = vec3(ux.x * cr + ux.z * sr, ux.y, -ux.x * sr + ux.z * cr), uyw = vec3(uy.x * cr + uy.z * sr, uy.y, -uy.x * sr + uy.z * cr);\n' +
      '    float sh = iS.x, hw = uIm.x * sh, hh = uIm.x * max(sh, iS.y); wp = c - uyw * hh + uxw * (aP.x * hw) + uyw * (aP.y * 2.0 * hh);\n' +
      '    vec3 nn = vec3(ew.x * 0.55, 0.83, ew.z * 0.55); vN = nn; iLi = min(1.3, (uAmb + (1.0 - uAmb) * max(0.0, dot(nn, uLt))) / 0.78);\n' +
      '    float AT = uIm.z * 128.0; iT = vec2((cl.x * 128.0 + 0.5 + 127.0 * aT.x) / AT, (cl.y * 128.0 + 0.5 + 127.0 * aT.y) / AT); }\n' +
      '  if (uMd == 2) { vN = vec3(0.0, 1.0, 0.0); float h = aF.y * uMs.x; bool tp = aT.y < 0.5; vec3 b = aP; if (tp) b.y -= h; float fd = clamp((uMs.y - length(b - uE)) / (0.25 * uMs.y), 0.0, 1.0);\n' +
      '    if (tp) { float hh = h * fd, sw = uMp.z * hh * (0.6 * sin(uMs.z * 1.9 + aF.x * 6.2831853) + 0.4 * sin(uMs.z * 3.1 + aF.x * 10.681415)); wp = vec3(aP.x + uMp.x * sw, b.y + hh, aP.z + uMp.y * sw); } }\n' +
      '  vec3 d = wp - uE; float cz = dot(d, uFw); gl_Position = vec4(2.0 * uFl * dot(d, uR) / uVp.x, 2.0 * uFl * dot(d, uU) / uVp.y, cz * uPj.x + uPj.y, cz); gl_Position.xy += uJt * cz; vW = wp;\n' +
      '  if (m1_) { vec3 nf = normalize(M_ * (nc_ / S_)), n = nf; if (uSm > 0.5) { vec3 ns = normalize(M_ * (nq_ / S_)); n = dot(ns, nf) < 0.0 && uSm < 1.5 ? -ns : ns; }\n' +
      '    float li = (uAmb + (1.0 - uAmb) * max(0.0, dot(n, uLt))) * K_; vL = vec3(li); vN = n; vC = vec4(min(C_.rgb * li + G_, vec3(1.0)), C_.a); vT = vec2(U_.x + U_.y * aT.x, U_.z + U_.w * aT.y); vG = vec4(0.0); if (uPbV > 0.5) { vPx = 3.0; vN = n; vB = C_; vK = vec4(G_, K_); } else if (uVx > 0) { vec3 c = min(C_.rgb * (vec3(li) + vtxL(n, wp)) + G_, vec3(1.0)); if (uMt.w > 0.0) c = vmtl(n, wp, c); vC = vec4(c, C_.a); } else if (uPx > 0) { vPx = 1.0; vN = n; vB = C_; vK = vec4(G_, K_); } }\n' +
      '  else if (uMd == 4) { vL = vec3(iLi); vC = vec4(min(vec3(iLi) * uCol.rgb, vec3(1.0)), uCol.a); vT = iT; vG = vec4(0.0); }\n' +
      '  else { vL = aC.rgb; vC = vec4(min(aC.rgb * uCol.rgb, vec3(1.0)), uCol.a); vT = aT; vG = uMd == 2 ? vec4(0.0) : vec4(aF.rgb * aF.a, aF.a); if (uPx > 0) { vPx = 2.0; vB = uCol; } } }\n';
    const FS2 =
      FS.replace('#define DFX 0.0', 'in float vDf;\n#define DFX vDf')
        .replace(
          'in vec4 vF;',
          'vec4 vF; uniform vec4 uCp; in vec4 vG; in vec3 vL; uniform float uExr, uGn; uniform vec3 uExf; in vec3 vN; in vec4 vB; in vec4 vK; in float vPx; uniform vec3 uLt; uniform float uAmb; uniform int uLn; uniform vec4 uLp[16], uLc[16], uLd[16];',
        )
        .replace('if (uTex >= 1) c *=', 'if (uTex >= 1 && !PB_) c *=')
        .replace(
          '#define CIN vC',
          'vec4 C0; bool PB_ = false; uniform int uLon; uniform vec4 uLo[16], uLoC[16]; uniform vec3 uMk, uMg;\n#define CIN C0',
        )
        .replace('uniform sampler2D uBd;', '')
        .replace('texture(uBd,', 'texture(uS,') // 붙박이는 섞기 방식을 쓰지 않음 (그림 16 장 한도)
        .replace('void main() {', 'void shade() {') +
      // opx.setPixeLight — render.c FSM2 의 pxL · pxLit 와 같은 식
      SHG +
      GI[0] +
      'float SV_ = 1.0; uniform vec4 uMt;\n' +
      'vec3 pxL(vec3 n) { vec3 lc = vec3(0.0); for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 d = uLp[k].xyz - vW; float dd = dot(d, d); if (dd > uLp[k].w) continue;\n' +
      '    float dl = sqrt(dd), f = dl < 1e-6 ? 1.0 : max(0.0, dot(n, d) / dl); if (f <= 0.0) continue; float kk = 1.0 - dd / uLp[k].w; f *= 2.4 * uLc[k].w / (1.0 + dd / (16.0 * uLc[k].w)) * kk * kk;\n' +
      '    if (uLd[k].w > -1.5 && dl > 1e-6) { float ca = -dot(d, uLd[k].xyz) / dl, c0 = uLd[k].w; if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } }\n' +
      '    if (LSQ && k < uLsN) f *= lsV(k, uLp[k].xyz, uLd[k].xyz, vW, n); lc += f * uLc[k].rgb; }\n' +
      '  for (int k = 0; k < 16; k++) { if (k >= uLon) break; vec3 d = uLo[k].xyz - vW; float dd = dot(d, d), dl = sqrt(dd), f = dl < 1e-9 ? 1.0 : max(0.0, dot(n, d) / dl); lc += f * uLo[k].w / (1.0 + dd / 16.0) * uLoC[k].rgb; } return lc; }\n' +
      'vec3 mtl(vec3 n, vec3 base) { vec3 v = normalize(vW - uEye), r = reflect(v, n); float t = clamp((r.y + 0.6) / 1.0, 0.0, 1.0); t = t * t * (3.0 - 2.0 * t);\n' +
      '  float rl = max(0.0, dot(r, uLt)), r2 = rl * rl, r4 = r2 * r2, sp = ((rl > 0.85 ? pow(rl, 60.0) * 320.0 : 0.0) + r4 * r4 * 40.0) * SV_; float q = clamp((uMt.w - 0.9) / 0.1, 0.0, 1.0), ex = 300.0 + 2700.0 * q, ka = 2.5 * (1.0 + 5.0 * q), kb = 0.4 * (1.0 - 0.9 * q); vec3 lg = vec3(0.0);\n' +
      '  for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 dl = uLp[k].xyz - vW; float dd = dot(dl, dl), R2 = 576.0 * uLc[k].w; if (dd > R2 || dd < 1e-10) continue; float s2 = dot(r, dl) / sqrt(dd); if (s2 <= 0.6) continue; float kk = 1.0 - dd / R2;\n' +
      '    lg += uLc[k].rgb * uLc[k].w * (pow(s2, ex) * ka + pow(s2, 24.0) * kb) * kk * kk / (1.0 + dd * 0.05) * 3.0; }\n' +
      '  return min(vec3(1.0), base * (1.0 - uMt.w) + uMt.rgb * (mix(uMg, uMk, t) + vec3(sp / 255.0) + lg) * uMt.w); }\n' +
      'vec4 pxLit() { if (vPx < 1.5) { vec3 n = normalize(vN); if (SHQ) SV_ = shV(vW, n); float li = (uAmb + (1.0 - uAmb) * max(0.0, dot(n, uLt)) * SV_) * vK.a; if (uTex == 2) li = (uAmb + (1.0 - uAmb) * (0.62 * max(0.0, dot(n, uLt)) * SV_ + 0.38 * (0.55 + 0.45 * dot(n, uLt)) * (0.45 + 0.55 * SV_))) * vK.a; vec3 lt = vec3(li) + pxL(n); if (GIQ) lt *= giK(vW, n, lt); vec3 bc = min(vB.rgb * lt + vK.rgb, vec3(1.0)); if (uMt.w > 0.0) bc = mtl(n, bc); return vec4(bc, vB.a); }\n' +
      '  vec3 n = normalize(cross(dFdx(vW), dFdy(vW))); if (dot(n, uEye - vW) < 0.0) n = -n; float sk = SHQ ? shK(vW, n) : 1.0; vec3 lp = pxL(n), c = vC.rgb * sk + vB.rgb * lp; if (GIQ) c *= giK(vW, n, vec3(giT0(n) * sk) + lp); return vec4(min(c, vec3(1.0)), vC.a); }\n' +
      // opx.setMaterial — render.c FSM2 의 pbr 와 같은 식
      'uniform vec4 uPb, uPe; uniform float uHdr; uniform int uEnv; uniform highp sampler2D uEnA, uEnB; uniform vec3 uEnC, uEnL, uEnH;\n' + // 환경 반사 (render.c 와 같은 글)
      'vec2 enU(vec3 d) { return vec2(atan(d.z, d.x) * 0.15915494 + 0.5, acos(clamp(d.y, -1.0, 1.0)) * 0.31830989); }\n' +
      'vec3 enB(vec2 u, float k) { return texture(uEnB, vec2(u.x, (k * 64.0 + clamp(u.y * 64.0, 0.5, 63.5)) / 384.0)).rgb; }\n' +
      'vec3 enR(vec3 r, float ro) { if (uEnv > 1) { vec3 t = max((uEnH - vW) / r, (uEnL - vW) / r); float k = min(t.x, min(t.y, t.z)); if (k > 0.0) r = normalize(vW + r * k - uEnC); }\n' +
      '  vec2 u = enU(r); vec3 a = texture(uEnA, u).rgb, a2 = texture(uEnA, vec2(fract(u.x + 0.5) - 0.5, u.y)).rgb; if (abs(u.x - 0.5) > 0.25) a = a2;\n' +
      '  if (ro < 0.15) return mix(a, enB(u, 0.0), clamp((ro - 0.05) / 0.1, 0.0, 1.0)); if (ro < 0.3) return mix(enB(u, 0.0), enB(u, 1.0), (ro - 0.15) / 0.15); if (ro < 0.5) return mix(enB(u, 1.0), enB(u, 2.0), (ro - 0.3) / 0.2);\n' +
      '  if (ro < 0.7) return mix(enB(u, 2.0), enB(u, 3.0), (ro - 0.5) / 0.2); return mix(enB(u, 3.0), enB(u, 4.0), (ro - 0.7) / 0.3); }\n' +
      'vec3 gx(vec3 n, vec3 v, vec3 l, float nv, float a, vec3 f0, vec3 dif, vec3 rad) { float nl = dot(n, l); if (nl <= 0.0) return vec3(0.0); vec3 h = normalize(v + l); float nh = max(dot(n, h), 0.0), vh = max(dot(v, h), 0.0), a2 = a * a;\n' +
      '  float d = nh * nh * (a2 - 1.0) + 1.0, D = a2 / (d * d), V = 0.5 / max(nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2), 1e-4); vec3 F = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);\n' +
      '  return (dif * (1.0 - F) + min(D * V, 200.0) * F) * rad * nl; }\n' +
      'vec4 pbr() { vec4 tx = uTex >= 1 ? texture(uS, vT) : vec4(1.0); vec3 n = normalize(vN), v = normalize(uEye - vW); float me = uPb.y, ro = uPb.z, ao = 1.0, fl = uPb.w; bool fe = fl > 3.5; if (fe) fl -= 4.0; bool fo = fl > 1.5; if (fo) fl -= 2.0;\n' +
      '  if (fl > 0.5) { vec3 p1 = dFdx(vW), p2 = dFdy(vW), q2 = cross(p2, n), q1 = cross(n, p1); vec2 a = dFdx(vT), b = dFdy(vT); vec3 T = q2 * a.x + q1 * b.x, B = q2 * a.y + q1 * b.y; float im = 1.0 / sqrt(max(max(dot(T, T), dot(B, B)), 1e-24)); vec3 m = texture(uTL0, vT).xyz * 2.0 - 1.0; m.xy *= uPe.w; if (dot(cross(p1, p2), n) < 0.0) im = -im; n = normalize(T * (im * m.x) - B * (im * m.y) + n * m.z); }\n' +
      '  if (fo) { vec3 o = texture(uTL1, vT).rgb; ao = o.r; ro *= o.g; me *= o.b; } ro = clamp(ro, 0.045, 1.0); vec3 al = pow(vB.rgb * tx.rgb, vec3(2.2)), f0 = mix(vec3(0.04), al, me), dif = al * (1.0 - me); float nv = max(dot(n, v), 1e-3), a = ro * ro, A = pow(uAmb, 2.2), K = pow(vK.a, 2.2);\n' +
      '  vec3 gn_ = normalize(vN); SV_ = (SHQ ? shV(vW, gn_) : 1.0) * smoothstep(0.0, 0.12, dot(gn_, uLt)); vec3 c = gx(n, v, uLt, nv, a, f0, dif, vec3((1.0 - A) * K * SV_));\n' +
      '  for (int k = 0; k < 16; k++) { if (k >= uLn) break; vec3 d = uLp[k].xyz - vW; float dd = dot(d, d); if (dd > uLp[k].w || dd < 1e-10) continue; float dl = sqrt(dd), kk = 1.0 - dd / uLp[k].w, f = 2.4 * uLc[k].w / (1.0 + dd / (16.0 * uLc[k].w)) * kk * kk;\n' +
      '    if (uLd[k].w > -1.5) { float ca = -dot(d, uLd[k].xyz) / dl, c0 = uLd[k].w; if (ca <= c0) continue; float c1 = cos(acos(c0) * 0.7); if (ca < c1) { float t = (ca - c0) / (c1 - c0); f *= t * t * (3.0 - 2.0 * t); } }\n' +
      '    if (LSQ && k < uLsN) f *= lsV(k, uLp[k].xyz, uLd[k].xyz, vW, normalize(vN)); c += gx(n, v, d / dl, nv, a, f0, dif, pow(uLc[k].rgb * f, vec3(2.2))); }\n' +
      '  for (int k = 0; k < 16; k++) { if (k >= uLon) break; vec3 d = uLo[k].xyz - vW; float dd = dot(d, d); if (dd < 1e-10) continue; c += gx(n, v, d / sqrt(dd), nv, a, f0, dif, pow(uLo[k].w / (1.0 + dd / 16.0) * uLoC[k].rgb, vec3(2.2))); }\n' +
      '  vec3 r = reflect(-v, n), S = pow(uMk, vec3(2.2)), Gd = pow(uMg, vec3(2.2)); float w = mix(0.12, 1.0, ro); vec3 ev = mix(Gd, S, smoothstep(-w, w, r.y + 0.05)), ir = vec3(mix(0.75, 1.2, n.y * 0.5 + 0.5)); if (uEnv > 0) { ev = enR(r, ro); ir = enB(enU(n), 5.0); }\n' +
      '  vec4 q = ro * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04); float a4 = min(q.x * q.x, exp2(-9.28 * nv)) * q.x + q.y; vec2 ab = vec2(-1.04, 1.04) * a4 + q.zw;\n' +
      '  vec3 ga = dif * A * ir * K; if (GIQ) { vec3 g = giG(vW, normalize(vN)); ga = dif * g; ev *= clamp(dot(g, vec3(0.33)) / max(A, 1e-3), 0.0, 1.0); } c += (ev * (f0 * ab.x + ab.y) * K + ga) * ao; vec3 em = pow(vK.rgb, vec3(2.2)); if (fe) em += pow(texture(uTL2, vT).rgb, vec3(2.2)) * uPe.rgb; else em += uPe.rgb; c += em;\n' +
      '  c = pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); if (uHdr < 0.5) c = min(c, vec3(1.0)); return vec4(c, vB.a * tx.a); }\n' +
      'void main() { if (uCp.w > -1e29 && dot(uCp.xyz, vW) < uCp.w) discard; C0 = vC; if (PBQ && vPx > 2.5) { PB_ = true; C0 = pbr(); } else if (vPx > 0.5 && (uLn > 0 || uLon > 0) || vPx > 0.5 && vPx < 1.5) C0 = pxLit(); else if (SHQ || GIQ) { vec3 n = dot(vN, vN) > 0.1 ? normalize(vN) : shFN(vW, uEye); float sk_ = SHQ ? shK(vW, n) : 1.0; if (uTex == 2) sk_ = 0.4 + 0.6 * sk_; C0.rgb *= sk_; if (GIQ) C0.rgb *= giK(vW, n, vec3(giT0(n) * sk_)); } float dist = length(vW - uEye), A = 0.0; if (uExr > 0.0 && dist > uExr) A = min(1.0, (dist - uExr) / uExr); vec3 gc = uExf; float F = A;\n' +
      '  if (uGn > 0.0 && vG.a > 0.002) { float t = clamp((dist - 0.45 * uGn) / (0.5 * uGn), 0.0, 1.0); t = t * t * (3.0 - 2.0 * t); float g = t * vG.a;\n' +
      '    if (g > 0.0) { vec3 G3 = min(vG.rgb / vG.a * vL, vec3(1.0)); float B = 1.0 - (1.0 - g) * (1.0 - A); gc = (G3 * g * (1.0 - A) + uExf * A) / B; F = B; } }\n' +
      '  vF = vec4(gc, F); shade(); }\n';
    // 붙박이 프로그램 두 판: 가벼운 판 (그림자 · 현실적인 재질이 없는 프레임) · 다 있는 판 (처음 필요할 때 만듦) — render.c rtProgPick 과 같음
    // 깊이만 쓰는 판 (그림자 지도 · 깊이 먼저 깔기): 2 = 꽉 찬 것 (버림 없음) · 3 = 잎 · 디더 (render r03 rtDepOK 와 같음)
    const FD0 = '#version 300 es\nprecision mediump float; out vec4 o; void main() { o = vec4(1.0); }\n';
    const FD1 =
      '#version 300 es\nprecision highp float; precision highp int; uniform sampler2D uS; uniform int uTex; uniform vec2 uTz; uniform float uDf; in vec2 vT; in float vDf; out vec4 o;\n' +
      'void main() { float df_ = uDf + vDf; if (df_ != 0.0) { float dh = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); if (df_ > 0.0 ? dh >= df_ : dh < -df_) discard; }\n' +
      '  if (uTex == 2) { float a = texture(uS, vT, 0.75).a; vec2 g = vT * uTz; float md = max(dot(dFdx(g), dFdx(g)), dot(dFdy(g), dFdy(g))), lod = max(0.0, 0.5 * log2(max(md, 1e-8)) + 0.75); if (a * (1.0 + lod * 0.25) < 0.5) discard; } o = vec4(1.0); }\n';
    g3.mk = full => {
      const v2 = sh(gl.VERTEX_SHADER, VS2),
        f2 =
          v2 &&
          sh(
            gl.FRAGMENT_SHADER,
            full === 2
              ? FD0
              : full === 3
                ? FD1
                : FS2.replace(
                    '\n',
                    full
                      ? '\n#define SHQ (uShOn > 0)\n#define LSQ (uLsN > 0)\n#define PBQ true\n#define GIQ (uGiOn > 0)\n'
                      : '\n#define SHQ false\n#define LSQ false\n#define PBQ false\n#define GIQ false\n',
                  ),
          );
      if (f2) {
        const p2 = gl.createProgram();
        gl.attachShader(p2, v2);
        gl.attachShader(p2, f2);
        gl.linkProgram(p2);
        if (gl.getProgramParameter(p2, gl.LINK_STATUS)) {
          g3.U2 = {};
          for (const n of [
            'uVp',
            'uJt',
            'uPj',
            'uS',
            'uTex',
            'uTz',
            'uLb',
            'uDf',
            'uWn',
            'uWu',
            'uEye',
            'uWb',
            'uWl',
            'uWc',
            'uWq',
            'uWk',
            'uWf',
            'uE',
            'uR',
            'uU',
            'uFw',
            'uFl',
            'uCol',
            'uExr',
            'uGn',
            'uExf',
            'uMd',
            'uM',
            'uMs',
            'uMp',
            'uGl',
            'uLt',
            'uAmb',
            'uSky',
            'uSm',
            'uUv',
            'uIm',
            'uPx',
            'uLn',
            'uLp',
            'uLc',
            'uLd',
            'uMt',
            'uVLon',
            'uVx',
            'uVLn',
            'uVLp',
            'uVLc',
            'uVLd',
            'uVLo',
            'uVLoC',
            'uMk',
            'uMg',
            'uCp',
            'uShOn',
            'uShM',
            'uShE',
            'uShR',
            'uShU',
            'uShF',
            'uShL',
            'uShC',
            'uShP',
            'uShQ',
            'uSnE',
            'uSnC',
            'uSnP',
            'uSfE',
            'uSfC',
            'uSfP',
            'uShA',
            'uLsN',
            'uLsP',
            'uLsZ',
            'uLsR',
            'uLsU',
            'uEnv',
            'uEnA',
            'uEnB',
            'uEnC',
            'uEnL',
            'uEnH',
            'uPbV',
            'uPb',
            'uPe',
            'uHdr',
            'uLon',
            'uLo',
            'uLoC',
            'uPl',
            'uGiOn',
            'uGi',
          ])
            g3.U2[n] = gl.getUniformLocation(p2, n);
          gl.useProgram(p2);
          gl.uniform1i(g3.U2.uS, 0);
          gl.uniform1i(gl.getUniformLocation(p2, 'uPal'), 20);
          gl.uniform1i(g3.U2.uShM, 9);
          gl.uniform1i(g3.U2.uEnA, 14);
          gl.uniform1i(g3.U2.uEnB, 15);
          gl.uniform1i(g3.U2.uEnv, 0);
          giTx(p2);
          TDU.forEach((u, q) => gl.uniform1i(gl.getUniformLocation(p2, q < 8 ? 'uTL' + q : 'uTW' + (q - 8)), u));
          for (const n of ['uTdN', 'uTdO', 'uTdH', 'uTdT', 'uTdB']) g3.U2[n] = gl.getUniformLocation(p2, n);
          gl.useProgram(prog);
          g3[full === 2 ? 'pD' : full === 3 ? 'pE' : full ? 'pB' : 'pA'] = [p2, g3.U2];
          if (!g3.p2) g3.p2 = p2;
          if (!g3.vao2) g3.vao2 = gl.createVertexArray();
        } else console.warn('GLManager 링크 (지형):', gl.getProgramInfoLog(p2));
      }
    };
    g3.mk(false);
    g3.prog = p;
    return true;
  }
  const TDU = [1, 2, 3, 4, 5, 6, 10, 11, 12, 13]; // (0.10.2) 가까운 땅 직접 칠하기: 겹 그림 8 · 몫 그림 2 의 텍스쳐 칸 (0 그림 · 7 섞기 · 9 그림자 피함)
  g3.td = {};
  const tdGet = id => g3.td[id] || (g3.td[id] = { L: [], W: [], nx: 0, nz: 0, P: new Float32Array(40) });
  function umipPut(ti) {
    if (!ti || !ti.um) return;
    for (let L = 1; L < ti.um.length; L++) {
      const q = ti.um[L];
      if (q) gl.texImage2D(gl.TEXTURE_2D, L, gl.RGBA, q.w, q.h, 0, gl.RGBA, gl.UNSIGNED_BYTE, q.d);
    }
  }
  function g3Buf(old, p, n) {
    // 붙박이 버퍼 만들기 · 바꾸기 → id
    if (!g3Init() || !g3.p2) return 0;
    let id = old > 0 && g3.rb[old] ? old : g3.rb.indexOf(null, 1);
    if (id < 0) id = g3.rb.length;
    if (!g3.rb[id]) g3.rb[id] = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, g3.rb[id]);
    gl.bufferData(gl.ARRAY_BUFFER, u8().subarray(p, p + n * 28), gl.STATIC_DRAW);
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    return id;
  }
  // opx.setShadow: 빛 카메라 (U[512 ~ 539] · render.c shCamW) 로 붙박이 목록을 깊이 지도에 한 번 더 그림
  function g3Dep() {
    if (g3.dep === undefined) {
      g3.mk(2);
      g3.mk(3);
      g3.dep = !!(g3.pD && g3.pE);
    }
    return g3.dep;
  }
  // 이번 프레임 그림자: su = 셰이더 값 (render.c SHU) · sv = 칸마다 20 (E R U F · 초점 · 깊이 식 둘 · 칸 x y 크기 · 목록 처음 · 개수) · si = 항목 번호 · sn = 항목 모두
  function g3ShIn(u, v, nv, idx, ni, all) {
    if (!u) {
      g3.su = null;
      return;
    }
    const M = memOf().buffer;
    g3.su = new Float32Array(M, u, 112).slice();
    g3.sv = new Float32Array(M, v, nv * 20).slice();
    g3.sx = new Int32Array(M, idx, ni).slice();
    g3.sn = all;
  }
  function g3Shadow(ip, up) {
    const Q = g3.su;
    if (!Q || Q[1] < 16) return false;
    const W = Q[27],
      H = Q[28],
      nv = g3.sv.length / 20;
    const of = gl.getParameter(gl.FRAMEBUFFER_BINDING); // 판을 만들기 전에 (만드는 동안 바뀜)
    if (!g3.sh || g3.sh.W !== W || g3.sh.H !== H) {
      if (g3.sh) {
        gl.deleteFramebuffer(g3.sh.fb);
        gl.deleteTexture(g3.sh.t);
      }
      const t = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, t);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH_COMPONENT24, W, H, 0, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT, null);
      for (const [k, v] of [
        [gl.TEXTURE_MIN_FILTER, gl.NEAREST],
        [gl.TEXTURE_MAG_FILTER, gl.NEAREST],
        [gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE],
        [gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE],
      ])
        gl.texParameteri(gl.TEXTURE_2D, k, v);
      const fb = gl.createFramebuffer();
      gl.bindFramebuffer(gl.FRAMEBUFFER, fb);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, t, 0);
      gl.drawBuffers([gl.NONE]);
      gl.readBuffer(gl.NONE);
      g3.sh = { W, H, t, fb, ok: gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE };
      gl.bindTexture(gl.TEXTURE_2D, null);
      gl.bindFramebuffer(gl.FRAMEBUFFER, of);
    }
    if (!g3.sh.ok) return false;
    if (!nv) return true;
    gl.bindFramebuffer(gl.FRAMEBUFFER, g3.sh.fb);
    gl.colorMask(false, false, false, false);
    gl.activeTexture(gl.TEXTURE9);
    gl.bindTexture(gl.TEXTURE_2D, null);
    gl.activeTexture(gl.TEXTURE0);
    for (let k = 1; k <= nv; k++) {
      if (g3Dep()) {
        g3Ret(ip, g3.sn, up, k, 1);
        g3Ret(ip, g3.sn, up, k, 2);
      } else g3Ret(ip, g3.sn, up, k);
    }
    gl.disable(gl.SCISSOR_TEST);
    gl.colorMask(true, true, true, true);
    gl.bindFramebuffer(gl.FRAMEBUFFER, of);
    return true;
  }
  function g3ShU(U, Q) {
    // 그림자 값 (Q = su) 을 셰이더에
    const on = Q && Q[0] > 0,
      ln = Q ? Q[31] | 0 : 0;
    gl.uniform1i(U.uShOn, on ? 1 : 0);
    gl.uniform1i(U.uLsN, ln);
    if (!Q) return;
    const v = (n, o) => gl.uniform3f(U[n], Q[o], Q[o + 1], Q[o + 2]);
    gl.activeTexture(gl.TEXTURE9);
    gl.bindTexture(gl.TEXTURE_2D, g3.sh.t);
    gl.activeTexture(gl.TEXTURE0);
    gl.uniform4f(U.uShA, 1 / Q[27], 1 / Q[28], Q[29], 0);
    if (on) {
      v('uShE', 8);
      v('uShR', 11);
      v('uShU', 14);
      v('uShF', 17);
      v('uShC', 20);
      v('uShL', 23);
      v('uSnP', 32);
      v('uSnE', 35);
      v('uSnC', 38);
      v('uSfP', 41);
      v('uSfE', 44);
      v('uSfC', 47);
      gl.uniform4f(U.uShP, Q[1], Q[3], Q[2], Q[26]);
      gl.uniform4f(U.uShQ, Q[6], Q[7], Q[4], Q[5]);
    }
    if (ln) {
      gl.uniform4fv(U.uLsP, Q.subarray(50, 50 + ln * 4));
      gl.uniform4fv(U.uLsZ, Q.subarray(66, 66 + ln * 4));
      gl.uniform3fv(U.uLsR, Q.subarray(82, 82 + ln * 3));
      gl.uniform3fv(U.uLsU, Q.subarray(94, 94 + ln * 3));
    }
  }
  // 간접광 (opx.setIndirect): 격자 그림 = 칸 21 · 화면 공간 = 칸 22 (셰이더 글과 값은 C 가 넘김)
  function giTx(p) {
    gl.uniform1i(gl.getUniformLocation(p, 'uGiT'), 21);
    gl.uniform1i(gl.getUniformLocation(p, 'uGiS'), 22);
  }
  function giUp(p, w, h, y, n) {
    gl.activeTexture(gl.TEXTURE0);
    const nw = !g3.giT;
    if (nw) g3.giT = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, g3.giT);
    gl.pixelStorei(gl.UNPACK_FLIP_Y_WEBGL, false);
    gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
    if (nw) {
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA16F, w, h, 0, gl.RGBA, gl.FLOAT, null);
      for (const k of [gl.TEXTURE_MIN_FILTER, gl.TEXTURE_MAG_FILTER]) gl.texParameteri(gl.TEXTURE_2D, k, gl.LINEAR);
      for (const k of [gl.TEXTURE_WRAP_S, gl.TEXTURE_WRAP_T]) gl.texParameteri(gl.TEXTURE_2D, k, gl.CLAMP_TO_EDGE);
    }
    const o = p + y * w * 16;
    gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, y, w, n, gl.RGBA, gl.FLOAT, new Float32Array(memOf().buffer, o, w * n * 4));
    gl.bindTexture(gl.TEXTURE_2D, null);
  }
  function giU(U, on) {
    const q = on && g3.giT ? g3.gi : null;
    gl.uniform1i(U.uGiOn, q ? 1 : 0);
    if (q) gl.uniform4fv(U.uGi, q.u);
    for (const [k, t] of [
      [21, q ? g3.giT : null],
      [22, q && q.ss >= 0 ? px.t[q.ss] : null],
    ]) {
      gl.activeTexture(gl.TEXTURE0 + k);
      gl.bindTexture(gl.TEXTURE_2D, t);
    }
    gl.activeTexture(gl.TEXTURE0);
  }
  g3.env = []; // 환경 반사 (render.c ENVS): { a, b 텍스쳐, z 구역 값 }
  function g3Envt(i, A, aw, ah, B) {
    const E = g3.env[i] || (g3.env[i] = {});
    if (!E.a) {
      E.a = gl.createTexture();
      E.b = gl.createTexture();
    }
    const M = memOf().buffer;
    gl.activeTexture(gl.TEXTURE0);
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 4);
    gl.getError();
    for (const [t, w, h, p, m] of [
      [E.a, aw, ah, A, 1],
      [E.b, 128, 384, B, 0],
    ]) {
      gl.bindTexture(gl.TEXTURE_2D, t);
      gl.texImage2D(
        gl.TEXTURE_2D,
        0,
        gl.RGBA16F,
        w,
        h,
        0,
        gl.RGBA,
        gl.FLOAT,
        new Float32Array(M.slice(p, p + w * h * 16)),
      );
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.REPEAT);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
      if (m) {
        gl.generateMipmap(gl.TEXTURE_2D);
        m === 1 && gl.getError() !== gl.NO_ERROR
          ? gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR)
          : gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
      } else gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    }
    gl.bindTexture(gl.TEXTURE_2D, null);
  }
  function g3EnvU(U, i) {
    const E = i >= 0 ? g3.env[i] : null;
    if (!E || !E.a) {
      gl.uniform1i(U.uEnv, 0);
      return;
    }
    gl.activeTexture(gl.TEXTURE14);
    gl.bindTexture(gl.TEXTURE_2D, E.a);
    gl.activeTexture(gl.TEXTURE15);
    gl.bindTexture(gl.TEXTURE_2D, E.b);
    gl.activeTexture(gl.TEXTURE0);
    gl.uniform1i(U.uEnv, i ? 2 : 1);
    if (i && E.z) {
      const z = E.z;
      gl.uniform3f(U.uEnC, z[0], z[1], z[2]);
      gl.uniform3f(U.uEnL, z[3], z[4], z[5]);
      gl.uniform3f(U.uEnH, z[6], z[7], z[8]);
    }
  }
