/* Styler — 코드 · 프로젝트 도식 (JawBreaker Dev. 공식 플러그인 · OS 공통 칸 · 오른쪽 사이드바)
 *   0.10.1: OS 공통 칸 (u* · cv* · UTF-8) 과 sdk/jdh_port.h 만 써서 다시 짬 — 같은 소스가 Windows · 리눅스 Dev. 에서
 *     돎 (제작자 예제)
 *
 *   오른쪽 도구 창 줄의 아이콘을 누르면 편집기 오른쪽에 펼쳐짐 · 다시 누르거나 머리의 — 로 접음 · Ctrl+Shift+Y
 *   「코드」     지금 탭의 파일: run / func (C · JS · Python 은 함수 · 클래스) 를 카드로 · 안의 if / loop 갈래를 들여
 *     써서 · 서로 부르는 것은 오른쪽 줄로 이음
 *   「프로젝트」 프로젝트의 코드 파일과 그 사이의 연결 (Use · use · setup · deBug · sendto · extends — jaw. 없이도 ·
 *     Use c / python 의 파일 · #include · import)
 *                main 에서 몇 단계인지로 줄을 나눔 · 아무것도 잇지 않은 파일은 맨 아래에 따로
 *                변수를 퍼오는 연결 (obj.id.변수 · jaw.extends) 은 다른 색 화살표 · 라이브러리 (Use) 는 화살표 없이
 *                  아래 「라이브러리」 칸에
 *   카드 · 줄을 누르면 그 자리가 편집기 가운데로 · 파일 상자를 누르면 그 파일을 엶 · Use 이름표를 누르면 그
 *     라이브러리 파일 · 휠 · 오른쪽 스크롤 막대 (누르면 그 자리 · 끌기)
 *   설정 창 「표시」 탭의 「플러그인」 줄 = 무엇을 보일지 · 사이드바 머리의 □ = 전체화면 (편집기 · 디버그 로그 자리까지)
 *   머리 줄 오른쪽 구석 「표시」 = 검색 (이름이 맞는 노드만) · 체크를 풀어 숨기기 (이번 실행 동안만) · 「모두 보이기」
 *   마우스를 올리면 그 노드와 이어진 노드도 강조 · 라이브러리를 우클릭하면 그걸 쓰는 것만 강조 (다시 우클릭하면 풂)
 *   묶음: 코드에 //styler.group = 이름 (파이썬 # styler.group = 이름) 이 있으면 같은 이름끼리 사각형으로 둘러 보임
 *                코드 보기 = 그 run · func 안 (또는 바로 윗줄) · 프로젝트 보기 = 그 파일 어디든 · 같은 묶음은 붙여 놓음
 *   프로젝트 보기는 main 을 가운데에 두고 사방으로 뻗음 (단계 = 고리 · 부모 쪽으로) · 라이브러리 · 연결 없음은 그 아래 줄
 *   휠 = 위아래 · Shift+휠 = 좌우 · Ctrl+휠 (또는 + −) = 확대 · 축소 (마우스 자리 기준) · 빈 곳을 끌면 움직임 ·
 *     머리의 「100%」 / Home = main 으로 되돌림
 *   글을 고치면 잠깐 쉰 뒤 (0.7 초) 다시 그림 · 저장 · 탭 바꿈 · 프로젝트 열기 때도
 *
 *   만들기: jdh plugin build sdk/plugins/styler --all → jdh plugin pack sdk/plugins/styler
 */
#include "st_scan.h" /* 상태 · 코드 줄 읽기 */
#include "st_build.h" /* 코드와 프로젝트 → 노드 */
#include "st_place.h" /* 노드 자리 정하기 */
#include "st_draw.h" /* 그리기 */
#include "st_act.h" /* 옮기기 · 찾기 · 표시 설정 */

static int onInput(const JdhInput *in, void *ud) {
    (void)ud;
    int x = in->x, y = in->y;
    switch (in->kind) {
        case JDH_IN_SIZE:
            VWW = in->w;
            VHH = in->h;
            rebuild();
            return 1;
        case JDH_IN_WHEEL: /* 휠 = 위아래 · Shift = 좌우 · Ctrl = 확대 · 축소 */
            if (OPTON && inR(&OPTR, x, y)) {
                OPTTOP -= in->wheel * 3;
                if (OPTTOP < 0) OPTTOP = 0;
                return 1;
            }
            if (in->mods & JDH_MOD_CTRL) {
                zoomAt(in->wheel > 0 ? Z * 1.15f : Z / 1.15f, x, y < S(64) ? S(64) : y);
                return 1;
            }
            if (in->mods & JDH_MOD_SHIFT) LEFT -= in->wheel * S(60);
            else TOP -= in->wheel * S(60);
            clampTop();
            return 1;
        case JDH_IN_MOVE:
            if (SBDRAG >= 0) {
                RECT tr, th;
                if (sbRects(&tr, &th)) {
                    int span = (tr.bottom - tr.top) - (th.bottom - th.top), vis = tr.bottom - tr.top;
                    if (span > 0) {
                        TOP = SBDRAG + (int)((long long)(y - SBY0) * (contH() - vis) / span);
                        clampTop();
                    }
                }
                return 1;
            }
            if (SBDRAGH >= 0) {
                RECT tr, th;
                if (sbRectsH(&tr, &th)) {
                    int span = (tr.right - tr.left) - (th.right - th.left), vis = tr.right - tr.left;
                    if (span > 0) {
                        LEFT = SBDRAGH + (int)((long long)(x - SBX0) * (contW() - vis) / span);
                        clampTop();
                    }
                }
                return 1;
            }
            if (PAN) {
                LEFT = PANL - (x - PANX);
                TOP = PANT - (y - PANY);
                clampTop();
                return 1;
            } /* 빈 곳을 끌어 움직임 */
            {
                int k = y >= S(64) && !(OPTON && inR(&OPTR, x, y)) && FOCI < 0 ? hitNode(x, y) : -1;
                if (k != HOV) {
                    HOV = k;
                    relCompute();
                    return 1;
                }
            }
            return 0;
        case JDH_IN_LEAVE:
            if (HOV != -1) {
                HOV = -1;
                relCompute();
                return 1;
            }
            return 0;
        case JDH_IN_UP:
            if (SBDRAG >= 0 || SBDRAGH >= 0 || PAN) {
                SBDRAG = SBDRAGH = -1;
                PAN = 0;
                return 1;
            }
            return 0;
        case JDH_IN_DOWN:
            if (in->button == 2) {
                PAN = 1;
                PANX = x;
                PANY = y;
                PANL = LEFT;
                PANT = TOP;
                return 0;
            }
            /* 노드 우클릭 = 그 노드와 이어진 노드만 진하게 · 라이브러리 우클릭 = 그걸 쓰는 것만 강조 · 다시 (또는 빈 곳)
         * = 풀기 */
            if (in->button == 3) {
                if (y < S(64)) return 0;
                int k = hitNode(x, y);
                wchar_t key[MAX_PATH] = L"", nm[64] = L"";
                if (k >= 0 && !(MODE == 1 && N[k].depth == -2) && NKEY[k]) {
                    wchar_t nmk[64];
                    wcsncpy(nmk, N[k].name, 63);
                    nmk[63] = 0;
                    if (wcscmp(FOC[MODE], NKEY[k])) {
                        wcsncpy(FOC[MODE], NKEY[k], MAX_PATH - 1);
                        FOC[MODE][MAX_PATH - 1] = 0;
                        wchar_t m[200];
                        swprintf(m, 200, T(L"FOC_ON"), nmk);
                        m[199] = 0;
                        hStatusW(m);
                    } else {
                        FOC[MODE][0] = 0;
                        hStatusW(T(L"FOC_OFF"));
                    }
                    rebuild();
                    return 1;
                }
                if (k == -1 && FOC[MODE][0]) {
                    FOC[MODE][0] = 0;
                    hStatusW(T(L"FOC_OFF"));
                    rebuild();
                }
                if (k <= -100000) return 1;
                if (MODE == 0 && k <= -2) {
                    int c = -2 - k;
                    wcscpy(key, LIBA[c][0] ? LIBA[c] : LIBS[c]);
                    wcscpy(nm, LIBS[c]);
                } else if (MODE == 1 && k >= 0 && N[k].depth == -2) {
                    wcsncpy(key, N[k].path, MAX_PATH - 1);
                    wcscpy(nm, N[k].name);
                }
                if (key[0] && !(LIBHLM == MODE && !jpIcmp(LIBHL, key))) {
                    wcscpy(LIBHL, key);
                    LIBHLM = MODE;
                    wchar_t m[200];
                    swprintf(m, 200, T(L"HL_ON"), nm);
                    m[199] = 0;
                    hStatusW(m);
                } else if (LIBHL[0]) {
                    LIBHL[0] = 0;
                    LIBHLM = -1;
                    hStatusW(T(L"HL_OFF"));
                }
                hlCompute();
                return 1;
            }
            if (in->button != 1) return 0;
            if (inR(&OPTBTN, x, y)) {
                OPTON = !OPTON;
                OPTTOP = 0;
                return 1;
            }
            if (OPTON && optClick(x, y)) return 1;
            if (inR(&ZBTN, x, y)) {
                Z = 1.0f;
                centerMain();
                return 1;
            }
            if (inR(&SRCHR, x, y)) {
                char *u = jpW2U(SQ), *tt = jpW2U(T(L"FIND"));
                H->uAsk(tt, u, askFind, NULL);
                free(u);
                free(tt);
                return 0;
            }
            if (y >= S(8) && y < S(32) && x >= S(10) && x < S(10) + S(152)) {
                int m = x < S(10) + S(76) ? 0 : 1;
                if (m != MODE) {
                    MODE = m;
                    TOP = LEFT = 0;
                    CENTER = 1;
                    OPTTOP = 0;
                    rebuild();
                }
                return 1;
            }
            if (y < S(64)) return 0;
            /* 스크롤 막대: 손잡이 = 끌기 · 홈 = 누른 자리가 손잡이 가운데가 되게 바로 */
            {
                RECT tr, th;
                if (sbRects(&tr, &th) && x >= tr.left) {
                    if (y < th.top || y >= th.bottom) {
                        int vis = tr.bottom - tr.top, tl = th.bottom - th.top, span = vis - tl;
                        if (span > 0) TOP = (int)((long long)(y - tr.top - tl / 2) * (contH() - vis) / span);
                        clampTop();
                    }
                    SBDRAG = TOP;
                    SBY0 = y;
                    return 1;
                }
            }
            {
                RECT tr, th;
                if (sbRectsH(&tr, &th) && y >= tr.top && x < tr.right) { /* 가로 스크롤 막대 */
                    if (x < th.left || x >= th.right) {
                        int vis = tr.right - tr.left, tl = th.right - th.left, span = vis - tl;
                        if (span > 0) LEFT = (int)((long long)(x - tl / 2) * (contW() - vis) / span);
                        clampTop();
                    }
                    SBDRAGH = LEFT;
                    SBX0 = x;
                    return 1;
                }
            }
            {
                int k = hitNode(x, y);
                if (k <= -100000) {
                    extOpen(-100000 - k);
                    return 0;
                }
                if (k <= -2) {
                    libOpen(-2 - k);
                    return 0;
                }
                if (k < 0) {
                    PAN = 1;
                    PANX = x;
                    PANY = y;
                    PANL = LEFT;
                    PANT = TOP;
                    return 0;
                }
                if (MODE == 1) {
                    hOpenW(N[k].path);
                    return 0;
                }
                /* 코드: 카드 안의 줄을 누르면 그 줄 · 머리면 카드 첫 줄 */
                int yy = (int)((y - S(64) + TOP) / Z), ln = N[k].line,
                    ry = N[k].y + S(28) + (N[k].sig[0] ? S(18) : 0) + (N[k].nrow ? S(4) : 0);
                if (yy >= ry) {
                    int r = (yy - ry) / S(19);
                    if (r >= 0 && r < N[k].nrow) ln = R[N[k].row0 + r].line;
                }
                goLine(ln);
                return 0;
            }
        case JDH_IN_KEY:
            if (in->key == JDH_K_ESC && OPTON) {
                OPTON = 0;
                return 1;
            }
            if (in->key == JDH_K_LEFT || in->key == JDH_K_RIGHT) {
                LEFT += (in->key == JDH_K_RIGHT ? 1 : -1) * S(60);
                clampTop();
                return 1;
            }
            if (in->key == JDH_K_HOME) {
                centerMain();
                return 1;
            }
            if (in->key == JDH_K_END) TOP = contH();
            else if (in->key == JDH_K_PGUP || in->key == JDH_K_UP) TOP -= in->key == JDH_K_UP ? S(60) : S(300);
            else if (in->key == JDH_K_PGDN || in->key == JDH_K_DOWN) TOP += in->key == JDH_K_DOWN ? S(60) : S(300);
            else if (in->key == JDH_K_F1 + 4) {
                rebuild();
                return 1;
            } else return 0;
            clampTop();
            return 1;
        case JDH_IN_CHAR: /* + − = 가운데 기준 확대 · 축소 · 0 = 100% · / = 검색 */
            if (!in->text) return 0;
            if (!strcmp(in->text, "+") || !strcmp(in->text, "=") || !strcmp(in->text, "-")) {
                zoomAt(in->text[0] != '-' ? Z * 1.15f : Z / 1.15f, viewW() / 2, S(64) + viewH() / 2);
                return 1;
            }
            if (!strcmp(in->text, "0")) {
                Z = 1.0f;
                centerMain();
                return 1;
            }
            if (!strcmp(in->text, "/")) {
                char *u = jpW2U(SQ), *tt = jpW2U(T(L"FIND"));
                H->uAsk(tt, u, askFind, NULL);
                free(u);
                free(tt);
                return 0;
            }
            return 0;
    }
    return 0;
}

static int WASSHOWN;

/* 사이드바를 접으면 그림 재료를 모두 놓음 (다시 펼치면 새로 지음) — 열든 닫든 메모리가 그대로이던 것 */
static void stFree(void) {
    free(N);
    N = NULL;
    free(R);
    R = NULL;
    free(ALL);
    ALL = NULL;
    free(LBUF);
    LBUF = NULL;
    CAPN = CAPR = CAPALL = LCAP = 0;
    NN = NR = NALL = NE = NUE = 0;
    memset(NKEY, 0, sizeof NKEY);
    FIND = -1;
#ifdef _WIN32
    _heapmin(); /* 놓은 큰 덩어리를 OS 에 돌려줌 */
#endif
}

static void tick(void *ud) { /* 250 ms 마다: 펼쳐진 것을 알아챔 · 고친 뒤 0.7 초 쉬면 다시 그림 (코드 보기) */
    (void)ud;
    int sh = H->cvShown(SIDE);
    if (sh && !WASSHOWN) {
        WASSHOWN = 1;
        LASTSUM = textSum();
        rebuild();
        return;
    }
    if (!sh && WASSHOWN) stFree();
    WASSHOWN = sh;
    if (!sh || MODE != 0) return;
    unsigned long s = textSum();
    if (s != LASTSUM) {
        LASTSUM = s;
        QUIET = 0;
        DIRTY = 1;
    } else if (DIRTY && ++QUIET >= 3) {
        DIRTY = 0;
        rebuild();
    }
}

static void onEvent(int ev, const char *arg, void *ud) {
    (void)ud;
    if (ev == JDH_EV_THEME) {
        redraw();
        return;
    }
    if (ev == JDH_EV_OPTION) {
        if (!strncmp(arg, "styler.", 7)) rebuild();
        return;
    }
    if (!H->cvShown(SIDE)) return;
    if (ev == JDH_EV_TAB || ev == JDH_EV_OPEN) {
        if (MODE == 0) {
            TOP = LEFT = 0;
            LASTSUM = textSum();
            rebuild();
        } else redraw();
    } else if (ev == JDH_EV_SAVE || ev == JDH_EV_PROJECT) {
        if (ev == JDH_EV_PROJECT) CENTER = 1;
        rebuild();
    }
}

static void toggle(void *ud) {
    (void)ud;
    H->cvShow(SIDE, !H->cvShown(SIDE));
}

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    H = h;
    if (!JDH_HAS_PORTABLE(h)) return 0; /* OS 공통 칸 */
    SCL = h->cvScale();
    if (SCL < 100) SCL = 100;
    SIDE = h->cvSide("Styler", "\xE2\x96\xA4", onDraw, onInput, NULL);
    if (!SIDE) return 0; /* ▤ */
    h->uTimer(250, tick, NULL);
    h->uCommand(jdhTrU(h, "styler", "MENU"), "Ctrl+Shift+Y", toggle, NULL);
    h->uOption("styler.flow", jdhTrU(h, "styler", "OPT_FLOW"), 1); /* 설정 「표시」 탭 → 「플러그인」 */
    h->uOption("styler.calls", jdhTrU(h, "styler", "OPT_CALLS"), 1);
    h->uOption("styler.vars", jdhTrU(h, "styler", "OPT_VARS"), 1);
    h->uOption("styler.libs", jdhTrU(h, "styler", "OPT_LIBS"), 1);
    h->uOption("styler.lone", jdhTrU(h, "styler", "OPT_LONE"), 1);
    h->uOption("styler.sig", jdhTrU(h, "styler", "OPT_SIG"), 1);
    optRead();
    h->uOn(onEvent, NULL);
    return 1;
}

JDH_PLUGIN void jdh_plugin_stop(void) {}
