/* render.c — 화면 그리기 (SDL2 · GL · WebGL2) 의 묶음
 *   사람이 다루기 쉽게 기능별 조각 (render 폴더의 r01 ~ r10) 으로 나눔 — 이 파일은 차례대로 포함만 함 (한 번역 단위
 *     그대로 · 동작 같음)
 *   조각은 Makefile · jdh build exe · wasm build.sh 가 따로 컴파일하지 않음 (runtime/src 바로 아래 .c 만 컴파일)
 */
#include "render/r01a_font.c" /* 이미지 읽기 · 글꼴 · 글자 크기 */
#include "render/r01b_window.c" /* 창 열기 · 화면 단위 · 링크 */
#include "render/r01d_image.c" /* 채우기 · 이미지와 도형 텍스쳐 */
#include "render/r01e_draw2d.c" /* 글자 · 네모 · 빛남 · 2D 말랑한 몸과 기체 */
#include "render/r01f_widgets.c" /* 입력칸 · 슬라이더 · 표 · 동영상 */
#include "render/r01g_object.c" /* 오브젝트 하나 그리기 · 라이브러리가 그리는 창구 */
#include "render/r02a_list.c" /* 3D 삼각형 모으기 · 투영 */
#include "render/r02b_clip.c" /* 잘라내기 · 내보내기 · 정렬 · 부드러운 몸 메쉬 */
#include "render/r02c_light.c" /* 빛 · 물색 */
#include "render/r02d_bvh.c" /* 광선 나무 · 그림자 · 둘레 가림 · 조각 면 */
#include "render/r02e_gas.c" /* 깨진 면 · 기체 그리기 */
#include "render/r03a_plan.c" /* 그림자 상자와 그릴 차례 정하기 */
#include "render/r03h_gi.c" /* 간접광의 격자 크기 · GL 셰이더 */
#ifndef JB_WASM
#include "render/r03b_shader.c" /* GL 셰이더 만들기 (glInit) */
#include "render/r03i_giup.c" /* 간접광 격자 올리기 */
#include "render/r03c_upload.c" /* 모델 · 지형 올리기 · 올려 둔 모델 그리기 */
#include "render/r03d_glass.c" /* 사실적 투명 (GL) */
#include "render/r03e_hdr.c" /* HDR · 블룸 · 둘레 가림 · 깊이 */
#include "render/r03f_shadow.c" /* 그림자 지도 · 한 프레임 그리기 (glDraw3) */
#else
#include "render/r03g_web.c" /* 웹 (WebGL2) 쪽 같은 일 */
#endif
#include "render/r04a_texture.c" /* 지형 텍스쳐 · 텍스쳐 풀 */
#include "render/r04b_far.c" /* 먼 나무 (그림으로 바꿔 그리기) */
#include "render/r04c_grass.c" /* 풀 · 구멍 */
#include "render/r04d_draw.c" /* 지형 · 동굴 메쉬 그리기 */
#include "render/r05a1_model.c" /* GPU 에 올려 둔 모델 (rtModel) */
#include "render/r05a2_static.c" /* 붙박이 격자 (sgFrame) · 누름 */
#include "render/r05b_sky.c" /* 하늘 · 시간대 (tra.setSun · setMoon · 해 · 달 · 별 · 빛 · 안개색) */
#include "render/r05c_env.c" /* 환경 반사 (opx.setEnvMap · setReflectZone) */
#include "render/r05d_cloud.c" /* 3D 구름 (tra.setUltCloud) — 안개 부피를 구운 판 */
#include "render/r05e_after.c" /* 잔상 (opx.setObjAfI) — 지나간 자세를 옅은 사본으로 */
#include "render/r05f1_trace.c" /* 레이저: 빛의 길 (굴절 · 반사 · 부채꼴) */
#include "render/r05f2_glow.c" /* 레이저: 빛줄기 · 번짐 격자 · 그리기 */
#include "render/r05g1_probe.c" /* 간접광: 빛을 재는 점 · 광선 (opx.setIndirect) */
#include "render/r05g2_grid.c" /* 간접광: 격자 자리 · 조금씩 다시 재기 */
#include "render/r06a_batch.c" /* 3D 장면: 화면 밖 고르기 · 꼭짓점 채우기 */
#include "render/r06b_scene.c" /* 3D 장면 그리기 (render3dIn) */
#ifndef JB_WASM
#include "render/r07a_raster.c" /* 기본 그리기: 삼각형 칠하기 · 깊이 · 그림자 지도 */
#include "render/r07d_indirect.c" /* 기본 그리기: 간접광을 화소에 */
#include "render/r07b_trace.c" /* 기본 그리기: 환경 · 광선 따라가기 */
#include "render/r07c_compose.c" /* 기본 그리기: 겹치기 · 한 프레임 (dbDraw) */
#endif
#include "render/r08a1_effects.c" /* 평면 거울 · 불꽃 · 입자 · 안개 */
#include "render/r08a2_frame.c" /* 한 프레임의 3D · 편집 손잡이 · 오버레이 */
#include "render/r08b_opx2.c" /* optix 의 2D: 빛 · 불꽃 · 발광 · 섞기 방식 · 블룸 */
#include "render/r09a_screen.c" /* 타일 · 색 조절 · 장면 칸 · 오브젝트 차례대로 그리기 */
#ifndef JB_WASM
#include "render/r09b_page.c" /* PageJaw (웹페이지) 그리기와 입력 */
#endif
#include "render/r09c_present.c" /* 한 프레임 내보내기 · 화면 찍기 */
#include "render/r10a_tilemap.c" /* JSON · base64 · 타일맵 */
#include "render/r10b_pointer.c" /* 화면 ↔ 장면 자리 · Emulator 편집 마우스 */
#include "render/r10c_input.c" /* 키 · 마우스 · 터치 · 창 이벤트 */
