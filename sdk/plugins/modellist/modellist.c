/* ModelList — 모델 · 묶음 만들기 · 보기 (JawBreaker Dev. 공식 플러그인 · API II + 오른쪽 사이드바 · 0.9.6b 시범적 기능)
 *
 *   오른쪽 도구 창 줄의 ◆ (또는 Ctrl+Shift+M) 로 펼침 — 실행기 없이 모델만 따로 그림
 *   Emulator 와 이어짐: Emulator 「편집」 에서 3D 오브젝트 · 묶음을 고르고 「ModelList」 를 누르면
 *     실행 중인 게임에서 그 모델 (묶음이면 하위 묶음 · 부분 전부 · 면 색 · 텍스쳐 경로 · jook 몸) 을 받아 여기에 보임
 *     (Emulator 가 이 DLL 의 modellist_open(글) 을 부름 · 글 = 실행기 편집 채널 「model id」 의 답 · runtime/src/gfx.c emuModel)
 *   머리 1 줄 = 전체 · 이것만 · 콜라이더 (모델은 선만 · jook 몸은 초록 선) · □ (전체화면 · 프로젝트 창 · 로그까지 덮음)
 *   머리 2 줄 = 큐브 · 공 · 판 · 다각형 (N각기둥 = setMesh) · 묶기 (체크한 노드 → 새 묶음) · 풀기 · 지우기
 *   머리 3 줄 = 복사 (코드) · 붙여넣기 (코드 → 노드) · 열기 (.jb) · 저장 (경로를 고름)
 *   가운데 = 묶음 트리 (체크 = 묶을 것) · 고른 노드의 칸 (id · 위치 · 돌림 · 크기 · 색 · 면 · 몸 · 무게 중심 · 변)
 *   아래 = 미리보기 (끌기 = 돌려 보기 · 누르기 = 고르기 · 휠 · 두 번 누르기 = 처음 시점 · 그림 파일을 면에 끌어 놓기 = 텍스쳐)
 *   묶음 = jook.groupizeObj (부분마다 몸이 있어야 함 → 없으면 코드에 모양대로 setBox · setBall 을 넣음)
 *     묶음의 위치 = 무게 중심 (부분 부피로 가중 · 실행기와 같음) · 묶음을 옮기기 · 돌리기 · 크기 = 부분 전부를 그 점 둘레로
 *     피벗 = 부분의 「무게 중심」 칸 (jook.setCenter · 몸 가운데 기준) — 묶음의 무게 중심도 따라 바뀜
 *   코드 읽기: 같은 파일의 func 을 펼쳐 읽음 (fnexpand.h · 인자 · var 값을 셈 · 실행 중에만 아는 값은 그대로)
 *   Ctrl+Z = 되돌리기 (30 번) · 실행기 · 프로젝트 파일은 바꾸지 않음 (저장 · 복사로만 밖에 나감)
 *
 *   만들기: jdh plugin build sdk/plugins/modellist → jdh plugin pack sdk/plugins/modellist
 */
#include "jdh_plugin.h"
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <wchar.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "../../../runtime/src/shapes.h"   /* (0.9.8) 부드러운 모델링 — 실행기와 같은 코드로 미리 보기 */

/* (0.10.0) LayerCake = 같은 소스를 -DLAYERCAKE 로 만든 2D 전용 판 (DisPlayer · colliders · 레이어) — 따로 설치 (ModelList 의 2D 모드는 그대로) */
#ifdef LAYERCAKE
#define PL_ID L"layercake"
#define PL_NAME L"LayerCake"
#define PL_ICON L"\u25A4"
#define PL_KEY L"Ctrl+Shift+L"
#define PL_CLS(x) L"JBLayerCake" x
#define LAYERCAKE_ON 1
#else
#define PL_ID L"modellist"
#define PL_NAME L"ModelList"
#define PL_ICON L"\u25C6"
#define PL_KEY L"Ctrl+Shift+M"
#define PL_CLS(x) L"JBModelList" x
#define LAYERCAKE_ON 0
#endif
static const JdhHost *H;
static const wchar_t *T(const wchar_t *key) { return jdhTr(H, PL_ID, key, key); }
static HWND SIDE, VW, PREV; static WNDPROC OLDSIDE;
static HFONT FN, FB; static int DPI = 96;
static int S(int v) { return MulDiv(v, DPI, 96); }

/* ---- 모델 (세계 좌표 · 실행기의 값 그대로) ---- */
#define MV 160
#define MF 160
typedef struct {
    char id[64], kind[48], color[8]; int par, body, sides, nograv, chk; double rest;   /* rest = 탄성계수 (setBox · setBall 넷째) · nograv = 다섯째가 false */
    double p[3], r[3], s[3], bs[3], brad, bo[3], cm[3];
    char fcol[6][8], tex[6][200];
    int nv, nf; float v[MV][3]; short f[MF][8]; unsigned char fk[MF];   /* 다각형 (setMesh) · 면 번호는 0 부터 · 넷째 -1 = 삼각형 · fk = 면의 꼭짓점 수 (setSurface · 0 = setMesh 규칙) */
    int hid; char shp[16]; double prm[4]; int npr, smo, nbl, res, ncv; float bl[32][4], cv[8][3];   /* (0.9.8) shp = setShape 도형 · prm = 값 (npr 개) · smo = setSmooth + 2 (0 = 부르지 않음) · bl = 메타볼 [x y z r] · 회전체 [반지름 높이] (nbl 개) · res = 촘촘함 · 둘레 칸 · cv = 면 곡선 [면 높이 이징] (setFaceCurve · ncv 개 · 차례대로) */
    int layer;   /* (0.10.0) 2D 레이어 (dis.setObjLayer · 클수록 위) */
    HTREEITEM ti;
} Node;
static Node *ND; static int NN, CAPN, SELN = -1, ONLY, COLV, FULL, FACE;   /* FACE = 색 칸이 바꿀 면 (0 = 전체 · 1 ~ 6) */
static wchar_t SRC[200];   /* 어디서 받았는지 (머리 줄) */
static int GDRAG = -1;   /* 끄는 손잡이 축 */
static int MOD, MAXS = -1, KHELP, MOWN; static double MZ = 1; static wchar_t MNUM[24];   /* (0.9.9 Blender 단축키) MOD = 'G' · 'R' · 'S' 마우스로 바로 바꾸는 중 · MAXS = 축 (-1 = 자유) · KHELP = F1 단축키 표 */
static int DIM2;   /* 2D 모드 (DisPlayer · colliders — 사각형 · 원 · 다각형 · 정면 평면 보기 · 늘 전체화면) */
static int is2k(const char *k) { return !strcmp(k, "rect") || !strcmp(k, "circle") || !strcmp(k, "plg"); }
static double YAW = 0.6, PIT = 0.45, DIST = 0, CEN[3], RAD = 1;
static int isGroup(int i) { return !strcmp(ND[i].kind, "group"); }

static void rotMat(const double *rot, double *R) {   /* 실행기와 같은 차례 (Ry · Rx · Rz · 도) */
    double d = M_PI / 180, x = rot[0] * d, y = rot[1] * d, z = rot[2] * d, cx = cos(x), sx = sin(x), cy = cos(y), sy = sin(y), cz = cos(z), sz = sin(z);
    double A[9] = {cy, sy * sx, sy * cx, 0, cx, -sx, -sy, cy * sx, cy * cx}, Z[9] = {cz, -sz, 0, sz, cz, 0, 0, 0, 1};
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) R[i * 3 + j] = A[i * 3] * Z[j] + A[i * 3 + 1] * Z[3 + j] + A[i * 3 + 2] * Z[6 + j];
}
static void matEuler(const double *R, double *o) {   /* rotMat 의 거꾸로 (도) */
    double sx = -R[5]; if (sx > 1) sx = 1; if (sx < -1) sx = -1; double d = 180 / M_PI;
    o[0] = asin(sx) * d;
    if (fabs(sx) < 0.99999) { o[1] = atan2(R[2], R[8]) * d; o[2] = atan2(R[3], R[4]) * d; } else { o[1] = atan2(-R[6], R[0]) * d; o[2] = 0; }
    for (int a = 0; a < 3; a++) { o[a] = round(o[a] * 1e4) / 1e4; if (o[a] == 0) o[a] = 0; }
}
static void mul3(const double *A, const double *B, double *C) { double t[9]; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) t[i * 3 + j] = A[i * 3] * B[j] + A[i * 3 + 1] * B[3 + j] + A[i * 3 + 2] * B[6 + j]; memcpy(C, t, sizeof t); }
static COLORREF hexC(const char *h, COLORREF def) {
    if (!h || h[0] != '#') return def; unsigned v = 0; int n = 0; for (const char *q = h + 1; *q && n < 6 && isxdigit((unsigned char)*q); q++, n++) { int c = *q; v = v * 16 + (c >= 'a' ? c - 'a' + 10 : c >= 'A' ? c - 'A' + 10 : c - '0'); }
    if (n == 3) return RGB(((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17);
    return n == 6 ? RGB(v >> 16, (v >> 8) & 255, v & 255) : def;
}
static int inSel(int i) { if (!ONLY || SELN < 0) return 1; for (int k = i; k >= 0; k = ND[k].par) if (k == SELN) return 1; return 0; }
static int vis(int i) { if (!inSel(i)) return 0; for (int k = i; k >= 0; k = ND[k].par) if (ND[k].hid) return 0; return 1; }   /* (0.9.9) H 로 숨긴 것은 그리기 · 고르기 · 맞춰 보기에서 뺌 (코드에는 그대로) */
static int under(int i, int g) { for (int k = ND[i].par; k >= 0; k = ND[k].par) if (k == g) return 1; return 0; }
static int findN(const char *id) { for (int i = 0; i < NN; i++) if (!strcmp(ND[i].id, id)) return i; return -1; }
static Node *addNode(void) { if (NN == CAPN) { CAPN = CAPN ? CAPN * 2 : 32; ND = realloc(ND, sizeof(Node) * CAPN); } Node *d = &ND[NN++]; memset(d, 0, sizeof *d); d->par = -1; d->s[0] = d->s[1] = d->s[2] = 1; return d; }

/* ---- 되돌리기 (노드 배열 통째로) ---- */
typedef struct { Node *n; int nn; } Snap;
static Snap UNDO[30], REDO[30]; static int NU, NR;
static void snapTo(Snap *st, int *n) {
    if (*n == 30) { free(st[0].n); memmove(st, st + 1, sizeof(Snap) * 29); (*n)--; }
    st[*n].n = malloc(sizeof(Node) * (NN ? NN : 1)); memcpy(st[*n].n, ND, sizeof(Node) * NN); st[*n].nn = NN; (*n)++;
}
static void snap(void) { snapTo(UNDO, &NU); while (NR) free(REDO[--NR].n); }   /* 새로 바꾸면 다시 실행 목록은 비움 (0.9.9) */

/* ---- 묶음의 무게 중심 (부분 부피 가중 · 실행기 jook 묶음과 같음) ---- */
static double vol(const Node *n) {
    if (n->body == 2) return 4.0 / 3 * M_PI * n->brad * n->brad * n->brad;
    if (n->body == 1) return fabs(n->bs[0] * n->bs[1] * n->bs[2]);
    if (!strcmp(n->kind, "sphere")) return M_PI / 6 * fabs(n->s[0] * n->s[1] * n->s[2]);
    return fabs(n->s[0] * n->s[1] * n->s[2]) + 1e-9;
}
static void partCm(const Node *n, double *o) { double R[9]; rotMat(n->r, R);
    if (is2k(n->kind)) { double l[3] = {n->bo[0] + n->cm[0], n->bo[1] + n->cm[1], 0}; for (int a = 0; a < 3; a++) o[a] = n->p[a] + R[a * 3] * l[0] + R[a * 3 + 1] * l[1]; return; }   /* 2D: 콜라이더 간격도 같이 돎 (실행기 colCom) */
    for (int a = 0; a < 3; a++) o[a] = n->p[a] + n->bo[a] + R[a * 3] * n->cm[0] + R[a * 3 + 1] * n->cm[1] + R[a * 3 + 2] * n->cm[2]; }
static void groupsCm(void) {
    for (int g = NN - 1; g >= 0; g--) { if (!isGroup(g)) continue; double m = 0, c[3] = {0, 0, 0};
        for (int i = 0; i < NN; i++) if (!isGroup(i) && under(i, g)) { double w = vol(&ND[i]), q[3]; partCm(&ND[i], q); m += w; for (int a = 0; a < 3; a++) c[a] += w * q[a]; }
        if (m > 0) for (int a = 0; a < 3; a++) ND[g].p[a] = round(c[a] / m * 1e4) / 1e4; }
}

/* ---- 다각형: N각기둥 (지름 1 · 높이 1 · 밖에서 볼 때 시계 반대) ---- */
static void prism(Node *n, int sides) {
    if (sides < 3) sides = 3; if (sides > 32) sides = 32; n->sides = sides; n->nv = 2 * sides + 2; n->nf = 3 * sides;
    for (int i = 0; i < sides; i++) { double t = 2 * M_PI * i / sides; float x = (float)(0.5 * cos(t)), z = (float)(0.5 * sin(t));
        n->v[i][0] = x; n->v[i][1] = .5f; n->v[i][2] = z; n->v[sides + i][0] = x; n->v[sides + i][1] = -.5f; n->v[sides + i][2] = z; }
    int ct = 2 * sides, cb = ct + 1; n->v[ct][0] = n->v[ct][2] = 0; n->v[ct][1] = .5f; n->v[cb][0] = n->v[cb][2] = 0; n->v[cb][1] = -.5f;
    for (int i = 0; i < sides; i++) { int j = (i + 1) % sides; short *q;
        q = n->f[i]; q[0] = i; q[1] = j; q[2] = sides + j; q[3] = sides + i;
        q = n->f[sides + i]; q[0] = ct; q[1] = j; q[2] = i; q[3] = -1;
        q = n->f[2 * sides + i]; q[0] = cb; q[1] = sides + i; q[2] = sides + j; q[3] = -1; }
}

static void plg2(Node *n, int k) {   /* 2D 다각형 기본 꼴: 3 = 삼각형 · 4 = 사다리꼴 (꼭짓점 = 감싸는 사각형 기준 -0.5 ~ 0.5) */
    static const float T3[3][2] = {{0, .5f}, {-.5f, -.5f}, {.5f, -.5f}}, T4[4][2] = {{-.5f, -.5f}, {.5f, -.5f}, {.3f, .5f}, {-.3f, .5f}};
    if (k < 3) k = 3; if (k > 4) k = 4; n->nv = n->sides = k; for (int q = 0; q < k; q++) { n->v[q][0] = k == 3 ? T3[q][0] : T4[q][0]; n->v[q][1] = k == 3 ? T3[q][1] : T4[q][1]; n->v[q][2] = 0; }
}
/* ---- (0.9.8) 부드러운 모델링: 도형 (setShape) · 회전체 (setLathe) · 메타볼 (setBlob) · 직접 만든 면 (setSurface) ---- */
#define NSHK 12
static const char *SHK[NSHK] = {"cylinder", "cone", "pyramid", "capsule", "torus", "hemisphere", "wedge", "icosphere", "stairs", "tube", "arch", "roundbox"};
static const wchar_t *SHKEY[NSHK] = {L"SH_CYLINDER", L"SH_CONE", L"SH_PYRAMID", L"SH_CAPSULE", L"SH_TORUS", L"SH_HEMI", L"SH_WEDGE", L"SH_ICO", L"SH_STAIRS", L"SH_TUBE", L"SH_ARCH", L"SH_RBOX"};
static const double SHD[NSHK] = {24, 24, 4, 12, 24, 12, 0, 2, 5, 24, 16, 0.12};   /* 첫 값의 기본 (값을 안 줬을 때 코드에 씀 · oje.c m3_shape 와 같음) */
static int shkIndex(const char *s) { for (int i = 0; i < NSHK; i++) if (!strcmp(SHK[i], s)) return i; return -1; }
static int isShapeK(const char *k) { return !strcmp(k, "shape") || !strcmp(k, "lathe") || !strcmp(k, "blob") || !strcmp(k, "surface"); }
static int hasPts(const Node *n) { return !strcmp(n->kind, "lathe") || !strcmp(n->kind, "blob"); }
static void shapeBuild(const char *k, const double *prm, int np, ShPM *pm) {   /* oje.c m3_shape 와 같은 기본값 */
    double p[4]; for (int i = 0; i < 4; i++) p[i] = i < np ? prm[i] : NAN;
    #define PI_(i, d) (isfinite(p[i]) ? (int)p[i] : (d))
    #define PD_(i, d) (isfinite(p[i]) ? p[i] : (d))
    if (!strcmp(k, "cylinder")) shCylinder(pm, PI_(0, 24));
    else if (!strcmp(k, "cone")) shCone(pm, PI_(0, 24));
    else if (!strcmp(k, "pyramid")) shPyramid(pm, PI_(0, 4));
    else if (!strcmp(k, "capsule")) shCapsule(pm, PI_(0, 12), PD_(1, 0.5));
    else if (!strcmp(k, "torus")) shTorus(pm, PI_(0, 24), PI_(1, 12), PD_(2, 0.4));
    else if (!strcmp(k, "hemisphere")) shHemisphere(pm, PI_(0, 12));
    else if (!strcmp(k, "wedge")) shWedge(pm);
    else if (!strcmp(k, "icosphere")) shIcosphere(pm, PI_(0, 2));
    else if (!strcmp(k, "stairs")) shStairs(pm, PI_(0, 5));
    else if (!strcmp(k, "tube")) shTube(pm, PI_(0, 24), PD_(1, 0.25));
    else if (!strcmp(k, "arch")) shArch(pm, PI_(0, 16), PD_(1, 0.3));
    else if (!strcmp(k, "roundbox")) shRoundBox(pm, PD_(0, 0.12), PI_(1, 3));
    #undef PI_
    #undef PD_
}
static void hexPrism(Node *n) {   /* 직접 만든 면의 처음 꼴: 육각기둥 (위 · 아래 = 육각형 면 하나) */
    n->nv = 12; n->nf = 8; memset(n->fk, 0, sizeof n->fk);
    for (int i = 0; i < 6; i++) { double t = M_PI / 3 * i; for (int h = 0; h < 2; h++) { n->v[h * 6 + i][0] = (float)(0.5 * cos(t)); n->v[h * 6 + i][1] = h ? -.5f : .5f; n->v[h * 6 + i][2] = (float)(0.5 * sin(t)); } }
    for (int i = 0; i < 6; i++) { int j = (i + 1) % 6; short *q = n->f[i]; q[0] = i; q[1] = j; q[2] = 6 + j; q[3] = 6 + i; n->fk[i] = 4; }
    for (int i = 0; i < 6; i++) { n->f[6][i] = (short)(5 - i); n->f[7][i] = (short)(6 + i); } n->fk[6] = n->fk[7] = 6;
}
enum { A_CUBE, A_BALL, A_PLANE, A_POLY, A_GROUP, A_UNGROUP, A_DEL, A_COPY, A_PASTE, A_OPEN, A_SAVE, A_ALL, A_ONE, A_COL,
       A_SH0, A_LATHE = A_SH0 + NSHK, A_BLOB, A_SURF, A_FLAT, A_SMOOTH, A_SUB1, A_SUB2, A_SUB3, A_TOMESH, A_PTADD, A_PTDEL, A_CURVE, A_CVDEL, A_PCD };   /* (0.9.8) 도형 12 · 곡면 · 다듬기 · 점 */
static int PTI;   /* 고른 점 (회전체 옆모양 · 메타볼 공) */
struct ShPM_; static int nodePM(const Node *n, ShPM *pm, int preview); static int smoLevel(const Node *n);
/* ---- 받은 글 (실행기 「model id」) → 노드 ---- */
static void fitView(void) {
    double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300}; int any = 0;
    for (int i = 0; i < NN; i++) { if (isGroup(i) || !vis(i)) continue; any = 1;
        double e = DIM2 ? fmax(fabs(ND[i].s[0]), fabs(ND[i].s[1])) * 0.71 : fmax(fabs(ND[i].s[0]), fmax(fabs(ND[i].s[1]), fabs(ND[i].s[2]))) * 0.87;
        for (int a = 0; a < 3; a++) { lo[a] = fmin(lo[a], ND[i].p[a] - e); hi[a] = fmax(hi[a], ND[i].p[a] + e); } }
    if (DIM2 && any) { lo[2] = hi[2] = 0; }
    if (!any) { CEN[0] = CEN[1] = CEN[2] = 0; RAD = DIM2 ? 150 : 1; } else { RAD = 0; for (int a = 0; a < 3; a++) { CEN[a] = (lo[a] + hi[a]) / 2; RAD = fmax(RAD, (hi[a] - lo[a]) / 2); } if (RAD < 0.1) RAD = 0.1; }
    DIST = RAD * 2.6;
}
static void treeBuild(void);
static void propLoad(void);
static void refresh(int tree) { if (tree) treeBuild(); propLoad(); InvalidateRect(PREV, NULL, FALSE); }
static void layerStep(int d);
static void kBoneLine(int reset, const char *a, const char *b, double k);
static int loadText(const char *txt) {
    NN = 0; SELN = -1; kBoneLine(1, NULL, NULL, 0);
    for (const char *ln = txt; ln && *ln; ) {
        const char *e = strchr(ln, '\n'); size_t L = e ? (size_t)(e - ln) : strlen(ln); char b[1200]; if (L > sizeof b - 1) L = sizeof b - 1; memcpy(b, ln, L); b[L] = 0; if (L && b[L - 1] == '\r') b[L - 1] = 0;
        char *f[16]; int n = 0; for (char *q = b; q && n < 16; ) { f[n++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
        if (n >= 14 && !strcmp(f[0], "node")) {
            Node *d = addNode();
            snprintf(d->id, sizeof d->id, "%s", f[1]); snprintf(d->kind, sizeof d->kind, "%s", f[2]); d->par = f[3][0] ? findN(f[3]) : -1;
            sscanf(f[4], "%lf %lf %lf", &d->p[0], &d->p[1], &d->p[2]); sscanf(f[5], "%lf %lf %lf", &d->r[0], &d->r[1], &d->r[2]); sscanf(f[6], "%lf %lf %lf", &d->s[0], &d->s[1], &d->s[2]);
            if (!strncmp(d->kind, "shape:", 6)) { snprintf(d->shp, sizeof d->shp, "%s", d->kind + 6); snprintf(d->kind, sizeof d->kind, "shape"); }   /* (0.9.8) setShape */
            snprintf(d->color, sizeof d->color, "%s", f[7]); d->body = atoi(f[8]); sscanf(f[9], "%lf %lf %lf", &d->bs[0], &d->bs[1], &d->bs[2]); d->rest = 0.3; d->brad = atof(f[10]); sscanf(f[11], "%lf %lf %lf", &d->bo[0], &d->bo[1], &d->bo[2]);
        } else if (n >= 3 && !strcmp(f[0], "bone")) kBoneLine(0, f[1], f[2], n >= 4 ? atof(f[3]) : 1);   /* (0.9.8) 실행 중인 게임의 뼈 (kef.setBone) */
        else if (n >= 5 && !strcmp(f[0], "prm")) { int k = findN(f[1]); if (k >= 0) { Node *d = &ND[k]; d->npr = sscanf(f[3], "%lf %lf %lf %lf", &d->prm[0], &d->prm[1], &d->prm[2], &d->prm[3]); if (d->npr < 0) d->npr = 0; if (d->npr > atoi(f[2])) d->npr = atoi(f[2]); d->smo = atoi(f[4]); } }   /* (0.9.8) 도형 값 · 다듬기 */
        else if (n >= 3 && !strcmp(f[0], "mv")) { int k = findN(f[1]); if (k >= 0 && ND[k].nv < MV) { Node *d = &ND[k]; sscanf(f[2], "%f %f %f", &d->v[d->nv][0], &d->v[d->nv][1], &d->v[d->nv][2]); d->nv++; } }   /* (0.9.8) 회전체 · 직접 만든 면의 꼭짓점 */
        else if (n >= 3 && !strcmp(f[0], "mf")) { int k = findN(f[1]); if (k >= 0 && ND[k].nf < MF) { Node *d = &ND[k]; int c = 0, x; char *q = f[2], *e; while (c < 8 && (x = (int)strtol(q, &e, 10), e != q)) { d->f[d->nf][c++] = (short)x; q = e; } if (c >= 3) { for (int z = c; z < 8; z++) d->f[d->nf][z] = -1; d->fk[d->nf++] = (unsigned char)c; } } }
        else if (n >= 5 && !strcmp(f[0], "face")) { int k = findN(f[1]), j = atoi(f[2]) - 1; if (k >= 0 && j >= 0 && j < 6) { snprintf(ND[k].fcol[j], 8, "%s", f[4]); if (n >= 6) snprintf(ND[k].tex[j], 200, "%s", f[5]); } }
        ln = e ? e + 1 : NULL;
    }
    NU = 0; fitView(); refresh(1);
    return NN;
}

/* ================= 코드 ↔ 노드 ================= */
static void aliasOf(const wchar_t *txt, const wchar_t *lib, const char *def, char *o, int on) {   /* Use <lib> call <별칭>; (지금 탭) */
    snprintf(o, on, "%s", def); if (!txt) return;
    for (const wchar_t *q = txt; (q = wcsstr(q, lib)); q++) {
        const wchar_t *b = q; while (b > txt && (b[-1] == L' ' || b[-1] == L'\t')) b--; if (b - 3 < txt || _wcsnicmp(b - 3, L"use", 3)) continue;
        const wchar_t *c = wcsstr(q, L"call"); const wchar_t *nl = wcschr(q, L'\n'); if (!c || (nl && c > nl)) continue;
        c += 4; while (*c == L' ') c++; int k = 0; while (k < on - 1 && (iswalnum(*c) || *c == L'_')) o[k++] = (char)*c++; o[k] = 0; if (!k) snprintf(o, on, "%s", def); return;
    }
}
typedef struct { char *s; size_t n, cap; } Buf;
static void bput(Buf *b, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); char t[4096]; int k = vsnprintf(t, sizeof t, fmt, ap); va_end(ap); if (k < 0) return; if (k >= (int)sizeof t) k = sizeof t - 1;
    if (b->n + k + 1 > b->cap) { b->cap = (b->n + k + 1) * 2; b->s = realloc(b->s, b->cap); } memcpy(b->s + b->n, t, k); b->n += k; b->s[b->n] = 0;
}
static const char *g3(const double *v, char *o) { snprintf(o, 96, "[%g, %g, %g]", fabs(v[0]) < 1e-9 ? 0 : v[0], fabs(v[1]) < 1e-9 ? 0 : v[1], fabs(v[2]) < 1e-9 ? 0 : v[2]); return o; }
static int imgSize(const wchar_t *path, int *w, int *h) {   /* png · jpg · gif · bmp 의 크기 (텍스쳐 칸 [0, 0] ~ [w, h]) */
    FILE *f = _wfopen(path, L"rb"); if (!f) return 0; unsigned char b[64]; size_t n = fread(b, 1, sizeof b, f); int ok = 0; *w = *h = 0;
    if (n >= 24 && !memcmp(b, "\x89PNG", 4)) { *w = b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19]; *h = b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23]; ok = 1; }
    else if (n >= 10 && !memcmp(b, "GIF", 3)) { *w = b[6] | b[7] << 8; *h = b[8] | b[9] << 8; ok = 1; }
    else if (n >= 26 && b[0] == 'B' && b[1] == 'M') { *w = b[18] | b[19] << 8 | b[20] << 16 | b[21] << 24; int hh = b[22] | b[23] << 8 | b[24] << 16 | b[25] << 24; *h = hh < 0 ? -hh : hh; ok = 1; }
    else if (n >= 4 && b[0] == 0xFF && b[1] == 0xD8) { fseek(f, 2, SEEK_SET);
        for (;;) { int c = fgetc(f); if (c != 0xFF) break; int m = fgetc(f); while (m == 0xFF) m = fgetc(f); if (m < 0) break; int hi = fgetc(f), lo = fgetc(f); int L = hi << 8 | lo; if (L < 2) break;
            if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) { fgetc(f); int a = fgetc(f), bb = fgetc(f), c2 = fgetc(f), d = fgetc(f); *h = a << 8 | bb; *w = c2 << 8 | d; ok = 1; break; }
            fseek(f, L - 2, SEEK_CUR); } }
    fclose(f); return ok && *w > 0 && *h > 0;
}
static void texName(const char *path, char *o, int on) {   /* 파일 이름 (확장자 빼고) → importFile 이름 */
    const char *b = path; for (const char *q = path; *q; q++) if (*q == '/' || *q == '\\') b = q + 1;
    int k = 0; for (const char *q = b; *q && *q != '.' && k < on - 1; q++) o[k++] = isalnum((unsigned char)*q) || (unsigned char)*q >= 0x80 ? *q : '_'; o[k] = 0; if (!k) snprintf(o, on, "tex");
}
static void emitPart(Buf *b, int i, const char *oj, const char *jk, const char *mg, int grouped) {
    Node *n = &ND[i]; char a[96], c[96];
    const char *col = n->color[0] ? n->color : "#d0d0d0";
    if (!strcmp(n->kind, "cube")) bput(b, "%s.setCube(%s, %s, \"%s\", \"%s\");\r\n", oj, g3(n->p, a), g3(n->s, c), n->id, col);
    else if (!strcmp(n->kind, "sphere")) bput(b, "%s.setSphere(%s, %s, \"%s\", \"%s\");\r\n", oj, g3(n->p, a), g3(n->s, c), n->id, col);
    else if (!strcmp(n->kind, "plane")) { double s2[3] = {n->s[0], 0, n->s[2]}; bput(b, "%s.setPlane(%s, %s, \"%s\", \"%s\");\r\n", oj, g3(n->p, a), g3(s2, c), n->id, col); }
    else if (!strcmp(n->kind, "mesh") && n->nv) {
        bput(b, "%s.setMesh(%s, %s, \"%s\", [", oj, g3(n->p, a), g3(n->s, c), n->id);
        for (int k = 0; k < n->nv; k++) bput(b, "%s[%g, %g, %g]", k ? ", " : "", n->v[k][0], n->v[k][1], n->v[k][2]);
        bput(b, "], [");
        for (int k = 0; k < n->nf; k++) { bput(b, "%s[%d, %d, %d", k ? ", " : "", n->f[k][0] + 1, n->f[k][1] + 1, n->f[k][2] + 1); if (n->f[k][3] >= 0) bput(b, ", %d", n->f[k][3] + 1); bput(b, "]"); }
        bput(b, "], \"%s\");\r\n", col);
    } else if (!strncmp(n->kind, "model:", 6)) bput(b, "%s.setModel(%s, %s, \"%s\", \"%s\");\r\n", oj, g3(n->p, a), g3(n->s, c), n->id, n->kind + 6);
    else if (!strcmp(n->kind, "shape")) { int k = shkIndex(n->shp); char pv[160]; if (n->npr <= 0) snprintf(pv, sizeof pv, "%g", k >= 0 ? SHD[k] : 0); else if (n->npr == 1) snprintf(pv, sizeof pv, "%g", n->prm[0]); else { int L = snprintf(pv, sizeof pv, "["); for (int q = 0; q < n->npr && q < 4; q++) L += snprintf(pv + L, sizeof pv - L, "%s%g", q ? ", " : "", n->prm[q]); snprintf(pv + L, sizeof pv - L, "]"); }
        bput(b, "%s.setShape(%s, %s, \"%s\", \"%s\", %s, \"%s\");\r\n", oj, g3(n->p, a), g3(n->s, c), n->id, n->shp, pv, col); }
    else if (hasPts(n) && n->nbl) { int bl = !strcmp(n->kind, "blob");
        bput(b, "%s.%s(%s, %s, \"%s\", [", oj, bl ? "setBlob" : "setLathe", g3(n->p, a), g3(n->s, c), n->id);
        for (int k = 0; k < n->nbl; k++) { if (bl) bput(b, "%s[%g, %g, %g, %g]", k ? ", " : "", n->bl[k][0], n->bl[k][1], n->bl[k][2], n->bl[k][3]); else bput(b, "%s[%g, %g]", k ? ", " : "", n->bl[k][0], n->bl[k][1]); }
        bput(b, "], %d, \"%s\");\r\n", n->res, col); }
    else if (!strcmp(n->kind, "surface") && n->nv && n->nf) {
        bput(b, "%s.setSurface(%s, %s, \"%s\", [", oj, g3(n->p, a), g3(n->s, c), n->id);
        for (int k = 0; k < n->nv; k++) bput(b, "%s[%g, %g, %g]", k ? ", " : "", n->v[k][0], n->v[k][1], n->v[k][2]);
        bput(b, "], [");
        for (int k = 0; k < n->nf; k++) { int m = n->fk[k] ? n->fk[k] : n->f[k][3] >= 0 ? 4 : 3; bput(b, "%s[", k ? ", " : ""); for (int q = 0; q < m; q++) bput(b, "%s%d", q ? ", " : "", n->f[k][q] + 1); bput(b, "]"); }
        bput(b, "], \"%s\");\r\n", col); }
    else return;
    if (fabs(n->r[0]) + fabs(n->r[1]) + fabs(n->r[2]) > 1e-9) bput(b, "%s.setRotation(\"%s\", %s);\r\n", oj, n->id, g3(n->r, a));
    for (int k = 0; k < n->ncv; k++) bput(b, "%s.setFaceCurve(\"%s\", %d, %g, %d);\r\n", oj, n->id, (int)n->cv[k][0], n->cv[k][1], (int)n->cv[k][2]);   /* (0.9.8) 면 곡선 */
    if (n->smo) bput(b, "%s.setSmooth(\"%s\", %d);\r\n", oj, n->id, n->smo - 2);   /* (0.9.8) 다듬기 */
    int nfc = !strcmp(n->kind, "cube") ? 6 : 1;
    for (int k = 0; k < nfc; k++) {
        if (n->fcol[k][0] && _stricmp(n->fcol[k], col)) bput(b, "%s.setObjColor(\"%s_%d\", \"%s\");\r\n", oj, n->id, k + 1, n->fcol[k]);
        if (n->tex[k][0]) { char nm[64]; texName(n->tex[k], nm, sizeof nm); int w = 0, h = 0; wchar_t wp[400], full[600]; MultiByteToWideChar(CP_UTF8, 0, n->tex[k], -1, wp, 400); wp[399] = 0;
            const wchar_t *pj = H->project ? H->project() : L""; if (wp[0] && wp[1] != L':' && wp[0] != L'\\' && pj && pj[0]) _snwprintf(full, 600, L"%ls/%ls", pj, wp); else wcscpy(full, wp); full[599] = 0;
            if (!imgSize(full, &w, &h)) { w = 64; h = 64; }
            bput(b, "%s.importFile(\"%s\") save as (\"%s\");\r\n%s.setObjTexture(\"%s_%d\", \"%s\", [0, 0], [%d, %d]);\r\n", mg, n->tex[k], nm, mg, n->id, k + 1, nm, w, h); }
    }
    int body = n->body;
    if (!body && grouped) body = !strcmp(n->kind, "sphere") ? 2 : 1;   /* 묶을 부분은 몸이 있어야 함 → 모양대로 */
    if (body == 1) { double c0[3], bs[3]; for (int k = 0; k < 3; k++) { c0[k] = n->p[k] + n->bo[k]; bs[k] = n->body ? n->bs[k] : fabs(n->s[k]); } if (!strcmp(n->kind, "plane") && !n->body) bs[1] = 0.05;
        bput(b, "%s.setBox(%s, %s, \"%s\", %g, %s);\r\n", jk, g3(c0, a), g3(bs, c), n->id, n->body ? n->rest : 0.3, n->nograv ? "false" : "true"); }
    else if (body == 2) { double c0[3], r = n->body ? n->brad : fmax(fabs(n->s[0]), fmax(fabs(n->s[1]), fabs(n->s[2]))) / 2; for (int k = 0; k < 3; k++) c0[k] = n->p[k] + n->bo[k];
        bput(b, "%s.setBall(%s, %g, \"%s\", %g, %s);\r\n", jk, g3(c0, a), r, n->id, n->body ? n->rest : 0.3, n->nograv ? "false" : "true"); }
    if (body && fabs(n->cm[0]) + fabs(n->cm[1]) + fabs(n->cm[2]) > 1e-9) bput(b, "%s.setCenter(\"%s\", %s);\r\n", jk, n->id, g3(n->cm, a));
}
static void emitGroup(Buf *b, int g, const char *jk) {   /* 하위 묶음 먼저 */
    for (int i = 0; i < NN; i++) if (ND[i].par == g && isGroup(i)) emitGroup(b, i, jk);
    int k = 0; for (int i = 0; i < NN; i++) if (ND[i].par == g) k++; if (k < 2) return;
    bput(b, "%s.groupizeObj(", jk); k = 0; for (int i = 0; i < NN; i++) if (ND[i].par == g) bput(b, "%s\"%s\"", k++ ? ", " : "", ND[i].id); bput(b, ") as (\"%s\");\r\n", ND[g].id);
}
static void plgPts(const Node *n, double (*o)[2]) { for (int k = 0; k < n->nv && k < 4; k++) { o[k][0] = n->p[0] + n->v[k][0] * n->s[0]; o[k][1] = n->p[1] + n->v[k][1] * n->s[1]; } }
static const char *g2(const double *v, char *o) { snprintf(o, 96, "[%g, %g]", fabs(v[0]) < 1e-9 ? 0 : v[0], fabs(v[1]) < 1e-9 ? 0 : v[1]); return o; }
static void emitPart2(Buf *b, int i, const char *ds, const char *cl, const char *mg) {   /* 2D: 모양 → 콜라이더 · 무게 중심 → 돌림 (rotateObj 가 콜라이더도 같이 돌림) */
    Node *n = &ND[i]; char a[96], c[96]; const char *col = n->color[0] ? n->color : "#d0d0d0";
    if (!strcmp(n->kind, "rect")) bput(b, "%s.setObject(%s, \"%s\", %s, \"%s\");\r\n", ds, g2(n->p, a), n->id, g2(n->s, c), col);
    else if (!strcmp(n->kind, "circle")) { bput(b, "%s.setObjCyl(%s, \"%s\", %g, \"%s\");\r\n", ds, g2(n->p, a), n->id, fabs(n->s[0]) / 2, col); if (fabs(fabs(n->s[0]) - fabs(n->s[1])) > 1e-9) bput(b, "%s.setObjScale(\"%s\", %s);\r\n", ds, n->id, g2(n->s, c)); }
    else if (!strcmp(n->kind, "plg") && n->nv >= 3) { double P[4][2]; plgPts(n, P); bput(b, "%s.setObjPlg(", ds); for (int k = 0; k < n->nv && k < 4; k++) bput(b, "%s, ", g2(P[k], a)); bput(b, "\"%s\", \"%s\");\r\n", n->id, col); }
    else return;
    if (n->tex[0][0]) { char nm[64]; texName(n->tex[0], nm, sizeof nm); int w = 0, h = 0; wchar_t wp[400], full[600]; MultiByteToWideChar(CP_UTF8, 0, n->tex[0], -1, wp, 400); wp[399] = 0;
        const wchar_t *pj = H->project ? H->project() : L""; if (wp[0] && wp[1] != L':' && wp[0] != L'\\' && pj && pj[0]) _snwprintf(full, 600, L"%ls/%ls", pj, wp); else wcscpy(full, wp); full[599] = 0;
        if (!imgSize(full, &w, &h)) { w = 64; h = 64; }
        bput(b, "%s.importFile(\"%s\") save as (\"%s\");\r\n%s.setObjTexture(\"%s\", \"%s\", [0, 0], [%d, %d]);\r\n", mg, n->tex[0], nm, mg, n->id, nm, w, h); }
    if (n->body == 1) { double c0[2] = {n->p[0] + n->bo[0], n->p[1] + n->bo[1]}; bput(b, "%s.setCollider(%s, %s, \"%s\", %g, %s);\r\n", cl, g2(c0, a), g2(n->bs, c), n->id, n->rest, n->nograv ? "false" : "true");
        if (fabs(n->cm[0]) + fabs(n->cm[1]) > 1e-9) bput(b, "%s.setCenter(\"%s\", %s);\r\n", cl, n->id, g2(n->cm, a)); }
    if (n->layer) bput(b, "%s.setObjLayer(\"%s\", %d);\r\n", ds, n->id, n->layer);
    if (fabs(n->r[2]) > 1e-9) bput(b, "%s.rotateObj(\"%s\", %g, 0);\r\n", ds, n->id, n->r[2]);
}
static int emitBones(Buf *b, const char *kf);   /* 뼈 (kef.setBone) 도 코드로 (아래 KefRame 쪽) */
static int emitAnims(Buf *b, const char *kf);   /* 애니메이션 (setAnim · setPoint · setPointMovement) (0.9.8) */
static int emitAll(Buf *b, int full, int *uses) {   /* full = 파일 (Use 줄 + run) · uses: 1 = jook · 2 = Magellan */
    wchar_t *txt = !full && H && H->text ? H->text() : NULL; char oj[40], jk[40], mg[40];
    aliasOf(txt, L"obJector", "oje", oj, sizeof oj); aliasOf(txt, L"jook", "jook", jk, sizeof jk); aliasOf(txt, L"Magellan", "mag", mg, sizeof mg); if (txt && H->free) H->free(txt);
    int u = 0, lines = 0;
    if (DIM2) { char ds[40], cl[40]; wchar_t *t2 = !full && H && H->text ? H->text() : NULL; aliasOf(t2, L"DisPlayer", "dis", ds, sizeof ds); aliasOf(t2, L"colliders", "col", cl, sizeof cl); if (t2 && H->free) H->free(t2);
        for (int i = 0; i < NN; i++) { if (!inSel(i)) continue; if (ND[i].body) u |= 1; if (ND[i].tex[0][0]) u |= 2; }
        if (full) { bput(b, "Use DisPlayer call %s;\r\n", ds); if (u & 1) bput(b, "Use colliders call %s;\r\n", cl); if (u & 2) bput(b, "Use Magellan call %s;\r\n", mg); bput(b, LAYERCAKE_ON ? "\r\n// LayerCake\r\nrun{" : "\r\n// ModelList (2D)\r\nrun{\r\n    %s.setupObject();\r\n", ds); }
        size_t st2 = b->n; for (int i = 0; i < NN; i++) if (!isGroup(i) && inSel(i)) emitPart2(b, i, ds, cl, mg);
        for (size_t q = st2; q < b->n; q++) if (b->s[q] == '\n') lines++;
        if (full) { Buf o = {0}; bput(&o, "%.*s", (int)st2, b->s); const char *p = b->s + st2; while (*p) { const char *e = strchr(p, '\n'); int L = e ? (int)(e - p + 1) : (int)strlen(p); bput(&o, "    %.*s", L, p); p += L; } bput(&o, "}\r\n"); free(b->s); *b = o; }
        if (uses) *uses = u; return lines; }
    for (int i = 0; i < NN; i++) { if (!inSel(i)) continue; if (ND[i].body || (ND[i].par >= 0 && !isGroup(i))) u |= 1; for (int k = 0; k < 6; k++) if (ND[i].tex[k][0]) u |= 2; }
    char kf[40]; { wchar_t *t3 = !full && H && H->text ? H->text() : NULL; aliasOf(t3, L"KefRame", "kef", kf, sizeof kf); if (t3 && H->free) H->free(t3); }
    int nb = emitBones(NULL, kf) + emitAnims(NULL, kf);
    if (full) { bput(b, "Use obJector call %s;\r\n", oj); if (u & 1) bput(b, "Use jook call %s;\r\n", jk); if (u & 2) bput(b, "Use Magellan call %s;\r\n", mg); if (nb) bput(b, "Use wakppuBall call wak;\r\nUse KefRame call %s;\r\n", kf); bput(b, "\r\n// ModelList\r\nrun{\r\n"); }
    size_t st = b->n;
    for (int i = 0; i < NN; i++) if (!isGroup(i) && inSel(i)) emitPart(b, i, oj, jk, mg, ND[i].par >= 0);
    for (int i = 0; i < NN; i++) if (isGroup(i) && inSel(i) && (ND[i].par < 0 || !inSel(ND[i].par) || i == SELN)) emitGroup(b, i, jk);
    if (nb) { emitBones(b, kf); emitAnims(b, kf); }
    for (size_t q = st; q < b->n; q++) if (b->s[q] == '\n') lines++;
    if (full) {   /* run 안은 네 칸 들여쓰기 */
        Buf o = {0}; bput(&o, "%.*s", (int)st, b->s); const char *p = b->s + st;
        while (*p) { const char *e = strchr(p, '\n'); int L = e ? (int)(e - p + 1) : (int)strlen(p); if (L > 4000) { bput(&o, "    "); size_t need = o.n + L + 1; if (need > o.cap) { o.cap = need * 2; o.s = realloc(o.s, o.cap); } memcpy(o.s + o.n, p, L); o.n += L; o.s[o.n] = 0; } else bput(&o, "    %.*s", L, p); p += L; }
        bput(&o, "}\r\n"); free(b->s); *b = o;
    }
    if (uses) *uses = u; return lines;
}

/* 코드 → 노드 (복사한 줄 · 저장한 파일 · 손으로 쓴 setCube … 줄) */
typedef struct { int t; double v[3]; char s[200]; double *arr; int na; } Arg;   /* t: 0 수 · 1 글 · 2 [수 3] · 3 [[…], …] (arr = 줄마다 8 칸 · 빈 칸 = -1e300) · 4 그 밖 */
static const char *skipWs(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }
static const char *parseArg(const char *p, Arg *a) {
    p = skipWs(p); memset(a, 0, sizeof *a);
    if (*p == '"') { p++; int k = 0; while (*p && *p != '"') { if (k < 199) a->s[k++] = *p; p++; } a->s[k] = 0; if (*p == '"') p++; a->t = 1; return p; }
    if (*p == '[') { p = skipWs(p + 1);
        if (*p == '[') { a->t = 3; int cap = 0;
            while (*p == '[') { p++; if (a->na == cap) { cap = cap ? cap * 2 : 32; a->arr = realloc(a->arr, sizeof(double) * 8 * cap); } double *q = a->arr + a->na * 8; q[0] = q[1] = q[2] = 0; for (int z = 3; z < 8; z++) q[z] = -1e300; int k = 0;
                while (*p && *p != ']') { p = skipWs(p); char *e; double d = strtod(p, &e); if (e == p) { p++; continue; } if (k < 8) q[k++] = d; p = skipWs(e); if (*p == ',') p++; }
                if (*p == ']') p++; a->na++; p = skipWs(p); if (*p == ',') p = skipWs(p + 1); }
            if (*p == ']') p++; return p; }
        a->t = 2; int k = 0; while (*p && *p != ']') { p = skipWs(p); char *e; double d = strtod(p, &e); if (e == p) { p++; continue; } if (k < 3) a->v[k++] = d; p = skipWs(e); if (*p == ',') p++; } if (*p == ']') p++; return p; }
    char *e; a->v[0] = strtod(p, &e); if (e == p) { int k = 0; while (*p && *p != ',' && *p != ')') { if (k < 199 && *p != ' ') a->s[k++] = *p; p++; } a->s[k] = 0; a->t = 4; return p; } a->t = 0;
    return e;
}
static int callArgs(const char *p, Arg *A, int max) {   /* p = '(' 다음 */
    int n = 0; for (;;) { p = skipWs(p); if (*p == ')' || !*p) break; if (n < max) p = parseArg(p, &A[n++]); else { Arg t; p = parseArg(p, &t); free(t.arr); } p = skipWs(p); if (*p == ',') p++; else if (*p != ')') { if (!*p) break; p++; } }
    return n;
}
static Node *nodeFor(const char *id, const char *kind) { int i = findN(id); Node *n = i >= 0 ? &ND[i] : addNode(); if (i < 0) snprintf(n->id, sizeof n->id, "%s", id); snprintf(n->kind, sizeof n->kind, "%s", kind); return n; }
static void parentsFirst(void) {   /* 묶음 차례: 부모가 자식보다 앞 (트리 · 내보내기) */
    for (int pass = 0; pass < NN * NN + 1; pass++) { int moved = 0;
        for (int i = 0; i < NN; i++) if (ND[i].par > i) { int g = ND[i].par; Node t = ND[g]; memmove(&ND[i + 1], &ND[i], sizeof(Node) * (g - i)); ND[i] = t;   /* 부모 g 를 i 자리로 */
            for (int k = 0; k < NN; k++) { int p = ND[k].par; if (p == g) ND[k].par = i; else if (p >= i && p < g) ND[k].par = p + 1; }
            moved = 1; break; }
        if (!moved) break; }
}
#include "fnexpand.h"   /* 같은 파일의 func 을 펼쳐 읽음 (0.9.8) */
static void kefParse(const char *src);
static int parseCode(const char *src) {
    int got = 0; char *fx = fnExpand(src); if (fx) src = fx;
    static char imp[64][2][200]; int nimp = 0;   /* importFile 이름 → 경로 */
    static const char *names[] = {".setCube(", ".setSphere(", ".setPlane(", ".setMesh(", ".setModel(", ".setRotation(", ".setObjColor(", ".setBox(", ".setBall(", ".setCenter(", ".setMassCenter(", ".groupizeObj(", ".importFile(", ".setObjTexture(",
                                  ".setObject(", ".setObjCyl(", ".setObjPlg(", ".rotateObj(", ".setCollider(", ".setColider(", ".setObjScale(",
                                  ".setShape(", ".setLathe(", ".setBlob(", ".setSurface(", ".setSmooth(", ".setFaceCurve(", ".setObjLayer("};   /* 27 = (0.10.0) 2D 레이어 */   /* 21 ~ 26 = (0.9.8) 부드러운 모델링 */
    for (const char *ln = src; ln && *ln; ) {
        const char *e = strchr(ln, '\n'); size_t L = e ? (size_t)(e - ln + 1) : strlen(ln);
        char *b = malloc(L + 1); memcpy(b, ln, L); b[L] = 0; ln = e ? e + 1 : NULL;
        { int inq = 0; for (char *q = b; *q; q++) { if (*q == '"') inq = !inq; else if (!inq && q[0] == '/' && q[1] == '/') { *q = 0; break; } } }
        for (int w = 0; w < 28; w++) { char *q = strstr(b, names[w]); if (!q) continue;
            if (DIM2 ? (w <= 5 || w == 7 || w == 8 || w == 11 || (w >= 21 && w != 27)) : ((w >= 14 && w < 21) || w == 27)) continue;   /* 모드에 맞는 줄만 */
            Arg A[64]; int n = callArgs(q + strlen(names[w]), A, 64);   /* groupizeObj 는 부분 64 개까지 (엔진과 같음) */
            if (w == 14 && n >= 3 && A[0].t == 2 && A[1].t == 1) { Node *d = nodeFor(A[1].s, "rect"); d->p[0] = A[0].v[0]; d->p[1] = A[0].v[1]; d->p[2] = 0; if (A[2].t == 2) { d->s[0] = A[2].v[0]; d->s[1] = A[2].v[1]; d->s[2] = 1; } if (n > 3 && A[3].t == 1 && A[3].s[0] == '#') snprintf(d->color, 8, "%s", A[3].s); got++; }
            else if (w == 15 && n >= 3 && A[0].t == 2 && A[1].t == 1) { Node *d = nodeFor(A[1].s, "circle"); d->p[0] = A[0].v[0]; d->p[1] = A[0].v[1]; d->p[2] = 0; d->s[0] = d->s[1] = 2 * A[2].v[0]; d->s[2] = 1; if (n > 3 && A[3].t == 1 && A[3].s[0] == '#') snprintf(d->color, 8, "%s", A[3].s); got++; }
            else if (w == 16 && n >= 5) { int np = 0; double P[4][2]; int ii = -1; for (int k = 0; k < n; k++) { if (A[k].t == 2 && np < 4 && ii < 0) { P[np][0] = A[k].v[0]; P[np][1] = A[k].v[1]; np++; } else if (A[k].t == 1 && ii < 0) ii = k; }
                if (np >= 3 && ii >= 0) { Node *d = nodeFor(A[ii].s, "plg"); double lo[2] = {1e300, 1e300}, hi[2] = {-1e300, -1e300}; for (int k = 0; k < np; k++) for (int c = 0; c < 2; c++) { lo[c] = fmin(lo[c], P[k][c]); hi[c] = fmax(hi[c], P[k][c]); }
                    for (int c = 0; c < 2; c++) { d->p[c] = (lo[c] + hi[c]) / 2; d->s[c] = hi[c] - lo[c] > 1e-9 ? hi[c] - lo[c] : 1; } d->p[2] = 0; d->s[2] = 1; d->nv = np; d->sides = np; for (int k = 0; k < np; k++) { d->v[k][0] = (float)((P[k][0] - d->p[0]) / d->s[0]); d->v[k][1] = (float)((P[k][1] - d->p[1]) / d->s[1]); d->v[k][2] = 0; }
                    if (n > ii + 1 && A[ii + 1].t == 1 && A[ii + 1].s[0] == '#') snprintf(d->color, 8, "%s", A[ii + 1].s); got++; } }
            else if (w == 17 && n >= 2 && A[0].t == 1 && A[1].t == 0) { int i = findN(A[0].s); if (i >= 0) ND[i].r[2] += A[1].v[0]; }
            else if ((w == 18 || w == 19) && n >= 3 && A[0].t == 2 && A[2].t == 1) { int i = findN(A[2].s); Node *d = i >= 0 ? &ND[i] : NULL;
                if (!d) { d = nodeFor(A[2].s, "rect"); d->p[0] = A[0].v[0]; d->p[1] = A[0].v[1]; if (A[1].t == 2) { d->s[0] = A[1].v[0]; d->s[1] = A[1].v[1]; } snprintf(d->color, 8, "#808080"); got++; }
                d->body = 1; d->rest = n > 3 && A[3].t == 0 ? A[3].v[0] : 0; d->nograv = !(n > 4 && A[4].t == 4 && !strcmp(A[4].s, "true")); d->bo[0] = A[0].v[0] - d->p[0]; d->bo[1] = A[0].v[1] - d->p[1]; d->bo[2] = 0; if (A[1].t == 2) { d->bs[0] = A[1].v[0]; d->bs[1] = A[1].v[1]; d->bs[2] = 1; } }
            else if (w == 21 && n >= 4 && A[0].t == 2 && A[2].t == 1 && A[3].t == 1 && shkIndex(A[3].s) >= 0) { Node *d = nodeFor(A[2].s, "shape"); snprintf(d->shp, sizeof d->shp, "%s", A[3].s); memcpy(d->p, A[0].v, sizeof d->p); if (A[1].t == 2) memcpy(d->s, A[1].v, sizeof d->s);
                d->npr = 0; if (n > 4 && A[4].t == 0) { d->prm[0] = A[4].v[0]; d->npr = 1; } else if (n > 4 && A[4].t == 2) { for (int k = 0; k < 3; k++) d->prm[k] = A[4].v[k]; d->npr = 3; while (d->npr > 1 && d->prm[d->npr - 1] == 0) d->npr--; }
                if (n > 5 && A[5].t == 1 && A[5].s[0] == '#') snprintf(d->color, 8, "%s", A[5].s); got++; }
            else if ((w == 22 || w == 23) && n >= 5 && A[0].t == 2 && A[2].t == 1 && A[3].t == 3 && A[3].na > 0) { Node *d = nodeFor(A[2].s, w == 23 ? "blob" : "lathe"); memcpy(d->p, A[0].v, sizeof d->p); if (A[1].t == 2) memcpy(d->s, A[1].v, sizeof d->s);
                d->nbl = A[3].na < 32 ? A[3].na : 32; for (int k = 0; k < d->nbl; k++) for (int c = 0; c < 4; c++) { double x = A[3].arr[k * 8 + c]; d->bl[k][c] = (float)(x > -1e299 ? x : 0); }
                d->res = A[4].t == 0 ? (int)A[4].v[0] : w == 23 ? 32 : 24; if (n > 5 && A[5].t == 1 && A[5].s[0] == '#') snprintf(d->color, 8, "%s", A[5].s); got++; }
            else if (w == 24 && n >= 5 && A[0].t == 2 && A[2].t == 1 && A[3].t == 3 && A[4].t == 3) { Node *d = nodeFor(A[2].s, "surface"); memcpy(d->p, A[0].v, sizeof d->p); if (A[1].t == 2) memcpy(d->s, A[1].v, sizeof d->s);
                d->nv = A[3].na < MV ? A[3].na : MV; for (int k = 0; k < d->nv; k++) for (int c = 0; c < 3; c++) d->v[k][c] = (float)A[3].arr[k * 8 + c];
                d->nf = 0; for (int k = 0; k < A[4].na && d->nf < MF; k++) { double *f = A[4].arr + k * 8; int m = 0, ok = 1; while (m < 8 && f[m] > -1e299) m++; if (m < 3) continue;
                    for (int c = 0; c < 8; c++) { int ix = c < m ? (int)f[c] - 1 : -1; if (c < m && (ix < 0 || ix >= d->nv)) ok = 0; d->f[d->nf][c] = (short)ix; } if (ok) d->fk[d->nf++] = (unsigned char)m; }
                d->sides = 0; if (n > 5 && A[5].t == 1 && A[5].s[0] == '#') snprintf(d->color, 8, "%s", A[5].s); got++; }
            else if (w == 26 && n >= 4 && A[0].t == 1 && A[1].t == 0 && A[2].t == 0 && A[3].t == 0) { int i = findN(A[0].s); if (i >= 0 && ND[i].ncv < 8) { float *c = ND[i].cv[ND[i].ncv++]; c[0] = (float)A[1].v[0]; c[1] = (float)A[2].v[0]; c[2] = (float)A[3].v[0]; } }
            else if (w == 25 && n >= 2 && A[0].t == 1 && A[1].t == 0) { int i = findN(A[0].s); if (i >= 0) { int lv = (int)A[1].v[0]; ND[i].smo = lv < -1 ? 1 : lv > 4 ? 6 : lv + 2; } }
            else if (w == 27 && n >= 2 && A[0].t == 1 && A[1].t == 0) { int i = findN(A[0].s); if (i >= 0) ND[i].layer = (int)A[1].v[0]; }
            else if (w == 20 && n >= 2 && A[0].t == 1 && A[1].t == 2) { int i = findN(A[0].s); if (i >= 0) { ND[i].s[0] = A[1].v[0]; ND[i].s[1] = A[1].v[1]; } }
            if (w <= 4 && n >= 3 && A[0].t == 2 && A[2].t == 1) {
                static const char *K[] = {"cube", "sphere", "plane", "mesh"}; char kd[48]; if (w == 4) snprintf(kd, sizeof kd, "model:%s", n >= 4 && A[3].t == 1 ? A[3].s : "?"); else snprintf(kd, sizeof kd, "%s", K[w]);
                Node *d = nodeFor(A[2].s, kd); memcpy(d->p, A[0].v, sizeof d->p); if (A[1].t == 2) memcpy(d->s, A[1].v, sizeof d->s); if (w == 2) d->s[1] = 1;
                int ci = w == 3 ? 5 : 3; if (w != 4 && n > ci && A[ci].t == 1 && A[ci].s[0] == '#') snprintf(d->color, sizeof d->color, "%s", A[ci].s);
                if (w == 3 && n >= 5 && A[3].t == 3 && A[4].t == 3) { d->nv = A[3].na < MV ? A[3].na : MV; for (int k = 0; k < d->nv; k++) for (int c = 0; c < 3; c++) d->v[k][c] = (float)A[3].arr[k * 8 + c];
                    d->nf = 0; for (int k = 0; k < A[4].na && d->nf < MF; k++) { double *f = A[4].arr + k * 8; short *o = d->f[d->nf]; int ok = 1; for (int c = 0; c < 3; c++) { int ix = (int)f[c] - 1; if (ix < 0 || ix >= d->nv) ok = 0; o[c] = (short)ix; }
                        int i4 = f[3] > -1e299 ? (int)f[3] - 1 : -1; o[3] = i4 >= 0 && i4 < d->nv ? (short)i4 : -1; if (ok) d->nf++; } d->sides = 0; }
                got++;
            } else if (w == 5 && n >= 2 && A[0].t == 1 && A[1].t == 2) { int i = findN(A[0].s); if (i >= 0) memcpy(ND[i].r, A[1].v, sizeof ND[i].r); }
            else if (w == 6 && n >= 2 && A[0].t == 1 && A[1].t == 1) { char id[64]; snprintf(id, sizeof id, "%s", A[0].s); char *us = strrchr(id, '_'); int i = findN(id), f = 0; if (i < 0 && us) { f = atoi(us + 1); *us = 0; i = findN(id); }
                if (i >= 0) { if (f >= 1 && f <= 6) snprintf(ND[i].fcol[f - 1], 8, "%s", A[1].s); else { snprintf(ND[i].color, 8, "%s", A[1].s); memset(ND[i].fcol, 0, sizeof ND[i].fcol); } } }
            else if ((w == 7 || w == 8) && n >= 3 && A[0].t == 2 && A[2].t == 1) { int i = findN(A[2].s); Node *d = i >= 0 ? &ND[i] : NULL;
                if (!d) { d = nodeFor(A[2].s, w == 8 ? "sphere" : "cube"); memcpy(d->p, A[0].v, sizeof d->p); if (w == 7 && A[1].t == 2) memcpy(d->s, A[1].v, sizeof d->s); else d->s[0] = d->s[1] = d->s[2] = 2 * A[1].v[0]; snprintf(d->color, 8, "#d0d0d0"); got++; }
                d->body = w == 7 ? 1 : 2; d->rest = n > 3 && A[3].t == 0 ? A[3].v[0] : 0.3; d->nograv = n > 4 && A[4].t == 4 && !strcmp(A[4].s, "false"); for (int c = 0; c < 3; c++) d->bo[c] = A[0].v[c] - d->p[c]; if (w == 7 && A[1].t == 2) memcpy(d->bs, A[1].v, sizeof d->bs); else d->brad = A[1].v[0]; }
            else if ((w == 9 || w == 10) && n >= 2 && A[0].t == 1 && A[1].t == 2) { int i = findN(A[0].s); if (i >= 0) memcpy(ND[i].cm, A[1].v, sizeof ND[i].cm); }
            else if (w == 11 && n >= 2) { char *cl = strchr(q, ')'); char *as = cl ? strstr(cl, "as") : NULL; char gid[64] = ""; if (as) { char *o = strchr(as, '"'); if (o) { o++; int k = 0; while (*o && *o != '"' && k < 63) gid[k++] = *o++; gid[k] = 0; } }
                if (gid[0]) { int g = findN(gid); if (g < 0) { Node *d = addNode(); snprintf(d->id, sizeof d->id, "%s", gid); snprintf(d->kind, sizeof d->kind, "group"); g = NN - 1; got++; }
                    for (int k = 0; k < n; k++) if (A[k].t == 1) { int i = findN(A[k].s); if (i >= 0 && i != g) ND[i].par = g; } } }
            else if (w == 12 && n >= 1 && A[0].t == 1) { char *cl = strchr(q, ')'); char *as = cl ? strstr(cl, "as") : NULL; char *o = as ? strchr(as, '"') : NULL; if (o && nimp < 64) { o++; int k = 0; while (*o && *o != '"' && k < 199) imp[nimp][0][k++] = *o++; imp[nimp][0][k] = 0; snprintf(imp[nimp][1], 200, "%s", A[0].s); nimp++; } }
            else if (w == 13 && n >= 2 && A[0].t == 1 && A[1].t == 1) { char id[64]; snprintf(id, sizeof id, "%s", A[0].s); int f = 1, i = findN(id); if (i < 0 || !is2k(ND[i].kind)) { char *us = strrchr(id, '_'); if (us) { f = atoi(us + 1); *us = 0; } i = findN(id); }
                if (i >= 0 && f >= 1 && f <= 6) { const char *path = A[1].s; for (int k = 0; k < nimp; k++) if (!strcmp(imp[k][0], A[1].s)) path = imp[k][1]; snprintf(ND[i].tex[f - 1], 200, "%s", path); } }
            for (int k = 0; k < n; k++) free(A[k].arr);
            break;
        }
        free(b);
    }
    parentsFirst(); groupsCm(); kefParse(src); free(fx);
    return got;
}

/* ================= KefRame (키프레임 · 경로 · 애니메이션 — 코드에서 읽어 보여 주기만 · 0.9.8) =================
 *   포인트 (dis.setPoint · oje.setPoint) · setKeyFrame · setObjKef (경로) · setMiddlePoint · setCurve · setAnim · setPoint (ms) · setPointMovement · setBone · setVector
 *   경로 = 초록 선 · 키프레임 = 큰 점 (오른쪽 「키프레임」 칸) · 아래 애니메이팅 칸 = 오브젝트 → 애니메이션 → 시간 동기 타임라인 (재생 · 끌기 = 그 시각 자세 미리 보기) */
typedef struct { char id[64]; double p[3]; int kf; } KPt;
typedef struct { char id[64], obj[64]; int nk; char kf[32][64]; } KRt;
typedef struct { char a[64], b[64], c[64]; double n; } KCv;
typedef struct { char a[64], b[64], m[64]; } KMd;
typedef struct { char part[96], p1[64], p2[64], axis[64]; int ty, ease; double a[3], b[3], ang; } KTr;
typedef struct { char id[64], owner[64]; int np, nt, clean; char pid[32][64]; double pms[32]; KTr tr[64]; } KAn;   /* clean = kef.setClearMotion (0.9.10 · 코드로 내보낼 때 그대로) */
typedef struct { char a[96], b[96]; double k; } KBn;
typedef struct { char id[64]; double v[3]; } KVc;
static KPt KPT[256]; static int NKPT; static KRt KRT_[32]; static int NKRT; static KCv KCV_[64]; static int NKCV; static KMd KMD_[64]; static int NKMD;
static KAn KAN_[16]; static int NKAN; static KBn KBN_[64]; static int NKBN; static KVc KVC[32]; static int NKVC;
static int KSELA = -1, KSELO = -1, KSELP = -1, KPLAY; static double KTIME;   /* 고른 애니메이션 · 오브젝트 (주인) · 키프레임 · 재생 중 · 지금 시각 (ms) */
typedef struct { int t, nv, nl; double v[3]; char s[96]; char L[32][64]; } KArg;   /* t: 0 수 · 1 글 · 2 [수] · 3 ["글", …] · 4 낱말 (true …) */
static const char *kArg(const char *p, KArg *a) {
    p = skipWs(p); memset(a, 0, sizeof *a);
    if (*p == '"') { p++; int k = 0; while (*p && *p != '"') { if (k < 95) a->s[k++] = *p; p++; } if (*p) p++; a->t = 1; return p; }
    if (*p == '[') { p = skipWs(p + 1);
        if (*p == '"') { a->t = 3; while (*p == '"') { p++; int k = 0; while (*p && *p != '"') { if (k < 63 && a->nl < 32) a->L[a->nl][k++] = *p; p++; } if (*p) p++; if (a->nl < 32) a->nl++; p = skipWs(p); if (*p == ',') p = skipWs(p + 1); } if (*p == ']') p++; return p; }
        a->t = 2; while (*p && *p != ']') { char *e; double d = strtod(p, &e); if (e == p) { p++; continue; } if (a->nv < 3) a->v[a->nv++] = d; p = skipWs(e); if (*p == ',') p = skipWs(p + 1); } if (*p == ']') p++; return p; }
    char *e; a->v[0] = strtod(p, &e); if (e != p) { a->t = 0; return e; }
    int k = 0; while (*p && *p != ',' && *p != ')') { if (k < 95 && *p != ' ') a->s[k++] = *p; p++; } a->t = 4; return p;
}
static int kArgs(const char *p, KArg *A, int max) { int n = 0; for (;;) { p = skipWs(p); if (*p == ')' || !*p) break; KArg t; p = kArg(p, n < max ? &A[n] : &t); if (n < max) n++; p = skipWs(p); if (*p == ',') p++; else if (*p != ')') { if (!*p) break; p++; } } return n; }
static KPt *kPtOf(const char *id) { for (int i = 0; i < NKPT; i++) if (!strcmp(KPT[i].id, id)) return &KPT[i]; return NULL; }
static KAn *kAnOf(const char *id) { for (int i = 0; i < NKAN; i++) if (!strcmp(KAN_[i].id, id)) return &KAN_[i]; return NULL; }
static double kAnMs(const KAn *A, const char *p) { for (int i = 0; i < A->np; i++) if (!strcmp(A->pid[i], p)) return A->pms[i]; return NAN; }
static double kAnMax(const KAn *A) { double m = 0; for (int i = 0; i < A->np; i++) if (A->pms[i] > m) m = A->pms[i]; return m; }
static void kBoneLine(int reset, const char *a, const char *b, double k) {
    if (reset) { NKPT = NKRT = NKCV = NKMD = NKAN = NKBN = NKVC = 0; KSELA = KSELO = KSELP = -1; KPLAY = 0; KTIME = 0; return; }
    if (NKBN < 64) { KBn *B = &KBN_[NKBN++]; snprintf(B->a, 96, "%s", a); snprintf(B->b, 96, "%s", b); B->k = k; }
}
static void kefParse(const char *src) {
    NKPT = NKRT = NKCV = NKMD = NKAN = NKBN = NKVC = 0; KSELA = KSELO = KSELP = -1; KPLAY = 0; KTIME = 0;
    if (!strstr(src, "setKeyFrame") && !strstr(src, "setAnim") && !strstr(src, ".setPoint(") && !strstr(src, ".setBone(")) return;
    for (const char *ln = src; ln && *ln; ) {
        const char *e = strchr(ln, '\n'); size_t L = e ? (size_t)(e - ln + 1) : strlen(ln);
        char *b = malloc(L + 1); memcpy(b, ln, L); b[L] = 0; ln = e ? e + 1 : NULL;
        { int inq = 0; for (char *q = b; *q; q++) { if (*q == '"') inq = !inq; else if (!inq && q[0] == '/' && q[1] == '/') { *q = 0; break; } } }
        static const char *W[] = {".setPoint(", ".setKeyFrame(", ".setObjKef(", ".setMiddlePoint(", ".setCurve(", ".setAnim(", ".setPointMovement(", ".setBone(", ".setVector(", ".setClearMotion(", ".offClearMotion("};
        for (int w = 0; w < 11; w++) { char *q = strstr(b, W[w]); if (!q) continue; KArg A[8]; int n = kArgs(q + strlen(W[w]), A, 8);
            if (w == 0 && n == 2) { int s = A[0].t == 1 ? 0 : 1, v = 1 - s; if (A[s].t == 1 && A[v].t == 2 && NKPT < 256) { KPt *P = kPtOf(A[s].s); if (!P) { P = &KPT[NKPT++]; memset(P, 0, sizeof *P); snprintf(P->id, 64, "%s", A[s].s); } memcpy(P->p, A[v].v, sizeof P->p); } }
            else if (w == 0 && n == 3 && A[0].t == 1 && A[1].t == 1 && A[2].t == 0) { KAn *An = kAnOf(A[1].s); if (An && An->np < 32) { snprintf(An->pid[An->np], 64, "%s", A[0].s); An->pms[An->np++] = A[2].v[0]; } }
            else if (w == 1 && n == 1 && A[0].t == 1) { KPt *P = kPtOf(A[0].s); if (P) P->kf = 1; }
            else if (w == 2 && n == 3 && A[0].t == 3 && NKRT < 32) { KRt *R = &KRT_[NKRT++]; memset(R, 0, sizeof *R); snprintf(R->obj, 64, "%s", A[1].s); snprintf(R->id, 64, "%s", A[2].s); R->nk = A[0].nl; for (int k = 0; k < A[0].nl; k++) snprintf(R->kf[k], 64, "%s", A[0].L[k]); }
            else if (w == 3 && n == 3 && A[0].t == 3 && A[0].nl == 2 && A[1].t == 2 && NKMD < 64 && NKPT < 256) { KMd *M = &KMD_[NKMD++]; snprintf(M->a, 64, "%s", A[0].L[0]); snprintf(M->b, 64, "%s", A[0].L[1]); snprintf(M->m, 64, "%s", A[2].s);
                KPt *P = kPtOf(A[2].s); if (!P) { P = &KPT[NKPT++]; memset(P, 0, sizeof *P); snprintf(P->id, 64, "%s", A[2].s); } memcpy(P->p, A[1].v, sizeof P->p); P->kf = 1; }
            else if (w == 4 && n == 2 && A[0].t == 3 && A[0].nl == 3 && NKCV < 64) { KCv *C = &KCV_[NKCV++]; snprintf(C->a, 64, "%s", A[0].L[0]); snprintf(C->b, 64, "%s", A[0].L[1]); snprintf(C->c, 64, "%s", A[0].L[2]); C->n = A[1].v[0]; }
            else if (w == 5 && n == 2 && A[0].t == 1 && A[1].t == 1 && !kAnOf(A[1].s) && NKAN < 16) { KAn *An = &KAN_[NKAN++]; memset(An, 0, sizeof *An); snprintf(An->id, 64, "%s", A[1].s); snprintf(An->owner, 64, "%s", A[0].s); }
            else if (w == 6 && n >= 6 && A[0].t == 1 && A[1].t == 3 && A[1].nl == 2) {
                KAn *An = NULL; for (int i = NKAN - 1; i >= 0 && !An; i--) if (!isnan(kAnMs(&KAN_[i], A[1].L[0])) && !isnan(kAnMs(&KAN_[i], A[1].L[1]))) An = &KAN_[i];
                if (An && An->nt < 64) { KTr *T = &An->tr[An->nt++]; memset(T, 0, sizeof *T); snprintf(T->part, 96, "%s", A[0].s); snprintf(T->p1, 64, "%s", A[1].L[0]); snprintf(T->p2, 64, "%s", A[1].L[1]); T->ty = (int)A[2].v[0];
                    if (T->ty == 2 && n >= 7) { snprintf(T->axis, 64, "%s", A[3].s); T->ang = A[4].v[0]; if (A[5].t == 4 && !strcmp(A[5].s, "true")) T->ang *= 180 / M_PI; T->ease = (int)A[6].v[0]; }
                    else { memcpy(T->a, A[3].v, sizeof T->a); memcpy(T->b, A[4].v, sizeof T->b); T->ease = (int)A[5].v[0]; if (T->ty == 3 && DIM2) T->a[2] = T->b[2] = 1; } } }
            else if (w == 7 && n >= 2 && A[0].t == 1 && A[1].t == 1 && NKBN < 64) { KBn *B = &KBN_[NKBN++]; snprintf(B->a, 96, "%s", A[0].s); snprintf(B->b, 96, "%s", A[1].s); B->k = n >= 3 && A[2].t == 0 ? A[2].v[0] : 1; }
            else if (w >= 9 && n == 1 && A[0].t == 1) { KAn *An = kAnOf(A[0].s); if (An) An->clean = w == 9; }
            else if (w == 8 && n == 2 && A[0].t == 2 && A[1].t == 1 && NKVC < 32) { KVc *V = &KVC[NKVC++]; snprintf(V->id, 64, "%s", A[1].s); memcpy(V->v, A[0].v, sizeof V->v); }
            break;
        }
        free(b);
    }
    if (NKAN) { KSELA = 0; KSELO = 0; }
}
/* ---- 경로 (실행기 gfx.c 의 kPath 와 같은 셈: 꺾은선 · setMiddlePoint · setCurve (1 = 원호 · 그 밖 = y = A + B(x − C)ⁿ)) ---- */
static void kc3(const double *a, const double *b, double *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static double kd3(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static double kPw(double d, double n) { if (n == floor(n)) return pow(d, n); return d > 0 ? pow(d, n) : NAN; }
static double kFitR(const double *xs, const double *ys, double n, double C) {
    double fa = kPw(xs[0] - C, n), fb = kPw(xs[1] - C, n), fc = kPw(xs[2] - C, n), r = (ys[1] - ys[0]) * (fc - fa) - (ys[2] - ys[0]) * (fb - fa), sc = fabs(fc - fa) + fabs(fb - fa);
    return isfinite(r) && sc > 0 ? r / sc : NAN;
}
static int kFit(const double *xs, const double *ys, double n, double *A, double *B, double *Cc) {
    double lo = fmin(xs[0], fmin(xs[1], xs[2])), hi = fmax(xs[0], fmax(xs[1], xs[2])), sp = hi - lo; if (sp < 1e-9) return 0;
    double cmin = lo - 60 * sp, cmax = n == floor(n) ? hi + 60 * sp : lo - 1e-9 * sp, best = 1e300, pc = 0, pr = NAN; int N = 3000, ok = 0;
    for (int i = 0; i <= N; i++) {
        double C = cmin + (cmax - cmin) * i / N, r = (n < 0 && C > lo - 1e-9 && C < hi + 1e-9) ? NAN : kFitR(xs, ys, n, C);
        if (isfinite(r) && isfinite(pr) && ((r <= 0) != (pr <= 0))) {
            double l = pc, h = C, rl = pr; for (int it = 0; it < 70; it++) { double m = (l + h) / 2, rm = kFitR(xs, ys, n, m); if (!isfinite(rm)) break; if ((rm <= 0) == (rl <= 0)) { l = m; rl = rm; } else h = m; }
            double m = (l + h) / 2, fa = kPw(xs[0] - m, n), fb = kPw(xs[1] - m, n), fc = kPw(xs[2] - m, n), b = fabs(fc - fa) > fabs(fb - fa) ? (ys[2] - ys[0]) / (fc - fa) : (ys[1] - ys[0]) / (fb - fa), a = ys[0] - b * fa;
            double err = fabs(a + b * fb - ys[1]) + fabs(a + b * fc - ys[2]); if (isfinite(err) && err < best && err < 1e-6 * (1 + sp + fabs(ys[1]) + fabs(ys[2]))) { best = err; *A = a; *B = b; *Cc = m; ok = 1; }
        }
        pc = C; pr = r;
    }
    return ok;
}
static int kCurve(const double *a, const double *b, const double *c, double n, double (*out)[3]) {   /* a 다음부터 c 까지 (48 점) · 0 = 곧은 선 */
    const int H_ = 24; int k = 0; double ab[3], ac[3], nrm[3]; for (int q = 0; q < 3; q++) { ab[q] = b[q] - a[q]; ac[q] = c[q] - a[q]; }
    kc3(ab, ac, nrm); double nl = sqrt(kd3(nrm, nrm)); if (nl < 1e-9) return 0; for (int q = 0; q < 3; q++) nrm[q] /= nl;
    if (n == 1) {
        double ab2 = kd3(ab, ab), ac2 = kd3(ac, ac), u[3], w[3], cc[3], x1[3], x2[3]; kc3(nrm, ab, x1); kc3(ac, nrm, x2); for (int q = 0; q < 3; q++) cc[q] = (ac2 * x1[q] + ab2 * x2[q]) / (2 * nl);
        double R = sqrt(kd3(cc, cc)); if (R < 1e-9) return 0; for (int q = 0; q < 3; q++) u[q] = -cc[q] / R; kc3(nrm, u, w);
        double pb[3], pv[3]; for (int q = 0; q < 3; q++) { pb[q] = ab[q] - cc[q]; pv[q] = ac[q] - cc[q]; }
        double tb = atan2(kd3(pb, w), kd3(pb, u)), tc = atan2(kd3(pv, w), kd3(pv, u)); if (tb < 0) tb += 2 * M_PI; if (tc < 0) tc += 2 * M_PI; if (tc < tb) tc += 2 * M_PI;
        for (int i = 1; i <= 2 * H_; i++) { double th = i <= H_ ? tb * i / H_ : tb + (tc - tb) * (i - H_) / H_; for (int q = 0; q < 3; q++) out[k][q] = a[q] + cc[q] + R * (cos(th) * u[q] + sin(th) * w[q]); k++; }
        return k;
    }
    double up[3] = {0, 1, 0}, yv[3], xv[3], d = kd3(up, nrm); for (int q = 0; q < 3; q++) yv[q] = up[q] - d * nrm[q];
    double yl = sqrt(kd3(yv, yv)); if (yl < 1e-6) { double f[3] = {0, 0, 1}; d = kd3(f, nrm); for (int q = 0; q < 3; q++) yv[q] = f[q] - d * nrm[q]; yl = sqrt(kd3(yv, yv)); }
    for (int q = 0; q < 3; q++) yv[q] /= yl; kc3(yv, nrm, xv);
    double xs[3] = {0, kd3(ab, xv), kd3(ac, xv)}, ys[3] = {0, kd3(ab, yv), kd3(ac, yv)}, A, B, C; if (!kFit(xs, ys, n, &A, &B, &C)) return 0;
    for (int s = 0; s < 2; s++) for (int i = 1; i <= H_; i++) { double x = xs[s] + (xs[s + 1] - xs[s]) * i / H_, y = A + B * kPw(x - C, n); for (int q = 0; q < 3; q++) out[k][q] = a[q] + x * xv[q] + y * yv[q]; k++; }
    return k;
}
static double kCvN(const char *a, const char *b, const char *c) { for (int i = NKCV - 1; i >= 0; i--) if (!strcmp(KCV_[i].a, a) && !strcmp(KCV_[i].b, b) && !strcmp(KCV_[i].c, c)) return KCV_[i].n; return 0; }
static int kRoutePts(const KRt *R, double (*P)[3], int cap) {
    const char *E[96]; int nE = 0;
    for (int i = 0; i < R->nk && nE < 96; i++) { E[nE++] = R->kf[i]; if (i + 1 < R->nk) for (int m = 0; m < NKMD && nE < 96; m++) if ((!strcmp(KMD_[m].a, R->kf[i]) && !strcmp(KMD_[m].b, R->kf[i + 1])) || (!strcmp(KMD_[m].b, R->kf[i]) && !strcmp(KMD_[m].a, R->kf[i + 1]))) { E[nE++] = KMD_[m].m; break; } }
    int n = 0;
    for (int i = 0; i < nE && n < cap - 50; i++) {
        KPt *a = kPtOf(E[i]); if (!a) continue; if (i == 0) memcpy(P[n++], a->p, sizeof a->p);
        if (i + 2 < nE) { double cn = kCvN(E[i], E[i + 1], E[i + 2]); KPt *b = kPtOf(E[i + 1]), *c = kPtOf(E[i + 2]);
            if (cn != 0 && b && c) { int k = kCurve(a->p, b->p, c->p, cn, P + n); if (k > 0) { n += k; i++; continue; } } }
        if (i + 1 < nE) { KPt *b = kPtOf(E[i + 1]); if (b) memcpy(P[n++], b->p, sizeof b->p); }
    }
    return n;
}
/* ---- 애니메이션 미리 보기 (실행기 kEval 과 같은 셈 · 쉼 틀 = 코드의 자리) ---- */
static void kAxR(const double *ax, double deg, double *R) {
    double L = sqrt(kd3(ax, ax)); static const double I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; if (L < 1e-12) { memcpy(R, I, sizeof I); return; }
    double k[3] = {ax[0] / L, ax[1] / L, ax[2] / L}, a = deg * M_PI / 180, c = cos(a), s = sin(a), t = 1 - c;
    double M[9] = {t * k[0] * k[0] + c, t * k[0] * k[1] - s * k[2], t * k[0] * k[2] + s * k[1], t * k[0] * k[1] + s * k[2], t * k[1] * k[1] + c, t * k[1] * k[2] - s * k[0], t * k[0] * k[2] - s * k[1], t * k[1] * k[2] + s * k[0], t * k[2] * k[2] + c}; memcpy(R, M, sizeof M);
}
static void kRotPow(const double *R, double k, double *O) {
    double c = (R[0] + R[4] + R[8] - 1) / 2; if (c > 1) c = 1; if (c < -1) c = -1; double a = acos(c);
    double ax[3] = {R[7] - R[5], R[2] - R[6], R[3] - R[1]}; if (a < 1e-9) { kAxR(ax, 0, O); return; }
    if (sqrt(kd3(ax, ax)) < 1e-9) { ax[0] = sqrt(fmax(0, (R[0] + 1) / 2)); ax[1] = sqrt(fmax(0, (R[4] + 1) / 2)); ax[2] = sqrt(fmax(0, (R[8] + 1) / 2)); if (R[1] < 0) ax[1] = -ax[1]; if (R[2] < 0) ax[2] = -ax[2]; }
    kAxR(ax, a * 180 / M_PI * k, O);
}
static double kEase(int e, double k) { if (k <= 0) return 0; if (k >= 1) return 1; switch (e) { case 1: return 1 - (1 - k) * (1 - k); case 2: return k * k; case 3: return k < .5 ? 2 * k * k : 1 - 2 * (1 - k) * (1 - k); case 4: return 1 - pow(1 - k, 3); case 5: return k * k * k; case 6: return k < .5 ? 4 * k * k * k : 1 - pow(-2 * k + 2, 3) / 2; } return k; }   /* moveEase 0 ~ 6 의 모양 (미리 보기용 · 비슷하게) */
static int kPartN(const char *part) { int i = findN(part); if (i >= 0) return i; const char *d = strchr(part, '.'); return d ? findN(d + 1) : -1; }
static int kTrVal(const KAn *A, const char *part, int ty, double t, double *v) {
    int got = 0; double best = -1e300;
    for (int i = 0; i < A->nt; i++) { const KTr *T = &A->tr[i]; if (strcmp(T->part, part) || T->ty != ty) continue; double t1 = kAnMs(A, T->p1), t2 = kAnMs(A, T->p2); if (t1 > t2) { double s = t1; t1 = t2; t2 = s; }
        if (t < t1 || t1 < best) continue; best = t1; got = 1; double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1; if (k > 1) k = 1; k = kEase(T->ease, k); for (int q = 0; q < 3; q++) v[q] = T->a[q] + (T->b[q] - T->a[q]) * k; }
    return got;
}
static void kAxis(const char *ax, double *v) {
    v[0] = v[1] = v[2] = 0; if (DIM2) { v[2] = 1; return; }
    if (!_stricmp(ax, "X")) v[0] = 1; else if (!_stricmp(ax, "Y")) v[1] = 1; else if (!_stricmp(ax, "Z")) v[2] = 1; else { for (int i = 0; i < NKVC; i++) if (!strcmp(KVC[i].id, ax)) memcpy(v, KVC[i].v, sizeof KVC[i].v); if (!v[0] && !v[1] && !v[2]) v[1] = 1; }
}
static void kRotAt(const KAn *A, const char *part, double t, double *R) {
    kAxR((double[3]){0, 1, 0}, 0, R); const char *axes[8]; int na = 0;
    for (int i = 0; i < A->nt && na < 8; i++) { const KTr *T = &A->tr[i]; if (strcmp(T->part, part) || T->ty != 2) continue; int f = 0; for (int j = 0; j < na; j++) if (!strcmp(axes[j], T->axis)) f = 1; if (!f) axes[na++] = T->axis; }
    for (int j = 0; j < na; j++) {
        double ang = 0, prev = 0, best = -1e300;
        for (;;) { const KTr *nx = NULL; double nt = 1e300;
            for (int i = 0; i < A->nt; i++) { const KTr *T = &A->tr[i]; if (strcmp(T->part, part) || T->ty != 2 || strcmp(T->axis, axes[j])) continue; double t1 = fmin(kAnMs(A, T->p1), kAnMs(A, T->p2)); if (t1 > best && t1 < nt) { nt = t1; nx = T; } }
            if (!nx) break; best = nt; double t1 = fmin(kAnMs(A, nx->p1), kAnMs(A, nx->p2)), t2 = fmax(kAnMs(A, nx->p1), kAnMs(A, nx->p2)); if (t < t1) break;
            double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1; if (k > 1) k = 1; k = kEase(nx->ease, k); ang = prev + (nx->ang - prev) * k; prev = nx->ang; }
        double ax[3], Rj[9], T9[9]; kAxis(axes[j], ax); kAxR(ax, ang, Rj); mul3(Rj, R, T9); memcpy(R, T9, sizeof T9);
    }
}
typedef struct { double A[9], t[3], Rot[9], piv[3]; int on; } KT;
static void kOwn(const KAn *A, const char *part, double t, int own, KT *T) {
    int i = kPartN(part); memset(T, 0, sizeof *T); kAxR((double[3]){0, 1, 0}, 0, T->A); memcpy(T->Rot, T->A, sizeof T->A); if (i < 0) return;
    Node *n = &ND[i]; double G[9], piv[3] = {0, 0, 0}, p[3]; rotMat(n->r, G); memcpy(p, n->p, sizeof p);
    if (!isGroup(i) && n->body) { double c[3]; partCm(n, c); double d[3] = {c[0] - n->p[0], c[1] - n->p[1], c[2] - n->p[2]}; for (int a = 0; a < 3; a++) piv[a] = G[a] * d[0] + G[3 + a] * d[1] + G[6 + a] * d[2]; }
    if (own) { kTrVal(A, part, 4, t, piv); kTrVal(A, part, 1, t, p); kRotAt(A, part, t, T->Rot); }
    for (int a = 0; a < 3; a++) T->piv[a] = n->p[a] + G[a * 3] * piv[0] + G[a * 3 + 1] * piv[1] + G[a * 3 + 2] * piv[2];
    memcpy(T->A, T->Rot, sizeof T->A); double Ap[3]; for (int a = 0; a < 3; a++) Ap[a] = T->A[a * 3] * T->piv[0] + T->A[a * 3 + 1] * T->piv[1] + T->A[a * 3 + 2] * T->piv[2];
    for (int a = 0; a < 3; a++) T->t[a] = -Ap[a] + T->piv[a] + (p[a] - n->p[a]); T->on = 1;
}
static const char *kBonePar(const char *c, double *k) { for (int i = 0; i < NKBN; i++) if (!strcmp(KBN_[i].b, c)) { *k = KBN_[i].k; return KBN_[i].a; } return NULL; }
static void kMv(const double *M, const double *v, double *o);
/* ---- 뼈 ↔ 노드 트리 (0.9.8): 뼈 부모 (노드 번호 · 없으면 -1) · 트리 표시 순서 · 부모를 고치면 뼈 자식이 따라옴 · 코드로 ---- */
static int kBoneParN(int i, double *k) { if (i < 0 || i >= NN || isGroup(i)) return -1; for (int b = 0; b < NKBN; b++) { if (KBN_[b].k <= 0 || kPartN(KBN_[b].b) != i) continue; int a = kPartN(KBN_[b].a); if (a >= 0 && a != i) { if (k) *k = KBN_[b].k; return a; } } return -1; }
static int kBoneDepth(int i) { int d = 0; for (int c = kBoneParN(i, NULL); c >= 0 && d < 32; c = kBoneParN(c, NULL)) d++; return d; }
static int TORD[4096], NTORD;   /* 노드 칸에 보이는 차례 (묶음 → 부분 · 부분 아래 뼈 자식) */
static void tOrdVisit(int i, char *seen) {
    if (i < 0 || i >= NN || seen[i] || NTORD >= 4096) return; seen[i] = 1; TORD[NTORD++] = i;
    for (int j = 0; j < NN; j++) if (!seen[j] && kBoneParN(j, NULL) == i) tOrdVisit(j, seen);   /* 뼈 자식 */
    if (isGroup(i)) for (int j = 0; j < NN; j++) if (!seen[j] && ND[j].par == i) { int bp = kBoneParN(j, NULL); if (bp < 0 || bp == j) tOrdVisit(j, seen); }
    if (isGroup(i)) for (int j = 0; j < NN; j++) if (!seen[j] && ND[j].par == i) tOrdVisit(j, seen);   /* 뼈 부모가 다른 묶음에 있는 것 */
}
static void tOrdBuild(void) {
    NTORD = 0; if (NN <= 0) return; char *seen = calloc((size_t)NN, 1); if (!seen) { for (int i = 0; i < NN && i < 4096; i++) TORD[NTORD++] = i; return; }
    for (int i = 0; i < NN; i++) if (ND[i].par < 0 && kBoneParN(i, NULL) < 0) tOrdVisit(i, seen);
    for (int i = 0; i < NN; i++) tOrdVisit(i, seen); free(seen);
}
static void kBoneFollow(int i, const double *piv, const double *Rd, const double *dp, char *seen, int depth) {   /* i 의 뼈 자식들을 piv 둘레로 Rd 만큼 돌리고 dp 만큼 옮김 */
    if (depth > 32) return;
    for (int j = 0; j < NN; j++) { if (seen[j] || kBoneParN(j, NULL) != i) continue; seen[j] = 1; Node *n = &ND[j]; double d[3] = {n->p[0] - piv[0], n->p[1] - piv[1], n->p[2] - piv[2]}, w[3], R0[9], R1[9], bo[3];
        kMv(Rd, d, w); for (int a = 0; a < 3; a++) n->p[a] = piv[a] + w[a] + dp[a]; rotMat(n->r, R0); mul3(Rd, R0, R1); matEuler(R1, n->r); kMv(Rd, n->bo, bo); memcpy(n->bo, bo, sizeof bo);
        kBoneFollow(j, piv, Rd, dp, seen, depth + 1); }
}
static void kBoneRename(const char *old, const char *nw) {   /* 노드 이름을 바꾸면 뼈 · 애니메이션의 「묶음.부분」 도 */
    char *refs[64 * 2 + 16 * 64]; int nr = 0; for (int b = 0; b < NKBN; b++) { refs[nr++] = KBN_[b].a; refs[nr++] = KBN_[b].b; } for (int a = 0; a < NKAN; a++) for (int t = 0; t < KAN_[a].nt && nr < (int)(sizeof refs / sizeof *refs); t++) refs[nr++] = KAN_[a].tr[t].part;
    for (int r = 0; r < nr; r++) { char *s = refs[r], *d = strrchr(s, '.'), *nm = d ? d + 1 : s; if (strcmp(nm, old)) continue; char tmp[96]; snprintf(tmp, sizeof tmp, "%.*s%s", (int)(nm - s), s, nw); snprintf(s, 96, "%s", tmp); }
}
static int emitBones(Buf *b, const char *kf) {
    int n = 0; for (int k = 0; k < NKBN; k++) { int a = kPartN(KBN_[k].a), c = kPartN(KBN_[k].b); if (a < 0 || c < 0 || !inSel(a) || !inSel(c)) continue; n++;
        if (b) { if (fabs(KBN_[k].k - 1) < 1e-9) bput(b, "%s.setBone(\"%s\", \"%s\");\r\n", kf, KBN_[k].a, KBN_[k].b); else bput(b, "%s.setBone(\"%s\", \"%s\", %g);\r\n", kf, KBN_[k].a, KBN_[k].b, KBN_[k].k); } }
    return n;
}
static int emitAnims(Buf *b, const char *kf) {
    int n = 0, vu[32] = {0};
    for (int a = 0; a < NKAN; a++) { KAn *A = &KAN_[a]; int o = kPartN(A->owner); if (o < 0 || !inSel(o) || !A->np) continue; n++; for (int t = 0; t < A->nt; t++) for (int i = 0; i < NKVC; i++) if (A->tr[t].ty == 2 && !strcmp(KVC[i].id, A->tr[t].axis)) vu[i] = 1; }
    if (!b || !n) return n;
    for (int i = 0; i < NKVC; i++) if (vu[i]) bput(b, "%s.setVector([%g, %g, %g], \"%s\");\r\n", kf, KVC[i].v[0], KVC[i].v[1], KVC[i].v[2], KVC[i].id);
    for (int a = 0; a < NKAN; a++) { KAn *A = &KAN_[a]; int o = kPartN(A->owner); if (o < 0 || !inSel(o) || !A->np) continue;
        bput(b, "%s.setAnim(\"%s\", \"%s\");\r\n", kf, A->owner, A->id);
        for (int i = 0; i < A->np; i++) bput(b, "%s.setPoint(\"%s\", \"%s\", %g);\r\n", kf, A->pid[i], A->id, A->pms[i]);
        for (int t = 0; t < A->nt; t++) { KTr *M = &A->tr[t]; if (isnan(kAnMs(A, M->p1)) || isnan(kAnMs(A, M->p2))) continue;
            if (M->ty == 2) bput(b, "%s.setPointMovement(\"%s\", [\"%s\", \"%s\"], 2, \"%s\", %g, false, %d);\r\n", kf, M->part, M->p1, M->p2, M->axis, M->ang, M->ease);
            else bput(b, "%s.setPointMovement(\"%s\", [\"%s\", \"%s\"], %d, [%g, %g, %g], [%g, %g, %g], %d);\r\n", kf, M->part, M->p1, M->p2, M->ty, M->a[0], M->a[1], M->a[2], M->b[0], M->b[1], M->b[2], M->ease); }
        if (A->clean) bput(b, "%s.setClearMotion(\"%s\");\r\n", kf, A->id); }
    return n;
}
static void kMv(const double *M, const double *v, double *o) { for (int a = 0; a < 3; a++) o[a] = M[a * 3] * v[0] + M[a * 3 + 1] * v[1] + M[a * 3 + 2] * v[2]; }
static void kPose(const KAn *A, double t) {   /* ND 를 그 시각 자세로 (그리기 전 · 다음에 되돌림) */
    const char *parts[96]; int np = 0;
    for (int i = 0; i < A->nt && np < 96; i++) { int f = 0; for (int j = 0; j < np; j++) if (!strcmp(parts[j], A->tr[i].part)) f = 1; if (!f) parts[np++] = A->tr[i].part; }
    int own = np;
    for (int grow = 1; grow && np < 96; ) { grow = 0; for (int b = 0; b < NKBN && np < 96; b++) { int ha = 0, hb = 0; for (int i = 0; i < np; i++) { if (!strcmp(parts[i], KBN_[b].a)) ha = 1; if (!strcmp(parts[i], KBN_[b].b)) hb = 1; } if (ha && !hb) { parts[np++] = KBN_[b].b; grow = 1; } } }
    KT T[96]; for (int i = 0; i < np; i++) kOwn(A, parts[i], t, i < own, &T[i]);
    int dep[96]; for (int i = 0; i < np; i++) { dep[i] = 0; const char *c = parts[i]; double k; for (int g = 0; g < 32 && (c = kBonePar(c, &k)); g++) dep[i]++; }
    for (int d = 1; d < 32; d++) for (int i = 0; i < np; i++) if (dep[i] == d) {
        double k; const char *pa = kBonePar(parts[i], &k); int pi = -1; for (int j = 0; j < np; j++) if (!strcmp(parts[j], pa)) pi = j; if (pi < 0 || k <= 0) continue; if (k > 1) k = 1;
        double Rk[9], TJ[3], tg[3], RJ[3], A2[9], R2[9], t2[3]; kRotPow(T[pi].Rot, k, Rk); kMv(T[pi].A, T[i].piv, TJ); for (int q = 0; q < 3; q++) tg[q] = T[i].piv[q] + k * (TJ[q] + T[pi].t[q] - T[i].piv[q]);
        kMv(Rk, T[i].piv, RJ); mul3(Rk, T[i].A, A2); mul3(Rk, T[i].Rot, R2); kMv(Rk, T[i].t, t2); memcpy(T[i].A, A2, sizeof A2); memcpy(T[i].Rot, R2, sizeof R2); for (int q = 0; q < 3; q++) T[i].t[q] = t2[q] + tg[q] - RJ[q];
    }
    for (int i = 0; i < np; i++) { int g = kPartN(parts[i]); if (g < 0) continue;
        for (int j = 0; j < NN; j++) { if (j != g && !under(j, g)) continue; Node *n = &ND[j]; double c[3], R0[9], R1[9]; kMv(T[i].A, n->p, c); for (int q = 0; q < 3; q++) n->p[q] = c[q] + T[i].t[q]; rotMat(n->r, R0); mul3(T[i].Rot, R0, R1); matEuler(R1, n->r); } }
}

/* ================= 값 적용 (칩 · 끌기 · 칸 입력) ================= */
static void treeBuild(void) { if (PREV) InvalidateRect(PREV, NULL, FALSE); }
static void propLoad(void) { if (PREV) InvalidateRect(PREV, NULL, FALSE); }
static int validId(const char *s) { if (!*s || isdigit((unsigned char)*s)) return 0; for (; *s; s++) if (!(isalnum((unsigned char)*s) || *s == '_' || (unsigned char)*s >= 0x80)) return 0; return 1; }
static void moveTree(int g, const double *d) { for (int i = 0; i < NN; i++) if (under(i, g)) for (int a = 0; a < 3; a++) ND[i].p[a] += d[a]; }
static void groupXf(int g, const double *Rd, const double *sc) {   /* 묶음의 부분을 무게 중심 둘레로 돌림 (Rd · 세계) · 늘림 (sc · 묶음 축) */
    double c[3]; memcpy(c, ND[g].p, sizeof c); double Rg[9], Rt[9]; rotMat(ND[g].r, Rg); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Rt[i * 3 + j] = Rg[j * 3 + i];
    for (int i = 0; i < NN; i++) { if (!under(i, g)) continue; Node *n = &ND[i]; double d[3] = {n->p[0] - c[0], n->p[1] - c[1], n->p[2] - c[2]}, l[3], w[3];
        if (sc) { for (int a = 0; a < 3; a++) l[a] = Rt[a * 3] * d[0] + Rt[a * 3 + 1] * d[1] + Rt[a * 3 + 2] * d[2]; for (int a = 0; a < 3; a++) l[a] *= sc[a]; for (int a = 0; a < 3; a++) w[a] = Rg[a * 3] * l[0] + Rg[a * 3 + 1] * l[1] + Rg[a * 3 + 2] * l[2];
            if (!isGroup(i)) { for (int a = 0; a < 3; a++) { n->s[a] *= sc[a]; n->bs[a] *= sc[a]; n->bo[a] *= sc[a]; n->cm[a] *= sc[a]; } n->brad *= fmax(sc[0], fmax(sc[1], sc[2])); } }
        else { for (int a = 0; a < 3; a++) w[a] = Rd[a * 3] * d[0] + Rd[a * 3 + 1] * d[1] + Rd[a * 3 + 2] * d[2];
            double Rn[9]; rotMat(n->r, Rn); mul3(Rd, Rn, Rn); matEuler(Rn, n->r);
            double bo[3]; for (int a = 0; a < 3; a++) bo[a] = Rd[a * 3] * n->bo[0] + Rd[a * 3 + 1] * n->bo[1] + Rd[a * 3 + 2] * n->bo[2]; memcpy(n->bo, bo, sizeof bo); }
        for (int a = 0; a < 3; a++) n->p[a] = c[a] + w[a]; }
}
/* 칸 번호: 0~2 위치 · 3~5 돌림 · 6~8 크기 · 9~11 몸 크기 (공 = 9 반지름) · 12~14 무게 중심 · 20 id · 23 색 (#) · 24 변 */
/* (0.10.0a) 페이지 좌표 (pcd · PageJaw) — 2D 위치를 페이지 px (맨 위 · 왼쪽 = 0 · 아래로 +) 로 보이고 고침 (값은 세계 좌표 그대로 저장)
 *   변환 = 실행기가 쓴 build/jdh/pcd.txt (게임 칸이 있는 PageJaw 게임을 Dev. 에서 한 번 실행하면 생김): 페이지 x = A + B·x · y = C − B·y */
static int PCDV; static double PCDM[3];
static int pcdOn(void) { return PCDV && DIM2; }
static int pcdLoad(void) {
    const wchar_t *pj = H->project ? H->project() : NULL; if (!pj || !pj[0]) return 0;
    wchar_t f[600]; _snwprintf(f, 600, L"%ls\\build\\jdh\\pcd.txt", pj); f[599] = 0; FILE *o = _wfopen(f, L"rb"); if (!o) return 0;
    double m[6]; int on = 0, k = fscanf(o, "pcd %d %lf %lf %lf %lf %lf %lf", &on, &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]); fclose(o);
    if (k != 7 || !on || fabs(m[4]) < 1e-9) return 0; PCDM[0] = m[3]; PCDM[1] = m[4]; PCDM[2] = m[5]; return 1;
}
static double pcdTo(int a, double v) { return a == 0 ? PCDM[0] + PCDM[1] * v : PCDM[2] - PCDM[1] * v; }
static double pcdFrom(int a, double v) { return a == 0 ? (v - PCDM[0]) / PCDM[1] : (PCDM[2] - v) / PCDM[1]; }
static void nodeVals(const Node *n, double *v) { for (int a = 0; a < 3; a++) { v[a] = n->p[a]; v[3 + a] = n->r[a]; v[6 + a] = n->s[a]; v[9 + a] = n->body == 2 ? (a ? 0 : n->brad) : n->bs[a]; v[12 + a] = n->cm[a]; } }
static int kMvEdit(const double *v); static int MVON;
static void applyVals(const double *v, int undoable) {
    if (SELN < 0 || SELN >= NN) return; if (kMvEdit(v)) return;   /* 무브먼트를 고른 채 = 그 끝값을 고침 (0.9.8) */ Node *n = &ND[SELN]; int grp = isGroup(SELN);
    int changed = 0; for (int a = 0; a < 9; a++) { double old = a < 3 ? n->p[a] : a < 6 ? n->r[a - 3] : n->s[a - 6]; if (fabs(old - v[a]) > 1e-9) changed = 1; }
    if (!grp && n->body) { if (n->body == 2) { if (fabs(v[9] - n->brad) > 1e-9) changed = 1; } else for (int a = 0; a < 3; a++) if (fabs(v[9 + a] - n->bs[a]) > 1e-9) changed = 1; for (int a = 0; a < 3; a++) if (fabs(v[12 + a] - n->cm[a]) > 1e-9) changed = 1; }
    if (!changed) return; if (undoable) snap();
    if (grp) {
        double d[3] = {v[0] - n->p[0], v[1] - n->p[1], v[2] - n->p[2]}; moveTree(SELN, d); for (int a = 0; a < 3; a++) n->p[a] = v[a];
        if (fabs(v[3] - n->r[0]) + fabs(v[4] - n->r[1]) + fabs(v[5] - n->r[2]) > 1e-9) { double Ro[9], Rn[9], Rd[9], Rt[9]; rotMat(n->r, Ro); rotMat(v + 3, Rn); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Rt[i * 3 + j] = Ro[j * 3 + i]; mul3(Rn, Rt, Rd); groupXf(SELN, Rd, NULL); memcpy(n->r, v + 3, sizeof n->r); }
        double sc[3]; int ss = 0; for (int a = 0; a < 3; a++) { sc[a] = fabs(n->s[a]) > 1e-12 ? v[6 + a] / n->s[a] : 1; if (fabs(sc[a] - 1) > 1e-9) ss = 1; } if (ss) { groupXf(SELN, NULL, sc); memcpy(n->s, v + 6, sizeof n->s); }
    } else {
        double piv[3] = {0, 0, 0}, Ro[9], Rn[9], Rt[9], Rd[9], dp[3] = {v[0] - n->p[0], v[1] - n->p[1], v[2] - n->p[2]}; int hasB = 0;
        for (int j = 0; j < NN && !hasB; j++) if (kBoneParN(j, NULL) == SELN) hasB = 1;
        if (hasB) { KT T0; kOwn(NULL, n->id, 0, 0, &T0); memcpy(piv, T0.piv, sizeof piv); rotMat(n->r, Ro); rotMat(v + 3, Rn); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Rt[i * 3 + j] = Ro[j * 3 + i]; mul3(Rn, Rt, Rd); }
        if (hasB) { char *seen = calloc((size_t)NN, 1); if (seen) { seen[SELN] = 1; kBoneFollow(SELN, piv, Rd, dp, seen, 0); free(seen); } n = &ND[SELN]; }   /* 뼈 자식이 따라옴 (관절 둘레로) */
        for (int a = 0; a < 3; a++) { n->p[a] = v[a]; n->r[a] = v[3 + a]; n->s[a] = v[6 + a]; }
        if (n->body == 2) n->brad = fabs(v[9]); else if (n->body) for (int a = 0; a < 3; a++) n->bs[a] = v[9 + a];
        if (n->body) for (int a = 0; a < 3; a++) n->cm[a] = v[12 + a];
    }
    groupsCm(); refresh(0);
}
static void setBody(int b) {
    if (SELN < 0 || SELN >= NN || isGroup(SELN)) return; Node *n = &ND[SELN]; if (b < 0 || b > 2 || b == n->body) return;
    if (is2k(n->kind)) { if (b == 2) return; snap(); n->body = b; if (b) { n->rest = 0; n->nograv = 0; n->bs[0] = fabs(n->s[0]); n->bs[1] = fabs(n->s[1]); n->bs[2] = 1; } memset(n->bo, 0, sizeof n->bo); if (!b) memset(n->cm, 0, sizeof n->cm); refresh(1); return; }
    snap(); if (!n->body) { n->rest = 0.3; n->nograv = 0; } n->body = b;
    if (b == 1) { for (int a = 0; a < 3; a++) n->bs[a] = fabs(n->s[a]); if (!strcmp(n->kind, "plane")) n->bs[1] = 0.05; } if (b == 2) n->brad = fmax(fabs(n->s[0]), fmax(fabs(n->s[1]), fabs(n->s[2]))) / 2;
    memset(n->bo, 0, sizeof n->bo); if (!b) memset(n->cm, 0, sizeof n->cm);
    groupsCm(); refresh(1);
}
static void applyField(int f, const wchar_t *txt) {
    if (SELN < 0 || SELN >= NN) return; Node *n = &ND[SELN]; int grp = isGroup(SELN);
    char u[64]; WideCharToMultiByte(CP_UTF8, 0, txt, -1, u, 64, NULL, NULL); u[63] = 0; { char *a = u; while (*a == ' ') a++; memmove(u, a, strlen(a) + 1); size_t L = strlen(u); while (L && u[L - 1] == ' ') u[--L] = 0; }
    if (f == 20) { if (!strcmp(u, n->id)) return; if (!validId(u)) { H->status(T(L"M_IDBAD")); return; } if (findN(u) >= 0) { H->status(T(L"M_IDDUP")); return; } snap(); kBoneRename(n->id, u); snprintf(n->id, sizeof n->id, "%s", u); refresh(1); return; }
    if (f == 23) { if (grp) return; if (u[0] != '#') { memmove(u + 1, u, 62); u[0] = '#'; } u[7] = 0;
        const char *cur = FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color; if (!_stricmp(u, cur)) return;
        if (hexC(u, 0xFFFFFFFF) == 0xFFFFFFFF) return; snap();
        if (FACE > 0) snprintf(n->fcol[FACE - 1], 8, "%s", u); else { snprintf(n->color, 8, "%s", u); memset(n->fcol, 0, sizeof n->fcol); } refresh(0); return; }
    if (f == 31) { char *e; long v = strtol(u, &e, 10); if (e == u || v == n->layer) return; snap(); ND[SELN].layer = (int)v; refresh(0); return; }   /* (0.10.0) 레이어 */
    if (f == 26 || f == 29 || f == 30) { double q[4]; int k = sscanf(u, "%lf %lf %lf %lf", &q[0], &q[1], &q[2], &q[3]); if (k < 0) k = 0;   /* (0.9.8) 값 여럿 (띄어 씀) */
        if (f == 26 && hasPts(n)) { if (k < 1) return; int r = (int)q[0], bl = !strcmp(n->kind, "blob"); if (r < (bl ? 6 : 3)) r = bl ? 6 : 3; if (r > (bl ? 96 : 128)) r = bl ? 96 : 128; if (r == n->res) return; snap(); ND[SELN].res = r; }
        else if (f == 26) { if (strcmp(n->kind, "shape")) return; snap(); n = &ND[SELN]; n->npr = k; for (int z = 0; z < k; z++) n->prm[z] = q[z]; }
        else if (f == 29) { int bl = !strcmp(n->kind, "blob"); if (!hasPts(n) || k < (bl ? 4 : 2) || PTI >= n->nbl) return; snap(); n = &ND[SELN]; for (int z = 0; z < (bl ? 4 : 2); z++) n->bl[PTI][z] = (float)q[z]; }
        else { if (!n->ncv || k < 3 || q[2] < 0 || q[2] > 6) return; snap(); n = &ND[SELN]; float *c = n->cv[n->ncv - 1]; c[0] = (float)(int)q[0]; c[1] = (float)q[1]; c[2] = (float)(int)q[2]; }
        refresh(0); return; }
    char *e; double d = strtod(u, &e); if (e == u) return;
    if (f == 24) { int k = (int)d; if (!n->sides || k == n->sides) return; snap(); if (!strcmp(n->kind, "plg")) plg2(n, k); else prism(n, k); refresh(0); return; }
    if (f < 2 && pcdOn()) d = pcdFrom(f, d);   /* 페이지 px → 세계 좌표 */
    if (f < 0 || f > 14) return; double v[15]; nodeVals(n, v); v[f] = d; applyVals(v, 1);
}

/* ================= 편집 동작 ================= */
static void pickColorApply(COLORREF c);
static void uniqueId(const char *base, char *o, int on) { for (int k = 1; k < 10000; k++) { snprintf(o, on, "%s%d", base, k); if (findN(o) < 0) return; } }
static void selectNode(int i);
static void addShape(int what) {   /* 0 큐브 · 1 공 · 2 판 · 3 다각형 (2D: 0 사각형 · 1 원 · 3 다각형) */
    if (DIM2) { if (what == 2) return; static const char *B2[] = {"box", "circle", "", "poly"}, *K2_[] = {"rect", "circle", "", "plg"};
        snap(); double at[3] = {0, 0, 0}; if (SELN >= 0 && SELN < NN) { memcpy(at, ND[SELN].p, sizeof at); at[0] += fabs(ND[SELN].s[0]) / 2 + 60; }
        Node *n = addNode(); uniqueId(B2[what], n->id, sizeof n->id); snprintf(n->kind, sizeof n->kind, "%s", K2_[what]); snprintf(n->color, 8, what == 1 ? "#4de2b4" : what == 3 ? "#ffd166" : "#ff5d8f");
        memcpy(n->p, at, sizeof at); n->p[2] = 0; n->s[0] = what == 3 ? 100 : 80; n->s[1] = 80; n->s[2] = 1; if (what == 3) plg2(n, 3);
        if (NN == 1) fitView(); selectNode(NN - 1); return; }
    static const char *B[] = {"cube", "ball", "plate", "poly"}, *K[] = {"cube", "sphere", "plane", "mesh"};
    snap(); int par = SELN >= 0 && SELN < NN ? (isGroup(SELN) ? SELN : ND[SELN].par) : -1;
    double at[3] = {0, 0, 0}; if (SELN >= 0 && SELN < NN) { memcpy(at, ND[SELN].p, sizeof at); if (!isGroup(SELN)) at[0] += fabs(ND[SELN].s[0]) + 0.2; }
    Node *n = addNode(); uniqueId(B[what], n->id, sizeof n->id); snprintf(n->kind, sizeof n->kind, "%s", K[what]); snprintf(n->color, 8, what == 1 ? "#b69cff" : what == 2 ? "#7fbf7f" : what == 3 ? "#ffd166" : "#e08040");
    memcpy(n->p, at, sizeof at); n->par = par; if (what == 2) { n->s[0] = n->s[2] = 4; }
    if (what == 3) prism(n, 6);
    parentsFirst(); groupsCm(); if (NN == 1) fitView(); treeBuild(); selectNode(findN(n->id) >= 0 ? findN(ND[NN - 1].id) : NN - 1);
}
static void undoDrop(void);
/* (0.9.8) 도형 · 회전체 · 메타볼 · 직접 만든 면 만들기 */
static void addKind(int a) {
    if (DIM2) return; snap(); int par = SELN >= 0 && SELN < NN ? (isGroup(SELN) ? SELN : ND[SELN].par) : -1;
    double at[3] = {0, 0, 0}; if (SELN >= 0 && SELN < NN) { memcpy(at, ND[SELN].p, sizeof at); if (!isGroup(SELN)) at[0] += fabs(ND[SELN].s[0]) + 0.2; }
    static const char *PAL[] = {"#7fb3ff", "#ff9f6e", "#e8c26a", "#8fd18f", "#ff7fb0", "#9fd8ff", "#c8a07a", "#b69cff", "#d0d0d0", "#a0c4a0", "#e0b090", "#9ab0c8"};
    Node *n = addNode();
    if (a < A_SH0 + NSHK) { int k = a - A_SH0; uniqueId(SHK[k], n->id, sizeof n->id); snprintf(n->kind, sizeof n->kind, "shape"); snprintf(n->shp, sizeof n->shp, "%s", SHK[k]); snprintf(n->color, 8, "%s", PAL[k]); }
    else if (a == A_LATHE) { static const float L[6][2] = {{0, -.5f}, {.3f, -.5f}, {.45f, -.15f}, {.2f, .3f}, {.28f, .5f}, {0, .5f}}; uniqueId("vase", n->id, sizeof n->id); snprintf(n->kind, sizeof n->kind, "lathe"); snprintf(n->color, 8, "#6fb7c9");
        n->nbl = 6; for (int k = 0; k < 6; k++) { n->bl[k][0] = L[k][0]; n->bl[k][1] = L[k][1]; } n->res = 24; }
    else if (a == A_BLOB) { static const float B[3][4] = {{-.28f, 0, 0, .35f}, {.28f, 0, 0, .35f}, {0, .3f, 0, .25f}}; uniqueId("blob", n->id, sizeof n->id); snprintf(n->kind, sizeof n->kind, "blob"); snprintf(n->color, 8, "#7fe0c0");
        n->nbl = 3; memcpy(n->bl, B, sizeof B); n->res = 32; }
    else { uniqueId("surf", n->id, sizeof n->id); snprintf(n->kind, sizeof n->kind, "surface"); snprintf(n->color, 8, "#ffd166"); hexPrism(n); }
    memcpy(n->p, at, sizeof at); n->par = par; PTI = 0; char nid[64]; snprintf(nid, sizeof nid, "%s", n->id);
    parentsFirst(); groupsCm(); if (NN == 1) fitView(); treeBuild(); selectNode(findN(nid));
}
static int smoothable(int i) { return i >= 0 && i < NN && !isGroup(i) && !is2k(ND[i].kind) && strcmp(ND[i].kind, "plane"); }
static void setSmoothSel(int lv) {   /* -1 평평 · 0 부드러운 음영 · 1 ~ 3 세분화 — 묶음이면 안의 부분 전부 */
    if (SELN < 0 || SELN >= NN) { H->status(T(L"M_SEL")); return; } snap(); int any = 0;
    for (int i = 0; i < NN; i++) if ((i == SELN || under(i, SELN)) && smoothable(i)) { ND[i].smo = lv + 2; any = 1; }
    if (!any) { undoDrop(); H->status(T(L"M_SEL")); return; } refresh(0);
}
static void toSurface(void) {   /* 도형 · 회전체 · 메타볼 · 큐브 · 다각형 → 직접 만든 면 (꼭짓점 · 면을 코드로 · 160 개까지) */
    if (!smoothable(SELN)) { H->status(T(L"M_SEL")); return; } Node *n = &ND[SELN]; ShPM pm; if (!nodePM(n, &pm, 0)) { shFree(&pm); H->status(T(L"M_SEL")); return; }
    for (int k = 0; k < n->ncv; k++) { int fc = (int)n->cv[k][0]; if (fc < 0 || fc > pm.nf) continue; ShPM o; int cs = smoLevel(n) >= 1; shBulge(&pm, &o, fc, n->cv[k][1], (int)n->cv[k][2], cs ? 2 : 6, cs ? 1 : 4); shFree(&pm); pm = o; }
    int big = pm.nv > MV || pm.nf > MF; for (int f = 0; f < pm.nf && !big; f++) if (pm.fo[f + 1] - pm.fo[f] > 8) big = 1;
    if (big) { shFree(&pm); H->status(T(L"M_TOOBIG")); return; }
    snap(); n = &ND[SELN]; if (!n->smo && isShapeK(n->kind)) n->smo = 2;   /* 도형의 부드러운 음영은 그대로 */
    n->nv = pm.nv; for (int k = 0; k < pm.nv; k++) for (int c = 0; c < 3; c++) n->v[k][c] = (float)(round(pm.v[k][c] * 1e4) / 1e4);
    n->nf = pm.nf; for (int f = 0; f < pm.nf; f++) { int a = pm.fo[f], m = pm.fo[f + 1] - a; for (int c = 0; c < 8; c++) n->f[f][c] = (short)(c < m ? pm.fc[a + c] : -1); n->fk[f] = (unsigned char)m; }
    snprintf(n->kind, sizeof n->kind, "surface"); n->sides = 0; n->nbl = 0; n->ncv = 0; shFree(&pm); H->status(T(L"M_MESHOK")); refresh(1);
}
static void ptAdd(int del) {   /* 회전체 · 메타볼: 고른 점 뒤에 하나 더 (가운데 · 옆으로) · 빼기 */
    if (SELN < 0 || SELN >= NN || !hasPts(&ND[SELN])) { H->status(T(L"M_SEL")); return; } Node *n = &ND[SELN]; int bl = !strcmp(n->kind, "blob");
    if (PTI >= n->nbl) PTI = n->nbl - 1; if (PTI < 0) PTI = 0;
    if (del) { if (n->nbl <= (bl ? 1 : 2)) return; snap(); n = &ND[SELN]; memmove(n->bl[PTI], n->bl[PTI + 1], sizeof n->bl[0] * (n->nbl - PTI - 1)); n->nbl--; if (PTI >= n->nbl) PTI = n->nbl - 1; refresh(0); return; }
    if (n->nbl >= 32) return; snap(); n = &ND[SELN]; float q[4]; memcpy(q, n->bl[PTI], sizeof q);
    if (bl) { q[0] += q[3] > 0 ? q[3] * 0.8f : 0.2f; } else if (PTI + 1 < n->nbl) { for (int c = 0; c < 2; c++) q[c] = (q[c] + n->bl[PTI + 1][c]) / 2; if (q[0] < 0.05f && PTI + 1 < n->nbl) q[0] = 0.2f; } else q[1] += 0.2f;
    memmove(n->bl[PTI + 2], n->bl[PTI + 1], sizeof n->bl[0] * (n->nbl - PTI - 1)); memcpy(n->bl[PTI + 1], q, sizeof q); n->nbl++; PTI++; refresh(0);
}
static void curveAdd(int del) {   /* 면 곡선: 더하기 = 고른 면 (큐브 「면」 칸 · 아니면 모든 면) 을 둥근 지붕으로 · 빼기 = 마지막 것 */
    if (!smoothable(SELN)) { H->status(T(L"M_SEL")); return; } Node *n = &ND[SELN];
    if (del) { if (!n->ncv) return; snap(); ND[SELN].ncv--; refresh(0); return; }
    if (n->ncv >= 8) return; snap(); n = &ND[SELN]; float *c = n->cv[n->ncv++]; c[0] = (float)(!strcmp(n->kind, "cube") ? FACE : 0); c[1] = 0.25f; c[2] = 6; refresh(0);
}
static void removeAt(int g, int keepKids) {   /* g 를 뺌 · keepKids = 그 안의 것을 한 겹 위로 (아니면 같이 지움) */
    int *map = malloc(sizeof(int) * (NN + 1)), keep = 0, up = ND[g].par;
    for (int i = 0; i < NN; i++) map[i] = i == g || (!keepKids && under(i, g)) ? -1 : keep++;
    Node *o = malloc(sizeof(Node) * (keep ? keep : 1));
    for (int i = 0; i < NN; i++) if (map[i] >= 0) { o[map[i]] = ND[i]; int p = ND[i].par; if (p == g) p = up; o[map[i]].par = p >= 0 ? map[p] : -1; }
    memcpy(ND, o, sizeof(Node) * keep); NN = keep; SELN = up >= 0 ? map[up] : (NN ? (g < NN ? g : NN - 1) : -1); free(o); free(map);
}
static void delSel(void) {   /* 지우기: 묶음이면 안의 것까지 */
    if (SELN < 0 || SELN >= NN) return; snap(); removeAt(SELN, 0); groupsCm(); refresh(1);
}
static void ungroupSel(void) { if (SELN < 0 || SELN >= NN || !isGroup(SELN)) return; snap(); removeAt(SELN, 1); groupsCm(); refresh(1); }
static void groupChecked(void) {
    if (DIM2) { H->status(T(L"M_2DGRP")); return; }
    int sel[256], n = 0, par = -2;
    for (int i = 0; i < NN && n < 256; i++) if (ND[i].chk) { int skip = 0; for (int k = 0; k < n; k++) if (under(i, sel[k])) skip = 1; if (skip) continue; if (par == -2) par = ND[i].par; else if (par != ND[i].par) { H->status(T(L"M_NEEDTWO")); return; } sel[n++] = i; }
    if (n < 2) { H->status(T(L"M_NEEDTWO")); return; }
    snap(); Node *g = addNode(); uniqueId("group", g->id, sizeof g->id); snprintf(g->kind, sizeof g->kind, "group"); g->par = par; int gi = NN - 1; char gid[64]; snprintf(gid, sizeof gid, "%s", g->id);
    for (int k = 0; k < n; k++) { ND[sel[k]].par = gi; ND[sel[k]].chk = 0; }
    parentsFirst(); groupsCm(); SELN = findN(gid); refresh(1);
}

/* ---- 복사 · 붙여넣기 · 열기 · 저장 ---- */
static HMODULE comdlg(void) { static HMODULE m; if (!m) m = LoadLibraryW(L"comdlg32.dll"); return m; }   /* jdh plugin build 가 comdlg32 를 링크하지 않음 → 불러 씀 */
static void toClip(const char *u) {
    int n = MultiByteToWideChar(CP_UTF8, 0, u, -1, NULL, 0); HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, n * sizeof(wchar_t)); if (!g) return;
    MultiByteToWideChar(CP_UTF8, 0, u, -1, (wchar_t *)GlobalLock(g), n); GlobalUnlock(g);
    if (OpenClipboard(VW)) { EmptyClipboard(); SetClipboardData(CF_UNICODETEXT, g); CloseClipboard(); } else GlobalFree(g);
}
static char *fromClip(void) {
    char *r = NULL; if (!OpenClipboard(VW)) return NULL; HANDLE g = GetClipboardData(CF_UNICODETEXT);
    if (g) { const wchar_t *w = GlobalLock(g); if (w) { int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL); r = malloc(n + 1); WideCharToMultiByte(CP_UTF8, 0, w, -1, r, n, NULL, NULL); } GlobalUnlock(g); }
    CloseClipboard(); return r;
}
static void doCopy(void) {
    if (!NN) return; Buf b = {0}; int n = emitAll(&b, 0, NULL); if (!b.s) return; toClip(b.s); free(b.s);
    wchar_t m[200]; _snwprintf(m, 200, T(L"M_COPIED"), n); m[199] = 0; H->status(m);
}
static void afterParse(int got, const wchar_t *from) {
    if (!got) { H->status(T(L"M_NOCODE")); return; }
    if (from) { _snwprintf(SRC, 200, L"%ls", from); SRC[199] = 0; InvalidateRect(VW, NULL, TRUE); }
    if ((SELN < 0 || SELN >= NN) && NN) SELN = 0; fitView(); refresh(1);
    wchar_t m[200]; _snwprintf(m, 200, T(L"M_PASTED"), got); m[199] = 0; H->status(m);
}
static void undoDrop(void) { if (NU) { NU--; free(UNDO[NU].n); } }
static void dimFor(const char *src);
static void doPaste(void) { char *t = fromClip(); if (!t) { H->status(T(L"M_NOCODE")); return; } dimFor(t); snap(); int got = parseCode(t); free(t); if (!got) undoDrop(); afterParse(got, NULL); }
static void fileDlg(int save) {
    typedef BOOL (WINAPI *Fn)(OPENFILENAMEW *); Fn fn = comdlg() ? (Fn)(void *)GetProcAddress(comdlg(), save ? "GetSaveFileNameW" : "GetOpenFileNameW") : NULL; if (!fn) return;
    if (save && !NN) return;
    wchar_t path[MAX_PATH] = L"model.jb", filt[200]; int fl = _snwprintf(filt, 190, L"%ls", T(L"FILTER")); if (fl < 0) fl = 0; filt[fl] = 0; wcscpy(filt + fl + 1, L"*.jb"); filt[fl + 6] = 0; filt[fl + 7] = 0;
    OPENFILENAMEW o; ZeroMemory(&o, sizeof o); o.lStructSize = sizeof o; o.hwndOwner = GetAncestor(VW, GA_ROOT); o.lpstrFilter = filt; o.lpstrFile = path; o.nMaxFile = MAX_PATH; o.lpstrDefExt = L"jb";
    const wchar_t *pj = H->project ? H->project() : NULL; if (pj && pj[0]) o.lpstrInitialDir = pj;
    o.Flags = save ? OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST : OFN_FILEMUSTEXIST;
    if (!save) path[0] = 0;
    if (!fn(&o)) return;
    if (save) {
        Buf b = {0}; emitAll(&b, 1, NULL); FILE *f = _wfopen(path, L"wb"); if (!f) { H->status(path); free(b.s); return; } fwrite(b.s, 1, b.n, f); fclose(f); free(b.s);
        wchar_t m[400]; _snwprintf(m, 400, T(L"M_SAVED"), path); m[399] = 0; H->status(m); H->log(m);
    } else {
        FILE *f = _wfopen(path, L"rb"); if (!f) return; fseek(f, 0, SEEK_END); long L = ftell(f); fseek(f, 0, SEEK_SET); char *t = malloc(L + 1); t[fread(t, 1, L, f)] = 0; fclose(f);
        dimFor(t); snap(); int oldN = NN; NN = 0; SELN = -1; int got = parseCode(!strncmp(t, "\xEF\xBB\xBF", 3) ? t + 3 : t); free(t);
        if (!got) { NN = oldN; memcpy(ND, UNDO[NU - 1].n, sizeof(Node) * NN); undoDrop(); }
        const wchar_t *bn = path; for (const wchar_t *q = path; *q; q++) if (*q == L'\\' || *q == L'/') bn = q + 1; afterParse(got, bn);
    }
}
static void pickColor(void) {
    if (SELN < 0 || SELN >= NN || isGroup(SELN)) return; typedef BOOL (WINAPI *Fn)(CHOOSECOLORW *); Fn fn = comdlg() ? (Fn)(void *)GetProcAddress(comdlg(), "ChooseColorW") : NULL; if (!fn) return;
    static COLORREF cust[16]; Node *n = &ND[SELN]; CHOOSECOLORW c; ZeroMemory(&c, sizeof c); c.lStructSize = sizeof c; c.hwndOwner = GetAncestor(VW, GA_ROOT); c.lpCustColors = cust;
    c.rgbResult = hexC(FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color, RGB(208, 208, 208)); c.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!fn(&c)) return; wchar_t w[16]; _snwprintf(w, 16, L"#%02x%02x%02x", GetRValue(c.rgbResult), GetGValue(c.rgbResult), GetBValue(c.rgbResult)); pickColorApply(c.rgbResult); (void)w;
}
static void setFull(int on) { FULL = on; if (H->sideMax) H->sideMax(SIDE, on ? 2 : 0); if (PREV) InvalidateRect(PREV, NULL, FALSE); }
/* 2D ↔ 3D: 노드 묶음을 따로 둠 (바꿔 끼움) · 2D 는 늘 전체화면 (나오면 전 상태로) · 되돌리기는 비움 */
static Node *ND_O; static int NN_O, CAPN_O, SELN_O = -1, FULL_O; static double CAM_O[6] = {0.6, 0.45, 0, 0, 0, 0}, RAD_O = 1;
static void setDim(int two) {
    two = !!two; if (LAYERCAKE_ON) { if (!two && H) H->status(T(L"M_NO3D")); return; }   /* LayerCake = 2D 만 (3D 는 ModelList) */
    if (two == DIM2) { if (two && !FULL) setFull(1); return; }
    Node *t = ND; ND = ND_O; ND_O = t; int a = NN; NN = NN_O; NN_O = a; a = CAPN; CAPN = CAPN_O; CAPN_O = a; a = SELN; SELN = SELN_O; SELN_O = a;
    double c[6] = {YAW, PIT, DIST, CEN[0], CEN[1], CEN[2]}, r = RAD; YAW = CAM_O[0]; PIT = CAM_O[1]; DIST = CAM_O[2]; CEN[0] = CAM_O[3]; CEN[1] = CAM_O[4]; CEN[2] = CAM_O[5]; RAD = RAD_O; memcpy(CAM_O, c, sizeof c); RAD_O = r;
    for (int k = 0; k < NU; k++) free(UNDO[k].n); NU = 0; FACE = 0; GDRAG = -1;
    DIM2 = two; if (DIST <= 0) fitView();
    if (two) { FULL_O = FULL; setFull(1); } else setFull(FULL_O);
    H->status(T(two ? L"M_TO2D" : L"M_TO3D")); refresh(1);
}
static int codeDim(const char *src) {   /* 글에 2D 모양만 있으면 2 · 3D 모양만 있으면 3 · 둘 다 · 없음 0 */
    int d2 = strstr(src, ".setObject(") || strstr(src, ".setObjCyl(") || strstr(src, ".setObjPlg("), d3 = strstr(src, ".setCube(") || strstr(src, ".setSphere(") || strstr(src, ".setPlane(") || strstr(src, ".setMesh(") || strstr(src, ".setModel(");
    return d2 && !d3 ? 2 : d3 && !d2 ? 3 : 0;
}
static void dimFor(const char *src) { int d = codeDim(src); if (d == 2 && !DIM2) setDim(1); else if (d == 3 && DIM2) setDim(0); }

/* ================= 미리보기 (GDI · 삼각형을 깊이 차례로 · 빛 하나) ================= */
typedef struct { POINT p[3]; double z; COLORREF c; int sel, node, face, tex; } Tri;
static Tri *TB; static int NT, CAPT;
static double CR[3], CU[3], CF[3], CE[3], CFOC; static int CW, CH;
static double K2;   /* 2D: 화면 픽셀 / 단위 */
static void camSet(int w, int h) {
    CW = w; CH = h;
    if (DIM2) { CE[0] = CEN[0]; CE[1] = CEN[1]; CE[2] = 1000; CF[0] = 0; CF[1] = 0; CF[2] = -1; CR[0] = 1; CR[1] = CR[2] = 0; CU[0] = 0; CU[1] = 1; CU[2] = 0; K2 = h / fmax(DIST, 1e-9); CFOC = h; return; } double cp = cos(PIT); CE[0] = CEN[0] + DIST * cp * sin(YAW); CE[1] = CEN[1] + DIST * sin(PIT); CE[2] = CEN[2] + DIST * cp * cos(YAW);
    for (int a = 0; a < 3; a++) CF[a] = CEN[a] - CE[a]; double L = sqrt(CF[0] * CF[0] + CF[1] * CF[1] + CF[2] * CF[2]); for (int a = 0; a < 3; a++) CF[a] /= L;
    CR[0] = -CF[2]; CR[1] = 0; CR[2] = CF[0]; L = sqrt(CR[0] * CR[0] + CR[2] * CR[2]); if (L < 1e-9) { CR[0] = 1; L = 1; } CR[0] /= L; CR[2] /= L;   /* F × 위 */
    CU[0] = CR[1] * CF[2] - CR[2] * CF[1]; CU[1] = CR[2] * CF[0] - CR[0] * CF[2]; CU[2] = CR[0] * CF[1] - CR[1] * CF[0];
    CFOC = h / 2.0 / tan(30 * M_PI / 180);
}
static int proj(const double *w, POINT *o, double *z) {
    if (DIM2) { o->x = (LONG)floor(CW / 2.0 + (w[0] - CEN[0]) * K2 + .5); o->y = (LONG)floor(CH / 2.0 - (w[1] - CEN[1]) * K2 + .5); *z = 1000 - w[2]; return 1; }
    double d[3] = {w[0] - CE[0], w[1] - CE[1], w[2] - CE[2]}, x = d[0] * CR[0] + d[1] * CR[1] + d[2] * CR[2], y = d[0] * CU[0] + d[1] * CU[1] + d[2] * CU[2]; *z = d[0] * CF[0] + d[1] * CF[1] + d[2] * CF[2];
    if (*z < 0.01) return 0; o->x = (LONG)(CW / 2 + CFOC * x / *z); o->y = (LONG)(CH / 2 - CFOC * y / *z); return 1;
}
static void xf(const Node *n, const double *R, const double *l, double *w) { for (int a = 0; a < 3; a++) w[a] = n->p[a] + R[a * 3] * l[0] * n->s[0] + R[a * 3 + 1] * l[1] * n->s[1] + R[a * 3 + 2] * l[2] * n->s[2]; }
static int CUR_N, CUR_F, CUR_T; static double Z2; static const double *TRN;   /* TRN = 그늘에 쓸 법선 (부드러운 음영 · 세계 · NULL = 면 법선) */
static void triAdd(const double *a, const double *b, const double *c, COLORREF col, int sel) {
    double z0, z1, z2; Tri t; if (!proj(a, &t.p[0], &z0) || !proj(b, &t.p[1], &z1) || !proj(c, &t.p[2], &z2)) return;
    if (DIM2) { t.c = col; t.z = Z2; t.sel = sel; t.node = CUR_N; t.face = 0; t.tex = CUR_T; if (NT == CAPT) { CAPT = CAPT ? CAPT * 2 : 1024; TB = realloc(TB, sizeof(Tri) * CAPT); } TB[NT++] = t; return; }   /* 2D: 앞뒤 없음 · 그늘 없음 · 만든 차례대로 위에 */
    double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, nn[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    double L = sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]); if (L < 1e-12) return;
    double toE[3] = {CE[0] - a[0], CE[1] - a[1], CE[2] - a[2]}; if (nn[0] * toE[0] + nn[1] * toE[1] + nn[2] * toE[2] <= 0) return;   /* 뒷면 */
    static const double LI[3] = {0.35, 0.8, 0.48}; double k = TRN ? 0.45 + 0.55 * fmax(0, TRN[0] * LI[0] + TRN[1] * LI[1] + TRN[2] * LI[2]) : 0.45 + 0.55 * fmax(0, (nn[0] * LI[0] + nn[1] * LI[1] + nn[2] * LI[2]) / L);
    t.c = RGB((int)(GetRValue(col) * k), (int)(GetGValue(col) * k), (int)(GetBValue(col) * k)); t.z = (z0 + z1 + z2) / 3; t.sel = sel; t.node = CUR_N; t.face = CUR_F; t.tex = CUR_T;
    if (NT == CAPT) { CAPT = CAPT ? CAPT * 2 : 1024; TB = realloc(TB, sizeof(Tri) * CAPT); } TB[NT++] = t;
}
static const double CUBE[6][4][3] = {   /* 실행기의 단위 큐브와 같은 면 차례 (1 위 · 2 +X · 3 -Z · 4 -X · 5 +Z · 6 아래) */
    {{-.5, .5, -.5}, {.5, .5, -.5}, {.5, .5, .5}, {-.5, .5, .5}}, {{.5, .5, .5}, {.5, .5, -.5}, {.5, -.5, -.5}, {.5, -.5, .5}},
    {{.5, .5, -.5}, {-.5, .5, -.5}, {-.5, -.5, -.5}, {.5, -.5, -.5}}, {{-.5, .5, -.5}, {-.5, .5, .5}, {-.5, -.5, .5}, {-.5, -.5, -.5}},
    {{-.5, .5, .5}, {.5, .5, .5}, {.5, -.5, .5}, {-.5, -.5, .5}}, {{-.5, -.5, .5}, {.5, -.5, .5}, {.5, -.5, -.5}, {-.5, -.5, -.5}} };
/* (0.9.8) 노드 → 다각형 메쉬 (shapes.h · 실행기와 같은 모양) — 0 = 이 종류는 아님 */
static int nodePM(const Node *n, ShPM *pm, int preview) {
    shInit(pm);
    if (!strcmp(n->kind, "shape")) shapeBuild(n->shp, n->prm, n->npr, pm);
    else if (!strcmp(n->kind, "lathe") && n->nbl >= 2) { double pr[32][2]; for (int k = 0; k < n->nbl; k++) { pr[k][0] = n->bl[k][0]; pr[k][1] = n->bl[k][1]; } shLathe(pm, (const double (*)[2])pr, n->nbl, n->res); }
    else if (!strcmp(n->kind, "blob") && n->nbl >= 1) { double B[32][4]; for (int k = 0; k < n->nbl; k++) for (int c = 0; c < 4; c++) B[k][c] = n->bl[k][c]; shBlob(pm, (const double (*)[4])B, n->nbl, preview && n->res > 40 ? 40 : n->res); }   /* 미리 보기는 촘촘함 40 까지 */
    else if ((!strcmp(n->kind, "surface") || !strcmp(n->kind, "mesh")) && n->nv) { for (int k = 0; k < n->nv; k++) shV(pm, n->v[k][0], n->v[k][1], n->v[k][2]);
        for (int f = 0; f < n->nf; f++) { int m = n->fk[f] ? n->fk[f] : n->f[f][3] >= 0 ? 4 : 3, ix[8]; for (int q = 0; q < m; q++) ix[q] = n->f[f][q]; shF(pm, 0, m, ix, NULL); } }
    else if (!strcmp(n->kind, "cube")) { for (int f = 0; f < 6; f++) { int ix[4]; for (int q = 0; q < 4; q++) ix[q] = shV(pm, CUBE[f][q][0], CUBE[f][q][1], CUBE[f][q][2]); int r[4] = {ix[0], ix[3], ix[2], ix[1]}; shF(pm, 0, 4, r, NULL); } shWeld(pm, 1e-9); }
    else return 0;
    return pm->nf > 0;
}
static int smoLevel(const Node *n) { return n->smo ? n->smo - 2 : isShapeK(n->kind) || n->ncv ? 0 : -1; }   /* -1 평평 · 0 부드러운 음영 · 1 ~ 4 세분화 (도형은 처음부터 부드러움 · 실행기와 같음) */
static int pmTris(const Node *n, const double *R, COLORREF base, int sel) {   /* 도형 · 다듬은 모양 → 삼각형 (세분화는 미리 보기에서 2 단계까지) */
    ShPM pm; if (!nodePM(n, &pm, 1)) { shFree(&pm); return 0; }
    for (int k = 0; k < n->ncv; k++) { int fc = (int)n->cv[k][0]; if (fc < 0 || fc > pm.nf) continue; ShPM o; int cs = smoLevel(n) >= 1; shBulge(&pm, &o, fc, n->cv[k][1], (int)n->cv[k][2], cs ? 2 : 6, cs ? 1 : 4); shFree(&pm); pm = o; }   /* 면 곡선 (실행기와 같음) */
    int lv = smoLevel(n); for (int l = 0; l < lv && l < 2 && pm.nc < 60000; l++) { ShPM o; shSubdiv(&pm, &o); shFree(&pm); pm = o; }
    int nt = shTriCount(&pm), t = 0; float (*cn)[9] = lv >= 0 && nt ? malloc(sizeof(float) * 9 * nt) : NULL; if (cn) shCornerNormals(&pm, cn, SH_CREASE);
    double inv[3]; for (int a = 0; a < 3; a++) inv[a] = fabs(n->s[a]) > 1e-12 ? 1 / n->s[a] : 0;
    COLORREF c = hexC(n->fcol[0], base); CUR_F = 0; CUR_T = n->tex[0][0] != 0;
    for (int f = 0; f < pm.nf; f++) { int a = pm.fo[f], e = pm.fo[f + 1];
        for (int k = a + 1; k + 1 < e; k++, t++) { double W[3][3]; int ix[3] = {pm.fc[a], pm.fc[k], pm.fc[k + 1]}; for (int q = 0; q < 3; q++) xf(n, R, pm.v[ix[q]], W[q]);
            double nw[3]; if (cn) { double l[3]; for (int q = 0; q < 3; q++) l[q] = (cn[t][q] + cn[t][3 + q] + cn[t][6 + q]) * inv[q]; double L = 0; for (int q = 0; q < 3; q++) { nw[q] = R[q * 3] * l[0] + R[q * 3 + 1] * l[1] + R[q * 3 + 2] * l[2]; L += nw[q] * nw[q]; } L = sqrt(L); if (L > 1e-12) { for (int q = 0; q < 3; q++) nw[q] /= L; TRN = nw; } }
            triAdd(W[0], W[1], W[2], c, sel); TRN = NULL; } }
    free(cn); shFree(&pm); return 1;
}
static void nodeTris(int i) {
    Node *n = &ND[i]; double R[9]; rotMat(n->r, R); COLORREF base = hexC(n->color, RGB(220, 220, 220)); int sel = 0;
    if (SELN >= 0 && !ONLY) for (int k = i; k >= 0 && !sel; k = ND[k].par) if (k == SELN) sel = 1;
    CUR_N = i; CUR_F = 0; CUR_T = n->tex[0][0] != 0;
    if (is2k(n->kind)) {   /* 2D: 가운데에서 부채꼴 */
        double L[40][3]; int k = 0; Z2 = NN - i - n->layer * 100000.0; COLORREF c = base;   /* 레이어가 클수록 위 · 같으면 먼저 만든 것이 아래 (엔진과 같음) */
        if (!strcmp(n->kind, "rect")) { static const double Q[4][2] = {{-.5, -.5}, {.5, -.5}, {.5, .5}, {-.5, .5}}; for (k = 0; k < 4; k++) { L[k][0] = Q[k][0]; L[k][1] = Q[k][1]; L[k][2] = 0; } }
        else if (!strcmp(n->kind, "circle")) for (k = 0; k < 36; k++) { L[k][0] = .5 * cos(k * M_PI / 18); L[k][1] = .5 * sin(k * M_PI / 18); L[k][2] = 0; }
        else for (k = 0; k < n->nv && k < 4; k++) { L[k][0] = n->v[k][0]; L[k][1] = n->v[k][1]; L[k][2] = 0; }
        double W[40][3]; for (int q = 0; q < k; q++) xf(n, R, L[q], W[q]);
        for (int q = 1; q + 1 < k; q++) triAdd(W[0], W[q], W[q + 1], c, sel);
        return;
    }
    if ((isShapeK(n->kind) || n->ncv || (!strcmp(n->kind, "mesh") && n->smo >= 2) || (!strcmp(n->kind, "cube") && n->smo >= 3)) && pmTris(n, R, base, sel)) return;   /* (0.9.8) */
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
    if (!strcmp(n->kind, "mesh") && n->nv) {
        COLORREF c = hexC(n->fcol[0], base);
        for (int f = 0; f < n->nf; f++) { double W[4][3]; int k = n->f[f][3] >= 0 ? 4 : 3; for (int q = 0; q < k; q++) { double l[3] = {n->v[n->f[f][q]][0], n->v[n->f[f][q]][1], n->v[n->f[f][q]][2]}; xf(n, R, l, W[q]); }
            triAdd(W[0], W[1], W[2], c, sel); if (k == 4) triAdd(W[0], W[2], W[3], c, sel); }
        return;
    }
    int isCube = !strcmp(n->kind, "cube");   /* 모델 (model:…) 은 아직 꼭짓점을 받지 않음 → 크기 상자로 */
    for (int f = 0; f < 6; f++) { double W[4][3]; for (int q = 0; q < 4; q++) xf(n, R, CUBE[f][q], W[q]); COLORREF c = isCube ? hexC(n->fcol[f], base) : RGB(150, 150, 170); CUR_F = isCube ? f : 0; CUR_T = n->tex[CUR_F][0] != 0; triAdd(W[0], W[3], W[2], c, sel); triAdd(W[0], W[2], W[1], c, sel); }
}
static int triCmp(const void *a, const void *b) { double x = ((const Tri *)a)->z, y = ((const Tri *)b)->z; return x < y ? 1 : x > y ? -1 : 0; }
static void line3(HDC dc, const double *a, const double *b) { POINT p, q; double z; if (proj(a, &p, &z) && proj(b, &q, &z)) { MoveToEx(dc, p.x, p.y, NULL); LineTo(dc, q.x, q.y); } }
static void colliders(HDC dc) {   /* jook 몸 = 초록 선 (상자 · 공) */
    HPEN pn = CreatePen(PS_SOLID, S(2), RGB(77, 226, 180)); HGDIOBJ op = SelectObject(dc, pn);
    for (int i = 0; i < NN; i++) { Node *n = &ND[i]; if (!vis(i) || (n->body != 1 && n->body != 2)) continue; double R[9]; rotMat(n->r, R); double c[3] = {n->p[0] + n->bo[0], n->p[1] + n->bo[1], n->p[2] + n->bo[2]};
        if (is2k(n->kind)) { if (n->body != 1) continue; double P[5][3]; static const int SG[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
            for (int k = 0; k < 5; k++) { double l[2] = {n->bo[0] + SG[k][0] * n->bs[0] / 2, n->bo[1] + SG[k][1] * n->bs[1] / 2}; for (int a = 0; a < 3; a++) P[k][a] = n->p[a] + R[a * 3] * l[0] + R[a * 3 + 1] * l[1]; P[k][2] = 0; }
            for (int k = 0; k < 4; k++) line3(dc, P[k], P[k + 1]); continue; }
        if (n->body == 1) { double P[8][3]; for (int k = 0; k < 8; k++) { double l[3] = {(k & 1 ? .5 : -.5) * n->bs[0], (k & 2 ? .5 : -.5) * n->bs[1], (k & 4 ? .5 : -.5) * n->bs[2]}; for (int a = 0; a < 3; a++) P[k][a] = c[a] + R[a * 3] * l[0] + R[a * 3 + 1] * l[1] + R[a * 3 + 2] * l[2]; }
            for (int k = 0; k < 8; k++) for (int b = 1; b < 8; b <<= 1) if (!(k & b)) line3(dc, P[k], P[k | b]); }
        else for (int ax = 0; ax < 3; ax++) { double prev[3]; for (int s = 0; s <= 32; s++) { double t = s * M_PI / 16, l[3] = {0, 0, 0}, w[3]; l[(ax + 1) % 3] = cos(t) * n->brad; l[(ax + 2) % 3] = sin(t) * n->brad; for (int a = 0; a < 3; a++) w[a] = c[a] + l[a]; if (s) line3(dc, prev, w); memcpy(prev, w, sizeof w); } }
    }
    SelectObject(dc, op); DeleteObject(pn);
}
static int GTOOL, GPREV;   /* 0 위치 · 1 크기 · 2 방향 · 3 피벗 (무게 중심 · 몸이 있는 부분만) · GPREV = 피벗을 켜기 전 도구 (0.9.7a) */
static void pivotMark(HDC dc) {   /* 고른 것의 무게 중심 (묶음 = 묶음 무게 중심 · 부분 = 몸 가운데 + 무게 중심 칸) */
    if (SELN < 0 || SELN >= NN) return; double c[3]; if (isGroup(SELN)) memcpy(c, ND[SELN].p, sizeof c); else partCm(&ND[SELN], c);
    POINT p; double z; if (!proj(c, &p, &z)) return; int r = S(6);
    HPEN pn = CreatePen(PS_SOLID, S(2), RGB(255, 209, 102)); HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, p.x - r, p.y - r, p.x + r, p.y + r); MoveToEx(dc, p.x - r - S(4), p.y, NULL); LineTo(dc, p.x + r + S(4), p.y); MoveToEx(dc, p.x, p.y - r - S(4), NULL); LineTo(dc, p.x, p.y + r + S(4));
    if (GTOOL == 3) {   /* (0.9.7a) 피벗 도구: 고른 범위의 다른 부분 피벗도 작은 점으로 (관절 맞춤 확인) */
        HBRUSH bb = CreateSolidBrush(RGB(255, 209, 102)); SelectObject(dc, bb); SelectObject(dc, GetStockObject(NULL_PEN)); int q = S(3);
        for (int i = 0; i < NN; i++) { if (i == SELN || isGroup(i) || !ND[i].body) continue; int k = i; while (k >= 0 && k != SELN) k = ND[k].par; if (k != SELN && !isGroup(SELN)) continue; if (isGroup(SELN) && k != SELN) continue;
            double w[3]; POINT t; double tz; partCm(&ND[i], w); if (proj(w, &t, &tz)) Ellipse(dc, t.x - q, t.y - q, t.x + q + 1, t.y + q + 1); }
        SelectObject(dc, ob); DeleteObject(bb); }
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(pn);
}
static void buildTris(int w, int h) { camSet(w, h); NT = 0; for (int i = 0; i < NN; i++) if (!isGroup(i) && vis(i)) nodeTris(i); if (NT) qsort(TB, NT, sizeof(Tri), triCmp); }
static int inTri(const POINT *p, int x, int y) {
    long long d1 = (long long)(x - p[1].x) * (p[0].y - p[1].y) - (long long)(p[0].x - p[1].x) * (y - p[1].y), d2 = (long long)(x - p[2].x) * (p[1].y - p[2].y) - (long long)(p[1].x - p[2].x) * (y - p[2].y), d3 = (long long)(x - p[0].x) * (p[2].y - p[0].y) - (long long)(p[2].x - p[0].x) * (y - p[0].y);
    return !((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0));
}
static int hitTri(int x, int y) { RECT r; GetClientRect(PREV, &r); buildTris(r.right, r.bottom); for (int i = NT - 1; i >= 0; i--) if (inTri(TB[i].p, x, y)) return i; return -1; }   /* 가장 앞 */
static void selectNode(int i) { SELN = i; refresh(0); }
static void dropFile(HDROP d) {
    typedef UINT (WINAPI *QF)(HDROP, UINT, LPWSTR, UINT); typedef BOOL (WINAPI *QP)(HDROP, LPPOINT); typedef void (WINAPI *DF)(HDROP);
    HMODULE sh = GetModuleHandleW(L"shell32.dll"); if (!sh) sh = LoadLibraryW(L"shell32.dll");
    QF qf = (QF)(void *)GetProcAddress(sh, "DragQueryFileW"); QP qp = (QP)(void *)GetProcAddress(sh, "DragQueryPoint"); DF df = (DF)(void *)GetProcAddress(sh, "DragFinish");
    wchar_t p[MAX_PATH]; POINT pt = {0, 0}; if (!qf || !qp || !qf(d, 0, p, MAX_PATH)) { if (df) df(d); return; } qp(d, &pt); if (df) df(d);
    const wchar_t *ext = wcsrchr(p, L'.'); if (!ext || (_wcsicmp(ext, L".png") && _wcsicmp(ext, L".jpg") && _wcsicmp(ext, L".jpeg") && _wcsicmp(ext, L".bmp") && _wcsicmp(ext, L".gif") && _wcsicmp(ext, L".webp"))) { H->status(T(L"M_NOTEX")); return; }
    int t = hitTri(pt.x, pt.y); if (t < 0) return; int i = TB[t].node, f = TB[t].face;
    if (!strcmp(ND[i].kind, "cube") && GetKeyState(VK_SHIFT) < 0) f = -1;   /* Shift = 모든 면 */
    const wchar_t *pj = H->project ? H->project() : L""; size_t pl = pj ? wcslen(pj) : 0; const wchar_t *rel = p; int outside = 1;
    if (pl && !_wcsnicmp(p, pj, pl) && (p[pl] == L'\\' || p[pl] == L'/')) { rel = p + pl + 1; outside = 0; }
    char u[200]; WideCharToMultiByte(CP_UTF8, 0, rel, -1, u, 200, NULL, NULL); u[199] = 0; for (char *q = u; *q; q++) if (*q == '\\') *q = '/';
    snap(); if (f < 0) for (int k = 0; k < 6; k++) snprintf(ND[i].tex[k], 200, "%s", u); else snprintf(ND[i].tex[f], 200, "%s", u);
    selectNode(i);
    wchar_t m[400], fid[100]; if (f < 0) _snwprintf(fid, 100, L"%hs", ND[i].id); else _snwprintf(fid, 100, L"%hs_%d", ND[i].id, f + 1); fid[99] = 0;
    _snwprintf(m, 400, T(L"M_TEX"), rel, fid); m[399] = 0; H->status(outside ? T(L"M_TEXOUT") : m);
}
/* ================= 겹친 UI (미리보기 위 · 반투명 · 테마 색) =================
 *   왼쪽 가장자리 = 아이콘 줄 (노드 · 속성 · 만들기 · 코드 · 보기 · 아래 □ 전체화면) — 누른 것만 미리보기 위에 반투명 패널로
 *   만들기 · 코드 · 보기 = 그 아이콘 옆에 잠깐 뜨는 목록 (하나만) · 노드 · 속성 = 켜 두는 패널
 *   값 칩: 누르면 그 자리에서 입력 (Enter · Esc) · 좌우로 끌면 값이 바뀜 (Shift = 느리게) */
enum { P_TREE, P_PROP, P_ADD, P_CODE, P_VIEW, P_KEF, P_ANIM, NPAN };
static int PAN[NPAN] = {1, 1, 0, 0, 0, 0, 0};
enum { K_STRIP = 1, K_FULL, K_ACT, K_ROW, K_CHK, K_VAL, K_PANEL, K_TREEP, K_TOOL, K_KROW, K_AOBJ, K_ANIM, K_TL, K_PLAY, K_KEY, K_MVBAR, K_MVF, K_ANBTN };
typedef struct { RECT r; int k, a; } Hit;
static Hit HT[800]; static int NH, HOV = -1, TSCR;
static HFONT FI, FS;   /* 아이콘 · 작은 글 */
static HWND EDC; static WNDPROC OLDEDC; static int EDF = -1;
static int SCRUB = -1, SCRMOVED; static double SCRV0; static POINT SCRP;
static void addHit(int l, int t, int r, int b, int k, int a) { if (NH < 800) { HT[NH].r.left = l; HT[NH].r.top = t; HT[NH].r.right = r; HT[NH].r.bottom = b; HT[NH].k = k; HT[NH].a = a; NH++; } }
static int hitAt(int x, int y) { for (int i = NH - 1; i >= 0; i--) { RECT *r = &HT[i].r; if (x >= r->left && x < r->right && y >= r->top && y < r->bottom) return i; } return -1; }
typedef BOOL (WINAPI *ABFn)(HDC, int, int, int, int, HDC, int, int, int, int, BLENDFUNCTION);
static ABFn ABL; static HDC GDC; static HBITMAP GBM;
static void glass(HDC dc, int l, int t, int r, int b, COLORREF c, int alpha) {   /* 반투명 사각형 (msimg32 AlphaBlend · 없으면 그냥 칠함) */
    if (r <= l || b <= t) return;
    if (!ABL) { HMODULE m = LoadLibraryW(L"msimg32.dll"); ABL = m ? (ABFn)(void *)GetProcAddress(m, "AlphaBlend") : NULL; }
    if (ABL) { if (!GDC) { GDC = CreateCompatibleDC(dc); GBM = CreateCompatibleBitmap(dc, 1, 1); SelectObject(GDC, GBM); } SetPixel(GDC, 0, 0, c); BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)alpha, 0}; ABL(dc, l, t, r - l, b - t, GDC, 0, 0, 1, 1, bf); return; }
    RECT q = {l, t, r, b}; HBRUSH br = CreateSolidBrush(c); FillRect(dc, &q, br); DeleteObject(br);
}
static COLORREF mix(COLORREF a, COLORREF b, int t) { return RGB((GetRValue(a) * (255 - t) + GetRValue(b) * t) / 255, (GetGValue(a) * (255 - t) + GetGValue(b) * t) / 255, (GetBValue(a) * (255 - t) + GetBValue(b) * t) / 255); }
static void txt(HDC dc, const wchar_t *s, int l, int t, int r, int b, COLORREF c, UINT fl) { RECT q = {l, t, r, b}; SetTextColor(dc, c); DrawTextW(dc, s, -1, &q, fl | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS); }
static void chip(HDC dc, int l, int t, int r, int b, const wchar_t *s, int on, int hov, int k, int a) {   /* 작은 단추 · 값 칸 */
    COLORREF bg = on ? H->color(JDH_C_ACCENT) : mix(H->color(JDH_C_PANEL2), H->color(JDH_C_TEXT), hov ? 40 : 0);
    glass(dc, l, t, r, b, bg, on ? 200 : 170);
    txt(dc, s, l + S(4), t, r - S(4), b, on ? RGB(255, 255, 255) : H->color(JDH_C_TEXT), DT_CENTER);
    addHit(l, t, r, b, k, a);
}
static int isHov(int k, int a) { return HOV >= 0 && HOV < NH && HT[HOV].k == k && HT[HOV].a == a; }
static const wchar_t *PICO[NPAN] = {L"▤", L"✎", L"+", L"{ }", L"◐", L"◇", L"▶"};
static const wchar_t *PKEY[NPAN] = {L"N_TREE", L"N_PROP", L"N_ADD", L"N_CODE", L"N_VIEW", L"N_KEF", L"N_ANIM"};
static int SW_(void) { return S(30); }
static int depthOf(int i) { int d = 0; for (int k = ND[i].par; k >= 0; k = ND[k].par) d++; return d; }
static const wchar_t *kindName(const Node *n) { static wchar_t w[48]; if (!strcmp(n->kind, "group")) return T(L"K_GROUP"); if (!strcmp(n->kind, "cube")) return T(L"K_CUBE"); if (!strcmp(n->kind, "sphere")) return T(L"K_SPHERE"); if (!strcmp(n->kind, "plane")) return T(L"K_PLANE"); if (!strcmp(n->kind, "mesh")) return T(L"K_MESH"); if (!strcmp(n->kind, "rect")) return T(L"K_RECT"); if (!strcmp(n->kind, "circle")) return T(L"K_CIRC"); if (!strcmp(n->kind, "plg")) return T(L"K_PLG"); if (!strcmp(n->kind, "shape")) { int k = shkIndex(n->shp); if (k >= 0) return T(SHKEY[k]); } if (!strcmp(n->kind, "lathe")) return T(L"K_LATHE"); if (!strcmp(n->kind, "blob")) return T(L"K_BLOB"); if (!strcmp(n->kind, "surface")) return T(L"K_SURF"); MultiByteToWideChar(CP_UTF8, 0, n->kind, -1, w, 48); w[47] = 0; return w; }
static void drawStrip(HDC dc, int H_) {
    int w = SW_(); glass(dc, 0, 0, w, H_, H->color(JDH_C_PANEL), 215);
    HGDIOBJ of = SelectObject(dc, FI);
    for (int i = 0; i < NPAN; i++) { int y = S(6) + i * S(32); int on = PAN[i];
        if (on) glass(dc, S(3), y, w - S(3), y + S(28), H->color(JDH_C_ACCENT), 90); else if (isHov(K_STRIP, i)) glass(dc, S(3), y, w - S(3), y + S(28), H->color(JDH_C_TEXT), 30);
        if (on) { RECT q = {0, y + S(4), S(2), y + S(24)}; HBRUSH b = CreateSolidBrush(H->color(JDH_C_ACCENT)); FillRect(dc, &q, b); DeleteObject(b); }
        txt(dc, PICO[i], 0, y, w, y + S(28), on ? H->color(JDH_C_TEXT) : H->color(JDH_C_DIM), DT_CENTER); addHit(0, y, w, y + S(28), K_STRIP, i); }
    { int y = H_ - S(34); if (isHov(K_FULL, 0)) glass(dc, S(3), y, w - S(3), y + S(28), H->color(JDH_C_TEXT), 30);
      txt(dc, FULL ? L"▣" : L"□", 0, y, w, y + S(28), H->color(JDH_C_DIM), DT_CENTER); addHit(0, y, w, y + S(28), K_FULL, 0); }
    SelectObject(dc, of);
}
static void drawTip(HDC dc) {   /* 아이콘 위에 마우스 → 이름 */
    if (HOV < 0 || HOV >= NH || (HT[HOV].k != K_STRIP && HT[HOV].k != K_FULL)) return;
    const wchar_t *s = HT[HOV].k == K_FULL ? T(L"TIP_FULL") : T(PKEY[HT[HOV].a]); if (HT[HOV].k == K_STRIP && HT[HOV].a >= P_ADD && HT[HOV].a <= P_VIEW && PAN[HT[HOV].a]) return;
    SIZE z; GetTextExtentPoint32W(dc, s, (int)wcslen(s), &z); RECT *r = &HT[HOV].r; int l = r->right + S(4), t = (r->top + r->bottom) / 2 - S(11);
    glass(dc, l, t, l + z.cx + S(14), t + S(22), H->color(JDH_C_PANEL2), 235); txt(dc, s, l + S(7), t, l + z.cx + S(10), t + S(22), H->color(JDH_C_TEXT), 0);
}
static void drawAddMenu(HDC dc) {   /* (0.9.8) 만들기 (3D): 기본 · 건축 · 곡면 · 다듬기 — 두 줄씩 */
    static const int SEC[4][13] = {
        {A_CUBE, A_BALL, A_PLANE, A_POLY, A_SH0, A_SH0 + 1, A_SH0 + 2, A_SH0 + 3, A_SH0 + 4, A_SH0 + 5, A_SH0 + 6, A_SH0 + 7, -1},
        {A_SH0 + 8, A_SH0 + 9, A_SH0 + 10, A_SH0 + 11, -1}, {A_LATHE, A_BLOB, A_SURF, -1},
        {A_FLAT, A_SMOOTH, A_SUB1, A_SUB2, A_SUB3, A_CURVE, A_TOMESH, -1} };
    static const wchar_t *SK[4] = {L"SEC_BASIC", L"SEC_ARCH", L"SEC_CURVE", L"SEC_EDIT"};
    int w = S(224), x = SW_() + S(4), y = S(6) + P_ADD * S(32), ih = S(22), hh = S(20), cw = (w - S(12)) / 2, tot = S(4);
    for (int k = 0; k < 4; k++) { int c = 0; while (SEC[k][c] >= 0) c++; tot += hh + (c + 1) / 2 * (ih + S(2)); }
    RECT wr; GetClientRect(PREV, &wr); if (y + tot > wr.bottom - S(4)) y = wr.bottom - S(4) - tot; if (y < S(4)) y = S(4);
    glass(dc, x, y, x + w, y + tot, H->color(JDH_C_PANEL), 230); addHit(x, y, x + w, y + tot, K_PANEL, 0);
    int t = y; for (int k = 0; k < 4; k++) {
        HGDIOBJ of = SelectObject(dc, FS); txt(dc, T(SK[k]), x + S(8), t, x + w, t + hh, H->color(JDH_C_DIM), 0); SelectObject(dc, of); t += hh;
        for (int c = 0; SEC[k][c] >= 0; c++) { int a = SEC[k][c], l = x + S(4) + (c & 1) * (cw + S(4)), tt = t + (c / 2) * (ih + S(2)); const wchar_t *lb;
            static const wchar_t *AK[] = {L"ADD_CUBE", L"ADD_BALL", L"ADD_PLANE", L"ADD_POLY"};
            static const wchar_t *EK[] = {L"ADD_LATHE", L"ADD_BLOB", L"ADD_SURF", L"E_FLAT", L"E_SMOOTH", L"E_SUB1", L"E_SUB2", L"E_SUB3", L"E_TOMESH"};
            lb = a <= A_POLY ? T(AK[a]) : a < A_SH0 + NSHK ? T(SHKEY[a - A_SH0]) : a == A_CURVE ? T(L"E_CURVE") : T(EK[a - A_LATHE]);
            chip(dc, l, tt, l + cw, tt + ih, lb, 0, isHov(K_ACT, a), K_ACT, a); }
        { int c = 0; while (SEC[k][c] >= 0) c++; t += (c + 1) / 2 * (ih + S(2)); } }
}
static void drawFly(HDC dc) {   /* 만들기 · 코드 · 보기 목록 */
    int p = PAN[P_ADD] ? P_ADD : PAN[P_CODE] ? P_CODE : PAN[P_VIEW] ? P_VIEW : -1; if (p < 0) return;
    if (p == P_ADD && !DIM2) { drawAddMenu(dc); return; }
    static const int AC[3][4] = {{A_CUBE, A_BALL, A_PLANE, A_POLY}, {A_COPY, A_PASTE, A_OPEN, A_SAVE}, {A_ALL, A_ONE, A_COL, A_PCD}}, AC2[4] = {A_CUBE, A_BALL, A_POLY, -1};
    static const wchar_t *AK[] = {L"ADD_CUBE", L"ADD_BALL", L"ADD_PLANE", L"ADD_POLY", L"GROUP", L"UNGROUP", L"DEL", L"COPY", L"PASTE", L"OPEN", L"SAVE", L"ALL", L"ONE", L"COL"}, *AK2[] = {L"ADD_RECT", L"ADD_CIRC", L"", L"ADD_PLG"};
    const int *ac = DIM2 && p == P_ADD ? AC2 : AC[p - P_ADD]; int n = ac[3] < 0 || (ac[3] == A_PCD && !DIM2) ? 3 : 4,   /* 페이지 좌표는 2D 만 */ w = S(112), x = SW_() + S(4), y = S(6) + p * S(32), ih = S(24);
    glass(dc, x, y, x + w, y + S(22) + n * (ih + S(2)) + S(4), H->color(JDH_C_PANEL), 225); addHit(x, y, x + w, y + S(22) + n * (ih + S(2)) + S(4), K_PANEL, 0);
    HGDIOBJ of = SelectObject(dc, FS); txt(dc, T(PKEY[p]), x + S(8), y, x + w, y + S(22), H->color(JDH_C_DIM), 0); SelectObject(dc, of);
    for (int i = 0; i < n; i++) { int a = ac[i], on = (a == A_ALL && !ONLY) || (a == A_ONE && ONLY) || (a == A_COL && COLV) || (a == A_PCD && PCDV); int t = y + S(22) + i * (ih + S(2));
        chip(dc, x + S(4), t, x + w - S(4), t + ih, a == A_PCD ? T(L"PCD") : T(DIM2 && a <= A_POLY ? AK2[a] : AK[a]), on, isHov(K_ACT, a), K_ACT, a); }
}
static int TREEB, TREER;   /* 노드 패널 아래 끝 (속성 패널이 겹치지 않게) */
static void drawTree(HDC dc, int W, int H_) {
    TREEB = TREER = 0; if (!PAN[P_TREE] || !NN) return;
    int x = SW_() + S(6), w = W - x - S(6); if (w > S(250)) w = S(250); if (w < S(120)) return;
    if (W - S(160) - x >= S(170) && x + w > W - S(160)) w = W - S(160) - x;   /* 오른쪽 위 도구 메뉴와 겹치지 않게 (좁으면 메뉴가 아래로) */
    TREER = x + w;
    int rh = S(20), hh = S(24), maxRows = (H_ * 45 / 100 - hh) / rh; if (maxRows < 2) maxRows = 2; int rows = NN < maxRows ? NN : maxRows;
    if (TSCR > NN - rows) TSCR = NN - rows; if (TSCR < 0) TSCR = 0;
    int y = S(6), b = y + hh + rows * rh + S(4); TREEB = b;
    glass(dc, x, y, x + w, b, H->color(JDH_C_PANEL), 205); addHit(x, y, x + w, b, K_TREEP, 0);
    HGDIOBJ of = SelectObject(dc, FS); txt(dc, T(L"N_TREE"), x + S(8), y, x + w, y + hh, H->color(JDH_C_DIM), 0);
    { static const int A[3] = {A_DEL, A_UNGROUP, A_GROUP}; static const wchar_t *K[3] = {L"DEL", L"UNGROUP", L"GROUP"}; int r = x + w - S(4);
      for (int i = 0; i < 3; i++) { SIZE z; GetTextExtentPoint32W(dc, T(K[i]), (int)wcslen(T(K[i])), &z); int l = r - z.cx - S(12); chip(dc, l, y + S(3), r, y + hh - S(3), T(K[i]), 0, isHov(K_ACT, A[i]), K_ACT, A[i]); r = l - S(3); } }
    tOrdBuild();
    for (int k = 0; k < rows; k++) { int i = TSCR + k < NTORD ? TORD[TSCR + k] : TSCR + k, t = y + hh + k * rh; Node *n = &ND[i]; int bd = kBoneDepth(i), ind = x + S(6) + (depthOf(i) + bd) * S(12);
        if (bd) { HPEN bp = CreatePen(PS_SOLID, 1, RGB(120, 200, 255)); HGDIOBJ o = SelectObject(dc, bp); MoveToEx(dc, ind - S(8), t, NULL); LineTo(dc, ind - S(8), t + rh / 2); LineTo(dc, ind - S(2), t + rh / 2); SelectObject(dc, o); DeleteObject(bp); }   /* 뼈 자식 = 하늘색 └ */
        if (i == SELN) glass(dc, x + S(2), t, x + w - S(2), t + rh, H->color(JDH_C_ACCENT), 110); else if (isHov(K_ROW, i)) glass(dc, x + S(2), t, x + w - S(2), t + rh, H->color(JDH_C_TEXT), 25);
        RECT cb = {ind, t + S(5), ind + S(10), t + S(15)}; HBRUSH fr = CreateSolidBrush(H->color(JDH_C_DIM)); FrameRect(dc, &cb, fr); DeleteObject(fr);
        if (n->chk) { RECT in = {cb.left + S(2), cb.top + S(2), cb.right - S(2), cb.bottom - S(2)}; HBRUSH ab = CreateSolidBrush(H->color(JDH_C_ACCENT)); FillRect(dc, &in, ab); DeleteObject(ab); }
        addHit(ind - S(2), t, ind + S(13), t + rh, K_CHK, i);
        wchar_t id[64]; MultiByteToWideChar(CP_UTF8, 0, n->id, -1, id, 64); id[63] = 0; SIZE z; GetTextExtentPoint32W(dc, id, (int)wcslen(id), &z);
        txt(dc, id, ind + S(16), t, x + w - S(4), t + rh, vis(i) || !inSel(i) ? H->color(JDH_C_TEXT) : H->color(JDH_C_DIM), 0);
        wchar_t kd[80]; _snwprintf(kd, 80, L"%ls%ls%ls%ls", kindName(n), n->body == 1 ? L" · ▢" : n->body == 2 ? L" · ○" : L"", bd ? L" · " : L"", bd ? T(L"KF_BONES") : L""); kd[79] = 0;
        txt(dc, kd, ind + S(22) + z.cx, t, x + w - S(4), t + rh, bd ? RGB(120, 200, 255) : H->color(JDH_C_DIM), 0);
        addHit(ind + S(13), t, x + w - S(2), t + rh, K_ROW, i); }
    if (NN > rows) { int th = (b - y - hh) * rows / NN, ty = y + hh + (b - y - hh - th) * TSCR / (NN - rows); glass(dc, x + w - S(4), ty, x + w - S(1), ty + th, H->color(JDH_C_DIM), 160); }
    SelectObject(dc, of);
}
static void valChip(HDC dc, int l, int t, int r, int b, int f, double v, COLORREF axis) {
    wchar_t s[40]; if (fabs(v) < 1e-9) v = 0; _snwprintf(s, 40, L"%g", round(v * 1e4) / 1e4); s[39] = 0;
    chip(dc, l, t, r, b, s, 0, isHov(K_VAL, f) || SCRUB == f, K_VAL, f);
    if (axis) { RECT q = {l, t + S(3), l + S(2), b - S(3)}; HBRUSH br = CreateSolidBrush(axis); FillRect(dc, &q, br); DeleteObject(br); }
}
static void drawProp2(HDC dc, int W, int H_) {   /* 2D: id · 위치 x y · 돌림 · 크기 · 색 · 몸 (콜라이더) · 콜라이더 크기 · 무게 중심 · 꼭짓점 수 */
    Node *n = &ND[SELN]; int rows = 7 + (n->body ? 2 : 0) + (n->sides ? 1 : 0), rh = S(22);
    int x = SW_() + S(6), w = W - x - S(6); if (w > S(270)) w = S(270); if (w < S(150)) return;
    int ph = S(6) + rows * (rh + S(3)) + S(4), y = H_ - S(26) - ph; if (y < TREEB + S(6)) y = TREEB + S(6);
    glass(dc, x, y, x + w, y + ph, H->color(JDH_C_PANEL), 205); addHit(x, y, x + w, y + ph, K_PANEL, 0);
    HGDIOBJ of = SelectObject(dc, FS);
    int lw = S(58), cx = x + lw, cw = (x + w - S(6) - cx - 2 * S(3)) / 3, ry = y + S(6); static const COLORREF AX[2] = {RGB(230, 90, 90), RGB(110, 200, 110)};
    #define LABEL(k) txt(dc, T(k), x + S(8), ry, cx - S(4), ry + rh, H->color(JDH_C_DIM), 0)
    #define PAIR(k, f0) do { LABEL(k); for (int a = 0; a < 2; a++) valChip(dc, cx + a * (cw + S(3)), ry, cx + a * (cw + S(3)) + cw, ry + rh, (f0) + a, v[(f0) + a], AX[a]); ry += rh + S(3); } while (0)
    double v[15]; nodeVals(n, v); if (pcdOn()) for (int a = 0; a < 2; a++) v[a] = round(pcdTo(a, v[a]));   /* 페이지 좌표 = 정수 px */
    { wchar_t id[64]; MultiByteToWideChar(CP_UTF8, 0, n->id, -1, id, 64); id[63] = 0; LABEL(L"P_ID"); chip(dc, cx, ry, cx + 2 * cw + S(3), ry + rh, id, 0, isHov(K_VAL, 20), K_VAL, 20);
      txt(dc, kindName(n), cx + 2 * (cw + S(3)) + S(4), ry, x + w - S(6), ry + rh, H->color(JDH_C_DIM), 0); ry += rh + S(3); }
    PAIR(pcdOn() ? L"P_PCD" : L"P_POS", 0);
    LABEL(L"P_ROT"); valChip(dc, cx, ry, cx + cw, ry + rh, 5, v[5], RGB(90, 140, 240)); ry += rh + S(3);
    PAIR(L"P_SCALE", 6);
    { LABEL(L"P_COLOR"); wchar_t hx[16]; MultiByteToWideChar(CP_UTF8, 0, n->color, -1, hx, 16); hx[15] = 0;
      RECT q = {cx, ry + S(2), cx + rh - S(4), ry + rh - S(2)}; HBRUSH br = CreateSolidBrush(hexC(n->color, RGB(208, 208, 208))); FillRect(dc, &q, br); DeleteObject(br); HBRUSH fr = CreateSolidBrush(H->color(JDH_C_DIM)); FrameRect(dc, &q, fr); DeleteObject(fr); addHit(q.left, q.top, q.right, q.bottom, K_VAL, 21);
      chip(dc, cx + rh, ry, cx + cw + S(3) + cw, ry + rh, hx, 0, isHov(K_VAL, 23), K_VAL, 23); ry += rh + S(3); }
    { LABEL(L"P_LAYER"); wchar_t ly[16]; _snwprintf(ly, 16, L"%d", n->layer); ly[15] = 0; chip(dc, cx, ry, cx + cw, ry + rh, ly, 0, isHov(K_VAL, 31), K_VAL, 31);   /* (0.10.0) 레이어 · [ ] 키로 내리고 올림 */
      chip(dc, cx + cw + S(3), ry, cx + cw + S(3) + rh, ry + rh, L"\u25BC", 0, isHov(K_VAL, 32), K_VAL, 32); chip(dc, cx + cw + S(6) + rh, ry, cx + cw + S(6) + 2 * rh, ry + rh, L"\u25B2", 0, isHov(K_VAL, 33), K_VAL, 33); ry += rh + S(3); }
    LABEL(L"P_BODY"); chip(dc, cx, ry, cx + cw + S(3) + cw, ry + rh, T(n->body ? L"B_COL" : L"B_NONE"), 0, isHov(K_VAL, 25), K_VAL, 25); ry += rh + S(3);
    if (n->body) { PAIR(L"P_BSIZE", 9); PAIR(L"P_CM", 12); }
    if (n->sides) { LABEL(L"P_SIDES"); wchar_t sd[16]; _snwprintf(sd, 16, L"%d", n->sides); chip(dc, cx, ry, cx + cw, ry + rh, sd, 0, isHov(K_VAL, 24), K_VAL, 24); }
    #undef PAIR
    #undef LABEL
    SelectObject(dc, of);
}
static void drawProp(HDC dc, int W, int H_) {
    if (!PAN[P_PROP] || SELN < 0 || SELN >= NN) return; if (is2k(ND[SELN].kind)) { drawProp2(dc, W, H_); return; } Node *n = &ND[SELN]; int grp = isGroup(SELN);
    int sm = smoothable(SELN), rows = 4 + (grp ? 0 : 2) + (!grp && n->body ? 2 : 0) + (n->sides ? 1 : 0) + (sm ? 1 : 0) + (!strcmp(n->kind, "shape") || hasPts(n) ? 1 : 0) + (hasPts(n) ? 1 : 0) + (n->ncv ? 1 : 0), rh = S(22);
    int x = SW_() + S(6), w = W - x - S(6); if (w > S(270)) w = S(270); if (w < S(150)) return;
    int ph = S(6) + rows * (rh + S(3)) + S(4), y = H_ - S(26) - ph; if (y < TREEB + S(6)) y = TREEB + S(6);
    glass(dc, x, y, x + w, y + ph, H->color(JDH_C_PANEL), 205); addHit(x, y, x + w, y + ph, K_PANEL, 0);
    HGDIOBJ of = SelectObject(dc, FS);
    int lw = S(58), cx = x + lw, cw = (x + w - S(6) - cx - 2 * S(3)) / 3, ry = y + S(6);
    static const COLORREF AX[3] = {RGB(230, 90, 90), RGB(110, 200, 110), RGB(90, 140, 240)};
    #define LABEL(k) txt(dc, T(k), x + S(8), ry, cx - S(4), ry + rh, H->color(JDH_C_DIM), 0)
    { wchar_t id[64]; MultiByteToWideChar(CP_UTF8, 0, n->id, -1, id, 64); id[63] = 0; LABEL(L"P_ID"); chip(dc, cx, ry, cx + 2 * cw + S(3), ry + rh, id, 0, isHov(K_VAL, 20), K_VAL, 20);
      txt(dc, kindName(n), cx + 2 * (cw + S(3)) + S(4), ry, x + w - S(6), ry + rh, H->color(JDH_C_DIM), 0); ry += rh + S(3); }
    double v[15]; nodeVals(n, v);
    static const wchar_t *RL[3] = {L"P_POS", L"P_ROT", L"P_SCALE"};
    for (int row = 0; row < 3; row++) { LABEL(RL[row]); for (int a = 0; a < 3; a++) valChip(dc, cx + a * (cw + S(3)), ry, cx + a * (cw + S(3)) + cw, ry + rh, row * 3 + a, v[row * 3 + a], AX[a]); ry += rh + S(3); }
    if (!grp) {
        LABEL(L"P_COLOR"); const char *c = FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color; wchar_t hx[16]; MultiByteToWideChar(CP_UTF8, 0, c, -1, hx, 16); hx[15] = 0;
        { RECT q = {cx, ry + S(2), cx + rh - S(4), ry + rh - S(2)}; HBRUSH br = CreateSolidBrush(hexC(c, RGB(208, 208, 208))); FillRect(dc, &q, br); DeleteObject(br); HBRUSH fr = CreateSolidBrush(H->color(JDH_C_DIM)); FrameRect(dc, &q, fr); DeleteObject(fr); addHit(q.left, q.top, q.right, q.bottom, K_VAL, 21); }
        chip(dc, cx + rh, ry, cx + cw + S(3) + cw, ry + rh, hx, 0, isHov(K_VAL, 23), K_VAL, 23);
        wchar_t fc[48]; if (FACE > 0) _snwprintf(fc, 48, T(L"F_N"), FACE); else wcscpy(fc, T(L"F_ALL")); fc[47] = 0;
        if (!strcmp(n->kind, "cube")) chip(dc, cx + 2 * (cw + S(3)), ry, cx + 2 * (cw + S(3)) + cw, ry + rh, fc, 0, isHov(K_VAL, 22), K_VAL, 22);
        ry += rh + S(3);
        LABEL(L"P_BODY"); chip(dc, cx, ry, cx + cw, ry + rh, T(n->body == 1 ? L"B_BOX" : n->body == 2 ? L"B_BALL" : L"B_NONE"), 0, isHov(K_VAL, 25), K_VAL, 25); ry += rh + S(3);
        if (n->body) { LABEL(L"P_BSIZE"); for (int a = 0; a < (n->body == 2 ? 1 : 3); a++) valChip(dc, cx + a * (cw + S(3)), ry, cx + a * (cw + S(3)) + cw, ry + rh, 9 + a, v[9 + a], n->body == 2 ? 0 : AX[a]); ry += rh + S(3);
            LABEL(L"P_CM"); for (int a = 0; a < 3; a++) valChip(dc, cx + a * (cw + S(3)), ry, cx + a * (cw + S(3)) + cw, ry + rh, 12 + a, v[12 + a], AX[a]); ry += rh + S(3); }
    }
    if (n->sides) { LABEL(L"P_SIDES"); wchar_t s[16]; _snwprintf(s, 16, L"%d", n->sides); chip(dc, cx, ry, cx + cw, ry + rh, s, 0, isHov(K_VAL, 24), K_VAL, 24); ry += rh + S(3); }
    if (sm) { static const wchar_t *SMK[7] = {L"SM_DEF", L"E_FLAT", L"E_SMOOTH", L"E_SUB1", L"E_SUB2", L"E_SUB3", L"E_SUB4"}; LABEL(L"P_SMOOTH");   /* (0.9.8) 다듬기 */
        chip(dc, cx, ry, cx + 2 * cw + S(3), ry + rh, T(SMK[n->smo >= 0 && n->smo <= 6 ? n->smo : 0]), 0, isHov(K_VAL, 27), K_VAL, 27); ry += rh + S(3); }
    if (!strcmp(n->kind, "shape") || hasPts(n)) { wchar_t s[80] = L""; LABEL(L"P_PRM");   /* 도형 값 · 촘촘함 · 둘레 칸 */
        if (hasPts(n)) _snwprintf(s, 80, L"%d", n->res); else if (!n->npr) wcscpy(s, T(L"SM_DEF")); else { int L = 0; for (int q = 0; q < n->npr && q < 4; q++) L += _snwprintf(s + L, 80 - L, L"%ls%g", q ? L"  " : L"", n->prm[q]); }
        s[79] = 0; chip(dc, cx, ry, cx + 3 * cw + 2 * S(3), ry + rh, s, 0, isHov(K_VAL, 26), K_VAL, 26); ry += rh + S(3); }
    if (hasPts(n)) { int bl = !strcmp(n->kind, "blob"); if (PTI >= n->nbl) PTI = n->nbl - 1; if (PTI < 0) PTI = 0; wchar_t s[40], v[80]; LABEL(bl ? L"P_BALLS" : L"P_PTS");   /* 점 (메타볼 공 · 옆모양) */
        _snwprintf(s, 40, L"%d / %d", PTI + 1, n->nbl); s[39] = 0; chip(dc, cx, ry, cx + cw, ry + rh, s, 0, isHov(K_VAL, 28), K_VAL, 28);
        if (n->nbl) { if (bl) _snwprintf(v, 80, L"%g  %g  %g  %g", n->bl[PTI][0], n->bl[PTI][1], n->bl[PTI][2], n->bl[PTI][3]); else _snwprintf(v, 80, L"%g  %g", n->bl[PTI][0], n->bl[PTI][1]); } else v[0] = 0; v[79] = 0;
        int r2 = x + w - S(6), b2 = r2 - rh, b1 = b2 - rh - S(2); chip(dc, cx + cw + S(3), ry, b1 - S(3), ry + rh, v, 0, isHov(K_VAL, 29), K_VAL, 29);
        chip(dc, b1, ry, b1 + rh, ry + rh, L"+", 0, isHov(K_ACT, A_PTADD), K_ACT, A_PTADD); chip(dc, b2, ry, r2, ry + rh, L"−", 0, isHov(K_ACT, A_PTDEL), K_ACT, A_PTDEL); ry += rh + S(3); }
    if (n->ncv) { float *c = n->cv[n->ncv - 1]; wchar_t v[80]; LABEL(L"P_CURVE");   /* 면 곡선 (마지막 것 · 면 높이 이징) */
        _snwprintf(v, 80, L"%d  %g  %d%ls", (int)c[0], c[1], (int)c[2], n->ncv > 1 ? L"  (+)" : L""); v[79] = 0; int r2 = x + w - S(6), b2 = r2 - rh;
        chip(dc, cx, ry, b2 - S(3), ry + rh, v, 0, isHov(K_VAL, 30), K_VAL, 30); chip(dc, b2, ry, r2, ry + rh, L"−", 0, isHov(K_ACT, A_CVDEL), K_ACT, A_CVDEL); }
    #undef LABEL
    SelectObject(dc, of);
}

/* ---- 손잡이 (오른쪽 위 도구 넷: 위치 · 크기 · 방향 · 피벗) — 실행기 Emulator 편집과 같은 모양 · 같은 축 (X 빨강 · Y 초록 · Z 파랑) ---- */
static void setTool(int t) { if (t == 3 && GTOOL == 3) t = GPREV; else if (t == 3) GPREV = GTOOL; GTOOL = t; }   /* (0.9.7a) 피벗 = 켜고 끄는 단추 (켜면 옮기기 손잡이가 피벗을 옮김 · 다시 누르면 앞 도구로) */
static struct { int on; POINT o, a[3], ring[3][33]; int rok[3][33]; double L, ax[3][3]; } GZ;
static struct { int axis, moved; POINT m0; double v0[15], a0; } GD;
static const COLORREF GZC[3] = {RGB(235, 77, 75), RGB(106, 186, 76), RGB(72, 126, 232)};
static int gzCenter(double *c) {
    if (SELN < 0 || SELN >= NN) return 0; Node *n = &ND[SELN];
    if (GTOOL == 3) { if (isGroup(SELN) || !n->body) return 0; partCm(n, c); return 1; }
    memcpy(c, n->p, sizeof(double) * 3); return 1;
}
static void gzBuild(void) {
    GZ.on = 0; double c[3]; if (!gzCenter(c)) return; POINT o; double z; if (!proj(c, &o, &z)) return;
    Node *n = &ND[SELN]; double R[9]; rotMat(n->r, R); GZ.L = S(70) * z / CFOC; GZ.o = o; GZ.on = 1; double ry = n->r[1] * M_PI / 180;
    for (int k = 0; k < 3; k++) {
        double *A = GZ.ax[k];
        if (GTOOL == 2) { if (k == 0) { A[0] = cos(ry); A[1] = 0; A[2] = -sin(ry); } else if (k == 1) { A[0] = 0; A[1] = 1; A[2] = 0; } else { A[0] = R[2]; A[1] = R[5]; A[2] = R[8]; } }   /* 각도 = Ry · Rx · Rz */
        else if (GTOOL == 1) { A[0] = R[k]; A[1] = R[3 + k]; A[2] = R[6 + k]; }
        else { A[0] = k == 0; A[1] = k == 1; A[2] = k == 2; }
        if (GTOOL == 2) {
            double u[3], v[3], t[3] = {fabs(A[0]) < .9, fabs(A[0]) >= .9, 0};
            u[0] = A[1] * t[2] - A[2] * t[1]; u[1] = A[2] * t[0] - A[0] * t[2]; u[2] = A[0] * t[1] - A[1] * t[0]; double L = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]); for (int q = 0; q < 3; q++) u[q] /= L;
            v[0] = A[1] * u[2] - A[2] * u[1]; v[1] = A[2] * u[0] - A[0] * u[2]; v[2] = A[0] * u[1] - A[1] * u[0];
            for (int i = 0; i <= 32; i++) { double a = i * M_PI / 16, P[3]; for (int q = 0; q < 3; q++) P[q] = c[q] + GZ.L * .8 * (cos(a) * u[q] + sin(a) * v[q]); GZ.rok[k][i] = proj(P, &GZ.ring[k][i], &z); }
        } else { double P[3] = {c[0] + A[0] * GZ.L, c[1] + A[1] * GZ.L, c[2] + A[2] * GZ.L}; if (!proj(P, &GZ.a[k], &z)) GZ.a[k] = o; }
    }
    if (DIM2) { if (GTOOL == 2) memset(GZ.rok, 0, sizeof GZ.rok[0] * 2); else GZ.a[2] = o; }   /* 2D: X · Y 축 · 돌림은 Z 고리 하나 */
}
static void gzDraw(HDC dc) {
    gzBuild(); if (!GZ.on) return;
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH));
    for (int k = 0; k < 3; k++) {
        int hot = GDRAG == k; HPEN pn = CreatePen(PS_SOLID, S(hot ? 4 : 3), hot ? RGB(255, 230, 120) : GZC[k]); HGDIOBJ op = SelectObject(dc, pn); SetDCBrushColor(dc, hot ? RGB(255, 230, 120) : GZC[k]);
        if (GTOOL == 2) { for (int i = 0; i < 32; i++) if (GZ.rok[k][i] && GZ.rok[k][i + 1]) { MoveToEx(dc, GZ.ring[k][i].x, GZ.ring[k][i].y, NULL); LineTo(dc, GZ.ring[k][i + 1].x, GZ.ring[k][i + 1].y); } }
        else {
            if (DIM2 && k == 2) { SelectObject(dc, op); DeleteObject(pn); continue; }
            POINT a = GZ.a[k]; double dx = a.x - GZ.o.x, dy = a.y - GZ.o.y, L = sqrt(dx * dx + dy * dy);
            if (L > 4) { MoveToEx(dc, GZ.o.x, GZ.o.y, NULL); LineTo(dc, a.x, a.y); double ux = dx / L, uy = dy / L; int h = S(6);
                if (GTOOL == 1) { Rectangle(dc, a.x - h / 2 - 1, a.y - h / 2 - 1, a.x + h / 2 + 1, a.y + h / 2 + 1); }
                else { POINT t[3] = {{(LONG)(a.x + ux * h * 2), (LONG)(a.y + uy * h * 2)}, {(LONG)(a.x - uy * h), (LONG)(a.y + ux * h)}, {(LONG)(a.x + uy * h), (LONG)(a.y - ux * h)}}; Polygon(dc, t, 3); } }
        }
        SelectObject(dc, op); DeleteObject(pn);
    }
    SelectObject(dc, ob);
}
static double gzSeg(double px, double py, double x0, double y0, double x1, double y1) { double dx = x1 - x0, dy = y1 - y0, L = dx * dx + dy * dy, t = L > 1e-9 ? ((px - x0) * dx + (py - y0) * dy) / L : 0; if (t < 0) t = 0; if (t > 1) t = 1; double ex = x0 + t * dx - px, ey = y0 + t * dy - py; return sqrt(ex * ex + ey * ey); }
static int gzHit(int x, int y) {
    RECT r; GetClientRect(PREV, &r); camSet(r.right, r.bottom);
    Node *bk = NULL; if (PAN[P_ANIM] && KSELA >= 0 && KSELA < NKAN && NN && (bk = malloc(sizeof(Node) * NN))) { memcpy(bk, ND, sizeof(Node) * NN); kPose(&KAN_[KSELA], KTIME); }   /* 그려진 자세 그대로 손잡이를 찾음 */
    gzBuild(); if (bk) { memcpy(ND, bk, sizeof(Node) * NN); free(bk); } if (!GZ.on) return -1; int best = -1; double bd = S(8);
    for (int k = 0; k < 3; k++) {
        if (GTOOL == 2) { for (int i = 0; i < 32; i++) if (GZ.rok[k][i] && GZ.rok[k][i + 1]) { double d = gzSeg(x, y, GZ.ring[k][i].x, GZ.ring[k][i].y, GZ.ring[k][i + 1].x, GZ.ring[k][i + 1].y); if (d < bd) { bd = d; best = k; } } }
        else { if (abs(GZ.a[k].x - GZ.o.x) + abs(GZ.a[k].y - GZ.o.y) < 4) continue; double d = gzSeg(x, y, GZ.o.x, GZ.o.y, GZ.a[k].x, GZ.a[k].y); if (d < bd) { bd = d; best = k; } }
    }
    return best;
}
static void gzStart(int k, int x, int y) { MVON = 0; { double v[15]; nodeVals(&ND[SELN], v); kMvEdit(v); MVON = 1; } GDRAG = k; GD.axis = k; GD.moved = 0; GD.m0.x = x; GD.m0.y = y; nodeVals(&ND[SELN], GD.v0); GD.a0 = atan2(-(double)(y - GZ.o.y), (double)(x - GZ.o.x)); }
static void gzMove(int x, int y) {
    if (GDRAG < 0 || SELN < 0 || SELN >= NN) return; int k = GD.axis, fine = GetKeyState(VK_SHIFT) < 0, snapv = GetKeyState(VK_CONTROL) < 0;
    if (!GD.moved) { if (abs(x - GD.m0.x) + abs(y - GD.m0.y) < S(2)) return; snap(); GD.moved = 1; }
    double v[15]; memcpy(v, GD.v0, sizeof v);
    if (GTOOL == 2) {
        double a = atan2(-(double)(y - GZ.o.y), (double)(x - GZ.o.x)), d = (a - GD.a0) * 180 / M_PI; while (d > 180) d -= 360; while (d < -180) d += 360;
        double toward = -(GZ.ax[k][0] * CF[0] + GZ.ax[k][1] * CF[1] + GZ.ax[k][2] * CF[2]) >= 0 ? 1 : -1; if (fine) d *= 0.2;
        v[3 + k] = GD.v0[3 + k] + d * toward; v[3 + k] = snapv ? round(v[3 + k] / 15) * 15 : round(v[3 + k] * 10) / 10;
    } else {
        double Ax = GZ.a[k].x - GZ.o.x, Ay = GZ.a[k].y - GZ.o.y, L2 = Ax * Ax + Ay * Ay; if (L2 < 1) return;
        double t = ((x - GD.m0.x) * Ax + (y - GD.m0.y) * Ay) / L2; if (fine) t *= 0.2;
        if (GTOOL == 1) { double f = 1 + t; if (f < 0.02) f = 0.02; v[6 + k] = GD.v0[6 + k] * f; v[6 + k] = snapv ? round(v[6 + k] * 10) / 10 : round(v[6 + k] * 1000) / 1000; if (fabs(v[6 + k]) < 0.001) v[6 + k] = 0.001; }
        else if (GTOOL == 0) { double dw = t * GZ.L; for (int q = 0; q < 3; q++) v[q] = GD.v0[q] + GZ.ax[k][q] * dw; for (int q = 0; q < 3; q++) v[q] = snapv ? round(v[q] * 2) / 2 : round(v[q] * 1000) / 1000; }
        else { double dw = t * GZ.L, R[9], d[3]; rotMat(ND[SELN].r, R); for (int q = 0; q < 3; q++) d[q] = GZ.ax[k][q] * dw;   /* 세계에서 옮긴 만큼 → 돌리기 전 좌표 */
            for (int q = 0; q < 3; q++) { v[12 + q] = GD.v0[12 + q] + R[q] * d[0] + R[3 + q] * d[1] + R[6 + q] * d[2]; v[12 + q] = snapv ? round(v[12 + q] * 10) / 10 : round(v[12 + q] * 1000) / 1000; } }
    }
    applyVals(v, 0);
}
/* 오른쪽 위 작은 메뉴 (GDI 선 그림) */
static void gtIcon(HDC dc, int t, int x, int y, int s, COLORREF c) {
    HPEN pn = CreatePen(PS_SOLID, S(2) > 2 ? S(2) : 2, c); HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, GetStockObject(NULL_BRUSH)); int cx = x + s / 2, cy = y + s / 2, r = s * 3 / 10, h = S(3);
    if (t == 0) { MoveToEx(dc, cx - r, cy, NULL); LineTo(dc, cx + r + 1, cy); MoveToEx(dc, cx, cy - r, NULL); LineTo(dc, cx, cy + r + 1);
        POINT A[4][3] = {{{cx + r - h, cy - h}, {cx + r, cy}, {cx + r - h, cy + h}}, {{cx - r + h, cy - h}, {cx - r, cy}, {cx - r + h, cy + h}}, {{cx - h, cy - r + h}, {cx, cy - r}, {cx + h, cy - r + h}}, {{cx - h, cy + r - h}, {cx, cy + r}, {cx + h, cy + r - h}}};
        for (int i = 0; i < 4; i++) Polyline(dc, A[i], 3); }
    else if (t == 1) { Rectangle(dc, cx - r, cy - r / 4, cx + r / 4, cy + r); MoveToEx(dc, cx, cy, NULL); LineTo(dc, cx + r, cy - r); POINT a[3] = {{cx + r - h * 2, cy - r}, {cx + r, cy - r}, {cx + r, cy - r + h * 2}}; Polyline(dc, a, 3); }
    else if (t == 2) { Arc(dc, cx - r, cy - r, cx + r, cy + r, cx + r, cy - r / 2, cx + r, cy + r / 2); POINT a[3] = {{cx + r - h, cy + r / 2 - h * 2}, {cx + r - 1, cy + r / 2}, {cx + r + h * 2 - 2, cy + r / 2 - h}}; Polyline(dc, a, 3); }
    else { SelectObject(dc, op); DeleteObject(pn); pn = CreatePen(PS_SOLID, 2, RGB(255, 209, 102)); SelectObject(dc, pn); Ellipse(dc, cx - r * 2 / 3, cy - r * 2 / 3, cx + r * 2 / 3 + 1, cy + r * 2 / 3 + 1); MoveToEx(dc, cx - r, cy, NULL); LineTo(dc, cx + r + 1, cy); MoveToEx(dc, cx, cy - r, NULL); LineTo(dc, cx, cy + r + 1); }
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(pn);
}
static const wchar_t *GKEY[4] = {L"G_MOVE", L"G_SCALE", L"G_ROT", L"G_PIVOT"};
static void drawTools(HDC dc, int W) {
    int s = S(24), g = S(3), x0 = W - S(6) - 4 * s - 3 * g, y = S(6), dw = S(30); if (TREEB && x0 - dw - S(6) < TREER) y = TREEB + S(6);
    glass(dc, x0 - dw - S(6), y - S(3), W - S(3), y + s + S(3), H->color(JDH_C_PANEL), 190);
    if (!LAYERCAKE_ON) { int dx = x0 - dw - S(3); chip(dc, dx, y, dx + dw, y + s, DIM2 ? L"2D" : L"3D", DIM2, isHov(K_TOOL, 4), K_TOOL, 4);
      if (isHov(K_TOOL, 4)) { HGDIOBJ of = SelectObject(dc, FS); txt(dc, T(DIM2 ? L"TO3D" : L"TO2D"), x0 - S(160), y + s + S(4), W - S(6), y + s + S(20), H->color(JDH_C_TEXT), DT_RIGHT); SelectObject(dc, of); } }
    for (int i = 0; i < 4; i++) { int x = x0 + i * (s + g), on = GTOOL == i, hv = isHov(K_TOOL, i);
        if (on || hv) { RECT q = {x, y, x + s, y + s}; HBRUSH b = CreateSolidBrush(on ? H->color(JDH_C_ACCENT) : mix(H->color(JDH_C_PANEL), H->color(JDH_C_TEXT), 40)); FillRect(dc, &q, b); DeleteObject(b); }
        gtIcon(dc, i, x, y, s, on ? RGB(255, 255, 255) : H->color(JDH_C_TEXT)); addHit(x, y, x + s, y + s, K_TOOL, i);
        if (hv) { HGDIOBJ of = SelectObject(dc, FS); txt(dc, T(GKEY[i]), x0 - S(120), y + s + S(4), W - S(6), y + s + S(20), H->color(JDH_C_TEXT), DT_RIGHT); SelectObject(dc, of); } }
}
/* ---- KefRame 그리기: 초록 경로 · 키프레임 큰 점 · 오른쪽 「키프레임」 칸 · 아래 애니메이팅 칸 (타임라인) ---- */
static int KSCRUB; static DWORD KLAST;
static int kAnimH(int H_) { if (!PAN[P_ANIM]) return 0; int h = H_ * 32 / 100; if (h < S(170)) h = S(170); if (h > H_ - S(120)) h = H_ - S(120); return h < 0 ? 0 : h; }
static void kDrawRoutes(HDC dc) {
    static double P[2048][3]; COLORREF G = RGB(77, 226, 122);
    HPEN pn = CreatePen(PS_SOLID, S(2), G); HGDIOBJ op = SelectObject(dc, pn);
    for (int r = 0; r < NKRT; r++) { int n = kRoutePts(&KRT_[r], P, 2048); POINT a, b; double z; int has = 0;
        for (int i = 0; i < n; i++) { if (!proj(P[i], &b, &z)) { has = 0; continue; } if (has) { MoveToEx(dc, a.x, a.y, NULL); LineTo(dc, b.x, b.y); } a = b; has = 1; } }
    SelectObject(dc, op); DeleteObject(pn);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op2 = SelectObject(dc, GetStockObject(DC_PEN)), of = SelectObject(dc, FS);
    for (int i = 0; i < NKPT; i++) { POINT p; double z; if (!proj(KPT[i].p, &p, &z)) continue; int sel = i == KSELP, r = KPT[i].kf ? S(sel ? 7 : 5) : S(3);
        SetDCBrushColor(dc, sel ? RGB(255, 209, 102) : KPT[i].kf ? G : RGB(150, 160, 170)); SetDCPenColor(dc, RGB(20, 30, 24)); Ellipse(dc, p.x - r, p.y - r, p.x + r + 1, p.y + r + 1);
        if (KPT[i].kf) { wchar_t w[64]; MultiByteToWideChar(CP_UTF8, 0, KPT[i].id, -1, w, 64); w[63] = 0; txt(dc, w, p.x + r + S(3), p.y - S(9), p.x + S(140), p.y + S(9), sel ? RGB(255, 209, 102) : G, 0); } }
    SelectObject(dc, of); SelectObject(dc, ob); SelectObject(dc, op2);
}
static void kDrawBones(HDC dc) {   /* 뼈 (kef.setBone) = 부모 피벗 → 자식 피벗 (관절) 선 + 관절 점 · 「키프레임」 칸이나 애니메이팅 칸이 켜졌을 때 · 자세 미리 보기를 따라감 */
    if (!NKBN || DIM2 || (!PAN[P_KEF] && !PAN[P_ANIM])) return;
    COLORREF B = RGB(120, 200, 255); HPEN pn = CreatePen(PS_SOLID, S(3), B); HGDIOBJ op = SelectObject(dc, pn);
    for (int k = 0; k < NKBN; k++) { KT a, b; kOwn(NULL, KBN_[k].a, 0, 0, &a); kOwn(NULL, KBN_[k].b, 0, 0, &b); if (!a.on || !b.on) continue;
        POINT pa, pb; double z; if (!proj(a.piv, &pa, &z) || !proj(b.piv, &pb, &z)) continue; MoveToEx(dc, pa.x, pa.y, NULL); LineTo(dc, pb.x, pb.y); }
    SelectObject(dc, op); DeleteObject(pn);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op2 = SelectObject(dc, GetStockObject(DC_PEN));
    for (int k = 0; k < NKBN; k++) for (int e = 0; e < 2; e++) { KT a; kOwn(NULL, e ? KBN_[k].b : KBN_[k].a, 0, 0, &a); POINT p; double z; if (!a.on || !proj(a.piv, &p, &z)) continue; int r = S(4);
        SetDCBrushColor(dc, RGB(255, 255, 255)); SetDCPenColor(dc, B); Ellipse(dc, p.x - r, p.y - r, p.x + r + 1, p.y + r + 1); }
    SelectObject(dc, ob); SelectObject(dc, op2);
}
static void drawKef(HDC dc, int W, int H_) {   /* 오른쪽 「키프레임」 칸: 키프레임 · 경로 · 뼈 */
    if (!PAN[P_KEF]) return;
    int w = S(230), x = W - w - S(6), y = S(42), rh = S(20), hh = S(22), nk = 0; for (int i = 0; i < NKPT; i++) nk += KPT[i].kf;
    int rows = nk + (NKRT ? 1 + NKRT : 0) + (NKBN ? 1 + NKBN : 0) + (!nk && !NKRT && !NKBN ? 2 : 0), maxR = (H_ - y - S(10) - hh) / rh; if (rows > maxR) rows = maxR; if (rows < 1) rows = 1;
    int b = y + hh + rows * rh + S(6); glass(dc, x, y, x + w, b, H->color(JDH_C_PANEL), 205); addHit(x, y, x + w, b, K_PANEL, 0);
    HGDIOBJ of = SelectObject(dc, FS); wchar_t hd[80]; _snwprintf(hd, 80, T(L"KF_HEAD"), nk, NKRT); hd[79] = 0; txt(dc, hd, x + S(8), y, x + w - S(6), y + hh, H->color(JDH_C_DIM), 0);
    int r = 0, t = y + hh; COLORREF G = RGB(77, 226, 122);
    if (!nk && !NKRT && !NKBN) { RECT q = {x + S(8), t, x + w - S(6), b - S(4)}; SetTextColor(dc, H->color(JDH_C_DIM)); DrawTextW(dc, T(L"KF_NONE"), -1, &q, DT_WORDBREAK | DT_NOPREFIX); SelectObject(dc, of); return; }
    for (int i = 0; i < NKPT && r < rows; i++) { if (!KPT[i].kf) continue; int tt = t + r * rh; r++;
        if (i == KSELP) glass(dc, x + S(2), tt, x + w - S(2), tt + rh, H->color(JDH_C_ACCENT), 110); else if (isHov(K_KROW, i)) glass(dc, x + S(2), tt, x + w - S(2), tt + rh, H->color(JDH_C_TEXT), 25);
        { HBRUSH gb = CreateSolidBrush(G); HGDIOBJ o2 = SelectObject(dc, gb), o3 = SelectObject(dc, GetStockObject(NULL_PEN)); int cy = tt + rh / 2; Ellipse(dc, x + S(9), cy - S(4), x + S(18), cy + S(5)); SelectObject(dc, o2); SelectObject(dc, o3); DeleteObject(gb); }
        wchar_t id[64], pv[96]; MultiByteToWideChar(CP_UTF8, 0, KPT[i].id, -1, id, 64); id[63] = 0;
        if (DIM2) _snwprintf(pv, 96, L"[%g, %g]", KPT[i].p[0], KPT[i].p[1]); else _snwprintf(pv, 96, L"[%g, %g, %g]", KPT[i].p[0], KPT[i].p[1], KPT[i].p[2]); pv[95] = 0;
        txt(dc, id, x + S(24), tt, x + S(100), tt + rh, H->color(JDH_C_TEXT), 0); txt(dc, pv, x + S(100), tt, x + w - S(6), tt + rh, H->color(JDH_C_DIM), DT_RIGHT); addHit(x, tt, x + w, tt + rh, K_KROW, i); }
    if (NKRT && r < rows) { txt(dc, T(L"KF_ROUTES"), x + S(8), t + r * rh, x + w, t + (r + 1) * rh, H->color(JDH_C_DIM), 0); r++; }
    for (int k = 0; k < NKRT && r < rows; k++, r++) { wchar_t ln[400]; int o = _snwprintf(ln, 400, L"%hs · %hs : ", KRT_[k].id, KRT_[k].obj); for (int j = 0; j < KRT_[k].nk && o < 360; j++) o += _snwprintf(ln + o, 400 - o, L"%ls%hs", j ? L" → " : L"", KRT_[k].kf[j]); ln[399] = 0;
        txt(dc, ln, x + S(12), t + r * rh, x + w - S(6), t + (r + 1) * rh, G, 0); }
    if (NKBN && r < rows) { txt(dc, T(L"KF_BONES"), x + S(8), t + r * rh, x + w, t + (r + 1) * rh, H->color(JDH_C_DIM), 0); r++; }
    for (int k = 0; k < NKBN && r < rows; k++, r++) { wchar_t ln[260]; _snwprintf(ln, 260, L"%hs ─ %hs  (%g)", KBN_[k].a, KBN_[k].b, KBN_[k].k); ln[259] = 0; txt(dc, ln, x + S(12), t + r * rh, x + w - S(6), t + (r + 1) * rh, H->color(JDH_C_TEXT), 0); }
    SelectObject(dc, of);
}
static int KTX0, KTX1;   /* 타임라인 x 범위 (끌기) */
/* ---- (0.9.8) 애니메이션 만들기: 「키프레임」 = 지금 시각에 키프레임 (◆) · 두 개를 골라 「무브먼트」 = 고른 노드의 움직임 (도구에 따라 위치 · 크기 · 돌림 · 피벗)
 *      무브먼트 여러 개 = 애니메이션 하나 · 값은 아래 줄 숫자 (끌기 · 누르면 입력) 나 화면의 손잡이로 · 슬라이더 (눈금 줄) = 그 시각 모델 ---- */
static int KSK[2] = {-1, -1}, KSELM = -1, KDRAGK = -1, KDMOV, KDX0, MSCR = -1, MSMOV, MSX0; static double KDMS0, MSV0, MVR[15]; static KTr MVB;
static KAn *kCurA(void) { return KSELA >= 0 && KSELA < NKAN ? &KAN_[KSELA] : NULL; }
static double kSpan(const KAn *A) { double m = A ? kAnMax(A) : 0; return fmax(1000, ceil((m + 400) / 500) * 500); }   /* 타임라인 길이 (끝 뒤에 빈 자리) */
static void kSelClear(void) { KSK[0] = KSK[1] = -1; KSELM = -1; }
static int kTopOf(int i) { if (i < 0 || i >= NN) return -1; while (ND[i].par >= 0) i = ND[i].par; return i; }
static int kNewAnim(void) {
    int g = kTopOf(SELN); if (g < 0) for (int i = 0; i < NN; i++) if (ND[i].par < 0 && isGroup(i)) { g = i; break; } if (g < 0 && NN) g = 0;
    if (g < 0 || NKAN >= 16) { H->status(T(L"M_ANOOBJ")); return 0; }
    KAn *A = &KAN_[NKAN]; memset(A, 0, sizeof *A); snprintf(A->owner, 64, "%s", ND[g].id);
    for (int n = 1; n < 1000; n++) { char id[64]; snprintf(id, 64, "anim%d", n); if (!kAnOf(id)) { snprintf(A->id, 64, "%s", id); break; } }
    KSELA = NKAN++; KSELO = -1; KTIME = 0; kSelClear(); PAN[P_ANIM] = 1; return 1;
}
static void kAddKey(void) {
    if (!kCurA() && !kNewAnim()) return; KAn *A = kCurA(); double ms = round(KTIME / 10) * 10;
    for (int i = 0; i < A->np; i++) if (fabs(A->pms[i] - ms) < 1e-6) { KSK[0] = KSK[1]; KSK[1] = i; return; }
    if (A->np >= 32) { H->status(T(L"M_ANFULL")); return; }
    char id[64] = ""; for (int n = A->np; n < 1000; n++) { snprintf(id, 64, "%s_k%d", A->id, n); if (isnan(kAnMs(A, id))) break; }
    snprintf(A->pid[A->np], 64, "%s", id); A->pms[A->np] = ms; KSK[0] = KSK[1]; KSK[1] = A->np++; KSELM = -1;
}
static void kTrInit(KAn *A, KTr *T) {   /* 새 무브먼트 / 종류를 바꿀 때: 시작 = 그 앞 (없으면 쉼 자리) · 끝 = 시작 (움직임 없음) */
    int i = kPartN(T->part); double t1 = fmin(kAnMs(A, T->p1), kAnMs(A, T->p2)), r[15] = {0}; if (i >= 0) nodeVals(&ND[i], r);
    const double *base = T->ty == 1 ? r : T->ty == 3 ? r + 6 : r + 12; memcpy(T->a, base, sizeof T->a);
    if (T->ty == 4) { T->a[0] = T->a[1] = T->a[2] = 0; if (i >= 0) memcpy(T->a, ND[i].cm, sizeof T->a); }
    double v[3]; KTr keep = *T; T->ty = -1; if (kTrVal(A, keep.part, keep.ty, t1 - 1e-6, v)) memcpy(keep.a, v, sizeof v); *T = keep;
    memcpy(T->b, T->a, sizeof T->b); if (T->ty == 2) { if (!T->axis[0]) snprintf(T->axis, 64, "X"); T->ang = 0;
        for (int k = 0; k < A->nt; k++) { KTr *o = &A->tr[k]; if (o == T || o->ty != 2 || strcmp(o->part, T->part) || strcmp(o->axis, T->axis)) continue; double e = fmax(kAnMs(A, o->p1), kAnMs(A, o->p2)); if (e <= t1 + 1e-6) T->ang = o->ang; } }
}
static void kAddMove(void) {
    KAn *A = kCurA(); if (!A || KSK[0] < 0 || KSK[1] < 0 || KSK[0] == KSK[1]) { H->status(T(L"M_NEEDKEYS")); return; }
    if (SELN < 0 || SELN >= NN) { H->status(T(L"M_NEEDPART")); return; } if (A->nt >= 64) { H->status(T(L"M_ANFULL")); return; }
    int a = KSK[0], b = KSK[1]; if (A->pms[a] > A->pms[b]) { int s = a; a = b; b = s; }
    KTr *T = &A->tr[A->nt]; memset(T, 0, sizeof *T);
    if (!strcmp(ND[SELN].id, A->owner)) snprintf(T->part, 96, "%s", A->owner); else snprintf(T->part, 96, "%s.%s", A->owner, ND[SELN].id);
    snprintf(T->p1, 64, "%s", A->pid[a]); snprintf(T->p2, 64, "%s", A->pid[b]);
    T->ty = GTOOL == 0 ? 1 : GTOOL == 1 ? 3 : GTOOL == 2 ? 2 : 4; T->ease = 0; kTrInit(A, T); KSELM = A->nt++; KTIME = A->pms[b];
}
static void kDelSel(void) {
    KAn *A = kCurA(); if (!A) return;
    if (KSELM >= 0 && KSELM < A->nt) { memmove(&A->tr[KSELM], &A->tr[KSELM + 1], sizeof(KTr) * (A->nt - KSELM - 1)); A->nt--; KSELM = -1; return; }
    for (int s = 1; s >= 0; s--) { int k = KSK[s]; if (k < 0 || k >= A->np) continue; char id[64]; snprintf(id, 64, "%s", A->pid[k]);
        for (int t = 0; t < A->nt; t++) if (!strcmp(A->tr[t].p1, id) || !strcmp(A->tr[t].p2, id)) { memmove(&A->tr[t], &A->tr[t + 1], sizeof(KTr) * (A->nt - t - 1)); A->nt--; t--; }
        memmove(A->pid[k], A->pid[k + 1], sizeof A->pid[0] * (A->np - k - 1)); memmove(&A->pms[k], &A->pms[k + 1], sizeof(double) * (A->np - k - 1)); A->np--;
        if (KSK[0] > k) KSK[0]--; }
    kSelClear();
}
static int kMvEdit(const double *v) {   /* 무브먼트를 고른 채 그 노드를 손잡이 · 칸으로 고치면 → 그 무브먼트의 끝값 (노드 자체는 그대로) */
    KAn *A = kCurA(); if (!A || KSELM < 0 || KSELM >= A->nt || !PAN[P_ANIM] || SELN < 0 || SELN >= NN) return 0; KTr *M = &A->tr[KSELM]; if (kPartN(M->part) != SELN) return 0;
    if (!MVON) { MVB = *M; nodeVals(&ND[SELN], MVR); } double d[15]; for (int q = 0; q < 15; q++) d[q] = v[q] - MVR[q];
    if (M->ty == 2) { int k = !_stricmp(M->axis, "X") ? 0 : !_stricmp(M->axis, "Y") ? 1 : !_stricmp(M->axis, "Z") ? 2 : (fabs(d[3]) >= fabs(d[4]) && fabs(d[3]) >= fabs(d[5]) ? 0 : fabs(d[4]) >= fabs(d[5]) ? 1 : 2); M->ang = round((MVB.ang + d[3 + k]) * 10) / 10; }
    else { int o = M->ty == 1 ? 0 : M->ty == 3 ? 6 : 12; for (int q = 0; q < 3; q++) M->b[q] = round((MVB.b[q] + d[o + q]) * 1000) / 1000; }
    InvalidateRect(PREV, NULL, FALSE); return 1;
}
static double kMvGet(const KTr *M, int f) { return M->ty == 2 ? M->ang : M->b[f - 2]; }
static void kMvSet(KTr *M, int f, double x) { if (M->ty == 2) M->ang = round(x * 10) / 10; else M->b[f - 2] = round(x * 1000) / 1000; }
static void drawAnim(HDC dc, int W, int H_) {   /* 아래 애니메이팅 칸 — 오브젝트 → 애니메이션 → 타임라인 (로그 자리) */
    int AH = kAnimH(H_); if (!AH) return;
    int x0 = SW_() + S(6), x1 = W - S(6), y0 = H_ - AH - S(4), y1 = H_ - S(4), wl = S(150), rh = S(20), hh = S(22);
    glass(dc, x0, y0, x1, y1, H->color(JDH_C_PANEL), 215); addHit(x0, y0, x1, y1, K_PANEL, 0);
    HGDIOBJ of = SelectObject(dc, FS);
    /* 왼쪽: 오브젝트 (애니메이션을 받은 것) · 그 애니메이션 · 「+」 = 새 애니메이션 */
    const char *own[16]; int no = 0; for (int i = 0; i < NKAN; i++) { int f = 0; for (int j = 0; j < no; j++) if (!strcmp(own[j], KAN_[i].owner)) f = 1; if (!f && no < 16) own[no++] = KAN_[i].owner; }
    if (KSELA >= 0 && KSELA < NKAN) for (int j = 0; j < no; j++) if (!strcmp(own[j], KAN_[KSELA].owner)) KSELO = j;
    if (KSELO < 0 || KSELO >= no) KSELO = 0;
    int t = y0 + S(2); txt(dc, T(L"AN_OBJS"), x0 + S(8), t, x0 + wl, t + hh, H->color(JDH_C_DIM), 0); t += hh;
    for (int j = 0; j < no && t + rh < y1; j++, t += rh) { if (j == KSELO) glass(dc, x0 + S(2), t, x0 + wl - S(2), t + rh, H->color(JDH_C_ACCENT), 110); else if (isHov(K_AOBJ, j)) glass(dc, x0 + S(2), t, x0 + wl - S(2), t + rh, H->color(JDH_C_TEXT), 25);
        wchar_t w[64]; MultiByteToWideChar(CP_UTF8, 0, own[j], -1, w, 64); w[63] = 0; txt(dc, w, x0 + S(10), t, x0 + wl - S(4), t + rh, H->color(JDH_C_TEXT), 0); addHit(x0, t, x0 + wl, t + rh, K_AOBJ, j); }
    t += S(4); txt(dc, T(L"AN_ANIMS"), x0 + S(8), t, x0 + wl, t + hh, H->color(JDH_C_DIM), 0); chip(dc, x0 + wl - S(28), t + S(2), x0 + wl - S(6), t + hh - S(2), L"+", 0, isHov(K_ANBTN, 3), K_ANBTN, 3); t += hh;
    if (KSELA >= 0 && KSELA < NKAN && no && strcmp(KAN_[KSELA].owner, own[KSELO])) KSELA = -1;
    int skip = 0; { int rows = (y1 - t) / rh, pos = -1, k = 0; for (int i = 0; i < NKAN; i++) { if (strcmp(KAN_[i].owner, own[KSELO])) continue; if (i == KSELA) pos = k; k++; } if (rows > 0 && pos >= rows) skip = pos - rows + 1; }   /* 고른 애니메이션이 보이게 */
    for (int i = 0; i < NKAN && t + rh <= y1; i++) { if (strcmp(KAN_[i].owner, own[KSELO])) continue; if (KSELA < 0) KSELA = i; if (skip > 0) { skip--; continue; }
        if (i == KSELA) glass(dc, x0 + S(2), t, x0 + wl - S(2), t + rh, H->color(JDH_C_ACCENT), 110); else if (isHov(K_ANIM, i)) glass(dc, x0 + S(2), t, x0 + wl - S(2), t + rh, H->color(JDH_C_TEXT), 25);
        wchar_t w[96]; _snwprintf(w, 96, L"%hs  ·  %g ms", KAN_[i].id, kAnMax(&KAN_[i])); w[95] = 0; txt(dc, w, x0 + S(10), t, x0 + wl - S(4), t + rh, H->color(JDH_C_TEXT), 0); addHit(x0, t, x0 + wl, t + rh, K_ANIM, i); t += rh; }
    { HPEN sp = CreatePen(PS_SOLID, 1, mix(H->color(JDH_C_PANEL), H->color(JDH_C_TEXT), 50)); HGDIOBJ o2 = SelectObject(dc, sp); MoveToEx(dc, x0 + wl, y0 + S(6), NULL); LineTo(dc, x0 + wl, y1 - S(6)); SelectObject(dc, o2); DeleteObject(sp); }
    int lx = x0 + wl + S(8);
    if (KSELA < 0 || KSELA >= NKAN) { RECT q = {lx, y0 + S(8), x1 - S(10), y1 - S(6)}; SetTextColor(dc, H->color(JDH_C_DIM)); DrawTextW(dc, T(L"AN_NONE"), -1, &q, DT_WORDBREAK | DT_NOPREFIX); SelectObject(dc, of); return; }
    /* 오른쪽 위: ▶ · 시각 · 「키프레임」 「무브먼트」 「지우기」 */
    KAn *A = &KAN_[KSELA]; double mx = kSpan(A); if (KTIME > mx) KTIME = mx;
    for (int s = 0; s < 2; s++) if (KSK[s] >= A->np) KSK[s] = -1; if (KSELM >= A->nt) KSELM = -1;
    int nw = S(100); KTX0 = lx + nw; KTX1 = x1 - S(14); int ty = y0 + S(4);
    chip(dc, lx, ty, lx + S(30), ty + S(22), KPLAY ? L"❚❚" : L"▶", KPLAY, isHov(K_PLAY, 0), K_PLAY, 0);
    { static const wchar_t *BK_[3] = {L"AN_KEY", L"AN_MOVE", L"AN_DEL"}; int r = x1 - S(8);
      for (int i = 2; i >= 0; i--) { const wchar_t *s = T(BK_[i]); SIZE z; GetTextExtentPoint32W(dc, s, (int)wcslen(s), &z); int l = r - z.cx - S(14); chip(dc, l, ty, r, ty + S(22), s, 0, isHov(K_ANBTN, i), K_ANBTN, i); r = l - S(4); }
      wchar_t tl[96]; _snwprintf(tl, 96, T(L"AN_TIME"), A->id, KTIME, kAnMax(A)); tl[95] = 0; txt(dc, tl, lx + S(38), ty, r - S(4), ty + S(22), H->color(JDH_C_TEXT), 0); }
    /* 둘째 줄: 고른 무브먼트의 값 (종류 · 축 · 값 · 이징) — 없으면 도움말 */
    int my = ty + S(26);
    if (KSELM >= 0) { KTr *M = &A->tr[KSELM]; static const wchar_t *TY[5] = {L"", L"MV_POS", L"MV_ROT", L"MV_SCL", L"MV_PIV"}; int c = lx, ch = S(20);
        const char *d = strchr(M->part, '.'); wchar_t w[96]; _snwprintf(w, 96, L"%hs  %hs → %hs", d ? d + 1 : M->part, M->p1, M->p2); w[95] = 0; txt(dc, w, c, my, c + S(180), my + ch, RGB(255, 209, 102), 0); c += S(184);
        chip(dc, c, my, c + S(56), my + ch, T(TY[M->ty < 1 || M->ty > 4 ? 2 : M->ty]), 0, isHov(K_MVF, 0), K_MVF, 0); c += S(60);
        if (M->ty == 2) { wchar_t ax[64]; MultiByteToWideChar(CP_UTF8, 0, M->axis, -1, ax, 64); ax[63] = 0; txt(dc, T(L"MV_AXIS"), c, my, c + S(24), my + ch, H->color(JDH_C_DIM), 0); c += S(24); chip(dc, c, my, c + S(56), my + ch, ax, 0, isHov(K_MVF, 1), K_MVF, 1); c += S(60);
            wchar_t v[32]; _snwprintf(v, 32, L"%g°", M->ang); v[31] = 0; chip(dc, c, my, c + S(56), my + ch, v, 0, isHov(K_MVF, 2) || MSCR == 2, K_MVF, 2); c += S(60); }
        else { txt(dc, T(L"MV_END"), c, my, c + S(24), my + ch, H->color(JDH_C_DIM), 0); c += S(24);
            for (int q = 0; q < 3; q++) { wchar_t v[32]; _snwprintf(v, 32, L"%g", round(M->b[q] * 1e4) / 1e4); v[31] = 0; chip(dc, c, my, c + S(52), my + ch, v, 0, isHov(K_MVF, 2 + q) || MSCR == 2 + q, K_MVF, 2 + q);
                RECT ab = {c, my + S(3), c + S(2), my + ch - S(3)}; HBRUSH br = CreateSolidBrush(q == 0 ? RGB(235, 90, 90) : q == 1 ? RGB(106, 196, 96) : RGB(90, 140, 240)); FillRect(dc, &ab, br); DeleteObject(br); c += S(55); } }
        txt(dc, T(L"MV_EASE"), c + S(4), my, c + S(40), my + ch, H->color(JDH_C_DIM), 0); c += S(40); { wchar_t v[8]; _snwprintf(v, 8, L"%d", M->ease); chip(dc, c, my, c + S(30), my + ch, v, 0, isHov(K_MVF, 5), K_MVF, 5); } }
    else txt(dc, T(L"AN_HINT"), lx, my, x1 - S(10), my + S(20), H->color(JDH_C_DIM), 0);
    int ry = my + S(26), rb = y1 - S(8);
    #define TX(ms) (KTX0 + (int)((KTX1 - KTX0) * (ms) / mx))
    addHit(KTX0 - S(4), ry, KTX1 + S(4), rb, K_TL, 0);   /* 슬라이더 (눈금 줄 · 빈 곳) = 그 시각 모델 — 키프레임 · 무브먼트는 그 위에 */
    {   /* 눈금 (슬라이더 줄) */
        RECT sb = {KTX0, ry, KTX1, ry + S(14)}; HBRUSH b2 = CreateSolidBrush(mix(H->color(JDH_C_PANEL), H->color(JDH_C_TEXT), 18)); FillRect(dc, &sb, b2); DeleteObject(b2);
        HPEN gp = CreatePen(PS_SOLID, 1, mix(H->color(JDH_C_PANEL), H->color(JDH_C_TEXT), 40)); HGDIOBJ o2 = SelectObject(dc, gp);
        double st = 100; while ((KTX1 - KTX0) * st / mx < S(46)) st *= st == 100 || st == 1000 ? 2.5 : 2;
        for (double m = 0; m <= mx + 1e-9; m += st) { int X = TX(m); MoveToEx(dc, X, ry, NULL); LineTo(dc, X, rb); wchar_t s[24]; _snwprintf(s, 24, L"%g", m); s[23] = 0; txt(dc, s, X + S(2), ry, X + S(60), ry + S(14), H->color(JDH_C_DIM), 0); }
        SelectObject(dc, o2); DeleteObject(gp);
    }
    int py = ry + S(22);   /* 키프레임 (◆ · 고른 것 = 흰 테두리 · 끌기 = 시각 옮기기 · 누르기 = 고르기) */
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op = SelectObject(dc, GetStockObject(NULL_PEN));
    for (int i = 0; i < A->np; i++) { int X = TX(A->pms[i]), d = S(6), sel = i == KSK[0] || i == KSK[1]; POINT q[4] = {{X, py - d}, {X + d, py}, {X, py + d}, {X - d, py}};
        if (sel) { POINT o[4] = {{X, py - d - S(2)}, {X + d + S(2), py}, {X, py + d + S(2)}, {X - d - S(2), py}}; SetDCBrushColor(dc, RGB(255, 255, 255)); Polygon(dc, o, 4); }
        SetDCBrushColor(dc, isHov(K_KEY, i) ? RGB(255, 230, 150) : RGB(255, 209, 102)); Polygon(dc, q, 4); addHit(X - d - S(2), py - d - S(2), X + d + S(3), py + d + S(3), K_KEY, i);
        wchar_t w[64]; const char *nm = strrchr(A->pid[i], '_') && !strncmp(A->pid[i], A->id, strlen(A->id)) ? strrchr(A->pid[i], '_') + 1 : A->pid[i]; MultiByteToWideChar(CP_UTF8, 0, nm, -1, w, 64); w[63] = 0;
        txt(dc, w, X + d + S(2), py - S(8), X + S(70), py + S(8), RGB(255, 209, 102), 0); }
    /* 파트마다 줄 · 무브먼트 막대 (1 위치 빨강 · 2 회전 파랑 · 3 크기 초록 · 4 피벗 노랑 · 누르기 = 고르기) */
    const char *parts[48]; int np = 0; for (int i = 0; i < A->nt && np < 48; i++) { int f = 0; for (int j = 0; j < np; j++) if (!strcmp(parts[j], A->tr[i].part)) f = 1; if (!f) parts[np++] = A->tr[i].part; }
    static const COLORREF TC[5] = {0, RGB(235, 90, 90), RGB(90, 140, 240), RGB(106, 196, 96), RGB(240, 200, 80)};
    int prh = S(18), y = py + S(14);
    for (int k = 0; k < np && y + prh <= rb; k++, y += prh) {
        const char *d = strchr(parts[k], '.'); wchar_t w[96]; MultiByteToWideChar(CP_UTF8, 0, d ? d + 1 : parts[k], -1, w, 96); w[95] = 0;
        SelectObject(dc, op); txt(dc, w, lx, y, KTX0 - S(6), y + prh, H->color(JDH_C_TEXT), 0); SelectObject(dc, GetStockObject(NULL_PEN));
        for (int i = 0; i < A->nt; i++) { KTr *Tr = &A->tr[i]; if (strcmp(Tr->part, parts[k])) continue; double a = kAnMs(A, Tr->p1), b = kAnMs(A, Tr->p2); if (isnan(a) || isnan(b)) continue; if (a > b) { double s = a; a = b; b = s; }
            int l = TX(a), r = TX(b); if (r - l < S(4)) r = l + S(4); int lane = Tr->ty - 1, bh = (prh - S(4)) / 4; RECT q = {l, y + S(2) + lane * bh, r, y + S(2) + (lane + 1) * bh};
            if (i == KSELM) { RECT o = {q.left - S(2), q.top - S(2), q.right + S(2), q.bottom + S(2)}; SetDCBrushColor(dc, RGB(255, 255, 255)); FillRect(dc, &o, (HBRUSH)GetStockObject(DC_BRUSH)); }
            SetDCBrushColor(dc, TC[Tr->ty < 1 || Tr->ty > 4 ? 1 : Tr->ty]); FillRect(dc, &q, (HBRUSH)GetStockObject(DC_BRUSH)); addHit(l, y, r, y + prh, K_MVBAR, i); }
    }
    SelectObject(dc, ob); SelectObject(dc, op);
    {   /* 재생 머리 (슬라이더 손잡이) */
        int X = TX(KTIME); HPEN hp = CreatePen(PS_SOLID, S(2), RGB(255, 255, 255)); HGDIOBJ o2 = SelectObject(dc, hp); MoveToEx(dc, X, ry, NULL); LineTo(dc, X, rb); SelectObject(dc, o2); DeleteObject(hp);
        POINT q[3] = {{X - S(6), ry}, {X + S(6), ry}, {X, ry + S(9)}}; HGDIOBJ o3 = SelectObject(dc, GetStockObject(WHITE_BRUSH)); Polygon(dc, q, 3); SelectObject(dc, o3);
    }
    #undef TX
    SelectObject(dc, of);
}
static void kScrub(int x) { KAn *A = kCurA(); if (!A || KTX1 <= KTX0) return; double mx = kSpan(A); double t = (double)(x - KTX0) / (KTX1 - KTX0) * mx; KTIME = round(fmin(mx, fmax(0, t))); InvalidateRect(PREV, NULL, FALSE); }
static void kTick(void) {   /* 재생 (16 ms 타이머) — 끝에 닿으면 처음부터 */
    if (!KPLAY || KSELA < 0 || KSELA >= NKAN) return; DWORD now = GetTickCount(); double dt = KLAST ? (double)(now - KLAST) : 16; KLAST = now;
    double mx = kAnMax(&KAN_[KSELA]); if (mx <= 0) mx = 1000; KTIME += dt; if (KTIME > mx) KTIME = 0; InvalidateRect(PREV, NULL, FALSE);
}
static void drawModal(HDC dc, int W, int H_) {   /* (0.9.9) G / R / S 중 = 축 선 + 아래 줄 · F1 = 단축키 표 */
    HGDIOBJ of = SelectObject(dc, FS);
    if (MOD && SELN >= 0 && SELN < NN) {
        if (MAXS >= 0) { static const COLORREF AC[3] = {RGB(255, 80, 80), RGB(110, 220, 90), RGB(80, 140, 255)}; double c[3], q[3], z; POINT pc, pb; memcpy(c, ND[SELN].p, sizeof c); memcpy(q, c, sizeof q); q[MAXS] += DIM2 ? 50 / fmax(K2, 1e-9) : MZ * 0.05;
            if (proj(c, &pc, &z) && proj(q, &pb, &z)) { double dx = pb.x - pc.x, dy = pb.y - pc.y, l = hypot(dx, dy); if (l > 0.5) { dx /= l; dy /= l; HPEN pn = CreatePen(PS_SOLID, S(1) > 1 ? S(1) : 1, AC[MAXS]); HGDIOBJ op = SelectObject(dc, pn);
                MoveToEx(dc, (int)(pc.x - dx * 4000), (int)(pc.y - dy * 4000), NULL); LineTo(dc, (int)(pc.x + dx * 4000), (int)(pc.y + dy * 4000)); SelectObject(dc, op); DeleteObject(pn); } } }
        wchar_t ax[8] = L""; if (MAXS >= 0) _snwprintf(ax, 8, L" %lc", L'X' + MAXS);
        wchar_t m[300]; _snwprintf(m, 300, T(L"MODAL"), MOD == 'G' ? T(L"MD_G") : MOD == 'R' ? T(L"MD_R") : T(L"MD_S"), ax, MNUM[0] ? MNUM : L"—"); m[299] = 0;
        glass(dc, SW_() + S(4), H_ - S(28), W - S(4), H_ - S(2), H->color(JDH_C_PANEL), 215); txt(dc, m, SW_() + S(10), H_ - S(28), W - S(8), H_ - S(2), H->color(JDH_C_TEXT), 0);
    }
    if (KHELP) { const wchar_t *t = T(L"KEYS"); RECT q = {0, 0, W - SW_() - S(40), 0}; DrawTextW(dc, t, -1, &q, DT_CALCRECT | DT_WORDBREAK | DT_EXPANDTABS);
        int w = q.right + S(24), h = q.bottom + S(20), x = SW_() + (W - SW_() - w) / 2, y = (H_ - h) / 2; if (x < SW_() + S(4)) x = SW_() + S(4); if (y < S(4)) y = S(4);
        glass(dc, x, y, x + w, y + h, H->color(JDH_C_PANEL), 235); RECT d = {x + S(12), y + S(10), x + w - S(12), y + h - S(10)}; SetTextColor(dc, H->color(JDH_C_TEXT)); SetBkMode(dc, TRANSPARENT); DrawTextW(dc, t, -1, &d, DT_WORDBREAK | DT_EXPANDTABS); }
    SelectObject(dc, of);
}
static void paintPrev(HWND h, HDC dc) {
    RECT r; GetClientRect(h, &r); HBRUSH bg = CreateSolidBrush(H->color(JDH_C_DEEP)); FillRect(dc, &r, bg); DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT); HGDIOBJ of = SelectObject(dc, FN); NH = 0;
    static Node *BK; static int capBK; int posed = 0;   /* 애니메이팅 칸: 그 시각 자세로 그림 (그린 뒤 되돌림) */
    if (PAN[P_ANIM] && KSELA >= 0 && KSELA < NKAN && NN) { if (capBK < NN) { capBK = NN; BK = realloc(BK, sizeof(Node) * capBK); } memcpy(BK, ND, sizeof(Node) * NN); kPose(&KAN_[KSELA], KTIME); posed = 1; }
    int AH = kAnimH(r.bottom), HB = r.bottom - AH;
    if (!NN && !NKPT) { SetTextColor(dc, H->color(JDH_C_DIM)); RECT t = {SW_() + S(16), S(16), r.right - S(12), r.bottom}; DrawTextW(dc, T(DIM2 ? L"EMPTY2" : L"EMPTY"), -1, &t, DT_WORDBREAK); }
    else {
        buildTris(r.right, r.bottom);
        if (DIM2) {   /* 2D 격자 (칸 = 화면 40 픽셀 이상이 되는 1 · 2 · 5 × 10^n) · 원점 축 */
            double st = 1e9; { static const double M[3] = {1, 2, 5}; for (int e = -3; e < 9 && st > 1e8; e++) for (int m = 0; m < 3; m++) { double c = M[m] * pow(10, e); if (c * K2 >= S(40)) { st = c; break; } } } 
            HPEN g1 = CreatePen(PS_SOLID, 1, mix(H->color(JDH_C_DEEP), H->color(JDH_C_TEXT), 22)), g2_ = CreatePen(PS_SOLID, 1, mix(H->color(JDH_C_DEEP), H->color(JDH_C_TEXT), 70)); HGDIOBJ op = SelectObject(dc, g1);
            double x0 = CEN[0] - r.right / 2.0 / K2, x1 = CEN[0] + r.right / 2.0 / K2, y0 = CEN[1] - r.bottom / 2.0 / K2, y1 = CEN[1] + r.bottom / 2.0 / K2;
            for (double gx = floor(x0 / st) * st; gx <= x1; gx += st) { int X = (int)floor(r.right / 2.0 + (gx - CEN[0]) * K2 + .5); SelectObject(dc, fabs(gx) < st / 2 ? g2_ : g1); MoveToEx(dc, X, 0, NULL); LineTo(dc, X, r.bottom); }
            for (double gy = floor(y0 / st) * st; gy <= y1; gy += st) { int Y = (int)floor(r.bottom / 2.0 - (gy - CEN[1]) * K2 + .5); SelectObject(dc, fabs(gy) < st / 2 ? g2_ : g1); MoveToEx(dc, 0, Y, NULL); LineTo(dc, r.right, Y); }
            SelectObject(dc, op); DeleteObject(g1); DeleteObject(g2_);
            wchar_t sl[40]; _snwprintf(sl, 40, L"%g", st); sl[39] = 0; HGDIOBJ of2 = SelectObject(dc, FS); txt(dc, sl, SW_() + S(8), r.bottom - S(44), r.right, r.bottom - S(26), H->color(JDH_C_DIM), 0); SelectObject(dc, of2);
        }
        HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op = SelectObject(dc, GetStockObject(DC_PEN));
        HBRUSH hat = CreateHatchBrush(HS_DIAGCROSS, RGB(255, 255, 255));
        for (int i = 0; i < NT; i++) {
            if (COLV) { SetDCPenColor(dc, TB[i].c); SelectObject(dc, GetStockObject(NULL_BRUSH)); Polygon(dc, TB[i].p, 3); SelectObject(dc, GetStockObject(DC_BRUSH)); continue; }   /* 콜라이더 보기: 모델은 선만 (반투명처럼) */
            SetDCBrushColor(dc, TB[i].c); SetDCPenColor(dc, TB[i].sel ? RGB(255, 159, 67) : TB[i].c); Polygon(dc, TB[i].p, 3);
            if (TB[i].tex) { SelectObject(dc, hat); SetDCPenColor(dc, TB[i].c); Polygon(dc, TB[i].p, 3); SelectObject(dc, GetStockObject(DC_BRUSH)); }   /* 텍스쳐 면 = 빗금 (그림은 실행기에서) */
        }
        SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(hat);
        if (COLV) colliders(dc);
        kDrawRoutes(dc); kDrawBones(dc); pivotMark(dc); gzDraw(dc);
    }
    SelectObject(dc, FS);
    if (SRC[0]) txt(dc, SRC, SW_() + S(8), S(36), r.right - S(8), S(52), H->color(JDH_C_DIM), DT_RIGHT);
    if (NN && !AH && !(PAN[P_PROP] && SELN >= 0)) txt(dc, T(L"HINT"), SW_() + S(8), r.bottom - S(22), r.right - S(8), r.bottom - S(4), H->color(JDH_C_DIM), 0);
    SelectObject(dc, FN);
    drawTree(dc, r.right, HB); drawProp(dc, r.right, HB); drawKef(dc, r.right, HB); drawAnim(dc, r.right, r.bottom);
    drawStrip(dc, r.bottom); drawTools(dc, r.right); drawFly(dc); drawTip(dc); drawModal(dc, r.right, r.bottom);
    SelectObject(dc, of);
    if (posed) memcpy(ND, BK, sizeof(Node) * NN);
}

/* ---- 칸 입력 (값 칩을 누르면 그 자리에) ---- */
static void edEnd(int commit) {
    if (!EDC || EDF < 0) return; int f = EDF; EDF = -1; wchar_t w[80]; GetWindowTextW(EDC, w, 80); ShowWindow(EDC, SW_HIDE);
    if (commit) { if (f >= 100) { KAn *A = kCurA(); if (A && KSELM >= 0 && KSELM < A->nt) { char u[64]; WideCharToMultiByte(CP_UTF8, 0, w, -1, u, 64, NULL, NULL); u[63] = 0; char *e; double x = strtod(u, &e); if (e != u) kMvSet(&A->tr[KSELM], f - 100, x); } } else applyField(f, w); }
    InvalidateRect(PREV, NULL, FALSE);
}
static void edStartMv(int f) {   /* 무브먼트 값 칸에 바로 입력 */
    KAn *A = kCurA(); if (!A || KSELM < 0 || KSELM >= A->nt) return; int k = -1; for (int i = 0; i < NH; i++) if (HT[i].k == K_MVF && HT[i].a == f) k = i; if (k < 0) return;
    wchar_t w[40]; _snwprintf(w, 40, L"%g", round(kMvGet(&A->tr[KSELM], f) * 1e4) / 1e4); w[39] = 0; RECT *r = &HT[k].r; EDF = 100 + f;
    MoveWindow(EDC, r->left + S(3), r->top + S(3), r->right - r->left - S(6), r->bottom - r->top - S(5), TRUE); SetWindowTextW(EDC, w); ShowWindow(EDC, SW_SHOW); SetFocus(EDC); SendMessageW(EDC, EM_SETSEL, 0, -1);
}
static LRESULT CALLBACK EdcProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_KEYDOWN && wp == VK_RETURN) { edEnd(1); SetFocus(PREV); return 0; }
    if (m == WM_KEYDOWN && wp == VK_ESCAPE) { edEnd(0); SetFocus(PREV); return 0; }
    if (m == WM_KEYDOWN && wp == VK_TAB) { int f = EDF; edEnd(1); return f >= 0 && f < 14 ? (SendMessageW(PREV, WM_APP + 1, f + 1, 0), 0) : 0; }   /* Tab = 다음 칸 */
    if (m == WM_CHAR && (wp == L'\r' || wp == 27 || wp == L'\t')) return 0;
    if (m == WM_KILLFOCUS) edEnd(1);
    return CallWindowProcW(OLDEDC, h, m, wp, lp);
}
static void edStart(int f) {
    if (SELN < 0 || SELN >= NN) return; int k = -1; for (int i = 0; i < NH; i++) if (HT[i].k == K_VAL && HT[i].a == f) k = i; if (k < 0) return;
    Node *n = &ND[SELN]; wchar_t w[80] = L"";
    if (f == 20) MultiByteToWideChar(CP_UTF8, 0, n->id, -1, w, 80); else if (f == 23) MultiByteToWideChar(CP_UTF8, 0, FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color, -1, w, 80);
    else if (f == 24) _snwprintf(w, 80, L"%d", n->sides);
    else if (f == 31) _snwprintf(w, 80, L"%d", n->layer);
    else if (f == 26) { if (hasPts(n)) _snwprintf(w, 80, L"%d", n->res); else { int L = 0; for (int q = 0; q < n->npr && q < 4; q++) L += _snwprintf(w + L, 80 - L, L"%ls%g", q ? L" " : L"", n->prm[q]); } }
    else if (f == 29) { if (!n->nbl) return; int p = PTI < n->nbl ? PTI : n->nbl - 1; if (!strcmp(n->kind, "blob")) _snwprintf(w, 80, L"%g %g %g %g", n->bl[p][0], n->bl[p][1], n->bl[p][2], n->bl[p][3]); else _snwprintf(w, 80, L"%g %g", n->bl[p][0], n->bl[p][1]); }
    else if (f == 30) { if (!n->ncv) return; float *c = n->cv[n->ncv - 1]; _snwprintf(w, 80, L"%d %g %d", (int)c[0], c[1], (int)c[2]); }
    else { double v[15]; nodeVals(n, v); if (f < 2 && pcdOn()) _snwprintf(w, 80, L"%g", round(pcdTo(f, v[f]))); else _snwprintf(w, 80, L"%g", round(v[f] * 1e4) / 1e4); } w[79] = 0;
    RECT *r = &HT[k].r; EDF = f; MoveWindow(EDC, r->left + S(3), r->top + S(3), r->right - r->left - S(6), r->bottom - r->top - S(5), TRUE);
    SetWindowTextW(EDC, w); ShowWindow(EDC, SW_SHOW); SetFocus(EDC); SendMessageW(EDC, EM_SETSEL, 0, -1);
}
static int popup(const wchar_t **items, int n, int cur, const RECT *at) {
    HMENU m = CreatePopupMenu(); for (int i = 0; i < n; i++) AppendMenuW(m, MF_STRING | (i == cur ? MF_CHECKED : 0), i + 1, items[i]);
    POINT p = {at->left, at->bottom}; ClientToScreen(PREV, &p); int r = TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, PREV, NULL); DestroyMenu(m); return r - 1;
}
static void doAct(int a) {
    switch (a) {
    case A_CUBE: case A_BALL: case A_PLANE: case A_POLY: addShape(a - A_CUBE); PAN[P_PROP] = 1; break;
    case A_GROUP: groupChecked(); break; case A_UNGROUP: ungroupSel(); break; case A_DEL: delSel(); break;
    case A_COPY: doCopy(); break; case A_PASTE: doPaste(); break; case A_OPEN: fileDlg(0); break; case A_SAVE: fileDlg(1); break;
    case A_ALL: case A_ONE: ONLY = a == A_ONE; fitView(); break; case A_COL: COLV = !COLV; break;
    case A_PCD: if (PCDV) { PCDV = 0; H->status(T(L"M_PCDOFF")); } else if (pcdLoad()) { PCDV = 1; H->status(T(L"M_PCDON")); } else H->status(T(L"M_PCDNONE")); refresh(0); break;   /* (0.10.0a) 게임 좌표 ↔ 페이지 좌표 */
    case A_FLAT: setSmoothSel(-1); break; case A_SMOOTH: setSmoothSel(0); break; case A_SUB1: case A_SUB2: case A_SUB3: setSmoothSel(a - A_SUB1 + 1); break;
    case A_TOMESH: toSurface(); break; case A_PTADD: ptAdd(0); break; case A_PTDEL: ptAdd(1); break; case A_CURVE: curveAdd(0); PAN[P_PROP] = 1; break; case A_CVDEL: curveAdd(1); break;
    default: if (a >= A_SH0 && a <= A_SURF) { addKind(a); PAN[P_PROP] = 1; } break;
    }
    InvalidateRect(PREV, NULL, FALSE);
}
static void clickHit(int i, int x, int y) {
    Hit *h = &HT[i]; (void)x; (void)y;
    if (h->k == K_STRIP) { int p = h->a; int was = PAN[p]; if (p >= P_ADD && p <= P_VIEW) PAN[P_ADD] = PAN[P_CODE] = PAN[P_VIEW] = 0; PAN[p] = !was; InvalidateRect(PREV, NULL, FALSE); return; }
    if (h->k != K_ACT || h->a < A_ALL || (h->a >= A_SH0 && h->a < A_PTADD) || h->a == A_CURVE) { if (h->k != K_PANEL) PAN[P_ADD] = PAN[P_CODE] = 0; }   /* 만들기 · 코드 목록은 고르면 닫힘 (보기는 남음) */
    if (h->k == K_FULL) { if (DIM2 && !LAYERCAKE_ON) { H->status(T(L"M_2DFULL")); return; } setFull(!FULL); return; }
    if (h->k == K_TOOL && h->a == 4) { if (!LAYERCAKE_ON) setDim(!DIM2); return; }
    if (h->k == K_TOOL) { setTool(h->a); if (GTOOL == 3 && SELN >= 0 && SELN < NN && (isGroup(SELN) || !ND[SELN].body)) H->status(T(L"M_NOPIV")); InvalidateRect(PREV, NULL, FALSE); return; }
    if (h->k == K_ACT) { doAct(h->a); return; }
    if (h->k == K_KROW) { KSELP = KSELP == h->a ? -1 : h->a; InvalidateRect(PREV, NULL, FALSE); return; }
    if (h->k == K_AOBJ) { KSELO = h->a; KSELA = -1; KTIME = 0; InvalidateRect(PREV, NULL, FALSE); return; }
    if (h->k == K_ANIM) { KSELA = h->a; KTIME = 0; InvalidateRect(PREV, NULL, FALSE); return; }
    if (h->k == K_ANBTN) { if (h->a == 0) kAddKey(); else if (h->a == 1) kAddMove(); else if (h->a == 2) kDelSel(); else if (kNewAnim()) H->status(T(L"M_ANNEW")); InvalidateRect(PREV, NULL, FALSE); return; }
    if (h->k == K_MVBAR) { KAn *A = kCurA(); if (!A) return; KSELM = KSELM == h->a ? -1 : h->a; if (KSELM >= 0) { KTr *M = &A->tr[KSELM]; KTIME = fmax(kAnMs(A, M->p1), kAnMs(A, M->p2)); int i = kPartN(M->part); if (i >= 0) { SELN = i; GTOOL = M->ty == 1 ? 0 : M->ty == 3 ? 1 : M->ty == 2 ? 2 : 3; } } InvalidateRect(PREV, NULL, FALSE); return; }
    if (h->k == K_MVF) { KAn *A = kCurA(); if (!A || KSELM < 0 || KSELM >= A->nt) return; KTr *M = &A->tr[KSELM];
        if (h->a == 0) { const wchar_t *it[4] = {T(L"MV_POS"), T(L"MV_ROT"), T(L"MV_SCL"), T(L"MV_PIV")}; int r = popup(it, 4, M->ty - 1, &h->r); if (r >= 0 && r + 1 != M->ty) { M->ty = r + 1; kTrInit(A, M); } }
        else if (h->a == 1) { const wchar_t *it[35]; wchar_t vb[32][64]; it[0] = L"X"; it[1] = L"Y"; it[2] = L"Z"; int n = 3; for (int i = 0; i < NKVC && n < 35; i++) { MultiByteToWideChar(CP_UTF8, 0, KVC[i].id, -1, vb[i], 64); vb[i][63] = 0; it[n++] = vb[i]; }
            int cur = !_stricmp(M->axis, "X") ? 0 : !_stricmp(M->axis, "Y") ? 1 : !_stricmp(M->axis, "Z") ? 2 : -1; for (int i = 0; i < NKVC; i++) if (!strcmp(KVC[i].id, M->axis)) cur = 3 + i;
            int r = popup(it, n, cur, &h->r); if (r >= 0 && r != cur) { snprintf(M->axis, 64, "%s", r < 3 ? (r == 0 ? "X" : r == 1 ? "Y" : "Z") : KVC[r - 3].id); kTrInit(A, M); } }
        else if (h->a == 5) { const wchar_t *it[7] = {L"0", L"1", L"2", L"3", L"4", L"5", L"6"}; int r = popup(it, 7, M->ease, &h->r); if (r >= 0) M->ease = r; }
        else edStartMv(h->a);
        InvalidateRect(PREV, NULL, FALSE); return; }
    if (h->k == K_PLAY) { KPLAY = !KPLAY; KLAST = 0; if (KPLAY) SetTimer(PREV, 7, 16, NULL); else KillTimer(PREV, 7); InvalidateRect(PREV, NULL, FALSE); return; }
    if (h->k == K_STRIP && h->a == P_ANIM && !PAN[P_ANIM] && KPLAY) { KPLAY = 0; KillTimer(PREV, 7); }
    if (h->k == K_ROW) { SELN = h->a; FACE = 0; if (ONLY) fitView(); InvalidateRect(PREV, NULL, FALSE); return; }
    if (h->k == K_CHK) { ND[h->a].chk = !ND[h->a].chk; InvalidateRect(PREV, NULL, FALSE); return; }
    if (h->k == K_VAL) {
        int f = h->a;
        if (f == 21) { pickColor(); return; }
        if (f == 22) { const wchar_t *it[7]; wchar_t b[6][32]; it[0] = T(L"F_ALL"); for (int k = 1; k <= 6; k++) { _snwprintf(b[k - 1], 32, T(L"F_N"), k); b[k - 1][31] = 0; it[k] = b[k - 1]; } int r = popup(it, 7, FACE, &h->r); if (r >= 0) FACE = r; InvalidateRect(PREV, NULL, FALSE); return; }
        if (f == 25) { if (DIM2) { const wchar_t *it[2] = {T(L"B_NONE"), T(L"B_COL")}; int r = popup(it, 2, SELN >= 0 ? ND[SELN].body : 0, &h->r); if (r >= 0) setBody(r); return; }
            const wchar_t *it[3] = {T(L"B_NONE"), T(L"B_BOX"), T(L"B_BALL")}; int r = popup(it, 3, SELN >= 0 ? ND[SELN].body : 0, &h->r); if (r >= 0) setBody(r); return; }
        if (f == 27) { static const wchar_t *SMK[7] = {L"SM_DEF", L"E_FLAT", L"E_SMOOTH", L"E_SUB1", L"E_SUB2", L"E_SUB3", L"E_SUB4"}; const wchar_t *it[7]; for (int k = 0; k < 7; k++) it[k] = T(SMK[k]);
            if (SELN < 0 || SELN >= NN) return; int r = popup(it, 7, ND[SELN].smo, &h->r); if (r >= 0 && r != ND[SELN].smo) { snap(); ND[SELN].smo = r; refresh(0); } return; }
        if (f == 28) { if (SELN < 0 || SELN >= NN || !hasPts(&ND[SELN])) return; const wchar_t *it[32]; wchar_t b[32][8]; int nb = ND[SELN].nbl; for (int k = 0; k < nb; k++) { _snwprintf(b[k], 8, L"%d", k + 1); it[k] = b[k]; } int r = popup(it, nb, PTI, &h->r); if (r >= 0) PTI = r; InvalidateRect(PREV, NULL, FALSE); return; }
        if (f == 32 || f == 33) { layerStep(f == 33 ? 1 : -1); return; }
        if (f == 20 || f == 23 || f == 24 || f == 26 || f == 29 || f == 30 || f == 31) { edStart(f); return; }
    }
}
static void layerStep(int d) { if (!DIM2 || SELN < 0 || SELN >= NN || !is2k(ND[SELN].kind)) return; snap(); ND[SELN].layer += d; refresh(0); }   /* (0.10.0) 레이어 한 칸 위 · 아래 */
static void pickColorApply(COLORREF c) { wchar_t w[16]; _snwprintf(w, 16, L"#%02x%02x%02x", GetRValue(c), GetGValue(c), GetBValue(c)); applyField(23, w); }
/* ================= (0.9.9) Blender 처럼 단축키 =================
 *   G · R · S = 마우스로 바로 옮기기 · 돌리기 · 크기 (X · Y · Z = 축 · 숫자 = 값 · Ctrl = 눈금 · Shift = 세밀 · 클릭 / Enter = 확정 · 우클릭 / Esc = 취소)
 *   Shift+D 복제 · X / Delete 지우기 · A / Alt+A / Ctrl+I 체크 · Ctrl+J 묶기 · Alt+P 풀기 · H / Shift+H / Alt+H 숨기기 · Alt+G/R/S 되돌리기
 *   Shift+A 만들기 · N 속성 · T 노드 · W 손잡이 도구 · F2 이름 · Ctrl+Z / Ctrl+Shift+Z · 숫자판 1 3 7 (Ctrl = 반대) 9 2 4 6 8 · . 고른 것 · Home 전체 · + − · F1 표 */
static POINT MM0, MCS; static double MV0[15], MC[3], MACC, MLAST; static int MDRAG; static POINT MDP;
static void undo(void); static void redo(void);
static POINT curPt(void) { POINT p; GetCursorPos(&p); ScreenToClient(PREV, &p); RECT r; GetClientRect(PREV, &r); if (p.x < 0 || p.y < 0 || p.x > r.right || p.y > r.bottom) { p.x = r.right / 2; p.y = r.bottom / 2; } return p; }
static double angAt(int x, int y) { return atan2(-(double)(y - MCS.y), (double)(x - MCS.x)) * 180 / M_PI; }
static void modBegin(int kind) {   /* 시작 · 다른 G / R / S 로 바꿀 때도 (값은 처음으로) */
    if (MOD) applyVals(MV0, 0);
    POINT p = curPt(); MM0 = p; MOD = kind; MNUM[0] = 0; MACC = 0; MLAST = angAt(p.x, p.y);
}
static void modStart(int kind) {
    if (SELN < 0 || SELN >= NN || MOD) return; RECT r; GetClientRect(PREV, &r); camSet(r.right, r.bottom);
    MVON = 0; nodeVals(&ND[SELN], MV0); kMvEdit(MV0); MVON = 1; snap(); MOWN = 1;
    memcpy(MC, ND[SELN].p, sizeof MC); double z = 1; if (!proj(MC, &MCS, &z)) { MCS.x = r.right / 2; MCS.y = r.bottom / 2; z = DIST; } MZ = z > 1e-6 ? z : DIST;
    MAXS = -1; SetFocus(PREV); SetCapture(PREV); modBegin(kind); MACC = 0; MLAST = angAt(MM0.x, MM0.y); InvalidateRect(PREV, NULL, FALSE);
}
static int modNum(double *o) { if (!MNUM[0]) return 0; wchar_t *e; double d = wcstod(MNUM, &e); if (e == MNUM) return 0; *o = d; return 1; }
static void axisRot(const double *ax, double deg, double *R) {   /* 세계 축 둘레 (오른손) */
    double a = deg * M_PI / 180, c = cos(a), s_ = sin(a), t = 1 - c, x = ax[0], y = ax[1], z = ax[2];
    double M[9] = {t * x * x + c, t * x * y - s_ * z, t * x * z + s_ * y, t * x * y + s_ * z, t * y * y + c, t * y * z - s_ * x, t * x * z - s_ * y, t * y * z + s_ * x, t * z * z + c}; memcpy(R, M, sizeof M);
}
static void modApply(int x, int y) {
    if (!MOD || SELN < 0 || SELN >= NN) return; RECT r; GetClientRect(PREV, &r); camSet(r.right, r.bottom);
    int fine = GetKeyState(VK_SHIFT) < 0, snapv = GetKeyState(VK_CONTROL) < 0; double v[15], num; memcpy(v, MV0, sizeof v); int has = modNum(&num);
    if (MOD == 'G') {
        double w[3] = {0, 0, 0};
        if (has) w[MAXS < 0 ? 0 : MAXS] = num;
        else { double dx = x - MM0.x, dy = y - MM0.y, wpp = DIM2 ? 1 / fmax(K2, 1e-9) : MZ / CFOC; if (fine) { dx *= 0.1; dy *= 0.1; }
            if (MAXS < 0) for (int a = 0; a < 3; a++) w[a] = (dx * CR[a] - dy * CU[a]) * wpp;
            else { double L = wpp * 80, q[3]; memcpy(q, MC, sizeof q); q[MAXS] += L; POINT b; double z; if (proj(q, &b, &z)) { double ax = b.x - MCS.x, ay = b.y - MCS.y, l2 = ax * ax + ay * ay; if (l2 > 4) w[MAXS] = (dx * ax + dy * ay) / l2 * L; } } }
        double st = DIM2 ? 5 : 0.5;
        for (int a = 0; a < 3; a++) { if (MAXS >= 0 && a != MAXS) continue; v[a] = MV0[a] + w[a]; v[a] = snapv && !has ? round(v[a] / st) * st : round(v[a] * 1000) / 1000; }
    } else if (MOD == 'R') {
        double cur = angAt(x, y), d = cur - MLAST; while (d > 180) d -= 360; while (d < -180) d += 360; MACC += fine ? d * 0.1 : d; MLAST = cur;
        double deg = MACC, ax[3]; if (MAXS < 0) { for (int a = 0; a < 3; a++) ax[a] = -CF[a]; } else { ax[0] = ax[1] = ax[2] = 0; ax[MAXS] = 1; if (!has && -CF[MAXS] < 0) deg = -deg; }
        if (has) deg = num; else if (snapv) deg = round(deg / 5) * 5;
        double Rd[9], Ro[9]; axisRot(ax, deg, Rd); rotMat(MV0 + 3, Ro); mul3(Rd, Ro, Ro); matEuler(Ro, v + 3);
    } else {
        double d0 = hypot(MM0.x - MCS.x, MM0.y - MCS.y), d1 = hypot(x - MCS.x, y - MCS.y), f = d0 > 2 ? d1 / d0 : 1; if (fine) f = 1 + (f - 1) * 0.1;
        if (has) f = num; else if (snapv) f = round(f * 10) / 10;
        for (int a = 0; a < 3; a++) { if ((MAXS >= 0 && a != MAXS) || (DIM2 && a == 2 && MAXS < 0)) continue; double q = MV0[6 + a] * f; q = round(q * 1000) / 1000; if (fabs(q) < 0.001) q = q < 0 ? -0.001 : 0.001; v[6 + a] = q; }
    }
    applyVals(v, 0);
}
static void modEnd(int ok) {
    if (!MOD) return; MOD = 0; if (GetCapture() == PREV) ReleaseCapture();
    if (!ok) { applyVals(MV0, 0); if (MOWN) undoDrop(); }
    else if (SELN >= 0 && SELN < NN) { double v[15]; nodeVals(&ND[SELN], v); int same = 1; for (int a = 0; a < 9; a++) if (fabs(v[a] - MV0[a]) > 1e-9) same = 0; if (same && MOWN) undoDrop(); }
    MVON = 0; MNUM[0] = 0; refresh(1);
}
static void dupSel(void) {   /* Shift+D: 고른 것 (묶음이면 안의 것까지) 을 새 id 로 복제 → 바로 G */
    if (SELN < 0 || SELN >= NN) return; snap(); int n0 = NN, *map = malloc(sizeof(int) * NN); if (!map) return;
    for (int i = 0; i < n0; i++) map[i] = -1;
    for (int i = 0; i < n0; i++) if (i == SELN || under(i, SELN)) { Node c = ND[i]; Node *d = addNode(); *d = c; map[i] = NN - 1;
        char base[64]; snprintf(base, sizeof base, "%s", c.id); size_t L = strlen(base); while (L > 1 && isdigit((unsigned char)base[L - 1])) base[--L] = 0; uniqueId(base, d->id, sizeof d->id); d->chk = 0; d->hid = 0; }
    for (int i = 0; i < n0; i++) if (map[i] >= 0) { Node *d = &ND[map[i]]; d->par = i == SELN ? ND[SELN].par : map[ND[i].par]; }
    char nid[64]; snprintf(nid, sizeof nid, "%s", ND[map[SELN]].id); free(map);
    parentsFirst(); groupsCm(); SELN = findN(nid); refresh(1);
    { wchar_t w[80], m[200]; MultiByteToWideChar(CP_UTF8, 0, nid, -1, w, 80); w[79] = 0; _snwprintf(m, 200, T(L"M_DUP"), w); m[199] = 0; H->status(m); }
    modStart('G'); if (MOD) { undoDrop(); MOWN = 0; }   /* 복제 + 옮기기 = 되돌리기 한 번 (취소해도 복제는 남음 · Blender 와 같음) */
}
static void setView(double yaw, double pit) { if (DIM2) return; YAW = yaw; PIT = pit; InvalidateRect(PREV, NULL, FALSE); }
static void frameSel(int sel) { int o = ONLY; ONLY = sel && SELN >= 0; fitView(); ONLY = o; InvalidateRect(PREV, NULL, FALSE); }
static int bKeyM(WPARAM k, int ctl, int sh, int alt) {   /* 1 = 썼음 */
    if (MOD) {   /* 바로 바꾸는 중: 다른 키는 먹음 */
        size_t L = wcslen(MNUM); POINT p = curPt();
        if (k == VK_ESCAPE) { modEnd(0); return 1; }
        if (k == VK_RETURN || k == VK_SPACE) { modEnd(1); return 1; }
        if (k == 'X' || k == 'Y' || k == 'Z') { int a = (int)(k - 'X'); MAXS = MAXS == a ? -1 : a; modApply(p.x, p.y); InvalidateRect(PREV, NULL, FALSE); return 1; }
        if (k == 'G' || k == 'R' || k == 'S') { modBegin((int)k); modApply(p.x, p.y); InvalidateRect(PREV, NULL, FALSE); return 1; }
        wchar_t c = 0; if (k >= '0' && k <= '9' && !sh) c = (wchar_t)k; else if (k >= VK_NUMPAD0 && k <= VK_NUMPAD9) c = (wchar_t)('0' + k - VK_NUMPAD0); else if (k == VK_DECIMAL || k == VK_OEM_PERIOD) c = L'.';
        if (c && L < 20) { MNUM[L] = c; MNUM[L + 1] = 0; }
        else if (k == VK_OEM_MINUS || k == VK_SUBTRACT) { if (MNUM[0] == L'-') memmove(MNUM, MNUM + 1, L * sizeof(wchar_t)); else if (L < 20) { memmove(MNUM + 1, MNUM, (L + 1) * sizeof(wchar_t)); MNUM[0] = L'-'; } }
        else if (k == VK_BACK && L) MNUM[L - 1] = 0;
        modApply(p.x, p.y); InvalidateRect(PREV, NULL, FALSE); return 1;
    }
    if (k == VK_F1) { KHELP = !KHELP; InvalidateRect(PREV, NULL, FALSE); return 1; }
    if (DIM2 && !ctl && !alt && (k == VK_OEM_4 || k == VK_OEM_6) && SELN >= 0 && SELN < NN && is2k(ND[SELN].kind)) { layerStep(k == VK_OEM_6 ? 1 : -1); return 1; }   /* (0.10.0) [ = 레이어 내림 · ] = 올림 (2D) */
    if (k == VK_ESCAPE) { if (KHELP || PAN[P_ADD]) { KHELP = 0; PAN[P_ADD] = 0; InvalidateRect(PREV, NULL, FALSE); return 1; } return 0; }
    if (ctl && !alt) {
        if (k == 'Z' && sh) { redo(); return 1; } if (k == 'Y') { redo(); return 1; }
        if (k == 'J' || k == 'G') { groupChecked(); return 1; }
        if (k == 'I') { for (int i = 0; i < NN; i++) ND[i].chk = !ND[i].chk; InvalidateRect(PREV, NULL, FALSE); return 1; }
        if (!DIM2 && (k == VK_NUMPAD1 || k == '1')) { setView(M_PI, 0); return 1; } if (!DIM2 && (k == VK_NUMPAD3 || k == '3')) { setView(-M_PI / 2, 0); return 1; } if (!DIM2 && (k == VK_NUMPAD7 || k == '7')) { setView(0, -(M_PI / 2 - 1e-4)); return 1; }
        return 0;
    }
    if (alt) {
        if (k == 'G' || k == 'R' || k == 'S') { if (SELN < 0 || SELN >= NN) return 1; double v[15]; nodeVals(&ND[SELN], v); int o = k == 'G' ? 0 : k == 'R' ? 3 : 6; for (int a = 0; a < 3; a++) v[o + a] = k == 'S' ? 1 : 0; applyVals(v, 1); return 1; }
        if (k == 'A') { for (int i = 0; i < NN; i++) ND[i].chk = 0; InvalidateRect(PREV, NULL, FALSE); return 1; }
        if (k == 'H') { int any = 0; for (int i = 0; i < NN; i++) any |= ND[i].hid; if (any) { snap(); for (int i = 0; i < NN; i++) ND[i].hid = 0; refresh(1); } return 1; }
        if (k == 'P') { ungroupSel(); return 1; }
        return k != VK_MENU && k != VK_F4;   /* Alt 다른 글자는 Dev. 메뉴로 넘기지 않음 (F4 = 창 닫기는 넘김) */
    }
    if (sh) {
        if (k == 'D') { dupSel(); return 1; }
        if (k == 'A') { PAN[P_ADD] = !PAN[P_ADD]; PAN[P_CODE] = PAN[P_VIEW] = 0; InvalidateRect(PREV, NULL, FALSE); return 1; }
        if (k == 'H') { if (SELN < 0 || SELN >= NN) return 1; snap(); for (int i = 0; i < NN; i++) ND[i].hid = !(i == SELN || under(i, SELN) || under(SELN, i)) && (ND[i].par < 0 || ND[i].par == SELN || under(SELN, ND[i].par)); refresh(1); return 1; }
        return 0;
    }
    switch (k) {
    case 'G': case 'R': case 'S': modStart((int)k); return 1;
    case 'X': case VK_DELETE: delSel(); return 1;
    case 'A': for (int i = 0; i < NN; i++) ND[i].chk = 1; InvalidateRect(PREV, NULL, FALSE); return 1;
    case 'H': if (SELN >= 0 && SELN < NN) { snap(); ND[SELN].hid = 1; refresh(1); } return 1;
    case 'N': PAN[P_PROP] = !PAN[P_PROP]; InvalidateRect(PREV, NULL, FALSE); return 1;
    case 'T': PAN[P_TREE] = !PAN[P_TREE]; InvalidateRect(PREV, NULL, FALSE); return 1;
    case 'W': setTool(GTOOL == 0 ? 2 : GTOOL == 2 ? 1 : 0); InvalidateRect(PREV, NULL, FALSE); return 1;
    case VK_F2: if (SELN >= 0 && SELN < NN) { PAN[P_PROP] = 1; InvalidateRect(PREV, NULL, FALSE); UpdateWindow(PREV); edStart(20); } return 1;
    case VK_HOME: frameSel(0); return 1;
    case VK_DECIMAL: case VK_OEM_PERIOD: frameSel(1); return 1;
    case VK_ADD: case VK_OEM_PLUS: DIST *= 0.88; if (DIST < RAD * 0.05) DIST = RAD * 0.05; InvalidateRect(PREV, NULL, FALSE); return 1;
    case VK_SUBTRACT: case VK_OEM_MINUS: DIST /= 0.88; InvalidateRect(PREV, NULL, FALSE); return 1;
    }
    if (DIM2) return 0;
    switch (k) {   /* 시점 (숫자판 · 숫자판이 없으면 위 줄 숫자) */
    case VK_NUMPAD1: case '1': setView(0, 0); return 1;
    case VK_NUMPAD3: case '3': setView(M_PI / 2, 0); return 1;
    case VK_NUMPAD7: case '7': setView(0, M_PI / 2 - 1e-4); return 1;
    case VK_NUMPAD9: case '9': setView(YAW + M_PI, -PIT); return 1;
    case VK_NUMPAD4: case '4': setView(YAW + M_PI / 12, PIT); return 1;
    case VK_NUMPAD6: case '6': setView(YAW - M_PI / 12, PIT); return 1;
    case VK_NUMPAD8: case '8': setView(YAW, fmin(PIT + M_PI / 12, M_PI / 2 - 1e-4)); return 1;
    case VK_NUMPAD2: case '2': setView(YAW, fmax(PIT - M_PI / 12, -(M_PI / 2 - 1e-4))); return 1;
    }
    return 0;
}
static int bKey(WPARAM k) { return bKeyM(k, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0, GetKeyState(VK_MENU) < 0); }
static POINT DRAG, DOWN; static int DRAGGING;
static LRESULT CALLBACK PrevProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC w = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); HDC dc = CreateCompatibleDC(w); HBITMAP bm = CreateCompatibleBitmap(w, r.right, r.bottom); HGDIOBJ ob = SelectObject(dc, bm);
        paintPrev(h, dc); BitBlt(w, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_TIMER: if (wp == 7) kTick(); return 0;
    case WM_CTLCOLOREDIT: { static HBRUSH b; static COLORREF bc = 1; COLORREF c = H->color(JDH_C_PANEL2); if (!b || bc != c) { if (b) DeleteObject(b); b = CreateSolidBrush(c); bc = c; } SetTextColor((HDC)wp, H->color(JDH_C_TEXT)); SetBkColor((HDC)wp, c); return (LRESULT)b; }
    case WM_APP + 1: edStart((int)wp); return 0;
    case WM_LBUTTONDOWN: { int x = (short)LOWORD(lp), y = (short)HIWORD(lp); if (MOD) { modEnd(1); return 0; } if (EDF >= 0) edEnd(1); SetFocus(h);
        int i = hitAt(x, y);
        if (i >= 0 && HT[i].k == K_VAL && HT[i].a < 15) { SCRUB = HT[i].a; SCRMOVED = 0; SCRP.x = x; SCRP.y = y; double v[15]; nodeVals(&ND[SELN], v); SCRV0 = v[SCRUB]; MVON = 0; kMvEdit(v); MVON = 1; SetCapture(h); return 0; }   /* 값 끌기 · 그냥 놓으면 입력 */
        if (i >= 0 && HT[i].k == K_TL) { KSCRUB = 1; kScrub(x); SetCapture(h); return 0; }
        if (i >= 0 && HT[i].k == K_KEY && kCurA() && HT[i].a < kCurA()->np) { KDRAGK = HT[i].a; KDMOV = 0; KDX0 = x; KDMS0 = kCurA()->pms[KDRAGK]; SetCapture(h); return 0; }   /* 키프레임: 끌기 = 시각 · 누르기 = 고르기 */
        if (i >= 0 && HT[i].k == K_MVF && HT[i].a >= 2 && HT[i].a <= 4 && kCurA() && KSELM >= 0 && KSELM < kCurA()->nt) { MSCR = HT[i].a; MSMOV = 0; MSX0 = x; MSV0 = kMvGet(&kCurA()->tr[KSELM], MSCR); SetCapture(h); return 0; }   /* 타임라인 끌기 = 그 시각 자세 */
        if (i >= 0) { clickHit(i, x, y); return 0; }
        { int k = gzHit(x, y); if (k >= 0) { gzStart(k, x, y); SetCapture(h); InvalidateRect(h, NULL, FALSE); return 0; } }   /* 손잡이 끌기 */
        if (PAN[P_ADD] || PAN[P_CODE] || PAN[P_VIEW]) { PAN[P_ADD] = PAN[P_CODE] = PAN[P_VIEW] = 0; InvalidateRect(h, NULL, FALSE); }
        SetCapture(h); DRAGGING = 1; DRAG.x = DOWN.x = x; DRAG.y = DOWN.y = y; return 0; }
    case WM_MOUSEMOVE: { int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (MOD) { modApply(x, y); return 0; }
        if (MDRAG) { int dx = x - MDP.x, dy = y - MDP.y; MDP.x = x; MDP.y = y; RECT rc; GetClientRect(h, &rc); camSet(rc.right, rc.bottom);
            if (MDRAG == 1) { YAW -= dx * 0.01; PIT += dy * 0.01; if (PIT > 1.5) PIT = 1.5; if (PIT < -1.5) PIT = -1.5; }
            else if (MDRAG == 2) { double wpp = DIM2 ? 1 / fmax(K2, 1e-9) : DIST / CFOC; for (int a = 0; a < 3; a++) CEN[a] -= (dx * CR[a] - dy * CU[a]) * wpp; }
            else { DIST *= pow(1.01, dy); if (DIST < RAD * 0.05) DIST = RAD * 0.05; }
            InvalidateRect(h, NULL, FALSE); return 0; }
        if (SCRUB >= 0) { int dx = x - SCRP.x; if (!SCRMOVED && abs(dx) < S(3)) return 0; if (!SCRMOVED) { snap(); SCRMOVED = 1; }
            double step = SCRUB < 3 ? 0.02 * fmax(RAD, 0.5) : SCRUB < 6 ? 1 : 0.01; if (GetKeyState(VK_SHIFT) < 0) step *= 0.1;
            double v[15]; nodeVals(&ND[SELN], v); v[SCRUB] = SCRV0 + dx * step; if (SCRUB >= 3 && SCRUB < 6) v[SCRUB] = round(v[SCRUB]); else v[SCRUB] = round(v[SCRUB] * 1000) / 1000;
            applyVals(v, 0); return 0; }
        if (GDRAG >= 0) { gzMove(x, y); return 0; }
        if (KSCRUB) { kScrub(x); return 0; }
        if (KDRAGK >= 0) { KAn *A = kCurA(); if (!A || KDRAGK >= A->np) return 0; int dx = x - KDX0; if (!KDMOV && abs(dx) < S(3)) return 0; KDMOV = 1;
            double ms = KDMS0 + (double)dx / fmax(1, KTX1 - KTX0) * kSpan(A); ms = fmax(0, round(ms / 10) * 10); A->pms[KDRAGK] = ms; KTIME = ms; InvalidateRect(h, NULL, FALSE); return 0; }
        if (MSCR >= 0) { KAn *A = kCurA(); if (!A || KSELM < 0 || KSELM >= A->nt) return 0; int dx = x - MSX0; if (!MSMOV && abs(dx) < S(3)) return 0; MSMOV = 1; KTr *M = &A->tr[KSELM];
            double step = M->ty == 2 ? 1 : M->ty == 3 ? 0.01 : 0.02 * fmax(RAD, 0.5); if (GetKeyState(VK_SHIFT) < 0) step *= 0.1; kMvSet(M, MSCR, MSV0 + dx * step); InvalidateRect(h, NULL, FALSE); return 0; }
        if (DRAGGING && DIM2) { CEN[0] -= (x - DRAG.x) / K2; CEN[1] += (y - DRAG.y) / K2; DRAG.x = x; DRAG.y = y; InvalidateRect(h, NULL, FALSE); return 0; }   /* 2D: 끌기 = 화면 옮기기 */
        if (DRAGGING) { YAW -= (x - DRAG.x) * 0.01; PIT += (y - DRAG.y) * 0.01; if (PIT > 1.5) PIT = 1.5; if (PIT < -1.5) PIT = -1.5; DRAG.x = x; DRAG.y = y; InvalidateRect(h, NULL, FALSE); return 0; }
        { int i = hitAt(x, y); if (i != HOV) { HOV = i; InvalidateRect(h, NULL, FALSE); TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t); } }
        SetCursor(LoadCursor(NULL, HOV >= 0 && HT[HOV].k == K_VAL && HT[HOV].a < 15 ? IDC_SIZEWE : HOV < 0 && gzHit(x, y) >= 0 ? IDC_HAND : IDC_ARROW)); return 0; }
    case WM_MOUSELEAVE: if (HOV >= 0) { HOV = -1; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_LBUTTONUP: { int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (SCRUB >= 0) { int f = SCRUB; SCRUB = -1; MVON = 0; ReleaseCapture(); if (!SCRMOVED) edStart(f); InvalidateRect(h, NULL, FALSE); return 0; }
        if (GDRAG >= 0) { GDRAG = -1; MVON = 0; ReleaseCapture(); InvalidateRect(h, NULL, FALSE); return 0; }
        if (KSCRUB) { KSCRUB = 0; ReleaseCapture(); return 0; }
        if (KDRAGK >= 0) { int k = KDRAGK; KDRAGK = -1; ReleaseCapture(); KAn *A = kCurA(); if (!KDMOV && A && k < A->np) { if (KSK[0] == k) KSK[0] = -1; else if (KSK[1] == k) { KSK[1] = KSK[0]; KSK[0] = -1; } else { KSK[0] = KSK[1]; KSK[1] = k; } KSELM = -1; KTIME = A->pms[k]; } InvalidateRect(h, NULL, FALSE); return 0; }
        if (MSCR >= 0) { int f = MSCR; MSCR = -1; ReleaseCapture(); if (!MSMOV) edStartMv(f); InvalidateRect(h, NULL, FALSE); return 0; }
        int click = DRAGGING && abs(x - DOWN.x) + abs(y - DOWN.y) < S(4); DRAGGING = 0; ReleaseCapture();
        if (click && NN) { int t = hitTri(x, y); if (t >= 0) { int hit = TB[t].node, i;
                if (SELN >= 0 && SELN < NN && SELN != hit && under(hit, SELN)) { i = hit; while (ND[i].par != SELN) i = ND[i].par; }   /* 고른 묶음 안을 또 누르면 한 겹 안으로 */
                else if (SELN == hit) i = hit;
                else { i = hit; while (ND[i].par >= 0) i = ND[i].par; }   /* 처음 누르면 가장 바깥 묶음 */
                if (i == hit && !strcmp(ND[hit].kind, "cube")) FACE = TB[t].face + 1; else FACE = 0;
                selectNode(i); { int pos = i; tOrdBuild(); for (int q = 0; q < NTORD; q++) if (TORD[q] == i) pos = q; if (pos < TSCR) TSCR = pos; } } }
        return 0; }
    case WM_MOUSEWHEEL: { POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)}; ScreenToClient(h, &p); int i = hitAt(p.x, p.y);
        if (i >= 0 && HT[i].k != K_PANEL && (HT[i].k == K_TREEP || HT[i].k == K_ROW || HT[i].k == K_CHK)) { TSCR -= GET_WHEEL_DELTA_WPARAM(wp) / 120 * 2; InvalidateRect(h, NULL, FALSE); return 0; }
        DIST *= pow(0.88, GET_WHEEL_DELTA_WPARAM(wp) / 120.0); if (DIST < RAD * 0.3) DIST = RAD * 0.3; InvalidateRect(h, NULL, FALSE); return 0; }
    case WM_LBUTTONDBLCLK: { int x = (short)LOWORD(lp), y = (short)HIWORD(lp); if (hitAt(x, y) >= 0) { SendMessageW(h, WM_LBUTTONDOWN, wp, lp); return 0; } YAW = 0.6; PIT = 0.45; fitView(); InvalidateRect(h, NULL, FALSE); return 0; }
    case WM_DROPFILES: dropFile((HDROP)wp); return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: if (bKey(wp)) return 0; if (m == WM_KEYDOWN && wp == VK_DELETE) { delSel(); return 0; } break;
    case WM_RBUTTONDOWN: if (MOD) { modEnd(0); return 0; } break;
    case WM_MBUTTONDOWN: { if (MOD) return 0; SetFocus(h); MDRAG = DIM2 ? 2 : GetKeyState(VK_SHIFT) < 0 ? 2 : GetKeyState(VK_CONTROL) < 0 ? 3 : 1; MDP.x = (short)LOWORD(lp); MDP.y = (short)HIWORD(lp); SetCapture(h); return 0; }   /* (0.9.9) 가운데 끌기 = 돌려 보기 · Shift = 옮겨 보기 · Ctrl = 가까이 / 멀리 */
    case WM_MBUTTONUP: if (MDRAG) { MDRAG = 0; ReleaseCapture(); } return 0;
    case WM_CAPTURECHANGED: if (MOD && (HWND)lp != h) modEnd(1); MDRAG = 0; break;
    }
    return DefWindowProcW(h, m, wp, lp);
}
static void layout(void) { RECT r; GetClientRect(SIDE, &r); MoveWindow(VW, 0, 0, r.right, r.bottom, TRUE); MoveWindow(PREV, 0, 0, r.right, r.bottom, TRUE); }
static LRESULT CALLBACK ViewProc(HWND h, UINT m, WPARAM wp, LPARAM lp) { if (m == WM_ERASEBKGND) return 1; return DefWindowProcW(h, m, wp, lp); }

static LRESULT CALLBACK SideProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    LRESULT r = CallWindowProcW(OLDSIDE, h, m, wp, lp);
    if (m == WM_SIZE && VW) layout();
    return r;
}
static void toggle(void *ud) { (void)ud; if (H->sideOn) H->sideOn(SIDE, !H->sideShown(SIDE)); }
static void undo(void) { if (!NU) return; snapTo(REDO, &NR); NU--; NN = UNDO[NU].nn; if (NN > CAPN) { CAPN = NN; ND = realloc(ND, sizeof(Node) * CAPN); } memcpy(ND, UNDO[NU].n, sizeof(Node) * NN); free(UNDO[NU].n); if (SELN >= NN) SELN = NN - 1; refresh(1); }
static void redo(void) { if (!NR) return; snapTo(UNDO, &NU); NR--; NN = REDO[NR].nn; if (NN > CAPN) { CAPN = NN; ND = realloc(ND, sizeof(Node) * CAPN); } memcpy(ND, REDO[NR].n, sizeof(Node) * NN); free(REDO[NR].n); if (SELN >= NN) SELN = NN - 1; refresh(1); }
static int onKey(UINT m, WPARAM wp, LPARAM lp, HWND to, void *ud) {   /* Ctrl+Z · Ctrl+C · Ctrl+V (이 사이드바 안에서만) */
    (void)lp; (void)ud; if ((m != WM_KEYDOWN && m != WM_SYSKEYDOWN) || !to || !VW || (to != VW && !IsChild(VW, to))) return 0;
    int ctl = GetKeyState(VK_CONTROL) < 0, edit = 0; { wchar_t cls[16]; GetClassNameW(to, cls, 16); edit = !_wcsicmp(cls, L"Edit"); }
    if (!edit && bKey(wp)) return 1;   /* (0.9.9) Blender 처럼 */
    if (m != WM_KEYDOWN) return 0;
    if (wp == 'Z' && ctl && GetKeyState(VK_SHIFT) >= 0) { if (edit && SendMessageW(to, EM_CANUNDO, 0, 0)) return 0; undo(); return 1; }
    if (wp == 'C' && ctl && !edit) { doCopy(); return 1; }
    if (wp == 'V' && ctl && !edit) { doPaste(); return 1; }
    if (wp == VK_DELETE && !edit) { delSel(); return 1; }
    return 0;
}

/* ---- Emulator 가 부름 (GetProcAddress) — 글 = 실행기 「model id」 의 답 (UTF-8 · 첫 줄 ok) · from = 보일 이름 ---- */
JDH_PLUGIN int modellist_open(const char *text, const wchar_t *from) {
    if (H && DIM2) setDim(0);   /* Emulator 가 넘기는 것은 3D 모델 */
    if (!H || !text) return 0;
    if (strncmp(text, "ok", 2)) return 0;
    _snwprintf(SRC, 200, T(L"FROM"), from ? from : L""); SRC[199] = 0;
    int n = loadText(text); if (H->sideOn) H->sideOn(SIDE, 1); layout(); InvalidateRect(VW, NULL, TRUE);
    if (n) selectNode(0);
    wchar_t lg[300]; _snwprintf(lg, 300, T(L"LOG_OPEN"), SRC, n); lg[299] = 0; H->log(lg);
    return n;
}
/* 다른 플러그인 · 시험: 코드 글 (UTF-8) → 노드 (지금 것을 바꿈) · 지금 노드 → 코드 (full 1 = 파일 꼴 · 돌려준 글은 modellist_free) */
JDH_PLUGIN int modellist_code_in(const char *code) { if (!H || !code) return 0; dimFor(code); snap(); NN = 0; SELN = -1; int g = parseCode(code); afterParse(g, L"code"); return g; }
JDH_PLUGIN char *modellist_code_out(int full) { Buf b = {0}; emitAll(&b, full, NULL); return b.s; }
JDH_PLUGIN void modellist_free(void *p) { free(p); }
JDH_PLUGIN int modellist_kef(int kef, int anim, const char *animId, int ms) {   /* (0.9.8 KefRame) 「키프레임」 칸 · 애니메이팅 칸 켜기 · 고를 애니메이션 · 시각 — 시험 · 다른 플러그인 · 돌려줌 = 키프레임 수 */
    if (!H) return 0; PAN[P_KEF] = kef != 0; PAN[P_ANIM] = anim != 0;
    if (animId) for (int i = 0; i < NKAN; i++) if (!strcmp(KAN_[i].id, animId)) { KSELA = i; const char *own[16]; int no = 0; for (int j = 0; j < NKAN; j++) { int f = 0; for (int q = 0; q < no; q++) if (!strcmp(own[q], KAN_[j].owner)) f = 1; if (!f && no < 16) own[no++] = KAN_[j].owner; } for (int q = 0; q < no; q++) if (!strcmp(own[q], KAN_[i].owner)) KSELO = q; }
    if (ms >= 0) KTIME = ms; if (PREV) InvalidateRect(PREV, NULL, FALSE);
    int n = 0; for (int i = 0; i < NKPT; i++) n += KPT[i].kf; return n;
}
JDH_PLUGIN int modellist_set(const char *id, int f, double v) {   /* (0.9.8) 노드 하나의 칸 (0~2 위치 · 3~5 돌림 · 6~8 크기) 을 바꿈 — 뼈 자식이 따라오는지 시험 · 돌려줌 = 노드 번호 */
    if (!H || !id) return -1; int i = findN(id); if (i < 0 || f < 0 || f > 8) return -1; selectNode(i); double w[15]; nodeVals(&ND[i], w); w[f] = v; applyVals(w, 1); return i;
}
JDH_PLUGIN int modellist_anim(int op, const char *id, double v) {   /* (0.9.8) 아래 칸 편집을 손 대신 — 0 새 애니메이션 (id 고름) · 1 키프레임 (v ms) · 2 키프레임 v 누르기 · 3 무브먼트 (도구 v · id 부품) · 4 무브먼트 v 고르기 · 5 시각 v · 10+f 고른 무브먼트 칸 f = v — 시험 */
    if (!H) return -1; PAN[P_ANIM] = 1; if (id) { int i = findN(id); if (i >= 0) selectNode(i); }
    KAn *A = kCurA(); int r = 0;
    if (op == 0) r = kNewAnim() ? NKAN : -1;
    else if (op == 1) { KTIME = v; kAddKey(); A = kCurA(); r = A ? A->np : -1; }
    else if (op == 2 && A && v >= 0 && v < A->np) { int k = (int)v; if (KSK[0] == k) KSK[0] = -1; else if (KSK[1] == k) { KSK[1] = KSK[0]; KSK[0] = -1; } else { KSK[0] = KSK[1]; KSK[1] = k; } KSELM = -1; KTIME = A->pms[k]; r = k; }
    else if (op == 3) { GTOOL = (int)v; kAddMove(); A = kCurA(); r = A ? A->nt : -1; }
    else if (op == 4 && A && v >= 0 && v < A->nt) { KSELM = (int)v; r = KSELM; }
    else if (op == 5) KTIME = v;
    else if (op >= 10 && A && KSELM >= 0 && KSELM < A->nt) { kMvSet(&A->tr[KSELM], op - 10, v); r = 1; }
    if (PREV) InvalidateRect(PREV, NULL, FALSE); return r;
}
JDH_PLUGIN int modellist_key(int vk, int mods) { if (!H || !PREV) return 0; int r = bKeyM((WPARAM)vk, mods & 1, (mods >> 1) & 1, (mods >> 2) & 1); InvalidateRect(PREV, NULL, FALSE); return r; }   /* (0.9.9) 단축키를 손 대신 (mods 1 = Ctrl · 2 = Shift · 4 = Alt) — 시험 */
JDH_PLUGIN double modellist_val(const char *id, int f) { if (!H || !id) return -1e300; int i = findN(id); if (i < 0 || f < 0 || f > 14) return -1e300; double v[15]; nodeVals(&ND[i], v); return v[f]; }   /* (0.9.9) 노드 칸 값 · 없으면 -1e300 — 시험 */
JDH_PLUGIN int modellist_count(void) { int n = 0; for (int i = 0; i < NN; i++) n += !ND[i].hid; return H ? n * 1000 + NN : 0; }   /* (0.9.9) 보이는 수 × 1000 + 모든 수 — 시험 */
JDH_PLUGIN int modellist_menu(int on) { if (!H) return 0; PAN[P_ADD] = on != 0; PAN[P_CODE] = PAN[P_VIEW] = 0; if (PREV) InvalidateRect(PREV, NULL, FALSE); return PAN[P_ADD]; }   /* (0.9.8) 만들기 목록 열기 — 시험 */
JDH_PLUGIN int modellist_dim(int two) { if (!H) return 0; setDim(two); return DIM2; }   /* 2D (1) · 3D (0) — 시험 · 다른 플러그인 */
JDH_PLUGIN int modellist_only(int on) { if (!H) return 0; ONLY = on != 0; fitView(); if (PREV) InvalidateRect(PREV, NULL, FALSE); if (VW) InvalidateRect(VW, NULL, FALSE); return ONLY; }   /* (0.9.7a) 「이것만」 (Emulator 오브젝트 창 · 오버레이가 부름) */
JDH_PLUGIN int modellist_tool(int t, const char *sel) {   /* 도구 (0 위치 · 1 크기 · 2 방향 · 3 피벗) · 고를 id (NULL = 그대로) — 시험 · 다른 플러그인 */
    if (t >= 0 && t < 4) GTOOL = t; if (sel) { int i = findN(sel); if (i >= 0) { SELN = i; FACE = 0; } } if (PREV) InvalidateRect(PREV, NULL, FALSE); return SELN; }


static void onEvent(int ev, const wchar_t *arg, void *ud) { (void)arg; (void)ud; if (ev == JDH_EV_THEME && PREV) InvalidateRect(PREV, NULL, FALSE); }
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (h->api < 2 || !h->side) { if (h->log) h->log(L"[" PL_NAME L"] 이 Dev. 에는 오른쪽 사이드바가 없습니다 (0.9.3c 부터)"); return 0; }
    H = h;
    { HDC d = GetDC(NULL); DPI = GetDeviceCaps(d, LOGPIXELSY); ReleaseDC(NULL, d); if (DPI < 96) DPI = 96; }
    FN = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FB = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FS = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FI = CreateFontW(-S(16), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI Symbol");
    SIDE = h->side(PL_NAME, PL_ICON); if (!SIDE) return 0;
    if (LAYERCAKE_ON) { DIM2 = 1; fitView(); }   /* LayerCake = 늘 2D (전체화면은 고를 수 있음) */
    HINSTANCE hi = GetModuleHandleW(NULL);
    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = ViewProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = PL_CLS(L"View"); RegisterClassExW(&wc);
    wc.lpfnWndProc = PrevProc; wc.lpszClassName = PL_CLS(L"Prev"); wc.style = CS_DBLCLKS; wc.hCursor = NULL; RegisterClassExW(&wc);
    VW = CreateWindowExW(0, PL_CLS(L"View"), L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 10, 10, SIDE, NULL, hi, NULL);
    PREV = CreateWindowExW(WS_EX_ACCEPTFILES, PL_CLS(L"Prev"), L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 10, 10, VW, NULL, hi, NULL);
    EDC = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, PREV, NULL, hi, NULL); SendMessageW(EDC, WM_SETFONT, (WPARAM)FS, FALSE);
    OLDEDC = (WNDPROC)SetWindowLongPtrW(EDC, GWLP_WNDPROC, (LONG_PTR)EdcProc);
    OLDSIDE = (WNDPROC)SetWindowLongPtrW(SIDE, GWLP_WNDPROC, (LONG_PTR)SideProc);
    layout();
    h->command(T(L"MENU"), PL_KEY, toggle, NULL);
    h->on(onEvent, NULL);
    if (h->key) h->key(onKey, NULL);
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) { for (int k = 0; k < NU; k++) free(UNDO[k].n); free(ND); free(TB); DeleteObject(FN); DeleteObject(FB); DeleteObject(FS); DeleteObject(FI); }
