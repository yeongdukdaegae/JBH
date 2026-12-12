# 여러 파일과 라이브러리

프로그램이 커지면 파일을 나눕니다. Jaw 에는 파일을 오가는 명령과, 함수를 모아 두는 라이브러리 파일 (`.jbl`) 이 있습니다.

## 파일 오가기

| 명령 | 동작 |
|---|---|
| `sendto("경로")` | 그 `.jb` 로 넘어감 — 지금 run 은 여기서 끝 (메뉴 → 게임 → 메뉴 …) |
| `setup("경로")` | 그 `.jb` 를 같이 실행 (기다리지 않고 다음 줄로) |
| `deBug("경로") save as ("id");` | 같이 실행하되, 그 파일에서 오류가 나도 프로그램은 멈추지 않음 |
| `termDebug("id")` | deBug 로 띄운 파일을 멈춤 |

`deBug` 로 띄운 파일의 오류는 `id.bugOn` · `id.bugMsg` · `id.bugLine` · `id.bugFile` 로 읽을 수 있습니다.

## 라이브러리 파일 (.jbl)

`lib/` 폴더에 `.jbl` 파일을 두고, 맨 위에 `Lib id 이름;` 을 씁니다. 라이브러리에는 `var` 와 `func` 만 둡니다.

`lib/base.jbl`

```jb
@@FILE lib-demo/lib/base.jbl@@
```

`lib/greet.jbl`

```jb
@@FILE lib-demo/lib/greet.jbl@@
```

`main.jb`

```jb
@@FILE lib-demo/main.jb@@
```

@@CONSOLE lib-demo@@

- `parent base` 는 선택입니다. 부모 라이브러리의 함수와 변수를 그대로 물려받습니다. 그래서 `greet` 를 `g` 로 불러와도 부모 `base` 의 `shout` 를 `g.shout(…)` 으로 부를 수 있습니다.

> **팁** 공통 함수를 부모 라이브러리에 두고, 기능별 라이브러리가 그것을 물려받게 나누면 파일이 많아져도 같은 코드를 되풀이하지 않습니다.

## 오브젝트에 붙은 파일 (2D)

DisPlayer 를 쓰는 2D 프로젝트에서는 파일을 오브젝트에 귀속시켜, 그 파일의 `func` 를 오브젝트의 메서드로 쓸 수 있습니다. `jaw.extends("부모.jb")` 로 상속하고, `<태그>.함수(…)` 로 태그가 붙은 모든 오브젝트의 함수를 부릅니다. 자세한 내용은 5 부의 DisPlayer 「파일 귀속」 · 「객체」 항목을 보십시오.
