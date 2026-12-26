"""키 없이 건지기 — 암호화되지 않고 남은 구간에서 살릴 수 있는 것만 꺼냄 (원본은 읽기만)"""
import mmap
import os
import re
import struct
import zipfile
import zlib

import formats

MAX_ENTRY = 512 << 20
_CT = 'application/vnd.openxmlformats-officedocument.'
# 사라진 [Content_Types].xml 을 다시 쓸 때: 부품 경로 → 종류 (OOXML 표준 이름)
_PARTS = [
    (r'word/document\.xml', _CT + 'wordprocessingml.document.main+xml'), (r'word/styles\.xml', _CT + 'wordprocessingml.styles+xml'),
    (r'word/settings\.xml', _CT + 'wordprocessingml.settings+xml'), (r'word/numbering\.xml', _CT + 'wordprocessingml.numbering+xml'),
    (r'word/fontTable\.xml', _CT + 'wordprocessingml.fontTable+xml'), (r'word/webSettings\.xml', _CT + 'wordprocessingml.webSettings+xml'),
    (r'word/footnotes\.xml', _CT + 'wordprocessingml.footnotes+xml'), (r'word/endnotes\.xml', _CT + 'wordprocessingml.endnotes+xml'),
    (r'word/header\d*\.xml', _CT + 'wordprocessingml.header+xml'), (r'word/footer\d*\.xml', _CT + 'wordprocessingml.footer+xml'),
    (r'xl/workbook\.xml', _CT + 'spreadsheetml.sheet.main+xml'), (r'xl/worksheets/[^/]+\.xml', _CT + 'spreadsheetml.worksheet+xml'),
    (r'xl/styles\.xml', _CT + 'spreadsheetml.styles+xml'), (r'xl/sharedStrings\.xml', _CT + 'spreadsheetml.sharedStrings+xml'),
    (r'ppt/presentation\.xml', _CT + 'presentationml.presentation.main+xml'), (r'ppt/slides/[^/]+\.xml', _CT + 'presentationml.slide+xml'),
    (r'ppt/slideLayouts/[^/]+\.xml', _CT + 'presentationml.slideLayout+xml'), (r'ppt/slideMasters/[^/]+\.xml', _CT + 'presentationml.slideMaster+xml'),
    (r'(word|xl|ppt)/theme/[^/]+\.xml', _CT + 'theme+xml'), (r'docProps/app\.xml', _CT + 'extended-properties+xml'),
    (r'docProps/core\.xml', 'application/vnd.openxmlformats-package.core-properties+xml'),
]
_REL = 'http://schemas.openxmlformats.org/officeDocument/2006/relationships'
_XML = '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>\n'


def _entry(m, p):
    """자리 p 의 ZIP 항목 하나 → (이름, 내용, 끝 자리) · CRC 가 틀리면 None"""
    if p + 30 > len(m):
        return None
    flag, method, crc, csize, usize, nl, el = struct.unpack('<6xHH4xIIIHH', m[p:p + 30])
    raw = m[p + 30:p + 30 + nl]
    try:
        name = raw.decode('utf-8' if flag & 0x800 else 'cp437')
    except UnicodeDecodeError:
        return None
    q = p + 30 + nl + el
    if not nl or flag & 1 or method not in (0, 8) or q > len(m):
        return None
    if flag & 8 and method == 0:      # 길이를 뒤에 적는 압축 없는 항목은 끝을 알 수 없음
        return None
    if method == 8:
        d, out, at = zlib.decompressobj(-15), [], q
        n = 0
        try:
            while not d.eof:
                buf = m[at:at + (1 << 20)]
                if not buf:
                    return None
                while buf and not d.eof:
                    o = d.decompress(buf, 16 << 20)
                    out.append(o)
                    n += len(o)
                    if n > MAX_ENTRY:
                        return None
                    at += len(buf) - len(d.unconsumed_tail) - len(d.unused_data)
                    buf = d.unconsumed_tail
        except zlib.error:
            return None
        data, end = b''.join(out), at
    else:
        data, end = m[q:q + csize], q + csize
        if len(data) != csize or usize != csize:
            return None
    if flag & 8:
        t = m[end:end + 16]
        crc = struct.unpack('<I', t[4:8] if t[:4] == b'PK\x07\x08' else t[:4])[0] if len(t) >= 8 else -1
        end += 16 if t[:4] == b'PK\x07\x08' else 12
    return (name, data, end) if zlib.crc32(data) == crc else None


def zip_entries(m):
    """CRC 가 맞는 항목만 {이름: 내용} · 남은 목록 (중앙 디렉터리) 에서 잃은 이름"""
    got, p = {}, 0
    while (p := m.find(b'PK\x03\x04', p)) >= 0:
        e = _entry(m, p)
        if e:
            if not e[0].endswith('/'):
                got[e[0]] = e[1]
            p = e[2]
        else:
            p += 4
    names, p = [], 0
    while (p := m.find(b'PK\x01\x02', p)) >= 0:
        if p + 46 > len(m):
            break
        nl = struct.unpack('<H', m[p + 28:p + 30])[0]
        try:
            names.append(m[p + 46:p + 46 + nl].decode('utf-8'))
        except UnicodeDecodeError:
            pass
        p += 46
    return got, [n for n in names if n not in got and not n.endswith('/')]


def _xml_text(b, tag, para):
    s = b.decode('utf-8', 'replace')
    out = []
    for blk in re.split(r'</%s>' % para, s):
        t = ''.join(re.findall(r'<%s(?: [^>]*)?>([^<]*)</%s>' % (tag, tag), blk))
        if t:
            out.append(t)
    r = '\n'.join(out)
    for a, c in (('&lt;', '<'), ('&gt;', '>'), ('&quot;', '"'), ('&apos;', "'"), ('&amp;', '&')):
        r = r.replace(a, c)
    return r


def _ooxml(got):
    """사라진 뼈대 파일 ([Content_Types].xml · _rels/.rels) 을 표준대로 다시 씀 → 다시 쓴 이름들"""
    main = next((n for n in ('word/document.xml', 'xl/workbook.xml', 'ppt/presentation.xml') if n in got), None)
    made = []
    if not main:
        return made
    if '[Content_Types].xml' not in got:
        kinds = {'xml': 'application/xml', 'rels': 'application/vnd.openxmlformats-package.relationships+xml', 'png': 'image/png',
                 'jpeg': 'image/jpeg', 'jpg': 'image/jpeg', 'gif': 'image/gif', 'emf': 'image/x-emf', 'wmf': 'image/x-wmf', 'bin': 'application/vnd.openxmlformats-officedocument.oleObject'}
        x = ''.join('<Default Extension="%s" ContentType="%s"/>' % kv for kv in kinds.items())
        for n in got:
            for pat, ct in _PARTS:
                if re.fullmatch(pat, n):
                    x += '<Override PartName="/%s" ContentType="%s"/>' % (n, ct)
        got['[Content_Types].xml'] = (_XML + '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">' + x + '</Types>').encode()
        made.append('[Content_Types].xml')
    if '_rels/.rels' not in got:
        got['_rels/.rels'] = (_XML + '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="%s/officeDocument" Target="%s"/></Relationships>' % (_REL, main)).encode()
        made.append('_rels/.rels')
    return made


def _new(path):
    os.makedirs(os.path.dirname(path) or '.', exist_ok=True)
    return open(path, 'xb')


def rescue_zip(src, dst):
    """→ [만든 파일], 설명"""
    with open(src, 'rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
        got, lost = zip_entries(m)
    if not got:
        return [], ''
    n = len(got)
    made = _ooxml(got)
    lost = [x for x in lost if x not in made]
    with _new(dst) as f, zipfile.ZipFile(f, 'w', zipfile.ZIP_DEFLATED) as z:
        for name in sorted(got, key=lambda s: (s != '[Content_Types].xml', s != '_rels/.rels')):
            z.writestr(zipfile.ZipInfo(name), got[name], zipfile.ZIP_DEFLATED)
    out = [dst]
    text = ''
    if 'word/document.xml' in got:
        text = _xml_text(got['word/document.xml'], 'w:t', 'w:p')
    elif 'xl/sharedStrings.xml' in got:
        text = _xml_text(got['xl/sharedStrings.xml'], 't', 'si')
    else:
        text = '\n\n'.join(_xml_text(got[k], 'a:t', 'a:p') for k in sorted(got) if re.fullmatch(r'ppt/slides/slide\d+\.xml', k))
    if text:
        with _new(dst + '.본문.txt') as f:
            f.write(text.encode('utf-8'))
        out.append(dst + '.본문.txt')
    msg = 'ZIP 항목 %d 개를 CRC 확인해 건짐' % n
    if made:
        msg += ' · 뼈대 %d 개 다시 씀' % len(made)
    if lost:
        msg += ' · 잃은 항목 %d 개 (%s%s)' % (len(lost), ', '.join(lost[:3]), ' …' if len(lost) > 3 else '')
    return out, msg


# ── PDF ──
_STR = re.compile(rb'\((?:\\.|[^()\\])*\)', re.S)
_OBJ = re.compile(rb'(?<![0-9])(\d{1,7})[ \t]+(\d{1,5})[ \t]+obj\b')


def _pdf_objs(m):
    """온전한 개체만 {번호: 바이트} — 압축 자료는 풀려야 온전함 · 개체 묶음 (ObjStm) 은 풀어서 낱개로"""
    objs, trailer = {}, b''
    for h in _OBJ.finditer(m):
        end = m.find(b'endobj', h.end())
        if end < 0:
            continue
        body = m[h.end():end]
        s = re.search(rb'stream\r?\n', body)
        nxt = _OBJ.search(body[:s.start()] if s else body)
        if nxt:
            continue
        num = int(h.group(1))
        if s:
            head = body[:s.start()]
            e = body.rfind(b'endstream')
            if e < 0:
                continue
            raw = body[s.end():e]
            plain = None
            if formats.flate_first(head):
                try:
                    plain = zlib.decompressobj().decompress(raw, 64 << 20)
                except zlib.error:
                    continue
            elif b'/DCTDecode' in head and formats.jpg_end(raw)[1]:
                continue
            if b'/XRef' in head and re.search(rb'/Type\s*/XRef', head):
                trailer = trailer or head
                continue
            if re.search(rb'/Type\s*/ObjStm', head):
                n, first = re.search(rb'/N\s+(\d+)', head), re.search(rb'/First\s+(\d+)', head)
                if plain and n and first:
                    f0 = int(first.group(1))
                    nums = re.findall(rb'\d+', plain[:f0])[:2 * int(n.group(1))]
                    at = [(int(nums[i]), int(nums[i + 1])) for i in range(0, len(nums) - 1, 2)]
                    for i, (k, o) in enumerate(at):
                        objs.setdefault(k, b'\n' + plain[f0 + o:f0 + at[i + 1][1] if i + 1 < len(at) else len(plain)].strip() + b'\n')
                continue
        elif re.search(rb'[\x00-\x08\x0e-\x1f\x7f-\xff]', _STR.sub(b'', body)):      # 문자열 밖에 이진 바이트 → 암호화 구간에 걸침
            continue
        objs[num] = body
    for t in re.finditer(rb'trailer\s*(<<.*?>>)\s*startxref', m, re.S):
        trailer = t.group(1)
    return objs, trailer


def rescue_pdf(src, dst):
    with open(src, 'rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
        if b'/Encrypt' in m[max(0, len(m) - 4096):]:
            return [], ''
        objs, trailer = _pdf_objs(m)
    if not objs:
        return [], ''
    top = max(objs) + 1
    pages = [k for k, b in objs.items() if re.search(rb'/Type\s*/Page\b(?!s)', b)]
    if not pages:
        return [], ''
    note, alive = '', len(objs)
    root = re.search(rb'/Root\s+(\d+)\s+\d+\s+R', trailer)
    root = int(root.group(1)) if root else next((k for k, b in objs.items() if re.search(rb'/Type\s*/Catalog\b', b)), 0)
    tree = {k for k, b in objs.items() if re.search(rb'/Type\s*/Pages\b', b)}
    cat = objs.get(root, b'')
    p = re.search(rb'/Pages\s+(\d+)\s+\d+\s+R', cat)
    kids = set()                       # 남은 쪽 나무가 모든 쪽을 가리키는지
    stack, seen = [int(p.group(1))] if p else [], set()
    whole = bool(p)
    while stack:
        k = stack.pop()
        if k in seen:
            continue
        seen.add(k)
        if k in tree:
            for c in re.findall(rb'(\d+)\s+\d+\s+R', (re.search(rb'/Kids\s*\[(.*?)\]', objs[k], re.S) or [b'', b''])[1]):
                stack.append(int(c))
        elif k in objs:
            kids.add(k)
        else:
            whole = False
    if not whole or kids != set(pages):   # 나무가 끊김 → 살아남은 쪽만으로 새 나무
        order = sorted(pages)
        objs[top] = b'\n<</Type/Pages/Count %d/Kids[%s]/MediaBox[0 0 612 792]>>\n' % (len(order), b' '.join(b'%d 0 R' % k for k in order))
        for k in order:
            b = re.sub(rb'/Parent\s+\d+\s+\d+\s+R', b'', objs[k])
            objs[k] = re.sub(rb'<<', b'<</Parent %d 0 R' % top, b, count=1)
        root = top + 1
        objs[root] = b'\n<</Type/Catalog/Pages %d 0 R>>\n' % top
        note = ' · 쪽 차례를 새로 만듦'
    for b in list(objs.values()):          # 글꼴 개체를 잃었으면 기본 글꼴로 (쪽이 열리고 영문은 읽힘)
        for d in re.findall(rb'/Font\s*<<(.*?)>>', b, re.S):
            for x in re.findall(rb'(\d+)\s+\d+\s+R', d):
                objs.setdefault(int(x), b'\n<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>\n')
    refs = {int(x) for k in pages for c in re.findall(rb'/Contents\s*(\[[^\]]*\]|\d+\s+\d+\s+R)', objs[k]) for x in re.findall(rb'(\d+)\s+\d+\s+R', c)}
    gone = len([r for r in refs if r not in objs])
    with _new(dst) as f:
        f.write(b'%PDF-1.7\n%\xe2\xe3\xcf\xd3\n')
        at = {}
        for k in sorted(objs):
            at[k] = f.tell()
            f.write(b'%d 0 obj' % k + (b'' if objs[k][:1].isspace() else b'\n') + objs[k] + b'endobj\n')
        x = f.tell()
        size = max(at) + 1
        f.write(b'xref\n0 %d\n0000000000 65535 f \n' % size)
        for k in range(1, size):
            f.write(b'%010d 00000 n \n' % at[k] if k in at else b'0000000000 65535 f \n')
        f.write(b'trailer\n<</Size %d/Root %d 0 R>>\nstartxref\n%d\n%%%%EOF\n' % (size, root, x))
    return [dst], 'PDF 개체 %d 개 · 쪽 %d 장을 건짐%s%s' % (alive, len(pages), note, ' · 본문을 잃은 자리 %d 곳' % gone if gone else '')


# ── 글 ──
def rescue_text(src, dst, enc):
    """enc = 암호화된 구간 [(시작, 길이)…] — 그 밖만 옮기고 잃은 자리를 표시"""
    lost, pos, any_ = 0, 0, 0
    size = os.path.getsize(src)
    with open(src, 'rb') as f, _new(dst) as g:
        for s, n in list(enc) + [(size, 0)]:
            f.seek(pos)
            b = f.read(max(0, s - pos))
            t = (formats._decode(b) if b else '') or b.decode('utf-8', 'replace')
            t = t.strip('\ufffd')
            any_ += len(t)
            g.write(t.encode('utf-8'))
            if n:
                g.write(('\n\n[… 암호화되어 잃은 %d 바이트 …]\n\n' % n).encode('utf-8'))
                lost += n
            pos = s + n
    if not any_:
        os.remove(dst)      # 방금 만든 빈 파일
        return [], ''
    return [dst], '글 %d 자를 건짐 · 잃은 %d 바이트 표시함' % (any_, lost)


# ── 디스크 이미지 · 큰 덩어리에서 통째로 찾기 ──
def carve(src, outdir, limit=100000, progress=None):
    """지워진 원본 찾기 — png · jpg · gif · pdf · zip (docx …) 를 머리글로 찾아 구조가 맞는 것만 저장 (한 조각으로 이어진 파일만)
    한 번에 하나씩 (경로, 설명) 을 내줌"""
    sig = re.compile(rb'\x89PNG\r\n\x1a\n|\xff\xd8\xff[\xc0-\xfe]|GIF8[79]a|%PDF-[12]\.\d|PK\x03\x04')
    done, n = 0, 0
    with open(src, 'rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
        for h in sig.finditer(m):
            p = h.start()
            if progress:
                progress(p, len(m))
            if p < done or n >= limit:
                continue
            kind, end = _extent(m, p)
            if not end:
                continue
            dst = os.path.join(outdir, '%012x.%s' % (p, kind))
            with _new(dst) as g:
                for o in range(p, end, 1 << 20):
                    g.write(m[o:min(end, o + (1 << 20))])
            st, why = formats.check(dst, kind)
            if st == 'bad':
                os.remove(dst)      # 방금 만든 것
                continue
            done = end
            n += 1
            yield dst, why


def _extent(m, p):
    top = min(len(m), p + (1 << 30))
    if m[p] == 0x89:
        q = p + 8
        while q + 12 <= top:
            size, k = struct.unpack('>I4s', m[q:q + 8])
            q += 12 + size
            if k == b'IEND':
                return 'png', q if q <= top else 0
            if not k.isalpha():
                break
        return 'png', 0
    if m[p] == 0xff:
        end, err = formats.jpg_end(m, p)
        return 'jpg', 0 if err else end
    if m[p] == 0x47:
        q = m.find(b'\0;', p, min(top, p + (64 << 20)))
        return 'gif', q + 2 if q > 0 else 0
    if m[p] == 0x25:
        nxt = m.find(b'%PDF-', p + 5, top)
        q = m.rfind(b'%%EOF', p, nxt if nxt > 0 else top)
        return 'pdf', q + 5 if q > 0 else 0
    q = p
    while (q := m.find(b'PK\x05\x06', q, top)) > 0:      # 목록 끝 → 목록 자리 · 크기로 이 묶음의 것인지 확인
        if q + 22 > len(m):
            break
        size, off, cl = struct.unpack('<IIH', m[q + 12:q + 22])
        if q - size - off == p:
            names = m[p + off:q]
            ext = 'docx' if b'word/document.xml' in names else 'xlsx' if b'xl/workbook.xml' in names else 'pptx' if b'ppt/presentation.xml' in names else 'zip'
            return ext, q + 22 + cl
        if off + size < q - p:
            break
        q += 4
    return 'zip', 0
