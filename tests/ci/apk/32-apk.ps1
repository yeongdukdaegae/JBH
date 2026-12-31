# APK 시험 (jdh build apk — Android SDK 의 apksigner 로 서명 v2 검사 · aapt 로 manifest 확인 · 서명 키는 CNG 로 만든 PKCS#8)
$env:JDH_HOME = ''; $env:JDH_APK_KEY = "$PWD\apk-key-test.json"
[Console]::OutputEncoding = [Text.Encoding]::UTF8
# APK 실행기를 소스 (runtime/apk/src · Java) 에서 다시 만듦 — javac + d8 → SDK 의 apk/apk-tpl.json (저장소의 editor/native/apk-tpl.json 도 이 dex 로 맞춤: 아래 DEXL 줄)
$plat = (Get-ChildItem "$env:ANDROID_HOME\platforms" -Directory | Where-Object { Test-Path "$($_.FullName)\android.jar" } | Sort-Object { [int]($_.Name -replace '[^0-9]', '') } | Select-Object -Last 1).FullName
$bt0 = (Get-ChildItem "$env:ANDROID_HOME\build-tools" -Directory | Sort-Object { [version]($_.Name -replace '[^0-9.]', '') } | Select-Object -Last 1).FullName
if ($env:JAVA_HOME_17_X64) { $env:JAVA_HOME = $env:JAVA_HOME_17_X64; $env:PATH = "$env:JAVA_HOME\bin;$env:PATH" }   # d8 은 Java 11 이상
Write-Host "android.jar: $plat · d8: $bt0 · java: $env:JAVA_HOME"
python runtime\apk\build.py "$plat\android.jar" "$bt0\d8.bat" editor\native\apk-tpl.json dist\sdk\apk\apk-tpl.json; if ($LASTEXITCODE) { Write-Host '✖ APK 실행기를 만들지 못했습니다'; exit 1 }
$dx = (Get-Content dist\sdk\apk\apk-tpl.json -Raw | ConvertFrom-Json).dex
for ($i = 0; $i -lt $dx.Length; $i += 8000) { Write-Host ("DEXL " + $dx.Substring($i, [Math]::Min(8000, $dx.Length - $i))) }
dist\bin\jdh.exe new project ApkGame; if ($LASTEXITCODE) { exit 1 }
dist\bin\jdh.exe build apk ApkGame -o ApkGame.apk --label '시험 게임' --pkg com.jawbreaker.citest --version-code 5 --version-name 1.5 --orientation landscape; if ($LASTEXITCODE) { exit 1 }
dist\bin\jdh.exe build apk ApkGame -o ApkGame2.apk; if ($LASTEXITCODE) { exit 1 }
$bt = (Get-ChildItem "$env:ANDROID_HOME\build-tools" -Directory | Sort-Object { [version]($_.Name -replace '[^0-9.]', '') } | Select-Object -Last 1).FullName
Write-Host "build-tools: $bt"
$v = & "$bt\apksigner.bat" verify --verbose --min-sdk-version 24 ApkGame.apk 2>&1; $v | ForEach-Object { Write-Host "  $_" }
$bad = 0
if (-not ($v | Where-Object { "$_" -match 'Verified using v2 scheme \(APK Signature Scheme v2\): true' })) { Write-Host '✖ 서명 v2 검사 실패'; $bad++ }
$bd = & "$bt\aapt.exe" dump badging ApkGame.apk 2>&1; $bd | Select-Object -First 8 | ForEach-Object { Write-Host "  $_" }
if (-not ($bd | Where-Object { "$_" -match "package: name='com.jawbreaker.citest' versionCode='5' versionName='1.5'" })) { Write-Host '✖ manifest (패키지 · 버전) 가 다릅니다'; $bad++ }
if (-not ($bd | Where-Object { "$_" -match "application-label:'시험 게임'" })) { Write-Host '✖ 앱 이름이 다릅니다'; $bad++ }
& "$bt\apksigner.bat" verify ApkGame2.apk; if ($LASTEXITCODE) { Write-Host '✖ 두 번째 APK (같은 키) 서명 검사 실패'; $bad++ }
# 서명 키 = PKCS#8 (웹 판의 키 파일과 같은 꼴: SEQ · INTEGER 0 · SEQ { rsaEncryption })
$k = Get-Content apk-key-test.json -Raw | ConvertFrom-Json; $p8 = [Convert]::FromBase64String($k.pkcs8)
$hex = ($p8[0..25] | ForEach-Object { $_.ToString('x2') }) -join ''
Write-Host "pkcs8: $hex"
if ($hex -notmatch '^3082....020100300d06092a864886f70d0101010500') { Write-Host '✖ 서명 키가 PKCS#8 이 아닙니다'; $bad++ }
# zer.connect 를 쓰는 게임 = INTERNET 권한 + ws:// 허용 (usesCleartextTraffic) · 안 쓰는 게임 (ApkGame) 은 없음
dist\bin\jdh.exe new project ApkNet; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\host-client-main.jb ApkNet\main.jb -Force
dist\bin\jdh.exe build apk ApkNet -o ApkNet.apk; if ($LASTEXITCODE) { exit 1 }
$bn = & "$bt\aapt.exe" dump badging ApkNet.apk 2>&1
if (-not ($bn | Where-Object { "$_" -match "uses-permission: name='android.permission.INTERNET'" })) { Write-Host '✖ zer.connect 를 쓰는데 INTERNET 권한이 없습니다'; $bad++ }
$xt = & "$bt\aapt.exe" dump xmltree ApkNet.apk AndroidManifest.xml 2>&1; $xt | Select-String 'Cleartext' | ForEach-Object { Write-Host "  $_" }
if (-not ($xt | Where-Object { "$_" -match 'usesCleartextTraffic.*=\(type 0x12\)0xffffffff' })) { Write-Host '✖ usesCleartextTraffic 가 없습니다'; $bad++ }
if ($bd | Where-Object { "$_" -match 'android.permission.INTERNET' }) { Write-Host '✖ zer.connect 를 안 쓰는 게임에 INTERNET 권한이 있습니다'; $bad++ }
& "$bt\apksigner.bat" verify ApkNet.apk; if ($LASTEXITCODE) { Write-Host '✖ ApkNet 서명 검사 실패'; $bad++ }
# jaw.setAlert 를 쓰는 게임 = 알림 권한 + 받는 쪽 (Alert) · 안 쓰는 게임은 없음
dist\bin\jdh.exe new project ApkAlert; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\alert-main.jb ApkAlert\main.jb -Force
dist\bin\jdh.exe build apk ApkAlert -o ApkAlert.apk; if ($LASTEXITCODE) { exit 1 }
$ba = & "$bt\aapt.exe" dump badging ApkAlert.apk 2>&1; $xa = & "$bt\aapt.exe" dump xmltree ApkAlert.apk AndroidManifest.xml 2>&1
foreach ($e in @('POST_NOTIFICATIONS', 'RECEIVE_BOOT_COMPLETED')) { if (-not ($ba | Where-Object { "$_" -match "uses-permission: name='android.permission.$e'" })) { Write-Host "✖ 알림 권한 없음: $e"; $bad++ } }
if (-not ($xa | Where-Object { "$_" -match 'E: receiver' })) { Write-Host '✖ manifest 에 알림 받는 쪽이 없습니다'; $bad++ }
if ($bd | Where-Object { "$_" -match 'POST_NOTIFICATIONS' }) { Write-Host '✖ 알림을 안 쓰는 게임에 알림 권한이 있습니다'; $bad++ }
& "$bt\apksigner.bat" verify ApkAlert.apk; if ($LASTEXITCODE) { Write-Host '✖ ApkAlert 서명 검사 실패'; $bad++ }
# Locmitt 을 쓰는 게임 = INTERNET 권한 · 실행기에 일련번호 방장 (JBLocmitt · Java WebSocket 서버) 이 들어 있음
dist\bin\jdh.exe new project ApkLm; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\lm-host-main.jb ApkLm\main.jb -Force
dist\bin\jdh.exe build apk ApkLm -o ApkLm.apk; if ($LASTEXITCODE) { exit 1 }
$bl = & "$bt\aapt.exe" dump badging ApkLm.apk 2>&1
if (-not ($bl | Where-Object { "$_" -match "uses-permission: name='android.permission.INTERNET'" })) { Write-Host '✖ Locmitt 을 쓰는데 INTERNET 권한이 없습니다'; $bad++ }
Add-Type -AssemblyName System.IO.Compression.FileSystem
$z = [IO.Compression.ZipFile]::OpenRead("$PWD\ApkLm.apk"); $de = $z.GetEntry('classes.dex'); $ms = New-Object IO.MemoryStream; $st = $de.Open(); $st.CopyTo($ms); $st.Close(); $z.Dispose()
$dt = [Text.Encoding]::ASCII.GetString($ms.ToArray())
foreach ($e in @('JBLocmitt', 'Lcom/jawbreaker/app/Locmitt;', 'JavascriptInterface', 'JBAlert', 'Lcom/jawbreaker/app/Alert;')) { if (-not $dt.Contains($e)) { Write-Host "✖ APK 실행기에 없음: $e"; $bad++ } }
& "$bt\apksigner.bat" verify ApkLm.apk; if ($LASTEXITCODE) { Write-Host '✖ ApkLm 서명 검사 실패'; $bad++ }
# Lite 를 안드로이드 앱으로 (--html · --editor) = HTML 하나 + 편집기 표시 (jbeditor.txt) · 실행기에 파일 고르기 · 저장 창 (Files · JBSave)
python lite\build.py; if ($LASTEXITCODE) { Write-Host '✖ Lite 를 만들지 못했습니다'; exit 1 }
dist\bin\jdh.exe build apk --html lite\out\JawBreaker-Lite.html --editor --label 'JawBreaker Lite' --pkg com.jawbreaker.lite --icon win\jdh.png -o JawBreaker-Lite.apk; if ($LASTEXITCODE) { Write-Host '✖ Lite APK 를 만들지 못했습니다'; exit 1 }
& "$bt\apksigner.bat" verify JawBreaker-Lite.apk; if ($LASTEXITCODE) { Write-Host '✖ Lite APK 서명 검사 실패'; $bad++ }
$bw = & "$bt\aapt.exe" dump badging JawBreaker-Lite.apk 2>&1
if (-not ($bw | Where-Object { "$_" -match "package: name='com.jawbreaker.lite'" })) { Write-Host '✖ Lite APK 패키지 이름이 다릅니다'; $bad++ }
$z = [IO.Compression.ZipFile]::OpenRead("$PWD\JawBreaker-Lite.apk"); $hasEd = $null -ne $z.GetEntry('assets/jbeditor.txt'); $hasIx = $null -ne $z.GetEntry('assets/index.html')
$de = $z.GetEntry('classes.dex'); $ms = New-Object IO.MemoryStream; $st = $de.Open(); $st.CopyTo($ms); $st.Close(); $z.Dispose()
if (-not ($hasEd -and $hasIx)) { Write-Host '✖ Lite APK 에 assets/index.html · jbeditor.txt 가 없습니다'; $bad++ }
$dt = [Text.Encoding]::ASCII.GetString($ms.ToArray())
foreach ($e in @('Lcom/jawbreaker/app/Files;', 'JBSave', 'onShowFileChooser')) { if (-not $dt.Contains($e)) { Write-Host "✖ APK 실행기에 없음: $e"; $bad++ } }
Write-Host ("Lite APK " + (Get-Item JawBreaker-Lite.apk).Length + " B")
# Google Play: API 36 · 게임 표시 · 뒤로 단추 새 방식 · AAB 를 구글의 bundletool 로 검사하고 APK 로 바꿔 봄 (APK 와 같은 앱인지)
if (-not ($bd | Where-Object { "$_" -match "targetSdkVersion:'36'" })) { Write-Host '✖ targetSdkVersion 이 36 이 아닙니다'; $bad++ }
$xm = & "$bt\aapt.exe" dump xmltree ApkGame.apk AndroidManifest.xml 2>&1
foreach ($e in @('appCategory\(0x01010545\)=\(type 0x10\)0x0', 'enableOnBackInvokedCallback\(0x0101066c\)=\(type 0x12\)0xffffffff')) { if (-not ($xm | Where-Object { "$_" -match $e })) { Write-Host "✖ manifest 에 없음: $e"; $bad++ } }
if (-not $dt.Contains('OnBackInvokedCallback')) { Write-Host '✖ APK 실행기에 뒤로 단추 새 방식이 없습니다'; $bad++ }
dist\bin\jdh.exe build aab ApkNet -o ApkNet.aab --label '시험 게임' --pkg com.jawbreaker.citest --version-code 6 --version-name 1.6 --orientation landscape; if ($LASTEXITCODE) { exit 1 }
Invoke-WebRequest https://github.com/google/bundletool/releases/download/1.18.3/bundletool-all-1.18.3.jar -OutFile bundletool.jar -MaximumRetryCount 4 -RetryIntervalSec 5
$js = & "$env:JAVA_HOME\bin\jarsigner.exe" "-J-Duser.language=en" -verify ApkNet.aab 2>&1
if (-not ($js | Where-Object { "$_" -match '^jar verified' })) { Write-Host '✖ AAB 서명 검사 실패'; $js | Write-Host; $bad++ }
java -jar bundletool.jar validate --bundle=ApkNet.aab; if ($LASTEXITCODE) { Write-Host '✖ bundletool 이 AAB 를 받지 않았습니다'; $bad++ }
java -jar bundletool.jar build-apks --bundle=ApkNet.aab --output=ApkNet.apks --mode=universal "--aapt2=$bt\aapt2.exe"; if ($LASTEXITCODE) { Write-Host '✖ AAB 에서 APK 를 만들지 못했습니다'; $bad++ }
Copy-Item ApkNet.apks ApkNetApks.zip; Expand-Archive ApkNetApks.zip ApkNetApks -Force
$bu = & "$bt\aapt.exe" dump badging ApkNetApks\universal.apk 2>&1; $bu | Select-Object -First 6 | ForEach-Object { Write-Host "  $_" }
foreach ($e in @("package: name='com.jawbreaker.citest' versionCode='6' versionName='1.6'", "application-label:'시험 게임'", "targetSdkVersion:'36'", "android.permission.INTERNET", "launchable-activity: name='com.jawbreaker.app.MainActivity'", "icon='res/drawable/icon.png'")) { if (-not ($bu | Where-Object { "$_".Contains($e) })) { Write-Host "✖ AAB 에서 나온 APK 에 없음: $e"; $bad++ } }
# 콘솔로 변환 (Windows 에서): 정식 이식용 묶음 · 스팀 덱 zip · devkitPro 가 없을 때의 안내
dist\bin\jdh.exe new project ConGame; if ($LASTEXITCODE) { exit 1 }
dist\bin\jdh.exe build port ConGame --console xbox -o ConPort.zip; if ($LASTEXITCODE) { Write-Host '✖ jdh build port 실패'; $bad++ } else {
  Expand-Archive ConPort.zip ConPort -Force; foreach ($f in 'CMakeLists.txt', 'README.md', 'assets\game.jbp', 'console\port_xbox.c', 'console\port_pc.c', 'engine\src\main.c', 'engine\src\render\r01a_font.c', 'engine\vendor\stb_image.h', 'engine\sdk\jdh.h', 'gen\jdh_ext_gen.c') { if (-not (Test-Path "ConPort\ConGame-xbox-port\$f")) { Write-Host "✖ 이식용 묶음에 $f 가 없습니다"; $bad++ } } }
dist\bin\jdh.exe build deck ConGame -o ConDeck.zip; if ($LASTEXITCODE -or -not (Test-Path ConDeck.zip)) { Write-Host '✖ jdh build deck 실패'; $bad++ }
$sw = dist\bin\jdh.exe build switch ConGame 2>&1 | Out-String; if ($sw -notmatch 'devkitPro 가 없습니다') { Write-Host "✖ devkitPro 안내가 없습니다: $sw"; $bad++ }
if ($bad) { exit 1 }
exit 0   # 위의 build switch 는 일부러 실패 (안내 확인) — 그 종료 코드 1 이 남지 않게
