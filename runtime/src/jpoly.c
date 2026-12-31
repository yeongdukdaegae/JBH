/* jook 폴리곤 몸 — 움직이지 않는 모양 (body 4 · jook.setPolygon · setPolyTrigger · Terra 나무 · 바위 콜라이더)
 *   조각: 볼록 껍질 (점들 → 삼각형 · 평면) · 공 · 삼각형 그대로 (mesh) — 움직이는 상자 · 공과의 닿음만 셈 (반응은
 *     gfx.c 의 jook 풀이)
 *   상자 · 껍질 = 분리축 (껍질 면 법선 · 상자 축 · 모서리 × 축) 중 가장 적게 겹친 축 + 서로의 안에 든 꼭짓점 · 공 =
 *     가장 가까운 점
 *   상자 · 삼각형 = 축 13 개 (삼각형 법선 · 상자 축 3 · 모서리 9) · 공 · 삼각형 = 가장 가까운 점 — 조각이 여럿이면
 *     법선을 깊이로 섞음 (Terra 지형과 같은 방식) */
#include "rt.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define D2R_ (M_PI / 180)

static double dt3(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void cr3(const double *a, const double *b, double *o) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

static void sb3(const double *a, const double *b, double *o) {
    o[0] = a[0] - b[0];
    o[1] = a[1] - b[1];
    o[2] = a[2] - b[2];
}

static double nz3(double *a) {
    double L = sqrt(dt3(a, a));
    if (L > 1e-300) {
        a[0] /= L;
        a[1] /= L;
        a[2] /= L;
    }
    return L;
}

/* ---- 볼록 껍질 (점을 하나씩 더함 · 보이는 면을 지우고 지평선 모서리로 새 면 · 점 200 개쯤까지) ---- */
typedef struct {
    int a, b, c, live;
    double n[3], d;
} HF;

static int hfMake(HF *f, double (*P)[3], int a, int b, int c) {
    double u[3], v[3];
    sb3(P[b], P[a], u);
    sb3(P[c], P[a], v);
    cr3(u, v, f->n);
    if (nz3(f->n) < 1e-300) return 0;
    f->a = a;
    f->b = b;
    f->c = c;
    f->d = dt3(f->n, P[a]);
    f->live = 1;
    return 1;
}

int jp_hull_build(JHull *H, double (*P)[3], int n) {
    if (n < 4) return 0;
    double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300};
    for (int i = 0; i < n; i++)
        for (int q = 0; q < 3; q++) {
            lo[q] = fmin(lo[q], P[i][q]);
            hi[q] = fmax(hi[q], P[i][q]);
        }
    double ext = fmax(hi[0] - lo[0], fmax(hi[1] - lo[1], hi[2] - lo[2])), eps = 1e-9 * (ext + 1e-300);
    if (!(ext > 0)) return 0;
    int i0 = 0, i1 = -1, i2 = -1, i3 = -1;
    double best = -1;
    for (int i = 1; i < n; i++)
        if (P[i][0] < P[i0][0]) i0 = i;
    for (int i = 0; i < n; i++) {
        double d[3];
        sb3(P[i], P[i0], d);
        double L = dt3(d, d);
        if (L > best) {
            best = L;
            i1 = i;
        }
    }
    if (best <= eps * eps) return 0;
    double ax[3];
    sb3(P[i1], P[i0], ax);
    nz3(ax);
    best = -1;
    for (int i = 0; i < n; i++) {
        double d[3], c[3];
        sb3(P[i], P[i0], d);
        cr3(d, ax, c);
        double L = dt3(c, c);
        if (L > best) {
            best = L;
            i2 = i;
        }
    }
    if (best <= eps * eps) return 0;
    double u[3], v[3], pn[3];
    sb3(P[i1], P[i0], u);
    sb3(P[i2], P[i0], v);
    cr3(u, v, pn);
    nz3(pn);
    best = -1;
    for (int i = 0; i < n; i++) {
        double d[3];
        sb3(P[i], P[i0], d);
        double L = fabs(dt3(d, pn));
        if (L > best) {
            best = L;
            i3 = i;
        }
    }
    if (best <= 1e-6 * ext) return 0; /* 평평함 */
    int cap = 64, nf = 0;
    HF *F = jb_alloc(sizeof(HF) * cap);
    double in[3];
    for (int q = 0; q < 3; q++) in[q] = (P[i0][q] + P[i1][q] + P[i2][q] + P[i3][q]) / 4;
    int T4[4][3] = {{i0, i1, i2}, {i0, i1, i3}, {i0, i2, i3}, {i1, i2, i3}};
    for (int k = 0; k < 4; k++) {
        HF f;
        if (!hfMake(&f, P, T4[k][0], T4[k][1], T4[k][2])) {
            free(F);
            return 0;
        }
        if (dt3(f.n, in) - f.d > 0) hfMake(&f, P, T4[k][0], T4[k][2], T4[k][1]);
        F[nf++] = f;
    }
    char *vis = NULL;
    int capV = 0;
    int(*hz)[2] = NULL;
    int capH = 0;
    for (int p = 0; p < n; p++) {
        if (p == i0 || p == i1 || p == i2 || p == i3) continue;
        if (capV < nf) {
            capV = nf * 2;
            vis = jb_realloc(vis, capV);
        }
        int any = 0;
        for (int k = 0; k < nf; k++) {
            vis[k] = F[k].live && dt3(F[k].n, P[p]) - F[k].d > eps * 10;
            any |= vis[k];
        }
        if (!any) continue;
        int nh = 0;
        for (int k = 0; k < nf; k++)
            if (vis[k]) {
                int E[3][2] = {{F[k].a, F[k].b}, {F[k].b, F[k].c}, {F[k].c, F[k].a}};
                for (int e = 0; e < 3; e++) { /* 거꾸로 된 같은 모서리를 가진 면이 안 보이면 지평선 */
                    int hor = 0;
                    for (int m = 0; m < nf; m++)
                        if (F[m].live && !vis[m]) {
                            int a = F[m].a, b = F[m].b, c = F[m].c, u0 = E[e][1], u1 = E[e][0];
                            if ((a == u0 && b == u1) || (b == u0 && c == u1) || (c == u0 && a == u1)) {
                                hor = 1;
                                break;
                            }
                        }
                    if (hor) {
                        if (nh == capH) {
                            capH = capH ? capH * 2 : 32;
                            hz = jb_realloc(hz, sizeof(int) * 2 * capH);
                        }
                        hz[nh][0] = E[e][0];
                        hz[nh][1] = E[e][1];
                        nh++;
                    }
                }
            }
        for (int k = 0; k < nf; k++)
            if (vis[k]) F[k].live = 0;
        for (int h = 0; h < nh; h++) {
            if (nf == cap) {
                cap *= 2;
                F = jb_realloc(F, sizeof(HF) * cap);
            }
            HF f;
            if (hfMake(&f, P, hz[h][0], hz[h][1], p)) F[nf++] = f;
        }
        if (nf > 4000) break; /* 안전 한도 */
    }
    free(vis);
    free(hz);
    int *map = jb_alloc(sizeof(int) * n);
    for (int i = 0; i < n; i++) map[i] = -1;
    int nt = 0, nv = 0;
    for (int k = 0; k < nf; k++)
        if (F[k].live) {
            nt++;
            int id[3] = {F[k].a, F[k].b, F[k].c};
            for (int q = 0; q < 3; q++)
                if (map[id[q]] < 0) map[id[q]] = nv++;
        }
    H->nv = nv;
    H->nt = nt;
    H->lv = jb_alloc(sizeof(double) * 3 * nv);
    H->v = jb_alloc(sizeof(double) * 3 * nv);
    H->t = jb_alloc(sizeof(int) * 3 * nt);
    H->pl = jb_alloc(sizeof(double) * 4 * nt);
    for (int i = 0; i < n; i++)
        if (map[i] >= 0) memcpy(H->lv[map[i]], P[i], sizeof(double) * 3);
    nt = 0;
    for (int k = 0; k < nf; k++)
        if (F[k].live) {
            H->t[nt][0] = map[F[k].a];
            H->t[nt][1] = map[F[k].b];
            H->t[nt][2] = map[F[k].c];
            nt++;
        }
    free(map);
    free(F);
    H->e = jb_alloc(sizeof(int) * 2 * 3 * nt);
    H->ne = 0; /* 서로 다른 모서리 */
    for (int k = 0; k < nt; k++)
        for (int e = 0; e < 3; e++) {
            int a = H->t[k][e], b = H->t[k][(e + 1) % 3];
            if (a > b) {
                int t = a;
                a = b;
                b = t;
            }
            int dup = 0;
            for (int m = 0; m < H->ne; m++)
                if (H->e[m][0] == a && H->e[m][1] == b) {
                    dup = 1;
                    break;
                }
            if (!dup) {
                H->e[H->ne][0] = a;
                H->e[H->ne][1] = b;
                H->ne++;
            }
        }
    H->nrm = jb_alloc(sizeof(double) * 3 * nt);
    H->nn = 0;
    return 1;
}

static void hullFree(JHull *H) {
    free(H->lv);
    free(H->v);
    free(H->t);
    free(H->pl);
    free(H->e);
    free(H->nrm);
}

static void boxHull(JHull *H, const double *lo, const double *hi) { /* 상자 = 꼭짓점 8 개 껍질 */
    double P[8][3];
    for (int k = 0; k < 8; k++) {
        P[k][0] = k & 1 ? hi[0] : lo[0];
        P[k][1] = k & 2 ? hi[1] : lo[1];
        P[k][2] = k & 4 ? hi[2] : lo[2];
    }
    memset(H, 0, sizeof *H);
    jp_hull_build(H, P, 8);
}

static JPoly *jpAlloc(int mode) {
    JPoly *p = jb_calloc(sizeof(JPoly));
    p->mode = mode;
    p->key[0] = NAN;
    return p;
}

static void mdBox(const Model3 *md, double *lo, double *hi) {
    for (int q = 0; q < 3; q++) {
        lo[q] = 1e300;
        hi[q] = -1e300;
    }
    for (int i = 0; i < md->nv; i++)
        for (int q = 0; q < 3; q++) {
            lo[q] = fmin(lo[q], md->v[i][q]);
            hi[q] = fmax(hi[q], md->v[i][q]);
        }
    if (md->nv < 1)
        for (int q = 0; q < 3; q++) {
            lo[q] = -0.5;
            hi[q] = 0.5;
        }
    double ext = fmax(hi[0] - lo[0], fmax(hi[1] - lo[1], hi[2] - lo[2]));
    if (!(ext > 0)) ext = 1;
    /* 납작한 모델 (판) 은 얇은 두께 */
    for (int q = 0; q < 3; q++)
        if (hi[q] - lo[q] < 0.02 * ext) {
            double m = (lo[q] + hi[q]) / 2;
            lo[q] = m - 0.01 * ext;
            hi[q] = m + 0.01 * ext;
        }
}

JPoly *jp_new_hull(const Model3 *md, int maxPts) {
    JPoly *p = jpAlloc(3);
    int n = md->nv;
    double(*P)[3];
    if (n <= maxPts) {
        P = jb_alloc(sizeof(double) * 3 * (n ? n : 1));
        memcpy(P, md->v, sizeof(double) * 3 * n);
    } else { /* 고른 방향 (피보나치 구) 의 끝점만 — 그 방향들로 본 모양이 같은 단순한 껍질 */
        P = jb_alloc(sizeof(double) * 3 * maxPts);
        int *pick = jb_alloc(sizeof(int) * maxPts), np = 0;
        double ga = M_PI * (3 - sqrt(5.0));
        for (int k = 0; k < maxPts; k++) {
            double y = 1 - 2.0 * (k + 0.5) / maxPts, rr = sqrt(fmax(0, 1 - y * y)),
                   d[3] = {cos(ga * k) * rr, y, sin(ga * k) * rr}, bv = -1e300;
            int bi = 0;
            for (int i = 0; i < md->nv; i++) {
                double s = dt3(md->v[i], d);
                if (s > bv) {
                    bv = s;
                    bi = i;
                }
            }
            int dup = 0;
            for (int q = 0; q < np; q++)
                if (pick[q] == bi) {
                    dup = 1;
                    break;
                }
            if (!dup) {
                pick[np] = bi;
                memcpy(P[np], md->v[bi], sizeof(double) * 3);
                np++;
            }
        }
        free(pick);
        n = np;
    }
    p->h = jb_calloc(sizeof(JHull));
    p->nh = 1;
    /* 평평한 모델 = 얇은 상자 */
    if (!jp_hull_build(&p->h[0], P, n)) {
        double lo[3], hi[3];
        mdBox(md, lo, hi);
        boxHull(&p->h[0], lo, hi);
    }
    free(P);
    return p;
}

JPoly *jp_new_mesh(const Model3 *md) {
    JPoly *p = jpAlloc(4);
    int nt = 0;
    for (int k = 0; k < md->np; k++) nt += md->p[k].ntri;
    p->lt = jb_alloc(sizeof(double) * 9 * (nt ? nt : 1));
    p->t = jb_alloc(sizeof(double) * 9 * (nt ? nt : 1));
    p->tb = jb_alloc(sizeof(float) * 6 * (nt ? nt : 1));
    for (int k = 0; k < md->np; k++)
        for (int i = 0; i < md->p[k].ntri; i++) {
            double *o = p->lt[p->nt++];
            for (int c = 0; c < 3; c++) memcpy(o + c * 3, md->v[md->p[k].t[i][c]], sizeof(double) * 3);
        }
    return p;
}

static void addPiece(JPoly *p, const double *lo, const double *hi, int allowBall) {
    double e[3] = {hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]}, mx = fmax(e[0], fmax(e[1], e[2])),
           mn = fmin(e[0], fmin(e[1], e[2]));
    if (allowBall && mn > 0 && mx / mn < 1.3) { /* 거의 정육면체 = 공 (바위 · 둥근 수관) */
        p->ls = jb_realloc(p->ls, sizeof(double) * 4 * (p->ns + 1));
        p->s = jb_realloc(p->s, sizeof(double) * 4 * (p->ns + 1));
        double *s = p->ls[p->ns++];
        for (int q = 0; q < 3; q++) s[q] = (lo[q] + hi[q]) / 2;
        s[3] = (e[0] + e[1] + e[2]) / 6 * 1.05;
        return;
    }
    p->h = jb_realloc(p->h, sizeof(JHull) * (p->nh + 1));
    boxHull(&p->h[p->nh++], lo, hi);
}

JPoly *jp_new_parts(const Model3 *md, int many) {
    JPoly *p = jpAlloc(many ? 2 : 1);
    double lo[3], hi[3];
    mdBox(md, lo, hi);
    if (!many || md->nv < 8) {
        addPiece(p, lo, hi, 1);
        return p;
    }

    enum { NB = 8 };

    double blo[NB][3], bhi[NB][3];
    int cnt[NB] = {0};
    double H = hi[1] - lo[1];
    for (int b = 0; b < NB; b++)
        for (int q = 0; q < 3; q++) {
            blo[b][q] = 1e300;
            bhi[b][q] = -1e300;
        }
    for (int i = 0; i < md->nv; i++) { /* 높이 띠마다 꼭짓점의 상자 */
        int b = (int)((md->v[i][1] - lo[1]) / H * NB);
        if (b < 0) b = 0;
        if (b >= NB) b = NB - 1;
        cnt[b]++;
        for (int q = 0; q < 3; q++) {
            blo[b][q] = fmin(blo[b][q], md->v[i][q]);
            bhi[b][q] = fmax(bhi[b][q], md->v[i][q]);
        }
    }
    /* 띠는 서로 붙게 */
    for (int b = 0; b < NB; b++) {
        blo[b][1] = lo[1] + H * b / NB;
        bhi[b][1] = lo[1] + H * (b + 1) / NB;
    }
    double glo[3] = {0}, ghi[3] = {0};
    int open = 0, made = 0;
    for (int b = 0; b <= NB; b++) {
        int has = b < NB && cnt[b] > 0;
        double w = has ? fmax(bhi[b][0] - blo[b][0], bhi[b][2] - blo[b][2]) : 0,
               gw = open ? fmax(ghi[0] - glo[0], ghi[2] - glo[2]) : 0;
        int brk = !has || (open && (w > gw * 1.7 || w * 1.7 < gw)); /* 너비가 크게 바뀌면 (줄기 → 수관) 새 조각 */
        if (open && brk) {
            addPiece(p, glo, ghi, 1);
            made++;
            open = 0;
        }
        if (!has) continue;
        if (!open) {
            memcpy(glo, blo[b], sizeof glo);
            memcpy(ghi, bhi[b], sizeof ghi);
            open = 1;
        } else
            for (int q = 0; q < 3; q++) {
                glo[q] = fmin(glo[q], blo[b][q]);
                ghi[q] = fmax(ghi[q], bhi[b][q]);
            }
    }
    if (!made && !p->nh && !p->ns) addPiece(p, lo, hi, 1);
    return p;
}

void jp_free(JPoly *p) {
    if (!p) return;
    for (int k = 0; k < p->nh; k++) hullFree(&p->h[k]);
    free(p->h);
    free(p->ls);
    free(p->s);
    free(p->lt);
    free(p->t);
    free(p->tb);
    free(p);
}

static void rotM(const double *rot, double *R) { /* gfx.c rotMat 과 같음 (크기 → Z → X → Y) */
    double x = rot[0] * D2R_, y = rot[1] * D2R_, z = rot[2] * D2R_, cx = cos(x), sx = sin(x), cy = cos(y), sy = sin(y),
           cz = cos(z), sz = sin(z);
    double A[9] = {cy, sy * sx, sy * cx, 0, cx, -sx, -sy, cy * sx, cy * cx}, Z[9] = {cz, -sz, 0, sz, cz, 0, 0, 0, 1};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) R[i * 3 + j] = A[i * 3] * Z[j] + A[i * 3 + 1] * Z[3 + j] + A[i * 3 + 2] * Z[6 + j];
}

static void xfP(const double *R, const double *pos, const double *s, const double *v, double *o) {
    double a[3] = {v[0] * s[0], v[1] * s[1], v[2] * s[2]};
    for (int i = 0; i < 3; i++) o[i] = pos[i] + R[i * 3] * a[0] + R[i * 3 + 1] * a[1] + R[i * 3 + 2] * a[2];
}

static void grow(double *lo, double *hi, const double *p, double r) {
    for (int q = 0; q < 3; q++) {
        lo[q] = fmin(lo[q], p[q] - r);
        hi[q] = fmax(hi[q], p[q] + r);
    }
}

void jp_update(JPoly *p, const double *pos, const double *rot, const double *scale) {
    double key[10] = {pos[0], pos[1], pos[2], rot[0], rot[1], rot[2], scale[0], scale[1], scale[2], 1};
    if (!memcmp(key, p->key, sizeof key)) return;
    memcpy(p->key, key, sizeof key);
    double R[9];
    rotM(rot, R);
    int flip = scale[0] * scale[1] * scale[2] < 0;
    double smax = fmax(fabs(scale[0]), fmax(fabs(scale[1]), fabs(scale[2])));
    for (int q = 0; q < 3; q++) {
        p->lo[q] = 1e300;
        p->hi[q] = -1e300;
    }
    for (int k = 0; k < p->nh; k++) {
        JHull *H = &p->h[k];
        for (int q = 0; q < 3; q++) {
            H->lo[q] = 1e300;
            H->hi[q] = -1e300;
            H->c[q] = 0;
        }
        for (int i = 0; i < H->nv; i++) {
            xfP(R, pos, scale, H->lv[i], H->v[i]);
            grow(H->lo, H->hi, H->v[i], 0);
            for (int q = 0; q < 3; q++) H->c[q] += H->v[i][q] / H->nv;
        }
        H->nn = 0;
        for (int t = 0; t < H->nt; t++) {
            double *a = H->v[H->t[t][0]], *b = H->v[H->t[t][1]], *c = H->v[H->t[t][2]], u[3], v[3], n[3];
            sb3(b, a, u);
            sb3(c, a, v);
            cr3(u, v, n);
            nz3(n);
            if (flip)
                for (int q = 0; q < 3; q++) n[q] = -n[q];
            H->pl[t][0] = n[0];
            H->pl[t][1] = n[1];
            H->pl[t][2] = n[2];
            H->pl[t][3] = dt3(n, a);
            int dup = 0;
            for (int m = 0; m < H->nn; m++)
                if (dt3(H->nrm[m], n) > 0.99999) {
                    dup = 1;
                    break;
                }
            if (!dup) {
                memcpy(H->nrm[H->nn], n, sizeof n);
                H->nn++;
            }
        }
        grow(p->lo, p->hi, H->lo, 0);
        grow(p->lo, p->hi, H->hi, 0);
    }
    for (int k = 0; k < p->ns; k++) {
        xfP(R, pos, scale, p->ls[k], p->s[k]);
        p->s[k][3] = p->ls[k][3] * smax;
        grow(p->lo, p->hi, p->s[k], p->s[k][3]);
    }
    for (int k = 0; k < p->nt; k++) {
        float *b = p->tb[k];
        b[0] = b[1] = b[2] = 1e30f;
        b[3] = b[4] = b[5] = -1e30f;
        for (int c = 0; c < 3; c++) {
            xfP(R, pos, scale, p->lt[k] + c * 3, p->t[k] + c * 3);
            for (int q = 0; q < 3; q++) {
                double v = p->t[k][c * 3 + q];
                if (v < b[q]) b[q] = (float)v;
                if (v > b[3 + q]) b[3 + q] = (float)v;
            }
        }
        grow(p->lo, p->hi, p->t[k], 0);
        grow(p->lo, p->hi, p->t[k] + 3, 0);
        grow(p->lo, p->hi, p->t[k] + 6, 0);
    }
}

/* ---- 닿음 ---- */
static void closestTri(const double *p, const double *a, const double *b, const double *c,
                       double *o) { /* Ericson 5.1.5 */
    double ab[3], ac[3], ap[3];
    sb3(b, a, ab);
    sb3(c, a, ac);
    sb3(p, a, ap);
    double d1 = dt3(ab, ap), d2 = dt3(ac, ap);
    if (d1 <= 0 && d2 <= 0) {
        memcpy(o, a, sizeof(double) * 3);
        return;
    }
    double bp[3];
    sb3(p, b, bp);
    double d3 = dt3(ab, bp), d4 = dt3(ac, bp);
    if (d3 >= 0 && d4 <= d3) {
        memcpy(o, b, sizeof(double) * 3);
        return;
    }
    double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        double v = d1 / (d1 - d3);
        for (int q = 0; q < 3; q++) o[q] = a[q] + v * ab[q];
        return;
    }
    double cp[3];
    sb3(p, c, cp);
    double d5 = dt3(ab, cp), d6 = dt3(ac, cp);
    if (d6 >= 0 && d5 <= d6) {
        memcpy(o, c, sizeof(double) * 3);
        return;
    }
    double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        double w = d2 / (d2 - d6);
        for (int q = 0; q < 3; q++) o[q] = a[q] + w * ac[q];
        return;
    }
    double va = d3 * d6 - d5 * d4;
    if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) {
        double w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        for (int q = 0; q < 3; q++) o[q] = b[q] + w * (c[q] - b[q]);
        return;
    }
    double den = 1 / (va + vb + vc), v = vb * den, w = vc * den;
    for (int q = 0; q < 3; q++) o[q] = a[q] + ab[q] * v + ac[q] * w;
}

typedef struct {
    double N[3], dep;
    int np;
    double (*pts)[3];
    double *pd;
} Acc;

/* n = 몸 → 폴리곤 */
static void accAdd(Acc *A, const double *n, double dep, const double (*pts)[3], const double *pd, int np) {
    for (int q = 0; q < 3; q++) A->N[q] += n[q] * (dep + 1e-6);
    if (dep > A->dep) A->dep = dep;
    for (int k = 0; k < np; k++) {
        if (A->np < 16) {
            memcpy(A->pts[A->np], pts[k], sizeof(double) * 3);
            A->pd[A->np] = pd[k];
            A->np++;
            continue;
        }
        int mi = 0;
        for (int m = 1; m < 16; m++)
            if (A->pd[m] < A->pd[mi]) mi = m; /* 가장 얕은 것을 바꿈 */
        if (pd[k] > A->pd[mi]) {
            memcpy(A->pts[mi], pts[k], sizeof(double) * 3);
            A->pd[mi] = pd[k];
        }
    }
}

static double boxRad(const double *R, const double *hs, const double *L) {
    double r = 0;
    for (int k = 0; k < 3; k++) r += hs[k] * fabs(R[k] * L[0] + R[3 + k] * L[1] + R[6 + k] * L[2]);
    return r;
}

static void boxCorner(const double *c, const double *R, const double *hs, int k, double *o) {
    double l[3] = {k & 1 ? hs[0] : -hs[0], k & 2 ? hs[1] : -hs[1], k & 4 ? hs[2] : -hs[2]};
    for (int i = 0; i < 3; i++) o[i] = c[i] + R[i * 3] * l[0] + R[i * 3 + 1] * l[1] + R[i * 3 + 2] * l[2];
}

static int inBoxL(const double *p, const double *c, const double *R, const double *hs, double eps) {
    double d[3];
    sb3(p, c, d);
    for (int k = 0; k < 3; k++) {
        double l = R[k] * d[0] + R[3 + k] * d[1] + R[6 + k] * d[2];
        if (fabs(l) > hs[k] + eps) return 0;
    }
    return 1;
}

static void boxClampL(const double *p, const double *c, const double *R, const double *hs, double *o) {
    double d[3], l[3];
    sb3(p, c, d);
    for (int k = 0; k < 3; k++) {
        l[k] = R[k] * d[0] + R[3 + k] * d[1] + R[6 + k] * d[2];
        l[k] = fmax(-hs[k], fmin(hs[k], l[k]));
    }
    for (int i = 0; i < 3; i++) o[i] = c[i] + R[i * 3] * l[0] + R[i * 3 + 1] * l[1] + R[i * 3 + 2] * l[2];
}

/* 공 (가운데 c · 반지름 r) · 껍질 */
static void ballHull(Acc *A, const JHull *H, const double *c, double r) {
    double smax = -1e300;
    int k = 0;
    for (int t = 0; t < H->nt; t++) {
        double s = dt3(H->pl[t], c) - H->pl[t][3];
        if (s >= r) return;
        if (s > smax) {
            smax = s;
            k = t;
        }
    }
    double n[3], p[1][3], dep;
    if (smax <= 0) {
        for (int q = 0; q < 3; q++) {
            n[q] = -H->pl[k][q];
            p[0][q] = c[q] - H->pl[k][q] * smax;
        }
        dep = r - smax;
    } else {
        double best = 1e300, bq[3] = {0, 0, 0};
        for (int t = 0; t < H->nt; t++) {
            double q3[3], d[3];
            closestTri(c, H->v[H->t[t][0]], H->v[H->t[t][1]], H->v[H->t[t][2]], q3);
            sb3(q3, c, d);
            double L = dt3(d, d);
            if (L < best) {
                best = L;
                memcpy(bq, q3, sizeof bq);
            }
        }
        double L = sqrt(best);
        if (L >= r || L < 1e-12) return;
        for (int q = 0; q < 3; q++) {
            n[q] = (bq[q] - c[q]) / L;
            p[0][q] = bq[q];
        }
        dep = r - L;
    }
    accAdd(A, n, dep, (const double(*)[3])p, &dep, 1);
}

/* 상자 · 껍질 (분리축) */
static void boxHull2(Acc *A, const JHull *H, const double *c, const double *R, const double *hs) {
    double best = 1e300, bn[3] = {0, 1, 0};
#define AXIS(L_) \
    do { \
        double L[3] = {(L_)[0], (L_)[1], (L_)[2]}; \
        if (nz3(L) < 1e-9) break; \
        double mn = 1e300, mx = -1e300; \
        for (int i = 0; i < H->nv; i++) { \
            double s = dt3(H->v[i], L); \
            if (s < mn) mn = s; \
            if (s > mx) mx = s; \
        } \
        double bc = dt3(c, L), br = boxRad(R, hs, L), o1 = mx - (bc - br), o2 = (bc + br) - mn, o = fmin(o1, o2); \
        if (o <= 0) return; \
        if (o < best) { \
            best = o; \
            double sg = o1 < o2 ? -1 : 1; \
            bn[0] = L[0] * sg; \
            bn[1] = L[1] * sg; \
            bn[2] = L[2] * sg; \
        } \
    } while (0)
    for (int m = 0; m < H->nn; m++) AXIS(H->nrm[m]);
    for (int k = 0; k < 3; k++) {
        double u[3] = {R[k], R[3 + k], R[6 + k]};
        AXIS(u);
    }
    for (int e = 0; e < H->ne; e++) {
        double d[3];
        sb3(H->v[H->e[e][1]], H->v[H->e[e][0]], d);
        for (int k = 0; k < 3; k++) {
            double u[3] = {R[k], R[3 + k], R[6 + k]}, x[3];
            cr3(u, d, x);
            AXIS(x);
        }
    }
#undef AXIS
    /* bn = 상자 → 껍질 (덜 밀어도 되는 쪽) */
    double mnH = 1e300;
    for (int i = 0; i < H->nv; i++) mnH = fmin(mnH, dt3(H->v[i], bn));
    double mxB = dt3(c, bn) + boxRad(R, hs, bn), pts[24][3], pd[24];
    int np = 0;
    double tol = 1e-6 * (1 + hs[0] + hs[1] + hs[2]);
    for (int k = 0; k < 8 && np < 24; k++) { /* 껍질 안의 상자 꼭짓점 */
        double p[3];
        boxCorner(c, R, hs, k, p);
        int in = 1;
        for (int t = 0; t < H->nt && in; t++)
            if (dt3(H->pl[t], p) - H->pl[t][3] > tol) in = 0;
        if (in) {
            memcpy(pts[np], p, sizeof p);
            pd[np] = fmin(best, fmax(0, dt3(p, bn) - mnH));
            np++;
        }
    }
    for (int i = 0; i < H->nv && np < 24; i++)
        if (inBoxL(H->v[i], c, R, hs, tol)) {
            memcpy(pts[np], H->v[i], sizeof(double) * 3);
            pd[np] = fmin(best, fmax(0, mxB - dt3(H->v[i], bn)));
            np++;
        }
    if (!np) {
        boxClampL(H->c, c, R, hs, pts[0]);
        pd[0] = best;
        np = 1;
    } /* 모서리끼리 = 근사 하나 */
    accAdd(A, bn, best, (const double(*)[3])pts, pd, np);
}

static void ballBall(Acc *A, const double *s, const double *c, double r) {
    double d[3];
    sb3(s, c, d);
    double L = sqrt(dt3(d, d)), o = r + s[3] - L;
    if (o <= 0) return;
    double n[3] = {0, -1, 0}, p[1][3];
    if (L > 1e-12)
        for (int q = 0; q < 3; q++) n[q] = d[q] / L;
    for (int q = 0; q < 3; q++) p[0][q] = c[q] + n[q] * (r - o / 2);
    accAdd(A, n, o, (const double(*)[3])p, &o, 1);
}

static void boxBall(Acc *A, const double *s, const double *c, const double *R,
                    const double *hs) { /* 상자 (몸) · 공 조각 */
    double q3[3], n[3], p[1][3], dep;
    boxClampL(s, c, R, hs, q3);
    double d[3];
    sb3(s, q3, d);
    double L = sqrt(dt3(d, d));
    if (L > 1e-12) {
        if (L >= s[3]) return;
        for (int q = 0; q < 3; q++) {
            n[q] = d[q] / L;
            p[0][q] = q3[q];
        }
        dep = s[3] - L;
    } else { /* 공 가운데가 상자 안 */
        double e[3], l[3];
        sb3(s, c, e);
        int ax = 0;
        double bm = 1e300;
        for (int k = 0; k < 3; k++) {
            l[k] = R[k] * e[0] + R[3 + k] * e[1] + R[6 + k] * e[2];
            double m = hs[k] - fabs(l[k]);
            if (m < bm) {
                bm = m;
                ax = k;
            }
        }
        double sg = l[ax] >= 0 ? 1 : -1;
        for (int q = 0; q < 3; q++) {
            n[q] = R[q * 3 + ax] * sg;
            p[0][q] = s[q];
        }
        dep = bm + s[3];
    }
    accAdd(A, n, dep, (const double(*)[3])p, &dep, 1);
}

static void ballTri(Acc *A, const double *t, const double *c, double r) {
    double q3[3], d[3];
    closestTri(c, t, t + 3, t + 6, q3);
    sb3(q3, c, d);
    double L = sqrt(dt3(d, d));
    if (L >= r) return;
    double n[3], p[1][3], dep = r - L;
    if (L > 1e-12)
        for (int q = 0; q < 3; q++) n[q] = d[q] / L;
    else {
        double u[3], v[3];
        sb3(t + 3, t, u);
        sb3(t + 6, t, v);
        cr3(u, v, n);
        nz3(n);
        for (int q = 0; q < 3; q++) n[q] = -n[q];
    }
    memcpy(p[0], q3, sizeof q3);
    accAdd(A, n, dep, (const double(*)[3])p, &dep, 1);
}

static void boxTri(Acc *A, const double *t, const double *c, const double *R, const double *hs) {
    const double *v0 = t, *v1 = t + 3, *v2 = t + 6;
    double e[3][3], tn[3];
    sb3(v1, v0, e[0]);
    sb3(v2, v1, e[1]);
    sb3(v0, v2, e[2]);
    cr3(e[0], e[2], tn);
    if (nz3(tn) < 1e-300) return;
    double best = 1e300, bn[3] = {0, 1, 0};
#define AXT(L_) \
    do { \
        double L[3] = {(L_)[0], (L_)[1], (L_)[2]}; \
        if (nz3(L) < 1e-9) break; \
        double a = dt3(v0, L), b = dt3(v1, L), cc = dt3(v2, L), mn = fmin(a, fmin(b, cc)), mx = fmax(a, fmax(b, cc)); \
        double bc = dt3(c, L), br = boxRad(R, hs, L), o1 = mx - (bc - br), o2 = (bc + br) - mn, o = fmin(o1, o2); \
        if (o <= 0) return; \
        if (o < best) { \
            best = o; \
            double sg = o1 < o2 ? -1 : 1; \
            bn[0] = L[0] * sg; \
            bn[1] = L[1] * sg; \
            bn[2] = L[2] * sg; \
        } \
    } while (0)
    AXT(tn);
    for (int k = 0; k < 3; k++) {
        double u[3] = {R[k], R[3 + k], R[6 + k]};
        AXT(u);
    }
    for (int k = 0; k < 3; k++)
        for (int j = 0; j < 3; j++) {
            double u[3] = {R[k], R[3 + k], R[6 + k]}, x[3];
            cr3(u, e[j], x);
            AXT(x);
        }
#undef AXT
    double tc[3];
    for (int q = 0; q < 3; q++) tc[q] = (v0[q] + v1[q] + v2[q]) / 3;
    double mnT = fmin(dt3(v0, bn), fmin(dt3(v1, bn), dt3(v2, bn))), mxB = dt3(c, bn) + boxRad(R, hs, bn), pts[11][3],
           pd[11];
    int np = 0;
    double tol = 1e-6 * (1 + hs[0] + hs[1] + hs[2]);
    for (int i = 0; i < 3; i++)
        if (inBoxL(t + i * 3, c, R, hs, tol)) {
            memcpy(pts[np], t + i * 3, sizeof(double) * 3);
            pd[np] = fmin(best, fmax(0, mxB - dt3(t + i * 3, bn)));
            np++;
        }
    for (int k = 0; k < 8; k++) { /* 삼각형 기둥 안에서 삼각형 너머로 들어간 상자 꼭짓점 */
        double p[3];
        boxCorner(c, R, hs, k, p);
        double dp = dt3(p, bn) - mnT;
        if (dp <= 0) continue;
        int in = 1;
        double u0[3], u1[3], w[3];
        sb3(p, v0, w); /* 무게중심 좌표로 삼각형 안쪽인지 */
        sb3(v1, v0, u0);
        sb3(v2, v0, u1);
        double d00 = dt3(u0, u0), d01 = dt3(u0, u1), d11 = dt3(u1, u1), d20 = dt3(w, u0), d21 = dt3(w, u1),
               den = d00 * d11 - d01 * d01;
        if (fabs(den) < 1e-300) continue;
        double bv = (d11 * d20 - d01 * d21) / den, bw = (d00 * d21 - d01 * d20) / den;
        if (bv < -1e-6 || bw < -1e-6 || bv + bw > 1 + 1e-6) in = 0;
        if (in && np < 11) {
            memcpy(pts[np], p, sizeof p);
            pd[np] = fmin(best, dp);
            np++;
        }
    }
    if (!np) {
        boxClampL(tc, c, R, hs, pts[0]);
        pd[0] = best;
        np = 1;
    }
    accAdd(A, bn, best, (const double(*)[3])pts, pd, np);
}

int jp_contacts(JPoly *p, int body, const double *c, const double *R, const double *hs, double r, double *n,
                double *dep, double (*pts)[3], double *pd) {
    double blo[3], bhi[3];
    if (body == 2)
        for (int q = 0; q < 3; q++) {
            blo[q] = c[q] - r;
            bhi[q] = c[q] + r;
        }
    else {
        double e[3] = {1, 0, 0};
        for (int q = 0; q < 3; q++) {
            e[0] = e[1] = e[2] = 0;
            e[q] = 1;
            double rr = boxRad(R, hs, e);
            blo[q] = c[q] - rr;
            bhi[q] = c[q] + rr;
        }
    }
    for (int q = 0; q < 3; q++)
        if (bhi[q] < p->lo[q] || blo[q] > p->hi[q]) return 0;
    Acc A;
    memset(&A, 0, sizeof A);
    A.pts = pts;
    A.pd = pd;
    for (int k = 0; k < p->nh; k++) {
        const JHull *H = &p->h[k];
        int sep = 0;
        for (int q = 0; q < 3; q++)
            if (bhi[q] < H->lo[q] || blo[q] > H->hi[q]) sep = 1;
        if (sep) continue;
        if (body == 2) ballHull(&A, H, c, r);
        else boxHull2(&A, H, c, R, hs);
    }
    for (int k = 0; k < p->ns; k++) {
        if (body == 2) ballBall(&A, p->s[k], c, r);
        else boxBall(&A, p->s[k], c, R, hs);
    }
    for (int k = 0; k < p->nt; k++) {
        const float *b = p->tb[k];
        if (bhi[0] < b[0] || blo[0] > b[3] || bhi[1] < b[1] || blo[1] > b[4] || bhi[2] < b[2] || blo[2] > b[5])
            continue;
        if (body == 2) ballTri(&A, p->t[k], c, r);
        else boxTri(&A, p->t[k], c, R, hs);
    }
    if (!A.np) return 0;
    double L = nz3(A.N);
    if (L < 1e-12) {
        A.N[0] = A.N[2] = 0;
        A.N[1] = -1;
    }
    memcpy(n, A.N, sizeof A.N);
    *dep = A.dep;
    return A.np;
}
