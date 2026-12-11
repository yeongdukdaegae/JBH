# 설계안 — GLManager 를 OpenGL 3.3 코어로

> 상태: **1단계 · 2단계 (모양이 바뀌지 않는 불투명 모델) 구현됨** (0.10.0b 뒤 · `runtime/src/gl3.c` · `render.c`) · 안개 · 반투명 · 말랑한 몸 · HTML 은 다음

## 1. 왜 3.3 코어인가

| | 호환 GL (예전) | **3.3 코어 (지금)** | 4.5 ~ 4.6 |
|---|---|---|---|
| Windows · 리눅스 | ✔ | ✔ | ✔ |
| 맥 | 2.1 까지 (GPU 3D 꺼짐) | ✔ (코어 4.1 · forward compatible) | ✖ |
| HTML · APK (WebGL2 ≈ GLES 3.0) | — | 셰이더 꼴이 거의 같음 (GLSL 330 ↔ GLSL ES 300) | ✖ |

3.3 코어가 **맥 · 웹과 공통으로 맞출 수 있는 가장 높은 단계**. 숫자를 더 올리면 맥 · 웹을 잃음.

## 2. 1단계 — 그리기를 모두 GL 3.3 코어로 (구현됨)

- `glm.setGL();` 인 프로젝트는 창을 **GL 3.3 코어 문맥** 으로 열고 (`gl3_open`), `render.c` 가 쓰는 SDL 그리기 함수 26 개를 **같은 이름으로 가로챔** (`gl3.h` 의 `#define SDL_RenderGeometry gr_RenderGeometry` …).
  - `GR_ON` 이면 `gl3.c` 가 그림 · 아니면 진짜 SDL 함수 (그래서 `render.c` 는 거의 그대로).
  - 텍스처는 `gl3.c` 의 것 (`GrTex`) 을 `SDL_Texture *` 로 넘김 (render.c 는 속을 보지 않음).
- 모든 그리기를 **삼각형으로 모아** (같은 텍스처 · 같은 섞기가 이어지는 동안) 한 번에 보냄 — HTML 의 `wasm_sdl.c` (WebGL) 와 같은 방식.
- 2D (사각형 · 선 · 그림 · 글자) · 판 (렌더 타깃 = FBO · PageJaw 게임 칸 · 위아래를 뒤집어 텍스처 첫 줄 = 위) · 화면 읽기 (`--shot`) · 3D (예전 GLManager 와 같은 식 · 깊이 버퍼 · 층마다 깊이 지움).
- 셰이더: GLSL 330 core 둘 (2D · 3D).
- 안 되면 차례로: 3.3 코어 → 예전 호환 GL (3D 만 GPU) → 원래 그리기. `JDH_GL_COMPAT=1` = 예전 길 · `JDH_NO_GL=1` = GL 없이.

### 2.1 확인 (리눅스 · Xvfb · Mesa llvmpipe — OpenGL 4.5 코어)

같은 장면을 3.3 코어 · 예전 호환 GL · GL 없이 로 찍어 픽셀 비교 (문턱 40):

| 픽스처 (glm.setGL 을 넣음) | 3.3 코어 ↔ 호환 GL | 3.3 코어 ↔ GL 없이 |
|---|---|---|
| gl (3D · 텍스처 · .obj · 글자) | 0 | 619 (가장자리) |
| pj (PageJaw · 게임 칸 = FBO) | 0 | 0 |
| ease · scene23 · touch · textin · link · colhit · plgtex · shapes · light · kef · rmode · yun · mdl · oop · resol | 0 ~ 5 | 0 ~ 10 |

CI: 리눅스 잡이 Xvfb · Mesa 로 gl · pj 를 찍어 `tests/png_diff.py` 로 비교.

## 3. 2단계 — 메쉬를 GPU 에 한 번만 (구현됨 · 일부)

- **대상**: GL 3.3 코어에서 모양이 바뀌지 않는 불투명 모델 (setCube · setModel (.obj) · setMesh · setShape · 공 LOD …). 그 밖 (말랑한 몸 · setBlob · 반투명 면 · 안개 `setExRender` · 그리기 범위 `setRenderMode` · SteamFunk 기체) 은 지금처럼 CPU 삼각형.
- **캐시**: 모델 (`Model3`) 마다 삼각형을 펼친 꼭짓점 (위치 · 면 법선 · 꼭짓점 법선 · UV — 반복 UV 를 0 ~ 1 칸으로 옮긴 것까지) 을 VBO 로 한 번 · 꼭짓점 · 삼각형을 띄엄띄엄 해시해서 바뀌면 다시 · 600 프레임 안 쓰면 비움.
- **매 프레임**: 오브젝트 · 부분마다 행렬 (크기 → Z → X → Y → 위치) · 법선 행렬 · 색 · 발광 · 부분 가운데 · 텍스쳐 범위만 — 셰이더 (`VSM`) 가 render3dIn 의 CPU 식 그대로 (면 빛 · 점광원 16 개 · 자기 자신 빼기 · 부드러운 음영 · 뒷면 = GL 면 버리기 · 거울 (음수 크기) 은 앞면 방향을 뒤집음).
- **바닥 층 → 깊이 버퍼**: GPU 모드에서는 바닥 층 (깊이 버퍼가 없던 CPU 그리기의 보완 — 바닥을 먼저 · 그 위 물체는 깊이를 지우고) 을 쓰지 않음. 바닥에 파고든 물체는 이제 바닥 아래가 가려짐 (보이는 차이).
- **누르기** (`can.obj.id.IsButtonClicked` · `isMouseTouched`): GPU 로 그린 모델은 물을 때만 그 프레임의 변환으로 삼각형을 계산 (`rd_pick3d_gpu`).
- `JDH_GL_CPU3D=1` = 2단계를 끄고 CPU 삼각형 (비교용).

### 3.1 확인

- 3D 픽스처 19개: GPU 메쉬 ↔ CPU 삼각형 (같은 GL) 픽셀 비교 — 0 ~ 수십 픽셀 (물리가 도는 장면은 실행마다 위치가 조금 달라 수백). gl (모델 22 개를 모두 GPU 로) 은 0.
- 3D 버튼 누르기 (gl · `--keys`) 같음.
- .obj 토러스 300 개 (삼각형 15만): GPU 가 없는 Mesa (CPU 래스터) 에서도 18 → 30 fps (실제 그래픽 카드에서는 래스터도 GPU 라 차이가 더 큼).

## 4. 남은 것

1. **안개 · 반투명을 셰이더로** — 안개는 픽셀마다 (지금 CPU 는 꼭짓점마다 + 텍스쳐에 덧칠 삼각형) · 반투명 면은 먼 것부터 정렬해서 메쉬 부분 단위로.
2. **말랑한 몸 · setBlob** — 바뀐 꼭짓점만 매 프레임 올림.
3. **HTML (WebGL2)** — 같은 셰이더를 GLSL ES 300 으로 → HTML 도 GPU 3D.
4. **0.11 빛 · 그림자 · 지형** 을 이 셰이더 위에.
