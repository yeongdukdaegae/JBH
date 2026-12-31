@echo off
chcp 65001 >nul
rem JDH 빌드 (Windows) — llvm-mingw 가 필요합니다.
rem   MINGW = llvm-mingw 를 푼 폴더 (안에 bin\x86_64-w64-mingw32-clang.exe 가 있는 곳)
rem   예:  set MINGW=C:\llvm-mingw   그리고  build-win.bat
setlocal
cd /d "%~dp0"
if "%MINGW%"=="" if exist "%~dp0llvm-mingw\bin\x86_64-w64-mingw32-clang.exe" set MINGW=%~dp0llvm-mingw
if "%MINGW%"=="" ( echo MINGW 가 정해지지 않았습니다. set MINGW=llvm-mingw 폴더  를 먼저 실행하세요. & exit /b 1 )
set CC="%MINGW%\bin\x86_64-w64-mingw32-clang.exe"
set RC="%MINGW%\bin\x86_64-w64-mingw32-windres.exe"
if not exist %CC% ( echo 컴파일러가 없습니다: %CC% & exit /b 1 )
if not exist dist\bin mkdir dist\bin
if not exist dist\editor mkdir dist\editor
if not exist build mkdir build
%RC% win\app.rc -O coff -o build\app.res.o || exit /b 1
%CC% -O2 -static -Wall -o dist\bin\jdh.exe src\jdh.c runtime\src\upnp.c build\app.res.o -lshell32 -lwinhttp -lncrypt -lws2_32 || exit /b 1
rem PortBreaker.exe — jdh 없이 따로 받는 포트 포워딩 도구 (jdh port 와 같은 코드 · 인자 없이 열면 창 · 0.10.2 · 콘솔 창 없음)
%CC% -O2 -static -Wall -mwindows -DPB_STANDALONE -o dist\bin\PortBreaker.exe src\jdh.c runtime\src\upnp.c build\app.res.o -lshell32 -lwinhttp -lncrypt -lws2_32 -lgdi32 -luser32 -lcomctl32 || exit /b 1
%CC% -O2 -static -Wall -mwindows -o dist\bin\jbdev.exe src\jbdev.c build\app.res.o -lcomctl32 -lcomdlg32 -lshell32 -lole32 -lgdi32 -luser32 -ladvapi32 -lwinmm || exit /b 1
copy /y LICENSE dist\LICENSE.txt >nul || exit /b 1
copy /y NOTICE dist\NOTICE.txt >nul || exit /b 1
xcopy /e /i /q /y editor\native\docs dist\editor\native\docs >nul || exit /b 1
if not exist dist\bin\icons mkdir dist\bin\icons
copy /y win\icons\*.ico dist\bin\icons\ >nul || exit /b 1
copy /y editor\native\ac-*.txt dist\editor\native\ >nul || exit /b 1
copy /y editor\native\patchnotes-*.txt dist\editor\native\ >nul || exit /b 1
if not exist dist\sdk\html mkdir dist\sdk\html
rem HTML · APK 의 게임 엔진 (C 엔진 wasm) — runtime\wasm\build.sh 로 만든 것이 있으면 (CI 는 따로 단계에서 넣음)
if exist runtime\wasm\out\game.html copy /y runtime\wasm\out\game.html dist\sdk\html\game.html >nul
rem Use python 의 HTML · APK (Pyodide) — runtime\wasm\pyodide_pack.py 로 만든 것이 있으면
if exist runtime\wasm\out\jbpy.js copy /y runtime\wasm\out\jbpy.js dist\sdk\html\jbpy.js >nul
if exist runtime\wasm\out\jbw.wasm ( if not exist dist\sdk\wasm mkdir dist\sdk\wasm ) & if exist runtime\wasm\out\jbw.wasm copy /y runtime\wasm\out\jbw.wasm dist\sdk\wasm\jbw.wasm >nul
if not exist dist\sdk\runtime\wasm\sdl mkdir dist\sdk\runtime\wasm\sdl
copy /y runtime\wasm\sdl\SDL.h dist\sdk\runtime\wasm\sdl\SDL.h >nul || exit /b 1
if not exist dist\sdk\apk mkdir dist\sdk\apk
copy /y editor\native\apk-tpl.json dist\sdk\apk\apk-tpl.json >nul || exit /b 1
if not exist dist\sdk mkdir dist\sdk
copy /y sdk\jdh.h dist\sdk\jdh.h >nul || exit /b 1
copy /y sdk\JawHelper.h dist\sdk\JawHelper.h >nul || exit /b 1
copy /y sdk\jdh_plugin.h dist\sdk\jdh_plugin.h >nul || exit /b 1
copy /y sdk\jdh_port.h dist\sdk\jdh_port.h >nul || exit /b 1
copy /y sdk\jdh_gdi.h dist\sdk\jdh_gdi.h >nul || exit /b 1
if not exist dist\sdk\plugins\hello mkdir dist\sdk\plugins\hello
copy /y sdk\plugins\hello\hello.c dist\sdk\plugins\hello\hello.c >nul || exit /b 1
copy /y sdk\plugins\hello\plugin.json dist\sdk\plugins\hello\plugin.json >nul || exit /b 1
if not exist dist\sdk\plugins\forest mkdir dist\sdk\plugins\forest
copy /y sdk\plugins\forest\forest.c dist\sdk\plugins\forest\forest.c >nul || exit /b 1
copy /y sdk\plugins\forest\plugin.json dist\sdk\plugins\forest\plugin.json >nul || exit /b 1
if not exist dist\sdk\plugins\emulator mkdir dist\sdk\plugins\emulator
copy /y sdk\plugins\emulator\*.c dist\sdk\plugins\emulator\ >nul || exit /b 1
copy /y sdk\plugins\emulator\*.h dist\sdk\plugins\emulator\ >nul || exit /b 1
copy /y sdk\plugins\emulator\plugin.json dist\sdk\plugins\emulator\plugin.json >nul || exit /b 1
if not exist dist\sdk\plugins\styler mkdir dist\sdk\plugins\styler
copy /y sdk\plugins\styler\*.c dist\sdk\plugins\styler\ >nul || exit /b 1
copy /y sdk\plugins\styler\*.h dist\sdk\plugins\styler\ >nul || exit /b 1
copy /y sdk\plugins\styler\plugin.json dist\sdk\plugins\styler\plugin.json >nul || exit /b 1
if not exist dist\sdk\plugins\modellist mkdir dist\sdk\plugins\modellist
copy /y sdk\plugins\modellist\*.c dist\sdk\plugins\modellist\ >nul || exit /b 1
copy /y sdk\plugins\modellist\*.h dist\sdk\plugins\modellist\ >nul || exit /b 1
copy /y sdk\plugins\modellist\plugin.json dist\sdk\plugins\modellist\plugin.json >nul || exit /b 1
if not exist dist\sdk\bridge mkdir dist\sdk\bridge
copy /y sdk\bridge\* dist\sdk\bridge\ >nul || exit /b 1
if not exist dist\sdk\libs mkdir dist\sdk\libs
copy /y sdk\libs\*.jbx dist\sdk\libs\ >nul || exit /b 1
copy /y sdk\libs\*.jbl dist\sdk\libs\ >nul || exit /b 1
if not exist dist\sdk\templates\server mkdir dist\sdk\templates\server
copy /y sdk\templates\server\* dist\sdk\templates\server\ >nul || exit /b 1
xcopy /e /i /q /y runtime\src dist\sdk\runtime\src >nul || exit /b 1
xcopy /e /i /q /y runtime\vendor dist\sdk\runtime\vendor >nul || exit /b 1
xcopy /e /i /q /y runtime\console dist\sdk\runtime\console >nul || exit /b 1
if not exist dist\sdk\runtime\win mkdir dist\sdk\runtime\win
copy /y runtime\win\app.manifest dist\sdk\runtime\win\app.manifest >nul || exit /b 1
copy /y runtime\win\icon.ico dist\sdk\runtime\win\icon.ico >nul || exit /b 1
copy /y runtime\win\icon.png dist\sdk\runtime\win\icon.png >nul || exit /b 1
rem --target linux · mac 용: SDL2 함수 목록 · 머리 파일 (CI 가 runtime\linux\include 를 만들어 둠) · 맥 SDL2.framework (tools\mac\sdl-mac.sh)
if not exist dist\sdk\runtime\linux mkdir dist\sdk\runtime\linux
copy /y runtime\linux\sdl2.syms dist\sdk\runtime\linux\sdl2.syms >nul || exit /b 1
if exist runtime\linux\include xcopy /e /i /q /y runtime\linux\include dist\sdk\runtime\linux\include >nul
if exist runtime\mac xcopy /e /i /q /y runtime\mac dist\sdk\runtime\mac >nul
echo.
echo 빌드 끝: dist\bin\jdh.exe · dist\bin\jbdev.exe
echo 설치 파일: Inno Setup 으로 installer\jdh.iss 를 컴파일하면 installer\out\JDH-Setup-(버전).exe
