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
if ($bad) { exit 1 }
exit 0
