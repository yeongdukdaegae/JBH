/* ===================== UI ===================== */
const BUILTIN_SRC = `// jawbreaker — 기본 내장 라이브러리 (읽기 전용 설명서)
//
// ── 프로젝트 구조 ──────────────────────
//   프로젝트폴더/
//     project.jbs      최상위에 반드시 1개. 이 폴더가 프로젝트임을 표시
//     main.jb          코드 파일 (.jb)
//     lib/             라이브러리 파일(.jbl) · 사용자 라이브러리(.jbx) 모음
//       base.jbl       Lib id base;
//       greet.jbl      Lib id greet parent base;
//
// ── project.jbs 형식 ───────────────────
//   jbs 1              (첫 줄, 필수)
//   name = 이름
//   main = main.jb     ▶ 실행할 기본 파일
//
// ── 코드 파일 (.jb) ────────────────────
//   Use jawbreaker call jaw;     라이브러리 id 를 별칭으로 사용
//   var 형식 call 이름 = 값;     최상위에는 Use, var, func, run 만
//   var public 형식 call 이름;   프로젝트 전체(모든 .jb · .jbl)가 함께 쓰는 변수
//                                · 선언할 때 값은 못 넣음 → run 안에서 이름 = 값;
//                                · 다른 파일에서도 같은 선언을 쓰면 같은 변수 (형식은 같아야 함)
//   var private 형식 call 이름 = 값;   run 안에서만 · obj.id.이름 으로 못 읽음 (귀속된 오브젝트 코드의 숨은 변수)
//                                · 그 run 에서 한 번만 선언 — 반복문 · goTo 로 이 줄이 다시 실행되면 오류
//   run{ ... }                   실행할 코드는 run 안에! 여러 개 쓰면 모두 동시에 실행
//   run call 이름{ ... }         이 run 에 이름 (id) — jaw.breakRun · freezeRun · reviveRun · runState 로 고름 (setCore 와 같이: run call 이름 setCore(n){ … })
//                                · 이름이 없으면 파일 경로 + 몇 번째 run 인지로 만든 고정 id xxxx-xxxx-xxxx-xxxx (실행마다 같음 · jaw.runId())
//                                (최상위 var 는 공유 · wait 로 순서 맞추기 ·
//                                 한 run 에서 terminate/오류가 나면 전부 멈춤)
//
// ── 명령어 (jaw.명령어 / 그냥 명령어 둘 다 가능) ──
//   print(값) / log(값)   디버그 로그에 출력
//   wait(ms)              ms 밀리초 대기
//   isKeyInput("키")      그 키를 누르고 있으면 1, 아니면 0  (bit · 식 안에서)
//   fileExists("경로")    프로젝트에 그 파일이 있으면 1, 없으면 0  (bit · 식 안에서)
//                         · 경로: 프로젝트 기준 (./ ../ 는 이 파일 기준) · 폴더를 쓰면 그 안에 파일이 있을 때 1
//                         · 이번 실행에서 genJson 으로 만든 파일도 · C 실행 파일: 실행한 폴더 기준
//                         · 예: if [jaw.fileExists("save/s.json")]{ jaw.loadJson("save/s.json", "sav"); }
//                         · 글자 "a"~"z" · 숫자 "0"~"9" · "space" "enter" "esc" "tab" "backspace"
//                           "up" "down" "left" "right" "shift" "ctrl" "alt" (대소문자 구분 없음)
//                         · 한글 입력 상태여도 자판 위치로 알아봄 ("a" = ㅁ 자리) · 짧게 눌러도 최소 1 프레임은 1
//                         · 화면(DisPlayer)이 열려 있으면 모든 키 · 화면 없이 실행 중이면
//                           편집기(글 쓰는 칸) 밖에서 누른 키만 (실행 버튼을 누른 뒤 바로 키를 누르면 됨)
//                         · keyClick / keyPush 로 누른 키 · can.bindInput 으로 키에 묶은 버튼도 1
//                         · 예: if [jaw.isKeyInput("right")]{ obj.p.Xpos = obj.p.Xpos + 4; }
//   keyClick("키")        그 키를 톡 누른 것처럼 (1 프레임 동안 isKeyInput 이 1)
//   keyPush("키")         그 키를 누른 채로 둔 것처럼 (keyRlse 할 때까지 1)
//   keyRlse("키")         keyPush · keyClick 으로 누른 키를 뗌 (실제 키는 손을 떼야 0)
//   terminate()           진행 중인 작업 전체 종료 (동시 실행 중인 run 도 모두)
//   terminateThis()       이 run{ } 하나만 끝냄 (함수 안에서 불러도 · 다른 run · 화면은 계속)
//   sendto("경로")        프로젝트 안의 .jb 파일로 넘어감 — 지금 run 은 여기서 끝 (돌아오지 않음)
//                         · 다음 줄은 실행되지 않음 · 같은 파일의 다른 run{ } 은 그대로 · 화면 · 오브젝트 · 소리는 유지
//                         · 서로 계속 넘어가도 됨 (메뉴 → 게임 → 메뉴 …, 횟수 제한 없음)
//                         (프로젝트 최상위 기준, ./ ../ 는 현재 파일 기준, 경로는 따옴표 안의 상수여야 함)
//   setup("경로")         프로젝트 안의 .jb 파일을 같이 실행 (기다리지 않고 바로 다음 줄로)
//                         · 프로그램은 setup 한 파일까지 모두 끝나야 종료
//   deBug("경로") save as ("id");   setup 처럼 같이 실행 — 그 파일에서 오류가 나도 프로그램은 멈추지 않고 그 파일만 끝남
//                         · 오류는 id 에 남음: id.bugOn (났으면 1) · id.bugMsg (오류 글) · id.bugLine (줄) · id.bugFile (파일) · id.running (도는 중이면 1)
//                         · 로그에 ⚠ 디버그 'id' — 파일:줄 · id 는 영문 · 숫자 · _ 이름 · 같은 id 로 다시 하면 앞의 것은 멈춤
//   termDebug("id")       deBug 로 띄운 파일을 멈추고 그 항목을 지움 (그 뒤 id.… 는 0 · "")
//   breakRun("id")        그 id 의 run 을 멈춤 (다음 문장에서 끝 · 다시 돌지 않음)
//   freezeRun("id")       그 id 의 run 을 얼림 (그 자리에서 멈춤 · wait 남은 시간도 멈춤)
//   reviveRun("id")       얼린 run 을 되살림 (얼린 자리부터 이어서 · 멈춘 run 은 되살리지 않음)
//                         · "id" = 일반 코드의 run · "id.오브젝트" = 그 오브젝트에 귀속된 run (Use DisPlayer 가 있는 파일만)
//                         · 같은 id 의 run 이 여럿이면 모두 · 자기를 얼리면 다른 run 이 되살려야 함
//   runState("id")        값: 0 돎 · 1 얼림 · 2 끝남 (끊김 · 끝까지 감)
//   클래스 (실행자) (0.10.4) — 위치 · 형태가 없는 오브젝트 (고스트) · 장면에 매이지 않음 · 부품 run 들의 묶음
//   run belongClass("ai", "hp"){ ... }   이 run 을 클래스의 부품으로 (여러 클래스 가능) · 처음에는 돌지 않음 · run 안 맨 위 jaw.belongToClass("ai"); 도 같음
//   jaw.setClass("ai");                  클래스를 불러옴 — 부품 run 들이 바로 시작 · 이름당 하나 (두 번째는 무시) · 파일 변수는 클래스마다 따로 · 끄기는 run 단위 (jaw.terminateThis · breakRun)
//   jaw.hookClass("ai") to ("enemy");    클래스를 오브젝트에 후킹 — 오브젝트마다 따로 하나 (파일 변수도 따로 · id "&" (또는 "") · obj.Xpos = 그 오브젝트) · 그 오브젝트가 있을 때만 존재 (지우면 멈춤 · 다시 만들면 처음부터)
//   jaw.runClass("ai");                  부품 run 들을 함수 묶음처럼 지금 차례로 한 번씩 (이 run 안에서 · 끝나면 다음 줄)
//   runId()               값: 지금 run 의 id (run call 이름 · 없으면 고정 16진수)
//   throw("메시지")        일부러 오류를 냄 — deBug 로 띄운 파일이면 그 id 에 남고, 아니면 보통 오류처럼 멈춤
//   goTo(줄)              그 줄의 문장으로 넘어가 거기서부터 계속 (줄 번호는 편집기 왼쪽 숫자)
//                         · 지금 블록이나 그 바깥 블록에 있는 문장으로만 (loop 를 빠져나가 앞으로 돌아가기 등)
//                         · 안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감 · 그 줄에서 시작하는 문장이어야 함
//                         · 예: 메뉴를 그리는 줄로 돌아가기 — goTo(42);   · C 변환은 줄 번호가 숫자 상수일 때만
//                         · 위아래 줄을 넣고 빼면 번호가 바뀌니 주의
//   break()               반복문 탈출 — 가장 안쪽 loop 를 빠져나감
//                         (loop 밖의 if 안이면 그 조건문을 빠져나감)
//   return()              반복문 처음으로 — 가장 안쪽 loop 의 조건 검사로 돌아감
//                         (loop 밖의 if 안이면 그 조건문 처음(조건 검사)으로)
//   returnVal(값)            값을 돌려주는 함수에서 그 값을 돌려주고 빠져나감 (아래 라이브러리 참고)
//
// ── 문법 ───────────────────────────────
//   var 형식 call 이름;          형식: int float string bit  (matrix · list 는 아래)
//   형식 이름; · 형식 이름 = 값;      짧게 (var · call 생략) — int a = 5;  float b;  matrix[2, 2] m;  public int hp;  (Type 이름 형식은 var … call 로)
//   이름 = 값;
//   a % b                        나머지 — 7 % 3 → 1 · 소수도 됨 (7.5 % 2 → 1.5) · 0 으로 나누면 실행 오류 · 예: if [tick % 180 == 0]{ }   (3 초마다 · 60 fps)
//   이름 += 값;                  복합 대입 (0.10.0b) — 이름 = 이름 + 값; 과 같음 · -= *= /= 도
//                                리스트 항목 · 행렬 성분 · obj.id.Xpos 도: l[2] += 1; · m[1, 2] *= 2; · obj.p.Xpos += 4;
//                                문자열은 += 로 이어 붙임: s += "!"; · 원래 꼴 (k = k + 1;) 도 그대로
//   이름++; · 이름--;            1 더하기 · 1 빼기 (++이름; · --이름; 도) — int · float 변수 · 리스트 항목 · 행렬 성분 · obj.id.Xpos · 한 문장으로만 (print(i++); 은 안 됨)
//   "문장 %이름% 문장"           %변수명% → 변수 값 (%별칭.변수% 도 가능, %% = % 글자)
//   "Wild %dex[n]% appeared!"   %리스트[번호]% · %행렬[행, 열]% · %c[1][2]% 도 (대괄호 안은 식)
//   "Wild " dex[n] " appeared!" 문자열 바로 앞뒤에 값을 붙여 쓰면 이어 붙임 (= "Wild " + dex[n] + " appeared!")
//                                · 띄어쓰기는 따옴표 안에 · 예: print("Lv." lv "  HP " hp * 2);
//   [[www.example.com]]          하이퍼링크 — 따옴표 밖에 씀 (문자열과 붙여 씀) · 기본은 노란색 · [[주소|#ff0000]] 이면 그 색
//                                print · 글자 오브젝트에서 밑줄 · 누르면 브라우저로 엶 (방식이 없으면 https://)
//                                예: print("방문: " [[www.example.com]]);  dis.setText([0, 0], [[jaw.dev|#4de2b4]], "lnk", 30, false, "#ffffff");
//   if [조건]{ } else if [조건]{ } else{ }
//   loop [조건]{ }               조건이 참인 동안 반복 (while 대신)
//   [조건] and [조건]            대괄호 조건 여러 개를 이어 씀 (if · loop 모두)
//                                and · or · xor (둘 중 하나만) · nand · nor · not [조건] · && · || 도 됨
//                                우선순위 not > and · nand > xor > or · nor  ·  ( ) 로 묶기
//                                예: if [hp > 0] and not [jaw.isKeyInput("esc")] or ([x < 0] xor [y < 0]){ }
//   loop{ }                      무한 반복 (terminate() 로 끝내기)
//   loop for 1000{ }             1000 밀리초 동안 반복 (시작할 때 끝날 시각을 정함 · 반복을 시작하기 전에 시간을 확인)
//   loop [조건] for 3000{ }      조건이 참이고 3000ms 가 안 지났으면 반복
//                                break() · return() 도 그대로 · 안에서 wait · waitF 해도 됨
//   loop [for (10)]{ }           10 번 되풀이 (0.10.0b) — 횟수는 처음에 한 번 읽음 · 소수는 버림 · 0 이하 = 돌지 않음
//                                break() · return() 도 그대로 (return() 도 한 번으로 셈) · 다른 조건과는 잇지 않음 · loop for ms 와 같이 써도 됨
//
// ── 행렬 (matrix) ──────────────────────
//   var matrix[행, 열] call m;          float 만 들어가는 행렬 (번호는 1 부터)
//   var public matrix[1, 4] call coord; public 도 가능
//   m = [1, 1, 4 | 5, 1, 4];            , = 다음 열 · | = 다음 행 (크기가 같아야 함)
//   m[1, 4] = 4;                        성분 하나는 float 변수처럼 읽고 바꿈
//   var float call x = m[2, 1];
//   print(m);  "값 %m%"                 → [1, 1, 4 | 5, 1, 4]
//
// ── 리스트 (list) ──────────────────────
//   var list call myList;            빈 리스트 (항목은 숫자나 문자열 · 섞어도 됨)
//   var list call b = [1, 2, "셋"];     처음 항목을 넣어 만들기
//   myList[a]                        a번째 항목 (번호는 1 부터) — 바꾸기: myList[2] = "x";
//                                       범위 밖 번호에 넣으면 거기까지 늘어남 · 사이의 빈 항목은 0
//                                       (b = [1, 2]; b[5] = 9; → [1, 2, 0, 0, 9] · 읽기는 범위 안만)
//   myList.add(값);                  맨 뒤에 추가
//   myList.insert(번호, 값);         그 자리에 끼워 넣기 (뒤 항목은 한 칸씩 밀림)
//   myList.remove(번호);             그 항목 빼기
//   myList.clear();                  모두 비우기
//   myList.length                    항목 개수 (int)
//   myList.find(값)                  값이 처음 나오는 번호 (없으면 0)
//   print(myList);  "%myList%"    → [1, 2, "셋"]
//   · 항목을 숫자 자리에 쓰면 숫자인지, 문자열 자리에 쓰면 문자열인지 실행할 때 확인
//     (var int call x = b[1] + 1;   var string call s = b[3];)
//   · 항목끼리 + 는 둘 중 문자열이 있으면 이어 붙이고 아니면 더함 · - * / 는 실수 계산
//   · b = a; 는 복사 (b 를 바꿔도 a 는 그대로) · 함수 매개변수로는 못 씀 (public 리스트를 쓰세요)
//
// ── compound ───────────────────────────
//   리스트와 같지만 항목에 무엇이든 넣을 수 있음 — 숫자 · 문자열 · 행렬 · 리스트 · compound
//   var compound call c = [1, "이름", [1, 2 | 3, 4], b];   (b 는 리스트 변수)
//   c.add(m);  c.insert(1, b);  c.remove(2);  c.clear();  c.length  c.find(값)   리스트와 같음
//   c[3][1, 2]                          항목이 행렬이면 그 성분 (바꾸기: c[3][1, 2] = 5;)
//   c[4][2]                             항목이 리스트 · compound 이면 그 항목 (바꾸기: c[4][2] = "x";)
//   var matrix[2, 2] call m2 = c[3];    항목을 꺼낼 때는 쓰는 곳의 형식을 실행할 때 확인
//   var list call l2 = c[4];            (행렬은 크기까지 · 리스트 · compound · 숫자 · 문자열)
//   print(c);                           → [1, "이름", [1, 2 | 3, 4], [1, 2, "셋"]]
//   · 넣을 때 복사 (넣은 뒤 원래 변수를 바꿔도 c 안은 그대로) · == 와 find 는 안쪽까지 비교
//   · 리스트(list)에는 여전히 숫자 · 문자열만 — 행렬 · 리스트를 넣으려면 compound
//   · compound 안의 [ … ] 는 문자열 · 리스트 · 다른 [ … ] 등을 품으면 compound, 숫자만이면 행렬 ([x, y] 위치처럼)
//       var compound call party = [["피카츄", 35, [0, 0]], ["꼬부기", 44, [1, 2]]];   → party[2][1] = "꼬부기" · party[1][3] = [0, 0] (행렬)
//       party.add(["이상해씨", 45, [3, 3]]);   party[1] = ["라이츄", 60, [0, 0]];   party[1][2] = party[1][2] - 10;
//       var compound call bag = [];         [] = 빈 리스트 · compound
//
// ── 사용자 정의 타입 (Type · 0.10.1) ──
//   Type Vec{ var float call x; var float call y; }          필드는 var 형식 call 이름; (기본값: = 값)
//   Type Monster{
//       var string call name = "slime";   var int call hp = 30;
//       var Vec call pos = Vec(1.5, 2);   var list call tags = ["a"];   var compound call bag = [];
//   }
//   var Monster call m;                 필드마다 기본값 (적지 않으면 0 / "" / [] / 0 행렬 / 그 타입의 기본값)
//   var Monster call o = Monster("orc", 80);   필드 차례대로 · 덜 주면 나머지는 기본값 · Monster() = 모두 기본값
//   o.hp = o.hp - 5;   o.pos.x = 10;   o.tags[2] = "boss";   print("%o.name%");
//   · 타입 이름은 프로젝트 전체에서 하나 · 어느 .jb · .jbl 에서 만들어도 모든 파일에서 씀 (대문자로 시작 권장)
//   · 필드 이름 · 형식은 실행 전에 검사 (o.hpp · o.hp = "x" 는 빨간 줄) · 필드 기본값에는 숫자 · 글자 · [ ] · 계산 · 다른 타입 만들기만
//   · 값처럼 복사 — var Monster call b = o; 뒤 b 를 바꿔도 o 는 그대로 · 함수에 넘기고 받을 때도 복사
//       func Monster hurt(Monster m, int d){ m.hp = m.hp - d; returnVal(m); }      o = hurt(o, 15);
//   · ==  != 는 모든 필드가 같은지 · print · "" + o → Monster{name: "orc", hp: 80, …}
//   · 리스트(list)에는 못 넣음 → compound 에 넣음 (var compound call ms = [m, o];)
//       꺼낼 때는 타입 변수에 받음: var Monster call b = ms[2];   (ms[2].name 처럼 바로는 안 됨 — 실행해야 타입을 앎)
//   · JSON: toJson(o) → {"name":"orc","hp":80,…} · Monster(fromJson("…")) 처럼 compound 를 넣으면 필드 이름으로 채움 (없는 필드는 기본값)
//   · data · Store (db.set / db.get) · 네트워크로 보낼 때도 필드 이름이 붙은 JSON 으로 오감
//   · 자기 자신을 필드로 가질 수 없음 (Type Node{ var Node call next; } 는 오류) — 여러 개는 compound 필드에
//
// ── 함수 값 (func 형식 · 0.10.1) ──
//   func float dbl(float x){ returnVal(x * 2); }
//   var func(float) float call f = dbl;      함수 형식 = func(매개변수 형식, …) 돌려주는 형식 (이름 없이 형식만)
//   f(3);   var float call y = f(3) * 2;     변수로 부르기 — 문장 · 식 (식 안에서는 보통 함수처럼 기다리는 명령을 못 씀)
//   var func(string) call h = noop;         값을 돌려주지 않으면 돌려주는 형식을 비움 (식 안에서는 못 부름)
//   func float twice(func(float) float g, float x){ returnVal(g(g(x))); }       twice(dbl, 3) → 12
//   func func(float) float pick(bit big){ if [big]{ returnVal(sq); } returnVal(dbl); }    함수를 돌려주는 함수
//   · 넣을 수 있는 것: 이름 있는 func (이 파일 · jaw.extends 부모 · 라이브러리 함수 fx.half) · 메서드 값 (오브젝트id.함수) · 익명 함수 — 바깥 변수를 붙잡는 클로저도 됨 (아래 익명 함수)
//   · 매개변수 · 돌려주는 형식이 정확히 같아야 넣음 (실행 전 검사) · 선언할 때 꼭 함수를 넣음 (빈 함수 값 없음)
//   · .jb 의 함수는 값을 만든 자리의 파일 (오브젝트) 변수 위에서 · 라이브러리 함수는 그 라이브러리 변수 위에서 돎 (직접 부른 것과 같음)
//   · 타입 필드로: Type Button{ var func(string) call onClick = noop; }   (기본값 함수 이름이 꼭 필요)
//       부를 때는 먼저 변수에 받음: var func(string) call h = b.onClick; h("a");   (b.onClick("a") 처럼 바로는 안 됨)
//   · ==  != 는 같은 함수인지 · print · "" + f → <func dbl(float) float>
//   · 데이터가 아니라 코드를 가리키는 값 — 리스트 · compound · data · toJson · Store · 네트워크 · as 로는 못 보냄 (함수 필드가 있는 타입도)
//   · public 변수로는 못 씀 · 함수와 이름이 같은 함수 형식 변수는 안 됨 (f(…) 가 무엇을 부르는지 헷갈려서)
//   · 메서드 값: var func(int) call heal = hero.heal;   heal(5); = hero.heal(5);  (부를 때 그 오브젝트의 파일 · 변수 위에서 · 오브젝트가 없어졌으면 실행 오류)
//   · 익명 함수: func(형식 이름, …) 돌려주는형식 { … }   값이 필요한 자리 어디든 — 넘기기 · 변수 · 타입 필드는 이름 있는 함수만
//       var func(float) float call tri = func(float x) float { returnVal(x * 3); };     apply(func(float x) float { returnVal(x + 1); }, 2)
//       바깥 (run · 함수) 의 변수를 쓰면 붙잡음 (클로저) — 만드는 순간의 값을 복사 (뒤에 바깥을 바꿔도 그대로 · 반복문 안에서 만들어도 각자 그때 값)
//       값으로 붙잡은 변수는 읽기만 — 바꾸려면 ref(이름, …) 로 붙잡음: 바깥과 같은 칸을 함께 씀 (바꾸면 바깥도 바뀜 · 바깥 함수가 끝나도 남음)
//       var int call count = 0;   var func() int call next = func() int ref(count) { count = count + 1; returnVal(count); };
//       · 파일 변수 (맨 위 var) 는 원래 함께 씀 (ref 필요 없음) · 매개변수 · string 매개변수는 ref 못 함 · print → <func(float) float>
//   · 서버 라우트에 바로: zer.handle("srv", "GET /api/score", score);  — Zerver 설명서
//
// ── data (바이트 그대로) ───────────────
//   var data call d = 값;          무엇이든 넣을 수 있고 무엇에든 넣을 수 있는 "데이터" (바이트 묶음)
//                                · 숫자 → 8바이트 실수 · 문자열 → UTF-8 · 행렬 · 리스트 · compound → JSON 글자
//   var int call n = d;            꺼낼 때는 받는 형식으로 억지로 읽음 — 안 맞으면 건너뜀
//                                · 숫자는 8바이트일 때만 · 문자열은 올바른 UTF-8 일 때만 · 리스트 · 행렬 · compound 는 JSON [ ] 일 때만
//                                · 건너뛰면: 대입은 원래 값 그대로 · 선언 · 매개변수는 기본값
//   print(d);   "" + d             16진수로 보임 (64바이트가 넘으면 앞 32바이트 … (크기 B))
//                                · 계산 (+ - == …) 은 안 됨 · 리스트 · compound 에 넣을 수 없음 (다른 형식으로 옮겨서)
//   data.d.getPart(시작, 끝)       그 구간의 바이트 (data · 식 안에서) — 번호는 0 부터 · 끝은 빠짐 (getPart(0, 4) = 앞 4바이트)
//                                · 범위 밖은 잘라 냄 · 끝 < 시작 이면 빈 data
//   data.d.setPart(시작, 끝, 값);  그 구간을 값의 바이트로 바꿈 (길이가 달라도 됨 · 시작 = 끝 이면 끼워 넣기)
//                                · 카메라 · 마이크에 연결된 data 는 먼저 연결을 풂 (그 순간의 바이트를 고침)
//   jaw.copyFileData("경로") as ("변수"); 프로젝트 파일의 바이트를 data 변수에 넣음 (이번 실행에서 쓴 파일도)
//   jaw.overWriteFile(값, "경로"); 값의 바이트로 파일을 덮어씀 · 쓰는 곳은 genJson 과 같음
//   jaw.openExFile("png|jpg") as ("변수"); 고르는 창으로 바깥 파일을 열어 data · string 변수에 넣음 · 확장자와 내용 종류 검사 (경로로 열기는 EXE 만)
//   jaw.saveExFile(값, "png|jpg"); 저장 창으로 새 파일에 씀 (저장 창이 없는 브라우저는 내려받기) · jaw.updateExFile(값); 연 파일에 다시 씀 · jaw.exFile 지금 연 파일 이름
//                                · 코드 (.jb · .jbl) · project.jbs · 라이브러리 (.jbx) 에는 못 씀
//
// ── 수학 함수 (식 안에서 · jaw.sin(30) 도 가능) ──
//   sin(도) cos(도) tan(도)            각도는 기본 '도'   sin(30) → 0.5
//   sinRad(x) cosRad(x) tanRad(x)      이름 끝 Rad = 라디안   sinRad(pi() / 2) → 1
//   asin acos atan atan2(y, x)         결과가 도  (asinRad … atan2Rad 는 라디안)
//   sqrt(x) pow(a, b) ln(x) log10(x)   pi()
//   abs(x) min(a, b) max(a, b)         int 끼리면 int
//   floor(x) ceil(x) round(x)          → int
//   digits(x)                          → int · 정수 부분의 자릿수 (12345 → 5 · -987.6 → 3 · 0 → 1)
//   random(a, b)                       a 이상 b 미만의 무작위 실수
//   계산할 수 없는 값(sqrt(-1), asin(2) …)은 실행 오류
//   행렬끼리 + - 같은 계산은 아직 없음 (성분끼리는 가능)
//
// ── 문자열 함수 (식 안에서 · jaw.strLen(s) 도 가능) ──
//   글자 번호는 1 부터 · 한글 · 이모지도 한 글자
//   strLen(s)                       글자 수 → int                strLen("가나다") → 3
//   subStr(s, 시작, 개수)            시작 번째 글자부터 개수만큼   subStr("Jawbreaker", 4, 5) → "break"
//   charAt(s, n)                    n 번째 글자 (없으면 "")
//   findStr(s, t)                   t 가 처음 나오는 글자 번호 → int (없으면 0)
//   replaceStr(s, 찾을것, 바꿀것)     모두 바꿈
//   upperStr(s) · lowerStr(s)       영문 대문자 · 소문자로
//   trimStr(s)                      앞뒤 공백 · 줄바꿈 제거
//   startsWith(s, t) · endsWith(s, t)   t 로 시작 · 끝나면 1 (bit)
//   toInt(s) · toFloat(s)           문자열 → 숫자 (숫자가 아니면 0)   toInt(" 42 ") → 42
//   splitStr(s, 구분자)              list 로 나눔 — 리스트 변수에 바로 넣을 때만
//                                   var list call a = splitStr("a,b,c", ",");   (구분자 "" = 한 글자씩)
//   joinStr(리스트, 구분자)           항목을 이어 붙인 글자   joinStr(["a", 1], "|") → "a|1"
//   toJson(값) · fromJson("…")        값 → JSON 글자 · JSON 글자 → compound ({ } → [["이름", 값], …] — c["이름"] 으로 꺼냄 · 틀리면 그 줄 오류)
//   urlEncode(s) · urlDecode(s)       주소에 넣을 글자 (%XX) · 되돌림 (+ → 빈칸)
//   base64(s) · fromBase64(s)         UTF-8 → base64 · 되돌림 (틀리면 "")
//   sha256Str(s)                      SHA-256 (16진수 64글자 · 비밀번호는 그대로 두지 말고 이것과 randomToken 을 섞어 저장)
//   randomToken(n)                    안전한 난수로 만든 16진수 n 글자 (1 ~ 1024 · 로그인 토큰 등)
//   숫자 → 문자열은 "" + 값   (예: "점수: " + score)
//
// ── 지금 시각 (식 안에서 · 값 · 이 컴퓨터의 시간대) ──
//   jaw.nowYear · jaw.nowMonth · jaw.nowDate   연 · 월 (1 ~ 12) · 일 (1 ~ 31) → int
//   jaw.nowDay                      요일 → int (0 일 · 1 월 · 2 화 · 3 수 · 4 목 · 5 금 · 6 토)
//   jaw.nowHour · jaw.nowMinute · jaw.nowSecond · jaw.nowMilli   시 (0 ~ 23) · 분 · 초 · 밀리초 (0 ~ 999) → int
//   jaw.nowTime                     1970-01-01 UTC 부터의 초 → float (소수 = 밀리초 · 시간 재기에)
//   jaw.setFps(n);                초당 프레임 (1 ~ 1000 · 기본 60) — 그리기 · oje.waitF / 프레임 기다리기 · 누름 판정이 모두 이 빠르기 · 모니터 주사율 (예: 165 Hz) 보다 높이면 주사율까지 · 움직임은 jaw.now 로 시간에 맞추면 빠르기와 상관없이 같음
//   jaw.maxCore                    지금 쓰는 코어 수 → int (jaw.setMaxCore 로 정한 값 · 자동이면 고른 수)
//   jaw.nowUtc                      지금 쓰는 시차 (시간) → float — 처음에는 이 컴퓨터의 시간대 (한국 = 9 · 내보낸 HTML · APK 는 브라우저의 시간대)
//   jaw.timeSetUtc(시간);           그 뒤의 nowYear ~ nowSecond · nowDay 를 UTC+시간 으로 (-14 ~ 14 · 9 = 한국 · 5.5 = 인도 · nowTime · nowMilli 는 그대로)
//                                   · 클라이언트의 jaw.nowUtc 를 서버로 보내 그 사람의 시각으로 찍을 수도 있음
//   읽을 때마다 새로 읽음 · 문자열 안에서도: print("%jaw.nowHour%:%jaw.nowMinute%");
//   jaw.setAlert("글자");          운영체제 알림을 지금 띄움 (Windows 오른쪽 아래 · 휴대폰 위쪽 · 브라우저 알림 · 창이 가려져 있어도 보임 · 게임은 멈추지 않음)
//   jaw.setAlert("글자") for ms;   그 시간 뒤에 알림 — EXE · APK 는 앱을 꺼도 울림 (예: for 3600000 = 한 시간 뒤) · HTML 은 페이지가 열려 있는 동안만
//                                  휴대폰 · 브라우저는 처음 한 번 허락을 물음 · 브라우저가 못 띄우면 화면 위에 잠깐 보임 · 1초에 10개까지 · 앱을 껐을 때 휴대폰은 절전 때문에 몇 분 늦을 수 있음 · 리눅스 · 맥은 로그아웃하면 예약이 사라짐
//   jaw.clearAlert();              예약한 알림을 모두 없앰 (다시 켤 때마다 예약하는 앱은 먼저 불러서 겹치지 않게)
//   jaw.getInputPermit();                  컴퓨터의 마우스 · 키보드를 조작할 허락을 사람에게 물음 (켤 때마다 한 번 · 거절이 기본) · 허락받았는지 = jaw.hasInputPermit (bit)
//   jaw.compClick("ctrl, a, lmb");         쓴 차례대로 눌렀다 뗌 · jaw.compHold("shift"); 누르고 있기 · jaw.compReleaseKey("shift"); 떼기 (프로그램이 끝나면 저절로 모두 뗌)
//   jaw.moveCs([800, 450]) for 500 ease "sin";   커서를 화면 자리 (화소 · 주 화면 왼쪽 위가 0, 0) 로 · for (ms) 동안 이 run 이 기다림 · ease = 이름 ("linear" · "sin" · "sinleft" · "sinright") 이나 번호 0 ~ 6 · 둘 다 빼도 됨 (바로 옮김)
//                                          · EXE (Windows · 리눅스 X11 · 맥) 만 · HTML · APK · Lite 는 안 됨 · 허락 없이 부르면 오류 · 맥은 시스템 설정의 손쉬운 사용 권한도 필요
//   jaw.copyText("글자");          클립보드에 글자를 넣음 (EXE · HTML · APK)
//   jaw.pasteText() as ("s");     클립보드의 글자 → string 변수 (없거나 못 읽으면 "" · HTML 은 브라우저가 허락을 물음 · 10초까지 기다림)
//                                   · 예) Locmitt 의 코드를 복사해 메신저로 보내고, 받은 코드를 붙여넣음
//   jaw.textInput(1);              글자 입력 켜기 (0 = 끄기) — 기기의 입력기 그대로 (한글 등) · 휴대폰 (HTML · APK) 은 화면을 누르면 키보드가 뜸
//   jaw.inputText                  친 글자 → string (조합 중인 글자 포함) · jaw.inputDone → bit (Enter 를 누르면 1)
//   jaw.setInput("");              입력 줄을 바꿈 (보통 "" 로 비움) · inputDone 을 0 으로 — Enter 뒤에는 이것을 부를 때까지 더 받지 않음
//                                   · Ctrl+V 붙여넣기 · Ctrl+C 입력 줄 복사 · 예) if [jaw.inputDone == 1]{ print(jaw.inputText); jaw.setInput(""); }
//   jaw.Lang                       게임을 켠 사람의 언어 → string — ko · en · ja · zh-CN · zh-TW · 그 밖은 앞 부분 (fr · de …) · 예) if [jaw.Lang == "ko"]{ print("안녕"); }
//   예: if [jaw.nowDay == 0 or jaw.nowDay == 6]{ print("주말"); }
//
// ── 네트워크 · 서버 · 웹 API → Zerver.jbl (Use Zerver call zer;)
//
// ── C · C++ 하위 언어 (JawBreaker Dev.) ──
//   Use c "lib/x.c" call m;   ·   Use cpp "lib/x.cpp" call v;
//   C 쪽: #include "jdh.h"  JB_EXPORT int add(int a, int b) { return a + b; }   → var int call n = m.add(1, 2);
//   형식: int · bool (bit) · double (float) · const char * (string) · void — jdh 가 실행 · 내보낼 때 같이 컴파일
//   Use cs "lib/X.cs" call k;   C# 의 [JbExport] public static 메서드 (int · bool · double · string) — EXE 만 · .NET SDK 필요
//
// ── JSON 저장 ──────────────────────────
//   jaw.setJson("id", 값);           값을 id 로 담아 둠 (그때의 복사본) — 숫자 · 문자열 · 행렬 · 리스트 · compound
//                                    [ … ] 를 바로 쓰면 compound:  jaw.setJson("save", [3, "Lee", [10, 20]]);
//                                    · 같은 id 로 다시 쓰면 바뀜
//   jaw.genJson("경로.json", "id");   담아 둔 값을 JSON 파일로 저장   → [3,"Lee",[10,20]]
//                                    · 숫자 → 숫자 · 문자열 → "…" · 리스트 · compound → [ … ]
//                                    · 행렬: 한 줄이면 [x, y], 여러 줄이면 [[…], […]]
//                                    · 경로: 프로젝트 기준 (./ 로 시작하면 이 파일 기준) · 폴더/이름.json 가능 · 있으면 덮어씀
//                                    · 편집기: 프로젝트에 .json 파일이 생김 (탐색기 · 저장해야 남음)
//                                    · C 실행 파일: 실행한 폴더 기준으로 씀 · 내보낸 HTML: 파일을 내려받음
//   jaw.loadJson("경로.json", "변수");  JSON 파일을 읽어 compound 변수에 넣음 (원래 값은 바뀜)
//                                    var compound call sav;   jaw.loadJson("save/s.json", "sav");   print(sav[2]);
//                                    · 변수 이름은 "따옴표" 로 · 그 변수는 compound 여야 함
//                                    · [ ] → compound · 숫자 · 문자열 그대로 · true/false → 1/0 · null → 0
//                                    · 행렬로 저장했던 [x, y] 도 compound 로 읽힘 (sav[3][1] 처럼 꺼냄)
//                                    · 맨 바깥이 [ ] 가 아니면 [값] 으로 · { } (객체)는 읽지 않음 (오류)
//                                    · 이번 실행에서 genJson 으로 쓴 파일도 바로 읽음 · C 실행 파일은 실행한 폴더 기준
//
// ── 라이브러리 (.jbl, lib/ 폴더) ───────
//   Lib id greet parent base;    id 로 구분, parent 는 선택
//   var / func 만 정의 — 부모의 함수·변수를 그대로 물려받음
//   func hello(string who){ ... }
//   다른 파일에서:  Use greet call g;   g.hello("x");
//   func int add(int a, int b){ returnVal(a + b); }
//                                값을 돌려주는 함수 — func 다음에 돌려줄 형식 (int float string bit matrix[행, 열] list compound)
//   다른 파일에서:  var int call s = g.add(1, 2);   print(g.add(3, 4) * 2);
//   · returnVal(값) 없이 끝나면 0 / "" / 빈 리스트 / 0 행렬 · 문장으로 g.add(1, 2); 처럼 불러도 됨 (값은 버림)
//   · 매개변수 · 돌려주는 값에 list · compound · matrix[행, 열] 도 됨 — 넘기고 받을 때 복사 (함수 안에서 바꿔도 넘긴 변수는 그대로)
//       func compound hit(compound mon, int dmg){ mon[2] = mon[2] - dmg; returnVal(mon); }
//       func matrix[1, 2] mid(matrix[1, 2] a, matrix[1, 2] b){ returnVal([(a[1, 1] + b[1, 1]) / 2, (a[1, 2] + b[1, 2]) / 2]); }
//       var compound call p = ["피카츄", 35]; p = g.hit(p, 10);   g.hit(["꼬부기", 44], 3); 처럼 [ … ] 를 바로 넘겨도 됨
//     · 돌려받은 리스트 · compound 는 변수에 넣거나 print · 다른 함수에 넘겨 씀 (g.f()[1] 처럼 바로 꺼내기는 아직 안 됨)
//   · 식 안에서 부른 함수는 기다리지 않고 끝까지 한 번에 실행
//     → 그 안에서는 wait · dis.waitF · moveObj … for · sendto 를 쓸 수 없음
//
// ── 내장 라이브러리 ────────────────────
//   jawbreaker   이 설명서
//   DisPlayer    화면 라이브러리 → DisPlayer.jbl 참고   (Use DisPlayer call dis;)
//   colliders    DisPlayer 하위 · 속도 → colliders.jbl 참고   (Use colliders call col;)
//   Canvas       DisPlayer 하위 · 입력 (클릭 · 마우스) · 장면 → Canvas.jbl 참고   (Use Canvas call can;)
//   Magellan     DisPlayer 하위 · 이미지 · 텍스쳐 · 소리 파일 → Magellan.jbl 참고   (Use Magellan call mag;)
//   soundMaster  Magellan 하위 · 스피커 · 효과음 · 공간 음향 → soundMaster.jbl 참고   (Use soundMaster call sou;)
//   SeongBin     Canvas 하위 · 카메라 → SeongBin.jbl 참고   (Use SeongBin call seo;)`;
const DIS_SRC = `// DisPlayer — 내장 디스플레이 라이브러리 (읽기 전용 설명서)
// .jb 코드로 만든 라이브러리가 아니라 에디터에 들어 있는 라이브러리입니다.
//
// ── 사용 ───────────────────────────────
//   Use DisPlayer call dis;      별칭(dis)은 자유롭게
//
// ── 명령어 ─────────────────────────────
//   dis.setDisplay();            화면을 꽉 채우는 디스플레이를 켬
//                                · 검은 바탕, 가운데 회색 DisPlayer 로고 (색을 바꾸면 사라짐)
//                                · 위쪽 여백 + 오른쪽 위 ✕ (누르면 닫히고 실행도 멈춤)
//                                · 좌표 (0, 0) 은 화면 가운데 (오른쪽 · 위쪽이 +)
//                                · 왼쪽 아래 구석에 작게 [screenX, screenY] (화면 크기) 표시
//   dis.disableScreenScale();    구석의 [screenX, screenY] 표시 끄기
//   dis.enableScreenScale();     다시 켜기 (기본은 켜짐)
//   dis.setResol(720);          해상도 — 화면의 짧은 쪽을 그 단위 수로 (긴 쪽은 화면 비율대로 · 위치 · 크기 · 마우스 · displayX/Y 모두) · 0 = 화면에 맞춤 (기본) · 16 ~ 100000
//   dis.setDisplayColor("#hex"); 디스플레이 색을 헥스코드로 설정 ("#000", "#1e90ff")
//   dis.setVsync(bit); 화면 주사율 맞춤 (vsync) 켜기 · 끄기 (기본 true · false = jaw.setFps 만큼 그림 · HTML 은 브라우저 주사율 그대로) · oje.setVsync 도 같음
//   dis.setFullscreen(bit); 전체 화면 켜기 · 끄기 (테두리 없는 전체 화면 · 처음 false · 실행할 때 --fullscreen 과 같음 · HTML 은 키 · 누르기 직후에만 브라우저가 허락) · oje.setFullscreen 도 같음
//   dis.setFog([x, y] 또는 "오브젝트 id", [dx, dy], 퍼짐 각, "#색", 반지름, 진하기, 뿜는 간격 ms, 수명 ms, "안개 id");   점 안개 — 그 자리에서 안개 덩어리를 계속 뿜음 (굴뚝 연기 · 김 · 드라이아이스 · 새벽 안개)
//     · [dx, dy] = 뿜는 방향 (길이 = 빠르기 단위/초 · [0, 0] = 제자리) · 퍼짐 각 0 ~ 360 도 (360 = 사방) · 반지름 = 덩어리 크기 (자라면서 1.4 배까지) · 진하기 0 ~ 1
//     · 오브젝트 id 를 주면 그 오브젝트를 따라 다님 · 오브젝트 위에 그려짐 (UI 아래) · 같은 안개 id 로 다시 부르면 바뀜
//   dis.setFogTexture("안개 id", "텍스쳐 이름");   덩어리 그림 (mag.setasTexture 로 만든 이름 · "" = 기본 구름 덩어리)
//   dis.setFogRise("안개 id", 세기);   + 위로 뜸 (연기 · 김) · − 아래로 가라앉음 · 0 = 그대로
//   dis.setFogWind([x, y]);   모든 2D 안개를 미는 바람 (단위/초)
//   dis.offFog("안개 id");   그만 뿜음 (이미 나온 덩어리는 수명대로 흩어짐)        dis.clearFog();   2D 안개를 모두 바로 지움
//   dis.setFont("경로.ttf");      글자 오브젝트(dis.setText)의 글꼴을 바꿈 — 모든 글자가 새 글꼴로 (.ttf 만)
//                                · 글꼴은 불러오기 · 끌어다 놓기로 프로젝트에 넣음 (파일 목록에서 누르면 미리보기)
//                                · Magellan 을 쓰면 mag.importFile("fonts/a.ttf") save as ("a"); 로 붙인 이름도 됨: dis.setFont("a");
//                                · 다 읽어야 다음 줄 · 글자 폭도 새 글꼴로 다시 잼
//                                · 이때 가운데 로고가 사라짐
//   dis.setupObject();           이 프로젝트에서 오브젝트 기능을 켬 (오브젝트 명령보다 먼저!)
//   dis.waitF(n);                화면 프레임 n 개만큼 기다림 (보통 60fps → 1 프레임 ≈ 16.7ms)
//                                매 프레임 도는 반복에:  loop{ obj.ball.Xpos = obj.ball.Xpos + 2; dis.waitF(1); }
//                                (보이지 않는 탭에서는 쉬었다가 다시 이어짐 · C 변환에서는 창의 프레임, 약 60fps)
//
// ── 오브젝트 ───────────────────────────
//   []는 행렬 — 위치·크기는 (1, 2) 행렬, 위치는 오브젝트의 가운데
//   dis.setObject([x, y], "id", [가로, 세로], 색);
//                                색: "#ff8800" 또는 114514 처럼 숫자 3·6자리(헥스로 읽음)
//                                같은 id 면 덮어씀 · 처음 그려지면 가운데 로고가 사라짐
//   dis.setObjCyl([x, y], "id", 반지름, 색);
//                                원 오브젝트 — 위치는 원의 가운데 · Scale = [지름, 지름]
//                                (Scale 의 가로·세로를 다르게 바꾸면 타원) · 충돌 판정은 아직 사각형 기준
//   dis.setObjFan([x, y], "id", 반지름, 벌어진 각, 가운데 방향, 색);
//                                부채꼴 오브젝트 — [x, y] = 꼭짓점 (원의 가운데) · 벌어진 각 0 ~ 360 (360 = 원) · 가운데 방향 = 각도 (0 = 오른쪽 · 90 = 위 · 반시계)
//                                Scale = [지름, 지름] · rotateObj 도 꼭짓점을 축으로 돎
//   dis.setFanAngle("id", 각도);   벌어진 각만 바꿈 (준말 setFA) · dis.setFanPivot("id", 각도);   가운데 방향만 바꿈 (준말 setFP · 꼭짓점을 축으로 돎) · 둘 다 for ms 로 천천히 바뀜 — 세 번째 값 = 이징 종류 (moveEase 와 같은 0 ~ 6 · 빼면 고른 빠르기) · 예: dis.setFanAngle("id", 240, 3) for 500;
//   dis.setGraph([x, y], [가로, 세로], "id", [칸 x, 칸 y], [칸 너비 비율], 선 굵기, [강조 x, 강조 y], 선 색, 칸 색, 강조 색);   표 (칸 1 ~ 256개 · 칸 번호는 왼쪽 위부터 1) — 뒤쪽 값은 뺄 수 있음: 값 4개 ([x, y], [가로, 세로], "id", [칸 x, 칸 y]) · 5개 (+ 칸 너비 비율) · 9개 (+ 선 굵기 ~ 강조 색, 비율 없이) · 10개 (전부)
//     칸 너비 비율: [1, 2, 2, 1] = 가운데 두 칸이 두 배 넓음 (가로 칸 수만큼 · 세로 칸은 높이가 같음) · 강조 [x, y] = 한 칸 · [x, 0] = x 번째 열 · [0, y] = y 번째 행 · [0, 0] = 없음 · 기본: 선 2 · 선 #8a8a8a · 칸 #1e1e1e · 강조 #3a7bd5
//   dis.setGraphText("id", [칸 x, 칸 y], "글");   칸 글 ("" = 지움 · 글 색은 칸 색에 맞춰 자동 · 긴 글은 칸에 맞춰 줄어듦) · dis.setGraphGrid("id", [칸 x, 칸 y]);   칸 수 (남는 칸 글은 그대로) · dis.setGraphRatio("id", [비율, …]);   칸 너비 비율 ([] = 같은 너비)
//   dis.setGphCont("id", 행렬, ([시작 칸 x, 칸 y]));   행렬 (또는 줄 목록 [["이름", "점수"], ["가", 30]]) 을 표에 채움 — 칸 수는 그대로 · 행렬 [1, 1] 이 시작 칸에 (빼면 [1, 1] = 왼쪽 위) · 표보다 크면 오류 · 숫자는 print 처럼 글로 · 짧은 줄의 남는 칸은 비움
//   dis.setGraphLine("id", 굵기);   선 굵기 (0 = 선 없음) · dis.setGraphHighlight("id", [x, y]);   강조 칸 · dis.setGraphColor("id", 선 색, 칸 색, 강조 색);   — 표는 사각형 오브젝트라 setObjPos · setObjScale · setObjAlpha · setParent 등도 그대로 씀
//   dis.setObjPlg([x1, y1], [x2, y2], [x3, y3], [x4, y4], "id", 색);
//                                다각형 오브젝트 — 꼭짓점 3개(삼각형) 또는 4개 (꼭짓점은 화면 좌표 · 둘레를 따라 차례로)
//                                · dis.setObjPlg([0, 0], [100, 0], [50, 80], "tri", "#ffffff");   ← 꼭짓점 3개
//                                · 위치 = 꼭짓점을 감싸는 사각형의 가운데 · Scale = 그 사각형 크기 (바꾸면 모양이 그 비율로 늘어남)
//                                · 움직이기 · 돌리기 · 투명도 · 레이어 · 부모 · 자식 · UI 는 다른 오브젝트와 같음
//                                · 마우스 판정 (isMouseTouched · 버튼) 은 다각형 모양대로 · 콜라이더는 따로 (사각형) · 텍스쳐 가능 (mag.setObjTexture · wearTexture — 아래 Magellan 설명서)
//   dis.setObjAlpha("id", 0 ~ 255);
//                                투명도 — 0 = 안 보임 · 255 = 불투명 (기본) · 범위 밖은 0 · 255 로 맞춤
//   dis.setObjColor("id", 색);    색 바꾸기 (obj.id.Color = 색; 과 같음)
//   dis.setObjOverlay("id", 색, 0 ~ 255);
//                                오브젝트 모양 그대로 그 색을 덧씌움 — 0 = 없음 · 255 = 그 색으로 완전히 덮음 (텍스쳐는 불투명한 곳만 · 글자는 글자 모양만)
//                                · 원래 색 · 텍스쳐는 그대로 (오버레이를 0 으로 하면 원래대로) · 오브젝트 투명도가 낮으면 오버레이도 그만큼 옅어짐
//   dis.rotateObj("id", 각도, ms);
//                                지금 각도에서 각도(도)만큼 더 돌림 — 시계 반대 방향 +, 음수 = 시계 방향 · ms 동안 서서히 (0 = 바로)
//                                · 돌고 있는 중에 또 부르면 그 목표에서 더 돎 (90 두 번 = 180) · 시작하면 한 프레임 뒤 다음 줄 · 끝은 기다리지 않음
//                                · 그림 · 원 · 글자 · 텍스쳐 · 마우스 판정(isMouseTouched · 버튼) · 콜라이더 · 트리거가 같이 돎
//                                  (콜라이더 · 트리거는 오브젝트 가운데를 축으로 간격째 돎 · 돌아간 콜라이더끼리도 정확히 부딪힘)
//                                · 같이 움직이는 것도 한 덩어리로 같이 돎 (위치가 피벗을 축으로 돌고, 각도도 같은 만큼 더해짐)
//                                  - 자식(과 그 자식): 부모의 피벗(위치)을 축으로
//                                  - setLink 로 묶인 오브젝트: 묶인 오브젝트들 피벗의 가운데를 축으로 (둘이면 두 피벗의 중점) — 돌린 오브젝트도 그 축을 돎
//                                  - 자식을 돌리면 그 자식(과 그 아래)만 돎 · 부모는 그대로
//                                · "<태그>" 가능
//   dis.setTilemap([x, y], "타일맵");  타일맵 에디터의 .tl 을 깔기 — 맵의 [0, 0] 지점을 [x, y] 에 · 타일 1칸 = tileSize 단위
//                                · [0, 0] 지점 = 타일맵 에디터의 ⌖ 로 정한 칸의 가운데 (정하지 않았으면 맵 가운데)
//                                · "타일맵" = mag.importFile("map.tl") save as ("타일맵") 로 붙인 이름, 또는 .tl 경로
//                                · 텍스쳐는 .tl 안에 들어 있음 · 레이어마다 오브젝트 하나 ("이름.layer0" …, 다른 것보다 아래에)
//                                · 콜라이더 타일은 보이지 않는 벽으로 자동 설치 ("이름.col…") — 같은 파일에 Use colliders 필요
//                                · 오르기 블럭 칸은 막지 않음 · 같은 이름으로 다시 깔면 예전 것은 지움 · 이미지를 다 그리면 다음 줄
//                                · C 변환은 아직 지원하지 않음
//   dis.setRenderLimit(반지름);   메인 카메라 가운데에서 반지름(화면 픽셀) 안의 오브젝트만 그림 — 0 = 제한 없음 (기본)
//                                · 조금이라도 원 안에 걸치면 그림 · 그리기만 줄임 (물리 · 충돌 · 코드는 그대로)
//                                · 카메라 배율이 2 면 세계 좌표로는 반지름 / 2
//   ── for ms: 시간을 들여 바꾸기 ──
//   dis.setObjAlpha("id", 0) for 500;           500ms 동안 서서히 (페이드 아웃)
//   dis.setObjColor("id", "#ff5d8f") for 800;   색이 서서히 바뀜
//   dis.setObjOverlay("id", "#ffffff", 255) for 250;   서서히 하얗게 덮임 (다시 0 으로 for 250 → 원래 색으로)
//   dis.setObjScale("id", [200, 200]) for 300;  크기가 서서히 (글자는 글자 크기)
//   dis.setObjPos("id", [0, 0]) for 400;        moveObj 처럼 움직임 (끝을 기다리지 않음)
//                                · 바뀌기 시작하면 (첫 프레임) 바로 다음 줄 — 그래서 여러 개를 함께 바꿀 수 있음
//                                  (끝날 때까지 기다리려면 jaw.wait(ms) · moveObj 는 이동이 끝나야 다음 줄) · for 0 / 생략 = 바로
//                                · 같은 오브젝트 · 같은 속성을 다시 바꾸면 앞의 것은 그 자리에서 끝 · "<태그>" 면 모두 함께
//   dis.setObjPos("id", [x, y]);            위치 바꾸기
//   dis.setObjScale("id", [가로, 세로]);     크기 바꾸기
//   dis.setText([x, y], "글자 내용", "id", 크기, 테두리, 색);
//                                글자 오브젝트 — 글자 내용을 화면에 씀 (위치는 글자의 가운데)
//                                크기 = 실제 글자 높이 (화면 단위 픽셀 수 · 가장 높은 글자 H·가 윗끝 ~ 가장 낮은 글자 g·y 아랫끝)
//                                       어떤 글꼴이든 크기 32 면 글자가 32 칸 높이 · 테두리 = true/false (글자색과 대비되는 색)
//                                obj.id.Text = "새 글자"; 로 내용만 바꿀 수 있음
//                                · "첫 줄\\n둘째 줄" 처럼 \\n 으로 여러 줄 (가운데 맞춤 · 줄 간격 = 크기 × 1.2 · 폭 = 가장 긴 줄)
//                                Scale 은 [글자 폭, 글자 크기] (자동) · Scale 의 Y 를 바꾸면 폰트 크기
//   dis.setTextNudge("id", "left");
//                                글자 오브젝트의 위치 기준점 — 기본 "center" (위치 = 글자 가운데)
//                                "left" 위치 = 왼쪽 끝 · "right" 오른쪽 끝 · "top" 위 끝 · "bottom" 아래 끝
//                                "top left" 처럼 둘을 합치면 그 모서리 ("topleft" · "left-top" 도 됨)
//                                · 글자가 길어지거나 바뀌어도 기준점은 그대로 (왼쪽 맞춤 · 오른쪽 맞춤 점수판 등)
//                                · 눌림 · 트리거 등 판정도 실제 글자 자리로 · nudgeObj 도 기준점에 맞춰 붙임
//   dis.setObjNudge("id", "left");
//                                오브젝트(사각형 · 원 · 다각형 · 이미지 · 글자)의 위치 기준점(피벗) — 방식은 setTextNudge 와 같음
//                                · "left" 면 위치 = 왼쪽 끝 → setObjScale 로 가로를 줄여도 왼쪽 끝은 그대로 (체력바 등)
//                                · 회전은 지금처럼 가운데 기준 · 콜라이더 · 트리거 위치는 그대로 (위치 + 오프셋)
//   dis.nudgeObj("id", [왼쪽, 위], x간격, y간격);
//                                화면 가장자리에 붙임 — [왼쪽, 위] 는 bit 행렬
//                                [true, true] 왼쪽 위 · [false, true] 오른쪽 위
//                                [true, false] 왼쪽 아래 · [false, false] 오른쪽 아래
//                                간격 = 가장자리에서 띄울 px (dis.setDisplay() 뒤에)
//   dis.moveObj("id") to [x, y] for ms;     ms 동안 [x, y] 로 곧게 이동
//   dis.moveEase("id", [x, y], 종류) for ms;  빠르기 곡선을 골라 [x, y] 로 이동 (끝날 때까지 기다림 · for 를 빼면 1000ms)
//                                종류 0 이징 없음 · 1 ease in-out · 2 ease in · 3 ease out (세제곱) · 4 sin in-out · 5 sin in · 6 sin out
//   dis.moveObj("id") to [x, y] for ms ease ("sinleft");
//                                이동의 빠르기 곡선 — dis.setObjPos(…) for ms ease (…) 도 됨
//                                "linear" 한결같이 (기본) · "sin" 사인 0° ~ 90° (끝에서 느려짐)
//                                "sinright" 0° ~ 45° (거의 한결같이) · "sinleft" 45° ~ 90° (빠르게 나와 끝에서 확 느려짐)
//                                to 에는 [x, y] 나 matrix[1, 2] 변수 (예: to coord)
//                                for 를 빼면 0 (바로 이동) · 이동이 끝나야 다음 줄로
//                                (동시에 움직이려면 run{ } 을 여러 개)
//                                행렬 안의 obj.Xpos · obj.Ypos · obj.Xscale · obj.Yscale
//                                = 그 오브젝트의 지금 값 (예: [obj.Xpos + 10, obj.Ypos])
//   dis.setParent() ("자식") as ("부모");
//                                부모가 움직이면 자식도 같이 움직임 (자식은 따로도 움직일 수 있음)
//                                · ( ) 안은 id 문자열 — 변수 · "a" + n 도 됨 · "" = 자기 자신 (귀속된 파일)
//                                자기 자신이나 자신의 자식을 부모로 하면 오류
//   dis.setLink("id1", "id2");   두 오브젝트를 묶음 — 어느 쪽이 움직여도 다른 쪽이 같은 만큼 같이 움직임
//                                · 부모 · 자식 관계와 상관없음 (부모 · 자식끼리 묶어도 한 번만 움직임)
//                                · 묶인 것끼리 이어짐: setLink("a", "b"); setLink("b", "c"); → a · b · c 가 같이
//                                · dis.setLink("id", ""); = 그 오브젝트를 묶음에서 뺌 · 지우면 자동으로 빠짐
//                                · 위치 · 속도 · 충돌 · moveObj · obj.id.Xpos = … 등 어떤 이동이든 · 크기 · 색은 따로
//                                · "<태그>" 가능 (태그가 붙은 오브젝트마다 묶음) · col.setLink 도 같음
//   dis.escParent("id");         부모 상속 해제 — 이 오브젝트가 부모에게서 떨어짐 (위치 그대로 · 부모가 없으면 아무 일 없음)
//   dis.splitParent("id");       부모의 가정해체 — 이 오브젝트의 자식을 모두 떼어냄 (자식들은 남고 위치 그대로)
//   dis.removeObj("id");         오브젝트 지우기 (자식은 남고 부모 관계만 풀림)
//   dis.disableObj("id");        오브젝트 비활성화 — 안 그리고 · 안 움직이고 · 충돌 · 트리거 · 마우스 판정 없음
//                                (지워지지는 않음 · 값은 읽고 바꿀 수 있음 · 자식도 같이 꺼짐 · 귀속된 코드는 쉼)
//   dis.enableObj("id");         다시 활성화 (멈췄던 속도 · 코드가 이어서 움직임)
//   dis.setTxtContent("id", "내용");  글자 오브젝트(dis.setText 로 만든 것)의 내용을 바꿈 — obj.id.Text = "내용"; 과 같음
//                                · 숫자는 "" + 값 으로 · "<태그>" · "" (자기 자신) 가능 · 글자가 아닌 오브젝트면 오류
//   dis.setObjLayer("id", n);    그리는 순서 (레이어) — 클수록 위에 그림 · 기본 0 · 같으면 먼저 만든 것이 아래
//   dis.ascendObjLayer("id", n); 오브젝트와 그 자식(과 그 아래 자식) 모두의 레이어를 n 만큼 올림 · 음수면 내림
//                                · 각자의 레이어에 더하므로 부모 · 자식 사이의 순서는 그대로 · "<태그>" 가능
//   dis.tagObj("id", "태그");     오브젝트에 태그 붙이기 (여러 개 가능 · 다시 만들어도 유지)
//                                id 란에 "<태그>" 를 쓰면 그 태그가 붙은 오브젝트 모두에 같은 명령
//                                (dis.setObjPos("<enemy>", [obj.Xpos, obj.Ypos - 5]);  dis.removeObj("<bullet>");
//                                 col.setVelocity("<enemy>", [0, -50]);  dis.moveObj("<coin>") to [0, 0] for 300;)
//                                · 행렬 안의 obj.Xpos 등은 오브젝트마다 그 오브젝트의 값
//                                · moveObj 는 모두 함께 움직이고 다 끝나면 다음 줄 · 태그가 붙은 것이 없으면 아무 일 없음
//                                · getVar 처럼 값 하나를 읽는 명령에는 못 씀
//   dis.getVar("id", "이름") as 변수;
//                                이름: coord(= position) · scale · color · text
//                                      · 성분은 "scale[1, 2]" 처럼
//                                받는 변수 형식이 같아야 함:
//                                coord/scale → matrix[1, 2] · 성분 → float · color → string
//   obj.id.Position / obj.id.Scale / obj.id.Color / obj.id.Text
//   obj.id.Xpos / obj.id.Ypos / obj.id.Xscale / obj.id.Yscale   (float 성분)
//                                변수처럼 읽고 바꿈 (var float call x = obj.yaju.Xpos;  obj.yaju.Ypos = 300;)
//                                (obj.yaju.Position = [100, 200];  obj.yaju.Scale[1, 1] = 50;)
//
// ── 파일 귀속 (귀속시킬 파일의 run{ } 바로 안에 씀) ──
//   dis.BelongObj("id");         이 파일 전체를 오브젝트에 귀속 — 그 id 오브젝트가 만들어지는 순간
//                                이 파일의 run{ } 이 그 오브젝트 기준으로 처음부터 실행됨
//                                · 경로를 쓰지 않음: 귀속 선언이 있는 .jb 파일은 누가 부르지 않아도 자동으로 읽힘
//                                · 어느 run{ } 에 써도 파일 전체가 귀속 · 여러 번 쓰면 여러 오브젝트에 귀속
//                                · 아직 귀속되지 않은 채 실행 중이면 (main · sendto 로 실행한 파일) 그 줄에서 바로 귀속
//                                  → 그 뒤로 이 파일의 모든 run{ } 에서 obj.Xpos · "" id · 자식 만들기 등이 그 오브젝트 기준
//                                  (그 오브젝트가 먼저 있어야 함 · 이미 귀속된 실행에서는 아무 일도 하지 않음)
//                                · if · loop 안에는 못 씀 · id 는 비울 수 없음 · 태그 "<…>" 는 안 됨
//                                · main 은 오브젝트가 생길 때 따로 실행되지 않고 그 줄에서만 귀속 (BelongScene 은 main 에 못 씀)
//                                · dis.removeObj 로 지우면 귀속된 코드도 멈춤 (다시 만들면 처음부터)
//                                · 여러 오브젝트에 귀속하면 오브젝트마다 따로 실행 (변수도 따로)
//   귀속된 파일 안에서는:
//     obj.Xpos · obj.Position · obj.Color · obj.Text …   id 없이 = 자기 자신 (obj.Ypos = 10; 도 됨)
//     명령의 id 란을 "" 로 비우면 자기 자신   (dis.setObjPos("", [0, 0]);  col.setVelocity("", [50, 0]);)
//     파일 최상위 var 와 run{ } 바로 안의 var = 그 오브젝트의 변수 (오브젝트마다 따로)
//       → 다른 파일에서 obj.id.변수 로 하나하나 읽고 바꿈 (obj.hero.hp = 50;  obj.enemy2.speed = 3;)
//       (run{ } 안의 var 는 그 줄이 실행된 뒤부터 · loop · if 안의 var 는 안 됨)
//     여기서 새로 만든 오브젝트는 자동으로 그 오브젝트의 자식 (부모를 따라 움직임)
//     부모 오브젝트에 귀속된 파일의 변수(public 아닌 로컬 변수도)는 자식의 귀속 코드에서 이름만으로 읽고 바꿈
//       (부모 → 그 부모 … 가까운 조상부터 찾음 · 내 변수가 같은 이름이면 내 것이 먼저)
//     (setObjPos 같은 명령의 행렬 안에서 obj.Xpos 는 지금 바꾸는 오브젝트의 값)
//   예)  main.jb:    run{ dis.setupObject(); dis.setObject([0, 0], "hero", [40, 40], "#fff"); obj.hero.hp = 80; }
//        player.jb:  var int call hp = 100;
//                    run{ dis.BelongObj("hero"); dis.setObject([obj.Xpos, obj.Ypos + 30], "hpbar", [40, 6], "#f44"); obj.Ypos = 50; }
//
// ── 객체 (메서드 · 상속 · 복제) ──
//   귀속된 파일의 func = 그 오브젝트의 메서드 — 다른 파일에서 오브젝트id.함수(…) 로 부름
//     player.jb:  var int call hp = 100;   func heal(int n){ hp = hp + n; }   func int getHp(){ returnVal(hp); }
//     main.jb:    hero.heal(5);   var int call h = hero.getHp();
//                                · 그 오브젝트의 변수 · obj. (자기 자신) 위에서 실행 · 값을 돌려주는 func 는 식 안에서도
//                                · .jb 의 func 는 그 파일 안에서는 이름만으로 부름 (heal(5);)
//   <태그>.함수(…);               그 태그가 붙은 오브젝트마다 각자의 함수 (다형성) — 예) <enemy>.hit(3);
//                                · 그 함수가 없는 오브젝트 · 꺼진 오브젝트는 건너뜀
//                                · 같은 이름의 함수는 파일마다 매개변수 · 돌려주는 형식이 같아야 함
//   jaw.extends("부모.jb");      run{ } 맨 위 (첫 줄) 에 — 부모 파일의 변수 · 함수 · run{ } 을 물려받음 (파일마다 하나)
//                                · 같은 이름의 func 는 내 것이 이김 · 같은 이름의 var 는 같은 형식으로 다시 쓰면 내 처음 값
//     slime.jb:   var int call hp = 20;   run{ jaw.extends("enemy.jb"); dis.BelongObj("slime"); }
//   dis.cloneObj("원본", "새 id"); 오브젝트 복제 — 모양 · 위치 · 크기 · 색 · 글자 · 태그 · 충돌 · 부모를 복사하고
//                                귀속 코드를 새 오브젝트 기준으로 처음부터 (변수는 처음 값 · 자식 · 움직이는 중인 것은 복사하지 않음)
//                                · 복제한 오브젝트의 변수도 obj.새id.변수 · 메서드도 새id.함수()
//
// ── 변수 (읽기 전용, 별칭에 따라 이름이 바뀜) ──
//   dis.displayX                 디스플레이 가로 크기 (화면 단위)
//   dis.displayY                 디스플레이 세로 크기 (화면 단위, 위쪽 여백 제외)
//                                setDisplay() 전에는 0 · 창 크기가 바뀌면 같이 바뀜
//   dis.idWidthmode              bit — 가로 모드(가로 ≥ 세로)면 1, 세로 모드면 0 (화면을 돌리면 바뀜)
//
// ── 화면 단위 (기기와 상관없이 같은 크기) ──
//   화면 단위: 기본은 화면 크기 그대로 (1 단위 = 화면의 1 픽셀 · 모니터 배율 반영) — dis.setResol(n); 이면 짧은 쪽이 n 단위 (긴 쪽은 화면 비율대로 · 0.9.0 까지는 늘 720)
//   · 위치 · 크기 · 글자 크기 · 속도 · 마우스 (can.MouseX/Y) · displayX/Y · setRenderLimit 모두 이 단위
//   · 예: 세로 폰 390 × 844 px → 720 × 1558 · 가로 1280 × 720 창 → 1280 × 720 · 구석의 [screenX, screenY] 도 이 단위
//   · 짧은 쪽 끝은 항상 ±360 — [0, 300] 은 어느 기기에서나 위쪽 가까이 (세로 모드면 위아래로 더 넓음)
//
// ── 예 ─────────────────────────────────
//   Use DisPlayer call dis;
//   run{
//       dis.setDisplay();
//       dis.setDisplayColor("#101820");
//       print("화면 크기: %dis.displayX% x %dis.displayY%");
//
//       dis.setupObject();
//       dis.setObject([500, 500], "yaju", [200, 200], 114514);
//       var float call w = 0;
//       dis.getVar("yaju", "scale[1, 1]") as w;
//       dis.setObjScale("yaju", [obj.Xscale * 2, obj.Yscale]);
//       obj.yaju.Position[1, 2] = 300;
//       dis.moveObj("yaju") to [obj.Xpos + 200, obj.Ypos] for 1000;
//       dis.setText([0, 0], "SCORE 0", "score", 28, true, "#ffd166");
//       dis.nudgeObj("score", [true, true], 16, 12);   // 왼쪽 위에 붙임
//       obj.score.Text = "SCORE 10";
//   }
//
// · C 변환: DisPlayer · colliders · Canvas · Magellan 을 쓰면 SDL2 로 창(팝업)을 띄워 똑같이 그리고 움직입니다.
//   빌드:  gcc main.c -o main -pthread -lm $(sdl2-config --cflags --libs)   (글자를 쓰면 + -lSDL2_ttf · 이미지를 쓰면 + -lSDL2_image)
//   · 프로그램은 다른 스레드에서 돌고 창은 약 60fps · 창을 닫으면 프로그램도 끝
//   · 창을 열지 않았으면 프로그램이 끝날 때 끝 · 열었으면 창을 닫을 때까지 (속도 · 물리는 계속)
//   · 글자는 한글 글꼴을 자동으로 찾음 (못 찾으면 JB_FONT=글꼴.ttf 로 지정)
//   · 귀속된 파일 (BelongObj · BelongScene) 의 run 은 각자 다른 스레드로 동시에 실행`;

