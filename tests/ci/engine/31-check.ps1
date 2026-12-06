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
if ($bad) { exit 1 }
