/* ml_key.h — 끌기 · 키보드
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static double angAt(int x, int y) { return atan2(-(double)(y - MCS.y), (double)(x - MCS.x)) * 180 / M_PI; }

static void modBegin(int kind) { /* 시작 · 다른 G / R / S 로 바꿀 때도 (값은 처음으로) */
    if (MOD) applyVals(MV0, 0);
    POINT p = curPt();
    MM0 = p;
    MOD = kind;
    MNUM[0] = 0;
    MACC = 0;
    MLAST = angAt(p.x, p.y);
}

static void modStart(int kind) {
    if (SELN < 0 || SELN >= NN || MOD) return;
    RECT r;
    GetClientRect(PREV, &r);
    camSet(r.right, r.bottom);
    MVON = 0;
    nodeVals(&ND[SELN], MV0);
    kMvEdit(MV0);
    MVON = 1;
    snap();
    MOWN = 1;
    memcpy(MC, ND[SELN].p, sizeof MC);
    double z = 1;
    if (!proj(MC, &MCS, &z)) {
        MCS.x = r.right / 2;
        MCS.y = r.bottom / 2;
        z = DIST;
    }
    MZ = z > 1e-6 ? z : DIST;
    MAXS = -1;
    modBegin(kind);
    MACC = 0;
    MLAST = angAt(MM0.x, MM0.y);
    InvalidateRect(PREV, NULL, FALSE);
}

static int modNum(double *o) {
    if (!MNUM[0]) return 0;
    wchar_t *e;
    double d = wcstod(MNUM, &e);
    if (e == MNUM) return 0;
    *o = d;
    return 1;
}

static void axisRot(const double *ax, double deg, double *R) { /* 세계 축 둘레 (오른손) */
    double a = deg * M_PI / 180, c = cos(a), s_ = sin(a), t = 1 - c, x = ax[0], y = ax[1], z = ax[2];
    double M[9] = {t * x * x + c,      t * x * y - s_ * z, t * x * z + s_ * y, t * x * y + s_ * z, t * y * y + c,
                   t * y * z - s_ * x, t * x * z - s_ * y, t * y * z + s_ * x, t * z * z + c};
    memcpy(R, M, sizeof M);
}

static void modApply(int x, int y) {
    if (!MOD || SELN < 0 || SELN >= NN) return;
    RECT r;
    GetClientRect(PREV, &r);
    camSet(r.right, r.bottom);
    int fine = GetKeyState(VK_SHIFT) < 0, snapv = GetKeyState(VK_CONTROL) < 0;
    double v[15], num;
    memcpy(v, MV0, sizeof v);
    int has = modNum(&num);
    if (MOD == 'G') {
        double w[3] = {0, 0, 0};
        if (has) w[MAXS < 0 ? 0 : MAXS] = num;
        else {
            double dx = x - MM0.x, dy = y - MM0.y, wpp = DIM2 ? 1 / fmax(K2, 1e-9) : MZ / CFOC;
            if (fine) {
                dx *= 0.1;
                dy *= 0.1;
            }
            if (MAXS < 0)
                for (int a = 0; a < 3; a++) w[a] = (dx * CR[a] - dy * CU[a]) * wpp;
            else {
                double L = wpp * 80, q[3];
                memcpy(q, MC, sizeof q);
                q[MAXS] += L;
                POINT b;
                double z;
                if (proj(q, &b, &z)) {
                    double ax = b.x - MCS.x, ay = b.y - MCS.y, l2 = ax * ax + ay * ay;
                    if (l2 > 4) w[MAXS] = (dx * ax + dy * ay) / l2 * L;
                }
            }
        }
        double st = DIM2 ? 5 : 0.5;
        for (int a = 0; a < 3; a++) {
            if (MAXS >= 0 && a != MAXS) continue;
            v[a] = MV0[a] + w[a];
            v[a] = snapv && !has ? round(v[a] / st) * st : round(v[a] * 1000) / 1000;
        }
    } else if (MOD == 'R') {
        double cur = angAt(x, y), d = cur - MLAST;
        while (d > 180) d -= 360;
        while (d < -180) d += 360;
        MACC += fine ? d * 0.1 : d;
        MLAST = cur;
        double deg = MACC, ax[3];
        if (MAXS < 0) {
            for (int a = 0; a < 3; a++) ax[a] = -CF[a];
        } else {
            ax[0] = ax[1] = ax[2] = 0;
            ax[MAXS] = 1;
            if (!has && -CF[MAXS] < 0) deg = -deg;
        }
        if (has) deg = num;
        else if (snapv) deg = round(deg / 5) * 5;
        double Rd[9], Ro[9];
        axisRot(ax, deg, Rd);
        rotMat(MV0 + 3, Ro);
        mul3(Rd, Ro, Ro);
        matEuler(Ro, v + 3);
    } else {
        double d0 = hypot(MM0.x - MCS.x, MM0.y - MCS.y), d1 = hypot(x - MCS.x, y - MCS.y), f = d0 > 2 ? d1 / d0 : 1;
        if (fine) f = 1 + (f - 1) * 0.1;
        if (has) f = num;
        else if (snapv) f = round(f * 10) / 10;
        for (int a = 0; a < 3; a++) {
            if ((MAXS >= 0 && a != MAXS) || (DIM2 && a == 2 && MAXS < 0)) continue;
            double q = MV0[6 + a] * f;
            q = round(q * 1000) / 1000;
            if (fabs(q) < 0.001) q = q < 0 ? -0.001 : 0.001;
            v[6 + a] = q;
        }
    }
    applyVals(v, 0);
}

static void modEnd(int ok) {
    if (!MOD) return;
    MOD = 0;
    if (!ok) {
        applyVals(MV0, 0);
        if (MOWN) undoDrop();
    } else if (SELN >= 0 && SELN < NN) {
        double v[15];
        nodeVals(&ND[SELN], v);
        int same = 1;
        for (int a = 0; a < 9; a++)
            if (fabs(v[a] - MV0[a]) > 1e-9) same = 0;
        if (same && MOWN) undoDrop();
    }
    MVON = 0;
    MNUM[0] = 0;
    refresh(1);
}

static void dupSel(void) { /* Shift+D: 고른 것 (묶음이면 안의 것까지) 을 새 id 로 복제 → 바로 G */
    if (SELN < 0 || SELN >= NN) return;
    snap();
    int n0 = NN, *map = malloc(sizeof(int) * NN);
    if (!map) return;
    for (int i = 0; i < n0; i++) map[i] = -1;
    for (int i = 0; i < n0; i++)
        if (i == SELN || under(i, SELN)) {
            Node c = ND[i];
            Node *d = addNode();
            *d = c;
            map[i] = NN - 1;
            char base[64];
            snprintf(base, sizeof base, "%s", c.id);
            size_t L = strlen(base);
            while (L > 1 && isdigit((unsigned char)base[L - 1])) base[--L] = 0;
            uniqueId(base, d->id, sizeof d->id);
            d->chk = 0;
            d->hid = 0;
        }
    for (int i = 0; i < n0; i++)
        if (map[i] >= 0) {
            Node *d = &ND[map[i]];
            d->par = i == SELN ? ND[SELN].par : map[ND[i].par];
        }
    char nid[64];
    snprintf(nid, sizeof nid, "%s", ND[map[SELN]].id);
    free(map);
    parentsFirst();
    groupsCm();
    SELN = findN(nid);
    refresh(1);
    {
        wchar_t w[80], m[200];
        MultiByteToWideChar(CP_UTF8, 0, nid, -1, w, 80);
        w[79] = 0;
        _snwprintf(m, 200, T(L"M_DUP"), w);
        m[199] = 0;
        H->status(m);
    }
    /* 복제 + 옮기기 = 되돌리기 한 번 (취소해도 복제는 남음 · Blender 와 같음) */
    modStart('G');
    if (MOD) {
        undoDrop();
        MOWN = 0;
    }
}

static void setView(double yaw, double pit) {
    if (DIM2) return;
    YAW = yaw;
    PIT = pit;
    InvalidateRect(PREV, NULL, FALSE);
}

static void frameSel(int sel) {
    int o = ONLY;
    ONLY = sel && SELN >= 0;
    fitView();
    ONLY = o;
    InvalidateRect(PREV, NULL, FALSE);
}

static int bKeyM(WPARAM k, int ctl, int sh, int alt) { /* 1 = 썼음 */
    if (MOD) { /* 바로 바꾸는 중: 다른 키는 먹음 */
        size_t L = wcslen(MNUM);
        POINT p = curPt();
        if (k == VK_ESCAPE) {
            modEnd(0);
            return 1;
        }
        if (k == VK_RETURN || k == VK_SPACE) {
            modEnd(1);
            return 1;
        }
        if (k == 'X' || k == 'Y' || k == 'Z') {
            int a = (int)(k - 'X');
            MAXS = MAXS == a ? -1 : a;
            modApply(p.x, p.y);
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
        }
        if (k == 'G' || k == 'R' || k == 'S') {
            modBegin((int)k);
            modApply(p.x, p.y);
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
        }
        wchar_t c = 0;
        if (k >= '0' && k <= '9' && !sh) c = (wchar_t)k;
        else if (k >= VK_NUMPAD0 && k <= VK_NUMPAD9) c = (wchar_t)('0' + k - VK_NUMPAD0);
        else if (k == VK_DECIMAL || k == VK_OEM_PERIOD) c = L'.';
        if (c && L < 20) {
            MNUM[L] = c;
            MNUM[L + 1] = 0;
        } else if (k == VK_OEM_MINUS || k == VK_SUBTRACT) {
            if (MNUM[0] == L'-') memmove(MNUM, MNUM + 1, L * sizeof(wchar_t));
            else if (L < 20) {
                memmove(MNUM + 1, MNUM, (L + 1) * sizeof(wchar_t));
                MNUM[0] = L'-';
            }
        } else if (k == VK_BACK && L) MNUM[L - 1] = 0;
        modApply(p.x, p.y);
        InvalidateRect(PREV, NULL, FALSE);
        return 1;
    }
    if (k == VK_F1) {
        KHELP = !KHELP;
        InvalidateRect(PREV, NULL, FALSE);
        return 1;
    }
    /* [ = 레이어 내림 · ] = 올림 (2D) */
    if (DIM2 && !ctl && !alt && (k == VK_OEM_4 || k == VK_OEM_6) && SELN >= 0 && SELN < NN && is2k(ND[SELN].kind)) {
        layerStep(k == VK_OEM_6 ? 1 : -1);
        return 1;
    }
    if (k == VK_ESCAPE) {
        if (KHELP || PAN[P_ADD]) {
            KHELP = 0;
            PAN[P_ADD] = 0;
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
        }
        return 0;
    }
    if (ctl && !alt) {
        if (k == 'Z' && sh) {
            redo();
            return 1;
        }
        if (k == 'Y') {
            redo();
            return 1;
        }
        if (k == 'J' || k == 'G') {
            groupChecked();
            return 1;
        }
        if (k == 'I') {
            for (int i = 0; i < NN; i++) ND[i].chk = !ND[i].chk;
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
        }
        if (!DIM2 && (k == VK_NUMPAD1 || k == '1')) {
            setView(M_PI, 0);
            return 1;
        }
        if (!DIM2 && (k == VK_NUMPAD3 || k == '3')) {
            setView(-M_PI / 2, 0);
            return 1;
        }
        if (!DIM2 && (k == VK_NUMPAD7 || k == '7')) {
            setView(0, -(M_PI / 2 - 1e-4));
            return 1;
        }
        return 0;
    }
    if (alt) {
        if (k == 'G' || k == 'R' || k == 'S') {
            if (SELN < 0 || SELN >= NN) return 1;
            double v[15];
            nodeVals(&ND[SELN], v);
            int o = k == 'G' ? 0 : k == 'R' ? 3 : 6;
            for (int a = 0; a < 3; a++) v[o + a] = k == 'S' ? 1 : 0;
            applyVals(v, 1);
            return 1;
        }
        if (k == 'A') {
            for (int i = 0; i < NN; i++) ND[i].chk = 0;
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
        }
        if (k == 'H') {
            int any = 0;
            for (int i = 0; i < NN; i++) any |= ND[i].hid;
            if (any) {
                snap();
                for (int i = 0; i < NN; i++) ND[i].hid = 0;
                refresh(1);
            }
            return 1;
        }
        if (k == 'P') {
            ungroupSel();
            return 1;
        }
        return k != VK_MENU && k != VK_F4; /* Alt 다른 글자는 Dev. 메뉴로 넘기지 않음 (F4 = 창 닫기는 넘김) */
    }
    if (sh) {
        if (k == 'D') {
            dupSel();
            return 1;
        }
        if (k == 'A') {
            PAN[P_ADD] = !PAN[P_ADD];
            PAN[P_CODE] = PAN[P_VIEW] = 0;
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
        }
        if (k == 'H') {
            if (SELN < 0 || SELN >= NN) return 1;
            snap();
            for (int i = 0; i < NN; i++)
                ND[i].hid = !(i == SELN || under(i, SELN) || under(SELN, i)) &&
                            (ND[i].par < 0 || ND[i].par == SELN || under(SELN, ND[i].par));
            refresh(1);
            return 1;
        }
        return 0;
    }
    switch (k) {
        case 'G':
        case 'R':
        case 'S': modStart((int)k); return 1;
        case 'X':
        case VK_DELETE: delSel(); return 1;
        case 'A':
            for (int i = 0; i < NN; i++) ND[i].chk = 1;
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
        case 'H':
            if (SELN >= 0 && SELN < NN) {
                snap();
                ND[SELN].hid = 1;
                refresh(1);
            }
            return 1;
        case 'N':
            PAN[P_PROP] = !PAN[P_PROP];
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
        case 'T':
            PAN[P_TREE] = !PAN[P_TREE];
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
        case 'W':
            setTool(GTOOL == 0 ? 2 : GTOOL == 2 ? 1 : 0);
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
        case VK_F2:
            if (SELN >= 0 && SELN < NN) {
                PAN[P_PROP] = 1;
                edStart(20);
                InvalidateRect(PREV, NULL, FALSE);
            }
            return 1;
        case VK_HOME: frameSel(0); return 1;
        case VK_DECIMAL:
        case VK_OEM_PERIOD: frameSel(1); return 1;
        case VK_ADD:
        case VK_OEM_PLUS:
            DIST *= 0.88;
            if (DIST < RAD * 0.05) DIST = RAD * 0.05;
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
        case VK_SUBTRACT:
        case VK_OEM_MINUS:
            DIST /= 0.88;
            InvalidateRect(PREV, NULL, FALSE);
            return 1;
    }
    if (DIM2) return 0;
    switch (k) { /* 시점 (숫자판 · 숫자판이 없으면 위 줄 숫자) */
        case VK_NUMPAD1:
        case '1': setView(0, 0); return 1;
        case VK_NUMPAD3:
        case '3': setView(M_PI / 2, 0); return 1;
        case VK_NUMPAD7:
        case '7': setView(0, M_PI / 2 - 1e-4); return 1;
        case VK_NUMPAD9:
        case '9': setView(YAW + M_PI, -PIT); return 1;
        case VK_NUMPAD4:
        case '4': setView(YAW + M_PI / 12, PIT); return 1;
        case VK_NUMPAD6:
        case '6': setView(YAW - M_PI / 12, PIT); return 1;
        case VK_NUMPAD8:
        case '8': setView(YAW, fmin(PIT + M_PI / 12, M_PI / 2 - 1e-4)); return 1;
        case VK_NUMPAD2:
        case '2': setView(YAW, fmax(PIT - M_PI / 12, -(M_PI / 2 - 1e-4))); return 1;
    }
    return 0;
}

static int bKey(WPARAM k) {
    return bKeyM(k, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0, GetKeyState(VK_MENU) < 0);
}

static POINT DRAG, DOWN;
static int DRAGGING;
static DWORD LASTDOWN;
static POINT LASTDP;

static void toggle(void *ud) {
    (void)ud;
    H->cvShow(SIDE, !H->cvShown(SIDE));
}

static void undo(void) {
    if (!NU) return;
    snapTo(REDO, &NR);
    NU--;
    NN = UNDO[NU].nn;
    if (NN > CAPN) {
        CAPN = NN;
        ND = realloc(ND, sizeof(Node) * CAPN);
    }
    memcpy(ND, UNDO[NU].n, sizeof(Node) * NN);
    free(UNDO[NU].n);
    if (SELN >= NN) SELN = NN - 1;
    refresh(1);
}

static void redo(void) {
    if (!NR) return;
    snapTo(UNDO, &NU);
    NR--;
    NN = REDO[NR].nn;
    if (NN > CAPN) {
        CAPN = NN;
        ND = realloc(ND, sizeof(Node) * CAPN);
    }
    memcpy(ND, REDO[NR].n, sizeof(Node) * NN);
    free(REDO[NR].n);
    if (SELN >= NN) SELN = NN - 1;
    refresh(1);
}

/* 그리기 · 입력 (Dev. 가 부름 · OS 공통) */
static void onDraw(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud;
    jgBegin(H, cv, w, h, SIDE);
    paintPrev(PREV, NULL);
}

static unsigned chVk(const char *t, int *shift) { /* 친 글자 → 가상 키 (단축키 표와 같게) */
    unsigned c = (unsigned char)t[0];
    *shift = 0;
    if (t[1]) return 0;
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c >= 'A' && c <= 'Z') {
        *shift = 1;
        return c;
    }
    if (c >= '0' && c <= '9') return c;
    switch (c) {
        case '+':
        case '=': return VK_OEM_PLUS;
        case '-': return VK_OEM_MINUS;
        case '.': return VK_OEM_PERIOD;
        case '[': return VK_OEM_4;
        case ']': return VK_OEM_6;
        case ' ': return VK_SPACE;
    }
    return 0;
}

static void mDown(int x, int y, int dbl) {
    if (MOD) {
        modEnd(1);
        return;
    }
    int i = hitAt(x, y);
    /* 두 번 누르기 = 처음 시점 */
    if (dbl && i < 0) {
        YAW = 0.6;
        PIT = 0.45;
        fitView();
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    /* 값 끌기 · 그냥 놓으면 입력 */
    if (i >= 0 && HT[i].k == K_VAL && HT[i].a < 15) {
        SCRUB = HT[i].a;
        SCRMOVED = 0;
        SCRP.x = x;
        SCRP.y = y;
        double v[15];
        nodeVals(&ND[SELN], v);
        SCRV0 = v[SCRUB];
        MVON = 0;
        kMvEdit(v);
        MVON = 1;
        return;
    }
    if (i >= 0 && HT[i].k == K_TL) {
        KSCRUB = 1;
        kScrub(x);
        return;
    }
    /* 키프레임: 끌기 = 시각 · 누르기 = 고르기 */
    if (i >= 0 && HT[i].k == K_KEY && kCurA() && HT[i].a < kCurA()->np) {
        KDRAGK = HT[i].a;
        KDMOV = 0;
        KDX0 = x;
        KDMS0 = kCurA()->pms[KDRAGK];
        return;
    }
    if (i >= 0 && HT[i].k == K_MVF && HT[i].a >= 2 && HT[i].a <= 4 && kCurA() && KSELM >= 0 && KSELM < kCurA()->nt) {
        MSCR = HT[i].a;
        MSMOV = 0;
        MSX0 = x;
        MSV0 = kMvGet(&kCurA()->tr[KSELM], MSCR);
        return;
    }
    if (i >= 0) {
        clickHit(i, x, y);
        return;
    }
    {
        int k = gzHit(x, y);
        if (k >= 0) {
            gzStart(k, x, y);
            InvalidateRect(PREV, NULL, FALSE);
            return;
        }
    } /* 손잡이 끌기 */
    if (PAN[P_ADD] || PAN[P_CODE] || PAN[P_VIEW]) {
        PAN[P_ADD] = PAN[P_CODE] = PAN[P_VIEW] = 0;
        InvalidateRect(PREV, NULL, FALSE);
    }
    DRAGGING = 1;
    DRAG.x = DOWN.x = x;
    DRAG.y = DOWN.y = y;
}
