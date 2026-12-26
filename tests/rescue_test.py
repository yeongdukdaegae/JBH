#!/usr/bin/env python3
"""examples/rescue 시험 — 손상은 이 시험이 만든 표본에만 냄 (임시 폴더) · 암호화는 pycryptodome (Rescue 의 C 와 다른 구현) 으로
  pip install pycryptodome pillow python-docx openpyxl pypdf
  python3 tests/rescue_test.py [시나리오 …]      (없으면 모두)
가장 중요한 확인: '복구됨' 이라고 한 파일은 진짜 원본과 바이트까지 같아야 함 · 검사한 폴더는 한 바이트도 바뀌지 않아야 함"""
import ctypes
import hashlib
import io
import math
import os
import random
import re
import shutil
import sqlite3
import struct
import subprocess
import sys
import tempfile
import time
import zipfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.join(HERE, '..', 'examples', 'rescue')
sys.path.insert(0, os.path.join(APP, 'lib'))
sys.dont_write_bytecode = True
import engine  # noqa: E402
import formats  # noqa: E402

from Crypto.Cipher import AES, ChaCha20  # noqa: E402
from Crypto.Util.Padding import pad  # noqa: E402

R = random.Random(7)
T0 = 1767000000


def rb(n):
    return R.randbytes(n)


def samples():
    """진짜 프로그램이 만든 것과 같은 표본들"""
    import docx
    import openpyxl
    from PIL import Image
    out = {}
    words = '보고서 매출 계획 회의 결과 고객 일정 예산 검토 분기 목표 the report shows quarterly revenue and plan'.split()
    para = lambda n: ' '.join(R.choice(words) for _ in range(n))
    img = Image.effect_noise((420, 300), 60).convert('RGB').resize((640, 480))
    b = io.BytesIO(); img.save(b, 'PNG'); out['사진/그림.png'] = b.getvalue()
    b = io.BytesIO(); img.save(b, 'JPEG', quality=90); out['사진/photo.jpg'] = b.getvalue()
    b = io.BytesIO(); img.resize((320, 240)).save(b, 'BMP'); out['사진/icon.bmp'] = b.getvalue()
    d = docx.Document()
    for _ in range(300):
        d.add_paragraph(para(40))
    b = io.BytesIO(); img.save(b, 'PNG'); b.seek(0); d.add_picture(b)
    b = io.BytesIO(); d.save(b); out['문서/보고서.docx'] = b.getvalue()
    w = openpyxl.Workbook()
    for i in range(800):
        w.active.append([i, para(4), R.random()])
    b = io.BytesIO(); w.save(b); out['문서/sales.xlsx'] = b.getvalue()
    out['메모.txt'] = '\n'.join(para(12) for _ in range(900)).encode()
    out['log.csv'] = '\n'.join('%d,%s,%.4f' % (i, R.choice(words), R.random()) for i in range(4000)).encode()
    out['문서/계약서.pdf'] = pdf([para(200) for _ in range(12)])
    out['문서/공문.hwp'] = ole(('가나다 본문 문단 ' * 9000).encode('utf-16le')[:180000])
    snd = b''.join(struct.pack('<h', int(9000 * math.sin(i / 17) + 3000 * math.sin(i / 5.3))) for i in range(90000))
    out['녹음.wav'] = b'RIFF' + struct.pack('<I', 36 + len(snd)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 1, 22050, 44100, 2, 16) + b'data' + struct.pack('<I', len(snd)) + snd
    box = lambda k, b: struct.pack('>I', 8 + len(b)) + k + b
    out['영상.mp4'] = box(b'ftyp', b'isom\0\0\2\0isomiso2') + box(b'moov', box(b'mvhd', bytes(100))) + box(b'mdat', rb(150000))
    with tempfile.TemporaryDirectory() as t:
        c = sqlite3.connect(t + '/x.db')
        c.execute('create table a(i int, t text)')
        c.executemany('insert into a values(?,?)', [(i, para(8)) for i in range(2500)])
        c.commit(); c.close()
        with open(t + '/x.db', 'rb') as f:
            out['app.db'] = f.read()
    return out


def ole(body):
    """가장 작은 OLE (hwp · doc 의 겉): 머리 + 구역표 3 + 목록 1 + 본문"""
    n, nf = -(-len(body) // 512), 3
    fat = [0xfffffffd] * nf + [0xfffffffe] + list(range(nf + 2, nf + 1 + n)) + [0xfffffffe]
    fat += [0xffffffff] * (128 * nf - len(fat))
    ent = lambda name, kind, child, start, size: name.encode('utf-16le').ljust(64, b'\0') + struct.pack('<HBBIII', 2 * len(name) + 2, kind, 1, 0xffffffff, 0xffffffff, child) + bytes(36) + struct.pack('<IQ', start, size)
    head = b'\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1' + bytes(16) + struct.pack('<HHHHH', 0x3e, 3, 0xfffe, 9, 6) + bytes(10) + struct.pack('<IIIIIIII', nf, nf, 0, 4096, 0xfffffffe, 0, 0xfffffffe, 0)
    head += struct.pack('<109I', *(list(range(nf)) + [0xffffffff] * (109 - nf)))
    return head + struct.pack('<%dI' % len(fat), *fat) + ent('Root Entry', 5, 1, 0xfffffffe, 0) + ent('BodyText', 2, 0xffffffff, nf + 1, len(body)) + bytes(256) + body.ljust(512 * n, b'\0')


def pdf(pages):
    o = {1: b'<</Type/Catalog/Pages 2 0 R>>', 2: b'<</Type/Pages/Count %d/Kids[%s]>>' % (len(pages), b' '.join(b'%d 0 R' % (4 + 2 * i) for i in range(len(pages)))), 3: b'<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>'}
    for i, t in enumerate(pages):
        s = zlib.compress(b'BT /F1 9 Tf 40 700 Td (Page%d %s) Tj ET' % (i + 1, re.sub(rb'[^a-z ]', b'', t.encode())) + rb(3000).hex().encode().join([b'\n%', b'\n']))
        o[4 + 2 * i] = b'<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Resources<</Font<</F1 3 0 R>>>>/Contents %d 0 R>>' % (5 + 2 * i)
        o[5 + 2 * i] = b'<</Length %d/Filter/FlateDecode>>\nstream\n' % len(s) + s + b'\nendstream'
    b, at = bytearray(b'%PDF-1.4\n%\xe2\xe3\xcf\xd3\n'), {}
    for k in sorted(o):
        at[k] = len(b)
        b += b'%d 0 obj\n' % k + o[k] + b'\nendobj\n'
    x = len(b)
    b += b'xref\n0 %d\n0000000000 65535 f \n' % (len(o) + 1) + b''.join(b'%010d 00000 n \n' % at[k] for k in sorted(o)) + b'trailer\n<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n' % (len(o) + 1, x)
    return bytes(b)


ORIG = samples()
assert ORIG and all(len(v) > 9000 for v in ORIG.values())


class Case:
    def __init__(self, name, files, mt=None, originals=(), keys='', **kw):
        self.name, self.d = name, tempfile.mkdtemp(prefix='rescue-')
        self.root, self.out, self.true, self.fail = self.d + '/당한 폴더', self.d + '/결과', {}, []
        for rel, (enc, true) in files.items():
            self._put(self.root, rel, enc, (mt or {}).get(rel, T0))
            self.true[rel] = true
        for rel in originals:
            self._put(self.d + '/원본', rel, ORIG[rel], T0)
        if keys:
            self._put(self.d, 'keys.txt', keys.encode(), T0)
        for rel, b in kw.get('extra', {}).items():           # 키 칸에 넣을 덤프 · 공개키 (검사 폴더 밖)
            self._put(self.d, rel, b, T0)
        field = kw['field'].format(d=self.d) if 'field' in kw else self.d + '/keys.txt' if keys else ''
        before = self._state()
        self.s = engine.Scan(self.root, self.d + '/원본' if originals else '', field, kw.get('window', 36))
        for _ in self.s.run():
            pass
        self.r = engine.Recover(self.s, self.out, kw.get('seeds', False))
        if 'more_keys' in kw:
            self.r.keys += kw['more_keys'](self)
        for _ in self.r.run():
            pass
        self.f = {f['rel']: f for f in self.s.files}
        self.ck(self._state() == before, '검사한 폴더가 바뀜')
        self.ck(not self.s.errors and not self.r.lines, '오류 %s %s' % (self.s.errors, self.r.lines))
        for rel, f in self.f.items():
            if f['result'] in ('ok', 'weak'):
                with open(os.path.join(self.out, f['out'][0]), 'rb') as h:
                    self.ck(h.read() == self.true.get(rel), '거짓 복구! %s (%s)' % (rel, f['how']))

    def _put(self, root, rel, b, t):
        p = os.path.join(root, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'wb') as h:
            h.write(b)
        os.utime(p, (t, t))

    def _state(self):
        r = {}
        for d, _, ns in os.walk(self.root):
            for n in ns:
                with open(os.path.join(d, n), 'rb') as h:
                    r[os.path.join(d, n)] = (hashlib.sha256(h.read()).hexdigest(), os.stat(os.path.join(d, n)).st_mtime)
        return r

    def ck(self, ok, why):
        if not ok:
            self.fail.append(why)

    def result(self, rel, *want):
        f = self.f[rel]
        self.ck(f['result'] in want, '%s: 결과 %r (바란 것 %s) · 판정 %s · %s · %s' % (rel, f['result'], '/'.join(want), f['state'], f['why'], f['proof']))

    def state(self, rel, *want):
        self.ck(self.f[rel]['state'] in want, '%s: 판정 %s (바란 것 %s) · %s' % (rel, self.f[rel]['state'], '/'.join(want), self.f[rel]['why']))

    def says(self, *words):
        for w in words:
            self.ck(any(w in x for x in self.s.lines), '양상에 "%s" 이 없음: %s' % (w, self.s.lines))

    def read(self, rel, i=0):
        with open(os.path.join(self.out, self.f[rel]['out'][i]), 'rb') as h:
            return h.read()

    def end(self):
        print('%s %s — 파일 %d · 복구 %d' % ('✖' if self.fail else '✔', self.name, len(self.f), sum(f['result'] in ('ok', 'weak') for f in self.f.values())))
        for x in self.fail:
            print('    ' + x)
        shutil.rmtree(self.d)
        return not self.fail


def every(fn, ext):
    return {k + ext: (fn(k, v), v) for k, v in ORIG.items()}


def xorkey(b, k):
    return engine.xor(b, k * (len(b) // len(k) + 1))


# ── 시나리오 ─────────────────────────────
def t_intact():
    c = Case('멀쩡한 폴더 (거짓 경보 없음)', {k: (v, v) for k, v in ORIG.items()})
    for k in ORIG:
        c.state(k, 'ok', 'weak')
        c.result(k, '')
    return c.end()


def t_xor():
    k = rb(37)
    c = Case('되풀이 XOR 37 바이트', every(lambda n, b: xorkey(b, k), '.xxx'))
    for n in ORIG:
        c.result(n + '.xxx', 'ok', 'weak')
    k3 = rb(24)                            # 24 는 192 의 약수 → 띄엄띄엄 꼴 (64 / 192) 로 잘못 보지 않아야 함
    c3 = Case('되풀이 XOR 24 바이트', every(lambda n, b: xorkey(b, k3), '.xxx'))
    for n in ORIG:
        c3.result(n + '.xxx', 'ok', 'weak')
    import pattern
    from Crypto.Cipher import AES
    from Crypto.Util.Padding import pad
    k4 = rb(16)
    c4 = Case('AES-ECB · 키 없음 (XOR 로 잘못 보지 않기)', every(lambda n, b: AES.new(k4, AES.MODE_ECB).encrypt(pad(b, 16)), '.xxx'))
    for n in ORIG:
        c4.result(n + '.xxx', 'no')
    for n in ('app.db', '문서/공문.hwp', '메모.txt'):
        how = {r[0]: r[1] for r in pattern.rows(c4.s, c4.f[n + '.xxx'])}['방식']
        c4.ck('ECB' in how, '%s: 방식 %s' % (n, how))
    k5 = rb(16)
    c5 = Case('되풀이 XOR 16 바이트', every(lambda n, b: xorkey(b, k5), '.xxx'))
    for n in ORIG:
        c5.result(n + '.xxx', 'ok', 'weak')
    c2 = Case('XOR 1 바이트', every(lambda n, b: xorkey(b, b'\x5a'), '.xxx'))
    for n in ORIG:
        c2.result(n + '.xxx', 'ok', 'weak')
    return c.end() & c2.end() & c3.end() & c4.end() & c5.end()


def t_stream():
    k, n = rb(32), rb(12)
    enc = lambda _, b: ChaCha20.new(key=k, nonce=n).encrypt(b) + b'LOCKED!!'
    big = max(ORIG, key=lambda x: len(ORIG[x]))
    c = Case('키 흐름 재사용 — 가장 큰 원본 하나', every(enc, '.locked'), originals=[big])
    c.says('같은 키 흐름을', '덧붙은 이름: .locked', '끝에 같은 표식')
    for x in ORIG:
        c.result(x + '.locked', 'ok', 'weak')
    c2 = Case('키 흐름 재사용 — 작은 원본 (앞부분만)', every(enc, '.locked'), originals=['문서/계약서.pdf'])
    c2.result('문서/계약서.pdf.locked', 'ok')
    c2.result('메모.txt.locked', 'part')
    c2.ck(ORIG['메모.txt'].startswith(c2.read('메모.txt.locked')[:20000]), '글 앞부분이 다름')
    c3 = Case('키 흐름 재사용 — 원본 없음 (알아채기만)', every(enc, '.locked'))
    c3.says('같은 키 흐름을')
    c3.ck(not any(f['result'] in ('ok', 'weak') for f in c3.f.values()), '원본 없이 풀었다고 함')
    return c.end() & c2.end() & c3.end()


def t_keys():
    k = rb(32)

    def cbc(_, b):
        iv = rb(16)
        return iv + AES.new(k, AES.MODE_CBC, iv).encrypt(pad(b, 16))

    def ctr(_, b):                       # 앞 64 KB 만 · 꼬리 = 난수 256 바이트 + IV + 표식
        iv = rb(16)
        return AES.new(k, AES.MODE_CTR, initial_value=iv, nonce=b'').encrypt(b[:65536]) + b[65536:] + rb(256) + iv + b'MARK'

    def gcm(_, b):
        a = AES.new(k, AES.MODE_GCM, nonce=(n := rb(12)))
        c, t = a.encrypt_and_digest(b)
        return n + c + t
    ok = True
    for name, fn, line in (('AES-256-CBC · IV 앞', cbc, k.hex()), ('AES-256-CTR 앞 64 KB · IV 꼬리 속', ctr, 'aes-ctr ' + k.hex()), ('AES-256-GCM', gcm, 'aes-gcm ' + k.hex() + '  # 설명')):
        c = Case('키를 알 때 — ' + name, every(fn, '.enc'), keys='# 키\n' + rb(32).hex() + '\n' + line + '\n')
        for x in ORIG:
            c.result(x + '.enc', 'ok', 'weak')
        ok &= c.end()
    return ok


def t_seed():
    libc, mt, files = ctypes.CDLL('libc.so.6'), {}, {}
    for i, (n, b) in enumerate(ORIG.items()):
        t = T0 + i * 7
        libc.srand(t)
        kv = bytes(libc.rand() & 255 for _ in range(32))
        files[n + '.encrypted'] = (AES.new(kv[:16], AES.MODE_CBC, kv[16:]).encrypt(pad(b, 16)), b)
        mt[n + '.encrypted'] = t + 3
    c = Case('시각 씨앗 (srand(time) · AES-128-CBC)', files, mt=mt, seeds=True, window=3)
    c.says('16 의 배수')
    for x in files:
        c.result(x, 'ok', 'weak')
    return c.end()


def t_salvage():
    import docx
    import pypdf
    head = lambda _, b: rb(8192) + b[8192:]
    c = Case('앞 8 KB 만 암호화 · 키 없음', every(head, '.lock'))
    ck = c.ck
    for n in ('메모.txt', 'log.csv', 'app.db', '사진/icon.bmp', '문서/공문.hwp', '녹음.wav'):
        c.state(n + '.lock', 'head')
    for n in ('문서/보고서.docx', '문서/sales.xlsx', '문서/계약서.pdf'):
        c.state(n + '.lock', 'head')
        c.result(n + '.lock', 'part')
    import pattern
    for n in ORIG:                                          # 난수로 잠갔으니 ECB 라고 하면 틀린 것 (뒤쪽 글의 되풀이를 세면 그렇게 됨)
        how = {r[0]: r[1] for r in pattern.rows(c.s, c.f[n + '.lock'])}.get('방식', '')
        ck('ECB' not in how, '%s: 방식 %s' % (n, how))
    t = c.read('메모.txt.lock').decode()
    ck(t.endswith(ORIG['메모.txt'][8300:].decode('utf-8', 'ignore')[2:]) and '잃은' in t[:200], '메모 건지기')
    p = pypdf.PdfReader(io.BytesIO(c.read('문서/계약서.pdf.lock')), strict=True)
    txt = [x.extract_text()[:7] for x in p.pages]
    ck(len(txt) >= 7 and txt[-1].startswith('Page12'), 'pdf 쪽: %s' % txt)
    z = zipfile.ZipFile(io.BytesIO(ORIG['문서/보고서.docx']))      # 뼈대 ([Content_Types].xml …) 만 암호화되고 본문은 산 경우
    n = z.getinfo('word/document.xml').header_offset
    c3 = Case('앞 %d 바이트만 암호화된 docx' % n, {'보고서.docx.lock': (rb(n) + ORIG['문서/보고서.docx'][n:], b'')})
    c3.state('보고서.docx.lock', 'head')
    c3.result('보고서.docx.lock', 'part')
    d = docx.Document(io.BytesIO(c3.read('보고서.docx.lock')))
    want = [p.text for p in docx.Document(io.BytesIO(ORIG['문서/보고서.docx'])).paragraphs]
    c3.ck([p.text for p in d.paragraphs] == want and len(d.inline_shapes) == 1, 'docx 본문 · 그림이 다름')
    c3.ck(c3.read('보고서.docx.lock', 1).decode().split('\n')[:300] == want[:300], '본문.txt')
    half = lambda _, b: b''.join(rb(len(x)) if i % 4 == 0 else x for i, x in enumerate(b[j:j + 4096] for j in range(0, len(b), 4096)))
    c2 = Case('4 KB 씩 띄엄띄엄 · 키 없음', every(half, '.lock'))
    for n in ('메모.txt', 'log.csv', 'app.db', '사진/icon.bmp'):
        c2.state(n + '.lock', 'stripe')
    c2.ck('16 KB 마다' in c2.f['메모.txt.lock']['why'], '간격: ' + c2.f['메모.txt.lock']['why'])
    c2.result('메모.txt.lock', 'part')
    c2.ck(not any(f['result'] in ('ok', 'weak') for f in c2.f.values()), '거짓 복구')
    return c.end() & c2.end() & c3.end()


def t_destroyed():
    n = {}
    pdfb, png, txt = ORIG['문서/계약서.pdf'], ORIG['사진/그림.png'], ORIG['메모.txt']
    n['zero.docx'] = (bytes(50000), b'')
    n['ff.jpg'] = (b'\xff' * 50000, b'')
    n['empty.pdf'] = (b'', b'')
    n['cut.png'] = (png[:len(png) // 2], b'')
    n['half0.pdf'] = (pdfb[:20000] + bytes(len(pdfb) - 20000), b'')
    n['kept.png.locked'] = (png, png)
    n['random.docx'] = (rb(50000), b'')
    n['random2.txt.abc'] = (rb(50001), b'')
    n['keephead.png'] = (png[:64] + rb(300000), b'')          # 머리글만 두고 암호화한 꼴 → 빨강이 남아야 함
    n['ok.txt'] = (txt, txt)
    n['tool.bin'] = (bytes(range(256)) * 40, b'')
    n['_readme.txt'] = (b'ATTENTION! All your files have been encrypted. To decrypt them buy a private key with bitcoin. Do not rename files.', b'')
    n['one.typed'] = (b'\n', b'')
    n['latin.txt'] = ('Fran\u00e7ois Lic\u00eancia '.encode('latin-1') * 20, b'')
    n['mystery.qqq'] = (rb(9000), b'')
    n['글.md.locked'] = (txt, txt)
    n['이야기.txt'] = ('오늘은 파일을 정리했다. 비트코인 기사도 읽었다.'.encode(), b'')
    c = Case('파괴 · 잘림 · 이름만 바뀜', n, seeds=False)
    for k, s in {'zero.docx': 'wiped', 'ff.jpg': 'wiped', 'empty.pdf': 'empty', 'cut.png': 'damaged', 'half0.pdf': 'damaged', 'kept.png.locked': 'renamed',
                 'random.docx': 'full', 'random2.txt.abc': 'full', 'ok.txt': 'ok', 'tool.bin': 'unknown', '_readme.txt': 'note', 'one.typed': 'ok', 'latin.txt': 'weak', 'mystery.qqq': 'suspect', '이야기.txt': 'ok'}.items():
        c.state(k, s)
    import engine
    import pattern
    for k, want in (('cut.png', False), ('half0.pdf', False), ('keephead.png', True), ('random.docx', True)):
        f = c.f[k]
        red = any(x[4] == 'R' for x in pattern.curve(c.s, f))
        c.ck(red == want and engine.squeezed(os.path.join(c.root, k), f) != want, '%s: 빨강 %s (바란 것 %s)' % (k, red, want))
    c.result('kept.png.locked', 'ok')
    c.result('random.docx', 'no')
    c.result('half0.pdf', 'part')
    c.says('STOP / Djvu')
    return c.end()


def t_memdump():
    k = rb(32)
    enc = lambda _, b: AES.new(k, AES.MODE_CBC, b'\0' * 16).encrypt(pad(b, 16))

    def dump(c):
        m = bytearray(rb(3 << 20))
        m[1234568:1234568 + 240] = _sched(k)
        with open(c.d + '/mem.raw', 'wb') as h:
            h.write(m)
        got = []
        for _, got in engine.keys_from_dump(c.d + '/mem.raw'):
            pass
        c.ck(got == [k.hex()], '덤프에서 찾은 키 %s' % got)
        return [('', bytes.fromhex(x), None) for x in got]
    c = Case('메모리 덤프의 AES 키', every(enc, '.enc'), more_keys=dump)
    for x in ORIG:
        c.result(x + '.enc', 'ok', 'weak')
    return c.end()


def _sched(k):
    """AES-256 키를 펼친 표 240 바이트 (메모리에 남는 꼴)"""
    SB = _sbox()
    w, rc = [list(k[4 * i:4 * i + 4]) for i in range(8)], 1
    for i in range(8, 60):
        t = list(w[-1])
        if i % 8 == 0:
            t = [SB[x] for x in t[1:] + t[:1]]
            t[0] ^= rc
            rc = rc << 1
        elif i % 8 == 4:
            t = [SB[x] for x in t]
        w.append([a ^ b for a, b in zip(w[i - 8], t)])
    return b''.join(map(bytes, w))


def _pages(n, secret):
    """메모리 페이지 n 개 흉내 (글 · 빈 쪽 · 난수 · 되풀이) + secret 을 넣은 페이지 하나 → (페이지들, 그 페이지 차례)"""
    txt = ORIG['메모.txt'] * 2
    out = []
    for i in range(n):
        kind = i % 5
        out.append(txt[i * 997 % 50000:][:4096] if kind == 0 else bytes(4096) if kind == 1 else rb(4096) if kind == 2
                   else (b'PAGE%06d ' % i) * 372 + bytes(4) if kind == 3 else bytes(range(256)) * 16)
    at = n // 2 + 3
    p = bytearray(out[at])
    p[1000:1000 + len(secret)] = secret
    out[at] = bytes(p)
    return out, at


def hib_xp(pages):
    """XP ~ 7 꼴 절전 파일: 머리 'hibr' · 16 페이지마다 '\\x81\\x81xpress' 블록 (LZ77 · 다 차고 안 줄면 그대로)"""
    import xpress_enc as X
    out = bytearray(b'hibr' + bytes(4092)) + bytes(4096)
    for i in range(0, len(pages), 16):
        blk = b''.join(pages[i:i + 16])
        c = X.lz77(blk)
        if len(blk) == 65536 and len(c) >= 65536:
            c = blk
        out += b'\x81\x81xpress' + bytes([len(blk) // 4096 - 1]) + ((len(c) - 1) << 2).to_bytes(3, 'little') + bytes(20) + c + bytes(-len(c) % 8)
    return bytes(out)


def hib_w8(pages, huff_at=None, scramble=False, wipe=False):
    """Win8 ~ 11 꼴: 압축 묶음 (머리 4 바이트 · 페이지 표 8 바이트씩 · 자료) — 그대로 · LZ77 · Huffman 을 섞음
       scramble: 머리 꼴을 모르는 경우를 흉내 (머리 · 표를 엉터리로) · wipe: 깨어난 뒤 첫 페이지가 0"""
    import xpress_enc as X
    r = random.Random(7)
    out = bytearray((bytes(4) if wipe else b'HIBR') + bytes(4092)) + bytes(3 * 4096)
    i, k = 0, 0
    while i < len(pages):
        n = r.randint(1, 16)
        grp, how = pages[i:i + n], 'huff' if huff_at is not None and i <= huff_at < i + n else ('raw', 'lz', 'huff')[k % 3]
        blk = b''.join(grp)
        c = blk if how == 'raw' else X.lz77(blk) if how == 'lz' else X.huffman(blk)
        if len(c) >= len(blk):
            c, how = blk, 'raw'
        cuts = sorted(r.sample(range(1, len(grp)), r.randint(0, min(3, len(grp) - 1)))) if len(grp) > 1 else []
        runs = [b - a for a, b in zip([0] + cuts, cuts + [len(grp)])]
        desc = b''.join(struct.pack('<Q', (r.randrange(1 << 20) << 4) | (m - 1)) for m in runs)
        hd = len(runs) | len(c) << 8 | (how == 'huff') << 31
        if scramble:
            hd, desc = r.randrange(1 << 32) | 0xff, rb(len(desc))
        out += struct.pack('<I', hd) + desc + c
        i, k = i + n, k + 1
    return bytes(out + bytes(-len(out) % 4096))


def t_hiber():
    import hiber
    k, ok_ = rb(32), True
    pages, at = _pages(160, _sched(k))
    d = tempfile.mkdtemp(prefix='rescue-hib-')
    try:
        for name, data, want in (('XP ~ 7 꼴', hib_xp(pages), set(pages)), ('Win8 ~ 11 꼴', hib_w8(pages), set(pages)),
                                 ('Win8 ~ 11 꼴 · 깨어난 뒤 머리 지워짐 · 묶음 머리를 모름', hib_w8(pages, huff_at=at, scramble=True, wipe=True), {pages[at]}),
                                 ('난수만 (절전 파일 아님)', rb(1 << 20), set())):
            src, raw, st = os.path.join(d, 'hiberfil.sys'), os.path.join(d, 'out.raw'), {}
            for p in (src, raw):
                if os.path.exists(p):
                    os.remove(p)
            with open(src, 'wb') as h:
                h.write(data)
            for _, st in hiber.unpack(src, raw):
                pass
            got = open(raw, 'rb').read()
            have = {got[i:i + 4096] for i in range(0, len(got), 4096)}
            miss = len(want - have)
            junk = len(have - set(pages) - {bytes(4096)}) if want else len(have)
            good = not miss and (junk == 0 or name.startswith('Win8 ~ 11 꼴 · 깨어난'))
            print('%s 절전 파일 풀기 — %s: 페이지 %d 중 못 찾음 %d · 엉뚱한 페이지 %d · %s' % ('✔' if good else '✖', name, len(want), miss, junk, hiber.describe(st)))
            ok_ &= good
    finally:
        shutil.rmtree(d)
    enc = lambda _, b: AES.new(k, AES.MODE_CBC, b'\0' * 16).encrypt(pad(b, 16))
    c = Case('절전 파일 (Win8 ~ 11 꼴 · 머리 모름) 속 AES 키로 복구', every(enc, '.enc'), extra={'hiberfil.sys': hib_w8(pages, huff_at=at, scramble=True, wipe=True)}, field='{d}/hiberfil.sys')
    for x in ORIG:
        c.result(x + '.enc', 'ok', 'weak')
    c.ck(any('Huffman 덩이' in x for x in c.r.memo), '소식: %s' % c.r.memo)
    ok_ &= c.end()
    return ok_


def t_eckeys():
    """메모리 덤프에서 타원 곡선 키 쌍 — X25519 (다듬은 꼴 · 다듬지 않은 꼴) · P-256/384/521 (CNG 묶음 · SEC1 DER) · 오탐 없음"""
    import guard as G
    import native
    import rsakey
    from Crypto.PublicKey import ECC
    d, fail = tempfile.mkdtemp(prefix='rescue-ec-'), []
    nine = bytes([9]) + bytes(31)
    rnd = random.Random(7)
    b = bytearray(rnd.randbytes(2 << 20)) + bytearray(1 << 20) + bytearray(('글자 text 1234 ' * 100000).encode())
    k1 = bytearray(rnd.randbytes(32))
    k1[0] &= 248
    k1[31] = (k1[31] & 127) | 64
    k2 = rnd.randbytes(32)
    b[2097156:2097188] = k1                                  # 다듬은 꼴 · 4 바이트 자리 · 공개키는 멀리
    b[2900000:2900032] = bytes.fromhex(native.x25519(bytes(k1), nine))
    b[2500016:2500048] = k2                                  # 다듬지 않은 꼴 (libsodium) · 바로 뒤에 공개키
    b[2500048:2500080] = bytes.fromhex(native.x25519(k2, nine))
    b[2600000:2600032] = rnd.randbytes(32)                   # 짝 없는 난수 32 바이트 (잡으면 안 됨)
    k3 = rnd.randbytes(32)                                   # Ed25519: libsodium 의 64 바이트 비밀키 (씨앗 ‖ 공개키)
    b[2700032:2700064] = k3
    b[2700064:2700096] = bytes.fromhex(native.ecpub('ed25519', k3))
    k4 = rnd.randbytes(32)                                   # secp256k1: 개인키 (빅 엔디언) · 압축 공개키는 멀리
    b[2800016:2800048] = k4
    x4 = bytes.fromhex(native.ecpub('secp256k1', k4))
    b[2950000:2950033] = b'\x02' + x4
    k5 = rnd.randbytes(32)                                   # secp256k1: 공개키 X 를 리틀 엔디언으로 (libsecp256k1 안쪽 꼴)
    b[3000016:3000048] = k5
    b[3000048:3000080] = bytes.fromhex(native.ecpub('secp256k1', k5))[::-1]
    for c, tag in (('P-256', b'ECK2'), ('P-384', b'ECS4'), ('P-521', b'ECK6')):
        k = ECC.generate(curve=c)
        n = rsakey.NIST[c][3]
        b += bytes(64) + k.export_key(format='DER', use_pkcs8=False) + bytes(64)
        b += tag + struct.pack('<I', n) + int(k.pointQ.x).to_bytes(n, 'big') + int(k.pointQ.y).to_bytes(n, 'big') + int(k.d).to_bytes(n, 'big') + bytes(32)
        bad = ECC.generate(curve=c)                          # 공개키와 짝이 안 맞는 묶음 (잡으면 안 됨)
        b += tag + struct.pack('<I', n) + int(k.pointQ.x).to_bytes(n, 'big') + int(k.pointQ.y).to_bytes(n, 'big') + int(bad.d).to_bytes(n, 'big') + bytes(32)
    path = d + '/mem.raw'
    with open(path, 'wb') as h:
        h.write(b)
    t0 = time.time()
    got = rsakey.ec_in_dump(path, most=20)
    raw = ('X25519', 'Ed25519', 'secp256k1')
    want = {('X25519', 2097156), ('X25519', 2500016), ('Ed25519', 2700032), ('secp256k1', 2800016), ('secp256k1', 3000016)}
    have = {(x['curve'], x['at']) for x in got if x['kind'] == '개인키 · 공개키가 함께'}
    if have != want:
        fail.append('짝 맞추기: 바란 것 %s · 찾은 것 %s' % (sorted(want), sorted(have)))
    kinds = sorted((x['curve'], x['kind']) for x in got if x['curve'] not in raw)
    if kinds != sorted((c, k) for c in ('P-256', 'P-384', 'P-521') for k in ('CNG 키 묶음', 'SEC1 DER 개인키')):
        fail.append('NIST 곡선: %s' % kinds)
    print('    합성 덤프 %.1f MB → %.2f 초 · %s' % (len(b) / 1048576, time.time() - t0, ' · '.join('%s %s' % (x['curve'], x['kind']) for x in got)))
    # 오탐: 직접 띄운 평범한 프로세스 (ssl · json · 큰 사전 · 난수 버퍼)
    q = subprocess.Popen([sys.executable, '-c', 'import os,ssl,json,hashlib,time; c=ssl.create_default_context(); d={str(i): os.urandom(32) for i in range(20000)}; buf=os.urandom(4<<20); print("r",flush=True); time.sleep(30)'], stdout=subprocess.PIPE)
    q.stdout.readline()
    try:
        G.os_().dump(q.pid, d + '/plain.dmp')
    finally:
        q.kill()
    fp = rsakey.ec_in_dump(d + '/plain.dmp') + rsakey.private_in_dump(d + '/plain.dmp')
    if fp:
        fail.append('평범한 프로세스에서 키 쌍을 찾음 (오탐): %s' % fp)
    print('%s 타원 곡선 키 쌍 찾기 — X25519 2 꼴 · Ed25519 · secp256k1 2 꼴 · P-256/384/521 · 짝 없는 것 · 평범한 프로세스 오탐 없음' % ('✖' if fail else '✔'))
    for x in fail:
        print('    ' + x)
    shutil.rmtree(d)
    return not fail


def _guard_case(d, name, run, auto=True, timeout=30, link=False, accept=True):
    """지킬 폴더를 만들고 감시를 켠 채 run(root, port) 로 프로세스를 띄움 → (감시, 프로세스, 연결, 잡은 것, 걸린 초)"""
    import socket
    import guard as G
    root, out = d + '/' + name, d + '/지킴-' + name
    for rel, b in ORIG.items():
        os.makedirs(os.path.dirname(os.path.join(root, rel)), exist_ok=True)
        with open(os.path.join(root, rel), 'wb') as h:
            h.write(b)
    open(root + '/RESCUE-TEST-ONLY', 'w').close()
    said = []
    if link:                                   # 심볼릭 링크로 적은 폴더 (커널 알림은 실제 경로로 옴)
        os.symlink(root, root + '-링크')
    g = G.Guard([root + '-링크' if link else root], out, auto=auto, notify=said.append)
    g.start(low_power=False)
    lis = socket.socket()
    lis.bind(('127.0.0.1', 0))
    lis.listen(1)
    lis.settimeout(15)
    p = run(root, lis.getsockname()[1])
    conn = lis.accept()[0] if accept else None
    caught, t0 = [], time.time()
    while not caught and time.time() - t0 < timeout and p.poll() is None:
        g.wait(0.2)
        caught = g.tick()
    return g, p, conn, caught, time.time() - t0, root, said


def _closed(conn):
    """상대가 끊었으면 True — 멈춘 프로세스가 연결을 쥐고 있으면 False"""
    conn.settimeout(3)
    try:
        while conn.recv(4096):
            pass
        return True
    except OSError as e:
        return 'reset' in str(e).lower()


def t_guard():
    """감시 — 극절전으로 지키다 키 생성 · 잠그기를 발각 → 안내 · 멈춤 · 통신 끊기 · 메모리 뜨기 · 대조 → 끝내기 · 격리 · 그 메모리로 복구"""
    import guard as G
    d, fail = tempfile.mkdtemp(prefix='rescue-guard-'), []
    os.makedirs(d + '/tmpbin')
    fake = d + '/tmpbin/invoice_viewer.py'
    shutil.copy(os.path.join(HERE, 'fake_ransom.py'), fake)
    fake_bytes = open(fake, 'rb').read()
    py = [sys.executable]
    env = dict(os.environ)

    def recover(root, s, tag):
        sc = engine.Scan(root, '', s['dump'])
        for _ in sc.run():
            pass
        r = engine.Recover(sc, d + '/복구-' + tag, False)
        for _ in r.run():
            pass
        locked = [f for f in sc.files if f['rel'].endswith('.locked')]
        bad = [f['rel'] for f in locked if not (f['result'] in ('ok', 'weak') and (open(os.path.join(d + '/복구-' + tag, f['out'][0]), 'rb').read() == ORIG[f['rel'][:-7]]
                                                                              if f['rel'][:-7] in ORIG else f['result'] == 'ok'))]      # 겉만 확인하는 형식 (wav · mp4 · hwp) 은 원본과 바이트로
        return bad if locked else ['잠긴 파일이 없음']

    # ① WannaCry 꼴: 키 쌍을 만드는 순간 — 잠그기 전에 잡아야 함
    g, p, conn, caught, dt, root, said = _guard_case(d, '키생성', lambda r, port: subprocess.Popen(py + [fake, r, str(port)], env=env))
    try:
        if not caught or caught[0]['pid'] != p.pid:
            fail.append('① 키 생성을 잡지 못함: %s' % [(x['name'], x['why']) for x in caught])
        else:
            s = caught[0]
            plain = sum(os.path.exists(os.path.join(root, n)) for n in ORIG)
            print('    ① 키 생성 → %.1f 초에 잡음 · 안 잠긴 원본 %d / %d · %s\n       판정: %s · %s' % (dt, plain, len(ORIG), ' · '.join(s['why']), s['verdict'], ' · '.join(s['evidence'])))
            if not any('RSA' in w for w in s['why']):
                fail.append('① 키 생성이 아닌 다른 까닭으로 잡음: %s' % s['why'])
            if s.get('level') != 'high':
                fail.append('① 키를 만들고 화면 없이 폴더를 훑었는데 의심 높음이 아님: %s · %s' % (s.get('level'), s['verdict']))
            if plain != len(ORIG):
                fail.append('① 잠그기 전에 잡지 못함 (%d 개 잠김)' % (len(ORIG) - plain))
            if not said or '멈춥니다' not in said[0]:
                fail.append('① 안내가 없음')
            if not _closed(conn):
                fail.append('① 통신이 끊기지 않음')
            # 잠그기 전이라 근거 (미끼 · 잠긴 파일) 가 모자람 → 끝내지 않고 멈춘 채 사람에게 물음
            if s['strong']:
                fail.append('① 잠그기 전인데 확실하다고 판정함: %s' % s['evidence'])
            if p.poll() is not None:
                fail.append('① 묻기 전에 끝냄')
            g.finish(s['pid'])                     # 사람이 '끝내고 격리' 를 고름
            p.wait(timeout=10)
            if p.returncode != -9:
                fail.append('① 끝내지 못함: %s' % p.returncode)
            if os.path.exists(fake) or not s['quarantine']:
                fail.append('① 격리하지 않음: %s' % s['state'])
            elif G.restore(s['quarantine']) != os.path.abspath(fake) or open(fake, 'rb').read() != fake_bytes:
                fail.append('① 격리를 되돌리지 못함')
            if not s['dump'] or not __import__('rsakey').private_in_dump(s['dump']):
                fail.append('① 뜬 메모리에 RSA 개인키가 없음')
    finally:
        if p.poll() is None:
            p.kill()
        g.stop()

    # ② 키 쌍 없이 바로 잠금 (AES 만): 지킬 폴더를 잠그기 시작하면 → 확실 → 바로 끝내고 격리 → 뜬 메모리로 복구
    g, p, conn, caught, dt, root, said = _guard_case(d, '잠그기', lambda r, port: subprocess.Popen(py + [fake, r, str(port), '--no-rsa'], env=env), link=True)
    try:
        if not caught or caught[0]['pid'] != p.pid:
            fail.append('② 잠그기를 잡지 못함: %s' % [(x['name'], x['why']) for x in caught])
        else:
            s = caught[0]
            p.wait(timeout=10)
            locked = sorted(f for f in ORIG if os.path.exists(os.path.join(root, f + '.locked')))
            print('    ② 잠그기 → %.1f 초에 잡음 · 잠긴 원본 %d / %d · %s\n       판정: %s · %s' % (dt, len(locked), len(ORIG), ' · '.join(s['why']), s['verdict'], ' · '.join(s['evidence'])))
            if not s['strong'] or p.returncode != -9:
                fail.append('② 확실한데 끝내지 않음: %s · %s' % (s['verdict'], s['state']))
            if not _closed(conn):
                fail.append('② 통신이 끊기지 않음')
            if os.path.exists(fake):
                fail.append('② 격리하지 않음')
            else:
                G.restore(s['quarantine'])
            if len(locked) == len(ORIG):
                fail.append('② 하나도 지키지 못함')
            if not any('미끼' in x for x in s['evidence']):
                fail.append('② 미끼를 바꾼 것을 대조하지 못함')
            if not s.get('aes'):
                fail.append('② 뜬 메모리에서 AES 키를 찾지 못함')
            bad = recover(root, s, '잠그기') if s['dump'] else ['덤프 없음']
            if bad:
                fail.append('② 뜬 메모리로 풀지 못함: %s' % bad)
    finally:
        if p.poll() is None:
            p.kill()
        g.stop()

    # ⑤ 타원 곡선 키 쌍을 먼저 만드는 꼴 (X25519 · Ed25519 · secp256k1) — 잠그기 전에 잡아야 함
    for curve, word in (('x25519', 'X25519'), ('ed25519', 'Ed25519'), ('secp256k1', 'secp256k1')):
        g, p, conn, caught, dt, root, said = _guard_case(d, '곡선-' + curve, lambda r, port: subprocess.Popen(py + [fake, r, str(port), '--ecc=' + curve], env=env))
        try:
            if not caught or caught[0]['pid'] != p.pid:
                fail.append('⑤ %s 키 생성을 잡지 못함: %s' % (word, [(x['name'], x['why']) for x in caught]))
                continue
            s = caught[0]
            plain = sum(os.path.exists(os.path.join(root, n)) for n in ORIG)
            print('    ⑤ %s 키 생성 → %.1f 초에 잡음 · 안 잠긴 원본 %d / %d · %s · %s' % (word, dt, plain, len(ORIG), ' · '.join(s['why']), s['verdict']))
            if not any(word in w for w in s['why']):
                fail.append('⑤ %s: 키 생성이 아닌 다른 까닭으로 잡음: %s' % (word, s['why']))
            if plain != len(ORIG):
                fail.append('⑤ %s: 잠그기 전에 잡지 못함 (%d 개 잠김)' % (word, len(ORIG) - plain))
            if not _closed(conn):
                fail.append('⑤ %s: 통신이 끊기지 않음' % word)
            g.finish(s['pid'])
            p.wait(timeout=10)
            if os.path.exists(fake) or not s['quarantine']:
                fail.append('⑤ %s: 격리하지 않음: %s' % (word, s['state']))
            else:
                G.restore(s['quarantine'])
        finally:
            if p.poll() is None:
                p.kill()
            g.stop()

    # ⑦ 화면이 있는 것 — 무해한 앱은 「의심 낮음」 → 지켜보며 다시 돌림 · 가짜 화면을 띄운 랜섬웨어는 잠그기 시작하자마자 다시 잡음
    xv = shutil.which('Xvfb')
    if not xv:
        print('    ⑦ Xvfb 가 없어 화면 시험을 건너뜀')
    else:
        xs = subprocess.Popen([xv, ':93', '-screen', '0', '800x600x24'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(1.0)
        envx = dict(env, DISPLAY=':93')
        try:
            app = d + '/tmpbin/photo_viewer.py'                  # 무해한 화면 앱: 창을 띄우고 X25519 키를 만듦 (동기화 · 로그인 흉내)
            src = open(os.path.join(HERE, 'fake_ransom.py')).read()
            gui = src[src.index("if '--gui' in sys.argv"):src.index('def discover')]
            with open(app, 'w') as h:
                h.write(src[:src.index('NINE = ')] + "NINE = bytes([9]) + bytes(31)\nsys.argv.append('--gui')\n" + gui
                        + "sk = os.urandom(32)\npk = x25519(sk, NINE)\nfor i in range(10):\n    time.sleep(0.5)\nprint('done')\n")
            g, p, conn, caught, dt, root, said = _guard_case(d, '화면앱', lambda r, port: subprocess.Popen(py + [app], stdout=subprocess.PIPE, env=envx), accept=False)
            try:
                s = caught[0] if caught else None
                if not s or s['pid'] != p.pid:
                    fail.append('⑦ 화면 앱의 키 생성을 멈추고 대조하지 않음')
                else:
                    print('    ⑦ 무해한 화면 앱 → %s · %s' % (s['verdict'], s['state'][-1]))
                    if s.get('level') != 'low' or p.pid in g.caught:
                        fail.append('⑦ 화면 앱이 의심 낮음 → 지켜보며 다시 돌림이 아님: %s · %s' % (s.get('level'), s['state']))
                    t0 = time.time()
                    while p.poll() is None and time.time() - t0 < 15:
                        g.wait(0.2)
                        if [x for x in g.tick() if x['pid'] == p.pid]:
                            fail.append('⑦ 지켜보던 무해한 화면 앱을 다시 잡음')
                    o = p.communicate(timeout=10)[0]
                    if b'done' not in o:
                        fail.append('⑦ 화면 앱이 끝까지 돌지 못함')
            finally:
                if p.poll() is None:
                    p.kill()
                g.stop()
            g, p, conn, caught, dt, root, said = _guard_case(d, '가짜화면', lambda r, port: subprocess.Popen(py + [fake, r, str(port), '--ecc', '--gui', '--lazy'], env=envx))
            try:
                s = caught[0] if caught else None
                if not s or s['pid'] != p.pid:
                    fail.append('⑦ 가짜 화면 랜섬웨어의 키 생성을 잡지 못함')
                else:
                    first = s['verdict']
                    t0, again = time.time(), []
                    while p.poll() is None and time.time() - t0 < 20 and not again:
                        g.wait(0.2)
                        again = [x for x in g.tick() if x['pid'] == p.pid]
                    p.wait(timeout=10)
                    locked = sum(os.path.exists(os.path.join(root, f + '.locked')) for f in ORIG)
                    print('    ⑦ 가짜 화면 랜섬웨어 → 처음: %s → %s · 잠긴 원본 %d / %d' % (first, ('다시 잡음: ' + again[0]['verdict'] + ' · ' + again[0]['state'][-1]) if again else '다시 잡지 못함', locked, len(ORIG)))
                    if s.get('level') == 'low' and (not again or not again[0]['strong'] or p.returncode != -9):
                        fail.append('⑦ 지켜보던 가짜 화면 랜섬웨어를 다시 잡아 끝내지 못함')
                    if again and again[0]['strong'] and os.path.exists(fake):
                        fail.append('⑦ 격리하지 않음')
                    if again and again[0]['quarantine']:
                        G.restore(again[0]['quarantine'])
                    if locked > 3:
                        fail.append('⑦ 너무 많이 잠김 (%d 개)' % locked)
            finally:
                if p.poll() is None:
                    p.kill()
                g.stop()
        finally:
            xs.kill()

    # ④ 앞 4 KB 만 제자리에서 잠그는 꼴 (LockBit 처럼) — 이름을 바꾸고 길이는 그대로
    g, p, conn, caught, dt, root, said = _guard_case(d, '앞부분', lambda r, port: subprocess.Popen(py + [fake, r, str(port), '--no-rsa', '--part'], env=env))
    try:
        if not caught or caught[0]['pid'] != p.pid:
            fail.append('④ 앞부분만 잠그기를 잡지 못함: %s' % [(x['name'], x['why']) for x in caught])
        else:
            s = caught[0]
            p.wait(timeout=10)
            locked = sum(os.path.exists(os.path.join(root, f + '.locked')) for f in ORIG)
            print('    ④ 앞부분만 잠그기 → %.1f 초에 잡음 · 잠긴 원본 %d / %d · %s' % (dt, locked, len(ORIG), ' · '.join(s['why'])))
            if not s['strong'] or p.returncode != -9:
                fail.append('④ 확실한데 끝내지 않음: %s' % s['evidence'])
            if os.path.exists(s.get('quarantine') or '/'):
                G.restore(s['quarantine'])
    finally:
        if p.poll() is None:
            p.kill()
        g.stop()

    # ⑥ 구분 — 사설 · 덜 알려진 프로그램의 덮어쓰기
    root = d + '/구분'
    os.makedirs(root)
    for rel, src in (('보고서.pdf', '문서/계약서.pdf'), ('사진/여행.jpg', '사진/photo.jpg'), ('메모.txt', '메모.txt'), ('표.xlsx', '문서/sales.xlsx')):
        os.makedirs(os.path.dirname(os.path.join(root, rel)), exist_ok=True)
        with open(os.path.join(root, rel), 'wb') as h:
            h.write(ORIG[src])
    with open(root + '/금고.vault', 'wb') as h:                  # 처음부터 난수 같은 금고 파일
        h.write(os.urandom(200000))
    vault = d + '/tmpbin/vault_app.py'                          # 금고 앱: AES 키를 쥐고 자기 금고 파일을 계속 다시 씀 · 새 캐시 파일
    with open(vault, 'w') as h:
        h.write('import os,sys,time\nfrom Crypto.Cipher import AES\nk=AES.new(os.urandom(32),AES.MODE_ECB)\nr=sys.argv[1]\n'
                'for i in range(25):\n open(r+"/금고.vault","wb").write(os.urandom(200000)); open(r+"/cache%d.bin"%(i%3),"wb").write(os.urandom(50000)); time.sleep(0.1)\nprint("done")\n')
    tool = d + '/tmpbin/private_crypt.py'                       # 사설 암호화 도구 (사람이 고른 문서를 .enc 로 암호화)
    with open(tool, 'w') as h:
        h.write('import os,sys,time\nfrom Crypto.Cipher import AES\nk=os.urandom(32)\nfor p in sys.argv[1:]:\n'
                ' b=open(p,"rb").read(); iv=os.urandom(16); open(p+".enc","wb").write(iv+AES.new(k,AES.MODE_CFB,iv).encrypt(b)); os.remove(p); time.sleep(0.15)\nprint("done")\n')
    os.makedirs(d + '/지킴-구분', exist_ok=True)
    with open(d + '/지킴-구분/믿는-프로그램.txt', 'w') as h:      # 미리 믿기로 함 (SHA-256 과 함께)
        h.write('%s\t%s\n' % (G._sha256(tool), tool))
    g = G.Guard([root], d + '/지킴-구분', auto=True)
    g.start(low_power=False)
    try:
        for _ in range(5):
            g.tick()
        def run(args, secs=6):
            q = subprocess.Popen(py + args, stdout=subprocess.PIPE, env=env)
            got, t0 = [], time.time()
            while time.time() - t0 < secs and q.poll() is None:
                g.wait(0.2)
                got += [x for x in g.tick() if x['pid'] == q.pid]
            if q.poll() is None and not got:
                q.wait(timeout=20)
            return q, got
        q, got = run([vault, root])
        print('    ⑥ 금고 앱 (AES 키 · 자기 난수 파일을 다시 씀) → %s' % ('잡음 ✖ ' + str(got[0]['why']) if got else '잡지 않음'))
        if got:
            fail.append('⑥ 금고 앱을 잡음 (오탐): %s · %s' % (got[0]['why'], got[0]['evidence']))
            g.release(q.pid)
        q.wait(timeout=20)
        docs = [os.path.join(root, x) for x in ('보고서.pdf', '사진/여행.jpg', '메모.txt')]
        q, got = run([tool] + docs)
        enc = sum(os.path.exists(x + '.enc') for x in docs)
        print('    ⑥ 믿기로 한 사설 암호화 도구 → %s · 암호화한 문서 %d / 3' % ('잡음 ✖' if got else '멈추지 않음 (기록만)', enc))
        if got or enc != 3:
            fail.append('⑥ 믿기로 한 도구를 멈춤: %s' % [x['why'] for x in got])
        if not any(e['what'] == '믿는 프로그램이라 멈추지 않음' for e in g.events):
            fail.append('⑥ 믿는 프로그램이 형식을 지운 것을 기록하지 않음')
        with open(tool, 'a') as h:                               # 같은 자리의 파일이 바뀜 (바꿔치기) → 더는 믿지 않음
            h.write('# changed\n')
        more = []
        for n, src in (('새 보고서.pdf', '문서/계약서.pdf'), ('새 사진.jpg', '사진/photo.jpg')):
            more.append(os.path.join(root, n))
            with open(more[-1], 'wb') as h:
                h.write(ORIG[src])
        q, got = run([tool, os.path.join(root, '표.xlsx')] + more)
        print('    ⑥ 바꿔치기된 도구 → %s' % ('잡음 · ' + ' · '.join(got[0]['why']) if got else '잡지 않음 ✖'))
        if not got:
            fail.append('⑥ 바뀐 도구를 그대로 믿음')
        elif q.poll() is None:
            g.finish(q.pid)
    finally:
        g.stop()

    # ③ 오탐: 감시 폴더의 문서를 열어 둔 편집기 · 다른 곳에 많이 쓰는 프로그램 · 열쇠를 만드는 무해한 프로그램
    import guard as G2
    root = d + '/오탐'
    os.makedirs(root)
    with open(root + '/메모.txt', 'w') as h:
        h.write('메모\n' * 100)
    os.makedirs(d + '/다른')
    g = G2.Guard([root], d + '/지킴-오탐', auto=True)
    g.start(low_power=False)
    ed = subprocess.Popen(py + ['-c', 'import time,sys; f=open(sys.argv[1],"rb"); time.sleep(30)', root + '/메모.txt'])
    wr = subprocess.Popen(py + ['-c', 'import os,time,sys\nfor i in range(200):\n open(sys.argv[1]+"/big%d"%(i%4),"wb").write(os.urandom(1<<18)); time.sleep(0.01)', d + '/다른'])
    kg = subprocess.Popen(py + ['-c', 'from Crypto.PublicKey import RSA; import time; k=RSA.generate(2048).export_key("DER"); time.sleep(6); print("done")'], stdout=subprocess.PIPE, env=env)
    try:
        got, t0 = {}, time.time()
        while time.time() - t0 < 9:
            g.wait(0.2)
            for s in g.tick():
                got[s['pid']] = s
        if ed.pid in got or wr.pid in got:
            fail.append('③ 편집기 · 쓰기 프로그램을 잡음')
        s = got.get(kg.pid)
        if not s:
            fail.append('③ 무해한 키 생성은 멈추고 대조해야 함 (안 잡음)')
        else:
            print('    ③ 무해한 키 생성 → 멈추고 대조: %s · %s' % (s['verdict'], ' · '.join(s['evidence']) or '근거 없음'))
            if s['strong'] or kg.poll() is not None:
                fail.append('③ 근거 없이 확실하다고 판정 · 끝냄: %s' % s['state'])
            g.release(kg.pid)                     # 사람이 '풀어 주기' 를 고름 → 다시 돌아 제 일을 마침
            o, _ = kg.communicate(timeout=20)
            if kg.returncode != 0 or b'done' not in o:
                fail.append('③ 풀어 준 뒤 제대로 끝나지 않음: %s' % kg.returncode)
        # 무해한 X25519 키 생성 (동기화 프로그램 흉내) → 멈추고 물음 → '앞으로 믿음' → 다시 켜도 잡지 않음
        sync = d + '/tmpbin/sync_client.py'
        src = open(os.path.join(HERE, 'fake_ransom.py')).read()
        with open(sync, 'w') as h:
            h.write(src[:src.index('NINE = ')] + "NINE = bytes([9]) + bytes(31)\nsk = os.urandom(32)\npk = x25519(sk, NINE)\ntime.sleep(5)\nprint('done')\n")
        for rnd in (1, 2):
            sc = subprocess.Popen(py + [sync], stdout=subprocess.PIPE, env=env)
            t0, s2 = time.time(), None
            while time.time() - t0 < 6 and sc.poll() is None and not s2:
                g.wait(0.2)
                s2 = next((x for x in g.tick() if x['pid'] == sc.pid), None)
            if rnd == 1:
                if not s2:
                    fail.append('③ 무해한 X25519 키 생성을 멈추지 않음')
                else:
                    print('    ③ 무해한 X25519 키 생성 → 멈추고 대조: %s · %s' % (s2['verdict'], ' · '.join(s2['evidence']) or '근거 없음'))
                    if s2['strong']:
                        fail.append('③ X25519 키 생성만으로 확실하다고 판정')
                    g.release(sc.pid, trust=True)
            elif s2:
                fail.append('③ 믿기로 한 프로그램을 또 잡음')
            o, _ = sc.communicate(timeout=20)
            if b'done' not in o:
                fail.append('③ 무해한 프로그램이 끝까지 돌지 못함 (%d 번째)' % rnd)
        if not open(d + '/지킴-오탐/믿는-프로그램.txt').read().strip().endswith('sync_client.py'):
            fail.append('③ 믿는-프로그램.txt 에 적지 않음')
        # 게임 · 안티치트 (뱅가드 등) 자리의 프로그램은 키를 만들어도 메모리를 읽지 않음 · 이름만 흉내 낸 것은 그대로 잡음
        home = tempfile.mkdtemp(prefix='rescue-game-', dir=os.path.expanduser('~'))
        try:
            game = home + '/Riot Games/League of Legends/LeagueClient.py'
            fakevgc = d + '/tmpbin/vgc.py'
            os.makedirs(os.path.dirname(game))
            for path in (game, fakevgc):
                shutil.copy(sync, path)
            for path, want in ((game, False), (fakevgc, True)):
                gq = subprocess.Popen(py + [path], stdout=subprocess.PIPE, env=env)
                t0, hit = time.time(), None
                while time.time() - t0 < 6 and gq.poll() is None and not hit:
                    g.wait(0.2)
                    hit = next((x for x in g.tick() if x['pid'] == gq.pid), None)
                print('    ③ %s → %s' % (path.replace(home, '~').replace(d, '…'), '멈추고 대조' if hit else '메모리를 읽지 않음 (손대지 않음)'))
                if bool(hit) != want:
                    fail.append('③ %s: %s' % (path, '게임 자리인데 메모리를 읽어 멈춤' if hit else '이름만 흉내 낸 것을 놓침'))
                if hit:
                    g.release(gq.pid)
                gq.communicate(timeout=20)
        finally:
            shutil.rmtree(home)
        others = [(x['name'], x['why']) for p_, x in got.items() if p_ not in (kg.pid,)]
        if others:
            fail.append('③ 다른 것을 잡음: %s' % others)
    finally:
        for x in (ed, wr, kg):
            if x.poll() is None:
                x.kill()
        g.stop()
    left = [n for n in os.listdir(root) if '미끼' in n]
    if left:
        fail.append('③ 끝낸 뒤 미끼가 남음: %s' % left)
    print('%s 감시 — 키 생성 발각 · 멈춤 · 통신 끊기 · 대조 · 격리 · 그 메모리로 복구 · 오탐 없음' % ('✖' if fail else '✔'))
    for x in fail:
        print('    ' + x)
    shutil.rmtree(d)
    return not fail


def _noise(size):
    """메모리 덤프 흉내 — 난수 · 빈 쪽 · 글이 섞임"""
    b = bytearray(rb(size))
    for i in range(0, size, 1 << 20):
        b[i:i + (256 << 10)] = bytes(256 << 10)
        t = (ORIG['메모.txt'] * 4)[:128 << 10]
        b[i + (512 << 10):i + (512 << 10) + len(t)] = t
    return b


def t_rsa():
    from Crypto.Cipher import PKCS1_v1_5
    from Crypto.PublicKey import RSA
    import rsakey
    vk, ok_ = RSA.generate(2048), True
    pky = b'\x06\x02\x00\x00\x00\xa4\x00\x00RSA1' + struct.pack('<II', 2048, vk.e) + vk.n.to_bytes(256, 'little')

    def wcry(_, b):                       # 파일마다 무작위 AES-128 · 그 키를 피해 컴퓨터의 RSA-2048 로 잠금 (CryptoAPI 는 바이트를 거꾸로 적음)
        k = rb(16)
        c = PKCS1_v1_5.new(vk.publickey()).encrypt(k)[::-1]
        return b'WANACRY!' + struct.pack('<I', 256) + c + struct.pack('<IQ', 4, len(b)) + AES.new(k, AES.MODE_CBC, bytes(16)).encrypt(pad(b, 16))
    files = every(wcry, '.WNCRY')
    mem = _noise(6 << 20)
    at = 4 * random.randrange(1 << 18, 1 << 19)
    mem[at:at + 128] = vk.p.to_bytes(128, 'little')                       # 개인키를 만든 뒤 지우지 않은 소수
    mem[5 << 20:(5 << 20) + 128] = RSA.generate(2048).p.to_bytes(128, 'little')     # 미끼: 다른 키의 소수
    c = Case('WannaCry + 재부팅 전 메모리 덤프 + 00000000.pky', files, extra={'mem.raw': bytes(mem), 'wc/00000000.pky': pky}, field='{d}/mem.raw; {d}/wc/00000000.pky')
    for n in ORIG:
        c.result(n + '.WNCRY', 'ok', 'weak')
    dky = os.path.join(c.out, 'rsa', '00000000.dky')
    c.ck(os.path.exists(dky) and rsakey.from_blob(open(dky, 'rb').read()) == (vk.n, vk.e), 'dky 없음')
    c.ck(any('리틀 엔디언' in x for x in c.r.memo), '어디서 찾았는지: %s' % c.r.memo)
    ok_ &= c.end()

    c = Case('WannaCry + 재부팅 뒤 덤프 (소수 없음)', files, extra={'mem.raw': bytes(_noise(4 << 20)), 'wc/00000000.pky': pky}, field='{d}/mem.raw; {d}/wc/00000000.pky')
    for n in ORIG:
        c.result(n + '.WNCRY', 'no')
    c.ck(not os.path.exists(os.path.join(c.out, 'rsa')) and any('찾지 못함' in x for x in c.r.memo), '소식: %s' % c.r.memo)
    ok_ &= c.end()

    mem2 = _noise(4 << 20)                                                 # 공개키를 주지 않음 — 덤프 안의 CryptoAPI 키 묶음에서 n 을 앎
    mem2[1 << 20:(1 << 20) + len(pky)] = pky
    mem2[3 << 20:(3 << 20) + 128] = vk.q.to_bytes(128, 'big')
    c = Case('WannaCry + 덤프만 (공개키 없이)', files, extra={'mem.raw': bytes(mem2)}, field='{d}/mem.raw')
    for n in ORIG:
        c.result(n + '.WNCRY', 'ok', 'weak')
    ok_ &= c.end()

    gk = RSA.generate(2048)                                                # 다른 꼴: 파일 끝에 RSA 로 잠근 AES-256 키 + IV (보통 바이트 차례)

    def tail(_, b):
        k, iv = rb(32), rb(16)
        return AES.new(k, AES.MODE_CBC, iv).encrypt(pad(b, 16)) + PKCS1_v1_5.new(gk.publickey()).encrypt(k + iv)
    der = gk.export_key('DER')
    mem3, z = _noise(4 << 20), der.find(b'\x02\x81\x81\x00') + 4
    at = 4 * random.randrange(1 << 17, 1 << 18) + 1 - z % 4                # p 가 4 바이트 자리에 맞지 않게 → DER 찾기로만 잡힘
    mem3[at:at + len(der)] = der
    c = Case('파일 끝에 RSA 로 잠근 키 · 덤프 속 DER 개인키 · 공개키 PEM', every(tail, '.locked'), extra={'mem.raw': bytes(mem3), 'pub.pem': gk.publickey().export_key()},
             field='{d}/mem.raw;{d}/pub.pem')
    for n in ORIG:
        c.result(n + '.locked', 'ok', 'weak')
    c.ck(any('DER' in x for x in c.r.memo), '어디서 찾았는지: %s' % c.r.memo)
    ok_ &= c.end()
    return ok_


def _sbox():
    def mul(a, b):
        r = 0
        while b:
            r ^= a * (b & 1)
            a, b = (a << 1) ^ (0x11b if a & 0x80 else 0), b >> 1
        return r
    out = []
    for x in range(256):
        i = next((y for y in range(1, 256) if mul(x, y) == 1), 0)
        s = 0x63
        for j in range(5):
            s ^= (i << j | i >> 8 - j) & 255
        out.append(s)
    return out


def t_cli():
    """명령줄 · 디스크 이미지에서 지워진 원본 찾기 · 위험한 결과 폴더 거절"""
    d, fail = tempfile.mkdtemp(prefix='rescue-'), []
    run = lambda *a: subprocess.run([sys.executable, os.path.join(APP, 'rescue.py'), *a], capture_output=True, text=True, env={**os.environ, 'PYTHONDONTWRITEBYTECODE': '1'})
    keep = ['사진/그림.png', '사진/photo.jpg', '문서/보고서.docx', '문서/계약서.pdf']
    with open(d + '/disk.img', 'wb') as f:
        for k in keep:
            f.write(rb(5000) + bytes(3192) + ORIG[k] + bytes(4096))
    r = run('carve', d + '/disk.img', '--out', d + '/found')
    got = {}
    for n in os.listdir(d + '/found') if os.path.isdir(d + '/found') else []:
        with open(d + '/found/' + n, 'rb') as f:
            got[f.read()] = n
    fail += ['carve: %s 를 못 찾음' % k for k in keep if ORIG[k] not in got and ORIG[k] + b'\n' not in got and ORIG[k].rstrip(b'\n') not in got]
    fail += ['carve 결과 %s %s' % (sorted(got.values()), r.stderr[-300:])] if len(got) != len(keep) else []
    os.makedirs(d + '/v')
    with open(d + '/v/a.txt.xxx', 'wb') as f:
        f.write(xorkey(ORIG['메모.txt'], b'secret-key'))
    for bad in (d + '/v/out', d + '/v', d):
        r = run('recover', d + '/v', '--out', bad)
        fail += ['위험한 결과 폴더를 받아들임: ' + bad] if r.returncode == 0 or '✖' not in r.stderr else []
    r = run('recover', d + '/v', '--out', d + '/out')
    p = d + '/out/recovered/a.txt'
    ok = os.path.exists(p) and open(p, 'rb').read() == ORIG['메모.txt'] and os.path.exists(d + '/out/report.txt') and not os.path.exists(d + '/out/.work')
    fail += [] if ok and r.returncode == 0 else ['recover: ' + r.stdout[-500:] + r.stderr[-800:]]
    fail += ['폴더에 다른 것이 생김'] if os.listdir(d + '/v') != ['a.txt.xxx'] else []
    print('%s 명령줄 · 디스크 이미지' % ('✖' if fail else '✔'))
    for x in fail:
        print('    ' + x)
    shutil.rmtree(d)
    return not fail


if __name__ == '__main__':
    al = {k[2:]: v for k, v in globals().items() if k.startswith('t_')}
    sys.exit(0 if all([al[n]() for n in (sys.argv[1:] or al)]) else 1)
