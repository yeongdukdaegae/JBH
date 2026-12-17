# 실행 규칙 시험 (그늘진 변수 · 반복 안 var · goTo · 재귀 · 문자열 이어 붙이기 — 최적화 뒤에도 웹 시험과 같은 줄)
$env:JDH_HOME = ''
dist\bin\jdh.exe new project SemGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\sem-main.jb SemGame\main.jb -Force; Copy-Item tests\fixtures\sem-u.jbl SemGame\lib\u.jbl -Force
$out = cmd /c "dist\bin\jdh.exe run SemGame < NUL 2>&1"; $out
$expect = @('inner x=2', 'inner x2=12', 'outer x=1', 'k=1', 'k=11', 'k=21', 'x after loop=5 i=4', 'n=3', 'fact=3628800 sh=107 sh1=3', 'rep=ababab', 'l=[1, 4, 9, 16] avg=7.5', 'g=7', 's=ab32.55', 'wrap=-2147483648', 'div=3', 'fdiv=3.5', 'b=1', 'neg=-7', 'f3=1', 'c=[1, "xy", [2, 3]]', 'm=[1, 2 | 10, 4]', 'cmp 1 1 1 2 -2', 't=xxxx', 'acc=10')
$bad = 0; foreach ($e in $expect) { if ($out -notcontains $e) { Write-Host "✖ 없음: $e"; $bad++ } }
if ($bad) { exit 1 }
