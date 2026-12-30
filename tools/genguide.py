#!/usr/bin/env python3
# 바이브코딩용 IDE 가이드 한 파일 만들기
#   python3 tools/genguide.py   → docs/ai/jawbreaker-guide.md
#   앞부분 = docs/ai/head.md (@@A@@ · @@B@@ = docs/ai/sample-2d.jb · sample-3d.jb) · 부록 = editor/native/docs/ko/*.jbl 전문 (Dev. 의 설명서 순서)
import os, re

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ai = os.path.join(root, 'docs', 'ai')
docs = os.path.join(root, 'editor', 'native', 'docs', 'ko')
ORDER = ['jawbreaker', 'Zerver', 'Store', 'Neuron', 'NeuronPlus', 'NeuronPP', 'advMath', 'Graphite', 'Locmitt', 'DisPlayer', 'obJector', 'colliders', 'Canvas', 'Magellan',
         'soundMaster', 'SeongBin', 'YunMint', 'jook', 'wakppuBall', 'Fluwery', 'SteamFunk', 'GLManager']

def read(p):
    with open(p, encoding='utf-8') as f: return f.read()

head = read(os.path.join(ai, 'head.md'))
head = head.replace('@@A@@', read(os.path.join(ai, 'sample-2d.jb')).rstrip('\n'))
head = head.replace('@@B@@', read(os.path.join(ai, 'sample-3d.jb')).rstrip('\n'))
ver = re.search(r'#define\s+JDH_VERSION\s+"([^"]+)"', read(os.path.join(root, 'win', 'version.h')))

names = [n for n in ORDER if os.path.exists(os.path.join(docs, n + '.jbl'))]
names += sorted(f[:-4] for f in os.listdir(docs) if f.endswith('.jbl') and f[:-4] not in names)
out = [head.rstrip('\n'), '', '부록 목차: ' + ' · '.join(names), '']
for n in names:
    out += ['## 부록 · %s' % n, '', '```jb', read(os.path.join(docs, n + '.jbl')).rstrip('\n'), '```', '']
dst = os.path.join(ai, 'jawbreaker-guide.md')
with open(dst, 'w', encoding='utf-8', newline='\n') as f: f.write('\n'.join(out))
print('%s (%d 바이트 · 부록 %d 개 · 저장소 판 %s)' % (os.path.relpath(dst, root), os.path.getsize(dst), len(names), ver.group(1) if ver else '?'))
