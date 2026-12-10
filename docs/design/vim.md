# Vim · Neovim 플러그인 설계 (jaw.vim)

> 설계 단계 문서입니다. "정할 것" 으로 표시한 부분은 아직 결정되지 않았습니다.

## 1. 목표

- Vim · Neovim 에서 Jawbreaker 코드 (`.jb` · `.jbl` · `.jbs`) 를 편하게 쓰게 함: 파일 인식 · 문법 색칠 · 자동완성 · 검사 · 실행.
- 저장소의 기존 자료 (렉서 키워드 · 자동완성 목록 · `jdh check` 출력) 를 그대로 써서, 엔진이 바뀌면 플러그인도 자동으로 따라가게 함.
- 2 단계로 LSP 서버를 두어 Neovim · VS Code · Helix 등 다른 편집기도 함께 지원.

## 2. 단계

| 단계 | 내용 | 대상 |
|---|---|---|
| 1 | 파일 인식 · 색칠 · 들여쓰기 · 주석 · `:make` 검사 · 실행 명령 · 자동완성 (목록 기반) | Vim 8+ · Neovim |
| 2 | `jdh lsp` — 언어 서버 (오류 표시 · 자동완성 · 설명 띄우기 · 정의로 가기) | Neovim · VS Code · Helix · 그 밖의 LSP 편집기 |

## 3. 1 단계 상세

### 3.1 폴더 (저장소 안)

```
editors/vim/
  ftdetect/jaw.vim      .jb · .jbl → filetype=jaw · .jbs → filetype=jawproj
  syntax/jaw.vim        색칠 (생성)
  syntax/jawproj.vim    project.jbs 색칠 (jbs 1 · 이름 = 값)
  ftplugin/jaw.vim      주석 · 들여쓰기 · 자동완성 함수 연결 · 단축키
  indent/jaw.vim        { } 기준 들여쓰기 (빈칸 4 · Dev. 와 같음)
  compiler/jdh.vim      :make = jdh check · 오류 목록 형식
  autoload/jaw.vim      자동완성 · 실행 · 빌드 함수
  data/ac-<언어>.txt     자동완성 목록 (생성 · editor/native/ac-*.txt 복사)
  doc/jaw.txt           :help jaw
```

- 생성기: `tools/genvim.py` — 렉서 · 자동완성 목록에서 `syntax/jaw.vim` 과 `data/` 를 만듦 (손으로 고치지 않음 · CI 에서 최신인지 확인).

### 3.2 색칠 (syntax)

| 갈래 | 원본 | 예 |
|---|---|---|
| 키워드 | `runtime/src/lex.c` 의 `KW` | `Use use Lib call var public if else loop while run func true false as obj cam spk to for` |
| 형식 | `runtime/src/lex.c` 의 `TY` | `int float string bit matrix list compound data` |
| 라이브러리 이름 | `ac-*.txt` 의 `@lib` 줄 | `jawbreaker DisPlayer obJector Terra …` (`Use 이름 call` 의 이름) |
| 내장 함수 | `ac-*.txt` 의 jawbreaker `func` · `builtin` | `print log wait sin sqrt strLen …` |
| 주석 | 렉서 | `// …` · `/* … */` |
| 문자열 | 렉서 | `"…"` · 안의 `%변수%` 는 따로 색 (값 넣기) |
| 하이퍼링크 | 렉서 | `[[주소]]` · `[[주소\|#색]]` |
| 숫자 | 렉서 | `12` · `3.5` |
| 행렬 줄 구분 | 문법 | `[1, 2 \| 3, 4]` 의 `\|` |
| 별칭 호출 | 문법 | `dis.setText` 의 `dis.` (별칭) · `setText` (명령) |

### 3.3 편집 (ftplugin · indent)

- `commentstring=// %s` (gc 같은 주석 플러그인과 호환)
- 들여쓰기: 빈칸 4 · `{` 다음 줄 한 칸 들임 · `}` 로 시작하는 줄 한 칸 내어 씀
- `suffixesadd=.jb,.jbl` · `gf` 로 `setup("경로")` · `sendto("경로")` 의 파일 열기

### 3.4 자동완성

- `omnifunc=jaw#complete` (Ctrl-X Ctrl-O) — 별칭 뒤 `.` 에서 그 라이브러리의 명령만 보여 줌.
  - 파일 안의 `Use 라이브러리 call 별칭;` 을 읽어 별칭 → 라이브러리를 앎.
- 목록: `data/ac-<언어>.txt` (탭 구분: 라이브러리 · 이름 · 종류 · 인자 · 넣을 글 · 설명).
  - 설명은 미리보기 칸 (preview · Neovim 은 떠 있는 창) 에.
  - 넣을 글의 `$0` = 커서 자리.
- 언어: `g:jaw_lang` (`ko` · `en` · `ja` · `zh-CN` · `zh-TW` · 기본 = `v:lang` 에 맞춤 · 없으면 `en`).
- 파일 안의 `func` · `var` 이름도 후보에 넣음.

### 3.5 검사 · 실행 (compiler · 명령)

| 명령 | 하는 일 |
|---|---|
| `:make` · `:JawCheck` | `jdh check <프로젝트>` → 오류 목록 (quickfix) |
| `:JawRun` | `jdh run <프로젝트>` (Vim 8 · Neovim 은 터미널 창에서) |
| `:JawBuild exe` · `html` · `apk` | `jdh build …` |
| `:JawDocs [라이브러리]` | 내장 설명서 (`editor/native/docs/<언어>/<이름>.jbl`) 를 읽기 전용 창으로 |

- 프로젝트 = 위로 올라가며 처음 만나는 `project.jbs` 가 있는 폴더.
- 오류 형식: `jdh check` 는 `✖ 파일:줄  내용` 을 냄 → `errorformat=✖\ %f:%l\ \ %m`.
- 저장할 때 자동 검사는 선택 (`g:jaw_check_on_save` · 기본 끔).
- `jdh` 를 못 찾으면 한 번만 알림 (설치 안내).

### 3.6 설치

- 플러그인 관리자가 저장소 하위 폴더를 받을 수 있게:
  - vim-plug: `Plug 'yeongdukdaegae/JBH', { 'rtp': 'editors/vim' }`
  - lazy.nvim: `{ 'yeongdukdaegae/JBH', config = function(p) vim.opt.rtp:append(p.dir .. '/editors/vim') end }`
- JDH 설치 파일 · 리눅스 묶음에 `editors/vim` 을 넣고, 설치 위치를 안내 (`set rtp+=…`).
- 정할 것: 저장소 하위 폴더로 둘지, 별도 저장소 (예: `jaw.vim`) 로 뗄지. 별도 저장소가 플러그인 관리자에서는 더 흔하고 받기도 가벼움.

### 3.7 시험

- CI (리눅스): `vim -Es` · `nvim --headless` 로 예제 `.jb` 를 열어
  - filetype 이 `jaw` 인지
  - 색칠 그룹이 키워드 · 문자열 · 주석에 맞는지 (`synIDattr`)
  - 일부러 틀린 파일에서 `:make` 가 오류 목록 1 줄을 만드는지
- `tools/genvim.py` 를 다시 돌려 차이가 없는지 (생성 파일이 최신인지).

## 4. 2 단계: `jdh lsp` (요약)

- `jdh lsp` = 표준 입출력 LSP 서버 (C · 실행기의 렉서 · 검사기 `runtime/src/check.c` 를 그대로 씀).
- 먼저 할 것: 오류 표시 (diagnostics) · 자동완성 (completion · 자동완성 목록 + 파일 안 이름) · 설명 띄우기 (hover · 설명서 줄).
- 그다음: 정의로 가기 (func · var · `Use` 한 .jbl) · 이름 바꾸기.
- Vim 은 vim-lsp · coc 로, Neovim 은 내장 LSP 로, VS Code 는 작은 확장으로 연결.
- 장점: 편집기마다 따로 만들 필요 없이 한 번 만들면 모두 지원 · Dev. 의 실시간 검사와 결과가 같음.

## 5. 정할 것

1. 저장소 하위 폴더 (`editors/vim`) 냐 별도 저장소냐.
2. 1 단계 자동완성 설명 언어의 기본값 (`v:lang` 따름 / 영어 고정).
3. 저장할 때 자동 검사를 기본으로 켤지.
4. 2 단계 LSP 를 언제 시작할지 (1 단계 공개 뒤 반응을 보고 / 0.11 공개 전).
