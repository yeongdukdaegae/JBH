/* ml_edit.h — 만들기 · 부드럽게 · 지우기 · 복사
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 편집 동작 ================= */
static void pickColorApply(COLORREF c);

static void uniqueId(const char *base, char *o, int on) {
    for (int k = 1; k < 10000; k++) {
        snprintf(o, on, "%s%d", base, k);
        if (findN(o) < 0) return;
    }
}

static void selectNode(int i);

static void addShape(int what) { /* 0 큐브 · 1 공 · 2 판 · 3 다각형 (2D: 0 사각형 · 1 원 · 3 다각형) */
    if (DIM2) {
        if (what == 2) return;
        static const char *B2[] = {"box", "circle", "", "poly"}, *K2_[] = {"rect", "circle", "", "plg"};
        snap();
        double at[3] = {0, 0, 0};
        if (SELN >= 0 && SELN < NN) {
            memcpy(at, ND[SELN].p, sizeof at);
            at[0] += fabs(ND[SELN].s[0]) / 2 + 60;
        }
        Node *n = addNode();
        uniqueId(B2[what], n->id, sizeof n->id);
        snprintf(n->kind, sizeof n->kind, "%s", K2_[what]);
        snprintf(n->color, 8, what == 1 ? "#4de2b4" : what == 3 ? "#ffd166" : "#ff5d8f");
        memcpy(n->p, at, sizeof at);
        n->p[2] = 0;
        n->s[0] = what == 3 ? 100 : 80;
        n->s[1] = 80;
        n->s[2] = 1;
        if (what == 3) plg2(n, 3);
        if (NN == 1) fitView();
        selectNode(NN - 1);
        return;
    }
    static const char *B[] = {"cube", "ball", "plate", "poly"}, *K[] = {"cube", "sphere", "plane", "mesh"};
    snap();
    int par = SELN >= 0 && SELN < NN ? (isGroup(SELN) ? SELN : ND[SELN].par) : -1;
    double at[3] = {0, 0, 0};
    if (SELN >= 0 && SELN < NN) {
        memcpy(at, ND[SELN].p, sizeof at);
        if (!isGroup(SELN)) at[0] += fabs(ND[SELN].s[0]) + 0.2;
    }
    Node *n = addNode();
    uniqueId(B[what], n->id, sizeof n->id);
    snprintf(n->kind, sizeof n->kind, "%s", K[what]);
    snprintf(n->color, 8, what == 1 ? "#b69cff" : what == 2 ? "#7fbf7f" : what == 3 ? "#ffd166" : "#e08040");
    memcpy(n->p, at, sizeof at);
    n->par = par;
    if (what == 2) {
        n->s[0] = n->s[2] = 4;
    }
    if (what == 3) prism(n, 6);
    parentsFirst();
    groupsCm();
    if (NN == 1) fitView();
    treeBuild();
    selectNode(findN(n->id) >= 0 ? findN(ND[NN - 1].id) : NN - 1);
}

static void undoDrop(void);

/* 도형 · 회전체 · 메타볼 · 직접 만든 면 만들기 */
static void addKind(int a) {
    if (DIM2) return;
    snap();
    int par = SELN >= 0 && SELN < NN ? (isGroup(SELN) ? SELN : ND[SELN].par) : -1;
    double at[3] = {0, 0, 0};
    if (SELN >= 0 && SELN < NN) {
        memcpy(at, ND[SELN].p, sizeof at);
        if (!isGroup(SELN)) at[0] += fabs(ND[SELN].s[0]) + 0.2;
    }
    static const char *PAL[] = {"#7fb3ff", "#ff9f6e", "#e8c26a", "#8fd18f", "#ff7fb0", "#9fd8ff",
                                "#c8a07a", "#b69cff", "#d0d0d0", "#a0c4a0", "#e0b090", "#9ab0c8"};
    Node *n = addNode();
    if (a < A_SH0 + NSHK) {
        int k = a - A_SH0;
        uniqueId(SHK[k], n->id, sizeof n->id);
        snprintf(n->kind, sizeof n->kind, "shape");
        snprintf(n->shp, sizeof n->shp, "%s", SHK[k]);
        snprintf(n->color, 8, "%s", PAL[k]);
    } else if (a == A_LATHE) {
        static const float L[6][2] = {{0, -.5f}, {.3f, -.5f}, {.45f, -.15f}, {.2f, .3f}, {.28f, .5f}, {0, .5f}};
        uniqueId("vase", n->id, sizeof n->id);
        snprintf(n->kind, sizeof n->kind, "lathe");
        snprintf(n->color, 8, "#6fb7c9");
        n->nbl = 6;
        for (int k = 0; k < 6; k++) {
            n->bl[k][0] = L[k][0];
            n->bl[k][1] = L[k][1];
        }
        n->res = 24;
    } else if (a == A_BLOB) {
        static const float B[3][4] = {{-.28f, 0, 0, .35f}, {.28f, 0, 0, .35f}, {0, .3f, 0, .25f}};
        uniqueId("blob", n->id, sizeof n->id);
        snprintf(n->kind, sizeof n->kind, "blob");
        snprintf(n->color, 8, "#7fe0c0");
        n->nbl = 3;
        memcpy(n->bl, B, sizeof B);
        n->res = 32;
    } else {
        uniqueId("surf", n->id, sizeof n->id);
        snprintf(n->kind, sizeof n->kind, "surface");
        snprintf(n->color, 8, "#ffd166");
        hexPrism(n);
    }
    memcpy(n->p, at, sizeof at);
    n->par = par;
    PTI = 0;
    char nid[64];
    snprintf(nid, sizeof nid, "%s", n->id);
    parentsFirst();
    groupsCm();
    if (NN == 1) fitView();
    treeBuild();
    selectNode(findN(nid));
}

static int smoothable(int i) {
    return i >= 0 && i < NN && !isGroup(i) && !is2k(ND[i].kind) && strcmp(ND[i].kind, "plane");
}

static void setSmoothSel(int lv) { /* -1 평평 · 0 부드러운 음영 · 1 ~ 3 세분화 — 묶음이면 안의 부분 전부 */
    if (SELN < 0 || SELN >= NN) {
        H->status(T(L"M_SEL"));
        return;
    }
    snap();
    int any = 0;
    for (int i = 0; i < NN; i++)
        if ((i == SELN || under(i, SELN)) && smoothable(i)) {
            ND[i].smo = lv + 2;
            any = 1;
        }
    if (!any) {
        undoDrop();
        H->status(T(L"M_SEL"));
        return;
    }
    refresh(0);
}

/* 도형 · 회전체 · 메타볼 · 큐브 · 다각형 → 직접 만든 면 (꼭짓점 · 면을 코드로 · 160 개까지) */
static void toSurface(void) {
    if (!smoothable(SELN)) {
        H->status(T(L"M_SEL"));
        return;
    }
    Node *n = &ND[SELN];
    ShPM pm;
    if (!nodePM(n, &pm, 0)) {
        shFree(&pm);
        H->status(T(L"M_SEL"));
        return;
    }
    for (int k = 0; k < n->ncv; k++) {
        int fc = (int)n->cv[k][0];
        if (fc < 0 || fc > pm.nf) continue;
        ShPM o;
        int cs = smoLevel(n) >= 1;
        shBulge(&pm, &o, fc, n->cv[k][1], (int)n->cv[k][2], cs ? 2 : 6, cs ? 1 : 4);
        shFree(&pm);
        pm = o;
    }
    int big = pm.nv > MV || pm.nf > MF;
    for (int f = 0; f < pm.nf && !big; f++)
        if (pm.fo[f + 1] - pm.fo[f] > 8) big = 1;
    if (big) {
        shFree(&pm);
        H->status(T(L"M_TOOBIG"));
        return;
    }
    snap();
    n = &ND[SELN];
    if (!n->smo && isShapeK(n->kind)) n->smo = 2; /* 도형의 부드러운 음영은 그대로 */
    n->nv = pm.nv;
    for (int k = 0; k < pm.nv; k++)
        for (int c = 0; c < 3; c++) n->v[k][c] = (float)(round(pm.v[k][c] * 1e4) / 1e4);
    n->nf = pm.nf;
    for (int f = 0; f < pm.nf; f++) {
        int a = pm.fo[f], m = pm.fo[f + 1] - a;
        for (int c = 0; c < 8; c++) n->f[f][c] = (short)(c < m ? pm.fc[a + c] : -1);
        n->fk[f] = (unsigned char)m;
    }
    snprintf(n->kind, sizeof n->kind, "surface");
    n->sides = 0;
    n->nbl = 0;
    n->ncv = 0;
    shFree(&pm);
    H->status(T(L"M_MESHOK"));
    refresh(1);
}

static void ptAdd(int del) { /* 회전체 · 메타볼: 고른 점 뒤에 하나 더 (가운데 · 옆으로) · 빼기 */
    if (SELN < 0 || SELN >= NN || !hasPts(&ND[SELN])) {
        H->status(T(L"M_SEL"));
        return;
    }
    Node *n = &ND[SELN];
    int bl = !strcmp(n->kind, "blob");
    if (PTI >= n->nbl) PTI = n->nbl - 1;
    if (PTI < 0) PTI = 0;
    if (del) {
        if (n->nbl <= (bl ? 1 : 2)) return;
        snap();
        n = &ND[SELN];
        memmove(n->bl[PTI], n->bl[PTI + 1], sizeof n->bl[0] * (n->nbl - PTI - 1));
        n->nbl--;
        if (PTI >= n->nbl) PTI = n->nbl - 1;
        refresh(0);
        return;
    }
    if (n->nbl >= 32) return;
    snap();
    n = &ND[SELN];
    float q[4];
    memcpy(q, n->bl[PTI], sizeof q);
    if (bl) {
        q[0] += q[3] > 0 ? q[3] * 0.8f : 0.2f;
    } else if (PTI + 1 < n->nbl) {
        for (int c = 0; c < 2; c++) q[c] = (q[c] + n->bl[PTI + 1][c]) / 2;
        if (q[0] < 0.05f && PTI + 1 < n->nbl) q[0] = 0.2f;
    } else q[1] += 0.2f;
    memmove(n->bl[PTI + 2], n->bl[PTI + 1], sizeof n->bl[0] * (n->nbl - PTI - 1));
    memcpy(n->bl[PTI + 1], q, sizeof q);
    n->nbl++;
    PTI++;
    refresh(0);
}

/* 면 곡선: 더하기 = 고른 면 (큐브 「면」 칸 · 아니면 모든 면) 을 둥근 지붕으로 · 빼기 = 마지막 것 */
static void curveAdd(int del) {
    if (!smoothable(SELN)) {
        H->status(T(L"M_SEL"));
        return;
    }
    Node *n = &ND[SELN];
    if (del) {
        if (!n->ncv) return;
        snap();
        ND[SELN].ncv--;
        refresh(0);
        return;
    }
    if (n->ncv >= 8) return;
    snap();
    n = &ND[SELN];
    float *c = n->cv[n->ncv++];
    c[0] = (float)(!strcmp(n->kind, "cube") ? FACE : 0);
    c[1] = 0.25f;
    c[2] = 6;
    refresh(0);
}

static void removeAt(int g, int keepKids) { /* g 를 뺌 · keepKids = 그 안의 것을 한 겹 위로 (아니면 같이 지움) */
    int *map = malloc(sizeof(int) * (NN + 1)), keep = 0, up = ND[g].par;
    for (int i = 0; i < NN; i++) map[i] = i == g || (!keepKids && under(i, g)) ? -1 : keep++;
    Node *o = malloc(sizeof(Node) * (keep ? keep : 1));
    for (int i = 0; i < NN; i++)
        if (map[i] >= 0) {
            o[map[i]] = ND[i];
            int p = ND[i].par;
            if (p == g) p = up;
            o[map[i]].par = p >= 0 ? map[p] : -1;
        }
    memcpy(ND, o, sizeof(Node) * keep);
    NN = keep;
    SELN = up >= 0 ? map[up] : (NN ? (g < NN ? g : NN - 1) : -1);
    free(o);
    free(map);
}

static void delSel(void) { /* 지우기: 묶음이면 안의 것까지 */
    if (SELN < 0 || SELN >= NN) return;
    snap();
    removeAt(SELN, 0);
    groupsCm();
    refresh(1);
}

static void ungroupSel(void) {
    if (SELN < 0 || SELN >= NN || !isGroup(SELN)) return;
    snap();
    removeAt(SELN, 1);
    groupsCm();
    refresh(1);
}

static void groupChecked(void) {
    if (DIM2) {
        H->status(T(L"M_2DGRP"));
        return;
    }
    int sel[256], n = 0, par = -2;
    for (int i = 0; i < NN && n < 256; i++)
        if (ND[i].chk) {
            int skip = 0;
            for (int k = 0; k < n; k++)
                if (under(i, sel[k])) skip = 1;
            if (skip) continue;
            if (par == -2) par = ND[i].par;
            else if (par != ND[i].par) {
                H->status(T(L"M_NEEDTWO"));
                return;
            }
            sel[n++] = i;
        }
    if (n < 2) {
        H->status(T(L"M_NEEDTWO"));
        return;
    }
    snap();
    Node *g = addNode();
    uniqueId("group", g->id, sizeof g->id);
    snprintf(g->kind, sizeof g->kind, "group");
    g->par = par;
    int gi = NN - 1;
    char gid[64];
    snprintf(gid, sizeof gid, "%s", g->id);
    for (int k = 0; k < n; k++) {
        ND[sel[k]].par = gi;
        ND[sel[k]].chk = 0;
    }
    parentsFirst();
    groupsCm();
    SELN = findN(gid);
    refresh(1);
}

/* ---- 복사 · 붙여넣기 · 열기 · 저장 ---- */
static void toClip(const char *u) { H->uClipSet(u); }

static char *fromClip(void) {
    char *t = H->uClipGet();
    if (!t) return NULL;
    char *r = strdup(t);
    H->free(t);
    return r;
}

static void doCopy(void) {
    if (!NN) return;
    Buf b = {0};
    int n = emitAll(&b, 0, NULL);
    if (!b.s) return;
    toClip(b.s);
    free(b.s);
    wchar_t m[200];
    _snwprintf(m, 200, T(L"M_COPIED"), n);
    m[199] = 0;
    H->status(m);
}

static void afterParse(int got, const wchar_t *from) {
    if (!got) {
        H->status(T(L"M_NOCODE"));
        return;
    }
    if (from) {
        _snwprintf(SRC, 200, L"%ls", from);
        SRC[199] = 0;
        InvalidateRect(VW, NULL, TRUE);
    }
    if ((SELN < 0 || SELN >= NN) && NN) SELN = 0;
    fitView();
    refresh(1);
    wchar_t m[200];
    _snwprintf(m, 200, T(L"M_PASTED"), got);
    m[199] = 0;
    H->status(m);
}

static void undoDrop(void) {
    if (NU) {
        NU--;
        free(UNDO[NU].n);
    }
}

static void dimFor(const char *src);

static void doPaste(void) {
    char *t = fromClip();
    if (!t) {
        H->status(T(L"M_NOCODE"));
        return;
    }
    dimFor(t);
    snap();
    int got = parseCode(t);
    free(t);
    if (!got) undoDrop();
    afterParse(got, NULL);
}

static void fileOpened(const char *pu, void *ud) { /* uPickFile → 열기 · 저장 */
    int save = (int)(intptr_t)ud;
    if (!pu) return;
    wchar_t *path = jpU2W(pu);
    if (!path) return;
    if (save) {
        Buf b = {0};
        emitAll(&b, 1, NULL);
        FILE *f = jpOpen(path, "wb");
        if (!f) {
            H->status(path);
            free(b.s);
            free(path);
            return;
        }
        fwrite(b.s, 1, b.n, f);
        fclose(f);
        free(b.s);
        wchar_t m[400];
        _snwprintf(m, 400, T(L"M_SAVED"), path);
        m[399] = 0;
        H->status(m);
        H->log(m);
    } else {
        FILE *f = jpOpen(path, "rb");
        if (!f) {
            free(path);
            return;
        }
        fseek(f, 0, SEEK_END);
        long L = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *t = malloc(L + 1);
        t[fread(t, 1, L, f)] = 0;
        fclose(f);
        dimFor(t);
        snap();
        int oldN = NN;
        NN = 0;
        SELN = -1;
        int got = parseCode(!strncmp(t, "\xEF\xBB\xBF", 3) ? t + 3 : t);
        free(t);
        if (!got) {
            NN = oldN;
            memcpy(ND, UNDO[NU - 1].n, sizeof(Node) * NN);
            undoDrop();
        }
        const wchar_t *bn = path;
        for (const wchar_t *q = path; *q; q++)
            if (*q == L'\\' || *q == L'/') bn = q + 1;
        afterParse(got, bn);
    }
    free(path);
    InvalidateRect(PREV, NULL, FALSE);
}

static void fileDlg(int save) {
    if (save && !NN) return;
    char *t = jpW2U(T(L"FILTER"));
    H->uPickFile(save, t, "*.jb", fileOpened, (void *)(intptr_t)save);
    free(t);
}

static void pickColorApply(COLORREF c);

static void colorTyped(const char *t, void *ud) { /* #rrggbb · rrggbb · r g b */
    (void)ud;
    if (!t) return;
    while (*t == ' ' || *t == '#') t++;
    unsigned r, g, b;
    if (strlen(t) >= 6 && sscanf(t, "%2x%2x%2x", &r, &g, &b) == 3) pickColorApply(RGB(r, g, b));
    else if (sscanf(t, "%u %u %u", &r, &g, &b) == 3) pickColorApply(RGB(r & 255, g & 255, b & 255));
    InvalidateRect(PREV, NULL, FALSE);
}

static void pickColor(void) { /* 색 = 입력 상자 (#rrggbb) — OS 공통 */
    if (SELN < 0 || SELN >= NN || isGroup(SELN)) return;
    Node *n = &ND[SELN];
    const char *c = FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color;
    char *tt = jpW2U(T(L"P_COLOR"));
    H->uAsk(tt, c[0] ? c : "#d0d0d0", colorTyped, NULL);
    free(tt);
}

static void setFull(int on) {
    FULL = on;
    H->cvMax(SIDE, on ? 2 : 0);
    if (PREV) InvalidateRect(PREV, NULL, FALSE);
}

/* 2D ↔ 3D: 노드 묶음을 따로 둠 (바꿔 끼움) · 2D 는 늘 전체화면 (나오면 전 상태로) · 되돌리기는 비움 */
static Node *ND_O;
static int NN_O, CAPN_O, SELN_O = -1, FULL_O;
static double CAM_O[6] = {0.6, 0.45, 0, 0, 0, 0}, RAD_O = 1;

static void setDim(int two) {
    /* LayerCake = 2D 만 (3D 는 ModelList) */
    two = !!two;
    if (LAYERCAKE_ON) {
        if (!two && H) H->status(T(L"M_NO3D"));
        return;
    }
    if (two == DIM2) {
        if (two && !FULL) setFull(1);
        return;
    }
    Node *t = ND;
    ND = ND_O;
    ND_O = t;
    int a = NN;
    NN = NN_O;
    NN_O = a;
    a = CAPN;
    CAPN = CAPN_O;
    CAPN_O = a;
    a = SELN;
    SELN = SELN_O;
    SELN_O = a;
    double c[6] = {YAW, PIT, DIST, CEN[0], CEN[1], CEN[2]}, r = RAD;
    YAW = CAM_O[0];
    PIT = CAM_O[1];
    DIST = CAM_O[2];
    CEN[0] = CAM_O[3];
    CEN[1] = CAM_O[4];
    CEN[2] = CAM_O[5];
    RAD = RAD_O;
    memcpy(CAM_O, c, sizeof c);
    RAD_O = r;
    for (int k = 0; k < NU; k++) free(UNDO[k].n);
    NU = 0;
    FACE = 0;
    GDRAG = -1;
    DIM2 = two;
    if (DIST <= 0) fitView();
    if (two) {
        FULL_O = FULL;
        setFull(1);
    } else setFull(FULL_O);
    H->status(T(two ? L"M_TO2D" : L"M_TO3D"));
    refresh(1);
}

static int codeDim(const char *src) { /* 글에 2D 모양만 있으면 2 · 3D 모양만 있으면 3 · 둘 다 · 없음 0 */
    int d2 = strstr(src, ".setObject(") || strstr(src, ".setObjCyl(") || strstr(src, ".setObjPlg("),
        d3 = strstr(src, ".setCube(") || strstr(src, ".setSphere(") || strstr(src, ".setPlane(") ||
             strstr(src, ".setMesh(") || strstr(src, ".setModel(");
    return d2 && !d3 ? 2 : d3 && !d2 ? 3 : 0;
}
