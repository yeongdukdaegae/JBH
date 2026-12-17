from JawHelper import setUpJaw, jawWait, jawHouse
h = jawHouse(64)
h[0] = 42
print("start.py", len(h))
setUpJaw("game.jb")
jawWait(30)
print("start done")
