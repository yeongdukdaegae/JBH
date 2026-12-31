#!/usr/bin/env python3
"""opx.setLaser 가 따라간 빛의 길을 잼 — python3 tests/laser.py <실행기> <프로젝트 폴더>"""
import math, os, re, subprocess, sys
exe, proj = os.path.abspath(sys.argv[1]), sys.argv[2]
env = dict(os.environ, JDH_LASERLOG='1', SDL_AUDIODRIVER='dummy')
p = subprocess.Popen([exe, '.'], cwd=proj, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
try: out = p.communicate(timeout=6)[0].decode('utf-8', 'replace')
except subprocess.TimeoutExpired: p.kill(); out = p.communicate()[0].decode('utf-8', 'replace')
bad = 0
def chk(name, ok, info=''):
    global bad; bad += not ok; print('✔' if ok else '✖', name, info)
def frame(before):
    part = out.split(before)[0]; rows = [l for l in part.splitlines() if l.startswith('[laser]')]; segs = []
    for s in (rows[-1].split(' | ')[1:] if rows else []):
        m = re.match(r'(\S+) (\S+) (\S+) > (\S+) (\S+) (\S+) c (\S+) (\S+) (\S+)(.*)', s); v = [float(x) for x in m.groups()[:9]]; segs.append((v[:3], v[3:6], v[6:9], m.group(10)))
    return segs
def ang(s): return math.degrees(math.atan2(s[1][1] - s[0][1], s[1][0] - s[0][0]))
A = frame('laser one')
chk('빛줄기가 있음', len(A) > 5, len(A))
if A:
    chk('겨눈 대로 나아감', abs(ang(A[0]) - 45) < 0.1 and abs(A[0][1][0] + 0.5) < 0.01, A[0][:2])
    inn = [s for s in A if 'in' in s[3] and abs(s[0][0] + 0.5) < 0.01 and s[1][0] > 0.4]; a = sorted(ang(s) for s in inn)
    chk('유리 안에서 꺾임 (스넬)', a and a[0] <= math.degrees(math.asin(math.sin(math.radians(45)) / 1.5)) <= a[-1], a and (a[0], a[-1]))
    chk('색마다 다르게 꺾임', a and 0.5 < a[-1] - a[0] < 4)
    outp = [s for s in A if 'in' not in s[3] and abs(s[0][0] - 0.5) < 0.01 and s[1][0] > 1]
    chk('나란한 판을 나오면 처음 방향', outp and all(abs(ang(s) - 45) < 0.6 for s in outp), [round(ang(s), 2) for s in outp][:4])
    chk('상자에서 멈춤', outp and all(abs(s[1][0] - 4) < 0.02 and 'end' in s[3] for s in outp))
    tot = [sum(s[2][c] for s in outp) for c in range(3)]
    chk('색을 모으면 다시 흰색 · 세기는 늘지 않음', max(tot) <= 1.0 and min(tot) > 0.8 and max(tot) - min(tot) < 0.05, [round(x, 3) for x in tot])
B = out.split('laser one')[-1]; rows = [l for l in B.split('laser two')[0].splitlines() if l.startswith('[laser]')]
chk('굴절을 끄면 곧게', rows and rows[-1].count(' | ') <= 3, rows and rows[-1][:160])
chk('없는 이름은 오류', "레이저 'b' 이(가) 없습니다" in out)
chk('끝까지 실행', 'laser ok' in out)
# 부채꼴 · 원뿔 (둘째 폴더가 있으면)
if len(sys.argv) > 3:
    p = subprocess.Popen([exe, '.'], cwd=sys.argv[3], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    try: out = p.communicate(timeout=6)[0].decode('utf-8', 'replace')
    except subprocess.TimeoutExpired: p.kill(); out = p.communicate()[0].decode('utf-8', 'replace')
    def spread(name, ax):   # 바닥에 닿은 자리들이 벌어진 각 (도) — 로그에는 조각의 한쪽 가장자리만 있어 다른 쪽 끝은 조각 하나만큼 작음
        v = [math.degrees(math.atan2(s[1][ax], s[0][1] - s[1][1])) for s in frame(name)]; return (min(v), max(v)) if v else (0, 0)
    a, b = spread('fan one', 0), spread('fan one', 2); chk('가로 부채꼴 60 도', abs(a[0] + 30) < .5 and 27.5 < a[1] < 30.1 and max(map(abs, b)) < .1, (a, b))
    a, b = spread('fan two', 2), spread('fan two', 0); chk('세로 부채꼴 40 도', abs(a[0] + 20) < .5 and 18 < a[1] < 20.1 and max(map(abs, b)) < .1, (a, b))
    a, b = spread('fan three', 0), spread('fan three', 2); chk('원뿔은 두 쪽 모두 퍼짐', all(-15.1 < x[0] < -5 and 5 < x[1] < 15.1 for x in (a, b)), (a, b))
    chk('틀린 각도는 오류', '0 ~ 120' in out)
sys.exit(1 if bad else 0)
