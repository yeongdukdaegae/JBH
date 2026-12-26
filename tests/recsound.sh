#!/usr/bin/env bash
# Recorder 의 소리: 0.5 초마다 삐 소리와 함께 화면이 하얘지는 게임을 녹화해 — 소리가 나는 때와 하얘지는 때가 한 프레임 안에서 맞는지
#   쓰는 법: bash tests/recsound.sh   (PATH 에 jawbreaker · python3)
set -e
W=$(mktemp -d); trap 'rm -rf "${W:?}"' EXIT; mkdir "$W/g"; cd "$W/g"
printf 'jbs 1\nname = RS\nmain = main.jb\n' > project.jbs
python3 - <<'EOP'
import wave, math, struct
w = wave.open('beep.wav', 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(44100)
w.writeframes(b''.join(struct.pack('<h', int(20000 * math.sin(2 * math.pi * 880 * i / 44100))) for i in range(4410))); w.close()
EOP
cat > main.jb <<'EOJ'
Use jawbreaker call jaw;
Use DisPlayer call dis;
Use Magellan call mag;
Use soundMaster call sou;
run{
    dis.setDisplay();
    mag.importFile("beep.wav") save as ("b");
    sou.setSpeaker("s");
    dis.setDisplayColor("#000000");
    loop [for (3)]{
        wait(500);
        sou.playSfx("s", "b", 0);
        dis.setDisplayColor("#ffffff");
        wait(100);
        dis.setDisplayColor("#000000");
    }
    wait(300);
}
EOJ
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 60 jawbreaker --hide --mute --size 320x240 --record "$W/o.avi" --rec-fps 50 --rec-max 2400 .
python3 - "$W/o.avi" <<'EOP'
import sys, struct, array
d = open(sys.argv[1], 'rb').read(); p = d.find(b'movi') + 4; e = d.rfind(b'idx1'); size = []; a = array.array('h')
while p < e:
    L, = struct.unpack('<I', d[p+4:p+8]); b = d[p+8:p+8+L]; p += 8 + L + (L & 1)
    if b[:2] == b'\xff\xd8':
        i = b.find(b'\xff\xda'); size.append(b[i+14:i+20])      # 한 가지 색 화면 → 압축 자료의 앞이 검정 / 하양을 가름
    else: a.frombytes(b)
black = size[2]; flash = [k / 50 for k in range(3, len(size)) if size[k] != black and size[k-1] == black]
on = [i / 96000 for i in range(0, len(a), 2) if abs(a[i]) > 300]; snd = on[:1] + [q for r, q in zip(on, on[1:]) if q - r > .05]
print('소리', [round(x, 3) for x in snd], '하양', flash, '길이', len(a) / 96000, len(size) / 50)
ok = len(snd) == 3 and len(flash) == 3 and all(abs(x - y) <= .021 for x, y in zip(snd, flash)) and abs(len(a) / 96000 - len(size) / 50) < .03
print('recsound ok' if ok else 'recsound FAIL'); sys.exit(not ok)
EOP
