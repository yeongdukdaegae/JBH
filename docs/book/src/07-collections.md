# 리스트 · compound · 행렬 · data

여러 값을 담는 형식은 네 가지입니다.

| 형식 | 담는 것 | 번호 |
|---|---|---|
| `list` | 숫자 · 문자열 | 1 부터 |
| `compound` | 무엇이든 (행렬 · 리스트 · compound 포함) | 1 부터 |
| `matrix[행, 열]` | 실수 | 1 부터 |
| `data` | 바이트 묶음 | 0 부터 |

## list

```jb
var list call b = [1, 2, "셋"];
b.add(4);            // 맨 뒤에 추가
b.insert(1, 0);      // 1 번 자리에 끼워 넣기
b.remove(2);         // 2 번 항목 빼기
print(b.length);     // 항목 개수
print(b.find("셋")); // 처음 나오는 번호 (없으면 0)
b[2] = "x";
```

- 범위 밖 번호에 넣으면 거기까지 늘어나고 사이는 0 으로 채워집니다.
- `b = a;` 는 복사입니다.
- 리스트에는 숫자와 문자열만 넣을 수 있습니다. 행렬이나 리스트를 넣으려면 `compound` 를 씁니다.

## compound

```jb
var compound call party = [["피카츄", 35, [0, 0]], ["꼬부기", 44, [1, 2]]];
party.add(["이상해씨", 45, [3, 3]]);
print(party[2][1]);                  // "꼬부기"
party[1][2] = party[1][2] - 10;
```

- 리스트와 명령이 같습니다 (`add` · `insert` · `remove` · `clear` · `length` · `find`).
- 꺼낼 때는 쓰는 곳의 형식을 실행할 때 확인합니다: `var matrix[2, 2] call m2 = c[3];`
- `[]` 는 빈 리스트 · compound 입니다.

## matrix

```jb
var matrix[2, 3] call m;
m = [1, 1, 4 | 5, 1, 4];     // , = 다음 열 · | = 다음 행
m[1, 3] = 9;
print(m);                    // [1, 1, 9 | 5, 1, 4]
```

- 위치와 크기도 행렬입니다: 2D `[x, y]`, 3D `[x, y, z]`.
- 행렬끼리의 덧셈 · 곱셈 같은 계산은 아직 없습니다 (성분끼리는 가능). 행렬 연산은 이후 판에서 계획되어 있습니다.

## data

`data` 는 무엇이든 담고 무엇에든 넣을 수 있는 바이트 묶음입니다.

```jb
var data call d = "안녕";          // UTF-8 바이트
print(d);                          // 16진수로 보임
var data call head = data.d.getPart(0, 3);   // 앞 3 바이트 (번호 0 부터 · 끝은 빠짐)
jaw.copyFileData("img/a.png") as ("d");      // 파일 바이트를 읽음
```

- 숫자는 8 바이트 실수, 문자열은 UTF-8, 행렬 · 리스트 · compound 는 JSON 글자로 들어갑니다.
- 꺼낼 때는 받는 형식으로 읽으며, 맞지 않으면 건너뜁니다.
