/* rt/h2_draw3d.h — PageJaw · 지형 · 안개 · 빛 · 액체의 그리기 선언
 * rt.h 가 차례대로 포함함 */

/* PageJaw (page.c · 0.10.0a) — 웹페이지 블록 */
enum { PG_TITLE, PG_TEXT, PG_IMAGE, PG_LINK, PG_BUTTON, PG_SPACE, PG_CANVAS };

typedef struct {
    int k;
    char *id, *text, *url, *color;
    int w, h, clicks;
} PgItem;

int page_stmt(Node *c, Env *env, int *st);
Value page_query(Node *e, Env *env);
/* pj.viewingX · viewingY (0 · 1) · pcdX · pcdY (2 · 3) */
void pg_view_set(double x, double y, int px, int py);
double pg_view(int axis);
int rd_pcd(double *m); /* 페이지 좌표 변환 (render.c · Emulator 의 pcd 명령) */
void pg_lock(void);
void pg_unlock(void);
int pg_on(void);
int pg_seq(void);
PgItem *pg_items(int *n);
const char *pg_bg(void);
const char *pg_fg(void);
const char *pg_title(void);
const char *pg_scroll_req(int *seq);
int pg_canvas(int *w, int *h);
void pg_click(const char *id);
Value wak_query(Node *e, Env *env); /* wak.getVunerable([x, y, z], "id") */
int rd_gl_on(void);
Value flu_query(Node *e, Env *env); /* fl.count("id") (Fluwery) */
Value ter_query(Node *e, Env *env); /* tra.heightAt · slopeAt (Terra) */
Value kef_query(Node *e, Env *env); /* kef.event("id") (KefRame) */
Value sfk_query(Node *e, Env *env); /* sf.density("id", 자리) · sf.total("id") (SteamFunk) */

/* SteamFunk (기체 · 격자): render.c 가 읽는 부분 — 칸 가운데 i 의 세계 자리 = lo + (i + 0.5) × cs · 2D 는 N[2] = 1 */
/* sol = 몸에 막힌 칸 (그리기: 표면까지 기체를 채움) */
typedef struct Gas {
    const char *id;
    struct Obj *o;
    int dim, N[3];
    double cs, lo[3], opac;
    float *d, *T;
    char color[8], hot[8];
    int hasHot;
    void *tex;
    unsigned char *px;
    int dirty;
    const unsigned char *sol;
} Gas;

void rd_gas_gone(struct Gas *g); /* render.c: 기체 텍스쳐를 놓음 */
/* Terra (Use Terra call tra; · obJector 하위 · 지형 · terra.c): 높이 격자 (꼭짓점 nx × nz · 세계 단위 높이 =
 *   바닥에서) + 겹 (텍스쳐 8개까지 · 높이/경사 규칙 · 스플랫 맵 · 칠하기)
 *   그림 = render.c 가 32 칸 조각마다 거리에 맞춘 LOD + 치마 (틈 가림) · 조각 텍스쳐는 겹을 미리 섞어 구움 (SDL 2 는
 *     UV 반복 · 여러 겹 한 번에가 없음) · 충돌 = jook (gfx.c) */
#define TER_CH 32
#define TER_MAXV 1025 /* 한 변의 꼭짓점 수 한도 기본값 (tra.setTerrainLimit 로 17 ~ TER_LIMMAX) */
#define TER_LIMMAX 4097
extern int TER_LIM;

typedef struct TerLay {
    const char *img;
    unsigned char *px;
    int w, h, tried;
    unsigned char *mp[12];
    int mw[12], mh[12], nm;
    double tile;
    int rule;
    double h0, h1, s0, s1;
} TerLay;

void ter_lay_free(TerLay *L);

/* ver = 데이터가 바뀔 때마다 + 1 · tex · bver · bres = render.c 가 구운 텍스쳐 */
typedef struct TerChunk {
    int ver;
    float ymin, ymax;
    void *tex;
    int bver, bres, seen;
    float *gr;
    int ngr, gver, ggen;
    float gfr;
    unsigned char *gf;
    int gfver, gfgen;
    unsigned rb;
    int rbn;
    unsigned rbk;
    int rbs;
    double rbT;
    void *otex;
    double fade0;
    unsigned grb[8];
    int grn[8];
    float grh[8];
    unsigned grk;
    unsigned char *spx;
    int sres;
    void *ntex;
    unsigned char *npx;
    int nres, nver, nrow, nearF;
    unsigned char *nmp;
    int nmip;
} TerChunk; /* nearF = 그릴 거리 안에 있던 마지막 프레임 (시야 밖이어도 · 화면 돌릴 때 버리지 않게) */

/* ntex · npx = 여러 프레임에 나눠 올리는 중인 큰 그림 (nrow 줄까지 올림) */
/* spx = 작은 (≤ 64) 구운 그림 사본 (먼 조각 묶음 그림을 이어 붙일 때) */ /* gr = 풀 포기 (TER_GRF 개씩) · gver · ggen = 만든 때의 ver · 풀 판 */

typedef struct TerGrass {
    int layer;
    const char *img;
    unsigned char *px;
    int w, h, tried;
    void *tex;
    void *texL[3];
    double dens, h0, h1;
    unsigned char tint[3];
    int tset;
    float avg[3];
    int avgok;
} TerGrass;

/* tint = setGrassColor (tset 0 = 흰색 = 그림 그대로) */ /* 풀 — 겹 layer 의 몫만큼 자람 · img "" = 기본 풀잎 그림 · dens = 1 제곱 단위마다 포기 수 · 높이 h0 ~ h1 */

#define TER_GRF \
    11 /* 풀 포기 하나 = x y z 높이 cos sin 판 번호 흔들림 위상 · 차례 (0 ~ 1 · 멀면 앞쪽 몫만 그림) · 벽 기울기 tx tz (벽면 바깥쪽 · 키에 곱함) */

typedef struct Terra {
    const char *id;
    struct Obj *o;
    int cliff1;
    double cliffS;
    int nx, nz;
    double lo[3], ext[3], dx, dz;
    float *h;
    float (*n)[3];
    unsigned char *paint;
    TerLay L[8];
    int nl;
    unsigned char *splat;
    int sw, sh;
    int cnx, cnz;
    TerChunk *ch;
    char color[8];
    /* gtint = tintGrass (꼭짓점마다 RGB + 몫) · gsc = scaleGrass (꼭짓점마다 키 배율 · 처음 1) */
    TerGrass G[8];
    int ng, gver, gmod;
    double gwind[2], gwk, grange, gr0, gdem;
    long gfr;
    unsigned char *gtint;
    float *gsc;
    unsigned char *hole;
    int *hch;
    void *fb;
    int nfb;
    void *det;
} Terra;

/* fb = 먼 조각 묶음 (render.c) */ /* hole = 동굴 입구 (칸마다 1 = 그리지 않음 · 동굴 메쉬가 대신) · hch = 조각마다 구멍 칸 수 */

extern Terra **TERS;
extern int nTERS;
Terra *ter_new(const char *id, const double *pos, const double *ext, int nx, int nz);
void ter_free(Terra *T);
/* 회색 높이 그림 → 높이 (그림 크기 = 격자 · 1025 넘으면 줄임) — 0 = 읽지 못함 */
int ter_png(Terra *T, const unsigned char *b, size_t len);
void ter_noise(Terra *T, int seed, double rough);
double ter_wnoise(int seed, double rough, double fq, double x, double z); /* 월드 잡음 (세계 좌표 · 0 ~ 1) */
void ter_dirty(Terra *T, int i0, int j0, int i1, int j1); /* 법선 · 조각 범위 다시 · 텍스쳐 다시 굽기 */
int ter_at(const Terra *T, double x, double z, double *y,
           double *n); /* 세계 x · z 의 높이 (세계 y) · 법선 — 밖이면 0 */
void ter_raise(Terra *T, double x, double z, double r, double amt);
void ter_flatten(Terra *T, double x, double z, double r, double y);
void ter_smooth(Terra *T, double x, double z, double r, double k);
void ter_set(Terra *T, double x, double z, double y);
void ter_paint(Terra *T, int L, double x, double z, double r, double k);
void ter_bake(Terra *T, int cx, int cz, int res, unsigned char *out); /* 조각 텍스쳐 (RGBA · res × res) */
void ter_bake_prep(Terra *T);
void ter_bake_pause(void);
void ter_bake_resume(void);
void ter_bake_step(double ms);
int ter_bake_poll(Terra *T, int k, int res, int ver, unsigned char **px, int *rres, int *rver); /* 뒤 스레드 굽기 */
int ter_occluded(const Terra *T, const double *eye, const double *p); /* 눈 → p 사이를 지형이 가림 */
int ter_save_png(const Terra *T, const char *path, int splat); /* (ModelList) 높이 / 칠한 겹 그림 저장 */
int ter_png_size(const unsigned char *b, size_t len, int *w, int *h);

/* Terra 동굴 (cave.c) — 희소 16³ 조각 · 파낸 값 c (양수 = 공기) · 메쉬 · 하늘빛 · 지형 구멍 */
typedef struct CaveCh {
    int ci, cj, ck;
    float *c;
    unsigned char *sky;
    int dirty;
    const char *oid;
    int skymax;
} CaveCh;

/* tex/tile: 0 벽 · 1 바닥 · 2 천장 */
typedef struct Cave {
    const char *id;
    Terra *T;
    double cs, far;
    CaveCh **ch;
    int nch, capch;
    int *ht;
    int hcap;
    CaveCh *last;
    const char *tex[3];
    double tile[3];
    int ver;
    int solid;
    double bc[3], bh[3], lo;
    double (*rooms)[6];
    int nrooms, croom;
    /* solid = 지형 없는 바위 덩어리 (가운데 bc · 반 크기 bh 안이 바위) · lo = 덧붙인 바위의 가장 낮은 값 (−12 칸) · rooms
 * = 큰 방 [x, y, z, rx, ry, rz] (cave.<id>.rooms) */
} Cave;

typedef double (*CaveSd)(const void *u, const double *p); /* 모양 안 = 양수 (겉까지 거리쯤) */
#define OPX_MAX 64 /* optix 빛 (opx.setLight) — 점광 · 방향광 (원뿔) · 동굴 바위에 그림자 */

/* aim = 비출 모델 id (비면 d 방향) · ang = 원뿔 전체 각 (도) */
typedef struct {
    double p[3], c[3], s, d[3], ang;
    char aim[64];
    int spot;
    int sc;
} OpxL;

/* opx.setSpark — 자리 · 색 (0 ~ 1) · 반지름 · 세기 · 시작 (perf_now ms) · 켜지는 · 꺼지는 시간 (ms) */
typedef struct {
    double p[3], c[3], rad, str, t0, d[3], ang;
    int gen, dem, dir;
    char aim[64];
    int sc;
} OpxSpark; /* dir = 방향이 있음 (d 또는 aim 쪽으로 · 빛은 원뿔 · 빛 조각은 그쪽으로 늘어남) */

#define SPARK_MAX 512

/* dis/oje.setParticle — 한 번에 뿌리는 입자 (위치 · 속도 · 남은 수명 · 크기 · 색 · 텍스쳐 칸) · 그리기 쪽이
 * 프레임마다 움직임 */
typedef struct {
    float p[3], v[3], age, life, s[2], uv[4];
    unsigned char c[3], dim, grav, col;
    void *img;
} Ptc;

#define PTC_MAX 16384
extern Ptc PTCL[PTC_MAX];
extern int nPTCL;

/* dis/oje.setVector("vid", "a", "b") — 두 오브젝트를 잇는 선 (둘이 움직이면 따라감) · setLine("vid", 굵기, 색) 으로 그림 */
typedef struct {
    const char *id, *a, *b;
    double th;
    unsigned char c[4];
    int dim;
} VLine;

#define VLN_MAX 1024
extern VLine VLN[VLN_MAX];
extern int nVLN;
int gfx_vline_end(const VLine *L, int k, double *p); /* k 0 = a · 1 = b 의 가운데 (3D 는 x y z) · 없으면 0 */

/* 점 안개 덩어리 (oje · dis.setFog) */
typedef struct {
    float p[3], v[3], age, life, r0, a, rs, uv[4];
    unsigned char c[3], dim;
    void *img;
} FogP;

#define FOGP_MAX 4096
extern FogP FOGP[FOGP_MAX];
extern int nFOGP;
void gfx_fog_step(int dim, double dt); /* 안개 뿜기 · 움직이기 (그리기 쪽이 프레임마다 부름) */
double gfx_fog_inside(const double *eye, float *rgb); /* 카메라가 안개 덩어리 안 → 덮는 진하기 0~1 (색 rgb 0~255) */
/* setParticle 의 interferedWithCollider: 이 차원의 입자를 콜라이더 (3D = jook 몸 · 지형 · 2D = colliders) 밖으로 밀고
 * 튕김 */
void gfx_ptc_collide(int dim, double dt);
extern OpxSpark SPKS[SPARK_MAX];
extern int nSPKS;

/* opx.setLaser — w = 가우스 굵기 */
typedef struct {
    char id[64], aim[64];
    double p[3], d[3], c[3], s, w, sp[2];
} OpxLaser;

#define LASER_MAX 16
extern OpxLaser LZR[LASER_MAX];
extern int nLZR;
extern double OPX_AIR, OPX_AIRC[3], OPX_WRAY; /* WRAY = opx.setWaterRay */
/* 2D 는 장면마다 따로 (.sc) · opx2f = 그 장면의 [블룸, 전체 섞기] */
extern OpxSpark SPK2[SPARK_MAX];
extern int nSPK2;
extern OpxL OPX2[OPX_MAX];
extern int nOPX2;
int *opx2f(int sc);
void rd_afi_set(struct Obj *o, double str, double sec, int gap);
int gfx_shown(struct Obj *o);
void rd_afi_get(const struct Obj *o, double *v);
int opx2scn(void);
#define OGLOW_MAX 64
/* opx.setObjGlow — 겉면이 빛나고 둘레를 비추는 오브젝트 (세기 = opx.setLight 와 같은 식) */
extern char OGLOW_ID[OGLOW_MAX][64];
extern double OGLOW_S[OGLOW_MAX];
extern int nOGLOW;
/* 재질이 바뀜 → 기억한 GPU 항목 버림 */
extern OpxL OPX[OPX_MAX];
extern int nOPX;
extern unsigned OPX_VER;
extern int OPX_RT, OPX_PX, TRA_QLT, OPX_SHADER, OPX_REFR, OPX_BLOOM, OPX_AO, OPX_SHADOW, OPX_SHLV, OPX_LSH, OPX_BLEND,
    OPX_HDR, OPX_TONE;
extern double OPX_EXPO, OPX_GOD, OPX_GI;
void rd_mat_changed(void);
extern int OPX_ENV;
int rd_env_map(const unsigned char *data, int n);
int rd_env_zone(const char *id, const double *c, const double *s);
int rd_env_zone_off(const char *id);

/* 색 보정: [0] = dis. (2D 오브젝트 뒤 · UI 앞) · [1] = oje. (3D 뒤) */
typedef struct {
    int on;
    float b, c, s, w, g, t[3], tk, vk, vr;
    const char *fx;
} ColGrade;

extern ColGrade CGR[2];
#define M3BM(m) \
    ((m)->blend == 8 ? 0 \
     : (m)->blend    ? (m)->blend \
                  : OPX_BLEND) /* 섞기 방식: blend 0 = 전체 값 따름 · 1–7 = 방식 · 8 = 따로 보통 */

typedef struct {
    int on;
    double ang, rad, str;
    char tex[256];
} SkyBody;

extern SkyBody SKY_SUN, SKY_MOON;

/* opx.setRealTransRate (1 = 유리처럼 · 0 = 불투명) */
typedef struct {
    int on, ult;
    char tex[256];
    double h, dir[2], rate;
} SkyCloud;

extern SkyCloud SKY_CLOUD; /* tra.setCloud (구름층) */ /* tra.setSun · setMoon (하늘 · 시간대) */
extern double OPX_TR; /* OPX_SHADER = opx.setShader (사실적 빛 · 기본 1) */
extern Cave **CAVES;
extern int nCAVES;
int cave_surf_open(const Terra *T, double x, double z);
double cave_surf_val(const Terra *T, double x, double z);
double cave_min_cs(const Terra *T);
Cave *cave_new(const char *id, Terra *T, double cs);
double cave_base(const Cave *C, double x, double y, double z); /* 바탕 (지형 아래 · 바위 덩어리 안 = 양수) */
double cave_den(const Cave *C, double base, double c); /* 바위 밀도 = max(min(바탕, −c), −c − 8 칸) · 양수 = 바위 */
void cave_room_add(Cave *C, const double *c, const double *r);
Cave *cave_of(const char *id);
CaveCh *cave_chunk(Cave *C, int ci, int cj, int ck, int make);
void cave_apply(Cave *C, const double *lo, const double *hi, CaveSd f, const void *u, int fill, double rough,
                double rsz, double soft);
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
/* run.c: 프로젝트 폴더에 씀 (overWriteFile 과 같은 규칙) · 0 = 쓸 수 없는 경로 */
int jb_write_proj(const char *raw, const char *from, const unsigned char *b, size_t n, char **outPath);
int cave_load(Cave *C, const unsigned char *b, size_t len);
int cave_ray(Cave *C, const double *o, const double *d, double maxT, double *hit);
/* 눈 a → b 사이를 동굴 바위 (지형 포함) 가 막음 — 가린 동굴 조각 · 물체 건너뜀 · jook 가림 */
int cave_blocked(const double *a, const double *b);
extern int CAVE_VER;
int ter_splat(Terra *T, const unsigned char *b, size_t len); /* R G B A = 겹 1 ~ 4 */
void ter_retex(Terra *T); /* 겹이 바뀜 → 모든 조각 텍스쳐 다시 */
void ter_weights(const Terra *T, int i, int j, float *w8); /* 꼭짓점 (i, j) 의 겹 몫 8 개 (합 1) */
unsigned char *ter_grass_px(TerGrass *g, int *w, int *h);
/* 풀 그림 (RGBA · 없으면 기본 풀잎) */
void ter_grass_far(
    Terra *T, int cx, int cz,
    unsigned char *out); /* 조각의 꼭짓점마다 풀 덮임 (RGB = 풀 평균 색 · A = 덮임 0 ~ 255 · 일정 이상 덮인 땅만) */
int ter_grass_gen(const Terra *T, int cx, int cz, float **out, double frac);
void ter_grass_tint(Terra *T, double x, double z, double r, const int *rgb, double k); /* tra.tintGrass */
/* tra.polyBrush · box = 바뀐 칸 · mask = 발자국 */
int ter_poly_brush(Terra *T, const double (*tris)[9], int nt, int type, double w, double v, double soft, int ease,
                   int *box, unsigned char **mask);
void ter_grass_clear(Terra *T, double x, double z, double r); /* tra.clearArea: 반지름 안 풀 없음 · 가장자리 부드럽게 */
void ter_grass_scale(Terra *T, double x, double z, double r, double s); /* tra.scaleGrass */
/* 조각의 풀 포기 (TER_GRF 개씩) — 개수 */
void ter_grass_mod(const Terra *T, const TerGrass *G, double fi, double fj, double *mul,
                   double *sc); /* 그 꼭짓점의 풀 색 곱 (RGB 0 ~ 1) · 키 배율 */
void rd_ter_gone(Terra *T); /* render.c: 조각 텍스쳐를 놓음 */
void rd_ter_gone_grass(TerGrass *g); /* render.c: 풀 텍스쳐를 놓음 */
Value peer_query(Node *e, Env *env);
void peer_close_all(void);
int lm_stmt(Node *c, Env *env, int *st); /* Use Locmitt call lm; (locmitt.c) */
Value lm_value(int k);
void lm_tick(void);
void lm_close_all(void);
/* Canvas 입력칸 (can.setInputBox · g03c_input.c) — 글 · 커서 · 선택은 바이트 자리 (UTF-8 글자 경계) · 그리기는 render
 * (r01) */
/* 표 (dis.setGraph): 칸 수 · 칸 너비 비율 (없으면 같은 너비) · 줄 굵기 · 강조 칸 (1 부터 · 0 = 그 줄 · 열 전체) · 줄
 * 색 · 강조 색 · 칸 글 (위 줄부터) · tic = 칸 글 그림 (render) */
#define TBL_MAXR 256

typedef struct Tbl {
    int gx, gy;
    double *rx;
    int nrx;
    double line;
    int hx, hy;
    char gcol[8], hcol[8];
    char **txt;
    void *tic;
    int ntic;
} Tbl;

void rd_tbl_free(Tbl *t);

/* mode 0 text · 1 number · 2 password · 3 multi · size 0 = 칸 높이에 맞춤 */
typedef struct InBox {
    char *t, *comp, *ph;
    int cur, anc, mode, max, done, ord;
    double size, sx, sy;
    int outline, hasCol;
    char tcol[8];
    double blink;
    struct Obj *o;
} InBox;

/* mode 0 hold · 1 off · 2 loop */
typedef struct VidO {
    struct Vid *v;
    const char *path;
    double st, en, vol, w0, h0;
    int mode, pause, autoSz, isNew, worn;
    unsigned ver;
    void *tex;
    struct Obj *o;
} VidO;

/* Canvas 슬라이더 — ptr = 끌고 있는 손가락 번호 + 1 (0 = 놓음) */
typedef struct Sld {
    double lo, hi, v, step;
    int ptr, done;
    struct Obj *o;
} Sld;

int gfx_sld_held(void);
void gfx_sld_ptr(int ph, int id, double x, double y); /* 0 누름 · 1 끎 · 2 뗌 */
Value gfx_inb_query(Node *e, Env *env); /* can.input.id.text · done */
InBox *gfx_inb_focus(void); /* 지금 고른 칸 (없으면 NULL) */
int gfx_inb_key(int key, int ctl, int shift); /* 고른 칸에 키 (INK_*) — 받았으면 1 */
void gfx_inb_text(const char *s);
void gfx_inb_comp(const char *s); /* 입력기에서 온 글자 · 조합 중 글자 */
int gfx_inb_ptr(int ph, double ux, double uy); /* 누름 0 · 끌기 1 · 뗌 2 (화면 단위) — 칸 고르기 · 커서 자리 */
/* HTML: 숨은 글자 칸의 내용 · 선택 (바이트 아님 · 글자 수) · 조합 중 */
void gfx_inb_web(const char *t, int s0, int s1, const char *comp);
void gfx_inb_web_enter(void);
struct Obj;
void rd_adj_rgb(const struct Obj *o, double *rgb); /* 색조 · 채도 · 명도를 적용한 색 (0 ~ 255) */
double rd_text_w(const char *s, int n, double size);
/* 글자 n 바이트의 폭 (세계 단위) — 입력칸의 커서 자리 */
void rd_units_win(double ux, double uy, double *x, double *y, double *k);

enum {
    INK_LEFT = 1,
    INK_RIGHT,
    INK_UP,
    INK_DOWN,
    INK_HOME,
    INK_END,
    INK_BS,
    INK_DEL,
    INK_ENTER,
    INK_TAB,
    INK_ESC,
    INK_A,
    INK_C,
    INK_X,
    INK_V
};

/* jaw.textInput (textin.c) */
int ti_on(void);
void ti_enable(int on);
void ti_set(const char *s);
char *ti_text(void);
int ti_done(void);
void ti_append(const char *s);
void ti_compose(const char *s);
void ti_backspace(void);
void ti_enter(void);
int rt_need_async(Node *c);
void rt_spawn(void (*fn)(void *), void *ud); /* 새 실행 (스레드) — 차례 맨 뒤 */
void rt_spawn_now(void (*fn)(void *),
                  void *ud); /* 새 실행을 바로 시작 (첫 기다림까지) 한 뒤 돌아옴 — 편집기의 동기 시작 */
int rt_need_async(Node *c);
int rt_alive(void);
/* 이 스레드에서: 최상위 var · 첫 run · 나머지 run 은 새 실행 */
int rt_run_task_here(const char *path);
int rt_run_task_up(const char *path, Tk *up);
Tk *rt_pip_tk(Env *env);
int rt_scene_only(
    const char *path); /* up = 부른 쪽이 장면 칸이면 그 칸의 Tk (그 파일도 칸 안에서 · 칸이 꺼지면 같이 멈춤) */
void rt_setup_task(const char *path, Tk *up);
int rt_run_body_thread(NodeList *body, Env *env);
int rt_wait_until(int (*pred)(void *), void *ud, Env *env, int countFrozen);
int rt_frozen_env(Tk *tk, Env *env);
extern Env **LIB_ENVS;
extern Module **LIB_MODS;
extern int NLIB_ENVS;
Env *lib_env(const char *mod);
extern Env *PUB;
double perf_now(void); /* ms — 게임 시계 (일시 정지 동안은 멈춤 · rt_pause) */
/* 일시 정지 (Emulator · Alt+Space) — 문장 · 물리 · 움직임 · 기다림 · 소리가 멈추고 화면 · 입력만 돎 */
extern volatile int RT_PAUSE;
void rt_pause(int on);
void rt_fast(int on); /* 빨리 감기 — Emulator 지점 불러오기 */
double rt_mono(void); /* 실제 시각 ms (실행 조각 나누기) */
void rt_speed(double k); /* 게임 시계 배속 (Emulator) */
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
void emu_capture_guard(void *sdlWindow, int gl); /* 전체 화면에서 캡처 도구가 옛 프레임을 찍지 않게 (Windows) */
void emu_toggle_pause(void);
void emu_copy_tree(const char *src, const char *dst);
void rd_inject(const char *key, int down); /* render.c — 입력 하나 (키 이름 · click@ · move@ · wheel@ · text@) */
extern double RT_T0;

/* jaw 명령 (run.c) · 그래픽 명령 (gfx.c) */
int jaw_call(Node *c, Env *env);
int gfx_call(Node *c, Env *env); /* DisPlayer · colliders · Magellan · Canvas · soundMaster · SeongBin */
Value gfx_value(Node *e, Env *env); /* objprop · objkeep · objvar · canobj · member(Canvas/DisPlayer) · isKeyInput */
Slot *gfx_ovslot(Node *e, Env *env);
Slot *gfx_pslot(const char *name, Env *env, Node *n);
int gfx_oassign(Node *s, Env *env);
void gfx_eassign_obj(Node *target, Env *env, int k, double v, double old);
double *gfx_objmat(Node *e, Env *env, int *r, int *c); /* obj.id.Position 등 — 그 행렬의 자리 */
int gfx_belong(Node *c, Env *env);
int gfx_pip_scn(void);
Tk *gfx_pip_child(int scn);
int gfx_obj_live(const char *id);
void rt_class_obj(const char *obj, int alive); /* 클래스 (실행자) 후킹 */
void rt_module_vars(Module *m, Env *env); /* 파일 최상위 var — jaw.extends 부모부터 */
int gfx_method_targets(Node *c, Env *env, const char ***ids); /* 메서드를 부를 오브젝트 (hero · <태그>) */
/* 그 오브젝트의 귀속 파일 (부모 포함) 에서 함수 → 그 실행의 환경 */
Env *gfx_method_find(const char *id, const char *name, Node **def);
void gfx_need_obj(Node *c); /* 오브젝트가 꺼져 있으면 오류 (methCall 과 같은 글) */
/* 함수 값 부르기 (값은 가져감 · out = NULL 이면 문장) */
int rt_fn_invoke(int fi, Node *c, Value *av, int n, Env *env, Value *out);
int gfx_seq_gate(Env *env); /* 귀속 오브젝트가 꺼져 있으면 켜질 때까지 (S_OK · S_DEAD) */
int key_on(const char *n);
void gfx_init(void);
void gfx_tick_loop(double dt); /* 메인 스레드: 밀린 시간만큼 내부 틱 */
void gfx_frame_mark(void); /* 화면 프레임 경계 (닿음 판정 창) */
void gfx_reap(void);
extern volatile int RT_GC_REQ; /* jaw.collectGarbage(); — 다음 그리기 직전 (그리는 스레드 · GIL 안) 에 gfx_gc */
/* 죽은 오브젝트 · 화면 밖 오브젝트의 그리기 캐시 · 말랑한 몸 그리기 사본을 놓고 남는 힙을 OS 에 돌려줌 */
void gfx_gc(void);
void rd_gc_caches(void); /* 죽은 오브젝트를 놓음 (그리기 직전 · GIL 안) */
int gfx_alive_ticker(void);
void gfx_end(void);
