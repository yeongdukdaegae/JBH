# 서버 시험 (jdh new server jb · node · python · php → 서버 프로젝트의 server.bat 으로 띄움 → EXE 게임이 zer.connect · ask · emit · receive · replyErr)
$env:JDH_HOME = ''; $env:PATH = "$PWD\dist\bin;$env:PATH"; $env:JDH_NOPAUSE = '1'
$bad = 0
# ① zer.host 서버 (클라이언트 둘이 끝나면 서버도 끝남) — host-main.jb
#   서버 프로젝트 (HostSrv: main = server.jb · server.bat · serverSettings.json · run.bat 없음) + 게임 프로젝트 (HostCli)
dist\bin\jdh.exe new server HostSrv jb; if ($LASTEXITCODE) { exit 1 }
if ((Test-Path HostSrv\run.bat) -or -not (Test-Path HostSrv\serverSettings.json) -or -not (Select-String -Path HostSrv\project.jbs -Pattern 'main = server.jb' -SimpleMatch -Quiet)) { Write-Host '✖ 서버 프로젝트의 꼴이 다릅니다 (run.bat 없음 · serverSettings.json · main = server.jb)'; $bad++ }
dist\bin\jdh.exe new server HostSrv node; if (-not $LASTEXITCODE) { Write-Host '✖ 이미 서버인 프로젝트를 또 서버로 지정했습니다'; $bad++ }
Copy-Item tests\fixtures\host-main.jb HostSrv\server.jb -Force; Copy-Item tests\fixtures\host-math.jb HostSrv\host-math.jb -Force
dist\bin\jdh.exe new project HostCli; Copy-Item tests\fixtures\host-client-main.jb HostCli\main.jb -Force
cmd /c "dist\bin\jdh.exe run HostCli < NUL > NUL 2>&1"   # 실행기를 먼저 만들어 둠 (서버가 없어 오류로 끝남)
# 서버 EXE = 콘솔 판 (PE 의 Subsystem 3) · node 서버는 EXE 로 만들지 않음
dist\bin\jdh.exe build exe HostSrv -o HostSrv.exe; if ($LASTEXITCODE) { Write-Host '✖ 서버 EXE 를 만들지 못했습니다'; $bad++ }
else { $pe = [IO.File]::ReadAllBytes("$PWD\HostSrv.exe"); $o = [BitConverter]::ToInt32($pe, 60); $sub = [BitConverter]::ToUInt16($pe, $o + 92); Write-Host "server exe subsystem: $sub"; if ($sub -ne 3) { Write-Host '✖ 서버 EXE 가 콘솔 판이 아닙니다'; $bad++ } }
# node 서버 EXE (상호 운용): EXE 가 프로젝트를 NodeSrv_data/ 에 풀고 node 로 돌림 · EXE 옆 serverSettings.json 이 먼저 (포트 7071)
dist\bin\jdh.exe new server NodeSrv node > $null; dist\bin\jdh.exe build exe NodeSrv -o NodeSrv.exe; if ($LASTEXITCODE) { Write-Host '✖ node 서버 EXE 를 만들지 못했습니다'; $bad++ }
else {
  Set-Content serverSettings.json '{"port": 7071, "host": "127.0.0.1"}' -Encoding utf8
  $np = Start-Process .\NodeSrv.exe -RedirectStandardOutput nodesrv.txt -RedirectStandardError nodesrv-err.txt -PassThru -WindowStyle Hidden
  for ($w = 0; $w -lt 60; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7071); $tc.Close(); break } catch { Start-Sleep -Milliseconds 500 } }
  $nh = curl.exe -s "http://127.0.0.1:7071/api/hello?name=exe"; Write-Host "node exe http: $nh"; Get-Content nodesrv.txt -Encoding utf8 | Select-Object -First 3
  if ($nh -notmatch '"hello": ?"exe"') { Write-Host '✖ node 서버 EXE 가 답하지 않습니다'; Get-Content nodesrv-err.txt; $bad++ }
  & taskkill /PID $np.Id /T /F > $null 2>&1; Remove-Item serverSettings.json
}
$sp = Start-Process cmd -ArgumentList '/c', 'server.bat' -WorkingDirectory HostSrv -RedirectStandardOutput host-srv.txt -RedirectStandardError host-srv-err.txt -PassThru -WindowStyle Hidden
for ($w = 0; $w -lt 240; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7020); $tc.Close(); break } catch { Start-Sleep -Milliseconds 500 } }
$h = curl.exe -s -d b "http://127.0.0.1:7020/api/x?y=1"; Write-Host "http: $h"
if ($h -ne '[["path","/api/x?y=1"],["method","POST"],["body","b"]]') { Write-Host '✖ jb 서버의 HTTP 답이 다릅니다'; $bad++ }
$c1 = cmd /c "dist\bin\jdh.exe run HostCli < NUL 2>&1"; $c1
$c2 = cmd /c "dist\bin\jdh.exe run HostCli < NUL 2>&1"; $c2
if (-not $sp.WaitForExit(30000)) { $sp.Kill(); Write-Host '✖ 서버가 끝나지 않았습니다' ; $bad++ }
$so = Get-Content host-srv.txt -Encoding utf8; $so; Get-Content host-srv-err.txt -Encoding utf8
foreach ($o in @($c1, $c2)) {
  if (-not ($o | Where-Object { "$_" -eq 'client hello=hello add=7 greet=hi lee echo=["echo", [1, "x"]] me=lee/3' })) { Write-Host '✖ 클라이언트 줄이 없습니다 (다른 파일의 receiveFor · 이름 · 값 짝)'; $bad++ }
  if (-not ($o | Where-Object { "$_".Contains("백엔드 's': 모르는 함수: nope") })) { Write-Host '✖ replyErr 가 클라이언트의 그 줄 오류가 아닙니다'; $bad++ }
}
foreach ($e in @('server open', 'server close', 'server done')) { if ($so -notcontains $e) { Write-Host "✖ 서버 줄 없음: $e"; $bad++ } }
if (-not ($so | Where-Object { "$_".Contains("ws://127.0.0.1:7020") })) { Write-Host '✖ 서버 주소를 찍지 않았습니다'; $bad++ }
# ② 틀 그대로 (jb · node · python) — 같은 클라이언트로 add · 알림을 모두에게
dist\bin\jdh.exe new project TplCli
Set-Content TplCli\main.jb "Use jawbreaker call jaw;`r`nUse Zerver call zer;`r`nrun{`r`n    zer.connect(`"srv`", `"ws://127.0.0.1:7000`");`r`n    var int call n = 0;`r`n    zer.ask(`"srv`", `"add`", [3, 4]) as (`"n`");`r`n    zer.emit(`"srv`", `"chat`", `"hi`");`r`n    var compound call e = [];`r`n    zer.receive(`"srv`") as (`"e`");`r`n    print(`"add=`" + n + `" e=`" + e);`r`n}`r`n" -Encoding utf8
cmd /c "dist\bin\jdh.exe run TplCli < NUL > NUL 2>&1"
foreach ($k in @('jb', 'node', 'python', 'php')) {
  dist\bin\jdh.exe new server "Tpl_$k" $k; if ($LASTEXITCODE) { $bad++; continue }
  $sp = Start-Process cmd -ArgumentList '/c', 'server.bat' -WorkingDirectory "Tpl_$k" -RedirectStandardOutput "tpl-$k.txt" -RedirectStandardError "tpl-$k-err.txt" -PassThru -WindowStyle Hidden
  for ($w = 0; $w -lt 240; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7000); $tc.Close(); break } catch { Start-Sleep -Milliseconds 500 } }
  $o = cmd /c "dist\bin\jdh.exe run TplCli < NUL 2>&1"
  $h = curl.exe -s "http://127.0.0.1:7000/api/hello?name=lee"; Write-Host "[$k] http: $h"
  if ($k -eq 'jb' -and $h -ne 'hello lee') { Write-Host "✖ 서버 틀 $k : HTTP 답이 다릅니다 (zer.route · zerkit)"; $bad++ }
  if ($k -eq 'jb') { $w = curl.exe -s "http://127.0.0.1:8080/"; if ("$w" -notmatch 'JawBreaker') { Write-Host '✖ 서버 틀 jb : ServerKit (www/) 가 게임 파일을 내놓지 않습니다'; $bad++ }; $nf = curl.exe -s -o NUL -w '%{http_code}' "http://127.0.0.1:7000/x"; if ($nf -ne '404') { Write-Host "✖ zer.route 밖의 경로가 404 가 아닙니다 ($nf)"; $bad++ } }
  if ($k -ne 'jb' -and $h -notmatch '"hello": ?"lee"') { Write-Host "✖ 서버 틀 $k : HTTP 답이 다릅니다"; $bad++ }
  Write-Host "[$k] $o"; Get-Content "tpl-$k.txt" -Encoding utf8 | Select-Object -First 4 | ForEach-Object { Write-Host "  [$k] $_" }
  if (-not ($o | Where-Object { "$_" -match '^add=7 e=\["chat", "(\[알림\] )?hi"\]$' })) { Write-Host "✖ 서버 틀 $k : 클라이언트 줄이 없습니다"; Get-Content "tpl-$k-err.txt"; $bad++ }
  & taskkill /PID $sp.Id /T /F > $null 2>&1
  for ($w = 0; $w -lt 40; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7000); $tc.Close(); Start-Sleep -Milliseconds 250 } catch { break } }   # 포트가 닫힐 때까지
}
if ($bad) { exit 1 }
exit 0
