# 설계안 — GLManager 를 OpenGL 3.3 코어 문맥으로

> 상태: **구현됨** (0.10.1 뒤 · `runtime/src/gl3.c` · `gl3.h` · `render.c`)
> 0.10.1 의 GPU 3D (모델 변환 · 빛 · 지형 · 먼 나무 임포스터 · 동굴 — `render.c` 의 `glInit` · `glDraw3` · `glDrawRet`) 를 그대로 쓰고, 그 문맥을 호환 GL 에서 **3.3 코어** 로 바꾼 것.

## 1. 왜 3.3 코어인가

| | 호환 GL (0.10.1 까지) | **3.3 코어 (지금)** | 4.5 ~ 4.6 |
|---|---|---|---|
| Windows · 리눅스 | ✔ | ✔ | ✔ |
| 맥 | 2.1 까지 (GPU 3D 꺼짐) | ✔ (코어 4.1 · forward compatible) | ✖ |
| HTML · APK | — (WebGL2 길이 따로 · `jbw.mjs`) | 셰이더 꼴이 거의 같음 (GLSL 330 ↔ GLSL ES 300) | ✖ |

3.3 코어가 **맥 · 웹과 공통으로 맞출 수 있는 가장 높은 단계**.

## 2. 구조

```
glm.setGL();  →  gl3_open (3.3 코어 문맥 · 깊이 24)
                  ├ 2D: render.c 의 SDL 그리기 26 개 (+ SDL_GL_BindTexture · 텍스처 사용자 데이터) 를 같은 이름으로 가로채 gl3.c 가 그림
                  │     (삼각형으로 모아 한 번에 · 판 = FBO · 화면 읽기 · 텍스처 = GrTex)
                  └ 3D: render.c 의 glInit 그대로 — 셰이더만 gl3_glsl 로 GLSL 120 → 330 core
                        (attribute → in · varying → out / in · texture2D → texture · gl_FragColor → oC)
안 되면 → 호환 GL (예전 길 · JDH_GL_COMPAT=1) → 원래 그리기 (JDH_NO_GL=1)
```

코어 문맥에 맞춘 곳:
- **VAO**: 코어는 VAO 가 있어야 함 — `gl3_open` 이 render.c 용 VAO 를 늘 묶어 두고, gl3 의 2D 는 자기 VAO 를 잠깐 묶었다가 되돌림.
- **고정 기능 배열** (`glEnableClientState` …): 코어에 없음 → 아무것도 안 하는 함수로.
- **`GL_DEPTH_BITS` · `GL_EXTENSIONS`**: 코어에 없음 → 깊이는 SDL 에게 물음 · 비등방성 필터링은 최대값을 바로 물음.
- **텍스처**: `SDL_GL_BindTexture` · `SDL_Get/SetTextureUserData` (밉맵 상태) 를 gl3 의 텍스처로.
- 2D 를 그리기 전에 GLManager 가 켜 둔 면 버리기 · 폴리곤 오프셋 · 가위질을 끔.

## 3. 확인 (리눅스 · Xvfb · Mesa llvmpipe — OpenGL 4.5 코어)

| 장면 | 3.3 코어 ↔ 호환 GL (다른 픽셀 · 문턱 40) |
|---|---|
| gl (모델 · 텍스처 · .obj · 글자 · 3D 버튼 누르기) | 0 |
| cave | 0 |
| mountain · forest · cabin · river (지형 · 먼 나무 · 안개) | 350 ~ 2722 — 프레임 압박 (늦은 프레임 뒤 업로드 미룸 · 임포스터 페이드) 이 속도에 따라 달라짐 · 그림으로 확인 |
| train (움직이는 기차) | 3858 — 호환 GL 끼리도 3288 |
| 2D 픽스처 15개 · PageJaw (판 = FBO) | 0 ~ 10 |

- 셰이더 오류 없음 · HTML 엔진 (wasm) 빌드 그대로.
- CI: 리눅스 잡이 Xvfb · Mesa 로 gl (3D 버튼 누르기 포함) · pj 를 찍어 GL 없이 그린 것과 비교 (`tests/png_diff.py`).

## 4. 남은 것

1. **판 (FBO) 안의 3D**: PageJaw 게임 칸에 GLManager 3D 를 그리면 위아래 (gl3 의 판은 첫 줄 = 위) — 3D 셰이더에 뒤집기 값을 넘겨야 함.
2. **맥 판** (`docs/design/macOS.md` M2) 에서 코어 4.1 로 실제 확인.
3. HTML 의 WebGL2 길 (`jbw.mjs`) 과 데스크톱 셰이더를 한 원본으로 (지금은 따로).
