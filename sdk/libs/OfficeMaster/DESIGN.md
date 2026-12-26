# OfficeMaster — xlsx 가져오기 · 데이터 주고받기 설계

상태: 0.4 의 읽기 일부 구현됨 (openXlsx · closeXlsx · readRange · readList · readNum · readText · usedRange · sheets · source — 13장 결정은 추천안으로) · 나머지 (readTable · 그래프 · 편집) 는 설계 · 대상: OfficeMaster 0.4 ~ 0.6 · 기준 엔진: JDH 0.10.8 (main)

엑셀 파일 (.xlsx) 을 열어서 ① 칸 · 표의 값을 JB 로 가져오고 ② 그 안의 그래프 (차트) 를 게임 화면에 다시 그리고 ③ JB 에서 바꾼 값을 원본 파일에 써 넣는 (차트 · 서식은 그대로) 기능의 설계입니다.

```
Use OfficeMaster call ofm;

ofm.openXlsx("data/sales.xlsx");                            // 원본 열기 (읽기)
var compound call t = ofm.readRange("매출", "A1:D7");        // 칸 → compound [["월", "매출", …], ["1월", 1200, …], …]
dis.setGraph([-300, 0], [500, 360], "tbl", [4, 7]);
dis.setGphCont("tbl", t);                                   // compound 를 그대로 표에
ofm.drawChart(1, [300, 0], [500, 360], "c1");               // 파일 속 첫 번째 그래프를 화면에 다시 그림

ofm.editXlsx();                                             // 원본을 고치는 문서로
ofm.useSheet("매출");
ofm.setNum("B2", 1300);
ofm.save();                                                 // data/sales.xlsx 에 다시 씀 (그래프 · 서식 그대로)
```

---

## 1. 목표와 하지 않는 것

**목표**
- xlsx 의 칸 값 (글자 · 숫자 · 참/거짓 · 날짜 · 수식 결과) 을 JB 의 compound 로 읽기 — 범위 · 엑셀 표 (ListObject) · 이름 붙인 범위
- 그래프 읽기: 종류 · 제목 · 항목 · 계열 (이름 · 값 · 색) 을 compound 로 · 게임 화면에 오브젝트로 다시 그리기
- 표를 화면에 바로 (`dis.setGraph` 로 만들어 채움)
- 주고받기: JB 에서 칸 · 범위를 바꿔 원본 xlsx 에 다시 저장 — 원본의 그래프 · 서식 · 다른 시트 · 매크로 부분은 손대지 않음
- 프로젝트 파일과 PC 의 바깥 파일 (`jaw.openExFile` · `jaw.updateExFile`) 둘 다

**하지 않는 것 (이번 설계 범위 밖)**
- .xls (옛 바이너리) · .xlsb · 암호 걸린 파일 · Strict OOXML — 열 때 알기 쉬운 오류
- 엑셀과 똑같은 그래프 모양 (3D · 그림자 · 그라데이션 · 데이터 레이블 위치 …) — 값과 색이 맞는 평면 그래프까지
- 엑셀 수식 전체 계산 — 작은 계산기만 (6장)
- 피벗 · 조건부 서식 · 슬라이서 · 그림 · 도형 읽기 (편집 · 저장 때는 그대로 남김)
- 다른 프로그램이 열어 둔 파일과 실시간으로 맞추기

---

## 2. 미리 확인한 사실 (이 설계가 기대는 것)

리눅스 EXE (`jdh build exe`) 에서 시험 라이브러리로 확인했습니다.

| 확인한 것 | 결과 | 설계에 주는 뜻 |
|---|---|---|
| 라이브러리 명령 안에서 `jawCall("DisPlayer.setGraph", …)` · `setGphCont` · `setObjFan` · `setObject` | 됨 (오브젝트가 만들어지고 `jdh_obj_exists` 로 보임) | 그래프 · 표를 라이브러리가 직접 그릴 수 있음 — 새 엔진 기능 없이 |
| `jawCall` 에 compound 인자 (`[["월", "매출"], ["1월", 1200]]`) | 됨 · 한글 · 소수 그대로 | 표 채우기를 한 번에 |
| `JDH_FUNCTION` 이 돌려준 compound → `dis.setGphCont` 에 바로 | 됨 | `readRange` 결과를 그대로 표에 |
| 그 compound → `var matrix[2, 3] call m = …` | **안 됨** (`행렬 변수에는 matrix 가 필요합니다`) | 읽기 함수는 compound 만 돌려줌 · 행렬이 필요하면 JB 에서 옮겨 담음 (또는 엔진에 변환 추가 — 11장) |
| 웹 (HTML · APK) 의 `jawCall` | 문장 명령만 됨 (값을 돌려받는 `jawGet` 은 `JB_WASM` 에서 빠짐 · `u04_exec.c` `snipOf`) | 그리기는 문장 명령만 쓰므로 웹에서도 됨 · 엔진에게 값을 물어보는 설계는 피함 |
| `jdh_file_read` (`files.read`) | 이번 실행에서 쓴 파일 먼저, 그다음 프로젝트 파일 (`u02_ext.c`) | 바깥 파일은 `overWriteFile` 로 임시 경로에 쓴 뒤 열면 됨 (9장) |
| `dis.setGraph` 표 | 칸 1 ~ 256 개 | 화면 표는 256 칸까지 — 넘으면 오류 (7장) |
| 선 | `dis.setVector("vid", "a", "b")` + `dis.setLine` | 꺾은선 = 점 오브젝트 + 벡터 |
| 부모 묶기 `dis.setParent() ("자식") as ("부모")` | `as` 문법이라 `jawCall` (`별칭.명령(인자)` 만 만듦) 로 될지 **모름** | 묶이면 좋고, 안 되면 라이브러리가 만든 id 를 기억해 `removeChart` 로 지움 (8.4) |

실제 파일 모양 (openpyxl 로 만든 것 · 그것을 LibreOffice 로 다시 저장한 것을 열어 봄):

- 모든 부분이 deflate 압축 (method 8) — **inflate 가 꼭 필요** (지금 OfficeMaster 는 쓰기만 해서 STORED)
- 네임스페이스 접두사가 다름: openpyxl = 접두사 없음 (`<chartSpace xmlns=…>`), LibreOffice = `c:` · `a:` · `xdr:` → **이름의 접두사를 떼고 비교**
- 글자 칸: openpyxl = `t="inlineStr"`, LibreOffice · 엑셀 = `t="s"` + `sharedStrings.xml`
- 수식 칸: LibreOffice 는 계산한 값 `<v>400</v>` 을 같이 저장, openpyxl · OfficeMaster 는 `<v></v>` (값 없음)
- 그래프: LibreOffice 는 값 사본 (`numCache` · `strCache`) 을 넣고, openpyxl 은 안 넣음 · 글자 항목도 `numRef` 로 적기도 함 (openpyxl)
- 그래프 자리: `oneCellAnchor` (시작 칸 + 크기 EMU) · `twoCellAnchor` (시작 칸 · 끝 칸) 둘 다 나옴
- 시트 참조: `'매출'!$B$2:$B$4` · `매출!B1` 처럼 따옴표 · `$` 가 있기도 없기도

---

## 3. 문서 모델 — 원본 하나 + 만드는 문서 하나

지금 OfficeMaster 는 "만드는 문서" 하나만 있습니다 (`setDocx` · `setXlsx` 가 새로 시작). 엑셀을 읽어 워드 보고서를 만드는 흐름이 흔하므로 **칸 두 개**를 둡니다.

| 칸 | 여는 명령 | 쓰는 명령 |
|---|---|---|
| **원본** (읽기) | `ofm.openXlsx(경로)` | `readRange` · `readNum` · `readTable` · `chartData` · `drawChart` · `drawTable` … |
| **만드는 문서** (쓰기) | `ofm.setDocx` · `ofm.setXlsx` · **`ofm.editXlsx()`** | 지금의 `add…` · `set…` · `save` · `writeTo` |

- 읽기 명령은 늘 원본을, 쓰기 명령은 늘 만드는 문서를 봅니다 — 둘 사이를 오갈 때 바꿔 줄 것이 없음:

  ```
  ofm.openXlsx("data/sales.xlsx");
  var compound call t = ofm.readRange("매출", "A1:D7");
  ofm.setDocx("reports", "summary");     // 원본은 열린 채
  ofm.addTable(t, 1);
  ofm.save();
  ```
- `ofm.editXlsx()` = 원본을 만드는 문서로 삼음 (그 뒤 `ofm.file` = 원본 경로 · `save` 가 덮어씀). 원본 칸은 그대로 열려 있어 읽기 명령은 **바뀐 값**을 읽습니다 (같은 자료를 봄).
- 다른 이름으로 저장: `ofm.saveAs("data/sales-new.xlsx")` (새 명령 · 만드는 문서 모두에 씀).
- `openXlsx` 를 다시 부르면 앞 원본은 닫힘 (편집 중이면 저장하지 않은 바뀜은 버림 — 설명서에 적음).

버린 안: 문서마다 이름을 붙이고 `ofm.useDoc("이름")` 으로 고르는 방식. 여러 원본을 한꺼번에 여는 경우는 드문데, 모든 흐름에 고르기 한 줄이 늘어서 원본 + 만드는 문서 두 칸으로 정함. 나중에 필요하면 `openXlsx` 를 그대로 두고 `useSource("경로")` 를 더하면 됨.

---

## 4. JB API

형식은 jdl.json 그대로. `→` 는 `"returns"` (값을 돌려주는 명령 · 엔진 1.8). `시트` 자리에 `""` = 첫 시트 (엑셀에서 열리던 시트).

### 4.1 열기 · 정보

| 명령 · 값 | 형식 | 설명 |
|---|---|---|
| `openXlsx(경로)` | string | 프로젝트 파일 (`files.read`) 을 원본으로 엶 · 없는 파일 · xlsx 가 아니면 오류 (먼저 `jaw.fileExists` 로 확인) · .xlsm 도 됨 |
| `closeXlsx()` | — | 원본을 닫고 메모리를 돌려줌 |
| 값 `source` | string | 열린 원본 경로 (`""` = 없음) |
| 값 `sheets` | compound | `["매출", "요약"]` |
| `usedRange(시트)` → string | string | 값이 있는 범위 `"A1:D7"` (`""` = 빈 시트) |

### 4.2 칸 · 범위 읽기

| 명령 | 형식 | 설명 |
|---|---|---|
| `readRange(시트, 범위)` → compound | string, string | `[[칸, 칸, …], …]` · 범위 = `"A1:D7"` · `"B2"` · `"A:A"` 처럼 열 전체 (값 있는 데까지) · 칸 형식은 5장 |
| `readList(시트, 범위)` → compound | string, string | 한 줄 · 한 열을 평평한 리스트로 `["1월", "2월", …]` (2차원이면 행 차례로) |
| `readNum(시트, 칸)` → float | string, string | 숫자 (빈 칸 · 글자 = 0 · 참/거짓 = 1/0) |
| `readText(시트, 칸)` → string | string, string | 보이는 글에 가깝게 (숫자는 짧은 꼴 · 날짜는 `2026-12-26` · 참/거짓은 `TRUE` / `FALSE`) |
| 값 `tables` | compound | 엑셀 표 목록 `[["판매표", "매출", "A1:D7"], …]` |
| `readTable(표 이름)` → compound | string | 엑셀 표 (머리 줄 포함) · 표가 커지거나 줄어도 이름으로 그대로 읽음 |
| `readName(이름)` → compound | string | 이름 붙인 범위 (`정의된 이름`) 의 값 |

### 4.3 화면에 그리기

| 명령 | 형식 | 설명 |
|---|---|---|
| `drawTable(시트, 범위, [x, y], [가로, 세로], id, 머리)` | string, string, mat12, mat12, string, bit | `dis.setGraph` 로 표를 만들고 채움 · 열 너비 비율 = 엑셀 열 너비 · 머리 1 = 첫 줄 강조 · 256 칸까지 |
| 값 `charts` | compound | `[[1, "달별 매출", "매출", "bar", "F2:N16"], …]` (번호 · 제목 · 시트 · 종류 · 자리) |
| `chartData(번호)` → compound | int | 그래프의 값 (6장 형식) |
| `drawChart(번호, [x, y], [가로, 세로], id)` | int, mat12, mat12, string | 원본의 그래프를 화면에 다시 그림 (같은 id 로 다시 부르면 지우고 새로) |
| `drawGraph(값, [x, y], [가로, 세로], id)` | compound, mat12, mat12, string | `chartData` 와 같은 꼴의 compound 로 그림 — JB 에서 만든 자료도 같은 그림으로 |
| `removeChart(id)` | string | 그 그래프 · 표가 만든 오브젝트를 모두 지움 |
| `chartHit(오브젝트 id)` → compound | string | 누른 오브젝트가 그래프의 어느 값인지 `[계열 번호, 항목 번호, 값]` (아니면 `[]`) — `can.TouchedObj` 와 같이 |

그리기 명령은 사용자 코드에 `Use DisPlayer` 와 `dis.setupObject();` 가 먼저 있어야 함 (`jawCall` 이 DisPlayer 명령을 부름). 없으면 OfficeMaster 가 그 뜻의 오류를 냄.

### 4.4 고쳐서 돌려주기 (주고받기)

| 명령 | 형식 | 설명 |
|---|---|---|
| `editXlsx()` | — | 원본을 만드는 문서로 (3장) · 그 뒤 `useSheet` · `addSheet` · `setCell` · `setNum` · `setFormula` · `addRow` · `setWidth` · `save` · `writeTo` 를 그대로 씀 |
| `setRange(칸, 값)` | string, compound | 그 칸부터 compound 를 펼쳐 씀 (`readRange` 의 반대) · 새 xlsx 에서도 씀 |
| `clearRange(범위)` | string | 칸 값을 지움 (서식은 남김) |
| `saveAs(경로)` | string | 다른 이름으로 저장 (`ofm.file` 도 바뀜) |

`ofm.row` 는 편집 중에도 같은 뜻 (지금 시트의 마지막 행 + 1) 이라 원본 아래에 줄을 덧붙이는 것이 그대로 됨: `ofm.addRow(["7월", 1500, 990]);`

권한: `files.read` (원본 읽기) 가 늘어남 → `"permissions": ["files.read", "files.write"]`.

---

## 5. 칸 값 → compound 규칙

| 엑셀 칸 | compound 항목 | 비고 |
|---|---|---|
| 숫자 | 숫자 | 날짜 서식이면 글자 `"2026-12-26"` (시각이 있으면 `"2026-12-26 14:30"`) — 아래 |
| 글자 (`s` · `inlineStr` · `str`) | 글자 | 서식 있는 글 (여러 run) 은 이어 붙임 |
| 참/거짓 (`b`) | 1 · 0 | JB 의 bit 과 같음 |
| 오류 (`e`: `#DIV/0!` …) | 글자 `"#DIV/0!"` | |
| 빈 칸 | `""` | 표에 넣으면 빈 칸으로 보이게 · 숫자로 쓰려면 `readNum` |
| 수식 | 저장된 결과 (`<v>`) · 없으면 작은 계산기 (6.5) · 그래도 없으면 `""` | 수식 글 자체는 `readFormula(시트, 칸)` (선택) |
| 병합 칸 | 왼쪽 위 칸에만 값 · 나머지 `""` | `drawTable` 은 병합을 못 그림 (왼쪽 위 칸에 글) |

- **날짜 알아보기**: 칸 스타일의 숫자 서식이 날짜이면 — 내장 번호 14 ~ 22 · 45 ~ 47, 또는 사용자 서식에 따옴표 · `[ ]` 밖의 `y` `m` `d` `h` `s` 가 있으면. 1900 날짜 체계 (엑셀의 1900-02-29 버그 포함) 와 `date1904` 둘 다.
- 숫자는 실수 그대로 (엑셀이 저장한 17자리) — `readText` 만 짧은 꼴.
- compound 는 행 · 열 수가 범위와 같음 (빈 줄도 `["", "", …]`) — `dis.setGphCont` 에 넣었을 때 자리가 밀리지 않게.

---

## 6. 그래프

### 6.1 읽는 길

`workbook.xml` → 시트 → `xl/worksheets/_rels/sheetN.xml.rels` 의 drawing → `xl/drawings/drawingN.xml` 의 앵커마다 `c:chart r:id` → `xl/charts/chartN.xml`. 번호는 시트 차례 · 시트 안에서는 drawing 안 차례 (엑셀의 "차트 1, 2…" 와 같게).

### 6.2 지원 종류

| 엑셀 | `종류` | 세부 |
|---|---|---|
| 세로 · 가로 막대 (`barChart` · `barDir` col/bar) | `"bar"` · `"hbar"` | `grouping`: clustered · stacked · percentStacked |
| 꺾은선 (`lineChart`) · 영역 (`areaChart`) | `"line"` · `"area"` | stacked 도 |
| 원 · 도넛 (`pieChart` · `doughnutChart` · `ofPieChart` 는 원으로) | `"pie"` · `"doughnut"` | 첫 계열만 (엑셀과 같음) |
| 분산 (`scatterChart`) | `"scatter"` | x 값 있음 |
| 섞인 그래프 (막대 + 꺾은선) | 계열마다 `종류` | 한 plotArea 의 여러 묶음을 계열 단위로 펼침 |
| 3D 막대 · 3D 원 | 평면 같은 종류로 | 모양은 평면 |
| 방사형 · 거품 · 주식 · 표면 · 엑셀 2016 새 차트 (`cx:` · 폭포 · 트리맵 …) | `"unsupported"` | `chartData` 는 이름만 · `drawChart` 는 자리에 "지원하지 않는 그래프: 종류" 글 |

### 6.3 `chartData` 형식

```
["bar", "달별 매출", ["1월", "2월", "3월"],
  [["매출", [1200, 1350, 980], "#4472C4", "bar"],
   ["비용", [800, 900, 760],  "#ED7D31", "bar"]],
  ["clustered", 0, 0]]
```

| 자리 | 뜻 |
|---|---|
| 1 | 종류 (6.2) |
| 2 | 제목 (`""` = 없음 · 제목이 칸 참조면 그 칸 값) |
| 3 | 항목 (x 축 이름들) |
| 4 | 계열들: `[이름, 값들, 색, 종류, (분산의 x 값들), (원의 조각 색들)]` — 값이 없는 점은 `""` |
| 5 | 세부: `[grouping, 축 최솟값, 축 최댓값]` (`0, 0` = 자동) |

- **값은 참조한 칸에서 먼저** 읽음 (JB 가 편집한 값이 바로 그래프에 반영) · 칸을 못 읽으면 (다른 파일 참조 등) 사본 (`numCache` · `strCache`) · 둘 다 없으면 `""`.
- 색: 계열의 `spPr` `solidFill` → `srgbClr` 그대로 · `schemeClr` (accent1 ~ 6) 는 `xl/theme/theme1.xml` 에서 풀고 `lumMod` · `lumOff` 를 적용 · 지정이 없으면 Office 기본 차례 (`#4472C4 #ED7D31 #A5A5A5 #FFC000 #5B9BD5 #70AD47`, 7번째부터 어둡게 · 밝게) · 원은 조각마다 (`dPt` 가 있으면 그 색).
- 계열 차례는 `c:order` 대로.

### 6.4 `drawChart` · `drawGraph` 그리기

모두 `jawCall` 로 DisPlayer 오브젝트를 만듭니다 (그리기 층 `draw` 권한이 아니라 오브젝트 — 누르기 · 움직이기 · `can.setUi` · `dis.saveAsSvg` 가 되게).

| 부분 | 오브젝트 | id |
|---|---|---|
| 바탕 | `setObject` (투명 사각형) | `id` |
| 제목 · 축 글 · 범례 글 | `setText` | `id.title` · `id.x1…` · `id.y1…` · `id.lgT1…` |
| 축 · 눈금선 | 얇은 `setObject` | `id.ax` · `id.ay` · `id.g1…` |
| 막대 | `setObject` | `id.b{계열}.{항목}` |
| 꺾은선 | 점 `setObject` (작은 원) + `setVector` + `setLine` | `id.p{계열}.{항목}` · 벡터 `id.l{계열}.{항목}` |
| 영역 | 막대를 아주 얇게 많이 (1차) → 다각형 명령이 있으면 그것 (확인할 것) | `id.a{계열}.{n}` |
| 원 · 도넛 조각 | `setObjFan` (도넛은 가운데에 바탕색 원) | `id.s{항목}` |
| 범례 칸 | 작은 `setObject` | `id.lg{계열}` |

- 크기 · 자리는 사용자가 준 `[x, y]` (가운데) · `[가로, 세로]` 안에 맞춤 (엑셀 앵커 크기는 `charts` 의 `자리` 로만 알려 줌).
- 값 축: 자동이면 "보기 좋은 눈금" (1 · 2 · 5 × 10ⁿ, 4 ~ 6 칸) · 음수면 0 선을 가운데로 · percentStacked 는 0 ~ 100%.
- 글자 크기는 상자 높이에 비례 (최소 10) · 항목 글이 겹치면 건너뛰어 씀.
- 같은 id 로 다시 그리면 앞에 만든 것을 먼저 지움 (라이브러리가 id 별로 만든 오브젝트 수를 기억).
- `chartHit("c1.b2.3")` → `[2, 3, 900]` — id 규칙을 사용자가 외울 필요 없게.
- 애니메이션은 하지 않음 (그려진 오브젝트에 사용자가 `dis.setObjScale … for ms` 를 쓰면 됨) — 설명서에 예 하나.

### 6.5 작은 계산기 (값이 저장되지 않은 수식)

openpyxl · OfficeMaster 로 만든 파일, 그리고 OfficeMaster 로 편집한 칸에 기대는 수식은 결과 값이 없습니다. 읽기 · 그래프가 빈칸이 되지 않게 아주 작은 계산기를 둡니다.

- 지원: 숫자 · 글자 · 참조 (`B2` · `$B$2` · `'매출'!B2`) · 범위 · `+ - * / ^ &` · 비교 · 괄호 · `SUM AVERAGE MIN MAX COUNT COUNTA ROUND ROUNDUP ROUNDDOWN ABS IF AND OR NOT IFERROR`
- 그 밖의 함수 · 다른 파일 참조 · 배열 수식 → `""` (읽기) · 엑셀에서 열면 엑셀이 계산 (`fullCalcOnLoad`)
- 순환 참조는 깊이 64 에서 끊음 (`""`)
- 계산 결과는 메모리에만 (파일에 `<v>` 로 쓰지 않음 — 엑셀과 결과가 다를 수 있는 값을 파일에 남기지 않기 위해)

---

## 7. 표 (`drawTable`)

- `dis.setGraph(pos, size, id, [열 수, 행 수], [열 너비 비율], …)` 후 `dis.setGphCont(id, readRange 결과)` — 2장에서 확인한 길.
- 열 너비 비율 = 엑셀 `<col width>` (없으면 기본 8.43) 의 비율.
- 머리 1 = 첫 행 강조 `[0, 1]`.
- 칸 수가 256 을 넘으면 오류: `"drawTable 은 칸 256 개까지 그립니다 (A1:Z40 = 1040 칸) — 범위를 줄이거나 readRange 로 읽어 나눠 그리세요"`.
- 숫자는 `readText` 와 같은 짧은 꼴 · 날짜는 글자로.

---

## 8. 편집 · 저장 (원본을 그대로 두고 바꾼 곳만)

### 8.1 원리

ZIP 은 항목마다 압축 방식이 따로입니다. 그래서 **바꾸지 않은 부분은 원본의 압축된 바이트를 그대로 복사**하고 (풀었다 다시 누르지 않음 · CRC 도 그대로), 바꾼 부분만 새로 써서 (STORED 로) 넣습니다.

- 그래프 · 그림 · 테마 · 피벗 · `vbaProject.bin` (매크로) · 사용자 정의 XML 은 바이트 하나 안 바뀜.
- 다시 쓰는 것: 바꾼 시트의 `sheetN.xml` · 새 시트 (`workbook.xml` · `workbook.xml.rels` · `[Content_Types].xml` 도) · 열 너비를 바꾼 시트.

### 8.2 시트 XML 고치기

- 시트 XML 을 칸 단위로 읽어 두되 **원문 조각을 보관**: 바꾸지 않은 `<row>` · `<c>` 는 원문을 그대로 다시 씀 (모르는 속성 · 확장 `extLst` 도 남음).
- 바꾼 칸: `<c r="B2" s="원래 스타일">` 로 새로 씀 — **원래 칸의 서식 (s) 은 유지**. 새 칸은 그 열 (`<col style>`) · 그 행 (`<row s customFormat>`) 의 기본 서식.
- 글자는 `inlineStr` 로 씀 (`sharedStrings.xml` 을 건드리지 않음 — 엑셀이 다음 저장 때 알아서 모음).
- 수식을 새로 쓰면 `<v>` 없이 · 원래 수식 칸의 값을 바꾸면 수식이 사라짐 (엑셀과 같음).
- `<dimension ref>` 를 새 범위로.

### 8.3 엑셀이 "복구" 를 묻지 않게

- `xl/calcChain.xml` 이 있으면 빼고 (`[Content_Types].xml` · `workbook.xml.rels` 의 그 줄도) — 바뀐 칸과 어긋난 계산 차례는 엑셀이 파일을 고치겠다고 묻는 대표적인 까닭.
- `workbook.xml` 의 `<calcPr>` 에 `fullCalcOnLoad="1"` — 열 때 다시 계산 (바뀐 값에 기대는 수식 · 그래프가 새 값으로).
- **공유 수식** (`<f t="shared" si="0" ref="D2:D7">`): 공유 묶음의 첫 칸을 바꾸면 나머지 칸이 기준을 잃음 → 1차는 오류 (`"D2 는 D2:D7 이 함께 쓰는 수식의 첫 칸이라 아직 바꿀 수 없습니다"`) · 2차에서 묶음을 칸마다 풀어 씀 (참조 옮기기 = 6.5 계산기의 수식 읽기를 다시 씀).
- 배열 수식 · 데이터 표 범위 안의 칸도 1차는 같은 오류.
- 엑셀 표 (ListObject) 아래에 줄을 덧붙이면 표 범위 (`tableN.xml` 의 `ref` · `autoFilter`) 도 늘림 (2차 · 1차는 표 밖으로 남음을 설명서에).

### 8.4 편집 중 서식 명령

1차: 편집 모드에서 `setBold` · `setFill` … 은 **오류** ("편집 중인 원본의 칸 모양은 아직 못 바꿉니다") — 원본 `styles.xml` 에 글꼴 · 채우기 · 칸 모양을 덧붙이는 일은 2차 (번호를 원본 뒤에 이어 붙이면 됨 · 원본 번호는 안 바뀜).

### 8.5 저장

- `ofm.save()` → `ofm.file` (원본 경로) 에 `jdh_file_write` — EXE 는 `<이름>_data` 쪽에 쓰고, 읽기 (`jdh_file_read`) 도 이번 실행에서 쓴 파일을 먼저 보므로 저장한 뒤 다시 `openXlsx` 하면 새 내용.
- `writeTo(b)` + `jaw.updateExFile(b)` → 바깥 파일에 다시 (9장).

---

## 9. 바깥 파일과 주고받기

새 엔진 기능 없이 됩니다 (2장: `jdh_file_read` 가 이번 실행에서 쓴 파일을 먼저 읽음).

```
jaw.openExFile("xlsx") as ("d");              // 고르는 창 (HTML · APK 도)
jaw.overWriteFile(d, "inbox/in.xlsx");        // 프로젝트 쪽 임시 자리에
ofm.openXlsx("inbox/in.xlsx");
var compound call t = ofm.readRange("", "A1:C20");

ofm.editXlsx();
ofm.setNum("C2", 99);
var data call b = jaw.share(ofm.size);
ofm.writeTo(b);
jaw.updateExFile(b);                          // 고른 그 파일에 다시 씀
```

설명서에는 이 다섯 줄을 "바깥 엑셀 열기 · 다시 저장" 예로 그대로 싣습니다. 엔진에 `data` 인자가 생기면 (11장) `ofm.openXlsxData(d)` 한 줄로 줄어듦.

---

## 10. 내부 구조 (C)

한 파일이 이미 650 줄이므로 나눕니다 (`jdl.json` 의 `"native"` 에 여러 파일).

| 파일 | 하는 일 |
|---|---|
| `native/officemaster.c` | 명령 · 값 (지금 것) · 두 칸 (원본 · 만드는 문서) 관리 |
| `native/om_zip.c` | ZIP 읽기 (가운데 목록 · method 0 / 8 · 데이터 설명자) · 쓰기 (지금의 `zipUp` 을 옮기고 "원본 바이트 그대로 복사" 항목 추가) |
| `native/om_inflate.c` | inflate — `src/jbp.h` 의 inflate (RFC 1951 · puff 방식 · 이미 jdh 에서 씀) 를 옮겨 씀 |
| `native/om_xml.c` | 작은 XML 당겨 읽기 (요소 · 속성 · 글 · 접두사 떼기 · `&amp;` 등 5개 + `&#…;`) · `<!DOCTYPE` 이 있으면 거절 |
| `native/om_book.c` | workbook · rels · sharedStrings · styles (숫자 서식 → 날짜 여부) · 정의된 이름 · 표 |
| `native/om_sheet.c` | 시트 읽기 (칸 색인: 행마다 정렬된 배열 · 원문 조각 위치) · 편집 · 다시 쓰기 |
| `native/om_calc.c` | 작은 계산기 (6.5) |
| `native/om_chart.c` | drawing · chart 읽기 → `chartData` · 그리기 (`jawCall`) |

- **게으르게 읽기**: `openXlsx` 는 ZIP 목록 · workbook · sharedStrings · styles 까지만. 시트 · 그래프는 처음 쓸 때 풀고 읽음.
- **한도** (zip 폭탄 · 아주 큰 파일 막기): 파일 64 MB · 한 부분 풀었을 때 128 MB · 모두 합쳐 256 MB · 항목 4096 개 · 칸 200 만 개 · 넘으면 그 뜻의 오류. zip64 · 암호 (일반 플래그 bit 0) 는 오류.
- **크기**: inflate · XML · 계산기를 더해도 .jbx (지금 약 160 KB · C 소스 포함) 가 두 배를 넘지 않게.
- 경로는 `jdh_file_read` 가 이미 프로젝트 밖 (`..` · 절대 경로) 을 막음.

---

## 11. 엔진 쪽 제안 (선택 · 없어도 위 설계는 됨)

| 제안 | 왜 | 크기 |
|---|---|---|
| E1. `.jbx` 인자 형식 `data` (복사해서 넘김 · C 는 `const void *, int`) | `ofm.openXlsxData(d)` — 바깥 파일을 임시 경로 없이 · 큰 파일에 공유 버퍼 크기 맞추기가 필요 없음 | jdh.c 인자 형식 + 실행기 · 웹의 인자 변환 |
| E2. compound → matrix 대입 (숫자만인 직사각 compound) | `var matrix[6, 3] call m = ofm.readRange(…)` 가 됨 (2장에서 안 됨을 확인) | 실행기 대입 · 검사기 |
| E3. `dis.setParent` 를 `jawCall` 로 부르는 길 (예: `"DisPlayer.setParent"` + `["자식", "부모"]`) | 그래프 전체를 부모 하나로 묶어 움직이기 · `saveAsSvg` · `setUi` | snipOf 에 `as` 꼴 하나 |

E1 · E2 는 OfficeMaster 밖에서도 쓸모가 있으므로 엔진 쪽 결정에 맡깁니다.

---

## 12. 단계

| 단계 | 내용 | 끝났다고 보는 기준 |
|---|---|---|
| **0.4 읽기 · 표** | ZIP 읽기 · inflate · XML · workbook · sharedStrings · styles (날짜) · `openXlsx` `closeXlsx` `sheets` `usedRange` `readRange` `readList` `readNum` `readText` `tables` `readTable` `readName` `drawTable` | 시험 파일 3종 (아래) 의 값이 openpyxl 로 읽은 것과 같음 · 표가 화면에 |
| **0.5 그래프** | drawing · chart 읽기 · 테마 색 · `charts` `chartData` `drawChart` `drawGraph` `removeChart` `chartHit` · 작은 계산기 | 막대 · 꺾은선 · 원 · 섞인 그래프가 값 · 색이 맞게 그려짐 (화면 찍기로 확인) · 값 없는 수식이 계산됨 |
| **0.6 주고받기** | `editXlsx` `setRange` `clearRange` `saveAs` · 원본 바이트 복사 저장 · calcChain · fullCalcOnLoad · 공유 수식 오류 | 편집 후 저장한 파일: openpyxl 로 열림 · 그래프 부분 바이트 동일 · 바꾼 값 반영 · LibreOffice 변환이 경고 없이 됨 |
| 그 뒤 | 편집 중 서식 · 공유 수식 풀기 · 표 범위 늘리기 · `openXlsxData` (E1) · 새 xlsx 에 그래프 만들기 (`addChart`) | |

**시험 파일** (`tests/fixtures/office/` · 작게 · 저장소에 넣음):

1. openpyxl 로 만든 것 — inlineStr · 값 없는 수식 · 캐시 없는 그래프 (막대 · 꺾은선 · 원) · 엑셀 표 · 병합 · 날짜 서식
2. 1 을 LibreOffice 로 다시 저장한 것 — sharedStrings · 캐시 있는 그래프 · `c:` 접두사 · twoCellAnchor
3. OfficeMaster 자신이 만든 것 (`setXlsx`) — 왕복 (만들기 → 읽기)
4. (가능하면) 엑셀에서 저장한 것 — calcChain · 공유 수식 · 테마 색 (`schemeClr`) · 섞인 그래프. 엑셀이 없는 CI 에서는 손으로 한 번 만들어 넣어 둠

**CI** (리눅스 · 지금의 OfficeMaster 단계 옆에): 시험 파일을 읽어 찍은 값을 기대 값과 비교 · 편집 → 저장 → Python `zipfile` 로 그래프 부분 바이트 비교 + openpyxl 로 값 확인 · 그리기는 `objects.read` 로 오브젝트 수 · 자리만 (화면 찍기는 손으로).

---

## 13. 정해 주셔야 할 것

1. **문서 모델** — 원본 + 만드는 문서 두 칸 (3장 · 추천) 으로 갈지, 처음부터 이름 붙인 여러 문서 (`useDoc`) 로 갈지.
2. **빈 칸의 값** — `""` (추천: 표에 빈칸으로 보임) 와 `0` 중.
3. **날짜** — 글자 `"2026-12-26"` (추천) 과 엑셀 일련번호 숫자 (46017) 중. 둘 다 원하면 `readNum` 은 일련번호로.
4. **작은 계산기 (6.5) 를 0.5 에 넣을지** — 빼면 openpyxl · OfficeMaster 로 만든 파일의 수식 칸 · 그래프가 비어 보임.
5. **편집 중 서식 명령** — 1차는 오류 (8.4 · 추천) 로 둘지, 0.6 에 같이 넣을지.
6. **엔진 제안 E1 · E2 · E3** 중 엔진 쪽에서 할 것.

---

## 14. 참고 — 이 브랜치를 main 에 합칠 때

이 브랜치 (`claude/keen-mccarthy-gtsnv8`) 의 `runtime/src/run/u06_builtins.c` · `lite/src/jb.html` 의 바깥 파일 종류 검사 수정 (docx · xlsx 의 내용 = zip) 은 main 에 같은 문제를 다른 방식으로 고친 것 (`xfExpect` · `xfFitExt`) 이 이미 있습니다. 합칠 때 **main 쪽을 남기고** 이 브랜치의 그 부분은 버리면 됩니다 (OfficeMaster 는 어느 쪽이든 `jaw.saveExFile(b, "docx")` 가 됨). 이 설계는 main (0.10.8) 기준입니다.
