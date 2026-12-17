# 업데이트 로드맵 / Update Roadmap

> 설계 철학: Python 의 간결함과 C 의 성능을, 높은 범용성으로 말미암아 모두가 쓰게 하고 싶다.
> Design philosophy: to let everyone use the simplicity of Python and the performance of C, through high versatility.

현재 버전 / Current version: **0.10.2**

| 버전 | 이름 | 내용 |
|---|---|---|
| 0.9 | The Revolutions | 소스코드 대개편, C 기반으로 정착 |
| 0.10 | Realistic Physics | 유체 물리 추가 |
| 0.11 | The Terra and Glominous | 터레인, 오픈월드, 빛, 안개 추가 |
| 0.12 | Smart Automated | 머신러닝, 수학 · 과학 시뮬레이팅 함수 추가 |

### 세부 계획 (진행 중 · 바뀔 수 있음)

0.x.y 패치는 다음 판 (0.x+1.0) 의 하위 기능입니다. 예: 0.10.2 의 기능은 0.11 에 포함됩니다.

| 버전 | 들어갈 기능 |
|---|---|
| 0.10.2 (출시) | 사실적 빛 (굴절 · 거울 · 블룸 · 그림자), 장면 편집기, Recorder (매크로로 게임 시계 녹화), 짧은 변수 선언, 클로저, private, run 귀속, 공유 버퍼 · 변수 집, JS 하위 언어, 준말, Git · Discord RPC 플러그인, 맥 대상 · 맥 Dev., 리눅스 Wayland |
| 0.11 | Dev. 맥 · 리눅스판, Git 지원, 플러그인 API 2 (모든 OS 공통), run 코어 지정 (`run setCore` · `setMultiCore`) |
| 0.12 | 행렬 개편 · 고윳값 (`docs/design/matrix-0.12.md`), 동적 함수 `dynFunc` (`docs/design/dynfunc.md`), 머신러닝 |
| 0.13 | 렌더리스 (화면이 필요 없을 때의 공통 상태), 에셋필드 |

## English

| Version | Name | Contents |
|---|---|---|
| 0.9 | The Revolutions | Major source code overhaul, settled on a C base |
| 0.10 | Realistic Physics | Fluid physics |
| 0.11 | The Terra and Glominous | Terrain, open world, lighting, fog |
| 0.12 | Smart Automated | Machine learning, math & science simulation functions |

### Detailed plan (in progress, subject to change)

0.x.y patches are sub-features of the next version (0.x+1.0). For example, 0.10.2 features are part of 0.11.

| Version | Features |
|---|---|
| 0.10.2 (released) | Realistic lighting (refraction, mirrors, bloom, shadows), scene editor, Recorder (macro-driven game-clock recording), short variable declarations, closures, private, run attachment, shared buffers and variable house, JS sub-language, abbreviations, Git and Discord RPC plugins, macOS target and Dev., Linux Wayland |
| 0.11 | Dev. for macOS and Linux, Git support, plugin API 2 (all OSes), run core control (`run setCore`, `setMultiCore`) |
| 0.12 | Matrix redesign and eigenvalues, dynamic functions `dynFunc`, machine learning |
| 0.13 | Renderless (shared no-screen state), Asset Field |
