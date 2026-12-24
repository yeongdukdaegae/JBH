"""W · S 를 1 ms 간격으로 번갈아 누름 (Windows) — F5 시작 · F6 끄기 (전역)

main.jb 가 start() 로 스레드를 띄우고 state() · count() 로 상태를 읽는다.
이름이 _ 로 시작하는 것은 JB 에서 보이지 않는다.
"""
import ctypes
import sys
import threading
import time
from ctypes import wintypes

INTERVAL = 0.001            # 키와 키 사이 (초)
KEYS = ((0x57, 0x11), (0x53, 0x1F))   # W, S = (가상 키, 스캔 코드) · 둘 다 보내야 일반 프로그램 · 게임이 모두 알아봄
VK_START, VK_STOP = 0x74, 0x75   # F5, F6

_OFF, _ON, _PAUSED = 0, 1, 2
_state = _OFF
_count = 0
_thread = None


class _KeyInput(ctypes.Structure):
    _fields_ = [("wVk", wintypes.WORD), ("wScan", wintypes.WORD), ("dwFlags", wintypes.DWORD),
                ("time", wintypes.DWORD), ("dwExtraInfo", ctypes.c_size_t)]


class _MouseInput(ctypes.Structure):   # 쓰지 않지만 INPUT 의 크기를 맞추려고 필요
    _fields_ = [("dx", wintypes.LONG), ("dy", wintypes.LONG), ("mouseData", wintypes.DWORD),
                ("dwFlags", wintypes.DWORD), ("time", wintypes.DWORD), ("dwExtraInfo", ctypes.c_size_t)]


class _Union(ctypes.Union):
    _fields_ = [("ki", _KeyInput), ("mi", _MouseInput)]


class _Input(ctypes.Structure):
    _fields_ = [("type", wintypes.DWORD), ("u", _Union)]


def _key(key, up):
    # 1 = INPUT_KEYBOARD · 2 = KEYEVENTF_KEYUP
    return _Input(1, _Union(ki=_KeyInput(key[0], key[1], 2 if up else 0, 0, 0)))


def _loop():
    global _state, _count
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    user32.GetAsyncKeyState.restype = ctypes.c_short
    user32.GetForegroundWindow.restype = wintypes.HWND
    user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    user32.SendInput.argtypes = [wintypes.UINT, ctypes.POINTER(_Input), ctypes.c_int]
    me = ctypes.WinDLL("kernel32").GetCurrentProcessId()
    size = ctypes.sizeof(_Input)
    # 한 걸음 = 앞 키를 떼고 다음 키를 누름 (키마다 1 ms 동안 눌려 있음)
    steps = [(_Input * 2)(_key(KEYS[i - 1], True), _key(KEYS[i], False)) for i in range(len(KEYS))]
    release = (_Input * len(KEYS))(*[_key(k, True) for k in KEYS])
    pid = wintypes.DWORD()

    def down(vk):
        return user32.GetAsyncKeyState(vk) & 0x8000

    on = False
    i = 0
    due = 0.0
    while True:
        if down(VK_STOP):
            on = False
        elif down(VK_START):
            on = True
        now = _OFF
        if on:
            # 이 창이 앞이면 쉼: X 로 닫을 때 키가 눌린 채 남지 않게
            pid.value = 0
            user32.GetWindowThreadProcessId(user32.GetForegroundWindow(), ctypes.byref(pid))
            now = _PAUSED if pid.value == me else _ON
        if now != _ON:
            if _state == _ON:
                user32.SendInput(len(release), release, size)
            _state = now
            time.sleep(0.005)
            continue
        if _state != _ON:
            _state = _ON
            i = 0
            due = time.perf_counter()
        if user32.SendInput(2, steps[i], size) == 2:
            _count += 1
        i = (i + 1) % len(steps)
        # 정해 둔 시각까지 기다림 (Windows 의 sleep 은 1 ms 를 못 맞춤) · 밀렸으면 몰아서 누르지 않음
        due = max(due + INTERVAL, time.perf_counter())
        while time.perf_counter() < due:
            time.sleep(0)


def start() -> bool:
    """감시 스레드를 띄움 · Windows 가 아니면 False"""
    global _thread
    if sys.platform != "win32":
        return False
    if _thread is None:
        _thread = threading.Thread(target=_loop, daemon=True)
        _thread.start()
    return True


def state() -> int:
    return _state


def count() -> int:
    return _count
