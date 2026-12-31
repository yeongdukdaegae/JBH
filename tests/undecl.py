# 선언한 변수를 없다고 하지 않는지 · 못 쓰는 변수는 까닭을 알리는지 — python3 tests/undecl.py <jawbreaker> <빈 폴더>
import os, shutil, subprocess, sys
J, D = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
U = 'Use jawbreaker call jaw;\n'
MON = 'Type Mon{ var int call hp = 3; }\n'
bad = 0
def go(name, files, want, not_=None, src=None):
    global bad
    p = os.path.join(D, 'undecl'); shutil.rmtree(p, ignore_errors=True); os.makedirs(p)
    files = {'project.jbs': 'jbs 1\nname = t\nmain = main.jb\n', **files}
    for k, v in files.items():
        f = os.path.join(p, k); os.makedirs(os.path.dirname(f), exist_ok=True)
        open(f, 'w', encoding='utf-8', newline='').write(v)
    env = {**os.environ, 'SDL_VIDEODRIVER': 'dummy', 'SDL_AUDIODRIVER': 'dummy'}
    if src: env['JB_CHECK_SRC'] = src
    r = subprocess.run([J, '--no-box', '--check', '.'], cwd=p, capture_output=True, env=env, timeout=30)
    o = (r.stdout + r.stderr).decode('utf-8', 'replace').strip()
    ok = (r.returncode == 0 and '✖' not in o) if want is None else want in o
    print('✔' if ok else '✖', name, '' if ok else '| ' + o[:300]); bad += not ok
# 쓸 수 있는 것
go('불러오지 않은 파일의 public', {'main.jb': U + 'run{ g = 1; }', 'sub.jb': U + 'var public int call g;\nrun{ }'}, None)
go('불러오지 않은 파일의 public 타입', {'main.jb': U + MON + 'run{ g.hp = 1; }', 'sub.jb': U + 'var public Mon call g;\nrun{ }'}, None)
# 까닭
go('블록 밖', {'main.jb': U + 'run{\nif [1 == 1]{\nvar int call q = 5;\n}\nprint(q);\n}'}, "✖ main.jb:6  변수 'q' 은(는) 4번째 줄의 { } 안에서")
go('블록 밖에서 대입', {'main.jb': U + 'run{\nif [1 == 1]{\nvar int call q = 5;\n}\nq = 1;\n}'}, "✖ main.jb:6  변수 'q' 은(는) 4번째 줄의 { } 안에서")
go('다른 run', {'main.jb': U + 'run{ var int call q = 5; }\nrun{ print(q); }'}, "✖ main.jb:3  변수 'q' 은(는) 2번째 줄의 다른 run{ }")
go('더 아래', {'main.jb': U + 'func f(){ print(q); }\nvar int call q = 5;\nrun{ f(); }'}, "✖ main.jb:2  변수 'q' 은(는) 더 아래인 3번째 줄")
go('다른 파일', {'main.jb': U + 'run{ jaw.setup("sub.jb"); print(q); }', 'sub.jb': U + 'var int call q = 5;\nrun{ }'}, "✖ main.jb:2  변수 'q' 은(는) 다른 파일 sub.jb 의 2번째 줄")
go('선언이 있는 파일에 오류', {'main.jb': U + 'run{ g = 1; }', 'sub.jb': U + 'var public int call g;\nrun{ x( }'}, '✖ sub.jb:3')
go('정말 없는 것', {'main.jb': U + 'run{ print(g); }'}, "변수 'g' 이(가) 선언되지 않았습니다")
# Dev.: 저장하지 않은 다른 탭에 적은 선언
M, B0, B1 = U + 'run{ print(1); }', U + 'run{ }', U + 'var public int call g;\nrun{ }'
T = {'main.jb': M, 'sub.jb': B0, 'build/jdh/a.jb': U + 'run{ g = 1; }', 'build/jdh/b.jb': B1}
go('탭 하나만 보냄', T, "✖ main.jb:2  변수 'g'", src='main.jb|build/jdh/a.jb')
go('저장하지 않은 다른 탭도', T, None, src='main.jb|build/jdh/a.jb|sub.jb|build/jdh/b.jb')
sys.exit(1 if bad else 0)
