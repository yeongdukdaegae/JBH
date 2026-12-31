/* ml_panel.h — 목록과 속성 칸 그리기
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void drawTip(HDC dc) { /* 아이콘 위에 마우스 → 이름 */
    if (HOV < 0 || HOV >= NH || (HT[HOV].k != K_STRIP && HT[HOV].k != K_FULL)) return;
    const wchar_t *s = HT[HOV].k == K_FULL ? T(L"TIP_FULL") : T(PKEY[HT[HOV].a]);
    if (HT[HOV].k == K_STRIP && HT[HOV].a >= P_ADD && HT[HOV].a <= P_VIEW && PAN[HT[HOV].a]) return;
    SIZE z;
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &z);
    RECT *r = &HT[HOV].r;
    int l = r->right + S(4), t = (r->top + r->bottom) / 2 - S(11);
    glass(dc, l, t, l + z.cx + S(14), t + S(22), H->color(JDH_C_PANEL2), 235);
    txt(dc, s, l + S(7), t, l + z.cx + S(10), t + S(22), H->color(JDH_C_TEXT), 0);
}

static void drawAddMenu(HDC dc) { /* 만들기 (3D): 기본 · 건축 · 곡면 · 다듬기 — 두 줄씩 */
    static const int SEC[4][13] = {{A_CUBE, A_BALL, A_PLANE, A_POLY, A_SH0, A_SH0 + 1, A_SH0 + 2, A_SH0 + 3, A_SH0 + 4,
                                    A_SH0 + 5, A_SH0 + 6, A_SH0 + 7, -1},
                                   {A_SH0 + 8, A_SH0 + 9, A_SH0 + 10, A_SH0 + 11, -1},
                                   {A_LATHE, A_BLOB, A_SURF, -1},
                                   {A_FLAT, A_SMOOTH, A_SUB1, A_SUB2, A_SUB3, A_CURVE, A_TOMESH, -1}};
    static const wchar_t *SK[4] = {L"SEC_BASIC", L"SEC_ARCH", L"SEC_CURVE", L"SEC_EDIT"};
    int w = S(224), x = SW_() + S(4), y = S(6) + P_ADD * S(32), ih = S(22), hh = S(20), cw = (w - S(12)) / 2,
        tot = S(4);
    for (int k = 0; k < 4; k++) {
        int c = 0;
        while (SEC[k][c] >= 0) c++;
        tot += hh + (c + 1) / 2 * (ih + S(2));
    }
    RECT wr;
    GetClientRect(PREV, &wr);
    if (y + tot > wr.bottom - S(4)) y = wr.bottom - S(4) - tot;
    if (y < S(4)) y = S(4);
    glass(dc, x, y, x + w, y + tot, H->color(JDH_C_PANEL), 230);
    addHit(x, y, x + w, y + tot, K_PANEL, 0);
    int t = y;
    for (int k = 0; k < 4; k++) {
        HGDIOBJ of = SelectObject(dc, FS);
        txt(dc, T(SK[k]), x + S(8), t, x + w, t + hh, H->color(JDH_C_DIM), 0);
        SelectObject(dc, of);
        t += hh;
        for (int c = 0; SEC[k][c] >= 0; c++) {
            int a = SEC[k][c], l = x + S(4) + (c & 1) * (cw + S(4)), tt = t + (c / 2) * (ih + S(2));
            const wchar_t *lb;
            static const wchar_t *AK[] = {L"ADD_CUBE", L"ADD_BALL", L"ADD_PLANE", L"ADD_POLY"};
            static const wchar_t *EK[] = {L"ADD_LATHE", L"ADD_BLOB", L"ADD_SURF", L"E_FLAT",  L"E_SMOOTH",
                                          L"E_SUB1",    L"E_SUB2",   L"E_SUB3",   L"E_TOMESH"};
            lb = a <= A_POLY        ? T(AK[a])
                 : a < A_SH0 + NSHK ? T(SHKEY[a - A_SH0])
                 : a == A_CURVE     ? T(L"E_CURVE")
                                    : T(EK[a - A_LATHE]);
            chip(dc, l, tt, l + cw, tt + ih, lb, 0, isHov(K_ACT, a), K_ACT, a);
        }
        {
            int c = 0;
            while (SEC[k][c] >= 0) c++;
            t += (c + 1) / 2 * (ih + S(2));
        }
    }
}

static void drawFly(HDC dc) { /* 만들기 · 코드 · 보기 목록 */
    int p = PAN[P_ADD] ? P_ADD : PAN[P_CODE] ? P_CODE : PAN[P_VIEW] ? P_VIEW : -1;
    if (p < 0) return;
    if (p == P_ADD && !DIM2) {
        drawAddMenu(dc);
        return;
    }
    static const int AC[3][4] = {{A_CUBE, A_BALL, A_PLANE, A_POLY},
                                 {A_COPY, A_PASTE, A_OPEN, A_SAVE},
                                 {A_ALL, A_ONE, A_COL, A_PCD}},
                     AC2[4] = {A_CUBE, A_BALL, A_POLY, -1};
    static const wchar_t *AK[] = {L"ADD_CUBE", L"ADD_BALL", L"ADD_PLANE", L"ADD_POLY", L"GROUP", L"UNGROUP", L"DEL",
                                  L"COPY",     L"PASTE",    L"OPEN",      L"SAVE",     L"ALL",   L"ONE",     L"COL"},
                         *AK2[] = {L"ADD_RECT", L"ADD_CIRC", L"", L"ADD_PLG"};
    const int *ac = DIM2 && p == P_ADD ? AC2 : AC[p - P_ADD];
    int n = ac[3] < 0 || (ac[3] == A_PCD && !DIM2) ? 3 : 4, /* 페이지 좌표는 2D 만 */ w = S(112), x = SW_() + S(4),
        y = S(6) + p * S(32), ih = S(24);
    glass(dc, x, y, x + w, y + S(22) + n * (ih + S(2)) + S(4), H->color(JDH_C_PANEL), 225);
    addHit(x, y, x + w, y + S(22) + n * (ih + S(2)) + S(4), K_PANEL, 0);
    HGDIOBJ of = SelectObject(dc, FS);
    txt(dc, T(PKEY[p]), x + S(8), y, x + w, y + S(22), H->color(JDH_C_DIM), 0);
    SelectObject(dc, of);
    for (int i = 0; i < n; i++) {
        int a = ac[i],
            on = (a == A_ALL && !ONLY) || (a == A_ONE && ONLY) || (a == A_COL && COLV) || (a == A_PCD && PCDV);
        int t = y + S(22) + i * (ih + S(2));
        chip(dc, x + S(4), t, x + w - S(4), t + ih, a == A_PCD ? T(L"PCD") : T(DIM2 && a <= A_POLY ? AK2[a] : AK[a]),
             on, isHov(K_ACT, a), K_ACT, a);
    }
}

static int TREEB, TREER; /* 노드 패널 아래 끝 (속성 패널이 겹치지 않게) */

static void drawTree(HDC dc, int W, int H_) {
    TREEB = TREER = 0;
    if (!PAN[P_TREE] || !NN) return;
    int x = SW_() + S(6), w = W - x - S(6);
    if (w > S(250)) w = S(250);
    if (w < S(120)) return;
    /* 오른쪽 위 도구 메뉴와 겹치지 않게 (좁으면 메뉴가 아래로) */
    if (W - S(160) - x >= S(170) && x + w > W - S(160)) w = W - S(160) - x;
    TREER = x + w;
    int rh = S(20), hh = S(24), maxRows = (H_ * 45 / 100 - hh) / rh;
    if (maxRows < 2) maxRows = 2;
    int rows = NN < maxRows ? NN : maxRows;
    if (TSCR > NN - rows) TSCR = NN - rows;
    if (TSCR < 0) TSCR = 0;
    int y = S(6), b = y + hh + rows * rh + S(4);
    TREEB = b;
    glass(dc, x, y, x + w, b, H->color(JDH_C_PANEL), 205);
    addHit(x, y, x + w, b, K_TREEP, 0);
    HGDIOBJ of = SelectObject(dc, FS);
    txt(dc, T(L"N_TREE"), x + S(8), y, x + w, y + hh, H->color(JDH_C_DIM), 0);
    {
        static const int A[3] = {A_DEL, A_UNGROUP, A_GROUP};
        static const wchar_t *K[3] = {L"DEL", L"UNGROUP", L"GROUP"};
        int r = x + w - S(4);
        for (int i = 0; i < 3; i++) {
            SIZE z;
            GetTextExtentPoint32W(dc, T(K[i]), (int)wcslen(T(K[i])), &z);
            int l = r - z.cx - S(12);
            chip(dc, l, y + S(3), r, y + hh - S(3), T(K[i]), 0, isHov(K_ACT, A[i]), K_ACT, A[i]);
            r = l - S(3);
        }
    }
    tOrdBuild();
    for (int k = 0; k < rows; k++) {
        int i = TSCR + k < NTORD ? TORD[TSCR + k] : TSCR + k, t = y + hh + k * rh;
        Node *n = &ND[i];
        int bd = kBoneDepth(i), ind = x + S(6) + (depthOf(i) + bd) * S(12);
        /* 뼈 자식 = 하늘색 └ */
        if (bd) {
            HPEN bp = CreatePen(PS_SOLID, 1, RGB(120, 200, 255));
            HGDIOBJ o = SelectObject(dc, bp);
            MoveToEx(dc, ind - S(8), t, NULL);
            LineTo(dc, ind - S(8), t + rh / 2);
            LineTo(dc, ind - S(2), t + rh / 2);
            SelectObject(dc, o);
            DeleteObject(bp);
        }
        if (i == SELN) glass(dc, x + S(2), t, x + w - S(2), t + rh, H->color(JDH_C_ACCENT), 110);
        else if (isHov(K_ROW, i)) glass(dc, x + S(2), t, x + w - S(2), t + rh, H->color(JDH_C_TEXT), 25);
        RECT cb = {ind, t + S(5), ind + S(10), t + S(15)};
        HBRUSH fr = CreateSolidBrush(H->color(JDH_C_DIM));
        FrameRect(dc, &cb, fr);
        DeleteObject(fr);
        if (n->chk) {
            RECT in = {cb.left + S(2), cb.top + S(2), cb.right - S(2), cb.bottom - S(2)};
            HBRUSH ab = CreateSolidBrush(H->color(JDH_C_ACCENT));
            FillRect(dc, &in, ab);
            DeleteObject(ab);
        }
        addHit(ind - S(2), t, ind + S(13), t + rh, K_CHK, i);
        wchar_t id[64];
        MultiByteToWideChar(CP_UTF8, 0, n->id, -1, id, 64);
        id[63] = 0;
        SIZE z;
        GetTextExtentPoint32W(dc, id, (int)wcslen(id), &z);
        txt(dc, id, ind + S(16), t, x + w - S(4), t + rh,
            vis(i) || !inSel(i) ? H->color(JDH_C_TEXT) : H->color(JDH_C_DIM), 0);
        wchar_t kd[80];
        _snwprintf(kd, 80, L"%ls%ls%ls%ls", kindName(n),
                   n->body == 1   ? L" · ▢"
                   : n->body == 2 ? L" · ○"
                                  : L"",
                   bd ? L" · " : L"", bd ? T(L"KF_BONES") : L"");
        kd[79] = 0;
        txt(dc, kd, ind + S(22) + z.cx, t, x + w - S(4), t + rh, bd ? RGB(120, 200, 255) : H->color(JDH_C_DIM), 0);
        addHit(ind + S(13), t, x + w - S(2), t + rh, K_ROW, i);
    }
    if (NN > rows) {
        int th = (b - y - hh) * rows / NN, ty = y + hh + (b - y - hh - th) * TSCR / (NN - rows);
        glass(dc, x + w - S(4), ty, x + w - S(1), ty + th, H->color(JDH_C_DIM), 160);
    }
    SelectObject(dc, of);
}

static void valChip(HDC dc, int l, int t, int r, int b, int f, double v, COLORREF axis) {
    wchar_t s[40];
    if (fabs(v) < 1e-9) v = 0;
    _snwprintf(s, 40, L"%g", round(v * 1e4) / 1e4);
    s[39] = 0;
    chip(dc, l, t, r, b, s, 0, isHov(K_VAL, f) || SCRUB == f, K_VAL, f);
    if (axis) {
        RECT q = {l, t + S(3), l + S(2), b - S(3)};
        HBRUSH br = CreateSolidBrush(axis);
        FillRect(dc, &q, br);
        DeleteObject(br);
    }
}

/* 2D: id · 위치 x y · 돌림 · 크기 · 색 · 몸 (콜라이더) · 콜라이더 크기 · 무게 중심 · 꼭짓점 수 */
static void drawProp2(HDC dc, int W, int H_) {
    Node *n = &ND[SELN];
    int rows = 7 + (n->body ? 2 : 0) + (n->sides ? 1 : 0), rh = S(22);
    int x = SW_() + S(6), w = W - x - S(6);
    if (w > S(270)) w = S(270);
    if (w < S(150)) return;
    int ph = S(6) + rows * (rh + S(3)) + S(4), y = H_ - S(26) - ph;
    if (y < TREEB + S(6)) y = TREEB + S(6);
    glass(dc, x, y, x + w, y + ph, H->color(JDH_C_PANEL), 205);
    addHit(x, y, x + w, y + ph, K_PANEL, 0);
    HGDIOBJ of = SelectObject(dc, FS);
    int lw = S(58), cx = x + lw, cw = (x + w - S(6) - cx - 2 * S(3)) / 3, ry = y + S(6);
    static const COLORREF AX[2] = {RGB(230, 90, 90), RGB(110, 200, 110)};
#define LABEL(k) txt(dc, T(k), x + S(8), ry, cx - S(4), ry + rh, H->color(JDH_C_DIM), 0)
#define PAIR(k, f0) \
    do { \
        LABEL(k); \
        for (int a = 0; a < 2; a++) \
            valChip(dc, cx + a * (cw + S(3)), ry, cx + a * (cw + S(3)) + cw, ry + rh, (f0) + a, v[(f0) + a], AX[a]); \
        ry += rh + S(3); \
    } while (0)
    /* 페이지 좌표 = 정수 px */
    double v[15];
    nodeVals(n, v);
    if (pcdOn())
        for (int a = 0; a < 2; a++) v[a] = round(pcdTo(a, v[a]));
    {
        wchar_t id[64];
        MultiByteToWideChar(CP_UTF8, 0, n->id, -1, id, 64);
        id[63] = 0;
        LABEL(L"P_ID");
        chip(dc, cx, ry, cx + 2 * cw + S(3), ry + rh, id, 0, isHov(K_VAL, 20), K_VAL, 20);
        txt(dc, kindName(n), cx + 2 * (cw + S(3)) + S(4), ry, x + w - S(6), ry + rh, H->color(JDH_C_DIM), 0);
        ry += rh + S(3);
    }
    PAIR(pcdOn() ? L"P_PCD" : L"P_POS", 0);
    LABEL(L"P_ROT");
    valChip(dc, cx, ry, cx + cw, ry + rh, 5, v[5], RGB(90, 140, 240));
    ry += rh + S(3);
    PAIR(L"P_SCALE", 6);
    {
        LABEL(L"P_COLOR");
        wchar_t hx[16];
        MultiByteToWideChar(CP_UTF8, 0, n->color, -1, hx, 16);
        hx[15] = 0;
        RECT q = {cx, ry + S(2), cx + rh - S(4), ry + rh - S(2)};
        HBRUSH br = CreateSolidBrush(hexC(n->color, RGB(208, 208, 208)));
        FillRect(dc, &q, br);
        DeleteObject(br);
        HBRUSH fr = CreateSolidBrush(H->color(JDH_C_DIM));
        FrameRect(dc, &q, fr);
        DeleteObject(fr);
        addHit(q.left, q.top, q.right, q.bottom, K_VAL, 21);
        chip(dc, cx + rh, ry, cx + cw + S(3) + cw, ry + rh, hx, 0, isHov(K_VAL, 23), K_VAL, 23);
        ry += rh + S(3);
    }
    /* 레이어 · [ ] 키로 내리고 올림 */
    {
        LABEL(L"P_LAYER");
        wchar_t ly[16];
        _snwprintf(ly, 16, L"%d", n->layer);
        ly[15] = 0;
        chip(dc, cx, ry, cx + cw, ry + rh, ly, 0, isHov(K_VAL, 31), K_VAL, 31);
        chip(dc, cx + cw + S(3), ry, cx + cw + S(3) + rh, ry + rh, L"\u25BC", 0, isHov(K_VAL, 32), K_VAL, 32);
        chip(dc, cx + cw + S(6) + rh, ry, cx + cw + S(6) + 2 * rh, ry + rh, L"\u25B2", 0, isHov(K_VAL, 33), K_VAL, 33);
        ry += rh + S(3);
    }
    LABEL(L"P_BODY");
    chip(dc, cx, ry, cx + cw + S(3) + cw, ry + rh, T(n->body ? L"B_COL" : L"B_NONE"), 0, isHov(K_VAL, 25), K_VAL, 25);
    ry += rh + S(3);
    if (n->body) {
        PAIR(L"P_BSIZE", 9);
        PAIR(L"P_CM", 12);
    }
    if (n->sides) {
        LABEL(L"P_SIDES");
        wchar_t sd[16];
        _snwprintf(sd, 16, L"%d", n->sides);
        chip(dc, cx, ry, cx + cw, ry + rh, sd, 0, isHov(K_VAL, 24), K_VAL, 24);
    }
#undef PAIR
#undef LABEL
    SelectObject(dc, of);
}

static void drawProp(HDC dc, int W, int H_) {
    if (!PAN[P_PROP] || SELN < 0 || SELN >= NN) return;
    if (is2k(ND[SELN].kind)) {
        drawProp2(dc, W, H_);
        return;
    }
    Node *n = &ND[SELN];
    int grp = isGroup(SELN);
    int sm = smoothable(SELN),
        rows = 4 + (grp ? 0 : 2) + (!grp && n->body ? 2 : 0) + (n->sides ? 1 : 0) + (sm ? 1 : 0) +
               (!strcmp(n->kind, "shape") || hasPts(n) ? 1 : 0) + (hasPts(n) ? 1 : 0) + (n->ncv ? 1 : 0),
        rh = S(22);
    int x = SW_() + S(6), w = W - x - S(6);
    if (w > S(270)) w = S(270);
    if (w < S(150)) return;
    int ph = S(6) + rows * (rh + S(3)) + S(4), y = H_ - S(26) - ph;
    if (y < TREEB + S(6)) y = TREEB + S(6);
    glass(dc, x, y, x + w, y + ph, H->color(JDH_C_PANEL), 205);
    addHit(x, y, x + w, y + ph, K_PANEL, 0);
    HGDIOBJ of = SelectObject(dc, FS);
    int lw = S(58), cx = x + lw, cw = (x + w - S(6) - cx - 2 * S(3)) / 3, ry = y + S(6);
    static const COLORREF AX[3] = {RGB(230, 90, 90), RGB(110, 200, 110), RGB(90, 140, 240)};
#define LABEL(k) txt(dc, T(k), x + S(8), ry, cx - S(4), ry + rh, H->color(JDH_C_DIM), 0)
    {
        wchar_t id[64];
        MultiByteToWideChar(CP_UTF8, 0, n->id, -1, id, 64);
        id[63] = 0;
        LABEL(L"P_ID");
        chip(dc, cx, ry, cx + 2 * cw + S(3), ry + rh, id, 0, isHov(K_VAL, 20), K_VAL, 20);
        txt(dc, kindName(n), cx + 2 * (cw + S(3)) + S(4), ry, x + w - S(6), ry + rh, H->color(JDH_C_DIM), 0);
        ry += rh + S(3);
    }
    double v[15];
    nodeVals(n, v);
    static const wchar_t *RL[3] = {L"P_POS", L"P_ROT", L"P_SCALE"};
    for (int row = 0; row < 3; row++) {
        LABEL(RL[row]);
        for (int a = 0; a < 3; a++)
            valChip(dc, cx + a * (cw + S(3)), ry, cx + a * (cw + S(3)) + cw, ry + rh, row * 3 + a, v[row * 3 + a],
                    AX[a]);
        ry += rh + S(3);
    }
    if (!grp) {
        LABEL(L"P_COLOR");
        const char *c = FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color;
        wchar_t hx[16];
        MultiByteToWideChar(CP_UTF8, 0, c, -1, hx, 16);
        hx[15] = 0;
        {
            RECT q = {cx, ry + S(2), cx + rh - S(4), ry + rh - S(2)};
            HBRUSH br = CreateSolidBrush(hexC(c, RGB(208, 208, 208)));
            FillRect(dc, &q, br);
            DeleteObject(br);
            HBRUSH fr = CreateSolidBrush(H->color(JDH_C_DIM));
            FrameRect(dc, &q, fr);
            DeleteObject(fr);
            addHit(q.left, q.top, q.right, q.bottom, K_VAL, 21);
        }
        chip(dc, cx + rh, ry, cx + cw + S(3) + cw, ry + rh, hx, 0, isHov(K_VAL, 23), K_VAL, 23);
        wchar_t fc[48];
        if (FACE > 0) _snwprintf(fc, 48, T(L"F_N"), FACE);
        else wcscpy(fc, T(L"F_ALL"));
        fc[47] = 0;
        if (!strcmp(n->kind, "cube"))
            chip(dc, cx + 2 * (cw + S(3)), ry, cx + 2 * (cw + S(3)) + cw, ry + rh, fc, 0, isHov(K_VAL, 22), K_VAL, 22);
        ry += rh + S(3);
        LABEL(L"P_BODY");
        chip(dc, cx, ry, cx + cw, ry + rh,
             T(n->body == 1   ? L"B_BOX"
               : n->body == 2 ? L"B_BALL"
                              : L"B_NONE"),
             0, isHov(K_VAL, 25), K_VAL, 25);
        ry += rh + S(3);
        if (n->body) {
            LABEL(L"P_BSIZE");
            for (int a = 0; a < (n->body == 2 ? 1 : 3); a++)
                valChip(dc, cx + a * (cw + S(3)), ry, cx + a * (cw + S(3)) + cw, ry + rh, 9 + a, v[9 + a],
                        n->body == 2 ? 0 : AX[a]);
            ry += rh + S(3);
            LABEL(L"P_CM");
            for (int a = 0; a < 3; a++)
                valChip(dc, cx + a * (cw + S(3)), ry, cx + a * (cw + S(3)) + cw, ry + rh, 12 + a, v[12 + a], AX[a]);
            ry += rh + S(3);
        }
    }
    if (n->sides) {
        LABEL(L"P_SIDES");
        wchar_t s[16];
        _snwprintf(s, 16, L"%d", n->sides);
        chip(dc, cx, ry, cx + cw, ry + rh, s, 0, isHov(K_VAL, 24), K_VAL, 24);
        ry += rh + S(3);
    }
    /* 다듬기 */
    if (sm) {
        static const wchar_t *SMK[7] = {L"SM_DEF", L"E_FLAT", L"E_SMOOTH", L"E_SUB1", L"E_SUB2", L"E_SUB3", L"E_SUB4"};
        LABEL(L"P_SMOOTH");
        chip(dc, cx, ry, cx + 2 * cw + S(3), ry + rh, T(SMK[n->smo >= 0 && n->smo <= 6 ? n->smo : 0]), 0,
             isHov(K_VAL, 27), K_VAL, 27);
        ry += rh + S(3);
    }
    if (!strcmp(n->kind, "shape") || hasPts(n)) {
        wchar_t s[80] = L"";
        LABEL(L"P_PRM"); /* 도형 값 · 촘촘함 · 둘레 칸 */
        if (hasPts(n)) _snwprintf(s, 80, L"%d", n->res);
        else if (!n->npr) wcscpy(s, T(L"SM_DEF"));
        else {
            int L = 0;
            for (int q = 0; q < n->npr && q < 4; q++)
                L += _snwprintf(s + L, 80 - L, L"%ls%g", q ? L"  " : L"", n->prm[q]);
        }
        s[79] = 0;
        chip(dc, cx, ry, cx + 3 * cw + 2 * S(3), ry + rh, s, 0, isHov(K_VAL, 26), K_VAL, 26);
        ry += rh + S(3);
    }
    /* 점 (메타볼 공 · 옆모양) */
    if (hasPts(n)) {
        int bl = !strcmp(n->kind, "blob");
        if (PTI >= n->nbl) PTI = n->nbl - 1;
        if (PTI < 0) PTI = 0;
        wchar_t s[40], v[80];
        LABEL(bl ? L"P_BALLS" : L"P_PTS");
        _snwprintf(s, 40, L"%d / %d", PTI + 1, n->nbl);
        s[39] = 0;
        chip(dc, cx, ry, cx + cw, ry + rh, s, 0, isHov(K_VAL, 28), K_VAL, 28);
        if (n->nbl) {
            if (bl) _snwprintf(v, 80, L"%g  %g  %g  %g", n->bl[PTI][0], n->bl[PTI][1], n->bl[PTI][2], n->bl[PTI][3]);
            else _snwprintf(v, 80, L"%g  %g", n->bl[PTI][0], n->bl[PTI][1]);
        } else v[0] = 0;
        v[79] = 0;
        int r2 = x + w - S(6), b2 = r2 - rh, b1 = b2 - rh - S(2);
        chip(dc, cx + cw + S(3), ry, b1 - S(3), ry + rh, v, 0, isHov(K_VAL, 29), K_VAL, 29);
        chip(dc, b1, ry, b1 + rh, ry + rh, L"+", 0, isHov(K_ACT, A_PTADD), K_ACT, A_PTADD);
        chip(dc, b2, ry, r2, ry + rh, L"−", 0, isHov(K_ACT, A_PTDEL), K_ACT, A_PTDEL);
        ry += rh + S(3);
    }
    if (n->ncv) {
        float *c = n->cv[n->ncv - 1];
        wchar_t v[80];
        LABEL(L"P_CURVE"); /* 면 곡선 (마지막 것 · 면 높이 이징) */
        _snwprintf(v, 80, L"%d  %g  %d%ls", (int)c[0], c[1], (int)c[2], n->ncv > 1 ? L"  (+)" : L"");
        v[79] = 0;
        int r2 = x + w - S(6), b2 = r2 - rh;
        chip(dc, cx, ry, b2 - S(3), ry + rh, v, 0, isHov(K_VAL, 30), K_VAL, 30);
        chip(dc, b2, ry, r2, ry + rh, L"−", 0, isHov(K_ACT, A_CVDEL), K_ACT, A_CVDEL);
    }
#undef LABEL
    SelectObject(dc, of);
}
