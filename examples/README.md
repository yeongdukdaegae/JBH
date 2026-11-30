# JawBreaker 예제

## 채팅 · 점수판 (서버 + 게임)
같은 일을 하는 서버 셋 중 하나를 켜고, 게임을 하나 이상 켭니다.

| 폴더 | 무엇 | 켜는 법 |
|---|---|---|
| `chat-server-jb/` | JB 서버 (Zerver · Store · 타이머 · HTTP · dis 모니터) | `server.bat` 두 번 누름 · 또는 JawBreaker Dev. 로 폴더를 열고 ▶ |
| `chat-server-node/` | Node.js 서버 (sdk/bridge 의 jdh_bridge.js) | `server.bat` (Node.js 18+ 필요) |
| `chat-server-python/` | Python 서버 (jdh_bridge.py) | `server.bat` (Python 3.8+ 필요) |
| `chat-game/` | 게임 (클라이언트) — 접속 · 인사 · 3초마다 점수 · 대화 표시 · 점수판 | `run.bat` · ▶ · HTML · APK 로 내보내도 됨 |

- 설정은 각 서버 폴더의 `serverSettings.json` (포트 7000 · 패킷 64KB · 초당 30 · 동시 50명).
- 다른 기기 (휴대폰 등) 에서 접속하려면 `chat-game/main.jb` 의 `ws://127.0.0.1:7000` 을 서버 창에 나온 주소로 바꿉니다.
- 점수판은 브라우저로도 볼 수 있습니다: `http://127.0.0.1:7000/api/top`
- 서버를 껐다 켜도 점수 · 대화가 남습니다 (JB = 실행 폴더의 `data/` · Node · Python = 서버 폴더의 `data/`).
- JB 서버는 `jdh build exe` 로 EXE 하나로도 만들 수 있습니다 (콘솔 창 + 모니터 창).
