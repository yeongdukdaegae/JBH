"""암호화 양상 — 파일 하나를 자세히 봄: 엔트로피 곡선 · 바이트 분포 · 범위 · 방식 · 열쇠 쓰임 · 덧붙은 것 · 같은 무리 · 풀 길
바이트만으로 말할 수 있는 것과 없는 것을 가려, 줄마다 확신 (확인 · 유력 · 짐작 · 모름) 을 붙임"""
import functools
import math
import os
import re

import formats
import native

PARTS = 96
HEADS = [(b'Salted__', 'OpenSSL enc (암호 글 + 소금)'), (b'age-encryption.org', 'age'), (b'-----BEGIN PGP', 'PGP'), (b'WANACRY!', 'WannaCry 표식'), (b'LUKS\xba\xbe', 'LUKS')]


@functools.lru_cache(4096)
def _full(n):
    """난수 n 바이트의 엔트로피 기댓값 — 작은 칸은 난수라도 8 비트가 안 나오므로 이것에 견줌"""
    if n >= 1 << 16:
        return 8.0
    p, h = math.exp(-n / 256), 0.0                  # 바이트 값 하나가 k 번 나올 확률 (푸아송)
    for k in range(1, int(n / 256 + 12 * math.sqrt(n / 256) + 30)):
        p *= n / 256 / k
        h += p * k * math.log2(k) if k > 1 else 0
    return max(0.1, math.log2(n) - h * 256 / n) if n > 1 else 1.0


def curve(s, f, parts=PARTS):
    """→ [[시작, 길이, 엔트로피, 난수에 견준 비율 0 ~ 1, 갈래] …]   갈래: R 난수 수준 · H 눌린 자료 수준 · D 글 · 그 밖의 자료 · Z 한 값"""
    size = f['size']
    if not size:
        return []
    n = max(1, min(parts, size // 256))
    r, out = native.curve(os.path.join(s.root, f['rel']), size, n), []
    for i, (m, e, c) in enumerate(zip(r['n'], r['ent'], r['chi'])):
        a, b = size * i // n, size * (i + 1) // n
        q = min(1.0, e / _full(int(m))) if m else 0.0
        k = 'Z' if e == 0 else 'R' if m >= 256 and c < 357 else 'H' if q > 0.93 else 'D'
        out.append([a, b - a, e, q, k])
    import engine
    if engine.squeezed(os.path.join(s.root, f['rel']), f):      # 구조가 맞거나 잘리기만 한 압축 파일의 고엔트로피는 압축
        for x in out:
            x[4] = 'H' if x[4] == 'R' else x[4]
    return out


def _solid(f):
    return formats.EXT.get(f['ext']) in formats.SOLID | {'pdf'}


def _alive(s, f):
    """앞부분만 암호화된 PDF · ZIP · PNG: 살아 있는 첫 조각의 자리 (없으면 0) → 암호화는 그 앞에서 끝남"""
    find = {'pdf': rb'\d+ \d+ obj\b', 'zip': rb'PK\x03\x04', 'png': rb'IDAT'}.get(formats.EXT.get(f['ext']))
    if f['state'] != 'head' or not find:
        return 0
    with open(os.path.join(s.root, f['rel']), 'rb') as h:
        m = re.search(find, h.read(16 << 20))
    return m.start() if m else 0


def spread(s, f):
    """암호화된 듯한 구간 (없으면 파일 전체) 의 바이트 분포 → (개수 256 개, 본 바이트 수, 카이제곱)"""
    path = os.path.join(s.root, f['rel'])
    part = [r for r in f['enc'] if r[1] >= f.get('unit', 512)] if f['state'] in ('head', 'stripe') and not _solid(f) else []
    h, n = [0] * 256, 0
    for a, m in (part or [(0, f['size'])])[:64]:
        if n >= 16 << 20:
            break
        r = native.hist(path, a, min(m, (16 << 20) - n))
        h, n = [x + y for x, y in zip(h, r['h'])], n + r['n']
    return h, n, sum((x - n / 256) ** 2 for x in h) * 256 / n if n else 0.0


def rows(s, f):
    """→ [(항목, 양상, 근거, 확신)]"""
    import engine
    if f['state'] == 'empty':
        return [('판정', '빈 파일', f['why'], '확인'), ('풀 길', '없음 — 백업 · 지워진 원본 찾기 (rescue.py carve)', '남은 바이트가 없음', '확인')]
    st, hu = f['state'], engine.human
    locked = st in engine.HURT + ('suspect',) and st != 'damaged'
    pair = next((p for p in s.pairs if p['rel'] == f['rel']), None)
    solved = f.get('result') in ('ok', 'weak') and st != 'renamed' and f.get('how')
    out = [('판정', engine.STATES[st][0], f['why'], '확인' if st in ('ok', 'wiped', 'note') else '유력')]
    # ── 범위 ──
    big = [r for r in f['enc'] if r[1] >= f.get('unit', 512)]
    part = sum(r[1] for r in big) / f['size']
    edge = _alive(s, f)
    if pair:
        out.append(('범위', engine.show(pair['tmpl']), '온전한 원본과 바이트마다 견줌', '확인'))
    elif st == 'full' and _solid(f) and f['size'] < 3 * engine.WIN:
        out.append(('범위', '전체인 듯 (%s)' % hu(f['size']), '원래 눌린 형식이고 작아서 암호문과 못 가름', '짐작'))
    elif st in ('full', 'suspect'):
        out.append(('범위', '전체 (%s)' % hu(f['size']), '끝까지 난수 수준', '유력'))
    elif f.get('weave'):
        out.append(('범위', '%d 바이트마다 앞 %d 바이트 — 전체의 %d%%' % (f['weave'][1], f['weave'][0], 100 * f['weave'][0] // f['weave'][1]), '나머지는 원래 그대로 — 그 분포와 견줘 찾음', '유력'))
    elif st == 'xor':
        out.append(('범위', '전체 (%s)' % hu(f['size']), '규칙이 파일 곳곳에서 되풀이됨', '유력'))
    elif edge:
        out.append(('범위', '앞 %s 안쪽만 — 전체의 %d%% 까지' % (hu(edge), max(1, 100 * edge // f['size'])), '그 뒤에 온전한 조각이 남아 있음', '유력'))
    elif st in ('head', 'stripe') and not _solid(f):
        gap = engine._step(big)
        out.append(('범위', ('앞 %s 만' % hu(big[0][1]) if st == 'head' else '%s 씩 %d 곳%s' % (hu(big[0][1]), len(big), gap)) + ' — 전체의 %d%%' % max(1, part * 100), '%s 칸으로 나눠 난수 같은 칸을 셈' % hu(f['unit']), '유력'))
    elif st in ('head', 'stripe'):
        out.append(('범위', '일부만', f['why'], '짐작'))
    elif st == 'wiped':
        out.append(('범위', '전체를 덮어씀', '모든 칸이 한 값', '확인'))
    # ── 난수성 ──
    h, n, chi = spread(s, f)
    if n >= 4096 and not (st in ('head', 'stripe') and _solid(f)) and st not in ('ok', 'weak', 'renamed', 'note', 'wiped', 'unknown'):
        what = 'χ² %.0f (난수면 255 ± 23 · %s)' % (chi, hu(n))
        if chi < engine.CHI:
            out.append(('난수성', '고른 난수 — 제대로 된 암호문 · 난수 덮어쓰기' if n >= engine.WIN else '난수 수준 (작아서 눌린 자료와 못 가를 수 있음)', what, '유력' if n >= engine.WIN else '짐작'))
        else:
            out.append(('난수성', '치우침 — 약한 암호 · 눌린 자료가 섞임' if locked else '치우침 — 암호문이 아님', what, '유력'))
    # ── 방식 · 열쇠 ──
    if solved:
        out.append(('방식', f['how'], '실제로 풀어서 %s' % ('내용까지 맞음' if f['result'] == 'ok' else '겉 구조가 맞음'), '확인'))
    elif locked:
        out.append(('방식',) + _cipher(s, f, pair))
    if locked:
        out.append(('열쇠 쓰임',) + _key(s, f, solved))
    # ── 덧붙은 것 ──
    add = []
    if f['name'] != f['orig']:
        add.append('이름 %s' % f['name'][len(f['orig']):] if f['name'].startswith(f['orig']) else '이름이 바뀜')
    if pair and pair['grow']:
        add.append('%d 바이트' % pair['grow'] + (' (앞 %d)' % pair['shift'] if pair['shift'] else ''))
    if locked:
        add += ['%s 표식 %d 바이트' % (w, len(m)) + (' "%s"' % m.decode() if re.fullmatch(rb'[\x20-\x7e]+', m) else '') for w, m in s.marks.items() if (f['head'].startswith(m) if w == '앞' else f['tail'].endswith(m))]
    if add:
        out.append(('덧붙은 것', ' · '.join(add), '이름 · 크기 · 다른 파일과의 공통점', '확인'))
    # ── 같은 무리 ──
    if locked or st in engine.GONE + ('damaged',):
        sign = lambda g: (g['state'], g['name'] != g['orig'], s.shared(g))
        same = [g['name'] for g in s.files if g is not f and sign(g) == sign(f)]
        out.append(('같은 양상', '이 폴더에 %d 개 더' % len(same) if same else '이 파일뿐', ', '.join(same[:4]) + (' …' if len(same) > 4 else '') if same else '판정 · 이름 · 열쇠 쓰임이 같은 다른 파일이 없음', '확인'))
    out.append(('풀 길',) + _way(s, f, h, part))
    return out


def _cipher(s, f, pair):
    import engine
    if f.get('weave'):
        return '흐름 암호 — 같은 %d 바이트 흐름을 되풀이' % f['weave'][0], 'Black Basta (2022.11 ~ 2023.12) 의 알려진 꼴', '유력'
    if f['period']:
        return '되풀이 XOR — 열쇠 %d 바이트' % f['period'], f['why'], '유력'
    for m, name in HEADS:
        if f['head'].startswith(m):
            return name, '파일 맨 앞의 표식', '유력'
    d = {'blocks': 0, 'dup': 0}
    o, n = max(f['enc'], key=lambda r: r[1], default=(0, 0)) if f['state'] in ('head', 'stripe') else (0, f['size'])      # 일부만 암호화됐으면 그 안에서만 — 멀쩡한 글의 되풀이를 세지 않게
    if n:
        d = native.dup16(os.path.join(s.root, f['rel']), o, n)
    if d['blocks'] >= 64 and d['dup'] / d['blocks'] > 0.02:
        return '블록 암호 ECB 방식', '같은 16 바이트 블록이 %d 번 되풀이' % d['dup'], '유력' if f['state'] in ('full', 'xor') else '짐작'
    if f['state'] == 'xor':
        return '단순 XOR', f['why'], '유력'
    if s.shared(f):
        return '흐름 암호 계열 (CTR · ChaCha20 · RC4 …)', '여러 파일이 같은 흐름과 XOR 됨', '유력'
    if f['state'] in ('head', 'stripe'):
        return '크기로는 알 수 없음', '일부만 암호화돼 크기에 흔적이 없음', '모름'
    if pair:
        g, z = pair['grow'], f['size'] % 16
        if g == 0:
            return '흐름 암호 계열 (CTR · ChaCha20 · RC4 …)', '원본과 크기가 같음 — 채움이 없음', '유력'
        if z == 0 and 0 < g <= 32:
            return '채움을 쓰는 블록 암호 (AES-CBC 류)', '원본보다 %d 바이트 커져 16 의 배수가 됨' % g, '유력'
    # 여러 파일의 크기: 16 으로 나눈 나머지가 모두 같으면 채움이 있는 블록 암호 (원래 크기가 512 단위인 형식은 셈에서 뺌)
    same = [g['size'] for g in s.files if g['state'] == 'full' and not s.shared(g) and formats.EXT.get(g['ext']) not in ('sqlite', 'ole')]
    left = {z % 16 for z in same}
    sure = '유력' if len(same) >= 4 else '짐작'
    if len(same) >= 3 and len(left) == 1:
        c = left.pop()
        return '채움을 쓰는 블록 암호 (AES-CBC 류)' + (' + 꼬리' if c else ''), '%d 개의 크기가 모두 16 으로 나눠 %d 남음' % (len(same), c), sure
    if len(same) >= 3 and len({z % 8 for z in same}) == 1:
        return '8 바이트 블록 암호 (3DES · Blowfish 류)', '%d 개의 크기가 8 단위로만 맞음' % len(same), '짐작'
    if len(same) >= 3 and len(left) >= 3:
        return '흐름 암호 계열 (CTR · ChaCha20 · RC4 …)', '%d 개의 크기에 16 단위 채움이 없음' % len(same), sure
    if f['size'] % 16:
        return '흐름 암호이거나 꼬리가 붙은 블록 암호', '크기 %d = 16 의 배수가 아님' % f['size'], '짐작'
    return '알 수 없음', '전체가 암호화된 파일이 셋은 있어야 크기로 견줄 수 있음', '모름'


def _key(s, f, solved):
    if s.shared(f) and not solved:
        return '같은 키 흐름을 되풀이 (잘못 만든 암호)', '원본 짝의 흐름으로 이 파일의 머리글이 맞게 나옴' if s.ks else s.reuse, '유력'
    if solved and '키 흐름' in f['how']:
        return '같은 키 흐름을 되풀이 (잘못 만든 암호)', '원본 짝에서 구한 흐름으로 풀림', '확인'
    if f['state'] == 'xor':
        return '짧은 열쇠를 되풀이', f['why'], '유력'
    twin = [g['name'] for g in s.files if g is not f and g['size'] >= 16 and f['size'] >= 16 and g['state'] not in ('ok', 'weak', 'note', 'wiped') and g['head'][:16] == f['head'][:16]]
    if twin:
        return '키와 IV 를 되풀이', '앞 16 바이트가 %s 와 같음' % twin[0], '유력'
    known = lambda g: any(m[:4] == b'\xff' * 4 for m, _ in formats.magics(g['ext']))
    n = sum(known(g) for g in s.hurt)
    if s.shared(f) is False:
        return '이 파일은 다른 열쇠 · IV', '되풀이된 흐름으로 풀면 머리글이 안 맞음', '유력'
    if known(f) and n >= 2:
        return '되풀이한 흔적 없음 — 파일마다 다른 열쇠 · IV 인 듯', '머리글을 아는 파일 %d 개의 흐름이 모두 다름' % n, '유력' if n >= 4 else '짐작'
    return ('모름 — 같은 폴더의 다른 파일들은 열쇠를 되풀이함' if s.reuse else '모름'), '견줄 만큼 뚜렷한 머리글이 없는 형식' if not known(f) else '견줄 파일이 모자람', '모름'


def _way(s, f, h, part):
    import engine
    st = f['state']
    if f.get('result') in ('ok', 'weak'):
        return '풀었음 — ' + f['out'][0], f['proof'], '확인'
    if f.get('result') == 'part':
        return '일부를 건짐 — ' + f['out'][0], f['proof'], '확인'
    if st in ('ok', 'weak', 'note', 'unknown'):
        return '할 일 없음', f['why'], '확인' if st == 'ok' else '짐작'
    if st == 'renamed':
        return '이름만 되돌리면 됨', f['why'], '확인'
    if st in engine.GONE:
        return '이 파일로는 없음 — 백업 · 지워진 원본 찾기 (rescue.py carve)', '남은 내용이 없음', '확인'
    if st == 'damaged':
        return '키는 필요 없음 — 남은 조각에서 건지기', f['why'], '짐작'
    if st == 'xor':
        return '키 없이 풀 수 있음', '되풀이되는 열쇠를 거꾸로 구함', '유력'
    if s.shared(f):
        k = len(s.ks)
        return ('키 없이 %s — 원본 짝에서 구한 흐름으로' % ('전부' if k >= f['size'] - s.shift - 64 else '앞 %s 까지' % engine.human(k)), '흐름 %s 를 앎' % engine.human(k), '유력') if k else ('온전한 원본 하나만 있으면 키 없이', '이 파일보다 큰 원본이면 전부 풀림', '유력')
    if f['head'][:8] == b'WANACRY!':
        return '재부팅 전 메모리 덤프 + 00000000.pky 가 있으면 — RSA 소수 찾기', '파일 키는 RSA-2048 로 잠김 · Windows XP · 7 은 소수를 메모리에 남김', '짐작'
    if st in ('head', 'stripe'):
        return '안 잠긴 부분은 건질 수 있음 · 전부는 키가 있어야', '암호화되지 않은 자료가 남아 있음', '유력'
    return '키가 있어야 함 — 키 파일 · 메모리 덤프 · 공식 도구', '난수로 덮어쓴 파괴라면 키가 있어도 못 살림 (바이트로는 구별 불가)', '짐작'


def text(s, f):
    """명령줄 · 보고서용 글"""
    c = curve(s, f, 64)
    bar = ''.join('▁▂▃▄▅▆▇█'[min(7, int(x[3] * 8))] for x in c)
    return ['%s  (%d 바이트)' % (f['rel'], f['size'])] + (['  엔트로피 ' + bar] if bar else []) + ['  %-5s [%s] %s — %s' % (k, sure, a, b) for k, a, b, sure in rows(s, f)]
