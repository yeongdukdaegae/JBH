/* ml_kef.h — KefRame 키프레임 값 · 뼈
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= KefRame (키프레임 · 경로 · 애니메이션 — 코드에서 읽어 보여 주기만 · 0.9.8) =================
 *   포인트 (dis.setPoint · oje.setPoint) · setKeyFrame · setObjKef (경로) · setMiddlePoint · setCurve · setAnim ·
 *     setPoint (ms) · setPointMovement · setBone · setVector
 *   경로 = 초록 선 · 키프레임 = 큰 점 (오른쪽 「키프레임」 칸) · 아래 애니메이팅 칸 = 오브젝트 → 애니메이션 → 시간
 *     동기 타임라인 (재생 · 끌기 = 그 시각 자세 미리 보기) */
typedef struct {
    char id[64];
    double p[3];
    int kf;
} KPt;

typedef struct {
    char id[64], obj[64];
    int nk;
    char kf[32][64];
} KRt;

typedef struct {
    char a[64], b[64], c[64];
    double n;
} KCv;

typedef struct {
    char a[64], b[64], m[64];
} KMd;

typedef struct {
    char part[96], p1[64], p2[64], axis[64];
    int ty, ease;
    double a[3], b[3], ang;
} KTr;

/* clean = kef.setClearMotion (코드로 내보낼 때 그대로) */
typedef struct {
    char id[64], owner[64];
    int np, nt, clean;
    char pid[32][64];
    double pms[32];
    KTr tr[64];
} KAn;

typedef struct {
    char a[96], b[96];
    double k;
} KBn;

typedef struct {
    char id[64];
    double v[3];
} KVc;

static KPt KPT[256];
static int NKPT;
static KRt *KRT_;
static int NKRT;
static KCv KCV_[64];
static int NKCV;
static KMd KMD_[64];
static int NKMD;
static KAn *KAN_; /* 애니메이션 16 · 경로 32: 처음 만들 때 잡음 (DLL 을 불러오기만 해도 잡히던 470 KB) */
static int NKAN;
static KBn KBN_[64];
static int NKBN;
static KVc KVC[32];
static int NKVC;
/* 고른 애니메이션 · 오브젝트 (주인) · 키프레임 · 재생 중 · 지금 시각 (ms) */
static int KSELA = -1, KSELO = -1, KSELP = -1, KPLAY;
static double KTIME;

typedef struct {
    int t, nv, nl;
    double v[3];
    char s[96];
    char L[32][64];
} KArg; /* t: 0 수 · 1 글 · 2 [수] · 3 ["글", …] · 4 낱말 (true …) */

static const char *kArg(const char *p, KArg *a) {
    p = skipWs(p);
    memset(a, 0, sizeof *a);
    if (*p == '"') {
        p++;
        int k = 0;
        while (*p && *p != '"') {
            if (k < 95) a->s[k++] = *p;
            p++;
        }
        if (*p) p++;
        a->t = 1;
        return p;
    }
    if (*p == '[') {
        p = skipWs(p + 1);
        if (*p == '"') {
            a->t = 3;
            while (*p == '"') {
                p++;
                int k = 0;
                while (*p && *p != '"') {
                    if (k < 63 && a->nl < 32) a->L[a->nl][k++] = *p;
                    p++;
                }
                if (*p) p++;
                if (a->nl < 32) a->nl++;
                p = skipWs(p);
                if (*p == ',') p = skipWs(p + 1);
            }
            if (*p == ']') p++;
            return p;
        }
        a->t = 2;
        while (*p && *p != ']') {
            char *e;
            double d = strtod(p, &e);
            if (e == p) {
                p++;
                continue;
            }
            if (a->nv < 3) a->v[a->nv++] = d;
            p = skipWs(e);
            if (*p == ',') p = skipWs(p + 1);
        }
        if (*p == ']') p++;
        return p;
    }
    char *e;
    a->v[0] = strtod(p, &e);
    if (e != p) {
        a->t = 0;
        return e;
    }
    int k = 0;
    while (*p && *p != ',' && *p != ')') {
        if (k < 95 && *p != ' ') a->s[k++] = *p;
        p++;
    }
    a->t = 4;
    return p;
}

static int kArgs(const char *p, KArg *A, int max) {
    int n = 0;
    for (;;) {
        p = skipWs(p);
        if (*p == ')' || !*p) break;
        KArg t;
        p = kArg(p, n < max ? &A[n] : &t);
        if (n < max) n++;
        p = skipWs(p);
        if (*p == ',') p++;
        else if (*p != ')') {
            if (!*p) break;
            p++;
        }
    }
    return n;
}

static KPt *kPtOf(const char *id) {
    for (int i = 0; i < NKPT; i++)
        if (!strcmp(KPT[i].id, id)) return &KPT[i];
    return NULL;
}

static KAn *kAnOf(const char *id) {
    for (int i = 0; i < NKAN; i++)
        if (!strcmp(KAN_[i].id, id)) return &KAN_[i];
    return NULL;
}

static double kAnMs(const KAn *A, const char *p) {
    for (int i = 0; i < A->np; i++)
        if (!strcmp(A->pid[i], p)) return A->pms[i];
    return NAN;
}

static double kAnMax(const KAn *A) {
    double m = 0;
    for (int i = 0; i < A->np; i++)
        if (A->pms[i] > m) m = A->pms[i];
    return m;
}

static void kBoneLine(int reset, const char *a, const char *b, double k) {
    if (reset) {
        NKPT = NKRT = NKCV = NKMD = NKAN = NKBN = NKVC = 0;
        KSELA = KSELO = KSELP = -1;
        KPLAY = 0;
        KTIME = 0;
        return;
    }
    if (NKBN < 64) {
        KBn *B = &KBN_[NKBN++];
        snprintf(B->a, 96, "%s", a);
        snprintf(B->b, 96, "%s", b);
        B->k = k;
    }
}

static void kefParse(const char *src) {
    NKPT = NKRT = NKCV = NKMD = NKAN = NKBN = NKVC = 0;
    KSELA = KSELO = KSELP = -1;
    KPLAY = 0;
    KTIME = 0;
    if (!strstr(src, "setKeyFrame") && !strstr(src, "setAnim") && !strstr(src, ".setPoint(") &&
        !strstr(src, ".setBone("))
        return;
    for (const char *ln = src; ln && *ln;) {
        const char *e = strchr(ln, '\n');
        size_t L = e ? (size_t)(e - ln + 1) : strlen(ln);
        char *b = malloc(L + 1);
        memcpy(b, ln, L);
        b[L] = 0;
        ln = e ? e + 1 : NULL;
        {
            int inq = 0;
            for (char *q = b; *q; q++) {
                if (*q == '"') inq = !inq;
                else if (!inq && q[0] == '/' && q[1] == '/') {
                    *q = 0;
                    break;
                }
            }
        }
        static const char *W[] = {".setPoint(",  ".setKeyFrame(",    ".setObjKef(",        ".setMiddlePoint(",
                                  ".setCurve(",  ".setAnim(",        ".setPointMovement(", ".setBone(",
                                  ".setVector(", ".setClearMotion(", ".offClearMotion("};
        for (int w = 0; w < 11; w++) {
            char *q = strstr(b, W[w]);
            if (!q) continue;
            KArg A[8];
            int n = kArgs(q + strlen(W[w]), A, 8);
            if (w == 0 && n == 2) {
                int s = A[0].t == 1 ? 0 : 1, v = 1 - s;
                if (A[s].t == 1 && A[v].t == 2 && NKPT < 256) {
                    KPt *P = kPtOf(A[s].s);
                    if (!P) {
                        P = &KPT[NKPT++];
                        memset(P, 0, sizeof *P);
                        snprintf(P->id, 64, "%s", A[s].s);
                    }
                    memcpy(P->p, A[v].v, sizeof P->p);
                }
            } else if (w == 0 && n == 3 && A[0].t == 1 && A[1].t == 1 && A[2].t == 0) {
                KAn *An = kAnOf(A[1].s);
                if (An && An->np < 32) {
                    snprintf(An->pid[An->np], 64, "%s", A[0].s);
                    An->pms[An->np++] = A[2].v[0];
                }
            } else if (w == 1 && n == 1 && A[0].t == 1) {
                KPt *P = kPtOf(A[0].s);
                if (P) P->kf = 1;
            } else if (w == 2 && n == 3 && A[0].t == 3 && NKRT < 32 && (KRT_ || (KRT_ = calloc(32, sizeof *KRT_)))) {
                KRt *R = &KRT_[NKRT++];
                memset(R, 0, sizeof *R);
                snprintf(R->obj, 64, "%s", A[1].s);
                snprintf(R->id, 64, "%s", A[2].s);
                R->nk = A[0].nl;
                for (int k = 0; k < A[0].nl; k++) snprintf(R->kf[k], 64, "%s", A[0].L[k]);
            } else if (w == 3 && n == 3 && A[0].t == 3 && A[0].nl == 2 && A[1].t == 2 && NKMD < 64 && NKPT < 256) {
                KMd *M = &KMD_[NKMD++];
                snprintf(M->a, 64, "%s", A[0].L[0]);
                snprintf(M->b, 64, "%s", A[0].L[1]);
                snprintf(M->m, 64, "%s", A[2].s);
                KPt *P = kPtOf(A[2].s);
                if (!P) {
                    P = &KPT[NKPT++];
                    memset(P, 0, sizeof *P);
                    snprintf(P->id, 64, "%s", A[2].s);
                }
                memcpy(P->p, A[1].v, sizeof P->p);
                P->kf = 1;
            } else if (w == 4 && n == 2 && A[0].t == 3 && A[0].nl == 3 && NKCV < 64) {
                KCv *C = &KCV_[NKCV++];
                snprintf(C->a, 64, "%s", A[0].L[0]);
                snprintf(C->b, 64, "%s", A[0].L[1]);
                snprintf(C->c, 64, "%s", A[0].L[2]);
                C->n = A[1].v[0];
            } else if (w == 5 && n == 2 && A[0].t == 1 && A[1].t == 1 && !kAnOf(A[1].s) && NKAN < 16 &&
                       (KAN_ || (KAN_ = calloc(16, sizeof *KAN_)))) {
                KAn *An = &KAN_[NKAN++];
                memset(An, 0, sizeof *An);
                snprintf(An->id, 64, "%s", A[1].s);
                snprintf(An->owner, 64, "%s", A[0].s);
            } else if (w == 6 && n >= 6 && A[0].t == 1 && A[1].t == 3 && A[1].nl == 2) {
                KAn *An = NULL;
                for (int i = NKAN - 1; i >= 0 && !An; i--)
                    if (!isnan(kAnMs(&KAN_[i], A[1].L[0])) && !isnan(kAnMs(&KAN_[i], A[1].L[1]))) An = &KAN_[i];
                if (An && An->nt < 64) {
                    KTr *T = &An->tr[An->nt++];
                    memset(T, 0, sizeof *T);
                    snprintf(T->part, 96, "%s", A[0].s);
                    snprintf(T->p1, 64, "%s", A[1].L[0]);
                    snprintf(T->p2, 64, "%s", A[1].L[1]);
                    T->ty = (int)A[2].v[0];
                    if (T->ty == 2 && n >= 7) {
                        snprintf(T->axis, 64, "%s", A[3].s);
                        T->ang = A[4].v[0];
                        if (A[5].t == 4 && !strcmp(A[5].s, "true")) T->ang *= 180 / M_PI;
                        T->ease = (int)A[6].v[0];
                    } else {
                        memcpy(T->a, A[3].v, sizeof T->a);
                        memcpy(T->b, A[4].v, sizeof T->b);
                        T->ease = (int)A[5].v[0];
                        if (T->ty == 3 && DIM2) T->a[2] = T->b[2] = 1;
                    }
                }
            } else if (w == 7 && n >= 2 && A[0].t == 1 && A[1].t == 1 && NKBN < 64) {
                KBn *B = &KBN_[NKBN++];
                snprintf(B->a, 96, "%s", A[0].s);
                snprintf(B->b, 96, "%s", A[1].s);
                B->k = n >= 3 && A[2].t == 0 ? A[2].v[0] : 1;
            } else if (w >= 9 && n == 1 && A[0].t == 1) {
                KAn *An = kAnOf(A[0].s);
                if (An) An->clean = w == 9;
            } else if (w == 8 && n == 2 && A[0].t == 2 && A[1].t == 1 && NKVC < 32) {
                KVc *V = &KVC[NKVC++];
                snprintf(V->id, 64, "%s", A[1].s);
                memcpy(V->v, A[0].v, sizeof V->v);
            }
            break;
        }
        free(b);
    }
    if (NKAN) {
        KSELA = 0;
        KSELO = 0;
    }
}

/* ---- 경로 (실행기 gfx.c 의 kPath 와 같은 셈: 꺾은선 · setMiddlePoint · setCurve (1 = 원호 · 그 밖 = y = A + B(x −
 * C)ⁿ)) ---- */
static void kc3(const double *a, const double *b, double *o) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

static double kd3(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static double kPw(double d, double n) {
    if (n == floor(n)) return pow(d, n);
    return d > 0 ? pow(d, n) : NAN;
}

static double kFitR(const double *xs, const double *ys, double n, double C) {
    double fa = kPw(xs[0] - C, n), fb = kPw(xs[1] - C, n), fc = kPw(xs[2] - C, n),
           r = (ys[1] - ys[0]) * (fc - fa) - (ys[2] - ys[0]) * (fb - fa), sc = fabs(fc - fa) + fabs(fb - fa);
    return isfinite(r) && sc > 0 ? r / sc : NAN;
}

static int kFit(const double *xs, const double *ys, double n, double *A, double *B, double *Cc) {
    double lo = fmin(xs[0], fmin(xs[1], xs[2])), hi = fmax(xs[0], fmax(xs[1], xs[2])), sp = hi - lo;
    if (sp < 1e-9) return 0;
    double cmin = lo - 60 * sp, cmax = n == floor(n) ? hi + 60 * sp : lo - 1e-9 * sp, best = 1e300, pc = 0, pr = NAN;
    int N = 3000, ok = 0;
    for (int i = 0; i <= N; i++) {
        double C = cmin + (cmax - cmin) * i / N,
               r = (n < 0 && C > lo - 1e-9 && C < hi + 1e-9) ? NAN : kFitR(xs, ys, n, C);
        if (isfinite(r) && isfinite(pr) && ((r <= 0) != (pr <= 0))) {
            double l = pc, h = C, rl = pr;
            for (int it = 0; it < 70; it++) {
                double m = (l + h) / 2, rm = kFitR(xs, ys, n, m);
                if (!isfinite(rm)) break;
                if ((rm <= 0) == (rl <= 0)) {
                    l = m;
                    rl = rm;
                } else h = m;
            }
            double m = (l + h) / 2, fa = kPw(xs[0] - m, n), fb = kPw(xs[1] - m, n), fc = kPw(xs[2] - m, n),
                   b = fabs(fc - fa) > fabs(fb - fa) ? (ys[2] - ys[0]) / (fc - fa) : (ys[1] - ys[0]) / (fb - fa),
                   a = ys[0] - b * fa;
            double err = fabs(a + b * fb - ys[1]) + fabs(a + b * fc - ys[2]);
            if (isfinite(err) && err < best && err < 1e-6 * (1 + sp + fabs(ys[1]) + fabs(ys[2]))) {
                best = err;
                *A = a;
                *B = b;
                *Cc = m;
                ok = 1;
            }
        }
        pc = C;
        pr = r;
    }
    return ok;
}

/* a 다음부터 c 까지 (48 점) · 0 = 곧은 선 */
static int kCurve(const double *a, const double *b, const double *c, double n, double (*out)[3]) {
    const int H_ = 24;
    int k = 0;
    double ab[3], ac[3], nrm[3];
    for (int q = 0; q < 3; q++) {
        ab[q] = b[q] - a[q];
        ac[q] = c[q] - a[q];
    }
    kc3(ab, ac, nrm);
    double nl = sqrt(kd3(nrm, nrm));
    if (nl < 1e-9) return 0;
    for (int q = 0; q < 3; q++) nrm[q] /= nl;
    if (n == 1) {
        double ab2 = kd3(ab, ab), ac2 = kd3(ac, ac), u[3], w[3], cc[3], x1[3], x2[3];
        kc3(nrm, ab, x1);
        kc3(ac, nrm, x2);
        for (int q = 0; q < 3; q++) cc[q] = (ac2 * x1[q] + ab2 * x2[q]) / (2 * nl);
        double R = sqrt(kd3(cc, cc));
        if (R < 1e-9) return 0;
        for (int q = 0; q < 3; q++) u[q] = -cc[q] / R;
        kc3(nrm, u, w);
        double pb[3], pv[3];
        for (int q = 0; q < 3; q++) {
            pb[q] = ab[q] - cc[q];
            pv[q] = ac[q] - cc[q];
        }
        double tb = atan2(kd3(pb, w), kd3(pb, u)), tc = atan2(kd3(pv, w), kd3(pv, u));
        if (tb < 0) tb += 2 * M_PI;
        if (tc < 0) tc += 2 * M_PI;
        if (tc < tb) tc += 2 * M_PI;
        for (int i = 1; i <= 2 * H_; i++) {
            double th = i <= H_ ? tb * i / H_ : tb + (tc - tb) * (i - H_) / H_;
            for (int q = 0; q < 3; q++) out[k][q] = a[q] + cc[q] + R * (cos(th) * u[q] + sin(th) * w[q]);
            k++;
        }
        return k;
    }
    double up[3] = {0, 1, 0}, yv[3], xv[3], d = kd3(up, nrm);
    for (int q = 0; q < 3; q++) yv[q] = up[q] - d * nrm[q];
    double yl = sqrt(kd3(yv, yv));
    if (yl < 1e-6) {
        double f[3] = {0, 0, 1};
        d = kd3(f, nrm);
        for (int q = 0; q < 3; q++) yv[q] = f[q] - d * nrm[q];
        yl = sqrt(kd3(yv, yv));
    }
    for (int q = 0; q < 3; q++) yv[q] /= yl;
    kc3(yv, nrm, xv);
    double xs[3] = {0, kd3(ab, xv), kd3(ac, xv)}, ys[3] = {0, kd3(ab, yv), kd3(ac, yv)}, A, B, C;
    if (!kFit(xs, ys, n, &A, &B, &C)) return 0;
    for (int s = 0; s < 2; s++)
        for (int i = 1; i <= H_; i++) {
            double x = xs[s] + (xs[s + 1] - xs[s]) * i / H_, y = A + B * kPw(x - C, n);
            for (int q = 0; q < 3; q++) out[k][q] = a[q] + x * xv[q] + y * yv[q];
            k++;
        }
    return k;
}

static double kCvN(const char *a, const char *b, const char *c) {
    for (int i = NKCV - 1; i >= 0; i--)
        if (!strcmp(KCV_[i].a, a) && !strcmp(KCV_[i].b, b) && !strcmp(KCV_[i].c, c)) return KCV_[i].n;
    return 0;
}

static int kRoutePts(const KRt *R, double (*P)[3], int cap) {
    const char *E[96];
    int nE = 0;
    for (int i = 0; i < R->nk && nE < 96; i++) {
        E[nE++] = R->kf[i];
        if (i + 1 < R->nk)
            for (int m = 0; m < NKMD && nE < 96; m++)
                if ((!strcmp(KMD_[m].a, R->kf[i]) && !strcmp(KMD_[m].b, R->kf[i + 1])) ||
                    (!strcmp(KMD_[m].b, R->kf[i]) && !strcmp(KMD_[m].a, R->kf[i + 1]))) {
                    E[nE++] = KMD_[m].m;
                    break;
                }
    }
    int n = 0;
    for (int i = 0; i < nE && n < cap - 50; i++) {
        KPt *a = kPtOf(E[i]);
        if (!a) continue;
        if (i == 0) memcpy(P[n++], a->p, sizeof a->p);
        if (i + 2 < nE) {
            double cn = kCvN(E[i], E[i + 1], E[i + 2]);
            KPt *b = kPtOf(E[i + 1]), *c = kPtOf(E[i + 2]);
            if (cn != 0 && b && c) {
                int k = kCurve(a->p, b->p, c->p, cn, P + n);
                if (k > 0) {
                    n += k;
                    i++;
                    continue;
                }
            }
        }
        if (i + 1 < nE) {
            KPt *b = kPtOf(E[i + 1]);
            if (b) memcpy(P[n++], b->p, sizeof b->p);
        }
    }
    return n;
}

/* ---- 애니메이션 미리 보기 (실행기 kEval 과 같은 셈 · 쉼 틀 = 코드의 자리) ---- */
static void kAxR(const double *ax, double deg, double *R) {
    double L = sqrt(kd3(ax, ax));
    static const double I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    if (L < 1e-12) {
        memcpy(R, I, sizeof I);
        return;
    }
    double k[3] = {ax[0] / L, ax[1] / L, ax[2] / L}, a = deg * M_PI / 180, c = cos(a), s = sin(a), t = 1 - c;
    double M[9] = {t * k[0] * k[0] + c,        t * k[0] * k[1] - s * k[2], t * k[0] * k[2] + s * k[1],
                   t * k[0] * k[1] + s * k[2], t * k[1] * k[1] + c,        t * k[1] * k[2] - s * k[0],
                   t * k[0] * k[2] - s * k[1], t * k[1] * k[2] + s * k[0], t * k[2] * k[2] + c};
    memcpy(R, M, sizeof M);
}

static void kRotPow(const double *R, double k, double *O) {
    double c = (R[0] + R[4] + R[8] - 1) / 2;
    if (c > 1) c = 1;
    if (c < -1) c = -1;
    double a = acos(c);
    double ax[3] = {R[7] - R[5], R[2] - R[6], R[3] - R[1]};
    if (a < 1e-9) {
        kAxR(ax, 0, O);
        return;
    }
    if (sqrt(kd3(ax, ax)) < 1e-9) {
        ax[0] = sqrt(fmax(0, (R[0] + 1) / 2));
        ax[1] = sqrt(fmax(0, (R[4] + 1) / 2));
        ax[2] = sqrt(fmax(0, (R[8] + 1) / 2));
        if (R[1] < 0) ax[1] = -ax[1];
        if (R[2] < 0) ax[2] = -ax[2];
    }
    kAxR(ax, a * 180 / M_PI * k, O);
}

/* moveEase 0 ~ 6 의 모양 (미리 보기용 · 비슷하게) */
static double kEase(int e, double k) {
    if (k <= 0) return 0;
    if (k >= 1) return 1;
    switch (e) {
        case 1: return 1 - (1 - k) * (1 - k);
        case 2: return k * k;
        case 3: return k < .5 ? 2 * k * k : 1 - 2 * (1 - k) * (1 - k);
        case 4: return 1 - pow(1 - k, 3);
        case 5: return k * k * k;
        case 6: return k < .5 ? 4 * k * k * k : 1 - pow(-2 * k + 2, 3) / 2;
    }
    return k;
}

static int kPartN(const char *part) {
    int i = findN(part);
    if (i >= 0) return i;
    const char *d = strchr(part, '.');
    return d ? findN(d + 1) : -1;
}

static int kTrVal(const KAn *A, const char *part, int ty, double t, double *v) {
    int got = 0;
    double best = -1e300;
    for (int i = 0; i < A->nt; i++) {
        const KTr *T = &A->tr[i];
        if (strcmp(T->part, part) || T->ty != ty) continue;
        double t1 = kAnMs(A, T->p1), t2 = kAnMs(A, T->p2);
        if (t1 > t2) {
            double s = t1;
            t1 = t2;
            t2 = s;
        }
        if (t < t1 || t1 < best) continue;
        best = t1;
        got = 1;
        double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1;
        if (k > 1) k = 1;
        k = kEase(T->ease, k);
        for (int q = 0; q < 3; q++) v[q] = T->a[q] + (T->b[q] - T->a[q]) * k;
    }
    return got;
}

static void kAxis(const char *ax, double *v) {
    v[0] = v[1] = v[2] = 0;
    if (DIM2) {
        v[2] = 1;
        return;
    }
    if (!_stricmp(ax, "X")) v[0] = 1;
    else if (!_stricmp(ax, "Y")) v[1] = 1;
    else if (!_stricmp(ax, "Z")) v[2] = 1;
    else {
        for (int i = 0; i < NKVC; i++)
            if (!strcmp(KVC[i].id, ax)) memcpy(v, KVC[i].v, sizeof KVC[i].v);
        if (!v[0] && !v[1] && !v[2]) v[1] = 1;
    }
}

static void kRotAt(const KAn *A, const char *part, double t, double *R) {
    kAxR((double[3]){0, 1, 0}, 0, R);
    const char *axes[8];
    int na = 0;
    for (int i = 0; i < A->nt && na < 8; i++) {
        const KTr *T = &A->tr[i];
        if (strcmp(T->part, part) || T->ty != 2) continue;
        int f = 0;
        for (int j = 0; j < na; j++)
            if (!strcmp(axes[j], T->axis)) f = 1;
        if (!f) axes[na++] = T->axis;
    }
    for (int j = 0; j < na; j++) {
        double ang = 0, prev = 0, best = -1e300;
        for (;;) {
            const KTr *nx = NULL;
            double nt = 1e300;
            for (int i = 0; i < A->nt; i++) {
                const KTr *T = &A->tr[i];
                if (strcmp(T->part, part) || T->ty != 2 || strcmp(T->axis, axes[j])) continue;
                double t1 = fmin(kAnMs(A, T->p1), kAnMs(A, T->p2));
                if (t1 > best && t1 < nt) {
                    nt = t1;
                    nx = T;
                }
            }
            if (!nx) break;
            best = nt;
            double t1 = fmin(kAnMs(A, nx->p1), kAnMs(A, nx->p2)), t2 = fmax(kAnMs(A, nx->p1), kAnMs(A, nx->p2));
            if (t < t1) break;
            double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1;
            if (k > 1) k = 1;
            k = kEase(nx->ease, k);
            ang = prev + (nx->ang - prev) * k;
            prev = nx->ang;
        }
        double ax[3], Rj[9], T9[9];
        kAxis(axes[j], ax);
        kAxR(ax, ang, Rj);
        mul3(Rj, R, T9);
        memcpy(R, T9, sizeof T9);
    }
}

typedef struct {
    double A[9], t[3], Rot[9], piv[3];
    int on;
} KT;

static void kOwn(const KAn *A, const char *part, double t, int own, KT *T) {
    int i = kPartN(part);
    memset(T, 0, sizeof *T);
    kAxR((double[3]){0, 1, 0}, 0, T->A);
    memcpy(T->Rot, T->A, sizeof T->A);
    if (i < 0) return;
    Node *n = &ND[i];
    double G[9], piv[3] = {0, 0, 0}, p[3];
    rotMat(n->r, G);
    memcpy(p, n->p, sizeof p);
    if (!isGroup(i) && n->body) {
        double c[3];
        partCm(n, c);
        double d[3] = {c[0] - n->p[0], c[1] - n->p[1], c[2] - n->p[2]};
        for (int a = 0; a < 3; a++) piv[a] = G[a] * d[0] + G[3 + a] * d[1] + G[6 + a] * d[2];
    }
    if (own) {
        kTrVal(A, part, 4, t, piv);
        kTrVal(A, part, 1, t, p);
        kRotAt(A, part, t, T->Rot);
    }
    for (int a = 0; a < 3; a++) T->piv[a] = n->p[a] + G[a * 3] * piv[0] + G[a * 3 + 1] * piv[1] + G[a * 3 + 2] * piv[2];
    memcpy(T->A, T->Rot, sizeof T->A);
    double Ap[3];
    for (int a = 0; a < 3; a++)
        Ap[a] = T->A[a * 3] * T->piv[0] + T->A[a * 3 + 1] * T->piv[1] + T->A[a * 3 + 2] * T->piv[2];
    for (int a = 0; a < 3; a++) T->t[a] = -Ap[a] + T->piv[a] + (p[a] - n->p[a]);
    T->on = 1;
}

static const char *kBonePar(const char *c, double *k) {
    for (int i = 0; i < NKBN; i++)
        if (!strcmp(KBN_[i].b, c)) {
            *k = KBN_[i].k;
            return KBN_[i].a;
        }
    return NULL;
}

static void kMv(const double *M, const double *v, double *o);

/* ---- 뼈 ↔ 노드 트리: 뼈 부모 (노드 번호 · 없으면 -1) · 트리 표시 순서 · 부모를 고치면 뼈 자식이 따라옴 · 코드로 ---- */
static int kBoneParN(int i, double *k) {
    if (i < 0 || i >= NN || isGroup(i)) return -1;
    for (int b = 0; b < NKBN; b++) {
        if (KBN_[b].k <= 0 || kPartN(KBN_[b].b) != i) continue;
        int a = kPartN(KBN_[b].a);
        if (a >= 0 && a != i) {
            if (k) *k = KBN_[b].k;
            return a;
        }
    }
    return -1;
}

static int kBoneDepth(int i) {
    int d = 0;
    for (int c = kBoneParN(i, NULL); c >= 0 && d < 32; c = kBoneParN(c, NULL)) d++;
    return d;
}

static int TORD[4096], NTORD; /* 노드 칸에 보이는 차례 (묶음 → 부분 · 부분 아래 뼈 자식) */

static void tOrdVisit(int i, char *seen) {
    if (i < 0 || i >= NN || seen[i] || NTORD >= 4096) return;
    seen[i] = 1;
    TORD[NTORD++] = i;
    for (int j = 0; j < NN; j++)
        if (!seen[j] && kBoneParN(j, NULL) == i) tOrdVisit(j, seen); /* 뼈 자식 */
    if (isGroup(i))
        for (int j = 0; j < NN; j++)
            if (!seen[j] && ND[j].par == i) {
                int bp = kBoneParN(j, NULL);
                if (bp < 0 || bp == j) tOrdVisit(j, seen);
            }
    /* 뼈 부모가 다른 묶음에 있는 것 */
    if (isGroup(i))
        for (int j = 0; j < NN; j++)
            if (!seen[j] && ND[j].par == i) tOrdVisit(j, seen);
}

static void tOrdBuild(void) {
    NTORD = 0;
    if (NN <= 0) return;
    char *seen = calloc((size_t)NN, 1);
    if (!seen) {
        for (int i = 0; i < NN && i < 4096; i++) TORD[NTORD++] = i;
        return;
    }
    for (int i = 0; i < NN; i++)
        if (ND[i].par < 0 && kBoneParN(i, NULL) < 0) tOrdVisit(i, seen);
    for (int i = 0; i < NN; i++) tOrdVisit(i, seen);
    free(seen);
}

/* i 의 뼈 자식들을 piv 둘레로 Rd 만큼 돌리고 dp 만큼 옮김 */
static void kBoneFollow(int i, const double *piv, const double *Rd, const double *dp, char *seen, int depth) {
    if (depth > 32) return;
    for (int j = 0; j < NN; j++) {
        if (seen[j] || kBoneParN(j, NULL) != i) continue;
        seen[j] = 1;
        Node *n = &ND[j];
        double d[3] = {n->p[0] - piv[0], n->p[1] - piv[1], n->p[2] - piv[2]}, w[3], R0[9], R1[9], bo[3];
        kMv(Rd, d, w);
        for (int a = 0; a < 3; a++) n->p[a] = piv[a] + w[a] + dp[a];
        rotMat(n->r, R0);
        mul3(Rd, R0, R1);
        matEuler(R1, n->r);
        kMv(Rd, n->bo, bo);
        memcpy(n->bo, bo, sizeof bo);
        kBoneFollow(j, piv, Rd, dp, seen, depth + 1);
    }
}

static void kBoneRename(const char *old, const char *nw) { /* 노드 이름을 바꾸면 뼈 · 애니메이션의 「묶음.부분」 도 */
    char *refs[64 * 2 + 16 * 64];
    int nr = 0;
    for (int b = 0; b < NKBN; b++) {
        refs[nr++] = KBN_[b].a;
        refs[nr++] = KBN_[b].b;
    }
    for (int a = 0; a < NKAN; a++)
        for (int t = 0; t < KAN_[a].nt && nr < (int)(sizeof refs / sizeof *refs); t++) refs[nr++] = KAN_[a].tr[t].part;
    for (int r = 0; r < nr; r++) {
        char *s = refs[r], *d = strrchr(s, '.'), *nm = d ? d + 1 : s;
        if (strcmp(nm, old)) continue;
        char tmp[96];
        snprintf(tmp, sizeof tmp, "%.*s%s", (int)(nm - s), s, nw);
        snprintf(s, 96, "%s", tmp);
    }
}

static int emitBones(Buf *b, const char *kf) {
    int n = 0;
    for (int k = 0; k < NKBN; k++) {
        int a = kPartN(KBN_[k].a), c = kPartN(KBN_[k].b);
        if (a < 0 || c < 0 || !inSel(a) || !inSel(c)) continue;
        n++;
        if (b) {
            if (fabs(KBN_[k].k - 1) < 1e-9) bput(b, "%s.setBone(\"%s\", \"%s\");\r\n", kf, KBN_[k].a, KBN_[k].b);
            else bput(b, "%s.setBone(\"%s\", \"%s\", %g);\r\n", kf, KBN_[k].a, KBN_[k].b, KBN_[k].k);
        }
    }
    return n;
}

static int emitAnims(Buf *b, const char *kf) {
    int n = 0, vu[32] = {0};
    for (int a = 0; a < NKAN; a++) {
        KAn *A = &KAN_[a];
        int o = kPartN(A->owner);
        if (o < 0 || !inSel(o) || !A->np) continue;
        n++;
        for (int t = 0; t < A->nt; t++)
            for (int i = 0; i < NKVC; i++)
                if (A->tr[t].ty == 2 && !strcmp(KVC[i].id, A->tr[t].axis)) vu[i] = 1;
    }
    if (!b || !n) return n;
    for (int i = 0; i < NKVC; i++)
        if (vu[i])
            bput(b, "%s.setVector([%g, %g, %g], \"%s\");\r\n", kf, KVC[i].v[0], KVC[i].v[1], KVC[i].v[2], KVC[i].id);
    for (int a = 0; a < NKAN; a++) {
        KAn *A = &KAN_[a];
        int o = kPartN(A->owner);
        if (o < 0 || !inSel(o) || !A->np) continue;
        bput(b, "%s.setAnim(\"%s\", \"%s\");\r\n", kf, A->owner, A->id);
        for (int i = 0; i < A->np; i++)
            bput(b, "%s.setPoint(\"%s\", \"%s\", %g);\r\n", kf, A->pid[i], A->id, A->pms[i]);
        for (int t = 0; t < A->nt; t++) {
            KTr *M = &A->tr[t];
            if (isnan(kAnMs(A, M->p1)) || isnan(kAnMs(A, M->p2))) continue;
            if (M->ty == 2)
                bput(b, "%s.setPointMovement(\"%s\", [\"%s\", \"%s\"], 2, \"%s\", %g, false, %d);\r\n", kf, M->part,
                     M->p1, M->p2, M->axis, M->ang, M->ease);
            else
                bput(b, "%s.setPointMovement(\"%s\", [\"%s\", \"%s\"], %d, [%g, %g, %g], [%g, %g, %g], %d);\r\n", kf,
                     M->part, M->p1, M->p2, M->ty, M->a[0], M->a[1], M->a[2], M->b[0], M->b[1], M->b[2], M->ease);
        }
        if (A->clean) bput(b, "%s.setClearMotion(\"%s\");\r\n", kf, A->id);
    }
    return n;
}

static void kMv(const double *M, const double *v, double *o) {
    for (int a = 0; a < 3; a++) o[a] = M[a * 3] * v[0] + M[a * 3 + 1] * v[1] + M[a * 3 + 2] * v[2];
}

static void kPose(const KAn *A, double t) { /* ND 를 그 시각 자세로 (그리기 전 · 다음에 되돌림) */
    const char *parts[96];
    int np = 0;
    for (int i = 0; i < A->nt && np < 96; i++) {
        int f = 0;
        for (int j = 0; j < np; j++)
            if (!strcmp(parts[j], A->tr[i].part)) f = 1;
        if (!f) parts[np++] = A->tr[i].part;
    }
    int own = np;
    for (int grow = 1; grow && np < 96;) {
        grow = 0;
        for (int b = 0; b < NKBN && np < 96; b++) {
            int ha = 0, hb = 0;
            for (int i = 0; i < np; i++) {
                if (!strcmp(parts[i], KBN_[b].a)) ha = 1;
                if (!strcmp(parts[i], KBN_[b].b)) hb = 1;
            }
            if (ha && !hb) {
                parts[np++] = KBN_[b].b;
                grow = 1;
            }
        }
    }
    KT T[96];
    for (int i = 0; i < np; i++) kOwn(A, parts[i], t, i < own, &T[i]);
    int dep[96];
    for (int i = 0; i < np; i++) {
        dep[i] = 0;
        const char *c = parts[i];
        double k;
        for (int g = 0; g < 32 && (c = kBonePar(c, &k)); g++) dep[i]++;
    }
    for (int d = 1; d < 32; d++)
        for (int i = 0; i < np; i++)
            if (dep[i] == d) {
                double k;
                const char *pa = kBonePar(parts[i], &k);
                int pi = -1;
                for (int j = 0; j < np; j++)
                    if (!strcmp(parts[j], pa)) pi = j;
                if (pi < 0 || k <= 0) continue;
                if (k > 1) k = 1;
                double Rk[9], TJ[3], tg[3], RJ[3], A2[9], R2[9], t2[3];
                kRotPow(T[pi].Rot, k, Rk);
                kMv(T[pi].A, T[i].piv, TJ);
                for (int q = 0; q < 3; q++) tg[q] = T[i].piv[q] + k * (TJ[q] + T[pi].t[q] - T[i].piv[q]);
                kMv(Rk, T[i].piv, RJ);
                mul3(Rk, T[i].A, A2);
                mul3(Rk, T[i].Rot, R2);
                kMv(Rk, T[i].t, t2);
                memcpy(T[i].A, A2, sizeof A2);
                memcpy(T[i].Rot, R2, sizeof R2);
                for (int q = 0; q < 3; q++) T[i].t[q] = t2[q] + tg[q] - RJ[q];
            }
    for (int i = 0; i < np; i++) {
        int g = kPartN(parts[i]);
        if (g < 0) continue;
        for (int j = 0; j < NN; j++) {
            if (j != g && !under(j, g)) continue;
            Node *n = &ND[j];
            double c[3], R0[9], R1[9];
            kMv(T[i].A, n->p, c);
            for (int q = 0; q < 3; q++) n->p[q] = c[q] + T[i].t[q];
            rotMat(n->r, R0);
            mul3(T[i].Rot, R0, R1);
            matEuler(R1, n->r);
        }
    }
}
