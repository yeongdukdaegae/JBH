# Jawbreaker C 판 — SDL2 만 있으면 됨 (이미지 · 글꼴 · 소리 디코더는 vendor/ 의 한 파일 라이브러리)
CC ?= gcc
CFLAGS ?= -O2 -g
WARN = -Wall -Wno-unused-function -Wno-format-truncation -Wno-misleading-indentation -Wno-unused-but-set-variable
# CFN = jawbreaker --cgen 이 만든 C (컴파일된 값 함수) — 없으면 src/cfn_none.c (컴파일러 1단계 · src/cgen.c)
CFN ?= src/cfn_none.c
SRC = $(filter-out src/cfn_none.c,$(wildcard src/*.c)) $(CFN)

ifeq ($(OS),Windows_NT)
  SDL_CFLAGS ?= $(shell sdl2-config --cflags 2>/dev/null)
  SDL_LIBS ?= -lmingw32 -lSDL2 -lcomdlg32 -lwinhttp -lws2_32 -lsecur32 -lcrypt32 -lncrypt -mconsole
  EXE = jawbreaker.exe
else
  SDL_CFLAGS ?= $(shell sdl2-config --cflags 2>/dev/null || pkg-config --cflags sdl2)
  SDL_LIBS ?= $(shell sdl2-config --libs 2>/dev/null || pkg-config --libs sdl2 2>/dev/null || echo -lSDL2)
  EXE = jawbreaker
endif

$(EXE): $(SRC) $(wildcard src/*/*.c src/*/*.h) src/jb.h src/rt.h   # src/*/*.c = render · gfx · check · run 의 조각 (포함만 됨 · 바뀌면 다시 빌드)
	$(CC) $(CFLAGS) $(WARN) -Ivendor $(SDL_CFLAGS) -pthread -o $@ $(SRC) $(SDL_LIBS) -lm -ldl

check: $(EXE)
	./$(EXE) --check examples/hello
	./$(EXE) --check examples/display

test: $(EXE)
	./$(EXE) examples/hello
	./$(EXE) examples/tasks

clean:
	rm -f jawbreaker jawbreaker.exe
	rm -rf examples/hello/out
