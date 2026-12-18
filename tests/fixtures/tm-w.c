#include "JawHelper.h"
JAW_MAIN {
    jdh_log(isTransmitted("toC") ? "C 받음 전: 1" : "C 받음 전: 0");
    jdh_log(transmittType("toC"));
    jdh_log(transmittContent("toC", "int"));
    jdh_log(isTransmitted("toC") ? "C 받음 뒤: 1" : "C 받음 뒤: 0");
    transmittToOther("fromC", "41", "int");
}
