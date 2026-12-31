# 준말 표 tools/abbr.json → runtime/src/abbr.h + Lite (lite/src/js/*_abbr_data.js 의 const JB_ABBR=…;)
# 규칙: 10글자 이상 명령 · 첫 단어 (set · get · is · add … 동사) 는 그대로 · 뒤 단어는 머리글자 대문자 · 라이브러리 안에서 겹치지 않음
import glob, json, re
d = json.load(open('tools/abbr.json', encoding='utf-8'))
rows = [(lib, a, n) for lib, o in d.items() for n, a in o.items()]
h = ['/* (0.10.2) 준말 표 — tools/abbrgen.py 가 tools/abbr.json 에서 만듦 (직접 고치지 말 것) */', 'static const char *const JB_ABBR[][3] = {']
h += [f'    {{"{l}", "{a}", "{n}"}},' for l, a, n in rows] + ['    {0, 0, 0}};']
open('runtime/src/abbr.h', 'w', encoding='utf-8').write('\n'.join(h) + '\n')
js = 'const JB_ABBR=' + json.dumps({l: {a: n for n, a in o.items()} for l, o in d.items() if o}, separators=(',', ':'), ensure_ascii=False) + ';'
p = glob.glob('lite/src/js/*_abbr_data.js')[0]; s = open(p, encoding='utf-8').read()
s, k = re.subn(r'^const JB_ABBR=.*;$', lambda m: js, s, count=1, flags=re.M); assert k == 1
open(p, 'w', encoding='utf-8').write(s)
print('abbr', len(rows))
