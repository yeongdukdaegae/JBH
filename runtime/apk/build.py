#!/usr/bin/env python3
# APK 실행기 (runtime/apk/src · Java) → classes.dex → apk-tpl.json 의 dex 를 바꿈 (arsc · icon 은 그대로)
#   python runtime/apk/build.py <android.jar> <d8 (d8.bat)> <틀 apk-tpl.json> <결과 apk-tpl.json>
#   CI (Windows · Android SDK) 가 돌림 — 저장소의 editor/native/apk-tpl.json 도 그 결과로 맞춰 둠 (jdh build apk 가 SDK 의 apk/apk-tpl.json 을 씀)
import base64, glob, json, os, shutil, subprocess, sys, tempfile
jar, d8, src_tpl, out_tpl = sys.argv[1:5]
here = os.path.dirname(os.path.abspath(__file__))
srcs = sorted(glob.glob(os.path.join(here, 'src', '**', '*.java'), recursive=True))
w = tempfile.mkdtemp(); cls = os.path.join(w, 'cls'); dex = os.path.join(w, 'dex'); os.makedirs(cls); os.makedirs(dex)
subprocess.check_call(['javac', '-source', '8', '-target', '8', '-nowarn', '-encoding', 'UTF-8', '-cp', jar, '-d', cls] + srcs)
classes = sorted(glob.glob(os.path.join(cls, '**', '*.class'), recursive=True))
subprocess.check_call([d8, '--release', '--min-api', '24', '--lib', jar, '--output', dex] + classes, shell=sys.platform == 'win32')
d = open(os.path.join(dex, 'classes.dex'), 'rb').read()
t = json.load(open(src_tpl, encoding='utf-8'))
t['dex'] = base64.b64encode(d).decode()
json.dump(t, open(out_tpl, 'w', encoding='utf-8'), separators=(',', ':'))
print('classes.dex %d B · %d classes → %s' % (len(d), len(classes), out_tpl))
shutil.rmtree(w, ignore_errors=True)
