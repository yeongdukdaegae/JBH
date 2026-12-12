# jdh 명령과 사용자 라이브러리

## jdh 명령

| 명령 | 뜻 |
|---|---|
| `jdh version` | 판 |
| `jdh open` | JawBreaker Dev. 열기 |
| `jdh new project <이름>` | 빈 프로젝트 |
| `jdh new server <이름> [jb\|node\|python\|php]` | 서버 프로젝트 |
| `jdh check [프로젝트] [파일]` | 실행하지 않고 검사 |
| `jdh run [프로젝트] [--main 파일.jb] [--debug] [--compile]` | 실행 |
| `jdh build exe · html · apk` | 내보내기 |
| `jdh port [open\|close\|list\|firewall\|router] [포트]` | 공유기 포트 열기 (PortBreaker) |
| `jdh update [--yes] [--repair]` | 업데이트 · 복구 |
| `jdh plugin install <파일.jbp>` | 에디터 플러그인 설치 |
| `jdh safe` | 안전 모드 (플러그인을 불러오지 않음) |

## 사용자 라이브러리 (.jbx)

C 로 한 번 쓴 라이브러리가 웹 (Dev. 실행 · HTML · APK) 에서는 WebAssembly 로, EXE 에서는 실행기와 함께 컴파일되어 쓰입니다.

```
jdh new lib Hello          라이브러리 틀 만들기
cd Hello
jdh lib check              선언 (jdl.json) 과 C 구현이 맞는지 검사
jdh lib build              Hello-0.1.0.jbx 로 굽기
jdh lib add Hello-0.1.0.jbx <프로젝트 폴더>
```

- 라이브러리 폴더의 `lore.md` 가 설명서가 됩니다. Dev. 에서 `.jbx` 를 열면 보입니다.
- 구운 `.jbx` 는 프로젝트의 `lib/` 에 들어갑니다.
- `.jbx` 에는 WebAssembly 와 C 소스가 함께 담깁니다.
