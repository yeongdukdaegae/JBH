# 엔진 1.8 — 값을 돌려주는 명령어 (Ret) · C · C++ 하위 언어 (Use c · Use cpp) · 백엔드 (connect · spawn) — 웹 시험과 같은 main.jb · 같은 줄
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'; $bad = 0
dist\bin\jdh.exe lib build tests\libs\Ret; if ($LASTEXITCODE) { exit 1 }
dist\bin\jdh.exe new project RetGame; if ($LASTEXITCODE) { exit 1 }
dist\bin\jdh.exe lib add tests\libs\Ret\Ret-0.1.0.jbx RetGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\ret-main.jb RetGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run RetGame < NUL 2>&1"; $out
if (-not ($out | Where-Object { "$_" -eq 'a=5 h=2.5 g=hi lee p=0 c=[4, "x8"] s=10 n=1 x=24' })) { Write-Host '✖ returns'; $bad++ }
Copy-Item tests\fixtures\retcall-util.jbl RetGame\lib\util.jbl; Copy-Item tests\fixtures\retcall-main.jb RetGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run RetGame < NUL 2>&1"; $out
if (-not ($out | Where-Object { "$_" -eq 'via=42 greet="hi lee" missing=-1' })) { Write-Host '✖ jdh_call (C → JB)'; $bad++ }
dist\bin\jdh.exe new project SubGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\sub-m.c SubGame\lib\m.c; Copy-Item tests\fixtures\sub-v.cpp SubGame\lib\v.cpp; Copy-Item tests\fixtures\sub-main.jb SubGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run SubGame < NUL 2>&1"; $out
if (-not ($out | Where-Object { "$_" -eq 'a=42 h=1.5 t=x#2 o=1 vs=55 r=ababab' })) { Write-Host '✖ Use c · Use cpp (EXE)'; $bad++ }
if (-not ($out | Where-Object { "$_" -eq 'is=6 fm=1.5 ch=8 tr=5 ec=[1, "x", [2, 3]] mk=[4, "n4", [4, 8]]' })) { Write-Host '✖ Use c 리스트 · 행렬 · compound (EXE)'; $bad++ }
if (-not ($out | Where-Object { "$_".Contains('hello from C') })) { Write-Host '✖ C 의 jdh_log'; $bad++ }
dist\bin\jdh.exe build html SubGame -o sub.html; if ($LASTEXITCODE) { Write-Host '✖ build html'; $bad++ }
# Python 하위 언어 (Use python · EXE 안의 CPython · sdk\python)
dist\bin\jdh.exe new project PyGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\py-calc.py PyGame\lib\calc.py; Copy-Item tests\fixtures\py-helper.py PyGame\lib\helper.py; Copy-Item tests\fixtures\py-main.jb PyGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run PyGame < NUL 2>&1"; $out; Write-Host "PyGame exit=$LASTEXITCODE"
foreach ($e in @('py add=5 hyp=5 hyp2=13 greet=안녕 세계1x', 'py stats=[["n", 3], ["sum", 6], ["twice", 12]] n=3', 'py print 7', 'py any=7 문자 c=[1, "a", 2.5] d=030201', 'py eval=[0, 1, 4, 9, 16] k=42 f=41 v3=1')) { if ($out -notcontains $e) { Write-Host "✖ Use python (jdh run): $e"; $bad++ } }
if (-not ($out | Where-Object { "$_".Contains('main.jb:20  Python: ValueError: 일부러 낸 오류 (lib/calc.py:27)') })) { Write-Host '✖ Use python 오류 줄'; $bad++ }
Set-Content PyGame\server.py 'print(1)'; Set-Content PyGame\lib\unused.py 'x = 1'   # 모듈 아님 = 넣지 않음
$bo = dist\bin\jdh.exe build exe PyGame -o pygame.exe; $bc = $LASTEXITCODE; $bo; if ($bc) { Write-Host '✖ build exe (Use python)'; $bad++ }
if (-not ($bo -match '모듈 2 개') -or ($bo -match 'server\.py|unused\.py')) { Write-Host '✖ 파이썬 모듈 분류 (calc · helper 만이어야 함)'; $bad++ }
$env:JDH_PYHOME = ''; $out = cmd /c "pygame.exe --no-box < NUL 2>&1"; $out; Write-Host "pygame.exe exit=$LASTEXITCODE"
if ($out -notcontains 'py stats=[["n", 3], ["sum", 6], ["twice", 12]] n=3') { Write-Host '✖ Use python (EXE 에 묶은 파이썬)'; $bad++ }
if (-not (Test-Path pygame_data\python\python313.dll)) { Write-Host '✖ pygame_data\python 에 풀리지 않음'; $bad++ }
$ho = dist\bin\jdh.exe build html PyGame -o pyx.html 2>&1; $hc = $LASTEXITCODE; $ho; if ($hc) { Write-Host '✖ build html (Use python · Pyodide)'; $bad++ }
$hx = Get-Content pyx.html -Raw -Encoding UTF8
if (-not $hx.Contains('JBPY_FILES') -or -not $hx.Contains('"lib/calc.py"') -or $hx.Contains('"server.py"') -or $hx.Contains('"lib/unused.py"')) { Write-Host '✖ HTML 에 Pyodide · 모듈만'; $bad++ }
# jb 모듈 (read_text · read_bytes · log · call) · lib/site (pip 꾸러미 폴더) — EXE 와 wasm 엔진 + Pyodide (node) 가 같은 줄
dist\bin\jdh.exe new project PyJb; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\pyjb-main.jb PyJb\main.jb -Force; Copy-Item tests\fixtures\pyjb-pj.py PyJb\lib\pj.py; Copy-Item tests\fixtures\pyjb-util.jbl PyJb\lib\util.jbl
New-Item -ItemType Directory -Force PyJb\data, PyJb\lib\site\sitepkg | Out-Null
[IO.File]::WriteAllText("$PWD\PyJb\data\hello.txt", "안녕 jb`n"); [IO.File]::WriteAllText("$PWD\PyJb\lib\site\sitepkg\__init__.py", "def hello():`n    return 'site ok'`n")
$pjx = @('pyjb text=안녕 jb bytes=10 miss=yes', 'pyjb call=42 site=site ok', 'pyjb log 1 2', 'pyjb err=caught 리스트 번호 6 이(가) 범위(1~1)를 벗어났습니다 (lib/util.jbl:6)')
$out = cmd /c "dist\bin\jdh.exe run PyJb < NUL 2>&1"; $out
foreach ($e in $pjx) { if ($out -notcontains $e) { Write-Host "✖ jb 모듈 (EXE): $e"; $bad++ } }
dist\bin\jdh.exe build exe PyJb -o pyjb.exe | Out-Null; $env:JDH_PYHOME = ''; $out = cmd /c "pyjb.exe --no-box < NUL 2>&1"; $out
foreach ($e in $pjx) { if ($out -notcontains $e) { Write-Host "✖ jb 모듈 (build exe · lib/site 풀기): $e"; $bad++ } }
$env:JDH_PYODIDE = "$PWD\pyodide\package"; $out = cmd /c "node runtime\wasm\run.mjs --wasm dist\sdk\wasm\jbw.wasm PyJb 2>&1"; $out; Remove-Item Env:JDH_PYODIDE
foreach ($e in $pjx) { if ($out -notcontains $e) { Write-Host "✖ jb 모듈 (wasm + Pyodide): $e"; $bad++ } }
# 밖의 프로그램 (백엔드) — WebSocket (zer.connect) · 표준 입출력 (zer.spawn) — 웹 시험과 같은 main.jb · 같은 줄
$srv = Start-Process node -ArgumentList 'tests\peer_back.js', '7010' -PassThru -WindowStyle Hidden
for ($w = 0; $w -lt 60; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7010); $tc.Close(); break } catch { Start-Sleep -Milliseconds 250 } }   # 백엔드가 포트를 열 때까지 (최대 15초)
dist\bin\jdh.exe new project PeerGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\peer-main.jb PeerGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run PeerGame < NUL 2>&1"; $out
if (-not ($out | Where-Object { "$_" -eq 's=12 g=hi lee c=[5, "x5"] on=1 e=["boom", 30] q=0' })) { Write-Host '✖ zer.connect (EXE)'; $bad++ }
if ($out -notcontains 'ping ok=1') { Write-Host '✖ 클라이언트 zer.ping (EXE · WebSocket)'; $bad++ }
Copy-Item tests\fixtures\webapi-main.jb PeerGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run PeerGame < NUL 2>&1"; $out
if (-not ($out | Where-Object { "$_" -eq 'get=hello lee st=200 a=1 h=yes m=POST none=404' })) { Write-Host '✖ 웹 API (zer.get · zer.request · EXE)'; $bad++ }
Copy-Item tests\fixtures\peer2-main.jb PeerGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run PeerGame < NUL 2>&1"; $out
foreach ($e in @('me=[["name", "lee"], ["lv", 4], ["bag", [["gold", 10]]], ["hp", 30]] name=lee gold=10', 'pong=["pong", 5] left=1', 'again=3 on=1')) { if ($out -notcontains $e) { Write-Host "✖ 없음 (이름 짝 · receiveFor · reconnect): $e"; $bad++ } }
Stop-Process -Id $srv.Id -Force -ErrorAction SilentlyContinue
Copy-Item tests\fixtures\peer-spawn-main.jb PeerGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run PeerGame < NUL 2>&1"; $out
if (-not ($out | Where-Object { "$_" -eq 's=12 g=hi lee c=[5, "x5"] on=1 e=["boom", 30] q=0' })) { Write-Host '✖ zer.spawn (EXE)'; $bad++ }
if ($out -notcontains 'ping ok=1') { Write-Host '✖ 클라이언트 zer.ping (EXE · 표준 입출력)'; $bad++ }
if (-not ($out | Where-Object { "$_".Contains("백엔드 'p': 일부러 실패") })) { Write-Host '✖ 백엔드 오류'; $bad++ }
# PHP 백엔드 (sdk/bridge/jdh_bridge.php) — node 와 같은 main.jb · 같은 줄 (WebSocket · HTTP · 표준 입출력)
$srv = Start-Process php -ArgumentList 'tests\peer_back.php', '7010' -PassThru -WindowStyle Hidden
for ($w = 0; $w -lt 60; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7010); $tc.Close(); break } catch { Start-Sleep -Milliseconds 250 } }
Copy-Item tests\fixtures\peer-main.jb PeerGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run PeerGame < NUL 2>&1"; $out
if (-not ($out | Where-Object { "$_" -eq 's=12 g=hi lee c=[5, "x5"] on=1 e=["boom", 30] q=0' })) { Write-Host '✖ PHP 백엔드 zer.connect'; $bad++ }
if ($out -notcontains 'ping ok=1') { Write-Host '✖ PHP 백엔드 zer.ping'; $bad++ }
Copy-Item tests\fixtures\webapi-main.jb PeerGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run PeerGame < NUL 2>&1"; $out
if (-not ($out | Where-Object { "$_" -eq 'get=hello lee st=200 a=1 h=yes m=POST none=404' })) { Write-Host '✖ PHP 백엔드 HTTP'; $bad++ }
Copy-Item tests\fixtures\peer2-main.jb PeerGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run PeerGame < NUL 2>&1"; $out
foreach ($e in @('me=[["name", "lee"], ["lv", 4], ["bag", [["gold", 10]]], ["hp", 30]] name=lee gold=10', 'pong=["pong", 5] left=1', 'again=3 on=1')) { if ($out -notcontains $e) { Write-Host "✖ PHP 백엔드 (이름 짝 · receiveFor · reconnect): $e"; $bad++ } }
Stop-Process -Id $srv.Id -Force -ErrorAction SilentlyContinue
(Get-Content tests\fixtures\peer-spawn-main.jb -Raw -Encoding utf8).Replace('zer.spawn("p", "node", ["tests/peer_back.js", "--stdio"]);', 'zer.spawn("p", "php", ["tests/peer_back.php", "--stdio"]);') | Set-Content PeerGame\main.jb -Encoding utf8 -NoNewline
$out = cmd /c "dist\bin\jdh.exe run PeerGame < NUL 2>&1"; $out
if (-not ($out | Where-Object { "$_" -eq 's=12 g=hi lee c=[5, "x5"] on=1 e=["boom", 30] q=0' })) { Write-Host '✖ PHP 백엔드 zer.spawn'; $bad++ }
if (-not ($out | Where-Object { "$_".Contains("백엔드 'p': 일부러 실패") })) { Write-Host '✖ PHP 백엔드 오류'; $bad++ }
# C# 하위 언어 (Use cs · EXE 만 · .NET NativeAOT DLL — 러너의 .NET SDK · VS C++ 도구)
dotnet --version
dist\bin\jdh.exe new project CsGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\sub-Calc.cs CsGame\lib\Calc.cs; Copy-Item tests\fixtures\sub-cs-main.jb CsGame\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run CsGame < NUL 2>&1"; $out
if (-not ($out | Where-Object { "$_" -eq 'cs a=42 h=2.5 s=cs 한글 2 o=1' })) { Write-Host '✖ Use cs (C# · EXE)'; $bad++ }
if (-not ($out | Where-Object { "$_".Contains('InvalidOperationException: 일부러 7') })) { Write-Host '✖ C# 예외 → 그 줄 오류'; $bad++ }
if (-not (Test-Path CsGame\build\jdh\run\src_lib_Calc_cs.dll)) { Write-Host '✖ C# DLL 이 실행 파일 옆에 없음'; $bad++ }
if ($bad) { exit 1 }
exit 0   # 마지막 실행은 일부러 오류 (종료 코드 1) — 위에서 줄로 확인함
