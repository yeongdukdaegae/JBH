# 문자열 · JSON 함수 · 오류 처리 (deBug) · 디버거 (--debug) · 저장 (Store) · 서버 타이머 시험 (joinStr · toJson · fromJson · urlEncode · urlDecode · base64 · fromBase64 · sha256Str · randomToken — 웹 시험과 같은 줄)
# (CI 개편: 이 큰 단계를 넷으로 나눔 — 앞 조각이 정한 환경 변수는 머리에 그대로)
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'
$bad = 0
# Locmitt (0.10.0 · 일련번호): EXE 방장 + EXE 참가자 둘 — 이 PC 의 같은 네트워크 주소 (사설 IPv4) 로 · 들어가기 · 모두에게 전하기 · 방이 닫히면 "end"
#   두 프로젝트의 이름이 같아야 들어감 (같은 게임) · PIN 고정 (JDH_LOCMITT_PIN) · 방장이 찍은 일련번호를 참가자 코드에 넣음
foreach ($n in @('LmHost', 'LmGuest', 'LmGuest2')) { dist\bin\jdh.exe new project $n > $null; Set-Content "$n\project.jbs" "jbs 1`nname = LmGame`nmain = main.jb`n" -Encoding utf8 }
Copy-Item tests\fixtures\lm-host-main.jb LmHost\main.jb -Force; Copy-Item tests\fixtures\lm-guest-main.jb LmGuest\main.jb -Force; Copy-Item tests\fixtures\lm-guest-main.jb LmGuest2\main.jb -Force
cmd /c "dist\bin\jdh.exe run LmGuest < NUL > NUL 2>&1"; cmd /c "dist\bin\jdh.exe run LmGuest2 < NUL > NUL 2>&1"   # 실행기를 먼저 만들어 둠 (방이 없어 오류로 끝남) · 같은 프로젝트를 동시에 두 번 돌리면 Windows 는 실행 파일을 덮어쓰지 못해 둘로
$env:JDH_LOCMITT_PIN = '4095'
$lh = Start-Process cmd -ArgumentList '/c', 'dist\bin\jdh.exe run LmHost < NUL' -RedirectStandardOutput lm-host.txt -RedirectStandardError lm-host-err.txt -PassThru -WindowStyle Hidden
$ser = $null; for ($w = 0; $w -lt 600 -and -not $ser; $w++) { Start-Sleep -Milliseconds 500; if (Test-Path lm-host.txt) { $l = Get-Content lm-host.txt -Encoding utf8 | Where-Object { "$_" -match '^host serial=([0-9-]+) ' } | Select-Object -First 1; if ($l -and $l -match 'serial=([0-9-]+)') { $ser = $Matches[1] } } }
Write-Host "locmitt serial: $ser"
if (-not $ser) { Write-Host '✖ Locmitt 방장이 일련번호를 찍지 않았습니다'; Get-Content lm-host.txt, lm-host-err.txt -Encoding utf8; $bad++ }
else {
  foreach ($n in @('LmGuest', 'LmGuest2')) { (Get-Content "$n\main.jb" -Encoding utf8) -replace '1-6383', $ser | Set-Content "$n\main.jb" -Encoding utf8 }
  $g1 = Start-Process cmd -ArgumentList '/c', 'dist\bin\jdh.exe run LmGuest < NUL' -RedirectStandardOutput lm-g1.txt -RedirectStandardError lm-g1-err.txt -PassThru -WindowStyle Hidden
  Start-Sleep -Milliseconds 1500
  $g2 = cmd /c "dist\bin\jdh.exe run LmGuest2 < NUL 2>&1"
  if (-not $g1.WaitForExit(30000)) { $g1.Kill() }; if (-not $lh.WaitForExit(30000)) { $lh.Kill(); Write-Host '✖ Locmitt 방장이 끝나지 않았습니다'; $bad++ }
  $ho = Get-Content lm-host.txt -Encoding utf8; $g1o = Get-Content lm-g1.txt -Encoding utf8; $ho; $g1o; $g2
  foreach ($e in @('host got join from=2 v=0', 'host got join from=3 v=0', 'host got msg from=2 v=[1,"two",3.5]', 'host got msg from=3 v=[1,"two",3.5]', 'host count=3 peers=[1,2,3]', 'host done on=0')) { if ($ho -notcontains $e) { Write-Host "✖ 없음 (Locmitt 방장): $e"; $bad++ } }
  foreach ($e in @('guest me=2 on=1 count=2', 'guest got msg from=1 v="hi 2"', 'guest got join from=3 v=0', 'guest got msg from=3 v=[1,"two",3.5]', 'guest got end from=0 v=0', 'guest done on=0')) { if ($g1o -notcontains $e) { Write-Host "✖ 없음 (Locmitt 참가자 1): $e"; $bad++ } }
  foreach ($e in @('guest me=3 on=1 count=3', 'guest got msg from=1 v="hi 3"', 'guest got msg from=1 v=["echo",[1,"two",3.5]]', 'guest got end from=0 v=0')) { if ($g2 -notcontains $e) { Write-Host "✖ 없음 (Locmitt 참가자 2): $e"; $bad++ } }
}
Remove-Item Env:JDH_LOCMITT_PIN
# Locmitt UPnP (EXE · 0.9.1a): 가짜 공유기 (tests/upnp_fake.js) 에 포트 열기 → 인터넷용 일련번호 lm.netSerial · 방을 닫으면 포트 닫기
dist\bin\jdh.exe new project UpGame > $null; Copy-Item tests\fixtures\lm-upnp-main.jb UpGame\main.jb -Force
$fk = Start-Process node -ArgumentList 'tests\upnp_fake.js', '7097', '198.51.100.7' -RedirectStandardOutput upnp-fake.txt -PassThru -WindowStyle Hidden; for ($w = 0; $w -lt 60; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7097); $tc.Close(); break } catch { Start-Sleep -Milliseconds 250 } }
$env:JDH_LOCMITT_UPNP = 'http://127.0.0.1:7097/desc.xml'
$uo = cmd /c "dist\bin\jdh.exe run UpGame < NUL 2>&1"; $uo
Remove-Item Env:JDH_LOCMITT_UPNP; Start-Sleep -Milliseconds 500; Stop-Process -Id $fk.Id -Force -ErrorAction SilentlyContinue
$fo = Get-Content upnp-fake.txt -Encoding utf8; $fo
if (-not ($uo | Where-Object { "$_" -match '^net serial=\d[\d-]{12,19}$' })) { Write-Host '✖ Locmitt 인터넷용 일련번호 (UPnP) 가 없습니다'; $bad++ }
if ($uo -notcontains 'net after leave=[]') { Write-Host '✖ 방을 닫은 뒤에도 인터넷용 일련번호가 남았습니다'; $bad++ }
if (-not ($fo | Where-Object { "$_" -match '^soap AddPortMapping TCP 7350 -> \d+\.\d+\.\d+\.\d+:7350' })) { Write-Host '✖ 공유기에 포트를 열지 않았습니다'; $bad++ }
if (-not ($fo | Where-Object { "$_" -match '^soap DeletePortMapping 7350' })) { Write-Host '✖ 공유기의 포트를 닫지 않았습니다'; $bad++ }
# PortBreaker (0.9.2): jdh port 진단 · 열기 · 목록 · 닫기 · --hold (띄운 쪽이 끝나면 닫음) — 가짜 공유기 (upnp_fake.js) + 가짜 STUN (stun_fake.js)
#   서버 자동 열기: serverSettings.json "upnp": true → zer.start 가 열고 zer.disconnect · 끝날 때 닫음 (jb) · node 도우미는 jdh port open --hold 를 띄움
$fk = Start-Process node -ArgumentList 'tests\upnp_fake.js', '7096', '198.51.100.7' -RedirectStandardOutput pb-fake.txt -PassThru -WindowStyle Hidden; for ($w = 0; $w -lt 60; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7096); $tc.Close(); break } catch { Start-Sleep -Milliseconds 250 } }
$sf = Start-Process node -ArgumentList 'tests\stun_fake.js', '3479', '198.51.100.7' -PassThru -WindowStyle Hidden; Start-Sleep -Milliseconds 800
$env:JDH_UPNP = 'http://127.0.0.1:7096/desc.xml'; $env:JDH_PORT_STUN = '127.0.0.1:3479'
$pc = cmd /c "dist\bin\jdh.exe port 7400 2>&1"; $pc
if (-not ($pc | Where-Object { "$_" -match 'STUN\)\s+198\.51\.100\.7' })) { Write-Host '✖ PortBreaker 진단: 공인 주소 (STUN) 가 없습니다'; $bad++ }
if (-not ($pc | Where-Object { "$_" -like '*jdh port open 7400*' })) { Write-Host '✖ PortBreaker 진단: 포워딩할 수 있다는 결론이 없습니다'; $bad++ }
# 따로 받는 PortBreaker.exe — 같은 진단 · 메뉴 (인자 없이: 포트 → 진단 → 끝)
# (0.10.2) PortBreaker.exe 는 창 프로그램 — 명령줄 글은 출력을 파일로 받아 확인 · 메뉴 = PB_CONSOLE=1
function PbRun([string[]]$a, [string]$inp) {
  $o = "$PWD\pb-out.txt"; $e = "$PWD\pb-err.txt"; $p = @{ FilePath = 'dist\bin\PortBreaker.exe'; Wait = $true; NoNewWindow = $true; RedirectStandardOutput = $o; RedirectStandardError = $e }
  if ($a) { $p.ArgumentList = $a }
  if ($inp) { Set-Content "$PWD\pb-in.txt" $inp -NoNewline -Encoding ascii; $p.RedirectStandardInput = "$PWD\pb-in.txt" }
  Start-Process @p; Get-Content $o, $e -Encoding utf8 }
$ps = PbRun @('7400'); $ps
if (-not ($ps | Where-Object { "$_" -like '*PortBreaker open 7400*' })) { Write-Host '✖ PortBreaker.exe 진단 결론이 없습니다'; $bad++ }
$env:PB_CONSOLE = '1'; $pm = PbRun $null "7401`n1`n1`n0`n"; Remove-Item Env:PB_CONSOLE; $pm | Select-Object -Last 12
if (-not ($pm | Where-Object { "$_" -like '*PortBreaker open 7401*' })) { Write-Host '✖ PortBreaker.exe 메뉴 진단이 없습니다'; $bad++ }
$po = cmd /c "dist\bin\jdh.exe port open 7400 2>&1"; $po
$pl = cmd /c "dist\bin\jdh.exe port list 2>&1"; $pl
if (-not ($pl | Where-Object { "$_" -match '★ TCP\s+7400 → ' })) { Write-Host '✖ PortBreaker 목록에 연 포트 (★ TCP 7400) 가 없습니다'; $bad++ }
if (-not ($pl | Where-Object { "$_" -match 'UDP\s+3074 → 192\.168\.0\.77:3074' })) { Write-Host '✖ PortBreaker 목록에 다른 기기의 포트가 없습니다'; $bad++ }
$pc2 = cmd /c "dist\bin\jdh.exe port 7400 2>&1"; if (-not ($pc2 | Where-Object { "$_" -like '*ws://198.51.100.7:7400*' })) { $pc2; Write-Host '✖ PortBreaker 진단: 열린 포트를 알아보지 못했습니다'; $bad++ }
$pz = cmd /c "dist\bin\jdh.exe port close 7400 2>&1"; $pz
$env:JDH_EXE = "$PWD\dist\bin\jdh.exe"
node -e "const c=require('child_process').spawn(process.env.JDH_EXE,['port','open','7401','--hold'],{stdio:['pipe','inherit','inherit']});setTimeout(()=>c.stdin.end(),2000);c.on('exit',k=>process.exit(k))"
dist\bin\jdh.exe new project PbSrv > $null; Copy-Item tests\fixtures\pb-srv-main.jb PbSrv\main.jb -Force
Set-Content PbSrv\serverSettings.json '{"port": 7402, "host": "0.0.0.0", "upnp": true}' -Encoding utf8
$ps = cmd /c "dist\bin\jdh.exe run PbSrv < NUL 2>&1"; $ps
if (-not ($ps | Where-Object { "$_" -like '*PortBreaker*7402*ws://198.51.100.7:7402*' })) { Write-Host '✖ 서버 "upnp": true 가 공유기에 포트를 열지 않았습니다'; $bad++ }
if ($ps -notcontains 'pb end') { Write-Host '✖ PortBreaker 서버 시험이 끝까지 돌지 않았습니다'; $bad++ }
New-Item -ItemType Directory PbNode > $null; Copy-Item sdk\bridge\jdh_bridge.js PbNode\; Set-Content PbNode\project.jbs "jbs 1`nname = PbNode`nmain = server.js`n" -Encoding utf8
Set-Content PbNode\serverSettings.json '{"port": 7403, "host": "0.0.0.0", "upnp": true}' -Encoding utf8
Push-Location PbNode; node -e "require('./jdh_bridge').serve(); setTimeout(() => process.exit(0), 3000)"; Pop-Location
for ($w = 0; $w -lt 60 -and -not (Select-String -Path pb-fake.txt -Pattern '^soap DeletePortMapping 7403 ' -Quiet); $w++) { Start-Sleep -Milliseconds 250 }   # --hold 가 닫을 때까지 (최대 15초)
Remove-Item Env:JDH_UPNP, Env:JDH_PORT_STUN, Env:JDH_EXE; Stop-Process -Id $fk.Id, $sf.Id -Force -ErrorAction SilentlyContinue
$pf = Get-Content pb-fake.txt -Encoding utf8; $pf
foreach ($e in @(@('7400', 1, 1), @('7401', 1, 1), @('7402', 2, 2), @('7403', 1, 1))) {
  $na = @($pf | Where-Object { "$_" -match "^soap AddPortMapping TCP $($e[0]) -> " }).Count; $nd = @($pf | Where-Object { "$_" -match "^soap DeletePortMapping $($e[0]) " }).Count
  if ($na -ne $e[1] -or $nd -ne $e[2]) { Write-Host "✖ PortBreaker 포트 $($e[0]): 열기 $na 번 · 닫기 $nd 번 (바란 것 $($e[1]) · $($e[2]))"; $bad++ }
}
if (-not ($pf | Where-Object { "$_" -like '*TCP 7402 -> *desc=JawBreaker:PbSrv' })) { Write-Host '✖ 서버가 연 포트의 이름 (JawBreaker:프로젝트) 이 다릅니다'; $bad++ }
# Locmitt 짧은 코드 (공개 중계 대신 시험용 MQTT 중계 tests/locmitt_relay.js · WebRTC = libdatachannel): 방장 lm.offer → 참가자 lm.answer (답신) → 방장 lm.accept — 코드 · 답신은 시험용 상자 (tests/locmitt_box.js) 로
foreach ($n in @('LmCodeH', 'LmCodeG')) { dist\bin\jdh.exe new project $n > $null; Set-Content "$n\project.jbs" "jbs 1`nname = LmCode`nmain = main.jb`n" -Encoding utf8 }
Copy-Item tests\fixtures\lm-code-host-main.jb LmCodeH\main.jb -Force; Copy-Item tests\fixtures\lm-code-guest-main.jb LmCodeG\main.jb -Force
$rl = Start-Process node -ArgumentList 'tests\locmitt_relay.js', '7098' -PassThru -WindowStyle Hidden; $env:JDH_LOCMITT_RELAY = 'ws://127.0.0.1:7098/mqtt'
$bx = Start-Process node -ArgumentList 'tests\locmitt_box.js', '7099' -PassThru -WindowStyle Hidden; for ($w = 0; $w -lt 60; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7099); $tc.Close(); break } catch { Start-Sleep -Milliseconds 250 } }
# 둘 다 처음에는 실행기를 컴파일함 (WebRTC 를 붙임 · 1 ~ 2분) — 참가자는 코드가 올 때까지 상자를 봄
$ch = Start-Process cmd -ArgumentList '/c', 'dist\bin\jdh.exe run LmCodeH < NUL' -RedirectStandardOutput lm-codeh.txt -RedirectStandardError lm-codeh-err.txt -PassThru -WindowStyle Hidden
$cgp = Start-Process cmd -ArgumentList '/c', 'dist\bin\jdh.exe run LmCodeG < NUL' -RedirectStandardOutput lm-codeg.txt -RedirectStandardError lm-codeg-err.txt -PassThru -WindowStyle Hidden
if (-not $cgp.WaitForExit(400000)) { & taskkill /PID $cgp.Id /T /F > $null 2>&1; Write-Host '✖ Locmitt 코드 교환 참가자가 끝나지 않았습니다'; $bad++ }
if (-not $ch.WaitForExit(60000)) { & taskkill /PID $ch.Id /T /F > $null 2>&1; Write-Host '✖ Locmitt 코드 교환 방장이 끝나지 않았습니다'; $bad++ }
Stop-Process -Id $bx.Id -Force -ErrorAction SilentlyContinue; Stop-Process -Id $rl.Id -Force -ErrorAction SilentlyContinue; Remove-Item Env:JDH_LOCMITT_RELAY
$cho = Get-Content lm-codeh.txt -Encoding utf8; $cg = Get-Content lm-codeg.txt -Encoding utf8; $cho; Get-Content lm-codeh-err.txt -Encoding utf8; $cg; Get-Content lm-codeg-err.txt -Encoding utf8
foreach ($e in @('host code len=12 same=1 isHost=1 serial=[]', 'host got knock len=7', 'host reply same=1', 'host got join from=2', 'host got msg from=2 v=["hello",7]', 'host count=2', 'host done')) { if ($cho -notcontains $e) { Write-Host "✖ 없음 (Locmitt 짧은 코드 방장): $e"; $bad++ } }
foreach ($e in @('guest reply len=7 on=0', 'guest me=2 count=2 on=1', 'guest got msg from=1 v="pong"', 'guest got end')) { if ($cg -notcontains $e) { Write-Host "✖ 없음 (Locmitt 짧은 코드 참가자): $e"; $bad++ } }
# 진짜 공개 중계 (broker.emqx.io · hivemq · mosquitto) 로도 한 번 — 남의 서버라 실패해도 CI 를 멈추지 않고 ⚠ 만
$bx = Start-Process node -ArgumentList 'tests\locmitt_box.js', '7099' -PassThru -WindowStyle Hidden; for ($w = 0; $w -lt 60; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7099); $tc.Close(); break } catch { Start-Sleep -Milliseconds 250 } }
$ch = Start-Process cmd -ArgumentList '/c', 'dist\bin\jdh.exe run LmCodeH < NUL' -RedirectStandardOutput lm-codeh2.txt -RedirectStandardError lm-codeh2-err.txt -PassThru -WindowStyle Hidden
$cgp = Start-Process cmd -ArgumentList '/c', 'dist\bin\jdh.exe run LmCodeG < NUL' -RedirectStandardOutput lm-codeg2.txt -RedirectStandardError lm-codeg2-err.txt -PassThru -WindowStyle Hidden
if (-not $cgp.WaitForExit(90000)) { & taskkill /PID $cgp.Id /T /F > $null 2>&1 }; if (-not $ch.WaitForExit(20000)) { & taskkill /PID $ch.Id /T /F > $null 2>&1 }
Stop-Process -Id $bx.Id -Force -ErrorAction SilentlyContinue
$p1 = Get-Content lm-codeh2.txt -Encoding utf8; $p2 = Get-Content lm-codeg2.txt -Encoding utf8; $p1; $p2; Get-Content lm-codeg2-err.txt, lm-codeh2-err.txt -Encoding utf8
if (($p1 -contains 'host got join from=2') -and ($p2 -contains 'guest got msg from=1 v="pong"')) { Write-Host 'locmitt public relay: ok' } else { Write-Host '⚠ 공개 중계로는 이어지지 않았습니다 (남의 서버 · CI 는 계속)' }
if ($bad) { exit 1 }
exit 0
