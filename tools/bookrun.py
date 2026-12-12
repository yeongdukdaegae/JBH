#!/usr/bin/env python3
# 책 예제를 진짜 실행기로 돌려 결과를 남김 — python3 tools/bookrun.py [이름 …]
#   예제 = docs/book/examples/<이름>/ (project.jbs · main.jb)
#   결과 = docs/book/out/<이름>.txt (콘솔 · err-* 는 검사 결과) · docs/book/img/<이름>.png (shot.txt 가 있으면 화면)
#   shot.txt: keys=ms:키:d|u,… · at=ms · size=WxH  (화면 찍기는 xvfb-run 이 필요)
#   실행기 = 환경 변수 JAW_RUNNER · 없으면 build/run/jawbreaker
#     리눅스에서 만들기: gcc -O2 -w -Iruntime/vendor -I/usr/include/SDL2 -D_REENTRANT -o build/run/jawbreaker \
#                       $(ls runtime/src/*.c | grep -v /wasm) -lSDL2 -lm -lpthread -ldl
import os, sys, subprocess, shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EX = os.path.join(ROOT, 'docs', 'book', 'examples')
OUT = os.path.join(ROOT, 'docs', 'book', 'out')
IMG = os.path.join(ROOT, 'docs', 'book', 'img')
RUNNER = os.environ.get('JAW_RUNNER') or os.path.join(ROOT, 'build', 'run', 'jawbreaker')

def main():
    if not os.path.exists(RUNNER): sys.exit('✖ 실행기가 없습니다: %s (이 파일 머리의 만들기 방법 참고)' % RUNNER)
    os.makedirs(OUT, exist_ok=True); os.makedirs(IMG, exist_ok=True)
    names = sys.argv[1:] or sorted(d for d in os.listdir(EX) if os.path.isfile(os.path.join(EX, d, 'project.jbs')))
    for n in names:
        d = os.path.join(EX, n)
        shot = os.path.join(d, 'shot.txt')
        if os.path.exists(shot):
            cfg = dict(l.strip().split('=', 1) for l in open(shot, encoding='utf-8') if '=' in l)
            png = os.path.join(IMG, n + '.png')
            cmd = ['xvfb-run', '-a', '-s', '-screen 0 1280x720x24', RUNNER, '--no-box', '--mute', '--size', cfg.get('size', '960x540'),
                   '--shot', png, '--shot-at', cfg.get('at', '1000')] + (['--keys', cfg['keys']] if cfg.get('keys') else []) + ['.']
            r = subprocess.run(cmd, cwd=d, capture_output=True, text=True, timeout=120)
            print('%-14s 화면 %s' % (n, '✔' if os.path.exists(png) else '✖ ' + r.stderr[-200:]))
            continue
        cmd = [RUNNER, '--no-box', '--mute'] + (['--check'] if n.startswith('err-') else []) + ['.']
        r = subprocess.run(cmd, cwd=d, capture_output=True, text=True, timeout=60)
        text = (r.stdout + r.stderr).rstrip('\n')
        with open(os.path.join(OUT, n + '.txt'), 'w', encoding='utf-8') as f: f.write(text + '\n')
        print('%-14s 콘솔 %d 줄 (종료 %d)' % (n, text.count('\n') + 1, r.returncode))
        shutil.rmtree(os.path.join(d, 'save'), ignore_errors=True)   # 예제가 만든 저장 파일은 남기지 않음

if __name__ == '__main__':
    main()
