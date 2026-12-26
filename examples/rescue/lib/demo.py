"""연습용 표본 — 여기서 지어낸 내용으로만 만듦 (사용자 파일은 읽지도 바꾸지도 않음 · 새 폴더에만 씀)"""
import io
import os
import random
import struct
import zipfile
import zlib

import native

_WORDS = '보고서 매출 계획 회의 결과 고객 일정 예산 검토 분기 목표 자료 정리 담당 확인 요청 the report shows revenue and plan'.split()


def _para(r, n):
    return ' '.join(r.choice(_WORDS) for _ in range(n))


def _png(r, w=320, h=200):
    raw = b''.join(b'\0' + bytes(v for x in range(w) for v in ((x * 255 // w + r.randrange(24)) & 255, (y * 255 // h) & 255, (x ^ y) & 255)) for y in range(h))
    part = lambda k, b: struct.pack('>I', len(b)) + k + b + struct.pack('>I', zlib.crc32(k + b))
    return b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + part(b'IDAT', zlib.compress(raw)) + part(b'IEND', b'')


def _pdf(r, n=8):
    o = {1: b'<</Type/Catalog/Pages 2 0 R>>', 2: b'<</Type/Pages/Count %d/Kids[%s]>>' % (n, b' '.join(b'%d 0 R' % (4 + 2 * i) for i in range(n))), 3: b'<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>'}
    for i in range(n):
        lines = b''.join(b'(line %d - %d) Tj 0 -14 Td ' % (k, r.randrange(10 ** 9)) for k in range(40))
        s = zlib.compress(b'BT /F1 11 Tf 60 720 Td (Page %d) Tj 0 -24 Td ' % (i + 1) + lines + b'ET')
        o[4 + 2 * i] = b'<</Type/Page/Parent 2 0 R/MediaBox[0 0 612 792]/Resources<</Font<</F1 3 0 R>>>>/Contents %d 0 R>>' % (5 + 2 * i)
        o[5 + 2 * i] = b'<</Length %d/Filter/FlateDecode>>\nstream\n' % len(s) + s + b'\nendstream'
    b, at = bytearray(b'%PDF-1.4\n'), []
    for k in sorted(o):
        at.append(len(b))
        b += b'%d 0 obj\n' % k + o[k] + b'\nendobj\n'
    return bytes(b) + b'xref\n0 %d\n0000000000 65535 f \n' % (len(o) + 1) + b''.join(b'%010d 00000 n \n' % x for x in at) + b'trailer\n<</Size %d/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n' % (len(o) + 1, len(b))


def _docx(r, n=60):
    ns = 'http://schemas.openxmlformats.org/'
    ct, wm = 'application/vnd.openxmlformats-', ns + 'wordprocessingml/2006/main'
    body = ''.join('<w:p><w:r><w:t>%s</w:t></w:r></w:p>' % _para(r, 30) for _ in range(n))
    b = io.BytesIO()
    with zipfile.ZipFile(b, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('[Content_Types].xml', '<?xml version="1.0"?><Types xmlns="%spackage/2006/content-types"><Default Extension="rels" ContentType="%spackage.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/word/document.xml" ContentType="%sofficedocument.wordprocessingml.document.main+xml"/></Types>' % (ns, ct, ct))
        z.writestr('_rels/.rels', '<?xml version="1.0"?><Relationships xmlns="%spackage/2006/relationships"><Relationship Id="rId1" Type="%sofficeDocument/2006/relationships/officeDocument" Target="word/document.xml"/></Relationships>' % (ns, ns))
        z.writestr('word/document.xml', '<?xml version="1.0" encoding="UTF-8"?><w:document xmlns:w="%s"><w:body>%s</w:body></w:document>' % (wm, body))
    return b.getvalue()


def make(where):
    """where/당한폴더 · where/원본 을 만듦 → (당한폴더, 원본)"""
    bad, good, tmp = os.path.join(where, '당한폴더'), os.path.join(where, '원본'), os.path.join(where, 'tmp')
    os.makedirs(where)                         # 이미 있으면 오류 → 덮어쓰지 않음
    for d in (bad, good, tmp):
        os.mkdir(d)
    r, key, iv = random.Random(2026), os.urandom(32), os.urandom(16)

    def put(d, name, b):
        with open(os.path.join(d, name), 'xb') as f:
            f.write(b)

    def lock(name, b, first=0, k=key, v=iv):   # 흐름 암호 (AES-CTR) 는 푸는 것과 잠그는 것이 같음 · first = 앞부분만
        put(tmp, name, b)
        native.decrypt(os.path.join(tmp, name), os.path.join(bad, name + '.locked'), 'aes-ctr', k, v, [(0, first or len(b))], 0, len(b))
        os.remove(os.path.join(tmp, name))

    photo, text = _png(r), '\n'.join(_para(r, 12) for _ in range(700)).encode()
    lock('가족사진.png', photo)                  # ① 같은 키 흐름을 되풀이 → 원본 하나로 모두 풀림
    put(good, '가족사진.png', photo)
    lock('회의록.docx', _docx(r))
    lock('견적서.pdf', _pdf(r))
    lock('메모.txt', text[:40000].decode('utf-8', 'ignore').encode())
    lock('장부.csv', '\n'.join('%d,%s,%d' % (i, r.choice(_WORDS), r.randrange(10 ** 6)) for i in range(2500)).encode(), 4096, os.urandom(32), os.urandom(16))   # ② 다른 키 · 앞 4 KB 만
    lock('계약서.pdf', _pdf(r, 14), 4096, os.urandom(32), os.urandom(16))
    lock('급여.docx', _docx(r), 0, os.urandom(32), os.urandom(16))                          # ③ 다른 키 · 전체 → 못 풂
    put(bad, '설계도.pdf', bytes(60000))                                                    # ④ 0 으로 덮임
    put(bad, '영수증.png', b'')                                                             # ⑤ 빈 파일
    put(bad, '달력.png.locked', _png(r, 200, 160))                                          # ⑥ 이름만 바뀜
    put(bad, '정상문서.txt', text)
    put(bad, 'READ_ME.txt', '[연습용으로 지어낸 글] Your files have been encrypted. To decrypt them, send bitcoin. (연습 표본)'.encode())
    os.rmdir(tmp)
    return bad, good
