# 설계안 — GLManager 를 OpenGL 3.3 코어로

> 상태: **1단계 구현됨** (0.10.0b 뒤 · `runtime/src/gl3.c`) · 2단계 (변환 · 빛 · 안개를 GPU 셰이더로) 는 설계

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

## 3. 2단계 — 변환 · 빛 · 안개를 GPU 로 (설계)

지금은 CPU 가 꼭짓점마다 카메라 변환 · 원근 투영 · 빛 (면 색) 을 계산해 화면 좌표 삼각형을 넘김 (`projPush`) — GPU 는 깊이 검사와 칠하기만.

1. **메쉬를 GPU 에 한 번만** — 모델 · 큐브 · 메쉬의 꼭짓점을 VBO 로 올려 두고, 매 프레임은 오브젝트마다 행렬 (위치 · 회전 · 크기) 만.
2. **빛 · 안개를 셰이더로** — 0.11 의 빛 · 안개 · 지형이 여기서 (픽셀마다 빛 · 거리 안개 · 그림자는 그 다음).
3. **반투명** — 지금처럼 먼 것부터 정렬 (불투명은 깊이 버퍼로 정렬 없이).
4. **HTML (WebGL2)** — 같은 셰이더를 GLSL ES 300 으로 (`#version` 줄만 다름) → HTML 도 GPU 3D.
5. **맥** — 코어 4.1 문맥 (1단계로 이미 됨) · `docs/design/macOS.md` M2.

결과가 같게: 원래 그리기 (CPU) 와 화면을 찍어 비교하는 시험을 단계마다.
