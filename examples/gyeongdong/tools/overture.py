"""Overture Maps (OpenStreetMap 기여자 · ODbL) 파일에서 필요한 네모 안만 읽기"""
import os, re, io, sys, json, math, heapq, collections, threading, concurrent.futures as cf
import numpy as np, requests, shapely, shapely.ops, pyarrow as pa, pyarrow.compute as pc, pyarrow.parquet as pq
from PIL import Image
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'build'); os.makedirs(OUT, exist_ok=True)
BB = (126.90, 36.88, 127.35, 37.62)                       # 청량리 ~ 공도
B = 'https://overturemaps-us-west-2.s3.amazonaws.com/'
TL = threading.local()

def http(url, **k):
    if not hasattr(TL, 's'): TL.s = requests.Session()
    for t in range(5):
        try:
            r = TL.s.get(url, timeout=60, **k)
            if r.status_code in (200, 206): return r
            err = r.status_code
        except requests.RequestException as e: err = e
    raise IOError(f'{url}: {err}')

class Remote(io.RawIOBase):                               # 파일 전체가 아니라 필요한 바이트만 읽음
    def __init__(s, k, n): s.k, s.n, s.p = k, n, 0
    def seekable(s): return True
    def readable(s): return True
    def tell(s): return s.p
    def seek(s, o, w=0): s.p = o if w == 0 else s.p + o if w == 1 else s.n + o; return s.p
    def read(s, n=-1):
        n = s.n - s.p if n < 0 else min(n, s.n - s.p)
        if n <= 0: return b''
        d = http(B + s.k, headers={'Range': f'bytes={s.p}-{s.p + n - 1}'}).content; s.p += len(d); return d
    def readinto(s, b): d = s.read(len(b)); b[:len(d)] = d; return len(d)

def ls(prefix, delim=''):
    out, tok = [], None
    while True:
        q = {'list-type': 2, 'prefix': prefix}
        if delim: q['delimiter'] = delim
        if tok: q['continuation-token'] = tok
        t = http(B, params=q).text
        out += re.findall(r'<CommonPrefixes><Prefix>([^<]+)', t) if delim else [(a, int(b)) for a, b in re.findall(r'<Key>([^<]+)</Key>.*?<Size>(\d+)</Size>', t)]
        m = re.search(r'<NextContinuationToken>([^<]+)', t)
        if not m: return out
        tok = m[1]

def fetch(rel, typ, cols, keep=None):
    k4 = ('xmin', 'xmax', 'ymin', 'ymax')
    hit = lambda s: s['xmin'] <= BB[2] and s['xmax'] >= BB[0] and s['ymin'] <= BB[3] and s['ymax'] >= BB[1]
    def one(f):
        P = pq.ParquetFile(Remote(*f)); md = P.metadata; res = []
        names = [md.row_group(0).column(i).path_in_schema for i in range(md.num_columns)]
        for i in range(md.num_row_groups):
            st = {k: md.row_group(i).column(names.index('bbox.' + k)).statistics for k in k4}
            if not hit({k: (v.min if 'min' in k else v.max) for k, v in st.items()}): continue
            for r in P.read_row_group(i, columns=cols + ['bbox']).to_pylist():
                if hit(r['bbox']) and (keep is None or keep(r)): res.append(r)
        return res
    with cf.ThreadPoolExecutor(24) as ex: rows = [r for x in ex.map(one, ls(f'{rel}{typ}/')) for r in x]
    print(typ, len(rows)); return rows
