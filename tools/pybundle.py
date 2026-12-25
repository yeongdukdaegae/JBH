#!/usr/bin/env python3
"""게임에 같이 넣는 파이썬 만들기 (python-build-standalone · PSF 라이선스) — 모든 운영체제가 같은 판

  쓰는 법: python3 tools/pybundle.py <넣을 폴더> [linux-x64 linux-arm64 mac-arm64 mac-x64]     (기본 = 넷 다)
  결과:    <폴더>/common/lib/python313.zip                       표준 라이브러리 (.pyc · 모든 대상 공용)
           <폴더>/<대상>/lib/libpython3.13.so.1.0 | .dylib       인터프리터
           <폴더>/<대상>/lib/python3.13/lib-dynload/             C 확장 모듈
           python3 tools/pybundle.py --windows <넣을 폴더>       Windows 용 (sdk/python · 한 폴더에 dll · pyd · python313.zip)
           python3 tools/pybundle.py --update                    3.13 의 가장 새 판으로 이 파일의 TAG · VER · SHA-256 을 고침
                                                                 (그 뒤 git diff 로 확인 · CI 전체 시험 · 새 라이브러리가 들었으면 python-licenses.txt 도)
  라이선스 원문 = tools/python-licenses.txt → 넣은 폴더의 LICENSE.txt · 판 번호 = VERSION
  PYTHONHOME = <폴더>/common:<폴더>/<대상> (runtime/src/py.c)
  받은 묶음은 build/pybundle/ 에 두고 다시 씀 · SHA-256 이 아래 표와 다르면 멈춤
"""
import hashlib, json, os, platform, re, shutil, struct, subprocess, sys, tarfile, zipfile

TAG, VER = '20261215', '3.13.18'
URL = f'https://github.com/astral-sh/python-build-standalone/releases/download/{TAG}/'
SRC = {
    'linux-x64':   ('x86_64-unknown-linux-gnu',  'ff74eb4cbfedf13968cb04545b4626bbcd1c05bf976f7dbaa625cb5143ef44b7'),
    'linux-arm64': ('aarch64-unknown-linux-gnu', '6ba18019c976442543df14609e3c8d32943a85dff417900cea3fc9290a61748d'),
    'mac-arm64':   ('aarch64-apple-darwin',      'd48c41b0e03bb060c3a87e18b00e4b1947671fb0286fa6c9066e1637f40c82c8'),
    'mac-x64':     ('x86_64-apple-darwin',       'f42a1c210e73a27dcbecb5bafc0ef6733b5d9f2606c73fc714ecef3e3428cfc0'),
    'win-x64':     ('x86_64-pc-windows-msvc',    '8eeb270d51cc9cd544cb6c314719f170b251859b61016ec7915494d016ef5932'),
}
UNIX = [t for t in SRC if not t.startswith('win')]
LICENSES = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'python-licenses.txt')
CACHE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'build', 'pybundle')
# 게임에서 쓰지 않는 것: 화면 도구 (Tk · IDLE) · pip 설치기 · 시험 · 대화형 콘솔
SKIP_TOP = {'test', 'idlelib', 'ensurepip', 'turtledemo', 'tkinter', 'pydoc_data', 'site-packages', 'lib-dynload', '_pyrepl', 'lib2to3', '__pycache__', 'turtle.py'}
SKIP_DLL = ('tcl', 'tk', 'zlib1')         # Tk 만 쓰는 것
SKIP_EXT = ('_tkinter', '_xxtestfuzz', 'xxsubtype', '_curses', 'readline', '_dbm', '_gdbm', '_test', '_ctypes_test')


def fetch(t):
    triple, want = SRC[t]
    name = f'cpython-{VER}+{TAG}-{triple}-install_only_stripped.tar.gz'
    p = os.path.join(CACHE, name)
    if not os.path.isfile(p):
        os.makedirs(CACHE, exist_ok=True)
        print(f'  받는 중: {name}', flush=True)
        subprocess.run(['curl', '-fsSL', '--retry', '4', '-o', p + '.part', URL + name.replace('+', '%2B')], check=True)
        os.replace(p + '.part', p)
    with open(p, 'rb') as f:
        got = hashlib.sha256(f.read()).hexdigest()
    if got != want:
        os.remove(p)
        sys.exit(f'✖ {name}: SHA-256 이 다릅니다 ({got})')
    return p


def host():
    cpu = 'arm64' if platform.machine().lower() in ('arm64', 'aarch64') else 'x64'
    return {'Linux': 'linux-', 'Darwin': 'mac-', 'Windows': 'win-'}.get(platform.system(), '?') + cpu


def need313():
    """.pyc 는 3.13 의 것이어야 함 → 다른 판이면 받은 묶음의 python 으로 다시 돌림"""
    if sys.version_info[:2] == (3, 13):
        return
    h = host()
    if h not in SRC or os.environ.get('JDH_PYB'):
        sys.exit(f'✖ 파이썬 3.13 으로 돌려 주세요 (지금 {platform.python_version()})')
    d = os.path.join(CACHE, 'host-' + h)   # 캐시 폴더를 운영체제끼리 나눠 써도 섞이지 않게
    exe = os.path.join(d, 'python', 'python.exe') if h.startswith('win') else os.path.join(d, 'python', 'bin', 'python3.13')
    if not os.path.isfile(exe):
        with tarfile.open(fetch(h)) as z:
            z.extractall(d)
    sys.exit(subprocess.call([exe, *sys.argv], env={**os.environ, 'JDH_PYB': '1'}))


def add(z, name, data):
    i = zipfile.ZipInfo(name, (2024, 1, 1, 0, 0, 0))
    i.compress_type = zipfile.ZIP_DEFLATED
    z.writestr(i, data, compresslevel=9)


def notes(out):
    shutil.copyfile(LICENSES, os.path.join(out, 'LICENSE.txt'))
    with open(os.path.join(out, 'VERSION'), 'w', newline='\n') as f:
        f.write(VER + '\n')


def stdlib(src, pre, dst):
    import importlib._bootstrap_external as be
    with tarfile.open(src) as t, zipfile.ZipFile(dst, 'w') as z:
        for m in sorted(t.getmembers(), key=lambda m: m.name):
            if not m.isfile() or not m.name.startswith(pre):
                continue
            n = m.name[len(pre):]
            top = n.split('/')[0]
            if top in SKIP_TOP or top.startswith(('config-', '_sysconfigdata')) or '__pycache__' in n:
                continue
            b = t.extractfile(m).read()
            if n == 'LICENSE.txt':
                continue
            if n.endswith('.py'):
                code = compile(b, n, 'exec', dont_inherit=True)
                add(z, n + 'c', bytes(be._code_to_timestamp_pyc(code)))
            else:
                add(z, n, b)


def common(src, out):
    os.makedirs(os.path.join(out, 'lib'), exist_ok=True)
    stdlib(src, 'python/lib/python3.13/', os.path.join(out, 'lib', 'python313.zip'))
    notes(out)


def windows(out):
    src = fetch('win-x64')
    os.makedirs(out, exist_ok=True)
    stdlib(src, 'python/Lib/', os.path.join(out, 'python313.zip'))
    with tarfile.open(src) as z:
        for m in z.getmembers():
            d, n = os.path.split(m.name)
            if not m.isfile() or d not in ('python', 'python/DLLs') or not n.endswith(('.dll', '.pyd', '.exe')) or n.startswith(SKIP_DLL) or n.startswith(SKIP_EXT):
                continue
            with open(os.path.join(out, n), 'wb') as f:
                f.write(z.extractfile(m).read())
    with open(os.path.join(out, 'python313._pth'), 'w', newline='\r\n') as f:   # 이 폴더의 것만 씀 (그 PC 에 깔린 파이썬 · 환경 변수와 섞이지 않게)
        f.write('python313.zip\n.\n')
    notes(out)


def update():
    api = 'https://raw.githubusercontent.com/astral-sh/python-build-standalone/latest-release/latest-release.json'
    get = lambda u: subprocess.run(['curl', '-fsSL', '--retry', '4', u], check=True, capture_output=True, text=True).stdout
    tag = json.loads(get(api))['tag']
    sums = get(f'https://github.com/astral-sh/python-build-standalone/releases/download/{tag}/SHA256SUMS')
    me = os.path.abspath(__file__)
    with open(me, encoding='utf-8') as f:
        s = f.read()
    vers = {}
    for t, (triple, old) in SRC.items():
        m = re.search(rf'^([0-9a-f]{{64}})\s+cpython-(3\.13\.\d+)\+{tag}-{re.escape(triple)}-install_only_stripped\.tar\.gz$', sums, re.M)
        if not m:
            sys.exit(f'✖ {tag} 에 {triple} 3.13 이 없습니다')
        vers[t] = m[2]
        s = s.replace(old, m[1])
    if len(set(vers.values())) != 1:
        sys.exit(f'✖ 대상마다 판이 다릅니다: {vers}')
    ver = vers['linux-x64']
    s = s.replace(f"TAG, VER = '{TAG}', '{VER}'", f"TAG, VER = '{tag}', '{ver}'")
    with open(me, 'w', encoding='utf-8', newline='\n') as f:
        f.write(s)
    print(f'✔ {VER} ({TAG}) → {ver} ({tag})')


def slim(b):
    """ELF 에서 실행에 쓰지 않는 뒷부분 (이름표 · 구역 머리) 을 뗌 — 불러오는 구역 (PT_LOAD) 은 그대로"""
    if b[:6] != b'\x7fELF\x02\x01':
        return b
    off, = struct.unpack_from('<Q', b, 32)
    size, num = struct.unpack_from('<HH', b, 54)
    end = off + size * num
    for i in range(num):
        kind, _, at, _, _, n = struct.unpack_from('<IIQQQQ', b, off + i * size)
        if kind == 1:
            end = max(end, at + n)
    h = bytearray(b[:end])
    struct.pack_into('<Q', h, 40, 0)          # e_shoff
    struct.pack_into('<HH', h, 60, 0, 0)      # e_shnum · e_shstrndx
    return bytes(h)


def target(t, src, out):
    lib = os.path.join(out, 'lib')
    dyn = os.path.join(lib, 'python3.13', 'lib-dynload')
    os.makedirs(dyn, exist_ok=True)
    main = 'libpython3.13.so.1.0' if t.startswith('linux') else 'libpython3.13.dylib'
    with tarfile.open(src) as z:
        for m in z.getmembers():
            if not m.isfile():
                continue
            n = os.path.basename(m.name)
            if m.name == 'python/lib/' + main:
                dst = os.path.join(lib, n)
            elif '/lib-dynload/' in m.name and n.endswith('.so') and not n.startswith(SKIP_EXT):
                dst = os.path.join(dyn, n)
            elif m.name.startswith('python/lib/python3.13/_sysconfigdata') and n.endswith('.py'):
                dst = os.path.join(dyn, n)
            else:
                continue
            with open(dst, 'wb') as f:
                f.write(slim(z.extractfile(m).read()))
            os.chmod(dst, 0o644)


def main():
    if sys.argv[1:] == ['--update']:
        return update()
    win = sys.argv[1:2] == ['--windows']
    if len(sys.argv) < 2 + win or any(t not in UNIX for t in sys.argv[2 + win:]):
        sys.exit(__doc__)
    need313()
    if win:
        windows(sys.argv[2])
        return print(f'✔ Windows: {sum(os.path.getsize(os.path.join(sys.argv[2], f)) for f in os.listdir(sys.argv[2])) / 1048576:.1f} MB')
    out, ts = sys.argv[1], sys.argv[2:] or UNIX
    shutil.rmtree(os.path.join(out, 'common'), ignore_errors=True)
    common(fetch(ts[0]), os.path.join(out, 'common'))
    for t in ts:
        shutil.rmtree(os.path.join(out, t), ignore_errors=True)
        target(t, fetch(t), os.path.join(out, t))
    for t in ['common', *ts]:
        n = sum(os.path.getsize(os.path.join(a, f)) for a, _, fs in os.walk(os.path.join(out, t)) for f in fs)
        print(f'✔ {t}: {n / 1048576:.1f} MB')


main()
