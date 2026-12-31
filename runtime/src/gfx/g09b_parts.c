/* g09b_parts.c — 높이 물: 떨어지는 물 · 거품 · 메쉬
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 1 = 아직 물속을 지나는 중 (물이 되지 않음) */
static int flhPlunge(Flu *F, int i, double *x, double *v, double S, double h) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOPLUNGE") != NULL;
    if (off) return 0;
    if (F->nn[i] != 7) {
        flhImpact(F, x, v, F->nn[i] == 5);
        F->nn[i] = 7;
        F->slp[i] = 0;
    }
    double k = 1 - exp(-h / (0.07 / (1 + 4 * F->visc))), dvy = -v[1] * k;
    unsigned hs = (unsigned)i * 2654435761u ^ (unsigned)(F->tv * 613.0) * 40503u;
    double an = (hs & 0xffff) / 65535.0 * 6.2832;
    for (int a = 0; a < 3; a++) v[a] -= v[a] * k;
    v[0] += cos(an) * dvy * 0.35;
    v[2] += sin(an) * dvy * 0.35;
    double sp2 = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    if (sp2 < 0.09 || x[1] < F->y0 + 1.2 * F->sp || ++F->slp[i] > 240) return 0;
    if (v[1] > -0.05) v[1] = -0.05; /* 바깥 if (v[1] ≤ 0) 를 지나게 */
    return 1;
}

/* 높이장 위의 물줄기 · 물방울: 떨어지다 몸에 막히고, 바닥 넓이 안에서 수면에 닿으면 물이 됨 (밖에서 오래 멈춰 있으면
 * 사라짐) */
static void flhParts(Flu *F, int nb, double h) {
    double g = BOX_G * boxGrav, q = F->sp * F->sp * F->sp, ca = F->cx * F->cz, pr = 0.5 * F->sp, ev = 0,
           mp = F->dens * q;
    int w = 0;
    for (int i = 0; i < F->n; i++) {
        double *x = &F->x[i * 3], *v = &F->v[i * 3];
        v[1] -= g * h;
        for (int a = 0; a < 3; a++) x[a] += v[a] * h;
        int land = 0;
        for (int j = 0; j < nb; j++) {
            BCache *k = &BCC[j];
            if (k->skip) continue;
            double nr[3], dep;
            if (!pbHitC(k, x, pr, nr, &dep)) { /* 모서리를 막 넘음 (면에서 반 칸 안): 면 쪽으로 당겨 옆면을 따라 흐름 */
                if (pbHitC(k, x, pr + F->sp * 0.5, nr, &dep) && nr[1] < 0.3 && nr[1] > -0.3)
                    for (int a = 0; a < 3; a += 2) v[a] -= nr[a] * g * h * 0.6;
                continue;
            }
            double *bv = k->o->m3->bvel, vn = 0;
            for (int a = 0; a < 3; a++) {
                x[a] += nr[a] * dep;
                vn += (v[a] - bv[a]) * nr[a];
            }
            if (vn < 0) {
                for (int a = 0; a < 3; a++) v[a] -= nr[a] * vn * 1.2;
                /* 물줄기 · 물방울이 몸을 때림 → 몸도 그만큼 밀림 (운동량: 방울 질량 = 액체 밀도 × 간격³ · 되튐 0.2 ·
                 * 한 방울에 0.5 m/s 까지) */
                if (k->im > 0 && !ARCADE) {
                    double dvb = fmin(0.5, mp * -vn * 1.2 * k->im);
                    for (int a = 0; a < 3; a++) bv[a] -= nr[a] * dvb;
                }
            }
            for (int a = 0; a < 3; a++) v[a] *= 0.97;
            if (nr[1] > 0.3) land = 1;
            /* 몸 위에 내려앉음 → 몸 가운데에서 바깥쪽으로 천천히 미끄러짐 (예전: 몸 위에 쌓여 탑처럼 솟음 · 수은
             * 물줄기) · 빠르기 0.6 까지 (빠르면 모서리에서 옆으로 날아감) */
            if (nr[1] > 0.3) {
                double dx = x[0] - k->o->pos[0], dz = x[2] - k->o->m3->z, L = hypot(dx, dz);
                if (L < 1e-6) {
                    dx = cos(i * 2.39996);
                    dz = sin(i * 2.39996);
                    L = 1;
                }
                for (int a = 0; a < 3; a += 2) v[a] += (a ? dz : dx) / L * g * h * 0.8;
                double hs = hypot(v[0] - bv[0], v[2] - bv[2]);
                if (hs > 0.6) {
                    double r = 0.6 / hs;
                    v[0] = bv[0] + (v[0] - bv[0]) * r;
                    v[2] = bv[2] + (v[2] - bv[2]) * r;
                }
            } else if (nr[1] >
                       -0.3) { /* 옆면: 면을 타고 흘러내림 (옆으로 가는 빠르기는 크게 줄이고 면 쪽으로 살짝 당김) */
                for (int a = 0; a < 3; a += 2) v[a] = bv[a] + (v[a] - bv[a]) * 0.8 - nr[a] * g * h * 0.3;
            }
        }
        /* 바닥 넓이 둘레 2 칸 (≥ 0.1) 도 안으로 (액체와 벽 사이 틈에 물방울이 고여 남던 것 → 가장자리 칸의 물이 됨)
         * */
        int gone = x[1] < -60;
        double mg = fmax(0.1, 2 * fmax(F->cx, F->cz));
        if (!gone && F->nn[i] != 3 && x[0] >= F->fx0 - mg && x[0] <= F->fx0 + F->fw + mg && x[2] >= F->fz0 - mg &&
            x[2] <= F->fz0 + F->fd + mg && v[1] <= 0) {
            /* 그려진 수면 (매끈하게 한 것) 아래로 들어간 뒤에 합침 — 물줄기 끝이 수면 위에서 끊겨 보이던 것 */
            double S = F->emode == FM_HEIGHT
                           ? F->y0 +
                                 (ENVON("JDH_OLDMERGE")
                                      ? flhS(F, x[0], x[2])
                                      : fmin(flhS(F, x[0], x[2]),
                                             flhSmooth(F, F->hh, x[0], x[2]) + flhSmooth(F, F->hp, x[0], x[2]))) +
                                 F->hg
                           : flhLevel(F);
            double vs = -v[1];
            unsigned hs = (unsigned)i * 2654435761u ^ (unsigned)(F->tv * 977.0) * 40503u ^ (unsigned)F->n * 2246822519u;
            double u1 = (hs & 0xffff) / 65535.0, u2 = ((hs >> 16) & 0xffff) / 65535.0;
            /* 물줄기가 수면을 세게 때림 → 일부는 물방울로 튀어 오름 (왕관처럼 바깥 · 위로 · 빠를수록 많이 · 끈적이면
             * 적게) · 다시 떨어지면 물이 됨 (양 그대로) */
            if (x[1] <= S && F->emode == FM_HEIGHT && F->nn[i] != 1 && vs > 1.2 &&
                u1 < fmin(0.55, (vs - 1.2) * 0.3) * (1 - 0.85 * fmin(1, F->visc)) *
                         (F->nn[i] == 5 && !ENVON("JDH_OLDSTREAM") ? fluDropK() : fmin(1, F->sp / 0.07))) {
                /* 이어진 물줄기도 튐 — 방울은 실제 크기 (mm) 로 따로 그림 (fluDrops) */ /* 튀는 몫은 입자 크기에 비례 (작은 세면대에서 2 cm 입자가 왕관처럼 튀면 물줄기 끝에 혹이 생겼음 · 실제 물방울은 mm) */
                double an = u2 * 6.2832, out = vs * (0.18 + 0.22 * u1 / 0.55), up = vs * (0.22 + 0.28 * u2);
                v[0] = v[0] * 0.3 + cos(an) * out;
                v[2] = v[2] * 0.3 + sin(an) * out;
                v[1] = up;
                x[1] = S + 0.3 * F->sp;
                F->nn[i] = 1;
                F->slp[i] = 0;
                /* 때린 자리는 살짝 꺼지고 이웃은 그만큼 오름 (합 0 · 부피 그대로) */
                int c = flhCol(F, x[0], x[2]), ix = c % F->gx, jz = c / F->gx, nn = 0, nb4[4];
                double dv = fmin(3, vs) * 0.02;
                if (ix > 0) nb4[nn++] = c - 1;
                if (ix < F->gx - 1) nb4[nn++] = c + 1;
                if (jz > 0) nb4[nn++] = c - F->gx;
                if (jz < F->gz - 1) nb4[nn++] = c + F->gx;
                if (nn) {
                    F->hv[c] -= dv;
                    for (int u = 0; u < nn; u++) F->hv[nb4[u]] += dv / nn;
                }
            } else
                /* 수면 아래 한 칸까지는 그대로 (빠르기 그대로 · 느리게 하면 수면 위에 혹처럼 쌓였음) → 그림에서 수면으로
             * 스며들어 녹아듦 (닿는 순간 사라지던 것) */
                if (x[1] <= S && F->emode == FM_HEIGHT && !ENVON("JDH_OLDMERGE") &&
                    (ENVON("JDH_NOPLUNGE") ? x[1] > S - 5.0 * F->sp : flhPlunge(F, i, x, v, S, h))) {
                } else if (x[1] <= S) { /* 물이 됨 */
                    F->vol += q;
                    gone = 1;
                    if (F->emode == FM_HEIGHT) { /* 그 칸 둘레 3 × 3 에 부피 (한 칸에 몰면 칸마다 뾰족하게 솟음) */
                        int c = flhCol(F, x[0], x[2]), ix = c % F->gx, jz = c / F->gx;
                        int nearB = 0;
                        for (int b = -1; b <= 1 && !nearB; b++)
                            for (int a = -1; a <= 1; a++) {
                                int i2 = ix + a, j2 = jz + b;
                                if (i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz && F->hd[i2 + j2 * F->gx] > 0) {
                                    nearB = 1;
                                    break;
                                }
                            }
                        /* 몸 밑 · 바로 옆 칸 (몸을 타고 흘러내린 물): 물 전체에 고루 — 그 칸에 쌓이면 수면이 몸 둘레에만
                     * 솟아 무거운 액체 (수은) 에서 몸이 튀어 오름 */
                        if (nearB) {
                            ev += q;
                            goto merged;
                        }
                        static int oldPile = -1;
                        if (oldPile < 0) oldPile = getenv("JDH_OLDPILE") != NULL;
                        if (oldPile) { /* 떨어진 물은 먼저 그 자리에 쌓임 (hp · 둥근 둔덕 · 반지름 ≈ 0.12) → flhPile 이 천천히 물결 장으로 풂: 물줄기가 떨어지는 곳이 가장 높음
                           가운데는 떨어진 빠르기만큼 덜 쌓임 (물줄기 힘이 누름 · 4 m/s 에서 가운데 몫 절반) */
                            int R = (int)ceil(fmax(0.06, 1.7 * F->sp) / fmin(F->cx, F->cz));
                            if (R < 2) R = 2;
                            if (R > 6) R = 6;
                            double Rr = R + 0.5, pc = fmin(0.95, -v[1] / 3), W[13][13], sw = 0;
                            for (int b = -R; b <= R; b++)
                                for (int a = -R; a <= R; a++) {
                                    double r2 = (a * a + b * b) / (Rr * Rr),
                                           w = r2 < 1 ? (1 - r2) * (1 - r2) * (1 - pc * exp(-r2 * 8)) : 0;
                                    int i2 = ix + a, j2 = jz + b;
                                    if (i2 < 0 || j2 < 0 || i2 >= F->gx || j2 >= F->gz) w = 0;
                                    W[b + R][a + R] = w;
                                    sw += w;
                                }
                            if (sw <= 0) F->hp[c] += q / ca;
                            else
                                for (int b = -R; b <= R; b++)
                                    for (int a = -R; a <= R; a++)
                                        if (W[b + R][a + R] > 0)
                                            F->hp[ix + a + (jz + b) * F->gx] += W[b + R][a + R] / sw * q / ca;
                            /* 둔덕을 쌓지 않음: 부피는 물 전체 (vol) 로 · 떨어진 힘 (아래 운동량) 이 그 자리를 오목하게
                     * 누르고 둘레로 물결 — 실제 물줄기 밑은 솟지 않고 파임 */
                        }
                        /* 운동량: 방울 (부피 q · 빠르기 vs) 이 칸의 물기둥 (넓이 ca × 깊이 D) 을 누름 → 수면 빠르기 −q·vs
                     * / (ca·D) · 이웃은 그만큼 올림 (합 0 = 부피 그대로) — 예전 고정 0.03 × 빠르기 */
                        double Dp = fmax(F->hh[c], 2 * F->sp), vs2 = fmin(8.0, fmax(0, -v[1])),
                               dv = getenv("JDH_OLDWAVE") ? fmax(-3, v[1]) * 0.03 : -fmin(0.6, q * vs2 / (ca * Dp));
                        int nn = 0, nb4[4];
                        if (ix > 0) nb4[nn++] = c - 1;
                        if (ix < F->gx - 1) nb4[nn++] = c + 1;
                        if (jz > 0) nb4[nn++] = c - F->gx;
                        if (jz < F->gz - 1) nb4[nn++] = c + F->gx;
                        if (F->nn[i] == 7) {
                            dv = 0;
                            vs2 = 0;
                        } /* 잠긴 물줄기: 들어갈 때 이미 누름 */
                        if (nn) {
                            F->hv[c] += dv;
                            for (int u = 0; u < nn; u++) F->hv[nb4[u]] -= dv / nn;
                        }
                        /* 거품: 떨어진 물이 공기를 끌고 들어감 (빠를수록 · 둘레 3 × 3) */
                        if (F->hf && F->ofm > 0 && vs2 > 0.6) {
                            double fa = F->ofm * (vs2 - 0.6) * q / ca * 0.45;
                            for (int b = -1; b <= 1; b++)
                                for (int a = -1; a <= 1; a++) {
                                    int i2 = ix + a, j2 = jz + b;
                                    if (i2 >= 0 && j2 >= 0 && i2 < F->gx && j2 < F->gz)
                                        F->hf[i2 + j2 * F->gx] += fa * (a || b ? 0.5 : 1);
                                }
                        }
                    merged:;
                    } else if (F->rpt <= 0 && F->nrp < 16) {
                        double *r = F->rp[F->nrp++];
                        r[0] = x[0];
                        r[1] = x[2];
                        r[2] = F->tv;
                        r[3] = 0.008;
                        r[4] = 0.8;
                        F->rpt = 0.12;
                    }
                } else { /* 수면 위 (몸 위 등) 에서 0.5 초 넘게 멈춤 → 그 칸의 물이 됨 (쌓여 남지 않게 · 양 그대로) */
                    double s2 = dot3g(v, v);
                    if (s2 < 0.04) {
                        if (++F->slp[i] > 30) {
                            gone = 1;
                            F->vol += q;
                            ev += q;
                        }
                    } else F->slp[i] = 0;
                }
        } else if (!gone && F->nn[i] == 3) { /* 넘친 물: 바닥 (몸 윗면) 에 닿은 지 0.4 초 → 사라짐 (양은 이미 뺐음) */
            /* 바닥에서는 멀리 미끄러지지 않음 */
            if (land) {
                F->slp[i]++;
                v[0] *= 0.85;
                v[2] *= 0.85;
            }
            if (F->slp[i] > 24) gone = 1;
            /* 밖에서 멈춤 1.5 초: 물줄기는 쏟아진 것 (사라짐) · 튄 물방울은 가장 가까운 칸으로 돌아옴 (양이 줄지 않게) */
        } else if (!gone) {
            double s2 = dot3g(v, v);
            if (s2 < 0.09) {
                if (++F->slp[i] > 90) {
                    gone = 1;
                    if (F->nn[i] == 1) {
                        F->vol += q;
                        ev += q;
                    }
                }
            } else F->slp[i] = 0;
        }
        if (!gone && seaSwallow(x, v)) gone = 1; /* 바다 · 호수에 떨어짐 → 큰 물에 섞임 */
        if (gone) continue;
        if (w != i) {
            memcpy(&F->x[w * 3], x, sizeof(double) * 3);
            memcpy(&F->v[w * 3], v, sizeof(double) * 3);
            F->slp[w] = F->slp[i];
            F->nn[w] = F->nn[i];
        }
        w++;
    }
    F->n = w;
    /* 멈춰서 물이 된 방울은 물 전체에 고루 (한 칸에 몰면 뾰족하게 솟고, 몸 밑 칸이면 몸을 띄움) */
    if (ev > 0 && F->emode == FM_HEIGHT) {
        int G = F->gx * F->gz;
        double d = ev / (ca * G);
        for (int c = 0; c < G; c++) F->hh[c] += d;
    }
    /* 다 잦아든 둥근 물결은 뺌 */
    if (F->nrp) {
        int r = 0;
        for (int s = 0; s < F->nrp; s++)
            if (F->tv - F->rp[s][2] < 3) {
                if (r != s) memcpy(F->rp[r], F->rp[s], sizeof F->rp[0]);
                r++;
            }
        F->nrp = r;
    }
}

/* (x, z) 세로줄의 둑 높이: 수면 S 아래까지 내려오고 윗면이 액체 바닥 fl 보다 높은 몸 (바닥 몸은 둑이 아님) 가운데
 * 가장 높은 윗면 (없으면 −∞) */
static double flhRimAt(int nb, double x, double z, double S, double fl) {
    double r = -1e30, lo, hi;
    for (int j = 0; j < nb; j++) {
        BCache *k = &BCC[j];
        if (k->skip) continue;
        if (flhChord(k, x, z, &lo, &hi) && lo < S && hi > fl && hi > r) r = hi;
    }
    return r;
}

static void flhSpill(
    Flu *F, int nb,
    double
        h) { /* 흘러넘침: 가장자리 칸 수면이 바깥 둑 (그 자리의 몸 윗면) 보다 높으면 넘친 만큼 (보 공식 · 0.6 × 폭 × d × √(g d)) 덜어 둑 너머로 물방울을 냄
                                                       둑이 될 몸이 없는 가장자리는 예전처럼 보이지 않는 벽 (넘치지
                                                         않음) · 넘친 물방울 (nn = 3 · 그림 상자에 들어감) 은 다시 이
                                                         물이 되지 않음 (몸 윗면 (바닥) 에 닿고 0.4 초 뒤 사라짐) */
    int gx = F->gx, gz = F->gz, ne = 2 * (gx + gz);
    if (!F->spa || !nb) return;
    double g = BOX_G * fabs(boxGrav), q = F->sp * F->sp * F->sp, ca = F->cx * F->cz, st = 0.5 * fmin(F->cx, F->cz),
           reach = fmax(0.3, 4 * fmax(F->cx, F->cz));
    for (int e = 0; e < ne; e++) {
        int s = e < gx            ? 0
                : e < 2 * gx      ? 1
                : e < 2 * gx + gz ? 2
                                  : 3,
            t = s == 0   ? e
                : s == 1 ? e - gx
                : s == 2 ? e - 2 * gx
                         : e - 2 * gx - gz;
        int i = s < 2 ? t : (s == 2 ? 0 : gx - 1), j = s < 2 ? (s == 0 ? 0 : gz - 1) : t, c = i + j * gx;
        double ox = s == 2   ? -1
                    : s == 3 ? 1
                             : 0,
               oz = s == 0   ? -1
                    : s == 1 ? 1
                             : 0,
               S = F->y0 + F->hh[c] + F->hp[c] + F->hg;
        double px = s < 2 ? F->fx0 + (i + 0.5) * F->cx : (s == 2 ? F->fx0 : F->fx0 + F->fw),
               pz = s < 2 ? (s == 0 ? F->fz0 : F->fz0 + F->fd) : F->fz0 + (j + 0.5) * F->cz;
        double rim = -1e30, d0 = 0;
        /* 가장자리 바깥에서 가장 가까운 둑 */
        for (double d = st; d <= reach && rim < -1e29; d += st) {
            rim = flhRimAt(nb, px + ox * d, pz + oz * d, S, F->y0 + 0.5 * F->sp);
            d0 = d;
        }
        if (rim < -1e29 || S <= rim) continue;
        double dh = S - rim, Lw = s < 2 ? F->cx : F->cz, dv = fmin(0.6 * Lw * dh * sqrt(g * dh) * h, 0.5 * dh * ca);
        if (dv > F->hh[c] * ca) dv = fmax(0, F->hh[c] * ca);
        F->hh[c] -= dv / ca;
        F->vol -= dv;
        F->spa[e] += dv;
        if (F->spa[e] < q) continue;
        /* 둑 바깥 끝 */
        double d1 = d0;
        while (d1 < d0 + 2 &&
               flhRimAt(nb, px + ox * d1, pz + oz * d1, rim + 1e-6 + F->sp, F->y0 + 0.5 * F->sp) >= rim - F->sp)
            d1 += st;
        double vo = 0.15 + 0.6 * sqrt(g * dh); /* 둑을 넘는 빠르기 (얕게 넘치면 벽을 타고 흐르듯) */
        while (F->spa[e] >= q) {
            F->spa[e] -= q;
            if (F->n >= FLU_MAX) continue; /* 입자 한도: 넘친 물은 그냥 사라짐 */
            fluGrow(F, F->n + 1);
            int n = F->n++;
            F->spn++;
            double u = ((F->spn * 2654435761u) >> 8 & 1023) / 1023.0 - 0.5;
            double *x = &F->x[n * 3], *v = &F->v[n * 3];
            x[0] = px + ox * (d1 + 0.5 * F->sp) + (s < 2 ? u * F->cx : 0);
            x[1] = rim + 0.5 * F->sp;
            x[2] = pz + oz * (d1 + 0.5 * F->sp) + (s < 2 ? 0 : u * F->cz);
            v[0] = ox * vo;
            v[1] = 0;
            v[2] = oz * vo;
            F->slp[n] = 0;
            F->nn[n] = 3;
        }
    }
}

/* 쌓인 물 hp → 물결 장 hh (0.35 초에 1/e · 끈적일수록 느림 · 한 칸 높이 0.12 를 넘는 몫은 바로) */
static void flhPile(Flu *F, double h) {
    double k = 1 - exp(-h / (0.35 * (1 + 3 * F->visc))), cap = 0.12;
    int G = F->gx * F->gz;
    for (int c = 0; c < G; c++) {
        double p = F->hp[c];
        if (p == 0) continue;
        double t = p * k;
        if (p - t > cap) t = p - cap;
        F->hp[c] -= t;
        F->hh[c] += t;
    }
}

/* 거품: 떨어진 물 · 튄 곳 · 빠르게 오르내리는 수면 (부서지는 물결) 에서 생겨, 물 흐름 (SWE 빠르기) 을 따라 떠가며
   터져 사라짐 (물 ≈ 2 초에 1/e · 머티리얼마다 다름) — 그림은 수면 꼭짓점을 희게 (JDH_NOFOAM=1 끔) */
static void flhFoam(Flu *F, double h) {
    /* 물줄기가 멈추면 고리도 0.1 초 남짓에 잦아듦 */
    if (F->ja > 0) {
        F->ja *= exp(-h / 0.12);
        if (F->ja < 1e-4) F->ja = 0;
    }
    if (!F->hf || F->ofm <= 0) return;
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOFOAM") != NULL;
    if (off) {
        memset(F->hf, 0, sizeof(double) * F->gx * F->gz);
        return;
    }
    /* hn 은 걸음 사이에 비어 있음 (그림 때만 씀) */
    int gx = F->gx, gz = F->gz, n = gx * gz;
    double cx = F->cx, cz = F->cz, *Q = F->hn;
    /* 빠르게 솟는 수면 = 부서짐 */
    for (int c = 0; c < n; c++) {
        double vz = fabs(F->hv[c]);
        if (vz > 0.25) F->hf[c] += F->ofm * (vz - 0.25) * h * 1.6;
    }
    /* 떠감: 칸 가운데 빠르기로 거꾸로 따라가 읽음 (반 라그랑주) */
    for (int j = 0; j < gz; j++)
        for (int i = 0; i < gx; i++) {
            double u = F->su ? 0.5 * (F->su[i + j * (gx + 1)] + F->su[i + 1 + j * (gx + 1)]) : 0,
                   w = F->sw ? 0.5 * (F->sw[i + j * gx] + F->sw[i + (j + 1) * gx]) : 0;
            double px = i - u * h / cx, pz = j - w * h / cz;
            if (px < 0) px = 0;
            if (pz < 0) pz = 0;
            if (px > gx - 1) px = gx - 1;
            if (pz > gz - 1) pz = gz - 1;
            int i0 = (int)px, j0 = (int)pz, i1 = i0 + 1 < gx ? i0 + 1 : i0, j1 = j0 + 1 < gz ? j0 + 1 : j0;
            double tx = px - i0, tz = pz - j0;
            Q[i + j * gx] = (F->hf[i0 + j0 * gx] * (1 - tx) + F->hf[i1 + j0 * gx] * tx) * (1 - tz) +
                            (F->hf[i0 + j1 * gx] * (1 - tx) + F->hf[i1 + j1 * gx] * tx) * tz;
        }
    double dk = exp(-h / (2.0 * F->ofm + 0.2)), df = 0.06; /* 터짐 · 조금 퍼짐 */
    for (int j = 0; j < gz; j++)
        for (int i = 0; i < gx; i++) {
            int c = i + j * gx;
            double s = 0;
            int k = 0;
            if (i > 0) {
                s += Q[c - 1];
                k++;
            }
            if (i < gx - 1) {
                s += Q[c + 1];
                k++;
            }
            if (j > 0) {
                s += Q[c - gx];
                k++;
            }
            if (j < gz - 1) {
                s += Q[c + gx];
                k++;
            }
            double v = Q[c] + (k ? df * (s / k - Q[c]) : 0);
            v *= dk;
            F->hf[c] = v > 1.5 ? 1.5 : v < 0 ? 0 : v;
        }
}

static void flhSub(Flu *F, Obj **B, int nb, double h) { /* height · visual 의 한 걸음 (1/60 초) */
    F->tv += h;
    fluPourSpawn(F, h);
    if (F->emode == FM_HEIGHT) {
        flhDisplace(F, B, nb, h);
        if (!ARCADE) flhForces(F, B, nb, h);
        flhSpill(F, nb, h);
        flhPile(F, h); /* ARCADE: 물이 몸을 안 밂 (몸이 물결을 만드는 것은 그대로) */
        flhWave(F, h);
    } else {
        if (F->mode == FM_VIS && (TW_B > 0 || TW_R > 0) && !ARCADE) flvForces(F, nb, h);
        flvRipples(F, nb, h);
    }
    flhParts(F, nb, h);
    if (F->emode == FM_HEIGHT) flhFoam(F, h);
}

/* 삼각형 하나 (앞면이 want 쪽으로) */
static void fluTri(Flu *F, int *nt, const double *a, const double *b, const double *c, const double *want) {
    double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, n[3];
    cross3(e1, e2, n);
    if (dot3g(n, want) < 0) {
        const double *t = b;
        b = c;
        c = t;
    }
    fluCap(F, *nt + 1);
    double(*o)[3] = F->md->v + (long)*nt * 3;
    const double *p[3] = {a, b, c};
    for (int q = 0; q < 3; q++)
        for (int k = 0; k < 3; k++) o[q][k] = p[q][k] - F->P[k];
    {
        double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, m[3];
        cross3(e1, e2, m);
        double l = sqrt(dot3g(m, m));
        if (l < 1e-12) l = 1;
        float *N = F->md->p[0].nrm[*nt];
        for (int q = 0; q < 3; q++)
            for (int k = 0; k < 3; k++) N[q * 3 + k] = (float)(m[k] / l);
    }
    F->md->p[0].fm[*nt][0] = F->md->p[0].fm[*nt][1] = F->md->p[0].fm[*nt][2] = 0;
    (*nt)++;
}

/* 수면 삼각형: 꼭짓점마다 법선 (물결 기울기 · 반사가 물결을 따라 흐름) + 거품 */
static void fluTriS(Flu *F, int *nt, const double *a, const double *b, const double *c, const double *na,
                    const double *nb_, const double *nc, double fa, double fb, double fc) {
    double e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, n[3];
    cross3(e1, e2, n);
    /* 앞면 = 꼭짓점 법선 쪽 */
    if (n[0] * (na[0] + nb_[0] + nc[0]) + n[1] * (na[1] + nb_[1] + nc[1]) + n[2] * (na[2] + nb_[2] + nc[2]) < 0) {
        const double *t = b;
        b = c;
        c = t;
        t = nb_;
        nb_ = nc;
        nc = t;
        double f = fb;
        fb = fc;
        fc = f;
    }
    fluCap(F, *nt + 1);
    double(*o)[3] = F->md->v + (long)*nt * 3;
    const double *p[3] = {a, b, c}, *nn[3] = {na, nb_, nc};
    double ff[3] = {fa, fb, fc};
    float *N = F->md->p[0].nrm[*nt], *Fm = F->md->p[0].fm[*nt];
    for (int q = 0; q < 3; q++) {
        for (int k = 0; k < 3; k++) {
            o[q][k] = p[q][k] - F->P[k];
            N[q * 3 + k] = (float)nn[q][k];
        }
        Fm[q] = (float)(ff[q] > 1 ? 1 : ff[q]);
    }
    (*nt)++;
}

/* height · visual 그림: 날고 있는 물방울 (등치면) + 수면 (곱게 나눈 격자) + 옆 네 면 + 바닥 */
static void flhMesh(Flu *F) {
    fluMesh(F);
    Model3 *md = F->md;
    int nt = md->p[0].ntri;
    fluStream(F, &nt);
    fluDrops(F, &nt);
    md->p[0].ntri = nt;
    if (F->vol <= 0 || F->fw <= 0 || F->fd <= 0) {
        md->nv = nt * 3;
        md->bbV = NULL;
        return;
    }
    int sx, sz;
    if (F->emode == FM_VIS) {
        double r = F->fw / F->fd;
        sx = r >= 1 ? 48 : (int)fmax(2, lround(48 * r));
        sz = r >= 1 ? (int)fmax(2, lround(48 / r)) : 48;
    } else {
        int sub = (int)ceil(64.0 / (F->gx > F->gz ? F->gx : F->gz));
        if (sub < 1) sub = 1;
        if (sub > 4) sub = 4;
        sx = F->gx * sub;
        sz = F->gz * sub;
    }
    static double *Y;
    static int cy;
    int nvx = (sx + 1) * (sz + 1);
    if (nvx > cy) {
        cy = nvx;
        Y = jb_realloc(Y, sizeof(double) * cy);
    }
    double y0 = F->y0, mn = y0 + 0.002;
    if (F->emode == FM_VIS) flvSurf(F, sx, sz, Y);
    /* hn = 그림용 수면 (물결 + 쌓인 몫 · 걸음 사이에는 안 씀) */
    else {
        for (int c = 0; c < F->gx * F->gz; c++) F->hn[c] = F->hh[c] + F->hp[c];
    }
    if (F->emode != FM_VIS)
        for (int j = 0; j <= sz; j++)
            for (int i = 0; i <= sx; i++)
                Y[i + j * (sx + 1)] =
                    y0 + flhSmooth(F, F->hn, F->fx0 + F->fw * i / sx, F->fz0 + F->fd * j / sz) + F->hg;
    { /* 물줄기가 때리는 자리의 잔물결 고리 — 모세관-중력파 (ω² = g·k + (σ/ρ)·k³ · 물 λ ≈ 4 cm → 약 7 Hz · 속도 0.27 m/s)
           높이 ∝ 세기 / √거리 · 점성으로 바깥에서 사라짐 · 가운데 (물줄기 굵기 안) 는 없음 — 거친 계산 격자 (≈ 1.4
             cm) 로는 고리가 안 보여 그림에서 더함 (JDH_NORINGS=1 끔) */
        static int nor = -1;
        if (nor < 0) nor = getenv("JDH_NORINGS") != NULL;
        if (!nor && F->emode == FM_HEIGHT && F->ja > 1e-4) {
            double lam = 0.04, k = 6.283185307 / lam, g = 9.8, sg = 7.3e-5 * (F->ten > 0 ? F->ten / 0.45 : 1),
                   om = sqrt(g * k + sg * k * k * k);
            double A = 0.0010 * F->ja * (1 - 0.8 * fmin(1, F->visc)), r0 = 0.6 * lam,
                   rd = 0.22 * (1 - 0.7 * fmin(1, F->visc));
            for (int j = 0; j <= sz; j++)
                for (int i = 0; i <= sx; i++) {
                    double x = F->fx0 + F->fw * i / sx - F->jx, z = F->fz0 + F->fd * j / sz - F->jz,
                           r = sqrt(x * x + z * z);
                    if (r < 0.25 * r0 || r > 4 * rd) continue;
                    double w = (r < r0 ? (r - 0.25 * r0) / (0.75 * r0) : 1) * sqrt(r0 / fmax(r, r0)) * exp(-r / rd);
                    Y[i + j * (sx + 1)] += A * w * sin(k * r - om * F->tv);
                }
        }
    }
    for (int c = 0; c < nvx; c++)
        if (Y[c] < mn) Y[c] = mn;
    /* 물줄기 · 물방울 겉면 중 수면 아래 (물속) 삼각형은 버림 — 깊이 버퍼 없는 기본 그리기에서 물속 끝 (둥근 머리) 이
     * 수면 위에 덧그려져 혹처럼 보였음 */
    if (F->emode == FM_HEIGHT && F->clar <= 0 && !ENVON("JDH_NOSTREAMCLIP")) {
        /* 사실적 투명에서도 물속 물줄기를 남김 (잘라 낸 판 991dd6f 되돌림) */ /* 비치는 물 (setClarity) 이면 물속 물줄기도 보임 */
        int w = 0;
        Part3 *pt = &md->p[0];
        for (int k = 0; k < nt; k++) {
            double(*v)[3] = md->v + (long)k * 3;
            int below = 1;
            for (int q = 0; q < 3 && below; q++) {
                double x = v[q][0] + F->P[0], y = v[q][1] + F->P[1], z = v[q][2] + F->P[2];
                if (!flhIn(F, x, z) || y > y0 + flhSmooth(F, F->hn, x, z) + F->hg - 0.25 * F->sp) below = 0;
            }
            if (below) continue;
            if (w != k) {
                memcpy(md->v + (long)w * 3, v, sizeof(double) * 9);
                memcpy(pt->nrm[w], pt->nrm[k], sizeof(float) * 9);
                memcpy(pt->fm[w], pt->fm[k], sizeof(float) * 3);
            }
            w++;
        }
        nt = w;
        pt->ntri = nt;
    }
    double dn[3] = {0, -1, 0};
#define FV(i, j, o) double o[3] = {F->fx0 + F->fw * (i) / sx, Y[(i) + (j) * (sx + 1)], F->fz0 + F->fd * (j) / sz}
    static int flatS = -1;
    if (flatS < 0) flatS = getenv("JDH_FLATWAVE") != NULL;
    double dx = F->fw / sx, dz = F->fd / sz;
#define VN(i, j, o) \
    double o[3]; \
    { \
        int i0_ = (i) > 0 ? (i) - 1 : (i), i1_ = (i) < sx ? (i) + 1 : (i), j0_ = (j) > 0 ? (j) - 1 : (j), \
            j1_ = (j) < sz ? (j) + 1 : (j); \
        o[0] = flatS ? 0 : -(Y[i1_ + (j) * (sx + 1)] - Y[i0_ + (j) * (sx + 1)]) / ((i1_ - i0_) * dx); \
        o[1] = 1; \
        o[2] = flatS ? 0 : -(Y[(i) + j1_ * (sx + 1)] - Y[(i) + j0_ * (sx + 1)]) / ((j1_ - j0_) * dz); \
        double l_ = sqrt(o[0] * o[0] + 1 + o[2] * o[2]); \
        o[0] /= l_; \
        o[1] /= l_; \
        o[2] /= l_; \
    }
#define FM(i, j) \
    (F->hf && F->emode == FM_HEIGHT ? flhAt(F, F->hf, F->fx0 + F->fw * (i) / sx, F->fz0 + F->fd * (j) / sz) : 0)
    for (int j = 0; j < sz; j++)
        for (int i = 0; i < sx; i++) {
            FV(i, j, a);
            FV(i + 1, j, b);
            FV(i, j + 1, c);
            FV(i + 1, j + 1, d);
            VN(i, j, na);
            VN(i + 1, j, nb_);
            VN(i, j + 1, nc);
            VN(i + 1, j + 1, nd);
            double fa = FM(i, j), fb = FM(i + 1, j), fc = FM(i, j + 1), fd = FM(i + 1, j + 1);
            fluTriS(F, &nt, a, c, b, na, nc, nb_, fa, fc, fb);
            fluTriS(F, &nt, b, c, d, nb_, nc, nd, fb, fc, fd);
        }
#undef VN
#undef FM
    for (int s = 0; s < 4; s++) { /* 옆 네 면 (바닥 y0 에서 수면까지) */
        int alongX = s < 2, m = alongX ? sx : sz;
        double out[3] = {s == 2 ? -1 : s == 3 ? 1 : 0, 0, s == 0 ? -1 : s == 1 ? 1 : 0};
        for (int t = 0; t < m; t++) {
            int i0 = alongX ? t : (s == 2 ? 0 : sx), i1 = alongX ? t + 1 : i0, j0 = alongX ? (s == 0 ? 0 : sz) : t,
                j1 = alongX ? j0 : t + 1;
            FV(i0, j0, a);
            FV(i1, j1, b);
            double a0[3] = {a[0], y0, a[2]}, b0[3] = {b[0], y0, b[2]};
            fluTri(F, &nt, a0, a, b, out);
            fluTri(F, &nt, a0, b, b0, out);
        }
    }
    {
        double a[3] = {F->fx0, y0, F->fz0}, b[3] = {F->fx0 + F->fw, y0, F->fz0}, c[3] = {F->fx0, y0, F->fz0 + F->fd},
               d[3] = {F->fx0 + F->fw, y0, F->fz0 + F->fd};
        fluTri(F, &nt, a, b, c, dn);
        fluTri(F, &nt, b, d, c, dn);
    }
#undef FV
    md->nv = nt * 3;
    md->p[0].ntri = nt;
    md->rad = 0;
    md->bbV = NULL;
}

static void fluDraw(Flu *F) {
    if (F->emode == FM_PART) fluMesh(F);
    else flhMesh(F);
}

static void fluToHF(Flu *F) { /* 입자 → 높이장 (칸마다 입자 수 × 간격³ · 두 번 고르게 · 부피 그대로) */
    flhGrid(F);
    double q = F->sp * F->sp * F->sp, ca = F->cx * F->cz;
    int G = F->gx * F->gz;
    for (int i = 0; i < F->n; i++) F->hh[flhCol(F, F->x[i * 3], F->x[i * 3 + 2])] += q / ca;
    F->vol = F->n * q;
    F->n = 0;
    for (int it = 0; it < 2; it++) {
        memcpy(F->hn, F->hh, sizeof(double) * G);
        for (int j = 0; j < F->gz; j++)
            for (int i = 0; i < F->gx; i++) {
                int c = i + j * F->gx;
                if (i < F->gx - 1) {
                    double f = 0.125 * (F->hh[c] - F->hh[c + 1]);
                    F->hn[c] -= f;
                    F->hn[c + 1] += f;
                }
                if (j < F->gz - 1) {
                    double f = 0.125 * (F->hh[c] - F->hh[c + F->gx]);
                    F->hn[c] -= f;
                    F->hn[c + F->gx] += f;
                }
            }
        memcpy(F->hh, F->hn, sizeof(double) * G);
    }
}

/* 높이장 · visual → 입자 (setLiquid 와 같은 격자 · 칸마다 물 높이만큼 쌓음 · 모두 합해 부피 ÷ 간격³ 개) */
static void fluFromHF(Flu *F) {
    /* 쌓인 몫도 물 높이로 */
    if (F->hh && F->hp)
        for (int c = 0; c < F->gx * F->gz; c++) {
            F->hh[c] += F->hp[c];
            F->hp[c] = 0;
        }
    double q = F->sp * F->sp * F->sp;
    long N = lround(F->vol / q);
    if (N > FLU_MAX - F->n) N = FLU_MAX - F->n;
    if (N < 0) N = 0;
    int nx = F->lnx, nz = F->lnz;
    double *cnt = jb_alloc(sizeof(double) * nx * nz), sum = 0, lv = F->vol / (F->fw * F->fd);
    for (int j = 0; j < nz; j++)
        for (int i = 0; i < nx; i++) {
            double x = F->fx0 + (i + 0.5) * F->sp, z = F->fz0 + (j + 0.5) * F->sp,
                   w = F->emode == FM_HEIGHT && F->hh ? flhAt(F, F->hh, x, z) : lv;
            cnt[i + j * nx] = w > 0 ? w : 0;
            sum += cnt[i + j * nx];
        }
    double s = sum > 0 ? N / sum : 0, cum = 0;
    long placed = 0;
    fluGrow(F, (int)(F->n + N > 0 ? F->n + N : 1));
    for (int j = 0; j < nz; j++)
        for (int i = 0; i < nx; i++) {
            cum += cnt[i + j * nx] * s;
            long tgt = lround(cum);
            int k = (int)(tgt - placed);
            placed = tgt;
            for (int y = 0; y < k && F->n < FLU_MAX; y++) {
                int p = F->n++;
                double *x = &F->x[p * 3];
                x[0] = F->fx0 + (i + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp;
                x[1] = F->y0 + (y + 0.5) * F->sp;
                x[2] = F->fz0 + (j + 0.5) * F->sp + (rand() / (RAND_MAX + 1.0) - 0.5) * 0.01 * F->sp;
                F->v[p * 3] = F->v[p * 3 + 1] = F->v[p * 3 + 2] = 0;
                F->nn[p] = 30;
                F->slp[p] = 0;
            }
        }
    free(cnt);
    F->vol = 0;
    F->nbAll = 1;
}

static void fluSetEMode(Flu *F, int m) { /* 지금 쓰는 방식을 바꿈 (부피 · fl.count 그대로) */
    if (m != FM_PART && (F->lnx <= 0 || F->lnz <= 0)) m = FM_PART; /* 크기 0 (붓기로만 채우는 액체) = 늘 입자 */
    int o = F->emode;
    if (m == o) return;
    if (o == FM_PART) {
        if (m == FM_HEIGHT) fluToHF(F);
        else {
            F->vol = F->n * F->sp * F->sp * F->sp;
            F->n = 0;
        }
    } else if (m == FM_PART) {
        for (int i = 0; i < F->n; i++) F->nn[i] = 30;
        fluFromHF(F);
    }
    /* visual → height: 고른 수면에서 */
    else if (m == FM_HEIGHT) {
        flhGrid(F);
        double lv = F->vol / (F->fw * F->fd);
        for (int c = 0; c < F->gx * F->gz; c++) F->hh[c] = lv;
    }
    F->emode = m;
}
