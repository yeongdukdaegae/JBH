# JawBreaker 예제

## 채팅 · 점수판 (서버 + 게임)
같은 일을 하는 서버 셋 중 하나를 켜고, 게임을 하나 이상 켭니다.

| 폴더 | 무엇 | 켜는 법 |
|---|---|---|
| `chat-server-jb/` | JB 서버 (Zerver · Store · 타이머 · HTTP · dis 모니터) | `server.bat` 두 번 누름 · 또는 JawBreaker Dev. 로 폴더를 열고 ▶ |
| `chat-server-node/` | Node.js 서버 (sdk/bridge 의 jdh_bridge.js) | `server.bat` (Node.js 18+ 필요) |
| `chat-server-python/` | Python 서버 (jdh_bridge.py) | `server.bat` (Python 3.8+ 필요) |
| `chat-server-php/` | PHP 서버 (jdh_bridge.php · 확장 없음) — 같은 채팅 · 점수판 · `zer.ask("srv", "top", [])` · 브라우저 `http://127.0.0.1:7000/api/top` | `server.bat` (PHP 7.4+ 필요) |
| `chat-game/` | 게임 (클라이언트) — 접속 · 인사 · 3초마다 점수 · 대화 표시 · 점수판 | `run.bat` · ▶ · HTML · APK 로 내보내도 됨 |

- 설정은 각 서버 폴더의 `serverSettings.json` (포트 7000 · 패킷 64KB · 초당 30 · 동시 50명).
- 다른 기기 (휴대폰 등) 에서 접속하려면 `chat-game/main.jb` 의 `ws://127.0.0.1:7000` 을 서버 창에 나온 주소로 바꿉니다.
- 점수판은 브라우저로도 볼 수 있습니다: `http://127.0.0.1:7000/api/top`
- 서버를 껐다 켜도 점수 · 대화가 남습니다 (JB = 실행 폴더의 `data/` · Node · Python = 서버 폴더의 `data/`).
- JB 서버는 `jdh build exe` 로 EXE 하나로도 만들 수 있습니다 (콘솔 창 + 모니터 창).

## 머신러닝 (Neuron)
| 폴더 | 무엇 | 켜는 법 |
|---|---|---|
| `neuron/` | 신경망이 점 두 종류 (안쪽 원 · 바깥 고리) 를 가르는 경계를 배우는 모습 — 바탕 칸 색 = 모델이 그 자리를 주황으로 보는 확률 · 프레임마다 4 세대씩 배우며 경계가 또렷해짐 · 누르기 = 점 넣기 · Space = 점 색 바꾸기 · R = 새 모델 · C = 점 지우기 | `▶` · `jdh run examples/neuron` · HTML · APK 로 내보내도 됨 |
| `neuron-csv/` | 연구용 데이터 추정 — `data.csv` (온도 · 압력 → 수율 · NA 줄 포함) 를 `nn.loadCsv` 로 읽어 검증 20 % · L2 · 조기 멈춤으로 회귀 · 5겹 교차 검증 (평균 ± 표준편차) · 앙상블 5개의 95 % 예측 구간 (coverage · width) · 검증 R² · RMSE · MAE 보고 · `new.csv` 예측과 구간을 `out/pred.csv` 로 · 학습 곡선 `out/history.csv` · 모델 `out/model.json` | `jdh run examples/neuron-csv` · `▶` |

## 수학 (advMath · Graphite)
| 폴더 | 무엇 | 켜는 법 |
|---|---|---|
| `advmath-intersect/` | 두 그래프의 교점 — 부호가 바뀌는 곳을 반씩 좁혀 찾고 평면에 점으로 찍음 · 줌을 바꾸면 그래프가 다시 계산됨 | `jdh run examples/advmath-intersect` · `▶` |
| `advmath-riccati/` | 미분방정식 y' = x² + y² (리카티) — `ode` 로 y(1) · 변수를 바꿔 (x 를 w = 1/y 의 함수로) 답이 터지는 x* 를 한 번에 · quatro (`avM.setQuatroMode`) 로 다시 풀어 double 의 오차를 잼 (정확한 해와 약 68 자리) · 풀이 곡선 · 급수 · 점근선을 검은 바탕 창에 | `jdh run examples/advmath-riccati` · `▶` (창을 닫으면 끝) |
| `advmath-residue/` | 복소평면으로 실수 적분 — ∫ 1/(x⁴ + x² + 1) dx 를 유수 정리로 (`avM.roots` 로 극 · 위쪽 반평면 극의 유수 1/g'(p) 합 × 2πi) · `itg` 수치 적분과 π/√3 비교 · quatro 로 다시 계산 (약 71 자리) · 도메인 컬러링 위에 반원 경로 (노란 화살표) 와 극을 검은 바탕 창에 | `jdh run examples/advmath-residue` · `▶` (창을 닫으면 끝) |
| `advmath-euler/` | 오일러 등식 e^(iπ) + 1 = 0 증명 — 급수 (`taylor` 계수와 (iθ)ⁿ/n! 비교) · 미분 (`dfc` · `odeSystem` 으로 E′ = iE 의 해가 하나뿐임) · 숫자로 확인 (`sum` 부분합 · 반원 경로 적분 · quatro) · 부분합이 -1 로 감기는 길을 창에 | `jdh run examples/advmath-euler` · `▶` (창을 닫으면 끝) |

## 3D 정팔면체 (다각형 오브젝트로 그리는 3D)
| 폴더 | 무엇 | 켜는 법 |
|---|---|---|
| `octahedron/` | 정팔면체를 화면을 누른 채 끌어 돌려 봄 (블렌더식 턴테이블) — `lib/orbit3d.jbl` 이 원근 투영 · 뒷면 감추기 · 깊이 순서 · 평면 음영을 맡음 | `▶` · `jdh run examples/octahedron` · HTML · APK 로 내보내도 됨 |
| `yunmint/` | 3D 마당 — obJector (상자 · 공 · 기둥 · 텍스쳐 바닥) + YunMint 카메라 셋 (따라가기 · 위 · 옆 기울임) · `oje.rotateObj([x, y, z])` | `▶` · `jdh run examples/yunmint` · HTML · APK 로 내보내도 됨 |
| `jook/` | jook (3D 충돌 · 뉴턴 역학) 공 던지기 — 휴대폰 OK (공을 끌어 던지기 · 화면 버튼 · 가로 / 세로) · 상자 3 × 3 탑 (나무 머티리얼 · 회전 물리 → 맞으면 돌며 넘어짐) · 무거운 공 재질 바꾸기 M (쇠 · 나무 · 고무) · 회전 물리 켜기 / 끄기 T · 무게 중심만 다른 두 기둥 P (낮은 쪽은 다시 섬 · setMassCenter) · 튀는 고무공 B · 끌어서 돌려 보기 | `▶` · `jdh run examples/jook` · HTML · APK 로 내보내도 됨 |
| `slingshot/` | wakppuBall 새총 — 나무 판자 (기둥에 기댐 · 세게 맞으면 쪼개짐) · 점토 (움푹 · 둘레가 솟음) · 돌 (단단한 강체) 과녁에 쇠구슬 · 유리구슬 (돌에 맞으면 산산조각) · 점토구슬을 쏨 — ←→ ↑↓ 겨눔 · Space 를 누르고 있다 놓기 · 주머니를 끌어 쏘기 (휴대폰 OK) · 1 / 2 / 3 총알 · R 과녁 다시 | `▶` · `jdh run examples/slingshot` · HTML · APK 로 내보내도 됨 |
| `fluwery/` | Fluwery 물통 — 액체 입자가 출렁이고 나무 상자 · 코르크는 뜨고 쇠공은 가라앉음 (수은에서는 뜸) — Space 물건 떨굼 · F 수도꼭지 · 1 / 2 / 3 물 · 꿀 · 수은 · R 다시 · 빈 곳 끌기 = 돌려 보기 · 휴대폰은 아래 버튼 | `▶` · `jdh run examples/fluwery` · HTML · APK 로 내보내도 됨 |
| `dambreak/` | 둑 터짐 — 입자 물통의 앞벽 (둑) 을 1.5 초 뒤 치우면 물이 바닥으로 쏟아져 퍼짐 (Fluwery particle) | `▶` · `jdh run examples/dambreak` |
| `steamfunk/` | SteamFunk 굴뚝 — 격자 기체: 뜨거운 연기가 올라가 소용돌이치고 처마 밑에 모였다가 흘러 나감 · 무거운 가스는 바닥을 김 — Space 펑 (가벼운 상자를 밀어냄) · W 바람 · E 굴뚝 · 1 / 2 / 3 연기 · 김 · 무거운 가스 · R 다시 · 빈 곳 끌기 = 돌려 보기 · 휴대폰은 아래 버튼 | `▶` · `jdh run examples/steamfunk` · HTML · APK 로 내보내도 됨 |
| `arcade/` | 아케이드 물리 공 굴리기 — `jook.setArcadePhysics()` (부력 · 바람 · 파열처럼 몸을 미는 계산을 끔 → 코드로 준 그대로 움직임) · 누르는 동안만 굴러가는 조작 · 동전 8 개 모으기 · 움직이는 발판 (setAnchorObj) · 오가는 빨간 상자 (닿으면 처음 자리로 · `collidedObjId`) · 발밑 접점 (`collidedPointY`) 일 때만 뛰기 — ←↑→↓ 굴리기 · Space 뛰기 · R 다시 · 휴대폰은 아래 버튼 | `▶` · `jdh run examples/arcade` · HTML · APK 로 내보내도 됨 |
| `fingers/` | KefRame 손가락 시뮬레이터 — 휴대폰 OK (아래 버튼 · 가로 / 세로) · 손바닥 + 다섯 손가락 (마디마다 파트 · 마디 사이는 뼈 `kef.setBone`) · 손가락을 누르면 접기 / 펴기 (도중에 누르면 그 자리에서 바로 거꾸로) · 손바닥 = 주먹 / 펴기 · 키 1 ~ 5 · A · O · 엄지는 검지에 따라 다르게 접힘 (검지가 펴져 있으면 손바닥 위로 납작하게 · 접혀 있으면 접힌 검지 위를 감쌈 · 포즈 사이를 `kef.loadPose` 로 이어 줌) | `▶` · `jdh run examples/fingers` · HTML · APK 로 내보내도 됨 |
| `train/` | 고가철도 기차 — 6 km 를 달리며 여섯 군계 (사막 · 초원 땅 위 · 호수 다리 · 숲 짧은 터널 · 산비탈 굽잇길 · 설원) 를 지나감 · 카메라는 기차 뒤에서 따라감 (끌기 = 돌려 보기 · 휠 / 두 손가락 = 확대 · `lib/pinchzoom.jbl`) · 배경 음악 `music.mp3` · 왼쪽 위 FPS · 지형 6 조각 (`terrain/` 높이 + 스플랫) · `glm.setGL()` | `▶` · `jdh run examples/train` |

- 조작: 끌기 = 돌리기 · ↑ ↓ = 가까이 / 멀리 · 1 앞 · 3 오른쪽 · 7 위 (블렌더 숫자 패드처럼) · R = 처음대로.
- 다른 물체도 됩니다: `main.jb` 의 꼭짓점 `v` · 면 `f` (밖에서 볼 때 시계 반대 방향) · 색 `c` 만 바꾸면 `orb.draw` 가 그립니다.
- yunmint 조작: ←↑→↓ = 상자 움직이기 · Space = Y 축으로 90 도 · 1 / 2 / 3 = 카메라 (따라가기 · 위 · 옆) · Z / X = 가까이 · 멀리 · 끌기 = 돌려 보기. 바닥은 물체 아래로 조금 띄워 둠 (깊이 버퍼 없이 먼 것부터 그리므로 딱 붙으면 아랫부분이 가려질 수 있음).
- 한계: 면 하나 = 다각형 오브젝트 하나 (면이 많으면 느림) · 깊이 버퍼가 없어 오목한 물체는 겹쳐 보일 수 있음.
