/* d26_wndproc.c — 주 창의 메시지 처리
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static int DRAG;
static int DRAGY0, DRAGH0;

static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_FINDMSG && WM_FINDMSG) {
        onFindMsg((FINDREPLACEW *)lp);
        return 0;
    }
    switch (msg) {
        case WM_SIZE: layout(); return 0;
        /* 알트탭으로 나갔다 오면 포커스가 창 자체로 가서 편집기 커서 · 선택이 사라진 것처럼 보이고 다음 클릭에 풀림 →
     * 떠날 때 포커스를 기억했다가 돌아오면 그대로 (선택 · 커서 위치 유지) */
        case WM_ACTIVATE: {
            static HWND focSave;
            /* 돌아옴 (1.5초에 한 번까지) */
            if (LOWORD(wp) != WA_INACTIVE && !HIWORD(wp)) {
                static DWORD lastF;
                DWORD nw = GetTickCount();
                if (nw - lastF > 1500) {
                    lastF = nw;
                    LINTGEN++; /* 밖에서 파일이 바뀌었을 수 있음 */
                    if (CURD >= 0 && DOCS[CURD].lintLn > 0) lintStart(CURD);
                    plFire(JDH_EV_FOCUS, L"");
                }
            }
            if (LOWORD(wp) == WA_INACTIVE) {
                acClose();
                HWND f = GetFocus();
                if (f && IsChild(h, f)) focSave = f;
            } else if (!HIWORD(wp) && focSave && IsWindow(focSave) && IsWindowVisible(focSave) && IsChild(h, focSave)) {
                SetFocus(focSave);
                return 0;
            }
            break;
        }
        case WM_APP + 77: devRestart(); return 0; /* 쓰던 플러그인의 새 판을 놓은 뒤 「예」 = 다시 엶 */
        case WM_DROPFILES: { /* .jbp = 플러그인 설치 · 그 밖 = 프로젝트로 복사 (탐색기 폴더 위 = 그 폴더 · 0.9.6) */
            HDROP hd = (HDROP)wp;
            dropFiles(hd, 0, 0);
            DragFinish(hd);
            return 0;
        }
        case WM_CLIPBOARDUPDATE: clipGrab(); return 0; /* 클립보드 기록 */
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC wdc = BeginPaint(h, &ps);
            RECT r;
            GetClientRect(h, &r);
            HDC dc = CreateCompatibleDC(wdc);
            HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom);
            HGDIOBJ ob = SelectObject(dc, bm);
            fillRect(dc, 0, 0, r.right, r.bottom, TH.bg);
            paintMain(dc);
            BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
            SelectObject(dc, ob);
            DeleteObject(bm);
            DeleteDC(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_CTLCOLORLISTBOX: {
            HDC dc = (HDC)wp;
            SetBkColor(dc, TH.panel2);
            SetTextColor(dc, TH.text);
            return (LRESULT)brPanel2;
        }
        case WM_INITMENUPOPUP:
            if (NUMSUB) UMPEND = (HMENU)wp;
            break;
        /* 플러그인 메뉴: 체크된 줄 (지금 값 · 지금 지점) 을 열리자마자 선택 상태로 · 하위 메뉴도 펼쳐질 때 */
        case WM_ENTERIDLE:
            if (wp == MSGF_MENU && UMSEL >= 0 && lp) {
                int k = UMSEL;
                UMSEL = -1;
                SendMessageW((HWND)lp, 0x01E5 /* MN_SELECTITEM */, (WPARAM)k, 0);
            }
            if (wp == MSGF_MENU && UMPEND) {
                HMENU sm = UMPEND;
                UMPEND = NULL;
                int k = -1;
                for (int z = 0; z < NUMSUB; z++)
                    if (UMSUBM[z] == sm) k = UMSUBP[z];
                if (k >= 0)
                    for (HWND w = FindWindowExW(NULL, NULL, L"#32768", NULL); w;
                         w = FindWindowExW(NULL, w, L"#32768", NULL))
                        if (IsWindowVisible(w) && (HMENU)SendMessageW(w, 0x01E1 /* MN_GETHMENU */, 0, 0) == sm) {
                            SendMessageW(w, 0x01E5, (WPARAM)k, 0);
                            break;
                        }
            }
            break;
        case WM_MEASUREITEM: {
            MEASUREITEMSTRUCT *m = (MEASUREITEMSTRUCT *)lp;
            if (m->CtlType == ODT_MENU) {
                menuMeasure(m);
                return TRUE;
            }
            if (m->CtlType == ODT_LISTBOX) {
                m->itemHeight = SC(26);
                return TRUE;
            }
            break;
        }
        case WM_DRAWITEM: {
            DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)lp;
            if (d->CtlType == ODT_MENU) {
                menuDraw(d);
                return TRUE;
            }
            if (d->CtlType == ODT_BUTTON) {
                drawBtn(d);
                return TRUE;
            }
            if (d->CtlType == ODT_LISTBOX && d->itemID != (UINT)-1) { /* 자동완성 줄: 이름 · 설명 (흐리게) */
                RECT rc = d->rcItem;
                int sel = (d->itemState & ODS_SELECTED) != 0;
                fillRect(d->hDC, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top,
                         sel ? mix(TH.panel2, TH.accent, 60) : TH.panel2);
                if (sel) fillRect(d->hDC, rc.left, rc.top, SC(3), rc.bottom - rc.top, TH.accent);
                wchar_t t[300];
                SendMessageW(d->hwndItem, LB_GETTEXT, d->itemID, (LPARAM)t);
                wchar_t *tab = wcschr(t, L'\t');
                if (tab) *tab++ = 0;
                { /* 종류 아이콘 (Lite 와 같음: x 변수 · ƒ 함수 · {} 모듈 · T 형식 · ▤ 키워드 · ◇ 상수 · ⬚ 스니펫) */
                    static HFONT fSym;
                    static int fPx;
                    int px = SC(14);
                    if (!fSym || fPx != px) {
                        if (fSym) DeleteObject(fSym);
                        fSym = CreateFontW(-px, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                                           L"Segoe UI Symbol");
                        fPx = px;
                    }
                    int ki = (int)d->itemID < nAcShown ? acKind(acAt(acShown[d->itemID])->kind) : 9;
                    textAt(d->hDC, fSym, ACK[ki].c, rc.left + SC(6), rc.top, SC(20), rc.bottom - rc.top, ACK[ki].ic,
                           DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
                int lx = rc.left + SC(30);
                textAt(d->hDC, hFontCode, TH.text, lx, rc.top, rc.right - lx - SC(4), rc.bottom - rc.top, t,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                if (tab) {
                    int lw = textW(d->hDC, hFontCode, t) + SC(18);
                    textAt(d->hDC, hFontSmall, TH.dim, lx + lw, rc.top, rc.right - lx - lw - SC(6), rc.bottom - rc.top,
                           tab, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
                }
                return TRUE;
            }
            break;
        }
        case WM_SETCURSOR: {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            RECT r;
            GetClientRect(h, &r);
            int py = runTop(r.bottom);
            if ((HWND)wp == h && LOGV && pt.x >= STW && pt.x < r.right - RSTW && pt.y >= py - SC(3) &&
                pt.y < py + SC(4)) {
                SetCursor(LoadCursor(NULL, IDC_SIZENS));
                return TRUE;
            }
            /* 사이드바 폭 */
            {
                int sw = sideW(r.right), ex = r.right - RSTW - sw;
                if ((HWND)wp == h && sw && !SMAX && pt.y >= TBH && pt.y < py && pt.x >= ex - SC(3) &&
                    pt.x < ex + SC(4)) {
                    SetCursor(LoadCursor(NULL, IDC_SIZEWE));
                    return TRUE;
                }
            }
            break;
        }
        case WM_LBUTTONDOWN: {
            RECT r;
            GetClientRect(h, &r);
            int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp), py = runTop(r.bottom);
            if (x < STW) { /* 도구 창 줄: 프로젝트 · 실행 창 보이기 / 숨기기 */
                for (int k = 0; k < 2; k++) {
                    RECT ic = stripeIcon(k, r.bottom);
                    if (y >= ic.top && y < ic.bottom) {
                        if (k == 0) {
                            EXPL = !EXPL;
                            if (EXPL) {
                                PANON = -1;
                                BELOWSHOW = 0;
                            }
                        } else LOGV = !LOGV;
                        layout();
                        InvalidateRect(h, NULL, FALSE);
                    }
                }
                for (int k = 0; k < NPLP; k++) {
                    RECT ic = stripeIcon(2 + k, r.bottom);
                    if (y >= ic.top && y < ic.bottom) {
                        PANON = PANON == k ? -1 : k;
                        if (PANON >= 0) {
                            EXPL = 0;
                            BELOWSHOW = 0;
                        }
                        layout();
                        InvalidateRect(h, NULL, FALSE);
                    }
                }
                /* 폴더 아래 창 */
                if (belowVis()) {
                    RECT ic = stripeIcon(2 + NPLP, r.bottom);
                    if (y >= ic.top && y < ic.bottom) {
                        BELOWSHOW = !BELOWSHOW;
                        if (BELOWSHOW) {
                            EXPL = 0;
                            PANON = -1;
                        } else EXPL = 1;
                        layout();
                        InvalidateRect(h, NULL, FALSE);
                    }
                }
                return 0;
            }
            if (RSTW && x >= r.right - RSTW) { /* 오른쪽 도구 창 줄: 사이드바 펼치기 / 접기 */
                for (int k = 0; k < NPLS; k++) {
                    RECT ic = sideIcon(k, r.right);
                    if (y >= ic.top && y < ic.bottom) {
                        SIDEON = SIDEON == k ? -1 : k;
                        layout();
                        viewSync();
                        InvalidateRect(h, NULL, FALSE);
                        cfgSave();
                    }
                }
                return 0;
            }
            {
                int sw = sideW(r.right), ex = r.right - RSTW - sw;
                if (sw) {
                    RECT f = sideFold(r.right);
                    if (x >= f.left && x < f.right && y >= f.top && y < f.bottom) {
                        SIDEON = -1;
                        SIDEMAX = 0;
                        layout();
                        viewSync();
                        InvalidateRect(h, NULL, FALSE);
                        cfgSave();
                        return 0;
                    }
                    RECT m = sideMaxR(r.right);
                    if (x >= m.left && x < m.right && y >= m.top && y < m.bottom) {
                        SIDEMAX = !SIDEMAX;
                        layout();
                        viewSync();
                        InvalidateRect(h, NULL, TRUE);
                        return 0;
                    }
                    if (!SMAX && y >= TBH && y < py && x >= ex - SC(3) && x < ex + SC(4)) {
                        DRAG = 2;
                        DRAGY0 = x;
                        DRAGH0 = SIDEW;
                        SetCapture(h);
                        return 0;
                    }
                }
            }
            if (LOGV && x >= STW && y >= py - SC(3) && y < py + SC(4)) {
                DRAG = 1;
                DRAGY0 = y;
                DRAGH0 = LOGH;
                SetCapture(h);
            }
            return 0;
        }
        case WM_MOUSEMOVE:
            if (DRAG == 1) {
                LOGH = DRAGH0 + MulDiv(DRAGY0 - GET_Y_LPARAM(lp), 96, DPI);
                if (LOGH < 60) LOGH = 60;
                layout();
            } else if (DRAG == 2) {
                SIDEW = DRAGH0 + MulDiv(DRAGY0 - GET_X_LPARAM(lp), 96, DPI);
                if (SIDEW < 220) SIDEW = 220;
                if (SIDEW > 1200) SIDEW = 1200;
                layout();
            }
            return 0;
        case WM_LBUTTONUP:
            if (DRAG) {
                if (DRAG == 2) cfgSave();
                DRAG = 0;
                ReleaseCapture();
            }
            return 0;
        case WM_COMMAND: {
            int id = LOWORD(wp);
            if (id >= ID_PL_FIRST && id < ID_PL_FIRST + NPLC) {
                PLC[id - ID_PL_FIRST].fn(PLC[id - ID_PL_FIRST].ud);
                return 0;
            }
            /* 플러그인 도구 막대 단추 (API 2) */
            if (id >= ID_PLB_FIRST && id < ID_PLB_FIRST + NPLB) {
                PLB[id - ID_PLB_FIRST].fn(PLB[id - ID_PLB_FIRST].ud);
                return 0;
            }
            if (id >= ID_BTN && id < ID_BTN + B_N) {
                switch (id - ID_BTN) {
                    case B_SHELL: cmdShell(); break;
                    case B_DEBUG: cmdDebug(); break;
                    case B_DCONT: dbgGo("run"); break;
                    case B_DOVER: dbgGo("over"); break;
                    case B_DINTO: dbgGo("into"); break;
                    case B_DOUT: dbgGo("out"); break;
                    case B_RUN: cmdRun(); break;
                    case B_STOP: cmdStop(); break;
                    case B_CHECK: runJdhCmd(L"check", L"jdh check"); break;
                    case B_MENU: mainMenu(); break;
                    case B_MFILE: mbarOpen(0); return 0;
                    case B_MEDIT: mbarOpen(1); return 0;
                    case B_MVIEW: mbarOpen(2); return 0;
                    case B_MSET: cmdSettings(); break;
                    /* 선택된 폴더 안에 (웹 판처럼) */
                    case B_ADDFILE:
                        selDir();
                        cmdNewFile(0);
                        break;
                    case B_ADDDIR:
                        selDir();
                        cmdNewFile(1);
                        break;
                    case B_RENAMEB:
                        if (selPath()) cmdRename();
                        else status(L"%ls", T(S_PICKFIRST));
                        break;
                    case B_DELB:
                        if (selPath()) cmdDelete();
                        else status(L"%ls", T(S_PICKFIRST));
                        break;
                    case B_MOREB: moreMenu(); break;
                    case B_CLEAR:
                        SetWindowTextW(hLog, L"");
                        LOGBOL = 1;
                        for (int i = 0; i < NLK; i++) free(LKS[i].url);
                        NLK = 0;
                        break;
                    case B_PROJ: projMenu(); break;
                    case B_SET: cmdSettings(); break;
                    case B_HIDE:
                        LOGV = 0;
                        layout();
                        break;
                    case B_WNEW: newProjMenu(); break;
                    case B_WOPEN: cmdOpen(); break;
                }
                SetFocus(hEdit);
                return 0;
            }
            if (id >= ID_R_FIRST && id < ID_R_FIRST + 12) {
                recentLoad();
                int k = id - ID_R_FIRST;
                if (k < NRECENT) {
                    wchar_t d[MAX_PATH];
                    wcscpy(d, RECENT[k]);
                    if (!PROJ[0] || _wcsicmp(d, PROJ)) openProject(d);
                }
                return 0;
            }
            if (id >= ID_E_UNDO && id <= ID_MB_LAST) {
                mbarCmd(id);
                return 0;
            } /* 메뉴 막대 (편집 · 보기 · 파일 추가 항목) */
            switch (id) {
                case ID_C_NEWFILE:
                    if (!PROJ[0]) return 0;
                    MENUPATH[0] = 0;
                    cmdNewFile(0);
                    edFocus();
                    return 0;
                case ID_C_NEWP: newProjMenu(); return 0;
                case ID_C_OPEN: cmdOpen(); return 0;
                case ID_C_SAVE: saveUser(-1); return 0;
                case ID_C_CHECK: runJdhCmd(L"check", L"jdh check"); return 0;
                case ID_C_HTML: cmdHtml(); return 0;
                /* 빌드 전에: 디버그 창 (콘솔 · print · 오류) 을 같이 띄우는 EXE 로 만들지 묻기 — 서버 프로젝트는 늘 콘솔이라
         * 묻지 않음 */
                case ID_C_EXE: {
                    wchar_t sb[MAX_PATH];
                    int srvP = 0;
                    if (PROJ[0]) {
                        _snwprintf(sb, MAX_PATH, L"%ls\\server.bat", PROJ);
                        sb[MAX_PATH - 1] = 0;
                        srvP = fileExists(sb);
                    }
                    int a = SELFTEST || srvP || !PROJ[0]
                                ? IDNO
                                : MessageBoxW(hMain, T(S_EXE_CON), L"JawBreaker Dev.",
                                              MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2);
                    if (a == IDCANCEL) return 0;
                    runJdhCmd(a == IDYES ? L"build exe --console" : L"build exe", L"jdh build exe");
                    return 0;
                }
                case ID_C_APK: cmdApk(); return 0;
                case ID_C_CONSOLE: consoleMenu(); return 0;
                case ID_C_CNDECK: runJdhCmd(L"build deck", L"jdh build deck"); return 0;
                case ID_C_CNNRO:
                    if (SELFTEST ||
                        MessageBoxW(hMain, T(S_CN_ASK), L"JawBreaker Dev.", MB_OKCANCEL | MB_ICONWARNING) == IDOK)
                        runJdhCmd(L"build switch", L"jdh build switch");
                    return 0;
                case ID_C_CNPSW: runJdhCmd(L"build port --console switch", L"jdh build port"); return 0;
                case ID_C_CNPXB: runJdhCmd(L"build port --console xbox", L"jdh build port"); return 0;
                case ID_C_CNPPS: runJdhCmd(L"build port --console ps", L"jdh build port"); return 0;
                case ID_C_NEWPROG: cmdNewProject(0); return 0;
                case ID_C_SRVJB: cmdNewProject(1); return 0;
                case ID_C_SRVNODE: cmdNewProject(2); return 0;
                case ID_C_SRVPY: cmdNewProject(3); return 0;
                case ID_C_SRVPHP: cmdNewProject(4); return 0;
                case ID_C_RUNASK:
                    CFG.askRun = !CFG.askRun;
                    cfgSave();
                    return 0;
                case ID_C_SETTINGS: cmdSettings(); return 0;
                case ID_C_PICON: cmdProjIcon(PROJ); return 0;
                case ID_C_PORT: cmdPort(); return 0;
                case ID_C_CLOSEP: closeProject(); return 0;
                case ID_M_IMPORT: cmdImport(); return 0;
                case ID_M_ZIP: cmdZip(); return 0;
                case ID_C_EXPLORE: MENUPATH[0] = 0; /* 프로젝트 폴더 · 아래 ID_M_EXPLORE 로 이어짐 */
                case ID_M_EXPLORE: {
                    wchar_t d[MAX_PATH];
                    menuDir(d);
                    ShellExecuteW(hMain, L"explore", d, NULL, NULL, SW_SHOWNORMAL);
                    return 0;
                }
                case ID_M_NEWFILE:
                    cmdNewFile(0);
                    edFocus();
                    return 0;
                case ID_M_NEWDIR:
                    cmdNewFile(1);
                    edFocus();
                    return 0;
                case ID_M_RENAME:
                    cmdRename();
                    edFocus();
                    return 0;
                case ID_M_DELETE:
                    cmdDelete();
                    edFocus();
                    return 0;
                case ID_EDIT:
                    if (HIWORD(wp) == EN_CHANGE && !COLORING && CURD >= 0) {
                        DOCS[CURD].ver++;
                        LINTGEN++;
                        lkEdit(); /* 빨간 줄 검사는 저장할 때만 (전에는 0.7 초 쉬면) */
                        if (!DOCS[CURD].dirty) {
                            DOCS[CURD].dirty = 1;
                            tabLabel(CURD);
                        }
                        SetTimer(h, TIMER_COLOR, 80, NULL);
                        InvalidateRect(hGut, NULL, FALSE);
                        InvalidateRect(hTabs, NULL, FALSE);
                    }
                    if (HIWORD(wp) == EN_VSCROLL || HIWORD(wp) == EN_UPDATE) InvalidateRect(hGut, NULL, FALSE);
                    return 0;
                case ID_AC:
                    if (HIWORD(wp) == LBN_DBLCLK) acAccept();
                    else if (HIWORD(wp) == LBN_SELCHANGE) {
                        int k = (int)SendMessageW(hAc, LB_GETCURSEL, 0, 0);
                        if (k >= 0 && k < nAcShown) {
                            AcItem *a = acAt(acShown[k]);
                            status(L"%ls %ls — %ls", a->label, a->detail, a->doc);
                        }
                    }
                    return 0;
            }
            break;
        }
        case WM_TIMER:
            /* 여러 줄 주석이 있는 언어: 아래 줄도 다시 (뒤에서) */
            if (wp == TIMER_COLOR) {
                KillTimer(h, TIMER_COLOR);
                if (COMPOSING) SetTimer(h, TIMER_COLOR, 150, NULL);
                else {
                    colorVisible();
                    if (CURD >= 0 && lgBlock(langOf(DOCS[CURD].path))) {
                        BGLINE = (int)SendMessageW(hEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
                        SetTimer(h, TIMER_BGCOLOR, 15, NULL);
                    }
                }
            } else if (wp == TIMER_BGCOLOR) colorBackground();
            else if (wp == TIMER_AUTOSAVE) autosaveNow();
            else if (wp == TIMER_DIRSYNC) dirsyncTick();
            else if (wp == TIMER_LINT) {
                if (COMPOSING) SetTimer(h, TIMER_LINT, 300, NULL);
                else {
                    KillTimer(h, TIMER_LINT);
                    lintStart(CURD);
                }
            }
            return 0;
        case MM_MCINOTIFY: ambNotify(wp, lp); return 0;
        case WM_NOTIFY: {
            NMHDR *nh = (NMHDR *)lp;
            if (nh->idFrom == ID_LOG && nh->code == EN_LINK) { /* 로그의 링크 [[…]] → 브라우저 */
                ENLINK *el = (ENLINK *)lp;
                if (el->msg == WM_LBUTTONUP)
                    for (int i = NLK - 1; i >= 0; i--)
                        if (el->chrg.cpMin >= LKS[i].a && el->chrg.cpMin < LKS[i].b) {
                            ShellExecuteW(hMain, L"open", LKS[i].url, NULL, NULL, SW_SHOWNORMAL);
                            return 1;
                        }
                return 0;
            }
            /* 코드 칸에 놓은 파일 = 경로 (RichEdit 가 넣지 않게 0) */
            if (nh->idFrom == ID_EDIT && nh->code == EN_DROPFILES) {
                ENDROPFILES *df = (ENDROPFILES *)lp;
                dropFiles((HDROP)df->hDrop, 1, df->cp);
                return 0;
            }
            if (nh->idFrom == ID_EDIT && nh->code == EN_SELCHANGE) {
                InvalidateRect(hPath, NULL, FALSE);
                InvalidateRect(hGut, NULL, FALSE);
                return 0;
            }
            if (nh->idFrom == ID_TREE && nh->code == TVN_SELCHANGEDW) {
                /* 줄이 골라지는 것만으로는 열지 않음 — 글자로 이름 찾기 · 목록 다시 만들기에 옆 파일 (run.bat 등) 이
             * 열리지 않게 · 열기 = 누르기 · Enter (treeSub) */
                return 0;
            } else if (nh->idFrom == ID_TREE && nh->code == NM_RCLICK) {
                treeMenu();
                return 1;
            } else if (nh->idFrom == ID_TREE &&
                       nh->code == NM_CUSTOMDRAW) { /* 줄을 직접 그림 (ㄴ · ▸ · 폴더 · 파일 아이콘) */
                NMTVCUSTOMDRAW *cd = (NMTVCUSTOMDRAW *)lp;
                if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
                if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) return treeDraw(cd);
                return CDRF_DODEFAULT;
            }
            return 0;
        }
        case WM_APP_OUT: {
            wchar_t *w = (wchar_t *)lp;
            if (DBGON) dbgOut(w);
            else logAppend(w);
            /* 첫 오류 줄 = 본문 바탕 + 줄 번호 칸을 빨갛게 (문법 검사 오류와 같게) */
            for (wchar_t *q = w; (q = wcsstr(q, L"✖")); q++) {
                wchar_t full[MAX_PATH];
                int ln;
                if (parseErr(q, full, &ln) && !ERRLINE) {
                    wcscpy(ERRPATH, full);
                    ERRLINE = ln;
                    ERRVER = -1;
                    for (int k = 0; k < NDOCS; k++)
                        if (!_wcsicmp(DOCS[k].path, full)) ERRVER = DOCS[k].ver;
                    wchar_t *m = q;
                    while (*m && *m != L'\r' && *m != L'\n' && !(m[0] == L' ' && m[1] == L' ')) m++;
                    while (*m == L' ') m++;
                    int n = 0;
                    while (n < 159 && m[n] && m[n] != L'\r' && m[n] != L'\n') {
                        ERRMSG[n] = m[n];
                        n++;
                    }
                    ERRMSG[n] = 0;
                    if (errIn(CURD)) {
                        lintMark();
                        status(T(S_LINT_ERR), baseName(ERRPATH), ERRLINE, ERRMSG);
                    }
                    if (hGut) InvalidateRect(hGut, NULL, FALSE);
                }
            }
            free(w);
            return 0;
        }
        case WM_APP_LINT: lintDone((LintRes *)lp); return 0;
        case WM_APP_END: {
            RUNTAB[0] = 0;
            logLine(T(S_DONE), (unsigned long)wp, (GetTickCount() - childStart) / 1000.0);
            {
                wchar_t ec[16];
                _snwprintf(ec, 16, L"%lu", (unsigned long)wp);
                ec[15] = 0;
                plFire(JDH_EV_RUNEND, ec);
            }
            if (childJob) {
                CloseHandle(childJob);
                childJob = NULL;
            }
            if (childProc) {
                CloseHandle(childProc);
                childProc = NULL;
            }
            if (hChildIn) {
                CloseHandle(hChildIn);
                hChildIn = NULL;
            }
            if (DBGON) {
                DBGON = 0;
                DBGPAUSE = 0;
                DBGLINE = 0;
                free(DBGCARRY);
                DBGCARRY = NULL;
                dbgButtons();
                if (hGut) InvalidateRect(hGut, NULL, FALSE);
            }
            enableButtons();
            treeReload();
            if (SELFTEST && !EMUSHOT) selftestNext();
            return 0;
        }
        case WM_CLOSE:
            if (!askSaveAll()) return 0;
            cmdStop();
            DestroyWindow(h);
            return 0;
        case WM_DESTROY:
            mediaClose();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
