"""지상 구간 (송동 남쪽 갱문 ~ 공도): 굴 · 다리 · 땅 가르기   kind: 0 땅 · 1 고가 · 2 지하 구조물 · 3 산악 굴"""
from layout import *; import scipy.ndimage as nd; dem = r2.dem
def runs(m): e = np.diff(np.r_[0, m.astype(int), 0]); return list(zip(np.nonzero(e == 1)[0], np.nonzero(e == -1)[0]))
def kinds():
    e = dem(P) + SEA; e[NM:] = H[NM:] + 30; q = e - H; k = np.zeros(N, int); g0 = int(np.nonzero(KD[:NM] == 'U')[0][-1]) + 1; c = np.nonzero(q[g0:g0 + 200] > 12)[0]; g0 += int(c[-1]) + 1 if len(c) else 0; k[:g0] = 2; k[NM:] = 2;      # 지상 표시 바로 뒤에도 땅이 두꺼우면 지하로 이음
    s = (np.arange(N) >= g0) & (np.arange(N) < NM)
    near = np.zeros(N, bool); [near.__setitem__(np.s_[g - 16:g + 17], True) for g in SG[MAIN - 2:MAIN]]
    t = (q > 12) & s & ~near; t = nd.binary_closing(np.r_[t], np.ones(25)) & s & ~near
    for a, b in runs(t):
        if b - a < 9: t[a:b] = False
    v = (q < -5.5) & s & ~near; v = nd.binary_closing(v, np.ones(9)) & ~t & ~near
    for a, b in runs(v): 
        if b - a < 4: v[a:b] = False
    if N > 7430: v[7364:7378] = v[7414:7424] = True             # 용머리길 · 덕봉서원로: 길이 밑으로 지나가게 고가를 이음
    v = nd.binary_dilation(v, np.ones(3)) & ~t & ~near & s; k[t] = 3; k[v] = 1; k[g0 - 1:g0 + 1] = [2, 0]; return k, q, g0
if __name__ == '__main__':
    k, q, g0 = kinds(); e = np.nonzero(np.diff(k))[0] + 1; print('갱문', g0, [(int(a), int(k[a]), round(float(q[a:b].mean()), 1), round(float(np.abs(q[a:b]).max()), 1)) for a, b in zip(np.r_[g0, e[e > g0]], np.r_[e[e > g0], N])])
