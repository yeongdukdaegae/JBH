#!/usr/bin/env python3
"""1 단계 — 공개 자료 받기 · 노선 잇기   (python3 tools/1_fetch.py)
  필요: pip install numpy pyarrow requests shapely pillow
  선로 · 건물 · 하천 : Overture Maps (OpenStreetMap 기여자 · ODbL)   높이 : AWS Terrain Tiles (terrarium · SRTM 등)
  결과: build/ 아래 legs.geojson rail.geojson water.geojson bld.geojson station.json dem.npy dem.json"""
import os, re, io, sys, json, math, heapq, collections, threading, concurrent.futures as cf
import numpy as np, requests, shapely, shapely.ops, pyarrow as pa, pyarrow.compute as pc, pyarrow.parquet as pq
from PIL import Image
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'build'); os.makedirs(OUT, exist_ok=True)
BB = (128.55, 36.75, 129.20, 37.85)                       # 영주 ~ 강릉
B = 'https://overturemaps-us-west-2.s3.amazonaws.com/'
TL = threading.local()

def http(url, **k):
    if not hasattr(TL, 's'): TL.s = requests.Session()
    for t in range(5):
        try:
            r = TL.s.get(url, timeout=60, **k)
            if r.status_code in (200, 206): return r
            err = r.status_code
        except requests.RequestException as e: err = e
    raise IOError(f'{url}: {err}')

class Remote(io.RawIOBase):                               # 파일 전체가 아니라 필요한 바이트만 읽음
    def __init__(s, k, n): s.k, s.n, s.p = k, n, 0
    def seekable(s): return True
    def readable(s): return True
    def tell(s): return s.p
    def seek(s, o, w=0): s.p = o if w == 0 else s.p + o if w == 1 else s.n + o; return s.p
    def read(s, n=-1):
        n = s.n - s.p if n < 0 else min(n, s.n - s.p)
        if n <= 0: return b''
        d = http(B + s.k, headers={'Range': f'bytes={s.p}-{s.p + n - 1}'}).content; s.p += len(d); return d
    def readinto(s, b): d = s.read(len(b)); b[:len(d)] = d; return len(d)

def ls(prefix, delim=''):
    out, tok = [], None
    while True:
        q = {'list-type': 2, 'prefix': prefix}
        if delim: q['delimiter'] = delim
        if tok: q['continuation-token'] = tok
        t = http(B, params=q).text
        out += re.findall(r'<CommonPrefixes><Prefix>([^<]+)', t) if delim else [(a, int(b)) for a, b in re.findall(r'<Key>([^<]+)</Key>.*?<Size>(\d+)</Size>', t)]
        m = re.search(r'<NextContinuationToken>([^<]+)', t)
        if not m: return out
        tok = m[1]

def fetch(rel, typ, cols, keep=None):
    k4 = ('xmin', 'xmax', 'ymin', 'ymax')
    hit = lambda s: s['xmin'] <= BB[2] and s['xmax'] >= BB[0] and s['ymin'] <= BB[3] and s['ymax'] >= BB[1]
    def one(f):
        P = pq.ParquetFile(Remote(*f)); md = P.metadata; res = []
        names = [md.row_group(0).column(i).path_in_schema for i in range(md.num_columns)]
        for i in range(md.num_row_groups):
            st = {k: md.row_group(i).column(names.index('bbox.' + k)).statistics for k in k4}
            if not hit({k: (v.min if 'min' in k else v.max) for k, v in st.items()}): continue
            for r in P.read_row_group(i, columns=cols + ['bbox']).to_pylist():
                if hit(r['bbox']) and (keep is None or keep(r)): res.append(r)
        return res
    with cf.ThreadPoolExecutor(24) as ex: rows = [r for x in ex.map(one, ls(f'{rel}{typ}/')) for r in x]
    print(typ, len(rows)); return rows

def save(name, feats):
    fc = {'type': 'FeatureCollection', 'features': [{'type': 'Feature', 'properties': p, 'geometry': json.loads(shapely.to_geojson(g))} for p, g in feats]}
    json.dump(fc, open(os.path.join(OUT, name), 'w'), ensure_ascii=False)

# ── 노선 잇기: 선로를 그래프로 만들고 급히 꺾이지 않는 길만 따라감 · 역전 구간 (스위치백) 은 구간을 나눔 ──
KM = np.array([111320 * math.cos(math.radians(37.2)), 110990])
nb = collections.defaultdict(dict)
def nm(r): return (r['names'] or {}).get('primary') or ''
def build_graph(rail):
    key = lambda p: (round(p[0], 6), round(p[1], 6))
    for r in rail:
        if r['class'] not in ('standard_gauge', 'unknown'): continue
        c = [key(p) for p in shapely.from_wkb(r['geometry']).coords]; a = np.array(c) * KM
        d = np.r_[0, np.cumsum(np.hypot(*np.diff(a, axis=0).T))]
        for i in range(len(c) - 1):
            L = d[i + 1] - d[i]; f = (d[i] + d[i + 1]) / 2 / d[-1]; fl = set()
            if L == 0: continue
            for x in r['rail_flags'] or []:
                b = x['between'] or [0, 1]
                if b[0] <= f <= b[1]: fl |= set(x['values'])
            nb[c[i]][c[i + 1]] = nb[c[i + 1]][c[i]] = (L, nm(r), 'T' if 'is_tunnel' in fl else 'B' if 'is_bridge' in fl else '')
def path(s, g):
    P = list(nb); A = np.array(P) * KM; near = lambda q: P[int(np.argmin(np.hypot(*(A - np.array(q) * KM).T)))]
    s, g = near(s), near(g); hd = lambda a, b: math.atan2((b[1] - a[1]) * KM[1], (b[0] - a[0]) * KM[0])
    q, D, pv, k = [(0, 0, s, None)], {(s, None): 0}, {}, 0
    while q:
        d, _, u, p = heapq.heappop(q)
        if D[(u, p)] < d: continue
        if u == g:
            o, st = [], (u, p)
            while st: o.append(st[0]); st = pv.get(st)
            return o[::-1]
        for v, (L, n, _f) in nb[u].items():
            if v == p or (p and abs((hd(u, v) - hd(p, u) + math.pi) % (2 * math.pi) - math.pi) > 0.8): continue
            w = d + L * (1 if n in ('영동선', '황지본선', '하이원추추파크 전용선') else 1.15)
            if w < D.get((v, u), 1e18): k += 1; D[(v, u)] = w; pv[(v, u)] = (u, p); heapq.heappush(q, (w, k, v, u))
    raise SystemExit(f'길이 끊김: {s} → {g}')

def houses(rel):                                       # 건물: 실제 윤곽 · 높이 · 종류 · 이름 · (있으면) 벽과 지붕 색
    b = fetch(rel, 'theme=buildings/type=building', ['geometry', 'height', 'num_floors', 'subtype', 'class', 'names', 'facade_color', 'roof_color', 'roof_shape'])
    save('bld.geojson', [({'h': r['height'] or (r['num_floors'] or 0) * 3.0, 'sub': r['subtype'] or '', 'cls': r['class'] or '', 'name': nm(r) or '', 'wall': r['facade_color'] or '', 'roof': r['roof_color'] or '', 'shape': r['roof_shape'] or ''}, shapely.from_wkb(r['geometry'])) for r in b])
def roads(rel):                                        # 도로: 실제 중심선 · 등급 (다리 · 굴 구간 표시)
    ok = ('motorway', 'trunk', 'primary', 'secondary', 'tertiary', 'residential', 'unclassified', 'living_street', 'service')
    r = fetch(rel, 'theme=transportation/type=segment', ['geometry', 'names', 'subtype', 'class', 'subclass', 'road_flags'], lambda r: r['subtype'] == 'road' and r['class'] in ok and r['subclass'] not in ('driveway', 'parking_aisle'))
    o = []
    for x in r:                                        # 다리 · 굴 표시는 길의 일부 구간에만 걸림 (between) → 그 자리에서 나눔
        g = shapely.from_wkb(x['geometry']); fl = [(*(q['between'] or (0., 1.)), v) for q in (x['road_flags'] or []) for v in (q['values'] or [])]; c = sorted({0., 1.} | {t for q in fl for t in q[:2]})
        for a, b in zip(c, c[1:]):
            if b - a > 1e-6: o.append(({'cls': x['class'], 'name': nm(x) or '', 'flag': ' '.join(sorted({v for p, q, v in fl if p <= (a + b) / 2 <= q}))}, g if len(c) == 2 else shapely.ops.substring(g, a, b, normalized=True)))
    save('road.geojson', o)
def cover(rel):                                            # 위성 토지피복 (ESA WorldCover 10 m) 의 숲 · 농경지
    r = fetch(rel, 'theme=base/type=land_cover', ['geometry', 'subtype', 'cartography'], lambda r: r['subtype'] in ('forest', 'crop') and (r['cartography'] or {}).get('max_zoom', 15) >= 13)
    save('cover.geojson', [({'cls': c}, g) for c, g in ((x['subtype'], shapely.intersection(shapely.make_valid(shapely.from_wkb(x['geometry'])), shapely.box(*BB))) for x in r) if not g.is_empty])
def farm(rel):                                         # 농로 (샛길) 와 논밭 구역
    r = fetch(rel, 'theme=transportation/type=segment', ['geometry', 'subtype', 'class'], lambda r: r['subtype'] == 'road' and r['class'] == 'track'); save('lane.geojson', [({}, shapely.from_wkb(x['geometry'])) for x in r])
    r = fetch(rel, 'theme=base/type=land_use', ['geometry', 'subtype', 'class'], lambda r: r['subtype'] in ('agriculture', 'horticulture')); save('farm.geojson', [({'cls': x['class']}, shapely.from_wkb(x['geometry'])) for x in r])
def platforms(rel):                                    # 실제 승강장
    r = fetch(rel, 'theme=base/type=infrastructure', ['geometry', 'subtype', 'class', 'names'], lambda r: r['class'] == 'platform'); save('platform.geojson', [({'name': nm(x) or ''}, shapely.from_wkb(x['geometry'])) for x in r])
def tunnels(rail):                                     # 선로의 굴 구간만 (본선 말고도 솔안터널처럼 땅 밑으로 지나는 선로를 땅 위에 놓지 않게)
    o = []
    for r in rail:
        g = shapely.from_wkb(r['geometry'])
        for x in r['rail_flags'] or []:
            if 'is_tunnel' in (x['values'] or []): a, b = x['between'] or (0, 1); o.append(({'name': nm(r) or ''}, shapely.ops.substring(g, a, b, normalized=True)))
    save('tunnel.geojson', o)
# 옛 강릉역 (2014 년에 걷힘): 땅속 고속철도에서 갈라져 율곡로 옆을 지나 역 북쪽 빈터로 (사용자가 항공사진에 그어 준 선 · 그 너머 구내는 빈터의 축을 따라 어림)
OLDGN = [(128.8960165, 37.7616863), (128.8962399, 37.7619402), (128.8964738, 37.7622111), (128.8966971, 37.7625242), (128.8969204, 37.7628458), (128.8971648, 37.7632350), (128.8973987, 37.7635904), (128.8976538, 37.7640220), (128.8978982, 37.7644282), (128.8981640, 37.7647921), (128.8984831, 37.7651306), (128.8988875, 37.7654862), (128.8993131, 37.7658333), (128.8997174, 37.7661720), (128.9001111, 37.7665022)]
def old_gn(c):                                             # 고속철도의 북쪽 끝을 옛 선로로 바꿈 (점 목록 · 어느 쪽에서 시작하든)
    c = [tuple(p) for p in c]; rev = c[0][1] > c[-1][1]; c = c[::-1] if rev else c; c = [p for p in c if not (p[1] > OLDGN[0][1] - 5e-5 and abs(p[0] - 128.897) < .006)] + OLDGN; return c[::-1] if rev else c
def main():
    rel = sorted(ls('release/', '/'))[-1]; print('Overture', rel)
    rail = fetch(rel, 'theme=transportation/type=segment', ['geometry', 'names', 'subtype', 'class', 'rail_flags'], lambda r: r['subtype'] == 'rail')
    build_graph(rail); tunnels(rail)
    # A 영주 → 통리 → 심포리 → 흥전 인상선 끝 · B 흥전 → 나한정 인상선 끝 (뒤로) · C 나한정 → 도계 → 동해 → 강릉
    way = [[(128.6285, 36.8055), (129.0363, 37.2165)], [(129.0363, 37.2165), (129.0328, 37.1970)], [(129.0328, 37.1970), (129.0414, 37.2210), (128.8970, 37.7625)]]
    legs, used = [], set()
    for li, pts in enumerate(way):
        o = path(pts[0], pts[1])
        for a, b in zip(pts[1:], pts[2:]): o += path(a, b)[1:]
        run = [o[0]]; fl = None
        for u, v in zip(o, o[1:]):
            _, n, f = nb[u][v]; used.add(frozenset((u, v)))
            if li == 2 and n == '경강선' and f == 'T': f = ''          # 강릉 시내 지하화 (2017) 전의 지상선으로
            if fl is not None and f != fl: legs.append(({'leg': 'ABC'[li], 'kind': fl}, shapely.LineString(run))); run = [u]
            run.append(v); fl = f
        legs.append(({'leg': 'ABC'[li], 'kind': fl}, shapely.LineString(run)))
    legs[-1] = (legs[-1][0], shapely.LineString(old_gn(legs[-1][1].coords))); save('legs.geojson', legs)
    rl = [({'name': nm(r)}, shapely.from_wkb(r['geometry'])) for r in rail if r['class'] in ('standard_gauge', 'unknown')]
    north = lambda g: g.bounds[1] > OLDGN[0][1] and g.bounds[0] > 128.89 and g.bounds[2] < 128.91      # 땅속 고속철도 강릉역 둘레의 선로는 뺌
    save('rail.geojson', [(p, shapely.LineString(old_gn(g.coords)) if p['name'] == '경강선' and g.bounds[1] < OLDGN[0][1] < g.bounds[3] and abs(g.bounds[0] - 128.895) < .02 else g) for p, g in rl if not north(g)])
    w = fetch(rel, 'theme=base/type=water', ['geometry', 'subtype', 'class'])
    save('water.geojson', [({'sub': r['subtype'], 'cls': r['class']}, g) for r in w for g in [shapely.from_wkb(r['geometry'])] if g.geom_type in ('Polygon', 'MultiPolygon') and r['subtype'] != 'ocean'])
    houses(rel); roads(rel); farm(rel); cover(rel); platforms(rel)
    inf = fetch(rel, 'theme=base/type=infrastructure', ['geometry', 'subtype', 'class', 'names'], lambda r: 'station' in (r['class'] or '') or 'halt' in (r['class'] or ''))
    save('station.geojson', [({'name': nm(r), 'cls': r['class']}, shapely.from_wkb(r['geometry']).centroid) for r in inf if nm(r)])
    # 행정구역: 시 · 군 · 읍 · 면 · 동 = 면 · 리 = 마을 점 (리 경계선은 이 자료에 없음)
    kr = lambda r: r['country'] == 'KR'
    save('adm.geojson', [({'name': nm(r), 'sub': r['subtype']}, shapely.from_wkb(r['geometry'])) for r in fetch(rel, 'theme=divisions/type=division_area', ['geometry', 'names', 'subtype', 'class', 'country'], kr) if r['class'] == 'land' and r['subtype'] in ('region', 'county', 'locality')])
    save('ri.geojson', [({'name': nm(r)}, shapely.from_wkb(r['geometry'])) for r in fetch(rel, 'theme=divisions/type=division', ['geometry', 'names', 'country'], kr) if nm(r).endswith('리')])
    # 높이: 확대 13 (한 점 약 15 m)
    Z = 13; tx = lambda lo: (lo + 180) / 360 * 2 ** Z; ty = lambda la: (1 - math.asinh(math.tan(math.radians(la))) / math.pi) / 2 * 2 ** Z
    x0, x1, y0, y1 = int(tx(BB[0])), int(tx(BB[2])), int(ty(BB[3])), int(ty(BB[1]))
    D = np.zeros(((y1 - y0 + 1) * 256, (x1 - x0 + 1) * 256), np.float32)
    def tile(q):
        x, y = q; a = np.asarray(Image.open(io.BytesIO(http(f'https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{Z}/{x}/{y}.png').content)).convert('RGB')).astype(np.float32)
        D[(y - y0) * 256:(y - y0 + 1) * 256, (x - x0) * 256:(x - x0 + 1) * 256] = a[..., 0] * 256 + a[..., 1] + a[..., 2] / 256 - 32768
    with cf.ThreadPoolExecutor(24) as ex: list(ex.map(tile, [(x, y) for x in range(x0, x1 + 1) for y in range(y0, y1 + 1)]))
    np.save(os.path.join(OUT, 'dem.npy'), D); R = 20037508.342789244; px = 2 * R / 2 ** Z / 256
    json.dump({'x0': -R + x0 * 256 * px, 'y0': R - y0 * 256 * px, 'px': px}, open(os.path.join(OUT, 'dem.json'), 'w'))
    print('DEM', D.shape, float(D.min()), float(D.max()))
main()
