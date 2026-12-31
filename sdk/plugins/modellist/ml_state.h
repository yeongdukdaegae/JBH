/* ml_state.h — 상태 · 노드 · 화면 글자
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include "jdh_plugin.h"
#include "jdh_port.h"
#include <wchar.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "../../../runtime/src/shapes.h" /* 부드러운 모델링 — 실행기와 같은 코드로 미리 보기 */
#include "jdh_gdi.h" /* GDI 그리기 → cv* (이 뒤의 FillRect · DrawTextW … 는 jg*) */

/* LayerCake = 같은 소스를 -DLAYERCAKE 로 만든 2D 전용 판 (DisPlayer · colliders · 레이어) — 따로 설치 (ModelList 의
 * 2D 모드는 그대로) */
#ifdef LAYERCAKE
#define PL_ID L"layercake"
#define PL_NAME L"LayerCake"
#define PL_NAMEU "LayerCake"
#define PL_IDU "layercake"
#define PL_ICONU "\xE2\x96\xA4"
#define PL_KEYU "Ctrl+Shift+L"
#define PL_CLS(x) L"JBLayerCake" x
#define LAYERCAKE_ON 1
#else
#define PL_ID L"modellist"
#define PL_NAME L"ModelList"
#define PL_NAMEU "ModelList"
#define PL_IDU "modellist"
#define PL_ICONU "\xE2\x97\x86"
#define PL_KEYU "Ctrl+Shift+M"
#define PL_CLS(x) L"JBModelList" x
#define LAYERCAKE_ON 0
#endif
static const JdhHost *H;

static const wchar_t *T(const wchar_t *key) { return jdhTr(H, PL_ID, key, key); }

/* SIDE = 사이드바 cv 번호 · PREV = 그 창 (jgWin · GetClientRect · InvalidateRect 가 씀) */
static int SIDE;
static HWND PREV;
#define VW PREV
static HFONT FN, FB;
static int DPI = 96, LASTX, LASTY; /* 마지막 마우스 자리 (단축키 G · R · S) */

static int S(int v) { return MulDiv(v, DPI, 96); }

/* ---- 모델 (세계 좌표 · 실행기의 값 그대로) ---- */
#define MV 160
#define MF 160

typedef struct {
    /* rest = 탄성계수 (setBox · setBall 넷째) · nograv = 다섯째가 false */
    char id[64], kind[48], color[8];
    int par, body, sides, nograv, chk;
    double rest;
    double p[3], r[3], s[3], bs[3], brad, bo[3], cm[3];
    char fcol[6][8], tex[6][200];
    /* 다각형 (setMesh) · 면 번호는 0 부터 · 넷째 -1 = 삼각형 · fk = 면의 꼭짓점 수 (setSurface · 0 = setMesh 규칙) */
    int nv, nf;
    float v[MV][3];
    short f[MF][8];
    unsigned char fk[MF];
    /* shp = setShape 도형 · prm = 값 (npr 개) · smo = setSmooth + 2 (0 = 부르지 않음) · bl = 메타볼 [x y z r] ·
     * 회전체 [반지름 높이] (nbl 개) · res = 촘촘함 · 둘레 칸 · cv = 면 곡선 [면 높이 이징] (setFaceCurve · ncv 개 ·
     * 차례대로) */
    int hid;
    char shp[16];
    double prm[4];
    int npr, smo, nbl, res, ncv;
    float bl[32][4], cv[8][3];
    int layer; /* 2D 레이어 (dis.setObjLayer · 클수록 위) */
} Node;

static Node *ND;
static int NN, CAPN, SELN = -1, ONLY, COLV, FULL, FACE; /* FACE = 색 칸이 바꿀 면 (0 = 전체 · 1 ~ 6) */
static wchar_t SRC[200]; /* 어디서 받았는지 (머리 줄) */
static int GDRAG = -1; /* 끄는 손잡이 축 */
/* (0.9.9 Blender 단축키) MOD = 'G' · 'R' · 'S' 마우스로 바로 바꾸는 중 · MAXS = 축 (-1 = 자유) · KHELP = F1 단축키 표
 * */
static int MOD, MAXS = -1, KHELP, MOWN;
static double MZ = 1;
static wchar_t MNUM[24];
static int DIM2; /* 2D 모드 (DisPlayer · colliders — 사각형 · 원 · 다각형 · 정면 평면 보기 · 늘 전체화면) */

static int is2k(const char *k) { return !strcmp(k, "rect") || !strcmp(k, "circle") || !strcmp(k, "plg"); }

static double YAW = 0.6, PIT = 0.45, DIST = 0, CEN[3], RAD = 1;

static int isGroup(int i) { return !strcmp(ND[i].kind, "group"); }

static void rotMat(const double *rot, double *R) { /* 실행기와 같은 차례 (Ry · Rx · Rz · 도) */
    double d = M_PI / 180, x = rot[0] * d, y = rot[1] * d, z = rot[2] * d, cx = cos(x), sx = sin(x), cy = cos(y),
           sy = sin(y), cz = cos(z), sz = sin(z);
    double A[9] = {cy, sy * sx, sy * cx, 0, cx, -sx, -sy, cy * sx, cy * cx}, Z[9] = {cz, -sz, 0, sz, cz, 0, 0, 0, 1};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) R[i * 3 + j] = A[i * 3] * Z[j] + A[i * 3 + 1] * Z[3 + j] + A[i * 3 + 2] * Z[6 + j];
}

static void matEuler(const double *R, double *o) { /* rotMat 의 거꾸로 (도) */
    double sx = -R[5];
    if (sx > 1) sx = 1;
    if (sx < -1) sx = -1;
    double d = 180 / M_PI;
    o[0] = asin(sx) * d;
    if (fabs(sx) < 0.99999) {
        o[1] = atan2(R[2], R[8]) * d;
        o[2] = atan2(R[3], R[4]) * d;
    } else {
        o[1] = atan2(-R[6], R[0]) * d;
        o[2] = 0;
    }
    for (int a = 0; a < 3; a++) {
        o[a] = round(o[a] * 1e4) / 1e4;
        if (o[a] == 0) o[a] = 0;
    }
}

static void mul3(const double *A, const double *B, double *C) {
    double t[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) t[i * 3 + j] = A[i * 3] * B[j] + A[i * 3 + 1] * B[3 + j] + A[i * 3 + 2] * B[6 + j];
    memcpy(C, t, sizeof t);
}

static COLORREF hexC(const char *h, COLORREF def) {
    if (!h || h[0] != '#') return def;
    unsigned v = 0;
    int n = 0;
    for (const char *q = h + 1; *q && n < 6 && isxdigit((unsigned char)*q); q++, n++) {
        int c = *q;
        v = v * 16 + (c >= 'a' ? c - 'a' + 10 : c >= 'A' ? c - 'A' + 10 : c - '0');
    }
    if (n == 3) return RGB(((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17);
    return n == 6 ? RGB(v >> 16, (v >> 8) & 255, v & 255) : def;
}

static int inSel(int i) {
    if (!ONLY || SELN < 0) return 1;
    for (int k = i; k >= 0; k = ND[k].par)
        if (k == SELN) return 1;
    return 0;
}

/* H 로 숨긴 것은 그리기 · 고르기 · 맞춰 보기에서 뺌 (코드에는 그대로) */
static int vis(int i) {
    if (!inSel(i)) return 0;
    for (int k = i; k >= 0; k = ND[k].par)
        if (ND[k].hid) return 0;
    return 1;
}

static int under(int i, int g) {
    for (int k = ND[i].par; k >= 0; k = ND[k].par)
        if (k == g) return 1;
    return 0;
}

static int findN(const char *id) {
    for (int i = 0; i < NN; i++)
        if (!strcmp(ND[i].id, id)) return i;
    return -1;
}

static Node *addNode(void) {
    if (NN == CAPN) {
        CAPN = CAPN ? CAPN * 2 : 32;
        ND = realloc(ND, sizeof(Node) * CAPN);
    }
    Node *d = &ND[NN++];
    memset(d, 0, sizeof *d);
    d->par = -1;
    d->s[0] = d->s[1] = d->s[2] = 1;
    return d;
}

/* ---- 되돌리기 (노드 배열 통째로) ---- */
typedef struct {
    Node *n;
    int nn;
} Snap;

static Snap UNDO[30], REDO[30];
static int NU, NR;

static void snapTo(Snap *st, int *n) {
    if (*n == 30) {
        free(st[0].n);
        memmove(st, st + 1, sizeof(Snap) * 29);
        (*n)--;
    }
    st[*n].n = malloc(sizeof(Node) * (NN ? NN : 1));
    memcpy(st[*n].n, ND, sizeof(Node) * NN);
    st[*n].nn = NN;
    (*n)++;
}

static void snap(void) {
    snapTo(UNDO, &NU);
    while (NR) free(REDO[--NR].n);
} /* 새로 바꾸면 다시 실행 목록은 비움 */

/* ---- 묶음의 무게 중심 (부분 부피 가중 · 실행기 jook 묶음과 같음) ---- */
static double vol(const Node *n) {
    if (n->body == 2) return 4.0 / 3 * M_PI * n->brad * n->brad * n->brad;
    if (n->body == 1) return fabs(n->bs[0] * n->bs[1] * n->bs[2]);
    if (!strcmp(n->kind, "sphere")) return M_PI / 6 * fabs(n->s[0] * n->s[1] * n->s[2]);
    return fabs(n->s[0] * n->s[1] * n->s[2]) + 1e-9;
}

static void partCm(const Node *n, double *o) {
    double R[9];
    rotMat(n->r, R);
    /* 2D: 콜라이더 간격도 같이 돎 (실행기 colCom) */
    if (is2k(n->kind)) {
        double l[3] = {n->bo[0] + n->cm[0], n->bo[1] + n->cm[1], 0};
        for (int a = 0; a < 3; a++) o[a] = n->p[a] + R[a * 3] * l[0] + R[a * 3 + 1] * l[1];
        return;
    }
    for (int a = 0; a < 3; a++)
        o[a] = n->p[a] + n->bo[a] + R[a * 3] * n->cm[0] + R[a * 3 + 1] * n->cm[1] + R[a * 3 + 2] * n->cm[2];
}

static void groupsCm(void) {
    for (int g = NN - 1; g >= 0; g--) {
        if (!isGroup(g)) continue;
        double m = 0, c[3] = {0, 0, 0};
        for (int i = 0; i < NN; i++)
            if (!isGroup(i) && under(i, g)) {
                double w = vol(&ND[i]), q[3];
                partCm(&ND[i], q);
                m += w;
                for (int a = 0; a < 3; a++) c[a] += w * q[a];
            }
        if (m > 0)
            for (int a = 0; a < 3; a++) ND[g].p[a] = round(c[a] / m * 1e4) / 1e4;
    }
}
