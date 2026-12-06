# data 일부 고치기 · 파일 시험 (getPart · setPart · copyFileData · overWriteFile — 웹 시험과 같은 main.jb · 같은 줄)
$env:JDH_HOME = ''
dist\bin\jdh.exe new project DataFileGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\datafile-main.jb DataFileGame\main.jb -Force
dist\bin\jdh.exe build exe DataFileGame -o DataFile.exe; if ($LASTEXITCODE) { exit 1 }
$env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
$p = Start-Process .\DataFile.exe -RedirectStandardOutput datafile-out.txt -RedirectStandardError datafile-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill(); Write-Error '1분 안에 끝나지 않았습니다'; exit 1 }
Get-Content datafile-out.txt -Encoding utf8; Get-Content datafile-err.txt -Encoding utf8
$expect = @('part=Hello', 'set=Hello, JB', 'ins=>Hello, JB!', 'empty=[]', 'num=3e406fe000000000006c6c6f2c204a4221', 'k=255', 'cow=Xbc abZ', 'file=line2')
$got = Get-Content datafile-out.txt -Encoding utf8; $bad = 0
foreach ($e in $expect) { if ($got -notcontains $e) { Write-Host "✖ 없음: $e"; $bad++ } }
if ($bad) { exit 1 }
