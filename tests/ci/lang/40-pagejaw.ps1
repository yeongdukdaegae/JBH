# PageJaw (0.10.0a · 스크롤 페이지): EXE 로 만들어 돌림 — 보는 자리 · 페이지 좌표 · scrollTo · removeItem · setText · 페이지 좌표 파일 (JDH_RUN_PCD) · 화면을 로그에 (SHOTL) · 잘못 쓴 줄 · HTML 만들기
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
$bad = 0
dist\bin\jdh.exe new project PjGame > $null; Copy-Item tests\fixtures\pj-main.jb PjGame\main.jb -Force
$pe = cmd /c "dist\bin\jdh.exe check PjGame 2>&1"; $pe; if ($LASTEXITCODE) { Write-Host '✖ PageJaw 시험 파일 검사 실패'; $bad++ }
dist\bin\jdh.exe build exe PjGame -o PjGame.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ PageJaw EXE 를 만들지 못했습니다'; exit 1 }
$env:JDH_RUN_PCD = "$PWD\pj-pcd.txt"; Remove-Item pj-pcd.txt -ErrorAction SilentlyContinue
$p = Start-Process .\PjGame.exe -RedirectStandardOutput pj-out.txt -RedirectStandardError pj-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill(); Write-Host '✖ PageJaw EXE 가 끝나지 않았습니다 (jaw.terminate)'; $bad++ }
$env:JDH_RUN_PCD = ''
$po = Get-Content pj-out.txt -Encoding utf8; $po; Get-Content pj-err.txt -Encoding utf8
foreach ($w in @('pj view 0 0 pcd 0 0', 'pj click 0', 'pj scrolled 1', 'pj end')) { if ($po -notcontains $w) { Write-Host "✖ 없음: $w"; $bad++ } }
if (Test-Path pj-pcd.txt) { $pc = (Get-Content pj-pcd.txt -Raw).Trim(); Write-Host "pcd 파일: $pc"; if ($pc -notmatch '^pcd 1\t') { Write-Host "✖ 페이지 좌표 파일이 'pcd 1' 이 아닙니다: $pc"; $bad++ } }
else { Write-Host '✖ 페이지 좌표 파일 (JDH_RUN_PCD) 이 없습니다'; $bad++ }
$p = Start-Process .\PjGame.exe -ArgumentList '--shot', 'pj.png', '--shot-at', '300' -RedirectStandardOutput pj-out2.txt -RedirectStandardError pj-err2.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill() }
if (Test-Path pj.png) {
  $s = [Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\pj.png")); Write-Host "SHOT pagejaw-exe $($s.Length)"
  for ($i = 0; $i -lt $s.Length; $i += 8000) { Write-Host ("SHOTL pagejaw-exe " + $s.Substring($i, [Math]::Min(8000, $s.Length - $i))) }
} else { Write-Host '✖ PageJaw 화면을 저장하지 못했습니다 (pj.png)'; $bad++ }
# 잘못 쓴 줄: 없는 값 (검사) · 너무 작은 게임 칸 · 같은 id 두 번 · 게임 칸 둘 (실행 오류)
New-Item -ItemType Directory -Force PjBad > $null; Copy-Item PjGame\project.jbs PjBad\ -Force
Set-Content PjBad\main.jb -Encoding utf8 -Value "Use PageJaw call pj;`nrun{`n    var float call v = pj.nope;`n}"
$o = (cmd /c "dist\bin\jdh.exe check PjBad 2>&1") -join "`n"; if ($o -notlike '*viewingX*') { Write-Host "✖ 없는 값 pj.nope 의 검사 오류가 없습니다: $o"; $bad++ }
$k = 0
foreach ($q in @(@('pj.addCanvas("g", [8, 8]);', '16'), @("pj.addText(`"a`", `"1`");`n    pj.addText(`"a`", `"2`");", "'a'"), @("pj.addCanvas(`"a`", [100, 100]);`n    pj.addCanvas(`"b`", [100, 100]);", 'addCanvas'))) {
  $k++; Set-Content PjBad\main.jb -Encoding utf8 -Value "Use PageJaw call pj;`nrun{`n    $($q[0])`n}"
  dist\bin\jdh.exe build exe PjBad -o "PjBad$k.exe" > $null; if ($LASTEXITCODE) { Write-Host "✖ PjBad$k EXE 를 만들지 못했습니다"; $bad++; continue }
  $p = Start-Process ".\PjBad$k.exe" -RedirectStandardOutput "pjb$k-out.txt" -RedirectStandardError "pjb$k-err.txt" -PassThru
  if (-not $p.WaitForExit(4000)) { try { $p.Kill() } catch {} }   # 페이지가 있으면 창을 닫을 때까지 남음
  Start-Sleep -Milliseconds 300
  $o = ((Get-Content "pjb$k-out.txt", "pjb$k-err.txt" -Encoding utf8) -join "`n")
  if ($o -notlike "*$($q[1])*") { Write-Host "✖ 실행 오류가 없습니다: $($q[0]) → $o"; $bad++ }
}
# HTML 만들기 (C 엔진 wasm 틀 · 진짜 HTML 요소는 Lite · 로컬 Chrome 시험에서)
dist\bin\jdh.exe build html PjGame -o PjGame.html > $null
if ($LASTEXITCODE -or -not (Test-Path PjGame.html)) { Write-Host '✖ PageJaw HTML 을 만들지 못했습니다'; $bad++ }
elseif ((Get-Item PjGame.html).Length -lt 100000) { Write-Host "✖ PageJaw HTML 이 너무 작습니다 ($((Get-Item PjGame.html).Length) B)"; $bad++ }
if ($bad) { Write-Host "✖ PageJaw 시험 $bad 개 실패"; exit 1 }
Write-Host '✔ PageJaw 시험 통과'
exit 0
