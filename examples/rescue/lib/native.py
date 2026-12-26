"""C 엔진 (lib/core.c) 부르기 — JAW 안에서는 core.jbl 을 거쳐, 명령줄에서는 같은 C 파일을 컴파일해 ctypes 로"""
import hashlib
import json
import os
import sys

_D, _I, _S = 'double', 'int', 'str'
_ARGS = {
    'scan': (_S, _D, _D, _I), 'dup16': (_S, _D, _D), 'hist': (_S, _D, _D), 'curve': (_S, _D, _I), 'xor_period': (_S, _D, _D, _I), 'xor_key': (_S, _D, _D, _I, _I),
    'weave': (_S, _D, _D, _I, _I), 'try': (_S,) * 4, 'ivscan': (_S, _S, _S, _I, _S, _S, _S), 'decrypt': (_S,) * 4 + (_D, _D, _I),
    'ivhunt': (_S, _S, _D, _D), 'ltc': (_S,) * 4 + (_D, _D, _I, _I),
    'seed': (_S,) * 6 + (_D, _D), 'keyfind': (_S, _D, _D), 'primefind': (_S, _D, _D, _S), 'hib_unpack': (_S, _S, _D, _D),
    'x25519': (_S, _S), 'eckeyfind': (_S, _D, _D, _I), 'ecpub': (_S, _S),
}
_lib = None


def _load():
    """명령줄용: core.c 를 공유 라이브러리로 (내용이 같으면 다시 만들지 않음)"""
    global _lib
    import ctypes
    import shutil
    import subprocess
    import tempfile
    src = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'core.c')
    with open(src, 'rb') as f:
        tag = hashlib.sha256(f.read()).hexdigest()[:16]
    ext = '.dll' if os.name == 'nt' else '.so'
    root = os.environ.get('LOCALAPPDATA') or os.environ.get('XDG_CACHE_HOME') or os.path.join(os.path.expanduser('~'), '.cache')
    home = os.path.join(root, 'jaw-rescue')
    path = os.path.join(home, 'core-' + tag + ext)
    if not os.path.exists(path):
        zig = os.environ.get('JDH_ZIG') or shutil.which('zig')
        cc = next((c for c in (os.environ.get('CC'), 'cc', 'gcc', 'clang') if c and shutil.which(c)), None)
        cmd = [cc] if cc else [zig, 'cc'] if zig else None
        if not cmd:
            raise RuntimeError('C 컴파일러가 없습니다 (cc · gcc · clang · zig 중 하나) — 또는 JAW 화면 판 (jdh run) 을 쓰세요')
        os.makedirs(home, mode=0o700, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=home) as tmp:
            with open(os.path.join(tmp, 'jdh.h'), 'w') as f:
                f.write('#ifdef _WIN32\n#define JB_EXPORT __declspec(dllexport)\n#else\n#define JB_EXPORT __attribute__((visibility("default")))\n#endif\n')
            out = os.path.join(tmp, 'core' + ext)
            r = subprocess.run(cmd + ['-O2', '-shared', '-I', tmp, src, '-o', out] + ([] if os.name == 'nt' else ['-fPIC', '-lm']), capture_output=True, text=True)
            if r.returncode:
                raise RuntimeError('C 엔진을 컴파일하지 못했습니다:\n' + r.stderr[-2000:])
            os.replace(out, path)
    lib = ctypes.CDLL(path)
    for name, args in _ARGS.items():
        fn = getattr(lib, 'rc_' + name)
        fn.restype = ctypes.c_char_p
        fn.argtypes = [{_D: ctypes.c_double, _I: ctypes.c_int, _S: ctypes.c_char_p}[a] for a in args]
    _lib = lib


def _call(name, *args):
    if 'jb' in sys.modules:   # JAW 실행기 안
        import jb
        return jb.call('core.' + name, *args)
    if _lib is None:
        _load()
    conv = [a.encode('utf-8') if t is _S else float(a) if t is _D else int(a) for a, t in zip(args, _ARGS[name], strict=True)]
    return getattr(_lib, 'rc_' + name)(*conv).decode('utf-8')


def workers():
    """C 를 한꺼번에 부를 수 있는 수 — JAW 다리는 하나씩 · 명령줄 (ctypes) 은 코어 수만큼"""
    if 'jb' in sys.modules:
        return 1
    _call('try', 'aes-ecb', '00' * 16, '', '00' * 16)          # AES 표를 미리 만들어 둠 (스레드가 겹쳐 만들지 않게)
    return os.cpu_count() or 1


def _json(name, *args):
    r = json.loads(_call(name, *args))
    if isinstance(r, dict) and 'error' in r:
        raise OSError('C 엔진 %s: %s — %s' % (name, r['error'], args[0]))
    return r


def scan(path, off, size, unit): return _json('scan', path, off, size, unit)
def dup16(path, off, size): return _json('dup16', path, off, size)
def hist(path, off, size): return _json('hist', path, off, size)
def curve(path, size, parts): return _json('curve', path, size, parts)
def xor_period(path, off, size, maxp): return _json('xor_period', path, off, size, maxp)
def xor_key(path, off, size, period, plain): return _call('xor_key', path, off, size, period, plain)
def weave(path, off, size, width, period): return _json('weave', path, off, size, width, period)
def try_key(alg, key, iv, data): return bytes.fromhex(_call('try', alg, key.hex(), iv.hex(), data.hex()))
def ivscan(alg, key, pool, ivn, data, mask, val): return _json('ivscan', alg, key.hex(), pool.hex(), ivn, data.hex(), mask.hex(), val.hex())
def keyfind(path, off, size): return _json('keyfind', path, off, size)
def primefind(path, off, size, n): return _json('primefind', path, off, size, n)
def hib_unpack(path, out, off, size): return _json('hib_unpack', path, out, off, size)
def x25519(k, u): return _call('x25519', k.hex(), u.hex())
def eckeyfind(path, off, size, most=20000): return _json('eckeyfind', path, off, size, most)
def ecpub(curve, k): return _call('ecpub', curve, k.hex())


def ivhunt(rng, pool, t0, t1): return _json('ivhunt', rng, pool.hex(), t0, t1)['hits']
def ltc(rng, data, mask, val, t0, t1, threads, files): return _json('ltc', rng, data.hex(), mask.hex(), val.hex(), t0, t1, threads, files)['hits']


def seed(gen, how, alg, kn, ivmode, iv, ivn, data, mask, val, t0, t1):
    return _json('seed', '%s:%s:%s' % (gen, ivmode, how), '%s:%d:%d' % (alg, kn, ivn), iv.hex(), data.hex(), mask.hex(), val.hex(), t0, t1)['hits']


def decrypt(src, dst, alg, key, iv, ranges, start, size, cont=True):
    """src 의 [start, start+size) 를 새 파일 dst 로 옮기며 ranges [(시작, 길이), …] 만 풂"""
    e = _call('decrypt', src, dst, '%s:%s:%s' % (alg, key.hex(), iv.hex()), ','.join('%d:%d' % r for r in ranges), start, size, 1 if cont else 0)
    if e:
        raise OSError('복호화 실패 (%s): %s → %s' % (e, src, dst))
