#!/usr/bin/env python3
"""차내 안내 화면 · 광고 그림  (python3 tools/images.py [글꼴 폴더] → images/info, images/ads)
글꼴: Pretendard (SIL OFL) — npm pack pretendard@1.3.9 로 받은 폴더의 package/dist/public/static 을 인자로 줌 · 광고의 회사와 행사는 모두 지어낸 것"""
import os, sys, math
from concurrent.futures import ProcessPoolExecutor
from PIL import Image, ImageDraw, ImageFont
P = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'images'); FD = sys.argv[1] if len(sys.argv) > 1 else '.'
Q = 2                                                  # 두 배로 그려 줄임 (매끈한 가장자리)
def F(s, w='Bold'): return ImageFont.truetype(f'{FD}/Pretendard-{w}.otf', int(s * Q))
class Cv:
    def __init__(s, w, h, bg): s.i = Image.new('RGB', (w * Q, h * Q), bg); s.d = ImageDraw.Draw(s.i); s.w, s.h = w, h
    def r(s, x0, y0, x1, y1, c, rad=0, **k): s.d.rounded_rectangle([x0 * Q, y0 * Q, x1 * Q, y1 * Q], rad * Q, fill=c, **k)
    def o(s, x, y, r, c, ry=None, **k): ry = ry or r; s.d.ellipse([(x - r) * Q, (y - ry) * Q, (x + r) * Q, (y + ry) * Q], fill=c, **k)
    def p(s, pts, c): s.d.polygon([(x * Q, y * Q) for x, y in pts], fill=c)
    def l(s, pts, c, w): s.d.line([(x * Q, y * Q) for x, y in pts], fill=c, width=int(w * Q), joint='curve')
    def t(s, x, y, t, z, c, w='Bold', a='lm', maxw=None):
        while maxw and s.d.textlength(t, F(z, w)) > maxw * Q: z -= 1
        s.d.text((x * Q, y * Q), t, font=F(z, w), fill=c, anchor=a); return s.d.textlength(t, F(z, w)) / Q
    def grad(s, a, b, box=None):                       # 위 → 아래 색 번짐
        x0, y0, x1, y1 = box or (0, 0, s.w, s.h); A, B = (tuple(int(c[i:i + 2], 16) for i in (1, 3, 5)) for c in (a, b)); n = int((y1 - y0) * Q)
        for k in range(n): s.d.line([(x0 * Q, y0 * Q + k), (x1 * Q, y0 * Q + k)], fill=tuple(int(u + (v - u) * k / n) for u, v in zip(A, B)))
    def save(s, f): s.i.resize((s.w, s.h), Image.LANCZOS).save(f'{P}/{f}', quality=90, subsampling=0)
L = {'1': ('1', '#0052a4'), '2': ('2', '#00a84d'), '3': ('3', '#ef7c1c'), '5': ('5', '#996cac'), '7': ('7', '#747f00'), '9': ('9', '#a8997a'), 'K': ('경의중앙', '#5fb594'), 'C': ('경춘', '#178c72'), 'B': ('수인분당', '#e79a00'), 'D': ('동부', '#4f6d94'), 'G': ('GTX', '#9a6292'), 'S': ('신분당', '#d4003b'), 'Y': ('경강', '#0054a6'), 'E': ('에버라인', '#56972d'), 'A': ('안평', '#237a6b'), 'R': ('연결선', '#5a5f73'), 'O': ('오포지선', '#0a9a12')}
ST = [('청량리', 'Cheongnyangni', '1KCB'), ('답십리', 'Dapsimni', '5'), ('성수', 'Seongsu', '2'), ('청담사거리', 'Cheongdam-sageori', '7'), ('종합운동장', 'Sports Complex', '29'), ('수서', 'Suseo', '3BDG'), ('자곡', 'Jagok', ''), ('세곡', 'Segok', ''), ('고등', 'Godeung', ''), ('금토', 'Geumto', ''), ('삼평', 'Sampyeong', 'S'), ('판교', 'Pangyo', 'SY'), ('성남', 'Seongnam', 'GY'), ('서현', 'Seohyeon', 'B'), ('분당', 'Bundang', 'O'), ('내정', 'Naejeong', ''), ('한솔', 'Hansol', ''), ('구미', 'Gumi', ''), ('단국대', 'Dankook Univ.', ''), ('마북', 'Mabuk', ''), ('언남', 'Eonnam', ''), ('기흥', 'Giheung', 'BE'), ('보라', 'Bora', ''), ('고매', 'Gomae', ''), ('영천', 'Yeongcheon', ''), ('동탄', 'Dongtan', 'G'), ('여울', 'Yeoul', ''), ('송동', 'Songdong', ''), ('남사', 'Namsa', 'R'), ('공도', 'Gongdo', 'A')]
GR, NV, BL = '#08ed06', '#0b2a5b', '#0a4ea2'
def info(k, st, rev=0):                                       # 코레일 광역전철 객실 화면 풍: 파란 머리띠 · 큰 역 이름 · 환승 · 아래 노선 띠
    c = Cv(768, 432, '#f7f9fc'); SQ = ST[::-1] if rev else ST; NO = (lambda q: 130 - q) if rev else (lambda q: 101 + q); to, te = SQ[-1][:2]; n, e, tr = SQ[k]; arr = st == 'a'; c.grad('#1560bd', BL, (0, 0, 768, 76)); c.r(20, 18, 122, 58, GR, 20); c.t(71, 38, '경동선', 25, '#06230a', 'ExtraBold', 'mm'); w = c.t(140, 39, to, 31, '#ffffff', 'ExtraBold'); c.t(146 + w, 40, '행', 24, '#cfe0f7', 'SemiBold'); c.t(184 + w, 41, 'for ' + te, 20, '#cfe0f7', 'Medium'); c.t(748, 39, '일반  Local', 22, '#ffffff', 'Bold', 'rm')
    lab, el, col = ('이번 역', 'This stop', '#d8232a') if arr else ('다음 역', 'Next', BL); c.r(24, 98, 152, 142, col, 8); c.t(88, 120, lab, 28, '#ffffff', 'ExtraBold', 'mm'); c.t(88, 160, el, 19, col, 'SemiBold', 'mm')
    x = 178; mw = 768 - x - 24; c.t(x, 142, n, 84, '#111827', 'ExtraBold', 'lm', mw - 110); c.r(662, 98, 744, 136, '#ffffff', 19, outline=GR, width=5 * Q); c.t(703, 117, f'G{NO(k)}', 21, '#111827', 'Bold', 'mm'); c.t(x + 3, 204, e, 34, '#4b5563', 'SemiBold', 'lm', mw)
    y = 254
    if tr:
        c.t(24, y, '갈아타는 곳', 21, '#374151', 'Bold'); c.t(24, y + 23, 'Transfer', 15, '#6b7280', 'Medium'); q = 178
        for a in tr:
            nm, cl = L[a]
            if len(nm) == 1: c.o(q + 19, y + 8, 19, cl); c.t(q + 19, y + 8, nm, 25, '#ffffff', 'ExtraBold', 'mm'); q += 50
            else: ww = c.d.textlength(nm, F(21, 'Bold')) / Q + 28; c.r(q, y - 11, q + ww, y + 27, cl, 19); c.t(q + ww / 2, y + 8, nm, 21, '#ffffff', 'Bold', 'mm'); q += ww + 10
    elif arr: pass
    if arr: c.r(0 if not tr else 520, y - 18, 768, y + 34, '#e8f0fb') if not tr else None; tx = 384 if not tr else 744; c.t(tx, y + (0 if not tr else 2), '내리실 문은 왼쪽입니다', 24 if not tr else 21, BL, 'ExtraBold', 'mm' if not tr else 'rm'); c.t(tx, y + 23, 'Doors on your left', 15, '#4b5563', 'Medium', 'mm' if not tr else 'rm')
    c.r(0, 306, 768, 432, '#ffffff'); c.l([(0, 306), (768, 306)], '#d5dce6', 2); a = max(0, min(k - 2, 30 - 6)); yy = 346; X = lambda j: 84 + (j - a) * 120; pos = X(k) if arr else X(k) - 60; c.l([(0 if a else X(a), yy), (768 if a + 6 < 30 else X(a + 5), yy)], GR, 15); c.l([(0 if a else X(a), yy), (max(pos, X(a) if not a else 0), yy)], '#b9c3bd', 15)
    for j in range(a, a + 6):
        now = j == k; past = j < k; c.o(X(j), yy, 13, '#d8232a' if now else '#ffffff', outline='#8a948e' if past else '#1f2937', width=4 * Q); c.t(X(j), yy + 34, SQ[j][0], 23 if now else 20, '#d8232a' if now else '#9aa3af' if past else '#111827', 'ExtraBold' if now else 'SemiBold', 'mm', 114); c.t(X(j), yy + 58, SQ[j][1], 13, '#9aa3af' if past else '#6b7280', 'Medium', 'mm', 112)
    if not arr and k: c.p([(pos - 10, yy - 15), (pos + 14, yy), (pos - 10, yy + 15)], '#d8232a')
    c.save(f'info/{"r" if rev else "g"}{NO(k)}{st}.jpg')
# 광고: 그림 하나를 가로 띠(1200×300) · 화면(768×432) · 세로(600×840) 에 맞춰 그림
def milk(c, x, y, s): c.p([(x - 40 * s, y - 40 * s), (x + 40 * s, y - 40 * s), (x + 40 * s, y + 80 * s), (x - 40 * s, y + 80 * s)], '#ffffff'); c.p([(x - 40 * s, y - 40 * s), (x - 24 * s, y - 80 * s), (x + 24 * s, y - 80 * s), (x + 40 * s, y - 40 * s)], '#dff3df'); c.r(x - 24 * s, y - 94 * s, x + 24 * s, y - 80 * s, '#2f9e44'); c.o(x, y + 18 * s, 25 * s, '#2f9e44'); c.o(x - 9 * s, y + 13 * s, 8 * s, '#fff'); c.o(x + 11 * s, y + 24 * s, 6 * s, '#fff')
def book(c, x, y, s):
    c.o(x + 40 * s, y - 45 * s, 46 * s, '#ffe08a')
    for k, cl in enumerate(('#e8590c', '#1c7ed6', '#2b8a3e')): c.r(x - 80 * s + k * 7 * s, y + (62 - k * 26) * s, x + 70 * s - k * 9 * s, y + (86 - k * 26) * s, cl, 4 * s); c.r(x - 70 * s + k * 7 * s, y + (68 - k * 26) * s, x + 70 * s - k * 9 * s, y + (80 - k * 26) * s, '#fff8e7')
    c.o(x - 12 * s, y - 22 * s, 24 * s, '#fff'); c.o(x - 24 * s, y - 60 * s, 8 * s, '#fff', 26 * s); c.o(x - 2 * s, y - 62 * s, 8 * s, '#fff', 26 * s); c.o(x - 20 * s, y - 24 * s, 3 * s, '#222'); c.o(x - 4 * s, y - 24 * s, 3 * s, '#222')
def plane(c, x, y, s):
    for a, b, r in ((-90, 50, 34), (-50, 40, 44), (0, 54, 40), (52, 48, 34)): c.o(x + a * s, y + b * s, r * s, '#ffffff')
    c.p([(x - 70 * s, y - 14 * s), (x + 90 * s, y - 74 * s), (x + 24 * s, y + 26 * s), (x + 6 * s, y - 14 * s)], '#ff922b'); c.p([(x + 90 * s, y - 74 * s), (x + 6 * s, y - 14 * s), (x + 2 * s, y + 24 * s)], '#e8590c')
def sprout(c, x, y, s): c.o(x, y + 62 * s, 82 * s, '#ffd43b', 26 * s); c.o(x, y + 48 * s, 82 * s, '#fcc419', 26 * s); c.t(x, y + 48 * s, '1', 32 * s, '#a66a00', 'Black', 'mm'); c.l([(x, y + 32 * s), (x, y - 34 * s)], '#2b8a3e', 9 * s); c.p([(x, y - 14 * s), (x - 66 * s, y - 60 * s), (x - 20 * s, y - 64 * s)], '#51cf66'); c.p([(x, y - 32 * s), (x + 74 * s, y - 84 * s), (x + 22 * s, y - 90 * s)], '#40c057')
def pear(c, x, y, s):
    for a in range(5): q = a * 2 * math.pi / 5 - 1.57; c.o(x - 62 * s + 24 * s * math.cos(q), y - 40 * s + 24 * s * math.sin(q), 17 * s, '#ffffff')
    c.o(x - 62 * s, y - 40 * s, 11 * s, '#f06595'); c.o(x + 24 * s, y + 24 * s, 60 * s, '#e0a93b'); c.o(x + 24 * s, y - 14 * s, 42 * s, '#e0a93b'); c.l([(x + 24 * s, y - 50 * s), (x + 34 * s, y - 84 * s)], '#7a4a20', 8 * s); c.o(x + 6 * s, y + 4 * s, 11 * s, '#f3cf7a', 20 * s)
def seat(c, x, y, s): c.o(x, y - 62 * s, 25 * s, '#ffffff'); c.r(x - 28 * s, y - 32 * s, x + 24 * s, y + 46 * s, '#ffffff', 22 * s); c.o(x + 24 * s, y + 8 * s, 25 * s, '#ffffff'); c.p([(x + 24 * s, y + 20 * s), (x + 10 * s, y + 4 * s), (x + 24 * s, y - 2 * s), (x + 38 * s, y + 4 * s)], '#f06595'); c.r(x - 28 * s, y + 34 * s, x + 52 * s, y + 58 * s, '#ffffff', 12 * s); c.r(x + 32 * s, y + 38 * s, x + 54 * s, y + 90 * s, '#ffffff', 10 * s)
def ear(c, x, y, s): c.l([(x + 66 * s * math.cos(a / 20 * math.pi), y - 6 * s - 70 * s * math.sin(a / 20 * math.pi)) for a in range(21)], '#ffffff', 13 * s); [c.r(x + e * 66 * s - 20 * s, y - 12 * s, x + e * 66 * s + 20 * s, y + 62 * s, '#ffffff', 15 * s) for e in (-1, 1)]; [c.r(x + (k - 2) * 19 * s - 5 * s, y + (24 - h) * s, x + (k - 2) * 19 * s + 5 * s, y + (24 + h) * s, '#ffe066', 5 * s) for k, h in enumerate((10, 24, 34, 24, 10))]
def bowl(c, x, y, s):                                  # 유기 (놋그릇)
    c.o(x, y + 78 * s, 74 * s, '#5c3310', 12 * s); c.p([(x - 34 * s, y + 60 * s), (x + 34 * s, y + 60 * s), (x + 42 * s, y + 80 * s), (x - 42 * s, y + 80 * s)], '#b8791a'); s_ = [(x + 82 * s * math.cos(a / 24 * math.pi), y - 2 * s + 68 * s * math.sin(a / 24 * math.pi)) for a in range(25)]; c.p(s_, '#e0a526'); c.o(x, y - 2 * s, 82 * s, '#f6cf63', 20 * s); c.o(x, y, 70 * s, '#a86d14', 14 * s); c.l([(x - 58 * s, y + 24 * s), (x - 36 * s, y + 48 * s)], '#fff0b8', 7 * s)
def hanok(c, x, y, s):                                 # 기와집
    c.o(x + 52 * s, y - 56 * s, 28 * s, '#fff3bf'); c.r(x - 66 * s, y - 2 * s, x + 66 * s, y + 66 * s, '#fff8e7'); [c.r(x + a * s - 5 * s, y - 2 * s, x + a * s + 5 * s, y + 66 * s, '#8a4b1f') for a in (-62, -22, 22, 62)]; [c.r(x + a * s - 13 * s, y + 12 * s, x + a * s + 13 * s, y + 60 * s, '#e9d3a6') for a in (-42, 0, 42)]
    [c.l([(x + (a + b) * s, y + 12 * s), (x + (a + b) * s, y + 60 * s)], '#8a4b1f', 2 * s) for a in (-42, 0, 42) for b in (-5, 5)]; c.p([(x - 104 * s, y - 6 * s), (x - 84 * s, y - 22 * s), (x - 52 * s, y - 52 * s), (x + 52 * s, y - 52 * s), (x + 84 * s, y - 22 * s), (x + 104 * s, y - 6 * s), (x + 70 * s, y + 4 * s), (x - 70 * s, y + 4 * s)], '#343a40'); c.r(x - 56 * s, y - 60 * s, x + 56 * s, y - 50 * s, '#212529', 4 * s); c.r(x - 84 * s, y + 66 * s, x + 84 * s, y + 80 * s, '#ced4da', 3 * s)
def stream(c, x, y, s):                                # 냇가 산책길
    c.o(x, y + 62 * s, 96 * s, '#2f9e44', 34 * s); c.p([(x - 20 * s, y + 30 * s), (x + 16 * s, y + 30 * s), (x + 64 * s, y + 90 * s), (x - 44 * s, y + 90 * s)], '#4dabf7'); [c.l([(x + a * s, y + b * s), (x + (a + 22) * s, y + b * s)], '#e7f5ff', 4 * s) for a, b in ((-10, 48), (4, 64), (-20, 78))]
    for a, b, r in ((-58, 0, 34), (58, -6, 38), (-18, -22, 22)): c.r(x + a * s - 5 * s, y + b * s, x + a * s + 5 * s, y + (b + 52) * s, '#7a4a20'); c.o(x + a * s, y + (b - 14) * s, r * s, '#ffc9de'); c.o(x + (a - 10) * s, y + (b - 24) * s, r * .5 * s, '#ffe3ee')
def island(c, x, y, s):                                # 바닷길과 노을
    c.o(x, y - 6 * s, 46 * s, '#ffe066'); c.r(x - 100 * s, y + 6 * s, x + 100 * s, y + 88 * s, '#1971c2', 6 * s); c.p([(x - 40 * s, y + 6 * s), (x - 8 * s, y - 22 * s), (x + 22 * s, y - 14 * s), (x + 50 * s, y + 6 * s)], '#2b8a3e'); c.p([(x - 2 * s, y + 6 * s), (x + 10 * s, y + 6 * s), (x + 40 * s, y + 88 * s), (x - 44 * s, y + 88 * s)], '#f1d9a7'); [c.l([(x + a * s, y + b * s), (x + (a + 26) * s, y + b * s)], '#a5d8ff', 4 * s) for a, b in ((-86, 26), (48, 32), (-90, 56), (60, 62))]
AD = [('milk', milk, '#2f9e44', '#69db7c', '#ffffff', '오늘 짠 아침 한 잔', '초록들 우유', '목장에서 식탁까지, 하루면 충분합니다'),
      ('book', book, '#3b2f63', '#7048a8', '#ffffff', '막차가 떠나도 불은 켜 둡니다', '달토끼 문고', '밤 열두 시까지 여는 동네 책방'),
      ('plane', plane, '#1c7ed6', '#a5d8ff', '#ffffff', '이번 주말, 구름 위로', '구름여행', '짐은 가볍게, 마음은 멀리'),
      ('bank', sprout, '#fff3bf', '#ffe066', '#3b2a00', '커피 한 잔 값으로 심는 적금', '새싹저축', '하루 천 원부터 자라는 습관'),
      ('pear', pear, '#e64980', '#ffc9d9', '#ffffff', '하얀 꽃길 끝, 달콤한 가을', '공도 배꽃길 잔치', '경동선 종점 공도역에서 걸어서'),
      ('seat', seat, '#d6336c', '#f783ac', '#ffffff', '비워 두면 더 따뜻합니다', '임산부 배려석', '내일의 주인공을 위한 자리입니다'),
      ('quiet', ear, '#0b2a5b', '#1864ab', '#ffffff', '소리는 이어폰 안에서', '조용한 우리 칸', '통화는 짧게, 벨소리는 진동으로'),
      ('anseong', bowl, '#7a1f2b', '#c2410c', '#ffffff', '놋그릇에서 태어난 말, 안성맞춤', '맞춤 도시, 안성', '남사당 가락이 흐르는 곳  ·  공도역'),
      ('yongin', hanok, '#1b4965', '#5fa8d3', '#ffffff', '기와지붕 아래, 시간이 쉬어 갑니다', '옛날을 걷다, 용인', '한국민속촌이 있는 도시  ·  기흥역'),
      ('seongnam', stream, '#0b7285', '#66d9e8', '#ffffff', '퇴근길에 만나는 물소리', '탄천 따라, 성남', '걷고 달리고 쉬어 가는 냇가  ·  서현역'),
      ('hwaseong', island, '#c92a2a', '#ffa94d', '#ffffff', '하루 두 번, 바다가 길을 냅니다', '길이 열리는 바다, 화성', '제부도 바닷길이 있는 도시  ·  동탄역')]
def ad(k):
    n, art, a, b, fg, s1, s2, s3 = AD[k]
    c = Cv(1200, 300, a); c.grad(a, b); art(c, 170, 150, 1.25); c.t(350, 78, s1, 38, fg, 'SemiBold'); c.t(347, 154, s2, 82, fg, 'Black', 'lm', 800); c.t(350, 234, s3, 33, fg, 'Medium', 'lm', 800); c.save(f'ads/{n}_w.jpg')
    c = Cv(768, 432, a); c.grad(a, b); art(c, 630, 220, 1.15); c.t(44, 118, s1, 32, fg, 'SemiBold', 'lm', 470); c.t(42, 198, s2, 70, fg, 'Black', 'lm', 470); c.t(44, 282, s3, 26, fg, 'Medium', 'lm', 470); c.save(f'ads/{n}_s.jpg')
    if k in (0, 1, 4, 6, 7): c = Cv(600, 840, a); c.grad(a, b); c.t(300, 100, s1, 42, fg, 'SemiBold', 'mm', 540); c.t(300, 190, s2, 88, fg, 'Black', 'mm', 540); art(c, 300, 470, 2.1); c.t(300, 760, s3, 32, fg, 'Medium', 'mm', 540); c.save(f'ads/{n}_p.jpg')
def job(j): info(*j) if isinstance(j, tuple) else ad(j)
if __name__ == '__main__':
    [os.makedirs(f'{P}/{d}', exist_ok=True) for d in ('info', 'ads')]
    with ProcessPoolExecutor() as ex: list(ex.map(job, [(k, s, r) for k in range(30) for s in 'na' for r in (0, 1)] + list(range(len(AD)))))
