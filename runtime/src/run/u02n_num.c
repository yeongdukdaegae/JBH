/* 복소수 (comp) · 무한 자릿수 int (jaw.setInfinite) 계산 (0.11.1) — run.c 가 포함 (u02m 다음)
 *   복소수: 값 = V_CPX [실수부, 허수부] (double) · + - * / ** · -z · == != · abs(z) · 숫자와 섞으면 허수부 0
 *   무한 자릿수: 값 = V_BIG (10⁹ 진법) · 검사기가 jaw.setInfinite 변수를 쓰는 식에 big 을 붙임 → + - * / % · 비교 · -n
 *     / 와 % 는 int 와 같은 규칙 (0 쪽으로 버림 · 나머지의 부호 = 나눠지는 수) · 0 으로 나누면 오류 */

/* ---- 무한 자릿수 ---- */
#define BB 1000000000u
static Big *bNew(int cap) { Big *b = jb_calloc(sizeof(Big)); b->d = jb_calloc(sizeof(uint32_t) * (size_t)(cap > 0 ? cap : 1)); return b; }
static void bTrim(Big *b) { while (b->n && !b->d[b->n - 1]) b->n--; if (!b->n) b->neg = 0; }
static Value bVal(Big *b) { bTrim(b); Value v; v.k = V_BIG; v.u.bg = b; return v; }
static Big *bOf(Value v, Node *at) {   /* 값 → 새 Big (int · float 는 소수점 아래 버림) */
    if (v.k == V_BIG) { Big *b = bNew(v.u.bg->n); b->neg = v.u.bg->neg; b->n = v.u.bg->n; memcpy(b->d, v.u.bg->d, sizeof(uint32_t) * (size_t)b->n); return b; }
    if (v.k == V_NUM) { Value t = v_bigd(v.u.n); return t.u.bg; }
    char *k = kind_txt(v); RT(at, "무한 자릿수 int 계산에는 정수가 필요합니다 (값: %s)", k); return NULL;
}
static void bFree(Big *b) { if (b) { free(b->d); free(b); } }
static int bCmpAbs(const Big *a, const Big *b) {
    if (a->n != b->n) return a->n < b->n ? -1 : 1;
    for (int i = a->n - 1; i >= 0; i--) if (a->d[i] != b->d[i]) return a->d[i] < b->d[i] ? -1 : 1;
    return 0;
}
static int bCmp(const Big *a, const Big *b) {
    if (a->neg != b->neg) return a->neg ? -1 : 1;
    int c = bCmpAbs(a, b); return a->neg ? -c : c;
}
static Big *bAddAbs(const Big *a, const Big *b) {
    int n = a->n > b->n ? a->n : b->n; Big *r = bNew(n + 1); uint64_t c = 0;
    for (int i = 0; i < n; i++) { uint64_t s = c + (i < a->n ? a->d[i] : 0) + (i < b->n ? b->d[i] : 0); r->d[i] = (uint32_t)(s % BB); c = s / BB; }
    r->n = n; if (c) r->d[r->n++] = (uint32_t)c; return r;
}
static Big *bSubAbs(const Big *a, const Big *b) {   /* |a| ≥ |b| */
    Big *r = bNew(a->n); int64_t br = 0;
    for (int i = 0; i < a->n; i++) { int64_t s = (int64_t)a->d[i] - br - (i < b->n ? b->d[i] : 0); br = s < 0; if (s < 0) s += BB; r->d[i] = (uint32_t)s; }
    r->n = a->n; bTrim(r); return r;
}
static Big *bAdd(const Big *a, const Big *b, int subB) {
    int bn = b->neg ^ subB; Big *r;
    if (a->neg == bn) { r = bAddAbs(a, b); r->neg = a->neg; }
    else if (bCmpAbs(a, b) >= 0) { r = bSubAbs(a, b); r->neg = a->neg; }
    else { r = bSubAbs(b, a); r->neg = bn; }
    bTrim(r); return r;
}
static Big *bMul(const Big *a, const Big *b) {
    Big *r = bNew(a->n + b->n + 1);
    for (int i = 0; i < a->n; i++) {
        uint64_t c = 0;
        for (int j = 0; j < b->n || c; j++) {
            uint64_t s = r->d[i + j] + c + (j < b->n ? (uint64_t)a->d[i] * b->d[j] : 0);
            r->d[i + j] = (uint32_t)(s % BB); c = s / BB;
        }
    }
    r->n = a->n + b->n + 1; r->neg = a->neg != b->neg; bTrim(r); return r;
}
static Big *bMulSmall(const Big *a, uint32_t m) {
    Big *r = bNew(a->n + 2); uint64_t c = 0;
    for (int i = 0; i < a->n; i++) { uint64_t s = (uint64_t)a->d[i] * m + c; r->d[i] = (uint32_t)(s % BB); c = s / BB; }
    r->n = a->n; while (c) { r->d[r->n++] = (uint32_t)(c % BB); c /= BB; }
    bTrim(r); return r;
}
/* |a| / |b| → 몫 · 나머지 (부호 없음) — 긴 나눗셈: 자리마다 b·m ≤ R 인 가장 큰 m 을 이분법으로 (0 ~ 10⁹-1) */
static void bDivAbs(const Big *a, const Big *b, Big **q, Big **r) {
    Big *Q = bNew(a->n + 1), *R = bNew(b->n + 2); Q->n = a->n;
    for (int i = a->n - 1; i >= 0; i--) {
        R->d = jb_realloc(R->d, sizeof(uint32_t) * (size_t)(R->n + 2));   /* R = R · 10⁹ + a[i] */
        memmove(R->d + 1, R->d, sizeof(uint32_t) * (size_t)R->n); R->d[0] = a->d[i]; R->n++; bTrim(R);
        uint32_t lo = 0, hi = BB - 1;
        if (bCmpAbs(R, b) < 0) hi = 0;
        while (lo < hi) { uint32_t m = lo + (hi - lo + 1) / 2; Big *t = bMulSmall(b, m); int c = bCmpAbs(t, R); bFree(t); if (c <= 0) lo = m; else hi = m - 1; }
        if (lo) { Big *t = bMulSmall(b, lo), *nr = bSubAbs(R, t); bFree(t); bFree(R); R = nr; }
        Q->d[i] = lo;
    }
    bTrim(Q); bTrim(R); *q = Q; *r = R;
}
static Value bigUn(Node *e, Env *env) { Value v = ev(e->a, env); Big *b = bOf(v, e->a); v_free(&v); if (b->n) b->neg = !b->neg; return bVal(b); }
static Value bigBin(Node *e, Env *env) {
    Value x = ev(e->a, env), y = ev(e->b, env); Big *a = bOf(x, e->a), *b = bOf(y, e->b); v_free(&x); v_free(&y);
    Big *r = NULL; int op = e->op, c;
    switch (op) {
    case '+': r = bAdd(a, b, 0); break;
    case '-': r = bAdd(a, b, 1); break;
    case '*': r = bMul(a, b); break;
    case '/': case '%': {
        if (!b->n) { bFree(a); bFree(b); RT(e, op == '/' ? "0으로 나눌 수 없습니다" : "0으로 나눈 나머지는 구할 수 없습니다"); }
        Big *q, *m; bDivAbs(a, b, &q, &m);
        if (op == '/') { q->neg = a->neg != b->neg; bTrim(q); bFree(m); r = q; } else { m->neg = a->neg; bTrim(m); bFree(q); r = m; }
        break;
    }
    default:
        c = bCmp(a, b); bFree(a); bFree(b);
        return v_num(op == '<' ? c < 0 : op == '>' ? c > 0 : op == 'l' ? c <= 0 : op == 'g' ? c >= 0 : op == 'e' ? c == 0 : c != 0);
    }
    bFree(a); bFree(b); return bVal(r);
}
static Value bigLit(Node *e) { int ok; Value v = v_bigs(e->str ? e->str : e->raw, &ok); return v; }

/* ---- 복소수 ---- */
static void cOf(Value v, double *z, Node *at) {
    if (v.k == V_CPX) { z[0] = v.u.cx[0]; z[1] = v.u.cx[1]; return; }
    if (v.k == V_NUM) { z[0] = v.u.n; z[1] = 0; return; }
    if (v.k == V_BIG) { z[0] = big_dbl(v.u.bg); z[1] = 0; return; }
    char *k = kind_txt(v); RT(at, "복소수 계산에는 숫자가 필요합니다 (값: %s)", k);
}
static void cDiv(const double *a, const double *b, double *r, Node *at) {   /* Smith (1962) — 넘침 · 모자람을 줄임 */
    if (b[0] == 0 && b[1] == 0) { if (JB_NANOK) { r[0] = r[1] = NAN; return; } RT(at, "0으로 나눌 수 없습니다 (복소수)"); }
    if (fabs(b[0]) >= fabs(b[1])) { double t = b[1] / b[0], d = b[0] + b[1] * t; r[0] = (a[0] + a[1] * t) / d; r[1] = (a[1] - a[0] * t) / d; }
    else { double t = b[0] / b[1], d = b[0] * t + b[1]; r[0] = (a[0] * t + a[1]) / d; r[1] = (a[1] * t - a[0]) / d; }
}
static void cPow(const double *a, const double *b, double *r, Node *at) {
    if (b[1] == 0 && b[0] == trunc(b[0]) && fabs(b[0]) <= 1024) {   /* 정수 지수: 곱하기 (정확) · 음수 = 1 / z^n */
        long n = (long)fabs(b[0]); double x[2] = {1, 0}, p[2] = {a[0], a[1]};
        while (n) { if (n & 1) { double t = x[0] * p[0] - x[1] * p[1]; x[1] = x[0] * p[1] + x[1] * p[0]; x[0] = t; } double t = p[0] * p[0] - p[1] * p[1]; p[1] = 2 * p[0] * p[1]; p[0] = t; n >>= 1; }
        if (b[0] < 0) { double one[2] = {1, 0}; cDiv(one, x, r, at); } else { r[0] = x[0]; r[1] = x[1]; }
        return;
    }
    if (a[0] == 0 && a[1] == 0) { if (b[0] > 0) { r[0] = r[1] = 0; return; } RT(at, "0 의 %s 거듭제곱은 정할 수 없습니다", b[0] == 0 ? "0" : "음수 · 복소수"); }
    double lr = log(hypot(a[0], a[1])), th = atan2(a[1], a[0]);   /* z^w = exp(w · log z) (주된 가지) */
    double er = b[0] * lr - b[1] * th, ei = b[1] * lr + b[0] * th, m = exp(er);
    r[0] = m * cos(ei); r[1] = m * sin(ei);
}
static Value cpxUn(Node *e, Env *env) { Value v = ev(e->a, env); double z[2]; cOf(v, z, e->a); v_free(&v); return v_cpx(-z[0], -z[1]); }
static Value cpxBin(Node *e, Env *env) {
    Value x = ev(e->a, env), y = ev(e->b, env); double a[2], b[2], r[2]; cOf(x, a, e->a); cOf(y, b, e->b); v_free(&x); v_free(&y);
    switch (e->op) {
    case '+': r[0] = a[0] + b[0]; r[1] = a[1] + b[1]; break;
    case '-': r[0] = a[0] - b[0]; r[1] = a[1] - b[1]; break;
    case '*': r[0] = a[0] * b[0] - a[1] * b[1]; r[1] = a[0] * b[1] + a[1] * b[0]; break;
    case '/': cDiv(a, b, r, e); break;
    case 'P': cPow(a, b, r, e); break;
    case 'e': return v_num(a[0] == b[0] && a[1] == b[1]);
    case 'n': return v_num(!(a[0] == b[0] && a[1] == b[1]));
    default: RT(e, "복소수에는 이 계산을 쓸 수 없습니다"); return v_num(0);
    }
    return v_cpx(r[0], r[1]);
}
