# 조건과 반복

Jaw 의 조건은 **대괄호** 로 묶습니다. 반복은 `while` · `for` 대신 `loop` 하나로 씁니다.

## if

```jb
if [hp > 0]{
    print("살아 있음");
} else if [hp == 0]{
    print("쓰러짐");
} else{
    print("?");
}
```

조건 여러 개는 대괄호째 잇습니다.

```jb
if [hp > 0] and not [jaw.isKeyInput("esc")] or ([x < 0] xor [y < 0]){
    print("계속");
}
```

- 잇는 말: `and` · `or` · `xor` (둘 중 하나만) · `nand` · `nor` · `not [조건]` · `&&` · `||`
- 우선순위: `not` > `and` · `nand` > `xor` > `or` · `nor`. 헷갈리면 `( )` 로 묶습니다.

## loop

| 꼴 | 뜻 |
|---|---|
| `loop [조건]{ }` | 조건이 참인 동안 반복 |
| `loop{ }` | 무한 반복 (`terminate()` 나 `break()` 로 끝냄) |
| `loop [for (10)]{ }` | 10 번 반복 |
| `loop for 1000{ }` | 1000 밀리초 동안 반복 |
| `loop [조건] for 3000{ }` | 조건이 참이고 3000 ms 가 지나지 않은 동안 |

```jb
var int call k = 0;
loop [k < 3]{
    print(k);
    k += 1;
}

loop [for (5)]{
    print("다섯 번");
}
```

## 반복 안에서

| 명령 | 뜻 |
|---|---|
| `break()` | 가장 안쪽 `loop` 를 빠져나감 |
| `return()` | 가장 안쪽 `loop` 의 처음 (조건 검사) 으로 — 다른 언어의 `continue` |
| `wait(ms)` | 그 시간만큼 기다림 |
| `goTo(줄)` | 그 줄의 문장으로 넘어감 (지금 블록이나 바깥 블록의 문장만) |

`return()` 은 다른 언어의 `return` 과 뜻이 다릅니다. 함수에서 값을 돌려줄 때는 `returnVal(값)` 을 씁니다 (6 장).

## 매 프레임 반복

화면이 있는 프로그램은 보통 다음 꼴로 매 프레임 상태를 바꿉니다.

```jb
loop{
    obj.ball.Xpos = obj.ball.Xpos + 2;
    dis.waitF(1);        // 화면 프레임 하나만큼 기다림
}
```

`waitF(1)` 을 빼면 화면이 그려질 틈이 없어 굳습니다.
