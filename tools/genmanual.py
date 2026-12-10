#!/usr/bin/env python3
# 사람용 전체 가이드 한 파일 만들기
#   python3 tools/genmanual.py   → docs/guide/jawbreaker-dev-guide.md
#   앞부분 = docs/guide/head.md (@@VER@@ = win/version.h 의 JDH_VERSION)
#   16 장 = editor/native/docs/ko/*.jbl 에서 뽑은 변수 · 함수 · 명령 색인 · 17 장 = 그 설명서 전문 (Dev. 의 설명서 순서)
import os, re

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
docs = os.path.join(root, 'editor', 'native', 'docs', 'ko')
ORDER = ['jawbreaker', 'Zerver', 'Store', 'Locmitt', 'PageJaw', 'DisPlayer', 'obJector', 'colliders', 'Canvas', 'Magellan',
         'soundMaster', 'SeongBin', 'YunMint', 'jook', 'wakppuBall', 'KefRame', 'Fluwery', 'SteamFunk', 'Terra', 'optix', 'GLManager']

def read(p):
    with open(p, encoding='utf-8') as f: return f.read()

ver = re.search(r'#define\s+JDH_VERSION\s+"([^"]+)"', read(os.path.join(root, 'win', 'version.h')))
ver = ver.group(1) if ver else '?'
head = read(os.path.join(root, 'docs', 'guide', 'head.md')).replace('@@VER@@', ver)

names = [n for n in ORDER if os.path.exists(os.path.join(docs, n + '.jbl'))]
names += sorted(f[:-4] for f in os.listdir(docs) if f.endswith('.jbl') and f[:-4] not in names)

# 색인: 설명서의 "//   명령(…);   설명" 줄 · "//   식: …" 줄 · 소제목 "// ── … ──"
CMD = re.compile(r'^//\s{2,}((?:[A-Za-z_][\w]*\.)*[A-Za-z_][\w]*(?:\.<?[\w]+>?)*\s*\(.*?\)(?:\s*as\s*\(.*?\))?;?)(?:\s{2,}(.*))?$')
VAL = re.compile(r'^//\s{2,}([a-z]\w*\.[\w.<>]+)(?:\s{2,}(.*))?$')
SEC = re.compile(r'^//\s*──\s*(.*?)\s*─*\s*$')
def esc(t): return t.replace('|', '\\|').strip()

out = [head.rstrip('\n'), '', '---', '', '## 16. 변수 · 함수 · 명령 색인', '',
       '> 각 라이브러리 설명서에서 명령 · 함수 · 읽는 값 (변수) 줄을 뽑은 표입니다 (설명은 그 줄의 첫 설명). 자세한 규칙 · 예외는 17 장 전문을 보십시오.', '',
       '라이브러리: ' + ' · '.join(names), '']
total = 0
for n in names:
    rows, sec = [], ''
    for line in read(os.path.join(docs, n + '.jbl')).splitlines():
        m = SEC.match(line)
        if m and m.group(1): sec = m.group(1); continue
        v = VAL.match(line.rstrip())
        if v and not re.match(r'^예', sec):   # 값 · 변수 (괄호 없음): dis.displayX   설명
            rows.append((sec, v.group(1), (v.group(2) or '').strip())); continue
        m = CMD.match(line.rstrip())
        if not m: continue
        body = line.rstrip()[2:].strip()   # "//" 뒤
        first = re.split(r'\s{2,}', body, maxsplit=1)[0]
        if ';' in first:   # 명령 문장: 첫 ; 까지가 명령 · 뒤는 설명
            k = body.index(';'); sig, desc = body[:k + 1], body[k + 1:]
        else:              # 식 · 값: 빈칸 두 개 앞이 명령 · 뒤는 설명
            parts = re.split(r'\s{2,}', body, maxsplit=1); sig, desc = parts[0], parts[1] if len(parts) > 1 else ''
        sig = sig.strip()
        if sig.startswith(('Use ', 'var ', 'func ', 'if ', 'loop ', 'run')): continue
        if re.match(r'^예', sec): continue   # 예제 묶음은 색인에서 뺌 (17 장 전문에 있음)
        rows.append((sec, sig, desc.strip()))
    if not rows: continue
    total += len(rows)
    out += ['### 16.%d %s' % (names.index(n) + 1, n), '', '| 갈래 | 명령 · 함수 | 설명 |', '|---|---|---|']
    for s, sig, d in rows: out.append('| %s | `%s` | %s |' % (esc(s), sig.replace('`', "'").replace('|', '\\|'), esc(d)))
    out.append('')

out += ['---', '', '## 17. 내장 설명서 전문', '', '> JawBreaker Dev. 의 「내장 설명서」 와 같은 내용입니다 (한국어 · `editor/native/docs/ko`).', '']
for n in names:
    out += ['### 17 · %s' % n, '', '```jb', read(os.path.join(docs, n + '.jbl')).rstrip('\n'), '```', '']
dst = os.path.join(root, 'docs', 'guide', 'jawbreaker-dev-guide.md')
with open(dst, 'w', encoding='utf-8', newline='\n') as f: f.write('\n'.join(out) + '\n')
print('%s (%d 바이트 · 색인 %d 줄 · 설명서 %d 개 · 판 %s)' % (os.path.relpath(dst, root), os.path.getsize(dst), total, len(names), ver))
