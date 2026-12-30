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
    if (v.k == V_QD) { z[0] = q_tod(qd_of(v)); z[1] = 0; return; }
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
/* setQuatroMode: 복소수를 256 비트로 (그림자 · double 은 반올림) */
static void cQv(Node *n, Value v, Q256 *z, Node *at) {
    if (v.k == V_CPX) { cx_q(v.u.cx, z); if (n && n->k == N_NUM && n->cpx) { int ok; char b[400]; snprintf(b, sizeof b, "%s", n->str ? n->str : n->raw); size_t L = strlen(b); if (L && b[L - 1] == 'i') b[L - 1] = 0; Q256 q = q_parse(b, &ok); if (ok) { z[0] = q_d(0); z[1] = q; } } return; }
    if (v.k == V_NUM || v.k == V_QD || v.k == V_BIG) { z[0] = nQ(n, v); z[1] = q_d(0); return; }
    char *k = kind_txt(v); RT(at, "복소수 계산에는 숫자가 필요합니다 (값: %s)", k);
}
static void cqDiv(const Q256 *a, const Q256 *b, Q256 *r, Node *at) {
    if (b[0].c == 0 && b[1].c == 0) { if (JB_NANOK) { r[0] = r[1] = q_nan(); return; } RT(at, "0으로 나눌 수 없습니다 (복소수)"); }
    Q256 d = q_add(q_mul(b[0], b[0]), q_mul(b[1], b[1]));
    r[0] = q_div(q_add(q_mul(a[0], b[0]), q_mul(a[1], b[1])), d); r[1] = q_div(q_sub(q_mul(a[1], b[0]), q_mul(a[0], b[1])), d);
}
static void cqPow(const Q256 *a, const Q256 *b, Q256 *r, Node *at) {
    double bd = q_tod(b[0]);
    if (b[1].c == 0 && q_isint(b[0]) && fabs(bd) <= 1024) {
        long n = (long)fabs(bd); Q256 x[2] = {q_d(1), q_d(0)}, p[2] = {a[0], a[1]};
        while (n) { if (n & 1) { Q256 t = q_sub(q_mul(x[0], p[0]), q_mul(x[1], p[1])); x[1] = q_add(q_mul(x[0], p[1]), q_mul(x[1], p[0])); x[0] = t; } Q256 t = q_sub(q_mul(p[0], p[0]), q_mul(p[1], p[1])); p[1] = q_mul(q_d(2), q_mul(p[0], p[1])); p[0] = t; n >>= 1; }
        if (bd < 0) { Q256 one[2] = {q_d(1), q_d(0)}; cqDiv(one, x, r, at); } else { r[0] = x[0]; r[1] = x[1]; }
        return;
    }
    if (a[0].c == 0 && a[1].c == 0) { if (bd > 0) { r[0] = r[1] = q_d(0); return; } RT(at, "0 의 %s 거듭제곱은 정할 수 없습니다", bd == 0 ? "0" : "음수 · 복소수"); }
    Q256 lr = q_ln(q_sqrt(q_add(q_mul(a[0], a[0]), q_mul(a[1], a[1])))), th = q_atan2(a[1], a[0], 0);
    Q256 er = q_sub(q_mul(b[0], lr), q_mul(b[1], th)), ei = q_add(q_mul(b[1], lr), q_mul(b[0], th)), m = q_exp(er);
    r[0] = q_mul(m, q_cos(ei, 0)); r[1] = q_mul(m, q_sin(ei, 0));
}
static int realExpr(Node *n) { return (n->ty == TY_FLOAT || n->ty == TY_INT) && (n->k == N_CALL || n->k == N_BIN || n->k == N_UN); }   /* 2 * pi() · sqrt(3) 같은 실수 식 */
static void cqOperand(Node *n, Env *env, Q256 *z) {   /* setQuatroMode: 복소수 계산의 실수 식은 식으로 펼쳐 256 비트로 (pi() 가 double 을 거치지 않음) */
    if (realExpr(n)) { z[0] = avm_evq(n, env); z[1] = q_d(0); return; }
    Value v = ev(n, env); cQv(n, v, z, n); v_free(&v);
}
static Value cpxBinQ(Node *e, Env *env) {
    Q256 a[2], b[2], r[2]; cqOperand(e->a, env, a); cqOperand(e->b, env, b);
    switch (e->op) {
    case '+': r[0] = q_add(a[0], b[0]); r[1] = q_add(a[1], b[1]); break;
    case '-': r[0] = q_sub(a[0], b[0]); r[1] = q_sub(a[1], b[1]); break;
    case '*': r[0] = q_sub(q_mul(a[0], b[0]), q_mul(a[1], b[1])); r[1] = q_add(q_mul(a[0], b[1]), q_mul(a[1], b[0])); break;
    case '/': cqDiv(a, b, r, e); break;
    case 'P': cqPow(a, b, r, e); break;
    case 'e': return v_num(q_cmp(a[0], b[0]) == 0 && q_cmp(a[1], b[1]) == 0);
    case 'n': return v_num(!(q_cmp(a[0], b[0]) == 0 && q_cmp(a[1], b[1]) == 0));
    default: RT(e, "복소수에는 이 계산을 쓸 수 없습니다"); return v_num(0);
    }
    return v_cpxq(r[0], r[1]);
}
/* 복소수를 받는 수학 함수 (0.11.1): sin · cos · tan (도 · Rad) · sinh · cosh · tanh · ln · sqrt — 주된 가지 */
static Value cpxFn(Node *e, Env *env) {
    const char *f = e->name; Node *an = e->args.v[0]; size_t L = strlen(f);
    int hyp = !strcmp(f, "sinh") || !strcmp(f, "cosh") || !strcmp(f, "tanh"), rad = L > 3 && !strcmp(f + L - 3, "Rad"), trig = f[0] == 's' && f[1] == 'i' ? 1 : f[0] == 'c' ? 2 : f[0] == 't' ? 3 : 0;
    Value v = ev(an, env);
    if (JB_QMODE) {
        Q256 z[2], r[2]; cQv(an, v, z, an); v_free(&v);
        if (trig) {
            if (hyp) { Q256 t = z[0]; z[0] = q_neg(z[1]); z[1] = t; }   /* sinh z = −i sin(iz) · cosh z = cos(iz) · tanh z = −i tan(iz) */
            else if (!rad) { Q256 k = q_div(q_pi(), q_d(180)); z[1] = q_mul(z[1], k); }
            int deg = !hyp && !rad; Q256 s = q_sin(z[0], deg), c = q_cos(z[0], deg), sh = q_sinh(z[1]), ch = q_cosh(z[1]);
            Q256 S[2] = {q_mul(s, ch), q_mul(c, sh)}, C[2] = {q_mul(c, ch), q_neg(q_mul(s, sh))};
            if (trig == 1) { r[0] = S[0]; r[1] = S[1]; } else if (trig == 2) { r[0] = C[0]; r[1] = C[1]; }
            else if (fabs(q_tod(z[1])) > 1000) { r[0] = q_d(0); r[1] = q_d(z[1].s ? -1 : 1); }
            else cqDiv(S, C, r, e);
            if (hyp && trig != 2) { Q256 t = r[0]; r[0] = r[1]; r[1] = q_neg(t); }
        } else {
            Q256 m = q_sqrt(q_add(q_mul(z[0], z[0]), q_mul(z[1], z[1])));
            if (f[0] == 'l') { if (m.c == 0) { if (JB_NANOK) return v_cpx(NAN, NAN); RT(e, "ln(0) 은(는) 계산할 수 없습니다 (복소수)"); } r[0] = q_ln(m); r[1] = q_atan2(z[1], z[0], 0); }
            else if (m.c == 0) r[0] = r[1] = q_d(0);
            else if (!z[0].s) { r[0] = q_sqrt(q_div(q_add(m, z[0]), q_d(2))); r[1] = q_div(z[1], q_mul(q_d(2), r[0])); }
            else { r[1] = q_sqrt(q_div(q_sub(m, z[0]), q_d(2))); r[0] = q_div(q_abs(z[1]), q_mul(q_d(2), r[1])); if (z[1].s && z[1].c) r[1] = q_neg(r[1]); }
        }
        if ((r[0].c > 1 || r[1].c > 1) && !JB_NANOK) RT(e, "%s: 결과가 너무 크거나 정의되지 않습니다 (복소수)", f);
        for (int i = 0; i < 2; i++) if (r[i].c == 0) r[i].s = 0;
        return v_cpxq(r[0], r[1]);
    }
    double z[2], r[2]; cOf(v, z, an); v_free(&v);
    if (trig) {
        if (hyp) { double t = z[0]; z[0] = -z[1]; z[1] = t; } else if (!rad) { z[0] *= M_PI / 180; z[1] *= M_PI / 180; }
        double s = sin(z[0]), c = cos(z[0]), sh = sinh(z[1]), ch = cosh(z[1]);
        if (trig == 1) { r[0] = s * ch; r[1] = c * sh; } else if (trig == 2) { r[0] = c * ch; r[1] = -s * sh; }
        else if (fabs(z[1]) > 20) { double t = exp(-2 * fabs(z[1])); r[0] = 4 * s * c * t; r[1] = z[1] > 0 ? 1 : -1; }
        else { double d = c * c + sh * sh; if (d == 0) { if (JB_NANOK) return v_cpx(NAN, NAN); RT(e, "%s: 이 점에서 정의되지 않습니다 (극)", f); } r[0] = s * c / d; r[1] = sh * ch / d; }
        if (hyp && trig != 2) { double t = r[0]; r[0] = r[1]; r[1] = -t; }
    } else {
        double m = hypot(z[0], z[1]);
        if (f[0] == 'l') { if (m == 0) { if (JB_NANOK) return v_cpx(NAN, NAN); RT(e, "ln(0) 은(는) 계산할 수 없습니다 (복소수)"); } r[0] = log(m); r[1] = atan2(z[1], z[0]); }
        else if (m == 0) r[0] = r[1] = 0;
        else if (z[0] >= 0) { r[0] = sqrt((m + z[0]) / 2); r[1] = z[1] / (2 * r[0]); }
        else { r[1] = sqrt((m - z[0]) / 2); r[0] = fabs(z[1]) / (2 * r[1]); if (signbit(z[1])) r[1] = -r[1]; }
    }
    if ((!isfinite(r[0]) || !isfinite(r[1])) && !JB_NANOK) RT(e, "%s: 결과가 너무 크거나 정의되지 않습니다 (복소수)", f);
    return v_cpx(r[0] == 0 ? 0 : r[0], r[1] == 0 ? 0 : r[1]);
}
static Value cpxUn(Node *e, Env *env) { if (JB_QMODE) { Value v = ev(e->a, env); Q256 z[2]; cQv(e->a, v, z, e->a); v_free(&v); return v_cpxq(q_neg(z[0]), q_neg(z[1])); }
    Value v = ev(e->a, env); double z[2]; cOf(v, z, e->a); v_free(&v); return v_cpx(-z[0], -z[1]); }
static Value cpxBin(Node *e, Env *env) {
    if (JB_QMODE) return cpxBinQ(e, env);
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

/* ---- quatro (256 비트 부동소수점 · quatro.c) ---- */
static Value qdLit(Node *e) {   /* 글자에서 바로 (0.1 이 double 을 거치지 않음) */
    if (!e->qc) { int ok; Q256 q = q_parse(e->str ? e->str : e->raw, &ok); if (!ok) q = q_d(e->num); Q256 *p = jb_alloc(sizeof(Q256)); *p = q; e->qc = p; }
    return v_qd(*(Q256 *)e->qc);
}
static Q256 qdEv(Node *e, Env *env) {
    Value v = ev(e, env);
    if (v.k != V_NUM && v.k != V_QD && v.k != V_BIG) { char *k = kind_txt(v); RT(e, "quatro 계산에는 숫자가 필요합니다 (값: %s)", k); }
    Q256 q = qd_of(v); v_free(&v); return q;
}
static Value qdUn(Node *e, Env *env) { return v_qd(q_neg(qdEv(e->a, env))); }
static Value qdBin(Node *e, Env *env) {
    Q256 a = qdEv(e->a, env), b = qdEv(e->b, env), r; int op = e->op;
    switch (op) {
    case '+': r = q_add(a, b); break;
    case '-': r = q_sub(a, b); break;
    case '*': r = q_mul(a, b); break;
    case '/': if (b.c == 0 && a.c != 3) { if (JB_NANOK) return v_qd(q_nan()); RT(e, "0으로 나눌 수 없습니다"); } r = q_div(a, b); break;
    case '%': if (b.c == 0) { if (JB_NANOK) return v_qd(q_nan()); RT(e, "0으로 나눌 수 없습니다"); } r = q_fmod(a, b); break;
    case 'P':
        r = q_pow(a, b);
        if (r.c == 3 && a.c != 3 && b.c != 3 && !JB_NANOK) { char *x = q_fmt(a, 20), *y = q_fmt(b, 20); RT(e, "%s ** %s 은(는) 실수로 계산할 수 없습니다 (음수의 소수 거듭제곱)", x, y); }
        break;
    default: {
        int c = q_cmp(a, b);
        if (c == 2) return v_num(op == 'n');
        return v_num(op == 'e' ? c == 0 : op == 'n' ? c != 0 : op == '<' ? c < 0 : op == '>' ? c > 0 : op == 'l' ? c <= 0 : c >= 0);
    }
    }
    return v_qd(r);
}
static Value qdMath(Node *e, Env *env) {
    Q256 x[2]; int n = e->args.n; for (int i = 0; i < n && i < 2; i++) x[i] = qdEv(e->args.v[i], env);
    const char *f = e->name; Q256 r = q_nan();
    int rad = strlen(f) > 3 && !strcmp(f + strlen(f) - 3, "Rad"), deg = !rad;
    if (!strcmp(f, "sinh")) r = q_sinh(x[0]); else if (!strcmp(f, "cosh")) r = q_cosh(x[0]); else if (!strcmp(f, "tanh")) r = q_tanh(x[0]);
    else if (!strcmp(f, "asinh")) r = q_asinh(x[0]); else if (!strcmp(f, "acosh")) r = q_acosh(x[0]); else if (!strcmp(f, "atanh")) r = q_atanh(x[0]);
    else if (!strcmp(f, "gamma")) r = q_gamma(x[0]); else if (!strcmp(f, "lnGamma")) r = q_lgamma(x[0]); else if (!strcmp(f, "digamma")) r = q_polygamma(0, x[0]);
    else if (!strcmp(f, "polygamma")) { double m = q_tod(x[0]); r = m == floor(m) && m >= 0 && m <= 20 ? q_polygamma((int)m, x[1]) : q_nan(); }
    else if (!strcmp(f, "erf")) r = q_erf(x[0]); else if (!strcmp(f, "erfc")) r = q_erfc(x[0]);
    else if (!strncmp(f, "sin", 3)) r = q_sin(x[0], deg);
    else if (!strncmp(f, "cos", 3)) r = q_cos(x[0], deg);
    else if (!strncmp(f, "tan", 3)) r = q_tan(x[0], deg);
    else if (!strncmp(f, "asin", 4)) r = q_asin(x[0], deg);
    else if (!strncmp(f, "acos", 4)) r = q_acos(x[0], deg);
    else if (!strncmp(f, "atan2", 5)) r = q_atan2(x[0], x[1], deg);
    else if (!strncmp(f, "atan", 4)) r = q_atan(x[0], deg);
    else if (!strcmp(f, "sqrt")) r = q_sqrt(x[0]);
    else if (!strcmp(f, "pow")) r = q_pow(x[0], x[1]);
    else if (!strcmp(f, "ln")) r = q_ln(x[0]);
    else if (!strcmp(f, "log10")) r = q_log10(x[0]);
    else if (!strcmp(f, "abs")) r = q_abs(x[0]);
    else if (!strcmp(f, "min")) r = q_cmp(x[1], x[0]) < 0 ? x[1] : x[0];
    else if (!strcmp(f, "max")) r = q_cmp(x[1], x[0]) > 0 ? x[1] : x[0];
    else if (!strcmp(f, "rt")) r = q_rt(x[0], x[1]);
    else if (!strcmp(f, "pi")) r = q_pi();
    else if (!strcmp(f, "floor")) r = q_floor(x[0]);
    else if (!strcmp(f, "ceil")) r = q_ceil(x[0]);
    else if (!strcmp(f, "round")) r = q_round(x[0]);
    if ((r.c == 3 || (r.c == 2 && strcmp(f, "abs") && strcmp(f, "min") && strcmp(f, "max"))) && !JB_NANOK) {
        int bad = 0; for (int i = 0; i < n; i++) if (x[i].c >= 2) bad = 1;
        if (!bad) { char b[200] = ""; for (int i = 0; i < n && i < 2; i++) { char *s = q_fmt(x[i], 20); if (i) strcat(b, ", "); strncat(b, s, 60); free(s); } RT(e, "%s(%s) 은(는) 계산할 수 없습니다 (범위를 벗어난 값)", f, b); }
    }
    if (e->ty == TY_INT) return v_num(i32(q_tod(r)));
    return v_qd(r);
}
