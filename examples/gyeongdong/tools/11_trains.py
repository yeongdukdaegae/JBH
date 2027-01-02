#!/usr/bin/env python3
"""11 단계 — 다른 열차  (python3 tools/11_trains.py [emu | pass | ktx | itxs | itxm …])
emu = ../emu/tools/emu.py 로 신분당선 색 (직결) 과 멀리서 보는 가벼운 차 lo_* · pass = 스치는 소리
ktx · itxs · itxm = KTX-청룡 · ITX-새마을 · ITX-마음 (사진을 보고 단면을 이어 만든 차 · 옆 그림은 직접 그림): _h 앞머리 차 · _m 중간 차 · _p 집전기 차"""
import shutil, shapely.affinity, os, sys, io, subprocess, numpy as np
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
KIND = {'ktx': dict(L=24.9, y0=.36, top=3.66, w=1.56, nose=7.0, tr=8.7, rd=.75, cap=.16,
            z=[0, .14, .28, .40, .52, .64, .76, .87, .95, 1.], t=[3.66, 3.62, 3.46, 3.16, 2.72, 2.32, 2.06, 1.82, 1.58, 1.34], b=[.36, .36, .36, .36, .36, .37, .40, .46, .52, .62], x=[1.56, 1.56, 1.55, 1.52, 1.45, 1.34, 1.19, 1.00, .80, .56]),
        'itxs': dict(L=23.6, y0=.92, top=3.72, w=1.52, nose=3.1, tr=8.2, rd=.34, cap=.10,
            z=[0, .16, .30, .42, .54, .66, .76, .87, .95, 1.], t=[3.72, 3.71, 3.64, 3.44, 3.02, 2.52, 2.20, 1.92, 1.70, 1.46], b=[.92, .62, .50, .46, .44, .44, .45, .47, .50, .56], x=[1.52, 1.52, 1.52, 1.51, 1.49, 1.46, 1.41, 1.31, 1.18, 1.02]),
        'itxm': dict(L=23.6, y0=.92, top=3.72, w=1.52, nose=2.6, tr=8.2, rd=.30, cap=.12,
            z=[0, .18, .34, .48, .60, .70, .80, .90, .96, 1.], t=[3.72, 3.72, 3.66, 3.46, 3.06, 2.62, 2.28, 2.02, 1.82, 1.60], b=[.92, .62, .48, .43, .42, .42, .43, .45, .48, .54], x=[1.52, 1.52, 1.52, 1.52, 1.50, 1.48, 1.43, 1.33, 1.21, 1.06])}
CAP = .5                                               # 코끝을 막는 면: z1 을 넘은 자리 (0 ~ .5) 로 이어 셈
def surf(K, head):                                     # (a -1 ~ 1, z) → 점 · z 의 마디들
    q = KIND[K]; e = q['L'] / 2 - .22; z0 = q['L'] / 2 - .05 - q['nose'] if head else e; z1 = z0 + q['nose'] if head else e
    f = [Pc(np.array(q['z']) * q['nose'] + z0, q[k]) for k in 'tbx'] if head else None
    def P(a, z):
        a, s_ = np.broadcast_arrays(np.asarray(a, float), np.asarray(z, float)); z = np.minimum(s_, z1); t, b, w = [np.where(z > z0, g(np.maximum(z, z0)), c) for g, c in zip(f, (q['top'], q['y0'], q['w']))] if head else (q['top'], q['y0'], q['w'])
        x, y = SX(np.abs(a)), SY(np.abs(a)); u = np.clip((z - z0) / q['nose'], 0, 1) if head else 0 * z; k = np.clip((u - .3) / .7, 0, 1) * q['rd']; th = np.abs(a) * 1.95 - .38; x = x * (1 - k) + np.cos(np.minimum(th, np.pi / 2)) * k; y = y * (1 - k) + (np.sin(th) + .371) / 1.371 * k       # 앞머리로 갈수록 둥근 단면
        v = np.clip((s_ - z1) / CAP, 0, 1); r = np.sqrt(np.maximum(1 - v * v, 0)) if head else 1.; ym = b
        return np.stack([np.sign(a + 1e-12) * -1 * w * x * r, ym + (b + (t - b) * y - ym) * r, z + q['cap'] * v ** .8 * (v > 0)], -1)      # a < 0 = 왼쪽 (+X)
    return P, -e, z0, z1
def words_(px, rows):                                  # 글자 → 켜진 정도 (그림) · rows = (글, 글꼴, 크기 px, 색, 자리)
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new('RGBA', px, (0, 0, 0, 0)); d = ImageDraw.Draw(im); [d.text(at, t, font=ImageFont.truetype(R + '/fonts/' + f, n), fill=c) for t, f, n, c, at in rows]; return np.asarray(im, float)
def stamp(c, im, z, y, side, zc, yc, w):               # 글자를 옆면에 찍음: 가운데 (zc, yc) · 폭 w m
    h = w * im.shape[0] / im.shape[1]; u = (zc - z) * side / w + .5; v = (yc - y) / h + .5      # 왼쪽 (+X) 에서 보면 앞 (+Z) 이 왼쪽
    m = (u > 0) & (u < 1) & (v > 0) & (v < 1); i = np.minimum((v * im.shape[0]).astype(int), im.shape[0] - 1)[m]; j = np.minimum((u * im.shape[1]).astype(int), im.shape[1] - 1)[m]; q = im[i, j]; a = q[:, 3:] / 255; c[m] = c[m] * (1 - a) + q[:, :3] * a
def rbox2(z, y, zc, yc, hw, hh, r): d = np.hypot(np.maximum(np.abs(z - zc) - hw + r, 0), np.maximum(np.abs(y - yc) - hh + r, 0)) - r; return d       # 둥근 네모까지의 거리
import shapely, shapely.geometry as shg, scipy.ndimage as nd
def poly(pts, r=0., mir=False):                        # 앞에서 본 (|x|, y) 윤곽 · mir = 가운데 선을 넘어 좌우로
    g = shg.Polygon([*pts, *[(-x, y) for x, y in pts[::-1]]] if mir else pts); return g.buffer(-r).buffer(r, 8) if r else g
SHIELD = dict(ktx=poly([(.62, 3.02), (.80, 2.62), (.86, 2.42), (0, 2.36), (0, 3.10)], 0), itxs=poly([(.86, 3.22), (.98, 2.86), (.90, 2.50), (0, 2.46)], .10, True), itxm=poly([(.92, 3.20), (1.24, 2.92), (1.16, 2.62), (.74, 2.38), (0, 2.34)], .08, True))      # 앞 유리
SHIELD['ktx'] = poly([(.62, 3.06), (.80, 2.74), (.90, 2.42), (0, 2.36)], .06, True)
LAMP = dict(ktx=poly([(.80, 2.10), (1.10, 2.36), (1.17, 2.30), (.98, 2.05)], .02), itxs=poly([(1.00, 1.90), (1.36, 1.78), (1.47, 2.02), (1.47, 2.70), (1.36, 2.62)], .05), itxm=poly([(.90, 1.98), (1.32, 2.22), (1.37, 2.12), (.98, 1.88)], .02))      # 전조등 집
LENS = dict(ktx=[poly([(.90, 2.13), (1.08, 2.30), (1.11, 2.27), (.96, 2.11)])], itxs=[shg.Point(1.22, 2.02).buffer(.095), shg.Point(1.345, 2.16).buffer(.055)], itxm=[poly([(.95, 1.985), (1.29, 2.175), (1.305, 2.15), (.975, 1.955)])])
TLENS = dict(ktx=[poly([(.84, 2.085), (.90, 2.125), (.955, 2.085), (.93, 2.065)])], itxs=[shg.Point(1.38, 2.34).buffer(.045)], itxm=[poly([(.965, 1.935), (1.325, 2.13), (1.335, 2.115), (.985, 1.915)])])
def paint(K, head, X, side):                           # 점마다의 색 (실물 사진: 코레일 601 · ITX-새마을 · ITX-마음)
    x, y, z = X[..., 0], X[..., 1], X[..., 2]; q = KIND[K]; e = q['L'] / 2; nz = e - .05 - q['nose']; ax = np.abs(x); c = np.empty(x.shape + (3,)); u = (z - nz) / q['nose']; on = lambda m, h: c.__setitem__(m, rgb(h)); ln = lambda d, w=.012: np.abs(d) < w; fr = (u > .22) if head else np.zeros(x.shape, bool)
    def inn(g, m=None):                                 # 앞에서 본 윤곽 안
        o = np.zeros(x.shape, bool); m = fr if m is None else m; bx = g.bounds; m = m & (ax <= bx[2]) & (y >= bx[1]) & (y <= bx[3]); o[m] = shapely.contains_xy(g, ax[m], y[m]); return o
    sm = lambda v, a, b: (lambda t: t * t * (3 - 2 * t))(np.clip((v - a) / (b - a), 0, 1)); dd = nz - 1.35
    if K == 'ktx':
        on(np.ones_like(y, bool), '#8ba0c2'); on(y > 3.12, '#a3b1c4'); lo = 1.36 + (.95 * sm(z, dd - 2.3, dd + 1.0) if head else 0 * z); hi = np.interp(u, [0, .16, .30, .42, .50], [3.12, 3.06, 2.90, 2.62, 2.32]) if head else 3.12 + 0 * z; lo = np.minimum(lo, np.interp(u, [0, .2, .5], [2.31, 2.34, 2.24]) if head else 9)
        bd = (u < .52) if head else np.ones_like(y, bool); gw = .135 * (np.clip((.52 - u) / .35, .12, 1) if head else 1); on((y > lo - gw) & (y < lo) & bd, '#c8ac78'); on((y >= lo) & (y < hi) & bd, '#1e2126'); on(ln(y - hi, .008) & bd & (hi > lo), '#8795a8')
        if head:
            cw = poly([(0, 0), (1.15, -.06), (1.38, -.26), (.95, -.36), (.18, -.30)], .03); m_ = (u > .2) & (u < .48); o = np.zeros(x.shape, bool); o[m_] = shapely.contains_xy(cw, z[m_] - nz - 1.62, y[m_] - 2.78); on(o, '#0a0e13'); o[:] = False; o[m_] = shapely.contains_xy(cw.boundary.buffer(.012), z[m_] - nz - 1.62, y[m_] - 2.78); on(o, '#59616b')      # 운전실 옆 창
            on((u > .02) & (ax < np.interp(u, [.02, .14, .34, .62, .74, .80], [.50, .86, 1.00, .98, .60, 0])) & (y > 1.9) & (y > np.interp(u, [0, .3, .5, .8], [3.3, 2.9, 2.2, 1.9])), '#24282d')      # 지붕에서 보닛까지의 검은 면
            on(ln(x, .006) & (u > .76), '#61708a'); on(ln(u - .80, .0012) & (ax < .78), '#61708a'); on((ln(u - .30 - (3.2 - y) * .11, .0012)) & (y < 3.1) , '#3c4654')
            for a_, b_, w_, h_ in ((5.35, 1.28, .16, .12), (5.55, .84, .17, .15), (3.9, 1.35, .05, .12)): on(ln(rbox2(z - nz, y, a_, b_, w_, h_, .03), .007) & (ax > .5), '#5c6c86')
        on(ln(y - .97, .007) & ((u < .55) if head else True), '#5d6d88'); [on(ln(z - v, .006) & (y < .97), '#5d6d88') for v in np.arange(-11, nz + 1 if head else 11, 2.35)]
        for v in (-5.1, 3.0): m_ = (np.abs(z - v) < .28) & (np.abs(y - .66) < .20); on(m_, '#8fa0b8'); on(m_ & (np.mod(y, .045) < .017), '#3d4756')
        on((np.abs(np.mod(z, .30) - .15) < .008) & ln(y - 1.03, .008), '#66758d')
    else:
        red = '#a5202c' if K == 'itxs' else '#b81820'
        if K == 'itxs':
            on(np.ones_like(y, bool), red); on((y > 1.94) & (y < 3.08), '#1f2425'); on(y <= 1.94, '#26292b'); rib = (y > 1.10) & (y < 1.84); on(rib, '#a39f93'); t_ = np.mod(y - 1.10, .123) / .123; c[rib] *= (1.10 - .42 * np.clip((t_ - .55) / .45, 0, 1) ** 1.5 - .30 * (t_ < .09))[rib][:, None]; on((y >= 1.84) & (y <= 1.94), '#cfc9b8'); on(y > 3.52, '#8a8f92'); on(ln(y - 3.08, .007), '#5c1219')
        else:
            dn = 1.15 * sm(u, -.30, .62) if head else 0 * y; on(np.ones_like(y, bool), '#3e474e'); on(y > 1.84 - dn, red); on((y > 1.62 - dn) & (y < 1.84 - dn), '#e2e3df'); on(y > 3.44, '#4c555c'); on(ln(y - 3.44, .006), '#2b3035')
        if head and K == 'itxs':
            cut = z > nz - 2.9 + (1.94 - y) * .75; on(cut & (y < 1.94) & (u < 0), '#1b1e20'); edge = np.interp(y, [.4, 1.6, 2.6, 3.4, 3.8], [-.42, -.30, .02, .10, .10]); on(u > edge, red); on(ln(u - edge, .004), '#3a0d12')
            g_ = (u > .11) & (y > np.interp(ax, [0, .95, 1.36, 1.6], [1.62, 1.74, 2.60, 3.15])); on(g_, '#5b6369'); on((u > .11) & (y > 3.12), '#5b6369')
            on(inn(LAMP[K].buffer(.02)), '#2c3033'); on(inn(LAMP[K]), '#0b0e10')
            on(inn(SHIELD[K].buffer(.03)), '#2a2e32'); on(inn(SHIELD[K]), '#10161c')
            on(ln(x, .006) & (u > .78), '#33383c'); [on(ln(rbox2(ax, y, .46, 2.03, .09, .035, .02), .006) & (u > .7), '#2c3033') for _ in (0,)]; r_ = np.hypot(ax - .20, y - .96); on((r_ < .125) & (u > .9), '#8a1a24'); on((r_ < .11) & (np.mod(r_, .03) < .013) & (u > .9), '#3d0b10'); on((np.abs(x) < .05) & (np.abs(y - 1.34) < .05) & (u > .9), '#d9d9d2')
            on((ln(y - 1.56, .005) & (ax < 1.0) | ln(y - 1.20, .006) & (ax > .9)) & (u > .7), '#5b0f16'); on(ln(rbox2(z - nz, y, .95, 1.15, .28, .30, .05), .006) & (ax > 1.2), '#5b0f16')
        if head and K == 'itxm':
            g_ = (u > -.02) & (y > np.interp(u, [-.02, .14, .36, .58, .76, .9], [3.50, 3.20, 2.74, 2.42, 2.20, 2.05])); on(g_, '#454e55')
            on((y < np.interp(ax, [0, .55, .62], [3, 2.3, 0])) & (u > .74), '#7f868b'); on((ln(ax - .60, .012)) & (u > .78) & (y < 1.95), '#24282b'); on((y < .66) & (u > .1), '#2c3033')
            on(inn(LAMP[K].buffer(.025)), '#15181a'); on(inn(LAMP[K]), '#07090a'); on(inn(SHIELD[K].buffer(.09)), '#101316'); on(inn(SHIELD[K]), '#0c1218')
            on((np.abs(y - 3.40) < .075) & (ax < .36) & fr, '#0b0d0f'); m_ = (np.abs(y - 2.13) < .055) & (ax < .36) & (u > .5); on(m_, '#1a1d1f'); on(m_ & (np.mod(y, .03) < .010), '#585f64'); on(ln(x, .005) & (u > .9), '#4b5155'); on(ln(y - 1.50, .005) & (ax > .6) & (u > .7), '#5b0c11')
    # 객실 창의 고무 테 · 문 · 차의 이음 선
    st = ax > q['w'] * .80; zc, hw, (ya, yb) = windows(K, head)
    for w_ in zc: r = rbox2(z, y, w_, (ya + yb) / 2, hw + .035, (yb - ya) / 2 + .035, .12); on((r < 0) & st, '#0c0e10'); on(ln(r, .006) & st, '#4b5258' if K != 'itxm' else '#7c1118')
    dz = [nz - 1.35] if head else [e - 1.55]; dz.append(-(e - 1.55))
    for d in dz:
        yc, hh = (2.05, 1.02) if K == 'ktx' else (2.10, 1.10); r = rbox2(z, y, d, yc, .46, hh, .10); on((ln(r, .011)) & st, '#111315'); on(ln(r - .05, .005) & st, '#3b4147'); g = rbox2(z, y, d, 2.44, .16, .34, .05); on((g < 0) & st, '#0a0e12'); on(ln(g, .012) & st, '#23272b'); on((np.abs(rbox2(z, y, d + .22, 1.52, .13, .045, .03)) < .008) & st, '#15181a')
        h_ = rbox2(np.abs(z - d), y, .62, 1.86, .055, .62, .05); on((h_ < 0) & st, '#15181b' if K != 'itxm' else '#4d1014'); on(ln(np.abs(z - d) - .78, .005) & st & (y > 1.0) & (y < 3.3), '#22262a')
    on((ln(np.abs(z) - e + .30, .012)), '#2b3036')
    B = 'korail_b.ttf'
    if head:
        if K == 'ktx': stamp(c, words_((900, 330), [('KT', B, 190, '#173a98', (30, 0)), ('X', B, 190, '#cf2233', (262, 0)), ('청룡', B, 158, '#173a98', (470, 24)), ('CHEONG-RYONG', B, 92, '#173a98', (34, 215))]), z, y, side, nz + .75, 1.72, 1.45); stamp(c, words_((200, 110), [('601', B, 100, '#1b2028', (14, 0))]), z, y, side, nz + 2.35, 1.95, .36)
    if K != 'ktx' and (head or K == 'itxm'):
        t_ = '새마을' if K == 'itxs' else '마음'; zc_, yc_, w_ = (nz - 3.35, 1.34, 1.45) if K == 'itxm' and head else (-e + 4.2, 1.34, 1.45) if K == 'itxm' else (nz - 2.15, 1.30, 1.05)
        stamp(c, words_((1000, 260), [('ITX', B, 200, '#f0f0ec', (40, 30)), (t_, B, 128, '#f0f0ec', (430, 86)), ('' if K == 'itxs' else 'MAUM', B, 74, '#f0f0ec', (690, 138))]), z, y, side, zc_, yc_, w_)
        if K == 'itxm': v = (zc_ - z) * side / w_ + .5; y_ = yc_ + .17 + .05 * np.sin(np.clip((v - .05) / .36, 0, 1) * np.pi / 2); on((v > .05) & (v < .41) & (np.abs(y - y_) < .004 + .022 * np.clip((v - .05) / .36, 0, 1)) & st, '#e0222c')
    return c
def age(K, head, X, c):                                # 세월: 판의 빛깔 차이 · 이음매 · 빗물 자국 · 바퀴 먼지 · 지붕 그을음 (X = 점마다의 자리)
    r = np.random.default_rng(len(K) * 7 + head); h, w = c.shape[:2]; x, y, z = X[..., 0], X[..., 1], X[..., 2]; q = KIND[K]; n = lambda sy, sx: (lambda a: a / a.std())(nd.gaussian_filter(r.normal(0, 1, (h, w)), (sy, sx))); L = c.mean(-1, keepdims=True)
    c = c * (1 + .016 * n(60, 40) + .010 * n(2, 2))[..., None]; S = np.zeros((h, w)); body = np.abs(x) > .5
    for _ in range(900):                                # 흘러내린 자국: 옆면에서 지붕 쪽 줄 → 아래로
        j = int(r.uniform(0, w - 2)); up = r.random() < .5; a = int(h * r.uniform(.28, .46)); l = int(r.exponential(h * .05) + 8); i0, i1 = (max(a - l, 0), a) if up else (h - a, min(h - a + l, h)); t = np.linspace(0, 1, i1 - i0); S[i0:i1, j:j + int(r.integers(1, 3))] += ((t if up else 1 - t) * r.uniform(.1, .6))[:, None]
    bog = sum(np.exp(-((z - s * q['tr']) / 1.9) ** 2) for s in (-1, 1)); D = nd.gaussian_filter(S, (3, .7)) * body + np.clip((1.55 - y) / 1.1, 0, 1) ** 1.6 * (.42 + .55 * bog) * (1 + .35 * n(14, 30)) + np.clip((y - 3.30) / .35, 0, 1) * (.42 + .20 * n(10, 60))
    if head: u = (z - (q['L'] / 2 - .05 - q['nose'])) / q['nose']; D += np.clip((u - .55) / .45, 0, 1) * np.clip(.16 + .10 * n(1.2, 1.2), 0, 1)      # 코에 부딪힌 벌레 · 먼지
    D = np.clip(D, 0, 1.25)[..., None]; k = .30 if K != 'ktx' else .25; return c * (1 - k * D) + np.array([98, 86, 73.]) * k * D
def inside():                                          # 창 안: 등받이 · 선반 · 천장 등 · 유리에 비친 밖
    from PIL import Image, ImageDraw, ImageFilter
    for K, (a, b, hd) in dict(ktx=('#2b3a55', '#1d2739', '#c9ccd0'), itxs=('#5a2a2c', '#3a1a1c', '#cfcabf'), itxm=('#2f3438', '#1e2225', '#d6d8da')).items():
        im = Image.new('RGB', (512, 384), '#0f1215'); d = ImageDraw.Draw(im); d.rectangle((0, 0, 512, 60), fill='#8f8d84'); d.rectangle((0, 18, 512, 34), fill='#f6efdc'); d.rectangle((0, 60, 512, 92), fill='#3a3d3f'); d.rectangle((0, 92, 512, 100), fill='#6b6f71'); d.rectangle((0, 100, 512, 250), fill='#4d4e4c'); d.rounded_rectangle((60, 112, 250, 232), 14, fill='#6f8494'); d.rounded_rectangle((300, 112, 490, 232), 14, fill='#6a7f8f')
        for x0 in (-30, 225, 480): d.rounded_rectangle((x0, 172, x0 + 92, 420), 22, fill=b); d.rounded_rectangle((x0 + 6, 178, x0 + 80, 420), 20, fill=a); d.rounded_rectangle((x0 + 10, 184, x0 + 76, 236), 10, fill=hd)
        im = im.filter(ImageFilter.GaussianBlur(2.2)); v = np.asarray(im, float); yy, xx = np.mgrid[0:1:384j, 0:1:512j]; rf = np.clip(1 - np.abs(yy - .30 + .12 * xx) / .34, 0, 1)[..., None] * .20; v = v * .74 * (1 - rf) + np.array([172, 188, 200.]) * rf
        if K == 'itxm': v[:, 250:262] = (38, 41, 44)
        Image.fromarray(v.clip(0, 255).astype('uint8')).save(f'{R}/images/tr/win_{K}.jpg', quality=88)
def windows(K, head):                                  # 창의 가운데 z 들 · 반폭 · 높이
    e = KIND[K]['L'] / 2; a, b = -(e - 3.05), (e - KIND[K]['nose'] - 3.0 if head else e - 3.05); n = int((b - a) / (1.38 if K == 'ktx' else 1.62)); s = np.linspace(a, b, n + 1); return (s[1:] + s[:-1]) / 2, .43 if K == 'ktx' else .60, (2.02, 2.72) if K == 'ktx' else (2.12, 2.86)
def car(K, part, op=0):                                # op = 문이 뚫린 쪽 (1 왼쪽 +X · -1 오른쪽 · 0 닫힘)
    from PIL import Image
    import emu as e; import importlib.util as iu
    sp = iu.spec_from_file_location('g2', os.path.dirname(os.path.abspath(__file__)) + '/glb.py'); g2 = iu.module_from_spec(sp); sp.loader.exec_module(g2)
    head = part in 'hbc'; q = KIND[K]; P, zb, z0, z1 = surf(K, head); ze = z1 + CAP if head else z1; m = g2.Mesh(); im = f'images/tr/{K}_{"h" if head else "m"}.jpg'; FN = .46      # 앞머리는 그림의 46 % 를 씀 (촘촘하게)
    tu = (lambda z: np.interp(z, [zb, z0, ze], [0, 1 - FN, 1])) if head else (lambda z: (z - zb) / (z1 - zb))
    if part not in 'pbc' and not op:                         # 그림: 가로 = z · 세로 = 단면 (왼쪽 아래 → 지붕 → 오른쪽 아래)
        W_, H_ = 3072, 1024; k = 2; t = (np.arange(W_ * k) + .5) / (W_ * k); zz = np.interp(t, [0, 1 - FN, 1], [zb, z0, ze]) if head else zb + t * (z1 - zb); aa = -1 + 2 * (np.arange(H_ * k) + .5) / (H_ * k); out = np.zeros((H_, W_, 3)); XX = np.zeros((H_, W_, 3), np.float32)
        A = np.where(aa < 0, -(1 + aa), 1 - aa)          # aa -1 → 0 (아래) … 0 → ±1 (지붕)
        for r0 in range(0, H_ * k, 128):
            X = P(A[r0:r0 + 128, None], zz[None]); c = paint(K, head, X, 1 if A[r0] < 0 else -1); out[r0 // k:(r0 + 128) // k] = c.reshape(-1, k, W_, k, 3).mean((1, 3)); XX[r0 // k:(r0 + 128) // k] = X[::k, ::k]
        os.makedirs(R + '/images/tr', exist_ok=True); Image.fromarray(age(K, head, XX, out).clip(0, 255).astype('uint8')).save(f'{R}/{im}', quality=90)
    GM = f'{R}/images/grime.jpg'; tail = part == 'b'; off = part == 'c'
    m.mat_('body', '#ffffff', .12 if K == 'ktx' else .10, .30, tex=f'{R}/{im}', glow=.58 if K == 'ktx' else .26); m.mat_('win', '#ffffff', .05, .10, tex=f'{R}/images/tr/win_{K}.jpg', glow=.42); m.mat_('dark', '#4a4b4c', 0, .85, tex=GM, scale=1.3, glow=.16 if K == 'ktx' else .05); m.mat_('box', '#a7acae', .1, .65, tex=GM, scale=1.5, glow=.22 if K == 'ktx' else .08); m.mat_('ac', {'ktx': '#5d646d', 'itxs': '#dcdad2', 'itxm': '#9fa6ab'}[K], .05, .7, tex=GM, scale=2.4, glow=.24 if K == 'ktx' else .10); m.mat_('cast', '#77716a', .2, .7, tex=GM, scale=.9, glow=.06); m.mat_('rub', '#3b3d40', 0, .9, glow=.05); m.mat_('steel', '#b4b7b9', .6, .35, glow=.06); m.mat_('glass', '#141b22', .1, .04, glow=.04); m.mat_('chr', '#c9cccf', .8, .18); m.mat_('whl', '#6a5f55', .1, .8, tex=GM, scale=.9); m.mat_('tread', '#8d8b88', .6, .35)
    m.mat_('lens', '#ff2214' if tail else '#8d9296' if off else '#fff6e4', 0, .2, glow=4. if tail else 0. if off else 6.); m.mat_('red', '#ff2a18' if tail else '#4a100c', 0, .3, glow=4. if tail else 0.)      # b = 돌려 세운 뒤쪽 끝 차: 등 자리가 모두 빨갛게 켜짐 · h = 앞: 흰 등만 · c = 이어 붙인 머리 (KTX 8 + 8): 등이 꺼지고 연결기가 나옴
    zs = np.concatenate([[zb, zb + .3], np.linspace(zb + .3, z0, 7)[1:]]) if head else np.linspace(zb, z1, 7); bz = [-q['tr'], q['tr'] if not head else q['tr'] - (1.2 if K == 'ktx' else .3)]
    dz_ = [z0 - 1.35 if head else q['L'] / 2 - 1.55, -(q['L'] / 2 - 1.55)]; dh = (1.03, 3.07) if K == 'ktx' else (1.0, 3.2)      # 문의 가운데 · 아래 위 (그림의 문과 같음)
    if head: zs = np.concatenate([zs, z0 + q['nose'] * (1 - (1 - np.linspace(0, 1, 31)[1:]) ** 1.25), z1 + CAP * np.array([.18, .36, .54, .70, .84, .94, .999])])
    kn = [d + s * .46 for d in dz_ for s in (-1, 1)] if op else []
    if K == 'ktx': kn += [b + s * 1.72 for b in bz for s in (-1, 1)]
    if kn: zs = np.array([v for v in zs if np.abs(np.array(kn) - v).min() > .04 or v in (zb, z0)] + kn); zs = np.unique(zs.round(4))
    a1 = np.concatenate([np.linspace(0, .36, 5), np.linspace(.36, 1, 16)[1:]]); inv = lambda y: float(np.interp((y - q['y0']) / (q['top'] - q['y0']), SY(np.linspace(0, 1, 800)), np.linspace(0, 1, 800))); ad = [inv(y) for y in dh]; ab = inv(1.0)
    if op: a1 = np.concatenate([a1, ad])
    if K == 'ktx': a1 = np.concatenate([a1, [ab]])
    a1 = np.unique(a1.round(5)); a1 = a1[np.r_[True, np.diff(a1) > 2e-4]]
    a = np.concatenate([a1, a1[::-1][1:]]); sg = np.concatenate([-np.ones(len(a1)), np.ones(len(a1) - 1)]); sg[len(a1) - 1] = -1; G = P((np.maximum(a, 1e-9) * sg)[None], zs[:, None]); G[:, len(a1) - 1, 0] = 0      # (z, 단면)
    dz, da = np.gradient(G, axis=0), np.gradient(G, axis=1); N = np.cross(dz, da); N /= np.linalg.norm(N, axis=-1, keepdims=True) + 1e-9; N *= np.sign((N[2, :, 0] * G[2, :, 0]).sum()); va = np.where(sg < 0, a / 2, 1 - a / 2); U = np.stack(np.broadcast_arrays(tu(zs)[:, None], va[None]), -1)
    if head: N[-1] = [0, 0, 1]
    def grid(mat, G, N, U, ok=None, tgt=None):
        i, j = np.meshgrid(range(G.shape[0] - 1), range(G.shape[1] - 1), indexing='ij'); i, j = (i, j) if ok is None else (i[ok], j[ok]); ix = [(i, j), (i, j + 1), (i + 1, j + 1), (i, j), (i + 1, j + 1), (i + 1, j)]; V, M, T = (np.stack([Q[p] for p in ix], -2).reshape(-1, Q.shape[-1]) for Q in (G, N, U)); t = V.reshape(-1, 3, 3); f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); b = (f * M.reshape(-1, 3, 3).sum(1)).sum(1) < 0; area = np.linalg.norm(f, axis=1) > 1e-7
        V, M, T = (Q.reshape(-1, 3, Q.shape[-1]).copy() for Q in (V, M, T))
        for Q in (V, M, T): Q[b] = Q[b][:, ::-1]
        (tgt or m).tri(mat, V[area].reshape(-1, 3), M[area].reshape(-1, 3), T[area].reshape(-1, 2))
    zm, am = (zs[1:] + zs[:-1]) / 2, (a[1:] + a[:-1]) / 2; keep = np.ones((len(zs) - 1, len(a) - 1), bool); cutz = np.zeros(len(zm), bool)
    if K == 'ktx': cutz = np.abs(zm[:, None] - np.array(bz)[None]).min(1) < 1.72; keep &= ~(cutz[:, None] & (am < ab)[None])      # 대차 자리는 옆 덮개를 트고 안을 보임
    if op:
        sm = np.sign(G[1, 1:, 0] + G[1, :-1, 0]); hole = (np.abs(zm[:, None] - np.array(dz_)[None]).min(1) < .46)[:, None] & ((am > ad[0]) & (am < ad[1]) & (sm == op))[None]; grid('body', G, N, U, keep & ~hole); X = q['w']; m.mat_('iw', '#b4b0a6', 0, .7, tex=f'{R}/images/panel.jpg', scale=1.1, glow=.22, double=True); m.mat_('ifl', '#6f7479', 0, .7, glow=.12, double=True); m.mat_('ilp', '#ffffff', 0, .5, glow=2.); m.mat_('idk', '#1d1f21', 0, .8); y0_, y1_ = dh
        for d in dz_:                                  # 드나드는 칸: 바닥 · 벽 · 천장 등 · 건너편 문
            a_, b_ = d - .62, d + .62; x0, x1 = op * (X - .10), -op * (X - .16); two(m, 'ifl', (x0, y0_, a_), (x0, y0_, b_), (x1, y0_, b_), (x1, y0_, a_)); two(m, 'iw', (x0, y1_, a_), (x0, y1_, b_), (x1, y1_, b_), (x1, y1_, a_)); two(m, 'iw', (x1, y0_, a_), (x1, y0_, b_), (x1, y1_, b_), (x1, y1_, a_)); [two(m, 'iw', (x0, y0_, z), (x1, y0_, z), (x1, y1_, z), (x0, y1_, z)) for z in (a_, b_)]
            m.box('ilp', (op * .3, y1_ - .02, d), (.9, .02, .22)); m.box('idk', (x1 + op * .012, y0_ + 1.36, d), (.01, .70, .32)); [two(m, 'idk', (op * (X - .01), y0_, z), (x0, y0_, z), (x0, y1_, z), (op * (X - .01), y1_, z)) for z in (d - .46, d + .46)]
        if part not in 'pb':                                # 문짝 둘: 겉면에서 4 cm 밀려 나와 +z 로 0.86 m
            l = g2.Mesh(); l.mat_('body', '#ffffff', .15, .34, tex=f'{R}/{im}', glow=.50 if K == 'ktx' else .24, double=True); grid('body', G + N * .04, N, U, hole, l); l.save(f'{OUT}{K}_d{part}{"L" if op > 0 else "R"}.glb')
    else: grid('body', G, N, U, keep)
    y0 = q['y0']; w = q['w']; at = lambda y: float(np.interp((y - y0) / (q['top'] - y0), SY(np.linspace(0, .6, 80)), SX(np.linspace(0, .6, 80)))) * w + .006
    for i in range(len(zs) - 1):                       # 배 밑 (대차 자리는 위로 올림)
        if head and zs[i] >= z1 - 1e-6: break
        up = 1.0 if cutz[i] else None; p = [G[i, 0], G[i + 1, 0], G[i + 1, -1], G[i, -1]]; p = [np.array([v[0] * (.98 if up else 1), up or v[1], v[2]]) for v in p]; m.quad('dark', *p); m.quad('dark', *p[::-1])
    if K == 'ktx':
        for b in bz:                                   # 대차 자리의 앞뒤 벽
            for s in (-1, 1): x_ = float(np.abs(P(.02, b + s * 1.72)[0])); two(m, 'dark', (-x_, .38, b + s * 1.72), (x_, .38, b + s * 1.72), (x_, 1.0, b + s * 1.72), (-x_, 1.0, b + s * 1.72))
    for z, s in ((zb, -1),) + (() if head else ((z1, 1),)):      # 차 끝의 벽 · 주름 통로막
        c = np.array([0, 1.9, z]); E = P((np.maximum(a, 1e-9) * sg), z); [m.tri('dark', [c, E[i], E[i + 1]] if s * -1 * ((E[i] - c)[0] * (E[i + 1] - c)[1] - (E[i] - c)[1] * (E[i + 1] - c)[0]) < 0 else [c, E[i + 1], E[i]]) for i in range(len(E) - 1)]
        kx, ky = (.955, .955) if K == 'ktx' else (.66, .86); B_ = E[::2]; rg = [np.stack([B_[:, 0] * kx * f, 2.0 + (B_[:, 1] - 2.0) * ky * f, np.full(len(B_), z + s * o)], -1) for o, f in zip(np.linspace(0, .27, 9), [1, .955] * 4 + [1])]
        for A_, C_ in zip(rg, rg[1:]):
            for i in range(len(B_) - 1): v = [A_[i], A_[i + 1], C_[i + 1], C_[i]]; f = np.cross(v[1] - v[0], v[2] - v[0]); m.quad('rub', *(v if f @ (v[0] - [0, 2, v[0][2]]) > 0 else v[::-1]))
    zc, hw, (ya, yb) = windows(K, head)
    for s in (-1, 1):                                  # 창: 모서리를 둥글려 배부른 옆면을 따라 붙임 · 안이 비쳐 보이는 그림
        for z in zc:
            rr = .09; yy = np.array([0, .012, .04, .09, .28, .5, .72, .91, .96, .988, 1.]) * (yb - ya) + ya; d_ = np.minimum(np.minimum(yy - ya, yb - yy), rr); hh = hw - rr + np.sqrt(np.maximum(rr * rr - (rr - d_) ** 2, 0))
            for k in range(len(yy) - 1):
                pt = lambda i, f: ((s * at(yy[i]), yy[i], z + f * hh[i]), (.5 - f * s * hh[i] / hw / 2, (yb - yy[i]) / (yb - ya))); v = [pt(k, -1), pt(k, 1), pt(k + 1, 1), pt(k + 1, -1)]; v = v[::-1] if s > 0 else v; m.quad('win', *[p for p, _ in v], uv=[t for _, t in v])
        for d in dz_:                                  # 문 옆 손잡이 봉
            for o in (-.62, .62): x_ = [s * (at(y) + .012) for y in (1.34, 1.9, 2.42)]; m.cyl('chr', (x_[0], 1.34, d + o), (x_[1], 1.9, d + o), .017, 6, cap=False); m.cyl('chr', (x_[1], 1.9, d + o), (x_[2], 2.42, d + o), .017, 6, cap=False)
    for z in bz:                                       # 대차: 틀 · 축상자 · 코일 · 공기 스프링 · 요 댐퍼 · 제동 원판
        from shapely.geometry import Polygon as Pg
        fr = Pg([(-1.55, .66), (-1.02, .70), (-.62, .58), (.62, .58), (1.02, .70), (1.55, .66), (1.55, .52), (1.0, .50), (.60, .38), (-.60, .38), (-1.0, .50), (-1.55, .52)])
        for s in (-1, 1):
            e.ext(m, 'cast', shapely.affinity.translate(fr, z, .10), s * 1.10, s * .95); m.cyl('rub', (s * 1.0, .76, z), (s * 1.0, .98, z), .24, 14); m.cyl('steel', (s * 1.17, .80, z - .95), (s * 1.17, .74, z + .25), .035, 8); m.cyl('cast', (s * 1.17, .80, z - .95), (s * 1.17, .77, z - .40), .055, 8); m.rbox('cast', (s * 1.10, .80, z - 1.0), (.16, .20, .12), .03)
            for d in (-1.25, 1.25):
                m.cyl('whl', (s * .70, .43, z + d), (s * .835, .43, z + d), .43, 22); m.cyl('tread', (s * .836, .43, z + d), (s * .842, .43, z + d), .425, 22); m.cyl('whl', (s * .843, .43, z + d), (s * .850, .43, z + d), .385, 20); m.rbox('cast', (s * 1.02, .44, z + d), (.20, .26, .36), .05); m.cyl('steel', (s * 1.12, .43, z + d), (s * 1.16, .43, z + d), .085, 10); m.cyl('rub', (s * 1.02, .56, z + d), (s * 1.02, .74, z + d), .10, 10); m.cyl('tread', (s * .42, .43, z + d), (s * .47, .43, z + d), .31, 16); m.rbox('cast', (s * .78, .62, z + d * .58), (.18, .22, .14), .03)
        m.box('cast', (0, .62, z), (1.9, .24, .46)); [m.cyl('steel', (-.75, .43, z + d), (.75, .43, z + d), .075, 8, cap=False) for d in (-1.25, 1.25)]
    if K != 'ktx':                                     # ITX: 바닥 밑 기기 — 상자 · 통풍 살 · 공기통 · 배관
        r = np.random.default_rng(5 + len(part)); z = bz[0] + 2.1; zz_ = bz[1] - 2.1
        while z < zz_ - .5:
            l = min(r.uniform(.7, 1.9), zz_ - z); ty = r.random(); h_ = r.uniform(.40, .56)
            for s in (-1, 1):
                if ty < .18: m.cyl('box', (s * 1.02, .66, z + .05), (s * 1.02, .66, z + l - .05), .20, 14); [m.box('cast', (s * 1.02, .76, z + l * f), (.44, .34, .04)) for f in (.25, .75)]; continue
                m.rbox('box' if ty < .55 else 'dark', (s * 1.02, .93 - h_ / 2, z + l / 2), (.72, h_, l - .05), .025)
                if ty > .5: [m.box('rub', (s * 1.385, .93 - h_ * .28 - k_ * .05, z + l / 2), (.012, .022, l * .62)) for k_ in range(max(int(h_ * .5 / .05), 3))]
                else: m.box('cast', (s * 1.385, .93 - h_ * .55, z + l / 2), (.012, h_ * .62, l * .80)); [m.box('steel', (s * 1.395, .93 - h_ * .35, z + l * f), (.018, .05, .03)) for f in (.2, .8)]
            z += l + r.uniform(.05, .22)
        [m.cyl('rub', (s * 1.30, .935, bz[0] + 1.9), (s * 1.30, .935, bz[1] - 1.9), .022, 6, cap=False) for s in (-1, 1)]
    tp = q['top']                                      # 지붕: 냉방기 (둥근 덮개 · 살 · 환기 구멍) · 안테나
    for z in ([-4.6] if head else [-6.0, 6.0]) if K != 'ktx' else ([-7.5] if head else [-8.5, 8.5]):
        hg = .34 if K != 'ktx' else .17; m.rbox('ac', (0, tp + hg / 2 - .06, z), (2.0, hg, 3.7), .11 if K != 'ktx' else .07); [m.cyl('rub', (0, tp + hg - .065, z + d), (0, tp + hg - .05, z + d), .36, 16) for d in (-.9, .9)]; [m.box('rub', (s * 1.004, tp + hg * .42, z + d), (.012, hg * .36, .05)) for s in (-1, 1) for d in np.arange(-1.45, 1.5, .13)]; [m.box('steel', (0, tp + hg - .055, z + d), (1.9, .02, .03)) for d in (-1.75, 0, 1.75)]
    if K != 'ktx': [m.box('ac', (s * .95, tp - .07, (zb + z0) / 2), (.05, .07, z0 - zb - .6)) for s in (-1, 1)]
    if head: z = z0 - .5; m.cyl('dark', (0, tp - .02, z), (0, tp + .05, z), .16, 12, .12); m.cyl('rub', (0, tp + .05, z), (0, tp + .17, z), .06, 10, .015)
    if part == 'p':
        got = {}; M0 = e.Mesh
        class M(M0):
            def save(s, p): got[os.path.basename(p)[4:-4]] = s
        e.Mesh = M; e.panto(); e.Mesh = M0; m.add(got['panto_up'], (0, 0, 0)); m.box('ac', (0, tp + .03, -.3), (1.7, .10, 2.8)); m.mat_('ins', '#6b3327', 0, .35, glow=.05)
        for x_, z in ((-.5, -2.3), (0, -2.3), (.5, -2.3), (-.45, 2.2), (.45, 2.2)): [m.cyl('ins', (x_, tp + .02 + k * .055, z), (x_, tp + .05 + k * .055, z), .075, 10, .05) for k in range(5)]; m.cyl('ins', (x_, tp, z), (x_, tp + .32, z), .035, 8)
        m.cyl('steel', (-.5, tp + .33, -2.3), (.5, tp + .33, -2.3), .018, 6); m.cyl('steel', (-.45, tp + .33, 2.2), (-.5, tp + .33, -2.3), .014, 6)
    if head:
        zf = np.concatenate([np.linspace(z0 + .22 * q['nose'], z1, 420), z1 + CAP * np.linspace(.01, .9, 40)]); af = np.linspace(.02, .999, 330); F_ = P(-af[None], zf[:, None]); dF = np.cross(np.gradient(F_, axis=0), np.gradient(F_, axis=1)); dF /= np.linalg.norm(dF, axis=-1, keepdims=True) + 1e-9; dF *= np.sign((dF[5, :, 0]).sum())      # 앞머리 왼쪽 반 (+X) 의 촘촘한 점
        cx, cy = F_[:-1, :-1, 0] * .5 + F_[1:, 1:, 0] * .5, F_[:-1, :-1, 1] * .5 + F_[1:, 1:, 1] * .5
        def patch(mat, g, lift, step=1):                # 앞에서 본 윤곽 g 안의 겉면을 lift 만큼 띄워 덮음 (좌우 둘)
            k = step; F2, D2 = F_[::k, ::k], dF[::k, ::k]; x_, y_ = (F2[:-1, :-1] + F2[1:, 1:])[..., 0] / 2, (F2[:-1, :-1] + F2[1:, 1:])[..., 1] / 2; ok = shapely.contains_xy(g, x_, y_)
            for s in (1, -1): f = np.array([s, 1, 1]); grid(mat, (F2 + D2 * lift) * f, D2 * f, np.zeros(F2.shape[:2] + (2,)), ok)
        def front(x, y, lift=.01): d = (np.abs(F_[..., 0] - abs(x)) + np.abs(F_[..., 1] - y)); i = np.unravel_index(d.argmin(), d.shape); v = F_[i] + dF[i] * lift; return v * [1 if x >= 0 else -1, 1, 1]
        patch('glass', SHIELD[K], .006, 9); [patch('lens', g, .012, 2) for g in LENS[K]]; [patch('red', g, .012, 2) for g in TLENS[K]]
        for A_, B_, C_ in {'ktx': [((.30, 2.37), (.02, 2.62), (.34, 2.90)), ((.22, 2.37), (-.10, 2.58), (-.40, 2.84))], 'itxs': [((.16, 2.44), (-.10, 2.66), (-.52, 2.98)), ((.10, 2.44), (-.16, 2.62), (-.42, 2.78))], 'itxm': [((.62, 2.36), (.44, 2.56), (.34, 2.86)), ((-.52, 2.36), (-.70, 2.56), (-.84, 2.84))]}[K]: p_ = [front(*v, .03) for v in (A_, B_, C_)]; m.cyl('rub', p_[0], p_[1], .016, 6); m.cyl('rub', p_[1], p_[2], .012, 6); b_ = p_[2] - p_[0]; b_ /= np.linalg.norm(b_); m.cyl('rub', p_[2] - b_ * .30, p_[2] + b_ * .26, .018, 6)      # 와이퍼
        if part == 'c': m.cyl('steel', (0, .88, z1 - .7), (0, .88, z1 + .30), .10, 14); m.rbox('cast', (0, .88, z1 + .34), (.36, .32, .30), .05)
        if K != 'ktx': m.rbox('dark', (0, .40, z1 - .34), (1.7, .26, .30), .05); [m.box('cast', (s * .62, .30, z1 - .24), (.10, .30, .06)) for s in (-1, 1)]
    m.save(f'{OUT}{K}_{part}{chr(76) if op > 0 else chr(82) if op else ""}.glb'); print(K, part, op, sum(len(v) // 3 for v in m.m.values() for v in v[0]))
if __name__ == '__main__':
    w = sys.argv[1:] or ['emu', 'pass', 'ktx', 'itxs', 'itxm']
    if 'emu' in w: emu()
    if 'pass' in w: whoosh()
    if set(w) & set(KIND): inside()
    for k in KIND:
        if k in w: [car(k, p, o) for o in (0, 1, -1) for p in ('hbcmp' if k == 'ktx' else 'hbmp')]
