/* ModelList — 모델 · 묶음 보기 (JawBreaker Dev. 공식 플러그인 · API II + 오른쪽 사이드바 · 0.9.6b 시범적 기능)
 *
 *   오른쪽 도구 창 줄의 ◆ (또는 ☰ · Ctrl+Shift+M) 로 펼침 — 실행기 없이 모델만 따로 그림
 *   1단계 (지금) = Emulator 와 이어짐: Emulator 「편집」 에서 3D 오브젝트 · 묶음을 고르고 「ModelList」 를 누르면
 *     실행 중인 게임에서 그 모델 (묶음이면 하위 묶음 · 부분 전부 · 면 색 · 텍스쳐 경로 · jook 몸) 을 받아 여기에 보임
 *     (Emulator 가 이 DLL 의 modellist_open(글) 을 부름 · 글 = 실행기 편집 채널 「model id」 의 답 · runtime/src/gfx.c emuModel)
 *   위 = 묶음 트리 (묶음 › 하위 묶음 › 부분) · 아래 = 미리보기 (끌기 = 돌려 보기 · 휠 = 가까이 / 멀리 · 더블 클릭 = 처음 시점)
 *   「이것만」 = 트리에서 고른 묶음 · 부분만 그림 / 「전체」 · 「콜라이더」 = 모델을 반투명 선으로 · jook 몸 (상자 · 공) 을 초록 선으로
 *   다음 단계 (사용자 설계): 다각형 · 큐브 만들기 · 색 · 텍스쳐 끌어 놓기 · 묶음 만들기 · 피벗 · 코드 복사 / 붙여넣기 · 경로 저장 · 전체화면
 *
 *   만들기: jdh plugin build sdk/plugins/modellist → jdh plugin pack sdk/plugins/modellist
 */
#include "jdh_plugin.h"
#include <commctrl.h>
#include <wchar.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static const JdhHost *H;
static const wchar_t *T(const wchar_t *key) { return jdhTr(H, L"modellist", key, key); }
static HWND SIDE, VW, TREE, BALL, BONE, BCOL, PREV; static WNDPROC OLDSIDE;
static HFONT FN, FB; static int DPI = 96;
static int S(int v) { return MulDiv(v, DPI, 96); }

/* ---- 모델 (세계 좌표 · 실행기의 값 그대로) ---- */
typedef struct { char id[96], kind[64], color[8]; int par, body; double p[3], r[3], s[3], bs[3], brad, bo[3]; HTREEITEM ti; char fcol[6][8]; } Node;
static Node *ND; static int NN, CAPN, SELN = -1, ONLY, COLV;
static wchar_t SRC[200];   /* 어디서 받았는지 (머리 줄) */
static double YAW = 0.6, PIT = 0.45, DIST = 0, CEN[3], RAD = 1;

static void rotMat(const double *rot, double *R) {   /* 실행기와 같은 차례 (Ry · Rx · Rz · 도) */
    double d = M_PI / 180, x = rot[0] * d, y = rot[1] * d, z = rot[2] * d, cx = cos(x), sx = sin(x), cy = cos(y), sy = sin(y), cz = cos(z), sz = sin(z);
    double A[9] = {cy, sy * sx, sy * cx, 0, cx, -sx, -sy, cy * sx, cy * cx}, Z[9] = {cz, -sz, 0, sz, cz, 0, 0, 0, 1};
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) R[i * 3 + j] = A[i * 3] * Z[j] + A[i * 3 + 1] * Z[3 + j] + A[i * 3 + 2] * Z[6 + j];
}
static COLORREF hexC(const char *h, COLORREF def) {
    if (!h || h[0] != '#') return def; unsigned v = 0; int n = 0; for (const char *q = h + 1; *q && n < 6; q++, n++) { int c = *q; v = v * 16 + (c >= 'a' ? c - 'a' + 10 : c >= 'A' ? c - 'A' + 10 : c - '0'); }
    if (n == 3) return RGB(((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17);
    return n == 6 ? RGB(v >> 16, (v >> 8) & 255, v & 255) : def;
}
static int inSel(int i) { if (!ONLY || SELN < 0) return 1; for (int k = i; k >= 0; k = ND[k].par) if (k == SELN) return 1; return 0; }

/* ---- 받은 글 → 노드 (node · face 줄) ---- */
static int findN(const char *id) { for (int i = 0; i < NN; i++) if (!strcmp(ND[i].id, id)) return i; return -1; }
static void fitView(void) {
    double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300}; int any = 0;
    for (int i = 0; i < NN; i++) { if (!strcmp(ND[i].kind, "group") || !inSel(i)) continue; any = 1;
        double e = fmax(fabs(ND[i].s[0]), fmax(fabs(ND[i].s[1]), fabs(ND[i].s[2]))) * 0.87;
        for (int a = 0; a < 3; a++) { lo[a] = fmin(lo[a], ND[i].p[a] - e); hi[a] = fmax(hi[a], ND[i].p[a] + e); } }
    if (!any) { CEN[0] = CEN[1] = CEN[2] = 0; RAD = 1; } else { RAD = 0; for (int a = 0; a < 3; a++) { CEN[a] = (lo[a] + hi[a]) / 2; RAD = fmax(RAD, (hi[a] - lo[a]) / 2); } if (RAD < 0.1) RAD = 0.1; }
    DIST = RAD * 3.2;
}
static void treeBuild(void) {
    TreeView_DeleteAllItems(TREE);
    for (int i = 0; i < NN; i++) {
        wchar_t t[200], id[96], kd[64]; MultiByteToWideChar(CP_UTF8, 0, ND[i].id, -1, id, 96); MultiByteToWideChar(CP_UTF8, 0, ND[i].kind, -1, kd, 64);
        const wchar_t *k = !wcscmp(kd, L"group") ? T(L"K_GROUP") : !wcscmp(kd, L"cube") ? T(L"K_CUBE") : !wcscmp(kd, L"sphere") ? T(L"K_SPHERE") : !wcscmp(kd, L"plane") ? T(L"K_PLANE") : kd;
        _snwprintf(t, 200, L"%ls   %ls%ls", id, k, ND[i].body == 1 ? L" · ▢" : ND[i].body == 2 ? L" · ○" : L""); t[199] = 0;
        TVINSERTSTRUCTW is; ZeroMemory(&is, sizeof is); is.hParent = ND[i].par >= 0 ? ND[ND[i].par].ti : TVI_ROOT; is.hInsertAfter = TVI_LAST;
        is.item.mask = TVIF_TEXT | TVIF_PARAM; is.item.pszText = t; is.item.lParam = i; ND[i].ti = (HTREEITEM)SendMessageW(TREE, TVM_INSERTITEMW, 0, (LPARAM)&is);
    }
    for (int i = 0; i < NN; i++) if (!strcmp(ND[i].kind, "group")) TreeView_Expand(TREE, ND[i].ti, TVE_EXPAND);
}
static int loadText(const char *txt) {
    NN = 0; SELN = -1;
    for (const char *ln = txt; ln && *ln; ) {
        const char *e = strchr(ln, '\n'); size_t L = e ? (size_t)(e - ln) : strlen(ln); char b[1200]; if (L > sizeof b - 1) L = sizeof b - 1; memcpy(b, ln, L); b[L] = 0; if (L && b[L - 1] == '\r') b[L - 1] = 0;
        char *f[16]; int n = 0; for (char *q = b; q && n < 16; ) { f[n++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
        if (n >= 14 && !strcmp(f[0], "node")) {
            if (NN == CAPN) { CAPN = CAPN ? CAPN * 2 : 32; ND = realloc(ND, sizeof(Node) * CAPN); }
            Node *d = &ND[NN]; memset(d, 0, sizeof *d);
            snprintf(d->id, sizeof d->id, "%s", f[1]); snprintf(d->kind, sizeof d->kind, "%s", f[2]); d->par = f[3][0] ? findN(f[3]) : -1;
            sscanf(f[4], "%lf %lf %lf", &d->p[0], &d->p[1], &d->p[2]); sscanf(f[5], "%lf %lf %lf", &d->r[0], &d->r[1], &d->r[2]); sscanf(f[6], "%lf %lf %lf", &d->s[0], &d->s[1], &d->s[2]);
            snprintf(d->color, sizeof d->color, "%s", f[7]); d->body = atoi(f[8]); sscanf(f[9], "%lf %lf %lf", &d->bs[0], &d->bs[1], &d->bs[2]); d->brad = atof(f[10]); sscanf(f[11], "%lf %lf %lf", &d->bo[0], &d->bo[1], &d->bo[2]);
            NN++;
        } else if (n >= 5 && !strcmp(f[0], "face")) { int k = findN(f[1]), j = atoi(f[2]) - 1; if (k >= 0 && j >= 0 && j < 6) snprintf(ND[k].fcol[j], 8, "%s", f[4]); }
        ln = e ? e + 1 : NULL;
    }
    treeBuild(); fitView(); InvalidateRect(PREV, NULL, FALSE);
    return NN;
}

/* ---- 미리보기 (GDI · 삼각형을 깊이 차례로 · 빛 하나) ---- */
typedef struct { POINT p[3]; double z; COLORREF c; int sel; } Tri;
static Tri *TB; static int NT, CAPT;
static double CR[3], CU[3], CF[3], CE[3], CFOC; static int CW, CH;
static void camSet(int w, int h) {
    CW = w; CH = h; double cp = cos(PIT); CE[0] = CEN[0] + DIST * cp * sin(YAW); CE[1] = CEN[1] + DIST * sin(PIT); CE[2] = CEN[2] + DIST * cp * cos(YAW);
    for (int a = 0; a < 3; a++) CF[a] = CEN[a] - CE[a]; double L = sqrt(CF[0] * CF[0] + CF[1] * CF[1] + CF[2] * CF[2]); for (int a = 0; a < 3; a++) CF[a] /= L;
    CR[0] = -CF[2]; CR[1] = 0; CR[2] = CF[0]; L = sqrt(CR[0] * CR[0] + CR[2] * CR[2]); if (L < 1e-9) { CR[0] = 1; L = 1; } CR[0] /= L; CR[2] /= L;   /* F × 위 */
    CU[0] = CR[1] * CF[2] - CR[2] * CF[1]; CU[1] = CR[2] * CF[0] - CR[0] * CF[2]; CU[2] = CR[0] * CF[1] - CR[1] * CF[0];
    CFOC = h / 2.0 / tan(30 * M_PI / 180);
}
static int proj(const double *w, POINT *o, double *z) {
    double d[3] = {w[0] - CE[0], w[1] - CE[1], w[2] - CE[2]}, x = d[0] * CR[0] + d[1] * CR[1] + d[2] * CR[2], y = d[0] * CU[0] + d[1] * CU[1] + d[2] * CU[2]; *z = d[0] * CF[0] + d[1] * CF[1] + d[2] * CF[2];
    if (*z < 0.01) return 0; o->x = (LONG)(CW / 2 + CFOC * x / *z); o->y = (LONG)(CH / 2 - CFOC * y / *z); return 1;
}
static void xf(const Node *n, const double *R, const double *l, double *w) { for (int a = 0; a < 3; a++) w[a] = n->p[a] + R[a * 3] * l[0] * n->s[0] + R[a * 3 + 1] * l[1] * n->s[1] + R[a * 3 + 2] * l[2] * n->s[2]; }
static void triAdd(const double *a, const double *b, const double *c, COLORREF col, int sel) {
    double z0, z1, z2; Tri t; if (!proj(a, &t.p[0], &z0) || !proj(b, &t.p[1], &z1) || !proj(c, &t.p[2], &z2)) return;
    double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, nn[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    double L = sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]); if (L < 1e-12) return;
    double toE[3] = {CE[0] - a[0], CE[1] - a[1], CE[2] - a[2]}; if (nn[0] * toE[0] + nn[1] * toE[1] + nn[2] * toE[2] <= 0) return;   /* 뒷면 */
    static const double LI[3] = {0.35, 0.8, 0.48}; double k = 0.45 + 0.55 * fmax(0, (nn[0] * LI[0] + nn[1] * LI[1] + nn[2] * LI[2]) / L);
    t.c = RGB((int)(GetRValue(col) * k), (int)(GetGValue(col) * k), (int)(GetBValue(col) * k)); t.z = (z0 + z1 + z2) / 3; t.sel = sel;
    if (NT == CAPT) { CAPT = CAPT ? CAPT * 2 : 1024; TB = realloc(TB, sizeof(Tri) * CAPT); } TB[NT++] = t;
}
static const double CUBE[6][4][3] = {   /* 실행기의 단위 큐브와 같은 면 차례 (1 위 · 2 +X · 3 -Z · 4 -X · 5 +Z · 6 아래) */
    {{-.5, .5, -.5}, {.5, .5, -.5}, {.5, .5, .5}, {-.5, .5, .5}}, {{.5, .5, .5}, {.5, .5, -.5}, {.5, -.5, -.5}, {.5, -.5, .5}},
    {{.5, .5, -.5}, {-.5, .5, -.5}, {-.5, -.5, -.5}, {.5, -.5, -.5}}, {{-.5, .5, -.5}, {-.5, .5, .5}, {-.5, -.5, .5}, {-.5, -.5, -.5}},
    {{-.5, .5, .5}, {.5, .5, .5}, {.5, -.5, .5}, {-.5, -.5, .5}}, {{-.5, -.5, .5}, {.5, -.5, .5}, {.5, -.5, -.5}, {-.5, -.5, -.5}} };
static void nodeTris(int i) {
    Node *n = &ND[i]; double R[9]; rotMat(n->r, R); COLORREF base = hexC(n->color, RGB(220, 220, 220)); int sel = SELN >= 0 && inSel(i) && !ONLY ? (SELN == i || ND[i].par == SELN) : 0;
    for (int k = i; k >= 0 && !sel && SELN >= 0 && !ONLY; k = ND[k].par) if (k == SELN) sel = 1;
    if (!strcmp(n->kind, "sphere")) {
        COLORREF c = hexC(n->fcol[0], base); int U = 18, V = 10;
        for (int a = 0; a < V; a++) for (int b = 0; b < U; b++) {
            double P[4][3], W[4][3]; int ia[4] = {a, a + 1, a + 1, a}, ib[4] = {b, b, b + 1, b + 1};
            for (int q = 0; q < 4; q++) { double th = M_PI * ia[q] / V, ph = 2 * M_PI * ib[q] / U; P[q][0] = .5 * sin(th) * cos(ph); P[q][1] = .5 * cos(th); P[q][2] = .5 * sin(th) * sin(ph); xf(n, R, P[q], W[q]); }
            triAdd(W[0], W[2], W[1], c, sel); triAdd(W[0], W[3], W[2], c, sel);
        }
        return;
    }
    if (!strcmp(n->kind, "plane")) { double P[4][3] = {{-.5, 0, -.5}, {.5, 0, -.5}, {.5, 0, .5}, {-.5, 0, .5}}, W[4][3]; for (int q = 0; q < 4; q++) xf(n, R, P[q], W[q]); COLORREF c = hexC(n->fcol[0], base); triAdd(W[0], W[3], W[2], c, sel); triAdd(W[0], W[2], W[1], c, sel); triAdd(W[0], W[1], W[2], c, sel); triAdd(W[0], W[2], W[3], c, sel); return; }
    int isCube = !strcmp(n->kind, "cube");   /* 모델 (model:…) 은 아직 꼭짓점을 받지 않음 → 크기 상자로 */
    for (int f = 0; f < 6; f++) { double W[4][3]; for (int q = 0; q < 4; q++) xf(n, R, CUBE[f][q], W[q]); COLORREF c = isCube ? hexC(n->fcol[f], base) : RGB(150, 150, 170); triAdd(W[0], W[3], W[2], c, sel); triAdd(W[0], W[2], W[1], c, sel); }
}
static int triCmp(const void *a, const void *b) { double x = ((const Tri *)a)->z, y = ((const Tri *)b)->z; return x < y ? 1 : x > y ? -1 : 0; }
static void line3(HDC dc, const double *a, const double *b) { POINT p, q; double z; if (proj(a, &p, &z) && proj(b, &q, &z)) { MoveToEx(dc, p.x, p.y, NULL); LineTo(dc, q.x, q.y); } }
static void colliders(HDC dc) {   /* jook 몸 = 초록 선 (상자 · 공) */
    HPEN pn = CreatePen(PS_SOLID, S(2), RGB(77, 226, 180)); HGDIOBJ op = SelectObject(dc, pn);
    for (int i = 0; i < NN; i++) { Node *n = &ND[i]; if (!inSel(i) || (n->body != 1 && n->body != 2)) continue; double R[9]; rotMat(n->r, R); double c[3] = {n->p[0] + n->bo[0], n->p[1] + n->bo[1], n->p[2] + n->bo[2]};
        if (n->body == 1) { double P[8][3]; for (int k = 0; k < 8; k++) { double l[3] = {(k & 1 ? .5 : -.5) * n->bs[0], (k & 2 ? .5 : -.5) * n->bs[1], (k & 4 ? .5 : -.5) * n->bs[2]}; for (int a = 0; a < 3; a++) P[k][a] = c[a] + R[a * 3] * l[0] + R[a * 3 + 1] * l[1] + R[a * 3 + 2] * l[2]; }
            for (int k = 0; k < 8; k++) for (int b = 1; b < 8; b <<= 1) if (!(k & b)) line3(dc, P[k], P[k | b]); }
        else for (int ax = 0; ax < 3; ax++) { double prev[3]; for (int s = 0; s <= 32; s++) { double t = s * M_PI / 16, l[3] = {0, 0, 0}, w[3]; l[(ax + 1) % 3] = cos(t) * n->brad; l[(ax + 2) % 3] = sin(t) * n->brad; for (int a = 0; a < 3; a++) w[a] = c[a] + l[a]; if (s) line3(dc, prev, w); memcpy(prev, w, sizeof w); } }
    }
    SelectObject(dc, op); DeleteObject(pn);
}
static void paintPrev(HWND h, HDC dc) {
    RECT r; GetClientRect(h, &r); HBRUSH bg = CreateSolidBrush(H->color(JDH_C_DEEP)); FillRect(dc, &r, bg); DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT); HGDIOBJ of = SelectObject(dc, FN);
    if (!NN) { SetTextColor(dc, H->color(JDH_C_DIM)); RECT t = {S(12), S(12), r.right - S(12), r.bottom}; DrawTextW(dc, T(L"EMPTY"), -1, &t, DT_WORDBREAK); SelectObject(dc, of); return; }
    camSet(r.right, r.bottom); NT = 0;
    for (int i = 0; i < NN; i++) if (strcmp(ND[i].kind, "group") && inSel(i)) nodeTris(i);
    qsort(TB, NT, sizeof(Tri), triCmp);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op = SelectObject(dc, GetStockObject(DC_PEN));
    for (int i = 0; i < NT; i++) {
        if (COLV) { SetDCPenColor(dc, TB[i].c); SelectObject(dc, GetStockObject(NULL_BRUSH)); Polygon(dc, TB[i].p, 3); SelectObject(dc, GetStockObject(DC_BRUSH)); continue; }   /* 콜라이더 보기: 모델은 선만 (반투명처럼) */
        SetDCBrushColor(dc, TB[i].c); SetDCPenColor(dc, TB[i].sel ? RGB(255, 159, 67) : TB[i].c); Polygon(dc, TB[i].p, 3);
    }
    SelectObject(dc, ob); SelectObject(dc, op);
    if (COLV) colliders(dc);
    SetTextColor(dc, H->color(JDH_C_DIM)); RECT t = {S(8), r.bottom - S(22), r.right - S(8), r.bottom - S(4)}; DrawTextW(dc, T(L"HINT"), -1, &t, DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(dc, of);
}
static POINT DRAG; static int DRAGGING;
static LRESULT CALLBACK PrevProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC w = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); HDC dc = CreateCompatibleDC(w); HBITMAP bm = CreateCompatibleBitmap(w, r.right, r.bottom); HGDIOBJ ob = SelectObject(dc, bm);
        paintPrev(h, dc); BitBlt(w, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: SetCapture(h); DRAGGING = 1; DRAG.x = (short)LOWORD(lp); DRAG.y = (short)HIWORD(lp); SetFocus(h); return 0;
    case WM_MOUSEMOVE: if (DRAGGING) { int x = (short)LOWORD(lp), y = (short)HIWORD(lp); YAW -= (x - DRAG.x) * 0.01; PIT += (y - DRAG.y) * 0.01; if (PIT > 1.5) PIT = 1.5; if (PIT < -1.5) PIT = -1.5; DRAG.x = x; DRAG.y = y; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_LBUTTONUP: DRAGGING = 0; ReleaseCapture(); return 0;
    case WM_MOUSEWHEEL: DIST *= pow(0.88, GET_WHEEL_DELTA_WPARAM(wp) / 120.0); if (DIST < RAD * 0.3) DIST = RAD * 0.3; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_LBUTTONDBLCLK: YAW = 0.6; PIT = 0.45; fitView(); InvalidateRect(h, NULL, FALSE); return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

/* ---- 칸 배치 · 머리 줄 ---- */
enum { ID_ALL = 7601, ID_ONE, ID_COL };
static void layout(void) {
    RECT r; GetClientRect(SIDE, &r); MoveWindow(VW, 0, 0, r.right, r.bottom, TRUE);
    int y = S(36), bw = S(70), th = (r.bottom - y) * 2 / 5; if (th < S(80)) th = S(80);
    MoveWindow(BALL, S(8), S(6), bw, S(24), TRUE); MoveWindow(BONE, S(12) + bw, S(6), bw, S(24), TRUE); MoveWindow(BCOL, S(16) + bw * 2, S(6), bw + S(14), S(24), TRUE);
    MoveWindow(TREE, 0, y, r.right, th, TRUE); MoveWindow(PREV, 0, y + th + S(2), r.right, r.bottom - y - th - S(2), TRUE);
}
static void btnText(void) {
    wchar_t b[64]; _snwprintf(b, 64, ONLY ? L"%ls" : L"● %ls", T(L"ALL")); SetWindowTextW(BALL, b); _snwprintf(b, 64, ONLY ? L"● %ls" : L"%ls", T(L"ONE")); SetWindowTextW(BONE, b);
    _snwprintf(b, 64, COLV ? L"● %ls" : L"%ls", T(L"COL")); SetWindowTextW(BCOL, b);
}
static LRESULT CALLBACK ViewProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_ERASEBKGND: { RECT r; GetClientRect(h, &r); HBRUSH b = CreateSolidBrush(H->color(JDH_C_PANEL)); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1; }
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); SetBkMode(dc, TRANSPARENT); HGDIOBJ of = SelectObject(dc, FB); SetTextColor(dc, H->color(JDH_C_DIM));
        RECT t = {S(16) + S(70) * 3 + S(24), S(6), r.right - S(8), S(30)}; DrawTextW(dc, SRC[0] ? SRC : L"ModelList", -1, &t, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); SelectObject(dc, of); EndPaint(h, &ps); return 0; }
    case WM_COMMAND:
        if (LOWORD(wp) == ID_ALL || LOWORD(wp) == ID_ONE) { ONLY = LOWORD(wp) == ID_ONE; btnText(); fitView(); InvalidateRect(PREV, NULL, FALSE); return 0; }
        if (LOWORD(wp) == ID_COL) { COLV = !COLV; btnText(); InvalidateRect(PREV, NULL, FALSE); return 0; }
        break;
    case WM_NOTIFY: { NMHDR *nh = (NMHDR *)lp; if (nh->hwndFrom == TREE && nh->code == TVN_SELCHANGEDW) { NMTREEVIEWW *tv = (NMTREEVIEWW *)lp; SELN = (int)tv->itemNew.lParam; if (ONLY) fitView(); InvalidateRect(PREV, NULL, FALSE); } break; }
    }
    return DefWindowProcW(h, m, wp, lp);
}
static LRESULT CALLBACK SideProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    LRESULT r = CallWindowProcW(OLDSIDE, h, m, wp, lp);
    if (m == WM_SIZE && VW) layout();
    return r;
}
static void toggle(void *ud) { (void)ud; if (H->sideOn) H->sideOn(SIDE, !H->sideShown(SIDE)); }

/* ---- Emulator 가 부름 (GetProcAddress) — 글 = 실행기 「model id」 의 답 (UTF-8 · 첫 줄 ok) · from = 보일 이름 ---- */
JDH_PLUGIN int modellist_open(const char *text, const wchar_t *from) {
    if (!H || !text) return 0;
    if (strncmp(text, "ok", 2)) return 0;
    _snwprintf(SRC, 200, T(L"FROM"), from ? from : L""); SRC[199] = 0;
    int n = loadText(text); if (H->sideOn) H->sideOn(SIDE, 1); layout(); InvalidateRect(VW, NULL, TRUE);
    if (n && ND[0].ti) TreeView_SelectItem(TREE, ND[0].ti);
    wchar_t lg[300]; _snwprintf(lg, 300, T(L"LOG_OPEN"), SRC, n); lg[299] = 0; H->log(lg);
    return n;
}

static void onEvent(int ev, const wchar_t *arg, void *ud) { (void)arg; (void)ud; if (ev == JDH_EV_THEME) { TreeView_SetBkColor(TREE, H->color(JDH_C_PANEL)); TreeView_SetTextColor(TREE, H->color(JDH_C_TEXT)); InvalidateRect(VW, NULL, TRUE); InvalidateRect(PREV, NULL, FALSE); } }
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (h->api < 2 || !h->side) { if (h->log) h->log(L"[ModelList] 이 Dev. 에는 오른쪽 사이드바가 없습니다 (0.9.3c 부터)"); return 0; }
    H = h;
    { HDC d = GetDC(NULL); DPI = GetDeviceCaps(d, LOGPIXELSY); ReleaseDC(NULL, d); if (DPI < 96) DPI = 96; }
    FN = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FB = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SIDE = h->side(L"ModelList", L"◆"); if (!SIDE) return 0;
    HINSTANCE hi = GetModuleHandleW(NULL);
    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = ViewProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"JBModelListView"; RegisterClassExW(&wc);
    wc.lpfnWndProc = PrevProc; wc.lpszClassName = L"JBModelListPrev"; wc.style = CS_DBLCLKS; RegisterClassExW(&wc);
    VW = CreateWindowExW(0, L"JBModelListView", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 10, 10, SIDE, NULL, hi, NULL);
    BALL = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, VW, (HMENU)ID_ALL, hi, NULL);
    BONE = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, VW, (HMENU)ID_ONE, hi, NULL);
    BCOL = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, VW, (HMENU)ID_COL, hi, NULL);
    TREE = CreateWindowExW(0, WC_TREEVIEWW, L"", WS_CHILD | WS_VISIBLE | TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS | TVS_SHOWSELALWAYS, 0, 0, 10, 10, VW, NULL, hi, NULL);
    PREV = CreateWindowExW(0, L"JBModelListPrev", L"", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, VW, NULL, hi, NULL);
    SendMessageW(BALL, WM_SETFONT, (WPARAM)FN, FALSE); SendMessageW(BONE, WM_SETFONT, (WPARAM)FN, FALSE); SendMessageW(BCOL, WM_SETFONT, (WPARAM)FN, FALSE); SendMessageW(TREE, WM_SETFONT, (WPARAM)FN, FALSE);
    TreeView_SetBkColor(TREE, h->color(JDH_C_PANEL)); TreeView_SetTextColor(TREE, h->color(JDH_C_TEXT));
    btnText();
    OLDSIDE = (WNDPROC)SetWindowLongPtrW(SIDE, GWLP_WNDPROC, (LONG_PTR)SideProc);
    layout();
    h->command(T(L"MENU"), L"Ctrl+Shift+M", toggle, NULL);
    h->on(onEvent, NULL);
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) { free(ND); free(TB); DeleteObject(FN); DeleteObject(FB); }
