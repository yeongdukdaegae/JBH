/* obJector 의 모델 (0.9.2) — .obj · .mtl 읽기 · 기본 도형 (구 · 평면) · compound 로 만든 메쉬
 *   그리기 · 오브젝트는 render.c (render3d) · gfx.c (setCube · setModel …) — 이 파일은 모양만 만듦 (SDL 없음 · wasm 도 같음)
 *   Model3: 꼭짓점 (위치) + 부분 (삼각형 · 삼각형마다 UV 3개 · 기본 색 · 텍스쳐 경로) — 부분 k 가 오브젝트 "id_k" */
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>

typedef struct { Model3 *m; int capv, *capt; } MB;   /* 만드는 중 */
static int mbV(MB *b, double x, double y, double z) {
    Model3 *m = b->m; if (m->nv == b->capv) { b->capv = b->capv ? b->capv * 2 : 64; m->v = jb_realloc(m->v, sizeof(double) * 3 * b->capv); }
    m->v[m->nv][0] = x; m->v[m->nv][1] = y; m->v[m->nv][2] = z; return m->nv++;
}
static int mbPart(MB *b, const char *color) {
    Model3 *m = b->m; m->p = jb_realloc(m->p, sizeof(Part3) * (m->np + 1)); b->capt = jb_realloc(b->capt, sizeof(int) * (m->np + 1));
    Part3 *p = &m->p[m->np]; memset(p, 0, sizeof *p); snprintf(p->color, sizeof p->color, "%s", color ? color : ""); b->capt[m->np] = 0; return m->np++;
}
static void mbTri(MB *b, int part, int a, int c, int d, const float *uv) {   /* uv = 6 개 (없으면 NULL) */
    Part3 *p = &b->m->p[part];
    if (p->ntri == b->capt[part]) { b->capt[part] = b->capt[part] ? b->capt[part] * 2 : 16; p->t = jb_realloc(p->t, sizeof(int) * 3 * b->capt[part]); p->uv = jb_realloc(p->uv, sizeof(float) * 6 * b->capt[part]); }
    p->t[p->ntri][0] = a; p->t[p->ntri][1] = c; p->t[p->ntri][2] = d;
    if (uv) memcpy(p->uv[p->ntri], uv, sizeof(float) * 6); else memset(p->uv[p->ntri], 0, sizeof(float) * 6);
    p->ntri++;
}
static Model3 *mbNew(const char *name, MB *b) { memset(b, 0, sizeof *b); b->m = jb_calloc(sizeof(Model3)); b->m->name = name; return b->m; }

/* 구 — 부분 하나 (id_1) · 위도 seg × 경도 2seg · 지름 1 · 텍스쳐는 경위도로 감음 (위 = 북극) */
Model3 *m3_sphere(int seg) {
    if (seg < 4) seg = 4; if (seg > 64) seg = 64;
    MB b; Model3 *m = mbNew("sphere", &b); int P = mbPart(&b, NULL), W = seg * 2;
    for (int i = 0; i <= seg; i++) for (int j = 0; j <= W; j++) {
        double th = M_PI * i / seg, ph = 2 * M_PI * j / W;
        mbV(&b, 0.5 * sin(th) * sin(ph), 0.5 * cos(th), 0.5 * sin(th) * cos(ph));
    }
    for (int i = 0; i < seg; i++) for (int j = 0; j < W; j++) {
        int a = i * (W + 1) + j, c = a + W + 1;
        float u0 = (float)j / W, u1 = (float)(j + 1) / W, v0 = (float)i / seg, v1 = (float)(i + 1) / seg;
        float t1[6] = {u0, v0, u0, v1, u1, v1}, t2[6] = {u0, v0, u1, v1, u1, v0};
        if (i < seg - 1) mbTri(&b, P, a, c, c + 1, t1);   /* 남극 줄은 c · c+1 이 한 점 */
        if (i) mbTri(&b, P, a, c + 1, a + 1, t2);          /* 북극 줄은 a · a+1 이 한 점 */
    }
    return m;
}
/* 패널 — XY 위에 선 얇은 판 (앞 = +Z · 뒤 = -Z · 양쪽 다 보임) · 한 변 1 · 부분 1 앞면 · 2 뒷면 · 그림은 어느 쪽에서 봐도 바로 (위 = +Y)
 *   pts = 단위 정사각형 안의 꼭짓점 (x, y · -0.5 ~ 0.5) n 개 · NULL = 정사각형 (oje.setPanel) · 다각형은 부채꼴로 나눔 (볼록 · 단순 다각형) */
Model3 *m3_panel(const double (*pts)[2], int n) {
    static Model3 *SQ; if (!pts && SQ) return SQ;
    static const double sq[4][2] = {{-.5, .5}, {-.5, -.5}, {.5, -.5}, {.5, .5}};
    if (!pts) { pts = sq; n = 4; }
    MB b; Model3 *m = mbNew("panel", &b); int F = mbPart(&b, NULL), B = mbPart(&b, NULL), v[8];
    double area = 0; for (int i = 0; i < n; i++) { const double *p = pts[i], *q = pts[(i + 1) % n]; area += p[0] * q[1] - q[0] * p[1]; }
    for (int i = 0; i < n; i++) { int k = area >= 0 ? i : n - 1 - i; v[i] = mbV(&b, pts[k][0], pts[k][1], 0); }   /* 반시계 (앞에서 볼 때) 로 맞춤 */
    for (int i = 1; i + 1 < n; i++) {
        int ix[3] = {v[0], v[i], v[i + 1]}; float uf[6], ub[6];
        for (int q = 0; q < 3; q++) { double x = m->v[ix[q]][0], y = m->v[ix[q]][1]; uf[q * 2] = (float)(x + .5); uf[q * 2 + 1] = (float)(.5 - y); }
        mbTri(&b, F, ix[0], ix[1], ix[2], uf);
        int jx[3] = {ix[0], ix[2], ix[1]};   /* 뒷면 = 반대 차례 · 그림은 뒤에서 봐도 바로 (가로 뒤집음) */
        for (int q = 0; q < 3; q++) { double x = m->v[jx[q]][0], y = m->v[jx[q]][1]; ub[q * 2] = (float)(.5 - x); ub[q * 2 + 1] = (float)(.5 - y); }
        mbTri(&b, B, jx[0], jx[1], jx[2], ub);
    }
    if (pts == sq) SQ = m;
    return m;
}
/* 평면 — XZ 위 (위를 봄) · 한 변 1 · 그림 위쪽 = -Z (큐브의 윗면과 같음) */
Model3 *m3_plane(void) {
    static Model3 *M; if (M) return M;
    MB b; M = mbNew("plane", &b); int P = mbPart(&b, NULL);
    int a = mbV(&b, -.5, 0, -.5), c = mbV(&b, .5, 0, -.5), d = mbV(&b, .5, 0, .5), e = mbV(&b, -.5, 0, .5);
    float t1[6] = {0, 0, 0, 1, 1, 1}, t2[6] = {0, 0, 1, 1, 1, 0};
    mbTri(&b, P, a, e, d, t1); mbTri(&b, P, a, d, c, t2);
    return M;
}
/* 격자 판 (wakppuBall 고무막 · 0.9.3c) — XZ 위 (nx × nz 칸 · 한 칸 dx × dz · 가운데 0) · 부분 1 = 윗면 · 2 = 아랫면 · 꼭짓점 (i, j) = i + j × (nx + 1) */
Model3 *m3_grid(int nx, int nz, double dx, double dz) {
    MB b; Model3 *m = mbNew("membrane", &b); int P = mbPart(&b, NULL), Q = mbPart(&b, NULL);
    for (int j = 0; j <= nz; j++) for (int i = 0; i <= nx; i++) mbV(&b, (i - nx / 2.0) * dx, 0, (j - nz / 2.0) * dz);
    for (int j = 0; j < nz; j++) for (int i = 0; i < nx; i++) {
        int a = i + j * (nx + 1), e = a + nx + 1, d = e + 1, c = a + 1;
        float u0 = (float)i / nx, u1 = (float)(i + 1) / nx, v0 = (float)j / nz, v1 = (float)(j + 1) / nz;
        float t1[6] = {u0, v0, u0, v1, u1, v1}, t2[6] = {u0, v0, u1, v1, u1, v0}, b1[6] = {u0, v0, u1, v1, u0, v1}, b2[6] = {u0, v0, u1, v0, u1, v1};
        mbTri(&b, P, a, e, d, t1); mbTri(&b, P, a, d, c, t2);
        mbTri(&b, Q, a, d, e, b1); mbTri(&b, Q, a, c, d, b2);
    }
    return m;
}
/* compound 로 만든 메쉬 — 꼭짓점 [[x, y, z], …] · 면 [[번호 3 · 4 개], …] (밖에서 볼 때 시계 반대 · 번호 1 부터) · 면마다 부분 하나 (id_k)
 *   면의 UV: 삼각형 = 감싸는 정사각형에 · 사각형 = 1 왼위 · 2 왼아래 · 3 오른아래 · 4 오른위 (밖에서 볼 때 시계 반대 차례) — 틀리면 err */
Model3 *m3_mesh(Value verts, Value faces, char *err, int en) {
    MB b; Model3 *m = mbNew("mesh", &b);
    if (verts.k != V_LIST || faces.k != V_LIST) { snprintf(err, en, "꼭짓점 · 면은 compound ([[x, y, z], …] · [[1, 2, 3], …]) 입니다"); return NULL; }
    for (int i = 0; i < verts.u.l->n; i++) {
        Value *x = &verts.u.l->items[i];
        if (x->k == V_MAT && x->u.m->r == 1 && x->u.m->c == 3) { mbV(&b, x->u.m->d[0], x->u.m->d[1], x->u.m->d[2]); continue; }
        if (x->k == V_LIST && x->u.l->n == 3 && x->u.l->items[0].k == V_NUM && x->u.l->items[1].k == V_NUM && x->u.l->items[2].k == V_NUM) { mbV(&b, x->u.l->items[0].u.n, x->u.l->items[1].u.n, x->u.l->items[2].u.n); continue; }
        snprintf(err, en, "꼭짓점 %d 번이 [x, y, z] 가 아닙니다", i + 1); return NULL;
    }
    for (int i = 0; i < faces.u.l->n; i++) {
        Value *f = &faces.u.l->items[i]; int ix[4], n = 0;
        if (f->k == V_MAT && f->u.m->r == 1 && (f->u.m->c == 3 || f->u.m->c == 4)) { n = f->u.m->c; for (int q = 0; q < n; q++) ix[q] = (int)f->u.m->d[q]; }
        else if (f->k == V_LIST && (f->u.l->n == 3 || f->u.l->n == 4)) { n = f->u.l->n; for (int q = 0; q < n; q++) ix[q] = f->u.l->items[q].k == V_NUM ? (int)f->u.l->items[q].u.n : 0; }
        else { snprintf(err, en, "면 %d 번은 꼭짓점 번호 3 개나 4 개입니다", i + 1); return NULL; }
        for (int q = 0; q < n; q++) if (ix[q] < 1 || ix[q] > m->nv) { snprintf(err, en, "면 %d 번의 꼭짓점 번호 %d 이(가) 없습니다 (1 ~ %d)", i + 1, ix[q], m->nv); return NULL; }
        int P = mbPart(&b, NULL);
        if (n == 3) { float t[6] = {0.5f, 0, 0, 1, 1, 1}; mbTri(&b, P, ix[0] - 1, ix[1] - 1, ix[2] - 1, t); }
        else { float t1[6] = {0, 0, 0, 1, 1, 1}, t2[6] = {0, 0, 1, 1, 1, 0}; mbTri(&b, P, ix[0] - 1, ix[1] - 1, ix[2] - 1, t1); mbTri(&b, P, ix[0] - 1, ix[2] - 1, ix[3] - 1, t2); }
    }
    return m;
}

/* ---------- .obj · .mtl ---------- */
static char *pathJoin(const char *base, const char *rel) {   /* base 파일과 같은 폴더의 rel (./ · ../ 정리) */
    while (*rel == ' ') rel++;
    char *d = jb_strdup(base); char *sl = strrchr(d, '/'); if (sl) sl[1] = 0; else d[0] = 0;
    char *full = jb_fmt("%s%s", d, rel); free(d);
    for (char *q = full; *q; q++) if (*q == '\\') *q = '/';
    /* ./ · ../ 정리 */
    char *out = jb_alloc(strlen(full) + 1); size_t on = 0; const char *s = full;
    while (*s) {
        const char *e = strchr(s, '/'); size_t L = e ? (size_t)(e - s) : strlen(s);
        if (L == 1 && s[0] == '.') {}
        else if (L == 2 && s[0] == '.' && s[1] == '.') { if (on) { on--; while (on && out[on - 1] != '/') on--; } }
        else if (L) { memcpy(out + on, s, L); on += L; if (e) out[on++] = '/'; }
        s = e ? e + 1 : s + L;
    }
    while (on && out[on - 1] == '/') on--;
    out[on] = 0; free(full);
    char *t = out; while (*t && isspace((unsigned char)t[strlen(t) - 1])) t[strlen(t) - 1] = 0;
    return out;
}
typedef struct { const char *name; char color[8]; char *tex; } Mtl;
static void hex3(double r, double g, double b, char out[8]) {
    int R = (int)fmax(0, fmin(255, r * 255 + 0.5)), G = (int)fmax(0, fmin(255, g * 255 + 0.5)), B = (int)fmax(0, fmin(255, b * 255 + 0.5));
    snprintf(out, 8, "#%02x%02x%02x", R, G, B);
}
static int mtlRead(const char *path, Mtl **out, int n) {
    const char *t = proj_text(path); if (!t) return n;
    Mtl *cur = NULL;
    for (const char *ln = t; *ln; ) {
        const char *e = strchr(ln, '\n'); size_t L = e ? (size_t)(e - ln) : strlen(ln);
        char line[1024]; if (L >= sizeof line) L = sizeof line - 1; memcpy(line, ln, L); line[L] = 0; if (L && line[L - 1] == '\r') line[L - 1] = 0;
        char *p = line; while (*p == ' ' || *p == '\t') p++;
        if (!strncmp(p, "newmtl", 6) && isspace((unsigned char)p[6])) {
            char *nm = p + 7; while (*nm == ' ') nm++; char *z = nm + strlen(nm); while (z > nm && isspace((unsigned char)z[-1])) *--z = 0;
            *out = jb_realloc(*out, sizeof(Mtl) * (n + 1)); cur = &(*out)[n++]; cur->name = jb_in(nm); strcpy(cur->color, "#ffffff"); cur->tex = NULL;
        } else if (cur && p[0] == 'K' && p[1] == 'd' && isspace((unsigned char)p[2])) { double r = 1, g = 1, b = 1; sscanf(p + 2, "%lf %lf %lf", &r, &g, &b); hex3(r, g, b, cur->color); }
        else if (cur && !strncmp(p, "map_Kd", 6) && isspace((unsigned char)p[6])) {
            char *nm = p + 7; while (*nm == ' ') nm++;
            while (*nm == '-') { while (*nm && *nm != ' ') nm++; while (*nm == ' ') nm++; while (*nm && *nm != ' ' && *nm != '-') nm++; while (*nm == ' ') nm++; }   /* -o · -s 같은 옵션은 건너뜀 */
            free(cur->tex); cur->tex = pathJoin(path, nm);
        }
        ln = e ? e + 1 : ln + L;
    }
    return n;
}
/* .obj 를 읽음 — 부분 = usemtl (재질) 마다 (없으면 하나) · 면은 부채꼴로 삼각형 · 음수 번호 · vt (위 = v 1) · vn 은 읽지 않음 (면마다 평면 음영)
 *   실패하면 NULL + err */
Model3 *m3_load_obj(const char *path, char *err, int en) {
    const char *t = proj_text(path);
    if (!t) { snprintf(err, en, "프로젝트에 '%s' 파일이 없습니다", path); return NULL; }
    MB b; Model3 *m = mbNew(path, &b);
    double (*vt)[2] = NULL; int nvt = 0, cvt = 0;
    Mtl *mt = NULL; int nmt = 0;
    const char **pname = NULL; int cur = -1, lineNo = 0;
    for (const char *ln = t; *ln; ) {
        const char *e = strchr(ln, '\n'); size_t L = e ? (size_t)(e - ln) : strlen(ln); lineNo++;
        char line[4096]; if (L >= sizeof line) L = sizeof line - 1; memcpy(line, ln, L); line[L] = 0; if (L && line[L - 1] == '\r') line[L - 1] = 0;
        ln = e ? e + 1 : ln + L;
        char *p = line; while (*p == ' ' || *p == '\t') p++;
        if (p[0] == 'v' && p[1] == ' ') { double x = 0, y = 0, z = 0; sscanf(p + 2, "%lf %lf %lf", &x, &y, &z); mbV(&b, x, y, z); }
        else if (p[0] == 'v' && p[1] == 't' && isspace((unsigned char)p[2])) { double u = 0, v = 0; sscanf(p + 3, "%lf %lf", &u, &v); if (nvt == cvt) { cvt = cvt ? cvt * 2 : 64; vt = jb_realloc(vt, sizeof(double) * 2 * cvt); } vt[nvt][0] = u; vt[nvt][1] = 1 - v; nvt++; }
        else if (!strncmp(p, "mtllib", 6) && isspace((unsigned char)p[6])) { char *f = pathJoin(path, p + 7); nmt = mtlRead(f, &mt, nmt); free(f); }
        else if (!strncmp(p, "usemtl", 6) && isspace((unsigned char)p[6])) {
            char *nm = p + 7; while (*nm == ' ') nm++; char *z = nm + strlen(nm); while (z > nm && isspace((unsigned char)z[-1])) *--z = 0; const char *in = jb_in(nm);
            cur = -1; for (int i = 0; i < m->np; i++) if (pname[i] == in) cur = i;
            if (cur < 0) {
                Mtl *mm = NULL; for (int i = 0; i < nmt; i++) if (mt[i].name == in) mm = &mt[i];
                cur = mbPart(&b, mm ? mm->color : "#ffffff"); pname = jb_realloc(pname, sizeof(char *) * m->np); pname[cur] = in;
                if (mm && mm->tex) m->p[cur].texPath = jb_in(mm->tex);
            }
        }
        else if (p[0] == 'f' && isspace((unsigned char)p[1])) {
            if (cur < 0) { cur = mbPart(&b, "#ffffff"); pname = jb_realloc(pname, sizeof(char *) * m->np); pname[cur] = ""; }
            int vi[64], ti[64], n = 0; char *s = p + 2;
            while (*s && n < 64) {
                while (*s == ' ' || *s == '\t') s++; if (!*s) break;
                long a = strtol(s, &s, 10), c = 0;
                if (*s == '/') { s++; if (*s != '/') c = strtol(s, &s, 10); if (*s == '/') { s++; strtol(s, &s, 10); } }
                while (*s && *s != ' ' && *s != '\t') s++;
                int A = a < 0 ? m->nv + (int)a : (int)a - 1, T = c < 0 ? nvt + (int)c : c ? (int)c - 1 : -1;
                if (A < 0 || A >= m->nv) { snprintf(err, en, "%s:%d  면의 꼭짓점 번호 %ld 이(가) 없습니다", path, lineNo, a); free(vt); return NULL; }
                vi[n] = A; ti[n] = T >= 0 && T < nvt ? T : -1; n++;
            }
            for (int k = 1; k + 1 < n; k++) {
                float uv[6]; int q[3] = {0, k, k + 1}, has = 1;
                for (int z = 0; z < 3; z++) { if (ti[q[z]] < 0) has = 0; else { uv[z * 2] = (float)vt[ti[q[z]]][0]; uv[z * 2 + 1] = (float)vt[ti[q[z]]][1]; } }
                mbTri(&b, cur, vi[0], vi[k], vi[k + 1], has ? uv : NULL);
            }
        }
    }
    free(vt); for (int i = 0; i < nmt; i++) free(mt[i].tex); free(mt); free(pname);
    if (!m->nv || !m->np) { snprintf(err, en, "'%s' 에 면이 없습니다 (v · f 줄이 필요합니다)", path); return NULL; }
    return m;
}
/* 등치면 (Fluwery 액체 표면 · 0.9.3c) — 격자 f (nx × ny × nz 점 · x 가 가장 빠름 · 점 사이 cs · 첫 점 org) 에서 iso 보다 큰 쪽이 안
 *   칸마다 0–7 대각선을 같이 쓰는 사면체 6 개로 나눠 (marching tetrahedra · 표가 필요 없고 이웃 칸과 틈이 없음) 삼각형을 out 에 (꼭짓점 셋씩 · 밖에서 볼 때 시계 반대)
 *   돌려주는 값 = 삼각형 수 (maxTri 에서 멈춤) */
static void isoV(const double *p, const double *q, double a, double b, double iso, double *o) { double t = fabs(b - a) > 1e-12 ? (iso - a) / (b - a) : 0.5; if (t < 0) t = 0; if (t > 1) t = 1; for (int k = 0; k < 3; k++) o[k] = p[k] + (q[k] - p[k]) * t; }
static int isoTri(double (*out)[3], int n, int maxTri, const double *a, const double *b, const double *c, const double *in) {
    if (n >= maxTri) return n;
    double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, nr[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    double d[3] = {in[0] - (a[0] + b[0] + c[0]) / 3, in[1] - (a[1] + b[1] + c[1]) / 3, in[2] - (a[2] + b[2] + c[2]) / 3};
    if (nr[0] * nr[0] + nr[1] * nr[1] + nr[2] * nr[2] < 1e-24) return n;
    int flip = nr[0] * d[0] + nr[1] * d[1] + nr[2] * d[2] > 0;   /* 법선이 안쪽을 보면 뒤집음 */
    memcpy(out[n * 3], a, sizeof(double) * 3); memcpy(out[n * 3 + 1], flip ? c : b, sizeof(double) * 3); memcpy(out[n * 3 + 2], flip ? b : c, sizeof(double) * 3);
    return n + 1;
}
int m3_iso(const float *f, int nx, int ny, int nz, float iso, const double *org, double cs, double (*out)[3], int maxTri) {
    static const int TET[6][4] = {{0, 1, 3, 7}, {0, 3, 2, 7}, {0, 2, 6, 7}, {0, 6, 4, 7}, {0, 4, 5, 7}, {0, 5, 1, 7}};
    int n = 0;
    for (int z = 0; z + 1 < nz; z++) for (int y = 0; y + 1 < ny; y++) for (int x = 0; x + 1 < nx; x++) {
        const float *f0 = f + x + (long)nx * (y + (long)ny * z); long sy = nx, sz = (long)nx * ny;
        float fv[8] = {f0[0], f0[1], f0[sy], f0[sy + 1], f0[sz], f0[sz + 1], f0[sz + sy], f0[sz + sy + 1]}; int in8 = 0;
        for (int c = 0; c < 8; c++) in8 += fv[c] > iso;
        if (in8 == 0 || in8 == 8) continue;   /* 빈 칸 · 꽉 찬 칸은 꼭짓점 자리도 셈하지 않음 (대부분의 칸) */
        double val[8], P[8][3];
        for (int c = 0; c < 8; c++) { val[c] = fv[c]; P[c][0] = org[0] + (x + (c & 1)) * cs; P[c][1] = org[1] + (y + ((c >> 1) & 1)) * cs; P[c][2] = org[2] + (z + ((c >> 2) & 1)) * cs; }
        for (int t = 0; t < 6; t++) {
            int id[4], ni = 0, no = 0, I[4], O[4];
            for (int k = 0; k < 4; k++) { id[k] = TET[t][k]; if (val[id[k]] > iso) I[ni++] = id[k]; else O[no++] = id[k]; }
            if (ni == 0 || ni == 4) continue;
            double in[3] = {0, 0, 0}; for (int k = 0; k < ni; k++) for (int q = 0; q < 3; q++) in[q] += P[I[k]][q] / ni;
            if (ni == 1 || ni == 3) {   /* 한 꼭짓점만 안 (또는 밖) = 삼각형 하나 */
                int s = ni == 1 ? I[0] : O[0]; const int *R = ni == 1 ? O : I; double e[3][3];
                for (int k = 0; k < 3; k++) isoV(P[s], P[R[k]], val[s], val[R[k]], iso, e[k]);
                n = isoTri(out, n, maxTri, e[0], e[1], e[2], in);
            } else {   /* 둘 안 · 둘 밖 = 사각형 (삼각형 둘) */
                double e0[3], e1[3], e2[3], e3[3];
                isoV(P[I[0]], P[O[0]], val[I[0]], val[O[0]], iso, e0); isoV(P[I[0]], P[O[1]], val[I[0]], val[O[1]], iso, e1);
                isoV(P[I[1]], P[O[1]], val[I[1]], val[O[1]], iso, e2); isoV(P[I[1]], P[O[0]], val[I[1]], val[O[0]], iso, e3);
                n = isoTri(out, n, maxTri, e0, e1, e2, in); n = isoTri(out, n, maxTri, e0, e2, e3, in);
            }
            if (n >= maxTri) return n;
        }
    }
    return n;
}
