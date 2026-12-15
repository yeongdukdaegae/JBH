# (0.10.1) 함수 값 2 · 3단계 — 메서드 값 (오브젝트id.함수) · 익명 함수 (바깥 변수를 잡지 않음) · zer.handle 검사 — 웹 시험과 같은 main.jb · 같은 줄 · 같은 오류 글
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
$bad = 0
dist\bin\jdh.exe new project Fn2Game; if ($LASTEXITCODE) { exit 1 }
New-Item -ItemType Directory -Force Fn2Game\lib | Out-Null
Copy-Item tests\fixtures\funcs-lib.jbl Fn2Game\lib\fx.jbl -Force
Copy-Item tests\fixtures\oop-hero.jb Fn2Game\oop-hero.jb -Force
Copy-Item tests\fixtures\funcs2-main.jb Fn2Game\main.jb -Force
$fo = cmd /c "dist\bin\jdh.exe run Fn2Game < NUL 2>&1"; $fo
$want = @(
    'fn2 heal hp=107 show=<func oopHero.iceTea(int)> eq=1',
    'fn2 lambda=6 apply=11 show=<func(float) float>',
    'fn2 map=[11, 14]',
    'fn2 say a base=11',
    'fn2 say b base=12',
    'fn2 say c base=13',
    'fn2 done base=13')
foreach ($e in $want) { if ($fo -notcontains $e) { Write-Host "✖ 없음 (함수 값 2 · 3단계): $e"; $bad++ } }
# 실행 전 검사 (오류 글은 웹 판과 같음)
function Case($hd, $body, $msg) {
    [IO.File]::WriteAllText("$PWD\Fn2Game\main.jb", $hd + $body + "`r`n")
    $eo = cmd /c "dist\bin\jdh.exe run Fn2Game < NUL 2>&1"
    if (-not ($eo | Where-Object { "$_".Contains('main.jb:') -and "$_".Contains($msg) })) { Write-Host "✖ 오류가 다름: $body → $eo"; $script:bad++ }
}
$hd = "Use jawbreaker call jaw;`r`nUse Store call db;`r`nfunc float dbl(float x){ return(x * 2); } func noop(string w){ }`r`n"
Case $hd 'run{ var int call k = 1; var func() call f = func() { k = 2; }; }' '바깥 변수 ''k'' 는 이 익명 함수에 값으로 복사되어 읽기만 합니다'   # (0.10.2) 클로저: 값으로 붙잡은 것은 읽기만
Case $hd 'func int outer(int n){ var func() call f = func() ref(q) { }; return(1); } run{ }' 'ref(q): 바깥 (run · 함수) 에 그런 변수가 없습니다'
Case $hd 'run{ var func(int) int call f = func(float x) float { return(x); }; }' 'func(float) float 값을 func(int) int 변수 ''f'' 에 넣을 수 없습니다'
Case $hd 'run{ var func() call f = func(){ return(1); }; }' '이 익명 함수는 값을 돌려주지 않습니다'
Case $hd 'run{ var func() int call f = func() int { return("s"); }; }' 'string 값을 돌려줄 수 없습니다 (익명 함수 은(는) int 를 돌려줌)'
Case $hd 'Type B{ var func(string) call on = func(string w){ }; } run{ }' '타입 필드의 기본값에는 숫자 · 글자 · bit · [ ] · 계산 · 다른 타입 만들기 · 함수 이름 (함수 형식 필드) 만'
Case $hd 'run{ var compound call c = [func(int x){ }]; }' '함수 값은 리스트 · compound 에 넣을 수 없습니다'
Case $hd 'run{ var func(int) call f = func(Q x){ }; }' '타입 ''Q'' 이(가) 없습니다 (Type Q{ … } 로 만듭니다)'
Case $hd 'run{ var func(int, int) call f = func(int x, int x){ }; }' '매개변수 ''x'' 이(가) 중복되었습니다'
Case $hd 'run{ var func() call f = nobody.zzz; }' '''nobody'' 은(는) 라이브러리 별칭이 아닙니다 (파일 위쪽에 ''Use 라이브러리id call nobody'' 이 필요합니다'
Case $hd 'run{ var func(string) call f = oopHero.iceTea; }' 'func(int) 값을 func(string) 변수 ''f'' 에 넣을 수 없습니다'
Case $hd 'run{ var func() call f = func(){ var int call a = 1; var func() call g = func() { a = 3; }; }; }' '바깥 변수 ''a'' 는 이 익명 함수에 값으로 복사되어 읽기만 합니다'
$hz = "Use jawbreaker call jaw;`r`nUse Zerver call zer;`r`nfunc int bad(int x){ return(x); }`r`nfunc ok(compound m){ }`r`n"
Case $hz 'run{ zer.connect("c", "ws://127.0.0.1:1"); zer.handle("c", "a", bad); }' 'zer.handle 의 3번째 값은 func(compound) 또는 func(compound) string 함수입니다 (받은 값: func(int) int)'
Case $hz 'run{ zer.connect("c", "ws://127.0.0.1:1"); zer.handle("c", "a", "ok"); }' '(받은 값: string)'
Case $hz 'run{ zer.connect("c", "ws://127.0.0.1:1"); zer.handle("c", "a", func(compound m) int { return(1); }); }' '(받은 값: func(compound) int)'
Case $hz 'run{ zer.connect("c", "ws://127.0.0.1:1"); var list call k = []; zer.handle("c", k, ok); }' 'zer.handle 의 키가 비었습니다'
if ($bad) { exit 1 }
exit 0
