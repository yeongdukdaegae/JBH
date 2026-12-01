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
import base64, hashlib, json, os, socket, struct, sys, threading, time


class Bridge:
    def __init__(self):
        self.fns, self.evs, self.peers, self._lock, self.routes = {}, {}, set(), threading.Lock(), {}
        self.on_close = None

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
        if m.get('t') == 'ping':   # 게임의 zer.ping (받은 시각을 그대로)
            v = m.get('v'); peer.write(json.dumps({'t': 'pong', 'v': v if isinstance(v, (int, float)) and not isinstance(v, bool) else 0}, separators=(',', ':'))); return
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
        if n > b.settings['maxPacket']:   # 패킷 최대 (serverSettings.json maxPacket)
            sock.sendall(b'HTTP/1.1 413 Payload Too Large\r\nContent-Length: 0\r\nConnection: close\r\n\r\n'); return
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
    """서버 주소를 찍음 — 이 PC (127.0.0.1) 와 같은 네트워크의 다른 기기 (휴대폰 등) 가 쓸 주소 (show_urls(b) 도 됨)"""
    if isinstance(port, Bridge): port = port.port
    ip = None
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.connect(('8.8.8.8', 80)); ip = s.getsockname()[0]; s.close()   # 보내지는 않음
    except OSError: pass
    print('⇄ 서버 열림 — 이 PC: ws://127.0.0.1:%d' % port + (' · 같은 네트워크 (휴대폰 등): ws://%s:%d' % (ip, port) if ip else ''), flush=True)
    print('  게임에서: zer.connect("srv", "위 주소");   (처음이면 Windows 방화벽이 물을 수 있음 — 허용)', flush=True)


_KEYS = ('port', 'host', 'maxPacket', 'perSec', 'maxClients', 'pfx', 'password', 'upnp')


def settings(path=None):
    """서버 설정 serverSettings.json (지금 폴더 · server.bat 이 서버 폴더로 옮겨 둠) — 없으면 None · 틀리면 오류
    {"port": 7000, "host": "0.0.0.0", "maxPacket": 1048576, "perSec": 20, "maxClients": 100, "pfx": "", "password": "", "upnp": false}
    upnp = true: PortBreaker — 켤 때 공유기에 포트를 엶 (jdh port open … --hold 를 같이 띄움 · 이 서버가 끝나면 그쪽이 닫음 · JDH 가 깔린 PC 에서)"""
    path = path or os.path.join(os.getcwd(), 'serverSettings.json')
    try:
        with open(path, encoding='utf-8-sig') as f: t = f.read()
    except FileNotFoundError: return None
    try: S = json.loads(t)
    except ValueError as e: raise ValueError('serverSettings.json 을 읽지 못했습니다 — { "port": 7000 } 꼴의 JSON 이어야 합니다 (%s)' % e)
    if not isinstance(S, dict): raise ValueError('serverSettings.json 은 { } 꼴이어야 합니다')
    for k in S:
        if k not in _KEYS: raise ValueError("serverSettings.json 에 모르는 항목 '%s' 이(가) 있습니다 (%s)" % (k, ' · '.join(_KEYS)))
    for k in ('maxPacket', 'perSec', 'maxClients'):
        if k in S and not (isinstance(S[k], (int, float)) and S[k] >= 0): raise ValueError('serverSettings.json 의 %s 는 0 이상의 수입니다 (0 = 기본 · 제한 없음)' % k)
    if 'upnp' in S and not isinstance(S['upnp'], bool): raise ValueError('serverSettings.json 의 upnp 는 true 또는 false 입니다')
    if 'port' in S and not (isinstance(S['port'], int) and 1 <= S['port'] <= 65535): raise ValueError('serverSettings.json 의 port 는 1 ~ 65535 입니다')
    return S


def _port_breaker(port, host):
    """PortBreaker: jdh port open <포트> --hold 를 자식으로 — 표준 입력 파이프가 닫히면 (이 서버가 끝나면) 공유기의 포트를 닫고 끝남"""
    import re, subprocess
    if host in ('127.0.0.1', 'localhost'):
        print('⚠ PortBreaker — serverSettings.json 의 host 가 이 PC 만 (127.0.0.1) 이라 공유기 포트를 열지 않습니다', flush=True); return None
    name = 'server'
    try:
        with open(os.path.join(os.getcwd(), 'project.jbs'), encoding='utf-8-sig') as f: m = re.search(r'^\s*name\s*=\s*(.+?)\s*$', f.read(), re.M)
        if m: name = re.sub(r'["<>&\']', '_', m.group(1))
    except OSError: pass
    try: return subprocess.Popen([os.environ.get('JDH_EXE') or 'jdh', 'port', 'open', str(port), '--hold', '--desc', 'JawBreaker:' + name], stdin=subprocess.PIPE)
    except OSError:
        print('⚠ PortBreaker — jdh 를 찾지 못해 공유기 포트를 열지 않았습니다 (JDH 가 깔린 PC 에서 · 또는 jdh port open %d 를 따로 실행)' % port, flush=True); return None


def serve(port=None, host=None, maxPacket=None, perSec=None, maxClients=None, use_settings=True):
    """WebSocket + HTTP 서버 — serverSettings.json 이 있으면 그대로 (인자가 이김) · 없으면 127.0.0.1:7000
    maxPacket = HTTP 본문 · 메시지 최대 바이트 (0 = 16MB · 넘으면 413 · 1009) · perSec = IP 마다 초당 새 접속 · 연결마다 초당 메시지 (넘으면 끊음 · 1008)
    maxClients = 동시 WebSocket 접속 (넘으면 503) · pfx (https · wss) 는 파이썬 도우미에서 쓰지 않음 (jb · node 서버에서)"""
    S = settings() if use_settings else None; C = dict(S or {})
    for k, v in (('port', port), ('host', host), ('maxPacket', maxPacket), ('perSec', perSec), ('maxClients', maxClients)):
        if v is not None: C[k] = v
    port = C.get('port') or 7000; host = C.get('host') or ('0.0.0.0' if S else '127.0.0.1')
    mp = min(int(C.get('maxPacket') or 16777216), 16777216); ps = int(C.get('perSec') or 0); mc = int(C.get('maxClients') or 0)
    if C.get('pfx'): print('⚠ serverSettings.json 의 pfx (https · wss) 는 파이썬 도우미가 쓰지 않습니다 — jb · node 서버에서 쓰십시오', file=sys.stderr, flush=True)
    b = Bridge(); b.port = port; b.settings = {'port': port, 'host': host, 'maxPacket': mp, 'perSec': ps, 'maxClients': mc}
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); srv.bind((host, port)); srv.listen(64)
    if S: print('⇄ serverSettings.json — maxPacket %d · perSec %d · maxClients %d%s' % (mp, ps, mc, ' · 이 PC 만 (127.0.0.1)' if host == '127.0.0.1' else ''), flush=True)
    if C.get('upnp'): b.upnp = _port_breaker(port, host)
    rate = {'sec': 0, 'ip': {}}

    def kill(sock, code):
        try: sock.sendall(bytes([0x88, 2, code >> 8, code & 255]))
        except OSError: pass

    def client(sock):
        buf = b''
        while b'\r\n\r\n' not in buf:
            d = sock.recv(4096)
            if not d: sock.close(); return
            buf += d
        head, buf = buf.split(b'\r\n\r\n', 1)
        key = [l.split(b':', 1)[1].strip() for l in head.split(b'\r\n') if l.lower().startswith(b'sec-websocket-key:')]
        if not key: _http(sock, head, buf, b); return
        if mc and len(b.peers) >= mc:   # 동시 접속 (serverSettings.json maxClients)
            sock.sendall(b'HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n'); sock.close(); return
        acc = base64.b64encode(hashlib.sha1(key[0] + b'258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest())
        sock.sendall(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ' + acc + b'\r\n\r\n')
        peer = _WsPeer(sock); b.peers.add(peer); frag = b''; msec = [0, 0]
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
                if n > mp or len(frag) + n > mp: kill(sock, 1009); return   # 패킷 최대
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
                if fin:
                    if ps:   # 연결마다 초당 메시지
                        now = int(time.time())
                        if now != msec[0]: msec[0], msec[1] = now, 0
                        msec[1] += 1
                        if msec[1] > ps: kill(sock, 1008); return
                    s, frag = frag.decode('utf-8', 'replace'), b''; b._msg(peer, s)
        finally:
            b.peers.discard(peer); sock.close()
            if b.on_close:   # 끊긴 접속 (b.on_close = lambda peer: … · Node 의 onClose 와 같음)
                try: b.on_close(peer)
                except Exception as e: print(e, file=sys.stderr)

    def run():
        while True:
            s, addr = srv.accept()
            if ps:   # IP 마다 초당 새 접속
                now = int(time.time())
                if now != rate['sec']: rate['sec'], rate['ip'] = now, {}
                n = rate['ip'].get(addr[0], 0) + 1; rate['ip'][addr[0]] = n
                if n > ps: s.close(); continue
            threading.Thread(target=client, args=(s,), daemon=True).start()
    b.run = run
    return b
