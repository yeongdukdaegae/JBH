/* ml_geom.h — 도형의 점과 면
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- 다각형: N각기둥 (지름 1 · 높이 1 · 밖에서 볼 때 시계 반대) ---- */
static void prism(Node *n, int sides) {
    if (sides < 3) sides = 3;
    if (sides > 32) sides = 32;
    n->sides = sides;
    n->nv = 2 * sides + 2;
    n->nf = 3 * sides;
    for (int i = 0; i < sides; i++) {
        double t = 2 * M_PI * i / sides;
        float x = (float)(0.5 * cos(t)), z = (float)(0.5 * sin(t));
        n->v[i][0] = x;
        n->v[i][1] = .5f;
        n->v[i][2] = z;
        n->v[sides + i][0] = x;
        n->v[sides + i][1] = -.5f;
        n->v[sides + i][2] = z;
    }
    int ct = 2 * sides, cb = ct + 1;
    n->v[ct][0] = n->v[ct][2] = 0;
    n->v[ct][1] = .5f;
    n->v[cb][0] = n->v[cb][2] = 0;
    n->v[cb][1] = -.5f;
    for (int i = 0; i < sides; i++) {
        int j = (i + 1) % sides;
        short *q;
        q = n->f[i];
        q[0] = i;
        q[1] = j;
        q[2] = sides + j;
        q[3] = sides + i;
        q = n->f[sides + i];
        q[0] = ct;
        q[1] = j;
        q[2] = i;
        q[3] = -1;
        q = n->f[2 * sides + i];
        q[0] = cb;
        q[1] = sides + i;
        q[2] = sides + j;
        q[3] = -1;
    }
}

/* 2D 다각형 기본 꼴: 3 = 삼각형 · 4 = 사다리꼴 (꼭짓점 = 감싸는 사각형 기준 -0.5 ~ 0.5) */
static void plg2(Node *n, int k) {
    static const float T3[3][2] = {{0, .5f}, {-.5f, -.5f}, {.5f, -.5f}},
                       T4[4][2] = {{-.5f, -.5f}, {.5f, -.5f}, {.3f, .5f}, {-.3f, .5f}};
    if (k < 3) k = 3;
    if (k > 4) k = 4;
    n->nv = n->sides = k;
    for (int q = 0; q < k; q++) {
        n->v[q][0] = k == 3 ? T3[q][0] : T4[q][0];
        n->v[q][1] = k == 3 ? T3[q][1] : T4[q][1];
        n->v[q][2] = 0;
    }
}

/* ---- 부드러운 모델링: 도형 (setShape) · 회전체 (setLathe) · 메타볼 (setBlob) · 직접 만든 면 (setSurface) ---- */
#define NSHK 12
static const char *SHK[NSHK] = {"cylinder", "cone",      "pyramid", "capsule", "torus", "hemisphere",
                                "wedge",    "icosphere", "stairs",  "tube",    "arch",  "roundbox"};
static const wchar_t *SHKEY[NSHK] = {L"SH_CYLINDER", L"SH_CONE", L"SH_PYRAMID", L"SH_CAPSULE", L"SH_TORUS", L"SH_HEMI",
                                     L"SH_WEDGE",    L"SH_ICO",  L"SH_STAIRS",  L"SH_TUBE",    L"SH_ARCH",  L"SH_RBOX"};
/* 첫 값의 기본 (값을 안 줬을 때 코드에 씀 · oje.c m3_shape 와 같음) */
static const double SHD[NSHK] = {24, 24, 4, 12, 24, 12, 0, 2, 5, 24, 16, 0.12};

static int shkIndex(const char *s) {
    for (int i = 0; i < NSHK; i++)
        if (!strcmp(SHK[i], s)) return i;
    return -1;
}

static int isShapeK(const char *k) {
    return !strcmp(k, "shape") || !strcmp(k, "lathe") || !strcmp(k, "blob") || !strcmp(k, "surface");
}

static int hasPts(const Node *n) { return !strcmp(n->kind, "lathe") || !strcmp(n->kind, "blob"); }

static void shapeBuild(const char *k, const double *prm, int np, ShPM *pm) { /* oje.c m3_shape 와 같은 기본값 */
    double p[4];
    for (int i = 0; i < 4; i++) p[i] = i < np ? prm[i] : NAN;
#define PI_(i, d) (isfinite(p[i]) ? (int)p[i] : (d))
#define PD_(i, d) (isfinite(p[i]) ? p[i] : (d))
    if (!strcmp(k, "cylinder")) shCylinder(pm, PI_(0, 24));
    else if (!strcmp(k, "cone")) shCone(pm, PI_(0, 24));
    else if (!strcmp(k, "pyramid")) shPyramid(pm, PI_(0, 4));
    else if (!strcmp(k, "capsule")) shCapsule(pm, PI_(0, 12), PD_(1, 0.5));
    else if (!strcmp(k, "torus")) shTorus(pm, PI_(0, 24), PI_(1, 12), PD_(2, 0.4));
    else if (!strcmp(k, "hemisphere")) shHemisphere(pm, PI_(0, 12));
    else if (!strcmp(k, "wedge")) shWedge(pm);
    else if (!strcmp(k, "icosphere")) shIcosphere(pm, PI_(0, 2));
    else if (!strcmp(k, "stairs")) shStairs(pm, PI_(0, 5));
    else if (!strcmp(k, "tube")) shTube(pm, PI_(0, 24), PD_(1, 0.25));
    else if (!strcmp(k, "arch")) shArch(pm, PI_(0, 16), PD_(1, 0.3));
    else if (!strcmp(k, "roundbox")) shRoundBox(pm, PD_(0, 0.12), PI_(1, 3));
#undef PI_
#undef PD_
}

static void hexPrism(Node *n) { /* 직접 만든 면의 처음 꼴: 육각기둥 (위 · 아래 = 육각형 면 하나) */
    n->nv = 12;
    n->nf = 8;
    memset(n->fk, 0, sizeof n->fk);
    for (int i = 0; i < 6; i++) {
        double t = M_PI / 3 * i;
        for (int h = 0; h < 2; h++) {
            n->v[h * 6 + i][0] = (float)(0.5 * cos(t));
            n->v[h * 6 + i][1] = h ? -.5f : .5f;
            n->v[h * 6 + i][2] = (float)(0.5 * sin(t));
        }
    }
    for (int i = 0; i < 6; i++) {
        int j = (i + 1) % 6;
        short *q = n->f[i];
        q[0] = i;
        q[1] = j;
        q[2] = 6 + j;
        q[3] = 6 + i;
        n->fk[i] = 4;
    }
    for (int i = 0; i < 6; i++) {
        n->f[6][i] = (short)(5 - i);
        n->f[7][i] = (short)(6 + i);
    }
    n->fk[6] = n->fk[7] = 6;
}

enum {
    A_CUBE,
    A_BALL,
    A_PLANE,
    A_POLY,
    A_GROUP,
    A_UNGROUP,
    A_DEL,
    A_COPY,
    A_PASTE,
    A_OPEN,
    A_SAVE,
    A_ALL,
    A_ONE,
    A_COL,
    /* 도형 12 · 곡면 · 다듬기 · 점 */
    A_SH0,
    A_LATHE = A_SH0 + NSHK,
    A_BLOB,
    A_SURF,
    A_FLAT,
    A_SMOOTH,
    A_SUB1,
    A_SUB2,
    A_SUB3,
    A_TOMESH,
    A_PTADD,
    A_PTDEL,
    A_CURVE,
    A_CVDEL,
    A_PCD
};

static int PTI; /* 고른 점 (회전체 옆모양 · 메타볼 공) */
struct ShPM_;
static int nodePM(const Node *n, ShPM *pm, int preview);
static int smoLevel(const Node *n);

/* ---- 받은 글 (실행기 「model id」) → 노드 ---- */
static void fitView(void) {
    double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300};
    int any = 0;
    for (int i = 0; i < NN; i++) {
        if (isGroup(i) || !vis(i)) continue;
        any = 1;
        double e = DIM2 ? fmax(fabs(ND[i].s[0]), fabs(ND[i].s[1])) * 0.71
                        : fmax(fabs(ND[i].s[0]), fmax(fabs(ND[i].s[1]), fabs(ND[i].s[2]))) * 0.87;
        for (int a = 0; a < 3; a++) {
            lo[a] = fmin(lo[a], ND[i].p[a] - e);
            hi[a] = fmax(hi[a], ND[i].p[a] + e);
        }
    }
    if (DIM2 && any) {
        lo[2] = hi[2] = 0;
    }
    if (!any) {
        CEN[0] = CEN[1] = CEN[2] = 0;
        RAD = DIM2 ? 150 : 1;
    } else {
        RAD = 0;
        for (int a = 0; a < 3; a++) {
            CEN[a] = (lo[a] + hi[a]) / 2;
            RAD = fmax(RAD, (hi[a] - lo[a]) / 2);
        }
        if (RAD < 0.1) RAD = 0.1;
    }
    DIST = RAD * 2.6;
}

static void treeBuild(void);
static void propLoad(void);

static void refresh(int tree) {
    if (tree) treeBuild();
    propLoad();
    InvalidateRect(PREV, NULL, FALSE);
}

static void layerStep(int d);
static void kBoneLine(int reset, const char *a, const char *b, double k);

static int loadText(const char *txt) {
    NN = 0;
    SELN = -1;
    kBoneLine(1, NULL, NULL, 0);
    for (const char *ln = txt; ln && *ln;) {
        const char *e = strchr(ln, '\n');
        size_t L = e ? (size_t)(e - ln) : strlen(ln);
        char b[1200];
        if (L > sizeof b - 1) L = sizeof b - 1;
        memcpy(b, ln, L);
        b[L] = 0;
        if (L && b[L - 1] == '\r') b[L - 1] = 0;
        char *f[16];
        int n = 0;
        for (char *q = b; q && n < 16;) {
            f[n++] = q;
            q = strchr(q, '\t');
            if (q) *q++ = 0;
        }
        if (n >= 14 && !strcmp(f[0], "node")) {
            Node *d = addNode();
            snprintf(d->id, sizeof d->id, "%s", f[1]);
            snprintf(d->kind, sizeof d->kind, "%s", f[2]);
            d->par = f[3][0] ? findN(f[3]) : -1;
            sscanf(f[4], "%lf %lf %lf", &d->p[0], &d->p[1], &d->p[2]);
            sscanf(f[5], "%lf %lf %lf", &d->r[0], &d->r[1], &d->r[2]);
            sscanf(f[6], "%lf %lf %lf", &d->s[0], &d->s[1], &d->s[2]);
            /* setShape */
            if (!strncmp(d->kind, "shape:", 6)) {
                snprintf(d->shp, sizeof d->shp, "%s", d->kind + 6);
                snprintf(d->kind, sizeof d->kind, "shape");
            }
            snprintf(d->color, sizeof d->color, "%s", f[7]);
            d->body = atoi(f[8]);
            sscanf(f[9], "%lf %lf %lf", &d->bs[0], &d->bs[1], &d->bs[2]);
            d->rest = 0.3;
            d->brad = atof(f[10]);
            sscanf(f[11], "%lf %lf %lf", &d->bo[0], &d->bo[1], &d->bo[2]);
            /* 실행 중인 게임의 뼈 (kef.setBone) */
        } else if (n >= 3 && !strcmp(f[0], "bone")) kBoneLine(0, f[1], f[2], n >= 4 ? atof(f[3]) : 1);
        /* 도형 값 · 다듬기 */
        else if (n >= 5 && !strcmp(f[0], "prm")) {
            int k = findN(f[1]);
            if (k >= 0) {
                Node *d = &ND[k];
                d->npr = sscanf(f[3], "%lf %lf %lf %lf", &d->prm[0], &d->prm[1], &d->prm[2], &d->prm[3]);
                if (d->npr < 0) d->npr = 0;
                if (d->npr > atoi(f[2])) d->npr = atoi(f[2]);
                d->smo = atoi(f[4]);
            }
        }
        /* 회전체 · 직접 만든 면의 꼭짓점 */
        else if (n >= 3 && !strcmp(f[0], "mv")) {
            int k = findN(f[1]);
            if (k >= 0 && ND[k].nv < MV) {
                Node *d = &ND[k];
                sscanf(f[2], "%f %f %f", &d->v[d->nv][0], &d->v[d->nv][1], &d->v[d->nv][2]);
                d->nv++;
            }
        } else if (n >= 3 && !strcmp(f[0], "mf")) {
            int k = findN(f[1]);
            if (k >= 0 && ND[k].nf < MF) {
                Node *d = &ND[k];
                int c = 0, x;
                char *q = f[2], *e;
                while (c < 8 && (x = (int)strtol(q, &e, 10), e != q)) {
                    d->f[d->nf][c++] = (short)x;
                    q = e;
                }
                if (c >= 3) {
                    for (int z = c; z < 8; z++) d->f[d->nf][z] = -1;
                    d->fk[d->nf++] = (unsigned char)c;
                }
            }
        } else if (n >= 5 && !strcmp(f[0], "face")) {
            int k = findN(f[1]), j = atoi(f[2]) - 1;
            if (k >= 0 && j >= 0 && j < 6) {
                snprintf(ND[k].fcol[j], 8, "%s", f[4]);
                if (n >= 6) snprintf(ND[k].tex[j], 200, "%s", f[5]);
            }
        }
        ln = e ? e + 1 : NULL;
    }
    NU = 0;
    fitView();
    refresh(1);
    return NN;
}
