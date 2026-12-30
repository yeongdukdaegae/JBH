#!/usr/bin/env python3
"""runtime/src/quatro_2pi.h — 2/π 의 이진 자리 (quatro 의 sin · cos · tan 각도 줄이기 · Payne–Hanek)

quatro 는 2^262144 까지 담으므로 x · (2/π) 의 소수 부분을 정확히 구하려면 2/π 가 약 26만 3천 비트 필요합니다.
Q2PI[0] 의 맨 위 비트 = 2/π 의 2^-1 자리. 다시 만들기: python3 tools/genq2pi.py  (mpmath 필요)
"""
import mpmath, os
NW = 8250                                  # 32 비트 × 8250 = 264000 비트
mpmath.mp.prec = NW * 32 + 64
v = int(mpmath.floor(mpmath.ldexp(2 / mpmath.pi, NW * 32)))
words = [(v >> (32 * (NW - 1 - i))) & 0xffffffff for i in range(NW)]
p = os.path.join(os.path.dirname(__file__), '..', 'runtime', 'src', 'quatro_2pi.h')
with open(p, 'w', newline='\n') as f:
    f.write('/* quatro_2pi.h — 2/π 의 이진 자리 %d 비트 (tools/genq2pi.py 가 만듦 · 손으로 고치지 마세요) */\n' % (NW * 32))
    f.write('#define Q2PI_N %d\nstatic const uint32_t Q2PI[Q2PI_N] = {\n' % NW)
    for i in range(0, NW, 8): f.write(','.join('0x%08x' % w for w in words[i:i + 8]) + ',\n')
    f.write('};\n')
