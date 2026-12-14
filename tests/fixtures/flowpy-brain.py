from JawHelper import setUpJaw, sendJaw, jawWait, jawVar
print("py start", __name__)
x = jawVar("x"); pos = jawVar("pos")
pos[0, 1] = 7.0
for i in range(5):
    x.value += 1.5
    jawWait(10)
print("py x", x.value)
setUpJaw("scenes/boss.jb")
sendJaw("end.py")
print("never")
