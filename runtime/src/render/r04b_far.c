/* r04b_far.c — 먼 나무 (그림으로 바꿔 그리기)
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 걸음 step 으로 줄였을 때 가장자리의 높이 차 (진짜 ↔ 직선 보간) 의 최대 */
static double terEdgeDev(const Terra *T, int fixed, int a0, int a1, int step, int alongX) {
    if (step <= 1) return 0;
    double mx = 0;
    for (int s0 = a0; s0 < a1; s0 += step) {
        int s1 = s0 + step < a1 ? s0 + step : a1;
        double h0 = alongX ? T->h[(size_t)fixed * T->nx + s0] : T->h[(size_t)s0 * T->nx + fixed],
               h1 = alongX ? T->h[(size_t)fixed * T->nx + s1] : T->h[(size_t)s1 * T->nx + fixed];
        for (int k = s0 + 1; k < s1; k++) {
            double t = (double)(k - s0) / (s1 - s0),
                   hv = alongX ? T->h[(size_t)fixed * T->nx + k] : T->h[(size_t)k * T->nx + fixed];
            mx = fmax(mx, fabs(hv - (h0 + (h1 - h0) * t)));
        }
    }
    return mx;
}

/* Terra 풀: 보이는 조각 중 가까운 것부터 · 포기마다 엇갈린 판 둘 (양면) · 바람에 윗부분이 흔들림 · 거리 끝 25% 에서
 *   키가 줄어 사라짐 (툭 생기지 않게)
 *   포기는 조각마다 한 번 만들어 둠 (높이 · 겹이 바뀌면 다시) · 프레임 한도 GL 16000 · 기본 그리기 3000 포기 (언덕에
 *     가려진 조각은 건너뜀) */
static CV terCV(const double *w, double u, double v) {
    CV r;
    double d[3] = {w[0] - C3E[0], w[1] - C3E[1], w[2] - C3E[2]};
    r.c[0] = dot3(d, C3R);
    r.c[1] = dot3(d, C3U);
    r.c[2] = dot3(d, C3F);
    r.u = u;
    r.v = v;
    r.l[0] = r.l[1] = r.l[2] = 1;
    r.g[0] = r.g[1] = r.g[2] = r.g[3] = 0;
    return r;
}

/* ---------- 먼 나무 그림 (impostor) — lod 가 있는 내장 모델 (나무 · 덤불 · 바위) 을 8 방향에서 미리 그려 한 장 (8
 *   칸) 에 담고,
 *   화면에서 작으면 (반지름 IMP_PX 화소 아래) 모델 대신 눈을 향한 판 하나 (삼각형 2 개) 로 그림 · 가까운 방향의 칸을 씀
 *   GL = 밉맵 (자동) · 기본 그리기 = 미리 줄인 그림 2 단계 (화면 크기로 고름) ---------- */
#define IMP_N 8
#define IMP_C 128
#define IMP_PX 64 /* 45 → 64: 먼 나무를 더 일찍 그림 (판) 으로 */
#define LOD_PX 150 /* 200 → 150 · 현실적인 나무: 이보다 작으면 가운데 단계 (가지 · 잎 판 줄임) */
#define LOD_FADE 300.0 /* ms */
static int LOD_BUSY; /* 이 프레임에 단계를 바꾸는 중인 물체가 있음 */
/* 개체 한도: 단계가 있는 모델 (나무 · 덤불 · 바위) 의 꼭짓점 합이 한도를 넘으면 단계 거리 (LOD_PX · IMP_PX) 를 LODK
 *   배로 늘려 먼 것부터 그림 (텍스쳐) 으로
 *   — 숲처럼 나무가 뭉친 곳에서 자동 · 한도 아래로 내려가면 천천히 되돌림 (JDH_LODBUD = 한도 · 0 = 끔) */
static double LODK = 1, LODC, LODCp;
static long LODB = -1;

/* ib = 이번 프레임 GPU 로 한 번에 그릴 나무 (자리 3 · 가로 · 세로 배율 · y 회전) */
typedef struct {
    const Model3 *md;
    SDL_Texture *tex[3];
    double hs, y0, cy, rs;
    int ok;
    float *ib;
    int nib, cib;
} Imp;

/* 반구 팔면체 (hemi-octahedral) 격자 IMP_G × IMP_G — 칸마다 위쪽 반구의 한 방향에서 본 그림
 *   방향 d (y ≥ 0) → p = (dx, dz) / (|dx| + |dy| + |dz|) → (u, v) = (px + pz, px − pz) ∈ [−1, 1]² · 보는 방향에 가장
 *     가까운 칸을 그림 (위에서 내려다봐도 맞는 모양)
 *   JDH_IMPAZ=1 = 예전 (옆 8 방향 · 세로 판) */
#define IMP_G 8

static int impOcta(void) {
    static int v = -1;
    if (v < 0) v = getenv("JDH_IMPAZ") == NULL;
    return v;
}

static void impOctDec(double u, double v, double *d) {
    double x = (u + v) / 2, z = (u - v) / 2, y = 1 - fabs(x) - fabs(z);
    d[0] = x;
    d[1] = fmax(0, y);
    d[2] = z;
    norm3(d);
}

static void impOctEnc(const double *d, int *ci, int *cj) {
    double y = fmax(0, d[1]), s = fabs(d[0]) + y + fabs(d[2]);
    if (s < 1e-12) {
        *ci = *cj = IMP_G / 2;
        return;
    }
    double px = d[0] / s, pz = d[2] / s, u = px + pz, v = px - pz;
    int i = (int)floor((u + 1) / 2 * IMP_G), j = (int)floor((v + 1) / 2 * IMP_G);
    *ci = i < 0 ? 0 : i >= IMP_G ? IMP_G - 1 : i;
    *cj = j < 0 ? 0 : j >= IMP_G ? IMP_G - 1 : j;
}

/* 보는 방향 e 에 수직인 오른쪽 · 위 (위가 되도록 세계 y 를 기준 · 바로 위에서면 −z) */
static void impBasis(const double *e, double *ux, double *uy) {
    double up[3] = {0, 1, 0};
    if (fabs(e[1]) > 0.999) {
        up[0] = 0;
        up[1] = 0;
        up[2] = -1;
    }
    cross3(up, e, ux);
    norm3(ux);
    cross3(e, ux, uy);
    norm3(uy);
}

static Imp IMPS[24];
static int nIMP;
static Imp *impBake(Imp *I, const Model3 *md);

static Img *impTexImg(const char *path) {
    /* 풀어 둔 그림 (칸 수 제한 없음 — 넘친 것을 매번 다시 풀면 프레임마다 새어 나감) */
    static char **P;
    static Img **I;
    static int n, cap;
    for (int i = 0; i < n; i++)
        if (!strcmp(P[i], path)) return I[i];
    int w, h, f = 0;
    Img *im = rd_image(path, &w, &h, &f);
    if (f || !imgLoad(im)) im = NULL;
    if (n == cap) {
        cap = cap ? cap * 2 : 32;
        P = jb_realloc(P, sizeof *P * cap);
        I = jb_realloc(I, sizeof *I * cap);
    }
    P[n] = jb_strdup(path);
    I[n] = im;
    n++;
    return im;
}

static SDL_Texture *impMakeTex(const unsigned char *px, int w, int h) {
    unsigned char *bl = rgbBleed(px, w, h);
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) {
        SDL_UpdateTexture(t, NULL, bl ? bl : px, w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    }
    free(bl);
    return t;
}

/* 2 × 2 → 1 (불투명한 것의 평균 · 덮인 몫이 cov 이상이면 불투명) */
static unsigned char *impHalf(const unsigned char *s, int w, int h, double cov) {
    int W = w / 2, H = h / 2;
    unsigned char *d = jb_calloc((size_t)W * H * 4);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int c[3] = {0, 0, 0}, n = 0;
            for (int q = 0; q < 4; q++) {
                const unsigned char *p = s + ((size_t)(y * 2 + (q >> 1)) * w + x * 2 + (q & 1)) * 4;
                if (p[3] >= 128) {
                    for (int e = 0; e < 3; e++) c[e] += p[e];
                    n++;
                }
            }
            unsigned char *o = d + ((size_t)y * W + x) * 4;
            if (n && n >= cov * 4) {
                for (int e = 0; e < 3; e++) o[e] = (unsigned char)(c[e] / n);
                o[3] = 255;
            }
        }
    return d;
}

/* 닫기 (팽창 r 1 → 침식 r 1 · 바늘잎 사이 1 ~ 2 칸 구멍만) · 새로 채운 칸은 주변 불투명 칸 하나의 색 · JDH_IMPHOLES=1
 * = 하지 않음 */
static void impClose(unsigned char *px, int n) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_IMPHOLES") != NULL;
    if (off) return;
    const int R = 1;
    unsigned char *D = jb_calloc((size_t)n * n), *E = jb_calloc((size_t)n * n);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int on = 0;
            for (int dy = -R; dy <= R && !on; dy++)
                for (int dx = -R; dx <= R; dx++) {
                    int X = x + dx, Y = y + dy;
                    if (X < 0 || Y < 0 || X >= n || Y >= n || dx * dx + dy * dy > R * R) continue;
                    if (px[((size_t)Y * n + X) * 4 + 3] >= 128) {
                        on = 1;
                        break;
                    }
                }
            D[(size_t)y * n + x] = (unsigned char)on;
        }
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int on = 1;
            for (int dy = -R; dy <= R && on; dy++)
                for (int dx = -R; dx <= R; dx++) {
                    int X = x + dx, Y = y + dy;
                    if (dx * dx + dy * dy > R * R) continue;
                    if (X < 0 || Y < 0 || X >= n || Y >= n || !D[(size_t)Y * n + X]) {
                        on = 0;
                        break;
                    }
                }
            E[(size_t)y * n + x] = (unsigned char)on;
        }
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            unsigned char *o = px + ((size_t)y * n + x) * 4;
            if (o[3] >= 128 || !E[(size_t)y * n + x]) continue;
            const unsigned char *pick = NULL;
            int k = 0;
            unsigned hsh = (unsigned)(x * 73856093u ^ y * 19349663u);
            for (int dy = -R; dy <= R; dy++)
                for (int dx = -R; dx <= R; dx++) {
                    int X = x + dx, Y = y + dy;
                    if (X < 0 || Y < 0 || X >= n || Y >= n) continue;
                    const unsigned char *q = px + ((size_t)Y * n + X) * 4;
                    if (q[3] >= 128 && (hsh % (unsigned)(++k)) == 0) pick = q;
                    hsh = hsh * 1103515245u + 12345u;
                }
            /* 평균 대신 이웃 한 칸의 색을 그대로 옮김 — 무늬가 뭉개지지 않음 */
            if (pick) {
                for (int e = 0; e < 3; e++) o[e] = pick[e];
                o[3] = 255;
            }
        }
    free(D);
    free(E);
}

/* setPoliageMipmap 이 걸린 그림이면 그 사용자 그림 (그림 나무는 멀리서만 보이므로 처음부터 그것으로 구움) */
static Img *umipPath(const char *path) {
    for (int i = 0; i < nUMP; i++)
        if (UMP[i].im->path && !strcmp(UMP[i].im->path, path) && imgLoad(UMP[i].u)) return UMP[i].u;
    return NULL;
}

static Imp *impGet(const Model3 *md) {
    /* 새로 굽기는 한 프레임에 12 ms 까지만 시작 — 나무 종류가 많은 장면의 첫 화면이 몇 초씩 멈추지 않게 (못 구운 것은
     * 이번 프레임만 단순한 모델로 그림) */
    static int fr = -1, all = -1;
    static double used;
    if (all < 0) {
        const char *e = getenv("JDH_SYNCBAKE");
        all = e && *e == '1';
    }
    if (fr != (int)TER_FRAME) {
        fr = (int)TER_FRAME;
        used = 0;
    }
    /* 사용자 밉맵이 바뀜 → 이미 구운 그림 나무를 같은 자리에서 다시 (가리키는 곳이 그대로라 캐시가 깨지지 않음) */
    if (IMP_DIRTY) {
        IMP_DIRTY = 0;
        for (int i = 0; i < nIMP; i++) {
            for (int q = 0; q < 3; q++)
                if (IMPS[i].tex[q]) {
                    SDL_DestroyTexture(IMPS[i].tex[q]);
                    IMPS[i].tex[q] = NULL;
                }
            IMPS[i].ok = -1;
        }
    }
    for (int i = 0; i < nIMP; i++)
        if (IMPS[i].md == md) {
            if (IMPS[i].ok >= 0) return IMPS[i].ok ? &IMPS[i] : NULL;
            if (used > 12 && !all) return NULL;
            double t0 = perf_now();
            Imp *R = impBake(&IMPS[i], md);
            used += perf_now() - t0;
            return R;
        }
    if (nIMP >= (int)(sizeof IMPS / sizeof IMPS[0])) return NULL;
    if (used > 12 && !all) return NULL;
    double t0 = perf_now();
    Imp *R = impBake(&IMPS[nIMP++], md);
    used += perf_now() - t0;
    return R;
}

typedef struct {
    const Model3 *md;
    Img **im;
    unsigned char *A;
    double cy, rs, rxz, y0, y1, hs;
    int OC, S, AW;
} ImpJob;

static void impViews(void *cx, int k0, int k1) { /* 방향 k0 ~ k1 − 1 의 그림 (방향마다 제 칸에만 씀 → 여러 코어로) */
    const ImpJob *Q = cx;
    const Model3 *md = Q->md;
    unsigned char *A = Q->A;
    const double cy = Q->cy, rs = Q->rs, rxz = Q->rxz, y0 = Q->y0, y1 = Q->y1, hs = Q->hs;
    const int OC = Q->OC, S = Q->S, AW = Q->AW;
    float *Z = jb_alloc(sizeof(float) * S * S);
    unsigned char *B = jb_alloc((size_t)S * S * 4);
    for (int k = k0; k < k1; k++) {
        double e[3], ux[3], uy[3], c0[3], half;
        if (OC) {
            impOctDec(((k % IMP_G) + 0.5) / IMP_G * 2 - 1, ((k / IMP_G) + 0.5) / IMP_G * 2 - 1, e);
            impBasis(e, ux, uy);
            c0[0] = 0;
            c0[1] = cy;
            c0[2] = 0;
            half = rs;
        } else {
            double a = k * 2 * M_PI / IMP_N;
            e[0] = sin(a);
            e[1] = 0;
            e[2] = cos(a);
            ux[0] = cos(a);
            ux[1] = 0;
            ux[2] = -sin(a);
            uy[0] = 0;
            uy[1] = 1;
            uy[2] = 0;
            c0[0] = 0;
            c0[1] = y0 + hs;
            c0[2] = 0;
            half = hs;
        }
        double L[3] = {-0.3 * ux[0] + 0.5 * e[0], 0.8 - 0.3 * ux[1] + 0.5 * e[1], -0.3 * ux[2] + 0.5 * e[2]};
        norm3(L);
        for (int i = 0; i < S * S; i++) Z[i] = -1e30f;
        memset(B, 0, (size_t)S * S * 4);
        for (int pi = 0; pi < md->np; pi++) {
            const Part3 *pt = &md->p[pi];
            Img *im = Q->im[pi];
            int cr = 255, cg = 255, cb = 255;
            if (pt->color[0]) hexRGB(pt->color, &cr, &cg, &cb);
            for (int ti = 0; ti < pt->ntri; ti++) {
                const double *P[3] = {md->v[pt->t[ti][0]], md->v[pt->t[ti][1]], md->v[pt->t[ti][2]]};
                double X[3], Y[3], D[3];
                for (int q = 0; q < 3; q++) {
                    double r[3] = {P[q][0] - c0[0], P[q][1] - c0[1], P[q][2] - c0[2]};
                    X[q] = (dot3(r, ux) + half) / (2 * half) * S;
                    Y[q] = (1 - (dot3(r, uy) + half) / (2 * half)) * S;
                    D[q] = dot3(r, e);
                }
                double e1[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]},
                       e2[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]}, n[3];
                cross3(e1, e2, n);
                norm3(n);
                if (dot3(n, e) < 0) {
                    n[0] = -n[0];
                    n[1] = -n[1];
                    n[2] = -n[2];
                }
                double sh = 0.7 + 0.4 * fmax(0, dot3(n, L)), shv[3] = {sh, sh, sh};
                /* 수관: 둥근 법선 + 안쪽 · 아래쪽은 어둡게 (잎이 하늘을 가림) */
                if (md->leafy && pt->nrm)
                    for (int q = 0; q < 3; q++) {
                        double nn[3] = {pt->nrm[ti][q * 3], pt->nrm[ti][q * 3 + 1], pt->nrm[ti][q * 3 + 2]},
                               dx = P[q][0] / rxz, dz = P[q][2] / rxz, dy = (P[q][1] - y0) / (y1 - y0),
                               in = fmin(1, sqrt(dx * dx + dz * dz) * 0.9 + fmax(0, dy - 0.45) * 1.1);
                        shv[q] = (0.62 + 0.5 * fmax(0, dot3(nn, L))) * (0.62 + 0.38 * in) * 0.95;
                    }
                double ar = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
                if (fabs(ar) < 1e-12) continue;
                int xa = (int)fmax(0, floor(fmin(X[0], fmin(X[1], X[2])))),
                    xb = (int)fmin(S - 1, ceil(fmax(X[0], fmax(X[1], X[2])))),
                    ya = (int)fmax(0, floor(fmin(Y[0], fmin(Y[1], Y[2])))),
                    yb = (int)fmin(S - 1, ceil(fmax(Y[0], fmax(Y[1], Y[2]))));
                const float *uv = pt->uv ? pt->uv[ti] : NULL;
                /* 무게는 x 로 곧게 변함 — 나눗셈은 삼각형에 한 번 */
                const double ia = 1 / ar, dx0 = (Y[1] - Y[2]) * ia, dx1 = (Y[2] - Y[0]) * ia;
                for (int y = ya; y <= yb; y++) {
                    double py = y + 0.5, r0 = (X[1] * (Y[2] - py) - X[2] * (Y[1] - py)) * ia,
                           r1 = (X[2] * (Y[0] - py) - X[0] * (Y[2] - py)) * ia;
                    for (int x = xa; x <= xb; x++) {
                        double px = x + 0.5, w0 = r0 + px * dx0, w1 = r1 + px * dx1, w2 = 1 - w0 - w1;
                        if (w0 < -1e-6 || w1 < -1e-6 || w2 < -1e-6) continue;
                        float z = (float)(w0 * D[0] + w1 * D[1] + w2 * D[2]);
                        if (z <= Z[y * S + x]) continue;
                        double c[3] = {cr, cg, cb};
                        if (im && uv) {
                            double u = w0 * uv[0] + w1 * uv[2] + w2 * uv[4], v = w0 * uv[1] + w1 * uv[3] + w2 * uv[5];
                            long iu = (long)u, iv = (long)v;
                            if (iu > u) iu--;
                            if (iv > v) iv--;
                            int tx = (int)((u - iu) * im->w), ty = (int)((v - iv) * im->h);
                            if (tx >= im->w || tx < 0) tx = 0;
                            if (ty >= im->h || ty < 0) ty = 0;
                            const unsigned char *tp = im->px + ((size_t)ty * im->w + tx) * 4;
                            if (tp[3] < 128) continue;
                            for (int q = 0; q < 3; q++) c[q] *= tp[q] / 255.0;
                        }
                        Z[y * S + x] = z;
                        sh = w0 * shv[0] + w1 * shv[1] + w2 * shv[2];
                        unsigned char *o = B + ((size_t)y * S + x) * 4;
                        for (int q = 0; q < 3; q++) {
                            double cv = c[q] * sh;
                            o[q] = (unsigned char)(cv < 255 ? cv : 255);
                        }
                        o[3] = 255;
                    }
                }
            }
        }
        unsigned char *h1 = impHalf(B, S, S, 0.25); /* 가는 가지도 남게 (1/4 만 덮여도) */
        impClose(h1, IMP_C); /* 잎 사이 작은 구멍을 메움 — 멀리서 바늘잎 사이가 숭숭 뚫려 반투명한 얼룩처럼 보였음 */
        int ox = OC ? (k % IMP_G) * IMP_C : k * IMP_C, oy = OC ? (k / IMP_G) * IMP_C : 0;
        for (int y = 0; y < IMP_C; y++)
            memcpy(A + ((size_t)(oy + y) * AW + ox) * 4, h1 + (size_t)y * IMP_C * 4, IMP_C * 4);
        free(h1);
    }
    free(Z);
    free(B);
}

static Imp *impBake(Imp *I, const Model3 *md) {
    I->md = md;
    I->ok = 0;
    double rxz = 0, y0 = 1e30, y1 = -1e30;
    for (int k = 0; k < md->nv; k++) {
        rxz = fmax(rxz, hypot(md->v[k][0], md->v[k][2]));
        y0 = fmin(y0, md->v[k][1]);
        y1 = fmax(y1, md->v[k][1]);
    }
    if (!(y1 > y0)) return NULL;
    double hs = fmax(rxz, (y1 - y0) / 2) * 1.02;
    I->hs = hs;
    I->y0 = y0;
    double cy = (y0 + y1) / 2, rs = 0;
    for (int k = 0; k < md->nv; k++) {
        double dx = md->v[k][0], dy = md->v[k][1] - cy, dz = md->v[k][2];
        rs = fmax(rs, dx * dx + dy * dy + dz * dz);
    }
    rs = sqrt(rs) * 1.02;
    I->cy = cy;
    I->rs = rs;
    /* 2 배로 그린 뒤 줄임 (가는 가지 · 잎) */
    const int OC = impOcta(), NV = OC ? IMP_G * IMP_G : IMP_N, S = IMP_C * 2, AW = OC ? IMP_C * IMP_G : IMP_C * IMP_N,
              AH = OC ? IMP_C * IMP_G : IMP_C;
    unsigned char *A = jb_calloc((size_t)AW * AH * 4);
    Img **ims = jb_calloc(sizeof(Img *) * (size_t)(md->np + 1));
    /* 그림은 먼저 읽어 둠 */
    for (int pi = 0; pi < md->np; pi++) {
        const Part3 *pt = &md->p[pi];
        ims[pi] = pt->texPath ? impTexImg(pt->texPath) : NULL;
        Img *uu = pt->texPath && nUMP ? umipPath(pt->texPath) : NULL;
        if (uu) ims[pi] = uu;
    }
    ImpJob Q = {md, ims, A, cy, rs, rxz, y0, y1, hs, OC, S, AW};
    jb_pfor(NV, impViews, &Q, 1);
    free(ims);
    I->tex[0] = impMakeTex(A, AW, AH);
    unsigned char *a1 = impHalf(A, AW, AH, 0.5), *a2 = impHalf(a1, AW / 2, AH / 2, 0.5);
    I->tex[1] = impMakeTex(a1, AW / 2, AH / 2);
    I->tex[2] = impMakeTex(a2, AW / 4, AH / 4);
    free(a1);
    free(a2);
    free(A);
    I->ok = I->tex[0] && I->tex[1] && I->tex[2];
    return I->ok ? I : NULL;
}

static int impGpu(const Imp *I, const double *P, double hw, double ht, double yb, double ex, double ez, double u0,
                  double u1, double li);
static int impGpuM(const Imp *I, const double *M, const double *S, const double *B, const float *uv, double ls,
                   double li);
static M3 *IMP_M;
static double R3_NOW;
static int glInsOK;

static int impBatchOn(void) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOIMPBATCH") != NULL;
#ifdef JB_WASM
    return !off && GLON && rtOK() && !OLVX && !OJE_RMODE; /* HTML: WebGL2 = 인스턴싱 늘 있음 (wasm/jbw/ g3Ret uMd 4) */
#else
    return !off && GLON && glInsOK && rtOK() && !OLVX && !OJE_RMODE;
#endif
} /* 지금 그리는 물체 (칸 바뀜 섞기 상태) */

#define IMP_FADE 250.0 /* ms */

/* GPU 묶음에 나무 하나 (자리 3 · 가로 · 세로 배율 · y 회전) */
static void impPush(Imp *J, const double *P, double sh, double sv, double ry) {
    if (J->nib >= J->cib) {
        J->cib = J->cib ? J->cib * 2 : 1024;
        J->ib = jb_realloc(J->ib, sizeof(float) * 6 * J->cib);
    }
    float *o = J->ib + (size_t)J->nib * 6;
    J->nib++;
    o[0] = WOF(P[0], 0);
    o[1] = (float)P[1];
    o[2] = WOF(P[2], 2);
    o[3] = (float)sh;
    o[4] = (float)sv;
    o[5] = (float)ry;
}

static void impDraw(const Imp *I, const double *P, const double *s, double ry, int al) {
    /* 반구 팔면체: 모델 공간에서 눈 쪽 방향 → 가장 가까운 칸 · 판은 그 칸의 방향을 바라봄 (구운 그림과 같은 기하) */
    if (impOcta()) {
        /* 칸 고르기 · 방향 · 빛은 셰이더 (uMd 4) — CPU 는 나무마다 6 개 값만 */
        if (al >= 255 && T3_DF == 0 && impBatchOn()) {
            double sh = fmax(fabs(s[0]), fabs(s[2])), sv = fabs(s[1]);
            impPush((Imp *)I, P, sh, sv, ry);
            if (IMP_M && !MIRP) {
                IMP_M->impC = 0;
                IMP_M->impP = 0;
            }
            double rr = I->rs * fmax(sh, sv), d[3] = {P[0] - C3E[0], P[1] + I->cy * sv - C3E[1], P[2] - C3E[2]},
                   zf = dot3(d, C3F) + rr;
            if (zf > RZMAX) RZMAX = zf;
            {
                double dn = sqrt(dot3(d, d)) - rr;
                if (dn < RZMIN) RZMIN = dn;
            }
            return;
        }
        double cyW = P[1] + I->cy * s[1], dw[3] = {C3E[0] - P[0], C3E[1] - cyW, C3E[2] - P[2]}, dl = sqrt(dot3(dw, dw));
        if (dl < 1e-9) return;
        /* 세계 → 모델 (y 축 −ry) */
        double cy_ = cos(ry), sy_ = sin(ry),
               dm[3] = {(dw[0] * cy_ - dw[2] * sy_) / dl, dw[1] / dl, (dw[0] * sy_ + dw[2] * cy_) / dl};
        int ci, cj;
        impOctEnc(dm, &ci, &cj);
        /* 칸이 바뀌면 IMP_FADE 동안 옛 칸 · 새 칸을 디더로 섞음 (GL · LOD 전환 중이 아닐 때)
         *   칸 경계에서 떨지 않게 새 칸 방향이 지금 칸보다 조금 더 가까울 때만 바꿈 · JDH_NOIMPFADE=1 = 바로 바꿈 */
        static int nofade = -1;
        if (nofade < 0) nofade = getenv("JDH_NOIMPFADE") != NULL;
        M3 *mm = IMP_M;
        int pc = -1;
        double fq = 0;
        if (mm) {
            int nc = cj * IMP_G + ci, cc = mm->impC - 1;
            if (cc >= 0 && cc != nc) {
                double ec[3], en[3];
                impOctDec((cc % IMP_G + 0.5) / IMP_G * 2 - 1, (cc / IMP_G + 0.5) / IMP_G * 2 - 1, ec);
                impOctDec((ci + 0.5) / IMP_G * 2 - 1, (cj + 0.5) / IMP_G * 2 - 1, en);
                if (dot3(en, dm) < dot3(ec, dm) + 0.004) {
                    ci = cc % IMP_G;
                    cj = cc / IMP_G;
                    nc = cc;
                } else if (!MIRP) {
                    mm->impP = (short)(cc + 1);
                    mm->impT = R3_NOW;
                }
            }
            if (!MIRP) mm->impC = (short)(nc + 1);
            if (!nofade && GLON && T3_DF == 0 && mm->impP > 0 && mm->impP != mm->impC) {
                double el = R3_NOW - mm->impT;
                if (el < IMP_FADE && el >= 0) {
                    pc = mm->impP - 1;
                    fq = el / IMP_FADE;
                } else mm->impP = 0;
            }
        }
        int cellI[2] = {ci, cj}, nPass = pc >= 0 ? 2 : 1;
        signed char df0 = T3_DF;
        int q = (int)fmin(15, fmax(1, floor(fq * 16)));
        for (int pass = 0; pass < nPass; pass++) {
            if (nPass == 2) {
                if (pass == 0) {
                    ci = pc % IMP_G;
                    cj = pc / IMP_G;
                    T3_DF = (signed char)-q;
                } else {
                    ci = cellI[0];
                    cj = cellI[1];
                    T3_DF = (signed char)q;
                }
            }
            /* 칸마다 방향 · 오른쪽 · 위 (한 번만 셈 · 숲에서 나무 수천 그루마다 다시 세던 것) */
            static double CB[IMP_G * IMP_G][9];
            static int cbOk;
            if (!cbOk) {
                for (int c = 0; c < IMP_G * IMP_G; c++) {
                    impOctDec((c % IMP_G + 0.5) / IMP_G * 2 - 1, (c / IMP_G + 0.5) / IMP_G * 2 - 1, CB[c]);
                    impBasis(CB[c], CB[c] + 3, CB[c] + 6);
                }
                cbOk = 1;
            }
            const double *e = CB[cj * IMP_G + ci], *ux = e + 3, *uy = e + 6;
            /* 모델 → 세계 (y 축 +ry) */
            double ew[3], uxw[3], uyw[3];
            const double *src[3] = {e, ux, uy};
            double *dst[3] = {ew, uxw, uyw};
            for (int q = 0; q < 3; q++) {
                const double *a = src[q];
                double *b = dst[q];
                b[0] = a[0] * cy_ + a[2] * sy_;
                b[1] = a[1];
                b[2] = -a[0] * sy_ + a[2] * cy_;
            }
            double sh = fmax(fabs(s[0]), fabs(s[2])), sv = fabs(s[1]), hw = I->rs * sh, hh = I->rs * fmax(sh, sv);
            double cw[3] = {P[0], cyW, P[2]}, d[3] = {cw[0] - C3E[0], cw[1] - C3E[1], cw[2] - C3E[2]}, z = dot3(d, C3F);
            if (z < NEAR3) return;
            double hpx = 2 * hh * C3f / z;
            int L = GLON ? 0 : hpx > 96 ? 0 : hpx > 48 ? 1 : 2;
            double nn[3] = {ew[0] * 0.55, 0.83, ew[2] * 0.55},
                   li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light));
            li = fmin(1.3, li / 0.78);
            const double AT = IMP_C * IMP_G;
            float uv[4] = {(float)((ci * IMP_C + 0.5) / AT), (float)((IMP_C - 1) / AT),
                           (float)((cj * IMP_C + 0.5) / AT), (float)((IMP_C - 1) / AT)};
            double B0[3] = {cw[0] - uyw[0] * hh, cw[1] - uyw[1] * hh, cw[2] - uyw[2] * hh};
            if (al >= 255) {
                double M[9] = {uxw[0], uxw[1], uxw[2], uyw[0], uyw[1], uyw[2], ew[0], ew[1], ew[2]},
                       S2[3] = {hw, 2 * hh, 1};
                double ls = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(ew, CAM3.light));
                if (impGpuM(I, M, S2, B0, uv, ls, li)) continue;
            }
            SDL_Color col = {(Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li),
                             (Uint8)al};
            double p0[3], p1[3], p2[3], p3[3];
            for (int q = 0; q < 3; q++) {
                p0[q] = B0[q] - uxw[q] * hw;
                p1[q] = B0[q] + uxw[q] * hw;
                p2[q] = p1[q] + uyw[q] * 2 * hh;
                p3[q] = p0[q] + uyw[q] * 2 * hh;
            }
            double u0 = uv[0], u1 = uv[0] + uv[1], vb = uv[2] + uv[3], vt = uv[2];
            CV v0 = terCV(p0, u0, vb), v1 = terCV(p1, u1, vb), v2 = terCV(p2, u1, vt), v3 = terCV(p3, u0, vt);
            T3_SM = 0;
            T3_IMG = NULL;
            T3_FR = 2;
            T3_YMAX = (float)fmax(fmax(p0[1], p1[1]), fmax(p2[1], p3[1]));
            triEmit(v0, v1, v2, col, I->tex[L], NULL);
            triEmit(v0, v2, v3, col, I->tex[L], NULL);
            T3_FR = 0;
        }
        T3_DF = df0;
        return;
    }
    double ex = C3E[0] - P[0], ez = C3E[2] - P[2], el = hypot(ex, ez);
    if (el < 1e-9) return;
    ex /= el;
    ez /= el;
    double cy = cos(ry), sy = sin(ry), mx = ex * cy - ez * sy, mz = ex * sy + ez * cy, a = atan2(mx, mz);
    int k = ((int)floor(a / (2 * M_PI / IMP_N) + 0.5) % IMP_N + IMP_N) % IMP_N;
    double hw = I->hs * fabs(s[0]), ht = 2 * I->hs * fabs(s[1]), yb = P[1] + I->y0 * s[1], R[3] = {ez, 0, -ex};
    double d[3] = {P[0] - C3E[0], P[1] + ht / 2 - C3E[1], P[2] - C3E[2]}, z = dot3(d, C3F);
    if (z < NEAR3) return;
    double hpx = ht * C3f / z;
    int L = GLON ? 0 : hpx > 96 ? 0 : hpx > 48 ? 1 : 2;
    double nn[3] = {ex * 0.55, 0.83, ez * 0.55}, li = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light));
    li = fmin(1.3, li / 0.78);
    SDL_Color col = {(Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li), (Uint8)fmin(255, 255 * li), (Uint8)al};
    double u0 = (k * IMP_C + 0.5) / (double)(IMP_C * IMP_N), u1 = ((k + 1) * IMP_C - 0.5) / (double)(IMP_C * IMP_N);
    /* GPU 에 올려 둔 판 하나를 같은 그림끼리 한 번에 (CPU 투영 · 흘려 보내기 없음) */
    if (al >= 255 && impGpu(I, P, hw, ht, yb, ex, ez, u0, u1, li)) return;
    double p0[3] = {P[0] - R[0] * hw, yb, P[2] - R[2] * hw}, p1[3] = {P[0] + R[0] * hw, yb, P[2] + R[2] * hw},
           p2[3] = {p1[0], yb + ht, p1[2]}, p3[3] = {p0[0], yb + ht, p0[2]};
    CV v0 = terCV(p0, u0, 0.995), v1 = terCV(p1, u1, 0.995), v2 = terCV(p2, u1, 0.005), v3 = terCV(p3, u0, 0.005);
    T3_SM = 0;
    T3_IMG = NULL;
    T3_FR = 2;
    T3_YMAX = (float)(yb + ht);
    triEmit(v0, v1, v2, col, I->tex[L], NULL);
    triEmit(v0, v2, v3, col, I->tex[L], NULL);
    T3_FR = 0;
}
