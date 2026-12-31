/* gfx/g14a_curve.c — 라이브러리의 오브젝트 접근 · 키프레임 곡선
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---------- 사용자 라이브러리 (JDH) 의 오브젝트 접근 — "objects.read" · "objects.write" (에디터의 JBEXT 와 같은 뜻)
 * ---------- */
extern void jdh__fail(const char *fmt, ...);

static Obj *xobj(const char *id) {
    if (!objOn || !id) return NULL;
    Obj *o = obj_get(jb_in(id));
    if (o && o->kind == OK_TEXT) fitText(o);
    return o;
}

static Obj *xobjW(const char *id) {
    Obj *o = xobj(id);
    if (!o) jdh__fail("오브젝트 '%s' 이(가) 없습니다", id ? id : "");
    return o;
}

static int xout(const double *m, double *a, double *b) {
    if (a) *a = m[0];
    if (b) *b = m[1];
    return 1;
}

static int xstr(const char *v, char *out, int n) {
    if (out && n > 0) snprintf(out, (size_t)n, "%s", v);
    return (int)strlen(v);
}

int jdh_obj_exists(const char *id) { return xobj(id) != NULL; }

int jdh_obj_pos(const char *id, double *x, double *y) {
    Obj *o = xobj(id);
    return o ? xout(o->pos, x, y) : 0;
}

int jdh_obj_scale(const char *id, double *w, double *h) {
    Obj *o = xobj(id);
    return o ? xout(o->scale, w, h) : 0;
}

int jdh_obj_vel(const char *id, double *x, double *y) {
    Obj *o = xobj(id);
    return o ? xout(o->vel, x, y) : 0;
}

int jdh_obj_color(const char *id, char *out, int n) {
    Obj *o = xobj(id);
    return o ? xstr(o->color, out, n) : -1;
}

int jdh_obj_text(const char *id, char *out, int n) {
    Obj *o = xobj(id);
    return o && o->kind == OK_TEXT ? xstr(o->text ? o->text : "", out, n) : -1;
}

void jdh_obj_set_pos(const char *id, double x, double y) {
    Obj *o = xobjW(id);
    double m[2] = {x, y};
    if (isfinite(x) && isfinite(y)) setPos(o, m);
}

void jdh_obj_set_scale(const char *id, double w, double h) {
    Obj *o = xobjW(id);
    double m[2] = {w, h};
    if (isfinite(w) && isfinite(h)) setScale(o, m);
}

void jdh_obj_set_vel(const char *id, double x, double y) {
    Obj *o = xobjW(id);
    if (!isfinite(x) || !isfinite(y)) return;
    o->vel[0] = x;
    o->vel[1] = y;
    physKick(o);
}

void jdh_obj_set_color(const char *id, const char *c) {
    Obj *o = xobjW(id);
    if (!c || !jb_hex_ok(c)) jdh__fail("색은 헥스코드여야 합니다 (예: \"#ff8800\") — 받은 값: \"%s\"", c ? c : "");
    const char *h = c[0] == '#' ? c + 1 : c;
    char cl[8];
    if (strlen(h) == 3) snprintf(cl, 8, "#%c%c%c%c%c%c", h[0], h[0], h[1], h[1], h[2], h[2]);
    else snprintf(cl, 8, "#%s", h);
    if (o->kind == OK_M3D || strcmp(cl, o->color)) {
        colPut(o, cl);
        redraw();
    }
}

void jdh_obj_set_text(const char *id, const char *t) {
    Obj *o = xobjW(id);
    if (o->kind != OK_TEXT)
        jdh__fail("'%s' 은(는) 글자 오브젝트가 아니라 Text 가 없습니다 (dis.setText 로 만든 오브젝트만)", o->id);
    if (!t) t = "";
    if (strcmp(o->text, t)) {
        free(o->text);
        o->text = jb_strdup(t);
        redraw();
    }
}

void jdh__redraw(void) { redraw(); }

void gfx_init(void) { ID_CAM_DEFAULT = jb_in("cam.default"); }

void gfx_end(void) { au_stop_all(); }
#ifdef JB_WASM
/* run.c 의 rt_co_entry */
int gfx_co_entry(void (*fn)(void *), void *ud) {
    if (fn == instRun) {
        instRun(ud);
        return 1;
    }
    return 0;
}
#endif

/* ======================= KefRame (키프레임 · 애니메이션 · 뼈 · wakppuBall 하위 · Use KefRame call kef;)
 *   =======================
 *   경로: 포인트 (dis.setPoint · oje.setPoint) → kef.setKeyFrame → kef.setObjKef([kf…], "obj", "route") — 오브젝트는
 *     첫 키프레임에서 지금 자리만큼 떨어진 채 따라감
 *         경로 = 키프레임을 잇는 꺾은선 · setMiddlePoint = 두 키프레임 사이에 끼움 · setCurve = 세 점을 지나는 y = A
 *           + B(x − C)ⁿ (1 = 원호)
 *         moveasKef = 경로를 따라 (접선 방향 빠르기 · 이징) 움직임 — 그 프레임의 경로 이동량만 더함 (충돌 · 코드로
 *           밀린 만큼은 그대로 남음)
 *   애니메이션: setAnim (받는 오브젝트) · setPoint (ms) · setPointMovement (1 위치 · 2 회전 · 3 크기 · 4 피벗 —
 *     절대값) · playAnim · stopAnim · setSpeed
 *         값은 '쉼 틀' (setAnim 때의 자리) 기준 — 오브젝트 (묶음) 가 물리 · 코드로 움직이면 그만큼 틀이 따라감
 *         파트 = "묶음.부분" (예: ParkHakDong.Head → 오브젝트 Head) · 묶음 파트는 그 안 부분을 모두 함께 · 겹치면
 *           나중에 시작한 애니메이션이 이김
 *   뼈: setBone(부모, 자식, 강도) — 자식이 부모 파트의 움직임을 강도만큼 따라감 (1 = 그대로 · 0 = 안 따라감)
 *   이벤트: 지난 포인트 · 키프레임 id 를 그 오브젝트의 대기열에 (kef.event("id") 가 하나씩 꺼냄 · 없으면 "") */
typedef struct {
    const char *id;
    double v[3];
    const char *part;
    int col;
} KVec; /* part = setVectorOf (그 파트를 따라감) */

typedef struct {
    const char *id;
    int h, n;
    const char *q[64];
} KEvq;

typedef struct {
    const char *a, *b, *c;
    double n;
} KCurve;

typedef struct {
    const char *a, *b, *m;
} KMid;

typedef struct {
    const char *id, *obj;
    const char **kf;
    int nk;
    double off[3];
    double s;
    int moving, ease;
    double s0, s1, t0, dur;
} KRoute;

typedef struct {
    const char *part;
    const char *p1, *p2;
    int ty, ease;
    double a[3], b[3];
    const char *axis;
    double ang;
    double t1, t2;
} KTrack;

/* clean = setClearMotion 창 반지름 ms (0 = 끔 · 0.9.10) */
typedef struct {
    const char *id, *owner;
    const char **pid;
    double *pms;
    int np;
    KTrack *tr;
    int ntr;
    const char *anchor;
    double speed, clean;
} KAnim;

typedef struct {
    const char *id;
    double c0[3], Q0[9], s0[3];
} KLeaf;

typedef struct {
    const char *oid;
    int isGrp;
    double o0[3], G0[9], pivDef[3];
    int *li, nli;
} KPart;

typedef struct {
    const char *id;
    int d3;
    double P0[3], Rw[9], tw[3], lastP[3], lastR[9];
    KLeaf *L;
    int nl;
    KPart *P;
    int np;
    const char **anims;
    int nanims;
} KRig;

typedef struct {
    const char *id;
    KRig *rig;
    int n;
    int *li;
    double (*c)[3], (*Q)[9], (*s)[3];
} KPose;

typedef struct {
    KRig *rig;
    KAnim *A;
    const char *aid;
    double t;
    int alive, dir;
    const char **up;
    double *pt;
    int nup;
    KPose *to;
    double (*fc)[3], (*fQ)[9], (*fs)[3];
    double pms, pt0;
} KInst;

typedef struct {
    const char *a, *b;
    double k;
} KBone;

typedef struct {
    const char *id;
    double sp;
} KSpd;

static KVec *KV;
static int nKV;
static const char **KKF;
static int nKKF;
static KEvq *KEQ;
static int nKEQ;
static KCurve *KCV;
static int nKCV;
static KMid *KMD;
static int nKMD;
static KRoute *KRT;
static int nKRT;
static KAnim *KAN;
static int nKAN;
static KRig **KRG;
static int nKRG;
static KPose *KPS;
static int nKPS;
static KInst *KIN;
static int nKIN;
static KBone *KBN;
static int nKBN;
static KSpd *KSP;
static int nKSP;
static double kefLast = -1;
#define KGROW(arr, n) \
    (arr = jb_realloc(arr, sizeof(*(arr)) * ((n) + 1)), memset(&(arr)[n], 0, sizeof(*(arr))), &(arr)[(n)++])
static const double KI9[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};

static void kefEmit(const char *obj, const char *ev) {
    KEvq *q = NULL;
    for (int i = 0; i < nKEQ; i++)
        if (KEQ[i].id == obj) {
            q = &KEQ[i];
            break;
        }
    if (!q) {
        q = KGROW(KEQ, nKEQ);
        q->id = obj;
    }
    if (q->n == 64) {
        q->h = (q->h + 1) % 64;
        q->n--;
    } /* 가득 차면 가장 오래된 것을 버림 */
    q->q[(q->h + q->n) % 64] = ev;
    q->n++;
}

static const double *kVecOf(const char *id);

Value kef_query(Node *e, Env *env) { /* kef.event("id") · kef.vec.id.X */
    if (e->kefQ == 2) {
        const double *v = kVecOf(jb_in(e->args.v[0]->str));
        if (!v) RT(e, "벡터 '%s' 이(가) 없습니다 (kef.setVector … 로 먼저 만듭니다)", e->args.v[0]->str);
        return v_num(v[e->args.v[1]->str[0] - 'X']);
    }
    char *s = strArg(e->args.v[0], env);
    const char *id = jb_in(s);
    free(s);
    for (int i = 0; i < nKEQ; i++)
        if (KEQ[i].id == id && KEQ[i].n) {
            const char *r = KEQ[i].q[KEQ[i].h];
            KEQ[i].h = (KEQ[i].h + 1) % 64;
            KEQ[i].n--;
            return v_str(r);
        }
    return v_str("");
}

static int kIsKf(const char *id) {
    for (int i = 0; i < nKKF; i++)
        if (KKF[i] == id) return 1;
    return 0;
}

static void kObjP(Obj *o, double *p) {
    p[0] = o->pos[0];
    p[1] = o->pos[1];
    p[2] = o->m3 ? o->m3->z : 0;
}

static int kPt(const char *id, double *p) {
    Obj *o = obj_get(id);
    if (!o) return 0;
    kObjP(o, p);
    return 1;
}

static void kMoveBy(Obj *o, const double *d) {
    if (o->m3) bodyMove(o, d);
    else movePos(o, o->pos[0] + d[0], o->pos[1] + d[1]);
    redraw();
}

static Obj *kMakePt(const char *id, const double *p, Node *c) {
    Obj *o = obj_get(id);
    if (o) {
        double q[3], d[3];
        kObjP(o, q);
        for (int a = 0; a < 3; a++) d[a] = p[a] - q[a];
        if (!o->m3) d[2] = 0;
        kMoveBy(o, d);
        return o;
    }
    if (*skf(SCN) & 8) {
        o = obj_new(id, OK_M3D);
        o->m3 = jb_calloc(sizeof(M3));
        o->m3->point = 1;
        o->m3->sz = 1;
        o->m3->z = p[2];
    } else o = obj_new(id, OK_NONE);
    o->scale[0] = o->scale[1] = 1;
    o->pos[0] = p[0];
    o->pos[1] = p[1];
    obj_set(o);
    born(o, c);
    redraw();
    return o;
}

static int kefDisPoint(Node *c, Env *env) { /* dis.setPoint([x, y], "id") — 보이지 않는 2D 포인트 (다시 쓰면 옮김) */
    const char *id = idArg(c, 0, env);
    double p[3] = {0, 0, 0};
    mat12(c->args.v[1], env, p);
    if (!*id) RT(c, "오브젝트 id 가 비어 있습니다");
    if (strchr(id, '<') || strchr(id, '>')) RT(c, "id 에 < > 는 쓸 수 없습니다");
    Obj *o = obj_get(id);
    if (o && o->kind != OK_NONE) RT(c, "'%s' 은(는) 이미 포인트가 아닌 오브젝트입니다", id);
    kMakePt(id, p, c);
    return S_OK;
}

/* ---- 작은 수학 ---- */
static void kAxR(const double *ax, double deg, double *R) {
    double L = sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    if (L < 1e-12) {
        memcpy(R, KI9, sizeof KI9);
        return;
    }
    double k[3] = {ax[0] / L, ax[1] / L, ax[2] / L}, a = deg * D2R, c = cos(a), s = sin(a), t = 1 - c;
    double M[9] = {t * k[0] * k[0] + c,        t * k[0] * k[1] - s * k[2], t * k[0] * k[2] + s * k[1],
                   t * k[0] * k[1] + s * k[2], t * k[1] * k[1] + c,        t * k[1] * k[2] - s * k[0],
                   t * k[0] * k[2] - s * k[1], t * k[1] * k[2] + s * k[0], t * k[2] * k[2] + c};
    memcpy(R, M, sizeof M);
}

static void kRotPow(const double *R, double k, double *O) { /* 회전 R 을 k 만큼 (축은 같고 각만 k 배) */
    double tr = R[0] + R[4] + R[8], c = (tr - 1) / 2;
    if (c > 1) c = 1;
    if (c < -1) c = -1;
    double a = acos(c);
    if (a < 1e-9) {
        memcpy(O, KI9, sizeof KI9);
        return;
    }
    double ax[3] = {R[7] - R[5], R[2] - R[6], R[3] - R[1]}, L = sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    if (L < 1e-9) { /* 180° 가까이: 대각에서 축 */
        ax[0] = sqrt(fmax(0, (R[0] + 1) / 2));
        ax[1] = sqrt(fmax(0, (R[4] + 1) / 2));
        ax[2] = sqrt(fmax(0, (R[8] + 1) / 2));
        if (R[1] < 0) ax[1] = -ax[1];
        if (R[2] < 0) ax[2] = -ax[2];
    }
    kAxR(ax, a / D2R * k, O);
}

static void kRz(double deg, double *R) {
    double a = deg * D2R, c = cos(a), s = sin(a);
    double M[9] = {c, -s, 0, s, c, 0, 0, 0, 1};
    memcpy(R, M, sizeof M);
}

static void kGet(Obj *o, double *c, double *Q, double *s) {
    kObjP(o, c);
    if (o->m3) {
        rotMat(o->m3->rot, Q);
        s[0] = o->scale[0];
        s[1] = o->scale[1];
        s[2] = o->m3->sz;
    } else {
        kRz(o->angle, Q);
        s[0] = o->scale[0];
        s[1] = o->scale[1];
        s[2] = 1;
    }
}

static void kSet(Obj *o, const double *c, const double *Q, const double *s) {
    if (o->m3) {
        if (o->m3->body) { /* 크기 (type 3) 를 충돌 크기에도 — 상자 · 공 · 무게 중심 어긋남 */
            M3 *m = o->m3;
            double s0[3] = {o->scale[0], o->scale[1], m->sz}, r[3];
            for (int a = 0; a < 3; a++) r[a] = fabs(s0[a]) > 1e-12 ? fabs(s[a] / s0[a]) : 1;
            if (fabs(r[0] - 1) + fabs(r[1] - 1) + fabs(r[2] - 1) > 1e-12) {
                for (int a = 0; a < 3; a++) {
                    m->bsize[a] *= r[a];
                    m->boff[a] *= r[a];
                }
                m->brad *= cbrt(r[0] * r[1] * r[2]);
            }
        }
        o->pos[0] = c[0];
        o->pos[1] = c[1];
        o->m3->z = c[2];
        double R0[9], df = 0;
        rotMat(o->m3->rot, R0);
        for (int q = 0; q < 9; q++) df = fmax(df, fabs(R0[q] - Q[q]));
        if (df > 1e-9) rotEul(Q, o->m3->rot);
        o->scale[0] = s[0];
        o->scale[1] = s[1];
        o->m3->sz = s[2];
    } else {
        movePos(o, c[0], c[1]);
        o->angle = atan2(Q[3], Q[0]) / D2R;
        o->scale[0] = s[0];
        o->scale[1] = s[1];
    }
}

/* ---- 경로 ---- */
static int kExpand(KRoute *R, const char **E, int cap) { /* 키프레임 목록 + setMiddlePoint 로 끼운 점 */
    int n = 0;
    for (int i = 0; i < R->nk && n < cap; i++) {
        E[n++] = R->kf[i];
        if (i + 1 < R->nk)
            for (int m = 0; m < nKMD && n < cap; m++)
                if ((KMD[m].a == R->kf[i] && KMD[m].b == R->kf[i + 1]) ||
                    (KMD[m].b == R->kf[i] && KMD[m].a == R->kf[i + 1])) {
                    E[n++] = KMD[m].m;
                    break;
                }
    }
    return n;
}

static double kPw(double d, double n) {
    if (n == floor(n)) return pow(d, n);
    return d > 0 ? pow(d, n) : NAN;
}

/* A 를 지운 식: (yb − ya)(fc − fa) − (yc − ya)(fb − fa) = 0 (나눗셈 없음) */
static double kFitR(const double *xs, const double *ys, double n, double C) {
    double fa = kPw(xs[0] - C, n), fb = kPw(xs[1] - C, n), fc = kPw(xs[2] - C, n);
    double r = (ys[1] - ys[0]) * (fc - fa) - (ys[2] - ys[0]) * (fb - fa), sc = fabs(fc - fa) + fabs(fb - fa);
    return isfinite(r) && sc > 0 ? r / sc : NAN;
}

/* y = A + B (x − C)ⁿ 가 세 점을 지나게 */
static int kFit(const double *xs, const double *ys, double n, double *A, double *B, double *Cc) {
    double lo = fmin(xs[0], fmin(xs[1], xs[2])), hi = fmax(xs[0], fmax(xs[1], xs[2])), sp = hi - lo;
    if (sp < 1e-9) return 0;
    double cmin = lo - 60 * sp, cmax = n == floor(n) ? hi + 60 * sp : lo - 1e-9 * sp, best = 1e300;
    int N = 6000, ok = 0;
    double pc = 0, pr = NAN;
    for (int i = 0; i <= N; i++) {
        /* 유리곡선: 사이에 극 (끊김) 이 없어야 */
        double C = cmin + (cmax - cmin) * i / N,
               r = (n < 0 && C > lo - 1e-9 && C < hi + 1e-9) ? NAN : kFitR(xs, ys, n, C);
        if (isfinite(r) && isfinite(pr) && ((r <= 0) != (pr <= 0))) {
            double l = pc, h = C, rl = pr;
            for (int it = 0; it < 80; it++) {
                double m = (l + h) / 2, rm = kFitR(xs, ys, n, m);
                if (!isfinite(rm)) break;
                if ((rm <= 0) == (rl <= 0)) {
                    l = m;
                    rl = rm;
                } else h = m;
            }
            double m = (l + h) / 2, fa = kPw(xs[0] - m, n), fb = kPw(xs[1] - m, n), fc = kPw(xs[2] - m, n), b;
            b = fabs(fc - fa) > fabs(fb - fa) ? (ys[2] - ys[0]) / (fc - fa) : (ys[1] - ys[0]) / (fb - fa);
            double a = ys[0] - b * fa, err = fabs(a + b * fb - ys[1]) + fabs(a + b * fc - ys[2]);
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

/* a → b → c 를 잇는 곡선 점 (a 빼고 c 까지) · b 의 자리 = out[*mid] */
static int kCurvePts(const double *a, const double *b, const double *c, double n, double (*out)[3], int *mid) {
    const int H = 24;
    int k = 0;
    double ab[3], ac[3], nrm[3];
    for (int q = 0; q < 3; q++) {
        ab[q] = b[q] - a[q];
        ac[q] = c[q] - a[q];
    }
    cross3(ab, ac, nrm);
    double nl = sqrt(dot3g(nrm, nrm));
    if (nl < 1e-9) return 0; /* 한 줄 위 = 곧은 선 */
    for (int q = 0; q < 3; q++) nrm[q] /= nl;
    if (n == 1) { /* 원호: 외접원 (a → b → c 가 n = ab × ac 둘레로 도는 쪽이라 각은 0 < θb < θc) */
        double ab2 = dot3g(ab, ab), ac2 = dot3g(ac, ac), u[3], w[3], cc[3], x1[3], x2[3];
        cross3(nrm, ab, x1);
        cross3(ac, nrm, x2);
        for (int q = 0; q < 3; q++) cc[q] = (ac2 * x1[q] + ab2 * x2[q]) / (2 * nl);
        double R = sqrt(dot3g(cc, cc));
        if (R < 1e-9) return 0;
        for (int q = 0; q < 3; q++) u[q] = -cc[q] / R;
        cross3(nrm, u, w);
        double pb[3], pcv[3];
        for (int q = 0; q < 3; q++) {
            pb[q] = ab[q] - cc[q];
            pcv[q] = ac[q] - cc[q];
        }
        double thb = atan2(dot3g(pb, w), dot3g(pb, u)), thc = atan2(dot3g(pcv, w), dot3g(pcv, u));
        if (thb < 0) thb += 2 * M_PI;
        if (thc < 0) thc += 2 * M_PI;
        if (thc < thb) thc += 2 * M_PI;
        for (int i = 1; i <= 2 * H; i++) {
            double th = i <= H ? thb * i / H : thb + (thc - thb) * (i - H) / H;
            for (int q = 0; q < 3; q++) out[k][q] = a[q] + cc[q] + R * (cos(th) * u[q] + sin(th) * w[q]);
            if (i == H) {
                *mid = k;
                for (int q = 0; q < 3; q++) out[k][q] = b[q];
            }
            if (i == 2 * H)
                for (int q = 0; q < 3; q++) out[k][q] = c[q];
            k++;
        }
        return k;
    }
    /* 평면 안 틀: y = 세계 위쪽 (2D 는 화면 y) 을 평면에 비춘 쪽 · x = y × n */
    double up[3] = {0, 1, 0}, yv[3], xv[3];
    double d = dot3g(up, nrm);
    for (int q = 0; q < 3; q++) yv[q] = up[q] - d * nrm[q];
    double yl = sqrt(dot3g(yv, yv));
    if (yl < 1e-6) {
        double f[3] = {0, 0, 1};
        d = dot3g(f, nrm);
        for (int q = 0; q < 3; q++) yv[q] = f[q] - d * nrm[q];
        yl = sqrt(dot3g(yv, yv));
    }
    for (int q = 0; q < 3; q++) yv[q] /= yl;
    cross3(yv, nrm, xv);
    double xs[3] = {0, dot3g(ab, xv), dot3g(ac, xv)}, ys[3] = {0, dot3g(ab, yv), dot3g(ac, yv)}, A, B, C;
    if (!kFit(xs, ys, n, &A, &B, &C)) return -1;
    for (int seg = 0; seg < 2; seg++) {
        double x0 = xs[seg], x1 = xs[seg + 1];
        for (int i = 1; i <= H; i++) {
            double x = x0 + (x1 - x0) * i / H, y = A + B * kPw(x - C, n);
            for (int q = 0; q < 3; q++) out[k][q] = a[q] + x * xv[q] + y * yv[q];
            if (seg == 0 && i == H) {
                *mid = k;
                for (int q = 0; q < 3; q++) out[k][q] = b[q];
            }
            if (seg == 1 && i == H)
                for (int q = 0; q < 3; q++) out[k][q] = c[q];
            k++;
        }
    }
    return k;
}

static double kCurveN(const char *a, const char *b, const char *c) {
    for (int i = nKCV - 1; i >= 0; i--)
        if (KCV[i].a == a && KCV[i].b == b && KCV[i].c == c) return KCV[i].n;
    return 0;
}

/* 경로 꺾은선 (P · 누적 길이 S) · 키프레임 (E) 마다 꺾은선 자리 (V) */
static double (*KPP)[3];
static double *KPS_;
static int capKP;

static int kPath(KRoute *R, const char **E, int *nE, int *V) {
    *nE = kExpand(R, E, 256);
    int n = 0;
    if (capKP < *nE * 50 + 4) {
        capKP = *nE * 50 + 4;
        KPP = jb_realloc(KPP, sizeof(*KPP) * capKP);
        KPS_ = jb_realloc(KPS_, sizeof(double) * capKP);
    }
    for (int i = 0; i < *nE; i++) {
        double p[3] = {0, 0, 0};
        kPt(E[i], p);
        if (i == 0) {
            memcpy(KPP[n], p, sizeof p);
            V[0] = n++;
        }
        if (i + 2 < *nE) {
            double cn = kCurveN(E[i], E[i + 1], E[i + 2]);
            if (cn != 0) {
                double b[3] = {0, 0, 0}, c[3] = {0, 0, 0};
                kPt(E[i + 1], b);
                kPt(E[i + 2], c);
                int mid = 0;
                int k = kCurvePts(p, b, c, cn, KPP + n, &mid);
                if (k > 0) {
                    V[i + 1] = n + mid;
                    n += k;
                    V[i + 2] = n - 1;
                    i++;
                    continue;
                }
            }
        }
        if (i + 1 < *nE) {
            double q[3] = {0, 0, 0};
            kPt(E[i + 1], q);
            memcpy(KPP[n], q, sizeof q);
            V[i + 1] = n++;
        }
    }
    KPS_[0] = 0;
    for (int i = 1; i < n; i++) {
        double d[3];
        for (int q = 0; q < 3; q++) d[q] = KPP[i][q] - KPP[i - 1][q];
        KPS_[i] = KPS_[i - 1] + sqrt(dot3g(d, d));
    }
    return n;
}

static void kPathAt(int n, double s, double *p) {
    if (n <= 0) {
        p[0] = p[1] = p[2] = 0;
        return;
    }
    if (s <= 0 || n == 1) {
        memcpy(p, KPP[0], sizeof(double) * 3);
        return;
    }
    if (s >= KPS_[n - 1]) {
        memcpy(p, KPP[n - 1], sizeof(double) * 3);
        return;
    }
    int lo = 0, hi = n - 1;
    while (hi - lo > 1) {
        int m = (lo + hi) / 2;
        if (KPS_[m] <= s) lo = m;
        else hi = m;
    }
    double L = KPS_[hi] - KPS_[lo], k = L > 1e-12 ? (s - KPS_[lo]) / L : 0;
    for (int q = 0; q < 3; q++) p[q] = KPP[lo][q] + (KPP[hi][q] - KPP[lo][q]) * k;
}

static KRoute *kRouteOf(const char *id) {
    for (int i = 0; i < nKRT; i++)
        if (KRT[i].id == id) return &KRT[i];
    return NULL;
}

static void kRouteStep(double now) {
    for (int r = 0; r < nKRT; r++) {
        KRoute *R = &KRT[r];
        if (!R->moving) continue;
        Obj *o = obj_get(R->obj);
        if (!o) {
            R->moving = 0;
            continue;
        }
        const char *E[256];
        int V[256], nE, n = kPath(R, E, &nE, V);
        double k = R->dur > 0 ? (now - R->t0) / R->dur : 1;
        if (k > 1) k = 1;
        if (k < 0) k = 0;
        double q = R->ease > 0 && k < 1 ? jb_ease(R->ease, k) : k, sN = R->s0 + (R->s1 - R->s0) * q, sO = R->s, a[3],
               b[3];
        kPathAt(n, sO, a);
        kPathAt(n, sN, b);
        double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        if (d[0] || d[1] || d[2]) kMoveBy(o, d);
        for (int i = 0; i < nE; i++) {
            double sk = KPS_[V[i]];
            if ((sN > sO && sk > sO && sk <= sN) || (sN < sO && sk < sO && sk >= sN)) kefEmit(R->obj, E[i]);
        }
        R->s = sN;
        if (k >= 1) R->moving = 0;
    }
}

/* ---- 애니메이션 · 뼈 ---- */
static KAnim *kAnimOf(const char *id) {
    for (int i = 0; i < nKAN; i++)
        if (KAN[i].id == id) return &KAN[i];
    return NULL;
}

static double kPartSpeed(const char *p) {
    for (int i = 0; i < nKSP; i++)
        if (KSP[i].id == p) return KSP[i].sp;
    return 1;
}

static Obj *kPartObj(const char *part);

static const double *kVecOf(const char *id) {
    for (int i = 0; i < nKV; i++)
        if (KV[i].id == id) {
            KVec *K = &KV[i];
            Obj *o = K->part ? kPartObj(K->part) : NULL;
            if (o) {
                double R[9];
                if (o->m3) rotMat(o->m3->rot, R);
                else kRz(o->angle, R);
                for (int q = 0; q < 3; q++) K->v[q] = R[q * 3 + K->col];
            }
            return K->v;
        }
    return NULL;
}

static void kRestOf(KRig *G, const double *c, const double *Q, double *cr, double *Qr) { /* 세계 → 쉼 틀 (W⁻¹) */
    double d[3];
    for (int q = 0; q < 3; q++) d[q] = c[q] - G->P0[q] - G->tw[q];
    mvRT(G->Rw, d, cr);
    for (int q = 0; q < 3; q++) cr[q] += G->P0[q];
    if (Qr) m9tmul(G->Rw, Q, Qr);
}

static int kLeafIx(KRig *G, Obj *o) {
    for (int i = 0; i < G->nl; i++)
        if (G->L[i].id == o->id) return i;
    KLeaf *L = KGROW(G->L, G->nl);
    L->id = o->id;
    double c[3], Q[9];
    kGet(o, c, Q, L->s0);
    kRestOf(G, c, Q, L->c0, L->Q0);
    return G->nl - 1;
}

static void kLeavesOf(KRig *G, Obj *o, int **li, int *n) {
    if (o->m3 && o->m3->grp) {
        JGrp *J = o->m3->grp;
        for (int i = 0; i < J->n; i++) kLeavesOf(G, J->ch[i], li, n);
        return;
    }
    *li = jb_realloc(*li, sizeof(int) * (*n + 1));
    (*li)[(*n)++] = kLeafIx(G, o);
}

static Obj *kPartObj(const char *pid) {
    Obj *o = obj_get(pid);
    if (o) return o;
    const char *d = strchr(pid, '.');
    return d ? obj_get(jb_in(d + 1)) : NULL;
}

static KPart *kPartOf(KRig *G, const char *pid) {
    Obj *o = kPartObj(pid);
    if (!o) return NULL;
    for (int i = 0; i < G->np; i++)
        if (G->P[i].oid == o->id) return &G->P[i];
    KPart *P = KGROW(G->P, G->np);
    P->oid = o->id;
    P->isGrp = o->m3 && o->m3->grp;
    double c[3], Q[9], s[3];
    kGet(o, c, Q, s);
    kRestOf(G, c, Q, P->o0, P->G0);
    if (o->m3 && !P->isGrp)
        for (int q = 0; q < 3; q++) P->pivDef[q] = o->m3->boff[q] + o->m3->bcom[q];
    kLeavesOf(G, o, &P->li, &P->nli);
    return P;
}

static void kRigSnapAll(KRig *G, Obj *o) {
    kPartOf(G, o->id);
    if (o->m3 && o->m3->grp)
        for (int i = 0; i < o->m3->grp->n; i++) kRigSnapAll(G, o->m3->grp->ch[i]);
}

static KRig *kRigOf(const char *id, int make, Node *c) {
    for (int i = 0; i < nKRG; i++)
        if (KRG[i]->id == id) return KRG[i];
    if (!make) return NULL;
    Obj *o = obj_get(id);
    if (!o) RT(c, "오브젝트 '%s' 이(가) 없습니다", id);
    KRig *G = jb_calloc(sizeof(KRig));
    G->id = id;
    G->d3 = o->m3 != NULL;
    kObjP(o, G->P0);
    memcpy(G->lastP, G->P0, sizeof G->P0);
    memcpy(G->Rw, KI9, sizeof KI9);
    if (o->m3) rotMat(o->m3->rot, G->lastR);
    else kRz(o->angle, G->lastR);
    kRigSnapAll(G, o);
    KRG = jb_realloc(KRG, sizeof(KRig *) * (nKRG + 1));
    KRG[nKRG++] = G;
    return G;
}
