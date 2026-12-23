/* 값 · 출력 형식 · JSON — 편집기의 fmtFloat · fmtAny · fmtVal · jbJson · jsonToJb 와 같음 */
#include "jb.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

Value v_num(double n) { Value v; v.k = V_NUM; v.u.n = n; return v; }
Value v_str(const char *s) { Value v; v.k = V_STR; v.u.s = jb_strdup(s ? s : ""); return v; }
Value v_strown(char *s) { Value v; v.k = V_STR; v.u.s = s; return v; }
Value v_list(int comp) { Value v; v.k = V_LIST; v.u.l = jb_calloc(sizeof(List)); v.u.l->comp = comp; return v; }
Value v_mat(int r, int c) { Value v; v.k = V_MAT; v.u.m = jb_alloc(sizeof(Mat)); v.u.m->r = r; v.u.m->c = c; v.u.m->d = jb_calloc(sizeof(double) * (r > 0 && c > 0 ? r * c : 1)); v.u.m->q = NULL; return v; }
Value v_qd(Q256 q) { Value v; v.k = V_QD; v.u.qd = jb_alloc(sizeof(Q256)); *(Q256 *)v.u.qd = q; return v; }
Q256 qd_of(Value v) {
    if (v.k == V_QD) return *(Q256 *)v.u.qd;
    if (v.k == V_NUM) return q_d(v.u.n);
    if (v.k == V_BIG) { char *s = big_str(v.u.bg); int ok; Q256 q = q_parse(s, &ok); free(s); return q; }
    if (v.k == V_CPX) return q_d(v.u.cx[0]);
    return q_nan();
}
typedef struct { double v[2]; Q256 q[2]; int hq; } CxB;   /* comp 의 칸: v = double 두 개 (u.cx 가 가리킴) · q = setQuatroMode 그림자 */
Value v_cpx(double re, double im) { Value v; v.k = V_CPX; CxB *b = jb_alloc(sizeof(CxB)); b->v[0] = re; b->v[1] = im; b->hq = 0; v.u.cx = b->v; return v; }
Value v_cpxq(Q256 re, Q256 im) { Value v = v_cpx(q_tod(re), q_tod(im)); CxB *b = (CxB *)v.u.cx; b->q[0] = re; b->q[1] = im; b->hq = 1; return v; }
static int qOk(Q256 q, double d) { double t = q_tod(q); return t == d || (t != t && d != d); }
void cx_q(const double *cx, Q256 *z) {
    const CxB *b = (const CxB *)cx;
    for (int i = 0; i < 2; i++) z[i] = b->hq && qOk(b->q[i], b->v[i]) ? b->q[i] : q_d(b->v[i]);
}
void cx_setq(double *cx, int part, Q256 v) {
    CxB *b = (CxB *)cx; Q256 z[2]; cx_q(cx, z); z[part] = v;
    b->q[0] = z[0]; b->q[1] = z[1]; b->v[0] = q_tod(z[0]); b->v[1] = q_tod(z[1]); b->hq = 1;
}
Q256 m_q(const Mat *m, int i) { return m->q && qOk(m->q[i], m->d[i]) ? m->q[i] : q_d(m->d[i]); }
int m_hasq(const Mat *m, int i) { return m->q && qOk(m->q[i], m->d[i]); }
void m_setq(Mat *m, int i, Q256 v) {
    int n = m->r * m->c;
    if (!m->q) { m->q = jb_alloc(sizeof(Q256) * (size_t)(n > 0 ? n : 1)); for (int k = 0; k < n; k++) m->q[k] = q_d(m->d[k]); }
    m->q[i] = v; m->d[i] = q_tod(v);
}
/* ---- 무한 자릿수 정수 (10⁹ 진법) — 계산은 run/u02n_num.c ---- */
static Big *big_new(int n) { Big *b = jb_calloc(sizeof(Big)); b->d = jb_calloc(sizeof(uint32_t) * (size_t)(n > 0 ? n : 1)); return b; }
Value v_bigd(double x) {
    Value v; v.k = V_BIG; x = isfinite(x) ? trunc(x) : 0;
    Big *b = big_new(4); b->neg = x < 0; x = fabs(x);
    while (x >= 1) { double q = floor(x / 1e9); b->d[b->n++] = (uint32_t)(x - q * 1e9); x = q; if (b->n == 4 && x >= 1) b->d = jb_realloc(b->d, sizeof(uint32_t) * 40); }
    if (!b->n) b->neg = 0;
    v.u.bg = b; return v;
}
Value v_bigs(const char *s, int *ok) {
    while (*s == ' ' || *s == '\t') s++;
    int neg = 0; if (*s == '-' || *s == '+') neg = *s++ == '-';
    const char *e = s; while (*e >= '0' && *e <= '9') e++;
    const char *t = e; while (*t == ' ' || *t == '\t') t++;
    *ok = e > s && !*t;
    while (*s == '0' && s + 1 < e) s++;
    int L = (int)(e - s); Big *b = big_new(L / 9 + 1);
    for (int end = L; end > 0; end -= 9) { int st = end - 9 < 0 ? 0 : end - 9; uint32_t x = 0; for (int i = st; i < end; i++) x = x * 10 + (uint32_t)(s[i] - '0'); b->d[b->n++] = x; }
    while (b->n && !b->d[b->n - 1]) b->n--;
    b->neg = neg && b->n;
    Value v; v.k = V_BIG; v.u.bg = b; return v;
}
char *big_str(const Big *b) {
    if (!b->n) return jb_strdup("0");
    char *o = jb_alloc((size_t)b->n * 9 + 3), *p = o;
    if (b->neg) *p++ = '-';
    p += sprintf(p, "%u", b->d[b->n - 1]);
    for (int i = b->n - 2; i >= 0; i--) p += sprintf(p, "%09u", b->d[i]);
    return o;
}
double big_dbl(const Big *b) { double x = 0; for (int i = b->n - 1; i >= 0; i--) x = x * 1e9 + b->d[i]; return b->neg ? -x : x; }
double big_i32(const Big *b) { uint32_t x = 0; for (int i = b->n - 1; i >= 0; i--) x = x * 1000000000u + b->d[i]; if (b->neg) x = 0u - x; return (double)(int32_t)x; }   /* 2^32 로 감은 보통 int */
static Value big_copy(const Big *a) { Big *b = big_new(a->n); b->neg = a->neg; b->n = a->n; memcpy(b->d, a->d, sizeof(uint32_t) * (size_t)a->n); Value v; v.k = V_BIG; v.u.bg = b; return v; }
static char *num_str(double v);
static char *fmt_cpx(const double *z) {   /* 3+4i · 3-4i · 2.5+0i */
    char *a = z[0] == trunc(z[0]) && fabs(z[0]) < 1e15 ? num_str(z[0]) : fmt_float(z[0]);
    double im = z[1]; int neg = im < 0 || (im == 0 && signbit(im)); double m = fabs(im);
    char *b = m == trunc(m) && m < 1e15 ? num_str(m) : fmt_float(m);
    char *r = jb_fmt("%s%s%si", a, neg ? "-" : "+", b); free(a); free(b); return r;
}
void list_push(List *l, Value v) {
    if (l->n == l->cap) { l->cap = l->cap ? l->cap * 2 : 4; l->items = jb_realloc(l->items, sizeof(Value) * l->cap); }
    l->items[l->n++] = v;
}
static int COW_OFF = -1;
static int cowOff(void) { if (COW_OFF < 0) COW_OFF = getenv("JDH_NOCOW") != NULL; return COW_OFF; }
List *l_mut(Value *v) {   /* 복사 지연: 나눠 쓰는 리스트를 바꾸기 전에 이 값만 한 겹 복사 (안쪽 리스트는 다시 나눠 씀) */
    if (v->k != V_LIST) return NULL;
    List *o = v->u.l; if (o->rc <= 0) return o;
    Value l = v_list(o->comp); l.u.l->rec = o->rec;
    l.u.l->cap = o->n ? o->n : 1; l.u.l->items = jb_alloc(sizeof(Value) * l.u.l->cap);
    for (int i = 0; i < o->n; i++) l.u.l->items[i] = v_copy(o->items[i]);
    l.u.l->n = o->n; o->rc--; v->u.l = l.u.l; return l.u.l;
}
Value v_copy(Value v) {
    switch (v.k) {
    case V_DATA: v.u.dt->rc++; return v;   /* 바이트는 바뀌지 않으므로 나눠 씀 (setPart 는 rc 를 보고 새로 만듦) */
    case V_FN: fn_retain((int)v.u.n); return v;   /* 클로저 = 나눠 씀 (rc) */
    case V_STR: return v_str(v.u.s);
    case V_CPX: { Value c = v_cpx(v.u.cx[0], v.u.cx[1]); *(CxB *)c.u.cx = *(const CxB *)v.u.cx; return c; }
    case V_QD: return v_qd(*(Q256 *)v.u.qd);
    case V_BIG: return big_copy(v.u.bg);
    case V_MAT: { Value m = v_mat(v.u.m->r, v.u.m->c); memcpy(m.u.m->d, v.u.m->d, sizeof(double) * v.u.m->r * v.u.m->c);
        if (v.u.m->q && v.u.m->r > 0 && v.u.m->c > 0) { size_t n = (size_t)v.u.m->r * v.u.m->c; m.u.m->q = jb_alloc(sizeof(Q256) * n); memcpy(m.u.m->q, v.u.m->q, sizeof(Q256) * n); } return m; }
    case V_LIST: {
        if (!cowOff()) { v.u.l->rc++; return v; }   /* 나눠 씀 — 바꿀 때 l_mut 이 복사 */
        Value l = v_list(v.u.l->comp); l.u.l->rec = v.u.l->rec;
        l.u.l->cap = v.u.l->n ? v.u.l->n : 1; l.u.l->items = jb_alloc(sizeof(Value) * l.u.l->cap);
        for (int i = 0; i < v.u.l->n; i++) l.u.l->items[i] = v_copy(v.u.l->items[i]);
        l.u.l->n = v.u.l->n; return l;
    }
    }
    return v;
}
Value v_own(Value v) { return v; }   /* ev 가 만든 값을 그대로 가짐 (전에는 복사만 하고 원래 값을 놓지 않아 리스트 [ … ] · add 마다 새었음) */
#ifdef JB_WASM   /* run.c 의 s = s + "글자": 마지막으로 이어 붙인 문자열의 길이 (wasm 의 strlen 은 느림) — 그 문자열을 해제하면 지움 */
const char *JB_SLEN_P; size_t JB_SLEN_N;
#endif
void v_free(Value *v) {
    switch (v->k) {
#ifdef JB_WASM
    case V_STR: if (v->u.s == JB_SLEN_P) JB_SLEN_P = NULL; free(v->u.s); break;
#else
    case V_STR: free(v->u.s); break;
#endif
    case V_DATA: if (--v->u.dt->rc <= 0 && !v->u.dt->shared) { free(v->u.dt->b); free(v->u.dt); } break;   /* 공유 버퍼는 C · 파이썬이 포인터를 들고 있을 수 있어 안 지움 */
    case V_FN: fn_release((int)v->u.n); break;   /* 클로저: 마지막이면 붙잡은 값을 놓음 */
    case V_MAT: free(v->u.m->d); free(v->u.m->q); free(v->u.m); break;
    case V_CPX: free(v->u.cx); break;
    case V_QD: free(v->u.qd); break;
    case V_BIG: free(v->u.bg->d); free(v->u.bg); break;
    case V_LIST: if (v->u.l->rc > 0) { v->u.l->rc--; break; } for (int i = 0; i < v->u.l->n; i++) v_free(&v->u.l->items[i]); free(v->u.l->items); free(v->u.l); break;
    }
    v->k = V_NUM; v->u.n = 0;
}
int v_eq(Value a, Value b) {
    if ((a.k == V_QD || b.k == V_QD) && a.k != V_CPX && b.k != V_CPX) {   /* quatro = 숫자 (값이 같으면) */
        if ((a.k != V_QD && a.k != V_NUM && a.k != V_BIG) || (b.k != V_QD && b.k != V_NUM && b.k != V_BIG)) return 0;
        return q_cmp(qd_of(a), qd_of(b)) == 0;
    }
    if (a.k == V_CPX || b.k == V_CPX) {   /* 복소수 = 숫자 (허수부 0) 도 */
        double ar = a.k == V_CPX ? a.u.cx[0] : a.k == V_NUM ? a.u.n : a.k == V_BIG ? big_dbl(a.u.bg) : NAN, ai = a.k == V_CPX ? a.u.cx[1] : 0;
        double br = b.k == V_CPX ? b.u.cx[0] : b.k == V_NUM ? b.u.n : b.k == V_BIG ? big_dbl(b.u.bg) : NAN, bi = b.k == V_CPX ? b.u.cx[1] : 0;
        return ar == br && ai == bi;
    }
    if (a.k == V_BIG || b.k == V_BIG) {
        if (a.k == V_BIG && b.k == V_BIG) return a.u.bg->neg == b.u.bg->neg && a.u.bg->n == b.u.bg->n && !memcmp(a.u.bg->d, b.u.bg->d, sizeof(uint32_t) * (size_t)a.u.bg->n);
        Value o = a.k == V_BIG ? b : a; Big *g = a.k == V_BIG ? a.u.bg : b.u.bg;
        if (o.k != V_NUM || o.u.n != trunc(o.u.n)) return 0;
        Value t = v_bigd(o.u.n); int r = v_eq(t, a.k == V_BIG ? a : b); v_free(&t); (void)g; return r;
    }
    if (a.k != b.k) return 0;
    switch (a.k) {
    case V_NUM: return a.u.n == b.u.n;
    case V_STR: return !strcmp(a.u.s, b.u.s);
    case V_DATA: return a.u.dt->n == b.u.dt->n && !memcmp(a.u.dt->b, b.u.dt->b, a.u.dt->n);
    case V_MAT:
        if (a.u.m->r != b.u.m->r || a.u.m->c != b.u.m->c) return 0;
        for (int i = 0; i < a.u.m->r * a.u.m->c; i++) if (a.u.m->d[i] != b.u.m->d[i]) return 0;
        return 1;
    case V_FN: return a.u.n == b.u.n;   /* 같은 함수 · 같은 자리 */
    case V_LIST:
        if (!a.u.l->comp != !b.u.l->comp || a.u.l->rec != b.u.l->rec || a.u.l->n != b.u.l->n) return 0;
        for (int i = 0; i < a.u.l->n; i++) if (!v_eq(a.u.l->items[i], b.u.l->items[i])) return 0;
        return 1;
    }
    return 0;
}


/* ---------- data 형식 (편집기의 toData · fromData · dataHex 와 같은 규칙) ----------
 *   넣을 때: 숫자 → 8바이트 실수 (big-endian) · 문자열 → UTF-8 · 행렬 · 리스트 · compound → JSON 글자
 *   꺼낼 때: 받는 형식으로 억지로 읽고 안 맞으면 0 (대입을 건너뜀) */
Value v_data(const unsigned char *b, size_t n) {
    Value v; v.k = V_DATA; v.u.dt = jb_calloc(sizeof(Data)); v.u.dt->rc = 1;
    v.u.dt->b = jb_alloc(n ? n : 1); if (n) memcpy(v.u.dt->b, b, n); v.u.dt->n = n; return v;
}
Value v_data_own(unsigned char *b, size_t n) {   /* b 를 그대로 가짐 (복사 없음) */
    Value v; v.k = V_DATA; v.u.dt = jb_calloc(sizeof(Data)); v.u.dt->rc = 1; v.u.dt->b = b ? b : jb_alloc(1); v.u.dt->n = n; return v;
}
unsigned char *data_bytes(Value v, size_t *n, int *own) {
    *own = 0; *n = v.u.dt->n; return v.u.dt->b;
}
Value to_data(Value v) {
    if (v.k == V_DATA) { v.u.dt->rc++; return v; }   /* 바이트는 나눠 씀 */
    if (v.k == V_NUM) { unsigned char b[8]; uint64_t u; double x = v.u.n; memcpy(&u, &x, 8); for (int i = 0; i < 8; i++) b[i] = (unsigned char)(u >> (56 - 8 * i)); return v_data(b, 8); }
    if (v.k == V_STR) return v_data((const unsigned char *)v.u.s, strlen(v.u.s));
    if (v.k == V_QD) { unsigned char b[32]; q_to256(*(Q256 *)v.u.qd, b); return v_data(b, 32); }   /* quatro = binary256 32 바이트 (큰 쪽 먼저) */
    char *j = json_of(v); Value r = v_data((const unsigned char *)j, strlen(j)); free(j); return r;
}
static int utf8_ok(const unsigned char *s, size_t n) {
    for (size_t i = 0; i < n;) {
        unsigned c = s[i]; int k = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        if (k < 0 || (k && i + k >= n)) return 0;
        for (int q = 1; q <= k; q++) if ((s[i + q] & 0xC0) != 0x80) return 0;
        if (k == 1 && c < 0xC2) return 0;
        i += k + 1;
    }
    return 1;
}
int from_data(Value d, int ty, const int *dims, Value *out) {
    size_t n; int own; unsigned char *b = data_bytes(d, &n, &own); int ok = 0;
    if (ty == TY_DATA) { *out = own ? v_data_own(b, n) : to_data(d); own = 0; ok = 1; goto done; }
    if (ty == TY_QUATRO) {   /* 32 바이트 = binary256 · 8 바이트 = float (double) */
        if (n == 32) { *out = v_qd(q_from256(b)); ok = 1; }
        else if (n == 8) { uint64_t u = 0; for (int i = 0; i < 8; i++) u = u << 8 | b[i]; double x; memcpy(&x, &u, 8); *out = v_qd(q_d(x)); ok = 1; }
        goto done;
    }
    if (ty == TY_INT || ty == TY_FLOAT || ty == TY_BIT) {
        if (n == 8) { uint64_t u = 0; for (int i = 0; i < 8; i++) u = u << 8 | b[i]; double x; memcpy(&x, &u, 8); *out = v_num(x); ok = 1; }
        goto done;
    }
    if (!utf8_ok(b, n) || memchr(b, 0, n)) goto done;
    char *s = jb_strndup((const char *)b, n);
    if (ty == TY_STRING) { *out = v_strown(s); ok = 1; goto done; }
    const char *p = s; while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    Value j;
    if (isRec(ty) && *p == '{') {   /* 타입 = JSON 객체 */
        char *o = jb_obj_pairs(s); free(s);
        if (!o || json_parse(o, &j) != 1) { free(o); goto done; }
        free(o); ok = rec_from(j, ty, out); v_free(&j); goto done;
    }
    if (*p != '[' || json_parse(s, &j) != 1) { free(s); goto done; }
    free(s);
    if (ty == TY_COMPOUND) { *out = j; ok = 1; goto done; }
    if (ty == TY_LIST) {
        for (int i = 0; i < j.u.l->n; i++) if (j.u.l->items[i].k != V_NUM && j.u.l->items[i].k != V_STR) { v_free(&j); goto done; }
        j.u.l->comp = 0; *out = j; ok = 1; goto done;
    }
    if (ty == TY_MATRIX && dims) {   /* 한 줄 [x, y] · 여러 줄 [[…], […]] */
        int r = dims[0], c = dims[1], one = r == 1; List *L = j.u.l;
        if (one) for (int i = 0; i < L->n; i++) if (L->items[i].k != V_NUM) { one = 0; break; }
        if (one ? L->n != c : L->n != r) { v_free(&j); goto done; }
        Value m = v_mat(r, c);
        for (int i = 0; i < r; i++) {
            if (one) { for (int q = 0; q < c; q++) m.u.m->d[q] = L->items[q].u.n; break; }
            Value row = L->items[i];
            if (row.k != V_LIST || row.u.l->n != c) { v_free(&m); v_free(&j); goto done; }
            for (int q = 0; q < c; q++) { if (row.u.l->items[q].k != V_NUM) { v_free(&m); v_free(&j); goto done; } m.u.m->d[i * c + q] = row.u.l->items[q].u.n; }
        }
        v_free(&j); *out = m; ok = 1; goto done;
    }
    v_free(&j);
done:
    if (own) free(b);
    return ok;
}
static char *data_hex_n(Value v, int all) {   /* 16진수 — all 이 아니면 64바이트가 넘을 때 앞 32바이트 + "… (N B)" */
    static const char H[] = "0123456789abcdef";
    size_t n; int own; unsigned char *b = data_bytes(v, &n, &own);
    size_t k = all || n <= 64 ? n : 32; char *o = jb_alloc(k * 2 + 40), *w = o;
    for (size_t i = 0; i < k; i++) { *w++ = H[b[i] >> 4]; *w++ = H[b[i] & 15]; }
    if (k < n) sprintf(w, "… (%zu B)", n); else *w = 0;
    if (own) free(b);
    return o;
}
static char *data_hex(Value v) { return data_hex_n(v, 0); }
char *data_hex_all(Value v) { return data_hex_n(v, 1); }

/* ---------- 출력 ---------- */
static void strip0(char *s) {
    if (!strchr(s, '.')) return;
    size_t L = strlen(s); while (L && s[L-1] == '0') s[--L] = 0;
    if (L && s[L-1] == '.') s[--L] = 0;
}
#define FDIG 12   /* 출력의 유효 숫자 (0.11.1 · 전에는 6): 적은 값은 그대로 보이고 0.1 + 0.2 의 계산 찌꺼기는 보이지 않을 만큼 · 저장 (JSON · JWST) 은 num_str 이라 끝자리까지 정확 */
char *fmt_float(double x) {
    if (isnan(x)) return jb_strdup("nan");
    if (isinf(x)) return jb_strdup(x < 0 ? "-inf" : "inf");
    if (x == 0) return jb_strdup(signbit(x) ? "-0" : "0");
    char e[64]; snprintf(e, sizeof e, "%.*e", FDIG - 1, x);
    char *ep = strchr(e, 'e'); int X = atoi(ep + 1); *ep = 0;
    char buf[400];
    if (X < -4 || X >= 15) { strip0(e); int a = abs(X); snprintf(buf, sizeof buf, "%se%c%s%d", e, X < 0 ? '-' : '+', a < 10 ? "0" : "", a); return jb_strdup(buf); }
    int dig = FDIG - 1 - X; if (dig < 0) dig = 0;
    snprintf(buf, sizeof buf, "%.*f", dig, x); strip0(buf);
    return jb_strdup(buf);
}
static char *num_str(double v) {   /* JS String(number) */
    if (isnan(v)) return jb_strdup("NaN");
    if (isinf(v)) return jb_strdup(v < 0 ? "-Infinity" : "Infinity");
    if (v == trunc(v) && fabs(v) < 9e15) {   /* 정수는 printf 없이 (글자는 %.0f 와 같음) */
        char b[24], *q = b + 23; *q = 0; unsigned long long u = (unsigned long long)fabs(v);
        do { *--q = (char)('0' + u % 10); u /= 10; } while (u);
        if (v < 0) *--q = '-';
        return jb_strdup(q);
    }
    if (v == trunc(v) && fabs(v) < 1e21) { char b[64]; snprintf(b, sizeof b, "%.0f", v); if (!strcmp(b, "-0")) strcpy(b, "0"); return jb_strdup(b); }
    char b[64];
    for (int p = 1; p <= 17; p++) { snprintf(b, sizeof b, "%.*g", p, v); if (strtod(b, NULL) == v) break; }
    if (strchr(b, 'e') && fabs(v) >= 1e-7 && fabs(v) < 1e21) {
        for (int p = 1; p <= 25; p++) { snprintf(b, sizeof b, "%.*f", p, v); if (strtod(b, NULL) == v) break; }
    }
    return jb_strdup(b);
}
typedef struct { char *s; size_t n, cap; } SB;
static void sb_put(SB *b, const char *s) { size_t L = strlen(s); if (b->n + L + 1 > b->cap) { b->cap = (b->n + L + 1) * 2; b->s = jb_realloc(b->s, b->cap); } memcpy(b->s + b->n, s, L + 1); b->n += L; }
static void sb_own(SB *b, char *s) { sb_put(b, s); free(s); }
static char *fmt_mat(Mat *m) {
    SB b = {0}; sb_put(&b, "[");
    if (m->r > 0 && m->c > 0) for (int i = 0; i < m->r; i++) { if (i) sb_put(&b, " | "); for (int j = 0; j < m->c; j++) { if (j) sb_put(&b, ", "); sb_own(&b, fmt_float(m->d[i * m->c + j])); } }
    sb_put(&b, "]"); return b.s;
}
static char *fmt_item(Value v) {
    if (v.k == V_STR) { SB b = {0}; sb_put(&b, "\""); sb_put(&b, v.u.s); sb_put(&b, "\""); return b.s; }
    return fmt_any(v);
}
static char *fmt_fn(Value v) {   /* <func dbl(int) int> */
    int i = (int)v.u.n; if (i < 0 || i >= JB_NFNS) return jb_strdup("<func (빈 함수)>");
    FnSig *S = &JB_SIGS[JB_FNS[i].sig - TY_FN]; const char *t = S->txt + 4;   /* "func(…) 형식" 의 "(…) 형식" */
    if (JB_FNS[i].obj) return jb_fmt("<func %s.%s%s>", JB_FNS[i].obj, JB_FNS[i].def->name, t);   /* 오브젝트의 메서드 */
    if (!JB_FNS[i].def->name || !*JB_FNS[i].def->name) return jb_fmt("<func%s>", t);   /* 익명 함수 → <func(int) int> */
    return jb_fmt("<func %s%s>", JB_FNS[i].def->name, t);
}
char *fmt_any(Value v) {
    switch (v.k) {
    case V_FN: return fmt_fn(v);
    case V_STR: return jb_strdup(v.u.s);
    case V_DATA: return data_hex(v);
    case V_MAT: return fmt_mat(v.u.m);
    case V_CPX: return fmt_cpx(v.u.cx);
    case V_QD: return q_fmt(*(Q256 *)v.u.qd, 71);
    case V_BIG: return big_str(v.u.bg);
    case V_LIST: {
        SB b = {0};
        if (v.u.l->rec) {   /* 타입: Monster{name: "slime", hp: 30} */
            RecType *R = &JB_RECS[v.u.l->rec - TY_REC]; sb_put(&b, R->name); sb_put(&b, "{");
            for (int i = 0; i < v.u.l->n && i < R->nf; i++) { if (i) sb_put(&b, ", "); sb_put(&b, R->f[i].name); sb_put(&b, ": "); sb_own(&b, fmt_item(v.u.l->items[i])); }
            sb_put(&b, "}"); return b.s;
        }
        sb_put(&b, "["); for (int i = 0; i < v.u.l->n; i++) { if (i) sb_put(&b, ", "); sb_own(&b, fmt_item(v.u.l->items[i])); } sb_put(&b, "]"); return b.s;
    }
    }
    if (v.u.n == trunc(v.u.n) && fabs(v.u.n) < 1e15) return num_str(v.u.n);
    return fmt_float(v.u.n);
}
char *fmt_val(Value v, int ty) {
    if (v.k == V_STR) return jb_strdup(v.u.s);
    if (ty == TY_FLOAT && v.k == V_NUM) return fmt_float(v.u.n);
    if (ty == TY_ANY || isL(ty) || v.k != V_NUM) return fmt_any(v);
    return num_str(v.u.n);
}
char *kind_txt(Value v) {
    if (v.k == V_STR) return jb_fmt("\"%s\"", v.u.s);
    if (v.k == V_NUM) return fmt_any(v);
    if (v.k == V_MAT) return jb_fmt("matrix[%d, %d]", v.u.m->r, v.u.m->c);
    if (v.k == V_CPX || v.k == V_BIG || v.k == V_QD) return fmt_any(v);
    if (v.k == V_DATA) return jb_strdup("data");
    if (v.k == V_FN) return fmt_fn(v);
    if (v.u.l->rec) return jb_strdup(JB_RECS[v.u.l->rec - TY_REC].name);
    return jb_strdup(v.u.l->comp ? "compound" : "리스트");
}
const char *ty_name(int ty) {
    static const char *N[] = {"?","int","float","string","bit","matrix","list","compound","any","matrix[1, 2]","색","json","data","matrix[1, 3]","dynFunc","comp","quatro"};
    if (isFn(ty)) return ty - TY_FN < JB_NSIG ? JB_SIGS[ty - TY_FN].txt : "?";
    if (isRec(ty)) return ty - TY_REC < JB_NREC ? JB_RECS[ty - TY_REC].name : "?";
    return ty >= 0 && ty <= TY_QUATRO ? N[ty] : "?";
}

/* ---------- JSON ---------- */
static void json_str(SB *b, const char *s) {
    sb_put(b, "\"");
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        char t[8];
        switch (*p) {
        case '"': sb_put(b, "\\\""); break;
        case '\\': sb_put(b, "\\\\"); break;
        case '\n': sb_put(b, "\\n"); break;
        case '\r': sb_put(b, "\\r"); break;
        case '\t': sb_put(b, "\\t"); break;
        case '\b': sb_put(b, "\\b"); break;
        case '\f': sb_put(b, "\\f"); break;
        default:
            if (*p < 0x20) { snprintf(t, sizeof t, "\\u%04x", *p); sb_put(b, t); }
            else { t[0] = (char)*p; t[1] = 0; sb_put(b, t); }
        }
    }
    sb_put(b, "\"");
}
static void json_num(SB *b, double v) { if (!isfinite(v)) { sb_put(b, "null"); return; } sb_own(b, num_str(v)); }
static void json_rec(SB *b, Value v) {
    switch (v.k) {
    case V_NUM: json_num(b, v.u.n); return;
    case V_BIG: sb_own(b, big_str(v.u.bg)); return;   /* JSON 숫자는 자릿수 제한이 없음 */
    case V_QD: { Q256 q = *(Q256 *)v.u.qd; if (q.c >= 2) { sb_put(b, "null"); return; } sb_own(b, q_fmt(q, 71)); return; }
    case V_CPX: sb_put(b, "["); json_num(b, v.u.cx[0]); sb_put(b, ", "); json_num(b, v.u.cx[1]); sb_put(b, "]"); return;   /* [실수부, 허수부] */
    case V_STR: json_str(b, v.u.s); return;
    case V_DATA: { char *h = data_hex_all(v); json_str(b, h); free(h); return; }
    case V_FN: jb_fail("", 0, "함수 값은 JSON · data · 저장 · 전송으로 바꿀 수 없습니다"); return;
    case V_MAT: {
        Mat *m = v.u.m;
        if (m->r == 1) { sb_put(b, "["); for (int j = 0; j < m->c; j++) { if (j) sb_put(b, ","); json_num(b, m->d[j]); } sb_put(b, "]"); return; }
        sb_put(b, "[");
        for (int i = 0; i < m->r; i++) { if (i) sb_put(b, ","); sb_put(b, "["); for (int j = 0; j < m->c; j++) { if (j) sb_put(b, ","); json_num(b, m->d[i * m->c + j]); } sb_put(b, "]"); }
        sb_put(b, "]"); return;
    }
    case V_LIST:
        if (v.u.l->rec) {   /* 타입 → JSON 객체 {"필드": 값} */
            RecType *R = &JB_RECS[v.u.l->rec - TY_REC]; sb_put(b, "{");
            for (int i = 0; i < v.u.l->n && i < R->nf; i++) { if (i) sb_put(b, ","); json_str(b, R->f[i].name); sb_put(b, ":"); json_rec(b, v.u.l->items[i]); }
            sb_put(b, "}"); return;
        }
        sb_put(b, "["); for (int i = 0; i < v.u.l->n; i++) { if (i) sb_put(b, ","); json_rec(b, v.u.l->items[i]); } sb_put(b, "]"); return;
    }
}
char *json_of(Value v) { SB b = {0}; sb_put(&b, ""); json_rec(&b, v); return b.s; }

typedef struct { const char *p; int obj; } JP;
static void jws(JP *j) { while (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r') j->p++; }
static int jval(JP *j, Value *out);
static int u8put(char *o, unsigned c) {
    if (c < 0x80) { o[0] = (char)c; return 1; }
    if (c < 0x800) { o[0] = (char)(0xC0 | c >> 6); o[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { o[0] = (char)(0xE0 | c >> 12); o[1] = (char)(0x80 | (c >> 6 & 63)); o[2] = (char)(0x80 | (c & 63)); return 3; }
    o[0] = (char)(0xF0 | c >> 18); o[1] = (char)(0x80 | (c >> 12 & 63)); o[2] = (char)(0x80 | (c >> 6 & 63)); o[3] = (char)(0x80 | (c & 63)); return 4;
}
static int hex4(const char *q, unsigned *out) {
    unsigned c = 0;
    for (int k = 0; k < 4; k++) { char h = q[k]; c <<= 4; if (h >= '0' && h <= '9') c |= h - '0'; else if (h >= 'a' && h <= 'f') c |= h - 'a' + 10; else if (h >= 'A' && h <= 'F') c |= h - 'A' + 10; else return 0; }
    *out = c; return 1;
}
static int jstr(JP *j, char **out) {
    if (*j->p != '"') return 0; j->p++;
    size_t cap = 32, n = 0; char *s = jb_alloc(cap);
    while (*j->p && *j->p != '"') {
        if (n + 8 > cap) { cap *= 2; s = jb_realloc(s, cap); }
        if ((unsigned char)*j->p < 0x20) { free(s); return 0; }
        if (*j->p == '\\') {
            j->p++;
            char e = *j->p++;
            switch (e) {
            case 'n': s[n++] = '\n'; break; case 't': s[n++] = '\t'; break; case 'r': s[n++] = '\r'; break;
            case 'b': s[n++] = '\b'; break; case 'f': s[n++] = '\f'; break;
            case '"': case '\\': case '/': s[n++] = e; break;
            case 'u': {
                unsigned c; if (!hex4(j->p, &c)) { free(s); return 0; } j->p += 4;
                unsigned d;
                if (c >= 0xD800 && c < 0xDC00 && j->p[0] == '\\' && j->p[1] == 'u' && hex4(j->p + 2, &d) && d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); j->p += 6; }
                n += u8put(s + n, c); break;
            }
            default: free(s); return 0;
            }
        } else s[n++] = *j->p++;
    }
    if (*j->p != '"') { free(s); return 0; }
    j->p++; s[n] = 0; *out = s; return 1;
}
static int jval(JP *j, Value *out) {
    jws(j);
    char c = *j->p;
    if (c == '[') {
        j->p++; Value l = v_list(1); jws(j);
        if (*j->p == ']') { j->p++; *out = l; return 1; }
        for (;;) {
            Value x; if (!jval(j, &x)) { v_free(&l); return 0; }
            list_push(l.u.l, x); jws(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == ']') { j->p++; break; }
            v_free(&l); return 0;
        }
        *out = l; return 1;
    }
    if (c == '{') { j->obj = 1; return 0; }
    if (c == '"') { char *s; if (!jstr(j, &s)) return 0; *out = v_strown(s); return 1; }
    if (!strncmp(j->p, "true", 4)) { j->p += 4; *out = v_num(1); return 1; }
    if (!strncmp(j->p, "false", 5)) { j->p += 5; *out = v_num(0); return 1; }
    if (!strncmp(j->p, "null", 4)) { j->p += 4; *out = v_num(0); return 1; }
    if (c == '-' || (c >= '0' && c <= '9')) { char *e; double v = strtod(j->p, &e); if (e == j->p) return 0; j->p = e; *out = v_num(v); return 1; }
    return 0;
}
int json_parse(const char *s, Value *out) {
    JP j = {s, 0};
    if (!jval(&j, out)) return j.obj ? -1 : 0;
    jws(&j);
    if (*j.p) { v_free(out); return 0; }
    return 1;
}

/* ---------- 함수 형식 · 함수 값 ---------- */
FnSig *JB_SIGS; int JB_NSIG;
FnRef *JB_FNS; int JB_NFNS;
static char *tyTxtD(int t, const int *d) { return t == TY_MATRIX ? jb_fmt("matrix[%d, %d]", d[0], d[1]) : jb_strdup(ty_name(t)); }
int fn_sig(int np, const int *pt, const int (*pd)[2], int ret, const int *rd) {
    for (int i = 0; i < JB_NSIG; i++) {
        FnSig *S = &JB_SIGS[i]; if (S->np != np || S->ret != ret) continue;
        if (ret == TY_MATRIX && (S->rd[0] != rd[0] || S->rd[1] != rd[1])) continue;
        int same = 1; for (int q = 0; q < np && same; q++) same = S->pt[q] == pt[q] && (pt[q] != TY_MATRIX || (S->pd[q][0] == pd[q][0] && S->pd[q][1] == pd[q][1]));
        if (same) return TY_FN + i;
    }
    JB_SIGS = jb_realloc(JB_SIGS, sizeof(FnSig) * (JB_NSIG + 1));
    FnSig *S = &JB_SIGS[JB_NSIG]; memset(S, 0, sizeof *S);
    S->np = np; S->pt = jb_calloc(sizeof(int) * (np + 1)); S->pd = jb_calloc(sizeof(int[2]) * (np + 1)); S->ret = ret;
    if (ret == TY_MATRIX) { S->rd[0] = rd[0]; S->rd[1] = rd[1]; }
    SB b = {0}; sb_put(&b, "func(");
    for (int q = 0; q < np; q++) { S->pt[q] = pt[q]; if (pt[q] == TY_MATRIX) { S->pd[q][0] = pd[q][0]; S->pd[q][1] = pd[q][1]; } if (q) sb_put(&b, ", "); sb_own(&b, tyTxtD(pt[q], pd[q])); }
    sb_put(&b, ")"); if (ret) { sb_put(&b, " "); sb_own(&b, tyTxtD(ret, rd)); }
    S->txt = b.s;
    return TY_FN + JB_NSIG++;
}
/* 클로저: 붙잡은 값 (env = 그 칸들) 이 있는 함수 값 — rc 로 나눠 쓰고 0 이 되면 지움 (빈 자리는 다시 씀) */
static int *FNFREE; static int NFNFREE, CAPFNFREE;
void (*JB_CLO_FREE)(FnRef *r);   /* run.c 가 정함 — 칸 놓기 · ref 로 붙잡은 바깥 환경 풀기 */
int fn_clo(Node *def, struct Module *mod, void *env, int sig, void **pins, int npins) {
    int i;
    if (NFNFREE) i = FNFREE[--NFNFREE];
    else { if (JB_NFNS % 64 == 0) JB_FNS = jb_realloc(JB_FNS, sizeof(FnRef) * (JB_NFNS + 64)); i = JB_NFNS++; }
    JB_FNS[i].def = def; JB_FNS[i].mod = mod; JB_FNS[i].env = env; JB_FNS[i].sig = sig; JB_FNS[i].obj = NULL; JB_FNS[i].rc = 1; JB_FNS[i].pins = pins; JB_FNS[i].npins = npins;
    return i;
}
void fn_retain(int i) { if (i >= 0 && i < JB_NFNS && JB_FNS[i].rc > 0) JB_FNS[i].rc++; }
void fn_release(int i) {
    if (i < 0 || i >= JB_NFNS || JB_FNS[i].rc <= 0) return;
    if (--JB_FNS[i].rc > 0) return;
    if (JB_CLO_FREE) JB_CLO_FREE(&JB_FNS[i]);
    JB_FNS[i].def = NULL; JB_FNS[i].env = NULL; JB_FNS[i].pins = NULL; JB_FNS[i].npins = 0;
    if (NFNFREE == CAPFNFREE) { CAPFNFREE = CAPFNFREE ? CAPFNFREE * 2 : 16; FNFREE = jb_realloc(FNFREE, sizeof(int) * CAPFNFREE); }
    FNFREE[NFNFREE++] = i;
}
int fn_ref(Node *def, struct Module *mod, void *env, int sig, const char *obj) {
    for (int i = 0; i < JB_NFNS; i++) if (JB_FNS[i].rc == 0 && JB_FNS[i].def == def && JB_FNS[i].env == env && (JB_FNS[i].obj == obj || (JB_FNS[i].obj && obj && !strcmp(JB_FNS[i].obj, obj)))) return i;
    if (JB_NFNS % 64 == 0) JB_FNS = jb_realloc(JB_FNS, sizeof(FnRef) * (JB_NFNS + 64));
    JB_FNS[JB_NFNS].rc = 0; JB_FNS[JB_NFNS].pins = NULL; JB_FNS[JB_NFNS].npins = 0;
    JB_FNS[JB_NFNS].def = def; JB_FNS[JB_NFNS].mod = mod; JB_FNS[JB_NFNS].env = env; JB_FNS[JB_NFNS].sig = sig; JB_FNS[JB_NFNS].obj = obj ? jb_intern(obj, strlen(obj)) : NULL;   /* 오브젝트 표는 고유화한 글자로 찾음 */
    return JB_NFNS++;
}
int ty_has_fn(int ty) {
    if (isFn(ty)) return 1;
    if (!isRec(ty) || ty - TY_REC >= JB_NREC) return 0;
    RecType *R = &JB_RECS[ty - TY_REC];
    for (int i = 0; i < R->nf; i++) if (R->f[i].ty != ty && ty_has_fn(R->f[i].ty)) return 1;
    return 0;
}
/* ---------- 사용자 정의 타입 ---------- */
RecType *JB_RECS; int JB_NREC;
int rec_find(const char *name) { for (int i = 0; i < JB_NREC; i++) if (!strcmp(JB_RECS[i].name, name)) return TY_REC + i; return 0; }
int rec_field(int ty, const char *name) {
    if (!isRec(ty) || ty - TY_REC >= JB_NREC) return -1;
    RecType *R = &JB_RECS[ty - TY_REC]; for (int i = 0; i < R->nf; i++) if (!strcmp(R->f[i].name, name)) return i;
    return -1;
}
static int fieldFrom(Value x, RecField *f, Value *out) {   /* JSON · compound 에서 온 값 → 필드 형식 */
    int t = f->ty;
    if (isRec(t)) return rec_from(x, t, out);
    if (t == TY_INT || t == TY_FLOAT || t == TY_BIT) { if (x.k != V_NUM) return 0; *out = v_num(t == TY_INT ? trunc(x.u.n) : t == TY_BIT ? (x.u.n != 0) : x.u.n); return 1; }
    if (t == TY_STRING) { if (x.k != V_STR) return 0; *out = v_copy(x); return 1; }
    if (t == TY_COMPOUND) { if (x.k != V_LIST) return 0; *out = v_copy(x); out->u.l->comp = 1; return 1; }
    if (t == TY_LIST) {
        if (x.k != V_LIST) return 0;
        for (int i = 0; i < x.u.l->n; i++) if (x.u.l->items[i].k != V_NUM && x.u.l->items[i].k != V_STR) return 0;
        *out = v_copy(x); out->u.l->comp = 0; out->u.l->rec = 0; return 1;
    }
    if (t == TY_MATRIX) {
        int r = f->dims[0], c = f->dims[1];
        if (x.k == V_MAT) { if (x.u.m->r != r || x.u.m->c != c) return 0; *out = v_copy(x); return 1; }
        if (x.k != V_LIST) return 0;
        List *L = x.u.l; Value m = v_mat(r, c);
        if (r == 1 && L->n == c) { for (int q = 0; q < c; q++) { if (L->items[q].k != V_NUM) { v_free(&m); return 0; } m.u.m->d[q] = L->items[q].u.n; } *out = m; return 1; }
        if (L->n != r) { v_free(&m); return 0; }
        for (int i = 0; i < r; i++) {
            Value row = L->items[i]; if (row.k != V_LIST || row.u.l->n != c) { v_free(&m); return 0; }
            for (int q = 0; q < c; q++) { if (row.u.l->items[q].k != V_NUM) { v_free(&m); return 0; } m.u.m->d[i * c + q] = row.u.l->items[q].u.n; }
        }
        *out = m; return 1;
    }
    return 0;
}
int rec_from(Value v, int ty, Value *out) {
    if (!isRec(ty) || ty - TY_REC >= JB_NREC || v.k != V_LIST) return 0;
    if (v.u.l->rec) { if (v.u.l->rec != ty) return 0; *out = v_copy(v); return 1; }
    extern void rec_ready_all(void); rec_ready_all();   /* 없는 필드의 기본값 (run.c) */
    RecType *R = &JB_RECS[ty - TY_REC]; List *L = v.u.l;   /* compound 의 [이름, 값] 짝 (fromJson · Store) — 없는 필드는 기본값 */
    Value r = v_list(0); r.u.l->rec = ty;
    for (int i = 0; i < R->nf; i++) {
        Value *x = NULL;
        for (int q = 0; q < L->n; q++) { Value p = L->items[q]; if (p.k == V_LIST && p.u.l->n == 2 && p.u.l->items[0].k == V_STR && !strcmp(p.u.l->items[0].u.s, R->f[i].name)) { x = &p.u.l->items[1]; break; } }
        Value fv;
        if (!x) fv = v_copy(R->f[i].dv);
        else if (!fieldFrom(*x, &R->f[i], &fv)) { v_free(&r); return 0; }
        list_push(r.u.l, fv);
    }
    *out = r; return 1;
}
