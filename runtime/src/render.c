/* render.c — 화면 그리기 (SDL2 · GL · WebGL2) 의 묶음
 *   사람이 다루기 쉽게 기능별 조각 (render 폴더의 r01 ~ r10) 으로 나눔 — 이 파일은 차례대로 포함만 함 (한 번역 단위 그대로 · 동작 같음)
 *   조각은 Makefile · jdh build exe · wasm build.sh 가 따로 컴파일하지 않음 (runtime/src 바로 아래 .c 만 컴파일)
 */
#include "render/r01_base.c"   /* 이미지 · 글꼴 · 글자 · 링크 · 2D 도형 · 오브젝트 그리기 (drawO) · 층 */
#include "render/r02_tri3d.c"   /* 3D 삼각형 (Tri3) 모으기 · 정렬 · 잘라내기 · 부드러운 몸 메쉬 · optix 빛 계산 · 그림자 광선 */
#include "render/r03_gl.c"   /* GLManager (OpenGL · WebGL2) · 셰이더 · 사실적 투명 GL 판 */
#include "render/r04_terrain.c"   /* 텍스쳐 풀 · Terra 지형 (청크 · 굽기 올리기 · 풀) · 먼 나무 그림 (임포스터) */
#include "render/r05_retained.c"   /* GPU 에 올려 둔 모델 (mcGet · rtModel) · 붙박이 격자 (sgFrame) */
#include "render/r05b_sky.c"   /* 하늘 · 시간대 (tra.setSun · setMoon · 해 · 달 · 별 · 빛 · 안개색) */
#include "render/r05c_env.c"   /* 환경 반사 (opx.setEnvMap · setReflectZone) */
#include "render/r05d_cloud.c"   /* 3D 구름 (tra.setUltCloud) — 안개 부피를 구운 판 */
#include "render/r05e_after.c"   /* 잔상 (opx.setObjAfI) — 지나간 자세를 옅은 사본으로 */
#include "render/r05f_laser.c"   /* 안개 속 레이저 (opx.setLaser · setAirFog) — 빛의 길 · 번짐 격자 · 기본 그리기 띠 */
#include "render/r06_scene3d.c"   /* 3D 장면 그리기 (render3dIn — 오브젝트 · 지형 · 동굴 · 투영) */
#include "render/r07_swdepth.c"   /* 기본 그리기 깊이 버퍼 (dbDraw) · 사실적 투명 · 굴절 · 금속 합성 (dbComp · dbTrace) */
#include "render/r08_frame3d.c"   /* 계단 없애기 · 평면 거울 · render3d · 편집 손잡이 · 오버레이 */
#include "render/r08b_opx2.c"   /* optix 의 2D: 빛 · 불꽃 · 발광 · 섞기 방식 · 블룸 */
#include "render/r09_page.c"   /* 타일 · 글자 맞춤 · PageJaw (웹페이지) · rd_paint (한 프레임) */
#include "render/r10_window.c"   /* JSON · base64 · 창 · 입력 (키 · 마우스 · 터치) · Emulator 명령 · rd_* API */
