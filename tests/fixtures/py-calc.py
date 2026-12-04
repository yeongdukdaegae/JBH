"""계산 도우미"""
import math
from helper import twice

def add(a: int, b: int) -> int:
    return a + b

def hyp(x: float, y: float = 4.0) -> float:
    return math.hypot(x, y)

def greet(name: str, *rest) -> str:
    return "안녕 " + name + "".join(str(r) for r in rest)

def stats(xs) -> dict:
    return {"n": len(xs), "sum": sum(xs), "twice": twice(sum(xs))}

def blob(d) -> bytes:
    return bytes(reversed(d))

def anything(v):
    return v

def nothing(x) -> None:
    print("py print", x)

def boom():
    raise ValueError("일부러 낸 오류")

def _hidden(): pass
