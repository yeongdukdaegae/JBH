/* d25_menubar.c — 메뉴 막대 · 편집 명령 · 글자 크기 · 끌어다 놓기
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 메뉴 막대 (파일 · 편집 · 보기 · 설정 · 0.9.6) =================
 *   요즘 프로그램처럼 맨 위 왼쪽에 네 단어 — 파일 · 편집 · 보기 = 내림 메뉴 (열린 채로 옆 단어에 마우스를 올리거나 ←
 *     → 를 누르면 옆 메뉴로) · 설정 = 설정 창
 *   예전 ☰ 메뉴의 항목은 모두 파일 메뉴로 옮김 (API 2 menuHide 도 그대로 · 플러그인 명령도 파일 메뉴 아래) */
static HFONT mkFont(int px, int weight, const wchar_t *face);

enum {
    ID_E_UNDO = 1000,
    ID_E_REDO,
    ID_E_CUT,
    ID_E_COPY,
    ID_E_PASTE,
    ID_E_SELALL,
    ID_E_CLIP,
    ID_E_FIND,
    ID_E_REPL,
    ID_E_GOTO,
    ID_E_DUP,
    ID_E_DELLN,
    ID_E_UP,
    ID_E_DOWN,
    ID_E_COMMENT,
    ID_E_INDENT,
    ID_E_OUTDENT,
    ID_V_ZIN = 1040,
    ID_V_ZOUT,
    ID_V_ZRESET,
    ID_V_PROJ,
    ID_V_LOG,
    ID_V_FULL,
    ID_V_TH0 = 1060, /* + 테마 번호 (0 기본 · 1 다크 · 2 라이트 · 3 + k = 플러그인 테마) */
    ID_F_REOPEN = 1100,
    ID_F_CLOSETAB,
    ID_F_RECENT,
    ID_F_EXIT,
    ID_MB_LAST = 1199
};

static int MBCUR = -1, MBNEXT = -1, MBLASTI = -1;
static HHOOK MBHOOK;
static DWORD MBSHUT;

static int mbarIsOpen(HWND b) { return MBCUR >= 0 && hBtn[B_MFILE + MBCUR] == b; }

static LRESULT CALLBACK mbarHook(int code, WPARAM wp, LPARAM lp) {
    if (code == MSGF_MENU && MBCUR >= 0) {
        MSG *m = (MSG *)lp;
        if (m->message == WM_MOUSEMOVE) {
            POINT p;
            GetCursorPos(&p);
            for (int i = 0; i < 3; i++)
                if (i != MBCUR) {
                    RECT r;
                    GetWindowRect(hBtn[B_MFILE + i], &r);
                    if (PtInRect(&r, p)) {
                        MBNEXT = i;
                        EndMenu();
                        break;
                    }
                }
        } else if (m->message == WM_KEYDOWN && (m->wParam == VK_LEFT || m->wParam == VK_RIGHT)) {
            MBNEXT = (MBCUR + (m->wParam == VK_RIGHT ? 1 : 2)) % 3;
            EndMenu();
        }
    }
    return CallNextHookEx(MBHOOK, code, wp, lp);
}

/* ---- 코드 칸 도우미 (RichEdit: 줄 바꿈 = \r 한 칸) ---- */
static int edWritable(void) { return CURD >= 0 && !DOCS[CURD].ro && !DOCS[CURD].kind && IsWindowVisible(hEdit); }

static LONG edLen(void) {
    GETTEXTLENGTHEX gl = {GTL_NUMCHARS | GTL_PRECISE, 1200};
    return (LONG)SendMessageW(hEdit, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
}

static wchar_t *edRange(LONG a, LONG b) {
    if (b < a) b = a;
    wchar_t *w = malloc((b - a + 2) * sizeof(wchar_t));
    TEXTRANGEW tr = {{a, b}, w};
    int n = b > a ? (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr) : 0;
    w[n > 0 ? n : 0] = 0;
    return w;
}

static int edLine(LONG cp) { return (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cp); }

static LONG edLineStart(int l) {
    LONG c = l < (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0) ? (LONG)SendMessageW(hEdit, EM_LINEINDEX, l, 0) : -1;
    return c < 0 ? edLen() : c;
}

/* 선택이 걸친 줄 [l0, l1] · 글자 [a, b) (마지막 줄의 줄 바꿈까지 · 글 끝 줄이면 없음) */
static void edSelLines(CHARRANGE *cr, int *l0, int *l1, LONG *a, LONG *b) {
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)cr);
    *l0 = edLine(cr->cpMin);
    LONG e = cr->cpMax;
    /* 다음 줄 첫머리까지 고른 것 = 그 줄은 빼고 */
    if (cr->cpMax > cr->cpMin && edLineStart(edLine(cr->cpMax)) == cr->cpMax) e--;
    *l1 = edLine(e);
    if (*l1 < *l0) *l1 = *l0;
    *a = edLineStart(*l0);
    *b = edLineStart(*l1 + 1);
}

/* [a, b) → t (되돌리기 한 번) · 그 뒤 선택 [s0, s1) */
static void edReplace(LONG a, LONG b, const wchar_t *t, LONG s0, LONG s1) {
    CHARRANGE r = {a, b};
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&r);
    SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)t);
    CHARRANGE s = {s0, s1};
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&s);
    SendMessageW(hEdit, EM_SCROLLCARET, 0, 0);
}

static void edDup(void) { /* 줄 복제 (Ctrl+D): 고른 줄들을 바로 아래에 한 번 더 · 선택은 새 줄로 */
    if (!edWritable()) return;
    CHARRANGE cr;
    int l0, l1;
    LONG a, b;
    edSelLines(&cr, &l0, &l1, &a, &b);
    wchar_t *t = edRange(a, b);
    size_t n = wcslen(t);
    wchar_t *ins = malloc((n + 2) * sizeof(wchar_t));
    if (n && t[n - 1] == L'\r') wcscpy(ins, t);
    else {
        ins[0] = L'\r';
        wcscpy(ins + 1, t);
    }
    LONG add = (LONG)wcslen(ins);
    edReplace(b, b, ins, cr.cpMin + add, cr.cpMax + add);
    free(ins);
    free(t);
}

static void edDelLines(void) { /* 줄 삭제 (Ctrl+Shift+K) */
    if (!edWritable()) return;
    CHARRANGE cr;
    int l0, l1;
    LONG a, b;
    edSelLines(&cr, &l0, &l1, &a, &b);
    wchar_t *t = edRange(a, b);
    size_t n = wcslen(t);
    LONG da = a, caret = a;
    /* 글 끝 줄 = 앞 줄의 줄 바꿈을 지움 */
    if (!(n && t[n - 1] == L'\r') && a > 0) {
        da = a - 1;
        caret = edLineStart(l0 - 1);
    }
    free(t);
    edReplace(da, b, L"", caret, caret);
}

static void edMove(int dir) { /* 줄 위로 · 아래로 (Alt+↑ · Alt+↓) */
    if (!edWritable()) return;
    CHARRANGE cr;
    int l0, l1;
    LONG a, b;
    edSelLines(&cr, &l0, &l1, &a, &b);
    if (dir < 0) {
        if (l0 == 0) return;
        LONG pa = edLineStart(l0 - 1);
        wchar_t *T = edRange(a, b), *P = edRange(pa, a);
        size_t tn = wcslen(T), pn = wcslen(P);
        wchar_t *o = malloc((tn + pn + 2) * sizeof(wchar_t));
        if (tn && T[tn - 1] == L'\r') {
            wcscpy(o, T);
            wcscat(o, P);
        }
        /* 옮기는 줄이 글 끝 = 줄 바꿈 자리를 바꿈 */
        else {
            wcscpy(o, T);
            wcscat(o, L"\r");
            wcsncat(o, P, pn ? pn - 1 : 0);
        }
        edReplace(pa, b, o, cr.cpMin - (LONG)pn, cr.cpMax - (LONG)pn);
        free(o);
        free(T);
        free(P);
    } else {
        if (b >= edLen()) return;
        LONG nb = edLineStart(l1 + 2);
        wchar_t *T = edRange(a, b), *N = edRange(b, nb);
        size_t tn = wcslen(T), nn = wcslen(N);
        int nl = nn && N[nn - 1] == L'\r';
        wchar_t *o = malloc((tn + nn + 2) * sizeof(wchar_t));
        if (nl) {
            wcscpy(o, N);
            wcscat(o, T);
        } else {
            wcscpy(o, N);
            wcscat(o, L"\r");
            wcsncat(o, T, tn ? tn - 1 : 0);
        }
        LONG sh = (LONG)nn + (nl ? 0 : 1);
        edReplace(a, nb, o, cr.cpMin + sh, cr.cpMax + sh);
        free(o);
        free(T);
        free(N);
    }
}

/* 줄마다 고치기: fn(줄, 길이, 출력) → 고친 줄 · 고른 줄 전체가 한 번에 바뀜 (되돌리기 한 번) */
static void edEachLine(int mode, const wchar_t *mk) { /* mode 0 = 주석 켜기/끄기 (mk) · 1 = 들여쓰기 · 2 = 내어쓰기 */
    if (!edWritable()) return;
    CHARRANGE cr;
    int l0, l1;
    LONG a, b;
    edSelLines(&cr, &l0, &l1, &a, &b);
    wchar_t *t = edRange(a, b);
    size_t n = wcslen(t);
    if (n && t[n - 1] == L'\r') t[--n] = 0;
    size_t mkn = mk ? wcslen(mk) : 0;
    /* 주석: 빈 줄이 아닌 모든 줄이 mk 로 시작하면 끔 · 아니면 가장 얕은 들여쓰기 자리에 넣음 */
    int allc = 1, any = 0, mind = 1 << 30;
    for (size_t i = 0; i <= n;) {
        size_t e = i;
        while (e < n && t[e] != L'\r') e++;
        size_t k = i;
        while (k < e && (t[k] == L' ' || t[k] == L'\t')) k++;
        if (k < e) {
            any = 1;
            if ((int)(k - i) < mind) mind = (int)(k - i);
            if (!(mode == 0 && e - k >= mkn && !wcsncmp(t + k, mk, mkn))) allc = 0;
        }
        i = e + 1;
    }
    if (mode == 0 && !any) {
        free(t);
        return;
    }
    wchar_t *o = malloc((n * 2 + (size_t)(l1 - l0 + 1) * (mkn + 6) + 8) * sizeof(wchar_t));
    size_t on = 0;
    LONG d0 = 0;
    for (size_t i = 0; i <= n;) {
        size_t e = i;
        while (e < n && t[e] != L'\r') e++;
        size_t k = i;
        while (k < e && (t[k] == L' ' || t[k] == L'\t')) k++;
        size_t lo = on;
        int blank = k == e;
        if (mode == 0 && !blank) {
            if (allc) {
                wmemcpy(o + on, t + i, k - i);
                on += k - i;
                size_t s = k + mkn;
                if (s < e && t[s] == L' ') s++;
                wmemcpy(o + on, t + s, e - s);
                on += e - s;
            } else {
                wmemcpy(o + on, t + i, mind);
                on += mind;
                wmemcpy(o + on, mk, mkn);
                on += mkn;
                o[on++] = L' ';
                wmemcpy(o + on, t + i + mind, e - i - mind);
                on += e - i - mind;
            }
        } else if (mode == 1 && !blank) {
            for (int s = 0; s < 4; s++) o[on++] = L' ';
            wmemcpy(o + on, t + i, e - i);
            on += e - i;
        } else if (mode == 2) {
            size_t c = 0;
            if (i < e && t[i] == L'\t') c = 1;
            else
                while (c < 4 && i + c < e && t[i + c] == L' ') c++;
            wmemcpy(o + on, t + i + c, e - i - c);
            on += e - i - c;
        } else {
            wmemcpy(o + on, t + i, e - i);
            on += e - i;
        }
        /* 커서 줄이 늘어난 만큼 */
        if (i == (size_t)(cr.cpMin - a) || (i < (size_t)(cr.cpMin - a) && (size_t)(cr.cpMin - a) <= e))
            d0 = (LONG)(on - lo) - (LONG)(e - i);
        if (e < n) o[on++] = L'\r';
        i = e + 1;
    }
    o[on] = 0;
    /* 선택 없음 = 커서 자리 유지 */
    if (cr.cpMin == cr.cpMax) {
        LONG c = cr.cpMin + d0;
        if (c < a) c = a;
        edReplace(a, a + (LONG)n, o, c, c);
    } else edReplace(a, a + (LONG)n, o, a, a + (LONG)on);
    free(o);
    free(t);
}

static void edComment(void) {
    if (CURD < 0) return;
    int lg = langOf(DOCS[CURD].path);
    if (lg == LG_JSON || lg == LG_PLAIN || lg == LG_MD) return;
    edEachLine(0, lg == LG_PY ? L"#" : lg == LG_BAT ? L"REM" : L"//");
}

static void cmdGoto(void) {
    if (CURD < 0 || DOCS[CURD].kind) return;
    int n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0);
    wchar_t ttl[96], t[MAX_PATH];
    _snwprintf(ttl, 96, T(S_GOTO_ASK), n);
    ttl[95] = 0;
    CHARRANGE cr;
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    wchar_t cur[16];
    _snwprintf(cur, 16, L"%d", edLine(cr.cpMax) + 1);
    cur[15] = 0;
    if (!inputBox(ttl, cur, t)) return;
    int l = _wtoi(t);
    if (l < 1) l = 1;
    if (l > n) l = n;
    LONG c = edLineStart(l - 1);
    CHARRANGE s = {c, c};
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&s);
    SendMessageW(hEdit, EM_SCROLLCARET, 0, 0);
    SetFocus(hEdit);
}

static void reopenClosed(void) {
    while (NCLOSED > 0) {
        wchar_t p[MAX_PATH];
        wcscpy(p, CLOSED[--NCLOSED]);
        if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) {
            openFile(p, 0);
            return;
        }
    }
}

/* ---- 클립보드 기록 (편집 → 클립보드 기록 · Ctrl+Shift+V): Dev. 가 켜져 있는 동안 복사된 글자 (24개 · 메모리에만) ---- */
#define NCLIPMAX 24
static wchar_t *CLIPH[NCLIPMAX];
static int NCLIP, CLIPSEL = -1;

static void clipGrab(void) {
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(hMain)) return;
    HANDLE g = GetClipboardData(CF_UNICODETEXT);
    const wchar_t *s = g ? (const wchar_t *)GlobalLock(g) : NULL;
    if (s && s[0]) {
        size_t n = wcslen(s);
        if (n > 65536) n = 65536;
        int hit = -1;
        for (int i = 0; i < NCLIP; i++)
            if (wcslen(CLIPH[i]) == n && !wcsncmp(CLIPH[i], s, n)) {
                hit = i;
                break;
            }
        /* 같은 글 = 맨 위로 */
        if (hit >= 0) {
            wchar_t *x = CLIPH[hit];
            memmove(CLIPH + 1, CLIPH, hit * sizeof *CLIPH);
            CLIPH[0] = x;
        } else {
            wchar_t *c = malloc((n + 1) * sizeof(wchar_t));
            if (c) {
                wmemcpy(c, s, n);
                c[n] = 0;
                if (NCLIP == NCLIPMAX) free(CLIPH[--NCLIP]);
                memmove(CLIPH + 1, CLIPH, NCLIP * sizeof *CLIPH);
                CLIPH[0] = c;
                NCLIP++;
            }
        }
    }
    if (s) GlobalUnlock(g);
    CloseClipboard();
}

static int clipCmd(HWND d, int id, int code) {
    HWND lb = GetDlgItem(d, ID_D_FIRST + 95);
    if ((id == ID_D_FIRST + 95 && code == LBN_DBLCLK) || id == IDOK) {
        CLIPSEL = (int)SendMessageW(lb, LB_GETCURSEL, 0, 0);
        return CLIPSEL >= 0;
    }
    if (id == ID_D_FIRST + 96) {
        for (int i = 0; i < NCLIP; i++) free(CLIPH[i]);
        NCLIP = 0;
        SendMessageW(lb, LB_RESETCONTENT, 0, 0);
        SetDlgItemTextW(d, ID_D_FIRST + 97, T(S_CLIP_NONE));
    }
    return 0;
}

static void cmdClip(void) {
    DlgCtx c = {0, 0, clipCmd};
    int W = SC(600), M = SC(20), LH = SC(300);
    HWND d = dlgNew(T(S_E_CLIP), W, SC(420), &c);
    HWND hint = dlgLabel(d, M, SC(14), W - 2 * M, SC(22), NCLIP ? T(S_CLIP_HINT) : T(S_CLIP_NONE), 1);
    SetWindowLongPtrW(hint, GWLP_ID, ID_D_FIRST + 97);
    HWND lb =
        CreateWindowExW(0, L"LISTBOX", L"",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_BORDER | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT,
                        M, SC(44), W - 2 * M, LH, d, (HMENU)(INT_PTR)(ID_D_FIRST + 95), GetModuleHandleW(NULL), NULL);
    SendMessageW(lb, WM_SETFONT, (WPARAM)hFontLog, TRUE);
    SendMessageW(lb, LB_SETITEMHEIGHT, 0, SC(24));
    darkScroll(lb);
    for (int i = 0; i < NCLIP; i++) { /* 한 줄로: 줄 바꿈 = ⏎ · 탭 = 빈칸 · 길면 … */
        wchar_t one[164];
        int k = 0;
        const wchar_t *p = CLIPH[i];
        for (; *p && k < 150; p++) {
            if (*p == L'\n' && p > CLIPH[i] && p[-1] == L'\r') continue;
            one[k++] = (*p == L'\r' || *p == L'\n') ? L'⏎' : *p == L'\t' ? L' ' : *p;
        }
        if (*p) one[k++] = L'…';
        one[k] = 0;
        SendMessageW(lb, LB_ADDSTRING, 0, (LPARAM)one);
    }
    if (NCLIP) SendMessageW(lb, LB_SETCURSEL, 0, 0);
    int y = SC(44) + LH + SC(14);
    dlgButton(d, ID_D_FIRST + 96, M, y, SC(120), SC(30), T(S_CLIP_CLEAR), BS_J_PLAIN);
    dlgButton(d, IDCANCEL, W - M - SC(110) * 2 - SC(8), y, SC(110), SC(30), T(S_CLOSE), BS_J_PLAIN);
    dlgButton(d, IDOK, W - M - SC(110), y, SC(110), SC(30), T(S_E_PASTE), BS_J_PRIMARY);
    dlgFit(d, y + SC(30) + SC(16));
    CLIPSEL = -1;
    int r = dlgRun(d, &c, lb);
    if (r != IDCANCEL && CLIPSEL >= 0 && CLIPSEL < NCLIP && edWritable()) {
        size_t n = wcslen(CLIPH[CLIPSEL]);
        wchar_t *t = malloc((n + 1) * sizeof(wchar_t));
        size_t o = 0;
        /* \r\n · \n → \r (RichEdit 줄 바꿈) */
        for (size_t i = 0; i < n; i++) {
            if (CLIPH[CLIPSEL][i] == L'\n' && i && CLIPH[CLIPSEL][i - 1] == L'\r') continue;
            t[o++] = CLIPH[CLIPSEL][i] == L'\n' ? L'\r' : CLIPH[CLIPSEL][i];
        }
        t[o] = 0;
        SendMessageW(hEdit, EM_REPLACESEL, TRUE, (LPARAM)t);
        free(t);
    }
    if (IsWindowVisible(hEdit)) SetFocus(hEdit);
}

/* 코드 글꼴을 다시 만들어 편집기 전체에 (크기 · 글꼴 이름 바꿀 때) — FACECHG = 이름도 바꿈 */
static int FACECHG;

static void codeFontApply(int face) {
    FACECHG = face;
    HFONT old = hFontCode;
    hFontCode = mkFont(14 * ZOOM / 100, FW_NORMAL, CODEFACE);
    SendMessageW(hAc, WM_SETFONT, (WPARAM)hFontCode, FALSE);
    int ro = (GetWindowLongPtrW(hEdit, GWL_STYLE) & ES_READONLY) != 0;
    if (ro) SendMessageW(hEdit, EM_SETREADONLY, FALSE, 0);
    DWORD em = (DWORD)SendMessageW(hEdit, EM_SETEVENTMASK, 0, 0);
    long fz = 0;
    COLORING = 1;
    /* 되돌리기 기록에 남기지 않음 */
    if (TDOC) {
        TDOC->lpVtbl->Undo(TDOC, tomSuspend, NULL);
        TDOC->lpVtbl->Freeze(TDOC, &fz);
    }
    SendMessageW(hEdit, WM_SETFONT, (WPARAM)hFontCode, FALSE);
    if (TDOC) {
        ITextRange *r = NULL;
        if (SUCCEEDED(TDOC->lpVtbl->Range(TDOC, 0, edLen() + 1, &r)) && r) {
            ITextFont *f = NULL;
            if (SUCCEEDED(r->lpVtbl->GetFont(r, &f)) && f) {
                f->lpVtbl->SetSize(f, 10.5f * ZOOM / 100);
                if (FACECHG) f->lpVtbl->SetName(f, (BSTR)CODEF_B.s);
                f->lpVtbl->Release(f);
            }
            ITextPara *p = NULL;
            if (SUCCEEDED(r->lpVtbl->GetPara(r, &p)) && p) {
                p->lpVtbl->SetLineSpacing(p, 4 /* tomLineSpaceExactly */, 16.5f * ZOOM / 100);
                p->lpVtbl->Release(p);
            }
            r->lpVtbl->Release(r);
        }
        TDOC->lpVtbl->Unfreeze(TDOC, &fz);
        TDOC->lpVtbl->Undo(TDOC, tomResume, NULL);
    }
    COLORING = 0;
    SendMessageW(hEdit, EM_SETEVENTMASK, 0, em);
    if (ro) SendMessageW(hEdit, EM_SETREADONLY, TRUE, 0);
    DeleteObject(old);
    layout();
    recolor();
    InvalidateRect(hGut, NULL, FALSE);
    if (face) {
        HFONT ol = hFontLog;
        hFontLog = mkFont(13, FW_NORMAL, CODEFACE);
        SendMessageW(hLog, WM_SETFONT, (WPARAM)hFontLog, TRUE);
        DeleteObject(ol);
    }
    FACECHG = 0;
}

/* ---- 글자 크기 (보기 → 글자 크게 · 작게 · 원래 크기 · Ctrl+= · Ctrl+- · Ctrl+0 · Ctrl+휠): 코드 칸 · 자동완성 · 줄
 * 번호 ---- */
static void zoomSet(int z) {
    if (z < 50) z = 50;
    if (z > 300) z = 300;
    if (z == ZOOM) {
        status(T(S_ZOOMED), ZOOM);
        return;
    }
    ZOOM = z;
    cfgSave();
    codeFontApply(0);
    status(T(S_ZOOMED), ZOOM);
}

static void themePick(int t) {
    if (t < 3) {
        CFG.mono = t;
        PTSEL[0] = 0;
    } else if (t - 3 < NPTH) wcscpy(PTSEL, PTH[t - 3].name);
    else return;
    cfgSave();
    applyTheme();
}

static int FULLS;
static WINDOWPLACEMENT FULLWP;

static void fullToggle(void) { /* 전체 화면 (F11 · 디버거로 멈춘 동안은 F11 = 들어가기) */
    DWORD st = (DWORD)GetWindowLongW(hMain, GWL_STYLE);
    if (!FULLS) {
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        FULLWP.length = sizeof FULLWP;
        if (!GetWindowPlacement(hMain, &FULLWP) ||
            !GetMonitorInfoW(MonitorFromWindow(hMain, MONITOR_DEFAULTTONEAREST), &mi))
            return;
        SetWindowLongW(hMain, GWL_STYLE, st & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(hMain, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        FULLS = 1;
    } else {
        SetWindowLongW(hMain, GWL_STYLE, st | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(hMain, &FULLWP);
        SetWindowPos(hMain, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        FULLS = 0;
    }
}

/* ---- 경로 끌어다 놓기: 탐색기 (프로젝트 · Windows) 의 파일을 코드에 놓으면 그 자리에 프로젝트 기준 경로 ("img/a.png")
 *      놓은 곳이 "…" 안이면 그 따옴표 안을 경로로 바꿈 (경로 칸 자동완성) · 아니면 "경로" 를 넣음 ---- */
static void relPath(const wchar_t *full, wchar_t *out) {
    size_t n = wcslen(PROJ);
    if (n && !_wcsnicmp(full, PROJ, n) && (full[n] == L'\\' || full[n] == L'/' || !full[n]))
        wcscpy(out, full + n + (full[n] ? 1 : 0));
    else wcscpy(out, full);
    for (wchar_t *p = out; *p; p++)
        if (*p == L'\\') *p = L'/';
}

static int edPathAt(LONG at, const wchar_t *full) {
    if (!edWritable() || !full[0]) return 0;
    wchar_t rel[MAX_PATH];
    relPath(full, rel);
    LONG rn = (LONG)wcslen(rel);
    int l = edLine(at);
    LONG ls = edLineStart(l), le = edLineStart(l + 1);
    wchar_t *t = edRange(ls, le);
    int n = (int)wcslen(t), k = (int)(at - ls);
    int qs = -1, qe = -1;
    for (int i = 0; i < n; i++) {
        if (t[i] == L'/' && i + 1 < n && t[i + 1] == L'/') break; /* 주석 */
        if (t[i] != L'"') continue;
        int j = i + 1;
        while (j < n && t[j] != L'"' && t[j] != L'\r') {
            if (t[j] == L'\\' && j + 1 < n) j++;
            j++;
        }
        if (k > i && k <= j && j < n && t[j] == L'"') {
            qs = i;
            qe = j;
            break;
        }
        i = j;
    }
    if (qs >= 0) edReplace(ls + qs + 1, ls + qe, rel, ls + qs + 1 + rn, ls + qs + 1 + rn);
    else edReplace(at, at, rel, at + rn, at + rn); /* 따옴표 밖 = 경로만 (따옴표는 붙이지 않음) */
    free(t);
    SetFocus(hEdit);
    status(T(S_PATHIN), rel);
    return 1;
}

static int edDropPath(const wchar_t *full, POINT sp) { /* sp = 화면 좌표 · 코드 칸 위가 아니면 0 */
    if (WindowFromPoint(sp) != hEdit) return 0;
    POINT cp = sp;
    ScreenToClient(hEdit, &cp);
    POINTL pl = {cp.x, cp.y};
    return edPathAt((LONG)SendMessageW(hEdit, EM_CHARFROMPOS, 0, (LPARAM)&pl), full);
}

/* Windows 탐색기에서 끌어온 파일 · 폴더 → 프로젝트의 그 폴더로 복사 (같은 이름이면 Windows 가 물어봄) · 복사한 곳 (dst) */
static int copyInto(const wchar_t *src, const wchar_t *dir, wchar_t *dst) {
    _snwprintf(dst, MAX_PATH, L"%ls\\%ls", dir, baseName(src));
    dst[MAX_PATH - 1] = 0;
    /* 이미 프로젝트 안 = 그대로 */
    size_t n = wcslen(PROJ);
    if (!_wcsnicmp(src, PROJ, n) && (src[n] == L'\\' || !src[n])) {
        wcscpy(dst, src);
        return 1;
    }
    wchar_t from[MAX_PATH + 2], to[MAX_PATH + 2];
    ZeroMemory(from, sizeof from);
    ZeroMemory(to, sizeof to);
    wcsncpy(from, src, MAX_PATH - 1);
    wcsncpy(to, dir, MAX_PATH - 1);
    SHFILEOPSTRUCTW op;
    ZeroMemory(&op, sizeof op);
    op.hwnd = hMain;
    op.wFunc = FO_COPY;
    op.pFrom = from;
    op.pTo = to;
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMMKDIR;
    return SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted;
}

/* toEdit = 코드 칸 (cp = 글자 자리) · 아니면 놓은 곳 (탐색기 폴더 · 그 밖 = 프로젝트 최상위) */
static void dropFiles(HDROP hd, int toEdit, LONG cp) {
    UINT cnt = DragQueryFileW(hd, 0xFFFFFFFF, NULL, 0);
    POINT dp = {0, 0};
    DragQueryPoint(hd, &dp);
    ClientToScreen(hMain, &dp);
    int copied = 0;
    wchar_t last[MAX_PATH] = L"";
    for (UINT i = 0; i < cnt; i++) {
        wchar_t f[MAX_PATH];
        DragQueryFileW(hd, i, f, MAX_PATH);
        size_t L = wcslen(f);
        /* .jbp = 플러그인 설치 · 2 = 쓰던 것의 새 판 → 다시 엶 */
        if (L > 4 && !_wcsicmp(f + L - 4, L".jbp")) {
            if (plInstallJbp(hMain, f) == 2) {
                plSaveList();
                cfgSave();
                PostMessageW(hMain, WM_APP + 77, 0, 0);
            }
            continue;
        }
        if (!PROJ[0]) continue;
        wchar_t dir[MAX_PATH];
        wcscpy(dir, PROJ);
        if (!toEdit && WindowFromPoint(dp) == hTree) {
            POINT tp = dp;
            ScreenToClient(hTree, &tp);
            dropTarget(tp, dir);
            if (!dir[0]) wcscpy(dir, PROJ);
        }
        wchar_t dst[MAX_PATH];
        if (!copyInto(f, dir, dst)) continue;
        if (_wcsicmp(dst, f)) {
            copied++;
            wcscpy(last, dst);
        }
        if (toEdit) {
            edPathAt(cp, dst);
            cp += 0;
            toEdit = 0;
        } /* 코드에는 첫 파일만 */
    }
    if (copied) {
        treeReload();
        status(T(S_COPIEDIN), baseName(last));
    }
}

static HMENU mbarBuild(int i) {
    HMENU m = menuNew();
    int p = PROJ[0] != 0, run = childProc != NULL, ed = edWritable(), tx = CURD >= 0 && !DOCS[CURD].kind;
#define MADD(k, id, ic, tx_, ky, ck) \
    if (!MHIDE[k]) menuAdd(m, id, ic, tx_, ky, ck) /* API 2 menuHide */
    if (i == 0) { /* 파일 */
        MADD(JDH_M_NEWFILE, ID_C_NEWFILE, L"+", T(S_NEWFILE), L"Ctrl+N", 0);
        MADD(JDH_M_NEWPROJECT, ID_C_NEWP, L"", T(S_NEWP), L"Ctrl+Shift+N", 0);
        MADD(JDH_M_OPEN, ID_C_OPEN, L"", T(S_OPEN), L"Ctrl+O", 0);
        menuAdd(m, ID_F_RECENT, L"", T(S_F_RECENT), NULL, 0);
        menuSep(m);
        MADD(JDH_M_SAVE, ID_C_SAVE, L"", T(S_SAVE), L"Ctrl+S", 0);
        menuAdd(m, ID_F_CLOSETAB, L"", T(S_F_CLOSETAB), L"Ctrl+W", 0);
        menuAdd(m, ID_F_REOPEN, L"", T(S_F_REOPEN), L"Ctrl+Shift+T", 0);
        MADD(JDH_M_CLOSEPROJECT, ID_C_CLOSEP, L"", T(S_CLOSEPROJ), NULL, 0);
        menuSep(m);
        menuAdd(m, ID_C_PICON, L"◆", T(S_PICON), NULL, 0); /* EXE · APK · HTML · Dev. 표시 아이콘 */
        menuAdd(m, ID_M_IMPORT, L"⤓", T(S_IMPORT), NULL, 0);
        menuAdd(m, ID_M_ZIP, L"⇪", T(S_ZIP), NULL, 0);
        if (!MHIDE[JDH_M_CHECK] || !MHIDE[JDH_M_HTML] || !MHIDE[JDH_M_EXE] || !MHIDE[JDH_M_APK] ||
            !MHIDE[JDH_M_CONSOLE])
            menuSep(m);
        MADD(JDH_M_CHECK, ID_C_CHECK, L"✓", T(S_CHECK), L"F7", 0);
        MADD(JDH_M_HTML, ID_C_HTML, L"", T(S_M_HTML), NULL, 0);
        MADD(JDH_M_EXE, ID_C_EXE, L"", T(S_M_EXE), NULL, 0);
        MADD(JDH_M_APK, ID_C_APK, L"", T(S_M_APK), NULL, 0);
        MADD(JDH_M_CONSOLE, ID_C_CONSOLE, L"", T(S_M_CONSOLE), NULL, 0);
        if (!MHIDE[JDH_M_RUNASK] || !MHIDE[JDH_M_PORT] || !MHIDE[JDH_M_EXPLORE]) menuSep(m);
        MADD(JDH_M_RUNASK, ID_C_RUNASK, L"", T(S_RUNASK), NULL, CFG.askRun);
        MADD(JDH_M_PORT, ID_C_PORT, L"", T(S_PB_MENU), NULL, 0);
        MADD(JDH_M_EXPLORE, ID_C_EXPLORE, L"🔎", T(S_EXPLORE), NULL, 0);
        /* 플러그인 명령 */
        if (NPLC) {
            menuSep(m);
            for (int k = 0; k < NPLC; k++) menuAdd(m, ID_PL_FIRST + k, L"🧩", PLC[k].menu, PLC[k].keys, 0);
        }
        menuSep(m);
        menuAdd(m, ID_F_EXIT, L"", T(S_F_EXIT), L"Alt+F4", 0);
        if (!p) {
            const int g[] = {ID_C_NEWFILE, ID_C_SAVE, ID_C_EXPLORE, ID_C_CLOSEP, ID_M_IMPORT, ID_M_ZIP, ID_C_PICON};
            for (int k = 0; k < 7; k++) EnableMenuItem(m, g[k], MF_GRAYED);
        }
        if (!p || run) {
            const int g[] = {ID_C_CHECK, ID_C_HTML, ID_C_EXE, ID_C_APK, ID_C_CONSOLE};
            for (int k = 0; k < 5; k++) EnableMenuItem(m, g[k], MF_GRAYED);
        }
        if (CURD < 0) EnableMenuItem(m, ID_F_CLOSETAB, MF_GRAYED);
        if (!NCLOSED) EnableMenuItem(m, ID_F_REOPEN, MF_GRAYED);
    } else if (i == 1) { /* 편집 */
        menuAdd(m, ID_E_UNDO, L"↶", T(S_E_UNDO), L"Ctrl+Z", 0);
        menuAdd(m, ID_E_REDO, L"↷", T(S_E_REDO), L"Ctrl+Y", 0);
        menuSep(m);
        menuAdd(m, ID_E_CUT, L"", T(S_E_CUT), L"Ctrl+X", 0);
        menuAdd(m, ID_E_COPY, L"", T(S_E_COPY), L"Ctrl+C", 0);
        menuAdd(m, ID_E_PASTE, L"", T(S_E_PASTE), L"Ctrl+V", 0);
        menuAdd(m, ID_E_SELALL, L"", T(S_E_SELALL), L"Ctrl+A", 0);
        menuAdd(m, ID_E_CLIP, L"📋", T(S_E_CLIP), L"Ctrl+Shift+V", 0);
        menuSep(m);
        menuAdd(m, ID_E_FIND, L"🔍", T(S_E_FIND), L"Ctrl+F", 0);
        menuAdd(m, ID_E_REPL, L"", T(S_E_REPL), L"Ctrl+H", 0);
        menuAdd(m, ID_E_GOTO, L"", T(S_E_GOTO), L"Ctrl+G", 0);
        menuSep(m);
        menuAdd(m, ID_E_DUP, L"", T(S_E_DUP), L"Ctrl+D", 0);
        menuAdd(m, ID_E_DELLN, L"", T(S_E_DELLN), L"Ctrl+Shift+K", 0);
        menuAdd(m, ID_E_UP, L"", T(S_E_UP), L"Alt+↑", 0);
        menuAdd(m, ID_E_DOWN, L"", T(S_E_DOWN), L"Alt+↓", 0);
        menuAdd(m, ID_E_COMMENT, L"", T(S_E_COMMENT), L"Ctrl+/", 0);
        menuAdd(m, ID_E_INDENT, L"", T(S_E_INDENT), L"Tab", 0);
        menuAdd(m, ID_E_OUTDENT, L"", T(S_E_OUTDENT), L"Shift+Tab", 0);
        if (!ed || !SendMessageW(hEdit, EM_CANUNDO, 0, 0)) EnableMenuItem(m, ID_E_UNDO, MF_GRAYED);
        if (!ed || !SendMessageW(hEdit, EM_CANREDO, 0, 0)) EnableMenuItem(m, ID_E_REDO, MF_GRAYED);
        if (!ed) {
            const int g[] = {ID_E_CUT,  ID_E_PASTE,   ID_E_DUP,    ID_E_DELLN,  ID_E_UP,
                             ID_E_DOWN, ID_E_COMMENT, ID_E_INDENT, ID_E_OUTDENT};
            for (int k = 0; k < 9; k++) EnableMenuItem(m, g[k], MF_GRAYED);
        }
        if (!tx) {
            const int g[] = {ID_E_FIND, ID_E_REPL, ID_E_GOTO};
            for (int k = 0; k < 3; k++) EnableMenuItem(m, g[k], MF_GRAYED);
        }
    } else { /* 보기 */
        menuAdd(m, ID_V_ZIN, L"", T(S_V_ZIN), L"Ctrl+=", 0);
        menuAdd(m, ID_V_ZOUT, L"", T(S_V_ZOUT), L"Ctrl+-", 0);
        menuAdd(m, ID_V_ZRESET, L"", T(S_V_ZRESET), L"Ctrl+0", 0);
        menuSep(m);
        int th = themeNow();
        const int tn[3] = {S_V_THDEF, S_V_THDARK, S_V_THLIGHT};
        for (int t = 0; t < 3; t++) menuAdd(m, ID_V_TH0 + t, L"", T(tn[t]), NULL, th == t);
        /* 플러그인 테마 */
        for (int k = 0; k < NPTH && k < 16; k++) menuAdd(m, ID_V_TH0 + 3 + k, L"🧩", PTH[k].name, NULL, th == 3 + k);
        menuSep(m);
        menuAdd(m, ID_V_PROJ, L"", T(S_V_PROJ), L"Alt+1", EXPL && !HIDEP[JDH_PANE_PROJECT]);
        menuAdd(m, ID_V_LOG, L"", T(S_V_LOG), L"Alt+4", LOGV);
        menuAdd(m, ID_V_FULL, L"", T(S_V_FULL), L"F11", FULLS);
        if (ZOOM == 100) EnableMenuItem(m, ID_V_ZRESET, MF_GRAYED);
    }
#undef MADD
    return m;
}

static int MBSHOT; /* 시험 (--shots): 열린 메뉴를 찍고 닫음 */

static void CALLBACK mbarShotT(HWND h, UINT m, UINT_PTR id, DWORD t) {
    (void)h;
    (void)m;
    (void)t;
    KillTimer(NULL, id);
    if (!MBSHOT) return;
    static const wchar_t *nm[3] = {L"mfile", L"medit", L"mview"};
    wchar_t p[MAX_PATH + 16];
    _snwprintf(p, MAX_PATH + 16, L"%ls-%ls.bmp", SELFOUT, nm[(MBSHOT - 1) % 3]);
    p[MAX_PATH + 15] = 0;
    saveScreenOf(hMain, p);
    MBSHOT = 0;
    EndMenu();
}

static void mbarOpen(int i) {
    if (i == MBLASTI && GetTickCount() - MBSHUT < 400) {
        MBLASTI = -1;
        return;
    } /* 열린 메뉴의 단어를 다시 누름 = 닫기만 */
    HWND keep = GetFocus();
    while (i >= 0 && i < 3) {
        MBCUR = i;
        MBNEXT = -1;
        InvalidateRect(hBtn[B_MFILE + i], NULL, FALSE);
        HMENU m = mbarBuild(i);
        RECT br;
        GetWindowRect(hBtn[B_MFILE + i], &br);
        MBHOOK = SetWindowsHookExW(WH_MSGFILTER, mbarHook, NULL, GetCurrentThreadId());
        int cmd = (int)TrackPopupMenu(m, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD, br.left, br.bottom + SC(4), 0,
                                      hMain, NULL);
        if (MBHOOK) UnhookWindowsHookEx(MBHOOK);
        MBHOOK = NULL;
        DestroyMenu(m);
        MBCUR = -1;
        InvalidateRect(hBtn[B_MFILE + i], NULL, FALSE);
        if (cmd) {
            MBLASTI = -1;
            if (keep && IsWindowVisible(keep)) SetFocus(keep);
            SendMessageW(hMain, WM_COMMAND, cmd, 0);
            return;
        }
        if (MBNEXT < 0) {
            MBSHUT = GetTickCount();
            MBLASTI = i;
        }
        i = MBNEXT;
    }
    if (keep && IsWindowVisible(keep)) SetFocus(keep);
}

static void mbarCmd(int id) {
    HWND f = GetFocus(), tgt = f == hLog ? hLog : hEdit;
    switch (id) {
        case ID_E_UNDO: SendMessageW(hEdit, EM_UNDO, 0, 0); break;
        case ID_E_REDO: SendMessageW(hEdit, EM_REDO, 0, 0); break;
        case ID_E_CUT:
            if (edWritable()) SendMessageW(hEdit, WM_CUT, 0, 0);
            break;
        case ID_E_COPY: SendMessageW(tgt, WM_COPY, 0, 0); break;
        case ID_E_PASTE:
            if (edWritable()) SendMessageW(hEdit, EM_PASTESPECIAL, CF_UNICODETEXT, 0);
            break;
        case ID_E_SELALL: {
            CHARRANGE a = {0, -1};
            SendMessageW(tgt, EM_EXSETSEL, 0, (LPARAM)&a);
            if (tgt == hLog) return;
            break;
        }
        case ID_E_CLIP: cmdClip(); return;
        case ID_E_FIND: cmdFind(0); return;
        case ID_E_REPL: cmdFind(1); return;
        case ID_E_GOTO: cmdGoto(); return;
        case ID_E_DUP: edDup(); break;
        case ID_E_DELLN: edDelLines(); break;
        case ID_E_UP: edMove(-1); break;
        case ID_E_DOWN: edMove(1); break;
        case ID_E_COMMENT: edComment(); break;
        case ID_E_INDENT: edEachLine(1, NULL); break;
        case ID_E_OUTDENT: edEachLine(2, NULL); break;
        case ID_V_ZIN: zoomSet(ZOOM + 10); return;
        case ID_V_ZOUT: zoomSet(ZOOM - 10); return;
        case ID_V_ZRESET: zoomSet(100); return;
        case ID_V_PROJ:
            EXPL = !EXPL;
            if (EXPL) {
                PANON = -1;
                BELOWSHOW = 0;
            }
            layout();
            InvalidateRect(hMain, NULL, FALSE);
            return;
        case ID_V_LOG:
            LOGV = !LOGV;
            layout();
            InvalidateRect(hMain, NULL, FALSE);
            return;
        case ID_V_FULL: fullToggle(); return;
        case ID_F_REOPEN: reopenClosed(); return;
        case ID_F_CLOSETAB: closeDoc(CURD); return;
        case ID_F_RECENT: projMenu(); return;
        case ID_F_EXIT: PostMessageW(hMain, WM_CLOSE, 0, 0); return;
        default:
            if (id >= ID_V_TH0 && id < ID_V_TH0 + 3 + NPTH) themePick(id - ID_V_TH0);
            return;
    }
    if (IsWindowVisible(hEdit)) SetFocus(hEdit);
}
