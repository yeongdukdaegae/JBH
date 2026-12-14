/* DisPlayer · colliders · Canvas · Magellan · soundMaster · SeongBin — 편집기 실행기의 오브젝트 부분을 옮김
 *   오브젝트 · 부모/자식 · 묶음 · 회전 · 충돌 · 트리거 · moveObj · tween · 애니메이션 · 타일맵 · 장면 · 팝업 · 카메라 · 버튼 · 스피커
 */
#define _GNU_SOURCE
#include "rt.h"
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
extern int jb_is_img(const char *), jb_is_aud(const char *), jb_is_ttf(const char *), jb_is_tl(const char *);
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
static unsigned OBJ_GEN = 1;   /* (0.10.1) 오브젝트 목록 · 속성이 바뀌었을 수 있음 (만들기 · 지우기 · 명령) — 틱마다 전체를 훑던 것을 목록 캐시로 */
static int softAny, trigAny;   /* 말랑 몸 · 트리거가 한 번이라도 생김 (없으면 틱마다 훑지 않음) */
static int nTextObj;    /* 살아 있는 글자 오브젝트 수 — 0 이면 매 틱 fitText 를 위해 모두 훑지 않음 */
static int actDirty = 1; /* 움직일 수 있는 오브젝트가 새로 생겼을 수 있음 → 다음 물리 틱에서 다시 훑음 */
static void grpGone(Obj *o);
static void bury(Obj *o) {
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
/* ---- 닿은 상대 · 접점 (0.9.6 · col / jook 의 obj.id.collidedObjId · collidedPointX/Y/Z (.번호)) ----
 *   오브젝트마다 작은 고정 목록 (HITS_N · 처음 닿을 때 한 번만 잡음 · 닿을 때마다 할당 없음) · 걸음 번호 (2D physN · 3D boxN) 가 바뀌면 비움 (isCollided 와 같은 '지난 걸음')
 *   같은 상대는 한 칸 (접점 = 이 걸음 안 접점들의 평균) · 접점은 이 오브젝트 자리 (가운데) 기준 · 읽을 때 가운데에 가까운 순 · 꽉 차면 가장 먼 것을 바꿈 */
#define HITS_N 8
typedef struct Hits { long n; int k; struct { const char *id; double p[3]; int c; } h[HITS_N]; } Hits;
static double hitD2(const double *p) { return p[0] * p[0] + p[1] * p[1] + p[2] * p[2]; }
static void hitAdd(Obj *o, long N, const char *other, double x, double y, double z) {   /* x y z = 세계 좌표의 접점 */
    if (!o || !other || o->id[0] == '\x01') return;   /* 합친 타일 (\x01cm · \x01jm) 은 colUnmerge / jookUnmerge 가 원래 타일로 */
    Hits *H = o->hits; if (!H) H = o->hits = jb_calloc(sizeof(Hits));
    if (H->n != N) { H->n = N; H->k = 0; }
    double p[3] = {x - o->pos[0], y - o->pos[1], o->kind == OK_M3D && o->m3 ? z - o->m3->z : 0};
    for (int i = 0; i < H->k; i++) if (H->h[i].id == other) { int c = ++H->h[i].c; for (int a = 0; a < 3; a++) H->h[i].p[a] += (p[a] - H->h[i].p[a]) / c; return; }
    int i = H->k;
    if (i == HITS_N) { int f = 0; for (int j = 1; j < HITS_N; j++) if (hitD2(H->h[j].p) > hitD2(H->h[f].p)) f = j; if (hitD2(p) >= hitD2(H->h[f].p)) return; i = f; }
    else H->k++;
    H->h[i].id = other; H->h[i].c = 1; memcpy(H->h[i].p, p, sizeof p);
}
static void hitDel(Hits *H, int i) { H->h[i] = H->h[--H->k]; }
/* jook.setArcadePhysics(); (0.9.6 · 프로그램 전체 · 되돌리기 없음): 콜라이더 (colliders · jook 몸) 에 힘을 주는 유체 (Fluwery 부력 · 끌림 · 미는 것) · 부피 (wakppuBall 소성 부피 지킴) ·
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
typedef struct Tw { Obj *o; int prop; double from[4], to[4]; double start, ms; int nv; volatile int started, done; int active; } Tw;   /* prop: 1 scale 2 alpha 3 angle 4 ov 5 color */
static Tw **tweens; static int nTw, capTw;
typedef struct An { Obj *o; const char *id; int ease; double from[2], to[2], start, ms; int startOnly; volatile int started, done; int active; } An;
static An **anims; static int nAn, capAn;

static void physStart(void);
static void redraw(void);
static void checkTriggers(void);
static void fitText(Obj *o);

/* ---------- 살아 있음 (활성 · 지금 장면) ---------- */
static int inScene(Obj *x) {
    if (!x->hasScenes) return 1;
    for (int i = 0; i < x->nscenes; i++) if (x->scenes[i] == -1 || x->scenes[i] == curScene) return 1;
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
int gfx_cam_now(double *x, double *y, double *z) { return camNow(x, y, z); }   /* (0.10.0a) render.c 의 페이지 좌표 */
static void toW(double x, double y, double *ox, double *oy) {
    double cx, cy, cz; if (camNow(&cx, &cy, &cz)) { *ox = cx + x / cz; *oy = cy + y / cz; } else { *ox = x; *oy = y; }
}
unsigned gfx_obj_gen(void) { return OBJ_GEN; }
void gfx_draw_list(DrawList *dl) {
    static Obj **buf, **buf2; static int cap;
    static DrawList dlC; static unsigned dlG; static Obj **TX; static int nTX, capTX; static int dlOff = -1; if (dlOff < 0) dlOff = getenv("JDH_NODLCACHE") != NULL;
    double cx = 0, cy = 0, cz = 1; int k = camNow(&cx, &cy, &cz);
    int cacheOK = !dlOff && !offOn && !sceneOn && renderLim <= 0;   /* (0.10.1) 목록이 그대로면 (만들기 · 지우기 · 목록을 바꿀 수 있는 명령 없음) 지난 프레임 목록 그대로 — 오브젝트 2 만 개를 매 프레임 훑지 않음 */
    if (cacheOK && dlG == OBJ_GEN && dlC.v) { for (int i = 0; i < nTX; i++) fitText(TX[i]); *dl = dlC; dl->hasCam = k; dl->camX = cx; dl->camY = cy; dl->camZ = cz; dl->gen = dlG; return; }
    if (cap < NORD + 1) { cap = NORD + 64; buf = jb_realloc(buf, sizeof(Obj*) * cap); buf2 = jb_realloc(buf2, sizeof(Obj*) * cap); }
    int n = 0, n2 = 0; nTX = 0;
    FOR_OBJ(o) {
        if (o->kind == OK_F3D) continue;   /* (0.10.1) 3D 면 (id_1 …) 은 모델이 fids 로 찾아 그림 — 목록에서 빼면 매 프레임 그리기 고리 (3D · 2D) 가 나무 2 만 그루의 면 4 만 개를 건너뛰지 않아도 됨 */
        if ((offOn || sceneOn) && !live(o)) continue;
        if (renderLim > 0 && !o->ui) {
            double R = renderLim / (k ? cz : 1), dx = o->pos[0] - (k ? cx : 0), dy = o->pos[1] - (k ? cy : 0), r = R + hypot(o->scale[0], o->scale[1]) / 2;
            if (dx * dx + dy * dy > r * r) continue;
        }
        if (o->kind == OK_TEXT) { fitText(o); if (nTX == capTX) { capTX = capTX ? capTX * 2 : 32; TX = jb_realloc(TX, sizeof(Obj *) * capTX); } TX[nTX++] = o; }
        buf[n++] = o;
        if (o->ui || (o->kind != OK_M3D && o->kind != OK_NONE) || (o->gas && o->gas->dim == 2)) buf2[n2++] = o;
    }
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
static void movePos(Obj *o, double x, double y) { double dx = x - o->pos[0], dy = y - o->pos[1]; o->pos[0] = x; o->pos[1] = y; shiftKids(o->id, dx, dy, NULL); }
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
    for (int i = 0; i < na; i++) { Obj *m = all[i]; double x = m->pos[0] - px, y = m->pos[1] - py; m->pos[0] = px + x * c - y * sn; m->pos[1] = py + x * sn + y * c; m->angle += da; }
    free(all); free(seen.v);
}
static void setAng(Obj *o, double a) { rotGroup(o, a - o->angle); o->angle = a; }
static void uiTree(Obj *o) { o->ui = 1; IdSet *ks = setOf(&kids, o->id, 0); if (ks) for (int i = 0; i < ks->n; i++) { Obj *c = obj_get(ks->v[i]); if (c && !c->ui) uiTree(c); } }

/* ---------- moveObj · tween ---------- */
static An *animOf(const char *id) { for (int i = 0; i < nAn; i++) if (anims[i]->active && anims[i]->o->id == id) return anims[i]; return NULL; }
static void animEnd(An *a) { a->active = 0; a->started = 1; a->done = 1; }
static void animBlock(Obj *o) { An *a = animOf(o->id); if (a && a->o == o) animEnd(a); else if (a) animEnd(a); }
static Tw *twOf(Obj *o, int prop) { for (int i = 0; i < nTw; i++) if (tweens[i]->active && tweens[i]->o->id == o->id && tweens[i]->prop == prop) return tweens[i]; return NULL; }
static void twEnd(Tw *w) { w->active = 0; w->started = 1; w->done = 1; }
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
void gfx_reap(void) {
    if (!nGrave) return;
    int w_ = 0, freed = 0;
    for (int i = 0; i < nGrave; i++) {
        Obj *o = GRAVE[i]; int busy = 0;
        for (int q = 0; q < nTw && !busy; q++) if (tweens[q]->o == o) busy = 1;
        for (int q = 0; q < nAn && !busy; q++) if (anims[q]->o == o) busy = 1;
        for (int q = 0; q < nAnimObjs && !busy; q++) if (animObjs[q] == o) busy = 1;
        if (!busy) { intptr_t q = (intptr_t)hm_get(&OIDX, o->id); if (q && ORD[q - 1] == o) busy = 1; }   /* 다시 들어갔으면 (드묾) 놓지 않음 — (0.10.1) 전체를 훑지 않고 id 로 */
        if (busy) { GRAVE[w_++] = o; continue; }
        if (!freed) { rd_drop_hits(); freed = 1; }
        rd_obj_gone(o); if (o->ter) { ter_free(o->ter); o->ter = NULL; }
        free(o->text); free(o->fitT); free(o->pts); softFree(o); free(o->hits);
        if (o->m3 && o->m3 != &JMM0) { M3 *m = o->m3; free((void *)m->fids); free(m->svm); free(m->slc); free(m->dvl); free(m->dvf); free(m->fco); free(m); o->m3 = NULL; }   /* (0.10.1) 3D 기록 (전에는 놓지 않아 다시 만들 때마다 새어 나감) — 면 · 모양 · 빛 캐시는 함께 쓰는 것이라 두고, 이 오브젝트 것만 */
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
static int tween(Obj *o, int prop, const double *to, int nv, double ms, Env *env, Node *c) {
    rt_need_async(c);
    Tw *prev = twOf(o, prop); if (prev) twEnd(prev);
    Tw *w = jb_calloc(sizeof(Tw)); w->o = o; w->prop = prop; w->nv = nv; w->ms = ms; w->start = perf_now(); w->active = 1;
    if (prop == 1) { w->from[0] = o->scale[0]; w->from[1] = o->scale[1]; }
    else if (prop == 2) w->from[0] = o->alpha < 0 ? 255 : o->alpha;
    else if (prop == 3) w->from[0] = o->angle;
    else if (prop == 4) { hexRgb(o->ovColor, w->from); w->from[3] = o->ovA; }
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
        double v[4]; for (int q = 0; q < w->nv; q++) v[q] = w->from[q] + (w->to[q] - w->from[q]) * k;
        if (w->prop == 1) { w->o->scale[0] = v[0]; w->o->scale[1] = v[1]; }
        else if (w->prop == 2) w->o->alpha = (int)floor(v[0] + 0.5);
        else if (w->prop == 3) setAng(w->o, v[0]);
        else if (w->prop == 4) { rgbHex(v, w->o->ovColor); double a = floor(v[3] + 0.5); w->o->ovA = a < 0 ? 0 : a > 255 ? 255 : (int)a; w->o->hasOv = 1; }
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

/* ---------- 콜라이더 · 트리거 · 물리 ---------- */
typedef struct { double x, y, hx, hy, c, s; } OBB;
static OBB obb(Obj *o, const double *off, const double *size) {
    double r = o->angle * D2R, c = cos(r), s = sin(r); OBB b;
    b.x = o->pos[0] + off[0] * c - off[1] * s; b.y = o->pos[1] + off[0] * s + off[1] * c; b.hx = fabs(size[0]) / 2; b.hy = fabs(size[1]) / 2; b.c = c; b.s = s; return b;
}
static int satHit(OBB *A, OBB *B, int touch, double *out) {
    double dx = A->x - B->x, dy = A->y - B->y, best = INFINITY, nx = 0, ny = 0; int bq = 0;
    double ax[4][2] = {{A->c, A->s}, {-A->s, A->c}, {B->c, B->s}, {-B->s, B->c}};
    for (int q = 0; q < 4; q++) {
        double lx = ax[q][0], ly = ax[q][1];
        double ra = A->hx * fabs(A->c * lx + A->s * ly) + A->hy * fabs(-A->s * lx + A->c * ly);
        double rb = B->hx * fabs(B->c * lx + B->s * ly) + B->hy * fabs(-B->s * lx + B->c * ly);
        double d = dx * lx + dy * ly, ov = ra + rb - fabs(d);
        if (touch ? ov < 0 : ov <= 0) return 0;
        if (q < 2 ? ov < best : ov < best * 0.95 - 0.01) { best = ov; bq = q; double sg = d < 0 ? -1 : 1; nx = lx * sg; ny = ly * sg; }   /* 거의 같으면 A 의 축 (기준 면이 단계마다 바뀌지 않게) */
    }
    out[0] = nx; out[1] = ny; out[2] = best; out[3] = bq; return 1;
}
static int pushable(Obj *o) { return !o->anchored && !animOf(o->id) && !(o->kind == OK_NONE && o->vel[0] == 0 && o->vel[1] == 0 && !o->colGrav); }
/* 질량 = 밀도 × 넓이 ÷ 10000 (100 × 100 · 밀도 1 = 1) · setMass 가 이김 · 움직이지 않는 것 = 질량 무한 (0 을 돌려줌) */
static double colInvM(Obj *o, int d) {
    if (!d) return 0;
    double m = o->cMassSet ? o->cMass : (o->cDens > 0 ? o->cDens : 1) * fabs(o->colSize[0] * o->colSize[1]) / 10000;
    return m > 1e-12 ? 1 / m : 1e12;
}
/* 관성 모멘트 = 고른 사각형 m(w² + h²)/12 + 무게 중심이 가운데에서 벗어난 만큼 m|c|² (평행축) · 회전 물리가 꺼져 있으면 0 (안 돎) */
static double colInvI(Obj *o, double im) {
    if (!o->cRot || im <= 0 || im >= 1e12) return 0;
    double m = 1 / im, w = o->colSize[0], h = o->colSize[1], I = m * (w * w + h * h) / 12 + m * (o->cCom[0] * o->cCom[0] + o->cCom[1] * o->cCom[1]);
    return I > 1e-12 ? 1 / I : 0;
}
static void colCom(Obj *o, double *p) {
    double r = o->angle * D2R, c = cos(r), s = sin(r), lx = o->colOff[0] + o->cCom[0], ly = o->colOff[1] + o->cCom[1];
    p[0] = o->pos[0] + lx * c - ly * s; p[1] = o->pos[1] + lx * s + ly * c;
}
static int clipSeg(double v[2][2], double tx, double ty, double off) {   /* t·p <= off 인 부분만 */
    double d0 = tx * v[0][0] + ty * v[0][1] - off, d1 = tx * v[1][0] + ty * v[1][1] - off;
    if (d0 > 0 && d1 > 0) return 0;
    if (d0 > 0 || d1 > 0) { double k = d0 / (d0 - d1), p[2] = {v[0][0] + (v[1][0] - v[0][0]) * k, v[0][1] + (v[1][1] - v[0][1]) * k}; if (d0 > 0) { v[0][0] = p[0]; v[0][1] = p[1]; } else { v[1][0] = p[0]; v[1][1] = p[1]; } }
    return 1;
}
/* 상자 · 상자 접점 (Box2D-lite 방식): 겹침이 가장 작은 축의 상자 = 기준 면 · 상대 상자에서 그 면을 마주 보는 모서리를 면의 폭으로 자르고, 면 안쪽에 들어온 끝점이 접점 (최대 2) */
static int obbContacts(OBB *A, OBB *B, double nx, double ny, int q, double pts[2][2], double dep[2]) {
    OBB *R = q < 2 ? A : B, *I = q < 2 ? B : A; double fx = q < 2 ? -nx : nx, fy = q < 2 ? -ny : ny;
    double ux = R->c, uy = R->s, vx = -R->s, vy = R->c, hf, ht, tx, ty;
    if (fabs(fx * ux + fy * uy) > fabs(fx * vx + fy * vy)) { hf = R->hx; ht = R->hy; tx = vx; ty = vy; } else { hf = R->hy; ht = R->hx; tx = ux; ty = uy; }
    double front = fx * R->x + fy * R->y + hf, tc = tx * R->x + ty * R->y;
    double iux = I->c, iuy = I->s, ivx = -I->s, ivy = I->c, a1 = fx * iux + fy * iuy, a2 = fx * ivx + fy * ivy, e[2][2];
    if (fabs(a1) > fabs(a2)) { double sg = a1 > 0 ? -1 : 1, cx = I->x + sg * iux * I->hx, cy = I->y + sg * iuy * I->hx; e[0][0] = cx + ivx * I->hy; e[0][1] = cy + ivy * I->hy; e[1][0] = cx - ivx * I->hy; e[1][1] = cy - ivy * I->hy; }
    else { double sg = a2 > 0 ? -1 : 1, cx = I->x + sg * ivx * I->hy, cy = I->y + sg * ivy * I->hy; e[0][0] = cx + iux * I->hx; e[0][1] = cy + iuy * I->hx; e[1][0] = cx - iux * I->hx; e[1][1] = cy - iuy * I->hx; }
    if (!clipSeg(e, tx, ty, tc + ht) || !clipSeg(e, -tx, -ty, -(tc - ht))) return 0;
    int n = 0; for (int k = 0; k < 2; k++) { double sp = fx * e[k][0] + fy * e[k][1] - front; if (sp < 0) { pts[n][0] = e[k][0]; pts[n][1] = e[k][1]; dep[n] = -sp; n++; } }
    return n;
}
/* 한 쌍의 접점: n = b 에서 a 쪽 · 겹침은 질량의 역수 비율로 밀어냄 (회전하는 쌍은 여유 0.5 를 남김) · 속도는 접점마다 충격량 (누적 충격량 ≥ 0 · 쿨롱 마찰 |jt| ≤ μ·jn)
 *   회전하는 쌍은 한 단계의 모든 접점을 모아 번갈아 여러 번 풂 (쌓인 상자가 서 있게) · 회전 없는 쌍은 바로 풂 (예전과 같은 결과) */
typedef struct { Obj *a, *b; int np; double n[2], ia, ib, s, Ia, Ib, mu, r[2][4], kn[2], kt[2], bias[2], jn[2], jt[2], za[2], zb[2], zwa, zwb; } CCt;
static void colSolve(CCt *C) {
    double *va = C->ia ? C->a->vel : C->za, *vb = C->ib ? C->b->vel : C->zb, *pwa = C->Ia ? &C->a->angVel : &C->zwa, *pwb = C->Ib ? &C->b->angVel : &C->zwb;
    double wA = *pwa, wB = *pwb, nx = C->n[0], ny = C->n[1], tx = -ny, ty = nx;
    for (int k = 0; k < C->np; k++) {
        double *r = C->r[k], vx = va[0] - wA * r[1] - (vb[0] - wB * r[3]), vy = va[1] + wA * r[0] - (vb[1] + wB * r[2]);
        double vn = vx * nx + vy * ny, nj = fmax(C->jn[k] + (C->bias[k] - vn) / C->kn[k], 0), dj = nj - C->jn[k]; C->jn[k] = nj;
        double Jx = dj * nx, Jy = dj * ny;
        if (C->mu > 0) { double vt = vx * tx + vy * ty, lim = C->mu * C->jn[k], nt = fmax(-lim, fmin(lim, C->jt[k] - vt / C->kt[k])), dt = nt - C->jt[k]; C->jt[k] = nt; Jx += dt * tx; Jy += dt * ty; }
        va[0] += Jx * C->ia; va[1] += Jy * C->ia; vb[0] -= Jx * C->ib; vb[1] -= Jy * C->ib;
        wA += C->Ia * (r[0] * Jy - r[1] * Jx); wB -= C->Ib * (r[2] * Jy - r[3] * Jx);
    }
    *pwa = wA; *pwb = wB;
}
static int colPrep(CCt *C, Obj *a, Obj *b, int da, int db, double nx, double ny, double pen, OBB *oa, OBB *ob, int q, double h) {
    double ia = colInvM(a, da), ib = colInvM(b, db), s = ia + ib; if (s <= 0) return 0;
    double Ia = colInvI(a, ia), Ib = colInvI(b, ib), pts[2][2], dep[2] = {pen, pen}; int np = 0, rot = Ia || Ib;
    if (oa) np = obbContacts(oa, ob, nx, ny, q, pts, dep);
    double ca[2], cb[2]; colCom(a, ca); colCom(b, cb);
    if (!np) { np = 1; pts[0][0] = (ca[0] + cb[0]) / 2; pts[0][1] = (ca[1] + cb[1]) / 2; dep[0] = pen; }
    /* 회전하는 쌍: 위치를 직접 옮기지 않고 접점마다 겹친 만큼 밀어내는 속도 (Baumgarte · 여유 0.5) — 기울어 박힌 모서리가 스스로 펴짐 */
    double cpen = rot ? 0 : pen, wa = ia / s, wb = ib / s;
    if (wa) movePos(a, a->pos[0] + nx * cpen * wa, a->pos[1] + ny * cpen * wa);
    if (wb) movePos(b, b->pos[0] - nx * cpen * wb, b->pos[1] - ny * cpen * wb);
    if (wa) animBlock(a); if (wb) animBlock(b);
    if (wa || wb) for (int k = 0; k < np; k++) { pts[k][0] += nx * cpen * (wa - wb) / 2; pts[k][1] += ny * cpen * (wa - wb) / 2; }
    colCom(a, ca); colCom(b, cb);
    C->a = a; C->b = b; C->np = np; C->n[0] = nx; C->n[1] = ny; C->ia = ia; C->ib = ib; C->s = s; C->Ia = Ia; C->Ib = Ib;
    C->za[0] = C->za[1] = C->zb[0] = C->zb[1] = C->zwa = C->zwb = 0;
    double fa = a->cFricSet ? a->cFric : 0, fb = b->cFricSet ? b->cFric : 0, e = fmax(a->colE, b->colE), tx = -ny, ty = nx;
    C->mu = sqrt(fa * fb);
    double *va = ia ? a->vel : C->za, *vb = ib ? b->vel : C->zb, wA = Ia ? a->angVel : 0, wB = Ib ? b->angVel : 0;
    for (int k = 0; k < np; k++) {
        double *r = C->r[k]; r[0] = pts[k][0] - ca[0]; r[1] = pts[k][1] - ca[1]; r[2] = pts[k][0] - cb[0]; r[3] = pts[k][1] - cb[1];
        double ran = r[0] * ny - r[1] * nx, rbn = r[2] * ny - r[3] * nx, rat = r[0] * ty - r[1] * tx, rbt = r[2] * ty - r[3] * tx;
        C->kn[k] = s + Ia * ran * ran + Ib * rbn * rbn; C->kt[k] = s + Ia * rat * rat + Ib * rbt * rbt;
        double vx = va[0] - wA * r[1] - (vb[0] - wB * r[3]), vy = va[1] + wA * r[0] - (vb[1] + wB * r[2]), vn = vx * nx + vy * ny;
        double nv = vn < 0 ? -vn * e : 0; if ((!ia || !ib || rot) && nv < 40) nv = 0;   /* 느리게 닿으면 (놓여 있음) 튀지 않음 — 예전 그대로 */
        if (rot && h > 0) nv = fmax(nv, 0.2 / h * fmax(0, dep[k] - 0.5));
        C->bias[k] = nv; C->jn[k] = C->jt[k] = 0;
    }
    if (a->soft || b->soft) {   /* wakppuBall: 다가오던 빠르기만큼 찌그러짐 (놓여 있는 느린 닿음은 빼고) */
        double vn = (va[0] - vb[0]) * nx + (va[1] - vb[1]) * ny;
        if (vn < -40) { double p[3] = {0, 0, 0}, na[3] = {nx, ny, 0}, nb[3] = {-nx, -ny, 0}; for (int k = 0; k < np; k++) { p[0] += pts[k][0] / np; p[1] += pts[k][1] / np; } softHit(a, na, -vn, p); softHit(b, nb, -vn, p); }
    }
    return 1;
}
static CCt *CCS; static int nCCS, capCCS;
static double colH;
static void colResolve(Obj *a, Obj *b, int da, int db, double nx, double ny, double pen, OBB *oa, OBB *ob, int q) {
    CCt one, *C = &one; int rot = (da && a->cRot) || (db && b->cRot);
    if (rot) { if (nCCS == capCCS) { capCCS = capCCS ? capCCS * 2 : 32; CCS = jb_realloc(CCS, sizeof(CCt) * capCCS); } C = &CCS[nCCS]; }
    if (!colPrep(C, a, b, da, db, nx, ny, pen, oa, ob, q, colH)) return;
    if (rot) nCCS++; else colSolve(C);   /* 회전 없음: 한 번 (예전 결과 그대로) */
}
typedef struct { double lo[3], hi[3]; int key, *mem, nm; } MGrp;
static int mgAx, mgDim;
static int mgCmp(const void *x, const void *y) {
    const MGrp *a = x, *b = y; if (a->key != b->key) return a->key < b->key ? -1 : 1;
    for (int q = 0; q < mgDim; q++) { if (q == mgAx) continue; if (fabs(a->lo[q] - b->lo[q]) > 1e-6) return a->lo[q] < b->lo[q] ? -1 : 1; if (fabs(a->hi[q] - b->hi[q]) > 1e-6) return a->hi[q] < b->hi[q] ? -1 : 1; }
    return a->lo[mgAx] < b->lo[mgAx] ? -1 : a->lo[mgAx] > b->lo[mgAx];
}
static int mgMerge(MGrp *G, int n, int dim) {   /* 축마다 한 번씩: 다른 축 범위가 같고 이 축에서 맞닿으면 합침 → 남은 묶음 수 */
    static const int ORD3[3] = {0, 2, 1}, ORD2[2] = {0, 1}; mgDim = dim;
    for (int r = 0; r < dim; r++) {
        mgAx = dim == 3 ? ORD3[r] : ORD2[r]; qsort(G, n, sizeof(MGrp), mgCmp); int m = 0;
        for (int i = 0; i < n; i++) {
            MGrp *c = m ? &G[m - 1] : NULL; int same = c && c->key == G[i].key;
            for (int q = 0; same && q < dim; q++) if (q != mgAx && (fabs(c->lo[q] - G[i].lo[q]) > 1e-6 || fabs(c->hi[q] - G[i].hi[q]) > 1e-6)) same = 0;
            if (same && G[i].lo[mgAx] <= c->hi[mgAx] + 1e-6) {
                c->hi[mgAx] = fmax(c->hi[mgAx], G[i].hi[mgAx]); c->mem = jb_realloc(c->mem, sizeof(int) * (c->nm + G[i].nm)); memcpy(c->mem + c->nm, G[i].mem, sizeof(int) * G[i].nm); c->nm += G[i].nm; free(G[i].mem);
            } else G[m++] = G[i];
        }
        n = m;
    }
    return n;
}
static int mgKey(double e, double f, int fs) {   /* 머티리얼이 같은지 (반발 · 마찰) */
    static double K[64][3]; static int nK;
    for (int i = 0; i < nK; i++) if (K[i][0] == e && K[i][1] == f && K[i][2] == fs) return i;
    if (nK < 64) { K[nK][0] = e; K[nK][1] = f; K[nK][2] = fs; return nK++; } return -1;
}
/* 2D (colliders): 같은 방식 — 서 있는 (밀리지 않는) 돌지 않은 사각 콜라이더 중 머티리얼이 같고 맞닿은 것을 큰 사각형 하나로 */
static Obj **CMO; static Obj *CMS; static int nCMS; static MGrp *CMG; static Obj **CMB; static int nCMB; static unsigned long long CMSig = 1;
static int colStatic(Obj *o) { return !(pushable(o) || (!o->anchored && animOf(o->id))); }
static int colMerged(Obj **cs, int n, Obj ***out) {
    static int off = -1; if (off < 0) off = getenv("JDH_NO_COL_MERGE") != NULL;
    *out = cs; if (off || n < 3) return n;
    int ns = 0; unsigned long long sig = 1469598103934665603ULL;
    char *st = jb_calloc(n);
    for (int i = 0; i < n; i++) {
        Obj *o = cs[i]; if (o->angle || o->cRot || o->soft || o->parent || setOf(&kids, o->id, 0) || !colStatic(o) || setOf(&links, o->id, 0)) continue;
        st[i] = 1; ns++;
        double v[7] = {o->pos[0] + o->colOff[0], o->pos[1] + o->colOff[1], fabs(o->colSize[0]), fabs(o->colSize[1]), o->colE, o->cFricSet ? o->cFric : -1, (double)i};
        sig ^= (unsigned long long)(uintptr_t)o; sig *= 1099511628211ULL; for (int q = 0; q < 7; q++) { unsigned long long u; memcpy(&u, &v[q], 8); sig ^= u; sig *= 1099511628211ULL; }
    }
    if (ns < 2) { free(st); return n; }
    if (sig != CMSig) {
        CMSig = sig; for (int g = 0; g < nCMS; g++) free(CMG[g].mem); free(CMG); free(CMS);
        MGrp *G = jb_calloc(sizeof(MGrp) * ns); int m = 0;
        for (int i = 0; i < n; i++) if (st[i]) {
            Obj *o = cs[i]; double c[2] = {o->pos[0] + o->colOff[0], o->pos[1] + o->colOff[1]};
            for (int q = 0; q < 2; q++) { G[m].lo[q] = c[q] - fabs(o->colSize[q]) / 2; G[m].hi[q] = c[q] + fabs(o->colSize[q]) / 2; }
            G[m].key = mgKey(o->colE, o->cFricSet ? o->cFric : -1, o->cFricSet); if (G[m].key < 0) G[m].key = 1000 + m;
            G[m].mem = jb_alloc(sizeof(int)); G[m].mem[0] = i; G[m].nm = 1; m++;
        }
        nCMS = mgMerge(G, m, 2); CMG = G; CMS = jb_calloc(sizeof(Obj) * nCMS);
        for (int g = 0; g < nCMS; g++) {
            if (G[g].nm < 2) continue; Obj *f = cs[G[g].mem[0]]; CMS[g] = *f; CMS[g].hits = NULL;
            char nm[32]; snprintf(nm, sizeof nm, "\x01" "cm%d", g); CMS[g].id = jb_in(nm); CMS[g].parent = NULL; CMS[g].soft = NULL;
            CMS[g].pos[0] = (G[g].lo[0] + G[g].hi[0]) / 2; CMS[g].pos[1] = (G[g].lo[1] + G[g].hi[1]) / 2;
            CMS[g].colOff[0] = CMS[g].colOff[1] = 0; CMS[g].colSize[0] = G[g].hi[0] - G[g].lo[0]; CMS[g].colSize[1] = G[g].hi[1] - G[g].lo[1];
            CMS[g].vel[0] = CMS[g].vel[1] = 0; CMS[g].angVel = 0; CMS[g].anchored = 1;
        }
    }
    CMO = jb_realloc(CMO, sizeof(Obj *) * (n + nCMS)); int k = 0;
    char *grouped = jb_calloc(n); for (int g = 0; g < nCMS; g++) if (CMG[g].nm >= 2) for (int q = 0; q < CMG[g].nm; q++) if (CMG[g].mem[q] < n) grouped[CMG[g].mem[q]] = 1;
    for (int i = 0; i < n; i++) if (!grouped[i]) CMO[k++] = cs[i];
    for (int g = 0; g < nCMS; g++) if (CMG[g].nm >= 2) CMO[k++] = &CMS[g];
    free(grouped); free(st); CMB = cs; nCMB = n; *out = CMO; return k;
}
static Obj *cmNear(int g, Obj **cs, int n, const double *c) {   /* 합친 묶음 g 에서 점 c 에 가장 가까운 원래 타일 */
    double best = 1e300; Obj *bo = NULL;
    for (int q = 0; q < CMG[g].nm; q++) {
        int j = CMG[g].mem[q]; if (j >= n) continue; Obj *t = cs[j]; double d2 = 0;
        for (int a = 0; a < 2; a++) { double e = fabs(c[a] - (t->pos[a] + t->colOff[a])) - fabs(t->colSize[a]) / 2; if (e > 0) d2 += e * e; }
        if (d2 < best) { best = d2; bo = t; }
    }
    return bo;
}
static void colUnmerge(void) {   /* 큰 사각형과 부딪힌 몸: 상대를 가장 가까운 원래 타일로 */
    Obj **cs = CMB; int n = nCMB;
    for (int i = 0; i < n; i++) {   /* collidedObjId 목록: 합친 사각형 → 접점에 가장 가까운 원래 타일 (그 타일에도 이 몸을) */
        Obj *o = cs[i]; Hits *H = o->hits; if (o->colN != physN || !H || H->n != physN) continue;
        for (int q = H->k - 1; q >= 0; q--) {
            if (H->h[q].id[0] != '\x01') continue; int g = atoi(H->h[q].id + 3); double w[2] = {o->pos[0] + H->h[q].p[0], o->pos[1] + H->h[q].p[1]};
            hitDel(H, q); if (g < 0 || g >= nCMS) continue; Obj *bo = cmNear(g, cs, n, w);
            if (bo) { hitAdd(o, physN, bo->id, w[0], w[1], 0); hitAdd(bo, physN, o->id, w[0], w[1], 0); }
        }
    }
    for (int i = 0; i < n; i++) {
        Obj *o = cs[i]; if (o->colN != physN || !o->colWith || o->colWith[0] != '\x01') continue;
        int g = atoi(o->colWith + 3); if (g < 0 || g >= nCMS) continue;
        double c[2] = {o->pos[0] + o->colOff[0], o->pos[1] + o->colOff[1]}, best = 1e300; Obj *bo = NULL;
        for (int q = 0; q < CMG[g].nm; q++) {
            int j = CMG[g].mem[q]; if (j >= n) continue; Obj *t = cs[j]; double d2 = 0;
            for (int a = 0; a < 2; a++) { double e = fabs(c[a] - (t->pos[a] + t->colOff[a])) - fabs(t->colSize[a]) / 2; if (e > 0) d2 += e * e; }
            if (d2 < best) { best = d2; bo = t; }
        }
        if (bo) { o->colWith = bo->id; bo->colN = physN; bo->colWith = o->id; }
    }
}
typedef struct { Obj *o; double x0, x1; int d; } CB;
static int cbcmp(const void *a, const void *b) { double x = ((const CB*)a)->x0, y = ((const CB*)b)->x0; return x < y ? -1 : x > y; }
static void collide(Obj **cs0, int n0) {
    if (n0 < 2) return;
    nCCS = 0;
    Obj **cs; int n = colMerged(cs0, n0, &cs);   /* 붙은 정적 타일은 큰 사각형 하나로 */
    CB *L = jb_alloc(sizeof(CB) * n);
    for (int i = 0; i < n; i++) {
        Obj *o = cs[i]; double cx, ex;
        if (o->angle) { OBB B = obb(o, o->colOff, o->colSize); cx = B.x; ex = B.hx * fabs(B.c) + B.hy * fabs(B.s); }
        else { cx = o->pos[0] + o->colOff[0]; ex = fabs(o->colSize[0]) / 2; }
        L[i].o = o; L[i].x0 = cx - ex; L[i].x1 = cx + ex; L[i].d = pushable(o) || (!o->anchored && animOf(o->id));
    }
    /* 같은 x 면 원래 순서 (안정 정렬) */
    for (int i = 1; i < n; i++) { CB x = L[i]; int j = i - 1; while (j >= 0 && L[j].x0 > x.x0) { L[j + 1] = L[j]; j--; } L[j + 1] = x; }
    /* nd[k] = k 이후 첫 '움직이는 몸' — 서 있는 A 는 움직이는 B 와만 짝을 보면 되므로 서 있는 것 (타일 바닥 등) 을 건너뜀 · 짝을 보는 순서는 그대로 */
    int *nd = jb_alloc(sizeof(int) * (n + 1)); nd[n] = n;
    for (int k = n - 1; k >= 0; k--) nd[k] = L[k].d ? k : nd[k + 1];
    for (int i = 0; i < n; i++) {
        CB *A = &L[i]; Obj *a = A->o;
        for (int k = A->d ? i + 1 : nd[i + 1]; k < n; k = A->d ? k + 1 : nd[k + 1]) {
            CB *B = &L[k]; if (B->x0 > A->x1) break;
            if (!A->d && !B->d) continue;
            Obj *b = B->o;
            if ((a->parent || b->parent) && (isAncestor(a->id, b->id) || isAncestor(b->id, a->id))) continue;
            IdSet *lk = setOf(&links, a->id, 0); if (lk && is_has(lk, b->id)) continue;
            int da = A->d, db = B->d; double nx, ny, pen, h4[4] = {0, 0, 0, 0}, cp[2]; OBB oa, ob;
            int rot = (da && a->cRot) || (db && b->cRot);
            if (a->angle || b->angle || rot) {
                oa = obb(a, a->colOff, a->colSize); ob = obb(b, b->colOff, b->colSize);
                if (!satHit(&oa, &ob, 0, h4)) continue; nx = h4[0]; ny = h4[1]; pen = h4[2];
                double pt[2][2], dp[2]; int np = obbContacts(&oa, &ob, nx, ny, (int)h4[3], pt, dp);   /* 접점 (collidedPointX/Y) — 없으면 두 가운데의 중간 */
                cp[0] = np ? (pt[0][0] + pt[np - 1][0]) / 2 : (oa.x + ob.x) / 2; cp[1] = np ? (pt[0][1] + pt[np - 1][1]) / 2 : (oa.y + ob.y) / 2;
            } else {
                double ax = a->pos[0] + a->colOff[0], ay = a->pos[1] + a->colOff[1], bx = b->pos[0] + b->colOff[0], by = b->pos[1] + b->colOff[1];
                double dx = ax - bx, dy = ay - by;
                double px = (fabs(a->colSize[0]) + fabs(b->colSize[0])) / 2 - fabs(dx); if (px <= 0) continue;
                double py = (fabs(a->colSize[1]) + fabs(b->colSize[1])) / 2 - fabs(dy); if (py <= 0) continue;
                nx = px < py ? (dx < 0 ? -1 : 1) : 0; ny = px < py ? 0 : (dy < 0 ? -1 : 1); pen = px < py ? px : py;
                cp[0] = (fmax(ax - fabs(a->colSize[0]) / 2, bx - fabs(b->colSize[0]) / 2) + fmin(ax + fabs(a->colSize[0]) / 2, bx + fabs(b->colSize[0]) / 2)) / 2;   /* 접점 ≈ 겹친 사각형의 가운데 */
                cp[1] = (fmax(ay - fabs(a->colSize[1]) / 2, by - fabs(b->colSize[1]) / 2) + fmin(ay + fabs(a->colSize[1]) / 2, by + fabs(b->colSize[1]) / 2)) / 2;
            }
            a->colN = b->colN = physN; a->colWith = b->id; b->colWith = a->id;
            hitAdd(a, physN, b->id, cp[0], cp[1], 0); hitAdd(b, physN, a->id, cp[0], cp[1], 0);
            colResolve(a, b, da, db, nx, ny, pen, rot ? &oa : NULL, &ob, (int)h4[3]);
        }
    }
    for (int it = 0; it < 12 && nCCS; it++) for (int k = 0; k < nCCS; k++) colSolve(&CCS[k]);
    free(L); free(nd);
    if (cs != cs0) colUnmerge();
}
static int boxOf(Obj *o, double *b) {
    if (o->hasCol) { b[0] = o->pos[0] + o->colOff[0]; b[1] = o->pos[1] + o->colOff[1]; b[2] = fabs(o->colSize[0]) / 2; b[3] = fabs(o->colSize[1]) / 2; return 1; }
    if (o->kind == OK_NONE) return 0;
    if (o->kind == OK_TEXT) { fitText(o); b[0] = o->pos[0] + nudX(o); b[1] = o->pos[1] + nudY(o); b[2] = fabs(o->scale[0]) / 2; b[3] = textH(o) / 2; return 1; }
    b[0] = o->pos[0] + nudX(o); b[1] = o->pos[1] + nudY(o); b[2] = fabs(o->scale[0]) / 2; b[3] = fabs(o->scale[1]) / 2; return 1;
}
static int trigTouch(Obj *t, Obj *o, double tx, double ty, double tw, double th, OBB *TB, int *hasTB) {
    double b[4]; if (!boxOf(o, b)) return 0;
    if (!t->angle && !o->angle) return fabs(b[0] - tx) <= b[2] + tw && fabs(b[1] - ty) <= b[3] + th;
    if (!*hasTB) { *TB = obb(t, t->trigOff, t->trigSize); *hasTB = 1; }
    OBB ob; if (o->hasCol) ob = obb(o, o->colOff, o->colSize);
    else { double r = o->angle * D2R; ob.x = b[0]; ob.y = b[1]; ob.hx = b[2]; ob.hy = b[3]; ob.c = cos(r); ob.s = sin(r); }
    double h[4]; return satHit(TB, &ob, 1, h);
}
static void checkTriggers(void) {
    if (!trigOn) return;
    FOR_OBJ(t) {
        if (!t->hasTrig || !live(t) || t->ui) continue;
        double tx = t->pos[0] + t->trigOff[0], ty = t->pos[1] + t->trigOff[1], tw = fabs(t->trigSize[0]) / 2, th = fabs(t->trigSize[1]) / 2;
        OBB TB; int hasTB = 0; const char *hit = NULL;
        if (t->trigId && *t->trigId && obj_has(t->trigId)) { Obj *o = obj_get(t->trigId); if (live(o) && trigTouch(t, o, tx, ty, tw, th, &TB, &hasTB)) hit = t->trigId; }
        if (!hit) for (int j = 0; j < NORD && !hit; j++) {
            Obj *o = ORD[j]; if (!o) continue;
            if (o == t || o->ui || (o->hasTrig && !o->hasCol && o->kind == OK_NONE) || !live(o) || isAncestor(o->id, t->id) || isAncestor(t->id, o->id)) continue;
            if (trigTouch(t, o, tx, ty, tw, th, &TB, &hasTB)) hit = o->id;
        }
        if (hit) { t->isTrig = 1; t->trigId = hit; trigAny = 1; }
        else if (!t->trigHold) { t->isTrig = 0; t->trigId = ""; }
    }
}
static Obj *trigOf(Obj *o, Node *n) { if (!o->hasTrig) RT(n, "'%s' 은(는) 트리거가 아닙니다 (col.setTrigger 로 만든 오브젝트만)", o->id); checkTriggers(); return o; }
static int isActive(Obj *o) { return !o->anchored && (o->vel[0] != 0 || o->vel[1] != 0 || (o->hasCol && o->colGrav) || (o->cRot && o->angVel != 0)); }
static int physOn; static double physLast, tickAcc;
static void physStart(void) { actDirty = 1; if (physOn) return; physOn = 1; physLast = perf_now(); tickAcc = 0; }
static void physKick(Obj *o) { actDirty = 1; if (isActive(o)) physStart(); }
static void fitAllText(void) {   /* (0.10.1) 글자 오브젝트 목록은 오브젝트 목록이 바뀔 때만 다시 (전에는 매 틱 전체를 훑음) */
    if (nTextObj <= 0) return;
    static Obj **L; static int nL, capL; static unsigned g;
    if (g != OBJ_GEN) { nL = 0; for (int i = 0; i < NORD; i++) if (ORD[i] && ORD[i]->kind == OK_TEXT) { if (nL == capL) { capL = capL ? capL * 2 : 32; L = jb_realloc(L, sizeof(Obj *) * capL); } L[nL++] = ORD[i]; } g = OBJ_GEN; }
    for (int i = 0; i < nL; i++) if (L[i]->kind == OK_TEXT && !L[i]->dead) fitText(L[i]);
}
static void spatial(void);
static double spatT;
static int camFollow(void) {
    int any = 0;
    for (int i = 0; i < nCamOrder; i++) {
        Obj *k = obj_get(camOrder[i]); if (!k || !k->follow) continue;
        any = 1; Obj *t = obj_get(k->follow);
        if (t && (k->pos[0] != t->pos[0] || k->pos[1] != t->pos[1])) movePos(k, t->pos[0], t->pos[1]);
    }
    return any;
}
static int physTick(double dt) {
    physN++;
    double now = perf_now(); int any = nTw > 0 || nAnimObjs > 0, active = nAn > 0 || nTw > 0 || nAnimObjs > 0;
    if (nAnimObjs) animeStep(now);
    if (nTw) { tweenStep(now); fitAllText(); }
    if (nAn) {
        int w_ = 0;
        for (int i = 0; i < nAn; i++) {
            An *a = anims[i]; if (!a->active) continue;
            Obj *o = obj_get(a->id); if (!o) { animEnd(a); continue; }
            if (nPop && !live(o)) { anims[w_++] = a; continue; }
            double k = (now - a->start) / a->ms; if (k > 1) k = 1;
            double q = a->ease > 0 && k < 1 ? jb_ease(a->ease, k) : k;
            movePos(o, a->from[0] + (a->to[0] - a->from[0]) * q, a->from[1] + (a->to[1] - a->from[1]) * q); any = 1;
            a->started = 1;
            if (k >= 1) { animEnd(a); continue; }
            anims[w_++] = a;
        }
        nAn = w_;
    }
    static Obj **cs; static int capcs; int ncs = 0; double minH = INFINITY, maxV = 0;
    if (capcs < NORD + 1) { capcs = NORD + 64; cs = jb_realloc(cs, sizeof(Obj*) * capcs); }
    if (colOn) FOR_OBJ(o) if (o->hasCol && live(o) && !o->ui) {
        cs[ncs++] = o;
        double a = fabs(o->colSize[0]) / 2, b = fabs(o->colSize[1]) / 2;
        if (!a) a = INFINITY; if (!b) b = INFINITY;
        minH = fmin(minH, fmin(a, b));
    }
    /* 움직이는 오브젝트 목록 (만든 순서) — 카메라 따라가기만 있어도 매 틱 (250 번/초) 모든 오브젝트를 두 번씩 훑던 것을 한 번으로,
     *   지난 틱에 하나도 없었고 그 뒤로 새로 생기거나 속도를 준 것이 없으면 (actDirty) 아예 훑지 않음 */
    static Obj **act; static int capAct, nActLast;
    if (capAct < NORD + 1) { capAct = NORD + 64; act = jb_realloc(act, sizeof(Obj*) * capAct); }
    int nact = 0;
    if (actDirty || nActLast > 0 || ncs) {
        FOR_OBJ(o) if (isActive(o)) {
            act[nact++] = o;
            double g = o->hasCol && o->colGrav ? fabs(GRAVITY * gravScale) * dt : 0;
            maxV = fmax(maxV, fabs(o->vel[0]) + fabs(o->vel[1]) + g + (o->cRot ? fabs(o->angVel) * hypot(o->colSize[0], o->colSize[1]) / 2 : 0));
        }
        actDirty = 0;
    }
    nActLast = nact;
    int steps = 1;
    if (ncs && minH < INFINITY) { steps = (int)ceil(maxV * dt / fmax(1, minH)); if (steps < 1) steps = 1; if (steps > 16) steps = 16; }
    double h = dt / steps;
    for (int st = 0; st < steps; st++) {
        int moved = 0;
        /* 첫 걸음은 위 목록 · 나눈 걸음 (충돌로 새로 움직이게 된 것이 있을 수 있음) 은 전처럼 모두 */
        int nst = st == 0 ? nact : NORD;
        for (int _k = 0; _k < nst; _k++) {
            Obj *o = st == 0 ? act[_k] : ORD[_k]; if (!o) continue;
            if (!isActive(o) || animOf(o->id) || !live(o)) continue;
            active = 1;
            double *v = o->vel;
            if (o->hasCol && o->colGrav) v[1] -= GRAVITY * gravScale * h;
            if (v[0] != 0 || v[1] != 0) { movePos(o, o->pos[0] + v[0] * h, o->pos[1] + v[1] * h); moved = 1; }
            if (o->cRot && o->angVel != 0) {   /* 무게 중심을 축으로 돌림 */
                double c0[2]; colCom(o, c0); double da_ = o->angVel * h, cc = cos(da_), ss = sin(da_), dx = o->pos[0] - c0[0], dy = o->pos[1] - c0[1];
                o->angle += da_ / D2R; if (o->angle > 360 || o->angle < -360) o->angle = fmod(o->angle, 360);
                movePos(o, c0[0] + dx * cc - dy * ss, c0[1] + dx * ss + dy * cc); moved = 1;
            }
        }
        if (ncs > 1 && (moved || st == 0)) { colH = h; collide(cs, ncs); }
        any = any || moved;
    }
    if (camOn && camFollow()) { any = 1; active = 1; }
    if (any || nAn) checkTriggers();
    if (now - spatT >= 16) { spatT = now; spatial(); }
    return active;
}
#define TICK_MS 4.0
static int nRW; static void rwStep2(void);
void gfx_oje_tick(void);
static void kefStep(void); static int kefCall(Node *c, Env *env, const char *n); static int kefDisPoint(Node *c, Env *env);   /* KefRame (맨 끝) */
void gfx_tick_loop(double dtms) {
    (void)dtms;
    kefStep();   /* KefRame: 경로 이동 · 애니메이션 (물리 앞) */
    gfx_oje_tick();
    softStep();
    if (nGSS) gasStep2();   /* SteamFunk 2D 기체 */
    if (nRW && !ARCADE) rwStep2();   /* 구역 바람 (2D colliders) */
    if (needRedraw) {
        needRedraw = 0; checkTriggers();
        fitAllText();
    }
    if (perf_now() - spatT >= 33) { spatT = perf_now(); spatial(); }
    if (!physOn) return;
    double now = perf_now(), el = now - physLast; physLast = now;
    if (el > 250) el = 250;
    tickAcc += el;
    int n = 0;
    while (tickAcc >= TICK_MS) {
        tickAcc -= TICK_MS;
        if (!physTick(TICK_MS / 1000)) { tickAcc = 0; physOn = 0; return; }
        if (++n * TICK_MS >= 250) { tickAcc = 0; break; }
    }
}
int gfx_alive_ticker(void) { return physOn; }

/* ---------- 같은 id 로 다시 만들 때 ---------- */
static Obj *keepRel(Obj *old, Obj *o) {
    if (old) {
        o->parent = old->parent; o->hasCol = old->hasCol; memcpy(o->colOff, old->colOff, sizeof o->colOff); memcpy(o->colSize, old->colSize, sizeof o->colSize); o->colE = old->colE; o->colGrav = old->colGrav;
        o->anchored = old->anchored; o->hasTrig = old->hasTrig; memcpy(o->trigOff, old->trigOff, sizeof o->trigOff); memcpy(o->trigSize, old->trigSize, sizeof o->trigSize); o->trigHold = old->trigHold;
        o->isTrig = old->isTrig; o->trigId = old->trigId; o->insts = old->insts; o->ninsts = old->ninsts; o->layer = old->layer; o->hasLayer = old->hasLayer;
        o->tags = old->tags; o->ntags = old->ntags; o->alpha = old->alpha; o->hasOv = old->hasOv; memcpy(o->ovColor, old->ovColor, 8); o->ovA = old->ovA;
        o->hasGlow = old->hasGlow; memcpy(o->glowColor, old->glowColor, 8); o->glowS = old->glowS; o->off = old->off;
        o->scenes = old->scenes; o->nscenes = old->nscenes; o->hasScenes = old->hasScenes; o->hasTex = old->hasTex; o->tex = old->tex; o->texRot = old->texRot; o->angle = old->angle;
        o->colN = old->colN; o->colWith = old->colWith; o->hits = old->hits; old->hits = NULL; o->an = old->an; if (o->an) { animObjDel(old); animObjAdd(o); } old->an = NULL;
        o->ui = old->ui; o->hasNud = old->hasNud; o->nud[0] = old->nud[0]; o->nud[1] = old->nud[1]; o->btn = old->btn; o->btnSeen = old->btnSeen; o->relSeen = old->relSeen; o->bst = old->bst;
        o->cam = old->cam; o->zoom = old->zoom; o->follow = old->follow; o->spk = old->spk; o->rAny = old->rAny;
        if (!o->soft) { o->soft = old->soft; old->soft = NULL; softBox(o); } if (o->soft) softAny = 1;
        shiftKids(o->id, o->pos[0] - old->pos[0], o->pos[1] - old->pos[1], NULL);
    }
    if (o->hasCol) physKick(o);
    return o;
}
static void velNew(Obj *o, Obj *old) { if (old) { o->vel[0] = old->vel[0]; o->vel[1] = old->vel[1]; } }
static void camName(const char *id, Node *n) {
    if (!strncmp(id, "cam.", 4)) RT(n, "'cam.' 으로 시작하는 이름은 카메라 전용입니다 ('%s') — 카메라는 seo.setCam(\"이름\"); 으로 만드세요", id);
    if (!strncmp(id, "spk.", 4)) RT(n, "'spk.' 으로 시작하는 이름은 스피커 전용입니다 ('%s') — 스피커는 sou.setSpeaker(\"이름\"); 으로 만드세요", id);
}
static void setPos(Obj *o, const double *m) { if (o->pos[0] == m[0] && o->pos[1] == m[1]) return; movePos(o, m[0], m[1]); redraw(); }
static void setScale(Obj *o, const double *m) { if (o->scale[0] == m[0] && o->scale[1] == m[1]) return; o->scale[0] = m[0]; o->scale[1] = m[1]; redraw(); }

/* ---------- 귀속 (BelongObj) · 장면 코드 ---------- */
static void adopt(Obj *o) {
    const char *s = C.selfNow;
    if (!s || s == o->id || o->parent || !obj_has(s)) return;
    o->parent = s; is_add(setOf(&kids, s, 1), o->id);
}
static Slot *instSlot(Obj *o, const char *name) {
    for (int i = 0; i < o->ninsts; i++) {
        Inst *in = o->insts[i];
        for (int q = 0; q < in->env->n; q++) if (in->env->s[q]->name == name) return in->env->s[q];
        for (int r = 0; r < in->env->nrun; r++) { Env *re = in->env->runEnvs[r]; for (int q = 0; q < re->n; q++) if (re->s[q]->name == name) return re->s[q]; }
    }
    return NULL;
}
static Inst *initInst(Obj *o, const char *path) {
    for (int i = 0; i < o->ninsts; i++) if (!strcmp(o->insts[i]->path, path)) return NULL;
    Inst *in = jb_calloc(sizeof(Inst)); in->path = path; in->tk = jb_calloc(sizeof(Tk)); in->env = env_new(NULL);
    in->env->hasSelf = 1; in->env->self = o->id; in->env->tk = in->tk;
    o->insts = jb_realloc(o->insts, sizeof(Inst*) * (o->ninsts + 1)); o->insts[o->ninsts++] = in;
    rt_sys("⊕ %s → obj.%s", path, o->id);
    const char *prev = C.selfNow;
    Module *m = task_by_path(path);
    C.selfNow = o->id; rt_module_vars(m, in->env);   /* jaw.extends 부모의 변수부터 */
    C.selfNow = prev;
    return in;
}
typedef struct { NodeList *body; Env *env; } IR;
static void instRun(void *a) { IR r = *(IR *)a; free(a); C.selfNow = env_self(r.env); rt_run_body_thread(r.body, r.env); }
static void startInst(Obj *o, Inst *in) {
    Module *m = task_by_path(in->path); int rb = 0; for (int i = 0; i < m->ast.n; i++) if (m->ast.v[i]->k == N_RUN && m->ast.v[i]->str) rb = 1;
    for (int i = 0; i < m->ast.n; i++) {
        Node *r = m->ast.v[i]; if (r->k != N_RUN) continue;
        if (rb && (!r->str || strcmp(r->str, o->id))) continue;   /* (0.10.2) run belongObj 가 있는 파일: 그 오브젝트의 run 만 (나머지 run 은 처음에 한 번) */
        Env *renv = rt_run_env(in->env, r, m); env_add_run(in->env, renv);
        IR *a = jb_alloc(sizeof *a); a->body = &r->body; a->env = renv;
        const char *prev = C.selfNow;
        rt_spawn_now(instRun, a);
        C.selfNow = prev;
    }
}
static int spawnDepth;
static void born(Obj *o, Node *n) {
    if (n && !o->srcFile) { o->srcFile = n->file; o->srcLine = n->line; }
    if ((*skf(SCN) & 8) && o->kind < OK_M3D) o->ui = 1;   /* obJector (3D) 장면: 2D 는 UI 로만 */
    if (sceneOn && !o->hasScenes) scenesSet1(o, curScene);
    adopt(o);
    Belong *b = NULL; for (int i = 0; i < P.nbelongs; i++) if (!strcmp(P.belongs[i].id, o->id)) b = &P.belongs[i];
    if (!b) return;
    if (spawnDepth >= 64) RT(n, "귀속된 파일이 오브젝트를 너무 깊게 연달아 만들고 있습니다");
    spawnDepth++;
    Inst **made = jb_alloc(sizeof(Inst*) * (b->n + 1)); int nm = 0;
    for (int i = 0; i < b->n; i++) { Inst *in = initInst(o, b->files[i]); if (in) made[nm++] = in; }
    for (int i = 0; i < nm; i++) if (!made[i]->tk->dead) startInst(o, made[i]);
    free(made);
    spawnDepth--;
}
static void runSceneCode(const char *name) {
    if (!name || !*name) return;
    Belong *b = NULL; for (int i = 0; i < P.nsceneBelongs; i++) if (!strcmp(P.sceneBelongs[i].id, name)) b = &P.sceneBelongs[i];
    if (!b) return;
    for (int i = 0; i < b->n; i++) {
        Module *m = task_by_path(b->files[i]);
        Tk *tk = jb_calloc(sizeof(Tk)); Env *env = env_new(NULL); env->tk = tk;
        sceneInsts = jb_realloc(sceneInsts, sizeof(Tk*) * (nSceneInsts + 1)); sceneInsts[nSceneInsts++] = tk;
        rt_sys("⊕ %s → 장면 %s", b->files[i], name);
        const char *prev = C.selfNow;
        rt_module_vars(m, env);
        for (int q = 0; q < m->ast.n; q++) {
            Node *r = m->ast.v[q]; if (r->k != N_RUN || r->str) continue;
            Env *renv = rt_run_env(env, r, m); free(renv->dc); renv->dc = NULL;
            IR *a = jb_alloc(sizeof *a); a->body = &r->body; a->env = renv;
            rt_spawn_now(instRun, a);
        }
        C.selfNow = prev;
        if (tk->dead) break;
    }
}
static void leaveScene(void) { for (int i = 0; i < nSceneInsts; i++) sceneInsts[i]->dead = 1; nSceneInsts = 0; }
int rt_frozen_env(Tk *tk, Env *env) {
    if (tk && tk_paused(tk)) return 1;   /* jaw.freezeRun · 팝업 장면 — 기다림 (wait) 시간도 멈춤 */
    if (!nPop) return 0;
    const char *s = env ? env_self(env) : NULL;
    if (s) { Obj *o = obj_get(s); if (o && !live(o)) return 1; }
    return 0;
}
static int liveOrGone(void *p) { Obj *o = obj_get((const char *)p); return !o || live(o); }
int gfx_seq_gate(Env *env) {
    if (!(offOn || sceneOn)) return S_OK;
    const char *s = env_self(env); if (!s) return S_OK;
    Obj *so = obj_get(s);
    if (so && !live(so)) {
        while (!liveOrGone((void *)s)) { if (env->tk && tk_dead(env->tk)) return S_DEAD; rt_wait_frame(); }
        C.sliceT = rt_mono();
    }
    return S_OK;
}
Slot *gfx_pslot(const char *name, Env *env, Node *n) {
    const char *self = env_self(env);
    if (!self) RT(n, "부모 변수 '%s' 은(는) 오브젝트에 귀속되어 실행될 때만 쓸 수 있습니다", name);
    Obj *me = obj_get(self);
    int k = 0;
    for (const char *pid = me ? me->parent : NULL; pid && k < 256; k++) {
        Obj *po = obj_get(pid); if (!po) break;
        Slot *sl = instSlot(po, name); if (sl) return sl;
        pid = po->parent;
    }
    RT(n, "'%s' 을(를) 찾을 수 없습니다 — 부모 오브젝트들에 귀속된 파일에 이 변수가 없습니다 (지금 부모: %s)", name, me && me->parent ? me->parent : "없음");
    return NULL;
}
Slot *gfx_ovslot(Node *e, Env *env) {
    (void)env;
    Obj *o = objOf(e->id, e);
    Slot *sl = instSlot(o, e->name); if (sl) return sl;
    RT(e, "오브젝트 '%s' 에 변수 '%s' 이(가) 아직 없습니다 (귀속된 파일이 실행되지 않았거나, run{ } 안의 그 var 줄까지 아직 오지 않았습니다)", o->id, e->name);
    return NULL;
}
/* ---------- 객체지향: 메서드 (hero.iceTea() · <태그>.iceTea()) ---------- */
void gfx_need_obj(Node *c) { if (!objOn) RT(c, "%s", NOOBJ); }   /* (0.10.1) 메서드 값 (hero.heal) 을 부를 때 */
int gfx_method_targets(Node *c, Env *env, const char ***ids) {
    (void)env;
    if (!objOn) RT(c, "%s", NOOBJ);
    if (!c->tagCall) { Obj *o = objOf(c->lib, c); *ids = jb_alloc(sizeof(char*)); (*ids)[0] = o->id; return 1; }
    const char *tag = jb_intern(c->lib + 1, strlen(c->lib) - 2);
    *ids = jb_alloc(sizeof(char*) * (NORD + 1)); int n = 0;
    FOR_OBJ(o) { if (!live(o)) continue; for (int q = 0; q < o->ntags; q++) if (o->tags[q] == tag) { (*ids)[n++] = o->id; break; } }   /* 꺼진 (disableObj · 다른 장면) 오브젝트는 건너뜀 */
    return n;
}
Env *gfx_method_find(const char *id, const char *name, Node **def) {
    Obj *o = obj_get(id); if (!o) return NULL;
    for (int i = 0; i < o->ninsts; i++) {
        Module *m = task_by_path(o->insts[i]->path); int k = 0;
        for (; m && k < 64; m = m->ext, k++) for (int q = 0; q < m->nfuncs; q++) if (!strcmp(m->funcs[q]->name, name)) { *def = m->funcs[q]; return o->insts[i]->env; }
    }
    return NULL;
}
int gfx_belong(Node *c, Env *env) {
    if (strcmp(c->name, "BelongObj") || env_self(env)) return S_OK;
    if (!objOn) RT(c, "%s", NOOBJ);
    Obj *o = objOf(c->args.v[0]->str, c);
    Env *root = env; while (root->p) root = root->p;
    root->hasSelf = 1; root->self = o->id; C.selfNow = o->id;
    int has = 0; for (int i = 0; i < o->ninsts; i++) if (o->insts[i]->env == root) has = 1;
    if (!has) {
        Inst *in = jb_calloc(sizeof(Inst)); in->path = c->file; in->env = root; in->tk = jb_calloc(sizeof(Tk)); in->rt = 1;
        o->insts = jb_realloc(o->insts, sizeof(Inst*) * (o->ninsts + 1)); o->insts[o->ninsts++] = in;
    }
    rt_sys("⊕ %s → obj.%s (실행 중 귀속)", c->file, o->id);
    return S_OK;
}

/* ---------- 팝업 장면 ---------- */
static void camSave(Pop *f) { Obj *o = obj_get(ID_CAM_DEFAULT); f->hasCam = o != NULL; if (o) { f->camPos[0] = o->pos[0]; f->camPos[1] = o->pos[1]; f->camZoom = o->zoom; f->camFollow = o->follow; } }
static void camLoad(Pop *f) { Obj *o = obj_get(ID_CAM_DEFAULT); if (!o || !f->hasCam) return; movePos(o, f->camPos[0], f->camPos[1]); o->zoom = f->camZoom; o->follow = f->camFollow; }
static void camDefault(void) {
    if (!camOn) return;
    Obj *o = obj_get(ID_CAM_DEFAULT);
    if (!o) { o = obj_new(ID_CAM_DEFAULT, OK_NONE); o->cam = 1; o->zoom = 1; obj_set(o); camOrder = jb_realloc(camOrder, sizeof(char*) * (nCamOrder + 1)); memmove(camOrder + 1, camOrder, sizeof(char*) * nCamOrder); camOrder[0] = o->id; nCamOrder++; }
    An *a = animOf(o->id); if (a) animEnd(a);
    o->zoom = 1; o->follow = NULL; scenesSet1(o, -1); movePos(o, 0, 0);
}
static Pop *popOpen(int k, const char *nm) {
    Pop *f = jb_calloc(sizeof(Pop)); f->scene = curScene; f->insts = sceneInsts; f->n = nSceneInsts; f->at = perf_now(); camSave(f);
    for (int i = 0; i < f->n; i++) f->insts[i]->paused = 1;
    popStack = jb_realloc(popStack, sizeof(Pop*) * (nPop + 1)); popStack[nPop++] = f;
    sceneInsts = NULL; nSceneInsts = 0; curScene = k; camDefault(); sceneBg();
    rt_sys("⧉ 팝업 장면 %s", nm);
    redraw(); physStart(); runSceneCode(nm);
    return f;
}
static void popClose(Pop *f, int toScene) {
    double dur = perf_now() - f->at;
    leaveScene();
    for (int i = 0; i < nAn; i++) if (anims[i]->active) { Obj *o = obj_get(anims[i]->id); if (o && !live(o)) anims[i]->start += dur; }
    for (int i = 0; i < nTw; i++) if (tweens[i]->active && !live(tweens[i]->o)) tweens[i]->start += dur;
    for (int i = 0; i < nAnimObjs; i++) if (animObjs[i]->an && !live(animObjs[i])) animObjs[i]->an->start += dur;
    if (toScene) { curScene = f->scene; sceneInsts = f->insts; nSceneInsts = f->n; camLoad(f); sceneBg(); }
    for (int i = 0; i < f->n; i++) { f->insts[i]->paused = 0; if (!toScene) f->insts[i]->dead = 1; }
    f->closed = 1;
}
static void popAll(void) { while (nPop) popClose(popStack[--nPop], 0); }

/* ---------- 키 · 버튼 · 마우스 ---------- */
static IdSet vHeld; static HM vTap;   /* 키 → 프레임 + 1 */
void in_virtual_key(const char *k, int mode) {
    const char *ik = jb_in(k);
    if (mode == 0) hm_put(&vTap, ik, (void *)(intptr_t)(RT_FRAME + 1));
    else if (mode == 1) is_add(&vHeld, ik);
    else { is_del(&vHeld, ik); hm_put(&vTap, ik, NULL); }
}
static int inObj(Obj *o, double x, double y);
int key_on(const char *n0) {
    char kb[64]; key_canon(n0, kb, sizeof kb); const char *n = jb_in(kb);
    intptr_t t = (intptr_t)hm_get(&vTap, n);
    if (is_has(&vHeld, n) || (t && RT_FRAME <= t - 1 + 1)) return 1;
    if (in_key(n)) return 1;
    IdSet *bs = setOf(&keyBinds, n, 0);
    if (bs) for (int i = 0; i < bs->n; i++) {
        Obj *o = obj_get(bs->v[i]); if (!o || !live(o)) continue;
        if (o->kind == OK_TEXT) fitText(o);
        double (*pp)[3]; int np = in_pointers(&pp);
        for (int q = 0; q < np; q++) { double wx, wy; toW(pp[q][1], pp[q][2], &wx, &wy); if (inObj(o, wx, wy)) return 1; }
        Click *ck; int nc = in_clicks(&ck);
        for (int q = 0; q < nc; q++) { if (RT_FRAME > ck[q].f + 1) continue; double wx, wy; toW(ck[q].dx, ck[q].dy, &wx, &wy); if (inObj(o, wx, wy)) return 1; }
    }
    return 0;
}
struct Obj *rd_pick3d(double ux, double uy, struct Obj **model);
static int inObj(Obj *o, double x, double y);
static int touchHit(Obj *o, double x, double y) {   /* 묶음 (body 3): 누른 모델이 그 묶음 (하위 묶음 포함) 에 들어 있으면 */
    if (o->kind == OK_M3D && o->m3 && o->m3->grp) {
        double cx, cy, cz; if (camNow(&cx, &cy, &cz)) { x = (x - cx) * cz; y = (y - cy) * cz; }
        Obj *m = NULL; rd_pick3d(x, y, &m); for (; m && m->m3; m = m->m3->gpar) if (m == o) return 1;
        return 0;
    }
    return inObj(o, x, y);
}
static int inObj(Obj *o, double x, double y) {
    if (o->kind == OK_M3D || o->kind == OK_F3D) {   /* 3D: 화면 좌표로 되돌려 가장 앞의 면 (그린 삼각형) — SeongBin 카메라는 3D 카메라를 움직이므로 */
        double cx, cy, cz; if (camNow(&cx, &cy, &cz)) { x = (x - cx) * cz; y = (y - cy) * cz; }
        Obj *m = NULL, *f = rd_pick3d(x, y, &m); return f == o || m == o;
    }
    if (o->ui) { double cx, cy, cz; if (camNow(&cx, &cy, &cz)) { x = (x - cx) * cz; y = (y - cy) * cz; } }
    double dx = x - o->pos[0], dy = y - o->pos[1], hw = fabs(o->scale[0]) / 2, hh = (o->kind == OK_TEXT ? textH(o) : fabs(o->scale[1])) / 2;
    dx -= nudX(o); dy -= nudY(o);
    if (o->angle) { double r = o->angle * D2R, c = cos(r), s = sin(r), rx = dx * c + dy * s; dy = -dx * s + dy * c; dx = rx; }
    if (o->kind == OK_CIRCLE) return hw > 0 && hh > 0 && (dx * dx) / (hw * hw) + (dy * dy) / (hh * hh) <= 1;
    if (o->kind == OK_POLY) {
        double fx = o->scale[0] / o->pbase[0], fy = o->scale[1] / o->pbase[1]; int inn = 0;
        for (int i = 0, j = o->npts - 1; i < o->npts; j = i++) {
            double ax = o->pts[i][0] * fx, ay = o->pts[i][1] * fy, bx = o->pts[j][0] * fx, by = o->pts[j][1] * fy;
            if ((ay > dy) != (by > dy) && dx < (bx - ax) * (dy - ay) / (by - ay) + ax) inn = !inn;
        }
        return inn;
    }
    return fabs(dx) <= hw && fabs(dy) <= hh;
}
static void btnTrack(Obj *o) {
    if (!o->bst) o->bst = jb_calloc(sizeof(BtnSt));
    BtnSt *st = o->bst; int lv = live(o);
    PtrEv *L; int nl = in_ptrlog(&L);
    int i0 = nl; while (i0 > 0 && L[i0 - 1].s > st->s) i0--;
    for (int i = i0; i < nl; i++) {
        PtrEv *e = &L[i]; st->s = e->s;
        if (e->t <= o->relSeen) continue;
        int hi = -1; for (int q = 0; q < st->nheld; q++) if (st->held[q].id == e->id) hi = q;
        int was = hi >= 0 ? st->held[hi].on : 0, now = 0;
        if (lv) { double wx, wy; toW(e->x, e->y, &wx, &wy); now = inObj(o, wx, wy); }
        if (e->k == 'd' || e->k == 'm') {
            if (e->k == 'm' && was && !now && st->nrel < 64) st->rel[st->nrel++] = e->t;
            if (hi < 0 && st->nheld < 16) { hi = st->nheld++; st->held[hi].id = e->id; }
            if (hi >= 0) st->held[hi].on = now;
        } else {
            if (was && st->nrel < 64) st->rel[st->nrel++] = e->t;
            if (hi >= 0) { st->held[hi] = st->held[--st->nheld]; }
        }
    }
    double (*pp)[3]; int np = in_pointers(&pp);
    for (int q = 0; q < np; q++) {
        int id = (int)pp[q][0], now = 0;
        if (lv) { double wx, wy; toW(pp[q][1], pp[q][2], &wx, &wy); now = inObj(o, wx, wy); }
        int hi = -1; for (int z = 0; z < st->nheld; z++) if (st->held[z].id == id) hi = z;
        if (hi >= 0 && st->held[hi].on && !now && st->nrel < 64) st->rel[st->nrel++] = perf_now();
        if (hi < 0 && st->nheld < 16) { hi = st->nheld++; st->held[hi].id = id; }
        if (hi >= 0) st->held[hi].on = now;
    }
    for (int z = 0; z < st->nheld; z++) { int keep = 0; for (int q = 0; q < np; q++) if ((int)pp[q][0] == st->held[z].id) keep = 1; if (!keep) { st->held[z--] = st->held[--st->nheld]; } }
}
static Obj *selfObj(Env *env, Node *n) {
    const char *s = env_self(env);
    if (!s) RT(n, "id 없는 obj.속성 은 오브젝트에 귀속되어 실행될 때만 쓸 수 있습니다 — 아직 귀속되지 않았습니다 (dis.BelongObj(\"id\"); 줄을 먼저 실행하세요)");
    return objOf(s, n);
}
static Obj *objT(Node *tg, Env *env) { return tg->id ? objOf(tg->id, tg) : selfObj(env, tg); }
static const char *textOf(Obj *o, Node *n) { if (o->kind != OK_TEXT) RT(n, "'%s' 은(는) 글자 오브젝트가 아니라 Text 가 없습니다 (dis.setText 로 만든 오브젝트만)", o->id); return o->text; }
static Value matv(const double *d) { Value m = v_mat(1, 2); m.u.m->d[0] = d[0]; m.u.m->d[1] = d[1]; return m; }
static double *propMat(Obj *o, int key) { return key == K_POS ? o->pos : key == K_SCALE ? o->scale : o->kind == OK_M3D && o->m3 ? o->m3->bvel : o->vel; }   /* 3D 모델의 속도 = jook 몸의 속도 (x · y) */
double *gfx_objmat(Node *e, Env *env, int *r, int *c) {
    Obj *o = objT(e, env); if (o->kind == OK_TEXT) fitText(o);
    *r = 1; *c = 2;
    if (e->key != K_POS && e->key != K_SCALE && e->key != K_VEL) RT(e, "[행, 열] 은 행렬에만 쓸 수 있습니다");
    return propMat(o, e->key);
}
void gfx_eassign_obj(Node *target, Env *env, int k, double v, double old) {
    Obj *o = objT(target, env);
    if (target->key == K_VEL) physKick(o);
    else { if (target->key == K_POS) shiftKids(o->id, k == 0 ? v - old : 0, k == 1 ? v - old : 0, NULL); redraw(); }
}
Value gfx_value(Node *e, Env *env) {
    switch (e->k) {
    case N_OBJPROP: {
        Obj *o = objT(e, env); if (o->kind == OK_TEXT) fitText(o);
        switch (e->key) {
        case K_ISTRIG: if (o->kind == OK_M3D && o->m3 && o->m3->btrig) return v_num(o->m3->bisTrig); return v_num(trigOf(o, e)->isTrig);
        case K_TRIGID: if (o->kind == OK_M3D && o->m3 && o->m3->btrig) return v_str(o->m3->btrigId ? o->m3->btrigId : ""); return v_str(trigOf(o, e)->trigId ? o->trigId : "");
        case K_ZVEL: return v_num(o->m3 && o->kind == OK_M3D ? o->m3->bvel[2] : 0);
        case K_ANGLE: return v_num(o->angle);   /* 2D 각도 (도 · 반시계 +) */
        case K_ROTX: case K_ROTY: case K_ROTZ: { if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e); return v_num(o->m3 && o->kind == OK_M3D ? o->m3->rot[e->key - K_ROTX] : 0); }   /* jook.obj.id.angle.X · Y · Z (3D 모델 회전 · 도 · 처음 0) */
        case K_WPC: { if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e); Soft *sf = o->soft; int k = !sf ? 0 : sf->comp ? sf->ncomp : 1; if (sf && sf->comp && sf->cgone) for (int c = 0; c < sf->ncomp; c++) k -= sf->cgone[c]; return v_num(k); }   /* wak.obj.id.pieces — 남은 조각 수 (사라진 조각은 빼고 · 말랑하지 않으면 0 · 하나면 1) */
        case K_WDF: { if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e); return v_num(o->soft && o->soft->deform); }   /* wak.obj.id.deformable */
        case K_WSQ: case K_WSB: { if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e); return v_num(!o->soft ? 0 : e->key == K_WSQ ? o->soft->squash : o->soft->sb != NULL || o->soft->want); }   /* wak.obj.id.squashable · softBody */
        case K_ANIFR: return v_num(o->an ? o->an->k + 1 : -1);
        case K_ISCOL: if (o->kind == OK_M3D && o->m3) return v_num(o->m3->body && o->m3->bcolN == boxN ? 1 : 0); return v_num(o->hasCol && o->colN == physN ? 1 : 0);
        case K_COLID: if (o->kind == OK_M3D && o->m3) return v_str(o->m3->body && o->m3->bcolWith ? o->m3->bcolWith : ""); return v_str(o->hasCol && o->colWith ? o->colWith : "");
        case K_COLOID: case K_COLPX: case K_COLPY: case K_COLPZ: {   /* collidedObjId · collidedPointX/Y/Z (.번호 · 없으면 가운데에 가장 가까운 것) */
            if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, e);
            Hits *H = o->hits; int k = H && H->n == (o->kind == OK_M3D ? (long)boxN : physN) ? H->k : 0, w = e->hitK ? e->hitK : 1, ord[HITS_N];
            if (w > k) return e->key == K_COLOID ? v_str("") : v_num(0);
            for (int i = 0; i < k; i++) { int j = i; double d = hitD2(H->h[i].p); while (j > 0 && hitD2(H->h[ord[j - 1]].p) > d) { ord[j] = ord[j - 1]; j--; } ord[j] = i; }
            int i = ord[w - 1];
            return e->key == K_COLOID ? v_str(H->h[i].id) : v_num(H->h[i].p[e->key - K_COLPX]);
        }
        case K_COLOR: return v_str(o->color);
        case K_TEXT: return v_str(textOf(o, e));
        case K_ZPOS: return v_num(o->m3 && o->kind == OK_M3D ? o->m3->z : 0);
        case K_ZSCALE: return v_num(o->m3 && o->kind == OK_M3D ? o->m3->sz : 0);
        default: return matv(propMat(o, e->key));
        }
    }
    case N_OBJKEEP: {
        Obj *o = C.curObj ? C.curObj : env_self(env) ? selfObj(env, e) : NULL;
        if (!o) {
            Module *m = task_by_path(e->file);
            if (m && m->bound) RT(e, "obj.%s 처럼 id 없이 쓰려면 이 실행이 오브젝트에 귀속되어 있어야 합니다 — 아직 귀속되지 않았습니다 (dis.BelongObj(\"id\"); 줄을 먼저 실행하세요)", e->name);
            RT(e, "obj.%s 은(는) 이미 있는 오브젝트를 바꿀 때만 쓸 수 있습니다", e->name);
        }
        if (o->kind == OK_TEXT) fitText(o);
        return v_num(propMat(o, e->keepK)[e->keepI]);
    }
    case N_CANOBJ: {
        Obj *o = e->id ? objOf(e->id, e) : selfObj(env, e);
        if (e->btn == 't') {   /* (0.9.6b) jook.obj.id.isTouched — 마우스가 올라가 있거나 손가락이 닿아 있음 (가장 앞의 면 · 묶음이면 그 부분 아무것이나) */
            if (!rd_is_open() || !live(o)) return v_num(0);
            double (*pp)[3]; int np = in_pointers(&pp), hit = 0;
            for (int q = -1; q < np && !hit; q++) {
                double sx, sy, wx, wy;
                if (q < 0) { if (!in_mouse_in()) continue; in_mouse(&sx, &sy); } else { sx = pp[q][1]; sy = pp[q][2]; }
                toW(sx, sy, &wx, &wy); hit = touchHit(o, wx, wy);
            }
            return v_num(hit);
        }
        if (e->btn) {
            if (!o->btn) RT(e, "'%s' 은(는) 버튼이 아닙니다 (먼저 can.setasButton(\"%s\");)", o->id, o->id);
            if (!rd_is_open() || !live(o)) return v_num(0);
            if (o->kind == OK_TEXT) fitText(o);
            double now = perf_now();
            if (e->btn == 'p') {
                btnTrack(o); for (int q = 0; q < o->bst->nheld; q++) if (o->bst->held[q].on) return v_num(1);
                Click *ck; int nc = in_clicks(&ck);
                for (int q = 0; q < nc; q++) if (RT_FRAME <= ck[q].f + 1 && (ck[q].df < 0 || ck[q].f - ck[q].df <= 1)) { double wx, wy; toW(ck[q].dx, ck[q].dy, &wx, &wy); if (inObj(o, wx, wy)) return v_num(1); }
                return v_num(0);
            }
            if (e->btn == 'r') {
                btnTrack(o); BtnSt *b = o->bst;
                while (b->nrel && now - b->rel[0] > 500) { memmove(b->rel, b->rel + 1, sizeof(double) * --b->nrel); }
                if (b->nrel) { memmove(b->rel, b->rel + 1, sizeof(double) * --b->nrel); return v_num(1); }
                return v_num(0);
            }
            Click *ck; int nc = in_clicks(&ck);
            for (int q = 0; q < nc; q++) {
                if (ck[q].t <= o->btnSeen || now - ck[q].t > 500) continue;
                double dx, dy, ux, uy; toW(ck[q].dx, ck[q].dy, &dx, &dy); toW(ck[q].ux, ck[q].uy, &ux, &uy);
                if (inObj(o, dx, dy) && inObj(o, ux, uy)) { o->btnSeen = ck[q].t; return v_num(1); }
            }
            return v_num(0);
        }
        if (!in_mouse_in() || !live(o)) return v_num(0);
        if (o->kind == OK_TEXT) fitText(o);
        double mx, my, wx, wy; in_mouse(&mx, &my); toW(mx, my, &wx, &wy);
        return v_num(inObj(o, wx, wy));
    }
    case N_MEMBER:
        if (e->target == M_CAN) {
            if (!strcmp(e->name, "SceneName")) { if (!sceneOn) return v_str(""); return v_str(curScene < nSceneNames && sceneNames[curScene] ? sceneNames[curScene] : ""); }
            if (!strcmp(e->name, "ScreenClicked")) return v_num(in_clicked());
            if (!strcmp(e->name, "Wheel")) return v_num(in_wheel());
            if (!strcmp(e->name, "TouchCount")) return v_num(in_touch(-1, NULL, NULL));
            if (!strncmp(e->name, "Touch", 5)) {   /* Touch1X · Touch1Y · Touch2X · Touch2Y — 닿은 차례로 첫째 · 둘째 손가락 (없으면 0) */
                double tx, ty, wx, wy; if (!in_touch(e->name[5] - '1', &tx, &ty)) return v_num(0);
                toW(tx, ty, &wx, &wy); return v_num(e->name[6] == 'X' ? wx : wy);
            }
            double mx, my, wx, wy; in_mouse(&mx, &my); toW(mx, my, &wx, &wy);
            return v_num(!strcmp(e->name, "MouseX") ? wx : wy);
        }
        if (e->target == M_DIS) {
            if (!disOn) return v_num(0);
            double w, h; rd_size(&w, &h);
            if (!strcmp(e->name, "idWidthmode")) return v_num(w >= h ? 1 : 0);
            return v_num(!strcmp(e->name, "displayX") ? w : h);
        }
    }
    return v_num(0);
}
int gfx_oassign(Node *s, Env *env) {
    Node *tg = s->a;
    if (tg->k == N_OBJVAR) { Slot *sl = gfx_ovslot(tg, env); Value v = co_move(ev(s->expr, env), sl->ty); sl = gfx_ovslot(tg, env); v_free(&sl->v); sl->v = v; return S_OK; }
    Obj *o = objT(tg, env); Value v = ev(s->expr, env);
    if (tg->key == K_ZPOS || tg->key == K_ZSCALE) {
        if (o->kind != OK_M3D) RT(s, "'%s' 은(는) 3D 모델이 아니라 %s 이(가) 없습니다 (oje.setCube 등으로 만든 것만)", o->id, tg->key == K_ZPOS ? "Zpos" : "Zscale");
        double d = v.k == V_NUM ? v.u.n : 0; v_free(&v); if (tg->key == K_ZPOS) o->m3->z = d; else o->m3->sz = d; redraw(); return S_OK;
    }
    if (tg->key >= K_ROTX && tg->key <= K_ROTZ) {   /* jook.obj.id.angle.X = 각도; — 그 축의 회전을 바꿈 (도) */
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, s);
        if (o->kind != OK_M3D) RT(s, "'%s' 은(는) 3D 모델이 아니라 angle.X · Y · Z 가 없습니다 (oje.setCube 등으로 만든 것만)", o->id);
        double d = v.k == V_NUM ? v.u.n : 0; v_free(&v); if (!isfinite(d)) RT(s, "각도가 수가 아닙니다"); o->m3->rot[tg->key - K_ROTX] = d; redraw(); return S_OK;
    }
    if (tg->key == K_WPC) { v_free(&v); RT(s, "pieces 는 읽기 전용입니다"); }
    if (tg->key == K_WDF) { int on = v.k == V_NUM && v.u.n != 0; v_free(&v); wakDeform(o, on, s); return S_OK; }   /* wak.obj.id.deformable = bit; */
    if (tg->key == K_WSQ || tg->key == K_WSB) { int on = v.k == V_NUM && v.u.n != 0; v_free(&v); wakSet(o, on, tg->key == K_WSQ, s); return S_OK; }   /* wak.obj.id.squashable = bit; · softBody = bit; */
    if (tg->key == K_ZVEL) { if (o->kind != OK_M3D) RT(s, "'%s' 은(는) 3D 모델이 아니라 Zvel 이 없습니다", o->id); o->m3->bvel[2] = v.k == V_NUM ? v.u.n : 0; v_free(&v); return S_OK; }
    if (tg->key == K_ISTRIG && o->kind == OK_M3D && o->m3 && o->m3->btrig) { o->m3->bisTrig = v.u.n != 0; if (!o->m3->bisTrig) o->m3->btrigId = ""; v_free(&v); return S_OK; }
    if (tg->key == K_ISTRIG) { trigOf(o, s); o->isTrig = v.u.n != 0 ? 1 : 0; if (!o->isTrig) o->trigId = ""; return S_OK; }
    if (tg->key == K_COLOR) { char cl[8]; parseColor(v, s->expr, cl); v_free(&v); if (!strcmp(cl, o->color)) return S_OK; strcpy(o->color, cl); }
    else if (tg->key == K_TEXT) { textOf(o, s); char *t = v.k == V_STR ? v.u.s : fmt_any(v); if (!strcmp(o->text, t)) { if (t != v.u.s) free(t); v_free(&v); return S_OK; } free(o->text); o->text = jb_strdup(t); if (t != v.u.s) free(t); v_free(&v); }
    else if (tg->key == K_VEL && o->kind == OK_M3D && o->m3) { o->m3->bvel[0] = v.u.m->d[0]; o->m3->bvel[1] = v.u.m->d[1]; v_free(&v); return S_OK; }
    else if (tg->key == K_VEL) { o->vel[0] = v.u.m->d[0]; o->vel[1] = v.u.m->d[1]; v_free(&v); physKick(o); return S_OK; }
    else { double m[2] = {v.u.m->d[0], v.u.m->d[1]}; v_free(&v); if (tg->key == K_POS) setPos(o, m); else setScale(o, m); return S_OK; }
    redraw(); return S_OK;
}

/* ---------- 타일맵 (.tl) ---------- */
typedef struct { int w, h; double ts; int ntex; char **texData; int *texCol, *texClimb; char **texName; int nl; int *lvis; int **ltiles; int hasZero, zero[2]; Img **layerImg; unsigned char **texPx; int *texW, *texH; } TL;
static HM tlCache, tlPlaced;   /* 경로 → TL · 타일맵 id → IdSet */
extern TL *tl_parse(const char *path, const char *text, char *err, size_t en);
extern Img *rd_tilemap_layer(TL *t, int li, const char *key);
static void tlSolid(TL *t, int **outR, int *nout) {
    int w = t->w, h = t->h; unsigned char *solid = jb_calloc(w * h), *climb = jb_calloc(w * h);
    for (int l = 0; l < t->nl; l++) { if (!t->lvis[l]) continue; for (int i = 0; i < w * h; i++) { int v = t->ltiles[l][i]; if (v < 0) continue; if (t->texClimb[v]) climb[i] = 1; else if (t->texCol[v]) solid[i] = 1; } }
    for (int i = 0; i < w * h; i++) if (climb[i]) solid[i] = 0;
    /* 줄마다 이어진 칸 → 아래로 같은 칸이 이어지면 합침 */
    typedef struct { int x, len, y, rows; int open; } R;
    R *open = NULL; int nopen = 0; int *out = NULL; int no = 0;
    for (int y = 0; y <= h; y++) {
        int *runs = NULL; int nr = 0;
        if (y < h) for (int x = 0; x < w;) { if (!solid[y * w + x]) { x++; continue; } int e = x; while (e < w && solid[y * w + e]) e++; runs = jb_realloc(runs, sizeof(int) * 2 * (nr + 1)); runs[nr * 2] = x; runs[nr * 2 + 1] = e - x; nr++; x = e; }
        for (int i = 0; i < nopen; i++) {
            if (!open[i].open) continue;
            int has = 0; for (int q = 0; q < nr; q++) if (runs[q * 2] == open[i].x && runs[q * 2 + 1] == open[i].len) has = 1;
            if (!has) { out = jb_realloc(out, sizeof(int) * 4 * (no + 1)); out[no * 4] = open[i].x; out[no * 4 + 1] = open[i].y; out[no * 4 + 2] = open[i].len; out[no * 4 + 3] = open[i].rows; no++; open[i].open = 0; }
        }
        for (int q = 0; q < nr; q++) {
            int f = -1; for (int i = 0; i < nopen; i++) if (open[i].open && open[i].x == runs[q * 2] && open[i].len == runs[q * 2 + 1]) f = i;
            if (f >= 0) open[f].rows++;
            else { open = jb_realloc(open, sizeof(R) * (nopen + 1)); open[nopen].x = runs[q * 2]; open[nopen].len = runs[q * 2 + 1]; open[nopen].y = y; open[nopen].rows = 1; open[nopen].open = 1; nopen++; }
        }
        free(runs);
    }
    free(open); free(solid); free(climb);
    *outR = out; *nout = no;
}
static int tilemapPlace(const char *id, const char *path, double x, double y, Node *n) {
    TL *t = hm_get(&tlCache, path);
    if (!t) { char err[512]; t = tl_parse(path, proj_text(path), err, sizeof err); if (!t) RT(n, "%s", err); hm_put(&tlCache, path, t); }
    double W = t->w * t->ts, H = t->h * t->ts;
    double cx = t->hasZero ? x - ((t->zero[0] + 0.5) * t->ts - W / 2) : x, cy = t->hasZero ? y - (H / 2 - (t->zero[1] + 0.5) * t->ts) : y;
    const char *iid = jb_in(id);
    IdSet *old = setOf(&tlPlaced, iid, 0);
    if (old) for (int i = 0; i < old->n; i++) { if (obj_has(old->v[i])) { obj_delete(old->v[i]); unlinkAll(old->v[i]); } }
    IdSet *made = jb_calloc(sizeof(IdSet)); int nLayer = 0, nCol = 0;
    for (int li = 0; li < t->nl; li++) {
        if (!t->lvis[li]) continue;
        Obj *o = obj_new(jb_in(jb_fmt("%s.layer%d", id, li)), OK_RECT);
        o->pos[0] = cx; o->pos[1] = cy; o->scale[0] = W; o->scale[1] = H; strcpy(o->color, "#ffffff"); o->alpha = 0; o->layer = -1000 + li; o->hasLayer = 1;
        obj_set(o); born(o, n); is_add(made, o->id); nLayer++;
    }
    int *rs, nr; tlSolid(t, &rs, &nr);
    for (int i = 0; i < nr; i++) {
        int rx = rs[i * 4], ry = rs[i * 4 + 1], cw = rs[i * 4 + 2], ch = rs[i * 4 + 3];
        Obj *o = obj_new(jb_in(jb_fmt("%s.col%d", id, made->n)), OK_NONE);
        o->scale[0] = o->colSize[0] = cw * t->ts; o->scale[1] = o->colSize[1] = ch * t->ts;
        o->pos[0] = cx - W / 2 + (rx + cw / 2.0) * t->ts; o->pos[1] = cy + H / 2 - (ry + ch / 2.0) * t->ts;
        o->hasCol = 1;
        obj_set(o); born(o, n); is_add(made, o->id); colOn = 1; nCol++;
    }
    free(rs);
    hm_put(&tlPlaced, iid, made); layerOn = 1;
    rt_sys("🗺 타일맵 '%s' (%d × %d 칸 · 타일 %g) — 레이어 %d장 · 콜라이더 %d개", id, t->w, t->h, t->ts, nLayer, nCol);
    if (colOn) physStart(); redraw();
    /* 레이어 이미지 (한 장씩 미리 그림) */
    for (int li = 0; li < t->nl; li++) {
        if (!t->lvis[li]) continue;
        Obj *o = obj_get(jb_in(jb_fmt("%s.layer%d", id, li))); if (!o) continue;
        char *key = jb_fmt("tilemap:%s#%d", path, li);
        Img *im = rd_tilemap_layer(t, li, key);
        if (im) { o->hasTex = 1; o->tex.ref = im; o->tex.path = jb_in(key); o->tex.tid = NULL; o->tex.x1 = 0; o->tex.y1 = 0; o->tex.x2 = round(W) < 1 ? 1 : round(W); o->tex.y2 = round(H) < 1 ? 1 : round(H); o->alpha = 255; }
        free(key);
    }
    redraw();
    return S_OK;
}

/* ---------- 스피커 ---------- */
typedef struct SpkE { const char *id, *oid; Spk *k; const char *obj; } SpkE;
static HM spks; static SpkE **spkList; static int nSpk;
static void spatial(void) {
    double cx = 0, cy = 0, cz = 1; int k = camNow(&cx, &cy, &cz); if (!k) { cx = cy = 0; cz = 1; }
    double w, h; rd_size(&w, &h); if (!w) w = 800;
    double hw = fmax(1, w / 2 / cz);
    for (int i = 0; i < nSpk; i++) {
        SpkE *s = spkList[i]; double g = 1, pn = 0;
        Obj *so = obj_get(s->oid);
        if (!so || !live(so) || (s->obj && !obj_has(s->obj))) g = 0;
        else if (s->obj && (*skf(SCN) & 8)) {   /* obJector: 3D — 듣는 곳 = 3D 카메라 · 거리 (단위 4 마다 반) · 좌우 = 카메라 오른쪽 방향 */
            Obj *t = obj_get(s->obj); if (t && t->kind == OK_F3D && t->m3) t = obj_get(t->m3->owner);
            double z = t && t->kind == OK_M3D && t->m3 ? t->m3->z : 0, px = t ? t->pos[0] : so->pos[0], py = t ? t->pos[1] : so->pos[1];
            double d[3] = {px - CAM3.eye[0], py - CAM3.eye[1], z - CAM3.eye[2]}, f[3] = {CAM3.at[0] - CAM3.eye[0], CAM3.at[1] - CAM3.eye[1], CAM3.at[2] - CAM3.eye[2]};
            double r[3] = {-f[2], 0, f[0]}, rl = hypot(r[0], r[2]), dl = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            double D = dl / 4; g = 1 / (1 + D * D); pn = rl > 1e-9 && dl > 1e-9 ? fmax(-1, fmin(1, (d[0] * r[0] + d[2] * r[2]) / rl / dl)) : 0;
        }
        else if (s->obj) { double dx = so->pos[0] - cx, dy = so->pos[1] - cy, d = hypot(dx, dy) / hw; g = 1 / (1 + d * d); pn = fmax(-1, fmin(1, dx / hw)); }
        au_spatial(s->k, g, pn);
    }
}
static SpkE *spkOf(const char *id, Node *n) { SpkE *s = hm_get(&spks, jb_in(id)); if (!s) RT(n, "스피커 '%s' 이(가) 없습니다 (sou.setSpeaker(\"%s\"); 로 먼저 만드세요)", id, id); return s; }
static const char *sndPath(const char *fid, Node *n) {
    const char *path = hm_get(&imgAlias, jb_in(fid));
    if (!path || !jb_is_aud(path)) RT(n, "'%s' 은(는) 소리 이름이 아닙니다 (mag.importFile(\"소리.wav\") save as (\"%s\"); 로 먼저 이름을 붙이세요)", fid, fid);
    return path;
}

/* ---------- id 인자 ("<태그>" · "" = 자기 자신) ---------- */
static int tagArg(const char *name) {   /* TAG_ARG — id 가 몇 번째 값인지 (-1 = 없음) */
    static const struct { const char *n; int k; } T_[] = {{"setTextNudge",0},{"setObjNudge",0},{"setObject",1},{"setText",2},{"setObjScale",0},{"setObjPos",0},{"moveObj",0},{"moveEase",0},{"nudgeObj",0},{"removeObj",0},{"escParent",0},{"splitParent",0},
        {"setObjLayer",0},{"ascendObjLayer",0},{"tagObj",0},{"getVar",0},{"setObjCyl",1},{"setObjAlpha",0},{"setObjColor",0},{"setObjOverlay",0},{"setGlow",0},{"rotateObj",0},{"setObjTexture",0},{"wearTexture",0},{"rotateTexture",0},{"setModelPos",0},{"moveModel",0},{"rotateModel",0},{"setRotation",0},{"setModelScale",0},{"applyAnime",0},{"runAnime",0},{"breakAnime",0},
        {"setTxtContent",0},{"disableObj",0},{"enableObj",0},{"setObjRenderable",0},{"setObjRenderableOut",0},{"setExistableScene",1},{"setasButton",0},{"setUi",0},{"bindInput",0},{"setLink",0},{"setVelocity",0},{"setVelocityX",0},{"setVelocityY",0},{"setAnchor",0},{"setCollider",2},{"setColider",2},{"setTrigger",2},{"setObjMaterialAs",0},{"setCenter",0},{"setMassCenter",0},{"setMass",0},{"push",0},{"setSpin",0},{NULL,0}};
    for (int i = 0; T_[i].n; i++) if (!strcmp(T_[i].n, name)) return T_[i].k;
    return -1;
}
static const char *rid(const char *v) { return !*v && C.selfNow ? C.selfNow : jb_in(v); }
static const char *idArg(Node *c, int k, Env *env) {
    if (C.idOvNode == c->args.v[k]) return C.idOv;
    char *s = evs(c->args.v[k], env); const char *r = rid(s); free(s); return r;
}
static int isTagId(const char *v) { size_t L = strlen(v); return L > 2 && v[0] == '<' && v[L - 1] == '>'; }
static int gfxCallInner(Node *c, Env *env);
static int forTag(Node *c, Env *env, int k, const char *v) {
    if (!objOn) RT(c, "%s", NOOBJ);
    if (!strcmp(c->name, "getVar")) RT(c, "getVar 는 오브젝트 하나만 읽습니다 — 태그 %s 는 쓸 수 없습니다", v);
    const char *tag = jb_intern(v + 1, strlen(v) - 2);
    Obj **list = jb_alloc(sizeof(Obj*) * (NORD + 1)); int n = 0;
    FOR_OBJ(o) for (int q = 0; q < o->ntags; q++) if (o->tags[q] == tag) { list[n++] = o; break; }
    Node *pn = C.idOvNode; const char *pv = C.idOv; int r = S_OK;
    for (int i = 0; i < n; i++) {
        if (obj_get(list[i]->id) != list[i]) continue;
        C.idOvNode = c->args.v[k]; C.idOv = list[i]->id;
        r = gfxCallInner(c, env);
        C.idOvNode = pn; C.idOv = pv;
        if (r != S_OK) break;
    }
    free(list);
    return r;
}
static void needObj(Node *c) { if (!objOn) RT(c, "%s", NOOBJ); }
static void mat12(Node *a, Env *env, double *out) {
    Value v = ev(a, env);
    if (a->chk == TY_MATRIX && (v.k != V_MAT || v.u.m->r != 1 || v.u.m->c != 2)) { char *k = kind_txt(v); RT(a, "matrix[1, 2] 행렬이 필요합니다 (항목: %s)", k); }
    if (v.k != V_MAT) RT(a, "matrix[1, 2] 행렬이 필요합니다");
    out[0] = v.u.m->d[0]; out[1] = v.u.m->d[1]; v_free(&v);
}
static double numArg(Node *a, Env *env) { Value v = ev(a, env); if (a->chk && v.k != V_NUM) { char *k = kind_txt(v); RT(a, "리스트 항목이 숫자가 아닙니다 (값: %s)", k); } double r = v.k == V_NUM ? v.u.n : NAN; if (a->chk == TY_INT) r = trunc(r); v_free(&v); return r; }
static char *strArg(Node *a, Env *env) { return evs(a, env); }
static double tweenMs(Node *c, Env *env) { if (!c->forExpr) return 0; double ms = numArg(c->forExpr, env); if (ms < 0) { char *s = fmt_any(v_num(ms)); RT(c->forExpr, "바뀌는 시간은 0 이상이어야 합니다 (받은 값: %s)", s); } return ms; }
static int easeTypeAt(Node *c, Env *env, int k) {   /* moveEase · oje.rotateObj 의 이징 종류 0 ~ 6 → 0 (이징 없음 · 고른 빠르기) · jb_ease 11 ~ 16 */
    double e = numArg(c->args.v[k], env);
    if (!(e >= 0 && e <= 6 && e == (int)e)) { char *s = fmt_any(v_num(e)); RT(c->args.v[k], "%s 의 이징 종류는 0 ~ 6 입니다 (0 = 이징 없음 · 받은 값: %s)", c->name, s); }
    return e == 0 ? 0 : 10 + (int)e;
}
static int easeTypeArg(Node *c, Env *env) { return easeTypeAt(c, env, 2); }
static double easeMs(Node *c, Env *env) {
    double ms = c->forExpr ? numArg(c->forExpr, env) : 1000;
    if (ms < 0) { char *s = fmt_any(v_num(ms)); RT(c->forExpr, "이동 시간은 0 이상이어야 합니다 (받은 값: %s)", s); }
    return ms;
}
static int easeOf(Node *c, Env *env) {
    if (!c->easeExpr) return 0;
    char *v = strArg(c->easeExpr, env); int id = jb_ease_id(v);
    if (id < 0) RT(c->easeExpr, "ease 이름은 \"linear\" · \"sin\" · \"sinleft\" · \"sinright\" 중 하나입니다 (받은 값: \"%s\")", v);
    free(v); return id;
}
static void setLink(Node *c, Env *env) {
    Obj *a = objOf(idArg(c, 0, env), c); char *bid = strArg(c->args.v[1], env);
    if (!*bid) { unlinkAll(a->id); free(bid); return; }
    Obj *b = objOf(bid, c->args.v[1]); free(bid);
    if (a == b) RT(c, "오브젝트를 자기 자신과 묶을 수는 없습니다 ('%s')", a->id);
    is_add(setOf(&links, a->id, 1), b->id); is_add(setOf(&links, b->id, 1), a->id);
}
static int waitFrames(double n0, Env *env, Node *c) {
    int n = i32(n0); if (n <= 0) return S_OK;
    rt_need_async(c);
    while (n > 0) {
        rt_wait_frame();
        if (env->tk && tk_dead(env->tk)) return S_DEAD;
        if (rt_frozen_env(env->tk, env)) continue;
        n--;
    }
    C.sliceT = rt_mono();
    return S_OK;
}
static int popClosed(void *p) { return ((Pop *)p)->closed; }

int gfx_call(Node *c, Env *env) {
    C.selfNow = env_self(env);
    if (c->target == M_DIS || c->target == M_COL || c->target == M_MAG || c->target == M_CAN) {
        int k = tagArg(c->name);
        if (k >= 0 && k < c->args.n && C.idOvNode != c->args.v[k]) {
            char *v = evs(c->args.v[k], env);
            if (isTagId(v)) { int r = forTag(c, env, k, v); free(v); return r; }
            Node *pn = C.idOvNode; const char *pv = C.idOv;
            C.idOvNode = c->args.v[k]; C.idOv = rid(v); free(v);
            int r = gfxCallInner(c, env);
            C.idOvNode = pn; C.idOv = pv;
            return r;
        }
    }
    return gfxCallInner(c, env);
}
#define IS(nm) (!strcmp(n, nm))

/* ---------- obJector (3D · 0.9.2) — DisPlayer 의 형제 (같이 못 씀) · 오브젝트 표는 같이 씀 (태그 · 귀속 코드 · cloneObj · removeObj · obj.id.…)
 *   모델 = OK_M3D (위치 = pos[0..1] + m3->z · 크기 = scale[0..1] + m3->sz · 돌림 m3->rot (도 · Z → X → Y 차례)) · 면 = OK_F3D 오브젝트 "id_k" (색 · 투명도 · 텍스쳐)
 *   그리기는 render.c 의 render3d (투영 · 뒷면 감추기 · 깊이 정렬 · 빛) · 2D 는 UI 로만 (born) */
Cam3 CAM3 = {{0, 2, 6}, {0, 0, 0}, 50, {-0.4, 1, 0.6}, 0.35, 1, 0, 30, 20, 6.5, 1};
int gfx_oje(void) { return (*skf(SCN) & 8) != 0; }   /* 지금 장면이 3D (obJector) 장면인지 */
int OJE_RMODE = 0; double OJE_RDIST = 100; double OJE_EXR = 0; int OJE_AA = 0;   /* 그리기 범위 (oje.setRenderMode · setRenderDistance) · setExRender = 흐리게 시작하는 거리 (0 = 끔) */
Obj *gfx_obj(const char *id) { return obj_get(id); }
static void mat13(Node *a, Env *env, double *out) {
    Value v = ev(a, env);
    if (v.k != V_MAT || v.u.m->r != 1 || v.u.m->c != 3) { char *k = kind_txt(v); RT(a, "matrix[1, 3] 행렬 ([x, y, z]) 이 필요합니다 (받은 값: %s)", k); }
    out[0] = v.u.m->d[0]; out[1] = v.u.m->d[1]; out[2] = v.u.m->d[2]; v_free(&v);
}
/* (0.9.8) 숫자 몇 개 — 숫자 하나 · [a, b, …] 행렬 · 리스트 (setShape 의 값) */
static int numsArg(Node *a, Env *env, double *out, int max) {
    Value v = ev(a, env); int n = 0;
    if (v.k == V_NUM) out[n++] = v.u.n;
    else if (v.k == V_MAT) { for (int i = 0; i < v.u.m->r * v.u.m->c && n < max; i++) out[n++] = v.u.m->d[i]; }
    else if (v.k == V_LIST) { for (int i = 0; i < v.u.l->n && n < max; i++) { if (v.u.l->items[i].k != V_NUM) { v_free(&v); RT(a, "값 리스트의 %d 번째가 숫자가 아닙니다", i + 1); } out[n++] = v.u.l->items[i].u.n; } }
    else { char *k = kind_txt(v); RT(a, "값은 숫자 · [숫자, …] 입니다 (받은 값: %s)", k); }
    v_free(&v); return n;
}
/* (0.9.8) compound [[a, b, …], …] — 줄마다 k 개 (malloc · 줄 수 *n) */
static double *rowsArg(Node *a, Env *env, int k, int *n, const char *what) {
    Value v = ev(a, env);
    if (v.k == V_MAT && v.u.m->c == k) { double *o = malloc(sizeof(double) * k * (v.u.m->r ? v.u.m->r : 1)); memcpy(o, v.u.m->d, sizeof(double) * k * v.u.m->r); *n = v.u.m->r; v_free(&v); return o; }
    if (v.k != V_LIST) { char *t = kind_txt(v); RT(a, "%s 의 compound ([[…], …]) 입니다 (받은 값: %s)", what, t); }
    double *o = malloc(sizeof(double) * k * (v.u.l->n ? v.u.l->n : 1)); *n = v.u.l->n;
    for (int i = 0; i < v.u.l->n; i++) {
        Value *x = &v.u.l->items[i];
        if (x->k == V_MAT && x->u.m->r * x->u.m->c == k) { memcpy(o + i * k, x->u.m->d, sizeof(double) * k); continue; }
        if (x->k == V_LIST && x->u.l->n == k) { int ok = 1; for (int q = 0; q < k; q++) { if (x->u.l->items[q].k != V_NUM) ok = 0; else o[i * k + q] = x->u.l->items[q].u.n; } if (ok) continue; }
        free(o); v_free(&v); RT(a, "%s 입니다 — %d 번째가 숫자 %d 개가 아닙니다", what, i + 1, k);
    }
    v_free(&v); return o;
}
static void camOrbitK(Cam3 *k) {
    double y = k->yaw * D2R, p = k->pitch * D2R;
    k->eye[0] = k->at[0] + k->dist * cos(p) * sin(y); k->eye[1] = k->at[1] + k->dist * sin(p); k->eye[2] = k->at[2] + k->dist * cos(p) * cos(y);
}
static void camFromEyeK(Cam3 *k) {
    double dx = k->eye[0] - k->at[0], dy = k->eye[1] - k->at[1], dz = k->eye[2] - k->at[2], d = sqrt(dx * dx + dy * dy + dz * dz);
    if (d < 1e-9) d = 1e-9;
    k->dist = d; k->pitch = asin(fmax(-1, fmin(1, dy / d))) / D2R; k->yaw = atan2(dx, dz) / D2R;
}
static void camOrbitApply(void) { camOrbitK(&CAM3); }
static void camFromEye(void) { camFromEyeK(&CAM3); }
/* 이동 · 돌림 트윈 (ms) */
typedef struct { const char *id; int prop, ease; double from[3], to[3], start, ms; } T3;   /* prop 0 = 위치 · 1 = 돌림 */
static T3 *T3S; static int nT3, capT3;
static int kBoneKids(Obj *o);
static void kBoneFollow(Obj *o, const double *p0, const double *r0, int depth);
static void m3Set(Obj *o, int prop, const double *v) {   /* 코드로 위치 · 돌림 (setObjPos · setRotation · rotateObj · 이징) — 뼈 자식 (kef.setBone) 이 관절 둘레로 따라옴 (0.9.8) */
    double p0[3] = {o->pos[0], o->pos[1], o->m3->z}, r0[3]; memcpy(r0, o->m3->rot, sizeof r0);
    if (prop == 0) { o->pos[0] = v[0]; o->pos[1] = v[1]; o->m3->z = v[2]; } else memcpy(o->m3->rot, v, sizeof(double) * 3);
    if (kBoneKids(o)) kBoneFollow(o, p0, r0, 0);
}
static void t3Add(Obj *o, int prop, const double *to, double ms) {
    for (int i = 0; i < nT3; i++) if (T3S[i].id == o->id && T3S[i].prop == prop) T3S[i--] = T3S[--nT3];
    if (ms <= 0) { m3Set(o, prop, to); redraw(); return; }
    if (nT3 == capT3) { capT3 = capT3 ? capT3 * 2 : 16; T3S = jb_realloc(T3S, sizeof(T3) * capT3); }
    T3 *t = &T3S[nT3++]; t->id = o->id; t->prop = prop; t->ease = 0; t->start = perf_now(); t->ms = ms; memcpy(t->to, to, sizeof t->to);
    if (prop == 0) { t->from[0] = o->pos[0]; t->from[1] = o->pos[1]; t->from[2] = o->m3->z; } else memcpy(t->from, o->m3->rot, sizeof t->from);
}
static void t3Step(void) {
    double now = perf_now();
    for (int i = 0; i < nT3; i++) {
        T3 *t = &T3S[i]; Obj *o = obj_get(t->id); if (!o || o->kind != OK_M3D) { T3S[i--] = T3S[--nT3]; continue; }
        double k = (now - t->start) / t->ms; if (k > 1) k = 1;
        if (t->ease && k < 1) k = jb_ease(t->ease, k);
        double v[3]; for (int q = 0; q < 3; q++) v[q] = t->from[q] + (t->to[q] - t->from[q]) * k;
        m3Set(o, t->prop, v); redraw();
        if (k >= 1) T3S[i--] = T3S[--nT3];
    }
}
/* 화면을 누른 채 끌면 카메라가 가운데 (보는 곳) 를 돎 — 블렌더식 턴테이블 · 물체가 마우스를 따라 돎 */
static void ojeDrag(void) {
    static int held; static double lx, ly;
    if (!CAM3.drag || !rd_is_open()) { held = 0; return; }
    if (!in_clicked()) { held = 0; return; }
    double mx, my; in_mouse(&mx, &my);
    if (held && (mx != lx || my != ly)) {
        CAM3.yaw -= (mx - lx) * 0.4; CAM3.pitch = fmax(-89, fmin(89, CAM3.pitch - (my - ly) * 0.4));
        CAM3.orbit = 1; camOrbitApply(); redraw();
    }
    held = 1; lx = mx; ly = my;
}
/* YunMint — obJector 의 3D 카메라 (SeongBin 과 같은 이름 + rotateCam · lookAt · setFov · orbit)
 *   followObj (0.9.8) = 눈은 그대로 · 매 프레임 그 오브젝트의 피벗 (또는 KefRame 포인트) 을 봄 — followOut · 다른 것을 보면 (lookAt · follow · rotateCam · orbit) 풀림
 *   메인 카메라 = CAM3 그 자체 (oje.setCamera · orbitCamera · orbitDrag 도 메인 카메라에) · 다른 카메라는 사본 · 빛 · 주변광 · 끌기는 카메라와 따로 (바꿔도 그대로) */
typedef struct { const char *name; Cam3 c; const char *follow, *look; double mf[3], mt[3], ms0, mms; int mv; double rf[3], rt[3], rs0, rms; int rv; } Yun;
static Yun *YUN; static int nYun, capYun, yunMain = -1, yunOn;
static Cam3 *ycam(int i) { return i == yunMain ? &CAM3 : &YUN[i].c; }
static void lookAngles(Cam3 *k, double *a) {   /* 보는 방향의 [위아래, 좌우, 기울임] (도) */
    double f[3] = {k->at[0] - k->eye[0], k->at[1] - k->eye[1], k->at[2] - k->eye[2]}, L = sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]); if (L < 1e-9) L = 1e-9;
    a[0] = asin(fmax(-1, fmin(1, f[1] / L))) / D2R; a[1] = atan2(f[0], f[2]) / D2R; a[2] = k->roll;
}
static void lookSet(Cam3 *k, const double *a) {
    double f[3] = {k->at[0] - k->eye[0], k->at[1] - k->eye[1], k->at[2] - k->eye[2]}, L = sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]); if (L < 1e-9) L = 1;
    double p = fmax(-89.9, fmin(89.9, a[0])) * D2R, y = a[1] * D2R;
    k->at[0] = k->eye[0] + L * cos(p) * sin(y); k->at[1] = k->eye[1] + L * sin(p); k->at[2] = k->eye[2] + L * cos(p) * cos(y); k->roll = a[2];
    camFromEyeK(k);
}
static void rotMat(const double *rot, double *R);
static int yunLookPt(const char *id, double *p) {   /* 오브젝트의 피벗 (jook.setCenter · ModelList 피벗) — 면이면 그 모델 · KefRame 포인트는 그 자리 */
    Obj *t = obj_get(id); if (t && t->kind == OK_F3D && t->m3) t = obj_get(t->m3->owner); if (!t || t->kind != OK_M3D || !t->m3) return 0;
    double R[9], l[3] = {t->m3->boff[0] + t->m3->bcom[0], t->m3->boff[1] + t->m3->bcom[1], t->m3->boff[2] + t->m3->bcom[2]}, w[3]; rotMat(t->m3->rot, R);
    for (int a = 0; a < 3; a++) w[a] = R[a * 3] * l[0] + R[a * 3 + 1] * l[1] + R[a * 3 + 2] * l[2];
    p[0] = t->pos[0] + w[0]; p[1] = t->pos[1] + w[1]; p[2] = t->m3->z + w[2]; return 1;
}
static int yunLook(Node *c, Env *env, int i, Node *a) {   /* followObj ("id") · followOut (a = NULL) */
    Yun *y = &YUN[i]; if (!a) { y->look = NULL; y->follow = NULL; return S_OK; }
    char *tid = strArg(a, env); Obj *g = objOf(tid, a); free(tid);
    if (g->kind != OK_M3D && g->kind != OK_F3D) RT(a, "followObj 는 3D 오브젝트 · 포인트만 봅니다 ('%s' 은(는) UI)", g->id);
    y->look = g->id; y->follow = NULL; y->rv = 0; (void)c;
    Cam3 *k = ycam(i); double at[3]; if (yunLookPt(g->id, at)) { memcpy(k->at, at, sizeof at); camFromEyeK(k); if (i == yunMain) redraw(); }
    return S_OK;
}
static void yunMoveTo(Cam3 *k, const double *e) { for (int q = 0; q < 3; q++) { k->at[q] += e[q] - k->eye[q]; k->eye[q] = e[q]; } }
static void yunStep(void) {
    if (!yunOn) return;
    double now = perf_now();
    for (int i = 0; i < nYun; i++) {
        Yun *y = &YUN[i]; Cam3 *k = ycam(i); int ch = 0;
        if (y->mv) { double t = (now - y->ms0) / y->mms; if (t > 1) t = 1; double e[3]; for (int q = 0; q < 3; q++) e[q] = y->mf[q] + (y->mt[q] - y->mf[q]) * t; yunMoveTo(k, e); camFromEyeK(k); ch = 1; if (t >= 1) y->mv = 0; }
        if (y->rv) { double t = (now - y->rs0) / y->rms; if (t > 1) t = 1; double a[3]; for (int q = 0; q < 3; q++) a[q] = y->rf[q] + (y->rt[q] - y->rf[q]) * t; lookSet(k, a); ch = 1; if (t >= 1) y->rv = 0; }
        if (y->follow) {   /* 따라가기: 보는 곳 = 그 모델 · 눈은 같은 만큼 움직임 */
            Obj *t = obj_get(y->follow); if (t && t->kind == OK_F3D && t->m3) t = obj_get(t->m3->owner);
            if (t && t->kind == OK_M3D && t->m3) {
                double at[3] = {t->pos[0], t->pos[1], t->m3->z};
                if (at[0] != k->at[0] || at[1] != k->at[1] || at[2] != k->at[2]) { for (int q = 0; q < 3; q++) { k->eye[q] += at[q] - k->at[q]; k->at[q] = at[q]; } ch = 1; }
            }
        }
        if (y->look) { double at[3]; if (yunLookPt(y->look, at) && (at[0] != k->at[0] || at[1] != k->at[1] || at[2] != k->at[2])) { double d = 0; for (int q = 0; q < 3; q++) d += (at[q] - k->eye[q]) * (at[q] - k->eye[q]); if (d > 1e-12) { memcpy(k->at, at, sizeof at); camFromEyeK(k); ch = 1; } } }
        if (ch && i == yunMain) redraw();
    }
}
/* (0.10.1) optix — 빛 (obJector 하위 · Use optix call opx;) · 옛 oje.setLight / setObjLight 는 그대로 (레거시) */
OpxSpark SPKS[SPARK_MAX]; int nSPKS;
char OGLOW_ID[OGLOW_MAX][64]; double OGLOW_S[OGLOW_MAX]; int nOGLOW;
OpxL OPX[OPX_MAX]; int nOPX; unsigned OPX_VER = 1; int OPX_RT, OPX_PX, OPX_SHADER = 1; double OPX_TR = 1;
static int opxCall(Node *c, Env *env, const char *n) {
    needObj(c);
    if (IS("setLight")) {   /* opx.setLight([x, y, z], 세기, "#색"[, 방향 [dx, dy, dz] 또는 "비출 모델 id", 원뿔 각 (도)]) */
        if (nOPX >= OPX_MAX) RT(c, "optix 빛은 %d 개까지입니다 (opx.clearLights() 로 비울 수 있음)", OPX_MAX);
        OpxL L; memset(&L, 0, sizeof L); mat13(c->args.v[0], env, L.p);
        L.s = numArg(c->args.v[1], env); if (!(L.s > 0 && L.s <= 1000)) RT(c->args.v[1], "빛의 세기는 0 보다 크고 1000 이하입니다 (1 = 횃불 · 받은 값: %g)", L.s);
        char cc[8]; colorArg(c->args.v[2], env, cc); hexRgb(cc, L.c); for (int q = 0; q < 3; q++) L.c[q] /= 255;
        if (c->args.n == 5) {
            Value v = ev(c->args.v[3], env);
            if (v.k == V_STR) { Obj *t = objOf(v.u.s, c->args.v[3]); (void)t; snprintf(L.aim, sizeof L.aim, "%s", v.u.s); }
            else if (v.k == V_MAT && v.u.m->r == 1 && v.u.m->c == 3) { memcpy(L.d, v.u.m->d, sizeof L.d); double l = sqrt(L.d[0] * L.d[0] + L.d[1] * L.d[1] + L.d[2] * L.d[2]); if (l < 1e-9) { v_free(&v); RT(c->args.v[3], "방향 [dx, dy, dz] 가 0 입니다"); } for (int q = 0; q < 3; q++) L.d[q] /= l; }
            else { char *k = kind_txt(v); RT(c->args.v[3], "방향에는 [dx, dy, dz] 나 비출 모델 id (문자열) 를 넣습니다 (받은 값: %s)", k); }
            v_free(&v);
            L.ang = numArg(c->args.v[4], env); if (!(L.ang > 0 && L.ang < 180)) RT(c->args.v[4], "원뿔 각은 0 보다 크고 180 보다 작은 도입니다 (전체 각 · 받은 값: %g)", L.ang);
            L.spot = 1;
        }
        OPX[nOPX++] = L; OPX_VER++; redraw(); return S_OK;
    }
    if (IS("clearLights")) { nOPX = 0; OPX_VER++; redraw(); return S_OK; }
    if (IS("setSpark")) {   /* (0.10.2) opx.setSpark([x, y, z], "#색", 반지름, 세기, 켜지는 ms, 꺼지는 ms) — 화소마다 빛나는 불꽃 (가산 블렌딩) + 그동안 둘레를 비춤 · 끝나면 저절로 사라짐 */
        OpxSpark S; memset(&S, 0, sizeof S); mat13(c->args.v[0], env, S.p);
        int o = c->args.n == 8 ? 2 : 0;   /* 8 개 = [x, y, z] 뒤에 방향 (빛처럼 [dx, dy, dz] 또는 "모델 id") + 원뿔 각 (도 · 전체) */
        if (o) { Value v = ev(c->args.v[1], env);
            if (v.k == V_STR) { Obj *t = objOf(v.u.s, c->args.v[1]); (void)t; snprintf(S.aim, sizeof S.aim, "%s", v.u.s); }
            else if (v.k == V_MAT && v.u.m->r == 1 && v.u.m->c == 3) { memcpy(S.d, v.u.m->d, sizeof S.d); double l = sqrt(S.d[0] * S.d[0] + S.d[1] * S.d[1] + S.d[2] * S.d[2]); if (l < 1e-9) { v_free(&v); RT(c->args.v[1], "방향 [dx, dy, dz] 가 0 입니다"); } for (int q = 0; q < 3; q++) S.d[q] /= l; }
            else { char *k = kind_txt(v); RT(c->args.v[1], "방향에는 [dx, dy, dz] 나 모델 id (문자열) 를 넣습니다 (받은 값: %s)", k); }
            v_free(&v); S.dir = 1;
            S.ang = numArg(c->args.v[2], env); if (!(S.ang > 0 && S.ang < 180)) RT(c->args.v[2], "원뿔 각은 0 보다 크고 180 보다 작은 도입니다 (전체 각 · 받은 값: %g)", S.ang); }
        char cc[8]; colorArg(c->args.v[1 + o], env, cc); hexRgb(cc, S.c); for (int q = 0; q < 3; q++) S.c[q] /= 255;
        S.rad = numArg(c->args.v[2 + o], env); if (!(S.rad > 0 && S.rad <= 1e5)) RT(c->args.v[2 + o], "불꽃 반지름은 0 보다 큽니다 (받은 값: %g)", S.rad);
        S.str = numArg(c->args.v[3 + o], env); if (!(S.str > 0 && S.str <= 1000)) RT(c->args.v[3 + o], "불꽃 세기는 0 보다 크고 1000 이하입니다 (받은 값: %g)", S.str);
        double g = numArg(c->args.v[4 + o], env), d = numArg(c->args.v[5 + o], env);
        if (!(g >= 0 && g <= 600000)) RT(c->args.v[4 + o], "켜지는 시간은 0 ~ 600000 ms 입니다 (받은 값: %g)", g);
        if (!(d >= 0 && d <= 600000)) RT(c->args.v[5 + o], "꺼지는 시간은 0 ~ 600000 ms 입니다 (받은 값: %g)", d);
        if (g + d < 1) RT(c->args.v[5 + o], "켜지는 시간 + 꺼지는 시간이 0 이면 보이지 않습니다");
        S.gen = (int)g; S.dem = (int)d; S.t0 = perf_now();
        if (nSPKS >= SPARK_MAX) { memmove(SPKS, SPKS + 1, sizeof(OpxSpark) * (SPARK_MAX - 1)); nSPKS--; }   /* 가득하면 가장 오래된 것을 뺌 */
        SPKS[nSPKS++] = S; redraw(); return S_OK;
    }
    if (IS("setObjGlow")) {   /* (0.10.2) opx.setObjGlow("id", 세기, bit) — 오브젝트 겉면이 제 색으로 빛나고 (발광) 그 자리에서 둘레를 비춤 (opx.setLight 와 같은 세기 식 · 닿는 거리 24 √세기) · false = 끔 */
        Obj *o = objOf(idArg(c, 0, env), c); if (!o) return S_OK; if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (o->kind != OK_M3D || !o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        double s = numArg(c->args.v[1], env); if (!(s >= -1 && s <= 1000)) RT(c->args.v[1], "빛의 세기는 -1 ~ 1000 입니다 (0 = 형광 · -1 쪽으로 갈수록 형광이 줄어 -1 = 보통 물체 · 0 보다 크면 둘레도 비춤 · 1 = 횃불 · 받은 값: %g)", s);
        int on = numArg(c->args.v[2], env) != 0, k = -1;
        for (int i = 0; i < nOGLOW; i++) if (!strcmp(OGLOW_ID[i], o->id)) k = i;
        if (on) { if (k < 0) { if (nOGLOW >= OGLOW_MAX) RT(c, "빛나는 오브젝트는 %d 개까지입니다", OGLOW_MAX); k = nOGLOW++; snprintf(OGLOW_ID[k], sizeof OGLOW_ID[k], "%s", o->id); } OGLOW_S[k] = s;
            double q[3]; hexRgb(o->color, q); o->m3->fluo = fmin(1, 1 + s); o->m3->glow = s > 0 ? 0.12 * fmin(1, s) : 0;   /* -1 ~ 0 = 형광 정도 (0 = 빛 · 그늘 없이 제 색 그대로 · -1 = 보통) · 0 보다 크면 조금 더 밝게 + 둘레를 비춤 */ for (int j = 0; j < 3; j++) o->m3->glowC[j] = q[j] / 255.0; }   /* 겉면 = 제 색으로 발광 */
        else { if (k >= 0) { memmove(OGLOW_ID + k, OGLOW_ID + k + 1, sizeof OGLOW_ID[0] * (nOGLOW - k - 1)); memmove(OGLOW_S + k, OGLOW_S + k + 1, sizeof(double) * (nOGLOW - k - 1)); nOGLOW--; } o->m3->glow = 0; o->m3->fluo = 0; }
        OPX_VER++; redraw(); return S_OK;
    }
    if (IS("setObjBlend")) {   /* (0.10.2) opx.setObjBlend("id", bit) — 그 오브젝트의 색을 뒤에 더함 (가산 블렌딩 · 빛 · 불 · 유령) · false = 보통 */
        Obj *o = objOf(idArg(c, 0, env), c); if (!o) return S_OK; if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (o->kind != OK_M3D || !o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        o->m3->blend = numArg(c->args.v[1], env) != 0; redraw(); return S_OK;
    }
    if (IS("setRealTransp")) {   /* (0.10.2) 사실적 투명: 두께만큼 흡수 · 굴절 · 산란 · 한 몸 안의 경계 · 접합부 색 없음 (깊이 버퍼 그리기) */
        Obj *o = objOf(idArg(c, 0, env), c); if (!o) return S_OK;
        if (!o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        o->m3->rtr = numArg(c->args.v[1], env) != 0; redraw(); return S_OK;
    }
    if (IS("setObjRefract")) {   /* (0.10.2) opx.setObjRefract("id", 굴절률) — 사실적 투명 물체의 굴절률 (1 = 안 꺾임 · 물 1.33 · 유리 1.5 · 다이아몬드 2.42 · 기본 1.4) · 색 갈라짐도 이 값을 따름 */
        Obj *o = objOf(idArg(c, 0, env), c); if (!o) return S_OK; if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c); if (!o) return S_OK;
        if (!o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        double v = numArg(c->args.v[1], env); if (!(v >= 1 && v <= 3)) RT(c, "optix: 굴절률은 1 ~ 3 이어야 합니다 (받은 값 %g)", v);
        o->m3->ior = (float)v; redraw(); return S_OK;
    }
    if (IS("setObjMetal")) {   /* (0.10.2) opx.setObjMetal("id", 반사율 0 ~ 1, 색) — 주변 (하늘 · 땅) 을 비추는 금속 + 금속 색 반짝임 · 0 = 끔 */
        Obj *o = objOf(idArg(c, 0, env), c); if (!o) return S_OK; if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (o->kind != OK_M3D || !o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        double k = numArg(c->args.v[1], env); if (!(k >= 0 && k <= 1)) RT(c->args.v[1], "반사율은 0 ~ 1 입니다 (받은 값: %g)", k);
        char cc[8]; colorArg(c->args.v[2], env, cc); double q[3]; hexRgb(cc, q);
        o->m3->metal = k; for (int i = 0; i < 3; i++) o->m3->metalC[i] = q[i] / 255.0; redraw(); return S_OK;
    }
    if (IS("setRealTransRate")) {   /* (0.10.2) 사실적 투명의 투명한 정도: 1 = 유리처럼 (기본) · 0 = 불투명 (두께만큼 흡수 · 산란이 세짐) */
        double r = numArg(c->args.v[0], env); if (!(r >= 0 && r <= 1)) RT(c->args.v[0], "투명 비율은 0 ~ 1 입니다 (받은 값: %g)", r);
        OPX_TR = r; redraw(); return S_OK;
    }
    if (IS("setShader")) { OPX_SHADER = numArg(c->args.v[0], env) != 0; OPX_VER++; redraw(); return S_OK; }   /* (0.10.2) opx.setShader(bit) — 사실적 빛 (사실적 투명 · 굴절 · 금속 반사 · 거울 · 화소 빛) 켜기 · 끄기 (기본 1) · 끄면 보통 반투명 · 보통 색 */
    if (IS("setPixeLight")) { OPX_PX = numArg(c->args.v[0], env) != 0; OPX_VER++; redraw(); return S_OK; }   /* (0.10.2) 1 = 해 · optix 빛을 화소마다 (GPU 그리기 · 그림자 광선을 켜면 그 빛은 꼭짓점 그대로) */
    if (IS("setRayTrace")) { OPX_RT = numArg(c->args.v[0], env) != 0; OPX_VER++; redraw(); return S_OK; }   /* 1 = 그림자 광선 (동굴 바위 · 지형 · 모델) · 0 = 그림자 없음 (빠름) */
    RT(c, "optix 에 '%s' 명령어가 없습니다", n); return S_OK;
}
static void yunTarget(Node *a, Env *env, double *out) {   /* "모델 id" 또는 [x, y, z] */
    Value v = ev(a, env);
    if (v.k == V_STR) { Obj *t = objOf(v.u.s, a); if (t->kind == OK_F3D && t->m3) t = objOf(t->m3->owner, a); if (t->kind != OK_M3D || !t->m3) RT(a, "'%s' 은(는) 3D 모델이 아닙니다", t->id); out[0] = t->pos[0]; out[1] = t->pos[1]; out[2] = t->m3->z; v_free(&v); return; }
    if (v.k == V_MAT && v.u.m->r == 1 && v.u.m->c == 3) { memcpy(out, v.u.m->d, sizeof(double) * 3); v_free(&v); return; }
    char *k = kind_txt(v); RT(a, "lookAt 에는 모델 id (문자열) 나 [x, y, z] 를 넣습니다 (받은 값: %s)", k);
}
static int yunCall(Node *c, Env *env, const char *n) {
    if (IS("setUpCam")) {
        if (!yunOn) { yunOn = 1; capYun = 8; YUN = jb_calloc(sizeof(Yun) * capYun); YUN[0].name = jb_in("default"); YUN[0].c = CAM3; nYun = 1; yunMain = 0; rt_sys("YunMint: 3D 카메라 기능 활성화 (cam.default)"); }
        return S_OK;
    }
    if (!yunOn) RT(c, "카메라 기능이 꺼져 있습니다 — 먼저 %s.setUpCam(); 을 실행하십시오", c->lib);
    if (!c->sub && IS("followObj")) return yunLook(c, env, yunMain, c->args.v[0]);   /* yun.followObj("id") = 메인 카메라 */
    if (!c->sub && IS("followOut")) return yunLook(c, env, yunMain, NULL);
    char *nm = strArg(c->args.v[0], env);
    if (!*nm || strpbrk(nm, "<>.")) RT(c->args.v[0], "카메라 이름이 올바르지 않습니다 (비어 있거나 < > . 이 들어감): \"%s\"", nm);
    const char *id = jb_in(nm); free(nm);
    int i = -1; for (int q = 0; q < nYun; q++) if (YUN[q].name == id) i = q;
    if (IS("setCam")) {
        if (i >= 0) RT(c->args.v[0], "카메라 '%s' 이(가) 이미 있습니다", id);
        if (nYun == capYun) { capYun *= 2; YUN = jb_realloc(YUN, sizeof(Yun) * capYun); }
        memset(&YUN[nYun], 0, sizeof(Yun)); YUN[nYun].name = id; YUN[nYun].c = CAM3; YUN[nYun].c.zoom = 1; nYun++;
        return S_OK;
    }
    if (i < 0) RT(c->args.v[0], "카메라 '%s' 이(가) 없습니다 (%s.setCam(\"%s\"); 으로 먼저 만드십시오)", id, c->lib, id);
    Yun *y = &YUN[i]; Cam3 *k = ycam(i);
    if (IS("setMainCamas")) {
        if (i != yunMain) {
            Cam3 g = CAM3; YUN[yunMain].c = CAM3; CAM3 = y->c; yunMain = i;
            memcpy(CAM3.light, g.light, sizeof g.light); CAM3.amb = g.amb; CAM3.drag = g.drag;   /* 빛 · 끌기는 카메라와 따로 */
            redraw();
        }
        return S_OK;
    }
    if (IS("setZoom")) { double z = numArg(c->args.v[1], env); if (!(z > 0)) { char *s = fmt_any(v_num(z)); RT(c->args.v[1], "배율은 0 보다 커야 합니다 (받은 값: %s)", s); } k->zoom = z; if (i == yunMain) redraw(); return S_OK; }
    if (IS("moveCamto")) {
        double to[3]; mat13(c->args.v[1], env, to); double ms = c->forExpr ? numArg(c->forExpr, env) : 0;
        if (!(ms >= 0)) { char *s = fmt_any(v_num(ms)); RT(c->forExpr, "이동 시간은 0 이상이어야 합니다 (받은 값: %s)", s); }
        y->follow = NULL;
        if (ms == 0) { y->mv = 0; yunMoveTo(k, to); camFromEyeK(k); if (i == yunMain) redraw(); return S_OK; }
        memcpy(y->mf, k->eye, sizeof y->mf); memcpy(y->mt, to, sizeof y->mt); y->ms0 = perf_now(); y->mms = ms; y->mv = 1; return S_OK;
    }
    if (IS("rotateCam")) {
        double d[3]; mat13(c->args.v[1], env, d); double ms = c->forExpr ? numArg(c->forExpr, env) : 0;
        if (!(ms >= 0)) { char *s = fmt_any(v_num(ms)); RT(c->forExpr, "돌리는 시간은 0 이상이어야 합니다 (받은 값: %s)", s); }
        y->look = NULL; double a[3]; if (y->rv) memcpy(a, y->rt, sizeof a); else lookAngles(k, a);   /* 도는 중이면 그 목표에서 더 */
        double to[3] = {fmax(-89.9, fmin(89.9, a[0] + d[0])), a[1] + d[1], a[2] + d[2]};
        if (ms == 0) { y->rv = 0; lookSet(k, to); if (i == yunMain) redraw(); return S_OK; }
        lookAngles(k, y->rf); memcpy(y->rt, to, sizeof y->rt); y->rs0 = perf_now(); y->rms = ms; y->rv = 1; return S_OK;
    }
    if (IS("follow")) {
        char *tid = strArg(c->args.v[1], env); Obj *g = objOf(tid, c->args.v[1]); free(tid);
        if (g->kind != OK_M3D && g->kind != OK_F3D) RT(c->args.v[1], "YunMint 카메라는 3D 모델만 따라갑니다 ('%s' 은(는) UI)", g->id);
        y->follow = g->id; y->look = NULL; return S_OK;
    }
    if (IS("followOut")) return yunLook(c, env, i, NULL);
    if (IS("followObj")) return yunLook(c, env, i, c->args.v[1]);
    if (IS("lookAt")) { double t[3]; yunTarget(c->args.v[1], env, t); y->follow = NULL; y->look = NULL; y->rv = 0; memcpy(k->at, t, sizeof t); camFromEyeK(k); if (i == yunMain) redraw(); return S_OK; }
    if (IS("setFov")) { double f = numArg(c->args.v[1], env); if (!(f >= 5 && f <= 170)) RT(c->args.v[1], "시야각은 5 ~ 170 도입니다"); k->fov = f; if (i == yunMain) redraw(); return S_OK; }
    if (IS("orbit")) {
        double yw = numArg(c->args.v[1], env), p = numArg(c->args.v[2], env), d = numArg(c->args.v[3], env);
        if (!(d > 0)) RT(c->args.v[3], "거리는 0 보다 커야 합니다");
        y->mv = y->rv = 0; y->look = NULL; k->yaw = yw; k->pitch = fmax(-89, fmin(89, p)); k->dist = d; k->orbit = 1; camOrbitK(k); if (i == yunMain) redraw(); return S_OK;
    }
    return S_OK;
}
void gfx_oje_tick(void) { if (!anyOje) return; t3Step(); ojeDrag(); yunStep(); boxStep(); for (int t = 0; t < nTERS; t++) if (TERS[t]->ng && TERS[t]->gwk > 0 && TERS[t]->o && !TERS[t]->o->dead) { redraw(); break; } }   /* (0.10.1) 바람에 흔들리는 풀은 늘 다시 그림 */
/* 모델 파일 읽기 (경로마다 한 번 · setModel · Terra 흩뿌리기가 같이 씀) */
static HM ojeModels;
static Model3 *modelFile(Node *c, Node *arg, const char *path) {
    Model3 *md = hm_get(&ojeModels, path);
    if (!md) {
        char err[300]; md = m3_load(path, err, sizeof err);
        if (!md) RT(arg, "%s", err);
        hm_put(&ojeModels, path, md);
        int nt = 0; for (int k = 0; k < md->np; k++) nt += md->p[k].ntri;
        rt_sys("🧊 모델 '%s' — 꼭짓점 %d · 삼각형 %d · 부분 %d", path, md->nv, nt, md->np);
    }
    return md;
}
static void modelTex(Obj *no, Model3 *md, const char *path, Node *c);
/* 모델의 면 오브젝트 (부분마다 "id_k") */
static Obj *faceNew(Obj *m, int k, const char *color, Obj *old) {
    const char *fid = m->m3->fids[k];
    Obj *f = obj_new(fid, OK_F3D); f->m3 = jb_calloc(sizeof(M3)); f->m3->owner = m->id; f->m3->part = k; f->m3->model = m->m3->model;
    strcpy(f->color, color);
    if (old && old->kind == OK_F3D) { f->hasTex = old->hasTex; f->tex = old->tex; f->texRot = old->texRot; f->alpha = old->alpha; f->tags = old->tags; f->ntags = old->ntags; f->btn = old->btn; f->bst = old->bst; f->an = old->an; if (f->an) { animObjDel(old); animObjAdd(f); } old->an = NULL; }
    f->parent = m->id; is_add(setOf(&kids, m->id, 1), fid);
    obj_set(f); return f;
}
static int MP_NOFACE;
static Obj *modelPut(const char *id, Model3 *md, const double *pos, const double *size, const char *color, Node *c) {
    if (!*id) RT(c, "오브젝트 id 가 비어 있습니다");
    if (strchr(id, '<') || strchr(id, '>')) RT(c, "모델 id 에 < > 는 쓸 수 없습니다 (태그는 dis.tagObj · oje.tagObj 로)");
    camName(id, c);
    Obj *old = obj_get(id);
    if (old && old->kind != OK_M3D) RT(c, "'%s' 은(는) 이미 3D 모델이 아닌 오브젝트입니다", id);
    Obj *no = obj_new(id, OK_M3D); no->m3 = jb_calloc(sizeof(M3)); no->m3->model = md;
    no->pos[0] = pos[0]; no->pos[1] = pos[1]; no->m3->z = pos[2]; no->scale[0] = size[0]; no->scale[1] = size[1]; no->m3->sz = size[2];
    strcpy(no->color, color);
    if (old && old->m3) {   /* 같은 id 로 다시 만들어도 돌림 · jook 몸은 그대로 */
        M3 *a = no->m3, *b = old->m3; memcpy(a->rot, b->rot, sizeof a->rot);
        a->body = b->body; a->btrig = b->btrig; a->bhold = b->bhold; a->bisTrig = b->bisTrig; a->bgrav = b->bgrav; a->banch = b->banch; a->bkin = b->bkin; a->bcolN = b->bcolN;
        memcpy(a->bvel, b->bvel, sizeof a->bvel); memcpy(a->boff, b->boff, sizeof a->boff); memcpy(a->bsize, b->bsize, sizeof a->bsize);
        a->brad = b->brad; a->be = b->be; a->bmass = b->bmass; a->bfric = b->bfric; a->bfricSet = b->bfricSet; a->btrigId = b->btrigId; a->bcolWith = b->bcolWith;
        a->poly = b->poly; a->bdens = b->bdens; a->brot = b->brot; a->glow = b->glow; a->lightK = b->lightK; memcpy(a->glowC, b->glowC, sizeof a->glowC); memcpy(a->lightC, b->lightC, sizeof a->lightC); memcpy(a->bcom, b->bcom, sizeof a->bcom); memcpy(a->bw, b->bw, sizeof a->bw);
    }
    if (MP_NOFACE) { no->m3->nf = 0; no->m3->fids = NULL; keepRel(old, no); obj_set(no); redraw(); if (!old) born(no, c); return no; }   /* (0.10.1) 심은 나무: 면은 함께 쓰는 것 (scatFaces) */
    no->m3->nf = md->np; no->m3->fids = jb_alloc(sizeof(char *) * (md->np ? md->np : 1));
    for (int k = 0; k < md->np; k++) { char *t = jb_fmt("%s_%d", id, k + 1); no->m3->fids[k] = jb_in(t); free(t); }
    int keepCol = old && !strcmp(old->color, color);
    if (old && old->m3 && old->m3->poly && old->m3->model != md) { extern void gfx_poly_set(Obj *o, int type); int ty = old->m3->poly->mode; no->m3->poly = NULL; gfx_poly_set(no, ty); }   /* (0.10.1) 모델이 바뀌면 폴리곤 몸도 다시 */
    keepRel(old, no); obj_set(no);
    for (int k = 0; k < md->np; k++) {
        Obj *of = obj_get(no->m3->fids[k]);
        const char *fc = keepCol && of && of->kind == OK_F3D ? of->color : (md->p[k].color[0] && !old && !strcmp(color, "#ffffff") ? md->p[k].color : color);
        char fcb[8]; strcpy(fcb, fc);
        faceNew(no, k, fcb, of);
    }
    redraw(); if (!old) born(no, c);
    return no;
}
static void modelTex(Obj *no, Model3 *md, const char *path, Node *c) {
    for (int k = 0; k < md->np && k < no->m3->nf; k++) if (md->p[k].texPath) {   /* .mtl 의 map_Kd · glTF 의 baseColorTexture — 처음 만들 때만 (뒤에 바꾼 텍스쳐는 그대로) */
        Obj *f = obj_get(no->m3->fids[k]); if (!f || f->hasTex) continue;
        if (!proj_file(md->p[k].texPath)) { rt_sys("⚠ 모델 '%s' 의 텍스쳐 '%s' 이(가) 프로젝트에 없습니다", path, md->p[k].texPath); continue; }
        ImgE *e = imgOf(md->p[k].texPath, c);
        f->hasTex = 1; f->tex.ref = e->img; f->tex.path = md->p[k].texPath; f->tex.tid = NULL; f->tex.x1 = 0; f->tex.y1 = 0; f->tex.x2 = e->w; f->tex.y2 = e->h;
    }
}
/* (0.9.8) 면 곡선을 바탕 (cbase) 부터 다시 만들고 m->smo 만큼 다듬음 — 0 = 면 번호가 없음 */
static int curveRebuild(M3 *m, const float *cv, int n, int *nfaces) {
    extern Model3 *m3_bulges(Model3 *base, const float *cv, int n, int coarse, int *nfaces);
    int lv = m->smo - 1; Model3 *nb = m3_bulges(m->cbase, cv, n, lv >= 1, nfaces); if (!nb) return 0;
    if (lv >= 1) { m->base = nb; m->model = m3_smooth(nb, lv); } else { m->model = nb; m->base = NULL; }
    return 1;
}
static Obj *modelOf(Node *c, Env *env) {
    Obj *o = objOf(idArg(c, 0, env), c);
    if (o->kind != OK_M3D) RT(c, "'%s' 은(는) 3D 모델이 아닙니다 (oje.setCube 등으로 만든 것만)", o->id);
    return o;
}
/* ---------- jook — obJector 의 3D 충돌 (0.9.2 · colliders 의 3D 판 · 뉴턴 역학) ----------
 *   몸 (body) = 3D 모델에 붙은 상자 (축에 맞춘 · 돌림 무시) 또는 공 · 모델이 없으면 보이지 않는 벽 (움직이지 않음)
 *   질량 = 부피 (setMass 로 바꿈) · 묶어둔 몸 · 보이지 않는 몸 = 질량 무한 · 부딪히면 충격량 (탄성계수 = 두 몸 중 큰 값) · 중력 9.8 단위/초² × setGravity */
static void matSet(Node *c, Env *env) {
    char *id = strArg(c->args.v[0], env); if (!*id) RT(c->args.v[0], "머티리얼 id 가 비어 있습니다");
    double f = numArg(c->args.v[1], env), d = numArg(c->args.v[2], env), e = numArg(c->args.v[3], env);
    if (!(f >= 0) || !isfinite(f)) RT(c->args.v[1], "마찰계수는 0 이상입니다 (0 = 미끄러움)");
    if (!(d > 0) || !isfinite(d)) RT(c->args.v[2], "밀도는 0 보다 커야 합니다");
    if (!(e >= 0 && e <= 1)) RT(c->args.v[3], "반발계수는 0 ~ 1 입니다");
    int wn = 0, wl = 0; double w[7] = {0, 0, 0, 0, 0, 1, 0};
    if (c->args.n >= 5) {   /* wakppuBall 다섯째 칸 [분할, 블렌딩, 강성, 감쇠(, 변형 경향성, 탄성, 변형 마찰)] — 검사기가 그 파일에 Use wakppuBall 이 있을 때만 받음 */
        Node *a = c->args.v[4]; Value L = ev(a, env);
        if (L.k != V_LIST || L.u.l->n < 4 || L.u.l->n > 7) { char *k = kind_txt(L); RT(a, "말랑함 칸은 [분할, 블렌딩, 강성, 감쇠] 네 수 (+ 변형 경향성, 탄성, 변형 마찰 · 7개까지) 입니다 (받은 값: %s)", k); }
        wl = L.u.l->n;
        for (int q = 0; q < wl; q++) { Value x = L.u.l->items[q]; if (x.k != V_NUM || !isfinite(x.u.n)) { char *k = fmt_any(x); RT(a, "말랑함 칸 %d번째가 수가 아닙니다 (받은 값: %s)", q + 1, k); } w[q] = x.u.n; }
        v_free(&L);
        if (w[0] != floor(w[0]) || w[0] < 1 || w[0] > 8) RT(a, "분할은 1 ~ 8 의 정수입니다 (1 = 말랑함 없음 · 받은 값: %g)", w[0]);
        static const char *WN[7] = {"분할", "블렌딩", "강성", "감쇠", "변형 경향성", "탄성", "변형 마찰"};
        for (int q = 1; q < 7; q++) if (!(w[q] >= 0 && w[q] <= 1)) RT(a, "%s 은(는) 0 ~ 1 입니다 (받은 값: %g)", WN[q], w[q]);
        wn = (int)w[0];
    }
    const char *in = jb_in(id); free(id);
    PhysMat *m = NULL; for (int i = 0; i < nPMats; i++) if (PMATS[i].id == in) m = &PMATS[i];
    if (!m) { PMATS = jb_realloc(PMATS, sizeof(PhysMat) * (nPMats + 1)); m = &PMATS[nPMats++]; memset(m, 0, sizeof *m); m->id = in; }
    m->f = f; m->d = d; m->e = e; m->wn = wn; m->wb = w[1]; m->wk = w[2]; m->wd = w[3]; m->wx = wl >= 5; m->wt = w[4]; m->we = w[5]; m->wf = w[6];
}
static PhysMat *matOf(Node *c, Env *env, int k) {
    char *id = strArg(c->args.v[k], env); const char *in = jb_in(id);
    for (int i = 0; i < nPMats; i++) if (PMATS[i].id == in) { free(id); return &PMATS[i]; }
    RT(c->args.v[k], "머티리얼 '%s' 이(가) 없습니다 (setMaterial(\"%s\", 마찰, 밀도, 반발계수); 로 먼저 만드십시오)", id, id);
    return NULL;
}
/* ---------- wakppuBall — 말랑함 (0.9.3c · Use wakppuBall call wak; · DisPlayer · obJector 하위) ----------
 *   머티리얼 다섯째 칸 [분할, 블렌딩, 강성, 감쇠] → setObjMaterialAs 가 그 오브젝트를 분할 × 분할 (3D 는 × 분할) 칸의 격자 파츠로 나눔
 *   마디마다 용수철 둘: 원래 자리로 (강성) · 이웃 마디와 (가로 · 세로 · 깊이) — 부딪힌 쪽 마디가 충격만큼 밀려 들어가고 옆으로 퍼졌다가 출렁이며 돌아옴
 *   그리기에만 (충돌 모양은 단단한 그대로 · 진짜 소프트바디는 다음 단계) · 3D 꼭짓점 · 2D 칸은 블렌딩대로 마디를 따라감 (0 = 가장 가까운 파츠만 · 1 = 부드럽게 섞음) */
static void softFree(Obj *o) { if (o && o->soft) { sbFree(o->soft); free(o->soft->vul); free(o->soft->r); free(o->soft->u); free(o->soft->v); free(o->soft); o->soft = NULL; } }
static Soft *softDup(const Soft *s) {
    if (!s) return NULL; Soft *d = jb_alloc(sizeof(Soft)); *d = *s; d->sb = NULL; d->comp = NULL; d->ncomp = 0; d->cgone = NULL;
    d->u = jb_calloc(sizeof(float) * 3 * s->nn); d->v = jb_calloc(sizeof(float) * 3 * s->nn); d->idle = 1;
    if (s->vul) { d->vul = jb_alloc(sizeof(double) * s->nn); memcpy(d->vul, s->vul, sizeof(double) * s->nn); }
    if (s->r) { d->r = jb_alloc(sizeof(float) * 3 * s->nn); memcpy(d->r, s->r, sizeof(float) * 3 * s->nn); memcpy(d->u, s->r, sizeof(float) * 3 * s->nn); }   /* 가변체: 눌린 모양도 복사 */
    memcpy(d->bu, s->brr, sizeof d->bu); memset(d->bvb, 0, sizeof d->bvb);
    return d;
}
static void softBox(Obj *o) {   /* 3D: 모델 꼭짓점의 상자 (모델이 바뀌면 다시) */
    Soft *s = o->soft; if (!s) return;
    if (s->dim == 2) { for (int a = 0; a < 3; a++) { s->lo[a] = -0.5; s->ext[a] = 1; } return; }
    Model3 *md = o->m3 ? o->m3->model : NULL; if (!md || md == s->model) return;
    s->model = md; double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int k = 0; k < md->nv; k++) for (int a = 0; a < 3; a++) { lo[a] = fmin(lo[a], md->v[k][a]); hi[a] = fmax(hi[a], md->v[k][a]); }
    if (!md->nv) for (int a = 0; a < 3; a++) { lo[a] = -0.5; hi[a] = 0.5; }
    for (int a = 0; a < 3; a++) { s->lo[a] = lo[a]; s->ext[a] = fmax(hi[a] - lo[a], 1e-6); }
}
static void sbOff(Obj *o);
static void softRigid(Obj *o) {   /* 강체로: 입자 끔 · 눌린 모양 · 뼈 · 출렁임을 모두 원래대로 */
    Soft *s = o->soft; if (s->sb) sbOff(o);
    memset(s->u, 0, sizeof(float) * 3 * s->nn); memset(s->v, 0, sizeof(float) * 3 * s->nn); if (s->r) memset(s->r, 0, sizeof(float) * 3 * s->nn);
    for (int k = 0; k < s->nb; k++) for (int a = 0; a < 3; a++) { s->bu[k][a] = s->brr[k][a]; s->bvb[k][a] = 0; }
    s->idle = 1;
}
static void softAttach(Obj *o, const PhysMat *t) {
    if (t->wn < 2) { softFree(o); return; }
    int dim = o->kind == OK_M3D ? 3 : 2, n = t->wn, na[3] = {n, n, dim == 3 ? n : 0};
    if (dim == 3 && t->adv && t->aden > 0 && o->m3) {   /* setAdvMate 촘촘함 = 단위당 칸 (분할을 대신함) — 축마다 따로 (얇은 판자는 두께 쪽 1 ~ 2 칸 · 넓은 쪽은 촘촘히 · 마디 ≤ 6000) */
        M3 *m = o->m3; double ex[3];
        for (int a = 0; a < 3; a++) ex[a] = m->body == 2 ? 2 * m->brad : m->body == 1 ? m->bsize[a] : fabs(a == 0 ? o->scale[0] : a == 1 ? o->scale[1] : m->sz);
        double sc = 1;
        for (int tr = 0; tr < 40; tr++) {
            long tot = 1; n = 0;
            for (int a = 0; a < 3; a++) { int k = (int)lround(ex[a] * t->aden * sc); if (k < 1) k = 1; if (k > 32) k = 32; na[a] = k; if (k > n) n = k; tot *= k + 1; }
            if (m->body == 2) { int k = n < 2 ? 2 : n > 16 ? 16 : n; na[0] = na[1] = na[2] = n = k; tot = (long)(k + 1) * (k + 1) * (k + 1); }
            if (n < 2) { for (int a = 0; a < 3; a++) if (na[a] == n) na[a] = 2; n = 2; tot = (long)(na[0] + 1) * (na[1] + 1) * (na[2] + 1); }
            if (tot <= 6000) break; sc *= 0.9;
        }
    }
    int nn = (na[0] + 1) * (na[1] + 1) * (dim == 3 ? na[2] + 1 : 1);
    if (o->kind == OK_TEXT) return;   /* 글자는 말랑하지 않음 */
    if (!o->soft || o->soft->n != n || o->soft->dim != dim || memcmp(o->soft->na, na, sizeof na)) {
        int inv = o->soft ? o->soft->inv : 0, sqk = o->soft ? o->soft->squash : 0, wnt = o->soft ? o->soft->want : 0, dfm = o->soft ? o->soft->deform : 0, dnc = o->soft ? o->soft->dnocol : 0; double dlf = o->soft ? o->soft->dlife : 0; int nb = o->soft && o->soft->dim == dim ? o->soft->nb : 0; double bq[SOFT_BONES][3], br[SOFT_BONES][3]; float brr[SOFT_BONES][3];
        if (nb) { memcpy(bq, o->soft->bq, sizeof bq); memcpy(br, o->soft->brad, sizeof br); memcpy(brr, o->soft->brr, sizeof brr); }   /* 머티리얼을 다시 입혀도 가변체 · 뼈는 그대로 (눌린 모양은 격자가 바뀌면 처음부터) */
        softFree(o); Soft *s = jb_calloc(sizeof(Soft)); s->n = n; memcpy(s->na, na, sizeof na); s->dim = dim; s->nn = nn; s->idle = 1;
        s->deform = dfm; s->nb = nb; if (nb) { memcpy(s->bq, bq, sizeof bq); memcpy(s->brad, br, sizeof br); memcpy(s->brr, brr, sizeof brr); memcpy(s->bu, brr, sizeof brr); s->shaped = 1; }
        if (dfm) s->r = jb_calloc(sizeof(float) * 3 * nn);
        s->u = jb_calloc(sizeof(float) * 3 * nn); s->v = jb_calloc(sizeof(float) * 3 * nn); softAny = 1; o->soft = s; s->squash = sqk; s->want = wnt; s->dlife = dlf; s->dnocol = dnc; s->inv = inv; for (int a = 0; a < 3; a++) { s->lo[a] = -0.5; s->ext[a] = 1; }
    }
    o->soft->blend = t->wb; o->soft->k = t->wk; o->soft->damp = t->wd; softBox(o);
    o->soft->rigid = 0; o->soft->el = 1; o->soft->yf = 0;
    if (t->wx) {   /* 변형 경향성 · 탄성 · 변형 마찰 (다섯째 칸 5 ~ 7번째 · 있으면 강성 대신 1 − 경향성) — 경향성 0 = 그냥 강체 (찌그러지지 않음) */
        o->soft->k = 1 - t->wt; o->soft->rigid = t->wt <= 0; o->soft->el = t->we; o->soft->yf = t->wf;
    }
    o->soft->mrig = o->soft->rigid; if (o->soft->inv) o->soft->rigid = 1;   /* setSelfResist 0 = 불변 강체 (머티리얼을 다시 입혀도 그대로) */
    if (o->soft->rigid) softRigid(o);
    o->soft->conn = t->adv ? t->acon : 0; o->soft->rup = t->adv && t->rup; o->soft->lim = t->alim;
    o->soft->cmin = !t->adv ? 0 : t->acmp >= 0 ? t->acmp : 0.8 * (t->d > 0 ? t->d : 1) / ((t->d > 0 ? t->d : 1) + 1);   /* 압축 한계: 넷째 칸 · 없으면 밀도로 (밀도 1 = 0.4 · 2.8 = 0.59) */
    if (t->wx && t->we < 1 && o->soft->cmin <= 0) o->soft->cmin = 0.5;   /* 소성 몸은 짓눌려 납작해지지 않음 (부피) — 누른 곳의 마디는 옆으로 밀려남 (가장자리가 솟음 · 도넛) */
    if (!o->soft->rigid && o->soft->want && !o->soft->deform && !o->soft->sb && dim == 3 && o->m3 && o->m3->body && !o->m3->btrig) sbOn(o);   /* 강체 (경향성 0) 였다가 말랑한 머티리얼을 다시 입히면 켜 둔 소프트바디가 살아남 */
}
/* 블렌딩: 칸 안 자리 t (0 ~ 1) 를 날카롭게 — 1 = 그대로 (부드럽게 섞음) · 0 = 계단 (가장 가까운 마디) */
static double softSharp(double t, double b) { if (b >= 1) return t; double w = b < 1e-3 ? 1e-3 : b, r = (t - 0.5) / w + 0.5; return r < 0 ? 0 : r > 1 ? 1 : r; }
/* 칸 찾기: 모서리 (2^dim 개) 의 마디 번호와 무게를 한 번에 — 축마다 곱하던 softN 을 모서리마다 다시 하지 않음 */
static inline int softCell(const Soft *s, const double *q, int *idx, double *w) {
    int base = 0, mul = 1, st[3] = {0, 0, 0}; double t[3] = {0, 0, 0};
    for (int a = 0; a < s->dim; a++) {
        int n = s->na[a]; double g = q[a] * n; if (!(g > 0)) g = 0; if (g > n) g = n;
        int k = (int)floor(g); if (k >= n) k = n - 1; t[a] = softSharp(g - k, s->blend);
        base += k * mul; st[a] = mul; mul *= softN(s, a);
    }
    if (s->dim == 3) {
        double x0 = 1 - t[0], x1 = t[0], y0 = 1 - t[1], y1 = t[1], z0 = 1 - t[2], z1 = t[2];
        w[0] = x0 * y0 * z0; w[1] = x1 * y0 * z0; w[2] = x0 * y1 * z0; w[3] = x1 * y1 * z0;
        w[4] = x0 * y0 * z1; w[5] = x1 * y0 * z1; w[6] = x0 * y1 * z1; w[7] = x1 * y1 * z1;
        for (int c = 0; c < 8; c++) idx[c] = base + (c & 1 ? st[0] : 0) + (c & 2 ? st[1] : 0) + (c & 4 ? st[2] : 0);
        return 8;
    }
    double x0 = 1 - t[0], x1 = t[0], y0 = 1 - t[1], y1 = t[1];
    w[0] = x0 * y0; w[1] = x1 * y0; w[2] = x0 * y1; w[3] = x1 * y1;
    for (int c = 0; c < 4; c++) idx[c] = base + (c & 1 ? st[0] : 0) + (c & 2 ? st[1] : 0);
    return 4;
}
static void softAtC(const Soft *s, const double *q, int want, double *d, const int *idx, const double *wc, int corners);
void soft_at(const Soft *s, const double *q, double *d) {
    int idx[8]; double wc[8]; int corners = softCell(s, q, idx, wc);
    d[0] = d[1] = d[2] = 0;
    if (s->comp) {   /* 갈라졌으면 가장 가까운 마디의 조각에 속한 모서리만 섞음 (다른 조각으로 늘어나지 않게) */
        double bw = -1; int want = -1;
        for (int c = 0; c < corners; c++) if (wc[c] > bw) { bw = wc[c]; want = s->comp[idx[c]]; }
        softAtC(s, q, want, d, idx, wc, corners); return;
    }
    const float *u = s->u;
    for (int c = 0; c < corners; c++) { double w = wc[c]; if (w == 0) continue; const float *v = &u[idx[c] * 3]; d[0] += w * v[0]; d[1] += w * v[1]; d[2] += w * v[2]; }
    if (s->dim < 3) d[2] = 0;
    if (s->nb) {   /* 사용자 뼈: 반지름 안의 꼭짓점이 뼈를 따라감 (가중치 (1 − 거리²)² · 겹치면 나눔) */
        double bw = 0, bd[3] = {0, 0, 0};
        for (int b = 0; b < s->nb; b++) {
            double dd = 0; for (int a = 0; a < s->dim; a++) { double e = (q[a] - s->bq[b][a]) / s->brad[b][a]; dd += e * e; }
            if (dd >= 1) continue; double w = (1 - dd) * (1 - dd); bw += w; for (int a = 0; a < s->dim; a++) bd[a] += w * s->bu[b][a];
        }
        if (bw > 1) bw = 1 / bw; else bw = 1; for (int a = 0; a < s->dim; a++) d[a] += bd[a] * bw;
    }
}
static void softAtC(const Soft *s, const double *q, int want, double *d, const int *idx, const double *wc, int corners) {
    double ws = 0; d[0] = d[1] = d[2] = 0;
    for (int c = 0; c < corners; c++) {
        if (s->comp && s->comp[idx[c]] != want) continue;
        double w = wc[c]; if (w < 1e-9) w = 1e-9;   /* 칸 끝 (t = 0 · 1) 에서도 그 조각 마디가 있으면 씀 */
        ws += w; for (int a = 0; a < s->dim; a++) d[a] += w * s->u[idx[c] * 3 + a];
    }
    if (ws > 1e-12) { for (int a = 0; a < s->dim; a++) d[a] /= ws; return; }
    if (!s->comp) return;
    double best = 1e30; int bi = -1;   /* 이 칸에 그 조각 마디가 없음 → 가장 가까운 그 조각 마디 */
    for (int k = 0; k < s->nn; k++) {
        if (s->comp[k] != want) continue; int x = k; double dd = 0;
        for (int a = 0; a < s->dim; a++) { int N = softN(s, a); double e = (double)(x % N) / s->na[a] - q[a]; dd += e * e; x /= N; }
        if (dd < best) { best = dd; bi = k; }
    }
    if (bi >= 0) for (int a = 0; a < s->dim; a++) d[a] = s->u[bi * 3 + a];
}
void soft_at_c(const Soft *s, const double *q, int want, double *d) {
    int idx[8]; double wc[8]; int corners = softCell(s, q, idx, wc);
    softAtC(s, q, want, d, idx, wc, corners);
}
int soft_comp(const Soft *s, const double *q) {   /* 그 자리에서 가장 가까운 마디의 조각 */
    if (!s->comp) return 0; int idx = 0, mul = 1;
    for (int a = 0; a < s->dim; a++) { int n = s->na[a]; double g = q[a] * n; if (!(g > 0)) g = 0; if (g > n) g = n; idx += (int)lround(g) * mul; mul *= n + 1; }
    return s->comp[idx];
}
static void softNodeP(const Soft *s, int idx, double *p) {   /* 마디 자리 (정규화 · 가운데 0 · -0.5 ~ 0.5) */
    for (int a = 0; a < 3; a++) { int N = softN(s, a); p[a] = a < s->dim ? (double)(idx % N) / s->na[a] - 0.5 : 0; idx /= N; }
}
/* 부딪힘 · 누름: q = 닿은 자리 (정규화 · 가운데 0) · dv = 마디를 미는 속도 (정규화 단위/초 · 오브젝트가 밀려 가는 방향) */
static void softDent(Soft *s, const double *q, const double *dv);
static void softKick(Soft *s, const double *q, const double *dv) {
    if (s->rigid) return;   /* 변형 경향성 0 = 강체 */
    if (s->deform) { softDent(s, q, dv); return; }
    double sp = sqrt(dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2]); if (sp < 0.15) return;
    if (sp > 8) sp = 8;
    double h[3] = {dv[0], dv[1], dv[2]}, L = sqrt(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]); for (int a = 0; a < 3; a++) h[a] /= L;
    double g = 0.8 * sp, spread = s->dim == 3 ? 0.5 : 1;   /* 눌리는 변형률 속도 = g (닿은 쪽 마디는 미는 방향 · 반대쪽은 거꾸로) · 옆으로 퍼짐 = 그 1/(차원-1) (부피를 지키는 듯이) */
    for (int i = 0; i < s->nn; i++) {
        double p[3]; softNodeP(s, i, p);
        double al = p[0] * h[0] + p[1] * h[1] + p[2] * h[2], r2 = 0;
        for (int a = 0; a < s->dim; a++) r2 += (p[a] - q[a]) * (p[a] - q[a]);
        double dent = 0.6 * exp(-r2 / 0.12);   /* 닿은 자리 둘레는 더 움푹 */
        for (int a = 0; a < s->dim; a++) { double tg = p[a] - al * h[a]; s->v[i * 3 + a] += (float)(g * (-al * h[a] + spread * tg + dent * h[a])); }
    }
    s->idle = 0;
}
/* 가변체 (리깅) 누름: 닿은 자리 둘레 마디 (+ 뼈) 가 미는 방향으로 움푹 들어가고, 그 부피만큼 둘레 마디가 옆 · 바깥으로 밀려 솟음
 *   깊이 A = 변형 경향성 × 빠르기 (정규화) · 변형 마찰만큼 덜 (그 아래는 탄성으로만) · 소성 몫 (1 − 탄성) 은 쉬는 자리 r 로 (남음) · 탄성 몫은 속도로 (출렁이며 돌아옴) */
static void softDentAt(Soft *s, const double *p, const double *q, const double *h, double A, double sg, double *o) {
    double rel[3], al = 0, tg[3], rt = 0; for (int a = 0; a < 3; a++) { rel[a] = a < s->dim ? p[a] - q[a] : 0; al += rel[a] * h[a]; }
    for (int a = 0; a < 3; a++) { tg[a] = rel[a] - al * h[a]; rt += tg[a] * tg[a]; } rt = sqrt(rt);
    double dp = exp(-fmax(0, al) / (1.5 * sg)), r2 = rt / sg, g = exp(-r2 * r2) * dp, ring = r2 * exp(-r2 * r2) * dp;
    for (int a = 0; a < 3; a++) o[a] = A * (g * h[a] + (rt > 1e-9 ? 0.6 * ring * tg[a] / rt : 0) - 0.8 * ring * h[a]);   /* 가운데 = 들어감 · 둘레 = 옆으로 밀리고 바깥 (미는 반대 쪽) 으로 솟음 */
}
static void softDent(Soft *s, const double *q, const double *dv) {
    double sp = sqrt(dv[0] * dv[0] + dv[1] * dv[1] + dv[2] * dv[2]); if (sp < 0.3) return;
    double h[3] = {dv[0] / sp, dv[1] / sp, s->dim == 3 ? dv[2] / sp : 0}, tend = 1 - s->k, A = tend * 0.014 * sp; if (A > 0.3) A = 0.3;
    double Ae = A, Ap = fmax(0, A - s->yf * 0.03) * (1 - s->el);   /* 소성 몫 (변형 마찰 아래는 돌아옴) */ Ae = A - Ap;
    double sg = 0.22 + 0.6 * A, f = 0.8 + 7.2 * s->k, om = 2 * M_PI * f;
    for (int i = 0; i < s->nn; i++) {
        double p[3], d[3]; softNodeP(s, i, p); softDentAt(s, p, q, h, 1, sg, d);
        for (int a = 0; a < s->dim; a++) { float pl = (float)(Ap * d[a]); if (s->r) { float r0 = s->r[i * 3 + a], r1 = r0 + pl; r1 = r1 > 0.45f ? 0.45f : r1 < -0.45f ? -0.45f : r1; s->r[i * 3 + a] = r1; s->u[i * 3 + a] += r1 - r0; } s->v[i * 3 + a] += (float)(Ae * d[a] * om); }
    }
    for (int b = 0; b < s->nb; b++) {
        double p[3] = {s->bq[b][0] - 0.5, s->bq[b][1] - 0.5, s->bq[b][2] - 0.5}, d[3]; softDentAt(s, p, q, h, 1, sg, d);
        for (int a = 0; a < s->dim; a++) { float pl = (float)(Ap * d[a]); s->brr[b][a] += pl; s->bu[b][a] += pl; s->bvb[b][a] += (float)(Ae * d[a] * om); }
    }
    if (Ap > 0) s->shaped = 1; s->idle = 0;
}
/* 세계 → 오브젝트 정규화 좌표 (2D: 돌림을 풀고 크기로 나눔 · 3D: Y → X → Z 순으로 풀고 크기 · 모델 상자로) */
static void softLocal(Obj *o, const double *w, int vec, double *out) {
    Soft *s = o->soft;
    if (s->dim == 2) {
        double x = w[0] - (vec ? 0 : o->pos[0]), y = w[1] - (vec ? 0 : o->pos[1]), r = -o->angle * D2R, c = cos(r), sn = sin(r);
        double lx = x * c - y * sn, ly = x * sn + y * c, sw = fabs(o->scale[0]) > 1e-9 ? fabs(o->scale[0]) : 1, sh = fabs(o->scale[1]) > 1e-9 ? fabs(o->scale[1]) : 1;
        out[0] = lx / sw; out[1] = ly / sh; out[2] = 0; return;
    }
    M3 *m = o->m3; softBox(o);
    double x = w[0] - (vec ? 0 : o->pos[0]), y = w[1] - (vec ? 0 : o->pos[1]), z = w[2] - (vec ? 0 : m->z), t;
    double rx = -m->rot[0] * D2R, ry = -m->rot[1] * D2R, rz = -m->rot[2] * D2R;
    t = x * cos(ry) + z * sin(ry); z = -x * sin(ry) + z * cos(ry); x = t;
    t = y * cos(rx) - z * sin(rx); z = y * sin(rx) + z * cos(rx); y = t;
    t = x * cos(rz) - y * sin(rz); y = x * sin(rz) + y * cos(rz); x = t;
    double sc[3] = {o->scale[0], o->scale[1], m->sz}, v[3] = {x, y, z};
    for (int a = 0; a < 3; a++) { double k = fabs(sc[a]) > 1e-9 ? sc[a] : 1; v[a] /= k; out[a] = vec ? v[a] / s->ext[a] : (v[a] - s->lo[a]) / s->ext[a] - 0.5; }
}
static void softHit(Obj *o, const double *dir, double speed, const double *pt) {
    if (!o || !o->soft || o->soft->sb || speed <= 0) return;
    double q[3], d[3], dw[3] = {dir[0] * speed, dir[1] * speed, o->soft->dim == 3 ? dir[2] * speed : 0};
    softLocal(o, pt, 0, q); softLocal(o, dw, 1, d); softKick(o->soft, q, d);
}
static double softLast;
static void softStep(void) {
    double now = perf_now(), dt = (now - softLast) / 1000; softLast = now;
    if (!softAny) return;   /* (0.10.1) 말랑 몸이 없으면 틱마다 모든 오브젝트를 훑지 않음 */
    if (!(dt > 0)) return; if (dt > 0.05) dt = 0.05;
    FOR_OBJ(o) {
        Soft *s = o->soft; if (!s || s->sb || s->idle || o->dead) continue;
        double f = 0.8 + 7.2 * s->k, k0 = 4 * M_PI * M_PI * f * f, kc = 0.8 * k0, zeta = 0.04 + 0.96 * s->damp, cd = 2 * zeta * sqrt(k0);
        int steps = (int)ceil(dt * 480); if (steps < 1) steps = 1; if (steps > 40) steps = 40;
        double h = dt / steps; int N0 = softN(s, 0), N1 = softN(s, 1), D = s->dim, st[3] = {1, N0, N0 * N1}; const float *R = s->r;
        for (int it = 0; it < steps; it++) {
            for (int i = 0; i < s->nn; i++) {
                int c[3] = {i % N0, (i / N0) % N1, i / (N0 * N1)};
                for (int a = 0; a < D; a++) {
#define SR(j) (R ? R[(j) * 3 + a] : 0)
                    double u = s->u[i * 3 + a] - SR(i), acc = -k0 * u - cd * s->v[i * 3 + a];   /* 가변체: 눌린 모양 (r) 이 쉬는 자리 */
                    for (int b = 0; b < D; b++) {
                        if (c[b] > 0) acc += kc * (s->u[(i - st[b]) * 3 + a] - SR(i - st[b]) - u);
                        if (c[b] < s->na[b]) acc += kc * (s->u[(i + st[b]) * 3 + a] - SR(i + st[b]) - u);
                    }
#undef SR
                    s->v[i * 3 + a] += (float)(acc * h);
                }
            }
            for (int i = 0; i < s->nn * 3; i++) { float r = R ? R[i] : 0, u = s->u[i] + (float)(s->v[i] * h) - r; s->u[i] = r + (u > 0.45f ? 0.45f : u < -0.45f ? -0.45f : u); }
            for (int b = 0; b < s->nb; b++) for (int a = 0; a < D; a++) {   /* 뼈: 쉬는 자리 (moveBone · 눌린 모양) 로 용수철 */
                double e = s->bu[b][a] - s->brr[b][a]; s->bvb[b][a] += (float)((-k0 * e - cd * s->bvb[b][a]) * h); s->bu[b][a] += (float)(s->bvb[b][a] * h);
            }
        }
        double mx = 0; for (int i = 0; i < s->nn * 3; i++) mx = fmax(mx, fmax(fabs(s->u[i] - (R ? R[i] : 0)), fabs(s->v[i]) * 0.05));
        for (int b = 0; b < s->nb; b++) for (int a = 0; a < 3; a++) mx = fmax(mx, fmax(fabs(s->bu[b][a] - s->brr[b][a]), fabs(s->bvb[b][a]) * 0.05));
        if (mx < 2e-4) { if (R) memcpy(s->u, R, sizeof(float) * 3 * s->nn); else memset(s->u, 0, sizeof(float) * 3 * s->nn); memset(s->v, 0, sizeof(float) * 3 * s->nn); memcpy(s->bu, s->brr, sizeof s->bu); memset(s->bvb, 0, sizeof s->bvb); s->idle = 1; }
        redraw();
    }
}
static void wakSet(Obj *o, int on, int sq, Node *c) {   /* sq 0 = setSoftBody (말랑한 jook 몸을 진짜 소프트바디로 · 0 = 다시 단단한 몸) · 1 = setSquashable (찌그러지면 그대로 남음 · 0 = 다시 펴짐 · 처음 0) */
    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    if (!o->soft || o->soft->dim != 3) RT(c, "'%s' 은(는) 말랑한 3D 몸이 아닙니다 — 다섯째 칸이 있는 머티리얼을 jook.setObjMaterialAs 로 먼저 입히십시오", o->id);
    if (sq) { o->soft->squash = on; return; }
    if (o->kind != OK_M3D || !o->m3 || !o->m3->body || o->m3->btrig) RT(c, "'%s' 에 jook 몸 (setBox · setBall) 이 없습니다 — 소프트바디는 jook 몸에 붙습니다", o->id);
    if (on && o->soft->deform) wakDeform(o, 0, c);   /* 소프트바디 (입자) 와 가변체 (리깅) 는 함께 쓰지 않음 */
    o->soft->want = on;
    if (on && o->soft->rigid) { redraw(); return; }   /* 변형 경향성 0 = 강체 그대로 (켜 둔 것만 기억) */
    if (on && !o->soft->sb) sbOn(o); else if (!on && o->soft->sb) sbOff(o);
    redraw();
}
/* 가변체 (리깅 · 0.9.3c notes · 사용자: 「점토는 리깅으로 변경, 가변체 태그 부활. 리깅에 맞춰 폴리곤이 움직이는거임」)
 *   wak.setDeformable("id", bit) — 말랑한 머티리얼을 입힌 오브젝트를 가변체로: 충돌 · 움직임은 단단한 몸 그대로 (jook · colliders) 이고,
 *   격자 마디 (자동 뼈대) 와 wak.addBone 뼈가 리그가 되어 폴리곤 (꼭짓점) 이 그것을 따라 움직임 · 맞으면 리그가 눌려 남음 (탄성 · 변형 마찰대로) */
static void wakDeform(Obj *o, int on, Node *c) {
    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    if (!o->soft) RT(c, "'%s' 은(는) 말랑하지 않습니다 — 다섯째 칸이 있는 머티리얼을 setObjMaterialAs 로 먼저 입히십시오", o->id);
    Soft *s = o->soft; if (on == s->deform) return;
    if (on) { if (s->sb) sbOff(o); s->deform = 1; if (!s->r) s->r = jb_calloc(sizeof(float) * 3 * s->nn); }
    else { s->deform = 0; free(s->r); s->r = NULL; s->shaped = s->nb > 0; s->idle = 0; if (s->want && !s->rigid && s->dim == 3 && o->m3 && o->m3->body && !o->m3->btrig) sbOn(o); }   /* 끄면 눌린 모양은 펴짐 (켜 둔 소프트바디는 살아남) */
    redraw();
}
static Obj *boneObj(Node *c, Env *env) {
    Obj *o = objOf(idArg(c, 0, env), c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    if (!o->soft || !o->soft->deform) RT(c, "'%s' 은(는) 가변체가 아닙니다 — wak.setDeformable(\"%s\", true); 를 먼저 하십시오", o->id, o->id);
    softBox(o); return o;
}
static void boneScale(Obj *o, double *k) {   /* 단위 → 상자 단위 (축마다) */
    Soft *s = o->soft; double sc[3] = {o->scale[0], o->scale[1], o->m3 ? o->m3->sz : 1};
    for (int a = 0; a < 3; a++) { double v = fabs(sc[a]) > 1e-9 ? fabs(sc[a]) : 1; k[a] = 1 / (v * (s->dim == 3 ? s->ext[a] : 1)); }
}
static double *vulAt(Node *c, Node *pa, Env *env, const char *id, int make); static int membSelf(Node *c, const char *in, double f);
static int wakCall(Node *c, Env *env, const char *n) {
    if (ARCADE && (IS("setVunerable") || IS("setVulnerable") || IS("setDebrisLife") || IS("setDebrisCollide"))) return arcSkip(c, n);   /* 파열 (취약점 · 떨어진 조각) 만을 위한 명령 */
    if (IS("setMembrane")) { needObj(c); setMembrane(c, env); return S_OK; }
    if (IS("setAdvMate")) {   /* wak.setAdvMate("머티리얼", 파열 bit, [장력 한계, 촘촘함, 연결부 수]) */
        PhysMat *t = matOf(c, env, 0); int on = evn(c->args.v[1], env) != 0;
        Value L = ev(c->args.v[2], env); Node *a = c->args.v[2]; double w[3];
        if (L.k != V_LIST || (L.u.l->n != 3 && L.u.l->n != 4)) { v_free(&L); RT(a, "셋째 칸은 [장력 한계, 촘촘함, 연결부 수(, 압축 한계)] 입니다"); }
        int nL = L.u.l->n; double cm = -1;
        if (nL == 4) { Value x = L.u.l->items[3]; if (x.k != V_NUM || !(x.u.n >= 0 && x.u.n < 1)) { v_free(&L); RT(a, "압축 한계는 0 ~ 1 미만입니다 (원래 길이의 몇 배까지 눌리는지 · 0 = 없음)"); } cm = x.u.n; }
        for (int q = 0; q < 3; q++) { Value x = L.u.l->items[q]; if (x.k != V_NUM || !isfinite(x.u.n)) { v_free(&L); RT(a, "[장력 한계, 촘촘함, 연결부 수] 의 %d번째가 수가 아닙니다", q + 1); } w[q] = x.u.n; }
        v_free(&L);
        if (!(w[0] > 1)) RT(a, "장력 한계는 1 보다 큽니다 (원래 길이의 몇 배까지 늘어나면 끊어지는지 · 받은 값: %g)", w[0]);
        if (!(w[1] >= 0 && w[1] <= 64)) RT(a, "촘촘함은 0 ~ 64 입니다 (단위 길이당 격자 점 · 0 = 기본 · 받은 값: %g)", w[1]);
        int cn = (int)w[2]; if (w[2] != cn || (cn && cn != 4 && cn != 6 && cn != 8 && cn != 18 && cn != 26)) RT(a, "연결부 수는 0 (기본) · 4 · 6 · 8 (고무막) · 6 · 18 · 26 (말랑한 몸) 입니다 (받은 값: %g)", w[2]);
        t->adv = 1; t->rup = on; t->alim = w[0]; t->aden = w[1]; t->acon = cn; t->acmp = cm; return S_OK;
    }
    if (IS("setDebrisLife") || IS("setDebrisCollide")) {   /* wak.setDebrisLife("id", ms) — 떨어져 나간 조각이 사라지기까지 (0 = 그대로 둠) · wak.setDebrisCollide("id", bit) — 그 조각이 부딪히는지 (기본 1) */
        Obj *o = objOf(idArg(c, 0, env), c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (!o->soft || o->soft->dim != 3) RT(c, "'%s' 은(는) 말랑한 3D 몸이 아닙니다 (먼저 다섯째 칸이 있는 머티리얼을 setObjMaterialAs 로 입히십시오)", o->id);
        if (IS("setDebrisCollide")) { o->soft->dnocol = evn(c->args.v[1], env) == 0; return S_OK; }
        double ms = numArg(c->args.v[1], env); if (!(ms >= 0) || !isfinite(ms)) RT(c->args.v[1], "시간은 0 이상의 ms 입니다 (0 = 사라지지 않음 · 받은 값: %g)", ms);
        o->soft->dlife = ms; return S_OK;
    }
    if (IS("setSelfResist")) {   /* wak.setSelfResist("id", Force) — 물체 전체의 Force 한계 (연결부가 이보다 큰 힘을 받으면 끊어짐 · 자기 무게를 못 이기면 스스로 찢어짐 · 0 = 없음) */
        const char *in = jb_in(idArg(c, 0, env)); double f = numArg(c->args.v[1], env); if (!(f >= 0) || !isfinite(f)) RT(c->args.v[1], "Force 는 0 이상입니다 (0 = 한계 없음 · 받은 값: %g)", f);
        if (membSelf(c, in, f)) return S_OK;
        Obj *o = objOf(in, c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (!o->soft || o->soft->dim != 3) RT(c, "'%s' 은(는) 고무막도 말랑한 3D 몸도 아닙니다", o->id);
        Soft *s = o->soft; s->selfRes = f; s->inv = f == 0;   /* 0 = 불변 강체 (찢어지지도 찌그러지지도 않음 · 0.9.3c notes · 사용자: 「0이면 강체로 불변성 강체 됨」) */
        if (s->inv) { s->rigid = 1; softRigid(o); }
        else if (s->rigid && !s->mrig) { s->rigid = 0; if (s->want && !s->deform && !s->sb && o->m3 && o->m3->body && !o->m3->btrig) sbOn(o); }
        redraw(); return S_OK;
    }
    if (IS("setVunerable") || IS("setVulnerable")) {   /* wak.setVunerable([x, y, z], Force, "id") — 취약점: 그 점에 붙은 연결부의 Force 한계 (유독 작은 한계) */
        char *id = strArg(c->args.v[2], env); double *v = vulAt(c, c->args.v[0], env, id, 1); free(id);
        double f = evn(c->args.v[1], env); if (!(f >= 0) || !isfinite(f)) RT(c->args.v[1], "Force 는 0 이상입니다 (0 = 취약점 없음 · 받은 값: %g)", f);
        *v = f; return S_OK;
    }
    if (IS("setDeformable")) { Obj *o = objOf(idArg(c, 0, env), c); wakDeform(o, evn(c->args.v[1], env) != 0, c); return S_OK; }   /* wak.setDeformable("id", bit) */
    if (IS("addBone")) {   /* wak.addBone("id", [x, y(, z)], 반지름) — 오브젝트 가운데에서 (돌리기 전) 그 자리에 뼈 · 반지름 안의 꼭짓점이 따라감 */
        Obj *o = boneObj(c, env); Soft *s = o->soft; double p[3] = {0, 0, 0}, k[3], R = numArg(c->args.v[2], env);
        if (s->dim == 3) mat13(c->args.v[1], env, p); else mat12(c->args.v[1], env, p);
        if (!(R > 0) || !isfinite(R)) RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", R);
        if (s->nb >= SOFT_BONES) RT(c, "뼈는 오브젝트마다 %d 개까지입니다", SOFT_BONES);
        boneScale(o, k); int b = s->nb++;
        for (int a = 0; a < 3; a++) { s->bq[b][a] = a < s->dim ? p[a] * k[a] + 0.5 : 0.5; s->brad[b][a] = R * k[a]; s->bu[b][a] = s->bvb[b][a] = s->brr[b][a] = 0; }   /* 2D: 상자 = 가운데 0 ± 0.5 */
        if (s->dim == 3) for (int a = 0; a < 3; a++) { double sc = a == 0 ? o->scale[0] : a == 1 ? o->scale[1] : o->m3->sz; sc = fabs(sc) > 1e-9 ? sc : 1; s->bq[b][a] = (p[a] / sc - s->lo[a]) / s->ext[a]; }
        s->shaped = 1; return S_OK;
    }
    if (IS("moveBone")) {   /* wak.moveBone("id", 번호, [dx, dy(, dz)]) — 그 뼈의 쉬는 자리를 원래 자리에서 이만큼 옮김 (단위 · 돌리기 전 · 용수철로 따라감) */
        Obj *o = boneObj(c, env); Soft *s = o->soft; double n = numArg(c->args.v[1], env), p[3] = {0, 0, 0}, k[3];
        if (n != floor(n) || n < 1 || n > s->nb) RT(c->args.v[1], "뼈 번호는 1 ~ %d 입니다 (addBone 한 차례 · 받은 값: %g)", s->nb, n);
        if (s->dim == 3) mat13(c->args.v[2], env, p); else mat12(c->args.v[2], env, p);
        boneScale(o, k); int b = (int)n - 1; for (int a = 0; a < s->dim; a++) s->brr[b][a] = (float)(p[a] * k[a]);
        s->shaped = 1; s->idle = 0; redraw(); return S_OK;
    }
    if (IS("clearBones")) { Obj *o = boneObj(c, env); o->soft->nb = 0; o->soft->idle = 0; redraw(); return S_OK; }
    if (IS("setSoftBody") || IS("setSquashable")) { Obj *o = objOf(idArg(c, 0, env), c); wakSet(o, evn(c->args.v[1], env) != 0, IS("setSquashable"), c); return S_OK; }   /* wak.setSoftBody("id", bit) · wak.setSquashable("id", bit) */
    if (IS("poke") && c->args.n >= 1) {   /* 고무막 · 소프트바디 누르기 */
        const char *pid = jb_in(idArg(c, 0, env)); Obj *po = obj_get(pid); if (po && po->kind == OK_F3D && po->m3) { pid = po->m3->owner; po = obj_get(pid); }
        if (membOf(pid) || (po && po->soft && po->soft->sb)) {
            double p[3] = {0, 0, 0}, f = numArg(c->args.v[2], env); mat13(c->args.v[1], env, p);
            if (!isfinite(f) || f < 0) RT(c->args.v[2], "힘은 0 이상입니다");
            if (membOf(pid)) wakPokeMemb(pid, p, f); else wakPokeSB(po, p, f);
            return S_OK;
        }
    }
    if (IS("poke")) {   /* wak.poke("id", [x, y(, z)], 힘) — 그 자리를 꾹 누름 (오브젝트 가운데 쪽으로 · 힘 = 단위/초) */
        Obj *o = objOf(idArg(c, 0, env), c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (!o->soft) RT(c, "'%s' 은(는) 말랑하지 않습니다 — 다섯째 칸이 있는 머티리얼을 setObjMaterialAs 로 입히십시오 (col 또는 jook.setMaterial(\"id\", 마찰, 밀도, 반발, [분할, 블렌딩, 강성, 감쇠]))", o->id);
        double p[3] = {0, 0, 0}, f = numArg(c->args.v[2], env);
        if (o->soft->dim == 3) mat13(c->args.v[1], env, p); else mat12(c->args.v[1], env, p);
        if (!isfinite(f) || f < 0) RT(c->args.v[2], "힘은 0 이상입니다");
        double ctr[3] = {o->pos[0], o->pos[1], o->m3 ? o->m3->z : 0}, d[3]; for (int a = 0; a < 3; a++) d[a] = ctr[a] - p[a];
        if (o->soft->dim == 2) d[2] = 0;
        double L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (L < 1e-9) { d[0] = 0; d[1] = -1; d[2] = 0; L = 1; }
        for (int a = 0; a < 3; a++) d[a] /= L;
        softHit(o, d, f, p); return S_OK;
    }
    RT(c, "wakppuBall 에 '%s' 명령어가 없습니다", c->name); return S_OK;
}
static int JOOK_ROT, JOOK_HID = 1; int gfx_jook_rot(void) { return JOOK_ROT; }
int BOX_VIS; static int boxOn; static double boxGrav = 1, boxLast;
#define BOX_G 9.8
/* 돌림 행렬 (render.c 와 같은 차례: 크기 → Z → X → Y) · 세계 = R × 모델 · R[행 * 3 + 열] */
static void rotMat(const double *rot, double *R) {
    double x = rot[0] * D2R, y = rot[1] * D2R, z = rot[2] * D2R, cx = cos(x), sx = sin(x), cy = cos(y), sy = sin(y), cz = cos(z), sz = sin(z);
    double A[9] = {cy, sy * sx, sy * cx, 0, cx, -sx, -sy, cy * sx, cy * cx}, Z[9] = {cz, -sz, 0, sz, cz, 0, 0, 0, 1};
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) R[i * 3 + j] = A[i * 3] * Z[j] + A[i * 3 + 1] * Z[3 + j] + A[i * 3 + 2] * Z[6 + j];
}
static void rotEul(const double *R, double *rot) {   /* R = Ry · Rx · Rz 를 각도 (도) 로 */
    double sx = -R[5]; if (sx > 1) sx = 1; if (sx < -1) sx = -1;
    if (fabs(sx) < 0.999999) { rot[0] = asin(sx) / D2R; rot[1] = atan2(R[2], R[8]) / D2R; rot[2] = atan2(R[3], R[4]) / D2R; }
    else { rot[0] = (sx > 0 ? 90 : -90); rot[2] = 0; rot[1] = atan2(-R[6], R[0]) / D2R; }
}
static void mvR(const double *R, const double *v, double *o) { for (int i = 0; i < 3; i++) o[i] = R[i * 3] * v[0] + R[i * 3 + 1] * v[1] + R[i * 3 + 2] * v[2]; }
static void mvRT(const double *R, const double *v, double *o) { for (int i = 0; i < 3; i++) o[i] = R[i] * v[0] + R[3 + i] * v[1] + R[6 + i] * v[2]; }
/* ---- (0.9.6b) 묶음 (jook.groupizeObj(…) as ("id")) — 복합 강체 ----
 *   묶음 = 모델 없는 3D 오브젝트 (body 3) · 자리 = 무게 중심 · rot = 묶음의 돌림 · bvel · bw = 묶음 전체의 속도 · 각속도
 *   부분 (상자 · 공 · 하위 묶음) 은 묶음 틀 안의 자리 l · 돌림 Q 를 지키며 따라감 (grpSync) · 충돌은 부분 모양 그대로 · 같은 묶음의 부분끼리는 부딪히지 않음
 *   질량 = 부분 질량의 합 · 무게 중심 = 질량 가중 평균 · 관성 = 부분 관성 + 평행축 정리 · 하나라도 고정 (setAnchor · 모델 없음) 이면 묶음 전체가 고정 */
typedef struct JGrp { int n; Obj **ch; double (*l)[3], (*Q)[9]; double ms, gf, I[9], Il[9]; int uanch; } JGrp;
static Obj *grpTop(Obj *o) { while (o->m3->gpar) o = o->m3->gpar; return o; }
static M3 *dm(Obj *o) { return o->m3->gpar ? grpTop(o)->m3 : o->m3; }   /* 속도 · 각속도를 가진 몸 (묶인 부분 = 맨 위 묶음) */
static double bodyMass0(const M3 *m) { return m->bmass > 0 ? m->bmass : (m->bdens > 0 ? m->bdens : 1) * (m->body == 2 ? 4.18879 * m->brad * m->brad * m->brad : m->bsize[0] * m->bsize[1] * m->bsize[2]); }
static void grpMove(Obj *g, const double *d) {
    g->pos[0] += d[0]; g->pos[1] += d[1]; g->m3->z += d[2]; JGrp *G = g->m3->grp;
    for (int i = 0; i < G->n; i++) { Obj *c = G->ch[i]; if (c->m3->grp) grpMove(c, d); else { c->pos[0] += d[0]; c->pos[1] += d[1]; c->m3->z += d[2]; } }
}
static void bodyR(Obj *o, double *R) { if (o->m3->brot) rotMat(o->m3->rot, R); else { static const double I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; memcpy(R, I, sizeof I); } }
static void bodyC(Obj *o, double *c) {
    double d[3]; if (o->m3->brot) { double R[9]; rotMat(o->m3->rot, R); mvR(R, o->m3->boff, d); } else memcpy(d, o->m3->boff, sizeof d);
    c[0] = o->pos[0] + d[0]; c[1] = o->pos[1] + d[1]; c[2] = o->m3->z + d[2];
}
static void bodyC(Obj *o, double *c);
static void bodyMid(Obj *a, Obj *b, double *p) { double x[3], y[3]; bodyC(a, x); bodyC(b, y); for (int q = 0; q < 3; q++) p[q] = (x[q] + y[q]) / 2; }
static void bodyCom0(Obj *o, double *c) {   /* 무게 중심 (세계) = 몸 가운데 + R × bcom */
    bodyC(o, c); if (!o->m3->brot) return;
    double R[9], d[3]; rotMat(o->m3->rot, R); mvR(R, o->m3->bcom, d); for (int q = 0; q < 3; q++) c[q] += d[q];
}
static void bodyCom(Obj *o, double *c) { if (o->m3->gpar || o->m3->body == 3) { Obj *t = grpTop(o); c[0] = t->pos[0]; c[1] = t->pos[1]; c[2] = t->m3->z; return; } bodyCom0(o, c); }
static void bodyMove(Obj *o, const double *d) { if (o->m3->gpar || o->m3->body == 3) { grpMove(grpTop(o), d); return; } o->pos[0] += d[0]; o->pos[1] += d[1]; o->m3->z += d[2]; }
static double bodyInvM(Obj *o) {
    if (o->m3->gpar) o = grpTop(o);
    M3 *m = o->m3; if (m->body == 3) return m->banch || !m->grp || !(m->grp->ms > 1e-12) ? 0 : 1 / m->grp->ms;
    if (m->banch || m->bkin || !m->model) return 0;
    double ms = bodyMass0(m);
    return ms > 1e-12 ? 1 / ms : 1e12;
}
/* a 에서 b 쪽 방향 n · 겹친 깊이 — 겹치면 1 */
static int bodyHit(Obj *a, Obj *b, double *n, double *depth) {
    double ca[3], cb[3]; bodyC(a, ca); bodyC(b, cb);
    M3 *A = a->m3, *B = b->m3; int flip = 0;
    if (A->body == 1 && B->body == 2) { Obj *t = a; a = b; b = t; M3 *u = A; A = B; B = u; double w[3]; memcpy(w, ca, sizeof w); memcpy(ca, cb, sizeof w); memcpy(cb, w, sizeof w); flip = 1; }
    if (A->body == 1 && B->body == 1) {   /* 상자 · 상자: 가장 적게 겹친 축으로 */
        double best = 1e300; int ax = -1;
        for (int q = 0; q < 3; q++) { double d = cb[q] - ca[q], o = (A->bsize[q] + B->bsize[q]) / 2 - fabs(d); if (o <= 0) return 0; if (o < best) { best = o; ax = q; } }
        n[0] = n[1] = n[2] = 0; n[ax] = cb[ax] >= ca[ax] ? 1 : -1; *depth = best;
    } else if (A->body == 2 && B->body == 2) {   /* 공 · 공 */
        double d[3] = {cb[0] - ca[0], cb[1] - ca[1], cb[2] - ca[2]}, L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), o = A->brad + B->brad - L;
        if (o <= 0) return 0;
        if (L < 1e-9) { n[0] = 0; n[1] = 1; n[2] = 0; } else for (int q = 0; q < 3; q++) n[q] = d[q] / L;
        *depth = o;
    } else {   /* 공 (a) · 상자 (b): 상자에서 공 가운데에 가장 가까운 점 */
        double q3[3], inside = 1; for (int q = 0; q < 3; q++) { double h = B->bsize[q] / 2, lo = cb[q] - h, hi = cb[q] + h; q3[q] = fmax(lo, fmin(hi, ca[q])); if (ca[q] < lo || ca[q] > hi) inside = 0; }
        if (!inside) {
            double d[3] = {q3[0] - ca[0], q3[1] - ca[1], q3[2] - ca[2]}, L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (L >= A->brad || L < 1e-12) return 0;
            for (int q = 0; q < 3; q++) n[q] = d[q] / L; *depth = A->brad - L;
        } else {   /* 가운데가 상자 안: 가장 가까운 면 쪽으로 */
            double best = 1e300; int ax = 0, sg = 1;
            for (int q = 0; q < 3; q++) { double h = B->bsize[q] / 2, dl = ca[q] - (cb[q] - h), dh = (cb[q] + h) - ca[q]; if (dl < best) { best = dl; ax = q; sg = 1; } if (dh < best) { best = dh; ax = q; sg = -1; } }
            n[0] = n[1] = n[2] = 0; n[ax] = sg; *depth = best + A->brad;
        }
    }
    if (flip) for (int q = 0; q < 3; q++) n[q] = -n[q];
    return 1;
}
static void hitPair3(Obj *a, Obj *b, const double *p) { hitAdd(a, boxN, b->id, p[0], p[1], p[2]); hitAdd(b, boxN, a->id, p[0], p[1], p[2]); }
static void bodyCp(Obj *a, Obj *b, const double *n, double dep, double *p) {   /* 접점 (collidedPointX/Y/Z): 공은 겉 (겹친 깊이의 가운데) · 상자 · 상자는 겹친 상자의 가운데 */
    double ca[3], cb[3]; bodyC(a, ca); bodyC(b, cb); M3 *A = a->m3, *B = b->m3;
    for (int q = 0; q < 3; q++) {
        if (A->body == 2) p[q] = ca[q] + n[q] * (A->brad - dep / 2);
        else if (B->body == 2) p[q] = cb[q] - n[q] * (B->brad - dep / 2);
        else p[q] = (fmax(ca[q] - A->bsize[q] / 2, cb[q] - B->bsize[q] / 2) + fmin(ca[q] + A->bsize[q] / 2, cb[q] + B->bsize[q] / 2)) / 2;
    }
}
/* KefRame: 애니메이션이 움직이는 리그 (묶음 맨 위) — 움직이는 다른 몸과는 밀기만 함 (밀려나지 않음) · 고정된 몸에 닿으면 리그 전체 (부모) 가 끌려감 */
static Obj *KDRV[64]; static int nKDRV;
static int kefDriven(Obj *o) { if (!nKDRV) return 0; if (o->m3 && o->m3->gpar) o = grpTop(o); for (int i = 0; i < nKDRV; i++) if (KDRV[i] == o) return 1; return 0; }
static void kefMass(Obj *a, Obj *b, double *ia, double *ib) {
    if (!nKDRV || *ia <= 0 || *ib <= 0) return; int da = kefDriven(a), db = kefDriven(b);
    if (da && !db) *ia = 0; else if (db && !da) *ib = 0;
}
static void bodyResolve(Obj *a, Obj *b, double h) {
    double n[3], dep; if (!bodyHit(a, b, n, &dep)) return;
    double ia = bodyInvM(a), ib = bodyInvM(b), s; kefMass(a, b, &ia, &ib); s = ia + ib;
    a->m3->bcolN = boxN; a->m3->bcolWith = b->id; b->m3->bcolN = boxN; b->m3->bcolWith = a->id;
    { double p[3]; bodyCp(a, b, n, dep, p); hitPair3(a, b, p); }
    if (s <= 0) return;
    double da[3], db[3]; for (int q = 0; q < 3; q++) { da[q] = -n[q] * dep * ia / s; db[q] = n[q] * dep * ib / s; }
    bodyMove(a, da); bodyMove(b, db);
    double *va = dm(a)->bvel, *vb = dm(b)->bvel, vn = (vb[0] - va[0]) * n[0] + (vb[1] - va[1]) * n[1] + (vb[2] - va[2]) * n[2];
    if (vn >= 0) return;
    double e = fmax(a->m3->be, b->m3->be); if (-vn < BOX_G * fabs(boxGrav) * h * 4 + 0.05) e = 0;
    else if (a->soft || b->soft) { double na[3] = {-n[0], -n[1], -n[2]}, p[3]; bodyMid(a, b, p); softHit(a, na, -vn, p); softHit(b, n, -vn, p); }   /* 아주 느린 부딪힘 (놓여 있음) 은 튀지 않음 */
    double j = -(1 + e) * vn / s; for (int q = 0; q < 3; q++) { va[q] -= j * ia * n[q]; vb[q] += j * ib * n[q]; }
    /* 마찰 (쿨롱): 미끄러지는 방향 (접선) 의 속도를 줄이는 충격량 · 크기는 마찰계수 × 수직 충격량까지 · 두 몸의 마찰계수는 기하 평균 */
    double fa = a->m3->bfricSet ? a->m3->bfric : 0.5, fb = b->m3->bfricSet ? b->m3->bfric : 0.5, mu = sqrt(fa * fb);
    if (mu > 0) {
        double rv[3] = {vb[0] - va[0], vb[1] - va[1], vb[2] - va[2]}, rn = rv[0] * n[0] + rv[1] * n[1] + rv[2] * n[2], t[3] = {rv[0] - rn * n[0], rv[1] - rn * n[1], rv[2] - rn * n[2]};
        double tl = sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        if (tl > 1e-9) { double jt = fmin(tl / s, mu * j); for (int q = 0; q < 3; q++) { double d = t[q] / tl * jt; va[q] += d * ia; vb[q] -= d * ib; } }
    }
}
/* ---- 회전 물리 (jook.enableColRot(true) 일 때 모든 몸) ----
 *   관성 = 고른 상자 m(h² + d²)/12 … · 공 2/5 m r² + 무게 중심이 벗어난 만큼 m|c|² (각 축에 똑같이 · 근사) · 세계 관성의 역 = R · diag(1/I) · Rᵀ
 *   접점: 상자 · 상자 = 분리축 15 개로 겹침이 가장 작은 축 (법선) + 서로의 안에 들어간 꼭짓점들 (모서리끼리만 닿으면 두 상자에서 가장 가까운 점의 가운데 하나 — 근사)
 *         공 · 상자 = 상자 좌표에서 가장 가까운 점 · 공 · 공 = 가운데를 잇는 선 */
static void bodyIinv(Obj *o, double im, const double *R, double *Iw) {   /* Iw = 세계 관성의 역 (3×3) · 안 돌면 0 */
    memset(Iw, 0, sizeof(double) * 9); M3 *m = o->m3;
    if (m->gpar || m->body == 3) {   /* 묶음: R · Il · Rᵀ (Il = 묶음 틀의 관성의 역) */
        M3 *g = grpTop(o)->m3; if (!g->brot || im <= 0 || im >= 1e12 || !g->grp) return;
        double Rg[9], T[9]; rotMat(g->rot, Rg);
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) T[i * 3 + j] = Rg[i * 3] * g->grp->Il[j] + Rg[i * 3 + 1] * g->grp->Il[3 + j] + Rg[i * 3 + 2] * g->grp->Il[6 + j];
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Iw[i * 3 + j] = T[i * 3] * Rg[j * 3] + T[i * 3 + 1] * Rg[j * 3 + 1] + T[i * 3 + 2] * Rg[j * 3 + 2];
        (void)R; return;
    }
    if (!m->brot || im <= 0 || im >= 1e12) return;
    double ms = 1 / im, c2 = m->bcom[0] * m->bcom[0] + m->bcom[1] * m->bcom[1] + m->bcom[2] * m->bcom[2], I[3];
    if (m->body == 2) I[0] = I[1] = I[2] = 0.4 * ms * m->brad * m->brad;
    else { double w = m->bsize[0], h = m->bsize[1], d = m->bsize[2]; I[0] = ms * (h * h + d * d) / 12; I[1] = ms * (w * w + d * d) / 12; I[2] = ms * (w * w + h * h) / 12; }
    for (int q = 0; q < 3; q++) I[q] = 1 / (I[q] + ms * c2 + 1e-12);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Iw[i * 3 + j] = R[i * 3] * I[0] * R[j * 3] + R[i * 3 + 1] * I[1] * R[j * 3 + 1] + R[i * 3 + 2] * I[2] * R[j * 3 + 2];
}
static void cross3(const double *a, const double *b, double *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static double dot3g(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static int inBox(const double *p, const double *C, const double *R, const double *h, double eps) {
    double d[3] = {p[0] - C[0], p[1] - C[1], p[2] - C[2]}, l[3]; mvRT(R, d, l);
    return fabs(l[0]) <= h[0] + eps && fabs(l[1]) <= h[1] + eps && fabs(l[2]) <= h[2] + eps;
}
static void boxClamp(const double *p, const double *C, const double *R, const double *h, double *o) {
    double d[3] = {p[0] - C[0], p[1] - C[1], p[2] - C[2]}, l[3], w[3]; mvRT(R, d, l);
    for (int q = 0; q < 3; q++) l[q] = fmax(-h[q], fmin(h[q], l[q]));
    mvR(R, l, w); for (int q = 0; q < 3; q++) o[q] = C[q] + w[q];
}
/* n = a 에서 b 쪽 · 접점 pts (최대 16) */
static int bodyContacts(Obj *a, Obj *b, double *n, double *dep, double (*pts)[3], double *pd) {
    M3 *A = a->m3, *B = b->m3; double ca[3], cb[3], Ra[9], Rb[9]; bodyC(a, ca); bodyC(b, cb); bodyR(a, Ra); bodyR(b, Rb);
    if (A->body == 2 && B->body == 2) {
        double d[3] = {cb[0] - ca[0], cb[1] - ca[1], cb[2] - ca[2]}, L = sqrt(dot3g(d, d)), o = A->brad + B->brad - L; if (o <= 0) return 0;
        if (L < 1e-9) { n[0] = 0; n[1] = 1; n[2] = 0; } else for (int q = 0; q < 3; q++) n[q] = d[q] / L;
        *dep = o; pd[0] = o; for (int q = 0; q < 3; q++) pts[0][q] = ca[q] + n[q] * (A->brad - o / 2); return 1;
    }
    if (A->body == 2 || B->body == 2) {   /* 공 · 상자 */
        int flip = A->body == 1; M3 *S = flip ? B : A, *X = flip ? A : B; double *cs = flip ? cb : ca, *cx = flip ? ca : cb, *Rx = flip ? Ra : Rb, h[3] = {X->bsize[0] / 2, X->bsize[1] / 2, X->bsize[2] / 2};
        double d[3] = {cs[0] - cx[0], cs[1] - cx[1], cs[2] - cx[2]}, l[3], q3[3]; mvRT(Rx, d, l); int inside = 1;
        for (int q = 0; q < 3; q++) { q3[q] = fmax(-h[q], fmin(h[q], l[q])); if (q3[q] != l[q]) inside = 0; }
        double nl[3];
        if (!inside) { double e[3] = {q3[0] - l[0], q3[1] - l[1], q3[2] - l[2]}, L = sqrt(dot3g(e, e)); if (L >= S->brad || L < 1e-12) return 0; for (int q = 0; q < 3; q++) nl[q] = e[q] / L; *dep = S->brad - L; }
        else { double best = 1e300; int ax = 0, sg = 1; for (int q = 0; q < 3; q++) { double dl = l[q] + h[q], dh = h[q] - l[q]; if (dl < best) { best = dl; ax = q; sg = 1; } if (dh < best) { best = dh; ax = q; sg = -1; } } nl[0] = nl[1] = nl[2] = 0; nl[ax] = sg; *dep = best + S->brad; q3[ax] = sg > 0 ? -h[ax] : h[ax]; }
        mvR(Rx, nl, n); double w[3]; mvR(Rx, q3, w); for (int q = 0; q < 3; q++) pts[0][q] = cx[q] + w[q];   /* n = 공에서 상자 쪽 */
        if (flip) for (int q = 0; q < 3; q++) n[q] = -n[q];
        pd[0] = *dep; return 1;
    }
    double ha[3] = {A->bsize[0] / 2, A->bsize[1] / 2, A->bsize[2] / 2}, hb[3] = {B->bsize[0] / 2, B->bsize[1] / 2, B->bsize[2] / 2}, d[3] = {cb[0] - ca[0], cb[1] - ca[1], cb[2] - ca[2]};
    double ax[15][3]; int na = 0;
    for (int i = 0; i < 3; i++) { ax[na][0] = Ra[i]; ax[na][1] = Ra[3 + i]; ax[na][2] = Ra[6 + i]; na++; }
    for (int i = 0; i < 3; i++) { ax[na][0] = Rb[i]; ax[na][1] = Rb[3 + i]; ax[na][2] = Rb[6 + i]; na++; }
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { cross3(ax[i], ax[3 + j], ax[na]); double L = sqrt(dot3g(ax[na], ax[na])); if (L < 1e-6) continue; for (int q = 0; q < 3; q++) ax[na][q] /= L; na++; }
    double best = 1e300; int bi = -1;
    for (int k = 0; k < na; k++) {
        double ra = 0, rb = 0; for (int q = 0; q < 3; q++) { ra += ha[q] * fabs(ax[q][0] * ax[k][0] + ax[q][1] * ax[k][1] + ax[q][2] * ax[k][2]); rb += hb[q] * fabs(ax[3 + q][0] * ax[k][0] + ax[3 + q][1] * ax[k][1] + ax[3 + q][2] * ax[k][2]); }
        double dd = dot3g(d, ax[k]), ov = ra + rb - fabs(dd); if (ov <= 0) return 0;
        if (k >= 6 ? ov < best * 0.95 - 1e-6 : ov < best) { best = ov; bi = k; }
    }
    double sg = dot3g(d, ax[bi]) < 0 ? -1 : 1; for (int q = 0; q < 3; q++) n[q] = ax[bi][q] * sg; *dep = best;
    int np = 0;
    if (bi < 6) {   /* 면 접촉: 기준 면 (겹침이 가장 작은 면) 에 상대 상자의 마주 보는 면 (사각형) 을 기준 면의 네 옆면으로 자르고, 기준 면 안쪽에 들어간 점이 접점 */
        int ra_ = bi < 3; double *Cr = ra_ ? ca : cb, *Rr = ra_ ? Ra : Rb, *hr = ra_ ? ha : hb, *Ci = ra_ ? cb : ca, *Ri = ra_ ? Rb : Ra, *hi = ra_ ? hb : ha;
        int ax = bi % 3; double nf[3]; for (int q = 0; q < 3; q++) nf[q] = ra_ ? n[q] : -n[q];   /* 기준 → 상대 */
        double nl[3]; mvRT(Rr, nf, nl); double sgr = nl[ax] < 0 ? -1 : 1;
        double ni[3]; mvRT(Ri, nf, ni); int fa = 0; for (int q = 1; q < 3; q++) if (fabs(ni[q]) > fabs(ni[fa])) fa = q;
        double sgi = ni[fa] > 0 ? -1 : 1; int u = (fa + 1) % 3, v = (fa + 2) % 3;
        double poly[16][3], tmp[16][3]; int pn = 4;
        for (int k = 0; k < 4; k++) {   /* 상대 면의 네 꼭짓점 → 기준 상자 좌표 */
            double l[3]; l[fa] = sgi * hi[fa]; l[u] = (k == 0 || k == 3 ? -1 : 1) * hi[u]; l[v] = (k < 2 ? -1 : 1) * hi[v];
            double w[3], d2[3]; mvR(Ri, l, w); for (int q = 0; q < 3; q++) d2[q] = Ci[q] + w[q] - Cr[q]; mvRT(Rr, d2, poly[k]);
        }
        for (int pl = 0; pl < 4 && pn; pl++) {   /* 옆면 4 개: 축 a 의 ±h */
            int a2 = (ax + 1 + pl / 2) % 3; double sg = pl % 2 ? -1 : 1, lim = hr[a2]; int m = 0;
            for (int k = 0; k < pn; k++) {
                double *P = poly[k], *Q = poly[(k + 1) % pn], dp = sg * P[a2] - lim, dq = sg * Q[a2] - lim;
                if (dp <= 0) { memcpy(tmp[m], P, sizeof(double) * 3); m++; }
                if ((dp < 0) != (dq < 0) && m < 16) { double t = dp / (dp - dq); for (int q = 0; q < 3; q++) tmp[m][q] = P[q] + (Q[q] - P[q]) * t; m++; }
            }
            pn = m; memcpy(poly, tmp, sizeof(double) * 3 * m);
        }
        for (int k = 0; k < pn && np < 16; k++) {
            if (sgr * poly[k][ax] - hr[ax] > 1e-6) continue;   /* 기준 면 바깥 = 닿지 않음 */
            double w[3]; mvR(Rr, poly[k], w); for (int q = 0; q < 3; q++) pts[np][q] = Cr[q] + w[q]; pd[np] = hr[ax] - sgr * poly[k][ax]; np++;
        }
    }
    if (!np) { double p1[3], p2[3]; boxClamp(cb, ca, Ra, ha, p1); boxClamp(ca, cb, Rb, hb, p2); for (int q = 0; q < 3; q++) pts[0][q] = (p1[q] + p2[q]) / 2; pd[0] = best; np = 1; }
    return np;
}
/* 접점 묶음 (한 쌍) — 한 단계에서 모든 쌍을 모아 겹침을 밀어낸 뒤, 속도를 모든 접점에 대해 여러 번 번갈아 품 (쌓인 상자가 서 있게) */
typedef struct {
    Obj *a, *b; int np; double n[3], ia, ib, s, Ia[9], Ib[9], mu, za[3], zb[3], zwa[3], zwb[3];
    double ra[16][3], rb[16][3], kn[16], bias[16], jn[16], jt[16][3];
} BCt;
static int bodyPrepPts(BCt *C, Obj *a, Obj *b, double h, double dep, double (*pts)[3], double *pd, int np);
static int bodyPrep(BCt *C, Obj *a, Obj *b, double h) {
    double dep, pts[16][3], pd[16]; int np = bodyContacts(a, b, C->n, &dep, pts, pd); if (!np) return 0;
    return bodyPrepPts(C, a, b, h, dep, pts, pd, np);
}
/* (0.10.1) Terra: 몸 (상자 = 꼭짓점 8 + 면 가운데 6 · 공 = 가운데 아래) 이 지형 아래로 들어간 점들 — n = 몸에서 지형 쪽 (지형 법선의 반대) */
static int terPrep(BCt *C, Obj *a, Terra *T, double h) {
    M3 *A = a->m3; double c[3], R[9], pts[16][3], pd[16], N[3] = {0, 0, 0}, dep = 0; int np = 0; bodyC(a, c); bodyR(a, R);
    if (A->body == 2) {
        double y, n[3]; if (!ter_at(T, c[0], c[2], &y, n)) return 0;
        double dist = (c[1] - y) * n[1]; if (dist >= A->brad) return 0;
        if (nCAVES && cave_skip_ter(T, c)) return 0;   /* (0.10.1) 동굴 안 · 입구 = 동굴 메쉬 몸이 맡음 */
        for (int q = 0; q < 3; q++) { pts[0][q] = c[q] - n[q] * dist; N[q] = n[q]; } pd[0] = dep = A->brad - dist; np = 1;
    } else if (A->body == 1) {
        double hs[3] = {A->bsize[0] / 2, A->bsize[1] / 2, A->bsize[2] / 2};
        for (int k = 0; k < 14; k++) {
            double l[3], w[3];
            if (k < 8) { l[0] = k & 1 ? hs[0] : -hs[0]; l[1] = k & 2 ? hs[1] : -hs[1]; l[2] = k & 4 ? hs[2] : -hs[2]; }
            else { int ax = (k - 8) / 2; l[0] = l[1] = l[2] = 0; l[ax] = (k & 1) ? hs[ax] : -hs[ax]; }
            mvR(R, l, w); double p[3] = {c[0] + w[0], c[1] + w[1], c[2] + w[2]}, y, n[3];
            if (!ter_at(T, p[0], p[2], &y, n) || p[1] >= y) continue;
            if (nCAVES && cave_skip_ter(T, p)) continue;
            double d = (y - p[1]) * n[1]; memcpy(pts[np], p, sizeof p); pd[np] = d; for (int q = 0; q < 3; q++) N[q] += n[q] * (d + 1e-6); if (d > dep) dep = d; np++;
        }
        if (!np) return 0;
        double L = sqrt(dot3g(N, N)); if (L < 1e-12) { N[0] = N[2] = 0; N[1] = 1; } else for (int q = 0; q < 3; q++) N[q] /= L;
    } else return 0;
    for (int q = 0; q < 3; q++) C->n[q] = -N[q];
    return bodyPrepPts(C, a, T->o, h, dep, pts, pd, np);
}
/* (0.10.1) 폴리곤 몸 (body 4 · 움직이지 않음) 과 움직이는 상자 · 공 */
static void polyUpd(Obj *p) { M3 *m = p->m3; double pos[3] = {p->pos[0], p->pos[1], m->z}, sc[3] = {p->scale[0], p->scale[1], m->sz}; jp_update(m->poly, pos, m->rot, sc); }
static int polyHit(Obj *a, Obj *p, double *n, double *dep, double (*pts)[3], double *pd) {
    M3 *A = a->m3; if (!p->m3->poly || (A->body != 1 && A->body != 2)) return 0;
    double c[3], R[9], hs[3] = {A->bsize[0] / 2, A->bsize[1] / 2, A->bsize[2] / 2}; bodyC(a, c); bodyR(a, R);
    return jp_contacts(p->m3->poly, A->body, c, R, hs, A->brad, n, dep, pts, pd);
}
static int polyPrep(BCt *C, Obj *a, Obj *p, double h) {
    double pts[16][3], pd[16], dep; int np = polyHit(a, p, C->n, &dep, pts, pd); if (!np) return 0;
    return bodyPrepPts(C, a, p, h, dep, pts, pd, np);
}
static int bodyPrepPts(BCt *C, Obj *a, Obj *b, double h, double dep, double (*pts)[3], double *pd, int np) {
    double ia = bodyInvM(a), ib = bodyInvM(b), s, *n = C->n; kefMass(a, b, &ia, &ib); s = ia + ib;
    a->m3->bcolN = boxN; a->m3->bcolWith = b->id; b->m3->bcolN = boxN; b->m3->bcolWith = a->id;
    { double p[3] = {0, 0, 0}; for (int k = 0; k < np; k++) for (int q = 0; q < 3; q++) p[q] += pts[k][q] / np; hitPair3(a, b, p); }   /* 접점 = 접점들의 평균 */
    if (s <= 0) return 0;
    C->a = a; C->b = b; C->np = np; C->ia = ia; C->ib = ib; C->s = s;
    double Ra[9], Rb[9]; bodyR(a, Ra); bodyR(b, Rb); bodyIinv(a, ia, Ra, C->Ia); bodyIinv(b, ib, Rb, C->Ib);
    double cd = fmax(0, dep - 0.05) * 0.8;   /* 크게 겹친 것만 바로 옮김 · 작은 겹침은 아래에서 접점마다 밀어내는 속도로 (Baumgarte · 여유 0.004) — 기울어 박힌 모서리가 스스로 펴짐 */
    double da[3], db[3]; for (int q = 0; q < 3; q++) { da[q] = -n[q] * cd * ia / s; db[q] = n[q] * cd * ib / s; }
    bodyMove(a, da); bodyMove(b, db);
    double ga[3], gb[3]; bodyCom(a, ga); bodyCom(b, gb);
    memset(C->za, 0, sizeof C->za); memset(C->zb, 0, sizeof C->zb); if (a->m3->bkin) memcpy(C->za, a->m3->bvel, sizeof C->za); if (b->m3->bkin) memcpy(C->zb, b->m3->bvel, sizeof C->zb);   /* setAnchorObj: 코드로 움직이는 몸은 그 빠르기로 밂 */ memset(C->zwa, 0, sizeof C->zwa); memset(C->zwb, 0, sizeof C->zwb);
    double *va = ia ? dm(a)->bvel : C->za, *wa = ia ? dm(a)->bw : C->zwa, *vb = ib ? dm(b)->bvel : C->zb, *wb = ib ? dm(b)->bw : C->zwb;   /* 배열이 늘면 옮겨지므로 저장하지 않음 */
    double fa = a->m3->bfricSet ? a->m3->bfric : 0.5, fb = b->m3->bfricSet ? b->m3->bfric : 0.5, e0 = fmax(a->m3->be, b->m3->be); C->mu = sqrt(fa * fb);
    if (a->soft || b->soft) {   /* wakppuBall: 무게 중심끼리 다가오던 빠르기만큼 찌그러짐 */
        double vn = (vb[0] - va[0]) * n[0] + (vb[1] - va[1]) * n[1] + (vb[2] - va[2]) * n[2];
        if (-vn > BOX_G * fabs(boxGrav) * h * 4 + 0.05) { double p[3] = {0, 0, 0}, na[3] = {-n[0], -n[1], -n[2]}; for (int k = 0; k < np; k++) for (int q = 0; q < 3; q++) p[q] += pts[k][q] / np; softHit(a, na, -vn, p); softHit(b, n, -vn, p); }
    }
    for (int k = 0; k < np; k++) {
        for (int q = 0; q < 3; q++) { double p = pts[k][q] + (da[q] * ia + db[q] * ib) / s; C->ra[k][q] = p - ga[q]; C->rb[k][q] = p - gb[q]; }
        double c1[3], c2[3], t1[3], t2[3], x1[3], x2[3]; cross3(C->ra[k], n, c1); cross3(C->rb[k], n, c2); mvR(C->Ia, c1, t1); mvR(C->Ib, c2, t2); cross3(t1, C->ra[k], x1); cross3(t2, C->rb[k], x2);
        C->kn[k] = s + dot3g(n, x1) + dot3g(n, x2);
        double u1[3], u2[3], rv[3]; cross3(wa, C->ra[k], u1); cross3(wb, C->rb[k], u2);
        for (int q = 0; q < 3; q++) rv[q] = vb[q] + u2[q] - va[q] - u1[q];
        double vn = dot3g(rv, n), e = e0; if (-vn < BOX_G * fabs(boxGrav) * h * 4 + 0.05) e = 0;   /* 음수 = 다가옴 · 아주 느리면 튀지 않음 */
        C->bias[k] = fmax(vn < 0 ? -e * vn : 0, 0.2 / h * fmax(0, pd[k] - cd - 0.004)); C->jn[k] = 0; C->jt[k][0] = C->jt[k][1] = C->jt[k][2] = 0;
    }
    return 1;
}
static void bodySolve(BCt *C) {
    double *n = C->n, s = C->s, *va = C->ia ? dm(C->a)->bvel : C->za, *wa = C->ia ? dm(C->a)->bw : C->zwa, *vb = C->ib ? dm(C->b)->bvel : C->zb, *wb = C->ib ? dm(C->b)->bw : C->zwb;
    for (int k = 0; k < C->np; k++) {
        double *ra = C->ra[k], *rb = C->rb[k], u1[3], u2[3], rv[3]; cross3(wa, ra, u1); cross3(wb, rb, u2);
        for (int q = 0; q < 3; q++) rv[q] = vb[q] + u2[q] - va[q] - u1[q];
        double vn = dot3g(rv, n), nj = fmax(C->jn[k] + (C->bias[k] - vn) / C->kn[k], 0), dj = nj - C->jn[k]; C->jn[k] = nj;
        double J[3] = {n[0] * dj, n[1] * dj, n[2] * dj};
        if (C->mu > 0) {   /* 접선 속도를 없애는 충격량 · 누적 크기 ≤ μ·jn (쿨롱) */
            double t[3] = {rv[0] - vn * n[0], rv[1] - vn * n[1], rv[2] - vn * n[2]}, tl = sqrt(dot3g(t, t));
            if (tl > 1e-9) {
                double tu[3] = {t[0] / tl, t[1] / tl, t[2] / tl}, c1[3], c2[3], t1[3], t2[3], x1[3], x2[3]; cross3(ra, tu, c1); cross3(rb, tu, c2); mvR(C->Ia, c1, t1); mvR(C->Ib, c2, t2); cross3(t1, ra, x1); cross3(t2, rb, x2);
                double kt = s + dot3g(tu, x1) + dot3g(tu, x2), nt[3], lim = C->mu * C->jn[k];
                for (int q = 0; q < 3; q++) nt[q] = C->jt[k][q] - tu[q] * tl / kt;
                double L = sqrt(dot3g(nt, nt)); if (L > lim) for (int q = 0; q < 3; q++) nt[q] *= lim / L;
                for (int q = 0; q < 3; q++) { J[q] += nt[q] - C->jt[k][q]; C->jt[k][q] = nt[q]; }
            }
        }
        double c1[3], c2[3], t1[3], t2[3]; cross3(ra, J, c1); cross3(rb, J, c2); mvR(C->Ia, c1, t1); mvR(C->Ib, c2, t2);   /* b 는 +J · a 는 −J */
        for (int q = 0; q < 3; q++) { va[q] -= J[q] * C->ia; vb[q] += J[q] * C->ib; wa[q] -= t1[q]; wb[q] += t2[q]; }
    }
}
/* 돌기: ω (rad/s · 세계) 만큼 무게 중심을 축으로 */
static void bodySpin(Obj *o, double h) {
    M3 *m = o->m3; double w = sqrt(dot3g(m->bw, m->bw)); if (w < 1e-9) return;
    double g0[3]; bodyCom(o, g0);
    double ang = w * h, k[3] = {m->bw[0] / w, m->bw[1] / w, m->bw[2] / w}, c = cos(ang), s_ = sin(ang), t = 1 - c;
    double dR[9] = {t * k[0] * k[0] + c, t * k[0] * k[1] - s_ * k[2], t * k[0] * k[2] + s_ * k[1],
                    t * k[0] * k[1] + s_ * k[2], t * k[1] * k[1] + c, t * k[1] * k[2] - s_ * k[0],
                    t * k[0] * k[2] - s_ * k[1], t * k[1] * k[2] + s_ * k[0], t * k[2] * k[2] + c}, R[9], Rn[9];
    rotMat(m->rot, R);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Rn[i * 3 + j] = dR[i * 3] * R[j] + dR[i * 3 + 1] * R[3 + j] + dR[i * 3 + 2] * R[6 + j];
    rotEul(Rn, m->rot);
    double off[3] = {m->boff[0] + m->bcom[0], m->boff[1] + m->bcom[1], m->boff[2] + m->bcom[2]}, wv[3]; rotMat(m->rot, R); mvR(R, off, wv);
    o->pos[0] = g0[0] - wv[0]; o->pos[1] = g0[1] - wv[1]; m->z = g0[2] - wv[2];
    double damp = 1 - 0.05 * h; for (int q = 0; q < 3; q++) m->bw[q] *= damp;   /* 아주 작은 감쇠 (끝없이 흔들리지 않게) */
}
/* ---- (0.9.6b) 묶음 계산 ---- */
static void m9mul(const double *A, const double *B, double *O) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) O[i * 3 + j] = A[i * 3] * B[j] + A[i * 3 + 1] * B[3 + j] + A[i * 3 + 2] * B[6 + j]; }
static void m9tmul(const double *A, const double *B, double *O) { for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) O[i * 3 + j] = A[i] * B[j] + A[3 + i] * B[3 + j] + A[6 + i] * B[6 + j]; }   /* Aᵀ · B */
static int m9inv(const double *A, double *O) {
    double d = A[0] * (A[4] * A[8] - A[5] * A[7]) - A[1] * (A[3] * A[8] - A[5] * A[6]) + A[2] * (A[3] * A[7] - A[4] * A[6]);
    if (!(fabs(d) > 1e-18)) { memset(O, 0, sizeof(double) * 9); return 0; }
    O[0] = (A[4] * A[8] - A[5] * A[7]) / d; O[1] = (A[2] * A[7] - A[1] * A[8]) / d; O[2] = (A[1] * A[5] - A[2] * A[4]) / d;
    O[3] = (A[5] * A[6] - A[3] * A[8]) / d; O[4] = (A[0] * A[8] - A[2] * A[6]) / d; O[5] = (A[2] * A[3] - A[0] * A[5]) / d;
    O[6] = (A[3] * A[7] - A[4] * A[6]) / d; O[7] = (A[1] * A[6] - A[0] * A[7]) / d; O[8] = (A[0] * A[4] - A[1] * A[3]) / d; return 1;
}
static void leafI(Obj *o, double ms, double *Iw) {   /* 부분 하나의 세계 관성 (자기 무게 중심 기준) */
    M3 *m = o->m3; double I[3], R[9];
    if (m->body == 2) I[0] = I[1] = I[2] = 0.4 * ms * m->brad * m->brad;
    else { double w = m->bsize[0], h = m->bsize[1], d = m->bsize[2]; I[0] = ms * (h * h + d * d) / 12; I[1] = ms * (w * w + d * d) / 12; I[2] = ms * (w * w + h * h) / 12; }
    bodyR(o, R);
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Iw[i * 3 + j] = R[i * 3] * I[0] * R[j * 3] + R[i * 3 + 1] * I[1] * R[j * 3 + 1] + R[i * 3 + 2] * I[2] * R[j * 3 + 2];
}
typedef struct { double ms, gm, c[3], S[9]; int anch; } GAcc;   /* S = Σ (Iᵢ + mᵢ (cᵢ·cᵢ E − cᵢcᵢᵀ)) (원점 기준 · 뒤에 무게 중심으로 옮김) */
static void grpAcc(Obj *g, GAcc *A) {
    JGrp *G = g->m3->grp;
    for (int i = 0; i < G->n; i++) {
        Obj *c = G->ch[i]; M3 *k = c->m3; if (k->grp) { grpAcc(c, A); continue; }
        double ms = bodyMass0(k), p[3], Iw[9]; bodyCom0(c, p); leafI(c, ms, Iw);
        if (k->banch || k->bkin || !k->model) A->anch = 1;
        A->ms += ms; if (k->bgrav) A->gm += ms;
        double pp = dot3g(p, p);
        for (int a = 0; a < 3; a++) { A->c[a] += ms * p[a]; for (int b = 0; b < 3; b++) A->S[a * 3 + b] += Iw[a * 3 + b] + ms * ((a == b ? pp : 0) - p[a] * p[b]); }
    }
}
/* 질량 · 무게 중심 · 관성 · 부분의 자리 (지금 세계 자리에서) — 묶음의 돌림 (rot) 은 그대로 · 자리는 새 무게 중심으로 */
static void grpCalc(Obj *g) {
    M3 *m = g->m3; JGrp *G = m->grp; GAcc A; memset(&A, 0, sizeof A); grpAcc(g, &A);
    double C[3] = {g->pos[0], g->pos[1], m->z};
    if (A.ms > 1e-12) for (int a = 0; a < 3; a++) C[a] = A.c[a] / A.ms;
    double cc = dot3g(C, C), Iw[9], R[9];
    for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) Iw[a * 3 + b] = A.S[a * 3 + b] - A.ms * ((a == b ? cc : 0) - C[a] * C[b]);   /* 평행축 정리 (원점 → 무게 중심) */
    rotMat(m->rot, R); double T[9]; m9tmul(R, Iw, T); m9mul(T, R, G->I); m9inv(G->I, G->Il);   /* 묶음 틀: Rᵀ I R */
    G->ms = A.ms; G->gf = A.ms > 1e-12 ? A.gm / A.ms : 0; m->banch = A.anch || G->uanch;
    g->pos[0] = C[0]; g->pos[1] = C[1]; m->z = C[2];
    for (int i = 0; i < G->n; i++) {
        Obj *c = G->ch[i]; double ref[3], d[3], Rc[9];
        if (c->m3->grp) { ref[0] = c->pos[0]; ref[1] = c->pos[1]; ref[2] = c->m3->z; } else bodyC(c, ref);
        for (int a = 0; a < 3; a++) d[a] = ref[a] - C[a];
        mvRT(R, d, G->l[i]); rotMat(c->m3->rot, Rc); m9tmul(R, Rc, G->Q[i]);
    }
}
static void grpCalcUp(Obj *o) { for (Obj *p = o->m3->gpar; p; p = p->m3->gpar) grpCalc(p); }
/* 부분을 묶음의 자리 · 돌림에 맞춤 */
static void grpSync(Obj *g) {
    M3 *m = g->m3; JGrp *G = m->grp; double R[9], C[3] = {g->pos[0], g->pos[1], m->z}; rotMat(m->rot, R);
    for (int i = 0; i < G->n; i++) {
        Obj *c = G->ch[i]; M3 *k = c->m3; double w[3], Rc[9], R0[9]; mvR(R, G->l[i], w); m9mul(R, G->Q[i], Rc);
        rotMat(k->rot, R0); double df = 0; for (int q = 0; q < 9; q++) df = fmax(df, fabs(R0[q] - Rc[q]));
        if (df > 1e-12) rotEul(Rc, k->rot); else memcpy(Rc, R0, sizeof Rc);   /* 안 돌았으면 각도 표기를 그대로 (angle.X 가 바뀌지 않게) */
        double ref[3] = {C[0] + w[0], C[1] + w[1], C[2] + w[2]};
        if (k->grp) { c->pos[0] = ref[0]; c->pos[1] = ref[1]; k->z = ref[2]; grpSync(c); continue; }
        double d[3]; if (k->brot) mvR(Rc, k->boff, d); else memcpy(d, k->boff, sizeof d);
        c->pos[0] = ref[0] - d[0]; c->pos[1] = ref[1] - d[1]; k->z = ref[2] - d[2];
    }
}
static void grpSpin(Obj *g, double h) {   /* bodySpin 과 같음 · 자리 = 무게 중심이라 돌리기만 */
    M3 *m = g->m3; double w = sqrt(dot3g(m->bw, m->bw)); if (w < 1e-9) return;
    double ang = w * h, k[3] = {m->bw[0] / w, m->bw[1] / w, m->bw[2] / w}, c = cos(ang), s_ = sin(ang), t = 1 - c;
    double dR[9] = {t * k[0] * k[0] + c, t * k[0] * k[1] - s_ * k[2], t * k[0] * k[2] + s_ * k[1],
                    t * k[0] * k[1] + s_ * k[2], t * k[1] * k[1] + c, t * k[1] * k[2] - s_ * k[0],
                    t * k[0] * k[2] - s_ * k[1], t * k[1] * k[2] + s_ * k[0], t * k[2] * k[2] + c}, R[9], Rn[9];
    rotMat(m->rot, R); m9mul(dR, R, Rn); rotEul(Rn, m->rot);
    double damp = 1 - 0.05 * h; for (int q = 0; q < 3; q++) m->bw[q] *= damp;
    grpSync(g);
}
static void grpChildVel(Obj *c, double *v) { if (c->m3->gpar) { Obj *t = grpTop(c); double r[3], p[3], u[3]; if (c->m3->grp) { p[0] = c->pos[0]; p[1] = c->pos[1]; p[2] = c->m3->z; } else bodyCom0(c, p); r[0] = p[0] - t->pos[0]; r[1] = p[1] - t->pos[1]; r[2] = p[2] - t->m3->z; cross3(t->m3->bw, r, u); for (int a = 0; a < 3; a++) v[a] = t->m3->bvel[a] + u[a]; } else memcpy(v, c->m3->bvel, sizeof(double) * 3); }
/* 묶음 풀기: 부분이 그 자리의 속도 (v + ω × r) · 각속도를 이어받음 · 하위 묶음은 남음 · 위 묶음이 있으면 부분이 그 위 묶음으로 들어감 */
static void grpSplit(Obj *g) {
    M3 *m = g->m3; JGrp *G = m->grp; if (!G) return; Obj *p = m->gpar;
    if (p) {
        JGrp *P = p->m3->grp; int at = -1; for (int i = 0; i < P->n; i++) if (P->ch[i] == g) at = i;
        if (at >= 0) {
            int nn = P->n - 1 + G->n; Obj **ch = jb_alloc(sizeof(Obj *) * (nn ? nn : 1)); int k = 0;
            for (int i = 0; i < P->n; i++) if (i != at) ch[k++] = P->ch[i];
            for (int i = 0; i < G->n; i++) { ch[k++] = G->ch[i]; G->ch[i]->m3->gpar = p; }
            free(P->ch); free(P->l); free(P->Q); P->ch = ch; P->n = nn; P->l = jb_alloc(sizeof(double) * 3 * (nn ? nn : 1)); P->Q = jb_alloc(sizeof(double) * 9 * (nn ? nn : 1));
            grpCalc(p); grpCalcUp(p);
        }
    } else {
        for (int i = 0; i < G->n; i++) {
            Obj *c = G->ch[i]; double v[3]; grpChildVel(c, v); c->m3->gpar = NULL;
            memcpy(c->m3->bvel, v, sizeof v); if (m->brot) memcpy(c->m3->bw, m->bw, sizeof v); else memset(c->m3->bw, 0, sizeof v);
            if (c->m3->grp) grpCalc(c);
        }
    }
    free(G->ch); free(G->l); free(G->Q); free(G); m->grp = NULL; m->gpar = NULL;
}
static void grpGone(Obj *o) {
    M3 *m = o->m3;
    if (m->grp) { grpSplit(o); return; }
    Obj *p = m->gpar; JGrp *P = p->m3->grp; m->gpar = NULL; if (!P) return;
    for (int i = 0; i < P->n; i++) if (P->ch[i] == o) { memmove(&P->ch[i], &P->ch[i + 1], sizeof(Obj *) * (P->n - 1 - i)); P->n--; break; }
    if (!P->n) { obj_delete(p->id); return; }   /* 빈 묶음은 지움 */
    grpCalc(p); grpCalcUp(p);
}
/* 부분의 속도를 묶음에서 (읽기 · 바람 · 액체가 밀기 전) */
static void grpVelOut(Obj **B, int nb) { for (int i = 0; i < nb; i++) if (B[i]->m3->gpar) { M3 *t = dm(B[i]); grpChildVel(B[i], B[i]->m3->bvel); memcpy(B[i]->m3->bw, t->bw, sizeof t->bw); } }
/* 바람 · 액체 · 기체가 부분에 준 속도 변화를 묶음으로 (운동량: mᵢ Δvᵢ / M · 각운동량은 근사로 뺌) */
static double *grpSnap(Obj **B, int nb) { double *s = NULL; for (int i = 0; i < nb; i++) if (B[i]->m3->gpar) { if (!s) s = jb_alloc(sizeof(double) * 3 * nb); memcpy(s + 3 * i, B[i]->m3->bvel, sizeof(double) * 3); } return s; }
static void grpTake(Obj **B, int nb, double *s) {
    if (!s) return;
    for (int i = 0; i < nb; i++) if (B[i]->m3->gpar) { Obj *t = grpTop(B[i]); double im = bodyInvM(t); if (im <= 0) continue; double f = bodyMass0(B[i]->m3) * im; for (int a = 0; a < 3; a++) t->m3->bvel[a] += (B[i]->m3->bvel[a] - s[3 * i + a]) * f; }
    free(s);
}
static void grpFric(Obj *g, double f) { JGrp *G = g->m3->grp; for (int i = 0; i < G->n; i++) { M3 *k = G->ch[i]->m3; if (k->grp) grpFric(G->ch[i], f); else { k->bfric = f; k->bfricSet = 1; } } }
static Obj *grpMake(Node *c, const char *gid, Obj **ch, int n) {
    camName(gid, c);
    Obj *g = obj_new(gid, OK_M3D); g->m3 = jb_calloc(sizeof(M3)); g->scale[0] = g->scale[1] = 1; g->m3->sz = 1;
    M3 *m = g->m3; m->body = 3; m->brot = JOOK_ROT; m->bgrav = 1;
    JGrp *G = jb_calloc(sizeof(JGrp)); G->n = n; G->ch = ch; G->l = jb_alloc(sizeof(double) * 3 * n); G->Q = jb_alloc(sizeof(double) * 9 * n); m->grp = G;
    /* 운동량 보존: 묶기 전 부분들의 운동량 · 각운동량 (무게 중심 기준) */
    double P[3] = {0, 0, 0}, L[3] = {0, 0, 0}, M = 0;
    for (int i = 0; i < n; i++) { ch[i]->m3->gpar = g; }
    g->pos[0] = g->pos[1] = m->z = 0; grpCalc(g);
    for (int i = 0; i < n; i++) {
        Obj *k = ch[i]; M3 *q = k->m3; double ms, p[3], Iw[9];
        if (q->grp) { ms = q->grp->ms; p[0] = k->pos[0]; p[1] = k->pos[1]; p[2] = q->z; double R[9], T[9]; rotMat(q->rot, R); m9mul(R, q->grp->I, T); for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) Iw[a * 3 + b] = T[a * 3] * R[b * 3] + T[a * 3 + 1] * R[b * 3 + 1] + T[a * 3 + 2] * R[b * 3 + 2]; }
        else { ms = bodyMass0(q); bodyCom0(k, p); leafI(k, ms, Iw); }
        double r[3] = {p[0] - g->pos[0], p[1] - g->pos[1], p[2] - m->z}, mv[3] = {ms * q->bvel[0], ms * q->bvel[1], ms * q->bvel[2]}, x[3], iw[3]; cross3(r, mv, x); mvR(Iw, q->bw, iw);
        for (int a = 0; a < 3; a++) { P[a] += mv[a]; L[a] += x[a] + (q->brot ? iw[a] : 0); } M += ms;
        memset(q->bw, 0, sizeof q->bw);
    }
    if (!m->banch && M > 1e-12) {
        for (int a = 0; a < 3; a++) m->bvel[a] = P[a] / M;
        if (m->brot) { double Iwi[9], w[3]; bodyIinv(g, 1 / M, NULL, Iwi); mvR(Iwi, L, w); memcpy(m->bw, w, sizeof w); }   /* ω = I⁻¹ L */
    }
    obj_set(g); born(g, c);
    if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
    grpVelOut(ch, n); redraw(); return g;
}
/* (0.10.1) 폴리곤 몸 붙이기 — type 0 = 뗌 · 1 = 상자/공 하나 · 2 = 여러 개 · 3 = 볼록 껍질 · 4 = 삼각형 그대로 (Terra 콜라이더 종류와 같은 번호) */
void gfx_poly_set(Obj *o, int type) {
    M3 *m = o->m3; if (!m) return;
    if (m->body == 4) { jp_free(m->poly); m->poly = NULL; m->body = 0; m->banch = 0; }
    if (type <= 0 || !m->model) return;
    const Model3 *cm = m->model->col ? m->model->col : m->model;   /* 현실적인 나무 = 줄기만 */
    m->poly = type == 4 ? jp_new_mesh(cm) : type == 3 ? jp_new_hull(cm, 64) : jp_new_parts(cm, type == 2);
    m->body = 4; m->banch = 1; m->btrig = 0; m->bvel[0] = m->bvel[1] = m->bvel[2] = 0; m->boff[0] = m->boff[1] = m->boff[2] = 0;
    polyUpd(o); for (int q = 0; q < 3; q++) m->bsize[q] = m->poly->hi[q] - m->poly->lo[q];
    if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
}
static int bodyOverlapAABB(Obj *a, Obj *b) {   /* 트리거 판정 (둘레 상자끼리) */
    double ca[3], cb[3]; bodyC(a, ca); bodyC(b, cb);
    for (int q = 0; q < 3; q++) { double ha = a->m3->body == 2 ? a->m3->brad : a->m3->bsize[q] / 2, hb = b->m3->body == 2 ? b->m3->brad : b->m3->bsize[q] / 2; if (fabs(cb[q] - ca[q]) > ha + hb) return 0; }
    return 1;
}
/* ---------- wakppuBall 3단계 — 진짜 소프트바디 · 고무막 (0.9.3c · 3D · jook 와 같은 걸음) ----------
 *   wak.setSoftBody("id", 1): 말랑한 jook 몸 (상자 · 공) 을 마디 입자로 — 모양 맞추기 (shape matching: 돌림 + 부피를 지키는 늘임) 로 원래 모양을 찾아가고
 *     입자 하나하나가 바닥 · 다른 몸 · 고무막 · 다른 소프트바디에 부딪힘 → 충돌 모양도 실제로 찌그러짐 · 모델은 그 마디 (2단계 격자) 를 따라 그려짐
 *   wak.setMembrane([x, y, z], [w, d], "id", 강성, 색): 네 변이 고정된 고무막 (격자 입자 · XPBD 길이 묶음) — 공 · 상자 · 소프트바디가 떨어지면 출렁이며 튕겨 냄
 *   jook 가 1/480 초씩 (wak 가 있을 때만) 걷고, 한 걸음마다 단단한 몸 → 입자 (위치 기반 · 서로 밀어냄: 질량 비) */
typedef struct SB { int np, nc; int (*cs)[2]; double *cl, *cll; unsigned char *ok, *lk; int *comp, ncomp, split, cdirty, big; double *kc, *kR, *kG, *kq, *krc, *kAI; int *kn; double *x, *xp, *v, *r, *r0, *ep, A0I[9]; int plas; unsigned char *surf; double pr, im, mu, bl[3], c[3], R[9], G[9], om, q[4], AqqI[9], last[3], lastV[3], vc[3], rad, hn[3]; int hit, nl, nla[3]; const char *hitId; double rn[3], vin, rN[3], rt, re; int rc; const char *rId, *rIdNow; double tsim, *bt; unsigned char *gone, *cgone; } SB;   /* tsim = 이 몸의 시뮬레이션 시간 (초) · bt = 마디가 떨어져 나온 시각 (−1 = 큰 조각) · gone = 사라진 마디 · cgone = 조각마다 */   /* rn · rc = 이 걸음에 단단한 몸과 닿은 법선 합 · vin = 이번 부딪힘의 다가온 빠르기 · rN · rId = 그 법선 · 몸 · rt = 떨어진 뒤 시간 · re = 반발계수 */   /* hn = 쉴 때 마디가 퍼진 반 크기 (몸 틀 축) · nl = 축마다 칸 수 */
typedef struct Memb { const char *id; Model3 *md; int nx, nz, np, nc; double *x, *xp, *v; int (*cs)[2]; double *cl; unsigned char *pin; double x0, z0, y0, dx, dz, pr, im, alpha, w, d;
    const char *mat; double k, P[3]; char color[8]; int conn, rup, torn, tdirty; double lim; unsigned char *ok; int *li; double *vul, selfRes; int inv; int (*t0[2])[3]; float (*u0[2])[6]; int n0[2]; } Memb;   /* mat = 입힌 머티리얼 (setAdvMate) · ok = 연결부가 살아 있음 · li = 마디마다 [오른쪽, 앞, 대각 a-d, 대각 c-e] 연결 번호 · vul = setVunerable · t0 · u0 = 처음 삼각형 (찢어지면 빼고 다시 씀) */
static Memb **MBS; static int nMBS;
static void q2m(const double *q, double *R) {
    double w = q[0], x = q[1], y = q[2], z = q[3];
    R[0] = 1 - 2 * (y * y + z * z); R[1] = 2 * (x * y - w * z); R[2] = 2 * (x * z + w * y);
    R[3] = 2 * (x * y + w * z); R[4] = 1 - 2 * (x * x + z * z); R[5] = 2 * (y * z - w * x);
    R[6] = 2 * (x * z - w * y); R[7] = 2 * (y * z + w * x); R[8] = 1 - 2 * (x * x + y * y);
}
static void m2q(const double *R, double *q) {
    double t = R[0] + R[4] + R[8];
    if (t > 0) { double s = sqrt(t + 1) * 2; q[0] = s / 4; q[1] = (R[7] - R[5]) / s; q[2] = (R[2] - R[6]) / s; q[3] = (R[3] - R[1]) / s; }
    else if (R[0] > R[4] && R[0] > R[8]) { double s = sqrt(1 + R[0] - R[4] - R[8]) * 2; q[0] = (R[7] - R[5]) / s; q[1] = s / 4; q[2] = (R[1] + R[3]) / s; q[3] = (R[2] + R[6]) / s; }
    else if (R[4] > R[8]) { double s = sqrt(1 + R[4] - R[0] - R[8]) * 2; q[0] = (R[2] - R[6]) / s; q[1] = (R[1] + R[3]) / s; q[2] = s / 4; q[3] = (R[5] + R[7]) / s; }
    else { double s = sqrt(1 + R[8] - R[0] - R[4]) * 2; q[0] = (R[3] - R[1]) / s; q[1] = (R[2] + R[6]) / s; q[2] = (R[5] + R[7]) / s; q[3] = s / 4; }
}
/* A 의 돌림 부분 (Müller 2016 · 앞 걸음의 q 에서 시작) */
static void polarQ(const double *A, double *q) {
    for (int it = 0; it < 6; it++) {
        double R[9], om[3] = {0, 0, 0}, den = 0; q2m(q, R);
        for (int j = 0; j < 3; j++) {
            double r[3] = {R[j], R[3 + j], R[6 + j]}, a[3] = {A[j], A[3 + j], A[6 + j]};
            om[0] += r[1] * a[2] - r[2] * a[1]; om[1] += r[2] * a[0] - r[0] * a[2]; om[2] += r[0] * a[1] - r[1] * a[0]; den += r[0] * a[0] + r[1] * a[1] + r[2] * a[2];
        }
        den = fabs(den) + 1e-9; for (int k = 0; k < 3; k++) om[k] /= den;
        double w = sqrt(om[0] * om[0] + om[1] * om[1] + om[2] * om[2]); if (w < 1e-9) break;
        double s = sin(w / 2) / w, d[4] = {cos(w / 2), om[0] * s, om[1] * s, om[2] * s}, n[4];
        n[0] = d[0] * q[0] - d[1] * q[1] - d[2] * q[2] - d[3] * q[3]; n[1] = d[0] * q[1] + d[1] * q[0] + d[2] * q[3] - d[3] * q[2];
        n[2] = d[0] * q[2] - d[1] * q[3] + d[2] * q[0] + d[3] * q[1]; n[3] = d[0] * q[3] + d[1] * q[2] - d[2] * q[1] + d[3] * q[0];
        double L = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2] + n[3] * n[3]); for (int k = 0; k < 4; k++) q[k] = n[k] / L;
    }
}
static double det3(const double *M) { return M[0] * (M[4] * M[8] - M[5] * M[7]) - M[1] * (M[3] * M[8] - M[5] * M[6]) + M[2] * (M[3] * M[7] - M[4] * M[6]); }
static int inv3(const double *M, double *O) {
    double d = det3(M); if (fabs(d) < 1e-14) return 0;
    O[0] = (M[4] * M[8] - M[5] * M[7]) / d; O[1] = (M[2] * M[7] - M[1] * M[8]) / d; O[2] = (M[1] * M[5] - M[2] * M[4]) / d;
    O[3] = (M[5] * M[6] - M[3] * M[8]) / d; O[4] = (M[0] * M[8] - M[2] * M[6]) / d; O[5] = (M[2] * M[3] - M[0] * M[5]) / d;
    O[6] = (M[3] * M[7] - M[4] * M[6]) / d; O[7] = (M[1] * M[6] - M[0] * M[7]) / d; O[8] = (M[0] * M[4] - M[1] * M[3]) / d; return 1;
}
static SB *sbOf(Obj *o) { return o && o->soft ? o->soft->sb : NULL; }
/* 부딪힘에서 빼는 마디: 사라진 마디 · setDebrisCollide 0 인 몸의 떨어져 나간 조각 */
static inline int sbNC(const SB *b, const Soft *s, int p) { return b->gone[p] || (s->dnocol && b->split && b->comp[p] != b->big); }
static void sbCgone(SB *b) { if (!b->cgone || !b->split) return; for (int c = 0; c < b->ncomp; c++) { int all = b->kn[c] > 0; for (int i = 0; i < b->np && all; i++) if (b->comp[i] == c && !b->gone[i]) all = 0; b->cgone[c] = all; } }
/* 떨어져 나간 조각의 수명 (setDebrisLife · 0 = 그대로 둠) · 충돌 없는 조각은 큰 조각보다 30 아래로 떨어지면 사라짐 (끝없이 떨어지며 감싸는 공이 커지는 것 막음) */
static void sbLife(SB *b, const Soft *s, double h) {
    b->tsim += h; if (!b->split || (s->dlife <= 0 && !s->dnocol)) return; int ch = 0;
    for (int p = 0; p < b->np; p++) if (!b->gone[p] && b->bt[p] >= 0 && ((s->dlife > 0 && b->tsim - b->bt[p] > s->dlife / 1000) || (s->dnocol && b->x[p * 3 + 1] < b->c[1] - 30))) { b->gone[p] = 1; ch = 1; }
    if (ch) sbCgone(b);
}
static void sbFree(Soft *s) { SB *b = s ? s->sb : NULL; if (!b) return; free(b->x); free(b->xp); free(b->v); free(b->r); free(b->r0); free(b->ep); free(b->surf); free(b->cs); free(b->cl); free(b->cll); free(b->ok); free(b->lk); free(b->bt); free(b->gone); free(b->cgone); s->cgone = NULL; free(b->comp); free(b->kc); free(b->kR); free(b->kG); free(b->kq); free(b->krc); free(b->kAI); free(b->kn); free(b); s->sb = NULL; s->comp = NULL; }
static void sbOff(Obj *o) {
    SB *b = sbOf(o); if (!b) return; M3 *m = o->m3;
    memcpy(m->bvel, b->vc, sizeof b->vc);
    if (m->brot) memcpy(m->boff, b->bl, sizeof b->bl); else mvR(b->R, b->bl, m->boff);
    sbFree(o->soft); memset(o->soft->u, 0, sizeof(float) * 3 * o->soft->nn); memset(o->soft->v, 0, sizeof(float) * 3 * o->soft->nn); o->soft->idle = 1; redraw();
}
/* 조각 (wakppuBall 파열): 살아 있는 연결부로 이어진 입자끼리 한 조각 — 조각마다 따로 모양 맞추기 (한 덩이면 예전 그대로) */
static int ufFind(int *p, int x) { while (p[x] != x) { p[x] = p[p[x]]; x = p[x]; } return x; }
static void sbComps(SB *b, Soft *s) {
    b->cdirty = 0; int np = b->np, *p = jb_alloc(sizeof(int) * np), *id = jb_alloc(sizeof(int) * np);
    for (int i = 0; i < np; i++) { p[i] = i; id[i] = -1; }
    for (int q = 0; q < b->nc; q++) if (b->ok[q]) { int a = ufFind(p, b->cs[q][0]), c = ufFind(p, b->cs[q][1]); if (a != c) p[a] = c; }
    int k = 0; for (int i = 0; i < np; i++) { int r = ufFind(p, i); if (id[r] < 0) id[r] = k++; }
    if (k == 1 && !b->split) { free(p); free(id); return; }
    int *comp = jb_alloc(sizeof(int) * np); for (int i = 0; i < np; i++) comp[i] = id[ufFind(p, i)];
    double *kq = jb_alloc(sizeof(double) * 4 * k);
    for (int i = np - 1; i >= 0; i--) memcpy(&kq[comp[i] * 4], b->split ? &b->kq[b->comp[i] * 4] : b->q, sizeof(double) * 4);   /* 새 조각은 그 입자가 있던 조각의 돌림에서 시작 */
    free(b->comp); free(b->kq); b->comp = comp; b->kq = kq; b->ncomp = k;
    b->kc = jb_realloc(b->kc, sizeof(double) * 3 * k); b->kR = jb_realloc(b->kR, sizeof(double) * 9 * k); b->kG = jb_realloc(b->kG, sizeof(double) * 9 * k);
    b->krc = jb_realloc(b->krc, sizeof(double) * 3 * k); b->kAI = jb_realloc(b->kAI, sizeof(double) * 9 * k); b->kn = jb_realloc(b->kn, sizeof(int) * k);
    memset(b->krc, 0, sizeof(double) * 3 * k); memset(b->kn, 0, sizeof(int) * k);
    for (int i = 0; i < np; i++) { int c = comp[i]; b->kn[c]++; for (int a = 0; a < 3; a++) b->krc[c * 3 + a] += b->r[i * 3 + a]; }
    for (int c = 0; c < k; c++) for (int a = 0; a < 3; a++) b->krc[c * 3 + a] /= b->kn[c];
    double *Aq = jb_calloc(sizeof(double) * 9 * k);
    for (int i = 0; i < np; i++) { int c = comp[i]; double d[3]; for (int a = 0; a < 3; a++) d[a] = b->r[i * 3 + a] - b->krc[c * 3 + a]; for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) Aq[c * 9 + a * 3 + e] += d[a] * d[e]; }
    b->big = 0; for (int c = 0; c < k; c++) { if (!inv3(&Aq[c * 9], &b->kAI[c * 9])) memset(&b->kAI[c * 9], 0, sizeof(double) * 9); if (b->kn[c] > b->kn[b->big]) b->big = c; }
    free(Aq); free(p); free(id); b->split = 1; s->comp = b->comp; s->ncomp = k;
    for (int i = 0; i < np; i++) { if (comp[i] == b->big) b->bt[i] = -1; else if (b->bt[i] < 0) b->bt[i] = b->tsim; }   /* 큰 조각에서 떨어져 나온 시각 (setDebrisLife) */
    free(b->cgone); b->cgone = jb_calloc(k); for (int c = 0; c < k; c++) { int all = b->kn[c] > 0; for (int i = 0; i < np && all; i++) if (comp[i] == c && !b->gone[i]) all = 0; b->cgone[c] = all; } s->cgone = b->cgone;
    for (int q = 0; q < b->nc; q++) if (!b->ok[q]) b->surf[b->cs[q][0]] = b->surf[b->cs[q][1]] = 1;   /* 깨진 자리의 안쪽 입자도 이제 겉 — 바닥 · 다른 몸에 부딪힘 */
}
/* 소성 변형 (탄성 < 1): 마디가 모양 틀에서 벗어난 양이 변형 마찰 (항복) 을 넘으면 넘은 만큼 원래 모양 (r) 이 지금 모양 쪽으로 옮겨감
   — 탄성 0 = 바로 (찌그러진 채 남음 · 변형 마찰이 있으면 점토) · 탄성이 클수록 천천히 (누르고 있는 동안만 굳음) · 1 = 늘 원래대로 */
static void sbRestUpd(SB *b) {   /* r 이 바뀐 뒤: 가운데 0 · 연결부 원래 벡터 · 모양 맞추기 역행렬 (조각마다도) */
    int np = b->np; double cm[3] = {0, 0, 0}, Aqq[9] = {0};
    for (int p = 0; p < np; p++) for (int a = 0; a < 3; a++) cm[a] += b->r[p * 3 + a] / np;
    for (int p = 0; p < np; p++) { double *r = &b->r[p * 3]; for (int a = 0; a < 3; a++) r[a] -= cm[a]; for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) Aqq[a * 3 + e] += r[a] * r[e]; }
    if (!inv3(Aqq, b->AqqI)) memset(b->AqqI, 0, sizeof b->AqqI);
    for (int q = 0; q < b->nc; q++) { double *u = &b->r[b->cs[q][0] * 3], *w = &b->r[b->cs[q][1] * 3]; for (int e = 0; e < 3; e++) b->cl[q * 3 + e] = w[e] - u[e]; b->cll[q] = sqrt(dot3g(&b->cl[q * 3], &b->cl[q * 3])); }
    if (b->split) {
        int K = b->ncomp; memset(b->krc, 0, sizeof(double) * 3 * K);
        for (int p = 0; p < np; p++) for (int a = 0; a < 3; a++) b->krc[b->comp[p] * 3 + a] += b->r[p * 3 + a] / b->kn[b->comp[p]];
        double *Aq = jb_calloc(sizeof(double) * 9 * K);
        for (int p = 0; p < np; p++) { int c = b->comp[p]; double d[3]; for (int a = 0; a < 3; a++) d[a] = b->r[p * 3 + a] - b->krc[c * 3 + a]; for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) Aq[c * 9 + a * 3 + e] += d[a] * d[e]; }
        for (int c = 0; c < K; c++) if (!inv3(&Aq[c * 9], &b->kAI[c * 9])) memset(&b->kAI[c * 9], 0, sizeof(double) * 9);
        free(Aq);
    }
}
/* 칸마다 부피 지킴 (소성 몸만): 격자 칸 (마디 8개) 의 부피 ≈ det[ex ey ez] (축마다 네 변의 평균) 을 처음 부피로 되돌림 (PBD)
   — 누른 곳의 칸이 납작해지면 그 부피만큼 옆 · 위로 밀려남 (가장자리가 솟음 · 눌린 공은 도넛처럼) */
static void sbCellVol(SB *b, const Soft *s) {
    int N0 = softN(s, 0), N1 = softN(s, 1), st[3] = {1, N0, N0 * N1};
    for (int z = 0; z < s->na[2]; z++) for (int y = 0; y < s->na[1]; y++) for (int x = 0; x < s->na[0]; x++) {
        int c0 = x + y * st[1] + z * st[2], id[8]; for (int c = 0; c < 8; c++) id[c] = c0 + (c & 1 ? st[0] : 0) + (c & 2 ? st[1] : 0) + (c & 4 ? st[2] : 0);
        if (b->split) { int k = b->comp[id[0]], ok = 1; for (int c = 1; c < 8; c++) if (b->comp[id[c]] != k) ok = 0; if (!ok) continue; }
        double E[3][3] = {{0}}, E0[3][3] = {{0}};
        for (int c = 0; c < 8; c++) for (int a = 0; a < 3; a++) { double sg = (c >> a) & 1 ? 0.25 : -0.25; for (int q = 0; q < 3; q++) { E[a][q] += sg * b->x[id[c] * 3 + q]; E0[a][q] += sg * b->r0[id[c] * 3 + q]; } }
        double V = E[0][0] * (E[1][1] * E[2][2] - E[1][2] * E[2][1]) - E[0][1] * (E[1][0] * E[2][2] - E[1][2] * E[2][0]) + E[0][2] * (E[1][0] * E[2][1] - E[1][1] * E[2][0]);
        double V0 = E0[0][0] * (E0[1][1] * E0[2][2] - E0[1][2] * E0[2][1]) - E0[0][1] * (E0[1][0] * E0[2][2] - E0[1][2] * E0[2][0]) + E0[0][2] * (E0[1][0] * E0[2][1] - E0[1][1] * E0[2][0]);
        double sg0 = V0 < 0 ? -1 : 1; V0 *= sg0; V *= sg0;   /* 격자 방향에 따라 부호가 바뀜 */
        if (V0 < 1e-12) continue; double C = V - V0; if (fabs(C) < 1e-4 * V0) continue;
        double G[3][3]; cross3(E[1], E[2], G[0]); cross3(E[2], E[0], G[1]); cross3(E[0], E[1], G[2]);   /* ∂V/∂ex · ey · ez */
        double gc[8][3], sum = 0;
        for (int c = 0; c < 8; c++) { for (int q = 0; q < 3; q++) { gc[c][q] = 0; for (int a = 0; a < 3; a++) gc[c][q] += ((c >> a) & 1 ? 0.25 : -0.25) * G[a][q]; } sum += dot3g(gc[c], gc[c]); }
        if (V < 0.25 * V0 || V > 4 * V0) continue;   /* 뒤집히거나 크게 일그러진 칸은 건드리지 않음 (튀지 않게) */
        if (sum < 1e-18) continue; double lam = -C / sum * 0.5 * sg0, cz = cbrt(V0), mx = 0;   /* 반만 (다른 묶음과 다투지 않게) */
        for (int c = 0; c < 8; c++) { double m = fabs(lam) * sqrt(dot3g(gc[c], gc[c])); if (m > mx) mx = m; }
        if (mx > 0.03 * cz) lam *= 0.03 * cz / mx;   /* 한 번에 칸 크기의 3 % 까지만 */
        for (int c = 0; c < 8; c++) for (int q = 0; q < 3; q++) b->x[id[c] * 3 + q] += lam * gc[c][q];
    }
}
static void sbPlastic(SB *b, const Soft *s, double h) {
    if (s->el >= 1 || b->im <= 0) return;
    double kap = s->el <= 0 ? 1 : 1 - exp(-h * 40 * (1 - s->el) * (1 - s->el) / (s->el + 0.02)), y = s->yf * 0.1 * fmax(b->rad, 0.05), hd = 0.5 * s->yf;   /* hd = 가공 경화 (변형 마찰이 있으면 이미 변형된 만큼 더 버팀 · 점토 · 금속처럼) */
    int K = b->split ? b->ncomp : 1, ch = 0; double *C = jb_calloc(sizeof(double) * 3 * K);
    for (int p = 0; p < b->np; p++) { int c = b->split ? b->comp[p] : 0, n = b->split ? b->kn[c] : b->np; for (int a = 0; a < 3; a++) C[c * 3 + a] += b->x[p * 3 + a] / n; }
    for (int p = 0; p < b->np; p++) {
        int c = b->split ? b->comp[p] : 0; const double *R = b->split ? &b->kR[c * 9] : b->R, *rc = b->split ? &b->krc[c * 3] : NULL;
        double w[3], l[3], e[3]; for (int a = 0; a < 3; a++) w[a] = b->x[p * 3 + a] - C[c * 3 + a]; mvRT(R, w, l);
        for (int a = 0; a < 3; a++) e[a] = l[a] - (b->r[p * 3 + a] - (rc ? rc[a] : 0));
        double yp = y + hd * b->ep[p], L = sqrt(dot3g(e, e)); if (L <= yp || L < 1e-9) continue;
        double k = (L - yp) / L * kap; for (int a = 0; a < 3; a++) b->r[p * 3 + a] += e[a] * k; b->ep[p] += (L - yp) * kap; ch = 1;
    }
    free(C);
    if (ch && !b->split && !ARCADE) {   /* 소성 흐름은 부피를 지킴 — 처음 모양 (r0) 에서 지금 원래 모양 (r) 으로 가는 선형 맞춤의 행렬식으로 부피 비를 재서 되돌림 (눌린 만큼 옆으로 퍼짐) */
        double A[9] = {0}, T[9]; for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) A[a * 3 + e] += b->r[p * 3 + a] * b->r0[p * 3 + e];
        for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) T[a * 3 + e] = A[a * 3] * b->A0I[e] + A[a * 3 + 1] * b->A0I[3 + e] + A[a * 3 + 2] * b->A0I[6 + e];
        double dt = det3(T); if (dt > 0.05 && fabs(dt - 1) > 1e-4) { double k = 1 / cbrt(dt); for (int q = 0; q < 3 * b->np; q++) b->r[q] *= k; }
    }
    if (ch) sbRestUpd(b);
}
static void sbOn(Obj *o) {
    Soft *s = o->soft; M3 *m = o->m3; int N0 = softN(s, 0), N1 = softN(s, 1), np = s->nn, *na = s->na;
    SB *b = jb_calloc(sizeof(SB)); b->np = np;
    b->x = jb_alloc(sizeof(double) * 3 * np); b->xp = jb_alloc(sizeof(double) * 3 * np); b->v = jb_alloc(sizeof(double) * 3 * np); b->r = jb_alloc(sizeof(double) * 3 * np); b->surf = jb_calloc(np);
    double R[9], c[3]; rotMat(m->rot, R); bodyC(o, c);
    if (m->brot) memcpy(b->bl, m->boff, sizeof b->bl); else mvRT(R, m->boff, b->bl);
    double mn = m->body == 2 ? 2 * m->brad : fmin(m->bsize[0], fmin(m->bsize[1], m->bsize[2]));
    b->pr = mn * 0.2; for (int a = 0; a < 3; a++) b->pr = fmin(b->pr, (m->body == 2 ? 2 * m->brad : m->bsize[a]) / (2.0 * na[a])); b->pr *= 0.9;   /* 축마다 간격 중 가장 좁은 것의 반 */
    double cm[3] = {0, 0, 0};
    for (int i = 0; i < np; i++) {
        int k[3] = {i % N0, (i / N0) % N1, i / (N0 * N1)}; double g[3], *r = &b->r[i * 3];
        for (int a = 0; a < 3; a++) { g[a] = 2.0 * k[a] / na[a] - 1; if (k[a] == 0 || k[a] == na[a]) b->surf[i] = 1; }
        if (m->body == 2) {   /* 정육면체 → 공 (고르게 펴기) */
            double x2 = g[0] * g[0], y2 = g[1] * g[1], z2 = g[2] * g[2], rr = m->brad - b->pr;
            r[0] = g[0] * sqrt(fmax(0, 1 - y2 / 2 - z2 / 2 + y2 * z2 / 3)) * rr; r[1] = g[1] * sqrt(fmax(0, 1 - z2 / 2 - x2 / 2 + z2 * x2 / 3)) * rr; r[2] = g[2] * sqrt(fmax(0, 1 - x2 / 2 - y2 / 2 + x2 * y2 / 3)) * rr;
        } else for (int a = 0; a < 3; a++) r[a] = g[a] / 2 * fmax(m->bsize[a] - 2 * b->pr, m->bsize[a] * 0.3);
        for (int a = 0; a < 3; a++) cm[a] += r[a] / np;
    }
    double Aqq[9] = {0};
    for (int i = 0; i < np; i++) {
        double *r = &b->r[i * 3]; for (int a = 0; a < 3; a++) r[a] -= cm[a];
        for (int a = 0; a < 3; a++) for (int d = 0; d < 3; d++) Aqq[a * 3 + d] += r[a] * r[d];
        b->rad = fmax(b->rad, sqrt(dot3g(r, r)));
        double w[3]; mvR(R, r, w);
        for (int a = 0; a < 3; a++) { b->x[i * 3 + a] = b->xp[i * 3 + a] = c[a] + w[a]; b->v[i * 3 + a] = m->bvel[a]; }
    }
    if (!inv3(Aqq, b->AqqI)) memset(b->AqqI, 0, sizeof b->AqqI);
    b->r0 = jb_alloc(sizeof(double) * 3 * np); memcpy(b->r0, b->r, sizeof(double) * 3 * np); memcpy(b->A0I, b->AqqI, sizeof b->A0I); b->ep = jb_calloc(sizeof(double) * np);   /* 처음 모양 (그리기 격자 u 의 기준 · 소성 변형으로 r 이 바뀌어도 그대로) */
    {   /* 이웃 마디끼리 길이 묶음 (축 · 면 대각선) — 눌린 마디가 이웃을 끌고 가 닿는 넓이가 생김 (모양 맞추기만으로는 한 점에 무게가 몰림) */
        int cap = np * 13, st[3] = {1, N0, N0 * N1}, cn = s->conn ? s->conn : 18; b->cs = jb_alloc(sizeof(int) * 2 * cap); b->cl = jb_alloc(sizeof(double) * 3 * cap); b->cll = jb_alloc(sizeof(double) * cap);
        for (int i = 0; i < np; i++) {   /* 연결부 수 (setAdvMate): 6 = 축만 · 18 = + 면 대각선 (기본) · 26 = + 몸 대각선 */
            int k[3] = {i % N0, (i / N0) % N1, i / (N0 * N1)};
            for (int a = 0; a < 3; a++) {
                if (k[a] < na[a]) { b->cs[b->nc][0] = i; b->cs[b->nc][1] = i + st[a]; b->nc++; }
                int e = (a + 1) % 3;
                if (cn >= 18 && k[a] < na[a] && k[e] < na[e]) { b->cs[b->nc][0] = i; b->cs[b->nc][1] = i + st[a] + st[e]; b->nc++; b->cs[b->nc][0] = i + st[a]; b->cs[b->nc][1] = i + st[e]; b->nc++; }
            }
            if (cn >= 26 && k[0] < na[0] && k[1] < na[1] && k[2] < na[2]) {
                int X = st[1], Z = st[2], A[4][2] = {{i, i + 1 + X + Z}, {i + 1, i + X + Z}, {i + X, i + 1 + Z}, {i + 1 + X, i + Z}};
                for (int q = 0; q < 4; q++) { b->cs[b->nc][0] = A[q][0]; b->cs[b->nc][1] = A[q][1]; b->nc++; }
            }
        }
        b->ok = jb_alloc(b->nc ? b->nc : 1); memset(b->ok, 1, b->nc ? b->nc : 1);
        b->lk = jb_alloc(b->np ? b->np : 1); memset(b->lk, 0, b->np ? b->np : 1);
        b->gone = jb_calloc(b->np ? b->np : 1); b->bt = jb_alloc(sizeof(double) * (b->np ? b->np : 1)); for (int p = 0; p < b->np; p++) b->bt[p] = -1;
        for (int q = 0; q < b->nc; q++) { double *u = &b->r[b->cs[q][0] * 3], *w = &b->r[b->cs[q][1] * 3]; int e; for (e = 0; e < 3; e++) b->cl[q * 3 + e] = w[e] - u[e]; b->cll[q] = sqrt(dot3g(&b->cl[q * 3], &b->cl[q * 3])); }
    }
    memcpy(b->R, R, sizeof R); m2q(R, b->q); memcpy(b->c, c, sizeof c);
    b->im = bodyInvM(o) * np;
    b->mu = m->bfricSet ? m->bfric : 0.5;
    b->last[0] = o->pos[0]; b->last[1] = o->pos[1]; b->last[2] = m->z; memcpy(b->lastV, m->bvel, sizeof b->lastV); memcpy(b->vc, m->bvel, sizeof b->vc);
    s->sb = b; s->idle = 0; s->ball = m->body == 2; softBox(o);
}
/* 걸음마다 단단한 몸의 가운데 · 돌림 · 반 크기 · 감싸는 반지름을 한 번만 셈 (입자마다 rotMat 을 부르면 아주 느림) */
typedef struct { Obj *o; double c[3], R[9], h[3], ah[3], rs[3], rad, im; int ball, skip; } BCache;   /* ah · rs = 돌린 상자의 세계 축 반 크기 · 행 |R| 합 (입자마다 mvRT 전에 빨리 거름) */
static BCache *BCC; static int capBCC;
static void bcFill(Obj **B, int nb) {
    if (nb > capBCC) { capBCC = nb * 2; BCC = jb_realloc(BCC, sizeof(BCache) * capBCC); }
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j]; Obj *o = B[j]; M3 *m = o->m3; k->o = o; k->skip = m->btrig || sbOf(o) != NULL; if (k->skip) continue;
        bodyC(o, k->c); bodyR(o, k->R); k->ball = m->body == 2; k->im = bodyInvM(o);
        for (int a = 0; a < 3; a++) k->h[a] = m->bsize[a] / 2;
        k->rad = k->ball ? m->brad : sqrt(dot3g(k->h, k->h));
        for (int a = 0; a < 3; a++) { double *R = k->R; k->ah[a] = fabs(R[3 * a]) * k->h[0] + fabs(R[3 * a + 1]) * k->h[1] + fabs(R[3 * a + 2]) * k->h[2]; k->rs[a] = fabs(R[3 * a]) + fabs(R[3 * a + 1]) + fabs(R[3 * a + 2]); }
    }
}
/* 입자 p (반지름 pr) 와 단단한 jook 몸 — 겹치면 몸 → 입자 방향 n · 깊이 */
static int pbHitC(BCache *k, const double *p, double pr, double *n, double *dep) {
    double d[3] = {p[0] - k->c[0], p[1] - k->c[1], p[2] - k->c[2]};
    if (k->ball) {
        double L2 = dot3g(d, d), rr = k->rad + pr; if (L2 >= rr * rr) return 0;
        double L = sqrt(L2); if (L > 1e-9) for (int a = 0; a < 3; a++) n[a] = d[a] / L; else { n[0] = n[2] = 0; n[1] = 1; }
        *dep = rr - L; return 1;
    }
    double rr = k->rad + pr; if (dot3g(d, d) >= rr * rr) return 0;
    for (int a = 0; a < 3; a++) if (fabs(d[a]) > (k->ah[a] + pr * k->rs[a]) * (1 + 1e-12) + 1e-12) return 0;   /* 세계 축 상자 밖 = 아래 자기 축 검사도 반드시 실패 */
    double l[3], *h = k->h, *R = k->R; mvRT(R, d, l);
    for (int a = 0; a < 3; a++) if (fabs(l[a]) > h[a] + pr) return 0;
    double q[3], e[3], nl[3] = {0, 0, 0}; for (int a = 0; a < 3; a++) { q[a] = l[a] < -h[a] ? -h[a] : l[a] > h[a] ? h[a] : l[a]; e[a] = l[a] - q[a]; }
    double L2 = dot3g(e, e);
    if (L2 > 1e-14) { double L = sqrt(L2); if (L >= pr) return 0; for (int a = 0; a < 3; a++) nl[a] = e[a] / L; *dep = pr - L; }
    else { int ax = 0; double best = 1e30; for (int a = 0; a < 3; a++) { double g = h[a] - fabs(l[a]); if (g < best) { best = g; ax = a; } } nl[ax] = l[ax] < 0 ? -1 : 1; *dep = pr + best; }
    mvR(R, nl, n); return 1;
}
/* 서로 밀어냄 (위치 · 질량 비) — 입자 x · 몸 o · 몸은 속도도 (위치 바뀜 / h) · 입자는 마찰 (몸에 대해 미끄러진 만큼 줄임) */
static void pbPush(double *x, double *xp, double ip, BCache *k, const double *n, double dep, double h, double mu, double vcap) {   /* vcap ≥ 0 = 몸이 받는 법선 속도 한도 (압축 한계로 무겁게 받치는 마디: 운동량이 생기지 않게) */
    Obj *o = k->o; double ib = k->im, w = ip + ib; if (w <= 0) return;
    double *bv = o->m3->bvel;
    if (ib > 0) {   /* 몸: 겹친 만큼 자리만 옮기고, 속도는 입자 쪽으로 다가오던 만큼만 없앰 (비탄성 충격) — 겹친 깊이 / h 를 속도로 주면 깊이 박힌 공이 아주 빠르게 튕겨 나감 (에너지가 생김) */
        double d[3], vn = 0; for (int a = 0; a < 3; a++) vn += (bv[a] - (x[a] - xp[a]) / h) * n[a];
        double dv = vn > 0 ? vn * ib / w : 0; if (vcap >= 0 && dv > vcap) dv = vcap;
        for (int a = 0; a < 3; a++) { d[a] = -n[a] * dep * ib / w; bv[a] -= n[a] * dv; k->c[a] += d[a]; } bodyMove(o, d);
        if (vn > 1 && o->soft && o->soft->deform) { double dir[3] = {-n[0], -n[1], -n[2]}; softHit(o, dir, vn * fmin(1, 2 * ib / w), x); }   /* 가변체: 말랑한 몸 (조각 등) 의 입자에 맞아도 눌림 (가벼운 입자는 조금) */
    }
    double vin = 0; for (int a = 0; a < 3; a++) vin += ((x[a] - xp[a]) / h - bv[a]) * n[a];   /* 밀기 전 몸에 대한 법선 속도 (다가오면 < 0) */
    for (int a = 0; a < 3; a++) x[a] += n[a] * dep * ip / w;
    if (ip > 0) {   /* 입자도 다가오던 것보다 빠르게 떨어져 나가지 않음 (밀어낸 깊이 / h 가 속도가 되면 맞은 점토가 날아감 · 운동량이 생김) */
        double vpn = 0, vbn = 0; for (int a = 0; a < 3; a++) { vpn += (x[a] - xp[a]) / h * n[a]; vbn += bv[a] * n[a]; }
        const double FL = 0.5;
        double cap = vbn + fmax(fmax(0, -vin), fmin(dep / h, FL));   /* 얕은 겹침은 예전처럼 조금 밀어냄 (놓여 있는 몸이 흔들려 넘어지지 않게) */ if (vpn > cap) for (int a = 0; a < 3; a++) xp[a] += n[a] * (vpn - cap) * h;   /* 다가오던 빠르기까지만 (그보다 빠르게 튀면 에너지가 생김 · 반발계수는 sbRestit) */
    }
    if (ip <= 0 || mu <= 0) return;
    {   /* 점성 (말랑한 몸의 닿은 입자): 몸에 대해 미끄러지는 빠르기가 10 × 마찰 (1/초) 로 줆 · 반작용은 몸에 — 점토가 맞고 끝없이 구르거나 미끄러지지 않음 */
        double vr[3], vn = 0; for (int a = 0; a < 3; a++) { vr[a] = (x[a] - xp[a]) / h - bv[a]; vn += vr[a] * n[a]; }
        double kk = 1 - exp(-10 * mu * h);
        for (int a = 0; a < 3; a++) { double J = (vr[a] - vn * n[a]) * kk / w; xp[a] += J * ip * h; if (ib > 0) bv[a] += J * ib; }
    }
    double dx[3]; for (int a = 0; a < 3; a++) dx[a] = x[a] - xp[a] - bv[a] * h;
    double dn = dot3g(dx, n), t[3]; for (int a = 0; a < 3; a++) t[a] = dx[a] - dn * n[a];
    double tl = sqrt(dot3g(t, t)), lim = mu * dep, kf = tl <= lim ? 1 : lim / tl;
    for (int a = 0; a < 3; a++) { x[a] -= t[a] * kf * ip / w; if (ib > 0) bv[a] += t[a] / h * kf * ib / w; }   /* 마찰의 반작용도 몸에 (없으면 입자만 몸 쪽으로 끌려 운동량이 생김) */
}
/* 입자끼리 (속도 제한): 겹친 만큼 밀어내되, 떨어지는 상대 빠르기는 다가오던 빠르기 (+ 얕은 겹침의 작은 밀어냄) 까지만 — 깊이 / h 가 속도가 되면 에너지가 생김 (유리 조각이 점토를 뒤로 날리고 바닥을 뚫고 감) */
static int ppHitX(double *a, double *ap, double ia, double *b, double *bp, double ib, double rr, double h) {
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L2 = dot3g(d, d), w = ia + ib;
    if (L2 >= rr * rr || L2 < 1e-18 || w <= 0) return 0;
    double L = sqrt(L2), n[3] = {d[0] / L, d[1] / L, d[2] / L}, dep = rr - L, vin = 0;   /* n = a → b */
    for (int q = 0; q < 3; q++) vin += ((b[q] - bp[q]) - (a[q] - ap[q])) / h * n[q];
    for (int q = 0; q < 3; q++) { a[q] -= n[q] * dep * ia / w; b[q] += n[q] * dep * ib / w; }
    double vout = 0; for (int q = 0; q < 3; q++) vout += ((b[q] - bp[q]) - (a[q] - ap[q])) / h * n[q];
    double cap = fmax(fmax(0, -vin), fmin(dep / h, 0.5));
    if (vout > cap) { double ex = (vout - cap) * h; for (int q = 0; q < 3; q++) { ap[q] -= n[q] * ex * ia / w; bp[q] += n[q] * ex * ib / w; } }
    return 1;
}
static int ppHit(double *a, double ia, double *b, double ib, double rr) {
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L2 = dot3g(d, d), w = ia + ib;
    if (L2 >= rr * rr || L2 < 1e-18 || w <= 0) return 0;
    double L = sqrt(L2), k = (rr - L) / L / w; for (int q = 0; q < 3; q++) { a[q] -= d[q] * k * ia; b[q] += d[q] * k * ib; }
    return 1;
}
static void mbRange(Memb *M, const double *p, double r, int *i0, int *i1, int *j0, int *j1) {
    *i0 = (int)floor((p[0] - r - M->x0) / M->dx) - 1; *i1 = (int)ceil((p[0] + r - M->x0) / M->dx) + 1;
    *j0 = (int)floor((p[2] - r - M->z0) / M->dz) - 1; *j1 = (int)ceil((p[2] + r - M->z0) / M->dz) + 1;
    if (*i0 < 0) *i0 = 0; if (*j0 < 0) *j0 = 0; if (*i1 > M->nx) *i1 = M->nx; if (*j1 > M->nz) *j1 = M->nz;
}
static void mbFree(Memb *M) { free(M->x); free(M->xp); free(M->v); free(M->cs); free(M->cl); free(M->pin); free(M->ok); free(M->li); free(M->vul); for (int q = 0; q < 2; q++) { free(M->t0[q]); free(M->u0[q]); } free(M); }
static Memb *mbValid(int k) {   /* 고무막 오브젝트가 지워졌거나 다른 모델로 바뀌면 고무막도 없앰 (모델은 놓지 않음 — 복제가 같이 쓸 수 있음) */
    Memb *M = MBS[k]; Obj *o = obj_get(M->id);
    if (o && !o->dead && o->kind == OK_M3D && o->m3 && o->m3->model == M->md) return M;
    mbFree(M); MBS[k] = MBS[--nMBS]; return NULL;
}
static int wakAny(Obj **B, int nb) { if (nMBS) return 1; for (int i = 0; i < nb; i++) if (sbOf(B[i])) return 1; return 0; }
/* 입자 틈이 넓은 말랑한 상자 (얇고 넓은 판자 = 넓은 쪽 마디 간격이 입자보다 훨씬 큼): 들어오는 공 · 입자를 마디가 아니라 "몸 틀의 상자 겉" 과 부딪히게 하고,
   미는 양은 닿은 자리 둘레 마디 8 개에 3중 선형 무게로 나눔 (안 그러면 총알이 마디 사이 틈으로 그냥 빠져나감) */
static int sbEmbOk(const SB *e, double rin) {
    if (e->split || e->nl < 1) return 0; double sp = 0; for (int a = 0; a < 3; a++) sp = fmax(sp, 2 * e->hn[a] / e->nla[a]);
    return sp - 2 * e->pr > 0.5 * rin;   /* 대각선 틈은 간격 × √2 라 넉넉히 */
}
static int sbEmb(SB *e, const double *p, double rin, double ip, double *mv, double *fr, const double *pv, double h) {   /* pv = 들어온 몸의 속도 (있으면 밀린 마디가 그보다 빠르게 떨어져 나가지 않음) */   /* p (반지름 rin · 질량 역수 ip) 를 밀어낼 양 mv · 마디도 밀었으면 1 */
    double d[3] = {p[0] - e->c[0], p[1] - e->c[1], p[2] - e->c[2]}, l[3], H[3], q[3], nl[3] = {0, 0, 0}, dep; mvRT(e->R, d, l);
    for (int a = 0; a < 3; a++) { H[a] = e->hn[a] + e->pr; if (fabs(l[a]) > H[a] + rin) return 0; q[a] = l[a] < -H[a] ? -H[a] : l[a] > H[a] ? H[a] : l[a]; }
    double ex[3] = {l[0] - q[0], l[1] - q[1], l[2] - q[2]}, L2 = dot3g(ex, ex);
    if (L2 > 1e-14) { double L = sqrt(L2); if (L >= rin) return 0; for (int a = 0; a < 3; a++) nl[a] = ex[a] / L; dep = rin - L; }
    else { int ax = 0; double best = 1e30; for (int a = 0; a < 3; a++) { double g = H[a] - fabs(l[a]); if (g < best) { best = g; ax = a; } } if (best > rin + e->pr) return 0; nl[ax] = l[ax] < 0 ? -1 : 1; q[ax] = H[ax] * nl[ax]; dep = rin + best; }   /* 깊이 박힌 것은 건드리지 않음 (한 번에 멀리 밀면 속도가 터짐) */
    int N0 = e->nla[0] + 1, N1 = e->nla[1] + 1, i0[3]; double tt[3];
    for (int a = 0; a < 3; a++) { int n = e->nla[a]; double hn = e->hn[a] > 1e-9 ? e->hn[a] : 1e-9, f = (fmin(fmax(q[a], -hn), hn) + hn) / (2 * hn) * n; i0[a] = (int)floor(f); if (i0[a] > n - 1) i0[a] = n - 1; if (i0[a] < 0) i0[a] = 0; tt[a] = f - i0[a]; }
    double w[8], s2 = 0; int id[8];
    for (int k = 0; k < 8; k++) { int dx = k & 1, dy = (k >> 1) & 1, dz = k >> 2; w[k] = (dx ? tt[0] : 1 - tt[0]) * (dy ? tt[1] : 1 - tt[1]) * (dz ? tt[2] : 1 - tt[2]); id[k] = (i0[0] + dx) + (i0[1] + dy) * N0 + (i0[2] + dz) * N0 * N1; s2 += w[k] * w[k]; }
    double nw[3]; mvR(e->R, nl, nw); double W = ip + e->im * s2; if (W <= 0) return 0;
    for (int a = 0; a < 3; a++) mv[a] = nw[a] * dep * ip / W; if (fr) *fr = ip / W;
    for (int k = 0; k < 8; k++) {
        if (w[k] <= 0) continue; double s = dep * e->im * w[k] / W, *x = &e->x[id[k] * 3], *xp = &e->xp[id[k] * 3]; for (int a = 0; a < 3; a++) x[a] -= nw[a] * s;
        if (pv) { double vn = 0, bn = 0; for (int a = 0; a < 3; a++) { vn -= (x[a] - xp[a]) / h * nw[a]; bn -= pv[a] * nw[a]; } if (vn > bn) for (int a = 0; a < 3; a++) xp[a] -= nw[a] * (vn - bn) * h; }
    }
    return 1;
}
static void sbCapV(double *y, double *yp, const double *mv, const double *v0, const double *vb, double h) {   /* 밀린 입자: mv 방향 빠르기를 (몸에 대해) 다가오던 만큼까지만 */
    double L = sqrt(dot3g(mv, mv)); if (L < 1e-12) return; double m[3] = {mv[0] / L, mv[1] / L, mv[2] / L}, vin = 0, vo = 0;
    for (int a = 0; a < 3; a++) { vin += (v0[a] - vb[a]) * m[a]; vo += ((y[a] - yp[a]) / h - vb[a]) * m[a]; }
    double cap = fmax(fmax(0, -vin), fmin(L / h, 0.5)); if (vo > cap) for (int a = 0; a < 3; a++) yp[a] += m[a] * (vo - cap) * h;
}
/* 점성 (박힌 단단한 몸): 몸 틀 상자 안에 가운데가 들어간 몸의 속도를 둘레 마디 속도 쪽으로 끌어 맞춤 — 반대 충격은 그 마디들에 (운동량 보존)
 *   빠르기 차이가 c (1/초) 의 빠르기로 줄어듦 · c = 50 × 마찰 (점토 0.8 → 40/초 = 24 m/s 공이 ≈ 0.6 만큼 파고듦) · 박힌 공이 점토 안에서 가라앉으며 점토를 밀어 올리던 것 막음 */
static void sbVisc(SB *e, const double *p, double ib, double *bv, double h) {
    if (ib <= 0 || e->im <= 0 || e->mu <= 0 || e->split || e->nl < 1) return;
    double d[3] = {p[0] - e->c[0], p[1] - e->c[1], p[2] - e->c[2]}, l[3]; mvRT(e->R, d, l);
    for (int a = 0; a < 3; a++) if (fabs(l[a]) > e->hn[a]) return;
    int N0 = e->nla[0] + 1, N1 = e->nla[1] + 1, i0[3]; double tt[3];
    for (int a = 0; a < 3; a++) { int n = e->nla[a]; double hn = e->hn[a] > 1e-9 ? e->hn[a] : 1e-9, f = (l[a] + hn) / (2 * hn) * n; i0[a] = (int)floor(f); if (i0[a] > n - 1) i0[a] = n - 1; if (i0[a] < 0) i0[a] = 0; tt[a] = f - i0[a]; }
    double w[8], s2 = 0, vl[3] = {0, 0, 0}; int id[8];
    for (int k = 0; k < 8; k++) { int dx = k & 1, dy = (k >> 1) & 1, dz = k >> 2; w[k] = (dx ? tt[0] : 1 - tt[0]) * (dy ? tt[1] : 1 - tt[1]) * (dz ? tt[2] : 1 - tt[2]); id[k] = (i0[0] + dx) + (i0[1] + dy) * N0 + (i0[2] + dz) * N0 * N1; s2 += w[k] * w[k];
        for (int a = 0; a < 3; a++) vl[a] += w[k] * (e->x[id[k] * 3 + a] - e->xp[id[k] * 3 + a]) / h; }
    double W = ib + e->im * s2, kk = 1 - exp(-50 * e->mu * h); if (W <= 0) return;
    for (int a = 0; a < 3; a++) {
        double J = (vl[a] - bv[a]) * kk / W;   /* 충격 (질량 × 속도) */
        bv[a] += J * ib;
        for (int k = 0; k < 8; k++) if (w[k] > 0) e->xp[id[k] * 3 + a] += J * e->im * w[k] * h;   /* 마디 속도 -= J·im·w */
    }
}
/* 반발계수 (단단한 몸과 부딪힐 때): 떨어지는 상대 빠르기 ≤ e × 다가온 빠르기 — 그보다 빠르면 남는 만큼 두 몸에서 덜어냄 (질량 비 · 덜어낸 에너지는 변형 · 열로 사라짐)
   말랑한 몸은 입자 탄성으로 저절로 튀므로 e 를 넘으면 에너지가 생긴 것처럼 보임 (점토가 돌에 맞고 크게 튕김) */
static void sbRestit(SB *b, Obj *o, double h) {
    if (b->rc > 0) {
        double L = sqrt(dot3g(b->rn, b->rn)); Obj *r = obj_get(b->rIdNow);
        if (L > 1e-9 && r && r->m3) {
            double N[3] = {b->rn[0] / L, b->rn[1] / L, b->rn[2] / L}, vm[3] = {0, 0, 0}; for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) vm[a] += b->v[p * 3 + a] / b->np;
            double vr = 0; for (int a = 0; a < 3; a++) vr += (vm[a] - r->m3->bvel[a]) * N[a];
            if (N[1] > 0 && b->im > 0 && b->mu > 0) {   /* 몸 전체 마찰 (쿨롱): 얹힌 무게 전체로 — 입자 하나하나는 제 무게만 알아 점토가 맞고 한참 미끄러졌음 */
                double mu = sqrt(b->mu * (r->m3->bfricSet ? r->m3->bfric : 0.5)), t[3], tl = 0;
                for (int a = 0; a < 3; a++) { t[a] = vm[a] - r->m3->bvel[a] - vr * N[a]; tl += t[a] * t[a]; } tl = sqrt(tl);
                if (tl > 1e-9) {
                    double dv = fmin(tl, mu * BOX_G * boxGrav * N[1] * h), ir = sbOf(r) ? 0 : bodyInvM(r), Ms = b->np / b->im;
                    for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) b->v[p * 3 + a] -= t[a] / tl * dv;
                    for (int a = 0; a < 3; a++) { b->vc[a] -= t[a] / tl * dv; r->m3->bvel[a] += t[a] / tl * dv * Ms * ir; }
                }
            }
            if (b->rId != b->rIdNow || b->rt > 0.1) b->vin = 0;
            if (vr < 0 && -vr > b->vin) { b->vin = -vr; memcpy(b->rN, N, sizeof N); }
            if (b->vin <= 0) memcpy(b->rN, N, sizeof N);
            b->rId = b->rIdNow;
        }
        b->rt = 0; b->rn[0] = b->rn[1] = b->rn[2] = 0; b->rc = 0;
    } else b->rt += h;
    if (b->vin <= 0 || b->rt > 0.1 || !b->rId) return;
    Obj *r = obj_get(b->rId); if (!r || !r->m3 || r->dead) { b->vin = 0; return; }
    double vm[3] = {0, 0, 0}; for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) vm[a] += b->v[p * 3 + a] / b->np;
    double vr = 0; for (int a = 0; a < 3; a++) vr += (vm[a] - r->m3->bvel[a]) * b->rN[a];
    double lim = b->re * b->vin; if (vr <= lim) return;
    double is = b->im > 0 ? b->im / b->np : 0, ir = sbOf(r) ? 0 : bodyInvM(r), w = is + ir; if (w <= 0) return;
    double dv = vr - lim, ds = dv * is / w, dr = dv * ir / w;
    for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) b->v[p * 3 + a] -= ds * b->rN[a];
    for (int a = 0; a < 3; a++) { b->vc[a] -= ds * b->rN[a]; r->m3->bvel[a] += dr * b->rN[a]; }
    (void)o;
}
static void wakSub(Obj **B, int nb, double h) {
    double g = BOX_G * boxGrav;
    /* 1. 미리 움직임 */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; int gr = B[i]->m3->bgrav && b->im > 0; sbLife(b, B[i]->soft, h);
        for (int p = 0; p < b->np; p++) { double *x = &b->x[p * 3], *v = &b->v[p * 3]; if (b->gone[p]) { memcpy(&b->xp[p * 3], x, sizeof(double) * 3); continue; } if (gr) v[1] -= g * h; for (int a = 0; a < 3; a++) { b->xp[p * 3 + a] = x[a]; if (b->im > 0) x[a] += v[a] * h; } }
    }
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k];
        for (int p = 0; p < M->np; p++) { if (M->pin[p]) continue; double *x = &M->x[p * 3], *v = &M->v[p * 3]; v[1] -= g * h; for (int a = 0; a < 3; a++) { M->xp[p * 3 + a] = x[a]; x[a] += v[a] * h; } }
    }
    for (int i = 0; i < nb; i++) { SB *b = sbOf(B[i]); if (b && B[i]->soft->el < 1 && b->im > 0 && !ARCADE) sbCellVol(b, B[i]->soft); }   /* 1b. 소성 몸 칸 부피 (접촉보다 먼저) */
    /* 2. 모양 맞추기 (돌림 + 부피를 지키는 늘임을 섞음 · 강성 → 원래 모양으로 가는 빠르기 (2단계와 같은 진동수)) */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; Soft *s = B[i]->soft;
        if (b->split) {   /* 조각마다 모양 맞추기 */
            int K = b->ncomp; double *A = jb_calloc(sizeof(double) * 9 * K), f = 0.8 + 7.2 * s->k, om = 2 * M_PI * f, al = om * h * om * h, beta = 0.45 * (1 - s->k); if (al > 1) al = 1; if (b->im <= 0) al = 1;
            memset(b->kc, 0, sizeof(double) * 3 * K);
            for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) b->kc[b->comp[p] * 3 + a] += b->x[p * 3 + a] / b->kn[b->comp[p]];
            for (int p = 0; p < b->np; p++) { int c = b->comp[p]; for (int a = 0; a < 3; a++) { double d = b->x[p * 3 + a] - b->kc[c * 3 + a]; for (int e = 0; e < 3; e++) A[c * 9 + a * 3 + e] += d * (b->r[p * 3 + e] - b->krc[c * 3 + e]); } }
            for (int c = 0; c < K; c++) {
                double *R = &b->kR[c * 9], *G = &b->kG[c * 9], T[9];
                if (b->kn[c] < 2) { static const double I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; memcpy(R, I, sizeof I); memcpy(G, I, sizeof I); continue; }
                polarQ(&A[c * 9], &b->kq[c * 4]); q2m(&b->kq[c * 4], R); memcpy(G, R, sizeof T);
                if (beta > 0 && b->kn[c] >= 4) {
                    const double *AI = &b->kAI[c * 9];
                    for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) T[a * 3 + e] = A[c * 9 + a * 3] * AI[e] + A[c * 9 + a * 3 + 1] * AI[3 + e] + A[c * 9 + a * 3 + 2] * AI[6 + e];
                    double dt = det3(T); if (dt > 1e-6) { double k = 1 / cbrt(dt); for (int q = 0; q < 9; q++) G[q] = beta * T[q] * k + (1 - beta) * R[q]; }
                }
            }
            for (int p = 0; p < b->np; p++) { int c = b->comp[p]; double rl[3], gp[3]; for (int a = 0; a < 3; a++) rl[a] = b->r[p * 3 + a] - b->krc[c * 3 + a]; mvR(&b->kG[c * 9], rl, gp); for (int a = 0; a < 3; a++) b->x[p * 3 + a] += (b->kc[c * 3 + a] + gp[a] - b->x[p * 3 + a]) * al; }
            {   /* 오브젝트 틀 = 가장 큰 조각 (그 조각이 원래 자리에 있을 때의 몸 가운데) */
                int g = b->big; double d[3]; memcpy(b->R, &b->kR[g * 9], sizeof b->R); memcpy(b->G, &b->kG[g * 9], sizeof b->G); mvR(b->R, &b->krc[g * 3], d);
                for (int a = 0; a < 3; a++) b->c[a] = b->kc[g * 3 + a] - d[a]; m2q(b->R, b->q);
            }
            b->om = om; free(A); continue;
        }
        double c[3] = {0, 0, 0}; for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) c[a] += b->x[p * 3 + a] / b->np;
        double A[9] = {0}; for (int p = 0; p < b->np; p++) { double *r = &b->r[p * 3]; for (int a = 0; a < 3; a++) { double d = b->x[p * 3 + a] - c[a]; for (int e = 0; e < 3; e++) A[a * 3 + e] += d * r[e]; } }
        polarQ(A, b->q); q2m(b->q, b->R); memcpy(b->c, c, sizeof c);
        double T[9], G[9], beta = 0.45 * (1 - s->k); memcpy(G, b->R, sizeof G);
        if (beta > 0) {
            for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) T[a * 3 + e] = A[a * 3] * b->AqqI[e] + A[a * 3 + 1] * b->AqqI[3 + e] + A[a * 3 + 2] * b->AqqI[6 + e];
            double dt = det3(T); if (dt > 1e-6) { double k = 1 / cbrt(dt); for (int q = 0; q < 9; q++) G[q] = beta * T[q] * k + (1 - beta) * b->R[q]; }
        }
        double f = 0.8 + 7.2 * s->k, om = 2 * M_PI * f, al = om * h * om * h; if (al > 1) al = 1;
        if (b->im <= 0) al = 1;
        for (int p = 0; p < b->np; p++) { double gp[3]; mvR(G, &b->r[p * 3], gp); for (int a = 0; a < 3; a++) b->x[p * 3 + a] += (c[a] + gp[a] - b->x[p * 3 + a]) * al; }
        memcpy(b->G, G, sizeof G); b->om = om;
    }
    /* 3. 고무막 길이 묶음 (XPBD) */
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k]; double at = M->alpha / (h * h);
        for (int q = 0; q < M->nc; q++) {
            if (!M->ok[q]) continue;
            int i = M->cs[q][0], j = M->cs[q][1]; double wi = M->pin[i] ? 0 : M->im, wj = M->pin[j] ? 0 : M->im, w = wi + wj; if (w <= 0) continue;
            double *a = &M->x[i * 3], *b = &M->x[j * 3], d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L = sqrt(dot3g(d, d)); if (L < 1e-12) continue;
            if (M->inv) continue;   /* 불변 강체 = 모든 마디 고정 */
            if (M->rup && !ARCADE && L > M->lim * M->cl[q] / 0.985) { M->ok[q] = 0; M->torn++; M->tdirty = 1; continue; }   /* 장력 한계 (원래 길이의 배) 를 넘으면 끊어짐 */
            double dl = -(L - M->cl[q]) / (w + at) / L;
            if (M->rup && !ARCADE && L > M->cl[q]) {   /* Force = 이 걸음에 연결부가 당긴 힘 (XPBD λ / h² · 질량과 함께 커짐) — 물체 한계 (setSelfResist) · 양 끝 취약점 (setVunerable) 을 넘으면 끊어짐 */
                double F = (L - M->cl[q]) / (w + at) / (h * h), lv = M->selfRes; if (M->vul[i] > 0 && (lv <= 0 || M->vul[i] < lv)) lv = M->vul[i]; if (M->vul[j] > 0 && (lv <= 0 || M->vul[j] < lv)) lv = M->vul[j];
                if (lv > 0 && F > lv) { M->ok[q] = 0; M->torn++; M->tdirty = 1; continue; }
            } for (int e = 0; e < 3; e++) { a[e] -= d[e] * dl * wi; b[e] += d[e] * dl * wj; }
        }
    }
    /* 4. 부딪힘 (먼저 감싸는 공끼리 멀면 건너뜀) */
    bcFill(B, nb);
    static int *near; static int capNear; if (nb > capNear) { capNear = nb * 2; near = jb_realloc(near, sizeof(int) * capNear); }
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; Obj *oi = B[i];
        Soft *si = oi->soft; double bc[3] = {0, 0, 0}, bvc[3] = {0, 0, 0}; int nlive = 0; for (int p = 0; p < b->np; p++) if (!sbNC(b, si, p)) { nlive++; for (int a = 0; a < 3; a++) { bc[a] += b->x[p * 3 + a]; bvc[a] += b->v[p * 3 + a]; } }
        if (!nlive) continue; for (int a = 0; a < 3; a++) { bc[a] /= nlive; bvc[a] /= nlive; }
        b->nl = oi->soft->n; memcpy(b->nla, oi->soft->na, sizeof b->nla); b->hn[0] = b->hn[1] = b->hn[2] = 0; if (!oi->soft->ball) for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) b->hn[a] = fmax(b->hn[a], fabs(b->r[p * 3 + a]));
        if (oi->soft->ball) b->nl = 0;
        double br = b->rad * 1.8 + b->pr; int nn = 0;
        if (b->split) { double r2 = 0; for (int p = 0; p < b->np; p++) { if (sbNC(b, si, p)) continue; double d[3] = {b->x[p * 3] - bc[0], b->x[p * 3 + 1] - bc[1], b->x[p * 3 + 2] - bc[2]}; r2 = fmax(r2, dot3g(d, d)); } br = sqrt(r2) + 2 * b->pr; }   /* 조각이 흩어지면 감싸는 공도 커짐 */
        for (int j = 0; j < nb; j++) { BCache *k = &BCC[j]; if (j == i || k->skip) continue; double d[3] = {k->c[0] - bc[0], k->c[1] - bc[1], k->c[2] - bc[2]}, rr = br + k->rad; if (dot3g(d, d) < rr * rr) near[nn++] = j; }
        int nm = 0; for (int k = 0; k < nMBS; k++) { Memb *M = MBS[k]; if (bc[0] + br < M->x0 - M->dx || bc[0] - br > M->x0 + M->w + M->dx || bc[2] + br < M->z0 - M->dz || bc[2] - br > M->z0 + M->d + M->dz || bc[1] - br > M->y0 + 0.5 * fmax(M->w, M->d)) continue; nm++; }
        for (int q = 0; q < nn; q++) {   /* 틈이 넓은 상자: 단단한 몸을 몸 틀의 상자 겉과 */
            BCache *k = &BCC[near[q]]; if (!k->ball) continue; double rin = k->rad, mv[3];   /* 공만 (큰 바닥 상자를 공으로 치면 말랑한 몸이 퍼지지 못함) */
            sbVisc(b, k->c, k->im, k->o->m3->bvel, h);   /* 박혔으면 점성으로 함께 움직임 */
            if (!sbEmbOk(b, rin)) continue;
            double ib = k->im, fr = 0; if (!sbEmb(b, k->c, rin, ib, mv, &fr, k->o->m3->bvel, h)) continue;
            if (ib > 0) {   /* 자리만 옮기고 속도는 다가오던 만큼만 없앰 (mv / h 를 속도로 주면 박힌 공이 아주 빠르게 튕겨 나감) */
                double L = sqrt(dot3g(mv, mv)), *bv = k->o->m3->bvel;
                if (L > 1e-12) { double m[3] = {mv[0] / L, mv[1] / L, mv[2] / L}, ap = -((bv[0] - bvc[0]) * m[0] + (bv[1] - bvc[1]) * m[1] + (bv[2] - bvc[2]) * m[2]); if (ap > 0) for (int a = 0; a < 3; a++) bv[a] += m[a] * ap * fr; }
                for (int a = 0; a < 3; a++) k->c[a] += mv[a]; bodyMove(k->o, mv);
            }
            b->hit = 1; b->hitId = k->o->id; k->o->m3->bcolN = boxN; k->o->m3->bcolWith = oi->id;
            { double p[3]; for (int a = 0; a < 3; a++) p[a] = (k->c[a] + bc[a]) / 2; hitPair3(oi, k->o, p); }
        }
        for (int j = 0; j < nb; j++) {   /* 틈이 넓은 상자: 다른 말랑한 몸의 겉 입자를 몸 틀의 상자 겉과 */
            SB *e = sbOf(B[j]); if (!e || j == i || !sbEmbOk(b, e->split ? e->pr : e->rad)) continue;   /* 틈이 들어오는 몸 전체보다 넓을 때만 (입자 하나는 이웃에 묶여 있어 틈으로 못 빠짐) */
            { double dd[3] = {bc[0] - e->c[0], bc[1] - e->c[1], bc[2] - e->c[2]}, R2 = br + (e->split ? 1e30 : e->rad * 1.6 + e->pr); if (dot3g(dd, dd) > R2 * R2) continue; }
            for (int q = 0; q < e->np; q++) { if (!e->surf[q] || sbNC(e, B[j]->soft, q)) continue; double mv[3], *y = &e->x[q * 3], *yp = &e->xp[q * 3], yv[3]; for (int a = 0; a < 3; a++) yv[a] = (y[a] - yp[a]) / h; if (sbEmb(b, y, e->pr, e->im, mv, NULL, yv, h)) { for (int a = 0; a < 3; a++) y[a] += mv[a]; sbCapV(y, yp, mv, yv, bvc, h); b->hit = e->hit = 1; b->hitId = B[j]->id; e->hitId = oi->id; hitPair3(oi, B[j], y); } }
        }
        /* 다른 말랑한 몸의 겉 입자는 칸 해시로 (전에는 내 겉 입자 × 그 몸의 겉 입자 전부 = 새총 판자 · 점토에서 초에 수천만 번) — 칸 = 닿는 거리 × 1.5 (이 걸음 안에 조금 움직여도 이웃 27 칸 안) */
        static struct { int *head, *nxt, *cc, T, capN, capC, on; double cs, lo[3], hi[3]; } HJ[64]; int nhj = nb < 64 ? nb : 64;
        for (int j = i + 1; j < nhj; j++) {
            HJ[j].on = 0; SB *e = sbOf(B[j]); if (!e) continue; double rr = b->pr + e->pr, rad = e->split ? 1e30 : e->rad * 1.6 + rr;
            { double dd[3] = {bc[0] - e->c[0], bc[1] - e->c[1], bc[2] - e->c[2]}, R2 = br + rad; if (dot3g(dd, dd) > R2 * R2) continue; }
            int T = 64; while (T < e->np * 2) T <<= 1;
            if (T > HJ[j].T) { HJ[j].T = T; HJ[j].head = jb_realloc(HJ[j].head, sizeof(int) * T); } else T = HJ[j].T;
            if (e->np > HJ[j].capN) { HJ[j].capN = e->np; HJ[j].nxt = jb_realloc(HJ[j].nxt, sizeof(int) * e->np); }
            if (e->np > HJ[j].capC) { HJ[j].capC = e->np; HJ[j].cc = jb_realloc(HJ[j].cc, sizeof(int) * 3 * e->np); }
            double cs = rr * 1.5, lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}; int *hd = HJ[j].head, *nx = HJ[j].nxt, *cc = HJ[j].cc, cnt = 0; for (int q = 0; q < T; q++) hd[q] = -1;
            for (int q = e->np - 1; q >= 0; q--) {
                if (!e->surf[q] || sbNC(e, B[j]->soft, q)) continue; const double *y = &e->x[q * 3]; int *c = &cc[q * 3]; cnt++;
                for (int a = 0; a < 3; a++) { c[a] = (int)floor(y[a] / cs); if (y[a] < lo[a]) lo[a] = y[a]; if (y[a] > hi[a]) hi[a] = y[a]; }
                unsigned hk = ((unsigned)(c[0] * 73856093) ^ (unsigned)(c[1] * 19349663) ^ (unsigned)(c[2] * 83492791)) & (T - 1); nx[q] = hd[hk]; hd[hk] = q;
            }
            if (!cnt) continue;
            for (int a = 0; a < 3; a++) { HJ[j].lo[a] = lo[a] - cs; HJ[j].hi[a] = hi[a] + cs; }   /* 이 상자 밖의 입자는 볼 것 없음 */
            HJ[j].cs = cs; HJ[j].on = 1;
        }
        for (int p = 0; p < b->np; p++) {
            if (sbNC(b, si, p)) continue; double *x = &b->x[p * 3], *xp = &b->xp[p * 3];
            for (int q = 0; q < nn; q++) {   /* 단단한 몸은 안쪽 입자와도 (겉만 보면 빠른 공이 겉을 지나 안으로 들어와 그대로 뚫고 나감) */
                BCache *k = &BCC[near[q]]; Obj *oj = k->o;
                double n[3], dep; if (!pbHitC(k, x, b->pr, n, &dep)) continue;
                double mu = sqrt(b->mu * (oj->m3->bfricSet ? oj->m3->bfric : 0.5));
                double ipp = b->im, ap = 0; for (int a = 0; a < 3; a++) ap -= (bvc[a] - oj->m3->bvel[a]) * n[a];   /* 덩어리 전체 (평균 속도) 가 다가오는 빠르기 */
                double vcap = -1; if (b->lk[p] && n[1] < -0.5 && ap < 1.0) {   /* 위에 얹힌 몸을 천천히 받칠 때만 */ ipp = b->im / (b->split ? b->kn[b->comp[p]] : b->np); vcap = (ap > 0 ? ap : 0) + 2 * BOX_G * boxGrav * h; }   /* 압축 한계에 닿은 마디는 그 조각 전체가 단단한 덩어리로 받침 (무거운 것도 밀어냄) — 몸 속도는 덩어리가 다가오던 만큼 + 중력 두 걸음까지만 (안 그러면 운동량이 생겨 맞은 몸이 튕겨 나감) */
                pbPush(x, xp, ipp, k, n, dep, h, mu, vcap); b->hit = 1; b->hitId = oj->id; for (int a = 0; a < 3; a++) b->rn[a] += n[a]; b->rc++; b->rIdNow = oj->id; b->re = fmax(oi->m3->be, oj->m3->be); oj->m3->bcolN = boxN; oj->m3->bcolWith = oi->id; hitPair3(oi, oj, x);
            }
            if (!b->surf[p]) continue;
            for (int k = 0; nm && k < nMBS; k++) {
                Memb *M = MBS[k]; int i0, i1, j0, j1; double rr = b->pr + M->pr; mbRange(M, x, rr, &i0, &i1, &j0, &j1);
                for (int jj = j0; jj <= j1; jj++) for (int ii = i0; ii <= i1; ii++) { int q = ii + jj * (M->nx + 1); if (ppHit(x, b->im, &M->x[q * 3], M->pin[q] ? 0 : M->im, rr)) { b->hit = 1; b->hitId = M->id; hitAdd(oi, boxN, M->id, x[0], x[1], x[2]); } }
            }
            for (int j = i + 1; j < nb; j++) {
                SB *e = sbOf(B[j]); if (!e) continue; double rr = b->pr + e->pr, rad = e->split ? 1e30 : e->rad * 1.6 + rr;
                { double dd[3] = {bc[0] - e->c[0], bc[1] - e->c[1], bc[2] - e->c[2]}, R2 = br + rad; if (dot3g(dd, dd) > R2 * R2) continue; }
                double dc[3] = {x[0] - e->c[0], x[1] - e->c[1], x[2] - e->c[2]}; if (dot3g(dc, dc) > rad * rad) continue;
                if (j < nhj) {   /* 칸 해시 (q 순서는 전과 같게 · 같은 칸이 해시로 겹치면 한 번만) */
                    if (!HJ[j].on || x[0] < HJ[j].lo[0] || x[0] > HJ[j].hi[0] || x[1] < HJ[j].lo[1] || x[1] > HJ[j].hi[1] || x[2] < HJ[j].lo[2] || x[2] > HJ[j].hi[2]) continue;
                    double cs = HJ[j].cs; int T = HJ[j].T, *hd = HJ[j].head, *nx = HJ[j].nxt, *cc = HJ[j].cc, c0 = (int)floor(x[0] / cs), c1 = (int)floor(x[1] / cs), c2 = (int)floor(x[2] / cs);
                    for (int dz = -1; dz <= 1; dz++) for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
                        int X = c0 + dx, Y = c1 + dy, Z = c2 + dz; unsigned hk = ((unsigned)(X * 73856093) ^ (unsigned)(Y * 19349663) ^ (unsigned)(Z * 83492791)) & (T - 1);
                        for (int q = hd[hk]; q >= 0; q = nx[q]) if (cc[q * 3] == X && cc[q * 3 + 1] == Y && cc[q * 3 + 2] == Z && ppHitX(x, xp, b->im, &e->x[q * 3], &e->xp[q * 3], e->im, rr, h)) { b->hit = e->hit = 1; b->hitId = B[j]->id; e->hitId = oi->id; }   /* 해시가 겹친 다른 칸은 건너뜀 (한 입자는 한 칸에만) */
                    }
                    continue;
                }
                for (int q = 0; q < e->np; q++) if (e->surf[q] && !sbNC(e, B[j]->soft, q) && ppHitX(x, xp, b->im, &e->x[q * 3], &e->xp[q * 3], e->im, rr, h)) { b->hit = e->hit = 1; b->hitId = B[j]->id; e->hitId = oi->id; }
            }
        }
        if (b->split && b->ncomp > 1) {   /* 같은 몸의 다른 조각끼리 (겉 입자 · 칸 = 입자 지름 해시) */
            static int *head, *nxt, capH, capN; int T = 1; while (T < b->np * 2) T <<= 1;
            if (T > capH) { capH = T; head = jb_realloc(head, sizeof(int) * T); } if (b->np > capN) { capN = b->np; nxt = jb_realloc(nxt, sizeof(int) * capN); }
            for (int q = 0; q < T; q++) head[q] = -1;
            double rs = 1e30; for (int q = 0; q < b->nc; q++) { double L2 = dot3g(&b->cl[q * 3], &b->cl[q * 3]); if (L2 < rs) rs = L2; }
            double rr = fmin(2 * b->pr, 0.9 * sqrt(rs)), cs = rr;   /* 쉴 때 이웃 간격보다 조금 작게 (입자 지름이 간격보다 커서 처음부터 겹침) */
            #define HK(X, Y, Z) ((unsigned)((X) * 73856093) ^ (unsigned)((Y) * 19349663) ^ (unsigned)((Z) * 83492791))
            for (int p = 0; p < b->np; p++) { if (!b->surf[p] || sbNC(b, si, p)) continue; int c[3]; for (int a = 0; a < 3; a++) c[a] = (int)floor(b->x[p * 3 + a] / cs); unsigned hk = HK(c[0], c[1], c[2]) & (T - 1); nxt[p] = head[hk]; head[hk] = p; }
            for (int p = 0; p < b->np; p++) {
                if (!b->surf[p] || sbNC(b, si, p)) continue; int c[3]; for (int a = 0; a < 3; a++) c[a] = (int)floor(b->x[p * 3 + a] / cs);
                for (int dz = -1; dz <= 1; dz++) for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++)
                    for (int q = head[HK(c[0] + dx, c[1] + dy, c[2] + dz) & (T - 1)]; q >= 0; q = nxt[q])
                        if (q > p && b->comp[q] != b->comp[p]) ppHitX(&b->x[p * 3], &b->xp[p * 3], b->im, &b->x[q * 3], &b->xp[q * 3], b->im, rr, h);
            }
            #undef HK
        }
    }
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k];
        for (int j = 0; j < nb; j++) {
            BCache *kc = &BCC[j]; if (kc->skip) continue; Obj *oj = kc->o; M3 *m = oj->m3;
            double *c = kc->c, rb = kc->rad + M->pr;
            if (c[1] - rb > M->y0 + 0.5 * fmax(M->w, M->d) || c[1] + rb < M->y0 - 2 * fmax(M->w, M->d)) continue;
            if (c[0] + rb < M->x0 - M->dx || c[0] - rb > M->x0 + M->w + M->dx || c[2] + rb < M->z0 - M->dz || c[2] - rb > M->z0 + M->d + M->dz) continue;
            int i0, i1, j0, j1; mbRange(M, c, rb, &i0, &i1, &j0, &j1);
            for (int jj = j0; jj <= j1; jj++) for (int ii = i0; ii <= i1; ii++) {
                int q = ii + jj * (M->nx + 1); double n[3], dep; if (!pbHitC(kc, &M->x[q * 3], M->pr, n, &dep)) continue;
                pbPush(&M->x[q * 3], &M->xp[q * 3], M->pin[q] ? 0 : M->im, kc, n, dep, h, 0, -1); m->bcolN = boxN; m->bcolWith = M->id; hitAdd(oj, boxN, M->id, M->x[q * 3], M->x[q * 3 + 1], M->x[q * 3 + 2]);
            }
        }
    }
    /* 4b. 이웃 묶음 — 부딪힘 뒤에 풂 (앞에서 풀면 바닥이 밀어 올린 마디를 다음 걸음에 이웃이 한꺼번에 되밀어 계속 통통 뜀) */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; Soft *s = B[i]->soft; double om = b->om, *G = b->G;
        if (s->cmin > 0) for (int p = 0; p < b->np; p++) if (b->lk[p]) b->lk[p]--;
        if (b->im > 0) {   /* 이웃 묶음 (XPBD · 강성 = 마디 질량 × ω² × 24) — 목표 틀(G)로 돌린 원래 벡터로 당김 (길이만 지키면 안으로 뒤집힌 움푹이가 그대로 남음 = setSquashable) */
            double at = b->im / (om * om * 24) / (h * h), w = 2 * b->im, k = b->im / (w + at), av = b->im / (om * om * 4) / (h * h), kv = b->im / (w + av);
            double zc = 0.4 + 0.6 * s->damp, kd = 0.5 * (1 - exp(-2 * zc * om * sqrt(24) * h));   /* 묶음 진동수 (ω√24) 의 감쇠비 · 감쇠 0 이어도 0.4 (아니면 바닥에서 멈추지 않고 계속 통통 뜀) */
            for (int q = 0; q < b->nc; q++) {
                if (!b->ok[q]) continue;
                double *u = &b->x[b->cs[q][0] * 3], *v = &b->x[b->cs[q][1] * 3], *r0 = &b->cl[q * 3];
                if (b->split) G = &b->kG[b->comp[b->cs[q][0]] * 9];
                double d[3] = {v[0] - u[0], v[1] - u[1], v[2] - u[2]}, L2 = dot3g(d, d), L = -1;   /* 세 묶음이 같은 d · 길이를 씀 (밀어 옮기면 다시 셈) — sqrt 한 번 */
                if (s->rup && !s->inv && !ARCADE) {   /* 장력 한계 (늘어난 배) · Force 한계 (setSelfResist · 양 끝 setVunerable) 를 넘으면 그 연결부가 끊어짐 */
                    double R2 = b->cll[q] * b->cll[q];
                    if (L2 > s->lim * s->lim * R2) { b->ok[q] = 0; b->cdirty = 1; continue; }
                    L = sqrt(L2); double ex = L - b->cll[q];
                    if (ex > 0) {
                        double F = ex * k / b->im / (h * h), lv = s->selfRes; int ia = b->cs[q][0], ib = b->cs[q][1];   /* 마디 질량 (1/im) × 옮긴 거리 / h² */
                        if (s->vul) { if (s->vul[ia] > 0 && (lv <= 0 || s->vul[ia] < lv)) lv = s->vul[ia]; if (s->vul[ib] > 0 && (lv <= 0 || s->vul[ib] < lv)) lv = s->vul[ib]; }
                        if (lv > 0 && F > lv) { b->ok[q] = 0; b->cdirty = 1; continue; }
                    }
                }
                if (s->cmin > 0) {   /* 압축 한계 (밀도) — 원래 길이의 cmin 배보다 짧아지지 않음 (더 누르면 그대로 밀어냄) */
                    if (L < 0) L = sqrt(L2); double Lm = s->cmin * b->cll[q];
                    if (L < Lm * 1.02 && L > 1e-12) { b->lk[b->cs[q][0]] = b->lk[b->cs[q][1]] = 2; if (L < Lm) { double c = (Lm - L) / L / 2; for (int e = 0; e < 3; e++) { u[e] -= d[e] * c; v[e] += d[e] * c; } for (int e = 0; e < 3; e++) d[e] = v[e] - u[e]; L = sqrt(dot3g(d, d)); } }
                }
                {   /* 길이 묶음 — 닿은 곳의 무게를 이웃으로 펴 줌 · 묶음 방향 상대 속도도 감쇠 (단단한 묶음이라 감쇠가 없으면 슈퍼볼처럼 튐) */
                    if (L < 0) L = sqrt(L2); if (L < 1e-12) continue;
                    double *up = &b->xp[b->cs[q][0] * 3], *vp = &b->xp[b->cs[q][1] * 3], rv = 0;
                    for (int e = 0; e < 3; e++) rv += (v[e] - vp[e] - u[e] + up[e]) * d[e];
                    double dl = -(L - b->cll[q]) / L * k - rv / (L * L) * kd; for (int e = 0; e < 3; e++) { u[e] -= d[e] * dl; v[e] += d[e] * dl; }
                }
                if (s->squash) continue;   /* setSquashable — 길이만: 안으로 뒤집힌 움푹이도 길이가 같아 그대로 남음 (피구공) */
                double ge[3]; mvR(G, r0, ge);   /* 방향 묶음 (약하게) — 목표 틀(G)로 돌린 원래 벡터 쪽으로: 뒤집힌 움푹이를 다시 폄 */
                for (int e = 0; e < 3; e++) { double C = (v[e] - u[e] - ge[e]) * kv; u[e] += C; v[e] -= C; }
            }
        }
        if (b->cdirty) {   /* 연결부가 반 넘게 끊긴 마디는 통째 떨어져 나감 (부스러기) — 아니면 남은 연결부가 모양 맞추기로 끌려가 맞은 구멍이 도로 닫힘 */
            int *tot = jb_calloc(sizeof(int) * 2 * b->np), *liv = tot + b->np;
            for (int q = 0; q < b->nc; q++) for (int e = 0; e < 2; e++) { tot[b->cs[q][e]]++; if (b->ok[q]) liv[b->cs[q][e]]++; }
            for (int q = 0; q < b->nc; q++) if (b->ok[q]) { int ia = b->cs[q][0], ib = b->cs[q][1]; if (liv[ia] * 2 < tot[ia] || liv[ib] * 2 < tot[ib]) b->ok[q] = 0; }
            free(tot); sbComps(b, s);   /* 조각을 다시 셈 */
        }
    }
    /* 5. 속도 = 움직인 만큼 · 감쇠 (소프트바디는 통째 움직임 (평행 + 돌림) 쪽으로 · 감쇠 → 2단계와 같은 비율) */
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; Soft *s = B[i]->soft;
        if (b->split) {   /* 조각마다 통째 움직임 쪽으로 감쇠 */
            int K = b->ncomp; double *VC = jb_calloc(sizeof(double) * 3 * K), *CC = jb_calloc(sizeof(double) * 3 * K), *LL = jb_calloc(sizeof(double) * 3 * K), *II = jb_calloc(sizeof(double) * 9 * K), vt[3] = {0, 0, 0};
            for (int p = 0; p < b->np; p++) { int c = b->comp[p]; for (int a = 0; a < 3; a++) { b->v[p * 3 + a] = (b->x[p * 3 + a] - b->xp[p * 3 + a]) / h; VC[c * 3 + a] += b->v[p * 3 + a] / b->kn[c]; CC[c * 3 + a] += b->x[p * 3 + a] / b->kn[c]; } }
            for (int p = 0; p < b->np; p++) {
                int c = b->comp[p]; double r[3] = {b->x[p * 3] - CC[c * 3], b->x[p * 3 + 1] - CC[c * 3 + 1], b->x[p * 3 + 2] - CC[c * 3 + 2]}, *v = &b->v[p * 3], *L = &LL[c * 3], *I = &II[c * 9];
                L[0] += r[1] * v[2] - r[2] * v[1]; L[1] += r[2] * v[0] - r[0] * v[2]; L[2] += r[0] * v[1] - r[1] * v[0];
                double r2 = dot3g(r, r); for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) I[a * 3 + e] += (a == e ? r2 : 0) - r[a] * r[e];
            }
            double f = 0.8 + 7.2 * s->k, z = 0.04 + 0.96 * s->damp, keep = exp(-2 * z * 2 * M_PI * f * h);
            for (int c = 0; c < K; c++) { double Ii[9], w[3] = {0, 0, 0}; if (b->kn[c] >= 3 && inv3(&II[c * 9], Ii)) mvR(Ii, &LL[c * 3], w); memcpy(&LL[c * 3], w, sizeof w); }
            for (int p = 0; p < b->np; p++) {
                int c = b->comp[p]; double *w = &LL[c * 3], r[3] = {b->x[p * 3] - CC[c * 3], b->x[p * 3 + 1] - CC[c * 3 + 1], b->x[p * 3 + 2] - CC[c * 3 + 2]};
                double vr[3] = {VC[c * 3] + w[1] * r[2] - w[2] * r[1], VC[c * 3 + 1] + w[2] * r[0] - w[0] * r[2], VC[c * 3 + 2] + w[0] * r[1] - w[1] * r[0]};
                for (int a = 0; a < 3; a++) { b->v[p * 3 + a] = vr[a] + (b->v[p * 3 + a] - vr[a]) * keep; vt[a] += b->v[p * 3 + a] / b->np; }
            }
            memcpy(b->vc, &VC[b->big * 3], sizeof b->vc); free(VC); free(CC); free(LL); free(II); continue;
        }
        double vc[3] = {0, 0, 0}, L[3] = {0, 0, 0}, I[9] = {0}, c[3] = {0, 0, 0};
        for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) { b->v[p * 3 + a] = (b->x[p * 3 + a] - b->xp[p * 3 + a]) / h; vc[a] += b->v[p * 3 + a] / b->np; c[a] += b->x[p * 3 + a] / b->np; }
        for (int p = 0; p < b->np; p++) {
            double r[3] = {b->x[p * 3] - c[0], b->x[p * 3 + 1] - c[1], b->x[p * 3 + 2] - c[2]}, *v = &b->v[p * 3];
            L[0] += r[1] * v[2] - r[2] * v[1]; L[1] += r[2] * v[0] - r[0] * v[2]; L[2] += r[0] * v[1] - r[1] * v[0];
            double r2 = dot3g(r, r); for (int a = 0; a < 3; a++) for (int e = 0; e < 3; e++) I[a * 3 + e] += (a == e ? r2 : 0) - r[a] * r[e];
        }
        double Ii[9], w[3] = {0, 0, 0}; if (inv3(I, Ii)) mvR(Ii, L, w);
        double f = 0.8 + 7.2 * s->k, z = 0.04 + 0.96 * s->damp, keep = exp(-2 * z * 2 * M_PI * f * h);
        for (int p = 0; p < b->np; p++) {
            double r[3] = {b->x[p * 3] - c[0], b->x[p * 3 + 1] - c[1], b->x[p * 3 + 2] - c[2]}, vr[3] = {vc[0] + w[1] * r[2] - w[2] * r[1], vc[1] + w[2] * r[0] - w[0] * r[2], vc[2] + w[0] * r[1] - w[1] * r[0]};
            for (int a = 0; a < 3; a++) b->v[p * 3 + a] = vr[a] + (b->v[p * 3 + a] - vr[a]) * keep;
        }
        memcpy(b->vc, vc, sizeof vc);
    }
    for (int i = 0; i < nb; i++) { SB *b = sbOf(B[i]); if (b) sbRestit(b, B[i], h); }   /* 5b. 반발계수 */
    for (int i = 0; i < nb; i++) { SB *b = sbOf(B[i]); if (b) sbPlastic(b, B[i]->soft, h); }   /* 6. 소성 변형 (탄성 < 1) */
    for (int i = 0; i < nb; i++) { SB *b = sbOf(B[i]); if (!b || !b->split) continue; for (int p = 0; p < b->np; p++) if (b->gone[p]) { memcpy(&b->x[p * 3], &b->xp[p * 3], sizeof(double) * 3); memset(&b->v[p * 3], 0, sizeof(double) * 3); } }   /* 사라진 마디는 그 자리에 멈춤 */
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k]; double keep = exp(-1.2 * h);
        for (int p = 0; p < M->np; p++) for (int a = 0; a < 3; a++) M->v[p * 3 + a] = M->pin[p] ? 0 : (M->x[p * 3 + a] - M->xp[p * 3 + a]) / h * keep;
    }
}
/* 걸음 앞: 사용자가 옮기거나 (setModelPos) 속도를 바꾼 (setVelocity · push) 것을 입자에 옮김 · 지워진 고무막 정리 */
static void wakPre(Obj **B, int nb) {
    for (int k = nMBS - 1; k >= 0; k--) mbValid(k);
    for (int i = 0; i < nb; i++) {
        SB *b = sbOf(B[i]); if (!b) continue; M3 *m = B[i]->m3; double P[3] = {B[i]->pos[0], B[i]->pos[1], m->z};
        double dp[3] = {P[0] - b->last[0], P[1] - b->last[1], P[2] - b->last[2]}, dv[3] = {m->bvel[0] - b->lastV[0], m->bvel[1] - b->lastV[1], m->bvel[2] - b->lastV[2]};
        if (dot3g(dp, dp) > 1e-18) for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) { b->x[p * 3 + a] += dp[a]; b->xp[p * 3 + a] += dp[a]; }
        if (dot3g(dv, dv) > 1e-18) for (int p = 0; p < b->np; p++) for (int a = 0; a < 3; a++) b->v[p * 3 + a] += dv[a];
        b->hit = 0;
    }
}
/* 걸음 뒤: 오브젝트 자리 · 돌림 · 속도 · 그리기 마디 (2단계 격자 u) · 고무막 모델 꼭짓점 */
static void wakSync(Obj **B, int nb) {
    for (int i = 0; i < nb; i++) {
        Obj *o = B[i]; SB *b = sbOf(o); if (!b) continue; M3 *m = o->m3; Soft *s = o->soft; softBox(o);
        double d[3]; mvR(b->R, b->bl, d);
        o->pos[0] = b->c[0] - d[0]; o->pos[1] = b->c[1] - d[1]; m->z = b->c[2] - d[2]; rotEul(b->R, m->rot);
        if (m->brot) memcpy(m->boff, b->bl, sizeof b->bl); else memcpy(m->boff, d, sizeof d);
        memcpy(m->bvel, b->vc, sizeof b->vc); b->last[0] = o->pos[0]; b->last[1] = o->pos[1]; b->last[2] = m->z; memcpy(b->lastV, m->bvel, sizeof b->lastV);
        if (b->hit) { m->bcolN = boxN; m->bcolWith = b->hitId; }
        double sc[3] = {o->scale[0], o->scale[1], m->sz};
        for (int p = 0; p < b->np; p++) {
            double w[3] = {b->x[p * 3] - b->c[0], b->x[p * 3 + 1] - b->c[1], b->x[p * 3 + 2] - b->c[2]}, l[3]; mvRT(b->R, w, l);
            for (int a = 0; a < 3; a++) { double k = fabs(sc[a]) > 1e-9 ? sc[a] : 1, u = (l[a] - b->r0[p * 3 + a]) / k / s->ext[a]; s->u[p * 3 + a] = (float)(b->split || s->el < 1 ? u : u > 1 ? 1 : u < -1 ? -1 : u); }   /* 조각은 멀리 날아갈 수 있어 자르지 않음 */
        }
        s->idle = 0;
    }
    for (int k = 0; k < nMBS; k++) {
        Memb *M = MBS[k]; Obj *o = obj_get(M->id); if (!o || !o->m3) continue; Model3 *md = M->md; double r = 1e-9;
        if (M->tdirty) { M->tdirty = 0; membTris(M); }
        for (int p = 0; p < M->np; p++) { double *v = md->v[p]; v[0] = M->x[p * 3] - o->pos[0]; v[1] = M->x[p * 3 + 1] - o->pos[1]; v[2] = M->x[p * 3 + 2] - o->m3->z; r = fmax(r, dot3g(v, v)); }
        md->rad = sqrt(r);
    }
}
static void membTris(Memb *M) {   /* 끊어진 연결부에 걸친 삼각형을 뺌 (윗면 · 아랫면) */
    int nx = M->nx;
    for (int P = 0; P < 2 && P < M->md->np; P++) {
        Part3 *pt = &M->md->p[P]; int n = 0;
        for (int t = 0; t < M->n0[P]; t++) {
            int cell = t / 2, i = cell % nx, j = cell / nx, a = i + j * (nx + 1), e = a + nx + 1, c = a + 1, L[3];
            if (t % 2 == 0) { L[0] = M->li[a * 4 + 1]; L[1] = M->li[e * 4]; } else { L[0] = M->li[a * 4]; L[1] = M->li[c * 4 + 1]; }
            L[2] = M->li[a * 4 + 2]; int ok = 1;
            for (int q = 0; q < 3; q++) if (L[q] >= 0 && !M->ok[L[q]]) ok = 0;
            if (!ok) continue;
            memcpy(pt->t[n], M->t0[P][t], sizeof(int) * 3); memcpy(pt->uv[n], M->u0[P][t], sizeof(float) * 6); n++;
        }
        pt->ntri = n;
    }
}
static PhysMat *matFind(const char *in) { for (int i = 0; in && i < nPMats; i++) if (PMATS[i].id == in) return &PMATS[i]; return NULL; }
static void membMake(Node *c, const char *in, const double *p, const double *wd, double k, const char *color, const char *mat) {
    PhysMat *t = matFind(mat); int adv = t && t->adv;
    double den = adv && t->aden > 0 ? t->aden : 1 / 0.22; int lo = adv && t->aden > 0 ? 2 : 6, hi = adv && t->aden > 0 ? 64 : 40;
    int nx = (int)lround(wd[0] * den), nz = (int)lround(wd[1] * den); if (nx < lo) nx = lo; if (nz < lo) nz = lo; if (nx > hi) nx = hi; if (nz > hi) nz = hi;
    int conn = adv && t->acon ? t->acon : 8;
    Memb *M = membOf(in); int inv = M ? M->inv : 0; double sres = M ? M->selfRes : 0;
    if (M && (M->nx != nx || M->nz != nz || M->conn != conn || fabs(M->w - wd[0]) > 1e-9 || fabs(M->d - wd[1]) > 1e-9)) { for (int q = 0; q < nMBS; q++) if (MBS[q] == M) { mbFree(M); MBS[q] = MBS[--nMBS]; break; } M = NULL; }
    Model3 *md = M ? M->md : m3_grid(nx, nz, wd[0] / nx, wd[1] / nz);
    double one[3] = {1, 1, 1}; modelPut(in, md, p, one, color, c);
    if (!M) {
        M = jb_calloc(sizeof(Memb)); M->id = in; M->md = md; M->nx = nx; M->nz = nz; M->np = (nx + 1) * (nz + 1); M->w = wd[0]; M->d = wd[1]; M->conn = conn;
        M->x = jb_alloc(sizeof(double) * 3 * M->np); M->xp = jb_alloc(sizeof(double) * 3 * M->np); M->v = jb_calloc(sizeof(double) * 3 * M->np); M->pin = jb_calloc(M->np);
        int cap = 4 * M->np; M->cs = jb_alloc(sizeof(int) * 2 * cap); M->cl = jb_alloc(sizeof(double) * cap); M->li = jb_alloc(sizeof(int) * 4 * M->np); M->vul = jb_calloc(sizeof(double) * M->np);
        for (int q = 0; q < 4 * M->np; q++) M->li[q] = -1;
        double dx = wd[0] / nx, dz = wd[1] / nz, dg = sqrt(dx * dx + dz * dz), pre = 0.985;   /* 조금 짧게 = 팽팽하게 당겨 둠 */
        for (int j = 0; j <= nz; j++) for (int i = 0; i <= nx; i++) {   /* 연결부 수: 4 = 가로 · 세로 · 6 = + 대각선 하나 · 8 = + 대각선 둘 (기본) */
            int a = i + j * (nx + 1);
            if (i < nx) { M->li[a * 4] = M->nc; M->cs[M->nc][0] = a; M->cs[M->nc][1] = a + 1; M->cl[M->nc++] = dx * pre; }
            if (j < nz) { M->li[a * 4 + 1] = M->nc; M->cs[M->nc][0] = a; M->cs[M->nc][1] = a + nx + 1; M->cl[M->nc++] = dz * pre; }
            if (i < nx && j < nz && conn >= 6) { M->li[a * 4 + 2] = M->nc; M->cs[M->nc][0] = a; M->cs[M->nc][1] = a + nx + 2; M->cl[M->nc++] = dg * pre; }
            if (i < nx && j < nz && conn >= 8) { M->li[a * 4 + 3] = M->nc; M->cs[M->nc][0] = a + 1; M->cs[M->nc][1] = a + nx + 1; M->cl[M->nc++] = dg * pre; }
        }
        M->ok = jb_alloc(M->nc ? M->nc : 1);
        for (int P = 0; P < 2 && P < md->np; P++) { Part3 *pt = &md->p[P]; M->n0[P] = pt->ntri; M->t0[P] = jb_alloc(sizeof(int) * 3 * (pt->ntri + 1)); M->u0[P] = jb_alloc(sizeof(float) * 6 * (pt->ntri + 1)); memcpy(M->t0[P], pt->t, sizeof(int) * 3 * pt->ntri); memcpy(M->u0[P], pt->uv, sizeof(float) * 6 * pt->ntri); }
        MBS = jb_realloc(MBS, sizeof(Memb *) * (nMBS + 1)); MBS[nMBS++] = M; M->inv = inv; M->selfRes = sres;
    }
    memset(M->ok, 1, M->nc ? M->nc : 1); M->torn = 0; M->tdirty = 1;   /* 같은 id 로 다시 = 평평하게 · 찢어진 것도 다시 붙음 */
    M->mat = t ? t->id : NULL; M->rup = adv && t->rup; M->lim = adv ? t->alim : 0; M->k = k; memcpy(M->P, p, sizeof M->P); snprintf(M->color, sizeof M->color, "%s", color);
    M->dx = wd[0] / nx; M->dz = wd[1] / nz; M->x0 = p[0] - wd[0] / 2; M->z0 = p[2] - wd[1] / 2; M->y0 = p[1];
    M->pr = 0.6 * fmax(M->dx, M->dz); M->im = M->np / (0.25 * wd[0] * wd[1]);
    M->alpha = 8e-3 * pow(10, 1 - 2 * k);   /* 강성 0 = 아주 늘어남 · 1 = 팽팽함 */
    for (int j = 0; j <= nz; j++) for (int i = 0; i <= nx; i++) {
        int a = i + j * (nx + 1); double *x = &M->x[a * 3];
        x[0] = M->x0 + i * M->dx; x[1] = p[1]; x[2] = M->z0 + j * M->dz; memcpy(&M->xp[a * 3], x, sizeof(double) * 3); M->v[a * 3] = M->v[a * 3 + 1] = M->v[a * 3 + 2] = 0;
        M->pin[a] = M->inv || i == 0 || j == 0 || i == nx || j == nz;   /* setSelfResist 0 = 불변 강체: 모든 마디를 고정 (평평한 판 그대로) */
    }
    for (int q = 0; q < M->np; q++) { md->v[q][0] = M->x[q * 3] - p[0]; md->v[q][1] = 0; md->v[q][2] = M->x[q * 3 + 2] - p[2]; }
    md->rad = 0;
    if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
}
static void setMembrane(Node *c, Env *env) {
    double p[3], wd[2]; mat13(c->args.v[0], env, p); mat12(c->args.v[1], env, wd);
    if (!(wd[0] > 0 && wd[1] > 0)) RT(c->args.v[1], "크기는 0 보다 커야 합니다");
    const char *id = idArg(c, 2, env); double k = numArg(c->args.v[3], env); if (!(k >= 0 && k <= 1)) RT(c->args.v[3], "강성은 0 ~ 1 입니다");
    char color[8]; colorArg(c->args.v[4], env, color);
    const char *in = jb_in(id); Memb *M = membOf(in);
    membMake(c, in, p, wd, k, color, M ? M->mat : NULL);
}
static void membMat(Node *c, Env *env) {   /* jook.setObjMaterialAs("고무막", "머티리얼") — setAdvMate 를 고무막에 (격자를 다시 만듦) */
    const char *in = jb_in(idArg(c, 0, env)); Memb *M = membOf(in); PhysMat *t = matOf(c, env, 1);
    if (t->adv && t->acon && t->acon != 4 && t->acon != 6 && t->acon != 8) RT(c->args.v[1], "고무막의 연결부 수는 4 · 6 · 8 입니다 (머티리얼 '%s' 은(는) %d 입니다 — 18 · 26 은 말랑한 몸용)", t->id, t->acon);
    double p[3], wd[2] = {M->w, M->d}, k = M->k; char color[8]; memcpy(p, M->P, sizeof p); memcpy(color, M->color, sizeof color);
    membMake(c, in, p, wd, k, color, t->id);
}
static Memb *membOf(const char *id) { for (int q = 0; q < nMBS; q++) if (MBS[q]->id == id) return MBS[q]; return NULL; }
static void membMake(Node *c, const char *in, const double *p, const double *wd, double k, const char *color, const char *mat);
static int membSelf(Node *c, const char *in, double f) {   /* 0 = 불변 강체 (평평하게 되돌리고 모든 마디 고정 · 찢어지지 않음) */
    Memb *M = membOf(in); if (!M) return 0; int was = M->inv; M->selfRes = f; M->inv = f == 0;
    if (M->inv != was) { double p[3], wd[2] = {M->w, M->d}; char color[8]; memcpy(p, M->P, sizeof p); memcpy(color, M->color, sizeof color); membMake(c, in, p, wd, M->k, color, M->mat); }
    return 1;
}
/* 격자 점 [x, y, z] (처음 만들 때 맨 왼쪽 아래 = [0, 0, 0] · 고무막은 [x, 0, z]) → 마디 번호 */
static double *vulAt(Node *c, Node *pa, Env *env, const char *id, int make) {
    const char *in = jb_in(id); Memb *M = membOf(in); double p[3]; mat13(pa, env, p); int g[3];
    for (int a = 0; a < 3; a++) { if (p[a] != floor(p[a])) RT(pa, "격자 점은 정수입니다 (받은 값: [%g, %g, %g])", p[0], p[1], p[2]); g[a] = (int)p[a]; }
    if (M) {
        if (g[1] != 0 || g[0] < 0 || g[2] < 0 || g[0] > M->nx || g[2] > M->nz) RT(pa, "고무막 '%s' 의 격자 점은 [0 ~ %d, 0, 0 ~ %d] 입니다 (받은 값: [%d, %d, %d])", id, M->nx, M->nz, g[0], g[1], g[2]);
        return &M->vul[g[0] + g[2] * (M->nx + 1)];
    }
    Obj *o = objOf(id, c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    Soft *s = o->soft; if (!s || s->dim != 3) RT(c, "'%s' 은(는) 고무막도 말랑한 3D 몸도 아닙니다 (setMembrane · 다섯째 칸이 있는 머티리얼)", id);
    int N0 = softN(s, 0), N1 = softN(s, 1);
    for (int a = 0; a < 3; a++) if (g[a] < 0 || g[a] > s->na[a]) RT(pa, "'%s' 의 격자 점은 [0 ~ %d, 0 ~ %d, 0 ~ %d] 입니다 (받은 값: [%d, %d, %d])", id, s->na[0], s->na[1], s->na[2], g[0], g[1], g[2]);
    if (!s->vul) { if (!make) return NULL; s->vul = jb_calloc(sizeof(double) * s->nn); }
    return &s->vul[g[0] + g[1] * N0 + g[2] * N0 * N1];
}
Value wak_query(Node *e, Env *env) {   /* wak.getVunerable([x, y, z], "id") */
    char *id = strArg(e->args.v[1], env); double *v = vulAt(e, e->args.v[0], env, id, 0); free(id); return v_num(v ? *v : 0);
}
/* 누르기 (3단계): 그 자리 둘레 입자에 속도 (단위/초 = 힘 / 100 · 가운데 쪽으로 · 고무막은 아래로) */
static void wakPokeSB(Obj *o, const double *p, double f) {
    SB *b = sbOf(o); if (!b) return; double d[3] = {b->c[0] - p[0], b->c[1] - p[1], b->c[2] - p[2]}, L = sqrt(dot3g(d, d)), sg = fmax(b->rad, 0.05) * 0.6;
    if (L < 1e-9) { d[0] = d[2] = 0; d[1] = -1; L = 1; }
    for (int i = 0; i < b->np; i++) { double *x = &b->x[i * 3], e[3] = {x[0] - p[0], x[1] - p[1], x[2] - p[2]}, w = exp(-dot3g(e, e) / (sg * sg)) * f / 100; for (int a = 0; a < 3; a++) b->v[i * 3 + a] += d[a] / L * w; }
}
static int wakPokeMemb(const char *id, const double *p, double f) {
    Memb *M = membOf(id); if (!M) return 0; double sg = 3 * fmax(M->dx, M->dz);
    for (int i = 0; i < M->np; i++) { if (M->pin[i]) continue; double *x = &M->x[i * 3], e[3] = {x[0] - p[0], 0, x[2] - p[2]}; M->v[i * 3 + 1] -= exp(-dot3g(e, e) / (sg * sg)) * f / 100; }
    return 1;
}
/* ---------- Fluwery (0.9.3c · Use Fluwery call fl; · obJector 의 액체 · 이름은 사용자) ----------
 *   PBF (Position Based Fluids · Macklin · Müller 2013): 입자마다 이웃 밀도가 처음 (정지) 밀도와 같아지게 위치를 고침 → 비압축 액체 · 부력 · 튐이 저절로
 *   fl.setLiquid([x, y, z], [w, h, d], "id", 색): 상자 안을 입자 (간격 fl.setSpacing · 기본 0.12) 로 채움 · fl.pour("id", [x, y, z], [vx, vy, vz], 초당 개수) 붓기 · fl.stopPour
 *   fl.setFluidMate("머티리얼", 점성, 표면장력) → jook.setObjMaterialAs("액체", "머티리얼") = 밀도 (머티리얼) · 점성 · 표면장력
 *   jook 몸 (상자 · 공 · 회전) · 소프트바디 입자 · 고무막 입자와 서로 밀어냄 (몸은 속도도 받음 = 뜨고 가라앉음) · 그림 = 입자 밀도의 등치면 (m3_iso) · 반투명 */
typedef struct Flu { const char *id; Model3 *md; int n, cap; double *x, *xp, *v, *lam, *dp, *rho; float *pw, *pg, *pr; int *nbr; unsigned char *nn; int *hc, *hs, *ho, hsz, reord, G[3], hmask; double glo[3], gih;
    double sp, h, h2, kp, kg, rho0, eps, wq, mass, dens, visc, ten, P[3]; char color[8]; int pour, spn; double ep[3], ev[3], rate, acc; double fI;
    float *fld; int fcap; double (*tri)[3]; int tcap; float *imp, *crn; unsigned char *slp; int nbAll; float *wup;
    int mode, emode, lvl, lnx, lny, lnz, gx, gz, nrp, hfresh; double hg, asd, fx0, fz0, fw, fd, y0, cx, cz, vol, tv, rpt, rp[16][5]; double *hh, *hv, *hd, *hn, *spa, *hp; double clar; double *su, *sw; double *hf, *hq, of0, oclr, ofm; int omet, uclar; double jx, jz, ja, jt; } Flu;   /* 0.9.6 액체 방식: mode = fl.setMode (FM_*) · emode = 지금 쓰는 방식 (거리 단순화 lvl 단계 아래) · lnx·lny·lnz = setLiquid 의 입자 격자 · 바닥 넓이 fx0 ~ fx0+fw · fz0 ~ fz0+fd · 바닥 y0
         · 높이장 gx × gz 칸 (cx × cz) · hh = 칸의 높이 (물 + 몸이 밀어낸 몫) · hv = 수면 빠르기 · hd = 몸이 밀어낸 높이 (지난 걸음) · hn = 이번 걸음 · vol = 물 부피 (입자가 아닐 때) · tv = 시각 · rp = visual 의 둥근 물결 [x, z, 시작, 높이, 빠르기] · asd = setAutoSimplify (id 마다 · −1 = 전체 값) */   /* slp = 조용한 걸음 수 (FLU_ZZ 이상 = 잠 · 계산 안 함) · nbAll = 다음 걸음에 잠든 입자 이웃도 다시 찾음 · wup = 벽 타고 오를 속도 (벽을 따라 위쪽 · 이 걸음) */   /* imp = 이 걸음에 벽 · 몸에 부딪힌 빠르기 (법선 × 속력 · 튀기기) */
static Flu **FLS; static int nFLS; static double FLU_SP = 0.12;
#define FLU_NB 64          /* 입자마다 이웃 수 한도 */
#define FLU_MAX 16000      /* 액체 하나의 입자 수 한도 */
#define FLU_TRI 400000     /* 표면 삼각형 한도 */
#define FLU_SHEET 17      /* 이웃 수가 이보다 적은 입자 = 얇은 물 (덩어리 속 ≈ 26 · 겉면 ≈ 17 · 한 겹 ≈ 8) */
#define FLU_SHEETK 1.8
#define FLU_RS 2.6        /* 표면 장의 입자 반지름 = 간격 × 이만큼 (클수록 겉면이 매끈 · 표면장력이 있는 물은 입자 하나하나의 혹이 보이지 않음 · 예전 2) */
#define FLU_CS 0.5         /* 표면 격자 칸 = 입자 간격 × 이만큼 (작을수록 폴리곤이 많고 매끈함) */
#define FLU_GMAX (128L * 128 * 128)   /* 표면 격자 칸 수 한도 (넘으면 칸을 키움) */
#define FLU_ZZ 36          /* 덩어리 속 입자가 이만큼 걸음 (0.6 초) 조용하면 잠 */
#define FLU_NNI 20         /* 이웃이 이만큼 이상 = 덩어리 속 (겉 · 벽 · 바닥에 닿은 입자는 늘 깨어 있음) */
static inline double fluW(const Flu *F, double r2) { if (r2 >= F->h2) return 0; double q = F->h2 - r2; return F->kp * q * q * q; }
static inline double fluG(const Flu *F, double r) { if (r >= F->h || r <= 1e-12) return 0; double q = F->h - r; return F->kg * q * q; }   /* spiky 기울기 크기 (r̂ 방향) */
static Flu *fluOf(const char *id) { for (int q = 0; q < nFLS; q++) if (FLS[q]->id == id) return FLS[q]; return NULL; }
static void fluFree(Flu *F) { free(F->hq); free(F->hf); free(F->su); free(F->sw); free(F->spa); free(F->hp); free(F->hh); free(F->hv); free(F->hd); free(F->hn); free(F->x); free(F->xp); free(F->v); free(F->lam); free(F->dp); free(F->rho); free(F->nbr); free(F->pw); free(F->pg); free(F->pr); free(F->nn); free(F->hc); free(F->hs); free(F->ho); free(F->fld); free(F->tri); free(F->imp); free(F->crn); free(F->slp); free(F->wup); free(F); }
static void fluGrow(Flu *F, int need) {
    if (need <= F->cap) return; int c = F->cap ? F->cap : 256; while (c < need) c *= 2; if (c > FLU_MAX) c = FLU_MAX; F->cap = c;
    F->x = jb_realloc(F->x, sizeof(double) * 3 * c); F->xp = jb_realloc(F->xp, sizeof(double) * 3 * c); F->v = jb_realloc(F->v, sizeof(double) * 3 * c); F->dp = jb_realloc(F->dp, sizeof(double) * 3 * c);
    F->lam = jb_realloc(F->lam, sizeof(double) * c); F->imp = jb_realloc(F->imp, sizeof(float) * 3 * c); F->crn = jb_realloc(F->crn, sizeof(float) * 3 * c); F->rho = jb_realloc(F->rho, sizeof(double) * c); F->nbr = jb_realloc(F->nbr, sizeof(int) * FLU_NB * c); F->pw = jb_realloc(F->pw, sizeof(float) * FLU_NB * c); F->pg = jb_realloc(F->pg, sizeof(float) * FLU_NB * c); F->pr = jb_realloc(F->pr, sizeof(float) * FLU_NB * c); F->nn = jb_realloc(F->nn, c); F->slp = jb_realloc(F->slp, c); F->wup = jb_realloc(F->wup, sizeof(float) * 3 * c); F->hc = jb_realloc(F->hc, sizeof(int) * c); F->hs = jb_realloc(F->hs, sizeof(int) * c);
}
static void fluCalib(Flu *F) {   /* 간격 sp 의 격자 가운데 입자의 밀도 = 정지 밀도 · 완화 ε · 표면 등치값 */
    F->h = 1.8 * F->sp; F->h2 = F->h * F->h; F->kp = 315.0 / (64 * M_PI * pow(F->h, 9)); F->kg = -45.0 / (M_PI * pow(F->h, 6)); double r0 = 0, g2 = 0; int R = 3;
    for (int z = -R; z <= R; z++) for (int y = -R; y <= R; y++) for (int x = -R; x <= R; x++) {
        double d2 = (x * x + y * y + z * z) * F->sp * F->sp; r0 += fluW(F, d2);
        double r = sqrt(d2), g = fluG(F, r); g2 += g * g;
    }
    F->rho0 = r0; F->eps = 0.15 * g2 / (r0 * r0); F->wq = fluW(F, 0.04 * F->h * F->h);
    double Rs = FLU_RS * F->sp, fc = 0;   /* 표면: 입자마다 (1 − r²/R²)³ 를 더한 장 · 격자 칸 가운데 값의 반 */
    for (int z = -R; z <= R; z++) for (int y = -R; y <= R; y++) for (int x = -R; x <= R; x++) {
        double d2 = ((x + 0.5) * (x + 0.5) + (y + 0.5) * (y + 0.5) + (z + 0.5) * (z + 0.5)) * F->sp * F->sp, q = 1 - d2 / (Rs * Rs); if (q > 0) fc += q * q * q;
    }
    F->fI = 0.5 * fc;
}
static inline unsigned fluHash(int x, int y, int z) { return (unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ (unsigned)z * 83492791u; }
static inline int fluKey(const Flu *F, int x, int y, int z) {   /* 칸 번호: 촘촘한 격자면 그대로 · 넓게 흩어졌으면 해시 (통 hmask + 1 개) */
    if (F->hmask) return (int)(fluHash(x, y, z) & (unsigned)F->hmask);
    return x + F->G[0] * (y + F->G[1] * z);
}
/* 둘레 칸 (반지름 R 칸) 의 입자 차례 구간들 — 촘촘한 격자 = x 로 이어진 줄 · 해시 = 겹치지 않는 통 */
static int fluRanges(const Flu *F, const int *c, int R, int (*rg)[2]) {
    int k = 0;
    if (F->hmask) {
        int seen[125], ns = 0; if (R > 2) R = 2;
        for (int z = c[2] - R; z <= c[2] + R; z++) for (int y = c[1] - R; y <= c[1] + R; y++) for (int x = c[0] - R; x <= c[0] + R; x++) {
            int h = fluKey(F, x, y, z), dup = 0; for (int u = 0; u < ns; u++) if (seen[u] == h) { dup = 1; break; } if (dup) continue; seen[ns++] = h;
            if (F->ho[h] < F->ho[h + 1]) { rg[k][0] = F->ho[h]; rg[k][1] = F->ho[h + 1]; k++; }
        }
        return k;
    }
    const int *G = F->G; int x0 = c[0] - R < 0 ? 0 : c[0] - R, x1 = c[0] + R >= G[0] ? G[0] - 1 : c[0] + R; if (x0 > x1) return 0;
    for (int z = c[2] - R; z <= c[2] + R; z++) { if (z < 0 || z >= G[2]) continue;
        for (int y = c[1] - R; y <= c[1] + R; y++) { if (y < 0 || y >= G[1]) continue;
            long row = G[0] * (y + (long)G[1] * z); int s0 = F->ho[row + x0], s1 = F->ho[row + x1 + 1]; if (s0 < s1) { rg[k][0] = s0; rg[k][1] = s1; k++; }
        } }
    return k;
}
static void fluCellOf(const Flu *F, const double *p, int *c) {
    for (int a = 0; a < 3; a++) { c[a] = (int)floor((p[a] - F->glo[a]) * F->gih); if (!F->hmask) { if (c[a] < 0) c[a] = 0; if (c[a] >= F->G[a]) c[a] = F->G[a] - 1; } }
}
/* ---- 액체 입자 고리를 여러 스레드로 (Fluwery) — 입자마다 자기 자리만 쓰는 고리 (야코비) 만 · 결과는 한 스레드와 똑같음
 *   스레드 수 = 코어 수 − 1 (≤ 7 · JDH_FLU_THREADS 로 바꿈 · 1 = 끔) · 쉴 때는 잠듦 · 입자가 적으면 (≤ 600) 그냥 한 스레드 · wasm 은 한 스레드 */
typedef struct { Flu *F; double ir, sc, att, hh, h6, gm, ad, pr, h; int nb; } FluCx;
typedef void (*PForFn)(void *, int, int);
static void pforT(int n, PForFn fn, void *cx, int mn);
#define pfor(n, fn, cx) pforT(n, fn, cx, 600)
#if defined(__wasm__) || defined(__EMSCRIPTEN__)
static void pforT(int n, PForFn fn, void *cx, int mn) { (void)mn; fn(cx, 0, n); }
void jb_set_max_core(int n) { (void)n; }   /* HTML: 스레드 없음 — 늘 1 */
int jb_core_count(void) { return 4096; }   /* HTML: run setCore 는 아무것도 하지 않음 (코어 밖 로그도 없음) */
void jb_pin_thread(const int *core, int n) { (void)core; (void)n; }
int jb_max_core(void) { return 1; }
#else
static int PF_NT = -1, PF_n, PF_gen, PF_left, PF_T = 1, PF_CORES, PF_USE, PF_SEEN0[257]; static PForFn PF_fn; static void *PF_cx;   /* (0.10.1) PF_USE = 쓰는 코어 수 (본 스레드 포함 · jaw.setMaxCore) · PF_T = 이번 나눔에 쓴 수 */
static pthread_mutex_t PF_M = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t PF_C = PTHREAD_COND_INITIALIZER, PF_D = PTHREAD_COND_INITIALIZER;
static void *pfWork(void *a) {
    jb_thread_prio(-1);   /* (0.10.1) 일꾼은 그리는 스레드보다 낮게 (코어를 다 차지해도 그리기가 밀리지 않게) */
    int k = (int)(intptr_t)a, seen = PF_SEEN0[k];   /* 나중에 만든 일꾼이 지난 일을 다시 하지 않게 (만들 때의 번호부터) */
    for (;;) {
        pthread_mutex_lock(&PF_M); while (PF_gen == seen) pthread_cond_wait(&PF_C, &PF_M);
        seen = PF_gen; PForFn fn = PF_fn; void *cx = PF_cx; int n = PF_n, T = PF_T; pthread_mutex_unlock(&PF_M);
        if (k < T) { int i0 = (int)((long long)n * k / T), i1 = (int)((long long)n * (k + 1) / T); if (i1 > i0) fn(cx, i0, i1); }   /* 코어 수를 줄였으면 남는 일꾼은 쉼 */
        pthread_mutex_lock(&PF_M); if (--PF_left == 0) pthread_cond_signal(&PF_D); pthread_mutex_unlock(&PF_M);
    }
    return NULL;
}
/* (0.10.1) 일꾼 만들기 · jaw.setMaxCore — want 0 = 자동 (코어 수 · 8 까지 · JDH_FLU_THREADS 가 있으면 그것) · 코어보다 크면 코어 수 · 일꾼은 모자랄 때만 더 만듦 (줄이면 남는 일꾼은 쉼) */
static void pfInit(int want) {
    if (!PF_CORES) {
#ifdef _WIN32
        const char *np = getenv("NUMBER_OF_PROCESSORS"); PF_CORES = np ? atoi(np) : 1;
#else
        PF_CORES = (int)sysconf(_SC_NPROCESSORS_ONLN);
#endif
        if (PF_CORES < 1) PF_CORES = 1; if (PF_CORES > 256) PF_CORES = 256;
    }
    int c = want;
    if (c <= 0) { const char *e = getenv("JDH_FLU_THREADS"); c = e && *e ? atoi(e) : PF_CORES; if (c > 8) c = 8; }
    if (c > PF_CORES) c = PF_CORES; if (c < 1) c = 1;
    if (PF_NT < 0) PF_NT = 0;
    while (PF_NT + 1 < c) { pthread_t t; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED); PF_SEEN0[PF_NT + 1] = PF_gen; int ok = !pthread_create(&t, &at, pfWork, (void *)(intptr_t)(PF_NT + 1)); pthread_attr_destroy(&at); if (!ok) break; PF_NT++; }
    PF_USE = c < PF_NT + 1 ? c : PF_NT + 1;
}
static pthread_mutex_t PF_I = PTHREAD_MUTEX_INITIALIZER;   /* (0.10.1) 처음 만들기는 한 번만 — 지형 굽기 스레드와 본 스레드가 동시에 처음 부르면 일꾼이 두 벌 생겨 PF_left 가 음수 → 영원히 기다림 */
static pthread_mutex_t PF_U = PTHREAD_MUTEX_INITIALIZER;   /* 다른 스레드가 쓰는 중이거나 안에서 또 부르면 한 스레드로 */
void jb_set_max_core(int n) {   /* 나눔이 도는 중이면 끝날 때까지 기다렸다 바꿈 (새 일꾼이 지난 일 번호를 받지 않게) */
    pthread_mutex_lock(&PF_I); pthread_mutex_lock(&PF_U);
    pfInit(n); pthread_mutex_unlock(&PF_U); pthread_mutex_unlock(&PF_I);
}
int jb_max_core(void) { pthread_mutex_lock(&PF_I); if (PF_NT < 0) pfInit(0); int u = PF_USE; pthread_mutex_unlock(&PF_I); return u; }
static void pforT(int n, PForFn fn, void *cx, int mn) {   /* mn = 이보다 적으면 한 스레드 */
    pthread_mutex_lock(&PF_I);
    if (PF_NT < 0) pfInit(0);
    pthread_mutex_unlock(&PF_I);
    if (!PF_NT || PF_USE <= 1 || n <= mn) { fn(cx, 0, n); return; }
    if (pthread_mutex_trylock(&PF_U)) { fn(cx, 0, n); return; }
    int T = PF_USE < PF_NT + 1 ? PF_USE : PF_NT + 1;
    pthread_mutex_lock(&PF_M); PF_fn = fn; PF_cx = cx; PF_n = n; PF_T = T; PF_left = PF_NT; PF_gen++; pthread_cond_broadcast(&PF_C); pthread_mutex_unlock(&PF_M);
    fn(cx, 0, (int)((long long)n / T));
    pthread_mutex_lock(&PF_M); while (PF_left) pthread_cond_wait(&PF_D, &PF_M); pthread_mutex_unlock(&PF_M);
    pthread_mutex_unlock(&PF_U);
}
#endif
void jb_pfor(int n, void (*fn)(void *, int, int), void *cx, int mn) { pforT(n, fn, cx, mn); }
static void flNb(void *cx, int i0, int i1) {
    Flu *F = cx;
    double h2 = F->h * F->h; int rg[125][2];
    for (int i = i0; i < i1; i++) {
        if (F->slp[i] >= FLU_ZZ && !F->nbAll) continue;   /* 잠든 입자: 목록 그대로 (자리가 안 바뀜) */
        double *p = &F->xp[i * 3]; int c[3], cnt = 0, *L = &F->nbr[i * FLU_NB]; fluCellOf(F, p, c);
        int nr = fluRanges(F, c, 1, rg);
        for (int t = 0; t < nr && cnt < FLU_NB; t++) for (int s2 = rg[t][0]; s2 < rg[t][1] && cnt < FLU_NB; s2++) {
            int j = F->hs[s2]; if (j == i) continue; double *q = &F->xp[j * 3], d0 = q[0] - p[0], d1 = q[1] - p[1], d2 = q[2] - p[2];
            if (d0 * d0 + d1 * d1 + d2 * d2 < h2) L[cnt++] = j;
        }
        F->nn[i] = (unsigned char)cnt;
    }
}
static void fluNeigh(Flu *F) {   /* 칸 크기 h 의 격자 (액체를 감싸는 상자 · 세어 늘어놓기 · 넓게 흩어지면 해시) → 입자마다 이웃 목록 */
    int n = F->n; double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int i = 0; i < n; i++) for (int a = 0; a < 3; a++) { double v = F->xp[i * 3 + a]; if (v < lo[a]) lo[a] = v; if (v > hi[a]) hi[a] = v; }
    F->gih = 1 / F->h; long tot = 1; for (int a = 0; a < 3; a++) { F->G[a] = (int)((hi[a] - lo[a]) * F->gih) + 1; tot *= F->G[a]; F->glo[a] = lo[a]; }
    F->hmask = 0;
    if (tot > 8L * n + 4096) { long hs = 1; while (hs < 2L * n) hs <<= 1; F->hmask = (int)(hs - 1); tot = hs; }   /* 몇 방울이 멀리 튐 → 빈 칸만 많은 격자 대신 해시 */
    if (tot + 1 > F->hsz) { F->hsz = (int)(tot + 1); F->ho = jb_realloc(F->ho, sizeof(int) * (F->hsz + 1)); }
    memset(F->ho, 0, sizeof(int) * (tot + 1));
    for (int i = 0; i < n; i++) { int c[3]; fluCellOf(F, &F->xp[i * 3], c); F->hc[i] = fluKey(F, c[0], c[1], c[2]); F->ho[F->hc[i] + 1]++; }
    for (long k = 0; k < tot; k++) F->ho[k + 1] += F->ho[k];
    { static int *fill; static long cf; if (tot > cf) { cf = tot; fill = jb_realloc(fill, sizeof(int) * cf); } memcpy(fill, F->ho, sizeof(int) * tot); for (int i = 0; i < n; i++) F->hs[fill[F->hc[i]]++] = i; }
    if (++F->reord >= 16) {   /* 가끔 입자를 칸 차례로 다시 늘어놓음 (이웃이 메모리에서도 가까움 = 캐시) */
        F->reord = 0; double *t = F->dp;
        double *arr[3] = {F->x, F->xp, F->v};
        for (int k = 0; k < 3; k++) { for (int s2 = 0; s2 < n; s2++) memcpy(&t[s2 * 3], &arr[k][F->hs[s2] * 3], sizeof(double) * 3); memcpy(arr[k], t, sizeof(double) * 3 * n); }
        double *arr1[2] = {F->lam, F->rho};   /* 잠든 입자는 λ · 밀도를 다시 안 구하므로 같이 옮김 */
        for (int k = 0; k < 2; k++) { for (int s2 = 0; s2 < n; s2++) t[s2] = arr1[k][F->hs[s2]]; memcpy(arr1[k], t, sizeof(double) * n); }
        { unsigned char *sl = (unsigned char *)F->crn; for (int s2 = 0; s2 < n; s2++) sl[s2] = F->slp[F->hs[s2]]; memcpy(F->slp, sl, n); }
        F->nbAll = 1;   /* 번호가 바뀜 → 잠든 입자 목록도 다시 */
        int *hc2 = (int *)F->imp; for (int s2 = 0; s2 < n; s2++) hc2[s2] = F->hc[F->hs[s2]]; memcpy(F->hc, hc2, sizeof(int) * n);
        for (int s2 = 0; s2 < n; s2++) F->hs[s2] = s2;
    }
    pfor(n, flNb, F);   /* 입자마다 이웃 목록 (자기 칸만 씀 → 여러 스레드) */
    F->nbAll = 0;
}
#define FLU_SPL 1.2   /* 이보다 빠르게 (단위/초) 부딪혀야 튐 */
#define FLU_RUN 0.3   /* 벽으로 이보다 빠르게 밀려와야 타고 오름 (잔잔한 물의 떨림은 빼고) */
static void fluSolidP(Flu *F, Obj **B, int nb, double h, int fin, int rec, int I0, int I1) {   /* 입자 I0 ~ I1 − 1 (fin 이 아니면 입자마다 자기 자리만 씀 → 여러 스레드) */
    double pr = 0.5 * F->sp, ip = F->mass > 0 ? 1 / F->mass : 0;
    for (int i = I0; i < I1; i++) {
        if (F->slp[i] >= FLU_ZZ) continue;   /* 잠든 입자 (몸이 다가오면 먼저 깨움) */
        double *x = &F->xp[i * 3], xo[3]; memcpy(xo, &F->x[i * 3], sizeof xo);
        for (int j = 0; j < nb; j++) {   /* 입자는 몸 밖으로 · 몸은 다가오던 속도만큼의 충격량만 받음 (위치로 밀면 가벼운 몸이 튕겨 나감) */
            BCache *k = &BCC[j]; if (k->skip) continue; double nr[3], dep; if (!pbHitC(k, x, pr, nr, &dep)) continue;
            if (!k->ball && dep > pr) {   /* 가운데가 상자 안: 가장 가까운 면이 아니라 들어온 쪽 면으로 (바닥에 붙은 벽 밑으로 새지 않게) */
                double dl[3] = {x[0] - k->c[0], x[1] - k->c[1], x[2] - k->c[2]}, dq[3] = {xo[0] - k->c[0], xo[1] - k->c[1], xo[2] - k->c[2]}, l[3], lo[3], nl[3] = {0, 0, 0};
                mvRT(k->R, dl, l); mvRT(k->R, dq, lo); int ax = -1; double best = 0;
                for (int a = 0; a < 3; a++) { double o = fabs(lo[a]) - k->h[a]; if (o > best) { best = o; ax = a; } }
                if (ax >= 0) { double s = lo[ax] < 0 ? -1 : 1; nl[ax] = s; dep = k->h[ax] + pr - l[ax] * s; mvR(k->R, nl, nr); }
            }
            double *bv = k->o->m3->bvel, vn = 0; for (int a = 0; a < 3; a++) vn += ((x[a] - xo[a]) / h - bv[a]) * nr[a];
            if (rec && vn < -FLU_SPL) { float *im = &F->imp[i * 3]; for (int a = 0; a < 3; a++) im[a] += (float)(nr[a] * -vn); }   /* 튀기기: 빠르게 부딪힌 입자 (풀기 뒤 일부 되튐) */
            if (rec && vn < -FLU_RUN && fabs(nr[1]) < 0.8) {   /* 벽 타고 오름: 벽에 밀려온 물은 벽을 따라 위로 (벽 쪽 운동량이 위로 바뀜) */
                double t[3] = {-nr[1] * nr[0], 1 - nr[1] * nr[1], -nr[1] * nr[2]}, tl = sqrt(dot3g(t, t)), sp2 = -vn - FLU_RUN; float *wu = &F->wup[i * 3];
                if (sp2 * sp2 > (double)wu[0] * wu[0] + (double)wu[1] * wu[1] + (double)wu[2] * wu[2]) for (int a = 0; a < 3; a++) wu[a] = (float)(t[a] / tl * sp2);
            }
            double w = ip + k->im;   /* 입자만 밖으로 (몸이 받는 힘은 fluBuoy 의 부력 + 부딪는 충격량) */
            for (int a = 0; a < 3; a++) x[a] += nr[a] * dep;
            if (fin && vn < -1.0 && k->im > 0 && ip > 0 && !ARCADE) {   /* ARCADE: 몸은 안 밂 */ double jn = -(vn + 1.0) / w;   /* 튀기는 것만 (가만히 받치는 힘은 부력이 함) */ for (int a = 0; a < 3; a++) bv[a] -= nr[a] * jn * k->im; }
        }
        for (int q = 0; q < nMBS && fin; q++) {
            Memb *M = MBS[q]; int i0, i1, j0, j1; if (x[1] > M->y0 + 3 * (M->w + M->d) || x[1] < M->y0 - 3 * (M->w + M->d)) continue;
            mbRange(M, x, pr + M->pr, &i0, &i1, &j0, &j1);
            for (int jj = j0; jj <= j1; jj++) for (int ii = i0; ii <= i1; ii++) { int a = ii + jj * (M->nx + 1); ppHit(x, ip, &M->x[a * 3], M->pin[a] || ARCADE ? 0 : M->im, pr + M->pr); }   /* ARCADE: 막은 안 밂 */
        }
    }
}
typedef struct { Flu *F; Obj **B; int nb, rec; double h; } FluSC;
static void flSolidCb(void *cx, int i0, int i1) { FluSC *X = cx; fluSolidP(X->F, X->B, X->nb, X->h, 0, X->rec, i0, i1); }
static void fluSolid(Flu *F, Obj **B, int nb, double h, int fin, int rec) {   /* jook 몸 · 고무막 · 소프트바디 입자와 서로 밀어냄 (몸 · 입자는 질량 비대로) · rec = 부딪힌 빠르기를 imp 에 (첫 번만) */
    double pr = 0.5 * F->sp, ip = F->mass > 0 ? 1 / F->mass : 0;
    if (fin) fluSolidP(F, B, nb, h, 1, rec, 0, F->n); else { FluSC X = {F, B, nb, rec, h}; pfor(F->n, flSolidCb, &X); }   /* 마지막 반복은 몸에 충격량도 줌 (한 스레드) */
    if (!F->n || !fin) return;
    double ih = F->gih; int rg[125][2];
    for (int j = 0; j < nb; j++) {   /* 소프트바디: 겉 입자마다 둘레 칸의 액체 입자 (fluNeigh 의 격자) */
        SB *b = sbOf(B[j]); if (!b) continue; double rr = pr + b->pr;
        for (int p = 0; p < b->np; p++) {
            if (!b->surf[p] || sbNC(b, B[j]->soft, p)) continue; double *y = &b->x[p * 3]; int c[3], R = (int)ceil(rr * ih), out = 0;
            for (int a = 0; a < 3; a++) { c[a] = (int)floor((y[a] - F->glo[a]) * ih); if (!F->hmask && (c[a] + R < 0 || c[a] - R >= F->G[a])) out = 1; } if (out) continue;
            int nr = fluRanges(F, c, R, rg);
            for (int t = 0; t < nr; t++) for (int s = rg[t][0]; s < rg[t][1]; s++) ppHit(&F->xp[F->hs[s] * 3], ip, y, ARCADE ? 0 : b->im, rr);   /* ARCADE: 말랑한 몸은 안 밂 */
        }
    }
}
static int cmpFloat(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static void fluBuoy(Flu *F, Obj **B, int nb, double h) {   /* 아르키메데스: 몸 둘레 물 높이 (아래에서 이어진 덩어리의 맨 위) 아래로 잠긴 몫 (4×4×4 점) → 액체 밀도 × 잠긴 부피 × g 위로 + 액체 속도 쪽 끌림 */
    if (ARCADE) return;   /* jook.setArcadePhysics: 부력 · 끌림 없음 */
    double g = BOX_G * boxGrav;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j]; if (k->skip || k->im <= 0) continue;
        double R = k->rad + 2 * F->h, top = -1e30, vf[3] = {0, 0, 0}, sw = 0, lo = 1e30; int ny = 0;
        static float *YS; static int YC; if (YC < F->n) { YC = F->n; YS = jb_realloc(YS, sizeof(float) * YC); }
        for (int i = 0; i < F->n; i++) {   /* 몸 둘레 기둥 안의 덩어리 입자 (이웃 8 이상 = 튄 물방울 아님) */
            double *x = &F->xp[i * 3], dx = x[0] - k->c[0], dz = x[2] - k->c[2]; if (dx * dx + dz * dz > R * R || F->nn[i] < 8) continue;
            if (fabs(x[1] - k->c[1]) < k->rad + F->h) { sw += 1; for (int a = 0; a < 3; a++) vf[a] += F->v[i * 3 + a]; }
            double *vi = &F->v[i * 3]; if (dx * dx + dz * dz < k->rad * k->rad || dot3g(vi, vi) > 1.44) continue; YS[ny++] = (float)x[1];   /* 수면은 몸 둘레 고리의 고인 물로만 (몸 위에 쌓이거나 옆면을 타고 흘러내리는 물 · 물줄기는 빼고) */
        }
        if (!ny) continue;
        qsort(YS, ny, sizeof(float), cmpFloat);   /* 수면 = 아래에서부터 끊기지 않고 이어진 물의 맨 위 (몸 위에 떨어져 쌓이는 물줄기는 몸 때문에 끊겨 빠짐 → 물줄기가 몸을 띄우지 않음) */
        lo = YS[0]; top = YS[0]; for (int q = 1; q < ny; q++) { if (YS[q] - top > 2 * F->h) break; top = YS[q]; }
        top += 0.5 * F->sp;
        double fr = 0; int N = 4, cnt = 0;
        for (int z = 0; z < N; z++) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
            double l[3] = {((x + 0.5) / N * 2 - 1), ((y + 0.5) / N * 2 - 1), ((z + 0.5) / N * 2 - 1)}, w[3];
            if (k->ball) { if (dot3g(l, l) > 1) continue; for (int a = 0; a < 3; a++) w[a] = l[a] * k->rad; }
            else { double s[3] = {l[0] * k->h[0], l[1] * k->h[1], l[2] * k->h[2]}; mvR(k->R, s, w); }
            double py = k->c[1] + w[1]; cnt++; if (py < top && py > lo - F->sp) fr += 1;
        }
        {   /* 몸 위에 얹힌 물의 무게 (수면보다 위 · 몸 바로 위 · 고인 물): 입자는 몸 밖으로만 밀리고 몸은 힘을 안 받았음 → 물줄기를 맞으면 쌓인 물만큼 눌려 가라앉음 */
            int on = 0; double r2 = k->rad * k->rad, yt = k->c[1] + k->rad + 6 * F->h;
            for (int i = 0; i < F->n; i++) { double *x = &F->xp[i * 3], dx = x[0] - k->c[0], dz = x[2] - k->c[2]; if (x[1] <= top || x[1] <= k->c[1] || x[1] > yt || dx * dx + dz * dz > r2) continue; double *vi = &F->v[i * 3]; if (dot3g(vi, vi) < 1.44) on++; }
            if (on) k->o->m3->bvel[1] -= on * F->mass * g * k->im * h;
        }
        if (!cnt || fr <= 0) continue;
        fr /= cnt; if (sw > 0) for (int a = 0; a < 3; a++) vf[a] /= sw;
        double V = k->ball ? 4.0 / 3 * M_PI * k->rad * k->rad * k->rad : 8 * k->h[0] * k->h[1] * k->h[2], *bv = k->o->m3->bvel;
        bv[1] += F->dens * V * fr * g * k->im * h;
        double dr = 1 - exp(-h * (1.5 + 6 * F->visc) * fr * F->dens * V * k->im);   /* 가벼운 몸일수록 빨리 액체 속도로 */
        for (int a = 0; a < 3; a++) bv[a] += (vf[a] - bv[a]) * dr;
    }
}
/* ---- 구역 바람 (sf.setWind([지점1], [지점2], [방향], 강도, 지속 ms, 통과)) — SteamFunk
 *   두 지점 사이 상자 안에서 방향 쪽으로 붊 · 강도 = 바람의 압력 q (= ½ρv² · 공기 ρ 1.2) → 바람 빠르기 w = √(2q/1.2) (3D 세계 단위/초 · 2D 는 × 100 화소/초)
 *   몸이 받는 힘 = q × (바람을 받는 넓이) × (상대 빠르기 / w)² — 바람보다 빨리 가면 더 밀지 않음 (2D 는 넓이 대신 길이 · 100 화소 = 1)
 *   통과 false = 오브젝트가 바람을 막음 (바람이 들어오는 쪽에 다른 몸이 있으면 그 뒤는 바람 그늘) · 지속 0 = 영원히
 *   jook 몸 · 2D colliders · SteamFunk 기체 · Fluwery 액체 모두 받음 */
typedef struct { double lo[3], hi[3], d[3], q, w, until; int pass, dim; } RWind;
#define RW_MAX 64
static RWind RW[RW_MAX]; static int nRW;
static void rwPrune(void) { double now = perf_now(); int k = 0; for (int i = 0; i < nRW; i++) if (RW[i].until <= 0 || now < RW[i].until) RW[k++] = RW[i]; nRW = k; }
/* p 에서 바람이 오는 쪽 (−d) 으로 구역 끝까지의 거리 */
static double rwUp(const RWind *r, const double *p) {
    double t = 1e300; for (int a = 0; a < r->dim; a++) { double u = -r->d[a]; if (u > 1e-12) t = fmin(t, (r->hi[a] - p[a]) / u); else if (u < -1e-12) t = fmin(t, (r->lo[a] - p[a]) / u); }
    return t > 0 ? t : 0;
}
/* 선분 p + t·u (0 < t < tm) 이 상자 (가운데 c · 반 크기 hf) 를 지나는가 */
static int rwSeg(const double *p, const double *u, double tm, const double *c, const double *hf, int D) {
    double t0 = 1e-6, t1 = tm;
    for (int a = 0; a < D; a++) {
        double lo = c[a] - hf[a] - p[a], hi = c[a] + hf[a] - p[a];
        if (fabs(u[a]) < 1e-12) { if (lo > 0 || hi < 0) return 0; continue; }
        double ta = lo / u[a], tb = hi / u[a]; if (ta > tb) { double w = ta; ta = tb; tb = w; }
        if (ta > t0) t0 = ta; if (tb < t1) t1 = tb; if (t0 > t1) return 0;
    }
    return 1;
}
/* 상자 (가운데 c · 반 크기 hf) 가 구역과 겹친 비율 */
static double rwFrac(const RWind *r, const double *c, const double *hf) {
    double f = 1; for (int a = 0; a < r->dim; a++) { double s = 2 * hf[a]; if (s < 1e-9) { if (c[a] < r->lo[a] || c[a] > r->hi[a]) return 0; continue; } double o = fmin(c[a] + hf[a], r->hi[a]) - fmax(c[a] - hf[a], r->lo[a]); if (o <= 0) return 0; f *= fmin(1, o / s); }
    return f;
}
static void rwBodyBox(Obj *o, double *c, double *hf) {   /* jook 몸의 세계 축 상자 (돌면 돌린 상자를 감싸는 것) */
    M3 *m = o->m3; bodyC(o, c);
    if (m->body == 2) { hf[0] = hf[1] = hf[2] = m->brad; return; }
    double h[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2};
    if (m->brot && (m->rot[0] != 0 || m->rot[1] != 0 || m->rot[2] != 0)) { double R[9]; rotMat(m->rot, R); for (int a = 0; a < 3; a++) hf[a] = fabs(R[a * 3]) * h[0] + fabs(R[a * 3 + 1]) * h[1] + fabs(R[a * 3 + 2]) * h[2]; }
    else memcpy(hf, h, sizeof h);
}
static void rwBodies3(Obj **B, int nb, double dt) {
    rwPrune(); if (!nRW || !nb) return;
    double (*C)[3] = jb_alloc(sizeof(double) * 6 * nb), (*H)[3] = C + nb;
    for (int i = 0; i < nb; i++) rwBodyBox(B[i], C[i], H[i]);
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k]; if (r->dim != 3) continue;
        double u[3] = {-r->d[0], -r->d[1], -r->d[2]};
        for (int i = 0; i < nb; i++) {
            M3 *m = B[i]->m3; double im = bodyInvM(B[i]); if (m->btrig || im <= 0 || sbOf(B[i])) continue;
            double f = rwFrac(r, C[i], H[i]); if (f <= 0) continue;
            double vr = r->w - dot3g(m->bvel, r->d); if (vr <= 0) continue;
            if (!r->pass) {   /* 바람 그늘: 가운데에서 바람이 오는 쪽으로 구역 끝까지 다른 몸이 있으면 막힘 */
                double tm = rwUp(r, C[i]); int sh = 0;
                for (int j = 0; j < nb && !sh; j++) { if (j == i || B[j]->m3->btrig) continue; double ex[3]; for (int a = 0; a < 3; a++) ex[a] = H[j][a]; sh = rwSeg(C[i], u, tm, C[j], ex, 3); }
                if (sh) continue;
            }
            double A = m->body == 2 ? 3.14159265 * m->brad * m->brad : fabs(r->d[0]) * 4 * H[i][1] * H[i][2] + fabs(r->d[1]) * 4 * H[i][0] * H[i][2] + fabs(r->d[2]) * 4 * H[i][0] * H[i][1];
            double x = vr / r->w, dv = fmin(vr, r->q * A * f * x * x * im * dt);
            for (int a = 0; a < 3; a++) m->bvel[a] += r->d[a] * dv;
        }
    }
    free(C);
}
static double rwLast2;
static void rwStep2(void) {   /* 2D colliders (그리기 틱마다) */
    double now = perf_now(), dt = (now - rwLast2) / 1000; rwLast2 = now; if (dt > 0.05) dt = 0.05;
    rwPrune(); if (!nRW || dt <= 0) return;
    int any = 0; for (int k = 0; k < nRW; k++) if (RW[k].dim == 2) any = 1; if (!any) return;
    Obj **O = NULL; int n = 0, cap = 0;
    FOR_OBJ(o) if (o->hasCol && live(o) && !o->ui) { if (n == cap) { cap = cap ? cap * 2 : 32; O = jb_realloc(O, sizeof(Obj *) * cap); } O[n++] = o; }
    double (*C)[3] = jb_alloc(sizeof(double) * 6 * (n ? n : 1)), (*H)[3] = C + n;
    for (int i = 0; i < n; i++) {
        Obj *o = O[i]; double an = o->angle * D2R, ca = fabs(cos(an)), sa = fabs(sin(an)), hx = fabs(o->colSize[0]) / 2, hy = fabs(o->colSize[1]) / 2;
        C[i][0] = o->pos[0] + o->colOff[0]; C[i][1] = o->pos[1] + o->colOff[1]; C[i][2] = 0; H[i][0] = ca * hx + sa * hy; H[i][1] = sa * hx + ca * hy; H[i][2] = 0;
    }
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k]; if (r->dim != 2) continue;
        double u[3] = {-r->d[0], -r->d[1], 0}, W = r->w * 100;
        for (int i = 0; i < n; i++) {
            Obj *o = O[i]; if (o->anchored) continue; double im = colInvM(o, 1); if (im >= 1e11) continue;
            double f = rwFrac(r, C[i], H[i]); if (f <= 0) continue;
            double vr = W - (o->vel[0] * r->d[0] + o->vel[1] * r->d[1]); if (vr <= 0) continue;
            if (!r->pass) {
                double tm = rwUp(r, C[i]); int sh = 0;
                for (int j = 0; j < n && !sh; j++) { if (j == i) continue; sh = rwSeg(C[i], u, tm, C[j], H[j], 2); }
                if (sh) continue;
            }
            double L = (fabs(r->d[0]) * 2 * H[i][1] + fabs(r->d[1]) * 2 * H[i][0]) / 100, x = vr / W, dv = fmin(vr, r->q * L * f * x * x * im * dt * 100);   /* 가속 (세계 단위) × 100 = 화소 */
            o->vel[0] += r->d[0] * dv; o->vel[1] += r->d[1] * dv; physKick(o);
        }
    }
    free(C); free(O);
}
static void rwFlu(Flu *F, Obj **B, int nb, double h) {   /* Fluwery: 입자 하나 (크기 sp · 밀도) 가 받는 힘 → 가속 q (vr/w)² / (밀도 × sp) */
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k]; if (r->dim != 3) continue;
        double u[3] = {-r->d[0], -r->d[1], -r->d[2]}, a0 = r->q / (fmax(F->dens, 0.01) * F->sp); int nbk = 0; Obj *bk[32]; double bc[32][3], bh[32][3];
        if (!r->pass) for (int j = 0; j < nb && nbk < 32; j++) { if (B[j]->m3->btrig) continue; rwBodyBox(B[j], bc[nbk], bh[nbk]); if (rwFrac(r, bc[nbk], bh[nbk]) > 0) bk[nbk++] = B[j]; }
        for (int i = 0; i < F->n; i++) {
            double *p = &F->x[i * 3], *v = &F->v[i * 3];
            if (p[0] < r->lo[0] || p[0] > r->hi[0] || p[1] < r->lo[1] || p[1] > r->hi[1] || p[2] < r->lo[2] || p[2] > r->hi[2]) continue;
            double vr = r->w - dot3g(v, r->d); if (vr <= 0) continue;
            if (nbk) { double tm = rwUp(r, p); int sh = 0; for (int j = 0; j < nbk && !sh; j++) sh = rwSeg(p, u, tm, bc[j], bh[j], 3); if (sh) continue; }
            double x = vr / r->w, dv = fmin(vr, a0 * x * x * h); for (int a = 0; a < 3; a++) v[a] += r->d[a] * dv;
        }
        (void)bk;
    }
}
static void flDens(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double ir = X->ir, att = X->att;
    for (int i = i0; i < i1; i++) {   /* 밀도 · λ (잠든 입자는 전의 값 그대로) */
            if (F->slp[i] >= FLU_ZZ) continue;
            double *p = &F->xp[i * 3], rho = fluW(F, 0), gi[3] = {0, 0, 0}, s2 = 0; int *L = &F->nbr[i * FLU_NB]; float *PW = &F->pw[i * FLU_NB], *PG = &F->pg[i * FLU_NB], *PR = &F->pr[i * FLU_NB];
            for (int u = 0; u < F->nn[i]; u++) {   /* 짝마다 W · 기울기 / r 을 남겨 둠 (아래 위치 고침이 같은 자리로 다시 씀) */
                double *q = &F->xp[L[u] * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r2 = dot3g(d, d), r = sqrt(r2), w = fluW(F, r2);
                rho += w; double gm = fluG(F, r) * ir, gr = r > 1e-12 ? gm / r : 0; PW[u] = (float)w; PG[u] = (float)gr; PR[u] = (float)r; for (int a = 0; a < 3; a++) gi[a] += gr * d[a]; s2 += gm * gm;
            }
            double C = rho * ir - 1; if (C < 0) C *= att;   /* 덜 빽빽하면 표면장력만큼만 당김 (0 = 당기지 않음) */
            F->rho[i] = rho; F->lam[i] = -C / (dot3g(gi, gi) + s2 + F->eps);
        }
}
static void flPos(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double sc = X->sc;
    for (int i = i0; i < i1; i++) {   /* 위치 고침 (야코비) */
            if (F->slp[i] >= FLU_ZZ) { F->dp[i * 3] = F->dp[i * 3 + 1] = F->dp[i * 3 + 2] = 0; continue; }
            double *p = &F->xp[i * 3], dp[3] = {0, 0, 0}, iwq = 1 / F->wq; int *L = &F->nbr[i * FLU_NB]; float *PW = &F->pw[i * FLU_NB], *PG = &F->pg[i * FLU_NB];
            for (int u = 0; u < F->nn[i]; u++) {
                int j = L[u]; double *q = &F->xp[j * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]};
                double wr = PW[u] * iwq, w2 = wr * wr, s = sc * w2 * w2, k = (F->lam[i] + F->lam[j] + s) * PG[u];
                for (int a = 0; a < 3; a++) dp[a] += k * d[a];
            }
            double dl = sqrt(dot3g(dp, dp)), mx = 0.5 * F->sp; if (dl > mx) for (int a = 0; a < 3; a++) dp[a] *= mx / dl;
            memcpy(&F->dp[i * 3], dp, sizeof dp);
        }
}
static void flXsph(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double ir = X->ir;
    for (int i = i0; i < i1; i++) {
        if (F->slp[i] >= FLU_ZZ) { F->dp[i * 3] = F->dp[i * 3 + 1] = F->dp[i * 3 + 2] = 0; continue; }
        double *p = &F->xp[i * 3], dv[3] = {0, 0, 0}; int *L = &F->nbr[i * FLU_NB];
        float *PW = &F->pw[i * FLU_NB]; (void)p;   /* 마지막 반복의 W (위치가 조금밖에 안 바뀜) */
        for (int u = 0; u < F->nn[i]; u++) { int j = L[u]; double w = PW[u] * ir; for (int a = 0; a < 3; a++) dv[a] += (F->v[j * 3 + a] - F->v[i * 3 + a]) * w; }
        memcpy(&F->dp[i * 3], dv, sizeof dv);
    }
}
/* (0.10.2 · 사용자: 「소용돌이 · 맥클린 & 뮬러 PBD」) 소용돌이 살리기 (vorticity confinement · Macklin & Müller 2013 5 절): ω_i = Σ (v_j − v_i) × ∇W_ij · η = Σ |ω_j| ∇W_ij · N = η / |η| · f = ε (N × ω_i)
 *   PBF 의 위치 보정 · XSPH 가 작은 소용돌이를 뭉개는 것을 되살림 (물이 휘감기며 도는 모양) · JDH_NOVORT=1 = 끔 */
static float *FL_OM; static int FL_OMN;
static void flVort1(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double ir = X->ir;
    for (int i = i0; i < i1; i++) { float *o = &FL_OM[i * 4]; o[0] = o[1] = o[2] = o[3] = 0; if (F->slp[i] >= FLU_ZZ) continue;
        const double *p = &F->x[i * 3], *vi = &F->v[i * 3]; int *L = &F->nbr[i * FLU_NB]; double w[3] = {0, 0, 0};
        for (int u = 0; u < F->nn[i]; u++) { int j = L[u]; const double *q = &F->x[j * 3]; double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (r < 1e-9 || r >= F->h) continue;
            double g = fluG(F, r) * ir / r, gW[3] = {d[0] * g, d[1] * g, d[2] * g}, dv[3] = {F->v[j * 3] - vi[0], F->v[j * 3 + 1] - vi[1], F->v[j * 3 + 2] - vi[2]};
            w[0] += dv[1] * gW[2] - dv[2] * gW[1]; w[1] += dv[2] * gW[0] - dv[0] * gW[2]; w[2] += dv[0] * gW[1] - dv[1] * gW[0]; }
        o[0] = (float)w[0]; o[1] = (float)w[1]; o[2] = (float)w[2]; o[3] = (float)sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]); }
}
static void flVort2(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double ir = X->ir, eps = X->pr, h = X->h;   /* pr 자리 = ε (이 걸음만) */
    for (int i = i0; i < i1; i++) { const float *oi = &FL_OM[i * 4]; if (F->slp[i] >= FLU_ZZ || oi[3] < 1e-6) continue;
        const double *p = &F->x[i * 3]; int *L = &F->nbr[i * FLU_NB]; double et[3] = {0, 0, 0};
        for (int u = 0; u < F->nn[i]; u++) { int j = L[u]; const double *q = &F->x[j * 3]; double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (r < 1e-9 || r >= F->h) continue;
            double g = fluG(F, r) * ir / r * FL_OM[j * 4 + 3]; for (int a = 0; a < 3; a++) et[a] += d[a] * g; }
        double el = sqrt(et[0] * et[0] + et[1] * et[1] + et[2] * et[2]); if (el < 1e-9) continue; for (int a = 0; a < 3; a++) et[a] /= el;
        double f[3] = {et[1] * oi[2] - et[2] * oi[1], et[2] * oi[0] - et[0] * oi[2], et[0] * oi[1] - et[1] * oi[0]};
        for (int a = 0; a < 3; a++) F->v[i * 3 + a] += h * eps * f[a]; }
}
static void flAdh(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double ad = X->ad, hh = X->hh, pr = X->pr, h = X->h; int nb = X->nb;
    for (int i = i0; i < i1; i++) {
            if (F->slp[i] >= FLU_ZZ) continue;
            double *x = &F->x[i * 3], *v = &F->v[i * 3];
            for (int j = 0; j < nb; j++) {
                BCache *k = &BCC[j]; if (k->skip) continue; double nr[3], dep; if (!pbHitC(k, x, hh, nr, &dep)) continue;
                double r = hh - dep; if (r < 0) r = 0; double f = 4 * (r / hh) * (1 - r / hh), vn = dot3g(v, nr);
                for (int a = 0; a < 3; a++) v[a] -= nr[a] * ad * f * h;
                if (r < pr * 1.6) { double dmp = 1 - exp(-h * 30 * F->visc); for (int a = 0; a < 3; a++) { double vt = v[a] - vn * nr[a]; v[a] -= vt * dmp; } }
            }
        }
}
static void flNorm(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double hh = X->hh;
    for (int i = i0; i < i1; i++) {   /* 법선 n_i = h Σ ∇W / ρ_j (덜 빽빽한 쪽 = 겉) · 잠든 입자 = 덩어리 속 = 0 */
            if (F->slp[i] >= FLU_ZZ) { F->dp[i * 3] = F->dp[i * 3 + 1] = F->dp[i * 3 + 2] = 0; continue; }
            double *p = &F->x[i * 3], nv[3] = {0, 0, 0}; int *L = &F->nbr[i * FLU_NB];
            float *PR = &F->pr[i * FLU_NB];   /* 지금 거리를 다시 잼 (그 뒤의 응집에서 씀) */
            for (int u = 0; u < F->nn[i]; u++) { int j = L[u]; double *q = &F->x[j * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = sqrt(dot3g(d, d)); PR[u] = (float)r; if (r < 1e-12 || r >= hh) continue; double k = hh * fluG(F, r) / (F->rho[j] > 1e-9 ? F->rho[j] : F->rho0) / r; for (int a = 0; a < 3; a++) nv[a] += k * d[a]; }
            memcpy(&F->dp[i * 3], nv, sizeof nv);
        }
}
#define FLU_CURV 0.3   /* 곡률 (겉면 법선 차이) 항의 몫: 1 이면 1/60 초 걸음에서 겉 입자가 진동해 (뻣뻣함) 떨림이 덩어리 속까지 퍼짐 · 0.3 = 방울 · 물줄기는 그대로 둥글고 잔잔한 물은 가라앉음 */
static void flTen(void *cx, int i0, int i1) {
    FluCx *X = cx; Flu *F = X->F; double hh = X->hh, h6 = X->h6, gm = X->gm, h = X->h;
    for (int i = i0; i < i1; i++) {
            if (F->slp[i] >= FLU_ZZ) continue;
            double *p = &F->x[i * 3], acc[3] = {0, 0, 0}, *ni = &F->dp[i * 3]; int *L = &F->nbr[i * FLU_NB];
            double sw = (sqrt(dot3g(ni, ni)) - 0.35) / 0.45; if (sw <= 0) continue; if (sw > 1) sw = 1;   /* 겉일수록 (법선이 클수록) 받음 · 덩어리 속 (법선 ≈ 0.2 = 잡음) 은 사방에서 당겨 알짜 0 이므로 안 받음 (받으면 압력 풀이와 다퉈 늘 떨림 → 잠들지 못함) */
            for (int u = 0; u < F->nn[i]; u++) {
                int j = L[u]; double *q = &F->x[j * 3], d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}, r = F->pr[i * FLU_NB + u]; if (r < 1e-12 || r >= hh) continue;
                double hr = hh - r, cc = 2 * r > hh ? hr * hr * hr * r * r * r : 2 * hr * hr * hr * r * r * r - hh * hh * hh * hh * hh * hh / 64, K = 2 * F->rho0 / (F->rho[i] + F->rho[j] + 1e-9);
                cc /= h6; double *nj = &F->dp[j * 3];
                double sj = (sqrt(dot3g(nj, nj)) - 0.35) / 0.45; sj = sj < 0 ? 0 : sj > 1 ? 1 : sj;   /* 속 이웃의 법선 = 잡음 → 0 으로 봄 */
                for (int a = 0; a < 3; a++) acc[a] -= gm * K * (cc * d[a] / r + FLU_CURV * (ni[a] * sw - nj[a] * sj));
            }
            for (int a = 0; a < 3; a++) F->v[i * 3 + a] += acc[a] * h * sw;
        }
}
static double FLU_VS = 0.1, FLU_VW = 0.3;   /* 이보다 느리면 조용함 · 이보다 빠른 깨어 있는 입자는 이웃을 깨움 (단위/초 · 간격 0.12 기준 · 간격에 비례) */
static void fluWake(Flu *F, int nb, double h) {
    int n = F->n, any = 0; for (int i = 0; i < n && !any; i++) any = F->slp[i] >= FLU_ZZ; if (!any) return;
    for (int j = 0; j < nb; j++) {   /* 움직이는 몸 (kinematic 포함): 몸 둘레 h + 이번 걸음 이동만큼 */
        BCache *k = &BCC[j]; if (k->skip) continue; double *bv = k->o->m3->bvel, sp = sqrt(dot3g(bv, bv));
        if (sp < 0.02 && !k->o->m3->bkin) continue; double m = F->h + 2 * sp * h;
        for (int i = 0; i < n; i++) { if (F->slp[i] < FLU_ZZ) continue; double nr[3], dep; if (pbHitC(k, &F->x[i * 3], m, nr, &dep)) F->slp[i] = 0; }
    }
    for (int k = 0; k < nRW; k++) { RWind *r = &RW[k]; if (r->dim != 3) continue;   /* 바람 구역 안 */
        for (int i = 0; i < n; i++) { double *p = &F->x[i * 3]; if (F->slp[i] >= FLU_ZZ && p[0] >= r->lo[0] && p[0] <= r->hi[0] && p[1] >= r->lo[1] && p[1] <= r->hi[1] && p[2] >= r->lo[2] && p[2] <= r->hi[2]) F->slp[i] = 0; } }
}
static void fluSleep(Flu *F) {   /* 걸음 끝: 덩어리 속에서 조용한 입자는 잠 · 빠른 입자는 이웃의 잠든 입자를 깨움 */
    int n = F->n; double k = F->sp / 0.12, vs = FLU_VS * k, vw = FLU_VW * k, vs2 = vs * vs, vw2 = vw * vw;
    for (int i = 0; i < n; i++) {
        double *v = &F->v[i * 3], s2 = dot3g(v, v);
        if (F->slp[i] >= FLU_ZZ) { if (s2 > vw2) F->slp[i] = 0; else { v[0] = v[1] = v[2] = 0; } continue; }   /* 잠든 입자가 밀렸으면 (소프트바디) 깸 */
        if (F->nn[i] >= FLU_NNI && s2 < vs2) { if (++F->slp[i] >= FLU_ZZ) v[0] = v[1] = v[2] = 0; } else F->slp[i] = 0;
    }
    for (int i = 0; i < n; i++) {
        if (F->slp[i] >= FLU_ZZ) continue; double *v = &F->v[i * 3]; if (dot3g(v, v) <= vw2) continue;
        int *L = &F->nbr[i * FLU_NB]; for (int u = 0; u < F->nn[i]; u++) if (F->slp[L[u]] >= FLU_ZZ) F->slp[L[u]] = 0;
    }
}
#define FLU_JET 0.4   /* 이보다 빠르게 모여들어야 솟음 (떨림은 빼고) */
static void flJet(void *cx, int i0, int i1) {   /* 위에 이웃이 거의 없는 겉 입자: 둘레 입자가 수평으로 다가오는 빠르기 (가중 평균) → 그 몫만큼 위로 (dp[1] = 원하는 위 속도 · 아니면 −1e9) */
    FluCx *X = cx; Flu *F = X->F; double k = 0.8 * X->ir, h = F->h;
    for (int i = i0; i < i1; i++) {
        F->dp[i * 3 + 1] = -1e9; int nn = F->nn[i]; if (nn < 10 || F->slp[i] >= FLU_ZZ) continue;   /* 튄 물방울은 빼고 덩어리 겉만 */
        double *p = &F->x[i * 3], *v = &F->v[i * 3], sw = 0, cv = 0; int *L = &F->nbr[i * FLU_NB], above = 0;
        for (int u = 0; u < nn; u++) {
            int j = L[u]; double *q = &F->x[j * 3], dx = p[0] - q[0], dz = p[2] - q[2], dy = q[1] - p[1], r = sqrt(dx * dx + dz * dz + dy * dy); if (r >= h || r < 1e-9) continue;
            if (dy > 0.3 * h) { if (++above > 1) break; continue; }
            double rh = sqrt(dx * dx + dz * dz); if (rh < 1e-9) continue; double w = 1 - r / h, *vj = &F->v[j * 3];
            cv += w * ((vj[0] - v[0]) * dx + (vj[2] - v[2]) * dz) / rh; sw += w;
        }
        if (above > 1 || sw <= 0) continue; double c = cv / sw - FLU_JET; if (c <= 0) continue;
        F->dp[i * 3 + 1] = fmin(k * c, 4.0);
    }
}
static void fluPourSpawn(Flu *F, double h) {   /* 붓기 (모든 방식 같음) */
    if (F->pour && F->n < FLU_MAX) {   /* 붓기: 붓는 방향에 수직인 작은 원판에서 입자를 냄 */
        F->acc += F->rate * h; double d[3] = {F->ev[0], F->ev[1], F->ev[2]}, L = sqrt(dot3g(d, d)), u[3], w[3];
        if (L < 1e-9) { d[0] = 0; d[1] = -1; d[2] = 0; L = 1; } for (int a = 0; a < 3; a++) d[a] /= L;
        double t[3] = {fabs(d[1]) < 0.9 ? 0 : 1, fabs(d[1]) < 0.9 ? 1 : 0, 0}; cross3(d, t, u); double ul = sqrt(dot3g(u, u)); for (int a = 0; a < 3; a++) u[a] /= ul; cross3(d, u, w);
        int k = 0, tot = (int)F->acc;
        /* (0.10.2) 원판 반지름 = 초당 개수 · 속도에 맞는 굵기 (입자 하나 = sp³ 부피) — 예전에는 늘 1.2 sp 라 많이 부으면 9 배쯤 겹쳐 서로 밀어내며 꼭지 밑에 둥근 덩어리가 생겼음 */
        double vs = L > 1e-6 ? L : 1, R0 = sqrt(F->rate * F->sp * F->sp * F->sp / (M_PI * vs)); if (R0 < 1.2 * F->sp || getenv("JDH_OLDPOUR")) R0 = 1.2 * F->sp;
        while (F->acc >= 1 && F->n < FLU_MAX) {   /* 이 걸음에 낸 것들은 흐르는 쪽으로 나눠 놓음 (한 점에 겹치면 서로 세게 밀어내 튐) · 원판 위는 해바라기 꼴 */
            F->acc -= 1; fluGrow(F, F->n + 1); int i = F->n++; F->spn++;
            double an = F->spn * 2.39996323, rr = R0 * sqrt((F->spn % 7 + 0.5) / 7.0);
            if (F->emode != 0 && !getenv("JDH_OLDSTREAM")) rr = 0;   /* (0.10.2 · 사용자: 「물줄기가 젤리 같음 · 이 높이에 중력이면 직선」) 높이장 · 보이기만: 물줄기 입자는 서로 밀지 않으므로 한 줄 (축) 위에 냄 — 원판에 흩뿌리면 겉면이 울퉁불퉁 출렁여 보였음 · 굵기는 그림에서 */
            double along = L * h * (k + 0.5) / (tot > 0 ? tot : 1); k++;
            for (int a = 0; a < 3; a++) { F->x[i * 3 + a] = F->ep[a] + (u[a] * cos(an) + w[a] * sin(an)) * rr + d[a] * along; F->v[i * 3 + a] = F->ev[a]; } F->slp[i] = 0; F->nn[i] = 5;   /* 5 = 물줄기 (그림에서 조금만 키움 · 높이장 방식에서는 이웃을 세지 않음) */
        }
    }
}
static void fluSub(Flu *F, Obj **B, int nb, double h) {
    double g = BOX_G * boxGrav;
    fluPourSpawn(F, h);
    int n = F->n; if (!n) return;
    fluWake(F, nb, h);   /* 움직이는 몸 · 바람 둘레의 잠든 입자를 깨움 */
    if (nRW) rwFlu(F, B, nb, h);   /* 구역 바람 */
    for (int i = 0; i < n; i++) { if (F->slp[i] < FLU_ZZ) F->v[i * 3 + 1] -= g * h; for (int a = 0; a < 3; a++) F->xp[i * 3 + a] = F->x[i * 3 + a] + F->v[i * 3 + a] * h; }
    fluNeigh(F);
    double ir = 1 / F->rho0, sc = -0.0015 / (F->eps / 0.15), att = 0.5 * F->ten;
    double tk = F->sp / 0.12;   /* 표면장력 · 부착의 가속은 입자 간격에 비례 (간격을 줄여 입자가 많아져도 같은 모양 · 같은 안정성) */
    FluCx X = {F, ir, sc, att, F->h, pow(F->h / 2, 6), 9.0 * F->ten * tk, 14.0 * F->ten * (0.4 + F->visc) * tk, 0.5 * F->sp, h, nb};   /* 여러 스레드로 나눠 도는 고리들 (입자마다 자기 칸만 씀 · 결과는 한 스레드와 같음) */
    memset(F->imp, 0, sizeof(float) * 3 * n); memset(F->crn, 0, sizeof(float) * 3 * n); memset(F->wup, 0, sizeof(float) * 3 * n); fluSolid(F, B, nb, h, 0, 1);   /* 벽을 뚫고 지나간 뒤에는 밖으로 밀려 나므로, 풀기 전 · 매 반복마다 몸 밖으로 */
    for (int it = 0; it < 4; it++) {
        pfor(n, flDens, &X);
        pfor(n, flPos, &X);
        for (int i = 0; i < n * 3; i++) F->xp[i] += F->dp[i];
        fluSolid(F, B, nb, h, it == 3, 0);
    }
    for (int i = 0; i < n; i++) for (int a = 0; a < 3; a++) F->v[i * 3 + a] = (F->xp[i * 3 + a] - F->x[i * 3 + a]) / h;
    if ((F->pour || F->spn) && !getenv("JDH_NOSTREAMDAMP")) {   /* (0.10.2 · 사용자: 「옆 속도 줄여」) 공중의 물줄기 (이웃 적음 · 아무것에도 안 닿음 · 붓는 쪽으로 움직임) 는 붓는 방향에 수직인 속도를 줄임 — 실제 물줄기처럼 곧게 (입자끼리 미는 힘 · 표면장력이 쌓여 S 자로 휘던 것) */
        double d[3] = {F->ev[0], F->ev[1], F->ev[2]}, L = sqrt(dot3g(d, d)); if (L < 1e-9) { d[0] = 0; d[1] = -1; d[2] = 0; L = 1; } for (int a = 0; a < 3; a++) d[a] /= L;
        double k = exp(-10.0 * h);
        for (int i = 0; i < n; i++) { if (F->nn[i] >= 12) continue; float *im = &F->imp[i * 3]; if (im[0] != 0 || im[1] != 0 || im[2] != 0) continue;
            double *v = &F->v[i * 3], vd = v[0] * d[0] + v[1] * d[1] + v[2] * d[2], vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (vv < 1e-6 || vd < 0.5 * vv) continue;
            for (int a = 0; a < 3; a++) { double pa = v[a] - vd * d[a]; v[a] = vd * d[a] + pa * k; } } }
    {   /* 튀기기: 벽 · 바닥 · 몸에 빠르게 부딪힌 입자는 그 빠르기의 일부로 되튀고 옆으로 흩어짐 (점성이 크면 덜 · 덩어리 속은 압력이 받으므로 겉 입자일수록 더) */
        double e = 0.42 * (1 - F->visc) * (1 - F->visc);
        for (int i = 0; i < n; i++) {
            float *im = &F->imp[i * 3]; double s2 = (double)im[0] * im[0] + (double)im[1] * im[1] + (double)im[2] * im[2]; if (s2 < 1e-6) continue;
            double sp = sqrt(s2), fs = F->nn[i] < 24 ? 1 - F->nn[i] / 30.0 : 0.2, k = e * fs; unsigned hsh = (unsigned)i * 2654435761u ^ (unsigned)F->spn * 40503u;
            double r1 = ((hsh >> 8) & 1023) / 1023.0 - 0.5, r2 = ((hsh >> 18) & 1023) / 1023.0 - 0.5;   /* 옆으로 조금씩 다르게 (같은 방울로 뭉치지 않게) */
            double nv[3] = {im[0] / sp, im[1] / sp, im[2] / sp}, t[3] = {fabs(nv[1]) < 0.9 ? 0 : 1, fabs(nv[1]) < 0.9 ? 1 : 0, 0}, u[3], w[3]; cross3(nv, t, u); double ul = sqrt(dot3g(u, u)); for (int a = 0; a < 3; a++) u[a] /= ul; cross3(nv, u, w);
            for (int a = 0; a < 3; a++) F->v[i * 3 + a] += im[a] * k + (u[a] * r1 + w[a] * r2) * sp * k * 0.8;
        }
        double ec = (1 - F->visc) * (1 - F->visc);   /* 왕관 물보라: 빠르게 떨어지며 물에 들어가는 몸 둘레 고리의 겉 물이 위 · 밖으로 (점성이 크면 덜) */
        for (int j = 0; j < nb; j++) {
            BCache *k = &BCC[j]; if (k->skip || k->im <= 0) continue; double bs = -k->o->m3->bvel[1]; if (bs < 2 * FLU_SPL) continue;
            double R = k->rad, ring = R + 4 * F->sp + 0.3 * R;
            for (int i = 0; i < n; i++) {
                double *x = &F->x[i * 3], dx = x[0] - k->c[0], dz = x[2] - k->c[2], d = sqrt(dx * dx + dz * dz);
                if (d < 0.5 * R || d > ring || x[1] < k->c[1] - R - 2 * F->sp || x[1] > k->c[1] + 0.5 * R || F->nn[i] > 24) continue;
                double f = 1 - fmax(0, d - R) / (ring - R); float *c2 = &F->crn[i * 3];
                double up = 0.75 * bs * f, out = 0.5 * bs * f; if (up > c2[1]) c2[1] = (float)up; c2[0] = (float)(dx / d * out); c2[2] = (float)(dz / d * out);
            }
        }
        for (int i = 0; i < n; i++) { float *cr = &F->crn[i * 3]; if (cr[0] == 0 && cr[1] == 0 && cr[2] == 0) continue; double *v = &F->v[i * 3]; for (int a = 0; a < 3; a++) { double want = cr[a] * ec; if ((want > 0 && v[a] < want) || (want < 0 && v[a] > want)) v[a] = want; } }
        double kw = 1.0 * ec * fmin(1, 1.5 / fmax(F->dens, 0.01));   /* 벽 타고 오름: 가볍고 묽을수록 높이 (수은 · 꿀은 거의 안 오름) */
        for (int i = 0; i < n; i++) {
            float *wu = &F->wup[i * 3]; double s2 = (double)wu[0] * wu[0] + (double)wu[1] * wu[1] + (double)wu[2] * wu[2]; if (s2 < 1e-8) continue;
            double sp = sqrt(s2), t[3] = {wu[0] / sp, wu[1] / sp, wu[2] / sp}, *v = &F->v[i * 3], cur = dot3g(v, t), want = kw * sp; if (cur < 0.6 * want) for (int a = 0; a < 3; a++) v[a] += t[a] * (want - cur);
        }
        FluCx J = {F, ec}; pfor(n, flJet, &J);   /* 뾰족한 물마루: 겉에서 물이 옆으로 모여드는 곳은 위로 솟음 (물결끼리 만남 · 벽에서 되튄 물결) */
        for (int i = 0; i < n; i++) { double up = F->dp[i * 3 + 1]; if (up > F->v[i * 3 + 1]) F->v[i * 3 + 1] = up; }
    }
    fluBuoy(F, B, nb, h);
    double c = 0.02 + 0.5 * F->visc;   /* XSPH 점성: 이웃 속도 쪽으로 */
    pfor(n, flXsph, &X);
    for (int i = 0; i < n * 3; i++) { F->v[i] += c * F->dp[i]; F->x[i] = F->xp[i]; }
    if (!getenv("JDH_NOVORT")) { if (n > FL_OMN) { FL_OMN = n * 2; FL_OM = jb_realloc(FL_OM, sizeof(float) * 4 * FL_OMN); }
        static double ve = -1; if (ve < 0) { const char *e = getenv("JDH_VORT"); ve = e ? atof(e) : 1.0; }
        FluCx V = X; V.pr = ve * F->sp * 6 * (1 - fmin(0.9, F->visc)); pfor(n, flVort1, &V); pfor(n, flVort2, &V); }   /* ε = 입자 간격 × 6 m/s (점성이 크면 줄임) */
    { double vm = 4 * F->h / h; if (vm < 20) vm = 20; double vm2 = vm * vm;   /* 안전: 한 걸음에 h 의 4 배보다 빨리 날아가지 않음 (겹쳐 생긴 입자가 터지듯 튀는 것 막음) */
      for (int i = 0; i < n; i++) { double *v = &F->v[i * 3], s2 = dot3g(v, v); if (s2 > vm2) { double k = vm / sqrt(s2); v[0] *= k; v[1] *= k; v[2] *= k; } } }
    if (F->ten > 0) {   /* 부착 (벽 타고 오름 · 적심): 몸 겉에서 h 안의 입자를 겉 쪽으로 당김 (세기 = 표면장력 × (0.4 + 점성) · 가운데 h/2 에서 가장 셈) + 벽 따라 미끄러짐을 점성만큼 줄임 */
        pfor(n, flAdh, &X);
    }
    if (F->ten > 0) {   /* 표면장력 (Akinci 2013): 응집 (가까우면 밀고 h/2 근처에서 가장 세게 당김) + 곡률 (겉면 법선 차이) → 가는 줄 · 얇은 막이 방울로 뭉침 */
        pfor(n, flNorm, &X);
        pfor(n, flTen, &X);
    }
    fluSleep(F);
    int w = 0;   /* 아주 아래로 떨어진 입자는 버림 */
    for (int i = 0; i < n; i++) { if (F->x[i * 3 + 1] < -60) continue; if (w != i) { memcpy(&F->x[w * 3], &F->x[i * 3], sizeof(double) * 3); memcpy(&F->v[w * 3], &F->v[i * 3], sizeof(double) * 3); F->nn[w] = F->nn[i]; F->slp[w] = F->slp[i]; F->lam[w] = F->lam[i]; F->rho[w] = F->rho[i]; } w++; }
    if (w != n) F->nbAll = 1;   /* 번호가 바뀜 → 이웃 목록 다시 */
    F->n = w;
}
/* (0.10.2 · 「물줄기가 젤리 같음 · 이 높이에 중력이면 직선 · 실제 물 사진 따라」) 수도꼭지 물줄기 (사진 · 연속 방정식): 유리 기둥처럼 매끈하고 곧으며
   떨어질수록 빨라지는 만큼 가늘어짐 — 단면 넓이 × 빠르기 = 붓는 양 → 반지름 r = √(붓는 양 / (π · 빠르기))
   높이장 · 보이기만 방식에서 아직 아무것에도 닿지 않은 물줄기 입자 (nn 5) 는 장에 찍지 않고, 입자 차례 (= 낸 차례) 를 이은 선을 따라 둥근 기둥을 만듦 (입자가 휘면 기둥도 휨 · JDH_OLDSTREAM=1 예전) */
static void fluTriS(Flu *F, int *nt, const double *a, const double *b, const double *c, const double *na, const double *nb_, const double *nc, double fa, double fb, double fc);
static int fluCoh(const Flu *F, int i) {
    static int off = -1; if (off < 0) off = getenv("JDH_OLDSTREAM") != NULL;
    return !off && F->emode != 0 && F->nn && F->nn[i] == 5 && F->v;
}
static void fluStreamOut(Flu *F, int *nt, double (*P)[4], int m) {   /* 점 m 개 (아래 → 위 · 낸 차례) 를 이은 둥근 기둥 · 반지름은 점마다 */
    enum { SEG = 16 };
    static double (*Q)[4]; static int cq; if (m + 2 > cq) { cq = m + 64; Q = jb_realloc(Q, sizeof(double) * 4 * cq); }
    memcpy(Q, P, sizeof(double) * 4 * m);   /* 고르게: 이웃 평균 (끝 점은 그대로) */
    for (int k = 1; k + 1 < m; k++) for (int a = 0; a < 4; a++) Q[k][a] = 0.25 * P[k - 1][a] + 0.5 * P[k][a] + 0.25 * P[k + 1][a];
    /* (0.10.2 · 사용자: 「떨어지는 도중의 물줄기도 현실적으로」) 고른 간격으로 다시 나눔 (아래쪽 입자 간격 ≈ 2 cm 은 물결보다 성김) — 꼭지 (위 끝) 부터 잰 길이 sv */
    static double (*U)[5]; static int cu; double L = 0; for (int k = m - 1; k > 0; k--) L += sqrt((Q[k][0] - Q[k - 1][0]) * (Q[k][0] - Q[k - 1][0]) + (Q[k][1] - Q[k - 1][1]) * (Q[k][1] - Q[k - 1][1]) + (Q[k][2] - Q[k - 1][2]) * (Q[k][2] - Q[k - 1][2]));
    double ds = fmax(0.0025, Q[m - 1][3] * 0.5); int nu = (int)(L / ds) + 2; if (nu > 800) { nu = 800; ds = L / (nu - 2); } if (nu < 2) nu = 2;
    if (nu > cu) { cu = nu + 64; U = jb_realloc(U, sizeof(double) * 5 * cu); }
    { int k = m - 1; double acc = 0, seg = 0; int u = 0;
      for (double sv = 0; u < nu; sv += ds) { while (k > 0) { seg = sqrt((Q[k][0] - Q[k - 1][0]) * (Q[k][0] - Q[k - 1][0]) + (Q[k][1] - Q[k - 1][1]) * (Q[k][1] - Q[k - 1][1]) + (Q[k][2] - Q[k - 1][2]) * (Q[k][2] - Q[k - 1][2])); if (acc + seg >= sv || k == 1) break; acc += seg; k--; }
          double t = seg > 1e-9 ? fmin(1, fmax(0, (sv - acc) / seg)) : 0; if (k == 0) t = 0; int k0 = k, k1 = k > 0 ? k - 1 : 0;
          for (int a = 0; a < 4; a++) U[u][a] = Q[k0][a] + (Q[k1][a] - Q[k0][a]) * t; U[u][4] = fmin(sv, L); u++; if (sv >= L) break; }
      nu = u; }
    if (nu < 2) return;
    static int calm = -1; if (calm < 0) calm = getenv("JDH_CALMSTREAM") != NULL;
    double tv = F->tv, rate = F->rate > 1 ? F->rate : 140, v0 = sqrt(F->ev[0] * F->ev[0] + F->ev[1] * F->ev[1] + F->ev[2] * F->ev[2]); if (v0 < 0.3) v0 = 0.3; (void)rate;
    double prevU[3] = {1, 0, 0}; int have = 0;
    static double (*R)[SEG][6]; static int cr; if (nu > cr) { cr = nu + 64; R = jb_realloc(R, sizeof(double) * 6 * SEG * cr); }
    for (int k = 0; k < nu; k++) {
        double t[3]; int k0 = k > 0 ? k - 1 : k, k1 = k + 1 < nu ? k + 1 : k; for (int a = 0; a < 3; a++) t[a] = U[k1][a] - U[k0][a];   /* 아래로 향함 (U[0] = 꼭지) */
        double tl = sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]); if (tl < 1e-9) { t[0] = 0; t[1] = -1; t[2] = 0; tl = 1; } for (int a = 0; a < 3; a++) t[a] /= tl;
        double u[3]; if (!have) { double ref[3] = {fabs(t[1]) < 0.9 ? 0 : 1, fabs(t[1]) < 0.9 ? 1 : 0, 0}; cross3(t, ref, u); have = 1; }
        else { double pr = prevU[0] * t[0] + prevU[1] * t[1] + prevU[2] * t[2]; for (int a = 0; a < 3; a++) u[a] = prevU[a] - pr * t[a]; }   /* 비틀림 없이 옮김 */
        double ul = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); if (ul < 1e-9) { u[0] = 1; u[1] = 0; u[2] = 0; ul = 1; } for (int a = 0; a < 3; a++) u[a] /= ul; memcpy(prevU, u, sizeof u);
        double w[3]; cross3(t, u, w);
        /* 실제 물줄기 (사진): 꼭지에서는 매끈 → 떨어질수록 겉에 잔물결 (표면장력이 키우는 굵기 출렁임 · 파장 ≈ 9 × 반지름) 이 커지며 물과 같이 아래로 흐름
           + 꼭지 구멍 모양 때문에 단면이 살짝 납작해졌다 돌아오는 출렁임 (2 갈래 · 길이 따라 돎) — 시간에 따라 흘러 반사 줄이 반짝임 */
        double r0 = U[k][3], sv = U[k][4], vh = sqrt(v0 * v0 + 2 * 9.8 * fmax(0, sv)), tsec = sv > 0 ? (vh - v0) / 9.8 : 0, lam = 9.0 * r0;
        double grow = calm ? 0 : fmin(0.16, 0.012 + 0.9 * tsec * tsec + 0.25 * tsec), ph = 6.283185307 * (sv / lam) - 6.283185307 * tv * vh / lam;
        double amp1 = grow * (0.6 * sin(ph) + 0.4 * sin(1.7 * ph + 1.3)), amp2 = calm ? 0 : fmin(0.08, 0.02 + 0.5 * tsec) * cos(sv / (14 * r0) * 6.283185307 - tv * 3.1);
        double dr = grow * 6.283185307 / lam * (0.6 * cos(ph) + 0.68 * cos(1.7 * ph + 1.3)) * r0;   /* 길이 방향 기울기 (법선용) */
        for (int j = 0; j < SEG; j++) { double an = j * 6.283185307 / SEG, c = cos(an), sn = sin(an), rr = r0 * (1 + amp1 + amp2 * cos(2 * an)); double nr[3];
            for (int a = 0; a < 3; a++) nr[a] = u[a] * c + w[a] * sn - t[a] * dr;
            double nl = sqrt(nr[0] * nr[0] + nr[1] * nr[1] + nr[2] * nr[2]); for (int a = 0; a < 3; a++) { R[k][j][a + 3] = nr[a] / nl; R[k][j][a] = U[k][a] + (u[a] * c + w[a] * sn) * rr; } }
    }
    for (int k = 0; k + 1 < nu; k++) for (int j = 0; j < SEG; j++) { int j1 = (j + 1) % SEG;
        const double *a0 = R[k][j], *a1 = R[k][j1], *b0 = R[k + 1][j], *b1 = R[k + 1][j1];
        fluTriS(F, nt, a0, b0, a1, a0 + 3, b0 + 3, a1 + 3, 0, 0, 0); fluTriS(F, nt, a1, b0, b1, a1 + 3, b0 + 3, b1 + 3, 0, 0, 0); }
    for (int e = 0; e < 2; e++) { int k = e ? nu - 1 : 0, kk = e ? nu - 2 : 1; double c[3] = {U[k][0], U[k][1], U[k][2]}, nn[3];   /* 끝 마개 */
        for (int a = 0; a < 3; a++) nn[a] = U[k][a] - U[kk][a]; double l = sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]); if (l < 1e-9) continue; for (int a = 0; a < 3; a++) nn[a] /= l;
        for (int j = 0; j < SEG; j++) { int j1 = (j + 1) % SEG; fluTriS(F, nt, c, R[k][j], R[k][j1], nn, R[k][j] + 3, R[k][j1] + 3, 0, 0, 0); } }
}
static double fluDropK(void) { static double k = -1; if (k < 0) { const char *e = getenv("JDH_SPLASH"); k = e ? atof(e) : 0.35; } return k; }   /* 이어진 물줄기의 튀는 몫 (보통 물방울 대비) */
/* (0.10.2) 튄 물방울: 반지름 2.5 ~ 5 mm 의 작은 방울 · 날아가는 쪽으로 빠르기만큼 늘임 (사진 속 물방울 꼬리) — 입자 하나 (간격³) 의 물이지만 그림은 실제 방울 크기 */
static void fluDrops(Flu *F, int *nt) {
    static int off = -1; if (off < 0) off = getenv("JDH_OLDSTREAM") != NULL; if (off || !F->nn || !F->v || F->emode == 0) return;
    enum { DS = 8, DR = 4 };
    for (int i = 0; i < F->n; i++) { if (F->nn[i] != 1) continue;
        const double *x = &F->x[i * 3], *v = &F->v[i * 3]; double vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        unsigned h = (unsigned)i * 2654435761u; double r = 0.0025 + 0.0025 * ((h >> 8) & 255) / 255.0, st = 1 + fmin(0.3, vv * 0.0015 / r);   /* (0.10.2 · 「알갱이 모양이 중력 무시」) 작은 물방울은 표면장력으로 거의 공 (쌀알처럼 길게 늘이던 것) · 빠를 때만 살짝 */
        double ob = 1 - 0.14 * (r / 0.005);   /* 크면 아래위로 살짝 납작 (공기 · 무게) */
        double t[3] = {0, 1, 0}; if (vv > 1e-6) for (int a = 0; a < 3; a++) t[a] = v[a] / vv;
        double ref[3] = {fabs(t[1]) < 0.9 ? 0 : 1, fabs(t[1]) < 0.9 ? 1 : 0, 0}, u[3], w[3]; cross3(t, ref, u); double ul = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); for (int a = 0; a < 3; a++) u[a] /= ul; cross3(t, u, w);
        double P[DR + 1][DS][6];
        for (int j = 0; j <= DR; j++) { double th = M_PI * j / DR, cz = cos(th), sz = sin(th);
            for (int k = 0; k < DS; k++) { double ph = 6.283185307 * k / DS, cx = cos(ph) * sz, cy = sin(ph) * sz;
                for (int a = 0; a < 3; a++) { double nrm = u[a] * cx + w[a] * cy + t[a] * cz; P[j][k][a + 3] = nrm; P[j][k][a] = x[a] + (u[a] * cx + w[a] * cy) * r + t[a] * cz * r * st; }
                P[j][k][1] = x[1] + (P[j][k][1] - x[1]) * ob; P[j][k][4] /= ob; { double nl = sqrt(P[j][k][3] * P[j][k][3] + P[j][k][4] * P[j][k][4] + P[j][k][5] * P[j][k][5]); for (int a = 3; a < 6; a++) P[j][k][a] /= nl; } } }
        for (int j = 0; j < DR; j++) for (int k = 0; k < DS; k++) { int k1 = (k + 1) % DS;
            const double *a0 = P[j][k], *a1 = P[j][k1], *b0 = P[j + 1][k], *b1 = P[j + 1][k1];
            if (j > 0) fluTriS(F, nt, a0, b0, a1, a0 + 3, b0 + 3, a1 + 3, 0, 0, 0);
            if (j < DR - 1) fluTriS(F, nt, a1, b0, b1, a1 + 3, b0 + 3, b1 + 3, 0, 0, 0); }
    }
}
static void fluStream(Flu *F, int *nt) {
    int n = F->n, m = 0; if (!F->v || !F->nn) return;
    static double (*P)[4]; static int cap; if (n + 2 > cap) { cap = n + 64; P = jb_realloc(P, sizeof(double) * 4 * cap); }
    double q = F->sp * F->sp * F->sp, rate = F->rate > 1 ? F->rate : 140, v0 = sqrt(F->ev[0] * F->ev[0] + F->ev[1] * F->ev[1] + F->ev[2] * F->ev[2]); if (v0 < 0.3) v0 = 0.3;
    double Rb = 0.8 * sqrt(rate * q / (M_PI * v0));   /* (0.10.2 · 사용자: 「또 고추처럼」) 굵기는 거의 고르게: 꼭지 바로 아래만 살짝 좁아지고 (최소 0.85 배) 그 아래는 같은 굵기 */
    #define SRAD(vv) (Rb * fmax(0.85, sqrt(v0 / fmax(v0, (vv)))))
    for (int i = 0; i < n; i++) { if (!fluCoh(F, i)) continue; const double *x = &F->x[i * 3], *v = &F->v[i * 3]; double vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (vv < 0.05) vv = 0.05;
        if (m && hypot(hypot(x[0] - P[m - 1][0], x[1] - P[m - 1][1]), x[2] - P[m - 1][2]) > 0.25 + 0.2 * vv) { if (m >= 2) fluStreamOut(F, nt, P, m); m = 0; }   /* 끊긴 곳 (붓기를 멈췄다 다시) = 따로 */
        P[m][0] = x[0]; P[m][1] = x[1]; P[m][2] = x[2]; P[m][3] = SRAD(vv); m++; }
    if (m >= 2) {   /* 아래 끝: 수면 아래로 조금 더 (불투명한 물이면 물속 몫은 잘림 · 끝 마개가 수면 위에 둥글게 보이지 않게) */
        double d[3] = {P[0][0] - P[1][0], P[0][1] - P[1][1], P[0][2] - P[1][2]}, l = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l > 1e-9) { memmove(P + 1, P, sizeof(double) * 4 * m); for (int a = 0; a < 3; a++) P[0][a] = P[1][a] + d[a] / l * 4 * F->sp; P[0][3] = P[1][3]; m++; } }
    if (F->pour && m) {   /* 꼭지 끝까지 */
        double L = sqrt(F->ev[0] * F->ev[0] + F->ev[1] * F->ev[1] + F->ev[2] * F->ev[2]); if (L < 1e-6) L = 1;
        P[m][0] = F->ep[0]; P[m][1] = F->ep[1]; P[m][2] = F->ep[2]; P[m][3] = SRAD(L); m++; }
    #undef SRAD
    if (m >= 2) fluStreamOut(F, nt, P, m);
}
typedef struct { Flu *F; double *lo, cs, Rs; int *N, Rc; double boost; const double *px; double tr2; } FluMx;
static void flSplat(void *cx, int z0, int z1) {   /* 입자 → 장 (z 가 z0 ~ z1 − 1 인 판만) · 튄 물방울: 이웃이 적은 입자는 더 크게 더해 혼자서도 겉면이 생김 (원래는 덩어리 겉면 값에 못 미쳐 안 보였음) */
    FluMx *X = cx; Flu *F = X->F; double *lo = X->lo, cs = X->cs, Rs = X->Rs, boost = X->boost; int *N = X->N, Rc = X->Rc;
    for (int i = 0; i < F->n; i++) {
        /* (0.10.2) 공중의 물줄기 입자는 속도 반대쪽으로 늘여 찍음 (다음 입자까지의 간격만큼 · 최대 8 점) — 빨라질수록 입자 사이가 벌어져 물줄기가 중간에 사라지던 것 */
        int nn0 = F->nn ? F->nn[i] : 30, ns = 1; double sv[3] = {0, 0, 0};
        if (fluCoh(F, i)) continue;   /* (0.10.2) 이어진 물줄기는 fluStream 이 매끈한 기둥으로 그림 */
        if (nn0 == 7 && F->emode != 0 && !getenv("JDH_OLDSTREAM")) continue;
        if (nn0 == 1 && F->emode != 0 && !getenv("JDH_OLDSTREAM")) continue;   /* 튄 물방울은 fluDrops 가 작은 방울로 그림 (2 cm 입자 덩어리가 혹처럼 보였음) */   /* 물속으로 파고든 물줄기 (물속 · 수면 위로 둥근 혹이 비치던 것) */
        if (nn0 < 12 && F->v && (F->pour || F->spn) && !getenv("JDH_NOSTREAK")) { const double *v = &F->v[i * 3]; double vv = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (vv > 0.2) { double rt = F->rate > 1 ? F->rate : 140, Ls = fmin(vv * 7 / rt, 0.6); ns = (int)ceil(Ls / (0.5 * F->sp)); if (ns > 24) ns = 24; if (ns < 1) ns = 1; for (int a = 0; a < 3; a++) sv[a] = -v[a] / vv * Ls / ns; } }
        for (int si = 0; si < ns; si++) {
        double pS[3] = {X->px[i * 3] + sv[0] * si, X->px[i * 3 + 1] + sv[1] * si, X->px[i * 3 + 2] + sv[2] * si};
        if (si && F->pour) { double e[3] = {pS[0] - F->ep[0], pS[1] - F->ep[1], pS[2] - F->ep[2]}, d[3] = {F->ev[0], F->ev[1], F->ev[2]}; if (e[0] * d[0] + e[1] * d[1] + e[2] * d[2] < 0) break; }   /* 꼭지 위로는 늘이지 않음 */
        const double *p = pS; int cz = (int)lround((p[2] - lo[2]) / cs); if (cz + Rc < z0 || cz - Rc >= z1) continue;
        int nn = nn0; double wgt = nn < 8 ? 1 + boost * ((8 - nn) / 8.0) * ((8 - nn) / 8.0) : 1;
        if (nn < FLU_SHEET) { double ws = 1 + FLU_SHEETK * (FLU_SHEET - nn) / (double)FLU_SHEET; if (ws > wgt) wgt = ws; }   /* 얇게 퍼진 물 (한두 겹): 장 값이 덩어리 겉면 값에 못 미쳐 구멍이 숭숭 → 이웃이 적을수록 조금 더 더함 */
        if (ns > 1 || (nn0 < 12 && F->pour)) { double vv2 = F->v ? sqrt(F->v[i * 3] * F->v[i * 3] + F->v[i * 3 + 1] * F->v[i * 3 + 1] + F->v[i * 3 + 2] * F->v[i * 3 + 2]) : 1; wgt = 0.35 * fmax(1.6, vv2); }   /* (0.10.2 · 「청양고추 모양」 · 「물에 닿으면 자연스러운 접합」) 물줄기 점은 늘 같은 간격 (반 칸) · 무게 ∝ 빠르기 (빠를수록 입자 사이가 벌어지므로 줄기 1 m 당 양이 고르게 — 예전엔 아래 끝이 등치면 아래로 떨어져 수면 위에서 끊겼음) */
        double iR = 1 / (Rs * Rs);
        double D[3][16]; int c0[3]; for (int a = 0; a < 3; a++) c0[a] = (int)lround((p[a] - lo[a]) / cs);
        for (int a = 0; a < 3; a++) for (int k = -Rc; k <= Rc; k++) { double d = lo[a] + (c0[a] + k) * cs - p[a]; D[a][k + Rc] = d * d * iR; }
        for (int z = -Rc; z <= Rc; z++) { int zz = c0[2] + z; if (zz < z0 || zz >= z1) continue; double qz = 1 - D[2][z + Rc]; if (qz <= 0) continue;
            for (int y = -Rc; y <= Rc; y++) { int yy = c0[1] + y; if (yy < 0 || yy >= N[1]) continue; double qy = qz - D[1][y + Rc]; if (qy <= 0) continue;
                float *row = F->fld + N[0] * (yy + (long)N[1] * zz);
                for (int x = -Rc; x <= Rc; x++) { int xx = c0[0] + x; if (xx < 0 || xx >= N[0]) continue; double q = qy - D[0][x + Rc]; if (q > 0) row[xx] += (float)(wgt * q * q * q); }
            } }
        }
    }
}
#define FLU_ICH 16   /* 등치면을 나누는 z 판 묶음 수 */
/* 장 고르기: 입자 하나하나가 겉면에 혹으로 비치지 않게 (외부 힘 없는 물은 매끈함) 5 칸 이항 [1 4 6 4 1]/16 을 축마다 FLU_BLUR 번 · 덩어리 속 값은 그대로라 겉면 위치는 거의 같음 */
#define FLU_BLUR 3
typedef struct { float *f; const int *N; int ax; } FluBl;
static void flBlur(void *cx, int a0, int a1) {   /* ax 축을 따라 · 다른 두 축 줄 a0 ~ a1 − 1 */
    FluBl *X = cx; const int *N = X->N; int ax = X->ax, n = N[ax]; long st = ax == 0 ? 1 : ax == 1 ? N[0] : (long)N[0] * N[1];
    int o1 = ax == 0 ? 1 : 0, o2 = ax == 2 ? 1 : 2; long s1 = o1 == 0 ? 1 : N[0], s2 = o2 == 1 ? N[0] : (long)N[0] * N[1];
    float tmp[1024]; if (n > 1024) return;
    for (int r = a0; r < a1; r++) { int i1 = r % N[o1], i2 = r / N[o1]; float *b = X->f + i1 * s1 + i2 * s2;
        for (int k = 0; k < n; k++) tmp[k] = b[k * st];
        for (int k = 0; k < n; k++) { float m2 = k > 1 ? tmp[k - 2] : 0, m1 = k > 0 ? tmp[k - 1] : 0, p1 = k + 1 < n ? tmp[k + 1] : 0, p2 = k + 2 < n ? tmp[k + 2] : 0;
            b[k * st] = (m2 + p2 + 4 * (m1 + p1) + 6 * tmp[k]) * (1.0f / 16); } }
}
static double (*ISO_B[FLU_ICH])[3]; static int ISO_C[FLU_ICH], ISO_N[FLU_ICH], ISO_O[FLU_ICH];
typedef struct { Flu *F; const float *f; int *N; double *lo, cs; float iso; int nch; } FluIso;
static void flIso(void *cx, int c0, int c1) {
    FluIso *X = cx; int *N = X->N, cells = N[2] - 1;
    for (int c = c0; c < c1; c++) {
        int z0 = (int)((long)cells * c / X->nch), z1 = (int)((long)cells * (c + 1) / X->nch); ISO_N[c] = 0; if (z1 <= z0 || !ISO_C[c]) continue;
        double org[3] = {X->lo[0], X->lo[1], X->lo[2] + z0 * X->cs};
        ISO_N[c] = m3_iso(X->f + (long)N[0] * N[1] * z0, N[0], N[1], z1 - z0 + 1, X->iso, org, X->cs, ISO_B[c], ISO_C[c]);
    }
}
static void flIsoCopy(void *cx, int c0, int c1) {
    FluIso *X = cx; Flu *F = X->F; Model3 *md = F->md;
    for (int c = c0; c < c1; c++) { double (*o)[3] = md->v + (long)ISO_O[c] * 3, (*b)[3] = ISO_B[c]; for (int k = 0; k < ISO_N[c] * 3; k++) { o[k][0] = b[k][0] - F->P[0]; o[k][1] = b[k][1] - F->P[1]; o[k][2] = b[k][2] - F->P[2]; } }
}
/* (0.10.2 · 사용자: 「물 깨지는 거」) 등치면 꼭짓점 법선 = 장의 기울기 (− ∇f · 삼선형 · 중심 차분) — 면마다 평평하게 칠해 삼각형이 깨진 듯 보이던 것 */
typedef struct { Flu *F; const float *f; const int *N; const double *lo; double cs; int t0; } FluNr;
static double flSample(const FluNr *X, double x, double y, double z) {
    const int *N = X->N; double u = (x - X->lo[0]) / X->cs, v = (y - X->lo[1]) / X->cs, w = (z - X->lo[2]) / X->cs;
    int i = (int)floor(u), j = (int)floor(v), k = (int)floor(w); if (i < 0) i = 0; if (j < 0) j = 0; if (k < 0) k = 0; if (i > N[0] - 2) i = N[0] - 2; if (j > N[1] - 2) j = N[1] - 2; if (k > N[2] - 2) k = N[2] - 2;
    double a = u - i, b = v - j, c = w - k; if (a < 0) a = 0; if (a > 1) a = 1; if (b < 0) b = 0; if (b > 1) b = 1; if (c < 0) c = 0; if (c > 1) c = 1;
    const float *f = X->f; long sx = 1, sy = N[0], sz = (long)N[0] * N[1], o = i + j * sy + k * sz;
    double c00 = f[o] * (1 - a) + f[o + sx] * a, c10 = f[o + sy] * (1 - a) + f[o + sy + sx] * a, c01 = f[o + sz] * (1 - a) + f[o + sz + sx] * a, c11 = f[o + sz + sy] * (1 - a) + f[o + sz + sy + sx] * a;
    return (c00 * (1 - b) + c10 * b) * (1 - c) + (c01 * (1 - b) + c11 * b) * c;
}
static void flNormals(void *cx, int t0, int t1) {
    FluNr *X = cx; Flu *F = X->F; Model3 *md = F->md; double h = X->cs;
    for (int t = t0; t < t1; t++) { const double (*v)[3] = (const double (*)[3])(md->v + (long)t * 3); float *N = md->p[0].nrm[t];
        double e1[3] = {v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2]}, e2[3] = {v[2][0] - v[0][0], v[2][1] - v[0][1], v[2][2] - v[0][2]}, fn[3]; cross3(e1, e2, fn);
        for (int q = 0; q < 3; q++) { double x = v[q][0] + F->P[0], y = v[q][1] + F->P[1], z = v[q][2] + F->P[2];
            double g[3] = {flSample(X, x - h, y, z) - flSample(X, x + h, y, z), flSample(X, x, y - h, z) - flSample(X, x, y + h, z), flSample(X, x, y, z - h) - flSample(X, x, y, z + h)}, l = sqrt(dot3g(g, g));
            if (l < 1e-12 || dot3g(g, fn) <= 0) { double lf = sqrt(dot3g(fn, fn)); if (lf < 1e-12) lf = 1; for (int k = 0; k < 3; k++) g[k] = fn[k] / lf; l = 1; }
            for (int k = 0; k < 3; k++) N[q * 3 + k] = (float)(g[k] / l); } }
}
static void fluCap(Flu *F, int nt) {   /* 모델 칸이 늘 때만 삼각형 번호 · UV 를 채움 (늘 같은 값) */
    Model3 *md = F->md; Part3 *pt = &md->p[0]; if (nt <= F->tcap) return;
    int c2 = F->tcap ? F->tcap : 1024; while (c2 < nt) c2 *= 2;
    md->v = jb_realloc(md->v, sizeof(double) * 3 * (c2 * 3 + 1)); pt->t = jb_realloc(pt->t, sizeof(int) * 3 * (c2 + 1)); pt->uv = jb_realloc(pt->uv, sizeof(float) * 6 * (c2 + 1));
    pt->nrm = jb_realloc(pt->nrm, sizeof(float) * 9 * (c2 + 1));   /* (0.10.2) 꼭짓점 법선 (부드러운 음영) */
    pt->fm = jb_realloc(pt->fm, sizeof(float) * 3 * (c2 + 1));   /* (0.10.2) 꼭짓점 거품 */
    for (int k = F->tcap; k < c2; k++) { pt->t[k][0] = k * 3; pt->t[k][1] = k * 3 + 1; pt->t[k][2] = k * 3 + 2; for (int q = 0; q < 6; q++) pt->uv[k][q] = 0; }
    F->tcap = c2;
}
static void fluMesh(Flu *F) {   /* 입자 → 장 (격자) → 등치면 삼각형 → 모델 (오브젝트 자리 P 기준) */
    Model3 *md = F->md; Part3 *pt = &md->p[0];
    if (!F->n) { md->nv = 0; pt->ntri = 0; md->rad = 0; return; }
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}, Rs = FLU_RS * F->sp; const double *px = F->x;
    for (int i = 0; i < F->n; i++) for (int a = 0; a < 3; a++) { double v = px[i * 3 + a]; if (v < lo[a]) lo[a] = v; if (v > hi[a]) hi[a] = v; }
    double cs = FLU_CS * F->sp; int N[3];
    { long t0 = 1; for (int a = 0; a < 3; a++) t0 *= (long)ceil((hi[a] - lo[a] + 2 * (Rs + cs)) / cs) + 1;
      if (t0 > FLU_GMAX && F->nn) {   /* 멀리 튄 외톨이 방울 하나 때문에 격자 전체가 거칠어지지 않게: 상자는 덩어리 (이웃 3 이상) 로만 · 상자 밖 방울은 안 그림 */
          double l2[3] = {1e30, 1e30, 1e30}, h2[3] = {-1e30, -1e30, -1e30};
          for (int i = 0; i < F->n; i++) { if (F->nn[i] < 3) continue; for (int a = 0; a < 3; a++) { double v = px[i * 3 + a]; if (v < l2[a]) l2[a] = v; if (v > h2[a]) h2[a] = v; } }
          if (l2[0] < 1e29) { memcpy(lo, l2, sizeof lo); memcpy(hi, h2, sizeof hi); }
      } }
    md->liq = 1; md->liqY = (float)lo[1];
    for (int a = 0; a < 3; a++) { double mg = Rs + cs + (getenv("JDH_FLUNOBLUR") ? 0 : 2 * FLU_BLUR * cs); lo[a] -= mg; hi[a] += mg; }   /* (0.10.2) 흐림 (이항 5 칸 × FLU_BLUR) 이 격자 밖을 0 으로 봐서 끝 (물줄기 아래 끝 · 튄 방울) 이 깎이던 것 — 그만큼 여유 */
    for (;;) { long tot = 1; for (int a = 0; a < 3; a++) { N[a] = (int)ceil((hi[a] - lo[a]) / cs) + 1; tot *= N[a]; } if (tot <= FLU_GMAX) break; cs *= 1.15; }
    long tot = (long)N[0] * N[1] * N[2]; if (tot > F->fcap) { F->fcap = (int)tot; F->fld = jb_realloc(F->fld, sizeof(float) * tot); }
    memset(F->fld, 0, sizeof(float) * tot);
    FluMx X = {F, lo, cs, Rs, N, (int)ceil(Rs / cs), F->fI / 0.7 - 1, px, 0}; if (X.Rc > 7) X.Rc = 7;
    pforT(N[2], flSplat, &X, F->n > 1500 ? 4 : 1 << 30);   /* z 판을 나눠 여러 스레드로 (스레드마다 자기 판만 씀) */
    if (!getenv("JDH_FLUNOBLUR")) for (int it = 0; it < FLU_BLUR; it++) for (int ax = 0; ax < 3; ax++) { FluBl B = {F->fld, N, ax}; int o1 = ax == 0 ? 1 : 0, o2 = ax == 2 ? 1 : 2; pforT(N[o1] * N[o2], flBlur, &B, F->n > 1500 ? 64 : 1 << 30); }
    FluIso I = {F, F->fld, N, lo, cs, (float)F->fI, FLU_ICH};
    pforT(FLU_ICH, flIso, &I, F->n > 1500 ? 1 : 1 << 30);   /* z 판 묶음마다 등치면 (묶음마다 자기 삼각형 칸 · 여러 스레드) */
    for (int c = 0; c < FLU_ICH; c++) while (ISO_N[c] >= ISO_C[c] && ISO_C[c] < FLU_TRI) {   /* 칸이 모자란 묶음은 늘려 다시 (처음 몇 번만) */
        ISO_C[c] = ISO_C[c] ? ISO_C[c] * 2 : 4096; if (ISO_C[c] > FLU_TRI) ISO_C[c] = FLU_TRI; ISO_B[c] = jb_realloc(ISO_B[c], sizeof(double) * 9 * ISO_C[c]); flIso(&I, c, c + 1);
    }
    int nt = 0; for (int c = 0; c < FLU_ICH; c++) { ISO_O[c] = nt; if (nt + ISO_N[c] > FLU_TRI) ISO_N[c] = FLU_TRI - nt; nt += ISO_N[c]; }
    fluCap(F, nt);
    pforT(FLU_ICH, flIsoCopy, &I, F->n > 1500 ? 1 : 1 << 30);   /* 오브젝트 자리 기준으로 모델에 (묶음마다 자기 자리 · 여러 스레드) */
    md->nv = nt * 3; pt->ntri = nt; md->rad = 0; if (pt->fm && nt) memset(pt->fm, 0, sizeof(float) * 3 * nt);
    if (!getenv("JDH_FLUFLAT")) { FluNr R = {F, F->fld, N, lo, cs, 0}; pforT(nt, flNormals, &R, nt > 4000 ? 512 : 1 << 30); }
    else for (int t = 0; t < nt; t++) { const double (*v)[3] = (const double (*)[3])(md->v + (long)t * 3); double e1[3] = {v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2]}, e2[3] = {v[2][0] - v[0][0], v[2][1] - v[0][1], v[2][2] - v[0][2]}, m[3]; cross3(e1, e2, m); double l = sqrt(dot3g(m, m)); if (l < 1e-12) l = 1; for (int q = 0; q < 9; q++) pt->nrm[t][q] = (float)(m[q % 3] / l); }
}

/* ---- Fluwery 액체 방식 (0.9.6 · fl.setMode("id", "height" | "particle" | "visual") · 기본 height) ----
 *   height   = 높이장: 액체 상자의 바닥 넓이 위 2D 격자 (칸마다 물 높이 hh · 수면 빠르기 hv · 파동 방정식 · 부피 그대로) — 물결이 퍼지고 가장자리에서 되튐
 *              · 몸이 들어오거나 움직이면 밀어낸 만큼 그 칸이 솟거나 꺼짐 (= 물결) · 잠긴 몫만큼 전체 수면이 오름 (hg) · 몸은 부력 · 끌림을 받음
 *              · 튀거나 넘치지 않음 (가장자리 = 벽 · 빠르게 들어온 몸만 몇 방울 튀었다 돌아옴) · 붓기 = 물줄기 입자가 수면에 닿으면 그 칸의 물이 됨
 *              · 계산 격자는 거칠고 (긴 변 ≈ 40 칸) 그림은 곱게 (칸을 2 ~ 4 개로 나눠 3 차 보간)
 *   particle = PBF 입자 (위 그대로)
 *   visual   = 보이기만 좋은 액체 (사용자): 수면 = 평균 높이 + 잔물결 (사인 3 개) + 몸이 수면을 지난 자리의 둥근 물결 (식으로) · 몸에 힘을 주지 않음 · 거의 공짜
 *   거리 단순화 (fl.setAutoSimplify · 기본 FLU_AUTO_DEF · 0 = 끔): 카메라에서 액체 상자까지 > 거리 = 한 단계 아래 · > 2 × 거리 = 두 단계 (particle → height → visual) · 가까워지면 (거리의 0.9 배 안) 돌아옴
 *   몸 ↔ 액체 힘은 flhForces (height) 와 fluSolid · fluBuoy (particle) 에만 있음 — flhDisplace 는 몸 → 물 한쪽 (물결만) */
enum { FM_PART, FM_HEIGHT, FM_VIS };
static const char *FM_NAME[3] = {"particle", "height", "visual"};
#define FLU_AUTO_DEF 25.0   /* 세계 단위 (jook 의 미터) — 물통 (2 단위) 이 화면 폭의 몇 % 뿐인 거리 */
static double FLU_AUTO = FLU_AUTO_DEF;
#define FLH_MAXG 128        /* 높이장 한 변의 칸 수 한도 */
static void flhGrid(Flu *F) {   /* 바닥 넓이 → 높이장 칸 (긴 변 ≈ 40 칸 · 입자 간격보다 잘게는 안 함) */
    double md = fmax(F->fw, F->fd), ct = fmax(F->sp, md / 40);
    int gx = (int)lround(F->fw / ct), gz = (int)lround(F->fd / ct); if (gx < 1) gx = 1; if (gz < 1) gz = 1; if (gx > FLH_MAXG) gx = FLH_MAXG; if (gz > FLH_MAXG) gz = FLH_MAXG;
    if (!F->hh || gx * gz > F->gx * F->gz) { size_t b = sizeof(double) * gx * gz; F->hh = jb_realloc(F->hh, b); F->hv = jb_realloc(F->hv, b); F->hd = jb_realloc(F->hd, b); F->hn = jb_realloc(F->hn, b); F->hp = jb_realloc(F->hp, b); }
    F->gx = gx; F->gz = gz; F->cx = F->fw / gx; F->cz = F->fd / gz;
    F->su = jb_realloc(F->su, sizeof(double) * (gx + 1) * gz); F->sw = jb_realloc(F->sw, sizeof(double) * gx * (gz + 1)); memset(F->su, 0, sizeof(double) * (gx + 1) * gz); memset(F->sw, 0, sizeof(double) * gx * (gz + 1));   /* (0.10.2) SWE 칸 면 빠르기 */
    F->spa = jb_realloc(F->spa, sizeof(double) * 2 * (gx + gz)); memset(F->spa, 0, sizeof(double) * 2 * (gx + gz));
    F->hf = jb_realloc(F->hf, sizeof(double) * gx * gz); memset(F->hf, 0, sizeof(double) * gx * gz);
    F->hq = jb_realloc(F->hq, sizeof(double) * gx * gz); memset(F->hq, 0, sizeof(double) * gx * gz);   /* (0.10.2) 물줄기가 누르는 압력 (수두 m · 수면이 그만큼 파임) */   /* (0.10.2) 거품 (칸마다 덮인 몫 0 ~ 1) */   /* 넘침: 가장자리 칸마다 넘친 부피 (물방울 하나만큼 모이면 냄) */
    memset(F->hh, 0, sizeof(double) * gx * gz); memset(F->hv, 0, sizeof(double) * gx * gz); memset(F->hd, 0, sizeof(double) * gx * gz); memset(F->hp, 0, sizeof(double) * gx * gz); F->hg = 0; F->hfresh = 1;
}
static inline int flhIn(const Flu *F, double x, double z) { return x >= F->fx0 && x <= F->fx0 + F->fw && z >= F->fz0 && z <= F->fz0 + F->fd; }
static inline int flhCol(const Flu *F, double x, double z) {   /* 가장 가까운 칸 (밖이면 가장자리 칸) */
    int i = (int)floor((x - F->fx0) / F->cx), j = (int)floor((z - F->fz0) / F->cz); if (i < 0) i = 0; if (j < 0) j = 0; if (i >= F->gx) i = F->gx - 1; if (j >= F->gz) j = F->gz - 1; return i + j * F->gx;
}
static double flhAt(const Flu *F, const double *H, double x, double z) {   /* 칸 가운데 값의 쌍선형 */
    double u = (x - F->fx0) / F->cx - 0.5, v = (z - F->fz0) / F->cz - 0.5; int i = (int)floor(u), j = (int)floor(v); double fu = u - i, fv = v - j;
    int i0 = i < 0 ? 0 : i >= F->gx ? F->gx - 1 : i, i1 = i + 1 < 0 ? 0 : i + 1 >= F->gx ? F->gx - 1 : i + 1, j0 = j < 0 ? 0 : j >= F->gz ? F->gz - 1 : j, j1 = j + 1 < 0 ? 0 : j + 1 >= F->gz ? F->gz - 1 : j + 1;
    const double *r0 = H + j0 * F->gx, *r1 = H + j1 * F->gx;
    return (r0[i0] * (1 - fu) + r0[i1] * fu) * (1 - fv) + (r1[i0] * (1 - fu) + r1[i1] * fu) * fv;
}
static double flhS(const Flu *F, double x, double z) { return flhAt(F, F->hh, x, z) + flhAt(F, F->hp, x, z); }   /* (0.9.7a) 수면 높이 = 물결 장 + 떨어진 물이 쌓인 몫 */
static inline double flhCR(double p0, double p1, double p2, double p3, double t) { return 0.5 * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (3 * p1 - p0 - 3 * p2 + p3) * t * t * t); }
static double flhSmooth(const Flu *F, const double *H, double x, double z) {   /* 그림용: 칸 가운데 값의 3 차 (Catmull-Rom) — 거친 계산 격자를 매끈하게 */
    double u = (x - F->fx0) / F->cx - 0.5, v = (z - F->fz0) / F->cz - 0.5; int i = (int)floor(u), j = (int)floor(v); double fu = u - i, fv = v - j, r[4];
    for (int q = 0; q < 4; q++) {
        int jj = j - 1 + q; if (jj < 0) jj = 0; if (jj >= F->gz) jj = F->gz - 1; const double *R = H + jj * F->gx; double p[4];
        for (int a = 0; a < 4; a++) { int ii = i - 1 + a; if (ii < 0) ii = 0; if (ii >= F->gx) ii = F->gx - 1; p[a] = R[ii]; }
        r[q] = flhCR(p[0], p[1], p[2], p[3], fu);
    }
    return flhCR(r[0], r[1], r[2], r[3], fv);
}
static inline double flhLevel(const Flu *F) { return F->y0 + F->vol / (F->fw * F->fd); }   /* 물만의 평균 수면 */
static void flvSurf(const Flu *F, int sx, int sz, double *Y) {   /* visual 수면 (그림 격자 (sx + 1) × (sz + 1) 점): 평균 높이 + 잔물결 (사인 3 개 · x 와 z 로 나눠 미리 셈) + 둥근 물결 (식) */
    double L = flhLevel(F), dep = L - F->y0, vk = 1 - F->visc, t = F->tv; int nx = sx + 1, nz = sz + 1;
    if (dep <= 0) { for (int c = 0; c < nx * nz; c++) Y[c] = F->y0; return; }
    double a = 0.012 * vk * vk * fmin(1, dep / 0.3) * fmin(1, fmin(F->fw, F->fd) / 1.5);
    static const double W[3][4] = {{0.8, 0.6, 5.5, 0.0}, {-0.5, 0.866, 8.3, 1.7}, {0.24, -0.97, 12.1, 4.1}};   /* 방향 x · z · 파수 · 위상 */
    static double *SC; static int cs; int need = 3 * 2 * (nx + nz); if (need > cs) { cs = need; SC = jb_realloc(SC, sizeof(double) * cs); }
    double *SA = SC, *CA = SC + 3 * nx, *SB = SC + 6 * nx, *CB = SB + 3 * nz;
    for (int q = 0; q < 3; q++) {   /* sin(A + B) = sin A cos B + cos A sin B (A = x 쪽 · B = z 쪽 − ωt + 위상) */
        double k = W[q][2], om = sqrt(BOX_G * k * tanh(k * dep)), aq = a / (1 + q);
        for (int i = 0; i < nx; i++) { double A = k * W[q][0] * (F->fx0 + F->fw * i / sx); SA[q * nx + i] = aq * sin(A); CA[q * nx + i] = aq * cos(A); }
        for (int j = 0; j < nz; j++) { double B = k * W[q][1] * (F->fz0 + F->fd * j / sz) - om * t + W[q][3]; SB[q * nz + j] = sin(B); CB[q * nz + j] = cos(B); }
    }
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) { double y = L; for (int q = 0; q < 3; q++) y += SA[q * nx + i] * CB[q * nz + j] + CA[q * nx + i] * SB[q * nz + j]; Y[i + j * nx] = y; }
    for (int q = 0; q < F->nrp; q++) {   /* 둥근 물결: 앞자리 둘레 (± 3 × 0.16) 만 */
        const double *r = F->rp[q]; double age = t - r[2]; if (age < 0 || age > 3) continue; double amp = r[3] * exp(-1.3 * age), front = r[4] * age;
        for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
            double dx = F->fx0 + F->fw * i / sx - r[0], dz = F->fz0 + F->fd * j / sz - r[1], R = sqrt(dx * dx + dz * dz), u = (R - front) / 0.16; if (fabs(u) > 3) continue;
            Y[i + j * nx] += amp * exp(-0.5 * u * u) * cos(6.2832 * u) / (1 + 3 * R);
        }
    }
}
static int flhChord(const BCache *k, double x, double z, double *lo, double *hi) {   /* 몸을 지나는 세로줄 (x, z) 의 아래 · 위 끝 */
    double dx = x - k->c[0], dz = z - k->c[2];
    if (k->ball) { double r2 = k->rad * k->rad - dx * dx - dz * dz; if (r2 <= 0) return 0; double s = sqrt(r2); *lo = k->c[1] - s; *hi = k->c[1] + s; return 1; }
    double d0[3] = {dx, 0, dz}, up[3] = {0, 1, 0}, o[3], d[3], t0 = -1e30, t1 = 1e30; mvRT(k->R, d0, o); mvRT(k->R, up, d);
    for (int a = 0; a < 3; a++) {
        if (fabs(d[a]) < 1e-12) { if (fabs(o[a]) > k->h[a]) return 0; continue; }
        double ta = (-k->h[a] - o[a]) / d[a], tb = (k->h[a] - o[a]) / d[a]; if (ta > tb) { double q = ta; ta = tb; tb = q; } if (ta > t0) t0 = ta; if (tb < t1) t1 = tb;
    }
    if (t0 >= t1) return 0; *lo = k->c[1] + t0; *hi = k->c[1] + t1; return 1;
}
static inline void flhExt(const BCache *k, double *e) { for (int a = 0; a < 3; a++) e[a] = k->ball ? k->rad : k->ah[a]; }
static void flhAddPart(Flu *F, const double *x, const double *v) {   /* 물방울 하나 (높이장 위를 날다가 수면에 닿으면 물이 됨) */
    if (F->n >= FLU_MAX) return; fluGrow(F, F->n + 1); int i = F->n++;
    for (int a = 0; a < 3; a++) { F->x[i * 3 + a] = x[a]; F->v[i * 3 + a] = v[a]; } F->nn[i] = 0; F->slp[i] = 0;
}
static void flhSplash(Flu *F, const BCache *k, double S, double spd) {   /* 빠르게 들어온 몸 둘레에서 몇 방울 (그 칸의 물을 덜어 냄 · 떨어지면 돌아옴) */
    double q = F->sp * F->sp * F->sp, ca = F->cx * F->cz; int m = (int)(spd * k->rad * 18 * (1 - 0.8 * F->visc)); if (m > 16) m = 16; if (m < 2) return;
    for (int s = 0; s < m; s++) {
        double an = s * 6.2832 / m + 0.37 * F->tv, r = k->rad + 0.5 * F->sp, x[3] = {k->c[0] + cos(an) * r, S + 0.3 * F->sp, k->c[2] + sin(an) * r};
        if (!flhIn(F, x[0], x[2])) continue; int c = flhCol(F, x[0], x[2]); if (F->hh[c] * ca < 2 * q) continue;
        double up = spd * (0.35 + 0.2 * ((s * 7) % 5) / 4.0), v[3] = {cos(an) * spd * 0.22, up, sin(an) * spd * 0.22};
        F->hh[c] -= q / ca; F->vol -= q; flhAddPart(F, x, v); if (F->n) F->nn[F->n - 1] = 1;   /* nn 1 = 튄 물방울 (밖에 떨어져도 물은 돌아옴) */
        if (F->hf) F->hf[c] += F->ofm * fmin(1, 0.25 * spd);   /* (0.10.2) 거품 */
    }
}
static void flhDisplace(Flu *F, Obj **B, int nb, double h) {   /* 몸 → 물 (한쪽 · 힘 없음): 쉬는 수면 아래로 잠긴 높이 D (칸마다) 의 바뀐 몫 → 그 칸이 솟거나 꺼짐 (물결) · 잠긴 부피 ÷ 넓이 = 전체 수면이 오름 (hg) */
    int G = F->gx * F->gz; double *Dn = F->hn, ca = F->cx * F->cz, A = F->fw * F->fd, Lr = flhLevel(F) + F->hg, tot = 0, dsum = 0; memset(Dn, 0, sizeof(double) * G); (void)B;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j]; if (k->skip) continue; double e[3]; flhExt(k, e);
        if (k->c[1] - e[1] > Lr + F->sp || k->c[1] + e[1] < F->y0) continue;
        if (k->c[0] + e[0] < F->fx0 || k->c[0] - e[0] > F->fx0 + F->fw || k->c[2] + e[2] < F->fz0 || k->c[2] - e[2] > F->fz0 + F->fd) continue;
        int i0 = (int)floor((k->c[0] - e[0] - F->fx0) / F->cx), i1 = (int)floor((k->c[0] + e[0] - F->fx0) / F->cx), j0 = (int)floor((k->c[2] - e[2] - F->fz0) / F->cz), j1 = (int)floor((k->c[2] + e[2] - F->fz0) / F->cz);
        if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 >= F->gx) i1 = F->gx - 1; if (j1 >= F->gz) j1 = F->gz - 1;
        for (int jz = j0; jz <= j1; jz++) for (int ix = i0; ix <= i1; ix++) {
            double sum = 0;
            for (int q = 0; q < 4; q++) {   /* 칸마다 4 점 (몸이 칸보다 작아도 매끈하게) */
                double x = F->fx0 + (ix + 0.25 + 0.5 * (q & 1)) * F->cx, z = F->fz0 + (jz + 0.25 + 0.5 * (q >> 1)) * F->cz, lo, hi;
                if (flhChord(k, x, z, &lo, &hi)) { double u = fmin(hi, Lr) - fmax(lo, F->y0); if (u > 0) sum += u; }
            }
            Dn[ix + jz * F->gx] += 0.25 * sum;
        }
        if (k->im > 0) {   /* 빠르게 들어옴: 몸 바닥이 이번 걸음에 수면을 지남 → 물방울 */
            double vy = k->o->m3->bvel[1], bot = k->c[1] - e[1], S = F->y0 + flhS(F, k->c[0], k->c[2]) + F->hg;
            if (vy < -2 * FLU_SPL && bot < S && bot - vy * h >= S && !F->hfresh) flhSplash(F, k, S, -vy);
        }
    }
    for (int c = 0; c < G; c++) { tot += Dn[c] - F->hd[c]; dsum += Dn[c]; }
    if (!F->hfresh && tot != 0) {   /* 바뀐 몫은 그 칸 둘레 3 × 3 에 나눠 (한 칸짜리 뾰족한 물결 없이) · 같은 부피를 고루 빼서 물의 부피는 그대로 (전체 오름은 hg) */
        double m = tot / G; static const double K[3] = {0.0625, 0.125, 0.25};
        for (int jz = 0; jz < F->gz; jz++) for (int ix = 0; ix < F->gx; ix++) {
            int c = ix + jz * F->gx; double d = Dn[c] - F->hd[c]; if (d == 0) continue; double kept = 0;
            for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) {
                double wgt = K[2 - abs(a) - abs(b)]; int i2 = ix + a, j2 = jz + b;
                if (i2 < 0 || j2 < 0 || i2 >= F->gx || j2 >= F->gz) kept += wgt; else F->hh[i2 + j2 * F->gx] += d * wgt;
            }
            F->hh[c] += d * kept;
        }
        for (int c = 0; c < G; c++) F->hh[c] -= m;
    }
    memcpy(F->hd, Dn, sizeof(double) * G); F->hg = dsum * ca / A; F->hfresh = 0;
}
static void flhForces(Flu *F, Obj **B, int nb, double h) {   /* 물 → 몸 (height 방식의 힘은 여기만): 부력 = 액체 밀도 × 잠긴 부피 × g (수면 = 그 자리의 물결 높이) + 끌림 (수면이 오르내리는 쪽으로) + 도는 것 줄임 */
    double g = BOX_G * boxGrav, top = -1e30; (void)B; for (int c = 0; c < F->gx * F->gz; c++) if (F->hh[c] + F->hp[c] > top) top = F->hh[c] + F->hp[c]; top += F->y0 + F->hg;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j]; if (k->skip || k->im <= 0) continue; double e[3]; flhExt(k, e);
        if (k->c[1] - e[1] > top || k->c[1] + e[1] < F->y0 - F->sp) continue;
        if (k->c[0] + e[0] < F->fx0 || k->c[0] - e[0] > F->fx0 + F->fw || k->c[2] + e[2] < F->fz0 || k->c[2] - e[2] > F->fz0 + F->fd) continue;
        double fr = 0, vy = 0, all = 0; int N = 8;
        for (int z = 0; z < N; z++) for (int x = 0; x < N; x++) {   /* 몸의 바닥 그림자 8 × 8 세로줄: 몸 안 길이 중 수면 아래 길이 (점으로 세면 몫이 계단처럼 바뀌어 몸이 떨림) */
            double px = k->c[0] + ((x + 0.5) / N * 2 - 1) * e[0], pz = k->c[2] + ((z + 0.5) / N * 2 - 1) * e[2], lo, hi;
            if (!flhChord(k, px, pz, &lo, &hi)) continue; all += hi - lo;
            if (!flhIn(F, px, pz)) continue;
            double u = fmin(hi, F->y0 + flhS(F, px, pz) + F->hg) - fmax(lo, F->y0 - F->sp); if (u <= 0) continue;
            fr += u; vy += u * flhAt(F, F->hv, px, pz);
        }
        if (all <= 0 || fr <= 0) continue;
        vy /= fr; fr /= all;
        double V = k->ball ? 4.0 / 3 * M_PI * k->rad * k->rad * k->rad : 8 * k->h[0] * k->h[1] * k->h[2], *bv = k->o->m3->bvel;
        double b0 = bv[1]; bv[1] += F->dens * V * fr * g * k->im * h;
        { double cap = fmax(vy, 0) + sqrt(2 * fabs(g) * fr * 2 * e[1]); if (bv[1] > cap) bv[1] = fmax(b0, cap); }   /* (0.9.6b) 부력으로 위로 튀는 빠르기 상한 = 잠긴 깊이에서 떠오르는 만큼 (물줄기가 몸 옆에 떨어져 수면이 한 곳에 솟으면 무거운 액체 (수은) 에서 몸이 하늘로 튀던 것) */
        double dr = 1 - exp(-h * (1.5 + 6 * F->visc) * fr * F->dens * V * k->im);   /* 가벼운 몸일수록 빨리 물의 빠르기로 (fluBuoy 와 같은 식) */
        bv[0] -= bv[0] * dr; bv[2] -= bv[2] * dr; bv[1] += (vy - bv[1]) * dr;
        M3 *m = k->o->m3; if (m->brot) { double q = exp(-h * 2 * fr * (0.5 + F->visc)); for (int a = 0; a < 3; a++) m->bw[a] *= q; }
    }
}
/* (0.10.2 · 사용자: 「SWE」) 얕은 물 방정식 (보존형 · 엇갈린 격자): 칸 = 수면 높이 H (평균 깊이 dep 위) · 칸 사이 면 = 수평 빠르기 u (x) · w (z)
 *   ∂u/∂t + (u·∇)u = −g ∂H/∂x − 마찰 · ∂H/∂t = −∇·((dep + H) u) — 물이 실제로 흘러 퍼지고 (운동량 · 이류), 깊이에 따라 물결 빠르기 √(g D) · 벽 = 면 빠르기 0 (부피 그대로)
 *   몸 · 떨어진 물이 주는 세로 빠르기 (hv) 는 짧게 (0.08 초) 수면을 밀어 올리고 / 누르고 사라짐 → SWE 가 물결로 퍼뜨림 · JDH_OLDWAVE2=1 = 예전 파동 방정식 */
static void flhSWE(Flu *F, double h) {
    int gx = F->gx, gz = F->gz; double g = BOX_G * fabs(boxGrav), dep = fmax(0.002, F->vol / (F->fw * F->fd)), cx = F->cx, cz = F->cz, dm = fmin(cx, cz), *H = F->hh, *V = F->hv, *U = F->su, *W = F->sw;
    double vmax = 0, hmax = 0; for (int c = 0; c < gx * gz; c++) if (H[c] > hmax) hmax = H[c];
    for (int f = 0; f < (gx + 1) * gz; f++) if (fabs(U[f]) > vmax) vmax = fabs(U[f]); for (int f = 0; f < gx * (gz + 1); f++) if (fabs(W[f]) > vmax) vmax = fabs(W[f]);
    int ns = (int)ceil((sqrt(g * (dep + hmax)) + vmax) * h / (0.35 * dm)); if (ns < 1) ns = 1; if (ns > 24) ns = 24;
    double dt = h / ns, fr = exp(-dt * (0.15 + 6 * F->visc)), vs = exp(-dt / 0.08);
    static double *Un, *Wn; static int capU, capW; int nU = (gx + 1) * gz, nW = gx * (gz + 1); if (nU > capU) { capU = nU; Un = jb_realloc(Un, sizeof(double) * nU); } if (nW > capW) { capW = nW; Wn = jb_realloc(Wn, sizeof(double) * nW); }
    #define UF(i, j) U[(i) + (j) * (gx + 1)]
    #define WF(i, j) W[(i) + (j) * gx]
    double *Q = F->hq; if (Q) { double qk = exp(-h / 0.1); for (int c = 0; c < gx * gz; c++) Q[c] *= qk; }
    #define HP(c) (H[c] + (Q ? Q[c] : 0))   /* 압력 수두를 더한 수면 (물줄기가 누르는 자리) */
    for (int s = 0; s < ns; s++) {
        for (int c = 0; c < gx * gz; c++) { H[c] += dt * V[c]; V[c] *= vs; }   /* 세로 빠르기 → 수면 (짧게 · 합 = V × 0.08) */
        /* 운동량: 압력 (수면 기울기) + 이류 (위쪽 바람 방향) + 마찰 */
        for (int j = 0; j < gz; j++) for (int i = 0; i <= gx; i++) { double u = UF(i, j); if (i == 0 || i == gx) { Un[i + j * (gx + 1)] = 0; continue; }
            double wa = 0.25 * (WF(i - 1, j) + WF(i, j) + WF(i - 1, j + 1) + WF(i, j + 1));
            double dux = u > 0 ? (u - UF(i - 1, j)) / cx : (UF(i + 1, j) - u) / cx, duz = wa > 0 ? (j > 0 ? (u - UF(i, j - 1)) / cz : 0) : (j < gz - 1 ? (UF(i, j + 1) - u) / cz : 0);
            double nu = u - dt * (g * (HP(i + j * gx) - HP(i - 1 + j * gx)) / cx + u * dux + wa * duz); Un[i + j * (gx + 1)] = nu * fr; }
        for (int j = 0; j <= gz; j++) for (int i = 0; i < gx; i++) { double w = WF(i, j); if (j == 0 || j == gz) { Wn[i + j * gx] = 0; continue; }
            double ua = 0.25 * (UF(i, j - 1) + UF(i + 1, j - 1) + UF(i, j) + UF(i + 1, j));
            double dwz = w > 0 ? (w - WF(i, j - 1)) / cz : (WF(i, j + 1) - w) / cz, dwx = ua > 0 ? (i > 0 ? (w - WF(i - 1, j)) / cx : 0) : (i < gx - 1 ? (WF(i + 1, j) - w) / cx : 0);
            double nw = w - dt * (g * (HP(i + j * gx) - HP(i + (j - 1) * gx)) / cz + w * dwz + ua * dwx); Wn[i + j * gx] = nw * fr; }
        memcpy(U, Un, sizeof(double) * nU); memcpy(W, Wn, sizeof(double) * nW);
        /* 부피: 위쪽 바람 깊이로 흐름 (마른 칸에서는 나가지 않음) */
        for (int j = 0; j < gz; j++) for (int i = 0; i < gx; i++) { int c = i + j * gx; double D = fmax(0, dep + H[c]);
            double ul = UF(i, j), ur = UF(i + 1, j), wb = WF(i, j), wf = WF(i, j + 1);
            double fl = ul * (ul > 0 ? (i > 0 ? fmax(0, dep + H[c - 1]) : 0) : D), frx = ur * (ur > 0 ? D : (i < gx - 1 ? fmax(0, dep + H[c + 1]) : 0));
            double fb = wb * (wb > 0 ? (j > 0 ? fmax(0, dep + H[c - gx]) : 0) : D), ff = wf * (wf > 0 ? D : (j < gz - 1 ? fmax(0, dep + H[c + gx]) : 0));
            F->hn[c] = H[c] - dt * ((frx - fl) / cx + (ff - fb) / cz); }
        memcpy(H, F->hn, sizeof(double) * gx * gz);
    }
    #undef UF
    #undef WF
    #undef HP
}
static void flhWave(Flu *F, double h) {
    if (F->su && F->sw && !getenv("JDH_OLDWAVE2")) { flhSWE(F, h); return; }   /* 파동 방정식 (얕은 물: 빠르기 √(g × 깊이)) · 가장자리 = 벽 (되튐) · 부피 그대로 · 점성만큼 잦아듦 */
    int gx = F->gx, gz = F->gz; double g = BOX_G * fabs(boxGrav), dep = fmax(0.005, F->vol / (F->fw * F->fd)), c2 = g * dep, dm = fmin(F->cx, F->cz);
    int ns = (int)ceil(sqrt(c2) * h / (0.45 * dm)); if (ns < 1) ns = 1; if (ns > 8) { ns = 8; double cm = 0.45 * dm * ns / h; c2 = cm * cm; }
    double dt = h / ns, damp = exp(-dt * (0.25 + 6 * F->visc)), kx = c2 * dt / (F->cx * F->cx), kz = c2 * dt / (F->cz * F->cz), kv = 0.03 * (1 + 3 * F->visc), *H = F->hh, *V = F->hv;
    for (int s = 0; s < ns; s++) {
        for (int j = 0, c = 0; j < gz; j++) for (int i = 0; i < gx; i++, c++) {
            double l = 0, hc = H[c];
            if (i > 0) l += kx * (H[c - 1] - hc); if (i < gx - 1) l += kx * (H[c + 1] - hc);
            if (j > 0) l += kz * (H[c - gx] - hc); if (j < gz - 1) l += kz * (H[c + gx] - hc);
            V[c] = (V[c] + l) * damp;
        }
        for (int j = 0, c = 0; j < gz; j++) for (int i = 0; i < gx; i++, c++) {   /* 칸 크기의 떨림만 빨리 없앰 (수면 빠르기를 이웃 쪽으로 조금 · 긴 물결은 거의 그대로) */
            double l = 0; int k = 0; if (i > 0) { l += V[c - 1]; k++; } if (i < gx - 1) { l += V[c + 1]; k++; } if (j > 0) { l += V[c - gx]; k++; } if (j < gz - 1) { l += V[c + gx]; k++; }
            F->hn[c] = V[c] + kv * (l - k * V[c]);
        }
        memcpy(V, F->hn, sizeof(double) * gx * gz);
        for (int c = 0; c < gx * gz; c++) H[c] += dt * V[c];
    }
}
static void flvRipples(Flu *F, int nb, double h) {   /* visual: 몸이 수면을 지나면 (들어감 · 나옴 · 걸쳐 옆으로 움직임) 그 자리에 둥근 물결 하나 (보이기만 · 몸은 그대로) */
    double L = flhLevel(F), cw = fmin(1.2, sqrt(BOX_G * fmax(0.01, L - F->y0))); F->rpt -= h;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j]; if (k->skip) continue; double e[3]; flhExt(k, e); if (!flhIn(F, k->c[0], k->c[2])) continue;
        double *bv = k->o->m3->bvel, vy = bv[1], bot = k->c[1] - e[1], top = k->c[1] + e[1], vh = sqrt(bv[0] * bv[0] + bv[2] * bv[2]), amp = 0;
        if ((bot < L && bot - vy * h >= L) || (top > L && top - vy * h <= L)) amp = fmin(0.05, 0.025 * fabs(vy) * fmin(k->rad, 0.5));
        else if (bot < L && top > L && vh > 0.3 && F->rpt <= 0) { amp = fmin(0.02, 0.01 * vh * fmin(k->rad, 0.5)); F->rpt = 0.15; }
        if (amp < 0.002) continue;
        int q = F->nrp; if (q >= 16) { double old = 1e30; q = 0; for (int r = 0; r < 16; r++) if (F->rp[r][2] < old) { old = F->rp[r][2]; q = r; } } else F->nrp++;
        F->rp[q][0] = k->c[0]; F->rp[q][1] = k->c[2]; F->rp[q][2] = F->tv; F->rp[q][3] = amp * (1 - 0.7 * F->visc); F->rp[q][4] = cw;
    }
}
/* (0.10.2 · 사용자: 「입자를 표면 말고 더 아래에서 퍼지게」) 물에 꽂힌 물줄기 (잠긴 제트): 수면을 지나면서 바로 물이 되지 않고 물속으로 파고들며
   둘레 물에 끌려 느려지고 (끌림 τ 0.07 초 · 끈적일수록 빨리) 옆으로 퍼짐 (잃은 빠르기의 0.35) → 느려지거나 (0.3 m/s) 바닥에 닿으면 그 자리에서 물이 됨
   들어가는 순간: 운동량 q·v / (칸 넓이 · 깊이) 로 그 자리를 누름 + 거품 — 수면에서 한꺼번에 합쳐져 위에 뭉치던 것 (JDH_NOPLUNGE=1 끔) */
static void flhImpact(Flu *F, const double *x, const double *v, int stream) {
    double q = F->sp * F->sp * F->sp, ca = F->cx * F->cz; int c = flhCol(F, x[0], x[2]), ix = c % F->gx, jz = c / F->gx;
    static double RK = -1; if (RK < 0) { const char *e = getenv("JDH_RIPPLE"); RK = e ? atof(e) : 2.5; }   /* (0.10.2 · 「잔물결 좀 더 보이게」) 물줄기가 끌고 들어간 공기 · 둘레 물까지 함께 밀리는 몫 */
    double Dp = fmax(F->hh[c] + F->vol / (F->fw * F->fd), 2 * F->sp), vs2 = fmin(8.0, fmax(0, -v[1])), dv = -fmin(0.6 * RK, RK * q * vs2 / (ca * Dp));
    {   /* (0.10.2 · 사용자: 「쏟아지는 부분은 힘이 주입되니 파동이 생겨야 함」) 실제 물줄기가 때리는 힘은 일정하지 않고 떨림 (난류 · 끌려 들어간 공기 방울) → 누르는 세기를 초당 ≈ 7 번 출렁이게 (+ 방울마다 흔들림) 해서 그 자리에서 둥근 물결이 계속 퍼져 나감 (JDH_STEADYJET=1 끔) */
        static int steady = -1; if (steady < 0) steady = getenv("JDH_STEADYJET") != NULL;
        if (!steady) { unsigned hs = (unsigned)(F->tv * 1000.0) * 2654435761u ^ (unsigned)(x[0] * 9973.0) * 40503u; double rn = (hs & 0xffff) / 65535.0;
            double fl = 1 + 0.75 * sin(6.283185307 * 7.0 * F->tv) + 0.45 * sin(6.283185307 * 11.3 * F->tv + 1.7) + 0.2 * (rn - 0.5); dv *= fl < 0 ? 0 : fl; }
        /* (0.10.2 · 「동심원으로 퍼지게」) 때리는 자리 · 세기를 기억 → 그림 (flhMesh) 이 그 자리를 가운데로 하는 잔물결 고리를 수면에 더함 */
        if (stream) {   /* 이어진 물줄기만 (튀었다 다른 곳에 떨어지는 방울이 섞이면 고리 가운데가 물줄기에서 벗어났음) */
            double wq = fmin(1, q * vs2 / (ca * 0.02)); if (F->ja < 1e-6) { F->jx = x[0]; F->jz = x[2]; } else { F->jx += (x[0] - F->jx) * 0.3; F->jz += (x[2] - F->jz) * 0.3; }
            F->ja = fmin(1, F->ja + 0.06 * wq); F->jt = F->tv; }
    }
    {   /* 가운데 둘레 (반지름 2.5 칸) 를 고르게 누르고 그 바깥 고리를 올림 (합 0) — 한 칸만 누르고 네 이웃을 올리면 닿는 자리에 뾰족한 혹이 생겼음 */
        double wd[7][7], wu[7][7], sd = 0, su = 0;
        for (int b = -3; b <= 3; b++) for (int a = -3; a <= 3; a++) { int i2 = ix + a, j2 = jz + b; double r = sqrt((double)(a * a + b * b)); int in = i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz;
            wd[b + 3][a + 3] = in && r <= 1.2 ? (1 - r / 1.5) : 0; wu[b + 3][a + 3] = in && r > 1.2 && r <= 2.6 ? 1 - fabs(r - 1.9) / 0.8 : 0; sd += wd[b + 3][a + 3]; su += wu[b + 3][a + 3]; }
        if (sd > 0 && su > 0) for (int b = -3; b <= 3; b++) for (int a = -3; a <= 3; a++) { int cc = ix + a + (jz + b) * F->gx;
            if (wd[b + 3][a + 3] > 0) F->hv[cc] += dv * wd[b + 3][a + 3] / sd; if (wu[b + 3][a + 3] > 0) F->hv[cc] -= dv * wu[b + 3][a + 3] / su; }
        /* (0.10.2 · 사용자: 「저 부분에는 포스가 주입되니 반영해서 표면 변형」) 물줄기 압력: 운동량 q·v 를 누르는 넓이 · g 로 나눈 수두를 쌓고 (0.1 초에 1/e 로 빠짐)
           SWE 의 기울기가 (수면 + 압력 수두) 를 쓰므로 계속 붓는 동안 그 자리가 오목하게 파이고 둘레가 솟은 채로 유지됨 (깊이 ≤ 물 깊이 × 0.5 · 2.5 cm) — JDH_NOJETP=1 끔 */
        static int nojp = -1; if (nojp < 0) nojp = getenv("JDH_NOJETP") != NULL;
        if (F->hq && !nojp && sd > 0) { double g = BOX_G * fabs(boxGrav); if (g < 1e-6) g = 9.8; static double JK = -1; if (JK < 0) { const char *e = getenv("JDH_JETP"); JK = e ? atof(e) : 1.0; } double Ad = sd * ca, dq = JK * q * vs2 / (Ad * g), cap = fmin(0.003, 0.3 * Dp);   /* (0.10.2) 실제 물줄기 밑은 몇 mm 만 파임 (2.5 cm 이면 앞쪽 둔덕이 물줄기 끝을 가려 물줄기가 고리 뒤에 꽂혀 보였음) */
            for (int b = -3; b <= 3; b++) for (int a = -3; a <= 3; a++) if (wd[b + 3][a + 3] > 0) { int cc = ix + a + (jz + b) * F->gx; F->hq[cc] = fmin(cap * wd[b + 3][a + 3] / wd[3][3], F->hq[cc] + dq * wd[b + 3][a + 3]); } }
    }
    if (F->hf && F->ofm > 0 && vs2 > 0.6) { double fa = F->ofm * (vs2 - 0.6) * q / ca * 0.12;   /* (0.10.2 · 「끝에 동그란 것」) 엷은 기포만 (흰 덩어리로 보이던 것) */
        for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { int i2 = ix + a, j2 = jz + b; if (i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz) F->hf[i2 + j2 * F->gx] += fa * (a || b ? 0.5 : 1); } }
}
static int flhPlunge(Flu *F, int i, double *x, double *v, double S, double h) {   /* 1 = 아직 물속을 지나는 중 (물이 되지 않음) */
    static int off = -1; if (off < 0) off = getenv("JDH_NOPLUNGE") != NULL; if (off) return 0;
    if (F->nn[i] != 7) { flhImpact(F, x, v, F->nn[i] == 5); F->nn[i] = 7; F->slp[i] = 0; }
    double k = 1 - exp(-h / (0.07 / (1 + 4 * F->visc))), dvy = -v[1] * k;
    unsigned hs = (unsigned)i * 2654435761u ^ (unsigned)(F->tv * 613.0) * 40503u; double an = (hs & 0xffff) / 65535.0 * 6.2832;
    for (int a = 0; a < 3; a++) v[a] -= v[a] * k;
    v[0] += cos(an) * dvy * 0.35; v[2] += sin(an) * dvy * 0.35;
    double sp2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    if (sp2 < 0.09 || x[1] < F->y0 + 1.2 * F->sp || ++F->slp[i] > 240) return 0;
    if (v[1] > -0.05) v[1] = -0.05;   /* 바깥 if (v[1] ≤ 0) 를 지나게 */
    return 1;
}
static void flhParts(Flu *F, int nb, double h) {   /* 높이장 위의 물줄기 · 물방울: 떨어지다 몸에 막히고, 바닥 넓이 안에서 수면에 닿으면 물이 됨 (밖에서 오래 멈춰 있으면 사라짐) */
    double g = BOX_G * boxGrav, q = F->sp * F->sp * F->sp, ca = F->cx * F->cz, pr = 0.5 * F->sp, ev = 0, mp = F->dens * q; int w = 0;
    for (int i = 0; i < F->n; i++) {
        double *x = &F->x[i * 3], *v = &F->v[i * 3]; v[1] -= g * h; for (int a = 0; a < 3; a++) x[a] += v[a] * h; int land = 0;
        for (int j = 0; j < nb; j++) {
            BCache *k = &BCC[j]; if (k->skip) continue; double nr[3], dep;
            if (!pbHitC(k, x, pr, nr, &dep)) {   /* (0.9.6b) 모서리를 막 넘음 (면에서 반 칸 안): 면 쪽으로 당겨 옆면을 따라 흐름 */
                if (pbHitC(k, x, pr + F->sp * 0.5, nr, &dep) && nr[1] < 0.3 && nr[1] > -0.3) for (int a = 0; a < 3; a += 2) v[a] -= nr[a] * g * h * 0.6;
                continue;
            }
            double *bv = k->o->m3->bvel, vn = 0; for (int a = 0; a < 3; a++) { x[a] += nr[a] * dep; vn += (v[a] - bv[a]) * nr[a]; }
            if (vn < 0) {
                for (int a = 0; a < 3; a++) v[a] -= nr[a] * vn * 1.2;
                if (k->im > 0 && !ARCADE) {   /* (0.9.7a) 물줄기 · 물방울이 몸을 때림 → 몸도 그만큼 밀림 (운동량: 방울 질량 = 액체 밀도 × 간격³ · 되튐 0.2 · 한 방울에 0.5 m/s 까지) */
                    double dvb = fmin(0.5, mp * -vn * 1.2 * k->im); for (int a = 0; a < 3; a++) bv[a] -= nr[a] * dvb;
                }
            }
            for (int a = 0; a < 3; a++) v[a] *= 0.97;
            if (nr[1] > 0.3) land = 1;
            if (nr[1] > 0.3) {   /* (0.9.6b) 몸 위에 내려앉음 → 몸 가운데에서 바깥쪽으로 천천히 미끄러짐 (예전: 몸 위에 쌓여 탑처럼 솟음 · 수은 물줄기) · 빠르기 0.6 까지 (빠르면 모서리에서 옆으로 날아감) */
                double dx = x[0] - k->o->pos[0], dz = x[2] - k->o->m3->z, L = hypot(dx, dz);
                if (L < 1e-6) { dx = cos(i * 2.39996); dz = sin(i * 2.39996); L = 1; }
                for (int a = 0; a < 3; a += 2) v[a] += (a ? dz : dx) / L * g * h * 0.8;
                double hs = hypot(v[0] - bv[0], v[2] - bv[2]); if (hs > 0.6) { double r = 0.6 / hs; v[0] = bv[0] + (v[0] - bv[0]) * r; v[2] = bv[2] + (v[2] - bv[2]) * r; }
            } else if (nr[1] > -0.3) {   /* (0.9.6b) 옆면: 면을 타고 흘러내림 (옆으로 가는 빠르기는 크게 줄이고 면 쪽으로 살짝 당김) */
                for (int a = 0; a < 3; a += 2) v[a] = bv[a] + (v[a] - bv[a]) * 0.8 - nr[a] * g * h * 0.3;
            }
        }
        int gone = x[1] < -60; double mg = fmax(0.1, 2 * fmax(F->cx, F->cz));   /* (0.9.6b) 바닥 넓이 둘레 2 칸 (≥ 0.1) 도 안으로 (액체와 벽 사이 틈에 물방울이 고여 남던 것 → 가장자리 칸의 물이 됨) */
        if (!gone && F->nn[i] != 3 && x[0] >= F->fx0 - mg && x[0] <= F->fx0 + F->fw + mg && x[2] >= F->fz0 - mg && x[2] <= F->fz0 + F->fd + mg && v[1] <= 0) {
            double S = F->emode == FM_HEIGHT ? F->y0 + (getenv("JDH_OLDMERGE") ? flhS(F, x[0], x[2]) : fmin(flhS(F, x[0], x[2]), flhSmooth(F, F->hh, x[0], x[2]) + flhSmooth(F, F->hp, x[0], x[2]))) + F->hg : flhLevel(F);   /* (0.10.2) 그려진 수면 (매끈하게 한 것) 아래로 들어간 뒤에 합침 — 물줄기 끝이 수면 위에서 끊겨 보이던 것 */
            double vs = -v[1]; unsigned hs = (unsigned)i * 2654435761u ^ (unsigned)(F->tv * 977.0) * 40503u ^ (unsigned)F->n * 2246822519u; double u1 = (hs & 0xffff) / 65535.0, u2 = ((hs >> 16) & 0xffff) / 65535.0;
            if (x[1] <= S && F->emode == FM_HEIGHT && F->nn[i] != 1 && vs > 1.2 && u1 < fmin(0.55, (vs - 1.2) * 0.3) * (1 - 0.85 * fmin(1, F->visc)) * (F->nn[i] == 5 && !getenv("JDH_OLDSTREAM") ? fluDropK() : fmin(1, F->sp / 0.07))) {   /* (0.10.2 · 「튀기는 것도」) 이어진 물줄기도 튐 — 방울은 실제 크기 (mm) 로 따로 그림 (fluDrops) */   /* (0.10.2) 튀는 몫은 입자 크기에 비례 (작은 세면대에서 2 cm 입자가 왕관처럼 튀면 물줄기 끝에 혹이 생겼음 · 실제 물방울은 mm) */   /* (0.9.6b) 물줄기가 수면을 세게 때림 → 일부는 물방울로 튀어 오름 (왕관처럼 바깥 · 위로 · 빠를수록 많이 · 끈적이면 적게) · 다시 떨어지면 물이 됨 (양 그대로) */
                double an = u2 * 6.2832, out = vs * (0.18 + 0.22 * u1 / 0.55), up = vs * (0.22 + 0.28 * u2);
                v[0] = v[0] * 0.3 + cos(an) * out; v[2] = v[2] * 0.3 + sin(an) * out; v[1] = up; x[1] = S + 0.3 * F->sp; F->nn[i] = 1; F->slp[i] = 0;
                int c = flhCol(F, x[0], x[2]), ix = c % F->gx, jz = c / F->gx, nn = 0, nb4[4]; double dv = fmin(3, vs) * 0.02;   /* 때린 자리는 살짝 꺼지고 이웃은 그만큼 오름 (합 0 · 부피 그대로) */
                if (ix > 0) nb4[nn++] = c - 1; if (ix < F->gx - 1) nb4[nn++] = c + 1; if (jz > 0) nb4[nn++] = c - F->gx; if (jz < F->gz - 1) nb4[nn++] = c + F->gx;
                if (nn) { F->hv[c] -= dv; for (int u = 0; u < nn; u++) F->hv[nb4[u]] += dv / nn; }
            } else
            if (x[1] <= S && F->emode == FM_HEIGHT && !getenv("JDH_OLDMERGE") && (getenv("JDH_NOPLUNGE") ? x[1] > S - 5.0 * F->sp : flhPlunge(F, i, x, v, S, h))) {   /* (0.10.2 · 사용자: 「물에 닿으면 물방울이 사라짐」) 수면 아래 한 칸까지는 그대로 (빠르기 그대로 · 느리게 하면 수면 위에 혹처럼 쌓였음) → 그림에서 수면으로 스며들어 녹아듦 (닿는 순간 사라지던 것) */
            } else
            if (x[1] <= S) {   /* 물이 됨 */
                F->vol += q; gone = 1;
                if (F->emode == FM_HEIGHT) {   /* 그 칸 둘레 3 × 3 에 부피 (한 칸에 몰면 칸마다 뾰족하게 솟음) */
                    int c = flhCol(F, x[0], x[2]), ix = c % F->gx, jz = c / F->gx; int nearB = 0;
                    for (int b = -1; b <= 1 && !nearB; b++) for (int a = -1; a <= 1; a++) { int i2 = ix + a, j2 = jz + b; if (i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz && F->hd[i2 + j2 * F->gx] > 0) { nearB = 1; break; } }
                    if (nearB) { ev += q; goto merged; }   /* (0.9.6b) 몸 밑 · 바로 옆 칸 (몸을 타고 흘러내린 물): 물 전체에 고루 — 그 칸에 쌓이면 수면이 몸 둘레에만 솟아 무거운 액체 (수은) 에서 몸이 튀어 오름 */
                    static int oldPile = -1; if (oldPile < 0) oldPile = getenv("JDH_OLDPILE") != NULL;
                    if (oldPile) {   /* (0.9.7a) 떨어진 물은 먼저 그 자리에 쌓임 (hp · 둥근 둔덕 · 반지름 ≈ 0.12) → flhPile 이 천천히 물결 장으로 풂: 물줄기가 떨어지는 곳이 가장 높음
                           가운데는 떨어진 빠르기만큼 덜 쌓임 (물줄기 힘이 누름 · 4 m/s 에서 가운데 몫 절반) */
                        int R = (int)ceil(fmax(0.06, 1.7 * F->sp) / fmin(F->cx, F->cz)); if (R < 2) R = 2; if (R > 6) R = 6;
                        double Rr = R + 0.5, pc = fmin(0.95, -v[1] / 3), W[13][13], sw = 0;
                        for (int b = -R; b <= R; b++) for (int a = -R; a <= R; a++) {
                            double r2 = (a * a + b * b) / (Rr * Rr), w = r2 < 1 ? (1 - r2) * (1 - r2) * (1 - pc * exp(-r2 * 8)) : 0; int i2 = ix + a, j2 = jz + b;
                            if (i2 < 0 || j2 < 0 || i2 >= F->gx || j2 >= F->gz) w = 0; W[b + R][a + R] = w; sw += w;
                        }
                        if (sw <= 0) F->hp[c] += q / ca; else for (int b = -R; b <= R; b++) for (int a = -R; a <= R; a++) if (W[b + R][a + R] > 0) F->hp[ix + a + (jz + b) * F->gx] += W[b + R][a + R] / sw * q / ca;
                    }   /* (0.10.2 · 사용자: 「물 닿기 전 뭉쳐지는 게 매우 그럼」) 둔덕을 쌓지 않음: 부피는 물 전체 (vol) 로 · 떨어진 힘 (아래 운동량) 이 그 자리를 오목하게 누르고 둘레로 물결 — 실제 물줄기 밑은 솟지 않고 파임 */
                    /* (0.10.2 · 사용자: 「흘러들어갈 때 질량 등 고려해 파동」) 운동량: 방울 (부피 q · 빠르기 vs) 이 칸의 물기둥 (넓이 ca × 깊이 D) 을 누름 → 수면 빠르기 −q·vs / (ca·D) · 이웃은 그만큼 올림 (합 0 = 부피 그대로) — 예전 고정 0.03 × 빠르기 */
                    double Dp = fmax(F->hh[c], 2 * F->sp), vs2 = fmin(8.0, fmax(0, -v[1])), dv = getenv("JDH_OLDWAVE") ? fmax(-3, v[1]) * 0.03 : -fmin(0.6, q * vs2 / (ca * Dp));
                    int nn = 0, nb4[4];
                    if (ix > 0) nb4[nn++] = c - 1; if (ix < F->gx - 1) nb4[nn++] = c + 1; if (jz > 0) nb4[nn++] = c - F->gx; if (jz < F->gz - 1) nb4[nn++] = c + F->gx;
                    if (F->nn[i] == 7) { dv = 0; vs2 = 0; }   /* 잠긴 물줄기: 들어갈 때 이미 누름 */
                    if (nn) { F->hv[c] += dv; for (int u = 0; u < nn; u++) F->hv[nb4[u]] -= dv / nn; }
                    if (F->hf && F->ofm > 0 && vs2 > 0.6) {   /* (0.10.2) 거품: 떨어진 물이 공기를 끌고 들어감 (빠를수록 · 둘레 3 × 3) */
                        double fa = F->ofm * (vs2 - 0.6) * q / ca * 0.45;
                        for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) { int i2 = ix + a, j2 = jz + b; if (i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz) F->hf[i2 + j2 * F->gx] += fa * (a || b ? 0.5 : 1); }
                    }
                    merged:;
                } else if (F->rpt <= 0 && F->nrp < 16) { double *r = F->rp[F->nrp++]; r[0] = x[0]; r[1] = x[2]; r[2] = F->tv; r[3] = 0.008; r[4] = 0.8; F->rpt = 0.12; }
            } else {   /* (0.9.6b) 수면 위 (몸 위 등) 에서 0.5 초 넘게 멈춤 → 그 칸의 물이 됨 (쌓여 남지 않게 · 양 그대로) */
                double s2 = dot3g(v, v); if (s2 < 0.04) { if (++F->slp[i] > 30) { gone = 1; F->vol += q; ev += q; } } else F->slp[i] = 0;
            }
        } else if (!gone && F->nn[i] == 3) {   /* (0.9.7a) 넘친 물: 바닥 (몸 윗면) 에 닿은 지 0.4 초 → 사라짐 (양은 이미 뺐음) */
            if (land) { F->slp[i]++; v[0] *= 0.85; v[2] *= 0.85; } if (F->slp[i] > 24) gone = 1;   /* 바닥에서는 멀리 미끄러지지 않음 */
        } else if (!gone) {   /* 밖에서 멈춤 1.5 초: 물줄기는 쏟아진 것 (사라짐) · 튄 물방울은 가장 가까운 칸으로 돌아옴 (양이 줄지 않게) */
            double s2 = dot3g(v, v); if (s2 < 0.09) { if (++F->slp[i] > 90) { gone = 1; if (F->nn[i] == 1) { F->vol += q; ev += q; } } } else F->slp[i] = 0;
        }
        if (gone) continue;
        if (w != i) { memcpy(&F->x[w * 3], x, sizeof(double) * 3); memcpy(&F->v[w * 3], v, sizeof(double) * 3); F->slp[w] = F->slp[i]; F->nn[w] = F->nn[i]; } w++;
    }
    F->n = w;
    if (ev > 0 && F->emode == FM_HEIGHT) { int G = F->gx * F->gz; double d = ev / (ca * G); for (int c = 0; c < G; c++) F->hh[c] += d; }   /* (0.9.6b) 멈춰서 물이 된 방울은 물 전체에 고루 (한 칸에 몰면 뾰족하게 솟고, 몸 밑 칸이면 몸을 띄움) */
    if (F->nrp) { int r = 0; for (int s = 0; s < F->nrp; s++) if (F->tv - F->rp[s][2] < 3) { if (r != s) memcpy(F->rp[r], F->rp[s], sizeof F->rp[0]); r++; } F->nrp = r; }   /* 다 잦아든 둥근 물결은 뺌 */
}
static double flhRimAt(int nb, double x, double z, double S, double fl) {   /* (x, z) 세로줄의 둑 높이: 수면 S 아래까지 내려오고 윗면이 액체 바닥 fl 보다 높은 몸 (바닥 몸은 둑이 아님) 가운데 가장 높은 윗면 (없으면 −∞) */
    double r = -1e30, lo, hi;
    for (int j = 0; j < nb; j++) { BCache *k = &BCC[j]; if (k->skip) continue; if (flhChord(k, x, z, &lo, &hi) && lo < S && hi > fl && hi > r) r = hi; }
    return r;
}
static void flhSpill(Flu *F, int nb, double h) {   /* (0.9.7a) 흘러넘침: 가장자리 칸 수면이 바깥 둑 (그 자리의 몸 윗면) 보다 높으면 넘친 만큼 (보 공식 · 0.6 × 폭 × d × √(g d)) 덜어 둑 너머로 물방울을 냄
                                                       둑이 될 몸이 없는 가장자리는 예전처럼 보이지 않는 벽 (넘치지 않음) · 넘친 물방울 (nn = 3 · 그림 상자에 들어감) 은 다시 이 물이 되지 않음 (몸 윗면 (바닥) 에 닿고 0.4 초 뒤 사라짐) */
    int gx = F->gx, gz = F->gz, ne = 2 * (gx + gz); if (!F->spa || !nb) return;
    double g = BOX_G * fabs(boxGrav), q = F->sp * F->sp * F->sp, ca = F->cx * F->cz, st = 0.5 * fmin(F->cx, F->cz), reach = fmax(0.3, 4 * fmax(F->cx, F->cz));
    for (int e = 0; e < ne; e++) {
        int s = e < gx ? 0 : e < 2 * gx ? 1 : e < 2 * gx + gz ? 2 : 3, t = s == 0 ? e : s == 1 ? e - gx : s == 2 ? e - 2 * gx : e - 2 * gx - gz;
        int i = s < 2 ? t : (s == 2 ? 0 : gx - 1), j = s < 2 ? (s == 0 ? 0 : gz - 1) : t, c = i + j * gx;
        double ox = s == 2 ? -1 : s == 3 ? 1 : 0, oz = s == 0 ? -1 : s == 1 ? 1 : 0, S = F->y0 + F->hh[c] + F->hp[c] + F->hg;
        double px = s < 2 ? F->fx0 + (i + 0.5) * F->cx : (s == 2 ? F->fx0 : F->fx0 + F->fw), pz = s < 2 ? (s == 0 ? F->fz0 : F->fz0 + F->fd) : F->fz0 + (j + 0.5) * F->cz;
        double rim = -1e30, d0 = 0;
        for (double d = st; d <= reach && rim < -1e29; d += st) { rim = flhRimAt(nb, px + ox * d, pz + oz * d, S, F->y0 + 0.5 * F->sp); d0 = d; }   /* 가장자리 바깥에서 가장 가까운 둑 */
        if (rim < -1e29 || S <= rim) continue;
        double dh = S - rim, Lw = s < 2 ? F->cx : F->cz, dv = fmin(0.6 * Lw * dh * sqrt(g * dh) * h, 0.5 * dh * ca);
        if (dv > F->hh[c] * ca) dv = fmax(0, F->hh[c] * ca);
        F->hh[c] -= dv / ca; F->vol -= dv; F->spa[e] += dv;
        if (F->spa[e] < q) continue;
        double d1 = d0; while (d1 < d0 + 2 && flhRimAt(nb, px + ox * d1, pz + oz * d1, rim + 1e-6 + F->sp, F->y0 + 0.5 * F->sp) >= rim - F->sp) d1 += st;   /* 둑 바깥 끝 */
        double vo = 0.15 + 0.6 * sqrt(g * dh);   /* 둑을 넘는 빠르기 (얕게 넘치면 벽을 타고 흐르듯) */
        while (F->spa[e] >= q) {
            F->spa[e] -= q; if (F->n >= FLU_MAX) continue;   /* 입자 한도: 넘친 물은 그냥 사라짐 */
            fluGrow(F, F->n + 1); int n = F->n++; F->spn++; double u = ((F->spn * 2654435761u) >> 8 & 1023) / 1023.0 - 0.5;
            double *x = &F->x[n * 3], *v = &F->v[n * 3];
            x[0] = px + ox * (d1 + 0.5 * F->sp) + (s < 2 ? u * F->cx : 0); x[1] = rim + 0.5 * F->sp; x[2] = pz + oz * (d1 + 0.5 * F->sp) + (s < 2 ? 0 : u * F->cz);
            v[0] = ox * vo; v[1] = 0; v[2] = oz * vo; F->slp[n] = 0; F->nn[n] = 3;
        }
    }
}
static void flhPile(Flu *F, double h) {   /* (0.9.7a) 쌓인 물 hp → 물결 장 hh (0.35 초에 1/e · 끈적일수록 느림 · 한 칸 높이 0.12 를 넘는 몫은 바로) */
    double k = 1 - exp(-h / (0.35 * (1 + 3 * F->visc))), cap = 0.12; int G = F->gx * F->gz;
    for (int c = 0; c < G; c++) { double p = F->hp[c]; if (p == 0) continue; double t = p * k; if (p - t > cap) t = p - cap; F->hp[c] -= t; F->hh[c] += t; }
}
/* (0.10.2 · 사용자: 「물은 현실성 극대화」) 거품: 떨어진 물 · 튄 곳 · 빠르게 오르내리는 수면 (부서지는 물결) 에서 생겨, 물 흐름 (SWE 빠르기) 을 따라 떠가며
   터져 사라짐 (물 ≈ 2 초에 1/e · 머티리얼마다 다름) — 그림은 수면 꼭짓점을 희게 (JDH_NOFOAM=1 끔) */
static void flhFoam(Flu *F, double h) {
    if (F->ja > 0) { F->ja *= exp(-h / 0.12); if (F->ja < 1e-4) F->ja = 0; }   /* 물줄기가 멈추면 고리도 0.1 초 남짓에 잦아듦 */
    if (!F->hf || F->ofm <= 0) return; static int off = -1; if (off < 0) off = getenv("JDH_NOFOAM") != NULL; if (off) { memset(F->hf, 0, sizeof(double) * F->gx * F->gz); return; }
    int gx = F->gx, gz = F->gz, n = gx * gz; double cx = F->cx, cz = F->cz, *Q = F->hn;   /* hn 은 걸음 사이에 비어 있음 (그림 때만 씀) */
    for (int c = 0; c < n; c++) { double vz = fabs(F->hv[c]); if (vz > 0.25) F->hf[c] += F->ofm * (vz - 0.25) * h * 1.6; }   /* 빠르게 솟는 수면 = 부서짐 */
    for (int j = 0; j < gz; j++) for (int i = 0; i < gx; i++) {   /* 떠감: 칸 가운데 빠르기로 거꾸로 따라가 읽음 (반 라그랑주) */
        double u = F->su ? 0.5 * (F->su[i + j * (gx + 1)] + F->su[i + 1 + j * (gx + 1)]) : 0, w = F->sw ? 0.5 * (F->sw[i + j * gx] + F->sw[i + (j + 1) * gx]) : 0;
        double px = i - u * h / cx, pz = j - w * h / cz; if (px < 0) px = 0; if (pz < 0) pz = 0; if (px > gx - 1) px = gx - 1; if (pz > gz - 1) pz = gz - 1;
        int i0 = (int)px, j0 = (int)pz, i1 = i0 + 1 < gx ? i0 + 1 : i0, j1 = j0 + 1 < gz ? j0 + 1 : j0; double tx = px - i0, tz = pz - j0;
        Q[i + j * gx] = (F->hf[i0 + j0 * gx] * (1 - tx) + F->hf[i1 + j0 * gx] * tx) * (1 - tz) + (F->hf[i0 + j1 * gx] * (1 - tx) + F->hf[i1 + j1 * gx] * tx) * tz;
    }
    double dk = exp(-h / (2.0 * F->ofm + 0.2)), df = 0.06;   /* 터짐 · 조금 퍼짐 */
    for (int j = 0; j < gz; j++) for (int i = 0; i < gx; i++) { int c = i + j * gx; double s = 0; int k = 0;
        if (i > 0) { s += Q[c - 1]; k++; } if (i < gx - 1) { s += Q[c + 1]; k++; } if (j > 0) { s += Q[c - gx]; k++; } if (j < gz - 1) { s += Q[c + gx]; k++; }
        double v = Q[c] + (k ? df * (s / k - Q[c]) : 0); v *= dk; F->hf[c] = v > 1.5 ? 1.5 : v < 0 ? 0 : v; }
}
static void flhSub(Flu *F, Obj **B, int nb, double h) {   /* height · visual 의 한 걸음 (1/60 초) */
    F->tv += h; fluPourSpawn(F, h);
    if (F->emode == FM_HEIGHT) { flhDisplace(F, B, nb, h); if (!ARCADE) flhForces(F, B, nb, h); flhSpill(F, nb, h); flhPile(F, h);   /* ARCADE: 물이 몸을 안 밂 (몸이 물결을 만드는 것은 그대로) */  flhWave(F, h); }
    else flvRipples(F, nb, h);
    flhParts(F, nb, h);
    if (F->emode == FM_HEIGHT) flhFoam(F, h);
}
static void fluTri(Flu *F, int *nt, const double *a, const double *b, const double *c, const double *want) {   /* 삼각형 하나 (앞면이 want 쪽으로) */
    double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, n[3]; cross3(e1, e2, n);
    if (dot3g(n, want) < 0) { const double *t = b; b = c; c = t; }
    fluCap(F, *nt + 1); double (*o)[3] = F->md->v + (long)*nt * 3; const double *p[3] = {a, b, c};
    for (int q = 0; q < 3; q++) for (int k = 0; k < 3; k++) o[q][k] = p[q][k] - F->P[k];
    { double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, m[3]; cross3(e1, e2, m); double l = sqrt(dot3g(m, m)); if (l < 1e-12) l = 1;
      float *N = F->md->p[0].nrm[*nt]; for (int q = 0; q < 3; q++) for (int k = 0; k < 3; k++) N[q * 3 + k] = (float)(m[k] / l); }
    F->md->p[0].fm[*nt][0] = F->md->p[0].fm[*nt][1] = F->md->p[0].fm[*nt][2] = 0;
    (*nt)++;
}
/* (0.10.2) 수면 삼각형: 꼭짓점마다 법선 (물결 기울기 · 반사가 물결을 따라 흐름) + 거품 */
static void fluTriS(Flu *F, int *nt, const double *a, const double *b, const double *c, const double *na, const double *nb_, const double *nc, double fa, double fb, double fc) {
    double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, n[3]; cross3(e1, e2, n);
    if (n[0] * (na[0] + nb_[0] + nc[0]) + n[1] * (na[1] + nb_[1] + nc[1]) + n[2] * (na[2] + nb_[2] + nc[2]) < 0) { const double *t = b; b = c; c = t; t = nb_; nb_ = nc; nc = t; double f = fb; fb = fc; fc = f; }   /* 앞면 = 꼭짓점 법선 쪽 */
    fluCap(F, *nt + 1); double (*o)[3] = F->md->v + (long)*nt * 3; const double *p[3] = {a, b, c}, *nn[3] = {na, nb_, nc}; double ff[3] = {fa, fb, fc};
    float *N = F->md->p[0].nrm[*nt], *Fm = F->md->p[0].fm[*nt];
    for (int q = 0; q < 3; q++) { for (int k = 0; k < 3; k++) { o[q][k] = p[q][k] - F->P[k]; N[q * 3 + k] = (float)nn[q][k]; } Fm[q] = (float)(ff[q] > 1 ? 1 : ff[q]); }
    (*nt)++;
}
static void flhMesh(Flu *F) {   /* height · visual 그림: 날고 있는 물방울 (등치면) + 수면 (곱게 나눈 격자) + 옆 네 면 + 바닥 */
    fluMesh(F); Model3 *md = F->md; int nt = md->p[0].ntri;
    fluStream(F, &nt); fluDrops(F, &nt); md->p[0].ntri = nt;
    if (F->vol <= 0 || F->fw <= 0 || F->fd <= 0) { md->nv = nt * 3; return; }
    int sx, sz;
    if (F->emode == FM_VIS) { double r = F->fw / F->fd; sx = r >= 1 ? 48 : (int)fmax(2, lround(48 * r)); sz = r >= 1 ? (int)fmax(2, lround(48 / r)) : 48; }
    else { int sub = (int)ceil(64.0 / (F->gx > F->gz ? F->gx : F->gz)); if (sub < 1) sub = 1; if (sub > 4) sub = 4; sx = F->gx * sub; sz = F->gz * sub; }
    static double *Y; static int cy; int nvx = (sx + 1) * (sz + 1); if (nvx > cy) { cy = nvx; Y = jb_realloc(Y, sizeof(double) * cy); }
    double y0 = F->y0, mn = y0 + 0.002;
    if (F->emode == FM_VIS) flvSurf(F, sx, sz, Y);
    else { for (int c = 0; c < F->gx * F->gz; c++) F->hn[c] = F->hh[c] + F->hp[c]; }   /* hn = 그림용 수면 (물결 + 쌓인 몫 · 걸음 사이에는 안 씀) */
    if (F->emode != FM_VIS) for (int j = 0; j <= sz; j++) for (int i = 0; i <= sx; i++) Y[i + j * (sx + 1)] = y0 + flhSmooth(F, F->hn, F->fx0 + F->fw * i / sx, F->fz0 + F->fd * j / sz) + F->hg;
    {   /* (0.10.2 · 사용자: 「동심원으로 퍼지게」) 물줄기가 때리는 자리의 잔물결 고리 — 모세관-중력파 (ω² = g·k + (σ/ρ)·k³ · 물 λ ≈ 4 cm → 약 7 Hz · 속도 0.27 m/s)
           높이 ∝ 세기 / √거리 · 점성으로 바깥에서 사라짐 · 가운데 (물줄기 굵기 안) 는 없음 — 거친 계산 격자 (≈ 1.4 cm) 로는 고리가 안 보여 그림에서 더함 (JDH_NORINGS=1 끔) */
        static int nor = -1; if (nor < 0) nor = getenv("JDH_NORINGS") != NULL;
        if (!nor && F->emode == FM_HEIGHT && F->ja > 1e-4) {
            double lam = 0.04, k = 6.283185307 / lam, g = 9.8, sg = 7.3e-5 * (F->ten > 0 ? F->ten / 0.45 : 1), om = sqrt(g * k + sg * k * k * k);
            double A = 0.0010 * F->ja * (1 - 0.8 * fmin(1, F->visc)), r0 = 0.6 * lam, rd = 0.22 * (1 - 0.7 * fmin(1, F->visc));
            for (int j = 0; j <= sz; j++) for (int i = 0; i <= sx; i++) { double x = F->fx0 + F->fw * i / sx - F->jx, z = F->fz0 + F->fd * j / sz - F->jz, r = sqrt(x * x + z * z);
                if (r < 0.25 * r0 || r > 4 * rd) continue; double w = (r < r0 ? (r - 0.25 * r0) / (0.75 * r0) : 1) * sqrt(r0 / fmax(r, r0)) * exp(-r / rd);
                Y[i + j * (sx + 1)] += A * w * sin(k * r - om * F->tv); }
        }
    }
    for (int c = 0; c < nvx; c++) if (Y[c] < mn) Y[c] = mn;
    if (F->emode == FM_HEIGHT && F->clar <= 0 && !getenv("JDH_NOSTREAMCLIP")) {   /* (0.10.2 · 사용자: 「물은 왼쪽이 자연스러워」) 사실적 투명에서도 물속 물줄기를 남김 (잘라 낸 판 991dd6f 되돌림) */   /* 비치는 물 (setClarity) 이면 물속 물줄기도 보임 */   /* (0.10.2 · 「물 닿기 전 뭉쳐지는 게 그럼」) 물줄기 · 물방울 겉면 중 수면 아래 (물속) 삼각형은 버림 — 깊이 버퍼 없는 기본 그리기에서 물속 끝 (둥근 머리) 이 수면 위에 덧그려져 혹처럼 보였음 */
        int w = 0; Part3 *pt = &md->p[0];
        for (int k = 0; k < nt; k++) { double (*v)[3] = md->v + (long)k * 3; int below = 1;
            for (int q = 0; q < 3 && below; q++) { double x = v[q][0] + F->P[0], y = v[q][1] + F->P[1], z = v[q][2] + F->P[2];
                if (!flhIn(F, x, z) || y > y0 + flhSmooth(F, F->hn, x, z) + F->hg - 0.25 * F->sp) below = 0; }
            if (below) continue;
            if (w != k) { memcpy(md->v + (long)w * 3, v, sizeof(double) * 9); memcpy(pt->nrm[w], pt->nrm[k], sizeof(float) * 9); memcpy(pt->fm[w], pt->fm[k], sizeof(float) * 3); }
            w++; }
        nt = w; pt->ntri = nt;
    }
    double dn[3] = {0, -1, 0};
    #define FV(i, j, o) double o[3] = {F->fx0 + F->fw * (i) / sx, Y[(i) + (j) * (sx + 1)], F->fz0 + F->fd * (j) / sz}
    static int flatS = -1; if (flatS < 0) flatS = getenv("JDH_FLATWAVE") != NULL;
    double dx = F->fw / sx, dz = F->fd / sz;
    #define VN(i, j, o) double o[3]; { int i0_ = (i) > 0 ? (i) - 1 : (i), i1_ = (i) < sx ? (i) + 1 : (i), j0_ = (j) > 0 ? (j) - 1 : (j), j1_ = (j) < sz ? (j) + 1 : (j); \
        o[0] = flatS ? 0 : -(Y[i1_ + (j) * (sx + 1)] - Y[i0_ + (j) * (sx + 1)]) / ((i1_ - i0_) * dx); o[1] = 1; o[2] = flatS ? 0 : -(Y[(i) + j1_ * (sx + 1)] - Y[(i) + j0_ * (sx + 1)]) / ((j1_ - j0_) * dz); \
        double l_ = sqrt(o[0] * o[0] + 1 + o[2] * o[2]); o[0] /= l_; o[1] /= l_; o[2] /= l_; }
    #define FM(i, j) (F->hf && F->emode == FM_HEIGHT ? flhAt(F, F->hf, F->fx0 + F->fw * (i) / sx, F->fz0 + F->fd * (j) / sz) : 0)
    for (int j = 0; j < sz; j++) for (int i = 0; i < sx; i++) {
        FV(i, j, a); FV(i + 1, j, b); FV(i, j + 1, c); FV(i + 1, j + 1, d);
        VN(i, j, na); VN(i + 1, j, nb_); VN(i, j + 1, nc); VN(i + 1, j + 1, nd);
        double fa = FM(i, j), fb = FM(i + 1, j), fc = FM(i, j + 1), fd = FM(i + 1, j + 1);
        fluTriS(F, &nt, a, c, b, na, nc, nb_, fa, fc, fb); fluTriS(F, &nt, b, c, d, nb_, nc, nd, fb, fc, fd);
    }
    #undef VN
    #undef FM
    for (int s = 0; s < 4; s++) {   /* 옆 네 면 (바닥 y0 에서 수면까지) */
        int alongX = s < 2, m = alongX ? sx : sz; double out[3] = {s == 2 ? -1 : s == 3 ? 1 : 0, 0, s == 0 ? -1 : s == 1 ? 1 : 0};
        for (int t = 0; t < m; t++) {
            int i0 = alongX ? t : (s == 2 ? 0 : sx), i1 = alongX ? t + 1 : i0, j0 = alongX ? (s == 0 ? 0 : sz) : t, j1 = alongX ? j0 : t + 1;
            FV(i0, j0, a); FV(i1, j1, b); double a0[3] = {a[0], y0, a[2]}, b0[3] = {b[0], y0, b[2]};
            fluTri(F, &nt, a0, a, b, out); fluTri(F, &nt, a0, b, b0, out);
        }
    }
    { double a[3] = {F->fx0, y0, F->fz0}, b[3] = {F->fx0 + F->fw, y0, F->fz0}, c[3] = {F->fx0, y0, F->fz0 + F->fd}, d[3] = {F->fx0 + F->fw, y0, F->fz0 + F->fd}; fluTri(F, &nt, a, b, c, dn); fluTri(F, &nt, b, d, c, dn); }
    #undef FV
    md->nv = nt * 3; md->p[0].ntri = nt; md->rad = 0;
}
static void fluDraw(Flu *F) { if (F->emode == FM_PART) fluMesh(F); else flhMesh(F); }
static void fluToHF(Flu *F) {   /* 입자 → 높이장 (칸마다 입자 수 × 간격³ · 두 번 고르게 · 부피 그대로) */
    flhGrid(F); double q = F->sp * F->sp * F->sp, ca = F->cx * F->cz; int G = F->gx * F->gz;
    for (int i = 0; i < F->n; i++) F->hh[flhCol(F, F->x[i * 3], F->x[i * 3 + 2])] += q / ca;
    F->vol = F->n * q; F->n = 0;
    for (int it = 0; it < 2; it++) {
        memcpy(F->hn, F->hh, sizeof(double) * G);
        for (int j = 0; j < F->gz; j++) for (int i = 0; i < F->gx; i++) { int c = i + j * F->gx;
            if (i < F->gx - 1) { double f = 0.125 * (F->hh[c] - F->hh[c + 1]); F->hn[c] -= f; F->hn[c + 1] += f; }
            if (j < F->gz - 1) { double f = 0.125 * (F->hh[c] - F->hh[c + F->gx]); F->hn[c] -= f; F->hn[c + F->gx] += f; } }
        memcpy(F->hh, F->hn, sizeof(double) * G);
    }
}
static void fluFromHF(Flu *F) {   /* 높이장 · visual → 입자 (setLiquid 와 같은 격자 · 칸마다 물 높이만큼 쌓음 · 모두 합해 부피 ÷ 간격³ 개) */
    if (F->hh && F->hp) for (int c = 0; c < F->gx * F->gz; c++) { F->hh[c] += F->hp[c]; F->hp[c] = 0; }   /* (0.9.7a) 쌓인 몫도 물 높이로 */
    double q = F->sp * F->sp * F->sp; long N = lround(F->vol / q); if (N > FLU_MAX - F->n) N = FLU_MAX - F->n; if (N < 0) N = 0;
    int nx = F->lnx, nz = F->lnz; double *cnt = jb_alloc(sizeof(double) * nx * nz), sum = 0, lv = F->vol / (F->fw * F->fd);
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
        double x = F->fx0 + (i + 0.5) * F->sp, z = F->fz0 + (j + 0.5) * F->sp, w = F->emode == FM_HEIGHT && F->hh ? flhAt(F, F->hh, x, z) : lv;
        cnt[i + j * nx] = w > 0 ? w : 0; sum += cnt[i + j * nx];
    }
    double s = sum > 0 ? N / sum : 0, cum = 0; long placed = 0; fluGrow(F, (int)(F->n + N > 0 ? F->n + N : 1));
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
        cum += cnt[i + j * nx] * s; long tgt = lround(cum); int k = (int)(tgt - placed); placed = tgt;
        for (int y = 0; y < k && F->n < FLU_MAX; y++) {
            int p = F->n++; double *x = &F->x[p * 3];
            x[0] = F->fx0 + (i + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp; x[1] = F->y0 + (y + 0.5) * F->sp; x[2] = F->fz0 + (j + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp;
            F->v[p * 3] = F->v[p * 3 + 1] = F->v[p * 3 + 2] = 0; F->nn[p] = 30; F->slp[p] = 0;
        }
    }
    free(cnt); F->vol = 0; F->nbAll = 1;
}
static void fluSetEMode(Flu *F, int m) {   /* 지금 쓰는 방식을 바꿈 (부피 · fl.count 그대로) */
    if (m != FM_PART && (F->lnx <= 0 || F->lnz <= 0)) m = FM_PART;   /* 크기 0 (붓기로만 채우는 액체) = 늘 입자 */
    int o = F->emode; if (m == o) return;
    if (o == FM_PART) { if (m == FM_HEIGHT) fluToHF(F); else { F->vol = F->n * F->sp * F->sp * F->sp; F->n = 0; } }
    else if (m == FM_PART) { for (int i = 0; i < F->n; i++) F->nn[i] = 30; fluFromHF(F); }
    else if (m == FM_HEIGHT) { flhGrid(F); double lv = F->vol / (F->fw * F->fd); for (int c = 0; c < F->gx * F->gz; c++) F->hh[c] = lv; }   /* visual → height: 고른 수면에서 */
    F->emode = m;
}
static double fluCamDist(const Flu *F) {   /* 메인 카메라 눈에서 액체 상자 (바닥 넓이 × 높이) 까지 */
    double top = F->y0 + (F->emode == FM_PART ? F->lny * F->sp : F->vol / (F->fw * F->fd)), lo[3] = {F->fx0, F->y0, F->fz0}, hi[3] = {F->fx0 + F->fw, top, F->fz0 + F->fd}, d2 = 0;
    for (int a = 0; a < 3; a++) { double e = CAM3.eye[a], d = e < lo[a] ? lo[a] - e : e > hi[a] ? e - hi[a] : 0; d2 += d * d; } return sqrt(d2);
}
static void fluAuto(Flu *F) {   /* 거리 단순화: 멀면 한 단계 (> D) · 두 단계 (> 2D) 아래 · 돌아올 때는 0.9 배 안으로 (경계에서 오락가락하지 않게) */
    double D = F->asd >= 0 ? F->asd : FLU_AUTO; int l = 0;
    if (D > 0 && F->lnx > 0 && F->lnz > 0) {
        double d = fluCamDist(F); l = d > 2 * D ? 2 : d > D ? 1 : 0;
        if (l < F->lvl) { double d9 = d / 0.9; l = d9 > 2 * D ? 2 : d9 > D ? 1 : 0; }
    }
    F->lvl = l; int m = F->mode + l; if (m > FM_VIS) m = FM_VIS; fluSetEMode(F, m);
}

static Flu *fluValid(int k) {   /* 액체 오브젝트가 지워졌거나 다른 모델로 바뀌면 액체도 없앰 */
    Flu *F = FLS[k]; Obj *o = obj_get(F->id);
    if (o && !o->dead && o->kind == OK_M3D && o->m3 && o->m3->model == F->md) return F;
    fluFree(F); FLS[k] = FLS[--nFLS]; return NULL;
}
static void fluStep(Obj **B, int nb, double dt) {   /* boxStep 끝에서: 1/60 초씩 (한 프레임 ≤ 4) */
    for (int k = nFLS - 1; k >= 0; k--) fluValid(k);
    if (!nFLS) return;
    static double HZ, acc; if (!HZ) { const char *e = getenv("JDH_FLU_HZ"); HZ = e ? atof(e) : 60; }
    acc += dt; int sub = (int)floor(acc * HZ + 1e-9); if (sub > 4) { sub = 4; acc = 4 / HZ; } acc -= sub / HZ; double h = 1 / HZ;   /* 고정 걸음 (1/60 초 · 남은 시간은 다음 프레임으로) · 한 프레임 ≤ 4 (느리면 액체만 느려짐) */
    if (!sub) return;
    static int st = -1; static double tS, tM, t0; static int nS, nM; if (st < 0) st = getenv("JDH_FLU_STATS") != NULL; double a0 = st ? perf_now() : 0;
    for (int k = 0; k < nFLS; k++) fluAuto(FLS[k]);   /* 거리 단순화 (프레임마다 · 카메라에서 멀면 한 단계 아래) */
    for (int s = 0; s < sub; s++) { bcFill(B, nb); for (int k = 0; k < nFLS; k++) { Flu *F = FLS[k]; if (F->emode != FM_PART) { flhSub(F, B, nb, h); continue; } int m = F->ten * F->sp / 0.12 > 0.5 ? 2 : 1; for (int q = 0; q < m; q++) fluSub(F, B, nb, h / m); } }   /* 표면장력이 세면 (수은) 반 걸음씩 둘 (한 번에 당기면 덩어리가 터지듯 갈라짐) */
    double a1 = st ? perf_now() : 0;
    for (int k = 0; k < nFLS; k++) fluDraw(FLS[k]);
    if (st) {   /* JDH_FLU_STATS=1: 2 초마다 걸음 · 표면 평균 ms (stderr) */
        tS += a1 - a0; nS += sub; tM += perf_now() - a1; nM++; if (!t0) t0 = a0;
        if (a0 - t0 > 2000) { int zz = 0; if (nFLS) for (int i = 0; i < FLS[0]->n; i++) zz += FLS[0]->slp[i] >= FLU_ZZ; fprintf(stderr, "[flu] %s · 입자 %d (잠 %d) · 걸음 %.3f ms × %.0f/s · 표면 %.3f ms · 삼각형 %d · 화면 %.0f/s\n", nFLS ? FM_NAME[FLS[0]->emode] : "-", nFLS ? FLS[0]->n : 0, zz, tS / nS, nS * 1000 / (a0 - t0), tM / nM, nFLS ? FLS[0]->md->p[0].ntri : 0, nM * 1000 / (a0 - t0)); tS = tM = 0; nS = nM = 0; t0 = a0; }
    }
}
static void fluMake(Node *c, const char *in, const double *p, const double *sz, const char *color) {
    Flu *F = fluOf(in);
    if (!F) {
        F = jb_calloc(sizeof(Flu)); F->id = in; F->visc = 0.02; F->ten = 0.6;   /* 머티리얼이 없으면 물 */
        F->mode = F->emode = FM_HEIGHT; F->asd = -1;   /* 0.9.6: 기본 = 높이장 (사용자) · 거리 단순화 = 전체 값 */
        Model3 *md = jb_calloc(sizeof(Model3)); md->name = "liquid"; md->wat = 1; md->np = 1; md->p = jb_calloc(sizeof(Part3)); F->md = md;
        FLS = jb_realloc(FLS, sizeof(Flu *) * (nFLS + 1)); FLS[nFLS++] = F;
        F->dens = 1;   /* 머티리얼이 없으면 밀도 1 (물) */
        F->of0 = 0.02; F->ofm = 1; md->wat = 1; md->wf0 = 0.02f;   /* (0.10.2) 빛 · 거품은 물 (비침은 setClarity 또는 머티리얼 "water") */
    }
    F->sp = FLU_SP; fluCalib(F); F->mass = F->dens * F->sp * F->sp * F->sp;   /* 입자 하나의 질량 = 밀도 × 간격³ (jook 의 질량 = 밀도 × 부피 와 같은 단위) */
    double one[3] = {1, 1, 1}; memcpy(F->P, p, sizeof F->P); snprintf(F->color, sizeof F->color, "%s", color);
    Obj *o = modelPut(in, F->md, p, one, color, c); if (o && o->m3) o->m3->smo = 1;   /* (0.10.2) 부드러운 음영 (꼭짓점 법선) */
    F->n = 0; F->pour = 0; F->acc = 0; F->vol = 0; F->nrp = 0; F->tv = 0;
    int nx = (int)floor(sz[0] / F->sp + 1e-9), ny = (int)floor(sz[1] / F->sp + 1e-9), nz = (int)floor(sz[2] / F->sp + 1e-9);
    F->lnx = nx; F->lny = ny; F->lnz = nz; F->fx0 = p[0] - sz[0] / 2; F->fz0 = p[2] - sz[2] / 2; F->y0 = p[1] - sz[1] / 2; F->fw = nx * F->sp; F->fd = nz * F->sp;
    int em = F->mode + F->lvl; if (em > FM_VIS) em = FM_VIS; if (nx <= 0 || nz <= 0) em = FM_PART;
    long want = (long)nx * ny * nz; if (want > FLU_MAX && F->mode == FM_PART) RT(c->args.v[1], "입자가 너무 많습니다 (%ld 개 · 한도 %d) — 상자를 줄이거나 fl.setSpacing 을 키우십시오 (fl.setMode 가 \"height\" · \"visual\" 이면 한도 없음)", want, FLU_MAX);
    F->emode = em;
    if (em != FM_PART) {   /* 높이장 · visual: 칸마다 같은 높이 (부피 = 입자로 채울 때와 같음 → fl.count 같음) */
        flhGrid(F); double hy = ny * F->sp; for (int q = 0; q < F->gx * F->gz; q++) F->hh[q] = hy; F->vol = (double)want * F->sp * F->sp * F->sp;
        fluDraw(F); if (!boxOn) { boxOn = 1; boxLast = perf_now(); } return;
    }
    fluGrow(F, (int)(want > 0 ? want : 1));
    for (int z = 0; z < nz; z++) for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) {
        int i = F->n++; double *q = &F->x[i * 3];
        q[0] = p[0] - sz[0] / 2 + (x + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp;
        q[1] = p[1] - sz[1] / 2 + (y + 0.5) * F->sp; q[2] = p[2] - sz[2] / 2 + (z + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp;
        F->v[i * 3] = F->v[i * 3 + 1] = F->v[i * 3 + 2] = 0; F->nn[i] = 30; F->slp[i] = 0;
    }
    F->nbAll = 1;
    fluDraw(F);
    if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
}
/* 실제 액체 (머티리얼을 만들지 않고 이름으로 · 같은 이름의 머티리얼을 만들면 그것이 먼저)
 *   밀도 = g/cm³ · 점성 = log10(점도 mPa·s) / 4 (물 1 → 0 · 꿀 10⁴ → 1) 에 가깝게 · 표면장력 = 물 72 mN/m → 0.6 · 수은 485 → 1 (그 사이 로그) */
/* (0.10.2) 빛: f0 = 바로 볼 때 반사 ((n − 1) / (n + 1))² (물 n 1.333 → 0.02 · 기름 1.47 → 0.036) · clar = 보이는 거리 (m · 0 = 안 비침: 우유 · 피 · 수은)
 *   fm = 거품 (물 1 · 끈적이거나 금속이면 0) · met = 금속 (수은: 거의 거울 · 반사 0.75) */
typedef struct { const char *en, *ko; double d, v, t, f0, clar, fm; int met; } FluKind;
static const FluKind FLK[] = {
    {"water", "물", 1.0, 0.02, 0.45, 0.02, 3.0, 1.0, 0}, {"seawater", "바닷물", 1.025, 0.03, 0.46, 0.021, 1.2, 1.3, 0}, {"oil", "기름", 0.92, 0.45, 0.32, 0.036, 0.6, 0.15, 0},
    {"honey", "꿀", 1.42, 0.95, 0.55, 0.04, 0.12, 0, 0}, {"mercury", "수은", 13.53, 0.03, 1.0, 0.75, 0, 0, 1}, {"milk", "우유", 1.03, 0.08, 0.5, 0.022, 0, 0.5, 0},
    {"alcohol", "알코올", 0.79, 0.03, 0.22, 0.023, 3.0, 0.4, 0}, {"glycerin", "글리세린", 1.26, 0.8, 0.6, 0.036, 2.0, 0.05, 0},
    {"blood", "피", 1.06, 0.15, 0.55, 0.025, 0, 0.3, 0}, {NULL, NULL, 0, 0, 0, 0, 0, 0, 0}};
static void fluOpt(Flu *F, double f0, double clar, double fm, int met) {   /* 머티리얼의 빛 · 거품 → 모델 (그림이 읽음) */
    F->of0 = f0; F->oclr = clar; F->ofm = fm; F->omet = met;   /* oclr = 실제 보이는 거리 (지금은 기록만 · 비침은 setClarity 로 켬) */
    if (F->md) { F->md->wat = met ? 2 : 1; F->md->wf0 = (float)f0; }
}
static void fluMat(Node *c, Env *env) {   /* jook.setObjMaterialAs("액체", "머티리얼") — 밀도 · 점성 · 표면장력 */
    Flu *F = fluOf(jb_in(idArg(c, 0, env)));
    char *nm = strArg(c->args.v[1], env); const char *in = jb_in(nm); int user = 0; for (int i = 0; i < nPMats; i++) if (PMATS[i].id == in) user = 1;
    if (!user) for (const FluKind *k = FLK; k->en; k++) if (!strcmp(nm, k->en) || !strcmp(nm, k->ko)) {
        F->visc = k->v; F->ten = k->t; F->dens = k->d; F->mass = k->d * F->sp * F->sp * F->sp; fluOpt(F, k->f0, k->clar, k->fm, k->met); free(nm); return;
    }
    free(nm);
    PhysMat *t = matOf(c, env, 1);
    F->visc = t->fl ? t->fvisc : 0.02; F->ten = t->fl ? t->ften : 0.6;
    F->dens = t->d; F->mass = t->d * F->sp * F->sp * F->sp; fluOpt(F, 0.03, F->uclar ? F->clar : 0, fmax(0, 1 - F->visc * 1.5), 0);   /* 직접 만든 머티리얼: 거품은 묽을수록 · 비침은 setClarity 로 */
}
static int fluCall(Node *c, Env *env, const char *n) {
    needObj(c);
    if (IS("setLiquid")) {
        double p[3], sz[3]; mat13(c->args.v[0], env, p); mat13(c->args.v[1], env, sz);
        if (!(sz[0] >= 0 && sz[1] >= 0 && sz[2] >= 0)) RT(c->args.v[1], "크기는 0 이상입니다");
        const char *in = jb_in(idArg(c, 2, env)); char color[8]; colorArg(c->args.v[3], env, color);
        fluMake(c, in, p, sz, color); return S_OK;
    }
    if (IS("setSpacing")) { double s = numArg(c->args.v[0], env); if (!(s >= 0.01 && s <= 1)) RT(c->args.v[0], "입자 간격은 0.01 ~ 1 입니다 (받은 값: %g)", s); FLU_SP = s; return S_OK; }
    if (IS("setFluidMate")) {
        PhysMat *t = matOf(c, env, 0); double v = numArg(c->args.v[1], env), s = numArg(c->args.v[2], env);
        if (!(v >= 0 && v <= 1)) RT(c->args.v[1], "점성은 0 ~ 1 입니다 (받은 값: %g)", v);
        if (!(s >= 0 && s <= 1)) RT(c->args.v[2], "표면장력은 0 ~ 1 입니다 (받은 값: %g)", s);
        t->fl = 1; t->fvisc = v; t->ften = s; return S_OK;
    }
    if (IS("setAutoSimplify") && c->args.n == 1) {   /* 전체 (모든 액체 · id 마다 값이 없으면) */
        double d = numArg(c->args.v[0], env); if (!(d >= 0)) RT(c->args.v[0], "거리는 0 이상입니다 (0 = 끔 · 받은 값: %g)", d); FLU_AUTO = d; return S_OK;
    }
    const char *in = jb_in(idArg(c, 0, env)); Flu *F = fluOf(in);
    if (!F) RT(c->args.v[0], "액체 '%s' 이(가) 없습니다 (fl.setLiquid 로 먼저 만드십시오 · 빈 액체 = 크기 [0, 0, 0])", in);
    if (IS("pour")) {
        mat13(c->args.v[1], env, F->ep); mat13(c->args.v[2], env, F->ev); double r = numArg(c->args.v[3], env);
        if (!(r > 0 && r <= 20000)) RT(c->args.v[3], "초당 개수는 0 보다 크고 20000 이하입니다 (받은 값: %g)", r);
        F->rate = r; F->pour = 1; if (!boxOn) { boxOn = 1; boxLast = perf_now(); } return S_OK;
    }
    if (IS("stopPour")) { F->pour = 0; F->acc = 0; return S_OK; }
    if (IS("setMode")) {   /* "height" (기본) · "particle" · "visual" — 바로 바꿈 (부피 그대로) */
        char *m = strArg(c->args.v[1], env); int k = -1; for (int q = 0; q < 3; q++) if (!strcmp(m, FM_NAME[q])) k = q;
        if (k < 0) { char b[64]; snprintf(b, sizeof b, "%s", m); free(m); RT(c->args.v[1], "액체 방식은 \"height\" · \"particle\" · \"visual\" 중 하나입니다 (받은 값: \"%s\")", b); }
        free(m); F->mode = k; int em = k + F->lvl; if (em > FM_VIS) em = FM_VIS; fluSetEMode(F, em); fluDraw(F); return S_OK;
    }
    if (IS("setClarity")) {   /* (0.10.1) 유체 투명도: 물속을 지나는 길이만큼 물색으로 흐려짐 (보이는 거리 = 바닥이 거의 안 보이는 길이 · 0 = 끔) + 물속 안개 */
        double d = numArg(c->args.v[1], env); if (!(d >= 0)) RT(c->args.v[1], "보이는 거리는 0 이상입니다 (0 = 끔 · 받은 값: %g)", d);
        F->clar = d; F->uclar = 1; redraw(); return S_OK;
    }
    if (IS("setAutoSimplify")) { double d = numArg(c->args.v[1], env); if (!(d >= 0)) RT(c->args.v[1], "거리는 0 이상입니다 (0 = 끔 · 받은 값: %g)", d); F->asd = d; return S_OK; }
    RT(c, "Fluwery 에 '%s' 명령어가 없습니다", c->name); return S_OK;
}
Value flu_query(Node *e, Env *env) {   /* fl.count("id") = 입자 수 (height · visual = 부피 ÷ 간격³ + 날고 있는 물방울) · fl.mode("id") = 지금 쓰는 방식 */
    char *id = strArg(e->args.v[0], env); Flu *F = fluOf(jb_in(id)); free(id);
    if (!strcmp(e->name, "mode")) return v_str(F ? FM_NAME[F->emode] : "");
    return v_num(F ? (double)(F->n + lround(F->vol / (F->sp * F->sp * F->sp))) : 0);
}
/* (0.10.1) render.c 가 프레임마다 읽음: setClarity 가 켜진 액체 — [x0, x1, z0, z1, 수면 높이, 흡수 (3 / 보이는 거리), r, g, b] + 모델 */
int flu_waters(double (*w)[9], const Model3 **md, int max) {
    int n = 0;
    for (int q = 0; q < nFLS && n < max; q++) {
        Flu *F = FLS[q]; if (F->clar <= 0 || F->fw <= 0 || F->fd <= 0) continue;
        Obj *o = obj_get(F->id); if (!o || o->dead || o->off || !o->m3 || o->m3->model != F->md) continue;
        double A = F->fw * F->fd, lv = F->y0 + (F->emode == FM_PART ? F->n * F->sp * F->sp * F->sp : F->vol) / A + (F->emode == FM_HEIGHT ? F->hg : 0);
        unsigned r = 60, g = 120, b = 160; if (F->color[0] == '#') sscanf(F->color + 1, "%02x%02x%02x", &r, &g, &b);
        double *W = w[n]; W[0] = F->fx0; W[1] = F->fx0 + F->fw; W[2] = F->fz0; W[3] = F->fz0 + F->fd; W[4] = lv; W[5] = 3 / F->clar; W[6] = r; W[7] = g; W[8] = b; md[n] = F->md; n++;
    }
    return n;
}
extern const unsigned char *proj_bytes(const char *path, size_t *len);
/* ---------- Terra (0.10.1 · Use Terra call tra; · 지형 · 데이터와 계산은 terra.c · 그림은 render.c) ---------- */
static Terra *terOf(const char *in) { Obj *o = obj_get(in); if (!o || o->dead) return NULL; for (int i = 0; i < nTERS; i++) if (TERS[i]->id == in && TERS[i]->o == o) return TERS[i]; return NULL; }
static void terLayerN(Node *c, Env *env, Terra *T, int *k) {
    double n = numArg(c->args.v[1], env); if (!(n >= 1 && n <= 8)) RT(c->args.v[1], "겹 번호는 1 ~ 8 입니다 (받은 값: %g)", n);
    *k = (int)n - 1; (void)T;
}
static int scatCall(Node *c, Env *env, const char *n, Terra *T);
static int caveCall(Node *c, Env *env, const char *n);
static int terHoleAt(const Terra *T, double x, double z);
void gfx_cave_terchanged(Terra *T, Node *c);
static int terCall(Node *c, Env *env, const char *n) {
    needObj(c);
    if (!(IS("heightAt") || IS("slopeAt") || IS("scatterCount") || IS("caveAt"))) ter_bake_pause();   /* (0.10.1) 지형을 바꾸는 명령: 뒤 스레드 굽기가 끝나길 기다리고 멈춤 (다음 그리기에서 풀림) */
    if (IS("setTerrainLimit")) {   /* 한 변의 꼭짓점 (= 높이 그림 픽셀) 수 한도 · 기본 1025 · 이미 만든 지형은 그대로 */
        double v = numArg(c->args.v[0], env); if (!(v >= 17 && v <= TER_LIMMAX)) RT(c->args.v[0], "지형 한도는 17 ~ %d 입니다 (한 변의 꼭짓점 수 · 기본 %d · 받은 값: %g)", TER_LIMMAX, TER_MAXV, v);
        TER_LIM = (int)v; return S_OK;
    }
    if (IS("setTerrain") || IS("setTerrainNoise") || IS("setTerrainFlat")) {
        double p[3], sz[3]; mat13(c->args.v[0], env, p); mat13(c->args.v[1], env, sz);
        if (!(sz[0] > 0 && sz[2] > 0 && sz[1] >= 0)) RT(c->args.v[1], "크기 [가로, 높이, 깊이] 는 가로 · 깊이가 0 보다 크고 높이가 0 이상입니다");
        const char *in = jb_in(idArg(c, 2, env)); int nx = 2, nz = 2; const unsigned char *b = NULL; size_t len = 0;
        if (IS("setTerrain")) {
            char *path = strArg(c->args.v[3], env); b = proj_bytes(path, &len);
            if (!b) { char m[300]; snprintf(m, sizeof m, "%s", path); free(path); RT(c->args.v[3], "높이 그림 '%s' 을(를) 찾을 수 없습니다", m); }
            free(path); int w, h; if (!ter_png_size(b, len, &w, &h)) RT(c->args.v[3], "높이 그림을 읽을 수 없습니다 (PNG · JPG 회색 그림)");
            nx = w > TER_LIM ? TER_LIM : w; nz = h > TER_LIM ? TER_LIM : h;
        } else {
            double g[2]; mat12(c->args.v[3], env, g);
            for (int a = 0; a < 2; a++) if (!(g[a] >= 1 && g[a] <= TER_LIM - 1)) RT(c->args.v[3], "격자 [칸 x, 칸 z] 는 1 ~ %d 칸입니다 (한도는 tra.setTerrainLimit · 받은 값: %g)", TER_LIM - 1, g[a]);
            nx = (int)lround(g[0]) + 1; nz = (int)lround(g[1]) + 1;
        }
        double seed = 0, rough = 0.5;
        if (IS("setTerrainNoise")) { seed = numArg(c->args.v[4], env); rough = numArg(c->args.v[5], env); if (!(rough >= 0 && rough <= 1)) RT(c->args.v[5], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", rough); }
        Model3 *md = jb_calloc(sizeof(Model3)); md->name = "terra"; md->rad = 1e-9;
        double one[3] = {1, 1, 1}; Obj *o = modelPut(in, md, p, one, "#ffffff", c); o->m3->banch = 1;   /* jook 에서는 움직이지 않는 몸 */
        Terra *T = ter_new(in, p, sz, nx, nz); T->o = o; o->ter = T;
        if (b && !ter_png(T, b, len)) RT(c->args.v[3], "높이 그림을 읽을 수 없습니다");
        if (IS("setTerrainNoise")) ter_noise(T, (int)seed, rough);
        redraw(); return S_OK;
    }
    if (IS("addCave") || IS("caveTunnel") || IS("caveRoom") || IS("cavePiece") || IS("caveCarve") || IS("setCaveTexture") || IS("loadCave") || IS("caveSystem") || IS("addRockCave") || IS("caveSpikes") || IS("saveCave") || IS("dropCave")) return caveCall(c, env, n);   /* (0.10.1) 동굴 */
    const char *in = jb_in(idArg(c, 0, env)); Terra *T = terOf(in);
    if (!T) RT(c->args.v[0], "지형 '%s' 이(가) 없습니다 (tra.setTerrain · setTerrainNoise · setTerrainFlat 로 먼저 만드십시오)", in);
    if (IS("raise") || IS("flatten") || IS("smooth")) {
        double xz[2]; mat12(c->args.v[1], env, xz); double r = numArg(c->args.v[2], env), v = numArg(c->args.v[3], env);
        if (!(r > 0)) RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        if (!isfinite(v)) RT(c->args.v[3], "값이 숫자가 아닙니다");
        if (IS("raise")) ter_raise(T, xz[0], xz[1], r, v);
        else if (IS("flatten")) ter_flatten(T, xz[0], xz[1], r, v);
        else { if (!(v >= 0 && v <= 1)) RT(c->args.v[3], "세기는 0 ~ 1 입니다 (받은 값: %g)", v); ter_smooth(T, xz[0], xz[1], r, v); }
        gfx_cave_terchanged(T, c); redraw(); return S_OK;
    }
    if (IS("setHeight")) { double xz[2]; mat12(c->args.v[1], env, xz); double y = numArg(c->args.v[2], env); if (!isfinite(y)) RT(c->args.v[2], "높이가 숫자가 아닙니다"); ter_set(T, xz[0], xz[1], y); gfx_cave_terchanged(T, c); redraw(); return S_OK; }
    if (IS("addLayer")) {
        int k; terLayerN(c, env, T, &k); char *img = strArg(c->args.v[2], env); double tile = numArg(c->args.v[3], env);
        size_t len; if (!proj_bytes(img, &len)) { char m[300]; snprintf(m, sizeof m, "%s", img); free(img); RT(c->args.v[2], "그림 '%s' 을(를) 찾을 수 없습니다", m); }
        if (!(tile > 0)) { free(img); RT(c->args.v[3], "반복 크기는 0 보다 큽니다 (그림 한 장이 덮는 세계 단위 · 받은 값: %g)", tile); }
        TerLay *L = &T->L[k]; ter_lay_free(L); L->tried = 0; L->img = jb_in(img); L->tile = tile; free(img);
        if (k + 1 > T->nl) T->nl = k + 1; ter_retex(T); redraw(); return S_OK;
    }
    if (IS("setLayerRule")) {
        int k; terLayerN(c, env, T, &k); double hr[2], sr[2]; mat12(c->args.v[2], env, hr); mat12(c->args.v[3], env, sr);
        if (!T->L[k].img) RT(c->args.v[1], "겹 %d 이(가) 없습니다 (tra.addLayer 로 먼저 만드십시오)", k + 1);
        for (int a = 0; a < 2; a++) if (!(sr[a] >= 0 && sr[a] <= 90)) RT(c->args.v[3], "경사는 0 ~ 90 (도) 입니다 (받은 값: %g)", sr[a]);
        TerLay *L = &T->L[k]; L->rule = 1; L->h0 = hr[0]; L->h1 = hr[1]; L->s0 = sr[0]; L->s1 = sr[1]; ter_retex(T); redraw(); return S_OK;
    }
    if (IS("setSplatMap")) {
        char *path = strArg(c->args.v[1], env); size_t len; const unsigned char *b = proj_bytes(path, &len);
        if (!b) { char m[300]; snprintf(m, sizeof m, "%s", path); free(path); RT(c->args.v[1], "스플랫 그림 '%s' 을(를) 찾을 수 없습니다", m); }
        free(path); if (!ter_splat(T, b, len)) RT(c->args.v[1], "스플랫 그림을 읽을 수 없습니다");
        ter_retex(T); redraw(); return S_OK;
    }
    if (IS("paint")) {
        int k; terLayerN(c, env, T, &k); double xz[2]; mat12(c->args.v[2], env, xz); double r = numArg(c->args.v[3], env), v = numArg(c->args.v[4], env);
        if (!T->L[k].img) RT(c->args.v[1], "겹 %d 이(가) 없습니다 (tra.addLayer 로 먼저 만드십시오)", k + 1);
        if (!(r > 0)) RT(c->args.v[3], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        if (!(v >= 0 && v <= 1)) RT(c->args.v[4], "세기는 0 ~ 1 입니다 (받은 값: %g)", v);
        ter_paint(T, k, xz[0], xz[1], r, v); redraw(); return S_OK;
    }
    if (IS("setTerrainColor")) { colorArg(c->args.v[1], env, T->color); ter_retex(T); redraw(); return S_OK; }
    if (IS("addGrass")) {   /* (0.10.1) tra.addGrass("id", 겹, "풀.png" ("" = 기본 풀잎), 촘촘함, [키 min, max]) — 겹의 몫만큼 자람 · 같은 겹을 또 부르면 바꿈 · 촘촘함 0 = 뺌 */
        int k; terLayerN(c, env, T, &k); char *img = strArg(c->args.v[2], env); double d = numArg(c->args.v[3], env), hr[2]; mat12(c->args.v[4], env, hr);
        if (*img && !proj_bytes(img, &(size_t){0})) { char m[300]; snprintf(m, sizeof m, "%s", img); free(img); RT(c->args.v[2], "풀 그림 '%s' 을(를) 찾을 수 없습니다 (\"\" = 기본 풀잎)", m); }
        if (!(d >= 0 && d <= 50)) { free(img); RT(c->args.v[3], "촘촘함은 0 ~ 50 입니다 (1 제곱 단위마다 포기 수 · 받은 값: %g)", d); }
        if (!(hr[0] > 0 && hr[1] > 0)) { free(img); RT(c->args.v[4], "풀 키 [min, max] 는 0 보다 큽니다"); }
        int at = -1; for (int g = 0; g < 8; g++) if (T->G[g].dens > 0 && T->G[g].layer == k) at = g;
        if (at < 0) for (int g = 0; g < 8; g++) if (!(T->G[g].dens > 0)) { at = g; break; }
        TerGrass *G = &T->G[at]; free(G->px); G->px = NULL; G->tried = 0; if (G->tex) rd_ter_gone_grass(G);
        G->layer = k; G->img = jb_in(img); free(img); G->dens = d; G->h0 = fmin(hr[0], hr[1]); G->h1 = fmax(hr[0], hr[1]);
        T->ng = 0; for (int g = 0; g < 8; g++) if (T->G[g].dens > 0) T->ng++;
        T->gver++; ter_retex(T); redraw(); return S_OK;   /* 땅 색도 풀 쪽으로 다시 구움 */
    }
    if (IS("setGrassWind")) { double w[2]; mat12(c->args.v[1], env, w); double k = numArg(c->args.v[2], env); if (!(k >= 0 && k <= 1)) RT(c->args.v[2], "바람 세기는 0 ~ 1 입니다 (0 = 멈춤 · 받은 값: %g)", k); T->gwind[0] = w[0]; T->gwind[1] = w[1]; T->gwk = k; redraw(); return S_OK; }
    if (IS("setGrassRange")) { double r = numArg(c->args.v[1], env); if (!(r > 0)) RT(c->args.v[1], "풀이 보이는 거리는 0 보다 큽니다 (받은 값: %g)", r); T->grange = r; redraw(); return S_OK; }
    if (IS("setGrassColor") || IS("setGrassHeight")) {   /* (0.10.1) 겹 하나의 풀 전체: 색 (곱 · 흰색 = 그림 그대로) · 키 [min, max] */
        int k; terLayerN(c, env, T, &k); TerGrass *G = NULL; for (int g = 0; g < 8; g++) if (T->G[g].dens > 0 && T->G[g].layer == k) G = &T->G[g];
        if (!G) RT(c->args.v[1], "겹 %d 에 풀이 없습니다 (tra.addGrass 로 먼저 심으십시오)", k + 1);
        if (IS("setGrassColor")) { char cl[16]; colorArg(c->args.v[2], env, cl); unsigned r = 255, g = 255, b = 255; sscanf(cl[0] == '#' ? cl + 1 : cl, "%02x%02x%02x", &r, &g, &b); G->tint[0] = (unsigned char)r; G->tint[1] = (unsigned char)g; G->tint[2] = (unsigned char)b; G->tset = 1; ter_retex(T); }
        else { double hr[2]; mat12(c->args.v[2], env, hr); if (!(hr[0] > 0 && hr[1] > 0)) RT(c->args.v[2], "풀 키 [min, max] 는 0 보다 큽니다"); G->h0 = fmin(hr[0], hr[1]); G->h1 = fmax(hr[0], hr[1]); T->gver++; }
        redraw(); return S_OK;
    }
    if (IS("tintGrass") || IS("scaleGrass")) {   /* (0.10.1) 그 자리 (반지름 · 가장자리는 부드럽게) 의 풀만: 색 쪽으로 세기만큼 · 키 배율 쪽으로 */
        double xz[2]; mat12(c->args.v[1], env, xz); double r = numArg(c->args.v[2], env); if (!(r > 0)) RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        if (IS("tintGrass")) { char cl[16]; colorArg(c->args.v[3], env, cl); unsigned u3[3] = {255, 255, 255}; sscanf(cl[0] == '#' ? cl + 1 : cl, "%02x%02x%02x", &u3[0], &u3[1], &u3[2]); int rgb[3] = {(int)u3[0], (int)u3[1], (int)u3[2]}; double v = numArg(c->args.v[4], env);
            if (!(v >= 0 && v <= 1)) RT(c->args.v[4], "세기는 0 ~ 1 입니다 (받은 값: %g)", v); ter_grass_tint(T, xz[0], xz[1], r, rgb, v); }
        else { double s = numArg(c->args.v[3], env); if (!(s >= 0 && s <= 4)) RT(c->args.v[3], "키 배율은 0 ~ 4 입니다 (0 = 풀 없음 · 1 = 그대로 · 받은 값: %g)", s); ter_grass_scale(T, xz[0], xz[1], r, s); }
        redraw(); return S_OK;
    }
    if (IS("polyBrush") || IS("clearArea") || IS("addScatter") || IS("setScatterRule") || IS("setScatterCollider") || IS("plant") || IS("clearScatter")) return scatCall(c, env, n, T);
    RT(c, "Terra 에 '%s' 명령어가 없습니다", c->name); return S_OK;
}
/* ---- (0.10.1) Terra 흩뿌리기 (나무 · 바위 · 덤불) — 하나하나가 보통 3D 모델 오브젝트 "<지형>_<종류>_<n>" (그림 · 누르기 · obj.id.* 그대로)
 *   모델 = 기본 ("pine" · "oak" · "bush" · "rock") · 이미 있는 3D 모델 id (그 모양 · 크기 · 면 색 · 텍스쳐를 본뜸) · 모델 파일 · 자리 = 같은 seed 면 늘 같음
 *   규칙 (높이 · 경사 · 크기) 을 바꾸면 그 seed 로 다시 심음 · 콜라이더 = jook 폴리곤 몸 (0 없음 · 1 단순화 · 2 약한 단순화 · 3 사실화 · 4 극사실화) */
typedef struct TerScat { const char *ter, *kind, *tmpl, *mname; Model3 *md; int builtin; double base[3], ymin, ymax, rad;
    int count, seed, col, serial, n, cap; double h0, h1, s0, s1, k0, k1; unsigned rs; const char **ids; Model3 *pmd; const char *pmn; Obj ***pv; } TerScat;   /* (0.10.1) pv = 함께 쓰는 면 (색 칸 SCB 개 · 칸마다 md->np 개) */
static TerScat **TSC; static int nTSC;
typedef struct { const char *ter; double x, z, r; } TerClr;   /* (0.10.1) tra.clearArea 공터 — 흩뿌리기가 비워 둠 */
static TerClr *TCL; static int nTCL;
static int scatInClr(const char *ter, double x, double z, double reach) { for (int i = 0; i < nTCL; i++) if (TCL[i].ter == ter) { double dx = x - TCL[i].x, dz = z - TCL[i].z, m = TCL[i].r + reach; if (dx * dx + dz * dz < m * m) return 1; } return 0; }
static TerScat *scatOf(const char *ter, const char *kind) { for (int i = 0; i < nTSC; i++) if (TSC[i]->ter == ter && TSC[i]->kind == kind) return TSC[i]; return NULL; }
static unsigned scRnd(unsigned *s) { unsigned x = *s ? *s : 2463534242u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
static double scUni(unsigned *s) { return (scRnd(s) & 0xffffff) / 16777216.0; }
static void scatDelObj(const char *id) {
    Obj *o = obj_get(id); if (!o || o->kind != OK_M3D || !o->m3) return;
    for (int k = 0; k < o->m3->nf; k++) { Obj *f = obj_get(o->m3->fids[k]); if (f && f->kind == OK_F3D) { IdSet *fk = setOf(&kids, o->id, 0); if (fk) is_del(fk, f->id); obj_delete(f->id); } }
    if (o->m3->body == 4) gfx_poly_set(o, 0);
    hm_del(&kids, o->id); obj_delete(o->id);
}
static void scatClear(TerScat *S) { for (int i = 0; i < S->n; i++) scatDelObj(S->ids[i]); S->n = 0; }
static void scatTint(Obj *o, TerScat *S, unsigned *rs) {   /* JDH_SCATFACE=1 (전 방식 · 비교용): 나무마다 면 색을 조금씩 (밝기 ±18% · 잎 색) */
    double k = 0.82 + 0.36 * scUni(rs), y = scUni(rs) - 0.5;
    for (int p = 0; p < o->m3->nf; p++) {
        Obj *f = obj_get(o->m3->fids[p]); if (!f || f->kind != OK_F3D) continue;
        double q[3]; hexRgb(f->color, q); int leaf = S->md->np > 1 ? p == 1 : strcmp(S->mname, "rock") != 0;
        double r = q[0] * k * (leaf ? 1 + 0.38 * y : 1), g = q[1] * k * (leaf ? 1 + 0.06 * y : 1), b = q[2] * k * (leaf ? 1 - 0.3 * y : 1);
        snprintf(f->color, sizeof f->color, "#%02x%02x%02x", (int)fmin(255, r), (int)fmin(255, g), (int)fmin(255, b));
    }
}
static int JDH_SCATFACE = -1;
#define SCB_K 32
#define SCB_Y 16
/* (0.10.1) 심은 나무의 면 — 나무마다 면 오브젝트 (Obj + M3 ≈ 1.4 KB) 를 만들지 않고, 색 칸 (밝기 32 × 잎 색 16) 마다 한 벌을 만들어 함께 씀 */
static Obj **scatFaces(TerScat *S, int b, double k, double y, Node *c) {
    if (S->pmd != S->md || S->pmn != S->mname) { S->pv = jb_calloc(sizeof(Obj **) * SCB_K * SCB_Y); S->pmd = S->md; S->pmn = S->mname; }   /* 모델이 바뀜 → 새 벌 (전 벌은 아직 남은 나무가 쓸 수 있어 둠) */
    if (S->pv[b]) return S->pv[b];
    Model3 *md = S->md; int np = md->np ? md->np : 1; Obj **v = jb_calloc(sizeof(Obj *) * np);
    for (int p = 0; p < md->np; p++) {
        char *t = jb_fmt("%s_%s_face%d_%d", S->ter, S->kind, b, p + 1); Obj *f = obj_new(jb_in(t), OK_F3D); free(t);
        f->m3 = jb_calloc(sizeof(M3)); f->m3->part = p; f->m3->model = md;
        snprintf(f->color, sizeof f->color, "%s", md->p[p].color[0] ? md->p[p].color : "#ffffff");
        if (S->builtin) {
            double q[3]; hexRgb(f->color, q); int leaf = md->np > 1 ? p == 1 : strcmp(S->mname, "rock") != 0;
            double r = q[0] * k * (leaf ? 1 + 0.38 * y : 1), g = q[1] * k * (leaf ? 1 + 0.06 * y : 1), bb = q[2] * k * (leaf ? 1 - 0.3 * y : 1);
            snprintf(f->color, sizeof f->color, "#%02x%02x%02x", (int)fmin(255, r), (int)fmin(255, g), (int)fmin(255, bb));
        }
        if (md->p[p].texPath && proj_file(md->p[p].texPath)) { ImgE *e = imgOf(md->p[p].texPath, c);
            f->hasTex = 1; f->tex.ref = e->img; f->tex.path = md->p[p].texPath; f->tex.tid = NULL; f->tex.x1 = 0; f->tex.y1 = 0; f->tex.x2 = e->w; f->tex.y2 = e->h; }
        v[p] = f;
    }
    return S->pv[b] = v;
}
static Obj *scatPut(Node *c, TerScat *S, Terra *T, double x, double z, double k, unsigned *rs) {
    double y, n[3]; if (!ter_at(T, x, z, &y, n)) return NULL;
    double sc[3] = {S->base[0] * k, S->base[1] * k, S->base[2] * k}, H = (S->ymax - S->ymin) * fabs(sc[1]);
    double pos[3] = {x, y - S->ymin * sc[1] - 0.03 * H, z};   /* 밑동이 땅에 조금 묻힘 (비탈에서 뜨지 않게) */
    char *id = jb_fmt("%s_%s_%d", S->ter, S->kind, ++S->serial); const char *in = jb_in(id); free(id);
    if (obj_get(in)) scatDelObj(in);
    if (JDH_SCATFACE < 0) { const char *e = getenv("JDH_SCATFACE"); JDH_SCATFACE = e && *e == '1'; }
    MP_NOFACE = !S->tmpl && !JDH_SCATFACE; Obj *o = modelPut(in, S->md, pos, sc, "#ffffff", c); MP_NOFACE = 0;
    o->m3->rot[1] = scUni(rs) * 360;
    if (!strcmp(S->mname, "rock") && S->builtin) { o->m3->rot[0] = (scUni(rs) - 0.5) * 24; o->m3->rot[2] = (scUni(rs) - 0.5) * 24; }
    if (!o->m3->fids) {   /* 함께 쓰는 면: 기본 모델은 색 칸 (전과 같은 난수 두 개) */
        int b = 0; double k = 1, y = 0;
        if (S->builtin) { double u1 = scUni(rs), u2 = scUni(rs); int kb = (int)(u1 * SCB_K), yb = (int)(u2 * SCB_Y); if (kb >= SCB_K) kb = SCB_K - 1; if (yb >= SCB_Y) yb = SCB_Y - 1;
            b = kb * SCB_Y + yb; k = 0.82 + 0.36 * (kb + 0.5) / SCB_K; y = (yb + 0.5) / SCB_Y - 0.5; }
        o->m3->vf = scatFaces(S, b, k, y, c);
    } else if (S->tmpl) {   /* 본뜬 모델의 면 색 · 투명도 · 텍스쳐 */
        Obj *t = obj_get(S->tmpl);
        if (t && t->m3) for (int p = 0; p < o->m3->nf && p < t->m3->nf; p++) {
            Obj *f = obj_get(o->m3->fids[p]), *g = obj_get(t->m3->fids[p]); if (!f || !g) continue;
            strcpy(f->color, g->color); f->alpha = g->alpha; f->hasTex = g->hasTex; f->tex = g->tex; f->texRot = g->texRot;
        }
    } else if (S->builtin) { scatTint(o, S, rs); modelTex(o, S->md, S->mname, c); }   /* 현실적인 나무 = 내장 텍스쳐 (terra/bark.png …) */
    else modelTex(o, S->md, S->mname, c);
    if (S->col) gfx_poly_set(o, S->col);
    if (S->n == S->cap) { S->cap = S->cap ? S->cap * 2 : 64; S->ids = jb_realloc(S->ids, sizeof(char *) * S->cap); }
    S->ids[S->n++] = in; return o;
}
static void scatPlace(Node *c, TerScat *S, Terra *T) {   /* 그 seed 로 처음부터 다시 심음 — 규칙 (높이 · 경사) 안 · 서로 겹치지 않게 (수평 반지름 × 크기) */
    scatClear(S); S->serial = 0; unsigned rs = (unsigned)S->seed * 2654435761u + 0x9e3779b9u; if (!rs) rs = 1;
    double (*pt)[3] = jb_alloc(sizeof(double) * 3 * (S->count ? S->count : 1)); int np = 0, tries = S->count * 30 + 50;
    double hr = S->rad * fmax(fabs(S->base[0]), fabs(S->base[2]));
    while (np < S->count && tries-- > 0) {
        double x = T->lo[0] + scUni(&rs) * T->ext[0], z = T->lo[2] + scUni(&rs) * T->ext[2], k = S->k0 + (S->k1 - S->k0) * scUni(&rs), y, n[3];
        if (!ter_at(T, x, z, &y, n)) continue;
        double sl = acos(fmin(1, fmax(-1, n[1]))) * 180 / M_PI; if (y < S->h0 || y > S->h1 || sl < S->s0 || sl > S->s1) continue;
        if (scatInClr(S->ter, x, z, k * hr * 0.5) || (T->hole && terHoleAt(T, x, z))) continue;   /* 공터 (가지가 반쯤 걸치는 것까지 비움) */
        int ok = 1; for (int i = 0; i < np && ok; i++) { double dx = pt[i][0] - x, dz = pt[i][1] - z, m = (pt[i][2] + k) * hr * 0.9; if (dx * dx + dz * dz < m * m) ok = 0; }
        if (!ok) continue;
        pt[np][0] = x; pt[np][1] = z; pt[np][2] = k; np++;
    }
    for (int i = 0; i < np; i++) scatPut(c, S, T, pt[i][0], pt[i][1], pt[i][2], &rs);
    free(pt); S->rs = rs ^ 0x5bd1e995u; redraw();
}
static int scatCall(Node *c, Env *env, const char *n, Terra *T) {
    if (IS("polyBrush")) {   /* (0.10.1) tra.polyBrush("지형", "오브젝트", "cut | fill | seat | stamp | set", [폭, 값], 부드러움, "곡선") — 오브젝트 모양으로 깎기 */
        char *oid = strArg(c->args.v[1], env), *ty = strArg(c->args.v[2], env), *es = strArg(c->args.v[5], env); const char *ID = jb_in(oid); free(oid);
        static const char *TY[] = {"cut", "fill", "seat", "stamp", "set"}, *EA[] = {"linear", "smooth", "in", "out", "round"}; int t = -1, ea = -1;
        for (int k = 0; k < 5; k++) if (!strcmp(ty, TY[k])) t = k; for (int k = 0; k < 5; k++) if (!strcmp(es, EA[k])) ea = k;
        if (t < 0) { RT(c->args.v[2], "종류는 \"cut\" (파기) · \"fill\" (쌓기) · \"seat\" (앉히기) · \"stamp\" (찍기) · \"set\" (맞추기) 중 하나입니다 (받은 값: \"%s\")", ty); }
        if (ea < 0) { RT(c->args.v[5], "곡선은 \"linear\" · \"smooth\" · \"in\" · \"out\" · \"round\" 중 하나입니다 (받은 값: \"%s\")", es); }
        free(ty); free(es);
        double pv[2]; mat12(c->args.v[3], env, pv); double sf = numArg(c->args.v[4], env);
        if (!(pv[0] >= 0 && pv[0] <= 10000)) RT(c->args.v[3], "[폭, 값] 의 폭은 0 이상입니다 (받은 값: %g)", pv[0]);
        if (!isfinite(pv[1])) RT(c->args.v[3], "[폭, 값] 의 값이 숫자가 아닙니다");
        if (!(sf >= 0 && sf <= 1)) RT(c->args.v[4], "부드러움은 0 (직각) ~ 1 (부드러움) 입니다 (받은 값: %g)", sf);
        Obj *o = obj_get(ID); if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->model) RT(c->args.v[1], "'%s' 은(는) obJector 3D 오브젝트가 아닙니다", ID);
        M3 *m = o->m3; JPoly *P = jp_new_mesh(m->model); if (!P || P->nt <= 0) { jp_free(P); RT(c->args.v[1], "'%s' 에 삼각형이 없습니다", ID); }
        double pos[3] = {o->pos[0], o->pos[1], m->z}, sc[3] = {o->scale[0], o->scale[1], m->sz}; jp_update(P, pos, m->rot, sc);
        /* 흩뿌린 것: 바뀌기 전 땅 높이를 기억 → 발자국 안은 지움 · 밖은 땅을 따라 옮김 */
        double bx0 = 1e300, bx1 = -1e300, bz0 = 1e300, bz1 = -1e300; for (int k = 0; k < P->nt; k++) for (int e = 0; e < 3; e++) { bx0 = fmin(bx0, P->t[k][3 * e]); bx1 = fmax(bx1, P->t[k][3 * e]); bz0 = fmin(bz0, P->t[k][3 * e + 2]); bz1 = fmax(bz1, P->t[k][3 * e + 2]); }
        double reach = pv[0] + 3 * fmax(T->dx, T->dz); int nS = 0, capS = 0; Obj **SO = NULL; double *SY = NULL;
        for (int s = 0; s < nTSC; s++) { TerScat *S = TSC[s]; if (S->ter != T->id) continue;
            for (int i = 0; i < S->n; i++) { Obj *so = obj_get(S->ids[i]); if (!so || !so->m3) continue; double x = so->pos[0], z = so->m3->z;
                if (x < bx0 - reach || x > bx1 + reach || z < bz0 - reach || z > bz1 + reach) continue;
                if (nS == capS) { capS = capS ? capS * 2 : 64; SO = jb_realloc(SO, capS * sizeof *SO); SY = jb_realloc(SY, capS * sizeof *SY); }
                double y = 0, nn[3]; ter_at(T, x, z, &y, nn); SO[nS] = so; SY[nS++] = y; } }
        int box[4]; unsigned char *mk = NULL; ter_poly_brush(T, (const double (*)[9])P->t, P->nt, t, pv[0], pv[1], sf, ea, box, &mk); jp_free(P); gfx_cave_terchanged(T, c);
        int W = box[2] - box[0] + 1;
        for (int i = 0; i < nS; i++) { Obj *so = SO[i]; double x = so->pos[0], z = so->m3->z, y = 0, nn[3];
            int gi = (int)floor((x - T->lo[0]) / T->dx + 0.5) - box[0], gj = (int)floor((z - T->lo[2]) / T->dz + 0.5) - box[1];
            if (t != 3 && mk && gi >= 0 && gj >= 0 && gi < W && gj <= box[3] - box[1] && mk[(size_t)gj * W + gi]) { so->pos[0] = -1e7; continue; }   /* 발자국 안 → 아래에서 지움 */
            ter_at(T, x, z, &y, nn); if (fabs(y - SY[i]) > 1e-9) { double np[3] = {x, so->pos[1] + y - SY[i], z}; m3Set(so, 0, np); } }
        for (int s = 0; s < nTSC; s++) { TerScat *S = TSC[s]; if (S->ter != T->id) continue; int w = 0;
            for (int i = 0; i < S->n; i++) { Obj *so = obj_get(S->ids[i]); if (so && so->pos[0] == -1e7) { scatDelObj(S->ids[i]); continue; } S->ids[w++] = S->ids[i]; } S->n = w; }
        free(SO); free(SY); redraw(); return S_OK;
    }
    const char *ter = T->id;
    if (IS("clearArea")) {   /* 공터: 그 안의 흩뿌린 것 (모든 종류) 을 지우고 풀을 없앰 · 뒤에 다시 심어도 비워 둠 */
        double xz[2]; mat12(c->args.v[1], env, xz); double r = numArg(c->args.v[2], env);
        if (!(r > 0)) RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        TCL = jb_realloc(TCL, sizeof(TerClr) * (nTCL + 1)); TCL[nTCL++] = (TerClr){ter, xz[0], xz[1], r};
        for (int s = 0; s < nTSC; s++) { TerScat *S = TSC[s]; if (S->ter != ter) continue; int w = 0;
            for (int i = 0; i < S->n; i++) { Obj *o = obj_get(S->ids[i]); double reach = o && o->m3 ? S->rad * fabs(o->scale[0]) * 0.5 : 0;
                if (o && o->m3 && scatInClr(ter, o->pos[0], o->m3->z, reach)) scatDelObj(S->ids[i]); else S->ids[w++] = S->ids[i]; }
            S->n = w; }
        ter_grass_clear(T, xz[0], xz[1], r); T->gver++; redraw(); return S_OK;
    }
    if (IS("addScatter")) {
        char *kind = strArg(c->args.v[1], env), *mn = strArg(c->args.v[2], env); double cnt = numArg(c->args.v[3], env), seed = numArg(c->args.v[4], env);
        if (!*kind || strchr(kind, ' ') || strchr(kind, '<') || strchr(kind, '>')) { free(kind); free(mn); RT(c->args.v[1], "종류 이름은 빈칸 · < > 없이 씁니다 (예: \"tree\")"); }
        if (!(cnt >= 0 && cnt <= 5000)) { free(kind); free(mn); RT(c->args.v[3], "개수는 0 ~ 5000 입니다 (받은 값: %g)", cnt); }
        const char *kin = jb_in(kind); free(kind);
        TerScat *S = scatOf(ter, kin);
        if (!S) { S = jb_calloc(sizeof(TerScat)); S->ter = ter; S->kind = kin; S->h0 = -1e300; S->h1 = 1e300; S->s0 = 0; S->s1 = 35; S->k0 = 0.8; S->k1 = 1.2; S->col = 1; TSC = jb_realloc(TSC, sizeof(TerScat *) * (nTSC + 1)); TSC[nTSC++] = S; }
        Obj *t = obj_get(mn); if (t && t->kind == OK_F3D && t->m3) t = obj_get(t->m3->owner);
        S->tmpl = NULL; S->builtin = 0; S->base[0] = S->base[1] = S->base[2] = 1;
        if (t && t->kind == OK_M3D && t->m3 && t->m3->model && !t->ter && !t->gas && t->m3->model->nv) { S->md = t->m3->model; S->tmpl = t->id; S->base[0] = t->scale[0]; S->base[1] = t->scale[1]; S->base[2] = t->m3->sz; }
        else if ((S->md = m3_builtin(mn))) S->builtin = 1;
        else {
            const char *path = hm_get(&imgAlias, jb_in(mn)); if (!path) { const char *q = mn; while (q[0] == '.' && q[1] == '/') q += 2; path = jb_in(q); }
            extern int jb_is_obj(const char *);
            if (!jb_is_obj(path)) { char m[200]; snprintf(m, sizeof m, "%s", mn); free(mn); RT(c->args.v[2], "'%s' 은(는) 기본 모델 (\"pine\" · \"oak\" · \"bush\" · \"rock\" · \"realoak\" · \"realbirch\" · \"realpine\" · \"realbush\") · 3D 모델 id · 모델 파일 (.obj · .gltf · .glb · .stl · .ply) 이 아닙니다", m); }
            S->md = modelFile(c, c->args.v[2], path); mn = (free(mn), jb_strdup(path));
        }
        S->mname = jb_in(mn); free(mn);
        S->ymin = 1e300; S->ymax = -1e300; S->rad = 0;
        for (int i = 0; i < S->md->nv; i++) { double *v = S->md->v[i]; S->ymin = fmin(S->ymin, v[1]); S->ymax = fmax(S->ymax, v[1]); S->rad = fmax(S->rad, sqrt(v[0] * v[0] + v[2] * v[2])); }
        if (!(S->ymax >= S->ymin)) { S->ymin = S->ymax = 0; }
        S->count = (int)cnt; S->seed = (int)seed; scatPlace(c, S, T); return S_OK;
    }
    char *kind = strArg(c->args.v[1], env); TerScat *S = scatOf(ter, jb_in(kind));
    if (!S) { char m[200]; snprintf(m, sizeof m, "%s", kind); free(kind); RT(c->args.v[1], "지형 '%s' 에 흩뿌린 '%s' 이(가) 없습니다 (tra.addScatter 로 먼저)", ter, m); }
    free(kind);
    if (IS("setScatterRule")) {
        double hr[2], sr[2], kr[2]; mat12(c->args.v[2], env, hr); mat12(c->args.v[3], env, sr); mat12(c->args.v[4], env, kr);
        for (int a = 0; a < 2; a++) if (!(sr[a] >= 0 && sr[a] <= 90)) RT(c->args.v[3], "경사는 0 ~ 90 (도) 입니다 (받은 값: %g)", sr[a]);
        for (int a = 0; a < 2; a++) if (!(kr[a] > 0)) RT(c->args.v[4], "크기 배율은 0 보다 큽니다 (받은 값: %g)", kr[a]);
        S->h0 = fmin(hr[0], hr[1]); S->h1 = fmax(hr[0], hr[1]); S->s0 = fmin(sr[0], sr[1]); S->s1 = fmax(sr[0], sr[1]); S->k0 = fmin(kr[0], kr[1]); S->k1 = fmax(kr[0], kr[1]);
        scatPlace(c, S, T); return S_OK;
    }
    if (IS("setScatterCollider")) {
        double ty = numArg(c->args.v[2], env); if (!(ty >= 0 && ty <= 4 && ty == floor(ty))) RT(c->args.v[2], "콜라이더 종류는 0 ~ 4 입니다 (0 없음 · 1 단순화 · 2 약한 단순화 · 3 사실화 · 4 극사실화 · 받은 값: %g)", ty);
        S->col = (int)ty; for (int i = 0; i < S->n; i++) { Obj *o = obj_get(S->ids[i]); if (o && o->m3) gfx_poly_set(o, S->col); }
        return S_OK;
    }
    if (IS("plant")) {
        double xz[2]; mat12(c->args.v[2], env, xz);
        if (xz[0] < T->lo[0] || xz[0] > T->lo[0] + T->ext[0] || xz[1] < T->lo[2] || xz[1] > T->lo[2] + T->ext[2]) RT(c->args.v[2], "[%g, %g] 은(는) 지형 '%s' 밖입니다", xz[0], xz[1], ter);
        unsigned rs = S->rs ? S->rs : 1; scatPut(c, S, T, xz[0], xz[1], S->k0 + (S->k1 - S->k0) * scUni(&rs), &rs); S->rs = rs; redraw(); return S_OK;
    }
    if (IS("clearScatter")) { scatClear(S); redraw(); return S_OK; }
    return -1;
}
/* ---- (0.10.1) Terra 동굴 — tra.addCave · caveTunnel · caveRoom · cavePiece · caveCarve · setCaveTexture · loadCave · caveAt
 *   조각마다 3D 모델 오브젝트 "<동굴>_<i>_<j>_<k>" (음수는 m) · 면 = 벽 · 바닥 · 천장 (_1 · _2 · _3) · jook 폴리곤 몸 (삼각형 그대로 · 움직이지 않음) */
static int terHoleAt(const Terra *T, double x, double z) {
    if (!T->hole) return 0; double fx = (x - T->lo[0]) / T->dx, fz = (z - T->lo[2]) / T->dz; if (!(fx >= 0 && fz >= 0)) return 0;
    int i = (int)fx, j = (int)fz; if (i >= T->nx - 1 || j >= T->nz - 1) return 0; return T->hole[(size_t)j * (T->nx - 1) + i];
}
static const char *caveOid(Cave *C, CaveCh *h) {
    if (!h->oid) { char b[300], n[3][16]; int v[3] = {h->ci, h->cj, h->ck}; for (int a = 0; a < 3; a++) snprintf(n[a], 16, v[a] < 0 ? "m%d" : "%d", v[a] < 0 ? -v[a] : v[a]);
        snprintf(b, sizeof b, "%s_%s_%s_%s", C->id, n[0], n[1], n[2]); h->oid = jb_in(b); }
    return h->oid;
}
static void caveTex(Cave *C, Obj *o, Node *c) {
    for (int k = 0; k < 3 && k < o->m3->nf; k++) { Obj *f = obj_get(o->m3->fids[k]); if (!f || f->kind != OK_F3D) continue;
        if (!C->tex[k] || !*C->tex[k]) { f->hasTex = 0; continue; }
        ImgE *e = imgOf(C->tex[k], c); f->hasTex = 1; f->tex.ref = e->img; f->tex.path = C->tex[k]; f->tex.tid = NULL; f->tex.x1 = 0; f->tex.y1 = 0; f->tex.x2 = e->w; f->tex.y2 = e->h; }
}
static void caveSync(Cave *C, Node *c, int all) {   /* 바뀐 조각: 구멍 → 하늘빛 → 메쉬 · 몸 · 텍스쳐 → 남은 조각의 하늘빛 · 구멍 칸의 풀 · 흩뿌린 것 */
    Terra *T = C->T; if (all) for (int m = 0; m < C->nch; m++) C->ch[m]->dirty = 1;
    int nh = T ? cave_holes(T) : 0; cave_light(C);
    for (int m = 0; m < C->nch; m++) { CaveCh *h = C->ch[m]; const char *id = caveOid(C, h); Obj *o = obj_get(id);
        if (!h->dirty) { if (o && o->m3 && o->m3->model && o->m3->model->sky) { double org[3] = {o->pos[0], o->pos[1], o->m3->z}; cave_sky_mesh(C, o->m3->model, org); o->m3->model->cvsky = h->skymax / 255.0f; } continue; }
        h->dirty = 0; double org[3]; Model3 *md = cave_mesh(C, h, org);
        if (!md) { if (o) scatDelObj(id); continue; }
        md->cvsky = h->skymax / 255.0f;
        double one[3] = {1, 1, 1}; o = modelPut(id, md, org, one, "#ffffff", c); o->m3->smo = 1; o->m3->banch = 1;
        caveTex(C, o, c); gfx_poly_set(o, 4);
    }
    if (T && nh) {   /* 입구: 풀 없앰 · 그 칸의 흩뿌린 것 지움 */
        if (!T->gsc) { size_t n = (size_t)T->nx * T->nz; T->gsc = jb_alloc(n * sizeof(float)); for (size_t q = 0; q < n; q++) T->gsc[q] = 1; }
        for (int j = 0; j < T->nz - 1; j++) for (int i = 0; i < T->nx - 1; i++) if (T->hole[(size_t)j * (T->nx - 1) + i]) { T->gsc[(size_t)j * T->nx + i] = T->gsc[(size_t)j * T->nx + i + 1] = T->gsc[(size_t)(j + 1) * T->nx + i] = T->gsc[(size_t)(j + 1) * T->nx + i + 1] = 0; }
        T->gver++;
        for (int s = 0; s < nTSC; s++) { TerScat *S = TSC[s]; if (S->ter != T->id) continue; int w = 0;
            for (int i = 0; i < S->n; i++) { Obj *o = obj_get(S->ids[i]); if (o && o->m3 && terHoleAt(T, o->pos[0], o->m3->z)) scatDelObj(S->ids[i]); else S->ids[w++] = S->ids[i]; }
            S->n = w; }
    }
    redraw();
}
typedef struct { double c[3], r; } CBall;
static double sdBall(const void *u, const double *p) { const CBall *B = u; double d[3] = {p[0] - B->c[0], p[1] - B->c[1], p[2] - B->c[2]}; return B->r - sqrt(dot3g(d, d)); }
void gfx_cave_brush(const double *p, double r, int fill) {   /* (0.10.1) Emulator 붓 — 그 자리 (지형 안) 의 동굴에 공 모양으로 파기 · 메우기 */
    Cave *C = NULL; for (int n = 0; n < nCAVES; n++) { Cave *K = CAVES[n];
        if (K->solid) { if (cave_base(K, p[0], p[1], p[2]) > -r) { C = K; break; } continue; }   /* 바위 덩어리: 상자 둘레 안 */
        if (!K->T || !K->T->o || K->T->o->dead) continue; Terra *T = K->T;
        if (p[0] >= T->lo[0] && p[0] <= T->lo[0] + T->ext[0] && p[2] >= T->lo[2] && p[2] <= T->lo[2] + T->ext[2]) { C = K; break; } }
    if (!C) return; CBall B = {{p[0], p[1], p[2]}, r}; double lo[3] = {p[0] - r, p[1] - r, p[2] - r}, hi[3] = {p[0] + r, p[1] + r, p[2] + r};
    cave_apply(C, lo, hi, sdBall, &B, fill, 0.35, r, 0); caveSync(C, NULL, 0);
}
void gfx_cave_terchanged(Terra *T, Node *c) { for (int n = 0; n < nCAVES; n++) if (CAVES[n]->T == T && CAVES[n]->nch) caveSync(CAVES[n], c, 1); }   /* 지형 높이가 바뀌면 동굴 메쉬 다시 */
/* 모양들 (안 = 양수) */
typedef struct { double *p; int n; double r; } CTun;
static double sdTun(const void *u, const double *p) {
    const CTun *t = u; double best = -1e9;
    for (int s = 0; s + 1 < (t->n > 1 ? t->n : 2); s++) {
        const double *a = t->p + 3 * s, *b = t->n > 1 ? t->p + 3 * (s + 1) : a; double ab[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, ap[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]}, L = dot3g(ab, ab);
        double k = L > 1e-12 ? fmax(0, fmin(1, dot3g(ap, ab) / L)) : 0, q[3] = {a[0] + ab[0] * k, a[1] + ab[1] * k, a[2] + ab[2] * k}, d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]};
        double s1 = fmin(t->r - sqrt(dot3g(d, d)), p[1] - (q[1] - 0.7 * t->r));   /* 바닥은 평평하게 (반지름의 0.7 아래) */
        if (s1 > best) best = s1;
    }
    return best;
}
typedef struct { double c[3], r[3]; } CRoom;
static double sdRoom(const void *u, const double *p) {
    const CRoom *R = u; double q[3]; for (int a = 0; a < 3; a++) q[a] = (p[a] - R->c[a]) / R->r[a];
    double s = (1 - sqrt(dot3g(q, q))) * fmin(R->r[0], fmin(R->r[1], R->r[2])); return fmin(s, p[1] - (R->c[1] - 0.75 * R->r[1]));
}
typedef struct { int kind; double c[3], h[3], cy, sy; } CPiece;   /* kind: 0 room 1 hall 2 tunnel 3 shaft 4 ramp 5 dome 6 pillar 7 box */
static double sdPiece(const void *u, const double *p) {
    const CPiece *P = u; double dx = p[0] - P->c[0], dz = p[2] - P->c[2], x = dx * P->cy - dz * P->sy, z = dx * P->sy + dz * P->cy, y = p[1] - P->c[1];
    double hw = P->h[0], hh = P->h[1], hd = P->h[2], mn = fmin(hw, fmin(hh, hd));
    switch (P->kind) {
    case 0: { double q[3] = {x / hw, y / hh, z / hd}; return fmin((1 - sqrt(dot3g(q, q))) * mn, y + 0.75 * hh); }
    case 1: { double L = pow(pow(fabs(x / hw), 4) + pow(fabs(y / hh), 4) + pow(fabs(z / hd), 4), 0.25); return fmin((1 - L) * mn, y + 0.8 * hh); }
    case 2: { double m = fmin(hw, hh), zz = fmax(fabs(z) - (hd - m), 0), q[3] = {x / hw, y / hh, zz / m}; return fmin((1 - sqrt(dot3g(q, q))) * m, y + 0.7 * hh); }
    case 3: case 6: { double q = sqrt((x / hw) * (x / hw) + (z / hd) * (z / hd)); return fmin((1 - q) * fmin(hw, hd), hh - fabs(y)); }
    case 4: { double cl = hw; return fmin(fmin(hw - fabs(x), hd - fabs(z)), cl - fabs(y - z * hh / hd)); }
    case 5: { double q[3] = {x / hw, y / hh, z / hd}; return fmin((1 - sqrt(dot3g(q, q))) * mn, y); }
    default: return fmin(hw - fabs(x), fmin(hh - fabs(y), hd - fabs(z)));
    }
}
typedef struct { const double (*t)[9]; int nt; float (*bb)[6]; double band; } CMesh;
static double triDist(const double *p, const double *t) {   /* 점 – 삼각형 거리 (Ericson) */
    const double *a = t, *b = t + 3, *c = t + 6; double ab[3], ac[3], ap[3], q[3];
    for (int k = 0; k < 3; k++) { ab[k] = b[k] - a[k]; ac[k] = c[k] - a[k]; ap[k] = p[k] - a[k]; }
    double d1 = dot3g(ab, ap), d2 = dot3g(ac, ap);
    if (d1 <= 0 && d2 <= 0) memcpy(q, a, sizeof q);
    else { double bp[3] = {p[0] - b[0], p[1] - b[1], p[2] - b[2]}, d3 = dot3g(ab, bp), d4 = dot3g(ac, bp);
        if (d3 >= 0 && d4 <= d3) memcpy(q, b, sizeof q);
        else { double vc = d1 * d4 - d3 * d2;
            if (vc <= 0 && d1 >= 0 && d3 <= 0) { double v = d1 / (d1 - d3); for (int k = 0; k < 3; k++) q[k] = a[k] + v * ab[k]; }
            else { double cp[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]}, d5 = dot3g(ab, cp), d6 = dot3g(ac, cp);
                if (d6 >= 0 && d5 <= d6) memcpy(q, c, sizeof q);
                else { double vb = d5 * d2 - d1 * d6;
                    if (vb <= 0 && d2 >= 0 && d6 <= 0) { double w = d2 / (d2 - d6); for (int k = 0; k < 3; k++) q[k] = a[k] + w * ac[k]; }
                    else { double va = d3 * d6 - d5 * d4;
                        if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { double w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); for (int k = 0; k < 3; k++) q[k] = b[k] + w * (c[k] - b[k]); }
                        else { double den = 1 / (va + vb + vc), v = vb * den, w = vc * den; for (int k = 0; k < 3; k++) q[k] = a[k] + ab[k] * v + ac[k] * w; } } } } } }
    double d[3] = {p[0] - q[0], p[1] - q[1], p[2] - q[2]}; return sqrt(dot3g(d, d));
}
static double sdMesh(const void *u, const double *p) {
    const CMesh *M = u; int cross = 0; double dmin = M->band;
    for (int k = 0; k < M->nt; k++) { const float *b = M->bb[k]; const double *t = M->t[k];
        if (p[0] >= b[0] && p[0] <= b[3] && p[2] >= b[2] && p[2] <= b[5] && p[1] < b[4]) {   /* 위로 쏜 선이 삼각형을 지나는지 (xz 안 · 높이 위) */
            double x0 = t[0], z0 = t[2], x1 = t[3], z1 = t[5], x2 = t[6], z2 = t[8], den = (z1 - z2) * (x0 - x2) + (x2 - x1) * (z0 - z2);
            if (fabs(den) > 1e-15) { double l0 = ((z1 - z2) * (p[0] - x2) + (x2 - x1) * (p[2] - z2)) / den, l1 = ((z2 - z0) * (p[0] - x2) + (x0 - x2) * (p[2] - z2)) / den, l2 = 1 - l0 - l1;
                if (l0 >= 0 && l1 >= 0 && l2 > 0 && l0 * t[1] + l1 * t[4] + l2 * t[7] > p[1]) cross++; } }
        if (p[0] < b[0] - dmin || p[0] > b[3] + dmin || p[1] < b[1] - dmin || p[1] > b[4] + dmin || p[2] < b[2] - dmin || p[2] > b[5] + dmin) continue;
        double d = triDist(p, t); if (d < dmin) dmin = d;
    }
    return cross & 1 ? dmin : -dmin;
}
typedef struct { double b[3], L, r; int dir; } CCone;   /* 종유석 (dir −1: 밑동 b 에서 아래로 L) · 석순 (dir +1: 위로) */
static double sdCone(const void *u, const double *p) {
    const CCone *K = u; double t = (p[1] - K->b[1]) * K->dir, dx = p[0] - K->b[0], dz = p[2] - K->b[2], d = sqrt(dx * dx + dz * dz);
    double f = 1 - t / K->L; if (f < 0) f = 0; if (f > 1) f = 1; double r = K->r * pow(f, 0.75);   /* 밑동은 굵고 끝은 뾰족 */
    return fmin(r - d, fmin(K->L - t, t + 2 * K->r));   /* 밑동 쪽은 바위 속으로 2 반지름 */
}
typedef struct { char *path; unsigned char *b; size_t n; } CaveMem;   /* saveCave 로 쓴 파일 (같은 실행에서 loadCave 가 바로 읽게) */
static CaveMem *CMEM; static int nCMEM;
static void caveMemPut(const char *path, unsigned char *b, size_t n) {
    for (int i = 0; i < nCMEM; i++) if (!strcmp(CMEM[i].path, path)) { free(CMEM[i].b); CMEM[i].b = b; CMEM[i].n = n; return; }
    CMEM = jb_realloc(CMEM, sizeof(CaveMem) * (nCMEM + 1)); CMEM[nCMEM].path = jb_strdup(path); CMEM[nCMEM].b = b; CMEM[nCMEM].n = n; nCMEM++;
}
static const unsigned char *caveMemGet(const char *raw, const char *from, size_t *n) {
    char *p = path_resolve(raw, from); if (!p) return NULL;
    for (int i = 0; i < nCMEM; i++) if (!strcmp(CMEM[i].path, p)) { free(p); *n = CMEM[i].n; return CMEM[i].b; }
    free(p); return NULL;
}
static double caveRnd(unsigned *st);
static Cave *caveArg(Node *c, Env *env) {
    char *id = strArg(c->args.v[0], env); const char *in = jb_in(id); free(id); Cave *C = cave_of(in);
    if (!C || (C->T ? !C->T->o || C->T->o->dead : !C->solid)) RT(c->args.v[0], "동굴 '%s' 이(가) 없습니다 (tra.addCave(\"지형\", \"%s\", 칸 크기) · tra.addRockCave 로 먼저 만드십시오)", in, in);
    return C;
}
static void caveBig(Node *c, Cave *C, const double *lo, const double *hi) {
    double v = 1; for (int a = 0; a < 3; a++) v *= (hi[a] - lo[a]) / C->cs + 10;
    if (v > 2.5e7) RT(c, "동굴 모양이 너무 큽니다 (칸 %.0f 개 · 한 번에 2500 만 칸까지 · 칸 크기를 키우거나 나누어 파십시오)", v);
}
static double caveRnd(unsigned *st) { *st = *st * 1664525u + 1013904223u; return (*st >> 8) / 16777216.0; }   /* caveSystem 씨앗 난수 */
static int caveCall(Node *c, Env *env, const char *n) {
    if (IS("addRockCave")) {   /* tra.addRockCave("동굴", [가운데], [w, h, d], 칸 크기) — 지형 없이 순수한 바위 덩어리 (상자 안 = 바위 · 파낸 곳만 보임) */
        char *ci = strArg(c->args.v[0], env); const char *in = jb_in(ci); free(ci);
        if (!*in || strchr(in, '<') || strchr(in, '>') || strchr(in, ' ')) RT(c->args.v[0], "동굴 id 는 빈칸 · < > 없이 씁니다");
        double bc[3], sz[3]; mat13(c->args.v[1], env, bc); mat13(c->args.v[2], env, sz);
        for (int a = 0; a < 3; a++) if (!(sz[a] > 0)) RT(c->args.v[2], "크기 [w, h, d] 는 0 보다 큽니다");
        double cs = numArg(c->args.v[3], env); if (!(cs >= 0.1 && cs <= 8)) RT(c->args.v[3], "칸 크기는 0.1 ~ 8 (세계 단위) 입니다 (받은 값: %g)", cs);
        Cave *old = cave_of(in); Terra *oT = old ? old->T : NULL; if (old) { for (int m = 0; m < old->nch; m++) if (obj_get(caveOid(old, old->ch[m]))) scatDelObj(caveOid(old, old->ch[m])); }
        Cave *C = cave_new(in, NULL, cs); C->solid = 1; for (int a = 0; a < 3; a++) { C->bc[a] = bc[a]; C->bh[a] = sz[a] / 2; }
        for (int p = 0; p < 3; p++) { double m = fmax(1, round(C->tile[p] / cs)); C->tile[p] = m * cs; }
        if (oT) cave_holes(oT); redraw(); return S_OK;
    }
    if (IS("addCave")) {   /* tra.addCave("지형", "동굴", 칸 크기) — 같은 id 로 다시 부르면 비움 */
        char *ti = strArg(c->args.v[0], env); int rock = !*ti; Terra *T = rock ? NULL : terOf(jb_in(ti)); free(ti);   /* 지형 "" = 바위 월드 (지형 없이 어디나 바위 · 안을 파냄) */
        if (!T && !rock) RT(c->args.v[0], "지형이 없습니다 (tra.setTerrain · setTerrainNoise · setTerrainFlat 로 먼저 만드십시오 · 지형 없이 바위 월드는 \"\")");
        char *ci = strArg(c->args.v[1], env); const char *in = jb_in(ci); free(ci);
        if (!*in || strchr(in, '<') || strchr(in, '>') || strchr(in, ' ')) RT(c->args.v[1], "동굴 id 는 빈칸 · < > 없이 씁니다");
        double cs = numArg(c->args.v[2], env); if (!(cs >= 0.1 && cs <= 8)) RT(c->args.v[2], "칸 크기는 0.1 ~ 8 (세계 단위) 입니다 (받은 값: %g)", cs);
        Cave *old = cave_of(in); if (old) { for (int m = 0; m < old->nch; m++) if (obj_get(caveOid(old, old->ch[m]))) scatDelObj(caveOid(old, old->ch[m])); }
        Cave *C = cave_new(in, T, cs); if (rock) C->solid = 2; for (int p = 0; p < 3; p++) { double m = fmax(1, round(C->tile[p] / cs)); C->tile[p] = m * cs; }
        if (old && old->T) cave_holes(old->T); if (T) cave_holes(T); redraw(); return S_OK;
    }
    Cave *C = caveArg(c, env);
    if (IS("caveTunnel")) {   /* ("동굴", [[x, y, z], …], 반지름, 거칠기) */
        int np; double *pts = rowsArg(c->args.v[1], env, 3, &np, "굴 길 점은 [[x, y, z], …]"); double r = numArg(c->args.v[2], env), ro = numArg(c->args.v[3], env);
        if (np < 1) { free(pts); RT(c->args.v[1], "굴 길에 점이 하나 이상 필요합니다"); }
        if (!(r > 0)) { free(pts); RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r); }
        if (!(ro >= 0 && ro <= 1)) { free(pts); RT(c->args.v[3], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", ro); }
        double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300}; for (int i = 0; i < np; i++) for (int a = 0; a < 3; a++) { lo[a] = fmin(lo[a], pts[3 * i + a] - r); hi[a] = fmax(hi[a], pts[3 * i + a] + r); }
        caveBig(c, C, lo, hi); CTun t = {pts, np, r}; cave_apply(C, lo, hi, sdTun, &t, 0, ro, r, 0); free(pts);
        caveSync(C, c, 0); return S_OK;
    }
    if (IS("caveSystem")) {   /* ("동굴", [가운데], [w, h, d], 씨앗, [큰 방 수, 갈래 수], [굴 반지름 min, max]) — 거대 동굴: 큰 방들을 구불구불한 굴로 잇고 (최소 신장 나무 + 고리 몇 개) 막다른 갈래 · 큰 방에는 돌기둥 */
        double cc[3], sz[3], nr[2], rr[2]; mat13(c->args.v[1], env, cc); mat13(c->args.v[2], env, sz); int seed = (int)numArg(c->args.v[3], env); mat12(c->args.v[4], env, nr); mat12(c->args.v[5], env, rr);
        for (int a = 0; a < 3; a++) if (!(sz[a] > 0)) RT(c->args.v[2], "크기 [w, h, d] 는 0 보다 큽니다");
        int NRm = (int)nr[0], NB = (int)nr[1]; if (NRm < 1 || NRm > 64) RT(c->args.v[4], "큰 방 수는 1 ~ 64 입니다 (받은 값: %d)", NRm); if (NB < 0 || NB > 128) RT(c->args.v[4], "갈래 수는 0 ~ 128 입니다 (받은 값: %d)", NB);
        if (!(rr[0] > 0 && rr[1] >= rr[0])) RT(c->args.v[5], "굴 반지름 [min, max] 는 0 < min ≤ max 입니다");
        if (rr[1] < C->cs * 1.5) RT(c->args.v[5], "굴 반지름이 칸 (%g) 에 비해 너무 작습니다 (칸의 1.5 배 이상)", C->cs);
        unsigned st = (unsigned)seed * 2654435761u + 12345u;
        #define RND() caveRnd(&st)
        double RC[64][3], RR[64][3];
        for (int i = 0; i < NRm; i++) { double big = rr[1] * (2.5 + 3.5 * RND());   /* 큰 방 반지름 = 굴의 2.5 ~ 6 배 */
            RR[i][0] = big * (0.8 + 0.6 * RND()); RR[i][2] = big * (0.8 + 0.6 * RND()); RR[i][1] = fmin(big * (0.45 + 0.35 * RND()), sz[1] * 0.45);
            for (int a = 0; a < 3; a++) { double m = fmin(RR[i][a], sz[a] * 0.45); RC[i][a] = cc[a] - sz[a] / 2 + m + (sz[a] - 2 * m) * RND(); }
            if (!i) memcpy(RC[0], cc, 24); }   /* 첫 큰 방 = 가운데 (입구 · 시작 자리를 놓기 쉽게) */
        if (getenv("JDH_CAVEDBG")) for (int i = 0; i < NRm; i++) fprintf(stderr, "[cave] room %d %.1f %.1f %.1f r %.1f %.1f %.1f\n", i, RC[i][0], RC[i][1], RC[i][2], RR[i][0], RR[i][1], RR[i][2]);
        double *seg = NULL; int nseg = 0, cseg = 0;   /* 굴 마디 (a xyz · b xyz · r) */
        #define SEG(A_, B_, R_) do { if (nseg == cseg) { cseg = cseg ? cseg * 2 : 256; seg = jb_realloc(seg, sizeof(double) * 7 * cseg); } double *q_ = seg + 7 * nseg++; memcpy(q_, A_, 24); memcpy(q_ + 3, B_, 24); q_[6] = R_; } while (0)
        /* 구불구불한 굴: 곧은 선에 옆으로 두 번 휜 사인 + 마디마다 조금씩 흔들림 · 반지름도 조금씩 바뀜 */
        #define WORM(A_, B_) do { double d_[3] = {B_[0] - A_[0], B_[1] - A_[1], B_[2] - A_[2]}, L_ = sqrt(dot3g(d_, d_)); double r_ = rr[0] + (rr[1] - rr[0]) * RND(); int n_ = (int)fmax(2, L_ / (1.6 * r_)); \
            double s1_[3] = {-d_[2], 0, d_[0]}, l1_ = sqrt(dot3g(s1_, s1_)); if (l1_ < 1e-9) { s1_[0] = 1; l1_ = 1; } for (int a_ = 0; a_ < 3; a_++) s1_[a_] /= l1_; \
            double am1_ = L_ * (0.08 + 0.12 * RND()) * (RND() < 0.5 ? -1 : 1), am2_ = fmin(L_ * 0.06, sz[1] * 0.1) * (RND() < 0.5 ? -1 : 1), ph_ = RND() * 3.14159; double prev_[3]; memcpy(prev_, A_, 24); \
            for (int k_ = 1; k_ <= n_; k_++) { double t_ = (double)k_ / n_, w_ = sin(3.14159 * t_), p_[3]; \
                for (int a_ = 0; a_ < 3; a_++) p_[a_] = A_[a_] + d_[a_] * t_ + s1_[a_] * am1_ * w_ * sin(3.14159 * t_ * 1.5 + ph_) + (k_ < n_ ? (RND() - 0.5) * r_ * 0.6 : 0); \
                if (k_ < n_) p_[1] += am2_ * w_; double rk_ = r_ * (0.8 + 0.4 * RND()); SEG(prev_, p_, rk_); memcpy(prev_, p_, 24); } } while (0)
        int in[64] = {0}; in[0] = 1;   /* 최소 신장 나무 (Prim) */
        for (int e = 1; e < NRm; e++) { int ba = -1, bb = -1; double bd = 1e300;
            for (int a = 0; a < NRm; a++) if (in[a]) for (int b = 0; b < NRm; b++) if (!in[b]) { double d[3] = {RC[a][0] - RC[b][0], RC[a][1] - RC[b][1], RC[a][2] - RC[b][2]}, dd = dot3g(d, d); if (dd < bd) { bd = dd; ba = a; bb = b; } }
            in[bb] = 1; WORM(RC[ba], RC[bb]); }
        for (int e = 0; e < NRm / 4; e++) { int a = (int)(RND() * NRm) % NRm, b = (int)(RND() * NRm) % NRm; if (a != b) WORM(RC[a], RC[b]); }   /* 고리 */
        for (int e = 0; e < NB; e++) { int a = (int)(RND() * NRm) % NRm; double th = RND() * 6.28318, L = rr[1] * (6 + 10 * RND()), B[3] = {RC[a][0] + cos(th) * (RR[a][0] + L), RC[a][1] + (RND() - 0.5) * sz[1] * 0.3, RC[a][2] + sin(th) * (RR[a][2] + L)};   /* 막다른 갈래 */
            for (int q = 0; q < 3; q++) B[q] = fmax(cc[q] - sz[q] / 2 + rr[1], fmin(cc[q] + sz[q] / 2 - rr[1], B[q])); WORM(RC[a], B); }
        for (int i = 0; i < nseg; i++) { double *q = seg + 7 * i, pts[6]; memcpy(pts, q, 48); double r = q[6], lo[3], hi[3];
            for (int a = 0; a < 3; a++) { lo[a] = fmin(pts[a], pts[3 + a]) - r; hi[a] = fmax(pts[a], pts[3 + a]) + r; }
            CTun t = {pts, 2, r}; cave_apply(C, lo, hi, sdTun, &t, 0, 0.4, r, r * 0.5); }
        for (int i = 0; i < NRm; i++) { CRoom R; memcpy(R.c, RC[i], 24); memcpy(R.r, RR[i], 24); double lo[3], hi[3]; cave_room_add(C, R.c, R.r); for (int a = 0; a < 3; a++) { lo[a] = R.c[a] - R.r[a]; hi[a] = R.c[a] + R.r[a]; }
            caveBig(c, C, lo, hi); cave_apply(C, lo, hi, sdRoom, &R, 0, 0.5, fmin(R.r[0], fmin(R.r[1], R.r[2])), rr[0]);
            int np = R.r[0] > 3 * rr[1] ? 1 + (int)(RND() * 3) : 0;   /* 넓은 방: 돌기둥 (종유석과 석순이 이어진 것) */
            for (int k = 0; k < np; k++) { double th = RND() * 6.28318, f = 0.3 + 0.4 * RND(), pr = rr[0] * (0.5 + 0.6 * RND());
                CPiece P = {6, {R.c[0] + cos(th) * R.r[0] * f, R.c[1], R.c[2] + sin(th) * R.r[2] * f}, {pr, R.r[1] * 1.2, pr}, 1, 0};
                double plo[3] = {P.c[0] - pr, P.c[1] - P.h[1], P.c[2] - pr}, phi[3] = {P.c[0] + pr, P.c[1] + P.h[1], P.c[2] + pr}; cave_apply(C, plo, phi, sdPiece, &P, 1, 0.3, pr, pr); } }
        #undef WORM
        #undef SEG
        #undef RND
        free(seg); caveSync(C, c, 0); return S_OK;
    }
    if (IS("caveRoom")) {   /* ("동굴", [x, y, z], [rx, ry, rz], 거칠기) — 바닥은 평평 */
        CRoom R; mat13(c->args.v[1], env, R.c); mat13(c->args.v[2], env, R.r); double ro = numArg(c->args.v[3], env);
        for (int a = 0; a < 3; a++) if (!(R.r[a] > 0)) RT(c->args.v[2], "반지름 [rx, ry, rz] 는 0 보다 큽니다");
        if (!(ro >= 0 && ro <= 1)) RT(c->args.v[3], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", ro);
        double lo[3], hi[3]; for (int a = 0; a < 3; a++) { lo[a] = R.c[a] - R.r[a]; hi[a] = R.c[a] + R.r[a]; }
        caveBig(c, C, lo, hi); cave_apply(C, lo, hi, sdRoom, &R, 0, ro, fmin(R.r[0], fmin(R.r[1], R.r[2])), 0); cave_room_add(C, R.c, R.r); caveSync(C, c, 0); return S_OK;
    }
    if (IS("cavePiece")) {   /* ("동굴", "종류", [x, y, z], [w, h, d], 돌림 y) — 미리 만든 조각 */
        static const char *K[] = {"room", "hall", "tunnel", "shaft", "ramp", "dome", "pillar", "box"};
        char *k = strArg(c->args.v[1], env); int kind = -1; for (int i = 0; i < 8; i++) if (!strcmp(k, K[i])) kind = i;
        if (kind < 0) { char m[80]; snprintf(m, sizeof m, "%s", k); free(k); RT(c->args.v[1], "조각 종류는 \"room\" · \"hall\" · \"tunnel\" · \"shaft\" · \"ramp\" · \"dome\" · \"pillar\" · \"box\" 중 하나입니다 (받은 값: \"%s\")", m); }
        free(k); CPiece P; P.kind = kind; double sz[3]; mat13(c->args.v[2], env, P.c); mat13(c->args.v[3], env, sz); double ry = numArg(c->args.v[4], env) * M_PI / 180;
        for (int a = 0; a < 3; a++) { if (!(sz[a] > 0)) RT(c->args.v[3], "크기 [w, h, d] 는 0 보다 큽니다"); P.h[a] = sz[a] / 2; }
        P.cy = cos(ry); P.sy = sin(ry);
        double R = hypot(P.h[0], P.h[2]) + (kind == 4 ? P.h[0] : 0), H = P.h[1] + (kind == 4 ? P.h[0] : 0), lo[3] = {P.c[0] - R, P.c[1] - H, P.c[2] - R}, hi[3] = {P.c[0] + R, P.c[1] + H, P.c[2] + R};
        caveBig(c, C, lo, hi); cave_apply(C, lo, hi, sdPiece, &P, kind == 6, 0, 0, 0); if (kind == 0 || kind == 1 || kind == 5) cave_room_add(C, P.c, P.h); caveSync(C, c, 0); return S_OK;
    }
    if (IS("caveCarve")) {   /* ("동굴", "오브젝트", "cut | fill", 부드러움 0 ~ 1) — obJector 오브젝트 모양으로 파기 / 메우기 (오브젝트는 그대로) */
        char *oid = strArg(c->args.v[1], env), *ty = strArg(c->args.v[2], env); const char *ID = jb_in(oid); free(oid); int fill = !strcmp(ty, "fill"), cut = !strcmp(ty, "cut"); free(ty);
        if (!fill && !cut) RT(c->args.v[2], "종류는 \"cut\" (파기) · \"fill\" (메우기) 입니다");
        double sf = numArg(c->args.v[3], env); if (!(sf >= 0 && sf <= 1)) RT(c->args.v[3], "부드러움은 0 ~ 1 입니다 (받은 값: %g)", sf);
        Obj *o = obj_get(ID); if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->model) RT(c->args.v[1], "'%s' 은(는) obJector 3D 오브젝트가 아닙니다", ID);
        M3 *m = o->m3; JPoly *P = jp_new_mesh(m->model); if (!P || P->nt <= 0) { jp_free(P); RT(c->args.v[1], "'%s' 에 삼각형이 없습니다", ID); }
        double pos[3] = {o->pos[0], o->pos[1], m->z}, sc[3] = {o->scale[0], o->scale[1], m->sz}; jp_update(P, pos, m->rot, sc);
        CMesh M = {(const double (*)[9])P->t, P->nt, jb_alloc(sizeof(float) * 6 * P->nt), 4 * C->cs + sf * 3 * C->cs};
        double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300};
        for (int k = 0; k < P->nt; k++) { for (int a = 0; a < 3; a++) { M.bb[k][a] = 1e30f; M.bb[k][a + 3] = -1e30f; }
            for (int e = 0; e < 3; e++) for (int a = 0; a < 3; a++) { double v = P->t[k][3 * e + a]; M.bb[k][a] = (float)fmin(M.bb[k][a], v); M.bb[k][a + 3] = (float)fmax(M.bb[k][a + 3], v); lo[a] = fmin(lo[a], v); hi[a] = fmax(hi[a], v); } }
        double v = (double)P->nt; for (int a = 0; a < 3; a++) v *= (hi[a] - lo[a]) / C->cs + 10;
        if (v > 4e9) { free(M.bb); jp_free(P); RT(c->args.v[1], "오브젝트가 너무 크거나 삼각형이 너무 많습니다 (칸 수 × 삼각형 수 %.0f · 40 억까지)", v); }
        caveBig(c, C, lo, hi); cave_apply(C, lo, hi, sdMesh, &M, fill, 0, 0, sf * 3 * C->cs); free(M.bb); jp_free(P);
        caveSync(C, c, 0); return S_OK;
    }
    if (IS("setCaveTexture")) {   /* ("동굴", "wall | floor | ceiling", "그림" ("" = 색만), 반복 크기) */
        char *w = strArg(c->args.v[1], env), *img = strArg(c->args.v[2], env); int p = !strcmp(w, "wall") ? 0 : !strcmp(w, "floor") ? 1 : !strcmp(w, "ceiling") ? 2 : -1; free(w);
        if (p < 0) { free(img); RT(c->args.v[1], "자리는 \"wall\" (벽) · \"floor\" (바닥) · \"ceiling\" (천장) 중 하나입니다"); }
        double tl = numArg(c->args.v[3], env); if (!(tl > 0)) { free(img); RT(c->args.v[3], "반복 크기는 0 보다 큽니다 (그림 한 장이 덮는 세계 단위 · 받은 값: %g)", tl); }
        if (*img && !proj_bytes(img, &(size_t){0})) { char m[300]; snprintf(m, sizeof m, "%s", img); free(img); RT(c->args.v[2], "그림 '%s' 을(를) 찾을 수 없습니다", m); }
        C->tex[p] = jb_in(img); free(img); C->tile[p] = fmax(1, round(tl / C->cs)) * C->cs;   /* 칸 크기의 배수 (삼각형이 그림 경계에 걸치지 않게) */
        caveSync(C, c, 1); return S_OK;
    }
    if (IS("loadCave")) {   /* ("동굴", "terrain/동굴.cave") — Emulator 「지형 저장」 · tra.saveCave 가 만든 파일 · 파일에 든 조각은 파일 값으로 */
        char *path = strArg(c->args.v[1], env); size_t len; const unsigned char *b = caveMemGet(path, c->file, &len); if (!b) b = proj_bytes(path, &len);
        if (!b) { char m[300]; snprintf(m, sizeof m, "%s", path); free(path); RT(c->args.v[1], "동굴 파일 '%s' 을(를) 찾을 수 없습니다", m); }
        free(path); if (!cave_load(C, b, len)) RT(c->args.v[1], "동굴 파일을 읽을 수 없습니다 (.cave)");
        caveSync(C, c, 1); return S_OK;
    }
    if (IS("saveCave")) {   /* ("동굴", "파일.cave", [lo x, y, z], [hi x, y, z]) — 상자와 겹치는 조각만 파일로 (나눠 저장) · 같은 실행에서 loadCave 로 다시 읽을 수 있음 */
        char *raw = strArg(c->args.v[1], env); double lo[3], hi[3]; mat13(c->args.v[2], env, lo); mat13(c->args.v[3], env, hi);
        for (int a = 0; a < 3; a++) if (lo[a] > hi[a]) { double t = lo[a]; lo[a] = hi[a]; hi[a] = t; }
        size_t len; unsigned char *b = cave_pack(C, lo, hi, &len); char *path = NULL;
        if (!jb_write_proj(raw, c->file, b, len, &path)) { free(b); char m[300]; snprintf(m, sizeof m, "%s", raw); free(raw); RT(c->args.v[1], "쓸 수 없는 경로입니다 (받은 값: \"%s\")", m); }
        caveMemPut(path, b, len); free(path); free(raw); return S_OK;
    }
    if (IS("dropCave")) {   /* ("동굴", [lo], [hi]) — 상자와 겹치는 조각을 비움 (손대지 않은 바위로 · 먼 구역 내려놓기 → 나중에 loadCave) */
        double lo[3], hi[3]; mat13(c->args.v[1], env, lo); mat13(c->args.v[2], env, hi);
        for (int a = 0; a < 3; a++) if (lo[a] > hi[a]) { double t = lo[a]; lo[a] = hi[a]; hi[a] = t; }
        for (int m = 0; m < C->nch; m++) { const char *id = caveOid(C, C->ch[m]); if (obj_get(id)) scatDelObj(id); }
        cave_drop(C, lo, hi); caveSync(C, c, 1); return S_OK;
    }
    if (IS("caveSpikes")) {   /* ("동굴", 씨앗, 개수, [길이 min, max]) — 종유석 (천장) · 석순 (바닥) · 서로 닿으면 돌기둥 · 같은 씨앗 = 같은 자리 */
        int seed = (int)numArg(c->args.v[1], env), cnt = (int)numArg(c->args.v[2], env); double Lr[2]; mat12(c->args.v[3], env, Lr);
        if (cnt < 0 || cnt > 5000) RT(c->args.v[2], "개수는 0 ~ 5000 입니다 (받은 값: %d)", cnt);
        if (!(Lr[0] > 0 && Lr[1] >= Lr[0])) RT(c->args.v[3], "길이 [min, max] 는 0 < min ≤ max 입니다");
        if (!C->nch || !cnt) return S_OK;
        unsigned st = (unsigned)seed * 2246822519u + 3266489917u; double cs = C->cs; int made = 0, tries = 0;
        double (*put)[4] = jb_alloc(sizeof(double) * 4 * (cnt * 2 + 2)); int nput = 0;
        while (made < cnt && tries < cnt * 60 + 200) { tries++;
            CaveCh *h = C->ch[(int)(caveRnd(&st) * C->nch) % C->nch];
            double p[3] = {(h->ci * 16 + caveRnd(&st) * 16) * cs, (h->cj * 16 + caveRnd(&st) * 16) * cs, (h->ck * 16 + caveRnd(&st) * 16) * cs};
            if (cave_val(C, p[0], p[1], p[2]) <= 0 || cave_den(C, cave_base(C, p[0], p[1], p[2]), cave_val(C, p[0], p[1], p[2])) > -0.5 * cs) continue;   /* 파낸 공기 안에서만 */
            double up = -1e30, dn = -1e30, lim = Lr[1] * 4 + 8 * cs; int gu = 0, gd = 0;
            for (double t = cs * 0.5; t < lim; t += cs * 0.5) { double y = p[1] + t; if (cave_den(C, cave_base(C, p[0], y, p[2]), cave_val(C, p[0], y, p[2])) > 0) { up = y; gu = 1; break; } if (cave_base(C, p[0], y, p[2]) < 0) break; }
            for (double t = cs * 0.5; t < lim; t += cs * 0.5) { double y = p[1] - t; if (cave_den(C, cave_base(C, p[0], y, p[2]), cave_val(C, p[0], y, p[2])) > 0) { dn = y; gd = 1; break; } }
            if (!gu || !gd || up - dn < Lr[0] * 1.3) continue;
            double gap = up - dn, L = Lr[0] + (Lr[1] - Lr[0]) * caveRnd(&st); L = fmin(L, gap * 0.55);
            double rb = fmax(0.9 * cs, L * (0.13 + 0.09 * caveRnd(&st))); int near = 0;
            for (int q = 0; q < nput && !near; q++) { double dx = put[q][0] - p[0], dz = put[q][2] - p[2]; if (dx * dx + dz * dz < pow((put[q][3] + rb) * 1.6, 2) && fabs(put[q][1] - up) < gap) near = 1; }
            if (near) continue;
            int both = caveRnd(&st) < 0.6; double L2 = both ? L * (0.45 + 0.45 * caveRnd(&st)) : 0;
            if (both && L + L2 > gap - cs) { L = gap * 0.6; L2 = gap * 0.6; }   /* 닿음 = 돌기둥 */
            CCone K = {{p[0], up, p[2]}, L, rb, -1}; double lo[3] = {p[0] - rb, up - L, p[2] - rb}, hi[3] = {p[0] + rb, up + rb * 2, p[2] + rb};
            cave_apply(C, lo, hi, sdCone, &K, 1, 0.25, rb, 0);
            if (both) { CCone G = {{p[0], dn, p[2]}, L2, rb * 1.25, 1}; double l2[3] = {p[0] - rb * 1.25, dn - rb * 2, p[2] - rb * 1.25}, h2[3] = {p[0] + rb * 1.25, dn + L2, p[2] + rb * 1.25}; cave_apply(C, l2, h2, sdCone, &G, 1, 0.25, rb, 0); }
            put[nput][0] = p[0]; put[nput][1] = up; put[nput][2] = p[2]; put[nput][3] = rb; nput++; made++;
        }
        free(put); if (getenv("JDH_CAVEDBG")) fprintf(stderr, "[cave] spikes %d / %d tries\n", made, tries);
        caveSync(C, c, 0); return S_OK;
    }
    RT(c, "Terra 에 '%s' 명령어가 없습니다", c->name); return S_OK;
}
Value ter_query(Node *e, Env *env) {   /* tra.heightAt("id", [x, z]) = 세계 y · slopeAt = 경사 (도) — 지형 밖은 가장자리에 맞춤 */
    if (!strncmp(e->name, "cave.", 5)) {   /* (0.10.1) tra.cave.id.rooms · roomSizes · roomCount — 큰 방 (caveRoom · cavePiece room/hall/dome · caveSystem) */
        char *id = strArg(e->args.v[0], env); Cave *C = cave_of(jb_in(id)); free(id);
        if (!strcmp(e->name, "cave.roomCount")) return v_num(C ? C->nrooms : 0);
        int off = !strcmp(e->name, "cave.roomSizes") ? 3 : 0; Value L = v_list(0);
        for (int i = 0; C && i < C->nrooms; i++) { Value m = v_mat(1, 3); for (int a = 0; a < 3; a++) m.u.m->d[a] = C->rooms[i][off + a]; list_push(L.u.l, m); }
        return L;
    }
    if (!strcmp(e->name, "caveAt")) {   /* (0.10.1) tra.caveAt("동굴", [x, y, z]) → 1 = 파낸 공기 안 */
        char *id = strArg(e->args.v[0], env); Cave *C = cave_of(jb_in(id)); free(id); double p[3]; mat13(e->args.v[1], env, p);
        if (!C || !C->nch) return v_num(0); double cv = cave_val(C, p[0], p[1], p[2]), D = cave_den(C, cave_base(C, p[0], p[1], p[2]), cv);
        return v_num(cv > 0 && D < 0 ? 1 : 0);
    }
    char *id = strArg(e->args.v[0], env); Terra *T = terOf(jb_in(id)); free(id);
    if (!strcmp(e->name, "scatterCount")) { char *k = strArg(e->args.v[1], env); TerScat *S = T ? scatOf(T->id, jb_in(k)) : NULL; free(k); return v_num(S ? S->n : 0); }
    double xz[2]; mat12(e->args.v[1], env, xz); if (!T) return v_num(0);
    double x = fmax(T->lo[0], fmin(T->lo[0] + T->ext[0], xz[0])), z = fmax(T->lo[2], fmin(T->lo[2] + T->ext[2], xz[1])), y = 0, nn[3] = {0, 1, 0};
    ter_at(T, x, z, &y, nn);
    if (!strcmp(e->name, "slopeAt")) return v_num(acos(fmin(1, fmax(-1, nn[1]))) * 180 / M_PI);
    return v_num(y);
}
/* ---------- SteamFunk (Use SteamFunk call sf; · 기체 · 연기 · 증기 · 불꽃 · 이름은 사용자) ----------
 *   격자 (Stam 의 stable fluids): 칸마다 밀도 d · 온도 T · 속도 u — 걸음마다 ① 내뿜기 ② 힘 (부력 · 바람 · 소용돌이 살리기) ③ 속도 옮기기 (되짚어 보간)
 *   ④ 압력으로 발산 없앰 (가우스-자이델 · 물체 칸은 막힘 · 상자 가장자리는 열림 = 기체가 빠져나감) ⑤ 밀도 · 온도 옮기기 ⑥ 사라짐 · 식음
 *   2D (DisPlayer · 화소 단위 · colliders 몸) · 3D (obJector · 세계 단위 · jook 몸) — 몸은 기체를 막고 밀며 (몸 속도) · 기체 (바람 · 폭발) 는 움직이는 몸을 밂 (sf.setPush)
 *   그림: 2D = 칸 하나가 화소 하나인 텍스쳐를 늘려 (선형) · 3D = 보는 방향에 가장 가까운 축으로 자른 반투명 층 (꼭짓점마다 투명도 · 깊이 정렬은 3D 삼각형과 함께) */
typedef struct GasX { Gas g; int n, nx, ny, nz, sxy; double ext[3], buoy, fade, swirl, push, wind[3], acc;
    float *u[3], *u0[3], *d0, *T0, *p, *dv, *cv[3], *cm, *ex, *J, *J0; int exOn; unsigned char *sol, *out, *nb, *nc; float *sv[3];
    int emit; double ep[3], ev[3], eamt, eheat; } GasX;
static GasX **GSS; static double SFK_CS2 = 8, SFK_CS3 = 0.25;
#define SFK_MAX2 (256 * 256)   /* 2D 칸 수 한도 */
#define SFK_MAX3 (48 * 48 * 48) /* 3D 칸 수 한도 */
static GasX *gasOf(const char *id) { for (int q = 0; q < nGSS; q++) if (GSS[q]->g.id == id) return GSS[q]; return NULL; }
static void gasFree(GasX *G) {
    free(G->g.d); free(G->g.T); free(G->d0); free(G->T0); free(G->p); free(G->dv); free(G->cm); free(G->ex); free(G->J); free(G->J0); free(G->sol); free(G->out); free(G->nb); free(G->nc); free(G->g.px);
    for (int a = 0; a < 3; a++) { free(G->u[a]); free(G->u0[a]); free(G->cv[a]); free(G->sv[a]); }
    if (G->g.tex) rd_gas_gone(&G->g);
    free(G);
}
static inline int gI(const GasX *G, int i, int j, int k) { return i + G->nx * j + G->sxy * k; }
/* 되짚은 자리 (칸 단위): 칸 가운데에서 속도 u0 를 따라 dt 만큼 거슬러 간 곳 — 한 걸음에 한 번 재서 속도 · 밀도 · 온도가 함께 씀 · out = 상자 밖 */
static void gTrace(GasX *G, double dt) {
    float k = (float)(dt / G->g.cs), X = G->nx - 0.5f, Y = G->ny - 0.5f, Z = G->nz - 0.5f; int D = G->g.dim;
    float *bx = G->cv[0], *by = G->cv[1], *bz = G->cv[2]; unsigned char *out = G->out;
    for (int c = 0, kz = 0; kz < G->nz; kz++) for (int j = 0; j < G->ny; j++) for (int i = 0; i < G->nx; i++, c++) {
        float x = i - k * G->u0[0][c], y = j - k * G->u0[1][c], z = D == 3 ? kz - k * G->u0[2][c] : 0;
        bx[c] = x; by[c] = y; bz[c] = z; out[c] = x < -0.5f || y < -0.5f || x > X || y > Y || (D == 3 && (z < -0.5f || z > Z));
    }
}
static inline float gS2(const GasX *G, const float *f, float x, float y) {   /* 2D 쌍선형 (상자 안으로 자름) */
    int nx = G->nx, ny = G->ny; if (x < 0) x = 0; if (y < 0) y = 0; if (x > nx - 1.001f) x = nx - 1.001f; if (y > ny - 1.001f) y = ny - 1.001f;
    int i = (int)x, j = (int)y; float fx = x - i, fy = y - j; const float *r = f + nx * j;
    return (r[i] * (1 - fx) + r[i + 1] * fx) * (1 - fy) + (r[i + nx] * (1 - fx) + r[i + nx + 1] * fx) * fy;
}
static inline float gS3(const GasX *G, const float *f, float x, float y, float z) {   /* 3D 삼선형 */
    int nx = G->nx, ny = G->ny, nz = G->nz, sxy = G->sxy;
    if (x < 0) x = 0; if (y < 0) y = 0; if (z < 0) z = 0; if (x > nx - 1.001f) x = nx - 1.001f; if (y > ny - 1.001f) y = ny - 1.001f; if (z > nz - 1.001f) z = nz - 1.001f;
    int i = (int)x, j = (int)y, k = (int)z; float fx = x - i, fy = y - j, fz = z - k; const float *a = f + i + nx * j + sxy * k, *b = a + sxy;
    float c0 = (a[0] * (1 - fx) + a[1] * fx) * (1 - fy) + (a[nx] * (1 - fx) + a[nx + 1] * fx) * fy;
    float c1 = (b[0] * (1 - fx) + b[1] * fx) * (1 - fy) + (b[nx] * (1 - fx) + b[nx + 1] * fx) * fy;
    return c0 * (1 - fz) + c1 * fz;
}
static float gSample(const GasX *G, const float *f, double x, double y, double z, int clampOut) {   /* 한 점 (값 읽기 · MacCormack) — 밖이면 0 (clampOut = 가장자리 값) */
    if (!clampOut && (x < -0.5 || y < -0.5 || x > G->nx - 0.5 || y > G->ny - 0.5 || (G->g.dim == 3 && (z < -0.5 || z > G->nz - 0.5)))) return 0;
    return G->g.dim == 2 ? gS2(G, f, (float)x, (float)y) : gS3(G, f, (float)x, (float)y, (float)z);
}
/* 되짚은 자리의 값으로 옮김 — 상자 밖: 속도는 바람 (outV) · 밀도 · 온도는 0 · 물체 칸: 속도는 그대로 · 나머지 0 */
static void gAdvect(GasX *G, float *dst, const float *src, int isVel, float outV) {
    const float *bx = G->cv[0], *by = G->cv[1], *bz = G->cv[2]; const unsigned char *out = G->out, *sol = G->sol; int n = G->n;
    if (G->g.dim == 2) { for (int c = 0; c < n; c++) dst[c] = sol[c] ? (isVel ? src[c] : 0) : out[c] ? (isVel ? outV : 0) : gS2(G, src, bx[c], by[c]); }
    else { for (int c = 0; c < n; c++) dst[c] = sol[c] ? (isVel ? src[c] : 0) : out[c] ? (isVel ? outV : 0) : gS3(G, src, bx[c], by[c], bz[c]); }
}
/* 밀도 옮기기 (MacCormack · Selle 2008): 되짚은 값 → 거꾸로 다시 옮겨 생긴 오차의 반을 고침 → 되짚은 자리 둘레 칸의 최소 ~ 최대로 자름
 *   그냥 되짚기는 걸음마다 선형 보간이 뭉개 연기가 금방 퍼지고 옅어짐 (부력도 같이 사라져 안 올라감) · 이건 모양이 오래 남음 */
static void gAdvectMC(GasX *G, float *dst, const float *src, double dt, float *hat, float *back) {
    float k = (float)(dt / G->g.cs); int D = G->g.dim, nx = G->nx, sxy = G->sxy;
    gAdvect(G, hat, src, 0, 0);
    for (int c = 0, kz = 0; kz < G->nz; kz++) for (int j = 0; j < G->ny; j++) for (int i = 0; i < G->nx; i++, c++) {   /* 거꾸로: 앞으로 따라간 자리의 hat */
        if (G->sol[c]) { back[c] = 0; continue; }
        back[c] = gSample(G, hat, i + k * G->u0[0][c], j + k * G->u0[1][c], D == 3 ? kz + k * G->u0[2][c] : 0, 0);
    }
    const float *bx = G->cv[0], *by = G->cv[1], *bz = G->cv[2];
    for (int c = 0; c < G->n; c++) {
        if (G->sol[c] || G->out[c]) { dst[c] = hat[c]; continue; }
        float v = hat[c] + 0.5f * (src[c] - back[c]);
        float x = bx[c], y = by[c], z = bz[c]; if (x < 0) x = 0; if (y < 0) y = 0; if (x > G->nx - 1.001f) x = G->nx - 1.001f; if (y > G->ny - 1.001f) y = G->ny - 1.001f;
        int i0 = (int)x, j0 = (int)y; const float *a = src + i0 + nx * j0; float lo = fminf(fminf(a[0], a[1]), fminf(a[nx], a[nx + 1])), hi = fmaxf(fmaxf(a[0], a[1]), fmaxf(a[nx], a[nx + 1]));
        if (D == 3) { if (z < 0) z = 0; if (z > G->nz - 1.001f) z = G->nz - 1.001f; int k0 = (int)z; a = src + i0 + nx * j0 + sxy * k0; const float *b = a + sxy;
            lo = fminf(fminf(fminf(a[0], a[1]), fminf(a[nx], a[nx + 1])), fminf(fminf(b[0], b[1]), fminf(b[nx], b[nx + 1])));
            hi = fmaxf(fmaxf(fmaxf(a[0], a[1]), fmaxf(a[nx], a[nx + 1])), fmaxf(fmaxf(b[0], b[1]), fmaxf(b[nx], b[nx + 1]))); }
        dst[c] = v < lo || v > hi ? hat[c] : v;   /* 범위를 넘으면 그냥 되짚은 값 (흔들림 · 음수 없음) */
    }
}
/* 이웃 표: 칸마다 상자 안 · 막히지 않은 이웃 비트 (−x +x −y +y −z +z) · 압력에서 세는 이웃 수 (상자 밖 = 압력 0 도 셈 · 물체는 안 셈) */
static void gNbr(GasX *G) {
    int D = G->g.dim, nx = G->nx, ny = G->ny, nz = G->nz, sxy = G->sxy;
    for (int c = 0, kz = 0; kz < nz; kz++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++, c++) {
        unsigned m = 0; int cnt = 0;
        int in[6] = {i > 0, i + 1 < nx, j > 0, j + 1 < ny, D == 3 && kz > 0, D == 3 && kz + 1 < nz}, off[6] = {-1, 1, -nx, nx, -sxy, sxy};
        for (int e = 0; e < 2 * D; e++) { if (!in[e]) { cnt++; continue; } if (!G->sol[c + off[e]]) { m |= 1u << e; cnt++; } }
        G->nb[c] = (unsigned char)m; G->nc[c] = (unsigned char)cnt;
    }
}
/* 압력: 발산을 없애는 p (SOR 가우스-자이델 · 지난 걸음의 p 에서 시작) — 물체 칸 이웃은 막힘 · 상자 밖은 0 (열림) */
static void gProject(GasX *G) {
    int D = G->g.dim, nx = G->nx, ny = G->ny, nz = G->nz, sxy = G->sxy, n = G->n; float h = (float)G->g.cs, h2 = h * h;
    for (int c = 0, kz = 0; kz < nz; kz++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++, c++) {
        if (G->sol[c]) { G->dv[c] = 0; G->p[c] = 0; continue; }
        float s = 0; int cc[3] = {i, j, kz}, nn[3] = {nx, ny, nz}, off[3] = {1, nx, sxy};
        for (int a = 0; a < D; a++) {
            float up, dn;
            if (cc[a] + 1 < nn[a]) { int q = c + off[a]; up = G->sol[q] ? G->sv[a][q] : G->u[a][q]; } else up = G->u[a][c];
            if (cc[a] > 0) { int q = c - off[a]; dn = G->sol[q] ? G->sv[a][q] : G->u[a][q]; } else dn = G->u[a][c];
            s += (up - dn) * 0.5f;
        }
        G->dv[c] = (s / h - (G->exOn ? G->ex[c] : 0)) * h2;   /* 오른쪽 = 발산 × h² · ex = 터뜨림의 팽창 (그만큼 밖으로 흐름) */
    }
    unsigned full = D == 2 ? 0x0F : 0x3F; const float om = 1.6f; float *P = G->p; const unsigned char *nb = G->nb, *nc = G->nc, *sol = G->sol; const float *R = G->dv;
    for (int it = 0; it < 16; it++)
        for (int c = 0; c < n; c++) {
            if (sol[c]) continue; unsigned m = nb[c]; float sm;
            if (m == full) sm = P[c - 1] + P[c + 1] + P[c - nx] + P[c + nx] + (D == 3 ? P[c - sxy] + P[c + sxy] : 0);
            else { sm = 0; if (m & 1) sm += P[c - 1]; if (m & 2) sm += P[c + 1]; if (m & 4) sm += P[c - nx]; if (m & 8) sm += P[c + nx]; if (m & 16) sm += P[c - sxy]; if (m & 32) sm += P[c + sxy]; }
            int cnt = nc[c]; if (!cnt) continue;
            P[c] += om * ((sm - R[c]) / cnt - P[c]);
        }
    for (int c = 0, kz = 0; kz < nz; kz++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++, c++) {
        if (sol[c]) continue;
        int cc[3] = {i, j, kz}, nn[3] = {nx, ny, nz}, off[3] = {1, nx, sxy}; float pc = P[c];
        for (int a = 0; a < D; a++) {
            float pu = cc[a] + 1 < nn[a] ? (sol[c + off[a]] ? pc : P[c + off[a]]) : 0, pd = cc[a] > 0 ? (sol[c - off[a]] ? pc : P[c - off[a]]) : 0;
            G->u[a][c] -= (pu - pd) / (2 * h);
        }
    }
}
/* 소용돌이 살리기 (vorticity confinement · Fedkiw 2001): 되짚기로 뭉개진 작은 소용돌이를 되살림 — 연기가 말려 올라가는 모양 */
static void gSwirl(GasX *G, double dt) {
    if (G->swirl <= 0) return;
    int D = G->g.dim, nx = G->nx, ny = G->ny, nz = G->nz; double h = G->g.cs, eps = G->swirl * 2.5 * h;
#define GU(a, c) G->u[a][c]
    for (int kz = 0; kz < nz; kz++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
        int c = gI(G, i, j, kz);
        int xp = i + 1 < nx ? c + 1 : c, xm = i > 0 ? c - 1 : c, yp = j + 1 < ny ? c + nx : c, ym = j > 0 ? c - nx : c;
        if (D == 2) { G->cv[2][c] = (float)(((GU(1, xp) - GU(1, xm)) - (GU(0, yp) - GU(0, ym))) / (2 * h)); G->cm[c] = fabsf(G->cv[2][c]); continue; }
        int zp = kz + 1 < nz ? c + G->sxy : c, zm = kz > 0 ? c - G->sxy : c;
        double wx = ((GU(2, yp) - GU(2, ym)) - (GU(1, zp) - GU(1, zm))) / (2 * h), wy = ((GU(0, zp) - GU(0, zm)) - (GU(2, xp) - GU(2, xm))) / (2 * h), wz = ((GU(1, xp) - GU(1, xm)) - (GU(0, yp) - GU(0, ym))) / (2 * h);
        G->cv[0][c] = (float)wx; G->cv[1][c] = (float)wy; G->cv[2][c] = (float)wz; G->cm[c] = (float)sqrt(wx * wx + wy * wy + wz * wz);
    }
#undef GU
    for (int kz = 0; kz < nz; kz++) for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
        int c = gI(G, i, j, kz); if (G->sol[c]) continue;
        int xp = i + 1 < nx ? c + 1 : c, xm = i > 0 ? c - 1 : c, yp = j + 1 < ny ? c + nx : c, ym = j > 0 ? c - nx : c;
        double gx = (G->cm[xp] - G->cm[xm]) / (2 * h), gy = (G->cm[yp] - G->cm[ym]) / (2 * h), gz = 0;
        if (D == 3) { int zp = kz + 1 < nz ? c + G->sxy : c, zm = kz > 0 ? c - G->sxy : c; gz = (G->cm[zp] - G->cm[zm]) / (2 * h); }
        double L = sqrt(gx * gx + gy * gy + gz * gz); if (L < 1e-9) continue; gx /= L; gy /= L; gz /= L;
        if (D == 2) { double w = G->cv[2][c]; G->u[0][c] += (float)(eps * gy * w * dt); G->u[1][c] -= (float)(eps * gx * w * dt); continue; }
        double wx = G->cv[0][c], wy = G->cv[1][c], wz = G->cv[2][c];
        G->u[0][c] += (float)(eps * (gy * wz - gz * wy) * dt); G->u[1][c] += (float)(eps * (gz * wx - gx * wz) * dt); G->u[2][c] += (float)(eps * (gx * wy - gy * wx) * dt);
    }
}
/* 세계 자리 → 칸 단위 (칸 가운데 = 정수) */
static void gCell(const GasX *G, const double *p, double *q) { for (int a = 0; a < G->g.dim; a++) q[a] = (p[a] - G->g.lo[a]) / G->g.cs - 0.5; if (G->g.dim == 2) q[2] = 0; }
/* 반지름 r (칸) 안의 칸에 밀도 · 온도 · 속도를 더함 (가운데가 가장 많이 · 부드럽게) — 내뿜기 · 터뜨리기 */
static void gSplat(GasX *G, const double *p, double r, double dd, double dT, const double *vel, double radial) {
    double q[3]; gCell(G, p, q); int D = G->g.dim, lo[3], hi[3];
    for (int a = 0; a < 3; a++) { if (a >= D) { lo[a] = hi[a] = 0; continue; } lo[a] = (int)floor(q[a] - r); hi[a] = (int)ceil(q[a] + r); int nn = a == 0 ? G->nx : a == 1 ? G->ny : G->nz; if (lo[a] < 0) lo[a] = 0; if (hi[a] > nn - 1) hi[a] = nn - 1; }
    for (int kz = lo[2]; kz <= hi[2]; kz++) for (int j = lo[1]; j <= hi[1]; j++) for (int i = lo[0]; i <= hi[0]; i++) {
        double dx = i - q[0], dy = j - q[1], dz = D == 3 ? kz - q[2] : 0, r2 = dx * dx + dy * dy + dz * dz; if (r2 > r * r) continue;
        int c = gI(G, i, j, kz); if (G->sol[c]) continue;
        double w = 1 - r2 / (r * r); w *= w;
        G->g.d[c] += (float)(dd * w); G->g.T[c] += (float)(dT * w); if (G->g.T[c] > 4) G->g.T[c] = 4;
        if (vel) for (int a = 0; a < D; a++) G->u[a][c] += (float)((vel[a] - G->u[a][c]) * w * 0.3);
        if (radial != 0) { double L = sqrt(r2); if (L > 1e-6) { double dv[3] = {dx, dy, dz}; for (int a = 0; a < D; a++) G->u[a][c] += (float)(radial * w * dv[a] / L); } }
    }
}
/* 몸 → 막힌 칸 (몸 속도) · 기체 → 몸 (끌림) */
static void gBodies2(GasX *G, double dt) {
    memset(G->sol, 0, G->n);
    FOR_OBJ(o) {
        if (!o->hasCol || !live(o) || o->ui) continue;
        double cx = o->pos[0] + o->colOff[0], cy = o->pos[1] + o->colOff[1], hx = fabs(o->colSize[0]) / 2, hy = fabs(o->colSize[1]) / 2, R = hypot(hx, hy);
        if (cx + R < G->g.lo[0] || cy + R < G->g.lo[1] || cx - R > G->g.lo[0] + G->ext[0] || cy - R > G->g.lo[1] + G->ext[1]) continue;
        double an = o->angle * D2R, ca = cos(an), sa = sin(an), h = G->g.cs;
        int i0 = (int)floor((cx - R - G->g.lo[0]) / h), i1 = (int)ceil((cx + R - G->g.lo[0]) / h), j0 = (int)floor((cy - R - G->g.lo[1]) / h), j1 = (int)ceil((cy + R - G->g.lo[1]) / h);
        if (i0 < 0) i0 = 0; if (j0 < 0) j0 = 0; if (i1 > G->nx - 1) i1 = G->nx - 1; if (j1 > G->ny - 1) j1 = G->ny - 1;
        double ug[2] = {0, 0}; int nu = 0, dyn = !o->anchored && colInvM(o, 1) < 1e11;
        for (int j = j0 - 1; j <= j1 + 1; j++) for (int i = i0 - 1; i <= i1 + 1; i++) {
            if (i < 0 || j < 0 || i >= G->nx || j >= G->ny) continue;
            double wx = G->g.lo[0] + (i + 0.5) * h - cx, wy = G->g.lo[1] + (j + 0.5) * h - cy, lx = wx * ca + wy * sa, ly = -wx * sa + wy * ca;
            int c = gI(G, i, j, 0);
            if (fabs(lx) <= hx && fabs(ly) <= hy) {
                G->sol[c] = 1; double w = o->cRot ? o->angVel : 0;
                G->sv[0][c] = (float)(o->vel[0] - w * wy); G->sv[1][c] = (float)(o->vel[1] + w * wx);
                G->g.d[c] = 0; G->g.T[c] = 0;
            } else if (dyn && fabs(lx) <= hx + h * 1.5 && fabs(ly) <= hy + h * 1.5) { ug[0] += G->u[0][c]; ug[1] += G->u[1][c]; nu++; }   /* 둘레 한 칸 반의 기체 속도 */
        }
        if (dyn && nu && G->push > 0 && !ARCADE) {
            double m = 1 / colInvM(o, 1), S = sqrt(fabs(o->colSize[0] * o->colSize[1])) / 100, rate = G->push * 0.15 * S / fmax(m, 1e-6), k = 1 - exp(-rate * dt);
            double dvx = (ug[0] / nu - o->vel[0]) * k, dvy = (ug[1] / nu - o->vel[1]) * k;
            if (fabs(dvx) + fabs(dvy) > 1e-3) { o->vel[0] += dvx; o->vel[1] += dvy; physKick(o); }
        }
    }
}
static void gBodies3(GasX *G, Obj **B, int nb, double dt) {
    memset(G->sol, 0, G->n);
    for (int b = 0; b < nb; b++) {
        Obj *o = B[b]; M3 *m = o->m3; if (m->btrig || !live(o)) continue;
        double c[3]; bodyC(o, c); double hs[3] = {m->bsize[0] / 2, m->bsize[1] / 2, m->bsize[2] / 2}; int ball = m->body == 2; if (ball) hs[0] = hs[1] = hs[2] = m->brad;
        double R = ball ? m->brad : sqrt(hs[0] * hs[0] + hs[1] * hs[1] + hs[2] * hs[2]), h = G->g.cs;
        int lo[3], hi[3], skip = 0;
        for (int a = 0; a < 3; a++) {
            if (c[a] + R < G->g.lo[a] || c[a] - R > G->g.lo[a] + G->ext[a]) skip = 1;
            int nn = a == 0 ? G->nx : a == 1 ? G->ny : G->nz; lo[a] = (int)floor((c[a] - R - G->g.lo[a]) / h) - 1; hi[a] = (int)ceil((c[a] + R - G->g.lo[a]) / h) + 1; if (lo[a] < 0) lo[a] = 0; if (hi[a] > nn - 1) hi[a] = nn - 1;
        }
        if (skip) continue;
        double Rm[9]; int rot = m->brot && (m->rot[0] != 0 || m->rot[1] != 0 || m->rot[2] != 0); if (rot) rotMat(m->rot, Rm);
        double ug[3] = {0, 0, 0}; int nu = 0, dyn = bodyInvM(o) > 0 && !sbOf(o);
        for (int kz = lo[2]; kz <= hi[2]; kz++) for (int j = lo[1]; j <= hi[1]; j++) for (int i = lo[0]; i <= hi[0]; i++) {
            double w[3] = {G->g.lo[0] + (i + 0.5) * h - c[0], G->g.lo[1] + (j + 0.5) * h - c[1], G->g.lo[2] + (kz + 0.5) * h - c[2]}, l[3];
            if (rot) { l[0] = Rm[0] * w[0] + Rm[3] * w[1] + Rm[6] * w[2]; l[1] = Rm[1] * w[0] + Rm[4] * w[1] + Rm[7] * w[2]; l[2] = Rm[2] * w[0] + Rm[5] * w[1] + Rm[8] * w[2]; } else memcpy(l, w, sizeof l);   /* 몸 좌표 = Rᵀ w */
            int in = ball ? l[0] * l[0] + l[1] * l[1] + l[2] * l[2] <= R * R : fabs(l[0]) <= hs[0] && fabs(l[1]) <= hs[1] && fabs(l[2]) <= hs[2];
            int cc = gI(G, i, j, kz);
            if (in) {
                G->sol[cc] = 1; const double *om = m->brot ? m->bw : NULL;
                for (int a = 0; a < 3; a++) G->sv[a][cc] = (float)m->bvel[a];
                if (om) { G->sv[0][cc] += (float)(om[1] * w[2] - om[2] * w[1]); G->sv[1][cc] += (float)(om[2] * w[0] - om[0] * w[2]); G->sv[2][cc] += (float)(om[0] * w[1] - om[1] * w[0]); }
                G->g.d[cc] = 0; G->g.T[cc] = 0;
            } else if (dyn) {
                int near = ball ? l[0] * l[0] + l[1] * l[1] + l[2] * l[2] <= (R + 1.5 * h) * (R + 1.5 * h) : fabs(l[0]) <= hs[0] + 1.5 * h && fabs(l[1]) <= hs[1] + 1.5 * h && fabs(l[2]) <= hs[2] + 1.5 * h;
                if (near) { for (int a = 0; a < 3; a++) ug[a] += G->u[a][cc]; nu++; }
            }
        }
        if (dyn && nu && G->push > 0 && !ARCADE) {
            double ms = 1 / bodyInvM(o), vol = ball ? 4.18879 * R * R * R : m->bsize[0] * m->bsize[1] * m->bsize[2], S = pow(fmax(vol, 1e-9), 2.0 / 3), rate = G->push * 0.15 * S / fmax(ms, 1e-6), k = 1 - exp(-rate * dt);
            for (int a = 0; a < 3; a++) m->bvel[a] += (ug[a] / nu - m->bvel[a]) * k;
        }
    }
}
/* 터뜨림의 충격: 둘레 몸 (반지름 × 6 안) 에 밖으로 속도 — 가벼울수록 · 가까울수록 많이 (기체 흐름만으로는 순간이라 몸이 거의 안 움직임) */
static void gBlast(GasX *G, const double *p, double R, double sp) {
    if (G->push <= 0 || ARCADE) return; int D = G->g.dim;
    if (D == 2) {
        FOR_OBJ(o) {
            if (!o->hasCol || !live(o) || o->ui || o->anchored || colInvM(o, 1) >= 1e11) continue;
            double dx = o->pos[0] + o->colOff[0] - p[0], dy = o->pos[1] + o->colOff[1] - p[1], L = hypot(dx, dy); if (L > 6 * R || L < 1e-6) continue;
            double m = 1 / colInvM(o, 1), S = sqrt(fabs(o->colSize[0] * o->colSize[1])) / 100, f = fmin(1, R / L) * fmin(1, 0.5 * G->push * S / fmax(m, 1e-6));
            o->vel[0] += sp * f * dx / L; o->vel[1] += sp * f * dy / L; physKick(o);
        }
        return;
    }
    FOR_OBJ(o) {
        if (o->kind != OK_M3D || !o->m3 || !o->m3->body || o->m3->body == 3 || o->m3->btrig || !live(o) || bodyInvM(o) <= 0 || sbOf(o)) continue;
        double c[3]; bodyC(o, c); double d[3] = {c[0] - p[0], c[1] - p[1], c[2] - p[2]}, L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (L > 6 * R || L < 1e-6) continue;
        M3 *m = o->m3; double ms = 1 / bodyInvM(o), vol = m->body == 2 ? 4.18879 * m->brad * m->brad * m->brad : m->bsize[0] * m->bsize[1] * m->bsize[2], S = pow(fmax(vol, 1e-9), 2.0 / 3);
        double f = fmin(1, (R / L) * (R / L)) * fmin(1, 0.5 * G->push * S / fmax(ms, 1e-6));
        { M3 *t = dm(o); double k = m->gpar ? bodyMass0(m) * bodyInvM(o) : 1; for (int a = 0; a < 3; a++) t->bvel[a] += k * sp * f * d[a] / L; }   /* 묶인 부분: 묶음을 (질량 몫만큼) */
        if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
    }
}
/* (0.9.5b) 분출 줄기: 흐름이 한 방향으로 곧은 곳 (둘레 칸 속도의 평균 크기 / 크기의 평균 ≥ 약 0.85 · 빠르기 ≥ 칸 3 개/초) 은
   실제 분출처럼 옆으로 덜 섞임 — 격자 옮기기의 수치 확산을 되돌리듯 흐름에 수직인 축으로만 옅은 칸 → 진한 칸으로 기체를 옮김 (총량 그대로 · 음수 없음)
   → 방출점과 그 경로는 진하고 가는 줄기로 남고, 느려지거나 흩어지면 (방향성이 낮으면) 예전처럼 퍼짐
   · 방출점에서 갓 나온 기체 (J: 나올 때 1 · 함께 옮겨지며 ≈ 0.7 초에 1/e) 에만 — 처마 · 벽에 부딪혀 옆으로 흐르는 묵은 연기는 뭉치지 않고 퍼짐 (실제 분출도 멀어질수록 둘레 공기를 빨아들여 넓어짐) */
static void gJet(GasX *G, double dt) {
    int D = G->g.dim, n = G->n, nn[3] = {G->nx, G->ny, D == 3 ? G->nz : 1}, off[3] = {1, G->nx, G->sxy};
    float *K = G->cm, *dd = G->dv, *d = G->g.d; double h = G->g.cs, sth = 3 * h, beta = 1 - exp(-4.0 * dt);
    int any = 0;
    for (int c = 0; c < n; c++) {
        K[c] = 0; if (G->sol[c] || d[c] < 1e-4f || G->J[c] < 0.02f) continue;
        int cc[3] = {c % G->nx, (c / G->nx) % G->ny, D == 3 ? c / G->sxy : 0};
        double sv[3] = {0, 0, 0}, sm = 0; int m = 0;
        for (int e = -1; e < 2 * D; e++) {   /* 자기 + 축마다 양옆 */
            int q = c; if (e >= 0) { int a = e >> 1, sg = (e & 1) ? 1 : -1; if (cc[a] + sg < 0 || cc[a] + sg >= nn[a]) continue; q = c + sg * off[a]; if (G->sol[q]) continue; }
            double L = 0; for (int a = 0; a < D; a++) { sv[a] += G->u[a][q]; L += (double)G->u[a][q] * G->u[a][q]; } sm += sqrt(L); m++;
        }
        if (m < 3 || sm < 1e-9) continue;
        double mv = sqrt(sv[0] * sv[0] + sv[1] * sv[1] + sv[2] * sv[2]), coh = mv / sm, sp = mv / m;
        if (coh < 0.8 || sp < sth) continue;
        double x = fmin(1, (coh - 0.8) / 0.17), y = fmin(1, (sp - sth) / sth);
        K[c] = (float)(x * x * (3 - 2 * x) * y * y * (3 - 2 * y) * fminf(1, G->J[c])); any = 1;
    }
    if (!any) return;
    memset(dd, 0, sizeof(float) * n);
    for (int a = 0; a < D; a++) for (int c = 0; c < n; c++) {   /* 면 (c, c + 축) 마다 한 번 */
        int ia = a == 0 ? c % G->nx : a == 1 ? (c / G->nx) % G->ny : c / G->sxy; if (ia + 1 >= nn[a]) continue;
        int q = c + off[a]; if (G->sol[c] || G->sol[q]) continue;
        float k = fmaxf(K[c], K[q]); if (k <= 0) continue;
        /* 흐름에 수직일수록 (흐름 방향 축이면 0) */
        double u2 = 0, ua = 0.5 * (G->u[a][c] + G->u[a][q]); for (int b = 0; b < D; b++) { double v = 0.5 * (G->u[b][c] + G->u[b][q]); u2 += v * v; }
        double w = u2 > 1e-12 ? 1 - ua * ua / u2 : 0; if (w <= 0) continue;
        int hi = d[c] >= d[q] ? c : q, lo = hi == c ? q : c; float diff = d[hi] - d[lo]; if (diff <= 0) continue;
        float f = (float)(beta * k * w * 0.25) * diff; if (f > 0.15f * d[lo]) f = 0.15f * d[lo];   /* 옅은 칸을 한 번에 너무 비우지 않게 */
        dd[hi] += f; dd[lo] -= f;
    }
    for (int c = 0; c < n; c++) { d[c] += dd[c]; if (d[c] < 0) d[c] = 0; }
}
/* 구역 바람 → 기체: 구역 안 칸의 흐름을 바람 빠르기 쪽으로 (바람 방향 성분만 · 더 빠르면 그대로) · 통과 false = 몸 (막힌 칸) 뒤는 바람 그늘
 *   그늘은 바람이 들어오는 쪽 판부터 한 판씩 (가장 큰 방향 축) 앞 판의 그늘을 옮겨 받음 (선형 보간 · 한 칸마다 2 % 씩 풀림) */
static float *rwSh; static int rwShN;
static void gWind(GasX *G, double dt) {
    int D = G->g.dim; double h = G->g.cs; int N[3] = {G->nx, G->ny, D == 3 ? G->nz : 1};
    for (int k = 0; k < nRW; k++) {
        RWind *r = &RW[k]; if (r->dim != D) continue;
        int lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0}, empty = 0;
        for (int a = 0; a < D; a++) { lo[a] = (int)ceil((r->lo[a] - G->g.lo[a]) / h - 0.5); hi[a] = (int)floor((r->hi[a] - G->g.lo[a]) / h - 0.5); if (lo[a] < 0) lo[a] = 0; if (hi[a] > N[a] - 1) hi[a] = N[a] - 1; if (lo[a] > hi[a]) empty = 1; }
        if (empty) continue;
        double W = r->w * (D == 2 ? 100 : 1), kk = 1 - exp(-4 * dt);
        int m = 0; for (int a = 1; a < D; a++) if (fabs(r->d[a]) > fabs(r->d[m])) m = a;
        int a1 = m == 0 ? 1 : 0, a2 = m == 2 ? 1 : 2, s = r->d[m] >= 0 ? 1 : -1; double dm = fabs(r->d[m]), o1 = -r->d[a1] / dm, o2 = a2 < D ? -r->d[a2] / dm : 0;
        if (!r->pass && rwShN < G->n) { free(rwSh); rwSh = jb_alloc(sizeof(float) * G->n); rwShN = G->n; }
        for (int t = 0; t <= hi[m] - lo[m]; t++) {
            int im = s > 0 ? lo[m] + t : hi[m] - t;
            for (int ia = lo[a1]; ia <= hi[a1]; ia++) for (int ib = lo[a2]; ib <= hi[a2]; ib++) {
                int id[3]; id[m] = im; id[a1] = ia; id[a2] = ib; int c = gI(G, id[0], id[1], id[2]);
                if (G->sol[c]) { if (!r->pass) rwSh[c] = 1; continue; }
                float sv = 0;
                if (!r->pass && t > 0) {   /* 앞 판 (바람이 오는 쪽) 의 그늘 */
                    double x = ia + o1, y = ib + o2; int x0 = (int)floor(x), y0 = (int)floor(y); double fx = x - x0, fy = y - y0; float acc = 0;
                    for (int q = 0; q < 4; q++) {
                        int xi = x0 + (q & 1), yi = y0 + (q >> 1); double w = ((q & 1) ? fx : 1 - fx) * ((q >> 1) ? fy : 1 - fy); if (w <= 0) continue;
                        if (xi < lo[a1] || xi > hi[a1] || yi < lo[a2] || yi > hi[a2]) continue;
                        int jd[3]; jd[m] = im - s; jd[a1] = xi; jd[a2] = yi; acc += (float)w * rwSh[gI(G, jd[0], jd[1], jd[2])];
                    }
                    sv = acc * 0.98f;
                }
                if (!r->pass) rwSh[c] = sv;
                double vr = W - (G->u[0][c] * r->d[0] + G->u[1][c] * r->d[1] + (D == 3 ? G->u[2][c] * r->d[2] : 0)); if (vr <= 0) continue;
                double e = vr * kk * (1 - sv); for (int a = 0; a < D; a++) G->u[a][c] += (float)(r->d[a] * e);
            }
        }
    }
}
static void gasSub(GasX *G, double dt, Obj **B, int nb) {
    int D = G->g.dim, n = G->n; double h = G->g.cs;
    if (D == 2) gBodies2(G, dt); else gBodies3(G, B, nb, dt);
    gNbr(G);
    if (G->exOn) { float k = (float)exp(-dt / 0.12); int on = 0; for (int c = 0; c < n; c++) { G->ex[c] *= k; if (G->ex[c] < 1e-3f) G->ex[c] = 0; else on = 1; } G->exOn = on; }
    if (G->emit) { double r = 2.0; gSplat(G, G->ep, r, G->eamt * dt, G->eheat * dt * 4, G->ev, 0);
        /* 갓 나온 기체 표시 (분출 줄기 · gJet) — 방출점 둘레 = 1 */
        double q[3]; gCell(G, G->ep, q); int D = G->g.dim, lo[3], hi[3];
        for (int a = 0; a < 3; a++) { if (a >= D) { lo[a] = hi[a] = 0; continue; } int nn = a == 0 ? G->nx : a == 1 ? G->ny : G->nz; lo[a] = (int)floor(q[a] - r); hi[a] = (int)ceil(q[a] + r); if (lo[a] < 0) lo[a] = 0; if (hi[a] > nn - 1) hi[a] = nn - 1; }
        for (int kz = lo[2]; kz <= hi[2]; kz++) for (int j = lo[1]; j <= hi[1]; j++) for (int i = lo[0]; i <= hi[0]; i++) {
            double dx = i - q[0], dy = j - q[1], dz = D == 3 ? kz - q[2] : 0; if (dx * dx + dy * dy + dz * dz > r * r) continue;
            G->J[gI(G, i, j, kz)] = 1;
        }
    }
    /* 힘: 부력 (밀도 · 열) · 바람 쪽으로 천천히 */
    double gk = D == 2 ? 1500 : 15, wk = 1 - exp(-0.6 * dt);   /* 부력 가속 (밀도 · 열 1 당 · 2D 화소/s² · 3D 세계 단위/s² — 칸 크기와 상관없음) */
    for (int c = 0; c < n; c++) {
        if (G->sol[c]) continue;
        G->u[1][c] += (float)(gk * (G->buoy * fminf(G->g.d[c], 2) + 3.0 * G->g.T[c]) * dt);
        for (int a = 0; a < D; a++) G->u[a][c] += (float)((G->wind[a] - G->u[a][c]) * wk * (G->g.d[c] < 0.02 ? 1 : 0.4));
    }
    if (nRW) { rwPrune(); gWind(G, dt); }   /* 구역 바람 */
    gSwirl(G, dt);
    double vmax = 4 * h / dt; for (int a = 0; a < D; a++) for (int c = 0; c < n; c++) { float v = G->u[a][c]; if (v > vmax) G->u[a][c] = (float)vmax; else if (v < -vmax) G->u[a][c] = (float)-vmax; }
    gProject(G);   /* 압력은 한 번 (힘 뒤) — 옮기기는 발산 없는 속도로 */
    for (int a = 0; a < D; a++) memcpy(G->u0[a], G->u[a], sizeof(float) * n);
    gTrace(G, dt);
    for (int a = 0; a < D; a++) gAdvect(G, G->u[a], G->u0[a], 1, (float)G->wind[a]);
    memcpy(G->d0, G->g.d, sizeof(float) * n); memcpy(G->T0, G->g.T, sizeof(float) * n);
    gAdvectMC(G, G->g.d, G->d0, dt, G->cm, G->dv); gAdvect(G, G->g.T, G->T0, 0, 0);
    memcpy(G->J0, G->J, sizeof(float) * n); gAdvect(G, G->J, G->J0, 0, 0);
    { float fj = (float)exp(-dt / 0.7); for (int c = 0; c < n; c++) { G->J[c] *= fj; if (G->J[c] < 1e-3f) G->J[c] = 0; } }   /* 나온 지 오래될수록 (≈ 0.7 초) 둘레 공기와 섞여 보통 기체 */
    gJet(G, dt);   /* 방출점에서 갓 나온 곧은 분출 줄기는 옆으로 덜 섞임 */
    float fd = (float)exp(-G->fade * 2 * dt), fT = (float)exp(-1.2 * dt);
    for (int c = 0; c < n; c++) { G->g.d[c] *= fd; G->g.T[c] *= fT; if (G->g.d[c] < 1e-5f) G->g.d[c] = 0; if (G->g.T[c] < 1e-5f) G->g.T[c] = 0; }
    G->g.dirty = 1;
}
static GasX *gasValid(int k) {   /* 기체 오브젝트가 지워졌거나 같은 id 로 바뀌면 기체도 없앰 */
    GasX *G = GSS[k]; Obj *o = obj_get(G->g.id);
    if (o && o == G->g.o && !o->dead && o->gas == &G->g) return G;
    gasFree(G); GSS[k] = GSS[--nGSS]; return NULL;
}
static double gasAcc2, gasAcc3;
static void gasStep(int dim, Obj **B, int nb, double dt) {   /* 1/60 초씩 · 한 프레임 ≤ 3 (느리면 기체만 느려짐) */
    for (int k = nGSS - 1; k >= 0; k--) gasValid(k);
    int any = 0; for (int k = 0; k < nGSS; k++) if (GSS[k]->g.dim == dim) any = 1; if (!any) return;
    double *acc = dim == 2 ? &gasAcc2 : &gasAcc3, H = 1.0 / 60;
    *acc += dt; int sub = (int)floor(*acc / H + 1e-9); if (sub > 3) { sub = 3; *acc = 3 * H; } *acc -= sub * H;
    static int st = -1; static double tS, t0; static int nS; if (st < 0) st = getenv("JDH_SFK_STATS") != NULL; double a0 = st ? perf_now() : 0;
    for (int s = 0; s < sub; s++) for (int k = 0; k < nGSS; k++) if (GSS[k]->g.dim == dim) gasSub(GSS[k], H, B, nb);
    if (st && sub) { tS += perf_now() - a0; nS += sub; if (!t0) t0 = a0; if (a0 - t0 > 2000) { fprintf(stderr, "[sfk] 칸 %d · 걸음 %.2f ms × %.0f/s\n", GSS[0]->n, tS / nS, nS * 1000 / (a0 - t0)); tS = 0; nS = 0; t0 = a0; } }   /* JDH_SFK_STATS=1 */
    if (sub) redraw();
}
static double gasLast2;
static void gasStep2(void) {   /* 2D: 그리기 틱마다 (gfx_tick_loop) */
    int any = 0; for (int k = 0; k < nGSS; k++) if (GSS[k]->g.dim == 2) any = 1;
    double now = perf_now(); if (!any) { gasLast2 = now; return; }
    double dt = (now - gasLast2) / 1000; gasLast2 = now; if (dt > 0.05) dt = 0.05; if (dt <= 0) return;
    gasStep(2, NULL, 0, dt);
}
static void gasMake(Node *c, const char *in, const double *p, const double *sz, const char *color, int D) {
    double cs = D == 2 ? SFK_CS2 : SFK_CS3; int N[3] = {1, 1, 1}; long tot = 1;
    for (int a = 0; a < D; a++) { N[a] = (int)ceil(sz[a] / cs - 1e-9); if (N[a] < 2) N[a] = 2; tot *= N[a]; }
    long lim = D == 2 ? SFK_MAX2 : SFK_MAX3;
    if (tot > lim) RT(c->args.v[1], "칸이 너무 많습니다 (%ld 칸 · 한도 %ld) — 상자를 줄이거나 sf.setCell 로 칸을 키우십시오", tot, lim);
    GasX *G = gasOf(in);
    if (G) { gasFree(G); for (int k = 0; k < nGSS; k++) if (GSS[k] == G) { GSS[k] = GSS[--nGSS]; break; } }
    G = jb_calloc(sizeof(GasX)); G->g.id = in; G->g.dim = D; G->g.cs = cs; G->g.opac = 1.5; G->buoy = 0.3; G->fade = 0.15; G->swirl = 0.4; G->push = 1;
    memcpy(G->g.N, N, sizeof N); G->nx = N[0]; G->ny = N[1]; G->nz = N[2]; G->sxy = N[0] * N[1]; G->n = (int)tot;
    for (int a = 0; a < 3; a++) { G->ext[a] = a < D ? N[a] * cs : 0; G->g.lo[a] = a < D ? p[a] - G->ext[a] / 2 : 0; }
    snprintf(G->g.color, sizeof G->g.color, "%s", color);
    size_t fb = sizeof(float) * tot;
    G->g.d = jb_calloc(fb); G->g.T = jb_calloc(fb); G->d0 = jb_calloc(fb); G->T0 = jb_calloc(fb); G->p = jb_calloc(fb); G->dv = jb_calloc(fb); G->cm = jb_calloc(fb); G->ex = jb_calloc(fb); G->J = jb_calloc(fb); G->J0 = jb_calloc(fb); G->sol = jb_calloc(tot); G->g.sol = G->sol; G->out = jb_calloc(tot); G->nb = jb_calloc(tot); G->nc = jb_calloc(tot);
    for (int a = 0; a < 3; a++) { G->u[a] = jb_calloc(fb); G->u0[a] = jb_calloc(fb); G->cv[a] = jb_calloc(fb); G->sv[a] = jb_calloc(fb); }
    GSS = jb_realloc(GSS, sizeof(GasX *) * (nGSS + 1)); GSS[nGSS++] = G;
    Obj *o;
    if (D == 3) {
        Model3 *md = jb_calloc(sizeof(Model3)); md->name = "gas"; md->np = 1; md->p = jb_calloc(sizeof(Part3));
        double one[3] = {1, 1, 1}; o = modelPut(in, md, p, one, color, c);
        if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
    } else {
        Obj *old = obj_get(in);
        o = obj_new(in, OK_NONE); o->pos[0] = p[0]; o->pos[1] = p[1]; o->scale[0] = G->ext[0]; o->scale[1] = G->ext[1]; strcpy(o->color, color);
        keepRel(old, o); obj_set(o); if (!old) born(o, c);
        if (!gasLast2) gasLast2 = perf_now();
    }
    o->gas = &G->g; G->g.o = o; redraw();
}
static int sfkCall(Node *c, Env *env, const char *n) {
    if (ARCADE && (IS("setWind") || IS("setPush"))) return arcSkip(c, n);   /* 바람 · 몸을 미는 힘만 정하는 명령 */
    needObj(c); int D = gfx_oje() ? 3 : 2;
    if (IS("setGas")) {
        double p[3] = {0, 0, 0}, sz[3] = {0, 0, 0};
        if (D == 3) { mat13(c->args.v[0], env, p); mat13(c->args.v[1], env, sz); } else { mat12(c->args.v[0], env, p); mat12(c->args.v[1], env, sz); }
        for (int a = 0; a < D; a++) if (!(sz[a] > 0)) RT(c->args.v[1], "크기는 0 보다 큽니다");
        const char *in = jb_in(idArg(c, 2, env)); if (!*in) RT(c->args.v[2], "id 가 비어 있습니다");
        char color[8]; colorArg(c->args.v[3], env, color);
        gasMake(c, in, p, sz, color, D); return S_OK;
    }
    if (IS("setCell")) {
        double s = numArg(c->args.v[0], env);
        if (D == 2) { if (!(s >= 2 && s <= 64)) RT(c->args.v[0], "2D 칸 크기는 2 ~ 64 (화소) 입니다 (받은 값: %g)", s); SFK_CS2 = s; }
        else { if (!(s >= 0.02 && s <= 4)) RT(c->args.v[0], "3D 칸 크기는 0.02 ~ 4 입니다 (받은 값: %g)", s); SFK_CS3 = s; }
        return S_OK;
    }
    if (IS("setWind") && c->args.n == 6) {   /* 구역 바람 */
        double p1[3] = {0, 0, 0}, p2[3] = {0, 0, 0}, d[3] = {0, 0, 0};
        if (D == 3) { mat13(c->args.v[0], env, p1); mat13(c->args.v[1], env, p2); mat13(c->args.v[2], env, d); } else { mat12(c->args.v[0], env, p1); mat12(c->args.v[1], env, p2); mat12(c->args.v[2], env, d); }
        double L = sqrt(dot3g(d, d)), q = numArg(c->args.v[3], env), ms = numArg(c->args.v[4], env); int pass = evn(c->args.v[5], env) != 0;
        if (!(L > 1e-9) || !isfinite(L)) RT(c->args.v[2], "방향이 0 입니다 (바람이 부는 쪽 벡터)");
        if (!(q >= 0 && q <= 100000)) RT(c->args.v[3], "강도는 0 ~ 100000 (바람의 압력 · 1 넓이에 강도만큼의 힘) 입니다 (받은 값: %g)", q);
        if (!(ms >= 0 && ms <= 86400000)) RT(c->args.v[4], "지속은 0 ~ 86400000 ms 입니다 (0 = 영원히) (받은 값: %g)", ms);
        rwPrune(); if (q <= 0) return S_OK;
        if (nRW == RW_MAX) { memmove(RW, RW + 1, sizeof(RWind) * (RW_MAX - 1)); nRW--; }   /* 가득 차면 가장 먼저 만든 것을 지움 */
        RWind *r = &RW[nRW++]; memset(r, 0, sizeof *r); r->dim = D; r->q = q; r->w = sqrt(2 * q / 1.2); r->pass = pass; r->until = ms > 0 ? perf_now() + ms : 0;
        for (int a = 0; a < D; a++) { r->lo[a] = fmin(p1[a], p2[a]); r->hi[a] = fmax(p1[a], p2[a]); r->d[a] = d[a] / L; }
        if (D == 3 && !boxOn) { boxOn = 1; boxLast = perf_now(); }
        if (D == 2) physStart();
        return S_OK;
    }
    const char *in = jb_in(idArg(c, 0, env)); GasX *G = gasOf(in);
    if (!G) RT(c->args.v[0], "기체 '%s' 이(가) 없습니다 (sf.setGas 로 먼저 만드십시오)", in);
    if (G->g.dim != D) RT(c->args.v[0], "기체 '%s' 은(는) %dD 장면에서 만들었습니다", in, G->g.dim);
    if (IS("emit")) {
        if (D == 3) { mat13(c->args.v[1], env, G->ep); mat13(c->args.v[2], env, G->ev); } else { mat12(c->args.v[1], env, G->ep); mat12(c->args.v[2], env, G->ev); G->ep[2] = G->ev[2] = 0; }
        double a = numArg(c->args.v[3], env), t = numArg(c->args.v[4], env);
        if (!(a >= 0 && a <= 100)) RT(c->args.v[3], "양은 0 ~ 100 (초당 밀도) 입니다 (받은 값: %g)", a);
        if (!(t >= 0 && t <= 1)) RT(c->args.v[4], "열은 0 ~ 1 입니다 (0 = 찬 연기 · 1 = 불꽃) (받은 값: %g)", t);
        G->eamt = a; G->eheat = t; G->emit = 1; return S_OK;
    }
    if (IS("stopEmit")) { G->emit = 0; return S_OK; }
    if (IS("puff")) {
        double p[3] = {0, 0, 0}; if (D == 3) mat13(c->args.v[1], env, p); else mat12(c->args.v[1], env, p);
        double a = numArg(c->args.v[2], env), pw = numArg(c->args.v[3], env);
        if (!(a >= 0 && a <= 100)) RT(c->args.v[2], "양은 0 ~ 100 입니다 (받은 값: %g)", a);
        if (!(pw >= 0 && pw <= 1000)) RT(c->args.v[3], "힘은 0 ~ 1000 (가운데에서 밖으로 · 세계 단위 /초 · 2D 는 화소 /초 ÷ 10) 입니다 (받은 값: %g)", pw);
        double r = 3, sp = pw * (D == 2 ? 10 : 1); gSplat(G, p, r, a, pw > 0 ? 0.6 : 0, NULL, 0);
        if (sp > 0) {   /* 팽창 (발산) 으로 — 압력을 풀면 상자 전체에 밖으로 흐름이 생김 (반지름 끝에서 속도 ≈ 힘 · 0.15 초쯤) · 그냥 바깥 속도를 주면 압력이 지워 버림 */
            double q[3]; gCell(G, p, q); double e0 = (D == 2 ? 2 : 3) * sp / (r * G->g.cs);
            for (int kz = 0; kz < G->nz; kz++) for (int j = 0; j < G->ny; j++) for (int i = 0; i < G->nx; i++) {
                double dx = i - q[0], dy = j - q[1], dz = D == 3 ? kz - q[2] : 0, r2 = dx * dx + dy * dy + dz * dz; if (r2 > r * r) continue;
                G->ex[gI(G, i, j, kz)] += (float)e0;
            }
            G->exOn = 1;
            gBlast(G, p, r * G->g.cs, sp);
        }
        G->g.dirty = 1; redraw(); return S_OK;
    }
    if (IS("setGasFlow")) {
        double b = numArg(c->args.v[1], env), f = numArg(c->args.v[2], env), s = numArg(c->args.v[3], env);
        if (!(b >= -1 && b <= 1)) RT(c->args.v[1], "부력은 -1 ~ 1 입니다 (음수 = 가라앉음) (받은 값: %g)", b);
        if (!(f >= 0 && f <= 1)) RT(c->args.v[2], "사라짐은 0 ~ 1 입니다 (0 = 그대로 남음) (받은 값: %g)", f);
        if (!(s >= 0 && s <= 1)) RT(c->args.v[3], "소용돌이는 0 ~ 1 입니다 (받은 값: %g)", s);
        G->buoy = b; G->fade = f; G->swirl = s; return S_OK;
    }
    if (IS("setWind")) { double w[3] = {0, 0, 0}; if (D == 3) mat13(c->args.v[1], env, w); else mat12(c->args.v[1], env, w); memcpy(G->wind, w, sizeof w); return S_OK; }
    if (IS("setHotColor")) { char col[8]; colorArg(c->args.v[1], env, col); memcpy(G->g.hot, col, 8); G->g.hasHot = 1; G->g.dirty = 1; return S_OK; }
    if (IS("setPush")) { double k = numArg(c->args.v[1], env); if (!(k >= 0 && k <= 10)) RT(c->args.v[1], "미는 힘은 0 ~ 10 입니다 (0 = 몸을 밀지 않음) (받은 값: %g)", k); G->push = k; return S_OK; }
    if (IS("setOpacity")) { double k = numArg(c->args.v[1], env); if (!(k >= 0 && k <= 10)) RT(c->args.v[1], "짙기는 0 ~ 10 입니다 (받은 값: %g)", k); G->g.opac = k; G->g.dirty = 1; return S_OK; }
    RT(c, "SteamFunk 에 '%s' 명령어가 없습니다", c->name); return S_OK;
}
Value sfk_query(Node *e, Env *env) {   /* sf.density("id", 자리) · sf.total("id") */
    char *id = strArg(e->args.v[0], env); GasX *G = gasOf(jb_in(id)); free(id);
    if (!G) return v_num(0);
    if (!strcmp(e->name, "total")) { double s = 0; for (int c = 0; c < G->n; c++) s += G->g.d[c]; return v_num(s * pow(G->g.cs, G->g.dim) / (G->g.dim == 2 ? 10000 : 1)); }
    double p[3] = {0, 0, 0}, q[3] = {0, 0, 0}; if (G->g.dim == 3) mat13(e->args.v[1], env, p); else mat12(e->args.v[1], env, p);
    gCell(G, p, q); return v_num(gSample(G, G->g.d, q[0], q[1], q[2], 0));
}
/* ---- 붙은 상자 묶기 (타일맵처럼 · 물리만) — 움직이지 않는 축 정렬 상자 중 머티리얼이 같고 면이 딱 붙은 것을 큰 상자 하나로 셈
 *   짝 검사가 줄고 (n² → 몇 개) 이음매에 걸리지 않음 (타일 사이 모서리에 미끄러지던 몸이 턱 걸리던 것) · 부딪힌 상대 (collidedObj) 는 가장 가까운 원래 타일로 돌려 줌
 *   하나짜리 묶음은 원래 오브젝트 그대로 (차례 · 결과가 예전과 같음) · JDH_NO_COL_MERGE=1 = 끔 (시험용) */
/* 3D (jook): 묶은 몸 목록 — 원래 몸 (묶이지 않은 것 · 하나짜리) 은 원래 차례 · 묶인 것은 큰 상자 하나 (가짜 오브젝트) 로 끝에 */
static Obj **JMO; static Obj *JMS; static M3 *JMM; static int nJMS; static MGrp *JMG; static unsigned long long JMSig = 1;
static int jookMerged(Obj **B, int nb, Obj ***out) {
    static int off = -1; if (off < 0) off = getenv("JDH_NO_COL_MERGE") != NULL;
    int ns = 0; unsigned long long sig = 1469598103934665603ULL;
    char *st = jb_calloc(nb ? nb : 1);
    for (int i = 0; i < nb; i++) {
        M3 *m = B[i]->m3; if (off || m->body != 1 || m->gpar || m->btrig || m->bkin || bodyInvM(B[i]) != 0 || B[i]->soft || (m->brot && (m->rot[0] != 0 || m->rot[1] != 0 || m->rot[2] != 0))) continue;
        st[i] = 1; ns++; double c[3]; bodyC(B[i], c);
        double v[8] = {c[0], c[1], c[2], m->bsize[0], m->bsize[1], m->bsize[2], m->be, m->bfricSet ? m->bfric : -1};
        sig ^= (unsigned long long)(uintptr_t)B[i]; sig *= 1099511628211ULL; for (int q = 0; q < 8; q++) { unsigned long long u; memcpy(&u, &v[q], 8); sig ^= u; sig *= 1099511628211ULL; }
    }
    if (ns < 2) { free(st); *out = B; return nb; }
    if (sig != JMSig) {   /* 바뀌었을 때만 다시 묶음 */
        JMSig = sig; for (int g = 0; g < nJMS; g++) free(JMG[g].mem); free(JMG); free(JMS); free(JMM);
        MGrp *G = jb_calloc(sizeof(MGrp) * ns); int n = 0;
        for (int i = 0; i < nb; i++) if (st[i]) { M3 *m = B[i]->m3; double c[3]; bodyC(B[i], c); for (int q = 0; q < 3; q++) { G[n].lo[q] = c[q] - m->bsize[q] / 2; G[n].hi[q] = c[q] + m->bsize[q] / 2; } G[n].key = mgKey(m->be, m->bfricSet ? m->bfric : -1, m->bfricSet); if (G[n].key < 0) G[n].key = 1000 + i; G[n].mem = jb_alloc(sizeof(int)); G[n].mem[0] = i; G[n].nm = 1; n++; }
        nJMS = mgMerge(G, n, 3); JMG = G; JMS = jb_calloc(sizeof(Obj) * nJMS); JMM = jb_calloc(sizeof(M3) * nJMS);
        for (int g = 0; g < nJMS; g++) {
            if (G[g].nm < 2) continue; Obj *f = B[G[g].mem[0]]; JMS[g] = *f; JMS[g].hits = NULL; JMM[g] = *f->m3; JMS[g].m3 = &JMM[g];
            char nm[32]; snprintf(nm, sizeof nm, "\x01jm%d", g); JMS[g].id = jb_in(nm);
            for (int q = 0; q < 3; q++) { JMM[g].bsize[q] = G[g].hi[q] - G[g].lo[q]; JMM[g].boff[q] = 0; JMM[g].rot[q] = 0; JMM[g].bvel[q] = 0; }
            JMS[g].pos[0] = (G[g].lo[0] + G[g].hi[0]) / 2; JMS[g].pos[1] = (G[g].lo[1] + G[g].hi[1]) / 2; JMM[g].z = (G[g].lo[2] + G[g].hi[2]) / 2; JMM[g].banch = 1;
        }
    }
    JMO = jb_realloc(JMO, sizeof(Obj *) * (nb + nJMS)); int k = 0;
    char *grouped = jb_calloc(nb ? nb : 1); for (int g = 0; g < nJMS; g++) if (JMG[g].nm >= 2) for (int q = 0; q < JMG[g].nm; q++) if (JMG[g].mem[q] < nb) grouped[JMG[g].mem[q]] = 1;
    for (int i = 0; i < nb; i++) if (!grouped[i]) JMO[k++] = B[i];
    for (int g = 0; g < nJMS; g++) if (JMG[g].nm >= 2) JMO[k++] = &JMS[g];
    free(grouped); free(st); *out = JMO; return k;
}
static void jookUnmerge(Obj **B, int nb) {   /* 큰 상자와 부딪힌 몸: 상대를 가장 가까운 원래 상자로 */
    for (int i = 0; i < nb; i++) {   /* collidedObjId 목록: 합친 상자 → 접점에 가장 가까운 원래 상자 (그 상자에도 이 몸을) */
        Obj *o = B[i]; Hits *H = o->hits; if (o->m3->bcolN != boxN || !H || H->n != boxN) continue;
        for (int q = H->k - 1; q >= 0; q--) {
            if (H->h[q].id[0] != '\x01') continue; int g = atoi(H->h[q].id + 3); double w[3] = {o->pos[0] + H->h[q].p[0], o->pos[1] + H->h[q].p[1], o->m3->z + H->h[q].p[2]}, best = 1e300; Obj *bo = NULL;
            hitDel(H, q); if (g < 0 || g >= nJMS) continue;
            for (int r = 0; r < JMG[g].nm; r++) {
                int j = JMG[g].mem[r]; if (j >= nb) continue; Obj *t = B[j]; double tc[3], d2 = 0; bodyC(t, tc);
                for (int a = 0; a < 3; a++) { double e = fabs(w[a] - tc[a]) - t->m3->bsize[a] / 2; if (e > 0) d2 += e * e; }
                if (d2 < best) { best = d2; bo = t; }
            }
            if (bo) hitPair3(o, bo, w);
        }
    }
    for (int i = 0; i < nb; i++) {
        M3 *m = B[i]->m3; if (m->bcolN != boxN || !m->bcolWith || m->bcolWith[0] != '\x01') continue;
        int g = atoi(m->bcolWith + 3); if (g < 0 || g >= nJMS) continue;
        double c[3], best = 1e300; Obj *bo = NULL; bodyC(B[i], c);
        for (int q = 0; q < JMG[g].nm; q++) {
            int j = JMG[g].mem[q]; if (j >= nb) continue; Obj *t = B[j]; double tc[3], d2 = 0; bodyC(t, tc);
            for (int a = 0; a < 3; a++) { double h = t->m3->bsize[a] / 2, e = fabs(c[a] - tc[a]) - h; if (e > 0) d2 += e * e; }
            if (d2 < best) { best = d2; bo = t; }
        }
        if (bo) { m->bcolWith = bo->id; bo->m3->bcolN = boxN; bo->m3->bcolWith = B[i]->id; }
    }
}
static int segBox(const double *a, const double *b, const double *c, const double *hf) {   /* 선분 a → b 가 축 상자 (가운데 c · 반 크기 hf) 를 지남 (끝 2% 는 뺌) */
    double t0 = 0.0, t1 = 0.98;
    for (int k = 0; k < 3; k++) { double d = b[k] - a[k], lo = c[k] - hf[k], hi = c[k] + hf[k];
        if (fabs(d) < 1e-12) { if (a[k] < lo || a[k] > hi) return 0; continue; }
        double u = (lo - a[k]) / d, v = (hi - a[k]) / d; if (u > v) { double t = u; u = v; v = t; } if (u > t0) t0 = u; if (v < t1) t1 = v; if (t0 > t1) return 0; }
    return t0 > 1e-6;   /* 눈이 상자 안이면 가리지 않은 것으로 */
}
static void jookHidden(Obj **B, int nb) {   /* (0.10.1) jook.setOccludedStatic: 눈 → 몸 가운데 · 윗면이 둘 다 정적 상자 (벽) 나 지형에 막히면 가린 몸 (프레임마다 한 번) */
    static double (*SB)[6]; static int capS; int ns = 0;
    for (int i = 0; i < nb; i++) { Obj *o = B[i]; if (o->m3->body != 1 || bodyInvM(o) != 0 || o->m3->btrig) continue; if (ns == capS) { capS = capS ? capS * 2 : 32; SB = jb_realloc(SB, sizeof *SB * capS); } rwBodyBox(o, SB[ns], SB[ns] + 3); ns++; }
    for (int i = 0; i < nb; i++) {
        Obj *o = B[i]; M3 *m = o->m3; m->bhid = 0; if (bodyInvM(o) == 0 || m->btrig || m->gpar) continue;
        double c[3], hf[3]; rwBodyBox(o, c, hf); double tp[3] = {c[0], c[1] + hf[1], c[2]}; const double *P2[2] = {c, tp}; int hid = 1;
        for (int q = 0; q < 2 && hid; q++) {
            int blk = 0; for (int s = 0; s < ns && !blk; s++) blk = segBox(CAM3.eye, P2[q], SB[s], SB[s] + 3);
            int inC = nCAVES && (cave_in(CAM3.eye[0], CAM3.eye[1], CAM3.eye[2]) || cave_in(P2[q][0], P2[q][1], P2[q][2]));   /* (0.10.1) 동굴 안: 지형 높이 대신 동굴 바위로 */
            for (int t = 0; t < nTERS && !blk && !inC; t++) { Terra *T = TERS[t]; if (T->o && !T->o->dead && live(T->o)) blk = ter_occluded(T, CAM3.eye, P2[q]); }
            if (!blk && inC) blk = cave_blocked(CAM3.eye, P2[q]);
            hid = blk;
        }
        m->bhid = (char)hid;
    }
}
static void boxStep(void) {
    if (!boxOn) return;
    double now = perf_now(), dt = (now - boxLast) / 1000, rdt = dt; boxLast = now; if (dt > 0.05) dt = 0.05; if (dt <= 0) return;
    Obj **B = NULL; int nb = 0, cap = 0; static Obj **GS; static int nGS, capGS; nGS = 0;
    static BCt *CT; static int capC; static Obj **PL; static int nPL, capPL; nPL = 0;
    static Obj **BC; static int nBC, capBC; static unsigned bcGen;   /* (0.10.1) 몸이 있는 오브젝트 목록 — 오브젝트 · 명령이 그대로면 다시 훑지 않음 */
    if (bcGen != OBJ_GEN) { nBC = 0; FOR_OBJ(o) if (o->kind == OK_M3D && o->m3 && o->m3->body) { if (nBC == capBC) { capBC = capBC ? capBC * 2 : 64; BC = jb_realloc(BC, sizeof(Obj *) * capBC); } BC[nBC++] = o; } bcGen = OBJ_GEN; }
    for (int bi = 0; bi < nBC; bi++) { Obj *o = BC[bi]; if (o->dead || !o->m3 || !o->m3->body || !live(o)) continue;
        if (o->m3->body == 4) { if (o->m3->poly) { if (nPL == capPL) { capPL = capPL ? capPL * 2 : 32; PL = jb_realloc(PL, sizeof(Obj *) * capPL); } polyUpd(o); PL[nPL++] = o; } continue; }   /* (0.10.1) 폴리곤 몸 (움직이지 않음) */
        if (o->m3->body == 3) { if (!o->m3->gpar && o->m3->grp) { if (nGS == capGS) { capGS = capGS ? capGS * 2 : 8; GS = jb_realloc(GS, sizeof(Obj *) * capGS); } GS[nGS++] = o; } continue; }   /* 묶음 (맨 위만 움직임) */
        if (nb == cap) { cap = cap ? cap * 2 : 32; B = jb_realloc(B, sizeof(Obj *) * cap); } B[nb++] = o;
    }
    for (int i = 0; i < nGS; i++) {   /* 코드가 묶음의 자리 · 돌림을 바꿨을 수 있음 · 회전 물리 켜고 끔 */
        M3 *m = GS[i]->m3; if (m->brot != JOOK_ROT) { m->brot = JOOK_ROT; if (!JOOK_ROT) m->bw[0] = m->bw[1] = m->bw[2] = 0; }
        grpSync(GS[i]);
    }
    for (int i = 0; i < nb; i++) {   /* setAnchorObj: 지난 프레임부터 코드가 옮긴 만큼이 빠르기 (2 보다 크게 뛰면 순간 이동 · 0) */
        M3 *m = B[i]->m3; if (!m->bkin) continue; double c[3]; bodyC(B[i], c);
        if (m->bkv) { double d[3] = {c[0] - m->bkp[0], c[1] - m->bkp[1], c[2] - m->bkp[2]}; int tp = dot3g(d, d) > 4; for (int a = 0; a < 3; a++) m->bvel[a] = tp ? 0 : d[a] / rdt; }
        memcpy(m->bkp, c, sizeof c); m->bkv = 1;
    }
    if (nRW && !ARCADE) { double *gs = nGS ? (grpVelOut(B, nb), grpSnap(B, nb)) : NULL; rwBodies3(B, nb, dt); grpTake(B, nb, gs); }   /* 구역 바람 (sf.setWind 여섯 칸) */
    for (int i = 0; i < nb; i++) {   /* 회전 물리 (jook.enableColRot) 를 켜고 끈 것을 몸마다 맞춤: 켜면 상자가 모델의 돌림을 따름 (붙은 간격도 모델 좌표로) */
        M3 *m = B[i]->m3; if (m->brot == JOOK_ROT) continue;
        double R[9], l[3]; rotMat(m->rot, R);
        if (JOOK_ROT) mvRT(R, m->boff, l); else { mvR(R, m->boff, l); m->bw[0] = m->bw[1] = m->bw[2] = 0; }
        memcpy(m->boff, l, sizeof l); m->brot = JOOK_ROT;
    }
    int wk = wakAny(B, nb), sub = (int)ceil(dt * (wk ? 480 : 240)); if (sub < 1) sub = 1; if (sub > (wk ? 24 : 12)) sub = wk ? 24 : 12; double h = dt / sub; int moved = 0;
    boxN++; if (wk) wakPre(B, nb);
    for (int s = 0; s < sub; s++) {
        for (int i = 0; i < nGS; i++) {   /* 묶음: 중력 (중력을 받는 부분의 질량 몫) · 옮기기 · 돌리기 */
            Obj *g = GS[i]; M3 *m = g->m3; if (bodyInvM(g) == 0) continue;
            m->bvel[1] -= BOX_G * boxGrav * h * m->grp->gf;
            if (m->bvel[0] != 0 || m->bvel[1] != 0 || m->bvel[2] != 0) { double d[3] = {m->bvel[0] * h, m->bvel[1] * h, m->bvel[2] * h}; grpMove(g, d); moved = 1; }
            if (m->brot && (m->bw[0] != 0 || m->bw[1] != 0 || m->bw[2] != 0)) { grpSpin(g, h); moved = 1; }
        }
        for (int i = 0; i < nb; i++) {
            M3 *m = B[i]->m3; if (m->gpar || m->btrig || bodyInvM(B[i]) == 0 || sbOf(B[i])) continue;
            if (m->bgrav) m->bvel[1] -= BOX_G * boxGrav * h;
            if (m->bvel[0] != 0 || m->bvel[1] != 0 || m->bvel[2] != 0) { double d[3] = {m->bvel[0] * h, m->bvel[1] * h, m->bvel[2] * h}; bodyMove(B[i], d); moved = 1; }
            if (m->brot && (m->bw[0] != 0 || m->bw[1] != 0 || m->bw[2] != 0)) { bodySpin(B[i], h); moved = 1; }
        }
        int nc = 0; Obj **P; int np = jookMerged(B, nb, &P);   /* 붙은 정적 상자는 큰 상자 하나로 */
        if (JOOK_HID && s == 0) jookHidden(B, nb);
        char *fix = jb_alloc(np ? np : 1); for (int i = 0; i < np; i++) fix[i] = P[i]->m3->btrig || sbOf(P[i]) ? 2 : bodyInvM(P[i]) == 0;
        static Obj **TG; static int capTG; if (nGS) { if (np > capTG) { capTG = np; TG = jb_realloc(TG, sizeof(Obj *) * np); } for (int i = 0; i < np; i++) TG[i] = P[i]->m3->gpar ? grpTop(P[i]) : NULL; }
        for (int i = 0; i < np; i++) for (int j = i + 1; j < np; j++) {
            if (fix[i] == 2 || fix[j] == 2 || (fix[i] && fix[j])) continue;
            if (JOOK_HID && !fix[i] && !fix[j] && (P[i]->m3->bhid || P[j]->m3->bhid)) continue;   /* 가려진 몸: 움직이는 몸끼리는 계산 안 함 */
            if (nGS && TG[i] && TG[i] == TG[j]) continue;   /* 같은 묶음의 부분끼리는 부딪히지 않음 */
            if (P[i]->m3->brot || P[j]->m3->brot) { if (nc == capC) { capC = capC ? capC * 2 : 16; CT = jb_realloc(CT, sizeof(BCt) * capC); } if (bodyPrep(&CT[nc], P[i], P[j], h)) nc++; }
            else bodyResolve(P[i], P[j], h);
        }
        if (nTERS) for (int i = 0; i < np; i++) {   /* (0.10.1) Terra 지형 */
            if (fix[i]) continue;
            for (int t = 0; t < nTERS; t++) {
                Terra *T = TERS[t]; if (!T->o || T->o->dead || !live(T->o)) continue;
                if (nc == capC) { capC = capC ? capC * 2 : 16; CT = jb_realloc(CT, sizeof(BCt) * capC); }
                if (terPrep(&CT[nc], P[i], T, h)) nc++;
            }
        }
        if (nPL) for (int i = 0; i < np; i++) {   /* (0.10.1) 폴리곤 몸 */
            if (fix[i]) continue;
            for (int t = 0; t < nPL; t++) {
                if (PL[t]->m3->btrig) continue;
                if (nc == capC) { capC = capC ? capC * 2 : 16; CT = jb_realloc(CT, sizeof(BCt) * capC); }
                if (polyPrep(&CT[nc], P[i], PL[t], h)) nc++;
            }
        }
        free(fix);
        for (int it = 0; it < 12 && nc; it++) for (int k = 0; k < nc; k++) bodySolve(&CT[k]);
        if (P != B) jookUnmerge(B, nb);
        if (wk) { wakSub(B, nb, h); moved = 1; }
        for (int i = 0; i < nb; i++) if (B[i]->m3->gpar && B[i]->m3->bcolN == boxN) { M3 *t = dm(B[i]); t->bcolN = boxN; t->bcolWith = B[i]->m3->bcolWith; if (!t->bfricSet) t->bfric = B[i]->m3->bfricSet ? B[i]->m3->bfric : 0.5; }   /* 묶음도 닿음 (isCollided · collidedObj) */
        for (int i = 0; i < nGS; i++) { M3 *m = GS[i]->m3; if (!m->brot || m->bcolN != boxN) continue; double k = exp(-4 * m->bfric * h); for (int a = 0; a < 3; a++) m->bw[a] *= k; }   /* 묶음의 구름 저항 (닿은 부분의 마찰) */
        for (int i = 0; i < nb; i++) {   /* 거의 멈춘 채 닿아 있는 몸: 남은 아주 작은 돌림을 없앰 (천천히 미끄러지며 도는 것 막음) */
            M3 *m = B[i]->m3; if (m->gpar || !m->brot || m->bcolN != boxN) continue;
            if (dot3g(m->bw, m->bw) < 0.02 * 0.02 && dot3g(m->bvel, m->bvel) < 0.03 * 0.03 && 0) m->bw[0] = m->bw[1] = m->bw[2] = 0;
            { double mu = m->bfricSet ? m->bfric : 0.5, k = exp(-4 * mu * h); for (int a = 0; a < 3; a++) m->bw[a] *= k; }   /* 점성 (구름 저항): 닿아 있으면 돌림이 마찰만큼 서서히 줆 (공 · 상자가 끝없이 구르지 않음) */
        }
    }
    if (wk) wakSync(B, nb);
    for (int i = 0; i < nb; i++) {   /* 트리거 */
        M3 *m = B[i]->m3; if (!m->btrig) continue;
        const char *hit = NULL; for (int j = 0; j < nb; j++) if (j != i && !B[j]->m3->btrig && bodyOverlapAABB(B[i], B[j])) { hit = B[j]->id; break; }
        if (hit) { m->bisTrig = 1; m->btrigId = hit; } else if (!m->bhold) { m->bisTrig = 0; m->btrigId = ""; }
    }
    for (int t = 0; t < nPL; t++) {   /* (0.10.1) 폴리곤 트리거: 실제 모양과 겹치는 몸 */
        M3 *m = PL[t]->m3; if (!m->btrig) continue;
        const char *hit = NULL; for (int j = 0; j < nb && !hit; j++) { double n3[3], dp, pp[16][3], pq[16]; if (!B[j]->m3->btrig && polyHit(B[j], PL[t], n3, &dp, pp, pq)) hit = B[j]->id; }
        if (hit) { m->bisTrig = 1; m->btrigId = hit; } else if (!m->bhold) { m->bisTrig = 0; m->btrigId = ""; }
    }
    if (nGS) grpVelOut(B, nb);   /* 부분의 Xvel 등 = 묶음에서 그 자리의 속도 */
    if (nFLS || nGSS) {
        double *gs = nGS ? grpSnap(B, nb) : NULL;
        if (nFLS) { fluStep(B, nb, dt); moved = 1; }   /* Fluwery 액체 */
        if (nGSS) gasStep(3, B, nb, dt);   /* SteamFunk 3D 기체 */
        if (gs) { grpTake(B, nb, gs); grpVelOut(B, nb); }
    }
    free(B); if (moved) redraw();
}
static Obj *bodyOf(Node *c, Env *env) {
    Obj *o = objOf(idArg(c, 0, env), c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    if (o->kind != OK_M3D || !o->m3 || !o->m3->body) RT(c, "'%s' 에 jook 몸이 없습니다 (jook.setBox · setBall 로 먼저 붙이십시오)", o->id);
    return o;
}
static Obj *bodyPut(Node *c, Env *env, const char *id, const double *ctr) {
    if (!*id) RT(c, "id 가 비어 있습니다");
    Obj *o = obj_get(id); if (o && o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
    if (o && o->kind != OK_M3D) RT(c, "'%s' 은(는) 3D 모델이 아닙니다 (jook 는 obJector 의 3D 모델에 붙음)", id);
    if (o && o->m3 && o->m3->body == 3) RT(c, "'%s' 은(는) 묶음입니다 — 상자 · 공은 부분에 붙입니다", id);
    if (!o) { camName(id, c); o = obj_new(jb_in(id), OK_M3D); o->m3 = jb_calloc(sizeof(M3)); o->pos[0] = ctr[0]; o->pos[1] = ctr[1]; o->m3->z = ctr[2]; o->scale[0] = o->scale[1] = 1; o->m3->sz = 1; obj_set(o); born(o, c); }
    M3 *m = o->m3; m->boff[0] = ctr[0] - o->pos[0]; m->boff[1] = ctr[1] - o->pos[1]; m->boff[2] = ctr[2] - m->z;
    if (m->body == 4) { jp_free(m->poly); m->poly = NULL; m->banch = 0; }   /* 폴리곤 몸 → 상자 · 공 */
    if (!boxOn) { boxOn = 1; boxLast = perf_now(); }
    (void)env; return o;
}
static int boxCall(Node *c, Env *env, const char *n) {
    if (IS("setArcadePhysics")) { ARCADE = 1; return S_OK; }
    if (IS("setOccludedStatic")) { JOOK_HID = evn(c->args.v[0], env) != 0; if (!JOOK_HID) FOR_OBJ(o) if (o->kind == OK_M3D && o->m3) o->m3->bhid = 0; return S_OK; }   /* (0.10.1) 카메라에서 벽 · 지형에 가린 움직이는 몸은 정적 콜라이더와만 부딪힘 (움직이는 몸끼리는 건너뜀 · 처음 켬) */   /* 유체 · 부피 · 바람 · 파열이 콜라이더에 주는 힘을 끔 (프로그램 전체) */
    if (IS("setGravity")) { boxGrav = numArg(c->args.v[0], env); return S_OK; }
    if (IS("enableColRot")) { JOOK_ROT = evn(c->args.v[0], env) != 0; return S_OK; }   /* 모든 jook 몸의 회전 물리 켜기 · 끄기 (처음 끔) */
    if (IS("setBoxVisible")) { BOX_VIS = evn(c->args.v[0], env) != 0; redraw(); return S_OK; }
    needObj(c);
    if (IS("setBox") || IS("setTrigger")) {
        double p[3], sz[3]; mat13(c->args.v[0], env, p); mat13(c->args.v[1], env, sz);
        for (int q = 0; q < 3; q++) if (!(sz[q] > 0)) RT(c->args.v[1], "크기는 0 보다 커야 합니다");
        Obj *o = bodyPut(c, env, idArg(c, 2, env), p); M3 *m = o->m3;
        m->body = 1; memcpy(m->bsize, sz, sizeof sz);
        if (IS("setTrigger") && m->gpar) RT(c, "'%s' 은(는) 묶음 '%s' 의 부분이라 트리거로 바꿀 수 없습니다", o->id, m->gpar->id);
        if (IS("setTrigger")) { m->btrig = 1; m->bhold = evn(c->args.v[3], env) != 0; m->bisTrig = 0; m->btrigId = ""; }
        else { double e = numArg(c->args.v[3], env); if (!(e >= 0 && e <= 1)) RT(c->args.v[3], "탄성계수는 0 ~ 1 입니다"); m->be = e; m->bgrav = evn(c->args.v[4], env) != 0; m->btrig = 0; }
        if (m->gpar) grpCalcUp(o);
        redraw(); return S_OK;
    }
    if (IS("setBall")) {
        double p[3]; mat13(c->args.v[0], env, p); double r = numArg(c->args.v[1], env); if (!(r > 0)) RT(c->args.v[1], "반지름은 0 보다 커야 합니다");
        Obj *o = bodyPut(c, env, idArg(c, 2, env), p); M3 *m = o->m3;
        double e = numArg(c->args.v[3], env); if (!(e >= 0 && e <= 1)) RT(c->args.v[3], "탄성계수는 0 ~ 1 입니다");
        m->body = 2; m->brad = r; m->be = e; m->bgrav = evn(c->args.v[4], env) != 0; m->btrig = 0; if (m->gpar) grpCalcUp(o); redraw(); return S_OK;
    }
    if (IS("setMaterial")) { matSet(c, env); return S_OK; }
    if (IS("setPolygon") || IS("setPolyTrigger")) {   /* (0.10.1) jook.setPolygon("id", "hull" | "mesh") — 모델 모양 그대로의 움직이지 않는 몸 · setPolyTrigger = 닿음만 알림 */
        const char *id = idArg(c, 0, env); Obj *o = obj_get(id); if (o && o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
        if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->model || o->ter || o->gas || o->m3->grp || !o->m3->model->nv) RT(c->args.v[0], "'%s' 은(는) 모양이 있는 3D 모델이 아닙니다 (폴리곤 몸은 모델의 꼭짓점 · 삼각형으로 만듦)", id);
        if (o->m3->gpar) RT(c->args.v[0], "'%s' 은(는) 묶음 '%s' 의 부분이라 폴리곤 몸으로 바꿀 수 없습니다 (폴리곤 몸은 움직이지 않음)", o->id, o->m3->gpar->id);
        if (o->soft) RT(c->args.v[0], "'%s' 은(는) 말랑한 몸 (wakppuBall) 이라 폴리곤 몸으로 바꿀 수 없습니다", o->id);
        char *k = strArg(c->args.v[1], env); int mode = !strcmp(k, "hull") ? 3 : !strcmp(k, "mesh") ? 4 : 0; free(k);
        if (!mode) RT(c->args.v[1], "모양은 \"hull\" (볼록 껍질 · 사실화) 또는 \"mesh\" (삼각형 그대로 · 극사실화) 입니다");
        gfx_poly_set(o, mode); M3 *m = o->m3;
        if (IS("setPolyTrigger")) { m->btrig = 1; m->bhold = evn(c->args.v[2], env) != 0; m->bisTrig = 0; m->btrigId = ""; } else m->btrig = 0;
        redraw(); return S_OK;
    }
    if (IS("setObjMaterialAs") && membOf(jb_in(idArg(c, 0, env)))) { membMat(c, env); return S_OK; }   /* 고무막: setAdvMate (촘촘함 · 연결부 수 · 장력 한계) */
    if (IS("setObjMaterialAs") && fluOf(jb_in(idArg(c, 0, env)))) { fluMat(c, env); return S_OK; }   /* Fluwery 액체: 밀도 · 점성 · 표면장력 */
    if (IS("groupizeObj")) {   /* (0.9.6b) jook.groupizeObj("a", "b", …) as ("묶음") — 한 몸 (복합 강체) 으로 */
        const char *gid = c->asName ? jb_in(c->asName) : NULL;
        if (!gid || !*gid) RT(c, "groupizeObj 는 묶음 id 를 as (\"id\") 로 정합니다 (예: jook.groupizeObj(\"a\", \"b\") as (\"car\");)");
        if (obj_get(gid)) RT(c, "id '%s' 은(는) 이미 있습니다 — 묶음 id 는 새 이름으로 씁니다", gid);
        int n = c->args.n; Obj **ch = jb_alloc(sizeof(Obj *) * (n ? n : 1));
        for (int i = 0; i < n; i++) {
            const char *id = idArg(c, i, env); Obj *o = obj_get(id); if (o && o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
            if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->body) { free(ch); RT(c->args.v[i], "'%s' 에 jook 몸이 없습니다 (jook.setBox · setBall 로 먼저 붙이거나, 묶음 id 를 씁니다)", id); }
            if (o->m3->gpar) { free(ch); RT(c->args.v[i], "'%s' 은(는) 이미 묶음 '%s' 에 들어 있습니다 (먼저 jook.separateObj(\"%s\");)", o->id, o->m3->gpar->id, o->m3->gpar->id); }
            if (o->m3->btrig) { free(ch); RT(c->args.v[i], "'%s' 은(는) 트리거라 묶을 수 없습니다", o->id); }
            if (o->m3->bkin) { free(ch); RT(c->args.v[i], "'%s' 은(는) setAnchorObj 로 코드가 움직이는 몸이라 묶을 수 없습니다", o->id); }
            if (o->soft) { free(ch); RT(c->args.v[i], "'%s' 은(는) 말랑한 몸 (wakppuBall) 이라 묶을 수 없습니다", o->id); }
            for (int j = 0; j < i; j++) if (ch[j] == o) { free(ch); RT(c->args.v[i], "'%s' 이(가) 두 번 있습니다", o->id); }
            ch[i] = o;
        }
        grpMake(c, gid, ch, n); return S_OK;
    }
    if (IS("separateObj")) {   /* (0.9.6b) 묶음 풀기 — 한 겹만 (하위 묶음은 남음) */
        const char *id = idArg(c, 0, env); Obj *g = obj_get(id);
        if (!g || g->kind != OK_M3D || !g->m3 || g->m3->body != 3 || !g->m3->grp) RT(c->args.v[0], "'%s' 은(는) 묶음이 아닙니다 (jook.groupizeObj(…) as (\"id\"); 로 만든 것만 풂)", id);
        grpSplit(g); obj_delete(g->id); redraw(); return S_OK;
    }
    Obj *o = bodyOf(c, env); M3 *m = o->m3;
    if (m->gpar && (IS("setVelocity") || IS("setSpin") || IS("setVelocityX") || IS("setVelocityY") || IS("setVelocityZ") || IS("push") || IS("setAnchor"))) { o = grpTop(o); m = o->m3; }   /* 묶인 부분: 묶음 전체를 */
    if (m->body == 3) {
        JGrp *G = m->grp;
        if (IS("setFriction")) { double f = numArg(c->args.v[1], env); if (!(f >= 0)) RT(c->args.v[1], "마찰계수는 0 이상입니다 (0 = 미끄러움)"); grpFric(o, f); return S_OK; }
        if (IS("setAnchor")) { G->uanch = evn(c->args.v[1], env) != 0; grpCalc(o); grpCalcUp(o); if (m->banch) m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0; return S_OK; }
        if (!IS("setVelocity") && !IS("setSpin") && !IS("setVelocityX") && !IS("setVelocityY") && !IS("setVelocityZ") && !IS("push"))
            RT(c, "묶음 '%s' 에는 %s 를 쓸 수 없습니다 — 부분마다 쓰거나 jook.separateObj 로 푼 뒤 씁니다 (묶음에는 setVelocity · setSpin · push · setAnchor · setFriction)", o->id, c->name);
    }
    if (m->gpar && (IS("setAnchorObj"))) RT(c, "'%s' 은(는) 묶음 '%s' 의 부분이라 setAnchorObj 를 쓸 수 없습니다", o->id, m->gpar->id);
    if (IS("setObjMaterialAs")) { PhysMat *t = matOf(c, env, 1);
        if (t->adv && t->acon && t->acon != 6 && t->acon != 18 && t->acon != 26) RT(c->args.v[1], "말랑한 몸의 연결부 수는 6 · 18 · 26 입니다 (머티리얼 '%s' 은(는) %d 입니다 — 4 · 8 은 고무막용)", t->id, t->acon); if (m->gpar && t->adv) RT(c->args.v[1], "'%s' 은(는) 묶음 '%s' 의 부분이라 말랑한 머티리얼을 입힐 수 없습니다", o->id, m->gpar->id); m->bfric = t->f; m->bfricSet = 1; m->bdens = t->d; m->bmass = 0; m->be = t->e; softAttach(o, t); if (m->gpar) grpCalcUp(o); return S_OK; }
    if (IS("setCenter") || IS("setMassCenter")) {   /* 무게 중심 (몸 가운데 기준 · 모델을 돌리기 전 좌표) — 회전 물리는 jook.enableColRot(true) 로 켬 */
        double v[3]; mat13(c->args.v[1], env, v);
        memcpy(m->bcom, v, sizeof v); if (m->gpar) grpCalcUp(o); return S_OK;
    }
    if (IS("setVelocity")) { mat13(c->args.v[1], env, m->bvel); return S_OK; }
    if (IS("setSpin")) { double w[3]; mat13(c->args.v[1], env, w); for (int q = 0; q < 3; q++) m->bw[q] = w[q] * D2R; return S_OK; }   /* 각속도 (도/초 · 세계 축) — 회전 물리가 켜진 몸만 돎 */
    if (IS("setVelocityX") || IS("setVelocityY") || IS("setVelocityZ")) { double v = numArg(c->args.v[1], env); if (!isfinite(v)) RT(c->args.v[1], "속도가 수가 아닙니다"); m->bvel[n[11] - 'X'] = v; return S_OK; }
    if (IS("push")) { double J[3]; mat13(c->args.v[1], env, J); double im = bodyInvM(o); for (int q = 0; q < 3; q++) m->bvel[q] += J[q] * im; return S_OK; }   /* 충격량 (질량 × 속도) — 무거우면 덜 움직임 */
    if (IS("setFriction")) { double f = numArg(c->args.v[1], env); if (!(f >= 0)) RT(c->args.v[1], "마찰계수는 0 이상입니다 (0 = 미끄러움)"); m->bfric = f; m->bfricSet = 1; return S_OK; }
    if (IS("setMass")) { double ms = numArg(c->args.v[1], env); if (!(ms > 0)) RT(c->args.v[1], "질량은 0 보다 커야 합니다"); m->bmass = ms; { SB *b = sbOf(o); if (b) b->im = bodyInvM(o) * b->np; } if (m->gpar) grpCalcUp(o); return S_OK; }   /* 이미 소프트바디면 입자 질량도 (setSoftBody 다음에 불러도) */
    if (IS("setAnchorObj")) { int on = evn(c->args.v[1], env) != 0; if (on && !m->bkin) { m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0; m->bkv = 0; } m->bkin = on; return S_OK; }   /* 물리가 움직이지 않음 · 코드 (setModelPos · moveEase) 로 옮긴 빠르기로 다른 몸을 밂 · 끄면 그 빠르기로 날아감 */
    if (IS("setAnchor")) { m->banch = evn(c->args.v[1], env) != 0; if (m->banch) m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0; return S_OK; }
    return S_OK;
}
/* ---------- (0.9.6b) Emulator 편집 채널 — emu.c 가 제어 파일의 cmd 를 GIL 안에서 넘김 · 답은 글 (탭으로 나눈 줄)
 *   pick X Y          창 픽셀 (X, Y) 의 가장 앞 오브젝트 → "ok\t부분\t묶음\t위 묶음…" (없으면 "ok")
 *   info id · list    "id\t종류 (3d · 2d · group)\tx\ty\tz\tsx\tsy\tsz\trx\try\trz\t파일\t줄\t든 묶음\t피벗 있음 (0 · 1)\t피벗 x y z" (list = 면 · 카메라 · 내부 것을 뺀 모두)
 *   set id pos|scale|rot|cm|cml x y z    실행 중에만 바꿈 (cm = 피벗 세계 좌표 · cml = setCenter 값) (코드는 그대로) · 묶음 · 부분은 서로 맞춤
 *   cam on ex ey ez ax ay az [fov] · cam off · cam get    자유 시점 (게임 카메라 대신 그림 · 게임 코드의 카메라는 그대로 둠)
 *   outline [id] · collider on|off
 *   shot 파일 → 지금 화면을 PNG · BMP 로 (시험 · 예시)
 *   edit on|off · tool move|scale|rot|pivot · sel [id] (= outline) · state → "ok\t편집\t도구\t고른 것\t바뀐 횟수\t자유 시점"
 *   model id → ModelList 로 넘길 모델 (node · face 줄 · emuModel)
 *   gizmo → 손잡이 가운데 · 축 끝 (창 픽셀)
 *   mouse down|move|up|rdown|rup|mdown|mup X Y · mouse wheel D — 편집 모드의 마우스와 같은 길 (시험 · render.c rd_emu_mouse) */
int EMU_CAM_ON, EMU_FREE; Cam3 EMU_CAM; const char *EMU_OUTLINE; int EMU_EDIT, EMU_TOOL, EMU_SEQ;
/* (0.9.7a) 오버레이 (게임 화면 우클릭) · 다중 선택 (가운데 클릭) · 발광 (오브젝트 창) — render.c 가 그림
 *   ovl on|off · msel [id…] (바꿈) · msel+ id (넣거나 뺌) · glow [id…] (그 오브젝트 + 하위 · 빈 것 = 끔) · mlreq = ModelList 열기 요청 횟수 (오버레이 단추) */
int EMU_OVL, EMU_MLREQ, EMU_EDITP, EMU_PREVTOOL, EMU_NMSEL, EMU_NGLOW; const char *EMU_MSEL[32], *EMU_GLOW[32];   /* EDIT = 편집 모드 (마우스 · 키를 게임 대신 손잡이로) · TOOL 0 옮기기 1 크기 2 돌리기 · SEQ = 바뀐 횟수 (플러그인이 다시 읽음) */
static void emuInfo(Obj *o, char *out, int cap) {
    const char *k = o->kind == OK_M3D ? (o->m3 && o->m3->grp ? "group" : "3d") : "2d";
    double z = o->m3 ? o->m3->z : 0, sz = o->m3 ? o->m3->sz : 1, r[3] = {0, 0, o->kind == OK_M3D ? 0 : o->angle};
    if (o->m3) memcpy(r, o->m3->rot, sizeof r);
    double cm[3] = {0, 0, 0}; int hb = o->m3 ? (o->m3->body == 1 || o->m3->body == 2) && !o->m3->grp : o->hasCol;   /* 피벗 (몸 · 콜라이더 기준 · 돌리기 전) */
    if (o->m3) memcpy(cm, o->m3->bcom, sizeof cm); else { cm[0] = o->cCom[0]; cm[1] = o->cCom[1]; }
    snprintf(out, cap, "%s\t%s\t%g\t%g\t%g\t%g\t%g\t%g\t%g\t%g\t%g\t%s\t%d\t%s\t%d\t%g\t%g\t%g", o->id, k, o->pos[0], o->pos[1], z, o->scale[0], o->scale[1], sz, r[0], r[1], r[2],
        o->srcFile ? o->srcFile : "", o->srcLine, o->m3 && o->m3->gpar ? o->m3->gpar->id : "", hb, cm[0], cm[1], cm[2]);
}
static int emuListed(Obj *o) { return !o->dead && o->kind != OK_F3D && !o->cam && o->id[0] != '\x01' && o->kind != OK_NONE; }
/* ModelList 줄: node	id	종류	위 묶음	x y z	rx ry rz	sx sy sz	색	몸 (0 없음 1 상자 2 공 3 묶음)	몸 크기 x y z	반지름	몸 어긋남 x y z
 *              face	주인 id	번호	면 id	색	텍스쳐 경로 (세계 좌표 · 종류 = group · cube · sphere · plane · model:이름) */
static void emuModel(Obj *o, Obj *par, char *out, int cap, int *L) {
    M3 *m = o->m3; if (*L >= cap - 600) return;
    const char *k = m->grp ? "group" : !m->model ? "none" : m->model->name ? m->model->name : "mesh"; int pre = m->model && m->model->name && strcmp(k, "cube") && strcmp(k, "sphere") && strcmp(k, "plane") && !m->grp;
    *L += snprintf(out + *L, cap - *L, "\nnode\t%s\t%s%s\t%s\t%g %g %g\t%g %g %g\t%g %g %g\t%s\t%d\t%g %g %g\t%g\t%g %g %g", o->id, pre ? "model:" : "", k, par ? par->id : "",
        o->pos[0], o->pos[1], m->z, m->rot[0], m->rot[1], m->rot[2], o->scale[0], o->scale[1], m->sz, o->color[0] ? o->color : "#ffffff", m->body, m->bsize[0], m->bsize[1], m->bsize[2], m->brad, m->boff[0], m->boff[1], m->boff[2]);
    for (int i = 0; i < m->nf && *L < cap - 400; i++) { Obj *f = obj_get(m->fids[i]); if (!f) continue;
        *L += snprintf(out + *L, cap - *L, "\nface\t%s\t%d\t%s\t%s\t%s", o->id, i + 1, f->id, f->color[0] ? f->color : (m->model && i < m->model->np ? m->model->p[i].color : ""), f->hasTex && f->tex.path ? f->tex.path : ""); }
    if (m->grp) for (int i = 0; i < m->grp->n; i++) emuModel(m->grp->ch[i], o, out, cap, L);
}
static void emuBones(Obj *top, char *out, int cap, int *L);   /* (0.9.8) 그 모델 안의 뼈 (kef.setBone) — bone 줄 */
void gfx_emu_cmd(const char *cmd, char *out, int cap) {
    OBJ_GEN++;
    char w[8][128]; int n = 0; const char *p = cmd;
    while (*p && n < 8) { while (*p == ' ') p++; if (!*p) break; int L = 0; while (*p && *p != ' ' && L < 127) w[n][L++] = *p++; w[n][L] = 0; while (*p && *p != ' ') p++; n++; }
    out[0] = 0; if (!n) { snprintf(out, cap, "err 빈 명령"); return; }
    if (!strcmp(w[0], "pick") && n >= 3) {
        double ux, uy, wx, wy; rd_to_units(atoi(w[1]), atoi(w[2]), &ux, &uy); toW(ux, uy, &wx, &wy);
        Obj *hit = NULL;
        if (gfx_oje()) { double x = ux, y = uy; Obj *m = NULL, *f = rd_pick3d(x, y, &m); hit = m ? m : f; }
        if (!hit) { DrawList dl; gfx_draw_list(&dl); for (int i = dl.n - 1; i >= 0 && !hit; i--) { Obj *o = dl.v[i]; if (o->kind >= OK_M3D || o->kind == OK_NONE) continue; double ax = wx, ay = wy; if (o->ui) { ax = ux; ay = uy; } if (inObj(o, ax, ay)) hit = o; } }
        int L = snprintf(out, cap, "ok");
        for (Obj *o = hit; o && L < cap - 1; o = o->m3 ? o->m3->gpar : NULL) L += snprintf(out + L, cap - L, "\t%s", o->id);
        return;
    }
    if (!strcmp(w[0], "info") && n >= 2) { Obj *o = obj_get(jb_in(w[1])); if (!o) { snprintf(out, cap, "err 없음"); return; } int L = snprintf(out, cap, "ok\n"); emuInfo(o, out + L, cap - L); return; }
    if (!strcmp(w[0], "list")) {
        int L = snprintf(out, cap, "ok");
        FOR_OBJ(o) { if (!emuListed(o) || L >= cap - 200) continue; out[L++] = '\n'; emuInfo(o, out + L, cap - L); L += (int)strlen(out + L); }
        return;
    }
    if (!strcmp(w[0], "set") && n >= 6) {
        Obj *o = obj_get(jb_in(w[1])); if (!o || o->dead) { snprintf(out, cap, "err '%s' 이(가) 없습니다", w[1]); return; }
        if (o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
        double v[3] = {atof(w[3]), atof(w[4]), atof(w[5])}; M3 *m = o->m3;
        double o0[9] = {o->pos[0], o->pos[1], m ? m->z : 0, m ? m->rot[0] : 0, m ? m->rot[1] : 0, m ? m->rot[2] : o->angle, o->scale[0], o->scale[1], m ? m->sz : 1};   /* (0.9.7a) 다중 선택: 바뀐 만큼을 나머지에도 */
        if (!strcmp(w[2], "pos")) {
            if (m && m->grp) { double d[3] = {v[0] - o->pos[0], v[1] - o->pos[1], v[2] - m->z}; grpMove(o, d); }
            else { o->pos[0] = v[0]; o->pos[1] = v[1]; if (m) m->z = v[2]; }
        } else if (!strcmp(w[2], "scale")) {
            if (m && m->grp) { snprintf(out, cap, "err 묶음은 크기를 바꿀 수 없습니다 (부분마다)"); return; }
            if (!(v[0] > 0 && v[1] > 0 && (!m || v[2] > 0))) { snprintf(out, cap, "err 크기는 0 보다 커야 합니다"); return; }
            if (m && m->body == 1) { double o3[3] = {o->scale[0], o->scale[1], m->sz}; for (int q = 0; q < 3; q++) if (o3[q] > 0) m->bsize[q] *= v[q] / o3[q]; }
            if (m && m->body == 2) { double k = fmax(v[0] / fmax(o->scale[0], 1e-9), fmax(v[1] / fmax(o->scale[1], 1e-9), v[2] / fmax(m->sz, 1e-9))); m->brad *= k; }
            o->scale[0] = v[0]; o->scale[1] = v[1]; if (m) m->sz = v[2];
        } else if (!strcmp(w[2], "rot")) {
            if (m) memcpy(m->rot, v, sizeof v); else o->angle = v[2];
            if (m && m->grp) grpSync(o);
        } else if (!strcmp(w[2], "cml")) {   /* 피벗 (몸 · 콜라이더 기준 · 돌리기 전 좌표 그대로 = setCenter 의 값) */
            if (m) { if (m->grp || m->body < 1 || m->body > 2) { snprintf(out, cap, "err 피벗은 jook 몸 (setBox · setBall) 이 있는 3D 오브젝트만"); return; } memcpy(m->bcom, v, sizeof v); if (m->gpar) grpCalcUp(o); }
            else { if (!o->hasCol) { snprintf(out, cap, "err 피벗은 콜라이더가 있는 2D 오브젝트만"); return; } o->cCom[0] = v[0]; o->cCom[1] = v[1]; o->cRot = 1; }
        } else if (!strcmp(w[2], "cm")) {   /* 피벗 (무게 중심 · 세계 좌표로 받아 몸 · 콜라이더 기준 돌리기 전 좌표로) */
            if (m) { if (m->grp || m->body < 1 || m->body > 2) { snprintf(out, cap, "err 피벗은 jook 몸 (setBox · setBall) 이 있는 3D 오브젝트만"); return; }
                double c[3], R[9], d[3]; bodyC(o, c); rotMat(m->rot, R); for (int q = 0; q < 3; q++) d[q] = v[q] - c[q];
                for (int q = 0; q < 3; q++) m->bcom[q] = R[q] * d[0] + R[3 + q] * d[1] + R[6 + q] * d[2];
                if (m->gpar) grpCalcUp(o); }
            else { if (!o->hasCol) { snprintf(out, cap, "err 피벗은 콜라이더가 있는 2D 오브젝트만"); return; }
                double r = o->angle * D2R, ca = cos(r), sa = sin(r), dx = v[0] - nudX(o) - o->pos[0], dy = v[1] - nudY(o) - o->pos[1];
                o->cCom[0] = dx * ca + dy * sa - o->colOff[0]; o->cCom[1] = -dx * sa + dy * ca - o->colOff[1]; o->cRot = 1; }
        } else { snprintf(out, cap, "err pos · scale · rot · cm 중 하나"); return; }
        if (m && (m->gpar || m->grp)) { if (m->grp) grpSync(o); grpCalcUp(o); }
        static int inMulti;
        if (!inMulti && EMU_NMSEL && EMU_OUTLINE && (o == obj_get(EMU_OUTLINE) || (obj_get(EMU_OUTLINE) && obj_get(EMU_OUTLINE)->m3 && obj_get(EMU_OUTLINE)->m3->owner == o->id)) && strcmp(w[2], "cm") && strcmp(w[2], "cml")) {
            inMulti = 1;
            for (int i = 0; i < EMU_NMSEL; i++) {
                Obj *b = obj_get(EMU_MSEL[i]); if (!b || b->dead || b == o) continue; M3 *bm = b->m3; double nv[3]; char c2[300], r2[200];
                if (!strcmp(w[2], "pos")) { double cur[3] = {b->pos[0], b->pos[1], bm ? bm->z : 0}; for (int q = 0; q < 3; q++) nv[q] = cur[q] + (q == 0 ? o->pos[0] : q == 1 ? o->pos[1] : m ? m->z : 0) - o0[q]; }
                else if (!strcmp(w[2], "rot")) { double cur[3] = {bm ? bm->rot[0] : 0, bm ? bm->rot[1] : 0, bm ? bm->rot[2] : b->angle}, now[3] = {m ? m->rot[0] : 0, m ? m->rot[1] : 0, m ? m->rot[2] : o->angle}; for (int q = 0; q < 3; q++) nv[q] = cur[q] + now[q] - o0[3 + q]; }
                else { if (bm && bm->grp) continue; double cur[3] = {b->scale[0], b->scale[1], bm ? bm->sz : 1}, now[3] = {o->scale[0], o->scale[1], m ? m->sz : 1}; for (int q = 0; q < 3; q++) nv[q] = cur[q] * (fabs(o0[6 + q]) > 1e-12 ? now[q] / o0[6 + q] : 1); }
                snprintf(c2, sizeof c2, "set %s %s %.9g %.9g %.9g", b->id, w[2], nv[0], nv[1], nv[2]); gfx_emu_cmd(c2, r2, sizeof r2);
            }
            inMulti = 0;
        }
        redraw(); snprintf(out, cap, "ok"); return;
    }
    if (!strcmp(w[0], "cam")) {
        if (n >= 2 && !strcmp(w[1], "off")) { EMU_CAM_ON = 0; EMU_FREE = 0; EMU_SEQ++; redraw(); snprintf(out, cap, "ok"); return; }
        if (n >= 2 && !strcmp(w[1], "free") && !anyOje) { snprintf(out, cap, "err 3D 장면 (obJector) 이 아닙니다"); return; }
        if (n >= 2 && !strcmp(w[1], "free")) {   /* (0.9.8) 카메라 벗어나기: 지금 게임 카메라 자리에서 자유 시점 (왼쪽 끌기 돌리기 · 가운데 끌기 옮기기 · 휠) · 게임 카메라는 아이콘으로 · 「cam off」 = 카메라 맞추기 */
            if (!EMU_CAM_ON) { EMU_CAM = CAM3; if (CAM3.zoom > 0 && CAM3.zoom != 1) for (int q = 0; q < 3; q++) EMU_CAM.eye[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom; EMU_CAM.zoom = 1; EMU_CAM.roll = 0; EMU_CAM_ON = 1; }
            EMU_FREE = 1; EMU_SEQ++; redraw(); snprintf(out, cap, "ok"); return; }
        if (n >= 2 && !strcmp(w[1], "get")) { Cam3 *c = EMU_CAM_ON ? &EMU_CAM : &CAM3; snprintf(out, cap, "ok\t%g\t%g\t%g\t%g\t%g\t%g\t%g", c->eye[0], c->eye[1], c->eye[2], c->at[0], c->at[1], c->at[2], c->fov); return; }
        if (n >= 8 && !strcmp(w[1], "on")) {
            if (!EMU_CAM_ON) EMU_CAM = CAM3;
            const char *q = cmd; for (int k = 0; k < 2; k++) { while (*q == ' ') q++; while (*q && *q != ' ') q++; }
            double v[7] = {0}; int got = sscanf(q, "%lf %lf %lf %lf %lf %lf %lf", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]);
            if (got < 6) { snprintf(out, cap, "err cam on ex ey ez ax ay az [fov]"); return; }
            memcpy(EMU_CAM.eye, v, sizeof(double) * 3); memcpy(EMU_CAM.at, v + 3, sizeof(double) * 3); if (got >= 7 && v[6] >= 5 && v[6] <= 170) EMU_CAM.fov = v[6];
            EMU_CAM.zoom = 1; EMU_CAM.roll = 0; EMU_CAM_ON = 1; redraw(); snprintf(out, cap, "ok"); return;
        }
        snprintf(out, cap, "err cam on … · cam free · cam off · cam get"); return;
    }
    if (!strcmp(w[0], "outline") || !strcmp(w[0], "sel")) { EMU_OUTLINE = n >= 2 ? jb_in(w[1]) : NULL; EMU_SEQ++; redraw(); snprintf(out, cap, "ok"); return; }
    if (!strcmp(w[0], "edit") && n >= 2) { EMU_EDIT = EMU_EDITP = !strcmp(w[1], "on"); if (!EMU_EDIT) EMU_OVL = 0; EMU_SEQ++; redraw(); snprintf(out, cap, "ok"); return; }   /* EDITP = 플러그인 「편집」 (오버레이를 닫아도 그대로) */
    if (!strcmp(w[0], "tool") && n >= 2) { int t = !strcmp(w[1], "move") ? 0 : !strcmp(w[1], "scale") ? 1 : !strcmp(w[1], "rot") ? 2 : !strcmp(w[1], "pivot") ? 3 : -1; if (t < 0) { snprintf(out, cap, "err move · scale · rot · pivot 중 하나"); return; }
        if (t == 3 && EMU_TOOL == 3) t = EMU_PREVTOOL;   /* (0.9.7a) 피벗 = 켜고 끄는 단추 (켜면 옮기기 · 크기 · 돌리기가 피벗을 옮김 · 끄면 앞 도구로) */
        else if (t == 3) EMU_PREVTOOL = EMU_TOOL;
        EMU_TOOL = t; EMU_SEQ++; redraw(); snprintf(out, cap, "ok"); return; }
    if (!strcmp(w[0], "state")) {
        int L = snprintf(out, cap, "ok\t%d\t%s\t%s\t%d\t%d\t%d\t%d\t", EMU_EDIT, EMU_TOOL == 0 ? "move" : EMU_TOOL == 1 ? "scale" : EMU_TOOL == 2 ? "rot" : "pivot", EMU_OUTLINE ? EMU_OUTLINE : "", EMU_SEQ, EMU_CAM_ON, EMU_OVL, EMU_MLREQ);
        for (int i = 0; i < EMU_NMSEL && L < cap - 140; i++) L += snprintf(out + L, cap - L, "%s%s", i ? "," : "", EMU_MSEL[i]);
        snprintf(out + L, cap - L, "\t%d", RT_PAUSE); return; }   /* (0.9.7a) … \t오버레이\tModelList 요청 횟수\t다중 선택 (쉼표)\t멈춤 */
    if (!strcmp(w[0], "ovl") && n >= 2 && !strcmp(w[1], "get")) { rd_emu_ovl(out, cap); return; }
    if (!strcmp(w[0], "ovl") && n >= 2) { EMU_OVL = !strcmp(w[1], "on"); if (EMU_OVL) EMU_EDIT = 1; else EMU_EDIT = EMU_EDITP; EMU_SEQ++; redraw(); snprintf(out, cap, "ok"); return; }
    if (!strcmp(w[0], "msel")) { EMU_NMSEL = 0; for (int i = 1; i < n && EMU_NMSEL < 32; i++) EMU_MSEL[EMU_NMSEL++] = jb_in(w[i]); EMU_SEQ++; redraw(); snprintf(out, cap, "ok"); return; }
    if (!strcmp(w[0], "msel+") && n >= 2) { const char *id = jb_in(w[1]); int k = -1; for (int i = 0; i < EMU_NMSEL; i++) if (EMU_MSEL[i] == id) k = i;
        if (k >= 0) EMU_MSEL[k] = EMU_MSEL[--EMU_NMSEL]; else if (EMU_NMSEL < 32) EMU_MSEL[EMU_NMSEL++] = id; EMU_SEQ++; redraw(); snprintf(out, cap, "ok\t%d", k < 0); return; }
    if (!strcmp(w[0], "glow")) { EMU_NGLOW = 0; for (int i = 1; i < n && EMU_NGLOW < 32; i++) EMU_GLOW[EMU_NGLOW++] = jb_in(w[i]); redraw(); snprintf(out, cap, "ok"); return; }
    if (!strcmp(w[0], "model") && n >= 2) {   /* ModelList 로 넘길 모델 (묶음이면 그 안 전부) */
        Obj *o = obj_get(jb_in(w[1])); if (!o || o->dead) { snprintf(out, cap, "err '%s' 이(가) 없습니다", w[1]); return; }
        if (o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
        if (!o || o->kind != OK_M3D || !o->m3) { snprintf(out, cap, "err 3D 모델 · 묶음만 열 수 있습니다"); return; }
        int L = snprintf(out, cap, "ok"); emuModel(o, NULL, out, cap, &L); emuBones(o, out, cap, &L); return;
    }
    if (!strcmp(w[0], "pcd")) {   /* (0.10.0a) 페이지 좌표 변환: ok 1 · UI A B C · 세계 A B C (페이지 x = A + B·x · y = C − B·y) · 페이지 게임 칸이 없거나 3D = ok 0 */
        double m[6];
#ifdef JB_WASM
        (void)m; snprintf(out, cap, "ok\t0"); return;
#else
        if (gfx_oje() || !rd_pcd(m)) { snprintf(out, cap, "ok\t0"); return; }
#endif
        snprintf(out, cap, "ok\t1\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g", m[0], m[1], m[2], m[3], m[4], m[5]); return;
    }
    if (!strcmp(w[0], "gizmo")) { rd_emu_gizmo(out, cap); return; }
    if (!strcmp(w[0], "shot") && n >= 2) { const char *q = cmd; while (*q == ' ') q++; q += 4; while (*q == ' ') q++; rd_paint(); snprintf(out, cap, rd_shot(q) ? "ok" : "err 저장 못 함"); return; }   /* 지금 화면을 파일로 (시험 · 예시 그림) */
    if (!strncmp(w[0], "ter", 3) || !strncmp(w[0], "cave", 4)) {   /* (0.10.1) Terra 붓 (Emulator 「지형 붓」)
     *   terlist → "ok" + 줄마다 "\nid\t겹 수\t겹 1 그림…" · terbrush off · terbrush raise|lower|flatten|smooth|paint 반지름 세기 [겹 번호 (1 부터)]
     *   tersave id 폴더 → 폴더/id-height.png (16 비트) + (칠했거나 스플랫이 있으면) id-splat.png · 답 "ok\t코드 줄\t코드 줄"
     *   terhit X Y → 창 픽셀의 지형 점 (시험) */
        extern int TBR_ON, TBR_MODE, TBR_L; extern double TBR_R, TBR_S; int rd_ter_hit(double x, double y, char *out, int cap);
        if (!strcmp(w[0], "terlist")) { int L = snprintf(out, cap, "ok");
            for (int k = 0; k < nTERS && L < cap - 200; k++) { Terra *T = TERS[k]; if (!T || !T->o || T->o->dead) continue; L += snprintf(out + L, cap - L, "\n%s\t%d", T->id, T->nl);
                for (int i = 0; i < T->nl && L < cap - 100; i++) L += snprintf(out + L, cap - L, "\t%s", T->L[i].img ? T->L[i].img : ""); }
            return; }
        if (!strcmp(w[0], "terbrush") && n >= 2) {
            if (!strcmp(w[1], "off")) { TBR_ON = 0; snprintf(out, cap, "ok"); return; }
            static const char *M[] = {"raise", "lower", "flatten", "smooth", "paint", "cavecut", "cavefill"}; int m = -1; for (int i = 0; i < 7; i++) if (!strcmp(w[1], M[i])) m = i;
            if (m < 0 || n < 4) { snprintf(out, cap, "err terbrush raise|lower|flatten|smooth|paint|cavecut|cavefill 반지름 세기 [겹]"); return; }
            if (m >= 5 && !nCAVES) { snprintf(out, cap, "err 동굴이 없습니다 (tra.addCave 로 먼저 만드십시오)"); return; }
            double r = atof(w[2]), st = atof(w[3]); if (!(r > 0) || !(st >= 0)) { snprintf(out, cap, "err 반지름 > 0 · 세기 >= 0"); return; }
            TBR_MODE = m; TBR_R = r; TBR_S = fmin(1, st); TBR_L = n >= 5 ? atoi(w[4]) - 1 : 0; TBR_ON = 1; snprintf(out, cap, "ok"); return; }
        if (!strcmp(w[0], "terhit") && n >= 3) { rd_ter_hit(atof(w[1]), atof(w[2]), out, cap); return; }
        if (!strcmp(w[0], "cavelist")) { int L = snprintf(out, cap, "ok");   /* (0.10.1) 동굴: "\nid\t지형\t칸 크기\t조각 수" */
            for (int k = 0; k < nCAVES && L < cap - 200; k++) { Cave *C = CAVES[k]; if (!C->T && !C->solid) continue; L += snprintf(out + L, cap - L, "\n%s\t%s\t%g\t%d", C->id, C->T ? C->T->id : "(바위)", C->cs, C->nch); }
            return; }
        if (!strcmp(w[0], "cavehit") && n >= 3) { int rd_cave_hit(double x, double y, char *out, int cap); rd_cave_hit(atof(w[1]), atof(w[2]), out, cap); return; }
        if (!strcmp(w[0], "tersave") && n >= 3) {
            Terra *T = NULL; for (int k = 0; k < nTERS; k++) if (TERS[k] && TERS[k]->o && !TERS[k]->o->dead && !strcmp(TERS[k]->id, w[1])) T = TERS[k];
            if (!T) { snprintf(out, cap, "err 지형 '%s' 이(가) 없습니다", w[1]); return; }
            const char *q = cmd; while (*q == ' ') q++; q += 7; while (*q == ' ') q++; q += strlen(w[1]); while (*q == ' ') q++;   /* 폴더 (빈칸이 있어도 됨) */
            char path[1100]; snprintf(path, sizeof path, "%s/%s-height.png", q, T->id);
            if (!ter_save_png(T, path, 0)) { snprintf(out, cap, "err 저장 못 함: %s", path); return; }
            double c[3] = {T->lo[0] + T->ext[0] / 2, T->lo[1] + T->ext[1] / 2, T->lo[2] + T->ext[2] / 2};
            int L = snprintf(out, cap, "ok\ttra.setTerrain([%g, %g, %g], [%g, %g, %g], \"%s\", \"terrain/%s-height.png\");", c[0], c[1], c[2], T->ext[0], T->ext[1], T->ext[2], T->id, T->id);
            if (T->paint || T->splat) { snprintf(path, sizeof path, "%s/%s-splat.png", q, T->id);
                if (!ter_save_png(T, path, 1)) { snprintf(out, cap, "err 저장 못 함: %s", path); return; }
                L += snprintf(out + L, cap - L, "\ttra.setSplatMap(\"%s\", \"terrain/%s-splat.png\");", T->id, T->id); }
            for (int k = 0; k < nCAVES && L < cap - 400; k++) { Cave *C = CAVES[k]; if (C->T != T || !C->nch) continue;   /* (0.10.1) 그 지형의 동굴 = <동굴>.cave + 코드 줄 */
                snprintf(path, sizeof path, "%s/%s.cave", q, C->id); if (!cave_save(C, path, NULL, NULL)) { snprintf(out, cap, "err 저장 못 함: %s", path); return; }
                L += snprintf(out + L, cap - L, "\ttra.addCave(\"%s\", \"%s\", %g);\ttra.loadCave(\"%s\", \"terrain/%s.cave\");", T->id, C->id, C->cs, C->id, C->id); }
            return; }
        snprintf(out, cap, "err terlist · terbrush · tersave · terhit · cavelist · cavehit"); return;
    }
    if (!strcmp(w[0], "mouse") && n >= 3) {
        static const char *K[] = {"down", "move", "up", "rdown", "rup", "mdown", "mup", "wheel"}; int k = -1; for (int i = 0; i < 8; i++) if (!strcmp(w[1], K[i])) k = i;
        if (k < 0) { snprintf(out, cap, "err mouse down|move|up|rdown|rup|mdown|mup|wheel"); return; }
        rd_emu_mouse(k, atof(w[2]), n >= 4 ? atof(w[3]) : 0, 0); snprintf(out, cap, "ok"); return;
    }
    if (!strcmp(w[0], "collider") && n >= 2) { BOX_VIS = !strcmp(w[1], "on"); redraw(); snprintf(out, cap, "ok"); return; }
    snprintf(out, cap, "err 모르는 명령: %s", w[0]);
}
static void emuBox(Obj *o, const double *G, const double *gp, double *lo, double *hi) {   /* 부분들의 꼭짓점을 묶음의 좌표 (G = 묶음 돌림 · gp = 묶음 위치) 로 → 상자 */
    if (o->m3 && o->m3->grp) { JGrp *P = o->m3->grp; for (int i = 0; i < P->n; i++) emuBox(P->ch[i], G, gp, lo, hi); return; }
    double R[9], h[3] = {fabs(o->scale[0]) / 2, fabs(o->scale[1]) / 2, fabs(o->m3->sz) / 2}, c[3] = {o->pos[0], o->pos[1], o->m3->z}; rotMat(o->m3->rot, R);
    for (int k = 0; k < 8; k++) {
        double l[3] = {k & 1 ? h[0] : -h[0], k & 2 ? h[1] : -h[1], k & 4 ? h[2] : -h[2]}, w[3];
        for (int a = 0; a < 3; a++) w[a] = c[a] + R[a * 3] * l[0] + R[a * 3 + 1] * l[1] + R[a * 3 + 2] * l[2] - gp[a];
        for (int a = 0; a < 3; a++) { double v = G[a] * w[0] + G[3 + a] * w[1] + G[6 + a] * w[2]; lo[a] = fmin(lo[a], v); hi[a] = fmax(hi[a], v); }   /* Gᵀ w */
    }
}
int gfx_emu_outline(double *c, double *h, double *R, int *dim) {
    if (!EMU_OUTLINE) return 0; Obj *o = obj_get(EMU_OUTLINE); if (!o || o->dead || !live(o)) return 0;
    if (o->kind == OK_M3D && o->m3) {
        *dim = 3;
        if (o->m3->grp) {   /* 묶음 = 묶음과 같이 돈 상자 (예전: 세계 축 상자라 묶음이 기울어도 안 기울었음) */
            double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300}, gp[3] = {o->pos[0], o->pos[1], o->m3->z}; rotMat(o->m3->rot, R); emuBox(o, R, gp, lo, hi); if (lo[0] > hi[0]) return 0;
            for (int a = 0; a < 3; a++) h[a] = (hi[a] - lo[a]) / 2;
            for (int a = 0; a < 3; a++) { double m[3] = {(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2}; c[a] = gp[a] + R[a * 3] * m[0] + R[a * 3 + 1] * m[1] + R[a * 3 + 2] * m[2]; }
            return 1; }
        c[0] = o->pos[0]; c[1] = o->pos[1]; c[2] = o->m3->z; h[0] = fabs(o->scale[0]) / 2; h[1] = fabs(o->scale[1]) / 2; h[2] = fabs(o->m3->sz) / 2; rotMat(o->m3->rot, R); return 1;
    }
    if (o->kind == OK_F3D) return 0;
    *dim = 2; c[0] = o->pos[0] + nudX(o); c[1] = o->pos[1] + nudY(o); h[0] = fabs(o->scale[0]) / 2; h[1] = (o->kind == OK_TEXT ? textH(o) : fabs(o->scale[1])) / 2; R[0] = o->angle; R[1] = o->ui; return 1;
}
/* (0.9.7a) 빛낼 것: 발광 (오브젝트 창 · 색 0) · 오버레이로 고른 것 (1) · 다중 선택 (2) — 묶음은 그 안의 부분 하나하나 (그 하위 묶음까지) */
static void emuGlowAdd(Obj *o, int c, Obj **v, int *col, int *n, int cap, int depth) {
    if (!o || o->dead || !live(o) || *n >= cap || depth > 16) return;
    if (o->kind == OK_F3D && o->m3) { emuGlowAdd(obj_get(o->m3->owner), c, v, col, n, cap, depth + 1); return; }
    if (o->m3 && o->m3->grp) { for (int i = 0; i < o->m3->grp->n; i++) emuGlowAdd(o->m3->grp->ch[i], c, v, col, n, cap, depth + 1); return; }
    for (int i = 0; i < *n; i++) if (v[i] == o) { if (c > col[i]) col[i] = c; return; }
    v[*n] = o; col[*n] = c; (*n)++;
}
int gfx_emu_glow(Obj **v, int *col, int cap) {
    int n = 0;
    for (int i = 0; i < EMU_NGLOW; i++) emuGlowAdd(obj_get(EMU_GLOW[i]), 0, v, col, &n, cap, 0);
    if (EMU_OVL && EMU_OUTLINE) emuGlowAdd(obj_get(EMU_OUTLINE), 1, v, col, &n, cap, 0);
    for (int i = 0; i < EMU_NMSEL; i++) emuGlowAdd(obj_get(EMU_MSEL[i]), 2, v, col, &n, cap, 0);
    return n;
}
int gfx_emu_pivot(double *p, double *R, double *s, double *rot, int *dim) {   /* (0.9.6b) 손잡이 자리 = 오브젝트의 pos (묶음 = 무게 중심) · R = 돌림 · s = 크기 · rot = 각도 */
    if (!EMU_OUTLINE) return 0; Obj *o = obj_get(EMU_OUTLINE); if (!o || o->dead || !live(o) || o->kind == OK_F3D) return 0;
    static const double I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    if (o->kind == OK_M3D && o->m3) { *dim = o->m3->grp ? 4 : 3; p[0] = o->pos[0]; p[1] = o->pos[1]; p[2] = o->m3->z; rotMat(o->m3->rot, R); s[0] = o->scale[0]; s[1] = o->scale[1]; s[2] = o->m3->sz; memcpy(rot, o->m3->rot, sizeof(double) * 3);
        if (EMU_TOOL == 3) { if (o->m3->grp || o->m3->body < 1 || o->m3->body > 2) return 0; double d[3]; bodyC(o, p); mvR(R, o->m3->bcom, d); for (int q = 0; q < 3; q++) p[q] += d[q]; }   /* 피벗 = 무게 중심 (jook 몸만) */
        return 1; }
    *dim = o->ui ? 5 : 2; p[0] = o->pos[0] + nudX(o); p[1] = o->pos[1] + nudY(o); p[2] = 0; memcpy(R, I, sizeof I); s[0] = o->scale[0]; s[1] = o->scale[1]; s[2] = 1; rot[0] = rot[1] = 0; rot[2] = o->angle;
    if (EMU_TOOL == 3) { if (!o->hasCol || o->ui) return 0; colCom(o, p); p[0] += nudX(o); p[1] += nudY(o); }   /* 2D 피벗 = 콜라이더 무게 중심 */
    return 1;
}
int gfx_emu_grp_pivots(double (*out)[3], int max) {   /* (0.9.7a) 피벗 도구로 묶음을 골랐을 때 부분마다 피벗 (세계 좌표) — 관절 맞춤 확인용 점 */
    if (!EMU_OUTLINE || EMU_TOOL != 3) return 0; Obj *o = obj_get(EMU_OUTLINE); if (!o || o->dead || !live(o) || !o->m3 || !o->m3->grp) return 0;
    JGrp *g = o->m3->grp; int k = 0;
    for (int i = 0; i < g->n && k < max; i++) { Obj *c = g->ch[i]; if (!c || c->dead || !c->m3 || c->m3->grp || c->m3->body < 1 || c->m3->body > 2) continue;
        double R[9], d[3]; rotMat(c->m3->rot, R); bodyC(c, out[k]); mvR(R, c->m3->bcom, d); for (int q = 0; q < 3; q++) out[k][q] += d[q]; k++; }
    return k;
}
static int ojeCall(Node *c, Env *env, const char *n) {
    if (IS("setCube")) {
        needObj(c);
        double pos[3], size[3]; mat13(c->args.v[0], env, pos); mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env); char color[8]; colorArg(c->args.v[3], env, color);
        modelPut(id, m3_cube(), pos, size, color, c); return S_OK;
    }
    if (IS("setSphere") || IS("setPlane")) {
        needObj(c);
        double pos[3], size[3]; mat13(c->args.v[0], env, pos); mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env); char color[8]; colorArg(c->args.v[3], env, color);
        static Model3 *sph; if (!sph) sph = m3_sphere(32);   /* (0.10.2) 32 칸 — 가까이서도 테두리가 둥글게 */
        if (IS("setPlane")) size[1] = 1;
        modelPut(id, IS("setSphere") ? sph : m3_plane(), pos, size, color, c);
        if (IS("setSphere")) { Obj *o = obj_get(jb_in(id)); if (o && o->m3 && !o->m3->smo) o->m3->smo = 1; }   /* (0.10.2) 공은 기본으로 부드러운 음영 (면이 보이지 않게) */
        return S_OK;
    }
    if (IS("setPanel")) {   /* 판 (양면 · 부분 1 앞 · 2 뒤) — 두 점이 마주 보는 꼭짓점인 직사각형
                                 · 앞 (id_1) = 1점이 왼아래 · 2점이 오른위로 보이는 쪽 · 그림은 그 쪽에서 바로 (위 = 1점 → 2점 쪽)
                                 · [x, y, z] 둘: y 가 다르면 선 판 (가로 = 아랫변 (x1, z1) → (x2, z2) · 높이 y1 ~ y2 · 1점이 위면 판이 뒤집힘) · y 가 같으면 누운 판 (가로 = x · 세로 = z)
                                 · [x, y] 둘 (예전 꼴): Z 가 같은 [x, y, z] 둘과 같음 · Z 는 0 (같은 id 를 다시 만들면 지금 Z 그대로) */
        needObj(c);
        double a[3] = {0}, b[3] = {0}; int dim[2];
        for (int i = 0; i < 2; i++) {
            Value v = ev(c->args.v[i], env); double *o = i ? b : a;
            if (v.k != V_MAT || v.u.m->r != 1 || (v.u.m->c != 2 && v.u.m->c != 3)) { char *k = kind_txt(v); RT(c->args.v[i], "setPanel 의 %d번째 값은 꼭짓점 [x, y, z] (또는 [x, y]) 입니다 (받은 값: %s)", i + 1, k); }
            dim[i] = v.u.m->c; for (int q = 0; q < dim[i]; q++) o[q] = v.u.m->d[q]; v_free(&v);
        }
        if (dim[0] != dim[1]) RT(c->args.v[1], "setPanel 의 두 꼭짓점은 같은 꼴 ([x, y, z] 둘 또는 [x, y] 둘) 이어야 합니다");
        const char *id = idArg(c, 2, env); char color[8]; colorArg(c->args.v[3], env, color);
        if (dim[0] == 2) { Obj *old = obj_get(id); a[2] = b[2] = old && old->kind == OK_M3D && old->m3 ? old->m3->z : 0; }
        double dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2], pos[3] = {(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2}, size[3] = {1, 1, 1};
        double r[3], u[3];   /* 판의 오른쪽 · 위 (앞에서 볼 때) — 2점 - 1점 = 가로 · r + 세로 · u (둘 다 양수) */
        if (fabs(dy) > 1e-12) {
            double w = sqrt(dx * dx + dz * dz);
            if (!(w > 1e-12)) RT(c, "패널의 가로가 0 입니다 (두 꼭짓점의 x · z 가 같음 — 선 판은 x 나 z 가 달라야 합니다)");
            r[0] = dx / w; r[1] = 0; r[2] = dz / w; u[0] = 0; u[1] = dy > 0 ? 1 : -1; u[2] = 0; size[0] = w; size[1] = fabs(dy);
        } else {
            if (!(fabs(dx) > 1e-12) || !(fabs(dz) > 1e-12)) RT(c, dim[0] == 2 ? "패널의 가로 · 세로가 0 입니다 (꼭짓점이 한 줄 위에 있음)" : "패널의 가로 · 세로가 0 입니다 (두 꼭짓점의 y 가 같으면 x 와 z 가 모두 달라야 합니다)");
            r[0] = dx > 0 ? 1 : -1; r[1] = 0; r[2] = 0; u[0] = 0; u[1] = 0; u[2] = dz > 0 ? 1 : -1; size[0] = fabs(dx); size[1] = fabs(dz);
        }
        double n[3] = {r[1] * u[2] - r[2] * u[1], r[2] * u[0] - r[0] * u[2], r[0] * u[1] - r[1] * u[0]}, R[9], rot[3];   /* 앞 = 오른쪽 × 위 (보는 사람 쪽) */
        for (int q = 0; q < 3; q++) { R[q * 3] = r[q]; R[q * 3 + 1] = u[q]; R[q * 3 + 2] = n[q]; }
        rotEul(R, rot); for (int q = 0; q < 3; q++) if (fabs(rot[q]) < 1e-9) rot[q] = 0;
        modelPut(id, m3_panel(NULL, 0), pos, size, color, c);
        Obj *o = obj_get(id); if (o && o->kind == OK_M3D && o->m3) { memcpy(o->m3->rot, rot, sizeof rot); for (int i = 0; i < nT3; i++) if (T3S[i].id == o->id && T3S[i].prop == 1) T3S[i--] = T3S[--nT3]; redraw(); }
        return S_OK;
    }
    if (IS("setPolyPanel")) {   /* 꼭짓점 3 · 4 개 (dis.setObjPlg 처럼 · XY · 앞 +Z · 양면) · 높이 Z 는 0 (같은 id 를 다시 만들면 지금 Z 그대로) */
        needObj(c);
        int nv = c->args.n - 2; double vs[4][2] = {{0}};
        for (int i = 0; i < nv; i++) mat12(c->args.v[i], env, vs[i]);
        const char *id = idArg(c, nv, env); char color[8]; colorArg(c->args.v[nv + 1], env, color);
        double x0 = vs[0][0], x1 = x0, y0 = vs[0][1], y1 = y0;
        for (int i = 1; i < nv; i++) { x0 = fmin(x0, vs[i][0]); x1 = fmax(x1, vs[i][0]); y0 = fmin(y0, vs[i][1]); y1 = fmax(y1, vs[i][1]); }
        double w = x1 - x0, h = y1 - y0;
        if (!(w > 0) || !(h > 0)) RT(c, "패널의 가로 · 세로가 0 입니다 (꼭짓점이 한 줄 위에 있음)");
        Obj *old = obj_get(id); double pos[3] = {(x0 + x1) / 2, (y0 + y1) / 2, old && old->kind == OK_M3D && old->m3 ? old->m3->z : 0}, size[3] = {w, h, 1};
        double p[4][2]; for (int i = 0; i < nv; i++) { p[i][0] = (vs[i][0] - pos[0]) / w; p[i][1] = (vs[i][1] - pos[1]) / h; }
        modelPut(id, m3_panel((const double (*)[2])p, nv), pos, size, color, c); return S_OK;
    }
    if (IS("setMesh")) {   /* oje.setMesh([위치], [크기], "id", 꼭짓점, 면, 색) — 면마다 부분 (id_k) */
        needObj(c);
        double pos[3], size[3]; mat13(c->args.v[0], env, pos); mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env); Value vv = ev(c->args.v[3], env), ff = ev(c->args.v[4], env); char color[8]; colorArg(c->args.v[5], env, color);
        Obj *old = obj_get(id); char err[200];
        extern Model3 *m3_mesh(Value verts, Value faces, char *err, int en);
        Model3 *md = m3_mesh(vv, ff, err, sizeof err); v_free(&vv); v_free(&ff);
        if (!md) RT(c, "setMesh: %s", err);
        (void)old; modelPut(id, md, pos, size, color, c); return S_OK;
    }
    /* (0.9.8) 부드러운 모델링 — 도형 · 회전체 · 메타볼 · 면 (runtime/src/shapes.h · ModelList 미리보기와 같은 코드) · 기본 = 부드러운 음영 (oje.setSmooth("id", -1) = 평평) */
    if (IS("setShape")) {   /* oje.setShape([위치], [크기], "id", "도형", [값…], 색) */
        needObj(c);
        double pos[3], size[3], prm[4]; mat13(c->args.v[0], env, pos); mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env); char *kind = strArg(c->args.v[3], env); int np = numsArg(c->args.v[4], env, prm, 4); char color[8]; colorArg(c->args.v[5], env, color);
        char err[300]; Model3 *md = m3_shape(kind, prm, np, err, sizeof err); if (!md) RT(c->args.v[3], "%s", err);
        Obj *o = modelPut(id, md, pos, size, color, c); o->m3->smo = 1; o->m3->base = NULL; return S_OK;
    }
    if (IS("setLathe")) {   /* oje.setLathe([위치], [크기], "id", [[반지름, 높이], …], 둘레 칸, 색) */
        needObj(c);
        double pos[3], size[3]; mat13(c->args.v[0], env, pos); mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env); int n = 0; double *pr = rowsArg(c->args.v[3], env, 2, &n, "옆모양 점은 [반지름, 높이]"); int seg = (int)numArg(c->args.v[4], env); char color[8]; colorArg(c->args.v[5], env, color);
        if (n < 2) { free(pr); RT(c->args.v[3], "옆모양 점은 2 개 이상입니다 ([[반지름, 높이], …])"); }
        if (seg < 3 || seg > 128) { free(pr); RT(c->args.v[4], "둘레 칸 수는 3 ~ 128 입니다 (받은 값: %d)", seg); }
        Model3 *md = m3_lathe((const double (*)[2])pr, n, seg); free(pr);
        Obj *o = modelPut(id, md, pos, size, color, c); o->m3->smo = 1; o->m3->base = NULL; return S_OK;
    }
    if (IS("setBlob")) {   /* oje.setBlob([위치], [크기], "id", [[x, y, z, 반지름], …], 촘촘함, 색) — 반지름이 음수면 그 자리를 파냄 */
        needObj(c);
        double pos[3], size[3]; mat13(c->args.v[0], env, pos); mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env); int n = 0; double *bl = rowsArg(c->args.v[3], env, 4, &n, "메타볼은 [x, y, z, 반지름]"); int res = (int)numArg(c->args.v[4], env); char color[8]; colorArg(c->args.v[5], env, color);
        if (n < 1) { free(bl); RT(c->args.v[3], "메타볼이 없습니다 ([[x, y, z, 반지름], …])"); }
        if (res < 6 || res > 96) { free(bl); RT(c->args.v[4], "촘촘함은 6 ~ 96 입니다 (받은 값: %d)", res); }
        Model3 *md = m3_blob((const double (*)[4])bl, n, res); free(bl);
        if (!md->nv) RT(c->args.v[3], "메타볼 면이 없습니다 (반지름이 모두 음수이거나 0)");
        {   /* 같은 id 의 메타볼을 다시 만들면 (애니메이션) 예전 모델 자리에 내용만 바꿔 넣음 — 프레임마다 메모리가 쌓이지 않음 */
            Obj *ex = obj_get(id); extern void m3_refill(Model3 *dst, Model3 *src);
            if (ex && ex->kind == OK_M3D && ex->m3 && !ex->m3->grp) { Model3 *old = ex->m3->base ? ex->m3->base : ex->m3->model; if (old && old->relive) { m3_refill(old, md); md = old; } }
        }
        Obj *o = modelPut(id, md, pos, size, color, c); o->m3->smo = 1; o->m3->base = NULL; return S_OK;
    }
    if (IS("setSurface")) {   /* oje.setSurface([위치], [크기], "id", 꼭짓점, 면 (3 개 이상), 색) — 부분 하나 (id_1) · 부드러운 음영 */
        needObj(c);
        double pos[3], size[3]; mat13(c->args.v[0], env, pos); mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env); Value vv = ev(c->args.v[3], env), ff = ev(c->args.v[4], env); char color[8]; colorArg(c->args.v[5], env, color);
        char err[200]; extern Model3 *m3_surface(Value verts, Value faces, char *err, int en);
        Model3 *md = m3_surface(vv, ff, err, sizeof err); v_free(&vv); v_free(&ff);
        if (!md) RT(c, "setSurface: %s", err);
        Obj *o = modelPut(id, md, pos, size, color, c); o->m3->smo = 1; o->m3->base = NULL; return S_OK;
    }
    if (IS("setFaceCurve")) {   /* (0.9.8) oje.setFaceCurve("id", 면, 높이, 이징) — 면 (1 부터 · 0 = 모든 면) 을 바깥 (음수 = 안) 으로 부풀림 · 이징 = moveEase 번호 0 ~ 6 (곡선 모양) · 겹쳐 부를 수 있음 · setSmooth 와 차례 상관없음 */
        Obj *o = modelOf(c, env); M3 *m = o->m3; int face = (int)numArg(c->args.v[1], env); double h = numArg(c->args.v[2], env); int ease = (int)numArg(c->args.v[3], env);
        if (ease < 0 || ease > 6) RT(c->args.v[3], "이징은 0 ~ 6 입니다 (moveEase 와 같음 · 받은 값: %d)", ease);
        if (m->grp || !m->model) RT(c, "'%s' 은(는) 모양이 없습니다 (묶음은 부분마다)", o->id);
        if (!m->cbase) m->cbase = m->base ? m->base : m->model;
        float *nl = jb_alloc(sizeof(float) * 3 * (m->ncv + 1)); if (m->ncv) memcpy(nl, m->cvl, sizeof(float) * 3 * m->ncv); nl[m->ncv * 3] = (float)face; nl[m->ncv * 3 + 1] = (float)h; nl[m->ncv * 3 + 2] = (float)ease;
        if (m->smo < 1) m->smo = 1;   /* 곡면은 부드러운 음영으로 (평평이었으면) */
        int nf = 0; if (!curveRebuild(m, nl, m->ncv + 1, &nf)) { free(nl); RT(c->args.v[1], "'%s' 의 면은 1 ~ %d 입니다 (0 = 모든 면 · 받은 값: %d)", o->id, nf, face); }
        m->cvl = nl; m->ncv++; redraw(); return S_OK;
    }
    if (IS("setSmooth")) {   /* oje.setSmooth("id", 단계) — -1 = 평평 · 0 = 부드러운 음영 · 1 ~ 4 = 세분화 (둥글게 · 한 단계마다 면 4 배) */
        Obj *o = modelOf(c, env); M3 *m = o->m3; int lv = (int)numArg(c->args.v[1], env);
        if (lv < -1 || lv > 4) RT(c->args.v[1], "단계는 -1 (평평) · 0 (부드러운 음영) · 1 ~ 4 (세분화) 입니다 (받은 값: %d)", lv);
        if (m->grp || !m->model) RT(c, "'%s' 은(는) 모양이 없습니다 (묶음은 부분마다)", o->id);
        if (m->ncv) { m->smo = lv + 1; curveRebuild(m, m->cvl, m->ncv, NULL); redraw(); return S_OK; }   /* 면 곡선이 있으면 그 바탕부터 다시 (세분화하면 거친 곡선 → 둥근 혹) */
        Model3 *base = m->base ? m->base : m->model;
        if (lv <= 0) { m->model = base; m->base = NULL; }
        else { Model3 *sm = m3_smooth(base, lv); m->base = base; m->model = sm; }
        m->smo = lv + 1; redraw(); return S_OK;
    }
    if (IS("setModel")) {   /* oje.setModel([위치], [크기], "id", "모델") — 모델 = mag.importFile 로 붙인 이름 또는 프로젝트의 모델 경로 (.obj · .gltf · .glb · .stl · .ply) */
        needObj(c);
        double pos[3], size[3]; mat13(c->args.v[0], env, pos); mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env); char *nm = strArg(c->args.v[3], env);
        const char *path = hm_get(&imgAlias, jb_in(nm)); if (!path) { const char *q = nm; while (q[0] == '.' && q[1] == '/') q += 2; path = jb_in(q); }
        extern int jb_is_obj(const char *);
        if (!jb_is_obj(path)) RT(c->args.v[3], "'%s' 은(는) 3D 모델 (.obj · .gltf · .glb · .stl · .ply) 이 아닙니다 — mag.importFile(\"모델.glb\") save as (\"%s\"); 로 이름을 붙이거나 모델 파일 경로를 씁니다", nm, nm);
        Model3 *md = modelFile(c, c->args.v[3], path);
        free(nm);
        Obj *no = modelPut(id, md, pos, size, "#ffffff", c);
        modelTex(no, md, path, c);
        return S_OK;
    }
    if (IS("setCamera")) { mat13(c->args.v[0], env, CAM3.eye); mat13(c->args.v[1], env, CAM3.at); camFromEye(); CAM3.orbit = 0; redraw(); return S_OK; }
    if (IS("setFov")) { double f = numArg(c->args.v[0], env); if (!(f >= 5 && f <= 170)) RT(c->args.v[0], "시야각은 5 ~ 170 도입니다"); CAM3.fov = f; redraw(); return S_OK; }
    if (IS("orbitCamera")) {
        CAM3.yaw = numArg(c->args.v[0], env); CAM3.pitch = fmax(-89, fmin(89, numArg(c->args.v[1], env))); double d = numArg(c->args.v[2], env);
        if (!(d > 0)) RT(c->args.v[2], "거리는 0 보다 커야 합니다"); CAM3.dist = d; CAM3.orbit = 1; camOrbitApply(); redraw(); return S_OK;
    }
    if (IS("orbitDrag")) { CAM3.drag = evn(c->args.v[0], env) != 0; if (CAM3.drag && !CAM3.orbit) { camFromEye(); CAM3.orbit = 1; } return S_OK; }
    if (IS("setLight") && c->args.n == 3) {   /* (0.9.3) oje.setLight("id", 세기, 색) = 그 오브젝트 (모델 · 면) 자체의 발광 · 0 = 끔 */
        Obj *o = objOf(idArg(c, 0, env), c); if (!o->m3 || (o->kind != OK_M3D && o->kind != OK_F3D)) RT(c, "'%s' 은(는) 3D 오브젝트가 아닙니다 (setLight 의 발광은 3D 모델 · 면만)", o->id);
        double k = numArg(c->args.v[1], env); if (!(k >= 0)) RT(c->args.v[1], "발광 세기는 0 이상입니다 (0 = 끔)");
        char cc[8]; colorArg(c->args.v[2], env, cc); double r, g, b, q[3]; hexRgb(cc, q); r = q[0]; g = q[1]; b = q[2];
        o->m3->glow = k; o->m3->glowC[0] = r / 255.0; o->m3->glowC[1] = g / 255.0; o->m3->glowC[2] = b / 255.0; redraw(); return S_OK;
    }
    if (IS("setObjLight")) {   /* (0.9.3) oje.setObjLight("id", 세기, 색) = 그 오브젝트가 광원 (점광 · 따라 움직임 · 4 단위에서 절반 · 0 = 끔) — 면이면 그 모델 */
        Obj *o = objOf(idArg(c, 0, env), c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (o->kind != OK_M3D || !o->m3) RT(c, "'%s' 은(는) 3D 오브젝트가 아닙니다 (광원은 3D 모델 · setPoint 마커만)", o->id);
        double k = numArg(c->args.v[1], env); if (!(k >= 0)) RT(c->args.v[1], "빛의 세기는 0 이상입니다 (0 = 끔)");
        char cc[8]; colorArg(c->args.v[2], env, cc); double r, g, b, q[3]; hexRgb(cc, q); r = q[0]; g = q[1]; b = q[2];
        o->m3->lightK = k; o->m3->lightC[0] = r / 255.0; o->m3->lightC[1] = g / 255.0; o->m3->lightC[2] = b / 255.0; redraw(); return S_OK;
    }
    if (IS("setPoint")) {   /* (0.9.3) oje.setPoint("id", [x, y, z]) = 보이지 않는 점 마커 (위치만 · 다시 쓰면 옮김 · follow · lookAt · setObjLight 에 씀) */
        const char *id = idArg(c, 0, env); double p[3]; mat13(c->args.v[1], env, p);
        if (!*id) RT(c, "오브젝트 id 가 비어 있습니다");
        if (strchr(id, '<') || strchr(id, '>')) RT(c, "id 에 < > 는 쓸 수 없습니다 (태그는 oje.tagObj 로)");
        Obj *o = obj_get(id);
        if (o && !(o->kind == OK_M3D && o->m3 && o->m3->point)) RT(c, "'%s' 은(는) 이미 포인트가 아닌 오브젝트입니다", id);
        if (!o) { camName(id, c); o = obj_new(jb_in(id), OK_M3D); o->m3 = jb_calloc(sizeof(M3)); o->m3->point = 1; o->scale[0] = o->scale[1] = 1; o->m3->sz = 1; o->pos[0] = p[0]; o->pos[1] = p[1]; o->m3->z = p[2]; obj_set(o); born(o, c); }
        else { o->pos[0] = p[0]; o->pos[1] = p[1]; o->m3->z = p[2]; }
        redraw(); return S_OK;
    }
    if (IS("setLight")) {
        double d[3]; mat13(c->args.v[0], env, d); double L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (L < 1e-9) RT(c->args.v[0], "빛의 방향이 [0, 0, 0] 입니다"); for (int q = 0; q < 3; q++) CAM3.light[q] = d[q] / L;
        double k = numArg(c->args.v[1], env); (void)k; redraw(); return S_OK;
    }
    if (IS("setRenderMode")) {   /* "all" = 전부 (처음) · "range" = 눈에서 setRenderDistance 안의 폴리곤만 · "watchable" = 화면에 보이는 폴리곤만 (거리도 함께) */
        char *m = strArg(c->args.v[0], env); int k = !strcmp(m, "all") ? 0 : !strcmp(m, "range") ? 1 : (!strcmp(m, "watchable") || !strcmp(m, "wathable")) ? 2 : -1;
        if (k < 0) RT(c->args.v[0], "그리기 모드는 \"all\" · \"range\" · \"watchable\" 입니다 (받은 값: \"%s\")", m);
        free(m); if (k != OJE_RMODE) { OJE_RMODE = k; redraw(); } return S_OK;
    }
    if (IS("setAntiAliasing")) { int on = evn(c->args.v[0], env) != 0; if (on != OJE_AA) { OJE_AA = on; redraw(); } return S_OK; }
    if (IS("setExRender")) { double d = numArg(c->args.v[0], env); if (!(d >= 0)) RT(c->args.v[0], "흐리게 그리기 시작 거리는 0 이상입니다 (0 = 끔)"); if (d != OJE_EXR) { OJE_EXR = d; redraw(); } return S_OK; }
    if (IS("setRenderDistance")) { double d = numArg(c->args.v[0], env); if (!(d >= 0)) RT(c->args.v[0], "그리기 거리는 0 이상입니다 (0 = 끝 없음)"); if (d != OJE_RDIST) { OJE_RDIST = d; redraw(); } return S_OK; }
    if (IS("setAmbient")) { double a = numArg(c->args.v[0], env); if (!(a >= 0 && a <= 1)) RT(c->args.v[0], "주변광은 0 ~ 1 입니다"); CAM3.amb = a; redraw(); return S_OK; }
    if (IS("setModelPos")) { Obj *o = modelOf(c, env); double p[3]; mat13(c->args.v[1], env, p); t3Add(o, 0, p, 0); return S_OK; }
    if (IS("moveModel")) { Obj *o = modelOf(c, env); double p[3]; mat13(c->args.v[1], env, p); double ms = numArg(c->args.v[2], env); if (ms < 0) RT(c->args.v[2], "시간은 0 이상입니다"); t3Add(o, 0, p, ms); return S_OK; }
    if (IS("moveEase")) {   /* 3D 모델 (면이면 그 모델) = [x, y, z] · UI (2D) 는 [x, y] 만 쓰고 DisPlayer 처럼 */
        Obj *o = objOf(idArg(c, 0, env), c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        double p[3]; mat13(c->args.v[1], env, p); int ez = easeTypeArg(c, env); double ms = easeMs(c, env);
        if (o->kind != OK_M3D) {
            double to[2] = {p[0], p[1]};
            if (ms == 0) { if (!pathBlocked(o, to)) setPos(o, to); return S_OK; }
            return moveAnim(o, to, ms, 0, ez, env, c);
        }
        t3Add(o, 0, p, ms);
        if (ms > 0) for (int i = 0; i < nT3; i++) if (T3S[i].id == o->id && T3S[i].prop == 0) T3S[i].ease = ez;
        return S_OK;
    }
    if (IS("setRotation")) { Obj *o = modelOf(c, env); double r[3]; mat13(c->args.v[1], env, r); t3Add(o, 1, r, 0); return S_OK; }
    if (IS("rotateObj") && c->args.n == 4) {   /* (0.9.3) oje.rotateObj("id", "축", 각도, 이징) for ms; — 지금 각도 (도는 중이면 그 목표) 에서 그 축으로 더 돌림 · 기다리지 않음 */
        Obj *o = objOf(idArg(c, 0, env), c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (o->kind != OK_M3D) RT(c, "축 · 이징으로 돌리기는 3D 모델 (면이면 그 모델) 에만 씁니다 — UI 오브젝트는 %s.rotateObj(\"id\", 각도, ms);", c->lib);
        char *ax = strArg(c->args.v[1], env); int k = strlen(ax) == 1 ? (ax[0] | 32) - 'x' : -1; free(ax);
        if (k < 0 || k > 2) RT(c->args.v[1], "rotateObj 의 축은 \"x\" · \"y\" · \"z\" 입니다");
        double ang = numArg(c->args.v[2], env); int ez = easeTypeAt(c, env, 3); double ms = easeMs(c, env);
        double base[3]; memcpy(base, o->m3->rot, sizeof base);
        for (int i = 0; i < nT3; i++) if (T3S[i].id == o->id && T3S[i].prop == 1) memcpy(base, T3S[i].to, sizeof base);
        base[k] += ang; t3Add(o, 1, base, ms);
        if (ms > 0) for (int i = 0; i < nT3; i++) if (T3S[i].id == o->id && T3S[i].prop == 1) T3S[i].ease = ez;
        return S_OK;
    }
    if (IS("rotateModel") || IS("rotateObj")) {
        Obj *o;
        if (IS("rotateObj")) {   /* 3D 모델 (면이면 그 모델) = [x, y, z] · UI (2D) 는 DisPlayer 와 같이 각도 */
            o = objOf(idArg(c, 0, env), c); if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
            if (o->kind != OK_M3D) return -999;
        } else o = modelOf(c, env);
        double r[3]; mat13(c->args.v[1], env, r); double ms = numArg(c->args.v[2], env); if (ms < 0) RT(c->args.v[2], "시간은 0 이상입니다");
        double base[3]; memcpy(base, o->m3->rot, sizeof base);
        for (int i = 0; i < nT3; i++) if (T3S[i].id == o->id && T3S[i].prop == 1) memcpy(base, T3S[i].to, sizeof base);   /* 도는 중이면 그 목표에서 더 */
        double to[3] = {base[0] + r[0], base[1] + r[1], base[2] + r[2]}; t3Add(o, 1, to, ms); return S_OK;
    }
    if (IS("setModelScale")) { Obj *o = modelOf(c, env); double s[3]; mat13(c->args.v[1], env, s); o->scale[0] = s[0]; o->scale[1] = s[1]; o->m3->sz = s[2]; redraw(); return S_OK; }
    return -999;
}
/* Brothers Burst: 한 장면은 2D (DisPlayer · colliders · SeongBin) 아니면 3D (obJector · jook · YunMint) — 다른 장면은 상관없음 */
static const char *sceneNm(void) { return !sceneOn ? "처음 장면" : curScene < nSceneNames && sceneNames[curScene] && *sceneNames[curScene] ? sceneNames[curScene] : "처음 장면"; }
static void sceneKind(Node *c, int want) {
    unsigned char *f = skf(SCN); int k = *f & 12;
    if (k && k != want) RT(c, "Brothers Burst — 장면 '%s' 은(는) %s 장면입니다. '%s.%s' 은(는) %s 명령이라 같은 장면에서 쓸 수 없습니다 (DisPlayer 와 obJector 는 형제라 한 장면에 하나만 · 다른 장면에서 쓰세요: can.setScene · can.sendtoScene)",
        sceneNm(), k == 4 ? "2D (DisPlayer)" : "3D (obJector)", c->lib ? c->lib : "", c->name, want == 4 ? "2D" : "3D");
    if (!k) { *f |= (unsigned char)want; if (want == 8) anyOje = 1; }
}
static int gfxCallInner(Node *c, Env *env) {
    const char *n = c->name; int T_ = c->target;
    if (!(IS("nudgeObj") || IS("moveObj") || IS("setModelPos") || IS("moveModel") || IS("moveEase") || IS("setObjPos") || IS("setObjScale") || IS("setRotation") || IS("rotateObj") || IS("setCamera") || IS("lookAt") || IS("setFov") || IS("setText") || IS("setTextNudge") || IS("waitF")))
        OBJ_GEN++;   /* (0.10.1) 자리 · 각도 · 시점 · 글자만 바꾸는 명령은 목록 (그리기 · 몸 후보) 을 그대로 둠 — 새 오브젝트는 obj_set, 지우기는 bury 가 따로 올림 */
    {   /* 장면 종류 검사 (정해진 뒤에만 · 정하는 것은 setDisplay · setupObject) */
        int want = T_ == M_DIS ? (c->oje ? 8 : (IS("setDisplayColor") || IS("setVsync") || IS("setFullscreen") || IS("setResol") || IS("waitF")) ? 0 : 4) :   /* (0.10.1) 화면 전체 명령 (색 · vsync · 해상도 · 프레임 기다리기) 은 오브젝트를 만들지 않아 3D 장면에서도 dis. 로 씀 */ (T_ == M_COL || T_ == M_CAM) ? 4 : (T_ == M_BOX || T_ == M_YUN || T_ == M_FLW || T_ == M_TRA || T_ == M_OPX) ? 8 : 0;
        if (want && (*skf(SCN) & 12) && (*skf(SCN) & 12) != want) sceneKind(c, want);
    }
    if (c->oje || (T_ == M_DIS && (*skf(SCN) & 12) == 8 && (IS("setDisplayColor") || IS("setVsync") || IS("setFullscreen") || IS("setResol") || IS("waitF")))) { int r = ojeCall(c, env, n); if (r != -999) return r; }   /* 3D 장면의 dis. 화면 명령 = oje. 와 같게 */
    if (T_ == M_DIS && !c->oje && IS("setPoint")) return kefDisPoint(c, env);   /* (KefRame) 2D 포인트 */
    if (T_ == M_MAG) {
        if (IS("importFolder")) {
            for (int i = 0; i < c->nfolder; i++) {
                hm_put(&imgAlias, c->folderNames[i], (void *)c->folderPaths[i]);
                if (jb_is_aud(c->folderPaths[i])) au_load(c->folderPaths[i]); else if (jb_is_img(c->folderPaths[i])) imgOf(c->folderPaths[i], c);
            }
            rt_sys("📁 importFolder: %d개", c->nfolder);
            return S_OK;
        }
        if (IS("importFile")) {
            char *id = strArg(c->saveAs, env);
            if (!*id) RT(c->saveAs, "이름(id)이 비어 있습니다");
            hm_put(&imgAlias, jb_in(id), (void *)c->imgPath); free(id);
            if (jb_is_aud(c->imgPath)) au_load(c->imgPath); else if (jb_is_img(c->imgPath)) imgOf(c->imgPath, c);
            return S_OK;
        }
        if (IS("setasTexture")) {
            char *img = strArg(c->args.v[0], env); double a[2], b[2]; mat12(c->args.v[1], env, a); mat12(c->args.v[2], env, b);
            char *id = strArg(c->saveAs, env);
            if (!*id) RT(c->saveAs, "이름(id)이 비어 있습니다");
            const char *path = hm_get(&imgAlias, jb_in(img));
            if (!path || !jb_is_img(path)) RT(c->args.v[0], "'%s' 은(는) 이미지 이름이 아닙니다 (mag.importFile(\"경로\") save as (\"%s\"); 로 먼저 이름을 붙이세요)", img, img);
            ImgE *tx = imgOf(path, c);
            if (tx->w && (fmin(a[0], b[0]) < 0 || fmin(a[1], b[1]) < 0 || fmax(a[0], b[0]) > tx->w || fmax(a[1], b[1]) > tx->h)) {
                char *s1 = fmt_any(v_num(a[0])), *s2 = fmt_any(v_num(a[1])), *s3 = fmt_any(v_num(b[0])), *s4 = fmt_any(v_num(b[1]));
                RT(c, "텍스쳐 범위 [%s, %s] ~ [%s, %s] 이(가) 이미지 크기 %d × %d 를 벗어났습니다", s1, s2, s3, s4, tx->w, tx->h);
            }
            if (a[0] == b[0] || a[1] == b[1]) RT(c, "텍스쳐 범위의 가로나 세로가 0 입니다");
            TexDef *d = jb_calloc(sizeof(TexDef)); d->img = jb_in(img); d->path = path; d->x1 = a[0]; d->y1 = a[1]; d->x2 = b[0]; d->y2 = b[1]; d->n = c;
            hm_put(&texDefs, jb_in(id), d); free(img); free(id); return S_OK;
        }
        if (IS("setasAnime")) {
            Value L = ev(c->args.v[0], env); double ms = numArg(c->args.v[1], env); char *id = strArg(c->args.v[2], env);
            if (!*id) RT(c->args.v[2], "이름(id)이 비어 있습니다");
            if (L.k != V_LIST || !L.u.l->n) RT(c->args.v[0], "애니메이션에 넣을 텍스쳐가 없습니다 (리스트가 비어 있음)");
            if (!(ms >= 1)) { char *s = fmt_any(v_num(ms)); RT(c->args.v[1], "프레임마다 기다리는 시간은 1ms 이상이어야 합니다 (받은 값: %s)", s); }
            AnimeDef *A = jb_calloc(sizeof(AnimeDef)); A->frames = jb_alloc(sizeof(char*) * L.u.l->n); A->n = L.u.l->n; A->ms = ms;
            for (int i = 0; i < L.u.l->n; i++) {
                Value f = L.u.l->items[i];
                if (f.k != V_STR) { char *s = fmt_any(f); RT(c->args.v[0], "애니메이션의 프레임은 텍스쳐 id 문자열입니다 (받은 값: %s)", s); }
                if (!hm_get(&texDefs, jb_in(f.u.s))) RT(c->args.v[0], "텍스쳐 '%s' 이(가) 없습니다 (mag.setasTexture(\"이미지\", [x1, y1], [x2, y2]) save as (\"%s\"); 로 먼저 만드세요)", f.u.s, f.u.s);
                A->frames[i] = jb_in(f.u.s);
            }
            hm_put(&animes, jb_in(id), A); v_free(&L); free(id); return S_OK;
        }
        Obj *o = objOf(idArg(c, 0, env), c);
        if (o->kind == OK_TEXT || o->kind == OK_NONE)
            RT(c, "'%s' 은(는) %s 오브젝트라 텍스쳐를 입힐 수 없습니다 (사각형 · 원 · 다각형만)", o->id, o->kind == OK_TEXT ? "글자" : "보이지 않는");
        if (IS("breakAnime")) { animeStop(o); return S_OK; }
        if (IS("rotateTexture")) {   /* mag.rotateTexture("id", 각도); — 텍스쳐만 그 각도만큼 더 돌림 (오브젝트 · 모양은 그대로 · 밖으로 나간 모서리는 잘림 · 빈 곳은 투명) */
            double a = numArg(c->args.v[1], env); if (!isfinite(a)) RT(c->args.v[1], "각도가 수가 아닙니다");
            double r = fmod(o->texRot + a, 360); if (r < 0) r += 360; if (fabs(r) < 1e-9 || fabs(r - 360) < 1e-9) r = 0;
            if (r != o->texRot) { o->texRot = r; redraw(); }
            return S_OK;
        }
        if (IS("wearTexture")) {
            animeStop(o); char *tid = strArg(c->args.v[1], env);
            if (!*tid) { if (o->hasTex) { o->hasTex = 0; redraw(); } free(tid); return S_OK; }
            if (!hm_get(&texDefs, jb_in(tid))) RT(c->args.v[1], "텍스쳐 '%s' 이(가) 없습니다 (mag.setasTexture(\"이미지\", [x1, y1], [x2, y2]) save as (\"%s\"); 로 먼저 만드세요)", tid, tid);
            showTex(o, jb_in(tid), c); free(tid); return S_OK;
        }
        if (IS("applyAnime") || IS("runAnime")) {
            char *aid = strArg(c->args.v[1], env); double sp = IS("runAnime") ? numArg(c->args.v[2], env) : 1;
            if (!hm_get(&animes, jb_in(aid))) RT(c->args.v[1], "애니메이션 '%s' 이(가) 없습니다 (mag.setasAnime([...], ms, \"%s\"); 로 먼저 만드세요)", aid, aid);
            if (!(sp > 0)) { char *s = fmt_any(v_num(sp)); RT(c->args.v[2], "배속은 0 보다 커야 합니다 (받은 값: %s)", s); }
            if (o->an) { o->an->hasNext = 1; o->an->nextId = jb_in(aid); o->an->nextSp = sp; }
            else animeStart(o, jb_in(aid), sp, perf_now(), c);
            free(aid); return S_OK;
        }
        /* setObjTexture */
        char *tid = strArg(c->args.v[1], env); double a[2], b[2]; mat12(c->args.v[2], env, a); mat12(c->args.v[3], env, b);
        if (!*tid) { if (o->hasTex) { o->hasTex = 0; redraw(); } free(tid); return S_OK; }
        const char *path = hm_get(&imgAlias, jb_in(tid));
        if (!path || !jb_is_img(path)) RT(c->args.v[1], "'%s' 은(는) 이미지 이름이 아닙니다 (mag.importFile(\"경로\") save as (\"%s\"); 로 먼저 이름을 붙이세요)", tid, tid);
        ImgE *tx = imgOf(path, c);
        if (tx->w && (fmin(a[0], b[0]) < 0 || fmin(a[1], b[1]) < 0 || fmax(a[0], b[0]) > tx->w || fmax(a[1], b[1]) > tx->h)) {
            char *s1 = fmt_any(v_num(a[0])), *s2 = fmt_any(v_num(a[1])), *s3 = fmt_any(v_num(b[0])), *s4 = fmt_any(v_num(b[1]));
            RT(c, "텍스쳐 범위 [%s, %s] ~ [%s, %s] 이(가) 이미지 크기 %d × %d 를 벗어났습니다", s1, s2, s3, s4, tx->w, tx->h);
        }
        if (a[0] == b[0] || a[1] == b[1]) RT(c, "텍스쳐 범위의 가로나 세로가 0 입니다");
        o->hasTex = 1; o->tex.ref = tx->img; o->tex.tid = jb_in(tid); o->tex.path = path; o->tex.x1 = a[0]; o->tex.y1 = a[1]; o->tex.x2 = b[0]; o->tex.y2 = b[1];
        strcpy(o->color, "#ffffff"); redraw(); free(tid);
        return S_OK;
    }
    if (T_ == M_CAN) {
        if (IS("bindInput")) {
            Obj *o = objOf(idArg(c, 0, env), c); char *k0 = strArg(c->toExpr, env); char kb[64]; key_canon(k0, kb, sizeof kb); free(k0);
            if (!o->btn) { o->btn = 1; o->btnSeen = o->relSeen = perf_now(); }
            for (int i = 0; i < keyBinds.cap; i++) if (keyBinds.t[i].k && keyBinds.t[i].v) is_del(keyBinds.t[i].v, o->id);
            if (*kb) is_add(setOf(&keyBinds, jb_in(kb), 1), o->id);
            return S_OK;
        }
        if (IS("setUi")) { uiTree(objOf(idArg(c, 0, env), c)); redraw(); return S_OK; }
        if (IS("setasButton")) { Obj *o = objOf(idArg(c, 0, env), c); if (!o->btn) { o->btn = 1; o->btnSeen = o->relSeen = perf_now(); } return S_OK; }
        if (IS("setUpScene")) {
            if (sceneOn) return S_OK;
            sceneOn = 1; curScene = 0; sceneN = 0; nSceneNames = 1; sceneNames = jb_realloc(sceneNames, sizeof(char*)); sceneNames[0] = "";
            FOR_OBJ(o) if (!o->hasScenes) scenesSet1(o, o->spk ? -1 : 0);
            rt_sys("Canvas: 장면 기능 활성화"); return S_OK;
        }
        if (!sceneOn) RT(c, "%s", NOSCENE);
        if (IS("closeScene")) {
            if (!nPop) RT(c, "열려 있는 팝업 장면이 없습니다 (can.popupScene(\"장면\"); 으로 연 장면만 닫을 수 있습니다)");
            Pop *f = popStack[--nPop];
            rt_sys("⧉ 팝업 장면 닫음 → %s", f->scene < nSceneNames && sceneNames[f->scene] && *sceneNames[f->scene] ? sceneNames[f->scene] : "처음 장면");
            popClose(f, 1); redraw(); physStart(); return S_OK;
        }
        char *nm = c->canObj ? NULL : strArg(c->args.v[0], env);
        if (nm && (!*nm || !strcmp(nm, "*"))) RT(c->args.v[0], "장면 이름이 올바르지 않습니다 (비어 있거나 '*'): \"%s\"", nm);
        const char *inm = nm ? jb_in(nm) : NULL;
        if (IS("nameScene")) {
            const char *old = curScene < nSceneNames ? sceneNames[curScene] : NULL; if (old && old == inm) return S_OK;
            if (hm_get(&sceneByName, inm)) RT(c->args.v[0], "장면 이름 '%s' 은(는) 이미 다른 장면이 쓰고 있습니다", nm);
            leaveScene();
            if (old && *old) hm_del(&sceneByName, old);
            hm_put(&sceneByName, inm, (void *)(intptr_t)(curScene + 1));
            if (curScene >= nSceneNames) { sceneNames = jb_realloc(sceneNames, sizeof(char*) * (curScene + 1)); for (int i = nSceneNames; i <= curScene; i++) sceneNames[i] = ""; nSceneNames = curScene + 1; }
            sceneNames[curScene] = inm;
            runSceneCode(inm); return S_OK;
        }
        if (IS("popupScene")) {
            intptr_t k = (intptr_t)hm_get(&sceneByName, inm);
            if (!k) RT(c->args.v[0], "장면 '%s' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)", nm);
            if (k - 1 == curScene) RT(c->args.v[0], "장면 '%s' 은(는) 지금 장면입니다 — 다른 장면을 팝업으로 여세요", nm);
            for (int i = 0; i < nPop; i++) if (popStack[i]->scene == k - 1) RT(c->args.v[0], "장면 '%s' 은(는) 이미 팝업 아래에 멈춰 있습니다", nm);
            rt_need_async(c);
            Pop *f = popOpen((int)k - 1, inm);
            return rt_wait_until(popClosed, f, env, 0);
        }
        if (IS("setScene")) {
            if (hm_get(&sceneByName, inm)) RT(c->args.v[0], "장면 '%s' 은(는) 이미 있습니다", nm);
            int k = ++sceneN; hm_put(&sceneByName, inm, (void *)(intptr_t)(k + 1));
            if (k >= nSceneNames) { sceneNames = jb_realloc(sceneNames, sizeof(char*) * (k + 1)); for (int i = nSceneNames; i <= k; i++) sceneNames[i] = ""; nSceneNames = k + 1; }
            sceneNames[k] = inm; return S_OK;
        }
        if (IS("sendtoScene")) {
            intptr_t k = (intptr_t)hm_get(&sceneByName, inm);
            if (!k) RT(c->args.v[0], "장면 '%s' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)", nm);
            if (k - 1 == curScene) return S_OK;
            popAll(); leaveScene(); curScene = (int)k - 1; camDefault(); sceneBg();
            rt_sys("→ 장면 %s", nm);
            redraw(); physStart(); runSceneCode(inm); return S_OK;
        }
        if (IS("setExistableScene")) {
            char *sn = strArg(c->args.v[0], env); Obj *o = objOf(idArg(c, 1, env), c);
            if (!*sn) RT(c->args.v[0], "장면 이름이 비어 있습니다");
            intptr_t k = strcmp(sn, "*") ? (intptr_t)hm_get(&sceneByName, jb_in(sn)) : 0;
            if (strcmp(sn, "*") && !k) RT(c->args.v[0], "장면 '%s' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)", sn);
            if (!o->hasScenes) scenesSet1(o, curScene);
            scenesAdd(o, !strcmp(sn, "*") ? -1 : (int)k - 1);
            free(sn); redraw(); physStart(); return S_OK;
        }
        return S_OK;
    }
    if (T_ == M_SND) {
        char *sid = strArg(c->args.v[0], env);
        if (!*sid) RT(c->args.v[0], "스피커 id 가 비어 있습니다");
        if (IS("setSpeaker")) {
            if (strpbrk(sid, "<>.")) RT(c->args.v[0], "스피커 이름에는 < > . 를 쓸 수 없습니다: \"%s\"", sid);
            const char *isid = jb_in(sid), *oid = jb_in(jb_fmt("spk.%s", sid));
            if (hm_get(&spks, isid) && obj_has(oid)) { free(sid); return S_OK; }
            if (!obj_has(oid)) { Obj *o = obj_new(oid, OK_NONE); o->spk = 1; obj_set(o); born(o, c); if (sceneOn) scenesSet1(o, -1); }
            if (!hm_get(&spks, isid)) { SpkE *s = jb_calloc(sizeof(SpkE)); s->id = isid; s->oid = oid; s->k = au_speaker(isid); hm_put(&spks, isid, s); spkList = jb_realloc(spkList, sizeof(SpkE*) * (nSpk + 1)); spkList[nSpk++] = s; }
            spatial(); free(sid); return S_OK;
        }
        SpkE *k = spkOf(sid, c->args.v[0]); free(sid);
        if (IS("playSfx")) { char *f = strArg(c->args.v[1], env); const char *pa = sndPath(f, c->args.v[1]); double ms = numArg(c->args.v[2], env); au_play(k->k, pa, ms, -1, 0, 0, 0, 0); free(f); return S_OK; }
        if (IS("repeatingPlay")) {
            char *f = strArg(c->args.v[1], env); const char *pa = sndPath(f, c->args.v[1]); int cnt = i32(numArg(c->args.v[2], env));
            if (cnt < 0) RT(c->args.v[2], "반복 횟수는 0 (무한) 이상이어야 합니다 (받은 값: %d)", cnt);
            au_play(k->k, pa, 0, cnt, 0, 0, 0, 0); free(f); return S_OK;
        }
        if (IS("repeatPart") || IS("repatPart") || IS("introPart")) {
            char *f = strArg(c->args.v[1], env); const char *pa = sndPath(f, c->args.v[1]);
            int a = i32(numArg(c->args.v[2], env)), e = i32(numArg(c->args.v[3], env));
            if (a < 0) RT(c->args.v[2], "시작 지점은 0 이상이어야 합니다 (받은 값: %d)", a);
            if (e >= 0 && e <= a) RT(c->args.v[3], "끝 지점은 시작 지점보다 뒤여야 합니다 (받은 값: %d ~ %d) — 끝을 음수로 하면 소리 끝까지", a, e);
            au_play(k->k, pa, 0, 0, 1, a, e, IS("introPart")); free(f); return S_OK;
        }
        if (IS("setVol")) { int v = i32(numArg(c->args.v[1], env)); if (v < 0) v = 0; if (v > 255) v = 255; au_set_vol(k->k, v); return S_OK; }
        if (IS("break")) { au_break(k->k, c->args.n > 1 && numArg(c->args.v[1], env) != 0); return S_OK; }
        if (IS("setFadein") || IS("setFadeout")) {
            int ms = i32(numArg(c->args.v[1], env));
            if (ms < 0) RT(c->args.v[1], "페이드 시간은 0 이상이어야 합니다 (받은 값: %d)", ms);
            au_set_fade(k->k, IS("setFadein"), ms); return S_OK;
        }
        if (IS("belongtoScene")) {
            if (!sceneOn) RT(c, "%s", NOSCENE);
            char *sn = strArg(c->args.v[1], env); Obj *so = obj_get(k->oid);
            if (!*sn) RT(c->args.v[1], "장면 이름이 비어 있습니다");
            intptr_t sk = strcmp(sn, "*") ? (intptr_t)hm_get(&sceneByName, jb_in(sn)) : 0;
            if (strcmp(sn, "*") && !sk) RT(c->args.v[1], "장면 '%s' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)", sn);
            if (so) scenesSet1(so, !strcmp(sn, "*") ? -1 : (int)sk - 1);
            free(sn); spatial(); return S_OK;
        }
        if (IS("belongto")) {
            char *tid = strArg(c->args.v[1], env); Obj *so = obj_get(k->oid);
            if (so && so->parent) { IdSet *ks = setOf(&kids, so->parent, 0); if (ks) is_del(ks, so->id); }
            if (so) so->parent = NULL;
            if (*tid) {
                Obj *g = objOf(tid, c->args.v[1]);
                if (g->spk || g->cam) RT(c->args.v[1], "스피커는 오브젝트에만 귀속됩니다 ('%s')", g->id);
                if (so) { movePos(so, g->pos[0], g->pos[1]); so->parent = g->id; is_add(setOf(&kids, g->id, 1), so->id); }
            }
            k->obj = *tid ? jb_in(tid) : NULL; free(tid); spatial(); return S_OK;
        }
        return S_OK;
    }
    if (T_ == M_YUN) return yunCall(c, env, n);
    if (T_ == M_BOX) return boxCall(c, env, n);
    if (T_ == M_WAK) return wakCall(c, env, n);
    if (T_ == M_FLW) return fluCall(c, env, n);
    if (T_ == M_TRA) return terCall(c, env, n);
    if (T_ == M_OPX) return opxCall(c, env, n);
    if (T_ == M_SFK) return sfkCall(c, env, n);
    if (T_ == M_KEF) return kefCall(c, env, n);
    if (T_ == M_CAM) {
        if (IS("setUpCam")) { if (!camOn) { camOn = 1; camDefault(); rt_sys("SeongBin: 카메라 기능 활성화 (cam.default)"); redraw(); } return S_OK; }
        if (!camOn) RT(c, "카메라 기능이 꺼져 있습니다 — 먼저 seo.setUpCam(); 을 실행하세요");
        needObj(c);
        char *nm = strArg(c->args.v[0], env);
        if (!*nm || strpbrk(nm, "<>.")) RT(c->args.v[0], "카메라 이름이 올바르지 않습니다 (비어 있거나 < > . 이 들어감): \"%s\"", nm);
        const char *id = jb_in(jb_fmt("cam.%s", nm));
        if (IS("setCam")) {
            if (obj_has(id)) RT(c->args.v[0], "카메라 '%s' 은(는) 이미 있습니다", nm);
            Obj *o = obj_new(id, OK_NONE); o->cam = 1; o->zoom = 1; obj_set(o);
            camOrder = jb_realloc(camOrder, sizeof(char*) * (nCamOrder + 1)); camOrder[nCamOrder++] = id; born(o, c);
            redraw(); free(nm); return S_OK;
        }
        Obj *o = obj_get(id);
        if (!o || !o->cam) RT(c->args.v[0], "카메라 '%s' 이(가) 없습니다 (seo.setCam(\"%s\"); 으로 먼저 만드세요)", nm, nm);
        free(nm);
        if (IS("setMainCamas")) { hm_put(&camMainByScene, (void *)(intptr_t)((sceneOn ? curScene : 0) + 1), (void *)id); redraw(); return S_OK; }
        if (IS("setZoom")) {
            double z = numArg(c->args.v[1], env);
            if (!(z > 0)) { char *s = fmt_any(v_num(z)); RT(c->args.v[1], "배율은 0 보다 커야 합니다 (받은 값: %s)", s); }
            if (o->zoom != z) { o->zoom = z; redraw(); } return S_OK;
        }
        if (IS("moveCamto")) {
            double to[2]; C.curObj = o; mat12(c->args.v[1], env, to); C.curObj = NULL;
            double ms = c->forExpr ? numArg(c->forExpr, env) : 0;
            if (ms < 0) { char *s = fmt_any(v_num(ms)); RT(c->forExpr, "이동 시간은 0 이상이어야 합니다 (받은 값: %s)", s); }
            o->follow = NULL;
            if (ms == 0) { setPos(o, to); return S_OK; }
            return moveAnim(o, to, ms, 0, 0, env, c);
        }
        if (IS("follow")) {
            char *tid = strArg(c->args.v[1], env); Obj *g = objOf(tid, c->args.v[1]); free(tid);
            if (g->cam) RT(c->args.v[1], "카메라는 다른 카메라를 따라갈 수 없습니다 ('%s')", g->id);
            o->follow = g->id; physStart(); redraw(); return S_OK;
        }
        if (IS("followOut")) { o->follow = NULL; return S_OK; }
        return S_OK;
    }
    if (T_ == M_COL) {
        if (IS("setLink")) { setLink(c, env); return S_OK; }
        if (IS("setMaterial")) { matSet(c, env); return S_OK; }
        if (IS("setObjMaterialAs")) {
            Obj *o = objOf(idArg(c, 0, env), c); PhysMat *m = matOf(c, env, 1);
            o->cFric = m->f; o->cFricSet = 1; o->cDens = m->d; o->cMassSet = 0; o->colE = m->e; softAttach(o, m); return S_OK;
        }
        if (IS("setCenter") || IS("setMassCenter")) {   /* 무게 중심 (콜라이더 가운데 기준 · 오브젝트를 돌리기 전 좌표) — 정하면 회전 물리가 켜짐 */
            Obj *o = objOf(idArg(c, 0, env), c); double v[2]; C.curObj = o; mat12(c->args.v[1], env, v); C.curObj = NULL;
            if (!o->hasCol) RT(c, "'%s' 에 콜라이더가 없습니다 (col.setCollider 로 먼저 붙이십시오)", o->id);
            o->cCom[0] = v[0]; o->cCom[1] = v[1]; o->cRot = 1; physKick(o); return S_OK;
        }
        if (IS("setSpin")) { Obj *o = objOf(idArg(c, 0, env), c); double w = numArg(c->args.v[1], env); if (!isfinite(w)) RT(c->args.v[1], "각속도가 수가 아닙니다"); o->angVel = w * D2R; physKick(o); return S_OK; }   /* 각속도 (도/초 · 반시계 +) — setCenter 로 회전 물리를 켠 것만 돎 */
        if (IS("setMass")) {
            Obj *o = objOf(idArg(c, 0, env), c); double m = numArg(c->args.v[1], env);
            if (!(m > 0) || !isfinite(m)) { char *t = fmt_any(v_num(m)); RT(c->args.v[1], "질량은 0 보다 커야 합니다 (받은 값: %s)", t); }
            o->cMass = m; o->cMassSet = 1; return S_OK;
        }
        if (IS("push")) {   /* 충격량 (질량 × 속도) — 무거우면 덜 움직임 */
            Obj *o = objOf(idArg(c, 0, env), c); double J[2]; C.curObj = o; mat12(c->args.v[1], env, J); C.curObj = NULL;
            if (o->anchored) return S_OK;
            double im = o->hasCol ? colInvM(o, 1) : 1; o->vel[0] += J[0] * im; o->vel[1] += J[1] * im; physKick(o); return S_OK;
        }
        if (IS("setVelocity")) {
            Obj *o = objOf(idArg(c, 0, env), c); double v[2]; C.curObj = o; mat12(c->args.v[1], env, v); C.curObj = NULL;
            o->vel[0] = v[0]; o->vel[1] = v[1]; physKick(o); return S_OK;
        }
        if (IS("setVelocityX") || IS("setVelocityY")) {
            Obj *o = objOf(idArg(c, 0, env), c); int k = IS("setVelocityX") ? 0 : 1;
            C.curObj = o; double v = numArg(c->args.v[1], env); C.curObj = NULL;
            if (!isfinite(v)) { char *s = fmt_any(v_num(v)); RT(c->args.v[1], "속도가 숫자가 아닙니다 (받은 값: %s)", s); }
            o->vel[k] = v; physKick(o); return S_OK;
        }
        if (IS("setAnchor")) { Obj *o = objOf(idArg(c, 0, env), c); int on = numArg(c->args.v[1], env) != 0; o->anchored = on; if (on) { o->vel[0] = o->vel[1] = 0; } else physKick(o); return S_OK; }
        if (IS("setCollider") || IS("setColider")) {
            needObj(c);
            double pos[2], size[2]; mat12(c->args.v[0], env, pos); mat12(c->args.v[1], env, size);
            const char *id = idArg(c, 2, env); double e = numArg(c->args.v[3], env); int grav = numArg(c->args.v[4], env) != 0;
            if (!*id) RT(c->args.v[2], "콜라이더 id 가 비어 있습니다");
            if (!(e >= 0 && e <= 1)) { char *s = fmt_any(v_num(e)); RT(c->args.v[3], "탄성계수는 0 ~ 1 사이입니다 (받은 값: %s)", s); }
            Obj *o = obj_get(id);
            if (o) { o->hasCol = 1; o->colOff[0] = pos[0] - o->pos[0]; o->colOff[1] = pos[1] - o->pos[1]; o->colSize[0] = size[0]; o->colSize[1] = size[1]; o->colE = e; o->colGrav = grav; }
            else { o = obj_new(id, OK_NONE); o->pos[0] = pos[0]; o->pos[1] = pos[1]; o->scale[0] = size[0]; o->scale[1] = size[1]; o->hasCol = 1; o->colSize[0] = size[0]; o->colSize[1] = size[1]; o->colE = e; o->colGrav = grav; camName(id, c); obj_set(o); born(o, c); }
            colOn = 1; physKick(o); redraw(); return S_OK;
        }
        if (IS("setGravity")) {
            double f = numArg(c->args.v[0], env);
            if (!isfinite(f)) { char *s = fmt_any(v_num(f)); RT(c->args.v[0], "중력 값이 숫자가 아닙니다 (받은 값: %s)", s); }
            gravScale = f; FOR_OBJ(o) if (o->hasCol && o->colGrav) { physStart(); break; }
            return S_OK;
        }
        if (IS("setTrigger")) {
            needObj(c);
            double pos[2], size[2]; mat12(c->args.v[0], env, pos); mat12(c->args.v[1], env, size);
            const char *id = idArg(c, 2, env); int hold = numArg(c->args.v[3], env) != 0;
            if (!*id) RT(c->args.v[2], "트리거 id 가 비어 있습니다");
            Obj *o = obj_get(id); int nw = 0;
            if (o) { o->hasTrig = 1; o->trigOff[0] = pos[0] - o->pos[0]; o->trigOff[1] = pos[1] - o->pos[1]; o->trigSize[0] = size[0]; o->trigSize[1] = size[1]; o->trigHold = hold; }
            else { o = obj_new(id, OK_NONE); o->pos[0] = pos[0]; o->pos[1] = pos[1]; o->scale[0] = size[0]; o->scale[1] = size[1]; o->hasTrig = 1; o->trigSize[0] = size[0]; o->trigSize[1] = size[1]; o->trigHold = hold; camName(id, c); obj_set(o); nw = 1; }
            o->isTrig = 0; o->trigId = ""; trigOn = 1; checkTriggers(); redraw();
            if (nw) born(o, c);
            return S_OK;
        }
        if (IS("setColliderVisible")) { GFX_SHOW_COL = numArg(c->args.v[0], env) != 0; redraw(); return S_OK; }
        return S_OK;
    }
    /* ---------- DisPlayer ---------- */
    if (IS("setDisplay")) { sceneKind(c, c->oje ? 8 : 4); *skf(SCN) |= 1; rd_open(); return S_OK; }
    if (IS("waitF")) return waitFrames(numArg(c->args.v[0], env), env, c);
    if (IS("setLink")) { setLink(c, env); return S_OK; }
    if (IS("escParent")) { Obj *o = objOf(idArg(c, 0, env), c); if (o->parent) { IdSet *ks = setOf(&kids, o->parent, 0); if (ks) is_del(ks, o->id); o->parent = NULL; } return S_OK; }
    if (IS("splitParent")) {
        Obj *o = objOf(idArg(c, 0, env), c); IdSet *ks = setOf(&kids, o->id, 0);
        if (ks) { for (int i = 0; i < ks->n; i++) { Obj *ch = obj_get(ks->v[i]); if (ch && ch->parent == o->id) ch->parent = NULL; } hm_del(&kids, o->id); }
        return S_OK;
    }
    if (IS("setObjPlg")) {
        needObj(c);
        int nv = c->args.n - 2; const char *id = idArg(c, nv, env);
        if (!*id) RT(c->args.v[nv], "오브젝트 id 가 비어 있습니다");
        C.curObj = obj_get(id);
        double vs[4][2]; for (int i = 0; i < nv; i++) mat12(c->args.v[i], env, vs[i]);
        char color[8]; colorArg(c->args.v[nv + 1], env, color);
        C.curObj = NULL;
        double x0 = INFINITY, x1 = -INFINITY, y0 = INFINITY, y1 = -INFINITY;
        for (int i = 0; i < nv; i++) { x0 = fmin(x0, vs[i][0]); x1 = fmax(x1, vs[i][0]); y0 = fmin(y0, vs[i][1]); y1 = fmax(y1, vs[i][1]); }
        double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, w = x1 - x0, h = y1 - y0;
        Obj *old = obj_get(id);
        if (old && old->kind == OK_POLY && !strcmp(old->color, color) && old->pos[0] == cx && old->pos[1] == cy && old->scale[0] == w && old->scale[1] == h && old->npts == nv) {
            int same = 1; for (int i = 0; i < nv; i++) if (old->pts[i][0] != vs[i][0] - cx || old->pts[i][1] != vs[i][1] - cy) same = 0;
            if (same) return S_OK;
        }
        Obj *no = obj_new(id, OK_POLY); no->pos[0] = cx; no->pos[1] = cy; no->scale[0] = w; no->scale[1] = h; strcpy(no->color, color); velNew(no, old);
        no->pts = jb_alloc(sizeof(double) * 2 * nv); no->npts = nv; for (int i = 0; i < nv; i++) { no->pts[i][0] = vs[i][0] - cx; no->pts[i][1] = vs[i][1] - cy; }
        no->pbase[0] = w ? w : 1; no->pbase[1] = h ? h : 1;
        keepRel(old, no); camName(id, c); obj_set(no); redraw(); if (!old) born(no, c); return S_OK;
    }
    if (IS("setObjCyl")) {
        needObj(c);
        const char *id = idArg(c, 1, env);
        if (!*id) RT(c->args.v[1], "오브젝트 id 가 비어 있습니다");
        C.curObj = obj_get(id);
        double pos[2]; mat12(c->args.v[0], env, pos); double r = numArg(c->args.v[2], env); char color[8]; colorArg(c->args.v[3], env, color);
        C.curObj = NULL;
        if (!(r >= 0)) { char *s = fmt_any(v_num(r)); RT(c->args.v[2], "반지름은 0 이상이어야 합니다 (받은 값: %s)", s); }
        Obj *old = obj_get(id);
        if (old && old->kind == OK_CIRCLE && !strcmp(old->color, color) && old->pos[0] == pos[0] && old->pos[1] == pos[1] && old->scale[0] == r * 2 && old->scale[1] == r * 2) return S_OK;
        Obj *no = obj_new(id, OK_CIRCLE); no->pos[0] = pos[0]; no->pos[1] = pos[1]; no->scale[0] = no->scale[1] = r * 2; strcpy(no->color, color); velNew(no, old);
        keepRel(old, no); camName(id, c); obj_set(no); redraw(); if (!old) born(no, c); return S_OK;
    }
    if (IS("setObjAlpha")) {
        Obj *o = objOf(idArg(c, 0, env), c); double av = floor(numArg(c->args.v[1], env) + 0.5); if (!isfinite(av)) av = 0;
        int a = av < 0 ? 0 : av > 255 ? 255 : (int)av; double ms = tweenMs(c, env);
        if (ms > 0) { double to[1] = {a}; return tween(o, 2, to, 1, ms, env, c); }
        if ((o->alpha < 0 ? 255 : o->alpha) != a) { o->alpha = a; redraw(); }
        return S_OK;
    }
    if (IS("setObjColor")) {
        Obj *o = objOf(idArg(c, 0, env), c); char cl[8]; colorArg(c->args.v[1], env, cl); double ms = tweenMs(c, env);
        if (ms > 0) { double to[3]; hexRgb(cl, to); return tween(o, 5, to, 3, ms, env, c); }
        if (strcmp(o->color, cl)) { strcpy(o->color, cl); redraw(); }
        return S_OK;
    }
    if (IS("setObjOverlay")) {
        Obj *o = objOf(idArg(c, 0, env), c); char cl[8]; colorArg(c->args.v[1], env, cl);
        double av = floor(numArg(c->args.v[2], env) + 0.5); if (!isfinite(av)) av = 0; int a = av < 0 ? 0 : av > 255 ? 255 : (int)av;
        double ms = tweenMs(c, env);
        if (ms > 0) { if (!o->hasOv || !o->ovA) { o->hasOv = 1; strcpy(o->ovColor, cl); o->ovA = 0; } double to[4]; hexRgb(cl, to); to[3] = a; return tween(o, 4, to, 4, ms, env, c); }
        Tw *pw = twOf(o, 4); if (pw) twEnd(pw);
        if (!o->hasOv || strcmp(o->ovColor, cl) || o->ovA != a) { o->hasOv = 1; strcpy(o->ovColor, cl); o->ovA = a; redraw(); }
        return S_OK;
    }
    if (IS("setGlow")) {
        Obj *o = objOf(idArg(c, 0, env), c); char cl[8]; colorArg(c->args.v[1], env, cl); double st = numArg(c->args.v[2], env);
        if (!(st >= 0)) { char *s = fmt_any(v_num(st)); RT(c->args.v[2], "빛 번짐 세기는 0 이상이어야 합니다 (받은 값: %s)", s); }
        int ng = st > 0;
        if (o->hasGlow != ng || (ng && (strcmp(o->glowColor, cl) || o->glowS != st))) { o->hasGlow = ng; if (ng) { strcpy(o->glowColor, cl); o->glowS = st; } redraw(); }
        return S_OK;
    }
    if (IS("rotateObj")) {
        Obj *o = objOf(idArg(c, 0, env), c); double a = numArg(c->args.v[1], env); if (!isfinite(a)) a = 0; double ms = numArg(c->args.v[2], env);
        if (!(ms >= 0)) { char *s = fmt_any(v_num(ms)); RT(c->args.v[2], "돌리는 시간은 0 이상이어야 합니다 (받은 값: %s)", s); }
        Tw *p = twOf(o, 3); double to = (p ? p->to[0] : o->angle) + a;
        if (ms > 0) { double t1[1] = {to}; return tween(o, 3, t1, 1, ms, env, c); }
        if (p) twEnd(p);
        if (o->angle != to) { setAng(o, to); redraw(); }
        return S_OK;
    }
    if (IS("setRenderLimit")) {
        double r = numArg(c->args.v[0], env);
        if (!(r >= 0)) { char *s = fmt_any(v_num(r)); RT(c->args.v[0], "그리기 반지름은 0 이상이어야 합니다 (받은 값: %s) — 0 = 제한 없음", s); }
        renderLim = r; redraw(); return S_OK;
    }
    if (IS("setObjRenderable") || IS("setObjRenderableOut")) {   /* 화면 2배 범위 밖에서도 얼리지 않음 (어디서나 그리기 준비) · Out = 되돌림 */
        Obj *o = objOf(idArg(c, 0, env), c); int on = IS("setObjRenderable");
        if (o->rAny != on) { o->rAny = on; o->frz = 0; redraw(); }
        return S_OK;
    }
    if (IS("disableObj") || IS("enableObj")) {
        Obj *o = objOf(idArg(c, 0, env), c); int off = IS("disableObj");
        if (o->cam && off) RT(c, "카메라 '%s' 는 비활성화할 수 없습니다", o->id);
        if (!!o->off == off) return S_OK;
        o->off = off; if (off) offOn = 1;
        redraw(); if (!off) physStart(); return S_OK;
    }
    if (IS("setTxtContent")) {
        Obj *o = objOf(idArg(c, 0, env), c); char *v = strArg(c->args.v[1], env);
        textOf(o, c); if (strcmp(o->text, v)) { free(o->text); o->text = v; redraw(); } else free(v);
        return S_OK;
    }
    if (IS("setTilemap")) {
        needObj(c);
        double pos[2]; mat12(c->args.v[0], env, pos); char *raw = strArg(c->args.v[1], env);
        const char *path = hm_get(&imgAlias, jb_in(raw));
        if (!path) { char *nn = path_resolve(raw, c->file); if (nn && proj_file(nn)) path = proj_file(nn)->path; free(nn); }
        if (!path || !jb_is_tl(path)) RT(c->args.v[1], "'%s' 은(는) 타일맵(.tl)이 아닙니다 (mag.importFile(\"경로.tl\") save as (\"%s\"); 로 이름을 붙이거나 .tl 경로를 쓰세요)", raw, raw);
        int r = tilemapPlace(raw, path, pos[0], pos[1], c); free(raw); return r;
    }
    if (IS("setObjLayer")) {
        Obj *o = objOf(idArg(c, 0, env), c); int k = i32(numArg(c->args.v[1], env));
        if (o->layer != k || !layerOn) { o->layer = k; o->hasLayer = 1; layerOn = 1; redraw(); }
        return S_OK;
    }
    if (IS("ascendObjLayer")) {
        Obj *o = objOf(idArg(c, 0, env), c); int k = i32(numArg(c->args.v[1], env));
        IdSet seen = {0}; Obj **st = jb_alloc(sizeof(Obj*) * 16); int ns = 0, cs_ = 16; st[ns++] = o;
        while (ns) {
            Obj *x = st[--ns]; if (is_has(&seen, x->id)) continue; is_add(&seen, x->id); x->layer += k; x->hasLayer = 1;
            IdSet *ks = setOf(&kids, x->id, 0);
            if (ks) for (int i = ks->n - 1; i >= 0; i--) { Obj *m = obj_get(ks->v[i]); if (m) { if (ns == cs_) { cs_ *= 2; st = jb_realloc(st, sizeof(Obj*) * cs_); } st[ns++] = m; } }
        }
        free(st); free(seen.v); layerOn = 1; redraw(); return S_OK;
    }
    if (IS("tagObj")) {
        Obj *o = objOf(idArg(c, 0, env), c); char *tg = strArg(c->args.v[1], env);
        if (!*tg || strpbrk(tg, "<>")) RT(c->args.v[1], "태그 이름은 비어 있거나 < > 가 들어갈 수 없습니다 — 받은 값: \"%s\"", tg);
        const char *it = jb_in(tg); free(tg);
        for (int i = 0; i < o->ntags; i++) if (o->tags[i] == it) return S_OK;
        o->tags = jb_realloc((void *)o->tags, sizeof(char*) * (o->ntags + 1)); o->tags[o->ntags++] = it;
        return S_OK;
    }
    if (IS("cloneObj")) {   /* dis.cloneObj("원본", "새 id"); — 모양 · 위치 · 크기 · 색 · 글자 · 태그 · 충돌 · 부모를 복사하고 귀속 코드를 처음부터 (변수는 처음 값 · 자식 · 움직이는 중인 것은 복사하지 않음) */
        needObj(c);
        Obj *s = objOf(idArg(c, 0, env), c); const char *id = idArg(c, 1, env);
        if (!*id) RT(c->args.v[1], "새 오브젝트 id 가 비어 있습니다");
        if (isTagId(id)) RT(c->args.v[1], "새 id 에는 태그 (\"<태그>\") 를 쓸 수 없습니다");
        camName(id, c);
        if (s->cam || s->spk) RT(c, "카메라 · 스피커는 복제할 수 없습니다 ('%s')", s->id);
        if (obj_has(id)) RT(c->args.v[1], "'%s' 오브젝트가 이미 있습니다 — 복제는 새 id 로 만듭니다", id);
        Obj *o = obj_new(id, s->kind); *o = *s; o->id = id; o->dead = 0; o->rc = NULL; o->an = NULL; o->bst = NULL; o->soft = softDup(s->soft); if (o->soft) softAny = 1;
        o->insts = NULL; o->ninsts = 0; o->colN = 0; o->colWith = NULL; o->hits = NULL; o->isTrig = 0; o->trigId = "";
        o->text = s->text ? jb_strdup(s->text) : NULL; o->fitT = NULL; o->fitOk = 0;
        if (s->npts) { o->pts = jb_alloc(sizeof(double[2]) * s->npts); memcpy(o->pts, s->pts, sizeof(double[2]) * s->npts); }
        if (s->ntags) { o->tags = jb_alloc(sizeof(char*) * s->ntags); memcpy((void *)o->tags, s->tags, sizeof(char*) * s->ntags); }
        if (s->nscenes) { o->scenes = jb_alloc(sizeof(int) * s->nscenes); memcpy(o->scenes, s->scenes, sizeof(int) * s->nscenes); }
        if (s->kind == OK_F3D) RT(c, "'%s' 은(는) 3D 모델의 면이라 복제할 수 없습니다 — 모델 ('%s') 을 복제하십시오", s->id, s->m3 ? s->m3->owner : "?");
        if (o->parent) is_add(setOf(&kids, o->parent, 1), o->id);
        obj_set(o);
        if (s->kind == OK_M3D && s->m3) {   /* 3D 모델: 면 (id_k) 도 새 id 로 (색 · 투명도 · 텍스쳐 그대로) */
            o->m3 = jb_alloc(sizeof(M3)); *o->m3 = *s->m3; o->m3->fids = jb_alloc(sizeof(char *) * (s->m3->nf ? s->m3->nf : 1));
            { M3 *m = o->m3; m->svm = NULL; m->svN = 0; m->svKey = 0; m->fco = NULL; m->fcg = 0; m->slc = NULL; m->slcKey = 0; m->dvl = NULL; m->ndvl = m->cdvl = 0; m->dvf = NULL; m->dvKey = 0; m->lodCur = m->lodPrev = 0; }   /* (0.10.1) 빛 · 그림자 캐시는 따로 (같이 쓰면 한쪽이 놓을 때 다른 쪽이 놓인 것을 읽음) */
            for (int k = 0; k < s->m3->nf; k++) {
                char *t = jb_fmt("%s_%d", id, k + 1); o->m3->fids[k] = jb_in(t); free(t);
                Obj *sf = obj_get(s->m3->fids[k]); Obj *f = faceNew(o, k, sf ? sf->color : s->color, NULL);
                if (sf) { f->hasTex = sf->hasTex; f->tex = sf->tex; f->texRot = sf->texRot; f->alpha = sf->alpha; if (sf->ntags) { f->tags = jb_alloc(sizeof(char*) * sf->ntags); f->ntags = sf->ntags; memcpy((void *)f->tags, sf->tags, sizeof(char*) * sf->ntags); } }
            }
        }
        redraw();
        if (o->hasCol) physKick(o);
        Inst **made = jb_alloc(sizeof(Inst*) * (s->ninsts + 1)); int nm = 0;
        for (int i = 0; i < s->ninsts; i++) if (!s->insts[i]->rt) { Inst *in = initInst(o, s->insts[i]->path); if (in) made[nm++] = in; }
        for (int i = 0; i < nm; i++) if (!made[i]->tk->dead) startInst(o, made[i]);
        free(made);
        return S_OK;
    }
    if (IS("removeObj")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        if (o->kind == OK_M3D && o->m3) for (int k = 0; k < o->m3->nf; k++) { Obj *f = obj_get(o->m3->fids[k]); if (f && f->kind == OK_F3D) { IdSet *fk = setOf(&kids, o->id, 0); if (fk) is_del(fk, f->id); obj_delete(f->id); } }
        if (o->kind == OK_F3D) RT(c, "'%s' 은(는) 3D 모델의 면이라 따로 지울 수 없습니다 — 모델 ('%s') 을 지우거나 투명도를 0 으로", o->id, o->m3 ? o->m3->owner : "?");
        An *a = animOf(o->id); if (a) animEnd(a);
        for (int i = 0; i < nTw; i++) if (tweens[i]->active && tweens[i]->o == o) twEnd(tweens[i]);
        if (o->parent) { IdSet *ks = setOf(&kids, o->parent, 0); if (ks) is_del(ks, o->id); }
        IdSet *ks = setOf(&kids, o->id, 0); if (ks) for (int i = 0; i < ks->n; i++) { Obj *ch = obj_get(ks->v[i]); if (ch) ch->parent = NULL; }
        hm_del(&kids, o->id); obj_delete(o->id);
        unlinkAll(o->id);
        for (int i = 0; i < o->ninsts; i++) o->insts[i]->tk->dead = 1;
        if (trigAny) FOR_OBJ(t) if (t->trigId == o->id) { if (!t->trigHold) { t->isTrig = 0; t->trigId = ""; } }
        redraw(); return S_OK;
    }
    if (IS("enableScreenScale") || IS("disableScreenScale")) { rd_screen_scale(IS("enableScreenScale")); return S_OK; }
    if (IS("setResol")) {   /* dis.setResol(짧은 쪽) — 0 = 화면에 맞춤 (기본) · 웹과 같은 문구 */
        double v = evn(c->args.v[0], env); int n = (int)v;
        if (!(n == 0 || (n >= 16 && n <= 100000))) RT(c->args.v[0], "setResol 의 값은 0 (화면에 맞춤) 이나 16 ~ 100000 입니다 (받은 값: %d)", n);
        rd_set_resol(n); redraw(); return S_OK;
    }
    if (IS("setParent")) {
        char *a = strArg(c->relChild, env), *b = strArg(c->relParent, env);
        Obj *ch = objOf(rid(a), c->relChild), *pa = objOf(rid(b), c->relParent); free(a); free(b);
        if (ch == pa) RT(c, "오브젝트 '%s' 을(를) 자기 자신의 부모로 할 수 없습니다", ch->id);
        if (isAncestor(ch->id, pa->id)) RT(c, "'%s' 은(는) 이미 '%s' 의 자식이라 부모로 할 수 없습니다 (순환)", pa->id, ch->id);
        if (ch->parent) { IdSet *ks = setOf(&kids, ch->parent, 0); if (ks) is_del(ks, ch->id); }
        ch->parent = pa->id; is_add(setOf(&kids, pa->id, 1), ch->id);
        if (pa->ui && !ch->ui) { uiTree(ch); redraw(); }
        return S_OK;
    }
    if (IS("setFont")) {
        char *v = strArg(c->args.v[0], env);
        const char *path = c->fontPath ? c->fontPath : hm_get(&imgAlias, jb_in(v));
        if (!path) { char *nn = path_resolve(v, c->file); if (nn && proj_file(nn)) path = proj_file(nn)->path; free(nn); }
        if (!path) RT(c->args.v[0], "'%s' 은(는) 글꼴 경로나 이름이 아닙니다 (프로젝트 안 .ttf 경로 · mag.importFile 로 붙인 이름)", v);
        if (!jb_is_ttf(path)) RT(c->args.v[0], "setFont 은 .ttf · .otf 글꼴 파일만 씁니다: %s", path);
        if (!rd_set_font(path)) RT(c->args.v[0], "글꼴 '%s' 을(를) 읽지 못했습니다 (손상되었거나 .ttf 가 아님)", path);
        gfx_font_changed(); redraw(); free(v); return S_OK;
    }
    if (IS("setVsync")) { rd_set_vsync(evn(c->args.v[0], env) != 0); return S_OK; }
    if (IS("setFullscreen")) { rd_set_fullscreen(evn(c->args.v[0], env) != 0); return S_OK; }   /* (0.10.1) dis · oje.setFullscreen(bit) */   /* (0.10.1) dis · oje.setVsync(bit) */
    if (IS("setDisplayColor")) {
        char *h = strArg(c->args.v[0], env);
        if (!jb_hex_ok(h)) RT(c, "색은 헥스코드여야 합니다 (예: \"#1e90ff\") — 받은 값: \"%s\"", h);
        snprintf(bgColor, sizeof bgColor, "#%s", h[0] == '#' ? h + 1 : h); skf(SCN); memcpy(BGS[SCN], bgColor, 8); rd_set_bg(bgColor); free(h);
        return S_OK;
    }
    if (IS("setupObject")) { sceneKind(c, c->oje ? 8 : 4); *skf(SCN) |= 2; rt_sys(c->oje ? "obJector: 오브젝트 기능 활성화" : "DisPlayer: 오브젝트 기능 활성화"); return S_OK; }
    if (IS("setObject")) {
        needObj(c);
        const char *id = idArg(c, 1, env);
        if (!*id) RT(c->args.v[1], "오브젝트 id 가 비어 있습니다");
        C.curObj = obj_get(id);
        double pos[2], scale[2]; char color[8];
        mat12(c->args.v[0], env, pos); mat12(c->args.v[2], env, scale); colorArg(c->args.v[3], env, color);
        C.curObj = NULL;
        Obj *old = obj_get(id);
        if (old && old->kind == OK_RECT && !strcmp(old->color, color) && old->pos[0] == pos[0] && old->pos[1] == pos[1] && old->scale[0] == scale[0] && old->scale[1] == scale[1]) return S_OK;
        Obj *no = obj_new(id, OK_RECT); no->pos[0] = pos[0]; no->pos[1] = pos[1]; no->scale[0] = scale[0]; no->scale[1] = scale[1]; strcpy(no->color, color); velNew(no, old);
        keepRel(old, no); camName(id, c); obj_set(no); redraw(); if (!old) born(no, c); return S_OK;
    }
    if (IS("setText")) {
        needObj(c);
        const char *id = idArg(c, 2, env);
        if (!*id) RT(c->args.v[2], "글자 오브젝트 id 가 비어 있습니다");
        Obj *old = obj_get(id); C.curObj = old;
        double pos[2]; mat12(c->args.v[0], env, pos); char *text = strArg(c->args.v[1], env); double size = numArg(c->args.v[3], env);
        int outline = numArg(c->args.v[4], env) != 0; char color[8]; colorArg(c->args.v[5], env, color);
        C.curObj = NULL;
        if (!(size > 0)) { char *s = fmt_any(v_num(size)); RT(c->args.v[3], "폰트 크기는 0 보다 커야 합니다 (받은 값: %s)", s); }
        old = obj_get(id);
        if (old && old->kind == OK_TEXT && !strcmp(old->text, text) && old->size == size && old->outline == outline && !strcmp(old->color, color) && old->pos[0] == pos[0] && old->pos[1] == pos[1]) { free(text); return S_OK; }
        Obj *no = obj_new(id, OK_TEXT); no->text = text; no->size = size; no->outline = outline; strcpy(no->color, color); no->pos[0] = pos[0]; no->pos[1] = pos[1]; no->scale[0] = 0; no->scale[1] = size; velNew(no, old);
        keepRel(old, no); camName(id, c); obj_set(no); redraw(); if (!old) born(no, c); return S_OK;
    }
    if (IS("setTextNudge") || IS("setObjNudge")) {
        Obj *o = objOf(idArg(c, 0, env), c); char *v = strArg(c->args.v[1], env); int nx, ny, ok = jb_parse_nudge(v, &nx, &ny);
        if (IS("setTextNudge") && o->kind != OK_TEXT) RT(c, "'%s' 은(는) 글자 오브젝트가 아니라 기준점을 바꿀 수 없습니다 (dis.setText 로 만든 오브젝트만)", o->id);
        if (!ok) RT(c->args.v[1], "기준점은 \"center\" · \"left\" · \"right\" · \"top\" · \"bottom\" 또는 \"top left\" 처럼 둘을 합친 것입니다 (받은 값: \"%s\")", v);
        free(v);
        if (o->hasNud && o->nud[0] == nx && o->nud[1] == ny) return S_OK;
        if (nx || ny) { o->hasNud = 1; o->nud[0] = nx; o->nud[1] = ny; } else o->hasNud = 0;
        if (o->hasCol) physKick(o); redraw(); return S_OK;
    }
    if (IS("nudgeObj")) {
        Obj *o = objOf(idArg(c, 0, env), c); double side[2]; mat12(c->args.v[1], env, side); double gx = numArg(c->args.v[2], env), gy = numArg(c->args.v[3], env);
        if (!disOn) RT(c, "화면이 없습니다 — 먼저 dis.setDisplay(); 를 실행하세요");
        if (o->kind == OK_TEXT) fitText(o);
        double W, H; rd_size(&W, &H); double w = fabs(o->scale[0]), h = fabs(o->scale[1]);
        double ox = nudX(o), oy = nudY(o);
        double m[2] = {(side[0] != 0 ? -W / 2 + gx + w / 2 : W / 2 - gx - w / 2) - ox, (side[1] != 0 ? H / 2 - gy - h / 2 : -H / 2 + gy + h / 2) - oy};
        setPos(o, m); return S_OK;
    }
    if (IS("setObjScale") || IS("setObjPos")) {
        Obj *o = objOf(idArg(c, 0, env), c); double m[2];
        C.curObj = o; mat12(c->args.v[1], env, m); C.curObj = NULL;
        double ms = tweenMs(c, env);
        if (ms > 0) { if (IS("setObjPos")) return moveAnim(o, m, ms, 1, easeOf(c, env), env, c); return tween(o, 1, m, 2, ms, env, c); }
        if (IS("setObjPos")) setPos(o, m); else setScale(o, m);
        return S_OK;
    }
    if (IS("moveObj")) {
        Obj *o = objOf(idArg(c, 0, env), c); double to[2];
        C.curObj = o; mat12(c->toExpr, env, to); C.curObj = NULL;
        double ms = c->forExpr ? numArg(c->forExpr, env) : 0;
        if (ms < 0) { char *s = fmt_any(v_num(ms)); RT(c->forExpr, "이동 시간은 0 이상이어야 합니다 (받은 값: %s)", s); }
        if (ms == 0) { if (!pathBlocked(o, to)) setPos(o, to); return S_OK; }
        return moveAnim(o, to, ms, 0, easeOf(c, env), env, c);
    }
    if (IS("moveEase")) {
        Obj *o = objOf(idArg(c, 0, env), c); double to[2];
        C.curObj = o; mat12(c->args.v[1], env, to); C.curObj = NULL;
        int ez = easeTypeArg(c, env); double ms = easeMs(c, env);
        if (ms == 0) { if (!pathBlocked(o, to)) setPos(o, to); return S_OK; }
        return moveAnim(o, to, ms, 0, ez, env, c);
    }
    if (IS("getVar")) {
        Obj *o = objOf(idArg(c, 0, env), c); char *nm = strArg(c->args.v[1], env); int key, idx[2];
        if (!jb_parse_objvar(nm, &key, idx)) RT(c, "getVar 이름은 coord(position) · scale · color · text 중 하나입니다 — 받은 값: \"%s\"", nm);
        Value val; int ty;
        if (o->kind == OK_TEXT) fitText(o);
        if (idx[0]) {
            if (key == K_COLOR || key == K_TEXT || key == K_TRIGID) RT(c, "%s 에는 [행, 열] 성분이 없습니다", key == K_COLOR ? "color" : key == K_TEXT ? "text" : "trigid");
            if (key == K_ISTRIG) RT(c, "istrig 에는 [행, 열] 성분이 없습니다");
            double *m = propMat(o, key);
            if (idx[0] != 1) RT(c, "행렬의 행 번호 %d 이(가) 범위(1~1)를 벗어났습니다", idx[0]);
            if (idx[1] < 1 || idx[1] > 2) RT(c, "행렬의 열 번호 %d 이(가) 범위(1~2)를 벗어났습니다", idx[1]);
            val = v_num(m[idx[1] - 1]); ty = TY_FLOAT;
        } else if (key == K_COLOR) { val = v_str(o->color); ty = TY_STRING; }
        else if (key == K_ISTRIG) { val = v_num(trigOf(o, c)->isTrig); ty = TY_BIT; }
        else if (key == K_TRIGID) { val = v_str(trigOf(o, c)->trigId ? o->trigId : ""); ty = TY_STRING; }
        else if (key == K_TEXT) { val = v_str(textOf(o, c)); ty = TY_STRING; }
        else { val = matv(propMat(o, key)); ty = TY_MATRIX; }
        Slot *sl = slot_of(c->asInfo, c->asName, env, c);
        if (ty == TY_MATRIX ? (sl->ty != TY_MATRIX || sl->v.k != V_MAT || sl->v.u.m->r != 1 || sl->v.u.m->c != 2) : !jb_assignable(sl->ty, ty))
            RT(c, "%s 값을 변수 '%s' 에 넣을 수 없습니다", ty == TY_MATRIX ? "matrix[1, 2]" : ty_name(ty), c->asName);
        Value nv = co(val, sl->ty); v_free(&val); v_free(&sl->v); sl->v = nv; free(nm);
        return S_OK;
    }
    return S_OK;
}
#undef IS

/* ---------- 사용자 라이브러리 (JDH) 의 오브젝트 접근 — "objects.read" · "objects.write" (에디터의 JBEXT 와 같은 뜻) ---------- */
extern void jdh__fail(const char *fmt, ...);
static Obj *xobj(const char *id) { if (!objOn || !id) return NULL; Obj *o = obj_get(jb_in(id)); if (o && o->kind == OK_TEXT) fitText(o); return o; }
static Obj *xobjW(const char *id) { Obj *o = xobj(id); if (!o) jdh__fail("오브젝트 '%s' 이(가) 없습니다", id ? id : ""); return o; }
static int xout(const double *m, double *a, double *b) { if (a) *a = m[0]; if (b) *b = m[1]; return 1; }
static int xstr(const char *v, char *out, int n) { if (out && n > 0) snprintf(out, (size_t)n, "%s", v); return (int)strlen(v); }
int jdh_obj_exists(const char *id) { return xobj(id) != NULL; }
int jdh_obj_pos(const char *id, double *x, double *y) { Obj *o = xobj(id); return o ? xout(o->pos, x, y) : 0; }
int jdh_obj_scale(const char *id, double *w, double *h) { Obj *o = xobj(id); return o ? xout(o->scale, w, h) : 0; }
int jdh_obj_vel(const char *id, double *x, double *y) { Obj *o = xobj(id); return o ? xout(o->vel, x, y) : 0; }
int jdh_obj_color(const char *id, char *out, int n) { Obj *o = xobj(id); return o ? xstr(o->color, out, n) : -1; }
int jdh_obj_text(const char *id, char *out, int n) { Obj *o = xobj(id); return o && o->kind == OK_TEXT ? xstr(o->text ? o->text : "", out, n) : -1; }
void jdh_obj_set_pos(const char *id, double x, double y) { Obj *o = xobjW(id); double m[2] = {x, y}; if (isfinite(x) && isfinite(y)) setPos(o, m); }
void jdh_obj_set_scale(const char *id, double w, double h) { Obj *o = xobjW(id); double m[2] = {w, h}; if (isfinite(w) && isfinite(h)) setScale(o, m); }
void jdh_obj_set_vel(const char *id, double x, double y) { Obj *o = xobjW(id); if (!isfinite(x) || !isfinite(y)) return; o->vel[0] = x; o->vel[1] = y; physKick(o); }
void jdh_obj_set_color(const char *id, const char *c) {
    Obj *o = xobjW(id);
    if (!c || !jb_hex_ok(c)) jdh__fail("색은 헥스코드여야 합니다 (예: \"#ff8800\") — 받은 값: \"%s\"", c ? c : "");
    const char *h = c[0] == '#' ? c + 1 : c; char cl[8];
    if (strlen(h) == 3) snprintf(cl, 8, "#%c%c%c%c%c%c", h[0], h[0], h[1], h[1], h[2], h[2]); else snprintf(cl, 8, "#%s", h);
    if (strcmp(cl, o->color)) { strcpy(o->color, cl); redraw(); }
}
void jdh_obj_set_text(const char *id, const char *t) {
    Obj *o = xobjW(id);
    if (o->kind != OK_TEXT) jdh__fail("'%s' 은(는) 글자 오브젝트가 아니라 Text 가 없습니다 (dis.setText 로 만든 오브젝트만)", o->id);
    if (!t) t = "";
    if (strcmp(o->text, t)) { free(o->text); o->text = jb_strdup(t); redraw(); }
}
void jdh__redraw(void) { redraw(); }

void gfx_init(void) { ID_CAM_DEFAULT = jb_in("cam.default"); }
void gfx_end(void) { au_stop_all(); }
#ifdef JB_WASM
int gfx_co_entry(void (*fn)(void *), void *ud) { if (fn == instRun) { instRun(ud); return 1; } return 0; }   /* run.c 의 rt_co_entry */
#endif

/* ======================= KefRame (키프레임 · 애니메이션 · 뼈 · wakppuBall 하위 · Use KefRame call kef;) =======================
 *   경로: 포인트 (dis.setPoint · oje.setPoint) → kef.setKeyFrame → kef.setObjKef([kf…], "obj", "route") — 오브젝트는 첫 키프레임에서 지금 자리만큼 떨어진 채 따라감
 *         경로 = 키프레임을 잇는 꺾은선 · setMiddlePoint = 두 키프레임 사이에 끼움 · setCurve = 세 점을 지나는 y = A + B(x − C)ⁿ (1 = 원호)
 *         moveasKef = 경로를 따라 (접선 방향 빠르기 · 이징) 움직임 — 그 프레임의 경로 이동량만 더함 (충돌 · 코드로 밀린 만큼은 그대로 남음)
 *   애니메이션: setAnim (받는 오브젝트) · setPoint (ms) · setPointMovement (1 위치 · 2 회전 · 3 크기 · 4 피벗 — 절대값) · playAnim · stopAnim · setSpeed
 *         값은 '쉼 틀' (setAnim 때의 자리) 기준 — 오브젝트 (묶음) 가 물리 · 코드로 움직이면 그만큼 틀이 따라감
 *         파트 = "묶음.부분" (예: ParkHakDong.Head → 오브젝트 Head) · 묶음 파트는 그 안 부분을 모두 함께 · 겹치면 나중에 시작한 애니메이션이 이김
 *   뼈: setBone(부모, 자식, 강도) — 자식이 부모 파트의 움직임을 강도만큼 따라감 (1 = 그대로 · 0 = 안 따라감)
 *   이벤트: 지난 포인트 · 키프레임 id 를 그 오브젝트의 대기열에 (kef.event("id") 가 하나씩 꺼냄 · 없으면 "") */
typedef struct { const char *id; double v[3]; const char *part; int col; } KVec;   /* part = setVectorOf (그 파트를 따라감) */
typedef struct { const char *id; int h, n; const char *q[64]; } KEvq;
typedef struct { const char *a, *b, *c; double n; } KCurve;
typedef struct { const char *a, *b, *m; } KMid;
typedef struct { const char *id, *obj; const char **kf; int nk; double off[3]; double s; int moving, ease; double s0, s1, t0, dur; } KRoute;
typedef struct { const char *part; const char *p1, *p2; int ty, ease; double a[3], b[3]; const char *axis; double ang; double t1, t2; } KTrack;
typedef struct { const char *id, *owner; const char **pid; double *pms; int np; KTrack *tr; int ntr; const char *anchor; double speed, clean; } KAnim;   /* clean = setClearMotion 창 반지름 ms (0 = 끔 · 0.9.10) */
typedef struct { const char *id; double c0[3], Q0[9], s0[3]; } KLeaf;
typedef struct { const char *oid; int isGrp; double o0[3], G0[9], pivDef[3]; int *li, nli; } KPart;
typedef struct { const char *id; int d3; double P0[3], Rw[9], tw[3], lastP[3], lastR[9]; KLeaf *L; int nl; KPart *P; int np; const char **anims; int nanims; } KRig;
typedef struct { const char *id; KRig *rig; int n; int *li; double (*c)[3], (*Q)[9], (*s)[3]; } KPose;
typedef struct { KRig *rig; KAnim *A; const char *aid; double t; int alive, dir; const char **up; double *pt; int nup; KPose *to; double (*fc)[3], (*fQ)[9], (*fs)[3]; double pms, pt0; } KInst;
typedef struct { const char *a, *b; double k; } KBone;
typedef struct { const char *id; double sp; } KSpd;
static KVec *KV; static int nKV; static const char **KKF; static int nKKF; static KEvq *KEQ; static int nKEQ;
static KCurve *KCV; static int nKCV; static KMid *KMD; static int nKMD; static KRoute *KRT; static int nKRT;
static KAnim *KAN; static int nKAN; static KRig **KRG; static int nKRG; static KPose *KPS; static int nKPS;
static KInst *KIN; static int nKIN; static KBone *KBN; static int nKBN; static KSpd *KSP; static int nKSP; static double kefLast = -1;
#define KGROW(arr, n) (arr = jb_realloc(arr, sizeof(*(arr)) * ((n) + 1)), memset(&(arr)[n], 0, sizeof(*(arr))), &(arr)[(n)++])
static const double KI9[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
static void kefEmit(const char *obj, const char *ev) {
    KEvq *q = NULL; for (int i = 0; i < nKEQ; i++) if (KEQ[i].id == obj) { q = &KEQ[i]; break; }
    if (!q) { q = KGROW(KEQ, nKEQ); q->id = obj; }
    if (q->n == 64) { q->h = (q->h + 1) % 64; q->n--; }   /* 가득 차면 가장 오래된 것을 버림 */
    q->q[(q->h + q->n) % 64] = ev; q->n++;
}
static const double *kVecOf(const char *id);
Value kef_query(Node *e, Env *env) {   /* kef.event("id") · kef.vec.id.X */
    if (e->kefQ == 2) { const double *v = kVecOf(jb_in(e->args.v[0]->str)); if (!v) RT(e, "벡터 '%s' 이(가) 없습니다 (kef.setVector … 로 먼저 만듭니다)", e->args.v[0]->str); return v_num(v[e->args.v[1]->str[0] - 'X']); }
    char *s = strArg(e->args.v[0], env); const char *id = jb_in(s); free(s);
    for (int i = 0; i < nKEQ; i++) if (KEQ[i].id == id && KEQ[i].n) { const char *r = KEQ[i].q[KEQ[i].h]; KEQ[i].h = (KEQ[i].h + 1) % 64; KEQ[i].n--; return v_str(r); }
    return v_str("");
}
static int kIsKf(const char *id) { for (int i = 0; i < nKKF; i++) if (KKF[i] == id) return 1; return 0; }
static void kObjP(Obj *o, double *p) { p[0] = o->pos[0]; p[1] = o->pos[1]; p[2] = o->m3 ? o->m3->z : 0; }
static int kPt(const char *id, double *p) { Obj *o = obj_get(id); if (!o) return 0; kObjP(o, p); return 1; }
static void kMoveBy(Obj *o, const double *d) {
    if (o->m3) bodyMove(o, d); else movePos(o, o->pos[0] + d[0], o->pos[1] + d[1]);
    redraw();
}
static Obj *kMakePt(const char *id, const double *p, Node *c) {
    Obj *o = obj_get(id);
    if (o) { double q[3], d[3]; kObjP(o, q); for (int a = 0; a < 3; a++) d[a] = p[a] - q[a]; if (!o->m3) d[2] = 0; kMoveBy(o, d); return o; }
    if (*skf(SCN) & 8) { o = obj_new(id, OK_M3D); o->m3 = jb_calloc(sizeof(M3)); o->m3->point = 1; o->m3->sz = 1; o->m3->z = p[2]; }
    else o = obj_new(id, OK_NONE);
    o->scale[0] = o->scale[1] = 1; o->pos[0] = p[0]; o->pos[1] = p[1]; obj_set(o); born(o, c); redraw(); return o;
}
static int kefDisPoint(Node *c, Env *env) {   /* dis.setPoint([x, y], "id") — 보이지 않는 2D 포인트 (다시 쓰면 옮김) */
    const char *id = idArg(c, 0, env); double p[3] = {0, 0, 0}; mat12(c->args.v[1], env, p);
    if (!*id) RT(c, "오브젝트 id 가 비어 있습니다");
    if (strchr(id, '<') || strchr(id, '>')) RT(c, "id 에 < > 는 쓸 수 없습니다");
    Obj *o = obj_get(id); if (o && o->kind != OK_NONE) RT(c, "'%s' 은(는) 이미 포인트가 아닌 오브젝트입니다", id);
    kMakePt(id, p, c); return S_OK;
}
/* ---- 작은 수학 ---- */
static void kAxR(const double *ax, double deg, double *R) {
    double L = sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]); if (L < 1e-12) { memcpy(R, KI9, sizeof KI9); return; }
    double k[3] = {ax[0] / L, ax[1] / L, ax[2] / L}, a = deg * D2R, c = cos(a), s = sin(a), t = 1 - c;
    double M[9] = {t * k[0] * k[0] + c, t * k[0] * k[1] - s * k[2], t * k[0] * k[2] + s * k[1], t * k[0] * k[1] + s * k[2], t * k[1] * k[1] + c, t * k[1] * k[2] - s * k[0], t * k[0] * k[2] - s * k[1], t * k[1] * k[2] + s * k[0], t * k[2] * k[2] + c};
    memcpy(R, M, sizeof M);
}
static void kRotPow(const double *R, double k, double *O) {   /* 회전 R 을 k 만큼 (축은 같고 각만 k 배) */
    double tr = R[0] + R[4] + R[8], c = (tr - 1) / 2; if (c > 1) c = 1; if (c < -1) c = -1; double a = acos(c);
    if (a < 1e-9) { memcpy(O, KI9, sizeof KI9); return; }
    double ax[3] = {R[7] - R[5], R[2] - R[6], R[3] - R[1]}, L = sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    if (L < 1e-9) {   /* 180° 가까이: 대각에서 축 */
        ax[0] = sqrt(fmax(0, (R[0] + 1) / 2)); ax[1] = sqrt(fmax(0, (R[4] + 1) / 2)); ax[2] = sqrt(fmax(0, (R[8] + 1) / 2));
        if (R[1] < 0) ax[1] = -ax[1]; if (R[2] < 0) ax[2] = -ax[2];
    }
    kAxR(ax, a / D2R * k, O);
}
static void kRz(double deg, double *R) { double a = deg * D2R, c = cos(a), s = sin(a); double M[9] = {c, -s, 0, s, c, 0, 0, 0, 1}; memcpy(R, M, sizeof M); }
static void kGet(Obj *o, double *c, double *Q, double *s) {
    kObjP(o, c);
    if (o->m3) { rotMat(o->m3->rot, Q); s[0] = o->scale[0]; s[1] = o->scale[1]; s[2] = o->m3->sz; }
    else { kRz(o->angle, Q); s[0] = o->scale[0]; s[1] = o->scale[1]; s[2] = 1; }
}
static void kSet(Obj *o, const double *c, const double *Q, const double *s) {
    if (o->m3) {
        if (o->m3->body) {   /* 크기 (type 3) 를 충돌 크기에도 — 상자 · 공 · 무게 중심 어긋남 */
            M3 *m = o->m3; double s0[3] = {o->scale[0], o->scale[1], m->sz}, r[3];
            for (int a = 0; a < 3; a++) r[a] = fabs(s0[a]) > 1e-12 ? fabs(s[a] / s0[a]) : 1;
            if (fabs(r[0] - 1) + fabs(r[1] - 1) + fabs(r[2] - 1) > 1e-12) {
                for (int a = 0; a < 3; a++) { m->bsize[a] *= r[a]; m->boff[a] *= r[a]; }
                m->brad *= cbrt(r[0] * r[1] * r[2]);
            }
        }
        o->pos[0] = c[0]; o->pos[1] = c[1]; o->m3->z = c[2];
        double R0[9], df = 0; rotMat(o->m3->rot, R0); for (int q = 0; q < 9; q++) df = fmax(df, fabs(R0[q] - Q[q])); if (df > 1e-9) rotEul(Q, o->m3->rot);
        o->scale[0] = s[0]; o->scale[1] = s[1]; o->m3->sz = s[2];
    } else { movePos(o, c[0], c[1]); o->angle = atan2(Q[3], Q[0]) / D2R; o->scale[0] = s[0]; o->scale[1] = s[1]; }
}
/* ---- 경로 ---- */
static int kExpand(KRoute *R, const char **E, int cap) {   /* 키프레임 목록 + setMiddlePoint 로 끼운 점 */
    int n = 0;
    for (int i = 0; i < R->nk && n < cap; i++) {
        E[n++] = R->kf[i];
        if (i + 1 < R->nk) for (int m = 0; m < nKMD && n < cap; m++)
            if ((KMD[m].a == R->kf[i] && KMD[m].b == R->kf[i + 1]) || (KMD[m].b == R->kf[i] && KMD[m].a == R->kf[i + 1])) { E[n++] = KMD[m].m; break; }
    }
    return n;
}
static double kPw(double d, double n) { if (n == floor(n)) return pow(d, n); return d > 0 ? pow(d, n) : NAN; }
static double kFitR(const double *xs, const double *ys, double n, double C) {   /* A 를 지운 식: (yb − ya)(fc − fa) − (yc − ya)(fb − fa) = 0 (나눗셈 없음) */
    double fa = kPw(xs[0] - C, n), fb = kPw(xs[1] - C, n), fc = kPw(xs[2] - C, n);
    double r = (ys[1] - ys[0]) * (fc - fa) - (ys[2] - ys[0]) * (fb - fa), sc = fabs(fc - fa) + fabs(fb - fa);
    return isfinite(r) && sc > 0 ? r / sc : NAN;
}
static int kFit(const double *xs, const double *ys, double n, double *A, double *B, double *Cc) {   /* y = A + B (x − C)ⁿ 가 세 점을 지나게 */
    double lo = fmin(xs[0], fmin(xs[1], xs[2])), hi = fmax(xs[0], fmax(xs[1], xs[2])), sp = hi - lo; if (sp < 1e-9) return 0;
    double cmin = lo - 60 * sp, cmax = n == floor(n) ? hi + 60 * sp : lo - 1e-9 * sp, best = 1e300;
    int N = 6000, ok = 0; double pc = 0, pr = NAN;
    for (int i = 0; i <= N; i++) {
        double C = cmin + (cmax - cmin) * i / N, r = (n < 0 && C > lo - 1e-9 && C < hi + 1e-9) ? NAN : kFitR(xs, ys, n, C);   /* 유리곡선: 사이에 극 (끊김) 이 없어야 */
        if (isfinite(r) && isfinite(pr) && ((r <= 0) != (pr <= 0))) {
            double l = pc, h = C, rl = pr;
            for (int it = 0; it < 80; it++) { double m = (l + h) / 2, rm = kFitR(xs, ys, n, m); if (!isfinite(rm)) break; if ((rm <= 0) == (rl <= 0)) { l = m; rl = rm; } else h = m; }
            double m = (l + h) / 2, fa = kPw(xs[0] - m, n), fb = kPw(xs[1] - m, n), fc = kPw(xs[2] - m, n), b;
            b = fabs(fc - fa) > fabs(fb - fa) ? (ys[2] - ys[0]) / (fc - fa) : (ys[1] - ys[0]) / (fb - fa);
            double a = ys[0] - b * fa, err = fabs(a + b * fb - ys[1]) + fabs(a + b * fc - ys[2]);
            if (isfinite(err) && err < best && err < 1e-6 * (1 + sp + fabs(ys[1]) + fabs(ys[2]))) { best = err; *A = a; *B = b; *Cc = m; ok = 1; }
        }
        pc = C; pr = r;
    }
    return ok;
}
static int kCurvePts(const double *a, const double *b, const double *c, double n, double (*out)[3], int *mid) {   /* a → b → c 를 잇는 곡선 점 (a 빼고 c 까지) · b 의 자리 = out[*mid] */
    const int H = 24; int k = 0; double ab[3], ac[3], nrm[3];
    for (int q = 0; q < 3; q++) { ab[q] = b[q] - a[q]; ac[q] = c[q] - a[q]; }
    cross3(ab, ac, nrm); double nl = sqrt(dot3g(nrm, nrm));
    if (nl < 1e-9) return 0;   /* 한 줄 위 = 곧은 선 */
    for (int q = 0; q < 3; q++) nrm[q] /= nl;
    if (n == 1) {   /* 원호: 외접원 (a → b → c 가 n = ab × ac 둘레로 도는 쪽이라 각은 0 < θb < θc) */
        double ab2 = dot3g(ab, ab), ac2 = dot3g(ac, ac), u[3], w[3], cc[3], x1[3], x2[3];
        cross3(nrm, ab, x1); cross3(ac, nrm, x2); for (int q = 0; q < 3; q++) cc[q] = (ac2 * x1[q] + ab2 * x2[q]) / (2 * nl);
        double R = sqrt(dot3g(cc, cc)); if (R < 1e-9) return 0;
        for (int q = 0; q < 3; q++) u[q] = -cc[q] / R; cross3(nrm, u, w);
        double pb[3], pcv[3]; for (int q = 0; q < 3; q++) { pb[q] = ab[q] - cc[q]; pcv[q] = ac[q] - cc[q]; }
        double thb = atan2(dot3g(pb, w), dot3g(pb, u)), thc = atan2(dot3g(pcv, w), dot3g(pcv, u));
        if (thb < 0) thb += 2 * M_PI; if (thc < 0) thc += 2 * M_PI; if (thc < thb) thc += 2 * M_PI;
        for (int i = 1; i <= 2 * H; i++) {
            double th = i <= H ? thb * i / H : thb + (thc - thb) * (i - H) / H;
            for (int q = 0; q < 3; q++) out[k][q] = a[q] + cc[q] + R * (cos(th) * u[q] + sin(th) * w[q]);
            if (i == H) { *mid = k; for (int q = 0; q < 3; q++) out[k][q] = b[q]; } if (i == 2 * H) for (int q = 0; q < 3; q++) out[k][q] = c[q];
            k++;
        }
        return k;
    }
    /* 평면 안 틀: y = 세계 위쪽 (2D 는 화면 y) 을 평면에 비춘 쪽 · x = y × n */
    double up[3] = {0, 1, 0}, yv[3], xv[3]; double d = dot3g(up, nrm); for (int q = 0; q < 3; q++) yv[q] = up[q] - d * nrm[q];
    double yl = sqrt(dot3g(yv, yv)); if (yl < 1e-6) { double f[3] = {0, 0, 1}; d = dot3g(f, nrm); for (int q = 0; q < 3; q++) yv[q] = f[q] - d * nrm[q]; yl = sqrt(dot3g(yv, yv)); }
    for (int q = 0; q < 3; q++) yv[q] /= yl; cross3(yv, nrm, xv);
    double xs[3] = {0, dot3g(ab, xv), dot3g(ac, xv)}, ys[3] = {0, dot3g(ab, yv), dot3g(ac, yv)}, A, B, C;
    if (!kFit(xs, ys, n, &A, &B, &C)) return -1;
    for (int seg = 0; seg < 2; seg++) {
        double x0 = xs[seg], x1 = xs[seg + 1];
        for (int i = 1; i <= H; i++) { double x = x0 + (x1 - x0) * i / H, y = A + B * kPw(x - C, n); for (int q = 0; q < 3; q++) out[k][q] = a[q] + x * xv[q] + y * yv[q]; if (seg == 0 && i == H) { *mid = k; for (int q = 0; q < 3; q++) out[k][q] = b[q]; } if (seg == 1 && i == H) for (int q = 0; q < 3; q++) out[k][q] = c[q]; k++; }
    }
    return k;
}
static double kCurveN(const char *a, const char *b, const char *c) { for (int i = nKCV - 1; i >= 0; i--) if (KCV[i].a == a && KCV[i].b == b && KCV[i].c == c) return KCV[i].n; return 0; }
/* 경로 꺾은선 (P · 누적 길이 S) · 키프레임 (E) 마다 꺾은선 자리 (V) */
static double (*KPP)[3]; static double *KPS_; static int capKP;
static int kPath(KRoute *R, const char **E, int *nE, int *V) {
    *nE = kExpand(R, E, 256); int n = 0;
    if (capKP < *nE * 50 + 4) { capKP = *nE * 50 + 4; KPP = jb_realloc(KPP, sizeof(*KPP) * capKP); KPS_ = jb_realloc(KPS_, sizeof(double) * capKP); }
    for (int i = 0; i < *nE; i++) {
        double p[3] = {0, 0, 0}; kPt(E[i], p);
        if (i == 0) { memcpy(KPP[n], p, sizeof p); V[0] = n++; }
        if (i + 2 < *nE) {
            double cn = kCurveN(E[i], E[i + 1], E[i + 2]);
            if (cn != 0) {
                double b[3] = {0, 0, 0}, c[3] = {0, 0, 0}; kPt(E[i + 1], b); kPt(E[i + 2], c); int mid = 0;
                int k = kCurvePts(p, b, c, cn, KPP + n, &mid);
                if (k > 0) { V[i + 1] = n + mid; n += k; V[i + 2] = n - 1; i++; continue; }
            }
        }
        if (i + 1 < *nE) { double q[3] = {0, 0, 0}; kPt(E[i + 1], q); memcpy(KPP[n], q, sizeof q); V[i + 1] = n++; }
    }
    KPS_[0] = 0; for (int i = 1; i < n; i++) { double d[3]; for (int q = 0; q < 3; q++) d[q] = KPP[i][q] - KPP[i - 1][q]; KPS_[i] = KPS_[i - 1] + sqrt(dot3g(d, d)); }
    return n;
}
static void kPathAt(int n, double s, double *p) {
    if (n <= 0) { p[0] = p[1] = p[2] = 0; return; }
    if (s <= 0 || n == 1) { memcpy(p, KPP[0], sizeof(double) * 3); return; }
    if (s >= KPS_[n - 1]) { memcpy(p, KPP[n - 1], sizeof(double) * 3); return; }
    int lo = 0, hi = n - 1; while (hi - lo > 1) { int m = (lo + hi) / 2; if (KPS_[m] <= s) lo = m; else hi = m; }
    double L = KPS_[hi] - KPS_[lo], k = L > 1e-12 ? (s - KPS_[lo]) / L : 0; for (int q = 0; q < 3; q++) p[q] = KPP[lo][q] + (KPP[hi][q] - KPP[lo][q]) * k;
}
static KRoute *kRouteOf(const char *id) { for (int i = 0; i < nKRT; i++) if (KRT[i].id == id) return &KRT[i]; return NULL; }
static void kRouteStep(double now) {
    for (int r = 0; r < nKRT; r++) {
        KRoute *R = &KRT[r]; if (!R->moving) continue;
        Obj *o = obj_get(R->obj); if (!o) { R->moving = 0; continue; }
        const char *E[256]; int V[256], nE, n = kPath(R, E, &nE, V);
        double k = R->dur > 0 ? (now - R->t0) / R->dur : 1; if (k > 1) k = 1; if (k < 0) k = 0;
        double q = R->ease > 0 && k < 1 ? jb_ease(R->ease, k) : k, sN = R->s0 + (R->s1 - R->s0) * q, sO = R->s, a[3], b[3];
        kPathAt(n, sO, a); kPathAt(n, sN, b); double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        if (d[0] || d[1] || d[2]) kMoveBy(o, d);
        for (int i = 0; i < nE; i++) { double sk = KPS_[V[i]]; if ((sN > sO && sk > sO && sk <= sN) || (sN < sO && sk < sO && sk >= sN)) kefEmit(R->obj, E[i]); }
        R->s = sN; if (k >= 1) R->moving = 0;
    }
}
/* ---- 애니메이션 · 뼈 ---- */
static KAnim *kAnimOf(const char *id) { for (int i = 0; i < nKAN; i++) if (KAN[i].id == id) return &KAN[i]; return NULL; }
static double kPartSpeed(const char *p) { for (int i = 0; i < nKSP; i++) if (KSP[i].id == p) return KSP[i].sp; return 1; }
static Obj *kPartObj(const char *part);
static const double *kVecOf(const char *id) {
    for (int i = 0; i < nKV; i++) if (KV[i].id == id) {
        KVec *K = &KV[i]; Obj *o = K->part ? kPartObj(K->part) : NULL;
        if (o) { double R[9]; if (o->m3) rotMat(o->m3->rot, R); else kRz(o->angle, R); for (int q = 0; q < 3; q++) K->v[q] = R[q * 3 + K->col]; }
        return K->v;
    }
    return NULL;
}
static void kRestOf(KRig *G, const double *c, const double *Q, double *cr, double *Qr) {   /* 세계 → 쉼 틀 (W⁻¹) */
    double d[3]; for (int q = 0; q < 3; q++) d[q] = c[q] - G->P0[q] - G->tw[q];
    mvRT(G->Rw, d, cr); for (int q = 0; q < 3; q++) cr[q] += G->P0[q];
    if (Qr) m9tmul(G->Rw, Q, Qr);
}
static int kLeafIx(KRig *G, Obj *o) {
    for (int i = 0; i < G->nl; i++) if (G->L[i].id == o->id) return i;
    KLeaf *L = KGROW(G->L, G->nl); L->id = o->id; double c[3], Q[9]; kGet(o, c, Q, L->s0); kRestOf(G, c, Q, L->c0, L->Q0); return G->nl - 1;
}
static void kLeavesOf(KRig *G, Obj *o, int **li, int *n) {
    if (o->m3 && o->m3->grp) { JGrp *J = o->m3->grp; for (int i = 0; i < J->n; i++) kLeavesOf(G, J->ch[i], li, n); return; }
    *li = jb_realloc(*li, sizeof(int) * (*n + 1)); (*li)[(*n)++] = kLeafIx(G, o);
}
static Obj *kPartObj(const char *pid) { Obj *o = obj_get(pid); if (o) return o; const char *d = strchr(pid, '.'); return d ? obj_get(jb_in(d + 1)) : NULL; }
static KPart *kPartOf(KRig *G, const char *pid) {
    Obj *o = kPartObj(pid); if (!o) return NULL;
    for (int i = 0; i < G->np; i++) if (G->P[i].oid == o->id) return &G->P[i];
    KPart *P = KGROW(G->P, G->np); P->oid = o->id; P->isGrp = o->m3 && o->m3->grp;
    double c[3], Q[9], s[3]; kGet(o, c, Q, s); kRestOf(G, c, Q, P->o0, P->G0);
    if (o->m3 && !P->isGrp) for (int q = 0; q < 3; q++) P->pivDef[q] = o->m3->boff[q] + o->m3->bcom[q];
    kLeavesOf(G, o, &P->li, &P->nli); return P;
}
static void kRigSnapAll(KRig *G, Obj *o) { kPartOf(G, o->id); if (o->m3 && o->m3->grp) for (int i = 0; i < o->m3->grp->n; i++) kRigSnapAll(G, o->m3->grp->ch[i]); }
static KRig *kRigOf(const char *id, int make, Node *c) {
    for (int i = 0; i < nKRG; i++) if (KRG[i]->id == id) return KRG[i];
    if (!make) return NULL;
    Obj *o = obj_get(id); if (!o) RT(c, "오브젝트 '%s' 이(가) 없습니다", id);
    KRig *G = jb_calloc(sizeof(KRig)); G->id = id; G->d3 = o->m3 != NULL; kObjP(o, G->P0); memcpy(G->lastP, G->P0, sizeof G->P0);
    memcpy(G->Rw, KI9, sizeof KI9); if (o->m3) rotMat(o->m3->rot, G->lastR); else kRz(o->angle, G->lastR);
    kRigSnapAll(G, o);
    KRG = jb_realloc(KRG, sizeof(KRig *) * (nKRG + 1)); KRG[nKRG++] = G; return G;
}
static int kRigHas(KRig *G, const char *anim) { for (int i = 0; i < G->nanims; i++) if (G->anims[i] == anim) return 1; return 0; }
static void kRigAdd(KRig *G, const char *anim) { if (kRigHas(G, anim)) return; G->anims = jb_realloc(G->anims, sizeof(char *) * (G->nanims + 1)); G->anims[G->nanims++] = anim; }
static double kPointMs(KAnim *A, const char *p) { for (int i = 0; i < A->np; i++) if (A->pid[i] == p) return A->pms[i]; return NAN; }
static double kAnimMax(KAnim *A) { double m = 0; for (int i = 0; i < A->np; i++) m = fmax(m, A->pms[i]); return m; }
typedef struct { double A[9], t[3], Rot[9], f[3], piv[3]; int on; } KT;
static double kEaseK(int e, double k) { return e > 0 && k > 0 && k < 1 ? jb_ease(e, k) : k; }
/* 한 파트의 값 (type ty) 을 시각 t 에서: 처음 구간 전 = base · 구간 안 = 보간 · 구간 뒤 · 사이 = 마지막 끝값 */
static int kTrackVal(KAnim *A, const char *part, int ty, double t, double *v, int dim) {
    int got = 0; double best = -1e300;
    for (int i = 0; i < A->ntr; i++) {
        KTrack *T = &A->tr[i]; if (T->part != part || T->ty != ty) continue;
        double t1 = fmin(T->t1, T->t2), t2 = fmax(T->t1, T->t2);
        if (t < t1 || t1 < best) continue;   /* 시작이 가장 늦은 (지금보다 앞선) 구간 */
        best = t1; got = 1; double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1; if (k > 1) k = 1; k = kEaseK(T->ease, k);
        for (int q = 0; q < dim; q++) v[q] = T->a[q] + (T->b[q] - T->a[q]) * k;
    }
    return got;
}
/* ---- 모션 클리닝 (0.9.10): kef.setClearMotion("애님") — 재생할 때 채널 값 (위치 · 회전 각 · 크기 · 피벗) 을 시간 창 (±KCLR ms · 이항 7 점 ≈ 가우스 σ 49 ms) 으로 평균
 *   키에서 꺾이는 빠르기 · 끊기는 이음새 · 짧은 떨림이 부드러워짐 · 처음 (0) 과 끝 (마지막 포인트) 에서는 창이 줄어 처음 · 끝 자세는 그대로 · 원본 키는 바뀌지 않음 (offClearMotion 으로 돌아감) */
#define KCLR 120.0
static const double KCW[7] = {1, 6, 15, 20, 15, 6, 1};
static double kClR(KAnim *A, double t) { if (!(A->clean > 0)) return 0; double mx = kAnimMax(A); return fmin(A->clean, fmin(t, mx - t)); }
static int kTrackValC(KAnim *A, const char *part, int ty, double t, double *v, int dim) {
    double r = kClR(A, t); if (!(r > 1e-6)) return kTrackVal(A, part, ty, t, v, dim);
    double base[3], acc[3] = {0, 0, 0}; int got = 0; memcpy(base, v, sizeof(double) * dim);
    for (int k = 0; k < 7; k++) { double tmp[3]; memcpy(tmp, base, sizeof(double) * dim); got |= kTrackVal(A, part, ty, t + (k - 3) * r / 3, tmp, dim); for (int q = 0; q < dim; q++) acc[q] += KCW[k] * tmp[q]; }
    if (got) for (int q = 0; q < dim; q++) v[q] = acc[q] / 64;
    return got;
}
static void kAxisVec(KRig *G, const char *ax, double *v) {
    v[0] = v[1] = v[2] = 0; if (!G->d3) { v[2] = 1; return; }
    if (!strcmp(ax, "X") || !strcmp(ax, "x")) v[0] = 1; else if (!strcmp(ax, "Y") || !strcmp(ax, "y")) v[1] = 1; else if (!strcmp(ax, "Z") || !strcmp(ax, "z")) v[2] = 1;
    else { const double *w = kVecOf(ax); if (w) memcpy(v, w, sizeof(double) * 3); }
}
static double kAxAng(KAnim *A, const char *part, const char *axis, double t) {   /* 그 축의 절대 각 — 시작 순으로: 각 구간의 시작각 = 같은 축의 앞 구간 끝각 (없으면 0) */
    double ang = 0, prevEnd = 0, best = -1e300;
    for (int pass = 0; pass < A->ntr; pass++) {
        KTrack *nx = NULL; double nt = 1e300;
        for (int i = 0; i < A->ntr; i++) { KTrack *T = &A->tr[i]; if (T->part != part || T->ty != 2 || T->axis != axis) continue; double t1 = fmin(T->t1, T->t2); if (t1 > best && t1 < nt) { nt = t1; nx = T; } }
        if (!nx) break; best = nt;
        double t1 = fmin(nx->t1, nx->t2), t2 = fmax(nx->t1, nx->t2);
        if (t < t1) break;
        double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1; if (k > 1) k = 1; k = kEaseK(nx->ease, k);
        ang = prevEnd + (nx->ang - prevEnd) * k; prevEnd = nx->ang;
    }
    return ang;
}
static double kAxAngC(KAnim *A, const char *part, const char *axis, double t) {
    double r = kClR(A, t); if (!(r > 1e-6)) return kAxAng(A, part, axis, t);
    double acc = 0; for (int k = 0; k < 7; k++) acc += KCW[k] * kAxAng(A, part, axis, t + (k - 3) * r / 3); return acc / 64;
}
static void kRotAt(KRig *G, KAnim *A, const char *part, double t, double *R) {   /* 축마다 (처음 나온 차례) 절대 각 보간 → 곱 */
    memcpy(R, KI9, sizeof KI9); const char *axes[16]; int na = 0;
    for (int i = 0; i < A->ntr && na < 16; i++) { KTrack *T = &A->tr[i]; if (T->part != part || T->ty != 2) continue; int f = 0; for (int j = 0; j < na; j++) if (axes[j] == T->axis) f = 1; if (!f) axes[na++] = T->axis; }
    for (int j = 0; j < na; j++) {
        double ang = kAxAngC(A, part, axes[j], t), ax[3], Rj[9], T9[9]; kAxisVec(G, axes[j], ax); kAxR(ax, ang, Rj); m9mul(Rj, R, T9); memcpy(R, T9, sizeof T9);
    }
}
static int kHasTrack(KAnim *A, const char *part) { for (int i = 0; i < A->ntr; i++) if (A->tr[i].part == part) return 1; return 0; }
static void kOwnT(KRig *G, KAnim *A, const char *part, double t, KT *T) {
    KPart *P = kPartOf(G, part); memset(T, 0, sizeof *T); memcpy(T->A, KI9, sizeof KI9); memcpy(T->Rot, KI9, sizeof KI9); T->f[0] = T->f[1] = T->f[2] = 1; if (!P) return;
    double piv[3]; memcpy(piv, P->pivDef, sizeof piv); double p[3]; memcpy(p, P->o0, sizeof p); double sc[3] = {1, 1, 1};
    if (A) { kTrackValC(A, part, 4, t, piv, 3); kTrackValC(A, part, 1, t, p, 3); if (kTrackValC(A, part, 3, t, sc, 3)) { Obj *o = kPartObj(part); if (o && !P->isGrp) { double s0[3] = {o->scale[0], o->scale[1], o->m3 ? o->m3->sz : 1}; KLeaf *L = &G->L[P->li[0]]; memcpy(s0, L->s0, sizeof s0); for (int q = 0; q < 3; q++) sc[q] = fabs(s0[q]) > 1e-12 ? sc[q] / s0[q] : 1; } } kRotAt(G, A, part, t, T->Rot); }
    if (!G->d3) p[2] = P->o0[2];
    double pw[3]; mvR(P->G0, piv, pw); for (int q = 0; q < 3; q++) T->piv[q] = P->o0[q] + pw[q];
    double D[9] = {sc[0], 0, 0, 0, sc[1], 0, 0, 0, sc[2]}, X[9], S[9]; m9mul(P->G0, D, X); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) S[i * 3 + j] = X[i * 3] * P->G0[j * 3] + X[i * 3 + 1] * P->G0[j * 3 + 1] + X[i * 3 + 2] * P->G0[j * 3 + 2];
    m9mul(T->Rot, S, T->A); double Ap[3]; mvR(T->A, T->piv, Ap);
    for (int q = 0; q < 3; q++) T->t[q] = -Ap[q] + T->piv[q] + (p[q] - P->o0[q]);
    memcpy(T->f, sc, sizeof sc); T->on = 1;
}
/* ---- 뼈 = 계층 (0.9.8): 코드로 부모 파트를 옮기거나 돌리면 뼈 자식이 (강도만큼) 관절 둘레로 따라옴 · 묶음이면 안의 것 전부 ---- */
static int kBoneKids(Obj *o) { if (!o || !nKBN) return 0; for (int b = 0; b < nKBN; b++) if (KBN[b].k > 0 && kPartObj(KBN[b].a) == o) return 1; return 0; }
static void kXfLeaf(Obj *c, const double *Rk, const double *J, const double *dJ) {   /* c (묶음이면 안의 것 전부) 를 J 둘레로 Rk 만큼 돌리고 dJ 만큼 옮김 */
    if (!c || !c->m3) return;
    if (c->m3->grp) { for (int i = 0; i < c->m3->grp->n; i++) kXfLeaf(c->m3->grp->ch[i], Rk, J, dJ); return; }
    double x[3] = {c->pos[0] - J[0], c->pos[1] - J[1], c->m3->z - J[2]}, y[3], R0[9], R1[9]; mvR(Rk, x, y);
    c->pos[0] = J[0] + y[0] + dJ[0]; c->pos[1] = J[1] + y[1] + dJ[1]; c->m3->z = J[2] + y[2] + dJ[2];
    rotMat(c->m3->rot, R0); m9mul(Rk, R0, R1); rotEul(R1, c->m3->rot);
}
static void kBoneFollow(Obj *o, const double *p0, const double *r0, int depth) {
    if (depth > 32) return;
    double R0[9], R1[9], R0T[9], Rd[9], loc[3] = {o->m3->boff[0] + o->m3->bcom[0], o->m3->boff[1] + o->m3->bcom[1], o->m3->boff[2] + o->m3->bcom[2]}, w0[3], J0[3], J1[3], d[3], e[3];
    rotMat(r0, R0); rotMat(o->m3->rot, R1); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) R0T[i * 3 + j] = R0[j * 3 + i]; m9mul(R1, R0T, Rd);
    mvR(R0, loc, w0); for (int q = 0; q < 3; q++) J0[q] = p0[q] + w0[q];   /* 부모 피벗 (관절) 의 옛 자리 → 새 자리 */
    double p1[3] = {o->pos[0], o->pos[1], o->m3->z}; for (int q = 0; q < 3; q++) d[q] = J0[q] - p0[q]; mvR(Rd, d, e); for (int q = 0; q < 3; q++) J1[q] = p1[q] + e[q];
    for (int b = 0; b < nKBN; b++) {
        if (KBN[b].k <= 0 || kPartObj(KBN[b].a) != o) continue; Obj *c = kPartObj(KBN[b].b); if (!c || c == o || !c->m3) continue;
        double k = fmin(KBN[b].k, 1), Rk[9], dJ[3]; kRotPow(Rd, k, Rk); for (int q = 0; q < 3; q++) dJ[q] = k * (J1[q] - J0[q]);
        double cp0[3] = {c->pos[0], c->pos[1], c->m3->z}, cr0[3]; memcpy(cr0, c->m3->rot, sizeof cr0);
        kXfLeaf(c, Rk, J0, dJ); if (c->m3->grp) grpCalc(c); grpCalcUp(c->m3->grp ? c : c);
        if (kBoneKids(c)) kBoneFollow(c, cp0, cr0, depth + 1);
    }
}
static int emuUnder(Obj *o, Obj *top) { for (; o; o = o->m3 ? o->m3->gpar : NULL) if (o == top) return 1; return 0; }
static void emuBones(Obj *top, char *out, int cap, int *L) {
    for (int b = 0; b < nKBN && *L < cap - 300; b++) { Obj *a = kPartObj(KBN[b].a), *c = kPartObj(KBN[b].b); if (!a || !c || !emuUnder(a, top) || !emuUnder(c, top)) continue;
        *L += snprintf(out + *L, cap - *L, "\nbone\t%s\t%s\t%g", KBN[b].a, KBN[b].b, KBN[b].k); }
}
static const char *kBoneParent(const char *child, double *k) { for (int i = 0; i < nKBN; i++) if (KBN[i].b == child) { *k = KBN[i].k; return KBN[i].a; } return NULL; }
static void kCompose(const KT *P, double k, const double *J, KT *C) {   /* C = P^k ∘ C (뼈: 관절 J 기준) */
    double Rk[9], TJ[3], tk[3]; kRotPow(P->Rot, k, Rk); mvR(P->A, J, TJ);
    double tg[3]; for (int q = 0; q < 3; q++) tg[q] = J[q] + k * (TJ[q] + P->t[q] - J[q]);
    double RJ[3]; mvR(Rk, J, RJ); for (int q = 0; q < 3; q++) tk[q] = tg[q] - RJ[q];
    double A2[9], R2[9], t2[3]; m9mul(Rk, C->A, A2); m9mul(Rk, C->Rot, R2); mvR(Rk, C->t, t2);
    memcpy(C->A, A2, sizeof A2); memcpy(C->Rot, R2, sizeof R2); for (int q = 0; q < 3; q++) C->t[q] = t2[q] + tk[q];
}
/* 한 애니메이션의 시각 (파트마다 pt) 에서 잎 (부분) 의 쉼 틀 자리 · 돌림 · 크기를 cb 로 */
typedef void (*KLeafCB)(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud);
static void kWriteCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud);
static void kDragWak(KRig *G, const char **parts, const KT *T, int np);
static void kEval(KRig *G, KAnim *A, const char **up, const double *pt, int nup, KLeafCB cb, void *ud) {
    const char *parts[128]; double tt[128]; int np = 0;
    for (int i = 0; i < nup && np < 128; i++) { parts[np] = up[i]; tt[np++] = pt[i]; }
    for (int grow = 1; grow && np < 128; ) {   /* 뼈로 이어진 자식 (트랙이 없어도) */
        grow = 0;
        for (int b = 0; b < nKBN && np < 128; b++) { int ha = -1, hb = 0; for (int i = 0; i < np; i++) { if (parts[i] == KBN[b].a) ha = i; if (parts[i] == KBN[b].b) hb = 1; } if (ha >= 0 && !hb) { parts[np] = KBN[b].b; tt[np++] = tt[ha]; grow = 1; } }
    }
    KT T[128]; for (int i = 0; i < np; i++) kOwnT(G, kHasTrack(A, parts[i]) ? A : NULL, parts[i], tt[i], &T[i]);
    int depth[128]; for (int i = 0; i < np; i++) { depth[i] = 0; const char *c = parts[i]; double k; for (int g = 0; g < 32 && (c = kBoneParent(c, &k)); g++) depth[i]++; }
    for (int d = 1; d < 32; d++) for (int i = 0; i < np; i++) if (depth[i] == d) {
        double k = 0; const char *pa = kBoneParent(parts[i], &k); int pi = -1; for (int j = 0; j < np; j++) if (parts[j] == pa) pi = j;
        if (pi >= 0 && T[pi].on && k > 0) { kCompose(&T[pi], fmin(k, 1), T[i].piv, &T[i]); T[i].on = 1; }
    }
    for (int i = 0; i < np; i++) {
        KPart *P = kPartOf(G, parts[i]); if (!P || !T[i].on) continue;
        for (int j = 0; j < P->nli; j++) {
            KLeaf *L = &G->L[P->li[j]]; double c[3], Q[9], s[3]; mvR(T[i].A, L->c0, c); for (int q = 0; q < 3; q++) { c[q] += T[i].t[q]; s[q] = L->s0[q] * T[i].f[q]; }
            m9mul(T[i].Rot, L->Q0, Q); cb(G, P->li[j], c, Q, s, ud);
        }
    }
    if (cb == kWriteCB) kDragWak(G, parts, T, np);
}
static Obj *KTOUCH[256]; static int nKTOUCH;
static void kWriteCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud);
/* 뼈 강도 k < 1 인 자식이 가변체이면: 관절에서 부모를 다 따라갔을 자리와 실제 자리의 차이만큼 그 가변체의 wak.addBone 점을 끎
 *   (관절에 가까운 뼈일수록 많이 · 반대쪽 끝은 그대로) — 뿌리는 부모에 붙어 있고 몸은 휘어짐 */
static void kDragWak(KRig *G, const char **parts, const KT *T, int np) {
    for (int b = 0; b < nKBN; b++) {
        int pi = -1, ci = -1; for (int i = 0; i < np; i++) { if (parts[i] == KBN[b].a) pi = i; if (parts[i] == KBN[b].b) ci = i; }
        if (pi < 0 || ci < 0 || !T[pi].on || !T[ci].on) continue;
        KPart *P = kPartOf(G, KBN[b].b); if (!P) continue;
        double k = fmin(fmax(KBN[b].k, 0), 1), J[3], PJ[3], CJ[3], g[3], gw[3], Jw[3], Jr[3];
        memcpy(J, T[ci].piv, sizeof J); mvR(T[pi].A, J, PJ); mvR(T[ci].A, J, CJ);
        for (int q = 0; q < 3; q++) { PJ[q] += T[pi].t[q]; CJ[q] += T[ci].t[q]; g[q] = k >= 1 ? 0 : PJ[q] - CJ[q]; Jr[q] = CJ[q] - G->P0[q]; }
        mvR(G->Rw, g, gw); mvR(G->Rw, Jr, Jw); for (int q = 0; q < 3; q++) Jw[q] += G->P0[q] + G->tw[q];
        for (int j = 0; j < P->nli; j++) {
            Obj *o = obj_get(G->L[P->li[j]].id); Soft *sf = o ? o->soft : NULL; if (!sf || !sf->deform || sf->nb <= 0) continue;
            double R[9], p[3], d[3], gl[3], Jl[3], kk[3], sc[3] = {o->scale[0], o->scale[1], o->m3 ? o->m3->sz : 1}, L = 0;
            if (o->m3) rotMat(o->m3->rot, R); else kRz(o->angle, R); kObjP(o, p);
            for (int q = 0; q < 3; q++) d[q] = Jw[q] - p[q];
            mvRT(R, d, Jl); mvRT(R, gw, gl); boneScale(o, kk);
            for (int a = 0; a < sf->dim; a++) L = fmax(L, fabs(sc[a]));
            for (int bb = 0; bb < sf->nb; bb++) {
                double bp[3] = {0, 0, 0}, dd = 0;
                for (int a = 0; a < sf->dim; a++) { double sa = fabs(sc[a]) > 1e-9 ? sc[a] : 1; bp[a] = sf->dim == 3 ? (sf->bq[bb][a] * sf->ext[a] + sf->lo[a]) * sa : (sf->bq[bb][a] - 0.5) / kk[a]; dd += (bp[a] - Jl[a]) * (bp[a] - Jl[a]); }
                double w = L > 0 ? fmax(0, 1 - sqrt(dd) / L) : 0;
                for (int a = 0; a < sf->dim; a++) sf->brr[bb][a] = (float)(w * gl[a] * kk[a]);
            }
            sf->shaped = 1; sf->idle = 0;
        }
    }
}
static void kWriteCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud) {
    (void)ud; Obj *o = obj_get(G->L[li].id); if (!o) return;
    double cw[3], Qw[9], d[3]; for (int q = 0; q < 3; q++) d[q] = c[q] - G->P0[q]; mvR(G->Rw, d, cw); for (int q = 0; q < 3; q++) cw[q] += G->P0[q] + G->tw[q];
    m9mul(G->Rw, Q, Qw); kSet(o, cw, Qw, s);
    if (nKTOUCH < 256) KTOUCH[nKTOUCH++] = o;
}
typedef struct { KPose *P; } KPoseUD;
static void kPoseCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud) {
    (void)G; KPose *P = ((KPoseUD *)ud)->P; int k = -1; for (int i = 0; i < P->n; i++) if (P->li[i] == li) k = i;
    if (k < 0) { k = P->n++; P->li = jb_realloc(P->li, sizeof(int) * P->n); P->c = jb_realloc(P->c, sizeof(*P->c) * P->n); P->Q = jb_realloc(P->Q, sizeof(*P->Q) * P->n); P->s = jb_realloc(P->s, sizeof(*P->s) * P->n); P->li[k] = li; }
    memcpy(P->c[k], c, sizeof(double) * 3); memcpy(P->Q[k], Q, sizeof(double) * 9); memcpy(P->s[k], s, sizeof(double) * 3);
}
static void kInstParts(KInst *I) {
    KAnim *A = I->A; I->nup = 0;
    for (int i = 0; i < A->ntr; i++) { int f = 0; for (int j = 0; j < I->nup; j++) if (I->up[j] == A->tr[i].part) f = 1; if (!f) { I->up = jb_realloc(I->up, sizeof(char *) * (I->nup + 1)); I->pt = jb_realloc(I->pt, sizeof(double) * (I->nup + 1)); I->up[I->nup] = A->tr[i].part; I->pt[I->nup++] = I->t; } }
}
static void kRigFollow(KRig *G) {   /* 물리 · 코드로 움직인 만큼 쉼 틀을 옮김 */
    Obj *o = obj_get(G->id); if (!o) return; double Pc[3], Rc[9], Rd[9], x[3], y[3]; kObjP(o, Pc); if (o->m3) rotMat(o->m3->rot, Rc); else kRz(o->angle, Rc);
    m9mul(Rc, (double[9]){G->lastR[0], G->lastR[3], G->lastR[6], G->lastR[1], G->lastR[4], G->lastR[7], G->lastR[2], G->lastR[5], G->lastR[8]}, Rd);
    double R2[9]; m9mul(Rd, G->Rw, R2); memcpy(G->Rw, R2, sizeof R2);
    for (int q = 0; q < 3; q++) x[q] = G->P0[q] + G->tw[q] - G->lastP[q]; mvR(Rd, x, y); for (int q = 0; q < 3; q++) G->tw[q] = y[q] + Pc[q] - G->P0[q];
}
static void kRigMark(KRig *G) { Obj *o = obj_get(G->id); if (!o) return; kObjP(o, G->lastP); if (o->m3) rotMat(o->m3->rot, G->lastR); else kRz(o->angle, G->lastR); }
static void kRegroup(void) {   /* 움직인 부분이 든 묶음을 아래부터 다시 셈 (무게 중심 · 부분 자리) */
    Obj *gs[256]; int dep[256], ng = 0;
    for (int i = 0; i < nKTOUCH; i++) for (Obj *p = KTOUCH[i]->m3 ? KTOUCH[i]->m3->gpar : NULL; p; p = p->m3->gpar) { int f = 0; for (int j = 0; j < ng; j++) if (gs[j] == p) f = 1; if (!f && ng < 256) { int d = 0; for (Obj *q = p->m3->gpar; q; q = q->m3->gpar) d++; gs[ng] = p; dep[ng++] = d; } }
    for (int d = 32; d >= 0; d--) for (int j = 0; j < ng; j++) if (dep[j] == d) grpCalc(gs[j]);
}
static void kAnchorSoft(KRig *G, KAnim *A) {   /* setAnimAnchor: 그 파트는 가변체 출렁임을 받지 않음 */
    if (!A || !A->anchor) return; KPart *P = kPartOf(G, A->anchor); if (!P) return;
    for (int j = 0; j < P->nli; j++) { Obj *o = obj_get(G->L[P->li[j]].id); Soft *s = o ? o->soft : NULL; if (s && s->u && s->v) { memset(s->u, 0, sizeof(float) * 3 * s->nn); memset(s->v, 0, sizeof(float) * 3 * s->nn); } }
}
static void kAnimStep(double now, double dt) {
    (void)now; if (!nKIN) return;
    for (int g = 0; g < nKRG; g++) { int on = 0; for (int i = 0; i < nKIN; i++) if (KIN[i].alive && KIN[i].rig == KRG[g]) on = 1; if (on) kRigFollow(KRG[g]); }
    nKTOUCH = 0;
    for (int i = 0; i < nKIN; i++) {
        KInst *I = &KIN[i]; if (!I->alive) continue; KRig *G = I->rig;
        if (I->to) {   /* loadPose: 지금 → 포즈 */
            double k = I->pms > 0 ? (now - I->pt0) / I->pms : 1; if (k > 1) k = 1;
            for (int j = 0; j < I->to->n; j++) {
                double c[3], Q[9], s[3], Rd[9], Rk[9]; for (int q = 0; q < 3; q++) { c[q] = I->fc[j][q] + (I->to->c[j][q] - I->fc[j][q]) * k; s[q] = I->fs[j][q] + (I->to->s[j][q] - I->fs[j][q]) * k; }
                double FT[9] = {I->fQ[j][0], I->fQ[j][3], I->fQ[j][6], I->fQ[j][1], I->fQ[j][4], I->fQ[j][7], I->fQ[j][2], I->fQ[j][5], I->fQ[j][8]};
                m9mul(I->to->Q[j], FT, Rd); kRotPow(Rd, k, Rk); m9mul(Rk, I->fQ[j], Q); kWriteCB(G, I->to->li[j], c, Q, s, NULL);
            }
            if (k >= 1) I->alive = 0;
            continue;
        }
        if (I->aid) I->A = kAnimOf(I->aid); KAnim *A = I->A; if (!A) { I->alive = 0; continue; } double mx = kAnimMax(A), t0 = I->t, sp = A->speed;   /* KAN 이 늘면 (realloc) 옛 주소가 무효 → id 로 다시 */
        I->t += dt * sp; if (I->t < 0) I->t = 0; if (I->t > mx) I->t = mx;
        for (int j = 0; j < I->nup; j++) { I->pt[j] += dt * sp * kPartSpeed(I->up[j]); if (I->pt[j] < 0) I->pt[j] = 0; if (I->pt[j] > mx) I->pt[j] = mx; }
        for (int p = 0; p < A->np; p++) { double m = A->pms[p]; if ((I->t > t0 && m > t0 && m <= I->t) || (I->t < t0 && m < t0 && m >= I->t)) kefEmit(G->id, A->pid[p]); }
        kEval(G, A, I->up, I->pt, I->nup, kWriteCB, NULL); kAnchorSoft(G, A);
    }
    kRegroup();
    for (int g = 0; g < nKRG; g++) kRigMark(KRG[g]);
    int w = 0; for (int i = 0; i < nKIN; i++) if (KIN[i].alive) KIN[w++] = KIN[i]; nKIN = w;
    if (nKTOUCH) redraw();
}
/* ---- 카메라 애니메이션 (0.9.8): kef.setAnim("cam.이름", "애님") — YunMint 카메라를 키프레임으로
 *   1 = 눈 자리 [x, y, z] · 2 = 돌림 (X 위아래 · Y 좌우 · Z 기울임 · 도 · 재생 시작 때 방향 기준) · 3 = 배율 (첫 칸) · 4 = 보는 곳 [x, y, z]
 *   끝에 닿으면 그 자리에 멈춤 (stopAnim 까지 · 시각이 그대로면 다시 쓰지 않아 코드로 더 움직일 수 있음) · followObj 가 켜져 있으면 보는 방향은 followObj 가 이김 */
typedef struct { const char *cam, *aid; KAnim *A; double t, last; int alive; double e0[3], a0[3], z0; } KCamI;
static KCamI *KCI; static int nKCI;
static int kCamIx(const char *owner) {
    if (!owner || strncmp(owner, "cam.", 4) || !yunOn) return -1; const char *nm = jb_in(owner + 4);
    for (int i = 0; i < nYun; i++) if (YUN[i].name == nm) return i; return -1;
}
static double kAngAt(KAnim *A, const char *part, char ax, double t) {   /* kRotAt 과 같은 셈 (축 하나 · 절대 각) */
    double ang = 0, prevEnd = 0, best = -1e300;
    for (int pass = 0; pass < A->ntr; pass++) {
        KTrack *nx = NULL; double nt = 1e300;
        for (int i = 0; i < A->ntr; i++) { KTrack *T = &A->tr[i]; if (T->part != part || T->ty != 2 || toupper((unsigned char)T->axis[0]) != ax || T->axis[1]) continue; double t1 = fmin(T->t1, T->t2); if (t1 > best && t1 < nt) { nt = t1; nx = T; } }
        if (!nx) break; best = nt; double t1 = fmin(nx->t1, nx->t2), t2 = fmax(nx->t1, nx->t2); if (t < t1) break;
        double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1; if (k > 1) k = 1; k = kEaseK(nx->ease, k); ang = prevEnd + (nx->ang - prevEnd) * k; prevEnd = nx->ang;
    }
    return ang;
}
static double kAngAtC(KAnim *A, const char *part, char ax, double t) {
    double r = kClR(A, t); if (!(r > 1e-6)) return kAngAt(A, part, ax, t);
    double acc = 0; for (int k = 0; k < 7; k++) acc += KCW[k] * kAngAt(A, part, ax, t + (k - 3) * r / 3); return acc / 64;
}
static void kCamStep(double dt) {
    int w = 0;
    for (int i = 0; i < nKCI; i++) {
        KCamI *I = &KCI[i]; int ix = kCamIx(I->cam); if (!I->alive || ix < 0) continue; KCI[w++] = *I; I = &KCI[w - 1];
        KAnim *A = I->A = kAnimOf(I->aid); if (!A) { w--; continue; } double mx = kAnimMax(A), t0 = I->t; I->t += dt * A->speed; if (I->t < 0) I->t = 0; if (I->t > mx) I->t = mx;
        for (int p = 0; p < A->np; p++) { double m = A->pms[p]; if ((I->t > t0 && m > t0 && m <= I->t) || (I->t < t0 && m < t0 && m >= I->t)) kefEmit(I->cam, A->pid[p]); }
        if (I->t == I->last) continue; I->last = I->t;
        Cam3 *k = ycam(ix); const char *pt = A->owner; double e[3], v[3], a[3];
        memcpy(e, I->e0, sizeof e); kTrackValC(A, pt, 1, I->t, e, 3); yunMoveTo(k, e);
        if (kTrackValC(A, pt, 3, I->t, v, 3) && v[0] > 0) k->zoom = v[0];
        if (kTrackValC(A, pt, 4, I->t, v, 3)) { memcpy(k->at, v, sizeof v); camFromEyeK(k); }
        else { a[0] = I->a0[0] + kAngAtC(A, pt, 'X', I->t); a[1] = I->a0[1] + kAngAtC(A, pt, 'Y', I->t); a[2] = I->a0[2] + kAngAtC(A, pt, 'Z', I->t); lookSet(k, a); }
        if (ix == yunMain) redraw();
    }
    nKCI = w;
}
static void kefStep(void) {
    if (!nKRT && !nKIN && !nKCI) { kefLast = -1; nKDRV = 0; return; }
    double now = perf_now(), dt = kefLast < 0 ? 0 : now - kefLast; if (dt > 100) dt = 100; kefLast = now;
    kRouteStep(now); kAnimStep(now, dt); kCamStep(dt);
    nKDRV = 0; for (int i = 0; i < nKIN && nKDRV < 64; i++) if (KIN[i].alive) { Obj *o = obj_get(KIN[i].rig->id); if (o) KDRV[nKDRV++] = o; }
}
static void kStrList(Node *a, Env *env, const char **out, int cap, int *n, Node *c, int want) {
    Value v = ev(a, env); if (v.k != V_LIST) RT(a, "[\"id\", …] 리스트가 필요합니다");
    *n = 0; for (int i = 0; i < v.u.l->n && *n < cap; i++) { Value *x = &v.u.l->items[i]; if (x->k != V_STR) RT(a, "리스트 항목은 id (문자열) 입니다"); out[(*n)++] = jb_in(x->u.s); }
    v_free(&v);
    if (want > 0 && *n != want) RT(c, "%s 의 리스트는 id %d개입니다 (받은 값: %d개)", c->name, want, *n);
}
#define IS(nm) (!strcmp(n, nm))
static int kefCall(Node *c, Env *env, const char *n) {
    int d3 = (*skf(SCN) & 8) != 0;
    if (IS("setKeyFrame")) { const char *id = idArg(c, 0, env); if (!obj_get(id)) RT(c, "포인트 '%s' 이(가) 없습니다 — dis.setPoint · oje.setPoint 로 먼저 만듭니다", id); if (!kIsKf(id)) { const char **p = KGROW(KKF, nKKF); *p = id; } return S_OK; }
    if (IS("setObjKef")) {
        const char *L[256]; int nl; kStrList(c->args.v[0], env, L, 256, &nl, c, 0); if (nl < 1) RT(c->args.v[0], "키프레임이 하나 이상 필요합니다");
        for (int i = 0; i < nl; i++) { if (!obj_get(L[i])) RT(c->args.v[0], "키프레임 '%s' 이(가) 없습니다", L[i]); if (!kIsKf(L[i])) RT(c->args.v[0], "'%s' 은(는) 키프레임이 아닙니다 — kef.setKeyFrame(\"%s\"); 을 먼저 씁니다", L[i], L[i]); }
        const char *obj = idArg(c, 1, env), *rid_ = idArg(c, 2, env); Obj *o = obj_get(obj); if (!o) RT(c, "오브젝트 '%s' 이(가) 없습니다", obj);
        KRoute *R = kRouteOf(rid_); if (!R) { R = KGROW(KRT, nKRT); R->id = rid_; }
        R->obj = obj; R->kf = jb_realloc(R->kf, sizeof(char *) * nl); memcpy(R->kf, L, sizeof(char *) * nl); R->nk = nl; R->moving = 0; R->s = 0;
        double p[3], k0[3]; kObjP(o, p); kPt(L[0], k0); for (int q = 0; q < 3; q++) R->off[q] = p[q] - k0[q];
        return S_OK;
    }
    if (IS("outObjKef")) { const char *rid_ = idArg(c, c->args.n == 3 ? 2 : 0, env); for (int i = 0; i < nKRT; i++) if (KRT[i].id == rid_) { KRT[i] = KRT[--nKRT]; break; } return S_OK; }
    if (IS("setObjAnchored") || IS("outObjAnchored")) {
        int on = IS("setObjAnchored"); Obj *o = objOf(idArg(c, 0, env), c);
        if (o->m3) { if (o->m3->gpar || o->m3->grp) { Obj *t = grpTop(o); t->m3->grp->uanch = on; grpCalc(t); } else o->m3->banch = on; M3 *m = dm(o); if (on) m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0; }
        else { o->anchored = on; if (on) o->vel[0] = o->vel[1] = 0; else physKick(o); }
        return S_OK;
    }
    if (IS("setMiddlePoint")) {
        const char *L[2]; int nl; kStrList(c->args.v[0], env, L, 2, &nl, c, 2); double p[3] = {0, 0, 0}; if (d3) mat13(c->args.v[1], env, p); else mat12(c->args.v[1], env, p);
        const char *id = idArg(c, 2, env); if (!*id) RT(c, "오브젝트 id 가 비어 있습니다");
        for (int i = 0; i < 2; i++) if (!kIsKf(L[i])) RT(c->args.v[0], "'%s' 은(는) 키프레임이 아닙니다", L[i]);
        kMakePt(id, p, c); if (!kIsKf(id)) { const char **q = KGROW(KKF, nKKF); *q = id; }
        KMid *M = KGROW(KMD, nKMD); M->a = L[0]; M->b = L[1]; M->m = id; return S_OK;
    }
    if (IS("setCurve")) {
        const char *L[3]; int nl; kStrList(c->args.v[0], env, L, 3, &nl, c, 3); double nn = numArg(c->args.v[1], env);
        if (nn == 0 || !isfinite(nn)) RT(c->args.v[1], "setCurve 의 type 0 은 쓸 수 없습니다 (1 = 원 · 2 이상 = n차 곡선 · -1 = 유리곡선 · 소수 = 무리곡선)");
        for (int i = 0; i < 3; i++) if (!kIsKf(L[i])) RT(c->args.v[0], "'%s' 은(는) 키프레임이 아닙니다", L[i]);
        if (nn != 1) {   /* 지금 자리로 곡선이 되는지 미리 (안 되면 오류 · 원은 늘 됨) */
            double a[3] = {0}, b[3] = {0}, cc[3] = {0}, tmp[64][3]; int mid; kPt(L[0], a); kPt(L[1], b); kPt(L[2], cc);
            if (kCurvePts(a, b, cc, nn, tmp, &mid) < 0) RT(c, "세 점 %s · %s · %s 을(를) 지나는 y = A + B(x − C)^%g 곡선이 없습니다 (소수 차수는 x − C > 0 · 유리곡선은 사이에 끊김이 없어야 함)", L[0], L[1], L[2], nn);
        }
        KCurve *K = KGROW(KCV, nKCV); K->a = L[0]; K->b = L[1]; K->c = L[2]; K->n = nn; return S_OK;
    }
    if (IS("telePortObj")) {
        const char *obj = idArg(c, 0, env), *kf = idArg(c, 1, env); Obj *o = objOf(obj, c);
        for (int r = 0; r < nKRT; r++) {
            KRoute *R = &KRT[r]; if (R->obj != obj) continue; const char *E[256]; int V[256], nE, np = kPath(R, E, &nE, V);
            for (int i = 0; i < nE; i++) if (E[i] == kf) { double p[3], cur[3], d[3]; kPathAt(np, KPS_[V[i]], p); kObjP(o, cur); for (int q = 0; q < 3; q++) d[q] = p[q] + R->off[q] - cur[q]; if (!d3) d[2] = 0; kMoveBy(o, d); R->s = KPS_[V[i]]; R->moving = 0; return S_OK; }
        }
        RT(c, "'%s' 이(가) 따라가는 경로에 키프레임 '%s' 이(가) 없습니다 (kef.setObjKef 로 먼저 묶습니다)", obj, kf);
    }
    if (IS("moveasKef")) {
        const char *obj = idArg(c, 0, env), *rid_ = idArg(c, 1, env); double sp = numArg(c->args.v[2], env); int ez = easeTypeAt(c, env, 3);
        KRoute *R = kRouteOf(rid_); if (!R) RT(c, "경로 '%s' 이(가) 없습니다 (kef.setObjKef([…], \"%s\", \"%s\"); 로 만듭니다)", rid_, obj, rid_);
        if (R->obj != obj) RT(c, "경로 '%s' 은(는) '%s' 에 묶여 있습니다 (받은 오브젝트: %s)", rid_, R->obj, obj);
        if (!(sp != 0) || !isfinite(sp)) RT(c->args.v[2], "빠르기는 0 이 아닌 수입니다 (음수 = 거꾸로)");
        const char *E[256]; int V[256], nE, np = kPath(R, E, &nE, V); double tot = np ? KPS_[np - 1] : 0, s1 = sp > 0 ? tot : 0;
        if (c->args.n == 5) { const char *dst = idArg(c, 4, env); int f = 0; for (int i = 0; i < nE; i++) if (E[i] == dst) { s1 = KPS_[V[i]]; f = 1; } if (!f) RT(c->args.v[4], "경로 '%s' 에 키프레임 '%s' 이(가) 없습니다", rid_, dst); }
        R->s0 = R->s; R->s1 = s1; R->t0 = perf_now(); R->dur = fabs(s1 - R->s) / fabs(sp) * 1000; R->ease = ez; R->moving = 1; return S_OK;
    }
    if (IS("setAnim")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env); if (!*aid) RT(c, "애니메이션 id 가 비어 있습니다");
        KAnim *A = kAnimOf(aid); if (A && A->owner != obj) RT(c, "애니메이션 '%s' 은(는) 이미 '%s' 의 것입니다 (다른 오브젝트에 쓰려면 kef.copyAnimTo)", aid, A->owner);
        if (!strncmp(obj, "cam.", 4) && kCamIx(obj) < 0) RT(c->args.v[0], "카메라 '%s' 이(가) 없습니다 (YunMint: yun.setUpCam(); 뒤 \"cam.default\" · yun.setCam(\"%s\"); 로 만든 \"cam.이름\")", obj + 4, obj + 4);
        if (!A) { A = KGROW(KAN, nKAN); A->id = aid; A->owner = obj; A->speed = 1; }
        if (kCamIx(obj) >= 0) return S_OK;   /* 카메라 애니메이션 = 틀 (rig) 없음 */
        kRigAdd(kRigOf(obj, 1, c), aid); return S_OK;
    }
    if (IS("setPoint")) {
        const char *pid = idArg(c, 0, env), *aid = idArg(c, 1, env); double ms = numArg(c->args.v[2], env); KAnim *A = kAnimOf(aid);
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다 — kef.setAnim(\"오브젝트\", \"%s\"); 을 먼저 씁니다", aid, aid);
        if (!(ms >= 0)) RT(c->args.v[2], "시각 (ms) 은 0 이상입니다");
        for (int i = 0; i < A->np; i++) if (A->pid[i] == pid) { A->pms[i] = ms; return S_OK; }
        A->pid = jb_realloc(A->pid, sizeof(char *) * (A->np + 1)); A->pms = jb_realloc(A->pms, sizeof(double) * (A->np + 1)); A->pid[A->np] = pid; A->pms[A->np++] = ms; return S_OK;
    }
    if (IS("setPointMovement")) {
        const char *part = idArg(c, 0, env), *L[2]; int nl; kStrList(c->args.v[1], env, L, 2, &nl, c, 2); int ty = (int)numArg(c->args.v[2], env);
        KAnim *A = NULL; for (int i = nKAN - 1; i >= 0 && !A; i--) if (!isnan(kPointMs(&KAN[i], L[0])) && !isnan(kPointMs(&KAN[i], L[1]))) A = &KAN[i];
        if (!A) RT(c->args.v[1], "포인트 '%s' · '%s' 이(가) 같은 애니메이션에 없습니다 (kef.setPoint(\"id\", \"애님\", ms); 로 먼저 만듭니다)", L[0], L[1]);
        int cam = kCamIx(A->owner) >= 0; if (cam && part != A->owner) RT(c->args.v[0], "카메라 애니메이션 '%s' 의 파트는 \"%s\" 입니다 (받은 값: %s)", A->id, A->owner, part);
        if (cam && ty == 2 && c->args.n == 7) { const char *ax = idArg(c, 3, env); if (strlen(ax) != 1 || !strchr("XYZxyz", ax[0])) RT(c->args.v[3], "카메라 회전 축은 \"X\" (위아래) · \"Y\" (좌우) · \"Z\" (기울임) 입니다 (받은 값: %s)", ax); }
        if (cam && !d3) RT(c, "카메라 애니메이션은 3D 장면 (obJector · YunMint) 에서 씁니다");
        if (!cam && !kPartObj(part)) RT(c->args.v[0], "파트 '%s' 의 오브젝트가 없습니다 (\"묶음.부분\" 꼴이면 '.' 뒤의 id 를 찾습니다)", part);
        if (ty < 1 || ty > 4) RT(c->args.v[2], "type 은 1 (위치) · 2 (회전) · 3 (크기) · 4 (피벗) 입니다");
        KTrack *T = KGROW(A->tr, A->ntr); T->part = part; T->p1 = L[0]; T->p2 = L[1]; T->ty = ty; T->t1 = kPointMs(A, L[0]); T->t2 = kPointMs(A, L[1]);
        if (ty == 2) {
            if (c->args.n != 7) { A->ntr--; RT(c, "type 2 (회전) 는 \"축\", 각도, 라디안 bit, 이징 을 씁니다"); }
            T->axis = idArg(c, 3, env); T->ang = numArg(c->args.v[4], env); if (numArg(c->args.v[5], env) != 0) T->ang /= D2R; T->ease = easeTypeAt(c, env, 6);
            if (strcmp(T->axis, "X") && strcmp(T->axis, "Y") && strcmp(T->axis, "Z") && strcmp(T->axis, "x") && strcmp(T->axis, "y") && strcmp(T->axis, "z") && !kVecOf(T->axis)) { A->ntr--; RT(c->args.v[3], "축은 \"X\" · \"Y\" · \"Z\" 또는 kef.setVector 로 만든 벡터 id 입니다 (받은 값: %s)", T->axis); }
        } else {
            if (c->args.n != 6) { A->ntr--; RT(c, "type %d 는 시작 · 끝 값과 이징을 씁니다", ty); }
            if (d3) { mat13(c->args.v[3], env, T->a); mat13(c->args.v[4], env, T->b); } else { mat12(c->args.v[3], env, T->a); mat12(c->args.v[4], env, T->b); if (ty == 3) T->a[2] = T->b[2] = 1; }
            T->ease = easeTypeAt(c, env, 5);
        }
        KRig *G = kRigOf(A->owner, 0, c); if (G) kPartOf(G, part);
        return S_OK;
    }
    if (IS("playAnim")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env); KAnim *A = kAnimOf(aid); if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid);
        int ci = kCamIx(obj);
        if (ci >= 0) {   /* 카메라: 지금 자리 · 방향 · 배율이 쉼 틀 (돌림의 기준) · 다시 재생 = 처음부터 (빠르기가 음수면 끝에서) */
            if (A->owner != obj) RT(c, "애니메이션 '%s' 은(는) '%s' 의 것입니다", aid, A->owner);
            for (int i = 0; i < nKCI; i++) if (KCI[i].cam == obj) KCI[i].alive = 0;
            KCamI *I = KGROW(KCI, nKCI); Cam3 *k = ycam(ci); I->cam = obj; I->aid = aid; I->A = A; I->alive = 1; I->t = A->speed < 0 ? kAnimMax(A) : 0; I->last = NAN;
            memcpy(I->e0, k->eye, sizeof I->e0); lookAngles(k, I->a0); I->z0 = k->zoom; YUN[ci].mv = YUN[ci].rv = 0; YUN[ci].follow = NULL;
            if (A->speed >= 0) for (int p = 0; p < A->np; p++) if (A->pms[p] == 0) kefEmit(obj, A->pid[p]);
            if (kefLast < 0) kefLast = perf_now(); kCamStep(0); return S_OK;
        }
        KRig *G = kRigOf(obj, 0, c); if (!G || !kRigHas(G, aid)) RT(c, "'%s' 은(는) 애니메이션 '%s' 을(를) 받지 않았습니다 (kef.setAnim · kef.copyAnimTo)", obj, aid);
        int dir = A->speed < 0 ? -1 : 1;
        for (int i = 0; i < nKIN; i++) if (KIN[i].alive && KIN[i].rig == G && KIN[i].aid == A->id && !KIN[i].to && KIN[i].dir != dir) {   /* 도는 중에 방향을 바꿔 다시 재생 = 그 자리에서 거꾸로 (처음으로 튀지 않음) */
            KIN[i].dir = dir; if (kefLast < 0) kefLast = perf_now(); return S_OK;
        }
        for (int i = 0; i < nKIN; i++) if (KIN[i].rig == G && KIN[i].aid == A->id) KIN[i].alive = 0;
        int w = 0; for (int i = 0; i < nKIN; i++) if (KIN[i].alive) KIN[w++] = KIN[i]; nKIN = w;
        KInst *I = KGROW(KIN, nKIN); I->rig = G; I->A = A; I->aid = A->id; I->alive = 1; I->dir = dir; I->t = dir < 0 ? kAnimMax(A) : 0; kInstParts(I);
        if (dir > 0) for (int p = 0; p < A->np; p++) if (A->pms[p] == 0) kefEmit(G->id, A->pid[p]);
        if (kefLast < 0) kefLast = perf_now();
        return S_OK;
    }
    if (IS("stopAnim")) {
        const char *obj = idArg(c, 0, env); const char *aid = c->args.n == 2 ? idArg(c, 1, env) : NULL;
        for (int i = 0; i < nKCI; i++) if (KCI[i].cam == obj && (!aid || KCI[i].aid == aid)) KCI[i].alive = 0;   /* .A 는 KAN 이 늘면 (realloc) 옛 주소 — id 로 */
        KRig *G = kRigOf(obj, 0, c); if (!G) return S_OK;
        int w = 0; for (int i = 0; i < nKIN; i++) if (!(KIN[i].rig == G && (!aid || KIN[i].aid == aid))) KIN[w++] = KIN[i]; nKIN = w; return S_OK;
    }
    if (IS("setSpeed")) {
        double sp = numArg(c->args.v[0], env); const char *id = idArg(c, 1, env); KAnim *A = kAnimOf(id);
        if (!isfinite(sp)) RT(c->args.v[0], "빠르기가 수가 아닙니다");
        if (A) { A->speed = sp; return S_OK; }
        for (int i = 0; i < nKSP; i++) if (KSP[i].id == id) { KSP[i].sp = sp; return S_OK; }
        KSpd *S = KGROW(KSP, nKSP); S->id = id; S->sp = sp; return S_OK;
    }
    if (IS("copyAnimTo")) {
        const char *aid = idArg(c, 0, env), *obj = idArg(c, 1, env); if (!kAnimOf(aid)) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid);
        kRigAdd(kRigOf(obj, 1, c), aid); return S_OK;
    }
    if (IS("setPose")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env); double ms = numArg(c->args.v[2], env); KAnim *A = kAnimOf(aid);
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid);
        KRig *G = kRigOf(obj, 0, c); if (!G || !kRigHas(G, aid)) RT(c, "'%s' 은(는) 애니메이션 '%s' 을(를) 받지 않았습니다", obj, aid);
        const char *pid = jb_in(c->asName); KPose *P = NULL; for (int i = 0; i < nKPS; i++) if (KPS[i].id == pid) P = &KPS[i];
        if (!P) { P = KGROW(KPS, nKPS); P->id = pid; } P->rig = G; P->n = 0;
        KInst tmp; memset(&tmp, 0, sizeof tmp); tmp.A = A; tmp.t = ms; kInstParts(&tmp); KPoseUD ud = {P};
        kEval(G, A, tmp.up, tmp.pt, tmp.nup, kPoseCB, &ud); free(tmp.up); free(tmp.pt); return S_OK;
    }
    if (IS("loadPose")) {
        const char *obj = idArg(c, 0, env), *pid = idArg(c, 1, env); double ms = tweenMs(c, env); KPose *P = NULL; for (int i = 0; i < nKPS; i++) if (KPS[i].id == pid) P = &KPS[i];
        if (!P) RT(c, "포즈 '%s' 이(가) 없습니다 (kef.setPose(…) as (\"%s\"); 로 만듭니다)", pid, pid);
        KRig *G = kRigOf(obj, 0, c); if (!G || G != P->rig) RT(c, "포즈 '%s' 은(는) '%s' 의 것입니다", pid, P->rig->id);
        kRigFollow(G); kRigMark(G);
        KInst *I = KGROW(KIN, nKIN); I->rig = G; I->to = P; I->alive = 1; I->pms = ms; I->pt0 = perf_now();
        I->fc = jb_alloc(sizeof(*I->fc) * (P->n + 1)); I->fQ = jb_alloc(sizeof(*I->fQ) * (P->n + 1)); I->fs = jb_alloc(sizeof(*I->fs) * (P->n + 1));
        for (int j = 0; j < P->n; j++) { Obj *o = obj_get(G->L[P->li[j]].id); double cw[3], Qw[9]; if (o) { kGet(o, cw, Qw, I->fs[j]); kRestOf(G, cw, Qw, I->fc[j], I->fQ[j]); } else { memcpy(I->fc[j], P->c[j], sizeof(double) * 3); memcpy(I->fQ[j], P->Q[j], sizeof(double) * 9); memcpy(I->fs[j], P->s[j], sizeof(double) * 3); } }
        if (kefLast < 0) kefLast = perf_now();
        if (ms <= 0) kAnimStep(perf_now(), 0);
        return S_OK;
    }
    if (IS("setClearMotion") || IS("offClearMotion")) {   /* (0.9.10) 모션 클리닝 켜기 / 끄기 — 원본 키는 그대로 · 재생 중이면 다음 프레임부터 */
        const char *aid = idArg(c, 0, env); KAnim *A = kAnimOf(aid);
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다 — kef.setAnim(\"오브젝트\", \"%s\"); 을 먼저 씁니다", aid, aid);
        A->clean = IS("setClearMotion") ? KCLR : 0;
        for (int i = 0; i < nKCI; i++) if (KCI[i].aid == aid) KCI[i].last = NAN;   /* 카메라: 멈춰 있어도 다시 씀 */
        return S_OK;
    }
    if (IS("setAnimAnchor")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env), *part = idArg(c, 2, env); KAnim *A = kAnimOf(aid); (void)obj;
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid); if (!kPartObj(part)) RT(c->args.v[2], "파트 '%s' 의 오브젝트가 없습니다", part);
        A->anchor = part; return S_OK;
    }
    if (IS("setBone")) {
        const char *a = idArg(c, 0, env), *b = idArg(c, 1, env); double k = c->args.n == 3 ? numArg(c->args.v[2], env) : 1;
        if (!(k >= 0 && k <= 1)) RT(c->args.v[2], "뼈 강도는 0 ~ 1 입니다 (1 = 안 구부러짐 · 0 = 뼈 없음)");
        if (a == b) RT(c, "뼈는 서로 다른 두 파트를 잇습니다");
        if (!kPartObj(a)) RT(c->args.v[0], "파트 '%s' 의 오브젝트가 없습니다", a); if (!kPartObj(b)) RT(c->args.v[1], "파트 '%s' 의 오브젝트가 없습니다", b);
        for (const char *p = a; p; ) { double kk; p = kBoneParent(p, &kk); if (p == b) RT(c, "뼈가 고리를 이룹니다 (%s ↔ %s)", a, b); }
        for (int i = 0; i < nKBN; i++) if (KBN[i].b == b) { KBN[i].a = a; KBN[i].k = k; return S_OK; }
        KBone *B = KGROW(KBN, nKBN); B->a = a; B->b = b; B->k = k; return S_OK;
    }
    if (IS("setVector") || IS("setVectorBy") || IS("setVectorOf")) {
        double v[3] = {0, 0, 0}; const char *vid;
        if (IS("setVector")) { if (d3) mat13(c->args.v[0], env, v); else mat12(c->args.v[0], env, v); vid = idArg(c, 1, env); }
        else if (IS("setVectorBy")) { const char *L[2]; int nl; kStrList(c->args.v[0], env, L, 2, &nl, c, 2); double a[3], b[3]; if (!kPt(L[0], a)) RT(c->args.v[0], "'%s' 이(가) 없습니다", L[0]); if (!kPt(L[1], b)) RT(c->args.v[0], "'%s' 이(가) 없습니다", L[1]); for (int q = 0; q < 3; q++) v[q] = b[q] - a[q]; vid = idArg(c, 1, env); }
        else { const char *part = idArg(c, 0, env), *dir = idArg(c, 1, env); Obj *o = kPartObj(part); if (!o) RT(c->args.v[0], "파트 '%s' 의 오브젝트가 없습니다", part);
            int col = !strcmp(dir, "right") ? 0 : !strcmp(dir, "up") ? 1 : !strcmp(dir, "front") ? 2 : -1; if (col < 0) RT(c->args.v[1], "방향은 \"up\" · \"front\" · \"right\" 입니다 (받은 값: %s)", dir);
            double R[9]; if (o->m3) rotMat(o->m3->rot, R); else kRz(o->angle, R); for (int q = 0; q < 3; q++) v[q] = R[q * 3 + col]; vid = idArg(c, 2, env); }
        if (!(v[0] || v[1] || v[2])) RT(c, "벡터가 [0, 0, 0] 입니다");
        const char *part = IS("setVectorOf") ? idArg(c, 0, env) : NULL; int col = 0;
        if (part) { const char *dir = idArg(c, 1, env); col = !strcmp(dir, "right") ? 0 : !strcmp(dir, "up") ? 1 : 2; }
        KVec *K = NULL; for (int i = 0; i < nKV; i++) if (KV[i].id == vid) K = &KV[i];
        if (!K) { K = KGROW(KV, nKV); K->id = vid; }
        memcpy(K->v, v, sizeof v); K->part = part; K->col = col; return S_OK;
    }
    if (IS("outVector")) { const char *vid = idArg(c, 0, env); for (int i = 0; i < nKV; i++) if (KV[i].id == vid) { KV[i] = KV[--nKV]; break; } return S_OK; }
    RT(c, "KefRame 에 '%s' 명령어가 없습니다", n);
    return S_OK;
}
#undef IS
/* Emulator · ModelList 가 경로를 그릴 때 (gfx_kef_paths): 경로마다 꺾은선 점 · 키프레임 자리 */
int gfx_kef_route_n(void) { return nKRT; }
int gfx_yun_cams(double (*eye)[3], double (*at)[3], int *mainIx, int cap) {   /* (0.9.8) Emulator 카메라 아이콘: YunMint 카메라 (없으면 0 · 메인 = CAM3) */
    *mainIx = -1; if (!yunOn) return 0; int n = 0;
    for (int i = 0; i < nYun && n < cap; i++, n++) { Cam3 *k = ycam(i); memcpy(eye[n], k->eye, sizeof(double) * 3); memcpy(at[n], k->at, sizeof(double) * 3); if (i == yunMain) *mainIx = n; }
    return n;
}
int gfx_kef_cam_path(int a, double (*out)[3], int cap, double (*kf)[3], int kcap, int *nk) {   /* (0.9.8) 카메라 애니메이션 a 번째 (cam.*) 의 눈 자리 꺾은선 · 키프레임 자리 — 없으면 -1 */
    int k = -1; KAnim *A = NULL; for (int i = 0; i < nKAN; i++) if (kCamIx(KAN[i].owner) >= 0 && ++k == a) { A = &KAN[i]; break; }
    *nk = 0; if (!A) return -1; int has = 0; for (int i = 0; i < A->ntr; i++) if (A->tr[i].ty == 1) has = 1; if (!has) return 0;
    Cam3 *c = ycam(kCamIx(A->owner)); double e0[3]; memcpy(e0, c->eye, sizeof e0);
    for (int i = 0; i < nKCI; i++) if (KCI[i].alive && KCI[i].A == A) memcpy(e0, KCI[i].e0, sizeof e0);
    double mx = kAnimMax(A); int n = 0;
    for (int s = 0; s <= 64 && n < cap; s++) { double v[3]; memcpy(v, e0, sizeof v); kTrackVal(A, A->owner, 1, mx * s / 64, v, 3); memcpy(out[n++], v, sizeof v); }
    for (int p = 0; p < A->np && *nk < kcap; p++) { double v[3]; memcpy(v, e0, sizeof v); kTrackVal(A, A->owner, 1, A->pms[p], v, 3); memcpy(kf[(*nk)++], v, sizeof v); }
    return n;
}
int gfx_kef_route(int r, double (*out)[3], int cap, double (*kf)[3], int kcap, int *nk) {
    if (r < 0 || r >= nKRT) return 0; const char *E[256]; int V[256], nE, n = kPath(&KRT[r], E, &nE, V);
    int m = n < cap ? n : cap; memcpy(out, KPP, sizeof(*KPP) * m); *nk = 0; for (int i = 0; i < nE && *nk < kcap; i++) { memcpy(kf[*nk], KPP[V[i]], sizeof(double) * 3); (*nk)++; } return m;
}
