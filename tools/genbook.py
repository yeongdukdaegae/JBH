#!/usr/bin/env python3
# 「Jaw 프로그래밍 가이드」 책 PDF 만들기
#   python3 tools/genbook.py          → docs/book/jaw-programming-guide.pdf
#   원고 = docs/book/src/*.md (머리말 · 1 ~ 4 부 · 부록) + 5 부 레퍼런스 = editor/native/docs/ko/*.jbl 을 표로
#   HTML → PDF = node tools/book_pdf.mjs (Playwright · Chromium) · 차례 쪽 번호는 두 번 그려 PDF 책갈피에서 읽음
#   필요: python markdown · pygments · pypdf · node playwright · 글꼴 나눔명조 · 나눔바른고딕 · JetBrains Mono (+ 나눔고딕코딩)
import os, re, sys, json, html, subprocess, datetime
import markdown
from pygments import highlight
from pygments.lexer import RegexLexer, bygroups, words
from pygments.token import Comment, Keyword, Name, String, Number, Operator, Punctuation, Text
from pygments.formatters import HtmlFormatter
from pygments.lexers import get_lexer_by_name

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'docs', 'book', 'src')
OUT = os.path.join(ROOT, 'docs', 'book')
BUILD = os.path.join(ROOT, 'build', 'book')
DOCS = os.path.join(ROOT, 'editor', 'native', 'docs', 'ko')
ORDER = ['jawbreaker', 'DisPlayer', 'colliders', 'Canvas', 'Magellan', 'soundMaster', 'SeongBin',
         'obJector', 'YunMint', 'jook', 'Terra', 'Fluwery', 'optix', 'GLManager',
         'wakppuBall', 'KefRame', 'SteamFunk', 'Zerver', 'Store', 'Locmitt', 'PageJaw']

def read(p):
    with open(p, encoding='utf-8') as f: return f.read()

VER = re.search(r'#define\s+JDH_VERSION\s+"([^"]+)"', read(os.path.join(ROOT, 'win', 'version.h'))).group(1)

# ---------- Jawbreaker 색칠 (runtime/src/lex.c 의 KW · TY) ----------
class JawLexer(RegexLexer):
    name = 'Jawbreaker'; aliases = ['jb', 'jaw']; flags = re.M
    tokens = {'root': [
        (r'//.*?$', Comment.Single),
        (r'/\*[\s\S]*?\*/', Comment.Multiline),
        (r'\[\[[^\]]*\]\]', String.Other),
        (r'"', String, 'str'),
        (r'\d+\.\d+|\d+', Number),
        (words(('Use', 'use', 'Lib', 'call', 'var', 'public', 'if', 'else', 'loop', 'while', 'run', 'func', 'Type',
                'true', 'false', 'as', 'save', 'to', 'for', 'parent', 'id', 'and', 'or', 'xor', 'nand', 'nor', 'not',
                'setCore', 'setMultiCore', 'setVirtualCore'), suffix=r'\b'), Keyword),
        (words(('int', 'float', 'double', 'string', 'bit', 'matrix', 'list', 'compound', 'data'), suffix=r'\b'), Keyword.Type),
        (r'\b(obj)(\.)', bygroups(Name.Builtin, Punctuation)),
        (r'\b([a-z][A-Za-z0-9_]*)(\.)(?=[A-Za-z_])', bygroups(Name.Namespace, Punctuation)),
        (r'\b(returnVal|return|break|print|log|wait|terminate|terminateThis|sendto|setup|deBug|goTo)\b', Name.Builtin),
        (r'\b[A-Z][A-Za-z0-9_]*\b', Name.Class),
        (r'\b[A-Za-z_][A-Za-z0-9_]*(?=\s*\()', Name.Function),
        (r'\b[A-Za-z_][A-Za-z0-9_]*\b', Name),
        (r'[+\-*/=<>!&|^%]+', Operator),
        (r'[\[\](){};,.:]', Punctuation),
        (r'\s+', Text),
        (r'.', Text)],
     'str': [(r'%%', String.Escape), (r'%[^%"\n]+%', String.Interpol), (r'[^"%]+', String), (r'%', String), (r'"', String, '#pop')]}

JAW = JawLexer()
FMT = HtmlFormatter(nowrap=True)
def hl(code, lang='jb'):
    lang = (lang or '').lower()
    lx = JAW if lang in ('jb', 'jaw', 'jbl', '') else None
    if lx is None:
        try: lx = get_lexer_by_name(lang)
        except Exception: lx = None
    body = highlight(code, lx, FMT) if lx else html.escape(code)
    short = ' short' if code.count('\n') < 28 else ''
    return '<pre class="code%s"><code>%s</code></pre>' % (short, body.rstrip('\n'))
def hl_inline(code):
    return '<code class="ic">%s</code>' % highlight(code, JAW, FMT).rstrip('\n')

# ---------- 원고 (Markdown) ----------
FENCE = re.compile(r'^```([A-Za-z0-9+_-]*)\n(.*?)\n```\s*$', re.S | re.M)
def md(text, base):
    text = text.replace('@@VER@@', VER)
    text = re.sub(r'^@@INCLUDE (\S+)@@\s*$', lambda m: '```jb\n' + read(os.path.join(base, m.group(1))).rstrip('\n') + '\n```', text, flags=re.M)
    holes = []
    def keep(h):
        holes.append(h); return '\n\n@@HOLE%d@@\n\n' % (len(holes) - 1)
    EXD = os.path.join(OUT, 'examples')
    def ex_code(n): return '```jb\n' + read(os.path.join(EXD, n, 'main.jb')).rstrip('\n') + '\n```'
    def console(arg):
        n, _, label = arg.partition('|')
        t = read(os.path.join(OUT, 'out', n + '.txt')).rstrip('\n')
        title = ('검사 결과' if n.startswith('err-') else '실행 결과') + ((' · ' + html.escape(label)) if label else '')
        return keep('<div class="console"><div class="ctitle">%s</div><pre>%s</pre></div>' % (title, html.escape(t)))
    def screen(arg):
        n, _, cap = arg.partition('|')
        import base64
        b64 = base64.b64encode(open(os.path.join(OUT, 'img', n + '.png'), 'rb').read()).decode()
        return keep('<figure class="screen"><img src="data:image/png;base64,%s"><figcaption>실행 화면 · %s</figcaption></figure>' % (b64, html.escape(cap)))
    text = re.sub(r'^@@RUN (\S+)@@\s*$', lambda m: ex_code(m.group(1)) + '\n\n@@CONSOLE ' + m.group(1) + '@@', text, flags=re.M)
    text = re.sub(r'^@@CODE (\S+)@@\s*$', lambda m: ex_code(m.group(1)), text, flags=re.M)
    text = re.sub(r'^@@FILE (\S+)@@\s*$', lambda m: read(os.path.join(EXD, m.group(1))).rstrip('\n'), text, flags=re.M)
    text = FENCE.sub(lambda m: keep(hl(m.group(2), m.group(1))), text)
    text = re.sub(r'^@@CONSOLE (.+?)@@\s*$', lambda m: console(m.group(1)), text, flags=re.M)
    text = re.sub(r'^@@SCREEN (.+?)@@\s*$', lambda m: screen(m.group(1)), text, flags=re.M)
    text = re.sub(r'^@@FIGURE (\S+)@@\s*$', lambda m: keep(FIGURES[m.group(1)]()), text, flags=re.M)
    out = markdown.markdown(text, extensions=['tables', 'attr_list'])
    out = re.sub(r'<p>@@HOLE(\d+)@@</p>', lambda m: holes[int(m.group(1))], out)
    out = re.sub(r'<blockquote>\s*<p><strong>(팁|주의)</strong>', lambda m: '<blockquote class="%s"><p><strong class="bl">%s</strong>' % ('tip' if m.group(1) == '팁' else 'warn', m.group(1)), out)
    return out

# ---------- 그림: 라이브러리 지도 (SVG) ----------
def fig_libmap():
    C = {'root': ('#1f4e79', '#fff'), 'free': ('#5b6270', '#fff'), 'both': ('#6b4fa0', '#fff'), 'd2': ('#2f7d4f', '#fff'), 'd3': ('#b8571e', '#fff')}
    W, H, NW, NH = 760, 500, 104, 30
    N = {}
    def node(n, x, y, k): N[n] = (x, y, k)
    node('DisPlayer', 230, 40, 'root'); node('obJector', 560, 40, 'root')
    row2 = [('colliders', 'd2'), ('Canvas', 'both'), ('Magellan', 'both'), ('SteamFunk', 'both'), ('wakppuBall', 'both'), ('YunMint', 'd3'), ('jook', 'd3'), ('optix', 'd3')]
    for i, (n, k) in enumerate(row2): node(n, 62 + i * 91, 150, k)
    node('SeongBin', 153, 255, 'd2'); node('soundMaster', 244, 255, 'both'); node('KefRame', 426, 255, 'both')
    node('Terra', 590, 255, 'd3'); node('Fluwery', 700, 255, 'd3')
    for i, n in enumerate(['jawbreaker', 'Zerver', 'Store', 'Locmitt', 'PageJaw', 'GLManager']): node(n, 90 + i * 116, 395, 'free')
    E = [('DisPlayer', c) for c in ['colliders', 'Canvas', 'Magellan', 'SteamFunk', 'wakppuBall']] + \
        [('obJector', c) for c in ['Canvas', 'Magellan', 'SteamFunk', 'wakppuBall', 'YunMint', 'jook', 'optix']] + \
        [('Canvas', 'SeongBin'), ('Magellan', 'soundMaster'), ('wakppuBall', 'KefRame'), ('jook', 'Terra'), ('jook', 'Fluwery')]
    o = ['<svg class="fig" viewBox="0 0 %d %d" xmlns="http://www.w3.org/2000/svg">' % (W, H),
         '<defs><marker id="ar" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" markerHeight="6" orient="auto"><path d="M0,0 L10,5 L0,10 z" fill="#6b7280"/></marker></defs>']
    for a, b in E:
        x1, y1 = N[a][0], N[a][1] + NH / 2; x2, y2 = N[b][0], N[b][1] - NH / 2; my = (y1 + y2) / 2
        o.append('<path d="M%g,%g C%g,%g %g,%g %g,%g" fill="none" stroke="#9aa1ad" stroke-width="1.2" marker-end="url(#ar)"/>' % (x1, y1, x1, my, x2, my, x2, y2 - 1))
    o.append('<rect x="20" y="352" width="720" height="78" rx="10" fill="#f4f5f7" stroke="#c9cdd4" stroke-dasharray="5 4"/>')
    o.append('<text x="34" y="370" font-size="12" fill="#5b6270">독립 (부모 없음)</text>')
    for n, (x, y, k) in N.items():
        f, t = C[k]
        o.append('<rect x="%g" y="%g" width="%d" height="%d" rx="7" fill="%s"/>' % (x - NW / 2, y - NH / 2, NW, NH, f))
        o.append('<text x="%g" y="%g" font-size="13" font-weight="700" fill="%s" text-anchor="middle">%s</text>' % (x, y + 4.5, t, n))
    L = [('root', '화면 뿌리'), ('free', '독립'), ('both', '2D · 3D'), ('d2', '2D 전용'), ('d3', '3D 전용')]
    for i, (k, t) in enumerate(L):
        x = 40 + i * 120
        o.append('<rect x="%d" y="455" width="20" height="13" rx="3" fill="%s"/><text x="%d" y="466" font-size="12" fill="#333">%s</text>' % (x, C[k][0], x + 26, t))
    o.append('<line x1="640" y1="461" x2="670" y2="461" stroke="#9aa1ad" stroke-width="1.2" marker-end="url(#ar)"/><text x="676" y="466" font-size="12" fill="#333">종속</text>')
    o.append('</svg>')
    return '<figure>%s<figcaption>그림 15-1. 내장 라이브러리 종속 관계 (화살표: 부모 → 하위)</figcaption></figure>' % ''.join(o)
FIGURES = {'libmap': fig_libmap}

# ---------- 5 부 레퍼런스: .jbl → 표 ----------
SEC = re.compile(r'^──\s*(.*?)\s*─*$')
CODELIKE = re.compile(r'^[A-Za-z_\[\]"%<(]')
def esc(t): return html.escape(t.strip())
def parse_jbl(text):
    intro, secs, cur = [], [], None
    for raw in text.splitlines():
        if not raw.startswith('//'): continue
        body = raw[2:]; s = body.strip()
        if not s: continue
        m = SEC.match(s)
        if m: cur = [m.group(1) or '', [], [], []]; secs.append(cur); continue
        if cur is None: intro.append(s); continue
        cur[3].append(body[3:] if body.startswith('   ') else body.lstrip())   # 원문 줄 (예제 · 구조는 코드로)
        ind = len(body) - len(body.lstrip(' ')); rows = cur[2]
        if rows and (ind > 4 or s.startswith(('·', '(', '→', '-'))):
            rows[-1][1].append(s); continue
        if not CODELIKE.match(s):
            if rows: rows.append(['', [s]])
            else: cur[1].append(s)
            continue
        first = re.split(r'\s{2,}', s, maxsplit=1)[0]
        if ';' in first: k = s.index(';'); sig, desc = s[:k + 1], s[k + 1:]
        else:
            p = re.split(r'\s{2,}', s, maxsplit=1); sig, desc = p[0], (p[1] if len(p) > 1 else '')
        rows.append([sig.strip(), [desc.strip()] if desc.strip() else []])
    return intro, secs

def ref_chapter(name, num):
    intro, secs = parse_jbl(read(os.path.join(DOCS, name + '.jbl')))
    o = ['<section class="chapter ref"><h1 id="r-%s" data-num="R%d">%s</h1>' % (name, num, name)]
    if intro: o.append('<div class="refintro">%s</div>' % '<br>'.join(esc(x) for x in intro))
    for title, notes, rows, raw in secs:
        if not notes and not rows: continue
        o.append('<h3>%s</h3>' % esc(title or '—'))
        if re.match(r'^예', title) or title in ('프로젝트 구조', 'project.jbs 형식'):
            o.append(hl('\n'.join(raw).rstrip('\n'), 'jb' if title.startswith('예') else 'text')); continue
        if notes: o.append('<ul class="notes">%s</ul>' % ''.join('<li>%s</li>' % esc(n) for n in notes))
        if rows:
            o.append('<table class="reftab"><colgroup><col class="c1"><col class="c2"></colgroup><tbody>')
            for sig, desc in rows:
                d = '<br>'.join(esc(x) for x in desc)
                if sig: o.append('<tr><td>%s</td><td>%s</td></tr>' % (hl_inline(sig), d))
                else: o.append('<tr><td colspan="2" class="note">%s</td></tr>' % d)
            o.append('</tbody></table>')
    o.append('</section>')
    return '\n'.join(o)

# ---------- 책 조립 ----------
def build(pages=None):
    chapters = sorted(f for f in os.listdir(SRC) if f.endswith('.md'))
    body, toc, chap = [], [], 0
    for f in chapters:
        h = md(read(os.path.join(SRC, f)), SRC)
        m = re.search(r'<h1([^>]*)>(.*?)</h1>', h)
        attrs, title = m.group(1), m.group(2)
        part = re.search(r'part="([^"]+)"', attrs); appx = re.search(r'appendix="([^"]+)"', attrs)
        unnum = 'unnumbered' in attrs
        if part:
            pid = 'part-%d' % len(toc)
            body.append('<section class="partpage"><h1 class="part" id="%s">%s</h1></section>' % (pid, part.group(1)))
            toc.append(('part', part.group(1), pid))
        if unnum: label, cid = '', 'c-pre'
        elif appx: label, cid = '부록 ' + appx.group(1), 'c-appx-' + appx.group(1)
        else: chap += 1; label, cid = '%d 장' % chap, 'c-%d' % chap
        # 절 번호 · id
        n2 = [0]
        def sec(m2):
            n2[0] += 1
            pre = '' if unnum else ('%s.%d ' % (appx.group(1) if appx else chap, n2[0]))
            return '<h2 id="%s-s%d">%s%s</h2>' % (cid, n2[0], pre, m2.group(1))
        h = re.sub(r'<h2[^>]*>(.*?)</h2>', sec, h)
        h = h.replace(m.group(0), '<div class="chead"><div class="clabel">%s</div><h1 id="%s" data-num="%s">%s</h1></div>' % (label, cid, label, title), 1)
        body.append('<section class="chapter%s">%s</section>' % (' pre' if unnum else '', h))
        toc.append(('ch', ('%s  ' % label if label else '') + re.sub('<[^>]+>', '', title), cid))
        if f.startswith('18-'):   # 5 부 레퍼런스는 4 부 다음 · 부록 앞
            body.append('<section class="partpage"><h1 class="part" id="part-ref">5 부 · 레퍼런스</h1><p class="partnote">JawBreaker Dev. 「내장 설명서」 (한국어) 를 표로 옮긴 것입니다. 기준: JDH %s</p></section>' % VER)
            toc.append(('part', '5 부 · 레퍼런스', 'part-ref'))
            names = [n for n in ORDER if os.path.exists(os.path.join(DOCS, n + '.jbl'))]
            names += sorted(x[:-4] for x in os.listdir(DOCS) if x.endswith('.jbl') and x[:-4] not in names)
            for i, n in enumerate(names, 1):
                body.append(ref_chapter(n, i)); toc.append(('ref', 'R%d  %s' % (i, n), 'r-' + n))
    # 차례
    pg = pages or {}
    t = ['<section class="toc"><h1 id="toc">차례</h1><ul>']
    for kind, title, tid in toc:
        num = pg.get(tid, '')
        t.append('<li class="t-%s"><a href="#%s"><span class="tt">%s</span><span class="dots"></span><span class="pn">%s</span></a></li>' % (kind, tid, html.escape(title), num))
    t.append('</ul></section>')
    today = datetime.date.today()
    colophon = ('<section class="colophon"><div class="col-inner">'
                '<p class="col-title">Jaw 프로그래밍 가이드</p><p>Jawbreaker 언어 · 엔진 · 개발 도구 안내서</p>'
                '<table class="coltab"><tr><td>기준 판</td><td>JDH %s</td></tr><tr><td>만든 날</td><td>%d 년 %d 월 %d 일</td></tr>'
                '<tr><td>원고</td><td>저장소의 docs/book/src · editor/native/docs/ko (내장 설명서)</td></tr>'
                '<tr><td>만들기</td><td>python3 tools/genbook.py</td></tr>'
                '<tr><td>라이선스</td><td>Jawbreaker / JDH — Apache License 2.0</td></tr></table>'
                '<p class="small">이 책과 Jawbreaker 는 AI (Claude) 의 도움을 받아 만들었습니다. 판이 올라가면 내용이 바뀔 수 있으니, 정확한 최신 내용은 JawBreaker Dev. 의 내장 설명서를 함께 보십시오.</p>'
                '</div></section>') % (VER, today.year, today.month, today.day)
    cover = ('<section class="cover"><div class="cv-top">JAWBREAKER</div><div class="cv-title">Jaw<br>프로그래밍<br>가이드</div>'
             '<div class="cv-sub">언어 · 엔진 · 개발 도구의 모든 것</div>'
             '<div class="cv-quote">Python 의 간결함과 C 의 성능을,<br>높은 범용성으로 말미암아 모두가 쓰게.</div>'
             '<div class="cv-foot">JDH %s · Snacks Foundations</div></section>') % VER
    css = read(os.path.join(ROOT, 'docs', 'book', 'book.css')) 
    page = lambda inner: '<!DOCTYPE html><html lang="ko"><head><meta charset="utf-8"><title>Jaw 프로그래밍 가이드</title><style>%s</style></head><body>%s</body></html>' % (css, inner)
    return page(cover).replace('</style>', '@page{margin:0}</style>'), page(colophon + ''.join(t) + ''.join(body))

def render(html_path, pdf_path, footer):
    r = subprocess.run(['node', os.path.join(ROOT, 'tools', 'book_pdf.mjs'), html_path, pdf_path, '1' if footer else '0'], capture_output=True, text=True)
    if r.returncode: sys.exit('✖ PDF 만들기 실패:\n' + r.stdout + r.stderr)

def outline_pages(pdf_path):
    from pypdf import PdfReader
    rd = PdfReader(pdf_path); res = {}
    def walk(items):
        for it in items:
            if isinstance(it, list): walk(it); continue
            t = it.title.strip()
            if len(t) % 2 == 0 and t[:len(t) // 2] == t[len(t) // 2:]: t = t[:len(t) // 2]   # 코드 글꼴 제목이 두 번 이어 붙는 경우
            res.setdefault(t, rd.get_destination_page_number(it) + 1)
    walk(rd.outline)
    return res, len(rd.pages)

def main():
    os.makedirs(BUILD, exist_ok=True)
    cover, body = build()
    hc, hb = os.path.join(BUILD, 'cover.html'), os.path.join(BUILD, 'body.html')
    pc, pb = os.path.join(BUILD, 'cover.pdf'), os.path.join(BUILD, 'body.pdf')
    open(hc, 'w', encoding='utf-8').write(cover); render(hc, pc, False)
    open(hb, 'w', encoding='utf-8').write(body); render(hb, pb, True)
    # 1 차 → 책갈피 (제목 → 쪽) → 차례 번호 채워 2 차 (차례 길이는 같으므로 쪽은 그대로)
    titles, n = outline_pages(pb)
    _, toc_items = None, re.findall(r'<li class="t-(\w+)"><a href="#([^"]+)"><span class="tt">(.*?)</span>', body)
    heads = dict((m.group(1), re.sub('<[^>]+>', '', m.group(2)).strip()) for m in re.finditer(r'<h1[^>]*id="([^"]+)"[^>]*>(.*?)</h1>', body))
    pages = {}
    for kind, tid, tt in toc_items:
        h = html.unescape(heads.get(tid, '')).strip()
        if h in titles: pages[tid] = titles[h]
    missing = [tid for _, tid, _ in toc_items if tid not in pages]
    cover, body = build(pages)
    open(hb, 'w', encoding='utf-8').write(body); render(hb, pb, True)
    from pypdf import PdfReader, PdfWriter
    w = PdfWriter()
    for p in PdfReader(pc).pages: w.add_page(p)
    rb = PdfReader(pb)
    for p in rb.pages: w.add_page(p)
    # 책갈피: 차례 항목을 그대로 (표지 1 쪽만큼 밀림)
    parent = None
    for kind, tid, tt in toc_items:
        if tid not in pages: continue
        tt = html.unescape(tt)
        if kind == 'part': parent = w.add_outline_item(tt, pages[tid])
        else: w.add_outline_item(tt, pages[tid], parent=parent)
    w.add_metadata({'/Title': 'Jaw 프로그래밍 가이드', '/Author': 'Snacks Foundations', '/Subject': 'Jawbreaker 언어 · 엔진 · 개발 도구 안내서 (JDH %s)' % VER})
    dst = os.path.join(OUT, 'jaw-programming-guide.pdf')
    with open(dst, 'wb') as f: w.write(f)
    print('%s (%d 쪽 · 차례 %d 항목 · 쪽 못 찾음 %d)' % (os.path.relpath(dst, ROOT), len(w.pages), len(toc_items), len(missing)))
    if missing: print('  못 찾은 항목:', missing[:10])

if __name__ == '__main__':
    main()
