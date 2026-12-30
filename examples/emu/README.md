# 대형 중전철 전동차

도면(정면 · 옆면 그림)대로 만들고 창 배치 · 연결기 · 하부 기기는 분당선 351000 호대 사진을 참고한 4 도어 전동차 (둘러보기는 6 량: tc-m-m-t-m-tc) 모델과 둘러보기 화면입니다. 모델은 `python3 tools/emu.py` 로 다시 만듭니다 (numpy · scipy · shapely 2.1 이상).

- **모델** (`models/`, 단위 m · 원점 = 레일 윗면의 차 가운데 · 운전실 쪽 +Z): `emu_tc` 운전실 차 · `emu_m` 집전기 차 · `emu_t` 중간 차 · `emu_*_glass` 유리 · `emu_door_*` 문짝 · `emu_head` / `emu_tail` 켜진 전조등 / 후미등 · `emu_panto_up` / `down`
- **치수**: 폭 3.12 · 차체 19.5 (운전실 차는 앞으로 0.9 더 김) · 차 간격 20 · 지붕 3.80 · 바닥 1.15 · 문 폭 1.3 넷 (가운데 ±2.435, ±7.305) · 문 사이 통창 2.0 (문에서 0.79 떨어짐) · 대차 간격 13.8 · 궤간 1.435 · 앞 빗변 기울기 -3
- **다른 맵에서 쓰기**: `lib/emu.jbl` 과 `models/emu_*.glb` 를 옮기고 `Use emu call em;` → `em.car(1, "tc", 0);` 한 번 → 매 프레임 `em.put(1, x, y, z, yaw);` · `em.door(왼쪽, 오른쪽);` · `em.light(1, 1);`
- **둘러보기 키**: 1 앞 · 2 옆 · 3 비스듬히 (화살표로 돌기 · 거리) · 4 객실 · 5 운전실 · O 문 · L 전조등 / 후미등
- **구동음**: `lib/emusound.jbl` + `sfx/*.ogg` (`python3 tools/sound.py` 로 다시 만듦 · numpy · scipy · ffmpeg). 영구자석 동기 전동기와 2 레벨 VVVF 인버터를 계산해 만든 소리이고 녹음이 아님. `es.setup();` 한 번 → 매 프레임 `es.run_(1 가속 · 0 타행 · -1 제동, 속도, dt);` · 가속은 `es.accel(속도)`, 제동은 3.5 km/h/s 로 달려야 음높이가 맞음. 들어 보기 `sfx/demo.mp3`
- **운전**: W 가속 · S 제동 · 떼면 타행 (최고 120 km/h · 문이 열려 있으면 닫힌 뒤 출발)
- **차내 안내와 광고**: 통로 위 화면은 `em.screen(역 1 ~ 30, 0 다음 역 · 1 이번 역);` · `em.ad(1 ~ 8);` (공도행 기준 그림 `images/info`). 문 위와 차 끝 벽의 노선도 = `images/routemap.jpg`, 광고 = `images/ads` (회사와 행사는 모두 지어낸 것). 그림은 `python3 tools/images.py 글꼴폴더` 로 다시 만듦 (글꼴 Pretendard · SIL OFL)
- 다른 맵으로 옮길 때는 `images/` 도 함께 옮김
