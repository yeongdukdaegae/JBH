/* Terra 동굴 (tra.addCave · obJector)
 *   부피 = 희소 3D 칸 (16³ 조각 · 해시) — 점마다 파낸 값 c (부호 있는 거리 · 양수 = 파낸 공기 · 손대지 않은 곳 = far = −4 칸)
 *   바위 밀도 D = max(min(ts, −c), −c − 8 칸) — ts = 바탕 (지형 높이 − y · 바위 덩어리면 상자 안 거리 · 안 양수) · D
 *     > 0 = 바위 · D < 0 = 공기 · 겉면 = D 0
 *     c 가 −8 칸보다 낮으면 바탕과 상관없이 바위 (덧붙인 바위 · 땅 위 처마 · 아치 — 메우기가 땅 위에서도 됨 · c 는
 *       −12 ~ +4 칸)
 *   메쉬 = 조각마다 마칭 사면체 (oje.c m3_iso 와 같은 표) · 파냄이 이기는 삼각형만 (땅 겉은 지형이 그림) + 입구 (지형
 *     구멍 칸) 의 땅 겉
 *   하늘빛 = 공기 점끼리 너비 우선 (땅 위 공기에서 시작 · 거리 L 마다 e 배 어두워짐) · 지형 구멍 = 땅 바로 아래가 파낸 칸 */
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

Cave **CAVES;
int nCAVES;
int CAVE_VER;
#define CN 16
#define CN3 (CN * CN * CN)
#define CAVE_L 5.0 /* 하늘빛이 e 배 어두워지는 거리 (세계 단위) */

static unsigned hk(int a, int b, int c) {
    return (unsigned)a * 73856093u ^ (unsigned)b * 19349663u ^ (unsigned)c * 83492791u;
}

static void reHash(Cave *C) {
    int cap = C->hcap ? C->hcap : 64;
    while (cap < C->nch * 2 + 2) cap *= 2;
    free(C->ht);
    C->ht = jb_calloc(sizeof(int) * cap);
    C->hcap = cap;
    for (int n = 0; n < C->nch; n++) {
        CaveCh *h = C->ch[n];
        unsigned q = hk(h->ci, h->cj, h->ck) & (cap - 1);
        while (C->ht[q]) q = (q + 1) & (cap - 1);
        C->ht[q] = n + 1;
    }
}

CaveCh *cave_chunk(Cave *C, int ci, int cj, int ck, int make) {
    if (C->hcap) {
        unsigned q = hk(ci, cj, ck) & (C->hcap - 1);
        while (C->ht[q]) {
            CaveCh *h = C->ch[C->ht[q] - 1];
            if (h->ci == ci && h->cj == cj && h->ck == ck) return h;
            q = (q + 1) & (C->hcap - 1);
        }
    }
    if (!make) return NULL;
    CaveCh *h = jb_calloc(sizeof(CaveCh));
    h->ci = ci;
    h->cj = cj;
    h->ck = ck;
    h->c = jb_alloc(sizeof(float) * CN3);
    h->sky = jb_calloc(CN3);
    for (int i = 0; i < CN3; i++) h->c[i] = (float)C->far;
    if (C->nch == C->capch) {
        C->capch = C->capch ? C->capch * 2 : 32;
        C->ch = jb_realloc(C->ch, sizeof(CaveCh *) * C->capch);
    }
    C->ch[C->nch++] = h;
    if (C->nch * 2 + 2 > C->hcap) reHash(C);
    else {
        unsigned q = hk(ci, cj, ck) & (C->hcap - 1);
        while (C->ht[q]) q = (q + 1) & (C->hcap - 1);
        C->ht[q] = C->nch;
    }
    return h;
}

static unsigned CAVE_GEN = 1; /* 조각을 풀거나 옮기면 올림 · 스레드마다의 마지막 조각 캐시를 무효로 */
static JB_TLS CaveCh *tlLast;
static JB_TLS const Cave *tlC;
static JB_TLS unsigned tlGen;

static inline CaveCh *chGet(Cave *C, int ci, int cj,
                            int ck) { /* 스레드마다 마지막 조각 (그림자 광선을 여러 스레드로) */
    CaveCh *h = tlLast;
    if (h && tlC == C && tlGen == CAVE_GEN && h->ci == ci && h->cj == cj && h->ck == ck) return h;
    h = cave_chunk(C, ci, cj, ck, 0);
    if (h) {
        tlLast = h;
        tlC = C;
        tlGen = CAVE_GEN;
    }
    return h;
}

static inline float cvGet(Cave *C, int i, int j, int k) {
    CaveCh *h = chGet(C, i >> 4, j >> 4, k >> 4);
    if (!h) return (float)C->far;
    return h->c[(i & 15) + CN * ((j & 15) + CN * (k & 15))];
}

static inline int skyGet(Cave *C, int i, int j, int k) {
    CaveCh *h = cave_chunk(C, i >> 4, j >> 4, k >> 4, 0);
    if (!h) return -1;
    return h->sky[(i & 15) + CN * ((j & 15) + CN * (k & 15))];
}

Cave *cave_of(const char *id) {
    for (int i = 0; i < nCAVES; i++)
        if (CAVES[i]->id == id) return CAVES[i];
    return NULL;
}

Cave *cave_new(const char *id, Terra *T, double cs) {
    Cave *C = cave_of(id);
    if (C) {
        for (int n = 0; n < C->nch; n++) {
            free(C->ch[n]->c);
            free(C->ch[n]->sky);
            free(C->ch[n]);
        }
        C->nch = 0;
        free(C->ht);
        C->ht = NULL;
        C->hcap = 0;
        C->last = NULL;
        CAVE_GEN++;
    } else {
        C = jb_calloc(sizeof(Cave));
        CAVES = jb_realloc(CAVES, sizeof(Cave *) * (nCAVES + 1));
        CAVES[nCAVES++] = C;
        C->id = id;
        C->tex[0] = "terra/rock.png";
        C->tex[1] = "terra/gravel.png";
        C->tex[2] = "terra/rock.png";
        C->tile[0] = C->tile[1] = C->tile[2] = 4;
    }
    C->T = T;
    C->cs = cs;
    C->far = -4 * cs;
    C->lo = -12 * cs;
    C->solid = 0;
    C->nrooms = 0;
    C->ver++;
    return C;
}

static double tsAt(const Terra *T, double x, double y, double z) {
    double h;
    if (!T || !ter_at(T, x, z, &h, NULL)) return -1e9;
    return h - y;
}

double cave_base(const Cave *C, double x, double y, double z) {
    if (C->T) return tsAt(C->T, x, y, z);
    if (C->solid == 2) return 1e6; /* 바위 월드 (tra.addCave("", …)) — 어디나 바위 */
    if (C->solid) {
        double p[3] = {x, y, z}, m = 1e30;
        for (int a = 0; a < 3; a++) m = fmin(m, C->bh[a] - fabs(p[a] - C->bc[a]));
        return m;
    }
    return -1e9;
}

double cave_den(const Cave *C, double base, double c) { return fmax(fmin(base, -c), -c - 8 * C->cs); }

#define TOUCH(C_, v_) ((v_) > (C_)->far * 0.97 || (v_) < (C_)->far * 1.03) /* 손댄 칸 (파냄 또는 덧붙임) */

void cave_room_add(Cave *C, const double *c, const double *r) {
    if (C->nrooms == C->croom) {
        C->croom = C->croom ? C->croom * 2 : 16;
        C->rooms = jb_realloc(C->rooms, sizeof(double) * 6 * C->croom);
    }
    for (int a = 0; a < 3; a++) {
        C->rooms[C->nrooms][a] = c[a];
        C->rooms[C->nrooms][3 + a] = r[a];
    }
    C->nrooms++;
}

/* 세계 자리의 파낸 값 (점 8 개 삼선형) */
double cave_val(Cave *C, double x, double y, double z) {
    double fx = x / C->cs, fy = y / C->cs, fz = z / C->cs;
    int i = (int)floor(fx), j = (int)floor(fy), k = (int)floor(fz);
    double u = fx - i, v = fy - j, w = fz - k;
    double r = 0;
    for (int q = 0; q < 8; q++) {
        double wt = (q & 1 ? u : 1 - u) * (q & 2 ? v : 1 - v) * (q & 4 ? w : 1 - w);
        if (wt > 0) r += wt * cvGet(C, i + (q & 1), j + (q >> 1 & 1), k + (q >> 2 & 1));
    }
    return r;
}

/* 지형 구멍 칸 안의 한 점: 땅 겉 바로 아래의 파냄 값 (양수 = 파임 · 지형이 그 자리를 그리지 않음 · 선형이라 칸 안에서
 * 경계를 잘라 매끈하게) */
double cave_surf_val(const Terra *T, double x, double z) {
    double y, m = -1e9;
    if (!ter_at(T, x, z, &y, NULL)) return m;
    for (int n = 0; n < nCAVES; n++) {
        Cave *C = CAVES[n];
        if (C->T != T || !C->nch) continue;
        double v = cave_val(C, x, y - 0.3 * C->cs, z);
        if (v > m) m = v;
    }
    return m;
}

int cave_surf_open(const Terra *T, double x, double z) { return cave_surf_val(T, x, z) > 0; }

double cave_min_cs(const Terra *T) {
    double m = 0;
    for (int n = 0; n < nCAVES; n++) {
        Cave *C = CAVES[n];
        if (C->T == T && C->nch && (m == 0 || C->cs < m)) m = C->cs;
    }
    return m;
}

/* 동굴 조각들의 묶음 상자 (+ 한 칸) — 밖의 점은 8 칸 모두 조각 없음 (= far ≤ 0) 이라 파낸 공기일 수 없음 · 조각 수가
 * 바뀌면 다시 셈 */
static struct {
    const Cave *C;
    int n;
    double cs, lo[3], hi[3];
} CBB[32];

static int caveBox(const Cave *C, double *lo, double *hi) {
    if (C->far > 0) return 0;
    int s = -1;
    for (int q = 0; q < 32; q++)
        if (CBB[q].C == C) {
            s = q;
            break;
        }
    if (s < 0) {
        static int rr;
        s = rr++ & 31;
        CBB[s].C = C;
        CBB[s].n = -1;
    }
    if (CBB[s].n != C->nch || CBB[s].cs != C->cs) {
        double cw = C->cs * CN;
        CBB[s].n = C->nch;
        CBB[s].cs = C->cs;
        for (int a = 0; a < 3; a++) {
            CBB[s].lo[a] = 1e300;
            CBB[s].hi[a] = -1e300;
        }
        for (int q = 0; q < C->nch; q++) {
            const CaveCh *h = C->ch[q];
            int ix[3] = {h->ci, h->cj, h->ck};
            for (int a = 0; a < 3; a++) {
                double l = ix[a] * cw - C->cs, u = (ix[a] + 1) * cw + C->cs;
                if (l < CBB[s].lo[a]) CBB[s].lo[a] = l;
                if (u > CBB[s].hi[a]) CBB[s].hi[a] = u;
            }
        }
    }
    memcpy(lo, CBB[s].lo, sizeof CBB[s].lo);
    memcpy(hi, CBB[s].hi, sizeof CBB[s].hi);
    return 1;
}

int cave_in(double x, double y, double z) { /* 파낸 공기 안 (지형보다 파냄이 이김) */
    for (int n = 0; n < nCAVES; n++) {
        Cave *C = CAVES[n];
        if (!C->nch) continue;
        double lo[3], hi[3];
        if (caveBox(C, lo, hi) && (x < lo[0] || x > hi[0] || y < lo[1] || y > hi[1] || z < lo[2] || z > hi[2]))
            continue;
        double c = cave_val(C, x, y, z);
        if (c > 0) return 1;
    }
    return 0;
}

/* 지형 닿음을 건너뜀 — 그 자리에서 가장 가까운 공기가 동굴 쪽 (동굴 메쉬 몸이 맡음) */
int cave_skip_ter(const Terra *T, const double *p) {
    for (int n = 0; n < nCAVES; n++) {
        Cave *C = CAVES[n];
        if (C->T != T || !C->nch) continue;
        double c = cave_val(C, p[0], p[1], p[2]);
        if (c <= C->far * 0.97) continue;
        if (c > 0 && -c < tsAt(T, p[0], p[1], p[2])) return 1;
    }
    return 0;
}

/* ---- 3D 값 잡음 (거칠기) ---- */
static double hsh(int x, int y, int z) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + (unsigned)z * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xffff) / 32767.5 - 1;
}

static double vnoise(double x, double y, double z) {
    int i = (int)floor(x), j = (int)floor(y), k = (int)floor(z);
    double u = x - i, v = y - j, w = z - k;
    u = u * u * (3 - 2 * u);
    v = v * v * (3 - 2 * v);
    w = w * w * (3 - 2 * w);
    double r = 0;
    for (int q = 0; q < 8; q++)
        r += (q & 1 ? u : 1 - u) * (q & 2 ? v : 1 - v) * (q & 4 ? w : 1 - w) *
             hsh(i + (q & 1), j + (q >> 1 & 1), k + (q >> 2 & 1));
    return r;
}

static double fbm(double x, double y, double z) {
    return 0.55 * vnoise(x, y, z) + 0.3 * vnoise(x * 2.03 + 17, y * 2.03, z * 2.03) +
           0.15 * vnoise(x * 4.1, y * 4.1 + 31, z * 4.1);
}

/* 모양 하나를 부피에 — fill 0 = 파기 (c = max) · 1 = 메우기 (c = min) · soft = 부드러운 이음 폭 (세계 단위 · 0 =
 * 그대로) · rough = 0 ~ 1 (rsz = 잡음 크기) */
void cave_apply(Cave *C, const double *lo, const double *hi, CaveSd f, const void *u, int fill, double rough,
                double rsz, double soft) {
    double amp = rough * 0.45 * rsz, fr = rsz > 0 ? 1.6 / rsz : 0, band = 4 * C->cs + amp + soft, cs = C->cs;
    int i0 = (int)floor((lo[0] - band) / cs), i1 = (int)ceil((hi[0] + band) / cs), j0 = (int)floor((lo[1] - band) / cs),
        j1 = (int)ceil((hi[1] + band) / cs), k0 = (int)floor((lo[2] - band) / cs), k1 = (int)ceil((hi[2] + band) / cs);
    if ((double)(i1 - i0 + 1) * (j1 - j0 + 1) * (k1 - k0 + 1) > 6e7) return; /* 너무 큼 (부른 쪽에서 막음) */
    for (int ck = k0 >> 4; ck <= k1 >> 4; ck++)
        for (int cj = j0 >> 4; cj <= j1 >> 4; cj++)
            for (int ci = i0 >> 4; ci <= i1 >> 4; ci++) {
                CaveCh *h = cave_chunk(C, ci, cj, ck, 1);
                h->dirty = 1;
                /* 이웃 조각의 칸도 이 점을 씀 */
                CaveCh *nb;
                for (int q = 1; q < 8; q++)
                    if ((nb = cave_chunk(C, ci - (q & 1), cj - (q >> 1 & 1), ck - (q >> 2 & 1), 0))) nb->dirty = 1;
                for (int lk = 0; lk < CN; lk++) {
                    int k = ck * CN + lk;
                    if (k < k0 || k > k1) continue;
                    for (int lj = 0; lj < CN; lj++) {
                        int j = cj * CN + lj;
                        if (j < j0 || j > j1) continue;
                        for (int li = 0; li < CN; li++) {
                            int i = ci * CN + li;
                            if (i < i0 || i > i1) continue;
                            double p[3] = {i * cs, j * cs, k * cs}, s = f(u, p);
                            if (amp > 0 && s > -band) s += amp * fbm(p[0] * fr, p[1] * fr, p[2] * fr);
                            if (s < C->far) s = C->far;
                            if (s > -C->far) s = -C->far;
                            /* 메우기: 모양 안 = −8 칸 아래 (바탕이 공기여도 바위 · 땅 위 처마) */
                            float *cp = &h->c[li + CN * (lj + CN * lk)];
                            double a = *cp, b = fill ? (s > 0 ? -s - 8 * cs : -s) : s, r;
                            if (soft > 0) {
                                double hh = fmax(soft - fabs(a - b), 0) / soft;
                                r = fill ? fmin(a, b) - hh * hh * soft * 0.25 : fmax(a, b) + hh * hh * soft * 0.25;
                            } else r = fill ? fmin(a, b) : fmax(a, b);
                            if (r < C->lo) r = C->lo;
                            *cp = (float)r;
                        }
                    }
                }
            }
    C->ver++;
}

/* ---- 지형 구멍: 땅 바로 아래가 파낸 칸이면 지형 칸을 그리지 않음 (입구 · 동굴 메쉬가 땅 겉을 대신 그림) ---- */
static int holeAt(const Terra *T, double x, double z) {
    if (!T || !T->hole) return 0;
    double fx = (x - T->lo[0]) / T->dx, fz = (z - T->lo[2]) / T->dz;
    if (!(fx >= 0 && fz >= 0)) return 0;
    int i = (int)fx, j = (int)fz;
    if (i >= T->nx - 1 || j >= T->nz - 1) return 0;
    return T->hole[(size_t)j * (T->nx - 1) + i];
}

int cave_holes(Terra *T) { /* 지형의 동굴 모두로 다시 · 돌려줌 = 구멍 칸 수 */
    size_t NC = (size_t)(T->nx - 1) * (T->nz - 1);
    int nh = 0, any = 0;
    for (int n = 0; n < nCAVES; n++)
        if (CAVES[n]->T == T && CAVES[n]->nch) any = 1;
    if (!any) {
        if (T->hole) {
            free(T->hole);
            T->hole = NULL;
            free(T->hch);
            T->hch = NULL;
        }
        return 0;
    }
    if (!T->hole) T->hole = jb_alloc(NC);
    memset(T->hole, 0, NC);
    free(T->hch);
    T->hch = jb_calloc(sizeof(int) * T->cnx * T->cnz);
    for (int n = 0; n < nCAVES; n++) {
        Cave *C = CAVES[n];
        if (C->T != T) continue;
        double cs = C->cs;
        for (int m = 0; m < C->nch; m++) {
            CaveCh *h = C->ch[m];
            double x0 = h->ci * CN * cs, x1 = x0 + CN * cs, z0 = h->ck * CN * cs, z1 = z0 + CN * cs,
                   y0 = h->cj * CN * cs, y1 = y0 + CN * cs;
            int i0 = (int)floor((x0 - T->lo[0]) / T->dx), i1 = (int)ceil((x1 - T->lo[0]) / T->dx),
                j0 = (int)floor((z0 - T->lo[2]) / T->dz), j1 = (int)ceil((z1 - T->lo[2]) / T->dz);
            if (i0 < 0) i0 = 0;
            if (j0 < 0) j0 = 0;
            if (i1 > T->nx - 2) i1 = T->nx - 2;
            if (j1 > T->nz - 2) j1 = T->nz - 2;
            for (int j = j0; j <= j1; j++)
                for (int i = i0; i <= i1; i++) {
                    size_t q = (size_t)j * (T->nx - 1) + i;
                    if (T->hole[q]) continue;
                    static const double P5[5][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}, {0.5, 0.5}};
                    for (int e = 0; e < 5; e++) {
                        double x = T->lo[0] + (i + P5[e][0]) * T->dx, z = T->lo[2] + (j + P5[e][1]) * T->dz, y;
                        if (!ter_at(T, x, z, &y, NULL)) continue;
                        double yy = y - 0.3 * cs;
                        if (yy < y0 || yy >= y1) continue;
                        if (cave_val(C, x, yy, z) > 0) {
                            T->hole[q] = 1;
                            nh++;
                            T->hch[(j / TER_CH) * T->cnx + i / TER_CH]++;
                            break;
                        }
                    }
                }
        }
    }
    return nh;
}

/* ---- 하늘빛 (너비 우선) ---- */
void cave_light(Cave *C) {
    double cs = C->cs;
    int cap = 4096, qh = 0, qt = 0;
    int(*Q)[3] = jb_alloc(sizeof(int) * 3 * cap);
    for (int m = 0; m < C->nch; m++) {
        CaveCh *h = C->ch[m];
        for (int lk = 0; lk < CN; lk++)
            for (int lj = 0; lj < CN; lj++)
                for (int li = 0; li < CN; li++) {
                    int i = h->ci * CN + li, j = h->cj * CN + lj, k = h->ck * CN + lk, q = li + CN * (lj + CN * lk);
                    double ts = cave_base(C, i * cs, j * cs, k * cs), D = cave_den(C, ts, h->c[q]);
                    if (D > 0) {
                        h->sky[q] = 0;
                        continue;
                    }
                    if (ts < 0) {
                        h->sky[q] = 255;
                        if (qt == cap) {
                            cap *= 2;
                            Q = jb_realloc(Q, sizeof(int) * 3 * cap);
                        }
                        Q[qt][0] = i;
                        Q[qt][1] = j;
                        Q[qt][2] = k;
                        qt++;
                    } else h->sky[q] = 1; /* 공기 · 아직 닿지 않음 */
                }
    }
    double dec = exp(-cs / CAVE_L);
    CAVE_VER++;
    while (qh < qt) {
        int i = Q[qh][0], j = Q[qh][1], k = Q[qh][2];
        qh++;
        CaveCh *h = cave_chunk(C, i >> 4, j >> 4, k >> 4, 0);
        int s = (int)(h->sky[(i & 15) + CN * ((j & 15) + CN * (k & 15))] * dec);
        if (s < 2) continue;
        static const int NB[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        for (int e = 0; e < 6; e++) {
            int a = i + NB[e][0], b = j + NB[e][1], c = k + NB[e][2];
            CaveCh *g = cave_chunk(C, a >> 4, b >> 4, c >> 4, 0);
            if (!g) continue;
            unsigned char *sp = &g->sky[(a & 15) + CN * ((b & 15) + CN * (c & 15))];
            if (*sp == 0 || *sp >= s) continue;
            *sp = (unsigned char)s;
            if (qt == cap) {
                cap *= 2;
                Q = jb_realloc(Q, sizeof(int) * 3 * cap);
            }
            Q[qt][0] = a;
            Q[qt][1] = b;
            Q[qt][2] = c;
            qt++;
        }
    }
    free(Q);
    for (int m = 0; m < C->nch; m++) {
        CaveCh *h = C->ch[m];
        int mx = 0;
        for (int q = 0; q < CN3; q++)
            if (h->sky[q] > mx) mx = h->sky[q];
        h->skymax = mx;
    }
}

/* 바위 밀도 (모든 동굴 · 지형) — 양수 = 바위 */
/* 동굴마다 밀도 · 하나라도 공기면 공기 (가장 작은 값) · 바위 덩어리는 상자 안에서만 말함 */
static double denAt(const double *p, double *cs) {
    double D = 1e30;
    int any = 0;
    for (int n = 0; n < nCAVES; n++) {
        Cave *C = CAVES[n];
        if (!C->nch) continue;
        if (C->cs < *cs) *cs = C->cs;
        double b = cave_base(C, p[0], p[1], p[2]);
        if (!C->T && b < -C->cs) continue;
        double d = cave_den(C, b, cave_val(C, p[0], p[1], p[2]));
        if (d < D) D = d;
        any = 1;
    }
    return any ? D : -1e9;
}

/* 칸 크기만큼씩 걸으며 바위 (D > 칸의 0.4) 를 만나면 막힘 · 양 끝 한 칸은 보지 않음 · 여러 스레드에서 불러도 됨
 * (읽기만) */
int cave_blocked(const double *a, const double *b) {
    double cs = 1e30, p[3];
    denAt(a, &cs);
    if (cs > 1e29) return 0;
    double d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (L < 3 * cs) return 0;
    double st = cs * 0.9;
    int air = denAt(a, &cs) < 0; /* 눈이 바위 안 (벽에 박힘) 이면 처음 공기를 만날 때까지는 막힘으로 치지 않음 */
    Cave *C1 = nCAVES == 1 ? CAVES[0] : NULL;
    for (double t = cs; t < L - cs; t += st) {
        for (int q = 0; q < 3; q++) p[q] = a[q] + d[q] * t / L;
        double c2 = cs;
        double D;
        if (C1 &&
            C1->solid == 2) { /* 바위 월드 하나: 밀도 = −파낸 값 · 같은 조각 안의 8 칸이면 해시 없이 바로 (대부분) */
            double fx = p[0] / C1->cs, fy = p[1] / C1->cs, fz = p[2] / C1->cs;
            int i = (int)floor(fx), j = (int)floor(fy), k = (int)floor(fz);
            double uu = fx - i, vv = fy - j, ww = fz - k, r = 0;
            if ((i & 15) < 15 && (j & 15) < 15 && (k & 15) < 15) {
                CaveCh *h = chGet(C1, i >> 4, j >> 4, k >> 4);
                if (!h) r = C1->far;
                else {
                    const float *c0 = h->c + (i & 15) + CN * ((j & 15) + CN * (k & 15));
                    double x00 = c0[0] + (c0[1] - c0[0]) * uu, x10 = c0[CN] + (c0[CN + 1] - c0[CN]) * uu,
                           x01 = c0[CN * CN] + (c0[CN * CN + 1] - c0[CN * CN]) * uu,
                           x11 = c0[CN * CN + CN] + (c0[CN * CN + CN + 1] - c0[CN * CN + CN]) * uu;
                    double y0 = x00 + (x10 - x00) * vv, y1 = x01 + (x11 - x01) * vv;
                    r = y0 + (y1 - y0) * ww;
                }
            } else r = cave_val(C1, p[0], p[1], p[2]);
            D = cave_den(C1, 1e6, r);
        } else D = denAt(p, &c2);
        if (D > 0.4 * cs) {
            if (air) return 1;
        } else air = 1;
        if (D < -2 * cs) t += fmin(-D - 2 * cs, 4 * cs);
    } /* 넓은 공기는 성큼 */
    return 0;
}

/* 자리의 하늘빛 0 ~ 1 (칸 꼭짓점 중 공기인 것만 섞음) · 조각 밖 = 1 */
double cave_sky_pt(Cave *C, double x, double y, double z) {
    double fx = x / C->cs, fy = y / C->cs, fz = z / C->cs;
    int i = (int)floor(fx), j = (int)floor(fy), k = (int)floor(fz);
    double u = fx - i, v = fy - j, w = fz - k, s = 0, W = 0;
    int any = 0;
    for (int q = 0; q < 8; q++) {
        int g = skyGet(C, i + (q & 1), j + (q >> 1 & 1), k + (q >> 2 & 1));
        if (g < 0) continue;
        any = 1;
        if (!g) continue;
        double wt = (q & 1 ? u : 1 - u) * (q & 2 ? v : 1 - v) * (q & 4 ? w : 1 - w) + 1e-4;
        s += wt * (g == 1 ? 0 : g / 255.0);
        W += wt;
    }
    if (!any) return 1;
    return W > 0 ? s / W : 0;
}

double cave_sky_at(double x, double y, double z) { /* 물체 어둡게: 파낸 공기 안이면 그 하늘빛 */
    double r = 1;
    for (int n = 0; n < nCAVES; n++) {
        Cave *C = CAVES[n];
        if (!C->nch) continue;
        if (cave_val(C, x, y, z) <= 0) continue;
        double s = cave_sky_pt(C, x, y, z);
        if (s < r) r = s;
    }
    return r;
}

/* ---- 메쉬 (조각 하나 · 꼭짓점은 조각 원점 기준) ---- */
typedef struct {
    double (*v)[3];
    float *sky;
    int nv, cv;

    struct {
        int (*t)[3];
        float (*uv)[6], (*nr)[9];
        int n, c;
    } P[3];
} MB;

static int mbV(MB *b, const double *p) {
    if (b->nv == b->cv) {
        b->cv = b->cv ? b->cv * 2 : 1024;
        b->v = jb_realloc(b->v, sizeof(double) * 3 * b->cv);
    }
    memcpy(b->v[b->nv], p, sizeof(double) * 3);
    return b->nv++;
}

static const int TET[6][4] = {{0, 1, 3, 7}, {0, 3, 2, 7}, {0, 2, 6, 7}, {0, 6, 4, 7}, {0, 4, 5, 7}, {0, 5, 1, 7}};
#define E3 (CN + 3)
#define LI(a, b, c) ((a) + 1 + E3 * ((b) + 1 + E3 * ((c) + 1)))

Model3 *cave_mesh(Cave *C, CaveCh *h, double *org) {
    double cs = C->cs;
    Terra *T = C->T;
    int i0 = h->ci * CN, j0 = h->cj * CN, k0 = h->ck * CN;
    org[0] = i0 * cs;
    org[1] = j0 * cs;
    org[2] = k0 * cs;
    static float *D, *CV, *TS;
    if (!D) {
        D = jb_alloc(sizeof(float) * E3 * E3 * E3);
        CV = jb_alloc(sizeof(float) * E3 * E3 * E3);
        TS = jb_alloc(sizeof(float) * E3 * E3 * E3);
    }
    int any = 0;
    for (int c = -1; c <= CN + 1; c++)
        for (int a = -1; a <= CN + 1; a++) {
            double x = (i0 + a) * cs, z = (k0 + c) * cs, hy;
            int on = T && ter_at(T, x, z, &hy, NULL);
            for (int b = -1; b <= CN + 1; b++) {
                int q = LI(a, b, c);
                double ts = T ? (on ? hy - (j0 + b) * cs : -1e9) : cave_base(C, x, (j0 + b) * cs, z);
                float cv = cvGet(C, i0 + a, j0 + b, k0 + c);
                CV[q] = cv;
                TS[q] = (float)fmax(-1e6, ts);
                D[q] = (float)cave_den(C, TS[q], cv);
                if (TOUCH(C, cv)) any = 1;
            }
        }
    if (!any) return NULL;
    MB B;
    memset(&B, 0, sizeof B);
    int m[3];
    for (int p = 0; p < 3; p++) {
        m[p] = (int)lround(C->tile[p] / cs);
        if (m[p] < 1) m[p] = 1;
    }
    for (int c = 0; c < CN; c++)
        for (int b = 0; b < CN; b++)
            for (int a = 0; a < CN; a++) {
                int qi[8];
                float dv[8];
                int pos = 0, neg = 0;
                for (int q = 0; q < 8; q++) {
                    qi[q] = LI(a + (q & 1), b + (q >> 1 & 1), c + (q >> 2 & 1));
                    dv[q] = D[qi[q]];
                    if (dv[q] > 0) pos++;
                    else neg++;
                }
                if (!pos || !neg) continue;
                int carved = 0;
                for (int q = 0; q < 8; q++)
                    if (TOUCH(C, CV[qi[q]])) carved = 1;
                double cx0 = (i0 + a) * cs, cz0 = (k0 + c) * cs;
                int hole = 0;
                if (T && T->hole) {
                    static const double P5[5][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}, {0.5, 0.5}};
                    for (int e = 0; e < 5 && !hole; e++) hole = holeAt(T, cx0 + P5[e][0] * cs, cz0 + P5[e][1] * cs);
                }
                if (!carved && !hole) continue;
                double cp[8][3], gr[8][3];
                for (int q = 0; q < 8; q++) {
                    int x = a + (q & 1), y = b + (q >> 1 & 1), z = c + (q >> 2 & 1);
                    cp[q][0] = x * cs;
                    cp[q][1] = y * cs;
                    cp[q][2] = z * cs;
                    gr[q][0] = (D[LI(x + 1, y, z)] - D[LI(x - 1, y, z)]) / (2 * cs);
                    gr[q][1] = (D[LI(x, y + 1, z)] - D[LI(x, y - 1, z)]) / (2 * cs);
                    gr[q][2] = (D[LI(x, y, z + 1)] - D[LI(x, y, z - 1)]) / (2 * cs);
                }
                for (int t = 0; t < 6; t++) {
                    const int *tc = TET[t];
                    int in[4], out[4], ni = 0, no = 0;
                    for (int e = 0; e < 4; e++) {
                        if (dv[tc[e]] > 0) in[ni++] = tc[e];
                        else out[no++] = tc[e];
                    }
                    if (!ni || !no) continue;
                    double P[4][3], N[4][3];
                    int np = 0;
#define EDGE(p_, q_) \
    do { \
        double t_ = dv[p_] / (dv[p_] - dv[q_]); \
        for (int z_ = 0; z_ < 3; z_++) { \
            P[np][z_] = cp[p_][z_] + (cp[q_][z_] - cp[p_][z_]) * t_; \
            N[np][z_] = -(gr[p_][z_] + (gr[q_][z_] - gr[p_][z_]) * t_); \
        } \
        np++; \
    } while (0)
                    if (ni == 1) {
                        EDGE(in[0], out[0]);
                        EDGE(in[0], out[1]);
                        EDGE(in[0], out[2]);
                    } else if (ni == 3) {
                        EDGE(out[0], in[0]);
                        EDGE(out[0], in[1]);
                        EDGE(out[0], in[2]);
                    } else {
                        EDGE(in[0], out[0]);
                        EDGE(in[0], out[1]);
                        EDGE(in[1], out[1]);
                        EDGE(in[1], out[0]);
                    }
#undef EDGE
                    int tris[2][3] = {{0, 1, 2}, {0, 2, 3}}, nt = np == 4 ? 2 : 1;
                    for (int s = 0; s < nt; s++) {
                        int A = tris[s][0], Bq = tris[s][1], Cq = tris[s][2];
                        double e1[3], e2[3], fn[3], na[3] = {0, 0, 0};
                        for (int z = 0; z < 3; z++) {
                            e1[z] = P[Bq][z] - P[A][z];
                            e2[z] = P[Cq][z] - P[A][z];
                            na[z] = N[A][z] + N[Bq][z] + N[Cq][z];
                        }
                        fn[0] = e1[1] * e2[2] - e1[2] * e2[1];
                        fn[1] = e1[2] * e2[0] - e1[0] * e2[2];
                        fn[2] = e1[0] * e2[1] - e1[1] * e2[0];
                        double L = sqrt(fn[0] * fn[0] + fn[1] * fn[1] + fn[2] * fn[2]);
                        if (L < 1e-9 * cs * cs) continue;
                        if (fn[0] * na[0] + fn[1] * na[1] + fn[2] * na[2] < 0) {
                            int x = Bq;
                            Bq = Cq;
                            Cq = x;
                            for (int z = 0; z < 3; z++) fn[z] = -fn[z];
                        }
                        for (int z = 0; z < 3; z++) fn[z] /= L;
                        /* 가운데에서: 땅 겉이 이기고 구멍이 아닌 곳 = 지형이 그림 */
                        /* 가운데나 꼭짓점 하나라도 파냄이 이기면 그림 (땅 겉과 만나는 줄에서 틈이 생기지 않게 · 겹침은 지형
                 * 아래로 숨음) */
                        int keep = 0;
                        double tsC_ = 0, cC_ = 0;
                        int inHole = holeAt(T, org[0] + (P[A][0] + P[Bq][0] + P[Cq][0]) / 3,
                                            org[2] + (P[A][2] + P[Bq][2] + P[Cq][2]) / 3);
                        for (int e = 3; e >= (inHole ? 0 : 3) && !keep; e--) {
                            double g[3], tsC = 0, cC = 0;
                            const int VV[3] = {A, Bq, Cq};
                            for (int z = 0; z < 3; z++)
                                g[z] =
                                    (e < 3 ? P[VV[e]][z] : (P[A][z] + P[Bq][z] + P[Cq][z]) / 3) / cs - (z == 0   ? a
                                                                                                        : z == 1 ? b
                                                                                                                 : c);
                            for (int q = 0; q < 8; q++) {
                                double wt =
                                    (q & 1 ? g[0] : 1 - g[0]) * (q & 2 ? g[1] : 1 - g[1]) * (q & 4 ? g[2] : 1 - g[2]);
                                tsC += wt * TS[qi[q]];
                                cC += wt * CV[qi[q]];
                            }
                            /* _ = 가운데 */
                            keep = !T || -cC < tsC - 1e-4 * cs || tsC < -cC - 8 * cs + 1e-4 * cs;
                            if (e == 3) {
                                tsC_ = tsC;
                                cC_ = cC;
                            }
                        } /* 바위 덩어리 = 모두 · 덧붙인 바위가 이기는 곳도 그림 */
                        /* 땅 겉 조각인데 지형이 그 자리를 그리면 뺌 (겹쳐 튀어나와 보임) */
                        if (keep && T && inHole && -cC_ >= tsC_ && tsC_ > -cC_ - 8 * cs &&
                            cave_surf_val(T, org[0] + (P[A][0] + P[Bq][0] + P[Cq][0]) / 3,
                                          org[2] + (P[A][2] + P[Bq][2] + P[Cq][2]) / 3) <= 0)
                            keep = 0;
                        /* 땅 겉은 지형이 그림 (구멍 칸도 지형이 잘게 나눠 파인 곳만 뺌 · 예전엔 동굴이 동굴 바닥 텍스쳐로
                 * 그려 입구 둘레가 검게 보였음) */
                        if (!keep) continue;
                        int part = fn[1] > 0.6 ? 1 : fn[1] < -0.6 ? 2 : 0;
                        int ax = fabs(fn[0]) >= fabs(fn[1]) && fabs(fn[0]) >= fabs(fn[2]) ? 0
                                 : fabs(fn[1]) >= fabs(fn[2])                             ? 1
                                                                                          : 2;
                        int ua = ax == 0 ? 2 : 0, va = ax == 1 ? 2 : 1, cell[3] = {i0 + a, j0 + b, k0 + c};
                        double Tl = m[part] * cs;
                        double bu = floor((double)cell[ua] / m[part]) * Tl, bv = floor((double)cell[va] / m[part]) * Tl;
                        if (B.P[part].n == B.P[part].c) {
                            int nc = B.P[part].c ? B.P[part].c * 2 : 256;
                            B.P[part].c = nc;
                            B.P[part].t = jb_realloc(B.P[part].t, sizeof(int) * 3 * nc);
                            B.P[part].uv = jb_realloc(B.P[part].uv, sizeof(float) * 6 * nc);
                            B.P[part].nr = jb_realloc(B.P[part].nr, sizeof(float) * 9 * nc);
                        }
                        int ti = B.P[part].n++, V3[3] = {A, Bq, Cq};
                        for (int e = 0; e < 3; e++) {
                            int vi = mbV(&B, P[V3[e]]);
                            B.P[part].t[ti][e] = vi;
                            double w[3] = {org[0] + P[V3[e]][0], org[1] + P[V3[e]][1], org[2] + P[V3[e]][2]};
                            double uu = (w[ua] - bu) / Tl, vv = (w[va] - bv) / Tl;
                            if (va == 1) vv = 1 - vv;
                            B.P[part].uv[ti][e * 2] = (float)fmax(0, fmin(1, uu));
                            B.P[part].uv[ti][e * 2 + 1] = (float)fmax(0, fmin(1, vv));
                            double nn[3] = {N[V3[e]][0], N[V3[e]][1], N[V3[e]][2]},
                                   nl = sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
                            if (nl < 1e-9) memcpy(nn, fn, sizeof nn);
                            else
                                for (int z = 0; z < 3; z++) nn[z] /= nl;
                            for (int z = 0; z < 3; z++) B.P[part].nr[ti][e * 3 + z] = (float)nn[z];
                        }
                    }
                }
            }
    int nt = B.P[0].n + B.P[1].n + B.P[2].n;
    if (!nt) {
        free(B.v);
        for (int p = 0; p < 3; p++) {
            free(B.P[p].t);
            free(B.P[p].uv);
            free(B.P[p].nr);
        }
        return NULL;
    }
    Model3 *md = jb_calloc(sizeof(Model3));
    md->name = "cave";
    md->cave = 1;
    md->nv = B.nv;
    md->v = B.v;
    md->np = 3;
    md->p = jb_calloc(sizeof(Part3) * 3);
    static const char *COL[3] = {"#8a8278", "#6f675e", "#7c746a"};
    for (int p = 0; p < 3; p++) {
        md->p[p].ntri = B.P[p].n;
        md->p[p].t = B.P[p].t;
        md->p[p].uv = B.P[p].uv;
        md->p[p].nrm = B.P[p].nr;
        strcpy(md->p[p].color, COL[p]);
    }
    md->sky = jb_alloc(sizeof(float) * (B.nv ? B.nv : 1));
    for (int p = 0; p < 3; p++) md->prm[p] = m[p] * cs; /* 그림 한 장의 세계 크기 (기본 그리기 밉맵) */
    /* 보이는지 잴 점: 고르게 고른 삼각형 가운데 · 공기 쪽으로 0.4 칸 */
    {
        int ns = nt < 32 ? nt : 32, k = 0;
        md->cvs = jb_alloc(sizeof(float) * 3 * (ns ? ns : 1));
        md->cvVer = -1;
        md->cvBBv = 0;
        for (int s = 0; s < ns; s++) {
            int g = (int)((long)s * nt / ns), p = 0;
            while (g >= md->p[p].ntri) {
                g -= md->p[p].ntri;
                p++;
            }
            const int *t = md->p[p].t[g];
            const float *n = md->p[p].nrm[g];
            for (int q = 0; q < 3; q++)
                md->cvs[k][q] = (float)(org[q] + (md->v[t[0]][q] + md->v[t[1]][q] + md->v[t[2]][q]) / 3 +
                                        (n[q] + n[3 + q] + n[6 + q]) / 3 * 0.4 * cs);
            k++;
        }
        md->ncvs = k;
    }
    cave_sky_mesh(C, md, org);
    return md;
}

void cave_sky_mesh(Cave *C, Model3 *md, const double *org) { /* 꼭짓점마다 하늘빛 (조금 공기 쪽에서 잼) */
    for (int v = 0; v < md->nv; v++) md->sky[v] = 1;
    for (int p = 0; p < md->np; p++)
        for (int t = 0; t < md->p[p].ntri; t++)
            for (int e = 0; e < 3; e++) {
                int vi = md->p[p].t[t][e];
                const float *n = md->p[p].nrm[t] + e * 3;
                double o = 0.35 * C->cs;
                md->sky[vi] = (float)cave_sky_pt(C, org[0] + md->v[vi][0] + n[0] * o, org[1] + md->v[vi][1] + n[1] * o,
                                                 org[2] + md->v[vi][2] + n[2] * o);
            }
}

/* ---- 저장 · 불러오기 (.cave: "JBCAVE 2 칸크기 조각수\n" + 조각마다 int32 ci cj ck + int8 × 4096 (c / 칸 × 10) · 판
 *   1 = × 31 · 파냄만) ----
 *   lo/hi (NULL = 모두) = 그 상자와 겹치는 조각만 (나눠 저장 · 큰 세계를 구역마다) */
static int chIn(const Cave *C, const CaveCh *h, const double *lo, const double *hi) {
    if (!lo) return 1;
    double s = CN * C->cs, o[3] = {h->ci * s, h->cj * s, h->ck * s};
    for (int a = 0; a < 3; a++)
        if (o[a] + s < lo[a] || o[a] > hi[a]) return 0;
    return 1;
}

unsigned char *cave_pack(Cave *C, const double *lo, const double *hi, size_t *len) {
    int n = 0;
    for (int m = 0; m < C->nch; m++) {
        int used = 0;
        if (!chIn(C, C->ch[m], lo, hi)) continue;
        for (int q = 0; q < CN3 && !used; q++) used = TOUCH(C, C->ch[m]->c[q]);
        n += used;
    }
    char hd[80];
    int hl = snprintf(hd, sizeof hd, "JBCAVE 2 %.9g %d\n", C->cs, n);
    unsigned char *b = jb_alloc((size_t)hl + (size_t)n * (12 + CN3) + 1), *w = b;
    memcpy(w, hd, hl);
    w += hl;
    for (int m = 0; m < C->nch; m++) {
        CaveCh *h = C->ch[m];
        int used = 0;
        if (!chIn(C, h, lo, hi)) continue;
        for (int q = 0; q < CN3 && !used; q++) used = TOUCH(C, h->c[q]);
        if (!used) continue;
        int ijk[3] = {h->ci, h->cj, h->ck};
        memcpy(w, ijk, 12);
        w += 12;
        for (int q = 0; q < CN3; q++) {
            double v = h->c[q] / C->cs * 10;
            if (v < -127) v = -127;
            if (v > 127) v = 127;
            *w++ = (unsigned char)(signed char)lround(v);
        }
    }
    *len = (size_t)(w - b);
    return b;
}

int cave_save(Cave *C, const char *path, const double *lo, const double *hi) {
    size_t n;
    unsigned char *b = cave_pack(C, lo, hi, &n);
    FILE *f = fopen(path, "wb");
    if (!f) {
        free(b);
        return 0;
    }
    int ok = fwrite(b, 1, n, f) == n;
    ok &= fclose(f) == 0;
    free(b);
    return ok;
}

/* 상자와 겹치는 조각을 비움 (손대지 않은 바위로) · 돌려줌 = 비운 조각 수 */
int cave_drop(Cave *C, const double *lo, const double *hi) {
    int w = 0, n = 0;
    for (int m = 0; m < C->nch; m++) {
        CaveCh *h = C->ch[m];
        if (chIn(C, h, lo, hi)) {
            free(h->c);
            free(h->sky);
            free(h);
            n++;
        } else C->ch[w++] = h;
    }
    C->nch = w;
    free(C->ht);
    C->ht = NULL;
    C->hcap = 0;
    C->last = NULL;
    CAVE_GEN++;
    for (int m = 0; m < C->nch; m++) C->ch[m]->dirty = 1;
    C->ver++;
    return n;
}

int cave_load(Cave *C, const unsigned char *b,
              size_t len) { /* 칸 크기는 파일 것 · 파일에 있는 조각은 파일 값으로 바꿈 */
    double cs;
    int n, off = 0, ver = 0;
    char hd[80];
    while (off < 79 && (size_t)off < len && b[off] != '\n') {
        hd[off] = (char)b[off];
        off++;
    }
    hd[off] = 0;
    /* 머리 줄만 따로 읽음: 줄바꿈까지 sscanf 에 맡기면 첫 조각의 자리가 9 ~ 13 · 32 일 때 그 바이트도 공백으로 삼킴
     * */
    if ((size_t)off >= len || b[off++] != '\n' || sscanf(hd, "JBCAVE %d %lf %d", &ver, &cs, &n) < 3 ||
        !(cs >= 0.0999 && cs <= 8.001) || ver < 1 || ver > 2 || n < 0)
        return 0;
    /* 다 들어 있고 자리가 맞는 파일만 — 하나라도 틀리면 동굴을 건드리지 않음 */
    if ((size_t)off > len || (len - (size_t)off) / (12 + CN3) < (size_t)n) return 0;
    for (int k = 0; k < n; k++) {
        int ijk[3];
        memcpy(ijk, b + (size_t)off + (size_t)k * (12 + CN3), 12);
        for (int a = 0; a < 3; a++)
            if (ijk[a] < -(1 << 20) || ijk[a] > 1 << 20) return 0;
    }
    if (fabs(cs - C->cs) > 1e-9) {
        C->cs = cs;
        C->far = -4 * cs;
        C->lo = -12 * cs;
    }
    double sc = ver == 1 ? 31.0 : 10.0;
    size_t p = (size_t)off;
    for (int k = 0; k < n; k++) {
        int ijk[3];
        memcpy(ijk, b + p, 12);
        p += 12;
        CaveCh *h = cave_chunk(C, ijk[0], ijk[1], ijk[2], 1);
        h->dirty = 1;
        for (int q = 0; q < CN3; q++) {
            double v = (signed char)b[p + q] / sc * C->cs;
            if (v < C->lo) v = C->lo;
            h->c[q] = (float)v;
        }
        p += CN3;
    }
    for (int m = 0; m < C->nch; m++) C->ch[m]->dirty = 1;
    C->ver++;
    return 1;
}

/* 눈 → 방향 첫 바위 (Emulator 붓) — 0 = 없음 */
int cave_ray(Cave *C, const double *o, const double *d, double maxT, double *hit) {
    double st = C->cs * 0.4, prev = 0;
    int first = 1;
    for (double t = 0; t < maxT; t += st) {
        double p[3] = {o[0] + d[0] * t, o[1] + d[1] * t, o[2] + d[2] * t},
               D = cave_den(C, cave_base(C, p[0], p[1], p[2]), cave_val(C, p[0], p[1], p[2]));
        if (!first && D > 0 && prev <= 0) {
            for (int q = 0; q < 3; q++) hit[q] = p[q];
            return 1;
        }
        if (first && D > 0) return 0; /* 바위 안에서 시작 */
        prev = D;
        first = 0;
    }
    return 0;
}
