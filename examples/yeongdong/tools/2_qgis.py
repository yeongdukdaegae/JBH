#!/usr/bin/env python3
"""2 단계 — QGIS 버퍼 · 좌표계 · 자르기   (QGIS 의 파이썬으로: python3.12 tools/2_qgis.py · 또는 QGIS 안의 파이썬 콘솔에서 실행)
  · 모두 EPSG:5187 (한국 동부원점 · m) 로 바꿈 → 게임 좌표 x = 동쪽 - E0 · z = N0 - 북쪽 (영주역 둘레가 원점)
  · 노선 버퍼: 2200 m = 지형 타일 · 350 m = 집 · 1500 m = 물 · 60 m = 측선
  결과: build/*.geojson · build/dem8.npy (8 m 격자) · build/yeongdong.qgz (QGIS 에서 열어 확인)"""
import os, sys, json
os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')
from qgis.core import (QgsApplication, QgsVectorLayer, QgsCoordinateReferenceSystem, QgsProject, QgsRasterLayer, QgsVectorFileWriter, QgsCoordinateTransformContext)
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, '..', 'build')
ALONE = QgsApplication.instance() is None
if ALONE: app = QgsApplication([], False); app.initQgis()
for p in ('/usr/share/qgis/python/plugins', os.path.join(QgsApplication.pkgDataPath(), 'python', 'plugins')):
    if p not in sys.path: sys.path.append(p)
import processing
from processing.core.Processing import Processing
Processing.initialize()
import numpy as np
from osgeo import gdal, osr
gdal.UseExceptions()
CRS = QgsCoordinateReferenceSystem('EPSG:5187')
E0, N0, TILE = 167000, 466000, 1024                        # 원점 (영주역 남서쪽) · 타일 한 변 m
RAD = 2200                                                 # 지형을 불러오는 반경 (main.jb 의 VIEW 와 같은 값)
f = lambda n: os.path.join(OUT, n)
run = lambda alg, **k: processing.run(alg, k)['OUTPUT']
def load(n): 
    l = QgsVectorLayer(f(n), n.split('.')[0], 'ogr'); assert l.isValid(), n
    l = run('native:reprojectlayer', INPUT=l, TARGET_CRS=CRS, OUTPUT='memory:')
    return run('native:fixgeometries', INPUT=l, METHOD=1, OUTPUT='memory:')
def write(l, n):
    o = QgsVectorFileWriter.SaveVectorOptions(); o.driverName = 'GeoJSON'; o.layerOptions = ['COORDINATE_PRECISION=3', 'RFC7946=NO']
    e = QgsVectorFileWriter.writeAsVectorFormatV3(l, f(n), QgsCoordinateTransformContext(), o); assert e[0] == 0, e
    print(n, l.featureCount())

legs = load('legs.geojson'); write(legs, 'p_legs.geojson')
buf = lambda d: run('native:buffer', INPUT=legs, DISTANCE=d, SEGMENTS=8, END_CAP_STYLE=0, JOIN_STYLE=0, MITER_LIMIT=2, DISSOLVE=True, OUTPUT='memory:')
near = lambda n, d: run('native:extractbylocation', INPUT=load(n), PREDICATE=[0], INTERSECT=buf(d), OUTPUT='memory:')
END = 'POINT(191027.4 573898.0)'                       # 노선 끝 (강릉): 역 앞 시가지는 끝에서 620 m 까지
town = lambda n, d: run('native:extractbylocation', INPUT=load(n), PREDICATE=[0], INTERSECT=run('native:geometrybyexpression', INPUT=buf(d), OUTPUT_GEOMETRY=0, EXPRESSION=f"combine(@geometry, buffer(geom_from_wkt('{END}'), 620))", OUTPUT='memory:'), OUTPUT='memory:')
corridor = buf(RAD + 40)
write(near('rail.geojson', 60), 'p_rail.geojson')
write(near('tunnel.geojson', 60), 'p_tunnel.geojson')
write(near('water.geojson', 1500), 'p_water.geojson')
write(near('station.geojson', 400), 'p_station.geojson')
write(near('adm.geojson', 50), 'p_adm.geojson'); write(near('ri.geojson', 3000), 'p_ri.geojson')      # 행정구역 (6 단계)
h = town('bld.geojson', 350)                               # 집 = 발자국을 감싸는 가장 작은 네모 (가로 · 깊이 · 방위)
write(run('native:orientedminimumboundingbox', INPUT=h, OUTPUT='memory:'), 'p_bld.geojson')
write(h, 'p_foot.geojson')                                              # 실제 윤곽 그대로
ROADGN = [[np.float64(191111.1), np.float64(573811.0)], [np.float64(191077.7), np.float64(573792.0)], [np.float64(191049.1), np.float64(573757.1)], [np.float64(191026.9), np.float64(573722.1)], [np.float64(191033.3), np.float64(573677.7)], [np.float64(191062.8), np.float64(573637.0)]]      # 옛 강릉역 앞길: 용지로에서 앞마당을 돌아 시내 길로 (어림)
YARD = "geom_from_wkt('MULTIPOLYGON(((190884.0 573630.0, 191007.8 573842.8, 191012.6 573890.4, 191033.3 573893.6, 191096.8 573807.9, 190947.5 573611.0, 190893.5 573598.3, 190884.0 573630.0)), ((191065.5 573901.0, 191091.8 573869.1, 191175.3 573863.4, 191175.3 573976.1, 191128.4 573976.1, 191065.5 573901.0)))')"      # 옛 강릉역 구내: 철도가 땅속으로 들어간 뒤 (2017) 생긴 길은 뺌
write(run('native:multiparttosingleparts', INPUT=run('native:geometrybyexpression', INPUT=town('road.geojson', 330), OUTPUT_GEOMETRY=1, EXPRESSION=f'if(intersects(@geometry, {YARD}), difference(@geometry, {YARD}), @geometry)', OUTPUT='memory:'), OUTPUT='memory:'), 'p_road.geojson')                         # 도로 (등급 · 다리 · 굴)
def under(F):                                             # (넓은 구내 밑은 그대로 굴) 선로 밑을 지나는 짧은 '굴' 길 (굴다리) → 앞뒤 길과 한 줄로 이어 보통 길로 바꿈 · 자리는 under.json (3 단계가 짧은 철교를 놓음)
    import numpy as np
    from qgis.core import QgsGeometry, QgsPointXY
    leg = [x.geometry() for x in QgsVectorLayer(f('p_legs.geojson'), 'l', 'ogr').getFeatures()]; rl = [x.geometry() for x in QgsVectorLayer(f('p_rail.geojson'), 'r', 'ogr').getFeatures()]; o = []; ln = lambda c: QgsGeometry.fromPolylineXY([QgsPointXY(*p) for p in c]); L1 = lambda x: (lambda g: g['coordinates'][0] if g['type'].startswith('Multi') else g['coordinates'])(x['geometry']); K_ = lambda p: (round(p[0], 1), round(p[1], 1))
    for x in list(F):
        fl = x['properties'].get('flag') or ''; c = [list(p[:2]) for p in L1(x)]
        if 'tunnel' not in fl or len(c) < 2 or ln(c).length() > 45 or not any(g.intersects(ln(c)) for g in leg) or sum(g.intersects(ln(c)) for g in rl) > 4: continue
        o.append(list(c)); F.remove(x)
        for e in (0, -1):                                 # 끝마다 가장 곧은 이웃을 하나 이음
            q = c if e == -1 else c[::-1]; d = np.subtract(q[-1], q[-2]); d = d / max(np.hypot(*d), 1e-9); w = []
            for y in F:
                r = L1(y)
                if ('bridge' in (y['properties'].get('flag') or '')) or ('tunnel' in (y['properties'].get('flag') or '')) or len(r) < 2: continue
                for g in (0, -1):
                    if K_(r[g]) == K_(q[-1]): t = [list(p[:2]) for p in (r if g == 0 else r[::-1])]; v = np.subtract(t[1], t[0]); w.append((float(d @ v) / max(np.hypot(*v), 1e-9), len(w), y, t))
            if w and max(w)[0] > .3: _, _, y, t = max(w); F.remove(y); q = q + t[1:]
            c = q if e == -1 else q[::-1]
        x['properties'] = dict(x['properties'], flag=''); x['geometry'] = {'type': 'LineString', 'coordinates': c}; F.append(x)
    json.dump(o, open(f('under.json'), 'w')); print('굴다리로 바꾼 길', len(o))
rj = json.load(open(f('p_road.geojson'))); rj['features'].append({'type': 'Feature', 'properties': {'cls': 'tertiary', 'name': '역앞길', 'flag': ''}, 'geometry': {'type': 'LineString', 'coordinates': ROADGN}}); under(rj['features']); json.dump(rj, open(f('p_road.geojson'), 'w'), ensure_ascii=False)
write(town('lane.geojson', 420), 'p_lane.geojson')                         # 농로
write(near('farm.geojson', 420), 'p_farm.geojson')                         # 논밭 구역
write(near('cover.geojson', 2600), 'p_cover.geojson')                       # 실제 숲 (위성 토지피복)
write(near('platform.geojson', 150), 'p_platform.geojson')                 # 실제 승강장
# 타일: 원점에 맞춘 격자에서 버퍼에 걸친 칸만
r = corridor.extent(); a = lambda v, o, up: o + (int((v - o) // TILE) + up) * TILE
box = (a(r.xMinimum(), E0, 0), a(r.xMaximum(), E0, 1), a(r.yMinimum(), N0, 0), a(r.yMaximum(), N0, 1))
grid = run('native:creategrid', TYPE=2, EXTENT='%f,%f,%f,%f [EPSG:5187]' % box, HSPACING=TILE, VSPACING=TILE, HOVERLAY=0, VOVERLAY=0, CRS=CRS, OUTPUT='memory:')
tiles = run('native:extractbylocation', INPUT=grid, PREDICATE=[0], INTERSECT=corridor, OUTPUT='memory:'); write(tiles, 'p_tiles.geojson')
# 높이: 웹 메르카토르 → EPSG:5187 · 8 m (꼭짓점이 타일 모서리에 오도록 반 칸 밀어 둠)
D = np.load(f('dem.npy')); m = json.load(open(f('dem.json')))
src = gdal.GetDriverByName('MEM').Create('', D.shape[1], D.shape[0], 1, gdal.GDT_Float32); sr = osr.SpatialReference(); sr.ImportFromEPSG(3857)
src.SetProjection(sr.ExportToWkt()); src.SetGeoTransform((m['x0'], m['px'], 0, m['y0'], 0, -m['px'])); src.GetRasterBand(1).WriteArray(D)
gdal.Warp(f('dem8.tif'), src, dstSRS='EPSG:5187', xRes=8, yRes=8, outputBounds=(box[0] - 4, box[2] - 4, box[1] + 4, box[3] + 4), resampleAlg='cubicspline', multithread=True)
A = gdal.Open(f('dem8.tif')).ReadAsArray(); np.save(f('dem8.npy'), A)
json.dump({'E0': E0, 'N0': N0, 'tile': TILE, 'cell': 8, 'west': box[0], 'north': box[3], 'rad': RAD}, open(f('grid.json'), 'w')); print('dem8', A.shape)
# 눈으로 확인할 QGIS 프로젝트
prj = QgsProject.instance(); prj.clear(); prj.setCrs(CRS); prj.addMapLayer(QgsRasterLayer(f('dem8.tif'), '높이 8 m'))
for n in ('p_tiles', 'p_water', 'p_bld', 'p_rail', 'p_legs', 'p_station'): prj.addMapLayer(QgsVectorLayer(f(n + '.geojson'), n, 'ogr'))
prj.write(f('yeongdong.qgz'))
if ALONE: sys.stdout.flush(); os._exit(0)
