/* em_objects.h — 오브젝트 목록 · 층 · 장면
 * emulator.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- 오브젝트 도구 창 (왼쪽 줄 · 실행기 「list」 → 트리 · 누르면 그것과 하위를 빛냄 + ModelList 에 그것만)
 *   층 목록: 「오브젝트 층」 · 「캔버스 층」 (can.setUi · 3D 위 2D) 으로 나눔 · 층마다 「편집」 = 3D 장면의 오브젝트
 *     층 → ModelList · 그 밖 → LayerCake
 *   왼쪽 아래 장면 메뉴 (can.setUpScene 뒤): 고른 장면을 그림으로만 봄 (sceneview) · 지금 켜진 장면이 아니면 「멈춤」
 *     · 「소스에 적용」 = 편집기에서 바꾼 값을 만든 줄에 씀 */
/* hdr: 0 오브젝트 줄 · 1 오브젝트 층 머리 · 2 캔버스 층 머리 */
typedef struct {
    char *id;
    char label[160];
    int depth, hdr;
} ORow;

static ORow *ORW; /* 4096 줄 · 오브젝트 창을 처음 채울 때 잡음 (DLL 을 불러오기만 해도 잡히던 720 KB) */
static int OSEL = -1, OSCR;
/* 장면: 켜짐 · 지금 · 보는 장면 (-1 = 지금 것) · 이름 · 종류 · 상태 */
static int SCON, SCNOW, SCVIEW = -1, NSC;
static char SCNM[64][64], SCKD[64][4], SCST[64][8];
/* 마지막으로 연 층 편집기 (0 ModelList · 1 LayerCake) · 층 · 그 id 들 */
static int LAYED = -1, LAYL;
static char *LAYIDS[1024];
static int NLAYID;

static void objClear(void) {
    for (int i = 0; i < NOID; i++) free(ORW[i].id);
    NOID = 0;
    OHASH = 0;
    OSEL = -1;
    OSCR = 0;
    NSC = 0;
    SCON = 0;
    SCVIEW = -1;
    if (OBJP) H->cvRedraw(OBJP);
}

static int scView(void) { return SCVIEW >= 0 ? SCVIEW : SCNOW; }

static int inSc(const char *csv) { /* 장면 칸 (쉼표 · -1 = 모두 · 빈 칸 = 모두) 에 보는 장면이 있는지 */
    if (!SCON || !csv[0]) return 1;
    int sc = scView();
    for (const char *q = csv; *q;) {
        int v = atoi(q);
        if (v == -1 || v == sc) return 1;
        q = strchr(q, ',');
        if (!q) break;
        q++;
    }
    return 0;
}

static void objAdd(char **ln, int n, const char *par, int depth, int ui) {
    for (int i = 0; i < n && NOID < 4096; i++) {
        char *f[24];
        int m = 0;
        char tmp[700];
        snprintf(tmp, sizeof tmp, "%s", ln[i]);
        for (char *q = tmp; q && m < 24;) {
            f[m++] = q;
            q = strchr(q, '\t');
            if (q) *q++ = 0;
        }
        if (m < 14 || strcmp(f[13], par)) continue;
        if (m >= 21 && (atoi(f[18]) != ui || !inSc(f[20]))) continue;
        if (m < 21 && ui) continue;
        ORow *r = &ORW[NOID++];
        r->id = strdup(f[0]);
        r->depth = depth;
        r->hdr = 0;
        snprintf(r->label, sizeof r->label, "%s   %s", f[0],
                 !strcmp(f[1], "group")              ? T("OBJ_GROUP")
                 : !strcmp(f[1], "3d")               ? "3D"
                 : m >= 22 && !strcmp(f[21], "text") ? T("OBJ_TEXT")
                                                     : "2D");
        if (!strcmp(f[1], "group") && depth < 16) objAdd(ln, n, f[0], depth + 1, ui);
    }
}

static void scRefresh(void) {
    static char buf[8192];
    NSC = 0;
    SCON = 0;
    if (!ctlCmd("scenes", buf, sizeof buf) || strncmp(buf, "ok", 2)) return;
    char *f[6];
    int m = 0;
    char *e = strchr(buf, '\n');
    if (e) *e = 0;
    for (char *q = buf; q && m < 6;) {
        f[m++] = q;
        q = strchr(q, '\t');
        if (q) *q++ = 0;
    }
    if (m < 4) return;
    SCON = atoi(f[1]);
    SCNOW = atoi(f[2]);
    SCVIEW = atoi(f[3]);
    for (char *q = e ? e + 1 : NULL; q && *q && NSC < 64;) {
        char *ne = strchr(q, '\n');
        if (ne) *ne = 0;
        char *g[5];
        int k = 0;
        for (char *z = q; z && k < 5;) {
            g[k++] = z;
            z = strchr(z, '\t');
            if (z) *z++ = 0;
        }
        if (k >= 4) {
            int i = atoi(g[0]);
            if (i >= 0 && i < 64) {
                snprintf(SCNM[i], 64, "%s", g[1][0] ? g[1] : T("SC_FIRST"));
                snprintf(SCKD[i], 4, "%s", g[2]);
                snprintf(SCST[i], 8, "%s", g[3]);
                if (i + 1 > NSC) NSC = i + 1;
            }
        }
        q = ne ? ne + 1 : NULL;
    }
}

static void objRefresh(int force) {
    if (!OBJP || !live() || CT->replaying) return;
    static char *buf;
    if (!buf && !(buf = malloc(32768))) return;
    if (!ctlCmd("list", buf, 32768) || strncmp(buf, "ok", 2)) return;
    int osc = SCON, onow = SCNOW, oview = SCVIEW, onsc = NSC;
    scRefresh();
    unsigned hs = 2166136261u; /* 이름 · 종류 · 든 묶음 · 층 · 장면만 셈 (위치가 바뀌어도 트리를 다시 만들지 않음) */
    for (char *q = buf; *q;) {
        char *e = strchr(q, '\n'), *end = e ? e : q + strlen(q);
        int col = 0;
        for (char *z = q; z < end; z++) {
            if (*z == '\t') col++;
            if (col < 2 || col == 13 || col == 18 || col == 20) hs = (hs ^ (unsigned char)*z) * 16777619u;
        }
        hs = (hs ^ 10u) * 16777619u;
        q = e ? e + 1 : end;
    }
    hs = (hs ^ (unsigned)(SCON * 7 + SCNOW * 131 + (SCVIEW + 1) * 9973 + NSC * 31)) * 16777619u;
    if (!force && hs == OHASH && osc == SCON && onow == SCNOW && oview == SCVIEW && onsc == NSC) return;
    if (!ORW && !(ORW = calloc(4096, sizeof *ORW))) return;
    char keep[128] = "";
    if (OSEL >= 0 && OSEL < NOID && ORW[OSEL].id) snprintf(keep, sizeof keep, "%s", ORW[OSEL].id);
    for (int i = 0; i < NOID; i++) free(ORW[i].id);
    NOID = 0;
    OSEL = -1;
    OHASH = hs;
    static char **ln;
    if (!ln && !(ln = malloc(4096 * sizeof *ln))) return;
    int n = 0;
    for (char *q = strchr(buf, '\n'); q && n < 4096;) {
        q++;
        ln[n++] = q;
        q = strchr(q, '\n');
        if (q) *q = 0;
    }
    for (int ui = 0; ui < 2; ui++) {
        ORow *h = &ORW[NOID++];
        h->id = NULL;
        h->depth = 0;
        h->hdr = ui + 1;
        snprintf(h->label, sizeof h->label, "%s", T(ui ? "LAY_UI" : "LAY_OBJ"));
        objAdd(ln, n, "", 1, ui);
    }
    if (keep[0])
        for (int i = 0; i < NOID; i++)
            if (ORW[i].id && !strcmp(ORW[i].id, keep)) OSEL = i;
    H->cvRedraw(OBJP);
}

static void objPick(const char *id) { /* 그것과 하위를 빛냄 · ModelList 에 그것만 (3D 만) */
    char c[200], r[64];
    snprintf(c, sizeof c, "glow %s", id);
    ctlCmd(c, r, sizeof r);
    snprintf(c, sizeof c, "info %s", id);
    char a[1024];
    ctlCmd(c, a, sizeof a);
    if (strstr(a, "\t3d\t") || strstr(a, "\tgroup\t")) mlOpen(id, 1);
    stf(T("OBJ_GLOW"), id);
}

/* 층 편집: 3D 장면의 오브젝트 층 → ModelList (layermodel) · 그 밖 (2D 장면 · 캔버스 층) → LayerCake (layercode →
 * DisPlayer 코드) */
typedef int (*MlCodeInFn)(const char *);
typedef int (*MlShowFn)(int);
typedef double (*MlValFn)(const char *, int);

static int layIs3D(void) {
    int sc = scView();
    if (SCON && sc >= 0 && sc < NSC && SCKD[sc][0] != '-') return !strcmp(SCKD[sc], "3d");
    /* 장면 기능 없음: 3D 오브젝트가 있으면 3D */
    char r[64];
    snprintf(r, sizeof r, "layermodel %d", SCON ? sc : -1);
    static char b[1024];
    return ctlCmd(r, b, sizeof b) && strstr(b, "\nnode\t") != NULL;
}

static void layEdit(int ui) {
    if (!live()) {
        H->uStatus(T("NOT_RUNNING"));
        return;
    }
    int sc = SCON ? scView() : -1, three = !ui && layIs3D();
    static char *buf;
    if (!buf && !(buf = malloc(65536))) return;
    char c[80];
    for (int i = 0; i < NLAYID; i++) free(LAYIDS[i]);
    NLAYID = 0;
    for (int i = 0; i < NOID && NLAYID < 1024; i++)
        if (ORW[i].id) {
            int u = 0;
            for (int k = i; k >= 0; k--)
                if (ORW[k].hdr) {
                    u = ORW[k].hdr == 2;
                    break;
                }
            if (u == ui) LAYIDS[NLAYID++] = strdup(ORW[i].id);
        }
    if (three) {
        snprintf(c, sizeof c, "layermodel %d", sc);
        if (!ctlCmd(c, buf, 65536)) {
            H->uStatus(T("NOT_RUNNING"));
            return;
        }
        void *m = H->uPlugin ? H->uPlugin("modellist") : NULL;
        MlOpenFn fn = m && H->uSym ? (MlOpenFn)H->uSym(m, "modellist_open") : NULL;
        MlOnlyFn on = m && H->uSym ? (MlOnlyFn)H->uSym(m, "modellist_only") : NULL;
        if (!fn) {
            H->uStatus(T("ED_NOML"));
            return;
        }
        if (on) on(0);
        fn(buf, L"Emulator");
        LAYED = 0;
        LAYL = ui;
    } else {
        snprintf(c, sizeof c, "layercode %s %d", ui ? "ui" : "obj", sc);
        if (!ctlCmd(c, buf, 65536) || strncmp(buf, "ok", 2)) {
            H->uStatus(T("NOT_RUNNING"));
            return;
        }
        void *m = H->uPlugin ? H->uPlugin("layercake") : NULL;
        MlCodeInFn fn = m && H->uSym ? (MlCodeInFn)H->uSym(m, "modellist_code_in") : NULL;
        MlShowFn sh = m && H->uSym ? (MlShowFn)H->uSym(m, "modellist_show") : NULL;
        if (!fn) {
            H->uStatus(T("LAY_NOLC"));
            return;
        }
        fn(buf + 3);
        if (sh) sh(1);
        LAYED = 1;
        LAYL = ui;
    }
    stf(T("LAY_OPENED"), T(ui ? "LAY_UI" : "LAY_OBJ"), three ? "ModelList" : "LayerCake", NLAYID);
    redraw();
    if (OBJP) H->cvRedraw(OBJP);
}

static int SELTXT;

/* info → 고른 것 (SEL · 종류 · 파일 · 줄 · 값) — 「소스에 적용」 이 edPatch 를 부르기 전 */
static int selLoad(const char *id) {
    char q[200], a[1200];
    snprintf(q, sizeof q, "info %s", id);
    if (!ctlCmd(q, a, sizeof a) || strncmp(a, "ok", 2)) return 0;
    char *ln = strchr(a, '\n');
    char *g[24];
    int m = 0;
    for (char *z = ln ? ln + 1 : a; z && m < 24;) {
        g[m++] = z;
        z = strchr(z, '\t');
        if (z) *z++ = 0;
    }
    if (m < 14) return 0;
    SELTXT = m >= 22 && !strcmp(g[21], "text");
    snprintf(SEL, sizeof SEL, "%s", id);
    snprintf(SELKIND, sizeof SELKIND, "%s", g[1]);
    snprintf(SELFILE, sizeof SELFILE, "%s", g[11]);
    SELLINE = atoi(g[12]);
    SELHB = m >= 18 && atoi(g[14]);
    double v[12] = {atof(g[2]),
                    atof(g[3]),
                    atof(g[4]),
                    atof(g[8]),
                    atof(g[9]),
                    atof(g[10]),
                    atof(g[5]),
                    atof(g[6]),
                    atof(g[7]),
                    SELHB ? atof(g[15]) : 0,
                    SELHB ? atof(g[16]) : 0,
                    SELHB ? atof(g[17]) : 0};
    memcpy(SV, v, sizeof v);
    return 1;
}

static void layApply(void) { /* 편집기에서 바꾼 위치 · 돌림 · 크기 → 실행 중인 게임 + 만든 줄 (바뀐 것만) */
    if (LAYED < 0 || !live()) {
        H->uStatus(T("LAY_NOED"));
        return;
    }
    void *m = H->uPlugin ? H->uPlugin(LAYED ? "layercake" : "modellist") : NULL;
    MlValFn val = m && H->uSym ? (MlValFn)H->uSym(m, "modellist_val") : NULL;
    if (!val) {
        H->uStatus(T(LAYED ? "LAY_NOLC" : "ED_NOML"));
        return;
    }
    int done = 0, nofile = 0;
    char keepSel[128];
    snprintf(keepSel, sizeof keepSel, "%s", SEL);
    for (int i = 0; i < NLAYID; i++) {
        if (!selLoad(LAYIDS[i])) continue;
        double nv[9];
        int ok = 1;
        for (int k = 0; k < 9; k++) {
            nv[k] = val(LAYIDS[i], k);
            if (nv[k] < -1e299) ok = 0;
        }
        if (!ok) continue;
        /* 글자는 크기를 LayerCake 상자로 바꾸지 않음 (위치 · 돌림만) */
        int two = !strcmp(SELKIND, "2d");
        if (two) {
            nv[2] = SV[2];
            nv[3] = nv[4] = 0;
            nv[8] = SV[8];
            if (SELTXT) {
                nv[6] = SV[6];
                nv[7] = SV[7];
            }
        }
        double d = 0;
        for (int k = 0; k < 9; k++) d += fabs(nv[k] - SV[k]);
        if (d < 1e-7) continue;
        static const char *W[3] = {"pos", "rot", "scale"};
        char c[300], r[300];
        for (int g = 0; g < 3; g++) {
            if (g == 2 && !strcmp(SELKIND, "group")) continue;
            snprintf(c, sizeof c, "set %s %s %.9g %.9g %.9g", SEL, W[g], nv[g * 3], nv[g * 3 + 1], nv[g * 3 + 2]);
            ctlCmd(c, r, sizeof r);
        }
        memcpy(SV, nv, sizeof nv);
        char p[PN];
        if (!edAbs(p)) {
            nofile++;
            continue;
        }
        edPatch();
        done++;
    }
    if (keepSel[0]) snprintf(SEL, sizeof SEL, "%s", keepSel);
    else SEL[0] = 0;
    edRefresh(1);
    char msg[300];
    snprintf(msg, sizeof msg, T("LAY_APPLIED"), done, nofile);
    H->uStatus(msg);
    logf_("[Emulator] %s", msg);
}

static void scPick(int i, void *ud) {
    (void)ud;
    if (i < 0 || i >= NSC) return;
    char c[60], r[60];
    snprintf(c, sizeof c, i == SCNOW ? "sceneview off" : "sceneview %d", i);
    ctlCmd(c, r, sizeof r);
    SCVIEW = i == SCNOW ? -1 : i;
    objRefresh(1);
    if (SCVIEW >= 0) stf(T("SC_FROZEN"), SCNM[i]);
    else stf(T("SC_NOW"), SCNM[i]);
}

static void scMenu(void) {
    if (!SCON || !NSC) {
        H->uStatus(T("SC_NONE"));
        return;
    }
    char m[4096];
    int L = 0;
    for (int i = 0; i < NSC && L < 3900; i++)
        L += snprintf(m + L, sizeof m - L, "%s%s%s%s", i ? "\n" : "", i == scView() ? "✓ " : "", SCNM[i],
                      !strcmp(SCST[i], "now")     ? T("SC_TAG_NOW")
                      : !strcmp(SCST[i], "popup") ? T("SC_TAG_POP")
                                                  : "");
    H->uMenu(m, scPick, NULL);
}

static void drawObj(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud;
    HitTab *t = &HOBJ;
    t->n = 0;
    int lh = H->cvLineH(cv, JDH_F_UI);
    if (!RUNNING) {
        wrapText(cv, S(10), S(10), w - S(20), h, T("OBJ_IDLE"), C(JDH_C_DIM), JDH_F_UI);
        return;
    }
    btn(cv, t, S(6), S(4), w - S(12) > S(40) ? w - S(12) : S(40), S(24), 1, T("OBJ_CLEAR"), 1, 0);
    int foot = S(64), y0 = S(34), rh = lh + S(6), vis = (h - y0 - foot) / (rh > 0 ? rh : 1);
    if (OSCR > NOID - vis) OSCR = NOID - vis;
    if (OSCR < 0) OSCR = 0;
    for (int i = OSCR, y = y0; i < NOID && y + rh <= h - foot; i++, y += rh) {
        if (ORW[i].hdr) {
            H->cvFill(cv, 0, y, w, rh, C(JDH_C_PANEL2));
            textIn(cv, S(8), y, w - S(80), rh, ORW[i].label, C(JDH_C_ACCENT), JDH_F_UI, 0);
            btn(cv, t, w - S(66), y + S(2), S(60), rh - S(4), 50 + ORW[i].hdr - 1, T("LAY_EDIT"), 1,
                LAYED >= 0 && LAYL == ORW[i].hdr - 1);
            continue;
        }
        if (i == OSEL) H->cvFill(cv, 0, y, w, rh, C(JDH_C_ACCENT2));
        else if (t->hov == 100 + i) H->cvFill(cv, 0, y, w, rh, C(JDH_C_PANEL2));
        int x = S(10) + ORW[i].depth * S(16);
        if (ORW[i].depth > 1) H->cvLine(cv, x - S(10), y + rh / 2, x - S(3), y + rh / 2, C(JDH_C_DIM));
        textIn(cv, x, y, w - x - S(4), rh, ORW[i].label, C(JDH_C_TEXT), JDH_F_UI, 0);
        hitAdd(t, 0, y, w, rh, 100 + i);
    }
    int fy = h - foot + S(4), bw = (w - S(16)) / 2; /* 아래: 장면 (왼쪽) · 소스에 적용 (오른쪽) · 멈춤 표시 */
    if (SCON && NSC) {
        char b[120];
        int sc = scView();
        snprintf(b, sizeof b, "%s %s ▾", T("SC_LABEL"), sc >= 0 && sc < NSC ? SCNM[sc] : "?");
        btn(cv, t, S(6), fy, bw, S(26), 2, b, 1, SCVIEW >= 0);
    }
    btn(cv, t, S(10) + bw, fy, bw, S(26), 3, T("LAY_APPLY"), LAYED >= 0, 0);
    if (SCON && SCVIEW >= 0 && SCVIEW != SCNOW) {
        H->cvFill(cv, S(6), fy + S(30), w - S(12), S(24), (JdhColor)0x00AA5A28u);
        textIn(cv, S(12), fy + S(30), w - S(24), S(24), T("SC_FROZEN_TAG"), (JdhColor)0x00FFFFFFu, JDH_F_UI, 0);
    }
}

static int inObj(const JdhInput *in, void *ud) {
    (void)ud;
    HitTab *t = &HOBJ;
    if (in->kind == JDH_IN_MOVE) {
        int k = hitAt(t, in->x, in->y);
        if (k != t->hov) {
            t->hov = k;
            return 1;
        }
        return 0;
    }
    if (in->kind == JDH_IN_LEAVE) {
        t->hov = 0;
        return 1;
    }
    if (in->kind == JDH_IN_WHEEL) {
        OSCR -= in->wheel * 3;
        if (OSCR < 0) OSCR = 0;
        return 1;
    }
    if (in->kind != JDH_IN_DOWN || in->button != 1) return 0;
    int k = hitAt(t, in->x, in->y);
    if (k == 1) {
        char r[64];
        ctlCmd("glow", r, sizeof r);
        OSEL = -1;
        H->uStatus(T("OBJ_GLOWOFF"));
        return 1;
    }
    if (k == 2) {
        scMenu();
        return 1;
    }
    if (k == 3) {
        layApply();
        return 1;
    }
    if (k == 50 || k == 51) {
        layEdit(k - 50);
        return 1;
    }
    if (k >= 100 && k - 100 < NOID && ORW[k - 100].id) {
        OSEL = k - 100;
        objPick(ORW[OSEL].id);
        return 1;
    }
    return 0;
}
