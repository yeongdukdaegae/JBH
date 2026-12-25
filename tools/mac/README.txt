JDH for macOS (macOS 11+ · Apple silicon + Intel)

[한국어]
설치: 터미널에서 이 폴더로 가서  sh install.sh   (~/Library/Application Support/jdh · jdh 명령은 ~/.local/bin)
처음 열 때 "확인되지 않은 개발자" 경고가 나오면: 시스템 설정 › 개인정보 보호 및 보안 › "그래도 열기"
  또는 터미널:  xattr -dr com.apple.quarantine "<앱 또는 폴더 경로>"
게임 내보내기:  jdh build exe <프로젝트> --target mac   (universal .app · --target mac-arm64 / mac-x64 = 한쪽만 · -o 이름.zip 이면 zip)
  내보낸 .app 은 ad-hoc 서명입니다. 받는 사람도 위와 같이 한 번 "그래도 열기" 를 눌러야 합니다.
https · wss: Homebrew OpenSSL 이 있으면 씁니다 (brew install openssl@3).
Python 하위 언어: JDH 에 든 파이썬을 쓰고, 만든 게임에도 같이 넣습니다 (따로 깔 것 없음).
Locmitt 코드 교환 (WebRTC) 은 맥에서 아직 쓸 수 없습니다.

[English]
Install: in Terminal, go to this folder and run  sh install.sh
If macOS says the developer cannot be verified: System Settings › Privacy & Security › "Open Anyway"
  or in Terminal:  xattr -dr com.apple.quarantine "<app or folder path>"
Export a game:  jdh build exe <project> --target mac   (universal .app · mac-arm64 / mac-x64 = one slice · -o name.zip for a zip)
  Exported apps are ad-hoc signed; whoever receives one must also choose "Open Anyway" once.
https · wss use Homebrew OpenSSL if present (brew install openssl@3).
Python sub-language: uses the Python bundled with JDH and puts it into the games you build (nothing to install).
Locmitt code exchange (WebRTC) is not available on macOS yet.

[日本語]
インストール: ターミナルでこのフォルダへ移動して  sh install.sh
「開発元を確認できません」と出たら: システム設定 › プライバシーとセキュリティ › 「このまま開く」
  またはターミナル:  xattr -dr com.apple.quarantine "<アプリまたはフォルダのパス>"
ゲームの書き出し:  jdh build exe <プロジェクト> --target mac   (universal .app)
  書き出した .app は ad-hoc 署名です。受け取った人も一度「このまま開く」を選ぶ必要があります。

[简体中文]
安装: 在终端进入此文件夹并运行  sh install.sh
若提示"无法验证开发者": 系统设置 › 隐私与安全性 › "仍要打开"
  或在终端:  xattr -dr com.apple.quarantine "<应用或文件夹路径>"
导出游戏:  jdh build exe <项目> --target mac   (universal .app)
  导出的 .app 为 ad-hoc 签名, 接收者也需要点一次"仍要打开"。

[繁體中文]
安裝: 在終端機進入此資料夾並執行  sh install.sh
若提示「無法驗證開發者」: 系統設定 › 隱私權與安全性 › 「強制打開」
  或在終端機:  xattr -dr com.apple.quarantine "<App 或資料夾路徑>"
匯出遊戲:  jdh build exe <專案> --target mac   (universal .app)
  匯出的 .app 為 ad-hoc 簽名, 接收者也需要點一次「強制打開」。
