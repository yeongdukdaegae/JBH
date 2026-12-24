#!/usr/bin/env python3
# 문장 JSON 추출기 시험 — python3 tools/sentjson/test.py <sentjson 실행 파일> [글 파일 …]
#   1. 문장 · 어절이 바라는 대로 나뉘나  2. raw = pre + word + post · start · len 으로 원래 글이 그대로 되나 (무작위 · 틀린 UTF-8 도)
import json, os, random, subprocess, sys
EXE = sys.argv[1]
def common(p):   # 나누는 규칙은 엔진 (NeuronPlus 의 nup.split) 과 이 도구가 글자까지 같아야 함
    t = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), p), encoding='utf-8').read().replace('\r', ''); a = t.index('/* ==== 공통'); return t[t.index('\n', a):t.index('/* ==== 공통 끝')]
assert common('lib/sentjson.c') == common('../../runtime/src/text/sent.c'), 'sentjson.c 와 runtime/src/text/sent.c 의 공통 부분이 다릅니다'
def run(b, *o): 
    p = subprocess.run([EXE, *o], input=b, capture_output=True, timeout=60)
    assert p.returncode == 0 and not p.stderr, (b[:80], p.stderr[:300]); return p.stdout
def jwst(t):   # JWST → [[(낱말, 앞, 뒤), …], …] (docs/design/JWST-socket.md) — 문장 하나가 한 줄: {{w:We}{w:ate/e:.}} · 어절이 하나면 w:We
    assert t.startswith('data{') and t.endswith('}\n'); r = []
    for s in t[5:-2].split(';\n') if len(t) > 7 else []:
        if s[:1] == '{': assert s[:2] == '{{' and s[-2:] == '}}', s; W = split(s[2:-2], '}{'); assert len(W) > 1
        else: W = [s]
        for i, w in enumerate(W):
            d = {'w': '', 'p': '', 'e': ''}
            for c in split(w, '/'): k, v = split(c, ':'); d[k] = plain(v)
            W[i] = (d['w'], d['p'], d['e'])
        r.append(W)
    return r
def split(s, by):   # < ) 밖의 by 로 나눔
    r = ['']; i = 0
    while i < len(s):
        j = s.index(')', i) + 1 if s[i] == '<' else i + 1
        if s.startswith(by, i): r.append(''); i += len(by)
        else: r[-1] += s[i:j]; i = j
    return r
def plain(s):
    r = ''; i = 0
    while i < len(s):
        if s[i] == '<': j = s.index(')', i); r += s[i + 1:j]; i = j + 1
        else: assert s[i] not in '{}%/;:'; r += s[i]; i += 1
    return r
def same(d, b): assert jwst(run(b, '-j').decode('utf-8')) == [[(w['word'], w['pre'], w['post']) for w in s['words']] for s in d['sentences']], ('jwst', b[:80])
def check(d, src):
    t = d['text']; assert d['type'] == 'jbsent' and d['v'] == 1 and t == src, 'text'
    at = 0
    for s in d['sentences']:
        assert t[s['start'] - 1:s['start'] - 1 + s['len']] == s['text'] and s['words']
        for i, w in enumerate(s['words']):
            assert w['i'] == i + 1 and w['raw'] == w['pre'] + w['word'] + w['post'] and w['raw'] and w['len'] == len(w['raw'])
            a = w['start'] - 1; assert a >= at and t[a:a + w['len']] == w['raw'] and s['start'] - 1 <= a and a + w['len'] <= s['start'] - 1 + s['len']
            gap = t[at:a]; assert all(c.isspace() or c in '\ufeff\u200b\x85' for c in gap), repr(gap); at = a + w['len']
    assert all(c.isspace() or c in '\ufeff\u200b\x85' for c in t[at:]), repr(t[at:])
# (글, [문장마다의 낱말])  — 부호뿐인 어절은 ''
CASES = [
 ('We ordered ramen. The popcorn was stale!', ['We ordered ramen', 'The popcorn was stale']),
 ('Dr. Smith met Mr. Amodei at 3.14 p.m. on Monday.', ['Dr Smith met Mr Amodei at 3.14 p.m. on Monday']),
 ('He lives in the U.S. The trailer is out.', ['He lives in the U.S.', 'The trailer is out']),
 ('The U.S. President spoke.', ['The U.S. President spoke']),
 ('Bring food, drinks, etc. and go.', ['Bring food drinks etc and go']),
 ('J. K. Rowling wrote it. I read it.', ['J. K. Rowling wrote it', 'I read it']),
 ('Apple Inc. announced it. Noodles, rice, etc. are cheap.', ['Apple Inc announced it', 'Noodles rice etc are cheap']),
 ('She said "Stop!" and left. "Why?" he asked.', ['She said Stop and left', 'Why he asked']),
 ('Wait... what? Really... Yes.', ['Wait what', 'Really', 'Yes']),
 ("Don't use C++ or C# (yet).", ["Don't use C++ or C# yet"]),
 ('L\u2019acteur dell\u2019anno \u00e9tait l\u00e0. \u00bfQu\u00e9 tal? \u00a1Bien!', ['L\u2019acteur dell\u2019anno \u00e9tait l\u00e0', 'Qu\u00e9 tal', 'Bien']),
 ('1. First item is No. 5 here. 2015 was good.', ['1 First item is No 5 here', '2015 was good']),
 ('it was good. my wife agreed! great!', ['it was good', 'my wife agreed', 'great']),
 ('ATHENS, Aug. 17 (Reuters) - It rained.', ['ATHENS Aug 17 Reuters  It rained']),
 ('VIENNA, Va. -- AT&T said Yahoo! is big.', ['VIENNA Va  AT&T said Yahoo is big']),
 ('She works at Borders Inc. (BGP). He left in Aug. We stayed.', ['She works at Borders Inc BGP', 'He left in Aug', 'We stayed']),
 ('It ended in 2015. Then it began.', ['It ended in 2015', 'Then it began']),
 ('show\u2014which I liked\u2014ended -- ok', ['show which I liked ended  ok']),
 ('Title line\n\nBody text here', ['Title line', 'Body text here']),
 ('one line\nwrapped here.', ['one line wrapped here']),
 ('\ub77c\uba74\uc744 \uba39\uc5c8\ub2e4. \ud31d\ucf58\uc740 3.5\uc810! \uc544\ubaa8\ub370\uc774\uac00 \ub9d0\ud588\ub2e4.', ['\ub77c\uba74\uc744 \uba39\uc5c8\ub2e4', '\ud31d\ucf58\uc740 3.5\uc810', '\uc544\ubaa8\ub370\uc774\uac00 \ub9d0\ud588\ub2e4']),
 ('\u6211\u559c\u6b22\u62c9\u9762\u3002\u7535\u5f71\u5f88\u597d\uff01', ['\u6211\u559c\u6b22\u62c9\u9762', '\u7535\u5f71\u5f88\u597d']),
 ('', []), (' \n ', []), ('\u2014', ['']),
]
bad = 0
for src, want in CASES:
    d = json.loads(run(src.encode(), '-c')); check(d, src); got = [' '.join(w['word'] for w in s['words']) for s in d['sentences']]
    if got != want: bad += 1; print('✖', repr(src), '\n   바람', want, '\n   나옴', got)
    assert json.loads(run(src.encode())) == d; same(d, src.encode())
A = {w['word']: (w['script'], w['case']) for s in json.loads(run('Ramen NASA iPhone \u00c9t\u00e9 I 3.5 \ub77c\uba74 iPhone\uc774 3\uac1c \u041c\u043e\u0441\u043a\u0432\u0430 \u30e9\u30fc\u30e1\u30f3 \u62c9\u9762 \U0001F35C \u2014 B2B'.encode(), '-c'))['sentences'] for w in s['words']}
W = {'Ramen': ('latin', 'title'), 'NASA': ('latin', 'upper'), 'iPhone': ('latin', 'mixed'), '\u00c9t\u00e9': ('latin', 'title'), 'I': ('latin', 'title'), '3.5': ('number', 'none'), '\ub77c\uba74': ('hangul', 'none'), 'iPhone\uc774': ('mixed', 'mixed'),
     '3\uac1c': ('hangul', 'none'), '\u041c\u043e\u0441\u043a\u0432\u0430': ('cyrillic', 'title'), '\u30e9\u30fc\u30e1\u30f3': ('kana', 'none'), '\u62c9\u9762': ('han', 'none'), '\U0001F35C': ('emoji', 'none'), '': ('symbol', 'none'), 'B2B': ('latin', 'upper')}
for k in W:
    if A.get(k) != W[k]: bad += 1; print('✖ 꼴', repr(k), W[k], A.get(k))
random.seed(1); P = list('ab AZ.,!?"\'()-\n\r\t 019\\/+#:;{}<%') + ['\u2014', '\u2026', '\u3002', '\uac00', '\u62c9', '\u00e9', '\U0001F35C', '\u200d', '\u0301', '...', '\u00a0', 'Mr.', 'U.S.', '\x01', '\ufeff', '\u3000', '\u0085']
L = [''.join(random.choice(P) for _ in range(random.randrange(60))) for _ in range(300)]
for x in L: d = json.loads(run(x.encode(), '-c')); check(d, x); same(d, x.encode())
for _ in range(300):
    b = bytes(random.randrange(1, 256) for _ in range(random.randrange(40))); same(json.loads(run(b, '-c')), b)
ls = ['A b. C d!', '', '\ub77c\uba74 \uc88b\ub2e4'] ; o = run('\n'.join(ls).encode(), '-l').decode().split('\n')[:-1]; assert [json.loads(x)['text'] for x in o] == [x for x in ls if x]
for f in sys.argv[2:]:
    b = open(f, 'rb').read(); d = json.loads(run(b, '-c')); check(d, d['text']); print(f, '문장', len(d['sentences']), '어절', sum(len(s['words']) for s in d['sentences']))
print('✖ %d개 틀림' % bad if bad else '문장 JSON 추출기: 통과 (글 %d · 무작위 600)' % len(CASES)); sys.exit(bad > 0)
