# 문법 검사 시험 (jdh check — C · C++ = zig · js = node --check · py = python ast · json · C# = 괄호 짝 · 오류는 ✖ 파일:줄)
$env:JDH_HOME = ''
dist\bin\jdh.exe new project Lint; if ($LASTEXITCODE) { exit 1 }
Set-Content Lint\bad.js "const a = 1;`nfunction f( {`n" -Encoding utf8
Set-Content Lint\ok.js "const a = 1;`nmodule.exports = a;`n" -Encoding utf8
Set-Content Lint\bad.py "def f(:`n    pass`n" -Encoding utf8
Set-Content Lint\lib\bad.c "#include `"jdh.h`"`nint f(void) { return 1 }`n" -Encoding utf8
Set-Content Lint\lib\ok.cpp "int g(int x) { return x; }`n" -Encoding utf8
Set-Content Lint\bad.json "{`"a`": 1,}`n" -Encoding utf8
Set-Content Lint\Bad.cs "class A { void F() { var s = `"x; } }`n" -Encoding utf8
$o = cmd /c "dist\bin\jdh.exe check Lint 2>&1"; $code = $LASTEXITCODE; $o
$bad = 0
foreach ($e in @('✖ bad.js:', '✖ bad.py:1', '✖ lib/bad.c:2', '✖ bad.json:1', '✖ Bad.cs:1')) { if (-not ($o | Where-Object { "$_".StartsWith($e) })) { Write-Host "✖ 검사 줄 없음: $e"; $bad++ } }
foreach ($e in @('ok.js', 'ok.cpp')) { if ($o | Where-Object { "$_" -like "✖ *$e*" }) { Write-Host "✖ 맞는 파일 $e 을 틀렸다고 함"; $bad++ } }
if ($code -eq 0) { Write-Host '✖ 오류가 있는데 종료 코드가 0'; $bad++ }
$one = cmd /c "dist\bin\jdh.exe check Lint ok.js 2>&1"; if ($LASTEXITCODE) { Write-Host "✖ 파일 하나 검사 (ok.js) 가 실패: $one"; $bad++ }
# Dev. 의 저장 검사: 실행기가 없으면 기다리지 않음 (코드 3) → 만든 뒤에는 프로젝트를 넣은 EXE 를 새로 만들지 않고 빠르게
dist\bin\jdh.exe new project LintSave; $sv = "LintSave\build\jdh"; New-Item -ItemType Directory -Force $sv | Out-Null
Copy-Item LintSave\main.jb "$sv\live-save.jb"; Push-Location LintSave
$env:JB_CHECK_SRC = 'main.jb|build/jdh/live-save.jb'; $env:JB_CHECK_NOWAIT = '1'
$o = cmd /c "..\dist\bin\jdh.exe check . main.jb 2>&1"; if ($LASTEXITCODE -ne 3) { Write-Host "✖ 저장 검사: 실행기가 없을 때 3 이 아님 ($LASTEXITCODE) $o"; $bad++ }
$env:JB_CHECK_NOWAIT = $null
$o = cmd /c "..\dist\bin\jdh.exe check . main.jb 2>&1"; if ($LASTEXITCODE) { Write-Host "✖ 저장 검사 실패: $o"; $bad++ }
$env:JB_CHECK_NOWAIT = '1'
$t = Measure-Command { $script:o = cmd /c "..\dist\bin\jdh.exe check . main.jb 2>&1"; $script:c = $LASTEXITCODE }
Write-Host "저장 검사 $([int]$t.TotalMilliseconds) ms · 코드 $c"
if ($c -or $t.TotalMilliseconds -gt 3000) { Write-Host "✖ 저장 검사가 느리거나 실패: $o"; $bad++ }
if (Test-Path build\jdh\run\*.exe) { Write-Host '✖ 저장 검사가 프로젝트 EXE 를 새로 만듦'; $bad++ }
Add-Content build\jdh\live-save.jb "`nvar int call zz = 1`n" -Encoding utf8
$o = cmd /c "..\dist\bin\jdh.exe check . main.jb 2>&1"; if ($LASTEXITCODE -ne 1 -or ($o -join "`n") -notlike '*✖ main.jb:*') { Write-Host "✖ 저장 검사가 오류를 못 찾음: $o"; $bad++ }
$env:JB_CHECK_SRC = $null; $env:JB_CHECK_NOWAIT = $null; Pop-Location
if ($bad) { exit 1 }
exit 0   # 마지막 검사는 일부러 1 로 끝남
