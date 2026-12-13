# (0.10.1) 함수 값 (func(형식) 형식 · 이름 있는 func 만 · 바깥 변수를 잡지 않음) — 웹 시험과 같은 main.jb · 같은 줄 · 실행 전 검사 오류도 같은 글
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
$bad = 0
dist\bin\jdh.exe new project FnGame; if ($LASTEXITCODE) { exit 1 }
New-Item -ItemType Directory -Force FnGame\lib | Out-Null
Copy-Item tests\fixtures\funcs-lib.jbl FnGame\lib\fx.jbl -Force
Copy-Item tests\fixtures\funcs-main.jb FnGame\main.jb -Force
$fo = cmd /c "dist\bin\jdh.exe run FnGame < NUL 2>&1"; $fo
$want = @(
    'fn call=6 twice=81', 'fn pick=25 eq=1 0',
    'fn show=<func sq(float) float> lib=<func half(float) float>',
    'fn map=[2, 4, 6] half=[2] calls=1',
    'fn click b hits=1', 'fn click c hits=2', 'fn click d hits=3',
    'fn waited x', 'fn done hits=3')
foreach ($e in $want) { if ($fo -notcontains $e) { Write-Host "✖ 없음 (함수 값): $e"; $bad++ } }
# 실행 전 검사 (오류 글은 웹 판과 같음)
$hd = "Use jawbreaker call jaw;`r`nUse Store call db;`r`nfunc float dbl(float x){ return(x * 2); } func noop(string w){ } func hang(string w){ jaw.wait(10); }`r`n"
$cases = @(
    @('run{ var func(float) float call f; }', "함수 형식 변수 'f' 은(는) 선언할 때 함수를 넣습니다"),
    @('run{ var func(int) int call f = dbl; }', "func(float) float 값을 func(int) int 변수 'f' 에 넣을 수 없습니다"),
    @('run{ var func(float) float call dbl = dbl; }', "함수 형식 변수 'dbl' 은(는) 함수 'dbl'"),
    @('run{ var compound call c = [dbl]; }', '함수 값은 리스트 · compound 에 넣을 수 없습니다'),
    @('run{ var string call s = toJson(dbl); }', "함수 값은 'toJson' 에 넣을 수 없습니다"),
    @('run{ db.set("a", "k", dbl); }', "함수 값은 'set' 에 넣을 수 없습니다"),
    @('run{ var func(string) call h = noop; var int call n = h("x"); }', "'h' 은(는) 값을 돌려주지 않는 함수 (func(string))"),
    @('Type B{ var func(string) call on = noop; } run{ var B call b; b.on("x"); }', "함수 필드 'b.on' 은(는) 먼저 변수에 받아서 부릅니다"),
    @('Type B{ var func(string) call on; } run{ }', "함수 형식 필드 'on' 에는 기본값 (함수 이름) 이 필요합니다"),
    @('run{ var func(float) float call f = dbl; jaw.log(f(1, 2)); }', "'f' (func(float) float) 은(는) 값 1개가 필요합니다 (받은 값: 2개)"),
    @('run{ var data call d = dbl; }', '함수 값은 data 에 넣을 수 없습니다'),
    @('var public func(string) call p; run{ }', '함수 형식은 public 변수로 쓸 수 없습니다'),
    @('run{ var func(int x) call g = noop; }', '함수 형식에는 매개변수 이름을 쓰지 않습니다'),
    @('run{ var func(float) float call f = dbl; jaw.log(f == noop); }', 'func(float) float 와 func(string) 는 비교할 수 없습니다'),
    @('func int w2(){ var func(string) call h = hang; h("x"); return(1); } run{ var int call n = w2(); }', '값을 돌려주는 함수 안에서는 기다리는 명령'))
foreach ($c in $cases) {
    [IO.File]::WriteAllText("$PWD\FnGame\main.jb", $hd + $c[0] + "`r`n")
    $eo = cmd /c "dist\bin\jdh.exe run FnGame < NUL 2>&1"
    if (-not ($eo | Where-Object { "$_".Contains('main.jb:') -and "$_".Contains($c[1]) })) { Write-Host "✖ 함수 값 오류가 다름: $($c[0]) → $eo"; $bad++ }
}
if ($bad) { exit 1 }
exit 0
