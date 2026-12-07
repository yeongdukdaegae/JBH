# KefRame (키프레임 · 애니메이션 · 뼈 · wakppuBall 하위): 경로 (곡선 · 가운데 점) · 이벤트 · 애니메이션 두 개 · 포즈 — EXE 로 만들어 돌리고 화면을 로그에 (SHOTL)
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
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
if ($bad) { exit 1 }
exit 0
