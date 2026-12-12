# 설치와 첫 프로젝트

이 장에서는 JDH 를 설치하고, 첫 프로젝트를 만들어 실행합니다.

## 설치

- **Windows**: 릴리스의 `JDH-Setup-<버전>.exe` 를 실행합니다. 시작 메뉴 · 바탕 화면에 **JawBreaker Dev.** 가 생기고, 새 명령 창부터 `jdh` 명령을 쓸 수 있습니다.
- **리눅스**: `JDH-linux-<x64|arm64>.tar.gz` 를 풀고 `install.sh` 를 실행하거나 `.deb` 로 설치합니다.
- **업데이트**: Dev. 를 열 때 새 판을 확인해 묻습니다. 명령 창에서는 `jdh update`, 깨진 설치를 고칠 때는 `jdh update --repair` 입니다.

## 프로젝트란

프로젝트는 디스크의 폴더 하나입니다. 맨 위에 `project.jbs` 가 있어야 프로젝트로 인식됩니다.

```
MyGame/
  project.jbs        꼭 있어야 함
  main.jb            실행할 파일
  lib/               .jbl 라이브러리 · .jbx 사용자 라이브러리
  img/ snd/ …        그림 · 소리 · 모델 (이름은 자유)
```

`project.jbs` 의 형식은 다음과 같습니다.

```
jbs 1
name = MyGame
main = main.jb
icon = art/icon.png
```

- 첫 줄 `jbs 1` 은 필수입니다.
- `main` 은 ▶ 실행할 때 시작하는 파일입니다.
- `icon` 은 선택입니다. EXE · HTML · APK 의 아이콘으로 쓰입니다.

## 첫 프로그램

Dev. 에서 「파일 → 새 프로젝트」 (Ctrl+Shift+N) 로 프로젝트를 만들고 `main.jb` 에 다음을 적습니다.

```jb
Use jawbreaker call jaw;

var string call name = "Jaw";

run{
    print("안녕, %name%!");
}
```

▶ (F5) 를 누르면 아래 디버그 로그에 `안녕, Jaw!` 가 나옵니다.

- `Use jawbreaker call jaw;` — 기본 라이브러리를 `jaw` 라는 별칭으로 씁니다.
- `var string call name = "Jaw";` — 문자열 변수 `name` 을 만듭니다.
- `run{ … }` — 실행할 코드는 반드시 `run` 안에 둡니다.
- `"%name%"` — 문자열 안의 `%변수%` 는 그 값으로 바뀝니다.

## 검사

저장할 때 Dev. 가 문법을 검사하고, 오류가 있으면 저장하지 않고 `파일 줄: 내용` 을 알려 줍니다. 프로젝트 전체 검사는 ✓ 검사 (F7) 입니다. 명령 창에서는 `jdh check` 로 같은 검사를 합니다.
