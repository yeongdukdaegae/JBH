/* l10_keys.c — 선택 · 클립보드 · 키보드
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 입력 · 선택 · 되돌리기 · 클립보드 ================= */
static size_t selA(void) { return SEL < CUR ? SEL : CUR; }

static size_t selB(void) { return SEL < CUR ? CUR : SEL; }

static char *bcopy_(size_t a, size_t b) {
    char *t = xmalloc(b - a + 1);
    for (size_t i = a; i < b; i++) t[i - a] = bat(i);
    t[b - a] = 0;
    return t;
}

/* 되돌리기: 넣기 · 지우기 기록 (이어 친 글자는 한 묶음) */
static void unPush(int ins, size_t pos, const char *t, size_t n, size_t cb, size_t ca) {
    for (int i = UNPOS; i < NUN; i++) free(UN[i].t); /* 다시 하기 기록은 버림 */
    NUN = UNPOS;
    if (NUN == UNCAP) {
        UNCAP = UNCAP ? UNCAP * 2 : 256;
        UN = xrealloc(UN, sizeof(Undo) * UNCAP);
    }
    Undo *u = &UN[NUN++];
    u->ins = ins;
    u->pos = pos;
    u->n = n;
    u->t = xmalloc(n + 1);
    memcpy(u->t, t, n);
    u->curBefore = cb;
    u->curAfter = ca;
    u->group = UNGROUP;
    UNPOS = NUN;
}

static void edIns(size_t p, const char *t, size_t n, size_t cb) {
    binsert(p, t, n);
    unPush(1, p, t, n, cb, p + n);
}

static void edDel(size_t p, size_t n, size_t cb) {
    if (RO) return;
    char *t = bcopy_(p, p + n);
    bdelete(p, n);
    unPush(0, p, t, n, cb, p);
    free(t);
}

static void redrawEdit(int wasMod) {
    BLINK = 1;
    blinkAt = nowMs();
    ensureVisible();
    redrawAll();
    if (wasMod != MODIFIED) {
        title();
        paintTabs();
    }
}

static void delSel(void) {
    if (!hasSel()) {
        SEL = (size_t)-1;
        return;
    }
    size_t a = selA(), b = selB();
    edDel(a, b - a, CUR);
    CUR = a;
    SEL = (size_t)-1;
}

static void typeText(const char *s, size_t n) {
    if (RO) {
        snprintf(STATUSMSG, sizeof STATUSMSG, "읽기 전용 (내장 설명서) — 고칠 수 없습니다");
        drawStatus();
        STATUSMSG[0] = 0;
        return;
    }
    int wm = MODIFIED, nl0 = B.nl, l = lineOf(CUR), had = hasSel();
    double t = nowMs();
    int word = n == 1 && s[0] != '\n' && s[0] != ' ';
    /* 글자를 이어 치면 한 번에 되돌림 */
    if (had || !word || t - lastTypeAt > 1000 || NUN == 0 || !UN[NUN - 1].ins || UN[NUN - 1].pos + UN[NUN - 1].n != CUR)
        UNGROUP++;
    lastTypeAt = t;
    delSel();
    edIns(CUR, s, n, CUR);
    CUR += n;
    WANTCOL = -1;
    if (had || B.nl != nl0 || ensureVisible()) redrawEdit(wm);
    else {
        BLINK = 1;
        blinkAt = nowMs();
        redrawLines(l, l);
        if (wm != MODIFIED) title();
    }
}

static void undoRedo(int redo) {
    if (RO) return;
    if (redo ? UNPOS >= NUN : UNPOS <= 0) return;
    int wm = MODIFIED, g = redo ? UN[UNPOS].group : UN[UNPOS - 1].group;
    while (redo ? UNPOS < NUN && UN[UNPOS].group == g : UNPOS > 0 && UN[UNPOS - 1].group == g) {
        Undo *u = redo ? &UN[UNPOS++] : &UN[--UNPOS];
        if (u->ins == redo) {
            binsert(u->pos, u->t, u->n);
        } else {
            bdelete(u->pos, u->n);
        }
        CUR = redo ? u->curAfter : u->curBefore;
    }
    SEL = (size_t)-1;
    UNGROUP++;
    WANTCOL = -1;
    redrawEdit(wm);
}

/* 클립보드 (CLIPBOARD 선택 · UTF8_STRING) — 가진 동안 다른 프로그램의 요청에 답함 */
static Atom aClip, aTargets, aJbClip, aIncr;
static char *CLIPTXT;
static size_t CLIPN;

static void clipOwn(char *t, size_t n) {
    free(CLIPTXT);
    CLIPTXT = t;
    CLIPN = n;
    if (WL) {
        wlClipOwn();
        return;
    }
    XSetSelectionOwner(dpy, aClip, win, CurrentTime);
}

static void clipServe(XSelectionRequestEvent *r) {
    XSelectionEvent e = {.type = SelectionNotify,
                         .display = r->display,
                         .requestor = r->requestor,
                         .selection = r->selection,
                         .target = r->target,
                         .property = None,
                         .time = r->time};
    Atom prop = r->property ? r->property : r->target;
    if (r->target == aTargets) {
        Atom t[3] = {aTargets, aUtf8, XA_STRING};
        XChangeProperty(dpy, r->requestor, prop, XA_ATOM, 32, PropModeReplace, (unsigned char *)t, 3);
        e.property = prop;
    } else if ((r->target == aUtf8 || r->target == XA_STRING) && CLIPTXT) {
        XChangeProperty(dpy, r->requestor, prop, r->target, 8, PropModeReplace, (unsigned char *)CLIPTXT, (int)CLIPN);
        e.property = prop;
    }
    XSendEvent(dpy, r->requestor, False, 0, (XEvent *)&e);
}

static void clipPasteText(const unsigned char *d, size_t n) { /* \r\n → \n */
    char *t = xmalloc(n);
    size_t o = 0;
    for (size_t i = 0; i < n; i++) {
        if (d[i] == '\r') {
            if (i + 1 < n && d[i + 1] == '\n') continue;
            t[o++] = '\n';
        } else t[o++] = (char)d[i];
    }
    UNGROUP++;
    typeText(t, o);
    UNGROUP++;
    free(t);
}

static void clipPasteAsk(void) {
    if (WL) {
        size_t n = 0;
        char *t = wlClipRead(&n);
        if (t && n) clipPasteText((unsigned char *)t, n);
        free(t);
        return;
    }
    if (XGetSelectionOwner(dpy, aClip) == win) {
        if (CLIPTXT) typeText(CLIPTXT, CLIPN);
        return;
    }
    XConvertSelection(dpy, aClip, aUtf8, aJbClip, win, CurrentTime); /* 답은 SelectionNotify 로 */
}

static void clipPasteGot(XSelectionEvent *e) {
    if (e->property == None) return;
    Atom ty;
    int fmt;
    unsigned long n, after;
    unsigned char *d = NULL;
    if (XGetWindowProperty(dpy, win, e->property, 0, 16 << 20, True, AnyPropertyType, &ty, &fmt, &n, &after, &d) ==
            Success &&
        d) {
        if (ty != aIncr && fmt == 8 && n) clipPasteText(d, n);
        XFree(d);
    }
}

static void moveTo(size_t p, int keepCol, int extend) {
    if (extend) {
        if (SEL == (size_t)-1) SEL = CUR;
    } else if (SEL != (size_t)-1) {
        SEL = (size_t)-1;
        CUR = p > blen() ? blen() : p;
        if (!keepCol) WANTCOL = -1;
        ensureVisible();
        redrawAll();
        return;
    }
    int l0 = lineOf(CUR);
    CUR = p > blen() ? blen() : p;
    if (!keepCol) WANTCOL = -1;
    BLINK = 1;
    blinkAt = nowMs();
    UNGROUP++;
    if (ensureVisible() || extend) redrawAll();
    else {
        int l1 = lineOf(CUR);
        redrawLines(l0, l0);
        redrawLines(l1, l1);
    }
}

static size_t prevChar(size_t p) {
    if (!p) return 0;
    p--;
    while (p > 0 && ((unsigned char)bat(p) & 0xC0) == 0x80) p--;
    return p;
}

static size_t nextChar(size_t p) {
    size_t n = blen();
    if (p >= n) return n;
    p++;
    while (p < n && ((unsigned char)bat(p) & 0xC0) == 0x80) p++;
    return p;
}

static size_t wordLeft(size_t p) {
    while (p > 0 && !isId((unsigned char)bat(p - 1))) p = prevChar(p);
    while (p > 0 && isId((unsigned char)bat(p - 1))) p = prevChar(p);
    return p;
}

static size_t wordRight(size_t p) {
    size_t n = blen();
    while (p < n && !isId((unsigned char)bat(p))) p = nextChar(p);
    while (p < n && isId((unsigned char)bat(p))) p = nextChar(p);
    return p;
}

static void key(KeySym ks, unsigned st, const char *txt, int tn) {
    int ctrl = st & ControlMask;
    if (acKey(ks)) return;
    if (ctrl && ks == XK_space) {
        acOpen(1);
        return;
    }
    if (ACON && (ks == XK_Left || ks == XK_Right || ks == XK_Home || ks == XK_End || ctrl)) acClose();
    if (ACON && ks == XK_BackSpace) {
        key2(ks, st, txt, tn);
        if (CUR < ACSTART || (CUR == ACSTART && !(ACSTART > 0 && bat(ACSTART - 1) == '.'))) acClose();
        else acRefresh();
        return;
    }
    key2(ks, st, txt, tn);
    if (!ctrl && tn > 0 && (unsigned char)txt[0] >= 0x20) { /* 친 뒤: 낱말 글자 · 점이면 목록 · 아니면 닫음 */
        int idc = isId((unsigned char)txt[0]);
        if (ACON && idc) acRefresh();
        else if (ACON) {
            acClose();
            if (txt[0] == '.') acOpen(0);
            else if (txt[0] == ' ') acOpen(2);
        } else if (idc || txt[0] == '.') acOpen(0);
        else if (txt[0] == ' ') acOpen(2);
    }
}

static void key2(KeySym ks, unsigned st, const char *txt, int tn) {
    int ctrl = st & ControlMask, shift = st & ShiftMask, alt = st & Mod1Mask, l = lineOf(CUR);
    if (ctrl && shift && (ks == XK_K || ks == XK_k)) {
        cmdRun_(C_DELLN);
        return;
    }
    if (ctrl && shift && (ks == XK_T || ks == XK_t)) {
        cmdRun_(C_REOPEN);
        return;
    }
    if (ctrl && shift && (ks == XK_N || ks == XK_n)) {
        cmdRun_(C_NEWPROJ);
        return;
    }
    if (ctrl && (ks == XK_o || ks == XK_O)) {
        cmdRun_(C_OPENDIR);
        return;
    }
    if (ctrl) switch (ks) {
            case XK_n:
            case XK_N: cmdRun_(C_NEWFILE); return;
            case XK_f:
            case XK_F: cmdRun_(C_FIND); return;
            case XK_g:
            case XK_G: cmdRun_(C_GOTO); return;
            case XK_d:
            case XK_D: cmdRun_(C_DUP); return;
            case XK_slash: cmdRun_(C_COMMENT); return;
            case XK_equal:
            case XK_plus:
            case XK_KP_Add: cmdRun_(C_ZIN); return;
            case XK_minus:
            case XK_KP_Subtract: cmdRun_(C_ZOUT); return;
            case XK_0: cmdRun_(C_ZRESET); return;
        }
    if (alt && (ks == XK_s || ks == XK_S)) {
        cmdRun_(C_SAVE);
        return;
    } /* 지금 파일만 (리눅스는 Ctrl+S 도 같음) */
    if (alt) switch (ks) {
            case XK_Up: cmdRun_(C_UP); return;
            case XK_Down: cmdRun_(C_DOWN); return;
            case XK_1: cmdRun_(C_VPROJ); return;
            case XK_4: cmdRun_(C_VLOG); return;
        }
    if (ks == XK_F3) {
        cmdRun_(C_FINDNEXT);
        return;
    }
    if (DBGPAUSE && ks == XK_F8) {
        dbgGo("run");
        return;
    }
    if (DBGPAUSE && ks == XK_F10) {
        dbgGo("over");
        return;
    }
    if (DBGPAUSE && ks == XK_F11) {
        dbgGo(shift ? "out" : "into");
        return;
    }
    if (ks == XK_F9) {
        bpToggle(l + 1);
        return;
    }
    if (ks == XK_F7) {
        runStart(1);
        return;
    }
    if ((ks == XK_Tab && hasSelD() && lineOf(SEL) != lineOf(CUR)) || ks == XK_ISO_Left_Tab) {
        cmdRun_(ks == XK_ISO_Left_Tab || shift ? C_OUTDENT : C_INDENT);
        return;
    }
    if (ctrl) switch (ks) {
            case XK_s:
            case XK_S: {
                int wm = MODIFIED;
                if (!PATH) return;
                if (!bsave()) logf_("✖ 저장하지 못했습니다: %s (%s)", relPath(PATH), strerror(errno));
                drawStatus();
                if (wm && !MODIFIED && RUNPID && RUNTAB && codeFile(PATH)) {
                    RUNTAB = 0;
                    runStop();
                }
                if (wm != MODIFIED) {
                    title();
                    paintTabs();
                    paintTree();
                }
                return;
            }
            case XK_w:
            case XK_W:
                if (CURD >= 0) closeDoc(CURD);
                return;
            case XK_Tab:
                if (NDOC > 1) {
                    int n = (CURD + (shift ? NDOC - 1 : 1)) % NDOC;
                    docOut();
                    docIn(n);
                    paintAll();
                    title();
                }
                return;
            case XK_z:
            case XK_Z: undoRedo(shift ? 1 : 0); return;
            case XK_y:
            case XK_Y: undoRedo(1); return;
            case XK_a:
            case XK_A:
                SEL = 0;
                CUR = blen();
                ensureVisible();
                redrawAll();
                return;
            case XK_c:
            case XK_C:
            case XK_x:
            case XK_X:
            case XK_Insert: {
                /* 고른 것이 없으면 그 줄 */
                size_t a = hasSel() ? selA() : B.ls[l], b = hasSel() ? selB() : (l + 1 < B.nl ? B.ls[l + 1] : blen());
                if (b > a) clipOwn(bcopy_(a, b), b - a);
                if ((ks == XK_x || ks == XK_X) && b > a) {
                    int wm = MODIFIED;
                    UNGROUP++;
                    edDel(a, b - a, CUR);
                    CUR = a;
                    SEL = (size_t)-1;
                    UNGROUP++;
                    redrawEdit(wm);
                }
                return;
            }
            case XK_v:
            case XK_V: clipPasteAsk(); return;
            case XK_Left: moveTo(wordLeft(CUR), 0, shift); return;
            case XK_Right: moveTo(wordRight(CUR), 0, shift); return;
        }
    if (shift && ks == XK_Insert) {
        clipPasteAsk();
        return;
    }
    switch (ks) {
        case XK_F5: runStart(0); return;
        case XK_F6: runStart(1); return;
        case XK_Left: moveTo(hasSel() && !shift ? selA() : prevChar(CUR), 0, shift); return;
        case XK_Right: moveTo(hasSel() && !shift ? selB() : nextChar(CUR), 0, shift); return;
        case XK_Up:
        case XK_Down:
        case XK_Page_Up:
        case XK_Page_Down: {
            int d = ks == XK_Up ? -1 : ks == XK_Down ? 1 : ks == XK_Page_Up ? -rows() : rows(), nl = l + d;
            if (nl < 0) {
                nl = 0;
            }
            if (nl >= B.nl) nl = B.nl - 1;
            if (WANTCOL < 0) WANTCOL = colOf(CUR);
            if (ks == XK_Page_Up || ks == XK_Page_Down) {
                TOP += d;
                if (TOP > B.nl - 1) TOP = B.nl - 1;
                if (TOP < 0) TOP = 0;
            }
            moveTo(posAtCol(nl, WANTCOL), 1, shift);
            if (ks == XK_Page_Up || ks == XK_Page_Down) redrawAll();
            return;
        }
        case XK_Home: {
            size_t s0 = B.ls[l], k = s0;
            while (k < lineEnd(l) && (bat(k) == ' ' || bat(k) == '\t')) k++;
            moveTo(ctrl ? 0 : CUR == k ? s0 : k, 0, shift);
            return;
        }
        case XK_End: moveTo(ctrl ? blen() : lineEnd(l), 0, shift); return;
        case XK_BackSpace: {
            int wm = MODIFIED;
            UNGROUP++;
            if (hasSel()) delSel();
            else if (CUR) {
                size_t p = prevChar(CUR);
                edDel(p, CUR - p, CUR);
                CUR = p;
            } else return;
            WANTCOL = -1;
            redrawEdit(wm);
            return;
        }
        case XK_Delete: {
            int wm = MODIFIED;
            UNGROUP++;
            if (hasSel()) delSel();
            else if (CUR < blen()) edDel(CUR, nextChar(CUR) - CUR, CUR);
            else return;
            redrawEdit(wm);
            return;
        }
        case XK_Escape:
            if (SEL != (size_t)-1) {
                SEL = (size_t)-1;
                redrawAll();
            }
            return;
        case XK_Return:
        case XK_KP_Enter: { /* 들여쓰기를 이어 감 · { 뒤면 한 단계 더 */
            char ind[256];
            int n = 0;
            ind[n++] = '\n';
            size_t s0 = B.ls[l];
            while (n < 200 && s0 + (size_t)n - 1 < lineEnd(l) && (bat(s0 + n - 1) == ' ' || bat(s0 + n - 1) == '\t')) {
                ind[n] = bat(s0 + n - 1);
                n++;
            }
            if (CUR > 0 && bat(CUR - 1) == '{')
                for (int q = 0; q < 4; q++) ind[n++] = ' ';
            typeText(ind, (size_t)n);
            return;
        }
        case XK_Tab:
        case XK_ISO_Left_Tab: typeText("    ", 4); return;
    }
    if (ctrl || tn <= 0) return;
    if ((unsigned char)txt[0] < 0x20 || txt[0] == 0x7f) return;
    typeText(txt, (size_t)tn);
}
