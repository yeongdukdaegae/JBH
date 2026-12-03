#!/usr/bin/env python3
# JawBreaker Dev. (src/jbdev.c) 화면 문구 — 원본은 editor/native/lang/<언어>.json ({"S_이름": "문구", …})
#   python3 tools/genlang.py           → src/jbdev_lang.h (enum S_… + TR[S_N][5]) 를 다시 만듦 (만든 것도 저장소에 둠 · CI 는 파이썬 없이 빌드)
#   python3 tools/genlang.py --check   → 지금 jbdev_lang.h 가 JSON 과 같은지만 봄 (다르면 종료 코드 1)
# 순서 = ko.json 의 열쇠 순서 (enum 순서) · 다른 언어에 없는 열쇠는 영어 → 한국어 순으로 채움 · ko 에 없는 열쇠는 오류
# 새 문구: ko.json 에 열쇠를 넣고 (보통 끝에) 다른 네 파일에도 같은 열쇠로 넣은 뒤 이 스크립트를 돌림
import json, os, sys
try: sys.stdout.reconfigure(encoding="utf-8")   # Windows CI 콘솔 (cp1252) 에서 한글 출력이 죽지 않게
except Exception: pass
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LANGS = ['ko', 'en', 'ja', 'zh-CN', 'zh-TW']
L = {l: json.load(open(os.path.join(root, 'editor', 'native', 'lang', l + '.json'), encoding='utf-8')) for l in LANGS}
keys = list(L['ko'])
for l in LANGS[1:]:
    bad = [k for k in L[l] if k not in L['ko']]
    if bad: sys.exit('lang/%s.json: ko.json 에 없는 열쇠 %s' % (l, bad[:5]))
for k in keys:
    if not (k.startswith('S_') and k[2:].replace('_', '').isalnum()): sys.exit('열쇠 이름이 이상합니다: %r' % k)
def lit(s):
    out = []
    for ch in s:
        if ch == '\\': out.append('\\\\')
        elif ch == '"': out.append('\\"')
        elif ch == '\n': out.append('\\n')
        elif ch == '\t': out.append('\\t')
        elif ch == '\r': out.append('\\r')
        elif ord(ch) < 32: out.append('\\x%02x" L"' % ord(ch))
        else: out.append(ch)
    return 'L"' + ''.join(out) + '"'
h = ['/* 자동으로 만든 파일 — 고치지 마십시오. 원본: editor/native/lang/<언어>.json → python3 tools/genlang.py */',
     'enum { ' + ', '.join(keys) + ', S_N };',
     'static const wchar_t *TR[S_N][5] = {']
for k in keys:
    h.append('    /* %s */ {%s},' % (k, ', '.join(lit(L[l].get(k, L['en'].get(k, L['ko'][k]))) for l in LANGS)))
h.append('};')
text = '\n'.join(h) + '\n'
dst = os.path.join(root, 'src', 'jbdev_lang.h')
if '--check' in sys.argv:
    cur = open(dst, encoding='utf-8').read() if os.path.exists(dst) else ''
    if cur != text: sys.exit('src/jbdev_lang.h 가 editor/native/lang/*.json 과 다릅니다 — python3 tools/genlang.py 를 돌리십시오')
    print('jbdev_lang.h ok (%d 문구)' % len(keys))
else:
    open(dst, 'w', encoding='utf-8', newline='\n').write(text)
    print('src/jbdev_lang.h (%d 문구 × 5 언어)' % len(keys))
