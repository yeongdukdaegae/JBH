/* Guide — 명령어 가이드 (JawBreaker Dev. 공식 플러그인 · OS 공통 칸 · 오른쪽 사이드바)
 *   지금 탭의 코드가 Use 한 공식 라이브러리의 명령을 「dis.setObjColor("id", "color");  — 설명」 꼴로 보여 줌 (별칭은
 *     코드에 적은 것)
 *   사전식: 라이브러리 (처음엔 접힘) ▸ 글자 묶음 (A · B · set A …) ▸ 명령 이름 (가나다 순 · 한 줄) — 어느 것이든
 *     누르면 펼치고 접음 · 「모두 펼치기 / 접기」
 *   명령을 펼치면 쓰는 꼴 · 설명 · 매개변수 형식 · 예 · 설명서의 글 · 「코드에 넣기」 = 커서 자리에 예를 넣음
 *   맨 위 칸 = 커서가 있는 줄의 명령 (자세히 · 머리를 누르면 접음)
 *   검색 = 사이드바를 누르고 그대로 침 (이름 · 설명) · 「쓴 것만」 = 지금 파일에 나오는 명령만
 *   자료 = editor/native/ac-<언어>.txt (자동완성 목록) 과 docs/<언어>/<라이브러리>.jbl (내장 설명서) — 따로 적어 둔
 *     글이 없어 판이 바뀌면 같이 바뀜
 *   접혀 있으면 자료를 들고 있지 않음
 *   만들기: jdh plugin build sdk/plugins/guide --all → jdh plugin pack sdk/plugins/guide */
#include "gd_data.h" /* 설명 자료 읽기 · 지금 줄의 명령 찾기 */

static void reload(void) { /* 글 · 자료를 다시 읽음 */
    dataLoad();
    free(TXT);
    TXT = NULL;
    const char *f = H->uFile();
    size_t fl = f ? strlen(f) : 0;
    ISJB = fl > 3 && (ieqn(f + fl - 3, ".jb", 3) || (fl > 4 && ieqn(f + fl - 4, ".jbl", 4)));
    char *u = ISJB ? H->uText() : NULL;
    if (u) {
        size_t n = strlen(u);
        TXT = (char *)malloc(n + 1);
        if (TXT) memcpy(TXT, u, n + 1);
        H->free(u);
    }
    TSUM = 5381;
    for (const char *p = TXT; p && *p; p++) TSUM = TSUM * 33 ^ (unsigned char)*p;
    useScan(TXT ? TXT : "");
    itemsBuild();
    int a = 0, b = 0;
    H->uSelection(&a, &b);
    CURPOS = b;
    CUR = -2;
    curFind();
    DIRTY = 1;
}

/* ── 배치 · 그리기 ── */
/* 0 = 라이브러리 머리 (LB) · 1 = 명령 (IT) · 2 = 글자 묶음 머리 (a = LB · g = 묶음) */
typedef struct {
    int kind, a, y, h, g;
} Row;

static Row *RW;
static int NRW, CAPRW;
static int TOP, CONTH, HOV = -1, LASTW, LISTY, VIEWH;
static int DRAG = -1, DRAGY;

typedef struct {
    int x, y, w, h, act, arg;
} Hit;

static Hit HT[64];
static int NHT;

enum { A_SEARCH = 1, A_CLEAR, A_USED, A_INSERT, A_ALL, A_HERE };

static void hit(int x, int y, int w, int h, int act, int arg) {
    if (NHT < 64) HT[NHT++] = (Hit){x, y, w, h, act, arg};
}

static int ulen(const char *p) {
    unsigned char c = (unsigned char)*p;
    int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    for (int i = 1; i < n; i++)
        if (!p[i]) return i;
    return n;
}

/* 너비에 맞춰 줄을 바꿔 그림 (draw 0 = 높이만) · 빈칸 · 쉼표 뒤에서 바꿈 · 낱말 하나가 넘치면 글자에서 */
static int wrap(JdhCanvas *cv, int x, int y, int w, const char *s, JdhColor col, int font, int lh, int draw, int ind) {
    int y0 = y, first = 1;
    if (w < S(40)) w = S(40);
    while (*s) {
        const char *nl = strchr(s, '\n');
        size_t left = nl ? (size_t)(nl - s) : strlen(s);
        if (!left) {
            s++;
            y += lh / 3;
            first = 1;
            continue;
        }
        int off = first ? 0 : ind;
        char b[1024];
        size_t n = 0, brk = 0;
        while (n < left && n < 900) {
            size_t st = n;
            do n += (size_t)ulen(s + n);
            while (n < left && n < 900 && s[n] != ' ' && s[n - 1] != ',' && (unsigned char)s[n] < 0x80 &&
                   (unsigned char)s[n - 1] < 0x80);
            if (n > left) n = left;
            memcpy(b, s, n);
            b[n] = 0;
            if (H->cvTextW(cv, b, font) > w - off) {
                if (brk) {
                    n = brk;
                    break;
                }
                n = st ? st : 0;
                if (!n) {
                    do n += (size_t)ulen(s + n);
                    while (n < left && (memcpy(b, s, n), b[n] = 0, H->cvTextW(cv, b, font) <= w - off));
                    size_t k = n;
                    while (k && ((unsigned char)s[k - 1] & 0xC0) == 0x80) k--;
                    if (n > (size_t)ulen(s)) n = k ? k - 1 : n;
                }
                break;
            }
            brk = n;
        }
        if (n > left) n = left;
        memcpy(b, s, n);
        b[n] = 0;
        if (draw) H->cvText(cv, x + off, y, b, col, font);
        y += lh;
        s += n;
        if (*s == ' ' && n < left) s++;
        if (*s == '\n') {
            s++;
            first = 1;
        } else first = 0;
    }
    return y - y0;
}

static int LHU, LHC, LHS, FSM;

/* 매개변수 · 예 · 설명서 글 · 넣기 */
static int detail(JdhCanvas *cv, int x, int y, int w, int ci, const char *al, int draw) {
    int y0 = y;
    char b[1400];
    JdhColor dm = C(JDH_C_DIM), tx = C(JDH_C_TEXT);
    paramText(&CM[ci], b, sizeof b);
    if (b[0]) {
        if (draw) H->cvText(cv, x, y, T("PARAM"), dm, FSM);
        y += LHS;
        y += wrap(cv, x + S(8), y, w - S(8), b, tx, FSM, LHS, draw, 0) + S(4);
    }
    exText(&CM[ci], al, b, sizeof b, 0);
    if (draw) H->cvText(cv, x, y, T("EXAMPLE"), dm, FSM);
    y += LHS;
    y += wrap(cv, x + S(8), y, w - S(8), b, tx, JDH_F_CODE, LHC, draw, S(12)) + S(4);
    {
        int bw = H->cvTextW(cv, T("INSERT"), JDH_F_UI) + S(20), bh = LHU + S(6);
        if (draw) {
            H->cvRound(cv, x, y, bw, bh, S(5), C(JDH_C_BG), C(JDH_C_LINE));
            H->cvText(cv, x + S(10), y + S(3), T("INSERT"), tx, JDH_F_UI);
            hit(x, y, bw, bh, A_INSERT, ci);
        }
        y += bh + S(4);
    }
    char *d = docText(ci);
    if (d && *d) {
        if (draw) H->cvText(cv, x, y, T("MANUAL"), dm, FSM);
        y += LHS;
        y += wrap(cv, x + S(8), y, w - S(8), d, tx, FSM, LHS, draw, S(8)) + S(4);
    }
    return y - y0;
}

/* 부르는 꼴 (코드 글꼴) + 아래에 설명 */
static int cmdRow(JdhCanvas *cv, int x, int y, int w, int ci, const char *al, int open, int used, int draw) {
    char b[700], r[80], d[900];
    int y0 = y;
    y += S(5);
    callText(&CM[ci], al, b, sizeof b, r, sizeof r);
    if (r[0]) {
        size_t n = strlen(b);
        snprintf(b + n, sizeof b - n, "  \xE2\x86\x92 %s", r);
    }
    y += wrap(cv, x, y, w, b, C(used ? JDH_C_ACCENT : JDH_C_TEXT), JDH_F_CODE, LHC, draw, S(16));
    snprintf(d, sizeof d, "\xE2\x80\x94 %s", CM[ci].doc[0] ? CM[ci].doc : CM[ci].name);
    y += wrap(cv, x, y, w, d, C(JDH_C_DIM), JDH_F_UI, LHU, draw, S(14));
    if (open) {
        y += S(4);
        y += detail(cv, x + S(6), y, w - S(6), ci, al, draw);
    }
    return y + S(5) - y0;
}

/* 사전의 한 항목: 접힘 = 「▸ 이름  설명 (넘치면 자름)」 · 펼침 = 「▾ 이름」 아래에 자세히 */
static int entRow(JdhCanvas *cv, int x, int y, int w, const Item *t, int draw) {
    int op = OPENC == t->cmd, h = (LHC > LHU ? LHC : LHU) + S(6);
    if (draw) {
        H->cvText(cv, x, y + S(3), op ? "\xE2\x96\xBE" : "\xE2\x96\xB8", C(JDH_C_DIM), FSM);
        int ex = H->cvText(cv, x + S(14), y + S(3), CM[t->cmd].name, C(JDH_C_TEXT), op ? JDH_F_BOLD : JDH_F_CODE);
        if (!op) {
            int cy = y + S(3), cx = ex + S(10);
            if (cx < x + w) {
                int y0 = cy < LISTY ? LISTY : cy, y1 = cy + LHU + S(2);
                if (y1 > LISTY + VIEWH) y1 = LISTY + VIEWH;
                if (y1 > y0) {
                    H->cvClip(cv, cx, y0, x + w - cx, y1 - y0);
                    H->cvText(cv, cx, cy, CM[t->cmd].doc, C(JDH_C_DIM), FSM);
                    H->cvClip(cv, 0, LISTY, LASTW, VIEWH);
                }
            }
        }
    }
    if (op) h += cmdRow(cv, x + S(14), y + h - S(3), w - S(14), t->cmd, LB[t->lib].alias, 1, 0, draw);
    return h;
}

static void layout(JdhCanvas *cv, int w) {
    int y = 0;
    NRW = 0;
    int need = NIT * 2 + NLB + 1;
    if (need > CAPRW) {
        Row *n = (Row *)realloc(RW, sizeof(Row) * (size_t)need);
        if (!n) return;
        RW = n;
        CAPRW = need;
    }
    int k = 0, hh = LHU + S(10), gh = LHS + S(6), all = Q[0] || USEDONLY;
    for (int L = 0; L < NLB; L++) {
        if (all && !LB[L].n) {
            while (k < NIT && IT[k].lib == L) k++;
            continue;
        }
        RW[NRW++] = (Row){0, L, y, hh, 0};
        y += hh;
        for (int g = -1, gf = 0; k < NIT && IT[k].lib == L; k++) {
            if (IT[k].grp != g) {
                g = IT[k].grp;
                gf = !all && grpFold(L, g);
                RW[NRW++] = (Row){2, L, y, gh, g};
                y += gh;
            }
            if (gf) continue;
            int h = entRow(cv, S(18), 0, w - S(18) - S(14), &IT[k], 0);
            RW[NRW++] = (Row){1, k, y, h, 0};
            y += h;
        }
    }
    CONTH = y;
    DIRTY = 0;
}

static void clampTop(void) {
    int m = CONTH - VIEWH;
    if (TOP > m) TOP = m;
    if (TOP < 0) TOP = 0;
}

static void onDraw(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud;
    NHT = 0;
    JdhColor bg = C(JDH_C_BG), pn = C(JDH_C_PANEL), ln = C(JDH_C_LINE), tx = C(JDH_C_TEXT), dm = C(JDH_C_DIM),
             ac = C(JDH_C_ACCENT);
    FSM = H->cvFont(JDH_F_UI, S(12));
    LHU = H->cvLineH(cv, JDH_F_UI) + S(2);
    LHC = H->cvLineH(cv, JDH_F_CODE) + S(1);
    LHS = H->cvLineH(cv, FSM) + S(2);
    H->cvFill(cv, 0, 0, w, h, bg);
    int m = S(10), y = S(8);
    /* 머리: 검색 · 쓴 것만 */
    {
        const char *ul = T("USED");
        int uw = H->cvTextW(cv, ul, JDH_F_UI) + S(18), fh = LHU + S(8), fw = w - 2 * m - uw - S(6);
        H->cvRound(cv, m, y, fw, fh, S(5), pn, QF ? ac : ln);
        H->cvClip(cv, m + S(4), y, fw - S(26), fh);
        int ex = H->cvText(cv, m + S(8), y + S(4), Q[0] ? Q : T("SEARCH"), Q[0] ? tx : dm, JDH_F_UI);
        if (QF) {
            int cx = Q[0] ? ex + 1 : m + S(7);
            H->cvFill(cv, cx, y + S(5), S(1) > 0 ? S(1) : 1, fh - S(10), tx);
        }
        H->cvClip(cv, 0, 0, -1, -1);
        hit(m, y, fw, fh, A_SEARCH, 0);
        if (Q[0]) {
            H->cvText(cv, m + fw - S(18), y + S(4), "\xC3\x97", dm, JDH_F_UI);
            NHT--;
            hit(m + fw - S(24), y, S(24), fh, A_CLEAR, 0);
            hit(m, y, fw - S(24), fh, A_SEARCH, 0);
        }
        H->cvRound(cv, w - m - uw, y, uw, fh, S(5), USEDONLY ? ac : pn, USEDONLY ? ac : ln);
        H->cvText(cv, w - m - uw + S(9), y + S(4), ul, USEDONLY ? bg : tx, JDH_F_UI);
        hit(w - m - uw, y, uw, fh, A_USED, 0);
        y += fh + S(6);
        if (ISJB && AC && NLB && !Q[0] && !USEDONLY) {
            int any = 0;
            for (int i = 0; i < NLB; i++) any |= !LB[i].fold;
            const char *al = T(any ? "FOLD_ALL" : "OPEN_ALL");
            int aw = H->cvTextW(cv, al, FSM);
            H->cvText(cv, w - m - aw, y, al, dm, FSM);
            hit(w - m - aw - S(6), y - S(2), aw + S(12), LHS + S(4), A_ALL, any);
            y += LHS + S(4);
        } else y += S(2);
    }
    if (!ISJB || !AC || !NLB) {
        wrap(cv, m, y, w - 2 * m, T(!AC ? "NO_DATA" : !ISJB ? "NO_JB" : "NO_USE"), dm, JDH_F_UI, LHU, 1, 0);
        return;
    }
    /* 커서 줄의 명령 */
    if (CUR >= 0 && HEREOFF) {
        H->cvRound(cv, m, y, w - 2 * m, LHU + S(8), S(6), pn, ln);
        char b[200];
        snprintf(b, sizeof b, "\xE2\x96\xB8 %s  %s.%s", T("HERE"), LB[CURLIB].alias, CM[CUR].name);
        H->cvText(cv, m + S(8), y + S(4), b, dm, JDH_F_UI);
        hit(m, y, w - 2 * m, LHU + S(8), A_HERE, 0);
        y += LHU + S(14);
    } else if (CUR >= 0) {
        int iw = w - 2 * m - S(16), ch = cmdRow(cv, 0, 0, iw, CUR, LB[CURLIB].alias, 1, 1, 0) + LHS + S(8),
            mx = h * 45 / 100;
        if (ch > mx) ch = mx;
        H->cvRound(cv, m, y, w - 2 * m, ch, S(7), pn, ac);
        {
            char b[80];
            snprintf(b, sizeof b, "\xE2\x96\xBE %s", T("HERE"));
            H->cvText(cv, m + S(8), y + S(5), b, dm, FSM);
        }
        hit(m, y, w - 2 * m, LHS + S(5), A_HERE, 1);
        H->cvClip(cv, m, y, w - 2 * m, ch - S(3));
        int n0 = NHT;
        cmdRow(cv, m + S(8), y + LHS + S(2), iw, CUR, LB[CURLIB].alias, 1, 1, 1);
        H->cvClip(cv, 0, 0, -1, -1);
        for (int i = n0; i < NHT; i++)
            if (HT[i].y + HT[i].h > y + ch) HT[i].w = 0;
        y += ch + S(8);
    }
    LISTY = y;
    VIEWH = h - y;
    if (DIRTY || w != LASTW) {
        LASTW = w;
        layout(cv, w);
    }
    clampTop();
    if (!NRW) {
        wrap(cv, m, y, w - 2 * m, T("NONE"), dm, JDH_F_UI, LHU, 1, 0);
        return;
    }
    H->cvClip(cv, 0, LISTY, w, VIEWH);
    int n0 = NHT;
    for (int i = 0; i < NRW; i++) {
        Row *r = &RW[i];
        int ry = LISTY + r->y - TOP;
        if (ry + r->h < LISTY) continue;
        if (ry > h) break;
        if (r->kind == 0) {
            Lib *L = &LB[r->a];
            char b[160];
            H->cvFill(cv, 0, ry, w, r->h - S(2), pn);
            int fo = L->fold && !Q[0] && !USEDONLY;
            snprintf(b, sizeof b, "%s %s", fo ? "\xE2\x96\xB8" : "\xE2\x96\xBE", L->id);
            int ex = H->cvText(cv, m, ry + S(4), b, tx, JDH_F_BOLD);
            snprintf(b, sizeof b, "%s  \xC2\xB7  %d", L->alias, L->n);
            H->cvText(cv, ex + S(10), ry + S(4), b, dm, JDH_F_UI);
            continue;
        }
        if (r->kind == 2) {
            char g[12], b[24];
            grpName(r->g, g, sizeof g);
            snprintf(b, sizeof b, "%s %s", !Q[0] && !USEDONLY && grpFold(r->a, r->g) ? "\xE2\x96\xB8" : "\xE2\x96\xBE",
                     g);
            int ex = H->cvText(cv, S(10), ry + S(3), b, C(JDH_C_KEYWORD), FSM);
            H->cvFill(cv, ex + S(8), ry + r->h / 2, w - ex - S(22), 1, ln);
            continue;
        }
        Item *t = &IT[r->a];
        if (HOV == i) H->cvFill(cv, 0, ry, w, r->h, C(JDH_C_PANEL));
        /* 이 파일에 쓴 명령 */
        if (t->used) H->cvEllipse(cv, S(7), ry + S(3) + LHC / 2 - S(3), S(6), S(6), C(JDH_C_TYPE), JDH_NOCOLOR);
        if (t->cmd == CUR) H->cvFill(cv, 0, ry + S(2), S(3), r->h - S(4), ac);
        entRow(cv, S(18), ry, w - S(18) - S(14), t, 1);
    }
    H->cvClip(cv, 0, 0, -1, -1);
    for (int i = n0; i < NHT; i++)
        if (HT[i].y < LISTY) HT[i].w = 0;
    if (CONTH > VIEWH) {
        int th = VIEWH * VIEWH / CONTH;
        if (th < S(24)) th = S(24);
        H->cvRound(cv, w - S(8), LISTY + (int)((long long)(VIEWH - th) * TOP / (CONTH - VIEWH)), S(6), th, S(3),
                   C(JDH_C_DIM), JDH_NOCOLOR);
    }
}

static int rowAt(int y) {
    if (y < LISTY) return -1;
    int p = y - LISTY + TOP;
    for (int i = 0; i < NRW; i++)
        if (p >= RW[i].y && p < RW[i].y + RW[i].h) return i;
    return -1;
}

static void libOpen(const char *id, int on) {
    for (int i = 0; i < NOPENED; i++)
        if (!strcmp(OPENED[i], id)) {
            if (!on) {
                NOPENED--;
                memmove(OPENED[i], OPENED[i + 1], sizeof OPENED[0] * (size_t)(NOPENED - i));
            }
            return;
        }
    if (on && NOPENED < MAXL) snprintf(OPENED[NOPENED++], sizeof OPENED[0], "%s", id);
}

static void insertCmd(int ci) { /* 커서 자리에 예를 넣음 (고른 글이 있으면 바꿈) */
    const char *al = NULL;
    for (int i = 0; i < NLB; i++)
        if (!strcmp(LB[i].id, CM[ci].lib)) {
            al = LB[i].alias;
            break;
        }
    if (!al) return;
    char b[900];
    exText(&CM[ci], al, b, sizeof b, 1);
    H->uReplace(b);
    reload();
}

static void qChanged(void) {
    TOP = 0;
    itemsBuild();
}

static int onInput(const JdhInput *in, void *ud) {
    (void)ud;
    int x = in->x, y = in->y;
    switch (in->kind) {
        case JDH_IN_SIZE: DIRTY = 1; return 1;
        case JDH_IN_WHEEL:
            TOP -= in->wheel * S(60);
            clampTop();
            return 1;
        case JDH_IN_LEAVE:
            if (HOV != -1) {
                HOV = -1;
                return 1;
            }
            return 0;
        case JDH_IN_UP:
            if (DRAG >= 0) {
                DRAG = -1;
                return 1;
            }
            return 0;
        case JDH_IN_MOVE:
            if (DRAG >= 0) {
                int th = VIEWH * VIEWH / (CONTH ? CONTH : 1);
                if (th < S(24)) th = S(24);
                if (VIEWH > th) TOP = DRAG + (int)((long long)(y - DRAGY) * (CONTH - VIEWH) / (VIEWH - th));
                clampTop();
                return 1;
            }
            {
                int k = rowAt(y);
                if (k >= 0 && RW[k].kind != 1) k = -1;
                if (k != HOV) {
                    HOV = k;
                    return 1;
                }
                return 0;
            }
        case JDH_IN_DOWN:
            if (in->button != 1) return 0;
            {
                int was = QF;
                QF = 0;
                for (int i = NHT - 1; i >= 0; i--) {
                    Hit *t = &HT[i];
                    if (!t->w || x < t->x || y < t->y || x >= t->x + t->w || y >= t->y + t->h) continue;
                    if (t->act == A_SEARCH) QF = 1;
                    else if (t->act == A_CLEAR) {
                        Q[0] = 0;
                        QF = 1;
                        qChanged();
                    } else if (t->act == A_USED) {
                        USEDONLY = !USEDONLY;
                        qChanged();
                    } else if (t->act == A_INSERT) insertCmd(t->arg);
                    else if (t->act == A_HERE) HEREOFF = t->arg;
                    else if (t->act == A_ALL) {
                        for (int q = 0; q < NLB; q++) {
                            LB[q].fold = t->arg;
                            libOpen(LB[q].id, !t->arg);
                        }
                        NGF = 0;
                        TOP = 0;
                        itemsBuild();
                    }
                    return 1;
                }
                if (y >= LISTY && x >= in->w - S(12) && CONTH > VIEWH) {
                    DRAG = TOP;
                    DRAGY = y;
                    return 1;
                }
                int k = rowAt(y);
                if (k < 0) return was;
                if (RW[k].kind == 0) {
                    Lib *L = &LB[RW[k].a];
                    L->fold = !L->fold;
                    libOpen(L->id, !L->fold);
                    itemsBuild();
                } else if (RW[k].kind == 2) {
                    grpSet(RW[k].a, RW[k].g, !grpFold(RW[k].a, RW[k].g));
                    DIRTY = 1;
                } else {
                    int c = IT[RW[k].a].cmd;
                    OPENC = OPENC == c ? -1 : c;
                    DIRTY = 1;
                }
                return 1;
            }
        case JDH_IN_CHAR:
            if (!in->text || (in->mods & (JDH_MOD_CTRL | JDH_MOD_ALT))) return 0;
            if (strlen(Q) + strlen(in->text) < sizeof Q) {
                strcat(Q, in->text);
                QF = 1;
                qChanged();
            }
            return 1;
        case JDH_IN_KEY:
            if (in->key == JDH_K_BACK) {
                size_t n = strlen(Q);
                if (!n) return 0;
                while (n && ((unsigned char)Q[n - 1] & 0xC0) == 0x80) n--;
                if (n) n--;
                Q[n] = 0;
                qChanged();
                return 1;
            }
            if (in->key == JDH_K_ESC) {
                if (!Q[0] && !QF) return 0;
                Q[0] = 0;
                QF = 0;
                qChanged();
                return 1;
            }
            if (in->key == JDH_K_HOME) TOP = 0;
            else if (in->key == JDH_K_END) TOP = CONTH;
            else if (in->key == JDH_K_UP) TOP -= S(40);
            else if (in->key == JDH_K_DOWN) TOP += S(40);
            else if (in->key == JDH_K_PGUP) TOP -= VIEWH * 9 / 10;
            else if (in->key == JDH_K_PGDN) TOP += VIEWH * 9 / 10;
            else return 0;
            clampTop();
            return 1;
    }
    return 0;
}

static int WASSHOWN;

static void freeAll(void) { /* 접으면 모두 놓음 */
    dataFree();
    free(TXT);
    TXT = NULL;
    free(IT);
    IT = NULL;
    NIT = CAPIT = 0;
    free(RW);
    RW = NULL;
    NRW = CAPRW = 0;
    free(DOCT);
    DOCT = NULL;
    DOCFOR = CUR = CURLIB = OPENC = HOV = -1;
    NLB = 0;
#ifdef _WIN32
    _heapmin();
#endif
}

static void tick(void *ud) { /* 300 ms: 커서 줄 · 고친 글을 따라감 */
    (void)ud;
    int sh = H->cvShown(SIDE);
    if (sh && !WASSHOWN) {
        WASSHOWN = 1;
        reload();
        H->cvRedraw(SIDE);
        return;
    }
    if (!sh) {
        if (WASSHOWN) freeAll();
        WASSHOWN = 0;
        return;
    }
    if (!ISJB) return;
    char *u = H->uText();
    unsigned long s = 5381;
    for (const char *p = u; p && *p; p++) s = s * 33 ^ (unsigned char)*p;
    if (u) H->free(u);
    int a = 0, b = 0;
    H->uSelection(&a, &b);
    if (s != TSUM) {
        reload();
        H->cvRedraw(SIDE);
    } else if (b != CURPOS) {
        CURPOS = b;
        int w = CUR;
        curFind();
        if (w != CUR) H->cvRedraw(SIDE);
    }
}

static void onEvent(int ev, const char *arg, void *ud) {
    (void)arg;
    (void)ud;
    if (!H->cvShown(SIDE)) return;
    if (ev == JDH_EV_THEME) {
        DIRTY = 1;
        H->cvRedraw(SIDE);
        return;
    }
    if (ev == JDH_EV_TAB || ev == JDH_EV_OPEN || ev == JDH_EV_PROJECT) {
        TOP = 0;
        OPENC = -1;
        DOCFOR = -1;
        reload();
        H->cvRedraw(SIDE);
    }
}

static void toggle(void *ud) {
    (void)ud;
    H->cvShow(SIDE, !H->cvShown(SIDE));
}

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    H = h;
    if (!JDH_HAS_PORTABLE(h)) return 0;
    SCL = h->cvScale();
    if (SCL < 100) SCL = 100;
    SIDE = h->cvSide(T("TITLE"), "?", onDraw, onInput, NULL);
    if (!SIDE) return 0;
    h->uTimer(300, tick, NULL);
    h->uCommand(T("MENU"), "Ctrl+Shift+U", toggle, NULL);
    h->uOn(onEvent, NULL);
    return 1;
}

JDH_PLUGIN void jdh_plugin_stop(void) {}
