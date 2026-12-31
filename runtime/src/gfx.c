/* gfx.c — 오브젝트 · 물리 · 3D 라이브러리 명령의 묶음
 *   사람이 다루기 쉽게 기능별 조각 (gfx 폴더의 g01 ~ g14) 으로 나눔 — 이 파일은 차례대로 포함만 함 (한 번역 단위
 *     그대로 · 동작 같음)
 *   조각은 Makefile · jdh build exe · wasm build.sh 가 따로 컴파일하지 않음 (runtime/src 바로 아래 .c 만 컴파일)
 */
#include "gfx/g01a_store.c" /* 오브젝트 저장 · 장면 · 카메라 · 그리기 목록 */
#include "gfx/g01b_move.c" /* 색 · 부모와 자식 · 움직임 · 그림 바꾸기 */
#include "gfx/g02_physics2d.c" /* 콜라이더 · 트리거 · 2D 물리 · 틱 */
#include "gfx/g03a1_scene.c" /* 다시 만들기 · 복제 · 귀속 · 장면 · 팝업 · 키 · 마우스 */
#include "gfx/g03a2_values.c" /* 값 읽기 · 값 넣기 · 타일맵 · 스피커 · 인자 */
#include "gfx/g03b_pip.c" /* 장면 칸 (can.setPIPScene) · 칸 장면 run 의 명령 · 값 · 차례 */
#include "gfx/g03c_input.c" /* Canvas 입력칸 (can.setInputBox) */
#include "gfx/g03e_slider.c" /* Canvas 슬라이더 (can.setSlider) */
#include "gfx/g03d_video.c" /* 동영상 (can.setVideoPlayer) */
#include "gfx/g04a1_camera.c" /* obJector: 카메라 · 회전 · 3D 자리 */
#include "gfx/g04a2_optix.c" /* optix 명령 · YunMint · 모델과 재질 찾기 */
#include "gfx/g05_wak.c" /* wakppuBall 1 · 2 단계 (말랑함 · 격자 용수철) */
#include "gfx/g06a_contact.c" /* jook: 부딪힘 풀기 */
#include "gfx/g06b_group.c" /* jook: 묶음 · 폴리곤 몸 · 입자 부딪힘 */
#include "gfx/g04b_anim.c" /* glTF 뼈 애니메이션 명령 (playModelAnim · setBoneChild …) */
#include "gfx/g07a_body.c" /* 말랑한 몸: 모양 · 변형 · 부딪힘 */
#include "gfx/g07b_step.c" /* 말랑한 몸: 한 걸음 (wakSub) */
#include "gfx/g07c_membrane.c" /* 고무막 · 누르기 */
#include "gfx/g08a_solid.c" /* 액체 입자: 스레드 · 벽 · 뜨는 힘 */
#include "gfx/g08b_step.c" /* 액체 입자: 강 · 한 걸음 (fluSub) */
#include "gfx/g08c_surface.c" /* 액체 입자: 물줄기 · 물방울 · 표면 메쉬 */
#include "gfx/g09a_field.c" /* 높이 물: 물결 · 튐 */
#include "gfx/g09b_parts.c" /* 높이 물: 떨어지는 물 · 거품 · 메쉬 */
#include "gfx/g09c_calls.c" /* 액체 고르기 · Fluwery 명령 */
#include "gfx/g10a1_terrain.c" /* Terra 지형 명령 */
#include "gfx/g10a2_scatter.c" /* Terra 흩뿌리기 (나무 · 풀) */
#include "gfx/g10a3_cave.c" /* Terra 동굴 */
#include "gfx/g10a4_world.c" /* Terra 넓은 세계 나눠 읽기 */
#include "gfx/g11a_gas.c" /* SteamFunk 기체 */
#include "gfx/g11b_box.c" /* 붙은 상자 묶기 · 상자 물리 명령 */
#include "gfx/g10b_water.c" /* Terra 큰 물 (바다 · 호수 · 파도 · jook.setFloat) */
#include "gfx/g10c_fog.c" /* 점 안개 (oje · dis.setFog) */
#include "gfx/g12_emu.c" /* Emulator 편집 채널 (gfx_emu_cmd · 손잡이 · 도구) */
#include "gfx/g12b_table.c" /* 표 (dis.setGraph) */
#include "gfx/g13a_objector.c" /* 글자 모으기 · obJector 명령 (ojeCall) */
#include "gfx/g13b_calls.c" /* 나머지 명령 나눠 보내기 (gfxCallInner) */
#include "gfx/g14a_curve.c" /* 라이브러리의 오브젝트 접근 · 키프레임 곡선 */
#include "gfx/g14b_pose.c" /* 키프레임: 뼈 자세 계산 */
#include "gfx/g14c_calls.c" /* 키프레임: 카메라 · KefRame 명령 */
