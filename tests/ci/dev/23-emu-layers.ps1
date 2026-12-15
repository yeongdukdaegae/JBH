# (0.10.2) Emulator 층 목록 · 장면 보기 — 멈춘 화면을 오브젝트 / 캔버스(UI) 층으로 · 장면 메뉴로 멈춘 장면 보기 (그림을 로그에)
$env:JDH_HOME = ''; $env:JDH_LANG = 'ko'; $env:JDH_EXPERIMENTAL = '1'; $env:JDH_EMULAY = '1'
dist\bin\jdh.exe new project LayGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\layers-main.jb LayGame\main.jb -Force
if (-not (Test-Path "$env:APPDATA\JDH\plugins\emulator")) {
  dist\bin\jdh.exe plugin build sdk\plugins\emulator; if ($LASTEXITCODE) { exit 1 }
  dist\bin\jdh.exe plugin pack sdk\plugins\emulator -o emulator.jbp; if ($LASTEXITCODE) { exit 1 }
  dist\bin\jdh.exe plugin install emulator.jbp --yes; if ($LASTEXITCODE) { exit 1 }
}
Set-Content "$env:APPDATA\JDH\plugins.txt" "emulator" -Encoding ascii
$p = Start-Process dist\bin\jbdev.exe -ArgumentList '--emushot', "$PWD\LayGame", "$PWD\jbdev-shot-lay" -PassThru
if (-not $p.WaitForExit(300000)) { $p.Kill(); Write-Host '✖ 5분 안에 끝나지 않았습니다'; if (Test-Path jbdev-shot-lay.live.log) { Get-Content jbdev-shot-lay.live.log -Encoding utf8 | Select-Object -Last 30 }; exit 1 }
Remove-Item Env:JDH_EMULAY
if (Test-Path jbdev-shot-lay.log) { Get-Content jbdev-shot-lay.log -Encoding utf8 | Select-String 'emushot|Emulator' }
Add-Type -AssemblyName System.Drawing
foreach ($n in @('jbdev-shot-lay-run', 'jbdev-shot-lay-layers', 'jbdev-shot-lay-scene', 'jbdev-shot-lay-scene0')) {
  if (-not (Test-Path "$n.bmp")) { Write-Host "없음: $n"; continue }
  $img = [System.Drawing.Image]::FromFile("$PWD\$n.bmp"); $img.Save("$PWD\$n.png", [System.Drawing.Imaging.ImageFormat]::Png); $img.Dispose()
  $s = [Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\$n.png")); Write-Host "SHOT $n $($s.Length)"
  for ($i = 0; $i -lt $s.Length; $i += 8000) { Write-Host ("SHOTL $n " + $s.Substring($i, [Math]::Min(8000, $s.Length - $i))) }
}
if (-not (Select-String -Path jbdev-shot-lay.log -Pattern '\[emushot\] layers pane=1 scene1=1 scene0=1' -Quiet -Encoding utf8)) { Write-Host '::warning::층 목록 · 장면 메뉴 그림이 다 찍히지 않았습니다' }
exit 0
