/* Jawbreaker — C 판 (인터프리터)
 *   편집기(JawBreaker.html)와 같은 문법 · 같은 검사 · 같은 실행 규칙으로 .jbs · .jb · .jbl 프로젝트를 실행한다.
 *   DisPlayer · colliders · Canvas · Magellan · soundMaster · SeongBin 은 SDL2 로 (화면 · 입력 · 소리).
 */
#ifndef JB_H
#define JB_H

#include <stddef.h>
#include <stdint.h>

/* ---------- 오류 ---------- */
void jb_fail(const char *file, int line, const char *fmt, ...);
void *jb_alloc(size_t n);
void *jb_calloc(size_t n);
void *jb_realloc(void *p, size_t n);
char *jb_strdup(const char *s);
char *jb_strndup(const char *s, size_t n);
extern int RT_LINK_VT;   /* run.c · 콘솔에 VT 가 없으면 0 (링크는 주소만) */
char *jb_link_href(const char *u, size_t n);   /* NULL = 열지 않는 방식 */
char *jb_link_term(const char *s);
int jb_hexcol(const char *c, size_t n, char out[8]);   /* lex.c · "#abc" · "aabbcc" → "#aabbcc" */
char *jb_fmt(const char *fmt, ...);        /* malloc 한 글자 */
const char *jb_intern(const char *s, size_t n);
int pad_btn(const char *n); int pad_axis(const char *n); int pad_name(const char *n);   /* 게임패드 이름 (pad.c) · 없으면 -1 */
const char *jb_intern_cat(const char *a, const char *b);   /* a + b */
const char *jb_in(const char *s);          /* jb_intern(s, strlen(s)) */

/* ---------- 토큰 ---------- */
enum { T_INT, T_FLOAT, T_STR, T_ID, T_KW, T_TYPE, T_OP, T_EOF, T_IMAG };   /* T_IMAG = 허수 글자 3i · 2.5i (0.11.1) */
typedef struct { int t, line; const char *v; double num; char raw[32]; } Tok;
Tok *jb_lex(const char *src, const char *file, int *count);

/* ---------- 값 (숫자는 JS 처럼 모두 double · 형식은 검사기가 정함) ---------- */
enum { V_NUM, V_STR, V_MAT, V_LIST, V_DATA, V_FN, V_CPX, V_BIG, V_QD };   /* V_QD: quatro (u.qd → Q256) */   /* V_CPX: 복소수 (u.cx = [실수부, 허수부]) · V_BIG: 무한 자릿수 정수 (jaw.setInfinite) */   /* V_FN: 함수 값 — u.n = JB_FNS 의 번호 (-1 = 빈 함수) */
typedef struct List List;
typedef struct Mat Mat;
typedef struct Data Data;
typedef struct Big Big;
typedef struct { int k; union { double n; char *s; Mat *m; List *l; Data *dt; double *cx; Big *bg; void *qd; } u; } Value;
struct Data { unsigned char *b; size_t n; int rc; int shared; };   /* shared: jaw.share 로 만든 공유 버퍼 — 크기 고정 · 자리가 안 바뀜 · 프로그램이 끝날 때까지 안 지움 · 복사본도 같은 바이트 */   /* rc: 같이 쓰는 값의 수 (복사 없이 나눠 씀 · 고칠 때 rc > 1 이면 새로 만듦) */
struct Big { int neg, n; uint32_t *d; };   /* 무한 자릿수 정수: 10⁹ 진법 · d[0] = 가장 낮은 자리 · n = 0 이면 0 */
struct List { int n, cap; Value *items; int comp; int rec; int rc; };   /* rc: 이 리스트를 나눠 쓰는 다른 값의 수 (복사 지연 · 바꾸기 전에 l_mut) */   /* rec: 사용자 정의 타입 (TY_REC + 번호 · 0 = 아님) — items = 필드 (선언한 차례) */

/* quatro (0.11.1): 256비트 부동소수점 (binary256) — quatro.c · 값 = V_QD (u.qd) */
typedef struct { uint32_t w[8]; int32_t e; uint8_t s, c; } Q256;   /* 가수 256 비트 (w[7] 맨 위 = 1) × 2^(e − 256) · s 부호 · c: 0 영 · 1 유한 · 2 inf · 3 nan */
struct Mat { int r, c; double *d; Q256 *q; };   /* q: setQuatroMode 의 256비트 그림자 (NULL = 없음 · 성분마다 q_tod(q[i]) == d[i] 일 때만 씀) */
Q256 q_d(double x); double q_tod(Q256 a); Q256 q_nan(void); Q256 q_pi(void);
Q256 q_add(Q256 a, Q256 b); Q256 q_sub(Q256 a, Q256 b); Q256 q_mul(Q256 a, Q256 b); Q256 q_div(Q256 a, Q256 b); Q256 q_fmod(Q256 a, Q256 b);
Q256 q_neg(Q256 a); Q256 q_abs(Q256 a); Q256 q_sqrt(Q256 a); int q_cmp(Q256 a, Q256 b); int q_isint(Q256 a);
Q256 q_trunc(Q256 a); Q256 q_floor(Q256 a); Q256 q_ceil(Q256 a); Q256 q_round(Q256 a);
Q256 q_exp(Q256 x); Q256 q_ln(Q256 x); Q256 q_log10(Q256 x); Q256 q_pow(Q256 x, Q256 y); Q256 q_rt(Q256 x, Q256 n);
Q256 q_sin(Q256 x, int deg); Q256 q_cos(Q256 x, int deg); Q256 q_tan(Q256 x, int deg);
Q256 q_asin(Q256 x, int deg); Q256 q_acos(Q256 x, int deg); Q256 q_atan(Q256 x, int deg); Q256 q_atan2(Q256 y, Q256 x, int deg);
Q256 q_sinh(Q256 x); Q256 q_cosh(Q256 x); Q256 q_tanh(Q256 x); Q256 q_asinh(Q256 x); Q256 q_acosh(Q256 x); Q256 q_atanh(Q256 x); Q256 q_ln1p(Q256 x);
Q256 q_gamma(Q256 x); Q256 q_lgamma(Q256 x); Q256 q_polygamma(int m, Q256 x); Q256 q_erf(Q256 x); Q256 q_erfc(Q256 x); Q256 q_bern(int k);
Q256 q_parse(const char *s, int *ok); char *q_fmt(Q256 a, int digits);
void q_to256(Q256 a, unsigned char *b); Q256 q_from256(const unsigned char *b);
Value v_num(double n);
Value v_qd(Q256 q);
extern int JB_QMODE;   /* avM.setQuatroMode() (advmath.c) */
/* setQuatroMode 의 행렬 · comp 그림자 (value.c) — 그림자는 double 과 맞을 때만 (다른 곳에서 double 을 바꾸면 저절로 버려짐) */
Value v_cpxq(Q256 re, Q256 im);            /* double 은 반올림 · 그림자 = re, im */
void cx_q(const double *cx, Q256 *z);      /* comp → Q (그림자가 맞으면 그것 · 아니면 double 을 넓힘) */
void cx_setq(double *cx, int part, Q256 v); /* 한쪽만 (0 = 실수부 · 1 = 허수부) */
Q256 m_q(const Mat *m, int i);             /* 성분 i → Q */
void m_setq(Mat *m, int i, Q256 v);        /* 성분 i = v (double 은 반올림 · 그림자 만듦) */
int m_hasq(const Mat *m, int i);           /* 성분 i 에 맞는 그림자가 있나 */
Q256 qd_of(Value v);   /* 숫자 · quatro · 무한 자릿수 → Q256 (아니면 nan) */
Value v_str(const char *s);
Value v_strown(char *s);
Value v_list(int comp);
Value v_mat(int r, int c);
Value v_cpx(double re, double im);
Value v_bigd(double x);          /* 정수 부분 (소수점 아래 버림) → 무한 자릿수 */
Value v_bigs(const char *s, int *ok);   /* "−123…" → 무한 자릿수 (ok = 0 이면 숫자가 아님) */
char *big_str(const Big *b);
double big_i32(const Big *b);
double big_dbl(const Big *b);
Value v_copy(Value v);          /* 안쪽까지 복사 (JS deepCopy) */
List *l_mut(Value *v);         /* 바꾸기 전에: 나눠 쓰는 리스트면 이 값만 따로 복사 (복사 지연) */
Value v_own(Value v);           /* 리스트에 넣을 때: ev 가 만든 값을 그대로 가짐 (복사 없음) */
void v_free(Value *v);
int v_eq(Value a, Value b);     /* JS: a===b || deepEq */
void list_push(List *l, Value v);
char *fmt_float(double x);
char *fmt_any(Value v);
char *fmt_val(Value v, int ty);
char *json_of(Value v);
int json_parse(const char *s, Value *out);
char *jb_obj_pairs(const char *s);
char *jb_rand_token(int n);   /* 안전한 난수 16진수 n 글자 (builtins.c) */   /* JSON 의 { } → [["이름", 값], …] (없으면 NULL · peer.c) */   /* 0 = JSON 아님 · -1 = { } 객체 */
char *kind_txt(Value v);
Value v_data(const unsigned char *b, size_t n);
Value v_data_own(unsigned char *b, size_t n);
char *data_hex_all(Value v);   /* 전부 16진수 (JSON · Python) */
Value to_data(Value v);                                       /* 무엇이든 → data */
int from_data(Value d, int ty, const int *dims, Value *out);   /* data → 형식 · 안 맞으면 0 */
unsigned char *data_bytes(Value v, size_t *n, int *own);

/* ---------- 형식 ---------- */
enum { TY_NONE, TY_INT, TY_FLOAT, TY_STRING, TY_BIT, TY_MATRIX, TY_LIST, TY_COMPOUND, TY_ANY,
       TY_MAT12, TY_COLOR, TY_JSON, TY_DATA, TY_MAT13, TY_DYN, TY_COMP, TY_QUATRO };   /* TY_QUATRO = var quatro call q (256비트 부동소수점 · 0.11.1) */   /* TY_COMP = var comp call z (복소수 · 0.11.1) */   /* 뒤의 셋은 명령 매개변수 전용 · TY_DYN = var dynFunc call f(…) (동적 함수 · 값이 아님) */
const char *ty_name(int ty);
static inline int isL(int t) { return t == TY_LIST || t == TY_COMPOUND; }
/* 사용자 정의 타입: Type 이름{ var 형식 call 필드 (= 기본값); … } — 형식 번호 = TY_REC + 번호 (값은 rec 가 붙은 V_LIST) */
#define TY_REC 64
#define TY_FN 4096   /* 함수 형식 func(…) 형식 — TY_FN + 서명 번호 (같은 서명은 같은 번호) */
static inline int isRec(int t) { return t >= TY_REC && t < TY_FN; }
static inline int isFn(int t) { return t >= TY_FN; }
typedef struct Node Node;
struct Module;
typedef struct { const char *name, *tyName; int ty; int dims[2]; int hasDims; Node *def; int line; Value dv; } RecField;   /* dv: 기본값 (실행 전에 run.c 가 계산) */
typedef struct { const char *name, *file; int line; RecField *f; int nf; int state; } RecType;
extern RecType *JB_RECS; extern int JB_NREC;
int rec_find(const char *name);              /* 이름 → TY_REC + 번호 (없으면 0) */
int rec_field(int ty, const char *name);     /* 필드 번호 (없으면 -1) */
int rec_from(Value v, int ty, Value *out);
/* 함수 형식 · 함수 값 (이름 있는 func 만 · 바깥 변수를 잡지 않음) */
typedef struct { int np; int *pt; int (*pd)[2]; int ret; int rd[2]; char *txt; } FnSig;   /* 매개변수 형식 · 행렬 크기 · 돌려주는 형식 (0 = 없음) · 보이는 글자 */
extern FnSig *JB_SIGS; extern int JB_NSIG;
int fn_sig(int np, const int *pt, const int (*pd)[2], int ret, const int *rd);   /* → TY_FN + 번호 */
typedef struct { Node *def; struct Module *mod; void *env; int sig; const char *obj; int rc; void **pins; int npins; } FnRef;   /* rc: (0.10.1 클로저) 0 = 늘 있는 함수 · 1 이상 = 붙잡은 값이 있는 함수 (값이 몇 개 · 0 이 되면 지움) · pins = ref 로 붙잡은 바깥 환경 */   /* env: .jb 의 func 는 만든 자리의 파일 (오브젝트) 변수 · 라이브러리는 NULL · obj: 오브젝트의 메서드 (hero.heal) 면 그 오브젝트 id */
extern FnRef *JB_FNS; extern int JB_NFNS;
int fn_ref(Node *def, struct Module *mod, void *env, int sig, const char *obj);
int fn_clo(Node *def, struct Module *mod, void *env, int sig, void **pins, int npins);   /* 클로저 → 번호 (rc = 1) */
void fn_retain(int i); void fn_release(int i);
extern void (*JB_CLO_FREE)(FnRef *r);   /* 같은 것은 같은 번호 */
int ty_has_fn(int ty);   /* 함수 형식이거나 함수 필드를 품은 타입 (저장 · 전송 못 함) */   /* 같은 타입 · compound 의 [이름, 값] 짝 → 타입 (안 맞으면 0 · v 는 그대로) */

/* ---------- AST ---------- */
enum {
    N_NUM, N_STR, N_BOOL, N_ID, N_MEMBER, N_CALL, N_IDX, N_BIN, N_UN, N_MAT,
    N_OBJPROP, N_OBJKEEP, N_OBJVAR, N_CANOBJ,
    N_VAR, N_ASSIGN, N_EASSIGN, N_OASSIGN, N_IF, N_LOOP, N_RUN, N_FUNC, N_USE, N_LIB,
    N_DPART, N_DSET,   /* data.이름.getPart(시작, 끝) · data.이름.setPart(시작, 끝, 값); */
    N_TYPE, N_FIELD, N_FASSIGN,  /* Type 이름{ … } · 값.필드 · 값.필드 = 식; */
    N_FNREF,                     /* 함수 이름을 값으로 (dbl · g.add · hero.heal) — tdef · tmod · fnObj */
    N_LAMBDA                     /* 익명 함수 func(int x) int { … } — a = 함수 (N_FUNC · 이름 "") · 검사 뒤 N_FNREF */
};
/* 연산자: '+','-','*','/','%','<','>','l'(<=),'g'(>=),'e'(==),'n'(!=),'&'(&&),'|'(||),'!' */
/* 오브젝트 속성 키 */
enum { K_POS = 1, K_SCALE, K_COLOR, K_TEXT, K_VEL, K_ISTRIG, K_TRIGID, K_ISCOL, K_COLID, K_ANIFR, K_ZPOS, K_ZSCALE, K_ZVEL, K_ANGLE, K_ROTX, K_ROTY, K_ROTZ, K_WSQ, K_WSB, K_WPC, K_WDF, K_COLOID, K_COLPX, K_COLPY, K_COLPZ, K_ANIM, K_ANIMEND };   /* K_COLOID · K_COLPX/Y/Z = collidedObjId · collidedPointX/Y/Z (닿은 상대 · 접점 · .번호) */   /* K_WDF = wak.obj.id.deformable (가변체 · bit) */   /* K_WSQ · K_WSB = wak.obj.id.squashable · softBody · K_WPC = pieces (조각 수 · 읽기 전용) */
/* 변수 정보 (검사기) */
enum { VK_PUBLIC = 1, VK_PVAR, VK_GLOBAL, VK_TVAR, VK_RVAR, VK_LOCAL };
typedef struct Info {
    const char *name; int ty; int dims[2]; int hasDims;
    int kind; const char *mod; int runK; int param;
    const char *file, *clash; int line; int used;
    int inh;   /* jaw.extends 로 물려받은 파일 변수 (같은 형식으로 다시 선언 가능) */
    int cap;   /* 익명 함수가 붙잡은 바깥 변수: 1 = 값 복사 (읽기만) · 2 = ref (함께 씀) */
    int symX;  /* lim · solve · taylor … 의 x (그 식만의 변수 · exX) — dynFunc 몸통 검사에서 바깥 변수로 보지 않음 */
    int capd;  /* 이 변수를 익명 함수가 붙잡음 (컴파일러: C 변수로 올리지 않음 — 클로저가 칸을 읽고 씀) */
    int inf;   /* jaw.setInfinite("이름") — 무한 자릿수 int */
    struct Node *dynDecl; int dynNs;   /* dynFunc 변수: 선언 (매개변수) · 선언한 범위 깊이 (몸통은 이 깊이까지 보이는 변수만) */
} Info;
/* 명령의 대상 */
enum { M_NONE, M_JAW, M_LIST, M_BELONG, M_DIS, M_COL, M_MAG, M_CAN, M_SND, M_CAM, M_USER, M_EXT, M_METH, M_YUN, M_BOX, M_WAK, M_FLW, M_SFK, M_GLM, M_KEF, M_TRA, M_OPX, M_FNV, M_DYN };   /* M_FNV = 함수 형식 변수로 부르기 f(3) */   /* M_KEF = KefRame (키프레임 · 애니메이션 · 뼈 · wakppuBall 하위) */   /* M_METH = 오브젝트의 메서드 (hero.iceTea() · <태그>.iceTea()) */
/* jaw.now… (지금 시각 · 이 컴퓨터의 시간대): 0 년 1 월 2 일 3 요일 (0 = 일) 4 시 5 분 6 초 7 밀리초 8 Unix 초 */
int jb_core_count(void); void jb_pin_thread(const int *core, int n); void jb_thread_prio(int lv);   /* affin.c run setCore · setMultiCore */
#define JAW_NOW_LIST "nowYear, nowMonth, nowDate, nowDay, nowHour, nowMinute, nowSecond, nowMilli, nowTime, nowUtc"
int jaw_now_key(const char *name);
double jaw_now(int k);

typedef struct Module Module;
typedef struct { Node **v; int n, cap; int decl; int cb; } NodeList;   /* decl: 실행기가 씀 (0 = 아직 · 1 = var 없음 · 2 = var 있음) · cb: (컴파일러 2단계) 이 몸통을 C 로 컴파일한 것의 번호 + 1 — seq(l, 0, …) 가 jbc_body 로 대신 부름 · 0 = 해석 */
typedef struct { int ty; int dims[2]; const char *name; Info *info; const char *tyName; } Param;   /* tyName: 사용자 정의 타입 이름 (검사 전에 ty 로 바꿈) */

struct Node {
    int k, line;
    int clo;   /* run … isCloned { } — dis.cloneObj 로 만든 복제본에서만 도는 run */
    const char *file;
    /* 실행기의 변수 자리 캐시 (run.c slot_of) — 같은 환경 (id) · 같은 변수 수일 때만 씀 */
    unsigned long cId; int cN; void *cSlot;
    void *cfn;   /* (컴파일러 1단계) 이 func 를 C 로 컴파일한 것 — cgen.c 가 이어 줌 · NULL = 실행기가 해석 */
    int cIdx;   /* 변수 자리 캐시 2 — 맨 안쪽 환경의 몇 번째 칸 (+1 · 0 = 모름) · 환경이 새로 생겨도 (함수 부르기마다) 같은 자리면 바로 씀 */
    int strKey;   /* compound["이름"] — [이름, 값] 짝에서 찾음 (check.c 가 정함) */
    /* 검사 결과 */
    int ty; int dims[2]; int hasDims;
    int chk; int chkDims[2]; int hasChkDims;   /* 리스트 항목(any) 실행 확인 */
    int anyInt, anyBase, anyMat, isList;
    Info *info;
    /* 식 */
    double num; int isFloat; char raw[32];
    char *str; int lit;
    const char *name, *lib;           /* id · call · member */
    const char *id;                   /* objprop · objvar · canobj : 오브젝트 id (NULL = 자기 자신) */
    const char *prop; int key;        /* objprop / canobj 속성 */
    int keepK, keepI;                 /* objkeep : 속성(K_POS·K_SCALE·K_VEL) · 성분 0/1 */
    const char *colLib; int btn;      /* objprop colLib · canobj btn (0 · 'c' click · 'p' push · 'r' rel) */
    int hitK;                         /* objprop collidedObjId.2 · collidedPointX.1 … 의 번호 (0 = 없음 = 가운데에 가장 가까운 것) */
    int op;
    Node *a, *b, *c;                  /* bin l r · un e · idx base i j · eassign target i j */
    NodeList args;                    /* call · mat 성분 (한 줄로) */
    int nrows, *rowLen;               /* mat */
    int empty, asList, comp;          /* mat */
    /* call 부가 */
    const char *sub; int canObj, objId;
    Node *relChild, *relParent, *saveAs, *toExpr, *forExpr, *easeExpr;
    const char *asName; int asLine; Info *asInfo;
    const char *argKey;   /* 이름 붙은 값 (gph.setFuncDisplayed("p", axisY=식) 의 "axisY") · NULL = 보통 값 */
    int target; Module *tmod; Node *tdef;   /* 대상 */
    const void *ext; const char *extLib;   /* M_EXT: 사용자 라이브러리 (JDH) 의 명령어 · 값 */
    int lfind, canKey, padQ, fileEx, isMath, isStrf, splitOK, peerQ, store, storeQ, nn, nnQ, nup, nupQ, npp, nppQ, avm, avmQ, symQ, symV, lm, wakQ, flQ, sfQ, kefQ, page, pageQ, traQ, inQ;   /* page = Use PageJaw 의 명령 · pageQ = isClicked */
      /* lm = Use Locmitt 의 명령 · store = Use Store 의 명령 · storeQ = 그 값 (has · count · length) · nn = Use Neuron 의 명령 · nnQ = 그 값 (loss · accuracy · classify …) · nup = Use NeuronPlus 의 명령 · nupQ = 그 값 (lang · kind · kindOf · metric …) */
    int notPeer;  /* 실행기: peer_stmt 가 아닌 이름 (캐시) */
    int jawJump;  /* 실행기: 0 = 아직 · 1 = break · 2 = return · 3 = 그 밖 */
    int asQ;      /* as ("이름") — jaw.copyFileData */
    int jw;       /* setJWST · addJWST 의 둘째 값이 바로 쓴 글: 1 + 글 안의 %변수% 수 (값은 셋째부터 붙임 · jwst.c) */
    Node *lnode;                      /* 리스트 명령 · .length · .find 의 리스트 변수 */
    int ret, retTy, retDims[2];       /* return(값) */
    Node *jump; int jumpIsBreak;      /* break() · return() 대상 */
    int jumpTarget;
    const char *taskPath, *imgPath, *fontPath, *tlPath;
    const char **folderNames, **folderPaths; int nfolder;
    Info *jinfo; const char *jname;
    int belongOk; const char *gotoLabel;
    int oje;                          /* obJector 별칭으로 부른 명령 (만든 2D 오브젝트는 UI) */
    int extOk, tagCall;   /* jaw.extends 가 run{ } 맨 위 · <태그>.메서드(…) */
    /* 문장 */
    const char **capN; char *capRef; int ncap;   /* 익명 함수가 붙잡는 바깥 변수 (이름 · ref 면 1) — 검사기가 정함 */
    const char **refN; int nref;                 /* func(…) 형식 ref(a, b) { } 의 이름들 */
    Node *expr;                       /* var init · assign · eassign · oassign 값 · if cond · loop cond */
    Node *ms;
    NodeList body, then, els; int hasEls;
    int elseIf;
    int pub;
    int tyLit, tyOk;  /* 형식 낱말을 값 자리에 (jaw.transmittToOther · jaw.TmCn 의 마지막 값) — str = "int" · "matrix[2, 3]" … */
    int matF;   /* 행렬 함수: 1 revMatrix · 2 determinant (0.11.1) */
    int cpx;    /* N_FIELD: 복소수의 1 = .rl · 2 = .im · N_NUM: 1 = 허수 글자 (3i) · N_CALL abs: 1 = 복소수의 크기 */
    void *qc;   /* quatro 글자를 읽어 둔 것 (Q256 · 처음 쓸 때) */
    int qd;     /* quatro (256 비트) 로 계산: N_NUM = 글자에서 바로 읽음 · N_BIN · N_UN · N_CALL (수학 함수) */
    int big;    /* 이 식이 jaw.setInfinite 변수를 씀 → 무한 자릿수로 계산 (검사가 끝난 뒤 정함 · 컴파일러는 이 몸통을 해석기에 맡김) */
    int dyn; unsigned char *dynOld;   /* var dynFunc call f(형식 a, …) — 매개변수마다 1 = 이미 있던 변수를 씀 (검사기가 정함) */
    int house;  /* var house — 변수 집 (jaw.setVarHouse 의 공유 버퍼) 안에 사는 변수 */
    int priv;   /* var private — run 안에서만 · obj.id 로 못 읽음 · 같은 run 에서 다시 실행되면 오류 */
    Param *params; int nparams;
    const char *alias, *libId, *parent;
    const char *tyName; int fld, recCtor;   /* var · func 의 사용자 정의 타입 이름 · N_FIELD 의 필드 번호 · 타입 이름(…) = 만들기 (TY_REC + 번호) */
    NodeList fields;                        /* N_TYPE: 필드 (N_VAR) */
    const char *fnObj;                      /* N_FNREF: 오브젝트의 메서드 값 (hero.heal) 의 오브젝트 id */
};

typedef struct { const char *alias; const char *lib; } UseEnt;
struct Module {
    const char *name;       /* 라이브러리 id · 코드 파일은 "@경로" */
    const char *file;
    int isLib;
    NodeList ast;
    UseEnt uses[64]; int nuses;
    const char *parentId;
    /* 검사기 */
    struct InfoMap *globals;
    Node **funcs; int nfuncs;
    int bound, sceneBound;
    Module *ext; int extLine, funcsDone, checked;   /* jaw.extends("부모.jb") 의 부모 · 함수 표 (물려받은 것 포함) · 검사함 */
    struct { int scene; const char *id; } belong[16]; int nbelong;
    struct { const char *name; int line; } labels[512]; int nlabels; int labelsBuilt;
    int *stmtLines; int nstmt; int stmtBuilt;
};
const char *mod_use(Module *m, const char *alias);   /* 별칭 → 라이브러리 id (없으면 NULL) */
int mod_uses_lib(Module *m, const char *lib);

NodeList jb_parse(Tok *toks, int ntok, const char *file, int isLib);
void nl_push(NodeList *l, Node *n);
Node *node_new(int k, int line, const char *file);

/* ---------- 프로젝트 ---------- */
typedef struct { char *path; char *text; size_t len; } SrcFile;
typedef struct { const char *id; const char **files; int n; } Belong;
typedef struct {
    char *root;
    char *name, *main;
    SrcFile *files; int nfiles;
    Module **libs; int nlibs;
    int oje;                          /* obJector 를 쓰는 프로그램 (3D · 2D 는 UI 로만) */
    int pad;                          /* 게임패드 명령을 씀 (pad.c) */
    int gl;                           /* GLManager glm.setGL; — 3D 를 GPU 로 */
    Module **tasks; int ntasks;
    Info **publics; int npublics;
    Belong *belongs; int nbelongs;            /* 오브젝트 id → 귀속 파일 */
    Belong *sceneBelongs; int nsceneBelongs;  /* 장면 → 파일 */
    struct { const char *id; Info **v; int n; } *objVars; int nobjVars;
    Info **parentVars; int nparentVars;
} Project;
extern Project P;
SrcFile *proj_file(const char *path);
void proj_put(const char *path, const unsigned char *data, size_t len);   /* 메모리 안의 파일 (모델 안에 든 그림) */
const char *proj_text(const char *path);
char *path_resolve(const char *raw, const char *fromFile);
int jwst_type(const char *s, int *dims);   /* 형식 낱말 → TY_ (jwst.c · 없으면 0) */
int jwst_pct(const char *p);               /* p = '%' → %이름% 의 이름 길이 (아니면 0) */
Module *lib_by_id(const char *id);
Module *task_by_path(const char *path);
Module *jb_snippet(const char *src);   /* JawHelper 의 jawCall */
int rt_foreign_kind(const char *path);   /* 1 = .py · 2 = .c · .cpp · 0 = 그 밖 */
const char *rt_run_id(Node *run, Module *m);   /* (run.c) run call 이름 · 없으면 파일 경로 + 차례로 만든 고정 16진수 xxxx-xxxx-xxxx-xxxx */
void jb_build(void);                      /* 불러오기 · 검사 */
void jb_check(Module *m);

/* ---------- 실행 ---------- */
void jb_run(void);
double jb_now(void);
extern const char *JB_EXE_DIR;

/* 수학 · 문자열 함수 */
int math_n(const char *name);             /* 매개변수 개수 (-1 = 없음) */
const char *math_r(const char *name);     /* "float" "int" "same" "num" */
double math_call(const char *name, double *x);
double jb_rt(double x, double n);   /* rt(x, n) — n 제곱근 (builtins.c) */
int strf_n(const char *name, const char **sig, int *rty);
Value strf_call(const char *name, Value *a);

/* 키 이름 */
const char *key_canon(const char *n, char *buf, size_t bn);

#endif
