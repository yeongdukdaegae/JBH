# Emulator 플러그인 (DisPlayer 실행 예시 — 미리보기 · ▶ 실행을 탭에 끼움 · 일시 정지)
$env:JDH_HOME = ''; $env:JDH_LANG = 'ko'; $env:JDH_EXPERIMENTAL = '1'   # 「편집」 (0.9.6b) = 시범적 기능
dist\bin\jdh.exe new project EmuGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\emu-main.jb EmuGame\main.jb -Force
dist\bin\jdh.exe plugin build sdk\plugins\emulator; if ($LASTEXITCODE) { Write-Host '✖ Emulator 를 빌드하지 못했습니다'; exit 1 }
dist\bin\jdh.exe plugin pack sdk\plugins\emulator -o emulator.jbp; if ($LASTEXITCODE) { exit 1 }
dist\bin\jdh.exe plugin install emulator.jbp --yes; if ($LASTEXITCODE) { exit 1 }
Set-Content "$env:APPDATA\JDH\plugins.txt" "emulator" -Encoding ascii
$p = Start-Process dist\bin\jbdev.exe -ArgumentList '--emushot', "$PWD\EmuGame", "$PWD\jbdev-shot-emu" -PassThru
if (-not $p.WaitForExit(600000)) {
  Add-Type -AssemblyName System.Windows.Forms, System.Drawing; $bm = New-Object Drawing.Bitmap 1600, 1000; $gr = [Drawing.Graphics]::FromImage($bm); $gr.CopyFromScreen(0, 0, 0, 0, $bm.Size); $bm.Save("$PWD\jbdev-shot-emu-hang.png"); Write-Host 'SHOTL jbdev-shot-emu-hang.png'
  $p.Kill(); Write-Host '✖ 10분 안에 끝나지 않았습니다 — 그때까지의 로그:'; if (Test-Path jbdev-shot-emu.live.log) { Get-Content jbdev-shot-emu.live.log -Encoding utf8 | Select-Object -Last 60 }
}
Remove-Item "$env:APPDATA\JDH\plugins.txt" -ErrorAction SilentlyContinue
if (Test-Path jbdev-shot-emu.log) { Get-Content jbdev-shot-emu.log -Encoding utf8 }
if (-not (Test-Path jbdev-shot-emu-preview.bmp)) { Write-Host '✖ Emulator 탭 그림이 없습니다'; exit 1 }
if (-not (Select-String -Path jbdev-shot-emu.log -SimpleMatch '[Emulator] 게임 화면' -Quiet -Encoding utf8)) { Write-Host '::warning::▶ 실행 화면을 탭에 끼우지 못했습니다 (로그 참고)' }
# 일시 정지 · 지점 저장: 멈춘 동안 저장한 지점 1 = 일시 정지 시각 · 계속한 뒤 지점 2 = 더 늦음 · 지점 파일 (at.txt · inputs.txt)
if (-not (Select-String -Path jbdev-shot-emu.log -SimpleMatch '[Emulator] 게임 화면' -Quiet -Encoding utf8)) { Write-Host '::warning::게임이 탭에 끼워지지 않아 일시 정지 · 지점 시험을 건너뜁니다'; exit 0 }
$lg = Get-Content jbdev-shot-emu.log -Encoding utf8
$tp = $lg | Select-String '\[Emulator\] 일시 정지 \(게임 시각 ([\d.]+)초\)' | Select-Object -First 1
$t1 = $lg | Select-String '\[Emulator\] 지점 1 을\(를\) 저장했습니다 \(게임 시각 ([\d.]+)초\)' | Select-Object -First 1
$t2 = $lg | Select-String '\[Emulator\] 지점 2 을\(를\) 저장했습니다 \(게임 시각 ([\d.]+)초\)' | Select-Object -First 1
if (-not $tp -or -not $t1 -or -not $t2) { Write-Host '✖ Emulator 일시 정지 · 지점 저장 로그가 없습니다'; exit 1 }
$a = [double]$tp.Matches[0].Groups[1].Value; $b = [double]$t1.Matches[0].Groups[1].Value; $c = [double]$t2.Matches[0].Groups[1].Value
Write-Host "일시 정지 $a 초 · 지점 1 $b 초 · 지점 2 $c 초"
if ([math]::Abs($b - $a) -gt 0.25) { Write-Host '✖ 일시 정지 중에 게임 시각이 흘렀습니다'; exit 1 }
if ($c - $b -lt 0.7) { Write-Host '✖ 계속한 뒤 게임 시각이 늘지 않았습니다'; exit 1 }
$pt = Get-ChildItem "EmuGame\emulator\points" -Recurse -Filter point.json -ErrorAction SilentlyContinue   # (0.10.2) 지점 = 프로젝트/emulator/points/N/point.json
if (@($pt).Count -lt 2) { Write-Host '✖ 지점 파일 (프로젝트\emulator\points\N\point.json) 이 2개가 아닙니다'; exit 1 }
$pj = Get-Content $pt[0].FullName -Raw -Encoding utf8 | ConvertFrom-Json
if ($pj.format -ne 'jdh-emulator-point' -or $null -eq $pj.gameTimeMs -or $null -eq $pj.seed) { Write-Host "✖ point.json 모양이 다릅니다: $($pj | ConvertTo-Json -Compress)"; exit 1 }
# 실행 중에 지점 1 불러오기 → 앞 실행을 멈추고 다시 실행 → 지점에 도착 → 멈추지 않고 계속 돎 (0.9.6: 불러오면 굳던 것)
if (-not (Select-String -Path jbdev-shot-emu.log -Pattern '\[emushot\] loadpt btn=1 arrive=1 running=1 fail=0' -Quiet -Encoding utf8)) { Write-Host '✖ 지점 불러오기 뒤 지점에 도착해 계속 돌지 않았습니다'; exit 1 }
# (0.9.6b) 편집: 「편집」 단추 → 게임 창을 누르면 오른쪽 칸에 고른 오브젝트 (mint) · 「편집 끝」
if (-not (Select-String -Path jbdev-shot-emu.log -Pattern '\[emushot\] edit btn=1 game=1' -Quiet -Encoding utf8)) { Write-Host '✖ Emulator 「편집」 단추 · 게임 창이 없습니다'; exit 1 }
if (-not (Select-String -Path jbdev-shot-emu.log -Pattern '\[emushot\] edit btn=1 game=1 sel=1' -Quiet -Encoding utf8)) { Write-Host '::warning::편집 모드에서 누른 오브젝트가 오른쪽 칸에 나오지 않았습니다 (jbdev-shot-emu-edit.bmp 참고)' }
# (0.10.0) 게임 화면 우클릭 (진짜 마우스 · 편집기에 포커스가 있는 채로) = 오버레이 · 빈 곳 우클릭 = 닫기
Select-String -Path jbdev-shot-emu.log -Pattern '\[emushot\] rclick' -Encoding utf8 | ForEach-Object { Write-Host $_.Line }
if (-not (Select-String -Path jbdev-shot-emu.log -Pattern '\[emushot\] rclick game=1 state=ok 1 \w+ \S+ \d+ \d 1 .* close=ok \d \w+ \S* ?\d+ \d 0 ' -Quiet -Encoding utf8)) { Write-Host '::warning::게임 화면 우클릭으로 오버레이가 열리지 않았거나 닫히지 않았습니다 (jbdev-shot-emu-ovl.bmp 참고)' }
if (-not (Select-String -Path jbdev-shot-emu.log -SimpleMatch '[emushot] objpane shown=1' -Quiet -Encoding utf8)) { Write-Host '✖ 오브젝트 창 (왼쪽 도구 창 줄) 이 열리지 않았습니다'; exit 1 }
if (-not (Select-String -Path jbdev-shot-emu.log -SimpleMatch '[emushot] full btn=1 hidden=1 max=1 end=1 back=1' -Quiet -Encoding utf8)) { Write-Host '✖ Emulator 전체화면 (칸 숨김 · 모니터 가득 · 화면 복귀) 이 맞지 않습니다'; exit 1 }
if (-not (Select-String -Path jbdev-shot-emu.log -SimpleMatch '[emushot] editoff=1' -Quiet -Encoding utf8)) { Write-Host '✖ 「편집 끝」 단추가 없습니다'; exit 1 }
