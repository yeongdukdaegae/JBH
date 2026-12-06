# data 형식 시험 (넣기 · 꺼내기 · 안 맞으면 건너뜀 — 웹 시험과 같은 main.jb · 같은 줄)
$env:JDH_HOME = ''
dist\bin\jdh.exe new project DataGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\data-main.jb DataGame\main.jb -Force
dist\bin\jdh.exe build exe DataGame -o Data.exe; if ($LASTEXITCODE) { exit 1 }
$env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
$p = Start-Process .\Data.exe -RedirectStandardOutput data-out.txt -RedirectStandardError data-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill(); Write-Error '1분 안에 끝나지 않았습니다'; exit 1 }
Get-Content data-out.txt -Encoding utf8; Get-Content data-err.txt -Encoding utf8
$expect = @('d=406fe00000000000', 'n=255', 's=6869', 't=hi', 'k=7', 'k2=0', 'bad=keep', 'fd=3fe0000000000000 b=1 f2=0.5', 'md=5b5b312c325d2c5b332c345d5d',
  'm2=[1, 2 | 3, 4]', 'm3=[0 | 0 | 0]', 'ls=[1,"x",3] l2=[1, "x", 3]', 'c2=[1, "a", [2, 3]]', 'l3=[9]', 'e=[]',
  'big=3031323334353637383930313233343536373839303132333435363738393031… (70 B)', 'd2=406fe00000000000 d=7a', 'three=0', 'lb=[1, 0, 2]')
$got = Get-Content data-out.txt -Encoding utf8; $bad = 0
foreach ($e in $expect) { if ($got -notcontains $e) { Write-Host "✖ 없음: $e"; $bad++ } }
if ($bad) { exit 1 }
