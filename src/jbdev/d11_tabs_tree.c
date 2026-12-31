/* d11_tabs_tree.c — 탭 · 상태 줄 · 줄 번호 · 탐색기 줄 그리기와 마우스
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 탭 (IntelliJ: 편집기 색 바탕 · 고른 탭은 밑줄) · 상태 줄 · 줄 번호 ================= */
static int TX[MAXDOC], TWD[MAXDOC], TSCROLL;

static void tabsMeasure(HDC dc) {
    int x = 0;
    for (int i = 0; i < NDOCS; i++) {
        TX[i] = x;
        TWD[i] = SC(12) + SC(16) + textW(dc, hFontUI, baseName(DOCS[i].path)) + SC(10) + SC(16) + SC(8);
        x += TWD[i];
    }
}

static void tabsEnsure(int W) {
    if (CURD < 0) {
        TSCROLL = 0;
        return;
    }
    if (TX[CURD] - TSCROLL < 0) TSCROLL = TX[CURD];
    if (TX[CURD] + TWD[CURD] - TSCROLL > W) TSCROLL = TX[CURD] + TWD[CURD] - W;
    if (TSCROLL < 0) TSCROLL = 0;
}

static int extIs(const wchar_t *p, const wchar_t *list);

static int jsonLike(const wchar_t *p) { return extIs(p, L".json.jsonc.json5.yml.yaml"); }

static COLORREF fileColor(const wchar_t *p) { /* 파일 종류 표시 색 (IntelliJ 의 파일 아이콘 색과 비슷하게) */
    const wchar_t *x = wcsrchr(p, L'.');
    if (x && !_wcsicmp(x, L".jb")) return RGB(207, 142, 109);
    if (x && !_wcsicmp(x, L".jbl")) return RGB(84, 138, 247);
    if (x && !_wcsicmp(x, L".jbs")) return RGB(230, 180, 80);
    if (x && !_wcsicmp(x, L".jbx")) return RGB(181, 132, 224);
    if (jsonLike(p)) return RGB(214, 92, 212);
    if (x && (!_wcsicmp(x, L".png") || !_wcsicmp(x, L".jpg") || !_wcsicmp(x, L".wav") || !_wcsicmp(x, L".ogg") ||
              !_wcsicmp(x, L".mp3")))
        return RGB(95, 184, 101);
    return TH.dim;
}

static void fileBadge(HDC dc, int x, int y, int sz, const wchar_t *p) { /* 작은 파일 표시: 색 네모 + 첫 글자 */
    const wchar_t *x2 = wcsrchr(p, L'.');
    wchar_t ch[2] = {x2 && x2[1] ? (wchar_t)towupper(x2[1]) : L'·', 0};
    roundRect(dc, x, y, sz, sz, SC(4), fileColor(p), fileColor(p));
    textAt(dc, hFontSmall, TH.bg, x, y, sz, sz, jsonLike(p) ? L"{}" : ch, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

/* ---- 탐색기 줄 그리기: ㄴ 표시 (위계) · ▸/▾ · 폴더 · 파일 아이콘 · 이름 ---- */
static void lineAt(HDC dc, COLORREF c, int w, int x1, int y1, int x2, int y2) {
    HPEN pn = CreatePen(PS_SOLID, w, c), op = SelectObject(dc, pn);
    MoveToEx(dc, x1, y1, NULL);
    LineTo(dc, x2, y2);
    SelectObject(dc, op);
    DeleteObject(pn);
}

static void polyFill(HDC dc, const POINT *pt, int n, COLORREF fill, COLORREF edge) {
    HBRUSH b = CreateSolidBrush(fill);
    HPEN pn = CreatePen(PS_SOLID, 1, edge);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, pn);
    Polygon(dc, pt, n);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(pn);
}

/* 탐색기 아이콘: 흑백 선 그림 (테마 글자색 쪽) · 파일 종류는 모양으로 구별 */
static COLORREF icoCol(void) { return mix(TH.panel, TH.text, 175); }

static void polyLine(HDC dc, const POINT *pt, int n, COLORREF c) {
    HPEN pn = CreatePen(PS_SOLID, SC(1) < 1 ? 1 : SC(1), c), op = SelectObject(dc, pn);
    Polyline(dc, pt, n);
    SelectObject(dc, op);
    DeleteObject(pn);
}

static void ellipseLine(HDC dc, int l, int t, int r, int b, COLORREF c, int fill) {
    HPEN pn = CreatePen(PS_SOLID, SC(1) < 1 ? 1 : SC(1), c);
    HBRUSH br = fill ? CreateSolidBrush(c) : NULL;
    HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, fill ? (HGDIOBJ)br : GetStockObject(NULL_BRUSH));
    Ellipse(dc, l, t, r, b);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(pn);
    if (br) DeleteObject(br);
}

static void iconFolder(HDC dc, int x, int y, int sz, int open) { /* 탭이 달린 폴더 테두리 (펼치면 앞면이 기울어짐) */
    COLORREF c = icoCol();
    int w = sz - 1, h = sz * 3 / 4, top = y + (sz - h) / 2, t = sz / 6;
    POINT back[] = {{x, top + h},     {x, top},         {x + w * 2 / 5, top}, {x + w * 2 / 5 + t, top + t},
                    {x + w, top + t}, {x + w, top + h}, {x, top + h}};
    if (!open) {
        polyLine(dc, back, 7, c);
        return;
    }
    POINT bk[] = {{x + w - t, top + t * 2},
                  {x + w - t, top + t},
                  {x + w * 2 / 5 + t, top + t},
                  {x + w * 2 / 5, top},
                  {x, top},
                  {x, top + h}};
    polyLine(dc, bk, 6, c);
    POINT fr[] = {{x, top + h}, {x + t, top + t * 2}, {x + w, top + t * 2}, {x + w - t, top + h}, {x, top + h}};
    polyLine(dc, fr, 5, c);
}

static int extIs(const wchar_t *p, const wchar_t *list) { /* list = L".png.jpg" 꼴 */
    const wchar_t *x = wcsrchr(p, L'.');
    if (!x || wcschr(x, L'\\')) return 0;
    size_t n = wcslen(x);
    for (const wchar_t *q = list; (q = wcschr(q, L'.')); q++) {
        size_t m = 1;
        while (q[m] && q[m] != L'.') m++;
        if (m == n && !_wcsnicmp(q, x, n)) return 1;
    }
    return 0;
}

static void iconFile(HDC dc, int x, int y, int sz, const wchar_t *p) {
    COLORREF c = icoCol();
    int s = sz - 1, m = sz / 8;
    if (extIs(p, L".jb")) { /* 코드: < > */
        POINT l[] = {{x + s * 5 / 12, y + m * 2}, {x + m, y + s / 2}, {x + s * 5 / 12, y + s - m * 2}};
        polyLine(dc, l, 3, c);
        POINT r[] = {{x + s * 7 / 12, y + m * 2}, {x + s - m, y + s / 2}, {x + s * 7 / 12, y + s - m * 2}};
        polyLine(dc, r, 3, c);
    } else if (extIs(p, L".jbl")) { /* 라이브러리: 책 (등 · 띠) */
        POINT b[] = {
            {x + m * 2, y + m}, {x + s - m, y + m}, {x + s - m, y + s - m}, {x + m * 2, y + s - m}, {x + m * 2, y + m}};
        polyLine(dc, b, 5, c);
        lineAt(dc, c, 1, x + m * 4, y + m, x + m * 4, y + s - m);
        lineAt(dc, c, 1, x + m * 5, y + s / 3, x + s - m * 2, y + s / 3);
    } else if (extIs(p, L".jbs")) { /* 프로젝트 파일: 육각형 + 가운데 점 */
        int cx = x + s / 2, cy = y + s / 2, r = s / 2 - m / 2, hr = r * 7 / 8;
        POINT hx[] = {{cx, cy - r},          {cx + hr, cy - r / 2}, {cx + hr, cy + r / 2}, {cx, cy + r},
                      {cx - hr, cy + r / 2}, {cx - hr, cy - r / 2}, {cx, cy - r}};
        polyLine(dc, hx, 7, c);
        ellipseLine(dc, cx - m, cy - m, cx + m + 1, cy + m + 1, c, 1);
    } else if (extIs(p, L".jbx")) { /* 사용자 라이브러리 묶음: 상자 */
        int t = s / 4;
        POINT bx[] = {{x + m, y + t},         {x + s / 2, y + m}, {x + s - m, y + t}, {x + s - m, y + s - t},
                      {x + s / 2, y + s - m}, {x + m, y + s - t}, {x + m, y + t}};
        polyLine(dc, bx, 7, c);
        POINT in[] = {{x + m, y + t}, {x + s / 2, y + t * 2 - m}, {x + s - m, y + t}};
        polyLine(dc, in, 3, c);
        lineAt(dc, c, 1, x + s / 2, y + t * 2 - m, x + s / 2, y + s - m);
    } else if (extIs(p, L".png.jpg.jpeg.gif.bmp.webp.ico")) { /* 그림: 틀 · 산 · 해 */
        POINT f[] = {{x + m, y + m * 2},
                     {x + s - m, y + m * 2},
                     {x + s - m, y + s - m * 2},
                     {x + m, y + s - m * 2},
                     {x + m, y + m * 2}};
        polyLine(dc, f, 5, c);
        POINT mt[] = {{x + m * 2, y + s - m * 3},
                      {x + s * 2 / 5, y + s / 2},
                      {x + s * 3 / 5, y + s * 2 / 3},
                      {x + s * 3 / 4, y + s / 2 + m},
                      {x + s - m * 2, y + s - m * 3}};
        polyLine(dc, mt, 5, c);
        ellipseLine(dc, x + s - m * 5, y + m * 3, x + s - m * 3, y + m * 5, c, 1);
    } else if (extIs(p, L".wav.mp3.ogg.m4a.flac")) { /* 소리: 음표 */
        int hx = x + s / 3, hy = y + s - m * 3;
        ellipseLine(dc, hx - m * 2, hy - m - m / 2, hx + m, hy + m + m / 2, c, 1);
        lineAt(dc, c, 1, hx + m - 1, hy, hx + m - 1, y + m);
        POINT fl[] = {{hx + m - 1, y + m}, {x + s - m * 2, y + m * 3}, {x + s - m * 2, y + m * 5}};
        polyLine(dc, fl, 3, c);
    } else if (extIs(p, L".ttf.otf.woff.woff2")) { /* 글꼴: A */
        POINT a[] = {{x + m * 2, y + s - m}, {x + s / 2, y + m}, {x + s - m * 2, y + s - m}};
        polyLine(dc, a, 3, c);
        lineAt(dc, c, 1, x + s / 3, y + s * 2 / 3, x + s * 2 / 3, y + s * 2 / 3);
        /* JSON · YAML: { } — 굵은 글자로 (선으로 그리면 작은 크기에서 .jb 의 < > 와 같아 보였음) */
    } else if (extIs(p, L".json.jsonc.json5.yml.yaml")) {
        static HFONT fj;
        static int fjz;
        if (!fj || fjz != sz) {
            if (fj) DeleteObject(fj);
            fj = CreateFontW(-(sz * 14 / 16), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0,
                             L"Consolas");
            fjz = sz;
        }
        textAt(dc, fj, c, x - m, y - m, sz / 2 + m + 1, sz + m, L"{",
               DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        textAt(dc, fj, c, x + sz / 2, y - m, sz / 2 + m + 1, sz + m, L"}",
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        /* 다른 언어: 테두리 + 짧은 이름 (JS · TS · C · H · C++ · C# · PY · PHP · BAT) */
    } else if (extIs(p, L".js.mjs.cjs.ts.c.h.cpp.hpp.cc.cxx.hh.cs.py.php.bat.cmd")) {
        const wchar_t *lb = extIs(p, L".js.mjs.cjs") ? L"JS"
                            : extIs(p, L".ts")       ? L"TS"
                            : extIs(p, L".c")        ? L"C"
                            : extIs(p, L".h.hh.hpp") ? L"H"
                            : extIs(p, L".cs")       ? L"C#"
                            : extIs(p, L".py")       ? L"PY"
                            : extIs(p, L".php")      ? L"PHP"
                            : extIs(p, L".bat.cmd")  ? L">_"
                                                     : L"C++";
        static HFONT fIco[2];
        static int fSz;
        if (!fIco[0] || fSz != sz) {
            for (int q = 0; q < 2; q++) {
                if (fIco[q]) DeleteObject(fIco[q]);
                fIco[q] = CreateFontW(-(sz * (q ? 6 : 9) / 16), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                      CLEARTYPE_QUALITY, 0, L"Segoe UI");
            }
            fSz = sz;
        }
        POINT b[] = {{x + m / 2, y + m * 2},
                     {x + s - m / 2, y + m * 2},
                     {x + s - m / 2, y + s - m * 2},
                     {x + m / 2, y + s - m * 2},
                     {x + m / 2, y + m * 2}};
        polyLine(dc, b, 5, c);
        textAt(dc, fIco[wcslen(lb) > 2], c, x, y + m * 2, s + 1, s - m * 4 + 1, lb,
               DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    } else { /* 그 밖: 귀퉁이가 접힌 종이 + 글 줄 */
        int w = s * 3 / 4, l = x + (s - w) / 2, f = s / 4;
        POINT pg[] = {{l, y}, {l + w - f, y}, {l + w, y + f}, {l + w, y + s}, {l, y + s}, {l, y}};
        polyLine(dc, pg, 6, c);
        POINT ear[] = {{l + w - f, y}, {l + w - f, y + f}, {l + w, y + f}};
        polyLine(dc, ear, 3, c);
        lineAt(dc, c, 1, l + m, y + s / 2, l + w - m, y + s / 2);
        lineAt(dc, c, 1, l + m, y + s * 3 / 4, l + w - m, y + s * 3 / 4);
    }
}

static HTREEITEM DROPHI; /* 끌어 놓을 곳 (강조) */

/* 플러그인 표시: 트리 항목 색 · 글자 (uTreeMark) · 상태 줄 칸 (uStatusSlot) */
typedef struct {
    wchar_t *path;
    COLORREF col;
    wchar_t badge[8];
} TMark;

static TMark *TMK;
static int NTMK;
static wchar_t PLSLOT[160];

static int tmarkOf(const wchar_t *p, int dir) {
    if (!p || !NTMK) return -1;
    size_t L = wcslen(p);
    for (int i = 0; i < NTMK; i++) {
        if (!_wcsicmp(TMK[i].path, p)) return i;
        if (dir && !_wcsnicmp(TMK[i].path, p, L) && TMK[i].path[L] == L'\\') return i;
    }
    return -1;
}

static LRESULT treeDraw(NMTVCUSTOMDRAW *cd) {
    HDC dc = cd->nmcd.hdc;
    RECT rc = cd->nmcd.rc;
    HTREEITEM it = (HTREEITEM)cd->nmcd.dwItemSpec;
    int k = (int)cd->nmcd.lItemlParam;
    if (rc.bottom <= rc.top) return CDRF_SKIPDEFAULT;
    int depth = 0;
    for (HTREEITEM p = it; (p = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_PARENT, (LPARAM)p));) depth++;
    UINT st = (UINT)SendMessageW(hTree, TVM_GETITEMSTATE, (WPARAM)it, TVIS_EXPANDED | TVIS_SELECTED);
    int sel = (st & TVIS_SELECTED) != 0, open = (st & TVIS_EXPANDED) != 0;
    int isDir = k == LP_DOCROOT || (k >= 0 && k < NTP && TISDIR[k]);
    COLORREF bg = it == DROPHI ? mix(TH.panel, TH.text, 70) : sel ? TH.accent2 : TH.panel;
    HBRUSH b = CreateSolidBrush(bg);
    FillRect(dc, &rc, b);
    DeleteObject(b);
    if (it == DROPHI) {
        HBRUSH e = CreateSolidBrush(TH.dim);
        FrameRect(dc, &rc, e);
        DeleteObject(e);
    }
    int IND = SC(16), ic = SC(16), cy = (rc.top + rc.bottom) / 2, x = rc.left + SC(6) + depth * IND;
    COLORREF ln = mix(TH.dim, TH.text, 60);
    /* ㄴ: 부모의 ▸ 칸 가운데에서 내려와 오른쪽으로 · 아래에 형제가 더 있으면 세로줄을 줄 끝까지 이음 (윗단계들의
     * 세로줄도) */
    if (depth > 0) {
        int px = x - IND + IND / 2;
        lineAt(dc, ln, 1, px, rc.top, px, SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)it) ? rc.bottom : cy);
        HTREEITEM p = it;
        for (int d = depth - 1; d > 0 && (p = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_PARENT, (LPARAM)p));
             d--)
            if (SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_NEXT, (LPARAM)p)) {
                int ax = px - (depth - d) * IND;
                lineAt(dc, ln, 1, ax, rc.top, ax, rc.bottom);
            }
        lineAt(dc, ln, 1, px, cy, isDir ? x + SC(3) : x + IND - SC(3), cy);
    }
    if (isDir) { /* ▸ · ▾ */
        int cx = x + IND / 2, a = SC(3);
        /* 펼친 폴더: ▾ 에서 첫 줄까지 */
        if (open && SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_CHILD, (LPARAM)it))
            lineAt(dc, ln, 1, cx, cy + a, cx, rc.bottom);
        if (open) {
            POINT tr[] = {{cx - a - 1, cy - a / 2}, {cx + a + 1, cy - a / 2}, {cx, cy + a}};
            polyFill(dc, tr, 3, TH.dim, TH.dim);
        } else {
            POINT tr[] = {{cx - a / 2, cy - a - 1}, {cx - a / 2, cy + a + 1}, {cx + a, cy}};
            polyFill(dc, tr, 3, TH.dim, TH.dim);
        }
    }
    int ix = x + IND, iy = cy - ic / 2;
    wchar_t txt[MAX_PATH];
    TVITEMW tv;
    tv.mask = TVIF_TEXT;
    tv.hItem = it;
    tv.pszText = txt;
    tv.cchTextMax = MAX_PATH;
    txt[0] = 0;
    SendMessageW(hTree, TVM_GETITEMW, 0, (LPARAM)&tv);
    if (isDir) iconFolder(dc, ix, iy, ic, open);
    else iconFile(dc, ix, iy, ic, k >= 0 && k < NTP ? TPATHS[k] : txt);
    int tx = ix + ic + SC(6);
    int mk = k >= 0 && k < NTP ? tmarkOf(TPATHS[k], isDir) : -1, bw = 0;
    if (mk >= 0 && TMK[mk].badge[0] && !isDir) {
        bw = textW(dc, hFontUI, TMK[mk].badge) + SC(10);
        textAt(dc, hFontUI, TMK[mk].col, rc.right - bw, rc.top, bw - SC(6), rc.bottom - rc.top, TMK[mk].badge,
               DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    textAt(dc, hFontUI,
           mk >= 0 ? TMK[mk].col
           : k < 0 ? TH.dim
                   : TH.text,
           tx, rc.top, rc.right - tx - SC(4) - bw, rc.bottom - rc.top, txt,
           DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    return CDRF_SKIPDEFAULT;
}

/* ---- 탐색기 마우스: 누름 = 열기 · 폴더는 펼치기/접기 · 누른 채 움직이거나 길게 누르면 (0.45초) 끌어서 옮김 · 코드
 * 칸에 놓으면 경로 ---- */
static int edDropPath(const wchar_t *full, POINT sp);
static int edWritable(void);
static int MBSHOT;
static void CALLBACK mbarShotT(HWND h, UINT m, UINT_PTR id, DWORD t);
static void mbarOpen(int i);
static void edDup(void);
static void edMove(int dir);
static void edComment(void);
static void edEachLine(int mode, const wchar_t *mk);
static void edDelLines(void);
static void zoomSet(int z);
#define TIMER_HOLD 77

static struct {
    int down, drag;
    HTREEITEM it;
    POINT pt;
} TD;

static int treeIsDir(int k) { return k >= 0 && k < NTP && TISDIR[k]; }

static int treeParam(HTREEITEM it) {
    TVITEMW tv;
    tv.mask = TVIF_PARAM;
    tv.hItem = it;
    tv.lParam = 0;
    SendMessageW(hTree, TVM_GETITEMW, 0, (LPARAM)&tv);
    return (int)tv.lParam;
}

/* 그림 · 플러그인 탭은 그대로 */
static void edFocus(void) {
    if (IsWindowVisible(hEdit) && !(CURD >= 0 && DOCS[CURD].kind)) SetFocus(hEdit);
}

static void treeOpenItem(int k) { /* 탐색기에서 고른 줄: 파일 = 열기 · 설명서 = 읽기 전용 */
    if (k >= 0 && k < NTP && fileExists(TPATHS[k])) openFile(TPATHS[k], 0);
    else if (k < 0 && k != LP_DOCROOT && -k - 1 < NDOC) openFile(DOCP[-k - 1], 1);
    else return;
    edFocus(); /* 이미 열린 파일이어도 글자 입력은 코드 칸으로 */
}

static HTREEITEM treeAt(POINT cp) {
    TVHITTESTINFO ht = {cp, 0, NULL};
    return (HTREEITEM)SendMessageW(hTree, TVM_HITTEST, 0, (LPARAM)&ht);
}

static HTREEITEM dropTarget(
    POINT cp,
    wchar_t *
        dir) { /* 놓을 폴더 (빈 곳 = 프로젝트 최상위 · 파일 위 = 그 파일의 폴더) · NULL 이고 dir 이 "" 면 놓을 수 없음 */
    HTREEITEM it = treeAt(cp);
    dir[0] = 0;
    if (!it) {
        wcscpy(dir, PROJ);
        return NULL;
    }
    int k = treeParam(it);
    if (k < 0 || k >= NTP) return NULL;
    if (TISDIR[k]) {
        wcscpy(dir, TPATHS[k]);
        return it;
    }
    wcscpy(dir, TPATHS[k]);
    {
        wchar_t *q = wcsrchr(dir, L'\\');
        if (q) *q = 0;
    }
    HTREEITEM p = (HTREEITEM)SendMessageW(hTree, TVM_GETNEXTITEM, TVGN_PARENT, (LPARAM)it);
    return p;
}

static void dropHi(HTREEITEM it) {
    if (it == DROPHI) return;
    DROPHI = it;
    InvalidateRect(hTree, NULL, FALSE);
}

static void dragEnd(void) {
    TD.down = TD.drag = 0;
    KillTimer(hTree, TIMER_HOLD);
    dropHi(NULL);
    if (GetCapture() == hTree) ReleaseCapture();
}

static LRESULT CALLBACK treeSub(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref) {
    (void)id;
    (void)ref;
    switch (msg) {
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK: {
            POINT cp = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            SetFocus(h);
            HTREEITEM it = treeAt(cp);
            if (!it) return 0;
            TD.down = 1;
            TD.drag = 0;
            TD.it = it;
            TD.pt = cp;
            SetCapture(h);
            SetTimer(h, TIMER_HOLD, 450, NULL);
            return 0;
        }
        case WM_TIMER:
            if (wp == TIMER_HOLD) {
                KillTimer(h, TIMER_HOLD);
                int k = treeParam(TD.it);
                if (TD.down && (SELFTEST || (GetKeyState(VK_LBUTTON) & 0x8000)) && k >= 0 && k < NTP) {
                    TD.drag = 1;
                    SetCursor(LoadCursor(NULL, IDC_SIZEALL));
                    status(L"%ls", T(S_DRAGHINT));
                }
                return 0;
            }
            break;
        case WM_MOUSEMOVE:
            if (TD.drag) {
                POINT cp = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                RECT rc;
                GetClientRect(h, &rc);
                /* 코드 칸 위 = 경로 넣기 */
                {
                    POINT sp = cp;
                    ClientToScreen(h, &sp);
                    if (WindowFromPoint(sp) == hEdit) {
                        dropHi(NULL);
                        SetCursor(LoadCursor(NULL, edWritable() ? IDC_UPARROW : IDC_NO));
                        return 0;
                    }
                }
                if (cp.x < 0 || cp.x > rc.right) {
                    dropHi(NULL);
                    SetCursor(LoadCursor(NULL, IDC_NO));
                    return 0;
                }
                if (cp.y < SC(12)) SendMessageW(h, WM_VSCROLL, SB_LINEUP, 0);
                else if (cp.y > rc.bottom - SC(12)) SendMessageW(h, WM_VSCROLL, SB_LINEDOWN, 0);
                wchar_t dir[MAX_PATH];
                HTREEITEM t = dropTarget(cp, dir);
                dropHi(t);
                SetCursor(LoadCursor(NULL, dir[0] ? IDC_SIZEALL : IDC_NO));
                return 0;
            }
            if (TD.down) {
                POINT cp = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                int k = treeParam(TD.it); /* 누른 채 움직이면 바로 끌기 (길게 누르기도 그대로) */
                if ((abs(cp.x - TD.pt.x) > GetSystemMetrics(SM_CXDRAG) * 2 ||
                     abs(cp.y - TD.pt.y) > GetSystemMetrics(SM_CYDRAG) * 2) &&
                    k >= 0 && k < NTP) {
                    KillTimer(h, TIMER_HOLD);
                    TD.drag = 1;
                    status(L"%ls · %ls", T(S_DRAGHINT), T(S_DROPCODE));
                }
                return 0;
            }
            break;
        case WM_SETCURSOR:
            if (TD.drag) return TRUE;
            break;
        case WM_LBUTTONUP: {
            POINT cp = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (TD.drag) {
                int k = treeParam(TD.it);
                wchar_t dir[MAX_PATH];
                dropTarget(cp, dir);
                dragEnd();
                status(L"");
                /* 코드 칸에 놓음 = 경로 · 탐색기 밖 = 취소 */
                {
                    POINT sp = cp;
                    ClientToScreen(h, &sp);
                    RECT rc;
                    GetClientRect(h, &rc);
                    if (k >= 0 && k < NTP && edDropPath(TPATHS[k], sp)) return 0;
                    if (cp.x < 0 || cp.x > rc.right) return 0;
                }
                if (dir[0] && k >= 0 && k < NTP) {
                    wchar_t src[MAX_PATH], to[MAX_PATH];
                    wcscpy(src, TPATHS[k]);
                    _snwprintf(to, MAX_PATH, L"%ls\\%ls", dir, baseName(src));
                    to[MAX_PATH - 1] = 0;
                    movePath(src, to);
                }
                return 0;
            }
            if (TD.down) {
                HTREEITEM it = TD.it;
                dragEnd();
                int k = treeParam(it);
                SendMessageW(h, TVM_SELECTITEM, TVGN_CARET, (LPARAM)it);
                if (it) treeOpenItem(k);
                if (treeIsDir(k) || k == LP_DOCROOT) SendMessageW(h, TVM_EXPAND, TVE_TOGGLE, (LPARAM)it);
            }
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE && (TD.down || TD.drag)) {
                dragEnd();
                status(L"");
                return 0;
            }
            if (wp == VK_RETURN) { /* 고른 줄: 파일 = 열기 · 폴더 = 펼치기/접기 */
                HTREEITEM it = (HTREEITEM)SendMessageW(h, TVM_GETNEXTITEM, TVGN_CARET, 0);
                if (!it) return 0;
                int k = treeParam(it);
                if (treeIsDir(k) || k == LP_DOCROOT) SendMessageW(h, TVM_EXPAND, TVE_TOGGLE, (LPARAM)it);
                else treeOpenItem(k);
                return 0;
            }
            break;
        case WM_CHAR:
            if (wp == L'\r') return 0;
            break; /* 삑 소리 없음 */
        case WM_CAPTURECHANGED:
            if ((HWND)lp != h && (TD.down || TD.drag)) {
                TD.down = TD.drag = 0;
                KillTimer(h, TIMER_HOLD);
                dropHi(NULL);
            }
            break;
    }
    return DefSubclassProc(h, msg, wp, lp);
}

static LRESULT CALLBACK TabsProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC wdc = BeginPaint(h, &ps);
            RECT r;
            GetClientRect(h, &r);
            int W = r.right, H = r.bottom;
            HDC dc = CreateCompatibleDC(wdc);
            HBITMAP bm = CreateCompatibleBitmap(wdc, W, H);
            HGDIOBJ ob = SelectObject(dc, bm);
            fillRect(dc, 0, 0, W, H, TH.bg);
            tabsMeasure(dc);
            tabsEnsure(W);
            for (int i = 0; i < NDOCS; i++) {
                int x = TX[i] - TSCROLL, w = TWD[i];
                if (x + w < 0 || x > W) continue;
                int on = i == CURD;
                if (on) fillRect(dc, x, H - SC(3), w, SC(3), TH.accent);
                fileBadge(dc, x + SC(12), (H - SC(14)) / 2, SC(14), DOCS[i].path);
                textAt(dc, hFontUI, on ? TH.text : TH.dim, x + SC(12) + SC(20), 0, w, H, baseName(DOCS[i].path),
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                int xx = x + w - SC(26);
                textAt(dc, hFontSmall, DOCS[i].dirty ? TH.text : TH.dim, xx, 0, SC(16), H, DOCS[i].dirty ? L"●" : L"✕",
                       DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            }
            fillRect(dc, 0, H - 1, W, 1, TH.panel2);
            BitBlt(wdc, 0, 0, W, H, dc, 0, 0, SRCCOPY);
            SelectObject(dc, ob);
            DeleteObject(bm);
            DeleteDC(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_MBUTTONUP: {
            int x = GET_X_LPARAM(lp);
            for (int i = 0; i < NDOCS; i++) {
                int tx = TX[i] - TSCROLL;
                if (x < tx || x >= tx + TWD[i]) continue;
                if (msg == WM_MBUTTONUP || x >= tx + TWD[i] - SC(30)) closeDoc(i);
                else if (i != CURD) {
                    docStash();
                    docShow(i);
                }
                return 0;
            }
            return 0;
        }
        case WM_MOUSEWHEEL:
            TSCROLL -= GET_WHEEL_DELTA_WPARAM(wp) / 2;
            if (TSCROLL < 0) TSCROLL = 0;
            InvalidateRect(h, NULL, FALSE);
            return 0;
        case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* 상태 줄 (IntelliJ: 왼쪽 = 경로 (프로젝트 › 폴더 › 파일) · 알림 · 오른쪽 = 줄 · 열 · UTF-8 · LF) */
static LRESULT CALLBACK PathProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT r;
            GetClientRect(h, &r);
            int W = r.right, H = r.bottom;
            fillRect(dc, 0, 0, W, H, TH.panel);
            fillRect(dc, 0, 0, W, 1, TH.line);
            int x = SC(12);
            wchar_t crumb[MAX_PATH * 2] = L"";
            if (PROJ[0]) {
                wcscpy(crumb, baseName(PROJ));
                if (CURD >= 0) {
                    const wchar_t *p = DOCS[CURD].path;
                    size_t pl = wcslen(PROJ);
                    const wchar_t *rel =
                        DOCS[CURD].ro ? baseName(p) : (!_wcsnicmp(p, PROJ, pl) && p[pl] == L'\\' ? p + pl + 1 : p);
                    for (const wchar_t *q = rel; *q;) {
                        const wchar_t *e = wcschr(q, L'\\');
                        size_t L = e ? (size_t)(e - q) : wcslen(q);
                        wcscat(crumb, L"  ›  ");
                        wcsncat(crumb, q, L);
                        q = e ? e + 1 : q + L;
                    }
                }
            }
            textAt(dc, hFontUI, TH.dim, x, 0, W, H, crumb, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            x += textW(dc, hFontUI, crumb) + SC(24);
            wchar_t right[96] = L"";
            if (CURD >= 0 && DOCS[CURD].kind) {
                right[0] = 0;
            } else if (CURD >= 0) {
                CHARRANGE cr;
                SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
                int ln = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax),
                    col = cr.cpMax - (int)SendMessageW(hEdit, EM_LINEINDEX, ln, 0);
                wchar_t lc[48];
                _snwprintf(lc, 48, T(S_LNCOL), ln + 1, col + 1);
                lc[47] = 0;
                _snwprintf(right, 96, L"%ls     UTF-8     LF", lc);
                right[95] = 0;
            }
            int rw = textW(dc, hFontUI, right);
            textAt(dc, hFontUI, TH.dim, W - SC(14) - rw, 0, rw, H, right, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            /* 플러그인 칸 */
            if (PLSLOT[0]) {
                int sw = textW(dc, hFontUI, PLSLOT);
                rw += sw + SC(24);
                textAt(dc, hFontUI, TH.text, W - SC(14) - rw, 0, sw, H, PLSLOT,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
            if (STATUS[0] && W - SC(40) - rw > x)
                textAt(dc, hFontUI, TH.dim, x, 0, W - SC(40) - rw - x, H, STATUS,
                       DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* 줄 번호 (IntelliJ: 편집기 색 바탕 · 흐린 번호 · 커서 줄 번호는 밝게 · 오류 줄은 빨강) */
/* 실행 중에 난 첫 오류의 줄 · 그때의 글 (ver · 고치면 표시를 거둠 · -1 = 아직 안 연 파일) */
static wchar_t ERRPATH[MAX_PATH], ERRMSG[160];
static int ERRLINE, ERRVER;

static int errIn(int i) {
    return ERRLINE > 0 && i >= 0 && i < NDOCS && !_wcsicmp(ERRPATH, DOCS[i].path) &&
           (ERRVER < 0 || ERRVER == DOCS[i].ver);
}

static void lintMark(void);

/* 새로 실행할 때 */
static void errClear(void) {
    int on = errIn(CURD);
    ERRLINE = 0;
    ERRPATH[0] = 0;
    if (on) lintMark();
    if (hGut) InvalidateRect(hGut, NULL, FALSE);
}

/* 디버거 (아래 「디버거」 부분) — 줄 번호 칸이 쓰는 것을 미리 */
static int DBGPAUSE, DBGLINE;
static wchar_t DBGPATH[MAX_PATH];
static int bpAt(const wchar_t *path, int line);
static void bpToggle(const wchar_t *path, int line);
static int prep(void);
static int jdhPath(wchar_t *out);

static LRESULT CALLBACK GutProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC wdc = BeginPaint(h, &ps);
            RECT r;
            GetClientRect(h, &r);
            int W = r.right, H = r.bottom;
            HDC dc = CreateCompatibleDC(wdc);
            HBITMAP bm = CreateCompatibleBitmap(wdc, W, H);
            HGDIOBJ ob = SelectObject(dc, bm);
            fillRect(dc, 0, 0, W, H, TH.bg);
            if (CURD >= 0) {
                int first = (int)SendMessageW(hEdit, EM_GETFIRSTVISIBLELINE, 0, 0),
                    n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0), lh = SC(22 * ZOOM / 100);
                CHARRANGE cr;
                SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
                int cur = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax);
                /* 실시간 검사 오류가 먼저 */
                int err = DOCS[CURD].lintLn > 0 && DOCS[CURD].lintVer == DOCS[CURD].ver ? DOCS[CURD].lintLn - 1
                          : errIn(CURD)                                                 ? ERRLINE - 1
                                                                                        : -1;
                int dl = DBGLINE > 0 && !_wcsicmp(DBGPATH, DOCS[CURD].path) ? DBGLINE - 1 : -1;
                for (int i = first; i < n; i++) {
                    int ci = (int)SendMessageW(hEdit, EM_LINEINDEX, i, 0);
                    if (ci < 0) break;
                    POINTL pt;
                    SendMessageW(hEdit, EM_POSFROMCHAR, (WPARAM)&pt, ci);
                    if (pt.y > H) break;
                    wchar_t t[16];
                    _snwprintf(t, 16, L"%d", i + 1);
                    t[15] = 0;
                    if (i == err) fillRect(dc, 0, pt.y, W, lh, mix(TH.bg, CR_RED, 70));
                    if (i == dl) fillRect(dc, 0, pt.y, W, lh, mix(TH.bg, CR_YELLOW, 90));
                    if (bpAt(DOCS[CURD].path, i + 1) >= 0) {
                        int r = SC(5), cy = pt.y + lh / 2;
                        ellipseLine(dc, SC(4), cy - r, SC(4) + 2 * r, cy + r, CR_RED, 0);
                        HBRUSH rb = CreateSolidBrush(CR_RED);
                        HGDIOBJ ob2 = SelectObject(dc, rb);
                        HGDIOBJ op2 = SelectObject(dc, GetStockObject(NULL_PEN));
                        Ellipse(dc, SC(4), cy - r, SC(4) + 2 * r, cy + r);
                        SelectObject(dc, ob2);
                        SelectObject(dc, op2);
                        DeleteObject(rb);
                    }
                    textAt(dc, hFontCode,
                           i == err   ? CR_RED
                           : i == cur ? mix(TH.bg, TH.text, 170)
                                      : mix(TH.bg, TH.text, 80),
                           0, pt.y, W - SC(12), lh, t, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
                }
            }
            BitBlt(wdc, 0, 0, W, H, dc, 0, 0, SRCCOPY);
            SelectObject(dc, ob);
            DeleteObject(bm);
            DeleteDC(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_LBUTTONDOWN: { /* 줄 번호를 누르면 중단점 (.jb · .jbl 만) */
            if (CURD < 0 || DOCS[CURD].kind || !(extIs(DOCS[CURD].path, L".jb.jbl"))) return 0;
            int y = GET_Y_LPARAM(lp), first = (int)SendMessageW(hEdit, EM_GETFIRSTVISIBLELINE, 0, 0),
                n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0), lh = SC(22 * ZOOM / 100);
            for (int i = first; i < n; i++) {
                int ci = (int)SendMessageW(hEdit, EM_LINEINDEX, i, 0);
                if (ci < 0) break;
                POINTL pt;
                SendMessageW(hEdit, EM_POSFROMCHAR, (WPARAM)&pt, ci);
                if (y >= pt.y && y < pt.y + lh) {
                    bpToggle(DOCS[CURD].path, i + 1);
                    break;
                }
                if (pt.y > y) break;
            }
            return 0;
        }
        case WM_SETCURSOR: SetCursor(LoadCursor(NULL, IDC_HAND)); return TRUE;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* "✖ 파일:줄" → 파일 전체 경로 · 줄 (없으면 0) */
static int parseErr(const wchar_t *line, wchar_t *full, int *ln) {
    wchar_t buf[2048];
    wcsncpy(buf, line, 2047);
    buf[2047] = 0;
    wchar_t *p = wcsstr(buf, L"✖");
    if (!p) return 0;
    p++;
    while (*p == L' ') p++;
    wchar_t *colon = NULL;
    for (wchar_t *q = p; *q; q++)
        if (*q == L':' && iswdigit(q[1])) {
            wchar_t *e = q + 1;
            while (iswdigit(*e)) e++;
            if (*e == L' ' || *e == 0 || *e == L'\r' || *e == L'\n') {
                colon = q;
                break;
            }
        }
    if (!colon || colon == p) return 0;
    *ln = _wtoi(colon + 1);
    *colon = 0;
    for (wchar_t *c = p; *c; c++)
        if (*c == L'/') *c = L'\\';
    if (p[1] == L':') wcsncpy(full, p, MAX_PATH - 1);
    else _snwprintf(full, MAX_PATH, L"%ls\\%ls", PROJ, p);
    full[MAX_PATH - 1] = 0;
    return fileExists(full);
}
