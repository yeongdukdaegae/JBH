@echo off
chcp 65001 >nul
rem Jawbreaker server (php): double-click to start. Stop with Ctrl+C.
cd /d "%~dp0"
where php >nul 2>nul
if errorlevel 1 (
  echo PHP 가 없습니다 - https://www.php.net 에서 설치하십시오 ^(php.exe 가 있는 폴더를 PATH 에^).
  pause
  exit /b 1
)
php server.php
set JB_CODE=%errorlevel%
if not defined JDH_NOPAUSE (
  echo.
  echo 서버가 끝났습니다 ^(종료 코드 %JB_CODE%^). 아무 키나 누르면 창을 닫습니다.
  pause >nul
)
exit /b %JB_CODE%
