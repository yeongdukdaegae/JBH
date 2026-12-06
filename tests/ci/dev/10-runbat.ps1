# run.bat 시험 (jdh new project 가 만든 run.bat → jdh run · 처음엔 컴파일 · 두 번째는 실행기를 다시 씀)
$env:JDH_HOME = ''; $env:PATH = "$PWD\dist\bin;$env:PATH"
dist\bin\jdh.exe new project RunGame; if ($LASTEXITCODE) { exit 1 }
if (-not (Test-Path RunGame\run.bat)) { Write-Error 'run.bat 이 없습니다'; exit 1 }
Set-Content RunGame\main.jb "Use jawbreaker call jaw;`r`n`r`nrun{`r`n    print(`"run ok 1`");`r`n}`r`n" -Encoding utf8
$o1 = cmd /c "RunGame\run.bat < nul" 2>&1 | Out-String; Write-Host $o1
if ($o1 -notmatch 'run ok 1') { Write-Error 'run.bat 이 main 을 실행하지 않았습니다'; exit 1 }
Set-Content RunGame\main.jb "Use jawbreaker call jaw;`r`n`r`nrun{`r`n    print(`"run ok 2`");`r`n}`r`n" -Encoding utf8
$t = Measure-Command { $script:o2 = cmd /c "RunGame\run.bat < nul" 2>&1 | Out-String }; Write-Host $o2; Write-Host "두 번째: $([int]$t.TotalSeconds)초"
if ($o2 -notmatch 'run ok 2') { Write-Error '고친 main 이 실행되지 않았습니다'; exit 1 }
if ($o2 -notmatch '실행기는 그대로') { Write-Error '두 번째에도 실행기를 다시 컴파일했습니다'; exit 1 }
