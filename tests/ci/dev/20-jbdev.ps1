# JawBreaker Dev. 시험 (네이티브 에디터 — 프로젝트를 열고 ▶ 실행 (run.bat) · 로그 칸에 출력 · 창 그림)
$env:JDH_HOME = ''; $env:JDH_LANG = 'ko'
# 플러그인 (C DLL): jdh plugin build · pack (.jbp) · install → plugins\hello\ · plugins.txt 로 켬 → selftest 가 불러온 수 · 명령 · 도구 창을 남김
dist\bin\jdh.exe plugin build sdk\plugins\hello; if ($LASTEXITCODE) { Write-Host '✖ 예제 플러그인을 빌드하지 못했습니다'; exit 1 }
# C++ 플러그인 (C · C++ 공용): --cpp 틀 + C 파일을 섞어 빌드 → DLL 이 생기는지
dist\bin\jdh.exe plugin new CppPl --cpp; Set-Content -Encoding utf8 CppPl\extra.c 'int cpl_c(int x) { void *p = 0; int *q = p; (void)q; return x + 1; }'
Add-Content -Encoding utf8 CppPl\CppPl.cpp "#include <string>`nextern `"C`" int cpl_c(int);`nJDH_PLUGIN int cpl_use(void) { std::wstring s = L`"ab`"; try { throw 1; } catch (int) {} return cpl_c((int)s.size()); }"
dist\bin\jdh.exe plugin build CppPl; if ($LASTEXITCODE -or -not (Test-Path CppPl\CppPl.dll)) { Write-Host '✖ C++ 플러그인을 빌드하지 못했습니다'; exit 1 }
Write-Host '[cpp-plugin] ok'
dist\bin\jdh.exe plugin pack sdk\plugins\hello -o hello.jbp; if ($LASTEXITCODE) { Write-Host '✖ .jbp 로 묶지 못했습니다'; exit 1 }
dist\bin\jdh.exe plugin install hello.jbp --yes; if ($LASTEXITCODE) { Write-Host '✖ .jbp 를 설치하지 못했습니다'; exit 1 }
if (-not (Test-Path "$env:APPDATA\JDH\plugins\hello\hello.dll")) { Write-Host '✖ plugins\hello\hello.dll 이 없습니다'; exit 1 }
Set-Content "$env:APPDATA\JDH\plugins.txt" "hello" -Encoding ascii
# OS 공통 칸 (u* · cv* · UTF-8) 만 쓰는 cvdemo — 리눅스 Dev. 와 같은 소스 → 도구 창 · 사이드바 · 탭 3 개 · 명령 2 개
dist\bin\jdh.exe plugin build sdk\plugins\cvdemo; if ($LASTEXITCODE) { Write-Host '✖ cvdemo (OS 공통 예제) 를 빌드하지 못했습니다'; exit 1 }
dist\bin\jdh.exe plugin pack sdk\plugins\cvdemo -o cvdemo.jbp; if ($LASTEXITCODE) { Write-Host '✖ cvdemo 를 .jbp 로 묶지 못했습니다'; exit 1 }
dist\bin\jdh.exe plugin install cvdemo.jbp --yes; if ($LASTEXITCODE) { exit 1 }
Remove-Item cvdemo.jbp -ErrorAction SilentlyContinue
# 공식 플러그인 묶음: 설치본 plugins\*.jbp → Dev. 가 열 때 플러그인 폴더에 풂 (켜지는 않음) — forest 로 시험
dist\bin\jdh.exe plugin build sdk\plugins\forest; if ($LASTEXITCODE) { exit 1 }
New-Item -ItemType Directory -Force dist\plugins | Out-Null
dist\bin\jdh.exe plugin pack sdk\plugins\forest -o dist\plugins\forest.jbp; if ($LASTEXITCODE) { exit 1 }
Remove-Item -Recurse -Force "$env:APPDATA\JDH\plugins\forest", "$env:APPDATA\JDH\plugins\_bundled.txt" -ErrorAction SilentlyContinue
# 플러그인 크래시 → 자동 끄기: boom 은 init 에서 일부러 멈춤 → Dev. 가 plugins-crash.txt 에 boom 을 남기고 (시험이면 종료 코드 3)
#   → 아래 selftest 가 열 때 boom 을 끄고 plugins.txt 에서 뺌 · hello 는 그대로 불러옴
dist\bin\jdh.exe plugin build tests\plugins\boom; if ($LASTEXITCODE) { Write-Host '✖ 시험 플러그인 boom 을 빌드하지 못했습니다'; exit 1 }
dist\bin\jdh.exe plugin pack tests\plugins\boom -o boom.jbp; if ($LASTEXITCODE) { exit 1 }
dist\bin\jdh.exe plugin install boom.jbp --yes; if ($LASTEXITCODE) { exit 1 }
Remove-Item boom.jbp, "$env:APPDATA\JDH\plugins-crash.txt", "$env:APPDATA\JDH\plugins-loading.txt" -ErrorAction SilentlyContinue
Set-Content "$env:APPDATA\JDH\plugins.txt" "hello`nboom`ncvdemo" -Encoding ascii
$pb = Start-Process dist\bin\jbdev.exe -ArgumentList '--selftest', "$PWD\RunGame", "$PWD\jbdev-boom" -PassThru
if (-not $pb.WaitForExit(60000)) { $pb.Kill(); Write-Host '✖ boom 플러그인으로 연 Dev. 가 1분 안에 끝나지 않았습니다'; exit 1 }
Write-Host "boom 종료 코드: $($pb.ExitCode)"
if ($pb.ExitCode -ne 3) { Write-Host '✖ boom 이 멈추게 했는데 멈춤 처리기를 거치지 않았습니다 (종료 코드 3 이 아님)'; exit 1 }
if (-not (Select-String -Path "$env:APPDATA\JDH\plugins-crash.txt" -Pattern '^boom$' -Quiet)) { Write-Host '✖ plugins-crash.txt 에 boom 이 없습니다 (멈춘 플러그인을 찾지 못함)'; exit 1 }
Write-Host '[plugin-crash] recorded'
$p = Start-Process dist\bin\jbdev.exe -ArgumentList '--selftest', "$PWD\RunGame", "$PWD\jbdev-shot" -PassThru
if (-not $p.WaitForExit(240000)) { $p.Kill(); Write-Error '4분 안에 끝나지 않았습니다'; exit 1 }
Write-Host "종료 코드: $($p.ExitCode)"
if (-not (Test-Path jbdev-shot.log)) { Write-Error '로그를 남기지 않았습니다 (프로젝트를 열지 못함?)'; exit 1 }
Get-Content jbdev-shot.log -Encoding utf8
$bad = 0
foreach ($e in @('검사 통과', 'run ok 2', '[selftest] tabs=2', '[selftest] anytext ok=1', '[selftest] jwst data{|    #a{|        w:a;|    }|    #b{|        l:en/|        {|            w:<{)x/n:1|        }|    }|}')) { if (-not (Select-String -Path jbdev-shot.log -SimpleMatch $e -Quiet -Encoding utf8)) { Write-Host "✖ 로그에 없음: $e"; $bad++ } }
if (-not (Select-String -Path jbdev-shot.log -Pattern 'natdir=.+ docs=28 ac=[1-9]' -Quiet -Encoding utf8)) { Write-Host '✖ 설명서 · 자동완성 목록을 찾지 못했습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern 'ac items=[1-9][0-9]* first=' -Quiet -Encoding utf8)) { Write-Host '✖ jaw. 자동완성 목록이 뜨지 않았습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern 'ac ctx var=9 exprstmt=0' -Quiet -Encoding utf8)) { Write-Host '✖ 자동완성이 앞에 쓴 것에 따라 제한되지 않았습니다 (var 뒤 = public + 형식 8 개 · 줄 가운데 = 문장 없음)'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern 'ac run=7 after=5' -Quiet -Encoding utf8)) { Write-Host '✖ run 뒤 꾸밈말 (belongObj · isCloned · belongClass · call · setCore …) 자동완성이 다릅니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern 'ac file lib=[1-9][0-9]* var=myScore/var top=run' -Quiet -Encoding utf8)) { Write-Host '✖ 자동완성: use objector 의 별칭 목록 · 파일 변수 (종류 var) · 블록 밖 run 이 다릅니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern 'ac use space items=[1-9][0-9]* open=1' -Quiet -Encoding utf8)) { Write-Host '✖ "Use " 를 치자마자 라이브러리 목록이 뜨지 않았습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern 'ac use items=[1-9][0-9]* first=GLManager' -Quiet -Encoding utf8)) { Write-Host '✖ Use 다음 라이브러리 목록 (Use GL → GLManager) 이 뜨지 않았습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern '\[selftest\] edit a\|b\|    // a\|c\|? del=a\|b\|c\|? zoom=150 gut=1' -Quiet -Encoding utf8)) { Write-Host '✖ 편집 메뉴 (줄 복제 · 옮기기 · 주석 · 들여쓰기 · 삭제 · 글자 크기) 결과가 다릅니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern "\[selftest\] lint pre=[1-9][0-9]* block=1 ln=[1-9][0-9]* msg=.*';'" -Quiet -Encoding utf8)) { Write-Host "✖ 실시간 검사: 세미콜론을 뺀 글을 막지 못했습니다 (빨간 줄 · 저장 막기)"; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern '\[selftest\] lint fixed save=1 ln=0' -Quiet -Encoding utf8)) { Write-Host '✖ 실시간 검사: 고친 뒤에도 저장되지 않았습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern 'doc jawbreaker.jbl lines=[1-9][0-9]+ ro=1' -Quiet -Encoding utf8)) { Write-Host '✖ 내장 설명서를 읽기 전용으로 열지 못했습니다'; $bad++ }
if (-not (Test-Path RunGame\RunGame.html)) { Write-Host '✖ HTML 만들기 결과가 없습니다'; $bad++ } elseif (-not (Select-String -Path RunGame\RunGame.html -SimpleMatch 'run ok 2' -Quiet -Encoding utf8)) { Write-Host '✖ HTML 에 프로젝트가 들어가지 않았습니다'; $bad++ }
if (-not (Test-Path RunGame\RunGame.apk)) { Write-Host '✖ APK 만들기 결과가 없습니다 (☰ → APK 로 변환)'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern '\[selftest\] theme=[0-2] ram=[0-9]+ lang=ko' -Quiet -Encoding utf8)) { Write-Host '✖ 설정 창 · APK 창을 그리지 못했습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern '\[selftest\] tree move ok=1' -Quiet -Encoding utf8)) { Write-Host '✖ 탐색기에서 길게 눌러 옮기지 못했습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -SimpleMatch '[selftest] tree quiet ok=1 click=1 type=1 enter=1' -Quiet -Encoding utf8)) { Write-Host '✖ 탐색기의 파일이 저절로 (목록 다시 만들기 · 글자 입력) 열리거나, 누르기 · Enter 로 열리지 않습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern '\[selftest\] link ok=1' -Quiet -Encoding utf8)) { Write-Host '✖ 로그 칸의 링크 [[…]] 를 읽지 못했습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern '\[selftest\] lang ok=1' -Quiet -Encoding utf8)) { Write-Host '✖ js · C 파일을 그 언어로 칠하지 못했습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -Pattern '\[selftest\] plugins loaded=2 cmds=3 panels=2' -Quiet -Encoding utf8)) { Write-Host '✖ 플러그인 (hello.dll · cvdemo.dll) 을 불러오지 못했습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -SimpleMatch '[selftest] cv windows=3' -Quiet -Encoding utf8)) { Write-Host '✖ OS 공통 그리기 창 (cvPanel · cvSide · cvTab) 이 3 개가 아닙니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -SimpleMatch '[cvdemo] 불러왔습니다 (OS 공통 · UTF-8)' -Quiet -Encoding utf8)) { Write-Host '✖ cvdemo 의 UTF-8 로그 줄 (uLog · uTr) 이 없습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -SimpleMatch '[hello] 플러그인을 불러왔습니다' -Quiet -Encoding utf8)) { Write-Host '✖ 플러그인의 로그 줄이 없습니다'; $bad++ }
if (-not (Select-String -Path jbdev-shot.log -SimpleMatch '[selftest] plugin crash off=boom' -Quiet -Encoding utf8)) { Write-Host '✖ 지난번에 멈추게 한 플러그인 (boom) 을 끄지 않았습니다'; $bad++ }
if ((Get-Content "$env:APPDATA\JDH\plugins.txt") -match 'boom') { Write-Host '✖ 멈추게 한 플러그인 (boom) 이 plugins.txt 에 남았습니다'; $bad++ }
if ((Test-Path "$env:APPDATA\JDH\plugins-crash.txt") -or (Test-Path "$env:APPDATA\JDH\plugins-loading.txt")) { Write-Host '✖ 끈 뒤에도 plugins-crash.txt · plugins-loading.txt 가 남았습니다'; $bad++ }
Remove-Item -Recurse -Force "$env:APPDATA\JDH\plugins\boom" -ErrorAction SilentlyContinue
if (-not (Test-Path "$env:APPDATA\JDH\plugins\forest\forest.dll")) { Write-Host '✖ 공식 플러그인 묶음 (dist\plugins\forest.jbp) 을 플러그인 폴더에 풀지 않았습니다'; $bad++ }
if (-not (Select-String -Path "$env:APPDATA\JDH\plugins\_bundled.txt" -Pattern '^forest [0-9a-f]{8}' -Quiet)) { Write-Host '✖ _bundled.txt 기록이 없습니다'; $bad++ }
if ((Get-Content "$env:APPDATA\JDH\plugins.txt") -match 'forest') { Write-Host '✖ 공식 플러그인이 저절로 켜졌습니다 (넣기만 해야 함)'; $bad++ }
Remove-Item -Recurse -Force dist\plugins, "$env:APPDATA\JDH\plugins\forest", "$env:APPDATA\JDH\plugins\_bundled.txt" -ErrorAction SilentlyContinue
Remove-Item "$env:APPDATA\JDH\plugins.txt" -ErrorAction SilentlyContinue
foreach ($f in @('jbdev-shot-set.bmp', 'jbdev-shot-apk.bmp')) { if (-not (Test-Path $f)) { Write-Host "✖ 창 그림이 없습니다: $f"; $bad++ } }
if ($bad) { exit 1 }
if (-not (Test-Path jbdev-shot.bmp)) { Write-Error '창 그림이 없습니다'; exit 1 }
Write-Host "창 그림: $((Get-Item jbdev-shot.bmp).Length) 바이트"
