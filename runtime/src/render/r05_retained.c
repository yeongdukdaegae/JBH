/* render/r05_retained.c — GPU 에 올려 둔 모델 (mcGet · rtModel) · 붙박이 격자 (sgFrame)
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* 배열 자리 · 개수만 보는 값싼 지문 (다시 만든 모델 · 늘어난 배열은 바로 알아챔) */
static unsigned long long mcFp(const Model3 *md) {
    unsigned long long k = 1469598103934665603ULL; uintptr_t a[3] = {(uintptr_t)md->v, (uintptr_t)md->nv, (uintptr_t)md->np}; k = mcMix(k, a, sizeof a);
    for (int p = 0; p < md->np; p++) { const Part3 *pt = &md->p[p]; uintptr_t b[4] = {(uintptr_t)pt->t, (uintptr_t)pt->ntri, (uintptr_t)pt->uv, (uintptr_t)pt->nrm}; k = mcMix(k, b, sizeof b); }
    return k; }
static Uint8 nb8(double x) { int v = (int)floor((x * 0.5 + 0.5) * 255 + 0.5); return (Uint8)(v < 0 ? 0 : v > 255 ? 255 : v); }
static MCe *mcGet(const Model3 *md) {
    size_t h = ((uintptr_t)md >> 4) * 2654435761u; MCe *e = NULL;
    for (int q = 0; q < MCN; q++) { MCe *c = &MC[(h + q) & (MCN - 1)]; if (c->md == md || !c->md) { e = c; break; } }
    if (!e) return NULL;
    if (!e->md) { e->md = md; e->fr = -1; e->key = 0; e->fp = 0; e->stab = 0; e->cv = -1; }
    if (e->fr == TER_FRAME) return e;
    e->fr = TER_FRAME;
    /* 내용 지문은 처음 120 프레임 동안 매 프레임 · 그 뒤로 안 바뀐 모델은 8 프레임마다 (모델마다 엇갈려) — 숲 · 동굴 조각을 매 프레임 통째로 읽던 CPU 를 줄임 (자리 · 개수 지문은 매 프레임) */
    { unsigned long long fp = mcFp(md); if (fp == e->fp && e->key && e->np == md->np && e->stab >= 120 && ((TER_FRAME + (long)(h >> 3)) & 7)) return e;
      if (md->cave && fp == e->fp && e->key && e->np == md->np && e->cv == CAVE_VER) return e;   /* 동굴 조각은 동굴을 팔 때 (CAVE_VER) 만 바뀜 — 내용 지문을 다시 읽지 않음 */
      e->fp = fp; e->cv = md->cave ? CAVE_VER : -1; }
    unsigned k = mcHash(md); if (k == e->key && e->np == md->np) { if (e->stab < 1000000) e->stab++; return e; } e->stab = 0;
    if (e->np != md->np) { for (int p = 0; p < e->np; p++) rtDel(e->buf[p]); free(e->buf); free(e->n); e->np = md->np; e->buf = jb_calloc(sizeof(unsigned) * (md->np ? md->np : 1)); e->n = jb_calloc(sizeof(int) * (md->np ? md->np : 1)); }
    e->key = k;
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}; for (int v = 0; v < md->nv; v++) for (int a = 0; a < 3; a++) { lo[a] = fmin(lo[a], md->v[v][a]); hi[a] = fmax(hi[a], md->v[v][a]); }
    double ex[3]; for (int a = 0; a < 3; a++) ex[a] = md->nv ? hi[a] - lo[a] : 0;
    double mn = fmin(ex[0], fmin(ex[1], ex[2])), mx = fmax(ex[0], fmax(ex[1], ex[2])); e->thin = !(mn > 0.05 * mx && mn > 1e-6);   /* 얇은 것 (판) 은 바닥 판이 될 수 있어 원래 길 */
    static RV *B, *AL; static int cap, acap; int an = 0, tot = 0; for (int p = 0; p < md->np; p++) tot += md->p[p].ntri * 3; int wantA = md->np > 1 && md->np <= 16 && tot <= 6000; if (wantA && acap < tot) { acap = tot + 256; AL = jb_realloc(AL, sizeof(RV) * acap); }
    for (int p = 0; p < md->np; p++) { const Part3 *pt = &md->p[p]; int n = pt->ntri * 3; if (n > cap) { cap = n + 1024; B = jb_realloc(B, sizeof(RV) * cap); }
        for (int ti = 0; ti < pt->ntri; ti++) { const int *ix = pt->t[ti]; const double *a = md->v[ix[0]], *b = md->v[ix[1]], *c = md->v[ix[2]];
            double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, nn[3]; cross3(e1, e2, nn); double L = sqrt(dot3(nn, nn)); if (L > 1e-300) for (int q = 0; q < 3; q++) nn[q] /= L;
            const float *uv = pt->uv ? pt->uv[ti] : NULL; double ku = 0, kv = 0; if (uv) { ku = floor(fmin(uv[0], fmin(uv[2], uv[4])) + 1e-6); kv = floor(fmin(uv[1], fmin(uv[3], uv[5])) + 1e-6); }
            for (int q = 0; q < 3; q++) { RV *o = &B[ti * 3 + q]; const double *v = md->v[ix[q]]; o->x = (float)v[0]; o->y = (float)v[1]; o->z = (float)v[2];
                o->l[0] = nb8(nn[0]); o->l[1] = nb8(nn[1]); o->l[2] = nb8(nn[2]); o->l[3] = 255;
                o->u = uv ? (float)fmax(0, fmin(1, uv[q * 2] - ku)) : 0; o->v = uv ? (float)fmax(0, fmin(1, uv[q * 2 + 1] - kv)) : 0;
                const float *NQ = pt->nrm ? pt->nrm[ti] : pt->fnrm ? pt->fnrm[ti] : NULL; if (NQ && !pt->nrm && fabsf(NQ[q * 3]) + fabsf(NQ[q * 3 + 1]) + fabsf(NQ[q * 3 + 2]) < 1e-9f) NQ = NULL;
                if (NQ) { const float *N = NQ + q * 3; double l2 = sqrt((double)N[0] * N[0] + (double)N[1] * N[1] + (double)N[2] * N[2]); if (l2 < 1e-12) l2 = 1; o->g[0] = nb8(N[0] / l2); o->g[1] = nb8(N[1] / l2); o->g[2] = nb8(N[2] / l2); }
                else { o->g[0] = o->l[0]; o->g[1] = o->l[1]; o->g[2] = o->l[2]; } o->g[3] = 255; } }
        if (n) e->buf[p] = rtUp(e->buf[p], B, n); e->n[p] = n; if (wantA && n) { memcpy(AL + an, B, sizeof(RV) * n); an += n; } }
    if (an) e->ab = rtUp(e->ab, AL, an); e->an = an;
    return e;
}
/* 뼈 번호 · 무게를 삼각형 모서리 차례로 GPU 에 (한 번만 · RV 한 칸에 번호 4 · 무게 4) */
static void skGpu(Skel *S, const MCe *e) {
    const Model3 *B = S->bind; int tot = 0, at = 0; S->sb = jb_calloc(sizeof(unsigned) * (B->np ? B->np : 1)); for (int p = 0; p < B->np; p++) tot += B->p[p].ntri * 3; RV *v = jb_calloc(sizeof(RV) * (tot ? tot : 1));
    for (int p = 0; p < B->np; p++) { int a0 = at; for (int t = 0; t < B->p[p].ntri; t++) for (int q = 0; q < 3; q++) memcpy(&v[at++], &S->sv[B->p[p].t[t][q]], sizeof(SkVtx)); if (at > a0) S->sb[p] = rtUp(0, v + a0, at - a0); }
    if (e->an > 0) S->sab = rtUp(0, v, tot); free(v); S->gpu = 1;
}
static void rtXf(const M3 *m, double *Mm) {   /* 크기 → Z → X → Y 회전 (render3dIn 과 같은 차례) 의 회전 행렬 (열 = 축의 상) */
    double cx = cos(m->rot[0] * D2R), sx = sin(m->rot[0] * D2R), cy = cos(m->rot[1] * D2R), sy = sin(m->rot[1] * D2R), cz = cos(m->rot[2] * D2R), sz = sin(m->rot[2] * D2R);
    for (int k = 0; k < 3; k++) { double x = k == 0, y = k == 1, z = k == 2, t;
        t = x * cz - y * sz; y = x * sz + y * cz; x = t; t = y * cx - z * sx; z = y * sx + z * cx; y = t; t = x * cy + z * sy; z = -x * sy + z * cy; x = t;
        Mm[k * 3] = x; Mm[k * 3 + 1] = y; Mm[k * 3 + 2] = z; }
}
/* 모델 면 오브젝트 찾기 — 이름표 (해시) 대신 오브젝트 목록이 그대로인 동안 주소를 기억해 둠 (그리는 모델마다 면 수만큼 매 프레임 찾던 것) */
static Obj *faceObj(M3 *m, int pi) {
    unsigned g = gfx_obj_gen();
    if (!m->fco || m->fcg != g) { m->fco = jb_realloc(m->fco, sizeof(Obj *) * (m->nf ? m->nf : 1)); for (int k = 0; k < m->nf; k++) m->fco[k] = gfx_obj(m->fids[k]); m->fcg = g; }
    return m->fco[pi];
}
/* opx.setObjMetal: 금속 = 주변을 비춤 (반사 방향이 위면 하늘 · 아래면 어두운 땅) × 금속 색 + 해 반짝임 — base (0 ~ 255 빛 받은 색) 와 반사율로 섞음 */
/* 사실적 투명 반사 uniform: 카메라 공간 위 · 해 방향 · 하늘 · 땅 색 (0 ~ 1) — 기본 그리기 · GL · WebGL 같은 값 */
static void rtReflU(float *o) {
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}; norm3(L); o[0] = (float)C3R[1]; o[1] = (float)C3U[1]; o[2] = (float)C3F[1];
    o[3] = (float)dot3(L, C3R); o[4] = (float)dot3(L, C3U); o[5] = (float)dot3(L, C3F);
    int br, bgg, bb; hexRGB(bgNow, &br, &bgg, &bb); float B3[3] = {(float)br, (float)bgg, (float)bb};
    for (int c = 0; c < 3; c++) { o[6 + c] = fminf(1, (B3[c] * 0.4f + 175) / 255); o[9 + c] = (B3[c] * 0.5f + 62) / 255; }   /* 어두운 배경에서도 밝은 하늘빛을 비춤 */
}
/* 사실적 투명 겉면에 비치는 optix 빛: 가까운 8 개 · [수, (카메라 공간 자리 3 · 색 × 세기 3 · 닿는 거리² · 0) × 8] */
static int rtLightsU(float *o) {
    int n = 0;
    for (int i = 0; i < nOPX && n < 8; i++) { const OpxL *L = &OPX[i]; double d[3] = {L->p[0] - C3E[0], L->p[1] - C3E[1], L->p[2] - C3E[2]}; float *q = o + 1 + n * 8;
        q[0] = (float)dot3(d, C3R); q[1] = (float)dot3(d, C3U); q[2] = (float)dot3(d, C3F); for (int c = 0; c < 3; c++) q[3 + c] = (float)(L->c[c] * L->s); double r = 24 * sqrt(L->s); q[6] = (float)(r * r); q[7] = 0; n++; }
    o[0] = (float)n; return n;
}
static void metalCol(const M3 *m, const double *P, const double *n, const double *base, double *out) {
    double v[3] = {P[0] - C3E[0], P[1] - C3E[1], P[2] - C3E[2]}; norm3(v); double d = dot3(v, n), r[3] = {v[0] - 2 * d * n[0], v[1] - 2 * d * n[1], v[2] - 2 * d * n[2]};
    static char bgK[16]; static int br, bgg, bb; if (strncmp(bgK, bgNow, 15)) { hexRGB(bgNow, &br, &bgg, &bb); snprintf(bgK, sizeof bgK, "%s", bgNow); }   /* (최적화) 배경색 글자를 꼭짓점마다 풀지 않음 */
    double sky[3] = {br * 0.4 + 175, bgg * 0.4 + 175, bb * 0.4 + 175}, gr[3] = {br * 0.5 + 62, bgg * 0.5 + 62, bb * 0.5 + 62};   /* 사실적 투명 반사와 같은 밝은 하늘빛 */
    double t = fmax(0, fmin(1, (r[1] + 0.6) / 1.0)); t = t * t * (3 - 2 * t);
    double L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}; norm3(L); double rl = fmax(0, dot3(r, L)), r2 = rl * rl, r4 = r2 * r2, r8 = r4 * r4, sp = (rl > 0.85 ? exp(60 * log(rl)) * 320 : 0) + r8 * 40;   /* (최적화) pow 대신 곱셈 · 0.85^60 ≈ 6e-5 아래는 버림 */
    double lg[3] = {0, 0, 0};   /* optix 빛이 금속에 비친 반짝임 */
    /* 반사율 0.9 ~ 1 = 거울처럼 닦은 금속: 넓은 번짐을 줄이고 빛이 작고 또렷한 상으로 (1 이면 번짐 거의 없음) */
    double q = fmax(0, fmin(1, (m->metal - 0.9) / 0.1)), ex = 300 + 2700 * q, ka = 2.5 * (1 + 5 * q), kb = 0.4 * (1 - 0.9 * q);
    for (int i = 0; i < nOPX; i++) { if (i < 64 && !((OPM >> i) & 1)) continue; const OpxL *L2 = &OPX[i]; double dl[3] = {L2->p[0] - P[0], L2->p[1] - P[1], L2->p[2] - P[2]}, dd = dot3(dl, dl), R2 = 576 * L2->s; if (dd > R2 || dd < 1e-10) continue;
        double s2 = dot3(r, dl) / sqrt(dd); if (s2 <= 0.6) continue; double ls = log(s2), kk = 1 - dd / R2, g = (exp(ex * ls) * ka + exp(24 * ls) * kb) * kk * kk / (1 + dd * 0.05) * 255;   /* (최적화) 0.6^24 ≈ 5e-6 아래는 버림 · log 한 번 */
        for (int q = 0; q < 3; q++) lg[q] += L2->c[q] * L2->s * g * 3; }
    for (int q = 0; q < 3; q++) { double env = gr[q] + (sky[q] - gr[q]) * t, refl = m->metalC[q] * (env + sp + lg[q]); out[q] = fmin(255, base[q] * (1 - m->metal) + refl * m->metal); }
}
/* opx.setMaterial · glTF 재질 (HDR 이 켜졌을 때) → 그리기 항목의 재질 값 · 그림 */
static int pbAny(const M3 *m, const Model3 *md) {
    if (!OPX_SHADER) return 0; if (m->pb) return 1; if (!OPX_HDR || m->metal > 0 || m->rtr) return 0;
    for (int p = 0; p < md->np; p++) if (md->p[p].pm) return 1; return 0;
}
static Img *pbPath(const char *p) { return p && proj_file(p) ? impTexImg(p) : NULL; }
/* 거칠기 · 금속 · 둘레 가림 그림을 한 장으로 (R 가림 · G 거칠기 · B 금속 — glTF 와 같은 자리 · 회색 그림은 어느 자리든 같은 값) */
typedef struct { Img *r, *m, *a; SDL_Texture *t; } OrmE; static OrmE *ORM; static int nORM;
static SDL_Texture *ormTex(Img *r, Img *m, Img *a) {
    for (int i = 0; i < nORM; i++) if (ORM[i].r == r && ORM[i].m == m && ORM[i].a == a) return ORM[i].t;
    Img *S[3] = {a, r, m}; int w = 1, h = 1; for (int k = 0; k < 3; k++) if (S[k] && imgLoad(S[k]) && S[k]->px) { if (S[k]->w > w) w = S[k]->w; if (S[k]->h > h) h = S[k]->h; }
    unsigned char *px = jb_alloc((size_t)w * h * 4);
    for (int k = 0; k < 4; k++) { Img *I = k < 3 && S[k] && S[k]->px ? S[k] : NULL;
        for (int y = 0; y < h; y++) { const unsigned char *s = I ? I->px + (size_t)(y * I->h / h) * I->w * 4 : NULL; unsigned char *d = px + (size_t)y * w * 4 + k; for (int x = 0; x < w; x++) d[x * 4] = s ? s[(size_t)(x * I->w / w) * 4 + k] : 255; } }
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, w, h); if (t) { SDL_UpdateTexture(t, NULL, px, w * 4); SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); } free(px);
    ORM = jb_realloc(ORM, sizeof(OrmE) * (nORM + 1)); ORM[nORM++] = (OrmE){r, m, a, t}; return t;
}
static SDL_Texture *pbTex(Img *im) { SDL_Texture *t = im ? imgTex(im) : NULL; if (t) SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear); return t; }
static void pbVal(const M3 *m, const Part3 *pt, float *met, float *rou) {   /* 재질 값: 명령 → 파일 → 기본 */
    const PbMat *q = pt->pm; int mm = m->pbt[2] || (m->pbM < 0 && q && q->mr), rm = m->pbt[1] || (m->pbR < 0 && q && q->mr);
    *met = m->pb && m->pbM >= 0 ? m->pbM : m->pbt[2] ? 1 : q ? q->m : mm ? 1 : 0; *rou = m->pb && m->pbR >= 0 ? m->pbR : m->pbt[1] ? 1 : q ? q->r : rm ? 1 : 0.6f;
}
static int envPick(const double *P); static void envAt(int en, const double *P, const double *r0, const double *n, double ro, double *ev, double *ir);
static void pbItem(RItem *R, const M3 *m, const Part3 *pt, const double *P) {
    if (!m->pb && !pt->pm) return; const PbMat *q = pt->pm; float me, ro; pbVal(m, pt, &me, &ro); if (!R->smo && !pt->nrm && pt->fnrm) R->smo = 1;
    int set = m->pb && m->pbM >= 0;   /* setMaterial 을 불렀으면 파일의 금속 · 거칠기 그림은 쓰지 않음 */
    Img *nr = m->pbt[0] ? m->pbt[0] : q ? pbPath(q->nor) : NULL, *fm = q && !set ? pbPath(q->mr) : NULL, *r = m->pbt[1] ? m->pbt[1] : fm, *me_ = m->pbt[2] ? m->pbt[2] : fm, *ao = m->pbt[3] ? m->pbt[3] : q ? pbPath(q->ao) : NULL, *em = m->pbt[4] ? m->pbt[4] : q ? pbPath(q->emt) : NULL;
    int fl = 0; if (pt->uv) { if (nr && (R->pt[0] = pbTex(nr))) fl |= 1; if ((r || me_ || ao) && (R->pt[1] = ormTex(r, me_, ao))) fl |= 2; if (em && (R->pt[2] = pbTex(em))) fl |= 4; }
    R->en = envPick(P); R->pb[0] = 1; R->pb[1] = me; R->pb[2] = ro; R->pb[3] = (float)fl; for (int k = 0; k < 3; k++) R->pe[k] = m->pbt[4] ? 1 : q ? q->em[k] : 0; R->pe[3] = q && !m->pbt[0] ? q->ns : 1; RT_PB = 1;
}
void rd_mat_changed(void) { RT_BGEN++; }
/* 그림의 평균값 (0 ~ 1) — 기본 그리기는 거칠기 · 금속 · 가림 · 발광 그림을 평균 하나로 대신함 */
static const float *imgMean(Img *im) {
    typedef struct { Img *im; float v[3]; } Mn; static Mn *M; static int n; static const float one[3] = {1, 1, 1};
    if (!im) return one; for (int i = 0; i < n; i++) if (M[i].im == im) return M[i].v;
    double s[3] = {0, 0, 0}; long c = 0; if (imgLoad(im) && im->px) { long N = (long)im->w * im->h, st = N / 4096 + 1; for (long i = 0; i < N; i += st, c++) for (int q = 0; q < 3; q++) s[q] += im->px[i * 4 + q] / 255.0; }
    M = jb_realloc(M, sizeof(Mn) * (n + 1)); M[n].im = im; for (int q = 0; q < 3; q++) M[n].v[q] = c ? (float)(s[q] / c) : 1; return M[n++].v;
}
static void pbGx(const double *n, const double *v, const double *l, double nv, double a, const double *f0, const double *dif, const double *rad, double *c) {   /* 셰이더 gx 와 같은 식 */
    double nl = dot3(n, l); if (nl <= 0) return; double h[3] = {v[0] + l[0], v[1] + l[1], v[2] + l[2]}; norm3(h); double nh = fmax(dot3(n, h), 0), vh = fmax(dot3(v, h), 0), a2 = a * a, d = nh * nh * (a2 - 1) + 1, D = a2 / (d * d);
    double V = 0.5 / fmax(nl * sqrt(nv * nv * (1 - a2) + a2) + nv * sqrt(nl * nl * (1 - a2) + a2), 1e-4), k = 1 - vh, k5 = k * k * k * k * k, sp = fmin(D * V, 200);
    for (int q = 0; q < 3; q++) { double F = f0[q] + (1 - f0[q]) * k5; c[q] += (dif[q] * (1 - F) + sp * F) * rad[q] * nl; }
}
/* 셰이더 pbr() 을 점 하나에서 (기본 그리기 · 반투명처럼 GPU 에 올려 두지 않는 물체) · col = 물체 색 0 ~ 255 · out = 0 ~ 255 */
static void pbrCol(const M3 *m, const Part3 *pt, const double *P, const double *n0, const double *col, const double *gl, double sky, double *out) {
    float me, ro; pbVal(m, pt, &me, &ro); double ao = 1, em[3]; const PbMat *pq = pt->pm; int set = m->pb && m->pbM >= 0;
    { Img *fm = pq && !set ? pbPath(pq->mr) : NULL; me *= imgMean(m->pbt[2] ? m->pbt[2] : fm)[2]; ro *= imgMean(m->pbt[1] ? m->pbt[1] : fm)[1]; ao = imgMean(m->pbt[3] ? m->pbt[3] : pq ? pbPath(pq->ao) : NULL)[0];
      Img *ei = m->pbt[4] ? m->pbt[4] : pq ? pbPath(pq->emt) : NULL; const float *ev = imgMean(ei); for (int q = 0; q < 3; q++) em[q] = pow(fmax(gl[q], 0), 2.2) + (m->pbt[4] ? 1 : pq ? pq->em[q] : 0) * (ei ? pow(ev[q], 2.2) : 1); }
    double r_ = fmax(0.045, fmin(1, ro)), a = r_ * r_, al[3], f0[3], dif[3], v[3] = {C3E[0] - P[0], C3E[1] - P[1], C3E[2] - P[2]}, n[3] = {n0[0], n0[1], n0[2]}; norm3(v); norm3(n);
    for (int q = 0; q < 3; q++) { al[q] = pow(fmax(0, col[q]) / 255, 2.2); f0[q] = 0.04 + (al[q] - 0.04) * me; dif[q] = al[q] * (1 - me); }
    double nv = fmax(dot3(n, v), 1e-3), A = pow(CAM3.amb, 2.2), K = pow(sky, 2.2), c[3] = {0, 0, 0}, L[3] = {CAM3.light[0], CAM3.light[1], CAM3.light[2]}, sr[3]; for (int q = 0; q < 3; q++) sr[q] = (1 - A) * K;
    pbGx(n, v, L, nv, a, f0, dif, sr, c);
    for (int i = 0; i < nOLV; i++) { const OLx *o = &OLV[i]; double d[3] = {o->p[0] - P[0], o->p[1] - P[1], o->p[2] - P[2]}, dd = dot3(d, d); if (dd > o->r2 || dd < 1e-10) continue; double dl = sqrt(dd), kk = 1 - dd / o->r2, f = 2.4 * o->s / (1 + dd / (16 * o->s)) * kk * kk;
        if (o->spot) { double ca = -(d[0] * o->d[0] + d[1] * o->d[1] + d[2] * o->d[2]) / dl, c0 = o->c0; if (ca <= c0) continue; double c1 = cos(acos(c0) * 0.7); if (ca < c1) { double t = (ca - c0) / (c1 - c0); f *= t * t * (3 - 2 * t); } }
        double rd[3]; for (int q = 0; q < 3; q++) { d[q] /= dl; rd[q] = pow(o->c[q] * f, 2.2); } pbGx(n, v, d, nv, a, f0, dif, rd, c); }
    float R[12]; rtReflU(R); double ry = 2 * dot3(v, n) * n[1] - v[1], w = 0.12 + 0.88 * r_, t = fmax(0, fmin(1, (ry + 0.05 + w) / (2 * w))); t = t * t * (3 - 2 * t);
    double qx = 1 - r_, qy = 0.0425 - 0.0275 * r_, qz = 1.04 - 0.572 * r_, qw = 0.022 * r_ - 0.04, a4 = fmin(qx * qx, exp2(-9.28 * nv)) * qx + qy, ax = -1.04 * a4 + qz, ay = 1.04 * a4 + qw;
    int en = envPick(P); double eV[3], iR[3]; if (en >= 0) { double k2 = 2 * dot3(v, n), rr[3]; for (int q = 0; q < 3; q++) rr[q] = k2 * n[q] - v[q]; envAt(en, P, rr, n, r_, eV, iR); }
    for (int q = 0; q < 3; q++) { double ev = en >= 0 ? eV[q] : pow(R[9 + q], 2.2) * (1 - t) + pow(R[6 + q], 2.2) * t; c[q] += (ev * (f0[q] * ax + ay) + dif[q] * A * (en >= 0 ? iR[q] : 0.75 + 0.45 * (n[1] * 0.5 + 0.5))) * ao * K + em[q]; out[q] = 255 * pow(fmax(0, c[q]), 1 / 2.2); }
}
static int rtModel(Obj *o, const Model3 *md, M3 *m, const double *s, const double *P_, int nLO, int skyOn) {
    static int noM = -1; if (noM < 0) noM = getenv("JDH_NORTM") != NULL;
    static int noC = -1; if (noC < 0) noC = getenv("JDH_NOCAVERT") != NULL;
    static int noLG = -1; if (noLG < 0) noLG = getenv("JDH_NOLOGPU") != NULL;   /* 광원 오브젝트가 있어도 붙박이 (빛은 셰이더가 화소마다) · JDH_NOLOGPU=1 = 예전 (전부 CPU) */
    static int noMtl = -1; if (noMtl < 0) noMtl = getenv("JDH_NOGPUMTL") != NULL;   /* 거울 그림의 금속 = 붙박이 + 셰이더 반사 · JDH_NOGPUMTL=1 = 예전 (CPU) */   /* 동굴 조각도 GPU 에 올려 둠 (예전: 매 프레임 CPU 로 · 빛 · 하늘빛이 있으면 위 조건으로 원래 길) · JDH_NOCAVERT=1 = 예전 */
    static int rtwhy = -1; if (rtwhy < 0) rtwhy = getenv("JDH_T_RTWHY") != NULL; if (rtwhy) { static long W[12]; static int fr; static double t0; int why = noM ? 0 : !rtOK() ? 1 : (nLO && noLG) ? 2 : OLVX ? 3 : (m->rtr && OPX_SHADER) ? 4 : (m->metal > 0 && (!MIRP || noMtl) && OPX_SHADER) ? 5 : m->blend ? 6 : m->fluo > 0 ? 7 : md->nv < 3 ? 8 : (skyOn && md->sky) ? 9 : 11;
        W[why] += md->nv; if (perf_now() - t0 > 2000) { t0 = perf_now(); fprintf(stderr, "[rtwhy] noM %ld rtOK %ld LO %ld OLVX %ld rtr %ld metal %ld blend %ld fluo %ld nv %ld sky %ld ok/other %ld (verts/2s)\n", W[0],W[1],W[2],W[3],W[4],W[5],W[6],W[7],W[8],W[9],W[11]); memset(W,0,sizeof W); } (void)fr; }
    int pbo = pbAny(m, md);   /* 현실적인 재질 = 빛을 셰이더가 화소마다 → optix 빛이 있어도 붙박이 */
    if (noM || !rtOK() || (nLO && noLG) || (OLVX && !pbo) || ((m->rtr || (m->metal > 0 && (!MIRP || noMtl))) && OPX_SHADER) || M3BM(m) || (m->fluo > 0 && ENVON("JDH_NOFLUORT")) || (md->cave && noC) || md->relive || OJE_RMODE || md->nv < 3) return 0;
    if (skyOn && md->sky) return 0;
    if (!s[0] || !s[1] || !s[2]) return 0;
    for (int k = 0; k < nWAT; k++) if (WMD[k] == md) return 0;
    for (int pi = 0; pi < md->np; pi++) { Obj *fo = m->vf ? (pi < m->nvf ? m->vf[pi] : NULL) : pi < m->nf ? faceObj(m, pi) : NULL; if (fo && (fo->off || fo->alpha == 0)) continue;
        int al = fo && fo->alpha >= 0 ? fo->alpha : 255; if (o->alpha >= 0) al = al * o->alpha / 255; if (al < 255) return 0; }
    SkAnim *A = SKA(m); double arad = 0; if (A && md == &A->cm) { arad = md->rad; md = A->md->sk->bind; } else A = NULL;   /* 뼈 자세: GPU 에는 묶을 때의 모양 · 셰이더가 팔레트로 옮김 */
    MCe *e = mcGet(md); if (!e || (e->thin && !pbo && !A)) return 0; Skel *SK = A ? A->md->sk : NULL; if (SK && !SK->gpu) skGpu(SK, e); int pal = SK ? palPush((const float (*)[12])A->pal, SK->np) : 0;
    double skyO = !skyOn ? 1 : nCAVES ? cave_sky_at(P_[0], P_[1], P_[2]) : 1; if (skyO < 0.04) skyO = 0.04;
    /* 모든 부분이 같은 색 · 그림 없음 · 같은 재질이면 (단색 상자 등) 한 덩어리로 */
    int one = 0; { static int no1 = -1; if (no1 < 0) no1 = getenv("JDH_NOONEBUF") != NULL;
        if (!no1 && e->an > 0 && !md->cave) { one = 1; const char *h0 = NULL; const Obj *c0 = NULL; const Part3 *p0 = &md->p[0];
            for (int pi = 0; pi < md->np && one; pi++) { const Part3 *pt = &md->p[pi]; Obj *fo = m->vf ? (pi < m->nvf ? m->vf[pi] : NULL) : pi < m->nf ? faceObj(m, pi) : NULL;
                if (fo && (fo->off || fo->alpha == 0 || (fo->m3 && fo->m3->glow > 0))) { one = 0; break; }
                double uvm[8]; if (!md->own && pt->uv && faceTex(fo, uvm)) { one = 0; break; }
                if (pt->pm != p0->pm || !pt->nrm != !p0->nrm || !pt->fnrm != !p0->fnrm) { one = 0; break; }
                const Obj *cq = fo && !md->own ? fo : o; if (!c0) c0 = cq; else if (!caSame(c0, cq)) { one = 0; break; }
                const char *hx = fo && !md->own ? fo->color : pt->color[0] ? pt->color : o->color; if (!h0) h0 = hx; else if (strcmp(h0, hx)) one = 0; }
            if (one && pbo && (m->pbt[0] || m->pbt[1] || m->pbt[2] || m->pbt[3] || m->pbt[4])) one = 0; } }
    double Mm[9]; rtXf(m, Mm); if (pvWant()) pvNote(m, md, Mm, s, P_, A ? 1.6 : 1); int mir = (s[0] < 0) ^ (s[1] < 0) ^ (s[2] < 0);
    double wr = A ? arad : md->rad; if (wr <= 0) { wr = 1e-9; for (int k = 0; k < md->nv; k++) wr = fmax(wr, sqrt(dot3(md->v[k], md->v[k]))); if (!A) ((Model3 *)md)->rad = wr; } wr *= fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2])));
    for (int pi = 0; pi < (one ? 1 : md->np); pi++) {
        if (!one && (!e->n[pi] || !e->buf[pi])) continue;
        const Part3 *pt = &md->p[pi]; Obj *fo = m->vf ? (pi < m->nvf ? m->vf[pi] : NULL) : pi < m->nf ? faceObj(m, pi) : NULL; if (fo && (fo->off || fo->alpha == 0)) continue;
        Obj *co = fo && !md->own ? fo : o; const char *hex = adjHex(co, co == fo ? fo->color : pt->color[0] ? pt->color : o->color); int r, g, b; hexRGB(hex, &r, &g, &b); if (fo && fo->m3 && fo->m3->vsrc) r = g = b = 255; double fl_ = fluoOf(m, fo);
        double uvm[8]; SDL_Texture *tex = md->own ? NULL : faceTex(fo, uvm); if (tex && !pt->uv) tex = NULL; if (tex && fo->caOn) r = g = b = 255;
        double gk = fo && fo->m3 && fo->m3->glow > 0 ? fo->m3->glow : m->glow; const double *gc = fo && fo->m3 && fo->m3->glow > 0 ? fo->m3->glowC : m->glowC;
        if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
        RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = one ? e->ab : e->buf[pi]; R->n = one ? e->an : e->n[pi]; R->t = tex; if (SK) { R->sb = one ? SK->sab : SK->sb[pi]; R->pal = pal; } R->br = (float)wr; R->md = 1; R->mir = mir; R->smo = m->smo > 0 && pt->nrm ? (md->leafy ? 2 : 1) : 0; if (pbo) { pbItem(R, m, pt, P_); R->mk = pbKey(R); }
        R->cut = tex && fo && fo->tex.path && !strncmp(fo->tex.path, "terra/", 6); R->df = T3_DF / 16.0f;
        R->col[0] = r / 255.0f; R->col[1] = g / 255.0f; R->col[2] = b / 255.0f; R->col[3] = 1; { static int dbg = -1; if (dbg < 0) dbg = getenv("JDH_RTDBG") != NULL; if (dbg) { R->col[0] = md->own ? 0 : 1; R->col[1] = md->lod ? 0 : 1; R->col[2] = md->own; R->t = NULL; } }
        for (int q = 0; q < 3; q++) { R->gl[q] = (float)(gk * gc[q]); R->S[q] = (float)s[q]; R->P[q] = WOF(P_[q], q); }
        if (fl_ > 0) { float f = (float)fmin(1, fl_); for (int q = 0; q < 3; q++) { R->gl[q] += R->col[q] * f; R->col[q] *= 1 - f; } }   /* (최적화) 형광 = 색 × (빛 (1−f) + f) = (색 (1−f)) × 빛 + 색 f → 몸 색 · 발광 자리로 나눠 GPU 그대로 (예전: 형광 물체는 매 프레임 CPU) · JDH_NOFLUORT=1 = 예전 */ for (int q = 0; q < 9; q++) R->M[q] = (float)Mm[q]; R->sky = (float)skyO;
        if (m->metal > 0) { for (int q = 0; q < 3; q++) R->mt[q] = (float)m->metalC[q]; R->mt[3] = (float)m->metal; RT_MTL = 1; }
        if (tex) { double w = uvm[6] > 0 ? uvm[6] : 1, h = uvm[7] > 0 ? uvm[7] : 1;
            if (uvm[4]) { R->uv[0] = (float)((uvm[0] + uvm[2]) / w); R->uv[1] = (float)(-uvm[2] / w); } else { R->uv[0] = (float)(uvm[0] / w); R->uv[1] = (float)(uvm[2] / w); }
            if (uvm[5]) { R->uv[2] = (float)((uvm[1] + uvm[3]) / h); R->uv[3] = (float)(-uvm[3] / h); } else { R->uv[2] = (float)(uvm[1] / h); R->uv[3] = (float)(uvm[3] / h); } }
        else { R->uv[1] = R->uv[3] = 1; }
    }
    double mrad = arad; if (!A && md->rad <= 0) { double r = 1e-9; for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k]))); ((Model3 *)md)->rad = r; } if (!A) mrad = md->rad;   /* lod 모양은 아직 안 잼 → 먼 면 (far) 이 나무 위쪽을 자르던 것 */
    double d[3] = {P_[0] - C3E[0], P_[1] - C3E[1], P_[2] - C3E[2]}, zf = dot3(d, C3F) + mrad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2]))); if (zf > RZMAX) RZMAX = zf;
    { double dn = sqrt(dot3(d, d)) - mrad * fmax(fabs(s[0]), fmax(fabs(s[1]), fabs(s[2]))); if (dn < RZMIN) RZMIN = dn; }   /* 가까운 면 (구 표면까지 거리) */
    if (nRHO >= capRHO) { capRHO = capRHO ? capRHO * 2 : 256; RHO = jb_realloc(RHO, sizeof(RHOe) * capRHO); } RHO[nRHO].o = o; RHO[nRHO].md = md; nRHO++; RT_NM++;
    return 1;
}
/* 먼 나무 그림 (impostor) = GPU 에 한 번 올린 판 (네모 하나) + 오브젝트마다 자리 · 크기 · 방향 · 아틀라스 칸만
 *   붙박이 모델 (md 1) 과 같은 길 → 같은 그림 (아틀라스) 끼리 인스턴스로 한 번에 그림 · 빛 = 예전 impDraw 와 같은 값 (하늘빛 자리로 맞춤) · 반투명 · 빛 오브젝트 · 기본 그리기는 예전 길 · JDH_NOIMPGPU=1 끔 */
static Model3 IMPQ;
static int impGpu(const Imp *I, const double *P, double hw, double ht, double yb, double ex, double ez, double u0, double u1, double li) {
    double M[9] = {ez, 0, -ex, 0, 1, 0, ex, 0, ez}, S[3] = {hw, ht, 1}, B[3] = {P[0], yb, P[2]};   /* 열 = 판의 x (오른쪽) · y (위) · z (눈 쪽) */
    float uv[4] = {(float)u0, (float)(u1 - u0), 0.005f, 0.99f};
    double ls = CAM3.amb + (1 - CAM3.amb) * fmax(0, ex * CAM3.light[0] + ez * CAM3.light[2]);
    return impGpuM(I, M, S, B, uv, ls, li);
}
static int impGpuM(const Imp *I, const double *M, const double *S, const double *B, const float *uv, double ls, double li) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOIMPGPU") != NULL;
    if (off || !rtOK() || OLVX || OJE_RMODE) return 0;
    if (!IMPQ.nv) {   /* 판: x −1 ~ 1 · y 0 ~ 1 · +Z 를 바라봄 (앞면 반시계) */
        static double V[4][3] = {{-1, 0, 0}, {1, 0, 0}, {1, 1, 0}, {-1, 1, 0}}; static int T[2][3] = {{0, 1, 2}, {0, 2, 3}};
        static float UV[2][6] = {{0, 1, 1, 1, 1, 0}, {0, 1, 1, 0, 0, 0}}; static Part3 PT;
        PT.ntri = 2; PT.t = T; PT.uv = UV; IMPQ.nv = 4; IMPQ.v = V; IMPQ.np = 1; IMPQ.p = &PT; IMPQ.rad = 1.5; IMPQ.own = 1; }
    static MCe *eq; static long eqF = -1; if (eqF != TER_FRAME || !eq || eq->md != &IMPQ) { eq = mcGet(&IMPQ); eqF = TER_FRAME; }   /* 판 버퍼는 프레임에 한 번만 찾음 */
    MCe *e = eq; if (!e || !e->n[0] || !e->buf[0]) return 0;
    if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
    RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = e->buf[0]; R->n = e->n[0]; R->t = I->tex[0]; R->md = 1; R->cut = 1; R->df = T3_DF / 16.0f;   /* 디더 섞기 (LOD · 칸 바뀜) 도 GPU 에서 */
    for (int q = 0; q < 9; q++) R->M[q] = (float)M[q];
    for (int q = 0; q < 3; q++) { R->S[q] = (float)S[q]; R->P[q] = WOF(B[q], q); }
    double want = fmin(1.3, li); R->sky = (float)(ls > 0.01 ? want / ls : want);   /* 셰이더가 판 법선 (눈 쪽) 으로 셈하는 빛 → 하늘빛 자리로 예전 값에 맞춤 */
    R->col[0] = R->col[1] = R->col[2] = 1; R->col[3] = 1;
    for (int q = 0; q < 4; q++) R->uv[q] = uv[q];
    double cx[3] = {B[0] + M[3] * S[1] / 2, B[1] + M[4] * S[1] / 2, B[2] + M[5] * S[1] / 2}, d[3] = {cx[0] - C3E[0], cx[1] - C3E[1], cx[2] - C3E[2]}, rr = fmax(S[0], S[1]), zf = dot3(d, C3F) + rr; if (zf > RZMAX) RZMAX = zf;
    { double dn = sqrt(dot3(d, d)) - rr; if (dn < RZMIN) RZMIN = dn; }
    return 1;
}
/* 이번 프레임에 모은 먼 나무 (그림마다) → RItem uMd 4 하나씩 (인스턴스 값은 IMPI 에 이어 붙임 · glDrawRet 이 한 번 올림) */
static float *IMPI; static int nIMPI, capIMPI;
static void impFlushGpu(void) {
    nIMPI = 0;
    for (int k = 0; k < nIMP; k++) { Imp *I = &IMPS[k]; if (!I->nib) continue;
        if (!IMPQ.nv) { static double V[4][3] = {{-1, 0, 0}, {1, 0, 0}, {1, 1, 0}, {-1, 1, 0}}; static int T[2][3] = {{0, 1, 2}, {0, 2, 3}};
            static float UV[2][6] = {{0, 1, 1, 1, 1, 0}, {0, 1, 1, 0, 0, 0}}; static Part3 PT;
            PT.ntri = 2; PT.t = T; PT.uv = UV; IMPQ.nv = 4; IMPQ.v = V; IMPQ.np = 1; IMPQ.p = &PT; IMPQ.rad = 1.5; IMPQ.own = 1; }
        MCe *e = mcGet(&IMPQ); if (!e || !e->n[0] || !e->buf[0]) { I->nib = 0; continue; }
        if (capIMPI < (nIMPI + I->nib) * 6) { capIMPI = (nIMPI + I->nib) * 6 * 2 + 4096; IMPI = jb_realloc(IMPI, sizeof(float) * capIMPI); }
        memcpy(IMPI + (size_t)nIMPI * 6, I->ib, sizeof(float) * 6 * I->nib);
        if (nRIT >= capRIT) { capRIT = capRIT ? capRIT * 2 : 256; RIT = jb_realloc(RIT, sizeof(RItem) * capRIT); }
        RItem *R = &RIT[nRIT++]; memset(R, 0, sizeof *R); R->buf = e->buf[0]; R->n = e->n[0]; R->t = I->tex[0]; R->md = 4; R->cut = 1;
        R->col[0] = R->col[1] = R->col[2] = R->col[3] = 1; R->io = nIMPI; R->ni = I->nib; R->im[0] = (float)I->rs; R->im[1] = (float)I->cy; R->im[2] = IMP_G;
        nIMPI += I->nib; I->nib = 0; }
}
static int rhoPick(double px, double py, const Hit3 *best, Hit3 *out) {   /* 붙박이 모델: 누른 자리의 가장 앞 앞면 삼각형 (render3dIn 과 같은 셈) */
    int got = 0; static double (*W)[3], (*Cm)[3]; static int cap;
    for (int i = 0; i < nRHO; i++) { Obj *o = RHO[i].o; const Model3 *md = RHO[i].md; M3 *m = o->m3; if (!m) continue; { SkAnim *A = SKA(m); if (A && md == A->md->sk->bind) md = gfx_sk_model(A, 1); else if (m->model != md) continue; }
        if (md->nv > cap) { cap = md->nv + 256; W = jb_realloc(W, sizeof(double) * 3 * cap); Cm = jb_realloc(Cm, sizeof(double) * 3 * cap); }
        double s[3] = {o->scale[0], o->scale[1], m->sz}, P_[3] = {o->pos[0], o->pos[1], m->z}, Mm[9]; rtXf(m, Mm);
        for (int k = 0; k < md->nv; k++) { double x = md->v[k][0] * s[0], y = md->v[k][1] * s[1], z = md->v[k][2] * s[2];
            for (int a = 0; a < 3; a++) W[k][a] = Mm[a] * x + Mm[3 + a] * y + Mm[6 + a] * z + P_[a];
            double dd[3] = {W[k][0] - C3E[0], W[k][1] - C3E[1], W[k][2] - C3E[2]}; Cm[k][0] = dot3(dd, C3R); Cm[k][1] = dot3(dd, C3U); Cm[k][2] = dot3(dd, C3F); }
        int mirror = (s[0] < 0) ^ (s[1] < 0) ^ (s[2] < 0);
        for (int pi = 0; pi < md->np; pi++) { const Part3 *pt = &md->p[pi]; Obj *fo = m->vf ? (pi < m->nvf ? m->vf[pi] : NULL) : pi < m->nf ? faceObj(m, pi) : NULL; if (fo && (fo->off || fo->alpha == 0)) continue;
            for (int ti = 0; ti < pt->ntri; ti++) { int ia = pt->t[ti][0], ib = pt->t[ti][1], ic = pt->t[ti][2]; if (mirror) { int q = ib; ib = ic; ic = q; }
                double e1[3] = {W[ib][0] - W[ia][0], W[ib][1] - W[ia][1], W[ib][2] - W[ia][2]}, e2[3] = {W[ic][0] - W[ia][0], W[ic][1] - W[ia][1], W[ic][2] - W[ia][2]}, nn[3], toE[3] = {C3E[0] - W[ia][0], C3E[1] - W[ia][1], C3E[2] - W[ia][2]};
                cross3(e1, e2, nn); if (dot3(nn, toE) <= 0) continue;
                if (!(Cm[ia][2] > NEAR3 && Cm[ib][2] > NEAR3 && Cm[ic][2] > NEAR3)) continue;
                int ix[3] = {ia, ib, ic}; float X[3], Y[3]; for (int q = 0; q < 3; q++) { X[q] = (float)(C3W / 2 + C3f * Cm[ix[q]][0] / Cm[ix[q]][2]); Y[q] = (float)(C3H / 2 - C3f * Cm[ix[q]][1] / Cm[ix[q]][2]); }
                double d1 = (px - X[1]) * (Y[0] - Y[1]) - (X[0] - X[1]) * (py - Y[1]), d2 = (px - X[2]) * (Y[1] - Y[2]) - (X[1] - X[2]) * (py - Y[2]), d3 = (px - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (py - Y[0]);
                if ((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0)) continue;
                float depth = (float)((Cm[ia][2] + Cm[ib][2] + Cm[ic][2]) / 3), ymax = (float)fmax(W[ia][1], fmax(W[ib][1], W[ic][1]));
                int lay = 0; if (nG3) { int n = 0; for (int k = 0; k < nG3; k++) if (ymax > G3[k] + 1e-4 * (1 + fabs(G3[k]))) n++; lay = 3 * n; }
                const Hit3 *bb = got ? out : best;
                if (!bb || lay > bb->lay || (lay == bb->lay && depth < bb->depth)) { out->face = fo; out->model = o; memcpy(out->x, X, sizeof X); memcpy(out->y, Y, sizeof Y); out->depth = depth; out->ymax = ymax; out->lay = lay; got = 1; } } } }
    return got;
}
static double CT_MS[3]; static long CT_N[4];   /* JDH_R3_STATS: 물체 고르기 · 먼 나무 그림 · 모델 (ms · 개수 · 모델 삼각형) */
static long R3_TERT, R3_OBJ, R3_OBJD; static double R3_MS[3];   /* R3_MS = 지형 · 정렬 · GL 보내기 ms */   /* JDH_R3_STATS: 지형 삼각형 · 그린 물체 · 건너뛴 물체 */
/* 붙박이 물체 격자: 움직이지 않는 모델 (심은 나무 · 바위 · 선로 마디 …) 을 48 m 칸에 묶고, 칸의 둘레 구가 시야 밖 · 그리기 범위 밖이면 칸 전체를 건너뜀
 *   매 프레임 수만 개를 하나씩 시야 검사하던 것 → 칸 수백 개 · 움직인 물체는 격자에서 빼고 하나씩 (목록 · 차례가 바뀌면 다시 만듦) · JDH_NOGRID=1 이면 끔 */
#define SG_CS 48.0
typedef struct { int a, n; double c[3], r, lo[3], hi[3]; int hid; double he[3]; long hf; unsigned long hk; int chid; double che[3]; long chf; double rm; long recF; int rc, rbad, ok; float *cf; } SGc;   /* cf = 칸째 그림 나무 값 (물체마다 6 · 8 프레임마다 다시 읽음) */   /* rm = 물체 반지름 최대 · recF/rc/rbad/ok = 먼 칸 그림 나무 기억 (아래 sgImpCell) */   /* chid = 동굴 안에서 볼 때 바위에 가림 */   /* hid = 지형에 가림 (he = 그때 눈) */
static Obj **SGo; static double (*SGp)[4]; static unsigned char *SGin, *SGdyn, *SGskip; static int *SGix, SGn, SGcap, nSGC, SGbad; static SGc *SGC; static long SGbuilds;
static int *SGcell; static const Imp **SGimp; static const Model3 **SGmod; static int SGcellCap;
/* 붙박이 물체의 GPU 그리기 항목 기억: 텍스쳐 없는 모델 (선로 · 기둥 같은 상자) 은 rtModel 이 만든 항목을 물체마다 기억해 두고
 *   8 프레임 중 7 은 그대로 붙임 (면 찾기 · 색 풀기 · 회전 행렬 · 버퍼 찾기를 건너뜀) · 8 번째에 다시 만듦 · GPU 버퍼가 바뀌면 (RT_BGEN) 바로 다시 · JDH_NORICACHE=1 = 끔 */
typedef struct { RItem *r; int n, cap; const Model3 *md; long f; unsigned long bg; } SGRi; static SGRi *SGri; static int SGriCap;   /* 물체 → 칸 · 기억한 그림 · 모델 */
static int sgElig(const Obj *o) {
    if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->ter || o->gas || o->soft || SKA(o->m3)) return 0; const Model3 *md = o->m3->model; return !md->cave && md->nv >= 8;
}
static void sgBuild(DrawList *dl) {
    int n = dl->n; SGbuilds++;
    static Obj **pd; static unsigned char *pdy; static int pdn; /* 앞 격자에서 움직였던 물체는 계속 따로 */
    double lo[2] = {1e300, 1e300}, hi[2] = {-1e300, -1e300}; int ne = 0;
    for (int i = 0; i < n; i++) { Obj *o = dl->v[i]; SGo[i] = o; SGin[i] = 0;
        if (!(i < pdn && pd[i] == o)) SGdyn[i] = 0;   /* 같은 자리의 같은 물체면 움직임 표시를 이어감 */
        if (!sgElig(o) || SGdyn[i]) continue; M3 *m = o->m3; Model3 *md = m->model;
        if (md->rad <= 0) { double r = 1e-9; for (int k = 0; k < md->nv; k++) r = fmax(r, sqrt(dot3(md->v[k], md->v[k]))); md->rad = r; }
        SGp[i][0] = o->pos[0]; SGp[i][1] = o->pos[1]; SGp[i][2] = m->z; SGp[i][3] = md->rad * fmax(fabs(o->scale[0]), fmax(fabs(o->scale[1]), fabs(m->sz)));
        SGin[i] = 1; ne++; lo[0] = fmin(lo[0], SGp[i][0]); hi[0] = fmax(hi[0], SGp[i][0]); lo[1] = fmin(lo[1], SGp[i][2]); hi[1] = fmax(hi[1], SGp[i][2]); }
    nSGC = 0; SGbad = 0; if (ne < 256) { for (int i = 0; i < n; i++) SGin[i] = 0; return; }
    int gx = (int)((hi[0] - lo[0]) / SG_CS) + 1, gz = (int)((hi[1] - lo[1]) / SG_CS) + 1; if ((long)gx * gz > 1 << 20) { for (int i = 0; i < n; i++) SGin[i] = 0; return; }
    int NC = gx * gz; static int *cnt, *cell; static int capC; if (capC < NC + 1) { capC = NC + 1; cnt = jb_realloc(cnt, sizeof(int) * capC); } memset(cnt, 0, sizeof(int) * (NC + 1));
    cell = jb_realloc(cell, sizeof(int) * (n + 1));
    for (int i = 0; i < n; i++) if (SGin[i]) { int cx = (int)((SGp[i][0] - lo[0]) / SG_CS), cz = (int)((SGp[i][2] - lo[1]) / SG_CS); cell[i] = cz * gx + cx; cnt[cell[i] + 1]++; }
    for (int c = 0; c < NC; c++) cnt[c + 1] += cnt[c];
    static int *fill; static int capF; if (capF < NC) { capF = NC; fill = jb_realloc(fill, sizeof(int) * capF); } memcpy(fill, cnt, sizeof(int) * NC);
    for (int i = 0; i < n; i++) if (SGin[i]) SGix[fill[cell[i]]++] = i;
    for (int c = 0; c < nSGC; c++) { free(SGC[c].cf); SGC[c].cf = NULL; }
    for (int k = 0; k < SGriCap; k++) SGri[k].n = 0;   /* 목록이 바뀜 = 번호가 바뀜 → 기억한 항목 버림 (메모리는 다시 씀) */
    SGC = jb_realloc(SGC, sizeof(SGc) * NC);
    for (int c = 0; c < NC; c++) { int a = cnt[c], b = cnt[c + 1]; if (a == b) continue; SGc *C = &SGC[nSGC++]; C->a = a; C->n = b - a;
        double l[3] = {1e300, 1e300, 1e300}, h[3] = {-1e300, -1e300, -1e300}, rm = 0;
        for (int k = a; k < b; k++) { int i = SGix[k]; for (int q = 0; q < 3; q++) { l[q] = fmin(l[q], SGp[i][q]); h[q] = fmax(h[q], SGp[i][q]); } rm = fmax(rm, SGp[i][3]); }
        for (int q = 0; q < 3; q++) { C->lo[q] = l[q] - rm; C->hi[q] = h[q] + rm; } C->hid = 0; C->hf = -1000; C->rm = rm; C->recF = -10; C->rc = 0; C->rbad = 0; C->ok = 0; C->cf = NULL;
        if (SGcellCap < n) { SGcellCap = n + 1024; SGcell = jb_realloc(SGcell, sizeof(int) * SGcellCap); SGimp = jb_realloc(SGimp, sizeof *SGimp * SGcellCap); SGmod = jb_realloc(SGmod, sizeof *SGmod * SGcellCap); }
        for (int k = a; k < b; k++) SGcell[SGix[k]] = nSGC - 1;
        for (int q = 0; q < 3; q++) C->c[q] = (l[q] + h[q]) / 2; C->r = 0.5 * sqrt((h[0] - l[0]) * (h[0] - l[0]) + (h[1] - l[1]) * (h[1] - l[1]) + (h[2] - l[2]) * (h[2] - l[2])) + rm; }
    if (pdn < n) pd = jb_realloc(pd, sizeof *pd * (n + 1024)); pdn = n; memcpy(pd, SGo, sizeof *pd * n); (void)pdy;
    if (getenv("JDH_R3_STATS") && SGbuilds % 50 == 1) fprintf(stderr, "[grid] build %ld · cells %d · in %d\n", SGbuilds, nSGC, ne);
}
/* 칸이 지형 (언덕 · 산등성이) 뒤에 숨었는지: 칸 상자 윗면 (물체 반지름만큼 높임) 의 모서리 4 · 변 가운데 4 · 가운데 1 이 모두 가려야 숨음 (보수적)
 *   눈이 0.5 m + 거리의 0.5 % 넘게 움직이면 다시 봄 · 숨은 칸은 8 프레임마다 다시 확인 · JDH_NOTEROCC=1 이면 끔 */
static int sgHidden(SGc *C, double dist, double R) {
    if (dist < R * 1.2 + 4) return 0;
    double mv = sqrt((C3E[0] - C->he[0]) * (C3E[0] - C->he[0]) + (C3E[1] - C->he[1]) * (C3E[1] - C->he[1]) + (C3E[2] - C->he[2]) * (C3E[2] - C->he[2]));
    /* 눈이 그대로고 지형 (높이 · 수) 이 그대로면 결과도 그대로 — 예전엔 4 / 8 프레임마다 광선 9 개를 다시 쏨 · 이제 32 프레임마다 (안전) · JDH_OCCOLD=1 = 예전 */
    extern unsigned long TER_SHAPE_GEN; static int old = -1; if (old < 0) old = getenv("JDH_OCCOLD") != NULL;
    unsigned long key = TER_SHAPE_GEN * 64 + (unsigned long)nTERS;
    if (TER_FRAME - C->hf < (old ? (C->hid ? 8 : 4) : 32) && mv < 0.5 + 0.005 * dist && (old || C->hk == key)) return C->hid;
    memcpy(C->he, C3E, sizeof C->he); C->hf = TER_FRAME - (old ? 0 : (long)((C - SGC) & 15)); C->hk = key;   /* 칸마다 다른 때에 (한 프레임에 몰리지 않게) */
    double y = C->hi[1];
    for (int k = 0; k < 9; k++) {
        double fx = k % 3 * 0.5, fz = k / 3 * 0.5, p[3] = {C->lo[0] + (C->hi[0] - C->lo[0]) * fx, y, C->lo[2] + (C->hi[2] - C->lo[2]) * fz}, any = 0;
        for (int t = 0; t < nTERS && !any; t++) { Terra *T = TERS[t]; if (!T->o || T->o->dead || T->o->off) continue; if (ter_occluded(T, C3E, p)) any = 1; }
        if (!any) { C->hid = 0; return 0; }
    }
    C->hid = 1; return 1;
}
/* 먼 칸 그림 나무 기억: 칸 전체가 그림 나무 (GPU 묶음) 로만 그려질 만큼 멀면 물체를 하나씩 보지 않고 칸째 넘김
 *   기록: 칸이 시야 안에 다 들어오고 멀 때 한 프레임은 평소대로 그리며 물체마다 그림 · 모델을 기억 (모두 GPU 묶음으로 갔을 때만 씀)
 *   재생: 멀고 (가장 큰 물체도 그림 단계 문턱 아래) 시야에 걸치면 칸의 물체마다 자리 · 배율 · 회전만 읽어 바로 묶음에 넣음 (모델 · 투명도 · 기울임이 바뀌었으면 그 칸은 평소대로)
 *   하나씩 하던 시야 · 크기 검사는 칸째 — 화면 밖 나무 몇 그루가 GPU 로 더 갈 수 있음 · JDH_NOIMPCELL=1 = 끔 */
static long IMPC_N;   /* 이번 프레임 칸째 넘긴 나무 수 (R3_STATS) */
static int sgImpCell(SGc *C, DrawList *dl, const double *d, const double *cc, double R, double frNW, double frNH) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOIMPCELL") != NULL;
    if (off || !GLON || !impOcta() || !impBatchOn() || OJE_RMODE || CAVE_CAM) return 0;
    double IPX = IMP_PX * LODK, zmin = cc[2] - R; if (zmin <= NEAR3 + 1 || C->rm * C3f / zmin >= IPX * 1.05) return 0;   /* 가장 가까운 물체도 그림 단계에 머무를 거리 */
    double dist = sqrt(dot3(d, d)); if (OJE_EXR > 0 && dist + R >= 2 * OJE_EXR) return 0;   /* setExRender 2 배 거리에 걸친 칸은 하나씩 */
    if (C->recF == TER_FRAME - 1 && !C->ok) { C->ok = C->rc == C->n && !C->rbad; if (C->ok) { free(C->cf); C->cf = NULL; } }   /* 새로 기록 = 기억한 값은 다시 만듦 */
    if (C->ok && C->cf && ((TER_FRAME + (C - SGC)) & 7)) {   /* 7 프레임은 기억한 값 그대로 (물체를 읽지 않음) · 8 번째에 물체를 다시 읽어 확인 — 붙박이 나무의 배율 · 회전 · 투명도 바뀜은 늦어도 7 프레임 뒤 */
        const float *f = C->cf;
        for (int k = C->a; k < C->a + C->n; k++, f += 6) { int i = SGix[k]; SGskip[i] = 1; if (f[3] < 0) continue; Imp *J = (Imp *)SGimp[i];
            if (J->nib >= J->cib) { J->cib = J->cib ? J->cib * 2 : 1024; J->ib = jb_realloc(J->ib, sizeof(float) * 6 * J->cib); }
            memcpy(J->ib + (size_t)J->nib * 6, f, sizeof(float) * 6); J->nib++; }
        double zf = cc[2] + R; if (zf > RZMAX) RZMAX = zf; if (dist - R < RZMIN) RZMIN = dist - R;
        LODC += 4L * C->n; R3_OBJ += C->n; IMPC_N += C->n; return 1;
    }
    if (C->ok) {
        if (!C->cf) C->cf = jb_alloc(sizeof(float) * 6 * (size_t)C->n);
        int e = C->a + C->n, k = C->a;   /* 한 번에: 확인하며 넣고 · 바뀐 물체가 있으면 넣은 것을 되돌림 */
        for (; k < e; k++) { int i = SGix[k]; if (k + 6 < e) __builtin_prefetch(dl->v[SGix[k + 6]]);
            const Obj *o = dl->v[i]; const M3 *m = o->m3;
            if (!m || m->model != SGmod[i] || o->soft || (o->alpha > 0 && o->alpha < 255) || m->rot[0] != 0 || m->rot[2] != 0) break;
            float *f = C->cf + (size_t)(k - C->a) * 6; if (o->alpha == 0) { f[3] = -1; continue; }
            double P[3] = {o->pos[0], o->pos[1], m->z}; impPush((Imp *)SGimp[i], P, fmax(fabs(o->scale[0]), fabs(m->sz)), fabs(o->scale[1]), m->rot[1] * D2R);
            Imp *J = (Imp *)SGimp[i]; memcpy(f, J->ib + (size_t)(J->nib - 1) * 6, sizeof(float) * 6); }
        if (k < e) { for (int q = C->a; q < k; q++) { int i = SGix[q]; if (dl->v[i]->alpha != 0) ((Imp *)SGimp[i])->nib--; } C->ok = 0; free(C->cf); C->cf = NULL; }
        if (C->ok) {
            for (k = C->a; k < e; k++) SGskip[SGix[k]] = 1;
            double zf = cc[2] + R; if (zf > RZMAX) RZMAX = zf; if (dist - R < RZMIN) RZMIN = dist - R;
            LODC += 4L * C->n; R3_OBJ += C->n; IMPC_N += C->n; return 1; }
    }
    int in = cc[2] > NEAR3 + R + 1; for (int k = 0; k < 4 && in; k++) if (frPlane(k, cc) < R * (k < 2 ? frNW : frNH)) in = 0;   /* 다 들어와야 기록 (하나씩 시야 밖이면 빠져 수가 모자람) */
    if (in && C->recF != TER_FRAME) { C->recF = TER_FRAME; C->rc = 0; C->rbad = 0; }
    return 0;
}
static void sgImpRec(int i, const Imp *imp, const Obj *o, const double *P) {   /* 물체 하나가 GPU 묶음으로 감 (기록 중인 칸이면 셈) */
    if (!SGcell || i >= SGcellCap || !SGin || !SGin[i] || SGdyn[i]) return; SGc *C = &SGC[SGcell[i]]; if (C->recF != TER_FRAME) return;
    SGimp[i] = imp; SGmod[i] = o->m3->model; C->rc++; if (nCAVES && cave_in(P[0], P[1], P[2])) C->rbad = 1;
}
/* 이 프레임에 건너뛸 물체 표시 · 0 = 격자 안 씀 */
static int NOCC_ = -1;   /* JDH_NOCAVECELL = 붙박이 물체 동굴 가림 결과 재사용 끔 */
static float (*SGce)[3]; static long *SGcf; static unsigned char *SGcb;   /* 붙박이 물체의 동굴 가림 결과 · 그때 눈 위치 · 프레임 */
/* 해 그림자: 화면 밖 물체 (둘레 구 P · R) 의 그림자가 화면에 닿을 수 있는지 — 빛이 가는 쪽으로 구를 밀며 시야 안인지 봄 */
static int shReachView(const double *P, double R, double frNW, double frNH) {
    static int off = -1; if (off < 0) off = getenv("JDH_NOSHOFF") != NULL;
    if (!off && LSn && lsNear(P, R)) return 1;
    if (off || !OPX_SHADOW || MIRP) return 0;
    double T[3] = {-CAM3.light[0], -CAM3.light[1], -CAM3.light[2]}, ll = sqrt(dot3(T, T)); if (ll < 1e-6 || T[1] > -0.05 * ll) return 0; for (int q = 0; q < 3; q++) T[q] /= ll;
    const double rad = shRad();
    double h = P[1] + R - (C3E[1] - rad), tmax = fmin(2 * rad, h / -T[1]); if (tmax <= 0) return 0;   /* 눈 아래 rad 까지 떨어지는 길이 */
    int ns = 2 + (int)fmin(14, tmax / fmax(R, 1)); double st = tmax / ns, rr = R + st * 0.5 + 0.5;
    for (int k = 1; k <= ns; k++) { double t = st * k, d[3]; for (int q = 0; q < 3; q++) d[q] = P[q] + T[q] * t - C3E[q];
        double cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)}; if (cc[2] < NEAR3 - rr || cc[2] > rad * 1.6 + rr) continue;
        int out = 0; for (int j = 0; j < 4 && !out; j++) if (frPlane(j, cc) < -rr * (j < 2 ? frNW : frNH)) out = 1;
        if (!out) return 1; }
    return 0;
}
static int SGforce; void rd_grid_dirty(void) { SGforce = 1; }
static int sgFrame(DrawList *dl, double frNW, double frNH) {
    { static unsigned wg; if (wg != WO_GEN) { wg = WO_GEN; for (int c = 0; c < nSGC; c++) { free(SGC[c].cf); SGC[c].cf = NULL; } for (int k = 0; k < SGriCap; k++) SGri[k].n = 0; } }   /* 원점이 옮겨짐 → 기억한 자리 값 버림 */
    static int off = -1; if (off < 0) off = getenv("JDH_NOGRID") != NULL; if (off) return 0;
    int n = dl->n, rebuild = n != SGn || SGforce; static unsigned sgG; SGforce = 0;
    if (!(dl->gen && dl->gen == sgG)) for (int i = 0; i < n && !rebuild; i++) if (dl->v[i] != SGo[i]) rebuild = 1;   /* 목록이 그대로 (dl->gen) 면 비교 생략 */
    sgG = dl->gen;
    /* 목록이 그대로면 격자 안 물체만 (자리 목록) · 3D 기록은 기억한 주소로 · 앞의 것을 미리 읽어 둠 — 나무 2 만 그루의 자리 확인이 매 프레임 1 ms 가까이 들던 것 */
    static int *SGmi; static M3 **SGmm; static int nSGm, capSGm; static unsigned sgMG;
    static int stg = -1; static unsigned sgPh; if (stg < 0) stg = getenv("JDH_NOGRIDSTAGGER") == NULL; sgPh++;
    if (!rebuild && dl->gen && dl->gen == sgMG) {   /* 지난 프레임에 숨은 칸의 물체는 8 프레임에 한 번씩 나눠 봄 (보이는 칸은 매 프레임) — 처음 움직인 붙박이 물체가 보이지 않던 칸에서 늦어도 7 프레임 뒤 격자를 떠남 */
        for (int q = 0; q < nSGm; q++) {
            if (q + 24 < nSGm) { int j = SGmi[q + 24]; if (!stg || !SGskip[j] || ((unsigned)(q + 24) & 7) == (sgPh & 7)) { __builtin_prefetch(&dl->v[j]->pos[0]); __builtin_prefetch(&SGmm[q + 24]->z); } }
            int i = SGmi[q]; if (stg && SGskip[i] && ((unsigned)q & 7) != (sgPh & 7)) continue;
            const Obj *o = dl->v[i]; const double *p = SGp[i];
            if (o->pos[0] != p[0] || o->pos[1] != p[1] || SGmm[q]->z != p[2]) { SGdyn[i] = 1; rebuild = 1; } }
    } else if (!rebuild) for (int i = 0; i < n; i++) if (SGin[i]) { Obj *o = dl->v[i]; const double *p = SGp[i];
        if (o->pos[0] != p[0] || o->pos[1] != p[1] || o->m3->z != p[2] || !sgElig(o)) { SGdyn[i] = 1; rebuild = 1; } }
    if (rebuild) { if (SGcap < n) { SGcap = n + 1024; SGo = jb_realloc(SGo, sizeof *SGo * SGcap); SGp = jb_realloc(SGp, sizeof *SGp * SGcap); SGin = jb_realloc(SGin, SGcap); SGdyn = jb_realloc(SGdyn, SGcap); SGskip = jb_realloc(SGskip, SGcap); SGce = jb_realloc(SGce, sizeof *SGce * SGcap); SGcf = jb_realloc(SGcf, sizeof *SGcf * SGcap); SGcb = jb_realloc(SGcb, SGcap); SGix = jb_realloc(SGix, sizeof(int) * SGcap); }
        if (n > SGn) memset(SGdyn + SGn, 0, n - SGn); for (int k = 0; k < n; k++) SGcf[k] = -(1L << 29); SGn = n; sgBuild(dl); }
    if (rebuild || sgMG != dl->gen) { if (capSGm < n + 1) { capSGm = n + 1024; SGmi = jb_realloc(SGmi, sizeof(int) * capSGm); SGmm = jb_realloc(SGmm, sizeof(M3 *) * capSGm); }
        nSGm = 0; for (int i = 0; i < n; i++) if (SGin[i]) { SGmi[nSGm] = i; SGmm[nSGm++] = dl->v[i]->m3; } sgMG = dl->gen; }
    if (!nSGC) return 0;
    static int occOn = -1; if (occOn < 0) occOn = getenv("JDH_NOTEROCC") == NULL;
    memset(SGskip, 0, n);
    int occOK = occOn && nTERS && !CAVE_CAM;   /* 동굴 · 터널 안 (눈이 땅 밑) 이면 끔 — 입구 밖이 다 가린 것으로 보이므로 */
    for (int t = 0; t < nTERS && occOK; t++) { Terra *T = TERS[t]; double hy; if (T->o && !T->o->dead && !T->o->off && ter_at(T, C3E[0], C3E[2], &hy, NULL) && C3E[1] < hy + 0.05) occOK = 0; }
    for (int c = 0; c < nSGC; c++) { const SGc *C = &SGC[c]; double d[3] = {C->c[0] - C3E[0], C->c[1] - C3E[1], C->c[2] - C3E[2]}, R = C->r;
        double cc[3] = {dot3(d, C3R), dot3(d, C3U), dot3(d, C3F)}; int out = cc[2] < NEAR3 - R;
        for (int k = 0; k < 4 && !out; k++) if (frPlane(k, cc) < -R * (k < 2 ? frNW : frNH)) out = 1;
        if (!out && OJE_EXR > 0 && sqrt(dot3(d, d)) - R > 2 * OJE_EXR) out = 1;
        if (!out && OJE_RMODE && OJE_RDIST > 0 && sqrt(dot3(d, d)) - R > OJE_RDIST) out = 1;
        { int fo = out; if (!out && occOK) out = sgHidden((SGc *)C, sqrt(dot3(d, d)), R);
          if (fo && shReachView(C->c, R, frNW, frNH)) out = 0; }   /* 시야 밖이지만 그림자가 화면에 닿는 칸 — 물체 단위로 다시 봄 (그림자만 그림) */
        if (out) { for (int k = C->a; k < C->a + C->n; k++) SGskip[SGix[k]] = 1; continue; }
        sgImpCell((SGc *)C, dl, d, cc, R, frNW, frNH); }
    return 1;
}
#ifdef JB_WASM
static double RT_FLR[8];   /* wasm: 그리기 밖 시간 나눔 없음 (JDH_FRAMELOG 는 네이티브) */
#endif
/* 지난 프레임이 화면 주기 (모니터 주사율) 를 25 % 넘기면 다음 30 프레임은 지형 그림 올리기 · 풀 만들기 몫을 1/4 로
   (밀린 일은 여유가 생긴 프레임에 · 한 번 놓친 프레임 뒤에 또 몰아서 하다 연달아 놓치던 것) · JDH_NOPRESS=1 끔 */
static int FR_PRESS;
int rd_frame_press(void) { return FR_PRESS > 0; }   /* 뒤 굽기가 몫을 줄일 때 (terra.c bkRun) */
static void frPressure(void) {
    static double last, per = 1000.0 / 60; static int off = -1, chk; if (off < 0) off = getenv("JDH_NOPRESS") != NULL;
    if (off) { FR_PRESS = 0; return; }
#ifndef JB_WASM
    if (win && (chk++ % 240) == 0) { SDL_DisplayMode dm; if (SDL_GetWindowDisplayMode(win, &dm) == 0 && dm.refresh_rate > 0) per = 1000.0 / dm.refresh_rate; }
#else
    (void)chk;
#endif
    double now = perf_now(), dt = last ? now - last : 0; last = now;
    if (dt > per * 1.25 && dt < 1000) FR_PRESS = 30; else if (FR_PRESS) FR_PRESS--;
    /* 지난 프레임이 주기를 조금이라도 넘겼으면 이번과 다음 프레임은 텍스쳐를 올리지 않음 — 기록에서 늦은 프레임 대부분 (900/1217) 이 올림과 겹침 · JDH_NOLATESKIP=1 = 끔 */
    { static int ls = -1; static double lr; if (ls < 0) ls = getenv("JDH_LATESKIP") == NULL;   /* 기본 끔 · JDH_LATESKIP=1 = 켬 */ int late = dt > per * 1.08 && dt < 1000; lr = lr * 0.97 + (late ? 0.03 : 0);   /* 늘 늦는 PC (느린 GPU · HTML) 는 건너뛰지 않음 — 안 그러면 지형이 영영 안 올라감 */
      if (!ls && late && lr < 0.3) FR_LATE = 2; else if (FR_LATE) FR_LATE--; }
}
static void cbRun(void *x, int a, int b) {   /* 동굴 가림 광선 (일꾼 스레드) — 물체 자리 · 모델 반지름 (LOD 고르기 전 모델) · 결과를 SGcb · SGcf · SGce 에 */
    struct { DrawList *dl; int *L; } *X = x;
    for (int q = a; q < b; q++) { int i = X->L[q]; const Obj *o = X->dl->v[i]; const M3 *m = o->m3; const Model3 *md = m->model;
        double P[3] = {o->pos[0], o->pos[1], m->z}, r = md->rad > 0 ? md->rad : 0, top[3] = {P[0], P[1] + r * fabs(o->scale[1]), P[2]};
        int hid = cave_blocked(C3E, P) && cave_blocked(C3E, top);
        SGcb[i] = (unsigned char)hid; SGcf[i] = TER_FRAME - (i & 3); SGce[i][0] = (float)C3E[0]; SGce[i][1] = (float)C3E[1]; SGce[i][2] = (float)C3E[2]; }
}
