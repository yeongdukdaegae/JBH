#!/usr/bin/env python3
"""12 단계 — 단순한 사람 (캡슐 몸 · 공 손) · 객실 안의 사람들 · 환승 통로 · 시간대별 이용객   (python3 -W ignore tools/12_people.py 이용객.js)
models/pp_색_표정.glb · pc_차_단계.glb · tp_역.glb · images/people.png · data/people.json   (이용객 자료는 build/ 에만 담아 두고 저장소에는 올리지 않음 · 게임은 data/p_*.json 만 읽음)"""
import os, sys, json, numpy as np; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from glb import Mesh; from PIL import Image, ImageDraw, ImageFont
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); I = '../images/'; rng = np.random.default_rng(12)
# ── 이용객 ──
def data():
    RJ = R + '/build/ridership.json'
    if len(sys.argv) > 1: s = open(sys.argv[1], encoding='utf8').read(); D = json.JSONDecoder(); json.dump({n: D.raw_decode(s[s.index('const ' + n + ' = ') + len('const ' + n + ' = '):])[0] for n in ('stations', 'connections', 'sections')}, open(RJ, 'w'), ensure_ascii=False)
    J = json.load(open(RJ)); S, C, Q = J['stations'], {c['name']: c for c in J['connections']}, J['sections']; NM = len(S)
    CR, BD, AL = [], [], []                                # [역 35][하행 · 상행][5 ~ 24 시]: 그 역을 떠날 때의 혼잡도 (%) · 열차 하나에 타는 · 내리는 사람
    z = lambda v: [x or 0 for x in v]
    for i in range(NM):
        for k, d in enumerate(('down', 'up')):
            o, b = (i, i - 1) if k == 0 else (i - 1, i); sec = Q[o][d] if 0 <= o < NM - 1 else None; near = sec or Q[b][d]; tr = [max(t, 1) for t in z(near['trains'])]
            CR += z(sec['crowd']) if sec else [0] * 20; BD += [round(v / t, 1) for v, t in zip(z(S[i][d]['board']), tr)]; AL += [round(v / t, 1) for v, t in zip(z(S[i][d]['alight']), tr)]
    op = C['오포지선']; NB = 5                                # 지선 다섯 역은 한데 묶인 자료뿐이라 고르게 나눔 · 열차는 한 시간 4 ~ 7 편
    tb = [2, 4, 7, 7, 5, 4, 4, 4, 4, 4, 4, 5, 7, 7, 5, 4, 4, 3, 2, 1]
    for i in range(NB):
        for d in ('down', 'up'):
            b, a = op[d]['board'], op[d]['alight']; fr = (NB - 1 - i) / NB if d == 'down' else (NB - i) / NB; ld = a if d == 'down' else b
            CR += [round(v * fr / t / 9.6) for v, t in zip(ld, tb)]; BD += [round(v / NB / t, 1) for v, t in zip(b, tb)]; AL += [round(v / NB / t, 1) for v, t in zip(a, tb)]
    json.dump({'crowd': CR, 'board': BD, 'alight': AL}, open(R + '/data/people.json', 'w'))
    print('혼잡 최대', max(CR), '승차 최대', max(BD), '하차 최대', max(AL)); [json.dump(v, open(f'{R}/data/{n}.json', 'w')) for n, v in (('p_crowd', CR), ('p_board', BD), ('p_alight', AL))]; os.remove(R + '/data/people.json')
if __name__ == '__main__': data()
# ── 그림: 옷 8 × 표정 5 칸 (한 칸 = 몸을 둘러 편 그림 256 × 384 · 가운데가 앞) ──
NC, NF, CW, CH = 8, 5, 256, 384; CL = [((74, 98, 138), (44, 48, 60)), ((176, 82, 70), (58, 62, 72)), ((92, 130, 98), (70, 62, 54)), ((214, 208, 194), (52, 66, 92)), ((58, 62, 70), (38, 40, 46)), ((216, 168, 78), (74, 82, 98)), ((146, 120, 164), (50, 50, 58)), ((120, 168, 184), (188, 180, 164))]
HR = [(38, 32, 30), (52, 38, 30), (28, 28, 32), (92, 62, 42), (168, 166, 162), (40, 32, 28), (66, 44, 34), (30, 30, 34)]; SK = [(240, 206, 174), (232, 192, 156), (246, 216, 188), (224, 182, 146)]
im = Image.new('RGB', (NC * CW, NF * CH)); d = ImageDraw.Draw(im)
for c in range(NC):
    for f in range(NF):
        X, Y = c * CW, f * CH; sk = SK[c % 4]; sk = tuple(int(v * w) for v, w in zip(sk, ((1, 1, 1), (1, 1, 1), (.99, .99, .98), (.97, .95, .96), (1.0, .82, .76))[f])); top, bot = CL[c]; B = lambda x0, y0, x1, y1, q: d.rectangle((X + x0, Y + y0, X + x1, Y + y1), fill=q)
        B(0, 0, CW - 1, CH - 1, top); B(0, 292, CW - 1, CH - 1, bot); B(0, 0, CW - 1, 150, sk); B(0, 0, CW - 1, 46, HR[c]); B(0, 0, 58, 151, HR[c]); B(CW - 59, 0, CW - 1, 151, HR[c]); d.ellipse((X + 52, Y + 14, X + 122, Y + 66), fill=HR[c]); d.ellipse((X + 104, Y + 10, X + 204, Y + 62), fill=HR[c])
        d.polygon([(X + 106, Y + 150), (X + 150, Y + 150), (X + 128, Y + 186)], fill=tuple(min(255, v + 46) for v in top)); d.line((X + 128, Y + 186, X + 128, Y + 290), fill=tuple(int(v * .7) for v in top), width=3); B(0, 288, CW - 1, 294, tuple(int(v * .6) for v in bot))
        k = (30, 26, 28); ey = Y + 92
        for e in (-1, 1):
            x = X + 128 + e * 24
            if f == 0: d.arc((x - 11, ey - 9, x + 11, ey + 11), 190, 350, fill=k, width=5)
            elif f == 1: d.ellipse((x - 6, ey - 8, x + 6, ey + 8), fill=k); d.ellipse((x - 3, ey - 6, x + 1, ey - 2), fill=(255, 255, 255))
            elif f == 2: d.ellipse((x - 6, ey - 5, x + 6, ey + 7), fill=k); d.line((x - 11, ey - 8, x + 11, ey - 8), fill=k, width=4)
            elif f == 3: d.ellipse((x - 9, ey - 9, x + 9, ey + 9), fill=(250, 250, 250), outline=k, width=3); d.ellipse((x - 3, ey - 3, x + 3, ey + 4), fill=k); d.line((x - 12, ey - 13 - (-e) * 4, x + 12, ey - 13 - e * 4), fill=k, width=4)
            else: d.line((x - e * 0 - 11, ey - 9 if e > 0 else ey - 9, x + (9 if e < 0 else -11), ey), fill=k, width=5) if False else [d.line(q, fill=k, width=5) for q in (((x + e * 10, ey - 10, x - e * 8, ey), (x - e * 8, ey, x + e * 10, ey + 9)))]
            if f < 2: d.ellipse((x + e * 14 - 9, ey + 12, x + e * 14 + 9, ey + 22), fill=tuple(int(a * .6 + b * .4) for a, b in zip(sk, (236, 120, 110))))
        mx, my = X + 128, Y + 118
        if f == 0: d.pieslice((mx - 17, my - 16, mx + 17, my + 16), 0, 180, fill=(150, 48, 48))
        elif f == 1: d.arc((mx - 13, my - 14, mx + 13, my + 8), 20, 160, fill=k, width=5)
        elif f == 2: d.line((mx - 12, my + 3, mx + 12, my + 3), fill=k, width=5)
        elif f == 3: d.arc((mx - 14, my, mx + 14, my + 20), 200, 340, fill=k, width=5); d.ellipse((X + 172, Y + 62, X + 186, Y + 84), fill=(120, 190, 232)); d.polygon([(X + 179, Y + 50), (X + 173, Y + 70), (X + 185, Y + 70)], fill=(120, 190, 232))
        else: d.line([(mx - 18, my + 8), (mx - 9, my), (mx, my + 8), (mx + 9, my), (mx + 18, my + 8)], fill=k, width=5); [d.line((X + 176 + a, Y + 58 + b, X + 190 + a, Y + 58 + b), fill=(206, 40, 34), width=5) if 0 else d.line(q, fill=(206, 40, 34), width=5) for a, b in ((0, 0),) for q in ((X + 172, Y + 56, X + 182, Y + 60), (X + 182, Y + 60, X + 186, Y + 50), (X + 172, Y + 72, X + 182, Y + 68), (X + 182, Y + 68, X + 186, Y + 78))]
im.save(R + '/images/people.png')
def person(m, c, f, o=(0, 0, 0), yaw=0., h=1.62, lo=False, sit=False, kh=1.):
    """캡슐 몸 하나와 공 손 둘 · 앞 = +z · o = 발밑"""
    n = 9 if lo else 16; r = .235; cap = 2 if lo else 5; a = np.linspace(0, np.pi / 2, cap + 1); pr = [(r * np.sin(t), h - r + r * np.cos(t)) for t in a] + ([(r, .9 * h - .35)] if not lo else []) + [(r * np.cos(t), r - r * np.sin(t)) for t in a]; pr = [(max(x, .001), y) for x, y in pr]; cy, sy = np.cos(yaw), np.sin(yaw); o = np.array(o, float)
    U0, V0, du, dv = c / NC, f / NF, 1 / NC, 1 / NF; t = np.linspace(-np.pi, np.pi, n + 1); st = lambda y: 1 - y / h
    def P_(x, y, zz): return np.array([x * cy + zz * sy, y, -x * sy + zz * cy]) + o
    def pt(i, j): x, y = pr[i]; q = P_(x * np.sin(t[j]), y, x * np.cos(t[j])); c0 = min(max(y, r), h - r); nn = np.array([x * np.sin(t[j]), y - c0, x * np.cos(t[j])]); nn /= max(np.linalg.norm(nn), 1e-6); return q, np.array([nn[0] * cy + nn[2] * sy, nn[1], -nn[0] * sy + nn[2] * cy]), (U0 + du * (.004 + .992 * j / n), V0 + dv * (.004 + .992 * np.clip(st(y), 0, 1)))
    V, N, T = [], [], []
    G_ = [[pt(i, j) for j in range(n + 1)] for i in range(len(pr))]
    for i in range(len(pr) - 1):
        for j in range(n):
            A, B, D_, E = G_[i][j], G_[i + 1][j], G_[i + 1][j + 1], G_[i][j + 1]
            for tri in ((A, B, D_), (A, D_, E)): [V.append(q[0]) or N.append(q[1]) or T.append(q[2]) for q in tri]
    hn, hm = (5, 3) if lo else (9, 6); rh = .085; uv = (U0 + du * .5, V0 + dv * .37)      # 손
    for s in (-1, 1):
        c0 = np.array([s * (.20 if sit else .33), h * (.36 if not sit else .38), .24 if sit else .06]); g = [[(np.array([np.sin(p) * np.sin(q), np.cos(p), np.sin(p) * np.cos(q)])) for q in np.linspace(0, 2 * np.pi, hn + 1)] for p in np.linspace(0, np.pi, hm + 1)]
        for i in range(hm):
            for j in range(hn):
                for tri in ((g[i][j], g[i + 1][j], g[i + 1][j + 1]), (g[i][j], g[i + 1][j + 1], g[i][j + 1])):
                    if np.linalg.norm(np.cross(tri[1] - tri[0], tri[2] - tri[0])) < 1e-6: continue
                    for q in tri: V.append(P_(*(c0 + q * rh))); N.append(np.array([q[0] * cy + q[2] * sy, q[1], -q[0] * sy + q[2] * cy])); T.append(uv)
    m.tri('p', V, N, uv=np.array(T))
CNT_, MOOD_ = [9, 24, 46, 78, 116, 156], [(0, 0, 1), (0, 1, 1), (1, 1, 2), (2, 2, 3), (3, 3, 2, 4), (4, 4, 3)]      # 단계마다의 사람 수 · 표정
def new(): m = Mesh(); m.mat_('p', '#ffffff', 0, .75, I + 'people.png', glow=.34); return m
if __name__ == '__main__':
    T = []
    for c in range(NC):
        for f in range(NF): m = new(); person(m, c, f, h=1.5 + .035 * c); T.append(m.save(f'{R}/models/pp_{c}_{f}.glb'))
    # 객실: 단계 1 ~ 6 (빈자리 많음 … 빈틈 없음) — 자리는 전동차 모델 (emu.py) 의 문 · 의자에 맞춤
    FL, DC, DW, HB, PZ = 1.15, (-7.305, -2.435, 2.435, 7.305), .65, 9.75, 8.2; CNT, MOOD = CNT_, MOOD_; tot = []
    for k in ('tc', 'm', 'see'):
        r = np.random.default_rng(77); top = 7.1 if k == 'tc' else 9.2; seats = [(s * 1.17, zz) for s in (-1, 1) for a, b in [(p + DW + .3, q - DW - .3) for p, q in zip(DC, DC[1:])] for zz in np.linspace(a + .1, b - .1, 7)]
        no = lambda x, zz: k == 'see' and ((x > -.42 and -1.75 < zz < .75) or np.hypot(x, zz + 4.6) < 1.0 or (abs(x) < .42 and -4.6 < zz < -2.2))      # 창가 · 객실 시점의 눈앞은 비움
        seats = [q for q in seats if not no(*q)]; r.shuffle(seats); pool = []
        while len(pool) < 130:                          # 서 있는 자리: 문 앞이 먼저, 사이 38 cm 까지
            for lim in (.62, .5, .42, .37):
                for _ in range(1500):
                    door = r.random() < .5; zz = (DC[r.integers(4)] + r.uniform(-.6, .6)) if door else r.uniform(-9., top); x = r.uniform(-1.2, 1.2) if door else r.uniform(-.72, .72)
                    if zz > top or no(x, zz) or any((x - a) ** 2 + (zz - b) ** 2 < lim ** 2 for a, b in pool): continue
                    pool.append((x, zz))
            break
        for lv, n in enumerate(CNT):
            m = new(); ns = min(len(seats), int(n * (1 if lv < 2 else .8 if lv == 2 else .6))); q = np.random.default_rng(lv + 5)
            for x, zz in seats[:ns]: person(m, int(q.integers(NC)), int(q.choice(MOOD[lv])), (x, FL + .44, zz), -np.pi / 2 * np.sign(x) + q.normal(0, .15), 1.02 + q.uniform(-.05, .06), True, True)
            for x, zz in pool[:n - ns]: person(m, int(q.integers(NC)), int(q.choice(MOOD[lv])), (x, FL, zz), (np.arctan2((1.1 if zz < 1.5 and zz > -3 else 0) - x, (-.9 if zz < 1.5 and zz > -3 else -4.6) - zz) + q.normal(0, .5)) if k == 'see' and q.random() < .5 else q.uniform(0, 6.28), q.uniform(1.48, 1.78), True)
            tot.append(m.save(f'{R}/models/pc_{k}_{lv + 1}.glb'))
    # 환승 통로 (승강장 모델의 좌표: x = 하행의 왼쪽 · z = 하행 쪽)
    kf = R + '/fonts/korail_b.ttf'; F = lambda s: ImageFont.truetype(kf if os.path.exists(kf) else R + '/build/pret/Pretendard-Bold.otf', s)
    im = Image.new('RGB', (768, 160), (246, 196, 40)); d = ImageDraw.Draw(im); d.text((150, 58), '갈아타는 곳', font=F(76), fill=(24, 24, 28), anchor='lm'); d.text((152, 124), 'Transfer', font=F(36), fill=(24, 24, 28), anchor='lm'); d.ellipse((34, 32, 126, 124), fill=(24, 24, 28)); [d.polygon([(80 + e * 26, 78 - e * 14 + b) for b in (-14, 14)] + [(80 + e * 26 + (e * 0) + 0, 78)], fill=(246, 196, 40)) for e in ()]; d.line((56, 66, 104, 66), fill=(246, 196, 40), width=8); d.polygon([(92, 50), (112, 66), (92, 82)], fill=(246, 196, 40)); d.line((56, 94, 104, 94), fill=(246, 196, 40), width=8); d.polygon([(68, 78), (48, 94), (68, 110)], fill=(246, 196, 40)); im.save(R + '/images/tp_sign.jpg', quality=92)
    w, h = 1024, 768; a = np.zeros((h, w, 3)); yy, xx = np.mgrid[0:h, 0:w]; X, Y = (xx - w / 2) / (w / 2), (yy - h * .47) / (h / 2); dep = 1 / np.maximum(np.maximum(np.abs(X), np.where(Y > 0, Y / 1.06, -Y / .94)), .085)      # 안쪽으로 깊어지는 통로 그림
    side = np.abs(X) >= np.maximum(np.where(Y > 0, Y / 1.06, -Y / .94), 0); floor_ = ~side & (Y > 0); ceil_ = ~side & (Y <= 0); base = np.where(side, 205, np.where(floor_, 150, 222.)); gr = ((dep * 3) % 1 < .05 * dep / 3) | (side & (((Y * dep * 5) % 1) < .05)) | (floor_ & (((X * dep * 3) % 1) < .04)); base = np.where(gr, base * .86, base); lamp = ceil_ & (np.abs(X * dep) < .28) & ((dep * 1.2) % 1 < .6); base = np.where(lamp, 262, base) * (1 - .035 * np.minimum(dep, 11)); a = base[..., None] * np.array([1, .985, .95]); a = np.where((side & (np.abs(Y * dep - .12) < .06))[..., None], np.array([222, 172, 40.]) * (1 - .035 * np.minimum(dep, 11))[..., None], a); Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)).save(R + '/images/tp_way.jpg', quality=90)
    PF, U = 1.13, ((0, 1), (1, 1), (1, 0), (0, 0))
    def face(m, mt, c, u, w, y0, y1, uv=U):            # 가운데 c (x, z) · 보는 쪽 u (x, z)
        t = np.array([u[1], -u[0]]) * w / 2; c = np.array(c); L, Rr = c - t, c + t; V = [(L[0], y0, L[1]), (Rr[0], y0, Rr[1]), (Rr[0], y1, Rr[1]), (L[0], y1, L[1])]; n = np.cross(np.subtract(V[1], V[0]), np.subtract(V[2], V[0])); m.quad(mt, *(V if n[0] * u[0] + n[2] * u[1] > 0 else V[::-1]), uv=uv if n[0] * u[0] + n[2] * u[1] > 0 else uv[::-1])
    def gate(m, c, u, w=3.2):                          # 벽에 낸 통로: 그림 · 틀 · 노란 표지
        c, u = np.array(c, float), np.array(u, float); face(m, 'way', c + u * .03, u, w, PF, PF + 2.45); t = np.array([u[1], -u[0]]); bx = lambda mt, a, y, sx, sy, sz: m.box(mt, (a[0], y, a[1]), (sx, sy, sz) if abs(u[1]) > .5 else (sz, sy, sx))
        for e in (-1, 1): bx('st', c + t * e * (w / 2 + .08) + u * .08, PF + 1.3, .16, 2.6, .18)
        bx('st', c + u * .08, PF + 2.52, w + .3, .14, .18); bx('st', c + u * .1, PF + 2.92, 3.0, .66, .16); face(m, 'sign', c + u * .19, u, 2.9, PF + 2.62, PF + 3.225)
    def hut(m, x, sides):                              # 섬식 승강장 한가운데의 통로 입구 (폭 2.4 · 길이 4)
        m.box('wall', (x, PF + 1.7, 0), (2.4, 3.4, 4.2), 'b'); [gate(m, (x + e * 1.2, 0), (e, 0)) for e in sides]
    for st, spec in {1: ('W', 15.48), 2: ('w', -9.75, 7., 1), 3: ('c', 7.74), 4: ('w', -9.75, 7., 1), 5: ('c', 15.48), 6: ('n', 15.48), 13: ('w', 13.95, 7., -1), 14: ('r', 15.48), 26: ('r', 23.22)}.items():
        m = Mesh(); m.mat_('way', '#ffffff', 0, .6, I + 'tp_way.jpg', glow=.55); m.mat_('sign', '#ffffff', 0, .5, I + 'tp_sign.jpg', glow=.7); m.mat_('st', '#a9afb3', .35, .4); m.mat_('wall', '#ffffff', 0, .5, I + 'tile.jpg', scale=4); t = spec[0]; x = spec[1]
        if t == 'w': gate(m, (x, spec[2]), (spec[3], 0))
        if t == 'W': [hut(m, e * x, (-1,)) for e in (-1, 1)]
        if t == 'c': [hut(m, e * x, (-1, 1)) for e in (-1, 1)]
        if t == 'r': hut(m, -x, (-1, 1))
        if t == 'n': [gate(m, (e * x, -69.97), (0, 1), 4.6) for e in (-1, 1)]
        m.save(f'{R}/models/tp_{st}.glb')
    print('사람', T[0], '객실', tot)
