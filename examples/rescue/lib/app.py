"""화면 (main.jb) 이 부르는 창구 — 일은 engine.py 가 하고 여기서는 조금씩 돌리며 보일 것만 골라 줌"""
import os
import sys
import time
import unicodedata

import demo as _demo
import engine as _engine
import pattern as _pattern

_S = {'scan': None, 'rec': None, 'gen': None, 'job': None, 'pick': 0, 'curve': [], 'hist': []}
_CELL = {'R': '#ff5d6c', 'H': '#5b8def', 'T': '#2fa36f', 'D': '#2fa36f', 'S': '#2fa36f', 'Z': '#5a5364', 'C': '#5a5364', '.': '#23262e'}
_WORD = {'R': '난수 수준 (암호화 의심)', 'H': '눌린 자료 수준', 'D': '글 · 그 밖의 자료', 'Z': '한 값으로 덮임'}


def _fit(s, width):
    """한글 = 2 칸으로 세어 넘치면 가운데를 줄임"""
    w = lambda t: sum(2 if unicodedata.east_asian_width(c) in 'WF' else 1 for c in t)
    if w(s) <= width:
        return s
    a, b = '', ''
    while w(a) + w(b) < width - 2:
        if w(a) <= w(b):
            a += s[len(a)]
        else:
            b = s[-len(b) - 1] + b
    return a + '…' + b


def _locale():
    """한글 파일 이름을 다룰 수 없는 환경 (LANG 이 없는 리눅스) 이면 안내 글"""
    return '' if sys.getfilesystemencoding().lower() in ('utf-8', 'utf8') else '한글 파일 이름을 읽을 수 없는 환경입니다 — LANG=C.UTF-8 로 켜 주세요'


def _start(job):
    _S['job'], _S['gen'] = job, job.run()
    return ''


def scan(root: str, originals: str, keys: str) -> str:
    """검사 시작 → 오류 글 (없으면 "")"""
    try:
        root, originals, keys = (x.strip().strip('"') for x in (root, originals, keys))
        if _locale():
            return _locale()
        if not root:
            return '검사할 폴더를 적어 주세요'
        _S['rec'] = None
        _S['scan'] = _engine.Scan(root, originals, keys)
        return _start(_S['scan'])
    except (ValueError, OSError) as e:
        return str(e)


def recover(out: str) -> str:
    try:
        if not _S['scan']:
            return '먼저 검사를 해 주세요'
        if not out.strip():
            return '결과를 담을 새 폴더를 적어 주세요'
        _S['rec'] = _engine.Recover(_S['scan'], out.strip().strip('"'))
        return _start(_S['rec'])
    except (ValueError, OSError) as e:
        return str(e)


def skip() -> None:
    """오래 걸리는 시각 씨앗 찾기를 건너뜀"""
    if _S['rec']:
        _S['rec'].skip = True


def step() -> list:
    """0.03 초쯤 일하고 → [도는 중 (1 · 0), 진행 0 ~ 1, 지금 하는 일, 오류]"""
    if not _S['gen']:
        return [0, 0, '', '']
    until, job = time.perf_counter() + 0.03, _S['job']
    try:
        while time.perf_counter() < until:
            next(_S['gen'])
        return [1, job.progress, _fit(job.now, 70) + ('   (「복구」 를 다시 누르면 건너뜀)' if getattr(job, 'seeding', False) else ''), '']
    except StopIteration:
        _S['gen'] = None
        if job is _S['rec']:
            c = job.counts
            return [0, 1, '복구됨 %d · 겉만 확인 %d · 부분 %d · 못 함 %d · 내용이 없어짐 %d — 보고서: report.txt' % (c['ok'], c['weak'], c['part'], c['no'], c['gone']), '']
        return [0, 1, '검사를 마쳤습니다 — 원본은 그대로입니다', '']
    except (ValueError, OSError, RuntimeError) as e:
        _S['gen'] = None
        return [0, 0, '', str(e)]


def _files():
    s = _S['scan']
    order = list(_engine.HURT + _engine.GONE) + ['suspect', 'renamed', 'note', 'unknown', 'weak', 'ok']
    return sorted(s.files, key=lambda f: (order.index(f['state']), f['rel'])) if s else []


def count() -> int:
    return len(_files())


def pages(per: int) -> int:
    return max(1, -(-len(_files()) // per))


def rows(page: int, per: int) -> list:
    """한 쪽 → [[이름, 판정, 판정 색, 결과, 결과 색, [칸 색 …], 까닭] …]"""
    out = []
    for f in _files()[(page - 1) * per:page * per]:
        label, color = _engine.STATES[f['state']]
        fine = _engine.squeezed(os.path.join(_S['scan'].root, f['rel']), f)      # 압축 때문인 고엔트로피는 빨갛게 칠하지 않음
        res = f.get('result', '')
        why = (f['how'] + ' · ' + f['proof'] if f.get('how') else f['why']) if res != 'no' else f['proof']
        out.append([_fit(f['rel'], 30), label, color, _engine.RESULT.get(res, ''), {'ok': '#4cc38a', 'weak': '#8fc98f', 'part': '#ffd166'}.get(res, '#8a93a3'),
                    [_CELL['H' if fine and c == 'R' else c] for c in f['map']], _fit(why, 96)])
    return out


def lines(n: int) -> list:
    s = _S['scan']
    r = [_fit(x, 150) for x in (s.lines + (_S['rec'].memo if _S['rec'] else []))[:n]] if s else []
    return r + [''] * (n - len(r))


# ── 암호화 양상 화면 (pattern.jb) ──
def pick(n: int) -> int:
    """n 번째 (1 부터 · 표의 차례) 파일을 고름 → 볼 것이 있으면 1"""
    if not _S['scan'] or _S['gen'] or not 1 <= n <= len(_files()):
        return 0
    _S['pick'] = n - 1
    return 1


def move(d: int) -> int:
    return pick(_S['pick'] + 1 + d)


def detail(bars: int, half: int) -> list:
    """고른 파일 → [이름, 판정, 판정 색, 차례, [[곡선 높이 0 ~ 1, 색] × bars], [분포 높이 0 ~ 1 × half], 고른 높이 0 ~ 1, 크기 글]"""
    s, fs = _S['scan'], _files()
    f = fs[_S['pick']]
    c = _S['curve'] = _pattern.curve(s, f, bars)
    label, color = _engine.STATES[f['state']]
    h, n = [0] * 256, 0
    if f['size']:
        h, n, _ = _pattern.spread(s, f)
    g = _S['hist'] = [sum(h[i * 256 // half:(i + 1) * 256 // half]) / n if n else 0.0 for i in range(half)]
    top = max(max(g), 2.0 / half)
    if c:      # 작은 파일은 칸이 적으니 곡선 너비에 맞춰 늘림
        c = _S['curve'] = [c[i * len(c) // bars] for i in range(bars)]
    line = [[x[3], _CELL[x[4]]] for x in c] or [[0.0, '#23262e']] * bars
    return [_fit(f['rel'], 60), label, color, '%d / %d' % (_S['pick'] + 1, len(fs)), line, [x / top for x in g], 1.0 / half / top, _engine.human(f['size'])]


def facts(n: int) -> list:
    """고른 파일의 표 → [[항목, 양상, 근거, 확신] × n]"""
    r = [[a, _fit(b, 62), _fit(c, 74), d] for a, b, c, d in _pattern.rows(_S['scan'], _files()[_S['pick']])][:n]
    return r + [['', '', '', '']] * (n - len(r))


def probe(k: int) -> str:
    """곡선의 k 번째 막대 (1 부터) 를 가리킬 때"""
    if not 1 <= k <= len(_S['curve']):
        return ''
    a, n, e, q, kind = _S['curve'][k - 1]
    return '%s ~ %s · 엔트로피 %.2f 비트 · 난수의 %d%% · %s' % (_engine.human(a), _engine.human(a + n), e, q * 100, _WORD[kind])


def probe2(k: int) -> str:
    """분포의 k 번째 막대"""
    h = _S['hist']
    return '값 %02x ~ %02x · %.2f%% (고르면 %.2f%%)' % ((k - 1) * 256 // len(h), k * 256 // len(h) - 1, h[k - 1] * 100, 100 / len(h)) if 1 <= k <= len(h) else ''


def demo() -> list:
    """연습 표본 → [당한 폴더, 원본 폴더, 결과 폴더, 오류]"""
    if _locale():
        return ['', '', '', _locale()]
    k = 1
    while os.path.exists('연습%d' % k):
        k += 1
    try:
        bad, good = _demo.make(os.path.abspath('연습%d' % k))
        return [bad, good, os.path.join(os.path.dirname(bad), '결과'), '']
    except (OSError, ValueError) as e:
        return ['', '', '', str(e)]


# ── 감시 화면 (guard.jb) — 감시는 main.jb 의 고리가 몇 프레임마다 g_tick() 으로 돌림 (장면을 옮겨도 계속) ──
_G = {'g': None, 'alerts': [], 'sel': 0, 'hand': None, 'auto': 1, 'fields': ['', '']}


def g_start(folders: str, out: str) -> str:
    """감시 시작 → 오류 글 (없으면 "")"""
    import guard as _guard
    try:
        folders, out = folders.strip().strip('"'), out.strip().strip('"')
        if not folders or not out:
            return '지킬 폴더와 덤프 · 격리 폴더를 적어 주세요'
        g = _guard.Guard([f.strip() for f in folders.split(';') if f.strip()], out, auto=bool(_G['auto']), notify=_G['alerts'].append)
        g.start(low_power=False)        # 화면은 그대로 빠르게 — 극절전 상주는 명령줄 (rescue.py guard)
        _G['g'], _G['sel'], _G['fields'] = g, 0, [folders, out]
        import atexit
        atexit.register(g_stop)          # 창을 닫으면 건드리지 않은 미끼를 치움
        return ''
    except (ValueError, OSError) as e:
        return str(e)


def g_fields() -> list:
    """화면에 다시 들어올 때 칸을 채움 → [지킬 폴더, 덤프 · 격리 폴더]"""
    return list(_G['fields'])


def g_stop() -> None:
    if _G['g']:
        _G['g'].stop()
        _G['g'] = None


def g_on() -> int:
    return 1 if _G['g'] else 0


def g_auto() -> int:
    """「확실하면 바로 끝내고 격리」 를 켜고 끔 → 지금 값"""
    _G['auto'] = 1 - _G['auto']
    if _G['g']:
        _G['g'].auto = bool(_G['auto'])
    return _G['auto']


def g_tick() -> int:
    """한 번 살핌 → 새로 잡은 수"""
    g = _G['g']
    if not g:
        return 0
    try:
        new = g.tick()
    except OSError as e:
        _G['alerts'].append('감시 오류: %s' % e)
        return 0
    if new:
        _G['sel'] = list(g.caught).index(new[-1]['pid'])
    return len(new)


def g_alert() -> str:
    """아직 보이지 않은 안내 (하나씩)"""
    return _fit(_G['alerts'].pop(0), 120) if _G['alerts'] else ''


def _caught():
    return list(_G['g'].caught.values()) if _G['g'] else []


def g_view(n: int) -> list:
    """→ [상태 글, 방식 글, [[이름, 판정, 판정 색, 까닭, 한 일] × n], 고른 줄 (1 부터 · 0 = 없음)]"""
    g, cs = _G['g'], _caught()
    if not g:
        st, mode = '꺼져 있음', '지킬 폴더를 적고 「지키기 시작」'
    else:
        st = '지키는 중 — 폴더 %d 개 · 미끼 %d 개 · 살피는 새 프로세스 %d 개 · 잡은 것 %d 개' % (len(g.folders), len(g.baits), len(g.seen), len(cs))
        mode = g.mode + (' · ' + g.alarm if g.alarm else '')
    rows = []
    for s in cs[-n:]:
        done = '끝내고 격리함' if s['quarantine'] else '끝냄' if '끝냄' in s['state'] else '지켜보며 돌림' if s['pid'] in _G['g'].watching else '멈춘 채 기다림'
        lv = s.get('level', 'mid')
        rows.append(['%s (pid %d)' % (_fit(s['name'], 18), s['pid']), {'sure': '랜섬웨어로 보임', 'high': '의심 높음', 'low': '의심 낮음'}.get(lv, '의심 — 확인'),
                     {'sure': '#ff5d6c', 'high': '#ff9a5c', 'low': '#8fb3d9'}.get(lv, '#ffd166'), _fit(' · '.join(s['why']), 70), done])
    rows += [['', '', '#1b1e24', '', '']] * (n - len(rows))
    off = max(0, len(cs) - n)
    return [st, _fit(mode, 120), rows, _G['sel'] - off + 1 if cs else 0]


def g_pick(k: int) -> None:
    cs = _caught()
    off = max(0, len(cs) - 4)
    if 1 <= k + off <= len(cs):
        _G['sel'] = k + off - 1


def g_detail(n: int) -> list:
    """고른 것의 근거 · 한 일 → 글 n 줄"""
    cs, out = _caught(), []
    if cs:
        s = cs[_G['sel']]
        out = ['%s — %s' % (s['verdict'], s['target'] or s['exe'])]
        out += ['  근거: ' + e for e in s['evidence']]
        out += ['  한 일: ' + ' · '.join(s['state'])]
        if s['dump']:
            out += ['  메모리 덤프: ' + s['dump']]
        if s['quarantine']:
            out += ['  격리 파일: ' + s['quarantine']]
    out = [_fit(x, 150) for x in out][:n]
    return out + [''] * (n - len(out))


def g_finish() -> str:
    cs = _caught()
    if not cs:
        return '잡은 것이 없습니다'
    s = cs[_G['sel']]
    if '끝냄' in s['state']:
        return '이미 끝냈습니다'
    _G['g'].finish(s['pid'])
    return '끝냈습니다 — ' + s['state'][-1]


def g_release() -> str:
    cs = _caught()
    if not cs:
        return '잡은 것이 없습니다'
    s = cs[_G['sel']]
    if '끝냄' in s['state']:
        return '이미 끝낸 것은 다시 돌릴 수 없습니다 (격리 파일은 rescue.py guard --restore 로 되돌림)'
    _G['g'].release(s['pid'], trust=True)
    _G['sel'] = 0
    return '다시 돌렸습니다 — pid %d · 앞으로 이 프로그램은 믿습니다 (덤프 · 격리 폴더의 믿는-프로그램.txt)' % s['pid']


def g_watch() -> str:
    cs = _caught()
    if not cs:
        return '잡은 것이 없습니다'
    s = cs[_G['sel']]
    if '끝냄' in s['state'] or s['pid'] not in _G['g'].caught:
        return '이미 끝냈거나 다시 돌린 것입니다'
    _G['g'].release(s['pid'], watch=True)
    s['state'].append('지켜보며 다시 돌림')
    return '지켜보며 다시 돌립니다 — 파일 형식을 지우거나 미끼를 건드리면 바로 다시 멈춥니다'


def g_use() -> str:
    """고른 것의 메모리 덤프로 복구하러 → 목록 화면의 칸을 채움"""
    cs = _caught()
    if not cs or not cs[_G['sel']]['dump']:
        return '메모리 덤프가 없습니다'
    _G['hand'] = [_G['g'].folders[0], cs[_G['sel']]['dump'], _fresh(os.path.join(_G['g'].out, '복구'))]
    return ''


def _fresh(p):
    k, q = 1, p
    while os.path.exists(q):
        k += 1
        q = '%s%d' % (p, k)
    return q


def g_auto_now() -> int:
    return _G['auto']


def handed() -> int:
    return 1 if _G['hand'] else 0


def handoff() -> list:
    h, _G['hand'] = _G['hand'] or ['', '', ''], None
    return h
