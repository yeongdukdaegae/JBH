from JawHelper import transmittToOther, isTransmitted, transmittContent
print("파이썬 받음:", isTransmitted("toPy"), transmittContent("toPy"), isTransmitted("toPy"))
transmittToOther("fromPy", "파이썬→JB")
