/* em_edit.h — 편집 값 · 코드에 쓰기
 * emulator.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- 편집 (시범적 기능) — 실행기의 편집 채널 (cmd → reply) 로 고르기 · 옮기기 · 자유 시점 · 오른쪽 칸 ---- */
#define PW 262 /* 오른쪽 칸 폭 (배율 전) */

enum {
    W_BT = 1,
    W_TSL = 20,
    W_TSEC,
    W_TOOL = 30,
    W_EE = 40,
    W_APPLY = 60,
    W_GOTO,
    W_COPY,
    W_PATCH,
    W_ML,
    W_PCD,
    W_CAM,
    W_CAMOFF,
    W_ETB = 70,
    W_ET = 80,
    W_TBR = 90,
    W_TBRM,
    W_TBRE = 92,
    W_TBRSAVE = 96
};

static char SEL[128], SELKIND[16], SELFILE[260], SELLAB[700];
static int SELLINE, SELHB, EDSEQ = -1, TOOLCUR;
static double SV[12], CAMV[7];
static int CAMON;
static char EE[12][40], ETX[3][40], TBRE[3][16] = {"4", "0.5", "1"}, TSECT[32] = "0.0", TTOT[64];
static int EEDIS[3], PCDON, TBRON, TBRM, ASKF;
static double PCDM[3];
static Sl ETB[4] = {{0, 360, 180, 1}, {0, 178, 89, 1}, {0, 1000, 500, 1}, {10, 120, 60, 1}};
static Sl TSL = {0, 0, 0, 0};
static int TDRAG;
static const char *NL_ =
#ifdef _WIN32
    "\r\n";
#else
    "\n";
#endif
static int pcdNow(void) {
    if (!PCDON || strcmp(SELKIND, "2d")) return 0;
    char r[256];
    if (!ctlCmd("pcd", r, sizeof r)) return 0;
    double m[6];
    int on = 0;
    if (sscanf(r, "ok\t%d\t%lf\t%lf\t%lf\t%lf\t%lf\t%lf", &on, &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]) != 7 || !on ||
        fabs(m[4]) < 1e-9)
        return 0;
    PCDM[0] = m[3];
    PCDM[1] = m[4];
    PCDM[2] = m[5];
    return 1;
}

static double getNum(const char *t, int *ok) {
    char *z;
    double v = strtod(t, &z);
    while (*z == ' ') z++;
    if (z == t || *z) *ok = 0;
    return v;
}

static void numW(char *o, double v) { snprintf(o, 40, "%g", fabs(v) < 1e-9 ? 0 : round(v * 1e4) / 1e4); }

static void tbrSend(void) {
    char r[128];
    if (!TBRON) {
        ctlCmd("terbrush off", r, sizeof r);
        return;
    }
    static const char *M[7] = {"raise", "lower", "flatten", "smooth", "paint", "cavecut", "cavefill"};
    int m = TBRM;
    if (m < 0 || m > 6) m = 0;
    int ok = 1;
    double rad = getNum(TBRE[0], &ok), st = getNum(TBRE[1], &ok), ly = getNum(TBRE[2], &ok);
    if (!ok || !(rad > 0) || st < 0) {
        H->uStatus(T("ED_TBRBAD"));
        ctlCmd("terbrush off", r, sizeof r);
        return;
    }
    char c[160];
    snprintf(c, sizeof c, "terbrush %s %g %g %d", M[m], rad, st > 1 ? 1 : st, ly < 1 ? 1 : (int)ly);
    ctlCmd(c, r, sizeof r);
    if (!strncmp(r, "err", 3)) H->uStatus(r);
}

static void tbrSave(void) {
    const char *pj = proj();
    if (!*pj) {
        H->uStatus(T("ED_TBRNOPJ"));
        return;
    }
    char L[4096];
    if (!ctlCmd("terlist", L, sizeof L)) {
        H->uStatus(T("NOT_RUNNING"));
        return;
    }
    char dir[PN];
    pjoin(dir, pj, "terrain");
    mkdirs(dir);
    char code[8192];
    int n = 0, cnt = 0;
    code[0] = 0;
    for (char *ln = strchr(L, '\n'); ln; ln = strchr(ln, '\n')) {
        ln++;
        char id[200];
        int k = 0;
        while (ln[k] && ln[k] != '\t' && ln[k] != '\n' && k < 199) {
            id[k] = ln[k];
            k++;
        }
        id[k] = 0;
        if (!id[0]) continue;
        char c[1400], r[2048];
        snprintf(c, sizeof c, "tersave %s %s", id, dir);
        ctlCmd(c, r, sizeof r);
        if (strncmp(r, "ok", 2)) {
            H->uStatus(r);
            return;
        }
        for (char *q = strchr(r, '\t'); q && n < (int)sizeof code - 600; q = strchr(q, '\t')) {
            q++;
            char *e = strchr(q, '\t');
            int len = e ? (int)(e - q) : (int)strlen(q);
            n += snprintf(code + n, sizeof code - n, "%.*s%s", len, q, NL_);
        }
        cnt++;
    }
    if (!cnt) {
        H->uStatus(T("ED_TBRNONE"));
        return;
    }
    if (H->uClipSet) H->uClipSet(code);
    H->uLog(code);
    H->uStatus(T("ED_TBRSAVED"));
}

static void edTools(void) { /* 고른 도구 = 눌린 모양 */
    char r[256];
    ctlCmd("state", r, sizeof r);
    char *f[8];
    int n = 0;
    for (char *q = r; q && n < 8;) {
        f[n++] = q;
        q = strchr(q, '\t');
        if (q) *q++ = 0;
    }
    const char *tool = n > 2 ? f[2] : "move";
    TOOLCUR = !strcmp(tool, "rot") ? 1 : !strcmp(tool, "scale") ? 2 : !strcmp(tool, "pivot") ? 3 : 0;
}

static void edRefresh(int force) { /* 실행기 상태 → 칸 (바뀌었을 때만 · 입력 상자로 고치는 칸은 그대로) */
    char r[512];
    if (!ctlCmd("state", r, sizeof r)) return;
    char *f[8];
    int n = 0;
    for (char *q = r; q && n < 8;) {
        f[n++] = q;
        q = strchr(q, '\t');
        if (q) *q++ = 0;
    }
    if (n < 6) return;
    int seq = atoi(f[4]);
    if (!force && seq == EDSEQ) return;
    EDSEQ = seq;
    snprintf(SEL, sizeof SEL, "%s", f[3]);
    CAMON = atoi(f[5]);
    edTools();
    if (SEL[0]) {
        char q[200], a[1024];
        snprintf(q, sizeof q, "info %s", SEL);
        ctlCmd(q, a, sizeof a);
        char *ln = strchr(a, '\n');
        char *g[20];
        int m = 0;
        for (char *z = ln ? ln + 1 : a; z && m < 20;) {
            g[m++] = z;
            z = strchr(z, '\t');
            if (z) *z++ = 0;
        }
        if (m >= 14) {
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
            /* 페이지 좌표 (정수 px) */
            int pc = pcdNow();
            if (pc) {
                v[0] = round(PCDM[0] + PCDM[1] * v[0]);
                v[1] = round(PCDM[2] - PCDM[1] * v[1]);
            }
            for (int k = 0; k < 12; k++)
                if (ASKF != W_EE + k) {
                    if (k >= 9 && !SELHB) EE[k][0] = 0;
                    else numW(EE[k], v[k]);
                }
            for (int k = 9; k < 12; k++) EEDIS[k - 9] = !(SELHB && !(k == 11 && !strcmp(SELKIND, "2d")));
            char gp[128];
            snprintf(gp, sizeof gp, "%s", g[13]);
            char fmt[300];
            snprintf(fmt, sizeof fmt, "%s", T("ED_SEL"));
            snprintf(SELLAB, sizeof SELLAB, fmt, SEL,
                     !strcmp(g[1], "group") ? T("ED_K_GROUP")
                     : !strcmp(g[1], "3d")  ? "3D"
                                            : "2D",
                     g[11][0] ? g[11] : "-", SELLINE, gp[0] ? gp : "-");
        } else {
            SEL[0] = 0;
        }
    }
    if (!SEL[0]) {
        snprintf(SELLAB, sizeof SELLAB, "%s", T("ED_NOSEL"));
        for (int k = 0; k < 12; k++) EE[k][0] = 0;
        SELHB = 0;
        EEDIS[0] = EEDIS[1] = EEDIS[2] = 1;
    }
    char c[256];
    if (ctlCmd("cam get", c, sizeof c) && !strncmp(c, "ok\t", 3)) {
        sscanf(c + 3, "%lf\t%lf\t%lf\t%lf\t%lf\t%lf\t%lf", &CAMV[0], &CAMV[1], &CAMV[2], &CAMV[3], &CAMV[4], &CAMV[5],
               &CAMV[6]);
        double v[3] = {CAMV[0] - CAMV[3], CAMV[1] - CAMV[4], CAMV[2] - CAMV[5]},
               d = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (d < 1e-9) d = 1e-9;
        double yaw = atan2(v[0], v[2]) * 180 / M_PI, pit = asin(v[1] / d) * 180 / M_PI;
        if (TAB && HTAB.down < W_ETB) {
            ETB[0].pos = (int)round(yaw + 180);
            ETB[1].pos = (int)round(pit + 89);
            ETB[2].pos = (int)round(log(d / 0.5) / log(1000) * 1000);
            ETB[3].pos = (int)round(CAMV[6]);
        }
        for (int k = 0; k < 4; k++) {
            if (ETB[k].pos < ETB[k].min) ETB[k].pos = ETB[k].min;
            if (ETB[k].pos > ETB[k].max) ETB[k].pos = ETB[k].max;
        }
        for (int k = 0; k < 3; k++)
            if (ASKF != W_ET + k) numW(ETX[k], CAMV[3 + k]);
    }
    redraw();
}

static void edCamSend(void) { /* 슬라이더 · 바라보는 곳 → 자유 시점 */
    double yaw = (ETB[0].pos - 180) * M_PI / 180, pit = (ETB[1].pos - 89) * M_PI / 180;
    double d = 0.5 * pow(1000, ETB[2].pos / 1000.0), fov = (double)ETB[3].pos;
    int ok = 1;
    double at[3];
    for (int k = 0; k < 3; k++) at[k] = getNum(ETX[k], &ok);
    if (!ok) {
        H->uStatus(T("ED_BADNUM"));
        return;
    }
    char c[300], r[128];
    snprintf(c, sizeof c, "cam on %.6g %.6g %.6g %.6g %.6g %.6g %.6g", at[0] + d * cos(pit) * sin(yaw),
             at[1] + d * sin(pit), at[2] + d * cos(pit) * cos(yaw), at[0], at[1], at[2], fov);
    ctlCmd(c, r, sizeof r);
    edRefresh(1);
}

static void edApply(void) { /* 칸의 값 → 실행 중인 오브젝트 */
    if (!SEL[0]) return;
    int ok = 1;
    double v[12];
    for (int k = 0; k < 9; k++) v[k] = getNum(EE[k], &ok);
    /* 페이지 px → 게임 좌표 (그대로 둔 칸은 바꾸지 않음) */
    if (ok && pcdNow()) {
        v[0] = (v[0] - PCDM[0]) / PCDM[1];
        v[1] = (PCDM[2] - v[1]) / PCDM[1];
        double px = round(PCDM[0] + PCDM[1] * SV[0]), py = round(PCDM[2] - PCDM[1] * SV[1]);
        if (fabs(getNum(EE[0], &ok) - px) < 0.5) v[0] = SV[0];
        if (fabs(getNum(EE[1], &ok) - py) < 0.5) v[1] = SV[1];
    }
    for (int k = 9; k < 12; k++) v[k] = SELHB && !EEDIS[k - 9] ? getNum(EE[k], &ok) : SV[k];
    if (!ok) {
        H->uStatus(T("ED_BADNUM"));
        return;
    }
    static const char *W[4] = {"pos", "rot", "scale", "cml"};
    char c[300], r[300], er[300] = "";
    for (int i = 0; i < 4; i++) {
        if (i == 3 && !SELHB) continue;
        if (i == 2 && !strcmp(SELKIND, "group")) continue;
        if (fabs(v[i * 3] - SV[i * 3]) + fabs(v[i * 3 + 1] - SV[i * 3 + 1]) + fabs(v[i * 3 + 2] - SV[i * 3 + 2]) <
            1e-12)
            continue;
        snprintf(c, sizeof c, "set %s %s %.9g %.9g %.9g", SEL, W[i], v[i * 3], v[i * 3 + 1], v[i * 3 + 2]);
        ctlCmd(c, r, sizeof r);
        if (!strncmp(r, "err ", 4)) snprintf(er, sizeof er, "%s", r + 4);
    }
    if (er[0]) H->uStatus(er);
    edRefresh(1);
}

static int edAbs(char *o) { /* 만든 파일의 전체 경로 */
    const char *pj = proj();
    if (!SELFILE[0] || !*pj) return 0;
    if (SELFILE[0] == '/' || SELFILE[0] == '\\' || (SELFILE[0] && SELFILE[1] == ':')) snprintf(o, PN, "%s", SELFILE);
    else pjoin(o, pj, SELFILE);
    return exists(o);
}

static int lineStart(const char *t, int line) {
    int p = 0, l = 1;
    while (t[p] && l < line) {
        if (t[p] == '\r' && t[p + 1] == '\n') p++;
        if (t[p] == '\n' || t[p] == '\r') l++;
        p++;
    }
    return p;
}

static int lineEnd(const char *t, int p) {
    while (t[p] && t[p] != '\n' && t[p] != '\r') p++;
    return p;
}

static const char *NOSET[] = {".setModelPos(", ".setRotation(", ".setModelScale(",
                              ".setObjPos(",   ".setObjScale(", ".setCenter("};

static int edLine(
    const char *t) { /* 만든 줄 — 기록된 줄에 "id" 가 없으면 (코드를 고쳐 줄이 밀림) 가장 가까운, "id" 를 만드는 줄 */
    char idq[140], asq[150];
    snprintf(idq, sizeof idq, "\"%s\"", SEL);
    snprintf(asq, sizeof asq, "as (%s)", idq);
    int a = lineStart(t, SELLINE), b = lineEnd(t, a);
    const char *f = strstr(t + a, idq);
    if (f && f < t + b && t[a]) return SELLINE;
    int best = 0, bd = 1 << 30;
    for (int ln = 1, p = 0; t[p] || p == 0; ln++) {
        int e = lineEnd(t, p);
        const char *g = strstr(t + p, idq);
        const char *as = strstr(t + p, asq);
        if (g && g < t + e) {
            int mk = (as && as < t + e);
            if (!mk) {
                const char *d = strstr(t + p, ".set");
                mk = d && d < g;
                for (int z = 0; z < 6 && mk; z++) {
                    const char *x = strstr(t + p, NOSET[z]);
                    if (x && x < t + e) mk = 0;
                }
            }
            if (mk && abs(ln - SELLINE) < bd) {
                bd = abs(ln - SELLINE);
                best = ln;
            }
        }
        if (!t[e]) break;
        p = e + ((t[e] == '\r' && t[e + 1] == '\n') ? 2 : 1);
    }
    return best;
}

static int edGoto(void) { /* 만든 줄을 편집기에 */
    char p[PN];
    if (!SEL[0] || !edAbs(p)) {
        H->uStatus(T("ED_NOFILE"));
        return 0;
    }
    if (!H->uOpen(p)) return 0;
    char *t = H->uText();
    if (!t) return 0;
    int ln = edLine(t);
    if (!ln) {
        H->free(t);
        H->uStatus(T("ED_NOFILE"));
        return 0;
    }
    SELLINE = ln;
    int a = lineStart(t, SELLINE), b = lineEnd(t, a);
    H->free(t);
    H->uSelect(a, b);
    return 1;
}

static void edAlias(const char *lib, const char *def, char *o, int on) { /* Use <lib> call <별칭>; (만든 파일에서) */
    snprintf(o, on, "%s", def);
    char p[PN];
    if (!edAbs(p)) return;
    char *s = readA(p, NULL);
    if (!s) return;
    char pat[64];
    snprintf(pat, sizeof pat, "Use %s call ", lib);
    char *q = strstr(s, pat);
    if (q) {
        q += strlen(pat);
        int i = 0;
        while (i < on - 1 && (isalnum((unsigned char)q[i]) || q[i] == '_')) {
            o[i] = q[i];
            i++;
        }
        if (i) o[i] = 0;
    }
    free(s);
}

static int edCenter(char *o, int on, const char *nl) { /* 피벗 (3D) = jook.setCenter 줄 · 0 이면 없음 */
    if (!SELHB || !strcmp(SELKIND, "2d") || fabs(SV[9]) + fabs(SV[10]) + fabs(SV[11]) < 1e-9) return 0;
    char a[40];
    edAlias("jook", "jook", a, sizeof a);
    return snprintf(o, on, "%s.setCenter(\"%s\", [%g, %g, %g]);%s", a, SEL, SV[9], SV[10], SV[11], nl);
}

static int edCode(char *o, int on, const char *nl) { /* 지금 값을 줄 코드로 */
    if (!SEL[0]) return 0;
    char a[40];
    double *v = SV;
    int n = 0;
    if (!strcmp(SELKIND, "2d")) {
        char d2[40];
        edAlias("DisPlayer", "", d2, sizeof d2);
        if (!d2[0]) edAlias("obJector", "dis", d2, sizeof d2);
        snprintf(a, sizeof a, "%s", d2);
        n += snprintf(o + n, on - n, "%s.setObjPos(\"%s\", [%g, %g]);%s%s.setObjScale(\"%s\", [%g, %g]);%s", a, SEL,
                      v[0], v[1], nl, a, SEL, v[6], v[7], nl);
        if (fabs(v[5]) > 1e-9) n += snprintf(o + n, on - n, "// %s: %g°%s", "angle", v[5], nl);
        if (SELHB && fabs(v[9]) + fabs(v[10]) > 1e-9) {
            edAlias("colliders", "col", a, sizeof a);
            n += snprintf(o + n, on - n, "%s.setCenter(\"%s\", [%g, %g]);%s", a, SEL, v[9], v[10], nl);
        }
        return n;
    }
    edAlias("obJector", "oje", a, sizeof a);
    n += snprintf(o + n, on - n, "%s.setModelPos(\"%s\", [%g, %g, %g]);%s%s.setRotation(\"%s\", [%g, %g, %g]);%s", a,
                  SEL, v[0], v[1], v[2], nl, a, SEL, v[3], v[4], v[5], nl);
    if (strcmp(SELKIND, "group"))
        n += snprintf(o + n, on - n, "%s.setModelScale(\"%s\", [%g, %g, %g]);%s", a, SEL, v[6], v[7], v[8], nl);
    n += edCenter(o + n, on - n, nl);
    return n;
}

static void edCopy(void) {
    char c[1024];
    if (!edCode(c, sizeof c, NL_)) return;
    if (H->uClipSet) H->uClipSet(c);
    H->uStatus(T("ED_COPIED"));
}

/* 「코드에 적용」: 만든 줄이 setCube · setSphere ([숫자…] 꼴) 면 그 칸을 바꿈 · 같은 id 의 jook.setBox · setBall 의
 *   위치도 · 돌림은 바로 아래 setRotation 줄 (없으면 넣음)
 *   그 밖 (묶음 · 모델 · 2D …) = 만든 줄 바로 아래에 「코드로 복사」 의 줄을 넣음 (이미 있으면 바꿈) · 되돌리기 한 번 */
static int brNum(const char *t, int p, int *e) { /* t[p] = '[' 이고 안이 숫자 · 쉼표 뿐이면 1 · *e = ']' 다음 */
    if (t[p] != '[') return 0;
    int q = p + 1;
    while (t[q] && t[q] != ']') {
        if (!strchr("0123456789.-+eE, \t", t[q])) return 0;
        q++;
    }
    if (t[q] != ']') return 0;
    *e = q + 1;
    return 1;
}

static void headOf(const char *t, int p, int e, char *hd) {
    int q = p;
    while (q < e && t[q] != '(') q++;
    int hn = q < e ? (q - p < 79 ? q - p : 79) : 0;
    memcpy(hd, t + p, (size_t)hn);
    hd[hn] = 0;
}

/* 2D: 만든 줄이 dis.setObject([x, y], "id", [w, h], …) · setObjCyl([x, y], "id", r, …) 면 그 숫자를 바로 고침 ·
 * 돌림은 바로 아래 rotateObj 줄 (없으면 넣음 · 0 이면 지움) */
static int edPatch2D(void) {
    if (strcmp(SELKIND, "2d")) return 0;
    char *t = H->uText();
    if (!t) return 0;
    size_t L = strlen(t);
    const char *nl = strstr(t, "\r\n") ? "\r\n" : "\n";
    int a0 = lineStart(t, SELLINE), a1 = lineEnd(t, a0);
    char hd[80];
    headOf(t, a0, a1, hd);
    int kind = strstr(hd, ".setObject") && !strstr(hd, ".setObjectAs") ? 1 : strstr(hd, ".setObjCyl") ? 2 : 0;
    char idq[140];
    snprintf(idq, sizeof idq, "\"%s\"", SEL);
    const char *fid = strstr(t + a0, idq);
    int q = a0;
    while (q < a1 && t[q] != '(') q++;
    q++;
    while (q < a1 && t[q] == ' ') q++;
    int b1, b2;
    if (!kind || !fid || fid >= t + a1 || !brNum(t, q, &b1)) {
        H->free(t);
        return 0;
    }
    int r = (int)(fid - t) + (int)strlen(idq);
    while (r < a1 && (t[r] == ',' || t[r] == ' ')) r++;
    int sz0 = r, sz1 = -1;
    if (kind == 1 && brNum(t, r, &b2)) sz1 = b2;
    else if (kind == 2) {
        int e = r;
        while (e < a1 && strchr("0123456789.-+eE", t[e])) e++;
        if (e > r) sz1 = e;
    }
    char *o = malloc(L + 4096);
    size_t on = 0;
    double *v = SV;
    char nb[200];
    memcpy(o, t, (size_t)q);
    on = (size_t)q;
    on += (size_t)snprintf(o + on, 200, "[%g, %g]", v[0], v[1]);
    memcpy(o + on, t + b1, (size_t)(sz0 - b1));
    on += (size_t)(sz0 - b1);
    if (sz1 > 0) {
        if (kind == 1) on += (size_t)snprintf(o + on, 200, "[%g, %g]", v[6], v[7]);
        else on += (size_t)snprintf(o + on, 200, "%g", v[6] / 2);
    } else sz1 = sz0;
    int e = a1, nx = e;
    if (t[nx] == '\r' && t[nx + 1] == '\n') nx += 2;
    else if (t[nx]) nx++;
    memcpy(o + on, t + sz1, (size_t)(nx - sz1));
    on += (size_t)(nx - sz1);
    char rq[200];
    snprintf(rq, sizeof rq, ".rotateObj(%s", idq); /* 바로 아래의 같은 id rotateObj 줄은 지우고 다시 씀 */
    int z = nx;
    {
        int ze = lineEnd(t, z);
        const char *g = strstr(t + z, rq);
        if (g && g < t + ze) {
            z = ze;
            if (t[z] == '\r' && t[z + 1] == '\n') z += 2;
            else if (t[z]) z++;
        }
    }
    if (fabs(v[5]) > 1e-9) {
        char al[40];
        edAlias("DisPlayer", "", al, sizeof al);
        if (!al[0]) snprintf(al, sizeof al, "dis");
        int ind = 0;
        while (t[a0 + ind] == ' ' || t[a0 + ind] == '\t') ind++;
        if (nx == e) {
            memcpy(o + on, nl, strlen(nl));
            on += strlen(nl);
        }
        memcpy(o + on, t + a0, (size_t)ind);
        on += (size_t)ind;
        on += (size_t)snprintf(o + on, 300, "%s.rotateObj(%s, %g, 0);%s", al, idq, v[5], nl);
    }
    memcpy(o + on, t + z, L - (size_t)z);
    on += L - (size_t)z;
    o[on] = 0;
    (void)nb;
    H->uSetText(o);
    char *t2 = H->uText();
    if (t2) {
        int a = lineStart(t2, SELLINE);
        H->uSelect(a, lineEnd(t2, a));
        H->free(t2);
    }
    H->uStatus(T("ED_PATCHED"));
    free(o);
    H->free(t);
    return 1;
}

static void edPatch(void) {
    if (!SEL[0]) return;
    if (!edGoto()) return;
    if (edPatch2D()) return;
    char *t = H->uText();
    if (!t) return;
    size_t L = strlen(t);
    const char *nl = strstr(t, "\r\n") ? "\r\n" : "\n";
    char *o = malloc(L + 8192);
    size_t on = 0;
    char idq[140];
    snprintf(idq, sizeof idq, "\"%s\"", SEL);
    double *v = SV;
    int a0 = lineStart(t, SELLINE), a1 = lineEnd(t, a0), changed = 0, simple = 0;
    if (!strcmp(SELKIND, "3d")) {
        const char *f = strstr(t + a0, idq);
        char hd[80];
        headOf(t, a0, a1, hd);
        if (f && f < t + a1 && hd[0]) simple = strstr(hd, ".setCube") ? 1 : strstr(hd, ".setSphere") ? 2 : 0;
    }
    for (int ln = 1, p = 0; p <= (int)L; ln++) { /* 줄마다 복사 · 고칠 줄은 바꿔 씀 */
        int e = lineEnd(t, p), nx = e;
        if (t[nx] == '\r' && t[nx + 1] == '\n') nx += 2;
        else if (t[nx]) nx++;
        int done = 0;
        if (simple) {
            const char *f = strstr(t + p, idq);
            int has = f && f < t + e;
            char hd[80];
            headOf(t, p, e, hd);
            int kind = !has                       ? 0
                       : strstr(hd, ".setCube")   ? 1
                       : strstr(hd, ".setSphere") ? 2
                       : strstr(hd, ".setBox")    ? 3
                       : strstr(hd, ".setBall")   ? 4
                                                  : 0;
            int q = p;
            while (q < e && t[q] != '(') q++;
            int b1, b2;
            q++;
            while (q < e && t[q] == ' ') q++;
            if (kind && brNum(t, q, &b1)) {
                char nb[200];
                memcpy(o + on, t + p, (size_t)(q - p));
                on += (size_t)(q - p);
                on += (size_t)snprintf(o + on, 200, "[%g, %g, %g]", v[0], v[1], v[2]);
                int r = b1;
                while (r < e && (t[r] == ',' || t[r] == ' ')) o[on++] = t[r++];
                if ((kind == 1 || kind == 3) && brNum(t, r, &b2)) {
                    on += (size_t)snprintf(o + on, 200, "[%g, %g, %g]", v[6], v[7], v[8]);
                    r = b2;
                } else if (kind == 2 && brNum(t, r, &b2) && fabs(v[6] - v[7]) < 1e-9 && fabs(v[7] - v[8]) < 1e-9) {
                    on += (size_t)snprintf(o + on, 200, "[%g]", v[6]);
                    r = b2;
                }
                (void)nb;
                memcpy(o + on, t + r, (size_t)(nx - r));
                on += (size_t)(nx - r);
                done = 1;
                changed++;
            }
        }
        if (!done) {
            memcpy(o + on, t + p, (size_t)(nx - p));
            on += (size_t)(nx - p);
        }
        /* 만든 줄 바로 아래: setRotation (simple) · 「코드로 복사」 줄들 (그 밖) — 이미 있던 같은 줄은 건너뜀 */
        if (ln == SELLINE) {
            char c[1024];
            int cn = 0;
            if (simple) {
                char a[40];
                edAlias("obJector", "oje", a, sizeof a);
                if (fabs(v[3]) + fabs(v[4]) + fabs(v[5]) > 1e-9)
                    cn = snprintf(c, sizeof c, "%s.setRotation(\"%s\", [%g, %g, %g]);%s", a, SEL, v[3], v[4], v[5], nl);
                else c[0] = 0;
                cn += edCenter(c + cn, (int)sizeof c - cn, nl);
            } else cn = edCode(c, sizeof c, nl);
            int ind = 0;
            while (t[p + ind] == ' ' || t[p + ind] == '\t') ind++;
            int q = nx; /* 아래에 이미 있는 같은 줄 (setModelPos · setRotation · … ("id" …)) 은 지움 */
            for (;;) {
                int qe = lineEnd(t, q), qn = qe;
                if (t[qn] == '\r' && t[qn + 1] == '\n') qn += 2;
                else if (t[qn]) qn++;
                if (qe == q) break;
                const char *f = strstr(t + q, idq);
                if (!(f && f < t + qe)) break;
                int hit = 0;
                for (int z = 0; z < 6; z++) {
                    const char *g = strstr(t + q, NOSET[z]);
                    if (g && g < f) hit = 1;
                }
                if (!hit) break;
                q = qn;
            }
            if (cn) {
                if (nx == e) {
                    memcpy(o + on, nl, strlen(nl));
                    on += strlen(nl);
                }
                for (char *z = c; *z;) {
                    memcpy(o + on, t + p, (size_t)ind);
                    on += (size_t)ind;
                    char *ze = strstr(z, nl);
                    size_t zl = ze ? (size_t)(ze - z) + strlen(nl) : strlen(z);
                    memcpy(o + on, z, zl);
                    on += zl;
                    z += zl;
                }
                changed++;
            }
            if (q != nx) changed++;
            nx = q;
        }
        if (nx <= p) break;
        p = nx;
    }
    o[on] = 0;
    if (changed) {
        H->uSetText(o);
        char *t2 = H->uText();
        if (t2) {
            int a = lineStart(t2, SELLINE);
            H->uSelect(a, lineEnd(t2, a));
            H->free(t2);
        }
        H->uStatus(T("ED_PATCHED"));
    }
    free(o);
    H->free(t);
}
