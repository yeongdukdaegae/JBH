/* gfx/g14_keframe.c — 사용자 라이브러리 오브젝트 접근 · KefRame (키프레임 · 뼈 · 카메라 애니메이션)
 * gfx.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- 사용자 라이브러리 (JDH) 의 오브젝트 접근 — "objects.read" · "objects.write" (에디터의 JBEXT 와 같은 뜻) ---------- */
extern void jdh__fail(const char *fmt, ...);
static Obj *xobj(const char *id) { if (!objOn || !id) return NULL; Obj *o = obj_get(jb_in(id)); if (o && o->kind == OK_TEXT) fitText(o); return o; }
static Obj *xobjW(const char *id) { Obj *o = xobj(id); if (!o) jdh__fail("오브젝트 '%s' 이(가) 없습니다", id ? id : ""); return o; }
static int xout(const double *m, double *a, double *b) { if (a) *a = m[0]; if (b) *b = m[1]; return 1; }
static int xstr(const char *v, char *out, int n) { if (out && n > 0) snprintf(out, (size_t)n, "%s", v); return (int)strlen(v); }
int jdh_obj_exists(const char *id) { return xobj(id) != NULL; }
int jdh_obj_pos(const char *id, double *x, double *y) { Obj *o = xobj(id); return o ? xout(o->pos, x, y) : 0; }
int jdh_obj_scale(const char *id, double *w, double *h) { Obj *o = xobj(id); return o ? xout(o->scale, w, h) : 0; }
int jdh_obj_vel(const char *id, double *x, double *y) { Obj *o = xobj(id); return o ? xout(o->vel, x, y) : 0; }
int jdh_obj_color(const char *id, char *out, int n) { Obj *o = xobj(id); return o ? xstr(o->color, out, n) : -1; }
int jdh_obj_text(const char *id, char *out, int n) { Obj *o = xobj(id); return o && o->kind == OK_TEXT ? xstr(o->text ? o->text : "", out, n) : -1; }
void jdh_obj_set_pos(const char *id, double x, double y) { Obj *o = xobjW(id); double m[2] = {x, y}; if (isfinite(x) && isfinite(y)) setPos(o, m); }
void jdh_obj_set_scale(const char *id, double w, double h) { Obj *o = xobjW(id); double m[2] = {w, h}; if (isfinite(w) && isfinite(h)) setScale(o, m); }
void jdh_obj_set_vel(const char *id, double x, double y) { Obj *o = xobjW(id); if (!isfinite(x) || !isfinite(y)) return; o->vel[0] = x; o->vel[1] = y; physKick(o); }
void jdh_obj_set_color(const char *id, const char *c) {
    Obj *o = xobjW(id);
    if (!c || !jb_hex_ok(c)) jdh__fail("색은 헥스코드여야 합니다 (예: \"#ff8800\") — 받은 값: \"%s\"", c ? c : "");
    const char *h = c[0] == '#' ? c + 1 : c; char cl[8];
    if (strlen(h) == 3) snprintf(cl, 8, "#%c%c%c%c%c%c", h[0], h[0], h[1], h[1], h[2], h[2]); else snprintf(cl, 8, "#%s", h);
    if (strcmp(cl, o->color)) { strcpy(o->color, cl); redraw(); }
}
void jdh_obj_set_text(const char *id, const char *t) {
    Obj *o = xobjW(id);
    if (o->kind != OK_TEXT) jdh__fail("'%s' 은(는) 글자 오브젝트가 아니라 Text 가 없습니다 (dis.setText 로 만든 오브젝트만)", o->id);
    if (!t) t = "";
    if (strcmp(o->text, t)) { free(o->text); o->text = jb_strdup(t); redraw(); }
}
void jdh__redraw(void) { redraw(); }

void gfx_init(void) { ID_CAM_DEFAULT = jb_in("cam.default"); }
void gfx_end(void) { au_stop_all(); }
#ifdef JB_WASM
int gfx_co_entry(void (*fn)(void *), void *ud) { if (fn == instRun) { instRun(ud); return 1; } return 0; }   /* run.c 의 rt_co_entry */
#endif

/* ======================= KefRame (키프레임 · 애니메이션 · 뼈 · wakppuBall 하위 · Use KefRame call kef;) =======================
 *   경로: 포인트 (dis.setPoint · oje.setPoint) → kef.setKeyFrame → kef.setObjKef([kf…], "obj", "route") — 오브젝트는 첫 키프레임에서 지금 자리만큼 떨어진 채 따라감
 *         경로 = 키프레임을 잇는 꺾은선 · setMiddlePoint = 두 키프레임 사이에 끼움 · setCurve = 세 점을 지나는 y = A + B(x − C)ⁿ (1 = 원호)
 *         moveasKef = 경로를 따라 (접선 방향 빠르기 · 이징) 움직임 — 그 프레임의 경로 이동량만 더함 (충돌 · 코드로 밀린 만큼은 그대로 남음)
 *   애니메이션: setAnim (받는 오브젝트) · setPoint (ms) · setPointMovement (1 위치 · 2 회전 · 3 크기 · 4 피벗 — 절대값) · playAnim · stopAnim · setSpeed
 *         값은 '쉼 틀' (setAnim 때의 자리) 기준 — 오브젝트 (묶음) 가 물리 · 코드로 움직이면 그만큼 틀이 따라감
 *         파트 = "묶음.부분" (예: ParkHakDong.Head → 오브젝트 Head) · 묶음 파트는 그 안 부분을 모두 함께 · 겹치면 나중에 시작한 애니메이션이 이김
 *   뼈: setBone(부모, 자식, 강도) — 자식이 부모 파트의 움직임을 강도만큼 따라감 (1 = 그대로 · 0 = 안 따라감)
 *   이벤트: 지난 포인트 · 키프레임 id 를 그 오브젝트의 대기열에 (kef.event("id") 가 하나씩 꺼냄 · 없으면 "") */
typedef struct { const char *id; double v[3]; const char *part; int col; } KVec;   /* part = setVectorOf (그 파트를 따라감) */
typedef struct { const char *id; int h, n; const char *q[64]; } KEvq;
typedef struct { const char *a, *b, *c; double n; } KCurve;
typedef struct { const char *a, *b, *m; } KMid;
typedef struct { const char *id, *obj; const char **kf; int nk; double off[3]; double s; int moving, ease; double s0, s1, t0, dur; } KRoute;
typedef struct { const char *part; const char *p1, *p2; int ty, ease; double a[3], b[3]; const char *axis; double ang; double t1, t2; } KTrack;
typedef struct { const char *id, *owner; const char **pid; double *pms; int np; KTrack *tr; int ntr; const char *anchor; double speed, clean; } KAnim;   /* clean = setClearMotion 창 반지름 ms (0 = 끔 · 0.9.10) */
typedef struct { const char *id; double c0[3], Q0[9], s0[3]; } KLeaf;
typedef struct { const char *oid; int isGrp; double o0[3], G0[9], pivDef[3]; int *li, nli; } KPart;
typedef struct { const char *id; int d3; double P0[3], Rw[9], tw[3], lastP[3], lastR[9]; KLeaf *L; int nl; KPart *P; int np; const char **anims; int nanims; } KRig;
typedef struct { const char *id; KRig *rig; int n; int *li; double (*c)[3], (*Q)[9], (*s)[3]; } KPose;
typedef struct { KRig *rig; KAnim *A; const char *aid; double t; int alive, dir; const char **up; double *pt; int nup; KPose *to; double (*fc)[3], (*fQ)[9], (*fs)[3]; double pms, pt0; } KInst;
typedef struct { const char *a, *b; double k; } KBone;
typedef struct { const char *id; double sp; } KSpd;
static KVec *KV; static int nKV; static const char **KKF; static int nKKF; static KEvq *KEQ; static int nKEQ;
static KCurve *KCV; static int nKCV; static KMid *KMD; static int nKMD; static KRoute *KRT; static int nKRT;
static KAnim *KAN; static int nKAN; static KRig **KRG; static int nKRG; static KPose *KPS; static int nKPS;
static KInst *KIN; static int nKIN; static KBone *KBN; static int nKBN; static KSpd *KSP; static int nKSP; static double kefLast = -1;
#define KGROW(arr, n) (arr = jb_realloc(arr, sizeof(*(arr)) * ((n) + 1)), memset(&(arr)[n], 0, sizeof(*(arr))), &(arr)[(n)++])
static const double KI9[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
static void kefEmit(const char *obj, const char *ev) {
    KEvq *q = NULL; for (int i = 0; i < nKEQ; i++) if (KEQ[i].id == obj) { q = &KEQ[i]; break; }
    if (!q) { q = KGROW(KEQ, nKEQ); q->id = obj; }
    if (q->n == 64) { q->h = (q->h + 1) % 64; q->n--; }   /* 가득 차면 가장 오래된 것을 버림 */
    q->q[(q->h + q->n) % 64] = ev; q->n++;
}
static const double *kVecOf(const char *id);
Value kef_query(Node *e, Env *env) {   /* kef.event("id") · kef.vec.id.X */
    if (e->kefQ == 2) { const double *v = kVecOf(jb_in(e->args.v[0]->str)); if (!v) RT(e, "벡터 '%s' 이(가) 없습니다 (kef.setVector … 로 먼저 만듭니다)", e->args.v[0]->str); return v_num(v[e->args.v[1]->str[0] - 'X']); }
    char *s = strArg(e->args.v[0], env); const char *id = jb_in(s); free(s);
    for (int i = 0; i < nKEQ; i++) if (KEQ[i].id == id && KEQ[i].n) { const char *r = KEQ[i].q[KEQ[i].h]; KEQ[i].h = (KEQ[i].h + 1) % 64; KEQ[i].n--; return v_str(r); }
    return v_str("");
}
static int kIsKf(const char *id) { for (int i = 0; i < nKKF; i++) if (KKF[i] == id) return 1; return 0; }
static void kObjP(Obj *o, double *p) { p[0] = o->pos[0]; p[1] = o->pos[1]; p[2] = o->m3 ? o->m3->z : 0; }
static int kPt(const char *id, double *p) { Obj *o = obj_get(id); if (!o) return 0; kObjP(o, p); return 1; }
static void kMoveBy(Obj *o, const double *d) {
    if (o->m3) bodyMove(o, d); else movePos(o, o->pos[0] + d[0], o->pos[1] + d[1]);
    redraw();
}
static Obj *kMakePt(const char *id, const double *p, Node *c) {
    Obj *o = obj_get(id);
    if (o) { double q[3], d[3]; kObjP(o, q); for (int a = 0; a < 3; a++) d[a] = p[a] - q[a]; if (!o->m3) d[2] = 0; kMoveBy(o, d); return o; }
    if (*skf(SCN) & 8) { o = obj_new(id, OK_M3D); o->m3 = jb_calloc(sizeof(M3)); o->m3->point = 1; o->m3->sz = 1; o->m3->z = p[2]; }
    else o = obj_new(id, OK_NONE);
    o->scale[0] = o->scale[1] = 1; o->pos[0] = p[0]; o->pos[1] = p[1]; obj_set(o); born(o, c); redraw(); return o;
}
static int kefDisPoint(Node *c, Env *env) {   /* dis.setPoint([x, y], "id") — 보이지 않는 2D 포인트 (다시 쓰면 옮김) */
    const char *id = idArg(c, 0, env); double p[3] = {0, 0, 0}; mat12(c->args.v[1], env, p);
    if (!*id) RT(c, "오브젝트 id 가 비어 있습니다");
    if (strchr(id, '<') || strchr(id, '>')) RT(c, "id 에 < > 는 쓸 수 없습니다");
    Obj *o = obj_get(id); if (o && o->kind != OK_NONE) RT(c, "'%s' 은(는) 이미 포인트가 아닌 오브젝트입니다", id);
    kMakePt(id, p, c); return S_OK;
}
/* ---- 작은 수학 ---- */
static void kAxR(const double *ax, double deg, double *R) {
    double L = sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]); if (L < 1e-12) { memcpy(R, KI9, sizeof KI9); return; }
    double k[3] = {ax[0] / L, ax[1] / L, ax[2] / L}, a = deg * D2R, c = cos(a), s = sin(a), t = 1 - c;
    double M[9] = {t * k[0] * k[0] + c, t * k[0] * k[1] - s * k[2], t * k[0] * k[2] + s * k[1], t * k[0] * k[1] + s * k[2], t * k[1] * k[1] + c, t * k[1] * k[2] - s * k[0], t * k[0] * k[2] - s * k[1], t * k[1] * k[2] + s * k[0], t * k[2] * k[2] + c};
    memcpy(R, M, sizeof M);
}
static void kRotPow(const double *R, double k, double *O) {   /* 회전 R 을 k 만큼 (축은 같고 각만 k 배) */
    double tr = R[0] + R[4] + R[8], c = (tr - 1) / 2; if (c > 1) c = 1; if (c < -1) c = -1; double a = acos(c);
    if (a < 1e-9) { memcpy(O, KI9, sizeof KI9); return; }
    double ax[3] = {R[7] - R[5], R[2] - R[6], R[3] - R[1]}, L = sqrt(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
    if (L < 1e-9) {   /* 180° 가까이: 대각에서 축 */
        ax[0] = sqrt(fmax(0, (R[0] + 1) / 2)); ax[1] = sqrt(fmax(0, (R[4] + 1) / 2)); ax[2] = sqrt(fmax(0, (R[8] + 1) / 2));
        if (R[1] < 0) ax[1] = -ax[1]; if (R[2] < 0) ax[2] = -ax[2];
    }
    kAxR(ax, a / D2R * k, O);
}
static void kRz(double deg, double *R) { double a = deg * D2R, c = cos(a), s = sin(a); double M[9] = {c, -s, 0, s, c, 0, 0, 0, 1}; memcpy(R, M, sizeof M); }
static void kGet(Obj *o, double *c, double *Q, double *s) {
    kObjP(o, c);
    if (o->m3) { rotMat(o->m3->rot, Q); s[0] = o->scale[0]; s[1] = o->scale[1]; s[2] = o->m3->sz; }
    else { kRz(o->angle, Q); s[0] = o->scale[0]; s[1] = o->scale[1]; s[2] = 1; }
}
static void kSet(Obj *o, const double *c, const double *Q, const double *s) {
    if (o->m3) {
        if (o->m3->body) {   /* 크기 (type 3) 를 충돌 크기에도 — 상자 · 공 · 무게 중심 어긋남 */
            M3 *m = o->m3; double s0[3] = {o->scale[0], o->scale[1], m->sz}, r[3];
            for (int a = 0; a < 3; a++) r[a] = fabs(s0[a]) > 1e-12 ? fabs(s[a] / s0[a]) : 1;
            if (fabs(r[0] - 1) + fabs(r[1] - 1) + fabs(r[2] - 1) > 1e-12) {
                for (int a = 0; a < 3; a++) { m->bsize[a] *= r[a]; m->boff[a] *= r[a]; }
                m->brad *= cbrt(r[0] * r[1] * r[2]);
            }
        }
        o->pos[0] = c[0]; o->pos[1] = c[1]; o->m3->z = c[2];
        double R0[9], df = 0; rotMat(o->m3->rot, R0); for (int q = 0; q < 9; q++) df = fmax(df, fabs(R0[q] - Q[q])); if (df > 1e-9) rotEul(Q, o->m3->rot);
        o->scale[0] = s[0]; o->scale[1] = s[1]; o->m3->sz = s[2];
    } else { movePos(o, c[0], c[1]); o->angle = atan2(Q[3], Q[0]) / D2R; o->scale[0] = s[0]; o->scale[1] = s[1]; }
}
/* ---- 경로 ---- */
static int kExpand(KRoute *R, const char **E, int cap) {   /* 키프레임 목록 + setMiddlePoint 로 끼운 점 */
    int n = 0;
    for (int i = 0; i < R->nk && n < cap; i++) {
        E[n++] = R->kf[i];
        if (i + 1 < R->nk) for (int m = 0; m < nKMD && n < cap; m++)
            if ((KMD[m].a == R->kf[i] && KMD[m].b == R->kf[i + 1]) || (KMD[m].b == R->kf[i] && KMD[m].a == R->kf[i + 1])) { E[n++] = KMD[m].m; break; }
    }
    return n;
}
static double kPw(double d, double n) { if (n == floor(n)) return pow(d, n); return d > 0 ? pow(d, n) : NAN; }
static double kFitR(const double *xs, const double *ys, double n, double C) {   /* A 를 지운 식: (yb − ya)(fc − fa) − (yc − ya)(fb − fa) = 0 (나눗셈 없음) */
    double fa = kPw(xs[0] - C, n), fb = kPw(xs[1] - C, n), fc = kPw(xs[2] - C, n);
    double r = (ys[1] - ys[0]) * (fc - fa) - (ys[2] - ys[0]) * (fb - fa), sc = fabs(fc - fa) + fabs(fb - fa);
    return isfinite(r) && sc > 0 ? r / sc : NAN;
}
static int kFit(const double *xs, const double *ys, double n, double *A, double *B, double *Cc) {   /* y = A + B (x − C)ⁿ 가 세 점을 지나게 */
    double lo = fmin(xs[0], fmin(xs[1], xs[2])), hi = fmax(xs[0], fmax(xs[1], xs[2])), sp = hi - lo; if (sp < 1e-9) return 0;
    double cmin = lo - 60 * sp, cmax = n == floor(n) ? hi + 60 * sp : lo - 1e-9 * sp, best = 1e300;
    int N = 6000, ok = 0; double pc = 0, pr = NAN;
    for (int i = 0; i <= N; i++) {
        double C = cmin + (cmax - cmin) * i / N, r = (n < 0 && C > lo - 1e-9 && C < hi + 1e-9) ? NAN : kFitR(xs, ys, n, C);   /* 유리곡선: 사이에 극 (끊김) 이 없어야 */
        if (isfinite(r) && isfinite(pr) && ((r <= 0) != (pr <= 0))) {
            double l = pc, h = C, rl = pr;
            for (int it = 0; it < 80; it++) { double m = (l + h) / 2, rm = kFitR(xs, ys, n, m); if (!isfinite(rm)) break; if ((rm <= 0) == (rl <= 0)) { l = m; rl = rm; } else h = m; }
            double m = (l + h) / 2, fa = kPw(xs[0] - m, n), fb = kPw(xs[1] - m, n), fc = kPw(xs[2] - m, n), b;
            b = fabs(fc - fa) > fabs(fb - fa) ? (ys[2] - ys[0]) / (fc - fa) : (ys[1] - ys[0]) / (fb - fa);
            double a = ys[0] - b * fa, err = fabs(a + b * fb - ys[1]) + fabs(a + b * fc - ys[2]);
            if (isfinite(err) && err < best && err < 1e-6 * (1 + sp + fabs(ys[1]) + fabs(ys[2]))) { best = err; *A = a; *B = b; *Cc = m; ok = 1; }
        }
        pc = C; pr = r;
    }
    return ok;
}
static int kCurvePts(const double *a, const double *b, const double *c, double n, double (*out)[3], int *mid) {   /* a → b → c 를 잇는 곡선 점 (a 빼고 c 까지) · b 의 자리 = out[*mid] */
    const int H = 24; int k = 0; double ab[3], ac[3], nrm[3];
    for (int q = 0; q < 3; q++) { ab[q] = b[q] - a[q]; ac[q] = c[q] - a[q]; }
    cross3(ab, ac, nrm); double nl = sqrt(dot3g(nrm, nrm));
    if (nl < 1e-9) return 0;   /* 한 줄 위 = 곧은 선 */
    for (int q = 0; q < 3; q++) nrm[q] /= nl;
    if (n == 1) {   /* 원호: 외접원 (a → b → c 가 n = ab × ac 둘레로 도는 쪽이라 각은 0 < θb < θc) */
        double ab2 = dot3g(ab, ab), ac2 = dot3g(ac, ac), u[3], w[3], cc[3], x1[3], x2[3];
        cross3(nrm, ab, x1); cross3(ac, nrm, x2); for (int q = 0; q < 3; q++) cc[q] = (ac2 * x1[q] + ab2 * x2[q]) / (2 * nl);
        double R = sqrt(dot3g(cc, cc)); if (R < 1e-9) return 0;
        for (int q = 0; q < 3; q++) u[q] = -cc[q] / R; cross3(nrm, u, w);
        double pb[3], pcv[3]; for (int q = 0; q < 3; q++) { pb[q] = ab[q] - cc[q]; pcv[q] = ac[q] - cc[q]; }
        double thb = atan2(dot3g(pb, w), dot3g(pb, u)), thc = atan2(dot3g(pcv, w), dot3g(pcv, u));
        if (thb < 0) thb += 2 * M_PI; if (thc < 0) thc += 2 * M_PI; if (thc < thb) thc += 2 * M_PI;
        for (int i = 1; i <= 2 * H; i++) {
            double th = i <= H ? thb * i / H : thb + (thc - thb) * (i - H) / H;
            for (int q = 0; q < 3; q++) out[k][q] = a[q] + cc[q] + R * (cos(th) * u[q] + sin(th) * w[q]);
            if (i == H) { *mid = k; for (int q = 0; q < 3; q++) out[k][q] = b[q]; } if (i == 2 * H) for (int q = 0; q < 3; q++) out[k][q] = c[q];
            k++;
        }
        return k;
    }
    /* 평면 안 틀: y = 세계 위쪽 (2D 는 화면 y) 을 평면에 비춘 쪽 · x = y × n */
    double up[3] = {0, 1, 0}, yv[3], xv[3]; double d = dot3g(up, nrm); for (int q = 0; q < 3; q++) yv[q] = up[q] - d * nrm[q];
    double yl = sqrt(dot3g(yv, yv)); if (yl < 1e-6) { double f[3] = {0, 0, 1}; d = dot3g(f, nrm); for (int q = 0; q < 3; q++) yv[q] = f[q] - d * nrm[q]; yl = sqrt(dot3g(yv, yv)); }
    for (int q = 0; q < 3; q++) yv[q] /= yl; cross3(yv, nrm, xv);
    double xs[3] = {0, dot3g(ab, xv), dot3g(ac, xv)}, ys[3] = {0, dot3g(ab, yv), dot3g(ac, yv)}, A, B, C;
    if (!kFit(xs, ys, n, &A, &B, &C)) return -1;
    for (int seg = 0; seg < 2; seg++) {
        double x0 = xs[seg], x1 = xs[seg + 1];
        for (int i = 1; i <= H; i++) { double x = x0 + (x1 - x0) * i / H, y = A + B * kPw(x - C, n); for (int q = 0; q < 3; q++) out[k][q] = a[q] + x * xv[q] + y * yv[q]; if (seg == 0 && i == H) { *mid = k; for (int q = 0; q < 3; q++) out[k][q] = b[q]; } if (seg == 1 && i == H) for (int q = 0; q < 3; q++) out[k][q] = c[q]; k++; }
    }
    return k;
}
static double kCurveN(const char *a, const char *b, const char *c) { for (int i = nKCV - 1; i >= 0; i--) if (KCV[i].a == a && KCV[i].b == b && KCV[i].c == c) return KCV[i].n; return 0; }
/* 경로 꺾은선 (P · 누적 길이 S) · 키프레임 (E) 마다 꺾은선 자리 (V) */
static double (*KPP)[3]; static double *KPS_; static int capKP;
static int kPath(KRoute *R, const char **E, int *nE, int *V) {
    *nE = kExpand(R, E, 256); int n = 0;
    if (capKP < *nE * 50 + 4) { capKP = *nE * 50 + 4; KPP = jb_realloc(KPP, sizeof(*KPP) * capKP); KPS_ = jb_realloc(KPS_, sizeof(double) * capKP); }
    for (int i = 0; i < *nE; i++) {
        double p[3] = {0, 0, 0}; kPt(E[i], p);
        if (i == 0) { memcpy(KPP[n], p, sizeof p); V[0] = n++; }
        if (i + 2 < *nE) {
            double cn = kCurveN(E[i], E[i + 1], E[i + 2]);
            if (cn != 0) {
                double b[3] = {0, 0, 0}, c[3] = {0, 0, 0}; kPt(E[i + 1], b); kPt(E[i + 2], c); int mid = 0;
                int k = kCurvePts(p, b, c, cn, KPP + n, &mid);
                if (k > 0) { V[i + 1] = n + mid; n += k; V[i + 2] = n - 1; i++; continue; }
            }
        }
        if (i + 1 < *nE) { double q[3] = {0, 0, 0}; kPt(E[i + 1], q); memcpy(KPP[n], q, sizeof q); V[i + 1] = n++; }
    }
    KPS_[0] = 0; for (int i = 1; i < n; i++) { double d[3]; for (int q = 0; q < 3; q++) d[q] = KPP[i][q] - KPP[i - 1][q]; KPS_[i] = KPS_[i - 1] + sqrt(dot3g(d, d)); }
    return n;
}
static void kPathAt(int n, double s, double *p) {
    if (n <= 0) { p[0] = p[1] = p[2] = 0; return; }
    if (s <= 0 || n == 1) { memcpy(p, KPP[0], sizeof(double) * 3); return; }
    if (s >= KPS_[n - 1]) { memcpy(p, KPP[n - 1], sizeof(double) * 3); return; }
    int lo = 0, hi = n - 1; while (hi - lo > 1) { int m = (lo + hi) / 2; if (KPS_[m] <= s) lo = m; else hi = m; }
    double L = KPS_[hi] - KPS_[lo], k = L > 1e-12 ? (s - KPS_[lo]) / L : 0; for (int q = 0; q < 3; q++) p[q] = KPP[lo][q] + (KPP[hi][q] - KPP[lo][q]) * k;
}
static KRoute *kRouteOf(const char *id) { for (int i = 0; i < nKRT; i++) if (KRT[i].id == id) return &KRT[i]; return NULL; }
static void kRouteStep(double now) {
    for (int r = 0; r < nKRT; r++) {
        KRoute *R = &KRT[r]; if (!R->moving) continue;
        Obj *o = obj_get(R->obj); if (!o) { R->moving = 0; continue; }
        const char *E[256]; int V[256], nE, n = kPath(R, E, &nE, V);
        double k = R->dur > 0 ? (now - R->t0) / R->dur : 1; if (k > 1) k = 1; if (k < 0) k = 0;
        double q = R->ease > 0 && k < 1 ? jb_ease(R->ease, k) : k, sN = R->s0 + (R->s1 - R->s0) * q, sO = R->s, a[3], b[3];
        kPathAt(n, sO, a); kPathAt(n, sN, b); double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        if (d[0] || d[1] || d[2]) kMoveBy(o, d);
        for (int i = 0; i < nE; i++) { double sk = KPS_[V[i]]; if ((sN > sO && sk > sO && sk <= sN) || (sN < sO && sk < sO && sk >= sN)) kefEmit(R->obj, E[i]); }
        R->s = sN; if (k >= 1) R->moving = 0;
    }
}
/* ---- 애니메이션 · 뼈 ---- */
static KAnim *kAnimOf(const char *id) { for (int i = 0; i < nKAN; i++) if (KAN[i].id == id) return &KAN[i]; return NULL; }
static double kPartSpeed(const char *p) { for (int i = 0; i < nKSP; i++) if (KSP[i].id == p) return KSP[i].sp; return 1; }
static Obj *kPartObj(const char *part);
static const double *kVecOf(const char *id) {
    for (int i = 0; i < nKV; i++) if (KV[i].id == id) {
        KVec *K = &KV[i]; Obj *o = K->part ? kPartObj(K->part) : NULL;
        if (o) { double R[9]; if (o->m3) rotMat(o->m3->rot, R); else kRz(o->angle, R); for (int q = 0; q < 3; q++) K->v[q] = R[q * 3 + K->col]; }
        return K->v;
    }
    return NULL;
}
static void kRestOf(KRig *G, const double *c, const double *Q, double *cr, double *Qr) {   /* 세계 → 쉼 틀 (W⁻¹) */
    double d[3]; for (int q = 0; q < 3; q++) d[q] = c[q] - G->P0[q] - G->tw[q];
    mvRT(G->Rw, d, cr); for (int q = 0; q < 3; q++) cr[q] += G->P0[q];
    if (Qr) m9tmul(G->Rw, Q, Qr);
}
static int kLeafIx(KRig *G, Obj *o) {
    for (int i = 0; i < G->nl; i++) if (G->L[i].id == o->id) return i;
    KLeaf *L = KGROW(G->L, G->nl); L->id = o->id; double c[3], Q[9]; kGet(o, c, Q, L->s0); kRestOf(G, c, Q, L->c0, L->Q0); return G->nl - 1;
}
static void kLeavesOf(KRig *G, Obj *o, int **li, int *n) {
    if (o->m3 && o->m3->grp) { JGrp *J = o->m3->grp; for (int i = 0; i < J->n; i++) kLeavesOf(G, J->ch[i], li, n); return; }
    *li = jb_realloc(*li, sizeof(int) * (*n + 1)); (*li)[(*n)++] = kLeafIx(G, o);
}
static Obj *kPartObj(const char *pid) { Obj *o = obj_get(pid); if (o) return o; const char *d = strchr(pid, '.'); return d ? obj_get(jb_in(d + 1)) : NULL; }
static KPart *kPartOf(KRig *G, const char *pid) {
    Obj *o = kPartObj(pid); if (!o) return NULL;
    for (int i = 0; i < G->np; i++) if (G->P[i].oid == o->id) return &G->P[i];
    KPart *P = KGROW(G->P, G->np); P->oid = o->id; P->isGrp = o->m3 && o->m3->grp;
    double c[3], Q[9], s[3]; kGet(o, c, Q, s); kRestOf(G, c, Q, P->o0, P->G0);
    if (o->m3 && !P->isGrp) for (int q = 0; q < 3; q++) P->pivDef[q] = o->m3->boff[q] + o->m3->bcom[q];
    kLeavesOf(G, o, &P->li, &P->nli); return P;
}
static void kRigSnapAll(KRig *G, Obj *o) { kPartOf(G, o->id); if (o->m3 && o->m3->grp) for (int i = 0; i < o->m3->grp->n; i++) kRigSnapAll(G, o->m3->grp->ch[i]); }
static KRig *kRigOf(const char *id, int make, Node *c) {
    for (int i = 0; i < nKRG; i++) if (KRG[i]->id == id) return KRG[i];
    if (!make) return NULL;
    Obj *o = obj_get(id); if (!o) RT(c, "오브젝트 '%s' 이(가) 없습니다", id);
    KRig *G = jb_calloc(sizeof(KRig)); G->id = id; G->d3 = o->m3 != NULL; kObjP(o, G->P0); memcpy(G->lastP, G->P0, sizeof G->P0);
    memcpy(G->Rw, KI9, sizeof KI9); if (o->m3) rotMat(o->m3->rot, G->lastR); else kRz(o->angle, G->lastR);
    kRigSnapAll(G, o);
    KRG = jb_realloc(KRG, sizeof(KRig *) * (nKRG + 1)); KRG[nKRG++] = G; return G;
}
static int kRigHas(KRig *G, const char *anim) { for (int i = 0; i < G->nanims; i++) if (G->anims[i] == anim) return 1; return 0; }
static void kRigAdd(KRig *G, const char *anim) { if (kRigHas(G, anim)) return; G->anims = jb_realloc(G->anims, sizeof(char *) * (G->nanims + 1)); G->anims[G->nanims++] = anim; }
static double kPointMs(KAnim *A, const char *p) { for (int i = 0; i < A->np; i++) if (A->pid[i] == p) return A->pms[i]; return NAN; }
static double kAnimMax(KAnim *A) { double m = 0; for (int i = 0; i < A->np; i++) m = fmax(m, A->pms[i]); return m; }
typedef struct { double A[9], t[3], Rot[9], f[3], piv[3]; int on; } KT;
static double kEaseK(int e, double k) { return e > 0 && k > 0 && k < 1 ? jb_ease(e, k) : k; }
/* 한 파트의 값 (type ty) 을 시각 t 에서: 처음 구간 전 = base · 구간 안 = 보간 · 구간 뒤 · 사이 = 마지막 끝값 */
static int kTrackVal(KAnim *A, const char *part, int ty, double t, double *v, int dim) {
    int got = 0; double best = -1e300;
    for (int i = 0; i < A->ntr; i++) {
        KTrack *T = &A->tr[i]; if (T->part != part || T->ty != ty) continue;
        double t1 = fmin(T->t1, T->t2), t2 = fmax(T->t1, T->t2);
        if (t < t1 || t1 < best) continue;   /* 시작이 가장 늦은 (지금보다 앞선) 구간 */
        best = t1; got = 1; double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1; if (k > 1) k = 1; k = kEaseK(T->ease, k);
        for (int q = 0; q < dim; q++) v[q] = T->a[q] + (T->b[q] - T->a[q]) * k;
    }
    return got;
}
/* ---- 모션 클리닝: kef.setClearMotion("애님") — 재생할 때 채널 값 (위치 · 회전 각 · 크기 · 피벗) 을 시간 창 (±KCLR ms · 이항 7 점 ≈ 가우스 σ 49 ms) 으로 평균
 *   키에서 꺾이는 빠르기 · 끊기는 이음새 · 짧은 떨림이 부드러워짐 · 처음 (0) 과 끝 (마지막 포인트) 에서는 창이 줄어 처음 · 끝 자세는 그대로 · 원본 키는 바뀌지 않음 (offClearMotion 으로 돌아감) */
#define KCLR 120.0
static const double KCW[7] = {1, 6, 15, 20, 15, 6, 1};
static double kClR(KAnim *A, double t) { if (!(A->clean > 0)) return 0; double mx = kAnimMax(A); return fmin(A->clean, fmin(t, mx - t)); }
static int kTrackValC(KAnim *A, const char *part, int ty, double t, double *v, int dim) {
    double r = kClR(A, t); if (!(r > 1e-6)) return kTrackVal(A, part, ty, t, v, dim);
    double base[3], acc[3] = {0, 0, 0}; int got = 0; memcpy(base, v, sizeof(double) * dim);
    for (int k = 0; k < 7; k++) { double tmp[3]; memcpy(tmp, base, sizeof(double) * dim); got |= kTrackVal(A, part, ty, t + (k - 3) * r / 3, tmp, dim); for (int q = 0; q < dim; q++) acc[q] += KCW[k] * tmp[q]; }
    if (got) for (int q = 0; q < dim; q++) v[q] = acc[q] / 64;
    return got;
}
static void kAxisVec(KRig *G, const char *ax, double *v) {
    v[0] = v[1] = v[2] = 0; if (!G->d3) { v[2] = 1; return; }
    if (!strcmp(ax, "X") || !strcmp(ax, "x")) v[0] = 1; else if (!strcmp(ax, "Y") || !strcmp(ax, "y")) v[1] = 1; else if (!strcmp(ax, "Z") || !strcmp(ax, "z")) v[2] = 1;
    else { const double *w = kVecOf(ax); if (w) memcpy(v, w, sizeof(double) * 3); }
}
static double kAxAng(KAnim *A, const char *part, const char *axis, double t) {   /* 그 축의 절대 각 — 시작 순으로: 각 구간의 시작각 = 같은 축의 앞 구간 끝각 (없으면 0) */
    double ang = 0, prevEnd = 0, best = -1e300; int zl = 0;   /* zl = 바로 앞이 길이 0 구간 (시작 각만 정함) → 같은 때 시작하는 구간을 이어서 */
    for (int pass = 0; pass < A->ntr; pass++) {
        KTrack *nx = NULL; double nt = 1e300;
        for (int i = 0; i < A->ntr; i++) { KTrack *T = &A->tr[i]; if (T->part != part || T->ty != 2 || T->axis != axis) continue; double t1 = fmin(T->t1, T->t2), len = fabs(T->t2 - T->t1); if ((t1 > best || (zl && t1 == best && len > 0)) && (t1 < nt || (t1 == nt && len == 0 && nx && nx->t1 != nx->t2))) { nt = t1; nx = T; } }
        if (!nx) break; best = nt; zl = nx->t1 == nx->t2;
        double t1 = fmin(nx->t1, nx->t2), t2 = fmax(nx->t1, nx->t2);
        if (t < t1) break;
        double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1; if (k > 1) k = 1; k = kEaseK(nx->ease, k);
        ang = prevEnd + (nx->ang - prevEnd) * k; prevEnd = nx->ang;
    }
    return ang;
}
static double kAxAngC(KAnim *A, const char *part, const char *axis, double t) {
    double r = kClR(A, t); if (!(r > 1e-6)) return kAxAng(A, part, axis, t);
    double acc = 0; for (int k = 0; k < 7; k++) acc += KCW[k] * kAxAng(A, part, axis, t + (k - 3) * r / 3); return acc / 64;
}
static void kRotAt(KRig *G, KAnim *A, const char *part, double t, double *R) {   /* 축마다 (처음 나온 차례) 절대 각 보간 → 곱 */
    memcpy(R, KI9, sizeof KI9); const char *axes[16]; int na = 0;
    for (int i = 0; i < A->ntr && na < 16; i++) { KTrack *T = &A->tr[i]; if (T->part != part || T->ty != 2) continue; int f = 0; for (int j = 0; j < na; j++) if (axes[j] == T->axis) f = 1; if (!f) axes[na++] = T->axis; }
    for (int j = 0; j < na; j++) {
        double ang = kAxAngC(A, part, axes[j], t), ax[3], Rj[9], T9[9]; kAxisVec(G, axes[j], ax); kAxR(ax, ang, Rj); m9mul(Rj, R, T9); memcpy(R, T9, sizeof T9);
    }
}
static int kHasTrack(KAnim *A, const char *part) { for (int i = 0; i < A->ntr; i++) if (A->tr[i].part == part) return 1; return 0; }
static void kOwnT(KRig *G, KAnim *A, const char *part, double t, KT *T) {
    KPart *P = kPartOf(G, part); memset(T, 0, sizeof *T); memcpy(T->A, KI9, sizeof KI9); memcpy(T->Rot, KI9, sizeof KI9); T->f[0] = T->f[1] = T->f[2] = 1; if (!P) return;
    double piv[3]; memcpy(piv, P->pivDef, sizeof piv); double p[3]; memcpy(p, P->o0, sizeof p); double sc[3] = {1, 1, 1};
    if (A) { kTrackValC(A, part, 4, t, piv, 3); kTrackValC(A, part, 1, t, p, 3); if (kTrackValC(A, part, 3, t, sc, 3)) { Obj *o = kPartObj(part); if (o && !P->isGrp) { double s0[3] = {o->scale[0], o->scale[1], o->m3 ? o->m3->sz : 1}; KLeaf *L = &G->L[P->li[0]]; memcpy(s0, L->s0, sizeof s0); for (int q = 0; q < 3; q++) sc[q] = fabs(s0[q]) > 1e-12 ? sc[q] / s0[q] : 1; } } kRotAt(G, A, part, t, T->Rot); }
    if (!G->d3) p[2] = P->o0[2];
    double pw[3]; mvR(P->G0, piv, pw); for (int q = 0; q < 3; q++) T->piv[q] = P->o0[q] + pw[q];
    double D[9] = {sc[0], 0, 0, 0, sc[1], 0, 0, 0, sc[2]}, X[9], S[9]; m9mul(P->G0, D, X); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) S[i * 3 + j] = X[i * 3] * P->G0[j * 3] + X[i * 3 + 1] * P->G0[j * 3 + 1] + X[i * 3 + 2] * P->G0[j * 3 + 2];
    m9mul(T->Rot, S, T->A); double Ap[3]; mvR(T->A, T->piv, Ap);
    for (int q = 0; q < 3; q++) T->t[q] = -Ap[q] + T->piv[q] + (p[q] - P->o0[q]);
    memcpy(T->f, sc, sizeof sc); T->on = 1;
}
/* ---- 뼈 = 계층: 코드로 부모 파트를 옮기거나 돌리면 뼈 자식이 (강도만큼) 관절 둘레로 따라옴 · 묶음이면 안의 것 전부 ---- */
static int kBoneKids(Obj *o) { if (!o || !nKBN) return 0; for (int b = 0; b < nKBN; b++) if (KBN[b].k > 0 && kPartObj(KBN[b].a) == o) return 1; return 0; }
static void kXfLeaf(Obj *c, const double *Rk, const double *J, const double *dJ) {   /* c (묶음이면 안의 것 전부) 를 J 둘레로 Rk 만큼 돌리고 dJ 만큼 옮김 */
    if (!c || !c->m3) return;
    if (c->m3->grp) { for (int i = 0; i < c->m3->grp->n; i++) kXfLeaf(c->m3->grp->ch[i], Rk, J, dJ); return; }
    double x[3] = {c->pos[0] - J[0], c->pos[1] - J[1], c->m3->z - J[2]}, y[3], R0[9], R1[9]; mvR(Rk, x, y);
    c->pos[0] = J[0] + y[0] + dJ[0]; c->pos[1] = J[1] + y[1] + dJ[1]; c->m3->z = J[2] + y[2] + dJ[2];
    rotMat(c->m3->rot, R0); m9mul(Rk, R0, R1); rotEul(R1, c->m3->rot);
}
static void kBoneFollow(Obj *o, const double *p0, const double *r0, int depth) {
    if (depth > 32) return;
    double R0[9], R1[9], R0T[9], Rd[9], loc[3] = {o->m3->boff[0] + o->m3->bcom[0], o->m3->boff[1] + o->m3->bcom[1], o->m3->boff[2] + o->m3->bcom[2]}, w0[3], J0[3], J1[3], d[3], e[3];
    rotMat(r0, R0); rotMat(o->m3->rot, R1); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) R0T[i * 3 + j] = R0[j * 3 + i]; m9mul(R1, R0T, Rd);
    mvR(R0, loc, w0); for (int q = 0; q < 3; q++) J0[q] = p0[q] + w0[q];   /* 부모 피벗 (관절) 의 옛 자리 → 새 자리 */
    double p1[3] = {o->pos[0], o->pos[1], o->m3->z}; for (int q = 0; q < 3; q++) d[q] = J0[q] - p0[q]; mvR(Rd, d, e); for (int q = 0; q < 3; q++) J1[q] = p1[q] + e[q];
    for (int b = 0; b < nKBN; b++) {
        if (KBN[b].k <= 0 || kPartObj(KBN[b].a) != o) continue; Obj *c = kPartObj(KBN[b].b); if (!c || c == o || !c->m3) continue;
        double k = fmin(KBN[b].k, 1), Rk[9], dJ[3]; kRotPow(Rd, k, Rk); for (int q = 0; q < 3; q++) dJ[q] = k * (J1[q] - J0[q]);
        double cp0[3] = {c->pos[0], c->pos[1], c->m3->z}, cr0[3]; memcpy(cr0, c->m3->rot, sizeof cr0);
        kXfLeaf(c, Rk, J0, dJ); if (c->m3->grp) grpCalc(c); grpCalcUp(c->m3->grp ? c : c);
        if (kBoneKids(c)) kBoneFollow(c, cp0, cr0, depth + 1);
    }
}
static int emuUnder(Obj *o, Obj *top) { for (; o; o = o->m3 ? o->m3->gpar : NULL) if (o == top) return 1; return 0; }
static void emuBones(Obj *top, char *out, int cap, int *L) {
    for (int b = 0; b < nKBN && *L < cap - 300; b++) { Obj *a = kPartObj(KBN[b].a), *c = kPartObj(KBN[b].b); if (!a || !c || !emuUnder(a, top) || !emuUnder(c, top)) continue;
        *L += snprintf(out + *L, cap - *L, "\nbone\t%s\t%s\t%g", KBN[b].a, KBN[b].b, KBN[b].k); }
}
static const char *kBoneParent(const char *child, double *k) { for (int i = 0; i < nKBN; i++) if (KBN[i].b == child) { *k = KBN[i].k; return KBN[i].a; } return NULL; }
static void kCompose(const KT *P, double k, const double *J, KT *C) {   /* C = P^k ∘ C (뼈: 관절 J 기준) */
    double Rk[9], TJ[3], tk[3]; kRotPow(P->Rot, k, Rk); mvR(P->A, J, TJ);
    double tg[3]; for (int q = 0; q < 3; q++) tg[q] = J[q] + k * (TJ[q] + P->t[q] - J[q]);
    double RJ[3]; mvR(Rk, J, RJ); for (int q = 0; q < 3; q++) tk[q] = tg[q] - RJ[q];
    double A2[9], R2[9], t2[3]; m9mul(Rk, C->A, A2); m9mul(Rk, C->Rot, R2); mvR(Rk, C->t, t2);
    memcpy(C->A, A2, sizeof A2); memcpy(C->Rot, R2, sizeof R2); for (int q = 0; q < 3; q++) C->t[q] = t2[q] + tk[q];
}
/* 한 애니메이션의 시각 (파트마다 pt) 에서 잎 (부분) 의 쉼 틀 자리 · 돌림 · 크기를 cb 로 */
typedef void (*KLeafCB)(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud);
static void kWriteCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud);
static void kDragWak(KRig *G, const char **parts, const KT *T, int np);
static void kEval(KRig *G, KAnim *A, const char **up, const double *pt, int nup, KLeafCB cb, void *ud) {
    const char *parts[128]; double tt[128]; int np = 0;
    for (int i = 0; i < nup && np < 128; i++) { parts[np] = up[i]; tt[np++] = pt[i]; }
    for (int grow = 1; grow && np < 128; ) {   /* 뼈로 이어진 자식 (트랙이 없어도) */
        grow = 0;
        for (int b = 0; b < nKBN && np < 128; b++) { int ha = -1, hb = 0; for (int i = 0; i < np; i++) { if (parts[i] == KBN[b].a) ha = i; if (parts[i] == KBN[b].b) hb = 1; } if (ha >= 0 && !hb) { parts[np] = KBN[b].b; tt[np++] = tt[ha]; grow = 1; } }
    }
    KT T[128]; for (int i = 0; i < np; i++) kOwnT(G, kHasTrack(A, parts[i]) ? A : NULL, parts[i], tt[i], &T[i]);
    int depth[128]; for (int i = 0; i < np; i++) { depth[i] = 0; const char *c = parts[i]; double k; for (int g = 0; g < 32 && (c = kBoneParent(c, &k)); g++) depth[i]++; }
    for (int d = 1; d < 32; d++) for (int i = 0; i < np; i++) if (depth[i] == d) {
        double k = 0; const char *pa = kBoneParent(parts[i], &k); int pi = -1; for (int j = 0; j < np; j++) if (parts[j] == pa) pi = j;
        if (pi >= 0 && T[pi].on && k > 0) { kCompose(&T[pi], fmin(k, 1), T[i].piv, &T[i]); T[i].on = 1; }
    }
    for (int i = 0; i < np; i++) {
        KPart *P = kPartOf(G, parts[i]); if (!P || !T[i].on) continue;
        for (int j = 0; j < P->nli; j++) {
            KLeaf *L = &G->L[P->li[j]]; double c[3], Q[9], s[3]; mvR(T[i].A, L->c0, c); for (int q = 0; q < 3; q++) { c[q] += T[i].t[q]; s[q] = L->s0[q] * T[i].f[q]; }
            m9mul(T[i].Rot, L->Q0, Q); cb(G, P->li[j], c, Q, s, ud);
        }
    }
    if (cb == kWriteCB) kDragWak(G, parts, T, np);
}
static Obj *KTOUCH[256]; static int nKTOUCH;
static void kWriteCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud);
/* 뼈 강도 k < 1 인 자식이 가변체이면: 관절에서 부모를 다 따라갔을 자리와 실제 자리의 차이만큼 그 가변체의 wak.addBone 점을 끎
 *   (관절에 가까운 뼈일수록 많이 · 반대쪽 끝은 그대로) — 뿌리는 부모에 붙어 있고 몸은 휘어짐 */
static void kDragWak(KRig *G, const char **parts, const KT *T, int np) {
    for (int b = 0; b < nKBN; b++) {
        int pi = -1, ci = -1; for (int i = 0; i < np; i++) { if (parts[i] == KBN[b].a) pi = i; if (parts[i] == KBN[b].b) ci = i; }
        if (pi < 0 || ci < 0 || !T[pi].on || !T[ci].on) continue;
        KPart *P = kPartOf(G, KBN[b].b); if (!P) continue;
        double k = fmin(fmax(KBN[b].k, 0), 1), J[3], PJ[3], CJ[3], g[3], gw[3], Jw[3], Jr[3];
        memcpy(J, T[ci].piv, sizeof J); mvR(T[pi].A, J, PJ); mvR(T[ci].A, J, CJ);
        for (int q = 0; q < 3; q++) { PJ[q] += T[pi].t[q]; CJ[q] += T[ci].t[q]; g[q] = k >= 1 ? 0 : PJ[q] - CJ[q]; Jr[q] = CJ[q] - G->P0[q]; }
        mvR(G->Rw, g, gw); mvR(G->Rw, Jr, Jw); for (int q = 0; q < 3; q++) Jw[q] += G->P0[q] + G->tw[q];
        for (int j = 0; j < P->nli; j++) {
            Obj *o = obj_get(G->L[P->li[j]].id); Soft *sf = o ? o->soft : NULL; if (!sf || !sf->deform || sf->nb <= 0) continue;
            double R[9], p[3], d[3], gl[3], Jl[3], kk[3], sc[3] = {o->scale[0], o->scale[1], o->m3 ? o->m3->sz : 1}, L = 0;
            if (o->m3) rotMat(o->m3->rot, R); else kRz(o->angle, R); kObjP(o, p);
            for (int q = 0; q < 3; q++) d[q] = Jw[q] - p[q];
            mvRT(R, d, Jl); mvRT(R, gw, gl); boneScale(o, kk);
            for (int a = 0; a < sf->dim; a++) L = fmax(L, fabs(sc[a]));
            for (int bb = 0; bb < sf->nb; bb++) {
                double bp[3] = {0, 0, 0}, dd = 0;
                for (int a = 0; a < sf->dim; a++) { double sa = fabs(sc[a]) > 1e-9 ? sc[a] : 1; bp[a] = sf->dim == 3 ? (sf->bq[bb][a] * sf->ext[a] + sf->lo[a]) * sa : (sf->bq[bb][a] - 0.5) / kk[a]; dd += (bp[a] - Jl[a]) * (bp[a] - Jl[a]); }
                double w = L > 0 ? fmax(0, 1 - sqrt(dd) / L) : 0;
                for (int a = 0; a < sf->dim; a++) sf->brr[bb][a] = (float)(w * gl[a] * kk[a]);
            }
            sf->shaped = 1; sf->idle = 0;
        }
    }
}
static void kWriteCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud) {
    (void)ud; Obj *o = obj_get(G->L[li].id); if (!o) return;
    double cw[3], Qw[9], d[3]; for (int q = 0; q < 3; q++) d[q] = c[q] - G->P0[q]; mvR(G->Rw, d, cw); for (int q = 0; q < 3; q++) cw[q] += G->P0[q] + G->tw[q];
    m9mul(G->Rw, Q, Qw); kSet(o, cw, Qw, s);
    if (nKTOUCH < 256) KTOUCH[nKTOUCH++] = o;
}
typedef struct { KPose *P; } KPoseUD;
static void kPoseCB(KRig *G, int li, const double *c, const double *Q, const double *s, void *ud) {
    (void)G; KPose *P = ((KPoseUD *)ud)->P; int k = -1; for (int i = 0; i < P->n; i++) if (P->li[i] == li) k = i;
    if (k < 0) { k = P->n++; P->li = jb_realloc(P->li, sizeof(int) * P->n); P->c = jb_realloc(P->c, sizeof(*P->c) * P->n); P->Q = jb_realloc(P->Q, sizeof(*P->Q) * P->n); P->s = jb_realloc(P->s, sizeof(*P->s) * P->n); P->li[k] = li; }
    memcpy(P->c[k], c, sizeof(double) * 3); memcpy(P->Q[k], Q, sizeof(double) * 9); memcpy(P->s[k], s, sizeof(double) * 3);
}
static void kInstParts(KInst *I) {
    KAnim *A = I->A; I->nup = 0;
    for (int i = 0; i < A->ntr; i++) { int f = 0; for (int j = 0; j < I->nup; j++) if (I->up[j] == A->tr[i].part) f = 1; if (!f) { I->up = jb_realloc(I->up, sizeof(char *) * (I->nup + 1)); I->pt = jb_realloc(I->pt, sizeof(double) * (I->nup + 1)); I->up[I->nup] = A->tr[i].part; I->pt[I->nup++] = I->t; } }
}
static void kRigFollow(KRig *G) {   /* 물리 · 코드로 움직인 만큼 쉼 틀을 옮김 */
    Obj *o = obj_get(G->id); if (!o) return; double Pc[3], Rc[9], Rd[9], x[3], y[3]; kObjP(o, Pc); if (o->m3) rotMat(o->m3->rot, Rc); else kRz(o->angle, Rc);
    m9mul(Rc, (double[9]){G->lastR[0], G->lastR[3], G->lastR[6], G->lastR[1], G->lastR[4], G->lastR[7], G->lastR[2], G->lastR[5], G->lastR[8]}, Rd);
    double R2[9]; m9mul(Rd, G->Rw, R2); memcpy(G->Rw, R2, sizeof R2);
    for (int q = 0; q < 3; q++) x[q] = G->P0[q] + G->tw[q] - G->lastP[q]; mvR(Rd, x, y); for (int q = 0; q < 3; q++) G->tw[q] = y[q] + Pc[q] - G->P0[q];
}
static void kRigMark(KRig *G) { Obj *o = obj_get(G->id); if (!o) return; kObjP(o, G->lastP); if (o->m3) rotMat(o->m3->rot, G->lastR); else kRz(o->angle, G->lastR); }
static void kRegroup(void) {   /* 움직인 부분이 든 묶음을 아래부터 다시 셈 (무게 중심 · 부분 자리) */
    Obj *gs[256]; int dep[256], ng = 0;
    for (int i = 0; i < nKTOUCH; i++) for (Obj *p = KTOUCH[i]->m3 ? KTOUCH[i]->m3->gpar : NULL; p; p = p->m3->gpar) { int f = 0; for (int j = 0; j < ng; j++) if (gs[j] == p) f = 1; if (!f && ng < 256) { int d = 0; for (Obj *q = p->m3->gpar; q; q = q->m3->gpar) d++; gs[ng] = p; dep[ng++] = d; } }
    for (int d = 32; d >= 0; d--) for (int j = 0; j < ng; j++) if (dep[j] == d) grpCalc(gs[j]);
}
static void kAnchorSoft(KRig *G, KAnim *A) {   /* setAnimAnchor: 그 파트는 가변체 출렁임을 받지 않음 */
    if (!A || !A->anchor) return; KPart *P = kPartOf(G, A->anchor); if (!P) return;
    for (int j = 0; j < P->nli; j++) { Obj *o = obj_get(G->L[P->li[j]].id); Soft *s = o ? o->soft : NULL; if (s && s->u && s->v) { memset(s->u, 0, sizeof(float) * 3 * s->nn); memset(s->v, 0, sizeof(float) * 3 * s->nn); } }
}
static void kSkelStep(KRig *G, KAnim *A, const char *part, double t) {   /* 파트가 glTF 뼈: 1 = 옮긴 만큼 · 2 = 관절 둘레로 돌린 각 · 3 = 배율 · 5 = 끝이 갈 자리 (IK) (모두 모델 축 · 지금 동작 위에 얹음) */
    int nd = -1; Obj *o = kPartObj(part) ? NULL : skPart(part, &nd); if (!o) return;
    if (o->id != G->id) { char b[256]; snprintf(b, sizeof b, "%s%s", G->id, strrchr(part, '.')); o = skPart(b, &nd); }   /* copyAnimTo: 같은 이름의 뼈 */
    if (!o || nd < 0) return; double R[9], p[3] = {0, 0, 0}, s[3] = {1, 1, 1}, ik[3] = {0, 0, 0}; kRotAt(G, A, part, t, R); kTrackValC(A, part, 1, t, p, 3); kTrackValC(A, part, 3, t, s, 3); int gi = kTrackValC(A, part, 5, t, ik, 3); skKefSet(o, nd, R, p, s, gi ? ik : NULL);
}
static void kAnimStep(double now, double dt) {
    (void)now; if (!nKIN) return;
    for (int g = 0; g < nKRG; g++) { int on = 0; for (int i = 0; i < nKIN; i++) if (KIN[i].alive && KIN[i].rig == KRG[g]) on = 1; if (on) kRigFollow(KRG[g]); }
    nKTOUCH = 0;
    for (int i = 0; i < nKIN; i++) if (KIN[i].alive && !KIN[i].to) skKefClear(obj_get(KIN[i].rig->id));
    for (int i = 0; i < nKIN; i++) {
        KInst *I = &KIN[i]; if (!I->alive) continue; KRig *G = I->rig;
        if (I->to) {   /* loadPose: 지금 → 포즈 */
            double k = I->pms > 0 ? (now - I->pt0) / I->pms : 1; if (k > 1) k = 1;
            for (int j = 0; j < I->to->n; j++) {
                double c[3], Q[9], s[3], Rd[9], Rk[9]; for (int q = 0; q < 3; q++) { c[q] = I->fc[j][q] + (I->to->c[j][q] - I->fc[j][q]) * k; s[q] = I->fs[j][q] + (I->to->s[j][q] - I->fs[j][q]) * k; }
                double FT[9] = {I->fQ[j][0], I->fQ[j][3], I->fQ[j][6], I->fQ[j][1], I->fQ[j][4], I->fQ[j][7], I->fQ[j][2], I->fQ[j][5], I->fQ[j][8]};
                m9mul(I->to->Q[j], FT, Rd); kRotPow(Rd, k, Rk); m9mul(Rk, I->fQ[j], Q); kWriteCB(G, I->to->li[j], c, Q, s, NULL);
            }
            if (k >= 1) I->alive = 0;
            continue;
        }
        if (I->aid) I->A = kAnimOf(I->aid); KAnim *A = I->A; if (!A) { I->alive = 0; continue; } double mx = kAnimMax(A), t0 = I->t, sp = A->speed;   /* KAN 이 늘면 (realloc) 옛 주소가 무효 → id 로 다시 */
        I->t += dt * sp; if (I->t < 0) I->t = 0; if (I->t > mx) I->t = mx;
        for (int j = 0; j < I->nup; j++) { I->pt[j] += dt * sp * kPartSpeed(I->up[j]); if (I->pt[j] < 0) I->pt[j] = 0; if (I->pt[j] > mx) I->pt[j] = mx; }
        for (int p = 0; p < A->np; p++) { double m = A->pms[p]; if ((I->t > t0 && m > t0 && m <= I->t) || (I->t < t0 && m < t0 && m >= I->t)) kefEmit(G->id, A->pid[p]); }
        for (int j = 0; j < I->nup; j++) kSkelStep(G, A, I->up[j], I->pt[j]);
        kEval(G, A, I->up, I->pt, I->nup, kWriteCB, NULL); kAnchorSoft(G, A);
    }
    kRegroup();
    for (int g = 0; g < nKRG; g++) kRigMark(KRG[g]);
    int w = 0; for (int i = 0; i < nKIN; i++) if (KIN[i].alive) KIN[w++] = KIN[i]; nKIN = w;
    if (nKTOUCH) redraw();
}
/* ---- 카메라 애니메이션: kef.setAnim("cam.이름", "애님") — YunMint 카메라를 키프레임으로
 *   1 = 눈 자리 [x, y, z] · 2 = 돌림 (X 위아래 · Y 좌우 · Z 기울임 · 도 · 재생 시작 때 방향 기준) · 3 = 배율 (첫 칸) · 4 = 보는 곳 [x, y, z]
 *   끝에 닿으면 그 자리에 멈춤 (stopAnim 까지 · 시각이 그대로면 다시 쓰지 않아 코드로 더 움직일 수 있음) · followObj 가 켜져 있으면 보는 방향은 followObj 가 이김 */
typedef struct { const char *cam, *aid; KAnim *A; double t, last; int alive; double e0[3], a0[3], z0; } KCamI;
static KCamI *KCI; static int nKCI;
static int kCamIx(const char *owner) {
    if (!owner || strncmp(owner, "cam.", 4) || !yunOn) return -1; const char *nm = jb_in(owner + 4);
    for (int i = 0; i < nYun; i++) if (YUN[i].name == nm) return i; return -1;
}
static double kAngAt(KAnim *A, const char *part, char ax, double t) {   /* kRotAt 과 같은 셈 (축 하나 · 절대 각) */
    double ang = 0, prevEnd = 0, best = -1e300; int zl = 0;   /* zl = 바로 앞이 길이 0 구간 (시작 각만 정함) → 같은 때 시작하는 구간을 이어서 */
    for (int pass = 0; pass < A->ntr; pass++) {
        KTrack *nx = NULL; double nt = 1e300;
        for (int i = 0; i < A->ntr; i++) { KTrack *T = &A->tr[i]; if (T->part != part || T->ty != 2 || toupper((unsigned char)T->axis[0]) != ax || T->axis[1]) continue; double t1 = fmin(T->t1, T->t2), len = fabs(T->t2 - T->t1); if ((t1 > best || (zl && t1 == best && len > 0)) && (t1 < nt || (t1 == nt && len == 0 && nx && nx->t1 != nx->t2))) { nt = t1; nx = T; } }
        if (!nx) break; best = nt; zl = nx->t1 == nx->t2; double t1 = fmin(nx->t1, nx->t2), t2 = fmax(nx->t1, nx->t2); if (t < t1) break;
        double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1; if (k > 1) k = 1; k = kEaseK(nx->ease, k); ang = prevEnd + (nx->ang - prevEnd) * k; prevEnd = nx->ang;
    }
    return ang;
}
static double kAngAtC(KAnim *A, const char *part, char ax, double t) {
    double r = kClR(A, t); if (!(r > 1e-6)) return kAngAt(A, part, ax, t);
    double acc = 0; for (int k = 0; k < 7; k++) acc += KCW[k] * kAngAt(A, part, ax, t + (k - 3) * r / 3); return acc / 64;
}
static void kCamStep(double dt) {
    int w = 0;
    for (int i = 0; i < nKCI; i++) {
        KCamI *I = &KCI[i]; int ix = kCamIx(I->cam); if (!I->alive || ix < 0) continue; KCI[w++] = *I; I = &KCI[w - 1];
        KAnim *A = I->A = kAnimOf(I->aid); if (!A) { w--; continue; } double mx = kAnimMax(A), t0 = I->t; I->t += dt * A->speed; if (I->t < 0) I->t = 0; if (I->t > mx) I->t = mx;
        for (int p = 0; p < A->np; p++) { double m = A->pms[p]; if ((I->t > t0 && m > t0 && m <= I->t) || (I->t < t0 && m < t0 && m >= I->t)) kefEmit(I->cam, A->pid[p]); }
        if (I->t == I->last) continue; I->last = I->t;
        Cam3 *k = ycam(ix); const char *pt = A->owner; double e[3], v[3], a[3];
        memcpy(e, I->e0, sizeof e); kTrackValC(A, pt, 1, I->t, e, 3); yunMoveTo(k, e);
        if (kTrackValC(A, pt, 3, I->t, v, 3) && v[0] > 0) k->zoom = v[0];
        if (kTrackValC(A, pt, 4, I->t, v, 3)) { memcpy(k->at, v, sizeof v); camFromEyeK(k); }
        else { a[0] = I->a0[0] + kAngAtC(A, pt, 'X', I->t); a[1] = I->a0[1] + kAngAtC(A, pt, 'Y', I->t); a[2] = I->a0[2] + kAngAtC(A, pt, 'Z', I->t); lookSet(k, a); }
        if (ix == yunMain) redraw();
    }
    nKCI = w;
}
static void kefStep(void) {
    if (!nKRT && !nKIN && !nKCI) { kefLast = -1; nKDRV = 0; return; }
    double now = perf_now(), dt = kefLast < 0 ? 0 : now - kefLast; if (dt > 100) dt = 100; kefLast = now;
    kRouteStep(now); kAnimStep(now, dt); kCamStep(dt);
    nKDRV = 0; for (int i = 0; i < nKIN && nKDRV < 64; i++) if (KIN[i].alive) { Obj *o = obj_get(KIN[i].rig->id); if (o) KDRV[nKDRV++] = o; }
}
static void kStrList(Node *a, Env *env, const char **out, int cap, int *n, Node *c, int want) {
    Value v = ev(a, env); if (v.k != V_LIST) RT(a, "[\"id\", …] 리스트가 필요합니다");
    *n = 0; for (int i = 0; i < v.u.l->n && *n < cap; i++) { Value *x = &v.u.l->items[i]; if (x->k != V_STR) RT(a, "리스트 항목은 id (문자열) 입니다"); out[(*n)++] = jb_in(x->u.s); }
    v_free(&v);
    if (want > 0 && *n != want) RT(c, "%s 의 리스트는 id %d개입니다 (받은 값: %d개)", c->name, want, *n);
}
#define IS(nm) (!strcmp(n, nm))
static int kefCall(Node *c, Env *env, const char *n) {
    int d3 = (*skf(SCN) & 8) != 0;
    if (IS("setKeyFrame")) { const char *id = idArg(c, 0, env); if (!obj_get(id)) RT(c, "포인트 '%s' 이(가) 없습니다 — dis.setPoint · oje.setPoint 로 먼저 만듭니다", id); if (!kIsKf(id)) { const char **p = KGROW(KKF, nKKF); *p = id; } return S_OK; }
    if (IS("setObjKef")) {
        const char *L[256]; int nl; kStrList(c->args.v[0], env, L, 256, &nl, c, 0); if (nl < 1) RT(c->args.v[0], "키프레임이 하나 이상 필요합니다");
        for (int i = 0; i < nl; i++) { if (!obj_get(L[i])) RT(c->args.v[0], "키프레임 '%s' 이(가) 없습니다", L[i]); if (!kIsKf(L[i])) RT(c->args.v[0], "'%s' 은(는) 키프레임이 아닙니다 — kef.setKeyFrame(\"%s\"); 을 먼저 씁니다", L[i], L[i]); }
        const char *obj = idArg(c, 1, env), *rid_ = idArg(c, 2, env); Obj *o = obj_get(obj); if (!o) RT(c, "오브젝트 '%s' 이(가) 없습니다", obj);
        KRoute *R = kRouteOf(rid_); if (!R) { R = KGROW(KRT, nKRT); R->id = rid_; }
        R->obj = obj; R->kf = jb_realloc(R->kf, sizeof(char *) * nl); memcpy(R->kf, L, sizeof(char *) * nl); R->nk = nl; R->moving = 0; R->s = 0;
        double p[3], k0[3]; kObjP(o, p); kPt(L[0], k0); for (int q = 0; q < 3; q++) R->off[q] = p[q] - k0[q];
        return S_OK;
    }
    if (IS("outObjKef")) { const char *rid_ = idArg(c, c->args.n == 3 ? 2 : 0, env); for (int i = 0; i < nKRT; i++) if (KRT[i].id == rid_) { KRT[i] = KRT[--nKRT]; break; } return S_OK; }
    if (IS("setObjAnchored") || IS("outObjAnchored")) {
        int on = IS("setObjAnchored"); Obj *o = objOf(idArg(c, 0, env), c);
        if (o->m3) { if (o->m3->gpar || o->m3->grp) { Obj *t = grpTop(o); t->m3->grp->uanch = on; grpCalc(t); } else o->m3->banch = on; M3 *m = dm(o); if (on) m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0; }
        else { o->anchored = on; if (on) o->vel[0] = o->vel[1] = 0; else physKick(o); }
        return S_OK;
    }
    if (IS("setMiddlePoint")) {
        const char *L[2]; int nl; kStrList(c->args.v[0], env, L, 2, &nl, c, 2); double p[3] = {0, 0, 0}; if (d3) mat13(c->args.v[1], env, p); else mat12(c->args.v[1], env, p);
        const char *id = idArg(c, 2, env); if (!*id) RT(c, "오브젝트 id 가 비어 있습니다");
        for (int i = 0; i < 2; i++) if (!kIsKf(L[i])) RT(c->args.v[0], "'%s' 은(는) 키프레임이 아닙니다", L[i]);
        kMakePt(id, p, c); if (!kIsKf(id)) { const char **q = KGROW(KKF, nKKF); *q = id; }
        KMid *M = KGROW(KMD, nKMD); M->a = L[0]; M->b = L[1]; M->m = id; return S_OK;
    }
    if (IS("setCurve")) {
        const char *L[3]; int nl; kStrList(c->args.v[0], env, L, 3, &nl, c, 3); double nn = numArg(c->args.v[1], env);
        if (nn == 0 || !isfinite(nn)) RT(c->args.v[1], "setCurve 의 type 0 은 쓸 수 없습니다 (1 = 원 · 2 이상 = n차 곡선 · -1 = 유리곡선 · 소수 = 무리곡선)");
        for (int i = 0; i < 3; i++) if (!kIsKf(L[i])) RT(c->args.v[0], "'%s' 은(는) 키프레임이 아닙니다", L[i]);
        if (nn != 1) {   /* 지금 자리로 곡선이 되는지 미리 (안 되면 오류 · 원은 늘 됨) */
            double a[3] = {0}, b[3] = {0}, cc[3] = {0}, tmp[64][3]; int mid; kPt(L[0], a); kPt(L[1], b); kPt(L[2], cc);
            if (kCurvePts(a, b, cc, nn, tmp, &mid) < 0) RT(c, "세 점 %s · %s · %s 을(를) 지나는 y = A + B(x − C)^%g 곡선이 없습니다 (소수 차수는 x − C > 0 · 유리곡선은 사이에 끊김이 없어야 함)", L[0], L[1], L[2], nn);
        }
        KCurve *K = KGROW(KCV, nKCV); K->a = L[0]; K->b = L[1]; K->c = L[2]; K->n = nn; return S_OK;
    }
    if (IS("telePortObj")) {
        const char *obj = idArg(c, 0, env), *kf = idArg(c, 1, env); Obj *o = objOf(obj, c);
        for (int r = 0; r < nKRT; r++) {
            KRoute *R = &KRT[r]; if (R->obj != obj) continue; const char *E[256]; int V[256], nE, np = kPath(R, E, &nE, V);
            for (int i = 0; i < nE; i++) if (E[i] == kf) { double p[3], cur[3], d[3]; kPathAt(np, KPS_[V[i]], p); kObjP(o, cur); for (int q = 0; q < 3; q++) d[q] = p[q] + R->off[q] - cur[q]; if (!d3) d[2] = 0; kMoveBy(o, d); R->s = KPS_[V[i]]; R->moving = 0; return S_OK; }
        }
        RT(c, "'%s' 이(가) 따라가는 경로에 키프레임 '%s' 이(가) 없습니다 (kef.setObjKef 로 먼저 묶습니다)", obj, kf);
    }
    if (IS("moveasKef")) {
        const char *obj = idArg(c, 0, env), *rid_ = idArg(c, 1, env); double sp = numArg(c->args.v[2], env); int ez = easeTypeAt(c, env, 3);
        KRoute *R = kRouteOf(rid_); if (!R) RT(c, "경로 '%s' 이(가) 없습니다 (kef.setObjKef([…], \"%s\", \"%s\"); 로 만듭니다)", rid_, obj, rid_);
        if (R->obj != obj) RT(c, "경로 '%s' 은(는) '%s' 에 묶여 있습니다 (받은 오브젝트: %s)", rid_, R->obj, obj);
        if (!(sp != 0) || !isfinite(sp)) RT(c->args.v[2], "빠르기는 0 이 아닌 수입니다 (음수 = 거꾸로)");
        const char *E[256]; int V[256], nE, np = kPath(R, E, &nE, V); double tot = np ? KPS_[np - 1] : 0, s1 = sp > 0 ? tot : 0;
        if (c->args.n == 5) { const char *dst = idArg(c, 4, env); int f = 0; for (int i = 0; i < nE; i++) if (E[i] == dst) { s1 = KPS_[V[i]]; f = 1; } if (!f) RT(c->args.v[4], "경로 '%s' 에 키프레임 '%s' 이(가) 없습니다", rid_, dst); }
        R->s0 = R->s; R->s1 = s1; R->t0 = perf_now(); R->dur = fabs(s1 - R->s) / fabs(sp) * 1000; R->ease = ez; R->moving = 1; return S_OK;
    }
    if (IS("setAnim")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env); if (!*aid) RT(c, "애니메이션 id 가 비어 있습니다");
        KAnim *A = kAnimOf(aid); if (A && A->owner != obj) RT(c, "애니메이션 '%s' 은(는) 이미 '%s' 의 것입니다 (다른 오브젝트에 쓰려면 kef.copyAnimTo)", aid, A->owner);
        if (!strncmp(obj, "cam.", 4) && kCamIx(obj) < 0) RT(c->args.v[0], "카메라 '%s' 이(가) 없습니다 (YunMint: yun.setUpCam(); 뒤 \"cam.default\" · yun.setCam(\"%s\"); 로 만든 \"cam.이름\")", obj + 4, obj + 4);
        if (!A) { A = KGROW(KAN, nKAN); A->id = aid; A->owner = obj; A->speed = 1; }
        if (kCamIx(obj) >= 0) return S_OK;   /* 카메라 애니메이션 = 틀 (rig) 없음 */
        kRigAdd(kRigOf(obj, 1, c), aid); return S_OK;
    }
    if (IS("setPoint")) {
        const char *pid = idArg(c, 0, env), *aid = idArg(c, 1, env); double ms = numArg(c->args.v[2], env); KAnim *A = kAnimOf(aid);
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다 — kef.setAnim(\"오브젝트\", \"%s\"); 을 먼저 씁니다", aid, aid);
        if (!(ms >= 0)) RT(c->args.v[2], "시각 (ms) 은 0 이상입니다");
        for (int i = 0; i < A->np; i++) if (A->pid[i] == pid) { A->pms[i] = ms; return S_OK; }
        A->pid = jb_realloc(A->pid, sizeof(char *) * (A->np + 1)); A->pms = jb_realloc(A->pms, sizeof(double) * (A->np + 1)); A->pid[A->np] = pid; A->pms[A->np++] = ms; return S_OK;
    }
    if (IS("setPointMovement")) {
        const char *part = idArg(c, 0, env), *L[2]; int nl; kStrList(c->args.v[1], env, L, 2, &nl, c, 2); int ty = (int)numArg(c->args.v[2], env);
        KAnim *A = NULL; for (int i = nKAN - 1; i >= 0 && !A; i--) if (!isnan(kPointMs(&KAN[i], L[0])) && !isnan(kPointMs(&KAN[i], L[1]))) A = &KAN[i];
        if (!A) RT(c->args.v[1], "포인트 '%s' · '%s' 이(가) 같은 애니메이션에 없습니다 (kef.setPoint(\"id\", \"애님\", ms); 로 먼저 만듭니다)", L[0], L[1]);
        int cam = kCamIx(A->owner) >= 0; if (cam && part != A->owner) RT(c->args.v[0], "카메라 애니메이션 '%s' 의 파트는 \"%s\" 입니다 (받은 값: %s)", A->id, A->owner, part);
        if (cam && ty == 2 && c->args.n == 7) { const char *ax = idArg(c, 3, env); if (strlen(ax) != 1 || !strchr("XYZxyz", ax[0])) RT(c->args.v[3], "카메라 회전 축은 \"X\" (위아래) · \"Y\" (좌우) · \"Z\" (기울임) 입니다 (받은 값: %s)", ax); }
        if (cam && !d3) RT(c, "카메라 애니메이션은 3D 장면 (obJector · YunMint) 에서 씁니다");
        if (!cam && !kPartObj(part)) {   /* "모델.뼈" = glTF 뼈 */
            int nd = -1; Obj *so = d3 ? skPart(part, &nd) : NULL;
            if (so && nd < 0) { char b[700]; skNames(so->m3->model->sk, 1, b, sizeof b); RT(c->args.v[0], "'%s' 에 '%s' 라는 뼈가 없습니다 (있는 뼈: %s)", so->id, strrchr(part, '.') + 1, b); }
            if (so && ty == 4) RT(c->args.v[2], "뼈는 관절을 중심으로 돌아 피벗 (type 4) 을 쓰지 않습니다 (파트 '%s')", part);
            if (so && ty == 5 && ikUp(so->m3->model->sk, nd) < 2) RT(c->args.v[0], "type 5 (뼈의 자리) 는 위에 뼈가 두 개 있어야 합니다 ('%s' 위에는 %d 개)", part, ikUp(so->m3->model->sk, nd));
            if (so) skGet(so, c); else RT(c->args.v[0], "파트 '%s' 의 오브젝트가 없습니다 (\"묶음.부분\" 꼴이면 '.' 뒤의 id · \"모델.뼈\" 꼴이면 glTF 뼈를 찾습니다)", part);
        }
        if (ty < 1 || ty > 5) RT(c->args.v[2], "type 은 1 (위치) · 2 (회전) · 3 (크기) · 4 (피벗) · 5 (뼈의 자리) 입니다");
        if (ty == 5 && (cam || kPartObj(part))) RT(c->args.v[2], "type 5 (뼈의 자리) 는 \"모델.뼈\" 파트에만 씁니다 (받은 파트: %s)", part);
        KTrack *T = KGROW(A->tr, A->ntr); T->part = part; T->p1 = L[0]; T->p2 = L[1]; T->ty = ty; T->t1 = kPointMs(A, L[0]); T->t2 = kPointMs(A, L[1]);
        if (ty == 2) {
            if (c->args.n != 7) { A->ntr--; RT(c, "type 2 (회전) 는 \"축\", 각도, 라디안 bit, 이징 을 씁니다"); }
            T->axis = idArg(c, 3, env); T->ang = numArg(c->args.v[4], env); if (numArg(c->args.v[5], env) != 0) T->ang /= D2R; T->ease = easeTypeAt(c, env, 6);
            if (strcmp(T->axis, "X") && strcmp(T->axis, "Y") && strcmp(T->axis, "Z") && strcmp(T->axis, "x") && strcmp(T->axis, "y") && strcmp(T->axis, "z") && !kVecOf(T->axis)) { A->ntr--; RT(c->args.v[3], "축은 \"X\" · \"Y\" · \"Z\" 또는 kef.setVector 로 만든 벡터 id 입니다 (받은 값: %s)", T->axis); }
        } else {
            if (c->args.n != 6) { A->ntr--; RT(c, "type %d 는 시작 · 끝 값과 이징을 씁니다", ty); }
            if (d3) { mat13(c->args.v[3], env, T->a); mat13(c->args.v[4], env, T->b); } else { mat12(c->args.v[3], env, T->a); mat12(c->args.v[4], env, T->b); if (ty == 3) T->a[2] = T->b[2] = 1; }
            T->ease = easeTypeAt(c, env, 5);
        }
        KRig *G = kRigOf(A->owner, 0, c); if (G) kPartOf(G, part);
        return S_OK;
    }
    if (IS("playAnim")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env); KAnim *A = kAnimOf(aid); if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid);
        int ci = kCamIx(obj);
        if (ci >= 0) {   /* 카메라: 지금 자리 · 방향 · 배율이 쉼 틀 (돌림의 기준) · 다시 재생 = 처음부터 (빠르기가 음수면 끝에서) */
            if (A->owner != obj) RT(c, "애니메이션 '%s' 은(는) '%s' 의 것입니다", aid, A->owner);
            for (int i = 0; i < nKCI; i++) if (KCI[i].cam == obj) KCI[i].alive = 0;
            KCamI *I = KGROW(KCI, nKCI); Cam3 *k = ycam(ci); I->cam = obj; I->aid = aid; I->A = A; I->alive = 1; I->t = A->speed < 0 ? kAnimMax(A) : 0; I->last = NAN;
            memcpy(I->e0, k->eye, sizeof I->e0); lookAngles(k, I->a0); I->z0 = k->zoom; YUN[ci].mv = YUN[ci].rv = 0; YUN[ci].follow = NULL;
            if (A->speed >= 0) for (int p = 0; p < A->np; p++) if (A->pms[p] == 0) kefEmit(obj, A->pid[p]);
            if (kefLast < 0) kefLast = perf_now(); kCamStep(0); return S_OK;
        }
        KRig *G = kRigOf(obj, 0, c); if (!G || !kRigHas(G, aid)) RT(c, "'%s' 은(는) 애니메이션 '%s' 을(를) 받지 않았습니다 (kef.setAnim · kef.copyAnimTo)", obj, aid);
        int dir = A->speed < 0 ? -1 : 1;
        for (int i = 0; i < nKIN; i++) if (KIN[i].alive && KIN[i].rig == G && KIN[i].aid == A->id && !KIN[i].to && KIN[i].dir != dir) {   /* 도는 중에 방향을 바꿔 다시 재생 = 그 자리에서 거꾸로 (처음으로 튀지 않음) */
            KIN[i].dir = dir; if (kefLast < 0) kefLast = perf_now(); return S_OK;
        }
        for (int i = 0; i < nKIN; i++) if (KIN[i].rig == G && KIN[i].aid == A->id) KIN[i].alive = 0;
        int w = 0; for (int i = 0; i < nKIN; i++) if (KIN[i].alive) KIN[w++] = KIN[i]; nKIN = w;
        KInst *I = KGROW(KIN, nKIN); I->rig = G; I->A = A; I->aid = A->id; I->alive = 1; I->dir = dir; I->t = dir < 0 ? kAnimMax(A) : 0; kInstParts(I);
        if (dir > 0) for (int p = 0; p < A->np; p++) if (A->pms[p] == 0) kefEmit(G->id, A->pid[p]);
        if (kefLast < 0) kefLast = perf_now();
        return S_OK;
    }
    if (IS("stopAnim")) {
        const char *obj = idArg(c, 0, env); const char *aid = c->args.n == 2 ? idArg(c, 1, env) : NULL;
        for (int i = 0; i < nKCI; i++) if (KCI[i].cam == obj && (!aid || KCI[i].aid == aid)) KCI[i].alive = 0;   /* .A 는 KAN 이 늘면 (realloc) 옛 주소 — id 로 */
        KRig *G = kRigOf(obj, 0, c); if (!G) return S_OK;
        int w = 0; for (int i = 0; i < nKIN; i++) if (!(KIN[i].rig == G && (!aid || KIN[i].aid == aid))) KIN[w++] = KIN[i]; nKIN = w; skKefClear(obj_get(G->id)); return S_OK;
    }
    if (IS("setSpeed")) {
        double sp = numArg(c->args.v[0], env); const char *id = idArg(c, 1, env); KAnim *A = kAnimOf(id);
        if (!isfinite(sp)) RT(c->args.v[0], "빠르기가 수가 아닙니다");
        if (A) { A->speed = sp; return S_OK; }
        for (int i = 0; i < nKSP; i++) if (KSP[i].id == id) { KSP[i].sp = sp; return S_OK; }
        KSpd *S = KGROW(KSP, nKSP); S->id = id; S->sp = sp; return S_OK;
    }
    if (IS("copyAnimTo")) {
        const char *aid = idArg(c, 0, env), *obj = idArg(c, 1, env); if (!kAnimOf(aid)) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid);
        kRigAdd(kRigOf(obj, 1, c), aid); return S_OK;
    }
    if (IS("setPose")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env); double ms = numArg(c->args.v[2], env); KAnim *A = kAnimOf(aid);
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid);
        KRig *G = kRigOf(obj, 0, c); if (!G || !kRigHas(G, aid)) RT(c, "'%s' 은(는) 애니메이션 '%s' 을(를) 받지 않았습니다", obj, aid);
        const char *pid = jb_in(c->asName); KPose *P = NULL; for (int i = 0; i < nKPS; i++) if (KPS[i].id == pid) P = &KPS[i];
        if (!P) { P = KGROW(KPS, nKPS); P->id = pid; } P->rig = G; P->n = 0;
        KInst tmp; memset(&tmp, 0, sizeof tmp); tmp.A = A; tmp.t = ms; kInstParts(&tmp); KPoseUD ud = {P};
        kEval(G, A, tmp.up, tmp.pt, tmp.nup, kPoseCB, &ud); free(tmp.up); free(tmp.pt); return S_OK;
    }
    if (IS("loadPose")) {
        const char *obj = idArg(c, 0, env), *pid = idArg(c, 1, env); double ms = tweenMs(c, env); KPose *P = NULL; for (int i = 0; i < nKPS; i++) if (KPS[i].id == pid) P = &KPS[i];
        if (!P) RT(c, "포즈 '%s' 이(가) 없습니다 (kef.setPose(…) as (\"%s\"); 로 만듭니다)", pid, pid);
        KRig *G = kRigOf(obj, 0, c); if (!G || G != P->rig) RT(c, "포즈 '%s' 은(는) '%s' 의 것입니다", pid, P->rig->id);
        kRigFollow(G); kRigMark(G);
        KInst *I = KGROW(KIN, nKIN); I->rig = G; I->to = P; I->alive = 1; I->pms = ms; I->pt0 = perf_now();
        I->fc = jb_alloc(sizeof(*I->fc) * (P->n + 1)); I->fQ = jb_alloc(sizeof(*I->fQ) * (P->n + 1)); I->fs = jb_alloc(sizeof(*I->fs) * (P->n + 1));
        for (int j = 0; j < P->n; j++) { Obj *o = obj_get(G->L[P->li[j]].id); double cw[3], Qw[9]; if (o) { kGet(o, cw, Qw, I->fs[j]); kRestOf(G, cw, Qw, I->fc[j], I->fQ[j]); } else { memcpy(I->fc[j], P->c[j], sizeof(double) * 3); memcpy(I->fQ[j], P->Q[j], sizeof(double) * 9); memcpy(I->fs[j], P->s[j], sizeof(double) * 3); } }
        if (kefLast < 0) kefLast = perf_now();
        if (ms <= 0) kAnimStep(perf_now(), 0);
        return S_OK;
    }
    if (IS("setClearMotion") || IS("offClearMotion")) {   /* 모션 클리닝 켜기 / 끄기 — 원본 키는 그대로 · 재생 중이면 다음 프레임부터 */
        const char *aid = idArg(c, 0, env); KAnim *A = kAnimOf(aid);
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다 — kef.setAnim(\"오브젝트\", \"%s\"); 을 먼저 씁니다", aid, aid);
        A->clean = IS("setClearMotion") ? KCLR : 0;
        for (int i = 0; i < nKCI; i++) if (KCI[i].aid == aid) KCI[i].last = NAN;   /* 카메라: 멈춰 있어도 다시 씀 */
        return S_OK;
    }
    if (IS("setAnimAnchor")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env), *part = idArg(c, 2, env); KAnim *A = kAnimOf(aid); (void)obj;
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid); if (!kPartObj(part)) RT(c->args.v[2], "파트 '%s' 의 오브젝트가 없습니다", part);
        A->anchor = part; return S_OK;
    }
    if (IS("setBone")) {
        const char *a = idArg(c, 0, env), *b = idArg(c, 1, env); double k = c->args.n == 3 ? numArg(c->args.v[2], env) : 1;
        if (!(k >= 0 && k <= 1)) RT(c->args.v[2], "뼈 강도는 0 ~ 1 입니다 (1 = 안 구부러짐 · 0 = 뼈 없음)");
        if (a == b) RT(c, "뼈는 서로 다른 두 파트를 잇습니다");
        if (!kPartObj(a)) RT(c->args.v[0], "파트 '%s' 의 오브젝트가 없습니다", a); if (!kPartObj(b)) RT(c->args.v[1], "파트 '%s' 의 오브젝트가 없습니다", b);
        for (const char *p = a; p; ) { double kk; p = kBoneParent(p, &kk); if (p == b) RT(c, "뼈가 고리를 이룹니다 (%s ↔ %s)", a, b); }
        for (int i = 0; i < nKBN; i++) if (KBN[i].b == b) { KBN[i].a = a; KBN[i].k = k; return S_OK; }
        KBone *B = KGROW(KBN, nKBN); B->a = a; B->b = b; B->k = k; return S_OK;
    }
    if (IS("setVector") || IS("setVectorBy") || IS("setVectorOf")) {
        double v[3] = {0, 0, 0}; const char *vid;
        if (IS("setVector")) { if (d3) mat13(c->args.v[0], env, v); else mat12(c->args.v[0], env, v); vid = idArg(c, 1, env); }
        else if (IS("setVectorBy")) { const char *L[2]; int nl; kStrList(c->args.v[0], env, L, 2, &nl, c, 2); double a[3], b[3]; if (!kPt(L[0], a)) RT(c->args.v[0], "'%s' 이(가) 없습니다", L[0]); if (!kPt(L[1], b)) RT(c->args.v[0], "'%s' 이(가) 없습니다", L[1]); for (int q = 0; q < 3; q++) v[q] = b[q] - a[q]; vid = idArg(c, 1, env); }
        else { const char *part = idArg(c, 0, env), *dir = idArg(c, 1, env); Obj *o = kPartObj(part); if (!o) RT(c->args.v[0], "파트 '%s' 의 오브젝트가 없습니다", part);
            int col = !strcmp(dir, "right") ? 0 : !strcmp(dir, "up") ? 1 : !strcmp(dir, "front") ? 2 : -1; if (col < 0) RT(c->args.v[1], "방향은 \"up\" · \"front\" · \"right\" 입니다 (받은 값: %s)", dir);
            double R[9]; if (o->m3) rotMat(o->m3->rot, R); else kRz(o->angle, R); for (int q = 0; q < 3; q++) v[q] = R[q * 3 + col]; vid = idArg(c, 2, env); }
        if (!(v[0] || v[1] || v[2])) RT(c, "벡터가 [0, 0, 0] 입니다");
        const char *part = IS("setVectorOf") ? idArg(c, 0, env) : NULL; int col = 0;
        if (part) { const char *dir = idArg(c, 1, env); col = !strcmp(dir, "right") ? 0 : !strcmp(dir, "up") ? 1 : 2; }
        KVec *K = NULL; for (int i = 0; i < nKV; i++) if (KV[i].id == vid) K = &KV[i];
        if (!K) { K = KGROW(KV, nKV); K->id = vid; }
        memcpy(K->v, v, sizeof v); K->part = part; K->col = col; return S_OK;
    }
    if (IS("outVector")) { const char *vid = idArg(c, 0, env); for (int i = 0; i < nKV; i++) if (KV[i].id == vid) { KV[i] = KV[--nKV]; break; } return S_OK; }
    RT(c, "KefRame 에 '%s' 명령어가 없습니다", n);
    return S_OK;
}
#undef IS
/* Emulator · ModelList 가 경로를 그릴 때 (gfx_kef_paths): 경로마다 꺾은선 점 · 키프레임 자리 */
int gfx_kef_route_n(void) { return nKRT; }
int gfx_yun_cams(double (*eye)[3], double (*at)[3], int *mainIx, int cap) {   /* Emulator 카메라 아이콘: YunMint 카메라 (없으면 0 · 메인 = CAM3) */
    *mainIx = -1; if (!yunOn) return 0; int n = 0;
    for (int i = 0; i < nYun && n < cap; i++, n++) { Cam3 *k = ycam(i); memcpy(eye[n], k->eye, sizeof(double) * 3); memcpy(at[n], k->at, sizeof(double) * 3); if (i == yunMain) *mainIx = n; }
    return n;
}
int gfx_kef_cam_path(int a, double (*out)[3], int cap, double (*kf)[3], int kcap, int *nk) {   /* 카메라 애니메이션 a 번째 (cam.*) 의 눈 자리 꺾은선 · 키프레임 자리 — 없으면 -1 */
    int k = -1; KAnim *A = NULL; for (int i = 0; i < nKAN; i++) if (kCamIx(KAN[i].owner) >= 0 && ++k == a) { A = &KAN[i]; break; }
    *nk = 0; if (!A) return -1; int has = 0; for (int i = 0; i < A->ntr; i++) if (A->tr[i].ty == 1) has = 1; if (!has) return 0;
    Cam3 *c = ycam(kCamIx(A->owner)); double e0[3]; memcpy(e0, c->eye, sizeof e0);
    for (int i = 0; i < nKCI; i++) if (KCI[i].alive && KCI[i].A == A) memcpy(e0, KCI[i].e0, sizeof e0);
    double mx = kAnimMax(A); int n = 0;
    for (int s = 0; s <= 64 && n < cap; s++) { double v[3]; memcpy(v, e0, sizeof v); kTrackVal(A, A->owner, 1, mx * s / 64, v, 3); memcpy(out[n++], v, sizeof v); }
    for (int p = 0; p < A->np && *nk < kcap; p++) { double v[3]; memcpy(v, e0, sizeof v); kTrackVal(A, A->owner, 1, A->pms[p], v, 3); memcpy(kf[(*nk)++], v, sizeof v); }
    return n;
}
int gfx_kef_route(int r, double (*out)[3], int cap, double (*kf)[3], int kcap, int *nk) {
    if (r < 0 || r >= nKRT) return 0; const char *E[256]; int V[256], nE, n = kPath(&KRT[r], E, &nE, V);
    int m = n < cap ? n : cap; memcpy(out, KPP, sizeof(*KPP) * m); *nk = 0; for (int i = 0; i < nE && *nk < kcap; i++) { memcpy(kf[*nk], KPP[V[i]], sizeof(double) * 3); (*nk)++; } return m;
}
