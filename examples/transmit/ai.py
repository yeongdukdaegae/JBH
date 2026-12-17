# 파이썬 AI: 주인공 위치 · 동전 위치를 받아 갈 방향을 보냄
from JawHelper import transmittToOther, isTransmitted, transmittContent, jawWait

hero = [0, 0]
coin = [0, 0]
while True:
    if isTransmitted("heroPos"):
        hero = transmittContent("heroPos", "matrix[1, 2]")
    if isTransmitted("coinPos"):
        coin = transmittContent("coinPos", "matrix[1, 2]")
    dx = coin[0] - hero[0]
    dy = coin[1] - hero[1]
    if abs(dx) > 2:
        move = "right" if dx > 0 else "left"
    elif abs(dy) > 2:
        move = "up" if dy > 0 else "down"
    else:
        move = "stop"
    transmittToOther("aiMove", move, "string")
    jawWait(16)
