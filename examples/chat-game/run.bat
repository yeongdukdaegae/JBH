@echo off
chcp 65001 >nul
rem Jawbreaker: run this project's main (jdh run). Stop a long-running program (server) with Ctrl+C.
cd /d "%~dp0"
where jdh >nul 2>nul
if errorlevel 1 (
  echo jdh 를 찾을 수 없습니다 - JDH 가 설치되어 있는지 확인하세요.
  pause
  exit /b 1
)
jdh run .
set JB_CODE=%errorlevel%
rem JawBreaker Dev. (JDH_NOPAUSE=1) runs this without a window - only keep the window open when double-clicked
if not defined JDH_NOPAUSE (
  echo.
  echo 실행이 끝났습니다 ^(종료 코드 %JB_CODE%^). 아무 키나 누르면 창을 닫습니다.
  pause >nul
)
exit /b %JB_CODE%
