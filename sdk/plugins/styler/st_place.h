/* st_place.h — 노드 자리 정하기
 * styler.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------------------------------------------------------------- 배치 */
static int MAINN = -1;
static int tw(Fnt f, const wchar_t *s);

static void placeCode(int W) {
    int x = S(12), y = S(8), w = W - S(12) - S(34); /* 오른쪽 34 = 부르기 줄 자리 */
    if (NLIB) { /* Use 한 라이브러리: 작은 이름표 줄 */
        int cx = x;
        y += S(18);
        for (int i = 0; i < NLIB; i++) {
            int bw = tw(FS, LIBS[i]) + S(14);
            if (cx + bw > x + w && cx > x) {
                cx = x;
                y += S(24);
            }
            cx += bw + S(6);
        }
        y += S(30);
    }
    static char done[MAXN];
    memset(done, 0, sizeof done);
    for (int i0 = 0; i0 < NN; i0++)
        for (int i = i0; i < NN; i++) { /* 같은 묶음은 처음 나온 자리에 이어 붙임 */
            if (done[i] || (i != i0 && (!N[i0].grp[0] || wcscmp(N[i].grp, N[i0].grp)))) continue;
            int gs = N[i].grp[0] && i == i0;
            Node *n = &N[i];
            done[i] = 1;
            if (gs) y += S(20); /* 묶음 이름 자리 */
            n->x = x;
            n->y = y;
            n->w = w;
            int hh = S(30) + (n->sig[0] ? S(18) : 0) + n->nrow * S(19) + (n->nrow ? S(6) : 0);
            n->h = hh;
            y += hh + S(12);
            int last = 1;
            if (N[i0].grp[0])
                for (int j = i + 1; j < NN; j++)
                    if (!done[j] && !wcscmp(N[j].grp, N[i0].grp)) {
                        last = 0;
                        break;
                    }
            if (N[i0].grp[0] && last) y += S(12);
        }
    LAYW = W;
    CONTW = W;
    CONTH = y + S(10);
}

static int grpCmp(int a, int b) {
    int c = wcscmp(N[a].grp, N[b].grp);
    if (c) return c;
    return jpIcmp(N[a].name, N[b].name);
}

/* 0.9.5a: main 을 가운데에 두고 사방으로 · 단계 = 고리 · 자식은 부모 쪽 부채꼴 안 · 같은 묶음은 이웃으로 */
static void placeProject(int W) {
    (void)W;
    MAINN = N[0].lane;
    int bw = S(150), bh = S(52), gap = S(14);
    static int par[MAXN], wt[MAXN], ord[MAXN];
    static double a0[MAXN], a1[MAXN], cx[MAXN], cy[MAXN];
    for (int i = 0; i < NN; i++) {
        N[i].y = -100000;
        N[i].x = 0;
        N[i].w = bw;
        N[i].h = bh;
        par[i] = -2;
        wt[i] = 0;
    }
    int maxD = 0;
    for (int i = 0; i < NN; i++)
        if (N[i].depth > maxD) maxD = N[i].depth;
    int ctr = MAINN >= 0 && MAINN < NN && N[MAINN].depth >= 0 ? MAINN : -1; /* 가운데 (main · 없으면 빈 가운데) */
    for (int i = 0; i < NN; i++) { /* 부모 = 한 단계 위에서 이 파일을 부르는 것 (없으면 더 위 · 가운데) */
        if (N[i].depth < 0 || i == ctr) continue;
        int best = -1, bd = -1;
        for (int e = 0; e < NE; e++)
            if (E[e].b == i) {
                int q = E[e].a;
                if (q == i || N[q].depth < 0 || N[q].depth >= N[i].depth) continue;
                if (N[q].depth > bd || (N[q].depth == bd && q == ctr)) {
                    bd = N[q].depth;
                    best = q;
                }
            }
        par[i] = best >= 0 ? best : ctr; /* -1 = 빈 가운데 */
    }
    if (ctr >= 0) par[ctr] = -3;
    /* 무게 = 잎 수 (깊은 것부터) */
    for (int d = maxD; d >= 0; d--)
        for (int i = 0; i < NN; i++)
            if (N[i].depth == d && par[i] != -2) {
                if (!wt[i]) wt[i] = 1;
                if (par[i] >= 0) wt[par[i]] += wt[i];
            }
    /* 고리 반지름 (너무 멀리 퍼지던 것): 한 단계씩만 띄우고, 그 단계의 상자 수가 한 바퀴에 들어갈 만큼만 키움 */
    static int perD[64];
    memset(perD, 0, sizeof perD);
    for (int i = 0; i < NN; i++)
        if (N[i].depth >= 1 && par[i] != -2) perD[N[i].depth < 63 ? N[i].depth : 63]++;
    static double rad[64];
    rad[0] = 0;
    for (int d = 1; d < 64; d++) {
        double need = perD[d] * (double)((bw + bh) / 2 + gap) / (6.2832 * 0.83), r = rad[d - 1] + S(175);
        if (r < need) r = need;
        rad[d] = r;
    }
    /* 부모 차례로 (얕은 것부터) 자식에게 부채꼴을 나눠 줌 */
    for (int pass = -1; pass <= maxD; pass++) {
        for (int pi = -1; pi < NN; pi++) {
            int pnode = pass < 0 ? -1 : pi;
            if (pass < 0 && pi != -1) continue;
            if (pass >= 0 && (pi < 0 || N[pi].depth != pass || par[pi] == -2)) continue;
            double s0, s1;
            int want = pnode;
            if (pnode < 0) {
                if (ctr >= 0) continue;
                s0 = -1.5708;
                s1 = s0 + 6.2832;
            } else {
                s0 = a0[pnode];
                s1 = a1[pnode];
            }
            int nk = 0, tw = 0;
            for (int i = 0; i < NN; i++)
                if (par[i] == want && i != ctr && N[i].depth >= 0) {
                    ord[nk++] = i;
                    tw += wt[i];
                }
            if (!nk) continue;
            for (int x = 1; x < nk; x++)
                for (int y = x; y > 0 && grpCmp(ord[y - 1], ord[y]) > 0; y--) {
                    int t = ord[y];
                    ord[y] = ord[y - 1];
                    ord[y - 1] = t;
                }
            double at = s0;
            for (int k = 0; k < nk; k++) {
                int i = ord[k];
                double span = (s1 - s0) * wt[i] / (tw ? tw : 1);
                a0[i] = at;
                a1[i] = at + span;
                at += span;
                int d = N[i].depth < 63 ? N[i].depth : 63;
                if (d < 1) d = 1;
                double m = (a0[i] + a1[i]) / 2;
                cx[i] = rad[d] * cos(m);
                cy[i] = rad[d] * sin(m) * 0.62;
            } /* 상자가 옆으로 길어 위아래는 조금 좁게 */
        }
    }
    /* 격자에 맞춤: 칸 = 상자 + 틈 · 가운데부터 얕은 단계 차례로 바라는 자리에서 가장 가까운 빈 칸 (겹치지 않고 촘촘히) */
    {
        int cw = bw + gap, chh = bh + gap * 2, nk = 0;
        static int gx[MAXN], gy[MAXN];
        for (int d = 0; d <= maxD; d++)
            for (int i = 0; i < NN; i++)
                if (N[i].depth == d && par[i] != -2) ord[nk++] = i;
        static int PX[MAXN], PY[MAXN], PS[MAXN];
        for (int i = 0; i < NN; i++) PS[i] = 0;
        for (int k = 0; k < nk; k++) {
            int i = ord[k];
            double tx = 0, ty = 0;
            /* 바라는 자리 = 부모 칸 바로 옆 (부채꼴 방향으로 한 칸) — 고리 반지름으로 멀리 보내지 않음 */
            if (i != ctr) {
                double m = (a0[i] + a1[i]) / 2;
                int q = par[i];
                double bx0 = q >= 0 && PS[q] ? PX[q] : 0, by0 = q >= 0 && PS[q] ? PY[q] : 0;
                tx = bx0 + cos(m) * 1.0;
                ty = by0 + sin(m) * 1.0;
            }
            int bx = (int)floor(tx + 0.5), by = (int)floor(ty + 0.5), fx = bx, fy = by;
            double bd = 1e18;
            for (int r = 0; r < 64 && bd > (r - 1) * (double)(r - 1); r++)
                for (int yy = by - r; yy <= by + r; yy++)
                    for (int xx = bx - r; xx <= bx + r; xx++) {
                        if (abs(xx - bx) != r && abs(yy - by) != r) continue;
                        int used = 0;
                        for (int q = 0; q < k; q++)
                            if (gx[q] == xx && gy[q] == yy) {
                                used = 1;
                                break;
                            }
                        if (used) continue;
                        double ddx = (xx - tx) * cw / (double)chh, ddy = yy - ty, dd = ddx * ddx + ddy * ddy;
                        if (dd < bd) {
                            bd = dd;
                            fx = xx;
                            fy = yy;
                        }
                    }
            gx[k] = fx;
            gy[k] = fy;
            PX[i] = fx;
            PY[i] = fy;
            PS[i] = 1;
            N[i].x = fx * cw - bw / 2;
            N[i].y = fy * chh - bh / 2;
        }
        /* 다듬기: 부모만이 아니라 이어진 모든 상자 (부르기 · setup · 변수 …) 와의 거리 합이 줄면
         그 이웃들 가운데에 가장 가까운 빈 칸으로 옮김 — 몇 번 되풀이 · main 은 그대로 */
        for (int it = 0; it < 6; it++) {
            int moved = 0;
            for (int k = 0; k < nk; k++) {
                int i = ord[k];
                if (i == ctr) continue;
                double sx = 0, sy = 0;
                int nn = 0;
                for (int e = 0; e < NE; e++) {
                    int o = E[e].a == i ? E[e].b : E[e].b == i ? E[e].a : -1;
                    if (o < 0 || o == i || !PS[o]) continue;
                    sx += PX[o];
                    sy += PY[o];
                    nn++;
                }
                if (!nn) continue;
                double tx = sx / nn, ty = sy / nn;
#define EDGESUM(X, Y) \
    ({ \
        double t_ = 0; \
        for (int e = 0; e < NE; e++) { \
            int o = E[e].a == i ? E[e].b : E[e].b == i ? E[e].a : -1; \
            if (o < 0 || o == i || !PS[o]) continue; \
            double ddx = ((X) - PX[o]) * (double)cw / chh, ddy = (Y) - PY[o]; \
            t_ += sqrt(ddx * ddx + ddy * ddy); \
        } \
        t_; \
    })
                double cur = EDGESUM(PX[i], PY[i]);
                int bx = (int)floor(tx + 0.5), by = (int)floor(ty + 0.5), fx = PX[i], fy = PY[i];
                double best = cur - 0.5;
                for (int r = 0; r < 12; r++)
                    for (int yy = by - r; yy <= by + r; yy++)
                        for (int xx = bx - r; xx <= bx + r; xx++) {
                            if (abs(xx - bx) != r && abs(yy - by) != r) continue;
                            int used = 0;
                            for (int q = 0; q < nk; q++)
                                if (gx[q] == xx && gy[q] == yy) {
                                    used = 1;
                                    break;
                                }
                            if (used) continue;
                            double c = EDGESUM(xx, yy);
                            if (c < best) {
                                best = c;
                                fx = xx;
                                fy = yy;
                            }
                        }
#undef EDGESUM
                if (fx != PX[i] || fy != PY[i]) {
                    gx[k] = fx;
                    gy[k] = fy;
                    PX[i] = fx;
                    PY[i] = fy;
                    moved++;
                }
            }
            if (!moved) break;
        }
        for (int k = 0; k < nk; k++) {
            int i = ord[k];
            N[i].x = PX[i] * cw - bw / 2;
            N[i].y = PY[i] * chh - bh / 2;
        }
    }
    int minX = 0, maxX = 0, maxY = 0, any = 0;
    for (int i = 0; i < NN; i++)
        if (N[i].y > -50000) {
            if (!any || N[i].x < minX) minX = N[i].x;
            if (!any || N[i].x + bw > maxX) maxX = N[i].x + bw;
            if (!any || N[i].y + bh > maxY) maxY = N[i].y + bh;
            any = 1;
        }
    if (!any) {
        minX = -S(300);
        maxX = S(300);
        maxY = 0;
    }
    /* 라이브러리 · 연결 없음 = 그림 아래 줄 (가운데 맞춤) */
    int y = maxY + S(60), rowW = maxX - minX;
    if (rowW < S(600)) rowW = S(600);
    int per = (rowW + gap) / (bw + gap);
    if (per < 1) per = 1;
    for (int pass = 0; pass < 2; pass++) {
        int want = pass ? -1 : -2, cnt = 0;
        if ((want == -1 && !O_LONE) || (want == -2 && !O_LIB)) continue;
        for (int i = 0; i < NN; i++)
            if (N[i].depth == want && i != ctr) ord[cnt++] = i;
        if (!cnt) continue;
        for (int x = 1; x < cnt; x++)
            for (int q = x; q > 0 && grpCmp(ord[q - 1], ord[q]) > 0; q--) {
                int t = ord[q];
                ord[q] = ord[q - 1];
                ord[q - 1] = t;
            }
        y += S(24);
        for (int k = 0; k < cnt; k++) {
            int col = k % per;
            if (k && !col) y += bh + gap;
            int rowN = cnt - (k / per) * per;
            if (rowN > per) rowN = per;
            int rw = rowN * bw + (rowN - 1) * gap, sx = (minX + maxX) / 2 - rw / 2;
            Node *n = &N[ord[k]];
            n->x = sx + col * (bw + gap);
            n->y = y;
        }
        y += bh + S(40);
    }
    /* 왼쪽 위가 (여백, 여백) 이 되게 옮김 */
    int mnx = 1 << 30, mny = 1 << 30, mxx = -(1 << 30), mxy = -(1 << 30);
    for (int i = 0; i < NN; i++)
        if (N[i].y > -50000) {
            if (N[i].x < mnx) mnx = N[i].x;
            if (N[i].y < mny) mny = N[i].y;
            if (N[i].x + N[i].w > mxx) mxx = N[i].x + N[i].w;
            if (N[i].y + N[i].h > mxy) mxy = N[i].y + N[i].h;
        }
    if (mnx > mxx) {
        mnx = mny = 0;
        mxx = mxy = S(100);
    }
    int m = S(40), dx = m - mnx, dy = m - mny;
    for (int i = 0; i < NN; i++)
        if (N[i].y > -50000) {
            N[i].x += dx;
            N[i].y += dy;
        }
    CONTW = mxx - mnx + 2 * m;
    CONTH = mxy - mny + 2 * m;
    LAYW = CONTW;
}
