#!/usr/bin/env python3
"""7c 단계 — 선로마다 어느 굴에 드는지  (python3 tools/7c_bore.py → data/bore.json)
[점 번호, 여섯 자리 수, …] 되풀이 묶음: 자리 = 완행 하행 · 완행 상행 · 급행 하행 · 급행 상행 · 특급 하행 · 특급 상행 의 굴 번호 (지상 · 역은 모두 1). 4_line 의 굴 가르기와 같음 — 벽 너머 열차의 스치는 소리를 내지 않는 데 씀"""
import sys, os, json, importlib.util as iu; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); sys.argv = sys.argv[:1]
sp = iu.spec_from_file_location('l4', os.path.join(os.path.dirname(os.path.abspath(__file__)), '4_line.py')); L = iu.module_from_spec(sp); sp.loader.exec_module(L); D = L.R + '/data/'
o = [json.load(open(D + 'route.json'))[3::4], json.load(open(D + 'fast.json')), json.load(open(D + 'pass.json'))]; rows = []; last = None
for g in range(L.N):
    c = 111111
    if g < L.N - 1 and g != L.NM - 1 and L.K[g] >= 2 and L.IST[g] < 0 and not L.NM <= g < L.TW0:
        p = [-s * q[g] for q in o for s in (1, -1)]; b = [(-L.HX, 0), (L.HX, 0)] if L.HAN0 <= g < L.HAN1 else L.bores(g); c = int(''.join(str(1 + min(range(len(b)), key=lambda i: abs(b[i][0] - x))) for x in p))
    if c != last: rows += [g, c]; last = c
json.dump(rows, open(D + 'bore.json', 'w')); n = sum((rows[i + 2] if i + 2 < len(rows) else L.N) - rows[i] for i in range(0, len(rows), 2) if rows[i + 1] != 111111); print('묶음', len(rows) // 2, '갈라진 굴', n * 10, 'm')
