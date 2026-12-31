/* r03g_web.c — 웹 (WebGL2) 쪽 같은 일
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* wasm: 같은 삼각형 · 묶음을 JS (wasm/jbw/ gl3) 에 한 번에 넘김 — WebGL2 · 같은 셰이더 (GLSL 300 es) */
__attribute__((import_module("jbwg"), import_name("gl3ok"))) int jbwg_gl3ok(void);
__attribute__((import_module("jbwg"), import_name("gl3"))) void jbwg_gl3(const void *vb, int nv, const int *bat, int nb,
                                                                         const float *u);
int jbw_tex_id(SDL_Texture *t);

typedef struct {
    float x, y, z;
    Uint8 c[4];
    float u, v;
    Uint8 f[4];
    float wx, wy, wz;
} GLV;

__attribute__((import_module("jbwg"), import_name("rbuf"))) int jbwg_rbuf(int old, const void *v, int n);
__attribute__((import_module("jbwg"), import_name("rdel"))) void jbwg_rdel(int id);
/* opx.setHDR: 1 = 16 비트 판 시작 · 0 = 톤매핑해 화면에 */
__attribute__((import_module("jbwg"), import_name("hdr"))) int jbwg_hdr(int on, int tone, float expo);
__attribute__((import_module("jbwg"), import_name("envt"))) void jbwg_envt(int i, const float *A, int aw, int ah,
                                                                           const float *B);
__attribute__((import_module("jbwg"), import_name("envz"))) void jbwg_envz(int i, const float *z);

static void envWasm(void) {
    for (int i = 0; i < EN_MAX; i++) {
        EnvM *E = &ENVS[i];
        if (!E->ready) continue;
        if (E->up) {
            E->up = 0;
            jbwg_envt(i, E->A, E->aw, E->ah, E->B);
        }
        if (i) {
            float z[9];
            for (int q = 0; q < 3; q++) {
                z[q] = WOF(E->c[q], q);
                z[3 + q] = WOF(E->lo[q], q);
                z[6 + q] = WOF(E->hi[q], q);
            }
            jbwg_envz(i, z);
        }
    }
}

__attribute__((import_module("jbwg"), import_name("gl3r"))) void jbwg_gl3r(const float *it, int n, const float *u);
__attribute__((import_module("jbwg"), import_name("gl3i"))) void jbwg_gl3i(const float *ib, int n);
__attribute__((import_module("jbwg"), import_name("gl3p"))) void jbwg_gl3p(const float *p,
                                                                           int n); /* 뼈 팔레트 (칸 수) */
__attribute__((import_module("jbwg"), import_name("gl3t"))) int jbwg_gl3t(const void *v, int nf, int nb,
                                                                          const float *u);
/* 겹친 유리의 뒤 층 (합성 때 먼저) */
__attribute__((import_module("jbwg"), import_name("gl3t2"))) void jbwg_gl3t2(const void *v, int nf, int nb, int nm);
/* opx.setRealTransp — 1 = JS 가 맡음 */
__attribute__((import_module("jbwg"), import_name("mir"))) int jbwg_mir(
    int on, int r, int g, int b); /* 평면 반사 그림 판 (1 = 켜고 비움 · 0 = 화면으로) */

typedef struct {
    float x, y, z;
    Uint8 c[4];
    float n[4];
    Uint8 b[4];
    float sd;
} RTV;

static int rtOK(void) {
    static int ok = -1;
    if (ok < 0) {
        const char *e = getenv("JDH_NORETAIN");
        ok = !(e && *e == '1');
    }
    static int mr = -1;
    if (mr < 0) {
        const char *e = getenv("JDH_NOMIRRT");
        mr = !(e && *e == '1');
    }
    return GLON && ok && (!MIRP || mr);
}

static unsigned rtUp(unsigned old, const RV *v, int n) {
    if (old) RT_BGEN++;
    return (unsigned)jbwg_rbuf((int)old, v, n);
}

static void rtDel(unsigned b) {
    RT_BGEN++;
    if (b) jbwg_rdel((int)b);
}

/* 간접광 (r03h): 셰이더 글 · 격자 그림의 띠 · 셰이더 값 (NULL = 끔 · ss = 화면 공간 판 번호, 없으면 −1) */
__attribute__((import_module("jbwg"), import_name("gis"))) void jbwg_gis(const char *a, const char *b);
__attribute__((import_module("jbwg"), import_name("giu"))) void jbwg_giu(const float *p, int W, int H, int y, int h);
__attribute__((import_module("jbwg"), import_name("giv"))) void jbwg_giv(const float *u, int ss);

static int glInit(void) {
    jbwg_gis(GIG, GIG1);
    int ok = jbwg_gl3ok();
    if (ok) rt_sys("GLManager: 3D 를 GPU 로 그립니다 (WebGL2)");
    else rt_sys("GLManager: WebGL2 가 없어 원래 그리기로 그립니다");
    return ok;
}

static void impFlushGpu(void);
static float *IMPI;
static int nIMPI;
__attribute__((import_module("jbwg"), import_name("umip"))) void jbwg_umip(int id, int L, const void *p, int w, int h);
/* 가까운 땅 직접 칠하기 (wasm/jbw/ g3.td) — tdl = 겹 그림 한 단계 · tdw = 몫 그림 조각 (행 길이 nx) · tdd = 지움 */
__attribute__((import_module("jbwg"), import_name("tdl"))) void jbwg_tdl(int id, int k, int lv, int nlv, const void *p,
                                                                         int w, int h);
__attribute__((import_module("jbwg"), import_name("tdw"))) void jbwg_tdw(int id, int x, int y, int w, int h,
                                                                         const void *p0, const void *p1, int nx,
                                                                         int nz);
__attribute__((import_module("jbwg"), import_name("tdd"))) void jbwg_tdd(int id);

static void tdLayUp(TDet *D, int k, const TerLay *L) {
    for (int l = 0; l < L->nm; l++) jbwg_tdl(D->id, k, l, L->nm, L->mp[l], L->mw[l], L->mh[l]);
    D->lt[k] = 1;
}

static void tdWUp(TDet *D, int x, int y, int w, int h) {
    jbwg_tdw(D->id, x, y, w, h, D->wb[0] + ((size_t)y * D->nx + x) * 4, D->wb[1] + ((size_t)y * D->nx + x) * 4, D->nx,
             D->nz);
    D->wt[0] = D->wt[1] = 1;
}

static void tdFreeGPU(TDet *D) { jbwg_tdd(D->id); }

__attribute__((import_module("jbwg"), import_name("tdp"))) void jbwg_tdp(int id, const float *P);

static void tdPar(TDet *D) { jbwg_tdp(D->id, D->P); }

/* 그림자 (HTML): 계획은 shPlan 그대로 — 셰이더 값 SHU · 칸마다 값 20 개 · 칸마다 그릴 항목 번호를 wasm/jbw/ 로
 * (그림자만 드리우는 화면 밖 항목은 목록 뒤쪽) */
__attribute__((import_module("jbwg"), import_name("gl3s"))) void jbwg_gl3s(const float *u, const float *v, int nv,
                                                                           const int *idx, int ni, int all);
__attribute__((import_module("jbwg"), import_name("mts"))) int jbwg_mts(void);

static int shStreamNear(const double *p, double r) {
    (void)p;
    (void)r;
    return 0;
}

static int shWasm(double zmin, double zmax) { /* 돌려줌 = 본 그림에 그릴 항목 수 */
    int m = 0;
    static RItem *T;
    static int tc;
    for (int i = 0; i < nRIT; i++) m += !RIT[i].sho;
    if (m < nRIT) {
        if (tc < nRIT) {
            tc = nRIT + 256;
            T = jb_realloc(T, sizeof(RItem) * tc);
        }
        int a = 0, b = m;
        for (int i = 0; i < nRIT; i++) T[RIT[i].sho ? b++ : a++] = RIT[i];
        memcpy(RIT, T, sizeof(RItem) * nRIT);
    }
    static int mx;
    if (!mx) mx = jbwg_mts();
    if ((!OPX_SHADOW && !LSn) || !shPlan(zmin, zmax, mx)) {
        jbwg_gl3s(NULL, NULL, 0, NULL, 0, 0);
        return m;
    }
    static float V[27 * 20];
    for (int k = 0; k < nSHV; k++) {
        const ShVw *v = &SHV[k];
        float *o = V + k * 20;
        for (int q = 0; q < 3; q++) {
            o[q] = WOF(v->E[q], q);
            o[3 + q] = (float)v->R[q];
            o[6 + q] = (float)v->U[q];
            o[9 + q] = (float)v->F[q];
        }
        o[12] = v->fl;
        o[13] = (v->f + v->n) / (v->f - v->n);
        o[14] = -2 * v->f * v->n / (v->f - v->n);
        o[15] = (float)v->x;
        o[16] = (float)v->y;
        o[17] = (float)v->S;
        o[18] = (float)v->i0;
        o[19] = (float)v->ni;
    }
    jbwg_gl3s(SHU, V, nSHV, SHI, nSHI, nRIT);
    return m;
}

void jbw_tex_size(SDL_Texture *t, int *w, int *h);

/* tra.setPoliageMipmap (HTML): 텍스쳐 id 가 바뀐 것만 단계별로 줄여 JS 에 (r03 umipApply 와 같은 상자 평균) */
static void umipWasm(void) {
    static int sent[64][2];
    for (int i = 0; i < nUMP; i++) {
        Img *im = UMP[i].im, *u = UMP[i].u;
        SDL_Texture *ts[2] = {im->tex, im->up};
        for (int k = 0; k < 2; k++) {
            SDL_Texture *t = ts[k];
            int id = t ? jbw_tex_id(t) : 0;
            if (!id || sent[i][k] == id * 64 + UMP[i].lv || !imgLoad(u) || !u->px) continue;
            sent[i][k] = id * 64 + UMP[i].lv;
            int W = 0, H = 0;
            jbw_tex_size(t, &W, &H);
            if (W < 1 || H < 1) continue;
            for (int L = UMP[i].lv;; L++) {
                int w = W >> L, h = H >> L;
                if (w < 1) w = 1;
                if (h < 1) h = 1;
                unsigned char *b = jb_alloc((size_t)w * h * 4);
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++) {
                        int x0 = x * u->w / w, x1 = (x + 1) * u->w / w, y0 = y * u->h / h, y1 = (y + 1) * u->h / h;
                        if (x1 <= x0) x1 = x0 + 1;
                        if (y1 <= y0) y1 = y0 + 1;
                        double sm[4] = {0, 0, 0, 0};
                        int n = 0;
                        for (int yy = y0; yy < y1 && yy < u->h; yy++)
                            for (int xx = x0; xx < x1 && xx < u->w; xx++) {
                                const unsigned char *c = u->px + ((size_t)yy * u->w + xx) * 4;
                                double a = c[3];
                                sm[0] += c[0] * a;
                                sm[1] += c[1] * a;
                                sm[2] += c[2] * a;
                                sm[3] += a;
                                n++;
                            }
                        unsigned char *d = b + ((size_t)y * w + x) * 4;
                        for (int q = 0; q < 3; q++) d[q] = (unsigned char)(sm[3] > 0 ? sm[q] / sm[3] + 0.5 : 0);
                        d[3] = (unsigned char)(n ? sm[3] / n + 0.5 : 0);
                    }
                jbwg_umip(id, L, b, w, h);
                free(b);
                if (w == 1 && h == 1) break;
            }
        }
    }
}

#include "r03p_post.c"

static void giVals(void);

static void giWasm(void) {
    if (!GION || !GIA) {
        jbwg_giv(NULL, -1);
        return;
    }
    static int up;
    giVals();
    if (!up) jbwg_giu(GIA, GI_W, GI_H, 0, GI_H);
    else
        for (int b = 0; b < GI_RT / 2; b++) {
            if (!GIUP[b * 2] && !GIUP[b * 2 + 1]) continue;
            jbwg_giu(GIA, GI_W, GI_H, b * GI_TD, GI_TD);
            jbwg_giu(GIA, GI_W, GI_H, GI_HD + b * GI_TI, GI_TI);
        }
    up = 1;
    memset(GIUP, 0, sizeof GIUP);
    if (MIRP) GIU[19] = 0; /* 거울 그림에는 화면 공간 몫을 쓰지 않음 */
    jbwg_giv(GIU, GIU[19] > 0.5f ? PXT_GI : -1);
}

static void glDraw3(void) {
    impFlushGpu();
    if (nUMP) umipWasm();
    static GLV *VB;
    static int cap, *BT, bcap;
    int n3 = nT3B * 3;
    if (!nT3B && !nRIT) return;
    if (cap < n3) {
        cap = n3 + 3072;
        VB = jb_realloc(VB, sizeof(GLV) * cap);
    }
    float zmax = 1, zmin = 1e30f;
    for (int i = 0; i < nT3B; i++) {
        const Tri3 *T = &T3B[T3O[i]];
        GLV *o = &VB[i * 3];
        for (int k = 0; k < 3; k++) {
            o[k].x = T->v[k].position.x;
            o[k].y = T->v[k].position.y;
            o[k].z = T->cz[k];
            memcpy(o[k].c, &T->v[k].color, 4);
            o[k].u = T->v[k].tex_coord.x;
            o[k].v = T->v[k].tex_coord.y;
            memcpy(o[k].f, T->fg[k], 4);
            o[k].wx = o[k].wy = o[k].wz = 0;
            if (nWAT) {
                double cx = (o[k].x - C3W / 2) * T->cz[k] / C3f, cy = (C3H / 2 - o[k].y) * T->cz[k] / C3f,
                       cz = T->cz[k];
                o[k].wx = (float)(C3E[0] - WO[0] + cx * C3R[0] + cy * C3U[0] + cz * C3F[0]);
                o[k].wy = (float)(C3E[1] + cx * C3R[1] + cy * C3U[1] + cz * C3F[1]);
                o[k].wz = (float)(C3E[2] - WO[2] + cx * C3R[2] + cy * C3U[2] + cz * C3F[2]);
            }
            if (T->cz[k] > zmax) zmax = T->cz[k];
            if (T->cz[k] < zmin) zmin = T->cz[k];
        }
    }
    if (nRIT && RZMAX > zmax) zmax = (float)RZMAX;
    float U[720];
    memset(U, 0, sizeof U);
    double n = glNear(zmin), f = zmax * 1.05 + 1;
    U[0] = (float)C3W;
    U[1] = (float)C3H;
    U[2] = (float)((f + n) / (f - n));
    U[3] = (float)(-2 * f * n / (f - n));
    int nw = nWAT > 4 ? 4 : nWAT;
    U[4] = (float)nw;
    U[5] = (float)(WUND < 4 ? WUND : -1);
    U[6] = WOF(C3E[0], 0);
    U[7] = (float)C3E[1];
    U[8] = WOF(C3E[2], 2);
    wqWakes(U + 616); /* 물살 흔적 → wasm/jbw/ uWf (U[616 ~ 711]) */
    wqVals(U + 596); /* tra.setQuality → wasm/jbw/ uWq · uWk (U[600 ~ 615]) */
    for (int k = 0; k < nw; k++) {
        for (int q = 0; q < 4; q++) U[12 + k * 4 + q] = (float)(WAT[k][q] - WO[q < 2 ? 0 : 2]);
        U[28 + k * 4] = (float)WAT[k][4];
        U[28 + k * 4 + 1] = (float)WAT[k][5];
        U[28 + k * 4 + 2] = (float)WQ_ON(k);
        U[28 + k * 4 + 3] = (float)WQK[k][4];
        for (int q = 0; q < 4; q++) U[600 + k * 4 + q] = (float)WQK[k][q];
        for (int q = 0; q < 3; q++) U[44 + k * 3 + q] = (float)(WAT[k][6 + q] / 255);
    }
    for (int q = 0; q < 3; q++) {
        U[56 + q] = (float)C3R[q];
        U[59 + q] = (float)C3U[q];
        U[62 + q] = (float)C3F[q];
        U[67 + q] = (float)(EXF[q] / 255.0);
    }
    U[65] = (float)C3f;
    U[66] = (float)OJE_EXR;
    for (int q = 0; q < 3; q++) U[70 + q] = (float)CAM3.light[q];
    U[73] = (float)CAM3.amb;
    U[74] = (float)PXON();
    U[75] = (float)pxLights(U + 80, U + 144, U + 208); /* opx.setPixeLight → wasm/jbw/ g3Ret */
    U[76] = (float)OPX_TR; /* opx.setRealTransRate → wasm/jbw/ rt */
    rtReflU(U + 280); /* 반사 uniform 12 개 → wasm/jbw/ rt (U[280 ~ 291]) */
    rtLightsU(U + 296); /* 겉면에 비치는 빛 → U[296 ~ 360] */
    U[362] = MIRON ? 1.0f : 0.0f; /* 평면 거울 그림 있음 (wasm/jbw/ rt.mro) */
    /* 붙박이: 광원 오브젝트 · 금속은 꼭짓점 빛 (render.c VS2 uVx 와 같음) · 거울 그림은 거울 면 뒤를 버리고 감기는
     * 방향 반대 · 거울 칸만 칠함 */
    clParams(n, f, U + 576); /* 구름 그림자 → wasm/jbw/ clGL (U[576 ~ 592]) */
    U[367] = OPX_BLOOM && !MIRP && !getenv("JDH_NOBLOOM") ? 1.0f : 0.0f;
    /* opx.setBloom (wasm/jbw/ bloom) */
    if (OPX_AO && !MIRP && !getenv("JDH_NOAO")) {
        const char *e = getenv("JDH_AOR"), *k = getenv("JDH_AOK");
        U[560] = 1;
        U[561] = (float)((f + n) / (f - n));
        U[562] = (float)(-2 * f * n / (f - n));
        U[563] = (float)C3f;
        U[564] = e ? (float)atof(e) : 0.6f;
        U[565] = k ? (float)atof(k) : 1.3f;
    } /* U[512 ~ 540] = 그림자 */ /* opx.setAO → wasm/jbw/ aoGL */
    U[364] = (float)nLOU;
    U[365] = !(OPX_LSH && PXON()) && (nLOU > 0 || RT_MTL) ? 1.0f : 0.0f;
    U[366] = MIRP ? 1.0f : 0.0f;
    if (MIRP) {
        U[368] = (float)MPW[0];
        U[369] = (float)MPW[1];
        U[370] = (float)MPW[2];
        U[371] = (float)(MPW[3] - MPW[0] * WO[0] - MPW[2] * WO[2] + 1e-3);
    } else U[371] = -1e30f;
    {
        float R12[12];
        rtReflU(R12);
        for (int q = 0; q < 6; q++) U[372 + q] = R12[6 + q];
    }
    if (MIRP && MBBon && !getenv("JDH_NOMIRSCISSOR")) {
        int w_ = (int)C3W, h_ = (int)C3H, X0 = (int)floor(MBB[0]) - 2, X1 = (int)ceil(MBB[2]) + 2,
            Y0 = h_ - ((int)ceil(MBB[3]) + 2), Y1 = h_ - ((int)floor(MBB[1]) - 2);
        if (X0 < 0) X0 = 0;
        if (Y0 < 0) Y0 = 0;
        if (X1 > w_) X1 = w_;
        if (Y1 > h_) Y1 = h_;
        if (X1 > X0 && Y1 > Y0) {
            U[378] = 1;
            U[379] = (float)X0;
            U[380] = (float)Y0;
            U[381] = (float)(X1 - X0);
            U[382] = (float)(Y1 - Y0);
        }
    }
    if (nLOU) {
        memcpy(U + 384, LOU, sizeof(float) * 4 * nLOU);
        memcpy(U + 448, LOUC, sizeof(float) * 4 * nLOU);
    }
    giWasm();
    pxJit((int)C3W, (int)C3H);
    U[545] = PXJ[0];
    U[546] = PXJ[1]; /* 화소 안 어긋남 → wasm/jbw/ uJt */
    int hdon = OPX_HDR && !MIRP && !getenv("JDH_NOHDR") ? jbwg_hdr(1, OPX_TONE, (float)OPX_EXPO) : 0;
    int rtj = 0; /* 투명체: 앞면 · 뒷면을 JS 로 (받으면 보통 묶음에서 빼고 반투명 묶음에 512 표시) */
    rtLayers(); /* 겹친 유리: 뒤 층 (1) 을 먼저 gl3t2 로 → 앞 층 (0) 을 gl3t 로 */
    if (!RT_LAYERS) jbwg_gl3t2(NULL, 0, 0, 0);
    for (int LY = RT_LAYERS ? 1 : 0; LY >= 0; LY--) {
        RT_LAYER = LY;
        int nr = 0;
        for (int i = 0; i < nT3B; i++)
            if (T3B[i].rt && !RT_SKIP(&T3B[i])) nr++;
        if (nr) {
            static RTV *V;
            static int vc;
            if (vc < nr * 3) {
                vc = nr * 3 + 3072;
                V = jb_realloc(V, sizeof(RTV) * vc);
            }
            int k = 0, nf = 0;
            for (int pass = 1; pass <= 2; pass++)
                for (int i = 0; i < nT3B; i++) {
                    const Tri3 *T = &T3B[i];
                    if (T->rt != pass || RT_SKIP(T)) continue;
                    float P[3][3];
                    for (int q = 0; q < 3; q++) {
                        float z = T->cz[q] > 1e-6f ? T->cz[q] : T->depth;
                        P[q][0] = (T->v[q].position.x - C3W / 2) * z / C3f;
                        P[q][1] = -(T->v[q].position.y - C3H / 2) * z / C3f;
                        P[q][2] = z;
                    }
                    float a[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]},
                          bb[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]};
                    float nx = a[1] * bb[2] - a[2] * bb[1], ny = a[2] * bb[0] - a[0] * bb[2],
                          nz = a[0] * bb[1] - a[1] * bb[0], l = sqrtf(nx * nx + ny * ny + nz * nz);
                    if (l < 1e-12f) l = 1;
                    nx /= l;
                    ny /= l;
                    nz /= l;
                    if (nx * P[0][0] + ny * P[0][1] + nz * P[0][2] > 0) {
                        nx = -nx;
                        ny = -ny;
                    }
                    for (int q = 0; q < 3; q++) {
                        RTV *o = &V[k++];
                        o->x = T->v[q].position.x;
                        o->y = T->v[q].position.y;
                        o->z = P[q][2];
                        memcpy(o->c, &T->v[q].color, 4);
                        rtVN(T, q, P[q], nx, ny, &o->n[0], &o->n[1]);
                        o->n[2] = 0;
                        o->n[3] = T->sg;
                        o->b[0] = T->bc[0];
                        o->b[1] = T->bc[1];
                        o->b[2] = T->bc[2];
                        o->b[3] = T->a0;
                        o->sd = (pass == 1 ? 1.0f : -1.0f) * (T->ior > 0 ? T->ior : 1.4f);
                    }
                    if (pass == 1) nf = k;
                }
            /* 금속 앞면을 한 번 더 (유리 뒤 금속의 반사용) */
            int nb = k - nf, nm = 0;
            for (int j = 0; j < nf; j++)
                if (V[j].n[3] < 0) nm++;
            if (nm) {
                if (vc < k + nm) {
                    vc = k + nm + 3072;
                    V = jb_realloc(V, sizeof(RTV) * vc);
                }
                for (int j = 0; j < nf; j += 3)
                    if (V[j].n[3] < 0) {
                        memcpy(&V[k], &V[j], sizeof(RTV) * 3);
                        k += 3;
                    }
            }
            U[363] = (float)(k - nf - nb);
            if (LY == 1) jbwg_gl3t2(V, nf, nb, k - nf - nb);
            else rtj = jbwg_gl3t(V, nf, nb, U);
        } else if (LY == 1) jbwg_gl3t2(NULL, 0, 0, 0);
    }
    RT_LAYER = 0;
    int nb = 0, lay = nRIT ? 0 : 0x7fffffff; /* 붙박이 지형을 먼저 그리면 깊이는 그쪽에서 지움 */
    /* 묶음: 처음 · 개수 · 텍스쳐 id · 표시 (1 깊이 씀 · 2 잘라내기 · 4 바닥 판 · 8 이 앞에서 깊이 지움) */
    for (int i = 0; i < nT3B;) {
        const Tri3 *T0 = &T3B[T3O[i]];
        SDL_Texture *t = T0->t;
        int L = T0->lay;
        if (rtj && T0->rt && T0->sg >= 0) {
            int j = i + 1;
            while (j < nT3B && T3B[T3O[j]].rt && T3B[T3O[j]].sg >= 0) j++;
            i = j;
            continue;
        }
        int op = T0->v[0].color.a == 255 && T0->v[1].color.a == 255 && T0->v[2].color.a == 255 && L != 0x30000000 &&
                 !T0->bl,
            cut = op && T0->t && T0->fr == 2;
        int j = i + 1;
        while (j < nT3B) {
            const Tri3 *T = &T3B[T3O[j]];
            if (rtj && T->rt && T->sg >= 0) break;
            if (T->bl != T0->bl) break;
            int o2 = T->v[0].color.a == 255 && T->v[1].color.a == 255 && T->v[2].color.a == 255 &&
                     T->lay != 0x30000000 && !T->bl;
            if (T->t != t || T->lay != L || o2 != op || (o2 && T->fr == 2) != cut || T->gd != T0->gd || T->df != T0->df)
                break;
            j++;
        }
        if (bcap < (nb + 1) * 4) {
            bcap = (nb + 1) * 4 + 1024;
            BT = jb_realloc(BT, sizeof(int) * bcap);
        }
        int *b = &BT[nb * 4];
        b[0] = i * 3;
        b[1] = (j - i) * 3;
        b[2] = t ? jbw_tex_id(t) : 0;
        b[3] = (op ? 1 : 0) | (cut ? 2 : 0) | (T0->gd ? 4 : 0) | (L != lay ? 8 : 0) | (((T0->df + 16) & 31) << 4) |
               (rtj && !op ? 512 : 0) | ((T0->bl & 7) << 12);
        lay = L;
        nb++;
        R3_BAT++;
        i = j;
    }
    if (nRIT) { /* 붙박이 지형: [버퍼 · 꼭짓점 수 · 텍스쳐 · 색 rgba · 풀 거리] */
        ritSort();
        int nMain = shWasm(fmin(zmin, RZMIN), zmax);

        /* [버퍼 · 꼭짓점 수 · 텍스쳐 · 색 rgba · 풀 거리 · 모델? · M 9 · S 3 · P 3 · 발광 3 · 하늘 · uv 4 · 잘라내기
         * · 부드럽게 · 거울] */
        enum { RIF = 64 };

        static float *IT;
        static int icap;
        if (icap < nRIT * RIF) {
            icap = nRIT * RIF + 256;
            IT = jb_realloc(IT, sizeof(float) * icap);
        }
        for (int i = 0; i < nRIT; i++) {
            const RItem *R = &RIT[i];
            float *o = &IT[i * RIF];
            o[0] = (float)R->buf;
            o[1] = (float)R->n;
            o[2] = R->t ? (float)jbw_tex_id(R->t) : 0;
            for (int q = 0; q < 4; q++) o[3 + q] = R->col[q];
            o[7] = R->gn;
            o[8] = (float)R->md;
            memcpy(o + 9, R->M, sizeof R->M);
            memcpy(o + 18, R->S, sizeof R->S);
            memcpy(o + 21, R->P, sizeof R->P);
            memcpy(o + 24, R->gl, sizeof R->gl);
            o[27] = R->sky;
            memcpy(o + 28, R->uv, sizeof R->uv);
            o[32] = (float)R->cut;
            o[33] = (float)R->smo;
            o[34] = (float)R->mir;
            o[35] = R->df;
            memcpy(o + 36, R->mt, sizeof(float) * 4); /* 금속 색 + 반사율 */
            /* 가까운 땅 직접 칠하기 (겹 값 32 개는 tdp) */
            {
                const TDet *D = R->md == 0 ? (const TDet *)R->td : NULL;
                o[40] = D ? (float)D->id : 0;
                o[41] = R->tdb;
                if (D) memcpy(o + 42, D->P, sizeof(float) * 8);
                else memset(o + 42, 0, sizeof(float) * 8);
            }
            /* 현실적인 재질 */
            for (int q = 0; q < 4; q++) {
                o[50 + q] = R->pb[q];
                o[54 + q] = R->pe[q];
            }
            for (int q = 0; q < 3; q++) o[58 + q] = R->pt[q] ? (float)jbw_tex_id(R->pt[q]) : 0;
            o[61] = (float)(R->en + 1);
            o[62] = R->br;
            o[63] = (float)R->sb;
            if (R->sb) o[42] = (float)R->pal;
            /* 먼 나무 한 번에 */
            if (R->md == 4) {
                o[9] = R->im[0];
                o[10] = R->im[1];
                o[11] = R->im[2];
                o[12] = (float)R->io;
                o[13] = (float)R->ni;
            }
            R3_BAT++;
        }
        if (nIMPI) jbwg_gl3i(IMPI, nIMPI);
        if (nPAL) jbwg_gl3p(PALB, nPAL);
        nPAL = 0;
        envWasm();
        jbwg_gl3r(IT, nMain, U);
        FL_RIT = nRIT;
        nRIT = 0;
    }
    int pxa = pxAny(), blm = pxa && U[367] > 0.5f;
    if (blm) U[367] = 0; /* 후처리가 있으면 블룸은 그 뒤에 */
    /* 흘려 보낼 삼각형이 없어도 화면 효과 (AO · 구름 그림자 · 블룸) 는 돌림 */
    if (nT3B || U[560] > 0.5f || U[576] > 0.5f || U[367] > 0.5f) jbwg_gl3(VB, n3, BT, nb, U);
    pxGL((int)C3W, (int)C3H, n, f);
    if (blm) px_bloom((int)C3W, (int)C3H);
    if (hdon) jbwg_hdr(0, OPX_TONE, (float)OPX_EXPO);
    pxFxaa((int)C3W, (int)C3H);
}
