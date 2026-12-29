/* 실행기 내부 — run.c (언어) · gfx.c (오브젝트 · 물리 · 장면 · 카메라) · render.c (SDL 화면 · 입력) · audio.c (소리) 가 함께 씀 */
#ifndef RT_H
#define RT_H
#include "jb.h"
#include <pthread.h>
#include <stdarg.h>
#define ENVON(n) (__extension__ ({ static int v_ = -1; if (v_ < 0) v_ = getenv(n) != NULL; v_; }))   /* 시험용 환경 변수: 처음 한 번만 읽음 (입자 · 삼각형마다 getenv 가 느림) */

/* ---------- 옵션 ---------- */
typedef struct { int winW, winH, fullscreen, checkOnly, mute, sysLog; const char *shot; double shotAt; const char *keys; int box, debug, hide; } RtOpt;   /* debug = --debug (JawBreaker Dev. 의 디버거 · run.c 의 dbgCheck) */
extern RtOpt RT_OPT;
void rt_show_error(const char *file, int line, const char *msg);
void rt_sys(const char *fmt, ...);   /* 시스템 메시지 (--log 일 때만) */
const char *jb_win_ui_lang(void);   /* Windows 표시 언어 코드 (winpick.c) */
int jb_win_pick(int save, const char *defName, char *out, size_t outn);   /* Windows 저장 · 열기 창 (winpick.c) */
extern const char *jb_pick_exts;   /* 열기 창 종류 ("png|jpg") — jaw.openExFile 이 잠깐 정함 */

/* ---------- 차례 (한 번에 하나의 실행만 · 메인 스레드도 같이 줄 섬) ---------- */
void gil_lock(void);
void gil_unlock(void);
int gil_waiters(void);
void gil_yield(void);
void house_flush(void); void house_load(void);   /* 변수 집: JB 칸 → 버퍼 · 버퍼 → JB 칸 (C · 파이썬을 부르기 전 · 뒤 · 차례가 바뀔 때) */
int house_find(const char *name, int *ty, int *r, int *c, void **p);   /* 집 변수의 자리 (없으면 0) */
void rt_wait_tick(void);             /* 다음 내부 틱 (4ms) 까지 쉼 */
void rt_wait_frame(void);            /* 다음 화면 프레임까지 쉼 */
void rt_sleep_ms(double ms);         /* 최대 ms 쉼 */
void rt_tick_signal(void);
void rt_frame_signal(void); void rt_frame_settle(double maxMs);
extern volatile long RT_FRAME;       /* 화면 프레임 번호 (fN) */

/* ---------- 실행 ---------- */
typedef struct Tk { volatile int dead, paused, ended; struct Tk *up; const char *runId; struct Node **privDone; int nprivDone; int scn; struct PrivSeed *seed; int nseed; } Tk;   /* privDone = 이 run 에서 이미 실행한 var private 선언 */   /* ended = run 몸통이 끝남 (jaw.runState) */   /* up = 바깥 (파일 · 오브젝트 · deBug) · runId = run{ } 하나의 것 (jaw.breakRun · freezeRun · reviveRun) */
static inline int tk_dead(const Tk *t) { for (; t; t = t->up) if (t->dead) return 1; return 0; }
static inline int tk_paused(const Tk *t) { for (; t; t = t->up) if (t->paused) return 1; return 0; }
typedef struct Slot { const char *name; int ty; int dims[2]; Value v; int pins, orphan, priv, house, inf; } Slot;   /* inf = jaw.setInfinite 가 고른 int (값 = V_BIG) */   /* house = var house 칸 번호 + 1 (0 = 아님) */   /* priv = var private (obj.id 로 못 찾음) */   /* pins = ref 로 이 칸을 붙잡은 클로저 수 · orphan = 환경은 놓였고 클로저만 이 칸을 가짐 */
typedef struct PrivSeed { struct Node *n; const char *name; int ty, dims[2]; Value v; } PrivSeed;   /* 복제본의 var private 처음 값 = 복제한 순간 원본의 값 (Tk.seed · 귀속 파일마다) */
typedef struct Dc { int n; } Dc;
typedef struct Env {
    struct Env *p;
    Slot **s; int n, cap, nalloc;   /* nalloc = s[0 .. nalloc) 의 Slot 은 만들어 둔 것 (풀에서 다시 쓸 때 그대로 씀) */
    int hasSelf; const char *self;   /* 귀속된 오브젝트 id */
    Tk *tk;
    Dc *dc;
    struct Env **runEnvs; int nrun, caprun;
    unsigned long id;   /* 만들 때마다 새 번호 — 변수 자리 캐시 (Node.cId) 가 같은 환경인지 */
} Env;
Env *env_new(Env *p);
Slot *env_get(Env *e, const char *n);
Slot *env_def(Env *e, const char *n, int ty, const int *dims, Value v);
const char *env_self(Env *e);         /* NULL = 귀속 안 됨 */
void env_add_run(Env *e, Env *r);

/* 실행 신호 */
enum { S_OK, S_BREAK, S_CONT, S_RET, S_GOTO, S_SEND, S_DEAD };
typedef struct {
    int sig; Node *jump; int gotoLine, gotoAt; const char *gotoFile; Value ret; const char *send;
    int sync; Node *syncNode; double syncStart;
    long ops; double sliceT;
    const char *selfNow;
    Node *idOvNode; const char *idOv;
    struct Obj *curObj;
} Ctl;
extern __thread Ctl C;

#if defined(__wasm__) || defined(__EMSCRIPTEN__)
#define JB_TLS
#else
#define JB_TLS _Thread_local   /* 스레드마다 따로 (그림자 광선 캐시 등) */
#endif
void jb_pfor(int n, void (*fn)(void *, int, int), void *cx, int mn);   /* gfx.c 일꾼 스레드로 [0, n) 나눠 돌림 · mn 보다 적으면 한 스레드 */
int cgen_write(const char *path); void cgen_link(void);   /* cgen.c — 컴파일러 1단계 */
#define RT(n, ...) jb_fail((n)->file, (n)->line, __VA_ARGS__)
Value ev(Node *e, Env *env);
Value *ev_refw(Node *e, Env *env);        /* 바꾸려고 찾음 — 길의 리스트를 혼자 쓰게 (복사 지연) */
Value *ev_ref(Node *e, Env *env);         /* 복사하지 않고 읽음 (없으면 NULL) */
double evn(Node *e, Env *env);            /* 숫자 */
char *evs(Node *e, Env *env);             /* String(값) — malloc */
int exec(Node *s, Env *env);
int seq(NodeList *l, int i, Env *env);
int block(NodeList *l, Env *env);
Value co(Value v, int ty);
Value co_move(Value v, int ty);   /* co 와 같지만 v 를 가져감 (복사 없음) */
Value dflt(int ty, const int *dims);
Slot *slot_of_slow(Info *info, const char *name, Env *env, Node *n);
/* 빠른 길: 노드의 자리 캐시 (공용 · pvar 는 캐시를 채우지 않으므로 cId 가 0 = 맞지 않음 · 환경 id 는 1 부터) */
static inline Slot *slot_of(Info *info, const char *name, Env *env, Node *n) {
    if (n && n->cId == env->id && n->cN == env->n) return (Slot *)n->cSlot;
    if (n && n->cIdx > 0 && n->cIdx <= env->n && env->s[n->cIdx - 1]->name == name && (!info || (info->kind != VK_PUBLIC && info->kind != VK_PVAR))) return env->s[n->cIdx - 1];   /* 순번 캐시 (함수 부르기마다 새 환경) */
    return slot_of_slow(info, name, env, n);
}
/* 밖의 프로그램 (백엔드) — peer.c */
int peer_stmt(Node *c, Env *env, int *st);
Env *rt_run_env(Env *parent, Node *run, Module *m);   /* run{ } 하나의 환경 — 제 Tk (바깥에 이어짐) · id 등록 */
int rt_run_ctl(const char *id, int op);
int runDisOk(const char *file);   /* 그 파일이 DisPlayer · obJector 를 씀 ("run.오브젝트" 꼴) */   /* 0 break · 1 freeze · 2 revive · 3 상태 (0 돎 · 1 얼림 · 2 끝남) → 0 ~ 2 이 바꾼 run 수 · (-1 = 그런 run 이 없음) · id = "run" (일반 코드의 run) · "run.오브젝트" (그 오브젝트에 귀속된 run · 첫 점에서 나눔) */
const char *rt_run_self(Env *env);                    /* 지금 run 의 id ("" = run 밖) */
void rt_debug_task(const char *path, const char *id, Tk *up); void rt_debug_term(const char *id); Value rt_debug_value(const char *id, int k);   /* jaw.deBug · termDebug · id.bug… (run.c) */
extern Env *PUB;   /* public 변수 */
int jwst_stmt(Node *c, Env *env); Value jwst_val(Node *e, Env *env);   /* jaw.setJWST … (jwst.c) */
void jwst_touched(const char *path);   /* 이 실행이 파일을 새로 씀 → 그 파일을 연 openJWST 문서는 다시 열어야 함 */
const unsigned char *rt_read_bytes(const char *path, size_t *len);
typedef struct OutF OutF; typedef struct JwDoc JwDoc; typedef struct JwOut JwOut;
OutF *rt_out_open(const char *path); void rt_out_put(OutF *o, const char *b, size_t n); int rt_out_done(OutF *o);   /* 큰 파일을 조금씩 쓰기 (u06_builtins.c) */
/* JWST 를 엔진 안에서 (jwst.c · nplus.c 가 씀) */
JwDoc *jwx_doc(Node *a, Env *env, char kind, const char *fn); JwDoc *jwx_tmp(void); void jwx_reset(JwDoc *d, int last); int jwx_nkids(JwDoc *d, int k); int jwx_kid(JwDoc *d, int k, int i); int jwx_has(JwDoc *d, int k); JwDoc *jwx_at(const char *path, Node *a, int *k, int *par); int jwx_add(JwDoc *d, int k);
const char *jwx_get(JwDoc *d, int k, const char *name); void jwx_put(JwDoc *d, int k, const char *name, const char *v, int front, Node *c); void jwx_cut(JwDoc *d, int k, const char *name); void jwx_done(JwDoc *d);
JwDoc *jwx_open(const char *path, Node *c, Env *env); int jwx_count(JwDoc *d); int jwx_last(JwDoc *d); JwDoc *jwx_item(JwDoc *d, int i, Node *c); void jwx_free(JwDoc *d);
void *jwx_src(const char *path, Node *c); int jwx_getc(void *r); int jwx_peek(void *r); int jwx_line(void *r); void jwx_rewind(void *r); void jwx_srcEnd(void *r);
JwOut *jwx_wopen(const char *path, JwDoc *like, Node *a); void jwx_wput(JwOut *o, JwDoc *d); int jwx_wend(JwOut *o, int last);
int nup_stmt(Node *c, Env *env, int *st);   /* Use NeuronPlus call nup; (nplus.c) */
Value nup_query(Node *e, Env *env);
int npp_stmt(Node *c, Env *env, int *st);   /* Use NeuronPP call npp; (text/write.c · nplus.c 가 포함) */
Value npp_query(Node *e, Env *env);
int store_stmt(Node *c, Env *env, int *st);   /* Use Store call db; (store.c) */
Value store_query(Node *e, Env *env);
int nn_stmt(Node *c, Env *env, int *st);   /* Use Neuron call nn; (neuron.c) */
Value nn_query(Node *e, Env *env);
extern _Thread_local int JB_NANOK;   /* 1 = 수학 함수의 범위 밖 · 0 으로 나눔을 오류 대신 NaN (advMath 그래프를 계산하는 동안만) */
Value sym_query(Node *e, Env *env);   /* dfc · lim (advmath.c) */
Value sym_formula(Node *e, Env *env); Value sym_coefs(Node *e, Env *env);
int avm_stmt(Node *c, Env *env, int *st);   /* Use advMath call avM; (advmath.c) */
Value avm_query(Node *e, Env *env);
void avm_frame(void); int avm_open(void); int avm_event(void *sdlEvent);   /* 복소평면 창 (주 스레드 · 화면 차례마다 · advmath.c) */
Q256 avm_evq(Node *a, Env *env);   /* setQuatroMode: 실수 식 (2 * pi() · sqrt(3)) 을 256 비트로 (advmath.c) */
Value adv_eigen(const double *a, int n, int vecK, Node *e);
Value adv_eigenQ(const Mat *a, int n, int vecK, Node *e);   /* setQuatroMode: 256 비트 (그림자 comp) */   /* compEigenValues (vecK 0) · compEigenVector (vecK = 1 부터) */
const char *rt_read_text(const char *path);              /* 이번 실행에서 쓴 파일 → 프로젝트 파일 (없으면 NULL) */
int rt_write_text(const char *path, const char *text);   /* overWriteFile 과 같은 곳 · 쓸 수 없는 경로면 0 */
/* PageJaw (page.c · 0.10.0a) — 웹페이지 블록 */
enum { PG_TITLE, PG_TEXT, PG_IMAGE, PG_LINK, PG_BUTTON, PG_SPACE, PG_CANVAS };
typedef struct { int k; char *id, *text, *url, *color; int w, h, clicks; } PgItem;
int page_stmt(Node *c, Env *env, int *st);
Value page_query(Node *e, Env *env);
void pg_view_set(double x, double y, int px, int py); double pg_view(int axis);   /* pj.viewingX · viewingY (0 · 1) · pcdX · pcdY (2 · 3) */
int rd_pcd(double *m);   /* 페이지 좌표 변환 (render.c · Emulator 의 pcd 명령) */
void pg_lock(void); void pg_unlock(void); int pg_on(void); int pg_seq(void); PgItem *pg_items(int *n);
const char *pg_bg(void); const char *pg_fg(void); const char *pg_title(void); const char *pg_scroll_req(int *seq);
int pg_canvas(int *w, int *h); void pg_click(const char *id);
Value wak_query(Node *e, Env *env);   /* wak.getVunerable([x, y, z], "id") */
int rd_gl_on(void); Value flu_query(Node *e, Env *env);   /* fl.count("id") (Fluwery) */
Value ter_query(Node *e, Env *env);   /* tra.heightAt · slopeAt (Terra) */
Value kef_query(Node *e, Env *env);   /* kef.event("id") (KefRame) */
Value sfk_query(Node *e, Env *env);   /* sf.density("id", 자리) · sf.total("id") (SteamFunk) */
/* SteamFunk (기체 · 격자): render.c 가 읽는 부분 — 칸 가운데 i 의 세계 자리 = lo + (i + 0.5) × cs · 2D 는 N[2] = 1 */
typedef struct Gas { const char *id; struct Obj *o; int dim, N[3]; double cs, lo[3], opac; float *d, *T; char color[8], hot[8]; int hasHot; void *tex; unsigned char *px; int dirty; const unsigned char *sol; } Gas;   /* sol = 몸에 막힌 칸 (그리기: 표면까지 기체를 채움) */
void rd_gas_gone(struct Gas *g);   /* render.c: 기체 텍스쳐를 놓음 */
/* Terra (Use Terra call tra; · obJector 하위 · 지형 · terra.c): 높이 격자 (꼭짓점 nx × nz · 세계 단위 높이 = 바닥에서) + 겹 (텍스쳐 8개까지 · 높이/경사 규칙 · 스플랫 맵 · 칠하기)
 *   그림 = render.c 가 32 칸 조각마다 거리에 맞춘 LOD + 치마 (틈 가림) · 조각 텍스쳐는 겹을 미리 섞어 구움 (SDL 2 는 UV 반복 · 여러 겹 한 번에가 없음) · 충돌 = jook (gfx.c) */
#define TER_CH 32
#define TER_MAXV 1025      /* 한 변의 꼭짓점 수 한도 기본값 (tra.setTerrainLimit 로 17 ~ TER_LIMMAX) */
#define TER_LIMMAX 4097
extern int TER_LIM;
typedef struct TerLay { const char *img; unsigned char *px; int w, h, tried; unsigned char *mp[12]; int mw[12], mh[12], nm; double tile; int rule; double h0, h1, s0, s1; } TerLay;
void ter_lay_free(TerLay *L);
typedef struct TerChunk { int ver; float ymin, ymax; void *tex; int bver, bres, seen; float *gr; int ngr, gver, ggen; float gfr; unsigned char *gf; int gfver, gfgen; unsigned rb; int rbn; unsigned rbk; int rbs; double rbT; void *otex; double fade0; unsigned grb[8]; int grn[8]; float grh[8]; unsigned grk; unsigned char *spx; int sres; void *ntex; unsigned char *npx; int nres, nver, nrow, nearF; unsigned char *nmp; int nmip; } TerChunk;   /* nearF = 그릴 거리 안에 있던 마지막 프레임 (시야 밖이어도 · 화면 돌릴 때 버리지 않게) */   /* ntex · npx = 여러 프레임에 나눠 올리는 중인 큰 그림 (nrow 줄까지 올림) */   /* spx = 작은 (≤ 64) 구운 그림 사본 (먼 조각 묶음 그림을 이어 붙일 때) */   /* gr = 풀 포기 (TER_GRF 개씩) · gver · ggen = 만든 때의 ver · 풀 판 */   /* ver = 데이터가 바뀔 때마다 + 1 · tex · bver · bres = render.c 가 구운 텍스쳐 */
typedef struct TerGrass { int layer; const char *img; unsigned char *px; int w, h, tried; void *tex; void *texL[3]; double dens, h0, h1; unsigned char tint[3]; int tset; float avg[3]; int avgok; } TerGrass;   /* tint = setGrassColor (tset 0 = 흰색 = 그림 그대로) */   /* 풀 — 겹 layer 의 몫만큼 자람 · img "" = 기본 풀잎 그림 · dens = 1 제곱 단위마다 포기 수 · 높이 h0 ~ h1 */
#define TER_GRF 11   /* 풀 포기 하나 = x y z 높이 cos sin 판 번호 흔들림 위상 · 차례 (0 ~ 1 · 멀면 앞쪽 몫만 그림) · 벽 기울기 tx tz (벽면 바깥쪽 · 키에 곱함) */
typedef struct Terra { const char *id; struct Obj *o; int cliff1; double cliffS; int nx, nz; double lo[3], ext[3], dx, dz; float *h; float (*n)[3]; unsigned char *paint; TerLay L[8]; int nl; unsigned char *splat; int sw, sh; int cnx, cnz; TerChunk *ch; char color[8];
    TerGrass G[8]; int ng, gver, gmod; double gwind[2], gwk, grange, gr0, gdem; long gfr; unsigned char *gtint; float *gsc; unsigned char *hole; int *hch; void *fb; int nfb; void *det; } Terra;   /* fb = 먼 조각 묶음 (render.c) */   /* hole = 동굴 입구 (칸마다 1 = 그리지 않음 · 동굴 메쉬가 대신) · hch = 조각마다 구멍 칸 수 */   /* gtint = tintGrass (꼭짓점마다 RGB + 몫) · gsc = scaleGrass (꼭짓점마다 키 배율 · 처음 1) */
extern Terra **TERS; extern int nTERS;
Terra *ter_new(const char *id, const double *pos, const double *ext, int nx, int nz);
void ter_free(Terra *T);
int ter_png(Terra *T, const unsigned char *b, size_t len);         /* 회색 높이 그림 → 높이 (그림 크기 = 격자 · 1025 넘으면 줄임) — 0 = 읽지 못함 */
void ter_noise(Terra *T, int seed, double rough);
double ter_wnoise(int seed, double rough, double fq, double x, double z);   /* 월드 잡음 (세계 좌표 · 0 ~ 1) */
void ter_dirty(Terra *T, int i0, int j0, int i1, int j1);          /* 법선 · 조각 범위 다시 · 텍스쳐 다시 굽기 */
int ter_at(const Terra *T, double x, double z, double *y, double *n);   /* 세계 x · z 의 높이 (세계 y) · 법선 — 밖이면 0 */
void ter_raise(Terra *T, double x, double z, double r, double amt);
void ter_flatten(Terra *T, double x, double z, double r, double y);
void ter_smooth(Terra *T, double x, double z, double r, double k);
void ter_set(Terra *T, double x, double z, double y);
void ter_paint(Terra *T, int L, double x, double z, double r, double k);
void ter_bake(Terra *T, int cx, int cz, int res, unsigned char *out);   /* 조각 텍스쳐 (RGBA · res × res) */
void ter_bake_prep(Terra *T); void ter_bake_pause(void); void ter_bake_resume(void); void ter_bake_step(double ms);
int ter_bake_poll(Terra *T, int k, int res, int ver, unsigned char **px, int *rres, int *rver);   /* 뒤 스레드 굽기 */
int ter_occluded(const Terra *T, const double *eye, const double *p);    /* 눈 → p 사이를 지형이 가림 */
int ter_save_png(const Terra *T, const char *path, int splat);           /* (ModelList) 높이 / 칠한 겹 그림 저장 */
int ter_png_size(const unsigned char *b, size_t len, int *w, int *h);
/* Terra 동굴 (cave.c) — 희소 16³ 조각 · 파낸 값 c (양수 = 공기) · 메쉬 · 하늘빛 · 지형 구멍 */
typedef struct CaveCh { int ci, cj, ck; float *c; unsigned char *sky; int dirty; const char *oid; int skymax; } CaveCh;
typedef struct Cave { const char *id; Terra *T; double cs, far; CaveCh **ch; int nch, capch; int *ht; int hcap; CaveCh *last; const char *tex[3]; double tile[3]; int ver; int solid; double bc[3], bh[3], lo; double (*rooms)[6]; int nrooms, croom; } Cave;   /* solid = 지형 없는 바위 덩어리 (가운데 bc · 반 크기 bh 안이 바위) · lo = 덧붙인 바위의 가장 낮은 값 (−12 칸) · rooms = 큰 방 [x, y, z, rx, ry, rz] (cave.<id>.rooms) */   /* tex/tile: 0 벽 · 1 바닥 · 2 천장 */
typedef double (*CaveSd)(const void *u, const double *p);   /* 모양 안 = 양수 (겉까지 거리쯤) */
#define OPX_MAX 64   /* optix 빛 (opx.setLight) — 점광 · 방향광 (원뿔) · 동굴 바위에 그림자 */
typedef struct { double p[3], c[3], s, d[3], ang; char aim[64]; int spot; int sc; } OpxL;   /* aim = 비출 모델 id (비면 d 방향) · ang = 원뿔 전체 각 (도) */
typedef struct { double p[3], c[3], rad, str, t0, d[3], ang; int gen, dem, dir; char aim[64]; int sc; } OpxSpark;   /* dir = 방향이 있음 (d 또는 aim 쪽으로 · 빛은 원뿔 · 빛 조각은 그쪽으로 늘어남) */   /* opx.setSpark — 자리 · 색 (0 ~ 1) · 반지름 · 세기 · 시작 (perf_now ms) · 켜지는 · 꺼지는 시간 (ms) */
#define SPARK_MAX 512
/* dis/oje.setParticle — 한 번에 뿌리는 입자 (위치 · 속도 · 남은 수명 · 크기 · 색 · 텍스쳐 칸) · 그리기 쪽이 프레임마다 움직임 */
typedef struct { float p[3], v[3], age, life, s[2], uv[4]; unsigned char c[3], dim, grav, col; void *img; } Ptc;
#define PTC_MAX 16384
extern Ptc PTCL[PTC_MAX]; extern int nPTCL;
/* dis/oje.setVector("vid", "a", "b") — 두 오브젝트를 잇는 선 (둘이 움직이면 따라감) · setLine("vid", 굵기, 색) 으로 그림 */
typedef struct { const char *id, *a, *b; double th; unsigned char c[4]; int dim; } VLine;
#define VLN_MAX 1024
extern VLine VLN[VLN_MAX]; extern int nVLN;
int gfx_vline_end(const VLine *L, int k, double *p);   /* k 0 = a · 1 = b 의 가운데 (3D 는 x y z) · 없으면 0 */
typedef struct { float p[3], v[3], age, life, r0, a, rs, uv[4]; unsigned char c[3], dim; void *img; } FogP;   /* 점 안개 덩어리 (oje · dis.setFog) */
#define FOGP_MAX 4096
extern FogP FOGP[FOGP_MAX]; extern int nFOGP;
void gfx_fog_step(int dim, double dt);   /* 안개 뿜기 · 움직이기 (그리기 쪽이 프레임마다 부름) */
double gfx_fog_inside(const double *eye, float *rgb);   /* 카메라가 안개 덩어리 안 → 덮는 진하기 0~1 (색 rgb 0~255) */
void gfx_ptc_collide(int dim, double dt);   /* setParticle 의 interferedWithCollider: 이 차원의 입자를 콜라이더 (3D = jook 몸 · 지형 · 2D = colliders) 밖으로 밀고 튕김 */
extern OpxSpark SPKS[SPARK_MAX]; extern int nSPKS;
extern OpxSpark SPK2[SPARK_MAX]; extern int nSPK2; extern OpxL OPX2[OPX_MAX]; extern int nOPX2; int *opx2f(int sc); void rd_afi_set(struct Obj *o, double str, double sec, int gap); int gfx_shown(struct Obj *o); void rd_afi_get(const struct Obj *o, double *v); int opx2scn(void);   /* 2D 는 장면마다 따로 (.sc) · opx2f = 그 장면의 [블룸, 전체 섞기] */
#define OGLOW_MAX 64
extern char OGLOW_ID[OGLOW_MAX][64]; extern double OGLOW_S[OGLOW_MAX]; extern int nOGLOW;   /* opx.setObjGlow — 겉면이 빛나고 둘레를 비추는 오브젝트 (세기 = opx.setLight 와 같은 식) */
extern OpxL OPX[OPX_MAX]; extern int nOPX; extern unsigned OPX_VER; extern int OPX_RT, OPX_PX, TRA_QLT, OPX_SHADER, OPX_REFR, OPX_BLOOM, OPX_AO, OPX_SHADOW, OPX_SHLV, OPX_LSH, OPX_BLEND, OPX_HDR, OPX_TONE; extern double OPX_EXPO, OPX_GOD; void rd_mat_changed(void); extern int OPX_ENV; int rd_env_map(const unsigned char *data, int n); int rd_env_zone(const char *id, const double *c, const double *s); int rd_env_zone_off(const char *id);   /* 재질이 바뀜 → 기억한 GPU 항목 버림 */
typedef struct { int on; float b, c, s, w, g, t[3], tk, vk, vr; const char *fx; } ColGrade; extern ColGrade CGR[2];   /* 색 보정: [0] = dis. (2D 오브젝트 뒤 · UI 앞) · [1] = oje. (3D 뒤) */
#define M3BM(m) ((m)->blend == 8 ? 0 : (m)->blend ? (m)->blend : OPX_BLEND)   /* 섞기 방식: blend 0 = 전체 값 따름 · 1–7 = 방식 · 8 = 따로 보통 */
typedef struct { int on; double ang, rad, str; char tex[256]; } SkyBody; extern SkyBody SKY_SUN, SKY_MOON;
typedef struct { int on, ult; char tex[256]; double h, dir[2], rate; } SkyCloud; extern SkyCloud SKY_CLOUD;   /* tra.setCloud (구름층) */   /* tra.setSun · setMoon (하늘 · 시간대) */ extern double OPX_TR;   /* OPX_SHADER = opx.setShader (사실적 빛 · 기본 1) */   /* opx.setRealTransRate (1 = 유리처럼 · 0 = 불투명) */
extern Cave **CAVES; extern int nCAVES; int cave_surf_open(const Terra *T, double x, double z); double cave_surf_val(const Terra *T, double x, double z); double cave_min_cs(const Terra *T);
Cave *cave_new(const char *id, Terra *T, double cs);
double cave_base(const Cave *C, double x, double y, double z);   /* 바탕 (지형 아래 · 바위 덩어리 안 = 양수) */
double cave_den(const Cave *C, double base, double c);   /* 바위 밀도 = max(min(바탕, −c), −c − 8 칸) · 양수 = 바위 */
void cave_room_add(Cave *C, const double *c, const double *r);
Cave *cave_of(const char *id);
CaveCh *cave_chunk(Cave *C, int ci, int cj, int ck, int make);
void cave_apply(Cave *C, const double *lo, const double *hi, CaveSd f, const void *u, int fill, double rough, double rsz, double soft);
double cave_val(Cave *C, double x, double y, double z);
int cave_in(double x, double y, double z);
int cave_skip_ter(const Terra *T, const double *p);
int cave_holes(Terra *T);
void cave_light(Cave *C);
double cave_sky_pt(Cave *C, double x, double y, double z);
double cave_sky_at(double x, double y, double z);
struct Model3 *cave_mesh(Cave *C, CaveCh *h, double *org);
void cave_sky_mesh(Cave *C, struct Model3 *md, const double *org);
int cave_save(Cave *C, const char *path, const double *lo, const double *hi);
int cave_drop(Cave *C, const double *lo, const double *hi);
unsigned char *cave_pack(Cave *C, const double *lo, const double *hi, size_t *len);
int jb_write_proj(const char *raw, const char *from, const unsigned char *b, size_t n, char **outPath);   /* run.c: 프로젝트 폴더에 씀 (overWriteFile 과 같은 규칙) · 0 = 쓸 수 없는 경로 */
int cave_load(Cave *C, const unsigned char *b, size_t len);
int cave_ray(Cave *C, const double *o, const double *d, double maxT, double *hit);
int cave_blocked(const double *a, const double *b);   /* 눈 a → b 사이를 동굴 바위 (지형 포함) 가 막음 — 가린 동굴 조각 · 물체 건너뜀 · jook 가림 */
extern int CAVE_VER;
int ter_splat(Terra *T, const unsigned char *b, size_t len);   /* R G B A = 겹 1 ~ 4 */
void ter_retex(Terra *T);   /* 겹이 바뀜 → 모든 조각 텍스쳐 다시 */
void ter_weights(const Terra *T, int i, int j, float *w8);   /* 꼭짓점 (i, j) 의 겹 몫 8 개 (합 1) */
unsigned char *ter_grass_px(TerGrass *g, int *w, int *h);
void ter_grass_far(Terra *T, int cx, int cz, unsigned char *out);   /* 조각의 꼭짓점마다 풀 덮임 (RGB = 풀 평균 색 · A = 덮임 0 ~ 255 · 일정 이상 덮인 땅만) */   /* 풀 그림 (RGBA · 없으면 기본 풀잎) */
int ter_grass_gen(const Terra *T, int cx, int cz, float **out, double frac);
void ter_grass_tint(Terra *T, double x, double z, double r, const int *rgb, double k);   /* tra.tintGrass */
int ter_poly_brush(Terra *T, const double (*tris)[9], int nt, int type, double w, double v, double soft, int ease, int *box, unsigned char **mask);   /* tra.polyBrush · box = 바뀐 칸 · mask = 발자국 */
void ter_grass_clear(Terra *T, double x, double z, double r);   /* tra.clearArea: 반지름 안 풀 없음 · 가장자리 부드럽게 */
void ter_grass_scale(Terra *T, double x, double z, double r, double s);               /* tra.scaleGrass */
void ter_grass_mod(const Terra *T, const TerGrass *G, double fi, double fj, double *mul, double *sc);   /* 그 꼭짓점의 풀 색 곱 (RGB 0 ~ 1) · 키 배율 */   /* 조각의 풀 포기 (TER_GRF 개씩) — 개수 */
void rd_ter_gone(Terra *T);   /* render.c: 조각 텍스쳐를 놓음 */
void rd_ter_gone_grass(TerGrass *g);   /* render.c: 풀 텍스쳐를 놓음 */
Value peer_query(Node *e, Env *env);
void peer_close_all(void);
int lm_stmt(Node *c, Env *env, int *st);   /* Use Locmitt call lm; (locmitt.c) */
Value lm_value(int k);
void lm_tick(void);
void lm_close_all(void);
/* Canvas 입력칸 (can.setInputBox · g03c_input.c) — 글 · 커서 · 선택은 바이트 자리 (UTF-8 글자 경계) · 그리기는 render (r01) */
/* 표 (dis.setGraph): 칸 수 · 칸 너비 비율 (없으면 같은 너비) · 줄 굵기 · 강조 칸 (1 부터 · 0 = 그 줄 · 열 전체) · 줄 색 · 강조 색 · 칸 글 (위 줄부터) · tic = 칸 글 그림 (render) */
#define TBL_MAXR 256
typedef struct Tbl { int gx, gy; double *rx; int nrx; double line; int hx, hy; char gcol[8], hcol[8]; char **txt; void *tic; int ntic; } Tbl;
void rd_tbl_free(Tbl *t);
typedef struct InBox { char *t, *comp, *ph; int cur, anc, mode, max, done, ord; double size, sx, sy; int outline, hasCol; char tcol[8]; double blink; struct Obj *o; } InBox;   /* mode 0 text · 1 number · 2 password · 3 multi · size 0 = 칸 높이에 맞춤 */
typedef struct VidO { struct Vid *v; const char *path; double st, en, vol, w0, h0; int mode, pause, autoSz, isNew, worn; unsigned ver; void *tex; struct Obj *o; } VidO;   /* mode 0 hold · 1 off · 2 loop */
Value gfx_inb_query(Node *e, Env *env);    /* can.input.id.text · done */
InBox *gfx_inb_focus(void);                 /* 지금 고른 칸 (없으면 NULL) */
int gfx_inb_key(int key, int ctl, int shift); /* 고른 칸에 키 (INK_*) — 받았으면 1 */
void gfx_inb_text(const char *s); void gfx_inb_comp(const char *s);   /* 입력기에서 온 글자 · 조합 중 글자 */
int gfx_inb_ptr(int ph, double ux, double uy); /* 누름 0 · 끌기 1 · 뗌 2 (화면 단위) — 칸 고르기 · 커서 자리 */
void gfx_inb_web(const char *t, int s0, int s1, const char *comp);   /* HTML: 숨은 글자 칸의 내용 · 선택 (바이트 아님 · 글자 수) · 조합 중 */
void gfx_inb_web_enter(void);
struct Obj; void rd_adj_rgb(const struct Obj *o, double *rgb);   /* 색조 · 채도 · 명도를 적용한 색 (0 ~ 255) */
double rd_text_w(const char *s, int n, double size);
void rd_units_win(double ux, double uy, double *x, double *y, double *k);   /* 글자 n 바이트의 폭 (세계 단위) — 입력칸의 커서 자리 */
enum { INK_LEFT = 1, INK_RIGHT, INK_UP, INK_DOWN, INK_HOME, INK_END, INK_BS, INK_DEL, INK_ENTER, INK_TAB, INK_ESC, INK_A, INK_C, INK_X, INK_V };
int ti_on(void); void ti_enable(int on); void ti_set(const char *s); char *ti_text(void); int ti_done(void);   /* jaw.textInput (textin.c) */
void ti_append(const char *s); void ti_compose(const char *s); void ti_backspace(void); void ti_enter(void);
int rt_need_async(Node *c);
void rt_spawn(void (*fn)(void *), void *ud);   /* 새 실행 (스레드) — 차례 맨 뒤 */
void rt_spawn_now(void (*fn)(void *), void *ud);   /* 새 실행을 바로 시작 (첫 기다림까지) 한 뒤 돌아옴 — 편집기의 동기 시작 */
int rt_need_async(Node *c);
int rt_alive(void);
int rt_run_task_here(const char *path); int rt_run_task_up(const char *path, Tk *up); Tk *rt_pip_tk(Env *env); int rt_scene_only(const char *path);   /* up = 부른 쪽이 장면 칸이면 그 칸의 Tk (그 파일도 칸 안에서 · 칸이 꺼지면 같이 멈춤) */   /* 이 스레드에서: 최상위 var · 첫 run · 나머지 run 은 새 실행 */
void rt_setup_task(const char *path, Tk *up);
int rt_run_body_thread(NodeList *body, Env *env);
int rt_wait_until(int (*pred)(void *), void *ud, Env *env, int countFrozen);
int rt_frozen_env(Tk *tk, Env *env);
extern Env **LIB_ENVS; extern Module **LIB_MODS; extern int NLIB_ENVS;
Env *lib_env(const char *mod);
extern Env *PUB;
double perf_now(void);                     /* ms — 게임 시계 (일시 정지 동안은 멈춤 · rt_pause) */
extern volatile int RT_PAUSE;              /* 일시 정지 (Emulator · Alt+Space) — 문장 · 물리 · 움직임 · 기다림 · 소리가 멈추고 화면 · 입력만 돎 */
void rt_pause(int on);
void rt_fast(int on);                    /* 빨리 감기 — Emulator 지점 불러오기 */
double rt_mono(void);                    /* 실제 시각 ms (실행 조각 나누기) */
void rt_speed(double k);                  /* 게임 시계 배속 (Emulator) */
double rt_speed_now(void);
void au_pause(int on);
/* Emulator (emu.c · 네이티브만): JDH_RUN_* 환경 변수 — 창 끼우기 · 제어 파일 · 입력 기록 / 재생 · 데이터 폴더 · 난수 씨 */
void emu_init(void);
void emu_window(void *sdlWindow);
void emu_poll(void);
void emu_key(const char *name, int down);
void emu_ptr(int kind, double x, double y);
void emu_text(const char *t);
void emu_wheel(double d);
int emu_live_input(void);
int emu_active(void);
int emu_edit_ok(void);
void emu_pause_set(int on);
unsigned long long emu_seed(void);
const char *emu_data_dir(void);
int emu_keys_add(const char *script, double base, int macro);
void emu_macro_stop(void);
int emu_embedded(void);
void emu_capture_guard(void *sdlWindow, int gl);   /* 전체 화면에서 캡처 도구가 옛 프레임을 찍지 않게 (Windows) */
void emu_toggle_pause(void);
void emu_copy_tree(const char *src, const char *dst);
void rd_inject(const char *key, int down);   /* render.c — 입력 하나 (키 이름 · click@ · move@ · wheel@ · text@) */
extern double RT_T0;

/* jaw 명령 (run.c) · 그래픽 명령 (gfx.c) */
int jaw_call(Node *c, Env *env);
int gfx_call(Node *c, Env *env);          /* DisPlayer · colliders · Magellan · Canvas · soundMaster · SeongBin */
Value gfx_value(Node *e, Env *env);       /* objprop · objkeep · objvar · canobj · member(Canvas/DisPlayer) · isKeyInput */
Slot *gfx_ovslot(Node *e, Env *env);
Slot *gfx_pslot(const char *name, Env *env, Node *n);
int gfx_oassign(Node *s, Env *env);
void gfx_eassign_obj(Node *target, Env *env, int k, double v, double old);
double *gfx_objmat(Node *e, Env *env, int *r, int *c);   /* obj.id.Position 등 — 그 행렬의 자리 */
int gfx_belong(Node *c, Env *env); int gfx_pip_scn(void); Tk *gfx_pip_child(int scn);
int gfx_obj_live(const char *id); void rt_class_obj(const char *obj, int alive);   /* 클래스 (실행자) 후킹 */
void rt_module_vars(Module *m, Env *env);   /* 파일 최상위 var — jaw.extends 부모부터 */
int gfx_method_targets(Node *c, Env *env, const char ***ids);   /* 메서드를 부를 오브젝트 (hero · <태그>) */
Env *gfx_method_find(const char *id, const char *name, Node **def);   /* 그 오브젝트의 귀속 파일 (부모 포함) 에서 함수 → 그 실행의 환경 */
void gfx_need_obj(Node *c);   /* 오브젝트가 꺼져 있으면 오류 (methCall 과 같은 글) */
int rt_fn_invoke(int fi, Node *c, Value *av, int n, Env *env, Value *out);   /* 함수 값 부르기 (값은 가져감 · out = NULL 이면 문장) */
int gfx_seq_gate(Env *env);               /* 귀속 오브젝트가 꺼져 있으면 켜질 때까지 (S_OK · S_DEAD) */
int key_on(const char *n);
void gfx_init(void);
void gfx_tick_loop(double dt);            /* 메인 스레드: 밀린 시간만큼 내부 틱 */
void gfx_frame_mark(void);                /* 화면 프레임 경계 (닿음 판정 창) */
void gfx_reap(void);
extern volatile int RT_GC_REQ;              /* jaw.collectGarbage(); — 다음 그리기 직전 (그리는 스레드 · GIL 안) 에 gfx_gc */
void gfx_gc(void);                       /* 죽은 오브젝트 · 화면 밖 오브젝트의 그리기 캐시 · 말랑한 몸 그리기 사본을 놓고 남는 힙을 OS 에 돌려줌 */
void rd_gc_caches(void);                     /* 죽은 오브젝트를 놓음 (그리기 직전 · GIL 안) */
int gfx_alive_ticker(void);
void gfx_end(void);

/* ---------- 오브젝트 ---------- */
enum { OK_RECT, OK_TEXT, OK_CIRCLE, OK_POLY, OK_NONE, OK_M3D, OK_F3D };   /* M3D = obJector 의 3D 모델 · F3D = 그 면 (id_1 …) */
/* obJector (3D · 0.9.2): 모델 = 꼭짓점 + 부분 (부분마다 삼각형 · UV · 기본 색) — 부분 k 는 오브젝트 "id_k" (색 · 투명도 · 텍스쳐) */
/* glTF 재질: 금속 · 거칠기 배수 · 노말 세기 · 발광 (선형) · 그림 경로 (노말 · 금속거칠기 · 둘레 가림 · 발광 · 없으면 NULL) */
typedef struct PbMat { float m, r, ns, em[3]; const char *nor, *mr, *ao, *emt; } PbMat;
typedef struct Part3 { int ntri; int (*t)[3]; float (*uv)[6]; char color[8]; const char *texPath; float (*nrm)[9]; float (*fm)[3]; const PbMat *pm; float (*fnrm)[9]; } Part3;   /* pm = glTF 재질 · fnrm = 파일에 든 모서리 법선 (현실적인 재질로 그릴 때만 씀) */   /* nrm = 삼각형 모서리 법선 (부드러운 음영 · NULL = 면마다 평평) */
/* glTF 뼈 · 동작 (oje/a01_anim.c) */
typedef struct SkChan { int node; char path, interp; int nk; float *t, *v; } SkChan;   /* path 0 자리 · 1 돌림 (사원수) · 2 크기 · interp 0 뚝뚝 · 1 곧게 · 2 3차 곡선 */
typedef struct SkClip { const char *name; double dur; int nch; SkChan *ch; } SkClip;
typedef struct SkNode { const char *name; int par, hasM; double r[10], L[16]; } SkNode;   /* r = 기본 자세 (자리 3 · 사원수 4 · 크기 3) · hasM = 행렬로 적힌 마디 (L · 움직이지 않음) */
typedef struct SkVtx { unsigned short j[4]; unsigned char w[4]; } SkVtx;
typedef struct Skel { int nn; SkNode *n; int *ord; int np; int *pn; double (*ib)[16], (*pc)[4]; int nc; SkClip *c; double (*bv)[3]; SkVtx *sv; int capv; double (*rg)[16]; int *nodePal, *skinPal; struct Model3 *bind; unsigned *sb, sab; int gpu; } Skel;   /* np · pn · ib = 팔레트 (마디 · 묶음 행렬) · pc = 따라가는 꼭짓점의 둘레 구 · sb · sab = GPU 의 뼈 번호 · 무게 */
typedef struct Model3 { struct Skel *sk; const char *name; int nv; int bbN; const void *bbV; double bbl[3], bbh[3]; double (*v)[3]; int np; Part3 *p; double rad; void *src; const char *shape; double prm[4]; int relive; struct Model3 *lod, *col; int own; int cave, leafy; float *sky; float (*cvs)[3]; int ncvs; float cvsky; double cvEye[3]; int cvVer, cvVis; int cvCam; float *opl; unsigned oplKey; float (*vn)[3]; int *uq, *uqS, *uqL; int liq, wat; float liqY, wf0;  float cvBB[6]; int cvBBv; } Model3;   /* liq = Fluwery 액체 표면 · liqY = 가장 낮은 입자 높이 (기본 그리기: 이 높이를 바닥 층으로 — 그 아래 물체 (바닥 판 · 통 바닥) 는 늘 액체보다 먼저 · 먼 것부터 칠할 때 큰 바닥 삼각형이 얇은 물 위에 점점이 덧그려졌음) */   /* uq = 같은 자리 꼭짓점의 대표 (optix 광선을 한 번만) · uqS/uqL = 대표마다 무리 (CSR) */   /* vn = 꼭짓점 법선 (optix 캐시용 · 처음 쓸 때) */   /* cave = 동굴 조각 (기본 그리기: 지형 층 · 언덕 가림 안 함) · sky = 꼭짓점마다 하늘빛 (해 · 둘레 빛에 곱함) */   /* own = 부분 색 그대로 (면 오브젝트의 색 · 텍스쳐를 쓰지 않음 · 아주 먼 나무) · col = 부딪힘만 쓰는 모양 (현실적인 나무 = 줄기만 · NULL = 모델 그대로) */   /* lod = 멀리서 쓰는 간단한 모양 (부분 수 같음 · 현실적인 나무) */   /* relive = setBlob 이 만든 것 (같은 id 로 다시 부르면 그 자리에서 내용만 바꿈 · 애니메이션) · src = 다각형 메쉬 (shapes.h ShPM · 세분화의 바탕 · NULL = 삼각형에서 다시 만듦) · shape = setShape 의 종류 (Emulator → ModelList) · prm = 그 값 */   /* rad = 가장 먼 꼭짓점까지 (처음 그릴 때 잼 · 0 = 아직) */
typedef struct M3 { Model3 *model; double z, sz, rot[3]; const char *owner; int part; const char **fids; int nf;
    int body, btrig, bhold, bisTrig, bgrav, banch, bcolN; double bvel[3], boff[3], bsize[3], brad, be, bmass, bfric, bdens, bcom[3], bw[3]; int bfricSet, brot, bkin, bkv; double bkp[3]; const char *btrigId, *bcolWith;
    double glow, glowC[3], lightK, lightC[3]; int point;
    struct Obj *gpar; struct JGrp *grp; int smo; struct Model3 *base; struct Model3 *cbase; float *cvl; int ncv; struct JPoly *poly; char bhid; unsigned long long *svm; unsigned svKey; int svN; unsigned rtH; int rtStill; float *slc; unsigned slcKey; int rtIn; float rtS[4]; unsigned svEvt; double swC[3], swR, swP[3]; unsigned swG; int *dvl, ndvl, cdvl; float *dvf; unsigned dvKey; unsigned char lodCur, lodPrev; double lodT0; short impC, impP; double impT; struct Obj **vf; int nvf; struct Obj **fco; unsigned fcg; unsigned char rtr, refr; float ior; double metal, metalC[3], fluo; int blend; struct VidO *vsrc; double bflt; float bspl; double wkx, wkz, wkt;   /* 마지막으로 물살 흔적을 남긴 자리 · 때 */ unsigned char pb; float pbM, pbR; void *pbt[5]; struct SkAnim *sa; float pvM[12]; unsigned pvF;   /* pvM = 지난 프레임의 자세 (3 × 4) · pvF = 그 프레임 번호 */   /* opx.setMaterial: pb = 켬 · pbM · pbR = 금속 · 거칠기 (−1 = 정하지 않음 → 파일 값 · 기본) · pbt = 그림 (노말 · 거칠기 · 금속 · 둘레 가림 · 발광 · Img *) */   /* fluo = 형광 정도 0 ~ 1 (빛 · 그늘을 무시하고 제 색 그대로 · opx.setObjGlow) */ } M3;   /* metal = opx.setObjMetal 반사율 (0 = 끔) · metalC = 금속 색 (0 ~ 1) */   /* fco = 면 오브젝트 주소 캐시 (fcg = 그때의 오브젝트 목록 세대 · gfx_obj_gen) */   /* vf = 함께 쓰는 면 (tra.addScatter 나무 · 면 오브젝트를 따로 안 만듦 · md->np 개) */   /* lodCur = 지금 단계 + 1 (0 아직) · lodPrev · lodT0 = 단계가 바뀐 때 (디더로 0.3 초 동안 바꿈) */   /* sw = 움직이는 범위 (미리 잡은 공 · 벗어나면 다시) · dvl = 그 범위의 그림자에 걸리는 꼭짓점 목록 */   /* slc = 꼭짓점마다 optix 빛 RGB (부드러운 음영 · 캐시) */   /* svm = opx.setRayTrace 꼭짓점마다 빛 보임 (빛마다 한 비트 · 캐시) */   /* cbase = 면 곡선 전 바탕 · cvl = 면 곡선 [면 높이 이징] × ncv (늘 새 배열 · 복제본과 같이 써도 안전) */   /* smo = oje.setSmooth + 1 (0 = 평평 (기본) · 1 = 부드러운 음영 · 2 ~ 5 = 세분화 1 ~ 4 단계) · base = 세분화 전 모델 */   /* gpar = 이 몸이 든 묶음 (jook.groupizeObj) · grp = 묶음이면 그 부분들 (body 3 · 모델 없음) */   /* glow = oje.setLight("id", 세기, 색) 자체 발광 · lightK = oje.setObjLight 광원 · point = oje.setPoint 마커 */   /* body = jook 몸 (0 없음 · 1 상자 · 2 공) */
/* jook 폴리곤 몸 (body 4 · 움직이지 않음 · jpoly.c) — 조각 = 볼록 껍질 (상자도 꼭짓점 8 개 껍질) · 공 · 삼각형 그대로 (mesh)
 *   l* = 모델 좌표 (모델 꼭짓점 그대로 · 크기 전) · w* = 세계 (자리 · 돌림 · 크기가 바뀌면 key 로 알고 다시) */
typedef struct JHull { int nv, nt, ne, nn; double (*lv)[3], (*v)[3]; int (*t)[3]; int (*e)[2]; double (*pl)[4]; double (*nrm)[3]; double c[3], lo[3], hi[3]; } JHull;   /* pl = 삼각형 평면 (n · x = d · n 바깥쪽) · nrm = 서로 다른 면 법선 (SAT) */
typedef struct JPoly { int mode; int nh; JHull *h; int ns; double (*ls)[4], (*s)[4]; int nt; double (*lt)[9], (*t)[9]; float (*tb)[6]; double key[10]; double lo[3], hi[3]; } JPoly;   /* mode 3 = 껍질 · 4 = 삼각형 · 1 · 2 = 상자/공 조각 · s = 공 (가운데 · 반지름) · t = 삼각형 · tb = 삼각형 상자 */
JPoly *jp_new_hull(const Model3 *md, int maxPts);        /* 모델 꼭짓점의 볼록 껍질 (꼭짓점이 많으면 maxPts 방향의 끝점만) */
JPoly *jp_new_mesh(const Model3 *md);                    /* 모델 삼각형 그대로 */
JPoly *jp_new_parts(const Model3 *md, int many);         /* many 0 = 상자 또는 공 하나 · 1 = 높이로 나눈 여러 개 (줄기 · 수관) */
void jp_free(JPoly *p);
int jp_hull_build(JHull *H, double (*pts)[3], int n);    /* 점들 → 껍질 (H->lv · t) — 0 = 평평함 */
void jp_update(JPoly *p, const double *pos, const double *rot, const double *scale);   /* 세계 모양 다시 (key 가 같으면 그대로) */
int jp_contacts(JPoly *p, int body, const double *c, const double *R, const double *hs, double r, double *n, double *dep, double (*pts)[3], double *pd);   /* 몸 (1 상자 c · R · 반 크기 hs / 2 공 c · r) 과 닿은 점들 — n = 몸 → 폴리곤 · 0 = 안 닿음 */
typedef struct { double eye[3], at[3], fov, light[3], amb; int orbit, drag; double yaw, pitch, dist, zoom, roll; } Cam3;   /* zoom = YunMint 카메라의 배율 · roll = 기울임 (도) */
extern Cam3 CAM3;
extern int BOX_VIS;   /* jook.setBoxVisible */
extern int OJE_RMODE; extern double OJE_RDIST; extern double OJE_EXR; extern int OJE_AA; extern double OJE_FOCD, OJE_FOCB, OJE_MBLUR; extern char OJE_FOCID[128]; int gfx_obj_pos3(const char *id, double *p);   /* oje.setRenderMode (0 all · 1 range · 2 watchable) · setRenderDistance (0 = 끝 없음) · setExRender (흐리게 시작하는 거리 · 0 = 끔) · setAntiAliasing */
int gfx_oje(void);
void gfx_emu_cmd(const char *cmd, char *out, int cap);   /* Emulator 편집 채널 (GIL 안 · emu.c) */
extern int EMU_CAM_ON, EMU_FREE; extern Cam3 EMU_CAM; extern const char *EMU_OUTLINE;
extern int EMU_EDIT, EMU_TOOL, EMU_SEQ;
extern int EMU_OVL, EMU_MLREQ, EMU_EDITP, EMU_NMSEL, EMU_NGLOW; extern const char *EMU_MSEL[32], *EMU_GLOW[32];   /* 오버레이 · 다중 선택 · 발광 */
struct Obj; int gfx_emu_glow(struct Obj **v, int *col, int cap);
int gfx_emu_pivot(double *p, double *R, double *s, double *rot, int *dim);
int gfx_yun_cams(double (*eye)[3], double (*at)[3], int *mainIx, int cap); int gfx_kef_cam_path(int a, double (*out)[3], int cap, double (*kf)[3], int kcap, int *nk);   /* Emulator 카메라 아이콘 · 카메라 키프레임 */
int gfx_kef_route_n(void); int gfx_kef_route(int r, double (*out)[3], int cap, double (*kf)[3], int kcap, int *nk);   /* (0.9.8 KefRame) 경로 꺾은선 · 키프레임 자리 (Emulator 그림) */
int gfx_emu_grp_pivots(double (*out)[3], int max);   /* 피벗 도구 + 묶음 = 부분마다 피벗 */   /* dim 2 = 2D · 3 = 3D · 4 = 3D 묶음 · 5 = 2D UI */
void rd_emu_mouse(int kind, double x, double y, int fromSdl);   /* 편집 모드 마우스 (0 down · 1 move · 2 up · 3/4 오른쪽 · 5/6 가운데 · 7 휠) */
void emu_dirty(void);
void rd_emu_ovl(char *out, int cap);
void rd_emu_gizmo(char *out, int cap);   /* 고리면 각 고리의 45° 점 */
int gfx_emu_outline(double *c, double *h, double *R, int *dim);   /* 테두리를 그릴 오브젝트의 상자 (3D: 가운데 · 반 크기 · 돌림 / 2D: c = 가운데 · h = 반 크기 · R[0] = 각도) */
void rd_to_units(int x, int y, double *ux, double *uy);
struct Obj *gfx_obj(const char *id);
Model3 *m3_cube(void);
Model3 *m3_sphere(int seg);
Model3 *m3_shape(const char *kind, const double *prm, int np, char *err, int en);   /* oje.setShape */
Model3 *m3_lathe(const double (*pr)[2], int n, int seg);
double gfx_cam_val(int q);
Model3 *m3_text3d(const float *m, int W, int H, double sc, double d); float *rd_text_mask(const char *text, double px, int *W, int *H);
Model3 *m3_extrude(const double (*P)[2], int np, const int *lo, const int *ln, int nl, double d);
Model3 *m3_blob(const double (*b)[4], int n, int res);
Model3 *m3_smooth(Model3 *base, int level);   /* 0 = 부드러운 음영만 · 1 ~ 4 = Catmull-Clark (캐시) */
Model3 *m3_plane(void);
Model3 *m3_builtin(const char *kind);   /* Terra 기본 모델 "pine" · "oak" · "bush" · "rock" (없으면 NULL) */
int m3_iso(const float *f, int nx, int ny, int nz, float iso, const double *org, double cs, double (*out)[3], int maxTri);   /* Fluwery 액체 표면 (marching tetrahedra) */
Model3 *m3_grid(int nx, int nz, double dx, double dz);
Model3 *m3_panel(const double (*pts)[2], int n);
Model3 *m3_load_obj(const char *path, char *err, int en);
void sk_rest(const Skel *S, double (*p)[10]); void sk_lerp(double (*a)[10], const double (*b)[10], int n, double w, const unsigned char *mask); void sk_sample(const Skel *S, int c, double t, double (*p)[10]);
void sk_global(const Skel *S, const double (*p)[10], double (*G)[16]); void sk_pal(const Skel *S, const double (*G)[16], float (*pal)[12]); double sk_rad(const Skel *S, const float (*pal)[12]); void sk_skin(const Skel *S, const float (*pal)[12], Model3 *cm); Model3 *sk_bind(Model3 *md);
/* 물체 하나의 뼈 자세 (gfx/g04b_anim.c) — cm = 지금 자세의 모델 껍데기 (둘레 구 · CPU 로 옮긴 꼭짓점) · gen = 자세 번호 */
typedef struct SkAnim { Model3 *md; Model3 cm; float (*pal)[12]; unsigned gen, cgen; void *st; } SkAnim;
#define SKA(m) ((m)->sa && (m)->sa->md == (m)->model ? (m)->sa : NULL)
void rd_grid_dirty(void);   /* 붙박이 격자를 다시 (뼈 자세가 생긴 물체는 격자에서 뺌) */
int gfx_sk_joints(const SkAnim *A, float *out);   /* 관절 (마디) 자리들 — 모델 축 · 돌려주는 값 = 마디 수 */
Model3 *gfx_sk_model(SkAnim *A, int verts);   /* 지금 자세의 모델 (verts = 꼭짓점까지 옮김) */
Model3 *m3_load(const char *path, char *err, int en);   /* 확장자로 고름: .obj · .gltf · .glb · .stl · .ply */
typedef struct Img Img;
typedef struct { Img *ref; const char *path; const char *tid; double x1, y1, x2, y2; } TexUse;
typedef struct Anime { const char *id; const char **frames; int nframes; double dur, start; int k; const char *nextId; double nextSp; int hasNext; Node *n; } Anime;
typedef struct BtnSt { long s; struct { int id; int on; } held[16]; int nheld; double rel[64]; int nrel; } BtnSt;
typedef struct Inst { const char *path; Env *env; Tk *tk; int rt; } Inst;   /* rt = 실행 중 귀속 (main 의 dis.BelongObj) — 복제하지 않음 */
typedef struct Obj {
    const char *id;
    int kind;
    double pos[2], scale[2], vel[2];
    char color[8];
    int alpha;                 /* -1 = 지정 안 함 (255) */
    int hasOv; char ovColor[8]; int ovA;
    int caOn, caM, caTw; float ca[3]; char cc[8];   /* 색조 · 채도 · 명도 (setObjHue · setObjSat · setObjBright) · caM 비트 = 절댓값 · caTw 비트 = 서서히 바뀌는 중 · cc = 계산한 색 (render) */
    int hasGlow; char glowColor[8]; double glowS;
    double angle;
    char *text; double size; int outline;
    char *fitT; double fitS, fitW; int fitOk;
    double (*pts)[2]; int npts; double pbase[2]; int isFan; double fan[3];   /* isFan = 부채꼴 (dis.setObjFan) · fan = 반지름 · 벌어진 각 · 가운데 방향 (도) */
    int hasCol; double colOff[2], colSize[2], colE; int colGrav;
    double cMass, cDens, cFric, cCom[2], angVel; int cMassSet, cFricSet, cRot;   /* colliders 질량 · 밀도 · 마찰 · 무게 중심 (콜라이더 가운데 기준 · 돌리기 전) · 각속도 (rad/s) · cRot = setCenter 로 회전 물리 켬 */
    int hasTrig; double trigOff[2], trigSize[2]; int trigHold; int isTrig; const char *trigId;
    int bm, lit; double litS;  /* optix 2D: 섞기 방식 (0 전체 값 · 1 ~ 7 · 8 보통으로 고정) · 빛나는 오브젝트 · 그 세기 */
    const char *clo;           /* 복제본이면 원본 id (복제본의 복제본도 처음 원본) */
    struct AfI *afi;           /* opx.setObjAfI 잔상 */
    int anchored;
    const char *parent;
    int layer, hasLayer;
    const char **tags; int ntags;
    int off;
    int strm, slp, slpOff;     /* oje.setStream: 월드 반경 밖이면 잠듦 (slp · 그리기 · 물리 멈춤 = off 를 대신 켬 · slpOff = 잠들 때 off 를 켠 것이 이쪽) */
    int *scenes; int nscenes; int hasScenes;   /* -1 = '*' */
    int hasTex; TexUse tex; double texRot;   /* texRot = mag.rotateTexture 로 돌린 각도 (도 · 시계 반대 +) */
    Anime *an;
    int ui;
    int hasPiv; double piv[2];   /* dis.setObjPivot: 회전축 (오브젝트 가운데 기준 · 돌리기 전 px) */
    int hasNud; int nud[2]; char lal[33];   /* lal = 줄마다 가로 정렬 (setTextNudge("id", 줄, 종류) · 0 = 가운데 · 'l' · 'c' · 'r') */
    int btn; double btnSeen, relSeen; BtnSt *bst;
    int cam; double zoom; const char *follow;
    int spk;
    Inst **insts; int ninsts;
    long colN; const char *colWith;
    struct Hits *hits;         /* 닿은 상대 · 접점 목록 (collidedObjId · collidedPointX/Y/Z · 처음 닿을 때 한 번 잡음) */
    int dead;                  /* 지워졌거나 같은 id 로 다시 만들어짐 */
    void *rc;                  /* 그리기 캐시 (render.c) */
    M3 *m3;                    /* obJector: 3D 모델 (M3D) · 면 (F3D) */
    int rAny;                  /* dis.setObjRenderable: 어디서나 그림 · 그리기 준비를 늘 해 둠 (화면 2배 범위 밖에서도 얼리지 않음) */
    int frz;                   /* render.c: 화면 2배 범위 밖에 있은 프레임 수 (얼림 — 그리기 캐시를 놓음) */
    struct Terra *ter;         /* Terra: 이 오브젝트가 지형 (빈 모델 · render.c 가 조각으로) */
    struct Gas *gas;           /* SteamFunk: 이 오브젝트가 기체 (2D = OK_NONE 오브젝트를 render.c 가 텍스쳐로 · 3D = 빈 모델을 층으로) */
    struct VidO *vid;          /* 동영상 (can.setVideoPlayer) — 이 사각형에 장면을 그림 */
    struct InBox *inb;         /* Canvas 입력칸 (can.setInputBox) — 이 사각형이 글자를 받음 */
    struct Tbl *tbl;           /* 표 (dis.setGraph) — 이 사각형을 칸으로 나눔 */
    struct Soft *soft;         /* wakppuBall: 말랑함 (머티리얼 다섯째 칸) — 3D 는 모델 오브젝트에만 */
    const char *srcFile; int srcLine;   /* 만든 줄 (Emulator 「코드 열기」) */
} Obj;
/* wakppuBall: 오브젝트를 격자 파츠로 나눔 — 마디 (n+1)^dim 개 · 마디마다 원래 자리에서 벗어난 양 u · 속도 v (정규화 단위: 오브젝트 크기 = 1)
 *   lo · ext = 3D 모델 꼭짓점의 상자 (모델 단위) · 2D 는 -0.5 · 1 */
#define SOFT_BONES 32
typedef struct Soft { int n, dim, nn, idle, na[3]; double blend, k, damp; float *u, *v; Model3 *model; double lo[3], ext[3]; struct SB *sb; int squash; int conn, rup; double lim, *vul, selfRes, cmin; int *comp, ncomp; int rigid, want; double el, yf; int ball; int deform, shaped, nb; float *r; double bq[SOFT_BONES][3], brad[SOFT_BONES][3]; float bu[SOFT_BONES][3], bvb[SOFT_BONES][3], brr[SOFT_BONES][3]; double dlife; int dnocol; unsigned char *cgone; int inv, mrig; } Soft;   /* inv = setSelfResist 0 (불변 강체 · 찢어지지도 찌그러지지도 않음) · mrig = 머티리얼이 정한 강체 (경향성 0) */   /* dlife = 떨어져 나온 조각이 사라지기까지 초 (wak.setDebrisLife · 0 = 남음) · dnocol = 조각에 콜라이더 없음 (wak.setDebrisCollide 0) · cgone = 조각마다 사라졌는지 (SB 가 가짐 · 그리기에서 뺌) */   /* deform = 가변체 (wak.setDeformable · 리깅: 격자 마디 = 자동 뼈대 · 충돌은 jook 강체 그대로 · 눌린 모양이 남음 r = 소성으로 옮겨 간 쉬는 자리 · shaped = r 또는 뼈가 0 이 아님 (쉬고 있어도 그림) · 뼈 bq = 상자 안 자리 (0 ~ 1) · brad = 축마다 반지름 (상자 단위) · bu = 지금 벗어난 양 · brr = 쉬는 자리 (moveBone · 소성)) */   /* rigid = 변형 경향성 0 (그냥 jook 강체) · want = setSoftBody 를 켬 · el = 탄성 (1 = 원래 모양으로 돌아옴 · 0 = 찌그러진 채 남음) · yf = 변형 마찰 (이만큼까지는 돌아옴 · 점토) */   /* comp = 조각 번호 (마디마다 · 갈라졌을 때만 · SB 가 가짐) · cmin = 압축 한계 */   /* sb = 3단계 소프트바디 (wak.setSoftBody · 입자 · 충돌 모양도 바뀜) · squash = 찌그러지면 그대로 남음 (wak.setSquashable · 피구공) */
static inline int softN(const Soft *s, int a) { return a < s->dim ? s->na[a] + 1 : 1; }   /* 축마다 마디 수 (na = 칸 수 · 얇은 판은 두께 쪽이 성김) */
void soft_at(const Soft *s, const double *q, double *d);
int soft_comp(const Soft *s, const double *q);
void soft_at_c(const Soft *s, const double *q, int want, double *d);   /* 그 조각 (want) 의 마디만 섞음 · 그 칸에 없으면 가장 가까운 그 조각의 마디 */   /* 그 자리가 속한 조각 (갈라지지 않았으면 0) */   /* q = 상자 안 자리 (0 ~ 1) → d = 벗어난 양 (정규화 단위) */
/* 그리기 목록 */
typedef struct { Obj **v; int n; int hasCam; double camX, camY, camZ; Obj **v2; int n2; unsigned gen; } DrawList;   /* v2 = 2D 로 그릴 것만 (UI · 2D 모양 · 2D 기체 · 같은 레이어 순서) — 3D 장면의 나무 수만 그루를 2D 그리기 고리가 매 프레임 훑지 않게 */
void gfx_draw_list(DrawList *dl);
double gfx_okeep(Node *e, Env *env, int i, void **co, unsigned *cg);   /* 컴파일된 코드의 obj.id.Xpos · Ypos … (자리마다 오브젝트 기억) */
unsigned gfx_obj_gen(void);   /* 오브젝트 목록 세대 (만들기 · 지우기 · 목록을 바꾸는 명령마다 올라감) */
int gfx_live(Obj *o);
extern int GFX_SHOW_COL;
const char *gfx_bg_color(void);
int gfx_dis_on(void);

/* ---------- 화면 (render.c) ---------- */
int rd_open(void);
int rd_is_open(void);
int rd_fast_vsync(void);
void rd_set_bg(const char *hex);
void rd_pip_ctx(int on, const float *r, int w, int h);   /* 장면 칸: 화면 크기 · 입력 좌표를 칸 안으로 (on 0 = 원래대로) */
void gfx_pip_unlock(void); void gfx_pip_lock(void);   /* 장면 칸 run: 차례를 내줄 때 · 받을 때 */
void rd_set_vsync(int on);
void rd_set_fullscreen(int on);   /* setFullscreen */   /* setVsync */
void rd_size(double *w, double *h);        /* 화면 단위 (기본 = 논리 픽셀 · dis.setResol 이면 짧은 쪽 n) */
void rd_prep(void);                       /* 시작할 때 모니터 크기 · 배율을 재 둠 (주 스레드) */
void rd_set_resol(int n);                  /* dis.setResol (0 = 화면에 맞춤) */
double rd_measure(const char *t, double size);
int rd_set_font(const char *path);
void rd_user_mip(void *img, int lv, void *user);   /* tra.setPoliageMipmap */
Img *rd_image(const char *path, int *w, int *h, int *failed);
void rd_poll(void);
void rd_paint(void);
void rd_present(void);
void rd_screen_scale(int on);
void rd_quit(void);
int rd_shot(const char *png);
unsigned char *rd_read_pixels(int *w, int *h);   /* 지금 그린 화면 (RGBA · 창 전체) — 녹화 (rec.c) · free 로 놓음 */
extern int RT_REC;                          /* Recorder 녹화 중 (rec.c) */
int rec_arg(const char *a, const char *v); void rec_init(void); double rec_until(double now); int rec_step(void); void rec_end(void);
/* 입력 */
typedef struct { double dx, dy, ux, uy, t; long f, df; } Click;
/* 게임패드 (pad.c) — p = 1 ~ 4 */
int pad_btn(const char *n); int pad_axis(const char *n); int pad_down(int b, int p); double pad_value(int k); void pad_rumble(double k, double ms, int p); int pad_inject(const char *key, int down);
int pad_event(void *ev, int block); void pad_begin(void); void pad_end(int block);
int in_key(const char *canon);
int in_clicked(void);
int in_mouse_in(void);
void in_mouse(double *x, double *y);
int in_clicks(Click **out);
typedef struct { long s; int id; char k; double x, y, t; } PtrEv;
int in_ptrlog(PtrEv **out);
int in_pointers(double (**xy)[3]);          /* [id, x, y] */
double in_wheel(void);                       /* can.Wheel */
int in_touch(int i, double *x, double *y);   /* i < 0 = 손가락 수 · 아니면 i 번째 (0 부터) 위치 */

/* ---------- 소리 (audio.c) ---------- */
typedef struct Spk Spk;
void au_init(void);
int au_load(const char *path);              /* 미리 디코드 시작 · 실패하면 0 */
Spk *au_speaker(const char *id);
void au_play(Spk *k, const char *path, double ms, int loops, int hasPart, double a, double e, int intro);
void au_break(Spk *k, int noFade);
void au_set_vol(Spk *k, int v);
void au_set_fade(Spk *k, int in, int ms);
int au_vol(Spk *k);
void au_spatial(Spk *k, double gain, double pan);
void au_stop_all(void);
void au_quit(void);
/* 동영상 (video.c) — 게임 시계로 돎 */
typedef struct Vid Vid;
Vid *vid_open(const char *path, double st, double en, char *err, size_t en_);   /* en 0 = 끝까지 · 못 열면 NULL + 이유 */
void vid_close(Vid *v); void vid_quit(void); int vid_tick(Vid *v, int shown);
void vid_play(Vid *v, int on); void vid_loop(Vid *v, int on); void vid_vol(Vid *v, double g); void vid_seek(Vid *v, double ms);
void vid_info(Vid *v, double *pos, double *len, int *done, int *w, int *h);
const unsigned char *vid_px(Vid *v); int vid_web(Vid *v); void vid_mix(float *out, int n);
Value gfx_vid_query(Node *e, Env *env);   /* can · dis · oje.video.id.time · length · done */

#endif
