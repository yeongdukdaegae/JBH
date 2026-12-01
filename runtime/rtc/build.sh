#!/bin/bash
# Locmitt 의 코드 교환 (WebRTC) 을 EXE 에 붙이는 정적 라이브러리 — libdatachannel (+ libjuice · usrsctp) · mbedTLS 를 zig 로 x86_64-windows-gnu 용으로
#   jdh build exe 가 프로젝트에 Use Locmitt 이 있을 때 SDK 의 runtime/rtc 에서 붙임 (runtime/src/rtc.c · -DJB_RTC)
#   ZIG = zig 실행 파일 (설치본과 같은 zig 여야 함 — libc++ 가 같아야 링크됨) · AR · STRIP = llvm-ar · llvm-strip (Windows 는 llvm-mingw 의 것) · OUT = 결과 (include · lib)
#   bash runtime/rtc/build.sh    (리눅스에서도 됨 — 교차 컴파일)
set -eu
ZIG=${ZIG:?zig 실행 파일}; OUT=${OUT:-$(cd "$(dirname "$0")" && pwd)/out}; W=${WORK:-$(mktemp -d)}
AR=${AR:-$(command -v llvm-ar || command -v ar)}; STRIP=${STRIP:-$(command -v llvm-strip || true)}   # 디버그 정보를 지움 (23MB → 5MB)
PY=$(command -v python3 || command -v python)
LDC_TAG=v0.22.6; MBED_TAG=v3.6.2
cd "$W"
export GIT_CONFIG_PARAMETERS="'advice.detachedHead=false'"
[ -d ldc ] || { git clone -q --depth 1 --branch $LDC_TAG https://github.com/paullouisageneau/libdatachannel.git ldc; (cd ldc && git submodule update -q --init --depth 1 deps/libjuice deps/usrsctp deps/plog); }
[ -d mbedtls ] || { git clone -q --depth 1 --branch $MBED_TAG https://github.com/Mbed-TLS/mbedtls.git mbedtls; (cd mbedtls && git submodule update -q --init --depth 1 framework); }
"$PY" mbedtls/scripts/config.py -f mbedtls/include/mbedtls/mbedtls_config.h set MBEDTLS_SSL_DTLS_SRTP   # libdatachannel 이 씀
if command -v cygpath > /dev/null; then ZP=$(cygpath -m "$ZIG"); AP=$(cygpath -m "$AR"); else ZP=$ZIG; AP=$AR; fi   # Windows 의 CMake 는 D:/… 꼴의 경로
WP=$(pwd -W 2>/dev/null || pwd)
cat > tc.cmake <<T
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER "$ZP" cc -target x86_64-windows-gnu)
set(CMAKE_CXX_COMPILER "$ZP" c++ -target x86_64-windows-gnu)
set(CMAKE_AR "$AP")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
T
cmake -S mbedtls -B mb -G Ninja -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_TOOLCHAIN_FILE="$WP/tc.cmake" -DCMAKE_BUILD_TYPE=Release -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DUSE_SHARED_MBEDTLS_LIBRARY=OFF -DMBEDTLS_FATAL_WARNINGS=OFF -DCMAKE_INSTALL_PREFIX="$WP/pre" > mb.log 2>&1 || { tail -30 mb.log; exit 1; }
cmake --build mb --target install > mbb.log 2>&1 || { tail -30 mbb.log; exit 1; }
cmake -S ldc -B lb -G Ninja -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_TOOLCHAIN_FILE="$WP/tc.cmake" -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DUSE_MBEDTLS=ON -DCMAKE_PREFIX_PATH="$WP/pre" -DNO_WEBSOCKET=ON -DNO_MEDIA=ON -DNO_EXAMPLES=ON -DNO_TESTS=ON > lb.log 2>&1 || { tail -30 lb.log; exit 1; }
cmake --build lb > lbb.log 2>&1 || { tail -30 lbb.log; exit 1; }
mkdir -p "$OUT/include/rtc" "$OUT/lib"
cp ldc/include/rtc/*.h "$OUT/include/rtc/"
cp lb/libdatachannel.a lb/deps/libjuice/libjuice.a lb/deps/usrsctp/usrsctplib/libusrsctp.a pre/lib/libmbedtls.a pre/lib/libmbedx509.a pre/lib/libmbedcrypto.a "$OUT/lib/"
if [ -n "$STRIP" ]; then for f in "$OUT"/lib/*.a; do "$STRIP" -g --remove-section=.llvm_addrsig "$f"; done; fi
printf 'libdatachannel %s · mbedtls %s · %s\n' $LDC_TAG $MBED_TAG "$("$ZIG" version)" > "$OUT/VERSION"
ls -la "$OUT/lib"
