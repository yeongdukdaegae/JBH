#!/usr/bin/env python3
"""opx.setIndirect 가 벽의 색을 흰 바닥 · 뒷벽에 물들이는지 화면에서 잼 — python3 tests/indirect.py <실행기> <프로젝트 폴더>"""
import os, struct, subprocess, sys
exe, proj = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
src = open(proj + '/main.jb', encoding='utf-8').read()
bad = 0
def chk(name, ok, info=''):
    global bad; bad += not ok; print('✔' if ok else '✖', name, info)
def shot(name, s, gl):
    if gl: s = s.replace('// GL', 'glm.setGL();').replace('Use optix call opx;', 'Use optix call opx;\nUse GLManager call glm;')
    open(proj + '/main.jb', 'w', encoding='utf-8').write(s)
    p = os.path.join(proj, name + '.bmp')
    if os.path.exists(p): os.remove(p)
    r = subprocess.run([exe, '--shot', p, '--shot-at', '3500', '.'], cwd=proj, env=dict(os.environ, SDL_AUDIODRIVER='dummy'), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90)
    return bmp(p), r.stdout.decode('utf-8', 'replace')
def bmp(p):   # → (너비, 높이, 화소 바이트, 줄 바이트, 뒤집힘, 화소당 바이트)
    d = open(p, 'rb').read(); o, _, w, h = struct.unpack_from('<IIii', d, 10); n = struct.unpack_from('<H', d, 28)[0] // 8
    return w, abs(h), d[o:], (w * n + 3) // 4 * 4, h > 0, n
def mean(im, x, y):   # 화면 비율 자리 둘레의 평균 색
    W, H, d, st, up, n = im; t = [0, 0, 0]
    for j in range(int(y * H) - 6, int(y * H) + 6):
        for i in range(int(x * W) - 8, int(x * W) + 8):
            o = (H - 1 - j if up else j) * st + i * n
            for c in range(3): t[c] += d[o + 2 - c]
    return [v / 192 for v in t]
try:
    for gl in ([0, 1] if '--gl' in sys.argv else [0]):
        t = 'GL ' if gl else '기본 '
        on, log = shot('on%d' % gl, src, gl); off, _ = shot('off%d' % gl, src.replace('setIndirect(1)', 'setIndirect(0)'), gl)
        none, _ = shot('none%d' % gl, src.replace('    opx.setIndirect(1);\n', ''), gl)
        chk(t + '끝까지 실행', 'gi ok' in log and 'gi err' in log, log[-200:] if 'gi ok' not in log else '')
        chk(t + '0 = 부르지 않은 것과 같음', off[2] == none[2])
        L, R, l0, r0 = mean(on, .36, .55), mean(on, .64, .55), mean(off, .36, .55), mean(off, .64, .55)   # 뒷벽의 왼쪽 · 오른쪽
        chk(t + '붉은 벽 쪽이 붉게', L[0] / L[1] > 1.05 and L[0] / L[1] > l0[0] / l0[1] + .04, [round(v) for v in L])
        chk(t + '초록 벽 쪽이 초록으로', R[1] / R[0] > 1.03 and R[1] / R[0] > r0[1] / r0[0] + .02, [round(v) for v in R])
        dk = src.replace('[0, 4.05, 1.4], [6, 0.1, 3.2]', '[0, 4.05, 0], [6, 0.1, 6]')   # 천장을 막음: 앞으로 드는 하늘빛만
        a, _ = shot('sky1%d' % gl, dk, gl); b, _ = shot('sky0%d' % gl, dk.replace('setIndirect(1)', 'setIndirect(0)'), gl); a, b = sum(mean(a, .5, .4)), sum(mean(b, .5, .4))
        chk(t + '천장을 막으면 안쪽이 어두워짐', a < b * .95, (round(b), round(a)))
finally: open(proj + '/main.jb', 'w', encoding='utf-8').write(src)
sys.exit(1 if bad else 0)
