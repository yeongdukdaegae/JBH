@echo off
chcp 65001 >nul
rem Jawbreaker server (python): double-click to start. Stop with Ctrl+C.
cd /d "%~dp0"
where jdh >nul 2>nul && goto jdh
set JB_PY=
where py >nul 2>nul && set "JB_PY=py -3"
if not defined JB_PY where python >nul 2>nul && set "JB_PY=python"
if not defined JB_PY (
  echo Python 이 없습니다 - https://www.python.org 에서 설치하십시오.
  pause
  exit /b 1
)
%JB_PY% server.py
set JB_CODE=%errorlevel%
goto done
:jdh
jdh run .
set JB_CODE=%errorlevel%
:done
if not defined JDH_NOPAUSE (
  echo.
  echo 서버가 끝났습니다 ^(종료 코드 %JB_CODE%^). 아무 키나 누르면 창을 닫습니다.
  pause >nul
)
exit /b %JB_CODE%
