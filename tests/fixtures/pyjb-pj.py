import jb
import sitepkg   # lib/site/sitepkg (pip install --target lib/site 꼴)

def text() -> str:
    return jb.read_text("data/hello.txt").strip()

def nbytes() -> int:
    return len(jb.read_bytes("data/hello.txt"))

def missing() -> str:
    try:
        jb.read_text("data/none.txt")
        return "no"
    except FileNotFoundError:
        return "yes"

def twice(n: int) -> int:
    return jb.call("util.double", n) + jb.call("util.add", 0, 0)

def site() -> str:
    return sitepkg.hello()

def log() -> None:
    jb.log("pyjb log", 1, 2)

def bad() -> str:
    try:
        jb.call("util.oops", 1)
    except RuntimeError as e:
        return "caught " + str(e)
    return "no"
