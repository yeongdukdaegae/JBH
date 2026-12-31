/* render/r05a1_model.c — GPU 에 올려 둔 모델 (rtModel)
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* 배열 자리 · 개수만 보는 값싼 지문 (다시 만든 모델 · 늘어난 배열은 바로 알아챔) */
static unsigned long long mcFp(const Model3 *md) {
    unsigned long long k = 1469598103934665603ULL;
    uintptr_t a[3] = {(uintptr_t)md->v, (uintptr_t)md->nv, (uintptr_t)md->np};
    k = mcMix(k, a, sizeof a);
    for (int p = 0; p < md->np; p++) {
        const Part3 *pt = &md->p[p];
        uintptr_t b[4] = {(uintptr_t)pt->t, (uintptr_t)pt->ntri, (uintptr_t)pt->uv, (uintptr_t)pt->nrm};
        k = mcMix(k, b, sizeof b);
    }
    return k;
}

static Uint8 nb8(double x) {
    int v = (int)floor((x * 0.5 + 0.5) * 255 + 0.5);
    return (Uint8)(v < 0 ? 0 : v > 255 ? 255 : v);
}

static MCe *mcGet(const Model3 *md) {
    size_t h = ((uintptr_t)md >> 4) * 2654435761u;
    MCe *e = NULL;
    for (int q = 0; q < MCN; q++) {
        MCe *c = &MC[(h + q) & (MCN - 1)];
        if (c->md == md || !c->md) {
            e = c;
            break;
        }
    }
    if (!e) return NULL;
    if (!e->md) {
        e->md = md;
        e->fr = -1;
        e->key = 0;
        e->fp = 0;
        e->stab = 0;
        e->cv = -1;
    }
    if (e->fr == TER_FRAME) return e;
    e->fr = TER_FRAME;
    /* 내용 지문은 처음 120 프레임 동안 매 프레임 · 그 뒤로 안 바뀐 모델은 8 프레임마다 (모델마다 엇갈려) — 숲 · 동굴
     * 조각을 매 프레임 통째로 읽던 CPU 를 줄임 (자리 · 개수 지문은 매 프레임) */
    {
        unsigned long long fp = mcFp(md);
        if (fp == e->fp && e->key && e->np == md->np && e->stab >= 120 && ((TER_FRAME + (long)(h >> 3)) & 7)) return e;
        /* 동굴 조각은 동굴을 팔 때 (CAVE_VER) 만 바뀜 — 내용 지문을 다시 읽지 않음 */
        if (md->cave && fp == e->fp && e->key && e->np == md->np && e->cv == CAVE_VER) return e;
        e->fp = fp;
        e->cv = md->cave ? CAVE_VER : -1;
    }
    unsigned k = mcHash(md);
    if (k == e->key && e->np == md->np) {
        if (e->stab < 1000000) e->stab++;
        return e;
    }
    e->stab = 0;
    if (e->np != md->np) {
        for (int p = 0; p < e->np; p++) rtDel(e->buf[p]);
        free(e->buf);
        free(e->n);
        e->np = md->np;
        e->buf = jb_calloc(sizeof(unsigned) * (md->np ? md->np : 1));
        e->n = jb_calloc(sizeof(int) * (md->np ? md->np : 1));
    }
    e->key = k;
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
    for (int v = 0; v < md->nv; v++)
        for (int a = 0; a < 3; a++) {
            lo[a] = fmin(lo[a], md->v[v][a]);
            hi[a] = fmax(hi[a], md->v[v][a]);
        }
    double ex[3];
    for (int a = 0; a < 3; a++) ex[a] = md->nv ? hi[a] - lo[a] : 0;
    /* 얇은 것 (판) 은 바닥 판이 될 수 있어 원래 길 */
    double mn = fmin(ex[0], fmin(ex[1], ex[2])), mx = fmax(ex[0], fmax(ex[1], ex[2]));
    e->thin = !(mn > 0.05 * mx && mn > 1e-6);
    static RV *B, *AL;
    static int cap, acap;
    int an = 0, tot = 0;
    for (int p = 0; p < md->np; p++) tot += md->p[p].ntri * 3;
    int wantA = md->np > 1 && md->np <= 16 && tot <= 6000;
    if (wantA && acap < tot) {
        acap = tot + 256;
        AL = jb_realloc(AL, sizeof(RV) * acap);
    }
    for (int p = 0; p < md->np; p++) {
        const Part3 *pt = &md->p[p];
        int n = pt->ntri * 3;
        if (n > cap) {
            cap = n + 1024;
            B = jb_realloc(B, sizeof(RV) * cap);
        }
        for (int ti = 0; ti < pt->ntri; ti++) {
            const int *ix = pt->t[ti];
            const double *a = md->v[ix[0]], *b = md->v[ix[1]], *c = md->v[ix[2]];
            double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]},
                   nn[3];
            cross3(e1, e2, nn);
            double L = sqrt(dot3(nn, nn));
            if (L > 1e-300)
                for (int q = 0; q < 3; q++) nn[q] /= L;
            const float *uv = pt->uv ? pt->uv[ti] : NULL;
            double ku = 0, kv = 0;
            if (uv) {
                ku = floor(fmin(uv[0], fmin(uv[2], uv[4])) + 1e-6);
                kv = floor(fmin(uv[1], fmin(uv[3], uv[5])) + 1e-6);
            }
            for (int q = 0; q < 3; q++) {
                RV *o = &B[ti * 3 + q];
                const double *v = md->v[ix[q]];
                o->x = (float)v[0];
                o->y = (float)v[1];
                o->z = (float)v[2];
                o->l[0] = nb8(nn[0]);
                o->l[1] = nb8(nn[1]);
                o->l[2] = nb8(nn[2]);
                o->l[3] = 255;
                o->u = uv ? (float)fmax(0, fmin(1, uv[q * 2] - ku)) : 0;
                o->v = uv ? (float)fmax(0, fmin(1, uv[q * 2 + 1] - kv)) : 0;
                const float *NQ = pt->nrm ? pt->nrm[ti] : pt->fnrm ? pt->fnrm[ti] : NULL;
                if (NQ && !pt->nrm && fabsf(NQ[q * 3]) + fabsf(NQ[q * 3 + 1]) + fabsf(NQ[q * 3 + 2]) < 1e-9f) NQ = NULL;
                if (NQ) {
                    const float *N = NQ + q * 3;
                    double l2 = sqrt((double)N[0] * N[0] + (double)N[1] * N[1] + (double)N[2] * N[2]);
                    if (l2 < 1e-12) l2 = 1;
                    o->g[0] = nb8(N[0] / l2);
                    o->g[1] = nb8(N[1] / l2);
                    o->g[2] = nb8(N[2] / l2);
                } else {
                    o->g[0] = o->l[0];
                    o->g[1] = o->l[1];
                    o->g[2] = o->l[2];
                }
                o->g[3] = 255;
            }
        }
        if (n) e->buf[p] = rtUp(e->buf[p], B, n);
        e->n[p] = n;
        if (wantA && n) {
            memcpy(AL + an, B, sizeof(RV) * n);
            an += n;
        }
    }
    if (an) e->ab = rtUp(e->ab, AL, an);
    e->an = an;
    return e;
}

/* 뼈 번호 · 무게를 삼각형 모서리 차례로 GPU 에 (한 번만 · RV 한 칸에 번호 4 · 무게 4) */
static void skGpu(Skel *S, const MCe *e) {
    const Model3 *B = S->bind;
    int tot = 0, at = 0;
    S->sb = jb_calloc(sizeof(unsigned) * (B->np ? B->np : 1));
    for (int p = 0; p < B->np; p++) tot += B->p[p].ntri * 3;
    RV *v = jb_calloc(sizeof(RV) * (tot ? tot : 1));
    for (int p = 0; p < B->np; p++) {
        int a0 = at;
        for (int t = 0; t < B->p[p].ntri; t++)
            for (int q = 0; q < 3; q++) memcpy(&v[at++], &S->sv[B->p[p].t[t][q]], sizeof(SkVtx));
        if (at > a0) S->sb[p] = rtUp(0, v + a0, at - a0);
    }
    if (e->an > 0) S->sab = rtUp(0, v, tot);
    free(v);
    S->gpu = 1;
}

/* 크기 → Z → X → Y 회전 (render3dIn 과 같은 차례) 의 회전 행렬 (열 = 축의 상) */
static void rtXf(const M3 *m, double *Mm) {
    double cx = cos(m->rot[0] * D2R), sx = sin(m->rot[0] * D2R), cy = cos(m->rot[1] * D2R), sy = sin(m->rot[1] * D2R),
           cz = cos(m->rot[2] * D2R), sz = sin(m->rot[2] * D2R);
    for (int k = 0; k < 3; k++) {
        double x = k == 0, y = k == 1, z = k == 2, t;
        t = x * cz - y * sz;
        y = x * sz + y * cz;
        x = t;
        t = y * cx - z * sx;
        z = y * sx + z * cx;
        y = t;
        t = x * cy + z * sy;
        z = -x * sy + z * cy;
        x = t;
        Mm[k * 3] = x;
        Mm[k * 3 + 1] = y;
        Mm[k * 3 + 2] = z;
    }
}

/* 모델 면 오브젝트 찾기 — 이름표 (해시) 대신 오브젝트 목록이 그대로인 동안 주소를 기억해 둠 (그리는 모델마다 면
 * 수만큼 매 프레임 찾던 것) */
static Obj *faceObj(M3 *m, int pi) {
    unsigned g = gfx_obj_gen();
    if (!m->fco || m->fcg != g) {
        m->fco = jb_realloc(m->fco, sizeof(Obj *) * (m->nf ? m->nf : 1));
        for (int k = 0; k < m->nf; k++) m->fco[k] = gfx_obj(m->fids[k]);
        m->fcg = g;
    }
    return m->fco[pi];
}

/* opx.setObjMetal: 금속 = 주변을 비춤 (반사 방향이 위면 하늘 · 아래면 어두운 땅) × 금속 색 + 해 반짝임 — base (0 ~
 * 255 빛 받은 색) 와 반사율로 섞음 */
/* 사실적 투명 반사 uniform: 카메라 공간 위 · 해 방향 · 하늘 · 땅 색 (0 ~ 1) — 기본 그리기 · GL · WebGL 같은 값 */
static void rtReflU(float *o) {
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]};
    norm3(L);
    o[0] = (float)C3R[1];
    o[1] = (float)C3U[1];
    o[2] = (float)C3F[1];
    o[3] = (float)dot3(L, C3R);
    o[4] = (float)dot3(L, C3U);
    o[5] = (float)dot3(L, C3F);
    int br, bgg, bb;
    hexRGB(bgNow, &br, &bgg, &bb);
    float B3[3] = {(float)br, (float)bgg, (float)bb};
    /* 어두운 배경에서도 밝은 하늘빛을 비춤 */
    for (int c = 0; c < 3; c++) {
        o[6 + c] = fminf(1, (B3[c] * 0.4f + 175) / 255);
        o[9 + c] = (B3[c] * 0.5f + 62) / 255;
    }
}

/* 사실적 투명 겉면에 비치는 optix 빛: 가까운 8 개 · [수, (카메라 공간 자리 3 · 색 × 세기 3 · 닿는 거리² · 0) × 8] */
static int rtLightsU(float *o) {
    int n = 0;
    for (int i = 0; i < nOPX && n < 8; i++) {
        const OpxL *L = &OPX[i];
        double d[3] = {L->p[0] - C3E[0], L->p[1] - C3E[1], L->p[2] - C3E[2]};
        float *q = o + 1 + n * 8;
        q[0] = (float)dot3(d, C3R);
        q[1] = (float)dot3(d, C3U);
        q[2] = (float)dot3(d, C3F);
        for (int c = 0; c < 3; c++) q[3 + c] = (float)(L->c[c] * L->s);
        double r = 24 * sqrt(L->s);
        q[6] = (float)(r * r);
        q[7] = 0;
        n++;
    }
    o[0] = (float)n;
    return n;
}

static void metalCol(const M3 *m, const double *P, const double *n, const double *base, double *out) {
    double v[3] = {P[0] - C3E[0], P[1] - C3E[1], P[2] - C3E[2]};
    norm3(v);
    double d = dot3(v, n), r[3] = {v[0] - 2 * d * n[0], v[1] - 2 * d * n[1], v[2] - 2 * d * n[2]};
    /* (최적화) 배경색 글자를 꼭짓점마다 풀지 않음 */
    static char bgK[16];
    static int br, bgg, bb;
    if (strncmp(bgK, bgNow, 15)) {
        hexRGB(bgNow, &br, &bgg, &bb);
        snprintf(bgK, sizeof bgK, "%s", bgNow);
    }
    /* 사실적 투명 반사와 같은 밝은 하늘빛 */
    double sky[3] = {br * 0.4 + 175, bgg * 0.4 + 175, bb * 0.4 + 175},
           gr[3] = {br * 0.5 + 62, bgg * 0.5 + 62, bb * 0.5 + 62};
    double t = fmax(0, fmin(1, (r[1] + 0.6) / 1.0));
    t = t * t * (3 - 2 * t);
    /* (최적화) pow 대신 곱셈 · 0.85^60 ≈ 6e-5 아래는 버림 */
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]};
    norm3(L);
    double rl = fmax(0, dot3(r, L)), r2 = rl * rl, r4 = r2 * r2, r8 = r4 * r4,
           sp = (rl > 0.85 ? exp(60 * log(rl)) * 320 : 0) + r8 * 40;
    double lg[3] = {0, 0, 0}; /* optix 빛이 금속에 비친 반짝임 */
    /* 반사율 0.9 ~ 1 = 거울처럼 닦은 금속: 넓은 번짐을 줄이고 빛이 작고 또렷한 상으로 (1 이면 번짐 거의 없음) */
    double q = fmax(0, fmin(1, (m->metal - 0.9) / 0.1)), ex = 300 + 2700 * q, ka = 2.5 * (1 + 5 * q),
           kb = 0.4 * (1 - 0.9 * q);
    for (int i = 0; i < nOPX; i++) {
        if (i < 64 && !((OPM >> i) & 1)) continue;
        const OpxL *L2 = &OPX[i];
        double dl[3] = {L2->p[0] - P[0], L2->p[1] - P[1], L2->p[2] - P[2]}, dd = dot3(dl, dl), R2 = 576 * L2->s;
        if (dd > R2 || dd < 1e-10) continue;
        /* (최적화) 0.6^24 ≈ 5e-6 아래는 버림 · log 한 번 */
        double s2 = dot3(r, dl) / sqrt(dd);
        if (s2 <= 0.6) continue;
        double ls = log(s2), kk = 1 - dd / R2,
               g = (exp(ex * ls) * ka + exp(24 * ls) * kb) * kk * kk / (1 + dd * 0.05) * 255;
        for (int q = 0; q < 3; q++) lg[q] += L2->c[q] * L2->s * g * 3;
    }
    for (int q = 0; q < 3; q++) {
        double env = gr[q] + (sky[q] - gr[q]) * t, refl = m->metalC[q] * (env + sp + lg[q]);
        out[q] = fmin(255, base[q] * (1 - m->metal) + refl * m->metal);
    }
}

/* opx.setMaterial · glTF 재질 (HDR 이 켜졌을 때) → 그리기 항목의 재질 값 · 그림 */
static int pbAny(const M3 *m, const Model3 *md) {
    if (!OPX_SHADER) return 0;
    if (m->pb) return 1;
    if (!OPX_HDR || m->metal > 0 || m->rtr) return 0;
    for (int p = 0; p < md->np; p++)
        if (md->p[p].pm) return 1;
    return 0;
}

static Img *pbPath(const char *p) { return p && proj_file(p) ? impTexImg(p) : NULL; }

/* 거칠기 · 금속 · 둘레 가림 그림을 한 장으로 (R 가림 · G 거칠기 · B 금속 — glTF 와 같은 자리 · 회색 그림은 어느
 * 자리든 같은 값) */
typedef struct {
    Img *r, *m, *a;
    SDL_Texture *t;
} OrmE;

static OrmE *ORM;
static int nORM;

static SDL_Texture *ormTex(Img *r, Img *m, Img *a) {
    for (int i = 0; i < nORM; i++)
        if (ORM[i].r == r && ORM[i].m == m && ORM[i].a == a) return ORM[i].t;
    Img *S[3] = {a, r, m};
    int w = 1, h = 1;
    for (int k = 0; k < 3; k++)
        if (S[k] && imgLoad(S[k]) && S[k]->px) {
            if (S[k]->w > w) w = S[k]->w;
            if (S[k]->h > h) h = S[k]->h;
        }
    unsigned char *px = jb_alloc((size_t)w * h * 4);
    for (int k = 0; k < 4; k++) {
        Img *I = k < 3 && S[k] && S[k]->px ? S[k] : NULL;
        for (int y = 0; y < h; y++) {
            const unsigned char *s = I ? I->px + (size_t)(y * I->h / h) * I->w * 4 : NULL;
            unsigned char *d = px + (size_t)y * w * 4 + k;
            for (int x = 0; x < w; x++) d[x * 4] = s ? s[(size_t)(x * I->w / w) * 4 + k] : 255;
        }
    }
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h);
    if (t) {
        SDL_UpdateTexture(t, NULL, px, w * 4);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    }
    free(px);
    ORM = jb_realloc(ORM, sizeof(OrmE) * (nORM + 1));
    ORM[nORM++] = (OrmE){r, m, a, t};
    return t;
}

static SDL_Texture *pbTex(Img *im) {
    SDL_Texture *t = im ? imgTex(im) : NULL;
    if (t) SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    return t;
}

static void pbVal(const M3 *m, const Part3 *pt, float *met, float *rou) { /* 재질 값: 명령 → 파일 → 기본 */
    const PbMat *q = pt->pm;
    int mm = m->pbt[2] || (m->pbM < 0 && q && q->mr), rm = m->pbt[1] || (m->pbR < 0 && q && q->mr);
    *met = m->pb && m->pbM >= 0 ? m->pbM : m->pbt[2] ? 1 : q ? q->m : mm ? 1 : 0;
    *rou = m->pb && m->pbR >= 0 ? m->pbR : m->pbt[1] ? 1 : q ? q->r : rm ? 1 : 0.6f;
}

static int envPick(const double *P);
static void envAt(int en, const double *P, const double *r0, const double *n, double ro, double *ev, double *ir);

static void pbItem(RItem *R, const M3 *m, const Part3 *pt, const double *P) {
    if (!m->pb && !pt->pm) return;
    const PbMat *q = pt->pm;
    float me, ro;
    pbVal(m, pt, &me, &ro);
    if (!R->smo && !pt->nrm && pt->fnrm) R->smo = 1;
    int set = m->pb && m->pbM >= 0; /* setMaterial 을 불렀으면 파일의 금속 · 거칠기 그림은 쓰지 않음 */
    Img *nr = m->pbt[0] ? m->pbt[0]
              : q       ? pbPath(q->nor)
                        : NULL,
        *fm = q && !set ? pbPath(q->mr) : NULL, *r = m->pbt[1] ? m->pbt[1] : fm, *me_ = m->pbt[2] ? m->pbt[2] : fm,
        *ao = m->pbt[3] ? m->pbt[3]
              : q       ? pbPath(q->ao)
                        : NULL,
        *em = m->pbt[4] ? m->pbt[4]
              : q       ? pbPath(q->emt)
                        : NULL;
    int fl = 0;
    if (pt->uv) {
        if (nr && (R->pt[0] = pbTex(nr))) fl |= 1;
        if ((r || me_ || ao) && (R->pt[1] = ormTex(r, me_, ao))) fl |= 2;
        if (em && (R->pt[2] = pbTex(em))) fl |= 4;
    }
    R->en = envPick(P);
    R->pb[0] = 1;
    R->pb[1] = me;
    R->pb[2] = ro;
    R->pb[3] = (float)fl;
    for (int k = 0; k < 3; k++) R->pe[k] = m->pbt[4] ? 1 : q ? q->em[k] : 0;
    R->pe[3] = q && !m->pbt[0] ? q->ns : 1;
    RT_PB = 1;
}

void rd_mat_changed(void) { RT_BGEN++; }

/* 그림의 평균값 (0 ~ 1) — 기본 그리기는 거칠기 · 금속 · 가림 · 발광 그림을 평균 하나로 대신함 */
static const float *imgMean(Img *im) {
    typedef struct {
        Img *im;
        float v[3];
    } Mn;

    static Mn *M;
    static int n;
    static const float one[3] = {1, 1, 1};
    if (!im) return one;
    for (int i = 0; i < n; i++)
        if (M[i].im == im) return M[i].v;
    double s[3] = {0, 0, 0};
    long c = 0;
    if (imgLoad(im) && im->px) {
        long N = (long)im->w * im->h, st = N / 4096 + 1;
        for (long i = 0; i < N; i += st, c++)
            for (int q = 0; q < 3; q++) s[q] += im->px[i * 4 + q] / 255.0;
    }
    M = jb_realloc(M, sizeof(Mn) * (n + 1));
    M[n].im = im;
    for (int q = 0; q < 3; q++) M[n].v[q] = c ? (float)(s[q] / c) : 1;
    return M[n++].v;
}

/* 셰이더 gx 와 같은 식 */
static void pbGx(const double *n, const double *v, const double *l, double nv, double a, const double *f0,
                 const double *dif, const double *rad, double *c) {
    double nl = dot3(n, l);
    if (nl <= 0) return;
    double h[3] = {v[0] + l[0], v[1] + l[1], v[2] + l[2]};
    norm3(h);
    double nh = fmax(dot3(n, h), 0), vh = fmax(dot3(v, h), 0), a2 = a * a, d = nh * nh * (a2 - 1) + 1, D = a2 / (d * d);
    double V = 0.5 / fmax(nl * sqrt(nv * nv * (1 - a2) + a2) + nv * sqrt(nl * nl * (1 - a2) + a2), 1e-4), k = 1 - vh,
           k5 = k * k * k * k * k, sp = fmin(D * V, 200);
    for (int q = 0; q < 3; q++) {
        double F = f0[q] + (1 - f0[q]) * k5;
        c[q] += (dif[q] * (1 - F) + sp * F) * rad[q] * nl;
    }
}

/* 셰이더 pbr() 을 점 하나에서 (기본 그리기 · 반투명처럼 GPU 에 올려 두지 않는 물체) · col = 물체 색 0 ~ 255 · out = 0
 * ~ 255 */
static void pbrCol(const M3 *m, const Part3 *pt, const double *P, const double *n0, const double *col, const double *gl,
                   double sky, double *out) {
    float me, ro;
    pbVal(m, pt, &me, &ro);
    double ao = 1, em[3];
    const PbMat *pq = pt->pm;
    int set = m->pb && m->pbM >= 0;
    {
        Img *fm = pq && !set ? pbPath(pq->mr) : NULL;
        me *= imgMean(m->pbt[2] ? m->pbt[2] : fm)[2];
        ro *= imgMean(m->pbt[1] ? m->pbt[1] : fm)[1];
        ao = imgMean(m->pbt[3] ? m->pbt[3] : pq ? pbPath(pq->ao) : NULL)[0];
        Img *ei = m->pbt[4] ? m->pbt[4] : pq ? pbPath(pq->emt) : NULL;
        const float *ev = imgMean(ei);
        for (int q = 0; q < 3; q++)
            em[q] = pow(fmax(gl[q], 0), 2.2) + (m->pbt[4] ? 1 : pq ? pq->em[q] : 0) * (ei ? pow(ev[q], 2.2) : 1);
    }
    double r_ = fmax(0.045, fmin(1, ro)), a = r_ * r_, al[3], f0[3], dif[3],
           v[3] = {C3E[0] - P[0], C3E[1] - P[1], C3E[2] - P[2]}, n[3] = {n0[0], n0[1], n0[2]};
    norm3(v);
    norm3(n);
    for (int q = 0; q < 3; q++) {
        al[q] = pow(fmax(0, col[q]) / 255, 2.2);
        f0[q] = 0.04 + (al[q] - 0.04) * me;
        dif[q] = al[q] * (1 - me);
    }
    double nv = fmax(dot3(n, v), 1e-3), A = pow(CAM3.amb, 2.2), K = pow(sky, 2.2), c[3] = {0, 0, 0},
           L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}, sr[3];
    for (int q = 0; q < 3; q++) sr[q] = (1 - A) * K;
    pbGx(n, v, L, nv, a, f0, dif, sr, c);
    for (int i = 0; i < nOLV; i++) {
        const OLx *o = &OLV[i];
        double d[3] = {o->p[0] - P[0], o->p[1] - P[1], o->p[2] - P[2]}, dd = dot3(d, d);
        if (dd > o->r2 || dd < 1e-10) continue;
        double dl = sqrt(dd), kk = 1 - dd / o->r2, f = 2.4 * o->s / (1 + dd / (16 * o->s)) * kk * kk;
        if (o->spot) {
            double ca = -(d[0] * o->d[0] + d[1] * o->d[1] + d[2] * o->d[2]) / dl, c0 = o->c0;
            if (ca <= c0) continue;
            double c1 = cos(acos(c0) * 0.7);
            if (ca < c1) {
                double t = (ca - c0) / (c1 - c0);
                f *= t * t * (3 - 2 * t);
            }
        }
        double rd[3];
        for (int q = 0; q < 3; q++) {
            d[q] /= dl;
            rd[q] = pow(o->c[q] * f, 2.2);
        }
        pbGx(n, v, d, nv, a, f0, dif, rd, c);
    }
    float R[12];
    rtReflU(R);
    double ry = 2 * dot3(v, n) * n[1] - v[1], w = 0.12 + 0.88 * r_, t = fmax(0, fmin(1, (ry + 0.05 + w) / (2 * w)));
    t = t * t * (3 - 2 * t);
    double qx = 1 - r_, qy = 0.0425 - 0.0275 * r_, qz = 1.04 - 0.572 * r_, qw = 0.022 * r_ - 0.04,
           a4 = fmin(qx * qx, exp2(-9.28 * nv)) * qx + qy, ax = -1.04 * a4 + qz, ay = 1.04 * a4 + qw;
    int en = envPick(P);
    double eV[3], iR[3];
    if (en >= 0) {
        double k2 = 2 * dot3(v, n), rr[3];
        for (int q = 0; q < 3; q++) rr[q] = k2 * n[q] - v[q];
        envAt(en, P, rr, n, r_, eV, iR);
    }
    for (int q = 0; q < 3; q++) {
        double ev = en >= 0 ? eV[q] : pow(R[9 + q], 2.2) * (1 - t) + pow(R[6 + q], 2.2) * t;
        c[q] += (ev * (f0[q] * ax + ay) + dif[q] * A * (en >= 0 ? iR[q] : 0.75 + 0.45 * (n[1] * 0.5 + 0.5))) * ao * K +
                em[q];
        out[q] = 255 * pow(fmax(0, c[q]), 1 / 2.2);
    }
}

static int rtModel(Obj *o, const Model3 *md, M3 *m, const double *s, const double *P_, int nLO, int skyOn) {
    static int noM = -1;
    if (noM < 0) noM = getenv("JDH_NORTM") != NULL;
    static int noC = -1;
    if (noC < 0) noC = getenv("JDH_NOCAVERT") != NULL;
    /* 광원 오브젝트가 있어도 붙박이 (빛은 셰이더가 화소마다) · JDH_NOLOGPU=1 = 예전 (전부 CPU) */
    static int noLG = -1;
    if (noLG < 0) noLG = getenv("JDH_NOLOGPU") != NULL;
    /* 동굴 조각도 GPU 에 올려 둠 (예전: 매 프레임 CPU 로 · 빛 · 하늘빛이 있으면 위 조건으로 원래 길) · JDH_NOCAVERT=1
     * = 예전 */
    static int noMtl = -1;
    if (noMtl < 0)
        noMtl =
            getenv("JDH_NOGPUMTL") != NULL; /* 거울 그림의 금속 = 붙박이 + 셰이더 반사 · JDH_NOGPUMTL=1 = 예전 (CPU) */
    static int rtwhy = -1;
    if (rtwhy < 0) rtwhy = getenv("JDH_T_RTWHY") != NULL;
    if (rtwhy) {
        static long W[12];
        static int fr;
        static double t0;
        int why = noM                                                ? 0
                  : !rtOK()                                          ? 1
                  : (nLO && noLG)                                    ? 2
                  : OLVX                                             ? 3
                  : (m->rtr && OPX_SHADER)                           ? 4
                  : (m->metal > 0 && (!MIRP || noMtl) && OPX_SHADER) ? 5
                  : m->blend                                         ? 6
                  : m->fluo > 0                                      ? 7
                  : md->nv < 3                                       ? 8
                  : (skyOn && md->sky)                               ? 9
                                                                     : 11;
        W[why] += md->nv;
        if (perf_now() - t0 > 2000) {
            t0 = perf_now();
            fprintf(
                stderr,
                "[rtwhy] noM %ld rtOK %ld LO %ld OLVX %ld rtr %ld metal %ld blend %ld fluo %ld nv %ld sky %ld ok/other %ld (verts/2s)\n",
                W[0], W[1], W[2], W[3], W[4], W[5], W[6], W[7], W[8], W[9], W[11]);
            memset(W, 0, sizeof W);
        }
        (void)fr;
    }
    int pbo = pbAny(m, md); /* 현실적인 재질 = 빛을 셰이더가 화소마다 → optix 빛이 있어도 붙박이 */
    if (noM || !rtOK() || (nLO && noLG) || (OLVX && !pbo) ||
        ((m->rtr || (m->metal > 0 && (!MIRP || noMtl))) && OPX_SHADER) || M3BM(m) ||
        (m->fluo > 0 && ENVON("JDH_NOFLUORT")) || (md->cave && noC) || md->relive || OJE_RMODE || md->nv < 3)
        return 0;
    if (skyOn && md->sky) return 0;
    if (!s[0] || !s[1] || !s[2]) return 0;
    for (int k = 0; k < nWAT; k++)
        if (WMD[k] == md) return 0;
    for (int pi = 0; pi < md->np; pi++) {
        Obj *fo = m->vf ? (pi < m->nvf ? m->vf[pi] : NULL) : pi < m->nf ? faceObj(m, pi) : NULL;
        if (fo && (fo->off || fo->alpha == 0)) continue;
        int al = fo && fo->alpha >= 0 ? fo->alpha : 255;
        if (o->alpha >= 0) al = al * o->alpha / 255;
        if (al < 255) return 0;
    }
    /* 뼈 자세: GPU 에는 묶을 때의 모양 · 셰이더가 팔레트로 옮김 */
    SkAnim *A = SKA(m);
    double arad = 0;
    if (A && md == &A->cm) {
        arad = md->rad;
        md = A->md->sk->bind;
    } else A = NULL;
    MCe *e = mcGet(md);
    if (!e || (e->thin && !pbo && !A)) return 0;
    Skel *SK = A ? A->md->sk : NULL;
    if (SK && !SK->gpu) skGpu(SK, e);
    int pal = SK ? palPush((const float(*)[12])A->pal, SK->np) : 0;
    double skyO = !skyOn ? 1 : nCAVES ? cave_sky_at(P_[0], P_[1], P_[2]) : 1;
    if (skyO < 0.04) skyO = 0.04;
    /* 모든 부분이 같은 색 · 그림 없음 · 같은 재질이면 (단색 상자 등) 한 덩어리로 */
    int one = 0;
    {
        static int no1 = -1;
        if (no1 < 0) no1 = getenv("JDH_NOONEBUF") != NULL;
        if (!no1 && e->an > 0 && !md->cave) {
            one = 1;
            const char *h0 = NULL;
            const Obj *c0 = NULL;
            const Part3 *p0 = &md->p[0];
            for (int pi = 0; pi < md->np && one; pi++) {
                const Part3 *pt = &md->p[pi];
                Obj *fo = m->vf ? (pi < m->nvf ? m->vf[pi] : NULL) : pi < m->nf ? faceObj(m, pi) : NULL;
                if (fo && (fo->off || fo->alpha == 0 || (fo->m3 && fo->m3->glow > 0))) {
                    one = 0;
                    break;
                }
                double uvm[8];
                if (!md->own && pt->uv && faceTex(fo, uvm)) {
                    one = 0;
                    break;
                }
                if (pt->pm != p0->pm || !pt->nrm != !p0->nrm || !pt->fnrm != !p0->fnrm) {
                    one = 0;
                    break;
                }
                const Obj *cq = fo && !md->own ? fo : o;
                if (!c0) c0 = cq;
                else if (!caSame(c0, cq)) {
                    one = 0;
                    break;
                }
                const char *hx = fo && !md->own ? fo->color : pt->color[0] ? pt->color : o->color;
                if (!h0) h0 = hx;
                else if (strcmp(h0, hx)) one = 0;
            }
            if (one && pbo && (m->pbt[0] || m->pbt[1] || m->pbt[2] || m->pbt[3] || m->pbt[4])) one = 0;
        }
    }
    double Mm[9];
    rtXf(m, Mm);
    if (pvWant()) pvNote(m, md, Mm, s, P_, A ? 1.6 : 1);
    int mir = (s[0] < 0) ^ (s[1] < 0) ^ (s[2] < 0);
    double wr = A ? arad : md->rad;
    if (wr <= 0) {
        wr = 1e-9;
        for (int k = 0; k < md->nv; k++) wr = fmax(wr, sqrt(dot3(md->v[k], md->v[k])));
        if (!A) ((Model3 *)md)->rad = wr;
    }
    wr *= fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2])));
    for (int pi = 0; pi < (one ? 1 : md->np); pi++) {
        if (!one && (!e->n[pi] || !e->buf[pi])) continue;
        const Part3 *pt = &md->p[pi];
        Obj *fo = m->vf ? (pi < m->nvf ? m->vf[pi] : NULL) : pi < m->nf ? faceObj(m, pi) : NULL;
        if (fo && (fo->off || fo->alpha == 0)) continue;
        Obj *co = fo && !md->own ? fo : o;
        const char *hex = adjHex(co, co == fo ? fo->color : pt->color[0] ? pt->color : o->color);
        int r, g, b;
        hexRGB(hex, &r, &g, &b);
        if (fo && fo->m3 && fo->m3->vsrc) r = g = b = 255;
        double fl_ = fluoOf(m, fo);
        double uvm[8];
        SDL_Texture *tex = md->own ? NULL : faceTex(fo, uvm);
        if (tex && !pt->uv) tex = NULL;
        if (tex && fo->caOn) r = g = b = 255;
        double gk = fo && fo->m3 && fo->m3->glow > 0 ? fo->m3->glow : m->glow;
        const double *gc = fo && fo->m3 && fo->m3->glow > 0 ? fo->m3->glowC : m->glowC;
        if (nRIT >= capRIT) {
            capRIT = capRIT ? capRIT * 2 : 256;
            RIT = jb_realloc(RIT, sizeof(RItem) * capRIT);
        }
        RItem *R = &RIT[nRIT++];
        memset(R, 0, sizeof *R);
        R->buf = one ? e->ab : e->buf[pi];
        R->n = one ? e->an : e->n[pi];
        R->t = tex;
        if (SK) {
            R->sb = one ? SK->sab : SK->sb[pi];
            R->pal = pal;
        }
        R->br = (float)wr;
        R->md = 1;
        R->mir = mir;
        R->smo = m->smo > 0 && pt->nrm ? (md->leafy ? 2 : 1) : 0;
        if (pbo) {
            pbItem(R, m, pt, P_);
            R->mk = pbKey(R);
        }
        R->cut = tex && fo && fo->tex.path && !strncmp(fo->tex.path, "terra/", 6);
        R->df = T3_DF / 16.0f;
        R->col[0] = r / 255.0f;
        R->col[1] = g / 255.0f;
        R->col[2] = b / 255.0f;
        R->col[3] = 1;
        {
            static int dbg = -1;
            if (dbg < 0) dbg = getenv("JDH_RTDBG") != NULL;
            if (dbg) {
                R->col[0] = md->own ? 0 : 1;
                R->col[1] = md->lod ? 0 : 1;
                R->col[2] = md->own;
                R->t = NULL;
            }
        }
        for (int q = 0; q < 3; q++) {
            R->gl[q] = (float)(gk * gc[q]);
            R->S[q] = (float)s[q];
            R->P[q] = WOF(P_[q], q);
        }
        if (fl_ > 0) {
            float f = (float)fmin(1, fl_);
            for (int q = 0; q < 3; q++) {
                R->gl[q] += R->col[q] * f;
                R->col[q] *= 1 - f;
            }
            /* (최적화) 형광 = 색 × (빛 (1−f) + f) = (색 (1−f)) × 빛 + 색 f → 몸 색 · 발광 자리로 나눠 GPU 그대로 (예전:
         * 형광 물체는 매 프레임 CPU) · JDH_NOFLUORT=1 = 예전 */
        }
        for (int q = 0; q < 9; q++) R->M[q] = (float)Mm[q];
        R->sky = (float)skyO;
        if (m->metal > 0) {
            for (int q = 0; q < 3; q++) R->mt[q] = (float)m->metalC[q];
            R->mt[3] = (float)m->metal;
            RT_MTL = 1;
        }
        if (tex) {
            double w = uvm[6] > 0 ? uvm[6] : 1, h = uvm[7] > 0 ? uvm[7] : 1;
            if (uvm[4]) {
                R->uv[0] = (float)((uvm[0] + uvm[2]) / w);
                R->uv[1] = (float)(-uvm[2] / w);
            } else {
                R->uv[0] = (float)(uvm[0] / w);
                R->uv[1] = (float)(uvm[2] / w);
            }
            if (uvm[5]) {
                R->uv[2] = (float)((uvm[1] + uvm[3]) / h);
                R->uv[3] = (float)(-uvm[3] / h);
            } else {
                R->uv[2] = (float)(uvm[1] / h);
                R->uv[3] = (float)(uvm[3] / h);
            }
        } else {
            R->uv[1] = R->uv[3] = 1;
        }
    }
    /* lod 모양은 아직 안 잼 → 먼 면 (far) 이 나무 위쪽을 자르던 것 */
    double mrad = arad;
    if (!A && md->rad <= 0) {
        double r = 1e-9;
        for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k])));
        ((Model3 *)md)->rad = r;
    }
    if (!A) mrad = md->rad;
    double d[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]},
           zf = dot3(d, C3F) + mrad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2])));
    if (zf > RZMAX) RZMAX = zf;
    /* 가까운 면 (구 표면까지 거리) */
    {
        double dn = sqrt(dot3(d, d)) - mrad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2])));
        if (dn < RZMIN) RZMIN = dn;
    }
    if (nRHO >= capRHO) {
        capRHO = capRHO ? capRHO * 2 : 256;
        RHO = jb_realloc(RHO, sizeof(RHOe) * capRHO);
    }
    RHO[nRHO].o = o;
    RHO[nRHO].md = md;
    nRHO++;
    RT_NM++;
    return 1;
}
