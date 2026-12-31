#!/usr/bin/env python3
# 웹 판 (JawBreaker Lite) — JDH (네이티브) 와 따로 업데이트함
# 한 소스 (lite/src/jb.html + lite/src/js/*.js) → Lite 와 웹 Dev. 두 벌
#   js 폴더의 조각은 이름 차례대로 이어 붙여 한 스크립트가 됨 (한 함수가 여러 조각에 걸치기도 함 — run_* 는 모두 execProgram 안)
#   /*DEV-START*/ … /*DEV-END*/    Dev. 에만 들어가는 코드 (사용자 라이브러리) — Lite 에서는 잘라 냄
#   /*LITE-START*/ … /*LITE-END*/  Lite 에만 들어가는 코드 (봉인 안내) — Dev. 에서는 잘라 냄
#   결과: lite/out/JawBreaker-Lite.html (배포) · lite/out/jbdev.html (웹 Dev. — 시험 lite/tests/dev.mjs 와 게임 틀을 다시 뽑을 때만 · 설치본에는 없음)
import re, os
here = os.path.dirname(os.path.abspath(__file__))
s = open(os.path.join(here, 'src', 'jb.html'), encoding='utf-8').read()
jd = os.path.join(here, 'src', 'js')
parts = [open(os.path.join(jd, n), encoding='utf-8').read() for n in sorted(os.listdir(jd)) if n.endswith('.js')]
assert s.count('/*__JS__*/') == 1
s = s.replace('/*__JS__*/', ''.join(parts))
def fill(mark, text):   # 자리표 하나를 내용으로
    assert s.count(mark) == 1, mark
    return s.replace(mark, text)
# 새 서버 프로젝트의 틀 (jdh new server 와 같은 파일): sdk/templates/server · sdk/bridge · sdk/libs/zerkit.jbl · ServerKit.jbx (base64)
import json, base64
root = os.path.dirname(here); tpl = {}
for d, names in (('sdk/templates/server', None), ('sdk/bridge', ['jdh_bridge.js', 'jdh_bridge.py', 'jdh_bridge.php']), ('sdk/libs', ['zerkit.jbl'])):
    for n in (names or sorted(os.listdir(os.path.join(root, d)))):
        tpl[n] = open(os.path.join(root, d, n), encoding='utf-8', newline='').read()
tpl['ServerKit.jbx.b64'] = base64.b64encode(open(os.path.join(root, 'sdk/libs/ServerKit.jbx'), 'rb').read()).decode()
# 미리 만든 Windows 실행기 (EXE 로 내보내기 · C 를 빌드한 결과물 base64) 는 따로 둔 파일에서
s = s.replace('__JBRT_WIN__', open(os.path.join(here, 'src', 'jbrt-win.b64'), encoding='ascii').read(), 1)
s = fill('/*__SRV_TPL__*/ {}', json.dumps(tpl, ensure_ascii=False).replace('</', '<\\/'))
# 화면 문구 번역: lite/src/lang/<언어>.json (공통) · lang/dev/<언어>.json (Dev. 만) — 열쇠 = 한국어 문장 · 값 = 번역 (없거나 빈 칸 = 영어)
#   → 실행 시 모양 그대로 I18N_EN = [[한국어, 영어], …] · I18N_X[언어] = 같은 순서의 번역 배열
def langPart(sub):
    d = os.path.join(here, 'src', 'lang', sub)
    o = {l: json.load(open(os.path.join(d, l + '.json'), encoding='utf-8')) for l in ('en', 'ja', 'zh-CN', 'zh-TW')}
    for l in ('ja', 'zh-CN', 'zh-TW'):
        extra = set(o[l]) - set(o['en'])
        assert not extra, 'lang/%s%s.json 에만 있는 문장: %s' % (sub, l, sorted(extra)[:3])
    return o
def js(v): return json.dumps(v, ensure_ascii=False).replace('</', '<\\/')[1:-1]
LC, LD = langPart(''), langPart('dev')
def pairs(o): return js([[k, v] for k, v in o['en'].items()])
def xs(o, l): return js([o[l].get(k, '') for k in o['en']])
def glue(a, b): return a + ('/*DEV-START*/' + (',' if a and b else '') + b + '/*DEV-END*/' if b else '')
s = fill('/*__I18N_EN__*/ []', '[' + glue(pairs(LC), pairs(LD)) + ']')
s = fill('/*__I18N_X__*/ {}', '{' + ','.join('"%s":[%s]' % (l, glue(xs(LC, l), xs(LD, l))) for l in ('ja', 'zh-CN', 'zh-TW')) + '}')
lite = re.sub(r'/\*DEV-START\*/[\s\S]*?/\*DEV-END\*/', '', s).replace('/*LITE-START*/', '').replace('/*LITE-END*/', '')
dev = re.sub(r'/\*LITE-START\*/[\s\S]*?/\*LITE-END\*/', '', s).replace('JawBreaker Lite', 'JawBreaker Dev.')
assert 'JBEXT' not in lite and 'jbxScan' not in lite and 'DEV-START' not in lite, 'Lite 에 Dev. 코드가 남았습니다'
os.makedirs(os.path.join(here, 'out'), exist_ok=True)
open(os.path.join(here, 'out', 'JawBreaker-Lite.html'), 'w', encoding='utf-8').write(lite)
open(os.path.join(here, 'out', 'jbdev.html'), 'w', encoding='utf-8').write(dev)
print('lite', len(lite), 'dev', len(dev))
