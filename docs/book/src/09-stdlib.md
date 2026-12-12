# 표준 함수

`jawbreaker` 라이브러리의 함수는 별칭 없이도 부를 수 있습니다 (`sin(30)` = `jaw.sin(30)`). 전체 목록은 5 부 레퍼런스에 있습니다. 이 장에서는 자주 쓰는 것을 묶어 봅니다.

## 수학

| 함수 | 설명 |
|---|---|
| `sin(도)` · `cos(도)` · `tan(도)` | 각도는 기본이 **도** |
| `sinRad(x)` … `atan2Rad(y, x)` | 이름 끝 `Rad` = 라디안 |
| `asin` · `acos` · `atan` · `atan2(y, x)` | 결과가 도 |
| `sqrt(x)` · `pow(a, b)` · `ln(x)` · `log10(x)` · `pi()` | |
| `abs(x)` · `min(a, b)` · `max(a, b)` | int 끼리면 int |
| `floor(x)` · `ceil(x)` · `round(x)` | 결과는 int |
| `random(a, b)` | a 이상 b 미만의 무작위 실수 |

`sqrt(-1)` 처럼 계산할 수 없는 값은 실행 오류입니다.

## 문자열

글자 번호는 1 부터이고, 한글과 이모지도 한 글자입니다.

| 함수 | 예 |
|---|---|
| `strLen(s)` | `strLen("가나다")` → 3 |
| `subStr(s, 시작, 개수)` | `subStr("Jawbreaker", 4, 5)` → "break" |
| `findStr(s, t)` · `replaceStr(s, 찾을것, 바꿀것)` | |
| `upperStr` · `lowerStr` · `trimStr` | |
| `toInt(s)` · `toFloat(s)` | `toInt(" 42 ")` → 42 |
| `splitStr(s, 구분자)` · `joinStr(리스트, 구분자)` | `var list call a = splitStr("a,b,c", ",");` |
| `toJson(값)` · `fromJson("…")` | |
| `sha256Str(s)` · `randomToken(n)` | 비밀번호 저장 · 로그인 토큰 |

## 입력

```jb
if [jaw.isKeyInput("right")]{ obj.p.Xpos = obj.p.Xpos + 4; }
```

- 키 이름: `"a"`~`"z"` · `"0"`~`"9"` · `"space"` `"enter"` `"esc"` `"tab"` `"backspace"` `"up"` `"down"` `"left"` `"right"` `"shift"` `"ctrl"` `"alt"`
- 한글 입력 상태여도 자판 위치로 알아봅니다.
- 글자 입력: `jaw.textInput(1);` 로 켜고 `jaw.inputText` · `jaw.inputDone` 으로 읽습니다.

## 시각과 속도

| 값 · 명령 | 설명 |
|---|---|
| `jaw.nowYear` … `jaw.nowMilli` | 지금 날짜와 시각 |
| `jaw.nowTime` | 1970 년부터의 초 (실수 · 시간 재기에) |
| `jaw.setFps(n)` | 초당 프레임 (기본 60) |

## JSON 파일

```jb
jaw.setJson("save", [3, "Lee", [10, 20]]);
jaw.genJson("save/s.json", "save");

var compound call sav;
if [jaw.fileExists("save/s.json")]{
    jaw.loadJson("save/s.json", "sav");
    print(sav[2]);
}
```

## 실행해 보기

@@RUN stdlib@@

> **주의** `joinStr` 에 `["a", 1]` 처럼 대괄호 값을 **바로** 넘기면 행렬로 읽혀 「행렬에는 숫자(float)만 넣을 수 있습니다」 오류가 납니다. 위 예처럼 리스트 변수에 먼저 담아 넘기십시오.

> **팁** `random(a, b)` 는 실행할 때마다 값이 다릅니다. 같은 결과를 다시 보고 싶은 시험에서는 고정된 값으로 바꿔 놓고 확인한 뒤 되돌리면 편합니다.

## 클립보드

`jaw.copyText("글자");` 로 넣고, `jaw.pasteText() as ("s");` 로 꺼냅니다.
