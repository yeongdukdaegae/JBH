/* obJector 의 모델 — .obj · .mtl 읽기 · glTF (.gltf · .glb) · STL · PLY · 기본 도형 (구 · 평면) · compound 로 만든 메쉬
 *   그리기 · 오브젝트는 render.c (render3d) · gfx.c (setCube · setModel …) — 이 파일은 모양만 만듦 (SDL 없음 · wasm 도 같음)
 *   Model3: 꼭짓점 (위치) + 부분 (삼각형 · 삼각형마다 UV 3개 · 기본 색 · 텍스쳐 경로) — 부분 k 가 오브젝트 "id_k" */
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include <stdint.h>
#include <stdarg.h>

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
    for (int pi = 0; pi < m->np; pi++) {   /* 부드러운 음영용 꼭짓점 법선 = 중심에서 꼭짓점 방향 */
        Part3 *pt = &m->p[pi]; if (!pt->ntri || pt->nrm) continue; pt->nrm = jb_alloc(sizeof(float) * 9 * pt->ntri);
        for (int t = 0; t < pt->ntri; t++) for (int k = 0; k < 3; k++) { const double *v = m->v[pt->t[t][k]]; double l = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l < 1e-12) l = 1;
            for (int q = 0; q < 3; q++) pt->nrm[t][k * 3 + q] = (float)(v[q] / l); }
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
/* ---------- glTF 2.0 (.gltf · .glb) · STL · PLY — m3_load 가 확장자로 고름 · 부분은 .obj 처럼 재질마다 ("id_1" …)
 *   모두 믿을 수 없는 파일: 자리 · 개수 · 번호를 전부 확인하고, 틀리면 NULL + err (멈추지 않음) · 읽는 것은 처음 한 번뿐 (프레임마다 드는 것 없음)
 *   좌표는 그대로 (glTF = Y 위 · 오른손 · +Z 앞 = obJector 와 같음 · STL · PLY 는 정해진 축이 없어 파일 그대로) */
extern const unsigned char *proj_bytes(const char *path, size_t *len);
extern int stbi_info_from_memory(const unsigned char *buffer, int len, int *x, int *y, int *comp);
#define M3_MAXV (1 << 22)   /* 꼭짓점 · 요소 한도 (약 400만) */
#define M3_MAXT (1 << 23)   /* 삼각형 한도 */
static uint32_t le32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static float lef32(const unsigned char *p) { uint32_t u = le32(p); float f; memcpy(&f, &u, 4); return f; }
static void m3Free(Model3 *m, MB *b) {
    if (m) { for (int i = 0; i < m->np; i++) { free(m->p[i].t); free(m->p[i].uv); } free(m->p); free(m->v); free(m->vn); free(m->uq); free(m->uqS); free(m->uqL); free(m); }   /* 틀린 파일 */
    if (b) free(b->capt);
}
static long mbTris(MB *b) { long n = 0; for (int i = 0; i < b->m->np; i++) n += b->m->p[i].ntri; return n; }
static int wordIs(const char *w, size_t L, const char *k) { size_t n = strlen(k); if (L != n) return 0; for (size_t i = 0; i < n; i++) if (tolower((unsigned char)w[i]) != k[i]) return 0; return 1; }

/* 작은 JSON (glTF 용 · 깊이 64 까지 · 끝에 0 이 없어도 됨) — k: o 객체 · a 배열 · s 글자 · n 수 · b 참거짓 · z null */
typedef struct JN { char k; int n; double d; char *s; struct JN **a; char **key; } JN;
typedef struct { const char *p, *e; int depth, bad; } JP;
static void jnFree(JN *j) { if (!j) return; for (int i = 0; i < j->n; i++) { jnFree(j->a[i]); if (j->key) free(j->key[i]); } free(j->a); free(j->key); free(j->s); free(j); }
static void jpWs(JP *p) { while (p->p < p->e && (*p->p == ' ' || *p->p == '\t' || *p->p == '\n' || *p->p == '\r')) p->p++; }
static int hexv(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static char *jpStr(JP *p) {   /* p->p 는 '"' */
    p->p++; size_t cap = 32, n = 0; char *o = jb_alloc(cap);
    for (;;) {
        if (p->p >= p->e) { p->bad = 1; break; }
        unsigned char c = (unsigned char)*p->p++; unsigned cp = c; int esc = 0;
        if (c == '"') break;
        if (c == '\\') {
            if (p->p >= p->e) { p->bad = 1; break; }
            char x = *p->p++; esc = 1;
            if (x == 'n') cp = '\n'; else if (x == 't') cp = '\t'; else if (x == 'r') cp = '\r'; else if (x == 'b') cp = '\b'; else if (x == 'f') cp = '\f';
            else if (x == 'u') {
                cp = 0; for (int i = 0; i < 4; i++) { int h = p->p < p->e ? hexv(*p->p) : -1; if (h < 0) { p->bad = 1; break; } cp = cp * 16 + (unsigned)h; p->p++; }
                if (p->bad) break;
                if (cp >= 0xD800 && cp < 0xDC00 && p->e - p->p >= 6 && p->p[0] == '\\' && p->p[1] == 'u') {   /* 대리 짝 */
                    unsigned lo = 0; int ok = 1; for (int i = 2; i < 6; i++) { int h = hexv(p->p[i]); if (h < 0) { ok = 0; break; } lo = lo * 16 + (unsigned)h; }
                    if (ok && lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); p->p += 6; }
                }
            } else cp = (unsigned char)x;
        }
        if (n + 5 >= cap) { cap *= 2; o = jb_realloc(o, cap); }
        if (!esc || cp < 0x80) o[n++] = (char)cp;
        else if (cp < 0x800) { o[n++] = (char)(0xC0 | cp >> 6); o[n++] = (char)(0x80 | (cp & 63)); }
        else if (cp < 0x10000) { o[n++] = (char)(0xE0 | cp >> 12); o[n++] = (char)(0x80 | (cp >> 6 & 63)); o[n++] = (char)(0x80 | (cp & 63)); }
        else { o[n++] = (char)(0xF0 | cp >> 18); o[n++] = (char)(0x80 | (cp >> 12 & 63)); o[n++] = (char)(0x80 | (cp >> 6 & 63)); o[n++] = (char)(0x80 | (cp & 63)); }
    }
    o[n] = 0; return o;
}
static JN *jpVal(JP *p) {
    jpWs(p); if (p->bad || p->p >= p->e || ++p->depth > 64) { p->bad = 1; return NULL; }
    JN *j = jb_calloc(sizeof(JN)); char c = *p->p;
    if (c == '{' || c == '[') {
        int ob = c == '{', cap = 0; char close = ob ? '}' : ']'; j->k = ob ? 'o' : 'a'; p->p++; jpWs(p);
        if (p->p < p->e && *p->p == close) p->p++;
        else while (!p->bad) {
            char *key = NULL;
            if (ob) {
                jpWs(p); if (p->p >= p->e || *p->p != '"') { p->bad = 1; break; }
                key = jpStr(p); jpWs(p); if (p->bad || p->p >= p->e || *p->p != ':') { free(key); p->bad = 1; break; } p->p++;
            }
            JN *v = jpVal(p); if (!v) { free(key); p->bad = 1; break; }
            if (j->n == cap) { cap = cap ? cap * 2 : 4; j->a = jb_realloc(j->a, sizeof(JN *) * cap); if (ob) j->key = jb_realloc(j->key, sizeof(char *) * cap); }
            j->a[j->n] = v; if (ob) j->key[j->n] = key; j->n++;
            jpWs(p); if (p->p >= p->e) { p->bad = 1; break; }
            if (*p->p == ',') { p->p++; continue; }
            if (*p->p == close) { p->p++; break; }
            p->bad = 1;
        }
    } else if (c == '"') { j->k = 's'; j->s = jpStr(p); }
    else if (c == 't' || c == 'f' || c == 'n') {
        const char *w = c == 't' ? "true" : c == 'f' ? "false" : "null"; size_t L = strlen(w);
        if ((size_t)(p->e - p->p) < L || memcmp(p->p, w, L)) p->bad = 1; else { p->p += L; j->k = c == 'n' ? 'z' : 'b'; j->d = c == 't'; }
    } else {
        char nb[64]; int L = 0; while (p->p < p->e && L < 63 && *p->p && strchr("+-0123456789.eE", *p->p)) nb[L++] = *p->p++;
        nb[L] = 0; char *end; j->k = 'n'; j->d = strtod(nb, &end); if (!L || *end || !isfinite(j->d)) p->bad = 1;
    }
    p->depth--;
    if (p->bad) { jnFree(j); return NULL; }
    return j;
}
static JN *jg(const JN *o, const char *k) { if (!o || o->k != 'o') return NULL; for (int i = 0; i < o->n; i++) if (!strcmp(o->key[i], k)) return o->a[i]; return NULL; }
static JN *ji(const JN *a, long i) { return a && a->k == 'a' && i >= 0 && i < a->n ? a->a[i] : NULL; }
static int jlen(const JN *a) { return a && a->k == 'a' ? a->n : 0; }
static double jnum(const JN *j, double def) { return j && j->k == 'n' ? j->d : def; }
static long jint(const JN *j, long def) { return j && j->k == 'n' && j->d >= 0 && j->d <= 2147483647.0 && j->d == floor(j->d) ? (long)j->d : def; }   /* 0 이상 정수 (아니면 def) */
static const char *jstr(const JN *j) { return j && j->k == 's' ? j->s : ""; }

static unsigned char *b64dec(const char *s, size_t *on) {
    size_t L = strlen(s), n = 0; unsigned char *o = jb_alloc(L / 4 * 3 + 4); unsigned v = 0; int bits = 0;
    for (; *s && *s != '='; s++) {
        int c = (unsigned char)*s, d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
        if (d < 0) continue;
        v = v << 6 | (unsigned)d; bits += 6; if (bits >= 8) { bits -= 8; o[n++] = (unsigned char)(v >> bits); }
    }
    *on = n; return o;
}
static char *pctDec(const char *s) {   /* URI 의 %XX */
    char *o = jb_alloc(strlen(s) + 1), *w = o;
    for (; *s; s++) { int a, b; if (*s == '%' && (a = hexv(s[1])) >= 0 && (b = hexv(s[2])) >= 0) { *w++ = (char)(a * 16 + b); s += 2; } else *w++ = *s; }
    *w = 0; return o;
}

typedef struct { const unsigned char *b; size_t n; unsigned char *own; } GBuf;
typedef struct { JN *root; GBuf *buf; int nbuf; const char *path; char *err; int en; int bad; const char **img; int nimg; Skel *sk; int cn, cs; } GL;
static int gErr(GL *g, const char *fmt, ...) {
    if (!g->bad) { va_list ap; va_start(ap, fmt); int k = snprintf(g->err, g->en, "%s: ", g->path); if (k < 0 || k >= g->en) k = 0; vsnprintf(g->err + k, g->en - k, fmt, ap); va_end(ap); }
    g->bad = 1; return 0;
}
/* uri (data: 또는 .gltf 기준 상대 경로) → 바이트 (own = 새로 잡은 것) */
static const unsigned char *gUri(GL *g, const char *uri, size_t *n, unsigned char **own, const char *what) {
    *own = NULL;
    if (!strncmp(uri, "data:", 5)) {
        const char *cm = strchr(uri, ',');
        if (!cm || cm - uri < 12 || strncmp(cm - 7, ";base64", 7)) { gErr(g, "%s 의 data: 주소는 base64 만 읽습니다", what); return NULL; }
        *own = b64dec(cm + 1, n); return *own;
    }
    if (strstr(uri, "://")) { gErr(g, "%s 이(가) 인터넷 주소입니다 (프로젝트 안의 파일만 읽습니다): %.80s", what, uri); return NULL; }
    char *u = pctDec(uri), *f = pathJoin(g->path, u); free(u);
    const unsigned char *b = proj_bytes(f, n);
    if (!b) gErr(g, "%s '%s' 이(가) 프로젝트에 없습니다", what, f);
    free(f); return b;
}
static int gView(GL *g, long bv, const unsigned char **p, size_t *len, size_t *stride) {
    JN *v = ji(jg(g->root, "bufferViews"), bv); if (!v) return gErr(g, "bufferView %ld 이(가) 없습니다", bv);
    long bi = jint(jg(v, "buffer"), -1); if (bi < 0 || bi >= g->nbuf) return gErr(g, "bufferView %ld 의 buffer 번호가 올바르지 않습니다", bv);
    double off = jnum(jg(v, "byteOffset"), 0), L = jnum(jg(v, "byteLength"), -1), st = jnum(jg(v, "byteStride"), 0);
    if (!(off >= 0 && L >= 0 && off + L <= (double)g->buf[bi].n)) return gErr(g, "bufferView %ld 이(가) 버퍼 밖을 가리킵니다", bv);
    if (!(st == 0 || (st >= 1 && st <= 252))) return gErr(g, "bufferView %ld 의 byteStride 가 올바르지 않습니다", bv);
    *p = g->buf[bi].b + (size_t)off; *len = (size_t)L; *stride = (size_t)st; return 1;
}
static int gCompSize(long ct) { return ct == 5120 || ct == 5121 ? 1 : ct == 5122 || ct == 5123 ? 2 : ct == 5125 || ct == 5126 ? 4 : 0; }
static double gComp(const unsigned char *q, long ct, int norm) {   /* 리틀 엔디언 (glTF) */
    switch (ct) {
        case 5126: return lef32(q);
        case 5121: return norm ? q[0] / 255.0 : q[0];
        case 5120: { int c = (signed char)q[0]; return norm ? fmax(c / 127.0, -1) : c; }
        case 5123: { unsigned v = q[0] | q[1] << 8; return norm ? v / 65535.0 : v; }
        case 5122: { int v = (short)(q[0] | q[1] << 8); return norm ? fmax(v / 32767.0, -1) : v; }
        case 5125: { uint32_t v = le32(q); return norm ? v / 4294967295.0 : v; }
    }
    return 0;
}
/* 접근자 → 촘촘한 double 배열 (count × want · 없는 성분은 0 · sparse 도 반영) · 실패하면 NULL */
static double *gAcc(GL *g, long ai, int want, long *cntOut) {
    JN *a = ji(jg(g->root, "accessors"), ai); if (!a) { gErr(g, "접근자 %ld 이(가) 없습니다", ai); return NULL; }
    long ct = jint(jg(a, "componentType"), 0), cnt = jint(jg(a, "count"), -1); int cs = gCompSize(ct); const char *ty = jstr(jg(a, "type"));
    int nc = !strcmp(ty, "SCALAR") ? 1 : !strcmp(ty, "VEC2") ? 2 : !strcmp(ty, "VEC3") ? 3 : !strcmp(ty, "VEC4") ? 4 : !strcmp(ty, "MAT2") ? 4 : !strcmp(ty, "MAT3") ? 9 : !strcmp(ty, "MAT4") ? 16 : 0;
    JN *nj = jg(a, "normalized"); int norm = nj && nj->k == 'b' && nj->d;
    if (!cs || !nc || cnt < 0) { gErr(g, "접근자 %ld 의 형식이 올바르지 않습니다", ai); return NULL; }
    if (cnt > M3_MAXV) { gErr(g, "접근자 %ld 이(가) 너무 큽니다 (%ld 개 · 한도 %d)", ai, cnt, M3_MAXV); return NULL; }
    double *o = jb_calloc(sizeof(double) * want * (cnt ? cnt : 1)); int m = nc < want ? nc : want; size_t el = (size_t)cs * nc;
    JN *bvj = jg(a, "bufferView");
    if (bvj) {
        const unsigned char *p; size_t len, stride;
        if (!gView(g, jint(bvj, -1), &p, &len, &stride)) { free(o); return NULL; }
        double off = jnum(jg(a, "byteOffset"), 0); if (!stride) stride = el;
        if (!(off >= 0 && off <= (double)len) || (cnt && off + (double)(cnt - 1) * stride + el > (double)len)) { gErr(g, "접근자 %ld 이(가) bufferView 밖을 읽습니다", ai); free(o); return NULL; }
        const unsigned char *q = p + (size_t)off;
        for (long i = 0; i < cnt; i++, q += stride) for (int k = 0; k < m; k++) o[i * want + k] = gComp(q + k * cs, ct, norm);
    }
    JN *sp = jg(a, "sparse");
    if (sp) {
        long sc = jint(jg(sp, "count"), -1); JN *ix = jg(sp, "indices"), *vv = jg(sp, "values");
        long ict = jint(jg(ix, "componentType"), 0); int ics = ict == 5121 || ict == 5123 || ict == 5125 ? gCompSize(ict) : 0;
        const unsigned char *ip, *vp; size_t il, vl, st;
        if (sc < 1 || sc > cnt || !ics || !vv) { gErr(g, "접근자 %ld 의 sparse 가 올바르지 않습니다", ai); free(o); return NULL; }
        if (!gView(g, jint(jg(ix, "bufferView"), -1), &ip, &il, &st) || !gView(g, jint(jg(vv, "bufferView"), -1), &vp, &vl, &st)) { free(o); return NULL; }
        double io = jnum(jg(ix, "byteOffset"), 0), vo = jnum(jg(vv, "byteOffset"), 0);
        if (!(io >= 0 && vo >= 0 && io + (double)sc * ics <= (double)il && vo + (double)sc * el <= (double)vl)) { gErr(g, "접근자 %ld 의 sparse 가 버퍼 밖을 읽습니다", ai); free(o); return NULL; }
        for (long j = 0; j < sc; j++) {
            double id = gComp(ip + (size_t)io + j * ics, ict, 0);
            if (id >= cnt) { gErr(g, "접근자 %ld 의 sparse 번호가 범위 밖입니다", ai); free(o); return NULL; }
            for (int k = 0; k < m; k++) o[(long)id * want + k] = gComp(vp + (size_t)vo + j * el + k * cs, ct, norm);
        }
    }
    *cntOut = cnt; return o;
}
/* 텍스쳐 → 그림 경로 (바깥 파일 = .gltf 기준 · 안에 든 그림 = 메모리 안의 파일 "모델#image<n>.png") · 못 쓰면 NULL (기본 색만 · --log 에 ⚠) */
static const char *gImage(GL *g, long ti) {
    JN *t = ji(jg(g->root, "textures"), ti); if (!t) return NULL;
    long si = jint(jg(t, "source"), -1); JN *im = ji(jg(g->root, "images"), si);
    if (!im) { rt_sys("⚠ 모델 '%s' 의 텍스쳐 %ld 은(는) 읽을 수 없는 형식입니다 (png · jpg 만) — 기본 색으로 그립니다", g->path, ti); return NULL; }
    if (si < g->nimg && g->img[si]) return g->img[si][0] ? g->img[si] : NULL;
    if (si >= g->nimg) { g->img = jb_realloc(g->img, sizeof(char *) * (si + 1)); for (long k = g->nimg; k <= si; k++) g->img[k] = NULL; g->nimg = (int)si + 1; }
    const char *res = "";
    JN *uj = jg(im, "uri"), *bvj = jg(im, "bufferView");
    if (uj && strncmp(jstr(uj), "data:", 5)) {   /* 바깥 그림 파일 — .mtl 의 map_Kd 처럼 (없으면 setModel 이 ⚠) */
        if (strstr(jstr(uj), "://")) rt_sys("⚠ 모델 '%s' 의 그림이 인터넷 주소입니다 — 기본 색으로 그립니다", g->path);
        else { char *u = pctDec(jstr(uj)), *f = pathJoin(g->path, u); res = jb_in(f); free(u); free(f); }
    } else {
        const unsigned char *b = NULL; size_t n = 0; unsigned char *own = NULL;
        if (uj) { b = gUri(g, jstr(uj), &n, &own, "그림"); if (g->bad) { g->bad = 0; b = NULL; } }   /* 그림이 틀려도 모델은 씀 */
        else if (bvj) { size_t st; if (gView(g, jint(bvj, -1), &b, &n, &st)) { own = jb_alloc(n ? n : 1); memcpy(own, b, n); b = own; } else { g->bad = 0; b = NULL; } }
        int w, h, c;
        if (b && n && n < 0x7fffffff && stbi_info_from_memory(b, (int)n, &w, &h, &c)) {
            char *vp = jb_fmt("%s#image%ld.%s", g->path, si, b[0] == 0x89 ? "png" : "jpg");
            proj_put(vp, b, n); res = jb_in(vp); free(vp); own = NULL;   /* 메모리 안의 파일이 가짐 */
        } else rt_sys("⚠ 모델 '%s' 안의 그림 %ld 을(를) 읽지 못했습니다 (png · jpg 만) — 기본 색으로 그립니다", g->path, si);
        free(own);
    }
    g->img[si] = res; return res[0] ? res : NULL;
}
static double lin2s(double c) { c = fmax(0, fmin(1, c)); return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1 / 2.4) - 0.055; }   /* glTF 색은 선형 → 화면 (sRGB) */
static int gMatPart(GL *g, MB *b, long mi, int *tc) {
    JN *mat = ji(jg(g->root, "materials"), mi), *pbr = jg(mat, "pbrMetallicRoughness"), *fac = jg(pbr, "baseColorFactor"), *tex = jg(pbr, "baseColorTexture");
    JN *sg = jg(jg(mat, "extensions"), "KHR_materials_pbrSpecularGlossiness");
    if (!pbr && sg) { fac = jg(sg, "diffuseFactor"); tex = jg(sg, "diffuseTexture"); }
    char hx[8]; hex3(lin2s(jnum(ji(fac, 0), 1)), lin2s(jnum(ji(fac, 1), 1)), lin2s(jnum(ji(fac, 2), 1)), hx);
    int P = mbPart(b, hx); *tc = 0;
    if (tex) { *tc = (int)jint(jg(tex, "texCoord"), 0); if (*tc > 7) *tc = 0; const char *tp = gImage(g, jint(jg(tex, "index"), -1)); if (tp) b->m->p[P].texPath = tp; }
    {   /* 재질 값 · 그림 (opx.setHDR · setQuality 가 켜졌거나 opx.setMaterialMap 을 부르면 씀) */
        JN *mr = jg(pbr, "metallicRoughnessTexture"), *nt = jg(mat, "normalTexture"), *ot = jg(mat, "occlusionTexture"), *et = jg(mat, "emissiveTexture"), *ef = jg(mat, "emissiveFactor");
        if (pbr || nt || ot || et || ef) {
            PbMat *q = jb_calloc(sizeof *q); q->m = (float)jnum(jg(pbr, "metallicFactor"), pbr ? 1 : 0); q->r = (float)jnum(jg(pbr, "roughnessFactor"), 1); q->ns = (float)jnum(jg(nt, "scale"), 1);
            double es = jnum(jg(jg(jg(mat, "extensions"), "KHR_materials_emissive_strength"), "emissiveStrength"), 1); for (int k = 0; k < 3; k++) q->em[k] = (float)(jnum(ji(ef, k), 0) * es);
            #define GMT(n) ((n) && jint(jg((n), "texCoord"), 0) == *tc ? gImage(g, jint(jg((n), "index"), -1)) : NULL)   /* 바탕 그림과 다른 uv 를 쓰는 그림은 건너뜀 */
            q->mr = GMT(mr); q->nor = GMT(nt); q->ao = GMT(ot); q->emt = GMT(et);
            #undef GMT
            b->m->p[P].pm = q; } }
    return P;
}
#include "oje/a01_anim.c"
typedef struct { int *part, *tc, nmat, defPart; } GMat;
static int gPrim(GL *g, MB *b, JN *pr, const double *M, GMat *mt) {
    long mode = jint(jg(pr, "mode"), 4); if (mode < 4 || mode > 6) return 1;   /* 점 · 선은 건너뜀 */
    JN *at = jg(pr, "attributes"), *pj = jg(at, "POSITION"); if (!pj) return 1;
    if (jg(jg(pr, "extensions"), "KHR_draco_mesh_compression")) return gErr(g, "Draco 로 압축된 메쉬는 읽지 않습니다 (압축 없이 내보내세요)");
    long mi = jint(jg(pr, "material"), -1), part, tc = 0;
    if (mi >= 0 && mi < mt->nmat) { if (mt->part[mi] < 0) { int t; mt->part[mi] = gMatPart(g, b, mi, &t); mt->tc[mi] = t; } part = mt->part[mi]; tc = mt->tc[mi]; }
    else { if (mt->defPart < 0) mt->defPart = mbPart(b, "#ffffff"); part = mt->defPart; }
    long nv, nt = 0, ni; double *P = gAcc(g, jint(pj, -1), 3, &nv), *T = NULL, *I = NULL; if (!P) return 0;
    for (long i = 0; i < nv * 3; i++) if (!isfinite(P[i])) { free(P); return gErr(g, "꼭짓점 좌표가 수가 아닙니다 (NaN · 무한)"); }
    if (b->m->nv + nv > M3_MAXV) { free(P); return gErr(g, "꼭짓점이 너무 많습니다 (한도 %d)", M3_MAXV); }
    char tn[24]; snprintf(tn, sizeof tn, "TEXCOORD_%ld", tc); JN *tj = jg(at, tn);
    if (tj) { T = gAcc(g, jint(tj, -1), 2, &nt); if (!T) { free(P); return 0; } if (nt < nv) { free(T); T = NULL; } else for (long i = 0; i < nv * 2; i++) if (!isfinite(T[i])) T[i] = 0; }
    double *NR = NULL; if (jg(at, "NORMAL")) { long nn; NR = gAcc(g, jint(jg(at, "NORMAL"), -1), 3, &nn); if (!NR) { free(P); free(T); return 0; } if (nn < nv) { free(NR); NR = NULL; } }
    static const double ID_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (g->sk && g->cn >= 0) { int sk = g->cs >= 0 && jg(at, "JOINTS_0") && jg(at, "WEIGHTS_0") ? g->cs : -1; double dt = M[0] * (M[5] * M[10] - M[9] * M[6]) - M[4] * (M[1] * M[10] - M[9] * M[2]) + M[8] * (M[1] * M[6] - M[5] * M[2]);
        if (!skPrim(g, at, P, NR, nv, b->m->nv, g->cn, sk, dt)) { free(P); free(T); free(NR); return 0; } if (sk >= 0) M = ID_; }   /* 스킨 메쉬는 마디 변환을 쓰지 않음 (glTF 규칙) */
    double NM[9] = {M[5] * M[10] - M[6] * M[9], M[6] * M[8] - M[4] * M[10], M[4] * M[9] - M[5] * M[8], M[2] * M[9] - M[1] * M[10], M[0] * M[10] - M[2] * M[8], M[1] * M[8] - M[0] * M[9], M[1] * M[6] - M[2] * M[5], M[2] * M[4] - M[0] * M[6], M[0] * M[5] - M[1] * M[4]};   /* 법선 = 역전치 (여인수) */
    JN *ij = jg(pr, "indices");
    if (ij) {
        I = gAcc(g, jint(ij, -1), 1, &ni); if (!I) { free(P); free(T); free(NR); return 0; }
        for (long k = 0; k < ni; k++) if (!(I[k] >= 0 && I[k] < nv && I[k] == floor(I[k]))) { double bad = I[k]; free(P); free(T); free(I); free(NR); return gErr(g, "면의 꼭짓점 번호 %.0f 이(가) 범위 밖입니다 (꼭짓점 %ld 개)", bad, nv); }
    } else ni = nv;
    long ntri = mode == 4 ? ni / 3 : ni >= 3 ? ni - 2 : 0;
    if (mbTris(b) + ntri > M3_MAXT) { free(P); free(T); free(I); free(NR); return gErr(g, "삼각형이 너무 많습니다 (한도 %d)", M3_MAXT); }
    int base = b->m->nv;
    for (long i = 0; i < nv; i++) { const double *p = P + i * 3; mbV(b, M[0] * p[0] + M[4] * p[1] + M[8] * p[2] + M[12], M[1] * p[0] + M[5] * p[1] + M[9] * p[2] + M[13], M[2] * p[0] + M[6] * p[1] + M[10] * p[2] + M[14]); }
    double det = M[0] * (M[5] * M[10] - M[9] * M[6]) - M[4] * (M[1] * M[10] - M[9] * M[2]) + M[8] * (M[1] * M[6] - M[5] * M[2]);
    for (long k = 0; k < ntri; k++) {
        long q[3], v[3];
        if (mode == 4) { q[0] = k * 3; q[1] = k * 3 + 1; q[2] = k * 3 + 2; }
        else if (mode == 5) { q[0] = k + (k & 1); q[1] = k + 1 - (k & 1); q[2] = k + 2; }   /* 띠: 홀수 번째는 순서를 바꿔 같은 방향 */
        else { q[0] = 0; q[1] = k + 1; q[2] = k + 2; }   /* 부채 */
        for (int z = 0; z < 3; z++) v[z] = I ? (long)I[q[z]] : q[z];
        if (v[0] == v[1] || v[1] == v[2] || v[0] == v[2]) continue;   /* 띠를 잇는 퇴화 삼각형 */
        if (det < 0) { long s = v[1]; v[1] = v[2]; v[2] = s; }   /* 거울 변환이면 감는 방향을 되돌림 */
        float uv[6]; if (T) for (int z = 0; z < 3; z++) { uv[z * 2] = (float)T[v[z] * 2]; uv[z * 2 + 1] = (float)T[v[z] * 2 + 1]; }   /* glTF 의 UV 는 왼쪽 위가 0 (뒤집지 않음) */
        mbTri(b, (int)part, base + (int)v[0], base + (int)v[1], base + (int)v[2], T ? uv : NULL);
        if (NR || b->m->p[part].fnrm) { Part3 *pt = &b->m->p[part]; int n = pt->ntri; if (!pt->fnrm || (n & (n - 1)) == 0) { int z = 16; while (z < n + 1) z *= 2; float (*f)[9] = jb_calloc(sizeof(float) * 9 * z); if (pt->fnrm) memcpy(f, pt->fnrm, sizeof(float) * 9 * (n - 1)); free(pt->fnrm); pt->fnrm = f; }
            float *o = pt->fnrm[n - 1]; double sg = det < 0 ? -1 : 1; for (int z = 0; z < 3; z++) { static const double Z0[3]; const double *e = NR ? NR + v[z] * 3 : Z0; for (int c = 0; c < 3; c++) o[z * 3 + c] = (float)(sg * (NM[c] * e[0] + NM[3 + c] * e[1] + NM[6 + c] * e[2])); } }
    }
    free(P); free(T); free(I); free(NR); return 1;
}
static void mat4mul(const double *A, const double *B, double *O) { for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) { double s = 0; for (int k = 0; k < 4; k++) s += A[k * 4 + r] * B[c * 4 + k]; O[c * 4 + r] = s; } }
static int gNode(GL *g, MB *b, long ni, const double *PM, unsigned char *seen, int depth, GMat *mt) {
    JN *n = ji(jg(g->root, "nodes"), ni); if (!n || seen[ni] || depth > 64) return 1;   /* 고리 · 두 번 나오는 마디는 한 번만 */
    seen[ni] = 1;
    double L[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, W[16];
    JN *mj = jg(n, "matrix");
    if (jlen(mj) == 16) for (int k = 0; k < 16; k++) L[k] = jnum(mj->a[k], L[k]);   /* 열 우선 */
    else {   /* T · R (사원수 x y z w) · S */
        JN *tj = jg(n, "translation"), *rj = jg(n, "rotation"), *sj = jg(n, "scale");
        double t[3], s[3], q[4]; for (int k = 0; k < 3; k++) { t[k] = jnum(ji(tj, k), 0); s[k] = jnum(ji(sj, k), 1); } for (int k = 0; k < 4; k++) q[k] = jnum(ji(rj, k), k == 3);
        double ql = sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]); if (ql > 1e-12) for (int k = 0; k < 4; k++) q[k] /= ql; else { q[0] = q[1] = q[2] = 0; q[3] = 1; }
        double x = q[0], y = q[1], z = q[2], w = q[3];
        double R[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)}, {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)}, {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
        for (int c = 0; c < 3; c++) for (int r = 0; r < 3; r++) L[c * 4 + r] = R[r][c] * s[c];
        for (int k = 0; k < 3; k++) L[12 + k] = t[k];
    }
    mat4mul(PM, L, W);
    if (jg(n, "mesh")) {
        long mi = jint(jg(n, "mesh"), -1); JN *ms = ji(jg(g->root, "meshes"), mi), *pa = jg(ms, "primitives"); if (!ms) return gErr(g, "메쉬 %ld 이(가) 없습니다", mi);
        long sk = jint(jg(n, "skin"), -1); g->cn = (int)ni; g->cs = sk >= 0 && sk < jlen(jg(g->root, "skins")) ? (int)sk : -1;
        for (int k = 0; k < jlen(pa); k++) if (!gPrim(g, b, pa->a[k], W, mt)) return 0;
    }
    JN *ch = jg(n, "children");
    for (int k = 0; k < jlen(ch); k++) if (!gNode(g, b, jint(ch->a[k], -1), W, seen, depth + 1, mt)) return 0;
    return 1;
}
/* glTF 2.0 — .gltf (JSON + 바깥 .bin · 그림 · data: 주소) · .glb (한 파일 · 안에 든 그림)
 *   장면 (scene · 없으면 0번 · 장면이 없으면 부모 없는 마디 · 마디도 없으면 모든 메쉬) 의 메쉬에 마디 변환 (matrix · TRS) 을 곱해 한 모델로
 *   부분 = 재질마다 (baseColorFactor → 색 · baseColorTexture → 텍스쳐) · 삼각형 · 띠 · 부채 (점 · 선은 건너뜀) · 뼈 · 동작은 oje/a01_anim.c · 모프는 읽지 않음 (모양만) */
static Model3 *m3_load_gltf(const char *path, char *err, int en) {
    size_t n; const unsigned char *d = proj_bytes(path, &n);
    if (!d) { snprintf(err, en, "프로젝트에 '%s' 파일이 없습니다", path); return NULL; }
    const char *js = (const char *)d, *je = js + n; const unsigned char *bin = NULL; size_t binN = 0;
    if (n >= 12 && !memcmp(d, "glTF", 4)) {   /* glb: 머리 12 바이트 · 조각 (길이 · 종류 · 내용) — JSON 하나 + BIN 하나 */
        uint32_t ver = le32(d + 4), tot = le32(d + 8);
        if (ver != 2) { snprintf(err, en, "%s: glTF %u 판은 읽지 않습니다 (2.0 만)", path, ver); return NULL; }
        if (tot > n) { snprintf(err, en, "%s: glb 파일이 잘렸습니다", path); return NULL; }
        js = je = NULL;
        for (size_t off = 12; off + 8 <= tot; ) {
            uint32_t cl = le32(d + off), ty = le32(d + off + 4);
            if (cl > tot - off - 8) { snprintf(err, en, "%s: glb 조각의 길이가 파일 밖을 가리킵니다", path); return NULL; }
            if (ty == 0x4E4F534A && !js) { js = (const char *)d + off + 8; je = js + cl; }
            else if (ty == 0x004E4942 && !bin) { bin = d + off + 8; binN = cl; }
            off += 8 + (size_t)cl;
        }
        if (!js) { snprintf(err, en, "%s: glb 에 JSON 조각이 없습니다", path); return NULL; }
    }
    if (je - js >= 3 && !memcmp(js, "\xEF\xBB\xBF", 3)) js += 3;
    JP jp = {js, je, 0, 0}; JN *root = jpVal(&jp);
    if (!root || root->k != 'o') { jnFree(root); snprintf(err, en, "%s: glTF 의 JSON 을 읽지 못했습니다", path); return NULL; }
    const char *ver = jstr(jg(jg(root, "asset"), "version"));
    if (*ver && ver[0] != '2') { snprintf(err, en, "%s: glTF %.20s 판은 읽지 않습니다 (2.0 만)", path, ver); jnFree(root); return NULL; }
    GL g = {root, NULL, 0, path, err, en, 0, NULL, 0, NULL, -1, -1};
    JN *bufs = jg(root, "buffers"); g.nbuf = jlen(bufs); g.buf = jb_calloc(sizeof(GBuf) * (g.nbuf + 1));
    for (int i = 0; i < g.nbuf && !g.bad; i++) {
        JN *bj = bufs->a[i], *uj = jg(bj, "uri"); double bl = jnum(jg(bj, "byteLength"), -1); size_t k = 0; const unsigned char *p;
        if (uj) p = gUri(&g, jstr(uj), &k, &g.buf[i].own, "버퍼");
        else { p = bin; k = binN; if (!p) gErr(&g, "버퍼 %d 에 uri 가 없고 glb 의 BIN 조각도 없습니다", i); }
        if (g.bad) break;
        if (!(bl >= 0 && bl <= (double)k)) { gErr(&g, "버퍼 %d 의 byteLength (%.0f) 가 실제 크기 (%zu) 보다 큽니다", i, bl, k); break; }
        g.buf[i].b = p; g.buf[i].n = (size_t)bl;
    }
    MB b; Model3 *m = mbNew(path, &b); if (!g.bad) g.sk = skNew(&g);
    JN *nodes = jg(root, "nodes"); GMat mt = {NULL, NULL, jlen(jg(root, "materials")), -1};
    mt.part = jb_alloc(sizeof(int) * (mt.nmat + 1)); mt.tc = jb_alloc(sizeof(int) * (mt.nmat + 1)); for (int i = 0; i < mt.nmat; i++) mt.part[i] = -1;
    int nn = jlen(nodes); unsigned char *seen = jb_calloc(nn + 1);
    static const double ID[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (!g.bad) {
        JN *scs = jg(root, "scenes"), *sc = ji(scs, jint(jg(root, "scene"), 0)); if (!sc) sc = ji(scs, 0);
        JN *rn = jg(sc, "nodes");
        if (sc) { for (int k = 0; k < jlen(rn) && !g.bad; k++) gNode(&g, &b, jint(rn->a[k], -1), ID, seen, 0, &mt); }
        else if (nn) {   /* 장면이 없음: 부모 없는 마디 */
            unsigned char *child = jb_calloc(nn + 1);
            for (int i = 0; i < nn; i++) { JN *ch = jg(nodes->a[i], "children"); for (int k = 0; k < jlen(ch); k++) { long c = jint(ch->a[k], -1); if (c >= 0 && c < nn) child[c] = 1; } }
            for (int i = 0; i < nn && !g.bad; i++) if (!child[i]) gNode(&g, &b, i, ID, seen, 0, &mt);
            free(child);
        } else {   /* 마디도 없음: 모든 메쉬 */
            JN *ms = jg(root, "meshes");
            for (int i = 0; i < jlen(ms) && !g.bad; i++) { JN *pa = jg(ms->a[i], "primitives"); for (int k = 0; k < jlen(pa) && !g.bad; k++) gPrim(&g, &b, pa->a[k], ID, &mt); }
        }
    }
    skDone(&g, m);
    for (int i = 0; i < g.nbuf; i++) free(g.buf[i].own);
    free(g.buf); free(g.img); free(mt.part); free(mt.tc); free(seen); jnFree(root);
    if (!g.bad && (!m->nv || !mbTris(&b))) { snprintf(err, en, "'%s' 에 삼각형 메쉬가 없습니다", path); g.bad = 1; }
    if (g.bad) { m3Free(m, &b); return NULL; }
    free(b.capt); return m;
}

/* 꼭짓점 합치기 (STL 은 삼각형마다 꼭짓점 3 개를 따로 적음) — 좌표가 같으면 같은 꼭짓점 */
typedef struct { int *t; unsigned cap, n; } VH;
static unsigned vhHash(const double *p) { uint64_t h = 1469598103934665603ULL; for (int k = 0; k < 3; k++) { double v = p[k] + 0.0; uint64_t u; memcpy(&u, &v, 8); h = (h ^ u) * 1099511628211ULL; h ^= h >> 29; } return (unsigned)(h ^ h >> 32); }
static int vhGet(VH *h, MB *b, double x, double y, double z) {
    Model3 *m = b->m;
    if ((h->n + 1) * 2 > h->cap) {
        unsigned nc = h->cap ? h->cap * 2 : 1024; free(h->t); h->t = jb_alloc(sizeof(int) * nc); memset(h->t, 0xff, sizeof(int) * nc); h->cap = nc;
        for (int i = 0; i < m->nv; i++) { unsigned k = vhHash(m->v[i]) & (nc - 1); while (h->t[k] >= 0) k = (k + 1) & (nc - 1); h->t[k] = i; }
    }
    double p[3] = {x + 0.0, y + 0.0, z + 0.0}; unsigned k = vhHash(p) & (h->cap - 1);   /* + 0.0: -0 → 0 */
    while (h->t[k] >= 0) { const double *q = m->v[h->t[k]]; if (q[0] == p[0] && q[1] == p[1] && q[2] == p[2]) return h->t[k]; k = (k + 1) & (h->cap - 1); }
    h->n++; return h->t[k] = mbV(b, p[0], p[1], p[2]);
}
/* STL — 바이너리 (크기 = 84 + 50 × 삼각형 수 로 가림 · "solid" 로 시작해도) · 글자 (vertex · outer loop 마다 부채꼴) · 부분 하나 (흰색 · UV 없음) */
static Model3 *m3_load_stl(const char *path, char *err, int en) {
    size_t n; const unsigned char *d = proj_bytes(path, &n);
    if (!d) { snprintf(err, en, "프로젝트에 '%s' 파일이 없습니다", path); return NULL; }
    MB b; Model3 *m = mbNew(path, &b); int P = mbPart(&b, "#ffffff"); VH h = {0}; const char *why = NULL;
    if (n >= 84 && 84 + 50 * (uint64_t)le32(d + 80) == n) {
        uint32_t nt = le32(d + 80);
        if (nt > M3_MAXT) why = "삼각형이 너무 많습니다";
        for (uint32_t i = 0; i < nt && !why; i++) {
            const unsigned char *q = d + 84 + (size_t)i * 50 + 12; int v[3], ok = 1;
            for (int z = 0; z < 3 && ok; z++) { double x = lef32(q + z * 12), y = lef32(q + z * 12 + 4), w = lef32(q + z * 12 + 8); if (!isfinite(x) || !isfinite(y) || !isfinite(w)) ok = 0; else v[z] = vhGet(&h, &b, x, y, w); }
            if (ok && v[0] != v[1] && v[1] != v[2] && v[0] != v[2]) mbTri(&b, P, v[0], v[1], v[2], NULL);
        }
    } else {   /* 글자 STL (프로젝트 파일은 끝에 0 이 있음 · 0 에서 멈춤) */
        const char *s = (const char *)d, *e = s + n; int lv[64], nl = 0;
        while (s < e && *s && !why) {
            while (s < e && *s && isspace((unsigned char)*s)) s++;
            const char *w = s; while (s < e && *s && !isspace((unsigned char)*s)) s++;
            size_t L = (size_t)(s - w);
            if (wordIs(w, L, "vertex")) {
                double c[3]; for (int k = 0; k < 3 && !why; k++) { char *z; c[k] = strtod(s, &z); if (z == s || !isfinite(c[k])) why = "vertex 다음에 수 3 개가 필요합니다"; else s = z; }
                if (why) break;
                if (m->nv >= M3_MAXV) why = "꼭짓점이 너무 많습니다";
                else if (nl < 64) lv[nl++] = vhGet(&h, &b, c[0], c[1], c[2]);
            } else if (wordIs(w, L, "endloop") || wordIs(w, L, "endfacet")) {
                for (int k = 1; k + 1 < nl; k++) if (lv[0] != lv[k] && lv[k] != lv[k + 1] && lv[0] != lv[k + 1]) mbTri(&b, P, lv[0], lv[k], lv[k + 1], NULL);
                nl = 0;
                if (m->p[P].ntri > M3_MAXT) why = "삼각형이 너무 많습니다";
            }
        }
    }
    free(h.t);
    if (!why && (!m->nv || !m->p[P].ntri)) why = "삼각형이 없습니다 (STL 이 아니거나 비었습니다)";
    if (why) { snprintf(err, en, "%s: %s", path, why); m3Free(m, &b); return NULL; }
    free(b.capt); return m;
}

/* PLY — ascii · binary_little_endian · binary_big_endian · vertex (x y z · s t / u v · red green blue) · face (vertex_indices 목록 · 부채꼴 · texcoord 목록) · 다른 요소는 건너뜀
 *   부분 하나 — 꼭짓점 색이 있으면 그 평균이 부분 색 (부분은 색이 하나) · UV 는 .obj 처럼 위 = v 1 */
enum { PY_I8 = 1, PY_U8, PY_I16, PY_U16, PY_I32, PY_U32, PY_F32, PY_F64 };
static int plyType(const char *t) {
    static const char *N[][2] = {{"char","int8"},{"uchar","uint8"},{"short","int16"},{"ushort","uint16"},{"int","int32"},{"uint","uint32"},{"float","float32"},{"double","float64"}};
    for (int i = 0; i < 8; i++) if (!strcmp(t, N[i][0]) || !strcmp(t, N[i][1])) return i + 1;
    return 0;
}
static const int PY_SZ[] = {0, 1, 1, 2, 2, 4, 4, 4, 8};
typedef struct { const unsigned char *p, *e; int fmt; } PR;   /* fmt 0 = ascii · 1 = 리틀 · 2 = 빅 엔디언 */
static int plyRd(PR *r, int t, double *out) {
    if (!r->fmt) {
        while (r->p < r->e && isspace(*r->p)) r->p++;
        char nb[64]; int L = 0; while (r->p < r->e && L < 63 && *r->p && !isspace(*r->p)) nb[L++] = (char)*r->p++;
        nb[L] = 0; char *z; *out = strtod(nb, &z); return L && !*z && isfinite(*out);
    }
    int sz = PY_SZ[t]; if (r->e - r->p < sz) return 0;
    unsigned char q[8]; for (int i = 0; i < sz; i++) q[i] = r->p[r->fmt == 2 ? sz - 1 - i : i]; r->p += sz;
    switch (t) {
        case PY_I8: *out = (signed char)q[0]; break; case PY_U8: *out = q[0]; break;
        case PY_I16: *out = (short)(q[0] | q[1] << 8); break; case PY_U16: *out = q[0] | q[1] << 8; break;
        case PY_I32: *out = (int32_t)le32(q); break; case PY_U32: *out = le32(q); break;
        case PY_F32: *out = lef32(q); break;
        default: { uint64_t u = 0; for (int i = 7; i >= 0; i--) u = u << 8 | q[i]; double v; memcpy(&v, &u, 8); *out = v; break; }
    }
    return isfinite(*out);
}
typedef struct { char name[32]; int t, lt; } PProp;   /* lt = 목록의 개수 형식 (0 = 목록 아님) */
typedef struct { char name[32]; long cnt; int np; PProp p[32]; } PElem;
static Model3 *m3_load_ply(const char *path, char *err, int en) {
    size_t n; const unsigned char *d = proj_bytes(path, &n);
    if (!d) { snprintf(err, en, "프로젝트에 '%s' 파일이 없습니다", path); return NULL; }
    if (n < 4 || memcmp(d, "ply", 3) || (d[3] != '\n' && d[3] != '\r')) { snprintf(err, en, "%s: PLY 파일이 아닙니다 (첫 줄이 ply 여야 합니다)", path); return NULL; }
    static PElem el[16]; int ne = 0, fmt = -1; const unsigned char *s = d, *e = d + n, *body = NULL; const char *why = NULL;
    while (s < e && !why) {   /* 머리 (줄마다 · end_header 까지) */
        const unsigned char *le = memchr(s, '\n', (size_t)(e - s)); if (!le) le = e;
        char line[256]; size_t L = (size_t)(le - s); if (L >= sizeof line) L = sizeof line - 1; memcpy(line, s, L); line[L] = 0; if (L && line[L - 1] == '\r') line[--L] = 0;
        s = le < e ? le + 1 : e;
        char a[64] = "", b2[64] = "", c[64] = "", d2[64] = "", e2[64] = ""; int k = sscanf(line, "%63s %63s %63s %63s %63s", a, b2, c, d2, e2);
        if (!strcmp(a, "end_header")) { body = s; break; }
        if (!strcmp(a, "format")) fmt = !strcmp(b2, "ascii") ? 0 : !strcmp(b2, "binary_little_endian") ? 1 : !strcmp(b2, "binary_big_endian") ? 2 : -2;
        else if (!strcmp(a, "element") && k >= 3) {
            char *z; double cnt = strtod(c, &z);
            if (ne == 16) why = "요소가 너무 많습니다";
            else if (*z || !(cnt >= 0 && cnt <= M3_MAXT)) why = "요소의 개수가 올바르지 않거나 너무 큽니다";
            else { PElem *E = &el[ne++]; memset(E, 0, sizeof *E); snprintf(E->name, sizeof E->name, "%s", b2); E->cnt = (long)cnt; }
        } else if (!strcmp(a, "property") && ne) {
            PElem *E = &el[ne - 1]; if (E->np == 32) { why = "속성이 너무 많습니다"; break; }
            PProp *p = &E->p[E->np++];
            if (!strcmp(b2, "list")) { p->lt = plyType(c); p->t = plyType(d2); snprintf(p->name, sizeof p->name, "%s", e2); if (!p->lt || p->lt >= PY_F32 || !p->t) why = "목록 속성의 형식이 올바르지 않습니다"; }
            else { p->t = plyType(b2); snprintf(p->name, sizeof p->name, "%s", c); if (!p->t) why = "속성 형식을 모릅니다"; }
        }
    }
    if (!why && !body) why = "머리에 end_header 가 없습니다";
    if (!why && fmt < 0) why = "형식 (format ascii · binary_little_endian · binary_big_endian) 이 없거나 모릅니다";
    if (why) { snprintf(err, en, "%s: PLY %s", path, why); return NULL; }
    MB b; Model3 *m = mbNew(path, &b); int P = mbPart(&b, "#ffffff");
    double (*vuv)[2] = NULL; int hasUV = 0; long nCol = 0; double cs[3] = {0, 0, 0};
    int *fi = NULL, *fn = NULL; float *ft = NULL; unsigned char *fT = NULL; long nfi = 0, cfi = 0, nf = 0, cf = 0;   /* 면: 꼭짓점 번호를 이어 붙임 (fn = 면마다 개수) · ft = 번호마다 UV 2 개 (texcoord) · fT = 그 면에 UV 가 있음 */
    static float tcb[2048];
    PR r = {body, e, fmt};
    for (int ei = 0; ei < ne && !why; ei++) {
        PElem *E = &el[ei]; int isV = !strcmp(E->name, "vertex"), isF = !strcmp(E->name, "face");
        int ix = -1, iy = -1, iz = -1, iu = -1, iv = -1, ic[3] = {-1, -1, -1}, ivi = -1, itc = -1;
        for (int k = 0; k < E->np; k++) {
            const char *nm = E->p[k].name; int li = E->p[k].lt != 0;
            if (isV && !li) {
                if (!strcmp(nm, "x")) ix = k; else if (!strcmp(nm, "y")) iy = k; else if (!strcmp(nm, "z")) iz = k;
                else if (!strcmp(nm, "s") || !strcmp(nm, "u") || !strcmp(nm, "texture_u") || !strcmp(nm, "texture_s")) iu = k;
                else if (!strcmp(nm, "t") || !strcmp(nm, "v") || !strcmp(nm, "texture_v") || !strcmp(nm, "texture_t")) iv = k;
                else if (!strcmp(nm, "red") || !strcmp(nm, "diffuse_red")) ic[0] = k;
                else if (!strcmp(nm, "green") || !strcmp(nm, "diffuse_green")) ic[1] = k;
                else if (!strcmp(nm, "blue") || !strcmp(nm, "diffuse_blue")) ic[2] = k;
            }
            if (isF && li) { if (!strcmp(nm, "vertex_indices") || !strcmp(nm, "vertex_index")) ivi = k; else if (!strcmp(nm, "texcoord")) itc = k; }
        }
        int col = ic[0] >= 0 && ic[1] >= 0 && ic[2] >= 0;
        if (isF && itc >= 0 && cfi && !ft) ft = jb_calloc(sizeof(float) * 2 * cfi);
        if (isV) {
            if (ix < 0 || iy < 0 || iz < 0) { why = "vertex 에 x · y · z 가 없습니다"; break; }
            if (m->nv || E->cnt > M3_MAXV) { why = "vertex 요소가 둘이거나 너무 큽니다"; break; }
            hasUV = iu >= 0 && iv >= 0; if (hasUV) vuv = jb_alloc(sizeof(double) * 2 * (E->cnt + 1));
        }
        for (long i = 0; i < E->cnt && !why; i++) {
            double val[32] = {0}; int ntc = 0;
            for (int k = 0; k < E->np && !why; k++) {
                PProp *p = &E->p[k];
                if (!p->lt) { if (!plyRd(&r, p->t, &val[k])) why = "내용이 머리와 맞지 않거나 잘렸습니다"; continue; }
                double cn; if (!plyRd(&r, p->lt, &cn) || cn < 0 || cn > 1024 || cn != floor(cn)) { why = "목록의 개수가 올바르지 않습니다 (0 ~ 1024)"; break; }
                int c = (int)cn; val[k] = c;
                if (isF && k == ivi) {
                    if (nfi + c > cfi) { cfi = (nfi + c) * 2 + 64; if (cfi > (long)M3_MAXT * 2) { why = "면이 너무 많습니다"; break; } fi = jb_realloc(fi, sizeof(int) * cfi); if (itc >= 0 || ft) ft = jb_realloc(ft, sizeof(float) * 2 * cfi); }
                    for (int q = 0; q < c && !why; q++) { double x; if (!plyRd(&r, p->t, &x) || x < 0 || x != floor(x) || x >= M3_MAXV) why = "면의 꼭짓점 번호가 올바르지 않습니다"; else fi[nfi + q] = (int)x; }
                } else for (int q = 0; q < c && !why; q++) {
                    double x; if (!plyRd(&r, p->t, &x)) why = "내용이 머리와 맞지 않거나 잘렸습니다";
                    else if (isF && k == itc && q < 2048) { tcb[q] = (float)x; ntc = q + 1; }
                }
            }
            if (why) break;
            if (isV) {
                mbV(&b, val[ix], val[iy], val[iz]);
                if (hasUV) { vuv[i][0] = val[iu]; vuv[i][1] = 1 - val[iv]; }
                if (col) { for (int z = 0; z < 3; z++) cs[z] += E->p[ic[z]].t >= PY_F32 ? val[ic[z]] : val[ic[z]] / 255.0; nCol++; }
            } else if (isF && ivi >= 0) {
                int c = (int)val[ivi];
                if (nf == cf) { cf = cf ? cf * 2 : 256; fn = jb_realloc(fn, sizeof(int) * cf); fT = jb_realloc(fT, cf); }
                fn[nf] = c; fT[nf] = itc >= 0 && ntc == c * 2;
                if (fT[nf]) for (int q = 0; q < c; q++) { ft[(nfi + q) * 2] = tcb[q * 2]; ft[(nfi + q) * 2 + 1] = 1 - tcb[q * 2 + 1]; }
                nfi += c; nf++;
            }
        }
    }
    long o = 0;
    for (long f = 0; f < nf && !why; o += fn[f], f++) {
        int c = fn[f];
        for (int k = 0; k < c; k++) if (fi[o + k] >= m->nv) { snprintf(err, en, "%s: 면 %ld 의 꼭짓점 번호 %d 이(가) 없습니다 (꼭짓점 %d 개)", path, f, fi[o + k], m->nv); why = ""; break; }
        for (int k = 1; k + 1 < c && !why; k++) {
            int q[3] = {0, k, k + 1}, v[3] = {fi[o], fi[o + k], fi[o + k + 1]}; if (v[0] == v[1] || v[1] == v[2] || v[0] == v[2]) continue;
            float uv[6]; int has = fT[f] || hasUV;
            for (int z = 0; z < 3 && has; z++) { if (fT[f]) { uv[z * 2] = ft[(o + q[z]) * 2]; uv[z * 2 + 1] = ft[(o + q[z]) * 2 + 1]; } else { uv[z * 2] = (float)vuv[v[z]][0]; uv[z * 2 + 1] = (float)vuv[v[z]][1]; } }
            mbTri(&b, P, v[0], v[1], v[2], has ? uv : NULL);
        }
        if (m->p[P].ntri > M3_MAXT) why = "삼각형이 너무 많습니다";
    }
    free(vuv); free(fi); free(ft); free(fn); free(fT);
    if (!why && (!m->nv || !m->p[P].ntri)) why = "면이 없습니다 (vertex · face 가 필요합니다)";
    if (why) { if (*why) snprintf(err, en, "%s: PLY %s", path, why); m3Free(m, &b); return NULL; }
    if (nCol) hex3(cs[0] / nCol, cs[1] / nCol, cs[2] / nCol, m->p[P].color);
    free(b.capt); return m;
}
/* 확장자로 고름 — obj · gltf · glb · stl · ply (jb_is_obj 와 같은 목록) */
Model3 *m3_load(const char *path, char *err, int en) {
    const char *x = strrchr(path, '.'); char e[8] = "";
    if (x) for (int i = 0; i < 7 && x[1 + i]; i++) { e[i] = (char)tolower((unsigned char)x[1 + i]); e[i + 1] = 0; }
    { extern char *proj_lie(const char *); char *lie = proj_lie(path); if (lie) { snprintf(err, en, "%s", lie); free(lie); return NULL; } }
    if (!strcmp(e, "gltf") || !strcmp(e, "glb")) return m3_load_gltf(path, err, en);
    if (!strcmp(e, "stl")) return m3_load_stl(path, err, en);
    if (!strcmp(e, "ply")) return m3_load_ply(path, err, en);
    return m3_load_obj(path, err, en);
}
/* 등치면 (Fluwery 액체 표면 · 0.9.3c) — 격자 f (nx × ny × nz 점 · x 가 가장 빠름 · 점 사이 cs · 첫 점 org) 에서 iso 보다 큰 쪽이 안
 *   칸마다 0–7 대각선을 같이 쓰는 사면체 6 개로 나눠 (marching tetrahedra · 표가 필요 없고 이웃 칸과 틈이 없음) 삼각형을 out 에 (꼭짓점 셋씩 · 밖에서 볼 때 시계 반대)
 *   돌려주는 값 = 삼각형 수 (maxTri 에서 멈춤) */
static void isoV(const double *p, const double *q, double a, double b, double iso, double *o) { double t = fabs(b - a) > 1e-12 ? (iso - a) / (b - a) : 0.5; if (t < 0) t = 0; if (t > 1) t = 1; for (int k = 0; k < 3; k++) o[k] = p[k] + (q[k] - p[k]) * t; }
static int isoTri(double (*out)[3], int n, int maxTri, const double *a, const double *b, const double *c, const double *in) {
    if (n >= maxTri) return n;
    double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, nr[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    const double *d = in;   /* 안쪽 방향 = 밖 꼭짓점 가운데 → 안 꼭짓점 가운데 (예전: 안 꼭짓점 가운데 − 삼각형 가운데 — 비틀린 사각형의 반쪽은 가끔 거꾸로 → 기본 그리기에서 뒷면으로 빠져 구멍) */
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
            for (int k = 0; k < no; k++) for (int q = 0; q < 3; q++) in[q] -= P[O[k]][q] / no;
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

/* ---------- 부드러운 모델링 — shapes.h (ModelList 미리보기와 같은 코드) ---------- */
#include "shapes.h"
/* 다각형 메쉬 → 모델 (면 = 부채꼴 삼각형 · 부분 = 면의 부분 번호 · 모서리 법선 = 부드러운 음영용) — pm 은 모델이 가짐 (세분화의 바탕) */
static Model3 *m3FromPM(ShPM *pm, const char *name) {
    MB b; Model3 *m = mbNew(name, &b);
    for (int i = 0; i < pm->nv; i++) mbV(&b, pm->v[i][0], pm->v[i][1], pm->v[i][2]);
    int np = pm->np > 0 ? pm->np : 1; for (int k = 0; k < np; k++) mbPart(&b, NULL);
    int nt = shTriCount(pm); float (*cn)[9] = jb_alloc(sizeof(float) * 9 * (nt ? nt : 1)); shCornerNormals(pm, cn, SH_CREASE);
    int t = 0, *cnt = jb_calloc(sizeof(int) * np);
    for (int f = 0; f < pm->nf; f++) {
        int a = pm->fo[f], e = pm->fo[f + 1], P = pm->fp[f] < np ? pm->fp[f] : 0;
        for (int k = a + 1; k + 1 < e; k++) {
            float uv[6] = {pm->uv[a][0], pm->uv[a][1], pm->uv[k][0], pm->uv[k][1], pm->uv[k + 1][0], pm->uv[k + 1][1]};
            mbTri(&b, P, pm->fc[a], pm->fc[k], pm->fc[k + 1], uv);
            Part3 *p = &m->p[P]; if (cnt[P] < b.capt[P]) { cnt[P] = b.capt[P]; p->nrm = jb_realloc(p->nrm, sizeof(float) * 9 * cnt[P]); }
            memcpy(p->nrm[p->ntri - 1], cn[t], sizeof(float) * 9); t++;
        }
    }
    free(cn); free(cnt); free(b.capt);
    ShPM *keep = jb_alloc(sizeof(ShPM)); *keep = *pm; m->src = keep;   /* pm 의 메모리를 넘겨받음 */
    return m;
}
/* 도형 이름 → 모양 (prm = 값 · 빠진 값은 기본) */
Model3 *m3_shape(const char *kind, const double *prm, int np, char *err, int en) {
    double p[4]; for (int i = 0; i < 4; i++) p[i] = i < np ? prm[i] : NAN;
    #define PI_(i, d) (isfinite(p[i]) ? (int)p[i] : (d))
    #define PD_(i, d) (isfinite(p[i]) ? p[i] : (d))
    ShPM pm; shInit(&pm); const char *k = kind;
    if (!strcmp(k, "cylinder")) shCylinder(&pm, PI_(0, 24));
    else if (!strcmp(k, "cone")) shCone(&pm, PI_(0, 24));
    else if (!strcmp(k, "pyramid")) shPyramid(&pm, PI_(0, 4));
    else if (!strcmp(k, "capsule")) shCapsule(&pm, PI_(0, 12), PD_(1, 0.5));
    else if (!strcmp(k, "torus")) shTorus(&pm, PI_(0, 24), PI_(1, 12), PD_(2, 0.4));
    else if (!strcmp(k, "hemisphere")) shHemisphere(&pm, PI_(0, 12));
    else if (!strcmp(k, "wedge")) shWedge(&pm);
    else if (!strcmp(k, "icosphere")) shIcosphere(&pm, PI_(0, 2));
    else if (!strcmp(k, "stairs")) shStairs(&pm, PI_(0, 5));
    else if (!strcmp(k, "tube")) shTube(&pm, PI_(0, 24), PD_(1, 0.25));
    else if (!strcmp(k, "arch")) shArch(&pm, PI_(0, 16), PD_(1, 0.3));
    else if (!strcmp(k, "roundbox")) shRoundBox(&pm, PD_(0, 0.12), PI_(1, 3));
    else { shFree(&pm); snprintf(err, en, "'%s' 은(는) 없는 도형입니다 (cylinder · cone · pyramid · capsule · torus · hemisphere · wedge · icosphere · stairs · tube · arch · roundbox)", kind); return NULL; }
    #undef PI_
    #undef PD_
    Model3 *m = m3FromPM(&pm, "shape"); m->shape = jb_in(kind); for (int i = 0; i < 4; i++) m->prm[i] = p[i];
    return m;
}
Model3 *m3_lathe(const double (*pr)[2], int n, int seg) { ShPM pm; shInit(&pm); shLathe(&pm, pr, n, seg); return m3FromPM(&pm, "lathe"); }
Model3 *m3_extrude(const double (*P)[2], int np, const int *lo, const int *ln, int nl, double d) { ShPM pm; shInit(&pm); shExtrude(&pm, P, np, lo, ln, nl, d); return m3FromPM(&pm, "extrude"); }
/* 3D 글자: 글자 가림 (W × H · 아래로 y) 의 0.5 경계를 marching squares 로 고리로 이어 · 바깥 고리마다 안의 구멍과 함께 돌출 · sc = 화소 → 세계 · d = 두께 */
static double t3dSeg(const double *a, const double *b, const double *p) { double dx = b[0] - a[0], dy = b[1] - a[1], L = dx * dx + dy * dy, t = L > 0 ? ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / L : 0; t = t < 0 ? 0 : t > 1 ? 1 : t; double ex = a[0] + t * dx - p[0], ey = a[1] + t * dy - p[1]; return ex * ex + ey * ey; }
static void t3dDP(const double (*P)[2], int i0, int i1, double tol2, char *keep) {   /* Douglas-Peucker */
    if (i1 <= i0 + 1) return; double best = -1; int bi = -1; for (int i = i0 + 1; i < i1; i++) { double e = t3dSeg(P[i0], P[i1], P[i]); if (e > best) { best = e; bi = i; } }
    if (best > tol2) { keep[bi] = 1; t3dDP(P, i0, bi, tol2, keep); t3dDP(P, bi, i1, tol2, keep); }
}
static int t3dIn(const double (*P)[2], int lo, int n, double x, double y) { int c = 0; for (int i = 0, j = n - 1; i < n; j = i++) { const double *a = P[lo + i], *b = P[lo + j]; if ((a[1] > y) != (b[1] > y) && x < (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) + a[0]) c = !c; } return c; }
Model3 *m3_text3d(const float *m0, int W0, int H0, double sc, double d) {
    int W = W0 + 2, H = H0 + 2; float *m = (float *)calloc((size_t)W * H, sizeof(float)); for (int y = 0; y < H0; y++) memcpy(m + (size_t)(y + 1) * W + 1, m0 + (size_t)y * W0, sizeof(float) * W0);
    size_t NK = (size_t)W * H * 2; int *nx = (int *)malloc(sizeof(int) * NK); for (size_t k = 0; k < NK; k++) nx[k] = -1;
    const float th = 0.5f;
#define HK(x, y) (((y) * W + (x)) * 2)
#define VK(x, y) (((y) * W + (x)) * 2 + 1)
    for (int y = 0; y < H - 1; y++) for (int x = 0; x < W - 1; x++) {
        float a = m[y * W + x], b = m[y * W + x + 1], c = m[(y + 1) * W + x + 1], dd = m[(y + 1) * W + x];
        int cs = (a >= th) | (b >= th) << 1 | (c >= th) << 2 | (dd >= th) << 3; if (cs == 0 || cs == 15) continue;
        int T = HK(x, y), B = HK(x, y + 1), L = VK(x, y), R = VK(x + 1, y), ctr = (a + b + c + dd) / 4 >= th;
        switch (cs) { case 1: nx[L] = T; break; case 2: nx[T] = R; break; case 4: nx[R] = B; break; case 8: nx[B] = L; break;
            case 3: nx[L] = R; break; case 6: nx[T] = B; break; case 12: nx[R] = L; break; case 9: nx[B] = T; break;
            case 7: nx[L] = B; break; case 11: nx[B] = R; break; case 13: nx[R] = T; break; case 14: nx[T] = L; break;
            case 5: if (ctr) { nx[R] = T; nx[L] = B; } else { nx[L] = T; nx[R] = B; } break;
            case 10: if (ctr) { nx[T] = L; nx[B] = R; } else { nx[T] = R; nx[B] = L; } break; }
    }
    double (*P)[2] = NULL; int np = 0, cp = 0, *lo = NULL, *ln = NULL, nr = 0, cr = 0; double (*Q)[2] = NULL; int cq = 0;
    for (size_t k0 = 0; k0 < NK; k0++) { if (nx[k0] < 0) continue; int nq = 0; size_t k = k0;
        while (nx[k] >= 0) { int e = (int)(k >> 1), x = e % W, y = e / W, v = k & 1; double px, py; float p0 = m[y * W + x], p1 = v ? m[(y + 1) * W + x] : m[y * W + x + 1]; double t = p1 != p0 ? (th - p0) / (p1 - p0) : 0.5;
            if (v) { px = x; py = y + t; } else { px = x + t; py = y; }
            if (nq == cq) { cq = cq ? cq * 2 : 256; Q = realloc(Q, sizeof *Q * cq); } Q[nq][0] = (px - 1 - W0 / 2.0) * sc; Q[nq][1] = -(py - 1 - H0 / 2.0) * sc; nq++;
            int nn = nx[k]; nx[k] = -1; k = (size_t)nn; }
        if (nq < 3) continue;
        char *keep = (char *)calloc(nq + 1, 1); keep[0] = 1; int mid = nq / 2; keep[mid] = 1;
        double (*R2)[2] = malloc(sizeof *R2 * (nq + 1)); memcpy(R2, Q, sizeof *Q * nq); R2[nq][0] = Q[0][0]; R2[nq][1] = Q[0][1]; keep[nq] = 1;
        double tol = 0.35 * sc; t3dDP((const double (*)[2])R2, 0, mid, tol * tol, keep); t3dDP((const double (*)[2])R2, mid, nq, tol * tol, keep);
        int kept = 0; for (int i = 0; i < nq; i++) kept += keep[i];
        if (kept >= 3) { if (nr == cr) { cr = cr ? cr * 2 : 32; lo = realloc(lo, sizeof(int) * cr); ln = realloc(ln, sizeof(int) * cr); } lo[nr] = np; ln[nr] = kept; nr++;
            for (int i = 0; i < nq; i++) if (keep[i]) { if (np == cp) { cp = cp ? cp * 2 : 512; P = realloc(P, sizeof *P * cp); } P[np][0] = R2[i][0]; P[np][1] = R2[i][1]; np++; } }
        free(keep); free(R2); }
#undef HK
#undef VK
    free(Q); free(nx); free(m);
    ShPM pm; shInit(&pm);
    if (nr) { double *ar = (double *)malloc(sizeof(double) * nr); double sgn = 0;
        for (int r = 0; r < nr; r++) { double a = 0; for (int i = 0, j = ln[r] - 1; i < ln[r]; j = i++) a += P[lo[r] + j][0] * P[lo[r] + i][1] - P[lo[r] + i][0] * P[lo[r] + j][1]; ar[r] = a / 2; if (fabs(ar[r]) > fabs(sgn)) sgn = ar[r]; }   /* 가장 큰 고리 = 바깥 → 그 부호가 바깥 */
        int *own = (int *)malloc(sizeof(int) * nr);
        for (int r = 0; r < nr; r++) { own[r] = -1; if ((ar[r] > 0) == (sgn > 0)) continue; double best = 1e300;
            for (int o = 0; o < nr; o++) if ((ar[o] > 0) == (sgn > 0) && fabs(ar[o]) < best && fabs(ar[o]) > fabs(ar[r]) && t3dIn((const double (*)[2])P, lo[o], ln[o], P[lo[r]][0], P[lo[r]][1])) { best = fabs(ar[o]); own[r] = o; } }
        int *L2 = (int *)malloc(sizeof(int) * nr), *N2 = (int *)malloc(sizeof(int) * nr);
        double (*G)[2] = malloc(sizeof *G * (np + 1));   /* 바깥 고리 하나 + 그 구멍들만 앞에서부터 모음 (shExtrude 는 받은 점을 다 꼭짓점으로 씀) */
        for (int o = 0; o < nr; o++) { if ((ar[o] > 0) != (sgn > 0)) continue; int k = 0, ng = 0;
            for (int r = -1; r < nr; r++) { int q = r < 0 ? o : r; if (r >= 0 && own[r] != o) continue; L2[k] = ng; N2[k++] = ln[q]; memcpy(G + ng, P + lo[q], sizeof *G * ln[q]); ng += ln[q]; }
            shExtrude(&pm, (const double (*)[2])G, ng, L2, N2, k, d); }
        free(G);
        free(ar); free(own); free(L2); free(N2); }
    free(P); free(lo); free(ln);
    return m3FromPM(&pm, "text3d");
}
Model3 *m3_blob(const double (*bl)[4], int n, int res) { ShPM pm; shInit(&pm); shBlob(&pm, bl, n, res); Model3 *m = m3FromPM(&pm, "blob"); m->relive = 1; return m; }
static void m3_forget(Model3 *base);
/* 메타볼 애니메이션: dst 의 내용을 src 로 바꾸고 src 껍데기는 버림 — dst 주소는 그대로 (오브젝트 · 복제본이 같은 것을 가리켜도 안전 · 프레임마다 새 모델이 쌓이지 않음) */
void m3_refill(Model3 *dst, Model3 *src) {
    for (int i = 0; i < dst->np; i++) { free(dst->p[i].t); free(dst->p[i].uv); free(dst->p[i].nrm); }
    free(dst->p); free(dst->v);
    if (dst->src) { shFree((ShPM *)dst->src); free(dst->src); }
    m3_forget(dst);
    *dst = *src; free(src);
}
/* oje.setSurface — 꼭짓점 · 면 (번호 3 개 이상 · 1 부터) · 부분 하나 · UV = 상자 감기 */
Model3 *m3_surface(Value verts, Value faces, char *err, int en) {
    if (verts.k != V_LIST || faces.k != V_LIST) { snprintf(err, en, "꼭짓점 · 면은 compound ([[x, y, z], …] · [[1, 2, 3, 4], …]) 입니다"); return NULL; }
    ShPM pm; shInit(&pm);
    for (int i = 0; i < verts.u.l->n; i++) {
        Value *x = &verts.u.l->items[i];
        if (x->k == V_MAT && x->u.m->r == 1 && x->u.m->c == 3) { shV(&pm, x->u.m->d[0], x->u.m->d[1], x->u.m->d[2]); continue; }
        if (x->k == V_LIST && x->u.l->n == 3 && x->u.l->items[0].k == V_NUM && x->u.l->items[1].k == V_NUM && x->u.l->items[2].k == V_NUM) { shV(&pm, x->u.l->items[0].u.n, x->u.l->items[1].u.n, x->u.l->items[2].u.n); continue; }
        shFree(&pm); snprintf(err, en, "꼭짓점 %d 번이 [x, y, z] 가 아닙니다", i + 1); return NULL;
    }
    int ix[256];
    for (int i = 0; i < faces.u.l->n; i++) {
        Value *f = &faces.u.l->items[i]; int n = 0;
        if (f->k == V_MAT && f->u.m->r == 1 && f->u.m->c >= 3) { n = f->u.m->c > 256 ? 256 : f->u.m->c; for (int q = 0; q < n; q++) ix[q] = (int)f->u.m->d[q]; }
        else if (f->k == V_LIST && f->u.l->n >= 3) { n = f->u.l->n > 256 ? 256 : f->u.l->n; for (int q = 0; q < n; q++) ix[q] = f->u.l->items[q].k == V_NUM ? (int)f->u.l->items[q].u.n : 0; }
        else { shFree(&pm); snprintf(err, en, "면 %d 번은 꼭짓점 번호 3 개 이상입니다", i + 1); return NULL; }
        for (int q = 0; q < n; q++) { if (ix[q] < 1 || ix[q] > pm.nv) { shFree(&pm); snprintf(err, en, "면 %d 번의 꼭짓점 번호 %d 이(가) 없습니다 (1 ~ %d)", i + 1, ix[q], pm.nv); return NULL; } ix[q]--; }
        shF(&pm, 0, n, ix, NULL);
    }
    if (!pm.nf) { shFree(&pm); snprintf(err, en, "면이 없습니다"); return NULL; }
    shBoxUV(&pm); return m3FromPM(&pm, "surface");
}
/* 세분화 · 부드러운 음영 (oje.setSmooth) — 같은 바탕 · 같은 단계는 한 번만 만듦 (공 20 개를 부드럽게 해도 한 벌) */
typedef struct { Model3 *base, *out; int level; } SmC;
static SmC *SMC; static int nSMC;
static void m3_forget(Model3 *base) { int w = 0; for (int i = 0; i < nSMC; i++) if (SMC[i].base != base) SMC[w++] = SMC[i]; nSMC = w; }   /* 바탕이 바뀌면 세분화 기억을 지움 (예전 결과는 그 오브젝트가 아직 쓰고 있을 수 있어 놓지 않음) */
static void m3ToPM(Model3 *base, ShPM *out);
Model3 *m3_smooth(Model3 *base, int level) {
    if (level < 0) level = 0; if (level > 4) level = 4;
    for (int i = 0; i < nSMC; i++) if (SMC[i].base == base && SMC[i].level == level) return SMC[i].out;
    ShPM pm; m3ToPM(base, &pm);
    for (int l = 0; l < level; l++) { if (pm.nc > 400000) break; ShPM o; shSubdiv(&pm, &o); shFree(&pm); pm = o; }   /* 너무 크면 거기서 멈춤 */
    Model3 *m = m3FromPM(&pm, base->name);
    m->shape = base->shape; memcpy(m->prm, base->prm, sizeof m->prm);
    for (int k = 0; k < m->np && k < base->np; k++) { memcpy(m->p[k].color, base->p[k].color, sizeof m->p[k].color); m->p[k].texPath = base->p[k].texPath; m->p[k].pm = base->p[k].pm; }
    SMC = jb_realloc(SMC, sizeof(SmC) * (nSMC + 1)); SMC[nSMC].base = base; SMC[nSMC].level = level; SMC[nSMC].out = m; nSMC++;
    return m;
}
/* oje.setFaceCurve — 바탕에 면 곡선 n 개 (면 · 높이 · 이징) 를 차례로 준 새 모델 (바탕은 그대로 · 다른 오브젝트가 같은 모델을 써도 안전)
 *   coarse = 세분화할 것 (고리 2 · 나눔 1 → 세분화가 둥근 혹으로 폄) · 아니면 촘촘하게 (고리 6 · 나눔 4) · NULL = 면 번호가 없음 (nfaces = 바탕의 면 수) */
Model3 *m3_bulges(Model3 *base, const float *cv, int n, int coarse, int *nfaces) {
    ShPM pm; m3ToPM(base, &pm); if (nfaces) *nfaces = pm.nf;
    for (int k = 0; k < n; k++) if (cv[k * 3] < 0 || cv[k * 3] > pm.nf) { shFree(&pm); return NULL; }
    for (int k = 0; k < n; k++) { ShPM o; shBulge(&pm, &o, (int)cv[k * 3], cv[k * 3 + 1], (int)cv[k * 3 + 2], coarse ? 2 : 6, coarse ? 1 : 4); shFree(&pm); pm = o; }
    Model3 *m = m3FromPM(&pm, base->name);
    m->shape = base->shape; memcpy(m->prm, base->prm, sizeof m->prm);
    for (int k = 0; k < m->np && k < base->np; k++) { memcpy(m->p[k].color, base->p[k].color, sizeof m->p[k].color); m->p[k].texPath = base->p[k].texPath; m->p[k].pm = base->p[k].pm; }
    return m;
}
static void m3ToPM(Model3 *base, ShPM *out) {
    ShPM pm;
    if (base->src) { ShPM *s = base->src; shInit(&pm); for (int i = 0; i < s->nv; i++) shV(&pm, s->v[i][0], s->v[i][1], s->v[i][2]);
        for (int f = 0; f < s->nf; f++) { int a = s->fo[f]; shF(&pm, s->fp[f], s->fo[f + 1] - a, s->fc + a, (const float *)s->uv[a]); } pm.np = s->np; }
    else {   /* 삼각형 모델 (큐브 · 공 · .obj · setMesh) → 다각형 (같은 평면 이웃 둘 = 사각형) */
        int nt = 0; for (int k = 0; k < base->np; k++) nt += base->p[k].ntri;
        int (*t)[3] = jb_alloc(sizeof(int) * 3 * (nt ? nt : 1)); float (*uv)[6] = jb_alloc(sizeof(float) * 6 * (nt ? nt : 1)); int *pt = jb_alloc(sizeof(int) * (nt ? nt : 1)), q = 0;
        for (int k = 0; k < base->np; k++) for (int i = 0; i < base->p[k].ntri; i++) { memcpy(t[q], base->p[k].t[i], sizeof(int) * 3); if (base->p[k].uv) memcpy(uv[q], base->p[k].uv[i], sizeof(float) * 6); else memset(uv[q], 0, sizeof(float) * 6); pt[q] = k; q++; }
        shFromTris(&pm, base->nv, (const double (*)[3])base->v, nt, (const int (*)[3])t, (const float (*)[6])uv, pt); pm.np = base->np;
        free(t); free(uv); free(pt);
    }
    *out = pm;
}

/* ---------- Terra 흩뿌리기의 기본 모델 — "pine" (침엽수 6) · "oak" (활엽수 5) · "bush" (덤불 1.2) · "rock" (바위 1) · 세계 단위 · 밑동 = y 0 · 부분 1 = 줄기 (바위는 하나) ---------- */
static double bnz(int seed, int i) { unsigned h = (unsigned)(i * 374761393 + seed * 668265263); h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return (h & 0xffff) / 65535.0 * 2 - 1; }
static void bCyl(MB *b, int P, double y0, double y1, double r0, double r1, int seg) {   /* 원뿔대 옆면 (위 r1 = 0 이면 원뿔) + 아래 뚜껑 */
    int base = b->m->nv;
    for (int i = 0; i < seg; i++) { double a = 2 * M_PI * i / seg; mbV(b, r0 * sin(a), y0, r0 * cos(a)); mbV(b, r1 * sin(a), y1, r1 * cos(a)); }
    int ctr = mbV(b, 0, y0, 0);
    for (int i = 0; i < seg; i++) {
        int a0 = base + i * 2, a1 = base + ((i + 1) % seg) * 2;
        mbTri(b, P, a0, a1, a0 + 1, NULL); if (r1 > 0) mbTri(b, P, a0 + 1, a1, a1 + 1, NULL);
        mbTri(b, P, ctr, a1, a0, NULL);
    }
}
static void bIcoN(MB *b, int P, const double *c, double r, double sy, double amp, int seed, int nit);
static void bIco(MB *b, int P, const double *c, double r, double sy, double amp, int seed) { bIcoN(b, P, c, r, sy, amp, seed, 2); }
static void bIcoN(MB *b, int P, const double *c, double r, double sy, double amp, int seed, int nit) {   /* 울퉁불퉁한 구 (정이십면체 nit 번 나눔 · 2 = 삼각형 320 · 1 = 80 · 0 = 20) */
    static const double t = 1.6180339887;
    double V[162][3]; int F[320][3], nv = 12, nf = 20;
    double v0[12][3] = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    int f0[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8}, {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
    memcpy(V, v0, sizeof v0); memcpy(F, f0, sizeof f0);
    for (int it = 0; it < nit; it++) {
        int nf2 = 0, F2[320][3], key[640][3], nk = 0;
        for (int f = 0; f < nf; f++) {
            int m[3];
            for (int e = 0; e < 3; e++) {
                int a = F[f][e], c2 = F[f][(e + 1) % 3], lo = a < c2 ? a : c2, hi = a < c2 ? c2 : a, found = -1;
                for (int k = 0; k < nk; k++) if (key[k][0] == lo && key[k][1] == hi) { found = key[k][2]; break; }
                if (found < 0) { for (int q = 0; q < 3; q++) V[nv][q] = (V[a][q] + V[c2][q]) / 2; found = nv++; key[nk][0] = lo; key[nk][1] = hi; key[nk][2] = found; nk++; }
                m[e] = found;
            }
            int a = F[f][0], bb = F[f][1], cc = F[f][2];
            int T[4][3] = {{a, m[0], m[2]}, {bb, m[1], m[0]}, {cc, m[2], m[1]}, {m[0], m[1], m[2]}};
            for (int k = 0; k < 4; k++) memcpy(F2[nf2++], T[k], sizeof T[k]);
        }
        memcpy(F, F2, sizeof(int) * 3 * nf2); nf = nf2;
    }
    int base = b->m->nv;
    for (int i = 0; i < nv; i++) {
        double L = sqrt(V[i][0] * V[i][0] + V[i][1] * V[i][1] + V[i][2] * V[i][2]), k = r * (1 + amp * bnz(seed, i)) / L;
        mbV(b, c[0] + V[i][0] * k, c[1] + V[i][1] * k * sy, c[2] + V[i][2] * k);
    }
    for (int f = 0; f < nf; f++) mbTri(b, P, base + F[f][0], base + F[f][1], base + F[f][2], NULL);   /* 바깥에서 볼 때 시계 반대 (cross(b − a, c − a) = 바깥) */
}
/* ---------- 현실적인 나무 — "realoak" · "realbirch" · "realpine" · 가지가 재귀로 갈라지는 줄기 (텍스쳐 terra/bark.png) + 끝가지의 잎 카드 (투명 잎 묶음 · 양면) ---------- */
typedef struct { MB *b; int PB, PL; unsigned rs; int kind; double card; int maxD, lo; int nst, st[16][2]; } TreeB;   /* st = 줄기 꼭짓점 범위 (부딪힘 모양) */   /* lo = 멀리서 쓰는 간단한 판 */
static double trR(TreeB *t) { t->rs ^= t->rs << 13; t->rs ^= t->rs >> 17; t->rs ^= t->rs << 5; return (t->rs & 0xffffff) / 16777216.0; }
static void v3n(double *a) { double L = sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); if (L > 1e-12) { a[0] /= L; a[1] /= L; a[2] /= L; } }
static void v3x(const double *a, const double *c, double *o) { double x = a[1] * c[2] - a[2] * c[1], y = a[2] * c[0] - a[0] * c[2], z = a[0] * c[1] - a[1] * c[0]; o[0] = x; o[1] = y; o[2] = z; }
static void perpOf(const double *d, double *u) { double a[3] = {fabs(d[1]) < 0.9 ? 0 : 1, fabs(d[1]) < 0.9 ? 1 : 0, 0}; v3x(a, d, u); v3n(u); }
static void rotAx(double *v, const double *ax, double ang) {   /* 로드리게스 */
    double c = cos(ang), s_ = sin(ang), k[3]; v3x(ax, v, k); double d = ax[0] * v[0] + ax[1] * v[1] + ax[2] * v[2];
    for (int q = 0; q < 3; q++) v[q] = v[q] * c + k[q] * s_ + ax[q] * d * (1 - c);
}
static void leafCard(TreeB *t, const double *A, const double *g, const double *sd, double S) {   /* 그림 아래 가운데 = A · 위 = g 쪽 · 가로 = sd · 양면 */
    MB *b = t->b; int v0 = mbV(b, A[0] - sd[0] * S / 2, A[1] - sd[1] * S / 2, A[2] - sd[2] * S / 2), v1 = mbV(b, A[0] + sd[0] * S / 2, A[1] + sd[1] * S / 2, A[2] + sd[2] * S / 2);
    int v2 = mbV(b, A[0] + sd[0] * S / 2 + g[0] * S, A[1] + sd[1] * S / 2 + g[1] * S, A[2] + sd[2] * S / 2 + g[2] * S), v3 = mbV(b, A[0] - sd[0] * S / 2 + g[0] * S, A[1] - sd[1] * S / 2 + g[1] * S, A[2] - sd[2] * S / 2 + g[2] * S);
    float a[6] = {0, 1, 1, 1, 1, 0}, c[6] = {0, 1, 1, 0, 0, 0}, ar[6] = {0, 1, 1, 0, 1, 1}, cr[6] = {0, 1, 0, 0, 1, 0};
    mbTri(b, t->PL, v0, v1, v2, a); mbTri(b, t->PL, v0, v2, v3, c);
    mbTri(b, t->PL, v0, v2, v1, ar); mbTri(b, t->PL, v0, v3, v2, cr);
}
static void leafTuft(TreeB *t, const double *A, const double *dir, double S) {   /* 잎 묶음: 엇갈린 카드 둘 (가지 방향 + 위쪽 · 아무렇게나 돌림) */
    double g[3] = {dir[0] + (trR(t) - 0.5) * 0.9, dir[1] + (t->kind == 2 ? -0.15 : 0.35) + (trR(t) - 0.5) * 0.5, dir[2] + (trR(t) - 0.5) * 0.9}; v3n(g);
    double sd[3]; perpOf(g, sd); rotAx(sd, g, trR(t) * M_PI);
    double k = S * (0.8 + 0.4 * trR(t)) * (t->lo ? (t->kind == 1 ? 1.9 : 1.45) : 1); leafCard(t, A, g, sd, k);
    if (!t->lo) { double s2[3] = {sd[0], sd[1], sd[2]}; rotAx(s2, g, M_PI / 2); leafCard(t, A, g, s2, k * 0.9); }
}
static void branch(TreeB *t, const double *P0, const double *D0, double len, double rad, int depth) {
    int lo = t->lo, nseg = depth == 0 ? (lo ? 3 : 5) : depth == 1 ? (lo || t->kind == 2 ? 2 : 3) : (lo ? 1 : 2), ring = depth == 0 ? (lo ? 5 : 8) : depth == 1 ? (lo ? 3 : t->kind == 2 ? 4 : 5) : (lo ? 3 : 4);
    double P[6][3], D[6][3], R[6]; memcpy(P[0], P0, sizeof P[0]); memcpy(D[0], D0, sizeof D[0]); R[0] = rad;
    double tip = t->kind == 2 && depth == 0 ? 0.04 : 0.55;   /* 끝 굵기 / 처음 굵기 */
    for (int i = 1; i <= nseg; i++) {
        double d[3]; memcpy(d, D[i - 1], sizeof d);
        double wob = depth == 0 ? (t->kind == 2 ? 0.03 : 0.07) : 0.28, tro = t->kind == 2 ? (depth ? -0.06 : 0) : (depth ? 0.12 : 0.04);
        d[0] += (trR(t) - 0.5) * wob; d[2] += (trR(t) - 0.5) * wob; d[1] += tro; v3n(d);
        memcpy(D[i], d, sizeof d); for (int q = 0; q < 3; q++) P[i][q] = P[i - 1][q] + d[q] * len / nseg;
        R[i] = rad * (1 - (1 - tip) * i / nseg);
    }
    /* 고리 (평행 이동한 틀) · u = 둘레 0 ~ 1 (이음매 꼭짓점 둘) · v = 마디마다 0 ↔ 1 번갈아 (이음매 없음) */
    MB *b = t->b; int base = b->m->nv; double u[3]; perpOf(D[0], u);
    if (depth == (t->kind == 3) && t->nst < 16) { t->st[t->nst][0] = base; t->st[t->nst][1] = base + (nseg + 1) * (ring + 1); t->nst++; }   /* 줄기 (덤불 = 밑동 줄기들) */
    for (int i = 0; i <= nseg; i++) {
        double dd = u[0] * D[i][0] + u[1] * D[i][1] + u[2] * D[i][2]; for (int q = 0; q < 3; q++) u[q] -= dd * D[i][q]; v3n(u);
        double w[3]; v3x(u, D[i], w);
        for (int k = 0; k <= ring; k++) { double a = 2 * M_PI * k / ring, cs = cos(a), sn = sin(a); mbV(b, P[i][0] + R[i] * (sn * u[0] + cs * w[0]), P[i][1] + R[i] * (sn * u[1] + cs * w[1]), P[i][2] + R[i] * (sn * u[2] + cs * w[2])); }
    }
    for (int i = 0; i < nseg; i++) for (int k = 0; k < ring; k++) {
        int a0 = base + i * (ring + 1) + k, a1 = a0 + 1, t0 = a0 + ring + 1, t1 = t0 + 1;
        float u0 = (float)k / ring, u1 = (float)(k + 1) / ring, v0 = (float)(i & 1), v1 = 1 - v0;
        float A1[6] = {u0, v0, u1, v0, u0, v1}, A2[6] = {u0, v1, u1, v0, u1, v1};
        mbTri(b, t->PB, a0, a1, t0, A1); mbTri(b, t->PB, t0, a1, t1, A2);
    }
    if (depth >= t->maxD) {   /* 끝가지: 잎 묶음 */
        int nl = lo ? (t->kind == 2 ? 2 : 1) : t->kind == 0 ? 4 : 3;
        for (int k = 0; k < nl; k++) { double f = 0.35 + 0.65 * (k + 1) / nl; int i = (int)(f * nseg); if (i > nseg) i = nseg; double A[3]; for (int q = 0; q < 3; q++) A[q] = P[0][q] + (P[nseg][q] - P[0][q]) * f; leafTuft(t, A, D[i], t->card); }
        return;
    }
    /* 곁가지 */
    int nc; double t0, a0, a1, lr, rr;
    if (t->kind == 2) { nc = depth == 0 ? 0 : 5; t0 = 0.2; a0 = 0.7; a1 = 1.1; lr = 0.32; rr = 0.5; }
    else if (t->kind == 1) { nc = depth == 0 ? 7 : 4; t0 = depth == 0 ? 0.38 : 0.25; a0 = 0.45; a1 = 0.75; lr = depth == 0 ? 0.42 : 0.55; rr = 0.45; }
    else { nc = depth == 0 ? 7 : 5; t0 = depth == 0 ? 0.5 : 0.25; a0 = depth == 0 ? 0.55 : 0.6; a1 = depth == 0 ? 1.0 : 1.0; lr = depth == 0 ? 0.78 : 0.6; rr = 0.6; }
    if (lo) nc = nc * 2 / 3 + (nc > 1);
    double phi = trR(t) * 2 * M_PI;
    for (int c = 0; c < nc; c++) {
        double f = t0 + (1 - t0) * (c + 0.5 + (trR(t) - 0.5) * 0.4) / nc; int i = (int)(f * nseg); if (i >= nseg) i = nseg - 1; double fr = f * nseg - i;
        double A[3], d[3], r = R[i] + (R[i + 1] - R[i]) * fr; for (int q = 0; q < 3; q++) { A[q] = P[i][q] + (P[i + 1][q] - P[i][q]) * fr; d[q] = D[i + 1][q]; }
        double ax[3]; perpOf(d, ax); rotAx(ax, d, phi); phi += 2.39996 + (trR(t) - 0.5) * 0.5;   /* 황금각 */
        double nd[3] = {d[0], d[1], d[2]}; rotAx(nd, ax, a0 + (a1 - a0) * trR(t));
        double L = len * lr * (t->kind == 0 && depth == 0 ? 1 : 1.15 - 0.5 * f) * (0.85 + 0.3 * trR(t));
        branch(t, A, nd, L, fmax(r * rr, 0.012), depth + 1);
    }
    if (t->kind != 2 || depth > 0) { double A[3]; memcpy(A, P[nseg], sizeof A); leafTuft(t, A, D[nseg], t->card); }
}
static void pineTree(TreeB *t) {   /* 침엽수: 곧은 줄기 + 층층이 수평 가지 (아래가 길게 · 원뿔) + 가지마다 바늘잎 카드 */
    double P0[3] = {0, -0.15, 0}, D0[3] = {0, 1, 0}, H = 9.5; branch(t, P0, D0, H, 0.26, 0);
    double phi = 0;
    for (double y = 1.6; y < H - 0.3; y += (t->lo ? 0.85 : 0.6) + 0.15 * trR(t)) {
        double f = y / H, L = 3.3 * (1 - f) + 0.35; int nb = t->lo ? 4 : 4 + (int)(trR(t) * 3);
        for (int k = 0; k < nb; k++) {
            double a = phi + 2 * M_PI * k / nb + (trR(t) - 0.5) * 0.5, A[3] = {0, y, 0}, d[3] = {sin(a), -0.12 - 0.25 * (1 - f) + (trR(t) - 0.5) * 0.15, cos(a)}; v3n(d);
            branch(t, A, d, L * (0.85 + 0.3 * trR(t)), 0.05 + 0.06 * (1 - f), 1);
        }
        phi += 0.7;
    }
    double A[3] = {0, H - 0.25, 0}, up[3] = {0, 1, 0}; leafTuft(t, A, up, t->card * 1.2); leafTuft(t, A, up, t->card);
}
static Model3 *farTree(int kind) {   /* 아주 멀리 (화면 30 픽셀 아래): 줄기 기둥 + 수관 덩어리 (색만 · 삼각형 수십 개) */
    MB b; Model3 *m = mbNew(kind == 0 ? "realoak" : kind == 1 ? "realbirch" : kind == 2 ? "realpine" : "realbush", &b);
    int T = mbPart(&b, kind == 1 ? "#cfc8b8" : "#5a4632"), L = mbPart(&b, kind == 0 ? "#465c30" : kind == 1 ? "#66793f" : kind == 2 ? "#33482f" : "#4a5f34");
    if (kind == 2) { bCyl(&b, T, -0.15, 2.0, 0.26, 0.2, 5); bCyl(&b, L, 1.4, 6.6, 3.3, 0, 7); bCyl(&b, L, 5.0, 9.9, 1.9, 0, 6); }
    else if (kind == 3) { double c[3] = {0, 0.75, 0}; bIcoN(&b, L, c, 0.95, 0.75, 0.12, 31, 0); }
    else {   /* 활엽수: 수관 = 작은 덩어리 일곱 (가운데 + 둘레 여섯 · 짙은 색 / 옅은 색) — 덩어리 하나면 막대사탕처럼 보임 */
        int L2 = mbPart(&b, kind == 0 ? "#58703c" : "#788c4e");
        double cy = kind == 0 ? 5.6 : 6.4, R = kind == 0 ? 3.6 : 2.3, sy = kind == 0 ? 0.75 : 1.25;
        if (kind == 0) bCyl(&b, T, -0.15, 3.4, 0.34, 0.24, 5); else bCyl(&b, T, -0.15, 4.5, 0.16, 0.1, 5);
        double c0[3] = {0, cy + 0.15 * R * sy, 0}; bIcoN(&b, L, c0, 0.62 * R, sy, 0.2, 11 + kind, 0);
        for (int k = 0; k < 6; k++) { double a = k * 1.0472 + 0.4 * kind, c[3] = {cos(a) * 0.55 * R, cy + ((k & 1) ? 0.25 : -0.2) * R * sy, sin(a) * 0.55 * R}; bIcoN(&b, (k & 1) ? L2 : L, c, (0.5 + 0.06 * (k % 3)) * R, sy, 0.25, 21 + k * 7 + kind, 0); }
    }
    free(b.capt); m->own = 1; return m;
}
/* 나무 음영: 잎 카드의 법선 = 수관 가운데에서 바깥쪽 (카드마다 제멋대로인 명암 대신 덩어리로 둥글게) · 줄기 = 이웃 면의 평균 */
static void crownNormals(Model3 *m, int PB, int PL) {
    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30}; Part3 *L = &m->p[PL], *W = &m->p[PB];
    for (int t = 0; t < L->ntri; t++) for (int k = 0; k < 3; k++) for (int q = 0; q < 3; q++) { double v = m->v[L->t[t][k]][q]; lo[q] = fmin(lo[q], v); hi[q] = fmax(hi[q], v); }
    double c[3], r[3]; for (int q = 0; q < 3; q++) { c[q] = (lo[q] + hi[q]) / 2; r[q] = fmax((hi[q] - lo[q]) / 2, 1e-3); } c[1] -= r[1] * 0.35;
    L->nrm = jb_alloc(sizeof(float) * 9 * (L->ntri + 1));
    for (int t = 0; t < L->ntri; t++) for (int k = 0; k < 3; k++) { const double *v = m->v[L->t[t][k]]; double n[3]; for (int q = 0; q < 3; q++) n[q] = (v[q] - c[q]) / (r[q] * r[q]) * r[1]; v3n(n); n[1] += 0.25; v3n(n); for (int q = 0; q < 3; q++) L->nrm[t][k * 3 + q] = (float)n[q]; }
    double (*S)[3] = jb_calloc(sizeof(double) * 3 * (m->nv + 1)); W->nrm = jb_alloc(sizeof(float) * 9 * (W->ntri + 1));
    for (int t = 0; t < W->ntri; t++) { const double *A = m->v[W->t[t][0]], *B = m->v[W->t[t][1]], *C = m->v[W->t[t][2]]; double a[3] = {B[0] - A[0], B[1] - A[1], B[2] - A[2]}, b[3] = {C[0] - A[0], C[1] - A[1], C[2] - A[2]}, n[3]; v3x(a, b, n); for (int k = 0; k < 3; k++) for (int q = 0; q < 3; q++) S[W->t[t][k]][q] += n[q]; }
    for (int t = 0; t < W->ntri; t++) for (int k = 0; k < 3; k++) { double n[3]; memcpy(n, S[W->t[t][k]], sizeof n); v3n(n); for (int q = 0; q < 3; q++) W->nrm[t][k * 3 + q] = (float)n[q]; }
    free(S); m->leafy = 1;
}
static Model3 *realTree(int kind, int lo) {
    MB b; Model3 *m = mbNew(kind == 0 ? "realoak" : kind == 1 ? "realbirch" : kind == 2 ? "realpine" : "realbush", &b);
    TreeB t = {&b, mbPart(&b, "#ffffff"), mbPart(&b, "#ffffff"), 0x9e3779b9u ^ (unsigned)(kind * 7919 + 1), kind, kind == 0 ? 2.0 : kind == 1 ? 1.15 : kind == 2 ? 1.35 : 0.85, kind >= 2 ? 1 : 2, lo};
    m->p[0].texPath = kind == 1 ? "terra/birchbark.png" : "terra/bark.png";
    m->p[1].texPath = kind == 0 || kind == 3 ? "terra/leaves.png" : kind == 1 ? "terra/birchleaves.png" : "terra/needles.png";
    if (kind == 2) pineTree(&t);
    else if (kind == 3) {   /* 덤불: 밑동에서 갈라진 줄기 여럿 (높이 ~1.3) */
        int ns = lo ? 4 : 6; double phi = 0;
        for (int k = 0; k < ns; k++) { double a = 0.35 + 0.55 * trR(&t), P0[3] = {0, -0.1, 0}, D0[3] = {sin(a) * sin(phi), cos(a), sin(a) * cos(phi)}; branch(&t, P0, D0, 1.0 + 0.5 * trR(&t), 0.04, 1); phi += 2.39996; }
    }
    else { double P0[3] = {0, -0.15, 0}, D0[3] = {0, 1, 0}; if (kind == 0) branch(&t, P0, D0, 3.6, 0.34, 0); else branch(&t, P0, D0, 7.5, 0.16, 0); }
    free(b.capt); crownNormals(m, t.PB, t.PL);
    if (!lo) {   /* 부딪힘 모양 = 줄기 고리만 (잎 · 곁가지 없음) */
        MB c; Model3 *cm = mbNew(m->name, &c); int P = mbPart(&c, "#ffffff"), *map = jb_alloc(sizeof(int) * (m->nv ? m->nv : 1));
        for (int i = 0; i < m->nv; i++) map[i] = -1;
        for (int s = 0; s < t.nst; s++) for (int i = t.st[s][0]; i < t.st[s][1]; i++) map[i] = mbV(&c, m->v[i][0], m->v[i][1], m->v[i][2]);
        Part3 *pb = &m->p[t.PB]; for (int i = 0; i < pb->ntri; i++) { int *q = pb->t[i]; if (map[q[0]] >= 0 && map[q[1]] >= 0 && map[q[2]] >= 0) mbTri(&c, P, map[q[0]], map[q[1]], map[q[2]], NULL); }
        free(map); free(c.capt); m->col = cm;
        m->lod = realTree(kind, 1); m->lod->lod = farTree(kind);
    }
    if (getenv("JDH_TREE_STATS")) { int n = 0; for (int k = 0; k < m->np; k++) n += m->p[k].ntri; fprintf(stderr, "tree %s lo=%d tris=%d\n", m->name, lo, n); }
    return m;
}
Model3 *m3_builtin(const char *kind) {
    static Model3 *C[8]; static const char *K[8] = {"pine", "oak", "bush", "rock", "realoak", "realbirch", "realpine", "realbush"}; int ix = -1;
    for (int i = 0; i < 8; i++) if (!strcmp(kind, K[i])) ix = i; if (ix < 0) return NULL; if (C[ix]) return C[ix];
    if (ix >= 4) return C[ix] = realTree(ix - 4, 0);
    Model3 *L3[3];
    for (int det = 2; det >= 0; det--) {   /* det 2 = 가까이 · 1 · 0 = 멀리 (render3dIn 이 화면 크기로 고름) */
        MB b; Model3 *m = mbNew(K[ix], &b); int sg = det == 2 ? 0 : det == 1 ? -2 : -4;
        if (ix == 0) {   /* 침엽수: 줄기 + 원뿔 네 겹 */
            int T = mbPart(&b, "#5b3d24"), L = mbPart(&b, "#2c5a2e");
            bCyl(&b, T, -0.15, 1.6, 0.22, 0.14, 7 + sg / 2);
            double tier[4][3] = {{1.0, 2.6, 1.55}, {2.1, 2.3, 1.2}, {3.1, 2.0, 0.9}, {4.0, 2.0, 0.6}};
            for (int k = 0; k < 4; k += det ? 1 : 2) bCyl(&b, L, tier[k][0], tier[k][0] + tier[k][1] + (det ? 0 : 1.0), tier[k][2], 0, 9 + sg);
        } else if (ix == 1) {   /* 활엽수: 줄기 + 둥근 수관 덩어리 넷 */
            int T = mbPart(&b, "#6a4a2e"), L = mbPart(&b, "#3f7a34");
            bCyl(&b, T, -0.15, 2.4, 0.3, 0.18, 7 + sg / 2);
            double cl[4][4] = {{0, 3.2, 0, 1.35}, {0.8, 2.8, 0.3, 1.0}, {-0.7, 2.9, -0.4, 1.05}, {0.1, 3.9, -0.2, 0.95}};
            if (det) for (int k = 0; k < 4; k++) bIcoN(&b, L, cl[k], cl[k][3], 0.85, 0.14, 11 + k, det);
            else { double c[3] = {0.05, 3.3, -0.05}; bIcoN(&b, L, c, 1.75, 0.8, 0.1, 11, 1); }
        } else if (ix == 2) {   /* 덤불 */
            int L = mbPart(&b, "#3b6a2c");
            double cl[3][4] = {{0, 0.45, 0, 0.6}, {0.45, 0.35, 0.15, 0.42}, {-0.35, 0.38, -0.25, 0.45}};
            if (det) for (int k = 0; k < 3; k++) bIcoN(&b, L, cl[k], cl[k][3], 0.8, 0.18, 31 + k, det);
            else { double c[3] = {0.03, 0.42, -0.03}; bIcoN(&b, L, c, 0.8, 0.75, 0.15, 31, 0); }
        } else {   /* 바위: 납작하고 울퉁불퉁 · 밑은 조금 묻힘 */
            int R = mbPart(&b, "#69645d"); double c[3] = {0, 0.12, 0};   /* 지형 바위와 비슷한 어두운 색 · 반쯤 묻힘 */
            bIcoN(&b, R, c, 0.6, 0.65, 0.22, 77, det);
        }
        free(b.capt); L3[det] = m;
    }
    L3[2]->lod = L3[1]; L3[1]->lod = L3[0];
    C[ix] = L3[2]; return L3[2];
}
