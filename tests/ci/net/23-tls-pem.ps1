# (0.10.1) zer.hostTls 의 PEM 인증서 (fullchain.pem + privkey.pem · Let's Encrypt 꼴) · 디스크의 인증서가 바뀌면 다시 읽기
#   A = ECDSA P-256 (PKCS#8) · B = RSA 2048 (PKCS#8) — 둘 다 시험용 CA 가 서명 · JB_TLS_RECHECK=1 (1초마다 다시 봄)
$bad = 0
$now = [DateTimeOffset]::Now
$caKey = [Security.Cryptography.RSA]::Create(2048)
$caReq = [Security.Cryptography.X509Certificates.CertificateRequest]::new('CN=JB Test CA', $caKey, 'SHA256', [Security.Cryptography.RSASignaturePadding]::Pkcs1)
$caReq.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509BasicConstraintsExtension]::new($true, $false, 0, $true))
$caCert = $caReq.CreateSelfSigned($now.AddDays(-1), $now.AddDays(2))
function Leaf($req, [byte]$tag) {
    $san = [Security.Cryptography.X509Certificates.SubjectAlternativeNameBuilder]::new(); $san.AddDnsName('localhost'); $san.AddIpAddress([Net.IPAddress]::Loopback)
    $req.CertificateExtensions.Add($san.Build())
    $req.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509BasicConstraintsExtension]::new($false, $false, 0, $false))
    $gen = [Security.Cryptography.X509Certificates.X509SignatureGenerator]::CreateForRSA($caKey, [Security.Cryptography.RSASignaturePadding]::Pkcs1)   # CA (RSA) 가 서명 · 잎이 ECDSA 여도
    return $req.Create($caCert.SubjectName, $gen, $now.AddDays(-1), $now.AddDays(1), [byte[]]@(0x11, $tag, 3, 4, 5, 6, 7, 8))
}
$ka = [Security.Cryptography.ECDsa]::Create([Security.Cryptography.ECCurve+NamedCurves]::nistP256)
$ca_ = Leaf ([Security.Cryptography.X509Certificates.CertificateRequest]::new('CN=localhost', $ka, 'SHA256')) 1
$kb = [Security.Cryptography.RSA]::Create(2048)
$cb_ = Leaf ([Security.Cryptography.X509Certificates.CertificateRequest]::new('CN=localhost', $kb, 'SHA256', [Security.Cryptography.RSASignaturePadding]::Pkcs1)) 2
$live = Join-Path (Get-Location) 'tls-live'; New-Item -ItemType Directory $live -Force | Out-Null
function Put($cert, $key, [int]$sec) {
    [IO.File]::WriteAllText("$live\fullchain.pem", $cert.ExportCertificatePem() + "`n" + $caCert.ExportCertificatePem() + "`n")
    [IO.File]::WriteAllText("$live\privkey.pem", $key.ExportPkcs8PrivateKeyPem() + "`n")
    foreach ($f in 'fullchain.pem', 'privkey.pem') { (Get-Item "$live\$f").LastWriteTime = (Get-Date).AddSeconds($sec) }
}
Put $ca_ $ka 0
$lv = $live -replace '\\', '/'
dist\bin\jdh.exe new project TlsGame; if ($LASTEXITCODE) { exit 1 }
Set-Content TlsGame\main.jb @"
Use jawbreaker call jaw;
Use Zerver call zer;
run{
    zer.hostTls("srv", 7446, "$lv/fullchain.pem", "$lv/privkey.pem");
    zer.route("srv", "/*");
    var bit call going = true;
    loop [going]{
        var compound call m = [];
        zer.receive("srv") as ("m");
        if [m[1] == "http"]{
            var compound call s = zer.stats("srv");
            zer.reply("srv", m[5], "tls=" + s["tls"] + " reloads=" + s["tlsReloads"]);
            if [m[4][4] == "/quit"]{ going = false; }
        }
    }
    jaw.wait(300);
    jaw.terminate();
}
"@ -Encoding utf8
$env:JB_TLS_RECHECK = '1'; $env:SDL_VIDEODRIVER = 'dummy'; $env:SDL_AUDIODRIVER = 'dummy'
Set-Content tls-in.txt '' -Encoding ascii
$p = Start-Process (Resolve-Path dist\bin\jdh.exe).Path -ArgumentList 'run', 'TlsGame' -RedirectStandardInput tls-in.txt -RedirectStandardOutput tls-out.txt -RedirectStandardError tls-err.txt -PassThru
for ($w = 0; $w -lt 240; $w++) { try { $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7446); $tc.Close(); break } catch { Start-Sleep -Milliseconds 250 } }
Start-Sleep -Milliseconds 300
function Probe([string]$path) {   # 받은 인증서의 지문 · 답 본문
    $script:seen = $null
    try {
        $tc = [Net.Sockets.TcpClient]::new('127.0.0.1', 7446); $tc.ReceiveTimeout = 10000
        $ss = [Net.Security.SslStream]::new($tc.GetStream(), $false, { param($s, $c, $ch, $e) $script:seen = $c.GetCertHashString(); $true })
        $ss.AuthenticateAsClient('localhost')
        $req = [Text.Encoding]::ASCII.GetBytes("GET $path HTTP/1.1`r`nHost: localhost`r`nConnection: close`r`n`r`n"); $ss.Write($req, 0, $req.Length); $ss.Flush()
        $body = [IO.StreamReader]::new($ss).ReadToEnd(); $tc.Close()
        return @{ thumb = $script:seen; body = ($body -split "`r`n`r`n", 2)[-1] }
    } catch { return @{ thumb = $script:seen; body = "오류: $($_.Exception.Message)" } }
}
$r1 = Probe '/a'; Write-Host "  1: $($r1.thumb) $($r1.body)"
if ($r1.thumb -ne $ca_.Thumbprint -or $r1.body -ne 'tls=1 reloads=0') { Write-Host "✖ PEM (ECDSA) 인증서로 열지 못했습니다"; $bad++ }
Start-Sleep -Milliseconds 1200; Put $cb_ $kb 5; Start-Sleep -Milliseconds 1500
$null = Probe '/b'; $r2 = Probe '/c'; Write-Host "  2: $($r2.thumb) $($r2.body)"
if ($r2.thumb -ne $cb_.Thumbprint -or $r2.body -ne 'tls=1 reloads=1') { Write-Host "✖ 바뀐 인증서 (RSA) 를 다시 읽지 못했습니다"; $bad++ }
# 짝이 맞지 않는 새 파일 (인증서만 바뀜) → 옛 것을 계속 씀
Start-Sleep -Milliseconds 1200; [IO.File]::WriteAllText("$live\fullchain.pem", $ca_.ExportCertificatePem() + "`n"); (Get-Item "$live\fullchain.pem").LastWriteTime = (Get-Date).AddSeconds(9); Start-Sleep -Milliseconds 1500
$r3 = Probe '/d'; Write-Host "  3: $($r3.thumb) $($r3.body)"
if ($r3.thumb -ne $cb_.Thumbprint -or $r3.body -ne 'tls=1 reloads=1') { Write-Host "✖ 짝이 맞지 않는 인증서로 바꿔 버렸습니다 (옛 것을 써야 함)"; $bad++ }
$null = Probe '/quit'
if (-not $p.WaitForExit(30000)) { $p.Kill(); Write-Host '✖ 30초 안에 끝나지 않았습니다'; $bad++ }
Remove-Item Env:JB_TLS_RECHECK
(Get-Content tls-out.txt -Encoding utf8) + (Get-Content tls-err.txt -Encoding utf8)
if ($bad) { exit 1 }
