/* LayerCake — 2D 도형 · 레이어 만들기 · 보기 (JawBreaker Dev. 플러그인 · API II + 오른쪽 사이드바 · 0.10.0)
 *
 *   ModelList 와 같은 소스 (sdk/plugins/modellist/modellist.c) 를 2D 전용으로 만든 것 — ModelList 의 2D 모드와 같은
 *     기능 + 레이어
 *   오른쪽 도구 창 줄의 ▤ (또는 Ctrl+Shift+L) 로 펼침 · DisPlayer (사각형 · 원 · 다각형) · colliders · Magellan 텍스쳐
 *   레이어 = dis.setObjLayer (칸 「레이어」 · ▼ ▲ · [ ] 키) — 클수록 위 · 같으면 먼저 만든 것이 아래 (엔진과 같음)
 *
 *   만들기: jdh plugin build sdk/plugins/layercake → jdh plugin pack sdk/plugins/layercake
 */
#define LAYERCAKE 1
#include "../modellist/modellist.c"
