#!/usr/bin/env python3
"""전동차의 겉칠 · 재질 그림   (python3 tools/skin.py [글꼴.ttf] → images/skin_g.jpg · skin_r.jpg · grime · floor · fabric · panel.jpg)
겉칠 한 장 4096 x 2048: 위에서 왼쪽 옆 640 · 오른쪽 옆 640 · 앞(왼쪽 1024) 과 차 끝(다음 1024) 512 · 지붕 256
옆면은 밖에서 본 모습 그대로 (글자가 뒤집히지 않음) · 판 이음매 · 문과 창 밑의 물때 · 바퀴 먼지 · 차호 · 딱지까지 그려 넣음"""
import os, sys, numpy as np; from PIL import Image, ImageDraw, ImageFont; import scipy.ndimage as nd
T = os.path.dirname(os.path.abspath(__file__)); IMG = os.path.join(T, '..', 'images')
ZL, YA, YB = 10.75, .42, 3.84; WPX, HS, HF, HR = 4096, 640, 512, 256; H = HS * 2 + HF + HR + 128; H = 2048
def uv(kind, x, y, z):                                 # 자리 → 그림 좌표 (0 ~ 1)
    v = np.clip((YB - y) / (YB - YA), 0, 1)
    if kind == 'L': return (ZL - z) / (2 * ZL), v * HS / H                            # +X 옆: 밖에서 보면 앞(+z) 이 왼쪽
    if kind == 'R': return (ZL + z) / (2 * ZL), (HS + v * HS) / H
    if kind == 'F': return (x + 1.6) / 3.2 * .25, (2 * HS + v * HF) / H               # 앞: 밖에서 보면 +x 가 오른쪽
    if kind == 'E': return .25 + (x + 1.6) / 3.2 * .25, (2 * HS + v * HF) / H
    return (ZL - z) / (2 * ZL), (2 * HS + HF + np.clip((x + 1.6) / 3.2, 0, 1) * HR) / H
def noise(h, w, sx, sy, r):
    n = nd.gaussian_filter(r.normal(0, 1, (h, w)), (sy, sx), mode='wrap'); return n / n.std()
def make(green, out, font):
    import emu as e; r = np.random.default_rng(11); A = np.zeros((H, WPX, 3))
    rgb = lambda c: np.array([int(c[i:i + 2], 16) for i in (1, 3, 5)], float); PAL = {'white': rgb('#f1f3f2'), 'green': rgb(green), 'black': rgb('#08090a')}
    def base(h):                                       # 높이에 따른 띠
        y = YB - (np.arange(h) + .5) / h * (YB - YA); o = np.zeros((h, 3)); o[:] = PAL['white']
        for a, b, c in e.BANDS: o[(y >= a) & (y <= b)] = PAL[c]
        return o, y
    pxz = WPX / (2 * ZL)
    for si, sg in ((0, 1), (1, -1)):
        o, y = base(HS); a = np.repeat(o[:, None], WPX, 1); X = np.arange(WPX) + .5; z = ZL - X / pxz if sg > 0 else X / pxz - ZL; k = np.ones((HS, WPX)); col = lambda q: int((ZL - q) * pxz if sg > 0 else (q + ZL) * pxz); row = lambda q: int((YB - q) / (YB - YA) * HS)
        k *= 1 + .012 * noise(HS, WPX, 90, 30, r) + .006 * noise(HS, WPX, 3, 1, r)
        zone = [(-e.HB, e.DC[0] - .8)] + [(p + .8, q - .8) for p, q in zip(e.DC, e.DC[1:])] + [(e.DC[3] + .8, 10.7)]
        for i, (p, q) in enumerate(zone): k[:, (z > p) & (z < q)] *= 1 + r.uniform(-.018, .018)                       # 판마다 조금씩 다른 빛깔
        for q in [c + d for c in e.DC for d in (-.80, .80)]:                          # 세로 이음매와 옆의 리벳
            c = col(q); k[:, c:c + 2] *= .62; k[:, c + 2] *= 1.05
            for yy in np.arange(1.05, 3.6, .115): R_ = row(yy); k[R_:R_ + 2, c + 7:c + 9] *= .80
        for yy in (3.30, 1.28): k[row(yy):row(yy) + 1] *= .72
        D = np.zeros((HS, WPX))                            # 때: 창 · 문 · 물받이에서 흘러내린 자국
        for _ in range(620):
            c = int(r.uniform(0, WPX)); y0 = r.choice([3.62, 3.62, 1.95, 1.95, 1.62]); L = r.exponential(.32) + .08; a0, a1 = row(y0), min(HS, row(max(y0 - L, YA))); w = int(r.integers(1, 4)); D[a0:a1, c:c + w] += np.linspace(1, 0, a1 - a0)[:, None] * r.uniform(.15, .75)
        for q in [c + d for c in e.DC for d in (-.67, .67)]:
            c = col(q); D[row(3.0):row(1.0), c - 5:c + 6] += .5 * (.6 + .4 * noise(row(1.0) - row(3.0), 11, 1, 20, r))
        D = nd.gaussian_filter(D, (4, .8)); low = np.clip((1.75 - y) / 1.2, 0, 1)[:, None] ** 2; bog = sum(np.exp(-((z - b) / 1.3) ** 2) for b in (-6.9, 6.9))[None]; D += low * (.55 + .5 * bog) * (1 + .3 * noise(HS, WPX, 40, 12, r)); top = np.clip((y - 3.45) / .4, 0, 1)[:, None]; D += top * .35 * (1 + .4 * noise(HS, WPX, 24, 8, r)); D = np.clip(D, 0, 1.4)[..., None]
        dust = np.array([112, 98, 82.]); a = a * k[..., None]; a = a * (1 - .30 * D) + dust * .30 * D
        im = Image.fromarray(a.clip(0, 255).astype('uint8')); d = ImageDraw.Draw(im); f = lambda s: ImageFont.truetype(font, s) if font else ImageFont.load_default(s)
        def put(t, zc, yc, h, c, bg=None):
            b = f(int(h / (YB - YA) * HS * 1.35)); w = d.textlength(t, font=b); xy = (col(zc) - w / 2, row(yc))
            if bg: d.rounded_rectangle((xy[0] - 6, xy[1] - h * 110, xy[0] + w + 6, xy[1] + h * 110), 4, fill=bg)
            d.text(xy, t, font=b, fill=c, anchor='lm')
        put('KORAIL', 4.87, 1.465, .20, '#eef0ec')      # 녹색 띠의 흰 글자
        for c in e.DC:                                 # 문의 딱지: 손 주의 · 기대지 마세요
            for s in (-1, 1): q = col(c + s * .30); R_ = row(1.60); d.ellipse((q - 10, R_ - 10, q + 10, R_ + 10), fill='#e9c21a', outline='#1a1a1a', width=2); d.line((q - 5, R_ + 4, q + 5, R_ - 4), fill='#1a1a1a', width=3)
            q = col(c + .98); d.rectangle((q - 3, row(1.17), q + 3, row(1.02)), fill='#b8bcbc')
        q = col(6.35); d.rounded_rectangle((q - 26, row(2.25) - 24, q + 26, row(2.25) + 24), 5, fill='#1f5fae'); d.ellipse((q - 7, row(2.25) - 18, q + 1, row(2.25) - 10), fill='white'); d.arc((q - 14, row(2.25) - 8, q + 10, row(2.25) + 16), 40, 280, fill='white', width=4); d.line((q - 3, row(2.25) - 9, q, row(2.25) + 2, q + 12, row(2.25) + 3, q + 16, row(2.25) + 13), fill='white', width=4)      # 휠체어 자리
        for zc in (-8.2, -5.7, 5.7, 8.2): q = col(zc); d.polygon([(q - 8, row(1.02)), (q + 8, row(1.02)), (q, row(1.02) + 13)], fill='#c02a20')                      # 들어 올리는 자리
        A[si * HS:(si + 1) * HS] = np.asarray(im, float)
    for j in (0, 1):                                   # 앞 · 차 끝
        o, y = base(HF) if j == 0 else (np.repeat(PAL['white'][None], HF, 0), YB - (np.arange(HF) + .5) / HF * (YB - YA)); a = np.repeat(o[:, None], 1024, 1); D = .10 + .5 * np.clip((1.5 - y) / 1.1, 0, 1)[:, None] ** 1.5 * (1 + .3 * noise(HF, 1024, 24, 9, r)); S = np.zeros((HF, 1024))
        for _ in range(90 if j == 0 else 260): c = int(r.uniform(0, 1022)); a0 = int(r.uniform(0, HF * .6)); L = int(r.exponential(50) + 10); S[a0:a0 + L, c:c + 2] += np.linspace(1, 0, len(S[a0:a0 + L]))[:, None] * r.uniform(.1, .5)
        if j == 0:
            for _ in range(260): q, w = int(r.uniform(0, 1020)), int(r.uniform(HF * .1, HF * .9)); S[w:w + int(r.integers(1, 3)), q:q + int(r.integers(1, 4))] += r.uniform(.4, 1.6)      # 벌레 · 돌 자국
        D = np.clip(D + nd.gaussian_filter(S, (2, .7)) + (.55 if j else 0), 0, 1.3)[..., None]; a = a * (1 + .012 * noise(HF, 1024, 40, 30, r))[..., None]; a = a * (1 - .34 * D) + np.array([104, 92, 78.]) * .34 * D; im = Image.fromarray(a.clip(0, 255).astype('uint8')); d = ImageDraw.Draw(im)
        if j == 0 and font:
            yc = (e.G0 + e.G1) / 2; px = lambda x: (x + 1.6) / 3.2 * 1024; ry = lambda q: (YB - q) / (YB - YA) * HF; g = Image.new('L', (1024, 256)); gd = ImageDraw.Draw(g); gd.text((512, 80), 'KORAIL', font=ImageFont.truetype(font, 118), fill=255, anchor='mm'); gd.text((512, 196), '7101', font=ImageFont.truetype(font, 92), fill=255, anchor='mm'); g = g.crop(g.getbbox()); hh = int(.33 / (YB - YA) * HF); ww = int(g.width / g.height * .33 / 3.2 * 1024); g = g.resize((ww, hh), 3); im.paste('#f4f5f2', (int(px(0) - ww / 2), int(ry(yc) - hh / 2)), g)
        A[2 * HS:2 * HS + HF, j * 1024:(j + 1) * 1024] = np.asarray(im, float)
    a = np.zeros((HR, WPX, 3)); a[:] = (176, 178, 174); k = 1 + .05 * noise(HR, WPX, 60, 10, r) + .03 * noise(HR, WPX, 8, 2, r)      # 지붕: 집전기 먼지와 물때
    for q in np.arange(0, WPX, WPX // 14): k[:, q:q + 3] *= .7
    D = np.clip(.45 + .22 * noise(HR, WPX, 120, 14, r) + .10 * noise(HR, WPX, 10, 3, r), 0, 1)[..., None]; a = a * k[..., None]; A[2 * HS + HF:2 * HS + HF + HR] = a * (1 - .5 * D) + np.array([92, 80, 70.]) * .5 * D
    Image.fromarray(A.clip(0, 255).astype('uint8')).save(f'{IMG}/{out}', quality=90); print(out, A.shape)
DEST = {1: '청량리', 6: '수서', 12: '판교', 22: '기흥', 28: '송동', 30: '공도', 35: '오포'}      # 다이어의 종착역 (역 번호)
def led(name, words, w, h, size, font):
    b = ImageFont.truetype(font, size); L = [b.getlength(t) for t, _ in words]; x = (w - sum(L)) / 2; o = np.zeros((h * 8, w * 8, 3)) + (13, 14, 15); yy, xx = np.mgrid[:8, :8]; dot = (yy - 3.5) ** 2 + (xx - 3.5) ** 2 < 9.5; col = np.zeros((h, w, 3)) + (26, 27, 28)
    for (t, c), l in zip(words, L): g = Image.new('L', (w, h)); ImageDraw.Draw(g).text((x, h / 2 + 1), t, font=b, fill=255, anchor='lm'); col[np.asarray(g) > 110] = [int(c[k:k + 2], 16) for k in (1, 3, 5)]; x += l
    big = np.repeat(np.repeat(col, 8, 0), 8, 1); m = np.tile(dot, (h, w)); o[m] = big[m]; Image.fromarray(o.astype('uint8')).save(f'{IMG}/led/{name}.jpg', quality=92)
def small(font):
    r = np.random.default_rng(5); n = 512; sv = lambda f, a: Image.fromarray(np.clip(a, 0, 255).astype('uint8')).save(f'{IMG}/{f}', quality=88)
    a = np.full((n, n, 3), 205.); a *= (1 + .05 * noise(n, n, 30, 30, r) + .05 * noise(n, n, 1.2, 1.2, r))[..., None]; D = np.clip(.35 * noise(n, n, 22, 30, r) + .25 * noise(n, n, 5, 12, r) + .30, 0, 1)[..., None]; a = a * (1 - .55 * D) + np.array([118, 92, 68.]) * .55 * D                    # 밑 기기: 쇳가루 · 녹 먼지
    for _ in range(60): x, y = r.integers(0, n, 2); L = int(r.integers(6, 46)); a[y:y + 1, x:x + L] *= r.uniform(.72, 1.18)
    sv('grime.jpg', a)
    a = np.full((n, n, 3), (196, 198, 200.)); s = r.random((n, n)); s = nd.gaussian_filter(s, .7); s = (s - s.mean()) / s.std(); a *= (1 + .10 * s + .03 * noise(n, n, 40, 40, r))[..., None]; a[s > 1.9] = (92, 100, 112); a[s < -2.0] = (232, 232, 226); W_ = np.clip(noise(n, n, 60, 4, r) * .3, 0, 1)[..., None]; a = a * (1 - .10 * W_); sv('floor.jpg', a)      # 바닥: 잔 알갱이가 섞인 장판
    y, x = np.mgrid[:n, :n]; w = .5 + .25 * np.sin(x * np.pi / 2) * (y // 2 % 2) + .25 * np.sin(y * np.pi / 2) * (x // 2 % 2); a = np.full((n, n, 3), 214.) * (.80 + .22 * w + .05 * noise(n, n, 2, 2, r))[..., None]
    for i in range(16):
        for j in range(16): cx, cy = (i + .5 * (j % 2)) * 32 + 8, j * 32 + 16; m = (np.abs(x - cx) + np.abs(y - cy)) < 5; a[m] *= (.80, .92, .70) if (i + j) % 3 else (1.12, 1.10, .86)
    if font:                                           # LED 표시기: 앞 오른쪽 = 편성 번호 · 앞 왼쪽과 옆 = 행선지 (끝에 x = 급행)
        os.makedirs(f'{IMG}/led', exist_ok=True); led('no', [('7101', '#8fe04a')], 96, 48, 34, font)
        for k, t in DEST.items():
            for x in ('', 'x'): led(f'{k}{x}_f', [(t, '#ff5a3a' if x else '#ffa030')], 96, 48, 33, font); led(f'{k}{x}_s', [('급행 ', '#ff4a34')] * bool(x) + [(t + '행', '#ffa030')], 132, 24, 21, font)
    sv('fabric.jpg', a)                                # 좌석 천: 짜임과 작은 마름모
    a = np.full((n, n, 3), 236.) * (1 + .010 * noise(n, n, 60, 60, r) * .3 + .008 * noise(n, n, 1, 1, r))[..., None]; D = np.clip(noise(n, n, 40, 60, r) * .3 - .1, 0, 1)[..., None]; sv('panel.jpg', a * (1 - .06 * D) - np.array([0, 2, 7.]) * D)      # 안벽 판: 손때가 살짝 탄 흰 판
def skin(m, tex):                                      # 흰 · 녹 · 검 · 지붕 재질에 그 자리의 그림을 붙임
    for k in ('white', 'green', 'black', 'roof'):
        if k not in m.m or not m.m[k][0]: continue
        q = m.m[k]; V = np.concatenate(q[0]); N = np.concatenate(q[1]); t = V.reshape(-1, 3, 3); f = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); f = f / (np.linalg.norm(f, axis=1, keepdims=True) + 1e-9); c = t.mean(1); f = np.repeat(f, 3, 0); c = np.repeat(c, 3, 0); U = np.zeros((len(V), 2)); a = np.abs(f); up = (a[:, 1] > .8) | ((k == 'roof')); sd = ~up & (a[:, 0] >= a[:, 2]); fr = ~up & ~sd
        for sel, kd in ((up & (V[:, 1] == V[:, 1]), 'T'), (sd & (c[:, 0] > 0), 'L'), (sd & (c[:, 0] <= 0), 'R'), (fr & (c[:, 2] > 9.76), 'F'), (fr & (c[:, 2] <= 9.76), 'E')):
            if sel.any(): u, v = uv(kd, V[sel, 0], V[sel, 1], V[sel, 2]); U[sel] = np.stack([np.broadcast_to(u, sel.sum()), np.broadcast_to(v, sel.sum())], 1)
        m.m[k] = [[V], [N], [U.clip(.0002, .9998).astype(np.float32)]]; col, me, ro, _, dbl, al = m.mat[k]; m.mat[k] = ('#ffffff', me, ro, tex, dbl, al)
if __name__ == '__main__':
    sys.path.insert(0, T); font = sys.argv[1] if len(sys.argv) > 1 else None
    small(font); make('#08ed06', 'skin_g.jpg', font); make('#d4003b', 'skin_r.jpg', font)
