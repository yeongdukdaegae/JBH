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
