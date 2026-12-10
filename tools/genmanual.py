#!/usr/bin/env python3
# 사람용 가이드 두 파일 만들기
#   python3 tools/genmanual.py
#   → docs/guide/ide-guide.md       = docs/guide/src/ide.md (IDE 사용법)
#   → docs/guide/code-reference.md  = docs/guide/src/code.md (언어 기본) + editor/native/docs/ko/*.jbl 를 표로 바꾼 것
#   @@VER@@ = win/version.h 의 JDH_VERSION
#   설명서 → 표 규칙: "// ── 소제목 ──" = 갈래 · "//   " 바로 뒤 글자 = 새 줄 (코드면 명령 칸 · 한글로 시작하면 설명만)
#                    더 깊이 들여 쓴 줄 · "·" 로 시작하는 줄 = 앞 줄 설명에 이어 붙임 (<br>)
import os, re

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
docs = os.path.join(root, 'editor', 'native', 'docs', 'ko')
gdir = os.path.join(root, 'docs', 'guide')
ORDER = ['jawbreaker', 'Zerver', 'Store', 'Locmitt', 'PageJaw', 'DisPlayer', 'obJector', 'colliders', 'Canvas', 'Magellan',
         'soundMaster', 'SeongBin', 'YunMint', 'jook', 'wakppuBall', 'KefRame', 'Fluwery', 'SteamFunk', 'Terra', 'optix', 'GLManager']

def read(p):
    with open(p, encoding='utf-8') as f: return f.read()
def write(name, text):
    p = os.path.join(gdir, name)
    with open(p, 'w', encoding='utf-8', newline='\n') as f: f.write(text.rstrip('\n') + '\n')
    return p

ver = re.search(r'#define\s+JDH_VERSION\s+"([^"]+)"', read(os.path.join(root, 'win', 'version.h')))
ver = ver.group(1) if ver else '?'

SEC = re.compile(r'^──\s*(.*?)\s*─*$')
CODE = re.compile(r'^[A-Za-z_\[\]"%<(]')   # 코드처럼 시작하는 줄 (한글 · 기호로 시작하면 설명)
def cell(t): return t.replace('|', '\\|').strip()
def code(t): return '`' + t.replace('`', "'").replace('|', '\\|').strip() + '`'

def parse(text):
    """→ (머리말 줄들, [(갈래, [메모], [[명령, 설명]])])"""
    intro, secs, cur = [], [], None
    for raw in text.splitlines():
        if not raw.startswith('//'): continue
        body = raw[2:]
        s = body.strip()
        if not s: continue
        m = SEC.match(s)
        if m: cur = [m.group(1) or '', [], []]; secs.append(cur); continue
        if cur is None: intro.append(s); continue
        ind = len(body) - len(body.lstrip(' '))
        rows = cur[2]
        if rows and (ind > 4 or s.startswith(('·', '(', '→', '-'))):   # 이어지는 줄
            rows[-1][1] = (rows[-1][1] + '<br>' if rows[-1][1] else '') + cell(s); continue
        if not CODE.match(s):                                               # 설명 줄
            if rows: rows.append(['', cell(s)])
            else: cur[1].append(s)
            continue
        first = re.split(r'\s{2,}', s, maxsplit=1)[0]
        if ';' in first: k = s.index(';'); sig, desc = s[:k + 1], s[k + 1:]
        else:
            p = re.split(r'\s{2,}', s, maxsplit=1); sig, desc = p[0], p[1] if len(p) > 1 else ''
        rows.append([sig.strip(), cell(desc)])
    return intro, secs

names = [n for n in ORDER if os.path.exists(os.path.join(docs, n + '.jbl'))]
names += sorted(f[:-4] for f in os.listdir(docs) if f.endswith('.jbl') and f[:-4] not in names)

out = [read(os.path.join(gdir, 'src', 'code.md')).replace('@@VER@@', ver).rstrip('\n'), '', '---', '',
       '## 2. 라이브러리별 명령 · 함수 · 값', '',
       '> JawBreaker Dev. 의 「내장 설명서」 (한국어) 를 표로 옮긴 것입니다. 칸 안의 줄바꿈은 원문의 이어지는 설명입니다.', '',
       '| # | 라이브러리 | 한 줄 설명 |', '|---|---|---|']
parsed = {n: parse(read(os.path.join(docs, n + '.jbl'))) for n in names}
for i, n in enumerate(names, 1):
    intro = parsed[n][0]
    first = intro[0].split('—', 1)[1].strip() if intro and '—' in intro[0] else (intro[0] if intro else '')
    first = re.sub(r'\s*\(읽기 전용 설명서\)|\s*·?\s*읽기 전용 설명서\s*·?', ' ', first).replace('()', '')
    first = re.sub(r'\(\s+', '(', first)
    first = re.sub(r'\s{2,}', ' ', first).strip(' ·')
    out.append('| 2.%d | %s | %s |' % (i, n, cell(first)))
out.append('')
nrow = 0
for i, n in enumerate(names, 1):
    intro, secs = parsed[n]
    out += ['### 2.%d %s' % (i, n), '']
    out += ['> ' + l for l in intro] + ([''] if intro else [])
    for title, notes, rows in secs:
        if not notes and not rows: continue
        out += ['#### %s' % (title or '—'), '']
        out += ['- ' + x for x in notes] + ([''] if notes else [])
        if rows:
            out += ['| 명령 · 함수 · 값 | 설명 |', '|---|---|']
            for sig, desc in rows: out.append('| %s | %s |' % (code(sig) if sig else '', desc)); nrow += 1
            out.append('')

ide = read(os.path.join(gdir, 'src', 'ide.md')).replace('@@VER@@', ver)
p1 = write('ide-guide.md', ide)
p2 = write('code-reference.md', '\n'.join(out))
for p in (p1, p2): print('%s (%d 바이트)' % (os.path.relpath(p, root), os.path.getsize(p)))
print('표 %d 줄 · 라이브러리 %d 개 · 판 %s' % (nrow, len(names), ver))
