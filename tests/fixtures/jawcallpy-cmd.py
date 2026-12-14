from JawHelper import jaw, jawVar, jawWait
jaw.jawbreaker.print("hi from py")
t = jaw.call("jawbreaker.randomToken", 8)
print("tok", len(t))
jaw.use("jawbreaker", "j")
jaw.j.print("alias ok")
print("state", jaw.j.runState("side"))
jaw.j.breakRun("side")
print("state2", jaw.j.runState("side"))
for i in range(300):
    jaw.j.print("x") if i == 0 else None
    jaw.j.randomToken(4)
try:
    jaw.j.wait("abc")
except RuntimeError as e:
    print("err", str(e)[:60])
jawVar("hp").value = 100
