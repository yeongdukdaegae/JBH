; JDH 설치 프로그램 (Inno Setup 6) — 사용자 계정에 설치 (관리자 권한 없이)
; 버전 · 이름은 win/version.h 한 곳 (jdh.c · jbdev.c · exe 버전 정보와 같음)
#include "..\win\version.h"
[Setup]
AppId={{6B1E6C0E-5E0B-4B1B-9C0E-4A44483D4831}
AppName=JawBreaker Development
AppVersion={#JDH_VERSION}
AppVerName=JawBreaker Development {#JDH_VERSION}
UninstallDisplayName=JawBreaker Development
AppPublisher=JawBreaker
VersionInfoVersion={#JDH_VERDOT}
VersionInfoTextVersion={#JDH_VERSION}
VersionInfoProductName=JawBreaker Development
VersionInfoProductTextVersion={#JDH_VERSION}
DefaultDirName={localappdata}\Programs\JDH
DefaultGroupName=JawBreaker
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
OutputDir=out
OutputBaseFilename=JDH-Setup-{#JDH_VERSION}
SetupIconFile=..\win\jdh.ico
UninstallDisplayIcon={app}\bin\jbdev.exe
Compression=lzma2
SolidCompression=yes
ChangesEnvironment=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern

[Files]
Source: "..\dist\bin\jdh.exe"; DestDir: "{app}\bin"; Flags: ignoreversion
Source: "..\dist\bin\jbdev.exe"; DestDir: "{app}\bin"; Flags: ignoreversion
Source: "..\dist\bin\PortBreaker.exe"; DestDir: "{app}\bin"; Flags: ignoreversion
Source: "..\dist\bin\icons\*.ico"; DestDir: "{app}\bin\icons"; Flags: ignoreversion
Source: "..\dist\editor\native\*"; DestDir: "{app}\editor\native"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\dist\sdk\html\*"; DestDir: "{app}\sdk\html"; Flags: ignoreversion
Source: "..\dist\sdk\apk\*"; DestDir: "{app}\sdk\apk"; Flags: ignoreversion
Source: "..\dist\sdk\wasm\*"; DestDir: "{app}\sdk\wasm"; Flags: ignoreversion
Source: "..\dist\sdk\jdh.h"; DestDir: "{app}\sdk"; Flags: ignoreversion
Source: "..\dist\sdk\JawHelper.h"; DestDir: "{app}\sdk"; Flags: ignoreversion
Source: "..\dist\sdk\bridge\*"; DestDir: "{app}\sdk\bridge"; Flags: ignoreversion
Source: "..\dist\sdk\libs\*"; DestDir: "{app}\sdk\libs"; Flags: ignoreversion
Source: "..\dist\sdk\templates\server\*"; DestDir: "{app}\sdk\templates\server"; Flags: ignoreversion
Source: "..\dist\sdk\runtime\*"; DestDir: "{app}\sdk\runtime"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\dist\sdk\python\*"; DestDir: "{app}\sdk\python"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\dist\sdk\SDL2\*"; DestDir: "{app}\sdk\SDL2"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\dist\toolchain\zig\*"; DestDir: "{app}\toolchain\zig"; Flags: ignoreversion recursesubdirs createallsubdirs
; 공식 플러그인 (0.9.9 · Dev. 가 처음 열 때 %APPDATA%\JDH\plugins 에 풂 · 켜지는 않음)
Source: "..\dist\plugins\*"; DestDir: "{app}\plugins"; Flags: ignoreversion skipifsourcedoesntexist
Source: "..\dist\toolchain\binaryen\*"; DestDir: "{app}\toolchain\binaryen"; Flags: ignoreversion recursesubdirs createallsubdirs
; 설치된 파일 목록 (jdh update 가 지난 버전의 파일을 정리할 때 씀 · CI 가 만듦)
Source: "..\dist\jdh-manifest.txt"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist

[UninstallDelete]
; jdh update 가 넣은 파일은 설치 기록에 없으므로 폴더째 지움
Type: filesandordirs; Name: "{app}\bin"
Type: filesandordirs; Name: "{app}\editor"
Type: filesandordirs; Name: "{app}\sdk"
Type: filesandordirs; Name: "{app}\toolchain"
Type: filesandordirs; Name: "{app}\plugins"
Type: filesandordirs; Name: "{app}\.jdh-update"
Type: files; Name: "{app}\jdh-manifest.txt"

[Icons]
Name: "{group}\JawBreaker Dev."; Filename: "{app}\bin\jbdev.exe"
Name: "{group}\JDH 명령 창"; Filename: "{cmd}"; Parameters: "/k ""set PATH={app}\bin;%PATH% && jdh"""; WorkingDir: "{userdocs}"
Name: "{userdesktop}\JawBreaker Dev."; Filename: "{app}\bin\jbdev.exe"; Tasks: desktopicon

[Tasks]
Name: "desktopicon"; Description: "바탕 화면에 JawBreaker Dev. 바로 가기 만들기"

[Registry]
Root: HKCU; Subkey: "Environment"; ValueType: string; ValueName: "JDH_HOME"; ValueData: "{app}"; Flags: uninsdeletevalue
; (0.10.1) 「연결 프로그램」 목록에 JawBreaker Dev. (기본 앱은 바꾸지 않음) — 파일 하나를 열면 프로젝트 없이 순정 편집기로
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Source"; ValueType: string; ValueName: ""; ValueData: "JawBreaker 코드"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Source\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\jbdev.exe,0"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Source\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.jb\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Source"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.jbl\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Source"; ValueData: ""; Flags: uninsdeletevalue
; (0.10.2) 파일 종류마다 아이콘 (jb · jbs · c · cpp) — 「연결 프로그램」에서 JawBreaker Dev. 를 기본으로 고르면 이 아이콘으로 보임
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jb"; ValueType: string; ValueName: ""; ValueData: "JawBreaker 코드"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jb\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\jb.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jb\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.jb\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Jb"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.jbl\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Jb"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jbs"; ValueType: string; ValueName: ""; ValueData: "JawBreaker 프로젝트"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jbs\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\jbs.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jbs\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.jbs\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Jbs"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\JawBreaker.C"; ValueType: string; ValueName: ""; ValueData: "C 코드"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.C\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\c.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.C\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.c\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.C"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.h\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.C"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Cpp"; ValueType: string; ValueName: ""; ValueData: "C++ 코드"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Cpp\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\cpp.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Cpp\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.cpp\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Cpp"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.cc\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Cpp"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.cxx\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Cpp"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.hpp\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Cpp"; ValueData: ""; Flags: uninsdeletevalue

[Run]
Filename: "{app}\bin\jbdev.exe"; Description: "JawBreaker Dev. 실행"; Flags: nowait postinstall skipifsilent

[Code]
// 사용자 PATH 에 {app}\bin 을 더하고, 제거할 때 뺌
procedure AddToPath(Dir: string);
var P: string;
begin
  if not RegQueryStringValue(HKCU, 'Environment', 'Path', P) then P := '';
  if Pos(';' + Lowercase(Dir) + ';', ';' + Lowercase(P) + ';') > 0 then exit;
  if (P <> '') and (P[Length(P)] <> ';') then P := P + ';';
  RegWriteExpandStringValue(HKCU, 'Environment', 'Path', P + Dir);
end;
procedure RemoveFromPath(Dir: string);
var P: string; I: Integer;
begin
  if not RegQueryStringValue(HKCU, 'Environment', 'Path', P) then exit;
  I := Pos(';' + Lowercase(Dir) + ';', ';' + Lowercase(P) + ';');
  if I = 0 then exit;
  Delete(P, I, Length(Dir) + 1);
  if (P <> '') and (P[Length(P)] = ';') then Delete(P, Length(P), 1);
  RegWriteExpandStringValue(HKCU, 'Environment', 'Path', P);
end;
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then AddToPath(ExpandConstant('{app}\bin'));
end;
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usPostUninstall then RemoveFromPath(ExpandConstant('{app}\bin'));
end;
