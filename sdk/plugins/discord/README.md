# Discord RPC — JawBreaker Dev. 디스코드 상태 표시

JawBreaker Dev. 를 쓰는 동안 디스코드 프로필의 「활동 중」 에 지금 편집 중인 파일과 프로젝트를 보여 줍니다.

```
JawBreaker
Editing main.jb
In MyGame
00:12 경과
```

- 큰 아이콘 = 편집 중인 파일의 언어 (확장자로 고름 · 마우스를 올리면 언어 이름) · 목록에 없는 파일 · 탭 없음 = `jaw`
- 경과 시간 = 프로젝트를 연 때부터 (프로젝트를 바꾸면 0 부터) · ▶ 실행 중이면 `Running <프로젝트>`
- 프로젝트가 없으면 `Idle`
- PC 에 켜진 디스코드 앱과 로컬 IPC 로만 주고받습니다 (인터넷 · 디스코드 SDK · 토큰 없음).
  디스코드가 꺼져 있으면 조용히 15 초마다 다시 시도하고, 켜지면 저절로 붙습니다.
- 설정 창 「표시」 탭: 상태 표시 켜기 · 파일 이름 보이기 · 프로젝트 이름 보이기 (끄면 `Editing a C file` · `In a project`)
- Dev. 를 닫으면 카드가 사라집니다.

## 디스코드 개발자 포털 (한 번 · 사람이 할 일)

1. https://discord.com/developers/applications → New Application → 이름 **JawBreaker** (카드의 첫 줄)
2. General Information 의 **Application ID** 를 `discord.c` 맨 위의 `DRPC_APP_ID` 에 넣고 다시 빌드
   (시험 · 직접 만든 앱: 환경 변수 `JDH_DISCORD_APP_ID` 가 먼저)
3. Rich Presence → Art Assets 에 그림을 아래 키 이름으로 올림 (512 × 512 이상 권장)

| 키 | 파일 |
|---|---|
| `jb` | .jb · .jbl (Jawbreaker) |
| `jbs` | .jbs (프로젝트 파일) |
| `c` | .c · .h |
| `cpp` | .cpp · .hpp · .cc · .cxx · .hh |
| `py` · `js` · `ts` · `json` · `md` · `txt` · `bat` · `cs` · `php` · `html` · `css` | 그 언어 |
| `jaw` | 기본 (Jaw 로고 · 검은 바탕) — 목록에 없는 파일 · 탭 없음 · 프로젝트 없음 |

`jb` · `jbs` · `c` · `cpp` 그림은 `win/icons/*-sq.svg` (정사각형 판) · `jaw` 는 `win/jdh.svg` 를 512 px 로 그린 것.

## 빌드

```
jdh plugin build sdk/plugins/discord          (지금 OS · Windows = discord.dll · 리눅스 = discord.so)
jdh plugin pack sdk/plugins/discord           (discord.jbp)
```

시험 (디스코드 없이 · 가짜 IPC 서버): `python3 tests/discord_rpc.py` (리눅스)
