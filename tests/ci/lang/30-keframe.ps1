# KefRame (키프레임 · 애니메이션 · 뼈 · wakppuBall 하위): 경로 (곡선 · 가운데 점) · 이벤트 · 애니메이션 두 개 · 포즈 — EXE 로 만들어 돌리고 화면을 로그에 (SHOTL)
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'; $env:JDH_EXPERIMENTAL = '1'   # jook.groupizeObj (시범적 기능) 를 씀
$bad = 0
dist\bin\jdh.exe new project KefGame > $null; Copy-Item tests\fixtures\kef-main.jb KefGame\main.jb -Force
$ke = cmd /c "dist\bin\jdh.exe check KefGame 2>&1"; $ke; if ($LASTEXITCODE) { Write-Host '✖ KefRame 시험 파일 검사 실패'; $bad++ }
dist\bin\jdh.exe build exe KefGame -o KefGame.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ KefRame EXE 를 만들지 못했습니다'; exit 1 }
$p = Start-Process .\KefGame.exe -ArgumentList '--shot', 'kef.png', '--shot-at', '700' -RedirectStandardOutput kef-out.txt -RedirectStandardError kef-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill() }
$p = Start-Process .\KefGame.exe -RedirectStandardOutput kef-out2.txt -RedirectStandardError kef-err2.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill() }
$ko = Get-Content kef-out2.txt -Encoding utf8; $ko; Get-Content kef-err2.txt -Encoding utf8
$ev = ($ko | Where-Object { $_ -like 'kef events:*' }) -join ' '
foreach ($e in @('w0', 'w1', 'w3', 's1', 'k2', 'k3')) { if ($ev -notmatch "\b$e\b") { Write-Host "✖ 이벤트가 없습니다: $e ($ev)"; $bad++ } }
if ($ko -notcontains 'kef done') { Write-Host '✖ 없음: kef done'; $bad++ }
if ($ko -notcontains 'vec front Z: 1') { Write-Host '✖ 없음: vec front Z: 1 (kef.vec.id.Z)'; $bad++ }
if ($ko -notcontains 'bone follow: 18 1') { Write-Host '✖ 없음: bone follow: 18 1 (뼈 = 계층 · 코드로 부모를 돌리고 옮기면 자식이 따라옴)'; $bad++ }
# 카메라 키프레임 (kef.setAnim("cam.default")) · yun.followObj · followOut (0.9.8)
dist\bin\jdh.exe new project KefCam > $null; Copy-Item tests\fixtures\kefcam-main.jb KefCam\main.jb -Force
$kc = cmd /c "dist\bin\jdh.exe check KefCam 2>&1"; if ($LASTEXITCODE) { $kc; Write-Host '✖ 카메라 키프레임 시험 파일 검사 실패'; $bad++ }
dist\bin\jdh.exe build exe KefCam -o KefCam.exe > $null
if ($LASTEXITCODE) { Write-Host '✖ KefCam EXE 를 만들지 못했습니다'; $bad++ } else {
  $p = Start-Process .\KefCam.exe -RedirectStandardOutput kefcam-out.txt -RedirectStandardError kefcam-err.txt -PassThru; if (-not $p.WaitForExit(60000)) { $p.Kill() }
  $co = Get-Content kefcam-out.txt -Encoding utf8; $co; Get-Content kefcam-err.txt -Encoding utf8
  foreach ($w in @('kefcam ev: c0 c1', 'kefcam done')) { if ($co -notcontains $w) { Write-Host "✖ 없음: $w (카메라 키프레임 · followObj)"; $bad++ } } }
# 모션 클리닝 (0.9.10): kef.setClearMotion · offClearMotion — 꺾이는 키가 부드러워짐 · 처음 · 끝은 그대로 · 끄면 원래대로
dist\bin\jdh.exe new project KefClean > $null; Copy-Item tests\fixtures\kefclean-main.jb KefClean\main.jb -Force
$kl = cmd /c "dist\bin\jdh.exe check KefClean 2>&1"; if ($LASTEXITCODE) { $kl; Write-Host '✖ 모션 클리닝 시험 파일 검사 실패'; $bad++ }
dist\bin\jdh.exe build exe KefClean -o KefClean.exe > $null
if ($LASTEXITCODE) { Write-Host '✖ KefClean EXE 를 만들지 못했습니다'; $bad++ } else {
  $p = Start-Process .\KefClean.exe -RedirectStandardOutput kefcl-out.txt -RedirectStandardError kefcl-err.txt -PassThru; if (-not $p.WaitForExit(60000)) { $p.Kill() }
  $lo = Get-Content kefcl-out.txt -Encoding utf8; $lo; Get-Content kefcl-err.txt -Encoding utf8
  foreach ($w in @('raw500 4', 'cm0 0', 'cm250 2', 'cm500 3.7', 'cm1000 0', 'off500 4')) { if ($lo -notcontains $w) { Write-Host "✖ 없음: $w (모션 클리닝)"; $bad++ } } }
# 잘못 쓴 줄은 검사 오류 (setCurve 0 · setPose 의 as 빠짐 · KefRame 만 Use)
New-Item -ItemType Directory -Force KefBad > $null; Copy-Item KefGame\project.jbs KefBad\ -Force
foreach ($q in @(@('kef.setCurve(["a", "b", "c"], 0);', 'type 0'), @('kef.setPose("x", "a", 0);', 'as ('), @('kef.setPointMovement("x", ["a", "b"], 2, [0, 0, 0], [1, 1, 1], 1);', 'type 2'))) {
  Set-Content KefBad\main.jb -Encoding utf8 -Value "Use obJector call oje;`nUse wakppuBall call wak;`nUse KefRame call kef;`nrun{`n    $($q[0])`n}"
  $o = (cmd /c "dist\bin\jdh.exe check KefBad 2>&1") -join "`n"
  if ($o -notlike "*$($q[1])*") { Write-Host "✖ 검사 오류가 없습니다: $($q[0]) → $o"; $bad++ }
}
Set-Content KefBad\main.jb -Encoding utf8 -Value "Use obJector call oje;`nUse KefRame call kef;`nrun{`n    kef.setKeyFrame(`"a`");`n}"
$o = (cmd /c "dist\bin\jdh.exe check KefBad 2>&1") -join "`n"; if ($o -notlike '*wakppuBall*') { Write-Host "✖ wakppuBall 없이 KefRame 을 쓴 오류가 없습니다: $o"; $bad++ }
if (Test-Path kef.png) {
  $s = [Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\kef.png")); Write-Host "SHOT kef-exe $($s.Length)"
  for ($i = 0; $i -lt $s.Length; $i += 8000) { Write-Host ("SHOTL kef-exe " + $s.Substring($i, [Math]::Min(8000, $s.Length - $i))) }
} else { Write-Host '✖ KefRame 화면을 저장하지 못했습니다 (kef.png)'; $bad++ }
# 손가락 시뮬레이터 예제: 검지를 접은 뒤 엄지를 접음 (키 입력을 흉내) → 엄지가 접힌 검지 위를 감싼 화면을 로그에
New-Item -ItemType Directory -Force FingerGame > $null; Copy-Item examples\fingers\* FingerGame\ -Recurse -Force
$m = Get-Content FingerGame\main.jb -Raw -Encoding utf8
$m = $m -replace "    loop \[true\]\{\r?\n", "    var int call frame = 0;`n    loop [true]{`n        frame = frame + 1;`n        if [frame == 5]{ jaw.keyClick(`"2`"); }`n        if [frame == 40]{ jaw.keyClick(`"1`"); }`n"
if ($m -notmatch 'frame == 40') { Write-Host '✖ 손가락 예제에 키 입력을 넣지 못했습니다'; $bad++ }
Set-Content FingerGame\main.jb -Encoding utf8 -Value $m
$fe = cmd /c "dist\bin\jdh.exe check FingerGame 2>&1"; if ($LASTEXITCODE) { $fe; Write-Host '✖ 손가락 예제 검사 실패'; $bad++ }
dist\bin\jdh.exe build exe FingerGame -o FingerGame.exe > $null
if ($LASTEXITCODE) { Write-Host '✖ 손가락 예제 EXE 를 만들지 못했습니다'; $bad++ } else {
  $p = Start-Process .\FingerGame.exe -ArgumentList '--shot', 'fingers.png', '--shot-at', '2200' -RedirectStandardOutput fg-out.txt -RedirectStandardError fg-err.txt -PassThru
  if (-not $p.WaitForExit(60000)) { $p.Kill() }
  Get-Content fg-err.txt -Encoding utf8
  if (Test-Path fingers.png) {
    $s = [Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\fingers.png")); Write-Host "SHOT fingers-exe $($s.Length)"
    for ($i = 0; $i -lt $s.Length; $i += 8000) { Write-Host ("SHOTL fingers-exe " + $s.Substring($i, [Math]::Min(8000, $s.Length - $i))) }
  } else { Write-Host '✖ 손가락 예제 화면을 저장하지 못했습니다 (fingers.png)'; $bad++ }
}
if ($bad) { exit 1 }
exit 0
