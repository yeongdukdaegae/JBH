/* ml_act.h — 값 입력 · 단추 누름
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- 칸 입력 (값 칩을 누르면 그 자리에) ---- */
static void edTyped(const char *t, void *ud) { /* uAsk → 칸 값 */
    (void)ud;
    int f = EDF;
    EDF = -1;
    if (!t || f < 0) {
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (f >= 100) {
        KAn *A = kCurA();
        if (A && KSELM >= 0 && KSELM < A->nt) {
            char *e;
            double x = strtod(t, &e);
            if (e != t) kMvSet(&A->tr[KSELM], f - 100, x);
        }
    } else {
        wchar_t *w = jpU2W(t);
        if (w) {
            applyField(f, w);
            free(w);
        }
    }
    InvalidateRect(PREV, NULL, FALSE);
}

static void edAsk(int f, const wchar_t *init) {
    EDF = f;
    char *u = jpW2U(init), *tt = jpW2U(T(L"N_PROP"));
    H->uAsk(tt, u, edTyped, NULL);
    free(u);
    free(tt);
}

static void edEnd(int commit) { (void)commit; }

static void edStartMv(int f) { /* 무브먼트 값 칸에 바로 입력 */
    KAn *A = kCurA();
    if (!A || KSELM < 0 || KSELM >= A->nt) return;
    wchar_t w[40];
    _snwprintf(w, 40, L"%g", round(kMvGet(&A->tr[KSELM], f) * 1e4) / 1e4);
    w[39] = 0;
    edAsk(100 + f, w);
}

static void edStart(int f) {
    if (SELN < 0 || SELN >= NN) return;
    Node *n = &ND[SELN];
    wchar_t w[80] = L"";
    if (f == 20) MultiByteToWideChar(CP_UTF8, 0, n->id, -1, w, 80);
    else if (f == 23)
        MultiByteToWideChar(CP_UTF8, 0, FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color, -1, w, 80);
    else if (f == 24) _snwprintf(w, 80, L"%d", n->sides);
    else if (f == 31) _snwprintf(w, 80, L"%d", n->layer);
    else if (f == 26) {
        if (hasPts(n)) _snwprintf(w, 80, L"%d", n->res);
        else {
            int L = 0;
            for (int q = 0; q < n->npr && q < 4; q++)
                L += _snwprintf(w + L, 80 - L, L"%ls%g", q ? L" " : L"", n->prm[q]);
        }
    } else if (f == 29) {
        if (!n->nbl) return;
        int p = PTI < n->nbl ? PTI : n->nbl - 1;
        if (!strcmp(n->kind, "blob"))
            _snwprintf(w, 80, L"%g %g %g %g", n->bl[p][0], n->bl[p][1], n->bl[p][2], n->bl[p][3]);
        else _snwprintf(w, 80, L"%g %g", n->bl[p][0], n->bl[p][1]);
    } else if (f == 30) {
        if (!n->ncv) return;
        float *c = n->cv[n->ncv - 1];
        _snwprintf(w, 80, L"%d %g %d", (int)c[0], c[1], (int)c[2]);
    } else {
        double v[15];
        nodeVals(n, v);
        if (f < 2 && pcdOn()) _snwprintf(w, 80, L"%g", round(pcdTo(f, v[f])));
        else _snwprintf(w, 80, L"%g", round(v[f] * 1e4) / 1e4);
    }
    w[79] = 0;
    edAsk(f, w);
}

/* 고르기 목록 (uMenu · 고르면 나중에 popDone) — PPK = 무엇을 고르는지 */
enum { PP_MVTY = 1, PP_MVAX, PP_EASE, PP_FACE, PP_BODY2, PP_BODY3, PP_SMO, PP_PT };

static int PPK;
static void popDone(int r, void *ud);

static void popup(const wchar_t **items, int n, int cur, int kind) {
    size_t cap = 64;
    for (int i = 0; i < n; i++) cap += wcslen(items[i]) * 4 + 8;
    char *s = malloc(cap);
    if (!s) return;
    size_t L = 0;
    s[0] = 0;
    for (int i = 0; i < n; i++) {
        char *u = jpW2U(items[i]);
        L += (size_t)snprintf(s + L, cap - L, "%s%s%s", i ? "\n" : "", i == cur ? "\xE2\x9C\x93 " : "", u ? u : "");
        free(u);
    }
    PPK = kind;
    H->uMenu(s, popDone, NULL);
    free(s);
}

static void playTimer(int on);

static void doAct(int a) {
    switch (a) {
        case A_CUBE:
        case A_BALL:
        case A_PLANE:
        case A_POLY:
            addShape(a - A_CUBE);
            PAN[P_PROP] = 1;
            break;
        case A_GROUP: groupChecked(); break;
        case A_UNGROUP: ungroupSel(); break;
        case A_DEL: delSel(); break;
        case A_COPY: doCopy(); break;
        case A_PASTE: doPaste(); break;
        case A_OPEN: fileDlg(0); break;
        case A_SAVE: fileDlg(1); break;
        case A_ALL:
        case A_ONE:
            ONLY = a == A_ONE;
            fitView();
            break;
        case A_COL: COLV = !COLV; break;
        /* 게임 좌표 ↔ 페이지 좌표 */
        case A_PCD:
            if (PCDV) {
                PCDV = 0;
                H->status(T(L"M_PCDOFF"));
            } else if (pcdLoad()) {
                PCDV = 1;
                H->status(T(L"M_PCDON"));
            } else H->status(T(L"M_PCDNONE"));
            refresh(0);
            break;
        case A_FLAT: setSmoothSel(-1); break;
        case A_SMOOTH: setSmoothSel(0); break;
        case A_SUB1:
        case A_SUB2:
        case A_SUB3: setSmoothSel(a - A_SUB1 + 1); break;
        case A_TOMESH: toSurface(); break;
        case A_PTADD: ptAdd(0); break;
        case A_PTDEL: ptAdd(1); break;
        case A_CURVE:
            curveAdd(0);
            PAN[P_PROP] = 1;
            break;
        case A_CVDEL: curveAdd(1); break;
        default:
            if (a >= A_SH0 && a <= A_SURF) {
                addKind(a);
                PAN[P_PROP] = 1;
            }
            break;
    }
    InvalidateRect(PREV, NULL, FALSE);
}

static void clickHit(int i, int x, int y) {
    Hit *h = &HT[i];
    (void)x;
    (void)y;
    if (h->k == K_STRIP) {
        int p = h->a;
        int was = PAN[p];
        if (p >= P_ADD && p <= P_VIEW) PAN[P_ADD] = PAN[P_CODE] = PAN[P_VIEW] = 0;
        PAN[p] = !was;
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    /* 만들기 · 코드 목록은 고르면 닫힘 (보기는 남음) */
    if (h->k != K_ACT || h->a < A_ALL || (h->a >= A_SH0 && h->a < A_PTADD) || h->a == A_CURVE) {
        if (h->k != K_PANEL) PAN[P_ADD] = PAN[P_CODE] = 0;
    }
    if (h->k == K_FULL) {
        if (DIM2 && !LAYERCAKE_ON) {
            H->status(T(L"M_2DFULL"));
            return;
        }
        setFull(!FULL);
        return;
    }
    if (h->k == K_TOOL && h->a == 4) {
        if (!LAYERCAKE_ON) setDim(!DIM2);
        return;
    }
    if (h->k == K_TOOL) {
        setTool(h->a);
        if (GTOOL == 3 && SELN >= 0 && SELN < NN && (isGroup(SELN) || !ND[SELN].body)) H->status(T(L"M_NOPIV"));
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (h->k == K_ACT) {
        doAct(h->a);
        return;
    }
    if (h->k == K_KROW) {
        KSELP = KSELP == h->a ? -1 : h->a;
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (h->k == K_AOBJ) {
        KSELO = h->a;
        KSELA = -1;
        KTIME = 0;
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (h->k == K_ANIM) {
        KSELA = h->a;
        KTIME = 0;
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (h->k == K_ANBTN) {
        if (h->a == 0) kAddKey();
        else if (h->a == 1) kAddMove();
        else if (h->a == 2) kDelSel();
        else if (kNewAnim()) H->status(T(L"M_ANNEW"));
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (h->k == K_MVBAR) {
        KAn *A = kCurA();
        if (!A) return;
        KSELM = KSELM == h->a ? -1 : h->a;
        if (KSELM >= 0) {
            KTr *M = &A->tr[KSELM];
            KTIME = fmax(kAnMs(A, M->p1), kAnMs(A, M->p2));
            int i = kPartN(M->part);
            if (i >= 0) {
                SELN = i;
                GTOOL = M->ty == 1 ? 0 : M->ty == 3 ? 1 : M->ty == 2 ? 2 : 3;
            }
        }
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (h->k == K_MVF) {
        KAn *A = kCurA();
        if (!A || KSELM < 0 || KSELM >= A->nt) return;
        KTr *M = &A->tr[KSELM];
        if (h->a == 0) {
            const wchar_t *it[4] = {T(L"MV_POS"), T(L"MV_ROT"), T(L"MV_SCL"), T(L"MV_PIV")};
            popup(it, 4, M->ty - 1, PP_MVTY);
        } else if (h->a == 1) {
            const wchar_t *it[35];
            wchar_t vb[32][64];
            it[0] = L"X";
            it[1] = L"Y";
            it[2] = L"Z";
            int n = 3;
            for (int i = 0; i < NKVC && n < 35; i++) {
                MultiByteToWideChar(CP_UTF8, 0, KVC[i].id, -1, vb[i], 64);
                vb[i][63] = 0;
                it[n++] = vb[i];
            }
            int cur = !_stricmp(M->axis, "X") ? 0 : !_stricmp(M->axis, "Y") ? 1 : !_stricmp(M->axis, "Z") ? 2 : -1;
            for (int i = 0; i < NKVC; i++)
                if (!strcmp(KVC[i].id, M->axis)) cur = 3 + i;
            popup(it, n, cur, PP_MVAX);
        } else if (h->a == 5) {
            const wchar_t *it[7] = {L"0", L"1", L"2", L"3", L"4", L"5", L"6"};
            popup(it, 7, M->ease, PP_EASE);
        } else edStartMv(h->a);
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (h->k == K_PLAY) {
        KPLAY = !KPLAY;
        KLAST = 0;
        playTimer(KPLAY);
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (h->k == K_STRIP && h->a == P_ANIM && !PAN[P_ANIM] && KPLAY) {
        KPLAY = 0;
        playTimer(0);
    }
    if (h->k == K_ROW) {
        SELN = h->a;
        FACE = 0;
        if (ONLY) fitView();
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (h->k == K_CHK) {
        ND[h->a].chk = !ND[h->a].chk;
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (h->k == K_VAL) {
        int f = h->a;
        if (f == 21) {
            pickColor();
            return;
        }
        if (f == 22) {
            const wchar_t *it[7];
            wchar_t b[6][32];
            it[0] = T(L"F_ALL");
            for (int k = 1; k <= 6; k++) {
                _snwprintf(b[k - 1], 32, T(L"F_N"), k);
                b[k - 1][31] = 0;
                it[k] = b[k - 1];
            }
            popup(it, 7, FACE, PP_FACE);
            return;
        }
        if (f == 25) {
            if (DIM2) {
                const wchar_t *it[2] = {T(L"B_NONE"), T(L"B_COL")};
                popup(it, 2, SELN >= 0 ? ND[SELN].body : 0, PP_BODY2);
                return;
            }
            const wchar_t *it[3] = {T(L"B_NONE"), T(L"B_BOX"), T(L"B_BALL")};
            popup(it, 3, SELN >= 0 ? ND[SELN].body : 0, PP_BODY3);
            return;
        }
        if (f == 27) {
            static const wchar_t *SMK[7] = {L"SM_DEF", L"E_FLAT", L"E_SMOOTH", L"E_SUB1",
                                            L"E_SUB2", L"E_SUB3", L"E_SUB4"};
            const wchar_t *it[7];
            for (int k = 0; k < 7; k++) it[k] = T(SMK[k]);
            if (SELN < 0 || SELN >= NN) return;
            popup(it, 7, ND[SELN].smo, PP_SMO);
            return;
        }
        if (f == 28) {
            if (SELN < 0 || SELN >= NN || !hasPts(&ND[SELN])) return;
            const wchar_t *it[32];
            wchar_t b[32][8];
            int nb = ND[SELN].nbl;
            for (int k = 0; k < nb; k++) {
                _snwprintf(b[k], 8, L"%d", k + 1);
                it[k] = b[k];
            }
            popup(it, nb, PTI, PP_PT);
            return;
        }
        if (f == 32 || f == 33) {
            layerStep(f == 33 ? 1 : -1);
            return;
        }
        if (f == 20 || f == 23 || f == 24 || f == 26 || f == 29 || f == 30 || f == 31) {
            edStart(f);
            return;
        }
    }
}

static void popDone(int r, void *ud) { /* 고르기 목록의 답 */
    (void)ud;
    if (r < 0) return;
    KAn *A = kCurA();
    KTr *M = A && KSELM >= 0 && KSELM < A->nt ? &A->tr[KSELM] : NULL;
    switch (PPK) {
        case PP_MVTY:
            if (M && r + 1 != M->ty) {
                M->ty = r + 1;
                kTrInit(A, M);
            }
            break;
        case PP_MVAX:
            if (M) {
                int cur = !_stricmp(M->axis, "X") ? 0 : !_stricmp(M->axis, "Y") ? 1 : !_stricmp(M->axis, "Z") ? 2 : -1;
                for (int i = 0; i < NKVC; i++)
                    if (!strcmp(KVC[i].id, M->axis)) cur = 3 + i;
                if (r != cur && r < 3 + NKVC) {
                    snprintf(M->axis, 64, "%s", r < 3 ? (r == 0 ? "X" : r == 1 ? "Y" : "Z") : KVC[r - 3].id);
                    kTrInit(A, M);
                }
            }
            break;
        case PP_EASE:
            if (M) M->ease = r;
            break;
        case PP_FACE: FACE = r; break;
        case PP_BODY2:
        case PP_BODY3: setBody(r); break;
        case PP_SMO:
            if (SELN >= 0 && SELN < NN && r != ND[SELN].smo) {
                snap();
                ND[SELN].smo = r;
                refresh(0);
            }
            break;
        case PP_PT: PTI = r; break;
    }
    InvalidateRect(PREV, NULL, FALSE);
}

static int PLAYTM;

static void playTick(void *ud) {
    (void)ud;
    kTick();
}

static void playTimer(int on) {
    if (on && !PLAYTM) PLAYTM = H->uTimer(16, playTick, NULL);
    else if (!on && PLAYTM) {
        H->uTimerStop(PLAYTM);
        PLAYTM = 0;
    }
}

/* 레이어 한 칸 위 · 아래 */
static void layerStep(int d) {
    if (!DIM2 || SELN < 0 || SELN >= NN || !is2k(ND[SELN].kind)) return;
    snap();
    ND[SELN].layer += d;
    refresh(0);
}

static void pickColorApply(COLORREF c) {
    wchar_t w[16];
    _snwprintf(w, 16, L"#%02x%02x%02x", GetRValue(c), GetGValue(c), GetBValue(c));
    applyField(23, w);
}

/* ================= Blender 처럼 단축키 =================
 *   G · R · S = 마우스로 바로 옮기기 · 돌리기 · 크기 (X · Y · Z = 축 · 숫자 = 값 · Ctrl = 눈금 · Shift = 세밀 · 클릭
 *     / Enter = 확정 · 우클릭 / Esc = 취소)
 *   Shift+D 복제 · X / Delete 지우기 · A / Alt+A / Ctrl+I 체크 · Ctrl+J 묶기 · Alt+P 풀기 · H / Shift+H / Alt+H
 *     숨기기 · Alt+G/R/S 되돌리기
 *   Shift+A 만들기 · N 속성 · T 노드 · W 손잡이 도구 · F2 이름 · Ctrl+Z / Ctrl+Shift+Z · 숫자판 1 3 7 (Ctrl = 반대) 9
 *     2 4 6 8 · . 고른 것 · Home 전체 · + − · F1 표 */
static POINT MM0, MCS;
static double MV0[15], MC[3], MACC, MLAST;
static int MDRAG;
static POINT MDP;
static void undo(void);
static void redo(void);

/* 마지막 마우스 자리 */
static POINT curPt(void) {
    POINT p;
    p.x = LASTX;
    p.y = LASTY;
    RECT r;
    GetClientRect(PREV, &r);
    if (p.x < 0 || p.y < 0 || p.x > r.right || p.y > r.bottom) {
        p.x = r.right / 2;
        p.y = r.bottom / 2;
    }
    return p;
}
