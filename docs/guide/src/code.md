# Jawbreaker 코드 레퍼런스 — @@VER@@

> Jawbreaker 언어의 기본 · 변수 형식 · 모든 내장 라이브러리의 명령 · 함수 · 값을 표로 모은 문서입니다. IDE 사용법은 따로: [`ide-guide.md`](ide-guide.md).
> 기준: JDH @@VER@@ · 원본: `docs/guide/src/code.md` + `editor/native/docs/ko/*.jbl` (Dev. 의 내장 설명서) — `python3 tools/genmanual.py` 로 다시 만듭니다.
> AI 코딩 도구에 붙여 넣을 설명서는 따로: `docs/ai/jawbreaker-guide.md`.

---

## 1. 언어 기본

```jb
Use jawbreaker call jaw;          // 라이브러리를 별칭으로 (파일 맨 위)

var int call score = 0;           // var 형식 call 이름 = 값;
var public float call speed;      // public = 프로젝트 전체에서 공유 (선언 때 값 없음)

func int add(int a, int b){       // 값을 돌려주는 함수
    return(a + b);
}

run{                              // 실행할 코드는 run 안에 (여러 개면 동시에)
    score = add(1, 2);
    print("점수 %score%");          // %변수% = 값 넣기
    if [score > 2]{ log("크다"); } else{ log("작다"); }
    loop [score < 10]{ score += 1; }   // += -= *= /=
    loop [for (3)]{ log("세 번"); }
}
```

- 맨 위 단계에는 `Use` · `var` · `func` · `run` 만 씁니다.
- 조건은 대괄호 `[ ]` · 반복은 `loop` · 번호는 1 부터 (리스트 · 행렬 · 글자) · `data` 의 바이트 번호만 0 부터.
- 자세한 문법 · 형식 · 명령은 2 장의 jawbreaker 표를 보십시오.

### 1.1 변수 형식 한눈에

| 형식 | 담는 것 | 예 |
|---|---|---|
| `int` | 정수 | `var int call n = 3;` |
| `float` | 실수 | `var float call x = 1.5;` |
| `string` | 글자 | `var string call s = "안녕";` |
| `bit` | 0 · 1 (참 · 거짓) | `var bit call on = 1;` |
| `matrix[행, 열]` | 실수 행렬 (위치 `[x, y]` · `[x, y, z]` 도 행렬) | `var matrix[1, 2] call p = [3, 4];` |
| `list` | 숫자 · 글자 목록 | `var list call a = [1, 2, "셋"];` |
| `compound` | 무엇이든 넣는 목록 (행렬 · 리스트 · compound 포함) | `var compound call c = [1, "a", [1, 2]];` |
| `data` | 바이트 묶음 (번호 0 부터) | `var data call d = 값;` |

- `var public 형식 call 이름;` = 프로젝트 전체 (모든 .jb · .jbl) 에서 같은 변수.
- 함수 매개변수 · 돌려주는 값에도 위 형식을 씁니다 (넘길 때 복사).

### 1.2 앞으로 바뀔 것 (설계 단계)

- 0.12 행렬 개편 (행렬끼리 연산 · 0 부터 번호 · 고윳값) 은 아직 들어 있지 않습니다 — `docs/design/matrix-0.12.md` (구상 문서).
