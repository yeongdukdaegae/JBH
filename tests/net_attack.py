# 온라인 기능 공격 시험 (이 PC 안에서만): 방 (Locmitt) · 서버 (Zerver) 가 이상한 데이터를 받아도 계속 도는지
#   python3 tests/net_attack.py <jawbreaker> <시험 폴더>
import base64, json, os, re, shutil, socket, struct, subprocess, sys, threading, time
J, W = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]); BAD = []
def ok(name, c, more=''):
    print(('✔ ' if c else '✖ ') + name + (' — ' + more if more else ''), flush=True)
    if not c: BAD.append(name)
class WS:
    def __init__(s, port, origin=None, wait=5):
        s.s = socket.create_connection(('127.0.0.1', port), wait); s.s.settimeout(wait); s.b = b''
        h = 'GET / HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: %s\r\n' % (port, base64.b64encode(b'0123456789abcdef').decode())
        if origin: h += 'Origin: %s\r\n' % origin
        s.s.sendall((h + '\r\n').encode())
        while b'\r\n\r\n' not in s.b:
            k = s.s.recv(4096)
            if not k: raise ConnectionError('closed')
            s.b += k
        s.head, s.b = s.b.split(b'\r\n\r\n', 1)
        if b' 101 ' not in s.head: raise ConnectionError(s.head.split(b'\r\n')[0].decode())
    def send(s, t):
        d = t.encode() if isinstance(t, str) else t; n = len(d)
        h = b'\x81' + (bytes([128 | n]) if n < 126 else b'\xfe' + struct.pack('>H', n) if n < 65536 else b'\xff' + struct.pack('>Q', n))
        s.s.sendall(h + b'\0\0\0\0' + d)
    def _n(s, n):
        while len(s.b) < n:
            k = s.s.recv(65536)
            if not k: raise ConnectionError('closed')
            s.b += k
        r, s.b = s.b[:n], s.b[n:]; return r
    def recv(s):
        while True:
            h = s._n(2); n = h[1] & 127
            if n == 126: n = struct.unpack('>H', s._n(2))[0]
            elif n == 127: n = struct.unpack('>Q', s._n(8))[0]
            d = s._n(n)
            if h[0] & 15 == 1: return d.decode('utf-8', 'replace')
            if h[0] & 15 == 8: raise ConnectionError('close ' + d[:2].hex())
    def close(s):
        try: s.s.close()
        except OSError: pass
def fnv(t):
    h = 2166136261
    for b in t.encode(): h = ((h ^ b) * 16777619) & 0xffffffff
    return '%08x' % h
class Prog:
    def __init__(s, name, code, env={}):
        d = os.path.join(W, name); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
        open(d + '/project.jbs', 'w').write('jbs 1\nname = %s\nmain = main.jb\n' % name); open(d + '/main.jb', 'w', encoding='utf-8').write(code)
        s.log = d + '/out.log'
        s.p = subprocess.Popen([J, '.'], cwd=d, stdout=open(s.log, 'w'), stderr=subprocess.STDOUT, env=dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', **env))
    def out(s): return open(s.log, encoding='utf-8', errors='replace').read()
    def wait(s, rx, t=8):
        e = time.time() + t
        while time.time() < e:
            m = re.search(rx, s.out())
            if m: return m
            if s.p.poll() is not None: break
            time.sleep(0.05)
        return None
    def alive(s): time.sleep(0.4); return s.p.poll() is None
    def rss(s): return int(re.search(r'VmRSS:\s+(\d+)', open('/proc/%d/status' % s.p.pid).read()).group(1)) // 1024
    def end(s):
        if s.p.poll() is None: s.p.kill()
        s.p.wait()
ROOM = '''Use jawbreaker call jaw;
Use Locmitt call lm;
run{
    lm.host(8);
    print("ROOM " + lm.serial);
    var compound call m = [];
    loop [true]{
        lm.receive() as ("m");
        if [m[1] == "msg"]{ print("GOT " + m[2]); }
        if [m[1] == "join"]{ print("JOIN " + m[2]); }
    }
}
'''
DEEP = '[' * 3000000
def hello(w, name, pin): w.send(json.dumps({'t': 'hello', 'v': 1, 'pin': pin, 'game': fnv(name)})); return json.loads(w.recv())
def portOf(m): n = int(m.group(1).replace('-', '')) >> 14; return 7350 + (n >> 1 & 15 if n & 1 else 0)   # 일련번호 = 종류 2 비트 · PIN 12 · 포트가 다르면 1 + 4 비트
def room(name, env={}):
    p = Prog(name, ROOM, dict({'JDH_LOCMITT_LOOPBACK': '1', 'JDH_LOCMITT_PIN': '1234'}, **env)); m = p.wait(r'ROOM ([\d-]+)\n')
    if not m: raise RuntimeError(p.out()[-300:])
    return p, portOf(m)
def t_deep_room():
    p, port = room('RoomDeep'); w = WS(port); r = hello(w, 'RoomDeep', 1234); ok('방: 들어가기', r.get('t') == 'welcome', str(r))
    w.send('{"t":"msg","to":0,"v":' + DEEP + '}'); a = p.alive(); ok('방: 아주 깊은 [ [ [ 를 받아도 계속 돎', a, 'rc %s' % p.p.poll())
    if a:
        try: w.send('{"t":"msg","to":0,"v":' + '{"a":' * 600000 + '1}'); w.send('{"t":"msg","to":0,"v":[1,[2]]}')
        except OSError: w = WS(port); hello(w, 'RoomDeep', 1234); w.send('{"t":"msg","to":0,"v":[1,[2]]}')
        ok('방: 그 뒤 보통 값도 받음', p.alive() and bool(p.wait(r'GOT 2')), p.out()[-200:])
    p.end()
def t_forge():
    p, port = room('RoomForge'); a, b = WS(port), WS(port); hello(a, 'RoomForge', 1234); hello(b, 'RoomForge', 1234); L = []
    for v in ('[}', '"a', '1}{', '[1,2}],"from":1,"x":[{]', '{"a":1', 'x"y', '[1 2]'): a.send('{"t":"msg","to":0,"v":' + v + '}')
    a.send('{"t":"sig","to":3,"k":"x\\","from":1,"c":[}}'); a.send('{"t":"msg","to":0,"v":{"n":[1,"\\"}",-2.5e3,true,null]}}'); a.send('{"t":"msg","to":0,"v":"end"}')
    while not L or '"end"' not in L[-1]: L.append(b.recv())
    ms = [json.loads(x) for x in L]; ms = [m for m in ms if m['t'] != 'join']
    ok('방: 망가진 값으로 보낸 사람을 속이거나 다른 참가자의 메시지를 깨지 못함', all(m['from'] == 2 for m in ms) and ms[-2]['v'] == {'n': [1, '"}', -2500, True, None]}, str(L)[:200]); p.end()
def t_redirect():
    port = 17353; p = Prog('SrvRedir', (SRV % port).replace('CORS', 'zer.serve("srv", "/", "web");')); d = os.path.join(W, 'SrvRedir/web/evil.example'); os.makedirs(d); open(d + '/index.html', 'w').write('x'); p.wait('READY')
    s = socket.create_connection(('127.0.0.1', port), 5); s.sendall(b'GET //evil.example HTTP/1.1\r\nHost: a\r\nConnection: close\r\n\r\n'); s.settimeout(5); r = b''
    while True:
        k = s.recv(4096)
        if not k: break
        r += k
    m = re.search(rb'Location: (\S+)', r); ok('서버: 정적 폴더 주소가 다른 사이트로 보내지 않음', not m or not m.group(1).startswith(b'//'), str(r[:120])); p.end()
def t_pin():
    p, port = room('RoomPin'); n = 0; t0 = time.time(); got = 0
    while time.time() - t0 < 6 and not got:
        for pin in range(n, n + 20):
            try:
                w = WS(port, wait=2); r = hello(w, 'RoomPin', pin if pin < 1234 else 5000 + pin); w.close(); n += r.get('why') == 'pin'; got |= r.get('t') == 'welcome'
            except (OSError, ConnectionError): time.sleep(0.02)
    ok('방: 일련번호 PIN 을 마구 넣어 볼 수 없음 (6 초에 60 번 이하)', 0 < n <= 60, '%d 번 시도됨' % n); p.end()
def t_slots():
    p, port = room('RoomSlot'); L = []
    for _ in range(150):
        try: L.append(WS(port, wait=2))
        except (OSError, ConnectionError): pass
    r = {}
    for _ in range(40):
        try: w = WS(port, wait=2); r = hello(w, 'RoomSlot', 1234); break
        except (OSError, ConnectionError): time.sleep(0.1)
    ok('방: 말없는 접속 150 개가 있어도 4 초 안에 들어갈 수 있음', r.get('t') == 'welcome', str(r)[:80]); p.end()
def t_flood():
    p, port = room('RoomFlood', {}); d = os.path.join(W, 'RoomFlood'); p.end()
    open(d + '/main.jb', 'w', encoding='utf-8').write(ROOM.replace('loop [true]{', 'jaw.wait(600000); loop [true]{'))
    p.p = subprocess.Popen([J, '.'], cwd=d, stdout=open(p.log, 'w'), stderr=subprocess.STDOUT, env=dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', JDH_LOCMITT_LOOPBACK='1', JDH_LOCMITT_PIN='1234'))
    port = portOf(p.wait(r'ROOM ([\d-]+)\n')); w = WS(port); hello(w, 'RoomFlood', 1234); m0 = p.rss(); b = '{"t":"msg","to":0,"v":"' + 'x' * 1000000 + '"}'
    try:
        for _ in range(300): w.send(b)
    except OSError: pass
    time.sleep(1); m1 = p.rss() if p.p.poll() is None else -1; ok('방: 꺼내지 않은 데이터가 메모리를 끝없이 쓰지 않음 (300 MB 보냄 → 150 MB 아래)', 0 < m1 < m0 + 150, '%d → %d MB' % (m0, m1)); p.end()
SRV = '''Use jawbreaker call jaw;
Use Zerver call zer;
run{
    zer.host("srv", %d);
    CORS
    print("READY");
    var compound call m = [];
    loop [true]{
        zer.receive("srv") as ("m");
        print("GOT " + m[1] + " " + m[3]);
        if [m[1] == "http"]{ zer.reply("srv", m[5], "ok"); }
    }
}
'''
def t_server():
    port = 17351; p = Prog('SrvDeep', (SRV % port).replace('CORS', '')); p.wait('READY'); w = WS(port); w.send('{"t":"ev","name":"a","v":' + DEEP + '}'); a = p.alive()
    ok('서버: 아주 깊은 [ [ [ 를 받아도 계속 돎', a, 'rc %s' % p.p.poll())
    if a:
        w = WS(port); w.send('{"t":"ev","name":"fine","v":1}'); ok('서버: 그 뒤 보통 알림도 받음', bool(p.wait('GOT ev fine')))
        w = WS(port, 'https://evil.example'); ok('서버: zer.cors 가 없으면 어디서나 접속 (예전 그대로)', True)
    p.end()
def t_requests():   # 이상한 HTTP 머리 · 웹소켓 틀 · 접속 폭주
    port = 17353; p = Prog('SrvReq', (SRV % port).replace('CORS', '')); p.wait('READY'); G = b'GET /a HTTP/1.1\r\nHost: a\r\n'
    def raw(b, wait=2, src='127.0.0.1'):
        r = b''; s = socket.socket(); s.settimeout(wait)
        try:
            s.bind((src, 0)); s.connect(('127.0.0.1', port)); s.sendall(b)
            while True:
                k = s.recv(65536)
                if not k: break
                r += k
        except OSError: pass
        s.close(); m = re.match(rb'HTTP/1.1 (\d+)', r); return int(m.group(1)) if m else 0
    good = lambda src='127.0.0.1': raw(G + b'\r\n', 4, src) == 200
    ok('서버: 보통 요청', good()); m0 = p.rss()
    for name, b, want in (('100 KB 머리', G + b'X-A: ' + b'a' * 100000 + b'\r\n\r\n', (431, 0)), ('머리 1 만 줄', G + b'a: b\r\n' * 20000 + b'\r\n', (431, 0)), ('5000 자 주소', b'GET /' + b'a' * 5000 + b' HTTP/1.1\r\n\r\n', (414,)),
                          ('NUL', G + b'X: \0\r\n\r\n', (400,)), ('이름 없는 머리', G + b': x\r\n\r\n', (400,)), ('LF 만 있는 줄', G + b'X: a\nY: b\r\n\r\n', (400,)), ('HTTP/9', b'GET / HTTP/9.9\r\n\r\n', (400,)),
                          ('음수 길이', G + b'Content-Length: -1\r\n\r\n', (400,)), ('넘치는 길이', G + b'Content-Length: 99999999999999999999\r\n\r\n', (400, 413)), ('길이 두 개', G + b'Content-Length: 1\r\nContent-Length: 2\r\n\r\nab', (400,)),
                          ('1 GB 본문 예고', G + b'Content-Length: 1000000000\r\n\r\n', (413,)), ('chunked + 길이', G + b'Content-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n', (400, 411))):
        c = raw(b); ok('서버: %s → 거절' % name, c in want, str(c))
    X = b'\0\0\0\0'
    for name, f in (('가리지 않은 틀', b'\x81\x01a'), ('RSV 비트', b'\xc1\x81' + X + b'a'), ('없는 opcode', b'\x83\x80' + X), ('긴 ping', b'\x89\xfe\x00\x80' + X + b'a' * 128), ('조각난 ping', b'\x09\x80' + X), ('시작 없는 이음', b'\x80\x81' + X + b'a'),
                    ('겹친 시작', b'\x01\x81' + X + b'a' + b'\x01\x81' + X + b'a'), ('2^63 길이', b'\x81\xff\x80' + b'\0' * 7 + X), ('2^64-1 길이', b'\x81\xff' + b'\xff' * 8 + X), ('100 MB 길이', b'\x82\xff' + struct.pack('>Q', 100 << 20) + X)):
        w = WS(port, wait=3); w.s.sendall(f)
        try: w.recv(); c = False
        except socket.timeout: c = False
        except OSError: c = True
        w.close(); ok('서버: 웹소켓 %s → 끊음' % name, c)
    w = WS(port); w.s.sendall(b'\x81\xc8' + X + b'abc'); w.close()   # 반쯤 보내고 끊음
    ok('서버: 그 뒤에도 보통 요청에 답함', good()); H = []
    for i in range(300):   # 한 주소가 말없이 접속만 잔뜩
        try: H.append(socket.create_connection(('127.0.0.1', port), 2))
        except OSError: break
    time.sleep(0.5); ok('서버: 한 주소가 접속 300 개를 붙들어도 다른 주소는 들어옴', good('127.0.0.2'))
    for s in H: s.close()
    time.sleep(0.5); ok('서버: 붙든 접속이 끊기면 그 주소도 다시 됨', good()); n = 0; e = time.time() + 5
    while time.time() < e: n += good()
    m1 = p.rss() if p.p.poll() is None else -1; ok('서버: 5 초 동안 쉬지 않고 요청 · 메모리가 늘지 않음', n > 50 and 0 < m1 < m0 + 40, '%d 번 · %d → %d MB' % (n, m0, m1)); p.end()
LIES = (('Host 없음', b'GET /ok HTTP/1.1\r\n\r\n'), ('Host 두 개', b'GET /ok HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n'), ('Host 에 계정', b'GET /ok HTTP/1.1\r\nHost: good.example@evil.example\r\n\r\n'), ('Host 에 경로', b'GET /ok HTTP/1.1\r\nHost: a/b\r\n\r\n'),
        ('이름 뒤 빈칸', b'POST /ok HTTP/1.1\r\nHost: a\r\nContent-Length : 3\r\n\r\nabc'), ('이어 쓴 줄', b'GET /ok HTTP/1.1\r\nHost: a\r\nX: a\r\n b\r\n\r\n'), ('길이 +3', b'POST /ok HTTP/1.1\r\nHost: a\r\nContent-Length: +3\r\n\r\nabc'),
        ('길이 0x3', b'POST /ok HTTP/1.1\r\nHost: a\r\nContent-Length: 0x3\r\n\r\nabc'), ('어긋난 길이 둘', b'POST /ok HTTP/1.1\r\nHost: a\r\nContent-Length: 3\r\nContent-Length: 0\r\n\r\nabc'),
        ('길이 + chunked', b'POST /ok HTTP/1.1\r\nHost: a\r\nContent-Length: 3\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n'))
FAKE = b'X-Forwarded-For: 6.6.6.6\r\nX-Real-IP: 6.6.6.6\r\nCF-Connecting-IP: 6.6.6.6\r\nForwarded: for=6.6.6.6\r\nX-Mine: 1\r\n'
def ask(port, b, src='127.0.0.1', wait=4):
    s = socket.socket(); s.settimeout(wait); r = b''
    try:
        s.bind((src, 0)); s.connect(('127.0.0.1', port)); s.sendall(b)
        while True:
            k = s.recv(65536)
            if not k: break
            r += k
    except OSError: pass
    s.close(); return r
def outside():   # 인터넷 주소에서 온 것처럼 시험할 수 있는지 (sudo ip addr add 8.8.4.250/32 dev lo)
    s = socket.socket()
    try: s.bind(('8.8.4.250', 0)); return True
    except OSError: return False
    finally: s.close()
def t_lies():   # 속인 머리 (header bluffing)
    port = 17354; p = Prog('SrvLies', (SRV % port).replace('CORS', '').replace('zer.reply("srv"', 'print("HD " + toJson(m[4][3])); zer.reply("srv"')); p.wait('READY')
    ok('서버: 보통 요청', b' 200 ' in ask(port, b'GET /ok HTTP/1.1\r\nHost: localhost:%d\r\n\r\n' % port))
    for h in (b'[::1]:80', b'my_pc.local', b'a.example:65535'): ok('서버: 맞는 Host %s' % h.decode(), b' 200 ' in ask(port, b'GET /ok HTTP/1.1\r\nHost: ' + h + b'\r\n\r\n'))
    ok('서버: HTTP/1.0 은 Host 가 없어도 됨', b' 200 ' in ask(port, b'GET /ok HTTP/1.0\r\n\r\n'))
    for name, b in LIES: r = ask(port, b); ok('서버: 속인 머리 — %s → 거절' % name, r.startswith(b'HTTP/1.1 400') , repr(r[:40]))
    K = b'GET / HTTP/1.1\r\nHost: a\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n'
    for name, x in (('Origin 두 개', b'Origin: https://good.example\r\nOrigin: https://evil.example\r\n'), ('열쇠 두 개', b'Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n'), ('본문이 있다고 함', b'Content-Length: 5\r\n')): r = ask(port, K + x + b'\r\n'); ok('서버: 웹소켓 %s → 거절' % name, r.startswith(b'HTTP/1.1 400'), repr(r[:40]))
    ask(port, b'GET /in HTTP/1.1\r\nHost: a\r\n' + FAKE + b'\r\n'); p.wait('HD '); time.sleep(.3); o = p.out().split('HD ')[-1]; ok('서버: 이 컴퓨터의 프록시가 붙인 주소는 남김', '6.6.6.6' in o and 'X-Mine' in o, o[-200:])
    if outside(): r = ask(port, b'GET /out HTTP/1.1\r\nHost: a\r\n' + FAKE + b'\r\n', '8.8.4.250'); time.sleep(.3); o = p.out().split('HD ')[-1]; ok('서버: 인터넷에서 바로 온 접속의 지어낸 주소는 뺌', b' 200 ' in r and '6.6.6.6' not in o and 'X-Mine' in o, o[-200:])
    else: print('· 밖의 주소 시험은 건너뜀 (sudo ip addr add 8.8.4.250/32 dev lo)')
    p.end()
def t_answers():   # 거짓말하는 서버에 물었을 때 (zer.get)
    AN = {'/good': b'HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\ngood', '/more': b'HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\ngoodEXTRA', '/less': b'HTTP/1.1 200 OK\r\nContent-Length: 400\r\n\r\ngood', '/two': b'HTTP/1.1 200 OK\r\nContent-Length: 4\r\nContent-Length: 2\r\n\r\ngood',
          '/chunk': b'HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\ngo\r\n2;x=1\r\nod\r\n0\r\n\r\n', '/cut': b'HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\ngo\r\nff\r\nod', '/huge': b'HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nffffffffffffffff\r\ngood\r\n0\r\n\r\n',
          '/early': b'HTTP/1.1 103 Early Hints\r\nLink: x\r\n\r\nHTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\ngood', '/junk': b'not http at all', '/close': b'HTTP/1.1 200 OK\r\n\r\ngood'}
    L = socket.socket(); L.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); L.bind(('127.0.0.1', 17355)); L.listen(20); seen = []
    def srv():
        while True:
            try: k, _ = L.accept()
            except OSError: return
            r = b''
            try:
                k.settimeout(3)
                while b'\r\n\r\n' not in r: r += k.recv(4096) or b'\r\n\r\n'
                seen.append(r); k.sendall(AN.get(r.split(b' ')[1].decode(), b'HTTP/1.1 404 No\r\nContent-Length: 0\r\n\r\n'))
            except OSError: pass
            k.close()
    threading.Thread(target=srv, daemon=True).start()
    GOOD = ('/good', '/more', '/chunk', '/early', '/close'); code = 'Use jawbreaker call jaw;\nUse Zerver call zer;\n' + ''.join('run{ var string call b = ""; zer.get("http://127.0.0.1:17355%s") as ("b"); print("%s [" + b + "]"); }\n' % (u, u) for u in AN) + 'run{ var string call b = ""; zer.get("http://127.0.0.1:17355/good\\nX-Evil: 1") as ("b"); }\nrun{ wait(3000); print("END"); }\n'   # 못 받으면 그 run 만 오류로 끝남
    p = Prog('Answers', code); p.wait('END', 30); o = p.out()
    for u in AN: ok('클라이언트: %s → %s' % (u, '받음' if u in GOOD else '받지 않음'), ('%s [good]' % u in o) if u in GOOD else ('%s [good' % u not in o and '%s [go' % u not in o), '' if u in o else o[-300:])
    ok('클라이언트: 주소의 줄바꿈으로 머리를 끼워 넣지 못함', not any(b'X-Evil' in r for r in seen)); L.close(); p.end()
def t_origin():
    port = 17352; p = Prog('SrvOrigin', (SRV % port).replace('CORS', 'zer.cors("srv", "https://good.example");')); p.wait('READY')
    def tr(o):
        try: WS(port, o).close(); return True
        except (OSError, ConnectionError): return False
    r = [tr('https://evil.example'), tr('https://good.example'), tr(None), tr('http://127.0.0.1:%d' % port)]
    ok('서버: zer.cors 의 주소 목록이 WebSocket 에도 듦 (다른 웹 페이지만 막음)', r == [False, True, True, True], str(r)); p.end()
HERE = os.path.dirname(os.path.abspath(__file__)); BR = os.environ.get('JDH_BRIDGE') or os.path.join(HERE, '..', 'sdk', 'bridge')
SRC = {'node': ('node', 's.js', "const j = require(process.env.BR + '/jdh_bridge.js'); const b = j.serve({ port: +process.argv[2], console: false }); b.expose('add', (a, c) => a + c); b.on('hit', v => { v.x.y; }); b.http('/ok', () => 'fine'); console.log('READY');"),
       'python': (sys.executable, 's.py', "import os, sys; sys.path.insert(0, os.environ['BR']); import jdh_bridge as j; b = j.serve(port=int(sys.argv[1]), use_console=False); b.expose('add', lambda a, c: a + c); b.on('hit', lambda v, p: v['x']); b.http('/ok', lambda r: 'fine'); print('READY', flush=True); b.run()"),
       'php': ('php', 's.php', "<?php require getenv('BR') . '/jdh_bridge.php'; $b = jdh_serve(['port' => (int)$argv[1], 'console' => false]); $b->expose('add', fn($a, $c) => $a + $c); $b->on('hit', function ($v) { throw new Exception('x'); }); $b->http('/ok', fn($r) => 'fine'); echo \"READY\\n\"; $b->run();")}
def bridge(lang, port):
    exe, fn, code = SRC[lang]
    if not shutil.which(exe): print('· %s 이(가) 없어 건너뜀' % exe); return
    d = os.path.join(W, 'br_' + lang); shutil.rmtree(d, ignore_errors=True); os.makedirs(d); open(d + '/' + fn, 'w', encoding='utf-8').write(code); p = Prog.__new__(Prog); p.log = d + '/out.log'
    p.p = subprocess.Popen([exe, fn, str(port)], cwd=d, stdin=subprocess.DEVNULL, stdout=open(p.log, 'w'), stderr=subprocess.STDOUT, env=dict(os.environ, BR=os.path.abspath(BR)))
    if not p.wait('READY'): ok(lang + ' 도우미가 켜짐', False, p.out()[-300:]); p.end(); return
    def raw(b, wait=1.5):
        s = socket.create_connection(('127.0.0.1', port), 5); s.settimeout(wait); s.sendall(b); r = b''
        try:
            while True:
                k = s.recv(65536)
                if not k: break
                r += k
        except OSError: pass
        s.close(); return r
    def works():
        try:
            w = WS(port); w.send('{"t":"call","id":7,"fn":"add","args":[2,3]}'); r = json.loads(w.recv()); w.close(); return r == {'t': 'ret', 'id': 7, 'v': 5} and b'fine' in raw(b'GET /ok HTTP/1.1\r\nHost: a\r\nConnection: close\r\n\r\n')
        except (OSError, ValueError): return False
    ok(lang + ' 도우미: 처음', works())
    for name, f in (('읽을 수 없는 주소 (GET //)', lambda: raw(b'GET // HTTP/1.1\r\nHost: a\r\nConnection: close\r\n\r\n')),
                    ('글자가 아닌 함수 · 알림 이름', lambda: [WS(port).send(x) for x in ('{"t":"call","id":1,"fn":{"toString":1}}', '{"t":"ev","name":{"toString":1},"v":1}', '{"t":"call","id":1,"fn":[1]}', '{"t":"ev","name":[1]}', '{"t":"call","id":1,"fn":"add","args":{"a":1}}')]),
                    ('끝없이 겹친 [', lambda: WS(port).send('[' * 200000)),
                    ('끊고 도망가는 접속', lambda: [(lambda s: (s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack('ii', 1, 0)), s.sendall(b'GET / HTTP/1.1\r\nHost: a\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: MDEyMzQ1Njc4OWFiY2RlZg==\r\n\r\n'), s.close()))(socket.create_connection(('127.0.0.1', port), 5)) for _ in range(30)])):
        try: f()
        except OSError: pass
        time.sleep(0.3); ok('%s 도우미: %s 뒤에도 서버가 돎' % (lang, name), p.p.poll() is None and works())
        if p.p.poll() is not None: p.p = subprocess.Popen([exe, fn, str(port)], cwd=d, stdin=subprocess.DEVNULL, stdout=open(p.log, 'w'), stderr=subprocess.STDOUT, env=dict(os.environ, BR=os.path.abspath(BR))); p.wait('READY')
    for name, b in LIES:
        r = raw(b); ok('%s 도우미: 속인 머리 — %s → 거절' % (lang, name), b'fine' not in r and not re.match(rb'HTTP/1.1 (200|404)', r), repr(r[:40]))
    w = WS(port); w.send('{"t":"ev","name":"hit","v":3}'); w.send('{"t":"call","id":7,"fn":"add","args":[2,3]}')
    try: r = '"v": 5' in w.recv().replace('":5', '": 5')
    except OSError: r = False
    ok(lang + ' 도우미: 알림 함수의 오류가 그 접속을 끊지 않음', r)
    s = socket.create_connection(('127.0.0.1', port), 5); n = 0
    try:
        for _ in range(64): s.sendall(b'a' * 65536); n += 65536; time.sleep(0.005)
    except OSError: pass
    ok(lang + ' 도우미: 끝나지 않는 머리를 끊음', n < 64 * 65536, '%d KB 받음' % (n // 1024)); s.close(); p.end()
def t_node(): bridge('node', 17361)
def t_python(): bridge('python', 17362)
def t_php(): bridge('php', 17363)
T = {k[2:]: v for k, v in list(globals().items()) if k.startswith('t_')}
for k in (sys.argv[3:] or T):
    try: T[k]()
    except Exception as e: ok(k, False, repr(e))
sys.exit(1 if BAD else 0)
