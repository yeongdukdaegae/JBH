# 서버 콘솔 시험 (표준 입력의 /kick · /banip · /banid · /unban · 그 밖의 줄 = zer.receive "console" — jb · node · python · php)
$env:JDH_HOME = ''; $env:PATH = "$PWD\dist\bin;$env:PATH"; $env:JDH_NOPAUSE = '1'
$bad = 0
dist\bin\jdh.exe new project ConsoleSrv
Copy-Item tests\fixtures\console-main.jb ConsoleSrv\main.jb -Force
foreach ($c in @(@('dist\bin\jdh.exe', 'run', 'ConsoleSrv'), @('node', 'tests\console_back.js'), @('python', 'tests\console_back.py'), @('php', 'tests\console_back.php'))) {
  $o = node --experimental-websocket tests\console_test.js @c 2>&1
  if (-not ($o | Where-Object { "$_" -eq 'console test ok' })) { $o | ForEach-Object { Write-Host "  [$($c[0]) 1번째] $_" }; Write-Host "⚠ 다시 해 봄: $($c -join ' ')"; Start-Sleep -Seconds 1; $o = node --experimental-websocket tests\console_test.js @c 2>&1 }
  $o | ForEach-Object { Write-Host "  [$($c[0])] $_" }
  if (-not ($o | Where-Object { "$_" -eq 'console test ok' })) { Write-Host "✖ 서버 콘솔 시험 실패: $($c -join ' ')"; $bad++ }
}
if ($bad) { exit 1 }
