#!/usr/bin/env python3
"""6 단계 — 지금 지나는 행정구역 (리 단위)   (python3 tools/6_ri.py · 필요: numpy shapely scipy · 3 단계 다음)
  도 · 시군 · 읍면동 = 실제 경계 안 (build/adm.geojson) · 리 = 같은 읍면 안에서 가장 가까운 마을 점 (build/ri.geojson · 3 km 까지)
  → 리 경계선 자료가 없어 리가 바뀌는 자리는 어림 · 결과: data/ri.json [노선 번호, 이름, …]"""
import shapely, shapely.geometry as sg
from geo import *
P = np.array(json.load(open(os.path.join(PRJ, 'data', 'route.json')))).reshape(-1, 3)[:, [0, 2]]; EN = np.c_[P[:, 0] + E0, N0 - P[:, 1]]
A = [(f['properties'], sg.shape(f['geometry'])) for f in feats('p_adm.geojson')]; V = [(f['properties']['name'], sg.shape(f['geometry'])) for f in feats('p_ri.geojson')]
for _, g in A: shapely.prepare(g)
S = {k: [(p['name'], g) for p, g in A if p['sub'] == k] for k in ('region', 'county', 'locality')}
pt = shapely.points(EN[::5]); IN = {k: [next((n for n, h in zip(names, col) if h), '') for col in zip(*[shapely.contains(g, pt) for _, g in L])] for k, L in S.items() for names in [[n for n, _ in L]]}   # 50 m 마다
vill = {}
for n, g in V:
    for t, q in S['locality']:
        if shapely.contains(q, g): vill.setdefault(t, []).append((n, g.x, g.y)); break
rows = []
for k in ('region', 'county'):                              # 해안 매립지처럼 도 · 시 경계 밖으로 나온 점은 앞 이름으로
    for i in range(1, len(IN[k])): IN[k][i] = IN[k][i] or IN[k][i - 1]
for i, e in enumerate(EN[::5]):
    t = IN['locality'][i]; w = vill.get(t, []) if t[-1:] in '읍면' else []; r = ''
    if w: d = [np.hypot(x - e[0], y - e[1]) for _, x, y in w]; j = int(np.argmin(d)); r = w[j][0] if d[j] < 3000 else ''
    rows.append(' '.join(q for q in (IN['region'][i], IN['county'][i], t, r) if q))
for i in range(1, len(rows) - 3):                            # 200 m 도 안 되게 스치는 이름은 앞 이름으로
    if rows[i] != rows[i - 1] and rows[i - 1] in rows[i + 1:i + 4]: rows[i] = rows[i - 1]
o = []
for i, r in enumerate(rows):
    if not o or r != o[-1]: o += [i * 5, r]
json.dump(o, open(os.path.join(PRJ, 'data', 'ri.json'), 'w'), ensure_ascii=False, separators=(',', ':'))
print('구간', len(o) // 2, '리', len({r.split()[-1] for r in o[1::2] if r.endswith('리')}), '빈 곳', sum(not r for r in rows)); [print('%6.1f km  %s' % (a / 100, b)) for a, b in zip(o[::2], o[1::2])]
