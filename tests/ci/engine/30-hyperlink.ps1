# 하이퍼링크 시험 ([[주소|색]] — print 는 터미널 링크 (OSC 8 + 색) · 글자 오브젝트를 누르면 연다 (JDH_LINK_LOG = 열지 않고 찍음) — 웹 시험과 같은 main.jb)
$env:JDH_HOME = ''
dist\bin\jdh.exe new project LinkGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\link-main.jb LinkGame\main.jb -Force
dist\bin\jdh.exe build exe LinkGame -o Link.exe; if ($LASTEXITCODE) { exit 1 }
$env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'; $env:JDH_LINK_LOG = '1'
for ($try = 1; $try -le 2; $try++) {   # 누르기는 시간에 맞춘 입력 — 러너가 느려 빗나가면 한 번 더
  $p = Start-Process .\Link.exe -ArgumentList '--keys', '1800:click@40;0:d,1850:click@40;0:u,1900:click@-200;0:d,1950:click@-200;0:u,2000:click@0;-150:d,2050:click@0;-150:u' -RedirectStandardOutput link-out.txt -RedirectStandardError link-err.txt -PassThru
  if (-not $p.WaitForExit(60000)) { $p.Kill(); Write-Error '1분 안에 끝나지 않았습니다'; exit 1 }
  if (@(Get-Content link-out.txt -Encoding utf8 | Where-Object { $_ -like '`[link`]*' }).Count -eq 2) { break }
  Write-Host "⚠ 하이퍼링크 누르기 $try 번째 — 다시 해 봄"
}
Get-Content link-err.txt -Encoding utf8
$raw = Get-Content link-out.txt -Encoding utf8
$got = $raw | ForEach-Object { $_ -replace "\x1b\]8;;[^\x1b]*\x1b\\|\x1b\[[0-9;]*m", '' }; $got
$expect = @('방문: www.yaju.com 끝', 'https://example.com/a?b=%20c', 'xjaw.dev', '[[1, 2], [3]]', '[link] https://www.yaju.com', '[link] https://jaw.dev')
$bad = 0
foreach ($e in $expect) { if ($got -notcontains $e) { Write-Host "✖ 없음: $e"; $bad++ } }
if (($got | Where-Object { $_ -like '`[link`]*' }).Count -ne 2) { Write-Host '✖ 링크가 아닌 곳을 눌러도 열림'; $bad++ }
if (-not ($raw | Where-Object { $_.Contains("$([char]27)]8;;https://www.yaju.com$([char]27)\$([char]27)[38;2;255;209;102m") })) { Write-Host '✖ 터미널 링크 꼴이 아님'; $bad++ }
if ($bad) { exit 1 }
