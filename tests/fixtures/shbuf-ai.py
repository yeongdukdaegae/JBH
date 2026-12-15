def bump(b: memoryview, k: int) -> int:
    b[k] = (b[k] + 10) % 256
    return len(b)
def npsum(b: memoryview) -> float:
    try:
        import numpy as np
        return float(np.frombuffer(b, dtype='<f8').sum())
    except ImportError:
        import struct
        return float(sum(struct.unpack('<%dd' % (len(b) // 8), b)))
