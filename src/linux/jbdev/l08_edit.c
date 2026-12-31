/* l08_edit.c — 편집 명령 · 찾기
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void typeText(const char *s, size_t n);

static void replaceRange(size_t a, size_t b, const char *t, size_t n, size_t newCur) {
    int wm = MODIFIED;
    UNGROUP++;
    if (b > a) edDel(a, b - a, CUR);
    if (n) edIns(a, t, n, CUR);
    UNGROUP++;
    CUR = newCur > blen() ? blen() : newCur;
    SEL = (size_t)-1;
    WANTCOL = -1;
    ensureVisible();
    redrawAll();
    if (wm != MODIFIED) {
        title();
        paintTabs();
    }
}

static void eachLine(int mode) { /* 0 = 주석 켜기/끄기 · 1 = 들여쓰기 · 2 = 내어쓰기 */
    size_t a, b;
    lineRange(&a, &b);
    char *t = bcopy_(a, b);
    size_t n = b - a, cap = n * 2 + 64;
    char *o = xmalloc(cap);
    size_t on = 0;
    int allCom = 1;
    for (char *ln = t; ln < t + n;) {
        char *e = memchr(ln, '\n', (size_t)(t + n - ln));
        char *q = ln;
        while (q < (e ? e : t + n) && (*q == ' ' || *q == '\t')) q++;
        if (q < (e ? e : t + n) && strncmp(q, "//", 2)) allCom = 0;
        ln = e ? e + 1 : t + n;
    }
    for (char *ln = t; ln < t + n;) {
        char *e = memchr(ln, '\n', (size_t)(t + n - ln));
        char *end = e ? e : t + n;
        char *q = ln;
        while (q < end && (*q == ' ' || *q == '\t')) q++;
        if (on + (size_t)(end - ln) + 16 > cap) {
            cap = cap * 2 + (size_t)(end - ln) + 16;
            o = xrealloc(o, cap);
        }
        if (mode == 1 && q < end) {
            memcpy(o + on, "    ", 4);
            on += 4;
            memcpy(o + on, ln, (size_t)(end - ln));
            on += (size_t)(end - ln);
        } else if (mode == 2) {
            int k = 0;
            char *r = ln;
            while (k < 4 && r < end && *r == ' ') {
                r++;
                k++;
            }
            if (!k && r < end && *r == '\t') r++;
            memcpy(o + on, r, (size_t)(end - r));
            on += (size_t)(end - r);
        } else if (mode == 0 && q < end) {
            memcpy(o + on, ln, (size_t)(q - ln));
            on += (size_t)(q - ln);
            if (allCom) {
                char *r = q + 2;
                if (r < end && *r == ' ') r++;
                memcpy(o + on, r, (size_t)(end - r));
                on += (size_t)(end - r);
            } else {
                memcpy(o + on, "// ", 3);
                on += 3;
                memcpy(o + on, q, (size_t)(end - q));
                on += (size_t)(end - q);
            }
        } else {
            memcpy(o + on, ln, (size_t)(end - ln));
            on += (size_t)(end - ln);
        }
        if (e) o[on++] = '\n';
        ln = e ? e + 1 : t + n;
    }
    int keepSel = hasSelD();
    replaceRange(a, b, o, on, a + on - (on && o[on - 1] == '\n' && b < blen() ? 1 : 0));
    if (keepSel) {
        SEL = a;
        redrawAll();
    }
    free(t);
    free(o);
}

static void moveLine(int dir) {
    size_t a, b;
    lineRange(&a, &b);
    int la = lineOf(a), lb = lineOf(b > a ? b - 1 : a);
    if (dir < 0 && la == 0) return;
    if (dir > 0 && lb + 1 >= B.nl) return;
    size_t oa = dir < 0 ? B.ls[la - 1] : a, ob = dir < 0 ? b : (lb + 2 < B.nl ? B.ls[lb + 2] : blen());
    char *blk = bcopy_(a, b), *other = dir < 0 ? bcopy_(oa, a) : bcopy_(b, ob);
    size_t bn = b - a, on2 = dir < 0 ? a - oa : ob - b;
    int noNl1 = bn && blk[bn - 1] != '\n', noNl2 = on2 && other[on2 - 1] != '\n';
    char *o = xmalloc(bn + on2 + 2);
    size_t n = 0, col = CUR - a;
    if (dir < 0) {
        memcpy(o, blk, bn);
        n = bn;
        if (noNl1) o[n++] = '\n';
        memcpy(o + n, other, on2 - (noNl1 ? 1 : 0));
        n += on2 - (noNl1 ? 1 : 0);
        replaceRange(oa, b, o, n, oa + col);
    } else {
        memcpy(o, other, on2);
        n = on2;
        if (noNl2) o[n++] = '\n';
        size_t at = n;
        memcpy(o + n, blk, bn - (noNl2 ? 1 : 0));
        n += bn - (noNl2 ? 1 : 0);
        replaceRange(a, ob, o, n, a + at + col);
    }
    free(blk);
    free(other);
    free(o);
}

static void findNext(void) {
    if (!INTEXT[0] || CURD < 0) return;
    size_t n = blen(), m = strlen(INTEXT);
    if (m > n) return;
    for (size_t k = 0; k < n; k++) {
        size_t p = (CUR + k + (hasSelD() ? 1 : 0)) % n;
        if (p + m > n) continue;
        size_t j = 0;
        while (j < m && bat(p + j) == INTEXT[j]) j++;
        if (j == m) {
            SEL = p;
            CUR = p + m;
            ensureVisible();
            redrawAll();
            return;
        }
    }
    snprintf(STATUSMSG, sizeof STATUSMSG, "찾지 못했습니다: %s", INTEXT);
    drawStatus();
    STATUSMSG[0] = 0;
}

static char FINDTXT[1024];

static void inConfirm(void) {
    char *t = INTEXT;
    while (*t == ' ') t++;
    size_t L = strlen(t);
    while (L && t[L - 1] == ' ') t[--L] = 0;
    if (INCMD == 700) {
        INON = 0;
        paintAll();
        plAskDone(t);
        return;
    } /* 플러그인 uAsk (C_PASK) */
    if (INCMD == C_FIND) {
        snprintf(FINDTXT, sizeof FINDTXT, "%s", t);
        INON = 0;
        paintAll();
        snprintf(INTEXT, sizeof INTEXT, "%s", FINDTXT);
        findNext();
        return;
    }
    if (INCMD == C_DELETE) {
        INON = 0;
        cmdRun_(C_DELETE);
        return;
    }
    if (INCMD == C_OPENDIR) {
        char pth[4200];
        const char *hm = getenv("HOME");
        if (t[0] == '~' && hm) snprintf(pth, sizeof pth, "%s%s", hm, t + 1);
        else snprintf(pth, sizeof pth, "%s", t);
        struct stat st;
        if (stat(pth, &st) || !S_ISDIR(st.st_mode)) {
            snprintf(INHINT, sizeof INHINT, "폴더가 없습니다: %s", pth);
            inPaint();
            return;
        }
        INON = 0;
        projSwitch(pth);
        return;
    }
    if (INCMD == C_NEWPROJ) {
        if (!nameOk(t) || strchr(t, '/')) {
            snprintf(INHINT, sizeof INHINT, "쓸 수 없는 이름입니다: %s", t);
            inPaint();
            return;
        }
        INON = 0;
        newProject(t);
        return;
    }
    if (INCMD == C_GOTO) {
        int l = atoi(t);
        if (l < 1 || l > B.nl) {
            snprintf(INHINT, sizeof INHINT, "줄 번호 (1 ~ %d)", B.nl);
            inPaint();
            return;
        }
        INON = 0;
        CUR = B.ls[l - 1];
        SEL = (size_t)-1;
        TOP = l - 1 - rows() / 2;
        if (TOP < 0) TOP = 0;
        paintAll();
        return;
    }
    if (!nameOk(t)) {
        snprintf(INHINT, sizeof INHINT, "쓸 수 없는 이름입니다: %s", t);
        inPaint();
        return;
    }
    char path[8300];
    if (INCMD == C_RENAME) {
        const char *src = TN[TREESEL].path;
        char dir[4096];
        snprintf(dir, sizeof dir, "%s", src);
        char *sl = strrchr(dir, '/');
        if (sl) *sl = 0;
        /* / 가 있으면 프로젝트 기준 (= 옮기기) */
        if (strchr(t, '/')) snprintf(path, sizeof path, "%s/%s", PROJDIR, t);
        else snprintf(path, sizeof path, "%s/%s", dir, t);
        if (access(path, F_OK) == 0) {
            snprintf(INHINT, sizeof INHINT, "이미 있는 이름입니다: %s", t);
            inPaint();
            return;
        }
        if (rename(src, path)) {
            snprintf(INHINT, sizeof INHINT, "%s", strerror(errno));
            inPaint();
            return;
        }
        for (int i = 0; i < NDOC; i++) {
            char **pp = i == CURD ? &PATH : &DOCS[i].path;
            size_t sn = strlen(src);
            if (*pp && !strncmp(*pp, src, sn) && ((*pp)[sn] == 0 || (*pp)[sn] == '/')) {
                char *np = xmalloc(strlen(path) + strlen(*pp) - sn + 1);
                sprintf(np, "%s%s", path, *pp + sn);
                free(*pp);
                *pp = np;
            }
        }
        logf_("[jbdev] 이름·이동: %s → %s", relPath(src), relPath(path));
        INON = 0;
        treeReload();
        title();
        paintAll();
        return;
    }
    snprintf(path, sizeof path, "%s/%s", treeDirSel(), t);
    if (access(path, F_OK) == 0) {
        snprintf(INHINT, sizeof INHINT, "이미 있는 이름입니다: %s", t);
        inPaint();
        return;
    }
    if (INCMD == C_NEWDIR) {
        if (mkdir(path, 0755)) {
            snprintf(INHINT, sizeof INHINT, "%s", strerror(errno));
            inPaint();
            return;
        }
        INON = 0;
        treeReload();
        paintAll();
        return;
    }
    FILE *f = fopen(path, "wb");
    if (!f) {
        snprintf(INHINT, sizeof INHINT, "%s", strerror(errno));
        inPaint();
        return;
    }
    /* .jb 는 뼈대 */
    if (strlen(t) > 3 && !strcmp(t + strlen(t) - 3, ".jb")) fputs("Use jawbreaker call jaw;\n\nrun{\n    \n}\n", f);
    fclose(f);
    INON = 0;
    treeReload();
    openDoc(path);
}

static void inKeyCtl(KeySym ks, unsigned st, const char *txt, int tn);

static void inKey(KeySym ks, const char *txt, int tn) { inKeyCtl(ks, 0, txt, tn); }

static void inKeyCtl(KeySym ks, unsigned st, const char *txt, int tn) {
    if ((st & ControlMask) && (ks == XK_a || ks == XK_A)) {
        INALL = 1;
        INCUR = strlen(INTEXT);
        paintAll();
        return;
    }
    if (INALL &&
        (ks == XK_BackSpace || ks == XK_Delete || (tn > 0 && (unsigned char)txt[0] >= 0x20 && !(st & ControlMask)))) {
        INTEXT[0] = 0;
        INCUR = 0;
        INALL = 0;
        if (ks == XK_BackSpace || ks == XK_Delete) {
            paintAll();
            return;
        }
    }
    INALL = 0;
    if (st & ControlMask) return;
    size_t n = strlen(INTEXT);
    switch (ks) {
        case XK_Escape: inClose(); return;
        case XK_Return:
        case XK_KP_Enter: inConfirm(); return;
        case XK_BackSpace:
            if (INCUR) {
                size_t p = INCUR - 1;
                while (p > 0 && ((unsigned char)INTEXT[p] & 0xC0) == 0x80) p--;
                memmove(INTEXT + p, INTEXT + INCUR, n - INCUR + 1);
                INCUR = p;
            }
            break;
        case XK_Delete:
            if (INCUR < n) {
                size_t p = INCUR + 1;
                while (p < n && ((unsigned char)INTEXT[p] & 0xC0) == 0x80) p++;
                memmove(INTEXT + INCUR, INTEXT + p, n - p + 1);
            }
            break;
        case XK_Left:
            if (INCUR) {
                INCUR--;
                while (INCUR > 0 && ((unsigned char)INTEXT[INCUR] & 0xC0) == 0x80) INCUR--;
            }
            break;
        case XK_Right:
            if (INCUR < n) {
                INCUR++;
                while (INCUR < n && ((unsigned char)INTEXT[INCUR] & 0xC0) == 0x80) INCUR++;
            }
            break;
        case XK_Home: INCUR = 0; break;
        case XK_End: INCUR = n; break;
        default:
            if (tn > 0 && (unsigned char)txt[0] >= 0x20 && n + (size_t)tn < sizeof INTEXT - 1) {
                memmove(INTEXT + INCUR + tn, INTEXT + INCUR, n - INCUR + 1);
                memcpy(INTEXT + INCUR, txt, (size_t)tn);
                INCUR += (size_t)tn;
            } else return;
    }
    INHINT[0] = 0;
    paintAll();
}

static void treeReload(void) { /* 열린 폴더는 그대로 */
    char **open = NULL;
    int no = 0;
    for (int i = 0; i < NTN; i++)
        if (TN[i].dir && TN[i].open && TN[i].path) {
            open = xrealloc(open, sizeof(char *) * (no + 1));
            open[no++] = strdup(TN[i].path);
        }
    int docsOpen = 0;
    for (int i = 0; i < NTN; i++)
        if (TN[i].doc && TN[i].dir) docsOpen = TN[i].open;
    for (int i = 0; i < NTN; i++) {
        free(TN[i].name);
        free(TN[i].path);
    }
    NTN = 0;
    TREESEL = -1;
    treeBuild();
    for (int i = 0; i < NTN; i++) {
        if (TN[i].doc && TN[i].dir) TN[i].open = docsOpen;
        if (!TN[i].dir || !TN[i].path) continue;
        for (int k = 0; k < no; k++)
            if (!strcmp(open[k], TN[i].path)) TN[i].open = 1;
    }
    for (int k = 0; k < no; k++) free(open[k]);
    free(open);
}
