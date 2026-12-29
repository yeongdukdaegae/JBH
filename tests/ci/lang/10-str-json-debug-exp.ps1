# 문자열 · JSON 함수 · 오류 처리 (deBug) · 디버거 (--debug) · 저장 (Store) · 서버 타이머 시험 (joinStr · toJson · fromJson · urlEncode · urlDecode · base64 · fromBase64 · sha256Str · randomToken — 웹 시험과 같은 줄)
# (CI 개편: 이 큰 단계를 넷으로 나눔 — 앞 조각이 정한 환경 변수는 머리에 그대로)
$env:JDH_HOME = ''
dist\bin\jdh.exe new project StrJson; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\strjson-main.jb StrJson\main.jb -Force
$out = cmd /c "dist\bin\jdh.exe run StrJson < NUL 2>&1"; $out
$expect = @('join=a|1|2.5', 'json=[1,"x",[2,3]]', 'from=[["name", "lee"], ["lv", 3], ["ok", 1], ["tags", ["a", "b"]]] name=lee lv=3', 'one=[5]', 'url=a%20b%26c%3D%ED%95%9C back=a b&c=한 bad=%zz%', 'b64=aGkg7ZWc6riA back=hi 한글 bad=[]', 'sha=ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad', 'empty=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855', 'tok=16 0')
$bad = 0; foreach ($e in $expect) { if ($out -notcontains $e) { Write-Host "✖ 없음: $e"; $bad++ } }
if ($bad) { exit 1 }
# 오류 처리 (jaw.deBug · id.bug… · termDebug · throw): 웹 시험과 같은 줄
dist\bin\jdh.exe new project DebugGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\debug-main.jb DebugGame\main.jb -Force; foreach ($n in @('debug-bad.jb', 'debug-idx.jb', 'debug-loop.jb')) { Copy-Item "tests\fixtures\$n" "DebugGame\$n" -Force }
$do = cmd /c "dist\bin\jdh.exe run DebugGame < NUL 2>&1"; $do
foreach ($e in @('bad on=1 line=4 file=debug-bad.jb msg=일부러 낸 오류 running=0', 'idx on=1 line=5', 'loop running=1 on=0', 'after term running=0 on=0 msg=[]', 'main still alive')) { if ($do -notcontains $e) { Write-Host "✖ 없음: $e"; $bad++ } }
# 시범적 기능 (runtime/src/exp.h · 설정 「중요 설정」 하나로): 꺼지면 (JDH_EXPERIMENTAL=0) 표시된 명령은 켜거나 지우라는 검사 오류 · 켜면 통과 · 설정 파일 (dev-settings experimental=) 을 jdh 가 읽음
dist\bin\jdh.exe new project ExpGame > $null; if ($LASTEXITCODE) { exit 1 }
[IO.File]::WriteAllText("$PWD\ExpGame\main.jb", "Use jawbreaker call jaw;`nrun{`n    jaw.wait(10);`n    print(`"exp ok`");`n}`n")
$env:JDH_EXP_MARK = 'jawbreaker.wait'
$env:JDH_EXPERIMENTAL = '0'; $xo = cmd /c "dist\bin\jdh.exe run ExpGame < NUL 2>&1"; $xc = $LASTEXITCODE
if ($xc -eq 0 -or -not ($xo -match '시범적 기능입니다')) { Write-Host "✖ 시범적 기능이 꺼졌는데 막지 않음 ($xc): $xo"; $bad++ }
$env:JDH_EXPERIMENTAL = '1'; $xo = cmd /c "dist\bin\jdh.exe run ExpGame < NUL 2>&1"; if ($LASTEXITCODE -ne 0) { Write-Host "✖ 시범적 기능을 켰는데 실패: $xo"; $bad++ }
Remove-Item Env:JDH_EXPERIMENTAL
$ds = "$env:APPDATA\JDH\dev-settings.txt"; $dsOld = if (Test-Path $ds) { Get-Content $ds -Raw } else { $null }; New-Item -ItemType Directory -Force "$env:APPDATA\JDH" | Out-Null
Set-Content $ds "experimental=0" -Encoding ascii; $xo = cmd /c "dist\bin\jdh.exe run ExpGame < NUL 2>&1"; if ($LASTEXITCODE -eq 0) { Write-Host '✖ 설정 experimental=0 인데 막지 않음'; $bad++ }
Set-Content $ds "experimental=1" -Encoding ascii; $xo = cmd /c "dist\bin\jdh.exe run ExpGame < NUL 2>&1"; if ($LASTEXITCODE -ne 0) { Write-Host "✖ 설정 experimental=1 인데 실패: $xo"; $bad++ }
if ($null -ne $dsOld) { Set-Content $ds $dsOld -NoNewline } else { Remove-Item $ds }
Remove-Item Env:JDH_EXP_MARK
# 실행 오류: run 안의 오류는 ✖ 줄만 내고 그 run 만 끝 · 다른 run 은 계속 · 끝나면 종료 코드 1 (wasm 판도 같은 줄 — runtime/wasm/cmp.sh)
dist\bin\jdh.exe new project RunErrGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\runerr-main.jb RunErrGame\main.jb -Force
$re = cmd /c "dist\bin\jdh.exe run RunErrGame < NUL 2>&1"; $rec = $LASTEXITCODE; $re
foreach ($e in @('a before', '✖ main.jb:8  리스트 번호 5 이(가) 범위(1~2)를 벗어났습니다', '✖ main.jb:13  b 일부러', 'c tick 3', 'c done')) { if ($re -notcontains $e) { Write-Host "✖ 없음 (실행 오류): $e"; $bad++ } }
if ($re -contains 'a never') { Write-Host '✖ 오류가 난 run 이 계속됨'; $bad++ }
if ($rec -ne 1) { Write-Host "✖ 실행 오류가 있었는데 종료 코드가 $rec"; $bad++ }
# 이 run 만 끝 (jaw.terminateThis · 0.9.3b): 함수 · 값 함수 안에서도 그 run 만 · 다른 run 은 계속 · 종료 코드 0 (wasm 판도 같은 줄 — runtime/wasm/cmp.sh)
dist\bin\jdh.exe new project TermThis; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\termthis-main.jb TermThis\main.jb -Force
$tt = cmd /c "dist\bin\jdh.exe run TermThis < NUL 2>&1"; $ttc = $LASTEXITCODE; $tt
foreach ($e in @('a 3', 'b n=3', 'b v=1', 'c alive')) { if ($tt -notcontains $e) { Write-Host "✖ 없음 (terminateThis): $e"; $bad++ } }
foreach ($e in @('a 4', 'a never', 'b never')) { if ($tt -contains $e) { Write-Host "✖ 끝나야 할 run 이 계속됨: $e"; $bad++ } }
if ($ttc -ne 0) { Write-Host "✖ terminateThis 뒤 종료 코드가 $ttc"; $bad++ }
# 시간대 (jaw.timeSetUtc · jaw.nowUtc · 0.9.1): 정한 시차의 시 · 분이 nowTime 으로 셈한 것과 같음 · 범위 밖은 오류 (wasm 판도 같은 줄 — runtime/wasm/cmp.sh)
dist\bin\jdh.exe new project UtcGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\utc-main.jb UtcGame\main.jb -Force
$uo = cmd /c "dist\bin\jdh.exe run UtcGame < NUL 2>&1"; $uo
foreach ($e in @('set utc=9 hour ok=1', 'half utc=-3.5 minute ok=1 hour ok=1', '✖ main.jb:17  시차는 -14 ~ 14 시간입니다 (받은 값: 20)')) { if ($uo -notcontains $e) { Write-Host "✖ 없음 (시간대): $e"; $bad++ } }
if (-not ($uo | Where-Object { "$_" -match '^local utc=.* hour ok=1$' })) { Write-Host '✖ 이 컴퓨터의 시간대 (jaw.nowUtc)'; $bad++ }
# 클립보드 (jaw.copyText · jaw.pasteText · 0.9.1): 넣은 글자를 그대로 다시 읽음 · Windows 의 클립보드에도 들어감 (Get-Clipboard)
dist\bin\jdh.exe new project ClipGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\clip-main.jb ClipGame\main.jb -Force
(Get-Content ClipGame\main.jb -Encoding utf8) -replace '    jaw.copyText\(""\);', '    jaw.copyText("ci-clip-ok");' -replace 'clip empty=" \+ \(got == ""\)', 'clip ci=" + (got == "ci-clip-ok")' | Set-Content ClipGame\main.jb -Encoding utf8
$co = cmd /c "dist\bin\jdh.exe run ClipGame < NUL 2>&1"; $co
foreach ($e in @('clip same=1 len=15', 'clip ci=1')) { if ($co -notcontains $e) { Write-Host "✖ 없음 (클립보드): $e"; $bad++ } }
$gc = Get-Clipboard; Write-Host "Get-Clipboard: $gc"; if ("$gc" -ne 'ci-clip-ok') { Write-Host '✖ Windows 클립보드에 들어가지 않았습니다'; $bad++ }
# 운영체제 알림 (jaw.setAlert · clearAlert): 지금 · 예약 · 예약 없앰 — 알림 서비스가 없는 컴퓨터도 있어 뜨는지는 경고로만 · 멈추지 않는지는 꼭
dist\bin\jdh.exe new project AlertGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\alert-main.jb AlertGame\main.jb -Force
$env:JDH_ALERTLOG = '1'; $ao = cmd /c "dist\bin\jdh.exe run AlertGame < NUL 2>&1"; $ax = $LASTEXITCODE; Remove-Item Env:JDH_ALERTLOG; $ao
if ($ax -or $ao -notcontains 'alert ok') { Write-Host "✖ 운영체제 알림 (끝 코드 $ax)"; $bad++ }
foreach ($e in @('[alert] 1500 1', '[alert] scheduled 1', '[alert] 0 1', '[alert] 2500 1')) { if ($ao -notcontains $e) { Write-Host "::warning::Windows 알림: $e 없음" } }
# 글자 입력 (jaw.textInput · 0.9.1a): --keys 의 text@ (입력기 대신) · Enter · setInput 으로 비움 · Enter 뒤 친 것 (late) 은 받지 않음
dist\bin\jdh.exe new project TextIn; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\textin-main.jb TextIn\main.jb -Force
$env:SDL_VIDEODRIVER = 'dummy'; cmd /c "dist\bin\jdh.exe run TextIn < NUL > NUL 2>&1"
$ti = cmd /c "TextIn\build\jdh\run\TextIn.exe --no-box --keys `"300:text@hello:d,600:enter:d,650:enter:u,700:text@late:d`" 2>&1"; $ti
foreach ($e in @('input done=1 text=hello', 'input cleared=[] done=0')) { if ($ti -notcontains $e) { Write-Host "✖ 없음 (글자 입력): $e"; $bad++ } }
# 휠 · 손가락 (can.Wheel · TouchCount · Touch1X … · 0.9.3): --keys 의 wheel@ · touch@ · tmove@
dist\bin\jdh.exe new project TouchGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\touch-main.jb TouchGame\main.jb -Force
cmd /c "dist\bin\jdh.exe run TouchGame < NUL > NUL 2>&1"
$tc = cmd /c "TouchGame\build\jdh\run\TouchGame.exe --no-box --keys `"300:wheel@2.5:d,500:touch@1;-50;0:d,550:touch@2;50;20:d,800:tmove@1;-100;0:d,1000:touch@1;-100;0:u,1200:touch@2;50;20:u`" 2>&1"; $tc
foreach ($e in @('wheel=2.5', 'touch n=2 a=-50,0 b=50,20', 'touch move a=-100 gap=151', 'touch up n=1 first=50,20 second=0', 'touch end n=0')) { if ($tc -notcontains $e) { Write-Host "✖ 없음 (휠 · 손가락): $e"; $bad++ } }
if ($bad) { exit 1 }
exit 0
