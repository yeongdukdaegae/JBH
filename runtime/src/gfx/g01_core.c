/* DisPlayer · colliders · Canvas · Magellan · soundMaster · SeongBin — 편집기 실행기의 오브젝트 부분을 옮김
 *   오브젝트 · 부모/자식 · 묶음 · 회전 · 충돌 · 트리거 · moveObj · tween · 애니메이션 · 타일맵 · 장면 · 팝업 · 카메라 · 버튼 · 스피커
 */
#define _GNU_SOURCE
#include "../rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#if !defined(__wasm__) && !defined(__EMSCRIPTEN__)
#include <pthread.h>
#include <stdint.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define D2R (M_PI / 180.0)
#define GRAVITY 980.0

extern int jb_hex_ok(const char *);
extern int jb_parse_nudge(const char *v, int *nx, int *ny);
extern int jb_ease_id(const char *v);
extern double jb_ease(int id, double k);
extern int jb_is_img(const char *), jb_is_vid(const char *), jb_is_aud(const char *), jb_is_ttf(const char *), jb_is_tl(const char *);
extern int jb_parse_objvar(const char *v, int *key, int *idx);
extern int jb_assignable(int to, int from);
static int32_t i32(double x) { if (!isfinite(x)) return 0; double t = fmod(trunc(x), 4294967296.0); if (t < 0) t += 4294967296.0; return (int32_t)(uint32_t)t; }

/* ---------- 포인터 키 해시 (이름은 jb_intern 이라 포인터로 비교) ---------- */
typedef struct { const void *k; void *v; } HE;
typedef struct { HE *t; int cap, n; } HM;
static unsigned hp(const void *k) { uintptr_t x = (uintptr_t)k; x ^= x >> 17; x *= 0xed5ad4bbU; x ^= x >> 11; return (unsigned)x; }
static void *hm_get(HM *m, const void *k) {
    if (!m->cap) return NULL;
    for (unsigned i = hp(k) & (m->cap - 1);; i = (i + 1) & (m->cap - 1)) { if (!m->t[i].k) return NULL; if (m->t[i].k == k) return m->t[i].v; }
}
static void hm_put(HM *m, const void *k, void *v);
static void hm_grow(HM *m) {
    HM n = {jb_calloc(sizeof(HE) * (m->cap ? m->cap * 2 : 64)), m->cap ? m->cap * 2 : 64, 0};
    for (int i = 0; i < m->cap; i++) if (m->t[i].k && m->t[i].v) hm_put(&n, m->t[i].k, m->t[i].v);
    free(m->t); *m = n;
}
static void hm_put(HM *m, const void *k, void *v) {
    if ((m->n + 1) * 2 > m->cap) hm_grow(m);
    for (unsigned i = hp(k) & (m->cap - 1);; i = (i + 1) & (m->cap - 1)) {
        if (!m->t[i].k) { m->t[i].k = k; m->t[i].v = v; m->n++; return; }
        if (m->t[i].k == k) { m->t[i].v = v; return; }
    }
}
static void hm_del(HM *m, const void *k) { if (!m->cap) return; for (unsigned i = hp(k) & (m->cap - 1);; i = (i + 1) & (m->cap - 1)) { if (!m->t[i].k) return; if (m->t[i].k == k) { m->t[i].v = NULL; return; } } }

/* 순서 있는 id 집합 */
typedef struct { const char **v; int n, cap; } IdSet;
static int is_has(IdSet *s, const char *id) { if (!s) return 0; for (int i = 0; i < s->n; i++) if (s->v[i] == id) return 1; return 0; }
static void is_push(IdSet *s, const char *id) { if (s->n == s->cap) { s->cap = s->cap ? s->cap * 2 : 4; s->v = jb_realloc(s->v, sizeof(char*) * s->cap); } s->v[s->n++] = id; }   /* 없는 것이 확실할 때 (겹치는지 찾지 않음) */
static void is_add(IdSet *s, const char *id) { if (is_has(s, id)) return; if (s->n == s->cap) { s->cap = s->cap ? s->cap * 2 : 4; s->v = jb_realloc(s->v, sizeof(char*) * s->cap); } s->v[s->n++] = id; }
static void is_del(IdSet *s, const char *id) { if (!s) return; for (int i = 0; i < s->n; i++) if (s->v[i] == id) { memmove(&s->v[i], &s->v[i + 1], sizeof(char*) * (s->n - 1 - i)); s->n--; return; } }
static IdSet *setOf(HM *m, const char *id, int make) { IdSet *s = hm_get(m, id); if (!s && make) { s = jb_calloc(sizeof(IdSet)); hm_put(m, id, s); } return s; }

/* ---------- 오브젝트 저장 (만든 순서 · 같은 id 로 다시 넣으면 자리 그대로) ---------- */
static Obj **ORD; static int NORD, CAPORD, HOLES;
static HM OIDX;   /* id → (index + 1) */
static Obj *obj_get(const char *id) { intptr_t i = (intptr_t)hm_get(&OIDX, id); return i ? ORD[i - 1] : NULL; }
static int obj_has(const char *id) { return obj_get(id) != NULL; }
static void obj_compact(void) {
    int w = 0; for (int i = 0; i < NORD; i++) if (ORD[i]) ORD[w++] = ORD[i];
    NORD = w; HOLES = 0; free(OIDX.t); memset(&OIDX, 0, sizeof OIDX);
    for (int i = 0; i < NORD; i++) hm_put(&OIDX, ORD[i]->id, (void *)(intptr_t)(i + 1));
}
/* 죽은 오브젝트 (지움 · 같은 id 로 다시 만듦) 는 바로 놓지 않고 무덤에 두었다가 gfx_reap 이 화면 그리기 직전 (GIL 안) 에 놓음.
 *   전에는 영영 놓지 않아, 매 프레임 setText · setObject 를 다시 부르는 게임이 오브젝트 (+ 글자 그림) 만큼 계속 커졌음 */
static Obj **GRAVE; static int nGrave, capGrave; static M3 JMM0;
static unsigned OBJ_GEN = 1;   /* 오브젝트 목록 · 속성이 바뀌었을 수 있음 (만들기 · 지우기 · 명령) — 틱마다 전체를 훑던 것을 목록 캐시로 */
static int softAny, trigAny;   /* 말랑 몸 · 트리거가 한 번이라도 생김 (없으면 틱마다 훑지 않음) */
static int nTextObj;    /* 살아 있는 글자 오브젝트 수 — 0 이면 매 틱 fitText 를 위해 모두 훑지 않음 */
static int plDirty = 1;  /* 서 있던 콜라이더가 바뀜 (g02_physics2d.c 의 physScan) */
static int actDirty = 1; /* 움직일 수 있는 오브젝트가 새로 생겼을 수 있음 → 다음 물리 틱에서 다시 훑음 */
static void grpGone(Obj *o);
static void bury(Obj *o) { if (o->afi) rd_afi_set(o, 0, 0, 0);
    if (!o) return;
    if (o->m3 && (o->m3->gpar || o->m3->grp) && !o->dead) grpGone(o);   /* 묶음의 부분이 지워짐 → 묶음에서 뺌 · 묶음이 지워짐 → 풂 */
    if (o->kind == OK_TEXT && !o->dead) nTextObj--;
    o->dead = 1; OBJ_GEN++;
    if (nGrave == capGrave) { capGrave = capGrave ? capGrave * 2 : 64; GRAVE = jb_realloc(GRAVE, sizeof(Obj*) * capGrave); }
    GRAVE[nGrave++] = o;
}
static void obj_set(Obj *o) {
    intptr_t i = (intptr_t)hm_get(&OIDX, o->id);
    actDirty = 1; OBJ_GEN++;
    if (o->kind == OK_TEXT && (!i || ORD[i - 1] != o)) nTextObj++;
    if (i) { Obj *old = ORD[i - 1]; if (old && old != o) bury(old); ORD[i - 1] = o; return; }
    if (NORD == CAPORD) { CAPORD = CAPORD ? CAPORD * 2 : 256; ORD = jb_realloc(ORD, sizeof(Obj*) * CAPORD); }
    ORD[NORD++] = o; hm_put(&OIDX, o->id, (void *)(intptr_t)NORD);
}
static void obj_delete(const char *id) {
    intptr_t i = (intptr_t)hm_get(&OIDX, id); if (!i) return;
    if (ORD[i - 1]) bury(ORD[i - 1]);
    ORD[i - 1] = NULL; hm_del(&OIDX, id); HOLES++;
    if (HOLES > 64 && HOLES * 2 > NORD) obj_compact();
}
#define FOR_OBJ(o) for (int _i = 0; _i < NORD; _i++) for (Obj *o = ORD[_i]; o; o = NULL)
static Obj *obj_new(const char *id, int kind) {
    Obj *o = jb_calloc(sizeof(Obj)); o->id = id; o->kind = kind; o->alpha = -1; strcpy(o->color, "#000");
    return o;
}

/* ---------- 상태 ---------- */
static int layerOn, offOn, sceneOn, curScene, sceneN, colOn, trigOn, camOn;
/* 장면마다 (장면 기능이 꺼져 있으면 0 번 하나): 1 = setDisplay · 2 = setupObject · 4 = 2D (DisPlayer) 장면 · 8 = 3D (obJector) 장면 — 2D · 3D 는 setDisplay / setupObject 를 처음 부른 쪽으로 정해지고, 같은 장면에서 다른 쪽을 부르면 Brothers Burst */
static unsigned char *SKF; static char (*BGS)[8]; static int nSKF, anyOje;   /* BGS = 장면마다 배경색 (setDisplayColor · 없으면 검정) */
static unsigned char *skf(int s) { if (s >= nSKF) { SKF = jb_realloc(SKF, (size_t)s + 8); BGS = jb_realloc(BGS, sizeof *BGS * ((size_t)s + 8)); memset(SKF + nSKF, 0, (size_t)(s + 8 - nSKF)); memset(BGS + nSKF, 0, sizeof *BGS * (size_t)(s + 8 - nSKF)); nSKF = s + 8; } return &SKF[s]; }
#define SCN (sceneOn ? curScene : 0)
#define objOn (*skf(SCN) & 2)
#define disOn (*skf(SCN) & 1)
static double gravScale = 1, renderLim = 0;
static int boxN; static void boxStep(void); static int nGSS; static void gasStep2(void);   /* jook (아래 obJector 부분) */
/* 머티리얼 (colliders · jook 같이 씀): setMaterial("id", 마찰, 밀도, 반발계수) → obj.id.setObjMaterialAs("id") 가 그 몸에 값을 옮김 */
typedef struct { const char *id; double f, d, e; int wn; double wb, wk, wd; int wx; double wt, we, wf; int adv, rup, acon; double alim, aden, acmp; int fl; double fvisc, ften; } PhysMat;   /* fl = Fluwery setFluidMate (점성 · 표면장력) */   /* adv = wak.setAdvMate (rup = 파열 켜짐 · alim = 장력 한계 (늘어난 비율) · aden = 격자 촘촘함 (단위당 마디 · 0 = 기본) · acon = 한 점의 연결부 수) */   /* wn · wb · wk · wd = wakppuBall 다섯째 칸 [분할, 블렌딩, 강성, 감쇠] (wn 0 = 없음) */
static PhysMat *PMATS; static int nPMats;
static void matSet(Node *c, Env *env);
static PhysMat *matOf(Node *c, Env *env, int k);
static void softFree(Obj *o); static Soft *softDup(const Soft *s); static void softBox(Obj *o); static void softAttach(Obj *o, const PhysMat *t);
static void softHit(Obj *o, const double *dir, double speed, const double *pt); static void softStep(void);
struct SB; struct Memb; static struct SB *sbOf(Obj *o); static void sbFree(Soft *s); static void sbOn(Obj *o); static void sbOff(Obj *o); static void membTris(struct Memb *M); static void setMembrane(Node *c, Env *env); static void membMat(Node *c, Env *env); static struct Memb *membOf(const char *id); static void wakPokeSB(Obj *o, const double *p, double f); static void wakSet(Obj *o, int on, int sq, Node *c); static void wakDeform(Obj *o, int on, Node *c); static int wakPokeMemb(const char *id, const double *p, double f);
static long physN = 1;
/* 2D 물리는 4 ms 걸음 (physTick) 이라 화면 한 프레임에 여러 번 돎 — isCollided · collidedObjId · collidedPointX/Y 는 「지난 화면 프레임 동안」 닿은 것
 *   (예전엔 마지막 4 ms 걸음만 봐서 튕기는 공처럼 잠깐 닿으면 거의 늘 0)
 *   physFS = 지금 프레임 첫 걸음 번호 · physF0 = 지난 프레임 첫 걸음 번호 · gfx_frame_mark 가 화면 프레임마다 (스크립트를 깨우기 직전) 넘김 */
static long physF0 = 1, physFS = 1;
void gfx_frame_mark(void) { physF0 = physFS; physFS = physN + 1; }
/* ---- 닿은 상대 · 접점 (0.9.6 · col / jook 의 obj.id.collidedObjId · collidedPointX/Y/Z (.번호)) ----
 *   오브젝트마다 작은 고정 목록 (HITS_N · 처음 닿을 때 한 번만 잡음 · 닿을 때마다 할당 없음) · 걸음 번호 (2D physN · 3D boxN) 가 바뀌면 비움 (isCollided 와 같은 '지난 걸음')
 *   같은 상대는 한 칸 (접점 = 이 걸음 안 접점들의 평균) · 접점은 이 오브젝트 자리 (가운데) 기준 · 읽을 때 가운데에 가까운 순 · 꽉 차면 가장 먼 것을 바꿈 */
#define HITS_N 8
typedef struct Hits { long n; int k; struct { const char *id; double p[3]; int c; } h[HITS_N]; } Hits;
static double hitD2(const double *p) { return p[0] * p[0] + p[1] * p[1] + p[2] * p[2]; }
static void hitAdd(Obj *o, long N, const char *other, double x, double y, double z) {   /* x y z = 세계 좌표의 접점 */
    if (!o || !other || o->id[0] == '\x01') return;   /* 합친 타일 (\x01cm · \x01jm) 은 colUnmerge / jookUnmerge 가 원래 타일로 */
    Hits *H = o->hits; if (!H) H = o->hits = jb_calloc(sizeof(Hits));
    if (H->n != N) { if (o->kind == OK_M3D || H->n < physF0) H->k = 0; H->n = N; }   /* 2D 는 지난 프레임부터 닿은 것을 둠 */
    double p[3] = {x - o->pos[0], y - o->pos[1], o->kind == OK_M3D && o->m3 ? z - o->m3->z : 0};
    for (int i = 0; i < H->k; i++) if (H->h[i].id == other) { int c = ++H->h[i].c; for (int a = 0; a < 3; a++) H->h[i].p[a] += (p[a] - H->h[i].p[a]) / c; return; }
    int i = H->k;
    if (i == HITS_N) { int f = 0; for (int j = 1; j < HITS_N; j++) if (hitD2(H->h[j].p) > hitD2(H->h[f].p)) f = j; if (hitD2(p) >= hitD2(H->h[f].p)) return; i = f; }
    else H->k++;
    H->h[i].id = other; H->h[i].c = 1; memcpy(H->h[i].p, p, sizeof p);
}
static void hitDel(Hits *H, int i) { H->h[i] = H->h[--H->k]; }
/* jook.setArcadePhysics; (프로그램 전체 · 되돌리기 없음): 콜라이더 (colliders · jook 몸) 에 힘을 주는 유체 (Fluwery 부력 · 끌림 · 미는 것) · 부피 (wakppuBall 소성 부피 지킴)
 *   바람 (SteamFunk 구역 바람 · 기체가 미는 힘) · 파열 (wakppuBall 연결부 끊어짐) 을 계산하지 않음 — 그것만을 위한 명령은 알림 한 줄 (이름마다 한 번) 과 함께 건너뜀 */
static int ARCADE;
static int arcSkip(Node *c, const char *n) {
    static char said[16][64]; static int ns; char k[64]; snprintf(k, sizeof k, "%s.%s", c->lib ? c->lib : "", n);
    for (int i = 0; i < ns; i++) if (!strcmp(said[i], k)) return S_OK;
    if (ns < 16) memcpy(said[ns++], k, sizeof k);
    printf("⚠ %s 은(는) 지금 비활성화되어 있습니다 (jook.setArcadePhysics) — 건너뜁니다\n", k); fflush(stdout); return S_OK;
}
static HM kids, links;           /* id → IdSet */
static HM imgAlias;              /* 이름 → 경로 */
typedef struct { const char *img, *path; double x1, y1, x2, y2; Node *n; } TexDef;
static HM texDefs;
typedef struct { const char **frames; int n; double ms; } AnimeDef;
static HM animes;
static Obj **animObjs; static int nAnimObjs, capAnimObjs;
static HM sceneByName; static const char **sceneNames; static int nSceneNames;   /* 번호 → 이름 */
static HM camMainByScene;        /* (장면 + 1) → id */
static const char **camOrder; static int nCamOrder;
static HM keyBinds;              /* 키 → IdSet */
int GFX_SHOW_COL;
static char bgColor[8] = "#000";
const char *gfx_bg_color(void) { return bgColor; }
static void sceneBg(void) { skf(SCN); snprintf(bgColor, sizeof bgColor, "%s", BGS[SCN][0] ? BGS[SCN] : "#000"); rd_set_bg(bgColor); }   /* 장면이 바뀌면 그 장면의 배경색 */
int gfx_dis_on(void) { return disOn != 0; }
static const char *ID_CAM_DEFAULT;

/* 장면 코드 · 팝업 */
static Tk **sceneInsts; static int nSceneInsts;
typedef struct { int scene; Tk **insts; int n; double at; int hasCam; double camPos[2], camZoom; const char *camFollow; volatile int closed; } Pop;
static Pop **popStack; static int nPop;

/* tween · moveObj */
typedef struct Tw { Obj *o; int prop; double from[4], to[4]; double start, ms; int nv; volatile int started, done; int active, ease; } Tw;   /* prop: 1 scale 2 alpha 3 angle 4 ov 5 color */
static Tw **tweens; static int nTw, capTw;
typedef struct An { Obj *o; const char *id; int ease; double from[2], to[2], start, ms; int startOnly; volatile int started, done; int active; } An;
static An **anims; static int nAn, capAn;

static void physStart(void);
static void redraw(void);
static void vidGone(Obj *o); static void sldGone(Obj *o); static void vidStep(void); static Obj *modelPut(const char *id, Model3 *md, const double *pos, const double *size, const char *color, Node *c); static void vidMove(Obj *a, Obj *b); static void vidFaces(Obj *o); static void objRemove(Obj *o);   /* 동영상 (g03d) · 지우기 (g13) */
static void inbGone(Obj *o);   /* 입력칸 놓기 (g03c) */
static void tblFree(Obj *o);   /* 표 놓기 (g12b) */
static void checkTriggers(void);
static void fitText(Obj *o);

/* ---------- 살아 있음 (활성 · 지금 장면) ---------- */
static int pipLive(int s); static int liveDraw, PIP_IN;   /* 장면 칸 (g03b_pip.c): 칸 장면의 오브젝트도 살아 있음 (물리 · 애니메이션) · 그리기 목록만 그 장면 것 */
static int inScene(Obj *x) {
    if (!x->hasScenes) return 1;
    for (int i = 0; i < x->nscenes; i++) if (x->scenes[i] == -1 || x->scenes[i] == curScene || (!liveDraw && pipLive(x->scenes[i]))) return 1;
    return 0;
}
int gfx_live(Obj *o) {
    if (!offOn && !sceneOn) return 1;
    for (Obj *x = o; x; ) {
        if (x->off) return 0;
        if (sceneOn && x->hasScenes && !inScene(x)) return 0;
        x = x->parent ? obj_get(x->parent) : NULL;
    }
    return 1;
}
#define live gfx_live
static void scenesSet1(Obj *o, int s) { free(o->scenes); o->scenes = jb_alloc(sizeof(int)); o->scenes[0] = s; o->nscenes = 1; o->hasScenes = 1; }
static void scenesAdd(Obj *o, int s) { for (int i = 0; i < o->nscenes; i++) if (o->scenes[i] == s) return; o->scenes = jb_realloc(o->scenes, sizeof(int) * (o->nscenes + 1)); o->scenes[o->nscenes++] = s; o->hasScenes = 1; }

/* ---------- 카메라 ---------- */
static int camNow(double *x, double *y, double *z) {
    if (!camOn) return 0;
    Obj *o = obj_get(hm_get(&camMainByScene, (void *)(intptr_t)((sceneOn ? curScene : 0) + 1)));
    if (!o || !live(o)) o = obj_get(ID_CAM_DEFAULT);
    if (!o) return 0;
    *x = o->pos[0]; *y = o->pos[1]; *z = o->zoom ? o->zoom : 1; return 1;
}
int gfx_cam_now(double *x, double *y, double *z) { return camNow(x, y, z); }   /* render.c 의 페이지 좌표 */
static void toW(double x, double y, double *ox, double *oy) {
    double cx, cy, cz; if (camNow(&cx, &cy, &cz)) { *ox = cx + x / cz; *oy = cy + y / cz; } else { *ox = x; *oy = y; }
}
unsigned gfx_obj_gen(void) { return OBJ_GEN; }
void gfx_draw_list(DrawList *dl) {
    static Obj **buf, **buf2; static int cap;
    static DrawList dlC; static unsigned dlG; static Obj **TX; static int nTX, capTX; static int dlOff = -1; if (dlOff < 0) dlOff = getenv("JDH_NODLCACHE") != NULL;
    double cx = 0, cy = 0, cz = 1; int k = camNow(&cx, &cy, &cz);
    int cacheOK = !dlOff && !offOn && !sceneOn && renderLim <= 0;   /* 목록이 그대로면 (만들기 · 지우기 · 목록을 바꿀 수 있는 명령 없음) 지난 프레임 목록 그대로 — 오브젝트 2 만 개를 매 프레임 훑지 않음 */
    if (cacheOK && dlG == OBJ_GEN && dlC.v) { for (int i = 0; i < nTX; i++) fitText(TX[i]); *dl = dlC; dl->hasCam = k; dl->camX = cx; dl->camY = cy; dl->camZ = cz; dl->gen = dlG; return; }
    if (cap < NORD + 1) { cap = NORD + 64; buf = jb_realloc(buf, sizeof(Obj*) * cap); buf2 = jb_realloc(buf2, sizeof(Obj*) * cap); }
    int n = 0, n2 = 0; nTX = 0; liveDraw = 1;
    FOR_OBJ(o) {
        if (o->kind == OK_F3D) continue;   /* 3D 면 (id_1 …) 은 모델이 fids 로 찾아 그림 — 목록에서 빼면 매 프레임 그리기 고리 (3D · 2D) 가 나무 2 만 그루의 면 4 만 개를 건너뛰지 않아도 됨 */
        if ((offOn || sceneOn) && !live(o)) continue;
        if (renderLim > 0 && !o->ui) {
            double R = renderLim / (k ? cz : 1), dx = o->pos[0] - (k ? cx : 0), dy = o->pos[1] - (k ? cy : 0), r = R + hypot(o->scale[0], o->scale[1]) / 2;
            if (dx * dx + dy * dy > r * r) continue;
        }
        if (o->kind == OK_TEXT) { fitText(o); if (nTX == capTX) { capTX = capTX ? capTX * 2 : 32; TX = jb_realloc(TX, sizeof(Obj *) * capTX); } TX[nTX++] = o; }
        buf[n++] = o;
        if (o->ui || (o->kind != OK_M3D && o->kind != OK_NONE) || (o->gas && o->gas->dim == 2)) buf2[n2++] = o;
    }
    liveDraw = 0;
    if (layerOn) {   /* 안정 정렬 (같은 레이어는 만든 순서) — 거의 정렬된 흔한 경우는 삽입 정렬, 많이 옮겨야 하면 병합 정렬 (전에는 늘 삽입 = 최악 n²) */
        long budget = 8L * n + 64, moves = 0; int i = 1;
        for (; i < n && moves <= budget; i++) { Obj *x = buf[i]; int j = i - 1; while (j >= 0 && buf[j]->layer > x->layer) { buf[j + 1] = buf[j]; j--; moves++; } buf[j + 1] = x; }
        if (i < n) {
            static Obj **tmp; static int capT; if (capT < n) { capT = n + 64; tmp = jb_realloc(tmp, sizeof(Obj*) * capT); }
            for (int w = 1; w < n; w *= 2) {
                for (int lo = 0; lo < n - w; lo += 2 * w) {
                    int mid = lo + w, hi = lo + 2 * w < n ? lo + 2 * w : n, a = lo, b = mid, k = lo;
                    if (buf[mid - 1]->layer <= buf[mid]->layer) continue;
                    while (a < mid && b < hi) tmp[k++] = buf[b]->layer < buf[a]->layer ? buf[b++] : buf[a++];
                    while (a < mid) tmp[k++] = buf[a++];
                    while (b < hi) tmp[k++] = buf[b++];
                    memcpy(buf + lo, tmp + lo, sizeof(Obj*) * (hi - lo));
                }
            }
        }
    }
    dl->v = buf; dl->n = n; dl->hasCam = k; dl->camX = cx; dl->camY = cy; dl->camZ = cz;
    if (n2 == n || !layerOn) { if (n2 == n) { dl->v2 = buf; dl->n2 = n; } else { dl->v2 = buf2; dl->n2 = n2; } }   /* 레이어 정렬이 없으면 만든 순서 그대로 */
    else if (n2 <= 4096) { for (int i = 1; i < n2; i++) { Obj *x = buf2[i]; int j = i - 1; while (j >= 0 && buf2[j]->layer > x->layer) { buf2[j + 1] = buf2[j]; j--; } buf2[j + 1] = x; } dl->v2 = buf2; dl->n2 = n2; }   /* 안정 (같은 레이어 = 만든 순서) */
    else { dl->v2 = buf; dl->n2 = n; }   /* 2D 가 아주 많으면 전체 목록 (예전과 같음) */
    if (cacheOK) { dlC = *dl; dlG = OBJ_GEN; dl->gen = dlG; } else { dlC.v = NULL; dl->gen = 0; }
}

/* ---------- 공통 ---------- */
static const char *NOOBJ = "오브젝트 기능이 꺼져 있습니다 — 먼저 dis.setupObject(); 를 실행하세요";
static const char *NOSCENE = "장면 기능이 꺼져 있습니다 — 먼저 can.setUpScene(); 을 실행하세요";
static Obj *objOf(const char *id, Node *n) {
    if (!objOn) RT(n, "%s", NOOBJ);
    if (id[0] == '&' && !id[1]) { if (!C.selfNow) RT(n, "\"&\" 는 후킹된 클래스 (jaw.hookClass) 나 귀속된 run 안에서만 붙은 오브젝트를 가리킵니다"); id = C.selfNow; }   /* "&" = 붙은 오브젝트 */
    if (!*id && C.selfNow) id = C.selfNow;
    Obj *o = obj_get(jb_in(id));
    if (!o) RT(n, "오브젝트 '%s' 이(가) 없습니다 (dis.setObject 로 먼저 만드세요)", id);
    return o;
}
static void parseColor(Value v, Node *n, char out[8]) {
    if (v.k == V_STR && jb_hex_ok(v.u.s)) {
        const char *h = v.u.s[0] == '#' ? v.u.s + 1 : v.u.s;
        if (strlen(h) == 3) snprintf(out, 8, "#%c%c%c%c%c%c", h[0], h[0], h[1], h[1], h[2], h[2]); else snprintf(out, 8, "#%s", h);
        return;
    }
    if (v.k == V_NUM) {
        char raw[40];
        if (n && n->k == N_NUM && !n->isFloat) snprintf(raw, sizeof raw, "%s", n->raw);
        else { char *s = fmt_any(v); snprintf(raw, sizeof raw, "%s", s); free(s); }
        size_t L = strlen(raw); int dig = 1; for (size_t i = 0; i < L; i++) if (!isdigit((unsigned char)raw[i])) dig = 0;
        if (dig && (L == 3 || L == 6)) { if (L == 3) snprintf(out, 8, "#%c%c%c%c%c%c", raw[0], raw[0], raw[1], raw[1], raw[2], raw[2]); else snprintf(out, 8, "#%s", raw); return; }
        RT(n, "색은 헥스코드여야 합니다 (예: \"#ff8800\" 또는 114514) — 받은 값: %s", raw);
    }
    if (v.k == V_STR) RT(n, "색은 헥스코드여야 합니다 (예: \"#ff8800\" 또는 114514) — 받은 값: \"%s\"", v.u.s);
    RT(n, "색은 헥스코드여야 합니다 (예: \"#ff8800\" 또는 114514)");
}
static void colorArg(Node *a, Env *env, char out[8]) { Value v = ev(a, env); if (a->chk == TY_STRING && v.k != V_STR) { char *k = kind_txt(v); RT(a, "리스트 항목이 문자열이 아닙니다 (값: %s)", k); } parseColor(v, a, out); v_free(&v); }
static double textH(Obj *o) { int lines = 1; for (const char *p = o->text; p && *p; p++) if (*p == '\n') lines++; return fabs(o->scale[1]) * (1 + 1.2 * (lines - 1)); }
static double nudX(Obj *o) { return o->hasNud ? o->nud[0] * fabs(o->scale[0]) / 2 : 0; }
static double nudY(Obj *o) { return o->hasNud ? o->nud[1] * (o->kind == OK_TEXT ? textH(o) : fabs(o->scale[1])) / 2 : 0; }
static double measure(const char *t, double size) {
    if (!strchr(t, '\n')) return rd_measure(t, size);
    double m = 0; const char *p = t;
    for (;;) { const char *e = strchr(p, '\n'); char *l = jb_strndup(p, e ? (size_t)(e - p) : strlen(p)); double w = rd_measure(l, size); free(l); if (w > m) m = w; if (!e) break; p = e + 1; }
    return m;
}
static void fitText(Obj *o) {
    if (o->kind != OK_TEXT) return;
    double size = fabs(o->scale[1]); if (!size) size = o->size;
    if (o->fitOk && o->fitT && !strcmp(o->fitT, o->text) && o->fitS == size && o->scale[0] == o->fitW) return;
    o->size = size; free(o->fitT); o->fitT = jb_strdup(o->text); o->fitS = size;
    o->fitW = o->scale[0] = measure(o->text, size); o->scale[1] = size; o->fitOk = 1;
}
void gfx_font_changed(void) { FOR_OBJ(o) if (o->kind == OK_TEXT) o->fitOk = 0; }
static int needRedraw;
static void redraw(void) { needRedraw = 1; }

/* ---------- 부모 · 자식 · 묶음 · 회전 ---------- */
static void shiftKids(const char *id, double dx, double dy, IdSet *seen) {
    IdSet *ks = setOf(&kids, id, 0), *fw = setOf(&links, id, 0);
    if ((!ks || !ks->n) && (!fw || !fw->n)) return;
    if (dx == 0 && dy == 0) return;
    IdSet local = {0}; int mine = 0;
    if (!seen) { seen = &local; is_add(seen, id); mine = 1; }
    for (int pass = 0; pass < 2; pass++) {
        IdSet *S_ = pass ? fw : ks; if (!S_) continue;
        for (int i = 0; i < S_->n; i++) {
            const char *k = S_->v[i];
            if (is_has(seen, k)) continue; is_add(seen, k);
            Obj *c = obj_get(k); if (!c) continue;
            c->pos[0] += dx; c->pos[1] += dy; shiftKids(k, dx, dy, seen);
        }
    }
    if (mine) free(local.v);
}
static void unlinkAll(const char *id) {
    IdSet *L = setOf(&links, id, 0); if (!L) return;
    for (int i = 0; i < L->n; i++) { IdSet *o = setOf(&links, L->v[i], 0); if (o) { is_del(o, id); if (!o->n) hm_del(&links, L->v[i]); } }
    hm_del(&links, id);
}
static void movePos(Obj *o, double x, double y) { if (o->pln) plDirty = 1; double dx = x - o->pos[0], dy = y - o->pos[1]; o->pos[0] = x; o->pos[1] = y; shiftKids(o->id, dx, dy, NULL); }
static int isAncestor(const char *a, const char *b) {
    int n = 0; for (Obj *x = obj_get(b); x && x->parent && n < 1000; x = obj_get(x->parent), n++) if (x->parent == a) return 1;
    return 0;
}
static void rotGroup(Obj *o, double da) {
    if (!da) return;
    double px = o->pos[0], py = o->pos[1];
    IdSet *L0 = setOf(&links, o->id, 0);
    if (L0 && L0->n) {
        IdSet g = {0}, st = {0}; is_add(&g, o->id); is_add(&st, o->id);
        while (st.n) { const char *x = st.v[--st.n]; IdSet *L = setOf(&links, x, 0); if (L) for (int i = 0; i < L->n; i++) if (!is_has(&g, L->v[i]) && obj_has(L->v[i])) { is_add(&g, L->v[i]); if (st.n == st.cap) { st.cap = st.cap ? st.cap * 2 : 4; st.v = jb_realloc(st.v, sizeof(char*) * st.cap); } st.v[st.n++] = L->v[i]; } }
        px = 0; py = 0; for (int i = 0; i < g.n; i++) { Obj *m = obj_get(g.v[i]); px += m->pos[0]; py += m->pos[1]; } px /= g.n; py /= g.n;
        free(g.v); free(st.v);
    }
    if (o->hasPiv) {   /* 회전축을 정한 오브젝트: 그 점을 축으로 (묶인 것 · 자식도 같이) — 기준점 (setObjNudge) 만큼 옮긴 가운데에서 잼 */
        double w = o->angle * D2R, pc = cos(w), ps = sin(w), nx = nudX(o), ny = nudY(o);
        px = o->pos[0] + nx + o->piv[0] * pc - o->piv[1] * ps; py = o->pos[1] + ny + o->piv[0] * ps + o->piv[1] * pc;
    }
    IdSet seen = {0}; is_add(&seen, o->id);
    Obj **all = jb_alloc(sizeof(Obj*) * 8); int na = 0, ca = 8; all[na++] = o;
    for (int qi = 0; qi < na; qi++) {   /* 너비 우선 대신 깊이 우선 (편집기 walk 와 같은 결과) */
        Obj *cur = all[qi];
        for (int pass = 0; pass < 2; pass++) {
            IdSet *S_ = setOf(pass ? &links : &kids, cur->id, 0); if (!S_) continue;
            for (int i = 0; i < S_->n; i++) if (!is_has(&seen, S_->v[i])) { is_add(&seen, S_->v[i]); Obj *m = obj_get(S_->v[i]); if (m) { if (na == ca) { ca *= 2; all = jb_realloc(all, sizeof(Obj*) * ca); } all[na++] = m; } }
        }
    }
    double r = da * D2R, c = cos(r), sn = sin(r);
    for (int i = 0; i < na; i++) { Obj *m = all[i]; double ox = o->hasPiv ? nudX(m) : 0, oy = o->hasPiv ? nudY(m) : 0, x = m->pos[0] + ox - px, y = m->pos[1] + oy - py; m->pos[0] = px + x * c - y * sn - ox; m->pos[1] = py + x * sn + y * c - oy; m->angle += da; }
    free(all); free(seen.v);
}
static void setAng(Obj *o, double a) { rotGroup(o, a - o->angle); o->angle = a; }
static void uiTree(Obj *o) { o->ui = 1; IdSet *ks = setOf(&kids, o->id, 0); if (ks) for (int i = 0; i < ks->n; i++) { Obj *c = obj_get(ks->v[i]); if (c && !c->ui) uiTree(c); } }

/* ---------- moveObj · tween ---------- */
static An *animOf(const char *id) { for (int i = 0; i < nAn; i++) if (anims[i]->active && anims[i]->o->id == id) return anims[i]; return NULL; }
static void animEnd(An *a) { a->active = 0; a->started = 1; a->done = 1; }
static void animBlock(Obj *o) { An *a = animOf(o->id); if (a && a->o == o) animEnd(a); else if (a) animEnd(a); }
static Tw *twOf(Obj *o, int prop) { for (int i = 0; i < nTw; i++) if (tweens[i]->active && tweens[i]->o->id == o->id && tweens[i]->prop == prop) return tweens[i]; return NULL; }
static void caTwin(Obj *o, int k, int on);
static void twEnd(Tw *w) { if (w->prop >= 10 && w->prop <= 12) caTwin(w->o, w->prop - 10, 0); w->active = 0; w->started = 1; w->done = 1; }
/* 무덤의 오브젝트를 놓음 — run.c 의 주 반복이 화면 그리기 직전에 (GIL 안 · 그리기 · 누르기 기록은 그 프레임에 새로 만듦).
 *   tween · 이동 · 애니메이션 목록이 아직 가리키면 다음 번으로 미룸 (그 목록이 다음 틱에 스스로 뺌).
 *   그 오브젝트만의 것만 놓음: 그리기 캐시 · 글자 · 꼭짓점 · 맞춤 글자 — 태그 · 장면 · 귀속 · 버튼 상태 · 3D 는 다시 만든 오브젝트가 이어받아 같이 쓸 수 있어 그대로 */
void rd_obj_gone(Obj *o);
void rd_drop_hits(void);
volatile int RT_GC_REQ;
void gfx_gc(void) {
    gfx_reap();
    FOR_OBJ(o) if (!o->dead && o->rc && o->frz > 0) { rd_obj_gone(o); o->frz = 0; }   /* 지난 그림에서 화면 밖이던 것 (다시 보이면 그때 만듦) */
    rd_gc_caches();
}
static void saFree(SkAnim *A);
void gfx_reap(void) {
    if (!nGrave) return;
    int w_ = 0, freed = 0;
    for (int i = 0; i < nGrave; i++) {
        Obj *o = GRAVE[i]; int busy = 0;
        for (int q = 0; q < nTw && !busy; q++) if (tweens[q]->o == o) busy = 1;
        for (int q = 0; q < nAn && !busy; q++) if (anims[q]->o == o) busy = 1;
        for (int q = 0; q < nAnimObjs && !busy; q++) if (animObjs[q] == o) busy = 1;
        if (!busy) { intptr_t q = (intptr_t)hm_get(&OIDX, o->id); if (q && ORD[q - 1] == o) busy = 1; }   /* 다시 들어갔으면 (드묾) 놓지 않음 — 전체를 훑지 않고 id 로 */
        if (busy) { GRAVE[w_++] = o; continue; }
        if (!freed) { rd_drop_hits(); freed = 1; }
        rd_obj_gone(o); if (o->ter) { ter_free(o->ter); o->ter = NULL; }
        if (o->inb) inbGone(o);
        if (o->sld) sldGone(o);
        if (o->vid) vidGone(o);
        if (o->tbl) tblFree(o);
        free(o->text); free(o->fitT); free(o->pts); softFree(o); free(o->hits);
        if (o->m3 && o->m3 != &JMM0) { M3 *m = o->m3; free((void *)m->fids); free(m->svm); free(m->slc); free(m->dvl); free(m->dvf); free(m->fco); saFree(m->sa); free(m); o->m3 = NULL; }   /* 3D 기록 (전에는 놓지 않아 다시 만들 때마다 새어 나감) — 면 · 모양 · 빛 캐시는 함께 쓰는 것이라 두고, 이 오브젝트 것만 */
        if (o->an) free(o->an);
        free(o);
    }
    if (freed) OBJ_GEN++;   /* 목록 캐시가 놓은 오브젝트를 들고 있지 않게 */
    nGrave = w_;
}
static void hexRgb(const char *h, double *rgb) {
    const char *x = h[0] == '#' ? h + 1 : h; char b[7];
    if (strlen(x) == 3) { b[0] = b[1] = x[0]; b[2] = b[3] = x[1]; b[4] = b[5] = x[2]; b[6] = 0; } else { snprintf(b, sizeof b, "%s", x); }
    long n = strtol(b, NULL, 16); rgb[0] = n >> 16 & 255; rgb[1] = n >> 8 & 255; rgb[2] = n & 255;
}
static void rgbHex(const double *v, char out[8]) {
    int c[3]; for (int i = 0; i < 3; i++) { double x = floor(v[i] + 0.5); c[i] = x < 0 ? 0 : x > 255 ? 255 : (int)x; }
    snprintf(out, 8, "#%02x%02x%02x", c[0], c[1], c[2]);
}
static int waitFlag(void *p) { return *(volatile int *)p; }
/* 지금 값 → to 로 ms 동안 — 바뀌기 시작하면 (첫 프레임) 다음 줄 */
static int TW_EASE;   /* 다음 tween 의 이징 (jb_ease id · 0 = 고른 빠르기) */
static void fanBuild(Obj *o);
/* 색조 (k 0) · 채도 (1) · 명도 (2) — 모델에 쓰면 그 면 모두에 · 면에 쓰면 그 면만 */
static const float CA0[3] = {0, 1, 1};
static void caPut1(Obj *o, int k, double v, int set) {
    if (!o->caOn) { memcpy(o->ca, CA0, sizeof o->ca); o->caM = 0; }
    o->ca[k] = (float)v; if (set) o->caM |= 1 << k; else o->caM &= ~(1 << k); o->caOn = o->caM || memcmp(o->ca, CA0, sizeof o->ca) != 0;
}
static void caPut(Obj *o, int k, double v, int set) { caPut1(o, k, v, set); if (o->kind == OK_M3D && o->m3) for (int i = 0; i < o->m3->nf; i++) { Obj *f = obj_get(o->m3->fids[i]); if (f) caPut1(f, k, v, set); } }
static void caTw1(Obj *o, int k, int on) { if (on) o->caTw |= 1 << k; else o->caTw &= ~(1 << k); }
static void caTwin(Obj *o, int k, int on) { if (((o->caTw >> k) & 1) == on) return; caTw1(o, k, on); if (o->kind == OK_M3D && o->m3) for (int i = 0; i < o->m3->nf; i++) { Obj *f = obj_get(o->m3->fids[i]); if (f) caTw1(f, k, on); } }
static void caCopy(Obj *d, const Obj *s) { d->caOn = s->caOn; d->caM = s->caM; d->caTw = 0; memcpy(d->ca, s->ca, sizeof d->ca); }
static double caFrom(Obj *o, int k, int set) {   /* 서서히 바꿀 때의 처음 값 */
    if (o->caOn && ((o->caM >> k) & 1) == set) return o->ca[k]; if (!set) return CA0[k];
    double c[3]; hexRgb(o->color, c); rd_adj_rgb(o, c); double mx = fmax(c[0], fmax(c[1], c[2])), D = mx - fmin(c[0], fmin(c[1], c[2]));
    if (k == 2) return mx / 255; if (k == 1) return mx > 0 ? D / mx : 0; if (D <= 0) return 0;
    double h = mx == c[0] ? (c[1] - c[2]) / D : mx == c[1] ? 2 + (c[2] - c[0]) / D : 4 + (c[0] - c[1]) / D; return h < 0 ? h * 60 + 360 : h * 60;
}
static int tween(Obj *o, int prop, const double *to, int nv, double ms, Env *env, Node *c) {
    rt_need_async(c);
    Tw *prev = twOf(o, prop); if (prev) twEnd(prev);
    Tw *w = jb_calloc(sizeof(Tw)); w->o = o; w->prop = prop; w->nv = nv; w->ms = ms; w->start = perf_now(); w->active = 1; w->ease = TW_EASE; TW_EASE = 0;
    if (prop == 1) { w->from[0] = o->scale[0]; w->from[1] = o->scale[1]; }
    else if (prop == 2) w->from[0] = o->alpha < 0 ? 255 : o->alpha;
    else if (prop == 3) w->from[0] = o->angle;
    else if (prop == 4) { hexRgb(o->ovColor, w->from); w->from[3] = o->ovA; }
    else if (prop == 8 || prop == 9) w->from[0] = o->fan[prop - 7];   /* 부채꼴 벌어진 각 · 가운데 방향 */
    else if (prop >= 10 && prop <= 12) { w->from[0] = caFrom(o, prop - 10, to[1] > 0); w->from[1] = to[1]; caTwin(o, prop - 10, 1); }   /* 색조 · 채도 · 명도 · 둘째 값 = 절댓값인지 */
    else hexRgb(o->color, w->from);
    memcpy(w->to, to, sizeof(double) * nv);
    if (nTw == capTw) { capTw = capTw ? capTw * 2 : 16; tweens = jb_realloc(tweens, sizeof(Tw*) * capTw); }
    tweens[nTw++] = w;
    physStart();
    int r = rt_wait_until(waitFlag, (void *)&w->started, env, 0);
    C.sliceT = rt_mono();
    return r;
}
static void tweenStep(double now) {
    int w_ = 0;
    for (int i = 0; i < nTw; i++) {
        Tw *w = tweens[i];
        if (!w->active) continue;
        if (obj_get(w->o->id) != w->o) { twEnd(w); continue; }
        if (nPop && !live(w->o)) { tweens[w_++] = w; continue; }
        double k = (now - w->start) / w->ms; if (k > 1) k = 1;
        double ke = w->ease > 0 && k < 1 ? jb_ease(w->ease, k) : k;
        double v[4]; for (int q = 0; q < w->nv; q++) v[q] = w->from[q] + (w->to[q] - w->from[q]) * ke;
        if (w->prop == 1) { w->o->scale[0] = v[0]; w->o->scale[1] = v[1]; }
        else if (w->prop == 2) w->o->alpha = (int)floor(v[0] + 0.5);
        else if (w->prop == 3) setAng(w->o, v[0]);
        else if (w->prop == 8 || w->prop == 9) { w->o->fan[w->prop - 7] = w->prop == 8 ? fmin(360, fmax(0, v[0])) : v[0]; fanBuild(w->o); }
        else if (w->prop == 4) { rgbHex(v, w->o->ovColor); double a = floor(v[3] + 0.5); w->o->ovA = a < 0 ? 0 : a > 255 ? 255 : (int)a; w->o->hasOv = 1; }
        else if (w->prop >= 10 && w->prop <= 12) { if (k >= 1) caTwin(w->o, w->prop - 10, 0); caPut(w->o, w->prop - 10, v[0], v[1] > 0); }
        else rgbHex(v, w->o->color);
        w->started = 1;
        if (k >= 1) { twEnd(w); continue; }
        tweens[w_++] = w;
    }
    nTw = w_;
}
static int pathBlocked(Obj *o, const double *to) {
    if (!colOn || !o->hasCol || !live(o) || o->ui) return 0;
    double hw = fabs(o->colSize[0]) / 2, hh = fabs(o->colSize[1]) / 2, E = 1e-6;
    double sx = o->pos[0] + o->colOff[0], sy = o->pos[1] + o->colOff[1], ex = to[0] + o->colOff[0], ey = to[1] + o->colOff[1];
    double x0 = fmin(sx, ex) - hw, x1 = fmax(sx, ex) + hw, y0 = fmin(sy, ey) - hh, y1 = fmax(sy, ey) + hh;
    IdSet *lk = setOf(&links, o->id, 0);
    FOR_OBJ(b) {
        if (b == o || !b->hasCol || !live(b) || b->ui) continue;
        if ((o->parent || b->parent) && (isAncestor(o->id, b->id) || isAncestor(b->id, o->id))) continue;
        if (lk && is_has(lk, b->id)) continue;
        double bx = b->pos[0] + b->colOff[0], by = b->pos[1] + b->colOff[1], bw = fabs(b->colSize[0]) / 2, bh = fabs(b->colSize[1]) / 2;
        if (fabs(bx - sx) < bw + hw - E && fabs(by - sy) < bh + hh - E) continue;
        if (bx - bw < x1 - E && bx + bw > x0 + E && by - bh < y1 - E && by + bh > y0 + E) return 1;
    }
    return 0;
}
static int moveAnim(Obj *o, const double *to, double ms, int startOnly, int ease, Env *env, Node *c) {
    if (pathBlocked(o, to)) { An *p = animOf(o->id); if (p) animEnd(p); return S_OK; }
    rt_need_async(c);
    An *p = animOf(o->id); if (p) animEnd(p);
    An *a = jb_calloc(sizeof(An)); a->o = o; a->id = o->id; a->ease = ease; a->from[0] = o->pos[0]; a->from[1] = o->pos[1]; a->to[0] = to[0]; a->to[1] = to[1];
    a->start = perf_now(); a->ms = ms; a->startOnly = startOnly; a->active = 1;
    if (nAn == capAn) { capAn = capAn ? capAn * 2 : 16; anims = jb_realloc(anims, sizeof(An*) * capAn); }
    anims[nAn++] = a;
    physStart();
    int r = rt_wait_until(waitFlag, startOnly ? (void *)&a->started : (void *)&a->done, env, 0);
    C.sliceT = rt_mono();
    return r;
}

/* ---------- 텍스쳐 · 애니메이션 ---------- */
typedef struct { Img *img; int w, h, failed; const char *path; } ImgE;
static HM imgCache;
static ImgE *imgOf(const char *path, Node *n) {
    ImgE *e = hm_get(&imgCache, path);
    if (!e) {
        e = jb_calloc(sizeof(ImgE)); e->path = path; hm_put(&imgCache, path, e);
        e->img = rd_image(path, &e->w, &e->h, &e->failed);
        if (e->failed) RT(n, "이미지 '%s' 을(를) 읽지 못했습니다 (손상되었거나 지원하지 않는 형식)", path);
    }
    return e;
}
static void showTex(Obj *o, const char *tid, Node *n) {
    TexDef *d = hm_get(&texDefs, tid);
    if (!o->hasTex) strcpy(o->color, "#ffffff");
    ImgE *e = imgOf(d->path, n ? n : d->n);
    o->hasTex = 1; o->tex.ref = e->img; o->tex.tid = d->img; o->tex.path = d->path; o->tex.x1 = d->x1; o->tex.y1 = d->y1; o->tex.x2 = d->x2; o->tex.y2 = d->y2;
    redraw();
}
static void animObjAdd(Obj *o) { for (int i = 0; i < nAnimObjs; i++) if (animObjs[i] == o) return; if (nAnimObjs == capAnimObjs) { capAnimObjs = capAnimObjs ? capAnimObjs * 2 : 16; animObjs = jb_realloc(animObjs, sizeof(Obj*) * capAnimObjs); } animObjs[nAnimObjs++] = o; }
static void animObjDel(Obj *o) { for (int i = 0; i < nAnimObjs; i++) if (animObjs[i] == o) { animObjs[i] = animObjs[--nAnimObjs]; return; } }
static void animeStart(Obj *o, const char *aid, double sp, double t0, Node *n) {
    AnimeDef *A = hm_get(&animes, aid);
    Anime *an = o->an ? o->an : jb_calloc(sizeof(Anime));
    an->id = aid; an->frames = A->frames; an->nframes = A->n; an->dur = A->ms / sp; an->start = t0; an->k = 0; an->hasNext = 0; an->n = n;
    o->an = an; showTex(o, A->frames[0], n); animObjAdd(o); physStart();
}
static void animeStop(Obj *o) { if (o->an) { free(o->an); o->an = NULL; animObjDel(o); } }
static void animeStep(double now) {
    for (int i = 0; i < nAnimObjs; i++) {
        Obj *o = animObjs[i];
        if (obj_get(o->id) != o || !o->an) { animObjs[i--] = animObjs[--nAnimObjs]; continue; }
        if (nPop && !live(o)) continue;
        Anime *A = o->an; long k = (long)floor((now - A->start) / A->dur);
        if (k >= A->nframes) {
            if (A->hasNext) animeStart(o, A->nextId, A->nextSp, A->start + A->dur * A->nframes, A->n);
            else { free(o->an); o->an = NULL; animObjs[i--] = animObjs[--nAnimObjs]; }
            continue;
        }
        if (k != A->k && k >= 0) { A->k = (int)k; showTex(o, A->frames[k], A->n); }
    }
}

