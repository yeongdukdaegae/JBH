/* gfx.c — 오브젝트 · 물리 · 3D 라이브러리 명령의 묶음
 *   사람이 다루기 쉽게 기능별 조각 (gfx 폴더의 g01 ~ g14) 으로 나눔 — 이 파일은 차례대로 포함만 함 (한 번역 단위 그대로 · 동작 같음)
 *   조각은 Makefile · jdh build exe · wasm build.sh 가 따로 컴파일하지 않음 (runtime/src 바로 아래 .c 만 컴파일)
 */
#include "gfx/g01_core.c"   /* 오브젝트 저장 · 상태 · 카메라 · 그리기 목록 · 부모/자식 · moveObj · 텍스쳐 · 애니메이션 */
#include "gfx/g02_physics2d.c"   /* 콜라이더 · 트리거 · 2D 물리 · 틱 */
#include "gfx/g03_objects.c"   /* 다시 만들기 · 귀속 · 장면 · 메서드 · 팝업 · 키 · 마우스 · 값 (gfx_value) · 타일맵 · 스피커 · id 인자 */
#include "gfx/g03b_pip.c"   /* 장면 칸 (can.setPIPScene) · 칸 장면 run 의 명령 · 값 · 차례 */
#include "gfx/g03c_input.c"   /* Canvas 입력칸 (can.setInputBox) */
#include "gfx/g03e_slider.c"   /* Canvas 슬라이더 (can.setSlider) */
#include "gfx/g03d_video.c"   /* 동영상 (can.setVideoPlayer) */
#include "gfx/g04_objector.c"   /* obJector 3D · optix 명령 (opxCall) · jook 머리 */
#include "gfx/g05_wak.c"   /* wakppuBall 1 · 2 단계 (말랑함 · 격자 용수철) */
#include "gfx/g06_jook.c"   /* jook 묶음 (groupize) · 회전 물리 */
#include "gfx/g04b_anim.c"   /* glTF 뼈 애니메이션 명령 (playModelAnim · setBoneChild …) */
#include "gfx/g07_softbody.c"   /* wakppuBall 3 단계 (소프트바디 · 고무막) */
#include "gfx/g08_fluwery.c"   /* Fluwery 액체 — 입자 (PBF · 스레드 · 구역 바람) */
#include "gfx/g09_fluwery_height.c"   /* Fluwery 높이 물 (SWE) · 물줄기 · 물방울 · 거품 · 표면 메쉬 */
#include "gfx/g10_terra.c"   /* Terra 지형 명령 · 흩뿌리기 · 동굴 */
#include "gfx/g11_steamfunk.c"   /* SteamFunk 기체 · 붙은 상자 묶기 · 상자 물리 명령 */
#include "gfx/g10b_water.c"   /* Terra 큰 물 (바다 · 호수 · 파도 · jook.setFloat) */
#include "gfx/g10c_fog.c"   /* 점 안개 (oje · dis.setFog) */
#include "gfx/g12_emu.c"   /* Emulator 편집 채널 (gfx_emu_cmd · 손잡이 · 도구) */
#include "gfx/g12b_table.c"   /* 표 (dis.setGraph) */
#include "gfx/g13_dispatch.c"   /* 명령 나눠 보내기 (ojeCall · gfxCallInner) */
#include "gfx/g14_keframe.c"   /* 사용자 라이브러리 오브젝트 접근 · KefRame (키프레임 · 뼈 · 카메라 애니메이션) */
