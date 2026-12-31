/* r02c_light.c — 빛 · 물색
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#define OLVX (nOLV && !PXON())
/* 이번 그림에 GPU 금속 (붙박이) 이 있음 → 빛 목록을 셰이더에 */
static int RT_MTL, RT_PB;
static float LOU[16 * 4], LOUC[16 * 4];
static int nLOU; /* 광원 오브젝트 (oje.setObjLight · 예전 빛) → 셰이더 (자리 · 세기 | 색) */
static int LSn, LSid[4];

/* 눈에서 가까운 빛 PXN 개 → 셰이더 (자리 · 닿는 거리² | 색 · 세기 | 방향 · 원뿔 cos (-2 = 점광)) */
static int pxLights(float *lp, float *lc, float *ld) {
    if ((!PXON() && !RT_MTL && !RT_PB && !GION) || !nOLV) return 0;
    int id[OPX_MAX], n = 0;
    double dk[OPX_MAX];
    for (int L = 0; L < nOLV; L++) {
        double d[3] = {OLV[L].p[0] - C3E[0], OLV[L].p[1] - C3E[1], OLV[L].p[2] - C3E[2]};
        dk[L] = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) - sqrt(OLV[L].r2);
        id[n++] = L;
    }
    for (int i = 1; i < n; i++) {
        int x = id[i], j = i;
        while (j > 0 && dk[id[j - 1]] > dk[x]) {
            id[j] = id[j - 1];
            j--;
        }
        id[j] = x;
    }
    if (n > PXN) n = PXN;
    /* 그림자를 드리우는 빛이 앞 차례 (셰이더 k < uLsN) */
    for (int i = 0; i < LSn; i++) {
        int k = i;
        while (k < n && id[k] != LSid[i]) k++;
        int x = LSid[i];
        if (k == n) k = n < PXN ? n++ : n - 1;
        while (k > i) {
            id[k] = id[k - 1];
            k--;
        }
        id[i] = x;
    }
    for (int i = 0; i < n; i++) {
        const OLx *o = &OLV[id[i]];
        for (int q = 0; q < 3; q++) {
            lp[i * 4 + q] = WOF(o->p[q], q);
            lc[i * 4 + q] = (float)o->c[q];
            ld[i * 4 + q] = (float)o->d[q];
        }
        lp[i * 4 + 3] = (float)o->r2;
        lc[i * 4 + 3] = (float)o->s;
        ld[i * 4 + 3] = o->spot ? (float)o->c0 : -2.f;
    }
    return n;
}

static void opxFrame(void) {
    nOLV = 0;
    unsigned key = 2166136261u;
    for (int i = 0; i < nOPX; i++) {
        const OpxL *L = &OPX[i];
        OLx *o = &OLV[nOLV];
        memset(o, 0, sizeof *o);
        memcpy(o->p, L->p, sizeof o->p);
        memcpy(o->c, L->c, sizeof o->c);
        o->s = L->s;
        double r = 24 * sqrt(L->s);
        o->r2 = r * r;
        if (L->spot) {
            o->spot = 1;
            memcpy(o->d, L->d, sizeof o->d);
            if (L->aim[0]) {
                Obj *t = gfx_obj(jb_in(L->aim));
                if (t && t->m3) {
                    double d[3] = {t->pos[0] - L->p[0], t->pos[1] - L->p[1], t->m3->z - L->p[2]}, l = sqrt(dot3(d, d));
                    if (l > 1e-9)
                        for (int q = 0; q < 3; q++) o->d[q] = d[q] / l;
                } else {
                    o->d[0] = 0;
                    o->d[1] = -1;
                    o->d[2] = 0;
                }
            }
            double h = L->ang / 2 * M_PI / 180;
            o->c0 = cos(h);
            o->c1 = cos(h * 0.7);
        }
        const unsigned char *b = (const unsigned char *)o;
        for (size_t q = 0; q < sizeof *o; q++) key = (key ^ b[q]) * 16777619u;
        nOLV++;
    }
    OLKEY = (key ^ (unsigned)CAVE_VER * 2654435761u) | 1;
    if (getenv("JDH_OPXDBG")) {
        static int n_;
        if (n_++ < 2)
            for (int i = 0; i < nOLV; i++)
                fprintf(stderr, "[opx] %d p %.1f %.1f %.1f s %.2f c %.2f %.2f %.2f spot %d d %.2f %.2f %.2f c0 %.2f\n",
                        i, OLV[i].p[0], OLV[i].p[1], OLV[i].p[2], OLV[i].s, OLV[i].c[0], OLV[i].c[1], OLV[i].c[2],
                        OLV[i].spot, OLV[i].d[0], OLV[i].d[1], OLV[i].d[2], OLV[i].c0);
    }
}

/* 2.4 세기 × max(0, n·l) / (1 + d² / (16 세기)) × 끝으로 갈수록 0 (닿는 거리 24 √세기) × 원뿔 */
static double opxF(const OLx *L, const double *w, const double *nn) {
    double d[3] = {L->p[0] - w[0], L->p[1] - w[1], L->p[2] - w[2]}, dd = dot3(d, d);
    if (dd > L->r2) return 0;
    double dl = sqrt(dd), f = dl < 1e-9 ? 1 : fmax(0, dot3(nn, d) / dl);
    if (f <= 0) return 0;
    double k = 1 - dd / L->r2;
    f *= 2.4 * L->s / (1 + dd / (16 * L->s)) * k * k;
    if (L->spot && dl > 1e-9) {
        double ca = -dot3(d, L->d) / dl;
        if (ca <= L->c0) return 0;
        if (ca < L->c1) {
            double t = (ca - L->c0) / (L->c1 - L->c0);
            f *= t * t * (3 - 2 * t);
        }
    }
    return f;
}

/* 물 겉면: 슐리크 프레넬 (물 n = 1.33 → 바로 볼 때 2 % 반사) · 하늘 (배경색) 반사 · 해 반짝임 (블린-퐁) — 꼭짓점마다
 * (JDH_NOWATSH=1 끔) */
static int WATSH = 1;

static double watFres(double c, double f0) {
    c = c < 0 ? 0 : c > 1 ? 1 : c;
    double k = 1 - c, k2 = k * k;
    return f0 + (1 - f0) * k2 * k2 * k;
}

/* md->wat 1 = 유전체 (물 · 기름 · 꿀 …) · 2 = 금속 (수은: 바탕색으로 물든 하늘 반사가 대부분) · fo = 거품 (0 ~ 1 · 흰
 * 거품은 빛을 고루 흩뿌림) */
static void watShade(const Model3 *md, const double *w, const double *n, int r, int g, int b, double li, double fo,
                     double *l3) {
    double v[3] = {C3E[0] - w[0], C3E[1] - w[1], C3E[2] - w[2]};
    norm3(v);
    double f0 = md->wf0 > 0 ? md->wf0 : 0.02, c = dot3(n, v), fr = watFres(fabs(c), f0), sk[3];
    int sr, sg, sb;
    hexRGB(bgNow, &sr, &sg, &sb);
    sk[0] = sr;
    sk[1] = sg;
    sk[2] = sb;
    double sun = li > 0.04 ? fmin(1, li) : 0; /* 굴 안 · 그늘 = 반사도 어두움 */
    double h[3] = {v[0] + CAM3.light[0], v[1] + CAM3.light[1], v[2] + CAM3.light[2]};
    norm3(h);
    /* 날카로운 반짝임 + 넓은 번짐 */
    double nh = fmax(0, dot3(n, h)), sp = 0;
    if (nh > 0.85) {
        double kf = fr / (3 * f0);
        sp = (pow(nh, 260) * 7 + pow(nh, 40) * 0.3) * (kf > 1 ? 1 : 0.3 + 0.7 * kf) * sun;
    }
    const int bc[3] = {r, g, b};
    for (int q = 0; q < 3; q++) {
        double base = bc[q] < 8 ? 8 : bc[q], env = sk[q] * (0.55 + 0.45 * sun);
        /* 금속: 반사색 = 하늘 × 바탕색 */
        if (md->wat == 2) l3[q] = l3[q] * 0.18 + fr * env / 255 * 1.1 + sp * 2.2 * 255 / base;
        else l3[q] = l3[q] * (1 - fr) + fr * env / base + sp * 255 / base;
        /* 거품: 흰색 (빛 받은 만큼) */
        if (fo > 0) {
            double fw = 0.5 * fo * (1 - 0.6 * fr);
            static const int FC[3] = {205, 240, 236};
            l3[q] = l3[q] * (1 - fw) +
                    (TRA_QLT ? fw * FC[q] / base * (0.6 + 0.4 * li) : fw * 235 / base * (0.35 + 0.65 * li));
        }
    }
}

static void opxAdd(const double *w, const double *nn, const float *vis, double *lc) {
    for (int L = 0; L < nOLV; L++) {
        if ((L < 64 && !((OLM >> L) & 1)) || (vis && vis[L] <= 0)) continue;
        double f = opxF(&OLV[L], w, nn);
        if (f <= 0) continue;
        if (vis) f *= vis[L];
        for (int q = 0; q < 3; q++) lc[q] += f * OLV[L].c[q];
    }
}
