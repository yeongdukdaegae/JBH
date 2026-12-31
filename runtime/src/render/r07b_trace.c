/* r07b_trace.c — 기본 그리기: 환경 · 광선 따라가기
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static float SWCL[17];
static int SWCLON; /* 구름 그림자 (clParams 와 같은 값) */

static void swClRows(int ya, int yb) {
    Img *im = clImg;
    if (!im || !im->px) return;
    double sx = DB_SX > 0 ? DB_SX : 1, h = SWCL[4], T = SWCL[5], K = SWCL[6], R = SWCL[7],
           L[3] = {SWCL[8], SWCL[9], SWCL[10]}, o0 = SWCL[11], o1 = SWCL[12];
    int iw = im->w, ih = im->h;
    const unsigned char *px = (const unsigned char *)im->px;
    for (int y = ya; y <= yb; y++)
        for (int x = 0; x < DBW; x++) {
            double P[3];
            if (!swShVP(x, y, sx, P)) continue;
            double W[3];
            for (int q = 0; q < 3; q++) W[q] = C3E[q] + C3R[q] * P[0] + C3U[q] * P[1] + C3F[q] * P[2];
            double hx = W[0] - C3E[0], hz = W[2] - C3E[2], hd = sqrt(hx * hx + hz * hz),
                   fd = hd <= 0.45 * R ? 1
                        : hd >= R      ? 0
                                       : 1 - (hd - 0.45 * R) / (0.55 * R);
            if (fd <= 0) continue;
            fd = fd * fd * (3 - 2 * fd);
            double t = (h - W[1]) / L[1];
            if (t < 0) continue;
            double u = ((W[0] + L[0] * t) / T + o0) * iw - 0.5, v = ((W[2] + L[2] * t) / T + o1) * ih - 0.5;
            u -= floor(u / iw) * iw;
            v -= floor(v / ih) * ih;
            int i0 = (int)u, j0 = (int)v;
            double ax = u - i0, ay = v - j0;
            int i1 = (i0 + 1) % iw, j1 = (j0 + 1) % ih;
            double a =
                ((px[((size_t)j0 * iw + i0) * 4 + 3] * (1 - ax) + px[((size_t)j0 * iw + i1) * 4 + 3] * ax) * (1 - ay) +
                 (px[((size_t)j1 * iw + i0) * 4 + 3] * (1 - ax) + px[((size_t)j1 * iw + i1) * 4 + 3] * ax) * ay) /
                255.0;
            double f = 1 - K * a * fd;
            if (f >= 0.999) continue;
            unsigned char *c = (unsigned char *)&DBC[(size_t)y * DBW + x];
            for (int q = 0; q < 3; q++) c[q] = (unsigned char)(c[q] * f + 0.5);
        }
}

static void swShRows(int ya, int yb) {
    int S = SWSS;
    double sx = DB_SX > 0 ? DB_SX : 1, tx = swRad * 2 / S;
    for (int y = ya; y <= yb; y++)
        for (int x = 0; x < DBW; x++) {
            double P[3];
            if (!swShVP(x, y, sx, P)) continue;
            double A[3], B[3], a1[3], a2[3], d[3], n[3];
            int ha = x + 1 < DBW && swShVP(x + 1, y, sx, A), hb = x > 0 && swShVP(x - 1, y, sx, B);
            if (ha && hb) {
                if (fabs(A[2] - P[2]) < fabs(P[2] - B[2]))
                    for (int q = 0; q < 3; q++) a1[q] = A[q] - P[q];
                else
                    for (int q = 0; q < 3; q++) a1[q] = P[q] - B[q];
            } else if (ha)
                for (int q = 0; q < 3; q++) a1[q] = A[q] - P[q];
            else if (hb)
                for (int q = 0; q < 3; q++) a1[q] = P[q] - B[q];
            else continue;
            ha = y + 1 <= yb && swShVP(x, y + 1, sx, A);
            hb = y - 1 >= ya && swShVP(x, y - 1, sx, B);
            if (ha && hb) {
                if (fabs(A[2] - P[2]) < fabs(P[2] - B[2]))
                    for (int q = 0; q < 3; q++) a2[q] = P[q] - A[q];
                else
                    for (int q = 0; q < 3; q++) a2[q] = B[q] - P[q];
            } else if (ha)
                for (int q = 0; q < 3; q++) a2[q] = P[q] - A[q];
            else if (hb)
                for (int q = 0; q < 3; q++) a2[q] = B[q] - P[q];
            else {
                if (y + 1 < DBH && swShVP(x, y + 1, sx, A))
                    for (int q = 0; q < 3; q++) a2[q] = P[q] - A[q];
                else if (y > 0 && swShVP(x, y - 1, sx, B))
                    for (int q = 0; q < 3; q++) a2[q] = B[q] - P[q];
                else continue;
            }
            cross3(a1, a2, n);
            double nl_ = sqrt(dot3(n, n));
            if (nl_ < 1e-12) continue;
            for (int q = 0; q < 3; q++) n[q] /= nl_;
            if (dot3(n, P) > 0)
                for (int q = 0; q < 3; q++) n[q] = -n[q];
            double W[3], N[3];
            for (int q = 0; q < 3; q++) {
                W[q] = C3E[q] + C3R[q] * P[0] + C3U[q] * P[1] + C3F[q] * P[2];
                N[q] = C3R[q] * n[0] + C3U[q] * n[1] + C3F[q] * n[2];
            }
            if (GION) giFace(x, y, sx, P, N);
            double nl = dot3(N, swLd);
            if (nl <= 0) continue;
            double hd[3];
            for (int q = 0; q < 3; q++) hd[q] = W[q] - swCc[q];
            double hl = dot3(hd, swLd), h2[3];
            for (int q = 0; q < 3; q++) h2[q] = hd[q] - swLd[q] * hl;
            double ed = sqrt(dot3(h2, h2)) / swRad;
            ed = ed <= 0.75 ? 0 : ed >= 1 ? 1 : (ed - 0.75) / 0.25;
            ed = ed * ed * (3 - 2 * ed);
            if (ed >= 1) continue;
            /* 간접광을 켜면 어두운 방의 모서리로 해가 새지 않게: 빛 쪽 대신 면 방향으로 띄움 */
            double of = GION ? tx * (0.6 + 2.6 * sqrt(fmax(0, 1 - nl * nl))) : 0;
            for (int q = 0; q < 3; q++) d[q] = W[q] + N[q] * of - swE[q];
            double cz = dot3(d, swF);
            if (cz <= 1) continue;
            double u = dot3(d, swR) * swFl / cz + S * 0.5 - 0.5, v = S * 0.5 - dot3(d, swU) * swFl / cz - 0.5;
            int iu = (int)floor(u), iv = (int)floor(v);
            double ax = u - iu, ay = v - iv;
            if (iu < 1 || iv < 1 || iu >= S - 2 || iv >= S - 2) continue;
            double tn = sqrt(fmax(0, 1 - nl * nl)) / fmax(nl, 0.05), b = tx * (1.5 + fmin(tn, 8.0) * 1.2), vis = 0,
                   wx[4] = {1 - ax, 1, 1, ax}, wy[4] = {1 - ay, 1, 1, ay};
            if (GION) b = tx * 0.5;
            /* 3×3 쌍선형 (가장자리 계단 없이) */
            for (int j = 0; j < 4; j++) {
                const float *r = SWSM + (size_t)(iv - 1 + j) * S + iu - 1;
                double sr = 0;
                for (int i = 0; i < 4; i++)
                    if (cz - b <= r[i]) sr += wx[i];
                vis += sr * wy[j];
            }
            vis = vis / 9 * (1 - ed) + ed;
            if (vis >= 0.999) continue;
            double k = swK * nl, f = (swA + (1 - swA) * k * vis) / fmax(1e-3, swA + (1 - swA) * k);
            if (f > 1) f = 1;
            if (f < 0) f = 0;
            if (GION) SWGF[(size_t)y * DBW + x] = (float)f;
            unsigned char *c = (unsigned char *)&DBC[(size_t)y * DBW + x];
            for (int q = 0; q < 3; q++) c[q] = (unsigned char)(c[q] * f + 0.5);
        }
}

static int *DBL, *DBLS, DBLcap, DBLScap; /* 일꾼 몫 (it) 마다 걸치는 삼각형 (차례대로) — 몫마다 전부 훑지 않게 */
static int DBKN[4]; /* 갈래마다 있는지 */

static void dbBand(void *cx, int i0, int i1) {
    (void)cx;

    for (int it = i0; it < i1; it++) {
        /* 두 겹 유리: 1 = 불투명 + 뒤 층 유리 · 6 = 앞 층 유리 + 반투명 */
        static const int P1[3] = {1, 2, 3}, P6[2] = {2, 3};
        int np = DB_PASS == 5 ? 1 : DB_PASS == 6 ? 2 : (DB_RT ? (RT_LAYERS ? 2 : 3) : 2);
        for (int pi = 0; pi < np; pi++) {
            int pass = DB_PASS == 5 ? 5 : DB_PASS == 6 ? P6[pi] : (DB_RT ? P1[pi] : (pi ? 3 : 1));
            if (DB_ONLY && (DB_ONLY == 1) != (pass == 1)) continue;
            int sub = pass == 1 && DB_DEFER ? 2 : 1;
            for (int sp = 0; sp < sub; sp++) { /* 불투명: 번호만 → 색 → 구멍 난 그림 (차례는 번호로 지킴) */
                if (sp == 1) {
                    for (int band = it; (band << 3) < DBH; band += DBNI) {
                        int ya = band << 3, yb = ya + 7;
                        if (yb > DBH - 1) yb = DBH - 1;
                        dbResolve(ya, yb);
                    }
                }
                int want = pass == 1 ? (sub == 2 ? 1 + sp : 0) : pass == 3 || pass == 5 ? 3 : 0, rev = sub == 2 && !sp;
                if (want && !DBKN[want]) continue;
                for (int ln = DBLS[it + 1] - DBLS[it], lk = 0; lk < ln; lk++) {
                    /* 완전히 불투명 = 가까운 것부터 */
                    int ti = DBL[rev ? DBLS[it + 1] - 1 - lk : DBLS[it] + lk];
                    if (want && DBK[ti].k != want) continue;
                    const DbTri *T = &DBT_[ti];
                    if (pass == 1 ? ((T->rt && T->sg >= 0) || !T->op) : pass == 2 ? !T->rt : (T->rt || T->op)) continue;
                    if (sub == 2 && T->fo != !sp) continue;
                    /* 기본 그리기: 금속은 뒤 층 차례에 반사까지 칠함 → 앞 유리가 그 그림을 굴절 · 금속 (sg < 0) 은
                     * 불투명으로도 (바탕색) */
                    if (pass == 2 && RT_LAYERS && (T->sg >= 0 ? T->rl != RT_LAYER : RT_LAYER == 0)) continue;
                    int band = T->y0 >> 3;
                    band += (it - band % DBNI + DBNI) % DBNI;
                    for (; (band << 3) <= T->y1; band += DBNI) {
                        int ya = band << 3, yb = ya + 7;
                        if (ya < T->y0) ya = T->y0;
                        if (yb > T->y1) yb = T->y1;
                        if (sub == 2 && !sp) dbTriId(T, (uint32_t)ti + 1, ya, yb);
                        else dbTri(T, pass, ya, yb, sp ? DBI : NULL);
                    }
                }
            }
            if (pass == 1 && SWSON)
                for (int band = it; (band << 3) < DBH; band += DBNI) {
                    int ya = band << 3, yb = ya + 7;
                    if (yb > DBH - 1) yb = DBH - 1;
                    swShRows(ya, yb);
                }
            /* 불투명을 다 칠한 띠에 해 그림자 */
            if (pass == 1 && SWCLON)
                for (int band = it; (band << 3) < DBH; band += DBNI) {
                    int ya = band << 3, yb = ya + 7;
                    if (yb > DBH - 1) yb = DBH - 1;
                    swClRows(ya, yb);
                } /* 구름 그림자 */
        }
    }
}

/* 투명체 합성: 뒤 (굴절로 비켜 본 배경) × 색별 투과 + 산란 (몸 색) · 프레넬 반사 */
static float DB_UP[3], DB_L[3], DB_SK[3], DB_GR[3],
    DB_LT[65]; /* 반사: 카메라 공간 위 · 해 방향 · 하늘 / 땅 색 (0 ~ 1) */

static void dbEnv(const float *r, float *o) { /* 화면 밖으로 나간 빛 = 하늘 / 땅 (방향으로) */
    float up = r[0] * DB_UP[0] + r[1] * DB_UP[1] + r[2] * DB_UP[2], t = fmaxf(0, fminf(1, up + 0.6f));
    t = t * t * (3 - 2 * t);
    float hz = 1 - fabsf(up);
    hz = hz * hz * hz * 0.35f;
    for (int c = 0; c < 3; c++) o[c] = fminf(1, (DB_GR[c] + (DB_SK[c] - DB_GR[c]) * t + hz) * 0.6f);
}

/* 굴절 빛 따라가기: 앞면 (n) 에서 꺾임 → 닫힌 몸이면 안쪽 면 (뒷면 · 튕기면 앞면) 을 실제 깊이 · 방향으로 찾아 다시
 *   꺾여 나감 (못 나가면 안에서 튕김 · 4 번까지)
   → 화면에서 약 2 화소씩 장면 깊이에 닿을 때까지. 돌려줌 1 닿음 · 0 못 닿음 (fx/fy = 마지막 자리) · −1 안에 갇힘 */
static int DB_NOTHICK = -1;

static int dbTrace(const float *d, const float *Pf, const float *n, float eta, int open, float th, float zf, float *ofx,
                   float *ofy, float *od) {
    float e = 1 / eta, ci = -(d[0] * n[0] + d[1] * n[1] + d[2] * n[2]), kk = 1 - e * e * (1 - ci * ci), t1[3],
          P0[3] = {Pf[0], Pf[1], Pf[2]};
    if (kk < 0) kk = 0;
    for (int c = 0; c < 3; c++) t1[c] = e * d[c] + (e * ci - sqrtf(kk)) * n[c];
    *ofx = -1;
    *ofy = -1;
    if (!open) {
        int ok = 0;
        for (int b = 0; b < 4 && !ok; b++) {
            int toBack = t1[2] >= 0;
            const float *W = toBack ? RBw : RFw, *NN = toBack ? RBn : RFn;
            float L = fmaxf(th, zf * 0.002f), nb[3] = {0, 0, -1};
            int got = 0;
            for (int it = 0; it < 3; it++) {
                float Q[3] = {P0[0] + t1[0] * L, P0[1] + t1[1] * L, P0[2] + t1[2] * L};
                if (Q[2] < 0.05f) break;
                int px = (int)((C3W / 2 + C3f * Q[0] / Q[2]) * DB_SX),
                    py = (int)((C3H / 2 - C3f * Q[1] / Q[2]) * DB_SX);
                if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
                size_t r = (size_t)py * DBW + px;
                if (!(W[r] > 0)) break;
                float zb = 1 / W[r], V[3] = {((px + 0.5f) / DB_SX - C3W / 2) / C3f * zb,
                                             -((py + 0.5f) / DB_SX - C3H / 2) / C3f * zb, zb};
                nb[0] = NN[r * 3];
                nb[1] = NN[r * 3 + 1];
                nb[2] = NN[r * 3 + 2];
                got = 1;
                float dn = t1[0] * nb[0] + t1[1] * nb[1] + t1[2] * nb[2];
                if (fabsf(dn) < 1e-3f) break;
                float L2;
                /* 나가는 자리 = 그 면의 실제 깊이 (이웃 4 화소 사이로 이음) 에 닿는 곳 — 매끈한 법선으로 만든 평면은
                 * 삼각형마다 어긋나 톱니가 생김 */
                if (fabsf(t1[2]) > 0.25f && !DB_PLANEX) {
                    float fx = (C3W / 2 + C3f * Q[0] / Q[2]) * DB_SX - 0.5f,
                          fy = (C3H / 2 - C3f * Q[1] / Q[2]) * DB_SX - 0.5f;
                    int ix = (int)floorf(fx), iy = (int)floorf(fy);
                    float zq = zb;
                    if (ix >= 0 && iy >= 0 && ix + 1 < DBW && iy + 1 < DBH) {
                        size_t r0 = (size_t)iy * DBW + ix;
                        float w00 = W[r0], w10 = W[r0 + 1], w01 = W[r0 + DBW], w11 = W[r0 + DBW + 1];
                        if (w00 > 0 && w10 > 0 && w01 > 0 && w11 > 0 && fabsf(w00 - w11) < w00 * 0.05f &&
                            fabsf(w10 - w01) < w00 * 0.05f) {
                            float ax = fx - ix, ay = fy - iy;
                            zq = (1 / w00) * (1 - ax) * (1 - ay) + (1 / w10) * ax * (1 - ay) +
                                 (1 / w01) * (1 - ax) * ay + (1 / w11) * ax * ay;
                        }
                    }
                    L2 = L + (zq - Q[2]) / t1[2];
                } else L2 = ((V[0] - P0[0]) * nb[0] + (V[1] - P0[1]) * nb[1] + (V[2] - P0[2]) * nb[2]) / dn;
                L = fmaxf(0, fminf(L2, zf * 3));
            }
            { /* 유리 안을 지나는 동안 장면 물체에 먼저 닿으면 거기서 멈춤 (물체가 유리 속 · 유리에 닿음) */
                float Le = got ? L : fminf(th, zf * 3);
                static int NOIN = -1;
                if (NOIN < 0) NOIN = getenv("JDH_T_NOIN") != NULL;
                for (int q = 1; q <= 8 && !NOIN; q++) {
                    float tq = Le * q / 8, Qq[3] = {P0[0] + t1[0] * tq, P0[1] + t1[1] * tq, P0[2] + t1[2] * tq};
                    if (Qq[2] < 0.05f) break;
                    float fx = (C3W / 2 + C3f * Qq[0] / Qq[2]) * DB_SX, fy = (C3H / 2 - C3f * Qq[1] / Qq[2]) * DB_SX;
                    int px = (int)fx, py = (int)fy;
                    if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
                    float zz = DBZ2[(size_t)py * DBW + px];
                    if (zz > 0 && Qq[2] >= 1 / zz) {
                        *ofx = fx - 0.5f;
                        *ofy = fy - 0.5f;
                        if (od) {
                            od[0] = t1[0];
                            od[1] = t1[1];
                            od[2] = t1[2];
                            DBHINT = 0;
                        }
                        return 1;
                    }
                }
            }
            /* 안쪽 면을 못 찾음 = 꺾지 않고 그대로 */
            if (!got) {
                if (b == 0) {
                    float L0 = fminf(th, zf * 3);
                    for (int c = 0; c < 3; c++) P0[c] += t1[c] * L0;
                }
                ok = 1;
                break;
            }
            for (int c = 0; c < 3; c++) P0[c] += t1[c] * L;
            float N[3] = {nb[0], nb[1], nb[2]}, dn = t1[0] * N[0] + t1[1] * N[1] + t1[2] * N[2];
            if (dn > 0) {
                N[0] = -N[0];
                N[1] = -N[1];
                N[2] = -N[2];
                dn = -dn;
            }
            float c2 = -dn, k2 = 1 - eta * eta * (1 - c2 * c2);
            if (k2 >= 0) {
                for (int c = 0; c < 3; c++) t1[c] = eta * t1[c] + (eta * c2 - sqrtf(k2)) * N[c];
                ok = 1;
            } else
                for (int c = 0; c < 3; c++) t1[c] -= 2 * dn * N[c]; /* 안에서 전반사 */
        }
        if (!ok) return -1;
    }
    if (DB_NOTHICK < 0) DB_NOTHICK = getenv("JDH_NOTHICK") != NULL;
    if (od) {
        od[0] = t1[0];
        od[1] = t1[1];
        od[2] = t1[2];
    }
    int beh = 0;
    float sA = 0, sB = -1, st = 0, ds = zf * 0.01f, lx = (C3W / 2 + C3f * P0[0] / P0[2]) * DB_SX,
          ly = (C3H / 2 - C3f * P0[1] / P0[2]) * DB_SX;
    /* (최적화) 첫 걸음을 화면에서 2 화소가 되게 바로 잡음 (아주 작은 걸음부터 두 배씩 늘리지 않음) */
    if (!DB_OLDSTEP) {
        float h = zf * 0.01f, Qh[3] = {P0[0] + t1[0] * h, P0[1] + t1[1] * h, P0[2] + t1[2] * h};
        if (Qh[2] > 0.05f) {
            float m0 = (fabsf((C3W / 2 + C3f * Qh[0] / Qh[2]) * DB_SX - lx) +
                        fabsf((C3H / 2 - C3f * Qh[1] / Qh[2]) * DB_SX - ly)) /
                       h;
            if (m0 > 1e-6f) ds = fminf(fmaxf(2.0f / m0, zf * 1e-4f), zf * 2);
        }
    }
    /* (최적화) 왼쪽 화소가 닿은 거리의 85 % 부터 — 그 사이 두 곳 (1/3 · 2/3) 이 장면 앞이면 건너뜀 (얇은 물체를
     * 놓치지 않게 확인) */
    if (od && !DB_NOHINT && DBHINT > 0) {
        float s0 = DBHINT * 0.85f;
        int okh = 1;
        for (int k = 1; k <= 3 && okh; k++) {
            float tt = s0 * k / 3, Qk[3] = {P0[0] + t1[0] * tt, P0[1] + t1[1] * tt, P0[2] + t1[2] * tt};
            if (Qk[2] < 0.05f) {
                okh = 0;
                break;
            }
            int px = (int)lrintf((C3W / 2 + C3f * Qk[0] / Qk[2]) * DB_SX),
                py = (int)lrintf((C3H / 2 - C3f * Qk[1] / Qk[2]) * DB_SX);
            if (px < 0 || py < 0 || px >= DBW || py >= DBH) {
                okh = 0;
                break;
            }
            float zz = DBZ2[(size_t)py * DBW + px];
            if (zz > 0 && Qk[2] >= 1 / zz) okh = 0;
            if (k == 3 && okh) {
                st = sA = s0;
                lx = (C3W / 2 + C3f * Qk[0] / Qk[2]) * DB_SX;
                ly = (C3H / 2 - C3f * Qk[1] / Qk[2]) * DB_SX;
            }
        }
    }
    for (int it = 0; it < 400; it++) {
        float tn = st + ds, Qk[3] = {P0[0] + t1[0] * tn, P0[1] + t1[1] * tn, P0[2] + t1[2] * tn};
        if (Qk[2] < 0.05f) break;
        float fx = (C3W / 2 + C3f * Qk[0] / Qk[2]) * DB_SX, fy = (C3H / 2 - C3f * Qk[1] / Qk[2]) * DB_SX,
              mv = fabsf(fx - lx) + fabsf(fy - ly);
        if (mv > 3.0f && ds > zf * 1e-4f) {
            ds *= 0.5f;
            continue;
        }
        int px = (int)lrintf(fx), py = (int)lrintf(fy);
        if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
        st = tn;
        lx = fx;
        ly = fy;
        *ofx = fx - 0.5f;
        *ofy = fy - 0.5f;
        /* 물체 뒤로 지나간 빛은 닿은 게 아님 (깊이 판에 두께가 없어 물체가 꺾인 빛 방향으로 늘어나 보였음) */
        float zz = DBZ2[(size_t)py * DBW + px];
        if (zz > 0 && Qk[2] >= 1 / zz) {
            if (DB_NOTHICK || Qk[2] - 1 / zz <= fmaxf(fabsf(t1[2]) * ds * 2 + zf * 0.002f, 0.06f / zz)) {
                sB = st;
                break;
            }
            beh = 1;
        }
        /* 걸음 ≈ 2 화소로 맞춤 */
        sA = st;
        if (DB_OLDSTEP) {
            if (mv < 1.0f) ds *= 2;
        } else if (mv < 1.5f) ds *= fminf(2.0f, 2.2f / fmaxf(mv, 0.05f));
        if (st > zf * 200) break;
    }
    if (sB > 0)
        for (int k = 0; k < 6; k++) {
            float sm = (sA + sB) * 0.5f, Qm[3] = {P0[0] + t1[0] * sm, P0[1] + t1[1] * sm, P0[2] + t1[2] * sm};
            if (Qm[2] < 0.05f) break;
            float fx = (C3W / 2 + C3f * Qm[0] / Qm[2]) * DB_SX, fy = (C3H / 2 - C3f * Qm[1] / Qm[2]) * DB_SX;
            int px = (int)lrintf(fx), py = (int)lrintf(fy);
            if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
            float zz = DBZ2[(size_t)py * DBW + px];
            if (zz > 0 && Qm[2] >= 1 / zz) {
                sB = sm;
                *ofx = fx - 0.5f;
                *ofy = fy - 0.5f;
            } else sA = sm;
        }
    if (od) DBHINT = sB > 0 ? sB : 0;
    /* 물체 뒤로만 지나가고 못 닿음 = 그 뒤는 화면에 없음 → 꺾이지 않은 자리 색 (물체가 늘어나 보이거나 어두운 테가
     * 생기지 않게) */
    if (sB <= 0 && beh && !DB_NOTHICK && Pf[2] > 0.05f) {
        *ofx = (C3W / 2 + C3f * Pf[0] / Pf[2]) * DB_SX - 0.5f;
        *ofy = (C3H / 2 - C3f * Pf[1] / Pf[2]) * DB_SX - 0.5f;
        return 1;
    }
    return sB > 0;
}

/* 유리 너머 색 한 자리: 둘레 4 화소 (금속이면 반사까지 끝난 색) + 폭 rr 만큼 섞기 (둘레보다 훨씬 밝은 반짝임은 그대로) */
static void dbSampleBG(float fx, float fy, float wf, float rr, float *o) {
    int sx = (int)lrintf(fx + 0.5f), sy = (int)lrintf(fy + 0.5f);
    if (sx < 0) sx = 0;
    if (sy < 0) sy = 0;
    if (sx >= DBW) sx = DBW - 1;
    if (sy >= DBH) sy = DBH - 1;
    {
        const unsigned char *c8 = (const unsigned char *)&DBC2[(size_t)sy * DBW + sx];
        for (int c = 0; c < 3; c++) o[c] = c8[c] / 255.0f;
    }
    if (fx < 0 || fy < 0 || fx >= DBW - 1 || fy >= DBH - 1) return;
    int ix = (int)fx, iy = (int)fy;
    float ax = fx - ix, ay = fy - iy, acc[3] = {0, 0, 0}, wsum = 0;
    for (int j = 0; j < 4; j++) {
        size_t t = (size_t)(iy + (j >> 1)) * DBW + ix + (j & 1);
        if (!(DBZ2[t] < wf)) continue;
        float w_ = ((j & 1) ? ax : 1 - ax) * ((j >> 1) ? ay : 1 - ay);
        if (w_ <= 0) continue;
        const unsigned char *c8 = (const unsigned char *)&DBC2[t];
        if (RMw[t] > 0 && RMw[t] < wf && (DBZ2[t] <= 0 || 1 / RMw[t] < 1 / DBZ2[t] + 0.02f / RMw[t]))
            c8 = (const unsigned char *)&MCB[t];
        for (int c = 0; c < 3; c++) acc[c] += c8[c] / 255.0f * w_;
        wsum += w_;
    }
    if (wsum > 1e-4f)
        for (int c = 0; c < 3; c++) o[c] = acc[c] / wsum;
    if (!SAT || rr <= 0.6f) return;
    int x0 = (int)floorf(fx + 0.5f - rr), x1 = (int)floorf(fx + 0.5f + rr), y0 = (int)floorf(fy + 0.5f - rr),
        y1 = (int)floorf(fy + 0.5f + rr);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > DBW - 1) x1 = DBW - 1;
    if (y1 > DBH - 1) y1 = DBH - 1;
    if (x1 < x0 || y1 < y0) return;
    float cnt = (float)((x1 - x0 + 1) * (y1 - y0 + 1)), m = fminf(1, rr - 0.6f), bl[3];
    for (int c = 0; c < 3; c++) {
        const uint32_t *A = SAT + (size_t)c * SATW * (DBH + 1);
        double sm = (double)A[(size_t)(y1 + 1) * SATW + x1 + 1] - A[(size_t)y0 * SATW + x1 + 1] -
                    A[(size_t)(y1 + 1) * SATW + x0] + A[(size_t)y0 * SATW + x0];
        bl[c] = (float)(sm / cnt) / 255.0f;
    }
    float dl = (0.3f * (o[0] - bl[0]) + 0.59f * (o[1] - bl[1]) + 0.11f * (o[2] - bl[2]) - 0.15f) / 0.2f;
    dl = fmaxf(0, fminf(1, dl));
    {
        float lo_ = (0.3f * o[0] + 0.59f * o[1] + 0.11f * o[2] - 0.75f) / 0.2f;
        lo_ = fmaxf(0, fminf(1, lo_));
        dl *= lo_ * lo_ * (3 - 2 * lo_);
    } /* 반짝임 = 아주 밝은 점만 (밝은 면 가장자리를 반짝임으로 보지 않음 · 톱니) */
    m *= 1 - dl * dl * (3 - 2 * dl);
    for (int c = 0; c < 3; c++) o[c] += (bl[c] - o[c]) * m;
}
