#!/usr/bin/env python3
# 자동완성 목록 점검 (CI · build 작업): editor/native/ac-<언어>.txt 가 엔진과 맞는지
#   python3 tools/accheck.py
#   - jdh 의 기본 라이브러리 (src/jdh.c BUILTIN) 가 모두 "@lib" 줄에 있는지 (Use 다음 목록 · 0.9.7 에 GLManager 가 빠졌던 것)
#   - 검사기 (runtime/src/check.c) 의 명령어 표에 있는 명령어가 모두 그 라이브러리 줄에 있는지 (틀린 철자 별칭은 뺌)
#   - 다섯 언어 파일의 (라이브러리 · 이름) 이 서로 같은지
import os, re, sys

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
def read(p):
    with open(os.path.join(root, p), encoding='utf-8') as f: return f.read()

jdh = read('src/jdh.c'); chk = read('runtime/src/check.c') + ''.join(read('runtime/src/check/' + f) for f in sorted(__import__('os').listdir('runtime/src/check')) if f.endswith('.c'))   # check.c 는 조각 (check/*.c) 을 포함만 함
builtin = re.findall(r'"(\w+)"', re.search(r'static const char \*BUILTIN\[\] = \{(.*?)NULL', jdh).group(1))
def tab(name):
    m = re.search(r'static const Spec ' + name + r'\[\] = \{(.*?)\{NULL\}\};', chk, re.S)
    return set(re.findall(r'\{"(\w+)"', m.group(1))) if m else None
TABLES = {'DisPlayer': ['DIS_FUNCS'], 'Canvas': ['CAN_FUNCS'], 'obJector': ['OJE_FUNCS'], 'Magellan': ['MAG_FUNCS'],
          'soundMaster': ['SND_FUNCS'], 'SeongBin': ['CAM_FUNCS'], 'YunMint': ['YUN_FUNCS'], 'jook': ['BOX_FUNCS'],
          'colliders': ['COL_FUNCS'], 'Zerver': ['ZER_FUNCS'], 'Locmitt': ['LM_FUNCS'], 'Store': ['STORE_FUNCS'], 'Neuron': ['NN_FUNCS'], 'NeuronPlus': ['NUP_FUNCS'], 'NeuronPP': ['NPP_FUNCS'], 'advMath': ['ADV_FUNCS'], 'Graphite': ['GPH_FUNCS'],
          'Fluwery': ['FLW_FUNCS'], 'GLManager': ['GLM_FUNCS'], 'SteamFunk': ['SFK_FUNCS2', 'SFK_FUNCS3'],
          'wakppuBall': ['WAK_FUNCS2', 'WAK_FUNCS3'], 'jawbreaker': ['BUILTINS'], 'Terra': ['TRA_FUNCS'], 'optix': ['OPX_FUNCS']}
ALIAS = {'repatPart', 'setColider', 'setVulnerable', 'setBlentMode'}   # 틀린 철자도 받는 별칭 (목록에는 한 가지만)

bad = 0; seen = {}
for lang in ['ko', 'en', 'ja', 'zh-CN', 'zh-TW']:
    rows = [l.rstrip('\n').split('\t') for l in read('editor/native/ac-%s.txt' % lang).split('\n') if l.strip()]
    libs = {r[1] for r in rows if r[0] == '@lib'}
    for b in builtin:
        if b not in libs: print('✖ ac-%s.txt: "Use %s" 가 @lib 목록에 없습니다' % (lang, b)); bad += 1
    have = {}
    for r in rows:
        if len(r) > 2 and r[2] in ('func', 'builtin'): have.setdefault(r[0], set()).add(r[1].split('.')[-1])
    for lib, names in TABLES.items():
        need = {x for x in set().union(*[tab(n) or set() for n in names]) - ALIAS if not x.startswith("__")}   # __runCore 등 = run setCore 의 숨은 명령 (자동완성에 없음)
        for n in sorted(need - have.get(lib, set())): print('✖ ac-%s.txt: %s.%s 가 없습니다' % (lang, lib, n)); bad += 1
    seen[lang] = {(r[0], r[1]) for r in rows}
for lang, s in seen.items():
    if lang == 'ko': continue
    for d in sorted(seen['ko'] - s): print('✖ ac-%s.txt: ko 에 있는 %s · %s 가 없습니다' % (lang, d[0], d[1])); bad += 1
    for d in sorted(s - seen['ko']): print('✖ ac-%s.txt: ko 에 없는 %s · %s 가 있습니다' % (lang, d[0], d[1])); bad += 1
# HTML · APK 를 만들 때 엔진을 다시 컴파일하는 파일 목록 (jdh.c 의 WASM_SRC) = runtime/wasm/build.sh 의 SRC — 새 .c 를 한쪽에만 넣으면 링크가 안 됨
w1 = set(re.findall(r'"(\w+)"', re.search(r'WASM_SRC\[\] = \{(.*?)NULL', jdh).group(1))); w2 = set(re.search(r'^SRC="(.*?)"', read('runtime/wasm/build.sh'), re.M).group(1).split()) - {'ext_none'}   # ext_none 자리는 jdh 가 만든 라이브러리 묶음
for f in sorted(w1 ^ w2): print('✖ 엔진 파일 목록: %s.c 가 %s 에 없습니다' % (f, 'src/jdh.c 의 WASM_SRC' if f in w2 else 'runtime/wasm/build.sh 의 SRC')); bad += 1
print('자동완성 점검: %s (기본 라이브러리 %d · 언어 5)' % ('통과' if not bad else '%d 개 다름' % bad, len(builtin)))
sys.exit(1 if bad else 0)
