/* gfx/g04b_anim.c — glTF 뼈 애니메이션 명령 (oje.playModelAnim · stopModelAnim · setModelAnimSpeed · setAnimLayer ·
 *   setBoneChild · setBoneLook)
 *   자세는 틱마다 한 번 (skTick) — 재생 · 앞 동작에서 섞기 · 부분 재생 (뼈 아래만) · 겨누기 → 마디 행렬 → 팔레트 ·
 *     뼈에 붙인 물체를 옮김
 *   그리기는 팔레트만 GPU 로 보냄 (render/r05a1_model.c) · CPU 로 그릴 때만 꼭짓점을 옮김 (gfx_sk_model) */
typedef struct {
    int clip, loop;
    double t;
} SkPlay;

/* w = 지금 세기 (w0 → w1 를 ms 동안) */
typedef struct {
    int node, clip;
    double t, w, w0, w1, el, ms;
    unsigned char *mask;
} SkLay;

typedef struct {
    int node;
    double at[3], f[3];
} SkLook; /* f = 그 뼈에 붙은 '앞' (기본 자세에서 모델의 +Z) */

/* KefRame 이 얹은 값 (마디마다) — 모델 축 기준 돌림 · 옮김 · 크기 */
typedef struct SkKef {
    int on, ik, hit;
    double R[9], t[3], s[3], at[3];
} SkKef;

#define IK_CH 16 /* IK 가 함께 굽힐 수 있는 뼈 수 */

/* at = 목표 · from → at 를 tms 동안 · w = 세기 (w0 → w1 를 ms 동안) */
typedef struct {
    int node, n, hit;
    const char *ref;
    double at[3], from[3], tel, tms, w, w0, w1, el, ms;
} SkIk;

typedef struct {
    int node;
    double v[3];
} SkBend;

typedef struct {
    int node;
    double d, n[3];
} SkFoot; /* d = 땅의 높낮이 · n = 땅의 법선 (부드럽게 따라감) */

/* mix 0 없음 · 1 앞 동작 (계속 흐름) · 2 그때의 자세 (섞는 중에 또 바꿈) */
typedef struct {
    SkPlay cur, prev;
    int play, hold, end, mix;
    double el, ms, speed, last;
    double (*snap)[10], (*pose)[10], (*tmp)[10], (*G)[16];
    SkLay lay[4];
    int nl;
    SkLook look[4];
    int nk;
    int dirty;
    struct SkKef *kf;
    int nkf;
    SkIk ik[8];
    int ni;
    SkBend bend[8];
    int nb;
    SkFoot foot[8];
    int nf, fon;
    double fmx, fw, pel, sole, edt;
} SkSt;

typedef struct {
    const char *par, *kid;
    int node;
    double off[3], R[9];
} SkBone;

static const char **SKL;
static int nSKL, capSKL;
static SkBone *SKB;
static int nSKB;

static void saFree(SkAnim *A) {
    if (!A) return;
    SkSt *s = A->st;
    for (int i = 0; i < s->nl; i++) free(s->lay[i].mask);
    free(s->kf);
    free(s->snap);
    free(s->pose);
    free(s->tmp);
    free(s->G);
    free(s);
    for (int p = 0; p < A->cm.np && A->cm.p; p++) {
        if (A->cm.p[p].fnrm != A->cm.p[p].nrm) free(A->cm.p[p].fnrm);
        free(A->cm.p[p].nrm);
    }
    free(A->cm.p);
    free(A->cm.v);
    free(A->cm.vn);
    free(A->cm.uq);
    free(A->cm.uqS);
    free(A->cm.uqL);
    free(A->pal);
    free(A);
}

static void skList(const char *id) {
    for (int i = 0; i < nSKL; i++)
        if (SKL[i] == id) return;
    if (nSKL == capSKL) {
        capSKL = capSKL ? capSKL * 2 : 16;
        SKL = jb_realloc((void *)SKL, sizeof(char *) * capSKL);
    }
    SKL[nSKL++] = id;
}

#include "g04c_ik.c" /* 뼈 IK */

static void skEval(Obj *o) { /* 지금 시각의 자세 → 팔레트 */
    SkAnim *A = o->m3->sa;
    SkSt *s = A->st;
    const Skel *S = A->md->sk;
    sk_rest(S, s->pose);
    if (s->cur.clip >= 0) sk_sample(S, s->cur.clip, s->cur.t, s->pose);
    if (s->mix) {
        double w = s->ms > 0 ? s->el / s->ms : 1;
        w = w < 0 ? 0 : w > 1 ? 1 : w;
        w = w * w * (3 - 2 * w);
        if (s->mix == 2) memcpy(s->tmp, s->snap, sizeof *s->tmp * S->nn);
        else {
            sk_rest(S, s->tmp);
            sk_sample(S, s->prev.clip, s->prev.t, s->tmp);
        }
        sk_lerp(s->tmp, (const double(*)[10])s->pose, S->nn, w, NULL);
        memcpy(s->pose, s->tmp, sizeof *s->pose * S->nn);
    }
    for (int i = 0; i < s->nl; i++) {
        SkLay *L = &s->lay[i];
        if (L->w <= 0) continue;
        memcpy(s->tmp, s->pose, sizeof *s->tmp * S->nn);
        sk_sample(S, L->clip, L->t, s->tmp);
        sk_lerp(s->pose, (const double(*)[10])s->tmp, S->nn, L->w, L->mask);
    }
    sk_global(S, (const double(*)[10])s->pose, s->G);
    /* KefRame 뼈: 깊은 마디부터 — 관절 둘레로 돌린 것을 그 아래 마디에 모두 (위 마디가 뒤에 다시 싣고 감) */
    if (s->nkf)
        for (int z = S->nn - 1; z >= 0; z--) {
            int b = S->ord[z];
            const SkKef *K = &s->kf[b];
            if (!K->on) continue;
            double pv[3] = {s->G[b][12], s->G[b][13], s->G[b][14]};
            for (int y = z; y < S->nn; y++) {
                int j = S->ord[y], a = j;
                while (a >= 0 && a != b) a = S->n[a].par;
                if (a < 0) continue;
                double *H = s->G[j];
                for (int col = 0; col < 4; col++) {
                    double v[3] = {H[col * 4], H[col * 4 + 1], H[col * 4 + 2]}, w[3];
                    if (col == 3)
                        for (int q = 0; q < 3; q++) v[q] -= pv[q];
                    for (int q = 0; q < 3; q++) v[q] *= K->s[q];
                    mvR(K->R, v, w);
                    for (int q = 0; q < 3; q++) H[col * 4 + q] = w[q] + (col == 3 ? pv[q] + K->t[q] : 0);
                }
            }
        }
    if (s->ni || s->nf || s->nkf) skIkAll(o, S, s);
    /* 겨누기: 뼈의 앞이 그 점을 보게 짧은 쪽으로 돌림 (몸에서 80 도까지) · 그 아래 마디도 함께 */
    for (int i = 0; i < s->nk; i++) {
        SkLook *L = &s->look[i];
        double *G = s->G[L->node], R[9], d[3] = {L->at[0] - o->pos[0], L->at[1] - o->pos[1], L->at[2] - o->m3->z}, m[3],
               f[3], ax[3];
        const double sc[3] = {o->scale[0], o->scale[1], o->m3->sz};
        rotMat(o->m3->rot, R);
        mvRT(R, d, m);
        for (int q = 0; q < 3; q++) m[q] = (sc[q] ? m[q] / sc[q] : m[q]) - G[12 + q];
        for (int r = 0; r < 3; r++) f[r] = G[r] * L->f[0] + G[4 + r] * L->f[1] + G[8 + r] * L->f[2];
        double lm = sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]), lf = sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (lm < 1e-9 || lf < 1e-9) continue;
        for (int q = 0; q < 3; q++) {
            m[q] /= lm;
            f[q] /= lf;
        }
        double c = m[0] * f[0] + m[1] * f[1] + m[2] * f[2];
        ax[0] = f[1] * m[2] - f[2] * m[1];
        ax[1] = f[2] * m[0] - f[0] * m[2];
        ax[2] = f[0] * m[1] - f[1] * m[0];
        double la = sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
        if (la < 1e-9) {
            if (c > 0) continue;
            ax[0] = 0;
            ax[1] = 1;
            ax[2] = 0;
            la = 1;
        }
        for (int q = 0; q < 3; q++) ax[q] /= la;
        double th = acos(fmax(-1, fmin(1, c))), mx = 80 * D2R;
        if (th > mx) th = mx;
        double cs = cos(th), sn = sin(th), k = 1 - cs;
        double Q[9] = {cs + ax[0] * ax[0] * k,         ax[0] * ax[1] * k - ax[2] * sn, ax[0] * ax[2] * k + ax[1] * sn,
                       ax[1] * ax[0] * k + ax[2] * sn, cs + ax[1] * ax[1] * k,         ax[1] * ax[2] * k - ax[0] * sn,
                       ax[2] * ax[0] * k - ax[1] * sn, ax[2] * ax[1] * k + ax[0] * sn, cs + ax[2] * ax[2] * k};
        double pv[3] = {G[12], G[13], G[14]};
        for (int z = 0; z < S->nn; z++) {
            int j = S->ord[z], a = j;
            while (a >= 0 && a != L->node) a = S->n[a].par;
            if (a < 0) continue;
            double *H = s->G[j];
            for (int col = 0; col < 4; col++) {
                double v[3] = {H[col * 4], H[col * 4 + 1], H[col * 4 + 2]}, w[3];
                if (col == 3)
                    for (int q = 0; q < 3; q++) v[q] -= pv[q];
                mvR(Q, v, w);
                for (int q = 0; q < 3; q++) H[col * 4 + q] = w[q] + (col == 3 ? pv[q] : 0);
            }
        }
    }
    sk_pal(S, (const double(*)[16])s->G, A->pal);
    A->cm.rad = sk_rad(S, (const float(*)[12])A->pal);
    A->gen++;
    s->dirty = 0;
    s->edt = 0;
}

int gfx_sk_joints(const SkAnim *A, float *out) {
    const SkSt *s = A->st;
    int n = A->md->sk->nn;
    if (out)
        for (int i = 0; i < n; i++)
            for (int q = 0; q < 3; q++) out[i * 3 + q] = (float)s->G[i][12 + q];
    return n;
}

Model3 *gfx_sk_model(SkAnim *A, int verts) {
    if (!verts || A->cgen == A->gen) return &A->cm;
    const Model3 *B = A->md->sk->bind;
    Model3 *c = &A->cm;
    if (!c->v) {
        c->v = jb_alloc(sizeof *c->v * (B->nv ? B->nv : 1));
        c->p = jb_alloc(sizeof(Part3) * (B->np ? B->np : 1));
        memcpy(c->p, B->p, sizeof(Part3) * B->np);
        for (int p = 0; p < B->np; p++) {
            size_t n = sizeof(float) * 9 * (B->p[p].ntri ? B->p[p].ntri : 1);
            if (B->p[p].nrm) c->p[p].nrm = jb_alloc(n);
            if (B->p[p].fnrm) c->p[p].fnrm = B->p[p].fnrm == B->p[p].nrm ? c->p[p].nrm : jb_alloc(n);
        }
    }
    sk_skin(A->md->sk, (const float(*)[12])A->pal, c);
    c->bbN = 0;
    c->bbV = NULL;
    free(c->vn);
    c->vn = NULL;
    A->cgen = A->gen;
    return c;
}

static SkAnim *skGet(Obj *o, Node *c) {
    M3 *m = o->m3;
    if (SKA(m)) return m->sa;
    if (!m->model || !m->model->sk)
        RT(c,
           "'%s' 의 모델에는 뼈나 동작이 없습니다 — 뼈 · 애니메이션이 든 .glb · .gltf 를 oje.setModel 로 놓은 것만 됩니다%s",
           o->id, m->base ? " (oje.setSmooth 의 세분화를 쓴 모델은 안 됩니다)" : "");
    saFree(m->sa);
    Skel *S = m->model->sk;
    sk_bind(m->model);
    SkAnim *A = jb_calloc(sizeof *A);
    SkSt *s = A->st = jb_calloc(sizeof *s);
    A->md = m->model;
    A->cm.name = m->model->name;
    A->cm.nv = m->model->nv;
    A->cm.np = m->model->np;
    A->pal = jb_alloc(sizeof *A->pal * S->np);
    A->cm.v = NULL;
    A->cm.p = NULL;
    s->cur.clip = s->prev.clip = -1;
    s->speed = 1;
    s->last = perf_now();
    s->pose = jb_alloc(sizeof *s->pose * S->nn);
    s->tmp = jb_alloc(sizeof *s->tmp * S->nn);
    s->snap = jb_alloc(sizeof *s->snap * S->nn);
    s->G = jb_alloc(sizeof *s->G * S->nn);
    m->sa = A;
    skList(o->id);
    skEval(o);
    gfx_sk_model(A, 1);
    rd_grid_dirty();
    return A;
}

static SkAnim *saDup(const SkAnim *A) { /* cloneObj — 동작 · 시각 · 겨누기까지 같은 자세로 */
    const SkSt *a = A->st;
    const Skel *S = A->md->sk;
    SkAnim *B = jb_calloc(sizeof *B);
    SkSt *s = B->st = jb_alloc(sizeof *s);
    *s = *a;
    s->kf = NULL;
    s->nkf = 0;
    B->md = A->md;
    B->cm.name = A->cm.name;
    B->cm.nv = A->cm.nv;
    B->cm.np = A->cm.np;
    B->cm.rad = A->cm.rad;
    B->pal = jb_alloc(sizeof *B->pal * S->np);
    memcpy(B->pal, A->pal, sizeof *B->pal * S->np);
    B->gen = 1;
    size_t n = sizeof(double) * 10 * S->nn;
    s->pose = jb_alloc(n);
    memcpy(s->pose, a->pose, n);
    s->snap = jb_alloc(n);
    memcpy(s->snap, a->snap, n);
    s->tmp = jb_alloc(n);
    s->G = jb_alloc(sizeof *s->G * S->nn);
    memcpy(s->G, a->G, sizeof *s->G * S->nn);
    for (int i = 0; i < s->nl; i++) {
        s->lay[i].mask = jb_alloc(S->nn);
        memcpy(s->lay[i].mask, a->lay[i].mask, S->nn);
    }
    gfx_sk_model(B, 1);
    return B;
}

static void skNames(const Skel *S, int bones, char *b, size_t cap) {
    b[0] = 0;
    int n = bones ? S->nn : S->nc;
    for (int i = 0; i < n; i++) {
        const char *x = bones ? S->n[i].name : S->c[i].name;
        if (strlen(b) + strlen(x) + 12 > cap) {
            strcat(b, " …");
            break;
        }
        if (i) strcat(b, ", ");
        strcat(b, x);
    }
    if (!n) strcpy(b, "없음");
}

static int skFind(const Skel *S, int bones, const char *nm, Node *a) {
    int n = bones ? S->nn : S->nc;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < n; i++) {
            const char *x = bones ? S->n[i].name : S->c[i].name;
            if (pass ? !strcasecmp(x, nm) : !strcmp(x, nm)) return i;
        }
    char b[700];
    skNames(S, bones, b, sizeof b);
    RT(a, bones ? "'%s' 라는 뼈가 없습니다 (있는 뼈: %s)" : "'%s' 라는 동작이 없습니다 (있는 동작: %s)", nm, b);
    return -1;
}

/* ---- KefRame 과 잇는 곳: 파트 "모델.뼈" ---- */
static Obj *skPart(const char *pid, int *node) { /* 뼈가 있는 모델과 그 마디 (없으면 NULL) */
    const char *d = strrchr(pid, '.');
    if (!d || d == pid) return NULL;
    char b[256];
    size_t n = (size_t)(d - pid);
    if (n >= sizeof b) return NULL;
    memcpy(b, pid, n);
    b[n] = 0;
    Obj *o = obj_get(jb_in(b));
    if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->model || !o->m3->model->sk) return NULL;
    const Skel *S = o->m3->model->sk;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < S->nn; i++)
            if (pass ? !strcasecmp(S->n[i].name, d + 1) : !strcmp(S->n[i].name, d + 1)) {
                *node = i;
                return o;
            }
    *node = -1;
    return o;
}

static void skKefClear(Obj *o) {
    SkAnim *A = o && o->kind == OK_M3D && o->m3 ? SKA(o->m3) : NULL;
    SkSt *s = A ? A->st : NULL;
    if (!s || !s->nkf) return;
    for (int i = 0; i < A->md->sk->nn; i++) s->kf[i].on = 0;
    s->nkf = 0;
    s->dirty = 1;
    redraw();
}

static SkAnim *skGet(Obj *o, Node *c);

static void skKefSet(Obj *o, int node, const double *R, const double *t, const double *sc, const double *ik) {
    SkAnim *A = skGet(o, NULL);
    SkSt *s = A->st;
    if (!s->kf) s->kf = jb_calloc(sizeof *s->kf * A->md->sk->nn);
    SkKef *K = &s->kf[node];
    if (!K->on) s->nkf++;
    K->on = 1;
    memcpy(K->R, R, sizeof K->R);
    memcpy(K->t, t, sizeof K->t);
    memcpy(K->s, sc, sizeof K->s);
    K->ik = ik != NULL;
    if (ik) memcpy(K->at, ik, sizeof K->at);
    s->dirty = 1;
}

static int skAdv(SkPlay *p, double dur, double dt) { /* 시각을 흘림 — 끝에 닿았으면 1 (되풀이면 늘 0) */
    p->t += dt;
    if (dur <= 0) {
        p->t = 0;
        return !p->loop;
    }
    if (p->loop) {
        p->t = fmod(p->t, dur);
        if (p->t < 0) p->t += dur;
        return 0;
    }
    if (p->t >= dur) {
        p->t = dur;
        return dt >= 0;
    }
    if (p->t <= 0) {
        p->t = 0;
        return dt < 0;
    }
    return 0;
}

static void skKid(SkBone *b, Obj *o, Obj *k) { /* 뼈의 자리 · 돌림을 세계로 → 붙은 물체 */
    const double *G = ((SkSt *)o->m3->sa->st)->G[b->node];
    double sc[3] = {o->scale[0], o->scale[1], o->m3->sz}, R[9], B[9], W[9], F[9], l[3], p[3], e[3], rot[3];
    rotMat(o->m3->rot, R);
    for (int c = 0; c < 3; c++) {
        double v[3] = {G[c * 4] * sc[0], G[c * 4 + 1] * sc[1], G[c * 4 + 2] * sc[2]},
               n = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        for (int r = 0; r < 3; r++) B[r * 3 + c] = n > 1e-12 ? v[r] / n : r == c;
    }
    m9mul(R, B, W);
    m9mul(W, b->R, F);
    for (int q = 0; q < 3; q++) l[q] = G[12 + q] * sc[q];
    mvR(R, l, p);
    mvR(W, b->off, e);
    p[0] += o->pos[0] + e[0];
    p[1] += o->pos[1] + e[1];
    p[2] += o->m3->z + e[2];
    rotEul(F, rot);
    if (p[0] != k->pos[0] || p[1] != k->pos[1] || p[2] != k->m3->z) m3Set(k, 0, p);
    if (memcmp(rot, k->m3->rot, sizeof rot)) m3Set(k, 1, rot);
}

static void skUnbone(const char *kid) {
    for (int i = 0; i < nSKB; i++)
        if (SKB[i].kid == kid) {
            SKB[i] = SKB[--nSKB];
            i--;
        }
}

static void skTick(void) {
    if (!nSKL) return;
    double now = perf_now();
    for (int i = 0; i < nSKL; i++) {
        Obj *o = obj_get(SKL[i]);
        SkAnim *A = o && o->kind == OK_M3D && o->m3 ? SKA(o->m3) : NULL;
        if (!A) {
            SKL[i--] = SKL[--nSKL];
            continue;
        }
        SkSt *s = A->st;
        const Skel *S = A->md->sk;
        double dt = (now - s->last) / 1000, sd = dt * s->speed;
        s->last = now;
        int ch = skIkStep(s, dt > 0 ? dt * 1000 : 0) || s->dirty || s->nk;
        if (s->play && dt > 0) {
            if (s->cur.clip >= 0 && !s->hold && (!s->end || s->cur.loop)) {
                s->end = skAdv(&s->cur, S->c[s->cur.clip].dur, sd);
                ch = 1;
            }
            if (s->mix) {
                s->el += dt * 1000;
                ch = 1;
                if (s->mix == 1) skAdv(&s->prev, S->c[s->prev.clip].dur, sd);
                if (s->el >= s->ms) s->mix = 0;
            }
            for (int k = 0; k < s->nl; k++) {
                SkLay *L = &s->lay[k];
                SkPlay p = {L->clip, 1, L->t};
                skAdv(&p, S->c[L->clip].dur, sd);
                L->t = p.t;
                ch = 1;
                L->el += dt * 1000;
                double u = L->ms > 0 ? fmin(1, L->el / L->ms) : 1;
                L->w = L->w0 + (L->w1 - L->w0) * u;
                if (u >= 1 && L->w1 <= 0) {
                    free(L->mask);
                    s->lay[k--] = s->lay[--s->nl];
                }
            }
        }
        if (ch) {
            skEval(o);
            redraw();
        }
    }
    for (int i = 0; i < nSKB; i++) {
        SkBone *b = &SKB[i];
        Obj *o = obj_get(b->par), *k = obj_get(b->kid);
        if (!o || !k || o->kind != OK_M3D || k->kind != OK_M3D || !SKA(o->m3)) {
            SKB[i--] = SKB[--nSKB];
            continue;
        }
        skKid(b, o, k);
    }
}

static Obj *skObj(Node *c, Env *env) {
    Obj *o = objOf(idArg(c, 0, env), c);
    if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
    if (o->kind != OK_M3D) RT(c, "'%s' 은(는) 3D 모델이 아닙니다 (oje.setModel 로 놓은 것만)", o->id);
    return o;
}

static double skMs(Node *c, Env *env) {
    double ms = c->forExpr ? numArg(c->forExpr, env) : 0;
    if (!(ms >= 0)) RT(c->forExpr, "섞는 시간은 0 이상이어야 합니다");
    return ms;
}

static int skCmd(Node *c, Env *env, const char *n) {
    if (ikCmd(c, env, n)) return 1;
    if (IS("playModelAnim")) { /* ("id", "동작", 되풀이) for ms — 앞 동작에서 ms 동안 섞어 넘어감 */
        Obj *o = skObj(c, env);
        SkAnim *A = skGet(o, c);
        SkSt *s = A->st;
        const Skel *S = A->md->sk;
        char *nm = strArg(c->args.v[1], env);
        int cl = *nm ? skFind(S, 0, nm, c->args.v[1]) : -1;
        free(nm); /* "" = 기본 자세로 */
        int loop = evn(c->args.v[2], env) != 0;
        double ms = skMs(c, env);
        if (ms > 0) {
            if (s->mix || !s->play || s->cur.clip < 0) {
                memcpy(s->snap, s->pose, sizeof *s->snap * S->nn);
                s->mix = 2;
            } else {
                s->prev = s->cur;
                s->mix = 1;
            }
            s->el = 0;
            s->ms = ms;
        } else s->mix = 0;
        s->cur.clip = cl;
        s->cur.loop = loop;
        s->cur.t = cl >= 0 && s->speed < 0 ? S->c[cl].dur : 0;
        s->play = 1;
        s->hold = s->end = 0;
        s->last = perf_now();
        skEval(o);
        redraw();
        return 1;
    }
    if (IS("stopModelAnim")) {
        Obj *o = skObj(c, env);
        SkAnim *A = SKA(o->m3);
        if (A) {
            SkSt *s = A->st;
            s->play = 0;
            s->hold = 1;
            s->end = 0;
        }
        return 1;
    }
    if (IS("setModelAnimSpeed")) {
        Obj *o = skObj(c, env);
        double v = numArg(c->args.v[1], env);
        if (!(v >= -100 && v <= 100)) RT(c->args.v[1], "빠르기는 -100 ~ 100 입니다 (1 = 그대로 · 음수 = 거꾸로)");
        SkSt *s = skGet(o, c)->st;
        s->speed = v;
        s->end = 0;
        return 1;
    }
    if (IS("setAnimLayer")) { /* ("id", "뼈", "동작") for ms — 그 뼈와 아래 뼈만 다른 동작 · "" = 그만 */
        Obj *o = skObj(c, env);
        SkAnim *A = skGet(o, c);
        SkSt *s = A->st;
        const Skel *S = A->md->sk;
        char *bn = strArg(c->args.v[1], env), *nm = strArg(c->args.v[2], env);
        int b = skFind(S, 1, bn, c->args.v[1]), cl = *nm ? skFind(S, 0, nm, c->args.v[2]) : -1;
        free(bn);
        free(nm);
        double ms = skMs(c, env);
        int k = 0;
        while (k < s->nl && s->lay[k].node != b) k++;
        if (cl < 0) {
            if (k < s->nl) {
                SkLay *L = &s->lay[k];
                if (ms > 0) {
                    L->w0 = L->w;
                    L->w1 = 0;
                    L->el = 0;
                    L->ms = ms;
                } else {
                    free(L->mask);
                    s->lay[k] = s->lay[--s->nl];
                }
            }
            s->dirty = 1;
            return 1;
        }
        if (k == s->nl) {
            if (s->nl == 4)
                RT(c, "부분 재생은 모델마다 4 곳까지입니다 (setAnimLayer(\"%s\", \"뼈\", \"\") 로 하나를 끄세요)",
                   o->id);
            SkLay *L = &s->lay[s->nl++];
            memset(L, 0, sizeof *L);
            L->node = b;
            L->mask = jb_calloc(S->nn);
            for (int j = 0; j < S->nn; j++) {
                int a = j;
                while (a >= 0 && a != b) a = S->n[a].par;
                L->mask[j] = a == b;
            }
        }
        SkLay *L = &s->lay[k];
        L->clip = cl;
        L->t = 0;
        L->w0 = ms > 0 ? L->w : 1;
        L->w1 = 1;
        L->el = 0;
        L->ms = ms;
        if (ms <= 0) L->w = 1;
        if (!s->play) {
            s->play = 1;
            s->last = perf_now();
        }
        s->dirty = 1;
        redraw();
        return 1;
    }
    if (IS("setBoneLook")) { /* ("id", "뼈", [x, y, z]) · 두 값이면 그만 */
        Obj *o = skObj(c, env);
        SkAnim *A = skGet(o, c);
        SkSt *s = A->st;
        const Skel *S = A->md->sk;
        char *bn = strArg(c->args.v[1], env);
        int b = skFind(S, 1, bn, c->args.v[1]);
        free(bn);
        int k = 0;
        while (k < s->nk && s->look[k].node != b) k++;
        if (c->args.n == 2) {
            if (k < s->nk) s->look[k] = s->look[--s->nk];
            s->dirty = 1;
            return 1;
        }
        double at[3];
        mat13(c->args.v[2], env, at);
        if (k == s->nk) {
            if (s->nk == 4)
                RT(c, "겨누는 뼈는 모델마다 4 개까지입니다 (oje.setBoneLook(\"%s\", \"뼈\") 로 하나를 끄세요)", o->id);
            s->nk++;
        }
        SkLook *L = &s->look[k];
        L->node = b;
        memcpy(L->at, at, sizeof at);
        const double *G = S->rg[b];
        for (int q = 0; q < 3; q++) {
            double n = sqrt(G[q * 4] * G[q * 4] + G[q * 4 + 1] * G[q * 4 + 1] + G[q * 4 + 2] * G[q * 4 + 2]);
            L->f[q] = n > 1e-12 ? G[q * 4 + 2] / (n * n) : 0;
        }
        s->dirty = 1;
        redraw();
        return 1;
    }
    if (IS("setBoneChild")) { /* ("id", "뼈") as ("물체") — 물체의 지금 자리 · 돌림 = 뼈에서 떨어진 만큼 */
        char *a = strArg(c->relChild, env);
        Obj *k = objOf(rid(a), c->relChild);
        free(a);
        if (k->kind != OK_M3D || !k->m3) RT(c->relChild, "'%s' 은(는) 3D 모델이 아닙니다", k->id);
        Obj *o = skObj(c, env);
        if (o == k) RT(c, "자기 자신의 뼈에는 붙일 수 없습니다");
        SkAnim *A = skGet(o, c);
        char *bn = strArg(c->args.v[1], env);
        int b = skFind(A->md->sk, 1, bn, c->args.v[1]);
        free(bn);
        {
            const char *q = o->id;
            for (int z = 0; z < 64 && q; z++) {
                const char *up = NULL;
                for (int i = 0; i < nSKB; i++)
                    if (SKB[i].kid == q) up = SKB[i].par;
                if (up == k->id) RT(c, "'%s' 은(는) 이미 '%s' 의 뼈에 붙어 있습니다 (순환)", o->id, k->id);
                q = up;
            }
        }
        /* 다른 뼈로 옮겨 붙이면 떨어진 만큼은 그대로 */
        double off[3] = {k->pos[0], k->pos[1], k->m3->z}, R[9];
        rotMat(k->m3->rot, R);
        for (int i = 0; i < nSKB; i++)
            if (SKB[i].kid == k->id) {
                memcpy(off, SKB[i].off, sizeof off);
                memcpy(R, SKB[i].R, sizeof R);
            }
        skUnbone(k->id);
        if (k->parent) {
            IdSet *ks = setOf(&kids, k->parent, 0);
            if (ks) is_del(ks, k->id);
            k->parent = NULL;
        }
        SKB = jb_realloc(SKB, sizeof(SkBone) * (nSKB + 1));
        SkBone *B = &SKB[nSKB++];
        B->par = o->id;
        B->kid = k->id;
        B->node = b;
        memcpy(B->off, off, sizeof off);
        memcpy(B->R, R, sizeof R);
        skKid(B, o, k);
        redraw();
        return 1;
    }
    return 0;
}

static const char *skAnimName(Obj *o) {
    SkAnim *A = o->m3 ? SKA(o->m3) : NULL;
    SkSt *s = A ? A->st : NULL;
    return s && s->play && !s->hold && s->cur.clip >= 0 ? A->md->sk->c[s->cur.clip].name : "";
}

static int skAnimEnd(Obj *o) {
    SkAnim *A = o->m3 ? SKA(o->m3) : NULL;
    SkSt *s = A ? A->st : NULL;
    return s && s->play && s->end;
}
