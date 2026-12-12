# 다른 언어에서 오셨다면 {part="부록" appendix="A"}

| 하고 싶은 것 | Jawbreaker | 다른 언어에서 흔한 꼴 (Jaw 에서는 안 됨) |
|---|---|---|
| 라이브러리 쓰기 | `Use DisPlayer call dis;` | `import` · `#include` |
| 변수 | `var int call hp = 10;` | `int hp = 10;` · `let` · `const` |
| 형식 | `int` `float` `string` `bit` `list` `compound` `matrix[행, 열]` `data` | `bool` · `array` |
| 조건 | `if [hp > 0]{ … } else{ … }` (기본 꼴) | `if (hp > 0)` 도 동작하지만 대괄호를 권함 |
| 반복 | `loop [i < 10]{ }` · `loop [for (10)]{ }` · `loop{ }` · `loop for 1000{ }` | `while` · `for (…)` |
| 값 바꾸기 | `k += 1;` · `k = k + 1;` | `k++` |
| 반복 탈출 · 처음으로 | `break();` · `return();` | `break;` · `continue;` |
| 값 돌려주기 | `returnVal(값);` | `return 값;` |
| 실행 코드 | 반드시 `run{ … }` 안 | 맨 위 단계에 문장 |
| 문자열 잇기 | `"점수 " + s` · `"Lv." lv` · `"%s%점"` | `f"…"` · `` `${}` `` |
| 숫자 → 문자열 | `"" + n` | `str(n)` · `toString()` |
| 번호 | **1 부터** (리스트 · 행렬 · 글자) · data 만 0 부터 | 0 부터 |
| 위치 · 크기 | `[x, y]` · `[x, y, z]` | `{x: …}` |
| 행렬 여러 줄 | `[1, 2 \| 3, 4]` | `[[1, 2], [3, 4]]` (이것은 compound) |
| 기다리기 | `wait(ms);` · `dis.waitF(1);` | `sleep` |
| 로그 | `print(값);` | `console.log` |

**특수 문법** — 명령마다 정해져 있습니다.

- `… save as ("id")` — `mag.importFile("img/a.png") save as ("hero");`
- `… to [x, y] for ms` — `dis.moveObj("box") to [200, 0] for 500;`
- `… as ("변수")` — `jaw.pasteText() as ("s");`
