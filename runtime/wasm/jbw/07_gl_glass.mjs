  // opx.setRealTransp — render.c rtGLFront / rtGLComp 와 같은 식 (WebGL2): 3D 를 장면 판 (색 · 깊이 텍스쳐) 에 그린 뒤 투명체 두께 · 앞면과 합성해 화면에
  const rt = { ok: -1, w: 0, h: 0, active: false, nf: 0, nb: 0 };
  function rtInit() {
    if (rt.ok >= 0) return rt.ok;
    rt.ok = 0;
    if (!g3Init() || !gl.getExtension('EXT_color_buffer_float')) return 0;
    rt.f32 = !!gl.getExtension('EXT_float_blend');
    const sh = (t, src) => {
      const x = gl.createShader(t);
      gl.shaderSource(x, src);
      gl.compileShader(x);
      if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) {
        console.warn('사실적 투명 셰이더:', gl.getShaderInfoLog(x));
        return null;
      }
      return x;
    };
    const mk = (vs, fs) => {
      const v = sh(gl.VERTEX_SHADER, vs),
        f = v && sh(gl.FRAGMENT_SHADER, fs);
      if (!f) return null;
      const p = gl.createProgram();
      gl.attachShader(p, v);
      gl.attachShader(p, f);
      gl.linkProgram(p);
      return gl.getProgramParameter(p, gl.LINK_STATUS) ? p : null;
    };
    const VS =
      '#version 300 es\nlayout(location=0) in vec3 aP; layout(location=1) in vec4 aC; layout(location=2) in vec4 aN; layout(location=3) in vec4 aB; layout(location=4) in float aS; uniform vec2 uVp, uJt; uniform vec4 uPj; out vec4 vC; out vec4 vN; out vec4 vB; out float vZ; out float vS;\n' +
      'void main() { float z = aP.z; gl_Position = vec4((aP.x / uVp.x * 2.0 - 1.0) * z, (1.0 - aP.y / uVp.y * 2.0) * z, z * uPj.x + uPj.y, z); gl_Position.xy += uJt * z; vC = aC; vN = aN; vB = aB; vZ = z; vS = aS; }\n';
    const FSF =
      '#version 300 es\nprecision highp float; in vec4 vC; in vec4 vN; in vec4 vB; in float vZ; in float vS; layout(location=0) out vec4 o0; layout(location=1) out vec4 o1; layout(location=2) out vec4 o2; layout(location=3) out vec4 o3;\n' +
      'void main() { o0 = vec4(vN.x, vN.y, vZ, vN.w); o1 = vC; o2 = vB; o3 = vec4(abs(vS), 0.0, 0.0, 1.0); }\n'; // o3 = 굴절률
    const FST =
      '#version 300 es\nprecision highp float; in vec4 vC; in vec4 vN; in vec4 vB; in float vZ; in float vS; uniform highp sampler2D uSD; out vec4 o;\n' +
      'void main() { if (vN.w < 0.0) discard; float d = texelFetch(uSD, ivec2(gl_FragCoord.xy), 0).r; if (gl_FragCoord.z > d + 1e-6) discard; o = vec4(vS > 0.0 ? -vZ : vZ, vS > 0.0 ? 1.0 : -1.0, 0.0, 0.0); }\n';
    const VSQ = '#version 300 es\nlayout(location=0) in vec2 aQ; void main() { gl_Position = vec4(aQ, 0.0, 1.0); }\n';
    const FSC =
      '#version 300 es\nprecision highp float; uniform sampler2D uSC, uTH, uFN, uFC, uFB, uMR, uMN, uMB, uMC, uBN, uFX, uHZ; uniform float uMRo, uPh; uniform vec3 uHS; uniform highp sampler2D uSD; uniform vec2 uVp, uAB; uniform float uF, uTr; uniform vec3 uUp, uLc, uSk, uGr; uniform int uLn; uniform vec4 uLq[16]; out vec4 o;\n' +
      'float lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n' +
      'vec4 tFN(vec2 p) { return uPh > 0.5 ? texture(uMN, p) : texture(uFN, p); } vec4 tFC(vec2 p) { return uPh > 0.5 ? texture(uMB, p) : texture(uFC, p); } vec4 tFB(vec2 p) { return uPh > 0.5 ? texture(uMB, p) : texture(uFB, p); }\n' +
      'vec4 colAt(vec2 p) { vec4 c = texture(uSC, p); vec4 fs = texture(uMN, p); float zq = lz(texture(uSD, p).r); if (fs.z > 0.0 && fs.z < zq + fs.z * 0.02) c = vec4(texture(uMC, p).rgb * c.a, c.a); return c; }\n' + // (0.10.2) 비칠 곳이 금속이면 반사 · 반짝임까지 끝난 색
      'float trc(vec3 d, vec3 Pf, vec3 n, float eta, float op, float th, float z0, out vec2 su, out vec3 od) { su = vec2(-1.0); vec2 su0 = (uVp * 0.5 + uF * Pf.xy / Pf.z) / uVp; bool beh = false; vec3 t1 = refract(d, n, 1.0 / eta), P0 = Pf; od = t1;\n' + // (0.10.2) 실제 앞면 · 뒷면으로 꺾고 (못 나가면 안에서 튕김) 장면까지
      ' if (op <= 0.0) { bool ok = false; for (int b = 0; b < 4; b++) { if (ok) break; bool toB = t1.z >= 0.0; float L = max(th, z0 * 0.002); vec3 nb = vec3(0.0, 0.0, -1.0); bool got = false;\n' +
      '  for (int it = 0; it < 3; it++) { vec3 Q = P0 + t1 * L; if (Q.z < 0.05) break; vec2 sp = (uVp * 0.5 + uF * Q.xy / Q.z) / uVp; if (sp.x < 0.0 || sp.y < 0.0 || sp.x > 1.0 || sp.y > 1.0) break; vec4 s4 = toB ? texture(uBN, sp) : texture(uFN, sp); if (s4.z <= 0.0) break;\n' +
      '   vec3 V = vec3((sp * uVp - uVp * 0.5) / uF, 1.0) * s4.z; nb = normalize(vec3(s4.xy, -sqrt(max(0.0, 1.0 - dot(s4.xy, s4.xy))))); got = true; float dn = dot(t1, nb); if (abs(dn) < 1e-3) break; L = clamp(dot(V - P0, nb) / dn, 0.0, z0 * 3.0); }\n' +
      '  { float Le = got ? L : min(th, z0 * 3.0); for (int q = 1; q <= 8; q++) { vec3 Qq = P0 + t1 * (Le * float(q) / 8.0); if (Qq.z < 0.05) break; vec2 sq = (uVp * 0.5 + uF * Qq.xy / Qq.z) / uVp; if (sq.x < 0.0 || sq.y < 0.0 || sq.x > 1.0 || sq.y > 1.0) break; if (Qq.z >= lz(texture(uSD, sq).r)) { su = sq; od = t1; return 1.0; } } }     if (!got) { if (b == 0) P0 += t1 * min(th, z0 * 3.0); ok = true; break; } P0 += t1 * L; vec3 N = dot(t1, nb) > 0.0 ? -nb : nb; vec3 t2 = refract(t1, N, eta); if (dot(t2, t2) > 1e-6) { t1 = t2; ok = true; } else t1 = reflect(t1, N); }\n' +
      '  if (!ok) return -1.0; }\n' +
      ' od = t1; float sA = 0.0, sB = -1.0, st = 0.0, ds = z0 * 0.01; vec2 lp = uVp * 0.5 + uF * P0.xy / P0.z; { float h = z0 * 0.01; vec3 Qh = P0 + t1 * h; if (Qh.z > 0.05) { vec2 fh = uVp * 0.5 + uF * Qh.xy / Qh.z; float m0 = (abs(fh.x - lp.x) + abs(fh.y - lp.y)) / h; if (m0 > 1e-6) ds = clamp(2.0 / m0, z0 * 1e-4, z0 * 2.0); } }\n' +
      ' for (int it = 0; it < 400; it++) { if (uHS.z > 0.5 && lp.x >= 0.0 && lp.y >= 0.0 && lp.x <= uVp.x && lp.y <= uVp.y) { float tm = texture(uHZ, (floor(lp / 8.0) + 0.5) / uHS.xy).r; float st2 = st, ds2 = ds; vec2 lp2 = lp; for (int k = 0; k < 8; k++) { float tn = st2 + ds2; vec3 Qs = P0 + t1 * tn; if (Qs.z < 0.05) break; vec2 fs = uVp * 0.5 + uF * Qs.xy / Qs.z; float ms = abs(fs.x - lp2.x) + abs(fs.y - lp2.y); if (ms > 3.0 && ds2 > z0 * 1e-4) { ds2 *= 0.5; continue; } if (fs.x < 0.0 || fs.y < 0.0 || fs.x > uVp.x || fs.y > uVp.y || abs(fs.x - lp.x) > 8.0 || abs(fs.y - lp.y) > 8.0 || Qs.z >= tm) break; st2 = tn; lp2 = fs; if (ms < 1.5) ds2 *= min(2.0, 2.2 / max(ms, 0.05)); if (st2 > z0 * 200.0) break; } if (st2 > st) { st = st2; lp = lp2; ds = ds2; su = lp / uVp; sA = st; continue; } }\n' +
      '  float tn = st + ds; vec3 Qk = P0 + t1 * tn; if (Qk.z < 0.05) break; vec2 fp = uVp * 0.5 + uF * Qk.xy / Qk.z; float mv = abs(fp.x - lp.x) + abs(fp.y - lp.y); if (mv > 3.0 && ds > z0 * 1e-4) { ds *= 0.5; continue; }\n' +
      '  if (fp.x < 0.0 || fp.y < 0.0 || fp.x > uVp.x || fp.y > uVp.y) break; st = tn; lp = fp; su = fp / uVp; float zs = lz(texture(uSD, su).r), dz = Qk.z - zs; if (dz >= 0.0) { if (dz <= max(abs(t1.z) * ds * 2.0 + z0 * 0.002, zs * 0.06)) { sB = st; break; } beh = true; } sA = st; if (mv < 1.5) ds *= min(2.0, 2.2 / max(mv, 0.05)); if (st > z0 * 200.0) break; }\n' +
      ' if (sB > 0.0) { for (int k = 0; k < 6; k++) { float sm = (sA + sB) * 0.5; vec3 Qm = P0 + t1 * sm; vec2 sk = (uVp * 0.5 + uF * Qm.xy / Qm.z) / uVp; if (Qm.z >= lz(texture(uSD, sk).r)) { sB = sm; su = sk; } else sA = sm; } } if (sB <= 0.0 && beh) { su = su0; return 1.0; } return sB > 0.0 ? 1.0 : 0.0; }\n' +
      'vec4 c4(vec2 p, float fr) { vec2 o = vec2(max(fr * 0.5, 0.5)) / uVp; return 0.25 * (colAt(p + o) + colAt(p - o) + colAt(p + vec2(o.x, -o.y)) + colAt(p + vec2(-o.x, o.y))); }\n' +
      'vec4 smp(vec2 su, float fr, float z0, vec4 dflt) { if (su.x < 0.0 || su.y < 0.0 || su.x > 1.0 || su.y > 1.0 || lz(texture(uSD, su).r) <= z0) return dflt; vec4 c = colAt(su); vec4 ac = vec4(0.0); float aw = 0.0;\n' +
      ' if (fr <= 0.6) return c; for (int j = 0; j < 16; j++) { vec2 p2 = su + (vec2(float(j - (j / 4) * 4), float(j / 4)) - 1.5) * (fr * 0.6667) / uVp; if (p2.x < 0.0 || p2.y < 0.0 || p2.x > 1.0 || p2.y > 1.0 || lz(texture(uSD, p2).r) <= z0) continue; ac += colAt(p2); aw += 1.0; }\n' +
      ' if (aw > 0.0) { vec4 bl = ac / aw; c = mix(c, bl, min(1.0, fr - 0.6) * (1.0 - smoothstep(0.15, 0.35, dot(c.rgb - bl.rgb, vec3(0.3, 0.59, 0.11))) * smoothstep(0.75, 0.95, dot(c.rgb, vec3(0.3, 0.59, 0.11))))); } return c; }\n' +
      'void main() { vec2 px = gl_FragCoord.xy, uv = px / uVp; float dS = texture(uSD, uv).r; gl_FragDepth = dS; vec4 sc = texture(uSC, uv); vec4 fn = tFN(uv); float z0 = fn.z, zs = lz(dS);\n' +
      ' if (uPh > 0.5 && (z0 <= 0.0 || z0 > zs * 1.0001 || fn.w >= 0.0)) discard;\n' +
      ' if (z0 <= 0.0 || z0 > zs * 1.0001) { if (sc.a <= 0.0) discard; o = sc; return; }\n' +
      ' if (uPh < 0.5 && fn.w < 0.0) { vec4 fm0 = texture(uMN, uv); if (abs(fm0.z - z0) < z0 * 1e-3) { vec4 mc0 = texture(uMC, uv); if (mc0.a > 0.75) { o = vec4(mc0.rgb, 1.0); return; } } }\n' + // (0.10.2 · 최적화) 맨 앞 금속 = 1 단계 색 그대로
      ' vec4 t4 = texture(uTH, uv); float th = t4.r, op = floor(t4.g + 0.5); if (op > 0.0) th += op * zs; th = max(th, 0.0);\n' +
      ' vec2 nn = vec2(0.0); float k = 0.0; for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) { vec4 q = tFN((px + vec2(float(dx), float(dy))) / uVp); if (q.z > 0.0 && abs(q.z - z0) < z0 * 0.05) { nn += q.xy; k += 1.0; } }\n' +
      ' nn /= max(k, 1.0); vec3 n = normalize(vec3(nn, -sqrt(max(0.0, 1.0 - dot(nn, nn)))));\n' +
      ' vec3 v = vec3((px.x - uVp.x * 0.5) / uF, (px.y - uVp.y * 0.5) / uF, 1.0); float ct = abs(dot(n, v)) / length(v), e = 1.0 - ct, sch = 0.1 + 0.9 * e * e * e * e;\n' +
      ' vec4 S = tFC(uv), B = tFB(uv); float sg = fn.w, a0 = B.a; float Fv = a0 < 0.999 ? max(0.0, (S.a - a0) / (1.0 - a0)) : 0.0, F = min(1.0, max(Fv, sch));\n' +
      ' vec4 bg = sc; float trap = 0.0;\n' +
      ' if (uPh < 0.5) { float eta = texture(uFX, uv).r; if (eta < 0.5) eta = 1.4; float dsp = (eta - 1.0) * 0.03; vec3 dI = v / length(v), P0 = v * z0, od, o2; vec2 su, sur, sub; float hz = B.a;\n' + // (0.10.2 · 「실제 왜곡」) 색 갈라짐 · 눈동자 흐림
      '  float rg = trc(dI, P0, n, eta, op, th, z0, su, od); vec2 mv = su - uv; float kd = dsp / max(eta - 1.0, 0.05); sur = su - mv * kd; sub = su + mv * kd;\n' +
      '  float coc = rg > 0.5 ? length(mv * uVp) * 0.03 : 0.0;\n' +
      '  { vec2 d1 = (sur - su) * uVp, d2 = (sub - su) * uVp; if (length(d1) > 3.0) sur = su + d1 * (3.0 / length(d1)) / uVp; if (length(d2) > 3.0) sub = su + d2 * (3.0 / length(d2)) / uVp; }\n' +
      '  vec2 spx = su * uVp; float la = length(dFdx(spx)), lb = length(dFdy(spx)), fr = max(min(max(0.5 * max(la, lb), coc * hz * 3.0), 24.0), 3.0 * hz);\n' +
      '  if (rg < -0.5) trap = 1.0; else if (rg < 0.5) { float ue = dot(od, uUp); bg = vec4(min(vec3(1.0), (mix(uGr, uSk, smoothstep(0.0, 1.0, clamp(ue + 0.6, 0.0, 1.0))) + pow(1.0 - abs(ue), 3.0) * 0.35) * 0.6), 1.0); } else if (su.x >= 0.0) { vec4 cg = smp(su, fr, z0, bg); vec4 c0 = c4(su, fr); float kf = 1.0 - smoothstep(3.0, 10.0, max(la, lb)); bg = vec4(clamp(vec3(cg.r + (c4(sur, fr).r - c0.r) * kf, cg.g, cg.b + (c4(sub, fr).b - c0.b) * kf), 0.0, 1.0), cg.a); } }\n' +
      ' vec3 dd = v / length(v), rr = reflect(dd, n); float upr = dot(rr, uUp), tt = smoothstep(0.0, 1.0, clamp((upr + 0.6) / 1.0, 0.0, 1.0)), hz = pow(1.0 - abs(upr), 3.0) * 0.35;\n' +
      ' float spd = max(dot(rr, uLc), 0.0), spc = pow(spd, 200.0) * 2.5 + pow(spd, 12.0) * 0.35; vec3 Rc = mix(uGr, uSk, tt) + hz; vec3 P0 = v * z0; float hit = 0.0, hitM = 0.0; vec3 hc = vec3(0.0);\n' +
      ' float sp0 = 0.0; for (int k2 = 1; k2 <= 24; k2++) { if (rr.z <= -0.95 || (sg < -1.5 && uMRo > 0.5)) break; float st = z0 * 0.03 * pow(float(k2), 1.35); vec3 Q = P0 + rr * st; if (Q.z < 0.05) break; vec2 sp2 = vec2(uVp.x * 0.5 + uF * Q.x / Q.z, uVp.y * 0.5 + uF * Q.y / Q.z);\n' +
      '   if (sp2.x < 0.0 || sp2.y < 0.0 || sp2.x >= uVp.x || sp2.y >= uVp.y) break; float zq = lz(texture(uSD, sp2 / uVp).r);\n' +
      '   if (Q.z > zq) { float lo = sp0, hi = st; for (int b = 0; b < 6; b++) { float md = (lo + hi) * 0.5; vec3 Qm = P0 + rr * md; if (Qm.z < 0.05) { lo = md; continue; } vec2 sm = vec2(uVp.x * 0.5 + uF * Qm.x / Qm.z, uVp.y * 0.5 + uF * Qm.y / Qm.z); if (Qm.z > lz(texture(uSD, sm / uVp).r)) hi = md; else lo = md; }\n' +
      '     Q = P0 + rr * hi; sp2 = vec2(uVp.x * 0.5 + uF * Q.x / Q.z, uVp.y * 0.5 + uF * Q.y / Q.z); zq = lz(texture(uSD, sp2 / uVp).r); if (Q.z - zq < (st - sp0) * 0.35 + z0 * 0.06) { vec4 h4 = texture(uSC, sp2 / uVp); if (h4.a < 0.25) break; { vec4 fm = texture(uMN, sp2 / uVp); if (fm.z > 0.0 && abs(fm.z - zq) < fm.z * 0.02) { hitM = 1.0; if (uPh < 0.5) h4 = vec4(texture(uMC, sp2 / uVp).rgb, 1.0); } }\n' +
      '     float ed = min(min(sp2.x, uVp.x - 1.0 - sp2.x), min(sp2.y, uVp.y - 1.0 - sp2.y)) / 40.0; hit = min(1.0, ed) * clamp(float(24 - k2) / 6.0, 0.0, 1.0); hc = h4.rgb / max(h4.a, 1e-3); break; } } sp0 = st; }\n' +
      ' vec3 lg = vec3(0.0); for (int li = 0; li < 8; li++) { if (li >= uLn) break; vec4 a = uLq[li * 2], b2 = uLq[li * 2 + 1]; vec3 dl3 = a.xyz - P0; float dd = dot(dl3, dl3); if (dd > a.w || dd < 1e-8) continue; float s2 = dot(rr, dl3) / sqrt(dd); if (s2 <= 0.0) continue; float kk = 1.0 - dd / a.w; lg += b2.rgb * (pow(s2, 900.0) * 90.0 + pow(s2, 90.0) * 0.9) * kk * kk / (1.0 + dd * 0.05); }\n' +
      ' if (sg < 0.0) { vec3 Rm = min(vec3(20.0), Rc * 0.5 * (1.0 - hit) + hc * hit + spc + lg); if (sg < -1.5 && uMRo > 0.5) Rm = texture(uMR, uv).rgb + spc + lg; vec4 s0 = texture(uSC, uv); o = vec4(min(vec3(1.0), mix(s0.rgb / max(s0.a, 1e-3), B.rgb * Rm, a0)), uPh > 0.5 && hitM > 0.5 ? 0.5 : 1.0); return; }\n' +
      ' Rc = min(vec3(20.0), (Rc * (1.0 - hit) + hc * hit) * 0.7 + S.rgb * 0.3 + spc + lg); if (trap > 0.5) bg = vec4(Rc * 0.8, 1.0);\n' +
      ' float tr = max(uTr, 0.02), sk = 0.15 + 0.85 * (1.0 - tr), sa = sg * 0.125 / tr, T = exp(-sa * th), mx = max(B.r, max(B.g, B.b)); vec3 h = mx > 1e-4 ? B.rgb / mx : vec3(1.0); vec3 Tc = exp(-sa * th * (0.4 + 1.2 * (1.0 - h))); vec3 R = Rc;\n' +
      ' float oa = (1.0 - F) * (bg.a * T + (1.0 - T) * sk) + F; o = vec4(min(vec3(oa), (1.0 - F) * (bg.rgb * Tc + B.rgb * (1.0 - T) * sk) + F * R + (op > 0.0 ? 0.0 : 0.08 * clamp(1.0 - th / 0.2, 0.0, 1.0)) * R), oa); }\n';
    rt.pf = mk(VS, FSF);
    rt.pt = mk(VS, FST);
    rt.pc = mk(VSQ, FSC);
    // (최적화) 8×8 칸마다 둘레 ±8 화소의 가장 가까운 장면 깊이 — 유리 너머 따라가기가 빈 칸을 크게 건너뜀 (그림은 같음)
    rt.ph = mk(
      VSQ,
      '#version 300 es\nprecision highp float; uniform highp sampler2D uSD; uniform vec2 uVp, uAB; out vec4 o;\nfloat lz(float d) { return uAB.y / ((2.0 * d - 1.0) - uAB.x); }\n' +
        'void main() { ivec2 o0 = ivec2(gl_FragCoord.xy) * 8 - 8; ivec2 sz = ivec2(uVp); float m = 1e30; for (int y = 0; y < 24; y++) for (int x = 0; x < 24; x++) { ivec2 p = o0 + ivec2(x, y); if (p.x < 0 || p.y < 0 || p.x >= sz.x || p.y >= sz.y) continue; float d = texelFetch(uSD, p, 0).r; m = min(m, lz(d)); } o = vec4(m, 0.0, 0.0, 1.0); }\n',
    );
    if (!rt.pf || !rt.pt || !rt.pc) return 0;
    rt.uf = {
      vp: gl.getUniformLocation(rt.pf, 'uVp'),
      jt: gl.getUniformLocation(rt.pf, 'uJt'),
      pj: gl.getUniformLocation(rt.pf, 'uPj'),
    };
    rt.ut = {
      vp: gl.getUniformLocation(rt.pt, 'uVp'),
      jt: gl.getUniformLocation(rt.pt, 'uJt'),
      pj: gl.getUniformLocation(rt.pt, 'uPj'),
    };
    rt.uc = {};
    for (const n of ['uVp', 'uAB', 'uF', 'uTr', 'uUp', 'uLc', 'uSk', 'uGr', 'uLn', 'uLq', 'uMRo', 'uPh', 'uHS'])
      rt.uc[n] = gl.getUniformLocation(rt.pc, n);
    if (rt.ph) {
      gl.useProgram(rt.ph);
      gl.uniform1i(gl.getUniformLocation(rt.ph, 'uSD'), 4);
      rt.uh = { vp: gl.getUniformLocation(rt.ph, 'uVp'), ab: gl.getUniformLocation(rt.ph, 'uAB') };
      gl.useProgram(rt.pc);
      gl.uniform1i(gl.getUniformLocation(rt.pc, 'uHZ'), 3);
    }
    gl.useProgram(rt.pt);
    gl.uniform1i(gl.getUniformLocation(rt.pt, 'uSD'), 4);
    gl.useProgram(rt.pc);
    ['uSC', 'uSD', 'uTH', 'uFN', 'uFC', 'uFB'].forEach((n, i) => gl.uniform1i(gl.getUniformLocation(rt.pc, n), 4 + i));
    gl.uniform1i(gl.getUniformLocation(rt.pc, 'uMR'), 10);
    gl.uniform1i(gl.getUniformLocation(rt.pc, 'uMN'), 11);
    gl.uniform1i(gl.getUniformLocation(rt.pc, 'uMB'), 12);
    gl.uniform1i(gl.getUniformLocation(rt.pc, 'uMC'), 13);
    gl.uniform1i(gl.getUniformLocation(rt.pc, 'uBN'), 14);
    gl.uniform1i(gl.getUniformLocation(rt.pc, 'uFX'), 15);
    gl.useProgram(prog);
    rt.vb = gl.createBuffer();
    rt.vao = gl.createVertexArray();
    gl.bindVertexArray(rt.vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, rt.vb);
    const A = (l, n, t, nm, o) => {
      gl.enableVertexAttribArray(l);
      gl.vertexAttribPointer(l, n, t, nm, 40, o);
    };
    A(0, 3, gl.FLOAT, false, 0);
    A(1, 4, gl.UNSIGNED_BYTE, true, 12);
    A(2, 4, gl.FLOAT, false, 16);
    A(3, 4, gl.UNSIGNED_BYTE, true, 32);
    A(4, 1, gl.FLOAT, false, 36);
    rt.qb = gl.createBuffer();
    rt.qvao = gl.createVertexArray();
    gl.bindVertexArray(rt.qvao);
    gl.bindBuffer(gl.ARRAY_BUFFER, rt.qb);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 8, 0);
    gl.bindVertexArray(null);
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    rt.fbS = gl.createFramebuffer();
    rt.fbF = gl.createFramebuffer();
    rt.fbT = gl.createFramebuffer();
    rt.fbM = gl.createFramebuffer();
    rt.fbC = gl.createFramebuffer();
    rt.fbB = gl.createFramebuffer();
    rt.t = {};
    rt.ok = 1;
    return 1;
  }
  function rtSize(w, h) {
    const SF = hd.on ? gl.RGBA16F : gl.RGBA8,
      ST = hd.on ? gl.HALF_FLOAT : gl.UNSIGNED_BYTE;
    if (rt.w === w && rt.h === h && rt.sf === SF) return true;
    rt.sf = SF;
    const T = (k, ifm, fm, ty) => {
      if (rt.t[k]) gl.deleteTexture(rt.t[k]);
      const t = gl.createTexture();
      gl.bindTexture(gl.TEXTURE_2D, t);
      gl.texImage2D(gl.TEXTURE_2D, 0, ifm, w, h, 0, fm, ty, null);
      const fl = k === 'SC' || k === 'SC2' || k === 'MC' ? gl.LINEAR : gl.NEAREST; // 비칠 색은 부드럽게 섞어 읽음
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, fl);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, fl);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      rt.t[k] = t;
    };
    gl.activeTexture(gl.TEXTURE4);
    T('SC', SF, gl.RGBA, ST);
    T('SD', gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT);
    T('SC2', SF, gl.RGBA, ST);
    T('SD2', gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT);
    T('FN', gl.RGBA32F, gl.RGBA, gl.FLOAT);
    T('FC', gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE);
    T('FB', gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE);
    T('FD', gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT);
    T('MN', gl.RGBA32F, gl.RGBA, gl.FLOAT);
    T('MB', gl.RGBA8, gl.RGBA, gl.UNSIGNED_BYTE);
    T('MD', gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT);
    T('MC', SF, gl.RGBA, ST);
    T('BN', gl.RGBA32F, gl.RGBA, gl.FLOAT);
    T('BD', gl.DEPTH_COMPONENT24, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT);
    T('FX', gl.RGBA32F, gl.RGBA, gl.FLOAT);
    if (rt.f32) T('TH', gl.RGBA32F, gl.RGBA, gl.FLOAT);
    else T('TH', gl.RGBA16F, gl.RGBA, gl.HALF_FLOAT);
    rt.hw = (w + 7) >> 3;
    rt.hh = (h + 7) >> 3;
    if (rt.hz) gl.deleteTexture(rt.hz);
    rt.hz = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, rt.hz);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.R32F, rt.hw, rt.hh, 0, gl.RED, gl.FLOAT, null);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.bindTexture(gl.TEXTURE_2D, null);
    gl.activeTexture(gl.TEXTURE0);
    const F = (fb, cs, d) => {
      gl.bindFramebuffer(gl.FRAMEBUFFER, fb);
      cs.forEach((t, i) => gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0 + i, gl.TEXTURE_2D, t, 0));
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, d, 0);
      return gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE;
    };
    if (!rt.fbS2) rt.fbS2 = gl.createFramebuffer();
    const ok =
      F(rt.fbS, [rt.t.SC], rt.t.SD) &&
      F(rt.fbS2, [rt.t.SC2], rt.t.SD2) &&
      F(rt.fbF, [rt.t.FN, rt.t.FC, rt.t.FB, rt.t.FX], rt.t.FD) &&
      F(rt.fbT, [rt.t.TH], null) &&
      F(rt.fbM, [rt.t.MN, null, rt.t.MB], rt.t.MD) &&
      F(rt.fbC, [rt.t.MC], null) &&
      F(rt.fbB, [rt.t.BN], rt.t.BD);
    if (!rt.fbH) rt.fbH = gl.createFramebuffer();
    rt.hok = rt.ph ? F(rt.fbH, [rt.hz], null) : false;
    gl.bindFramebuffer(gl.FRAMEBUFFER, hd.on ? hd.fb : null);
    if (!ok) {
      console.warn('사실적 투명: 판을 만들지 못해 보통 반투명으로 그립니다');
      rt.ok = 0;
      return false;
    }
    rt.w = w;
    rt.h = h;
    return true;
  }
  function g3RtFront(vp, nf, nb, up) {
    // 1 = 이 프레임은 투명체를 따로 (장면 판에 그리기 시작)
    flush();
    if (!rtInit()) return 0;
    const F = new Float32Array(memOf().buffer, up, 548),
      w = gl.drawingBufferWidth,
      h = gl.drawingBufferHeight;
    if (!rtSize(w, h)) return 0;
    const nm = F[363] | 0;
    rt.jx = F[545];
    rt.jy = F[546];
    rt.near = u8().slice(vp, vp + (nf + nb + nm) * 40);
    rtBufs(rt.near, nf, nb, nm, F, w, h);
    // 장면 판: 투명하게 비움 → 붙박이 · 흘려 보내는 3D 가 여기에 (알파 = 미리 곱한 꼴) · 합성할 때 원래 화면 (배경 · 2D) 위에 얹음
    gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbS);
    gl.clearColor(0, 0, 0, 0);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    gl.enable(gl.BLEND);
    gl.depthFunc(gl.LEQUAL);
    gl.bindVertexArray(null);
    gl.bindBuffer(gl.ARRAY_BUFFER, vb);
    gl.useProgram(prog);
    gl.activeTexture(gl.TEXTURE3);
    gl.bindTexture(gl.TEXTURE_2D, rt.t.FN);
    gl.activeTexture(gl.TEXTURE0);
    rt.active = true;
    rt.nf = nf;
    rt.nb = nb;
    rt.mro = F[362];
    rt.F = F.slice(0, 4);
    rt.tr = F[76];
    rt.rf = F.slice(280, 292);
    rt.lt = F.slice(296, 361);
    rt.nm = nm;
    return 1;
  }
  // 겹친 유리: 뒤 층 꼭짓점을 받아 둠 (합성 때 먼저 장면에 넣음)
  function g3RtFar(vp, nf, nb, nm) {
    rt.far = nf > 0 && vp ? { d: u8().slice(vp, vp + (nf + nb + nm) * 40), nf, nb, nm } : null;
  }
  function rtBufs(data, nf, nb, nm, F, w, h) {
    // 앞면 · 뒷면 · 금속 판 (투명체 하나 층)
    gl.bindVertexArray(rt.vao);
    gl.bindBuffer(gl.ARRAY_BUFFER, rt.vb);
    gl.bufferData(gl.ARRAY_BUFFER, data, gl.STREAM_DRAW);
    gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbF);
    gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.COLOR_ATTACHMENT1, gl.COLOR_ATTACHMENT2, gl.COLOR_ATTACHMENT3]);
    gl.viewport(0, 0, w, h);
    gl.clearColor(0, 0, 0, 0);
    gl.depthMask(true);
    gl.clearDepth(1);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    gl.disable(gl.BLEND);
    gl.enable(gl.DEPTH_TEST);
    gl.depthFunc(gl.LESS);
    gl.useProgram(rt.pf);
    gl.uniform2f(rt.uf.vp, F[0] || w, F[1] || h);
    gl.uniform2f(rt.uf.jt, rt.jx, rt.jy);
    gl.uniform4f(rt.uf.pj, F[2], F[3], 1, 1);
    if (nf) gl.drawArrays(gl.TRIANGLES, 0, nf);
    gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbB);
    gl.drawBuffers([gl.COLOR_ATTACHMENT0]);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    if (nb) gl.drawArrays(gl.TRIANGLES, nf, nb); // (0.10.2) 맨 앞 뒷면 (방향 · 깊이)
    gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbM);
    gl.drawBuffers([gl.COLOR_ATTACHMENT0, gl.NONE, gl.COLOR_ATTACHMENT2]);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    if (nm) gl.drawArrays(gl.TRIANGLES, nf + nb, nm); // (0.10.2) 맨 앞 금속만 (유리에 가려져도) → MN · MB
  }
  function g3RtComp() {
    // (0.10.2) 겹친 유리: 뒤 층을 장면 판 (SC2) 에 먼저 합성 → 장면 판 바꿔 끼움 → 앞 층 판을 다시 만들어 화면에 합성
    if (rt.far) {
      const fr = rt.far,
        sv = { nf: rt.nf, nb: rt.nb, nm: rt.nm },
        F = new Float32Array(4);
      F.set(rt.F);
      rtBufs(fr.d, fr.nf, fr.nb, fr.nm, F, rt.w, rt.h);
      rt.nf = fr.nf;
      rt.nb = fr.nb;
      rt.nm = fr.nm;
      gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbS2);
      gl.viewport(0, 0, rt.w, rt.h);
      gl.clearColor(0, 0, 0, 0);
      gl.clearDepth(1);
      gl.depthMask(true);
      gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
      g3RtComp1(rt.fbS2);
      [rt.t.SC, rt.t.SC2] = [rt.t.SC2, rt.t.SC];
      [rt.t.SD, rt.t.SD2] = [rt.t.SD2, rt.t.SD];
      [rt.fbS, rt.fbS2] = [rt.fbS2, rt.fbS];
      rt.nf = sv.nf;
      rt.nb = sv.nb;
      rt.nm = sv.nm;
      rtBufs(rt.near, sv.nf, sv.nb, sv.nm, F, rt.w, rt.h);
      rt.far = null;
    }
    g3RtComp1(hd.on ? hd.fb : null);
  }
  function g3RtComp1(target) {
    // 두께 → 화면 (또는 target 판) 에 합성 (깊이도 장면 깊이로)
    const w = rt.w,
      h = rt.h,
      F = rt.F;
    if (rt.nf - rt.nm > 0) {
      // (0.10.2 · 최적화) 유리가 없으면 두께 판을 건너뜀 (금속만 = 쓰지 않음)
      gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbT);
      gl.viewport(0, 0, w, h);
      gl.clearColor(0, 0, 0, 0);
      gl.clear(gl.COLOR_BUFFER_BIT);
      gl.disable(gl.DEPTH_TEST);
      gl.enable(gl.BLEND);
      gl.blendFunc(gl.ONE, gl.ONE);
      gl.activeTexture(gl.TEXTURE4);
      gl.bindTexture(gl.TEXTURE_2D, rt.t.SD);
      gl.useProgram(rt.pt);
      gl.uniform2f(rt.ut.vp, F[0] || w, F[1] || h);
      gl.uniform2f(rt.ut.jt, rt.jx, rt.jy);
      gl.uniform4f(rt.ut.pj, F[2], F[3], 1, 1);
      gl.bindVertexArray(rt.vao);
      gl.drawArrays(gl.TRIANGLES, 0, rt.nf + rt.nb);
    }
    const hz = false && rt.hok && rt.nf - rt.nm > 0; // (0.10.2) 기본 끔 — 사용자 PC 에서 켜면 느렸음
    if (hz) {
      // (0.10.2 · 최적화) 칸마다 가장 가까운 장면 깊이
      gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbH);
      gl.viewport(0, 0, rt.hw, rt.hh);
      gl.disable(gl.BLEND);
      gl.disable(gl.DEPTH_TEST);
      gl.activeTexture(gl.TEXTURE4);
      gl.bindTexture(gl.TEXTURE_2D, rt.t.SD);
      gl.useProgram(rt.ph);
      gl.uniform2f(rt.uh.vp, w, h);
      gl.uniform2f(rt.uh.ab, F[2], F[3]);
      gl.bindVertexArray(rt.qvao);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, target);
    gl.viewport(0, 0, w, h);
    gl.activeTexture(gl.TEXTURE3);
    gl.bindTexture(gl.TEXTURE_2D, hz ? rt.hz : null);
    ['SC', 'SD', 'TH', 'FN', 'FC', 'FB'].forEach((k, i) => {
      gl.activeTexture(gl.TEXTURE4 + i);
      gl.bindTexture(gl.TEXTURE_2D, rt.t[k]);
    });
    gl.activeTexture(gl.TEXTURE10);
    gl.bindTexture(gl.TEXTURE_2D, rt.mro > 0.5 && mr.tc ? mr.tc : null);
    gl.activeTexture(gl.TEXTURE11);
    gl.bindTexture(gl.TEXTURE_2D, rt.t.MN);
    gl.activeTexture(gl.TEXTURE12);
    gl.bindTexture(gl.TEXTURE_2D, rt.t.MB);
    gl.activeTexture(gl.TEXTURE14);
    gl.bindTexture(gl.TEXTURE_2D, rt.t.BN);
    gl.activeTexture(gl.TEXTURE15);
    gl.bindTexture(gl.TEXTURE_2D, rt.t.FX);
    gl.activeTexture(gl.TEXTURE0); // (0.10.2) 평면 거울 그림 · 맨 앞 금속
    gl.enable(gl.BLEND);
    gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    gl.enable(gl.DEPTH_TEST);
    gl.depthFunc(gl.ALWAYS);
    gl.depthMask(true);
    gl.useProgram(rt.pc);
    gl.uniform3f(rt.uc.uHS, rt.hw || 1, rt.hh || 1, hz ? 1 : 0);
    gl.uniform1f(rt.uc.uMRo, rt.mro > 0.5 && mr.tc ? 1 : 0);
    gl.uniform2f(rt.uc.uVp, w, h);
    gl.uniform2f(rt.uc.uAB, F[2], F[3]);
    gl.uniform1f(rt.uc.uF, rt.f3);
    gl.uniform1f(rt.uc.uTr, rt.tr > 0 || rt.tr === 0 ? rt.tr : 1);
    const rf = rt.rf;
    gl.uniform3f(rt.uc.uUp, rf[0], rf[1], rf[2]);
    gl.uniform3f(rt.uc.uLc, rf[3], rf[4], rf[5]);
    gl.uniform3f(rt.uc.uSk, rf[6], rf[7], rf[8]);
    gl.uniform3f(rt.uc.uGr, rf[9], rf[10], rf[11]);
    {
      const lt = rt.lt,
        nl = lt[0] | 0,
        L4 = new Float32Array(64);
      for (let i = 0; i < nl; i++) {
        const b = 1 + i * 8;
        L4[i * 8] = lt[b];
        L4[i * 8 + 1] = lt[b + 1];
        L4[i * 8 + 2] = lt[b + 2];
        L4[i * 8 + 3] = lt[b + 6];
        L4[i * 8 + 4] = lt[b + 3];
        L4[i * 8 + 5] = lt[b + 4];
        L4[i * 8 + 6] = lt[b + 5];
      }
      gl.uniform1i(rt.uc.uLn, nl);
      if (nl) gl.uniform4fv(rt.uc.uLq, L4.subarray(0, nl * 8));
    }
    gl.bindVertexArray(rt.qvao);
    if (rt.nm > 0) {
      // (0.10.2) 1 단계: 맨 앞 금속의 반사 · 반짝임까지 끝난 색 → MC (유리 너머로 비칠 때 그대로)
      gl.bindFramebuffer(gl.FRAMEBUFFER, rt.fbC);
      gl.disable(gl.BLEND);
      gl.disable(gl.DEPTH_TEST);
      gl.uniform1f(rt.uc.uPh, 1);
      gl.drawArrays(gl.TRIANGLES, 0, 3);
      gl.bindFramebuffer(gl.FRAMEBUFFER, target);
      gl.enable(gl.BLEND);
      gl.enable(gl.DEPTH_TEST);
    }
    gl.uniform1f(rt.uc.uPh, 0);
    gl.activeTexture(gl.TEXTURE13);
    gl.bindTexture(gl.TEXTURE_2D, rt.t.MC);
    gl.activeTexture(gl.TEXTURE0);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
    gl.depthFunc(gl.LEQUAL);
    gl.enable(gl.BLEND);
    gl.blendFuncSeparate(gl.SRC_ALPHA, gl.ONE_MINUS_SRC_ALPHA, gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
    for (let i = 4; i < 16; i++) {
      gl.activeTexture(gl.TEXTURE0 + i);
      gl.bindTexture(gl.TEXTURE_2D, null);
    }
    gl.activeTexture(gl.TEXTURE3);
    gl.bindTexture(gl.TEXTURE_2D, rt.t.FN);
    gl.activeTexture(gl.TEXTURE0);
    rt.active = false;
  }
  // 평면 반사: 거울 건너편 카메라로 그리는 동안 이 판에 (색 · 깊이) — 합성에서 거울 화소가 그대로 가져감
  const mr = { fb: null, tc: null, td: null, w: 0, h: 0 };
  function g3Mir(on, r, g, b) {
    flush();
    if (!on) {
      gl.bindFramebuffer(gl.FRAMEBUFFER, null);
      return 1;
    }
    const w = gl.drawingBufferWidth,
      h = gl.drawingBufferHeight;
    if (!mr.fb) {
      mr.fb = gl.createFramebuffer();
      mr.tc = gl.createTexture();
      mr.td = gl.createTexture();
    }
    if (mr.w !== w || mr.h !== h) {
      gl.activeTexture(gl.TEXTURE4);
      gl.bindTexture(gl.TEXTURE_2D, mr.tc);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA8, w, h, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
      gl.bindTexture(gl.TEXTURE_2D, mr.td);
      gl.texImage2D(gl.TEXTURE_2D, 0, gl.DEPTH_COMPONENT24, w, h, 0, gl.DEPTH_COMPONENT, gl.UNSIGNED_INT, null);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
      gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
      gl.bindTexture(gl.TEXTURE_2D, null);
      gl.activeTexture(gl.TEXTURE0);
      gl.bindFramebuffer(gl.FRAMEBUFFER, mr.fb);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, mr.tc, 0);
      gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.DEPTH_ATTACHMENT, gl.TEXTURE_2D, mr.td, 0);
      if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) !== gl.FRAMEBUFFER_COMPLETE) {
        gl.bindFramebuffer(gl.FRAMEBUFFER, null);
        mr.fb = null;
        mr.tc = null;
        return 0;
      }
      mr.w = w;
      mr.h = h;
    }
    gl.bindFramebuffer(gl.FRAMEBUFFER, mr.fb);
    gl.viewport(0, 0, w, h);
    gl.clearColor(r / 255, g / 255, b / 255, 1);
    gl.depthMask(true);
    gl.clearDepth(1);
    gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
    return 1;
  }
