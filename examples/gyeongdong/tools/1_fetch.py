#!/usr/bin/env python3
"""1 단계 — 공개 자료 받기  (python3 tools/1_fetch.py)  역 (노선도 맞추기) · 지상 구간의 건물 · 길 · 물 · 땅 덮개 · 높이
Overture Maps / © OpenStreetMap 기여자 (ODbL) · 높이 AWS Terrain Tiles · 땅 덮개 ESA WorldCover (CC BY 4.0)"""
import sys; from overture import *
import overture as ov
rel = sorted(ls('release/', '/'))[-1]; print('Overture', rel); what = sys.argv[1]
def dump(name, rows, f): json.dump([x for x in map(f, rows) if x], open(f'{OUT}/{name}.json', 'w'), ensure_ascii=False); print(name, 'ok')
G = lambda r: json.loads(shapely.to_geojson(shapely.from_wkb(r['geometry']))); N = lambda r: (r['names'] or {}).get('primary') or ''
if what == 'station': dump('station', fetch(rel, 'theme=base/type=infrastructure', ['subtype', 'class', 'names', 'geometry'], lambda r: r['class'] in ('railway_station', 'subway_station', 'railway_halt', 'stop_position', 'stop')and N(r)), lambda r: dict(n=N(r), c=r['class'], g=list(shapely.from_wkb(r['geometry']).centroid.coords[0])))
ov.BB = (127.14, 36.97, 127.26, 37.15)                    # 송동 남쪽 ~ 공도 (지상 구간)
if what == 'bld': dump('bld', fetch(rel, 'theme=buildings/type=building', ['height', 'num_floors', 'class', 'geometry']), lambda r: dict(h=r['height'], f=r['num_floors'], c=r['class'], g=G(r)))
if what == 'road': dump('road', fetch(rel, 'theme=transportation/type=segment', ['subtype', 'class', 'names', 'road_flags', 'level_rules', 'geometry']), lambda r: dict(t=r['subtype'], c=r['class'], n=N(r), b=any('is_bridge' in x['values'] for x in r['road_flags'] or []), u=any('is_tunnel' in x['values'] for x in r['road_flags'] or []), g=G(r)))
if what == 'water': dump('water', fetch(rel, 'theme=base/type=water', ['subtype', 'class', 'geometry']), lambda r: dict(c=r['class'], g=G(r)))
if what == 'cover': dump('cover', fetch(rel, 'theme=base/type=land_cover', ['subtype', 'cartography', 'geometry'], lambda r: (r['cartography'] or {}).get('max_zoom', 15) >= 13), lambda r: dict(c=r['subtype'], g=json.loads(shapely.to_geojson(shapely.clip_by_rect(shapely.from_wkb(r['geometry']), *ov.BB)))))
if what in ('dem', 'dem2'):
    if what == 'dem2': ov.BB = (127.115, 37.33, 127.26, 37.41)
    Z = 13; bb = ov.BB; n = 2 ** Z; X = lambda lo: (lo + 180) / 360 * n; Y = lambda la: (1 - math.asinh(math.tan(math.radians(la))) / math.pi) / 2 * n
    x0, x1, y0, y1 = int(X(bb[0])), int(X(bb[2])), int(Y(bb[3])), int(Y(bb[1])); A = np.zeros(((y1 - y0 + 1) * 256, (x1 - x0 + 1) * 256), np.float32)
    def one(q): x, y = q; a = np.asarray(Image.open(io.BytesIO(http(f'https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{Z}/{x}/{y}.png').content)).convert('RGB')).astype(np.float32); A[(y - y0) * 256:(y - y0 + 1) * 256, (x - x0) * 256:(x - x0 + 1) * 256] = a[..., 0] * 256 + a[..., 1] + a[..., 2] / 256 - 32768
    with cf.ThreadPoolExecutor(16) as ex: list(ex.map(one, [(x, y) for x in range(x0, x1 + 1) for y in range(y0, y1 + 1)]))
    np.save(f'{OUT}/{what}.npy', A); json.dump(dict(Z=Z, x0=x0, y0=y0), open(f'{OUT}/{what}.json', 'w')); print('dem', A.shape, A.min(), A.max())

if what == 'opo':                                         # 오포지선이 따라가는 서현로 (국지도 57호선) 와 그 둘레 높이
    ov.BB = (127.115, 37.33, 127.26, 37.41); dump('road_opo', fetch(rel, 'theme=transportation/type=segment', ['subtype', 'class', 'names', 'routes', 'geometry'], lambda r: r['class'] in ('primary', 'secondary', 'tertiary', 'trunk')), lambda r: dict(n=N(r), c=r['class'], r=[x.get('ref') for x in r['routes'] or []], g=G(r)))
if what == 'gw':                                          # 청량리 북쪽: 경원선의 선로 모양
    ov.BB = (127.040, 37.576, 127.072, 37.628); dump('gw', fetch(rel, 'theme=transportation/type=segment', ['subtype', 'class', 'names', 'geometry'], lambda r: r['subtype'] == 'rail'), lambda r: dict(n=N(r), c=r['class'], g=G(r)))
