/* r02e_gas.c — 깨진 면 · 기체 그리기
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void fracFaces(Obj *o, const Soft *sf, const XF3 *xf, int ground, int nLO, Obj **LO) {
    int N0 = softN(sf, 0), N1 = softN(sf, 1), st[3] = {1, N0, N0 * N1};
    const int *na = sf->na;
    int r, g, b;
    hexRGB(ocol(o), &r, &g, &b);
    int al = o->alpha >= 0 ? o->alpha : 255;
    for (int i = 0; i < sf->nn; i++) {
        int k[3] = {i % N0, (i / N0) % N1, i / (N0 * N1)};
        for (int ax = 0; ax < 3; ax++) {
            if (k[ax] >= na[ax]) continue;
            int j = i + st[ax], ci = sf->comp[i], cj = sf->comp[j];
            if (ci == cj) continue;
            /* 사라진 조각의 안쪽 면도 뺌 (남은 쪽에 틈은 보이지 않게) */
            if (sf->cgone && (sf->cgone[ci] || sf->cgone[cj])) continue;
            int b1 = (ax + 1) % 3, b2 = (ax + 2) % 3;
            double q[4][3];
            static const int SG[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            for (int c = 0; c < 4; c++) {
                q[c][ax] = (k[ax] + 0.5) / na[ax];
                q[c][b1] = fmin(1, fmax(0, (k[b1] + 0.5 * SG[c][0]) / na[b1]));
                q[c][b2] = fmin(1, fmax(0, (k[b2] + 0.5 * SG[c][1]) / na[b2]));
            }
            double WA[4][3], CA[4][3], WB[4][3], CB[4][3], x[3], gap = 0;
            for (int c = 0; c < 4; c++) {
                softLatP(sf, q[c], ci, x);
                xf3(xf, x[0], x[1], x[2], WA[c], CA[c]);
                softLatP(sf, q[c], cj, x);
                xf3(xf, x[0], x[1], x[2], WB[c], CB[c]);
                double d[3] = {WA[c][0] - WB[c][0], WA[c][1] - WB[c][1], WA[c][2] - WB[c][2]};
                gap = fmax(gap, dot3(d, d));
            }
            double cell = fabs(xf->s[ax]) * sf->ext[ax] / na[ax];
            if (gap < (0.04 * cell) * (0.04 * cell)) continue; /* 아직 붙어 있음 = 다른 조각이 가림 */
            for (int side = 0; side < 2; side++) {
                double(*Wq)[3] = side ? WB : WA, (*Cq)[3] = side ? CB : CA, np_[3], Wn[3], Cn[3], qn[3];
                int node = side ? j : i, cc = side ? cj : ci;
                for (int a = 0; a < 3; a++) qn[a] = (double)((node / st[a]) % softN(sf, a)) / na[a];
                softLatP(sf, qn, cc, np_);
                xf3(xf, np_[0], np_[1], np_[2], Wn, Cn);
                double ctr[3] = {0, 0, 0};
                for (int c = 0; c < 4; c++)
                    for (int a = 0; a < 3; a++) ctr[a] += Wq[c][a] / 4;
                double out[3] = {ctr[0] - Wn[0], ctr[1] - Wn[1], ctr[2] - Wn[2]}; /* 바깥 = 마디에서 면 쪽 */
                for (int t = 0; t < 2; t++) {
                    int ia = 0, ib = t ? 2 : 1, ic = t ? 3 : 2;
                    double e1[3], e2[3], nn[3];
                    for (int a = 0; a < 3; a++) {
                        e1[a] = Wq[ib][a] - Wq[ia][a];
                        e2[a] = Wq[ic][a] - Wq[ia][a];
                    }
                    cross3(e1, e2, nn);
                    if (dot3(nn, nn) < 1e-24) continue;
                    norm3(nn);
                    if (dot3(nn, out) < 0) {
                        int s_ = ib;
                        ib = ic;
                        ic = s_;
                        for (int a = 0; a < 3; a++) nn[a] = -nn[a];
                    }
                    double toE[3] = {C3E[0] - Wq[ia][0], C3E[1] - Wq[ia][1], C3E[2] - Wq[ia][2]};
                    if (dot3(nn, toE) <= 0) continue; /* 뒷면 */
                    if (OJE_EXR > 0 && triDist2(C3E, Wq[ia], Wq[ib], Wq[ic]) > 4 * OJE_EXR * OJE_EXR) continue;
                    if (OJE_RMODE) {
                        if (OJE_RDIST > 0 && triDist2(C3E, Wq[ia], Wq[ib], Wq[ic]) > OJE_RDIST * OJE_RDIST) continue;
                        if (OJE_RMODE == 2) {
                            int ou = Cq[ia][2] < NEAR3 && Cq[ib][2] < NEAR3 && Cq[ic][2] < NEAR3;
                            for (int kk = 0; kk < 4 && !ou; kk++)
                                ou = frPlane(kk, Cq[ia]) < 0 && frPlane(kk, Cq[ib]) < 0 && frPlane(kk, Cq[ic]) < 0;
                            if (ou) continue;
                        }
                    }
                    double lit = CAM3.amb + (1 - CAM3.amb) * fmax(0, dot3(nn, CAM3.light)), lc[3] = {lit, lit, lit};
                    for (int L = 0; L < nLO; L++) {
                        Obj *lo = LO[L];
                        if (lo == o) continue;
                        double d[3] = {lo->pos[0] - ctr[0], lo->pos[1] - ctr[1], lo->m3->z - ctr[2]}, dd = dot3(d, d),
                               dl_ = sqrt(dd);
                        double f = dl_ < 1e-9 ? 1 : fmax(0, dot3(nn, d) / dl_);
                        f *= lo->m3->lightK / (1 + dd / 16);
                        for (int qq = 0; qq < 3; qq++) lc[qq] += f * lo->m3->lightC[qq];
                    }
                    if (nOLV) opxAdd(ctr, nn, NULL, lc);
                    SDL_Color col = {(Uint8)fmin(255, r * 0.8 * lc[0]), (Uint8)fmin(255, g * 0.8 * lc[1]),
                                     (Uint8)fmin(255, b * 0.8 * lc[2]), (Uint8)al};
                    if (Cq[ia][2] > NEAR3 && Cq[ib][2] > NEAR3 && Cq[ic][2] > NEAR3) {
                        if (nH3 == capH3) {
                            capH3 = capH3 ? capH3 * 2 : 256;
                            H3 = jb_realloc(H3, sizeof(Hit3) * capH3);
                        }
                        Hit3 *ht = &H3[nH3++];
                        ht->face = NULL;
                        ht->model = o;
                        int ix[3] = {ia, ib, ic};
                        for (int qq = 0; qq < 3; qq++) {
                            ht->x[qq] = (float)(C3W / 2 + C3f * Cq[ix[qq]][0] / Cq[ix[qq]][2]);
                            ht->y[qq] = (float)(C3H / 2 - C3f * Cq[ix[qq]][1] / Cq[ix[qq]][2]);
                        }
                        ht->depth = (float)((Cq[ia][2] + Cq[ib][2] + Cq[ic][2]) / 3);
                        ht->lay = ground;
                        ht->ymax = (float)fmax(Wq[ia][1], fmax(Wq[ib][1], Wq[ic][1]));
                    }
                    CV A, B, Cv;
                    memcpy(A.c, Cq[ia], sizeof A.c);
                    memcpy(B.c, Cq[ib], sizeof B.c);
                    memcpy(Cv.c, Cq[ic], sizeof Cv.c);
                    A.u = A.v = B.u = B.v = Cv.u = Cv.v = 0;
                    T3_YMAX = (float)fmax(Wq[ia][1], fmax(Wq[ib][1], Wq[ic][1]));
                    T3_GROUND = ground;
                    triEmit(A, B, Cv, col, NULL, NULL);
                }
            }
        }
    }
}

/* SteamFunk 3D 기체: 보는 방향에 가장 가까운 축으로 칸 가운데마다 자른 층 — 층 안의 사각형 (이웃 칸 가운데 넷) 을
 *   꼭짓점마다 투명도로 넣음 (먼 것부터는 3D 정렬이 함)
 *   층 하나의 투명도 = 1 − e^(−밀도 × 짙기 × 2 / 층 수) (상자를 꿰뚫어 보면 2D 와 비슷한 짙기 · 칸 크기와 상관없음) ·
 *     거의 빈 사각형은 건너뜀 */
/* 기체를 가리는 물체: 깊이 버퍼가 없어 기체 층을 단단한 물체와 깊이로 섞어 정렬하면 큰 면 (삼각형 하나 = 깊이 하나)
 *   과 작은 기체 칸의 차례가
   어긋나 굴뚝이 대각선으로 반쪽만 덮이는 등 깨져 보였음 → 기체는 모든 물체 다음에 그리고, 칸 가운데에서 눈까지의
     선분이 불투명한 모델 (돌린 상자 · 공은 타원체) 을
   지나면 그 칸을 투명하게 함 */
typedef struct {
    double M[3][3], P[3], lo[3], hi[3];
    int ball;
} Occ3;

static Occ3 *OCC;
static int nOCC, capOCC;

static void occBuild(DrawList *dl) {
    nOCC = 0;
    for (int i = 0; i < dl->n; i++) {
        Obj *o = dl->v[i];
        if (o->kind != OK_M3D || !o->m3 || !o->m3->model || o->gas || o->off || (o->alpha >= 0 && o->alpha < 255))
            continue;
        Model3 *md = o->m3->model;
        M3 *m = o->m3;
        if (md->nv < 1) continue;
        double s[3] = {o->scale[0], o->scale[1], m->sz};
        if (s[0] == 0 || s[1] == 0 || s[2] == 0) continue;
        if (nOCC >= capOCC) {
            capOCC = capOCC * 2 + 32;
            OCC = jb_realloc(OCC, sizeof(Occ3) * capOCC);
        }
        Occ3 *q = &OCC[nOCC++];
        for (int a = 0; a < 3; a++) {
            q->lo[a] = 1e30;
            q->hi[a] = -1e30;
        }
        for (int k = 0; k < md->nv; k++)
            for (int a = 0; a < 3; a++) {
                q->lo[a] = fmin(q->lo[a], md->v[k][a]);
                q->hi[a] = fmax(q->hi[a], md->v[k][a]);
            }
        /* 말랑한 몸은 조금 부풂 */
        if (o->soft)
            for (int a = 0; a < 3; a++) {
                double e = 0.08 * (q->hi[a] - q->lo[a]);
                q->lo[a] -= e;
                q->hi[a] += e;
            }
        q->ball = md->name && !strcmp(md->name, "sphere");
        /* 그리기: 크기 → Z → X → Y → 위치 · 거꾸로 = (w − P) 를 Y⁻¹ → X⁻¹ → Z⁻¹ → ÷ 크기 */
        double rx = m->rot[0] * D2R, ry = m->rot[1] * D2R, rz = m->rot[2] * D2R, cx = cos(rx), sx = sin(rx),
               cy = cos(ry), sy = sin(ry), cz = cos(rz), sz = sin(rz);
        double Yi[3][3] = {{cy, 0, -sy}, {0, 1, 0}, {sy, 0, cy}}, Xi[3][3] = {{1, 0, 0}, {0, cx, sx}, {0, -sx, cx}},
               Zi[3][3] = {{cz, sz, 0}, {-sz, cz, 0}, {0, 0, 1}}, T[3][3], U[3][3];
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) {
                T[r][c] = 0;
                for (int k = 0; k < 3; k++) T[r][c] += Xi[r][k] * Yi[k][c];
            }
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) {
                U[r][c] = 0;
                for (int k = 0; k < 3; k++) U[r][c] += Zi[r][k] * T[k][c];
            }
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) q->M[r][c] = U[r][c] / s[r];
        q->P[0] = o->pos[0];
        q->P[1] = o->pos[1];
        q->P[2] = m->z;
        /* 납작한 모델 (setPlane 같은 한 겹 면) 은 뒤에서 보면 그리지 않으므로 (뒷면) 가리지도 않음 — 바닥 아래에서
         * 올려다보면 기체가 통째로 사라졌음 */
        for (int a = 0; a < 3; a++)
            if (q->hi[a] - q->lo[a] <= 1e-9 * (1 + fabs(q->hi[a]))) {
                double pe[3] = {C3E[0] - q->P[0], C3E[1] - q->P[1], C3E[2] - q->P[2]},
                       e = q->M[a][0] * pe[0] + q->M[a][1] * pe[1] + q->M[a][2] * pe[2];
                if (e < q->lo[a]) {
                    nOCC--;
                    break;
                }
            }
    }
}

/* 눈에서 dir 쪽으로 가는 반직선이 가리는 물체에 처음 닿는 거리 (없으면 tmax) · 눈이 안에 든 물체는 셈하지 않음 · OC =
 * 이 기체에 걸칠 수 있는 것만 */
static int *OCI;
static int nOCI, capOCI;

static double occT(const double *dir, double tmax) {
    for (int n = 0; n < nOCI; n++) {
        const Occ3 *q = &OCC[OCI[n]];
        double a[3], d[3], pa[3] = {C3E[0] - q->P[0], C3E[1] - q->P[1], C3E[2] - q->P[2]};
        for (int r = 0; r < 3; r++) {
            a[r] = q->M[r][0] * pa[0] + q->M[r][1] * pa[1] + q->M[r][2] * pa[2];
            d[r] = q->M[r][0] * dir[0] + q->M[r][1] * dir[1] + q->M[r][2] * dir[2];
        }
        double t0 = -1e30, t1 = 1e30;
        if (q->ball) { /* 상자에 꼭 맞는 타원체 → 단위 공 */
            double A = 0, B = 0, C = -1;
            int bad = 0;
            for (int r = 0; r < 3; r++) {
                double h = (q->hi[r] - q->lo[r]) / 2, c = (q->hi[r] + q->lo[r]) / 2;
                if (h <= 0) {
                    bad = 1;
                    break;
                }
                double p = (a[r] - c) / h, v = d[r] / h;
                A += v * v;
                B += 2 * p * v;
                C += p * p;
            }
            if (bad || A <= 0) continue;
            double D = B * B - 4 * A * C;
            if (D < 0) continue;
            double sq = sqrt(D);
            t0 = (-B - sq) / (2 * A);
            t1 = (-B + sq) / (2 * A);
        } else {
            int miss = 0;
            for (int r = 0; r < 3 && !miss; r++) {
                if (fabs(d[r]) < 1e-12) {
                    if (a[r] < q->lo[r] || a[r] > q->hi[r]) miss = 1;
                    continue;
                }
                double u0 = (q->lo[r] - a[r]) / d[r], u1 = (q->hi[r] - a[r]) / d[r];
                if (u0 > u1) {
                    double t = u0;
                    u0 = u1;
                    u1 = t;
                }
                if (u0 > t0) t0 = u0;
                if (u1 < t1) t1 = u1;
                if (t0 > t1) miss = 1;
            }
            if (miss) continue;
        }
        if (t0 > 0 && t0 < tmax) tmax = t0; /* t0 <= 0 = 눈이 안에 있거나 뒤 */
    }
    return tmax;
}

/* SteamFunk 3D 기체 = 광선 진행 (ray marching): 화면에서 기체 상자가 덮는 곳만 낮은 해상도 (화소 P × P 마다 광선 하나) 로
   눈 → 상자 안을 반 칸 걸음으로 걸으며 밀도 · 뜨거움을 세 방향 선형 보간 (주변 칸과 섞음) 해 앞에서부터 쌓음
     (부동소수로 쌓고 마지막에 한 번만 8 비트) →
   선형으로 늘려 물체 다음에 그림. 예전의 칸마다 층 하나 (꼭짓점 투명도 삼각형) 는 층 가장자리 · 옅은 곳의 8 비트
     투명도가 계단처럼 보였음.
   가리는 물체 (불투명한 모델 · 돌린 상자 · 공) 에 닿으면 그 광선은 거기서 멈춤 · 구간을 반 칸 안팎의 같은 걸음으로
     나눠 가운데에서 잼 */
/* 기체 광선 하나 (화면 sx, sy): out = 앞곱 r g b · 투명도 · 가리개에 막힘 (1/0) · 막힌 거리 */
typedef struct {
    const double *lo, *hi;
    double cs, invcs, h, soft, sig, sigH;
    int hot, N0, N1, N2, S1, S2, B0, B1, B2;
    const unsigned char *BK;
    const float *D, *TT;
    int c0[3], c1[3];
} GasRay;

static void gasRay(const GasRay *K, double sx, double sy, float *out) {
    out[0] = out[1] = out[2] = out[3] = out[4] = out[5] = 0;
    const double *lo = K->lo, *hi = K->hi;
    int N0 = K->N0, N1 = K->N1, N2 = K->N2, S1 = K->S1, S2 = K->S2, B0 = K->B0, B1 = K->B1, B2 = K->B2, hot = K->hot;
    double cx = sx - C3W / 2, cy = C3H / 2 - sy, dir[3];
    for (int a = 0; a < 3; a++) dir[a] = C3F[a] * C3f + C3R[a] * cx + C3U[a] * cy;
    double L = sqrt(dot3(dir, dir));
    for (int a = 0; a < 3; a++) dir[a] /= L;
    double t0 = NEAR3, t1 = 1e30; /* 상자와 만나는 구간 */
    for (int a = 0; a < 3; a++) {
        if (fabs(dir[a]) < 1e-12) {
            if (C3E[a] < lo[a] || C3E[a] > hi[a]) return;
            continue;
        }
        double u0 = (lo[a] - C3E[a]) / dir[a], u1 = (hi[a] - C3E[a]) / dir[a];
        if (u0 > u1) {
            double t = u0;
            u0 = u1;
            u1 = t;
        }
        if (u0 > t0) t0 = u0;
        if (u1 < t1) t1 = u1;
        if (t0 >= t1) return;
    }
    double tStop = 1e30; /* 가리는 물체에 닿은 거리 — 바로 앞 (0.35 칸) 만 살짝 옅게 (윤곽이 딱딱하지 않게) */
    if (nOCI) {
        double tt = occT(dir, t1);
        if (tt < t1) {
            t1 = tt;
            tStop = tt;
            out[4] = 1;
            out[5] = (float)tt;
        }
        if (t1 <= t0) return;
    }
    double Ar = 0, Cr = 0, Cg = 0, Cb = 0, h = K->h, soft = K->soft, invcs = K->invcs;
    /* 구간을 똑같이 나눠 가운데에서 잼 (얇은 곳도 걸음 수에 따라 띄엄띄엄하지 않게) */
    int ns = (int)ceil((t1 - t0) / h);
    if (ns < 1) ns = 1;
    double hs = (t1 - t0) / ns;
    for (int si = 0; si < ns && Ar < 0.995; si++) {
        double t = t0 + (si + 0.5) * hs;
        double gx = (C3E[0] + dir[0] * t - lo[0]) * invcs - 0.5, gy = (C3E[1] + dir[1] * t - lo[1]) * invcs - 0.5,
               gz = (C3E[2] + dir[2] * t - lo[2]) * invcs - 0.5;
        if (gx < -0.5) gx = -0.5;
        if (gy < -0.5) gy = -0.5;
        if (gz < -0.5) gz = -0.5;
        int bi = (int)(gx + 0.5) >> 2, bj = (int)(gy + 0.5) >> 2, bk = (int)(gz + 0.5) >> 2;
        if (bi >= B0) bi = B0 - 1;
        if (bj >= B1) bj = B1 - 1;
        if (bk >= B2) bk = B2 - 1;
        if (!K->BK[bi + B0 * (bj + B1 * bk)]) continue;
        int i0 = (int)floor(gx), j0 = (int)floor(gy), k0 = (int)floor(gz);
        double fx = gx - i0, fy = gy - j0, fz = gz - k0;
        if (i0 < 0) {
            i0 = 0;
            fx = 0;
        } else if (i0 > N0 - 2) {
            i0 = N0 - 2;
            fx = fmin(1, gx - i0);
        }
        if (j0 < 0) {
            j0 = 0;
            fy = 0;
        } else if (j0 > N1 - 2) {
            j0 = N1 - 2;
            fy = fmin(1, gy - j0);
        }
        if (k0 < 0) {
            k0 = 0;
            fz = 0;
        } else if (k0 > N2 - 2) {
            k0 = N2 - 2;
            fz = fmin(1, gz - k0);
        }
        int c = i0 + S1 * j0 + S2 * k0;
        double ex = 1 - fx, ey = 1 - fy, ez = 1 - fz, w[8] = {ex * ey * ez, fx * ey * ez, ex * fy * ez, fx * fy * ez,
                                                              ex * ey * fz, fx * ey * fz, ex * fy * fz, fx * fy * fz};
        int o8[8] = {c, c + 1, c + S1, c + S1 + 1, c + S2, c + S2 + 1, c + S2 + S1, c + S2 + S1 + 1};
        double dd = 0, TT8 = 0;
        for (int e = 0; e < 8; e++) {
            dd += w[e] * K->D[o8[e]];
            if (hot) TT8 += w[e] * K->TT[o8[e]];
        }
        double ext = dd * K->sig;
        if (hot && TT8 > 0.05) ext += K->sigH * fmin(1, TT8);
        if (ext <= 1e-6) continue;
        if (t > tStop - soft) {
            double x = (tStop - t) / soft;
            ext *= x * x;
        }
        double a = 1 - exp(-ext * hs);
        if (OJE_EXR > 0) a *= 1 - exFog(t);
        double hh = hot ? fmin(1, TT8 * 1.2) : 0, wgt = (1 - Ar) * a;
        Cr += wgt * (K->c0[0] + (K->c1[0] - K->c0[0]) * hh);
        Cg += wgt * (K->c0[1] + (K->c1[1] - K->c0[1]) * hh);
        Cb += wgt * (K->c0[2] + (K->c1[2] - K->c0[2]) * hh);
        Ar += wgt;
    }
    out[0] = (float)Cr;
    out[1] = (float)Cg;
    out[2] = (float)Cb;
    out[3] = (float)Ar;
}

typedef struct {
    SDL_Texture *t;
    int w, h;
    float *buf;
    int cap;
} GasRT;

/* 아래 일들을 여러 코어로 (칸 · 줄마다 서로 상관없음) */
typedef struct {
    const float *in;
    float *out;
    int S, NA;
} GasBlur;

static void gasBlurRun(void *cx, int a, int b) { /* 한 축 [1 2 1] 흐림 */
    const GasBlur *Q = cx;
    const float *in = Q->in;
    int S = Q->S, NA = Q->NA;
    for (int c = a; c < b; c++) {
        int ia = (c / S) % NA;
        float l = ia > 0 ? in[c - S] : in[c], r = ia + 1 < NA ? in[c + S] : in[c];
        Q->out[c] = 0.25f * l + 0.5f * in[c] + 0.25f * r;
    }
}

typedef struct {
    float *D, *T; /* T = NULL: 뜨거움 없음 */
    int N0, N1, N2;
} GasFade;

static void gasFadeRun(void *cx, int a, int b) { /* 상자 면 가까이에서 0 으로 */
    const GasFade *Q = cx;
    int N0 = Q->N0, N1 = Q->N1, N2 = Q->N2, S2 = N0 * N1;
    double fade = 2.0; /* 칸 */
    for (int c = a; c < b; c++) {
        int i = c % N0, j = (c / N0) % N1, k = c / S2;
        double m = 1;
        int e[3] = {i < N0 - 1 - i ? i : N0 - 1 - i, j < N1 - 1 - j ? j : N1 - 1 - j, k < N2 - 1 - k ? k : N2 - 1 - k};
        for (int q = 0; q < 3; q++)
            if (e[q] < fade) {
                double x = (e[q] + 0.5) / (fade + 0.5);
                m *= x * x * (3 - 2 * x);
            }
        Q->D[c] *= (float)m;
        if (Q->T) Q->T[c] *= (float)m;
    }
}

typedef struct {
    const GasRay *K;
    double x0, y0;
    int P, U, bw, bh, ow, any;
    float *LF, *FO;
    unsigned char *OF;
    const unsigned char *EG;
    const int *XI, *YI;
    const float *XF, *YF;
} GasImg;

static void gasLowRun(void *cx, int a, int b) { /* 낮은 해상도의 줄 */
    GasImg *Q = cx;
    int any = 0;
    for (int py = a; py < b; py++)
        for (int px = 0; px < Q->bw; px++) {
            float *f = Q->LF + ((size_t)py * Q->bw + px) * 6;
            gasRay(Q->K, Q->x0 + (px + 0.5) * Q->P, Q->y0 + (py + 0.5) * Q->P, f);
            if (f[3] > 1e-3f) any = 1;
        }
    if (any) __atomic_store_n(&Q->any, 1, __ATOMIC_RELAXED);
}

static void gasFineRun(void *cx, int a, int b) { /* 화소 U 마다: 늘리거나 (윤곽이면) 광선을 다시 쏨 */
    const GasImg *Q = cx;
    int bw = Q->bw, bh = Q->bh, ow = Q->ow, U = Q->U;
    const float *LF = Q->LF, *XF = Q->XF;
    const int *XI = Q->XI;
    float *FO = Q->FO;
    unsigned char *OF = Q->OF;
    for (int oy = a; oy < b; oy++) {
        int j0 = Q->YI[oy], j1 = j0 + 1 < bh ? j0 + 1 : j0;
        float fy = Q->YF[oy];
        const float *R0 = LF + (size_t)j0 * bw * 6, *R1 = LF + (size_t)j1 * bw * 6;
        const unsigned char *E0 = Q->EG + j0 * bw, *E1 = Q->EG + j1 * bw;
        for (int ox = 0; ox < ow; ox++) {
            int i0 = XI[ox], i1 = i0 + 1 < bw ? i0 + 1 : i0;
            float fx = XF[ox];
            size_t oi = (size_t)oy * ow + ox;
            float *c = FO + oi * 4;
            if (E0[i0] | E0[i1] | E1[i0] | E1[i1]) {
                float cc[6];
                gasRay(Q->K, Q->x0 + (ox + 0.5) * U, Q->y0 + (oy + 0.5) * U, cc);
                for (int k = 0; k < 4; k++) c[k] = cc[k];
                OF[oi] = cc[4] > 0 ? 2 : 1;
                continue;
            }
            const float *pa = R0 + i0 * 6, *pb = R0 + i1 * 6, *pd = R1 + i0 * 6, *pe = R1 + i1 * 6;
            OF[oi] = 0;
            if (pa[3] + pb[3] + pd[3] + pe[3] < 1e-4f) {
                c[0] = c[1] = c[2] = c[3] = 0;
                continue;
            }
            float w0 = (1 - fx) * (1 - fy), w1 = fx * (1 - fy), w2 = (1 - fx) * fy, w3 = fx * fy;
            for (int k = 0; k < 4; k++) c[k] = w0 * pa[k] + w1 * pb[k] + w2 * pd[k] + w3 * pe[k];
        }
    }
}

static void gasPackRun(void *cx, int a, int b) { /* 앞곱 색 → 8 비트 */
    const float *FO = ((void **)cx)[0];
    unsigned char *PX = ((void **)cx)[1];
    for (int oi = a; oi < b; oi++) {
        const float *c = FO + (size_t)oi * 4;
        unsigned char *out = PX + (size_t)oi * 4;
        if (c[3] < 1e-3f) {
            out[0] = out[1] = out[2] = out[3] = 0;
            continue;
        }
        out[0] = (unsigned char)fmin(255, c[0] / c[3] + 0.5);
        out[1] = (unsigned char)fmin(255, c[1] / c[3] + 0.5);
        out[2] = (unsigned char)fmin(255, c[2] / c[3] + 0.5);
        out[3] = (unsigned char)fmin(255, c[3] * 255 + 0.5);
    }
}

static void gasDraw3(Obj *o) {
    Gas *g = o->gas;
    int N0 = g->N[0], N1 = g->N[1], N2 = g->N[2];
    if (N0 < 2 || N1 < 2 || N2 < 2) return;
    double cs = g->cs, lo[3] = {g->lo[0], g->lo[1], g->lo[2]},
           hi[3] = {lo[0] + N0 * cs, lo[1] + N1 * cs, lo[2] + N2 * cs};
    /* 화면에서 상자가 덮는 곳 */
    double x0 = 1e30, y0 = 1e30, x1 = -1e30, y1 = -1e30, zfar = 0;
    int behind = 0;
    for (int k = 0; k < 8; k++) {
        double W[3] = {k & 1 ? hi[0] : lo[0], k & 2 ? hi[1] : lo[1], k & 4 ? hi[2] : lo[2]},
               d[3] = {W[0] - C3E[0], W[1] - C3E[1], W[2] - C3E[2]};
        double cx = dot3(d, C3R), cy = dot3(d, C3U), cz = dot3(d, C3F);
        if (cz > zfar) zfar = cz;
        if (cz < NEAR3) {
            behind = 1;
            continue;
        }
        double sx = C3W / 2 + C3f * cx / cz, sy = C3H / 2 - C3f * cy / cz;
        x0 = fmin(x0, sx);
        x1 = fmax(x1, sx);
        y0 = fmin(y0, sy);
        y1 = fmax(y1, sy);
    }
    if (zfar < NEAR3) return;
    if (behind) {
        x0 = 0;
        y0 = 0;
        x1 = C3W;
        y1 = C3H;
    }
    x0 = fmax(0, floor(x0));
    y0 = fmax(0, floor(y0));
    x1 = fmin(C3W, ceil(x1));
    y1 = fmin(C3H, ceil(y1));
    if (x1 - x0 < 1 || y1 - y0 < 1) return;
    /* 광선 ≤ 약 9천 (기체는 흐릿해 낮은 해상도를 늘려도 티가 안 남) */
    double area = (x1 - x0) * (y1 - y0);
    int P = (int)ceil(sqrt(area / 9000.0));
    if (P < 3) P = 3;
    int bw = (int)ceil((x1 - x0) / P) + 1, bh = (int)ceil((y1 - y0) / P) + 1;
    /* 이 기체에 걸칠 수 있는 가리개만 (카메라 공간 둘레 구 · 상자보다 멀면 뺌) */
    nOCI = 0;
    for (int i = 0; i < nOCC; i++) {
        const Occ3 *q = &OCC[i];
        double c[3], r = 0;
        for (int a = 0; a < 3; a++) c[a] = (q->lo[a] + q->hi[a]) / 2;
        /* 둘레 구: 모델 공간 상자 반대각선 × 크기 (M 의 역 = 크기 · 회전) — 세계 반지름은 상자 모서리를 세계로 보낸
         * 것의 최대 */
        double Mi[3][3], det = q->M[0][0] * (q->M[1][1] * q->M[2][2] - q->M[1][2] * q->M[2][1]) -
                               q->M[0][1] * (q->M[1][0] * q->M[2][2] - q->M[1][2] * q->M[2][0]) +
                               q->M[0][2] * (q->M[1][0] * q->M[2][1] - q->M[1][1] * q->M[2][0]);
        if (fabs(det) < 1e-18) continue;
        Mi[0][0] = (q->M[1][1] * q->M[2][2] - q->M[1][2] * q->M[2][1]) / det;
        Mi[0][1] = (q->M[0][2] * q->M[2][1] - q->M[0][1] * q->M[2][2]) / det;
        Mi[0][2] = (q->M[0][1] * q->M[1][2] - q->M[0][2] * q->M[1][1]) / det;
        Mi[1][0] = (q->M[1][2] * q->M[2][0] - q->M[1][0] * q->M[2][2]) / det;
        Mi[1][1] = (q->M[0][0] * q->M[2][2] - q->M[0][2] * q->M[2][0]) / det;
        Mi[1][2] = (q->M[0][2] * q->M[1][0] - q->M[0][0] * q->M[1][2]) / det;
        Mi[2][0] = (q->M[1][0] * q->M[2][1] - q->M[1][1] * q->M[2][0]) / det;
        Mi[2][1] = (q->M[0][1] * q->M[2][0] - q->M[0][0] * q->M[2][1]) / det;
        Mi[2][2] = (q->M[0][0] * q->M[1][1] - q->M[0][1] * q->M[1][0]) / det;
        double wc[3];
        for (int a = 0; a < 3; a++) wc[a] = q->P[a] + Mi[a][0] * c[0] + Mi[a][1] * c[1] + Mi[a][2] * c[2];
        for (int k = 0; k < 8; k++) {
            double e[3] = {(k & 1 ? q->hi[0] : q->lo[0]) - c[0], (k & 2 ? q->hi[1] : q->lo[1]) - c[1],
                           (k & 4 ? q->hi[2] : q->lo[2]) - c[2]},
                   w[3];
            for (int a = 0; a < 3; a++) w[a] = Mi[a][0] * e[0] + Mi[a][1] * e[1] + Mi[a][2] * e[2];
            r = fmax(r, sqrt(dot3(w, w)));
        }
        double d[3] = {wc[0] - C3E[0], wc[1] - C3E[1], wc[2] - C3E[2]}, cz = dot3(d, C3F);
        if (cz - r > zfar) continue; /* 상자보다 멂 */
        if (cz - r > NEAR3) { /* 화면에서 기체 칸과 겹치지 않으면 뺌 */
            double sx = C3W / 2 + C3f * dot3(d, C3R) / cz, sy = C3H / 2 - C3f * dot3(d, C3U) / cz,
                   sr = r * C3f / (cz - r);
            if (sx + sr < x0 || sx - sr > x1 || sy + sr < y0 || sy - sr > y1) continue;
        }
        if (nOCI >= capOCI) {
            capOCI = capOCI * 2 + 32;
            OCI = jb_realloc(OCI, sizeof(int) * capOCI);
        }
        OCI[nOCI++] = i;
    }
    /* 빈 곳 건너뛰기: 4 × 4 × 4 칸 덩어리마다 보이는 것이 있는지 */
    int B0 = (N0 + 3) >> 2, B1 = (N1 + 3) >> 2, B2 = (N2 + 3) >> 2, nB = B0 * B1 * B2, n = N0 * N1 * N2;
    static unsigned char *BK;
    static int capBK;
    if (nB > capBK) {
        capBK = nB;
        BK = jb_realloc(BK, capBK);
    }
    memset(BK, 0, nB);
    int hot = g->hasHot, S1 = N0, S2 = N0 * N1;
    /* 그리기용 밀도 · 뜨거움 = 세 축으로 [1 2 1] 흐림 (칸 무늬가 보이지 않게) × 상자 면 가까이에서 0 으로 (상자
     * 경계가 곧은 선 · 네모로 잘려 보이지 않게) */
    static float *RD, *RT2, *TMP;
    static int capR;
    if (n > capR) {
        capR = n;
        RD = jb_realloc(RD, sizeof(float) * n);
        RT2 = jb_realloc(RT2, sizeof(float) * n);
        TMP = jb_realloc(TMP, sizeof(float) * n);
    }
    {
        /* 몸에 막힌 칸은 밀도 0 이라 보간하면 물체 앞 한 칸이 비어 물체 둘레에 곧은 껍질 (결계) 처럼 보였음 → 막힌
         * 칸을 둘레 열린 칸의 평균으로 채운 사본을 흐림 */
        const float *src[2] = {g->d, g->T};
        if (g->sol) {
            static float *FD, *FT;
            static int capF;
            if (n > capF) {
                capF = n;
                FD = jb_realloc(FD, sizeof(float) * n);
                FT = jb_realloc(FT, sizeof(float) * n);
            }
            memcpy(FD, g->d, sizeof(float) * n);
            if (hot) memcpy(FT, g->T, sizeof(float) * n);
            int NN0[3] = {N0, N1, N2}, SS0[3] = {1, S1, S2};
            for (int c = 0; c < n; c++)
                if (g->sol[c]) {
                    int cc[3] = {c % N0, (c / N0) % N1, c / S2};
                    float sd = 0, sT = 0;
                    int m = 0;
                    for (int e = 0; e < 6; e++) {
                        int a = e >> 1, sg = (e & 1) ? 1 : -1;
                        if (cc[a] + sg < 0 || cc[a] + sg >= NN0[a]) continue;
                        int q = c + sg * SS0[a];
                        if (g->sol[q]) continue;
                        sd += g->d[q];
                        sT += g->T[q];
                        m++;
                    }
                    FD[c] = m ? sd / m : 0;
                    if (hot) FT[c] = m ? sT / m : 0;
                }
            src[0] = FD;
            src[1] = FT;
        }
        float *dst[2] = {RD, RT2};
        int NN[3] = {N0, N1, N2}, SS[3] = {1, S1, S2};
        for (int f = 0; f < (hot ? 2 : 1); f++) {
            /* x: 원본 → TMP · y: TMP → 결과 · z: 결과 → TMP → 결과 */
            const float *in = src[f];
            float *outs[3] = {TMP, dst[f], TMP};
            for (int a = 0; a < 3; a++) {
                GasBlur Q = {in, outs[a], SS[a], NN[a]};
                jb_pfor(n, gasBlurRun, &Q, 6000);
                in = outs[a];
            }
            memcpy(dst[f], TMP, sizeof(float) * n);
        }
        GasFade Q = {RD, hot ? RT2 : NULL, N0, N1, N2};
        jb_pfor(n, gasFadeRun, &Q, 6000);
    }
    const float *D = RD, *TT = RT2;
    for (int c = 0; c < n; c++)
        if (D[c] > 1e-4f || (hot && TT[c] > 0.05f)) {
            int i = c % N0, j = (c / N0) % N1, k = c / S2;
            /* 보간은 옆 칸까지 번지므로 둘레 덩어리도 */
            for (int dk = -1; dk <= 1; dk++)
                for (int dj = -1; dj <= 1; dj++)
                    for (int di = -1; di <= 1; di++) {
                        int a = (i + di) >> 2, b = (j + dj) >> 2, e = (k + dk) >> 2;
                        if (i + di < 0 || j + dj < 0 || k + dk < 0 || a >= B0 || b >= B1 || e >= B2) continue;
                        BK[a + B0 * (b + B1 * e)] = 1;
                    }
        }
    int r0, g0, b0, r1, g1, b1;
    hexRGB(g->color, &r0, &g0, &b0);
    if (hot) hexRGB(g->hot, &r1, &g1, &b1);
    else {
        r1 = r0;
        g1 = g0;
        b1 = b0;
    }
    int ax = 0;
    for (int a = 1; a < 3; a++)
        if (fabs(C3F[a]) > fabs(C3F[ax])) ax = a;
    double depthAx = g->N[ax] * cs; /* 예전과 같은 짙기: 보는 축 상자 두께를 지나면 광학 깊이 2 × 짙기 × 밀도 */
    double sigH = hot ? 0.35 * 8.0 / depthAx : 0;
    GasRay K = {
        lo, hi, cs, 1.0 / cs, cs * 0.9,     cs * 0.35,   g->opac * 2.0 / depthAx, sigH, hot, N0, N1, N2, S1, S2, B0, B1,
        B2, BK, D,  TT,       {r0, g0, b0}, {r1, g1, b1}};
    /* 1) 낮은 해상도: 텍셀마다 앞곱 색 (premultiplied) · 투명도 + 가리개에 막혔는지 · 막힌 거리 */
    static float *LF;
    static int capLF;
    if (bw * bh * 6 > capLF) {
        capLF = bw * bh * 6;
        LF = jb_realloc(LF, sizeof(float) * capLF);
    }
    GasImg IQ;
    memset(&IQ, 0, sizeof IQ);
    IQ.K = &K;
    IQ.x0 = x0;
    IQ.y0 = y0;
    IQ.P = P;
    IQ.bw = bw;
    IQ.bh = bh;
    IQ.LF = LF;
    jb_pfor(bh, gasLowRun, &IQ, 4);
    if (!IQ.any) return;
    /* 2) 가리개 윤곽 (이웃 텍셀과 막힘 여부 · 막힌 거리가 다름) — 여기를 낮은 해상도로 늘리면 물체 둘레가 계단 · 네모
     * 덩어리로 깨져 보였음 */
    static unsigned char *EG;
    static int capEG;
    if (bw * bh > capEG) {
        capEG = bw * bh;
        EG = jb_realloc(EG, capEG);
    }
    memset(EG, 0, bw * bh);
    int anyEdge = 0;
    double dT = cs * 1.5;
    for (int py = 0; py < bh; py++)
        for (int px = 0; px < bw; px++) {
            const float *f = LF + ((size_t)py * bw + px) * 6;
            for (int e = 0; e < 2; e++) {
                int nx = px + (e == 0), ny = py + (e == 1);
                if (nx >= bw || ny >= bh) continue;
                const float *q = LF + ((size_t)ny * bw + nx) * 6;
                /* 기체 짙기가 거의 같으면 (둘 다 빔 · 바닥처럼 매끈히 이어진 가리개) 늘려도 티 안 남 */
                if (fabsf(f[3] - q[3]) < 0.03f) continue;
                if ((f[4] > 0) != (q[4] > 0) || (f[4] > 0 && fabs(f[5] - q[5]) > dT)) {
                    EG[py * bw + px] = EG[ny * bw + nx] = 1;
                    anyEdge = 1;
                }
            }
        }
    static GasRT RT; /* 기체 여럿이면 차례로 다시 씀 (그리기 명령은 바로 나감) */
    /* 윤곽이 있으면 화소 U 마다 (P 3 → 1 · 16 → 4) · 없으면 예전처럼 낮은 해상도를 늘림 */
    int U = anyEdge ? (P + 2) / 4 : P;
    if (U < 1) U = 1;
    int ow = anyEdge ? (int)ceil((x1 - x0) / U) : bw, oh = anyEdge ? (int)ceil((y1 - y0) / U) : bh;
    static unsigned char *PX;
    static int capPX;
    if (ow * oh * 4 > capPX) {
        capPX = ow * oh * 4;
        PX = jb_realloc(PX, capPX);
    }
    if (!anyEdge) {
        for (int i = 0; i < bw * bh; i++) {
            const float *f = LF + (size_t)i * 6;
            unsigned char *out = PX + (size_t)i * 4;
            if (f[3] < 1e-3f) {
                out[0] = out[1] = out[2] = out[3] = 0;
                continue;
            }
            out[0] = (unsigned char)fmin(255, f[0] / f[3] + 0.5);
            out[1] = (unsigned char)fmin(255, f[1] / f[3] + 0.5);
            out[2] = (unsigned char)fmin(255, f[2] / f[3] + 0.5);
            out[3] = (unsigned char)fmin(255, f[3] * 255 + 0.5);
        }
        /* 둘레 화소의 색을 이웃의 색으로 (투명한 화소가 검은색이라 늘릴 때 가장자리가 거뭇해지지 않게) */
        for (int py = 0; py < bh; py++)
            for (int px = 0; px < bw; px++) {
                unsigned char *q = PX + ((size_t)py * bw + px) * 4;
                if (q[3]) continue;
                for (int e = 0; e < 4; e++) {
                    int nx = px + (e == 0) - (e == 1), ny = py + (e == 2) - (e == 3);
                    if (nx < 0 || ny < 0 || nx >= bw || ny >= bh) continue;
                    unsigned char *r = PX + ((size_t)ny * bw + nx) * 4;
                    if (r[3]) {
                        q[0] = r[0];
                        q[1] = r[1];
                        q[2] = r[2];
                        break;
                    }
                }
            }
    } else {
        /* 3) 화소 U 마다: 둘레 텍셀 넷이 윤곽이 아니면 앞곱 색을 이중 선형 보간 · 윤곽이면 그 자리에서 광선을 다시 쏨
         * (윤곽 띠만이라 광선 수는 조금 늘어남) */
        static float *FO;
        static unsigned char *OF;
        static int capFO;
        if (ow * oh > capFO) {
            capFO = ow * oh;
            FO = jb_realloc(FO, sizeof(float) * 4 * capFO);
            OF = jb_realloc(OF, capFO);
        }
        /* 열 · 줄마다 둘레 텍셀 · 비율을 미리 (화소마다 floor · 나눗셈 없이) */
        static int *XI;
        static float *XF;
        static int capX;
        int mx = ow > oh ? ow : oh;
        if (mx > capX) {
            capX = mx;
            XI = jb_realloc(XI, sizeof(int) * 2 * capX);
            XF = jb_realloc(XF, sizeof(float) * 2 * capX);
        }
        int *YI = XI + capX;
        float *YF = XF + capX;
        for (int q = 0; q < 2; q++) {
            int n2 = q ? oh : ow, nb = q ? bh : bw;
            int *I = q ? YI : XI;
            float *F = q ? YF : XF;
            for (int k = 0; k < n2; k++) {
                double u = ((k + 0.5) * U) / P - 0.5;
                int i0 = (int)floor(u);
                double f = u - i0;
                if (i0 > nb - 2) {
                    i0 = nb - 2;
                    f = 1;
                }
                if (i0 < 0) {
                    i0 = 0;
                    f = 0;
                }
                I[k] = i0;
                F[k] = (float)f;
            }
        }
        IQ.U = U;
        IQ.ow = ow;
        IQ.FO = FO;
        IQ.OF = OF;
        IQ.EG = EG;
        IQ.XI = XI;
        IQ.YI = YI;
        IQ.XF = XF;
        IQ.YF = YF;
        jb_pfor(oh, gasFineRun, &IQ, 16);
        /* 가리개 윤곽 화소 = 물체 가장자리 화소는 배경과 반쯤 섞여 그려지므로 (경계 흐림) 바로 옆 안 가린 화소의
         * 기체와 반씩 섞음 — 안 하면 윤곽을 따라 거뭇한 톱니 */
        for (int oy = 0; oy < oh; oy++)
            for (int ox = 0; ox < ow; ox++) {
                size_t oi = (size_t)oy * ow + ox;
                if (OF[oi] != 2) continue;
                double s4[4] = {0, 0, 0, 0};
                int m = 0;
                for (int e = 0; e < 4; e++) {
                    int nx = ox + (e == 0) - (e == 1), ny = oy + (e == 2) - (e == 3);
                    if (nx < 0 || ny < 0 || nx >= ow || ny >= oh) continue;
                    size_t ni = (size_t)ny * ow + nx;
                    if (OF[ni] != 1) continue;
                    for (int k = 0; k < 4; k++) s4[k] += FO[ni * 4 + k];
                    m++;
                }
                if (m)
                    for (int k = 0; k < 4; k++) FO[oi * 4 + k] = (float)(0.5 * FO[oi * 4 + k] + 0.5 * s4[k] / m);
            }
        void *cx[2] = {FO, PX};
        jb_pfor(ow * oh, gasPackRun, cx, 8000);
    }
    if (!RT.t || RT.w < ow || RT.h < oh) {
        if (RT.t) SDL_DestroyTexture(RT.t);
        RT.w = ow > RT.w ? ow + 32 : RT.w;
        RT.h = oh > RT.h ? oh + 32 : RT.h;
        RT.t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, RT.w, RT.h);
        if (!RT.t) return;
        SDL_SetTextureBlendMode(RT.t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(RT.t, SDL_ScaleModeLinear);
    }
    SDL_Rect sr = {0, 0, ow, oh};
    SDL_UpdateTexture(RT.t, &sr, PX, ow * 4);
    int al = o->alpha >= 0 ? o->alpha : 255;
    SDL_SetTextureAlphaMod(RT.t, (Uint8)al);
    SDL_SetTextureColorMod(RT.t, 255, 255, 255);
    SDL_Rect src = {0, 0, ow, oh};
    SDL_FRect dst = {(float)x0, (float)y0, (float)(ow * U), (float)(oh * U)};
    SDL_RenderCopyF(ren, RT.t, &src, &dst);
}

static void gasPass(DrawList *dl) {
    occBuild(dl);
    Obj *G[16];
    double Z[16];
    int nG = 0;
    for (int i = 0; i < dl->n && nG < 16; i++) {
        Obj *o = dl->v[i];
        if (o->kind == OK_M3D && o->m3 && o->m3->model && o->alpha != 0 && o->gas && o->gas->dim == 3 && !o->off) {
            Gas *g = o->gas;
            double c[3], d[3];
            for (int a = 0; a < 3; a++) {
                c[a] = g->lo[a] + g->N[a] * g->cs / 2;
                d[a] = c[a] - C3E[a];
            }
            G[nG] = o;
            Z[nG++] = dot3(d, C3F);
        }
    }
    for (int a = 1; a < nG; a++)
        for (int b = a; b > 0 && Z[b - 1] < Z[b]; b--) {
            double t = Z[b];
            Z[b] = Z[b - 1];
            Z[b - 1] = t;
            Obj *q = G[b];
            G[b] = G[b - 1];
            G[b - 1] = q;
        }
    static int st = -1;
    static double tS, t0;
    static int nS;
    if (st < 0) st = getenv("JDH_SFK_STATS") != NULL;
    double a0 = st ? perf_now() : 0;
    for (int k = 0; k < nG; k++) gasDraw3(G[k]);
    /* JDH_SFK_STATS=1 */
    if (st) {
        tS += perf_now() - a0;
        nS++;
        if (!t0) t0 = a0;
        if (a0 - t0 > 2000) {
            fprintf(stderr, "[sfk] 그리기 %.2f ms\n", tS / nS);
            tS = 0;
            nS = 0;
            t0 = a0;
        }
    }
}
