/* DisPlayer · colliders · Canvas · Magellan · soundMaster · SeongBin — 편집기 실행기의 오브젝트 부분을 옮김
 *   오브젝트 · 부모/자식 · 묶음 · 회전 · 충돌 · 트리거 · moveObj · tween · 애니메이션 · 타일맵 · 장면 · 팝업 · 카메라
 *     · 버튼 · 스피커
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
extern int jb_is_img(const char *), jb_is_vid(const char *), jb_is_aud(const char *), jb_is_ttf(const char *),
    jb_is_tl(const char *);
extern int jb_parse_objvar(const char *v, int *key, int *idx);
extern int jb_assignable(int to, int from);

static int32_t i32(double x) {
    if (!isfinite(x)) return 0;
    double t = fmod(trunc(x), 4294967296.0);
    if (t < 0) t += 4294967296.0;
    return (int32_t)(uint32_t)t;
}

/* ---------- 포인터 키 해시 (이름은 jb_intern 이라 포인터로 비교) ---------- */
typedef struct {
    const void *k;
    void *v;
} HE;

typedef struct {
    HE *t;
    int cap, n;
} HM;

static unsigned hp(const void *k) {
    uintptr_t x = (uintptr_t)k;
    x ^= x >> 17;
    x *= 0xed5ad4bbU;
    x ^= x >> 11;
    return (unsigned)x;
}

static void *hm_get(HM *m, const void *k) {
    if (!m->cap) return NULL;
    for (unsigned i = hp(k) & (m->cap - 1);; i = (i + 1) & (m->cap - 1)) {
        if (!m->t[i].k) return NULL;
        if (m->t[i].k == k) return m->t[i].v;
    }
}

static void hm_put(HM *m, const void *k, void *v);

static void hm_grow(HM *m) {
    HM n = {jb_calloc(sizeof(HE) * (m->cap ? m->cap * 2 : 64)), m->cap ? m->cap * 2 : 64, 0};
    for (int i = 0; i < m->cap; i++)
        if (m->t[i].k && m->t[i].v) hm_put(&n, m->t[i].k, m->t[i].v);
    free(m->t);
    *m = n;
}

static void hm_put(HM *m, const void *k, void *v) {
    if ((m->n + 1) * 2 > m->cap) hm_grow(m);
    for (unsigned i = hp(k) & (m->cap - 1);; i = (i + 1) & (m->cap - 1)) {
        if (!m->t[i].k) {
            m->t[i].k = k;
            m->t[i].v = v;
            m->n++;
            return;
        }
        if (m->t[i].k == k) {
            m->t[i].v = v;
            return;
        }
    }
}

static void hm_del(HM *m, const void *k) {
    if (!m->cap) return;
    for (unsigned i = hp(k) & (m->cap - 1);; i = (i + 1) & (m->cap - 1)) {
        if (!m->t[i].k) return;
        if (m->t[i].k == k) {
            m->t[i].v = NULL;
            return;
        }
    }
}

/* 순서 있는 id 집합 */
typedef struct {
    const char **v;
    int n, cap;
} IdSet;

static int is_has(IdSet *s, const char *id) {
    if (!s) return 0;
    for (int i = 0; i < s->n; i++)
        if (s->v[i] == id) return 1;
    return 0;
}

/* 없는 것이 확실할 때 (겹치는지 찾지 않음) */
static void is_push(IdSet *s, const char *id) {
    if (s->n == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 4;
        s->v = jb_realloc(s->v, sizeof(char *) * s->cap);
    }
    s->v[s->n++] = id;
}

static void is_add(IdSet *s, const char *id) {
    if (is_has(s, id)) return;
    if (s->n == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 4;
        s->v = jb_realloc(s->v, sizeof(char *) * s->cap);
    }
    s->v[s->n++] = id;
}

static void is_del(IdSet *s, const char *id) {
    if (!s) return;
    for (int i = 0; i < s->n; i++)
        if (s->v[i] == id) {
            memmove(&s->v[i], &s->v[i + 1], sizeof(char *) * (s->n - 1 - i));
            s->n--;
            return;
        }
}

static IdSet *setOf(HM *m, const char *id, int make) {
    IdSet *s = hm_get(m, id);
    if (!s && make) {
        s = jb_calloc(sizeof(IdSet));
        hm_put(m, id, s);
    }
    return s;
}

/* ---------- 오브젝트 저장 (만든 순서 · 같은 id 로 다시 넣으면 자리 그대로) ---------- */
static Obj **ORD;
static int NORD, CAPORD, HOLES;
static HM OIDX; /* id → (index + 1) */

static Obj *obj_get(const char *id) {
    intptr_t i = (intptr_t)hm_get(&OIDX, id);
    return i ? ORD[i - 1] : NULL;
}

static int obj_has(const char *id) { return obj_get(id) != NULL; }

static void obj_compact(void) {
    int w = 0;
    for (int i = 0; i < NORD; i++)
        if (ORD[i]) ORD[w++] = ORD[i];
    NORD = w;
    HOLES = 0;
    free(OIDX.t);
    memset(&OIDX, 0, sizeof OIDX);
    for (int i = 0; i < NORD; i++) hm_put(&OIDX, ORD[i]->id, (void *)(intptr_t)(i + 1));
}

/* 죽은 오브젝트 (지움 · 같은 id 로 다시 만듦) 는 바로 놓지 않고 무덤에 두었다가 gfx_reap 이 화면 그리기 직전 (GIL 안)
 *   에 놓음.
 *   전에는 영영 놓지 않아, 매 프레임 setText · setObject 를 다시 부르는 게임이 오브젝트 (+ 글자 그림) 만큼 계속 커졌음 */
static Obj **GRAVE;
static int nGrave, capGrave;
static M3 JMM0;
/* 오브젝트 목록 · 속성이 바뀌었을 수 있음 (만들기 · 지우기 · 명령) — 틱마다 전체를 훑던 것을 목록 캐시로 */
static unsigned OBJ_GEN = 1;
static int softAny, trigAny; /* 말랑 몸 · 트리거가 한 번이라도 생김 (없으면 틱마다 훑지 않음) */
static int nTextObj; /* 살아 있는 글자 오브젝트 수 — 0 이면 매 틱 fitText 를 위해 모두 훑지 않음 */
static int plDirty = 1; /* 서 있던 콜라이더가 바뀜 (g02_physics2d.c 의 physScan) */
static int actDirty = 1; /* 움직일 수 있는 오브젝트가 새로 생겼을 수 있음 → 다음 물리 틱에서 다시 훑음 */
static void grpGone(Obj *o);

static void bury(Obj *o) {
    if (o->afi) rd_afi_set(o, 0, 0, 0);
    if (!o) return;
    /* 묶음의 부분이 지워짐 → 묶음에서 뺌 · 묶음이 지워짐 → 풂 */
    if (o->m3 && (o->m3->gpar || o->m3->grp) && !o->dead) grpGone(o);
    if (o->kind == OK_TEXT && !o->dead) nTextObj--;
    o->dead = 1;
    OBJ_GEN++;
    if (nGrave == capGrave) {
        capGrave = capGrave ? capGrave * 2 : 64;
        GRAVE = jb_realloc(GRAVE, sizeof(Obj *) * capGrave);
    }
    GRAVE[nGrave++] = o;
}

static void obj_set(Obj *o) {
    intptr_t i = (intptr_t)hm_get(&OIDX, o->id);
    actDirty = 1;
    OBJ_GEN++;
    if (o->kind == OK_TEXT && (!i || ORD[i - 1] != o)) nTextObj++;
    if (i) {
        Obj *old = ORD[i - 1];
        if (old && old != o) bury(old);
        ORD[i - 1] = o;
        return;
    }
    if (NORD == CAPORD) {
        CAPORD = CAPORD ? CAPORD * 2 : 256;
        ORD = jb_realloc(ORD, sizeof(Obj *) * CAPORD);
    }
    ORD[NORD++] = o;
    hm_put(&OIDX, o->id, (void *)(intptr_t)NORD);
}

static void obj_delete(const char *id) {
    intptr_t i = (intptr_t)hm_get(&OIDX, id);
    if (!i) return;
    if (ORD[i - 1]) bury(ORD[i - 1]);
    ORD[i - 1] = NULL;
    hm_del(&OIDX, id);
    HOLES++;
    if (HOLES > 64 && HOLES * 2 > NORD) obj_compact();
}

#define FOR_OBJ(o) \
    for (int _i = 0; _i < NORD; _i++) \
        for (Obj *o = ORD[_i]; o; o = NULL)

static Obj *obj_new(const char *id, int kind) {
    Obj *o = jb_calloc(sizeof(Obj));
    o->id = id;
    o->kind = kind;
    o->alpha = -1;
    strcpy(o->color, "#000");
    return o;
}

/* ---------- 상태 ---------- */
static int layerOn, offOn, sceneOn, curScene, sceneN, colOn, trigOn, camOn;
/* 장면마다 (장면 기능이 꺼져 있으면 0 번 하나): 1 = setDisplay · 2 = setupObject · 4 = 2D (DisPlayer) 장면 · 8 = 3D
 * (obJector) 장면 — 2D · 3D 는 setDisplay / setupObject 를 처음 부른 쪽으로 정해지고, 같은 장면에서 다른 쪽을 부르면
 * Brothers Burst */
/* BGS = 장면마다 배경색 (setDisplayColor · 없으면 검정) */
static unsigned char *SKF;
static char (*BGS)[8];
static int nSKF, anyOje;

static unsigned char *skf(int s) {
    if (s >= nSKF) {
        SKF = jb_realloc(SKF, (size_t)s + 8);
        BGS = jb_realloc(BGS, sizeof *BGS * ((size_t)s + 8));
        memset(SKF + nSKF, 0, (size_t)(s + 8 - nSKF));
        memset(BGS + nSKF, 0, sizeof *BGS * (size_t)(s + 8 - nSKF));
        nSKF = s + 8;
    }
    return &SKF[s];
}

#define SCN (sceneOn ? curScene : 0)
#define objOn (*skf(SCN) & 2)
#define disOn (*skf(SCN) & 1)
static double gravScale = 1, renderLim = 0;
static int boxN;
static void boxStep(void);
static int nGSS;
static void gasStep2(void); /* jook (아래 obJector 부분) */

/* 머티리얼 (colliders · jook 같이 씀): setMaterial("id", 마찰, 밀도, 반발계수) → obj.id.setObjMaterialAs("id") 가 그
 * 몸에 값을 옮김 */
/* wn · wb · wk · wd = wakppuBall 다섯째 칸 [분할, 블렌딩, 강성, 감쇠] (wn 0 = 없음) */
typedef struct {
    const char *id;
    double f, d, e;
    int wn;
    double wb, wk, wd;
    int wx;
    double wt, we, wf;
    int adv, rup, acon;
    double alim, aden, acmp;
    int fl;
    double fvisc, ften;
} PhysMat;

/* fl = Fluwery setFluidMate (점성 · 표면장력) */ /* adv = wak.setAdvMate (rup = 파열 켜짐 · alim = 장력 한계 (늘어난 비율) · aden = 격자 촘촘함 (단위당 마디 · 0 = 기본) · acon = 한 점의 연결부 수) */

static PhysMat *PMATS;
static int nPMats;
static void matSet(Node *c, Env *env);
static PhysMat *matOf(Node *c, Env *env, int k);
static void softFree(Obj *o);
static Soft *softDup(const Soft *s);
static void softBox(Obj *o);
static void softAttach(Obj *o, const PhysMat *t);
static void softHit(Obj *o, const double *dir, double speed, const double *pt);
static void softStep(void);
struct SB;
struct Memb;
static struct SB *sbOf(Obj *o);
static void sbFree(Soft *s);
static void sbOn(Obj *o);
static void sbOff(Obj *o);
static void membTris(struct Memb *M);
static void setMembrane(Node *c, Env *env);
static void membMat(Node *c, Env *env);
static struct Memb *membOf(const char *id);
static void wakPokeSB(Obj *o, const double *p, double f);
static void wakSet(Obj *o, int on, int sq, Node *c);
static void wakDeform(Obj *o, int on, Node *c);
static int wakPokeMemb(const char *id, const double *p, double f);
static long physN = 1;
/* 2D 물리는 4 ms 걸음 (physTick) 이라 화면 한 프레임에 여러 번 돎 — isCollided · collidedObjId · collidedPointX/Y 는
 *   「지난 화면 프레임 동안」 닿은 것
 *   (예전엔 마지막 4 ms 걸음만 봐서 튕기는 공처럼 잠깐 닿으면 거의 늘 0)
 *   physFS = 지금 프레임 첫 걸음 번호 · physF0 = 지난 프레임 첫 걸음 번호 · gfx_frame_mark 가 화면 프레임마다
 *     (스크립트를 깨우기 직전) 넘김 */
static long physF0 = 1, physFS = 1;

void gfx_frame_mark(void) {
    physF0 = physFS;
    physFS = physN + 1;
}

/* ---- 닿은 상대 · 접점 (0.9.6 · col / jook 의 obj.id.collidedObjId · collidedPointX/Y/Z (.번호)) ----
 *   오브젝트마다 작은 고정 목록 (HITS_N · 처음 닿을 때 한 번만 잡음 · 닿을 때마다 할당 없음) · 걸음 번호 (2D physN ·
 *     3D boxN) 가 바뀌면 비움 (isCollided 와 같은 '지난 걸음')
 *   같은 상대는 한 칸 (접점 = 이 걸음 안 접점들의 평균) · 접점은 이 오브젝트 자리 (가운데) 기준 · 읽을 때 가운데에
 *     가까운 순 · 꽉 차면 가장 먼 것을 바꿈 */
#define HITS_N 8

typedef struct Hits {
    long n;
    int k;

    struct {
        const char *id;
        double p[3];
        int c;
    } h[HITS_N];
} Hits;

static double hitD2(const double *p) { return p[0] * p[0] + p[1] * p[1] + p[2] * p[2]; }

static void hitAdd(Obj *o, long N, const char *other, double x, double y, double z) { /* x y z = 세계 좌표의 접점 */
    /* 합친 타일 (\x01cm · \x01jm) 은 colUnmerge / jookUnmerge 가 원래 타일로 */
    if (!o || !other || o->id[0] == '\x01') return;
    Hits *H = o->hits;
    if (!H) H = o->hits = jb_calloc(sizeof(Hits));
    if (H->n != N) {
        if (o->kind == OK_M3D || H->n < physF0) H->k = 0;
        H->n = N;
    } /* 2D 는 지난 프레임부터 닿은 것을 둠 */
    double p[3] = {x - o->pos[0], y - o->pos[1], o->kind == OK_M3D && o->m3 ? z - o->m3->z : 0};
    for (int i = 0; i < H->k; i++)
        if (H->h[i].id == other) {
            int c = ++H->h[i].c;
            for (int a = 0; a < 3; a++) H->h[i].p[a] += (p[a] - H->h[i].p[a]) / c;
            return;
        }
    int i = H->k;
    if (i == HITS_N) {
        int f = 0;
        for (int j = 1; j < HITS_N; j++)
            if (hitD2(H->h[j].p) > hitD2(H->h[f].p)) f = j;
        if (hitD2(p) >= hitD2(H->h[f].p)) return;
        i = f;
    } else H->k++;
    H->h[i].id = other;
    H->h[i].c = 1;
    memcpy(H->h[i].p, p, sizeof p);
}

static void hitDel(Hits *H, int i) { H->h[i] = H->h[--H->k]; }

/* jook.setArcadePhysics; (프로그램 전체 · 되돌리기 없음): 콜라이더 (colliders · jook 몸) 에 힘을 주는 유체 (Fluwery
 *   부력 · 끌림 · 미는 것) · 부피 (wakppuBall 소성 부피 지킴)
 *   바람 (SteamFunk 구역 바람 · 기체가 미는 힘) · 파열 (wakppuBall 연결부 끊어짐) 을 계산하지 않음 — 그것만을 위한
 *     명령은 알림 한 줄 (이름마다 한 번) 과 함께 건너뜀 */
static int ARCADE;

static int arcSkip(Node *c, const char *n) {
    static char said[16][64];
    static int ns;
    char k[64];
    snprintf(k, sizeof k, "%s.%s", c->lib ? c->lib : "", n);
    for (int i = 0; i < ns; i++)
        if (!strcmp(said[i], k)) return S_OK;
    if (ns < 16) memcpy(said[ns++], k, sizeof k);
    printf("⚠ %s 은(는) 지금 비활성화되어 있습니다 (jook.setArcadePhysics) — 건너뜁니다\n", k);
    fflush(stdout);
    return S_OK;
}

static HM kids, links; /* id → IdSet */
static HM imgAlias; /* 이름 → 경로 */

typedef struct {
    const char *img, *path;
    double x1, y1, x2, y2;
    Node *n;
} TexDef;

static HM texDefs;

typedef struct {
    const char **frames;
    int n;
    double ms;
} AnimeDef;

static HM animes;
static Obj **animObjs;
static int nAnimObjs, capAnimObjs;
static HM sceneByName;
static const char **sceneNames;
static int nSceneNames; /* 번호 → 이름 */
static HM camMainByScene; /* (장면 + 1) → id */
static const char **camOrder;
static int nCamOrder;
static HM keyBinds; /* 키 → IdSet */
int GFX_SHOW_COL;
static char bgColor[8] = "#000";

const char *gfx_bg_color(void) { return bgColor; }

/* 장면이 바뀌면 그 장면의 배경색 */
static void sceneBg(void) {
    skf(SCN);
    snprintf(bgColor, sizeof bgColor, "%s", BGS[SCN][0] ? BGS[SCN] : "#000");
    rd_set_bg(bgColor);
}

int gfx_dis_on(void) { return disOn != 0; }

static const char *ID_CAM_DEFAULT;

/* 장면 코드 · 팝업 */
static Tk **sceneInsts;
static int nSceneInsts;

typedef struct {
    int scene;
    Tk **insts;
    int n;
    double at;
    int hasCam;
    double camPos[2], camZoom;
    const char *camFollow;
    volatile int closed;
} Pop;

static Pop **popStack;
static int nPop;

/* tween · moveObj */
/* prop: 1 scale 2 alpha 3 angle 4 ov 5 color */
typedef struct Tw {
    Obj *o;
    int prop;
    double from[4], to[4];
    double start, ms;
    int nv;
    volatile int started, done;
    int active, ease;
} Tw;

static Tw **tweens;
static int nTw, capTw;

typedef struct An {
    Obj *o;
    const char *id;
    int ease;
    double from[2], to[2], start, ms;
    int startOnly;
    volatile int started, done;
    int active;
} An;

static An **anims;
static int nAn, capAn;

static void physStart(void);
static void redraw(void);
/* 동영상 (g03d) · 지우기 (g13) */
static void vidGone(Obj *o);
static void sldGone(Obj *o);
static void vidStep(void);
static Obj *modelPut(const char *id, Model3 *md, const double *pos, const double *size, const char *color, Node *c);
static void vidMove(Obj *a, Obj *b);
static void vidFaces(Obj *o);
static void objRemove(Obj *o);
static void inbGone(Obj *o); /* 입력칸 놓기 (g03c) */
static void tblFree(Obj *o); /* 표 놓기 (g12b) */
static void checkTriggers(void);
static void fitText(Obj *o);

/* ---------- 살아 있음 (활성 · 지금 장면) ---------- */
/* 장면 칸 (g03b_pip.c): 칸 장면의 오브젝트도 살아 있음 (물리 · 애니메이션) · 그리기 목록만 그 장면 것 */
static int pipLive(int s);
static int liveDraw, PIP_IN;

static int inScene(Obj *x) {
    if (!x->hasScenes) return 1;
    for (int i = 0; i < x->nscenes; i++)
        if (x->scenes[i] == -1 || x->scenes[i] == curScene || (!liveDraw && pipLive(x->scenes[i]))) return 1;
    return 0;
}

int gfx_live(Obj *o) {
    if (!offOn && !sceneOn) return 1;
    for (Obj *x = o; x;) {
        if (x->off) return 0;
        if (sceneOn && x->hasScenes && !inScene(x)) return 0;
        x = x->parent ? obj_get(x->parent) : NULL;
    }
    return 1;
}

#define live gfx_live

static void scenesSet1(Obj *o, int s) {
    free(o->scenes);
    o->scenes = jb_alloc(sizeof(int));
    o->scenes[0] = s;
    o->nscenes = 1;
    o->hasScenes = 1;
}

static void scenesAdd(Obj *o, int s) {
    for (int i = 0; i < o->nscenes; i++)
        if (o->scenes[i] == s) return;
    o->scenes = jb_realloc(o->scenes, sizeof(int) * (o->nscenes + 1));
    o->scenes[o->nscenes++] = s;
    o->hasScenes = 1;
}

/* ---------- 카메라 ---------- */
static int camNow(double *x, double *y, double *z) {
    if (!camOn) return 0;
    Obj *o = obj_get(hm_get(&camMainByScene, (void *)(intptr_t)((sceneOn ? curScene : 0) + 1)));
    if (!o || !live(o)) o = obj_get(ID_CAM_DEFAULT);
    if (!o) return 0;
    *x = o->pos[0];
    *y = o->pos[1];
    *z = o->zoom ? o->zoom : 1;
    return 1;
}

int gfx_cam_now(double *x, double *y, double *z) { return camNow(x, y, z); } /* render.c 의 페이지 좌표 */

static void toW(double x, double y, double *ox, double *oy) {
    double cx, cy, cz;
    if (camNow(&cx, &cy, &cz)) {
        *ox = cx + x / cz;
        *oy = cy + y / cz;
    } else {
        *ox = x;
        *oy = y;
    }
}

unsigned gfx_obj_gen(void) { return OBJ_GEN; }

void gfx_draw_list(DrawList *dl) {
    static Obj **buf, **buf2;
    static int cap;
    static DrawList dlC;
    static unsigned dlG;
    static Obj **TX;
    static int nTX, capTX;
    static int dlOff = -1;
    if (dlOff < 0) dlOff = getenv("JDH_NODLCACHE") != NULL;
    double cx = 0, cy = 0, cz = 1;
    int k = camNow(&cx, &cy, &cz);
    /* 목록이 그대로면 (만들기 · 지우기 · 목록을 바꿀 수 있는 명령 없음) 지난 프레임 목록 그대로 — 오브젝트 2 만 개를
     * 매 프레임 훑지 않음 */
    int cacheOK = !dlOff && !offOn && !sceneOn && renderLim <= 0;
    if (cacheOK && dlG == OBJ_GEN && dlC.v) {
        for (int i = 0; i < nTX; i++) fitText(TX[i]);
        *dl = dlC;
        dl->hasCam = k;
        dl->camX = cx;
        dl->camY = cy;
        dl->camZ = cz;
        dl->gen = dlG;
        return;
    }
    if (cap < NORD + 1) {
        cap = NORD + 64;
        buf = jb_realloc(buf, sizeof(Obj *) * cap);
        buf2 = jb_realloc(buf2, sizeof(Obj *) * cap);
    }
    int n = 0, n2 = 0;
    nTX = 0;
    liveDraw = 1;
    FOR_OBJ(o) {
        /* 3D 면 (id_1 …) 은 모델이 fids 로 찾아 그림 — 목록에서 빼면 매 프레임 그리기 고리 (3D · 2D) 가 나무 2 만
         * 그루의 면 4 만 개를 건너뛰지 않아도 됨 */
        if (o->kind == OK_F3D) continue;
        if ((offOn || sceneOn) && !live(o)) continue;
        if (renderLim > 0 && !o->ui) {
            double R = renderLim / (k ? cz : 1), dx = o->pos[0] - (k ? cx : 0), dy = o->pos[1] - (k ? cy : 0),
                   r = R + hypot(o->scale[0], o->scale[1]) / 2;
            if (dx * dx + dy * dy > r * r) continue;
        }
        if (o->kind == OK_TEXT) {
            fitText(o);
            if (nTX == capTX) {
                capTX = capTX ? capTX * 2 : 32;
                TX = jb_realloc(TX, sizeof(Obj *) * capTX);
            }
            TX[nTX++] = o;
        }
        buf[n++] = o;
        if (o->ui || (o->kind != OK_M3D && o->kind != OK_NONE) || (o->gas && o->gas->dim == 2)) buf2[n2++] = o;
    }
    liveDraw = 0;
    /* 안정 정렬 (같은 레이어는 만든 순서) — 거의 정렬된 흔한 경우는 삽입 정렬, 많이 옮겨야 하면 병합 정렬 (전에는 늘
     * 삽입 = 최악 n²) */
    if (layerOn) {
        long budget = 8L * n + 64, moves = 0;
        int i = 1;
        for (; i < n && moves <= budget; i++) {
            Obj *x = buf[i];
            int j = i - 1;
            while (j >= 0 && buf[j]->layer > x->layer) {
                buf[j + 1] = buf[j];
                j--;
                moves++;
            }
            buf[j + 1] = x;
        }
        if (i < n) {
            static Obj **tmp;
            static int capT;
            if (capT < n) {
                capT = n + 64;
                tmp = jb_realloc(tmp, sizeof(Obj *) * capT);
            }
            for (int w = 1; w < n; w *= 2) {
                for (int lo = 0; lo < n - w; lo += 2 * w) {
                    int mid = lo + w, hi = lo + 2 * w < n ? lo + 2 * w : n, a = lo, b = mid, k = lo;
                    if (buf[mid - 1]->layer <= buf[mid]->layer) continue;
                    while (a < mid && b < hi) tmp[k++] = buf[b]->layer < buf[a]->layer ? buf[b++] : buf[a++];
                    while (a < mid) tmp[k++] = buf[a++];
                    while (b < hi) tmp[k++] = buf[b++];
                    memcpy(buf + lo, tmp + lo, sizeof(Obj *) * (hi - lo));
                }
            }
        }
    }
    dl->v = buf;
    dl->n = n;
    dl->hasCam = k;
    dl->camX = cx;
    dl->camY = cy;
    dl->camZ = cz;
    /* 레이어 정렬이 없으면 만든 순서 그대로 */
    if (n2 == n || !layerOn) {
        if (n2 == n) {
            dl->v2 = buf;
            dl->n2 = n;
        } else {
            dl->v2 = buf2;
            dl->n2 = n2;
        }
    }
    /* 안정 (같은 레이어 = 만든 순서) */
    else if (n2 <= 4096) {
        for (int i = 1; i < n2; i++) {
            Obj *x = buf2[i];
            int j = i - 1;
            while (j >= 0 && buf2[j]->layer > x->layer) {
                buf2[j + 1] = buf2[j];
                j--;
            }
            buf2[j + 1] = x;
        }
        dl->v2 = buf2;
        dl->n2 = n2;
    } else {
        dl->v2 = buf;
        dl->n2 = n;
    } /* 2D 가 아주 많으면 전체 목록 (예전과 같음) */
    if (cacheOK) {
        dlC = *dl;
        dlG = OBJ_GEN;
        dl->gen = dlG;
    } else {
        dlC.v = NULL;
        dl->gen = 0;
    }
}
