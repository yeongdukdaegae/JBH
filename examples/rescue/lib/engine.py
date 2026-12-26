"""판정 · 양상 분석 · 복구 — 모두 '조금씩 하는' 생성기 (화면이 멈추지 않게 한 번에 한 걸음)

지키는 것: 원본은 읽기 전용 · 결과는 다른 새 폴더에만 · 구조 검사를 통과한 것만 '복구됨'
"""
import collections
import hashlib
import json
import os
import re
import shutil
import time

import families
import formats
import hiber
import native
import pattern
import rsakey
import salvage

CELLS = 48
CHUNK = 64 << 20
CHI = 357              # 난수 256 값의 카이제곱 평균 255 + 4.5 σ
STATES = {   # 이름 → (보일 글, 색)
    'ok': ('정상', '#4cc38a'), 'weak': ('겉은 정상', '#8fc98f'), 'renamed': ('이름만 바뀜', '#7fd1c7'), 'note': ('랜섬노트', '#b08cff'),
    'full': ('전체 암호화', '#ff5d6c'), 'head': ('앞부분 암호화', '#ff8f4d'), 'stripe': ('띄엄띄엄 암호화', '#ffb04d'), 'xor': ('약한 암호', '#ffd166'), 'suspect': ('암호화 의심', '#d6a25a'),
    'damaged': ('깨짐', '#d98f8f'), 'wiped': ('덮어써 파괴', '#8a6d6d'), 'empty': ('빈 파일', '#6d6d6d'), 'unknown': ('판정 안 함', '#7d8799'),
}
HURT = ('full', 'head', 'stripe', 'xor', 'damaged')          # 복구를 시도할 것
GONE = ('wiped', 'empty')                                     # 바이트가 남아 있지 않음
SIZES = [1024, 2048, 4096, 8192, 16384, 32768, 65536, 131072, 153600, 153605, 262144, 524288, 1 << 20, 2 << 20, 5 << 20, 10 << 20]


# ── 파일 하나 판정 ─────────────────────────────
def _unit(size):
    return 512 if size <= 512 << 10 else 4096 if size <= 64 << 20 else 65536


def _bitmap(runs, unit, size):
    """구간 → 화면에 보일 CELLS 칸 (칸마다 가장 심한 것)"""
    if not runs:
        return '.' * CELLS
    rank, out, ends, pos = 'SDTHZCR', [], [], 0
    for k, n in runs:
        pos += n * unit
        ends.append((pos, k))
    j = 0
    for i in range(CELLS):
        a, b, best = size * i // CELLS, size * (i + 1) // CELLS, ''
        while j < len(ends) and ends[j][0] <= a:
            j += 1
        q = j
        while q < len(ends) and (q == j or (ends[q - 1][0] < b)):
            if not best or rank.index(ends[q][1]) > rank.index(best):
                best = ends[q][1]
            q += 1
        out.append(best or '.')
    return ''.join(out)


def _ranges(runs, unit, size, kinds):
    out, pos = [], 0
    for k, n in runs:
        a, b = pos, min(size, pos + n * unit)
        if k in kinds or (k == 'S' and out and sum(out[-1]) == a):
            if out and sum(out[-1]) == a:
                out[-1] = (out[-1][0], b - out[-1][0])
            else:
                out.append((a, b - a))
        pos = b
    return out


def _xor_period(path, size):
    """되풀이 XOR 열쇠 길이 (없으면 0)"""
    if size < 2048:
        return 0
    r = native.xor_period(path, 0, min(size, 65536), 512)['rates']
    if len(r) < 8:
        return 0
    mid = sorted(r)[len(r) // 2]
    avg = [0.0, 0.0]                      # p 의 배수들 평균 — 진짜 길이면 배수가 모두 튐 (한 자리만 보면 한글의 3 바이트 규칙에 속음)
    for p in range(2, len(r) + 1):
        v = r[p - 1::p]
        avg.append(sum(v) / len(v))
    top = max(avg)
    if top < 2.5 * mid or top - mid < 0.006:
        return 0
    p = next(p for p, v in enumerate(avg) if v >= 0.7 * top)
    return 0 if p % 16 == 0 and _blocky(path, p) else p


def _blocky(path, p):
    """되풀이가 ECB 때문인지 — ECB 는 16 바이트 블록이 통째로 같거나 아주 다르고, XOR 는 다른 블록끼리도 바이트가 드문드문 같음"""
    with open(path, 'rb') as h:
        b = h.read(65536)
    same = n = 0
    for i in range(0, len(b) - p - 15, 16):
        x, y = b[i:i + 16], b[i + p:i + p + 16]
        if x != y:
            n += 16
            same += sum(map(int.__eq__, x, y))
    return n >= 1024 and same / n < 0.008          # 우연히 같을 확률 1/256 = 0.0039


def _weave(path, size, sure=24):
    """띄엄띄엄 · 같은 흐름 되풀이 (폭, 주기, 흐름) — 뚜렷한 자리가 sure 개는 되고 그 흐름이 0 (= 안 잠김) 이 아니어야 함"""
    if size < 5000:
        return None
    for width, period in ((64, 192),):
        r = native.weave(path, 0, min(size, 16 << 20), width, period)
        key = bytes.fromhex(r['key'])
        good = [k for k, g in zip(key, r['gain']) if g > 10]
        if len(good) >= sure and sum(map(bool, good)) >= len(good) * 0.75:
            return width, period, key, r['gain']
    return None


def scan_file(root, rel):
    """생성기: 큰 파일은 중간에 None 을 내주고 · 마지막에 결과 dict"""
    path = os.path.join(root, rel)
    st = os.stat(path)
    name = os.path.basename(rel)
    ext, orig = formats.expected(name)
    f = dict(rel=rel, name=name, size=st.st_size, mtime=int(st.st_mtime), ext=ext, orig=orig, state='unknown', why='', map='.' * CELLS, enc=[], ent=0.0, period=0)
    size = f['size']
    if not size:
        f.update(state='empty', why='내용이 없음 — 이 파일에서는 되살릴 것이 없음', head=b'', tail=b'')
        return (yield f)
    with open(path, 'rb') as h:
        f['head'] = h.read(4096)
        h.seek(max(0, size - 4096))
        f['tail'] = h.read(4096)
    unit, runs, ent, units, pos = _unit(size), [], 0.0, 0, 0
    while pos < size:
        r = native.scan(path, pos, min(CHUNK, size - pos), unit)
        for k, n in re.findall(r'([A-Z])(\d+)', r['rle']):
            if runs and runs[-1][0] == k:
                runs[-1][1] += int(n)
            else:
                runs.append([k, int(n)])
        ent += r['ent'] * r['units']
        units += r['units']
        pos += CHUNK
        yield None
    f['ent'] = round(ent / max(1, units), 2)
    f['map'] = _bitmap(runs, unit, size)
    f['enc'] = _ranges(runs, unit, size, 'R')
    f['runs'], f['unit'] = runs, unit
    _judge(f, path)
    yield f


def _tail_alive(f):
    """끝부분에 그 형식의 끝 표식이 그대로 남아 있는지 → 뒤쪽은 암호화되지 않음"""
    t, k = f['tail'], formats.EXT.get(f['ext'])
    return {'zip': b'PK\x05\x06' in t, 'pdf': b'%%EOF' in t, 'png': b'IEND\xaeB`\x82' in t, 'jpg': t.rstrip(b'\0')[-2:] == b'\xff\xd9'}.get(k, False)


def _judge(f, path):
    size, head, ext = f['size'], f['head'], f['ext']
    count = collections.Counter()
    for k, n in f['runs']:
        count[k] += n
    total = sum(count.values()) or 1
    dead = (count['Z'] + count['C']) / total
    if dead >= 0.98 and size >= 64 and len(set(head[:64])) == 1:      # 머리글이 살아 있으면 원래 빈칸이 많은 파일일 수 있음
        f.update(state='wiped', why='거의 모두 한 값 (%s) 으로 덮어써짐 — 원래 내용이 남아 있지 않음' % ('00' if count['Z'] >= count['C'] else '%02x' % head[0]))
        return
    if size <= 256 << 10 and (ext in ('', 'txt', 'html', 'htm', 'rtf') or families.note_family(f['name'])) and formats.looks_text(head):
        with open(path, 'rb') as h:
            t = formats._decode(h.read()) or ''
        if families.is_note(f['name'], t):
            f.update(state='note', why='몸값을 요구하는 글')
            return
    text = formats.EXT.get(ext) == 'text'
    kind = ext if ext and (text or formats.matches(head[:64], ext)) else formats.sniff(head)      # 글은 머리글이 없으니 늘 전체를 읽어 봄
    if kind:
        st, why = formats.check(path, kind)
        if st != 'bad':
            moved = (f['name'] != f['orig'] and kind != 'text' and formats.EXT.get(kind) != 'text') or (ext and formats.EXT.get(ext, ext) != formats.EXT.get(kind, kind))
            f.update(state='renamed' if moved else st, why=why + (' · 이름만 바뀜' if moved else ''), kind=kind)
            return
        f['why'] = why
        if not ext:
            f['ext'] = ext = {'zip': 'zip', 'ole': 'doc', 'riff': 'wav', 'sqlite': 'db'}.get(kind, kind)
    elif not ext:
        if (count['T'] + count['S'] == total or size < 64) and formats.looks_text(head):
            f.update(state='ok', why='글로 읽힘')
        elif count['R'] / total >= 0.95 and size >= 1024:
            f.update(state='suspect', why='처음부터 끝까지 난수 같음 · 원래 형식을 모름 (암호화 · 난수 덮어쓰기 · 압축 자료일 수 있음)')
        else:
            f['why'] = '모르는 형식'
        return
    rnd, solid = count['R'] / total, formats.EXT.get(ext) in formats.SOLID
    broken_head = not formats.matches(head[:64], ext)
    zeros = (count['Z'] + count['C']) / total
    if solid or formats.EXT.get(ext) == 'pdf':        # 압축된 형식 → 난수 같은 칸이 있어도 정상일 수 있음
        alive = _tail_alive(f)
        if broken_head:
            f['state'], f['why'] = ('head', '머리글이 없어짐 · 끝부분은 그대로 남아 있음') if alive else ('full', '머리글이 없어짐 · 원래 압축된 형식이고 작아서 어디까지 암호화됐는지는 바이트만으로 알 수 없음')
            if any(_implied(head, ext)):
                f['state'], f['why'] = 'xor', '머리글이 한 가지 규칙으로 바뀜 → 단순 XOR 로 보임'
            elif not alive and size >= 3 * WIN and zeros <= 0.02:
                f['state'], f['why'] = _extent(path, size)
        else:
            f['state'] = 'damaged'
        if zeros > 0.2 and f['state'] != 'head':
            f.update(state='damaged', why='%d%% 가 0 으로 덮임 · ' % (zeros * 100) + f['why'])
        return
    big = [r for r in f['enc'] if r[1] >= f['unit']]
    if len(big) > 1 and big[-1][1] <= 4096 and sum(big[-1]) >= size - f['unit']:      # 맨 끝의 짧은 난수 = 덧붙은 꼬리 (잠근 키)
        f['enc'] = [r for r in f['enc'] if r != big[-1]]
        big = big[:-1]
    only_head = len(big) == 1 and big[0][0] == 0 and big[0][1] >= 2 * f['unit'] and rnd < 0.9      # 앞만 난수 · 뒤는 전혀 아님
    p = _xor_period(path, size) if broken_head and not only_head else 0
    w = _weave(path, size) if broken_head and not only_head and not (p and p < 192 and 192 % p == 0) else None      # 짧은 XOR 열쇠도 192 바이트마다 되풀이되므로 먼저 봄
    if w:
        f.update(state='xor', weave=w, why='%d 바이트마다 앞 %d 바이트만 같은 흐름과 XOR 됨 → 흐름을 되풀이한 띄엄띄엄 암호 (Black Basta 꼴)' % (w[1], w[0]))
    elif p:
        f.update(state='xor', period=p, why='%d 바이트마다 되풀이되는 규칙 → 되풀이 XOR 로 보임' % p)
    elif rnd >= 0.9 and broken_head:
        f.update(state='full', why='%d%% 가 난수 같음' % (rnd * 100), enc=[(0, size)])
    elif f['enc'] and rnd >= 0.02:
        if len(big) == 1 and big[0][0] == 0:
            f.update(state='head', why='앞 %s 만 난수 같음 · 뒤는 그대로' % human(big[0][1]))
        else:
            f.update(state='stripe', why='난수 같은 구간 %d 곳 (%d%%)' % (len(big), rnd * 100) + _step(big))
    else:
        d = native.dup16(path, 0, size)
        if broken_head and d['blocks'] >= 64 and d['dup'] / d['blocks'] > 0.02:
            f.update(state='xor', why='같은 16 바이트 블록이 %d 번 되풀이 → ECB 방식으로 보임' % d['dup'])
        elif broken_head and any(_implied(head, ext)):
            f.update(state='xor', why='머리글이 한 가지 규칙으로 바뀜 → 단순 XOR 로 보임')
        else:
            f.update(state='damaged', why=f['why'] or ('머리글이 없어짐' if broken_head else '구조가 깨짐'))


WIN = 65536         # 이만큼 보면 눌린 자료 (deflate · JPEG …) 와 암호문이 갈림: 암호문의 카이제곱은 255 ± 23 · 눌린 자료는 훨씬 큼


def _extent(path, size):
    """원래 압축된 형식이 어디까지 암호화됐는지 — 창마다 카이제곱이 난수 수준인지로 (끝 창은 덧붙은 꼬리가 섞여 뺌)"""
    n = min(256, size // WIN)
    c = [x < CHI for x in native.curve(path, size, n)['chi']]
    w, k = size / n, sum(c)
    if k >= n - 1 and (k == n or not c[-1]):
        return 'full', '머리글이 없어짐 · 끝까지 난수와 구별되지 않음 (눌린 자료의 치우침이 없음)'
    lead = c.index(False)
    if k == lead:
        return 'head', '뒤는 눌린 자료 그대로 → 앞 %s' % ('%s쯤까지만 암호화된 듯' % human(w * lead) if lead else '%s 안쪽만 암호화됐거나 약한 암호 (XOR)' % human(w))
    return 'stripe', '난수 수준인 창 %d / %d — 띄엄띄엄 암호화된 듯' % (k, n)


def squeezed(path, f):
    """빨강 (난수 같음) 을 압축 자료로 봐도 되는지 — 멀쩡한 파일이거나, 깨졌어도 압축 형식의 머리글이 살아 있고 암호문 수준인 창이 없음"""
    if f['state'] in ('ok', 'weak', 'renamed', 'note'):
        return True
    if f['state'] != 'damaged' or not (formats.EXT.get(f['ext']) in formats.SOLID or formats.EXT.get(f['ext']) == 'pdf') or not formats.matches(f['head'][:64], f['ext']):
        return False
    n = min(256, f['size'] // WIN)
    return not n or all(x >= CHI for x in native.curve(path, f['size'], n)['chi'])


def _step(big):
    gaps = [b[0] - a[0] for a, b in zip(big, big[1:])]
    return ' · %s 마다' % human(gaps[0]) if gaps and len(set(gaps)) == 1 else ''


def _implied(head, ext):
    """머리글을 안다고 보고 거꾸로 구한 짧은 XOR 열쇠들 (8 바이트까지 · 되풀이가 확인된 것만)"""
    for m, v in formats.magics(ext):
        n = len(m) - len(m.lstrip(b'\xff'))              # 앞에서부터 이어진 만큼만
        ks = bytes(a ^ b for a, b in zip(head[:n], v))
        for p in range(1, 9):
            if len(ks) >= p + 3 and any(ks[:p]) and all(ks[i] == ks[i % p] for i in range(len(ks))):
                yield ks[:p]
                break


def human(n):
    for u in ('B', 'KB', 'MB', 'GB'):
        if n < 1024 or u == 'GB':
            return ('%d %s' if u == 'B' or n == int(n) else '%.1f %s') % (n, u)
        n /= 1024


# ── 폴더 전체 ─────────────────────────────
class Scan:
    def __init__(self, root, originals='', keys='', window=36):
        self.root = os.path.abspath(root)
        self.originals = os.path.abspath(originals) if originals else ''
        self.keyfile, self.window = keys, float(window)
        self.files, self.errors, self.lines, self.pairs, self.progress, self.now = [], [], [], [], 0.0, ''
        self.ks, self.tmpl, self.added, self.reuse, self.marks, self.shift, self.ks4 = b'', None, '', '', {}, 0, b''
        if not os.path.isdir(self.root):
            raise ValueError('폴더가 없습니다: ' + root)
        if self.originals and not os.path.isdir(self.originals):
            raise ValueError('원본 폴더가 없습니다: ' + originals)
        for k in re.split(r'[;\n]', keys or ''):
            if k.strip() and not os.path.isfile(k.strip().strip('"')):
                raise ValueError('키 · 덤프 파일이 없습니다: ' + k.strip())

    def run(self):
        todo = []
        for d, dirs, names in os.walk(self.root):
            dirs[:] = sorted(x for x in dirs if not os.path.islink(os.path.join(d, x)))
            for n in sorted(names):
                p = os.path.join(d, n)
                if os.path.isfile(p) and not os.path.islink(p):
                    todo.append(os.path.relpath(p, self.root))
            yield
        for i, rel in enumerate(todo):
            self.now, self.progress = rel, i / max(1, len(todo))
            try:
                for r in scan_file(self.root, rel):
                    if r:
                        self.files.append(r)
                    yield
            except OSError as e:
                self.errors.append('%s: %s' % (rel, e.strerror or e))
        self.now = '양상 정리'
        yield from self._pairs()
        self._patterns()
        self.progress = 1.0

    @property
    def hurt(self):
        return [f for f in self.files if f['state'] in HURT]

    # ── 원본과 짝 ──
    def _pairs(self):
        if not self.originals:
            return
        have = {}
        for d, dirs, names in os.walk(self.originals):
            for n in names:
                have.setdefault(n.lower(), []).append(os.path.join(d, n))
        for f in sorted(self.hurt, key=lambda f: -f['size']):
            for p in have.get(f['orig'].lower(), [])[:4]:
                if len(self.pairs) >= 12 or os.path.realpath(p) == os.path.realpath(os.path.join(self.root, f['rel'])):
                    continue
                r = _diff(p, os.path.join(self.root, f['rel']))
                if r:
                    self.pairs.append(dict(r, rel=f['rel'], orig=p))
                    break
                yield
        for a in self.pairs:      # 두 짝의 흐름이 같으면 재사용 확정
            for b in self.pairs:
                n = min(len(a['ks']), len(b['ks']), 4096)
                if a is not b and a['shift'] == b['shift'] and n >= 16 and a['ks'][:n] == b['ks'][:n]:
                    self.reuse = '짝 둘로 확인'
        if self.pairs:
            best = max(self.pairs, key=lambda p: len(p['ks']))
            self.ks, self.tmpl, self.shift = best['ks'], best['tmpl'], best['shift']

    def shared(self, f):
        """이 파일도 되풀이해 쓴 그 키 흐름으로 잠겼는지 → 참 · 거짓 · None (가릴 수 없음)"""
        ext = f['ext']
        if not self.ks and not self.ks4 or f['state'] not in HURT or formats.EXT.get(ext) is None:
            return None
        if self.ks:
            return formats.matches(xor(f['head'][self.shift:self.shift + 64], self.ks), ext)
        v = [x for m, x in formats.magics(ext) if m[:4] == b'\xff' * 4]
        return any(xor(f['head'][:4], x[:4]) == self.ks4 for x in v) if v else None

    # ── 양상 ──
    def _patterns(self):
        L, hurt = self.lines, self.hurt
        n = collections.Counter(f['state'] for f in self.files)
        L.append('파일 %d 개 — ' % len(self.files) + ' · '.join('%s %d' % (STATES[k][0], n[k]) for k in STATES if n[k]))
        fam = families.match([f['name'] for f in self.files if f['state'] in HURT + ('renamed', 'suspect')], [f['name'] for f in self.files if f['state'] == 'note'], [f['head'][:16] for f in hurt])
        for name, why, info in fam:
            L.append('실마리: %s (%s) — %s' % (name, why, info))
        if not hurt:
            return
        add = collections.Counter(f['name'][len(f['orig']):] for f in hurt if f['name'] != f['orig'])
        if add:
            self.added, c = add.most_common(1)[0]
            for f in self.files:              # 내용은 멀쩡한데 같은 꼬리 이름만 붙은 글 파일
                if f['state'] in ('ok', 'weak') and f['name'] != f['orig'] and f['name'][len(f['orig']):] == self.added:
                    f['state'] = 'renamed'
                    f['why'] += ' · 이름만 바뀜'
            L.append('덧붙은 이름: %s (%d 개)' % (self.added, c))
        t = [f['mtime'] for f in hurt]
        L.append('바뀐 시각: %s ~ %s' % (stamp(min(t)), stamp(max(t))))
        if len(hurt) >= 4:
            m = sum(f['size'] % 16 == 0 for f in hurt)
            if m >= len(hurt) * 0.8:
                L.append('크기가 모두 16 의 배수 (%d / %d) → 채움을 쓰는 블록 암호 (AES-CBC · ECB) 로 보임' % (m, len(hurt)))
        if len(hurt) >= 3:
            for what, same in (('끝', os.path.commonprefix([f['tail'][::-1] for f in hurt])[::-1]), ('앞', os.path.commonprefix([f['head'] for f in hurt]))):
                if len(same) >= 4 and len(set(same)) > 1 and len({f['ext'] for f in hurt}) > 1:
                    self.marks[what] = same
                    L.append('모든 파일의 %s에 같은 표식 %d 바이트: %s' % (what, len(same), same[-24:].hex() if what == '끝' else same[:24].hex()))
        self._reuse(hurt)
        for p in self.pairs[:3]:
            L.append('원본과 비교 (%s): %s%s' % (os.path.basename(p['orig']), show(p['tmpl']), ' · %d 바이트가 덧붙음' % p['grow'] if p['grow'] else ''))

    def _reuse(self, hurt):
        """형식이 다른 파일들에서 거꾸로 구한 흐름의 앞 4 바이트가 같으면 → 같은 키 흐름을 되풀이해 씀"""
        seen = collections.defaultdict(dict)
        for f in hurt:
            for m, v in formats.magics(f['ext']):
                if m[:4] == b'\xff' * 4 and any(a ^ b for a, b in zip(f['head'][:4], v)):
                    g = seen[bytes(a ^ b for a, b in zip(f['head'][:4], v))].setdefault(formats.EXT[f['ext']], [])
                    if f['rel'] not in g:           # 머리글이 여럿인 형식이 자기를 두 번 세지 않게
                        g.append(f['rel'])
        if not seen:
            return
        k, by = max(seen.items(), key=lambda x: (len(x[1]), sum(map(len, x[1].values()))))
        c = sum(map(len, by.values()))
        if len(by) >= 2:
            self.reuse = self.reuse or '형식이 다른 파일 %d 개의 머리글로 확인' % c
        if len(by) >= 2:
            self.ks4 = k
        if self.reuse:
            self.lines.append('★ 같은 키 흐름을 여러 파일에 되풀이해 씀 (%s) → 온전한 원본 하나만 있으면 키 없이 풀 수 있음' % self.reuse)
        elif c >= 2:
            blocks = {f['head'][:16] for f in hurt if f['rel'] in by[next(iter(by))]}
            if len(blocks) == 1:
                self.lines.append('같은 형식 %d 개의 암호문 앞 16 바이트가 똑같음 → 키와 IV 를 되풀이해 씀' % c)


def stamp(t):
    return time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(t))


def show(t):
    return {'full': '전체를 암호화', 'head': '앞 %s 만 암호화' % human(t[1]) if t[0] == 'head' else '', 'list': '%d 구간을 띄엄띄엄 암호화' % len(t[1]) if t[0] == 'list' else ''}[t[0]]


def _diff(orig, enc, cap=64 << 20):
    """원본 · 암호문을 견줘 암호화된 구간과 키 흐름을 구함 (구간은 16 바이트 단위)"""
    no, ne = os.path.getsize(orig), os.path.getsize(enc)
    if not no or ne < no * 0.98 or ne > no + (1 << 20):
        return None
    with open(orig, 'rb') as a, open(enc, 'rb') as b:
        a.seek(max(0, no - 64))
        t = a.read()
        b.seek(max(0, ne - (1 << 20) - 64))
        base, buf = b.tell(), b.read()
        at = buf.rfind(t) if len(set(t)) > 8 else -1
        shift = base + at - (no - len(t)) if at >= 0 else 0
        if not 0 <= shift <= 4096:
            shift = 0
        a.seek(0)
        b.seek(shift)
        spans, ks, pos = [], [], 0
        while pos < no:
            x = a.read(1 << 20)
            y = b.read(len(x))
            if len(y) < len(x):
                break
            if x != y:
                for o in range(0, len(x), 4096):
                    if x[o:o + 4096] == y[o:o + 4096]:
                        continue
                    for i in range(o, min(o + 4096, len(x)), 16):
                        if x[i:i + 16] != y[i:i + 16]:
                            s, n = pos + i, min(16, len(x) - i)
                            if spans and s - sum(spans[-1]) <= 16:
                                spans[-1] = (spans[-1][0], s + n - spans[-1][0])
                            else:
                                spans.append((s, n))
            if pos < cap:
                ks.append(xor(x, y))
            pos += len(x)
    if not spans:
        return None
    first, last = spans[0], sum(spans[-1])
    if len(spans) == 1 and first[0] == 0:
        tmpl = ('full', 0) if last >= no // 16 * 16 else ('head', _edge(orig, enc, shift, last))
    else:
        tmpl = ('list', spans)
    ks = b''.join(ks)[:last]
    return dict(ks=ks, tmpl=tmpl, shift=shift, grow=ne - no)


def _edge(orig, enc, shift, last):
    """앞부분만 암호화된 경우 바이트 단위의 끝"""
    with open(orig, 'rb') as a, open(enc, 'rb') as b:
        s = max(0, last - 32)
        a.seek(s)
        b.seek(s + shift)
        x, y = a.read(48), b.read(48)
    d = [i for i in range(min(len(x), len(y))) if x[i] != y[i]]
    e = s + d[-1] + 1 if d else last
    return next((z for z in SIZES if 0 <= z - e <= 3), e)      # 마지막 바이트가 우연히 같을 수 있음


def xor(a, b):
    n = min(len(a), len(b))
    return (int.from_bytes(a[:n], 'little') ^ int.from_bytes(b[:n], 'little')).to_bytes(n, 'little')


# ── 키 파일 ─────────────────────────────
def read_keys(path):
    """줄마다  [알고리즘] 키 [IV]  — 키 · IV 는 16 진수 · base64:… · text:…   (# 뒤는 설명)"""
    algs = 'aes-cbc aes-ctr aes-ecb aes-cfb aes-ofb aes-gcm chacha20 salsa20 rc4 xor'.split()
    out = []
    with open(path, encoding='utf-8-sig', errors='replace') as f:
        for no, line in enumerate(f, 1):
            w = line.split('#')[0].split()
            if not w:
                continue
            alg = w.pop(0).lower() if w[0].lower() in algs else ''
            try:
                v = [_bytes(x) for x in w]
            except ValueError:
                raise ValueError('키 파일 %d 째 줄을 읽을 수 없습니다 — [알고리즘] 키 [IV]' % no) from None
            if not 1 <= len(v) <= 2 or not v[0]:
                raise ValueError('키 파일 %d 째 줄: 키가 없거나 칸이 너무 많습니다' % no)
            out.append((alg, v[0], v[1] if len(v) > 1 else None))
    return out


def _bytes(s):
    if s.startswith('base64:'):
        import base64
        return base64.b64decode(s[7:], validate=True)
    return s[5:].encode('utf-8') if s.startswith('text:') else bytes.fromhex(s)


def split_inputs(field):
    """키 칸 → (키 파일들, 공개키 [(n, e, 이름)], 메모리 덤프들) — ; 로 여럿 · 무엇인지는 내용으로 가름"""
    keyf, pubs, dumps = [], [], []
    for p in (x.strip().strip('"') for x in re.split(r'[;\n]', field or '')):
        if not p:
            continue
        if not os.path.isfile(p):
            raise ValueError('파일이 없습니다: ' + p)
        k = rsakey.load_public(p)
        if k:
            pubs.append(k + (os.path.basename(p),))
            continue
        with open(p, 'rb') as h:
            b = h.read(4096)
        (dumps if os.path.getsize(p) > 1 << 20 or b'\0' in b else keyf).append(p)
    return keyf, pubs, dumps


def keys_from_dump(path):
    """생성기: 메모리 덤프 (절전 파일 · 가상 머신 스냅숏) 에서 AES 키 → (진행, [키…])"""
    size, pos, out = os.path.getsize(path), 0, []
    while pos < size:
        for k in native.keyfind(path, pos, min(CHUNK, size - pos)):
            if k not in out:
                out.append(k)
        pos += CHUNK - 256
        yield min(1.0, pos / size), out


# ── 복구 ─────────────────────────────
CHARSETS = ['abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789', 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789', '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz', '0123456789abcdef']
# 공개된 약점의 꼴 — ('hunt', 난수기, 바이트 뽑는 법): 만들어진 IV 가 파일에 적혀 있음 · ('ltc', 난수기): rand → ChaCha20 난수기 → AES-256-CTR
KNOWN = [('hunt', 'glibc', 'byte'), ('hunt', 'msvc', 'byte'), ('hunt', 'glibc', 'word'), ('ltc', 'msvc'), ('ltc', 'glibc')]
SEEDS = KNOWN + [(g, h, a, kn, ivn, m) for a, kn, ivn in (('aes-cbc', 16, 16), ('aes-cbc', 32, 16), ('aes-ctr', 32, 16), ('aes-ctr', 16, 16), ('chacha20', 32, 12), ('chacha20', 32, 8), ('salsa20', 32, 8), ('aes-ecb', 32, 0), ('aes-ecb', 16, 0), ('rc4', 16, 0), ('rc4', 32, 0))
         for m in (('after', 'head', 'zero', 'before') if ivn else ('zero',)) for g in ('glibc', 'msvc') for h in ['byte'] + (['word'] if g == 'glibc' else []) + CHARSETS]


class Recover:
    def __init__(self, scan, out, seeds=True):
        self.s, self.out, self.use_seeds = scan, os.path.abspath(out), seeds
        self.progress, self.now, self.recipes, self.lines, self.boot, self.stop, self.feet = 0.0, '', [], [], {}, False, []
        root, dst = os.path.realpath(scan.root), os.path.realpath(out)
        for a in (root, os.path.realpath(scan.originals) if scan.originals else ''):
            if a and os.path.splitdrive(a)[0] == os.path.splitdrive(dst)[0] and os.path.commonpath([a, dst]) in (a, dst):
                raise ValueError('결과 폴더는 검사 폴더 · 원본 폴더와 겹치지 않는 곳이어야 합니다 (증거를 건드리지 않게)')
        if os.path.isdir(dst) and os.listdir(dst):
            raise ValueError('결과 폴더가 비어 있지 않습니다: ' + out)
        keyf, self.pubs, self.dumps = split_inputs(scan.keyfile)
        self.keys = [k for p in keyf for k in read_keys(p)]
        self.rsa, self.rsa_at, self.rsa_full, self.memo, self.key_src = [], [], 0, [], {}      # 되살린 RSA 개인키 · 잠긴 파일 키가 있던 자리 · 메모리 덤프 소식
        os.makedirs(dst, exist_ok=True)
        self.tmp = os.path.join(self.out, '.work')
        self.tried, self.seeding, self.skip = 0, False, False

    # 만든 것 저장 ----
    def _place(self, f, tmp, sub, name=None):
        d = os.path.join(self.out, sub, os.path.dirname(f['rel']))
        os.makedirs(d, exist_ok=True)
        base, e = os.path.splitext(name or f['orig'])
        k, dst = 1, os.path.join(d, base + e)
        while os.path.exists(dst):
            k += 1
            dst = os.path.join(d, '%s (%d)%s' % (base, k, e))
        os.rename(tmp, dst)
        return os.path.relpath(dst, self.out)

    def _drop(self):
        for n in os.listdir(self.tmp):      # .work 는 이 실행이 만든 곳
            os.remove(os.path.join(self.tmp, n))

    def _src(self, f):
        return os.path.join(self.s.root, f['rel'])

    def _test(self, f, tmp):
        self.tried += 1
        st, why = formats.check(tmp, f['ext'])
        return (st, why) if st != 'bad' else None

    def _trim(self, f, tmp, t):
        """형식이 정한 끝보다 뒤에 붙은 것 (IV · 잠근 키 · 표식) 을 잘라 냄 → (검사 결과, 자른 바이트)"""
        size, end = os.path.getsize(tmp), formats.end(tmp, f['ext'])
        if not end or not 0 < size - end <= 4096:
            return t, 0
        os.truncate(tmp, end)
        t2 = formats.check(tmp, f['ext'])
        if t2[0] == 'bad':
            raise RuntimeError('끝 자리를 잘못 구함: ' + f['rel'])
        return (t2[0], t2[1] + ' · 뒤에 붙은 %d 바이트를 뗌' % (size - end)), size - end

    # ── 한 파일 ──
    def _try(self, f, r):
        """방법 r 로 풀어 봄 → (상태, 설명, 임시 파일) · 아니면 None"""
        src, tmp = self._src(f), os.path.join(self.tmp, 'try')
        off, body = r['off'], f['size'] - r['off']
        block = r['alg'] in ('aes-cbc', 'aes-ecb')
        best, keep = None, os.path.join(self.tmp, 'best')
        for ranges, size in self._layouts(f, r, body):
            if size <= 0:
                continue
            if os.path.exists(tmp):
                os.remove(tmp)
            native.decrypt(src, tmp, r['alg'], r['key'], r['iv'], ranges, off, size)
            if block and sum(ranges[-1]) == off + size and size % 16 == 0:      # PKCS#7 채움 떼기
                with open(tmp, 'r+b') as h:
                    h.seek(max(0, size - 16))
                    last = h.read(16)
                    p = last[-1]
                    if 1 <= p <= 16 and last[-p:] == bytes([p]) * p:
                        h.truncate(size - p)
            t = self._test(f, tmp)
            if not t:                                  # 덧붙은 꼬리 때문에 떨어진 것일 수 있음 → 형식이 말하는 끝에서 자르고 다시 봄
                end = formats.end(tmp, f['ext'])
                now = os.path.getsize(tmp)
                if 0 < now - end <= 4096 and end > 64:
                    os.truncate(tmp, end)
                    t = self._test(f, tmp)
                    if t:
                        size -= now - end
                        t = (t[0], t[1] + ' · 뒤에 붙은 %d 바이트를 뗌' % (now - end))
            if t:
                part = len(ranges) == 1 and sum(ranges[0]) < off + size
                cut, foot = ranges[0][1] if part else 0, body - size
                t, extra = self._trim(f, tmp, t)
                last = (cut, foot + extra)
                if t[0] == 'ok':
                    r['last'] = last
                    return t + (tmp,)
                # 겉 구조만 보는 형식 (hwp · mp4 …) 은 범위가 틀려도 통과함 → 덜 푼 · 더 푼 자리는 난수가 되므로 엔트로피가 가장 낮은 것을 고름
                n = os.path.getsize(tmp)
                e = native.scan(tmp, 0, n, _unit(n))['ent'] - (8 if formats.end(tmp, f['ext']) == n else 0)      # 형식이 말하는 끝과 꼭 맞으면 먼저
                if best is None or e < best[0] - 0.003:
                    best = [e, t, last, 1]
                    os.replace(tmp, keep)
                elif abs(e - best[0]) <= 0.003 and last != best[2]:
                    best[3] += 1
        if best is None:
            return None
        why = best[1][1]
        if best[3] > 1:          # 견줘도 가를 수 없음 (원래 고엔트로피) — 다른 파일에서 배운 범위를 믿되 그렇다고 적음
            why += ' · 암호화 범위는 ' + ('다른 파일에서 배운 것' if r.get('last') else '추정') + ' (이 형식으로는 확인 불가)'
        return best[1][0], why, keep

    def _layouts(self, f, r, body):
        """어디까지 암호화됐는지 후보 (구간들, 쓸 길이) — 아는 것 (원본 비교 · 앞에서 성공한 것 · 엔트로피 경계) 부터"""
        off, seen = r['off'], set()
        feet = ([r['last'][1]] if r.get('last') else []) + self.feet                 # 확실한 것부터: 앞 파일에서 배운 꼬리 · 원본 짝 · IV 자리 · 흔한 길이
        if self.s.pairs and self.s.pairs[0]['grow'] >= off:
            feet.append(self.s.pairs[0]['grow'] - off)
        if r.get('foot') is not None:
            feet.append(r['foot'])
        feet = list(dict.fromkeys(feet + [0, 16, 8, 12, 24, 32, 128, 256, 512]))
        cut, foot = [], feet[0]
        if self.s.tmpl and self.s.tmpl[0] == 'head':
            cut.append(self.s.tmpl[1])
        big, text = f['size'] > 256 << 20, formats.EXT.get(f['ext']) == 'text'
        if f['state'] == 'head' and not cut and f['enc'] and f['enc'][0][0] == 0 and formats.EXT.get(f['ext']) not in formats.SOLID:
            e, u = f['enc'][0][1], f.get('unit', 512)
            cut += [z for z in SIZES if abs(z - e) <= 2 * u] + [e]
        plan = [r['last']] if r.get('last') else []                                    # 앞 파일에서 맞은 모양 그대로
        plan += [(c, foot) for c in cut] + [(0, x) for x in (feet[:2] if big else feet)]
        plan += [(z, foot) for z in SIZES if z not in cut] if not big and not text else []
        if self.s.tmpl and self.s.tmpl[0] == 'list':
            yield [(a + off, n) for a, n in self.s.tmpl[1]], body - max(0, self.s.pairs[0]['grow'] - off)
        if f['state'] == 'stripe':
            yield [(a, n) for a, n in f['enc']], body
        for c, x in plan:
            size = body - x
            q = (off, min(c, size) if c else size), size
            if q in seen or size <= 0:
                continue
            seen.add(q)
            yield [q[0]], size

    # ── 키를 알 때: 알고리즘 · IV 자리 찾기 ──
    def _from_key(self, f, alg, key, iv):
        H, T, ext = f['head'], f['tail'], f['ext']
        n = len(key)
        algs = [alg] if alg else (['aes-cbc', 'aes-ctr', 'aes-gcm', 'aes-ecb', 'aes-cfb', 'aes-ofb'] if n in (16, 24, 32) else []) + (['chacha20', 'chacha20-1', 'salsa20'] if n in (16, 32) else []) + ['rc4', 'xor']
        if alg == 'chacha20':
            algs = ['chacha20', 'chacha20-1']
        for a in algs:
            real, ivns = ('aes-ctr', [12]) if a == 'aes-gcm' else (a, [0] if a in ('aes-ecb', 'rc4', 'xor') else [16] if a.startswith('aes') else [8] if a == 'salsa20' else [12, 8])
            for ivn in ivns:
                fix = (lambda v: v + b'\0\0\0\2') if a == 'aes-gcm' else (lambda v: v)
                cand = [('given', iv, 0)] if iv is not None and ivn else [('none', b'', 0)] if not ivn else [('zero', b'\0' * ivn, 0), ('head', H[:ivn], ivn), ('key', key[:ivn], 0), ('tail', T[-ivn:], 0)]
                for src, v, off in cand:
                    if self._opens(real, key, fix(v), H[off:off + 64], ext):
                        yield dict(alg=real, key=key, iv=fix(v), off=off, how='%s (%s · IV %s)' % (self.key_src.get(key, '키 파일'), a, src), src=src, ivn=ivn, gcm=a == 'aes-gcm', foot=ivn if src == 'tail' else None)
                if iv is None and ivn and a != 'aes-gcm':          # 꼬리 어딘가에 숨은 IV
                    for m, w in formats.magics(ext)[:2]:
                        for at in native.ivscan(real, key, T[-1024:], ivn, H[:16], m, w):
                            yield dict(alg=real, key=key, iv=T[-1024:][at:at + ivn], off=0, how='%s (%s · IV 꼬리 속)' % (self.key_src.get(key, '키 파일'), a), src='pool', ivn=ivn, gcm=False, foot=len(T[-1024:]) - at)

    def _opens(self, alg, key, iv, data, ext):
        if len(data) < 16:
            return False
        d = native.try_key(alg, key, iv, data[:len(data) // 16 * 16])
        if not d:                                  # 키 · IV 길이가 알고리즘과 맞지 않음
            return False
        if formats.EXT.get(ext) == 'text':
            return len(d) >= 32 and formats.looks_text(d)
        return any(all((x ^ y) & z == 0 for x, y, z in zip(d, w, m)) for m, w in formats.magics(ext))

    def _again(self, f, r):
        """다른 파일에서 성공한 방법을 이 파일에 맞춤 (IV 는 이 파일 것)"""
        k = r.get('kind', 'key')
        if k == 'xor':
            yield dict(r)
        elif k == 'key':
            pool = {'head': f['head'][:r['ivn']], 'tail': f['tail'][-r['ivn']:] if r['ivn'] else b''}
            if r['src'] == 'pool':
                iv = f['tail'][len(f['tail']) - r['foot']:][:r['ivn']]
            else:
                iv = pool.get(r['src'])
            if iv is not None and r['src'] in ('head', 'tail', 'pool'):
                yield dict(r, iv=iv + (b'\0\0\0\2' if r['gcm'] else b''))
            else:
                yield dict(r)
        elif k == 'seed':
            for x in self._seed_hits(f, r['spec'], r['delta']):
                yield dict(x, last=r['last']) if r.get('last') else x      # 꼬리 길이 · 암호화 범위도 앞 파일에서 배운 대로

    # ── 시각 씨앗 ──
    def _seed_hits(self, f, spec, delta=None):
        if spec[0] == 'hunt':
            yield from self._hunt(f, spec, delta)
            return
        if spec[0] == 'ltc':
            yield from self._ltc(f, spec, delta)
            return
        g, h, a, kn, ivn, m = spec
        off = ivn if m == 'head' else 0
        iv = f['head'][:ivn] if m == 'head' else b'\0' * ivn
        data = f['head'][off:off + 16]
        if len(data) < 16:
            return
        w = self.s.window * 3600
        text = not formats.magics(f['ext'])
        if text:
            if delta is None:
                return
            c, tests = f['mtime'] + delta, []
            for t in range(int(c) - 160, int(c) + 160, 16):       # 글에는 머리글이 없음 → 가까운 시각만 하나하나
                tests += native.seed(g, h, a, kn, m, iv, ivn, data, b'\0', b'\0', t, t + 15)
            tests.sort(key=lambda x: abs(x[0] - c))
        else:
            tests = []
            for mk, v in formats.magics(f['ext']):
                tests += native.seed(g, h, a, kn, m, iv, ivn, data, mk, v, max(0, f['mtime'] - w), f['mtime'] + w)
        for t, k, v in tests:
            r = dict(kind='seed', spec=spec, alg=a, key=bytes.fromhex(k), iv=bytes.fromhex(v), off=off, delta=t - f['mtime'],
                     how='시각 씨앗 %d (%s · %s rand)' % (t, a, g))
            if not text or self._opens(a, r['key'], r['iv'], f['head'][off:off + 64], f['ext']):
                yield r

    def _hunt(self, f, spec, delta=None):
        H, T, m, w = f['head'], f['tail'][-1024:], f['mtime'], self.s.window * 3600
        lo, hi = (max(0, m - w), m + 60) if delta is None else (m + delta - 600, m + delta + 600)
        for pool, tail in ((H, 0), (T, 1)):
            for t, o, at, r in native.ivhunt(spec[1] + ':' + spec[2], pool, lo, hi) if len(pool) >= 16 else []:
                r, iv = bytes.fromhex(r), pool[at:at + 16]
                for alg, kn in (('aes-cbc', 16), ('aes-cbc', 32), ('aes-ctr', 32), ('aes-ctr', 16), ('aes-cfb', 16), ('aes-cfb', 32)):
                    for k in dict.fromkeys(r[a:a + kn] for a in ((o + 16) % 64, o - kn, 0) if 0 <= a and a + kn <= 64 and not a <= o < a + kn):
                        for off in ([0] if tail else dict.fromkeys([at + 16, (at + 31) // 16 * 16, at + 272, at + 20, at + 24])):
                            if self._opens(alg, k, iv, H[off:off + 64], f['ext']):
                                yield dict(kind='seed', spec=spec, alg=alg, key=k, iv=iv, off=off, delta=t - f['mtime'], foot=len(T) - at if tail else None,
                                           how='시각 씨앗 %d (%s · %s rand · IV 는 파일 %s 에 적힘)' % (t, alg, spec[1], '끝' if tail else '앞 %d 째' % at))

    def _ltc(self, f, spec, delta):
        """씨앗 하나 (= 프로그램을 켠 시각) 를 여러 파일이 나눠 씀 → 한 파일에서 찾으면 나머지는 그 시각만 봄"""
        d, know = f['head'][:64], self.boot.get(spec)
        if len(d) < 48 or not formats.magics(f['ext']) and formats.EXT.get(f['ext']) != 'text':
            return
        for m, v in formats.magics(f['ext']) or [(b'', b'')]:
            if know:
                hits = native.ltc(spec[1], d, m, v, know, know, 256, 4096)
            elif m.count(b'\xff') >= 4:
                hits = []
                for hours, th, files in ((2, 32, 64), (self.s.window, 32, 2)):     # 가까운 시각은 깊이 · 먼 시각은 스레드마다 처음 두 파일만
                    t, end = f['mtime'] + 2, max(0, f['mtime'] - hours * 3600)
                    sure = m.count(b'\xff') >= 8                     # 머리글이 짧으면 우연히 맞을 수 있음 → 멈추지 않고 이어서 찾음
                    while t > end and not (hits and sure) and not self.skip and not self.stop:          # 파일 시각에서 거꾸로
                        hits += native.ltc(spec[1], d, m, v, max(end, t - 599), t, th, files)
                        t -= 600
                        yield None
            else:
                return
            for t, th, k, le, key, iv in hits:
                for alg in ('aes-ctr', 'aes-ctr-le') if le < 0 else ('aes-ctr-le' if le else 'aes-ctr',):
                    if self._opens(alg, bytes.fromhex(key), bytes.fromhex(iv), d, f['ext']):
                        yield dict(kind='seed', spec=spec, alg=alg, key=bytes.fromhex(key), iv=bytes.fromhex(iv), off=0, delta=0, boot=t,
                                   how='시각 씨앗 %d → ChaCha20 난수기 (스레드 %d 의 %d 째 파일 · AES-256-CTR · %s rand)' % (t, th + 1, k + 1, spec[1]))

    # ── 되풀이 XOR ──
    def _xor(self, f):
        path, size = self._src(f), f['size']
        for k in _implied(f['head'], f['ext']):
            yield dict(kind='xor', alg='xor', key=k, iv=b'', off=0, how='되풀이 XOR 열쇠 %d 바이트 (머리글에서)' % len(k))
        w = f.get('weave') or (not f['period'] and _weave(path, size, 0))
        if w:
            crc = formats.EXT.get(f['ext']) in ('png', 'zip', 'gz')
            for m, v in formats.magics(f['ext']) or [(b'', b'')]:
                # 머리글은 검산에도 쓰이므로 끼워 맞추지 않음: 통계만으로 구한 흐름이 머리글과 반 넘게 맞아야 믿음
                know = {i: b ^ c for i, (a, b, c) in enumerate(zip(m, v, f['head'][:w[0]])) if a == 255}
                if sum(w[2][i] == k for i, k in know.items()) * 2 < len(know):
                    continue
                k = bytearray(w[2])
                for i, c in know.items():
                    k[i] = c
                if not crc and any(g < 9 for i, g in enumerate(w[3]) if i not in know):      # 흐릿한 자리가 있으면 CRC 가 있는 형식만 맡김
                    continue
                k = bytes(k) + bytes(w[1] - w[0])
                if self._opens('xor', k, b'', f['head'][:192], f['ext']):
                    yield dict(kind='xor', alg='xor', key=k, iv=b'', off=0, weave=1, how='되풀이된 흐름 %d 바이트를 바이트 분포로 구함 (%d 바이트마다)' % (w[0], w[1]))
            if f.get('weave'):
                return
        p = f['period'] or _xor_period(path, size)
        for per in ([p] if p else []) + ([1] if p != 1 else []):
            for plain in ((0x20, 0, 0x65) if formats.EXT.get(f['ext']) == 'text' else (0, 0x20, 0xff)):
                key = bytearray.fromhex(native.xor_key(path, 0, min(size, 16 << 20), per, plain))
                if not any(key):
                    continue
                cands = [bytes(key)]
                for m, v in formats.magics(f['ext']):          # 머리글로 앞자리를 바로잡음 (통계로 구한 것이 반은 맞을 때만 — 끼워 맞춘 머리글로 검산하지 않게)
                    k2 = bytearray(key)
                    hit = [key[i] == b ^ c for i, (a, b, c) in enumerate(zip(m, v, f['head'])) if a == 255 and i < per]
                    if sum(hit) * 2 < len(hit):
                        continue
                    for i, (a, b, c) in enumerate(zip(m, v, f['head'])):
                        if a and i < per:
                            k2[i] = b ^ c
                    cands.insert(0, bytes(k2))
                if formats.EXT.get(f['ext']) == 'text':
                    cands = [_text_key(path, per)]
                for k in dict.fromkeys(cands):
                    if self._opens('xor', k, b'', f['head'][:max(64, min(1024, per))], f['ext']):
                        yield dict(kind='xor', alg='xor', key=k, iv=b'', off=0, how='되풀이 XOR 열쇠 %d 바이트 (통계로)' % per)

    # ── 키 흐름 재사용 ──
    def _stream(self, f, part=False):
        ks, t = self.s.ks, self.s.tmpl
        if not ks or not self.s.pairs:
            return None
        p = max(self.s.pairs, key=lambda p: len(p['ks']))
        shift, size = p['shift'], f['size'] - p['grow']
        if size <= 0:
            return None
        need = size if t[0] == 'full' else min(size, t[1]) if t[0] == 'head' else size
        period = next((q for q in range(1, min(1025, len(ks) // 3)) if ks[:4096] == (ks[:q] * (4096 // q + 1))[:len(ks[:4096])]), 0) if len(ks) >= 48 else 0
        if period:                                 # 흐름이 되풀이됨 = XOR 열쇠 → 끝까지 풀 수 있음
            ks = (ks[:period] * (need // period + 1))[:need]
        n = min(len(ks), need)
        if (n < need) != part:
            return None
        tmp = os.path.join(self.tmp, 'try')
        if os.path.exists(tmp):
            os.remove(tmp)
        with open(self._src(f), 'rb') as h, open(tmp, 'xb') as g:
            h.seek(shift)
            left, pos = (n if part else size), 0
            while left > 0:
                b = h.read(min(left, 1 << 20))
                if not b:
                    break
                k = ks[pos:min(pos + len(b), n)]
                g.write(xor(b, k) + b[len(k):])
                pos += len(b)
                left -= len(b)
        if part:
            return 'part', '앞 %s 만 (원본이 더 큰 짝이 있으면 더 풀림)' % human(n), tmp
        r = self._test(f, tmp)
        return r + (tmp,) if r else None

    # ── 키 없이 건지기 ──
    def _salvage(self, f, src, enc):
        kind, tmp = formats.EXT.get(f['ext']), os.path.join(self.tmp, 's-' + os.path.basename(f['orig']))
        try:
            if kind == 'zip':
                return salvage.rescue_zip(src, tmp)
            if kind == 'pdf':
                return salvage.rescue_pdf(src, tmp)
            if kind == 'text' and enc:
                return salvage.rescue_text(src, tmp, enc)
        except (OSError, ValueError, IndexError, MemoryError) as e:
            self.lines.append('건지기 실패 %s: %s' % (f['rel'], e))
            self._drop()
        return [], ''

    def _text_lost(self, f):
        """글 파일에서 잃은 구간 — 칸 경계에 걸린 산 글자까지 되찾음"""
        out = []
        with open(self._src(f), 'rb') as h:
            for a, n in _ranges(f['runs'], f['unit'], f['size'], 'RHDZC'):
                if a + n < f['size']:
                    h.seek(max(a, a + n - f['unit']))
                    b = h.read(min(n, f['unit']))
                    cut = max((i for i, c in enumerate(b) if c < 9 or 13 < c < 32 or c == 127), default=-1) + 1
                    while cut < len(b) and formats._decode(b[cut:]) is None:
                        cut += 1
                    n -= len(b) - cut
                out.append((a, n))
        return out

    # ── 전체 ──
    def run(self):
        need = 2.2 * sum(f['size'] for f in self.s.files if f['state'] in HURT + ('renamed',)) + (64 << 20)
        need += 3 * max([os.path.getsize(d) for d in self.dumps if hiber.looks(d)] or [0])      # 풀린 절전 파일 (하나씩 풀고 지움)
        if shutil.disk_usage(self.out).free < need:
            raise ValueError('결과 폴더의 빈 공간이 모자랍니다 (%s 필요)' % human(need))
        os.makedirs(self.tmp, exist_ok=False)
        try:
            yield from self._run()
        finally:
            self._drop()
            os.rmdir(self.tmp)
        self._report()
        self.progress = 1.0

    def _done(self, f, st, why, tmp, how):
        f['sha256'] = sha(self._src(f))
        f['out'] = [self._place(f, tmp, 'recovered')]
        f['result'], f['how'], f['proof'] = 'ok' if st == 'ok' else 'weak', how, why

    def _run(self):
        s = self.s
        for f in s.files:
            f['result'], f['how'], f['proof'], f['out'] = '', '', '', []
        todo = [f for f in s.files if f['state'] in HURT + ('renamed',)]
        for f in s.files:                          # 검사 폴더에 공개키 파일 (WannaCry 의 00000000.pky) 이 있으면 씀
            if f['size'] <= 65536 and (f['head'][:2] in (b'\x06\x02', b'\x07\x02') or f['head'][:10] == b'-----BEGIN'):
                k = rsakey.load_public(self._src(f))
                if k and k[0] not in [x[0] for x in self.pubs]:
                    self.pubs.append(k + (f['rel'],))
        yield from self._memory()
        # 내용까지 확인되는 형식 · 머리글이 뚜렷한 작은 파일부터 → 방법을 찾으면 나머지에 바로 씀
        todo.sort(key=lambda f: (f['state'] != 'renamed', formats.EXT.get(f['ext']) not in formats.SURE, not formats.magics(f['ext']), f['size']))
        steps = 2 * len(todo) + 1
        left = []
        for i, f in enumerate(todo):
            self.progress, self.now = i / steps, f['rel']
            yield
            if f['state'] == 'renamed':
                tmp = os.path.join(self.tmp, 'try')
                shutil.copyfile(self._src(f), tmp)
                st, why = formats.check(tmp, f['kind'])
                self._done(f, st, why, tmp, '이름만 되돌림')
            elif not self._solve(f):
                left.append(f)
        # 처음에 못 푼 것도 나중에 찾은 방법으로 한 번 더
        if self.recipes:
            left = [f for f in left if not self._solve(f, again=True) and not (self.feet and f['state'] == 'xor' and self._solve(f))]
            yield
        weak = self.s.ks4 and '모든 파일이 같은 키 흐름을 씀 → 온전한 원본 하나를 주면 풀림' or next(('같은 폴더의 다른 파일에서 되풀이 XOR 임을 확인' for r in self.recipes if r['alg'] == 'xor'), '')
        if left and self.use_seeds and weak:
            self.lines.append('시각 씨앗은 찾지 않음 — ' + weak)
        elif left and self.use_seeds:
            self.seeding = True
            yield from self._seeds(left, steps, len(todo))
            self.seeding = False
            left = [f for f in left if not f['result']]
        for i, f in enumerate(left):
            self.progress, self.now = (steps / 2 + i) / steps, f['rel']
            yield
            self._rest(f)
        self._keep_rsa()

    # 메모리 덤프 ----
    def _memory(self):
        for i, d in enumerate(self.dumps):
            name, raw = os.path.basename(d), None
            if hiber.looks(d):                         # 절전 파일 → 먼저 풀어 날 메모리로
                raw, st = os.path.join(self.tmp, 'hiber-%d.raw' % i), {}
                for p, st in hiber.unpack(d, raw):
                    self.now = '절전 파일 풀기 %d%% — %s' % (p * 100, name)
                    yield
                self.memo.append('절전 파일 %s: %s' % (name, hiber.describe(st)))
                if not st['bytes']:
                    self.memo.append('절전 파일 %s: 압축된 메모리를 찾지 못함 — 비었거나 (깨어난 뒤 지워짐) 모르는 형식' % name)
                    os.remove(raw)
                    continue
                d = raw
            yield from self._dump(d, ('절전 파일 ' if raw else '메모리 덤프 ') + name)
            if raw:
                os.remove(raw)

    def _dump(self, d, name):
        """메모리 덤프 하나에서 AES 키 · RSA 소수"""
        ks = []
        for p, ks in keys_from_dump(d):
            self.now = '메모리 덤프에서 AES 키 찾기 %d%% — %s' % (p * 100, name)
            yield
        for k in ks:
            if ('', bytes.fromhex(k), None) not in self.keys:
                self.keys.append(('', bytes.fromhex(k), None))
                self.key_src[bytes.fromhex(k)] = name + '에서 찾은 AES 키'
        self.memo.append('%s: AES 키 %d 개' % (name, len(ks)))
        pubs = [x[:2] for x in self.pubs] or rsakey.moduli_in_dump(d)
        if not pubs:
            if any(f['head'][:8] == b'WANACRY!' for f in self.s.files):
                    self.memo.append('%s: RSA 공개키를 몰라 소수를 찾지 않음 — 공개키 파일 (WannaCry 는 작업 폴더의 00000000.pky) 을 키 칸에 함께 넣으세요' % name)
            return
        found = {}
        for p, found in rsakey.find_primes(d, pubs):
            self.now = '메모리 덤프에서 RSA 소수 찾기 %d%% — %s' % (p * 100, name)
            yield
        for n, e in pubs:
            if n in found and n not in [k.n for k in self.rsa]:
                k = rsakey.Private(n, e, *found[n])
                k.given, k.used, k.wcry = bool(self.pubs), 0, 0
                self.rsa.append(k)
                self.memo.append('%s: RSA-%d 개인키를 되살림 — 소수가 %s 에 남아 있었음' % (name, n.bit_length(), k.where))
        if not found:
            self.memo.append('%s: RSA 소수를 찾지 못함 (공개키 %d 개로 찾음) — 재부팅했거나 메모리가 다시 쓰였거나 다른 키' % (name, len(pubs)))

    def _keep_rsa(self):
        """되살린 개인키를 결과 폴더에 — 쓴 것 · 사람이 준 공개키와 짝인 것만 (덤프에서 주운 남의 키는 내놓지 않음)"""
        for k in self.rsa:
            if not (k.given or k.used):
                continue
            d = os.path.join(self.out, 'rsa')
            os.makedirs(d, exist_ok=True)
            name = 'RSA-%d_%08x' % (k.n.bit_length(), k.n & 0xffffffff)
            with open(os.path.join(d, name + '.pem'), 'xb') as h:
                h.write(k.pem())
            out = ['rsa/%s.pem' % name]
            if k.wcry and not os.path.exists(os.path.join(d, '00000000.dky')):
                with open(os.path.join(d, '00000000.dky'), 'xb') as h:
                    h.write(k.blob())
                out.append('rsa/00000000.dky (WannaCry 자체의 Decrypt 단추가 읽는 꼴)')
            self.memo.append('되살린 개인키: %s — 이 컴퓨터의 파일을 여는 열쇠이니 잘 보관하세요 (파일 %d 개에 씀)' % (' · '.join(out), k.used))

    def _rsa(self, f):
        """되살린 RSA 개인키로 파일에 붙은 잠긴 키를 풂 — WannaCry 꼴은 바로 · 그 밖에는 머리 · 꼬리에서 PKCS#1 블록을 찾음"""
        src = self._src(f)
        for k in self.rsa:
            w = rsakey.wannacry(f['head'], k.k)
            if w:
                key = k.unwrap(w[0])
                if not key or len(key) != 16:
                    continue
                body = (f['size'] - w[2]) // 16 * 16
                tmp = os.path.join(self.tmp, 'try')
                if os.path.exists(tmp):
                    os.remove(tmp)
                native.decrypt(src, tmp, 'aes-cbc', key, bytes(16), [(w[2], body)], w[2], body)
                if w[1] <= body:
                    os.truncate(tmp, w[1])
                t = self._test(f, tmp)
                if t:
                    k.used, k.wcry = k.used + 1, 1
                    self._done(f, *t, tmp, 'RSA 개인키 (메모리에 남은 소수로 되살림) → WannaCry 파일 키 → AES-128-CBC')
                    return True
                continue
            if f['head'][:8] == b'WANACRY!':
                continue
            seen = set(self.rsa_at)
            places = [x for x in rsakey.spots(f['head'], f['tail'], k.k) if x[:2] in seen]
            if not places or self.rsa_full < 4:          # 자리를 아직 모르면 머리 · 꼬리를 모두 봄 (파일마다 1 초쯤)
                places += [x for x in rsakey.spots(f['head'], f['tail'], k.k) if x[:2] not in seen]
                self.rsa_full += bool(self.rsa_at)
            for side, at, block in places:
                m = k.unwrap(block)
                for key, iv in rsakey.splits(m) if m else []:
                    for r in self._rsa_ways(f, side, at, k.k, key, iv):
                        t = self._try(f, r)
                        if t:
                            k.used += 1
                            if (side, at) not in self.rsa_at:
                                self.rsa_at.insert(0, (side, at))
                            self._done(f, *t, r['how'])
                            return True
        return False

    def _rsa_ways(self, f, side, at, k, key, iv):
        """풀어낸 키 · IV 로 맞는 알고리즘 · 자리를 고름"""
        off, foot = (at + k, 0) if side == 'head' else (0, at + k)
        with open(self._src(f), 'rb') as h:
            h.seek(off)
            H = h.read(64 + 16)
        ivs = [(iv, 0)] if iv else [(b'\0' * 16, 0), (H[:16], 16), (key[:16], 0)]
        algs = [a for a in ('aes-cbc', 'aes-ctr', 'aes-cfb', 'aes-ofb') if len(key) in (16, 24, 32)] if not iv or len(iv) == 16 else ['chacha20'] if len(iv) == 12 else ['salsa20'] if len(iv) == 8 else []
        where = '%s %d 째' % ('머리' if side == 'head' else '끝에서', at)
        for a in algs:
            for v, skip in ivs:
                if len(v) == 16 or a != 'aes-cbc':
                    if self._opens(a, key, v, H[skip:skip + 64], f['ext']):
                        yield dict(alg=a, key=key, iv=v, off=off + skip, foot=foot, src='rsa', ivn=len(v), gcm=False,
                                   how='RSA 개인키 (메모리에 남은 소수로 되살림) → 파일 %s 의 잠긴 키 → %s-%d' % (where, a, len(key) * 8))
        if not iv and len(key) == 32 and self._opens('chacha20', key, b'\0' * 12, H[:64], f['ext']):
            yield dict(alg='chacha20', key=key, iv=b'\0' * 12, off=off, foot=foot, src='rsa', ivn=12, gcm=False, how='RSA 개인키 → 파일 %s 의 잠긴 키 → chacha20' % where)

    def _solve(self, f, again=False):
        if not f['ext']:
            f['proof'] = '원래 형식을 몰라 확인할 수 없음'
            return False
        if not again and self.rsa and self._rsa(f):
            return True
        t = None if again else self._stream(f)
        if t:
            self._done(f, *t, '키 흐름 재사용 (원본 짝에서)')
            return True
        tests = [x for r in self.recipes for x in self._again(f, r)]
        if not again:
            for alg, key, iv in self.keys:
                tests = _chain(tests, self._from_key(f, alg, key, iv))
            tests = _chain(tests, self._xor(f) if f['state'] in ('xor', 'full', 'damaged', 'head', 'stripe') and formats.EXT.get(f['ext']) else [])
        for r in tests:
            t = self._try(f, r)
            if t:
                self._done(f, *t, r['how'])
                if r.get('last') and not r['last'][0] and r['last'][1] not in self.feet:
                    self.feet.append(r['last'][1])
                key = _rid(r)
                same = next((q for q in self.recipes if q['id'] == key), None)
                if not same:
                    self.recipes.append(dict(r, id=key))
                elif r.get('last') and r['last'][0]:       # 앞부분만 암호화하는 길이를 새로 알아냄
                    same['last'] = r['last']
                return True
        return False

    def _seeds(self, left, steps, done):
        """약한 키 (시각 씨앗) — 무작위 키를 쓰는 것이 확실한 파일 (WannaCry 표식) 은 뺌 · 머리글이 뚜렷한 파일 둘까지만 모든 꼴을 해 보고, 맞으면 나머지에 씀"""
        probe = [f for f in left if not f['head'].startswith(b'WANACRY!') and any(m.count(b'\xff') >= 4 for m, _ in formats.magics(f['ext'])) and f['state'] in ('full', 'head', 'stripe')]
        first = sorted(probe, key=lambda f: f['mtime'])[:2]       # 가장 먼저 잠긴 파일 = 프로그램을 켠 시각에 가장 가까움
        probe = probe[:2]
        jobs = [(f, spec) for i, f in enumerate(probe) for spec in SEEDS if not i or spec[0] in ('hunt', 'ltc') or spec[1] in ('byte', 'word')]      # 둘째 파일은 흔한 꼴만
        for j, (f, spec, r) in enumerate(self._hits(jobs, first)):
            self.now = '시각으로 만든 약한 키 찾기 %d / %d — %s' % (min(j + 1, len(jobs)), len(jobs), f['name'])
            self.progress = (done + min(1.0, j / len(jobs)) * len(left)) / steps
            yield
            if self.skip:
                self.lines.append('시각 씨앗 찾기를 도중에 건너뜀 — 다시 돌리면 더 풀릴 수 있음')
                return
            for r in r or []:
                t = self._try(f, r)
                if t:
                    if 'boot' in r:
                        self.boot[spec] = r['boot']
                    self._done(f, *t, r['how'])
                    self.recipes.append(dict(r, id=_rid(r)))
                    for g in left:
                        if not g['result']:
                            self.now = g['rel']
                            yield
                            self._solve(g, again=True)
                    return

    def _hits(self, jobs, first):
        """생성기: (파일, 꼴, 맞은 것들) 을 차례대로 — 명령줄에서는 코어마다 하나씩 나눠 돌림"""
        n = native.workers()
        seen = {}
        for i, (f, spec) in enumerate(jobs):
            if spec[0] == 'ltc':
                jobs[i] = first[min(seen.get(spec, 0), len(first) - 1)], spec
                seen[spec] = seen.get(spec, 0) + 1
        if n == 1:
            for f, spec in jobs:
                got = []
                for r in self._seed_hits(f, spec):
                    if r is None:                  # 오래 걸리는 찾기의 숨 고르기
                        yield f, spec, None
                    else:
                        got.append(r)
                yield f, spec, got
            return
        import concurrent.futures
        with concurrent.futures.ThreadPoolExecutor(n) as pool:
            run = [pool.submit(lambda f, spec: [r for r in self._seed_hits(f, spec) if r and not self.skip], *x) for x in jobs]
            try:
                for (f, spec), q in zip(jobs, run):
                    while not q.done():
                        concurrent.futures.wait([q], timeout=0.05)
                        if self.skip:
                            yield f, spec, None
                    yield f, spec, q.result()
            finally:
                self.stop = True
                pool.shutdown(wait=True, cancel_futures=True)
                self.stop = False

    def _rest(self, f):
        """풀지 못한 파일 — 남은 구간에서 건질 수 있는 것만"""
        src = self._src(f)
        t = self._stream(f, part=True)
        got, why, how = [], '', '남은 구간에서 건짐'
        if t:
            os.rename(t[2], os.path.join(self.tmp, 'part'))
            part = os.path.join(self.tmp, 'part')
            got, why = self._salvage(f, part, [(os.path.getsize(part), f['size'] - os.path.getsize(part))] if formats.EXT.get(f['ext']) == 'text' else [])
            how = '키 흐름 재사용 — 앞부분만'
            why = t[1] + (' · ' + why if why else '')
            if not got:
                got = [part]
        else:
            got, why = self._salvage(f, src, self._text_lost(f) if formats.EXT.get(f['ext']) == 'text' and f['state'] != 'full' and f['state'] != 'xor' else [])
        if got:
            f['sha256'] = sha(src)
            base = f['orig']
            f['out'] = [self._place(f, p, 'partial', base + ('.본문.txt' if p.endswith('.본문.txt') else '') if p.startswith(os.path.join(self.tmp, 's-')) else base) for p in got]
            f['result'], f['how'], f['proof'] = 'part', how, why
        else:
            f['result'] = 'no'
            f['proof'] = f['proof'] or '맞는 키를 찾지 못함 — 암호문은 온전하므로 그대로 보관 (나중에 키 · 도구가 공개될 수 있음)'
        self._drop()

    def _report(self):
        s = self.s
        c = collections.Counter(f['result'] for f in s.files if f['result'])
        gone = [f for f in s.files if f['state'] in GONE]
        head = ['Rescue 보고서 — %s' % stamp(time.time()), '검사한 폴더: ' + s.root, ''] + ['[양상]'] + s.lines
        head += ['', '[결과]', '복구됨 (내용까지 확인) %d · 복구됨 (겉 구조만 확인) %d · 부분 복구 %d · 못 함 %d · 내용이 없어져 복구 불가 %d' % (c['ok'], c['weak'], c['part'], c['no'], len(gone)), '']
        for f in s.files:
            if f['result'] or f in gone:
                f['pattern'] = pattern.rows(s, f)
                head.append('%s  [%s → %s]' % (f['rel'], STATES[f['state']][0], RESULT.get(f['result'], '복구 불가')))
                head += ['    %s' % x for x in (f['why'], f['how'] and '방법: ' + f['how'], f['proof'] and '확인: ' + f['proof'], f['out'] and '파일: ' + ', '.join(f['out'])) if x]
                head += ['    · %s: %s (%s)' % r[:3] for r in f['pattern'] if r[0] in ('범위', '난수성', '방식', '열쇠 쓰임')]
        head += ['', '[다음에 할 일]', '· 암호화된 원본은 지우지 말고 그대로 보관하세요.', '· 공식 복호화 도구 확인:'] + ['    ' + x for x in families.SITES]
        head += s.errors and ['', '[읽지 못한 파일]'] + s.errors
        head += self.memo and ['', '[메모리 덤프 · RSA]'] + self.memo
        head += self.lines and ['', '[참고]'] + self.lines
        with open(os.path.join(self.out, 'report.txt'), 'x', encoding='utf-8') as h:
            h.write('\n'.join(head) + '\n')
        skip = ('head', 'tail', 'runs', 'unit', 'kind', 'weave')
        js = dict(root=s.root, patterns=s.lines, memory=self.memo, errors=s.errors, files=[{k: v for k, v in f.items() if k not in skip} for f in s.files],
                  recipes=[dict(alg=r['alg'], key=r['key'].hex() if r.get('kind') != 'seed' else '(파일마다 다름)', how=r['how']) for r in self.recipes])
        with open(os.path.join(self.out, 'report.json'), 'x', encoding='utf-8') as h:
            json.dump(js, h, ensure_ascii=False, indent=1)
        self.counts = dict(ok=c['ok'], weak=c['weak'], part=c['part'], no=c['no'], gone=len(gone))


RESULT = {'ok': '복구됨', 'weak': '복구됨 (겉만 확인)', 'part': '부분 복구', 'no': '못 함'}


def _rid(r):
    return r['alg'], r.get('kind', 'key'), r.get('src'), r['spec'] if r.get('kind') == 'seed' else r['key']


def _chain(a, b):
    yield from a
    yield from b


def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        while b := f.read(1 << 20):
            h.update(b)
    return h.hexdigest()


def _text_key(path, per):
    """글의 되풀이 XOR: 자리마다 '풀었을 때 가장 글다운' 바이트를 고름 (빈칸 · 글자 · UTF-8 한글)"""
    with open(path, 'rb') as f:
        b = f.read(per * 4096 if per < 256 else 1 << 20)
    good = [0.0] * 256
    for c in range(256):
        good[c] = 3 if c in b' etaoin' else 2 if chr(c).isalnum() and c < 128 else 1.5 if c in b'\n,.' or 0xea <= c <= 0xed else 1 if 32 <= c < 127 or 0x80 <= c < 0xc0 else 0.5 if c in b'\r\t' else -8 if c < 32 or c == 127 or c > 0xf4 else -2
    key = bytearray()
    for i in range(per):
        n = collections.Counter(b[i::per])
        key.append(max(range(256), key=lambda k: sum(v * good[c ^ k] for c, v in n.items())))
    return bytes(key)
