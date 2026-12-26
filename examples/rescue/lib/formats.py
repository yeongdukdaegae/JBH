"""파일 형식: 머리글 · 구조 검사 — "복구됨" 은 여기 검사를 통과해야만 붙음

check(경로, 형식) → (상태, 설명)
  ok    내용까지 맞음 (CRC · 압축 풀기 · 문법)
  weak  겉 구조만 맞음 — 내용이 멀쩡한지는 이 형식으로는 알 수 없음
  bad   깨짐
"""
import json
import mmap
import os
import re
import struct
import zipfile
import zlib

LIMIT = 2 << 30          # 압축을 풀어 검사하는 최대 크기 (압축 폭탄 막기)
TEXT_MAX = 64 << 20

# 형식: (확장자들, [(자리, 머리글)…])   ※ 여럿이면 그중 하나
FORMATS = {
    'png': ('png', [(0, b'\x89PNG\r\n\x1a\n\0\0\0\rIHDR')]),
    'jpg': ('jpg jpeg jfif', [(0, b'\xff\xd8\xff\xe0'), (0, b'\xff\xd8\xff\xe1'), (0, b'\xff\xd8\xff\xdb'), (0, b'\xff\xd8\xff')]),
    'gif': ('gif', [(0, b'GIF89a'), (0, b'GIF87a')]),
    'bmp': ('bmp', [(0, b'BM')]),
    'pdf': ('pdf ai', [(0, b'%PDF-1.'), (0, b'%PDF-2.')]),
    'zip': ('zip docx xlsx pptx docm xlsm pptm odt ods odp hwpx jar apk epub', [(0, b'PK\x03\x04')]),
    'ole': ('hwp doc xls ppt msi msg', [(0, b'\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1')]),
    'sqlite': ('db sqlite sqlite3 db3', [(0, b'SQLite format 3\0')]),
    'gz': ('gz tgz', [(0, b'\x1f\x8b\x08')]),
    '7z': ('7z', [(0, b"7z\xbc\xaf'\x1c")]),
    'rar': ('rar', [(0, b'Rar!\x1a\x07')]),
    'mp4': ('mp4 mov m4v m4a 3gp', [(4, b'ftyp')]),
    'mp3': ('mp3', [(0, b'ID3'), (0, b'\xff\xfb'), (0, b'\xff\xf3')]),
    'riff': ('wav avi webp', [(0, b'RIFF')]),
    'ogg': ('ogg oga ogv opus', [(0, b'OggS')]),
    'jbx': ('jbx', [(0, b'JBLX')]),                 # JawBreaker 사용자 라이브러리
    'psd': ('psd', [(0, b'8BPS\0\x01')]),
}
TEXT_EXT = 'txt csv tsv log md json xml html htm css js ts py c h cpp hpp cs java php sql ini cfg conf yml yaml jb jbl jbs srt rtf svg bat sh ps1'.split()
EXT = {e: f for f, (exts, _) in FORMATS.items() for e in exts.split()}
EXT.update({e: 'text' for e in TEXT_EXT})
SURE = {'png', 'jpg', 'gif', 'zip', 'pdf', 'sqlite', 'gz'}      # 내용까지 검사되는 형식 (글은 머리글이 없어 뒤로)
SOLID = {'png', 'jpg', 'gif', 'zip', 'gz', '7z', 'rar', 'mp4', 'mp3', 'ogg'}   # 원래부터 고엔트로피 — 엔트로피로는 암호화와 구별 안 됨


def expected(name):
    """이름에서 (원래 확장자, 원래 이름) — a.docx.id-12.[x@y].locked → ('docx', 'a.docx')"""
    low = name.lower()
    ext = low.rsplit('.', 1)[-1] if '.' in low else ''
    if ext in EXT:
        return ext, name
    if ext in ('br', 'brotli', 'bz2', 'xz', 'zst', 'lz4', 'lzma', 'gpg'):      # 원래 겹쳐 붙이는 압축 · 암호 이름 — 랜섬웨어가 덧붙인 것이 아님
        return '', name
    best = None
    for m in re.finditer(r'\.([a-z0-9]{1,5})(?=[.\[({_\- ])', low):
        if m.group(1) in EXT:
            best = m
    return (best.group(1), name[:best.end(1)]) if best else ('', name)


def sniff(head):
    for f, (_, sigs) in FORMATS.items():
        if any(len(s) >= 3 and head[o:o + len(s)] == s for o, s in sigs):
            return f
    return 'bmp' if head[:2] == b'BM' and head[6:10] == b'\0\0\0\0' and len(head) >= 14 else ''


def magics(ext):
    """열쇠를 시험할 머리글 [(마스크, 값)…] — 16 바이트 안 · 24 비트가 안 되는 것은 뺌 (우연히 맞음)"""
    if EXT.get(ext) == 'bmp':                    # 'BM' + 크기 + 늘 0 인 네 바이트
        return [(b'\xff\xff\0\0\0\0\xff\xff\xff\xff', b'BM' + bytes(8))]
    out = []
    for o, s in FORMATS.get(EXT.get(ext, ''), ('', []))[1]:
        if len(s) >= 3:
            m, v = (b'\0' * o + b'\xff' * len(s))[:16], (b'\0' * o + s)[:16]
            if not any(v.startswith(b) and a == m[:len(a)] for a, b in out):
                out.append((m, v))
    return out


def matches(head, ext):
    """머리글이 그 형식다운지 — 글 형식은 '글자뿐' 인지"""
    f = EXT.get(ext, '')
    if f == 'text':
        return looks_text(head)
    return any(head[o:o + len(s)] == s for o, s in FORMATS[f][1]) if f in FORMATS else False


def looks_text(b):
    if not b or any(c < 9 or 13 < c < 32 or c in (11, 127) for c in b.rstrip(b'\x1a')):      # 끝의 1a = 옛 DOS 글의 끝 표시
        return b[:2] in (b'\xff\xfe', b'\xfe\xff')
    return _decode(b) is not None


def _decode(b):
    for enc in ('utf-8-sig', 'cp949'):
        try:
            return b.decode(enc)
        except UnicodeDecodeError as e:
            if e.start >= len(b) - 4 and len(b) > 8:      # 잘린 끝 글자
                return b[:e.start].decode(enc)
    return None


# ── 형식마다 ─────────────────────────────
def _png(m, path):
    p, idat, z = 8, 0, zlib.decompressobj()
    while p + 12 <= len(m):
        n = struct.unpack('>I', m[p:p + 4])[0]
        kind = m[p + 4:p + 8]
        if p + 12 + n > len(m):
            return 'bad', 'PNG 조각이 잘림 (%d)' % p
        if zlib.crc32(m[p + 4:p + 8 + n]) != struct.unpack('>I', m[p + 8 + n:p + 12 + n])[0]:
            return 'bad', 'PNG CRC 가 다름 (%d)' % p
        idat += kind == b'IDAT'
        p += 12 + n
        if kind == b'IEND':
            return ('ok', 'PNG 모든 조각 CRC 맞음') if idat else ('bad', 'PNG 그림 자료 없음')
    return 'bad', 'PNG 끝이 없음'


def jpg_end(m, p=0):
    """(끝 자리, 오류) — SOS 뒤의 FF 는 00 · RST · 다음 마커여야 함 → 중간이 암호화되면 바로 드러남"""
    n = len(m)
    p += 2
    scans = 0
    while p + 4 <= n:
        if m[p] != 0xff:
            return p, '마커 자리가 아님'
        k = m[p + 1]
        if k == 0xff:
            p += 1
            continue
        if k == 0xd9:
            return (p + 2, '') if scans else (p, '그림 자료 없음')
        if not 0xc0 <= k <= 0xfe or 0xd0 <= k <= 0xd8:
            return p, '없는 마커 %02x' % k
        p += 2 + struct.unpack('>H', m[p + 2:p + 4])[0]
        if k == 0xda:
            scans += 1
            while True:
                p = m.find(b'\xff', p)
                if p < 0 or p + 1 >= n:
                    return n, '끝 (EOI) 이 없음'
                k = m[p + 1]
                if k == 0 or 0xd0 <= k <= 0xd7:
                    p += 2
                elif k == 0xff:
                    p += 1
                else:
                    break
    if p + 2 <= n and m[p:p + 2] == b'\xff\xd9' and scans:
        return p + 2, ''
    return n, '끝 (EOI) 이 없음'


def _jpg(m, path):
    end, err = jpg_end(m)
    return ('bad', 'JPEG %s (%d)' % (err, end)) if err else ('ok', 'JPEG 흐름이 끝까지 이어짐')


def _zip(m, path):
    try:
        with zipfile.ZipFile(path) as z:
            infos = z.infolist()
            if not infos:
                return 'weak', '빈 ZIP'
            if any(i.flag_bits & 1 for i in infos):
                return 'weak', '비밀번호가 걸린 ZIP — 내용은 확인 못 함'
            if sum(i.file_size for i in infos) > LIMIT:
                return 'weak', '너무 커서 목록만 확인'
            bad = z.testzip()
            return ('bad', 'ZIP 항목 CRC 가 다름: ' + bad) if bad else ('ok', 'ZIP 항목 %d 개 CRC 맞음' % len(infos))
    except (zipfile.BadZipFile, zlib.error, EOFError, struct.error, ValueError, NotImplementedError, OSError, RuntimeError) as e:
        return 'bad', 'ZIP: %s' % e


def flate_first(head):
    """PDF 개체 머리의 첫 필터가 FlateDecode 인지 (ASCII85 등이 먼저면 바로 풀 수 없음)"""
    f = re.search(rb'/Filter\s*\[?\s*/(\w+)', head)
    return bool(f) and f.group(1) in (b'FlateDecode', b'Fl')


def _xref_hole(m, at):
    """차례표 (고전 꼴) 가 가리키는 곳에 '번호 0 obj' 대신 글자가 아닌 것이 있는 개체 수 — 살짝 어긋난 PDF 는 흔하므로 글자면 넘어감"""
    t, n, bad = re.match(rb'\s*xref\s+', m[at:at + 64]), 0, 0
    p = at + t.end() if t else 0
    while t:
        s = re.match(rb'(\d+) (\d+)\s+', m[p:p + 32])
        if not s:
            break
        p += s.end()
        for k in range(int(s.group(2))):
            e = m[p + 20 * k:p + 20 * k + 18]
            if len(e) < 18 or not e[:10].isdigit():
                return bad
            if e[17:18] == b'n':
                b = m[int(e[:10]):int(e[:10]) + 12]
                bad += not re.match(rb'\s*%d\s+\d+\s+obj' % (int(s.group(1)) + k), b) and bool(re.search(rb'[\x00-\x08\x0e-\x1f\x7f-\xff]', b))
        p += 20 * int(s.group(2))
    return bad


def _pdf(m, path):
    tail = m[max(0, len(m) - 2048):]
    if b'%%EOF' not in tail:
        return 'bad', 'PDF 끝 (%%EOF) 이 없음'
    x = re.findall(rb'startxref\s+(\d+)', tail)
    if not x or not (int(x[-1]) < len(m) and re.match(rb'\s*(xref|\d+\s+\d+\s+obj)', m[int(x[-1]):int(x[-1]) + 40])):
        return 'bad', 'PDF 차례표 (xref) 자리가 틀림'
    hole = _xref_hole(m, int(x[-1]))
    if hole:
        return 'bad', 'PDF 차례표가 가리키는 개체 %d 개의 자리가 깨짐' % hole
    locked = b'/Encrypt' in tail
    good = 0
    for s in re.finditer(rb'(?<!end)stream\r?\n', m):
        head = m[max(0, s.start() - 4096):s.start()]
        if locked or not flate_first(head[head.rfind(b' obj') + 1:]):
            continue
        try:
            zlib.decompressobj().decompress(m[s.end():s.end() + (32 << 20)], 64 << 20)
            good += 1
        except zlib.error:
            return 'bad', 'PDF 안의 압축 자료가 깨짐 (%d)' % s.end()
    objs = len(re.findall(rb'\d+\s+\d+\s+obj\b', m))
    ends = len(re.findall(rb'\bendobj\b', m))
    if abs(objs - ends) > max(1, objs // 20):
        return 'bad', 'PDF 개체의 처음과 끝 수가 다름 (%d · %d)' % (objs, ends)
    return ('ok', 'PDF 압축 자료 %d 개 모두 풀림' % good) if good else ('weak', 'PDF 구조만 확인')


def _ole(m, path):
    try:
        shift = struct.unpack('<H', m[30:32])[0]
        if shift not in (9, 12):
            return 'bad', 'OLE 구역 크기가 틀림'
        sec = 1 << shift
        nfat, dirs = struct.unpack('<I', m[44:48])[0], struct.unpack('<I', m[48:52])[0]
        total = (len(m) - sec) // sec + 1
        fat = []
        difat = [d for d in struct.unpack('<109I', m[76:512]) if d < 0xfffffffa][:nfat]
        for d in difat:
            o = (d + 1) * sec
            if o + sec > len(m):
                return 'bad', 'OLE 구역표가 파일 밖을 가리킴'
            fat += struct.unpack('<%dI' % (sec // 4), m[o:o + sec])
        o = (dirs + 1) * sec
        if m[o:o + 20] != 'Root Entry'.encode('utf-16le'):
            return 'bad', 'OLE 목록 (Root Entry) 이 깨짐'
        if max((i for i, v in enumerate(fat) if v != 0xffffffff), default=0) >= total:
            return 'bad', 'OLE 끝이 잘림'
        if any(total < v < 0xfffffffa for v in fat[:total]):
            return 'bad', 'OLE 구역표 값이 깨짐'
        return 'weak', 'OLE (hwp · doc) 목록 · 구역표 맞음 — 본문은 확인 못 함'
    except struct.error:
        return 'bad', 'OLE 머리가 잘림'


def _sqlite(m, path):
    try:
        import sqlite3
        from urllib.parse import quote
    except ImportError:
        return 'weak', 'SQLite 머리글만 확인'
    try:
        db = sqlite3.connect('file:%s?mode=ro&immutable=1' % quote(os.path.abspath(path).replace('\\', '/')), uri=True)
        try:
            r = db.execute('PRAGMA quick_check(1)').fetchone()[0]
        finally:
            db.close()
        return ('ok', 'SQLite quick_check 통과') if r == 'ok' else ('bad', 'SQLite: ' + str(r)[:120])
    except sqlite3.Error as e:
        return 'bad', 'SQLite: %s' % e


def _gz(m, path):
    pos, total = 0, 0
    try:
        while pos < len(m) and m[pos:pos + 2] == b'\x1f\x8b':
            d = zlib.decompressobj(31)
            while not d.eof:
                chunk = m[pos:pos + 65536]
                if not chunk:
                    return 'bad', 'gzip 이 잘림'
                total += len(d.decompress(chunk, 1 << 24))
                pos += len(chunk) - len(d.unconsumed_tail) - len(d.unused_data)
                if total > LIMIT:
                    return 'weak', '너무 커서 앞부분만 확인'
        return 'ok', 'gzip CRC 맞음'
    except zlib.error as e:
        return 'bad', 'gzip: %s' % e


def _mp4(m, path):
    p, kinds = 0, []
    while p + 8 <= len(m):
        n, k = struct.unpack('>I4s', m[p:p + 8])
        if n == 1 and p + 16 <= len(m):
            n = struct.unpack('>Q', m[p + 8:p + 16])[0]
        elif n == 0:
            n = len(m) - p
        if n < 8 or p + n > len(m) or not re.fullmatch(rb'[\x20-\x7e\xa9]{4}', k):
            return 'bad', 'MP4 상자가 깨짐 (%d)' % p
        kinds.append(k)
        p += n
    if b'moov' not in kinds or p != len(m):
        return 'bad', 'MP4 차례 (moov) 가 없거나 끝이 안 맞음'
    return 'weak', 'MP4 상자 구조 맞음 — 영상 자료는 확인 못 함'


def _riff(m, path):
    n = struct.unpack('<I', m[4:8])[0] + 8 if len(m) >= 12 else 0
    if not n or n > len(m) + 1:
        return 'bad', 'RIFF 크기가 안 맞음'
    p, e = 12, n
    while p + 8 <= e:
        k, s = struct.unpack('<4sI', m[p:p + 8])
        if not re.fullmatch(rb'[\x20-\x7e]{4}', k) or p + 8 + s > e + 1:
            return 'bad', 'RIFF 조각이 깨짐 (%d)' % p
        p += 8 + s + (s & 1)
    return 'weak', 'RIFF 조각 구조 맞음 — 소리 · 그림 자료는 확인 못 함'


def _gif(m, path):
    p = 13 + (3 << ((m[10] & 7) + 1) if m[10] & 0x80 else 0) if len(m) > 13 else len(m)
    try:
        while True:
            k = m[p]
            if k == 0x3b:
                return 'ok', 'GIF 블록이 끝까지 이어짐'
            if k == 0x21:
                p += 2
            elif k == 0x2c:
                p += 10 + (3 << ((m[p + 9] & 7) + 1) if m[p + 9] & 0x80 else 0) + 1
            else:
                return 'bad', 'GIF 블록이 깨짐 (%d)' % p
            while m[p]:
                p += m[p] + 1
            p += 1
    except IndexError:
        return 'bad', 'GIF 가 잘림'


def _bmp(m, path):
    if len(m) < 54:
        return 'bad', 'BMP 가 잘림'
    size, off = struct.unpack('<I4xI', m[2:14])
    w, h, planes, bpp, comp = struct.unpack('<iiHHI', m[18:34])
    if planes != 1 or bpp not in (1, 4, 8, 16, 24, 32) or off >= len(m) or (not comp and off + (abs(w) * bpp + 31) // 32 * 4 * abs(h) > len(m)):
        return 'bad', 'BMP 머리 값이 틀림'
    return 'weak', 'BMP 머리 · 크기 맞음 — 화소는 확인 못 함'


def _7z(m, path):
    if len(m) < 32 or zlib.crc32(m[12:32]) != struct.unpack('<I', m[8:12])[0]:
        return 'bad', '7z 머리 CRC 가 다름'
    o, n, c = struct.unpack('<QQI', m[12:32])
    if 32 + o + n > len(m) or zlib.crc32(m[32 + o:32 + o + n]) != c:
        return 'bad', '7z 목록 CRC 가 다름'
    return 'weak', '7z 머리 · 목록 CRC 맞음 — 내용은 확인 못 함'


def _jbx(m, path):
    n, p = struct.unpack('<I', m[4:8])[0], 8
    for _ in range(n):
        for _ in range(2):                     # 이름 · 내용
            size = struct.unpack('<I', m[p:p + 4])[0]
            p += 4 + size
            if p > len(m):
                return 'bad', 'JBX 항목이 잘림'
    return ('weak', 'JBX 항목 %d 개 구조 맞음' % n) if p == len(m) else ('bad', 'JBX 끝이 안 맞음')


def _ogg(m, path):
    p = 0
    while p + 27 <= len(m):
        if m[p:p + 4] != b'OggS':
            return 'bad', 'Ogg 쪽이 깨짐 (%d)' % p
        seg = m[p + 26]
        p += 27 + seg + sum(m[p + 27:p + 27 + seg])
    return ('weak', 'Ogg 쪽이 이어짐 — 소리는 확인 못 함') if p == len(m) else ('bad', 'Ogg 가 잘림')


_CHECK = {'png': _png, 'jpg': _jpg, 'zip': _zip, 'pdf': _pdf, 'ole': _ole, 'sqlite': _sqlite, 'gz': _gz, 'mp4': _mp4,
          'riff': _riff, 'gif': _gif, 'bmp': _bmp, '7z': _7z, 'ogg': _ogg, 'jbx': _jbx}


_CTRL = re.compile(rb'[\x00-\x08\x0b\x0e-\x1f\x7f]')


def _text(path, ext):
    size = os.path.getsize(path)
    with open(path, 'rb') as f:
        b = f.read(TEXT_MAX)
    if b[:2] in (b'\xff\xfe', b'\xfe\xff'):
        try:
            b.decode('utf-16')
            return 'ok', '글 (UTF-16)'
        except UnicodeDecodeError:
            return 'bad', '글자로 읽히지 않음'
    if not looks_text(b):
        if not _CTRL.search(b) and sum(c < 128 for c in b) >= len(b) * 0.8:
            return 'weak', '글이지만 다른 인코딩 (Latin-1 등)'
        if _decode(b) is not None and all(len(_CTRL.findall(b[i:i + 64])) <= 3 for i in range(0, len(b), 64)):      # 암호문이면 어느 64 바이트든 7 개쯤 · 여기저기 하나씩은 터미널 색 같은 것
            return 'weak', '글이지만 제어 문자가 드문드문 섞임'
        return 'bad', '글자로 읽히지 않음'
    if ext == 'json' and size <= TEXT_MAX:
        try:
            json.loads(b.decode('utf-8-sig'))
            return 'ok', 'JSON 문법 맞음'
        except (ValueError, RecursionError):
            return 'weak', '글이지만 JSON 문법은 아님'
    return ('ok', '글로 읽힘') if size <= TEXT_MAX else ('weak', '앞 64 MB 만 확인')


def end(path, ext):
    """형식이 스스로 말하는 파일의 끝 (모르면 0) — 랜섬웨어가 덧붙인 꼬리를 떼는 데 씀"""
    f = EXT.get(ext, ext)
    with open(path, 'rb') as h, mmap.mmap(h.fileno(), 0, access=mmap.ACCESS_READ) as m:
        try:
            if f == 'png':
                p = 8
                while m[p + 4:p + 8] != b'IEND':
                    p += 12 + struct.unpack('>I', m[p:p + 4])[0]
                return p + 12
            if f == 'jpg':
                return jpg_end(m)[0]
            if f == 'zip':
                p = m.rfind(b'PK\x05\x06')
                return p + 22 + struct.unpack('<H', m[p + 20:p + 22])[0] if p >= 0 else 0
            if f == 'pdf':
                p = m.rfind(b'%%EOF') + 5
                return p + (2 if m[p:p + 2] == b'\r\n' else 1 if m[p:p + 1] in (b'\n', b'\r') else 0) if p >= 5 else 0
            if f == 'sqlite':
                size, n = struct.unpack('>H', m[16:18])[0], struct.unpack('>I', m[28:32])[0]
                return (65536 if size == 1 else size) * n
            if f == 'bmp':
                return struct.unpack('<I', m[2:6])[0]
            if f == 'riff':
                n = struct.unpack('<I', m[4:8])[0] + 8
                return n + (n & 1)
            if f == 'mp4':                         # 상자를 차례로 건너뛰다가 이름이 글자가 아닌 곳 = 끝
                p = 0
                while p + 8 <= len(m) and re.fullmatch(rb'[A-Za-z0-9 _\xa9-]{4}', m[p + 4:p + 8]):
                    n = struct.unpack('>I', m[p:p + 4])[0]
                    n = struct.unpack('>Q', m[p + 8:p + 16])[0] if n == 1 else n
                    if n < 8 or p + n > len(m):
                        break
                    p += n
                return p
            if f == '7z':
                return 32 + sum(struct.unpack('<QQ', m[12:28]))
            if f == 'gif':
                return m.rfind(b'\0;') + 2
            if f == 'gz':
                p = 0
                while m[p:p + 3] == b'\x1f\x8b\x08':
                    d = zlib.decompressobj(31)
                    while not d.eof:
                        b = m[p:p + 65536]
                        d.decompress(b, 1 << 24)
                        p += len(b) - len(d.unconsumed_tail) - len(d.unused_data)
                return p
            if f == 'ole':
                shift = struct.unpack('<H', m[30:32])[0]
                sec, nfat = 1 << shift, struct.unpack('<I', m[44:48])[0]
                if nfat > 109:                     # 구역표가 더 이어지는 큰 파일은 자르지 않음
                    return 0
                fat = b''.join(m[(d + 1) * sec:(d + 2) * sec] for d in struct.unpack('<109I', m[76:512])[:nfat])
                used = [i for i, v in enumerate(struct.unpack('<%dI' % (len(fat) // 4), fat)) if v != 0xffffffff]
                return (max(used) + 2) * sec if used else 0
        except (struct.error, IndexError, zlib.error, ValueError):
            pass
    return 0


def check(path, ext):
    f = EXT.get(ext, ext)
    size = os.path.getsize(path)
    if not size:
        return 'bad', '빈 파일'
    if f == 'text':
        return _text(path, ext)
    with open(path, 'rb') as h:
        head = h.read(64)
        if not matches(head, ext if ext in EXT else FORMATS.get(f, ('',))[0].split(' ')[0]):
            return 'bad', '머리글이 다름'
        if f not in _CHECK:
            return 'weak', '머리글만 확인'
        with mmap.mmap(h.fileno(), 0, access=mmap.ACCESS_READ) as m:
            try:
                return _CHECK[f](m, path)
            except (struct.error, IndexError, ValueError) as e:
                return 'bad', '구조가 깨짐: %s' % e
