/* 컴파일된 값 함수가 없는 실행기 (기본) — jawbreaker --cgen 이 만든 파일이 이 자리를 대신함 (cgen.c) */
typedef double (*JbcFn)(const double *a);

typedef struct {
    const char *mod, *fn;
    JbcFn f;
} JbcEnt;

const int JBC_N = 0;
const JbcEnt JBC_TAB[1] = {{0, 0, 0}};
const char JBC_HASH[] = "";
const int JBC_NB = 0;

int jbc_body(int k, void *e) {
    (void)k;
    (void)e;
    return 0;
}
