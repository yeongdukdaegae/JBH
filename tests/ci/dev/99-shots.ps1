# 창 그림 (PNG 를 base64 로 로그에 — 내려받지 않고 볼 수 있게)
if (Test-Path jbdev-shot.log) { Get-Content jbdev-shot.log -Encoding utf8 | Select-Object -Last 30 }
Add-Type -AssemblyName System.Drawing
foreach ($n in @('jbdev-shot-welcome', 'jbdev-shot', 'jbdev-shot-ac', 'jbdev-shot-img', 'jbdev-shot-aud', 'jbdev-shot-set', 'jbdev-shot-apk', 'jbdev-shot-newfile', 'jbdev-shot-port', 'jbdev-shot-dark', 'jbdev-shot-light', 'jbdev-shot-set-light', 'jbdev-shot-tree', 'jbdev-shot-emu-preview', 'jbdev-shot-emu-preview-pw', 'jbdev-shot-emu-run', 'jbdev-shot-emu-run-pw', 'jbdev-shot-emu-objects', 'jbdev-shot-emu-objects-pw', 'jbdev-shot-emu-full', 'jbdev-shot-emu-full-pw', 'jbdev-shot-emu-pause', 'jbdev-shot-emu-pause-pw', 'jbdev-shot-emu-edit', 'jbdev-shot-emu-edit-pw', 'jbdev-shot-emurig-rig-ed', 'jbdev-shot-emurig-rig', 'jbdev-shot-emurig-rig-pw')) {
  if (-not (Test-Path "$n.bmp")) { continue }
  $img = [System.Drawing.Image]::FromFile("$PWD\$n.bmp"); $img.Save("$PWD\$n.png", [System.Drawing.Imaging.ImageFormat]::Png); $img.Dispose()
  $s = [Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\$n.png")); Write-Host "SHOT $n $($s.Length)"
  for ($i = 0; $i -lt $s.Length; $i += 8000) { Write-Host ("SHOTL $n " + $s.Substring($i, [Math]::Min(8000, $s.Length - $i))) }
}
