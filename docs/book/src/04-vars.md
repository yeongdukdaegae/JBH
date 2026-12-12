# 변수와 형식

변수는 `var 형식 call 이름 = 값;` 으로 만듭니다. 문장으로 읽으면 "형식이 ○○ 인 변수, 이름은 △△" 입니다.

```jb
var int call hp = 100;
var float call speed = 2.5;
var string call name = "slime";
var bit call alive = true;
```

## 기본 형식

| 형식 | 담는 것 | 예 |
|---|---|---|
| `int` | 정수 | `var int call n = 3;` |
| `float` | 실수 (`double` 도 같은 뜻) | `var float call x = 1.5;` |
| `string` | 글자 | `var string call s = "안녕";` |
| `bit` | 0 · 1 (`true` · `false`) | `var bit call on = true;` |

목록 · 행렬 · 바이트 형식 (`list` · `compound` · `matrix` · `data`) 은 7 장, 사용자 정의 타입 (`Type`) 은 8 장에서 다룹니다.

## 값 바꾸기

```jb
hp = hp - 10;
hp -= 10;        // 같은 뜻 (복합 대입: += -= *= /=)
name += "!";     // 문자열은 이어 붙임
```

`++` 는 없습니다. `k += 1;` 또는 `k = k + 1;` 로 씁니다.

## public — 프로젝트 전체가 함께 쓰는 변수

```jb
var public int call best;
run{
    best = 0;          // 선언할 때는 값을 넣을 수 없음 → run 안에서
}
```

다른 파일에서도 같은 선언을 쓰면 같은 변수를 가리킵니다. 형식은 같아야 합니다.

## 문자열 만들기

세 가지 방법이 있습니다.

```jb
print("점수 " + score);          // + 로 잇기
print("Lv." lv "  HP " hp * 2);  // 문자열 앞뒤에 값을 붙여 쓰면 이어짐
print("점수 %score%점");          // %변수% 끼워 넣기
```

- `%리스트[번호]%` · `%행렬[행, 열]%` · `%별칭.변수%` 도 됩니다.
- 글자 `%` 자체는 `%%` 로 씁니다.
- 숫자를 문자열로 바꿀 때는 `"" + n` 입니다.

## 하이퍼링크

따옴표 밖에 `[[주소]]` 를 쓰면 누를 수 있는 링크가 됩니다.

```jb
print("방문: " [[www.example.com]]);
```
