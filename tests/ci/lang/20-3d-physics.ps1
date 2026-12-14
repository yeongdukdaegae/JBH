# 문자열 · JSON 함수 · 오류 처리 (deBug) · 디버거 (--debug) · 저장 (Store) · 서버 타이머 시험 (joinStr · toJson · fromJson · urlEncode · urlDecode · base64 · fromBase64 · sha256Str · randomToken — 웹 시험과 같은 줄)
# (CI 개편: 이 큰 단계를 넷으로 나눔 — 앞 조각이 정한 환경 변수는 머리에 그대로)
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'
$env:JDH_LOCMITT_PIN = '4095'; $env:JDH_LOCMITT_UPNP = 'http://127.0.0.1:7097/desc.xml'; $env:JDH_UPNP = 'http://127.0.0.1:7096/desc.xml'; $env:JDH_PORT_STUN = '127.0.0.1:3479'
$env:JDH_EXE = "$PWD\dist\bin\jdh.exe"; $env:JDH_LOCMITT_RELAY = 'ws://127.0.0.1:7098/mqtt'
$bad = 0
# 해상도 (dis.setResol · 0.9.1): 웹 시험과 같은 main.jb · 같은 줄
dist\bin\jdh.exe new project ResolGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\resol-main.jb ResolGame\main.jb -Force
$env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
$ro = cmd /c "dist\bin\jdh.exe run ResolGame < NUL 2>&1"; $ro
foreach ($e in @('resol short=360', 'resol back=1')) { if ($ro -notcontains $e) { Write-Host "✖ 없음 (해상도): $e"; $bad++ } }
# 다각형 텍스쳐 (0.9.2): 꼭짓점 4개 = 그 모양으로 찌그러짐 · 3개 = 그 모양으로 자름 — EXE 화면을 떠서 픽셀로 (가운데 = 화면 가운데 · 1 단위 = 짧은 쪽 / 720)
dist\bin\jdh.exe new project PlgTex > $null; Copy-Item tests\fixtures\plgtex-main.jb PlgTex\main.jb -Force; Copy-Item tests\fixtures\plgtex-grid.png PlgTex\grid.png -Force
dist\bin\jdh.exe build exe PlgTex -o PlgTex.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ 다각형 텍스쳐 EXE 를 만들지 못했습니다'; $bad++ }
$p = Start-Process .\PlgTex.exe -ArgumentList '--shot', 'plgtex.png', '--shot-at', '3000' -RedirectStandardOutput plgtex-out.txt -RedirectStandardError plgtex-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill() }
$po = Get-Content plgtex-out.txt -Encoding utf8; $po; Get-Content plgtex-err.txt -Encoding utf8
if ($po -notcontains 'plgtex ok tint=#ff8080') { Write-Host '✖ 없음 (다각형 텍스쳐): plgtex ok tint=#ff8080'; $bad++ }
if (Test-Path plgtex.png) {
  Add-Type -AssemblyName System.Drawing; $bm = [System.Drawing.Bitmap]::FromFile("$PWD\plgtex.png"); $u = [Math]::Min($bm.Width, $bm.Height) / 720
  function PX($x, $y) { $bm.GetPixel([int]($bm.Width / 2 + $x * $u), [int]($bm.Height / 2 - $y * $u)) }
  $a = PX -150 145; $b = PX -470 -140; $c = PX -545 -230; $d = PX -565 235
  "trap=$a tri=$b triOut=$c rectTopLeft=$d"
  if ($d.R -lt 150) { Write-Host "✖ mag.rotateTexture (90) 가 돌지 않았습니다: 왼쪽 위 = $d"; $bad++ }
  foreach ($q in @(@('사다리꼴 (꼭짓점 4개)', $a), @('삼각형 안 (꼭짓점 3개)', $b))) { $k = $q[1]; if (($k.R -gt 245 -and $k.G -gt 245 -and $k.B -gt 245) -or ($k.R + $k.G + $k.B -lt 30)) { Write-Host "✖ 다각형 텍스쳐가 입혀지지 않았습니다: $($q[0]) = $k"; $bad++ } }
  if ($c.R + $c.G + $c.B -gt 30) { Write-Host "✖ 삼각형 밖까지 그렸습니다 (자르기): $c"; $bad++ }
  $bm.Dispose()
} else { Write-Host '✖ 다각형 텍스쳐 화면을 저장하지 못했습니다 (plgtex.png)'; $bad++ }
# obJector (3D · 0.9.2): 큐브 면 · .obj (재질 · map_Kd) · 메쉬 · 복제 · Zpos · 3D 누르기 (--keys) — EXE 화면을 떠서 픽셀로 · DisPlayer 와 같이 쓰면 검사 오류
dist\bin\jdh.exe new project OjeGame > $null; Copy-Item tests\fixtures\oje-main.jb OjeGame\main.jb -Force
Copy-Item tests\fixtures\oje-torus.obj, tests\fixtures\oje-torus.mtl OjeGame\ -Force; Copy-Item tests\fixtures\plgtex-grid.png OjeGame\oje-grid.png -Force
dist\bin\jdh.exe build exe OjeGame -o OjeGame.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ obJector EXE 를 만들지 못했습니다'; $bad++ }
$p = Start-Process .\OjeGame.exe -ArgumentList '--keys', '700:click@70;-70:d,800:click@70;-70:u', '--shot', 'oje.png', '--shot-at', '3500' -RedirectStandardOutput oje-out.txt -RedirectStandardError oje-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill() }
$oo = Get-Content oje-out.txt -Encoding utf8; $oo; Get-Content oje-err.txt -Encoding utf8
foreach ($e in @('oje faces #ffffff #4080e0 #e08040 torus #ffffff #e63333', 'oje clone #4080e0 x=3 z=-2.5', 'oje button box_2=1')) { if ($oo -notcontains $e) { Write-Host "✖ 없음 (obJector): $e"; $bad++ } }
if (Test-Path oje.png) {
  Add-Type -AssemblyName System.Drawing; $bm = [System.Drawing.Bitmap]::FromFile("$PWD\oje.png"); $u = [Math]::Min($bm.Width, $bm.Height) / 720
  $k = $bm.GetPixel([int]($bm.Width / 2 + 70 * $u), [int]($bm.Height / 2 + 70 * $u)); "box_2 pixel=$k"
  if (-not ($k.B -gt $k.R * 2 -and $k.B -gt 50)) { Write-Host "✖ obJector 큐브의 x+ 면 (파랑) 이 그려지지 않았습니다: $k"; $bad++ }
  $bm.Dispose()
} else { Write-Host '✖ obJector 화면을 저장하지 못했습니다 (oje.png)'; $bad++ }
# GLManager (0.9.7): glm.setGL(); — 같은 obJector 시험이 GPU (OpenGL 3.3) 로든 원래 그리기로든 같은 결과 · --log 에 어느 쪽인지 남김 (CI 의 Windows 는 보통 GPU 없음 = 원래 그리기)
dist\bin\jdh.exe new project GlGame > $null; Copy-Item tests\fixtures\gl-main.jb GlGame\main.jb -Force
Copy-Item tests\fixtures\oje-torus.obj, tests\fixtures\oje-torus.mtl GlGame\ -Force; Copy-Item tests\fixtures\plgtex-grid.png GlGame\oje-grid.png -Force
dist\bin\jdh.exe build exe GlGame -o GlGame.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ GLManager EXE 를 만들지 못했습니다'; $bad++ }
$p = Start-Process .\GlGame.exe -ArgumentList '--log', '--keys', '700:click@70;-70:d,800:click@70;-70:u', '--shot', 'gl.png', '--shot-at', '3500' -RedirectStandardOutput gl-out.txt -RedirectStandardError gl-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill() }
$go = Get-Content gl-out.txt -Encoding utf8; $ge = @(Get-Content gl-err.txt -Encoding utf8); $go; $ge | Where-Object { "$_" -like '*GLManager*' }
foreach ($e in @('oje faces #ffffff #4080e0 #e08040 torus #ffffff #e63333', 'oje clone #4080e0 x=3 z=-2.5', 'oje button box_2=1')) { if ($go -notcontains $e) { Write-Host "✖ 없음 (GLManager): $e"; $bad++ } }
if (-not ($ge | Where-Object { "$_" -like '*GLManager:*' })) { Write-Host '✖ GLManager 가 --log 에 GPU / 원래 그리기 중 무엇인지 남기지 않았습니다'; $bad++ }
if (Test-Path gl.png) {
  Add-Type -AssemblyName System.Drawing; $bm = [System.Drawing.Bitmap]::FromFile("$PWD\gl.png"); $u = [Math]::Min($bm.Width, $bm.Height) / 720
  $k = $bm.GetPixel([int]($bm.Width / 2 + 70 * $u), [int]($bm.Height / 2 + 70 * $u)); "gl box_2 pixel=$k"
  if (-not ($k.B -gt $k.R * 2 -and $k.B -gt 50)) { Write-Host "✖ GLManager: 큐브의 x+ 면 (파랑) 이 그려지지 않았습니다: $k"; $bad++ }
  $bm.Dispose()
} else { Write-Host '✖ GLManager 화면을 저장하지 못했습니다 (gl.png)'; $bad++ }
# obJector 모델 형식 (0.9.6a): glTF (.gltf + .bin + data: 버퍼 · 마디 변환 · 띠 · 부채) · .glb (안에 든 PNG 텍스쳐) · STL (바이너리 · "solid" 머리) · PLY (ascii · 꼭짓점 색 평균) — 부분 색 · --log 의 개수 줄 · 화면 가운데 (glb 텍스쳐 = 초록)
dist\bin\jdh.exe new project MdlGame > $null; Copy-Item tests\fixtures\mdl-main.jb MdlGame\main.jb -Force
Copy-Item tests\fixtures\mdl-box.gltf, tests\fixtures\mdl-box.bin, tests\fixtures\mdl-tex.glb, tests\fixtures\mdl-cube.stl, tests\fixtures\mdl-tri.ply MdlGame\ -Force
dist\bin\jdh.exe build exe MdlGame -o MdlGame.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ 모델 형식 EXE 를 만들지 못했습니다'; $bad++ }
$p = Start-Process .\MdlGame.exe -ArgumentList '--log', '--shot', 'mdl.png', '--shot-at', '2000' -RedirectStandardOutput mdl-out.txt -RedirectStandardError mdl-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill() }
$mo = Get-Content mdl-out.txt -Encoding utf8; $me = @(Get-Content mdl-err.txt -Encoding utf8); $mo; $me | Where-Object { "$_" -like '*모델*' -or "$_" -like '*✖*' }
foreach ($e in @('mdl gltf #ff0000 #8080ff #ffff00', 'mdl glb #ffffff stl #ffffff ply #800080', 'mdl ok')) { if ($mo -notcontains $e) { Write-Host "✖ 없음 (모델 형식): $e"; $bad++ } }
foreach ($e in @("'mdl-box.gltf' — 꼭짓점 13 · 삼각형 7 · 부분 3", "'mdl-tex.glb' — 꼭짓점 4 · 삼각형 2 · 부분 1", "'mdl-cube.stl' — 꼭짓점 8 · 삼각형 12 · 부분 1", "'mdl-tri.ply' — 꼭짓점 5 · 삼각형 3 · 부분 1")) { if (-not ($me | Where-Object { "$_".EndsWith($e) })) { Write-Host "✖ 없음 (모델 형식 --log): $e"; $bad++ } }
if (Test-Path mdl.png) {
  Add-Type -AssemblyName System.Drawing; $bm = [System.Drawing.Bitmap]::FromFile("$PWD\mdl.png")
  $k = $bm.GetPixel([int]($bm.Width / 2), [int]($bm.Height / 2)); "glb center pixel=$k"
  if (-not ($k.G -gt 120 -and $k.R -lt 80 -and $k.B -lt 80)) { Write-Host "✖ glb 안의 텍스쳐 (초록) 가 입혀지지 않았습니다: $k"; $bad++ }
  $bm.Dispose()
} else { Write-Host '✖ 모델 형식 화면을 저장하지 못했습니다 (mdl.png)'; $bad++ }
# 장면마다 2D / 3D (Brothers Burst): 2D 장면 → 3D 장면 → 2D 로 돌아옴 · 3D 장면에서 dis · SeongBin 은 그 줄 오류 (jaw.deBug 로 잡음)
dist\bin\jdh.exe new project Scene23 > $null; Copy-Item tests\fixtures\scene23-main.jb Scene23\main.jb -Force; Copy-Item tests\fixtures\scene23-three.jb, tests\fixtures\scene23-bad.jb, tests\fixtures\scene23-seo.jb, tests\fixtures\scene23-ojebad.jb Scene23\ -Force
$so = cmd /c "dist\bin\jdh.exe run Scene23 < NUL 2>&1"; $so
foreach ($e in @('scene23 2d ok', 'scene23 3d ok', 'scene23 burst 0 0', 'scene23 burst2 1', 'scene23 now three', 'scene23 back menu 100')) { if ($so -notcontains $e) { Write-Host "✖ 없음 (장면 2D/3D): $e"; $bad++ } }
if (@($so | Where-Object { "$_" -like 'Brothers Burst*oje.setCube*' }).Count -ne 1) { Write-Host '✖ 2D 장면에서 oje 가 Brothers Burst 로 멈추지 않았습니다'; $bad++ }   # (0.10.2) 3D 장면의 dis · SeongBin 은 3D 위 2D 층 (오류 아님)
# wakppuBall (말랑함): 머티리얼 다섯째 칸 · 떨어져 부딪힘 · poke · 말랑하지 않은 것에 poke · 분할 9 = 그 줄 오류 · Use wakppuBall 없이 다섯째 칸 = 검사 오류
dist\bin\jdh.exe new project WakGame > $null; Copy-Item tests\fixtures\wak-main.jb WakGame\main.jb -Force; Copy-Item tests\fixtures\wak-bad.jb, tests\fixtures\wak-bad2.jb WakGame\ -Force
$wo = cmd /c "dist\bin\jdh.exe run WakGame < NUL 2>&1"; $wo
foreach ($e in @('wak bad 1', 'wak ok')) { if ($wo -notcontains $e) { Write-Host "✖ 없음 (wakppuBall): $e"; $bad++ } }
if (@($wo | Where-Object { "$_" -like "*'hard'*말랑하지 않습니다*" }).Count -lt 1 -or @($wo | Where-Object { "$_" -like '분할은 1 ~ 8*' }).Count -lt 1) { Write-Host '✖ wakppuBall 오류 줄이 없습니다'; $bad++ }
dist\bin\jdh.exe new project WakNoLib > $null; Copy-Item tests\fixtures\wak-nolib-main.jb WakNoLib\main.jb -Force
$wn = cmd /c "dist\bin\jdh.exe check WakNoLib 2>&1"; $wn
if (-not $LASTEXITCODE -or -not ($wn -match 'wakppuBall 이 있어야')) { Write-Host '✖ Use wakppuBall 없이 다섯째 칸이 검사 오류가 아닙니다'; $bad++ }
# wakppuBall 3단계 (진짜 소프트바디 · 고무막): 고무막에 떨어진 공이 막을 눌러 그 위에 멈춤 · 젤리공 · 젤리 상자 · 말랑하지 않은 몸에 setSoftBody = 그 줄 오류
dist\bin\jdh.exe new project Wak3Game > $null; Copy-Item tests\fixtures\wak3-main.jb Wak3Game\main.jb -Force; Copy-Item tests\fixtures\wak3-bad.jb Wak3Game\ -Force
$w3 = cmd /c "dist\bin\jdh.exe run Wak3Game < NUL 2>&1"; $w3
foreach ($e in @('wak3 ball on membrane 1', 'wak3 membrane sags 1', 'wak3 jelly rests 1', 'wak3 cube above 1', 'wak3 collided 1', 'wak3 values 10', 'wak3 squash 11', 'wak3 unsquash 0', 'wak3 bad 1', 'wak3 rigid again 1 0', 'wak3 soft again 1', 'wak3 ok')) { if ($w3 -notcontains $e) { Write-Host "✖ 없음 (wakppuBall 3단계): $e"; $bad++ } }
# wakppuBall 장력 · 파열 (setAdvMate · setVunerable · getVunerable): 파열이 켜진 고무막만 찢어져 공이 빠짐 · 연결부 수 6 · 26 말랑한 몸 · 틀린 값 = 그 줄 오류
dist\bin\jdh.exe new project Wak4Game > $null; Copy-Item tests\fixtures\wak4-main.jb Wak4Game\main.jb -Force; Copy-Item tests\fixtures\wak4-bad*.jb Wak4Game\ -Force
$w4 = cmd /c "dist\bin\jdh.exe run Wak4Game < NUL 2>&1"; $w4
foreach ($e in @('wak4 vul 7.5 0', 'wak4 soft vul 2.5', 'wak4 self torn 1 resist holds 1', 'wak4 paper torn 1', 'wak4 rubber holds 1', 'wak4 soft rest 11', 'wak4 shatter 1 whole 1 plain 0', 'wak4 debris gone 1', 'wak4 invariant 1 1 1', 'wak4 bad 111', 'wak4 ok')) { if ($w4 -notcontains $e) { Write-Host "✖ 없음 (wakppuBall 파열): $e"; $bad++ } }
# wakppuBall 변형 경향성 · 탄성 · 변형 마찰 (다섯째 칸 5 ~ 7번째): 예전 4칸은 돌아옴 · 점토는 움푹이가 남음 · 마찰 0 은 퍼짐 · 경향성 0 = 강체
dist\bin\jdh.exe new project Wak5Game > $null; Copy-Item tests\fixtures\wak5-main.jb Wak5Game\main.jb -Force; Copy-Item tests\fixtures\wak5-bad.jb Wak5Game\ -Force
$w5 = cmd /c "dist\bin\jdh.exe run Wak5Game < NUL 2>&1"; $w5
foreach ($e in @('wak5 old back 1 clay dent 1 goo flat 1', 'wak5 rock 1 sb 1 pieces 1', 'wak5 deform 1 rigid 1', 'wak5 deform off 1 sb 1', 'wak5 bad 1', 'wak5 ok')) { if ($w5 -notcontains $e) { Write-Host "✖ 없음 (wakppuBall 변형): $e"; $bad++ } }
# Fluwery (3D 액체): particle = 물 1280 입자 · 나무 상자는 뜨고 쇠공은 가라앉음 · 붓기 · 멈춤 · 틀린 간격 / 없는 액체 = 그 줄 오류 · obJector 없이 = 검사 오류
#   (0.9.6 부터 위 FluGame 은 기본 height 방식 · Lite 도 같은 파일을 씀) · FluMode = particle 그대로 + height (뜨고 가라앉음 · 물결이 먼 끝까지 · 붓기) · visual (몸을 밀지 않음) · 거리 단순화 (멀면 visual · setAutoSimplify(0) = 원래 방식 · 양 그대로)
dist\bin\jdh.exe new project FluGame > $null; Copy-Item tests\fixtures\flu-main.jb FluGame\main.jb -Force; Copy-Item tests\fixtures\flu-bad.jb, tests\fixtures\flu-bad2.jb FluGame\ -Force
$fo = cmd /c "dist\bin\jdh.exe run FluGame < NUL 2>&1"; $fo
foreach ($e in @('flu count 1280', 'flu float 1 sink 1', 'flu pour 1 stop 1 none 0', 'flu bad 11', 'flu ok')) { if ($fo -notcontains $e) { Write-Host "✖ 없음 (Fluwery): $e"; $bad++ } }
if (@($fo | Where-Object { "$_" -like '입자 간격은 0.01 ~ 1*' }).Count -lt 1 -or @($fo | Where-Object { "$_" -like "액체 'nope'*" }).Count -lt 1) { Write-Host '✖ Fluwery 오류 줄이 없습니다'; $bad++ }
dist\bin\jdh.exe new project FluMode > $null; Copy-Item tests\fixtures\flu-mode-main.jb FluMode\main.jb -Force
$fm = cmd /c "dist\bin\jdh.exe run FluMode < NUL 2>&1"; $fm
foreach ($e in @('flm count 1280 particle', 'flm float 1 sink 1', 'flm pour 1 stop 1 none 0', 'flm hmode height 792', 'flm height float 1 sink 1 wave 1', 'flm hpour 1 stop 1', 'flm visual visual still 1 1', 'flm auto 1 keep 1 1', 'flm ok')) { if ($fm -notcontains $e) { Write-Host "✖ 없음 (Fluwery 방식): $e"; $bad++ } }
dist\bin\jdh.exe new project FluNoLib > $null; Copy-Item tests\fixtures\flu-nolib-main.jb FluNoLib\main.jb -Force
$fn = cmd /c "dist\bin\jdh.exe check FluNoLib 2>&1"; $fn
if (-not $LASTEXITCODE -or -not ($fn -match 'Fluwery 는 jook \(obJector 하위\)')) { Write-Host '✖ obJector 없이 Fluwery 가 검사 오류가 아닙니다'; $bad++ }
# SteamFunk (기체 · 격자 연기): 2D 연기가 올라가 뚜껑 밑에 모임 · 터뜨림이 가벼운 상자만 밂 · 흩어짐 · 3D 같은 것 · 틀린 칸 / 없는 기체 = 그 줄 오류 · DisPlayer/obJector 없이 = 검사 오류
dist\bin\jdh.exe new project SfkGame > $null; Copy-Item tests\fixtures\sfk-main.jb SfkGame\main.jb -Force; Copy-Item tests\fixtures\sfk-bad.jb, tests\fixtures\sfk-bad2.jb SfkGame\ -Force
$so = cmd /c "dist\bin\jdh.exe run SfkGame < NUL 2>&1"; $so
foreach ($e in @('sfk rise 1 lid 1 side 1', 'sfk push 1 heavy 1', 'sfk fade 1 none 0', 'sfk wind 1 shade 1', 'sfk bad 11', 'sfk ok')) { if ($so -notcontains $e) { Write-Host "✖ 없음 (SteamFunk 2D): $e"; $bad++ } }
if (@($so | Where-Object { "$_" -like '2D 칸 크기는 2 ~ 64*' }).Count -lt 1 -or @($so | Where-Object { "$_" -like "기체 'nope'*" }).Count -lt 1) { Write-Host '✖ SteamFunk 오류 줄이 없습니다'; $bad++ }
dist\bin\jdh.exe new project Sfk3Game > $null; Copy-Item tests\fixtures\sfk3-main.jb Sfk3Game\main.jb -Force
$s3 = cmd /c "dist\bin\jdh.exe run Sfk3Game < NUL 2>&1"; $s3
foreach ($e in @('sfk3 rise 1 total 1', 'sfk3 push 1', 'sfk3 ok')) { if ($s3 -notcontains $e) { Write-Host "✖ 없음 (SteamFunk 3D): $e"; $bad++ } }
# 구역 바람 (sf.setWind 여섯 칸 · 몸 · 그늘 · 지속 · 기체) + jook.setAnchorObj (코드로 옮기는 발판이 위 상자를 실어 나름)
dist\bin\jdh.exe new project WindGame > $null; Copy-Item tests\fixtures\wind-main.jb WindGame\main.jb -Force
$wo = cmd /c "dist\bin\jdh.exe run WindGame < NUL 2>&1"; $wo
foreach ($e in @('wind push 1 shade 1 open 1', 'wind end 1', 'anchorObj ride 1 stay 1', 'wind gas 1', 'wind ok')) { if ($wo -notcontains $e) { Write-Host "✖ 없음 (구역 바람): $e"; $bad++ } }
# (0.9.6) 닿은 상대 · 접점 (col / jook 의 obj.id.collidedObjId · collidedPointX/Y/Z · .번호 = 접점이 가운데에 가까운 순 · 합친 바닥 타일은 원래 타일로) + jook.setArcadePhysics (그 전에 건 바람도 안 밂 · 건너뛴 명령은 이름마다 알림 한 줄)
dist\bin\jdh.exe new project ColHit > $null; Copy-Item tests\fixtures\colhit-main.jb ColHit\main.jb -Force; Copy-Item tests\fixtures\colhit-tb.jb ColHit\ -Force
$ch = cmd /c "dist\bin\jdh.exe run ColHit < NUL 2>&1"; $ch
foreach ($e in @('colhit c col=1 id=f2 1=f2 2=t 3=[]', 'colhit c p1=0,-20 p2=12.5,20 p3=0', 'colhit t id=c y=-10 f2=c f1=[]', 'colhit bound id=c y=-10 2=[]', 'colhit ok')) { if ($ch -notcontains $e) { Write-Host "✖ 없음 (닿은 상대 · 접점 2D): $e"; $bad++ } }
dist\bin\jdh.exe new project JookHit > $null; Copy-Item tests\fixtures\jookhit-main.jb JookHit\main.jb -Force
$jh = cmd /c "dist\bin\jdh.exe run JookHit < NUL 2>&1"; $jh
foreach ($e in @('jookhit c col=1 id=g2 1=g2 2=t 3=[]', 'jookhit c p1=0,-0.5,0 p2=0.3,0.5,0', 'jookhit t id=c y=-0.25 g2=c ball=g1 by=-0.5', 'jookhit arcade wind x=-5', 'jookhit ok')) { if ($jh -notcontains $e) { Write-Host "✖ 없음 (닿은 상대 · 접점 3D · 아케이드): $e"; $bad++ } }
if (@($jh | Where-Object { "$_" -like '⚠ sf.setWind 은(는) 지금 비활성화되어 있습니다 (jook.setArcadePhysics)*' }).Count -ne 1 -or @($jh | Where-Object { "$_" -like '⚠ wak.setVunerable 은(는) 지금 비활성화*' }).Count -ne 1) { Write-Host '✖ setArcadePhysics 뒤 건너뛴 명령 알림이 이름마다 한 줄이 아닙니다'; $bad++ }
dist\bin\jdh.exe new project SfkNoLib > $null; Copy-Item tests\fixtures\sfk-nolib-main.jb SfkNoLib\main.jb -Force
$sn = cmd /c "dist\bin\jdh.exe check SfkNoLib 2>&1"; $sn
if (-not $LASTEXITCODE -or -not ($sn -match 'SteamFunk 는 DisPlayer')) { Write-Host '✖ DisPlayer 없이 SteamFunk 가 검사 오류가 아닙니다'; $bad++ }
# YunMint (obJector 의 3D 카메라) + oje.rotateObj [x, y, z]: +X 쪽 카메라에서 Y 축으로 90 도 돌린 큐브 → z+ 면 (초록)
dist\bin\jdh.exe new project YunGame > $null; Copy-Item tests\fixtures\yun-main.jb YunGame\main.jb -Force
dist\bin\jdh.exe build exe YunGame -o YunGame.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ YunMint EXE 를 만들지 못했습니다'; $bad++ }
$p = Start-Process .\YunGame.exe -ArgumentList '--shot', 'yun.png', '--shot-at', '2500' -RedirectStandardOutput yun-out.txt -RedirectStandardError yun-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill() }
$yo = Get-Content yun-out.txt -Encoding utf8; $yo; Get-Content yun-err.txt -Encoding utf8
if ($yo -notcontains 'yun ok') { Write-Host '✖ 없음 (YunMint): yun ok'; $bad++ }
if (Test-Path yun.png) {
  Add-Type -AssemblyName System.Drawing; $bm = [System.Drawing.Bitmap]::FromFile("$PWD\yun.png"); $u = [Math]::Min($bm.Width, $bm.Height) / 720
  $k = $bm.GetPixel([int]($bm.Width / 2 + 100 * $u), [int]($bm.Height / 2 + 100 * $u)); "yun pixel=$k"
  if (-not ($k.G -gt $k.R * 2 -and $k.G -gt $k.B * 2)) { Write-Host "✖ YunMint 카메라 · rotateObj 로 z+ 면 (초록) 이 보이지 않습니다: $k"; $bad++ }
  $bm.Dispose()
} else { Write-Host '✖ YunMint 화면을 저장하지 못했습니다 (yun.png)'; $bad++ }
# oje.setRenderMode · setRenderDistance: 거리 15 밖의 초록 상자는 그리지 않음 · 가까운 빨강은 그림 (watchable 로 바꾼 뒤에도)
dist\bin\jdh.exe new project RmGame > $null; Copy-Item tests\fixtures\rmode-main.jb RmGame\main.jb -Force
dist\bin\jdh.exe build exe RmGame -o RmGame.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ 그리기 범위 EXE 를 만들지 못했습니다'; $bad++ }
$p = Start-Process .\RmGame.exe -ArgumentList '--shot', 'rm.png', '--shot-at', '2000' -RedirectStandardOutput rm-out.txt -RedirectStandardError rm-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill() }
$ro = Get-Content rm-out.txt -Encoding utf8; $ro; Get-Content rm-err.txt -Encoding utf8
if ($ro -notcontains 'rmode ok') { Write-Host '✖ 없음 (그리기 범위): rmode ok'; $bad++ }
if (Test-Path rm.png) {
  Add-Type -AssemblyName System.Drawing; $bm = [System.Drawing.Bitmap]::FromFile("$PWD\rm.png"); $u = [Math]::Min($bm.Width, $bm.Height) / 720
  $r = $bm.GetPixel([int]($bm.Width / 2 - 170 * $u), [int]($bm.Height / 2)); $g = $bm.GetPixel([int]($bm.Width / 2 + 190 * $u), [int]($bm.Height / 2)); "rmode near=$r far=$g"
  if ($r.R -lt 200) { Write-Host "✖ 가까운 상자가 그려지지 않았습니다: $r"; $bad++ }
  if ($g.R + $g.G + $g.B -gt 40) { Write-Host "✖ setRenderDistance(15) 밖의 상자를 그렸습니다: $g"; $bad++ }
  $bm.Dispose()
} else { Write-Host '✖ 그리기 범위 화면을 저장하지 못했습니다 (rm.png)'; $bad++ }
# (0.9.8) 부드러운 모델링: setShape 12 종 · setLathe · setSurface · setBlob 을 같은 id 로 200 번 (제자리 바꾸기) · setSmooth — 가운데 빨간 메타볼
dist\bin\jdh.exe new project ShapeGame > $null; Copy-Item tests\fixtures\shapes-main.jb ShapeGame\main.jb -Force
dist\bin\jdh.exe build exe ShapeGame -o ShapeGame.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ 도형 EXE 를 만들지 못했습니다'; $bad++ }
$p = Start-Process .\ShapeGame.exe -ArgumentList '--shot', 'shp.png', '--shot-at', '2500' -RedirectStandardOutput shp-out.txt -RedirectStandardError shp-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill() }
$so = Get-Content shp-out.txt -Encoding utf8; $so; Get-Content shp-err.txt -Encoding utf8
foreach ($e in @('shapes ok n=12', 'blob again ok', 'smooth ok', 'curve ok')) { if ($so -notcontains $e) { Write-Host "✖ 없음 (도형): $e"; $bad++ } }
if (Test-Path shp.png) {
  Add-Type -AssemblyName System.Drawing; $bm = [System.Drawing.Bitmap]::FromFile("$PWD\shp.png")
  $c = $bm.GetPixel([int]($bm.Width / 2), [int]($bm.Height / 2)); "shapes center=$c"
  if ($c.R -lt 150 -or $c.G -gt 90) { Write-Host "✖ 가운데 메타볼이 빨갛게 그려지지 않았습니다: $c"; $bad++ }
  $bm.Dispose()
} else { Write-Host '✖ 도형 화면을 저장하지 못했습니다 (shp.png)'; $bad++ }
# jook (obJector 의 3D 충돌 · 뉴턴 역학): 공이 바닥에 섬 · 같은 질량 탄성 충돌 = 속도 주고받음 · 트리거 · push (충격량 / 질량)
dist\bin\jdh.exe new project BoxGame > $null; Copy-Item tests\fixtures\jook-main.jb BoxGame\main.jb -Force
# 머티리얼 · 무게 중심 (회전 물리): jook (3D) · colliders (2D) — 로컬 리눅스 빌드와 같은 줄 · 세 EXE 를 한꺼번에 띄워 기다림 (차례로 9 초씩 기다리지 않게)
dist\bin\jdh.exe new project JookRot > $null; Copy-Item tests\fixtures\jookrot-main.jb JookRot\main.jb -Force
dist\bin\jdh.exe new project ColMat > $null; Copy-Item tests\fixtures\colmat-main.jb ColMat\main.jb -Force
dist\bin\jdh.exe new project PanelGame > $null; Copy-Item tests\fixtures\panel-main.jb PanelGame\main.jb -Force
dist\bin\jdh.exe new project EaseGame > $null; Copy-Item tests\fixtures\ease-main.jb EaseGame\main.jb -Force
dist\bin\jdh.exe new project Ease3D > $null; Copy-Item tests\fixtures\ease3d-main.jb Ease3D\main.jb -Force
dist\bin\jdh.exe new project LightGame > $null; Copy-Item tests\fixtures\light-main.jb LightGame\main.jb -Force
# (0.9.6b · 시범적 기능) jook 묶음: 운동량 보존 · 아령 · 하위 묶음 풀기 · L 자 넘어짐 — 빌드할 때만 켬 (내보낸 EXE 는 막지 않음)
dist\bin\jdh.exe new project GrpGame > $null; Copy-Item tests\fixtures\grp-main.jb GrpGame\main.jb -Force
$env:JDH_EXPERIMENTAL = '1'
foreach ($g in @('BoxGame', 'JookRot', 'ColMat', 'PanelGame', 'EaseGame', 'Ease3D', 'LightGame', 'GrpGame')) { dist\bin\jdh.exe build exe $g -o "$g.exe" > $null; if ($LASTEXITCODE) { Write-Host "✖ $g EXE 를 만들지 못했습니다"; $bad++ } }
Remove-Item Env:JDH_EXPERIMENTAL
$ps3 = foreach ($g in @('BoxGame', 'JookRot', 'ColMat', 'PanelGame', 'EaseGame', 'Ease3D', 'LightGame', 'GrpGame')) { Start-Process ".\$g.exe" -ArgumentList '--shot', "$g.png", '--shot-at', '9000' -RedirectStandardOutput "$g-out.txt" -RedirectStandardError "$g-err.txt" -PassThru }
foreach ($p in $ps3) { if (-not $p.WaitForExit(60000)) { $p.Kill() } }
$bo = Get-Content BoxGame-out.txt -Encoding utf8; $bo; Get-Content BoxGame-err.txt -Encoding utf8
foreach ($e in @('jook ball y=0.5 vy=0 hit=ground', 'jook a vx=0 b vx=4', 'jook gate=1 by=b', 'jook friction slide vx=0 ice vx=5', 'jook heavy vx=1 vz=0')) { if ($bo -notcontains $e) { Write-Host "✖ 없음 (jook): $e"; $bad++ } }
$bro = Get-Content JookRot-out.txt -Encoding utf8; $bro; Get-Content JookRot-err.txt -Encoding utf8
foreach ($e in @('jookrot rot before=0', 'jookrot rot=1 angle0=0', 'jookrot h vx=2.4 l vx=6.4', 'jookrot tip fell=1 stay upright=1', 'jookrot fall flat=1 y=0.5')) { if ($bro -notcontains $e) { Write-Host "✖ 없음 (jook 회전): $e"; $bad++ } }
$gro = Get-Content GrpGame-out.txt -Encoding utf8; $gro; Get-Content GrpGame-err.txt -Encoding utf8
foreach ($e in @('grp ab vx=1 b vx=1 x=-7.25', 'grp ab vx=1 a-b=1.5', 'grp bell y=0.8 gap=4 tilt=1', 'grp pq dz=0 moved=1 r stay=1', 'grp ell fell=1 touched=0')) { if ($gro -notcontains $e) { Write-Host "✖ 없음 (jook 묶음): $e"; $bad++ } }
$cmo = Get-Content ColMat-out.txt -Encoding utf8; $cmo; Get-Content ColMat-err.txt -Encoding utf8
$pno = Get-Content PanelGame-out.txt -Encoding utf8; $pno; Get-Content PanelGame-err.txt -Encoding utf8
foreach ($e in @('panel p=-2,1 size=2x2 tri=2x2 quad z=-1', 'panel faces front=#ffffff back=#ffd166', 'panel stand pos=0,1,-1 size=2x2 yaw=90', 'panel floor pos=0,-1,0.5 size=2x3 pitch=90', 'rot axis y=90 nowait x0=0 slow=1 end x=90')) { if ($pno -notcontains $e) { Write-Host "✖ 없음 (oje.setPanel · setPolyPanel): $e"; $bad++ } }
$eso = (Get-Content EaseGame-out.txt -Encoding utf8) + (Get-Content Ease3D-out.txt -Encoding utf8)
if (@($eso | Where-Object { "$_" -match ' mid .*=0' }).Count) {   # 7개를 한꺼번에 돌려 러너가 바쁠 때 시간 판단이 빗나가면 둘만 따로 한 번 더
  Write-Host '⚠ moveEase 중간 판단 — 따로 다시 실행'
  foreach ($g in @('EaseGame', 'Ease3D')) { $p = Start-Process ".\$g.exe" -RedirectStandardOutput "$g-out.txt" -RedirectStandardError "$g-err.txt" -PassThru; if (-not $p.WaitForExit(60000)) { $p.Kill() } }
  $eso = (Get-Content EaseGame-out.txt -Encoding utf8) + (Get-Content Ease3D-out.txt -Encoding utf8)
}
$eso; Get-Content EaseGame-err.txt, Ease3D-err.txt -Encoding utf8
foreach ($e in @('ease mid in slow=1 out fast=1', 'ease a end x=400', 'ease b end x=400', 'ease type 0 x=100', 'ease type 6 x=100', 'ease3d mid sin in slow=1 sin out fast=1', 'ease3d end a=4,0,-2 b=4,-2', 'ease3d ui x=50 y=60')) { if ($eso -notcontains $e) { Write-Host "✖ 없음 (moveEase): $e"; $bad++ } }
foreach ($e in @('colmat h vx=30 l vx=80', 'colmat push vx=5', 'colmat friction rubber vx=0 plain vx=300', 'colmat tip fell=1 stay upright=1', 'colmat old y=-280 angle=0')) { if ($cmo -notcontains $e) { Write-Host "✖ 없음 (colliders 질량 · 회전): $e"; $bad++ } }
# (0.9.3) oje.setLight("id", 세기, 색) 발광 · setObjLight 광원 · setPoint 마커 — 왼쪽 판 빨강 (발광) · 가운데 어두움 · 오른쪽 초록 (점 p 의 빛)
$lgo = Get-Content LightGame-out.txt -Encoding utf8; $lgo; Get-Content LightGame-err.txt -Encoding utf8
foreach ($e in @('light p=1.8,0,0.6', 'light ok')) { if ($lgo -notcontains $e) { Write-Host "✖ 없음 (빛): $e"; $bad++ } }
if (Test-Path LightGame.png) {
  Add-Type -AssemblyName System.Drawing; $bm = [System.Drawing.Bitmap]::FromFile("$PWD\LightGame.png"); $u = [Math]::Min($bm.Width, $bm.Height) / 720
  $la = $bm.GetPixel([int]($bm.Width / 2 - 205 * $u), [int]($bm.Height / 2)); $lb = $bm.GetPixel([int]($bm.Width / 2), [int]($bm.Height / 2)); $lc = $bm.GetPixel([int]($bm.Width / 2 + 205 * $u), [int]($bm.Height / 2)); "light glow=$la dark=$lb lit=$lc"
  if ($la.R -lt 200 -or $la.G -gt 120) { Write-Host "✖ setLight 발광 (빨강) 이 아닙니다: $la"; $bad++ }
  if ($lb.G -gt 120) { Write-Host "✖ 빛을 받지 않은 판이 밝습니다: $lb"; $bad++ }
  if ($lc.G -lt 180 -or $lc.R -gt 80) { Write-Host "✖ setObjLight (초록) 빛이 아닙니다: $lc"; $bad++ }
  $bm.Dispose()
} else { Write-Host '✖ 빛 화면을 저장하지 못했습니다 (LightGame.png)'; $bad++ }
# 예제 examples/octahedron (orbit3d.jbl · 정팔면체를 끌어 돌림): 검사
$oc = cmd /c "dist\bin\jdh.exe check examples\octahedron 2>&1"; $oc; if ($LASTEXITCODE) { Write-Host '✖ examples/octahedron 검사 실패'; $bad++ }
$ym = cmd /c "dist\bin\jdh.exe check examples\yunmint 2>&1"; $ym; if ($LASTEXITCODE) { Write-Host '✖ examples/yunmint 검사 실패'; $bad++ }
$bxe = cmd /c "dist\bin\jdh.exe check examples\jook 2>&1"; $bxe; if ($LASTEXITCODE) { Write-Host '✖ examples/jook 검사 실패'; $bad++ }
$wke = cmd /c "dist\bin\jdh.exe check examples\wakppuBall 2>&1"; $wke; if ($LASTEXITCODE) { Write-Host '✖ examples/wakppuBall 검사 실패'; $bad++ }
$rde = cmd /c "dist\bin\jdh.exe check examples\rubberDrop 2>&1"; $rde; if ($LASTEXITCODE) { Write-Host '✖ examples/rubberDrop 검사 실패'; $bad++ }
$fle = cmd /c "dist\bin\jdh.exe check examples\fluwery 2>&1"; $fle; if ($LASTEXITCODE) { Write-Host '✖ examples/fluwery 검사 실패'; $bad++ }
$sfe = cmd /c "dist\bin\jdh.exe check examples\steamfunk 2>&1"; $sfe; if ($LASTEXITCODE) { Write-Host '✖ examples/steamfunk 검사 실패'; $bad++ }
$sse = cmd /c "dist\bin\jdh.exe check examples\slingshot 2>&1"; $sse; if ($LASTEXITCODE) { Write-Host '✖ examples/slingshot 검사 실패'; $bad++ }
if ($bad) { exit 1 }
exit 0
