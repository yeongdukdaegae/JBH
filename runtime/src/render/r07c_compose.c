/* r07c_compose.c — 기본 그리기: 겹치기 · 한 프레임 (dbDraw)
 * render.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void dbComp(void *cx, int i0, int i1) {
    (void)cx;
    /* 1 단계 = 맨 앞 금속 층으로 같은 계산 */
    const int M1 = DBPH == 1;
    const float *RFw_ = M1 ? RMw : RFw, *RFn_ = M1 ? RMn : RFn, *RFsg_ = M1 ? RMsg : RFsg, *RFa0_ = M1 ? RMa0 : RFa0;
    const uint32_t *RFb_ = M1 ? RMb : RFb, *RFc_ = M1 ? RMb : RFc;
    for (int y = i0; y < i1; y++)
        for (int x = 0; x < DBW; x++) {
            size_t q = (size_t)y * DBW + x;
            if (M1 ? !(RMw[q] > 0) : (!RNF[q] && !(RFw_[q] > 0))) continue;
            /* (최적화) 맨 앞이 금속이고 1 단계에서 이미 계산 = 그대로 씀 (두 번 계산하지 않음) */
            if (!M1 && DB_MC && !RNF[q] && RFsg[q] < 0 && RMw[q] > 0 && fabsf(RMw[q] - RFw[q]) <= RFw[q] * 1e-4f &&
                ((const unsigned char *)&MCB[q])[3] == 255) {
                DBC[q] = MCB[q];
                continue;
            }
            float wf = RFw_[q], zf = 1.0f / wf, zo = DBZ2[q] > 0 ? 1.0f / DBZ2[q] : -1;
            int hitM = 0;
            float th = RSB[q] - RSF[q];
            int open = RNF[q] - RNB[q];
            if (open > 0) th += open * (zo > 0 ? zo : zf + 3.0f / fmaxf(RFsg_[q], 1e-3f));
            if (th < 0) th = 0;
            float n[3] = {0, 0, 0};
            int nn = 0; /* 법선 = 둘레 3×3 평균 (면마다 꺾이지 않게) */
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    int xx = x + dx, yy = y + dy;
                    if (xx < 0 || yy < 0 || xx >= DBW || yy >= DBH) continue;
                    size_t r = (size_t)yy * DBW + xx;
                    if (!(RFw_[r] > 0) || fabsf(RFw_[r] - wf) > wf * 0.05f) continue;
                    n[0] += RFn_[r * 3];
                    n[1] += RFn_[r * 3 + 1];
                    n[2] += RFn_[r * 3 + 2];
                    nn++;
                }
            float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (nl > 1e-6f) {
                n[0] /= nl;
                n[1] /= nl;
                n[2] /= nl;
            } else {
                n[0] = n[1] = 0;
                n[2] = -1;
            }
            float vx = ((x + 0.5f) / DB_SX - C3W / 2) / C3f, vy = -((y + 0.5f) / DB_SX - C3H / 2) / C3f,
                  vl = sqrtf(vx * vx + vy * vy + 1);
            /* (「반사 좀 더 진하게 · 실제 물처럼」) */
            float ct = fabsf(n[0] * vx + n[1] * vy + n[2]) / vl, k = 1 - ct, sch = 0.1f + 0.9f * k * k * k * k;
            const unsigned char *S8 = (const unsigned char *)&RFc_[q];
            float S[3] = {S8[0] / 255.0f, S8[1] / 255.0f, S8[2] / 255.0f}, Av = S8[3] / 255.0f, a0 = RFa0_[q] / 255.0f;
            float Fv = a0 < 0.999f ? fmaxf(0, (Av - a0) / (1 - a0)) : 0, F = fmaxf(Fv, sch);
            if (F > 1) F = 1;
            /* 굴절: 법선의 화면 쪽 성분 × 두께 (η 1.33) — 비켜 본 곳이 투명체 앞에 있으면 제자리 */
            /* 굴절 = 앞면에서 꺾여 (η 1.4) 두께만큼 지나 뒷면 (구처럼 대칭인 현) 에서 다시 꺾여 나간 빛이 닿는 장면 —
         * 구슬은 뒤가 뒤집혀 보임 · 열린 면 (물) 은 꺾인 빛이 바로 바닥에 */
            /* fsx/fsy = 닿은 곳 (초록 · 소수) · r/b = 빨강 · 파랑 (색 갈라짐) · coc = 눈동자 크기만큼의 흐림 (화소) */
            int sx_ = x, sy_ = y;
            size_t sq = q;
            float fsx = -1, fsy = -1, fsxr = -1, fsyr = -1, fsxb = -1, fsyb = -1, coc = 0;
            int trap = 0;
            /* 실제 앞면 · 뒷면 방향으로 꺾고 (안에서 못 나가면 다시 튕김) 장면까지 따라감 — 색마다 굴절률 조금 다르게 ·
         * 눈동자 가장자리에서 본 것과의 차이 = 흐림 */
            if (DBPH == 2) {
                /* hz = 불투명도 (setObjAlpha) — 낮을수록 선명 · 높을수록 뿌옇게 */
                float d[3] = {vx / vl, vy / vl, 1 / vl}, P0[3] = {vx * zf, vy * zf, zf},
                      eta = RFior[q] > 0.5f ? RFior[q] : 1.4f, dsp = (eta - 1) * 0.03f, od[3] = {0, 0, 1},
                      hz = RFa0[q] / 255.0f;
                /* 바로 왼쪽 화소일 때만 이어 씀 */
                {
                    static JB_TLS int hx_ = -9, hy_ = -9;
                    if (x != hx_ + 1 || y != hy_) DBHINT = 0;
                    hx_ = x;
                    hy_ = y;
                }
                int rg = dbTrace(d, P0, n, eta, open > 0, th, zf, &fsx, &fsy, od);
                if (rg < 0) {
                    HX[q] = -2;
                    HY[q] = -2;
                    continue;
                }
                /* 화면 밖으로 나감 = 하늘 / 땅 (화면 가장자리 한 줄을 늘이지 않음) */
                if (rg == 0) {
                    float e3[3];
                    dbEnv(od, e3);
                    HX[q] = -3;
                    HY[q] = -3;
                    unsigned char *ec = (unsigned char *)&HEC[q];
                    for (int c = 0; c < 3; c++) ec[c] = (unsigned char)(e3[c] * 255 + 0.5f);
                    ec[3] = 255;
                    continue;
                }
                static int OPXFULL = -1;
                if (OPXFULL < 0) OPXFULL = getenv("JDH_OPXFULL") != NULL;
                if (OPXFULL) { /* 예전 방식: 색마다 따로 따라감 + 눈동자 흐림 2 번 더 */
                    if (dbTrace(d, P0, n, eta - dsp, open > 0, th, zf, &fsxr, &fsyr, NULL) <= 0) {
                        fsxr = fsx;
                        fsyr = fsy;
                    }
                    if (dbTrace(d, P0, n, eta + dsp, open > 0, th, zf, &fsxb, &fsyb, NULL) <= 0) {
                        fsxb = fsx;
                        fsyb = fsy;
                    }
                    if (hz > 0.02f)
                        for (int ax = 0; ax < 2; ax++) {
                            float A = zf * 0.0015f, e3[3] = {ax ? 0 : A, ax ? A : 0, 0},
                                  d2[3] = {P0[0] - e3[0], P0[1] - e3[1], P0[2]},
                                  l2 = sqrtf(d2[0] * d2[0] + d2[1] * d2[1] + d2[2] * d2[2]), hx, hy;
                            for (int c = 0; c < 3; c++) d2[c] /= l2;
                            if (fsx >= 0 && dbTrace(d2, P0, n, eta, open > 0, th, zf, &hx, &hy, NULL) > 0 && hx >= 0) {
                                float dd = sqrtf((hx - fsx) * (hx - fsx) + (hy - fsy) * (hy - fsy));
                                if (dd > coc) coc = dd;
                            }
                        }
                    /* (최적화) 초록 한 번만 따라감 — 빨강 · 파랑은 초록이 밀린 양의 ∓3 % · 눈동자 흐림 = 밀린 양 × 3 %
             * (확대될수록 흐림) */
                } else {
                    float mx = fsx - x, my = fsy - y, k = dsp / fmaxf(eta - 1, 0.05f); /* = 0.03 */
                    fsxr = fsx - mx * k;
                    fsyr = fsy - my * k;
                    fsxb = fsx + mx * k;
                    fsyb = fsy + my * k;
                    coc = sqrtf(mx * mx + my * my) * 0.03f;
                }
                /* 색 갈라짐은 3 화소까지 */
                {
                    float *X2[2] = {&fsxr, &fsxb}, *Y2[2] = {&fsyr, &fsyb};
                    for (int k = 0; k < 2; k++) {
                        float dx_ = *X2[k] - fsx, dy_ = *Y2[k] - fsy, l = sqrtf(dx_ * dx_ + dy_ * dy_);
                        if (l > 3) {
                            *X2[k] = fsx + dx_ * 3 / l;
                            *Y2[k] = fsy + dy_ * 3 / l;
                        }
                    }
                }
                /* 2 단계: 닿은 곳만 적어 둠 */
                HX[q] = fsx;
                HY[q] = fsy;
                HXr[q] = fsxr;
                HYr[q] = fsyr;
                HXb[q] = fsxb;
                HYb[q] = fsyb;
                HCc[q] = coc * hz * 3;
                continue;
            } /* 눈동자 흐림 × 불투명도 */
            if (DBPH == 0 && DB_GLASS) {
                fsx = HX[q];
                fsy = HY[q];
                fsxr = HXr[q];
                fsyr = HYr[q];
                fsxb = HXb[q];
                fsyb = HYb[q];
                coc = HCc[q];
                trap = fsx < -1.5f && fsx > -2.5f;
                if (fsx >= -0.5f) {
                    sx_ = (int)floorf(fsx + 0.5f);
                    sy_ = (int)floorf(fsy + 0.5f);
                } else {
                    sx_ = -1;
                    sy_ = -1;
                }
            }
            if (sx_ >= 0 && sy_ >= 0 && sx_ < DBW && sy_ < DBH) {
                size_t t = (size_t)sy_ * DBW + sx_;
                if (DBZ2[t] < wf) sq = t;
            }
            const unsigned char *B8 = (const unsigned char *)&DBC2[sq];
            float BG[3] = {B8[0] / 255.0f, B8[1] / 255.0f, B8[2] / 255.0f};
            /* 닿은 곳 둘레를 섞어 읽음: 폭 = 이웃 화소와 닿은 곳 차이 (확대) · 눈동자 흐림 중 큰 것 · 색마다 제 자리에서
         * (색 갈라짐) · 금속은 반사까지 끝난 색 */
            if (!DBPH && DB_GLASS && fsx >= 0 && (sq != q || sx_ == x)) {
                float f = 0;
                const int ox[4] = {1, -1, 0, 0}, oy[4] = {0, 0, 1, -1};
                for (int j = 0; j < 4; j++) {
                    int xx = x + ox[j], yy = y + oy[j];
                    if (xx < 0 || yy < 0 || xx >= DBW || yy >= DBH) continue;
                    size_t r = (size_t)yy * DBW + xx;
                    if (!(RFw[r] > 0) || HX[r] < 0 || fabsf(RFw[r] - wf) > wf * 0.05f) continue;
                    float dx_ = HX[r] - fsx, dy_ = HY[r] - fsy, dd = sqrtf(dx_ * dx_ + dy_ * dy_);
                    if (dd > f) f = dd;
                }
                float rr = fmaxf(fminf(fmaxf(f * 0.5f, coc), 24.0f), 3.0f * RFa0_[q] / 255.0f), cr[3], cg[3], cb[3];
                /* 최소 흐림 = 3 × 불투명도 (알파 70 ≈ 0.8 화소 · 알파 낮을수록 선명) */
                {
                    float kf = 1;
                    if (f > 3) {
                        float t_ = fminf(1, (f - 3) / 7);
                        kf = 1 - t_ * t_ * (3 - 2 * t_);
                    }
                    fsxr = fsx + (fsxr - fsx) * kf;
                    fsyr = fsy + (fsyr - fsy) * kf;
                    fsxb = fsx + (fsxb - fsx) * kf;
                    fsyb = fsy + (fsyb - fsy) * kf;
                } /* 크게 늘어나는 곳 (렌즈 가장자리) 은 색 갈라짐을 줄임 — 무지개 빗살 */
                dbSampleBG(fsx, fsy, wf, rr, cg);
                BG[1] = cg[1];
                if (fsxr >= 0) {
                    dbSampleBG(fsxr, fsyr, wf, rr, cr);
                    BG[0] = cr[0];
                } else BG[0] = cg[0];
                if (fsxb >= 0) {
                    dbSampleBG(fsxb, fsyb, wf, rr, cb);
                    BG[2] = cb[2];
                } else BG[2] = cg[2];
            }
            const unsigned char *C8 = (const unsigned char *)&RFb_[q];
            float Bc[3] = {C8[0] / 255.0f, C8[1] / 255.0f, C8[2] / 255.0f};
            /* 반사 = 반사 방향으로 화면 속 장면을 따라가 닿은 곳 (화면 공간 반사) · 못 찾으면 하늘 / 땅 (배경색) + 해
             * 반짝임 */
            float Rc[3], Rm[3], RMX[3];
            {
                float d[3] = {vx / vl, vy / vl, 1 / vl}, dn = d[0] * n[0] + d[1] * n[1] + d[2] * n[2],
                      r[3] = {d[0] - 2 * dn * n[0], d[1] - 2 * dn * n[1], d[2] - 2 * dn * n[2]};
                float up = r[0] * DB_UP[0] + r[1] * DB_UP[1] + r[2] * DB_UP[2],
                      t = fmaxf(0, fminf(1, (up + 0.6f) / 1.0f));
                t = t * t * (3 - 2 * t);
                /* (최적화) 작은 값은 0 (0.45^12 × 0.35 < 0.0002) */
                float sp = r[0] * DB_L[0] + r[1] * DB_L[1] + r[2] * DB_L[2];
                if (sp > 0.45f) {
                    float ls = logf(sp);
                    sp = (sp > 0.95f ? expf(200 * ls) * 2.5f : 0) + expf(12 * ls) * 0.35f;
                } else sp = 0;
                float hz = 1 - fabsf(up);
                hz = hz * hz * hz * 0.35f; /* 지평선 쪽이 밝음 (하늘빛이 비스듬히 들어옴) */
                for (int c = 0; c < 3; c++) Rc[c] = DB_GR[c] + (DB_SK[c] - DB_GR[c]) * t + hz;
                float P0[3] = {vx * zf, vy * zf, zf};
                float hit = 0, hc[3] = {0, 0, 0};
                hitM = 0;
/* 화면 공간 반사: 앞으로 걸어가다 장면 뒤로 들어가면 그 사이를 반씩 좁혀 겉면을 찾음 (물체가 늘어나거나
             * 두 번 비치지 않게) */
#define DBZAT(QQ, PX, PY, ZZ) \
    do { \
        float lx_ = C3W / 2 + C3f * (QQ)[0] / (QQ)[2], ly_ = C3H / 2 - C3f * (QQ)[1] / (QQ)[2]; \
        PX = (int)(lx_ * DB_SX); \
        PY = (int)(ly_ * DB_SX); \
        ZZ = (PX < 0 || PY < 0 || PX >= DBW || PY >= DBH || DBZ2[(size_t)PY * DBW + PX] <= 0) \
                 ? 1e30f \
                 : 1 / DBZ2[(size_t)PY * DBW + PX]; \
    } while (0)
                float sp0 = 0;
                /* (최적화) 평면 거울 금속은 거울 그림을 씀 = 화면 반사 따라가기를 하지 않음 */
                const int mirQ = RFsg_[q] < -1.5f && MIRON && MRC && MRW == DBW && MRH == DBH;
                /* (최적화) 걸음 길이 표 */
                static float KP[25];
                if (KP[1] == 0)
                    for (int k = 0; k <= 24; k++) KP[k] = powf((float)k, 1.35f);
                /* (최적화) 바로 왼쪽 화소가 k 걸음에서 닿았으면 k − 2 부터 (그 앞 두 곳이 장면 앞인지 확인) */
                static JB_TLS int sh_x = -9, sh_y = -9, sh_k = 0, sh_ph = -1;
                int k0 = 1;
                if (!DB_NOHINT && x == sh_x + 1 && y == sh_y && DBPH == sh_ph && sh_k > 3 && !mirQ) {
                    int ks = sh_k - 2, ok_ = 1;
                    for (int j = 0; j < 2 && ok_; j++) {
                        int kk_ = j ? ks - 1 : ks / 2;
                        float st_ = zf * 0.03f * KP[kk_],
                              Qh[3] = {P0[0] + r[0] * st_, P0[1] + r[1] * st_, P0[2] + r[2] * st_};
                        int hx2, hy2;
                        float zh;
                        if (Qh[2] < 0.05f) {
                            ok_ = 0;
                            break;
                        }
                        DBZAT(Qh, hx2, hy2, zh);
                        if (hx2 < 0 || hy2 < 0 || hx2 >= DBW || hy2 >= DBH || (zh < 1e29f && Qh[2] > zh)) ok_ = 0;
                    }
                    if (ok_) {
                        k0 = ks;
                        sp0 = zf * 0.03f * KP[ks - 1];
                    }
                }
                sh_x = x;
                sh_y = y;
                sh_ph = DBPH;
                sh_k = 0;
                for (int k2 = k0; k2 <= 24 && r[2] > -0.95f && !mirQ; k2++) {
                    float st = zf * 0.03f * KP[k2], Q[3] = {P0[0] + r[0] * st, P0[1] + r[1] * st, P0[2] + r[2] * st};
                    if (Q[2] < 0.05f) break;
                    float lx = C3W / 2 + C3f * Q[0] / Q[2], ly = C3H / 2 - C3f * Q[1] / Q[2];
                    int px = (int)(lx * DB_SX), py = (int)(ly * DB_SX);
                    if (px < 0 || py < 0 || px >= DBW || py >= DBH) break;
                    size_t t2 = (size_t)py * DBW + px;
                    if (DBZ2[t2] <= 0) {
                        sp0 = st;
                        continue;
                    }
                    float zs2 = 1 / DBZ2[t2];
                    if (Q[2] > zs2) {
                        float lo = sp0, hi = st;
                        for (int b = 0; b < 6; b++) {
                            float md = (lo + hi) * 0.5f,
                                  Qm[3] = {P0[0] + r[0] * md, P0[1] + r[1] * md, P0[2] + r[2] * md};
                            int mx_, my_;
                            float zm;
                            if (Qm[2] < 0.05f) {
                                lo = md;
                                continue;
                            }
                            DBZAT(Qm, mx_, my_, zm);
                            if (Qm[2] > zm) hi = md;
                            else lo = md;
                        }
                        Q[0] = P0[0] + r[0] * hi;
                        Q[1] = P0[1] + r[1] * hi;
                        Q[2] = P0[2] + r[2] * hi;
                        DBZAT(Q, px, py, zs2);
                        if (zs2 < 1e29f && Q[2] - zs2 < (st - sp0) * 0.35f + zf * 0.06f) {
                            t2 = (size_t)py * DBW + px;
                            const unsigned char *H8 = (const unsigned char *)&DBC2[t2];
                            if (H8[3] < 64) break;
                            /* 비친 것이 금속이면 반사까지 끝난 색 (은 공 아래가 하얗던 것) */
                            if (RMw[t2] > 0 && DBZ2[t2] > 0 && fabsf(1 / RMw[t2] - 1 / DBZ2[t2]) < 0.02f / RMw[t2]) {
                                hitM = 1;
                                if (DBPH == 0 && DB_MC) H8 = (const unsigned char *)&MCB[t2];
                            }
                            /* 끝 몇 걸음만 흐려짐 (예전: 멀수록 계속 흐려 반사가 깨져 보임) */
                            float ed = fminf(fminf((float)px, (float)(DBW - 1 - px)),
                                             fminf((float)py, (float)(DBH - 1 - py))) /
                                       (40 * DB_SX);
                            hit = fminf(1, ed) * fminf(1, fmaxf(0, (24 - k2) / 6.0f));
                            for (int c = 0; c < 3; c++) hc[c] = H8[c] / (float)H8[3];
                            sh_k = k2;
                            break;
                        }
                    }
                    sp0 = st;
                }
#undef DBZAT
                float lg[3] = {0, 0, 0}; /* optix 빛이 겉면에 비친 반짝임 (반사 방향 · 빛 쪽) */
                for (int li = 0; li < (int)DB_LT[0]; li++) {
                    const float *Lq = DB_LT + 1 + li * 8;
                    float dx = Lq[0] - P0[0], dy = Lq[1] - P0[1], dz = Lq[2] - P0[2], dd = dx * dx + dy * dy + dz * dz;
                    if (dd > Lq[6] || dd < 1e-8f) continue;
                    /* 빛이 비친 자리는 아주 밝음 (프레넬을 곱해도 하얗게) */
                    float dl = sqrtf(dd), s2 = (r[0] * dx + r[1] * dy + r[2] * dz) / dl;
                    if (s2 <= 0.9f) continue;
                    float l2_ = logf(s2), kk = 1 - dd / Lq[6],
                          g = ((s2 > 0.985f ? expf(900 * l2_) * 90 : 0) + expf(90 * l2_) * 0.9f) * kk * kk /
                              (1 + dd * 0.05f); /* (최적화) 0.9 아래는 0.9^90 × 0.9 < 0.0001 */
                    for (int c = 0; c < 3; c++) lg[c] += Lq[3 + c] * g;
                }
                /* 거울 금속: 장면을 그대로 비춤 (못 찾으면 어두운 하늘빛) */
                for (int c = 0; c < 3; c++) {
                    Rm[c] = fminf(20.0f, Rc[c] * 0.5f * (1 - hit) + hc[c] * hit + sp + lg[c]);
                    RMX[c] = sp + lg[c];
                }
                for (int c = 0; c < 3; c++)
                    Rc[c] = fminf(20.0f, (Rc[c] * (1 - hit) + hc[c] * hit) * 0.7f + S[c] * 0.3f + sp + lg[c]);
            }
            /* 평면 거울: 거울 건너편에서 그린 그림을 그대로 (+ 빛 반짝임) */
            if (RFsg_[q] < -1.5f && MIRON && MRC && MRW == DBW && MRH == DBH) {
                const unsigned char *M8 = (const unsigned char *)&MRC[q];
                for (int c = 0; c < 3; c++) Rm[c] = M8[c] / 255.0f + RMX[c];
            }
            if (RFsg_[q] < 0) { /* 금속 = 화소마다 반사 (화면 속 방 · 빛) × 금속 색 · 비치지 않음 */
                unsigned char *d = (unsigned char *)&DBC[q];
                const unsigned char *S0 = (const unsigned char *)&DBC2[q]; /* 바탕 = 장면에 그려진 금속 (텍스쳐 · 빛) */
                if (M1) d = (unsigned char *)&MCB[q]; /* 1 단계: 유리가 비출 금속 색만 따로 */
                /* 앞면 빛 (물 겉 음영) 을 조금 섞어 잔물결이 보이게 */
                for (int c = 0; c < 3; c++) {
                    float v = S0[c] / 255.0f * (1 - a0) + Bc[c] * Rm[c] * a0;
                    d[c] = (unsigned char)(fminf(1, fmaxf(0, v)) * 255 + 0.5f);
                }
                d[3] = (M1 && hitM) ? 254 : 255;
                continue;
            } /* 1 단계에서 금속에 비친 금속 = 254 (2 단계에서 다시 계산) */
            if (trap)
                for (int c = 0; c < 3; c++) BG[c] = Rc[c] * 0.8f;
            /* 안에서 계속 전반사 = 둘레 반사가 보임 */
            if (!DBPH && DB_GLASS && HX[q] < -2.5f) {
                const unsigned char *ec = (const unsigned char *)&HEC[q];
                for (int c = 0; c < 3; c++) BG[c] = ec[c] / 255.0f;
            }
            /* 유리처럼: 흡수 · 산란은 알파가 뜻하는 것의 1/4 */
            float tr = (float)fmax(0.02, OPX_TR), sk = 0.15f + 0.85f * (1 - tr), sg = RFsg_[q], sa = sg * 0.125f / tr,
                  T = expf(-sa * th), mx = fmaxf(Bc[0], fmaxf(Bc[1], Bc[2])), o[4];
            /* 색별 흡수: 몸 색에서 약한 성분일수록 빨리 사라짐 (물 = 빨강부터) · 산란 = 몸 색 · 반사 = 앞면 빛 (하늘 ·
         * 반짝임) 쪽으로 밝게 */
            for (int c = 0; c < 3; c++) {
                float h = mx > 1e-4f ? Bc[c] / mx : 1, Tc = expf(-sa * th * (0.4f + 1.2f * (1 - h))), R = Rc[c];
                o[c] = (1 - F) * (BG[c] * Tc + Bc[c] * (1 - T) * sk) + F * R +
                       (open > 0 ? 0 : 0.08f * fmaxf(0, fminf(1, 1 - th / 0.2f))) * R;
            }
            o[3] = (1 - F) * (B8[3] / 255.0f * T + (1 - T) * sk) + F;
            {
                static int dbg = -1;
                if (dbg < 0) dbg = getenv("JDH_T_RTDBG") ? atoi(getenv("JDH_T_RTDBG")) : 0;
                if (dbg == 1) {
                    float g = fminf(1, sg * th / 3);
                    o[0] = o[1] = o[2] = g;
                    o[3] = 1;
                } else if (dbg == 2) {
                    o[0] = RNF[q] * 0.25f;
                    o[1] = RNB[q] * 0.25f;
                    o[2] = open > 0 ? 1 : 0;
                    o[3] = 1;
                } else if (dbg == 4) {
                    o[0] = RBn[q * 3] * 0.5f + 0.5f;
                    o[1] = RBn[q * 3 + 1] * 0.5f + 0.5f;
                    o[2] = RBw[q] > 0 ? 1 : 0;
                    o[3] = 1;
                } else if (dbg == 5) {
                    o[0] = o[1] = o[2] = fminf(1, th * 8);
                    o[3] = 1;
                } else if (dbg == 6) {
                    o[0] = HX[q] >= 0 ? (HX[q] - x) * 0.02f + 0.5f : 0;
                    o[1] = HX[q] >= 0 ? (HY[q] - y) * 0.02f + 0.5f : 0;
                    o[2] = 0;
                    o[3] = 1;
                } else if (dbg == 3) {
                    o[0] = n[0] * 0.5f + 0.5f;
                    o[1] = n[1] * 0.5f + 0.5f;
                    o[2] = -n[2];
                    o[3] = 1;
                }
            }
            unsigned char *d = (unsigned char *)&DBC[q];
            for (int c = 0; c < 4; c++) {
                float v = o[c];
                if (c < 3 && v > o[3]) v = o[3];
                d[c] = (unsigned char)(fminf(1, fmaxf(0, v)) * 255 + 0.5f);
            }
        }
}

/* 0 = 그리지 못함 (원래 SDL 그리기로) */
/* 정렬한 삼각형 i0 ~ i1 − 1 을 화면 칸 단위로 (서로 상관없어 여러 스레드로) */
static void dbSetup(void *cx, int i0, int i1) {
    const float *Q = cx;
    float sx = Q[0], sy = Q[1];
    int th = DBH;
    for (int i = i0; i < i1; i++) {
        /* 버린 삼각형 = 빈 줄 범위 (목록에 안 들어감) */
        const Tri3 *S = &T3B[T3O[i]];
        if (i + 6 < i1) { /* 정렬한 차례 = 메모리에서는 흩어짐 → 미리 읽어 둠 */
            const char *q = (const char *)&T3B[T3O[i + 6]];
            __builtin_prefetch(q);
            __builtin_prefetch(q + 64);
            __builtin_prefetch(q + 128);
        }
        DbTri *T = &DBT_[i];
        T->rt = 0;
        T->em = S->em / 255.0f;
        T->y0 = 8;
        T->y1 = 0;
        int bad = 0;
        float ymn = 1e30f, ymx = -1e30f;
        DBK[i].k = DBK[i].r = 0;
        DBK[i].y0 = 8;
        DBK[i].y1 = 0;
        for (int k = 0; k < 3; k++) {
            T->x[k] = S->v[k].position.x * sx;
            T->y[k] = S->v[k].position.y * sy;
            float z = S->cz[k] > 1e-6f ? S->cz[k] : (S->depth > 1e-6f ? S->depth : 0);
            if (z <= 0) bad = 1;
            T->w[k] = z > 0 ? 1.0f / z : 0;
            T->c[k][0] = S->v[k].color.r * (1.0f / 255);
            T->c[k][1] = S->v[k].color.g * (1.0f / 255);
            T->c[k][2] = S->v[k].color.b * (1.0f / 255);
            T->c[k][3] = S->v[k].color.a * (1.0f / 255);
            T->u[k] = S->v[k].tex_coord.x;
            T->v[k] = S->v[k].tex_coord.y;
            ymn = mnf(ymn, T->y[k]);
            ymx = mxf(ymx, T->y[k]);
        }
        if (bad) continue;
        float area = (T->x[1] - T->x[0]) * (T->y[2] - T->y[0]) - (T->y[1] - T->y[0]) * (T->x[2] - T->x[0]);
        /* 숫자가 아닌 자리 (NaN · 무한대) 의 꼭짓점도 여기서 버림 */
        if (!(fabsf(area) >= 1e-6f && fabsf(area) < 1e30f)) continue;
        if (area < 0) { /* 시계 방향으로 맞춤 (가장자리 식의 부호) */
            float t;
            t = T->x[1];
            T->x[1] = T->x[2];
            T->x[2] = t;
            t = T->y[1];
            T->y[1] = T->y[2];
            T->y[2] = t;
            t = T->w[1];
            T->w[1] = T->w[2];
            T->w[2] = t;
            t = T->u[1];
            T->u[1] = T->u[2];
            T->u[2] = t;
            t = T->v[1];
            T->v[1] = T->v[2];
            T->v[2] = t;
            for (int k = 0; k < 4; k++) {
                t = T->c[1][k];
                T->c[1][k] = T->c[2][k];
                T->c[2][k] = t;
            }
        }
        if (!(ymn > -1e8f && ymx < 1e8f)) {
            ymn = mxf(ymn, -1e8f);
            ymx = mnf(ymx, 1e8f);
        }
        /* 화소 가운데를 하나도 지나지 않는 작은 삼각형 */
        {
            float xmn = mnf(T->x[0], mnf(T->x[1], T->x[2])), xmx = mxf(T->x[0], mxf(T->x[1], T->x[2]));
            if (xmx < 0.5f || xmn > DBW || (xmx - xmn < 1 && -ifl(-(xmn - 0.5f)) > ifl(xmx - 0.5f))) continue;
        }
        int yy0 = -ifl(-(ymn - 0.5f)), yy1 = ifl(ymx - 0.5f);
        if (yy0 < 0) yy0 = 0;
        if (yy1 > th - 1) yy1 = th - 1;
        if (yy0 > yy1) continue;
        T->y0 = yy0;
        T->y1 = yy1;
        T->m = NULL;
        if (S->t) {
            T->m = dbFind(S->t);
            if (T->m && !T->m->px) T->m = NULL;
        }
        T->op = S->v[0].color.a == 255 && S->v[1].color.a == 255 && S->v[2].color.a == 255 && S->lay != 0x30000000 &&
                !S->bl;
        T->fo = T->op;
        if (T->fo && T->m) {
            DbMir *m = (DbMir *)T->m;
            if (!m->opq) {
                size_t n = (size_t)m->w * m->h, q = 0;
                while (q < n && (m->px[q] >> 24) == 255) q++;
                m->opq = q == n ? 1 : -1;
            }
            T->fo = m->opq > 0;
        }
        if (T->fo && T->m && !T->m->use) ((DbMir *)T->m)->use = 1;
        T->rl = S->rl;
        T->rt = S->rt;
        T->sg = S->sg;
        T->a0 = S->a0;
        memcpy(T->bc, S->bc, 3);
        T->bl = S->bl;
        T->ior = S->ior;
        {
            DbK *K = &DBK[i];
            K->y0 = yy0;
            K->y1 = yy1;
            K->r = !T->rt ? 0 : T->sg >= 0 ? 1 : 2;
            K->k = T->op ? (K->r == 1 ? 4 : T->fo ? 1 : 2) : T->rt ? 4 : 3;
        }
        if (T->rt) { /* 카메라 공간 면 법선 (눈 쪽) */
            float P[3][3];
            for (int k = 0; k < 3; k++) {
                float z = S->cz[k] > 1e-6f ? S->cz[k] : S->depth;
                P[k][0] = (S->v[k].position.x - C3W / 2) * z / C3f;
                P[k][1] = -(S->v[k].position.y - C3H / 2) * z / C3f;
                P[k][2] = z;
            }
            float a[3] = {P[1][0] - P[0][0], P[1][1] - P[0][1], P[1][2] - P[0][2]},
                  b[3] = {P[2][0] - P[0][0], P[2][1] - P[0][1], P[2][2] - P[0][2]};
            float nx = a[1] * b[2] - a[2] * b[1], ny = a[2] * b[0] - a[0] * b[2], nz = a[0] * b[1] - a[1] * b[0],
                  l = sqrtf(nx * nx + ny * ny + nz * nz);
            if (l < 1e-12f) l = 1;
            nx /= l;
            ny /= l;
            nz /= l;
            if (nx * P[0][0] + ny * P[0][1] + nz * P[0][2] > 0) {
                nx = -nx;
                ny = -ny;
                nz = -nz;
            }
            T->n[0] = nx;
            T->n[1] = ny;
            T->n[2] = nz;
            /* 꼭짓점 법선 (위에서 1 · 2 를 바꿨으면 같이) */
            T->hv = S->hv;
            if (S->hv) {
                for (int k = 0; k < 3; k++) rtVN(S, k, P[k], nx, ny, &T->vn[k][0], &T->vn[k][1]);
                if (area < 0) {
                    float t0 = T->vn[1][0], t1 = T->vn[1][1];
                    T->vn[1][0] = T->vn[2][0];
                    T->vn[1][1] = T->vn[2][1];
                    T->vn[2][0] = t0;
                    T->vn[2][1] = t1;
                }
            }
        }
    }
}

/* 화면 크기 버퍼들을 줄 단위로 지움 · 다 그린 그림을 텍스쳐로 — 여러 코어로 */
typedef struct {
    size_t w;
    void *p[3];
    char *to;
    int pitch;
} DbRows;

static void dbWipe(void *cx, int a, int b) {
    const DbRows *R = cx;
    for (int k = 0; k < 3; k++)
        if (R->p[k]) memset((char *)R->p[k] + 4 * R->w * a, 0, 4 * R->w * (size_t)(b - a));
}

static void dbOut(void *cx, int a, int b) {
    const DbRows *R = cx;
    for (int y = a; y < b; y++) memcpy(R->to + (size_t)y * R->pitch, DBC + (size_t)y * R->w, 4 * R->w);
}

static int dbDraw(void) {
    int tw, th;
    SDL_Texture *tg = SDL_GetRenderTarget(ren);
    if (tg) {
        if (SDL_QueryTexture(tg, NULL, NULL, &tw, &th)) return 0;
    } else if (SDL_GetRendererOutputSize(ren, &tw, &th)) return 0;
    float sx = 1, sy = 1;
    SDL_RenderGetScale(ren, &sx, &sy);
    if (sx <= 0 || sy <= 0) return 0;
    if (tw <= 0 || th <= 0 || (long)tw * th > 16L * 1024 * 1024) return 0;
    if ((long)tw * th > DBcap) {
        DBcap = tw * th;
        DBZ = jb_realloc(DBZ, sizeof(float) * DBcap);
        DBC = jb_realloc(DBC, 4 * (size_t)DBcap);
    }
    DBW = tw;
    DBH = th;
    if (DB_PLANEX < 0) {
        DB_SPAN = getenv("JDH_NODBSPAN") == NULL;
        DB_DEFER = getenv("JDH_NODEFER") == NULL;
        DB_PLANEX = getenv("JDH_PLANEX") != NULL;
        DB_OLDSTEP = getenv("JDH_OLDSTEP") != NULL;
        DB_NOHINT = getenv("JDH_NOHINT") != NULL;
    }
    if (DB_DEFER && (long)tw * th > DBIcap) {
        DBIcap = tw * th;
        DBI = jb_realloc(DBI, 4 * (size_t)DBIcap);
    }
    {
        DbRows R = {(size_t)tw, {DBZ, DBC, DB_DEFER ? DBI : NULL}, NULL, 0};
        jb_pfor(th, dbWipe, &R, 64);
    }
    if (nT3B > DBTcap) {
        DBTcap = nT3B + 1024;
        DBT_ = jb_realloc(DBT_, sizeof(DbTri) * DBTcap);
        DBK = jb_realloc(DBK, sizeof(DbK) * DBTcap);
    }
    HZW = (tw + 7) >> 3;
    {
        int hn = HZW * ((th + 7) >> 3);
        if (hn > HZcap) {
            HZcap = hn;
            HZM = jb_realloc(HZM, sizeof(float) * hn);
            HZD = jb_realloc(HZD, hn);
        }
        memset(HZM, 0, sizeof(float) * hn);
        memset(HZD, 0, hn);
    }
    dbMips();
    DBTn = 0;
    int nrt = 0, ngl = 0, nmt = 0;
    int RLAY = 0;
    if (!MIRP) {
        rtLayers();
        RLAY = RT_LAYERS;
    }
    {
        float Q[2] = {sx, sy};
        jb_pfor(nT3B, dbSetup, Q, nT3B > 1500 ? 512 : 1 << 30);
        DBTn = nT3B;
    }
    DBKN[1] = DBKN[2] = DBKN[3] = 0;
    for (int i = 0; i < DBTn; i++) {
        const DbK *K = &DBK[i];
        if (K->k && K->k < 4) DBKN[K->k] = 1;
        if (K->r == 1) ngl++;
        else if (K->r) nmt++;
    }
    nrt = ngl + nmt;
    DBNI = 2 * jb_max_core();
    if (DBNI < 1) DBNI = 1;
    DB_RT = nrt > 0;
    DB_GLASS = ngl > 0;
    size_t np = (size_t)tw * th;
    if (DB_RT) {
        if ((long)np > RFcap) {
            RFcap = (int)np;
            RFw = jb_realloc(RFw, 4 * np);
            RFn = jb_realloc(RFn, 12 * np);
            RFsg = jb_realloc(RFsg, 4 * np);
            RFa0 = jb_realloc(RFa0, 4 * np);
            RSF = jb_realloc(RSF, 4 * np);
            RSB = jb_realloc(RSB, 4 * np);
            RMw = jb_realloc(RMw, 4 * np);
            RMn = jb_realloc(RMn, 12 * np);
            RMa0 = jb_realloc(RMa0, 4 * np);
            MCB = jb_realloc(MCB, 4 * np);
            RBw = jb_realloc(RBw, 4 * np);
            RBn = jb_realloc(RBn, 12 * np);
            RFior = jb_realloc(RFior, 4 * np);
            RMsg = jb_realloc(RMsg, 4 * np);
            RMb = jb_realloc(RMb, 4 * np);
            RFc = jb_realloc(RFc, 4 * np);
            RFb = jb_realloc(RFb, 4 * np);
            DBC2 = jb_realloc(DBC2, 4 * np);
            DBZ2 = jb_realloc(DBZ2, 4 * np);
            RNF = jb_realloc(RNF, np);
            RNB = jb_realloc(RNB, np);
        }
        memset(RFw, 0, 4 * np);
        memset(RMw, 0, 4 * np);
        memset(RBw, 0, 4 * np);
        memset(RSF, 0, 4 * np);
        memset(RSB, 0, 4 * np);
        memset(RNF, 0, np);
        memset(RNB, 0, np);
    }
    { /* 몫 목록 */
        if (DBNI + 2 > DBLScap) {
            DBLScap = DBNI + 64;
            DBLS = jb_realloc(DBLS, sizeof(int) * (size_t)DBLScap);
        }
        memset(DBLS, 0, sizeof(int) * (size_t)(DBNI + 2));
        for (int i = 0; i < DBTn; i++) {
            int b0 = DBK[i].y0 >> 3, b1 = DBK[i].y1 >> 3;
            if (b1 - b0 >= DBNI) b1 = b0 + DBNI - 1;
            for (int b = b0; b <= b1; b++) DBLS[b % DBNI + 2]++;
        }
        for (int k = 2; k <= DBNI + 1; k++) DBLS[k] += DBLS[k - 1];
        if (DBLS[DBNI + 1] > DBLcap) {
            DBLcap = DBLS[DBNI + 1] + 4096;
            DBL = jb_realloc(DBL, sizeof(int) * (size_t)DBLcap);
        }
        for (int i = 0; i < DBTn; i++) {
            int b0 = DBK[i].y0 >> 3, b1 = DBK[i].y1 >> 3;
            if (b1 - b0 >= DBNI) b1 = b0 + DBNI - 1;
            for (int b = b0; b <= b1; b++) DBL[DBLS[b % DBNI + 1]++] = i;
        }
    }
    int ngl0 = ngl;
    RT_LAYERS = 0;
    RT_LAYER = 0;
    /* 기본 그리기 두 겹 유리 (JDH_NOGLASS2) */
    if (DB_GLASS && !MIRP && RLAY) {
        RT_LAYERS = 1;
        if (RT_LAYERS) {
            int g1 = 0;
            ngl0 = 0;
            for (int i = 0; i < DBTn; i++)
                if (DBT_[i].rt && DBT_[i].sg >= 0) {
                    if (DBT_[i].rl) g1++;
                    else ngl0++;
                }
            if (!g1) RT_LAYERS = 0;
            else RT_LAYER = 1;
        }
    }
    DB_SX = sx;
    swShBuild();
    SWCLON = !MIRP && clParams(0.1, 100, SWCL);
    QZM = perf_now();
    DB_PASS = 1;
    if (GION) {
        if ((long)np > SWGFcap) {
            SWGFcap = (int)np;
            SWGF = jb_realloc(SWGF, 4 * np);
        }
        GIfr++;
        jb_pfor(th, giOnes, NULL, 32);
        DB_ONLY = 1;
        jb_pfor(DBNI, dbBand, NULL, 1);
        giSoft(sx);
        DB_ONLY = 2;
    }
    jb_pfor(DBNI, dbBand, NULL, 1);
    DB_ONLY = 0;
    SWSON = 0;
    QZT[0] += perf_now() - QZM;
    QZM = perf_now();
    if (MIRP) { /* 거울 그림: 화면에 내지 않고 MRC 로 (빈 곳 = 배경색) */
        if ((long)np > MRCcap) {
            MRCcap = (int)np;
            MRC = jb_realloc(MRC, 4 * np);
        }
        MRW = tw;
        MRH = th;
        int br, bg_, bb;
        hexRGB(bgNow, &br, &bg_, &bb);
        for (size_t q = 0; q < np; q++) {
            const unsigned char *c = (const unsigned char *)&DBC[q];
            unsigned char *d = (unsigned char *)&MRC[q];
            int ia = 255 - c[3];
            d[0] = (unsigned char)(c[0] + br * ia / 255);
            d[1] = (unsigned char)(c[1] + bg_ * ia / 255);
            d[2] = (unsigned char)(c[2] + bb * ia / 255);
            d[3] = 255;
        }
        return 1;
    }
    if (DB_RT)
        for (int LY = RT_LAYERS; LY >= 0; LY--) {
            if (LY < RT_LAYERS) { /* 앞 층: 뒤 층을 합성한 그림이 바탕 */
                memset(RFw, 0, 4 * np);
                memset(RMw, 0, 4 * np);
                memset(RBw, 0, 4 * np);
                memset(RSF, 0, 4 * np);
                memset(RSB, 0, 4 * np);
                memset(RNF, 0, np);
                memset(RNB, 0, np);
                RT_LAYER = 0;
                DB_GLASS = ngl0 > 0;
                DB_PASS = 6;
                jb_pfor(DBNI, dbBand, NULL, 1);
            }
            memcpy(DBC2, DBC, 4 * np);
            memcpy(DBZ2, DBZ, 4 * np);
            DB_SX = sx;
            {
                float R12[12];
                rtReflU(R12);
                memcpy(DB_UP, R12, 12);
                memcpy(DB_L, R12 + 3, 12);
                memcpy(DB_SK, R12 + 6, 12);
                memcpy(DB_GR, R12 + 9, 12);
                rtLightsU(DB_LT);
            }
            /* 금속만: 금속에 비친 금속도 반사까지 끝난 색 */
            DB_MC = 0;
            if (!DB_GLASS && nmt) {
                DBPH = 1;
                jb_pfor(th, dbComp, NULL, 64);
                DBPH = 0;
                DB_MC = 1;
            }
            /* 유리가 있으면 먼저 맨 앞 금속 층의 반사 색 → 굴절이 닿은 곳 → 비칠 색의 누적 합 */
            if (DB_GLASS) {
                QZM = perf_now();
                DBPH = 1;
                jb_pfor(th, dbComp, NULL, 64);
                QZT[1] += perf_now() - QZM;
                QZM = perf_now();
                DB_MC = 1;
                DBPH = 2;
                static size_t HXcap;
                if (np > HXcap) {
                    HXcap = np;
                    HX = jb_realloc(HX, 4 * np);
                    HY = jb_realloc(HY, 4 * np);
                    HEC = jb_realloc(HEC, 4 * np);
                    HXr = jb_realloc(HXr, 4 * np);
                    HYr = jb_realloc(HYr, 4 * np);
                    HXb = jb_realloc(HXb, 4 * np);
                    HYb = jb_realloc(HYb, 4 * np);
                    HCc = jb_realloc(HCc, 4 * np);
                    SAT = jb_realloc(SAT, 4 * 3 * (size_t)(tw + 1) * (th + 1));
                }
                for (size_t q = 0; q < np; q++) HX[q] = -1;
                jb_pfor(th, dbComp, NULL, 64);
                DBPH = 0;
                QZT[2] += perf_now() - QZM;
                QZM = perf_now();
                SATW = tw + 1;
                size_t pl = (size_t)SATW * (th + 1);
                for (int c = 0; c < 3; c++) {
                    uint32_t *A = SAT + c * pl;
                    memset(A, 0, 4 * (size_t)SATW);
                }
                for (int y = 0; y < th; y++) {
                    uint32_t row[3] = {0, 0, 0};
                    for (int c = 0; c < 3; c++) SAT[c * pl + (size_t)(y + 1) * SATW] = 0;
                    for (int x = 0; x < tw; x++) {
                        size_t t = (size_t)y * tw + x;
                        const unsigned char *c8 = (const unsigned char *)&DBC2[t];
                        if (RMw[t] > 0 && DBZ2[t] > 0 && fabsf(1 / RMw[t] - 1 / DBZ2[t]) < 0.02f / RMw[t])
                            c8 = (const unsigned char *)&MCB[t];
                        /* 유리가 있으면 먼저 맨 앞 금속 층의 반사 색 */
                        for (int c = 0; c < 3; c++) {
                            row[c] += c8[c];
                            SAT[c * pl + (size_t)(y + 1) * SATW + x + 1] =
                                SAT[c * pl + (size_t)y * SATW + x + 1] + row[c];
                        }
                    }
                }
            }
            if (DB_GLASS) QZT[3] += perf_now() - QZM;
            QZM = perf_now();
            jb_pfor(th, dbComp, NULL, 64);
            QZT[4] += perf_now() - QZM;
            if (LY) continue;
            DB_PASS = 5;
            jb_pfor(DBNI, dbBand, NULL, 1);
            /* JDH_DBT=1 = 사실적 투명 단계별 시간 (8 프레임 평균) */
            static int dbtOn = -1;
            if (dbtOn < 0) dbtOn = getenv("JDH_DBT") != NULL;
            if (dbtOn && ++QZN >= 8) {
                fprintf(stderr, "[dbt] pass1 %.2f mc %.2f trace %.2f sat %.2f comp %.2f ms\n", QZT[0] / 8, QZT[1] / 8,
                        QZT[2] / 8, QZT[3] / 8, QZT[4] / 8);
                memset(QZT, 0, sizeof QZT);
                QZN = 0;
            }
        }
    if (!DBTX || DBTXW != tw || DBTXH != th) {
        if (DBTX) SDL_DestroyTexture(DBTX);
        DBTX = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, tw, th);
        DBTXW = tw;
        DBTXH = th;
        if (!DBTX) return 0;
        SDL_BlendMode bm = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                                                      SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ONE,
                                                      SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
        if (SDL_SetTextureBlendMode(DBTX, bm)) SDL_SetTextureBlendMode(DBTX, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(DBTX, SDL_ScaleModeNearest);
    }
    void *pp;
    int pitch;
    if (SDL_LockTexture(DBTX, NULL, &pp, &pitch)) return 0;
    {
        DbRows R = {(size_t)tw, {NULL, NULL, NULL}, pp, pitch};
        jb_pfor(th, dbOut, &R, 64);
    }
    SDL_UnlockTexture(DBTX);
    SDL_FRect dr = {0, 0, tw / sx, th / sy};
    SDL_RenderCopyF(ren, DBTX, NULL, &dr);
    return 1;
}
