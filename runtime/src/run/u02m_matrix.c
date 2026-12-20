/* 행렬 연산 (0.11.1) — run.c 가 포함 (u02 다음)
 *   + - @* (같은 크기) · * (행렬 곱 · 숫자 곱) · / 숫자 · ** int (정사각 · 0 = 단위 행렬 · 음수 = 역행렬의 거듭제곱) · ^ 전치 · - 부호 · revMatrix · determinant
 *   크기가 정해지지 않은 행렬 (행이나 열이 0) 은 계산이 요구하는 크기의 0 행렬로 봄 — 처음 한 번 알림 (크기 설정을 잊은 경우를 찾게)
 *   성분마다 스크립트 반복문을 돌지 않고 여기서 한 번에 (double) */
static int mEmpty(const Mat *m) { return m->r <= 0 || m->c <= 0; }
static Value mOf(Value v, Node *at) { if (v.k != V_MAT) { char *k = kind_txt(v); RT(at, "행렬이 필요합니다 (값: %s)", k); } return v; }
static void mWarn(Node *e, Node *which, int r, int c) {   /* 같은 변수 (변수가 아니면 같은 자리) 는 한 번만 */
    static const void **seen; static int ns, cap;
    const void *key = which->k == N_ID && which->info ? (const void *)which->info : (const void *)which;
    for (int i = 0; i < ns; i++) if (seen[i] == key) return;
    if (ns == cap) { cap = cap ? cap * 2 : 16; seen = jb_realloc(seen, sizeof(void *) * cap); }
    seen[ns++] = key;
    const char *nm = which->k == N_ID ? which->name : "크기가 정해지지 않은 행렬";
    fprintf(stderr, "⚠ %s:%d  %s 을(를) %d × %d 의 0 행렬로 씀 (크기가 아직 정해지지 않음 — jaw.setMatrixRow · setMatrixColumn 으로 정하거나 값을 넣습니다)\n", e->file, e->line, nm, r, c);
}
static void mSizeErr(Node *e, const char *op, const Mat *a, const Mat *b) {
    RT(e, "크기가 다른 행렬은 '%s' 할 수 없습니다 (matrix[%d, %d] %s matrix[%d, %d])", op, a->r, a->c, op, b->r, b->c);
}
static Value mMul(const Mat *a, const Mat *b) {   /* i-k-j 차례 (캐시) */
    Value R = v_mat(a->r, b->c); double *r = R.u.m->d;
    for (int i = 0; i < a->r; i++)
        for (int k = 0; k < a->c; k++) { double x = a->d[i * a->c + k]; if (x == 0) continue; const double *br = b->d + (size_t)k * b->c; double *rr = r + (size_t)i * b->c; for (int j = 0; j < b->c; j++) rr[j] += x * br[j]; }
    return R;
}
static Value mEye(int n) { Value R = v_mat(n, n); for (int i = 0; i < n; i++) R.u.m->d[i * n + i] = 1; return R; }
/* 역행렬: 가우스-요르단 · 부분 피벗 — 피벗이 (가장 큰 성분 × n × 1e-12) 이하면 역행렬 없음 */
static Value mInv(const Mat *a, Node *e) {
    int n = a->r; if (a->r != a->c) RT(e, "역행렬은 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", a->r, a->c);
    double s = 0; for (int i = 0; i < n * n; i++) { if (!isfinite(a->d[i])) RT(e, "NaN · 무한대가 든 행렬은 역행렬을 구할 수 없습니다"); if (fabs(a->d[i]) > s) s = fabs(a->d[i]); }
    double tol = s * n * 1e-12;
    double *m = jb_alloc(sizeof(double) * n * n); memcpy(m, a->d, sizeof(double) * n * n);
    Value R = mEye(n); double *v = R.u.m->d;
    for (int c = 0; c < n; c++) {
        int p = c; for (int i = c + 1; i < n; i++) if (fabs(m[i * n + c]) > fabs(m[p * n + c])) p = i;
        if (!(fabs(m[p * n + c]) > tol)) { free(m); v_free(&R); RT(e, "역행렬이 없습니다 — 행렬식이 0 (또는 거의 0) 입니다 (determinant 로 확인할 수 있습니다)"); }
        if (p != c) for (int j = 0; j < n; j++) { double t = m[c * n + j]; m[c * n + j] = m[p * n + j]; m[p * n + j] = t; t = v[c * n + j]; v[c * n + j] = v[p * n + j]; v[p * n + j] = t; }
        double d = m[c * n + c];
        for (int j = 0; j < n; j++) { m[c * n + j] /= d; v[c * n + j] /= d; }
        for (int i = 0; i < n; i++) if (i != c) { double f = m[i * n + c]; if (f == 0) continue; for (int j = 0; j < n; j++) { m[i * n + j] -= f * m[c * n + j]; v[i * n + j] -= f * v[c * n + j]; } }
    }
    free(m); return R;
}
static int mIsSym(const Mat *a);
/* ── setQuatroMode (0.11.1): 행렬을 256 비트로 — 성분마다 그림자 (Mat.q) 를 쓰고 결과에도 남김 (double 은 반올림) ──
 *   + - @* · * (곱 · 숫자) · / · ** · ^ · -m · revMatrix · determinant (→ quatro) · A \ b · eigenValues · eigenVector (대칭 · 야코비)
 *   분해 (luOf · qrOf · svdOf · rank · cond · pinv) · compEigen* 은 double */
static Q256 QZ_(void) { return q_d(0); }
static Value mqNew(int r, int c) { Value R = v_mat(r, c); int n = r * c; R.u.m->q = jb_alloc(sizeof(Q256) * (size_t)(n > 0 ? n : 1)); for (int i = 0; i < n; i++) R.u.m->q[i] = QZ_(); return R; }
static void mqPut(Mat *m, int i, Q256 v) { m->q[i] = v; m->d[i] = q_tod(v); }
static Q256 nQ(Node *n, Value v) {   /* 숫자 글자는 글자에서 바로 (0.1 이 double 을 거치지 않음) */
    if (n && n->k == N_NUM && !n->cpx) { int ok; Q256 q = q_parse(n->str ? n->str : n->raw, &ok); if (ok) return q; }
    if (n && n->k == N_UN && n->op == '-' && n->a && n->a->k == N_NUM && !n->a->cpx) { int ok; Q256 q = q_parse(n->a->str ? n->a->str : n->a->raw, &ok); if (ok) return q_neg(q); }
    return qd_of(v);
}
static Value mqMul(const Mat *a, const Mat *b) {
    Value R = mqNew(a->r, b->c); Mat *r = R.u.m;
    for (int i = 0; i < a->r; i++) for (int j = 0; j < b->c; j++) {
        Q256 s = QZ_(); for (int k = 0; k < a->c; k++) s = q_add(s, q_mul(m_q(a, i * a->c + k), m_q(b, k * b->c + j)));
        mqPut(r, i * b->c + j, s);
    }
    return R;
}
static Value mqScale(const Mat *a, Q256 k) { Value R = mqNew(a->r, a->c); int n = mEmpty(a) ? 0 : a->r * a->c; for (int i = 0; i < n; i++) mqPut(R.u.m, i, q_mul(m_q(a, i), k)); return R; }
static Value mqEye(int n) { Value R = mqNew(n, n); for (int i = 0; i < n; i++) mqPut(R.u.m, i * n + i, q_d(1)); return R; }
static Value mqInv(const Mat *a, Node *e) {   /* 가우스-요르단 · 부분 피벗 (문턱: 가장 큰 성분 × n × 1e-60) */
    int n = a->r; if (a->r != a->c) RT(e, "역행렬은 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", a->r, a->c);
    double s = 0; for (int i = 0; i < n * n; i++) { if (!isfinite(a->d[i])) RT(e, "NaN · 무한대가 든 행렬은 역행렬을 구할 수 없습니다"); if (fabs(a->d[i]) > s) s = fabs(a->d[i]); }
    double tol = s * n * 1e-60;
    Q256 *m = jb_alloc(sizeof(Q256) * n * n); for (int i = 0; i < n * n; i++) m[i] = m_q(a, i);
    Value R = mqEye(n); Q256 *v = R.u.m->q;
    for (int c = 0; c < n; c++) {
        int p = c; for (int i = c + 1; i < n; i++) if (q_cmp(q_abs(m[i * n + c]), q_abs(m[p * n + c])) > 0) p = i;
        if (!(q_tod(q_abs(m[p * n + c])) > tol)) { free(m); v_free(&R); RT(e, "역행렬이 없습니다 — 행렬식이 0 (또는 거의 0) 입니다 (determinant 로 확인할 수 있습니다)"); }
        if (p != c) for (int j = 0; j < n; j++) { Q256 t = m[c * n + j]; m[c * n + j] = m[p * n + j]; m[p * n + j] = t; t = v[c * n + j]; v[c * n + j] = v[p * n + j]; v[p * n + j] = t; }
        Q256 d = m[c * n + c];
        for (int j = 0; j < n; j++) { m[c * n + j] = q_div(m[c * n + j], d); v[c * n + j] = q_div(v[c * n + j], d); }
        for (int i = 0; i < n; i++) if (i != c) { Q256 f = m[i * n + c]; if (f.c == 0) continue; for (int j = 0; j < n; j++) { m[i * n + j] = q_sub(m[i * n + j], q_mul(f, m[c * n + j])); v[i * n + j] = q_sub(v[i * n + j], q_mul(f, v[c * n + j])); } }
    }
    for (int i = 0; i < n * n; i++) R.u.m->d[i] = q_tod(v[i]);
    free(m); return R;
}
static Q256 mqDet(const Mat *a, Node *e) {
    int n = a->r; if (a->r != a->c) RT(e, "행렬식은 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", a->r, a->c);
    Q256 *m = jb_alloc(sizeof(Q256) * n * n); for (int i = 0; i < n * n; i++) m[i] = m_q(a, i);
    Q256 det = q_d(1);
    for (int c = 0; c < n; c++) {
        int p = c; for (int i = c + 1; i < n; i++) if (q_cmp(q_abs(m[i * n + c]), q_abs(m[p * n + c])) > 0) p = i;
        if (m[p * n + c].c == 0) { free(m); return QZ_(); }
        if (p != c) { for (int j = 0; j < n; j++) { Q256 t = m[c * n + j]; m[c * n + j] = m[p * n + j]; m[p * n + j] = t; } det = q_neg(det); }
        det = q_mul(det, m[c * n + c]);
        for (int i = c + 1; i < n; i++) { Q256 f = q_div(m[i * n + c], m[c * n + c]); for (int j = c; j < n; j++) m[i * n + j] = q_sub(m[i * n + j], q_mul(f, m[c * n + j])); }
    }
    free(m); return det;
}
static Value mqPow(const Mat *a, double kd, Node *e) {
    if (kd != floor(kd) || fabs(kd) > 1e9) RT(e, "거듭제곱 횟수는 정수입니다 (받은 값: %g)", kd);
    long long k = (long long)kd;
    if (a->r != a->c) RT(e, "거듭제곱은 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", a->r, a->c);
    Value base = k < 0 ? mqInv(a, e) : mqScale(a, q_d(1)); if (k < 0) k = -k;
    Value R = mqEye(a->r);
    while (k) { if (k & 1) { Value t = mqMul(R.u.m, base.u.m); v_free(&R); R = t; } k >>= 1; if (k) { Value t = mqMul(base.u.m, base.u.m); v_free(&base); base = t; } }
    v_free(&base); return R;
}
/* 대칭 고윳값 · 고유벡터 (256 비트 순환 야코비) — 결과 규칙은 double 판과 같음 */
static Value mqEigen(const Mat *a, Node *e, int vec) {
    int n = a->r;
    if (a->r != a->c) RT(e, "%s 은(는) 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", e->name, a->r, a->c);
    if (!mIsSym(a)) RT(e, "%s: 대칭 행렬만 됩니다 (지금 판) — isSymmetric(m) 으로 확인 · 대칭으로 만들려면 (m + ^m) / 2", e->name);
    Q256 *m = jb_alloc(sizeof(Q256) * n * n), *v = jb_alloc(sizeof(Q256) * n * n), half = q_div(q_d(1), q_d(2)), fro = QZ_();
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) { m[i * n + j] = q_mul(half, q_add(m_q(a, i * n + j), m_q(a, j * n + i))); v[i * n + j] = q_d(i == j); fro = q_add(fro, q_mul(m[i * n + j], m[i * n + j])); }
    Q256 lim = q_mul(fro, q_pow(q_d(10), q_d(-140)));   /* off² ≤ 1e-140 · ‖A‖² */
    for (int sweep = 0;; sweep++) {
        Q256 off = QZ_(); for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) if (i != j) off = q_add(off, q_mul(m[i * n + j], m[i * n + j]));
        if (q_cmp(off, lim) <= 0 || fro.c == 0) break;
        if (sweep >= 100) { free(m); free(v); RT(e, "%s: 100 번 돌아도 수렴하지 않았습니다", e->name); }
        for (int p = 0; p < n - 1; p++) for (int q = p + 1; q < n; q++) {
            Q256 apq = m[p * n + q]; if (apq.c == 0) continue;
            Q256 th = q_div(q_sub(m[q * n + q], m[p * n + p]), q_add(apq, apq));
            Q256 t = q_div(q_d(th.s ? -1 : 1), q_add(q_abs(th), q_sqrt(q_add(q_mul(th, th), q_d(1)))));
            Q256 c = q_div(q_d(1), q_sqrt(q_add(q_mul(t, t), q_d(1)))), s = q_mul(t, c);
            for (int k = 0; k < n; k++) {
                Q256 x = m[k * n + p], y = m[k * n + q]; m[k * n + p] = q_sub(q_mul(c, x), q_mul(s, y)); m[k * n + q] = q_add(q_mul(s, x), q_mul(c, y));
                x = v[k * n + p]; y = v[k * n + q]; v[k * n + p] = q_sub(q_mul(c, x), q_mul(s, y)); v[k * n + q] = q_add(q_mul(s, x), q_mul(c, y));
            }
            for (int k = 0; k < n; k++) { Q256 x = m[p * n + k], y = m[q * n + k]; m[p * n + k] = q_sub(q_mul(c, x), q_mul(s, y)); m[q * n + k] = q_add(q_mul(s, x), q_mul(c, y)); }
            m[p * n + q] = m[q * n + p] = QZ_();
        }
    }
    int *ix = jb_alloc(sizeof(int) * n);
    for (int i = 0; i < n; i++) { int j = i; while (j > 0 && q_cmp(m[ix[j - 1] * n + ix[j - 1]], m[i * n + i]) > 0) { ix[j] = ix[j - 1]; j--; } ix[j] = i; }
    Value R = vec ? mqNew(n, n) : mqNew(1, n);
    for (int k = 0; k < n; k++) {
        int c0 = ix[k];
        if (!vec) { mqPut(R.u.m, k, m[c0 * n + c0]); continue; }
        int big = 0; for (int i = 1; i < n; i++) if (q_cmp(q_abs(v[i * n + c0]), q_abs(v[big * n + c0])) > 0) big = i;
        int neg = v[big * n + c0].s && v[big * n + c0].c;
        for (int i = 0; i < n; i++) { Q256 x = neg ? q_neg(v[i * n + c0]) : v[i * n + c0]; if (x.c == 0) x = QZ_(); mqPut(R.u.m, i * n + k, x); }
    }
    free(ix); free(m); free(v); return R;
}
static Value matUnQ(Mat *a, int op) {
    Value R;
    if (op == '^') { R = mqNew(a->c, a->r); if (!mEmpty(a)) for (int i = 0; i < a->r; i++) for (int j = 0; j < a->c; j++) mqPut(R.u.m, j * a->r + i, m_q(a, i * a->c + j)); }
    else R = mqScale(a, q_d(-1));
    return R;
}
/* A \ b (0.11.1): 정사각 = LU (부분 피벗) · 행이 더 많으면 Householder QR 최소제곱 — 둘 다 잔차 r = b − A x 를 보정 합 (fma 로 곱의 오차까지) 으로 구해 두 번 다듬음
 *   (보정 합은 플랫폼마다 같은 결과 — long double 은 x86 · ARM · wasm 이 달라 쓰지 않음) */
static void twoSum(double a, double b, double *s, double *e) { double t = a + b, z = t - a; *e = (a - (t - z)) + (b - z); *s = t; }
static double resid(const double *A, int n, const double *x, double b, int i) {   /* b − Σ A[i,j] x[j] (거의 두 배 정밀도) */
    double s = b, c = 0;
    for (int j = 0; j < n; j++) { double p = -A[i * n + j] * x[j], pe = fma(-A[i * n + j], x[j], -p), t, te; twoSum(s, p, &t, &te); s = t; c += te + pe; }
    return s + c;
}
/* setQuatroMode: A \ b 를 256 비트로 — 정사각은 부분 피벗 LU · 행이 많으면 정규 방정식 (AᵀA x = Aᵀb · κ² 도 256 비트에는 넉넉) · 답은 그림자 (256 비트) + 가장 가까운 double */
static Value mSolveQ(const Mat *a, const Mat *b, Node *e, double tol) {
    int m = a->r, n = a->c, k = b->c;
    Q256 *A = jb_alloc(sizeof(Q256) * n * n), *B = jb_alloc(sizeof(Q256) * n * k);
    if (m == n) { for (int i = 0; i < n * n; i++) A[i] = m_q(a, i); for (int i = 0; i < n * k; i++) B[i] = m_q(b, i); }
    else {
        for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) { Q256 s = q_d(0); for (int r = 0; r < m; r++) s = q_add(s, q_mul(m_q(a, r * n + i), m_q(a, r * n + j))); A[i * n + j] = s; }
        for (int i = 0; i < n; i++) for (int j = 0; j < k; j++) { Q256 s = q_d(0); for (int r = 0; r < m; r++) s = q_add(s, q_mul(m_q(a, r * n + i), m_q(b, r * k + j))); B[i * k + j] = s; }
    }
    for (int c = 0; c < n; c++) {
        int p = c; for (int r = c + 1; r < n; r++) if (q_cmp(q_abs(A[r * n + c]), q_abs(A[p * n + c])) > 0) p = r;
        if (q_tod(q_abs(A[p * n + c])) <= (m == n ? tol : tol * tol)) { free(A); free(B); RT(e, "A \\ b: A 의 역행렬이 없습니다 (특이 행렬 · 열이 서로 겹침)"); }
        if (p != c) { for (int j = 0; j < n; j++) { Q256 t = A[c * n + j]; A[c * n + j] = A[p * n + j]; A[p * n + j] = t; } for (int j = 0; j < k; j++) { Q256 t = B[c * k + j]; B[c * k + j] = B[p * k + j]; B[p * k + j] = t; } }
        for (int r = c + 1; r < n; r++) {
            Q256 f = q_div(A[r * n + c], A[c * n + c]); if (f.c == 0) continue;
            for (int j = c; j < n; j++) A[r * n + j] = q_sub(A[r * n + j], q_mul(f, A[c * n + j]));
            for (int j = 0; j < k; j++) B[r * k + j] = q_sub(B[r * k + j], q_mul(f, B[c * k + j]));
        }
    }
    Value R = mqNew(n, k);
    for (int j = 0; j < k; j++) for (int i = n - 1; i >= 0; i--) {
        Q256 s = B[i * k + j]; for (int c = i + 1; c < n; c++) s = q_sub(s, q_mul(A[i * n + c], B[c * k + j]));
        B[i * k + j] = q_div(s, A[i * n + i]); mqPut(R.u.m, i * k + j, B[i * k + j]);
    }
    free(A); free(B); return R;
}
static Value mSolve(const Mat *a, const Mat *b, Node *e) {
    int m = a->r, n = a->c, k = b->c;
    if (mEmpty(a) || mEmpty(b)) RT(e, "A \\ b: 크기가 정해지지 않은 행렬입니다 (matrix[%d, %d] \\ matrix[%d, %d])", a->r, a->c, b->r, b->c);
    if (b->r != m) RT(e, "A \\ b 는 A 와 b 의 행 수가 같아야 합니다 (matrix[%d, %d] \\ matrix[%d, %d])", m, n, b->r, k);
    if (m < n) RT(e, "A \\ b: 식 (행 %d) 이 미지수 (열 %d) 보다 적어 답이 하나로 정해지지 않습니다", m, n);
    double s = 0; for (int i = 0; i < m * n; i++) { if (!isfinite(a->d[i])) RT(e, "A \\ b: NaN · 무한대가 든 행렬은 풀 수 없습니다"); if (fabs(a->d[i]) > s) s = fabs(a->d[i]); }
    for (int i = 0; i < m * k; i++) if (!isfinite(b->d[i])) RT(e, "A \\ b: b 에 NaN · 무한대가 있습니다");
    double tol = s * (m > n ? m : n) * 1e-13;
    if (JB_QMODE) return mSolveQ(a, b, e, s * (m > n ? m : n) * 1e-60);   /* 256 비트: 문턱도 revMatrix (mqInv) 와 같은 1e-60 */
    Value R = v_mat(n, k); double *X = R.u.m->d;
    double *F = jb_alloc(sizeof(double) * m * n); memcpy(F, a->d, sizeof(double) * m * n);
    double *col = jb_alloc(sizeof(double) * (m > n ? m : n)), *x = jb_alloc(sizeof(double) * n), *rr = jb_alloc(sizeof(double) * m);
    int *pv = jb_alloc(sizeof(int) * n); double *tau = jb_alloc(sizeof(double) * n);
    if (m == n) {   /* LU: F = L U (L 은 대각 1 · 아래에) · pv = 줄 바꿈 */
        for (int c = 0; c < n; c++) {
            int p = c; for (int i = c + 1; i < n; i++) if (fabs(F[i * n + c]) > fabs(F[p * n + c])) p = i;
            pv[c] = p;
            if (!(fabs(F[p * n + c]) > tol)) { free(F); free(col); free(x); free(rr); free(pv); free(tau); v_free(&R); RT(e, "A \\ b: A 가 특이 행렬 (역행렬 없음 · 행렬식 0 또는 거의 0) 이라 답이 하나로 정해지지 않습니다"); }
            if (p != c) for (int j = 0; j < n; j++) { double t = F[c * n + j]; F[c * n + j] = F[p * n + j]; F[p * n + j] = t; }
            for (int i = c + 1; i < n; i++) { double f = F[i * n + c] /= F[c * n + c]; if (f != 0) for (int j = c + 1; j < n; j++) F[i * n + j] -= f * F[c * n + j]; }
        }
    } else {   /* Householder QR: F 의 위 삼각 = R · 아래 = 반사 벡터 (첫 성분 1 은 적지 않음) · tau */
        for (int c = 0; c < n; c++) {
            double nr = 0; for (int i = c; i < m; i++) nr = hypot(nr, F[i * n + c]);
            if (!(nr > tol)) { free(F); free(col); free(x); free(rr); free(pv); free(tau); v_free(&R); RT(e, "A \\ b: A 의 열들이 서로 겹쳐 (계수 부족) 최소제곱 답이 하나로 정해지지 않습니다"); }
            double al = F[c * n + c] > 0 ? -nr : nr, v0 = F[c * n + c] - al;
            for (int i = c + 1; i < m; i++) F[i * n + c] /= v0;
            tau[c] = -v0 / al; F[c * n + c] = al;
            for (int j = c + 1; j < n; j++) {
                double w = F[c * n + j]; for (int i = c + 1; i < m; i++) w += F[i * n + c] * F[i * n + j];
                w *= tau[c]; F[c * n + j] -= w; for (int i = c + 1; i < m; i++) F[i * n + j] -= F[i * n + c] * w;
            }
            if (!(fabs(al) > tol)) { free(F); free(col); free(x); free(rr); free(pv); free(tau); v_free(&R); RT(e, "A \\ b: A 의 열들이 서로 겹쳐 (계수 부족) 최소제곱 답이 하나로 정해지지 않습니다"); }
        }
    }
    for (int q = 0; q < k; q++) {
        for (int i = 0; i < m; i++) rr[i] = b->d[i * k + q];
        for (int j = 0; j < n; j++) x[j] = 0;
        for (int it = 0; it < 3; it++) {   /* 0 번째 = 처음 답 · 1 · 2 = 다듬기 (rr = 잔차) */
            if (m == n) {
                for (int i = 0; i < n; i++) col[i] = rr[i];
                for (int c = 0; c < n; c++) if (pv[c] != c) { double t = col[c]; col[c] = col[pv[c]]; col[pv[c]] = t; }
                for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) col[i] -= F[i * n + j] * col[j];
                for (int i = n - 1; i >= 0; i--) { for (int j = i + 1; j < n; j++) col[i] -= F[i * n + j] * col[j]; col[i] /= F[i * n + i]; }
            } else {
                for (int i = 0; i < m; i++) col[i] = rr[i];
                for (int c = 0; c < n; c++) { double w = col[c]; for (int i = c + 1; i < m; i++) w += F[i * n + c] * col[i]; w *= tau[c]; col[c] -= w; for (int i = c + 1; i < m; i++) col[i] -= F[i * n + c] * w; }
                for (int i = n - 1; i >= 0; i--) { for (int j = i + 1; j < n; j++) col[i] -= F[i * n + j] * col[j]; col[i] /= F[i * n + i]; }
            }
            for (int j = 0; j < n; j++) x[j] += col[j];
            for (int i = 0; i < m; i++) rr[i] = resid(a->d, n, x, b->d[i * k + q], i);
        }
        for (int j = 0; j < n; j++) X[j * k + q] = x[j];
    }
    free(F); free(col); free(x); free(rr); free(pv); free(tau);
    return R;
}
/* 행렬식: LU · 부분 피벗 (피벗이 정확히 0 이면 0) */
static double mDet(const Mat *a, Node *e) {
    int n = a->r; if (a->r != a->c) RT(e, "행렬식은 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", a->r, a->c);
    double *m = jb_alloc(sizeof(double) * n * n); memcpy(m, a->d, sizeof(double) * n * n); double det = 1;
    for (int c = 0; c < n; c++) {
        int p = c; for (int i = c + 1; i < n; i++) if (fabs(m[i * n + c]) > fabs(m[p * n + c])) p = i;
        if (m[p * n + c] == 0) { free(m); return 0; }
        if (p != c) { for (int j = 0; j < n; j++) { double t = m[c * n + j]; m[c * n + j] = m[p * n + j]; m[p * n + j] = t; } det = -det; }
        det *= m[c * n + c];
        for (int i = c + 1; i < n; i++) { double f = m[i * n + c] / m[c * n + c]; for (int j = c; j < n; j++) m[i * n + j] -= f * m[c * n + j]; }
    }
    free(m); return det;
}
static Value mPow(const Mat *a, double kd, Node *e) {
    if (kd != floor(kd) || fabs(kd) > 1e9) RT(e, "거듭제곱 횟수는 정수입니다 (받은 값: %g)", kd);
    long long k = (long long)kd;
    if (mEmpty(a)) { if (k > 0) return v_mat(a->r, a->c); RT(e, "크기가 정해지지 않은 행렬은 ** %lld 를 할 수 없습니다 (단위 행렬 · 역행렬은 크기가 필요)", k); }
    if (a->r != a->c) RT(e, "거듭제곱은 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", a->r, a->c);
    Value base = k < 0 ? mInv(a, e) : v_copy((Value){.k = V_MAT, .u.m = (Mat *)a}); if (k < 0) k = -k;
    Value R = mEye(a->r);
    while (k) {   /* 제곱해 가며 곱하기 */
        if (k & 1) { Value t = mMul(R.u.m, base.u.m); v_free(&R); R = t; }
        k >>= 1; if (k) { Value t = mMul(base.u.m, base.u.m); v_free(&base); base = t; }
    }
    v_free(&base); return R;
}
static Value mScale(const Mat *a, double k) { Value R = v_mat(a->r, a->c); int n = mEmpty(a) ? 0 : a->r * a->c; for (int i = 0; i < n; i++) R.u.m->d[i] = a->d[i] * k; return R; }
static Value matUn(Node *e, Env *env) {   /* ^m · -m */
    Value A = mOf(chkd(ev(e->a, env), e->a), e->a); Mat *a = A.u.m; Value R;
    if (JB_QMODE) { R = matUnQ(a, e->op); v_free(&A); return R; }
    if (e->op == '^') { R = v_mat(a->c, a->r); if (!mEmpty(a)) for (int i = 0; i < a->r; i++) for (int j = 0; j < a->c; j++) R.u.m->d[j * a->r + i] = a->d[i * a->c + j]; }
    else R = mScale(a, -1);
    v_free(&A); return R;
}
static Value matBin(Node *e, Env *env) {
    int op = e->op;
    Value A = chkd(ev(e->a, env), e->a), B = chkd(ev(e->b, env), e->b), R;
    if (op == 'e' || op == 'n') { int q = v_eq(A, B); v_free(&A); v_free(&B); return v_num(op == 'e' ? q : !q); }
    if (op == '\\') { Mat *a = mOf(A, e->a).u.m, *b = mOf(B, e->b).u.m; R = mSolve(a, b, e); v_free(&A); v_free(&B); return R; }
    if (JB_QMODE) {   /* 256 비트 (그림자) */
        if (op == '*' && (A.k != V_MAT || B.k != V_MAT)) { int am = A.k == V_MAT; Value M = am ? A : B; Q256 k = am ? nQ(e->b, B) : nQ(e->a, A); R = mqScale(mOf(M, e).u.m, k); v_free(&A); v_free(&B); return R; }
        if (op == '/') { if (B.k == V_MAT) RT(e, "행렬은 숫자로만 나눕니다"); Q256 k = nQ(e->b, B); if (k.c == 0) RT(e, "0으로 나눌 수 없습니다"); R = mqScale(mOf(A, e).u.m, q_div(q_d(1), k)); v_free(&A); v_free(&B); return R; }
        if (op == 'P') { double kd = B.k == V_QD ? q_tod(qd_of(B)) : B.k == V_NUM ? B.u.n : NAN; Mat *a = mOf(A, e).u.m; if (!mEmpty(a)) { R = mqPow(a, kd, e); v_free(&A); v_free(&B); return R; } }
        else {
            Mat *a = mOf(A, e->a).u.m, *b = mOf(B, e->b).u.m;
            if (!mEmpty(a) && !mEmpty(b)) {
                if (op == '*') { if (a->c != b->r) RT(e, "행렬 곱은 앞 행렬의 열 수와 뒤 행렬의 행 수가 같아야 합니다 (matrix[%d, %d] * matrix[%d, %d]) — 성분끼리 곱은 @*", a->r, a->c, b->r, b->c); R = mqMul(a, b); }
                else {
                    if (a->r != b->r || a->c != b->c) mSizeErr(e, op == '@' ? "@*" : op == '+' ? "+" : "-", a, b);
                    R = mqNew(a->r, a->c); int n = a->r * a->c;
                    for (int i = 0; i < n; i++) { Q256 x = m_q(a, i), y = m_q(b, i); mqPut(R.u.m, i, op == '+' ? q_add(x, y) : op == '-' ? q_sub(x, y) : q_mul(x, y)); }
                }
                v_free(&A); v_free(&B); return R;
            }
        }
    }
    if (A.k == V_QD) { double t = q_tod(qd_of(A)); v_free(&A); A = v_num(t); }
    if (B.k == V_QD) { double t = q_tod(qd_of(B)); v_free(&B); B = v_num(t); }
    const char *os = op == '@' ? "@*" : op == 'P' ? "**" : op == '+' ? "+" : op == '-' ? "-" : op == '*' ? "*" : "/";
    if (op == '*' && (A.k == V_NUM || B.k == V_NUM)) { Value M = A.k == V_MAT ? A : B; double k = A.k == V_NUM ? A.u.n : B.u.n; R = mScale(mOf(M, e).u.m, k); v_free(&A); v_free(&B); return R; }
    if (op == '/') { if (B.k != V_NUM) RT(e, "행렬은 숫자로만 나눕니다"); if (B.u.n == 0) RT(e, "0으로 나눌 수 없습니다"); R = mScale(mOf(A, e).u.m, 1 / B.u.n); v_free(&A); return R; }
    if (op == 'P') { R = mPow(mOf(A, e).u.m, B.k == V_NUM ? B.u.n : NAN, e); v_free(&A); v_free(&B); return R; }
    Mat *a = mOf(A, e->a).u.m, *b = mOf(B, e->b).u.m;
    if (op == '*') {
        if (mEmpty(a) || mEmpty(b)) {   /* 0 을 곱한 것 → 0 · 모르는 바깥 크기는 빈 채로 */
            if (a->c > 0 && b->r > 0 && a->c != b->r) RT(e, "행렬 곱은 앞 행렬의 열 수와 뒤 행렬의 행 수가 같아야 합니다 (matrix[%d, %d] * matrix[%d, %d])", a->r, a->c, b->r, b->c);
            int r = a->r, c = b->c;
            if (r > 0 && c > 0) { if (mEmpty(a)) mWarn(e, e->a, r, b->r); else mWarn(e, e->b, a->c, c); }
            R = v_mat(r > 0 ? r : 0, c > 0 ? c : 0);
        } else {
            if (a->c != b->r) RT(e, "행렬 곱은 앞 행렬의 열 수와 뒤 행렬의 행 수가 같아야 합니다 (matrix[%d, %d] * matrix[%d, %d]) — 성분끼리 곱은 @*", a->r, a->c, b->r, b->c);
            R = mMul(a, b);
        }
        v_free(&A); v_free(&B); return R;
    }
    /* + - @*: 같은 크기 · 한쪽이 비었으면 상대 크기의 0 행렬 (정해진 쪽은 맞아야 함) */
    if (mEmpty(a) || mEmpty(b)) {
        Mat *z = mEmpty(a) ? a : b, *o = mEmpty(a) ? b : a;
        if (mEmpty(o)) { R = v_mat(a->r > 0 ? a->r : b->r > 0 ? b->r : 0, a->c > 0 ? a->c : b->c > 0 ? b->c : 0); v_free(&A); v_free(&B); return R; }
        if ((z->r > 0 && z->r != o->r) || (z->c > 0 && z->c != o->c)) mSizeErr(e, os, a, b);
        mWarn(e, mEmpty(a) ? e->a : e->b, o->r, o->c);
        if (op == '@') R = v_mat(o->r, o->c);
        else if (op == '+' || z == b) R = v_copy((Value){.k = V_MAT, .u.m = o});   /* 0 + o · o + 0 · o - 0 */
        else R = mScale(o, -1);                                                  /* 0 - o */
        v_free(&A); v_free(&B); return R;
    }
    if (a->r != b->r || a->c != b->c) mSizeErr(e, os, a, b);
    R = v_mat(a->r, a->c); int n = a->r * a->c; double *r = R.u.m->d;
    if (op == '+') for (int i = 0; i < n; i++) r[i] = a->d[i] + b->d[i];
    else if (op == '-') for (int i = 0; i < n; i++) r[i] = a->d[i] - b->d[i];
    else for (int i = 0; i < n; i++) r[i] = a->d[i] * b->d[i];
    v_free(&A); v_free(&B); return R;
}
/* ── 고윳값 (0.11.1) — 실수 대칭 행렬 · 순환 야코비 회전 (Golub & Van Loan 8.5) ──
 *   대칭 행렬 A 는 회전 J 를 앞뒤로 곱해도 (Jᵀ A J) 고윳값이 그대로 — 비대각 성분 a_pq 를 하나씩 0 으로 만드는 회전을
 *   모든 짝 (p < q) 에 되풀이하면 비대각이 0 으로 줄고 대각에 고윳값이 남음 · 곱해 온 회전들 V = J₁J₂… 의 열이 고유벡터.
 *   결과 규칙: 고윳값은 작은 것부터 (같으면 원래 차례) · 고유벡터마다 절댓값이 가장 큰 성분을 양수로 (같으면 앞 번호) */
static double mSymTol(const Mat *a) { double s = 0; for (int i = 0; i < a->r * a->c; i++) if (fabs(a->d[i]) > s) s = fabs(a->d[i]); return 1e-9 * (s > 1 ? s : 1); }
static int mIsSym(const Mat *a) {
    if (a->r != a->c) return 0;
    int n = a->r; double tol = mSymTol(a);
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (!(fabs(a->d[i * n + j] - a->d[j * n + i]) <= tol)) return 0;
    return 1;
}
static _Thread_local struct { int n; double *in, *val, *vec; } EIG;   /* 마지막 입력 하나 (eigenValues · eigenVector 를 이어 부르면 한 번만 계산) */
static void mEigen(const Mat *a, Node *e) {
    int n = a->r;
    if (a->r != a->c) RT(e, "%s 은(는) 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", e->name, a->r, a->c);
    for (int i = 0; i < n * n; i++) if (!isfinite(a->d[i])) RT(e, "%s: NaN · 무한대가 든 행렬은 고윳값을 구할 수 없습니다", e->name);
    if (EIG.in && EIG.n == n && !memcmp(EIG.in, a->d, sizeof(double) * n * n)) return;
    if (!mIsSym(a)) RT(e, "%s: 대칭 행렬만 됩니다 (지금 판) — isSymmetric(m) 으로 확인 · 대칭으로 만들려면 (m + ^m) / 2", e->name);
    double *m = jb_alloc(sizeof(double) * n * n), *v = jb_alloc(sizeof(double) * n * n);
    double fro = 0;
    for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) {   /* 허용 오차 안의 어긋남 (계산 잡음) 은 (m + ^m) / 2 로 */
        m[i * n + j] = 0.5 * (a->d[i * n + j] + a->d[j * n + i]); v[i * n + j] = i == j; fro += m[i * n + j] * m[i * n + j];
    }
    fro = sqrt(fro);
    int sweep = 0;
    for (;; sweep++) {
        double off = 0; for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) if (i != j) off += m[i * n + j] * m[i * n + j];
        if (sqrt(off) <= 1e-14 * fro || fro == 0) break;
        if (sweep >= 100) { free(m); free(v); RT(e, "%s: 100 번 돌아도 수렴하지 않았습니다", e->name); }
        int rot = 0;
        for (int p = 0; p < n - 1; p++) for (int q = p + 1; q < n; q++) {
            double apq = m[p * n + q]; if (apq == 0) continue;
            double th = (m[q * n + q] - m[p * n + p]) / (2 * apq);
            double t = fabs(th) > 1e150 ? 1 / (2 * th) : (th >= 0 ? 1 : -1) / (fabs(th) + sqrt(th * th + 1));   /* 작은 쪽 각 (|t| ≤ 1) · 넘침 없음 */
            double c = 1 / sqrt(t * t + 1), s = t * c;
            for (int k = 0; k < n; k++) {   /* A ← A J (p · q 열) */
                double x = m[k * n + p], y = m[k * n + q]; m[k * n + p] = c * x - s * y; m[k * n + q] = s * x + c * y;
                x = v[k * n + p]; y = v[k * n + q]; v[k * n + p] = c * x - s * y; v[k * n + q] = s * x + c * y;   /* V ← V J */
            }
            for (int k = 0; k < n; k++) {   /* A ← Jᵀ A (p · q 행) */
                double x = m[p * n + k], y = m[q * n + k]; m[p * n + k] = c * x - s * y; m[q * n + k] = s * x + c * y;
            }
            m[p * n + q] = m[q * n + p] = 0; rot++;
        }
        if (!rot) break;
    }
    int *ix = jb_alloc(sizeof(int) * n);
    for (int i = 0; i < n; i++) {   /* 작은 것부터 · 같은 값은 원래 차례 (삽입 정렬 = 안정) */
        int j = i; while (j > 0 && m[ix[j - 1] * n + ix[j - 1]] > m[i * n + i]) { ix[j] = ix[j - 1]; j--; }
        ix[j] = i;
    }
    free(EIG.in); free(EIG.val); free(EIG.vec);
    EIG.n = n; EIG.in = jb_alloc(sizeof(double) * n * n); memcpy(EIG.in, a->d, sizeof(double) * n * n);
    EIG.val = jb_alloc(sizeof(double) * n); EIG.vec = jb_alloc(sizeof(double) * n * n);
    for (int k = 0; k < n; k++) {
        int c0 = ix[k]; EIG.val[k] = m[c0 * n + c0];
        int big = 0; for (int i = 1; i < n; i++) if (fabs(v[i * n + c0]) > fabs(v[big * n + c0])) big = i;
        double sg = v[big * n + c0] < 0 ? -1 : 1;
        for (int i = 0; i < n; i++) { double x = sg * v[i * n + c0]; EIG.vec[i * n + k] = x == 0 ? 0 : x; }   /* -0 을 0 으로 */
    }
    if (getenv("JB_EIG_STAT")) fprintf(stderr, "[eig] n=%d sweeps=%d\n", n, sweep);
    free(ix); free(m); free(v);
}
/* 행렬 분해 (0.11.1): luOf · qrOf · svdOf → [["L", L], …] (d["L"] 로) · rank · cond · pinv
 *   LU: P A = L U (부분 피벗 · L 대각 1) · QR: Householder (얇은 Q m×n · R n×n · R 의 대각 ≥ 0) · SVD: 단측 야코비 (Hestenes — 열 짝을 돌려 서로 수직이 될 때까지)
 *   결과 규칙: 특이값은 큰 것부터 · U 의 열마다 절댓값이 가장 큰 성분을 양수로 (V 도 같이) — 고유벡터와 같음 · rank 의 문턱 = max(m, n) · σ_max · 2^-52 (NumPy 와 같음) */
static Value mPairs(int n, const char **k, Value *v) {
    Value R = v_list(1);
    for (int i = 0; i < n; i++) { Value p = v_list(1); list_push(p.u.l, v_str(k[i])); list_push(p.u.l, v[i]); list_push(R.u.l, p); }
    return R;
}
static void mSvd(const Mat *a, double *U, double *S, double *V, int *kk) {   /* a m×n → U m×k · S k · V n×k (k = min(m, n)) */
    int m = a->r, n = a->c, tr = m < n;
    int M = tr ? n : m, N = tr ? m : n;   /* M ≥ N 꼴로 (넓으면 전치) */
    double *W = jb_alloc(sizeof(double) * M * N), *Q = jb_alloc(sizeof(double) * N * N);
    for (int i = 0; i < M; i++) for (int j = 0; j < N; j++) W[i * N + j] = tr ? a->d[j * n + i] : a->d[i * n + j];
    for (int i = 0; i < N * N; i++) Q[i] = 0; for (int i = 0; i < N; i++) Q[i * N + i] = 1;
    for (int sw = 0; sw < 80; sw++) {
        int rot = 0;
        for (int p = 0; p < N - 1; p++) for (int q = p + 1; q < N; q++) {
            double al = 0, be = 0, ga = 0;
            for (int i = 0; i < M; i++) { double x = W[i * N + p], y = W[i * N + q]; al += x * x; be += y * y; ga += x * y; }
            if (ga == 0 || fabs(ga) <= 1e-15 * sqrt(al * be)) continue;
            rot = 1;
            double ze = (be - al) / (2 * ga), t = (ze >= 0 ? 1 : -1) / (fabs(ze) + sqrt(1 + ze * ze)), c = 1 / sqrt(1 + t * t), s = c * t;
            for (int i = 0; i < M; i++) { double x = W[i * N + p], y = W[i * N + q]; W[i * N + p] = c * x - s * y; W[i * N + q] = s * x + c * y; }
            for (int i = 0; i < N; i++) { double x = Q[i * N + p], y = Q[i * N + q]; Q[i * N + p] = c * x - s * y; Q[i * N + q] = s * x + c * y; }
        }
        if (!rot) break;
    }
    int *ord = jb_alloc(sizeof(int) * N); double *sg = jb_alloc(sizeof(double) * N);
    for (int j = 0; j < N; j++) { double t = 0; for (int i = 0; i < M; i++) t = hypot(t, W[i * N + j]); sg[j] = t; ord[j] = j; }
    for (int i = 1; i < N; i++) { int o = ord[i], j = i; while (j > 0 && sg[ord[j - 1]] < sg[o]) { ord[j] = ord[j - 1]; j--; } ord[j] = o; }   /* 큰 것부터 (같으면 원래 차례) */
    for (int r = 0; r < N; r++) {
        int j = ord[r]; double s = sg[j]; S[r] = s;
        double *Lc = tr ? V : U, *Rc = tr ? U : V; int lm = tr ? n : m, rn = tr ? m : n;   /* W 쪽 = 왼쪽 (전치면 V) · Q 쪽 = 오른쪽 */
        for (int i = 0; i < M; i++) Lc[i * N + r] = s > 0 ? W[i * N + j] / s : 0;
        for (int i = 0; i < N; i++) Rc[i * N + r] = Q[i * N + j];
        (void)lm; (void)rn;
        int bi = 0; double bv = 0; double *Uc = U; int um = m;   /* 부호: U 의 열에서 절댓값이 가장 큰 성분을 양수로 */
        for (int i = 0; i < um; i++) { double x = fabs(Uc[i * N + r]); if (x > bv + 1e-12 * bv) { bv = x; bi = i; } }
        if (bv == 0) { int vn = n; for (int i = 0; i < vn; i++) { double x = fabs(V[i * N + r]); if (x > bv + 1e-12 * bv) { bv = x; bi = i; } } if (V[bi * N + r] < 0) { for (int i = 0; i < m; i++) U[i * N + r] = -U[i * N + r]; for (int i = 0; i < n; i++) V[i * N + r] = -V[i * N + r]; } }
        else if (Uc[bi * N + r] < 0) { for (int i = 0; i < m; i++) U[i * N + r] = -U[i * N + r]; for (int i = 0; i < n; i++) V[i * N + r] = -V[i * N + r]; }
    }
    *kk = N; free(W); free(Q); free(ord); free(sg);
}
static Value mDecomp(const Mat *a, Node *e) {
    int m = a->r, n = a->c;
    for (int i = 0; i < m * n; i++) if (!isfinite(a->d[i])) RT(e, "%s: NaN · 무한대가 든 행렬은 분해할 수 없습니다", e->name);
    if (e->matF == 8) {   /* LU */
        if (m != n) RT(e, "luOf 는 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", m, n);
        Value L = mEye(n), U = v_mat(n, n), P = v_mat(n, n); double *F = U.u.m->d; memcpy(F, a->d, sizeof(double) * n * n);
        int *pv = jb_alloc(sizeof(int) * n); for (int i = 0; i < n; i++) pv[i] = i;
        double *l = L.u.m->d;
        for (int c = 0; c < n; c++) {
            int p = c; for (int i = c + 1; i < n; i++) if (fabs(F[i * n + c]) > fabs(F[p * n + c])) p = i;
            if (p != c) { for (int j = 0; j < n; j++) { double t = F[c * n + j]; F[c * n + j] = F[p * n + j]; F[p * n + j] = t; } for (int j = 0; j < c; j++) { double t = l[c * n + j]; l[c * n + j] = l[p * n + j]; l[p * n + j] = t; } int t = pv[c]; pv[c] = pv[p]; pv[p] = t; }
            if (F[c * n + c] == 0) continue;   /* 특이: 그 열은 이미 0 */
            for (int i = c + 1; i < n; i++) { double f = F[i * n + c] / F[c * n + c]; l[i * n + c] = f; F[i * n + c] = 0; if (f != 0) for (int j = c + 1; j < n; j++) F[i * n + j] -= f * F[c * n + j]; }
        }
        for (int i = 0; i < n; i++) P.u.m->d[i * n + pv[i]] = 1;
        free(pv);
        const char *k[3] = {"L", "U", "P"}; Value v[3] = {L, U, P}; return mPairs(3, k, v);
    }
    if (e->matF == 9) {   /* QR (얇은 꼴) */
        if (m < n) RT(e, "qrOf 는 행이 열보다 적지 않은 행렬만 됩니다 (받은 값: matrix[%d, %d] — 넓은 행렬은 svdOf)", m, n);
        double *F = jb_alloc(sizeof(double) * m * n), *tau = jb_alloc(sizeof(double) * n); memcpy(F, a->d, sizeof(double) * m * n);
        for (int c = 0; c < n; c++) {
            double nr = 0; for (int i = c; i < m; i++) nr = hypot(nr, F[i * n + c]);
            if (nr == 0) { tau[c] = 0; continue; }
            double al = F[c * n + c] > 0 ? -nr : nr, v0 = F[c * n + c] - al;
            for (int i = c + 1; i < m; i++) F[i * n + c] /= v0;
            tau[c] = -v0 / al; F[c * n + c] = al;
            for (int j = c + 1; j < n; j++) { double w = F[c * n + j]; for (int i = c + 1; i < m; i++) w += F[i * n + c] * F[i * n + j]; w *= tau[c]; F[c * n + j] -= w; for (int i = c + 1; i < m; i++) F[i * n + j] -= F[i * n + c] * w; }
        }
        Value Q = v_mat(m, n), R = v_mat(n, n); double *q = Q.u.m->d, *r = R.u.m->d;
        for (int i = 0; i < n; i++) for (int j = i; j < n; j++) r[i * n + j] = F[i * n + j];
        for (int j = 0; j < n; j++) {   /* Q 의 j 열 = H0 H1 … e_j */
            double *col = jb_alloc(sizeof(double) * m); for (int i = 0; i < m; i++) col[i] = i == j;
            for (int c = n - 1; c >= 0; c--) { if (tau[c] == 0) continue; double w = col[c]; for (int i = c + 1; i < m; i++) w += F[i * n + c] * col[i]; w *= tau[c]; col[c] -= w; for (int i = c + 1; i < m; i++) col[i] -= F[i * n + c] * w; }
            for (int i = 0; i < m; i++) q[i * n + j] = col[i]; free(col);
        }
        for (int i = 0; i < n; i++) if (r[i * n + i] < 0) { for (int j = i; j < n; j++) r[i * n + j] = -r[i * n + j]; for (int t = 0; t < m; t++) q[t * n + i] = -q[t * n + i]; }   /* R 의 대각 ≥ 0 */
        free(F); free(tau);
        const char *k[2] = {"Q", "R"}; Value v[2] = {Q, R}; return mPairs(2, k, v);
    }
    int K = m < n ? m : n; double *U = jb_alloc(sizeof(double) * m * K), *S = jb_alloc(sizeof(double) * K), *V = jb_alloc(sizeof(double) * n * K); int kk;
    mSvd(a, U, S, V, &kk);
    double tol = (m > n ? m : n) * (K ? S[0] : 0) * 2.220446049250313e-16;
    Value R;
    if (e->matF == 10) {
        Value Um = v_mat(m, K), Sm = v_mat(1, K), Vm = v_mat(n, K);
        memcpy(Um.u.m->d, U, sizeof(double) * m * K); memcpy(Sm.u.m->d, S, sizeof(double) * K); memcpy(Vm.u.m->d, V, sizeof(double) * n * K);
        const char *k[3] = {"U", "S", "V"}; Value v[3] = {Um, Sm, Vm}; R = mPairs(3, k, v);
    } else if (e->matF == 11) { int rk = 0; for (int i = 0; i < K; i++) if (S[i] > tol) rk++; R = v_num(rk); }
    else if (e->matF == 12) R = v_num(K == 0 ? 0 : S[K - 1] == 0 ? INFINITY : S[0] / S[K - 1]);
    else {   /* pinv = V Σ⁺ Uᵀ (n × m) */
        R = v_mat(n, m); double *p = R.u.m->d;
        for (int i = 0; i < n; i++) for (int j = 0; j < m; j++) { double t = 0; for (int r = 0; r < K; r++) if (S[r] > tol) t += V[i * K + r] * U[j * K + r] / S[r]; p[i * m + j] = t; }
    }
    free(U); free(S); free(V); return R;
}
/* setQuatroMode: 분해도 256 비트 — 규칙 (차례 · 부호) 은 double 판과 같음 · 결과 행렬에 그림자 · cond → quatro · rank 의 문턱 = max(m, n) · σ_max · 2^-230 */
static Q256 qHyp(Q256 a, Q256 b) { return q_sqrt(q_add(q_mul(a, a), q_mul(b, b))); }
static void mqSvd(const Mat *a, Q256 *U, Q256 *S, Q256 *V, int *kk) {
    int m = a->r, n = a->c, tr = m < n, M = tr ? n : m, N = tr ? m : n;
    Q256 *W = jb_alloc(sizeof(Q256) * M * N), *Qm = jb_alloc(sizeof(Q256) * N * N), eps = q_pow(q_d(2), q_d(-232));
    for (int i = 0; i < M; i++) for (int j = 0; j < N; j++) W[i * N + j] = tr ? m_q(a, j * n + i) : m_q(a, i * n + j);
    for (int i = 0; i < N * N; i++) Qm[i] = q_d(0); for (int i = 0; i < N; i++) Qm[i * N + i] = q_d(1);
    for (int sw = 0; sw < 80; sw++) {
        int rot = 0;
        for (int p = 0; p < N - 1; p++) for (int q = p + 1; q < N; q++) {
            Q256 al = q_d(0), be = q_d(0), ga = q_d(0);
            for (int i = 0; i < M; i++) { Q256 x = W[i * N + p], y = W[i * N + q]; al = q_add(al, q_mul(x, x)); be = q_add(be, q_mul(y, y)); ga = q_add(ga, q_mul(x, y)); }
            if (ga.c == 0 || q_cmp(q_abs(ga), q_mul(eps, q_sqrt(q_mul(al, be)))) <= 0) continue;
            rot = 1;
            Q256 ze = q_div(q_sub(be, al), q_add(ga, ga)), t = q_div(q_d(ze.s && ze.c ? -1 : 1), q_add(q_abs(ze), q_sqrt(q_add(q_d(1), q_mul(ze, ze)))));
            Q256 c = q_div(q_d(1), q_sqrt(q_add(q_d(1), q_mul(t, t)))), sn = q_mul(c, t);
            for (int i = 0; i < M; i++) { Q256 x = W[i * N + p], y = W[i * N + q]; W[i * N + p] = q_sub(q_mul(c, x), q_mul(sn, y)); W[i * N + q] = q_add(q_mul(sn, x), q_mul(c, y)); }
            for (int i = 0; i < N; i++) { Q256 x = Qm[i * N + p], y = Qm[i * N + q]; Qm[i * N + p] = q_sub(q_mul(c, x), q_mul(sn, y)); Qm[i * N + q] = q_add(q_mul(sn, x), q_mul(c, y)); }
        }
        if (!rot) break;
    }
    int *ord = jb_alloc(sizeof(int) * N); Q256 *sg = jb_alloc(sizeof(Q256) * N);
    for (int j = 0; j < N; j++) { Q256 t = q_d(0); for (int i = 0; i < M; i++) t = q_add(t, q_mul(W[i * N + j], W[i * N + j])); sg[j] = q_sqrt(t); ord[j] = j; }
    for (int i = 1; i < N; i++) { int o = ord[i], j = i; while (j > 0 && q_cmp(sg[ord[j - 1]], sg[o]) < 0) { ord[j] = ord[j - 1]; j--; } ord[j] = o; }
    Q256 tiny = q_pow(q_d(10), q_d(-60));
    for (int r = 0; r < N; r++) {
        int j = ord[r]; Q256 sv = sg[j]; S[r] = sv;
        Q256 *Lc = tr ? V : U, *Rc = tr ? U : V;
        for (int i = 0; i < M; i++) Lc[i * N + r] = sv.c ? q_div(W[i * N + j], sv) : q_d(0);
        for (int i = 0; i < N; i++) Rc[i * N + r] = Qm[i * N + j];
        int bi = 0; Q256 bv = q_d(0);
        for (int i = 0; i < m; i++) { Q256 x = q_abs(U[i * N + r]); if (q_cmp(x, q_add(bv, q_mul(tiny, bv))) > 0) { bv = x; bi = i; } }
        int flip;
        if (bv.c == 0) { for (int i = 0; i < n; i++) { Q256 x = q_abs(V[i * N + r]); if (q_cmp(x, q_add(bv, q_mul(tiny, bv))) > 0) { bv = x; bi = i; } } flip = V[bi * N + r].s && V[bi * N + r].c; }
        else flip = U[bi * N + r].s && U[bi * N + r].c;
        if (flip) { for (int i = 0; i < m; i++) U[i * N + r] = q_neg(U[i * N + r]); for (int i = 0; i < n; i++) V[i * N + r] = q_neg(V[i * N + r]); }
    }
    *kk = N; free(W); free(Qm); free(ord); free(sg);
}
static Value mqFrom(int r, int c, const Q256 *q) { Value R = mqNew(r, c); for (int i = 0; i < r * c; i++) mqPut(R.u.m, i, q[i].c == 0 ? q_d(0) : q[i]); return R; }
static Value mqDecomp(const Mat *a, Node *e) {
    int m = a->r, n = a->c;
    for (int i = 0; i < m * n; i++) if (!isfinite(a->d[i])) RT(e, "%s: NaN · 무한대가 든 행렬은 분해할 수 없습니다", e->name);
    if (e->matF == 8) {   /* LU */
        if (m != n) RT(e, "luOf 는 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", m, n);
        Q256 *F = jb_alloc(sizeof(Q256) * n * n), *l = jb_alloc(sizeof(Q256) * n * n); int *pv = jb_alloc(sizeof(int) * n);
        for (int i = 0; i < n * n; i++) { F[i] = m_q(a, i); l[i] = q_d(i / n == i % n); }
        for (int i = 0; i < n; i++) pv[i] = i;
        for (int c = 0; c < n; c++) {
            int p = c; for (int i = c + 1; i < n; i++) if (q_cmp(q_abs(F[i * n + c]), q_abs(F[p * n + c])) > 0) p = i;
            if (p != c) { for (int j = 0; j < n; j++) { Q256 t = F[c * n + j]; F[c * n + j] = F[p * n + j]; F[p * n + j] = t; } for (int j = 0; j < c; j++) { Q256 t = l[c * n + j]; l[c * n + j] = l[p * n + j]; l[p * n + j] = t; } int t = pv[c]; pv[c] = pv[p]; pv[p] = t; }
            if (F[c * n + c].c == 0) continue;
            for (int i = c + 1; i < n; i++) { Q256 f = q_div(F[i * n + c], F[c * n + c]); l[i * n + c] = f; F[i * n + c] = q_d(0); if (f.c) for (int j = c + 1; j < n; j++) F[i * n + j] = q_sub(F[i * n + j], q_mul(f, F[c * n + j])); }
        }
        Value L = mqFrom(n, n, l), U = mqFrom(n, n, F), P = v_mat(n, n);
        for (int i = 0; i < n; i++) P.u.m->d[i * n + pv[i]] = 1;
        free(F); free(l); free(pv);
        const char *k[3] = {"L", "U", "P"}; Value v[3] = {L, U, P}; return mPairs(3, k, v);
    }
    if (e->matF == 9) {   /* QR (얇은 꼴 · Householder) */
        if (m < n) RT(e, "qrOf 는 행이 열보다 적지 않은 행렬만 됩니다 (받은 값: matrix[%d, %d] — 넓은 행렬은 svdOf)", m, n);
        Q256 *F = jb_alloc(sizeof(Q256) * m * n), *tau = jb_alloc(sizeof(Q256) * n);
        for (int i = 0; i < m * n; i++) F[i] = m_q(a, i);
        for (int c = 0; c < n; c++) {
            Q256 nr = q_d(0); for (int i = c; i < m; i++) nr = q_add(nr, q_mul(F[i * n + c], F[i * n + c])); nr = q_sqrt(nr);
            if (nr.c == 0) { tau[c] = q_d(0); continue; }
            int pos = F[c * n + c].c && !F[c * n + c].s;
            Q256 al = pos ? q_neg(nr) : nr, v0 = q_sub(F[c * n + c], al);
            for (int i = c + 1; i < m; i++) F[i * n + c] = q_div(F[i * n + c], v0);
            tau[c] = q_neg(q_div(v0, al)); F[c * n + c] = al;
            for (int j = c + 1; j < n; j++) { Q256 w = F[c * n + j]; for (int i = c + 1; i < m; i++) w = q_add(w, q_mul(F[i * n + c], F[i * n + j])); w = q_mul(w, tau[c]); F[c * n + j] = q_sub(F[c * n + j], w); for (int i = c + 1; i < m; i++) F[i * n + j] = q_sub(F[i * n + j], q_mul(F[i * n + c], w)); }
        }
        Q256 *q = jb_alloc(sizeof(Q256) * m * n), *r = jb_alloc(sizeof(Q256) * n * n), *col = jb_alloc(sizeof(Q256) * m);
        for (int i = 0; i < n * n; i++) r[i] = q_d(0);
        for (int i = 0; i < n; i++) for (int j = i; j < n; j++) r[i * n + j] = F[i * n + j];
        for (int j = 0; j < n; j++) {
            for (int i = 0; i < m; i++) col[i] = q_d(i == j);
            for (int c = n - 1; c >= 0; c--) { if (tau[c].c == 0) continue; Q256 w = col[c]; for (int i = c + 1; i < m; i++) w = q_add(w, q_mul(F[i * n + c], col[i])); w = q_mul(w, tau[c]); col[c] = q_sub(col[c], w); for (int i = c + 1; i < m; i++) col[i] = q_sub(col[i], q_mul(F[i * n + c], w)); }
            for (int i = 0; i < m; i++) q[i * n + j] = col[i];
        }
        for (int i = 0; i < n; i++) if (r[i * n + i].s && r[i * n + i].c) { for (int j = i; j < n; j++) r[i * n + j] = q_neg(r[i * n + j]); for (int t = 0; t < m; t++) q[t * n + i] = q_neg(q[t * n + i]); }
        Value Qv = mqFrom(m, n, q), Rv = mqFrom(n, n, r);
        free(F); free(tau); free(q); free(r); free(col);
        const char *k[2] = {"Q", "R"}; Value v[2] = {Qv, Rv}; return mPairs(2, k, v);
    }
    int K = m < n ? m : n; Q256 *U = jb_alloc(sizeof(Q256) * m * K), *S = jb_alloc(sizeof(Q256) * (K ? K : 1)), *V = jb_alloc(sizeof(Q256) * n * K); int kk;
    mqSvd(a, U, S, V, &kk);
    Q256 tol = K ? q_mul(q_mul(q_d(m > n ? m : n), S[0]), q_pow(q_d(2), q_d(-230))) : q_d(0);
    Value R;
    if (e->matF == 10) {
        Value Um = mqFrom(m, K, U), Sm = mqFrom(1, K, S), Vm = mqFrom(n, K, V);
        const char *k[3] = {"U", "S", "V"}; Value v[3] = {Um, Sm, Vm}; R = mPairs(3, k, v);
    } else if (e->matF == 11) { int rk = 0; for (int i = 0; i < K; i++) if (q_cmp(S[i], tol) > 0) rk++; R = v_num(rk); }
    else if (e->matF == 12) R = K == 0 ? v_qd(q_d(0)) : S[K - 1].c == 0 ? v_num(INFINITY) : v_qd(q_div(S[0], S[K - 1]));
    else {
        Q256 *P = jb_alloc(sizeof(Q256) * n * m);
        for (int i = 0; i < n; i++) for (int j = 0; j < m; j++) { Q256 t = q_d(0); for (int r = 0; r < K; r++) if (q_cmp(S[r], tol) > 0) t = q_add(t, q_div(q_mul(V[i * K + r], U[j * K + r]), S[r])); P[i * m + j] = t; }
        R = mqFrom(n, m, P); free(P);
    }
    free(U); free(S); free(V); return R;
}
static Value matFn(Node *e, Env *env) {   /* revMatrix(m) · determinant(m) · eigenValues(m) · eigenVector(m) · isSymmetric(m) */
    Node *x = e->args.v[0];
    Value A = mOf(chkd(ev(x, env), x), x); Mat *a = A.u.m;
    if (mEmpty(a)) { v_free(&A); RT(e, "%s: 크기가 정해지지 않은 행렬입니다 (기준이 될 크기가 없음)", e->name); }
    Value R;
    if (JB_QMODE && e->matF >= 8) { R = mqDecomp(a, e); v_free(&A); return R; }   /* 분해 · rank · cond · pinv 를 256 비트로 */
    if (JB_QMODE && (e->matF <= 4)) {   /* revMatrix · determinant · eigenValues · eigenVector 를 256 비트로 */
        if (e->matF == 1) R = mqInv(a, e); else if (e->matF == 2) R = v_qd(mqDet(a, e)); else R = mqEigen(a, e, e->matF == 4);
        v_free(&A); return R;
    }
    if (e->matF == 1) R = mInv(a, e);
    else if (e->matF == 2) R = v_num(mDet(a, e));
    else if (e->matF == 5) R = v_num(mIsSym(a));
    else if (e->matF >= 8) R = mDecomp(a, e);
    else if (e->matF >= 6) {   /* compEigenValues · compEigenVector — 일반 실수 행렬 (advmath.c) */
        if (a->r != a->c) { int nr = a->r, nc = a->c; v_free(&A); RT(e, "%s 은(는) 정사각 행렬만 됩니다 (받은 값: matrix[%d, %d])", e->name, nr, nc); }
        for (int i = 0; i < a->r * a->c; i++) if (!isfinite(a->d[i])) { v_free(&A); RT(e, "%s: NaN · 무한대가 든 행렬은 고윳값을 구할 수 없습니다", e->name); }
        int k = 0; if (e->matF == 7) { double kd = evn(e->args.v[1], env); if (kd != floor(kd)) { v_free(&A); RT(e->args.v[1], "compEigenVector 의 번호는 정수입니다 (받은 값: %g)", kd); } k = (int)kd; if (k < 1 || k > a->r) { int nr = a->r; v_free(&A); RT(e->args.v[1], "compEigenVector 의 번호는 1 ~ %d 입니다 (compEigenValues(m)[k] 와 짝 · 받은 값: %d)", nr, k); } }
        R = JB_QMODE ? adv_eigenQ(a, a->r, k, e) : adv_eigen(a->d, a->r, k, e);
    }
    else {
        mEigen(a, e); int n = EIG.n;
        if (e->matF == 3) { R = v_mat(1, n); memcpy(R.u.m->d, EIG.val, sizeof(double) * n); }
        else { R = v_mat(n, n); memcpy(R.u.m->d, EIG.vec, sizeof(double) * n * n); }
    }
    v_free(&A); return R;
}
