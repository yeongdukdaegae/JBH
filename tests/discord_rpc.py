#!/usr/bin/env python3
r"""Discord RPC 플러그인 시험 (디스코드 없이 · 리눅스)
가짜 디스코드 IPC 서버 ($XDG_RUNTIME_DIR/discord-ipc-0 유닉스 소켓) 를 띄우고, 가짜 Dev. (tests/discord_host.c) 로
sdk/plugins/discord 의 discord.so 를 불러 사건을 보낸 뒤 받은 프레임을 확인:
  프레임 모양 (opcode · 길이 LE) · 핸드셰이크 · JSON 이 올바른지 (파일 이름의 따옴표 · 역슬래시 · 줄바꿈 · 한글 이스케이프) ·
  큰 아이콘 (확장자) · 개인정보 체크 상자 · 실행 중 · 닫을 때 activity null · 디스코드를 나중에 켜도 다시 붙는지 · 빈도 (4 초 간격)
쓰는 법: python3 tests/discord_rpc.py [jdh 실행 파일]   (기본: runtime/../jdh 또는 PATH 의 jdh)
  Windows: 가짜 디스코드 = 이름 있는 파이프 \\.\pipe\discord-ipc-0 (ctypes) · 미리 만든 DRPC_LIB (discord.dll) · DRPC_HOST (discord_host.exe) 를 씀"""
import json, os, shutil, socket, struct, subprocess, sys, tempfile, threading, time
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PLUG = os.path.join(ROOT, 'sdk', 'plugins', 'discord')
bad = []
def check(c, msg):
    print(('✔ ' if c else '✖ ') + msg); (None if c else bad.append(msg))

def build(jdh):
    if jdh and os.path.exists(jdh):
        r = subprocess.run([jdh, 'plugin', 'build', PLUG, '--linux'], env=dict(os.environ, JDH_SDK=os.path.join(ROOT, 'sdk')), capture_output=True, text=True)
        built = os.path.join(PLUG, 'discord.so')
        if r.returncode == 0 and os.path.exists(built):   # jdh plugin build 은 플러그인 폴더에 만듦 → 임시 폴더로 옮겨 저장소를 더럽히지 않음
            so = os.path.join(tempfile.gettempdir(), 'jdh-discord-test.so'); shutil.move(built, so); return so
        print(r.stdout + r.stderr)
    so = os.path.join(tempfile.gettempdir(), 'jdh-discord-test.so')
    subprocess.check_call(['cc', '-shared', '-fPIC', '-O2', '-Wall', '-I', os.path.join(ROOT, 'sdk'), '-o', so, os.path.join(PLUG, 'discord.c'), '-lpthread'])
    return so

WIN = os.name == 'nt'
class Pipe:   # Windows 이름 있는 파이프 하나 (ctypes · 바이트 모드)
    def __init__(self, h): self.h = h
    def recv(self, n):
        import ctypes; k = ctypes.windll.kernel32; b = ctypes.create_string_buffer(n); r = ctypes.c_ulong(0)
        if not k.ReadFile(self.h, b, n, ctypes.byref(r), None) or r.value == 0: return b''
        return b.raw[:r.value]
    def sendall(self, data):
        import ctypes; k = ctypes.windll.kernel32; w = ctypes.c_ulong(0)
        if not k.WriteFile(self.h, data, len(data), ctypes.byref(w), None): raise OSError('WriteFile')
    def close(self):
        import ctypes; k = ctypes.windll.kernel32; k.DisconnectNamedPipe(self.h); k.CloseHandle(self.h)
class Fake:   # 가짜 디스코드: 프레임을 모으고 핸드셰이크에 READY 로 답함
    def __init__(self, path):
        self.path = path; self.frames = []; self.conns = 0; self.lock = threading.Lock(); self.stop = False
        if WIN: threading.Thread(target=self.wloop, daemon=True).start(); return
        self.s = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM); self.s.bind(path); self.s.listen(4); self.s.settimeout(0.2)
        threading.Thread(target=self.loop, daemon=True).start()
    def wloop(self):   # 파이프 하나씩 만들어 붙기를 기다림 (끊기면 다시)
        import ctypes; k = ctypes.windll.kernel32; k.CreateNamedPipeW.restype = ctypes.c_void_p
        while not self.stop:
            h = k.CreateNamedPipeW(r'\\.\pipe\discord-ipc-0', 3, 0, 255, 65536, 65536, 0, None)   # DUPLEX · BYTE · WAIT
            if not h or h == ctypes.c_void_p(-1).value: time.sleep(0.2); continue
            ok = k.ConnectNamedPipe(ctypes.c_void_p(h), None) or k.GetLastError() == 535   # ERROR_PIPE_CONNECTED
            if not ok: k.CloseHandle(ctypes.c_void_p(h)); continue
            self.conns += 1; c = Pipe(ctypes.c_void_p(h)); self.serve(c); c.close()
    def loop(self):
        while not self.stop:
            try: c, _ = self.s.accept()
            except socket.timeout: continue
            self.conns += 1; threading.Thread(target=self.serve, args=(c,), daemon=True).start()
    def recvn(self, c, n):
        b = b''
        while len(b) < n:
            x = c.recv(n - len(b))
            if not x: raise EOFError
            b += x
        return b
    def serve(self, c):
        try:
            while True:
                op, n = struct.unpack('<II', self.recvn(c, 8)); body = self.recvn(c, n)
                try: js = json.loads(body.decode('utf-8'))
                except Exception as e: js = {'__bad__': repr(body), 'err': str(e)}
                with self.lock: self.frames.append((op, js, time.time()))
                if op == 0:
                    r = json.dumps({'cmd': 'DISPATCH', 'evt': 'READY', 'data': {'v': 1}}).encode(); c.sendall(struct.pack('<II', 1, len(r)) + r)
                elif op == 1:
                    r = json.dumps({'cmd': js.get('cmd'), 'nonce': js.get('nonce'), 'data': {}}).encode(); c.sendall(struct.pack('<II', 1, len(r)) + r)
        except (EOFError, OSError): pass
    def acts(self):
        with self.lock: return [(js, t) for op, js, t in self.frames if op == 1 and js.get('cmd') == 'SET_ACTIVITY']
    def close(self):
        self.stop = True
        if not WIN: self.s.close()

def wait(fn, sec):
    t = time.time()
    while time.time() - t < sec:
        if fn(): return True
        time.sleep(0.1)
    return False

def main():
    jdh = sys.argv[1] if len(sys.argv) > 1 else (shutil.which('jdh') or os.path.join(ROOT, 'jdh'))
    so = os.environ.get('DRPC_LIB') or build(jdh); check(os.path.exists(so), 'discord 플러그인 빌드 (%s)' % os.path.basename(so))
    host = os.environ.get('DRPC_HOST')
    if not host:
        host = os.path.join(tempfile.gettempdir(), 'jdh-discord-host')
        subprocess.check_call(['cc', '-O1', '-I', os.path.join(ROOT, 'sdk'), '-o', host, os.path.join(ROOT, 'tests', 'discord_host.c'), '-ldl'])
    rt = tempfile.mkdtemp(prefix='drpc-'); env = dict(os.environ, XDG_RUNTIME_DIR=rt, TMPDIR=rt, JDH_DISCORD_APP_ID='123456789012345678')
    p = subprocess.Popen([host, so], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env, text=True, encoding='utf-8')
    def send(*lines):
        for l in lines: p.stdin.write(l + '\n')
        p.stdin.flush()
    # 1) 디스코드가 꺼진 채 시작 → 오류 없이 돎 · 나중에 켜면 15 초 안에 붙음
    send('proj /work/MyGame', 'file /work/MyGame/main.jb')
    time.sleep(1.0)
    check(p.poll() is None, '디스코드 없이 시작해도 멈추지 않음')
    fk = Fake(os.path.join(rt, 'discord-ipc-0'))
    ok = wait(lambda: len(fk.acts()) >= 1, 20)
    check(ok, '디스코드를 나중에 켜면 저절로 붙음 (15 초 간격 다시 시도)')
    hs = [js for op, js, t in fk.frames if op == 0]
    check(len(hs) == 1 and hs[0].get('v') == 1 and hs[0].get('client_id') == '123456789012345678', '핸드셰이크 {"v":1,"client_id"} (JDH_DISCORD_APP_ID)')
    a = fk.acts()[-1][0] if fk.acts() else {}
    act = a.get('args', {}).get('activity') or {}
    check(a.get('args', {}).get('pid') == p.pid, 'args.pid = Dev. 프로세스')
    check(act.get('details') == 'Editing main.jb' and act.get('state') == 'In MyGame', 'details / state: Editing main.jb · In MyGame')
    check(act.get('assets', {}).get('large_image') == 'jb' and act.get('assets', {}).get('large_text') == 'Jawbreaker', '큰 아이콘 jb · Jawbreaker')
    check(isinstance(act.get('timestamps', {}).get('start'), int) and abs(act['timestamps']['start'] - time.time()) < 60, '경과 시간 (timestamps.start = 프로젝트를 연 시각)')
    check(isinstance(a.get('nonce'), str) and a['nonce'], 'nonce')
    # 2) 탭을 빠르게 바꿈 → 마지막 것만 · 4 초 간격
    n0 = len(fk.acts())
    send('file /work/MyGame/a.c', 'file /work/MyGame/b.cpp', 'file /work/MyGame/weird "q"\\ttab\\nline 한글 😀.jb')
    wait(lambda: len(fk.acts()) > n0 and fk.acts()[-1][0]['args']['activity']['details'].startswith('Editing weird'), 8)
    acts = fk.acts(); a = acts[-1][0]['args']['activity']
    check(a['details'] == 'Editing weird "q"\ttab\nline 한글 😀.jb', 'JSON 이스케이프 (따옴표 · 탭 · 줄바꿈 · 한글 · 이모지) → 디스코드가 원래 글로 읽음 (받은 %r)' % a['details'])
    check(len(acts) - n0 <= 2, '빠른 탭 전환은 모아서 보냄 (보낸 수 %d)' % (len(acts) - n0))
    ts = [t for js, t in acts]; gaps = [b - a for a, b in zip(ts, ts[1:])]
    check(all(g >= 3.8 for g in gaps), 'SET_ACTIVITY 사이 4 초 이상 (가장 짧은 %.1f 초)' % (min(gaps) if gaps else 99))
    def last(): return fk.acts()[-1][0]['args']['activity']
    def step(cmds, cond, msg):
        n = len(fk.acts()); send(*cmds); ok = wait(lambda: len(fk.acts()) > n and cond(fk.acts()[-1][0]['args']['activity']), 8); check(ok, msg)
    step(['file /work/MyGame/notes.xyz'], lambda a: a['assets']['large_image'] == 'jaw' and a['details'] == 'Editing notes.xyz', '목록에 없는 확장자 → jaw 아이콘')
    step(['file /work/MyGame/tool.py'], lambda a: a['assets']['large_image'] == 'jaw' and a['assets']['large_text'] == 'Python', '.py → jaw 그림 · 이름 Python')
    step(['opt discord.file 0'], lambda a: a['details'] == 'Editing a Python file', '파일 이름 숨김 → Editing a Python file')
    step(['opt discord.project 0'], lambda a: a['state'] == 'In a project', '프로젝트 이름 숨김 → In a project')
    step(['opt discord.file 1', 'opt discord.project 1', 'run'], lambda a: a['details'] == 'Running MyGame', '실행 중 → Running MyGame')
    step(['runend'], lambda a: a['details'] == 'Editing tool.py', '실행이 끝나면 되돌림')
    step(['notab'], lambda a: a['assets']['large_image'] == 'jaw' and a['details'] == 'Idle', '탭 없음 → jaw · Idle')
    n = len(fk.acts()); send('opt discord.on 0')
    ok = wait(lambda: len(fk.acts()) > n and fk.acts()[-1][0]['args'].get('activity', 1) is None, 8); check(ok, '상태 표시 끔 → activity null')
    step(['opt discord.on 1', 'file /work/MyGame/main.jb'], lambda a: a['details'] == 'Editing main.jb', '다시 켬 → 카드가 돌아옴')
    # 3) 닫기 → activity null 을 보내고 연결을 닫음
    time.sleep(4.2); n = len(fk.acts()); send('close')
    try: out = p.communicate(timeout=10)[0]
    except subprocess.TimeoutExpired: p.kill(); out = ''
    check('host done' in out, 'Dev. 를 닫으면 플러그인이 멈춤 (스레드 끝남)')
    acts = fk.acts(); check(len(acts) > n and acts[-1][0]['args'].get('activity', 1) is None, '닫을 때 activity null (카드가 사라짐)')
    bads = [js for op, js, t in fk.frames if '__bad__' in js]; check(not bads, '모든 프레임이 올바른 JSON')
    fk.close(); shutil.rmtree(rt, ignore_errors=True)
    print('discord rpc ok' if not bad else 'discord rpc FAIL: %d' % len(bad))
    sys.exit(1 if bad else 0)
main()
