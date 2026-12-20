// 시험용: files.write (프로젝트 파일 쓰기) · store (Use Store 와 같은 저장 모음)
#include "jdh.h"
#include <string.h>
static int wrote = -2, gotn = -2, dropped = -2, pushed = -2; static char back[128], got[256];
JDH_COMMAND(wfile, const char *path, const char *text) {
    wrote = jdh_file_write(path, text, (int)strlen(text));
    int n = jdh_file_read(path, back, sizeof back - 1); back[n > 0 ? n : 0] = 0;
}
JDH_COMMAND(sput, const char *col, const char *key, const char *json) { jdh_store_set(col, key, json); }
JDH_COMMAND(sload, const char *col, const char *key) { gotn = jdh_store_get(col, key, got, sizeof got); if (gotn < 0) strcpy(got, "-"); }
JDH_COMMAND(sdrop, const char *col, const char *key) { dropped = jdh_store_remove(col, key); }
JDH_COMMAND(spush, const char *col, const char *json) { pushed = jdh_store_append(col, json); }
JDH_VALUE(int, wrote) { return wrote; }
JDH_VALUE(const char *, back) { return back; }
JDH_VALUE(const char *, got) { return got; }
JDH_VALUE(int, gotn) { return gotn; }
JDH_VALUE(int, dropped) { return dropped; }
JDH_VALUE(int, pushed) { return pushed; }
