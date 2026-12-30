#!/usr/bin/env python3
"""7 단계 — 달리기에 쓰는 자료  (python3 tools/7_data.py)  route.json [x, y, z, 완행 선로의 좌우 자리, …] · limit · kinds · stations · paths"""
from layout import *; from surface import kinds
K, Q, G0 = kinds(); o = local(); rle = lambda a: [x for i in range(len(a)) if i == 0 or a[i] != a[i - 1] for x in (i, int(a[i]))]
W = lambda n, d: json.dump(d, open(f'{R}/data/{n}.json', 'w'), ensure_ascii=False)
W('route', [round(float(v), 3) for i in range(N) for v in (P[i, 0], H[i], P[i, 1], o[i])]); W('kinds', rle(K))
v = np.minimum(120, np.floor(4.5 * np.sqrt(SW) / 5) * 5); import scipy.ndimage as nd; v = nd.minimum_filter1d(v, 5); w = np.abs(np.gradient(o)); v[w > .35] = np.minimum(v[w > .35], 90); W('limit', rle(v))
rows = []
for i, (g, s) in enumerate(zip(SG, ST)):
    f = np.degrees(np.arctan2(*D[g])); xs, pf, lo, hl = LAY[s[4]]; left = s[4] in LEFT; rows += [s[0], int(g), 'O' if MAIN - 2 <= i < MAIN else s[4].replace('Q', 'C'), s[4].replace('Q', 'C'), round(float(f), 3), 1 if left else 0, hl, pf[-1][1] if left else (pf[-1][0] if xs[lo] < pf[-1][0] else pf[-1][1])]
W('stations', rows); W('misc', [NM, J0, MAIN, N]); W('joint', [int(SG[10]), int(SG[14])])
print('점', N, '제한 속도', {int(a): int((v == a).sum()) for a in np.unique(v)}, '이음매', SG[10], SG[14], 'J0', J0, 'NM', NM)
