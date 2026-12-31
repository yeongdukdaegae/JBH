/* ModelList — 모델 · 묶음 만들기 · 보기 (JawBreaker Dev. 공식 플러그인 · API II + 오른쪽 사이드바 · 0.9.6b 시범적 기능)
 *
 *   오른쪽 도구 창 줄의 ◆ (또는 Ctrl+Shift+M) 로 펼침 — 실행기 없이 모델만 따로 그림
 *   Emulator 와 이어짐: Emulator 「편집」 에서 3D 오브젝트 · 묶음을 고르고 「ModelList」 를 누르면
 *     실행 중인 게임에서 그 모델 (묶음이면 하위 묶음 · 부분 전부 · 면 색 · 텍스쳐 경로 · jook 몸) 을 받아 여기에 보임
 *     (Emulator 가 이 DLL 의 modellist_open(글) 을 부름 · 글 = 실행기 편집 채널 「model id」 의 답 ·
 *       runtime/src/gfx.c emuModel)
 *   머리 1 줄 = 전체 · 이것만 · 콜라이더 (모델은 선만 · jook 몸은 초록 선) · □ (전체화면 · 프로젝트 창 · 로그까지 덮음)
 *   머리 2 줄 = 큐브 · 공 · 판 · 다각형 (N각기둥 = setMesh) · 묶기 (체크한 노드 → 새 묶음) · 풀기 · 지우기
 *   머리 3 줄 = 복사 (코드) · 붙여넣기 (코드 → 노드) · 열기 (.jb) · 저장 (경로를 고름)
 *   가운데 = 묶음 트리 (체크 = 묶을 것) · 고른 노드의 칸 (id · 위치 · 돌림 · 크기 · 색 · 면 · 몸 · 무게 중심 · 변)
 *   아래 = 미리보기 (끌기 = 돌려 보기 · 누르기 = 고르기 · 휠 · 두 번 누르기 = 처음 시점 · 그림 파일을 면에 끌어 놓기
 *     = 텍스쳐)
 *   묶음 = jook.groupizeObj (부분마다 몸이 있어야 함 → 없으면 코드에 모양대로 setBox · setBall 을 넣음)
 *     묶음의 위치 = 무게 중심 (부분 부피로 가중 · 실행기와 같음) · 묶음을 옮기기 · 돌리기 · 크기 = 부분 전부를 그 점 둘레로
 *     피벗 = 부분의 「무게 중심」 칸 (jook.setCenter · 몸 가운데 기준) — 묶음의 무게 중심도 따라 바뀜
 *   코드 읽기: 같은 파일의 func 을 펼쳐 읽음 (fnexpand.h · 인자 · var 값을 셈 · 실행 중에만 아는 값은 그대로)
 *   Ctrl+Z = 되돌리기 (30 번) · 실행기 · 프로젝트 파일은 바꾸지 않음 (저장 · 복사로만 밖에 나감)
 *
 *   0.10.1: OS 공통 칸 (cv* · u*) + sdk/jdh_port.h · jdh_gdi.h 로 다시 짬 — 같은 소스가 Windows · 리눅스 Dev. 에서 돎
 *     그리기는 GDI 꼴 그대로 (jdh_gdi.h 가 cv* 로) · 창 · 입력 = cvSide + 입력 함수 · 값 칸 = uAsk · 고르기 = uMenu ·
 *       열기 · 저장 = uPickFile · 색 = uAsk (#rrggbb)
 *     그림 끌어 놓기 (텍스쳐) = JDH_IN_DROP (지금은 Windows Dev. 만)
 *
 *   만들기: jdh plugin build sdk/plugins/modellist --all → jdh plugin pack sdk/plugins/modellist
 */
#include "ml_state.h" /* 상태 · 노드 · 화면 글자 */
#include "ml_geom.h" /* 도형의 점과 면 */
#include "ml_emit.h" /* 모양 → 코드 */
#include "ml_parse.h" /* 코드 → 모양 */
#include "ml_kef.h" /* KefRame 키프레임 값 · 뼈 */
#include "ml_props.h" /* 노드 목록 · 속성 값 */
#include "ml_edit.h" /* 만들기 · 부드럽게 · 지우기 · 복사 */
#include "ml_view.h" /* 카메라 · 투영 · 삼각형 · 누른 자리 찾기 */
#include "ml_panel.h" /* 목록과 속성 칸 그리기 */
#include "ml_gizmo.h" /* 옮기기 · 돌리기 손잡이 · 도구 줄 */
#include "ml_anim.h" /* 애니메이션 타임라인 */
#include "ml_act.h" /* 값 입력 · 단추 누름 */
#include "ml_key.h" /* 끌기 · 키보드 */

static void mMove(int x, int y) {
    if (MOD) {
        modApply(x, y);
        return;
    }
    if (MDRAG) {
        int dx = x - MDP.x, dy = y - MDP.y;
        MDP.x = x;
        MDP.y = y;
        RECT rc;
        GetClientRect(PREV, &rc);
        camSet(rc.right, rc.bottom);
        if (MDRAG == 1) {
            YAW -= dx * 0.01;
            PIT += dy * 0.01;
            if (PIT > 1.5) PIT = 1.5;
            if (PIT < -1.5) PIT = -1.5;
        } else if (MDRAG == 2) {
            double wpp = DIM2 ? 1 / fmax(K2, 1e-9) : DIST / CFOC;
            for (int a = 0; a < 3; a++) CEN[a] -= (dx * CR[a] - dy * CU[a]) * wpp;
        } else {
            DIST *= pow(1.01, dy);
            if (DIST < RAD * 0.05) DIST = RAD * 0.05;
        }
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (SCRUB >= 0) {
        int dx = x - SCRP.x;
        if (!SCRMOVED && abs(dx) < S(3)) return;
        if (!SCRMOVED) {
            snap();
            SCRMOVED = 1;
        }
        double step = SCRUB < 3 ? 0.02 * fmax(RAD, 0.5) : SCRUB < 6 ? 1 : 0.01;
        if (GetKeyState(VK_SHIFT) < 0) step *= 0.1;
        double v[15];
        nodeVals(&ND[SELN], v);
        v[SCRUB] = SCRV0 + dx * step;
        if (SCRUB >= 3 && SCRUB < 6) v[SCRUB] = round(v[SCRUB]);
        else v[SCRUB] = round(v[SCRUB] * 1000) / 1000;
        applyVals(v, 0);
        return;
    }
    if (GDRAG >= 0) {
        gzMove(x, y);
        return;
    }
    if (KSCRUB) {
        kScrub(x);
        return;
    }
    if (KDRAGK >= 0) {
        KAn *A = kCurA();
        if (!A || KDRAGK >= A->np) return;
        int dx = x - KDX0;
        if (!KDMOV && abs(dx) < S(3)) return;
        KDMOV = 1;
        double ms = KDMS0 + (double)dx / fmax(1, KTX1 - KTX0) * kSpan(A);
        ms = fmax(0, round(ms / 10) * 10);
        A->pms[KDRAGK] = ms;
        KTIME = ms;
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (MSCR >= 0) {
        KAn *A = kCurA();
        if (!A || KSELM < 0 || KSELM >= A->nt) return;
        int dx = x - MSX0;
        if (!MSMOV && abs(dx) < S(3)) return;
        MSMOV = 1;
        KTr *M = &A->tr[KSELM];
        double step = M->ty == 2 ? 1 : M->ty == 3 ? 0.01 : 0.02 * fmax(RAD, 0.5);
        if (GetKeyState(VK_SHIFT) < 0) step *= 0.1;
        kMvSet(M, MSCR, MSV0 + dx * step);
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    /* 2D: 끌기 = 화면 옮기기 */
    if (DRAGGING && DIM2) {
        CEN[0] -= (x - DRAG.x) / K2;
        CEN[1] += (y - DRAG.y) / K2;
        DRAG.x = x;
        DRAG.y = y;
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (DRAGGING) {
        YAW -= (x - DRAG.x) * 0.01;
        PIT += (y - DRAG.y) * 0.01;
        if (PIT > 1.5) PIT = 1.5;
        if (PIT < -1.5) PIT = -1.5;
        DRAG.x = x;
        DRAG.y = y;
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    {
        int i = hitAt(x, y);
        if (i != HOV) {
            HOV = i;
            InvalidateRect(PREV, NULL, FALSE);
        }
    }
}

static void mUp(int x, int y) {
    if (SCRUB >= 0) {
        int f = SCRUB;
        SCRUB = -1;
        MVON = 0;
        if (!SCRMOVED) edStart(f);
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (GDRAG >= 0) {
        GDRAG = -1;
        MVON = 0;
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (KSCRUB) {
        KSCRUB = 0;
        return;
    }
    if (KDRAGK >= 0) {
        int k = KDRAGK;
        KDRAGK = -1;
        KAn *A = kCurA();
        if (!KDMOV && A && k < A->np) {
            if (KSK[0] == k) KSK[0] = -1;
            else if (KSK[1] == k) {
                KSK[1] = KSK[0];
                KSK[0] = -1;
            } else {
                KSK[0] = KSK[1];
                KSK[1] = k;
            }
            KSELM = -1;
            KTIME = A->pms[k];
        }
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    if (MSCR >= 0) {
        int f = MSCR;
        MSCR = -1;
        if (!MSMOV) edStartMv(f);
        InvalidateRect(PREV, NULL, FALSE);
        return;
    }
    int click = DRAGGING && abs(x - DOWN.x) + abs(y - DOWN.y) < S(4);
    DRAGGING = 0;
    if (click && NN) {
        int t = hitTri(x, y);
        if (t >= 0) {
            int hit = TB[t].node, i;
            /* 고른 묶음 안을 또 누르면 한 겹 안으로 */
            if (SELN >= 0 && SELN < NN && SELN != hit && under(hit, SELN)) {
                i = hit;
                while (ND[i].par != SELN) i = ND[i].par;
            } else if (SELN == hit) i = hit;
            else {
                i = hit;
                while (ND[i].par >= 0) i = ND[i].par;
            } /* 처음 누르면 가장 바깥 묶음 */
            if (i == hit && !strcmp(ND[hit].kind, "cube")) FACE = TB[t].face + 1;
            else FACE = 0;
            selectNode(i);
            {
                int pos = i;
                tOrdBuild();
                for (int q = 0; q < NTORD; q++)
                    if (TORD[q] == i) pos = q;
                if (pos < TSCR) TSCR = pos;
            }
        }
    }
}

static int onInput(const JdhInput *in, void *ud) {
    (void)ud;
    jgSize(H, in->w, in->h, SIDE);
    jgMods(in->mods);
    int x = in->x, y = in->y;
    int ctl = (in->mods & JDH_MOD_CTRL) != 0, sh = (in->mods & JDH_MOD_SHIFT) != 0, alt = (in->mods & JDH_MOD_ALT) != 0;
    switch (in->kind) {
        case JDH_IN_SIZE: return 1;
        case JDH_IN_DOWN:
            LASTX = x;
            LASTY = y;
            if (in->button == 3) {
                if (MOD) modEnd(0);
                return 1;
            }
            /* 가운데 끌기 = 돌려 보기 · Shift = 옮겨 보기 · Ctrl = 가까이 / 멀리 */
            if (in->button == 2) {
                if (MOD) return 0;
                MDRAG = DIM2 ? 2 : sh ? 2 : ctl ? 3 : 1;
                MDP.x = x;
                MDP.y = y;
                return 0;
            }
            {
                DWORD now = GetTickCount();
                int dbl = now - LASTDOWN < 400 && abs(x - LASTDP.x) + abs(y - LASTDP.y) < S(4);
                LASTDOWN = dbl ? 0 : now;
                LASTDP.x = x;
                LASTDP.y = y;
                mDown(x, y, dbl);
            }
            return 1;
        case JDH_IN_MOVE:
            LASTX = x;
            LASTY = y;
            mMove(x, y);
            return 0; /* 다시 그릴 것은 각자 InvalidateRect */
        case JDH_IN_UP:
            if (in->button == 2) {
                MDRAG = 0;
                return 0;
            }
            if (in->button == 1) mUp(x, y);
            return 1;
        case JDH_IN_LEAVE:
            if (HOV >= 0) {
                HOV = -1;
                return 1;
            }
            return 0;
        case JDH_IN_WHEEL: {
            int i = hitAt(x, y);
            if (i >= 0 && HT[i].k != K_PANEL && (HT[i].k == K_TREEP || HT[i].k == K_ROW || HT[i].k == K_CHK)) {
                TSCR -= in->wheel * 2;
                return 1;
            }
            DIST *= pow(0.88, in->wheel);
            if (DIST < RAD * 0.3) DIST = RAD * 0.3;
            return 1;
        }
        case JDH_IN_DROP:
            if (in->text) onDrop(x, y, in->text);
            return 1;
        case JDH_IN_KEY: { /* 특수 키 · Ctrl · Alt 조합 (글자 = 대문자) */
            unsigned k = in->key, vk = 0;
            static const unsigned KM[][2] = {{JDH_K_ENTER, VK_RETURN},  {JDH_K_ESC, VK_ESCAPE},  {JDH_K_BACK, VK_BACK},
                                             {JDH_K_DELETE, VK_DELETE}, {JDH_K_TAB, VK_TAB},     {JDH_K_HOME, VK_HOME},
                                             {JDH_K_LEFT, VK_LEFT},     {JDH_K_RIGHT, VK_RIGHT}, {JDH_K_UP, VK_UP},
                                             {JDH_K_DOWN, VK_DOWN}};
            for (size_t q = 0; q < sizeof KM / sizeof *KM; q++)
                if (KM[q][0] == k) vk = KM[q][1];
            if (!vk && k >= JDH_K_F1 && k < JDH_K_F1 + 12) vk = VK_F1 + (k - JDH_K_F1);
            if (!vk && ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9'))) vk = k;
            if (!vk) return 0;
            if (ctl && !alt && !sh && vk == 'Z') {
                undo();
                return 1 | JDH_EAT;
            } /* Ctrl+Z · C · V (이 사이드바 안에서) */
            if (ctl && !alt && vk == 'C') {
                doCopy();
                return 1 | JDH_EAT;
            }
            if (ctl && !alt && vk == 'V') {
                doPaste();
                return 1 | JDH_EAT;
            }
            if (bKeyM(vk, ctl, sh, alt)) return 1 | JDH_EAT;
            if (vk == VK_DELETE) {
                delSel();
                return 1 | JDH_EAT;
            }
            return 0;
        }
        case JDH_IN_CHAR: {
            int s2;
            unsigned vk = in->text ? chVk(in->text, &s2) : 0;
            if (!vk) return 0;
            if (bKeyM(vk, ctl, sh || s2, alt)) return 1;
            return 0;
        }
    }
    return 0;
}

/* ---- Emulator 가 부름 (GetProcAddress) — 글 = 실행기 「model id」 의 답 (UTF-8 · 첫 줄 ok) · from = 보일 이름 ---- */
JDH_PLUGIN int modellist_open(const char *text, const wchar_t *from) {
    if (H && DIM2) setDim(0); /* Emulator 가 넘기는 것은 3D 모델 */
    if (!H || !text) return 0;
    if (strncmp(text, "ok", 2)) return 0;
    _snwprintf(SRC, 200, T(L"FROM"), from ? from : L"");
    SRC[199] = 0;
    int n = loadText(text);
    H->cvShow(SIDE, 1);
    InvalidateRect(PREV, NULL, TRUE);
    if (n) selectNode(0);
    wchar_t lg[300];
    _snwprintf(lg, 300, T(L"LOG_OPEN"), SRC, n);
    lg[299] = 0;
    H->log(lg);
    return n;
}

/* 다른 플러그인 · 시험: 코드 글 (UTF-8) → 노드 (지금 것을 바꿈) · 지금 노드 → 코드 (full 1 = 파일 꼴 · 돌려준 글은
 * modellist_free) */
JDH_PLUGIN int modellist_code_in(const char *code) {
    if (!H || !code) return 0;
    dimFor(code);
    snap();
    NN = 0;
    SELN = -1;
    int g = parseCode(code);
    afterParse(g, L"code");
    return g;
}

/* 다른 플러그인 (Emulator 층 편집) 이 패널을 펼침 */
JDH_PLUGIN int modellist_show(int on) {
    if (!H || !SIDE) return 0;
    H->cvShow(SIDE, on != 0);
    if (PREV) InvalidateRect(PREV, NULL, TRUE);
    return 1;
}

JDH_PLUGIN char *modellist_code_out(int full) {
    Buf b = {0};
    emitAll(&b, full, NULL);
    return b.s;
}

JDH_PLUGIN void modellist_free(void *p) { free(p); }

/* (0.9.8 KefRame) 「키프레임」 칸 · 애니메이팅 칸 켜기 · 고를 애니메이션 · 시각 — 시험 · 다른 플러그인 · 돌려줌 =
 * 키프레임 수 */
JDH_PLUGIN int modellist_kef(int kef, int anim, const char *animId, int ms) {
    if (!H) return 0;
    PAN[P_KEF] = kef != 0;
    PAN[P_ANIM] = anim != 0;
    if (animId)
        for (int i = 0; i < NKAN; i++)
            if (!strcmp(KAN_[i].id, animId)) {
                KSELA = i;
                const char *own[16];
                int no = 0;
                for (int j = 0; j < NKAN; j++) {
                    int f = 0;
                    for (int q = 0; q < no; q++)
                        if (!strcmp(own[q], KAN_[j].owner)) f = 1;
                    if (!f && no < 16) own[no++] = KAN_[j].owner;
                }
                for (int q = 0; q < no; q++)
                    if (!strcmp(own[q], KAN_[i].owner)) KSELO = q;
            }
    if (ms >= 0) KTIME = ms;
    if (PREV) InvalidateRect(PREV, NULL, FALSE);
    int n = 0;
    for (int i = 0; i < NKPT; i++) n += KPT[i].kf;
    return n;
}

/* 노드 하나의 칸 (0~2 위치 · 3~5 돌림 · 6~8 크기) 을 바꿈 — 뼈 자식이 따라오는지 시험 · 돌려줌 = 노드 번호 */
JDH_PLUGIN int modellist_set(const char *id, int f, double v) {
    if (!H || !id) return -1;
    int i = findN(id);
    if (i < 0 || f < 0 || f > 8) return -1;
    selectNode(i);
    double w[15];
    nodeVals(&ND[i], w);
    w[f] = v;
    applyVals(w, 1);
    return i;
}

/* 아래 칸 편집을 손 대신 — 0 새 애니메이션 (id 고름) · 1 키프레임 (v ms) · 2 키프레임 v 누르기 · 3 무브먼트 (도구 v ·
 * id 부품) · 4 무브먼트 v 고르기 · 5 시각 v · 10+f 고른 무브먼트 칸 f = v — 시험 */
JDH_PLUGIN int modellist_anim(int op, const char *id, double v) {
    if (!H) return -1;
    PAN[P_ANIM] = 1;
    if (id) {
        int i = findN(id);
        if (i >= 0) selectNode(i);
    }
    KAn *A = kCurA();
    int r = 0;
    if (op == 0) r = kNewAnim() ? NKAN : -1;
    else if (op == 1) {
        KTIME = v;
        kAddKey();
        A = kCurA();
        r = A ? A->np : -1;
    } else if (op == 2 && A && v >= 0 && v < A->np) {
        int k = (int)v;
        if (KSK[0] == k) KSK[0] = -1;
        else if (KSK[1] == k) {
            KSK[1] = KSK[0];
            KSK[0] = -1;
        } else {
            KSK[0] = KSK[1];
            KSK[1] = k;
        }
        KSELM = -1;
        KTIME = A->pms[k];
        r = k;
    } else if (op == 3) {
        GTOOL = (int)v;
        kAddMove();
        A = kCurA();
        r = A ? A->nt : -1;
    } else if (op == 4 && A && v >= 0 && v < A->nt) {
        KSELM = (int)v;
        r = KSELM;
    } else if (op == 5) KTIME = v;
    else if (op >= 10 && A && KSELM >= 0 && KSELM < A->nt) {
        kMvSet(&A->tr[KSELM], op - 10, v);
        r = 1;
    }
    if (PREV) InvalidateRect(PREV, NULL, FALSE);
    return r;
}

/* 단축키를 손 대신 (mods 1 = Ctrl · 2 = Shift · 4 = Alt) — 시험 */
JDH_PLUGIN int modellist_key(int vk, int mods) {
    if (!H || !SIDE) return 0;
    int r = bKeyM((WPARAM)vk, mods & 1, (mods >> 1) & 1, (mods >> 2) & 1);
    InvalidateRect(PREV, NULL, FALSE);
    return r;
}

/* 노드 칸 값 · 없으면 -1e300 — 시험 */
JDH_PLUGIN double modellist_val(const char *id, int f) {
    if (!H || !id) return -1e300;
    int i = findN(id);
    if (i < 0 || f < 0 || f > 14) return -1e300;
    double v[15];
    nodeVals(&ND[i], v);
    return v[f];
}

/* 보이는 수 × 1000 + 모든 수 — 시험 */
JDH_PLUGIN int modellist_count(void) {
    int n = 0;
    for (int i = 0; i < NN; i++) n += !ND[i].hid;
    return H ? n * 1000 + NN : 0;
}

/* 만들기 목록 열기 — 시험 */
JDH_PLUGIN int modellist_menu(int on) {
    if (!H) return 0;
    PAN[P_ADD] = on != 0;
    PAN[P_CODE] = PAN[P_VIEW] = 0;
    if (PREV) InvalidateRect(PREV, NULL, FALSE);
    return PAN[P_ADD];
}

/* 2D (1) · 3D (0) — 시험 · 다른 플러그인 */
JDH_PLUGIN int modellist_dim(int two) {
    if (!H) return 0;
    setDim(two);
    return DIM2;
}

/* 「이것만」 (Emulator 오브젝트 창 · 오버레이가 부름) */
JDH_PLUGIN int modellist_only(int on) {
    if (!H) return 0;
    ONLY = on != 0;
    fitView();
    if (PREV) InvalidateRect(PREV, NULL, FALSE);
    if (VW) InvalidateRect(VW, NULL, FALSE);
    return ONLY;
}

/* 도구 (0 위치 · 1 크기 · 2 방향 · 3 피벗) · 고를 id (NULL = 그대로) — 시험 · 다른 플러그인 */
JDH_PLUGIN int modellist_tool(int t, const char *sel) {
    if (!H) return -1;
    if (t >= 0 && t < 4) GTOOL = t;
    if (sel) {
        int i = findN(sel);
        if (i >= 0) {
            SELN = i;
            FACE = 0;
        }
    }
    if (PREV) InvalidateRect(PREV, NULL, FALSE);
    return SELN;
}

static void onEvent(int ev, const char *arg, void *ud) {
    (void)arg;
    (void)ud;
    if (ev == JDH_EV_THEME && PREV) InvalidateRect(PREV, NULL, FALSE);
}

JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (!JDH_HAS_PORTABLE(h)) {
        if (h->log) h->log(L"[" PL_NAME L"] 이 Dev. 에는 OS 공통 칸이 없습니다 (0.10.1 부터)");
        return 0;
    }
    H = h;
    DPI = h->cvScale() * 96 / 100;
    if (DPI < 96) DPI = 96;
    FN = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FB = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FS = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FI = CreateFontW(-S(16), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                     L"Segoe UI Symbol");
    SIDE = h->cvSide(PL_NAMEU, PL_ICONU, onDraw, onInput, NULL);
    if (!SIDE) return 0;
    PREV = (HWND)jgWin(SIDE);
    jgSize(h, 0, 0, SIDE);
    if (LAYERCAKE_ON) {
        DIM2 = 1;
        fitView();
    } /* LayerCake = 늘 2D (전체화면은 고를 수 있음) */
    h->uCommand(jdhTrU(h, PL_IDU, "MENU"), PL_KEYU, toggle, NULL);
    h->uOn(onEvent, NULL);
    return 1;
}

JDH_PLUGIN void jdh_plugin_stop(void) {
    playTimer(0);
    for (int k = 0; k < NU; k++) free(UNDO[k].n);
    free(ND);
    free(TB);
}
