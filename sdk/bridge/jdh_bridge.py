# jdh_bridge.py — JawBreaker 게임과 주고받는 Python 백엔드 도우미 (설치할 것 없음 · Python 3.8+)
#
#   게임 쪽:  zer.connect("p", "ws://127.0.0.1:7000");   (웹 · EXE)
#             zer.spawn("p", "python", ["back.py", "--stdio"]);   (EXE 만 · 표준 입출력)
#
#   back.py:
#     import sys, jdh_bridge as jdh
#     b = jdh.stdio() if '--stdio' in sys.argv else jdh.serve(port=7000)
#     b.expose('score', lambda a, c: a * c)          # 게임의 zer.ask 에 답함
#     b.on('hit', lambda v, peer: b.send('boom', v[0] + v[1], peer))   # 게임의 zer.emit 을 받음
#     b.run()                                         # 끝날 때까지 (표준 입출력이면 게임이 끝날 때 같이 끝남)
#
#   규약은 jdh_bridge.js 와 같음 (JSON 한 줄 = 메시지 하나 · call / ret / err / ev)
import base64, hashlib, json, socket, struct, sys, threading


class Bridge:
    def __init__(self):
        self.fns, self.evs, self.peers, self._lock, self.routes = {}, {}, set(), threading.Lock(), {}

    def expose(self, name, fn): self.fns[name] = fn; return self
    # HTTP: b.http('/api/score', lambda req: 값) — req = {'method', 'path', 'query', 'body', 'headers'} · str 은 text · 그 밖은 JSON · '*' = 나머지 모두 (serve 에서만)
    def http(self, path, fn): self.routes[path] = fn; return self
    def on(self, name, fn): self.evs[name] = fn; return self

    def send(self, name, v=0, peer=None):
        m = json.dumps({'t': 'ev', 'name': name, 'v': v}, ensure_ascii=False)
        for p in ([peer] if peer else list(self.peers)): p.write(m)
        return self

    def _msg(self, peer, line):
        try: m = json.loads(line)
        except ValueError: return
        if not isinstance(m, dict): return
        if m.get('t') == 'call':
            f = self.fns.get(m.get('fn'))
            if not f: peer.write(json.dumps({'t': 'err', 'id': m.get('id'), 'msg': "'%s' 함수가 없습니다" % m.get('fn')}, ensure_ascii=False)); return
            try:
                v = f(*(m.get('args') or []))
                peer.write(json.dumps({'t': 'ret', 'id': m.get('id'), 'v': 0 if v is None else v}, ensure_ascii=False))
            except Exception as e:
                peer.write(json.dumps({'t': 'err', 'id': m.get('id'), 'msg': str(e)}, ensure_ascii=False))
        elif m.get('t') == 'ev':
            f = self.evs.get(m.get('name'))
            if f: f(m.get('v'), peer)
            elif self.evs.get('*'): self.evs['*'](m.get('v'), peer, m.get('name'))   # '*' = 모든 알림 (세 번째 = 알림 이름)


class _StdioPeer:
    def __init__(self, lock): self.lock = lock
    def write(self, s):
        with self.lock: sys.stdout.write(s + '\n'); sys.stdout.flush()


def stdio():
    b = Bridge(); peer = _StdioPeer(b._lock); b.peers.add(peer)
    def run():
        for line in sys.stdin:   # 게임이 끝나면 (입력이 닫히면) 같이 끝남
            line = line.strip()
            if line: b._msg(peer, line)
    b.run = run
    return b


class _WsPeer:
    def __init__(self, sock): self.sock, self.lock = sock, threading.Lock()
    def write(self, s):
        p = s.encode('utf-8'); n = len(p)
        h = bytes([0x81, n]) if n < 126 else bytes([0x81, 126]) + struct.pack('>H', n) if n < 65536 else bytes([0x81, 127]) + struct.pack('>Q', n)
        try:
            with self.lock: self.sock.sendall(h + p)
        except OSError: pass


def _http(sock, head, buf, b):
    """WebSocket 이 아닌 요청 = HTTP → b.http 로 정한 함수 (글자는 text · 그 밖은 JSON · 누구나 읽게 CORS *)"""
    import urllib.parse
    try:
        lines = head.decode('utf-8', 'replace').split('\r\n'); method, target = lines[0].split(' ')[:2]
        hdr = {l.split(':', 1)[0].strip().lower(): l.split(':', 1)[1].strip() for l in lines[1:] if ':' in l}
        n = int(hdr.get('content-length', '0') or 0)
        while len(buf) < n:
            d = sock.recv(65536)
            if not d: break
            buf += d
        u = urllib.parse.urlsplit(target); cors = 'Access-Control-Allow-Origin: *\r\n'
        if method == 'OPTIONS':
            sock.sendall(('HTTP/1.1 204 No Content\r\n' + cors + 'Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS\r\nAccess-Control-Allow-Headers: *\r\nContent-Length: 0\r\nConnection: close\r\n\r\n').encode()); return
        f = b.routes.get(u.path) or b.routes.get('*')
        if not f: st, ct, out = 404, 'text/plain', b'not found'
        else:
            try:
                v = f({'method': method, 'path': u.path, 'query': dict(urllib.parse.parse_qsl(u.query)), 'body': buf[:n].decode('utf-8', 'replace'), 'headers': hdr})
                st, ct, out = 200, ('text/plain' if isinstance(v, str) else 'application/json'), (v if isinstance(v, str) else json.dumps(v, ensure_ascii=False)).encode('utf-8')
            except Exception as e: st, ct, out = 500, 'text/plain', str(e).encode('utf-8')
        sock.sendall(('HTTP/1.1 %d %s\r\nContent-Type: %s; charset=utf-8\r\n%sContent-Length: %d\r\nConnection: close\r\n\r\n' % (st, {200: 'OK', 404: 'Not Found', 500: 'Internal Server Error'}[st], ct, cors, len(out))).encode() + out)
    except (OSError, ValueError, IndexError): pass
    finally: sock.close()


def show_urls(port):
    """서버 주소를 찍음 — 이 PC (127.0.0.1) 와 같은 네트워크의 다른 기기 (휴대폰 등) 가 쓸 주소"""
    ip = None
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.connect(('8.8.8.8', 80)); ip = s.getsockname()[0]; s.close()   # 보내지는 않음
    except OSError: pass
    print('⇄ 서버 열림 — 이 PC: ws://127.0.0.1:%d' % port + (' · 같은 네트워크 (휴대폰 등): ws://%s:%d' % (ip, port) if ip else ''), flush=True)
    print('  게임에서: zer.connect("srv", "위 주소");   (처음이면 Windows 방화벽이 물을 수 있음 — 허용)', flush=True)


def serve(port=7000, host='127.0.0.1'):   # host='0.0.0.0' = 다른 PC · 휴대폰도 받음
    b = Bridge(); srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); srv.bind((host, port)); srv.listen(16)

    def client(sock):
        buf = b''
        while b'\r\n\r\n' not in buf:
            d = sock.recv(4096)
            if not d: sock.close(); return
            buf += d
        head, buf = buf.split(b'\r\n\r\n', 1)
        key = [l.split(b':', 1)[1].strip() for l in head.split(b'\r\n') if l.lower().startswith(b'sec-websocket-key:')]
        if not key: _http(sock, head, buf, b); return
        acc = base64.b64encode(hashlib.sha1(key[0] + b'258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest())
        sock.sendall(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ' + acc + b'\r\n\r\n')
        peer = _WsPeer(sock); b.peers.add(peer); frag = b''
        try:
            while True:
                while len(buf) < 2:
                    d = sock.recv(65536)
                    if not d: return
                    buf += d
                fin, op, masked, n, o = buf[0] & 0x80, buf[0] & 15, buf[1] & 0x80, buf[1] & 127, 2
                if n == 126: need = 4
                elif n == 127: need = 10
                else: need = 2
                while len(buf) < need + 4:
                    d = sock.recv(65536)
                    if not d: return
                    buf += d
                if n == 126: n = struct.unpack('>H', buf[2:4])[0]; o = 4
                elif n == 127: n = struct.unpack('>Q', buf[2:10])[0]; o = 10
                mask = buf[o:o + 4] if masked else None; o += 4 if masked else 0
                while len(buf) < o + n:
                    d = sock.recv(65536)
                    if not d: return
                    buf += d
                p = bytearray(buf[o:o + n]); buf = buf[o + n:]
                if mask:
                    for i in range(n): p[i] ^= mask[i & 3]
                if op == 8: return
                if op == 9: sock.sendall(bytes([0x8A, len(p)]) + p); continue
                frag += bytes(p)
                if fin: s, frag = frag.decode('utf-8', 'replace'), b''; b._msg(peer, s)
        finally:
            b.peers.discard(peer); sock.close()

    def run():
        while True:
            s, _ = srv.accept(); threading.Thread(target=client, args=(s,), daemon=True).start()
    b.run = run
    return b
