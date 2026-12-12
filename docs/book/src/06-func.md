# 함수

함수는 `func` 로 만듭니다. 값을 돌려주는 함수는 `func` 다음에 돌려줄 형식을 적고, `returnVal(값)` 으로 돌려줍니다.

```jb
func hello(string who){
    print("안녕, " + who);
}

func int add(int a, int b){
    returnVal(a + b);
}

run{
    hello("Jaw");
    var int call s = add(1, 2);
    print(add(3, 4) * 2);
}
```

- 돌려줄 형식에는 `int` · `float` · `string` · `bit` · `matrix[행, 열]` · `list` · `compound` · 타입이 올 수 있습니다.
- `returnVal(값)` 없이 끝나면 그 형식의 기본값 (0 · "" · 빈 리스트 · 0 행렬) 을 돌려줍니다.
- 값을 돌려주는 함수를 문장으로만 불러도 됩니다 (값은 버림).
- 예전 꼴 `return(값)` 도 그대로 동작합니다.

## 넘길 때는 복사

리스트 · compound · 행렬 · 타입을 넘기거나 돌려받을 때는 **복사** 됩니다. 함수 안에서 바꿔도 넘긴 변수는 그대로입니다.

```jb
func compound hit(compound mon, int dmg){
    mon[2] = mon[2] - dmg;
    returnVal(mon);
}
run{
    var compound call p = ["피카츄", 35];
    p = hit(p, 10);      // 돌려받은 값을 다시 넣어야 바뀜
}
```

## 식 안의 함수는 기다리지 않음

식 안에서 부른 함수는 끝까지 한 번에 실행됩니다. 그래서 그 안에서는 `wait` · `dis.waitF` · `… for ms` · `sendto` 를 쓸 수 없습니다.

## 함수 값

함수 자체를 변수에 담고 넘길 수 있습니다. 형식은 `func(매개변수 형식, …) 돌려주는 형식` 입니다.

```jb
func float dbl(float x){ returnVal(x * 2); }
func float twice(func(float) float g, float x){ returnVal(g(g(x))); }

run{
    var func(float) float call f = dbl;
    print(f(3));             // 6
    print(twice(dbl, 3));    // 12
}
```

익명 함수는 값이 필요한 자리 어디든 쓸 수 있습니다.

```jb
var func(float) float call tri = func(float x) float { returnVal(x * 3); };
```

- 익명 함수 안에서는 매개변수와 파일 변수 (맨 위 `var`) 만 쓸 수 있습니다. 바깥 변수를 잡는 함수 (클로저) 는 없습니다.
- 함수 값은 코드를 가리키므로 리스트 · JSON · 저장소 · 네트워크로 보낼 수 없습니다.
- 매개변수와 돌려주는 형식이 정확히 같아야 넣을 수 있고, 실행 전에 검사합니다.
