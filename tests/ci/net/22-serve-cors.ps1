# (0.10.1) zer.serve · zer.cors — EXE 로 구움 (public/ 은 EXE 에 든 파일) → curl 로 정적 파일 · 폴더 301 · 304 · 막는 경로 · CORS (허용 · 거절 · 미리 묻기)
dist\bin\jdh.exe new project ServeGame; if ($LASTEXITCODE) { exit 1 }
Copy-Item tests\fixtures\serve-main.jb ServeGame\main.jb -Force
New-Item -ItemType Directory ServeGame\public\docs, ServeGame\public\.secret -Force | Out-Null
Set-Content ServeGame\public\index.html '<h1>home</h1>' -Encoding ascii -NoNewline
Set-Content ServeGame\public\app.js 'console.log(1)' -Encoding ascii -NoNewline
Set-Content ServeGame\public\docs\index.html 'DOCS' -Encoding ascii -NoNewline
Set-Content ServeGame\public\.secret\k.txt 'KEY' -Encoding ascii -NoNewline
dist\bin\jdh.exe build exe ServeGame -o Serve.exe; if ($LASTEXITCODE) { exit 1 }
$env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
$p = Start-Process .\Serve.exe -ArgumentList '--no-box' -RedirectStandardOutput serve-out.txt -RedirectStandardError serve-err.txt -PassThru
for ($w = 0; $w -lt 240; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7093); $tc.Close(); break } catch { Start-Sleep -Milliseconds 250 } }
Start-Sleep -Milliseconds 300
$U = 'http://127.0.0.1:7093'; $bad = 0
function Code($a) { (curl.exe -s -o NUL -w '%{http_code}' --max-time 10 @a) }
function Hdr($a) { (curl.exe -s -D - -o NUL --max-time 10 @a) -join "`n" }
$checks = @(
  @{ n = 'index'; c = (curl.exe -s --max-time 10 "$U/"); w = '<h1>home</h1>' },
  @{ n = 'js type'; c = [bool]((Hdr @("$U/app.js")) -match '(?im)^Content-Type: text/javascript'); w = $true },
  @{ n = 'folder 301'; c = (Code @("$U/docs")); w = '301' },
  @{ n = 'folder index'; c = (curl.exe -s --max-time 10 "$U/docs/"); w = 'DOCS' },
  @{ n = 'hidden 404'; c = (Code @("$U/.secret/k.txt")); w = '404' },
  @{ n = 'dotdot 404'; c = (Code @('--path-as-is', "$U/%2e%2e/main.jb")); w = '404' },
  @{ n = 'api'; c = (curl.exe -s --max-time 10 "$U/api/x"); w = 'api /api/x' }
)
$etag = ((Hdr @("$U/app.js")) -split "`n" | Where-Object { $_ -match '^ETag:' } | Select-Object -First 1) -replace '^ETag:\s*', '' -replace "`r", ''
$checks += @{ n = '304'; c = (Code @('-H', "If-None-Match: $etag", "$U/app.js")); w = '304' }
$checks += @{ n = 'cors ok'; c = [bool]((Hdr @('-H', 'Origin: https://ok.example', "$U/api/c")) -match '(?im)^Access-Control-Allow-Origin: https://ok.example'); w = $true }
$checks += @{ n = 'cors denied'; c = [bool]((Hdr @('-H', 'Origin: https://evil.example', "$U/api/d")) -match '(?im)^Access-Control-Allow-Origin'); w = $false }
$checks += @{ n = 'preflight'; c = [bool]((Hdr @('-X', 'OPTIONS', '-H', 'Origin: https://ok.example', '-H', 'Access-Control-Request-Method: POST', "$U/api/e")) -match '(?im)^Access-Control-Allow-Methods:'); w = $true }
# (0.10.1) zer.setHeader (Set-Cookie 두 줄 · Location) · zer.getCookie · getHeader — curl 이 쿠키를 받아 302 를 따라감
$lh = Hdr @("$U/api/login")
$checks += @{ n = 'set-cookie x2'; c = @($lh -split "`n" | Where-Object { $_ -match '^Set-Cookie: (sid=abc|theme=dark)' }).Count; w = 2 }
$checks += @{ n = 'location'; c = [bool]($lh -match '(?im)^Location: /api/me'); w = $true }
$checks += @{ n = 'cookie read'; c = (curl.exe -s -L -c cj.txt -b cj.txt -A 'jbtest/1' --max-time 10 "$U/api/login"); w = 'me sid=abc theme=dark ua=jbtest/1' }
foreach ($k in $checks) { if ($k.c -ne $k.w) { Write-Host "✖ $($k.n): 받은 값 '$($k.c)' (기대 '$($k.w)')"; $bad++ } else { Write-Host "  ✔ $($k.n)" } }
curl.exe -s --max-time 10 "$U/api/slow" | Out-Null   # (0.10.1) 처리 시간 — 200ms 를 넘으면 ⚠ · zer.stats 의 slowPath
curl.exe -s --max-time 10 "$U/api/quit" | Out-Null
if (-not $p.WaitForExit(30000)) { $p.Kill(); Write-Host '✖ 30초 안에 끝나지 않았습니다'; $bad++ }
$all = (Get-Content serve-out.txt -Encoding utf8) + (Get-Content serve-err.txt -Encoding utf8); $all
if (-not ($all | Where-Object { "$_" -match '정적 파일: / → public/ \(EXE 에 든 파일 [34] 개\)' })) { Write-Host '✖ EXE 에 든 public/ 파일 (3 ~ 4 개) 을 등록하지 않았습니다'; $bad++ }
if (-not ($all | Where-Object { "$_" -match '^⚠ GET /api/slow 처리 [0-9]+ms' })) { Write-Host '✖ 느린 요청 경고 (⚠ GET /api/slow 처리 …ms) 가 없습니다'; $bad++ }
if (-not ($all | Where-Object { "$_" -match '^serve done static=[1-9][0-9]* http=[1-9][0-9]* slow=GET /api/slow p95ok=1$' })) { Write-Host '✖ 끝 줄 (static · http 수) 이 없습니다'; $bad++ }
if ($bad) { exit 1 }
