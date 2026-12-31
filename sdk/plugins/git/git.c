/* Git — 공식 플러그인 (기본으로 켜짐) — PC 에 설치된 git 을 뒤에서 실행 (uSpawn) · OS 공통 칸만 써서 Windows · 리눅스
 *   같은 소스
 *   왼쪽 도구 창: 브랜치 · ↑↓ · 바뀐 파일 (스테이지 · 차이) · 커밋 메시지 · ⋯ 메뉴 (Fetch · Pull · Push · 브랜치 ·
 *     원격 연결 · 가져오기 · 이름 · 이메일)
 *   프로젝트 트리 색 (uTreeMark) · 상태 줄 칸 (uStatusSlot) · 차이 탭 (cvTab)
 *   로그인 정보는 받지 않음 (Git 의 자격 증명 관리자) · force push · reset --hard · rebase 는 하지 않음
 *   jdh plugin build sdk/plugins/git --all */
#include "gt_ops.h" /* git 명령 (상태 · 커밋 · 올리기 · 원격 저장소) */
#ifdef _WIN32
#define GIT_DL "https://git-scm.com/download/win"
#elif defined(__APPLE__)
#define GIT_DL "https://git-scm.com/download/mac"
#else
#define GIT_DL "https://git-scm.com/download/linux"
#endif
static int drawTut(JdhCanvas *cv, int w, int y) { /* 설치 · 적용 안내 (단계마다 한 줄 머리 + 설명 줄) */
    int lh = H->cvLineH(cv, JDH_F_UI);
    (void)w;
    H->cvText(cv, 12, y, T("TUT_TITLE"), col(JDH_C_TEXT), JDH_F_BOLD);
    y += lh + 10;
    for (int k = 1; k <= 6; k++) {
        char key[16];
        snprintf(key, sizeof key, "TUT%d", k);
        const char *t = T(key);
        char line[400];
        int first = 1;
        while (*t) { /* 줄바꿈으로 나눔 · 첫 줄 = 굵게 · {link} = 그 단계의 링크 */
            const char *e = strchr(t, '\n');
            size_t n = e ? (size_t)(e - t) : strlen(t);
            if (n >= sizeof line) n = sizeof line - 1;
            memcpy(line, t, n);
            line[n] = 0;
            if (!strcmp(line, "{dl}")) linkText(cv, 30, y, GIT_DL, GIT_DL);
            else if (!strcmp(line, "{gh}")) linkText(cv, 30, y, "https://github.com/new", "https://github.com/new");
            else
                H->cvText(cv, first ? 12 : 30, y, line, first ? col(JDH_C_TEXT) : col(JDH_C_DIM),
                          first ? JDH_F_BOLD : JDH_F_UI);
            y += lh + 3;
            first = 0;
            t += n;
            if (*t == '\n') t++;
        }
        y += 8;
    }
    button(cv, HIT_BACK, 12, y, T("TUT_BACK"), 0);
    return y + lh + 18;
}

static void drawPanel(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud;
    int lh = H->cvLineH(cv, JDH_F_UI);
    rowH = lh + 8;
    NRW = 0;
    box(HIT_REFRESH, 0, 0, 0, 0);
    box(HIT_MORE, 0, 0, 0, 0);
    box(HIT_INIT, 0, 0, 0, 0);
    box(HIT_CLONE, 0, 0, 0, 0);
    box(HIT_RECHECK, 0, 0, 0, 0);
    box(HIT_MSG, 0, 0, 0, 0);
    box(HIT_COMMIT, 0, 0, 0, 0);
    box(HIT_PUSH, 0, 0, 0, 0);
    box(HIT_TUT, 0, 0, 0, 0);
    box(HIT_BACK, 0, 0, 0, 0);
    NLK = 0;
    int y = 10;
    if (TUT) {
        H->cvClip(cv, 0, 0, w, h);
        y = drawTut(cv, w, y - SCROLL);
        goto foot;
    }
    if (STATE == ST_NOPROJ || STATE == ST_UNKNOWN) {
        H->cvText(cv, 12, y, T("NOPROJ"), col(JDH_C_DIM), JDH_F_UI);
        y += lh + 14;
        button(cv, HIT_CLONE, 12, y, T("CLONE"), 0);
        y += lh + 18;
        button(cv, HIT_TUT, 12, y, T("TUT"), 0);
        goto foot;
    }
    if (STATE == ST_NOGIT) {
        H->cvText(cv, 12, y, T("NOGIT"), col(JDH_C_ERROR), JDH_F_BOLD);
        y += lh + 4;
        H->cvText(cv, 12, y, T("NOGIT2"), col(JDH_C_DIM), JDH_F_UI);
        y += lh + 4;
        linkText(cv, 12, y, GIT_DL, GIT_DL);
        y += lh + 14;
        button(cv, HIT_RECHECK, 12, y, T("RECHECK"), 1);
        y += lh + 18;
        button(cv, HIT_TUT, 12, y, T("TUT"), 0);
        goto foot;
    }
    if (STATE == ST_NOREPO) {
        H->cvText(cv, 12, y, T("NOREPO"), col(JDH_C_DIM), JDH_F_UI);
        y += lh + 14;
        button(cv, HIT_INIT, 12, y, T("INIT"), 1);
        y += lh + 18;
        button(cv, HIT_CLONE, 12, y, T("CLONE"), 0);
        y += lh + 18;
        button(cv, HIT_TUT, 12, y, T("TUT"), 0);
        goto foot;
    }
    { /* 머리: ⎇ 브랜치 ↑ ↓ · ↻ · ⋯ */
        char b[300];
        if (AHEAD || BEHIND) snprintf(b, sizeof b, "⎇ %s   ↑%d ↓%d", BRANCH, AHEAD, BEHIND);
        else snprintf(b, sizeof b, "⎇ %s", BRANCH[0] ? BRANCH : "?");
        H->cvText(cv, 12, y, b, col(JDH_C_TEXT), JDH_F_BOLD);
        int bx = w - 12 - 24;
        H->cvText(cv, bx + 6, y, "⋯", col(JDH_C_DIM), JDH_F_BOLD);
        box(HIT_MORE, bx, y - 4, 24, lh + 8);
        bx -= 28;
        H->cvText(cv, bx + 6, y, "↻", BUSY ? col(JDH_C_ACCENT) : col(JDH_C_DIM), JDH_F_BOLD);
        box(HIT_REFRESH, bx, y - 4, 24, lh + 8);
        y += lh + 12;
        H->cvFill(cv, 0, y - 6, w, 1, col(JDH_C_LINE));
    }
    { /* 아래: 커밋 메시지 · 단추 (자리를 먼저) */
        int mh = lh * 3 + 12, by = h - (mh + lh + 24 + (INFO[0] ? lh + 8 : 0));
        listTop = y;
        listBot = by - 6;
        /* 목록 */
        H->cvClip(cv, 0, listTop, w, listBot - listTop);
        int ry = listTop - SCROLL, nst = 0, nch = 0;
        for (int i = 0; i < NF; i++) {
            if (F[i].x != ' ' && F[i].x != '?') nst++;
            if (F[i].y != ' ' || F[i].x == '?') nch++;
        }
        if (!NF) {
            H->cvText(cv, 12, ry + 4, T("CLEAN"), col(JDH_C_DIM), JDH_F_UI);
            ry += rowH;
        }
        for (int sec = 0; sec < 2; sec++) {
            int n = sec ? nch : nst;
            if (!n) continue;
            char hb[120];
            snprintf(hb, sizeof hb, "%s  %d", sec ? T("CHANGES") : T("STAGED"), n);
            H->cvText(cv, 12, ry + 4, hb, col(JDH_C_DIM), JDH_F_BOLD);
            if (NRW < 4096) RW[NRW++] = (Row){R_HEAD, -1, !sec, ry};
            ry += rowH;
            for (int i = 0; i < NF; i++) {
                const GF *f = &F[i];
                int inSec = sec ? (f->y != ' ' || f->x == '?') : (f->x != ' ' && f->x != '?');
                if (!inSec) continue;
                JdhColor c = stCol(f, !sec);
                H->cvFrame(cv, 14, ry + (rowH - 14) / 2, 14, 14, col(JDH_C_DIM));
                if (!sec) H->cvFill(cv, 17, ry + (rowH - 14) / 2 + 3, 8, 8, col(JDH_C_ACCENT));
                char L[4] = {isConflict(f) ? '!' : sec ? (f->x == '?' ? 'U' : f->y) : f->x, 0};
                H->cvText(cv, 36, ry + 4, L, c, JDH_F_BOLD);
                H->cvText(cv, 56, ry + 4, f->path, c, JDH_F_UI);
                if (NRW < 4096) RW[NRW++] = (Row){R_FILE, i, !sec, ry};
                ry += rowH;
            }
        }
        int maxS = ry + SCROLL - listBot;
        if (SCROLL > 0 && maxS < 0) SCROLL = 0;
        H->cvClip(cv, 0, 0, -1, -1);
        y = by;
        H->cvFill(cv, 0, y - 6, w, 1, col(JDH_C_LINE));
        H->cvRound(cv, 12, y, w - 24, mh, 5, col(JDH_C_BG), CMSGF ? col(JDH_C_ACCENT) : col(JDH_C_LINE));
        box(HIT_MSG, 12, y, w - 24, mh);
        H->cvClip(cv, 14, y + 2, w - 28, mh - 4);
        if (CMSG[0]) {
            int ly = y + 6;
            char ln[2048];
            const char *q = CMSG;
            while (*q) {
                const char *e = strchr(q, '\n');
                size_t L = e ? (size_t)(e - q) : strlen(q);
                snprintf(ln, sizeof ln, "%.*s", (int)L, q);
                int ex = H->cvText(cv, 20, ly, ln, col(JDH_C_TEXT), JDH_F_UI);
                if (!e && CMSGF) H->cvFill(cv, ex + 1, ly, 2, lh, col(JDH_C_ACCENT));
                ly += lh;
                if (!e) break;
                q = e + 1;
                if (!*q && CMSGF) H->cvFill(cv, 20, ly, 2, lh, col(JDH_C_ACCENT));
            }
        } else {
            H->cvText(cv, 20, y + 6, T("MSGHINT"), col(JDH_C_DIM), JDH_F_UI);
            if (CMSGF) H->cvFill(cv, 19, y + 6, 2, lh, col(JDH_C_ACCENT));
        }
        H->cvClip(cv, 0, 0, -1, -1);
        y += mh + 8;
        char cb[80];
        snprintf(cb, sizeof cb, "%s", nst ? T("COMMIT") : T("COMMITALL"));
        button(cv, HIT_COMMIT, 12, y, cb, CMSG[0] && NF);
        if (AHEAD) snprintf(cb, sizeof cb, "Push ↑%d", AHEAD);
        else snprintf(cb, sizeof cb, "Push");
        /* 올릴 커밋이 있으면 색 단추 */
        button(cv, HIT_PUSH, HIT_COMMIT[0] + HIT_COMMIT[2] + 8, y, cb, !NF && !NOCOMMIT && (AHEAD || !UPSTREAM[0]));
        y += lh + 18;
    }
foot:
    box(HIT_CANCEL, 0, 0, 0, 0);
    if (SLOW && !TUT)
        button(cv, HIT_CANCEL, w - 32 - H->cvTextW(cv, T("CANCEL"), JDH_F_UI), h - 2 * lh - 24, T("CANCEL"), 0);
    if (INFO[0]) {
        H->cvClip(cv, 0, 0, w, h);
        H->cvText(cv, 12, h - lh - 8, INFO, INFOERR ? col(JDH_C_ERROR) : col(JDH_C_DIM), JDH_F_UI);
        H->cvClip(cv, 0, 0, -1, -1);
    }
}

static size_t u8back(const char *s, size_t n) {
    if (!n) return 0;
    n--;
    while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    return n;
}

static int inPanel(const JdhInput *in, void *ud) {
    (void)ud;
    if (in->kind == JDH_IN_WHEEL) {
        SCROLL -= in->wheel * rowH * 3;
        if (SCROLL < 0) SCROLL = 0;
        return 1;
    }
    if (in->kind == JDH_IN_DOWN) {
        int x = in->x, y = in->y;
        CMSGF = inBox(HIT_MSG, x, y);
        if (inBox(HIT_CANCEL, x, y)) {
            if (SPID) {
                CANCELED = 1;
                H->uSpawnKill(SPID);
            }
            return 1;
        }
        if (inBox(HIT_REFRESH, x, y)) {
            detect();
            return 1;
        }
        if (inBox(HIT_MORE, x, y)) {
            H->uMenu(T("MORE"), pickMore, NULL);
            return 1;
        }
        if (inBox(HIT_INIT, x, y)) {
            doInit();
            return 1;
        }
        if (inBox(HIT_CLONE, x, y)) {
            doClone();
            return 1;
        }
        if (inBox(HIT_RECHECK, x, y)) {
            HAVEGIT = -1;
            detect();
            return 1;
        }
        for (int k = 0; k < NLK; k++)
            if (inBox(HIT_LINK[k], x, y)) {
                openUrl(LINKU[k]);
                return 1;
            }
        if (inBox(HIT_TUT, x, y)) {
            TUT = 1;
            SCROLL = 0;
            return 1;
        }
        if (inBox(HIT_BACK, x, y)) {
            TUT = 0;
            SCROLL = 0;
            HAVEGIT = -1;
            detect();
            return 1;
        }
        if (inBox(HIT_COMMIT, x, y)) {
            doCommit();
            return 1;
        }
        if (inBox(HIT_PUSH, x, y)) {
            if (NOCOMMIT) info(0, "%s", T("PUSHFIRST"));
            else doPush();
            return 1;
        }
        if (y >= listTop && y < listBot)
            for (int r = 0; r < NRW; r++)
                if (RW[r].kind == R_FILE && y >= RW[r].y && y < RW[r].y + rowH) {
                    if (in->button == 3) {
                        FMIDX = RW[r].idx;
                        FMSTAGED = RW[r].staged;
                        H->uMenu(T("FILEMENU"), pickFile, NULL);
                    } else if (x < 32) stageToggle(RW[r].idx, RW[r].staged);
                    else showDiff(RW[r].idx, RW[r].staged);
                    return 1;
                }
        return 1;
    }
    if (!CMSGF) return 0;
    size_t n = strlen(CMSG);
    if (in->kind == JDH_IN_CHAR && in->text) {
        size_t k = strlen(in->text);
        if ((unsigned char)in->text[0] >= 32 && n + k < sizeof CMSG) memcpy(CMSG + n, in->text, k + 1);
        return 1 | JDH_EAT;
    }
    if (in->kind == JDH_IN_KEY) {
        if (in->key == JDH_K_ENTER && (in->mods & JDH_MOD_CTRL)) {
            doCommit();
            return 1 | JDH_EAT;
        }
        if (in->key == JDH_K_ENTER) {
            if (n + 1 < sizeof CMSG) {
                CMSG[n] = '\n';
                CMSG[n + 1] = 0;
            }
            return 1 | JDH_EAT;
        }
        if (in->key == JDH_K_BACK && n) {
            CMSG[u8back(CMSG, n)] = 0;
            return 1 | JDH_EAT;
        }
        if (in->key == JDH_K_ESC) {
            CMSGF = 0;
            return 1;
        }
        if ((in->mods & JDH_MOD_CTRL) && in->key == 'V' && H->uClipGet) {
            char *c = H->uClipGet();
            if (c) {
                size_t k = strlen(c);
                if (n + k < sizeof CMSG) memcpy(CMSG + n, c, k + 1);
                H->free(c);
            }
            return 1 | JDH_EAT;
        }
    }
    return 0;
}

static void drawTab(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud;
    int lh = H->cvLineH(cv, JDH_F_CODE);
    H->cvFill(cv, 0, 0, w, h, col(JDH_C_BG));
    H->cvText(cv, 12, 8, DIFFPATH, col(JDH_C_TEXT), JDH_F_BOLD);
    int y = 8 + H->cvLineH(cv, JDH_F_BOLD) + 8;
    H->cvFill(cv, 0, y - 4, w, 1, col(JDH_C_LINE));
    if (!DIFF) return;
    int ln = 0;
    char b[2048];
    for (const char *q = DIFF; *q && y < h; ln++) {
        const char *e = strchr(q, '\n');
        size_t L = e ? (size_t)(e - q) : strlen(q);
        if (L && q[L - 1] == '\r') L--;
        if (ln >= DTOP) {
            snprintf(b, sizeof b, "%.*s", (int)(L < 2000 ? L : 2000), q);
            for (char *t = b; *t; t++)
                if (*t == '\t') *t = ' ';
            JdhColor c = col(JDH_C_TEXT);
            if (!strncmp(b, "+++", 3) || !strncmp(b, "---", 3) || !strncmp(b, "diff ", 5) || !strncmp(b, "index ", 6) ||
                !strncmp(b, "new file", 8))
                c = col(JDH_C_DIM);
            else if (b[0] == '+') {
                c = RGB(115, 201, 145);
                H->cvAlpha(cv, 0, y, w, lh, RGB(115, 201, 145), 28);
            } else if (b[0] == '-') {
                c = RGB(240, 98, 98);
                H->cvAlpha(cv, 0, y, w, lh, RGB(240, 98, 98), 28);
            } else if (!strncmp(b, "@@", 2)) c = col(JDH_C_ACCENT);
            H->cvText(cv, 12, y, b, c, JDH_F_CODE);
            y += lh;
        }
        if (!e) break;
        q = e + 1;
    }
}

static int inTab(const JdhInput *in, void *ud) {
    (void)ud;
    if (in->kind == JDH_IN_WHEEL) {
        DTOP -= in->wheel * 3;
        if (DTOP < 0) DTOP = 0;
        return 1;
    }
    return 0;
}

/* ── 사건 · 시작 ── */
static void tick(void *ud) {
    (void)ud;
    if (TIMER) {
        H->uTimerStop(TIMER);
        TIMER = 0;
    }
    statusRead();
}

static void later(void) {
    if (TIMER) H->uTimerStop(TIMER);
    TIMER = H->uTimer(400, tick, NULL);
} /* 저장을 몰아서 한 번 */

static void onEvent(int ev, const char *arg, void *ud) {
    (void)ud;
    if (ev == JDH_EV_PROJECT) {
        snprintf(PROJ, sizeof PROJ, "%s", arg ? arg : "");
        ROOT[0] = 0;
        STATE = ST_UNKNOWN;
        freeFiles();
        clearMarks();
        detect();
    } else if (ev == JDH_EV_SAVE || ev == JDH_EV_FOCUS) {
        if (STATE == ST_OK) later();
        else if (STATE == ST_NOREPO && ev == JDH_EV_FOCUS) detect();
    }
}

static void openPanel(void *ud) {
    (void)ud;
    H->cvShow(PANEL, 1);
    if (STATE != ST_NOGIT) detect();
}

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    H = h;
    if (!JDH_HAS_PORTABLE(h)) return 0;
#ifdef _WIN32
    _putenv(
        "GIT_TERMINAL_PROMPT=0"); /* 비밀번호를 터미널에서 묻지 않음 (창이 없어 멈춤) — 자격 증명 관리자 창은 그대로 */
#else
    setenv("GIT_TERMINAL_PROMPT", "0", 1);
#endif
    PANEL = h->cvPanel(T("PANEL"), jdhVerAtLeast__(h, 0, 10, 4, 0) ? "@git" : "G", drawPanel, inPanel,
                       NULL); /* "@git" = Dev. 가 그리는 Git 로고 (0.10.4 부터) */
    TAB = h->cvTab(T("DIFF"), drawTab, inTab, NULL);
    h->uCommand(T("MENU"), "Ctrl+Shift+G", openPanel, NULL);
    h->uCommand(T("CLONE"), NULL, cmdClone, NULL);
    h->uDoc("Git", T("DOC"));
    h->uOn(onEvent, NULL);
    const char *p = h->uProject ? h->uProject() : NULL;
    if (p && *p) {
        snprintf(PROJ, sizeof PROJ, "%s", p);
        detect();
    } else STATE = ST_NOPROJ;
    return 1;
}

JDH_PLUGIN void jdh_plugin_stop(void) { clearMarks(); }
