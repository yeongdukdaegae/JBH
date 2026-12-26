"""RSA — 공개키 읽기 · 메모리 덤프에서 소수 찾기 · 개인키 조립 · 잠긴 파일 키 풀기

RSA 자체를 깨는 것이 아님: 공격자가 쓴 프로그램이 개인키의 소수 p 를 메모리에 남겼을 때 (재부팅 전 · 2017 WannaCry 의
Windows XP ~ 7 · wanakiwi 가 쓴 약점) 그 p 로 n = p × q 를 나눠 개인키를 다시 만든다.
"""
import base64
import concurrent.futures
import mmap
import os
import re
import struct

import native

CHUNK = 64 << 20


# ── 공개키 ─────────────────────────────
def _der(b, i):
    """DER 하나 → (태그, 내용 시작, 끝)"""
    tag, n = b[i], b[i + 1]
    i += 2
    if n & 0x80:
        w = n & 0x7f
        n, i = int.from_bytes(b[i:i + w], 'big'), i + w
    return tag, i, i + n


def _ints(b, i, end):
    out = []
    while i < end:
        tag, a, z = _der(b, i)
        if tag == 0x02:
            out.append(int.from_bytes(b[a:z], 'big'))
        elif tag in (0x30, 0x03, 0x04):           # 묶음 · BIT STRING · OCTET STRING 안으로 들어감
            out += _ints(b, a + (1 if tag == 0x03 else 0), z)
        i = z
    return out


def from_der(b):
    """PKCS#1 · SubjectPublicKeyInfo · PKCS#8 → (n, e) — 개인키 꼴이면 (n, e) 만"""
    try:
        v = _ints(b, 0, len(b))
    except (IndexError, ValueError):
        return None
    v = v[1:] if v and v[0] == 0 else v           # 개인키의 판 번호 0
    v = v[1:] if v and v[0] == 0 else v           # PKCS#8 의 판 번호 + 안쪽 판 번호
    n = next((x for x in v if x.bit_length() >= 512), None)
    if n is None:
        return None
    i = v.index(n)
    return (n, v[i + 1]) if i + 1 < len(v) and 3 <= v[i + 1] < n else None


def from_blob(b, i=0):
    """Windows CryptoAPI PUBLICKEYBLOB · PRIVATEKEYBLOB (WannaCry 의 00000000.pky) → (n, e)"""
    if b[i:i + 1] in (b'\x06', b'\x07') and b[i + 1:i + 2] == b'\x02' and b[i + 8:i + 11] == b'RSA':
        i += 8
    if b[i:i + 4] not in (b'RSA1', b'RSA2') or len(b) < i + 12:
        return None
    bits, e = struct.unpack('<II', b[i + 4:i + 12])
    k = bits // 8
    if bits not in (1024, 2048, 3072, 4096) or e < 3 or not e & 1 or len(b) < i + 12 + k:
        return None
    n = int.from_bytes(b[i + 12:i + 12 + k], 'little')
    return (n, e) if n.bit_length() == bits and n & 1 else None


def load_public(path):
    """공개키 파일 (PEM · DER · CryptoAPI 묶음) → (n, e) · 아니면 None"""
    if os.path.getsize(path) > 65536:
        return None
    with open(path, 'rb') as h:
        b = h.read()
    if b'-----BEGIN' in b:
        for m in re.finditer(rb'-----BEGIN ([A-Z ]*)-----(.*?)-----END', b, re.S):
            if b'ENCRYPTED' in m.group(1):
                continue
            try:
                k = from_der(base64.b64decode(re.sub(rb'\s', b'', m.group(2))))
            except ValueError:
                continue
            if k:
                return k
        return None
    if b[:4] == b'ssh-' or b.startswith(b'ssh-rsa'):
        return None
    return from_blob(b) or (from_der(b) if b[:1] == b'\x30' else None)


def moduli_in_dump(path, most=4):
    """공개키를 주지 않았을 때: 덤프 안의 CryptoAPI 키 묶음 ('RSA1' · 'RSA2') 에서 n 을 모음 (나온 차례 · most 개까지)"""
    out = []
    with open(path, 'rb') as h, mmap.mmap(h.fileno(), 0, access=mmap.ACCESS_READ) as m:
        for mark in (b'RSA2', b'RSA1'):
            i = m.find(mark)
            while i >= 0 and len(out) < most:
                k = from_blob(m[i:i + 12 + 512])
                if k and k[1] >= 17 and k not in out:
                    out.append(k)
                i = m.find(mark, i + 4)
    return out


# ── 소수 찾기 ─────────────────────────────
def _marker(k):
    """DER 정수 (맨 위 비트가 1 인 k 바이트 → 앞에 0 한 바이트) 의 머리"""
    n = k + 1
    return b'\x02' + (bytes([n]) if n < 128 else b'\x81' + bytes([n]) if n < 256 else b'\x82' + n.to_bytes(2, 'big')) + b'\x00'


def _der_primes(m, n, k):
    """덤프 속 DER · PEM 개인키 (자리가 4 바이트에 맞지 않을 수 있음) 에서 p"""
    found, mark = set(), _marker(k)

    def look(b):
        i = b.find(mark)
        while i >= 0:
            p = int.from_bytes(b[i + len(mark):i + len(mark) + k], 'big')
            if p > 1 and n % p == 0 and p != n:
                found.add(p)
            i = b.find(mark, i + 1)
    look(m)
    i = m.find(b'PRIVATE KEY-----')
    while i >= 0 and len(found) < 2:
        z = m.find(b'-----END', i)
        if z < 0:
            break
        try:
            look(base64.b64decode(re.sub(rb'\s', b'', m[i + 16:z])))
        except ValueError:
            pass
        i = m.find(b'PRIVATE KEY-----', z + 8)
    return found


def find_primes(path, keys):
    """생성기: 덤프에서 keys [(n, e) …] 의 소수 → (진행 0 ~ 1, {n: (p, 어디서)})"""
    size, out = os.path.getsize(path), {}
    keys = [x for x in keys if x[0].bit_length() % 64 == 0]
    if not keys or not size:
        yield 1.0, out
        return
    spans = [(a, min(CHUNK, size - a)) for a in range(0, size, CHUNK - 512)]
    jobs = [(n, a, z) for n, _ in keys for a, z in spans]
    hexn = lambda n: '%0*x' % (n.bit_length() // 4, n)
    one = native.workers() == 1                     # JAW 다리는 한 번에 하나 · 같은 스레드에서
    pool = None if one else concurrent.futures.ThreadPoolExecutor(native.workers())
    try:
        futs = [None if one else pool.submit(native.primefind, path, a, z, hexn(n)) for n, a, z in jobs]
        for i, ((n, a, z), fu) in enumerate(zip(jobs, futs)):
            for h in native.primefind(path, a, z, hexn(n)) if one else fu.result():
                p = int(h['p'], 16)
                if n % p == 0 and n not in out:
                    out[n] = (p, '덤프 %d 째 바이트 (%s 엔디언)' % (h['at'], '빅' if h['be'] else '리틀'))
            yield 0.9 * (i + 1) / len(jobs), out
    finally:
        if pool:
            pool.shutdown(cancel_futures=True)
    with open(path, 'rb') as h, mmap.mmap(h.fileno(), 0, access=mmap.ACCESS_READ) as m:
        for n, _ in keys:
            if n not in out:
                for p in _der_primes(m, n, n.bit_length() // 16):
                    out[n] = (p, '덤프 속 DER · PEM 개인키')
                    break
    yield 1.0, out


# ── 개인키 ─────────────────────────────
class Private:
    def __init__(self, n, e, p, where=''):
        q = n // p
        if p * q != n or p < 2 or q < 2:
            raise ValueError('p 가 n 을 나누지 않음')
        p, q = max(p, q), min(p, q)
        self.n, self.e, self.p, self.q, self.where = n, e, p, q, where
        self.d = pow(e, -1, (p - 1) * (q - 1))
        self.dp, self.dq, self.qi = self.d % (p - 1), self.d % (q - 1), pow(q, -1, p)
        self.k = (n.bit_length() + 7) // 8

    def raw(self, c):
        m1, m2 = pow(c % self.p, self.dp, self.p), pow(c % self.q, self.dq, self.q)
        return m2 + self.q * ((m1 - m2) * self.qi % self.p)

    def unwrap(self, block):
        """RSA 로 잠근 블록 → PKCS#1 v1.5 로 감싼 내용 · 아니면 None (CryptoAPI 는 바이트를 거꾸로 적으므로 둘 다)"""
        if len(block) != self.k:
            return None
        for order in ('little', 'big'):
            c = int.from_bytes(block, order)
            if c >= self.n:
                continue
            em = self.raw(c).to_bytes(self.k, 'big')
            if em[:2] == b'\x00\x02':
                z = em.find(b'\x00', 2)
                if z >= 10 and 0 not in em[2:z]:
                    return em[z + 1:]
        return None

    def pem(self):
        def i(x):
            b = x.to_bytes(x.bit_length() // 8 + 1, 'big')
            return b'\x02' + _len(len(b)) + b
        body = b''.join(i(x) for x in (0, self.n, self.e, self.d, self.p, self.q, self.dp, self.dq, self.qi))
        der = b'\x30' + _len(len(body)) + body
        b64 = base64.encodebytes(der).replace(b'\n', b'')
        return b'-----BEGIN RSA PRIVATE KEY-----\n' + b'\n'.join(b64[i:i + 64] for i in range(0, len(b64), 64)) + b'\n-----END RSA PRIVATE KEY-----\n'

    def blob(self):
        """CryptoAPI PRIVATEKEYBLOB — WannaCry 의 00000000.dky 꼴 (그 프로그램의 Decrypt 단추가 읽음)"""
        h, k = self.k // 2, self.k
        le = lambda x, w: x.to_bytes(w, 'little')
        return (b'\x07\x02\x00\x00\x00\xa4\x00\x00RSA2' + struct.pack('<II', k * 8, self.e) + le(self.n, k)
                + le(self.p, h) + le(self.q, h) + le(self.dp, h) + le(self.dq, h) + le(self.qi, h) + le(self.d, k))


def _len(n):
    return bytes([n]) if n < 128 else b'\x81' + bytes([n]) if n < 256 else b'\x82' + n.to_bytes(2, 'big')


# ── 파일 ─────────────────────────────
def wannacry(head, k):
    """WANACRY! 머리 → (잠긴 키, 원래 크기, 자료 시작) · 아니면 None
       꼴: 'WANACRY!' · 키 길이 (4) · RSA 로 잠근 AES-128 키 · 종류 (4) · 원래 크기 (8) · AES-128-CBC (IV 0) 자료"""
    if head[:8] != b'WANACRY!' or len(head) < 12:
        return None
    n = struct.unpack('<I', head[8:12])[0]
    if n != k or len(head) < 24 + n:
        return None
    return head[12:12 + n], struct.unpack('<Q', head[16 + n:24 + n])[0], 24 + n


def spots(head, tail, k):
    """RSA 로 잠근 파일 키가 있을 만한 자리 — 머리 · 꼬리 1 KB 안 · 4 바이트마다 → [(쪽, 자리, 블록)]
       자리: 머리는 파일 처음부터 · 꼬리는 블록 뒤에 남은 바이트 수"""
    for i in range(0, min(len(tail) - k, 1024) + 1, 4):
        yield 'tail', i, tail[len(tail) - i - k:len(tail) - i]
    for i in range(0, min(len(head) - k, 1024) + 1, 4):
        yield 'head', i, head[i:i + k]


def splits(m):
    """풀어낸 내용 → (키, IV · 모르면 None) 후보"""
    out = []
    for kn, ivn in ((32, 16), (16, 16), (32, 12), (32, 8), (24, 16)):
        if len(m) >= kn + ivn:
            out.append((m[:kn], m[kn:kn + ivn]))
    for kn in (32, 16, 24):
        if len(m) >= kn:
            out.append((m[:kn], None))
    return list(dict.fromkeys(out))


# ── 방금 만든 개인키 찾기 (감시) ─────────────────────────────
def _check(n, p, q, kind, at, out):
    if n > 1 << 500 and p > 1 and q > 1 and p * q == n and not any(x['n'] == n for x in out):
        out.append(dict(bits=n.bit_length(), kind=kind, at=at, n=n))


def _der_private(b, base, out):
    """DER RSAPrivateKey (판 0 · n · e · d · p · q) — 02 01 00 02 81|82 … 꼴에서 시작"""
    i = b.find(b'\x02\x01\x00\x02')
    while i >= 0 and len(out) < 8:
        try:
            v, j = [], i
            for _ in range(6):
                tag, a, z = _der(b, j)
                if tag != 0x02 or z > len(b):
                    break
                v.append(int.from_bytes(b[a:z], 'big'))
                j = z
            if len(v) == 6:
                _check(v[1], v[4], v[5], 'DER 개인키', base + i, out)
        except (IndexError, ValueError):
            pass
        i = b.find(b'\x02\x01\x00\x02', i + 1)


def private_in_dump(path, most=8):
    """메모리 덤프에서 RSA 개인키 구조 → [{bits, kind, at, n}] — p × q = n 이 맞는 것만
       CryptoAPI PRIVATEKEYBLOB ('RSA2' · 리틀 엔디언) · CNG BCRYPT_RSAKEY_BLOB ('RSA2' / 'RSA3' · 빅 엔디언) · DER · PEM"""
    out = []
    with open(path, 'rb') as h, mmap.mmap(h.fileno(), 0, access=mmap.ACCESS_READ) as m:
        for mark in (b'RSA2', b'RSA3'):
            i = m.find(mark)
            while i >= 0 and len(out) < most:
                hd = m[i + 4:i + 24]
                if len(hd) == 20:
                    bits, e = struct.unpack('<II', hd[:8])
                    k = bits // 8
                    if mark == b'RSA2' and bits in (1024, 2048, 3072, 4096) and e >= 3:              # CryptoAPI
                        raw = m[i + 12:i + 12 + 2 * k]
                        if len(raw) == 2 * k:
                            n = int.from_bytes(raw[:k], 'little')
                            _check(n, int.from_bytes(raw[k:k + k // 2], 'little'), int.from_bytes(raw[k + k // 2:], 'little'), 'CryptoAPI 개인키 묶음', i, out)
                    bl, ce, cm, c1, c2 = struct.unpack('<5I', hd)
                    if bl in (1024, 2048, 3072, 4096) and 1 <= ce <= 8 and cm == bl // 8 and c1 == c2 == cm // 2:      # CNG
                        raw = m[i + 24:i + 24 + ce + cm + c1 + c2]
                        if len(raw) == ce + cm + c1 + c2:
                            n = int.from_bytes(raw[ce:ce + cm], 'big')
                            _check(n, int.from_bytes(raw[ce + cm:ce + cm + c1], 'big'), int.from_bytes(raw[ce + cm + c1:], 'big'), 'CNG 개인키 묶음', i, out)
                i = m.find(mark, i + 4)
        step = 64 << 20
        for a in range(0, len(m), step - 4096):
            _der_private(m[a:a + step], a, out)
        i = m.find(b'PRIVATE KEY-----')
        while i >= 0 and len(out) < most:
            z = m.find(b'-----END', i)
            if z < 0:
                break
            try:
                _der_private(base64.b64decode(re.sub(rb'\s', b'', m[i + 16:z])), i, out)
            except ValueError:
                pass
            i = m.find(b'PRIVATE KEY-----', z + 8)
    return out


# ── 타원 곡선 개인키 (감시) ─────────────────────────────
# NIST 곡선 (a = -3) · secp256k1 (a = 0): 이름 → (p, Gx, Gy, 바이트 길이) — 개인키 d 로 d·G 를 계산해 같이 놓인 공개키와 맞춰 봄
NIST = {
    'P-256': (0xffffffff00000001000000000000000000000000ffffffffffffffffffffffff,
              0x6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296,
              0x4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5, 32),
    'P-384': (2 ** 384 - 2 ** 128 - 2 ** 96 + 2 ** 32 - 1,
              0xaa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7,
              0x3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f, 48),
    'P-521': (2 ** 521 - 1,
              0xc6858e06b70404e9cd9e3ecb662395b4429c648139053fb521f828af606b4d3dbaa14b5e77efe75928fe1dc127a2ffa8de3348b3c1856a429bf97e7e31c2e5bd66,
              0x11839296a789a3bc0045c8a5fb42c7d1bd998f54449579b446817afbd17273e662c97ee72995ef42640c550b9013fad0761353c7086a272c24088be94769fd16650, 66),
    'secp256k1': (2 ** 256 - 2 ** 32 - 977,
                  0x79be667ef9dcbbac55a06295ce870b07029bfcdb2dce28d959f2815b16f81798,
                  0x483ada7726a3c4655da4fbfc0e1108a8fd17b448a68554199c47d08ffb10d4b8, 32),
}
A_ZERO = {'secp256k1'}


def _mul(curve, d):
    """d·G (야코비 좌표) → (x, y)"""
    p, gx, gy, _ = NIST[curve]
    a = 0 if curve in A_ZERO else -3

    def dbl(P):
        X, Y, Z = P
        if not Y:
            return (0, 1, 0)
        d2 = Z * Z % p
        m = (3 * X * X + a * d2 * d2) % p
        s = 4 * X * Y * Y % p
        X3 = (m * m - 2 * s) % p
        return (X3, (m * (s - X3) - 8 * pow(Y, 4, p)) % p, 2 * Y * Z % p)

    def add(P, Q):
        if not P[2]:
            return Q
        if not Q[2]:
            return P
        z1, z2 = P[2] * P[2] % p, Q[2] * Q[2] % p
        u1, u2 = P[0] * z2 % p, Q[0] * z1 % p
        s1, s2 = P[1] * z2 * Q[2] % p, Q[1] * z1 * P[2] % p
        if u1 == u2:
            return dbl(P) if s1 == s2 else (0, 1, 0)
        h, r = (u2 - u1) % p, (s2 - s1) % p
        h2 = h * h % p
        h3 = h * h2 % p
        X3 = (r * r - h3 - 2 * u1 * h2) % p
        return (X3, (r * (u1 * h2 - X3) - s1 * h3) % p, h * P[2] * Q[2] % p)

    R, G = (0, 1, 0), (gx, gy, 1)
    for bit in bin(d)[2:]:
        R = dbl(R)
        if bit == '1':
            R = add(R, G)
    if not R[2]:
        return None
    zi = pow(R[2], -1, p)
    return (R[0] * zi * zi % p, R[1] * zi * zi * zi % p)


def _nist_pair(curve, d, x, y):
    return 1 < d and _mul(curve, d) == (x, y)


def ec_in_dump(path, most=8):
    """메모리 덤프에서 방금 만든 타원 곡선 키 쌍 → [{curve, kind, at}]
       X25519 · Ed25519 · secp256k1: 후보마다 공개키를 계산해 같은 메모리에 있는지 (C)
       P-256/384/521 · secp256k1: CNG 묶음 ('ECK2' · 'ECS2' …) · SEC1 DER — d·G = 공개키"""
    from native import eckeyfind
    out, size = [], os.path.getsize(path)
    for pos in range(0, size, 256 << 20):
        r = eckeyfind(path, pos, min(256 << 20, size - pos))
        for x in r['pairs']:
            out.append(dict(curve=x['curve'], kind='개인키 · 공개키가 함께', at=x['at']))
    with open(path, 'rb') as h, mmap.mmap(h.fileno(), 0, access=mmap.ACCESS_READ) as m:
        for tag in (b'ECK', b'ECS'):                    # BCRYPT_ECCKEY_BLOB: 표식 'ECK2' / 'ECS2' (P-256) · 4 (P-384) · 6 (P-521) · 바이트 수 · X · Y · d (빅 엔디언)
            i = m.find(tag)
            while i >= 0 and len(out) < most:
                curve = {b'2': 'P-256', b'4': 'P-384', b'6': 'P-521'}.get(m[i + 3:i + 4])
                if curve:
                    k = NIST[curve][3]
                    if struct.unpack('<I', m[i + 4:i + 8])[0] == k:
                        raw = m[i + 8:i + 8 + 3 * k]
                        if len(raw) == 3 * k:
                            x, y, d = (int.from_bytes(raw[j * k:(j + 1) * k], 'big') for j in range(3))
                            if _nist_pair(curve, d, x, y):
                                out.append(dict(curve=curve, kind='CNG 키 묶음', at=i))
                i = m.find(tag, i + 3)
        for k in sorted({v[3] for v in NIST.values()}):     # SEC1 ECPrivateKey: 02 01 01 04 <k> d … a1 … 03 <len> 00 04 X Y (P-256 과 secp256k1 은 길이가 같아 둘 다 맞춰 봄)
            mark = b'\x02\x01\x01\x04' + bytes([k])
            i = m.find(mark)
            while i >= 0 and len(out) < most:
                d = int.from_bytes(m[i + 5:i + 5 + k], 'big')
                j = m.find(b'\x00\x04', i + 5 + k, i + 5 + k + 40)
                if j > 0:
                    pt = m[j + 2:j + 2 + 2 * k]
                    for curve in (c for c, v in NIST.items() if v[3] == k):
                        if len(pt) == 2 * k and _nist_pair(curve, d, int.from_bytes(pt[:k], 'big'), int.from_bytes(pt[k:], 'big')):
                            out.append(dict(curve=curve, kind='SEC1 DER 개인키', at=i))
                            break
                i = m.find(mark, i + 1)
    return out[:most]
