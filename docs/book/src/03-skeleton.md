# 프로그램의 뼈대 {part="2 부 · 언어"}

Jaw 코드 파일 (`.jb`) 의 맨 위 단계에는 네 가지만 올 수 있습니다: `Use` · `var` · `func` · `run`.

```jb
Use jawbreaker call jaw;          // 라이브러리를 별칭으로

var int call score = 0;           // 파일 변수

func int add(int a, int b){       // 함수
    returnVal(a + b);
}

run{                              // 실행할 코드
    score = add(1, 2);
    print("점수 %score%");
}
```

## Use — 라이브러리 켜기

`Use 라이브러리 call 별칭;` 으로 라이브러리를 켜고, 그 뒤로는 `별칭.명령(…);` 으로 부릅니다. 별칭은 자유롭게 정합니다.

```jb
Use DisPlayer call dis;
dis.setDisplay();
```

`jawbreaker` 의 명령은 별칭 없이도 부를 수 있습니다. `print(…)` 와 `jaw.print(…)` 는 같습니다.

## run — 실행 블록

- 실행할 문장은 반드시 `run{ … }` 안에 씁니다. 맨 위 단계에 문장을 쓰면 검사 오류입니다.
- `run` 을 여러 개 쓰면 **모두 동시에** 실행됩니다. 맨 위의 `var` 는 run 들이 함께 씁니다.
- 한 run 에서 `terminate()` 를 부르거나 오류가 나면 프로그램 전체가 멈춥니다. 그 run 하나만 끝내려면 `terminateThis()` 를 씁니다.

```jb
run{
    loop{ print("A"); wait(500); }
}
run{
    loop{ print("B"); wait(700); }
}
```

run 에 이름을 붙이고 멈추거나 얼리는 방법, 코어를 지정하는 방법은 11 장 (run 제어와 코어) 에서 다룹니다.

## 문장과 주석

- 문장은 `;` 로 끝냅니다. 블록 `}` 뒤에는 `;` 를 붙이지 않습니다.
- 한 줄 주석은 `//`, 여러 줄 주석은 `/* … */` 입니다.
