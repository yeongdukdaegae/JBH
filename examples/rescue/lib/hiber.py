"""절전 파일 (hiberfil.sys) → 키 찾기용 날 메모리

풀린 페이지를 나온 차례대로 이어 붙임 — 원래 물리 주소 차례가 아니므로 Volatility 같은 도구로 분석할 수는 없고,
AES 키 · RSA 소수처럼 한 페이지 안에 든 것을 찾는 데만 씀. 형식 설명은 core.c 의 rc_hib_unpack.
"""
import os

import native

CHUNK = 64 << 20
SIGS = (b'hibr', b'HIBR', b'wake', b'WAKE', b'RSTR', b'rstr')


def looks(path):
    """절전 파일인지 — 머리 표식 · 이름 · XP 블록 표식 (Win8 이후는 깨어난 뒤 머리가 0 으로 지워짐)"""
    with open(path, 'rb') as h:
        head = h.read(1 << 16)
    return head[:4] in SIGS or os.path.basename(path).lower() == 'hiberfil.sys' or b'\x81\x81xpress' in head


def unpack(path, out):
    """생성기: path 를 풀어 out 에 씀 → (진행 0 ~ 1, 셈 {xp, sets, huff, raw, bytes})"""
    size, pos = os.path.getsize(path), 0
    st = dict(xp=0, sets=0, huff=0, raw=0, bytes=0)
    with open(out, 'xb'):
        pass
    while pos < size:
        r = native.hib_unpack(path, out, pos, min(CHUNK, size - pos))
        for k in st:
            st[k] += r[k]
        pos = max(int(r['next']), pos + 1)
        yield min(1.0, pos / size), st
    if not size:
        yield 1.0, st


def describe(st):
    return 'XP ~ 7 블록 %d · 압축 묶음 %d · 머리 없이 찾은 Huffman 덩이 %d (그중 압축 안 한 것 %d) → 메모리 %.1f MB' % (
        st['xp'], st['sets'], st['huff'], st['raw'], st['bytes'] / 1048576)
