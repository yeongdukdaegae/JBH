#!/usr/bin/env python3
"""examples/rescue 눈가림 시험 — 유명한 랜섬웨어의 '공개 분석에 적힌 암호화 꼴' 을 지어낸 표본에 입혀, 힌트 없이 풀리는지 채점
  pip install pycryptodome pillow python-docx openpyxl pypdf      ·      python3 tests/rescue_blind.py [남길 폴더]

· 악성코드가 아니라 암호화 꼴만 흉내 냄: 이 파일이 만든 표본에만 · 임시 폴더에만 · 암호는 pycryptodome (Rescue 의 C 와 다른 구현)
· 푸는 쪽 (rescue.py recover) 은 따로 도는 프로그램이고 잠긴 폴더 경로 하나만 받음 — 원본 · 열쇠 · 방식 · 이름 힌트 없음
  원본은 디스크에 쓰지 않고 채점하는 이 프로세스의 메모리에만 둠 · 폴더 이름과 확장자는 무작위 · 열쇠와 시각도 매번 새로
· 진짜 랜섬웨어 표본으로 시험한 것이 아님. 공개 자료에 없는 세부 (머리 · 꼬리의 차례 등) 는 무작위로 섞음"""
import ctypes
import hashlib
import json
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import time

import rescue_test as T
from Crypto.Cipher import AES, ChaCha20, Salsa20
from Crypto.Util import Counter
from Crypto.Util.Padding import pad

S = random.SystemRandom()
rb = os.urandom


def msvc(seed):
    while True:
        seed = (seed * 214013 + 2531011) & 0xffffffff
        yield seed >> 16 & 0x7fff


def glibc(seed):
    libc = ctypes.CDLL('libc.so.6')
    libc.srand(seed)
    while True:
        yield libc.rand()


def take(g, n):
    return bytes(next(g) & 255 for _ in range(n))


# 잠그는 꼴마다: files {이름: 원본} → {이름: (암호문, 파일 시각)}
def linux_encoder(files, t):
    """2015 · 파일마다 시각으로 씨 뿌린 rand() → AES-128-CBC 열쇠와 IV · 앞에 [권한 · RSA 로 잠근 열쇠 · IV] 를 붙임"""
    out, order = {}, S.random() < 0.5
    for n, b in files.items():
        t += S.randrange(1, 9)
        r = take(glibc(t), 32)
        key, iv = (r[:16], r[16:]) if order else (r[16:], r[:16])
        head = struct.pack('<I', 0o100644) + rb(256) + iv
        out[n] = head + AES.new(key, AES.MODE_CBC, iv).encrypt(pad(b, 16)), t + S.randrange(0, 3)
    return out


def rhysida(files, t):
    """2023 · 켤 때 한 번 srand(시각) → 스레드마다 rand 40 바이트로 ChaCha20 난수기 → 파일마다 80 바이트 중 48 = AES-256-CTR 열쇠 + IV · RSA-4096 으로 잠가 끝에"""
    g, n = msvc(t), S.choice([4, 6, 8, 12, 16])
    th = [take(g, 40) for _ in range(n)]
    prng, now, out = [ChaCha20.new(key=x[:32], nonce=x[32:]) for x in th], [t + S.randrange(1, 40) for _ in th], {}
    little = S.random() < 0.5                      # 세는 수의 방향은 공개 자료에서 확인하지 못함 → 무작위
    for name, b in files.items():
        i = S.randrange(n)
        r = prng[i].encrypt(bytes(80))
        now[i] += S.randrange(0, 4)
        ctr = Counter.new(128, initial_value=int.from_bytes(r[32:48], 'little' if little else 'big'), little_endian=little)
        out[name] = AES.new(r[:32], AES.MODE_CTR, counter=ctr).encrypt(b) + rb(1024), now[i]
    return out


def black_basta(files, t):
    """2022.11 ~ 2023.12 · 1 GB 까지: 64 바이트 잠그고 128 건너뜀 · 흐름을 넘기지 않아 늘 같은 64 바이트와 XOR"""
    out, foot = {}, S.randrange(500, 600)
    for n, b in files.items():
        k, b = ChaCha20.new(key=rb(32), nonce=rb(24)).encrypt(bytes(64)), bytearray(b)
        for i in range(0, len(b), 192):
            b[i:i + 64] = T.engine.xor(bytes(b[i:i + 64]), k)
        out[n] = bytes(b) + rb(foot), t + S.randrange(600)
    return out


def donex(files, t):
    """2024 · 모든 파일이 같은 Salsa20 열쇠 · 논스 → 같은 흐름"""
    k, v = rb(32), rb(8)
    return {n: (Salsa20.new(key=k, nonce=v).encrypt(b) + rb(512), t + S.randrange(600)) for n, b in files.items()}


VICTIM = {}


def wannacry(files, t):
    """2017 · 파일마다 무작위 AES-128-CBC 열쇠 · 피해 컴퓨터마다 만든 RSA-2048 으로 잠금 (CryptoAPI 는 바이트를 거꾸로 적음) — 파일만으로는 풀 수 없음"""
    from Crypto.Cipher import PKCS1_v1_5
    from Crypto.PublicKey import RSA
    vk = VICTIM['key'] = RSA.generate(2048)
    out = {}
    for n, b in files.items():
        k = rb(16)
        c = PKCS1_v1_5.new(vk.publickey()).encrypt(k)[::-1]
        out[n] = b'WANACRY!' + struct.pack('<I', 256) + c + struct.pack('<IQ', 4, len(b)) + AES.new(k, AES.MODE_CBC, bytes(16)).encrypt(pad(b, 16)), t + S.randrange(600)
    return out


def head4k(files, t):
    """앞 4 KB 만 잠그는 빠른 꼴 · 파일마다 무작위 열쇠 — 전부는 못 풀지만 뒤는 남음"""
    return {n: (AES.new(rb(32), AES.MODE_CBC, rb(16)).encrypt(b[:4096]) + b[4096:] + rb(528), t + S.randrange(600)) for n, b in files.items()}


KINDS = [('Linux.Encoder.1', linux_encoder), ('Rhysida', rhysida), ('Black Basta', black_basta), ('DoNex', donex), ('WannaCry', wannacry), ('앞 4 KB 만', head4k)]


def grade(out, title, files, ext):
    """→ 틀리게 '복구됨' 이라고 한 수"""
    with open(os.path.join(out, 'report.json'), encoding='utf-8') as h:
        rep = json.load(h)
    ok, false, part, left, hows = [], [], [], [], set()
    for f in rep['files']:
        n = f['rel'][:-len(ext)]
        if f['result'] in ('ok', 'weak'):
            with open(os.path.join(out, f['out'][0]), 'rb') as h:
                (ok if h.read() == files[n] else false).append(n)
            hows.add(f['how'])
        else:
            (part if f['result'] == 'part' else left).append(n)
    print('\n%s\n   원본과 똑같이 풀림 %d / %d · 일부 건짐 %d · 못 함 %d%s · 틀리게 풀었다고 한 것 %d %s' % (title, len(ok), len(files), len(part), len(left), ' (%s)' % ', '.join(left) if 0 < len(left) < len(files) else '', len(false), ', '.join(false)))
    for x in sorted(hows)[:2]:
        print('   방법: ' + x)
    for x in rep['patterns'][1:]:
        if x.startswith(('★', '실마리', '크기가', '같은')):
            print('   양상: ' + x[:150])
    return len(false)


def main():
    keep = sys.argv[1] if len(sys.argv) > 1 else ''
    top = os.path.abspath(keep) if keep else tempfile.mkdtemp(prefix='blind-')
    os.makedirs(top, exist_ok=bool(not keep))
    kinds = S.sample(KINDS, len(KINDS))
    sealed, bad = {}, 0
    print('① 잠그기 — 봉인한 값 (원본들의 SHA-256) 을 먼저 공개하고, 원본과 열쇠는 메모리에만 둠')
    for i, (kind, fn) in enumerate(kinds):
        T.R = random.Random(rb(32))
        files, d = T.samples(), os.path.join(top, '잠긴_%s' % 'ABCDEFGH'[i])
        ext = '.' + ''.join(S.choice('abcdefghijkmnpqrstuvwxyz0123456789') for _ in range(7))
        for n, (b, t) in fn(files, int(time.time()) - S.randrange(3 * 86400, 300 * 86400)).items():
            p = os.path.join(d, n + ext)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, 'xb') as h:
                h.write(b)
            os.utime(p, (t, t))
        sealed[d] = kind, files, ext
        print('   %s  파일 %d 개  봉인 %s' % (os.path.basename(d), len(files), hashlib.sha256(b''.join(hashlib.sha256(files[n]).digest() for n in sorted(files))).hexdigest()[:32]))
    print('② 풀기 — rescue.py recover <잠긴 폴더> --out <새 폴더>   (다른 인자 없음)')
    jobs = {}
    for d in sealed:
        cmd = [sys.executable, os.path.join(T.APP, 'rescue.py'), 'recover', d, '--out', d.replace('잠긴_', '푼_')]
        jobs[d] = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=dict(os.environ, LANG='C.UTF-8')), time.time()
    for d, (p, t) in jobs.items():
        log = p.communicate(timeout=1800)[0]
        with open(d + '.log', 'w', encoding='utf-8') as h:
            h.write(log)
        if p.returncode:
            print(log[-1500:])
            return 1
    print('③ 봉인을 열어 채점 — 원본과 바이트마다 견줌')
    for d, (kind, files, ext) in sorted(sealed.items()):
        bad += grade(d.replace('잠긴_', '푼_'), '%s = %s' % (os.path.basename(d), kind), files, ext)
    d, (_, files, ext) = next(x for x in sealed.items() if x[1][0] == 'DoNex')
    big = max(files, key=lambda n: len(files[n]))
    good, out = os.path.join(top, '원본하나'), os.path.join(top, '푼_DoNex_원본하나')
    os.makedirs(good)
    with open(os.path.join(good, os.path.basename(big)), 'xb') as h:
        h.write(files[big])
    print('\n④ 덤 (여기서만 힌트를 줌) — DoNex 폴더에 온전한 원본 하나 (%s) 를 주고 다시' % big)
    subprocess.run([sys.executable, os.path.join(T.APP, 'rescue.py'), 'recover', d, '--out', out, '--originals', good], stdout=subprocess.DEVNULL, check=True, env=dict(os.environ, LANG='C.UTF-8'))
    bad += grade(out, 'DoNex + 원본 하나', files, ext)

    vk = VICTIM['key']                                       # 재부팅 전에 떠 둔 메모리 (흉내) — 난수 · 빈 쪽 속 어딘가에 지우지 않은 소수 하나
    d, (_, files, ext) = next(x for x in sealed.items() if x[1][0] == 'WannaCry')
    mem = bytearray(rb(24 << 20))
    for i in range(0, len(mem), 3 << 20):
        mem[i:i + (1 << 20)] = bytes(1 << 20)
    at = 8 * S.randrange(len(mem) // 8 - 32)
    mem[at:at + 128] = (vk.p if S.random() < .5 else vk.q).to_bytes(128, 'little')
    dump, pky, out = os.path.join(top, 'mem.raw'), os.path.join(top, '00000000.pky'), os.path.join(top, '푼_WannaCry_덤프')
    with open(dump, 'xb') as h:
        h.write(mem)
    with open(pky, 'xb') as h:
        h.write(b'\x06\x02\x00\x00\x00\xa4\x00\x00RSA1' + struct.pack('<II', 2048, vk.e) + vk.n.to_bytes(256, 'little'))
    print('\n⑤ 덤 (여기서만 힌트를 줌) — WannaCry 폴더에 재부팅 전 메모리 덤프 (24 MB · 흉내) 와 00000000.pky 를 주고 다시')
    subprocess.run([sys.executable, os.path.join(T.APP, 'rescue.py'), 'recover', d, '--out', out, '--memdump', dump, '--pubkey', pky], stdout=subprocess.DEVNULL, check=True, env=dict(os.environ, LANG='C.UTF-8'))
    bad += grade(out, 'WannaCry + 메모리 덤프', files, ext)
    with open(os.path.join(out, 'report.json'), encoding='utf-8') as h:
        for x in json.load(h)['memory']:
            print('   메모리: ' + x[:140])
    if not keep:
        shutil.rmtree(top)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
