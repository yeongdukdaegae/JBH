# CI 시험 실행기 (build.yml 의 test 묶음): tests/ci/<묶음>/*.ps1 을 이름 차례로 하나씩 · 따로 프로세스로
#   pwsh tests/ci/run.ps1 <묶음>   (저장소 맨 위에서 · dist\ 가 있어야 함)
#   - 각 파일은 예전 build.yml 의 한 단계와 같게 돎: 앞에 $ErrorActionPreference = 'stop' · 끝에 exit $LASTEXITCODE (GitHub 의 pwsh 단계와 같음)
#   - 떨어지면: 그 시험이 띄운 프로세스 · 저장소 맨 위에 새로 생긴 파일/폴더를 치우고 한 번 더 → 또 떨어지면 실패 · 두 번째에 통과하면 ⚠ 경고만
#     (예전: 시험 하나가 가끔 떨어지면 22분짜리 전체를 다시 돌림 → 지금: 그 시험만 다시 · 묶음도 따로 다시 돌릴 수 있음)
#   - 시험 하나가 TimeoutMin 분을 넘기면 프로세스 나무째 끝내고 실패로 셈 (CI 가 멈춘 채 기다리지 않게)
#   - 결과 표는 GitHub 의 Summary 에
param([Parameter(Mandatory = $true)][string]$Group, [int]$TimeoutMin = 12)
$ErrorActionPreference = 'Continue'
$root = (Get-Location).Path
$dir = Join-Path $PSScriptRoot $Group
if (-not (Test-Path $dir)) { Write-Host "✖ 시험 묶음이 없습니다: $Group"; exit 1 }
$files = @(Get-ChildItem $dir -File -Filter *.ps1 | Sort-Object Name)
$tmpDir = if ($env:RUNNER_TEMP) { $env:RUNNER_TEMP } else { [IO.Path]::GetTempPath() }
$KILL = @('node', 'python', 'py', 'php', 'php-cgi', 'cmd', 'pwsh', 'powershell', 'jdh', 'jbdev', 'PortBreaker', 'curl', 'openssl')

function Invoke-Test($f) {
    $tmp = Join-Path $tmpDir ("ci-$Group-" + $f.BaseName + ".ps1")
    $body = "`$ErrorActionPreference = 'stop'`n" + [IO.File]::ReadAllText($f.FullName) + "`nif ((Test-Path -LiteralPath variable:\LASTEXITCODE)) { exit `$LASTEXITCODE }`n"
    [IO.File]::WriteAllText($tmp, $body, (New-Object Text.UTF8Encoding $false))
    $psi = New-Object Diagnostics.ProcessStartInfo 'pwsh'
    $psi.Arguments = "-NoProfile -NonInteractive -Command "". '$tmp'"""
    $psi.UseShellExecute = $false; $psi.WorkingDirectory = $root
    $p = [Diagnostics.Process]::Start($psi)
    if (-not $p.WaitForExit($TimeoutMin * 60000)) {
        Write-Host "✖ $TimeoutMin 분 안에 끝나지 않아 끝냅니다: $($f.Name)"
        & taskkill /PID $p.Id /T /F 2>&1 | Out-Null; $p.WaitForExit(10000) | Out-Null
        return 124
    }
    $p.WaitForExit()
    return $p.ExitCode
}
function Clear-After($t0, $before) {   # 다시 돌리기 전에: 그 시험이 띄운 프로세스 · 새로 생긴 맨 위 파일/폴더
    Get-Process -ErrorAction SilentlyContinue | Where-Object {
        $_.Id -ne $PID -and ($KILL -contains $_.ProcessName -or ($_.Path -and $_.Path.StartsWith($root, [StringComparison]::OrdinalIgnoreCase))) -and
        $(try { $_.StartTime -gt $t0 } catch { $false })
    } | ForEach-Object { Write-Host "  · 남은 프로세스 끝냄: $($_.ProcessName) ($($_.Id))"; & taskkill /PID $_.Id /T /F 2>&1 | Out-Null }
    Start-Sleep -Milliseconds 500
    foreach ($n in (Get-ChildItem $root -Force | ForEach-Object Name)) {
        if ($before -notcontains $n) { Write-Host "  · 새로 생긴 것 지움: $n"; Remove-Item (Join-Path $root $n) -Recurse -Force -ErrorAction SilentlyContinue }
    }
}

$rows = @(); $failed = 0
foreach ($f in $files) {
    $title = (Get-Content $f.FullName -TotalCount 1 -Encoding utf8) -replace '^#\s*', ''
    $before = @(Get-ChildItem $root -Force | ForEach-Object Name)
    $res = '통과'; $sw = [Diagnostics.Stopwatch]::StartNew()
    for ($try = 1; $try -le 2; $try++) {
        $t0 = Get-Date
        Write-Host "::group::[$Group] $($f.Name)$(if ($try -gt 1) { ' (다시)' }) — $title"
        $code = Invoke-Test $f
        Write-Host "::endgroup::"
        if ($code -eq 0) { if ($try -gt 1) { $res = '다시 돌려 통과'; Write-Host "::warning title=다시 돌려 통과 ($Group)::$($f.Name) — 처음엔 종료 코드 $first" } ; break }
        if ($try -eq 1) { $first = $code; Write-Host "⚠ $($f.Name) 종료 코드 $code — 치우고 한 번 더 돌립니다"; Clear-After $t0 $before }
        else { $res = "실패 ($first → $code)"; $failed++; Write-Host "::error title=시험 실패 ($Group)::$($f.Name) — 두 번 다 떨어짐 (종료 코드 $first · $code)" }
    }
    $rows += [pscustomobject]@{ n = $f.Name; r = $res; s = [int]$sw.Elapsed.TotalSeconds; t = $title }
}
$md = "### 시험 묶음 $Group`n`n| 시험 | 결과 | 초 |`n|---|---|---|`n" + (($rows | ForEach-Object { "| $($_.n) | $($_.r) | $($_.s) |" }) -join "`n") + "`n"
Write-Host $md
if ($env:GITHUB_STEP_SUMMARY) { Add-Content $env:GITHUB_STEP_SUMMARY $md -Encoding utf8 }
if ($failed) { exit 1 }
exit 0
