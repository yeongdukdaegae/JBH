"""시험용 MS-XCA 압축기 — 평범한 LZ77 · LZ77+Huffman (절전 파일 표본을 만들려고 · 빠르지 않음)

풀기는 examples/rescue/lib/core.c 가 함. 이 파일은 그 시험에만 씀.
"""
import heapq
import struct


def _matches(data, min_len=3, max_off=8191, max_len=1 << 16):
    """탐욕 LZ77 → [('lit', 바이트) | ('match', 거리, 길이)]"""
    out, i, n, last = [], 0, len(data), {}
    while i < n:
        best = (0, 0)
        if i + min_len <= n:
            for j in reversed(last.get(data[i:i + 3], [])[-16:]):
                off = i - j
                if off > max_off:
                    break
                k = 0
                while i + k < n and k < max_len and data[j + k] == data[i + k]:
                    k += 1
                if k > best[1]:
                    best = (off, k)
        if best[1] >= min_len:
            out.append(('match', best[0], best[1]))
            step = best[1]
        else:
            out.append(('lit', data[i]))
            step = 1
        for p in range(i, min(i + step, n - 2)):
            last.setdefault(data[p:p + 3], []).append(p)
        i += step
    return out


def lz77(data):
    """평범한 LZ77 (flags 32 비트 · 길이 반 바이트 나눠 씀)"""
    out, flags, nflag, fpos, half = bytearray(4), 0, 0, 0, None

    def flag(bit):
        nonlocal flags, nflag, fpos
        if nflag == 32:
            struct.pack_into('<I', out, fpos, flags)
            fpos = len(out)
            out.extend(b'\0\0\0\0')
            flags, nflag = 0, 0
        flags = flags << 1 | bit
        nflag += 1
    for t in _matches(data, max_off=8192):
        if t[0] == 'lit':
            flag(0)
            out.append(t[1])
            continue
        _, off, ln = t
        flag(1)
        L = ln - 3
        out.extend(struct.pack('<H', (off - 1) << 3 | min(L, 7)))
        if L >= 7:
            L -= 7
            nib = min(L, 15)
            if half is None:
                half = len(out)
                out.append(nib)
            else:
                out[half] |= nib << 4
                half = None
            if L >= 15:
                L -= 15
                if L < 255:
                    out.append(L)
                else:
                    out.append(255)
                    total = ln - 3
                    out.extend(struct.pack('<H', total) if total < 65536 else b'\0\0' + struct.pack('<I', total))
    while nflag < 32:                      # 남은 자리는 1 (끝에서 일치 → 멈춤)
        flags, nflag = flags << 1 | 1, nflag + 1
    struct.pack_into('<I', out, fpos, flags)
    return bytes(out)


def _lengths(freq, limit=15):
    """주파수 → 부호 길이 (limit 비트까지)"""
    while True:
        heap = [(f, i, (i,)) for i, f in enumerate(freq) if f]
        if len(heap) == 1:
            heap.append((1, 511 if heap[0][1] != 511 else 510, (511 if heap[0][1] != 511 else 510,)))
        heapq.heapify(heap)
        depth = [0] * 512
        k = 1000
        while len(heap) > 1:
            a, b = heapq.heappop(heap), heapq.heappop(heap)
            for s in a[2] + b[2]:
                depth[s] += 1
            heapq.heappush(heap, (a[0] + b[0], k, a[2] + b[2]))
            k += 1
        if max(depth) <= limit:
            return depth
        freq = [(f + 1) // 2 if f else 0 for f in freq]


def huffman(data):
    """LZ77+Huffman — 65536 바이트마다 256 바이트 표 + 비트 (16 비트 낱말 · 큰 비트 먼저 · 낱말 자리는 둘 앞서 잡음)"""
    out = bytearray()
    for c0 in range(0, len(data), 65536):
        chunk = data[c0:c0 + 65536]
        toks = _matches(chunk, max_off=65535)
        freq = [0] * 512
        syms = []
        for t in toks:
            if t[0] == 'lit':
                s = t[1]
            else:
                ob = t[1].bit_length() - 1
                s = 256 + min(t[2] - 3, 15) + 16 * ob
            syms.append(s)
            freq[s] += 1
        if c0 + 65536 >= len(data):
            freq[256] += 1                 # 끝 표시
        ln = _lengths(freq)
        code, codes = 0, {}
        for L in range(1, 16):
            for s in range(512):
                if ln[s] == L:
                    codes[s] = (code, L)
                    code += 1
            code <<= 1
        table = bytes(ln[2 * i] | ln[2 * i + 1] << 4 for i in range(256))
        base = len(out)
        out += table + b'\0\0\0\0'
        slots, acc, nacc, written = [base + 256, base + 258], 0, 0, 0

        def bits(v, n):
            nonlocal acc, nacc, written
            for k in range(n - 1, -1, -1):
                if nacc == 0 and written >= 1:          # 다음 낱말의 첫 비트 → 그 다음 낱말 자리를 지금 잡음
                    slots.append(len(out))
                    out.extend(b'\0\0')
                acc = acc << 1 | (v >> k & 1)
                nacc += 1
                if nacc == 16:
                    struct.pack_into('<H', out, slots.pop(0), acc)
                    acc, nacc, written = 0, 0, written + 1
        for t, s in zip(toks, syms):
            bits(*codes[s])
            if t[0] == 'match':
                L = t[2] - 3
                if L >= 15:
                    out.append(L - 15) if L - 15 < 255 else out.extend(b'\xff' + struct.pack('<H', L))
                ob = t[1].bit_length() - 1
                bits(t[1] - (1 << ob), ob)
        if c0 + 65536 >= len(data):
            bits(*codes[256])
        if nacc:
            struct.pack_into('<H', out, slots.pop(0), acc << (16 - nacc))
    return bytes(out)
