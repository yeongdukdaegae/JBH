/* ml_view.h — 카메라 · 투영 · 삼각형 · 누른 자리 찾기
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void dimFor(const char *src) {
    int d = codeDim(src);
    if (d == 2 && !DIM2) setDim(1);
    else if (d == 3 && DIM2) setDim(0);
}

/* ================= 미리보기 (GDI · 삼각형을 깊이 차례로 · 빛 하나) ================= */
typedef struct {
    POINT p[3];
    double z;
    COLORREF c;
    int sel, node, face, tex;
} Tri;

static Tri *TB;
static int NT, CAPT;
static double CR[3], CU[3], CF[3], CE[3], CFOC;
static int CW, CH;
static double K2; /* 2D: 화면 픽셀 / 단위 */

static void camSet(int w, int h) {
    CW = w;
    CH = h;
    if (DIM2) {
        CE[0] = CEN[0];
        CE[1] = CEN[1];
        CE[2] = 1000;
        CF[0] = 0;
        CF[1] = 0;
        CF[2] = -1;
        CR[0] = 1;
        CR[1] = CR[2] = 0;
        CU[0] = 0;
        CU[1] = 1;
        CU[2] = 0;
        K2 = h / fmax(DIST, 1e-9);
        CFOC = h;
        return;
    }
    double cp = cos(PIT);
    CE[0] = CEN[0] + DIST * cp * sin(YAW);
    CE[1] = CEN[1] + DIST * sin(PIT);
    CE[2] = CEN[2] + DIST * cp * cos(YAW);
    for (int a = 0; a < 3; a++) CF[a] = CEN[a] - CE[a];
    double L = sqrt(CF[0] * CF[0] + CF[1] * CF[1] + CF[2] * CF[2]);
    for (int a = 0; a < 3; a++) CF[a] /= L;
    /* F × 위 */
    CR[0] = -CF[2];
    CR[1] = 0;
    CR[2] = CF[0];
    L = sqrt(CR[0] * CR[0] + CR[2] * CR[2]);
    if (L < 1e-9) {
        CR[0] = 1;
        L = 1;
    }
    CR[0] /= L;
    CR[2] /= L;
    CU[0] = CR[1] * CF[2] - CR[2] * CF[1];
    CU[1] = CR[2] * CF[0] - CR[0] * CF[2];
    CU[2] = CR[0] * CF[1] - CR[1] * CF[0];
    CFOC = h / 2.0 / tan(30 * M_PI / 180);
}

static int proj(const double *w, POINT *o, double *z) {
    if (DIM2) {
        o->x = (LONG)floor(CW / 2.0 + (w[0] - CEN[0]) * K2 + .5);
        o->y = (LONG)floor(CH / 2.0 - (w[1] - CEN[1]) * K2 + .5);
        *z = 1000 - w[2];
        return 1;
    }
    double d[3] = {w[0] - CE[0], w[1] - CE[1], w[2] - CE[2]}, x = d[0] * CR[0] + d[1] * CR[1] + d[2] * CR[2],
           y = d[0] * CU[0] + d[1] * CU[1] + d[2] * CU[2];
    *z = d[0] * CF[0] + d[1] * CF[1] + d[2] * CF[2];
    if (*z < 0.01) return 0;
    o->x = (LONG)(CW / 2 + CFOC * x / *z);
    o->y = (LONG)(CH / 2 - CFOC * y / *z);
    return 1;
}

static void xf(const Node *n, const double *R, const double *l, double *w) {
    for (int a = 0; a < 3; a++)
        w[a] = n->p[a] + R[a * 3] * l[0] * n->s[0] + R[a * 3 + 1] * l[1] * n->s[1] + R[a * 3 + 2] * l[2] * n->s[2];
}

/* TRN = 그늘에 쓸 법선 (부드러운 음영 · 세계 · NULL = 면 법선) */
static int CUR_N, CUR_F, CUR_T;
static double Z2;
static const double *TRN;

static void triAdd(const double *a, const double *b, const double *c, COLORREF col, int sel) {
    double z0, z1, z2;
    Tri t;
    if (!proj(a, &t.p[0], &z0) || !proj(b, &t.p[1], &z1) || !proj(c, &t.p[2], &z2)) return;
    /* 2D: 앞뒤 없음 · 그늘 없음 · 만든 차례대로 위에 */
    if (DIM2) {
        t.c = col;
        t.z = Z2;
        t.sel = sel;
        t.node = CUR_N;
        t.face = 0;
        t.tex = CUR_T;
        if (NT == CAPT) {
            CAPT = CAPT ? CAPT * 2 : 1024;
            TB = realloc(TB, sizeof(Tri) * CAPT);
        }
        TB[NT++] = t;
        return;
    }
    double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]},
           nn[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    double L = sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
    if (L < 1e-12) return;
    /* 뒷면 */
    double toE[3] = {CE[0] - a[0], CE[1] - a[1], CE[2] - a[2]};
    if (nn[0] * toE[0] + nn[1] * toE[1] + nn[2] * toE[2] <= 0) return;
    static const double LI[3] = {0.35, 0.8, 0.48};
    double k = TRN ? 0.45 + 0.55 * fmax(0, TRN[0] * LI[0] + TRN[1] * LI[1] + TRN[2] * LI[2])
                   : 0.45 + 0.55 * fmax(0, (nn[0] * LI[0] + nn[1] * LI[1] + nn[2] * LI[2]) / L);
    t.c = RGB((int)(GetRValue(col) * k), (int)(GetGValue(col) * k), (int)(GetBValue(col) * k));
    t.z = (z0 + z1 + z2) / 3;
    t.sel = sel;
    t.node = CUR_N;
    t.face = CUR_F;
    t.tex = CUR_T;
    if (NT == CAPT) {
        CAPT = CAPT ? CAPT * 2 : 1024;
        TB = realloc(TB, sizeof(Tri) * CAPT);
    }
    TB[NT++] = t;
}

static const double CUBE[6][4][3] = {/* 실행기의 단위 큐브와 같은 면 차례 (1 위 · 2 +X · 3 -Z · 4 -X · 5 +Z · 6 아래) */
                                     {{-.5, .5, -.5}, {.5, .5, -.5}, {.5, .5, .5}, {-.5, .5, .5}},
                                     {{.5, .5, .5}, {.5, .5, -.5}, {.5, -.5, -.5}, {.5, -.5, .5}},
                                     {{.5, .5, -.5}, {-.5, .5, -.5}, {-.5, -.5, -.5}, {.5, -.5, -.5}},
                                     {{-.5, .5, -.5}, {-.5, .5, .5}, {-.5, -.5, .5}, {-.5, -.5, -.5}},
                                     {{-.5, .5, .5}, {.5, .5, .5}, {.5, -.5, .5}, {-.5, -.5, .5}},
                                     {{-.5, -.5, .5}, {.5, -.5, .5}, {.5, -.5, -.5}, {-.5, -.5, -.5}}};

/* 노드 → 다각형 메쉬 (shapes.h · 실행기와 같은 모양) — 0 = 이 종류는 아님 */
static int nodePM(const Node *n, ShPM *pm, int preview) {
    shInit(pm);
    if (!strcmp(n->kind, "shape")) shapeBuild(n->shp, n->prm, n->npr, pm);
    else if (!strcmp(n->kind, "lathe") && n->nbl >= 2) {
        double pr[32][2];
        for (int k = 0; k < n->nbl; k++) {
            pr[k][0] = n->bl[k][0];
            pr[k][1] = n->bl[k][1];
        }
        shLathe(pm, (const double(*)[2])pr, n->nbl, n->res);
    }
    /* 미리 보기는 촘촘함 40 까지 */
    else if (!strcmp(n->kind, "blob") && n->nbl >= 1) {
        double B[32][4];
        for (int k = 0; k < n->nbl; k++)
            for (int c = 0; c < 4; c++) B[k][c] = n->bl[k][c];
        shBlob(pm, (const double(*)[4])B, n->nbl, preview && n->res > 40 ? 40 : n->res);
    } else if ((!strcmp(n->kind, "surface") || !strcmp(n->kind, "mesh")) && n->nv) {
        for (int k = 0; k < n->nv; k++) shV(pm, n->v[k][0], n->v[k][1], n->v[k][2]);
        for (int f = 0; f < n->nf; f++) {
            int m = n->fk[f] ? n->fk[f] : n->f[f][3] >= 0 ? 4 : 3, ix[8];
            for (int q = 0; q < m; q++) ix[q] = n->f[f][q];
            shF(pm, 0, m, ix, NULL);
        }
    } else if (!strcmp(n->kind, "cube")) {
        for (int f = 0; f < 6; f++) {
            int ix[4];
            for (int q = 0; q < 4; q++) ix[q] = shV(pm, CUBE[f][q][0], CUBE[f][q][1], CUBE[f][q][2]);
            int r[4] = {ix[0], ix[3], ix[2], ix[1]};
            shF(pm, 0, 4, r, NULL);
        }
        shWeld(pm, 1e-9);
    } else return 0;
    return pm->nf > 0;
}

/* -1 평평 · 0 부드러운 음영 · 1 ~ 4 세분화 (도형은 처음부터 부드러움 · 실행기와 같음) */
static int smoLevel(const Node *n) { return n->smo ? n->smo - 2 : isShapeK(n->kind) || n->ncv ? 0 : -1; }

/* 도형 · 다듬은 모양 → 삼각형 (세분화는 미리 보기에서 2 단계까지) */
static int pmTris(const Node *n, const double *R, COLORREF base, int sel) {
    ShPM pm;
    if (!nodePM(n, &pm, 1)) {
        shFree(&pm);
        return 0;
    }
    /* 면 곡선 (실행기와 같음) */
    for (int k = 0; k < n->ncv; k++) {
        int fc = (int)n->cv[k][0];
        if (fc < 0 || fc > pm.nf) continue;
        ShPM o;
        int cs = smoLevel(n) >= 1;
        shBulge(&pm, &o, fc, n->cv[k][1], (int)n->cv[k][2], cs ? 2 : 6, cs ? 1 : 4);
        shFree(&pm);
        pm = o;
    }
    int lv = smoLevel(n);
    for (int l = 0; l < lv && l < 2 && pm.nc < 60000; l++) {
        ShPM o;
        shSubdiv(&pm, &o);
        shFree(&pm);
        pm = o;
    }
    int nt = shTriCount(&pm), t = 0;
    float(*cn)[9] = lv >= 0 && nt ? malloc(sizeof(float) * 9 * nt) : NULL;
    if (cn) shCornerNormals(&pm, cn, SH_CREASE);
    double inv[3];
    for (int a = 0; a < 3; a++) inv[a] = fabs(n->s[a]) > 1e-12 ? 1 / n->s[a] : 0;
    COLORREF c = hexC(n->fcol[0], base);
    CUR_F = 0;
    CUR_T = n->tex[0][0] != 0;
    for (int f = 0; f < pm.nf; f++) {
        int a = pm.fo[f], e = pm.fo[f + 1];
        for (int k = a + 1; k + 1 < e; k++, t++) {
            double W[3][3];
            int ix[3] = {pm.fc[a], pm.fc[k], pm.fc[k + 1]};
            for (int q = 0; q < 3; q++) xf(n, R, pm.v[ix[q]], W[q]);
            double nw[3];
            if (cn) {
                double l[3];
                for (int q = 0; q < 3; q++) l[q] = (cn[t][q] + cn[t][3 + q] + cn[t][6 + q]) * inv[q];
                double L = 0;
                for (int q = 0; q < 3; q++) {
                    nw[q] = R[q * 3] * l[0] + R[q * 3 + 1] * l[1] + R[q * 3 + 2] * l[2];
                    L += nw[q] * nw[q];
                }
                L = sqrt(L);
                if (L > 1e-12) {
                    for (int q = 0; q < 3; q++) nw[q] /= L;
                    TRN = nw;
                }
            }
            triAdd(W[0], W[1], W[2], c, sel);
            TRN = NULL;
        }
    }
    free(cn);
    shFree(&pm);
    return 1;
}

static void nodeTris(int i) {
    Node *n = &ND[i];
    double R[9];
    rotMat(n->r, R);
    COLORREF base = hexC(n->color, RGB(220, 220, 220));
    int sel = 0;
    if (SELN >= 0 && !ONLY)
        for (int k = i; k >= 0 && !sel; k = ND[k].par)
            if (k == SELN) sel = 1;
    CUR_N = i;
    CUR_F = 0;
    CUR_T = n->tex[0][0] != 0;
    if (is2k(n->kind)) { /* 2D: 가운데에서 부채꼴 */
        /* 레이어가 클수록 위 · 같으면 먼저 만든 것이 아래 (엔진과 같음) */
        double L[40][3];
        int k = 0;
        Z2 = NN - i - n->layer * 100000.0;
        COLORREF c = base;
        if (!strcmp(n->kind, "rect")) {
            static const double Q[4][2] = {{-.5, -.5}, {.5, -.5}, {.5, .5}, {-.5, .5}};
            for (k = 0; k < 4; k++) {
                L[k][0] = Q[k][0];
                L[k][1] = Q[k][1];
                L[k][2] = 0;
            }
        } else if (!strcmp(n->kind, "circle"))
            for (k = 0; k < 36; k++) {
                L[k][0] = .5 * cos(k * M_PI / 18);
                L[k][1] = .5 * sin(k * M_PI / 18);
                L[k][2] = 0;
            }
        else
            for (k = 0; k < n->nv && k < 4; k++) {
                L[k][0] = n->v[k][0];
                L[k][1] = n->v[k][1];
                L[k][2] = 0;
            }
        double W[40][3];
        for (int q = 0; q < k; q++) xf(n, R, L[q], W[q]);
        for (int q = 1; q + 1 < k; q++) triAdd(W[0], W[q], W[q + 1], c, sel);
        return;
    }
    /* */
    if ((isShapeK(n->kind) || n->ncv || (!strcmp(n->kind, "mesh") && n->smo >= 2) ||
         (!strcmp(n->kind, "cube") && n->smo >= 3)) &&
        pmTris(n, R, base, sel))
        return;
    if (!strcmp(n->kind, "sphere")) {
        COLORREF c = hexC(n->fcol[0], base);
        int U = 18, V = 10;
        for (int a = 0; a < V; a++)
            for (int b = 0; b < U; b++) {
                double P[4][3], W[4][3];
                int ia[4] = {a, a + 1, a + 1, a}, ib[4] = {b, b, b + 1, b + 1};
                for (int q = 0; q < 4; q++) {
                    double th = M_PI * ia[q] / V, ph = 2 * M_PI * ib[q] / U;
                    P[q][0] = .5 * sin(th) * cos(ph);
                    P[q][1] = .5 * cos(th);
                    P[q][2] = .5 * sin(th) * sin(ph);
                    xf(n, R, P[q], W[q]);
                }
                triAdd(W[0], W[2], W[1], c, sel);
                triAdd(W[0], W[3], W[2], c, sel);
            }
        return;
    }
    if (!strcmp(n->kind, "plane")) {
        double P[4][3] = {{-.5, 0, -.5}, {.5, 0, -.5}, {.5, 0, .5}, {-.5, 0, .5}}, W[4][3];
        for (int q = 0; q < 4; q++) xf(n, R, P[q], W[q]);
        COLORREF c = hexC(n->fcol[0], base);
        triAdd(W[0], W[3], W[2], c, sel);
        triAdd(W[0], W[2], W[1], c, sel);
        triAdd(W[0], W[1], W[2], c, sel);
        triAdd(W[0], W[2], W[3], c, sel);
        return;
    }
    if (!strcmp(n->kind, "mesh") && n->nv) {
        COLORREF c = hexC(n->fcol[0], base);
        for (int f = 0; f < n->nf; f++) {
            double W[4][3];
            int k = n->f[f][3] >= 0 ? 4 : 3;
            for (int q = 0; q < k; q++) {
                double l[3] = {n->v[n->f[f][q]][0], n->v[n->f[f][q]][1], n->v[n->f[f][q]][2]};
                xf(n, R, l, W[q]);
            }
            triAdd(W[0], W[1], W[2], c, sel);
            if (k == 4) triAdd(W[0], W[2], W[3], c, sel);
        }
        return;
    }
    int isCube = !strcmp(n->kind, "cube"); /* 모델 (model:…) 은 아직 꼭짓점을 받지 않음 → 크기 상자로 */
    for (int f = 0; f < 6; f++) {
        double W[4][3];
        for (int q = 0; q < 4; q++) xf(n, R, CUBE[f][q], W[q]);
        COLORREF c = isCube ? hexC(n->fcol[f], base) : RGB(150, 150, 170);
        CUR_F = isCube ? f : 0;
        CUR_T = n->tex[CUR_F][0] != 0;
        triAdd(W[0], W[3], W[2], c, sel);
        triAdd(W[0], W[2], W[1], c, sel);
    }
}

static int triCmp(const void *a, const void *b) {
    double x = ((const Tri *)a)->z, y = ((const Tri *)b)->z;
    return x < y ? 1 : x > y ? -1 : 0;
}

static void line3(HDC dc, const double *a, const double *b) {
    POINT p, q;
    double z;
    if (proj(a, &p, &z) && proj(b, &q, &z)) {
        MoveToEx(dc, p.x, p.y, NULL);
        LineTo(dc, q.x, q.y);
    }
}

static void colliders(HDC dc) { /* jook 몸 = 초록 선 (상자 · 공) */
    HPEN pn = CreatePen(PS_SOLID, S(2), RGB(77, 226, 180));
    HGDIOBJ op = SelectObject(dc, pn);
    for (int i = 0; i < NN; i++) {
        Node *n = &ND[i];
        if (!vis(i) || (n->body != 1 && n->body != 2)) continue;
        double R[9];
        rotMat(n->r, R);
        double c[3] = {n->p[0] + n->bo[0], n->p[1] + n->bo[1], n->p[2] + n->bo[2]};
        if (is2k(n->kind)) {
            if (n->body != 1) continue;
            double P[5][3];
            static const int SG[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
            for (int k = 0; k < 5; k++) {
                double l[2] = {n->bo[0] + SG[k][0] * n->bs[0] / 2, n->bo[1] + SG[k][1] * n->bs[1] / 2};
                for (int a = 0; a < 3; a++) P[k][a] = n->p[a] + R[a * 3] * l[0] + R[a * 3 + 1] * l[1];
                P[k][2] = 0;
            }
            for (int k = 0; k < 4; k++) line3(dc, P[k], P[k + 1]);
            continue;
        }
        if (n->body == 1) {
            double P[8][3];
            for (int k = 0; k < 8; k++) {
                double l[3] = {(k & 1 ? .5 : -.5) * n->bs[0], (k & 2 ? .5 : -.5) * n->bs[1],
                               (k & 4 ? .5 : -.5) * n->bs[2]};
                for (int a = 0; a < 3; a++)
                    P[k][a] = c[a] + R[a * 3] * l[0] + R[a * 3 + 1] * l[1] + R[a * 3 + 2] * l[2];
            }
            for (int k = 0; k < 8; k++)
                for (int b = 1; b < 8; b <<= 1)
                    if (!(k & b)) line3(dc, P[k], P[k | b]);
        } else
            for (int ax = 0; ax < 3; ax++) {
                double prev[3];
                for (int s = 0; s <= 32; s++) {
                    double t = s * M_PI / 16, l[3] = {0, 0, 0}, w[3];
                    l[(ax + 1) % 3] = cos(t) * n->brad;
                    l[(ax + 2) % 3] = sin(t) * n->brad;
                    for (int a = 0; a < 3; a++) w[a] = c[a] + l[a];
                    if (s) line3(dc, prev, w);
                    memcpy(prev, w, sizeof w);
                }
            }
    }
    SelectObject(dc, op);
    DeleteObject(pn);
}

/* 0 위치 · 1 크기 · 2 방향 · 3 피벗 (무게 중심 · 몸이 있는 부분만) · GPREV = 피벗을 켜기 전 도구 */
static int GTOOL, GPREV;

static void pivotMark(HDC dc) { /* 고른 것의 무게 중심 (묶음 = 묶음 무게 중심 · 부분 = 몸 가운데 + 무게 중심 칸) */
    if (SELN < 0 || SELN >= NN) return;
    double c[3];
    if (isGroup(SELN)) memcpy(c, ND[SELN].p, sizeof c);
    else partCm(&ND[SELN], c);
    POINT p;
    double z;
    if (!proj(c, &p, &z)) return;
    int r = S(6);
    HPEN pn = CreatePen(PS_SOLID, S(2), RGB(255, 209, 102));
    HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, p.x - r, p.y - r, p.x + r, p.y + r);
    MoveToEx(dc, p.x - r - S(4), p.y, NULL);
    LineTo(dc, p.x + r + S(4), p.y);
    MoveToEx(dc, p.x, p.y - r - S(4), NULL);
    LineTo(dc, p.x, p.y + r + S(4));
    if (GTOOL == 3) { /* 피벗 도구: 고른 범위의 다른 부분 피벗도 작은 점으로 (관절 맞춤 확인) */
        HBRUSH bb = CreateSolidBrush(RGB(255, 209, 102));
        SelectObject(dc, bb);
        SelectObject(dc, GetStockObject(NULL_PEN));
        int q = S(3);
        for (int i = 0; i < NN; i++) {
            if (i == SELN || isGroup(i) || !ND[i].body) continue;
            int k = i;
            while (k >= 0 && k != SELN) k = ND[k].par;
            if (k != SELN && !isGroup(SELN)) continue;
            if (isGroup(SELN) && k != SELN) continue;
            double w[3];
            POINT t;
            double tz;
            partCm(&ND[i], w);
            if (proj(w, &t, &tz)) Ellipse(dc, t.x - q, t.y - q, t.x + q + 1, t.y + q + 1);
        }
        SelectObject(dc, ob);
        DeleteObject(bb);
    }
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pn);
}

static void buildTris(int w, int h) {
    camSet(w, h);
    NT = 0;
    for (int i = 0; i < NN; i++)
        if (!isGroup(i) && vis(i)) nodeTris(i);
    if (NT) qsort(TB, NT, sizeof(Tri), triCmp);
}

static int inTri(const POINT *p, int x, int y) {
    long long d1 = (long long)(x - p[1].x) * (p[0].y - p[1].y) - (long long)(p[0].x - p[1].x) * (y - p[1].y),
              d2 = (long long)(x - p[2].x) * (p[1].y - p[2].y) - (long long)(p[1].x - p[2].x) * (y - p[2].y),
              d3 = (long long)(x - p[0].x) * (p[2].y - p[0].y) - (long long)(p[2].x - p[0].x) * (y - p[0].y);
    return !((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0));
}

/* 가장 앞 */
static int hitTri(int x, int y) {
    RECT r;
    GetClientRect(PREV, &r);
    buildTris(r.right, r.bottom);
    for (int i = NT - 1; i >= 0; i--)
        if (inTri(TB[i].p, x, y)) return i;
    return -1;
}

static void selectNode(int i) {
    SELN = i;
    refresh(0);
}

static void onDrop(int x, int y, const char *pu) { /* 그림 파일을 면에 끌어 놓기 = 텍스쳐 (JDH_IN_DROP) */
    wchar_t *p = jpU2W(pu);
    if (!p) return;
    const wchar_t *ext = wcsrchr(p, L'.');
    if (!ext || (_wcsicmp(ext, L".png") && _wcsicmp(ext, L".jpg") && _wcsicmp(ext, L".jpeg") &&
                 _wcsicmp(ext, L".bmp") && _wcsicmp(ext, L".gif") && _wcsicmp(ext, L".webp"))) {
        H->status(T(L"M_NOTEX"));
        free(p);
        return;
    }
    int t = hitTri(x, y);
    if (t < 0) {
        free(p);
        return;
    }
    int i = TB[t].node, f = TB[t].face;
    if (!strcmp(ND[i].kind, "cube") && GetKeyState(VK_SHIFT) < 0) f = -1; /* Shift = 모든 면 */
    const wchar_t *pj = H->project ? H->project() : L"";
    size_t pl = pj ? wcslen(pj) : 0;
    const wchar_t *rel = p;
    int outside = 1;
    if (pl && !_wcsnicmp(p, pj, pl) && (p[pl] == L'\\' || p[pl] == L'/')) {
        rel = p + pl + 1;
        outside = 0;
    }
    char u[200];
    WideCharToMultiByte(CP_UTF8, 0, rel, -1, u, 200, NULL, NULL);
    u[199] = 0;
    for (char *q = u; *q; q++)
        if (*q == '\\') *q = '/';
    snap();
    if (f < 0)
        for (int k = 0; k < 6; k++) snprintf(ND[i].tex[k], 200, "%s", u);
    else snprintf(ND[i].tex[f], 200, "%s", u);
    selectNode(i);
    wchar_t m[400], fid[100];
    if (f < 0) _snwprintf(fid, 100, L"%hs", ND[i].id);
    else _snwprintf(fid, 100, L"%hs_%d", ND[i].id, f + 1);
    fid[99] = 0;
    _snwprintf(m, 400, T(L"M_TEX"), rel, fid);
    m[399] = 0;
    H->status(outside ? T(L"M_TEXOUT") : m);
    free(p);
}

/* ================= 겹친 UI (미리보기 위 · 반투명 · 테마 색) =================
 *   왼쪽 가장자리 = 아이콘 줄 (노드 · 속성 · 만들기 · 코드 · 보기 · 아래 □ 전체화면) — 누른 것만 미리보기 위에 반투명 패널로
 *   만들기 · 코드 · 보기 = 그 아이콘 옆에 잠깐 뜨는 목록 (하나만) · 노드 · 속성 = 켜 두는 패널
 *   값 칩: 누르면 그 자리에서 입력 (Enter · Esc) · 좌우로 끌면 값이 바뀜 (Shift = 느리게) */
enum { P_TREE, P_PROP, P_ADD, P_CODE, P_VIEW, P_KEF, P_ANIM, NPAN };

static int PAN[NPAN] = {1, 1, 0, 0, 0, 0, 0};

enum {
    K_STRIP = 1,
    K_FULL,
    K_ACT,
    K_ROW,
    K_CHK,
    K_VAL,
    K_PANEL,
    K_TREEP,
    K_TOOL,
    K_KROW,
    K_AOBJ,
    K_ANIM,
    K_TL,
    K_PLAY,
    K_KEY,
    K_MVBAR,
    K_MVF,
    K_ANBTN
};

typedef struct {
    RECT r;
    int k, a;
} Hit;

static Hit HT[800];
static int NH, HOV = -1, TSCR;
static HFONT FI, FS; /* 아이콘 · 작은 글 */
static int EDF = -1; /* 입력 중인 칸 (uAsk) */
static int SCRUB = -1, SCRMOVED;
static double SCRV0;
static POINT SCRP;

static void addHit(int l, int t, int r, int b, int k, int a) {
    if (NH < 800) {
        HT[NH].r.left = l;
        HT[NH].r.top = t;
        HT[NH].r.right = r;
        HT[NH].r.bottom = b;
        HT[NH].k = k;
        HT[NH].a = a;
        NH++;
    }
}

static int hitAt(int x, int y) {
    for (int i = NH - 1; i >= 0; i--) {
        RECT *r = &HT[i].r;
        if (x >= r->left && x < r->right && y >= r->top && y < r->bottom) return i;
    }
    return -1;
}

/* 반투명 사각형 */
static void glass(HDC dc, int l, int t, int r, int b, COLORREF c, int alpha) {
    (void)dc;
    if (r <= l || b <= t) return;
    H->cvAlpha(JG.cv, l + JG.ox, t + JG.oy, r - l, b - t, c, alpha);
}

static COLORREF mix(COLORREF a, COLORREF b, int t) {
    return RGB((GetRValue(a) * (255 - t) + GetRValue(b) * t) / 255, (GetGValue(a) * (255 - t) + GetGValue(b) * t) / 255,
               (GetBValue(a) * (255 - t) + GetBValue(b) * t) / 255);
}

static void txt(HDC dc, const wchar_t *s, int l, int t, int r, int b, COLORREF c, UINT fl) {
    RECT q = {l, t, r, b};
    SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &q, fl | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
}

/* 작은 단추 · 값 칸 */
static void chip(HDC dc, int l, int t, int r, int b, const wchar_t *s, int on, int hov, int k, int a) {
    COLORREF bg = on ? H->color(JDH_C_ACCENT) : mix(H->color(JDH_C_PANEL2), H->color(JDH_C_TEXT), hov ? 40 : 0);
    glass(dc, l, t, r, b, bg, on ? 200 : 170);
    txt(dc, s, l + S(4), t, r - S(4), b, on ? RGB(255, 255, 255) : H->color(JDH_C_TEXT), DT_CENTER);
    addHit(l, t, r, b, k, a);
}

static int isHov(int k, int a) { return HOV >= 0 && HOV < NH && HT[HOV].k == k && HT[HOV].a == a; }

static const wchar_t *PICO[NPAN] = {L"▤", L"✎", L"+", L"{ }", L"◐", L"◇", L"▶"};
static const wchar_t *PKEY[NPAN] = {L"N_TREE", L"N_PROP", L"N_ADD", L"N_CODE", L"N_VIEW", L"N_KEF", L"N_ANIM"};

static int SW_(void) { return S(30); }

static int depthOf(int i) {
    int d = 0;
    for (int k = ND[i].par; k >= 0; k = ND[k].par) d++;
    return d;
}

static const wchar_t *kindName(const Node *n) {
    static wchar_t w[48];
    if (!strcmp(n->kind, "group")) return T(L"K_GROUP");
    if (!strcmp(n->kind, "cube")) return T(L"K_CUBE");
    if (!strcmp(n->kind, "sphere")) return T(L"K_SPHERE");
    if (!strcmp(n->kind, "plane")) return T(L"K_PLANE");
    if (!strcmp(n->kind, "mesh")) return T(L"K_MESH");
    if (!strcmp(n->kind, "rect")) return T(L"K_RECT");
    if (!strcmp(n->kind, "circle")) return T(L"K_CIRC");
    if (!strcmp(n->kind, "plg")) return T(L"K_PLG");
    if (!strcmp(n->kind, "shape")) {
        int k = shkIndex(n->shp);
        if (k >= 0) return T(SHKEY[k]);
    }
    if (!strcmp(n->kind, "lathe")) return T(L"K_LATHE");
    if (!strcmp(n->kind, "blob")) return T(L"K_BLOB");
    if (!strcmp(n->kind, "surface")) return T(L"K_SURF");
    MultiByteToWideChar(CP_UTF8, 0, n->kind, -1, w, 48);
    w[47] = 0;
    return w;
}

static void drawStrip(HDC dc, int H_) {
    int w = SW_();
    glass(dc, 0, 0, w, H_, H->color(JDH_C_PANEL), 215);
    HGDIOBJ of = SelectObject(dc, FI);
    for (int i = 0; i < NPAN; i++) {
        int y = S(6) + i * S(32);
        int on = PAN[i];
        if (on) glass(dc, S(3), y, w - S(3), y + S(28), H->color(JDH_C_ACCENT), 90);
        else if (isHov(K_STRIP, i)) glass(dc, S(3), y, w - S(3), y + S(28), H->color(JDH_C_TEXT), 30);
        if (on) {
            RECT q = {0, y + S(4), S(2), y + S(24)};
            HBRUSH b = CreateSolidBrush(H->color(JDH_C_ACCENT));
            FillRect(dc, &q, b);
            DeleteObject(b);
        }
        txt(dc, PICO[i], 0, y, w, y + S(28), on ? H->color(JDH_C_TEXT) : H->color(JDH_C_DIM), DT_CENTER);
        addHit(0, y, w, y + S(28), K_STRIP, i);
    }
    {
        int y = H_ - S(34);
        if (isHov(K_FULL, 0)) glass(dc, S(3), y, w - S(3), y + S(28), H->color(JDH_C_TEXT), 30);
        txt(dc, FULL ? L"▣" : L"□", 0, y, w, y + S(28), H->color(JDH_C_DIM), DT_CENTER);
        addHit(0, y, w, y + S(28), K_FULL, 0);
    }
    SelectObject(dc, of);
}
