# NeuronPlus — 주어 · 동사 · 목적어 뽑기 (`nup.subject` · `verb` · `object` · 0.11.1 설계)

상태: **1 단계 (영어 · 값으로 묻기) 구현됨 — `runtime/src/text/role.c`.** 2 ~ 4 단계는 설계만. 4 절의 수치는 파이썬 시제품으로 잰 값이고, 엔진은 그 시제품과 같은 답을 냄 (8 절).

## 1. 무엇을 하나

문장을 받아 **절마다** 누가 (주어) · 무엇을 했나 (동사) · 무엇에 (목적어) 를 돌려줌. 뜻은 보지 않고 낱말의 자리만 봄.

| 넣은 문장 | 주어 | 동사 | 목적어 | 그 밖 |
|---|---|---|---|---|
| The chef burned the steak in the kitchen. | chef | burned | steak | in → kitchen |
| Open the red door! | (you) | Open | door | 명령 |
| Don't open the chest. | (you) | open | chest | 명령 · 부정 |
| Did the waiter bring the wine? | waiter | bring | wine | 물음 |
| The steak was burned by the chef. | steak | burned | | 수동 · 한 이 = chef |
| The waiter brought us a bottle of wine. | waiter | brought | bottle | 받는 이 = us |
| She picked up the phone and called the manager. | She / She | picked up / called | phone / manager | 절 둘 · 주어 이어받음 |
| We want to eat pizza. | We | want | | 딸린 동사 eat → pizza |
| Give the old key to the guard. | (you) | Give | key | 명령 · to → guard |
| Dario Amodei went to the Assembly. | Amodei | went | | to → Assembly |

(모두 시제품이 실제로 낸 결과)

**배우지 않아도 됨.** 모델 파일도 읽힐 글도 필요 없고, 낱말 표와 규칙만으로 답함 (표는 엔진에 10 KB 쯤으로 어림).

## 2. 명령

```jb
Use jawbreaker call jaw;
Use NeuronPlus call nup;
run{
    var string call s;  var string call v;  var string call o;
    jaw.readLine("> ") as ("s");                 // open the red door
    v = nup.part(s, "base");                     // open   (동사의 바탕꼴)
    o = nup.object(s);                           // door
    if [nup.part(s, "type") == "command" and v == "open" and o == "door"]{
        if [nup.part(s, "neg") == "1"]{ print("열지 않습니다."); } else { print("문이 열렸습니다."); }
    }
}
```

| 명령 (모두 값) | 돌려주는 것 |
|---|---|
| `nup.subject(글)` · `nup.verb(글)` · `nup.object(글)` | 첫 절의 주어 · 동사 · 목적어 (덩이의 머리 낱말 · 쓰인 그대로 · 없으면 `""`). 명령문의 주어는 `"(you)"` |
| `nup.subject(글, 2)` … | 둘째 절 (and · but · because · 쉼표로 이어진 것) |
| `nup.clauseCount(글)` | 절의 수 (동사가 없으면 0) |
| `nup.part(글, "이름")` · `nup.part(글, "이름", 절)` | 아래 표의 것 |
| `nup.addVerbs("zap, teleport");` · `nup.addAdjectives("cursed");` | 표에 없는 낱말을 더함 (꼴 zapped · zapping 은 규칙으로 만듦) |

`part` 의 이름:

| 이름 | 뜻 | 보기 |
|---|---|---|
| `"base"` | 동사의 바탕꼴 | burned → `burn` · went → `go` |
| `"type"` | `statement` · `question` · `command` · `exists` (there is) | |
| `"neg"` · `"passive"` | `"1"` 이나 `"0"` | don't · never · was burned |
| `"doer"` · `"target"` | **실제로 한 이 · 당한 것** — 수동이면 뒤집어 줌 | The steak was burned by the chef → `chef` · `steak` |
| `"to"` | 받는 이 (brought **us** wine · give the key **to the guard**) | |
| `"is"` | 보어 (The food was **great** · She is a **doctor**) | |
| `"verb2"` · `"object2"` | 딸린 동사와 그 목적어 (want to **eat pizza** · love **cooking pasta**) | |
| `"aux"` | 조동사들 | `will` · `have` · `did` |
| `"in"` · `"with"` · `"on"` … | 그 전치사 뒤 덩이의 머리 | in the kitchen → `kitchen` |
| `"subjectAll"` · `"objectAll"` | 덩이 통째 | `the red door` |
| `"says"` | 목적어가 절이면 `"1"` (I think **the soup was cold** → 다음 절이 그 내용) | |

문서에 적기 (1 · 2 단계 `mark` 와 같은 꼴 · 구현 2 단계):

```jb
nup.split("t", "The chef burned the steak.");
nup.mark("t", "role");           // 어절 소켓에 r · c 칸
```
```
{ {w:The} {w:chef/r:s/c:1} {w:burned/b:burn/r:v/c:1} {w:the} {w:steak/e:./r:o/c:1} }
```

| 칸 | 뜻 |
|---|---|
| `r` | 구실 — `s` 주어 · `v` 동사 · `o` 목적어 · `i` 받는 이 · `c` 보어 · `x` 딸린 동사 · `a` 조동사 · `n` 부정 · `p` 전치사 덩이의 머리. 머리 낱말에만 |
| `c` | 절 번호 (`r` 이 있는 어절에만) |
| `ty` · `vo` | 동사 어절에: 문장 종류 (`q` · `cmd` · `ex`) · 수동 (`p`). 평서 · 능동이면 적지 않음 |

`nup.place("t/1/1", "object", 1)` → `"t/1/1/5"` (그 어절의 자리 · 없으면 `""`) — `nup.kind` 에 그대로 넘겨 "목적어가 음식인가" 를 물을 수 있음.

## 3. 원리

1. **낱말 쪼개기**: don't → do + n't · chef's → chef + 's ( 's 는 뒤를 보고 "의" 와 is 를 가림).
2. **낱말마다 갈래**: 닫힌 낱말 표 (한정사 · 대명사 · 전치사 · 조동사 · 이음말 250 개쯤) 는 그대로. 열린 낱말은 표 (동사 285 개 → 꼴 1,235 개 · 형용사 109 개) 와 **앞 낱말** 로 정함 — the 뒤면 이름씨, 조동사 · n't · 주격 대명사 뒤면 동사, to 뒤 바탕꼴이면 딸린 동사. 표에 없는 낱말도 자리로 정함 (I **spit** it · can't **guarantee**).
3. **절 나누기**: 마침표 · and / but / because / when / if · "think (that) + 주어 + 동사" · 이음말로 시작한 절 뒤의 쉼표. 앞뒤에 모두 동사가 있을 때만 나눔 (bread and butter 는 안 나눔).
4. **절마다**: 동사 무리 (조동사 + 부정 + 정동사) 를 찾고 → 그 앞의 가장 가까운 이름씨 덩이 (전치사 뒤 것은 빼고) = 주어 → **바로 뒤** 의 이름씨 덩이 = 목적어 (둘이 붙어 있으면 받는 이 + 목적어) → 전치사 뒤 덩이는 따로.
5. **꼴마다 따로**: 주어가 없고 바탕꼴로 시작 → 명령 · 조동사가 주어 앞 → 물음 · be + 과거분사 → 수동 · be / seem 뒤 → 보어 · 관계절 (the steak **that the chef cooked** was cold) 은 건너뜀 · there is X → X 가 주어 · and 뒤에 주어가 없으면 앞 절의 주어.

## 4. 잰 값 (시제품)

맞음 = 절의 주어 · 동사 · 목적어가 **셋 다** 맞음. 답은 내가 정했고, 후기 문장은 내가 읽고 매겼음 (문장의 모든 절이 맞아야 맞음).

| 문장 | 수 | 맞음 |
|---|---|---|
| 직접 적은 문장 — 규칙을 만들며 본 것 | 86 문장 · 94 절 | 94 절 (맞춰 놓은 것이라 뜻 없음) |
| 직접 적은 문장 — **처음 보는 것** (10 갈래) | 58 문장 · 64 절 | **58 절 (91 %)** · 주어 62 · 동사 61 · 목적어 62 |
| 실제 가게 후기의 문장 (4 ~ 12 낱말 · 아무렇게나 60 개) — 처음 | 60 | 33 (55 %) |
| 같은 60 개 — 규칙을 고친 뒤 (맞춰 놓은 것) | 60 | 50 (83 %) |
| **새로 뽑은 후기 문장 60 개** | 60 | **42 (70 %)** |

새 60 개에서 틀린 18 개:

| 까닭 | 수 | 보기 |
|---|---|---|
| 쉼표만으로 · 이음말 없이 이어진 절 | 6 | My compressor was fine, it was a fan motor! (둘째 절을 놓침) |
| 토막글 · 문법이 틀린 글 | 5 | Crazy expensive beer, just like the big leagues. (동사가 없는데 like 를 동사로) |
| 낱말의 갈래를 잘못 봄 | 4 | They went way overboard (overboard 를 목적어로) |
| be 뒤의 형용사를 동사로 | 3 | The place is clean. (clean 이 동사 표에 있음) |

- **읽은 글로 표를 넓혀도 거의 같음.** 후기 4 만 개에서 "to · can't 뒤에 자주 온 낱말" 506 개를 동사로, "very 뒤에 자주 온 낱말" 337 개를 형용사로 더해 봄 → 첫 60 개에서 2 문장이 나아지고 새 60 개에서는 0. 그래서 기본은 표 + 규칙이고, 넓히기는 `addVerbs` 로 직접.
- 속도: 파이썬으로 문장 하나에 0.04 ms.

## 5. 못 하는 것

- **뜻은 모름.** it · they 가 누구인지, "문 열어 줄래?" 가 부탁인지는 모름.
- **말하듯 쓴 글에서 낮음.** 주어를 뺀 글 (Went last week) 은 주어를 `""` 로 주고, 동사 없는 토막글은 절 0 개.
- **뒤에서 꾸미는 말**: the girl next door → 주어를 door 로 봄.
- **12 낱말보다 긴 문장은 재지 않음.** 절이 많을수록 틀릴 곳이 늘어남.
- 영어만. 다른 말은 `""` 를 돌려줌 (오류 아님).

## 6. 다른 기능과

- `nup.kind` : 뽑은 목적어의 종류를 물음 (open the **chest** → 물건).
- `npp.compose(모델, 동사, 주어, 목적어)` 의 거꾸로임 → 사용자의 문장에서 셋을 뽑아 낱말 하나만 바꿔 다시 문장으로 만들 수 있음 (되묻기 · 바꿔 말하기).

## 7. 구현 차례와 합격선

| | 할 일 | 합격선 |
|---|---|---|
| 1 ✔ | 영어 — `subject` · `verb` · `object` · `part` · `clauseCount` · `addVerbs` · `addAdjectives` (`runtime/src/text/role.c`) | 시제품과 같은 답: 처음 보는 직접 적은 64 절에서 58 절 · 새 후기 60 문장에서 42 문장 넘게 · 실행기 = 컴파일 = 웹 |
| 2 | `mark(…, "role")` · `markFile` · `place` | 값으로 물은 것과 칸에 적힌 것이 같음 |
| 3 | 남은 틀림 줄이기: 쉼표로 이어진 절 · be + 형용사 | 다시 뽑은 후기 60 문장에서 75 % |
| 4 | 한국어 — 조사로 가림 (이 / 가 → 주어 · 을 / 를 → 목적어 · 절의 끝 어절 → 서술어 · 조사 떼기는 `base` 의 것) | **재지 않음 · 설계도 이 한 줄뿐** |

재지 않은 것: 12 낱말 넘는 문장 · 후기 말고 다른 글 (뉴스 · 대화) · 한국어.

## 8. 1 단계 구현 결과 (0.11.1)

- **엔진 = 시제품**: 시제품을 엔진의 동사 표 (`write.c` 의 불규칙 동사 160 개 + 규칙 동사 188 개) 에 맞춰 다시 쓴 기준 구현과 엔진의 `nup.part(글, "all", 절)` 을 견줌 — 직접 적은 문장 144 개 · 후기 문장과 통째 후기 25,000 개 · 억지 입력 (아무 낱말이나 섞은 것 · 3,000 글자 낱말 · 조동사 300 개 이음) 29,245 개, 모두 54,424 개 입력 · 82,319 절에서 **한 글자도 다르지 않음**.
- **잰 값은 시제품과 같음**: 처음 보는 직접 적은 64 절에서 58 절 · 새로 뽑은 후기 60 문장에서 42 문장 (합격선의 “42 문장 넘게” 는 아님 — 같은 42 · 줄이는 일은 3 단계).
- **설계에서 바꾼 것** (주어 · 동사 · 목적어 답은 두 표본에서 그대로 · `type` · `neg` · `passive` 만 달라짐):
  - `There are two guards.` · `Here is the menu.` 가 `question` 으로 나오던 것 → `exists` · `Is there a problem?` 의 주어 = problem
  - 동사 앞의 `never` · `not` 도 `neg` (The waiter never brought the bill.)
  - 표에 없는 동사도 be + -ed 면 `passive` (was plated)
  - `Have a seat.` · `Do the dishes.` = `command` (물음표 없고 뒤에 다른 동사가 없을 때) · `Now is the time.` = `statement`
  - `Is he a doctor?` 의 `is` = doctor (주어를 보어로 다시 잡던 것) · `Is the soup cold?` 의 `subjectAll` = the soup (cold 까지 잡던 것)
  - `nup.part(글, "all"[, 절])` 을 더함: `subject=chef|verb=burned|…|in=kitchen` 한 줄 (견주기와 디버그용)
- **확인**: 실행기 = 컴파일한 실행 파일 = 웹 (시험 `tests/fixtures/nup-role.jb` 29 줄) · 메모리 검사 빌드 (ASan · UBSan) 로 위 입력 가운데 41,835 개와 오류 메시지 경로를 돌려 오류 0.
- **속도**: 29,245 개 입력 (절마다 `"all"`) 이 스크립트 읽기까지 1.1 초 — 문장 1 만 개에 0.4 초쯤.
- **알려진 틀림** (그대로 둠): `Is the goblin alive?` → 주어 alive (표에 없는 형용사를 이름씨로 봄 — `nup.addAdjectives("alive")` 로 고쳐짐) · `So did I.` 가 `question` · 4 절의 틀림 네 갈래.
