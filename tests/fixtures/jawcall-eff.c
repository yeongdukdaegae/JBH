#include "JawHelper.h"
#include <stdio.h>
JAW_MAIN {
    jawUse("jawbreaker", "j");
    jawCall("j.print", "[\"hi from C\"]");
    char out[64];
    int n = jawGet("jawbreaker.randomToken", "[6]", out, sizeof out);
    char msg[96]; snprintf(msg, sizeof msg, "tok len %d", n); jdh_log(msg);
    for (int i = 0; i < 200; i++) { char a[32]; snprintf(a, sizeof a, "[%d]", 3 + i % 5); jawGet("j.randomToken", a, out, sizeof out); }
    jawCall("j.breakRun", "[\"side\"]");
    jawGet("j.runState", "[\"side\"]", out, sizeof out);
    snprintf(msg, sizeof msg, "state %s", out); jdh_log(msg);
}
