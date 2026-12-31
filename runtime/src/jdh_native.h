/* 사용자 라이브러리 (JDH) — 실행기와 함께 컴파일된 C 구현을 엔진에 잇는 표
 *   표는 jdh build exe 가 프로젝트 ext 폴더의 .jbx 선언을 보고 만든다 (라이브러리가 없으면 ext_none.c 의 빈 표).
 */
#ifndef JDH_NATIVE_H
#define JDH_NATIVE_H

/* COMPOUND = 값 전용 (C 는 JSON 글자를 돌려줌) */
enum {
    JDH_T_INT = 1,
    JDH_T_FLOAT,
    JDH_T_STRING,
    JDH_T_BIT,
    JDH_T_COLOR,
    JDH_T_MAT12,
    JDH_T_LIST,
    JDH_T_MAT,
    JDH_T_COMPOUND,
    JDH_T_ANY,
    JDH_T_BUF
};

/* BUF = 공유 버퍼 (jaw.share) — C: void * · int 바이트 수 (2칸) · 파이썬: memoryview */ /* ANY = Python 하위 언어 전용 (JSON 글자로 주고받음 · 꼬리표는 py.c) */

/* 인자 한 칸 — mat12 는 d 두 칸 (x, y) · 리스트 [a, b] 는 항목마다 한 칸 · [형식, ...] 는 p (배열) · i (개수) ·
 * 행렬은 p (행 순서로 행 × 열) 뒤에 크기를 ... 로 쓴 것만 i (행 · 열) */
typedef union {
    int i;
    double d;
    const char *s;
    const void *p;
} JdhArg;

/* 인자 형식 — LIST: el[0 .. n-1] (var = 1 이면 [el[0], ...]) · MAT: r · c (0 = ... 아무 크기) */
typedef struct {
    int t, n, var, el[8], r, c;
} JdhPT;

#define JDH_MAXSLOT 64

/* rt: 돌려주는 값의 형식 (0 = 없음 · JDH_T_INT · FLOAT · STRING · BIT · COMPOUND) — call 이 o 에 넣음 */
typedef struct {
    const char *name;
    int np;
    JdhPT p[8];
    void (*call)(const JdhArg *a, JdhArg *o);
    int rt;
    /* py.c 가 만든 표만: 기본값이 있는 매개변수 (npmin ~ np) · *args (varg = 그 뒤로 아무 값 몇 개든) — jdh 가 만드는
     * 표는 앞 칸만 채움 */
    int py, npmin, varg;
} JdhCmd;

typedef struct {
    const char *name;
    int ty;
    void (*get)(JdhArg *out);
} JdhVal;

typedef struct {
    const char *id;
    const JdhCmd *cmds;
    int ncmds;
    const JdhVal *vals;
    int nvals;
    void (*init)(void);
    void (*frame)(double dt);
    void (*stop)(void);
    const char *const *
        lang; /* 보이는 글: {"ko", "{…json…}", "en", …, NULL} · 없으면 NULL — jdh 가 .jbx 의 lang/<언어>.json 으로 만듦 */
    /* JAW_MAIN — jaw.setup · sendto (JawHelper 의 setUpJaw · sendJaw) 로 이 C 파일을 흐름으로 실행할 때 · 없으면 NULL
     * */
    void (*main)(void);
} JdhLib;

extern const JdhLib JDH_LIBS[];
extern const int JDH_NLIBS;
void jdh_log(const char *text);
void jdh_error(const char *text);
/* JawHelper — C · 파이썬 파일이 다른 파일을 실행 · 기다림 · 변수 집 */
void jdh_jaw_setup(const char *path);
void jdh_jaw_send(const char *path);
void jdh_jaw_wait(double ms);
void jdh_jaw_transmit(const char *id, const char *msg, const char *ty);
int jdh_jaw_tmed(const char *id);
const char *jdh_jaw_tmcn(const char *id, const char *want);
const char *jdh_jaw_tmty(const char *id);
void *jdh_jaw_var(const char *name, int kind, int rows, int cols);
void *jdh_jaw_house(int bytes, int *n);
int rt_foreign_kind(const char *path); /* 1 = .py · 2 = .c · .cpp · 0 = 그 밖 (.jb) */
const char *py_flow(const char *path); /* py.c — 파이썬 파일을 흐름으로 (sendJaw 면 그 경로 · 끝나면 NULL) */
#endif
