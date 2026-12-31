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
ChangesAssociations=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
WizardStyle=modern

[Files]
Source: "..\dist\LICENSE.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\dist\NOTICE.txt"; DestDir: "{app}"; Flags: ignoreversion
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
Source: "..\dist\sdk\python-unix\*"; DestDir: "{app}\sdk\python-unix"; Flags: ignoreversion recursesubdirs createallsubdirs skipifsourcedoesntexist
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
; 파일 하나를 열면 프로젝트 없이 순정 편집기로 (JawBreaker.Source = 예전 판 이름)
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Source"; ValueType: string; ValueName: ""; ValueData: "JawBreaker 코드"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Source\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\jb.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Source\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
; 예전 판의 JawBreaker.Source 는 「연결 프로그램」에 jbdev.exe 아이콘으로 겹쳐 보였음 — 목록에서 빼고 (이미 골랐던 사람을 위해) 아이콘만 jb.ico 로
Root: HKCU; Subkey: "Software\Classes\.jb\OpenWithProgids"; ValueType: none; ValueName: "JawBreaker.Source"; Flags: deletevalue
Root: HKCU; Subkey: "Software\Classes\.jbl\OpenWithProgids"; ValueType: none; ValueName: "JawBreaker.Source"; Flags: deletevalue
; 파일 종류마다 아이콘 (jb · jbs · c · cpp · js · json · 빈 아이콘) — .jb · .jbl · .jbs 는 기본으로 · C · C++ 는 다른 프로그램이 잡고 있지 않을 때만 기본으로
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jb"; ValueType: string; ValueName: ""; ValueData: "JawBreaker 코드"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jb\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\jb.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jb\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.jb\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Jb"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.jbl\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Jb"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jbs"; ValueType: string; ValueName: ""; ValueData: "JawBreaker 프로젝트"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jbs\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\jbs.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Jbs\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.jbs\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Jbs"; ValueData: ""; Flags: uninsdeletevalue
; JawBreaker 고유 확장자 (.jb · .jbl · .jbs) 는 기본 종류를 JawBreaker 로 — 탐색기에 파일별 아이콘이 바로 보임
Root: HKCU; Subkey: "Software\Classes\.jb"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Jb"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.jbl"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Jb"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.jbs"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Jbs"; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\JawBreaker.C"; ValueType: string; ValueName: ""; ValueData: "C 코드"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.C\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\c.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.C\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.c\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.C"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.c"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.C"; Flags: uninsdeletevalue; Check: NoOwner('.c')
Root: HKCU; Subkey: "Software\Classes\.h\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.C"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.h"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.C"; Flags: uninsdeletevalue; Check: NoOwner('.h')
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Cpp"; ValueType: string; ValueName: ""; ValueData: "C++ 코드"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Cpp\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\cpp.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Cpp\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.cpp\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Cpp"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.cpp"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Cpp"; Flags: uninsdeletevalue; Check: NoOwner('.cpp')
Root: HKCU; Subkey: "Software\Classes\.cc\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Cpp"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.cc"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Cpp"; Flags: uninsdeletevalue; Check: NoOwner('.cc')
Root: HKCU; Subkey: "Software\Classes\.cxx\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Cpp"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.cxx"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Cpp"; Flags: uninsdeletevalue; Check: NoOwner('.cxx')
Root: HKCU; Subkey: "Software\Classes\.hpp\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Cpp"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.hpp"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Cpp"; Flags: uninsdeletevalue; Check: NoOwner('.hpp')
; JS · JSON/YAML · 그 밖의 글 파일 (txt 등 = 테두리만 있는 빈 아이콘) — 다른 프로그램이 잡고 있지 않을 때만 기본으로
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Js"; ValueType: string; ValueName: ""; ValueData: "JavaScript 코드"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Js\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\js.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Js\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.js\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Js"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.js"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Js"; Flags: uninsdeletevalue; Check: NoOwner('.js')
Root: HKCU; Subkey: "Software\Classes\.mjs\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Js"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.mjs"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Js"; Flags: uninsdeletevalue; Check: NoOwner('.mjs')
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Json"; ValueType: string; ValueName: ""; ValueData: "JSON · YAML 파일"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Json\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\json.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Json\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.json\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Json"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.json"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Json"; Flags: uninsdeletevalue; Check: NoOwner('.json')
Root: HKCU; Subkey: "Software\Classes\.yml\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Json"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.yml"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Json"; Flags: uninsdeletevalue; Check: NoOwner('.yml')
Root: HKCU; Subkey: "Software\Classes\.yaml\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Json"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.yaml"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Json"; Flags: uninsdeletevalue; Check: NoOwner('.yaml')
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Text"; ValueType: string; ValueName: ""; ValueData: "글 파일"; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Text\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\bin\icons\file.ico"
Root: HKCU; Subkey: "Software\Classes\JawBreaker.Text\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\bin\jbdev.exe"" ""%1"""
Root: HKCU; Subkey: "Software\Classes\.txt\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Text"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.txt"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Text"; Flags: uninsdeletevalue; Check: NoOwner('.txt')
Root: HKCU; Subkey: "Software\Classes\.md\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Text"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.md"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Text"; Flags: uninsdeletevalue; Check: NoOwner('.md')
Root: HKCU; Subkey: "Software\Classes\.log\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Text"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.log"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Text"; Flags: uninsdeletevalue; Check: NoOwner('.log')
Root: HKCU; Subkey: "Software\Classes\.csv\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Text"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.csv"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Text"; Flags: uninsdeletevalue; Check: NoOwner('.csv')
Root: HKCU; Subkey: "Software\Classes\.ini\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Text"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.ini"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Text"; Flags: uninsdeletevalue; Check: NoOwner('.ini')
Root: HKCU; Subkey: "Software\Classes\.cfg\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Text"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.cfg"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Text"; Flags: uninsdeletevalue; Check: NoOwner('.cfg')
Root: HKCU; Subkey: "Software\Classes\.xml\OpenWithProgids"; ValueType: string; ValueName: "JawBreaker.Text"; ValueData: ""; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\.xml"; ValueType: string; ValueName: ""; ValueData: "JawBreaker.Text"; Flags: uninsdeletevalue; Check: NoOwner('.xml')

[Run]
Filename: "{app}\bin\jbdev.exe"; Description: "JawBreaker Dev. 실행"; Flags: nowait postinstall skipifsilent

[Code]
{ C · C++ 확장자: 다른 프로그램 (VS Code 등) 이 기본으로 잡고 있지 않을 때만 JawBreaker 아이콘을 기본으로 }
function NoOwner(Ext: String): Boolean;
var V: String;
begin
  Result := True;
  if RegQueryStringValue(HKCR, Ext, '', V) and (V <> '') and (Pos('JawBreaker.', V) <> 1) and RegKeyExists(HKCR, V) then Result := False;
  if RegQueryStringValue(HKCU, 'Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\' + Ext + '\UserChoice', 'ProgId', V) and (V <> '') and (Pos('JawBreaker.', V) <> 1) and RegKeyExists(HKCR, V) then Result := False;
end;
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
