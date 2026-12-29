# Recorder: EXE 로 만든 게임을 --record 로 화면 없이 녹화 — MP4 (Media Foundation · H.264) 이면 ftyp · moov 상자 확인
#   이 PC 에 H.264 인코더가 없으면 실행기가 AVI (MJPEG) 로 바꿔 저장 — 그때는 경고만 (RIFF · 프레임 수 확인)
#   매크로 (--rec-macro) 로 오른쪽 키 → 상자가 움직였는지는 리눅스 시험 (tests/recorder.sh) 에서 봄
$env:JDH_HOME = ''; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
$bad = 0
dist\bin\jdh.exe new project RecGame > $null; Copy-Item tests\fixtures\rec-main.jb RecGame\main.jb -Force
dist\bin\jdh.exe build exe RecGame -o RecGame.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ Recorder EXE 를 만들지 못했습니다'; exit 1 }
Set-Content rec-macro.txt -Encoding ascii -Value "300 d right`n1300 u right"
Remove-Item rec.mp4, rec.avi -ErrorAction SilentlyContinue
$p = Start-Process .\RecGame.exe -ArgumentList '--hide', '--mute', '--size', '640x360', '--record', 'rec.mp4', '--rec-fps', '30', '--rec-max', '2000', '--rec-macro', 'rec-macro.txt', '--rec-status', 'rec-status.txt' -RedirectStandardOutput rec-out.txt -RedirectStandardError rec-err.txt -PassThru
if (-not $p.WaitForExit(120000)) { $p.Kill(); Write-Host '✖ 녹화가 끝나지 않았습니다'; $bad++ }
$o = (Get-Content rec-out.txt, rec-err.txt -Encoding utf8 -ErrorAction SilentlyContinue) -join "`n"; $o
if ($o -notlike '*녹화를 마쳤습니다*') { Write-Host '✖ 녹화 끝 줄이 없습니다'; $bad++ }
if (Test-Path rec-status.txt) { $st = Get-Content rec-status.txt -Raw; Write-Host "상태 파일: $st"; if ($st -notlike '*done*') { Write-Host '✖ 상태 파일이 done 이 아닙니다'; $bad++ } } else { Write-Host '✖ 상태 파일 없음'; $bad++ }
if (Test-Path rec.mp4) {
  $b = [IO.File]::ReadAllBytes("$PWD\rec.mp4"); $t = [Text.Encoding]::ASCII.GetString($b)
  Write-Host "rec.mp4 $($b.Length) 바이트"
  if ($t.Substring(4, 4) -ne 'ftyp') { Write-Host '✖ MP4 ftyp 상자 없음'; $bad++ }
  if ($t.IndexOf('moov') -lt 0) { Write-Host '✖ MP4 moov 상자 없음 (마무리 안 됨)'; $bad++ }
  if ($t.IndexOf('avc1') -lt 0) { Write-Host '✖ H.264 (avc1) 아님'; $bad++ }
  if ($t.IndexOf('mp4a') -lt 0) { Write-Host '✖ 소리 줄 (AAC · mp4a) 없음'; $bad++ }
  if ($b.Length -lt 2000) { Write-Host '✖ MP4 가 너무 작습니다'; $bad++ }
  Write-Host '✔ MP4 (H.264) 녹화'
} elseif (Test-Path rec.avi) {
  $b = [IO.File]::ReadAllBytes("$PWD\rec.avi"); $t = [Text.Encoding]::ASCII.GetString($b, 0, [Math]::Min(512, $b.Length))
  if ($t.Substring(0, 4) -ne 'RIFF' -or $t.IndexOf('MJPG') -lt 0) { Write-Host '✖ AVI 모양이 아닙니다'; $bad++ }
  Write-Host '⚠ 이 PC 에서는 MP4 인코더를 쓰지 못해 AVI (MJPEG) 로 저장했습니다'
} else { Write-Host '✖ 녹화 파일이 없습니다'; $bad++ }
# 소리 없이 (--rec-sound 0): 소리 줄이 없어야 함
$p = Start-Process .\RecGame.exe -ArgumentList '--hide', '--mute', '--size', '640x360', '--record', 'recns.mp4', '--rec-fps', '30', '--rec-max', '500', '--rec-sound', '0' -RedirectStandardOutput recns-out.txt -RedirectStandardError recns-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill(); Write-Host '✖ 소리 없는 녹화가 끝나지 않았습니다'; $bad++ }
$n = if (Test-Path recns.mp4) { 'recns.mp4' } else { 'recns.avi' }
if (-not (Test-Path $n)) { Write-Host '✖ 소리 없는 녹화 파일이 없습니다'; $bad++ }
else { $x = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes("$PWD\$n")); if ($x.Contains('mp4a') -or $x.Contains('auds')) { Write-Host "✖ ${n}: 소리를 껐는데 소리 줄이 있습니다"; $bad++ } else { Write-Host "✔ 소리 없는 녹화 $n" } }
# 동영상 (can.setVideoPlayer): 방금 녹화한 파일을 다시 틀어 봄 — .mp4 = Media Foundation 으로 풂 · 묶인 EXE 안의 파일
$v = if (Test-Path rec.mp4) { 'rec.mp4' } else { 'rec.avi' }
dist\bin\jdh.exe new project VideoGame > $null; Copy-Item $v VideoGame\
(Get-Content tests\fixtures\video-main.jb -Raw -Encoding utf8).Replace('clip.avi', $v) | Set-Content VideoGame\main.jb -Encoding utf8
dist\bin\jdh.exe build exe VideoGame -o VideoGame.exe > $null; if ($LASTEXITCODE) { Write-Host '✖ 동영상 EXE 를 만들지 못했습니다'; exit 1 }
$p = Start-Process .\VideoGame.exe -ArgumentList '--hide', '--mute' -RedirectStandardOutput vid-out.txt -RedirectStandardError vid-err.txt -PassThru
if (-not $p.WaitForExit(60000)) { $p.Kill(); Write-Host '✖ 동영상 시험이 끝나지 않았습니다'; $bad++ }
$o = @(Get-Content vid-out.txt, vid-err.txt -Encoding utf8 -ErrorAction SilentlyContinue); $o
foreach ($t in 'length ok', 'size ok', 'play ok', 'pause ok', 'hold ok', 'off ok', 'loop ok', 'loop off ok', 'seek ok', 'ok') { if ($o -notcontains "video $t") { Write-Host "✖ 동영상 ($v): video $t 없음"; $bad++ } }
if ($bad) { exit 1 }
Write-Host '✔ Recorder 시험 통과'
