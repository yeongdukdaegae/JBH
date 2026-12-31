#!/usr/bin/env python3
"""6b 단계 — 계통 · 방향마다의 차내 안내 화면과 출발 전 노선도 메뉴 그림  (python3 tools/6b_info.py)  emu/tools/images.py 의 그림 틀을 함께 씀"""
import sys, os, re; sys.argv = [sys.argv[0], os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'build', 'pret')]
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); src = open(R + '/../emu/tools/images.py').read().replace("__file__", "'" + os.path.abspath(R + '/tools/x.py') + "'"); src = src[:src.index('# 광고: 그림')]
a = src.index('def info(k, st, rev=0):'); fn = src[a:].replace('def info(k, st, rev=0):', 'def info(rt, d, k, st):').replace("SQ = ST[::-1] if rev else ST; NO = (lambda q: 130 - q) if rev else (lambda q: 101 + q);", "IX = ROUTE[rt][::-1] if d == 'b' else ROUTE[rt]; SQ = [ST[i] for i in IX]; n_ = len(SQ);").replace("'경동선'", "'경동선'").replace("f'G{NO(k)}'", "('G%d' % (101 + IX[k])) if IX[k] < 30 else 'O%d' % (IX[k] - 29)").replace('30 - 6', 'n_ - 6').replace('a + 6 < 30', 'a + 6 < n_').replace("'내리실 문은 왼쪽입니다'", "'내리실 문은 %s쪽입니다' % ('왼' if LEFT_(IX[k], rt) else '오른')").replace("'Doors on your left'", "'Doors on your ' + ('left' if LEFT_(IX[k], rt) else 'right')")
fn = fn.replace('for j in range(a, a + 6):', 'for j in range(a, min(a + 6, n_)):').replace('X(a + 5)', 'X(min(a + 5, n_ - 1))')
fn = re.sub(r"c\.save\(.*\)", "os.makedirs(f'{P}/info/{d}{rt + 1}', exist_ok=True); c.save(f'info/{d}{rt + 1}/{d}{rt + 1}_{IX[k] + 1}{\"x\" if XF else st}.jpg')", fn)
fn = re.sub(r'\bGR\b', "(GR if rt not in (5, 6) else '#d4003b')", fn).replace("'#06230a'", "('#06230a' if rt not in (5, 6) else '#ffffff')").replace("'일반  Local'", "'급행  Express' if EXS[rt] else '일반  Local'")      # 신분당선 직결은 붉은 줄
exec(src[:a] + "ST = ST + [('분당', 'Bundang', ''), ('율동공원', 'Yuldong Park', ''), ('신현', 'Sinhyeon', ''), ('능평', 'Neungpyeong', ''), ('오포', 'Opo', '')]\nROUTE = [list(range(0, 22)), list(range(21, 30)), list(range(11, 30)), [11, 12, 13] + list(range(30, 35)), [11, 12, 13] + list(range(30, 35)), list(range(11, 28)), list(range(11, 22)), list(range(5, 22)), list(range(21, 30)), list(range(0, 6)), list(range(0, 12)), list(range(11, 22)), list(range(21, 26)), list(range(5, 12))]\nEXS = [0, 0, 1, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0, 0]\n" + fn)
from importlib import util as _u; _s = _u.spec_from_file_location('voice6', R + '/tools/6_voice.py'); V6 = _u.module_from_spec(_s); _s.loader.exec_module(V6)
RALL = [list(q) for q in ROUTE]; ROUTE[:] = [[i for i in q if i in V6.FASTS] if EXS[r] else q for r, q in enumerate(ROUTE)]      # 급행은 서는 역만 (화면) · 메뉴는 모두
XF = 0
LEFT_ = lambda i, rt: i not in V6.INNER or (EXS[rt] and i in V6.PASS and not XF)
def any_(rt, d, k, st):                                   # st n 다음 역 · a 이번 역 · x 급행이 완행 승강장에 설 때의 이번 역
    global XF; XF = int(st == 'x'); info(rt, d, k, 'a' if XF else st)
KF = os.path.join(R, 'fonts', 'korail')
if os.path.exists(KF + '.ttf'): F = lambda s, w='Bold': ImageFont.truetype(KF + ('_b.ttf' if w in ('Bold', 'ExtraBold', 'Black') else '.ttf'), int(s * Q))      # 코레일체
def spots(n):                                           # 메뉴의 역 자리 — 한 줄 8 역 · ㄹ 자 (lib/menu.jbl 의 sx · sy 와 같음)
    return [((-455 + 130 * (k % 8)) * (1 if k // 8 % 2 == 0 else -1), 150 - 122 * (k // 8)) for k in range(n)]
def menu(rt):
    c = Cv(1200, 660, '#f6efdf'); n = len(RALL[rt]); X = lambda p: (600 + p[0], 330 - p[1]); c.r(12, 12, 1188, 648, '#f6efdf', 16, outline='#c9b48c', width=6); c.r(36, 74, 1164, 78, '#d9c8a4'); q = [X(p) for p in spots(n)]; path = [q[0]]
    for a, b in zip(q, q[1:]):
        if a[1] != b[1]: e = 1 if a[0] > 600 else -1; path += [(a[0] + e * 62 * __import__('math').sin(t / 12 * 3.14159), a[1] + (b[1] - a[1]) * (1 - __import__('math').cos(t / 12 * 3.14159)) / 2) for t in range(1, 12)]
        path.append(b)
    for w, col in ((17, '#8a0f2e'), (12, '#d4003b')) if rt in (5, 6) else ((17, '#5f9a00'), (12, '#8fd400')): c.l(path, col, w)
    if rt in (3, 4): c.l(q[2:], '#e07a10', 12)
    c.i.resize((2400, 1320), Image.LANCZOS).save(f'{P}/menu{rt + 1}.png')
def table():                                            # 시간표 종이: 가로줄 14.4 (글자 12 의 줄 간격) · 세로줄 76 — lib/menu.jbl 의 ry · cx 와 같음
    i = Image.new('RGB', (2480, 1408), '#f6efdf'); d = ImageDraw.Draw(i); X = lambda x: (x + 620) * 2; Y = lambda y: (352 - y) * 2; q = lambda x0, y0, x1, y1, c: d.rectangle((X(x0), Y(y0), X(x1), Y(y1)), fill=c)
    d.rectangle((8, 8, 2471, 1399), outline='#c9b48c', width=8)
    for k in range(35): y = 226.8 - 14.4 * k if k < 30 else -213.2 - 14.4 * (k - 30); q(-606, y + 7.2, 606, y - 7.2, ('#ece1c6' if k % 2 else '#f9f4e8') if k < 30 else ('#f3dcc0' if k % 2 else '#faeddb'))
    for y, c in ((311, '#c9b48c'), (281, '#c9b48c'), (234.8, '#8a744a'), (-199, '#8a744a'), (-280, '#c9b48c')): q(-606, y + .8, 606, y - .8, c)
    for k in range(15): q(-484 + 76 * k - .5, 281, -484 + 76 * k + .5, -280, '#d9c8a4')
    i.save(f'{P}/table.png')
if __name__ == '__main__':
    table()
    jobs = [(r, d, k, s) for r in range(14) for d in 'ab' for k in range(len(ROUTE[r])) for s in ('nax' if EXS[r] and ROUTE[r][k] in V6.PASS else 'na')]
    with ProcessPoolExecutor(3) as ex: list(ex.map(any_, *zip(*jobs), chunksize=8))
    [menu(r) for r in range(14)]
    for f, col, bd, r in (('on', '#d8322a', '#7a1510', 13), ('off', '#f6efdf', '#8a7a60', 9), ('end', '#ffffff', '#2f4a10', 15), ('no', '#cfc4ac', '#b3a688', 5), ('here', '#ffd23c', '#7a5a10', 15)): i = Image.new('RGBA', (136, 136), (0, 0, 0, 0)); d = ImageDraw.Draw(i); d.ellipse((68 - r * 4, 68 - r * 4, 68 + r * 4, 68 + r * 4), fill=col, outline=bd, width=14); i.resize((68, 68), Image.LANCZOS).save(f'{P}/dot_{f}.png')
    for f, w, a in (('btn', 380, '#e6d5ae'), ('go', 460, '#4f7d12')): i = Image.new('RGBA', (w, 104), (0, 0, 0, 0)); ImageDraw.Draw(i).rounded_rectangle((3, 3, w - 4, 100), 22, fill=a, outline='#8a744a' if f == 'btn' else '#2f4a10', width=5); i.save(f'{P}/{f}.png')
    print('안내 화면', len(jobs))
