/* ml_anim.h — 애니메이션 타임라인
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- KefRame 그리기: 초록 경로 · 키프레임 큰 점 · 오른쪽 「키프레임」 칸 · 아래 애니메이팅 칸 (타임라인) ---- */
static int KSCRUB;
static DWORD KLAST;

static int kAnimH(int H_) {
    if (!PAN[P_ANIM]) return 0;
    int h = H_ * 32 / 100;
    if (h < S(170)) h = S(170);
    if (h > H_ - S(120)) h = H_ - S(120);
    return h < 0 ? 0 : h;
}

static void kDrawRoutes(HDC dc) {
    static double(*P)[3];
    if (!P && !(P = malloc(2048 * sizeof *P))) return;
    COLORREF G = RGB(77, 226, 122);
    HPEN pn = CreatePen(PS_SOLID, S(2), G);
    HGDIOBJ op = SelectObject(dc, pn);
    for (int r = 0; r < NKRT; r++) {
        int n = kRoutePts(&KRT_[r], P, 2048);
        POINT a, b;
        double z;
        int has = 0;
        for (int i = 0; i < n; i++) {
            if (!proj(P[i], &b, &z)) {
                has = 0;
                continue;
            }
            if (has) {
                MoveToEx(dc, a.x, a.y, NULL);
                LineTo(dc, b.x, b.y);
            }
            a = b;
            has = 1;
        }
    }
    SelectObject(dc, op);
    DeleteObject(pn);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op2 = SelectObject(dc, GetStockObject(DC_PEN)),
            of = SelectObject(dc, FS);
    for (int i = 0; i < NKPT; i++) {
        POINT p;
        double z;
        if (!proj(KPT[i].p, &p, &z)) continue;
        int sel = i == KSELP, r = KPT[i].kf ? S(sel ? 7 : 5) : S(3);
        SetDCBrushColor(dc, sel ? RGB(255, 209, 102) : KPT[i].kf ? G : RGB(150, 160, 170));
        SetDCPenColor(dc, RGB(20, 30, 24));
        Ellipse(dc, p.x - r, p.y - r, p.x + r + 1, p.y + r + 1);
        if (KPT[i].kf) {
            wchar_t w[64];
            MultiByteToWideChar(CP_UTF8, 0, KPT[i].id, -1, w, 64);
            w[63] = 0;
            txt(dc, w, p.x + r + S(3), p.y - S(9), p.x + S(140), p.y + S(9), sel ? RGB(255, 209, 102) : G, 0);
        }
    }
    SelectObject(dc, of);
    SelectObject(dc, ob);
    SelectObject(dc, op2);
}

/* 뼈 (kef.setBone) = 부모 피벗 → 자식 피벗 (관절) 선 + 관절 점 · 「키프레임」 칸이나 애니메이팅 칸이 켜졌을 때 · 자세
 * 미리 보기를 따라감 */
static void kDrawBones(HDC dc) {
    if (!NKBN || DIM2 || (!PAN[P_KEF] && !PAN[P_ANIM])) return;
    COLORREF B = RGB(120, 200, 255);
    HPEN pn = CreatePen(PS_SOLID, S(3), B);
    HGDIOBJ op = SelectObject(dc, pn);
    for (int k = 0; k < NKBN; k++) {
        KT a, b;
        kOwn(NULL, KBN_[k].a, 0, 0, &a);
        kOwn(NULL, KBN_[k].b, 0, 0, &b);
        if (!a.on || !b.on) continue;
        POINT pa, pb;
        double z;
        if (!proj(a.piv, &pa, &z) || !proj(b.piv, &pb, &z)) continue;
        MoveToEx(dc, pa.x, pa.y, NULL);
        LineTo(dc, pb.x, pb.y);
    }
    SelectObject(dc, op);
    DeleteObject(pn);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op2 = SelectObject(dc, GetStockObject(DC_PEN));
    for (int k = 0; k < NKBN; k++)
        for (int e = 0; e < 2; e++) {
            KT a;
            kOwn(NULL, e ? KBN_[k].b : KBN_[k].a, 0, 0, &a);
            POINT p;
            double z;
            if (!a.on || !proj(a.piv, &p, &z)) continue;
            int r = S(4);
            SetDCBrushColor(dc, RGB(255, 255, 255));
            SetDCPenColor(dc, B);
            Ellipse(dc, p.x - r, p.y - r, p.x + r + 1, p.y + r + 1);
        }
    SelectObject(dc, ob);
    SelectObject(dc, op2);
}

static void drawKef(HDC dc, int W, int H_) { /* 오른쪽 「키프레임」 칸: 키프레임 · 경로 · 뼈 */
    if (!PAN[P_KEF]) return;
    int w = S(230), x = W - w - S(6), y = S(42), rh = S(20), hh = S(22), nk = 0;
    for (int i = 0; i < NKPT; i++) nk += KPT[i].kf;
    int rows = nk + (NKRT ? 1 + NKRT : 0) + (NKBN ? 1 + NKBN : 0) + (!nk && !NKRT && !NKBN ? 2 : 0),
        maxR = (H_ - y - S(10) - hh) / rh;
    if (rows > maxR) rows = maxR;
    if (rows < 1) rows = 1;
    int b = y + hh + rows * rh + S(6);
    glass(dc, x, y, x + w, b, H->color(JDH_C_PANEL), 205);
    addHit(x, y, x + w, b, K_PANEL, 0);
    HGDIOBJ of = SelectObject(dc, FS);
    wchar_t hd[80];
    _snwprintf(hd, 80, T(L"KF_HEAD"), nk, NKRT);
    hd[79] = 0;
    txt(dc, hd, x + S(8), y, x + w - S(6), y + hh, H->color(JDH_C_DIM), 0);
    int r = 0, t = y + hh;
    COLORREF G = RGB(77, 226, 122);
    if (!nk && !NKRT && !NKBN) {
        RECT q = {x + S(8), t, x + w - S(6), b - S(4)};
        SetTextColor(dc, H->color(JDH_C_DIM));
        DrawTextW(dc, T(L"KF_NONE"), -1, &q, DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, of);
        return;
    }
    for (int i = 0; i < NKPT && r < rows; i++) {
        if (!KPT[i].kf) continue;
        int tt = t + r * rh;
        r++;
        if (i == KSELP) glass(dc, x + S(2), tt, x + w - S(2), tt + rh, H->color(JDH_C_ACCENT), 110);
        else if (isHov(K_KROW, i)) glass(dc, x + S(2), tt, x + w - S(2), tt + rh, H->color(JDH_C_TEXT), 25);
        {
            HBRUSH gb = CreateSolidBrush(G);
            HGDIOBJ o2 = SelectObject(dc, gb), o3 = SelectObject(dc, GetStockObject(NULL_PEN));
            int cy = tt + rh / 2;
            Ellipse(dc, x + S(9), cy - S(4), x + S(18), cy + S(5));
            SelectObject(dc, o2);
            SelectObject(dc, o3);
            DeleteObject(gb);
        }
        wchar_t id[64], pv[96];
        MultiByteToWideChar(CP_UTF8, 0, KPT[i].id, -1, id, 64);
        id[63] = 0;
        if (DIM2) _snwprintf(pv, 96, L"[%g, %g]", KPT[i].p[0], KPT[i].p[1]);
        else _snwprintf(pv, 96, L"[%g, %g, %g]", KPT[i].p[0], KPT[i].p[1], KPT[i].p[2]);
        pv[95] = 0;
        txt(dc, id, x + S(24), tt, x + S(100), tt + rh, H->color(JDH_C_TEXT), 0);
        txt(dc, pv, x + S(100), tt, x + w - S(6), tt + rh, H->color(JDH_C_DIM), DT_RIGHT);
        addHit(x, tt, x + w, tt + rh, K_KROW, i);
    }
    if (NKRT && r < rows) {
        txt(dc, T(L"KF_ROUTES"), x + S(8), t + r * rh, x + w, t + (r + 1) * rh, H->color(JDH_C_DIM), 0);
        r++;
    }
    for (int k = 0; k < NKRT && r < rows; k++, r++) {
        wchar_t ln[400];
        int o = _snwprintf(ln, 400, L"%hs · %hs : ", KRT_[k].id, KRT_[k].obj);
        for (int j = 0; j < KRT_[k].nk && o < 360; j++)
            o += _snwprintf(ln + o, 400 - o, L"%ls%hs", j ? L" → " : L"", KRT_[k].kf[j]);
        ln[399] = 0;
        txt(dc, ln, x + S(12), t + r * rh, x + w - S(6), t + (r + 1) * rh, G, 0);
    }
    if (NKBN && r < rows) {
        txt(dc, T(L"KF_BONES"), x + S(8), t + r * rh, x + w, t + (r + 1) * rh, H->color(JDH_C_DIM), 0);
        r++;
    }
    for (int k = 0; k < NKBN && r < rows; k++, r++) {
        wchar_t ln[260];
        _snwprintf(ln, 260, L"%hs ─ %hs  (%g)", KBN_[k].a, KBN_[k].b, KBN_[k].k);
        ln[259] = 0;
        txt(dc, ln, x + S(12), t + r * rh, x + w - S(6), t + (r + 1) * rh, H->color(JDH_C_TEXT), 0);
    }
    SelectObject(dc, of);
}

static int KTX0, KTX1; /* 타임라인 x 범위 (끌기) */
/* ---- 애니메이션 만들기: 「키프레임」 = 지금 시각에 키프레임 (◆) · 두 개를 골라 「무브먼트」 = 고른 노드의 움직임
 *   (도구에 따라 위치 · 크기 · 돌림 · 피벗)
 *      무브먼트 여러 개 = 애니메이션 하나 · 값은 아래 줄 숫자 (끌기 · 누르면 입력) 나 화면의 손잡이로 · 슬라이더
 *        (눈금 줄) = 그 시각 모델 ---- */
static int KSK[2] = {-1, -1}, KSELM = -1, KDRAGK = -1, KDMOV, KDX0, MSCR = -1, MSMOV, MSX0;
static double KDMS0, MSV0, MVR[15];
static KTr MVB;

static KAn *kCurA(void) { return KSELA >= 0 && KSELA < NKAN ? &KAN_[KSELA] : NULL; }

/* 타임라인 길이 (끝 뒤에 빈 자리) */
static double kSpan(const KAn *A) {
    double m = A ? kAnMax(A) : 0;
    return fmax(1000, ceil((m + 400) / 500) * 500);
}

static void kSelClear(void) {
    KSK[0] = KSK[1] = -1;
    KSELM = -1;
}

static int kTopOf(int i) {
    if (i < 0 || i >= NN) return -1;
    while (ND[i].par >= 0) i = ND[i].par;
    return i;
}

static int kNewAnim(void) {
    int g = kTopOf(SELN);
    if (g < 0)
        for (int i = 0; i < NN; i++)
            if (ND[i].par < 0 && isGroup(i)) {
                g = i;
                break;
            }
    if (g < 0 && NN) g = 0;
    if (g < 0 || NKAN >= 16) {
        H->status(T(L"M_ANOOBJ"));
        return 0;
    }
    if (!KAN_ && !(KAN_ = calloc(16, sizeof *KAN_))) return 0;
    KAn *A = &KAN_[NKAN];
    memset(A, 0, sizeof *A);
    snprintf(A->owner, 64, "%s", ND[g].id);
    for (int n = 1; n < 1000; n++) {
        char id[64];
        snprintf(id, 64, "anim%d", n);
        if (!kAnOf(id)) {
            snprintf(A->id, 64, "%s", id);
            break;
        }
    }
    KSELA = NKAN++;
    KSELO = -1;
    KTIME = 0;
    kSelClear();
    PAN[P_ANIM] = 1;
    return 1;
}

static void kAddKey(void) {
    if (!kCurA() && !kNewAnim()) return;
    KAn *A = kCurA();
    double ms = round(KTIME / 10) * 10;
    for (int i = 0; i < A->np; i++)
        if (fabs(A->pms[i] - ms) < 1e-6) {
            KSK[0] = KSK[1];
            KSK[1] = i;
            return;
        }
    if (A->np >= 32) {
        H->status(T(L"M_ANFULL"));
        return;
    }
    char id[64] = "";
    for (int n = A->np; n < 1000; n++) {
        snprintf(id, 64, "%s_k%d", A->id, n);
        if (isnan(kAnMs(A, id))) break;
    }
    snprintf(A->pid[A->np], 64, "%s", id);
    A->pms[A->np] = ms;
    KSK[0] = KSK[1];
    KSK[1] = A->np++;
    KSELM = -1;
}

/* 새 무브먼트 / 종류를 바꿀 때: 시작 = 그 앞 (없으면 쉼 자리) · 끝 = 시작 (움직임 없음) */
static void kTrInit(KAn *A, KTr *T) {
    int i = kPartN(T->part);
    double t1 = fmin(kAnMs(A, T->p1), kAnMs(A, T->p2)), r[15] = {0};
    if (i >= 0) nodeVals(&ND[i], r);
    const double *base = T->ty == 1 ? r : T->ty == 3 ? r + 6 : r + 12;
    memcpy(T->a, base, sizeof T->a);
    if (T->ty == 4) {
        T->a[0] = T->a[1] = T->a[2] = 0;
        if (i >= 0) memcpy(T->a, ND[i].cm, sizeof T->a);
    }
    double v[3];
    KTr keep = *T;
    T->ty = -1;
    if (kTrVal(A, keep.part, keep.ty, t1 - 1e-6, v)) memcpy(keep.a, v, sizeof v);
    *T = keep;
    memcpy(T->b, T->a, sizeof T->b);
    if (T->ty == 2) {
        if (!T->axis[0]) snprintf(T->axis, 64, "X");
        T->ang = 0;
        for (int k = 0; k < A->nt; k++) {
            KTr *o = &A->tr[k];
            if (o == T || o->ty != 2 || strcmp(o->part, T->part) || strcmp(o->axis, T->axis)) continue;
            double e = fmax(kAnMs(A, o->p1), kAnMs(A, o->p2));
            if (e <= t1 + 1e-6) T->ang = o->ang;
        }
    }
}

static void kAddMove(void) {
    KAn *A = kCurA();
    if (!A || KSK[0] < 0 || KSK[1] < 0 || KSK[0] == KSK[1]) {
        H->status(T(L"M_NEEDKEYS"));
        return;
    }
    if (SELN < 0 || SELN >= NN) {
        H->status(T(L"M_NEEDPART"));
        return;
    }
    if (A->nt >= 64) {
        H->status(T(L"M_ANFULL"));
        return;
    }
    int a = KSK[0], b = KSK[1];
    if (A->pms[a] > A->pms[b]) {
        int s = a;
        a = b;
        b = s;
    }
    KTr *T = &A->tr[A->nt];
    memset(T, 0, sizeof *T);
    if (!strcmp(ND[SELN].id, A->owner)) snprintf(T->part, 96, "%s", A->owner);
    else snprintf(T->part, 96, "%s.%s", A->owner, ND[SELN].id);
    snprintf(T->p1, 64, "%s", A->pid[a]);
    snprintf(T->p2, 64, "%s", A->pid[b]);
    T->ty = GTOOL == 0 ? 1 : GTOOL == 1 ? 3 : GTOOL == 2 ? 2 : 4;
    T->ease = 0;
    kTrInit(A, T);
    KSELM = A->nt++;
    KTIME = A->pms[b];
}

static void kDelSel(void) {
    KAn *A = kCurA();
    if (!A) return;
    if (KSELM >= 0 && KSELM < A->nt) {
        memmove(&A->tr[KSELM], &A->tr[KSELM + 1], sizeof(KTr) * (A->nt - KSELM - 1));
        A->nt--;
        KSELM = -1;
        return;
    }
    for (int s = 1; s >= 0; s--) {
        int k = KSK[s];
        if (k < 0 || k >= A->np) continue;
        char id[64];
        snprintf(id, 64, "%s", A->pid[k]);
        for (int t = 0; t < A->nt; t++)
            if (!strcmp(A->tr[t].p1, id) || !strcmp(A->tr[t].p2, id)) {
                memmove(&A->tr[t], &A->tr[t + 1], sizeof(KTr) * (A->nt - t - 1));
                A->nt--;
                t--;
            }
        memmove(A->pid[k], A->pid[k + 1], sizeof A->pid[0] * (A->np - k - 1));
        memmove(&A->pms[k], &A->pms[k + 1], sizeof(double) * (A->np - k - 1));
        A->np--;
        if (KSK[0] > k) KSK[0]--;
    }
    kSelClear();
}

/* 무브먼트를 고른 채 그 노드를 손잡이 · 칸으로 고치면 → 그 무브먼트의 끝값 (노드 자체는 그대로) */
static int kMvEdit(const double *v) {
    KAn *A = kCurA();
    if (!A || KSELM < 0 || KSELM >= A->nt || !PAN[P_ANIM] || SELN < 0 || SELN >= NN) return 0;
    KTr *M = &A->tr[KSELM];
    if (kPartN(M->part) != SELN) return 0;
    if (!MVON) {
        MVB = *M;
        nodeVals(&ND[SELN], MVR);
    }
    double d[15];
    for (int q = 0; q < 15; q++) d[q] = v[q] - MVR[q];
    if (M->ty == 2) {
        int k = !_stricmp(M->axis, "X")   ? 0
                : !_stricmp(M->axis, "Y") ? 1
                : !_stricmp(M->axis, "Z") ? 2
                                          : (fabs(d[3]) >= fabs(d[4]) && fabs(d[3]) >= fabs(d[5]) ? 0
                                             : fabs(d[4]) >= fabs(d[5])                           ? 1
                                                                                                  : 2);
        M->ang = round((MVB.ang + d[3 + k]) * 10) / 10;
    } else {
        int o = M->ty == 1 ? 0 : M->ty == 3 ? 6 : 12;
        for (int q = 0; q < 3; q++) M->b[q] = round((MVB.b[q] + d[o + q]) * 1000) / 1000;
    }
    InvalidateRect(PREV, NULL, FALSE);
    return 1;
}

static double kMvGet(const KTr *M, int f) { return M->ty == 2 ? M->ang : M->b[f - 2]; }

static void kMvSet(KTr *M, int f, double x) {
    if (M->ty == 2) M->ang = round(x * 10) / 10;
    else M->b[f - 2] = round(x * 1000) / 1000;
}

static void drawAnim(HDC dc, int W, int H_) { /* 아래 애니메이팅 칸 — 오브젝트 → 애니메이션 → 타임라인 (로그 자리) */
    int AH = kAnimH(H_);
    if (!AH) return;
    int x0 = SW_() + S(6), x1 = W - S(6), y0 = H_ - AH - S(4), y1 = H_ - S(4), wl = S(150), rh = S(20), hh = S(22);
    glass(dc, x0, y0, x1, y1, H->color(JDH_C_PANEL), 215);
    addHit(x0, y0, x1, y1, K_PANEL, 0);
    HGDIOBJ of = SelectObject(dc, FS);
    /* 왼쪽: 오브젝트 (애니메이션을 받은 것) · 그 애니메이션 · 「+」 = 새 애니메이션 */
    const char *own[16];
    int no = 0;
    for (int i = 0; i < NKAN; i++) {
        int f = 0;
        for (int j = 0; j < no; j++)
            if (!strcmp(own[j], KAN_[i].owner)) f = 1;
        if (!f && no < 16) own[no++] = KAN_[i].owner;
    }
    if (KSELA >= 0 && KSELA < NKAN)
        for (int j = 0; j < no; j++)
            if (!strcmp(own[j], KAN_[KSELA].owner)) KSELO = j;
    if (KSELO < 0 || KSELO >= no) KSELO = 0;
    int t = y0 + S(2);
    txt(dc, T(L"AN_OBJS"), x0 + S(8), t, x0 + wl, t + hh, H->color(JDH_C_DIM), 0);
    t += hh;
    for (int j = 0; j < no && t + rh < y1; j++, t += rh) {
        if (j == KSELO) glass(dc, x0 + S(2), t, x0 + wl - S(2), t + rh, H->color(JDH_C_ACCENT), 110);
        else if (isHov(K_AOBJ, j)) glass(dc, x0 + S(2), t, x0 + wl - S(2), t + rh, H->color(JDH_C_TEXT), 25);
        wchar_t w[64];
        MultiByteToWideChar(CP_UTF8, 0, own[j], -1, w, 64);
        w[63] = 0;
        txt(dc, w, x0 + S(10), t, x0 + wl - S(4), t + rh, H->color(JDH_C_TEXT), 0);
        addHit(x0, t, x0 + wl, t + rh, K_AOBJ, j);
    }
    t += S(4);
    txt(dc, T(L"AN_ANIMS"), x0 + S(8), t, x0 + wl, t + hh, H->color(JDH_C_DIM), 0);
    chip(dc, x0 + wl - S(28), t + S(2), x0 + wl - S(6), t + hh - S(2), L"+", 0, isHov(K_ANBTN, 3), K_ANBTN, 3);
    t += hh;
    if (KSELA >= 0 && KSELA < NKAN && no && strcmp(KAN_[KSELA].owner, own[KSELO])) KSELA = -1;
    /* 고른 애니메이션이 보이게 */
    int skip = 0;
    {
        int rows = (y1 - t) / rh, pos = -1, k = 0;
        for (int i = 0; i < NKAN; i++) {
            if (strcmp(KAN_[i].owner, own[KSELO])) continue;
            if (i == KSELA) pos = k;
            k++;
        }
        if (rows > 0 && pos >= rows) skip = pos - rows + 1;
    }
    for (int i = 0; i < NKAN && t + rh <= y1; i++) {
        if (strcmp(KAN_[i].owner, own[KSELO])) continue;
        if (KSELA < 0) KSELA = i;
        if (skip > 0) {
            skip--;
            continue;
        }
        if (i == KSELA) glass(dc, x0 + S(2), t, x0 + wl - S(2), t + rh, H->color(JDH_C_ACCENT), 110);
        else if (isHov(K_ANIM, i)) glass(dc, x0 + S(2), t, x0 + wl - S(2), t + rh, H->color(JDH_C_TEXT), 25);
        wchar_t w[96];
        _snwprintf(w, 96, L"%hs  ·  %g ms", KAN_[i].id, kAnMax(&KAN_[i]));
        w[95] = 0;
        txt(dc, w, x0 + S(10), t, x0 + wl - S(4), t + rh, H->color(JDH_C_TEXT), 0);
        addHit(x0, t, x0 + wl, t + rh, K_ANIM, i);
        t += rh;
    }
    {
        HPEN sp = CreatePen(PS_SOLID, 1, mix(H->color(JDH_C_PANEL), H->color(JDH_C_TEXT), 50));
        HGDIOBJ o2 = SelectObject(dc, sp);
        MoveToEx(dc, x0 + wl, y0 + S(6), NULL);
        LineTo(dc, x0 + wl, y1 - S(6));
        SelectObject(dc, o2);
        DeleteObject(sp);
    }
    int lx = x0 + wl + S(8);
    if (KSELA < 0 || KSELA >= NKAN) {
        RECT q = {lx, y0 + S(8), x1 - S(10), y1 - S(6)};
        SetTextColor(dc, H->color(JDH_C_DIM));
        DrawTextW(dc, T(L"AN_NONE"), -1, &q, DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, of);
        return;
    }
    /* 오른쪽 위: ▶ · 시각 · 「키프레임」 「무브먼트」 「지우기」 */
    KAn *A = &KAN_[KSELA];
    double mx = kSpan(A);
    if (KTIME > mx) KTIME = mx;
    for (int s = 0; s < 2; s++)
        if (KSK[s] >= A->np) KSK[s] = -1;
    if (KSELM >= A->nt) KSELM = -1;
    int nw = S(100);
    KTX0 = lx + nw;
    KTX1 = x1 - S(14);
    int ty = y0 + S(4);
    chip(dc, lx, ty, lx + S(30), ty + S(22), KPLAY ? L"❚❚" : L"▶", KPLAY, isHov(K_PLAY, 0), K_PLAY, 0);
    {
        static const wchar_t *BK_[3] = {L"AN_KEY", L"AN_MOVE", L"AN_DEL"};
        int r = x1 - S(8);
        for (int i = 2; i >= 0; i--) {
            const wchar_t *s = T(BK_[i]);
            SIZE z;
            GetTextExtentPoint32W(dc, s, (int)wcslen(s), &z);
            int l = r - z.cx - S(14);
            chip(dc, l, ty, r, ty + S(22), s, 0, isHov(K_ANBTN, i), K_ANBTN, i);
            r = l - S(4);
        }
        wchar_t tl[96];
        _snwprintf(tl, 96, T(L"AN_TIME"), A->id, KTIME, kAnMax(A));
        tl[95] = 0;
        txt(dc, tl, lx + S(38), ty, r - S(4), ty + S(22), H->color(JDH_C_TEXT), 0);
    }
    /* 둘째 줄: 고른 무브먼트의 값 (종류 · 축 · 값 · 이징) — 없으면 도움말 */
    int my = ty + S(26);
    if (KSELM >= 0) {
        KTr *M = &A->tr[KSELM];
        static const wchar_t *TY[5] = {L"", L"MV_POS", L"MV_ROT", L"MV_SCL", L"MV_PIV"};
        int c = lx, ch = S(20);
        const char *d = strchr(M->part, '.');
        wchar_t w[96];
        _snwprintf(w, 96, L"%hs  %hs → %hs", d ? d + 1 : M->part, M->p1, M->p2);
        w[95] = 0;
        txt(dc, w, c, my, c + S(180), my + ch, RGB(255, 209, 102), 0);
        c += S(184);
        chip(dc, c, my, c + S(56), my + ch, T(TY[M->ty < 1 || M->ty > 4 ? 2 : M->ty]), 0, isHov(K_MVF, 0), K_MVF, 0);
        c += S(60);
        if (M->ty == 2) {
            wchar_t ax[64];
            MultiByteToWideChar(CP_UTF8, 0, M->axis, -1, ax, 64);
            ax[63] = 0;
            txt(dc, T(L"MV_AXIS"), c, my, c + S(24), my + ch, H->color(JDH_C_DIM), 0);
            c += S(24);
            chip(dc, c, my, c + S(56), my + ch, ax, 0, isHov(K_MVF, 1), K_MVF, 1);
            c += S(60);
            wchar_t v[32];
            _snwprintf(v, 32, L"%g°", M->ang);
            v[31] = 0;
            chip(dc, c, my, c + S(56), my + ch, v, 0, isHov(K_MVF, 2) || MSCR == 2, K_MVF, 2);
            c += S(60);
        } else {
            txt(dc, T(L"MV_END"), c, my, c + S(24), my + ch, H->color(JDH_C_DIM), 0);
            c += S(24);
            for (int q = 0; q < 3; q++) {
                wchar_t v[32];
                _snwprintf(v, 32, L"%g", round(M->b[q] * 1e4) / 1e4);
                v[31] = 0;
                chip(dc, c, my, c + S(52), my + ch, v, 0, isHov(K_MVF, 2 + q) || MSCR == 2 + q, K_MVF, 2 + q);
                RECT ab = {c, my + S(3), c + S(2), my + ch - S(3)};
                HBRUSH br = CreateSolidBrush(q == 0   ? RGB(235, 90, 90)
                                             : q == 1 ? RGB(106, 196, 96)
                                                      : RGB(90, 140, 240));
                FillRect(dc, &ab, br);
                DeleteObject(br);
                c += S(55);
            }
        }
        txt(dc, T(L"MV_EASE"), c + S(4), my, c + S(40), my + ch, H->color(JDH_C_DIM), 0);
        c += S(40);
        {
            wchar_t v[8];
            _snwprintf(v, 8, L"%d", M->ease);
            chip(dc, c, my, c + S(30), my + ch, v, 0, isHov(K_MVF, 5), K_MVF, 5);
        }
    } else txt(dc, T(L"AN_HINT"), lx, my, x1 - S(10), my + S(20), H->color(JDH_C_DIM), 0);
    int ry = my + S(26), rb = y1 - S(8);
#define TX(ms) (KTX0 + (int)((KTX1 - KTX0) * (ms) / mx))
    /* 슬라이더 (눈금 줄 · 빈 곳) = 그 시각 모델 — 키프레임 · 무브먼트는 그 위에 */
    addHit(KTX0 - S(4), ry, KTX1 + S(4), rb, K_TL, 0);
    { /* 눈금 (슬라이더 줄) */
        RECT sb = {KTX0, ry, KTX1, ry + S(14)};
        HBRUSH b2 = CreateSolidBrush(mix(H->color(JDH_C_PANEL), H->color(JDH_C_TEXT), 18));
        FillRect(dc, &sb, b2);
        DeleteObject(b2);
        HPEN gp = CreatePen(PS_SOLID, 1, mix(H->color(JDH_C_PANEL), H->color(JDH_C_TEXT), 40));
        HGDIOBJ o2 = SelectObject(dc, gp);
        double st = 100;
        while ((KTX1 - KTX0) * st / mx < S(46)) st *= st == 100 || st == 1000 ? 2.5 : 2;
        for (double m = 0; m <= mx + 1e-9; m += st) {
            int X = TX(m);
            MoveToEx(dc, X, ry, NULL);
            LineTo(dc, X, rb);
            wchar_t s[24];
            _snwprintf(s, 24, L"%g", m);
            s[23] = 0;
            txt(dc, s, X + S(2), ry, X + S(60), ry + S(14), H->color(JDH_C_DIM), 0);
        }
        SelectObject(dc, o2);
        DeleteObject(gp);
    }
    int py = ry + S(22); /* 키프레임 (◆ · 고른 것 = 흰 테두리 · 끌기 = 시각 옮기기 · 누르기 = 고르기) */
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op = SelectObject(dc, GetStockObject(NULL_PEN));
    for (int i = 0; i < A->np; i++) {
        int X = TX(A->pms[i]), d = S(6), sel = i == KSK[0] || i == KSK[1];
        POINT q[4] = {{X, py - d}, {X + d, py}, {X, py + d}, {X - d, py}};
        if (sel) {
            POINT o[4] = {{X, py - d - S(2)}, {X + d + S(2), py}, {X, py + d + S(2)}, {X - d - S(2), py}};
            SetDCBrushColor(dc, RGB(255, 255, 255));
            Polygon(dc, o, 4);
        }
        SetDCBrushColor(dc, isHov(K_KEY, i) ? RGB(255, 230, 150) : RGB(255, 209, 102));
        Polygon(dc, q, 4);
        addHit(X - d - S(2), py - d - S(2), X + d + S(3), py + d + S(3), K_KEY, i);
        wchar_t w[64];
        const char *nm = strrchr(A->pid[i], '_') && !strncmp(A->pid[i], A->id, strlen(A->id))
                             ? strrchr(A->pid[i], '_') + 1
                             : A->pid[i];
        MultiByteToWideChar(CP_UTF8, 0, nm, -1, w, 64);
        w[63] = 0;
        txt(dc, w, X + d + S(2), py - S(8), X + S(70), py + S(8), RGB(255, 209, 102), 0);
    }
    /* 파트마다 줄 · 무브먼트 막대 (1 위치 빨강 · 2 회전 파랑 · 3 크기 초록 · 4 피벗 노랑 · 누르기 = 고르기) */
    const char *parts[48];
    int np = 0;
    for (int i = 0; i < A->nt && np < 48; i++) {
        int f = 0;
        for (int j = 0; j < np; j++)
            if (!strcmp(parts[j], A->tr[i].part)) f = 1;
        if (!f) parts[np++] = A->tr[i].part;
    }
    static const COLORREF TC[5] = {0, RGB(235, 90, 90), RGB(90, 140, 240), RGB(106, 196, 96), RGB(240, 200, 80)};
    int prh = S(18), y = py + S(14);
    for (int k = 0; k < np && y + prh <= rb; k++, y += prh) {
        const char *d = strchr(parts[k], '.');
        wchar_t w[96];
        MultiByteToWideChar(CP_UTF8, 0, d ? d + 1 : parts[k], -1, w, 96);
        w[95] = 0;
        SelectObject(dc, op);
        txt(dc, w, lx, y, KTX0 - S(6), y + prh, H->color(JDH_C_TEXT), 0);
        SelectObject(dc, GetStockObject(NULL_PEN));
        for (int i = 0; i < A->nt; i++) {
            KTr *Tr = &A->tr[i];
            if (strcmp(Tr->part, parts[k])) continue;
            double a = kAnMs(A, Tr->p1), b = kAnMs(A, Tr->p2);
            if (isnan(a) || isnan(b)) continue;
            if (a > b) {
                double s = a;
                a = b;
                b = s;
            }
            int l = TX(a), r = TX(b);
            if (r - l < S(4)) r = l + S(4);
            int lane = Tr->ty - 1, bh = (prh - S(4)) / 4;
            RECT q = {l, y + S(2) + lane * bh, r, y + S(2) + (lane + 1) * bh};
            if (i == KSELM) {
                RECT o = {q.left - S(2), q.top - S(2), q.right + S(2), q.bottom + S(2)};
                SetDCBrushColor(dc, RGB(255, 255, 255));
                FillRect(dc, &o, (HBRUSH)GetStockObject(DC_BRUSH));
            }
            SetDCBrushColor(dc, TC[Tr->ty < 1 || Tr->ty > 4 ? 1 : Tr->ty]);
            FillRect(dc, &q, (HBRUSH)GetStockObject(DC_BRUSH));
            addHit(l, y, r, y + prh, K_MVBAR, i);
        }
    }
    SelectObject(dc, ob);
    SelectObject(dc, op);
    { /* 재생 머리 (슬라이더 손잡이) */
        int X = TX(KTIME);
        HPEN hp = CreatePen(PS_SOLID, S(2), RGB(255, 255, 255));
        HGDIOBJ o2 = SelectObject(dc, hp);
        MoveToEx(dc, X, ry, NULL);
        LineTo(dc, X, rb);
        SelectObject(dc, o2);
        DeleteObject(hp);
        POINT q[3] = {{X - S(6), ry}, {X + S(6), ry}, {X, ry + S(9)}};
        HGDIOBJ o3 = SelectObject(dc, GetStockObject(WHITE_BRUSH));
        Polygon(dc, q, 3);
        SelectObject(dc, o3);
    }
#undef TX
    SelectObject(dc, of);
}

static void kScrub(int x) {
    KAn *A = kCurA();
    if (!A || KTX1 <= KTX0) return;
    double mx = kSpan(A);
    double t = (double)(x - KTX0) / (KTX1 - KTX0) * mx;
    KTIME = round(fmin(mx, fmax(0, t)));
    InvalidateRect(PREV, NULL, FALSE);
}

static void kTick(void) { /* 재생 (16 ms 타이머) — 끝에 닿으면 처음부터 */
    if (!KPLAY || KSELA < 0 || KSELA >= NKAN) return;
    DWORD now = GetTickCount();
    double dt = KLAST ? (double)(now - KLAST) : 16;
    KLAST = now;
    double mx = kAnMax(&KAN_[KSELA]);
    if (mx <= 0) mx = 1000;
    KTIME += dt;
    if (KTIME > mx) KTIME = 0;
    InvalidateRect(PREV, NULL, FALSE);
}

static void drawModal(HDC dc, int W, int H_) { /* G / R / S 중 = 축 선 + 아래 줄 · F1 = 단축키 표 */
    HGDIOBJ of = SelectObject(dc, FS);
    if (MOD && SELN >= 0 && SELN < NN) {
        if (MAXS >= 0) {
            static const COLORREF AC[3] = {RGB(255, 80, 80), RGB(110, 220, 90), RGB(80, 140, 255)};
            double c[3], q[3], z;
            POINT pc, pb;
            memcpy(c, ND[SELN].p, sizeof c);
            memcpy(q, c, sizeof q);
            q[MAXS] += DIM2 ? 50 / fmax(K2, 1e-9) : MZ * 0.05;
            if (proj(c, &pc, &z) && proj(q, &pb, &z)) {
                double dx = pb.x - pc.x, dy = pb.y - pc.y, l = hypot(dx, dy);
                if (l > 0.5) {
                    dx /= l;
                    dy /= l;
                    HPEN pn = CreatePen(PS_SOLID, S(1) > 1 ? S(1) : 1, AC[MAXS]);
                    HGDIOBJ op = SelectObject(dc, pn);
                    MoveToEx(dc, (int)(pc.x - dx * 4000), (int)(pc.y - dy * 4000), NULL);
                    LineTo(dc, (int)(pc.x + dx * 4000), (int)(pc.y + dy * 4000));
                    SelectObject(dc, op);
                    DeleteObject(pn);
                }
            }
        }
        wchar_t ax[8] = L"";
        if (MAXS >= 0) _snwprintf(ax, 8, L" %lc", L'X' + MAXS);
        wchar_t m[300];
        _snwprintf(m, 300, T(L"MODAL"),
                   MOD == 'G'   ? T(L"MD_G")
                   : MOD == 'R' ? T(L"MD_R")
                                : T(L"MD_S"),
                   ax, MNUM[0] ? MNUM : L"—");
        m[299] = 0;
        glass(dc, SW_() + S(4), H_ - S(28), W - S(4), H_ - S(2), H->color(JDH_C_PANEL), 215);
        txt(dc, m, SW_() + S(10), H_ - S(28), W - S(8), H_ - S(2), H->color(JDH_C_TEXT), 0);
    }
    if (KHELP) {
        const wchar_t *t = T(L"KEYS");
        RECT q = {0, 0, W - SW_() - S(40), 0};
        DrawTextW(dc, t, -1, &q, DT_CALCRECT | DT_WORDBREAK | DT_EXPANDTABS);
        int w = q.right + S(24), h = q.bottom + S(20), x = SW_() + (W - SW_() - w) / 2, y = (H_ - h) / 2;
        if (x < SW_() + S(4)) x = SW_() + S(4);
        if (y < S(4)) y = S(4);
        glass(dc, x, y, x + w, y + h, H->color(JDH_C_PANEL), 235);
        RECT d = {x + S(12), y + S(10), x + w - S(12), y + h - S(10)};
        SetTextColor(dc, H->color(JDH_C_TEXT));
        SetBkMode(dc, TRANSPARENT);
        DrawTextW(dc, t, -1, &d, DT_WORDBREAK | DT_EXPANDTABS);
    }
    SelectObject(dc, of);
}

static void paintPrev(HWND h, HDC dc) {
    RECT r;
    GetClientRect(h, &r);
    HBRUSH bg = CreateSolidBrush(H->color(JDH_C_DEEP));
    FillRect(dc, &r, bg);
    DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, FN);
    NH = 0;
    static Node *BK;
    static int capBK;
    int posed = 0; /* 애니메이팅 칸: 그 시각 자세로 그림 (그린 뒤 되돌림) */
    if (PAN[P_ANIM] && KSELA >= 0 && KSELA < NKAN && NN) {
        if (capBK < NN) {
            capBK = NN;
            BK = realloc(BK, sizeof(Node) * capBK);
        }
        memcpy(BK, ND, sizeof(Node) * NN);
        kPose(&KAN_[KSELA], KTIME);
        posed = 1;
    }
    int AH = kAnimH(r.bottom), HB = r.bottom - AH;
    if (!NN && !NKPT) {
        SetTextColor(dc, H->color(JDH_C_DIM));
        RECT t = {SW_() + S(16), S(16), r.right - S(12), r.bottom};
        DrawTextW(dc, T(DIM2 ? L"EMPTY2" : L"EMPTY"), -1, &t, DT_WORDBREAK);
    } else {
        buildTris(r.right, r.bottom);
        if (DIM2) { /* 2D 격자 (칸 = 화면 40 픽셀 이상이 되는 1 · 2 · 5 × 10^n) · 원점 축 */
            double st = 1e9;
            {
                static const double M[3] = {1, 2, 5};
                for (int e = -3; e < 9 && st > 1e8; e++)
                    for (int m = 0; m < 3; m++) {
                        double c = M[m] * pow(10, e);
                        if (c * K2 >= S(40)) {
                            st = c;
                            break;
                        }
                    }
            }
            HPEN g1 = CreatePen(PS_SOLID, 1, mix(H->color(JDH_C_DEEP), H->color(JDH_C_TEXT), 22)),
                 g2_ = CreatePen(PS_SOLID, 1, mix(H->color(JDH_C_DEEP), H->color(JDH_C_TEXT), 70));
            HGDIOBJ op = SelectObject(dc, g1);
            double x0 = CEN[0] - r.right / 2.0 / K2, x1 = CEN[0] + r.right / 2.0 / K2,
                   y0 = CEN[1] - r.bottom / 2.0 / K2, y1 = CEN[1] + r.bottom / 2.0 / K2;
            for (double gx = floor(x0 / st) * st; gx <= x1; gx += st) {
                int X = (int)floor(r.right / 2.0 + (gx - CEN[0]) * K2 + .5);
                SelectObject(dc, fabs(gx) < st / 2 ? g2_ : g1);
                MoveToEx(dc, X, 0, NULL);
                LineTo(dc, X, r.bottom);
            }
            for (double gy = floor(y0 / st) * st; gy <= y1; gy += st) {
                int Y = (int)floor(r.bottom / 2.0 - (gy - CEN[1]) * K2 + .5);
                SelectObject(dc, fabs(gy) < st / 2 ? g2_ : g1);
                MoveToEx(dc, 0, Y, NULL);
                LineTo(dc, r.right, Y);
            }
            SelectObject(dc, op);
            DeleteObject(g1);
            DeleteObject(g2_);
            wchar_t sl[40];
            _snwprintf(sl, 40, L"%g", st);
            sl[39] = 0;
            HGDIOBJ of2 = SelectObject(dc, FS);
            txt(dc, sl, SW_() + S(8), r.bottom - S(44), r.right, r.bottom - S(26), H->color(JDH_C_DIM), 0);
            SelectObject(dc, of2);
        }
        HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op = SelectObject(dc, GetStockObject(DC_PEN));
        HBRUSH hat = CreateHatchBrush(HS_DIAGCROSS, RGB(255, 255, 255));
        for (int i = 0; i < NT; i++) {
            /* 콜라이더 보기: 모델은 선만 (반투명처럼) */
            if (COLV) {
                SetDCPenColor(dc, TB[i].c);
                SelectObject(dc, GetStockObject(NULL_BRUSH));
                Polygon(dc, TB[i].p, 3);
                SelectObject(dc, GetStockObject(DC_BRUSH));
                continue;
            }
            SetDCBrushColor(dc, TB[i].c);
            SetDCPenColor(dc, TB[i].sel ? RGB(255, 159, 67) : TB[i].c);
            Polygon(dc, TB[i].p, 3);
            /* 텍스쳐 면 = 빗금 (그림은 실행기에서) */
            if (TB[i].tex) {
                SelectObject(dc, hat);
                SetDCPenColor(dc, TB[i].c);
                Polygon(dc, TB[i].p, 3);
                SelectObject(dc, GetStockObject(DC_BRUSH));
            }
        }
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(hat);
        if (COLV) colliders(dc);
        kDrawRoutes(dc);
        kDrawBones(dc);
        pivotMark(dc);
        gzDraw(dc);
    }
    SelectObject(dc, FS);
    if (SRC[0]) txt(dc, SRC, SW_() + S(8), S(36), r.right - S(8), S(52), H->color(JDH_C_DIM), DT_RIGHT);
    if (NN && !AH && !(PAN[P_PROP] && SELN >= 0))
        txt(dc, T(L"HINT"), SW_() + S(8), r.bottom - S(22), r.right - S(8), r.bottom - S(4), H->color(JDH_C_DIM), 0);
    SelectObject(dc, FN);
    drawTree(dc, r.right, HB);
    drawProp(dc, r.right, HB);
    drawKef(dc, r.right, HB);
    drawAnim(dc, r.right, r.bottom);
    drawStrip(dc, r.bottom);
    drawTools(dc, r.right);
    drawFly(dc);
    drawTip(dc);
    drawModal(dc, r.right, r.bottom);
    SelectObject(dc, of);
    if (posed) memcpy(ND, BK, sizeof(Node) * NN);
}
