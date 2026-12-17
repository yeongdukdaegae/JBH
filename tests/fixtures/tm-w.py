from JawHelper import transmittToOther, isTransmitted, transmittContent, transmittType
print("파이썬 받음:", isTransmitted("toPy"), transmittType("toPy"), transmittContent("toPy", "matrix[1, 3]"), isTransmitted("toPy"))
transmittToOther("fromPy", [7, 8], "matrix[1, 2]")
try:
    transmittContent("toPy", "int")
except RuntimeError as e:
    print("파이썬 형식 오류:", "matrix[1, 3] 로 왔습니다" in str(e))
