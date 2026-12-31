# Emulator 에 끼운 게임 위의 마우스 커서 — 코드 칸이 숨긴 커서 (입력하는 동안 포인터 숨기기) 가 게임 위에서 다시 보이는지
$env:JDH_HOME = ''; $env:JDH_LANG = 'ko'; $env:JDH_EXPERIMENTAL = '1'
dist\bin\jdh.exe new project CurGame; if ($LASTEXITCODE) { exit 1 }
Set-Content CurGame\main.jb "Use jawbreaker call jaw;`nUse DisPlayer call dis;`nrun{`n    dis.setDisplay();`n    dis.setupObject();`n}`n" -Encoding utf8
dist\bin\jdh.exe build exe CurGame -o CurGame.exe; if ($LASTEXITCODE) { exit 1 }
dist\toolchain\zig\zig.exe cc -target x86_64-windows-gnu -O1 -w -o emu_cursor.exe tests\emu_cursor.c -luser32; if ($LASTEXITCODE) { exit 1 }
foreach ($h in 0, 1) {
  $o = @(& .\emu_cursor.exe .\CurGame.exe $h); $c = $LASTEXITCODE; $o | ForEach-Object { Write-Host "  $_" }
  if ($c -eq 1 -and $h -eq 0) { Write-Host '::warning::이 컴퓨터는 커서가 원래 안 보입니다 (마우스 없음) — 건너뜀'; exit 0 }
  if ($c) { Write-Host "✖ 게임 위에서 커서가 보이지 않습니다 (숨김 $h)"; exit 1 }
}
Write-Host '✔ 게임 위에서 커서가 보입니다'
exit 0
