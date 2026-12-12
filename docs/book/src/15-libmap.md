# 내장 라이브러리 지도

Jaw 의 내장 라이브러리는 21 개입니다. 일부는 다른 라이브러리 아래에 있는 **하위 라이브러리** 라서, 같은 파일에 부모도 `Use` 해야 합니다.

@@FIGURE libmap@@

## 종속 관계

| 라이브러리 | 하는 일 | 같은 파일에 필요한 것 |
|---|---|---|
| jawbreaker | 문법 · 수학 · 문자열 · JSON · 시간 · 입력 | — |
| DisPlayer | 2D 화면 · 오브젝트 · 글자 | — |
| obJector | 3D 화면 · 모델 · 빛 · 카메라 | — |
| GLManager | GPU 3D 그리기 | — |
| Zerver | 네트워크 · 서버 · 웹 API | — |
| Store | 꺼져도 남는 저장소 | — |
| Locmitt | 서버 없이 같이 하기 | — |
| PageJaw | 스크롤 웹 페이지 | — |
| colliders | 2D 물리 | DisPlayer |
| Canvas | 마우스 · 터치 · 버튼 · 장면 | DisPlayer 또는 obJector |
| Magellan | 그림 · 텍스쳐 · 파일 이름 붙이기 | DisPlayer 또는 obJector |
| soundMaster | 소리 · 공간 음향 | Magellan (과 그 부모) |
| SeongBin | 2D 카메라 | DisPlayer · Canvas (2D 전용) |
| YunMint | 3D 카메라 | obJector |
| jook | 3D 물리 | obJector |
| Terra | 지형 · 동굴 · 심기 · 풀 | obJector · jook |
| Fluwery | 액체 | obJector · jook |
| optix | 빛 · 그림자 광선 | obJector |
| SteamFunk | 기체 · 연기 | DisPlayer 또는 obJector |
| wakppuBall | 말랑함 · 부서짐 | DisPlayer + colliders 또는 obJector + jook |
| KefRame | 키프레임 · 뼈 | wakppuBall (와 그 부모) |

- 부모를 빠뜨리면 검사에서 바로 알려 줍니다.
- `Use` 하지 않은 라이브러리는 프로젝트에 들어가지 않습니다.
