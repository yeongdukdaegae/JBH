# Terra (0.10.1 · 지형): EXE 로 만들어 돌림 — 평평한 땅 · raise · flatten · setHeight · 잡음 · 겹 · 칠하기 · jook 공이 땅에 내려앉음 · 화면을 로그에 (SHOTL) · 잘못 쓴 줄
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
$bad = 0
dist\bin\jdh.exe new project TerGame > $null; Copy-Item tests\fixtures\terra-main.jb TerGame\main.jb -Force; Copy-Item examples\jook\floor.png TerGame\ -Force
$pe = cmd /c "dist\bin\jdh.exe check TerGame 2>&1"; $pe; if ($LASTEXITCODE) { Write-Host '✖ Terra 시험 파일 검사 실패'; $bad++ }
dist\bin\jdh.exe build exe TerGame -o TerGame.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ Terra EXE 를 만들지 못했습니다'; exit 1 }
$p = Start-Process .\TerGame.exe -RedirectStandardOutput ter-out.txt -RedirectStandardError ter-err.txt -PassThru
if (-not $p.WaitForExit(90000)) { $p.Kill(); Write-Host '✖ Terra EXE 가 끝나지 않았습니다 (jaw.terminate)'; $bad++ }
$to = Get-Content ter-out.txt -Encoding utf8; $to; Get-Content ter-err.txt -Encoding utf8
foreach ($w in @('ter flat -5 0', 'ter raise 1', 'ter flatten 0', 'ter set 3', 'ter ball landed', 'ter end')) { if ($to -notcontains $w) { Write-Host "✖ 없음: $w"; $bad++ } }
$p = Start-Process .\TerGame.exe -ArgumentList '--shot', 'ter.png', '--shot-at', '1500' -RedirectStandardOutput ter-out2.txt -RedirectStandardError ter-err2.txt -PassThru
if (-not $p.WaitForExit(90000)) { $p.Kill() }
if (Test-Path ter.png) {
  $s = [Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\ter.png")); Write-Host "SHOT terra-exe $($s.Length)"
  for ($i = 0; $i -lt $s.Length; $i += 8000) { Write-Host ("SHOTL terra-exe " + $s.Substring($i, [Math]::Min(8000, $s.Length - $i))) }
} else { Write-Host '✖ Terra 화면을 저장하지 못했습니다 (ter.png)'; $bad++ }
# 잘못 쓴 줄: obJector 없이 (검사) · 없는 지형 · 겹 번호 밖 · 한도 (setTerrainLimit) 넘는 격자 · 한도 범위 밖 (실행 오류)
New-Item -ItemType Directory -Force TerBad > $null; Copy-Item TerGame\project.jbs TerBad\ -Force
Set-Content TerBad\main.jb -Encoding utf8 -Value "Use Terra call tra;`nrun{`n    tra.setTerrainFlat([0, 0, 0], [10, 1, 10], `"t`", [4, 4]);`n}"
$o = (cmd /c "dist\bin\jdh.exe check TerBad 2>&1") -join "`n"; if ($o -notlike '*obJector*') { Write-Host "✖ obJector 없이 쓴 Terra 의 검사 오류가 없습니다: $o"; $bad++ }
$k = 0
foreach ($q in @(@('tra.raise("nope", [0, 0], 1, 1);', 'nope'), @("tra.setTerrainFlat([0, 0, 0], [10, 1, 10], `"t`", [4, 4]);`n    tra.paint(`"t`", 9, [0, 0], 1, 1);", '1 ~ 8'), @("tra.setTerrainLimit(65);`n    tra.setTerrainFlat([0, 0, 0], [10, 1, 10], `"t`", [128, 128]);", '1 ~ 64'), @('tra.setTerrainLimit(5);', '17 ~ 4097'))) {
  $k++; Set-Content TerBad\main.jb -Encoding utf8 -Value "Use jawbreaker call jaw;`nUse obJector call oje;`nUse jook call jook;`nUse Terra call tra;`nrun{`n    oje.setDisplay();`n    oje.setupObject();`n    $($q[0])`n    jaw.terminate();`n}"
  dist\bin\jdh.exe build exe TerBad -o "TerBad$k.exe" > $null; if ($LASTEXITCODE) { Write-Host "✖ TerBad$k EXE 를 만들지 못했습니다"; $bad++; continue }
  $p = Start-Process ".\TerBad$k.exe" -RedirectStandardOutput "terb$k-out.txt" -RedirectStandardError "terb$k-err.txt" -PassThru
  if (-not $p.WaitForExit(6000)) { try { $p.Kill() } catch {} }
  $e = ((Get-Content "terb$k-out.txt", "terb$k-err.txt" -Encoding utf8 -ErrorAction SilentlyContinue) -join "`n")
  if ($e -notlike "*$($q[1])*") { Write-Host "✖ TerBad$k 오류 문구에 '$($q[1])' 없음: $e"; $bad++ } else { Write-Host "✔ TerBad$k : $($q[1])" }
}
if ($bad) { exit 1 }
Write-Host '✔ Terra 시험 통과'
