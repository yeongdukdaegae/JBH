/* 실행기 내부 — run.c (언어) · gfx.c (오브젝트 · 물리 · 장면 · 카메라) · render.c (SDL 화면 · 입력) · audio.c (소리)
 * 가 함께 씀 */
#ifndef RT_H
#define RT_H
#include "jb.h"
#include <pthread.h>
#include <stdarg.h>
#define ENVON(n) \
    (__extension__({ \
        static int v_ = -1; \
        if (v_ < 0) v_ = getenv(n) != NULL; \
        v_; \
    })) /* 시험용 환경 변수: 처음 한 번만 읽음 (입자 · 삼각형마다 getenv 가 느림) */

#include "rt/h1_run.h" /* 옵션 · 실행 상태 · 서버와 통신 */
#include "rt/h2_draw3d.h" /* PageJaw · 지형 · 안개 · 빛 · 액체의 그리기 선언 */
#include "rt/h3_object.h" /* 3D 모델 · 오브젝트 (Obj) · 그리기 목록 */
#include "rt/h4_window.h" /* 창 · 입력 · 게임패드 · 소리 · 동영상 */
#endif
