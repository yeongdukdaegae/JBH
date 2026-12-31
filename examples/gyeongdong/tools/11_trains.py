#!/usr/bin/env python3
"""11 단계 — 다른 열차  (python3 tools/11_trains.py [emu | pass | ktx | itxs | itxm …])
emu = ../emu/tools/emu.py 로 신분당선 색 (직결) 과 멀리서 보는 가벼운 차 lo_* · pass = 스치는 소리
ktx · itxs · itxm = KTX-청룡 · ITX-새마을 · ITX-마음 (사진을 보고 단면을 이어 만든 차 · 옆 그림은 직접 그림): _h 앞머리 차 · _m 중간 차 · _p 집전기 차"""
import shutil, os, sys, io, subprocess, numpy as np
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); OUT = R + '/models/'; sys.path.insert(0, R + '/../emu/tools')
RED = '#d4003b'                                        # 신분당선의 붉은 자주
def two(m, mat, *p): m.quad(mat, *p); m.quad(mat, *p[::-1])      # 양쪽에서 보이는 판
def emu():
    import emu as e
    class M0(e.Mesh):
        def save(s, p):                                # 전동차 예제의 그림은 이 맵의 images/ 로 옮겨 씀 (exe 에 함께 담김)
            for k, (c, a, b, t, *r) in list(s.mat.items()):
                if isinstance(t, str) and '/emu/' in os.path.abspath(t):
                    q = os.path.relpath(os.path.abspath(t), EMU_I); u = os.path.join(IMG_, q); os.makedirs(os.path.dirname(u), exist_ok=True); shutil.copyfile(t, u); s.mat[k] = (c, a, b, u, *r)
            return super().save(p)
    EMU_I = os.path.abspath(os.path.join(os.path.dirname(e.__file__), '..', 'images')); IMG_ = os.path.join(os.path.dirname(os.path.abspath(OUT.rstrip('/'))), 'images')
    got = {}
    os.makedirs(IMG_, exist_ok=True); [shutil.copyfile(f'{EMU_I}/skin_{c}.jpg', f'{IMG_}/skin_{c}.jpg') for c in 'gr']
    class M(M0):
        def save(s, p): got[os.path.basename(p)[4:-4]] = s
    tris = lambda m: sum(len(v) // 3 for q in m.m.values() for v in q[0])
    def paint(m, c):
        for k, (col, *r) in list(m.mat.items()):
            if k in ('white', 'green', 'black', 'roof') and r[2]: r[2] = r[2].replace('skin_g', 'skin_r') if c == RED else r[2].replace('skin_r', 'skin_g'); m.mat[k] = (col, *r)
            if k in LIFT: x = list(m.ext[k]); x[2] = LIFT[k]; m.ext[k] = tuple(x)
    LIFT = dict(white=.15, green=.17, roof=.10, alum=.10, box1=.07, box2=.07, under=.10, cast=.08)      # 굴속에서 등을 등진 면이 새까매지지 않게 — 벽에 되비친 빛 몫
    e.Mesh = M; full = {}
    for k in ('tc', 'm', 't'): e.body(k); full[k] = got[k]
    for k, m in full.items(): paint(m, e.GREEN); M0.save(m, f'{OUT}emu_{k}.glb'); paint(m, RED); M0.save(m, f'{OUT}emu_{k}r.glb')
    e.Mesh = M0; e.signs(OUT); e.Mesh = M; e.doors(); e.panto()
    for d in ('lf', 'lb', 'rf', 'rb'): m = got['door_' + d]; paint(m, e.GREEN); M0.save(m, f'{OUT}emu_door_{d}.glb'); paint(m, RED); M0.save(m, f'{OUT}emu_door_{d}r.glb')
    # 가벼운 차: 객실 · 차 끝 · 운전실을 빼고, 유리는 등이 켜진 창처럼 막음 · 작은 부품은 버림
    e.saloon = e.ends = e.cabin = lambda *a: None
    def light(m, g, tag, inside=None):
        q = M0(); e.mats(q); q.mat_('win', '#747d80', 0, .25, glow=.30)
        for n, (V, N_, U) in m.m.items():
            if not V: continue
            v, nn, u = (np.concatenate(x) for x in (V, N_, U)); t = v.reshape(-1, 3, 3); size = (t.max(1) - t.min(1)).max(1)
            keep = size > (.05 if n in ('white', 'green', 'black', 'red', 'lens', 'on') else .13)
            if n == 'inw': keep[:] = False
            if n in m.mat: q.mat[n] = m.mat[n]; q.ext[n] = m.ext[n]
            if n not in q.m: q.mat[n] = m.mat[n]; q.ext[n] = m.ext[n]; q.m[n] = [[], [], []]
            kk = np.repeat(keep, 3); q.tri(n, v[kk], nn[kk], u[kk]) if keep.any() else None
        for V, N_, U in g.m.values(): v = np.concatenate(V); q.tri('win', v, np.concatenate(N_), None)
        if inside: inside(q)
        for c, s in ((e.GREEN, ''), (RED, 'r')): paint(q, c); M0.save(q, f'{OUT}emu_lo_{tag}{s}.glb')
        print('가벼운', tag, tris(m), '→', tris(q))
    def saloon(far, z1):                               # 열린 문으로 보이는 객실: 바닥 · 천장 · 건너편 벽과 창 · 긴 의자 · 손잡이 기둥
        def f(q):
            q.mat_('iw', '#dfe1de', 0, .6, glow=.42, double=True); q.mat_('ifl', '#82868b', 0, .7, glow=.14, double=True); q.mat_('ilp', '#ffffff', 0, .5, glow=2.2, double=True); q.mat_('ist', '#2c8c57', 0, .8, glow=.16); q.mat_('iwn', '#2a3136', 0, .3, glow=.05, double=True); X, z0, y0, y1 = 1.44, -9.4, 1.13, 3.28
            two(q, 'ifl', (-X, y0, z0), (-X, y0, z1), (X, y0, z1), (X, y0, z0)); two(q, 'iw', (-X, y1, z0), (X, y1, z0), (X, y1, z1), (-X, y1, z1)); two(q, 'iw', (far * X, y0, z0), (far * X, y1, z0), (far * X, y1, z1), (far * X, y0, z1)); [two(q, 'iw', (-X, y0, z), (X, y0, z), (X, y1, z), (-X, y1, z)) for z in (z0, z1)]
            for x in (-.6, .6): q.box('ilp', (x, y1 - .02, (z0 + z1) / 2), (.16, .02, z1 - z0 - .6))
            ed = [z0, *(c + d for c in e.DC for d in (-.8, .8)), z1]
            for a, b in zip(ed[::2], ed[1::2]):
                if b - a < .6: continue
                for x in (-1, 1): q.box('ist', (x * (X - .24), y0 + .40, (a + b) / 2), (.46, .10, b - a)); q.box('ist', (x * (X - .05), y0 + .68, (a + b) / 2), (.08, .46, b - a))
                q.box('iwn', (far * (X - .012), 2.43, (a + b) / 2), (.01, .86, b - a - .35)); [q.cyl('alum', (x * (X - .5), y0, z), (x * (X - .5), y1, z), .017, 6, cap=False) for x in (-1, 1) for z in (a, b)]
        return f
    for op in ('', 'L', 'R'):                          # 모두 닫힘 · 왼쪽이 뚫림 · 오른쪽이 뚫림
        for k in ('tc', 'tb', 'm', 't'):                 # tb = 돌려 세운 뒤쪽 끝 차 (후미등만 켜짐)
            e.body('tc' if k == 'tb' else k); got[k], got[k + '_glass'] = got['tc' if k == 'tb' else k], got[('tc' if k == 'tb' else k) + '_glass']; m, g = got[k], got[k + '_glass']
            for d in ('lf', 'lb', 'rf', 'rb'):
                if d[0] != op.lower(): m.add(got['door_' + d]); g.add(got[f'door_{d}_glass'])
            if k in ('tc', 'tb'): m.add(got['head' if k == 'tc' else 'tail'])
            if k == 'm': m.add(got['panto_up'])
            light(m, g, k + op, saloon(-1 if op == 'L' else 1, 8.2 if k in ('tc', 'tb') else 9.4) if op else None)
    for d in ('lf', 'lb', 'rf', 'rb'): light(got['door_' + d], got[f'door_{d}_glass'], 'd' + d)
def whoosh():                                          # 스치는 소리 4 초: 바람이 부풀었다 가라앉음 + 바퀴의 낮은 떨림
    from scipy.signal import butter, sosfilt
    SR = 44100; n = int(SR * 4.2); t = np.arange(n) / SR; r = np.random.default_rng(3); w = r.standard_normal(n); env = np.clip(t / .16, 0, 1) ** 1.5 * np.where(t < 2.6, .8 + .2 * np.cos(2 * np.pi * 1.9 * t), .9 * np.exp(-(t - 2.6) * 3.2)); lo = sosfilt(butter(2, [45, 260], 'band', fs=SR, output='sos'), w); mi = sosfilt(butter(2, [260, 1100], 'band', fs=SR, output='sos'), r.standard_normal(n)); x = (lo * 2.6 + mi * .9 + .9 * lo * np.maximum(0, np.sin(2 * np.pi * 5.6 * t)) ** 6) * env; x = np.tanh(x / np.abs(x).max() * 1.6) * .8
    os.makedirs(R + '/sfx/pass', exist_ok=True); subprocess.run(['ffmpeg', '-y', '-loglevel', 'error', '-f', 'f32le', '-ar', str(SR), '-ac', '1', '-i', '-', '-c:a', 'libvorbis', '-q:a', '3', R + '/sfx/pass/pass.ogg'], input=x.astype('<f4').tobytes(), check=True)

# ── KTX · ITX: 단면을 z 를 따라 이어 만든 차체 · 색은 그림 점마다 그 점의 (x, y, z) 를 구해 칠함 (펴진 그림의 일그러짐이 없음) ──
from scipy.interpolate import PchipInterpolator as Pc
rgb = lambda h: np.array([int(h[i:i + 2], 16) for i in (1, 3, 5)], float)
UX, UY = np.array([(.93, 0), (.985, .12), (1, .3), (1, .55), (.985, .70), (.94, .82), (.84, .905), (.66, .965), (.36, .993), (0, 1)]).T; UL = np.concatenate([[0], np.cumsum(np.hypot(np.diff(UX), np.diff(UY) * 1.05))]); UL /= UL[-1]
SX, SY = Pc(UL, UX), Pc(UL, UY)                        # 단면의 반쪽: 0 = 옆 아래 → 1 = 지붕 가운데
KIND = {'ktx': dict(L=24.9, y0=.36, top=3.66, w=1.56, nose=7.0, tr=8.7,
            z=[0, .16, .30, .42, .55, .68, .80, .90, .96, 1.], t=[3.66, 3.60, 3.38, 3.03, 2.60, 2.24, 1.96, 1.68, 1.42, 1.05], b=[.36, .36, .36, .36, .36, .37, .40, .47, .56, .72], x=[1.56, 1.56, 1.54, 1.49, 1.39, 1.24, 1.04, .80, .56, .16]),
        'itxs': dict(L=23.6, y0=.92, top=3.72, w=1.52, nose=3.1, tr=8.2,
            z=[0, .12, .28, .45, .62, .78, .90, 1.], t=[3.72, 3.70, 3.52, 3.10, 2.60, 2.13, 1.78, 1.48], b=[.92, .62, .47, .44, .44, .46, .52, .62], x=[1.52, 1.51, 1.48, 1.42, 1.32, 1.18, 1.03, .86]),
        'itxm': dict(L=23.6, y0=.92, top=3.72, w=1.52, nose=2.6, tr=8.2,
            z=[0, .14, .32, .50, .68, .84, .94, 1.], t=[3.72, 3.72, 3.60, 3.28, 2.78, 2.25, 1.90, 1.62], b=[.92, .60, .46, .42, .42, .44, .48, .56], x=[1.52, 1.52, 1.50, 1.45, 1.36, 1.22, 1.08, .92])}
def surf(K, head):                                     # (a -1 ~ 1, z) → 점 · z 의 마디들
    q = KIND[K]; e = q['L'] / 2 - .22; z0 = q['L'] / 2 - .05 - q['nose'] if head else e
    f = [Pc(np.array(q['z']) * q['nose'] + z0, q[k]) for k in 'tbx'] if head else None
    def P(a, z):
        a, z = np.broadcast_arrays(np.asarray(a, float), np.asarray(z, float)); t, b, w = [np.where(z > z0, g(np.maximum(z, z0)), c) for g, c in zip(f, (q['top'], q['y0'], q['w']))] if head else (q['top'], q['y0'], q['w'])
        x, y = SX(np.abs(a)), SY(np.abs(a)); u = np.clip((z - z0) / q['nose'], 0, 1) if head else 0 * z; k = np.clip((u - .3) / .7, 0, 1) * .75; th = np.abs(a) * 1.95 - .38; x = x * (1 - k) + np.cos(np.minimum(th, np.pi / 2)) / np.cos(0) * k; y = y * (1 - k) + (np.sin(th) + .371) / 1.371 * k       # 앞머리로 갈수록 둥근 단면
        return np.stack([np.sign(a + 1e-12) * -1 * w * x, b + (t - b) * y, z], -1)      # a < 0 = 왼쪽 (+X)
    return P, -e, z0, (z0 + q['nose'] if head else e)
def words_(px, rows):                                  # 글자 → 켜진 정도 (그림) · rows = (글, 글꼴, 크기 px, 색, 자리)
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new('RGBA', px, (0, 0, 0, 0)); d = ImageDraw.Draw(im); [d.text(at, t, font=ImageFont.truetype(R + '/fonts/' + f, n), fill=c) for t, f, n, c, at in rows]; return np.asarray(im, float)
def stamp(c, im, z, y, side, zc, yc, w):               # 글자를 옆면에 찍음: 가운데 (zc, yc) · 폭 w m
    h = w * im.shape[0] / im.shape[1]; u = (zc - z) * side / w + .5; v = (yc - y) / h + .5      # 왼쪽 (+X) 에서 보면 앞 (+Z) 이 왼쪽
    m = (u > 0) & (u < 1) & (v > 0) & (v < 1); i = np.minimum((v * im.shape[0]).astype(int), im.shape[0] - 1)[m]; j = np.minimum((u * im.shape[1]).astype(int), im.shape[1] - 1)[m]; q = im[i, j]; a = q[:, 3:] / 255; c[m] = c[m] * (1 - a) + q[:, :3] * a
def rbox2(z, y, zc, yc, hw, hh, r): d = np.hypot(np.maximum(np.abs(z - zc) - hw + r, 0), np.maximum(np.abs(y - yc) - hh + r, 0)) - r; return d       # 둥근 네모까지의 거리
def paint(K, head, X, side):                           # 점마다의 색
    x, y, z = X[..., 0], X[..., 1], X[..., 2]; q = KIND[K]; e = q['L'] / 2; nz = e - .05 - q['nose']; ax = np.abs(x); c = np.empty(x.shape + (3,)); u = (z - nz) / q['nose']; on = lambda m, h: c.__setitem__(m, rgb(h)); ln = lambda d, w=.012: np.abs(d) < w
    top = y > q['top'] - .22
    if K == 'ktx':
        on(np.ones_like(y, bool), '#a9bfd8'); on(y < .95, '#93aecf'); dip = np.clip((z - nz + 3.2) / 3.4, 0, 1) if head else 0 * z; dip = dip * dip * (3 - 2 * dip); lo = 1.52 + .78 * dip; hi = 3.02 - .10 * dip - np.clip(u, 0, 1) * 1.15 if head else 3.02 + 0 * z       # 검은 창 띠: 앞에서 위로 휘어 조종실 창으로
        g = (y > lo - .13) & (y < lo) & (u < .52 if head else True); on(g, '#c9b183'); on((y >= lo) & (y < hi) & (u < .50 if head else True), '#17191d')
        if head:
            on((u > -.02) & (y > 1.72) & (ax < np.interp(u, [-.02, .12, .30, .75, .82], [.62, .95, 1.12, .80, 0])), '#24272c')      # 지붕에서 앞 유리 밑까지의 검은 면
            w = rbox2(u, ax, .43, 0, .175, np.interp(u, [.25, .62], [.80, .90]), .05); on(w < 0, '#0b1016'); on(ln(w, .012), '#4a4f56')
            on((u > .72) & (u < .728) | (u > .955) & (u < .961) | (ln(x, .008) & (u > .80)), '#6e7b8c')
            on((u > .60) & (u < .72) & (ax > .80) & (ax < .98) & (y > 1.6), '#0f1215')
    else:
        red = '#c8202f' if K == 'itxs' else '#d11a26'; gray = '#474c52'
        if K == 'itxs':
            on(np.ones_like(y, bool), red); on((y > 1.98) & (y < 3.02), '#15171a'); on(y <= 1.98, '#25282b'); on((y > 1.14) & (y < 1.92), '#aaa79d'); on((y > 1.14) & (y < 1.92) & (np.mod(y, .11) < .022), '#85837b'); on(y > 3.45, '#7d3138')
        else:
            on(np.ones_like(y, bool), '#4a5058'); on(y > 1.78, red); on((y > 1.60) & (y < 1.78), '#e9e9e6'); on(y > 3.42, '#5a6068')
        if head and K == 'itxs':
            cut = (z > nz - 2.35 + (1.92 - y) * .55) & (y > 1.14) & (y < 1.98); on(cut & (y < 1.95), '#1b1d20'); on((z > nz - .75), red)
            m = (y > 1.62 + .55 * np.clip(.5 - u, 0, 1)) & (u > .0) & (ax < np.interp(u, [0, .15, .5, .9], [1.0, 1.42, 2, 2])) ; on(m, gray); on((u > .0) & (y > 3.3) , gray)
            w = rbox2(y, ax, 2.72, 0, .44, .98 - .10 * np.clip((y - 2.72) / .44, -1, 1), .14); on((w < 0) & (u > .2), '#0d1319'); on(ln(w, .02) & (u > .2), '#777c82')
            on((ln(x, .007) & (u > .72)), '#2b2e31'); on((np.hypot(ax - .27, (y - .98)) < .12) & (u > .9), '#4a1318')
        if head and K == 'itxm':
            on((u > .0) & (y > 1.0), gray); on((u > .02) & (ax > .60 + .30 * np.clip((y - .9) / 1.2, 0, 1)) & (y < 2.18 - .5 * u + .3 * np.clip(.4 - u, 0, 1)), red); on((u > .1) & (y < .62), '#33373c')
            w = rbox2(y, ax, 2.68, 0, .48, 1.06 - .10 * np.clip((y - 2.68) / .48, -1, 1), .16); on((w < 0) & (u > .2), '#0d1319'); on(ln(w, .02) & (u > .2), '#6b7076'); on((np.abs(y - 3.40) < .07) & (ax < .36) & (u > .1), '#12161a')
            on(ln(x, .007) & (u > .8), '#24272a')
    # 문 · 차의 이음 선
    dz = [nz - 1.35] if head else [e - 1.55]; dz.append(-(e - 1.55)); st = ax > q['w'] * .86
    for d in dz:
        r = rbox2(z, y, d, 2.05 if K == 'ktx' else 2.10, .46, 1.02 if K == 'ktx' else 1.10, .10); on((ln(r, .014)) & st, '#1a1c1f'); g = rbox2(z, y, d, 2.42, .17, .36, .08); on((g < 0) & st, '#0c1116'); on(ln(g, .012) & st, '#5d646b'); on((np.abs(np.abs(z - d) - .60) < .022) & (np.abs(y - 1.85) < .52) & st, '#c9cdd0')
    on((ln(np.abs(z) - e + .30, .012)), '#33373d')
    if head:
        if K == 'ktx': stamp(c, words_((900, 330), [('KTX', 'korail_b.ttf', 170, '#1b3f9c', (40, 0)), ('청룡', 'korail_b.ttf', 150, '#1b3f9c', (480, 14)), ('CHEONG-RYONG', 'korail_b.ttf', 92, '#1b3f9c', (48, 205))]), z, y, side, nz + .95, 1.42, 1.75); stamp(c, words_((200, 110), [('601', 'korail_b.ttf', 100, '#20262e', (14, 0))]), z, y, side, nz + 3.1, 1.72, .36)
        else: stamp(c, words_((900, 210), [('ITX-', 'korail_b.ttf', 170, '#f2f2f0', (30, 10)), ('새마을' if K == 'itxs' else '마음', 'korail_b.ttf', 150, '#f2f2f0', (400, 24))]), z, y, side, nz - 3.3 if K == 'itxm' else nz - .02 - 2.0, 1.28 if K == 'itxm' else 1.05, 1.5)
    return c
def windows(K, head):                                  # 창의 가운데 z 들 · 반폭 · 높이
    e = KIND[K]['L'] / 2; a, b = -(e - 3.05), (e - KIND[K]['nose'] - 3.0 if head else e - 3.05); n = int((b - a) / (1.38 if K == 'ktx' else 1.62)); s = np.linspace(a, b, n + 1); return (s[1:] + s[:-1]) / 2, .43 if K == 'ktx' else .60, (2.02, 2.72) if K == 'ktx' else (2.12, 2.86)
def car(K, part, op=0):                                # op = 문이 뚫린 쪽 (1 왼쪽 +X · -1 오른쪽 · 0 닫힘)
    from PIL import Image
    import emu as e; import importlib.util as iu
    sp = iu.spec_from_file_location('g2', os.path.dirname(os.path.abspath(__file__)) + '/glb.py'); g2 = iu.module_from_spec(sp); sp.loader.exec_module(g2)
    head = part in 'hbc'; q = KIND[K]; P, zb, z0, z1 = surf(K, head); m = g2.Mesh(); im = f'images/tr/{K}_{"h" if head else "m"}.jpg'
    if part not in 'pbc' and not op:                         # 그림: 가로 = z · 세로 = 단면 (왼쪽 아래 → 지붕 → 오른쪽 아래)
        W_, H_ = 2048, 1024; k = 2; zz = zb + (np.arange(W_ * k) + .5) / (W_ * k) * (z1 - zb); aa = -1 + 2 * (np.arange(H_ * k) + .5) / (H_ * k); A = np.sign(aa) * (1 - np.abs(aa)); out = np.zeros((H_, W_, 3))
        A = np.where(aa < 0, -(1 + aa), 1 - aa)          # aa -1 → 0 (아래) … 0 → ±1 (지붕)
        for r0 in range(0, H_ * k, 128):
            X = P(A[r0:r0 + 128, None], zz[None]); c = paint(K, head, X, 1 if A[r0] < 0 else -1); out[r0 // k:(r0 + 128) // k] = c.reshape(-1, k, W_, k, 3).mean((1, 3))
        os.makedirs(R + '/images/tr', exist_ok=True); Image.fromarray(out.clip(0, 255).astype('uint8')).save(f'{R}/{im}', quality=88)
    m.mat_('body', '#ffffff', .15, .34, tex=f'{R}/{im}', glow=.16); m.mat_('win', '#403f39', 0, .30, glow=.45); m.mat_('dark', '#1d1f21', 0, .85); m.mat_('box', '#8e9396', .1, .6); m.mat_('steel', '#8b8d8f', .6, .4); tail = part == 'b'; off = part == 'c'; m.mat_('lens', '#ff2214' if tail else '#8d9296' if off else '#fff6e4', 0, .2, glow=4. if tail else 0. if off else 6.); m.mat_('red', '#ff2a18' if tail else '#4a100c', 0, .3, glow=4. if tail else 0.)      # b = 돌려 세운 뒤쪽 끝 차: 등 자리가 모두 빨갛게 켜짐 · h = 앞: 흰 등만 · c = 이어 붙인 머리 (KTX 8 + 8): 등이 꺼지고 연결기가 나옴
    zs = np.concatenate([[zb, zb + .3], np.linspace(zb + .3, z0, 7)[1:]]) if head else np.linspace(zb, z1, 7)
    dz_ = [z0 - 1.35 if head else q['L'] / 2 - 1.55, -(q['L'] / 2 - 1.55)]; dh = (1.03, 3.07) if K == 'ktx' else (1.0, 3.2)      # 문의 가운데 · 아래 위 (그림의 문과 같음)
    if op: zs = np.unique(np.concatenate([zs, *[(d - .46, d + .46) for d in dz_]]).round(4)); zs = zs[np.r_[True, np.diff(zs) > .01]]
    if head: zs = np.concatenate([zs, z0 + q['nose'] * (1 - (1 - np.linspace(0, 1, 27)[1:]) ** 1.35)])
    a1 = np.concatenate([np.linspace(0, .36, 4), np.linspace(.36, 1, 13)[1:]]); ad = [float(np.interp((y - q['y0']) / (q['top'] - q['y0']), SY(np.linspace(0, 1, 800)), np.linspace(0, 1, 800))) for y in dh]
    if op: a1 = np.unique(np.concatenate([a1, ad]).round(5))
    a = np.concatenate([a1, a1[::-1][1:]]); sg = np.concatenate([-np.ones(len(a1)), np.ones(len(a1) - 1)]); sg[len(a1) - 1] = -1; G = P((np.maximum(a, 1e-9) * sg)[None], zs[:, None]); G[:, len(a1) - 1, 0] = 0      # (z, 단면)
    dz, da = np.gradient(G, axis=0), np.gradient(G, axis=1); N = np.cross(dz, da); N /= np.linalg.norm(N, axis=-1, keepdims=True) + 1e-9; N *= np.sign((N[..., :1] * G[..., :1] + N[..., 1:2] * (G[..., 1:2] - G[..., 1:2].mean(1, keepdims=True))).sum(-1, keepdims=True) + 1e-9); va = np.where(sg < 0, a / 2, 1 - a / 2); U = np.stack(np.broadcast_arrays(((zs - zb) / (z1 - zb))[:, None], va[None]), -1)
    def grid(mat, G, N, U, ok=None):
        i, j = np.meshgrid(range(G.shape[0] - 1), range(G.shape[1] - 1), indexing='ij'); i, j = (i, j) if ok is None else (i[ok], j[ok]); ix = [(i, j), (i, j + 1), (i + 1, j + 1), (i, j), (i + 1, j + 1), (i + 1, j)]; V, M, T = (np.stack([Q[p] for p in ix], -2).reshape(-1, Q.shape[-1]) for Q in (G, N, U)); t = V.reshape(-1, 3, 3); f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); b = (f * M.reshape(-1, 3, 3).sum(1)).sum(1) < 0; area = np.linalg.norm(f, axis=1) > 1e-6
        V, M, T = (Q.reshape(-1, 3, Q.shape[-1]).copy() for Q in (V, M, T))
        for Q in (V, M, T): Q[b] = Q[b][:, ::-1]
        m.tri(mat, V[area].reshape(-1, 3), M[area].reshape(-1, 3), T[area].reshape(-1, 2))
    if op:
        zm, am, sm = (zs[1:] + zs[:-1]) / 2, (a[1:] + a[:-1]) / 2, np.sign(G[1, 1:, 0] + G[1, :-1, 0]); hole = (np.abs(zm[:, None] - np.array(dz_)[None]).min(1) < .46)[:, None] & ((am > ad[0]) & (am < ad[1]) & (sm == op))[None]; grid('body', G, N, U, ~hole); X = q['w']; m.mat_('iw', '#d9dbdc', 0, .6, glow=.40, double=True); m.mat_('ifl', '#6f7479', 0, .7, glow=.12, double=True); m.mat_('ilp', '#ffffff', 0, .5, glow=2.); y0_, y1_ = dh
        for d in dz_:                                  # 드나드는 칸: 바닥 · 벽 · 천장 등 · 건너편 문
            a_, b_ = d - .62, d + .62; x0, x1 = op * (X - .10), -op * (X - .16); two(m, 'ifl', (x0, y0_, a_), (x0, y0_, b_), (x1, y0_, b_), (x1, y0_, a_)); two(m, 'iw', (x0, y1_, a_), (x0, y1_, b_), (x1, y1_, b_), (x1, y1_, a_)); two(m, 'iw', (x1, y0_, a_), (x1, y0_, b_), (x1, y1_, b_), (x1, y1_, a_)); [two(m, 'iw', (x0, y0_, z), (x1, y0_, z), (x1, y1_, z), (x0, y1_, z)) for z in (a_, b_)]
            m.box('ilp', (op * .3, y1_ - .02, d), (.9, .02, .22)); m.box('dark', (x1 + op * .012, y0_ + 1.36, d), (.01, .70, .32)); [two(m, 'dark', (op * (X - .01), y0_, z), (x0, y0_, z), (x0, y1_, z), (op * (X - .01), y1_, z)) for z in (d - .46, d + .46)]
        if part not in 'pb':                                # 문짝 둘: 겉면에서 4 cm 밀려 나와 +z 로 0.86 m
            l = g2.Mesh(); l.mat_('body', '#ffffff', .15, .34, tex=f'{R}/{im}', glow=.16, double=True); m_, m = m, l; G2_, N2_ = G + N * .04, N
            grid('body', G2_, N2_, U, hole); l.save(f'{OUT}{K}_d{part}{"L" if op > 0 else "R"}.glb'); m = m_
    else: grid('body', G, N, U)
    if head:                                           # 코끝을 둥글게 막음
        T0 = np.concatenate([G[-1], G[-1][:1]]); c = np.array([0, T0[:, 1].min() * .6 + T0[:, 1].max() * .4, T0[0, 2]]); Nt = np.concatenate([N[-1], N[-1][:1]]); Ut = np.concatenate([U[-1], U[-1][:1]]); caps = np.stack([c + (T0 - c) * k + [0, 0, d] for k, d in ((1, 0), (.82, .035), (.5, .06), (.02, .07))]); NN = np.stack([Nt * (1 - k) + np.array([0, 0, 1]) * k for k in (0, .5, .9, 1)]); grid('body', caps, NN, np.repeat(Ut[None], 4, 0) - [.0005, 0])
    y0 = q['y0']; w = q['w']
    for i in range(len(zs) - 1):                       # 배 밑
        p = [G[i, 0], G[i + 1, 0], G[i + 1, -1], G[i, -1]]; m.quad('dark', *p); m.quad('dark', *p[::-1])
    for z, s in ((zb, -1),) + (() if head else ((z1, 1),)):      # 차 끝의 벽 · 주름막
        c = np.array([0, 1.9, z]); E = P((np.maximum(a, 1e-9) * sg), z); [m.tri('dark', [c, E[i], E[i + 1]] if s * -1 * ((E[i] - c)[0] * (E[i + 1] - c)[1] - (E[i] - c)[1] * (E[i + 1] - c)[0]) < 0 else [c, E[i + 1], E[i]]) for i in range(len(E) - 1)]
        m.rbox('dark', (0, 2.0, z + s * .13), (2 * w * (.96 if K == 'ktx' else .62), 2.9 if K == 'ktx' else 2.5, .27), .1)
    zc, hw, (ya, yb) = windows(K, head); at = lambda y: float(np.interp((y - y0) / (q['top'] - y0), SY(np.linspace(0, .6, 80)), SX(np.linspace(0, .6, 80)))) * w + .006
    for s in (-1, 1):
        for z in zc:
            yy = np.linspace(ya, yb, 9); hh = [hw - (.07 if k in (0, 8) else 0) for k in range(9)]      # 배부른 옆면을 따라 여덟 조각
            for k in range(8): v = [(s * at(yy[k]), yy[k], z - hh[k]), (s * at(yy[k]), yy[k], z + hh[k]), (s * at(yy[k + 1]), yy[k + 1], z + hh[k + 1]), (s * at(yy[k + 1]), yy[k + 1], z - hh[k + 1])]; m.quad('win', *(v[::-1] if s > 0 else v))
    for z in (-q['tr'], q['tr'] if not head else q['tr'] - (1.2 if K == 'ktx' else .3)):      # 대차
        for s in (-1, 1):
            m.rbox('dark', (s * 1.02, .62, z), (.16, .26, 3.1), .05)
            for d in (-1.25, 1.25): m.cyl('steel', (s * .70, .43, z + d), (s * .83, .43, z + d), .43, 20); m.box('dark', (s * 1.02, .43, z + d), (.24, .28, .34))
            m.cyl('dark', (s * 1.06, .62, z), (s * 1.06, .98, z), .17, 10)
        m.box('dark', (0, .62, z), (2.0, .3, .6))
    if K != 'ktx':                                     # ITX: 바닥 밑 기기가 드러나 보임
        r = np.random.default_rng(5); z = -5.9
        while z < (4.2 if head else 5.6): l = r.uniform(.7, 1.7); [m.rbox('box' if r.random() < .3 else 'dark', (s * .98, .68, z + l / 2), (.85, .50, l), .03) for s in (-1, 1)]; z += l + .16
    for z in ([-4.6] if head else [-6.0, 6.0]) if K != 'ktx' else ([-7.5] if head else [-8.5, 8.5]): m.rbox('box', (0, q['top'] + .10, z), (1.9, .30 if K != 'ktx' else .18, 3.4), .09); [m.box('dark', (0, q['top'] + (.255 if K != 'ktx' else .195), z + d), (1.3, .012, .10)) for d in np.arange(-1.2, 1.3, .3)]
    if part == 'p':
        got = {}; M0 = e.Mesh
        class M(M0):
            def save(s, p): got[os.path.basename(p)[4:-4]] = s
        e.Mesh = M; e.panto(); e.Mesh = M0; m.add(got['panto_up'], (0, 0, 0)); m.box('box', (0, q['top'] + .06, -.3), (1.7, .14, 2.6))
    if head:
        def lamp(x, u, r, mat='lens', lift=0.):         # 앞 표면 위의 등: (x, 길이 비율) 에서 겉면에 붙임
            z = z0 + u * q['nose']; t = np.linspace(.02, 1, 200); L = P(t, z); i = int(np.argmin(np.abs(np.abs(L[:, 0]) - abs(x)))); c = L[i] * [-np.sign(x), 1, 1] if np.sign(L[i, 0]) != np.sign(x) else L[i]
            t_, p_ = np.linspace(0, 2 * np.pi, 11), np.linspace(0, np.pi, 6); S_ = np.stack([np.sin(p_)[:, None] * np.cos(t_), np.cos(p_)[:, None] * np.ones(11), np.sin(p_)[:, None] * np.sin(t_)], -1); grid(mat, c + S_ * r, S_, np.zeros(S_.shape[:2] + (2,)))
        for s in (-1, 1):
            if K == 'ktx': lamp(s * .88, .66, (.05, .04, .16)); lamp(s * .93, .70, (.03, .03, .08), 'red')
            if K == 'itxs': lamp(s * 1.20, .52, (.05, .11, .11)); lamp(s * 1.24, .60, (.03, .05, .05), 'red')
            if K == 'itxm': lamp(s * 1.12, .74, (.09, .035, .06)); lamp(s * 1.10, .79, (.08, .02, .05), 'red')
        if part == 'c': m.cyl('steel', (0, .88, z1 - .7), (0, .88, z1 + .30), .10, 14); m.box('dark', (0, .88, z1 + .34), (.34, .30, .30))
        if K != 'ktx': m.box('dark', (0, .42, z1 - .30), (1.5, .30, .10)); m.box('dark', (0, .95, z1 + .06), (.34, .28, .10))
    m.save(f'{OUT}{K}_{part}{chr(76) if op > 0 else chr(82) if op else ""}.glb'); print(K, part, op, sum(len(v) // 3 for v in m.m.values() for v in v[0]))
if __name__ == '__main__':
    w = sys.argv[1:] or ['emu', 'pass', 'ktx', 'itxs', 'itxm']
    if 'emu' in w: emu()
    if 'pass' in w: whoosh()
    for k in KIND:
        if k in w: [car(k, p, o) for o in (0, 1, -1) for p in ('hbcmp' if k == 'ktx' else 'hbmp')]
