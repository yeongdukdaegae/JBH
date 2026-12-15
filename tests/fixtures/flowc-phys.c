#include "JawHelper.h"
JAW_MAIN {
    double *x = jawVarFloat("x");
    int *hp = jawVarInt("hp");
    for (int i = 0; i < 4; i++) { *x += 0.25; *hp -= 10; jawWait(5); }
    jdh_log("c flow done");
    setUpJaw("tail.py");
    sendJaw("end.jb");
    jdh_log("never");
}
