# (0.9.7a) Emulator: 3D 장면 (도로 · 가로등 · 사람 모양) 을 탭에서 실행 → 전체화면 · 편집 · 피벗 도구로 묶음 human 을 고름 (부분 피벗 = 관절 점)
$env:JDH_HOME = ''; $env:JDH_LANG = 'ko'; $env:JDH_EXPERIMENTAL = '1'; $env:JDH_EMUSEL = 'human'
dist\bin\jdh.exe new project EmuRig; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\emu-rig.jb EmuRig\main.jb -Force
dist\bin\jdh.exe check EmuRig; if ($LASTEXITCODE) { Write-Host '✖ emu-rig.jb 검사 실패'; exit 1 }
Set-Content "$env:APPDATA\JDH\plugins.txt" "emulator" -Encoding ascii
$p = Start-Process dist\bin\jbdev.exe -ArgumentList '--emushot', "$PWD\EmuRig", "$PWD\jbdev-shot-emurig" -PassThru
if (-not $p.WaitForExit(600000)) { $p.Kill(); Write-Host '✖ 10분 안에 끝나지 않았습니다'; if (Test-Path jbdev-shot-emurig.live.log) { Get-Content jbdev-shot-emurig.live.log -Encoding utf8 | Select-Object -Last 40 } }
Remove-Item "$env:APPDATA\JDH\plugins.txt" -ErrorAction SilentlyContinue; $env:JDH_EMUSEL = ''
if (Test-Path jbdev-shot-emurig.log) { Get-Content jbdev-shot-emurig.log -Encoding utf8 | Select-String 'emushot|Emulator' }
if (-not (Select-String -Path jbdev-shot-emurig.log -SimpleMatch '[emushot] rig full=1 edit=1 tool=1 sel=1' -Quiet -Encoding utf8)) { Write-Host '::warning::Emulator 사람 모양 그림: 전체화면 · 편집 · 피벗 · 고르기 중 안 된 것이 있습니다 (jbdev-shot-emurig-rig 참고)' }
foreach ($n in @('jbdev-shot-emurig-camfree')) { if (Test-Path "$n.bmp") {   # (0.9.8) 카메라 벗어나기 그림을 로그에도 (SHOTL · 아티팩트를 못 받는 곳에서 보려고)
  Add-Type -AssemblyName System.Drawing; $img = [System.Drawing.Image]::FromFile("$PWD\$n.bmp"); $img.Save("$PWD\$n.png", [System.Drawing.Imaging.ImageFormat]::Png); $img.Dispose()
  $s = [Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\$n.png")); for ($i = 0; $i -lt $s.Length; $i += 8000) { Write-Host ("SHOTL $n " + $s.Substring($i, [Math]::Min(8000, $s.Length - $i))) } } }
exit 0
