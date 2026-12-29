#!/usr/bin/env bash
# 안드로이드 앱 시험 — Android 16 에뮬레이터에서 실제로 돌려 봄 (CI: .github/workflows/android.yml · 리눅스 + KVM)
#   뒤로 단추: 돌아갈 쪽이 있으면 앞 쪽으로 · 없으면 앱을 나감 / 게임패드 B: 게임에 전해지고 앱을 나가지 않음 / 노치: 게임이 노치 아래로 들어가지 않음
#   쓰는 법: bash tests/android/run.sh   (ANDROID_HOME · java · gcc · python3 · KVM)
set -u
R=$(cd "$(dirname "$0")/../.." && pwd); W=${W:-$R/build/android-test}; mkdir -p "$W"; cd "$W" || exit 1
SDK=$ANDROID_HOME; P=com.jbtest.game; IMG='system-images;android-36;google_apis;x86_64'
BT=$(ls -d "$SDK"/build-tools/* | sort -V | tail -1); JAR=$SDK/platforms/android-36/android.jar
SM=$(ls -d "$SDK"/cmdline-tools/*/bin/sdkmanager | tail -1)
yes 2>/dev/null | "$SM" "$IMG" emulator platform-tools 'platforms;android-36' > sdk.log 2>&1 || tail -5 sdk.log
gcc -O1 -w -o jdh "$R/src/jdh.c" "$R/runtime/src/upnp.c" -lm -lpthread || exit 1
python3 "$R/runtime/apk/build.py" "$JAR" "$BT/d8" "$R/editor/native/apk-tpl.json" tpl.json || exit 1
mkdir -p home/sdk; cp "$R/sdk/jdh.h" home/sdk/; cp "$R/tests/android/page.html" .
export JDH_HOME=$W/home JDH_APK_KEY=$W/key.json
JDH_APK_TEMPLATE=$W/tpl.json ./jdh build apk --html page.html --pkg $P --icon "$R/win/jdh.png" -o new.apk || exit 1
# 비교용: 0.10.11 의 실행기 (B 가 뒤로 단추로 바뀌던 것) — 시험이 그 문제를 잡아내는지 보려고
git -C "$R" fetch -q --depth=1 origin tag v0.10.11 && git -C "$R" show v0.10.11:editor/native/apk-tpl.json > old.json && JDH_APK_TEMPLATE=$W/old.json ./jdh build apk --html page.html --pkg com.jbtest.old --icon "$R/win/jdh.png" -o old.apk
export ANDROID_AVD_HOME=$W/avd; mkdir -p avd
echo no | "$(dirname "$SM")/avdmanager" create avd -n t -k "$IMG" -d pixel_6 --force > avd.log 2>&1 || { cat avd.log; exit 1; }
"$SDK/emulator/emulator" -avd t -no-window -no-audio -no-boot-anim -no-snapshot -gpu swiftshader_indirect -memory 4096 > emu.log 2>&1 & EMU=$!
trap 'kill $EMU 2>/dev/null' EXIT
adb() { timeout 60 "$SDK/platform-tools/adb" "$@"; }
for i in $(seq 100); do [ "$(adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ] && break; sleep 3; done
[ "$(adb shell getprop sys.boot_completed | tr -d '\r')" = 1 ] || { echo '✖ 에뮬레이터가 켜지지 않았습니다'; tail -20 emu.log; exit 1; }
echo "Android $(adb shell getprop ro.build.version.sdk)"; sleep 15
adb shell settings put secure immersive_mode_confirmations confirmed; adb shell wm dismiss-keyguard
adb shell pm disable-user --user 0 com.google.android.apps.tips   # 새 기기의 소개 화면이 시험 도중에 앱 위로 뜨던 것
bad=0; ok() { echo "✔ $1"; }; no() { echo "✖ $1"; bad=1; }
lg() { adb logcat -d -s chromium:I | grep -o 'JBT .* \.' | sed 's/ \.$//'; }
wt() { for i in $(seq 40); do lg | grep -q "$1" && return 0; sleep 1; done; return 1; }
res() { adb shell dumpsys activity activities > res.txt 2>&1; grep 'topResumedActivity\|ResumedActivity:' res.txt | tr -d '\r' | sed 's/  */ /g' | sort -u | tr '\n' ' '; }
top() { res > /dev/null; grep 'topResumedActivity' res.txt | grep -q "$1/"; }
start() { adb shell am force-stop "$1"; adb logcat -c; adb shell am start -W -n "$1/com.jawbreaker.app.MainActivity" > /dev/null; wt 'load'; }
shot() { adb exec-out screencap -p > "$1.png"; }
# 게임패드 (Xbox 360 꼴) 를 꽂고 B 를 두 번 누름
pad() { adb push "$R/tests/android/pad.txt" /data/local/tmp/pad.txt > /dev/null; adb shell uinput /data/local/tmp/pad.txt; }

adb install -r new.apk | tail -1
start $P || no '앱이 켜지지 않았습니다'; sleep 2; shot new; lg
# 앞 쪽으로 돌아가기: 여러 번 — 돌아간 뒤 3 초 동안 앱에 남아 있어야 함 (나가졌으면 그때의 상태를 적음)
g=0; N=8
for n in $(seq $N); do
  adb logcat -c; adb shell input tap 500 900; wt 'hash #p1' || { no "누르기가 전해지지 않았습니다 ($n 번째) · $(res)"; break; }
  sleep 1; top $P || { no "뒤로를 누르기 전에 다른 화면이 앞에 있습니다 ($n 번째) · $(res)"; adb logcat -d -s ActivityTaskManager:I | tail -8 | cut -c1-260; break; }
  adb shell input keyevent KEYCODE_BACK; wt 'pop \[\]' || { no "뒤로: 앞 쪽으로 돌아가지 않았습니다 ($n 번째) · $(res)"; break; }
  a=$(res); top $P && x=1 || x=0; sleep 3; b=$(res); top $P && y=1 || y=0
  echo "  $n: 바로 $x · 3 초 뒤 $y"; [ $x = 1 ] || echo "     바로: $a"; [ $y = 1 ] || { echo "     3 초 뒤: $b"; no "뒤로: 앞 쪽으로 돌아가면서 앱도 나가졌습니다 ($n 번째)"; adb logcat -d | grep -i 'BackNav\|CoreBack\|ActivityTaskManager\|wm_' | tail -25 | cut -c1-220; break; }
  g=$((g + 1))
done
[ $g = $N ] && ok "뒤로: 앞 쪽으로 돌아가고 앱에 남음 ($N 번)"
start $P; sleep 1; adb shell input keyevent KEYCODE_BACK; sleep 3; if top $P; then no "뒤로: 돌아갈 쪽이 없는데 앱에 남아 있습니다 · $(res)"; else ok '뒤로: 돌아갈 쪽이 없으면 앱을 나감'; fi
start $P; pad; sleep 2; lg; if lg | grep -q 'pad on_1'; then ok '패드 B 가 게임에 전해짐'; else no '패드 B 가 게임에 전해지지 않았습니다'; fi
if top $P; then ok '패드 B: 앱을 나가지 않음'; else no '패드 B 로 앱이 나가졌습니다'; fi
adb shell input gamepad keyevent KEYCODE_BUTTON_B; sleep 2; if top $P; then ok '패드 B (읽지 않는 기기): 앱을 나가지 않음'; else no '패드 B (읽지 않는 기기) 로 앱이 나가졌습니다'; fi
if [ -f old.apk ]; then adb install -r old.apk | tail -1; start com.jbtest.old; adb shell input gamepad keyevent KEYCODE_BUTTON_B; sleep 3; if top com.jbtest.old; then echo '  (비교: 0.10.11 은 B 를 눌러도 남아 있음)'; else echo '  (비교: 0.10.11 은 B 로 앱이 나가짐)'; fi; fi
adb shell cmd overlay enable-exclusive --category com.android.internal.display.cutout.emulation.tall; sleep 3
start $P; sleep 2; shot notch; H=$(adb shell wm size | grep -o '[0-9]*$' | tail -1); h=$(lg | grep 'load\|size' | tail -1 | awk '{print $4}'); C=$(adb shell dumpsys display | grep -o 'DisplayCutout{insets=Rect([0-9]*, [0-9]*' | tail -1 | grep -o '[0-9]*$')
echo "화면 높이 $H · 노치 $C · 게임 높이 $h"
if [ "${C:-0}" -gt 0 ] && [ $((H - h - C)) -ge -3 ] && [ $((H - h - C)) -le 3 ]; then ok '노치 자리를 비움'; else no '게임이 노치 아래로 들어갑니다'; fi
adb logcat -d -b crash | tail -5
exit $bad
