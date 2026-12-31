/* o4_shape.c — 도형 · 3D 글자 · 부드럽게
 * oje.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 등치면 (Fluwery 액체 표면 · 0.9.3c) — 격자 f (nx × ny × nz 점 · x 가 가장 빠름 · 점 사이 cs · 첫 점 org) 에서 iso
 *   보다 큰 쪽이 안
 *   칸마다 0–7 대각선을 같이 쓰는 사면체 6 개로 나눠 (marching tetrahedra · 표가 필요 없고 이웃 칸과 틈이 없음)
 *     삼각형을 out 에 (꼭짓점 셋씩 · 밖에서 볼 때 시계 반대)
 *   돌려주는 값 = 삼각형 수 (maxTri 에서 멈춤) */
static void isoV(const double *p, const double *q, double a, double b, double iso, double *o) {
    double t = fabs(b - a) > 1e-12 ? (iso - a) / (b - a) : 0.5;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    for (int k = 0; k < 3; k++) o[k] = p[k] + (q[k] - p[k]) * t;
}

static int isoTri(double (*out)[3], int n, int maxTri, const double *a, const double *b, const double *c,
                  const double *in) {
    if (n >= maxTri) return n;
    double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]},
           nr[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    /* 안쪽 방향 = 밖 꼭짓점 가운데 → 안 꼭짓점 가운데 (예전: 안 꼭짓점 가운데 − 삼각형 가운데 — 비틀린 사각형의
     * 반쪽은 가끔 거꾸로 → 기본 그리기에서 뒷면으로 빠져 구멍) */
    const double *d = in;
    if (nr[0] * nr[0] + nr[1] * nr[1] + nr[2] * nr[2] < 1e-24) return n;
    int flip = nr[0] * d[0] + nr[1] * d[1] + nr[2] * d[2] > 0; /* 법선이 안쪽을 보면 뒤집음 */
    memcpy(out[n * 3], a, sizeof(double) * 3);
    memcpy(out[n * 3 + 1], flip ? c : b, sizeof(double) * 3);
    memcpy(out[n * 3 + 2], flip ? b : c, sizeof(double) * 3);
    return n + 1;
}

int m3_iso(const float *f, int nx, int ny, int nz, float iso, const double *org, double cs, double (*out)[3],
           int maxTri) {
    static const int TET[6][4] = {{0, 1, 3, 7}, {0, 3, 2, 7}, {0, 2, 6, 7}, {0, 6, 4, 7}, {0, 4, 5, 7}, {0, 5, 1, 7}};
    int n = 0;
    for (int z = 0; z + 1 < nz; z++)
        for (int y = 0; y + 1 < ny; y++)
            for (int x = 0; x + 1 < nx; x++) {
                const float *f0 = f + x + (long)nx * (y + (long)ny * z);
                long sy = nx, sz = (long)nx * ny;
                float fv[8] = {f0[0], f0[1], f0[sy], f0[sy + 1], f0[sz], f0[sz + 1], f0[sz + sy], f0[sz + sy + 1]};
                int in8 = 0;
                for (int c = 0; c < 8; c++) in8 += fv[c] > iso;
                if (in8 == 0 || in8 == 8) continue; /* 빈 칸 · 꽉 찬 칸은 꼭짓점 자리도 셈하지 않음 (대부분의 칸) */
                double val[8], P[8][3];
                for (int c = 0; c < 8; c++) {
                    val[c] = fv[c];
                    P[c][0] = org[0] + (x + (c & 1)) * cs;
                    P[c][1] = org[1] + (y + ((c >> 1) & 1)) * cs;
                    P[c][2] = org[2] + (z + ((c >> 2) & 1)) * cs;
                }
                for (int t = 0; t < 6; t++) {
                    int id[4], ni = 0, no = 0, I[4], O[4];
                    for (int k = 0; k < 4; k++) {
                        id[k] = TET[t][k];
                        if (val[id[k]] > iso) I[ni++] = id[k];
                        else O[no++] = id[k];
                    }
                    if (ni == 0 || ni == 4) continue;
                    double in[3] = {0, 0, 0};
                    for (int k = 0; k < ni; k++)
                        for (int q = 0; q < 3; q++) in[q] += P[I[k]][q] / ni;
                    for (int k = 0; k < no; k++)
                        for (int q = 0; q < 3; q++) in[q] -= P[O[k]][q] / no;
                    if (ni == 1 || ni == 3) { /* 한 꼭짓점만 안 (또는 밖) = 삼각형 하나 */
                        int s = ni == 1 ? I[0] : O[0];
                        const int *R = ni == 1 ? O : I;
                        double e[3][3];
                        for (int k = 0; k < 3; k++) isoV(P[s], P[R[k]], val[s], val[R[k]], iso, e[k]);
                        n = isoTri(out, n, maxTri, e[0], e[1], e[2], in);
                    } else { /* 둘 안 · 둘 밖 = 사각형 (삼각형 둘) */
                        double e0[3], e1[3], e2[3], e3[3];
                        isoV(P[I[0]], P[O[0]], val[I[0]], val[O[0]], iso, e0);
                        isoV(P[I[0]], P[O[1]], val[I[0]], val[O[1]], iso, e1);
                        isoV(P[I[1]], P[O[1]], val[I[1]], val[O[1]], iso, e2);
                        isoV(P[I[1]], P[O[0]], val[I[1]], val[O[0]], iso, e3);
                        n = isoTri(out, n, maxTri, e0, e1, e2, in);
                        n = isoTri(out, n, maxTri, e0, e2, e3, in);
                    }
                    if (n >= maxTri) return n;
                }
            }
    return n;
}

/* ---------- 부드러운 모델링 — shapes.h (ModelList 미리보기와 같은 코드) ---------- */
#include "../shapes.h"

/* 다각형 메쉬 → 모델 (면 = 부채꼴 삼각형 · 부분 = 면의 부분 번호 · 모서리 법선 = 부드러운 음영용) — pm 은 모델이 가짐
 * (세분화의 바탕) */
static Model3 *m3FromPM(ShPM *pm, const char *name) {
    MB b;
    Model3 *m = mbNew(name, &b);
    for (int i = 0; i < pm->nv; i++) mbV(&b, pm->v[i][0], pm->v[i][1], pm->v[i][2]);
    int np = pm->np > 0 ? pm->np : 1;
    for (int k = 0; k < np; k++) mbPart(&b, NULL);
    int nt = shTriCount(pm);
    float(*cn)[9] = jb_alloc(sizeof(float) * 9 * (nt ? nt : 1));
    shCornerNormals(pm, cn, SH_CREASE);
    int t = 0, *cnt = jb_calloc(sizeof(int) * np);
    for (int f = 0; f < pm->nf; f++) {
        int a = pm->fo[f], e = pm->fo[f + 1], P = pm->fp[f] < np ? pm->fp[f] : 0;
        for (int k = a + 1; k + 1 < e; k++) {
            float uv[6] = {pm->uv[a][0], pm->uv[a][1], pm->uv[k][0], pm->uv[k][1], pm->uv[k + 1][0], pm->uv[k + 1][1]};
            mbTri(&b, P, pm->fc[a], pm->fc[k], pm->fc[k + 1], uv);
            Part3 *p = &m->p[P];
            if (cnt[P] < b.capt[P]) {
                cnt[P] = b.capt[P];
                p->nrm = jb_realloc(p->nrm, sizeof(float) * 9 * cnt[P]);
            }
            memcpy(p->nrm[p->ntri - 1], cn[t], sizeof(float) * 9);
            t++;
        }
    }
    free(cn);
    free(cnt);
    free(b.capt);
    ShPM *keep = jb_alloc(sizeof(ShPM));
    *keep = *pm;
    m->src = keep; /* pm 의 메모리를 넘겨받음 */
    return m;
}

/* 도형 이름 → 모양 (prm = 값 · 빠진 값은 기본) */
Model3 *m3_shape(const char *kind, const double *prm, int np, char *err, int en) {
    double p[4];
    for (int i = 0; i < 4; i++) p[i] = i < np ? prm[i] : NAN;
#define PI_(i, d) (isfinite(p[i]) ? (int)p[i] : (d))
#define PD_(i, d) (isfinite(p[i]) ? p[i] : (d))
    ShPM pm;
    shInit(&pm);
    const char *k = kind;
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
    else {
        shFree(&pm);
        snprintf(
            err, en,
            "'%s' 은(는) 없는 도형입니다 (cylinder · cone · pyramid · capsule · torus · hemisphere · wedge · icosphere · "
            "stairs · tube · arch · roundbox)",
            kind);
        return NULL;
    }
#undef PI_
#undef PD_
    Model3 *m = m3FromPM(&pm, "shape");
    m->shape = jb_in(kind);
    for (int i = 0; i < 4; i++) m->prm[i] = p[i];
    return m;
}

Model3 *m3_lathe(const double (*pr)[2], int n, int seg) {
    ShPM pm;
    shInit(&pm);
    shLathe(&pm, pr, n, seg);
    return m3FromPM(&pm, "lathe");
}

Model3 *m3_extrude(const double (*P)[2], int np, const int *lo, const int *ln, int nl, double d) {
    ShPM pm;
    shInit(&pm);
    shExtrude(&pm, P, np, lo, ln, nl, d);
    return m3FromPM(&pm, "extrude");
}

/* 3D 글자: 글자 가림 (W × H · 아래로 y) 의 0.5 경계를 marching squares 로 고리로 이어 · 바깥 고리마다 안의 구멍과
 * 함께 돌출 · sc = 화소 → 세계 · d = 두께 */
static double t3dSeg(const double *a, const double *b, const double *p) {
    double dx = b[0] - a[0], dy = b[1] - a[1], L = dx * dx + dy * dy,
           t = L > 0 ? ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / L : 0;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    double ex = a[0] + t * dx - p[0], ey = a[1] + t * dy - p[1];
    return ex * ex + ey * ey;
}

static void t3dDP(const double (*P)[2], int i0, int i1, double tol2, char *keep) { /* Douglas-Peucker */
    if (i1 <= i0 + 1) return;
    double best = -1;
    int bi = -1;
    for (int i = i0 + 1; i < i1; i++) {
        double e = t3dSeg(P[i0], P[i1], P[i]);
        if (e > best) {
            best = e;
            bi = i;
        }
    }
    if (best > tol2) {
        keep[bi] = 1;
        t3dDP(P, i0, bi, tol2, keep);
        t3dDP(P, bi, i1, tol2, keep);
    }
}

static int t3dIn(const double (*P)[2], int lo, int n, double x, double y) {
    int c = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        const double *a = P[lo + i], *b = P[lo + j];
        if ((a[1] > y) != (b[1] > y) && x < (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) + a[0]) c = !c;
    }
    return c;
}

Model3 *m3_text3d(const float *m0, int W0, int H0, double sc, double d) {
    int W = W0 + 2, H = H0 + 2;
    float *m = (float *)calloc((size_t)W * H, sizeof(float));
    for (int y = 0; y < H0; y++) memcpy(m + (size_t)(y + 1) * W + 1, m0 + (size_t)y * W0, sizeof(float) * W0);
    size_t NK = (size_t)W * H * 2;
    int *nx = (int *)malloc(sizeof(int) * NK);
    for (size_t k = 0; k < NK; k++) nx[k] = -1;
    const float th = 0.5f;
#define HK(x, y) (((y) * W + (x)) * 2)
#define VK(x, y) (((y) * W + (x)) * 2 + 1)
    for (int y = 0; y < H - 1; y++)
        for (int x = 0; x < W - 1; x++) {
            float a = m[y * W + x], b = m[y * W + x + 1], c = m[(y + 1) * W + x + 1], dd = m[(y + 1) * W + x];
            int cs = (a >= th) | (b >= th) << 1 | (c >= th) << 2 | (dd >= th) << 3;
            if (cs == 0 || cs == 15) continue;
            int T = HK(x, y), B = HK(x, y + 1), L = VK(x, y), R = VK(x + 1, y), ctr = (a + b + c + dd) / 4 >= th;
            switch (cs) {
                case 1: nx[L] = T; break;
                case 2: nx[T] = R; break;
                case 4: nx[R] = B; break;
                case 8: nx[B] = L; break;
                case 3: nx[L] = R; break;
                case 6: nx[T] = B; break;
                case 12: nx[R] = L; break;
                case 9: nx[B] = T; break;
                case 7: nx[L] = B; break;
                case 11: nx[B] = R; break;
                case 13: nx[R] = T; break;
                case 14: nx[T] = L; break;
                case 5:
                    if (ctr) {
                        nx[R] = T;
                        nx[L] = B;
                    } else {
                        nx[L] = T;
                        nx[R] = B;
                    }
                    break;
                case 10:
                    if (ctr) {
                        nx[T] = L;
                        nx[B] = R;
                    } else {
                        nx[T] = R;
                        nx[B] = L;
                    }
                    break;
            }
        }
    double(*P)[2] = NULL;
    int np = 0, cp = 0, *lo = NULL, *ln = NULL, nr = 0, cr = 0;
    double(*Q)[2] = NULL;
    int cq = 0;
    for (size_t k0 = 0; k0 < NK; k0++) {
        if (nx[k0] < 0) continue;
        int nq = 0;
        size_t k = k0;
        while (nx[k] >= 0) {
            int e = (int)(k >> 1), x = e % W, y = e / W, v = k & 1;
            double px, py;
            float p0 = m[y * W + x], p1 = v ? m[(y + 1) * W + x] : m[y * W + x + 1];
            double t = p1 != p0 ? (th - p0) / (p1 - p0) : 0.5;
            if (v) {
                px = x;
                py = y + t;
            } else {
                px = x + t;
                py = y;
            }
            if (nq == cq) {
                cq = cq ? cq * 2 : 256;
                Q = realloc(Q, sizeof *Q * cq);
            }
            Q[nq][0] = (px - 1 - W0 / 2.0) * sc;
            Q[nq][1] = -(py - 1 - H0 / 2.0) * sc;
            nq++;
            int nn = nx[k];
            nx[k] = -1;
            k = (size_t)nn;
        }
        if (nq < 3) continue;
        char *keep = (char *)calloc(nq + 1, 1);
        keep[0] = 1;
        int mid = nq / 2;
        keep[mid] = 1;
        double(*R2)[2] = malloc(sizeof *R2 * (nq + 1));
        memcpy(R2, Q, sizeof *Q * nq);
        R2[nq][0] = Q[0][0];
        R2[nq][1] = Q[0][1];
        keep[nq] = 1;
        double tol = 0.35 * sc;
        t3dDP((const double(*)[2])R2, 0, mid, tol * tol, keep);
        t3dDP((const double(*)[2])R2, mid, nq, tol * tol, keep);
        int kept = 0;
        for (int i = 0; i < nq; i++) kept += keep[i];
        if (kept >= 3) {
            if (nr == cr) {
                cr = cr ? cr * 2 : 32;
                lo = realloc(lo, sizeof(int) * cr);
                ln = realloc(ln, sizeof(int) * cr);
            }
            lo[nr] = np;
            ln[nr] = kept;
            nr++;
            for (int i = 0; i < nq; i++)
                if (keep[i]) {
                    if (np == cp) {
                        cp = cp ? cp * 2 : 512;
                        P = realloc(P, sizeof *P * cp);
                    }
                    P[np][0] = R2[i][0];
                    P[np][1] = R2[i][1];
                    np++;
                }
        }
        free(keep);
        free(R2);
    }
#undef HK
#undef VK
    free(Q);
    free(nx);
    free(m);
    ShPM pm;
    shInit(&pm);
    if (nr) {
        double *ar = (double *)malloc(sizeof(double) * nr);
        double sgn = 0;
        /* 가장 큰 고리 = 바깥 → 그 부호가 바깥 */
        for (int r = 0; r < nr; r++) {
            double a = 0;
            for (int i = 0, j = ln[r] - 1; i < ln[r]; j = i++)
                a += P[lo[r] + j][0] * P[lo[r] + i][1] - P[lo[r] + i][0] * P[lo[r] + j][1];
            ar[r] = a / 2;
            if (fabs(ar[r]) > fabs(sgn)) sgn = ar[r];
        }
        int *own = (int *)malloc(sizeof(int) * nr);
        for (int r = 0; r < nr; r++) {
            own[r] = -1;
            if ((ar[r] > 0) == (sgn > 0)) continue;
            double best = 1e300;
            for (int o = 0; o < nr; o++)
                if ((ar[o] > 0) == (sgn > 0) && fabs(ar[o]) < best && fabs(ar[o]) > fabs(ar[r]) &&
                    t3dIn((const double(*)[2])P, lo[o], ln[o], P[lo[r]][0], P[lo[r]][1])) {
                    best = fabs(ar[o]);
                    own[r] = o;
                }
        }
        int *L2 = (int *)malloc(sizeof(int) * nr), *N2 = (int *)malloc(sizeof(int) * nr);
        /* 바깥 고리 하나 + 그 구멍들만 앞에서부터 모음 (shExtrude 는 받은 점을 다 꼭짓점으로 씀) */
        double(*G)[2] = malloc(sizeof *G * (np + 1));
        for (int o = 0; o < nr; o++) {
            if ((ar[o] > 0) != (sgn > 0)) continue;
            int k = 0, ng = 0;
            for (int r = -1; r < nr; r++) {
                int q = r < 0 ? o : r;
                if (r >= 0 && own[r] != o) continue;
                L2[k] = ng;
                N2[k++] = ln[q];
                memcpy(G + ng, P + lo[q], sizeof *G * ln[q]);
                ng += ln[q];
            }
            shExtrude(&pm, (const double(*)[2])G, ng, L2, N2, k, d);
        }
        free(G);
        free(ar);
        free(own);
        free(L2);
        free(N2);
    }
    free(P);
    free(lo);
    free(ln);
    return m3FromPM(&pm, "text3d");
}

Model3 *m3_blob(const double (*bl)[4], int n, int res) {
    ShPM pm;
    shInit(&pm);
    shBlob(&pm, bl, n, res);
    Model3 *m = m3FromPM(&pm, "blob");
    m->relive = 1;
    return m;
}

static void m3_forget(Model3 *base);

/* 메타볼 애니메이션: dst 의 내용을 src 로 바꾸고 src 껍데기는 버림 — dst 주소는 그대로 (오브젝트 · 복제본이 같은 것을
 * 가리켜도 안전 · 프레임마다 새 모델이 쌓이지 않음) */
void m3_refill(Model3 *dst, Model3 *src) {
    for (int i = 0; i < dst->np; i++) {
        free(dst->p[i].t);
        free(dst->p[i].uv);
        free(dst->p[i].nrm);
    }
    free(dst->p);
    free(dst->v);
    if (dst->src) {
        shFree((ShPM *)dst->src);
        free(dst->src);
    }
    m3_forget(dst);
    *dst = *src;
    free(src);
}

/* oje.setSurface — 꼭짓점 · 면 (번호 3 개 이상 · 1 부터) · 부분 하나 · UV = 상자 감기 */
Model3 *m3_surface(Value verts, Value faces, char *err, int en) {
    if (verts.k != V_LIST || faces.k != V_LIST) {
        snprintf(err, en, "꼭짓점 · 면은 compound ([[x, y, z], …] · [[1, 2, 3, 4], …]) 입니다");
        return NULL;
    }
    ShPM pm;
    shInit(&pm);
    for (int i = 0; i < verts.u.l->n; i++) {
        Value *x = &verts.u.l->items[i];
        if (x->k == V_MAT && x->u.m->r == 1 && x->u.m->c == 3) {
            shV(&pm, x->u.m->d[0], x->u.m->d[1], x->u.m->d[2]);
            continue;
        }
        if (x->k == V_LIST && x->u.l->n == 3 && x->u.l->items[0].k == V_NUM && x->u.l->items[1].k == V_NUM &&
            x->u.l->items[2].k == V_NUM) {
            shV(&pm, x->u.l->items[0].u.n, x->u.l->items[1].u.n, x->u.l->items[2].u.n);
            continue;
        }
        shFree(&pm);
        snprintf(err, en, "꼭짓점 %d 번이 [x, y, z] 가 아닙니다", i + 1);
        return NULL;
    }
    int ix[256];
    for (int i = 0; i < faces.u.l->n; i++) {
        Value *f = &faces.u.l->items[i];
        int n = 0;
        if (f->k == V_MAT && f->u.m->r == 1 && f->u.m->c >= 3) {
            n = f->u.m->c > 256 ? 256 : f->u.m->c;
            for (int q = 0; q < n; q++) ix[q] = (int)f->u.m->d[q];
        } else if (f->k == V_LIST && f->u.l->n >= 3) {
            n = f->u.l->n > 256 ? 256 : f->u.l->n;
            for (int q = 0; q < n; q++) ix[q] = f->u.l->items[q].k == V_NUM ? (int)f->u.l->items[q].u.n : 0;
        } else {
            shFree(&pm);
            snprintf(err, en, "면 %d 번은 꼭짓점 번호 3 개 이상입니다", i + 1);
            return NULL;
        }
        for (int q = 0; q < n; q++) {
            if (ix[q] < 1 || ix[q] > pm.nv) {
                shFree(&pm);
                snprintf(err, en, "면 %d 번의 꼭짓점 번호 %d 이(가) 없습니다 (1 ~ %d)", i + 1, ix[q], pm.nv);
                return NULL;
            }
            ix[q]--;
        }
        shF(&pm, 0, n, ix, NULL);
    }
    if (!pm.nf) {
        shFree(&pm);
        snprintf(err, en, "면이 없습니다");
        return NULL;
    }
    shBoxUV(&pm);
    return m3FromPM(&pm, "surface");
}

/* 세분화 · 부드러운 음영 (oje.setSmooth) — 같은 바탕 · 같은 단계는 한 번만 만듦 (공 20 개를 부드럽게 해도 한 벌) */
typedef struct {
    Model3 *base, *out;
    int level;
} SmC;

static SmC *SMC;
static int nSMC;

/* 바탕이 바뀌면 세분화 기억을 지움 (예전 결과는 그 오브젝트가 아직 쓰고 있을 수 있어 놓지 않음) */
static void m3_forget(Model3 *base) {
    int w = 0;
    for (int i = 0; i < nSMC; i++)
        if (SMC[i].base != base) SMC[w++] = SMC[i];
    nSMC = w;
}

static void m3ToPM(Model3 *base, ShPM *out);

Model3 *m3_smooth(Model3 *base, int level) {
    if (level < 0) level = 0;
    if (level > 4) level = 4;
    for (int i = 0; i < nSMC; i++)
        if (SMC[i].base == base && SMC[i].level == level) return SMC[i].out;
    ShPM pm;
    m3ToPM(base, &pm);
    /* 너무 크면 거기서 멈춤 */
    for (int l = 0; l < level; l++) {
        if (pm.nc > 400000) break;
        ShPM o;
        shSubdiv(&pm, &o);
        shFree(&pm);
        pm = o;
    }
    Model3 *m = m3FromPM(&pm, base->name);
    m->shape = base->shape;
    memcpy(m->prm, base->prm, sizeof m->prm);
    for (int k = 0; k < m->np && k < base->np; k++) {
        memcpy(m->p[k].color, base->p[k].color, sizeof m->p[k].color);
        m->p[k].texPath = base->p[k].texPath;
        m->p[k].pm = base->p[k].pm;
    }
    SMC = jb_realloc(SMC, sizeof(SmC) * (nSMC + 1));
    SMC[nSMC].base = base;
    SMC[nSMC].level = level;
    SMC[nSMC].out = m;
    nSMC++;
    return m;
}

/* oje.setFaceCurve — 바탕에 면 곡선 n 개 (면 · 높이 · 이징) 를 차례로 준 새 모델 (바탕은 그대로 · 다른 오브젝트가
 *   같은 모델을 써도 안전)
 *   coarse = 세분화할 것 (고리 2 · 나눔 1 → 세분화가 둥근 혹으로 폄) · 아니면 촘촘하게 (고리 6 · 나눔 4) · NULL = 면
 *     번호가 없음 (nfaces = 바탕의 면 수) */
Model3 *m3_bulges(Model3 *base, const float *cv, int n, int coarse, int *nfaces) {
    ShPM pm;
    m3ToPM(base, &pm);
    if (nfaces) *nfaces = pm.nf;
    for (int k = 0; k < n; k++)
        if (cv[k * 3] < 0 || cv[k * 3] > pm.nf) {
            shFree(&pm);
            return NULL;
        }
    for (int k = 0; k < n; k++) {
        ShPM o;
        shBulge(&pm, &o, (int)cv[k * 3], cv[k * 3 + 1], (int)cv[k * 3 + 2], coarse ? 2 : 6, coarse ? 1 : 4);
        shFree(&pm);
        pm = o;
    }
    Model3 *m = m3FromPM(&pm, base->name);
    m->shape = base->shape;
    memcpy(m->prm, base->prm, sizeof m->prm);
    for (int k = 0; k < m->np && k < base->np; k++) {
        memcpy(m->p[k].color, base->p[k].color, sizeof m->p[k].color);
        m->p[k].texPath = base->p[k].texPath;
        m->p[k].pm = base->p[k].pm;
    }
    return m;
}

static void m3ToPM(Model3 *base, ShPM *out) {
    ShPM pm;
    if (base->src) {
        ShPM *s = base->src;
        shInit(&pm);
        for (int i = 0; i < s->nv; i++) shV(&pm, s->v[i][0], s->v[i][1], s->v[i][2]);
        for (int f = 0; f < s->nf; f++) {
            int a = s->fo[f];
            shF(&pm, s->fp[f], s->fo[f + 1] - a, s->fc + a, (const float *)s->uv[a]);
        }
        pm.np = s->np;
    } else { /* 삼각형 모델 (큐브 · 공 · .obj · setMesh) → 다각형 (같은 평면 이웃 둘 = 사각형) */
        int nt = 0;
        for (int k = 0; k < base->np; k++) nt += base->p[k].ntri;
        int(*t)[3] = jb_alloc(sizeof(int) * 3 * (nt ? nt : 1));
        float(*uv)[6] = jb_alloc(sizeof(float) * 6 * (nt ? nt : 1));
        int *pt = jb_alloc(sizeof(int) * (nt ? nt : 1)), q = 0;
        for (int k = 0; k < base->np; k++)
            for (int i = 0; i < base->p[k].ntri; i++) {
                memcpy(t[q], base->p[k].t[i], sizeof(int) * 3);
                if (base->p[k].uv) memcpy(uv[q], base->p[k].uv[i], sizeof(float) * 6);
                else memset(uv[q], 0, sizeof(float) * 6);
                pt[q] = k;
                q++;
            }
        shFromTris(&pm, base->nv, (const double(*)[3])base->v, nt, (const int(*)[3])t, (const float(*)[6])uv, pt);
        pm.np = base->np;
        free(t);
        free(uv);
        free(pt);
    }
    *out = pm;
}
