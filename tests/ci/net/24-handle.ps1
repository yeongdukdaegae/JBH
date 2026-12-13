# (0.10.1) zer.handle — 라우트마다 처리 함수 (이름 있는 함수 · 익명 함수) · 글자를 돌려주면 그것으로 답함 · 처리기 안의 jaw.terminate 로 끝남
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
dist\bin\jdh.exe new project HandleGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\handle-main.jb HandleGame\main.jb -Force
$p = Start-Process cmd -ArgumentList '/c', 'dist\bin\jdh.exe run HandleGame < NUL' -RedirectStandardOutput handle-out.txt -RedirectStandardError handle-err.txt -PassThru -WindowStyle Hidden
for ($w = 0; $w -lt 240; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7094); $tc.Close(); break } catch { Start-Sleep -Milliseconds 250 } }
Start-Sleep -Milliseconds 300
$U = 'http://127.0.0.1:7094'; $bad = 0
$checks = @(
  @{ n = 'score 1'; c = (curl.exe -s --max-time 10 "$U/api/score"); w = 'score GET /api/score #1' },
  @{ n = 'score 2'; c = (curl.exe -s --max-time 10 "$U/api/score"); w = 'score GET /api/score #2' },
  @{ n = 'lambda'; c = (curl.exe -s --max-time 10 "$U/api/echo?a=1"); w = 'echo http GET /api/echo' },
  @{ n = 'no route 404'; c = (curl.exe -s -o NUL -w '%{http_code}' --max-time 10 "$U/api/nope"); w = '404' }
)
curl.exe -s --max-time 10 "$U/api/quit" | Out-Null
foreach ($k in $checks) { if ($k.c -ne $k.w) { Write-Host "✖ $($k.n): 받은 값 '$($k.c)' (기대 '$($k.w)')"; $bad++ } else { Write-Host "  ✔ $($k.n)" } }
if (-not $p.WaitForExit(30000)) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; Write-Host '✖ 30초 안에 끝나지 않았습니다 (처리기 안의 jaw.terminate)'; $bad++ }
$all = (Get-Content handle-out.txt -Encoding utf8) + (Get-Content handle-err.txt -Encoding utf8); $all
if (-not ($all -contains 'handle hits=2')) { Write-Host '✖ 끝 줄 (handle hits=2) 이 없습니다'; $bad++ }
if ($bad) { exit 1 }
exit 0
