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
    if (e->op == '^') { R = v_mat(a->c, a->r); if (!mEmpty(a)) for (int i = 0; i < a->r; i++) for (int j = 0; j < a->c; j++) R.u.m->d[j * a->r + i] = a->d[i * a->c + j]; }
    else R = mScale(a, -1);
    v_free(&A); return R;
}
static Value matBin(Node *e, Env *env) {
    int op = e->op;
    Value A = chkd(ev(e->a, env), e->a), B = chkd(ev(e->b, env), e->b), R;
    if (op == 'e' || op == 'n') { int q = v_eq(A, B); v_free(&A); v_free(&B); return v_num(op == 'e' ? q : !q); }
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
static Value matFn(Node *e, Env *env) {   /* revMatrix(m) · determinant(m) */
    Node *x = e->args.v[0];
    Value A = mOf(chkd(ev(x, env), x), x); Mat *a = A.u.m;
    if (mEmpty(a)) { v_free(&A); RT(e, "%s: 크기가 정해지지 않은 행렬입니다 (기준이 될 크기가 없음)", e->name); }
    Value R = e->matF == 1 ? mInv(a, e) : v_num(mDet(a, e));
    v_free(&A); return R;
}
