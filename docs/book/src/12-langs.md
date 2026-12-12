# 다른 언어와 함께

Jaw 는 무거운 계산을 C · C++ 로, 데이터 처리를 Python 으로 맡길 수 있습니다.

## C · C++

```jb
Use c "lib/x.c" call m;
run{
    var int call n = m.add(1, 2);
}
```

```c
// lib/x.c
#include "jdh.h"
JB_EXPORT int add(int a, int b) { return a + b; }
```

- 형식: `int` · `bool` (bit) · `double` (float) · `const char *` (string) · `void`

> **팁** 반복이 아주 많은 계산 (입자 수만 개, 큰 격자) 은 C 함수 하나로 묶어 한 번에 부르면 빠릅니다. 작은 계산을 C 로 여러 번 오가면 부르는 비용이 더 클 수 있습니다.
- jdh 가 실행 · 내보낼 때 함께 컴파일합니다. 컴파일러는 설치 파일에 들어 있습니다.
- C++ 는 `Use cpp "lib/x.cpp" call v;` 입니다.

## Python

```jb
Use python "lib/calc.py" call calc;
run{
    var int call n = calc.add(1, 2);
}
```

```python
# lib/calc.py
def add(a: int, b: int) -> int:
    return a + b
```

- 파일 맨 위 단계의 `def` 가 명령어가 됩니다 (이름이 `_` 로 시작하면 숨김).
- 형식 힌트 `int` · `float` · `str` · `bool` 은 검사하고, `list` · `tuple` · `dict` 는 compound, `bytes` 는 data 와 오갑니다.
- `Use python call py;` 로 `py.exec("코드")` · `py.eval("식")` · `py.set` · `py.get` 을 씁니다.
- Python 쪽에서는 `import jb` 로 프로젝트 파일 읽기 (`jb.read_text`), 로그 (`jb.log`), `.jbl` 함수 부르기 (`jb.call`) 를 씁니다.
- EXE 는 Python 을 함께 넣고, HTML · APK 는 브라우저용 Python (Pyodide) 을 넣습니다. pip 꾸러미는 `lib/site/` 에 둡니다.

> **주의** Python 을 쓰면 내보낸 파일이 커집니다 (설명서 기준 EXE 약 +11 MB · HTML · APK 약 +7 MB). numpy 같은 C 확장 꾸러미는 EXE 에서만 돕니다. Lite (웹 판) 에서는 Python 을 쓸 수 없습니다.

## C\# (지원 중단 예정)

설명서에는 `Use cs "lib/X.cs" call k;` (Windows EXE 전용 · .NET SDK 필요) 가 있으나, C# 지원은 중단될 예정입니다. 새 코드에는 C · C++ · Python 을 권합니다.
