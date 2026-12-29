#!/usr/bin/env python3
# 사이트 설명서 만들기 (Snacks Found. · site/docs/)
#   python3 tools/gensite.py
#   docs/site/manual.md       → site/docs/index.html          (설명서)
#   docs/site/vibe-coding.md  → site/docs/vibe-coding.html    (AI 바이브코딩 가이드)
#   editor/native/docs/en/*.jbl → site/docs/reference/<이름>.html  (라이브러리 레퍼런스 · Dev. 내장 설명서와 같은 글)
#   docs/ai/head-en.md + 영어 레퍼런스 → site/docs/jawbreaker-ai-guide.md   (AI 에 붙여 넣는 파일 · 영어)
#   docs/ai/jawbreaker-guide.md (genguide.py)  → site/docs/jawbreaker-ai-guide-ko.md
#   site/**/*.html 모두 → canonical · og:url 태그 + site/sitemap.xml (검색 엔진용 · 손으로 쓴 쪽도 포함)
# 글은 docs/site/*.md 를 고치고 이 스크립트를 다시 돌리면 됨 (Markdown: ## 제목 · 문단 · - 목록 · 1. 목록 · 표 · ``` 코드 · `code` · **굵게** · [글](주소) · < 로 시작하는 줄은 HTML 그대로)
import html, os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'docs', 'site')
AI = os.path.join(ROOT, 'docs', 'ai')
JBL = os.path.join(ROOT, 'editor', 'native', 'docs', 'en')
OUT = os.path.join(ROOT, 'site', 'docs')
ORDER = ['jawbreaker', 'DisPlayer', 'obJector', 'colliders', 'Canvas', 'Magellan', 'soundMaster', 'SeongBin', 'YunMint',
         'jook', 'Terra', 'optix', 'wakppuBall', 'Fluwery', 'SteamFunk', 'GLManager', 'KefRame', 'PageJaw', 'Zerver', 'Store', 'Neuron', 'NeuronPlus', 'NeuronPP', 'advMath', 'Graphite', 'Locmitt']


def read(p):
    with open(p, encoding='utf-8') as f:
        return f.read()


def write(p, s):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w', encoding='utf-8', newline='\n') as f:
        f.write(s)


SITE_URL = 'https://yeongdukdaegae.github.io/JBH/'


def seo():
    """site/ 의 모든 .html 에 canonical · og:url (주소 = index.html 이면 폴더) + sitemap.xml — 여러 번 돌려도 같음"""
    base = os.path.join(ROOT, 'site')
    urls = []
    for d, _, fs in os.walk(base):
        for f in sorted(fs):
            if not f.endswith('.html'):
                continue
            path = os.path.join(d, f)
            rel = os.path.relpath(path, base).replace(os.sep, '/')
            url = SITE_URL + (rel[:-len('index.html')] if rel.endswith('index.html') else rel)
            s = read(path)
            if '<head>' not in s:
                continue
            s = re.sub(r'\n<link rel="canonical" href="[^"]*">', '', s)
            s = re.sub(r'\n<meta property="og:url" content="[^"]*">', '', s)
            tag = '\n<link rel="canonical" href="%s">\n<meta property="og:url" content="%s">' % (url, url)
            m = re.search(r'<meta property="og:site_name"[^>]*>', s) or re.search(r'<meta name="viewport"[^>]*>', s)
            s = s[:m.end()] + tag + s[m.end():]
            write(path, s)
            urls.append(url)
    order = lambda u: (u.count('/'), u != SITE_URL, u)
    xml = ['<?xml version="1.0" encoding="UTF-8"?>', '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">']
    xml += ['  <url><loc>%s</loc></url>' % u for u in sorted(urls, key=order)]
    write(os.path.join(base, 'sitemap.xml'), '\n'.join(xml + ['</urlset>', '']))
    return len(urls)


def libs():
    have = [n for n in ORDER if os.path.exists(os.path.join(JBL, n + '.jbl'))]
    return have + sorted(f[:-4] for f in os.listdir(JBL) if f.endswith('.jbl') and f[:-4] not in have)


VERSION = re.search(r'#define\s+JDH_VERSION\s+"([^"]+)"', read(os.path.join(ROOT, 'win', 'version.h'))).group(1)

# ---------- JawBreaker 코드 색 (사이트 소개 페이지와 같은 색) ----------
KW = {'Use', 'call', 'var', 'run', 'func', 'if', 'else', 'loop', 'for', 'and', 'or', 'not', 'xor', 'nand', 'nor', 'Type', 'Lib', 'id',
      'parent', 'public', 'private', 'save', 'as', 'to', 'belongClass', 'belongObj', 'isCloned', 'setCore', 'setMultiCore', 'setVirtualCore', 'ref'}
TY = {'int', 'float', 'string', 'bit', 'list', 'compound', 'matrix', 'data', 'double'}
CTL = {'returnVal', 'return', 'break', 'true', 'false'}
TOK = re.compile(r'(//[^\n]*)|("(?:[^"\\\n]|\\.)*")|(\b\d+(?:\.\d+)?\b)|(\b[A-Za-z_]\w*\b)|(.)', re.S)


def hl(code, ref=False):
    """ref = 레퍼런스 글 (설명이 섞임) → 명령 · 문자열만 색칠"""
    out = []
    prev_dot = False
    for m in TOK.finditer(code):
        c, s, n, w, o = m.groups()
        if c is not None:
            out.append('<span class="c">%s</span>' % html.escape(c))
        elif s is not None:
            out.append('<span class="s">%s</span>' % html.escape(s))
        elif n is not None:
            out.append(n if ref else '<span class="n">%s</span>' % n)
        elif w is not None:
            nxt = code[m.end():m.end() + 1]
            if prev_dot:
                out.append('<span class="f">%s</span>' % w)
            elif ref:
                out.append('<span class="a">%s</span>' % w if nxt == '.' and w != 'obj' and code[m.end():m.end() + 2] != '. ' else html.escape(w))
            elif w in KW:
                out.append('<span class="k">%s</span>' % w)
            elif w in TY:
                out.append('<span class="t">%s</span>' % w)
            elif w in CTL:
                out.append('<span class="r">%s</span>' % w)
            elif nxt == '.' and w != 'obj':
                out.append('<span class="a">%s</span>' % w)
            else:
                out.append(html.escape(w))
        else:
            out.append(html.escape(o))
        prev_dot = o == '.'
    return ''.join(out)


# ---------- 작은 Markdown ----------
CKW = set('static const void int char double float unsigned long short struct enum typedef return if else for while do break continue switch case default sizeof include define'.split())
def hlc(code):
    """C · JSON 코드 블록 색 (주석 · 글자 · 숫자 · 예약어 · 매크로)"""
    out = []
    for m in re.finditer(r'//[^\n]*|/\*.*?\*/|L?"(?:\\.|[^"\\])*"|#\s*\w+|\b\d+(?:\.\d+)?\b|\b[A-Za-z_]\w*\b|.', code, re.S):
        t = m.group(0); e = html.escape(t)
        if t.startswith(('//', '/*')): out.append('<span class="c">%s</span>' % e)
        elif t.startswith(('"', 'L"')): out.append('<span class="s">%s</span>' % e)
        elif t.startswith('#'): out.append('<span class="k">%s</span>' % e)
        elif t[0].isdigit(): out.append('<span class="n">%s</span>' % e)
        elif t in CKW or t in ('true', 'false', 'null'): out.append('<span class="k">%s</span>' % e)
        elif re.match(r'JDH_[A-Z_]+$', t): out.append('<span class="f">%s</span>' % e)
        else: out.append(e)
    return ''.join(out)


def slug(t):
    t = re.sub(r'<[^>]+>', '', t)
    return re.sub(r'[^a-z0-9]+', '-', t.lower()).strip('-')


def inline(t):
    codes = []

    def keep(m):
        codes.append('<code>%s</code>' % html.escape(m.group(1)))
        return '\x00%d\x00' % (len(codes) - 1)

    t = re.sub(r'`([^`]+)`', keep, t)          # 코드는 먼저 빼 두었다가 마지막에 넣음 (굵게 안의 코드도 됨)
    t = html.escape(t, quote=False)
    t = re.sub(r'\*\*(.+?)\*\*', r'<b>\1</b>', t)
    t = re.sub(r'\[([^\]]+)\]\(([^)\s]+)\)', lambda m: '<a href="%s">%s</a>' % (m.group(2), m.group(1)), t)
    return re.sub('\x00(\\d+)\x00', lambda m: codes[int(m.group(1))], t)


def md(text):
    lines = text.split('\n')
    out, toc, i = [], [], 0
    para = []

    def flush():
        if para:
            out.append('<p>%s</p>' % inline(' '.join(para)))
            para.clear()

    while i < len(lines):
        ln = lines[i]
        if ln.startswith('```'):
            flush()
            lang = ln[3:].strip()
            buf = []
            i += 1
            while i < len(lines) and not lines[i].startswith('```'):
                buf.append(lines[i])
                i += 1
            code = '\n'.join(buf)
            body = hl(code) if lang == 'jb' else hlc(code) if lang in ('c', 'json') else html.escape(code)
            out.append('<pre class="code%s"><code>%s</code></pre>' % (' jb' if lang == 'jb' else '', body))
        elif re.match(r'#{2,3} ', ln):
            flush()
            lv = 2 if ln.startswith('## ') else 3
            t = ln[lv + 1:].strip()
            sid = slug(t)
            out.append('<h%d id="%s">%s</h%d>' % (lv, sid, inline(t), lv))
            if lv == 2:
                toc.append((sid, re.sub(r'<[^>]+>', '', inline(t))))
        elif ln.startswith('<'):
            flush()
            m = re.match(r'<h2 id="([^"]+)">(.*?)</h2>', ln)
            if m:
                toc.append((m.group(1), m.group(2)))
            out.append(ln)
        elif ln.startswith('|'):
            flush()
            rows = []
            while i < len(lines) and lines[i].startswith('|'):
                cells = re.split(r'(?<!\\)\|', lines[i].strip()[1:-1])
                rows.append([c.strip().replace('\\|', '|') for c in cells])
                i += 1
            i -= 1
            head, body = rows[0], [r for r in rows[2:]]
            t = ['<div class="tbl"><table><thead><tr>%s</tr></thead><tbody>' % ''.join('<th>%s</th>' % inline(c) for c in head)]
            t += ['<tr>%s</tr>' % ''.join('<td>%s</td>' % inline(c) for c in r) for r in body]
            out.append(''.join(t) + '</tbody></table></div>')
        elif re.match(r'(- |\d+\. )', ln):
            flush()
            ordered = not ln.startswith('- ')
            items = []
            while i < len(lines) and re.match(r'(- |\d+\. |   )', lines[i]) and lines[i].strip():
                if re.match(r'(- |\d+\. )', lines[i]):
                    items.append(re.sub(r'^(- |\d+\. )', '', lines[i]))
                else:
                    items[-1] += ' ' + lines[i].strip()
                i += 1
            i -= 1
            tag = 'ol' if ordered else 'ul'
            out.append('<%s>%s</%s>' % (tag, ''.join('<li>%s</li>' % inline(x) for x in items), tag))
        elif not ln.strip():
            flush()
        else:
            para.append(ln.strip())
        i += 1
    flush()
    return '\n'.join(out), toc


def front(text):
    meta = {}
    if text.startswith('---\n'):
        end = text.index('\n---\n', 4)
        for ln in text[4:end].split('\n'):
            k, _, v = ln.partition(':')
            meta[k.strip()] = v.strip()
        text = text[end + 5:]
    return meta, text


# ---------- 틀 ----------
JAW_SVG = '<svg class="mono" viewBox="0 0 256 256" aria-hidden="true"><rect width="256" height="256" rx="56" fill="#000"/><circle cx="128" cy="128" r="96.8" fill="none" stroke="#255ff5" stroke-width="34.4"/><circle cx="185" cy="48.2" r="16.9" fill="#fff"/></svg>'
SOON_SVG = '<svg viewBox="0 0 64 64" aria-hidden="true"><rect x="2" y="2" width="60" height="60" rx="13" fill="none" stroke="currentColor" stroke-width="3" stroke-dasharray="6 6"/><text x="32" y="42" text-anchor="middle" font-family="ui-monospace,Consolas,monospace" font-weight="700" font-size="28" fill="currentColor">?</text></svg>'
FOUND_SVG = '<svg viewBox="0 0 64 64" aria-hidden="true"><rect width="64" height="64" rx="14" fill="#111"/><path d="M32 32H51A19 19 0 1 1 32 13Z" fill="#fff"/></svg>'
FAVICON = "data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 256 256'%3E%3Crect width='256' height='256' rx='56' fill='%23000'/%3E%3Ccircle cx='128' cy='128' r='96.8' fill='none' stroke='%23255ff5' stroke-width='34.4'/%3E%3Ccircle cx='185' cy='48.2' r='16.9' fill='%23fff'/%3E%3C/svg%3E"


def page(title, desc, up, active, kicker, h1, lede, side, body, tabs_on=True, tail=''):
    """up = 사이트 뿌리까지 (../ · ../../) · active = manual | ai | ref | ext · tabs_on = 설명서 탭 줄 · tail = 맨 끝 스크립트"""
    d = up + 'docs/'
    tabs = [('manual', d, 'Manual'), ('ai', d + 'vibe-coding.html', 'AI vibe coding'), ('ref', d + 'reference/', 'Library reference')]
    tabhtml = ''.join('<a href="%s"%s>%s</a>' % (h, ' aria-current="page"' if k == active else '', t) for k, h, t in tabs)
    tabbar = f'<nav class="tabs" aria-label="Docs"><div class="in">{tabhtml}<span class="ver">v{VERSION}</span></div></nav>' if tabs_on else ''
    return f'''<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{html.escape(title)}</title>
<meta name="description" content="{html.escape(desc)}">
<meta name="theme-color" content="#0e0e10">
<meta property="og:type" content="website">
<meta property="og:site_name" content="Snacks Found.">
<meta property="og:title" content="{html.escape(title)}">
<meta property="og:description" content="{html.escape(desc)}">
<meta property="og:image" content="https://yeongdukdaegae.github.io/JBH/img/og-jawbreaker.png">
<meta property="og:image:width" content="1200">
<meta property="og:image:height" content="630">
<meta name="twitter:card" content="summary_large_image">
<meta name="twitter:image" content="https://yeongdukdaegae.github.io/JBH/img/og-jawbreaker.png">
<link rel="icon" href="{FAVICON}">
<link rel="stylesheet" href="{d}docs.css">
<!-- 만든 곳: tools/gensite.py (글 원본: docs/site/*.md · editor/native/docs/en/*.jbl) · 이 파일을 직접 고치지 말 것 -->
</head>
<body>
<header>
  <div class="in">
    <a class="found" href="{up}" aria-label="Snacks Found. home">{FOUND_SVG}<span data-t="common.brand">Snacks Found.</span></a>
    <nav class="products" aria-label="Products">
      <span class="label" data-t="common.products">Products</span>
      <a href="{up}jawbreaker/" aria-current="page">{JAW_SVG}<span data-t="common.jawbreaker">JawBreaker</span></a>
      <a href="{up}#coming-soon">{SOON_SVG}<span data-t="common.comingSoon">Coming soon</span></a>
    </nav>
  </div>
</header>
{tabbar}
<div class="page">
  <aside class="side">{side}</aside>
  <main>
    <div class="top">
      <div class="kicker">{html.escape(kicker)}</div>
      <h1>{h1}</h1>
      <p class="lede">{lede}</p>
    </div>
{body}
  </main>
</div>
<footer>
  <div class="in">
    <span data-t="common.footer">© 2026 Snacks Found. — the foundation behind JawBreaker and what comes next.</span>
    <a href="https://github.com/yeongdukdaegae/JBH" data-t="common.github">GitHub</a>
  </div>
</footer>
<script src="{up}menu.js"></script>
<script src="{up}i18n.js"></script>{tail}
</body>
</html>
'''


def toc_html(toc, extra=''):
    return '<div class="toc"><b>On this page</b>' + ''.join('<a href="#%s">%s</a>' % (a, t) for a, t in toc) + '</div>' + extra


# ---------- 설명서 · AI 가이드 ----------
def build_md(name, out, active):
    meta, text = front(read(os.path.join(SRC, name)))
    body, toc = md(text)
    write(os.path.join(OUT, out), page(meta['title'] + ' · Snacks Found.', meta.get('lede', ''), '../', active,
                                       meta.get('kicker', ''), html.escape(meta['title']), inline(meta.get('lede', '')), toc_html(toc), body))


# ---------- 라이브러리 레퍼런스 (.jbl → HTML) ----------
SEC = re.compile(r'^──\s*(.*?)\s*─*$')


# ---------- 레퍼런스 글 → 표 (명령 | 설명) ----------
#   .jbl 한 줄 = "명령   설명" (두 칸 이상 띄움) · 설명 칸 아래로 들여 쓴 줄 · 「·」 로 시작하는 줄 = 앞 줄 설명에 이어짐
#   설명이 거의 없는 덩어리 (예제 프로그램) 는 코드 칸 그대로
VER_TAG = re.compile(r'\((\d+\.\d+\.\d+[a-z]?)\)')


def desc_html(t):
    """설명 글: 명령 이름 · 문자열 · 판 번호를 색칠 (설명 안의 [..] · 기호는 그대로)"""
    out = []
    for m in re.finditer(r'("(?:[^"\\]|\\.)*")|(\b[a-zA-Z_]\w*\.[a-zA-Z_]\w*(?:\([^()]*\))?)|(\(\d+\.\d+\.\d+[a-z]?\))|([^"]+?(?=["]|\b[a-zA-Z_]\w*\.[a-zA-Z_]|\(\d+\.\d+\.\d+|$))', t):
        st, cmd, ver, plain = m.groups()
        if st:
            out.append('<span class="s">%s</span>' % html.escape(st))
        elif cmd:
            if re.match(r'^(e\.g|i\.e)\b', cmd) or re.match(r'^\w+\.(jb|jbl|jbx|jbs|png|json|ttf|ico|wav|mp3|obj|glb|gltf|exe|html|apk|c|py|js|txt|md)\b', cmd):
                out.append(html.escape(cmd))
            else:
                out.append('<code class="cmd">%s</code>' % hl(cmd))
        elif ver:
            out.append('<span class="ver">%s</span>' % html.escape(ver[1:-1]))
        elif plain:
            out.append(html.escape(plain))
    return ''.join(out)


def looks_code(t):
    t = t.strip()
    if ' — ' in t or t.startswith(('e.g', '※', '(', '·')):
        return False
    return bool(re.search(r'[;{}]\s*$|^\w+\.\w+\(|^(Use|var|run|func|Lib|Type|if|loop)\b|\w\(.*\)', t))


def ref_block(txt):
    lines = txt.split('\n')
    rows = []          # [code, [desc lines], desc_col] · code None = 한 줄 글
    for ln in lines:
        if not ln.strip():
            continue
        ind = len(ln) - len(ln.lstrip(' '))
        body = ln.strip()
        prev = rows[-1] if rows else None
        cont = prev is not None and (body.startswith('·') or (prev[2] and ind >= prev[2] - 3) or (prev[0] is not None and ind > prev[3] + 1 and (not looks_code(body) or (not prev[1] and not re.match(r'^\w+\.\w+', body)))))
        if cont:
            prev[1].append(body)
            continue
        m = re.match(r'^(.*?\S)\s{2,}(\S.*)$', body)
        if not (m and looks_code(m.group(1))):          # 한 칸만 띄운 설명: 「명령; 설명…」
            m = re.match(r'^(.*?[;}])\s+([a-z(\u00b7][^;]*.*)$', body)
            if m and (not looks_code(m.group(1)) or re.match(r'^[a-z]+\.[a-zA-Z]+\(', m.group(2))):
                m = None
        if m and looks_code(m.group(1)):
            rows.append([m.group(1), [m.group(2)], ind + body.index(m.group(2)), ind])
        elif looks_code(body):
            rows.append([body, [], 0, ind])
        else:
            rows.append([None, [body], 0, ind])
    coded = sum(1 for r in rows if r[0] is not None and r[1])
    if not rows or coded < max(1, len(rows) // 3):
        return '<pre class="code"><code>%s</code></pre>' % hl(txt)          # 예제 · 글 덩어리
    out = ['<div class="tbl reft"><table><tbody>']
    for code, desc, _, _ in rows:
        d = '<br>'.join(desc_html(x) for x in desc)
        if code is None:
            out.append('<tr class="txt"><td colspan="2">%s</td></tr>' % d)
        else:
            out.append('<tr><td class="cc"><code>%s</code></td><td>%s</td></tr>' % (hl(code), d))
    out.append('</tbody></table></div>')
    return ''.join(out)


def build_ref():
    names = libs()
    for n in names:
        raw = read(os.path.join(JBL, n + '.jbl')).rstrip('\n').split('\n')
        lines = [re.sub(r'^// ?', '', l) for l in raw]
        first = lines[0]
        lede = first.split('—', 1)[1].strip() if '—' in first else ''
        blocks, cur, secs = [], [], []
        title = None

        def close():
            while cur and not cur[-1].strip():
                cur.pop()
            while cur and not cur[0].strip():
                cur.pop(0)
            if cur or title:
                blocks.append((title, '\n'.join(cur)))

        for l in lines[1:]:
            m = SEC.match(l.strip())
            if m:
                close()
                cur = []
                title = m.group(1).strip()
            else:
                cur.append(l)
        close()
        body = []
        for t, txt in blocks:
            if t:
                sid = slug(t) or 'section'
                secs.append((sid, t))
                body.append('<h2 id="%s">%s</h2>' % (sid, html.escape(t)))
            if txt.strip():
                body.append(ref_block(txt))
        side = toc_html(secs) + '<div class="toc"><b><a class="all" href="./">All libraries</a></b>' + ''.join(
            '<a href="%s.html"%s>%s</a>' % (x, ' aria-current="page"' if x == n else '', x) for x in names) + '</div>'
        note = '<p class="note">The same text as the built-in reference in JawBreaker Dev. %s. <a href="./">All libraries</a></p>' % VERSION
        write(os.path.join(OUT, 'reference', n + '.html'),
              page('%s reference · JawBreaker' % n, lede or ('%s library reference' % n), '../../', 'ref',
                   'Library reference · JawBreaker %s' % VERSION, '<code>%s</code>' % html.escape(n), html.escape(lede), side,
                   note + '\n' + '\n'.join(body)))
    return names


# ---------- 레퍼런스 첫 페이지 (site/docs/reference/index.html) ----------
GROUPS = [
    ('Core', [('jawbreaker', 'the language, maths, text, JSON, time, keys', '')]),
    ('2D', [('DisPlayer', '2D screen, objects, text, movement', ''), ('colliders', '2D physics and collisions', 'DisPlayer'),
            ('SeongBin', '2D camera', 'Canvas')]),
    ('3D', [('obJector', '3D screen, shapes, models, light, camera', ''), ('YunMint', '3D camera', 'obJector'), ('jook', '3D physics', 'obJector'),
            ('Terra', 'terrain, open worlds, seas, lakes, clouds', 'obJector, jook'), ('optix', 'lights, shadows, glass, metal', 'obJector'),
            ('GLManager', 'draw 3D on the GPU', '')]),
    ('Simulation and animation', [('wakppuBall', 'soft bodies, breaking, bending', 'DisPlayer or obJector'), ('Fluwery', '3D liquids', 'obJector, jook'),
            ('SteamFunk', 'gas, smoke, wind', 'DisPlayer or obJector'), ('KefRame', 'keyframes, animation, bones', 'wakppuBall')]),
    ('Input, images and sound', [('Canvas', 'mouse, touch, buttons, scenes', 'DisPlayer or obJector'),
            ('Magellan', 'load images, textures, sounds, models, fonts', 'DisPlayer or obJector'), ('soundMaster', 'speakers, sound effects, 3D sound', 'Magellan')]),
    ('Network and data', [('Zerver', 'networking, servers, web APIs', ''), ('Store', 'key and value storage that survives restarts', ''),
            ('Locmitt', 'play together over LAN or a short code, no server', ''),
            ('Neuron', 'machine learning: CSV data, training, validation metrics, prediction', ''),
            ('NeuronPlus', 'language analysis: sentences and words into JWST, language, base form', ''),
            ('NeuronPP', 'sentence writing: learns from many sentences, writes new ones, builds one from a verb and two words', ''),
            ('advMath', 'renderless complex plane: points, maps, fields, fractals, polynomial roots', ''),
            ('Graphite', 'advMath graphs: plane window, grid, axes, zoom, vectors, function plots', '')]),
    ('Web pages', [('PageJaw', 'scrolling web pages', '')]),
]


def use_line(n):
    m = re.search(r'Use\s+%s\s+call\s+(\w+)\s*;' % re.escape(n), read(os.path.join(JBL, n + '.jbl')))
    return 'Use %s call %s;' % (n, m.group(1) if m else n.lower()[:3])


def build_ref_index():
    names, seen, body, toc = libs(), set(), [], []
    for g, items in GROUPS:
        items = [x for x in items if x[0] in names]
        seen |= {x[0] for x in items}
        if not items:
            continue
        sid = slug(g)
        toc.append((sid, g))
        body.append('<h2 id="%s">%s</h2><div class="libgrid">' % (sid, html.escape(g)))
        for n, what, parent in items:
            body.append('<a class="lib" href="%s.html"><b>%s</b><span>%s</span><code>%s</code>%s</a>' % (
                n, n, html.escape(what), html.escape(use_line(n)), '<em>needs %s</em>' % html.escape(parent) if parent else ''))
        body.append('</div>')
    rest = [n for n in names if n not in seen]
    if rest:
        toc.append(('other', 'Other'))
        body.append('<h2 id="other">Other</h2><div class="libgrid">' + ''.join(
            '<a class="lib" href="%s.html"><b>%s</b><code>%s</code></a>' % (n, n, html.escape(use_line(n))) for n in rest) + '</div>')
    intro = ('<p>Every command of every built-in library, with its arguments and what it does. It is the same text as the '
             'built-in reference in JawBreaker Dev. %s. For how to use the language and the editor, see the <a href="../">manual</a>.</p>'
             '<p>A library marked <em class="need">needs</em> must have its parent in the same file\'s <code>Use</code> lines too.</p>') % VERSION
    write(os.path.join(OUT, 'reference', 'index.html'),
          page('Library reference · JawBreaker', 'Every command of every built-in JawBreaker library.', '../../', 'ref',
               'Library reference · JawBreaker %s' % VERSION, 'Library reference',
               '%d built-in libraries. Pick one to see all of its commands.' % len(names), toc_html(toc), intro + '\n'.join(body)))


# ---------- AI 에 붙여 넣는 파일 ----------
def build_ai():
    head = read(os.path.join(AI, 'head-en.md'))
    head = head.replace('@@A@@', read(os.path.join(AI, 'sample-2d-en.jb')).rstrip('\n'))
    head = head.replace('@@B@@', read(os.path.join(AI, 'sample-3d-en.jb')).rstrip('\n'))
    names = libs()
    out = [head.rstrip('\n'), '', 'Appendix contents: ' + ' · '.join(names), '']
    for n in names:
        out += ['## Appendix · %s' % n, '', '```jb', read(os.path.join(JBL, n + '.jbl')).rstrip('\n'), '```', '']
    write(os.path.join(OUT, 'jawbreaker-ai-guide.md'), '\n'.join(out))
    subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'genguide.py')], check=True)
    write(os.path.join(OUT, 'jawbreaker-ai-guide-ko.md'), read(os.path.join(AI, 'jawbreaker-guide.md')))


if __name__ == '__main__':
    build_md('manual.md', 'index.html', 'manual')
    build_md('vibe-coding.md', 'vibe-coding.html', 'ai')
    n = build_ref()
    build_ref_index()
    build_ai()
    print('sitemap.xml: %d pages' % seo())
    print('site/docs: index.html · vibe-coding.html · reference/ %d · AI guides (JDH %s)' % (len(n), VERSION))
