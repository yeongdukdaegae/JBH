#!/usr/bin/env python3
"""13 단계 — 다른 열차의 승객   (python3 -W ignore tools/13_riders.py · 11_trains · 12_people 다음)
images/riders.jpg = 창으로 들여다보이는 객실 (단계마다 한 줄) · models/rd_차_단계[L|R].glb = 창에 덧대는 그 그림 + (문이 열린 쪽이 있으면) 문간의 사람들"""
import os, sys, glob, json, struct, numpy as np, importlib.util as iu; from PIL import Image, ImageDraw
T_ = os.path.dirname(os.path.abspath(__file__)); R = os.path.dirname(T_); sys.path.insert(0, T_)
sp = iu.spec_from_file_location('pe', T_ + '/12_people.py'); pe = iu.module_from_spec(sp); sp.loader.exec_module(pe)
from glb import Mesh
PX, ZL, Y0, Y1 = 96, 12.6, 1.90, 3.10; W, H = int(2 * ZL * PX), int((Y1 - Y0) * PX)      # 1 m = 96 점 · 가로 = z -12.6 ~ 12.6
TX = np.asarray(Image.open(R + '/images/people.png').convert('RGB'), float); CNT, MOOD = pe.CNT_, pe.MOOD_
def bust(im, z, foot, h, c, f, yaw, dim=1.):           # 캡슐 사람을 곧게 비춰 그림 (yaw 0 = 이쪽을 봄)
    r = .235; x = np.arange(max(0, int((z - r + ZL) * PX)), min(W, int((z + r + ZL) * PX) + 1)); y = np.arange(H); xm = (x + .5) / PX - ZL - z; ym = Y1 - (y + .5) / PX - foot; X, Y = np.meshgrid(xm, ym)
    top = h - r; rr = np.where(Y > top, np.sqrt(np.maximum(r * r - (Y - top) ** 2, 0)), r); ok = (np.abs(X) < rr) & (Y > 0) & (Y < h)
    if not ok.any(): return
    t = np.arcsin(np.clip(X / np.maximum(rr, 1e-6), -1, 1)) + yaw; u = ((t + np.pi) / (2 * np.pi)) % 1; v = np.clip(1 - Y / h, 0, .999); q = TX[(f * 384 + v * 383).astype(int), (c * 256 + 1 + u * 253).astype(int)]; sh = (.62 + .38 * np.sqrt(np.maximum(1 - (X / r) ** 2, 0))) * dim; a = im[:, x[0]:x[-1] + 1]; a[ok] = (q * sh[..., None])[ok]
def strip(kind, lv, seed):
    r = np.random.default_rng(seed); im = np.zeros((H, W, 3)); im[:] = (206, 208, 204); px = lambda z: int((z + ZL) * PX); py = lambda y: int((Y1 - y) * PX)
    im[:py(2.98)] = (244, 246, 242); im[py(2.98):py(2.93)] = (150, 154, 156)
    mood = MOOD[lv]
    if kind == 'e':
        for z in np.arange(-12, 12.1, 2.435): im[py(2.88):py(2.02), px(max(z - .8, -ZL)):px(min(z + .8, ZL))] = (44, 52, 58)
        n = [0, 7, 20, 44, 66, 84][lv]                 # 서 있는 사람 (뒤에서 앞으로) · 등지고 앉은 사람
        for d, m in ((.62, n // 2), (.80, n - n // 2)):
            for z in np.linspace(-9.6, 9.6, m) + r.normal(0, .16, m) if m else (): bust(im, z, 1.13, r.uniform(1.5, 1.74), int(r.integers(8)), int(r.choice(mood)), r.choice([0, 0, .5, -.5, 1.4, -1.4, 3.1]) + r.normal(0, .2), d)
        for z in np.arange(-11.5, 11.6, .62): im[py(2.92):py(2.70), px(z):px(z) + 2] = (120, 124, 126); im[py(2.72):py(2.62), px(z) - 4:px(z) + 6] = (92, 96, 100)
        for a, b in ((-9.5, -8.4), (-6.3, -3.45), (-1.4, 1.4), (3.45, 6.3), (8.4, 9.5)):
            for z in np.arange(a + .25, b - .1, .46):
                if r.random() < (.35, .72, .95, 1, 1, 1)[lv]: bust(im, z, 1.57, 1.02 + r.uniform(-.05, .06), int(r.integers(8)), 0, np.pi + r.normal(0, .25), 1.)
    else:                                              # 좌석 열차: 등받이와 앉은 사람 (가는 쪽을 봄)
        for z in np.arange(-12, 12.1, 1.75): im[py(2.75):py(2.05), px(max(z - .55, -ZL)):px(min(z + .55, ZL))] = (58, 66, 74)
        for d, o in ((.68, .3), (1., 0)):
            for z in np.arange(-11.4, 11.5, .94) + o:
                if r.random() < (.35, .65, .95)[lv]: bust(im, z + .16, 1.62, 1.02 + r.uniform(-.05, .05), int(r.integers(8)), int(r.choice((0, 1, 1, 2))), -1.15 + r.normal(0, .3), d)
                im[py(2.44 if d == 1 else 2.40):, px(z - .16):px(z - .02)] = np.array((96, 60, 54) if o == 0 else (104, 70, 62)) * d
    return im
def glass(f):                                          # 차 모델의 옆 창 (삼각형)
    b = open(f'{R}/models/{f}.glb', 'rb').read(); n = struct.unpack('<I', b[12:16])[0]; J = json.loads(b[20:20 + n]); B = b[28 + n:]; o = []
    def acc(i, dt, k): a = J['accessors'][i]; v = J['bufferViews'][a['bufferView']]; return np.lib.stride_tricks.as_strided(np.frombuffer(B, dt, offset=v.get('byteOffset', 0) + a.get('byteOffset', 0)), (a['count'], k), (v.get('byteStride', np.dtype(dt).itemsize * k), np.dtype(dt).itemsize)).copy()
    for m in J['meshes']:
        for p in m['primitives']:
            if J['materials'][p['material']].get('name') != 'win': continue
            v = acc(p['attributes']['POSITION'], '<f4', 3); v = v[acc(p['indices'], {5123: '<u2', 5125: '<u4'}[J['accessors'][p['indices']]['componentType']], 1)[:, 0]] if 'indices' in p else v; o.append(v.reshape(-1, 3, 3))
    t = np.concatenate(o); n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); A = np.linalg.norm(n, axis=1); return t[(np.abs(n[:, 0]) > .7 * A) & (np.abs(t[:, :, 0]).min(1) > 1.45)]
ROW = [('e', k, 40 + k) for k in range(6)] + [('s', k, 60 + k) for k in range(3)]; NR = len(ROW)
if __name__ == '__main__':
    Image.fromarray(np.concatenate([strip(*q) for q in ROW]).clip(0, 255).astype('uint8')).save(R + '/images/riders.jpg', quality=88); tot = 0
    [os.remove(f) for f in glob.glob(R + '/models/rd_*.glb')]; DC = (-7.305, -2.435, 2.435, 7.305)
    KD = {'tc': ('emu_lo_tc', 1, 0), 'm': ('emu_lo_m', 1, 1.9), 't': ('emu_lo_t', -1, .7), 'sh': ('itxs_h', 1, 0), 'sm': ('itxs_m', 1, 1.75), 'mh': ('itxm_h', 1, .9), 'mm': ('itxm_m', 1, 2.7), 'kh': ('ktx_h', 1, .5), 'km': ('ktx_m', 1, 1.3)}
    for k, (f, fl, sh) in KD.items():
        E = f[:3] == 'emu'; G = glass(f); G = G[G[:, :, 2].max(1) < 8.45] if k == 'tc' else G; c = G.mean(1); door = (np.abs(np.abs(c[:, 0]) - 1.5) < .02) & (np.abs(c[:, 2, None] - np.array(DC)).min(1) < .75) if E else np.zeros(len(G), bool)
        for lv in range(6 if E else 3):
            for op in ('', 'L', 'R'):
                m = Mesh(); m.mat_('r', '#ffffff', 0, .22, pe.I + 'riders.jpg', glow=.62); m.mat_('p', '#ffffff', 0, .75, pe.I + 'people.png', glow=.34); s = {'': 0, 'L': 1, 'R': -1}[op]; g = G[~(door & (np.sign(c[:, 0]) == s))]; v = g.reshape(-1, 3).copy(); sg = np.sign(v[:, 0]); v[:, 0] += sg * .014; n = np.zeros_like(v); n[:, 0] = sg
                t = v.reshape(-1, 3, 3); fx = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])[:, 0]; bad = fx * sg[::3] < 0; t[bad] = t[bad][:, ::-1]; v = t.reshape(-1, 3); z = v[:, 2] * np.where(sg > 0, -1, 1) * fl if E else v[:, 2] * np.where(sg > 0, -1, 1)      # 밖에서 볼 때 왼쪽 → 오른쪽
                if not E: z = v[:, 2]                    # 좌석 열차: 두 옆 모두 +z 를 보고 앉음
                w = z + np.where(sg > 0, sh, sh * .4) * (0 if E else 1); row = lv + (0 if E else 6); m.tri('r', v, n, uv=np.stack([(w + ZL) / (2 * ZL) % 1, (row + np.clip((Y1 - v[:, 1]) / (Y1 - Y0), .005, .995)) / NR], 1))
                if s and E:                            # 문간의 사람들 (가벼운 몸)
                    r = np.random.default_rng(90 + lv + (k == 'm') * 7 + (k == 't') * 13); ps = []
                    for d in DC[:4]:
                        got = 0
                        for _ in range(400):
                            x, zz = r.uniform(-1.15, 1.15), d + r.uniform(-1.25, 1.25)
                            if got >= (1, 2, 4, 7, 9, 11)[lv] or (k == 'tc' and zz > 8) or (abs(zz - d) > .7 and abs(x) > .75) or any((x - a) ** 2 + (zz - b) ** 2 < (.5 if lv < 4 else .43) ** 2 for a, b in ps): continue
                            ps.append((x, zz)); got += 1; pe.person(m, int(r.integers(8)), int(r.choice(MOOD[lv])), (x, 1.13, zz), (np.pi / 2 * s + r.normal(0, .5)) if r.random() < .6 else r.uniform(0, 6.28), r.uniform(1.48, 1.72), True)
                if s and not E and lv:                 # 드나드는 칸에 선 사람
                    q = {'k': (24.9, 7.0, 1.03), 's': (23.6, 3.1, 1.0), 'm': (23.6, 2.6, 1.0)}[k[0]]; e_ = q[0] / 2; ds = [e_ - .05 - q[1] - 1.35 if k[1] == 'h' else e_ - 1.55, -(e_ - 1.55)]; r = np.random.default_rng(lv)
                    for i, d in enumerate(ds): [pe.person(m, int(r.integers(8)), 1, (s * x, q[2], d + dz), np.pi / 2 * s + r.normal(0, .3), 1.6, True) for x, dz in ((.35, -.2), (-.45, .22))[:lv]]
                m.m = {a: b for a, b in m.m.items() if b[0]}; tot += m.save(f'{R}/models/rd_{k}_{lv + 1}{op}.glb')
    print('승객 모델', len(glob.glob(R + '/models/rd_*.glb')), '삼각형', tot, 'MB', sum(os.path.getsize(f) for f in glob.glob(R + '/models/rd_*.glb')) / 1e6)
