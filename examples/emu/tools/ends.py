#!/usr/bin/env python3
"""차 끝 벽의 딱지 그림  (python3 tools/ends.py <글꼴 폴더: Pretendard otf>)  images/end_*.jpg"""
import sys, os; from PIL import Image, ImageDraw, ImageFont
P = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'images'); D = sys.argv[1]; F = lambda s, w='Bold': ImageFont.truetype(f'{D}/Pretendard-{w}.otf', s)
def card(n, w, h, bg, rows):
    i = Image.new('RGB', (w, h), bg); d = ImageDraw.Draw(i); [d.text((x, y), t, font=F(s, k), fill=c, anchor='mm') for t, x, y, s, k, c in rows]; return i, d, lambda: i.save(f'{P}/end_{n}.jpg', quality=92)
i, d, s = card('ext', 440, 220, '#c4201c', [('소화기', 220, 82, 96, 'ExtraBold', '#ffffff'), ('Fire Extinguisher', 220, 170, 42, 'SemiBold', '#ffffff')]); s()
i, d, s = card('sos', 440, 660, '#f4f4f0', [('비상 통화 장치', 220, 60, 56, 'ExtraBold', '#ffffff'), ('Emergency Call', 220, 150, 40, 'SemiBold', '#20242a'), ('단추를 누르고', 220, 560, 40, 'Bold', '#20242a'), ('승무원과 통화하세요', 220, 612, 40, 'Bold', '#20242a')]); d.rectangle((0, 0, 440, 112), fill='#c4201c'); d.text((220, 56), '비상 통화 장치', font=F(56, 'ExtraBold'), fill='#ffffff', anchor='mm'); [d.line((120, y, 320, y), fill='#3a3f44', width=9) for y in range(210, 330, 22)]; d.ellipse((160, 370, 280, 490), fill='#c4201c', outline='#7a1210', width=8); s()
i, d, s = card('pri', 900, 300, '#a8506e', [('교통약자석', 450, 96, 108, 'ExtraBold', '#ffffff'), ('노약자 · 장애인 · 임산부 · 어린이와 함께 앉는 자리', 450, 190, 38, 'SemiBold', '#ffffff'), ('Priority Seats', 450, 248, 40, 'SemiBold', '#ffe3ec')]); s()
i, d, s = card('car', 800, 200, '#2a2e33', [('다음 칸  Next Car', 400, 100, 84, 'Bold', '#f2f2ea')]); s()
