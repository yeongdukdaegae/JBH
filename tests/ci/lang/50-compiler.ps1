# 컴파일러 (runtime/src/cgen.c · 0.10.0b): jdh build exe · html 이 값 함수 (1단계) · run{ } · 함수 몸통 (2단계) 을 C 로 바꿔 같이 컴파일 — 실행기 (JDH_INTERP=1) 와 결과가 같아야 함 · --interp = 끔
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
$bad = 0
dist\bin\jdh.exe new project CgGame > $null; Copy-Item tests\fixtures\cgen-main.jb CgGame\main.jb -Force
$bo = cmd /c "dist\bin\jdh.exe build exe CgGame -o CgGame.exe 2>&1"; $bo
if ($LASTEXITCODE -or -not (Test-Path CgGame.exe)) { Write-Host '✖ 컴파일한 EXE 를 만들지 못했습니다'; exit 1 }
if (-not ($bo | Where-Object { "$_".Contains('값 함수 12 / 13') })) { Write-Host '✖ 값 함수 12 / 13 개가 컴파일되지 않았습니다 (string 을 돌려주는 name 만 실행기)'; $bad++ }
if (-not ($bo | Where-Object { "$_".Contains('컴파일된 값 함수를 같이 넣습니다') })) { Write-Host '✖ cfn.c 를 넣지 않았습니다'; $bad++ }
$want = @('cg fib=46368 wrap=1410065415 avg=1.5 idiv=3 -3 fm=1.5', 'cg sum=1024 rep=10 0 both=1 0 hyp=5 bit=1 neg=-2147483648 n3')
$c = cmd /c "CgGame.exe --no-box < NUL 2>&1"; $cc = $LASTEXITCODE; $c
$env:JDH_INTERP = '1'; $i = cmd /c "CgGame.exe --no-box < NUL 2>&1"; $ic = $LASTEXITCODE; $env:JDH_INTERP = ''
foreach ($w in $want) { if ($c -notcontains $w) { Write-Host "✖ 컴파일: 없음 $w"; $bad++ }; if ($i -notcontains $w) { Write-Host "✖ 실행기: 없음 $w"; $bad++ } }
if (-not ($c | Where-Object { "$_".Contains('main.jb:14  0으로 나눌 수 없습니다') })) { Write-Host '✖ 컴파일된 함수의 오류 줄'; $bad++ }
if (($c -join "`n") -ne ($i -join "`n") -or $cc -ne $ic) { Write-Host '✖ 컴파일한 것과 실행기의 결과가 다릅니다'; $bad++ }
dist\bin\jdh.exe build exe CgGame --interp -o CgInterp.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ build exe --interp'; $bad++ }
$n = cmd /c "CgInterp.exe --no-box < NUL 2>&1"; if (($n -join "`n") -ne ($i -join "`n")) { Write-Host '✖ --interp EXE 의 결과가 다릅니다'; $bad++ }
$ho = cmd /c "dist\bin\jdh.exe build html CgGame -o CgGame.html 2>&1"; $ho
if ($LASTEXITCODE -or -not (Test-Path CgGame.html)) { Write-Host '✖ 컴파일한 HTML 을 만들지 못했습니다'; $bad++ }
elseif (-not ($ho | Where-Object { "$_".Contains('컴파일된 값 함수를 같이 넣습니다') })) { Write-Host '✖ HTML 엔진에 컴파일된 값 함수를 넣지 않았습니다'; $bad++ }
# 2단계: run{ } · 함수 몸통 (명령 · 문자열 · 기다림 · 여러 run · break() · return() · 블록 안 var · int 넘침 · 오류 줄)
dist\bin\jdh.exe new project Cg2Game > $null; Copy-Item tests\fixtures\cgen2-main.jb Cg2Game\main.jb -Force
$bo = cmd /c "dist\bin\jdh.exe build exe Cg2Game -o Cg2Game.exe 2>&1"; $bo
if ($LASTEXITCODE -or -not (Test-Path Cg2Game.exe)) { Write-Host '✖ 2단계: EXE 를 만들지 못했습니다'; exit 1 }
if (-not ($bo | Where-Object { "$_" -match '함수 몸통 [1-9][0-9]* 개를 C 로' })) { Write-Host '✖ 2단계: run{ } · 함수 몸통이 컴파일되지 않았습니다'; $bad++ }
$want = @('t=abbbb j=6', 'w=8 rep=xyxyxy add=9', 'inner=4', 'B done n=3', 'A k=4', 'shared=3', 'wrap=-2147483648')
$c = cmd /c "Cg2Game.exe --no-box < NUL 2>&1"; $cc = $LASTEXITCODE; $c
$env:JDH_INTERP = '1'; $i = cmd /c "Cg2Game.exe --no-box < NUL 2>&1"; $ic = $LASTEXITCODE; $env:JDH_INTERP = ''
foreach ($w in $want) { if ($c -notcontains $w) { Write-Host "✖ 2단계 컴파일: 없음 $w"; $bad++ } }
if (-not ($c | Where-Object { "$_".Contains('main.jb:68  0으로 나눌 수 없습니다') })) { Write-Host '✖ 2단계: 오류 줄'; $bad++ }
if (($c -join "`n") -ne ($i -join "`n") -or $cc -ne $ic) { Write-Host '✖ 2단계: 컴파일한 것과 실행기의 결과가 다릅니다'; $bad++ }
# 3단계: 파일 · public 변수를 C 에서 바로 · 리스트 · 행렬 항목 빠른 길 (숫자가 아니면 실행기로) · goTo 몸통 (tests/fixtures/cgen3-main.jb)
dist\bin\jdh.exe new project Cg3Game > $null; Copy-Item tests\fixtures\cgen3-main.jb Cg3Game\main.jb -Force
$bo3 = cmd /c "dist\bin\jdh.exe build exe Cg3Game -o Cg3Game.exe 2>&1"; $bo3
if ($LASTEXITCODE -or -not (Test-Path Cg3Game.exe)) { Write-Host '✖ 3단계: EXE 를 만들지 못했습니다'; exit 1 }
$want3 = @('g=100000 gf=1250012500.5 pc=200000', 'gwrap=-2147483648', 'a=2', 'b=3.5', 's=x1', 'L=[1, 2.5, 2, 40]', 'M=[6, "y5", 8] c=5', 'sum=10', 'goto n=4', 'after m=3', 'mm=188250 188125 374875')
$env:JDH_CGEN_STAT = '1'; $c3 = cmd /c "Cg3Game.exe --no-box < NUL 2>&1"; $cc3 = $LASTEXITCODE; $env:JDH_CGEN_STAT = ''; $c3
if (-not ($c3 | Where-Object { "$_".Contains('[cgen] 이어 붙임') })) { Write-Host '✖ 3단계: 컴파일된 코드가 붙지 않았습니다 (해시가 다름?)'; $bad++ }
$c3 = @($c3 | Where-Object { -not "$_".StartsWith('[cgen]') })
$env:JDH_INTERP = '1'; $i3 = cmd /c "Cg3Game.exe --no-box < NUL 2>&1"; $ic3 = $LASTEXITCODE; $env:JDH_INTERP = ''
foreach ($w in $want3) { if ($c3 -notcontains $w) { Write-Host "✖ 3단계 컴파일: 없음 $w"; $bad++ } }
if (-not ($c3 | Where-Object { "$_".Contains('main.jb:82  리스트 번호 3') })) { Write-Host '✖ 3단계: 오류 줄'; $bad++ }
if (($c3 -join "`n") -ne ($i3 -join "`n") -or $cc3 -ne $ic3) { Write-Host '✖ 3단계: 컴파일한 것과 실행기의 결과가 다릅니다'; $bad++ }
if ($bad) { Write-Host "✖ 컴파일러 시험 $bad 개 실패"; exit 1 }
Write-Host '✔ 컴파일러 시험 통과'
exit 0
