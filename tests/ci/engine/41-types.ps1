# (0.10.1) 사용자 정의 타입 (Type 이름{ … }) — 웹 시험과 같은 main.jb · 같은 줄 · 실행 전 검사 오류도 같은 글
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
$bad = 0
dist\bin\jdh.exe new project TypeGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\types-main.jb TypeGame\main.jb -Force
$to = cmd /c "dist\bin\jdh.exe run TypeGame < NUL 2>&1"; $to
$want = @(
    'ty dflt=Monster{name: "slime", hp: 30, pos: Vec{x: 1.5, y: 2}, tags: ["a", "b"], box: [1, 2]}',
    'ty set=Monster{name: "orc", hp: 80, pos: Vec{x: 10, y: 2}, tags: ["a", "boss"], box: [1, 7]}',
    'ty copy=80 65', 'ty dist=8.5', 'ty eq=1 0', 'ty item=b 10 list=orc',
    'ty json={"name":"orc","hp":80,"pos":{"x":10,"y":2},"tags":["a","boss"],"box":[1,7]}',
    'ty from=Monster{name: "bat", hp: 5, pos: Vec{x: 3, y: 4}, tags: ["a", "b"], box: [1, 2]}',
    'ty data=1', 'ty pub=dragon 999 Vec{x: 1.5, y: 5}', 'ty store=1 slime')
foreach ($e in $want) { if ($to -notcontains $e) { Write-Host "✖ 없음 (타입): $e"; $bad++ } }
# 실행 전 검사 (오류 글은 웹 판과 같음)
$hd = "Use jawbreaker call jaw;`r`nType V{ var int call x; var string call s = `"q`"; }`r`n"
$cases = @(
    @('run{ var V call a; a.y = 1; }', "타입 V 에는 필드 'y' 이(가) 없습니다"),
    @('run{ var V call a; a.x = "s"; }', "string 값을 int 필드 'x' 에 넣을 수 없습니다"),
    @('run{ var compound call c = [V()]; jaw.log(c[1].x); }', '리스트 · compound 항목의 타입은 실행해야 알 수 있습니다'),
    @('Type W{ var W call w; }', "타입 'W' 이(가) 자기 자신을 필드로 가집니다"),
    @('func V(){ }', "함수 'V' 은(는) 타입 이름과 같습니다"),
    @('run{ var V call a = V(1, "s", 3); }', '타입 V 의 필드는 2개입니다 (받은 값: 3개)'),
    @('run{ var list call l = [V()]; }', '리스트 항목에는 숫자나 문자열만'),
    @('run{ var V call a = V(fromJson("{\"x\":\"no\"}")); }', '이 값으로 V 을(를) 만들 수 없습니다'))
foreach ($c in $cases) {
    [IO.File]::WriteAllText("$PWD\TypeGame\main.jb", $hd + $c[0] + "`r`n")
    $eo = cmd /c "dist\bin\jdh.exe run TypeGame < NUL 2>&1"
    if (-not ($eo | Where-Object { "$_".Contains('main.jb:3') -and "$_".Contains($c[1]) })) { Write-Host "✖ 타입 오류가 다름: $($c[0]) → $eo"; $bad++ }
}
if ($bad) { exit 1 }
exit 0
