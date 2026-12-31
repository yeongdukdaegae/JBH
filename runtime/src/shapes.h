/* shapes.h — 부드러운 모델링 · 다각형 메쉬 만들기 · 세분화 · 꼭짓점 법선 (머리 파일만 · C 표준 라이브러리만)
 *   실행기 (runtime/src/gfx.c · oje.setShape · setLathe · setBlob · setSurface · setSmooth) 와 ModelList 플러그인
 *     (미리보기) 이 같은 것을 씀 → 화면과 게임이 똑같음
 *   ShPM = 다각형 메쉬: 꼭짓점 (붙어 있음 · 이음매도 하나) + 면 (꼭짓점 3 개 이상 · 모서리마다 UV · 면마다 부분 번호 0 부터)
 *   모양은 단위 상자 (-0.5 ~ 0.5) 안에 (크기로 늘림) — 메타볼 · 회전체 · 직접 만든 면은 받은 좌표 그대로
 *   면의 차례 = 밖에서 볼 때 시계 반대 (실행기의 큐브와 같음)
 *   세분화 = Catmull-Clark (면 → 사각형 · 둥글게) · 법선 = 모서리마다 (이웃 면과 각이 SH_CREASE 도보다 작으면 섞음 ·
 *     원기둥 옆면은 매끈 · 뚜껑 모서리는 날카롭게) */
#ifndef JB_SHAPES_H
#include "shapes/s1_basic.h" /* 기본 도형 */
#include "shapes/s2_curve.h" /* 돌출 · 메타볼 · 휘기 · 나누기 */
#endif
