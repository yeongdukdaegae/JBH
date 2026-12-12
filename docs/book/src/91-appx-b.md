# 자주 하는 실수 {appendix="B"}

1. **조건에 소괄호** — `if (x > 0)` 이 아니라 `if [x > 0]`. `loop` 도 같습니다.
2. **while · for** — 없습니다. `loop [조건]{ }` · `loop [for (10)]{ }` 를 씁니다.
3. **화면을 켜는 순서** — `setDisplay();` → (`setResol(720);`) → `setupObject();` → 오브젝트 만들기.
4. **매 프레임 반복에 waitF 빠뜨림** — `loop{ … dis.waitF(1); }` 가 아니면 화면이 굳습니다.
5. **하위 라이브러리만 Use** — 부모도 같은 파일에 `Use` 해야 합니다 (15 장 표).
6. **2D 와 3D 를 섞음** — DisPlayer 와 obJector 는 같은 장면에서 함께 못 씁니다. obJector 에서 만든 2D 오브젝트는 화면에 고정된 UI 입니다.
7. **3D 크기 인자** — `oje.setSphere` 는 지름 행렬, `jook.setBall` 은 반지름 숫자.
8. **그림만 만들고 물리를 기대함** — 물리는 같은 id 로 따로: 2D `col.setCollider`, 3D `jook.setBox` · `jook.setBall`.
9. **바닥이 떨어짐** — 움직이지 않을 몸은 `col.setAnchor("id", true);` · `jook.setAnchor("id", true);`.
10. **식 안의 함수에서 기다림** — 식 안에서 부른 함수에서는 `wait` · `waitF` · `… for ms` · `sendto` 를 못 씁니다.
11. **리스트에 행렬 · 리스트를 넣음** — `list` 는 숫자 · 문자열만. 섞으려면 `compound`.
12. **없는 키 이름** — 9 장의 키 이름 목록을 보십시오.
13. **문자열 안의 %** — `"%이름%"` 은 변수로 바뀝니다. 글자 `%` 는 `%%`.
14. **각도 단위** — `sin` · `cos` · 회전은 **도**. 라디안은 이름 끝에 `Rad`.
15. **좌표계** — 2D 는 화면 가운데가 (0, 0) 이고 위쪽이 +. 3D 는 y 가 위.
16. **return() 의 뜻** — 반복문 안의 `return()` 은 반복 처음으로 (continue). 함수의 값은 `returnVal(값)`.
17. **시범적 기능** — 패치 노트에 「시범적 기능」 이라고 적힌 기능은 Dev. 설정에서 「시범적 기능」 을 켜야 검사를 통과합니다.
18. **Lite (웹 판)** — 서버 (Zerver) · Locmitt · `.jbx` · Python · C 하위 언어가 안 됩니다.
