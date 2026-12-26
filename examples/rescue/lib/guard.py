"""감시 — 뒤에서 극절전으로 지키다가, 낯선 프로세스가 갑자기 암호 키를 만들거나 지킬 폴더를 잠그기 시작하면
안내하고 · 멈추고 · 통신을 끊고 · 메모리를 뜬 뒤 · 근거를 대조해 판정한다. 끝내기 · 격리는 그다음 (사람이 고름 · --yes 면 확실할 때만 바로).

  극절전: 가장 낮은 우선순위 (nice 19 · 입출력 idle / Windows 백그라운드 모드). 평소에는 잠들어 있다가
          리눅스는 커널 파일 알림 (fanotify) 이 오면 깸 — 누가 썼는지 (pid) 커널이 알려 줌. 프로세스 목록은 1 초에 한 번.
  키 생성 발각: 새로 뜬 낯선 프로세스 (설치된 프로그램 자리 밖) 의 메모리를 처음 1 분 동안 몇 번 · 지킬 폴더를 훑기 시작할 때 바로 살펴
          RSA 개인키 구조 (CryptoAPI · CNG 묶음 · DER · PEM — p × q = n 까지 맞춰 봄) 나 AES 키 펼침표가 생겼는지 봄.
          AES 키만으로는 잡지 않음 (브라우저도 늘 만듦) — 지킬 폴더에 쓰기 시작했을 때만.
  대조: 미끼 · 그 프로세스가 쓴 파일 (난수처럼 바뀜 · 새 확장자 · 몸값 글) · 수상한 명령줄 · 알려진 표식 · 연결한 곳.
  끝내기 전에 멈추고 메모리를 뜨는 까닭: 바로 끝내면 그 메모리의 키 (AES 키 · WannaCry 의 RSA 소수) 도 사라짐.
  격리는 지우는 대신 실행할 수 없게 바꿔 가둠 (복호화 도구를 만드는 데 표본이 필요할 수 있고, 잘못 잡았으면 되돌리게).

리눅스에서 시험함. Windows 쪽 (NtSuspendProcess · MiniDumpWriteDump · netsh 방화벽 · TerminateProcess) 은
같은 순서로 짰지만 이 저장소에서는 시험하지 못함 — 관리자 권한으로 실행해야 하고, 누가 썼는지 (pid) 는 쓰기 양으로 짐작함.
사용자 모드 프로그램이라 키를 만드는 그 순간을 가로채지는 못하고, 만들어진 키가 메모리에 나타난 뒤에 잡는다.
"""
import hashlib
import json
import os
import re
import shutil
import signal
import struct
import subprocess
import time
import zipfile

WIN = os.name == 'nt'
IOC = [(re.compile(p, re.I), w) for p, w in (
    (r'vssadmin(\.exe)?\s+.*delete\s+shadows', '그림자 복사본 지우기 (vssadmin)'),
    (r'wmic(\.exe)?\s+.*shadowcopy\s+delete', '그림자 복사본 지우기 (wmic)'),
    (r'Win32_ShadowCopy.*Delete|Remove-CimInstance.*ShadowCopy', '그림자 복사본 지우기 (PowerShell)'),
    (r'bcdedit(\.exe)?\s+.*recoveryenabled\s+no', '복구 모드 끄기 (bcdedit)'),
    (r'wbadmin(\.exe)?\s+.*delete\s+(catalog|systemstatebackup)', '백업 목록 지우기 (wbadmin)'),
    (r'cipher(\.exe)?\s+/w', '빈 공간 덮어쓰기 (cipher /w)'),
)]
INTERP = {'python', 'python3', 'pythonw', 'node', 'perl', 'ruby', 'php', 'java', 'javaw', 'bash', 'sh', 'dash', 'zsh',
          'powershell', 'pwsh', 'wscript', 'cscript', 'mshta', 'cmd', 'rundll32', 'regsvr32'}
SCRIPT = ('.py', '.pyw', '.js', '.jse', '.vbs', '.vbe', '.wsf', '.ps1', '.bat', '.cmd', '.hta', '.jar', '.pl', '.rb', '.php', '.sh', '.dll', '.exe', '.scr')
# 손대지 않는 것 (HANDS_DIR · HANDS_NAME): 게임 · 안티치트 (뱅가드 · EAC · BattlEye · 게임가드 · XIGNCODE) — 남의 메모리를 읽는 것은 치트와 같은 행동이라
#   안티치트가 Rescue 를 치트로 보거나 게임을 막을 수 있음 → 키 생성을 살피지 않고 (메모리를 읽지 않음) · 잡더라도 메모리는 뜨지 않음
HANDS_DIR = re.compile(r'[\\/](Riot Games|Riot Vanguard|steamapps|Steam|Epic Games|Battle\.net|Blizzard|Nexon|NCSOFT|Netmarble|Kakao ?Games|Smilegate|'
                       r'Pearl ?Abyss|NEOWIZ|Krafton|PUBG|Ubisoft|EA Games|Origin|Electronic Arts|GOG Galaxy|Hoyoverse|miHoYo|Roblox|Minecraft|'
                       r'EasyAntiCheat|BattlEye|nProtect|GameGuard|XIGNCODE|wellbia)[\\/]', re.I)
HANDS_NAME = re.compile(r'(^|[\\/])(vgc|vgtray|vgk|LeagueClient\w*|League of Legends|RiotClient\w*|VALORANT\w*|EasyAntiCheat\w*|BEService\w*|BEDaisy|'
                        r'GameMon\w*|GameGuard|npggNT|xhunter1|xxd-0\.xem|xcorona\w*)(\.exe|\.des)?$', re.I)
LAUNCHERS = {'winword', 'excel', 'powerpnt', 'outlook', 'acrord32', 'acrobat', 'hwp', 'chrome', 'msedge', 'firefox', 'whale', 'wscript',
             'cscript', 'mshta', 'powershell', 'pwsh', 'cmd', 'rundll32', 'regsvr32', 'soffice', 'thunderbird', 'evince', 'okular'}
TOR_PORTS = {9001, 9030, 9050, 9051, 9150}
MAGIC = b'RESCUE-QUARANTINE 1\n'          # 격리 파일 머리 — 그 뒤 메타 (JSON 한 줄) · 바이트를 뒤집은 본문 (실행 안 됨)


def _protected_dirs():
    if WIN:
        sr = os.environ.get('SystemRoot', r'C:\Windows')
        return [sr] + [os.environ.get(k, '') for k in ('ProgramFiles', 'ProgramFiles(x86)', 'ProgramW6432')]
    return ['/usr/', '/bin/', '/sbin/', '/lib', '/etc/', '/opt/', '/snap/', '/boot/']


def _under(path, dirs):
    if not path:
        return False
    p = os.path.normcase(os.path.realpath(path))
    for d in dirs:
        if d:
            d = os.path.normcase(os.path.realpath(d)).rstrip('\\/')
            if p == d or p.startswith(d + os.sep):
                return True
    return False


def _risky_place(path):
    """임시 · 내려받기 · 공용 쓰기 폴더 — 정상 프로그램은 잘 안 도는 자리"""
    p = (path or '').replace('\\', '/').lower()
    return any(x in p for x in ('/tmp/', '/dev/shm/', '/var/tmp/', '/downloads/', '/appdata/local/temp/', '/appdata/roaming/', '/programdata/', '/users/public/', '/$recycle.bin/'))


# ── 운영체제마다 ─────────────────────────────
class _Linux:
    tick = os.sysconf('SC_CLK_TCK') if hasattr(os, 'sysconf') else 100

    def signed(self, path):
        return False          # 리눅스 실행 파일에는 서명이 없음 — 꾸러미 자리 (/usr · /opt …) 로 가림

    def procs(self):
        out = {}
        boot = time.time() - float(open('/proc/uptime').read().split()[0])
        for d in os.listdir('/proc'):
            if not d.isdigit():
                continue
            pid = int(d)
            try:
                st = open('/proc/%d/stat' % pid).read()
                rest = st[st.rindex(')') + 2:].split()
                cmd = open('/proc/%d/cmdline' % pid, 'rb').read().split(b'\0')
                cmd = [c.decode('utf-8', 'replace') for c in cmd if c]
                try:
                    exe = os.readlink('/proc/%d/exe' % pid)
                except OSError:
                    exe = ''
                try:
                    io = dict(x.split(': ') for x in open('/proc/%d/io' % pid).read().splitlines())
                    w = int(io.get('wchar', 0))
                except (OSError, ValueError):
                    w = 0
                out[pid] = dict(pid=pid, ppid=int(rest[1]), name=st[st.index('(') + 1:st.rindex(')')], exe=exe, cmd=cmd,
                                start=boot + int(rest[19]) / self.tick, writes=w)
            except (OSError, ValueError, IndexError):
                continue
        return out

    def files(self, pid):
        out = set()
        try:
            for fd in os.listdir('/proc/%d/fd' % pid):
                try:
                    out.add(os.readlink('/proc/%d/fd/%s' % (pid, fd)))
                except OSError:
                    pass
        except OSError:
            pass
        return out

    def suspend(self, pid):
        os.kill(pid, signal.SIGSTOP)

    def resume(self, pid):
        os.kill(pid, signal.SIGCONT)

    def kill(self, pid):
        os.kill(pid, signal.SIGKILL)

    def dump(self, pid, path, cap=None):
        """쓸 수 있는 · 이름 없는 메모리 구역을 차례로 (힙 · 스택 · 익명) — 키는 여기에 있음 · cap 을 넘으면 ValueError"""
        n, regions = 0, []
        with open('/proc/%d/maps' % pid) as mp, open('/proc/%d/mem' % pid, 'rb', 0) as mem, open(path, 'xb') as out:
            for line in mp:
                w = line.split()
                a, z = (int(x, 16) for x in w[0].split('-'))
                name = w[5] if len(w) > 5 else ''
                if 'r' not in w[1] or name in ('[vvar]', '[vsyscall]', '[vdso]') or ('w' not in w[1] and name):
                    continue
                try:
                    mem.seek(a)
                    b = mem.read(z - a)
                except (OSError, ValueError, OverflowError):
                    continue
                if cap and n + len(b) > cap:
                    raise ValueError('너무 큼')
                out.write(b)
                regions.append('%x-%x %s %s' % (a, z, w[1], name))
                n += len(b)
        with open(path + '.txt', 'x', encoding='utf-8') as h:
            h.write('\n'.join(regions) + '\n')
        return n

    def low_power(self):
        try:
            os.nice(19)
        except OSError:
            pass
        try:                                         # 입출력도 idle (ioprio_set · x86_64 251)
            import ctypes
            ctypes.CDLL(None, use_errno=True).syscall(251, 1, 0, 3 << 13)
        except (OSError, AttributeError):
            pass
        return '우선순위 가장 낮음 (nice 19 · 입출력 idle)'

    def watch(self, folders):
        """fanotify — 지킬 폴더가 든 마운트 전체의 '쓰고 닫음' 을 pid 와 함께 받음 (root 필요) → fd · 못 하면 None"""
        import ctypes
        libc = ctypes.CDLL(None, use_errno=True)
        try:
            fd = libc.fanotify_init(0x1 | 0x2, os.O_RDONLY | getattr(os, 'O_LARGEFILE', 0))      # CLOEXEC · NONBLOCK
        except AttributeError:
            return None
        if fd < 0:
            return None
        libc.fanotify_mark.argtypes = [ctypes.c_int, ctypes.c_uint, ctypes.c_uint64, ctypes.c_int, ctypes.c_char_p]
        for f in folders:
            if libc.fanotify_mark(fd, 0x1 | 0x10, 0x8, -100, f.encode()) < 0:                  # ADD · MOUNT · CLOSE_WRITE
                os.close(fd)
                return None
        n = 0                                       # 폴더 훑기: 지킬 폴더 안 디렉터리마다 '열림' (목록 읽기) 알림 — 4000 곳까지
        for f in folders:
            for d, dirs, _ in os.walk(f):
                if n >= 4000:
                    break
                n += libc.fanotify_mark(fd, 0x1, 0x20 | 0x40000000, -100, d.encode()) == 0     # ADD · OPEN | ONDIR
        return fd

    def events(self, fd):
        """→ [(pid, 경로, 디렉터리를 열었나)]"""
        out = []
        while True:
            try:
                b = os.read(fd, 65536)
            except BlockingIOError:
                return out
            i = 0
            while i + 24 <= len(b):
                ln, _, _, _, mask, efd, pid = struct.unpack_from('<IBBHQii', b, i)
                if efd >= 0:
                    try:
                        out.append((pid, os.readlink('/proc/self/fd/%d' % efd), bool(mask & 0x20)))      # '열림' 은 디렉터리에만 걸어 둠 (커널이 ONDIR 비트를 늘 붙이지는 않음)
                    except OSError:
                        pass
                    os.close(efd)
                i += ln or 24

    def profile(self, pid):
        """그 프로세스가 하는 다른 일 → {window, cpu, threads} — 화면 라이브러리 (X11 · Wayland · GTK · Qt · SDL) 를 올렸나 · 쓴 CPU 초 · 스레드 수"""
        gui = ''
        try:
            with open('/proc/%d/maps' % pid) as h:
                for line in h:
                    m = re.search(r'lib(X11|xcb|wayland-client|gtk-[34]|Qt\dGui|Qt6Gui|SDL2)[^/]*\.so', line)
                    if m:
                        gui = m.group(1)
                        break
            st = open('/proc/%d/stat' % pid).read()
            rest = st[st.rindex(')') + 2:].split()
            cpu = (int(rest[11]) + int(rest[12])) / self.tick
            threads = int(rest[17])
        except (OSError, ValueError, IndexError):
            return dict(window='', cpu=0.0, threads=0)
        return dict(window=gui, cpu=cpu, threads=threads)

    def sockets(self, pid):
        """그 프로세스의 TCP 연결 → [(내 주소, 상대 주소)]"""
        inodes = set()
        for x in self.files(pid):
            if x.startswith('socket:['):
                inodes.add(x[8:-1])
        out = []
        for name in ('tcp', 'tcp6'):
            try:
                rows = open('/proc/net/' + name).read().splitlines()[1:]
            except OSError:
                continue
            for r in rows:
                w = r.split()
                if len(w) > 9 and w[9] in inodes and w[3] == '01':                 # ESTABLISHED
                    out.append((_addr(w[1]), _addr(w[2])))
        return out

    def cut(self, pid):
        """그 프로세스의 연결을 끊음 — 그 소켓을 빌려 와 (pidfd_getfd · 리눅스 5.6+) 양쪽을 닫음 (상대에게 FIN)
           멈춰 있으니 다시 열지도 못함"""
        import ctypes
        import socket
        conns = self.sockets(pid)
        if conns:
            libc = ctypes.CDLL(None, use_errno=True)
            pfd = libc.syscall(434, pid, 0)                     # pidfd_open
            if pfd >= 0:
                try:
                    for fd in os.listdir('/proc/%d/fd' % pid):
                        try:
                            if not os.readlink('/proc/%d/fd/%s' % (pid, fd)).startswith('socket:['):
                                continue
                        except OSError:
                            continue
                        mine = libc.syscall(438, pfd, int(fd), 0)    # pidfd_getfd
                        if mine < 0:
                            continue
                        s = socket.socket(fileno=mine)
                        try:
                            if s.type == socket.SOCK_STREAM:
                                s.shutdown(socket.SHUT_RDWR)
                        except OSError:
                            pass
                        finally:
                            s.close()
                finally:
                    os.close(pfd)
        left = self.sockets(pid)
        if not conns:
            return True, '연결 없음'
        if not left:
            return True, '연결 %d 개를 끊음 (%s)' % (len(conns), ', '.join(z for _, z in conns[:3]))
        return False, '연결 %d 개를 끊지 못함 (%s) — 멈춰 있어 보내지는 못하고, 끝내면 끊김' % (len(left), ', '.join(z for _, z in left[:3]))

    def block(self, exe):
        return False, '프로그램별 방화벽은 리눅스에 없음 (멈춰 있어 보내지 못함 · 기계 전체는 --isolate)'

    def unblock(self, exe):
        return True, ''

    def isolate(self, on=True):
        if not shutil.which('iptables'):
            return False, 'iptables 가 없음 — 랜선 · Wi-Fi 를 직접 끊으세요'
        cmds = [['iptables', '-I' if on else '-D', ch, '1' if on else None, '!', '-o' if ch == 'OUTPUT' else '-i', 'lo', '-j', 'DROP'] for ch in ('OUTPUT', 'INPUT')]
        for c in cmds:
            r = subprocess.run([x for x in c if x], capture_output=True, text=True)
            if r.returncode:
                return False, '기계 전체 끊기 실패 (%s) — 관리자 (root) 로 실행하거나 랜선을 직접 끊으세요' % r.stderr.strip()[:80]
        return True, '기계 전체의 통신을 끊음 (lo 만 남김)' if on else '통신을 되살림'


def _hands_off(d):
    """게임 · 안티치트 프로세스인가 — 게임 설치 폴더 (임시 · 내려받기 자리가 아닌) 에서 돌거나, 이름이 맞고 서명도 맞을 때
       이름만으로는 빼 주지 않음 (랜섬웨어가 vgc.exe 로 이름만 바꿀 수 있음)"""
    paths = [x for x in (d.get('exe'), d.get('target')) if x]
    if any(HANDS_DIR.search(x) and not _risky_place(x) for x in paths):
        return True
    return any(HANDS_NAME.search(x) for x in paths + [d.get('name') or '']) and bool(d.get('exe')) and os_().signed(d['exe'])


def _addr(h):
    """/proc/net/tcp 의 '0100007F:1F90' → '127.0.0.1:8080'"""
    ip, port = h.split(':')
    raw = bytes.fromhex(ip)
    if len(raw) == 4:
        host = '.'.join(str(x) for x in raw[::-1])
    else:
        import ipaddress
        host = str(ipaddress.IPv6Address(b''.join(raw[i:i + 4][::-1] for i in range(0, 16, 4))))
    return '%s:%d' % (host, int(port, 16))


class _Windows:      # 시험하지 못함 — 관리자 권한 필요
    def __init__(self):
        import ctypes
        from ctypes import wintypes as W
        self.c, self.W = ctypes, W
        self.k32, self.nt = ctypes.WinDLL('kernel32', use_last_error=True), ctypes.WinDLL('ntdll')
        self.k32.OpenProcess.restype = W.HANDLE
        self.k32.CreateToolhelp32Snapshot.restype = W.HANDLE

    def _open(self, pid, access):
        h = self.k32.OpenProcess(access, False, pid)
        if not h:
            raise OSError('프로세스를 열 수 없음 (pid %d · 오류 %d) — 관리자로 실행하세요' % (pid, self.c.get_last_error()))
        return h

    def procs(self):
        c, W = self.c, self.W

        class PE(c.Structure):
            _fields_ = [('dwSize', W.DWORD), ('cntUsage', W.DWORD), ('th32ProcessID', W.DWORD), ('th32DefaultHeapID', c.c_void_p),
                        ('th32ModuleID', W.DWORD), ('cntThreads', W.DWORD), ('th32ParentProcessID', W.DWORD), ('pcPriClassBase', W.LONG),
                        ('dwFlags', W.DWORD), ('szExeFile', W.WCHAR * 260)]

        class IO(c.Structure):
            _fields_ = [(n, c.c_ulonglong) for n in ('r', 'w', 'o', 'rb', 'wb', 'ob')]
        snap, e, out = self.k32.CreateToolhelp32Snapshot(2, 0), PE(), {}
        e.dwSize = c.sizeof(PE)
        ok = self.k32.Process32FirstW(snap, c.byref(e))
        while ok:
            pid = e.th32ProcessID
            d = dict(pid=pid, ppid=e.th32ParentProcessID, name=e.szExeFile, exe='', cmd=[], start=0.0, writes=0)
            h = self.k32.OpenProcess(0x1000, False, pid)           # PROCESS_QUERY_LIMITED_INFORMATION
            if h:
                buf, n = c.create_unicode_buffer(32768), W.DWORD(32768)
                if self.k32.QueryFullProcessImageNameW(h, 0, buf, c.byref(n)):
                    d['exe'] = buf.value
                io = IO()
                if self.k32.GetProcessIoCounters(h, c.byref(io)):
                    d['writes'] = io.wb
                t = [W.FILETIME() for _ in range(4)]
                if self.k32.GetProcessTimes(h, *[c.byref(x) for x in t]):
                    d['start'] = ((t[0].dwHighDateTime << 32 | t[0].dwLowDateTime) - 116444736000000000) / 1e7
                self.k32.CloseHandle(h)
            out[pid] = d
            ok = self.k32.Process32NextW(snap, c.byref(e))
        self.k32.CloseHandle(snap)
        return out

    def cmdlines(self):
        """명령줄은 PowerShell 로 한 번에 (경보 때만 · 1 초쯤)"""
        try:
            r = subprocess.run(['powershell', '-NoProfile', '-Command', 'Get-CimInstance Win32_Process | Select-Object ProcessId,CommandLine | ConvertTo-Json -Compress'],
                               capture_output=True, text=True, timeout=20)
            return {x['ProcessId']: x['CommandLine'] or '' for x in json.loads(r.stdout or '[]')}
        except (OSError, ValueError, subprocess.SubprocessError):
            return {}

    def low_power(self):
        self.k32.SetPriorityClass(self.k32.GetCurrentProcess(), 0x00100000)        # PROCESS_MODE_BACKGROUND_BEGIN (CPU · 입출력 · 메모리 우선순위를 낮춤)
        return 'Windows 백그라운드 모드'

    def watch(self, folders):
        return None           # 누가 썼는지 알려 주는 알림이 없음 (ETW 는 아직) — 미끼 살피기 · 쓰기 양으로

    def events(self, fd):
        return []

    def profile(self, pid):
        """보이는 창이 있나 (EnumWindows) · CPU 초"""
        c, W = self.c, self.W
        u32, found = c.WinDLL('user32'), []
        proto = c.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)

        def each(h, _):
            p = W.DWORD()
            u32.GetWindowThreadProcessId(h, c.byref(p))
            if p.value == pid and u32.IsWindowVisible(h):
                found.append(h)
            return True
        u32.EnumWindows(proto(each), 0)
        cpu = 0.0
        try:
            h = self._open(pid, 0x1000)
            t = [W.FILETIME() for _ in range(4)]
            if self.k32.GetProcessTimes(h, *[c.byref(x) for x in t]):
                cpu = sum((x.dwHighDateTime << 32 | x.dwLowDateTime) for x in t[2:]) / 1e7
            self.k32.CloseHandle(h)
        except OSError:
            pass
        return dict(window='창 %d 개' % len(found) if found else '', cpu=cpu, threads=0)

    def sockets(self, pid):
        try:
            r = subprocess.run(['netstat', '-ano', '-p', 'TCP'], capture_output=True, text=True, timeout=10)
        except (OSError, subprocess.SubprocessError):
            return []
        return [(w[1], w[2]) for w in (l.split() for l in r.stdout.splitlines()) if len(w) >= 5 and w[-1] == str(pid) and w[3] == 'ESTABLISHED']

    def cut(self, pid):
        conns = self.sockets(pid)
        return True, ('연결 %d 개 (%s) — 방화벽 규칙으로 막음' % (len(conns), ', '.join(z for _, z in conns[:3]))) if conns else '연결 없음'

    def files(self, pid):
        return set()          # 열린 파일 목록은 Windows 에서 얻기 어려움 — 쓰기 양 · 명령줄 · 자리로 가림

    def signed(self, path, _memo={}):
        """Authenticode 서명이 맞는 실행 파일인가 (WinVerifyTrust · 인터넷으로 폐기 확인은 하지 않음) — 은행 보안 · 백신 · 정상 앱"""
        try:
            key = (path, os.path.getmtime(path))
        except OSError:
            return False
        if key in _memo:
            return _memo[key]
        c, W = self.c, self.W

        class GUID(c.Structure):
            _fields_ = [('a', W.DWORD), ('b', W.WORD), ('c', W.WORD), ('d', c.c_ubyte * 8)]

        class FILEINFO(c.Structure):
            _fields_ = [('cb', W.DWORD), ('path', W.LPCWSTR), ('h', W.HANDLE), ('known', c.POINTER(GUID))]

        class DATA(c.Structure):
            _fields_ = [('cb', W.DWORD), ('policy', c.c_void_p), ('sip', c.c_void_p), ('ui', W.DWORD), ('revoke', W.DWORD),
                        ('union', W.DWORD), ('file', c.POINTER(FILEINFO)), ('state', W.DWORD), ('hstate', W.HANDLE),
                        ('url', W.LPWSTR), ('prov', W.DWORD), ('ctx', W.DWORD), ('settings', c.c_void_p)]
        act = GUID(0x00AAC56B, 0xCD44, 0x11d0, (c.c_ubyte * 8)(0x8C, 0xC2, 0x00, 0xC0, 0x4F, 0xC2, 0x95, 0xEE))     # WINTRUST_ACTION_GENERIC_VERIFY_V2
        fi = FILEINFO(c.sizeof(FILEINFO), path, None, None)
        d = DATA(c.sizeof(DATA), None, None, 2, 0, 1, c.pointer(fi), 1, None, None, 0x1000, 0, None)     # UI 없음 · 폐기 확인 없음 · 파일 · 검사 · 캐시만
        wt = c.WinDLL('wintrust')
        ok = wt.WinVerifyTrust(None, c.byref(act), c.byref(d)) == 0
        d.state = 2                                                                    # 닫기
        wt.WinVerifyTrust(None, c.byref(act), c.byref(d))
        _memo[key] = ok
        return ok

    def _nt(self, pid, fn):
        h = self._open(pid, 0x0800)           # PROCESS_SUSPEND_RESUME
        try:
            if getattr(self.nt, fn)(self.W.HANDLE(h)):
                raise OSError('%s 실패 (pid %d)' % (fn, pid))
        finally:
            self.k32.CloseHandle(h)

    def suspend(self, pid):
        self._nt(pid, 'NtSuspendProcess')

    def resume(self, pid):
        self._nt(pid, 'NtResumeProcess')

    def kill(self, pid):
        h = self._open(pid, 0x0001)           # PROCESS_TERMINATE
        try:
            if not self.k32.TerminateProcess(h, 1):
                raise OSError('끝내기 실패 (pid %d)' % pid)
        finally:
            self.k32.CloseHandle(h)

    def dump(self, pid, path, cap=None):
        import msvcrt
        dbg = self.c.WinDLL('dbghelp')
        h = self._open(pid, 0x0400 | 0x0010)  # QUERY_INFORMATION · VM_READ
        try:
            with open(path, 'xb') as f:
                if not dbg.MiniDumpWriteDump(self.W.HANDLE(h), pid, self.W.HANDLE(msvcrt.get_osfhandle(f.fileno())), 2, None, None, None):     # MiniDumpWithFullMemory
                    raise OSError('메모리 뜨기 실패 (pid %d · 오류 %d)' % (pid, self.c.get_last_error()))
        finally:
            self.k32.CloseHandle(h)
        return os.path.getsize(path)

    def _netsh(self, *a):
        r = subprocess.run(['netsh', 'advfirewall', 'firewall'] + list(a), capture_output=True, text=True)
        return r.returncode == 0, (r.stdout + r.stderr).strip()[:120]

    def block(self, exe):
        name = 'Rescue 차단 ' + hashlib.sha256(exe.lower().encode()).hexdigest()[:8]
        ok = all(self._netsh('add', 'rule', 'name=' + name, 'dir=' + d, 'action=block', 'program=' + exe, 'enable=yes')[0] for d in ('out', 'in'))
        return ok, ('방화벽 규칙 「%s」 로 %s 의 들고 나는 통신을 막음' % (name, exe)) if ok else '방화벽 규칙을 넣지 못함 — 관리자로 실행하세요'

    def unblock(self, exe):
        return self._netsh('delete', 'rule', 'name=Rescue 차단 ' + hashlib.sha256(exe.lower().encode()).hexdigest()[:8])

    def isolate(self, on=True):
        r = subprocess.run(['netsh', 'advfirewall', 'set', 'allprofiles', 'firewallpolicy', 'blockinbound,' + ('blockoutbound' if on else 'allowoutbound')], capture_output=True, text=True)
        return r.returncode == 0, ('기계 전체의 통신을 끊음' if on else '통신을 되살림') if r.returncode == 0 else '방화벽 정책을 바꾸지 못함 — 관리자로 실행하세요'


OS = None


def os_():
    global OS
    if OS is None:
        OS = _Windows() if WIN else _Linux()
    return OS


# ── 격리 ─────────────────────────────
def quarantine(path, box, why):
    """실행 파일을 box 로 옮겨 실행할 수 없게 (바이트를 뒤집고 머리를 붙임) → 격리 파일 자리"""
    with open(path, 'rb') as h:
        b = h.read()
    sha = hashlib.sha256(b).hexdigest()
    os.makedirs(box, exist_ok=True)
    q = os.path.join(box, sha[:16] + '.격리')
    meta = dict(path=os.path.abspath(path), sha256=sha, size=len(b), time=time.strftime('%Y-%m-%d %H:%M:%S'), why=why)
    if not os.path.exists(q):
        with open(q, 'xb') as h:
            h.write(MAGIC + json.dumps(meta, ensure_ascii=False).encode() + b'\n' + bytes(x ^ 0xff for x in b))
    with open(q, 'rb') as h:                         # 제대로 썼는지 확인한 뒤에 원래 것을 지움
        h.readline(), h.readline()
        ok = hashlib.sha256(bytes(x ^ 0xff for x in h.read())).hexdigest() == sha
    if not ok:
        raise OSError('격리 파일을 확인하지 못해 원래 파일을 두었음: ' + path)
    os.remove(path)
    return q


def restore(q):
    """잘못 잡았을 때 — 격리 파일을 원래 자리로"""
    with open(q, 'rb') as h:
        if h.readline() != MAGIC:
            raise ValueError('격리 파일이 아님: ' + q)
        meta = json.loads(h.readline())
        b = bytes(x ^ 0xff for x in h.read())
    if hashlib.sha256(b).hexdigest() != meta['sha256']:
        raise ValueError('격리 파일이 깨졌음: ' + q)
    with open(meta['path'], 'xb') as h:
        h.write(b)
    os.remove(q)
    return meta['path']


# ── 미끼 ─────────────────────────────
def _bait_bytes(ext):
    if ext == '.docx':
        import io
        m = io.BytesIO()
        with zipfile.ZipFile(m, 'w') as z:
            z.writestr('[Content_Types].xml', '<?xml version="1.0"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"/>')
            z.writestr('word/document.xml', '<w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"><w:body><w:p><w:r><w:t>2024 결산 보고서</w:t></w:r></w:p></w:body></w:document>')
        return m.getvalue()
    if ext == '.jpg':
        import base64                                # 48 × 32 짜리 진짜 JPEG (잠겼다 풀린 뒤에도 구조 검사가 통하게)
        return base64.b64decode('/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAAoHBwgHBgoICAgLCgoLDhgQDg0NDh0VFhEYIx8lJCIfIiEmKzcvJik0KSEiMEEx'
                                'NDk7Pj4+JS5ESUM8SDc9Pjv/2wBDAQoLCw4NDhwQEBw7KCIoOzs7Ozs7Ozs7Ozs7Ozs7Ozs7Ozs7Ozs7Ozs7Ozs7Ozs7Ozs7'
                                'Ozs7Ozs7Ozs7Ozs7Ozv/wAARCAAgADADASIAAhEBAxEB/8QAHwAAAQUBAQEBAQEAAAAAAAAAAAECAwQFBgcICQoL/8QAtRAA'
                                'AgEDAwIEAwUFBAQAAAF9AQIDAAQRBRIhMUEGE1FhByJxFDKBkaEII0KxwRVS0fAkM2JyggkKFhcYGRolJicoKSo0NTY3ODk6'
                                'Q0RFRkdISUpTVFVWV1hZWmNkZWZnaGlqc3R1dnd4eXqDhIWGh4iJipKTlJWWl5iZmqKjpKWmp6ipqrKztLW2t7i5usLDxMXG'
                                'x8jJytLT1NXW19jZ2uHi4+Tl5ufo6erx8vP09fb3+Pn6/8QAHwEAAwEBAQEBAQEBAQAAAAAAAAECAwQFBgcICQoL/8QAtREA'
                                'AgECBAQDBAcFBAQAAQJ3AAECAxEEBSExBhJBUQdhcRMiMoEIFEKRobHBCSMzUvAVYnLRChYkNOEl8RcYGRomJygpKjU2Nzg5'
                                'OkNERUZHSElKU1RVVldYWVpjZGVmZ2hpanN0dXZ3eHl6goOEhYaHiImKkpOUlZaXmJmaoqOkpaanqKmqsrO0tba3uLm6wsPE'
                                'xcbHyMnK0tPU1dbX2Nna4uPk5ebn6Onq8vP09fb3+Pn6/9oADAMBAAIRAxEAPwDzaOz9qsx2ftWrHZ+1WY7P2r3p4k4sPizL'
                                'js/arMdn7Vqx2ftVmOz9q5J4k+gw+LMuOz9qsx2ftWrHZ+1Wo7P2rlniT6DD4szY7P2qzHZ+1asdn7VZjs/auKeJPxTD4sy4'
                                '7P2qzHZ+1asdn7Vajs/auWeJPoMPizKjs/arUdn7VqR2ftVqOz9q5J4k+gw+LP/Z')
    return ('계좌 · 연락처 정리\n' + '\n'.join('%03d 김OO 010-0000-%04d' % (i, i) for i in range(300))).encode()




MAGICS = (b'%PDF', b'PK\x03\x04', b'\xd0\xcf\x11\xe0', b'\x89PNG', b'\xff\xd8\xff', b'GIF8', b'RIFF', b'ID3', b'7z\xbc\xaf', b'Rar!', b'\x1f\x8b',
          b'SQLite format 3', b'MZ', b'\x7fELF', b'%!PS', b'{\\rtf', b'<?xml', b'BM', b'OggS', b'fLaC', b'II*\x00', b'MM\x00*', b'HWP Document', b'\x00\x00\x00\x0cjP')
DOCEXT = {'.pdf', '.doc', '.docx', '.xls', '.xlsx', '.ppt', '.pptx', '.hwp', '.hwpx', '.txt', '.csv', '.rtf', '.odt', '.jpg', '.jpeg', '.png', '.gif',
          '.bmp', '.tif', '.tiff', '.heic', '.mp3', '.wav', '.mp4', '.mov', '.avi', '.mkv', '.zip', '.7z', '.rar', '.db', '.sqlite', '.psd', '.ai', '.dwg'}


def _kind(path):
    """파일 앞 512 바이트로 본 형식 → 'known' (알려진 머리글) · 'text' · 'random' (이미 난수 같음 — 금고 · 암호화된 저장 파일) · 'binary' · '' (못 읽음)"""
    try:
        with open(path, 'rb') as h:
            b = h.read(512)
    except OSError:
        return ''
    if not b:
        return 'binary'
    if b.startswith(MAGICS) or b[4:8] == b'ftyp':
        return 'known'
    try:
        t = b.decode('utf-8')
        if sum(c.isprintable() or c in '\r\n\t' for c in t) > 0.95 * len(t):
            return 'text'
    except UnicodeDecodeError:
        pass
    import math
    c = [0] * 256
    for x in b:
        c[x] += 1
    e = -sum(v / len(b) * math.log2(v / len(b)) for v in c if v)
    return 'random' if len(b) >= 256 and e > 7.0 else 'binary'


def _sha256(path):
    import hashlib
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for blk in iter(lambda: f.read(1 << 20), b''):
            h.update(blk)
    return h.hexdigest()


def _squeezed(path):
    """원래 압축된 형식 (zip · jpg · png · mp4 …) 이 머리글 그대로면 고엔트로피여도 잠긴 것이 아님"""
    try:
        with open(path, 'rb') as h:
            hd = h.read(12)
    except OSError:
        return False
    return hd.startswith((b'PK\x03\x04', b'\xff\xd8\xff', b'\x89PNG', b'7z\xbc\xaf', b'Rar!', b'\x1f\x8b', b'%PDF', b'OggS', b'fLaC', b'ID3', b'RIFF')) or hd[4:8] == b'ftyp'


def _locked(path):
    """잠긴 것 같음 — 앞 4 KB 가 난수 수준 (앞부분만 잠그는 꼴도) 이고 원래 압축 형식의 머리글이 아님"""
    try:
        n = os.path.getsize(path)
    except OSError:
        return False
    return n >= 512 and not _squeezed(path) and _entropy(path, 4096) > (7.6 if n >= 4096 else 6.9)     # 짧으면 난수라도 엔트로피 추정이 낮게 나옴


def _entropy(path, n=65536):
    import math
    try:
        with open(path, 'rb') as h:
            b = h.read(n)
    except OSError:
        return 0.0
    if not b:
        return 0.0
    c = [0] * 256
    for x in b:
        c[x] += 1
    return -sum(v / len(b) * math.log2(v / len(b)) for v in c if v)


class Guard:
    """폴더들을 지킴 — 명령줄은 wait() · tick() 을 되풀이 (알림이 없으면 잠듦) · JAW 화면은 장면 고리에서 tick()"""
    BAIT = ('!0000_미끼_건드리지_마세요%s', 'zzzz_미끼_건드리지_마세요%s')
    AGES = (1, 3, 8, 20, 45)          # 새로 뜬 낯선 프로세스의 메모리를 살필 때 (뜬 뒤 초)

    def __init__(self, folders, out, auto=False, isolate=False, notify=None):
        self.folders = [os.path.realpath(f) for f in folders]      # 커널 알림은 실제 경로로 옴 (심볼릭 링크 · 연결 폴더)
        self.out, self.auto, self.isolate_on = os.path.realpath(out), auto, isolate
        for f in self.folders:
            if not os.path.isdir(f):
                raise ValueError('폴더가 없습니다: ' + f)
            if _under(self.out, [f]):
                raise ValueError('덤프 · 격리 폴더는 지킬 폴더 밖이어야 합니다')
        os.makedirs(self.out, exist_ok=True)
        self.os, self.baits, self.events, self.caught, self.me = os_(), {}, [], {}, {os.getpid()}
        self.notify = notify or (lambda msg: None)
        self.fan, self.seen, self.wrote, self.known, self.last = None, {}, {}, set(), {}
        self.t_list, self.mode, self.power, self.alarm = 0.0, '', '', ''
        self.trust = {}                                     # 사람이 '앞으로 믿음' 을 고른 프로그램: 경로 → SHA-256 (파일이 바뀌면 더는 믿지 않음)
        try:
            with open(os.path.join(self.out, '믿는-프로그램.txt'), encoding='utf-8') as h:
                for x in h:
                    w = x.rstrip('\n').split('\t', 1)
                    if len(w) == 2 and w[1]:
                        self.trust[w[1]] = w[0]
        except OSError:
            pass
        self.index, self.kinds, self._walk, self._walked = {}, {}, None, 0.0    # 지킬 폴더 파일의 원래 형식 (켤 때 조금씩 훑음)
        self.told, self.listed, self.watching = set(), {}, {}

    def log(self, what, **kw):
        e = dict(time=time.strftime('%H:%M:%S'), what=what, **kw)
        self.events.append(e)
        with open(os.path.join(self.out, 'guard-log.txt'), 'a', encoding='utf-8') as h:
            h.write(json.dumps(e, ensure_ascii=False, default=str) + '\n')
        return e

    # 시작 · 끝 ----
    def start(self, low_power=True):
        self.power = self.os.low_power() if low_power else ''
        procs = self.os.procs()
        p = os.getpid()
        while p in procs and p > 1:                 # 나와 내 윗대는 건드리지 않음
            self.me.add(p)
            p = procs[p]['ppid']
        for f in self.folders:
            for pat in self.BAIT:
                for ext in ('.docx', '.jpg', '.txt'):
                    path = os.path.join(f, pat % ext)
                    if not os.path.exists(path):
                        with open(path, 'xb') as h:
                            h.write(_bait_bytes(ext))
                    st = os.stat(path)
                    self.baits[path] = (st.st_size, st.st_mtime_ns)
                    if WIN:
                        subprocess.run(['attrib', '+h', path], capture_output=True)
        self.fan = self.os.watch(self.folders) if self.folders else None
        self.mode = '파일 알림 (fanotify · 누가 썼는지 커널이 알려 줌)' if self.fan is not None else '미끼 살피기 · 쓰기 양 (누가 썼는지는 짐작)'
        self.known, self.last, self.t_list = set(procs), {pid: d['writes'] for pid, d in procs.items()}, time.time()
        self.log('시작', folders=self.folders, baits=len(self.baits), mode=self.mode, power=self.power)

    def stop(self):
        for path, (size, mt) in self.baits.items():          # 건드리지 않은 미끼만 치움 (바뀐 것은 증거로 둠)
            try:
                st = os.stat(path)
                if st.st_size == size and st.st_mtime_ns == mt:
                    os.remove(path)
            except OSError:
                pass
        if self.fan is not None:
            os.close(self.fan)
            self.fan = None
        self.log('끝')

    def _drain(self):
        """커널 알림을 비움 → 새로 쓴 [(pid, 경로)] · 디렉터리 열기는 훑기로 적음"""
        out = []
        for pid, path, isdir in self.os.events(self.fan) if self.fan is not None else []:
            if pid in self.me or not self._inside(path):
                continue
            if isdir:                                          # 지킬 폴더 안 디렉터리 목록을 읽음 (훑기)
                self.listed.setdefault(pid, set()).add(path)
            else:
                self.wrote.setdefault(pid, []).append(path)
                out.append((pid, path))
        return out

    def _trusted(self, t, _memo={}):
        if t not in self.trust:
            return False
        try:
            key = (t, os.path.getmtime(t), os.path.getsize(t))
        except OSError:
            return False
        if key not in _memo:
            _memo[key] = _sha256(t)
        return _memo[key] == self.trust[t]

    def _index_step(self, budget=0.008):
        """지킬 폴더 파일의 원래 형식을 조금씩 적어 둠 (한 번에 8 ms · 30 만 개까지 · 다 훑으면 1 분 뒤 새 파일만 다시)"""
        if self._walk is None or (self._walk == () and time.time() - self._walked > 60):
            def walk():
                for f in self.folders:
                    for d, dirs, names in os.walk(f):
                        for n in names:
                            yield os.path.join(d, n)
            self._walk = walk()
        if self._walk == ():
            return
        until = time.perf_counter() + budget
        for p in self._walk:
            if p not in self.index:
                self.index[p] = _kind(p)
            if len(self.index) >= 300000 or time.perf_counter() > until:
                return
        self._walk, self._walked = (), time.time()

    def _now(self, w):
        """쓴 뒤 이름이 바뀌었으면 (원래이름 + '.확장자') 지금 이름"""
        if os.path.exists(w):
            return w
        d, n = os.path.split(w)
        try:
            return next((os.path.join(d, x) for x in os.listdir(d) if x.startswith(n + '.')), '')
        except OSError:
            return ''

    def destroyed(self, pid):
        """그 프로세스가 원래 형식을 지운 파일 → [(경로, 원래 형식)] — PDF · 문서 · 사진 · 글이 난수로 바뀜
           원래도 난수 같던 파일 (금고 · 암호화된 저장 파일) 을 다시 쓰는 것 · 새 파일을 만드는 것은 넣지 않음"""
        out, seen = [], set()
        for w in dict.fromkeys(self.wrote.get(pid, [])):
            cur = self._now(w)
            if not cur or cur in seen:
                continue
            seen.add(cur)
            base, ext = os.path.splitext(w)
            orig = w if w in self.index else base if base in self.index else ''
            kind = self.index.get(orig, '')
            if not orig:                                      # 아직 훑지 못한 곳: 이름으로 짐작 (원래이름.pdf.새확장자)
                e2 = os.path.splitext(base)[1].lower()
                if e2 in DOCEXT and ext.lower() not in DOCEXT:
                    orig, kind = base, 'known'
            if kind in ('known', 'text', 'binary') and _locked(cur):
                out.append((cur, (os.path.splitext(orig)[1].lower() or kind).lstrip('.')))
        return out

    def wait(self, timeout=1.0):
        """알림이 오거나 timeout 까지 잠듦 — 일이 없으면 CPU 를 쓰지 않음"""
        if self.fan is not None:
            import select
            select.select([self.fan], [], [], timeout)
        else:
            time.sleep(timeout)

    # 살피기 ----
    def _inside(self, path):
        return _under(path, self.folders)

    def _touched(self):
        hit = []
        for path, (size, mt) in self.baits.items():
            try:
                st = os.stat(path)
                if st.st_size != size or st.st_mtime_ns != mt:
                    hit.append(path)
            except FileNotFoundError:
                hit.append(path)
        return hit

    def _stranger(self, d):
        """설치된 프로그램 자리 밖에서 도는 것 (해석기면 그 스크립트 · 글로 준 코드)"""
        t = self._target(d)
        if t and (self._trusted(t) or self.os.signed(t)):     # 믿기로 한 것 · 서명이 맞는 것 (은행 보안 · 백신 · 정상 앱) 은 키를 만들어도 살피지 않음
            return False
        if _hands_off(dict(d, target=t)):                      # 게임 · 안티치트 — 메모리를 읽지 않음
            return False
        return (d['pid'] not in self.me and d['pid'] > 4 and (not t or not _under(t, _protected_dirs()))
                and not (not t and not os.path.basename(d['exe'] or '').lower().rstrip('0123456789.').replace('.exe', '') in INTERP))

    def _target(self, d):
        """격리할 파일 — 스크립트를 돌리는 해석기면 그 스크립트 · 아니면 실행 파일"""
        base = os.path.basename(d['exe'] or d['name']).lower()
        base = re.sub(r'[\d.]+$', '', re.sub(r'\.exe$', '', base)) or base
        if base in INTERP or base.rstrip('w') in INTERP:
            args = d['cmd'][1:]
            if any(a in ('-c', '-m', '-e', '-E', '/c', '/C', '-Command', '-EncodedCommand') for a in args):
                return ''                                    # 글로 준 코드 — 격리할 파일이 없음
            a = next((a for a in args if not a.startswith(('-', '/')) or os.path.isfile(a)), '')     # 첫 위치 인자 = 스크립트
            if a and os.path.isfile(a) and a.lower().endswith(SCRIPT) and not _under(a, self.folders) and not _under(a, _protected_dirs()):
                return os.path.abspath(a)
            return ''
        return d['exe']

    def keys(self, pid, aes_too=True):
        """그 프로세스 메모리의 암호 키 → (AES 키 [16 진수], RSA 개인키 [{bits, kind}], 타원 곡선 키 쌍 [{curve, kind}]) · 못 읽으면 None"""
        import engine
        import rsakey
        base = '/dev/shm' if os.path.isdir('/dev/shm') and os.access('/dev/shm', os.W_OK) else self.out
        tmp = os.path.join(base, '.rescue-peek-%d-%d' % (pid, time.time() * 1000))
        try:
            self.os.dump(pid, tmp, 256 << 20)            # 256 MB 넘는 큰 프로그램은 살피지 않음 (쓰기로 잡음)
            rsa = rsakey.private_in_dump(tmp)               # 싼 것부터 (RSA 0.04 초 → 타원 곡선 → AES) · 찾으면 바로
            ec = [] if rsa else rsakey.ec_in_dump(tmp)
            aes = []
            if aes_too and not rsa and not ec:
                for _, aes in engine.keys_from_dump(tmp):
                    pass
            return aes, rsa, ec
        except (OSError, ValueError):
            return None
        finally:
            for x in (tmp, tmp + '.txt'):
                if os.path.exists(x):
                    os.remove(x)

    def tick(self):
        """한 번 살핌 → 새로 잡은 것 [dict] (없으면 [])"""
        now, why = time.time(), {}
        self._index_step()
        for pid, path in self._drain():
            if path in self.baits:
                why.setdefault(pid, []).append('미끼를 바꿈 (%s)' % os.path.basename(path))
        for pid in list(self.watching):                         # 의심 낮음이라 지켜보며 다시 돌린 것 — 형식을 하나라도 지우면 바로
            if pid not in self.caught:
                gone = self.destroyed(pid)
                if gone:
                    why.setdefault(pid, []).append('지켜보던 중 파일 형식을 지움 (%s)' % os.path.basename(gone[0][0]))
                    del self.watching[pid]
        hit = self._touched()
        procs = None
        if now - self.t_list >= 1.0 or hit or why:
            procs, self.t_list = self.os.procs(), now
            for pid, d in procs.items():
                if pid not in self.known:
                    self.known.add(pid)
                    if self._stranger(d):
                        self.seen[pid] = dict(start=d['start'] or now, done=0, aes=0)
                        cmd = ' '.join(d['cmd'])
                        for rx, w in IOC:
                            if rx.search(cmd):
                                why.setdefault(pid, []).append(w)
            for pid in [p for p in self.seen if p not in procs]:
                del self.seen[pid]
        if hit and not self.alarm:
            self.alarm = '미끼가 바뀜: ' + os.path.basename(hit[0])
            self.log('경보', baits=hit)
        if hit and self.fan is None and procs:                 # 누가 썼는지 모를 때: 쓰기 양 · 자리로 짐작
            for s in self.suspects(procs):
                if s['score'] >= 6:
                    why.setdefault(s['pid'], []).extend(s['why'])
        for pid, ws in self.wrote.items():                      # 문서 · 사진의 원래 형식을 지우는 중 — 메모리 살핌보다 먼저 (싸고 확실함)
            if pid not in self.caught and pid not in self.me and len(ws) >= 2 and pid not in why:
                gone = self.destroyed(pid)
                if len(gone) >= 2:
                    why.setdefault(pid, []).append('지킬 폴더 파일의 형식을 지우는 중 (%d 개 · %s → 난수)' % (len(gone), '·'.join(sorted({k for _, k in gone})[:4])))
        # 새로 뜬 낯선 프로세스 · 지킬 폴더에 쓰는 프로세스의 메모리를 살핌 — 방금 만든 키
        for pid, info in list(self.seen.items()):
            if pid in self.caught or pid in why:                # 이미 잡을 까닭이 있으면 살피지 않고 바로 멈춤
                continue
            busy = len(self.wrote.get(pid, ())) >= 3
            due = info['done'] < len(self.AGES) and now - info['start'] >= self.AGES[info['done']]
            nd = len(self.listed.get(pid, ()))                 # 지킬 폴더를 새로 훑기 시작함 — 잠그기 직전이므로 바로 살핌
            scan = nd > info.get('nd', 0) and now - info.get('t', 0) > 0.5
            if not (due or scan or (busy and now - info.get('t', 0) > 2)):
                continue
            info['nd'] = nd
            info['done'] += due
            info['t'] = now
            k = self.keys(pid, aes_too=busy)                  # AES 키는 지킬 폴더에 쓰는 중일 때만 근거가 됨
            if k is None:
                continue
            aes, rsa, ec = k
            for r in rsa:
                why.setdefault(pid, []).append('방금 RSA-%d 개인키를 만듦 (%s)' % (r['bits'], r['kind']))
            for e in ec[:2]:
                why.setdefault(pid, []).append('방금 타원 곡선 %s 키 쌍을 만듦 (%s)' % (e['curve'], e['kind']))
            gone = self.destroyed(pid) if aes and busy else []
            if gone:                                            # 자기 금고 파일을 다시 쓰는 앱은 빼고 — 문서 · 사진의 형식을 지울 때만
                why.setdefault(pid, []).append('AES 키 %d 개를 쥐고 지킬 폴더 파일 %d 개의 형식을 지움' % (len(aes), len(gone)))
            info['aes'], info['rsa'] = len(aes), rsa
        for pid in self.wrote:                                  # 오래된 프로세스라도 지킬 폴더를 마구 쓰면 살핌 대상에 넣음
            if pid not in self.seen and pid not in self.caught and len(self.wrote[pid]) >= 3 and pid not in self.me:
                self.seen[pid] = dict(start=0, done=len(self.AGES), aes=0)
        new = []
        procs = procs or self.os.procs()
        for pid, ws in why.items():
            if pid not in self.caught and pid in procs and pid not in self.me and pid not in self.told:
                if not procs[pid]['cmd'] and not procs[pid]['exe']:     # 이미 끝나 가는 것 (좀비)
                    continue
                t = self._target(procs[pid])
                if t and self._trusted(t):                      # 사람이 믿기로 한 프로그램 — 멈추지 않고 기록만
                    self.told.add(pid)
                    self.log('믿는 프로그램이라 멈추지 않음', pid=pid, target=t, why=ws)
                    continue
                new.append(self.catch(pid, ws, procs))
        self.last = {pid: d['writes'] for pid, d in procs.items()}
        return new

    def suspects(self, procs, since=None):
        """누가 썼는지 모를 때 (Windows · fanotify 없음) 와 --scan: 쓰기 양 · 자리 · 명령줄로 점수"""
        since = self.last if since is None else since
        cmds = self.os.cmdlines() if WIN and hasattr(self.os, 'cmdlines') else {}
        dws = {pid: d['writes'] - since.get(pid, d['writes']) for pid, d in procs.items()}
        top = max((p for p in dws if p not in self.me), key=lambda p: dws[p], default=None)
        now, out = time.time(), []
        for pid, d in procs.items():
            if pid in self.me or pid <= 4:
                continue
            score, why, dw = 0, [], dws.get(pid, 0)
            if pid == top and dw > (1 << 20):
                score += 4
                why.append('그 사이 가장 많이 씀 (%.1f MB)' % (dw / 1048576))
            cmd = cmds.get(pid) or ' '.join(d['cmd'])
            for rx, w in IOC:
                if rx.search(cmd):
                    score += 8
                    why.append(w)
            t = self._target(d)
            if _risky_place(t):
                score += 2
                why.append('임시 · 내려받기 폴더에서 돎')
            if d['start'] and now - d['start'] < 600:
                score += 1
                why.append('막 시작함 (%d 초 전)' % (now - d['start']))
            if _under(d['exe'], _protected_dirs()) and t == d['exe']:
                score -= 4
            if score >= 3:
                out.append(dict(pid=pid, name=d['name'], target=t, score=score, why=why))
        return sorted(out, key=lambda s: -s['score'])

    # 대응 ----
    def catch(self, pid, why, procs):
        """안내 → 멈춤 (자식까지) → 연결 끊기 · 차단 → 메모리 뜨기 → 대조"""
        d = procs[pid]
        s = dict(pid=pid, name=d['name'], exe=d['exe'], target=self._target(d), cmd=' '.join(d['cmd'])[:300], why=list(dict.fromkeys(why)),
                 state=[], dump='', quarantine='', verdict='', evidence=[], strong=False, kids=[],
                 parent=procs.get(d['ppid'], {}).get('name', ''), start=d['start'])
        self.caught[pid] = s
        self.notify('⚠ 랜섬웨어로 의심되는 프로세스를 멈춥니다: %s (pid %d) — %s' % (s['name'], pid, ' · '.join(s['why'])))
        s['kids'] = [p for p in procs if procs[p]['ppid'] == pid and p not in self.me]
        for p in [pid] + s['kids']:
            try:
                self.os.suspend(p)
                s['state'].append('멈춤' if p == pid else '자식 %d 멈춤' % p)
            except OSError as e:
                s['state'].append('멈추지 못함: %s' % e)
        s['conns'] = ['%s → %s' % c for c in self.os.sockets(pid)]
        s['state'].append(self.os.cut(pid)[1])
        ok, msg = self.os.block(s['exe'])
        s['state'].append(msg)
        if self.isolate_on:
            s['state'].append(self.os.isolate(True)[1])
        if _hands_off(dict(d, target=s['target'])):
            s['state'].append('게임 · 안티치트 프로그램이라 메모리는 뜨지 않음 (안티치트가 치트로 볼 수 있음)')
        else:
            try:
                dp = os.path.join(self.out, '덤프', '%d-%s-%s.dmp' % (pid, re.sub(r'[^\w.-]', '_', s['name'])[:40], time.strftime('%H%M%S')))
                os.makedirs(os.path.dirname(dp), exist_ok=True)
                n = self.os.dump(pid, dp)
                s['dump'] = dp
                s['state'].append('메모리 뜸 (%.1f MB)' % (n / 1048576))
            except OSError as e:
                s['state'].append('메모리를 뜨지 못함: %s' % e)
        self.verify(s)
        self.log('잡음', **{k: v for k, v in s.items() if k != 'kids'})
        self.notify('%s — %s' % (s['verdict'], ' · '.join(s['evidence'][:4])))
        if self.auto and s['strong']:
            self.finish(pid)
        elif self.auto and s['level'] == 'low':                 # 의심 낮음: 메모리는 떠 두었으니 지켜보며 다시 돌림
            self.release(pid, watch=True)
            s['state'].append('의심 낮음 — 지켜보며 다시 돌림 (형식을 지우면 바로 다시 멈춤)')
            self.notify('의심 낮음이라 지켜보며 다시 돌립니다: %s (pid %d)' % (s['name'], pid))
        return s

    def verify(self, s):
        """대조 — 멈춘 뒤 근거를 맞춰 봄 → s['verdict'] · s['evidence'] · s['strong']"""
        import families
        import rsakey
        self._drain()                                           # 멈추기 직전까지의 알림 (훑기 · 쓰기) 도 넣음
        ev, strong, pid = [], False, s['pid']
        mine = self.wrote.get(pid, [])
        baits = [b for b in self.baits if any(w == b or w.startswith(b + '.') for w in mine)] or (self._touched() if self.fan is None else [])
        if baits:
            ev.append('미끼 %d 개를 바꿈' % len(set(baits)))
            strong = True
        ws = list(dict.fromkeys(self.wrote.get(pid, [])))
        gone = self.destroyed(pid)
        types = sorted({k for _, k in gone})
        if gone:
            ev.append('원래 형식이 지워진 파일 %d 개 (%s → 난수)' % (len(gone), '·'.join(types[:5])))
            if len(gone) >= 5 or (len(gone) >= 3 and len(types) >= 2):
                strong = True
        if ws:
            hot = [p for p in ws if _locked(p)]
            exts = {os.path.splitext(p)[1].lower() for p in hot}
            notes = []
            for p in ws:
                try:
                    if os.path.getsize(p) < 65536:
                        with open(p, 'rb') as h:
                            t = h.read().decode('utf-8', 'replace')
                        if families.is_note(os.path.basename(p), t):
                            notes.append(os.path.basename(p))
                except OSError:
                    pass
            heads = set()
            for p in hot[:20]:
                with open(p, 'rb') as h:
                    hd = h.read(8)
                heads.add(hd)
            ev.append('지킬 폴더에 %d 개를 씀 · 그중 난수 같은 것 %d 개%s' % (len(ws), len(hot), (' (확장자 %s)' % ', '.join(sorted(exts)[:3])) if exts else ''))
            if hot and not gone:
                ev.append('난수로 쓴 것은 원래도 난수 같던 자기 파일 · 새 파일뿐 — 랜섬웨어 근거가 아님')
            if notes:
                ev.append('몸값 글을 남김 (%s)' % notes[0])
                strong = True
            if b'WANACRY!' in heads:
                ev.append('WannaCry 표식')
                strong = True
        if any(w in s['why'] for _, w in IOC):
            strong = True
        if s['dump']:
            import engine
            aes = []
            for _, aes in engine.keys_from_dump(s['dump']):
                pass
            rsa = rsakey.private_in_dump(s['dump'])
            if rsa:
                ev.append('메모리에 RSA-%d 개인키' % rsa[0]['bits'])
            ec = rsakey.ec_in_dump(s['dump'])
            if ec:
                ev.append('메모리에 타원 곡선 키 쌍 %s' % ', '.join(sorted({e['curve'] for e in ec})))
            if aes:
                ev.append('메모리에 AES 키 %d 개 — 잠긴 파일 복구에 쓸 수 있음' % len(aes))
            s['aes'] = aes
        if s['conns']:
            ev.append('연결한 곳: ' + ', '.join(c.split(' → ')[1] for c in s['conns'][:3]))
        if _risky_place(s['target']):
            ev.append('임시 · 내려받기 폴더에서 돎 (%s)' % s['target'])
        # 그 밖에 하는 일 — 키만 만들고 다른 일이 없나, 화면 · 연결이 있는 앱인가 (높낮이만 · 이것만으로 풀어 주지는 않음)
        pf = self.os.profile(pid)
        dirs = len(self.listed.get(pid, ()))
        age = time.time() - s['start'] if s.get('start') else 0
        ports = {int(c.rsplit(':', 1)[1]) for c in s['conns'] if c.rsplit(':', 1)[1].isdigit()}
        par = re.sub(r'(\.exe)?$', '', (s.get('parent') or '').lower())
        score, up, down = 0, [], []
        for cond, w, word in ((not pf['window'], 1, '화면 없음'), (dirs >= 2, 2, '지킬 폴더 %d 곳을 훑음' % dirs),
                              (_risky_place(s['target']), 1, '임시 · 내려받기 폴더에서 돎'), (par in LAUNCHERS, 1, '%s 에서 실행됨' % s.get('parent')),
                              (bool(ports & TOR_PORTS), 1, 'Tor 쪽 포트로 연결')):
            if cond:
                score += w
                up.append(word)
        for cond, w, word in ((bool(pf['window']), 2, '화면 있음 (%s)' % pf['window']), (age > 600, 1, '오래 돌던 것 (%d 분)' % (age // 60))):
            if cond:
                score -= w
                down.append(word)
        s['profile'] = dict(pf, dirs=dirs, conns=len(s['conns']), age=age, score=score)
        ev.append('하는 일: %s · 연결 %d 개 · CPU %.1f 초%s' % (' · '.join(up + down) or '특별한 것 없음', len(s['conns']), pf['cpu'], ' · 뜬 지 %d 초' % age if age else ''))
        s['evidence'], s['strong'] = ev, strong
        if strong:
            s['level'], s['verdict'] = 'sure', '랜섬웨어로 보임'
        elif score >= 3:
            s['level'], s['verdict'] = 'high', '의심 높음 — ' + ' · '.join(up)
        elif score <= 0:
            s['level'], s['verdict'] = 'low', '의심 낮음 — ' + (' · '.join(down) or '수상한 일이 없음') + ' (정상 앱일 수 있음)'
        else:
            s['level'], s['verdict'] = 'mid', '의심 — ' + (' · '.join(up) or '대조 근거가 모자람') + ' (확인해 주세요)'

    def finish(self, pid):
        """끝내고 실행 파일 (또는 스크립트) 을 격리"""
        s = self.caught[pid]
        for p in [pid] + s.get('kids', []):
            try:
                self.os.kill(p)
                s['state'].append('끝냄' if p == pid else '자식 %d 끝냄' % p)
            except OSError as e:
                s['state'].append('끝내지 못함: %s' % e)
        t = s['target']
        if not t or _under(t, _protected_dirs()) or _under(t, self.folders):
            s['state'].append('격리하지 않음 — %s' % ('격리할 파일이 없음 (글로 준 코드)' if not t else '운영체제 · 설치된 프로그램 · 지킬 폴더 안 (%s)' % t))
        elif os.path.isfile(t):
            try:
                s['quarantine'] = quarantine(t, os.path.join(self.out, '격리'), s['why'])
                s['state'].append('격리함 → %s' % s['quarantine'])
            except OSError as e:
                s['state'].append('격리하지 못함: %s' % e)
        self.log('끝냄', pid=pid, state=s['state'][-2:], quarantine=s['quarantine'])
        return s

    def release(self, pid, trust=False, watch=False):
        """잘못 잡았을 때 — 다시 돌리고 차단을 품 · trust 면 그 프로그램을 앞으로 믿음 (믿는-프로그램.txt)
           watch 면 지켜보며 돌림: 파일 형식을 하나라도 지우거나 미끼를 건드리면 바로 다시 멈춤"""
        s = self.caught.pop(pid)
        if watch:
            self.watching[pid] = time.time()
            self.wrote.pop(pid, None)                           # 지금부터 쓰는 것만 봄
        if trust and s['target'] and os.path.isfile(s['target']):
            self.trust[s['target']] = _sha256(s['target'])
            with open(os.path.join(self.out, '믿는-프로그램.txt'), 'a', encoding='utf-8') as h:
                h.write('%s\t%s\n' % (self.trust[s['target']], s['target']))
        for p in [pid] + s.get('kids', []):
            try:
                self.os.resume(p)
            except OSError:
                pass
        self.os.unblock(s['exe'])
        self.seen.pop(pid, None)
        self.wrote.pop(pid, None)
        self.log('지켜보며 다시 돌림' if watch else '풀어 줌', pid=pid)
        return s
