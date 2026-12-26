"""알려진 랜섬웨어의 겉모습 — 이름 · 확장자는 바뀌거나 흉내 낼 수 있으므로 '실마리' 로만 씀
맞는 공식 복호화 도구는 늘 아래 두 곳에서 다시 확인할 것 (도구가 새로 나오거나 판이 달라짐)"""
import re

# 아래 Linux.Encoder 의 확장자 (.encrypted) 는 너무 흔해서 노트가 있을 때만 말함
SITES = ['No More Ransom — https://www.nomoreransom.org (Crypto Sheriff: 파일 · 노트를 올려 확인)', 'KISA 보호나라 — https://www.boho.or.kr · 상담 · 신고 118']

# (이름, 덧붙은 확장자, 노트 파일 이름, 파일 안 표식, 알려진 것)
FAMILIES = [
    ('STOP / Djvu', r'\.(djvu|djvus|djvut|promos?|puma|stop)$', r'^_readme\.txt$', b'', 'Salsa20 — 오프라인 키로 암호화된 것은 Emsisoft 도구로 풀릴 수 있음 (온라인 키는 안 됨)'),
    ('WannaCry', r'\.wn?cry$', r'^@please_read_me@\.txt$', b'WANACRY!', 'AES-128 + RSA-2048 — 파일 맨 앞에 WANACRY! 표식 · 재부팅 전에 떠 둔 메모리와 00000000.pky 가 있으면 RSA 소수를 찾아 볼 수 있음 (XP · 7)'),
    ('Rhysida', r'\.rhysida$', r'^criticalbreachdetected\.pdf$', b'', '실행 시각으로 난수를 만든 약점 — KISA · 국민대 복구 도구 (Windows 판만)'),
    ('Hive', r'\.(hive|key\.[a-z0-9]+)$', r'^how_to_decrypt\.txt$', b'', 'KISA 통합 복구 도구 (v1 ~ v4)'),
    ('Akira', r'\.(akira|powerranges)$', r'^(akira_readme|powerranges)\.txt$', b'', 'Avast 복호화 도구 (2023 년 중반의 처음 Windows 판 · 그 뒤 판은 안 될 수 있음)'),
    ('Babuk', r'\.(babuk|babyk|doydo)$', r'^how to restore your files\.txt$', b'', 'Avast 복호화 도구 (유출된 키로 암호화된 것만)'),
    ('Mallox', r'\.(mallox|malox|fargo|bitenc|xollam)$', r'^(how to (recover|back files?).*|file recovery|recovery files)\.(txt|html)$', b'', 'Avast 복호화 도구 (2024 년 3 월쯤 고쳐지기 전 판)'),
    ('LockBit', r'\.(lockbit|abcd)$', r'^restore-my-files\.txt$', b'', '일부만 — No More Ransom 의 확인 도구로 볼 것'),
    ('Linux.Encoder', r'(?!)', r'^readme_for_decrypt\.txt$', b'', 'rand() 를 시각으로 씨 뿌림 — Bitdefender 도구 · 이 프로그램의 「시각 씨앗」 찾기도 같은 약점을 봄'),
]
_NOTE_WORDS = [r'your files (are|have been|were) encrypted', r'decrypt', r'bitcoin|monero|\bbtc\b|\bxmr\b', r'\.onion', r'tor browser', r'private key', r'복호화', r'비트코인', r'암호화 ?(되|했)', r'ransom', r'do not (rename|modify|try)']


def note_family(name):
    return next((f[0] for f in FAMILIES if re.search(f[2], name.lower())), '')


def is_note(name, text):
    """랜섬 노트인지 — 이름이 알려진 것이거나 낱말이 셋 넘게"""
    low = text.lower()
    hits = sum(bool(re.search(w, low)) for w in _NOTE_WORDS)
    return hits >= 3 or (hits >= 1 and bool(note_family(name)))


def match(names, notes, heads):
    """→ [(이름, 까닭, 알려진 것)…]"""
    out = []
    for fam, ext, note, mark, info in FAMILIES:
        why = []
        n = sum(bool(re.search(ext, x.lower())) for x in names)
        if n:
            why.append('확장자 %d 개' % n)
        if any(re.search(note, x.lower()) for x in notes):
            why.append('노트 이름')
        if mark and any(mark in h for h in heads):
            why.append('파일 표식')
        if why:
            out.append((fam, ' · '.join(why), info))
    return out
