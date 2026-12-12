# 사용자 정의 타입

`Type` 으로 여러 값을 묶은 나만의 형식을 만듭니다 (0.10.1).

@@RUN type@@

- `var Monster call m;` 은 모든 필드가 기본값인 몬스터입니다.
- `b = o;` 뒤 `b.hp = 1;` 을 해도 `o.hp` 는 75 그대로입니다. 타입은 값처럼 복사되기 때문입니다.

> **팁** 타입이 값처럼 복사된다는 점은 여러 run 이 동시에 돌 때 특히 안전합니다. 각 run 이 자기 복사본을 고치므로 서로의 값을 덮어쓰지 않습니다.

## 규칙

- 타입 이름은 프로젝트 전체에서 하나이고, 어느 파일에서 만들어도 모든 파일에서 씁니다. 대문자로 시작하기를 권합니다.
- 필드 이름과 형식은 실행 전에 검사합니다.
- **값처럼 복사됩니다.** `var Monster call b = o;` 뒤 `b` 를 바꿔도 `o` 는 그대로입니다.
- `==` · `!=` 는 모든 필드가 같은지 비교합니다.
- 리스트에는 넣을 수 없고 `compound` 에 넣습니다. 꺼낼 때는 타입 변수에 받습니다: `var Monster call b = ms[2];`
- 자기 자신을 필드로 가질 수 없습니다.

## JSON 과 저장

```jb
var string call s = toJson(o);           // {"name":"orc","hp":75,…}
var Monster call back = Monster(fromJson(s));
```

저장소 (Store) 나 네트워크로 보낼 때도 필드 이름이 붙은 JSON 으로 오갑니다.

## 함수 필드

```jb
Type Button{ var func(string) call onClick = noop; }
```

함수 필드는 기본값 함수 이름이 꼭 있어야 하고, 부를 때는 먼저 변수에 받습니다: `var func(string) call h = b.onClick; h("a");`
