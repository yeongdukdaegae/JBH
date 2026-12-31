"""배선도 → 선로와 승강장의 좌우 자리 (m · 오른쪽 + = 하행 쪽 · 노선 번호 g 는 10 m 칸)"""
import os, json, numpy as np
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'); B = R + '/build/'
import importlib.util as iu; _s = iu.spec_from_file_location('route2', R + '/tools/2_route.py'); r2 = iu.module_from_spec(_s); _s.loader.exec_module(r2); ST = r2.S; SEA = r2.SEA
Z = np.load(B + 'route.npz'); P, H, SG, KD = Z['P'], Z['h'], Z['sg'], Z['kd']; N = len(P); D = np.gradient(P, axis=0); D /= np.linalg.norm(D, axis=1, keepdims=True); RT = np.stack([-D[:, 1], D[:, 0]], 1)      # RT = 진행 방향의 오른쪽
NM = N; MAIN = len(SG)                                  # 본선의 점 수 · 역 수 (뒤에 오포지선을 이어 붙임)
if os.path.exists(B + 'opo.npz') and not os.environ.get('MAINONLY'):
    O_ = np.load(B + 'opo.npz'); J0, C1 = int(O_['J0']), int(O_['C1']); a = O_['P']; d = np.gradient(a, axis=0); d /= np.linalg.norm(d, axis=1, keepdims=True); P = np.r_[P, a]; H = np.r_[H, O_['h']]; D = np.r_[D, d]; RT = np.r_[RT, np.stack([-d[:, 1], d[:, 0]], 1)]; KD = np.r_[KD, np.full(len(a), 'U')]; SG = np.r_[SG, O_['sg'] + NM]; ST = ST + [(n, e, 0, 0, t, 0) for n, e, t in (('분당', 'Bundang', 'G'), ('율동공원', 'Yuldong Park', 'A'), ('신현', 'Sinhyeon', 'B'), ('능평', 'Neungpyeong', 'A'), ('오포', 'Opo', 'G'))]; N = len(P)
    TW0, TW1 = NM + C1 - J0, int(SG[MAIN]) - 12         # 상하행이 따로따로 제 굴로 달리는 범위 (본선을 넘어 분당 지선역까지)
else: TW0 = TW1 = NM
OUTB = 12.6                                            # 갈라진 지선의 좌우 자리
SW = np.load(B + 'route.npz')['rad']; SW = np.r_[SW, np.load(B + 'opo.npz')['rad']] if N > NM else SW
HAN0, HAN1, HX = 816, 930, 5.5                          # 한강 밑 (성수 ~ 청담사거리): 단선 둥근 굴 둘 · 선로 자리
def han(k): return (HX - 2.1) * np.minimum(ease((k - HAN0 + 15) / 14.), ease((HAN1 + 15 - k) / 14.))
G2, G4 = 2.1, 6.3; EDGE = 1.64                         # 복선의 반 간격 · 바깥선 · 선로 가운데에서 승강장 끝까지
# 배치: 오른쪽 절반의 선로 자리 · (승강장 안, 바깥) · 완행이 서는 선로 번호 · 승강장 반 길이
HL = 70                                                # 승강장의 반 길이: 6량 (±60 m) 과 스크린도어에 맞춤 — 그 뒤로 빈 승강장을 두지 않음
HK = 200                                               # 특급 + KTX 승강장 (청량리 H · 판교 · 기흥 · 동탄 E) 의 반 길이: KTX 8 + 8 량 (±200 m) · 그 옆의 일반 · 급행 승강장은 HL 그대로
LAY = {'A': ([2.1], [(3.74, 9.8)], 0, HL), 'B': ([2.1, 13.38], [(3.74, 11.74)], 1, HL), 'C': ([5.64, 9.84, 21.12], [(-4., 4.), (11.48, 19.48)], 2, HL), 'Q': ([5.64, 9.84, 21.12], [(-4., 4.), (11.48, 19.48)], 2, HL), 'H': ([5.64, 9.84, 21.12], [(-4., 4.), (11.48, 19.48)], 2, HK),
       'D': ([2.1, 6.3], [(7.94, 14.)], 1, HL), 'E': ([2.1, 13.38, 17.58, 28.86], [(3.74, 11.74), (19.22, 27.22)], 3, HK), 'G': ([5.64], [(-4., 4.)], 0, HL), 'F': ([2.1, 6.3, 17.58], [(7.94, 15.94)], 2, HL)}
# 배선도: 가운데 승강장 = 특급 (판교 · 기흥 · 동탄은 KTX 도) · 바깥 승강장 = 안쪽 면이 급행, 바깥쪽 면이 일반
MIDL = {'C': (5.64,), 'H': (5.64,), 'Q': (5.64,), 'E': (2.1, 13.38)}; FAST = {'B': (2.1,), 'C': (9.84,), 'H': (9.84,), 'Q': (9.84,), 'E': (17.58,), 'F': (6.3,)}
EX = ('청량리', '성수', '종합운동장', '수서', '자곡', '금토', '판교', '서현', '내정', '단국대', '기흥', '고매', '동탄', '송동', '남사', '공도', '신현', '오포')      # 급행이 서는 역
def grade(i, x):                                        # l 일반 · e 급행 · t 특급 · k 특급 + KTX · m 일반 + 급행 (한 승강장)
    n, t = ST[i][0], ST[i][4]; has = lambda d: any(abs(abs(x) - v) < .05 for v in d.get(t, ())); e = n in EX and not (n == '분당')
    return ('k' if t in 'EH' else 't') if has(MIDL) else ('e' if e else 'l') if has(FAST) else 'm' if e and t not in FAST else 'l'
FIN = {t: 0 if t == 'B' else {'C': 1, 'H': 1, 'Q': 1, 'E': 2, 'F': 1}[t] for t in 'BCHQEF'}      # 급행이 지나는 선로 번호 (없는 배치는 완행과 같음)
def fin(i, t):                                          # 급행이 지나는 선로: 복선 구간의 D (대피선 역: 세곡 · 보라) 는 안쪽을 곧게 통과
    return 0 if t == 'D' and not quad(i) and not quad(i - 1) else FIN.get(t, LAY[t][2])
def door(i, fast=False): t = ST[i][4]; return 1 if (fast and t in FIN) or t in 'AD' else 0      # 좌측통행: 문이 왼쪽에서 열리면 1
SPECIAL = {('C', 0), ('H', 0), ('Q', 0), ('E', 0)}                # 특급 승강장 (넓은 스크린도어)
I0, I1 = 10, 21                                        # 복복선: 삼평 ~ 기흥
quad = lambda sec: I0 <= sec < I1                      # sec = 역 sec 과 sec + 1 사이
def feeder(i, j, sec):                                 # 역 i 의 j 번 선로가 sec 구간에서 이어지는 본선의 자리
    if i >= MAIN or i == 0 and sec < 0 or not quad(sec): return G2
    t = ST[i][4]; return G4 if (t in 'CHQ' and j >= 1) or (t == 'E' and j >= 2) or (t in 'DF' and j >= 1) else G2
KB0, KB1, KB2, KOUT = 5440, 5502, 5512, 46.          # 고속선: 송동 남쪽 600 m 에서 KTX 선로가 좌우 바깥으로 갈라져 (외줄 굴) 빠지는 자리 — 갈라짐 시작 · 다 벌어짐 · 만든 끝 · 벌어진 거리
kbr = lambda g: G2 + (KOUT - G2) * ease((np.asarray(g) - KB0) / (KB1 - KB0))
ease = lambda u: (lambda c: c * c * c * (c * (6 * c - 15) + 10))(np.clip(u, 0, 1))
def swing(a, b): return 40 + 9.5 * abs(a - b)           # 벌어지는 길이
def tracks():                                          # [(첫 번호, 자리 배열, 역, 몇 번째)] — 역의 선로 (양쪽으로 본선에 합칠 때까지) + 역 사이 본선
    T = []; reach = {}
    for i, (g, s) in enumerate(zip(SG, ST)):
        xs, pf, lo, hl = LAY[s[4]]; first, last = i in (0, MAIN), i in (MAIN - 1, len(ST) - 1); L0, L1 = (0, NM - 1) if i < MAIN else (NM, N - 1)
        for j, x in enumerate(xs):
            a = x if i == MAIN else feeder(i, j, i - 1); b = x if last else feeder(i, j, i); la, lb = (hl + 15 + swing(x, a)) / 10, (hl + 15 + swing(x, b)) / 10; g0, g1 = int(np.floor(g - la)), int(np.ceil(g + lb))
            if i == MAIN: g0 = L0
            if last: g1 = L1
            k = np.arange(g0, g1 + 1); d = (k - g) * 10.; o = np.where(d < 0, x + (a - x) * ease((-d - hl - 15) / swing(x, a)), x + (b - x) * ease((d - hl - 15) / swing(x, b)))
            if i == MAIN: o = np.where(k < SG[i], np.minimum(G4 + (OUTB - G4) * ease((k - NM) / 14.), x + (OUTB - x) * ease((SG[i] - 14 - k) / 26.)) if True else o, o)      # 서현 → 분당 (지선): 바깥으로 벌어져 넘은 뒤 섬식으로 모임
            T.append((g0, o, i, j)); reach.setdefault((i, a, 0), []).append(g0); reach.setdefault((i, b, 1), []).append(g1)
    for i in range(len(ST) - 1):                       # 역 사이 본선: 마지막으로 합친 자리에서 다음 역이 처음 갈라지는 자리까지
        if i == MAIN - 1: continue
        for x in ((G2, G4) if i < MAIN and quad(i) else (G2,)):
            ga = min(reach.get((i, x, 1), [SG[i]])); gb = max(reach.get((i + 1, x, 0), [SG[i + 1]]))
            if gb > ga: T.append((ga, x + (han(np.arange(ga, gb + 1)) if i == 2 else np.zeros(gb - ga + 1)), -1, 0))
    T.append((KB0, kbr(np.arange(KB0, KB2 + 1)), -1, 0))  # 고속선으로 가는 KTX 선로
    T.append((0, np.full(min(reach[(0, G2, 0)]) + 1, G2), -1, 0))      # 청량리 북쪽: 광운대 기지로 가는 복선
    return T
def local(fast=False):                                           # 하행 완행이 달리는 자리 (번호마다)
    o = np.full(N, G2)
    for i in range(I0, I1): o[SG[i]:SG[i + 1]] = G4
    T = {(t[2], t[3]): t for t in tracks() if t[2] >= 0}
    k = np.arange(HAN0 - 16, HAN1 + 17); o[k] += han(k)
    for i, s in enumerate(ST): g0, v = T[(i, fin(i, s[4]) if fast else LAY[s[4]][2])][:2]; o[g0:g0 + len(v)] = v
    return o
def half():                                            # 구조물 안벽의 반 너비
    w = np.full(N, 4.9)
    for g0, o, i, j in tracks(): k = np.arange(g0, g0 + len(o)); k = k[k < N]; w[k] = np.maximum(w[k], np.where((k >= KB0) & (k <= KB2) & (o[:len(k)] > G2 + 7), 0, o[:len(k)]) + 2.8)
    for g, s in zip(SG, ST): xs, pf, lo, hl = LAY[s[4]]; q = int(np.ceil(hl / 10)) + 1; a, b = max(g - q, 0), min(g + q + 1, N); w[a:b] = np.maximum(w[a:b], max(pf[-1][1] if pf[-1][1] > xs[-1] else 0, xs[-1] + 2.8))
    m = w.copy(); m[1:] = np.maximum(m[1:], w[:-1]); m[:-1] = np.maximum(m[:-1], w[1:])
    if N > NM: k = np.arange(J0 - 1, C1); m[k] = np.maximum(m[k], G4 + (OUTB - G4) * ease((k - J0) / 14.) + 2.9)      # 지선이 갈라지는 곳은 본선 굴이 함께 넓어짐
    return m
if __name__ == '__main__':
    T = tracks(); print('선로 가닥', len(T) * 2, '길이 km', round(sum(len(t[1]) for t in T) * .02, 1)); o = local(); print('완행 옆걸음 최대 각도', np.abs(np.diff(o)).max().round(2), 'm/10m'); print('너비', half().min(), half().max())
