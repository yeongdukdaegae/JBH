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

static const JdhHost *H;
static const wchar_t *T(const wchar_t *key) { return jdhTr(H, L"modellist", key, key); }
static HWND SIDE, VW, TREE, PREV, PROP; static WNDPROC OLDSIDE;
static HFONT FN, FB; static int DPI = 96;
static int S(int v) { return MulDiv(v, DPI, 96); }

/* ---- 모델 (세계 좌표 · 실행기의 값 그대로) ---- */
#define MV 160
#define MF 160
typedef struct {
    char id[64], kind[48], color[8]; int par, body, sides, nograv; double rest;   /* rest = 탄성계수 (setBox · setBall 넷째) · nograv = 다섯째가 false */
    double p[3], r[3], s[3], bs[3], brad, bo[3], cm[3];
    char fcol[6][8], tex[6][200];
    int nv, nf; float v[MV][3]; short f[MF][4];   /* 다각형 (setMesh) · 면 번호는 0 부터 · 넷째 -1 = 삼각형 */
    HTREEITEM ti;
} Node;
static Node *ND; static int NN, CAPN, SELN = -1, ONLY, COLV, FULL, FACE;   /* FACE = 색 칸이 바꿀 면 (0 = 전체 · 1 ~ 6) */
static wchar_t SRC[200];   /* 어디서 받았는지 (머리 줄) */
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
static int under(int i, int g) { for (int k = ND[i].par; k >= 0; k = ND[k].par) if (k == g) return 1; return 0; }
static int findN(const char *id) { for (int i = 0; i < NN; i++) if (!strcmp(ND[i].id, id)) return i; return -1; }
static Node *addNode(void) { if (NN == CAPN) { CAPN = CAPN ? CAPN * 2 : 32; ND = realloc(ND, sizeof(Node) * CAPN); } Node *d = &ND[NN++]; memset(d, 0, sizeof *d); d->par = -1; d->s[0] = d->s[1] = d->s[2] = 1; return d; }

/* ---- 되돌리기 (노드 배열 통째로) ---- */
typedef struct { Node *n; int nn; } Snap;
static Snap UNDO[30]; static int NU;
static void snap(void) {
    if (NU == 30) { free(UNDO[0].n); memmove(UNDO, UNDO + 1, sizeof(Snap) * 29); NU--; }
    UNDO[NU].n = malloc(sizeof(Node) * (NN ? NN : 1)); memcpy(UNDO[NU].n, ND, sizeof(Node) * NN); UNDO[NU].nn = NN; NU++;
}

/* ---- 묶음의 무게 중심 (부분 부피 가중 · 실행기 jook 묶음과 같음) ---- */
static double vol(const Node *n) {
    if (n->body == 2) return 4.0 / 3 * M_PI * n->brad * n->brad * n->brad;
    if (n->body == 1) return fabs(n->bs[0] * n->bs[1] * n->bs[2]);
    if (!strcmp(n->kind, "sphere")) return M_PI / 6 * fabs(n->s[0] * n->s[1] * n->s[2]);
    return fabs(n->s[0] * n->s[1] * n->s[2]) + 1e-9;
}
static void partCm(const Node *n, double *o) { double R[9]; rotMat(n->r, R); for (int a = 0; a < 3; a++) o[a] = n->p[a] + n->bo[a] + R[a * 3] * n->cm[0] + R[a * 3 + 1] * n->cm[1] + R[a * 3 + 2] * n->cm[2]; }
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

/* ---- 받은 글 (실행기 「model id」) → 노드 ---- */
static void fitView(void) {
    double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300}; int any = 0;
    for (int i = 0; i < NN; i++) { if (isGroup(i) || !inSel(i)) continue; any = 1;
        double e = fmax(fabs(ND[i].s[0]), fmax(fabs(ND[i].s[1]), fabs(ND[i].s[2]))) * 0.87;
        for (int a = 0; a < 3; a++) { lo[a] = fmin(lo[a], ND[i].p[a] - e); hi[a] = fmax(hi[a], ND[i].p[a] + e); } }
    if (!any) { CEN[0] = CEN[1] = CEN[2] = 0; RAD = 1; } else { RAD = 0; for (int a = 0; a < 3; a++) { CEN[a] = (lo[a] + hi[a]) / 2; RAD = fmax(RAD, (hi[a] - lo[a]) / 2); } if (RAD < 0.1) RAD = 0.1; }
    DIST = RAD * 2.6;
}
static void treeBuild(void);
static void propLoad(void);
static void refresh(int tree) { if (tree) treeBuild(); propLoad(); InvalidateRect(PREV, NULL, FALSE); }
static int loadText(const char *txt) {
    NN = 0; SELN = -1;
    for (const char *ln = txt; ln && *ln; ) {
        const char *e = strchr(ln, '\n'); size_t L = e ? (size_t)(e - ln) : strlen(ln); char b[1200]; if (L > sizeof b - 1) L = sizeof b - 1; memcpy(b, ln, L); b[L] = 0; if (L && b[L - 1] == '\r') b[L - 1] = 0;
        char *f[16]; int n = 0; for (char *q = b; q && n < 16; ) { f[n++] = q; q = strchr(q, '\t'); if (q) *q++ = 0; }
        if (n >= 14 && !strcmp(f[0], "node")) {
            Node *d = addNode();
            snprintf(d->id, sizeof d->id, "%s", f[1]); snprintf(d->kind, sizeof d->kind, "%s", f[2]); d->par = f[3][0] ? findN(f[3]) : -1;
            sscanf(f[4], "%lf %lf %lf", &d->p[0], &d->p[1], &d->p[2]); sscanf(f[5], "%lf %lf %lf", &d->r[0], &d->r[1], &d->r[2]); sscanf(f[6], "%lf %lf %lf", &d->s[0], &d->s[1], &d->s[2]);
            snprintf(d->color, sizeof d->color, "%s", f[7]); d->body = atoi(f[8]); sscanf(f[9], "%lf %lf %lf", &d->bs[0], &d->bs[1], &d->bs[2]); d->rest = 0.3; d->brad = atof(f[10]); sscanf(f[11], "%lf %lf %lf", &d->bo[0], &d->bo[1], &d->bo[2]);
        } else if (n >= 5 && !strcmp(f[0], "face")) { int k = findN(f[1]), j = atoi(f[2]) - 1; if (k >= 0 && j >= 0 && j < 6) { snprintf(ND[k].fcol[j], 8, "%s", f[4]); if (n >= 6) snprintf(ND[k].tex[j], 200, "%s", f[5]); } }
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
    else return;
    if (fabs(n->r[0]) + fabs(n->r[1]) + fabs(n->r[2]) > 1e-9) bput(b, "%s.setRotation(\"%s\", %s);\r\n", oj, n->id, g3(n->r, a));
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
static int emitAll(Buf *b, int full, int *uses) {   /* full = 파일 (Use 줄 + run) · uses: 1 = jook · 2 = Magellan */
    wchar_t *txt = !full && H && H->text ? H->text() : NULL; char oj[40], jk[40], mg[40];
    aliasOf(txt, L"obJector", "oje", oj, sizeof oj); aliasOf(txt, L"jook", "jook", jk, sizeof jk); aliasOf(txt, L"Magellan", "mag", mg, sizeof mg); if (txt && H->free) H->free(txt);
    int u = 0, lines = 0;
    for (int i = 0; i < NN; i++) { if (!inSel(i)) continue; if (ND[i].body || (ND[i].par >= 0 && !isGroup(i))) u |= 1; for (int k = 0; k < 6; k++) if (ND[i].tex[k][0]) u |= 2; }
    if (full) { bput(b, "Use obJector call %s;\r\n", oj); if (u & 1) bput(b, "Use jook call %s;\r\n", jk); if (u & 2) bput(b, "Use Magellan call %s;\r\n", mg); bput(b, "\r\n// ModelList\r\nrun{\r\n"); }
    size_t st = b->n;
    for (int i = 0; i < NN; i++) if (!isGroup(i) && inSel(i)) emitPart(b, i, oj, jk, mg, ND[i].par >= 0);
    for (int i = 0; i < NN; i++) if (isGroup(i) && inSel(i) && (ND[i].par < 0 || !inSel(ND[i].par) || i == SELN)) emitGroup(b, i, jk);
    for (size_t q = st; q < b->n; q++) if (b->s[q] == '\n') lines++;
    if (full) {   /* run 안은 네 칸 들여쓰기 */
        Buf o = {0}; bput(&o, "%.*s", (int)st, b->s); const char *p = b->s + st;
        while (*p) { const char *e = strchr(p, '\n'); int L = e ? (int)(e - p + 1) : (int)strlen(p); if (L > 4000) { bput(&o, "    "); size_t need = o.n + L + 1; if (need > o.cap) { o.cap = need * 2; o.s = realloc(o.s, o.cap); } memcpy(o.s + o.n, p, L); o.n += L; o.s[o.n] = 0; } else bput(&o, "    %.*s", L, p); p += L; }
        bput(&o, "}\r\n"); free(b->s); *b = o;
    }
    if (uses) *uses = u; return lines;
}

/* 코드 → 노드 (복사한 줄 · 저장한 파일 · 손으로 쓴 setCube … 줄) */
typedef struct { int t; double v[3]; char s[200]; double *arr; int na; } Arg;   /* t: 0 수 · 1 글 · 2 [수 3] · 3 [[…], …] (arr = 줄마다 4 칸) · 4 그 밖 */
static const char *skipWs(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++; return p; }
static const char *parseArg(const char *p, Arg *a) {
    p = skipWs(p); memset(a, 0, sizeof *a);
    if (*p == '"') { p++; int k = 0; while (*p && *p != '"') { if (k < 199) a->s[k++] = *p; p++; } a->s[k] = 0; if (*p == '"') p++; a->t = 1; return p; }
    if (*p == '[') { p = skipWs(p + 1);
        if (*p == '[') { a->t = 3; int cap = 0;
            while (*p == '[') { p++; if (a->na == cap) { cap = cap ? cap * 2 : 32; a->arr = realloc(a->arr, sizeof(double) * 4 * cap); } double *q = a->arr + a->na * 4; q[0] = q[1] = q[2] = 0; q[3] = -1e300; int k = 0;
                while (*p && *p != ']') { p = skipWs(p); char *e; double d = strtod(p, &e); if (e == p) { p++; continue; } if (k < 4) q[k++] = d; p = skipWs(e); if (*p == ',') p++; }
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
static int parseCode(const char *src) {
    int got = 0;
    static char imp[64][2][200]; int nimp = 0;   /* importFile 이름 → 경로 */
    static const char *names[] = {".setCube(", ".setSphere(", ".setPlane(", ".setMesh(", ".setModel(", ".setRotation(", ".setObjColor(", ".setBox(", ".setBall(", ".setCenter(", ".setMassCenter(", ".groupizeObj(", ".importFile(", ".setObjTexture("};
    for (const char *ln = src; ln && *ln; ) {
        const char *e = strchr(ln, '\n'); size_t L = e ? (size_t)(e - ln + 1) : strlen(ln);
        char *b = malloc(L + 1); memcpy(b, ln, L); b[L] = 0; ln = e ? e + 1 : NULL;
        { int inq = 0; for (char *q = b; *q; q++) { if (*q == '"') inq = !inq; else if (!inq && q[0] == '/' && q[1] == '/') { *q = 0; break; } } }
        for (int w = 0; w < 14; w++) { char *q = strstr(b, names[w]); if (!q) continue;
            Arg A[8]; int n = callArgs(q + strlen(names[w]), A, 8);
            if (w <= 4 && n >= 3 && A[0].t == 2 && A[2].t == 1) {
                static const char *K[] = {"cube", "sphere", "plane", "mesh"}; char kd[48]; if (w == 4) snprintf(kd, sizeof kd, "model:%s", n >= 4 && A[3].t == 1 ? A[3].s : "?"); else snprintf(kd, sizeof kd, "%s", K[w]);
                Node *d = nodeFor(A[2].s, kd); memcpy(d->p, A[0].v, sizeof d->p); if (A[1].t == 2) memcpy(d->s, A[1].v, sizeof d->s); if (w == 2) d->s[1] = 1;
                int ci = w == 3 ? 5 : 3; if (w != 4 && n > ci && A[ci].t == 1 && A[ci].s[0] == '#') snprintf(d->color, sizeof d->color, "%s", A[ci].s);
                if (w == 3 && n >= 5 && A[3].t == 3 && A[4].t == 3) { d->nv = A[3].na < MV ? A[3].na : MV; for (int k = 0; k < d->nv; k++) for (int c = 0; c < 3; c++) d->v[k][c] = (float)A[3].arr[k * 4 + c];
                    d->nf = 0; for (int k = 0; k < A[4].na && d->nf < MF; k++) { double *f = A[4].arr + k * 4; short *o = d->f[d->nf]; int ok = 1; for (int c = 0; c < 3; c++) { int ix = (int)f[c] - 1; if (ix < 0 || ix >= d->nv) ok = 0; o[c] = (short)ix; }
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
            else if (w == 13 && n >= 2 && A[0].t == 1 && A[1].t == 1) { char id[64]; snprintf(id, sizeof id, "%s", A[0].s); char *us = strrchr(id, '_'); int f = 1; if (us) { f = atoi(us + 1); *us = 0; } int i = findN(id);
                if (i >= 0 && f >= 1 && f <= 6) { const char *path = A[1].s; for (int k = 0; k < nimp; k++) if (!strcmp(imp[k][0], A[1].s)) path = imp[k][1]; snprintf(ND[i].tex[f - 1], 200, "%s", path); } }
            for (int k = 0; k < n; k++) free(A[k].arr);
            break;
        }
        free(b);
    }
    parentsFirst(); groupsCm();
    return got;
}

/* ================= 트리 ================= */
static void treeBuild(void) {
    if (!TREE) return;
    TreeView_DeleteAllItems(TREE);
    for (int i = 0; i < NN; i++) {
        wchar_t t[200], id[64], kd[48]; MultiByteToWideChar(CP_UTF8, 0, ND[i].id, -1, id, 64); MultiByteToWideChar(CP_UTF8, 0, ND[i].kind, -1, kd, 48);
        const wchar_t *k = !wcscmp(kd, L"group") ? T(L"K_GROUP") : !wcscmp(kd, L"cube") ? T(L"K_CUBE") : !wcscmp(kd, L"sphere") ? T(L"K_SPHERE") : !wcscmp(kd, L"plane") ? T(L"K_PLANE") : !wcscmp(kd, L"mesh") ? T(L"K_MESH") : kd;
        _snwprintf(t, 200, L"%ls   %ls%ls", id, k, ND[i].body == 1 ? L" · ▢" : ND[i].body == 2 ? L" · ○" : L""); t[199] = 0;
        TVINSERTSTRUCTW is; ZeroMemory(&is, sizeof is); is.hParent = ND[i].par >= 0 ? ND[ND[i].par].ti : TVI_ROOT; is.hInsertAfter = TVI_LAST;
        is.item.mask = TVIF_TEXT | TVIF_PARAM; is.item.pszText = t; is.item.lParam = i; ND[i].ti = (HTREEITEM)SendMessageW(TREE, TVM_INSERTITEMW, 0, (LPARAM)&is);
    }
    for (int i = 0; i < NN; i++) if (isGroup(i)) TreeView_Expand(TREE, ND[i].ti, TVE_EXPAND);
    if (SELN >= 0 && SELN < NN) TreeView_SelectItem(TREE, ND[SELN].ti);
}

/* ================= 칸 (고른 노드) ================= */
enum { ID_ALL = 7601, ID_ONE, ID_COL, ID_FULL, ID_CUBE, ID_BALL, ID_PLANE, ID_POLY, ID_GROUP, ID_UNGROUP, ID_DEL, ID_COPY, ID_PASTE, ID_OPEN, ID_SAVE,
       ID_PID = 7700, ID_PV = 7710 /* 3 × 5 = 위치 · 돌림 · 크기 · 몸 크기 · 무게 중심 */, ID_PCOL = 7740, ID_PPICK, ID_PFACE, ID_PBODY, ID_PSIDES };
#define NB 15
static HWND BT[NB], PL[8], E_ID, E_V[15], E_COL, B_PICK, C_FACE, C_BODY, E_SIDES, L_KIND; static int PROPH;
static WNDPROC OLDED;
static void setTxt(HWND h, const char *u) { wchar_t w[128]; MultiByteToWideChar(CP_UTF8, 0, u, -1, w, 128); w[127] = 0; SetWindowTextW(h, w); }
static void setNum(HWND h, double v) { wchar_t w[48]; if (fabs(v) < 1e-9) v = 0; _snwprintf(w, 48, L"%g", v); w[47] = 0; SetWindowTextW(h, w); }
static double getNum(HWND h, double def) { wchar_t w[64]; GetWindowTextW(h, w, 64); wchar_t *e; double v = wcstod(w, &e); return e == w ? def : v; }
static int LOADING;
static void propLoad(void) {
    if (!E_ID) return; LOADING = 1;
    int on = SELN >= 0 && SELN < NN; Node *n = on ? &ND[SELN] : NULL; int grp = on && isGroup(SELN);
    EnableWindow(E_ID, on); for (int k = 0; k < 15; k++) EnableWindow(E_V[k], on && (k < 9 ? 1 : !grp && n->body));
    EnableWindow(E_COL, on && !grp); EnableWindow(B_PICK, on && !grp); EnableWindow(C_FACE, on && !strcmp(n->kind, "cube")); EnableWindow(C_BODY, on && !grp); EnableWindow(E_SIDES, on && !strcmp(n->kind, "mesh") && n->sides);
    if (!on) { SetWindowTextW(E_ID, L""); for (int k = 0; k < 15; k++) SetWindowTextW(E_V[k], L""); SetWindowTextW(E_COL, L""); SetWindowTextW(L_KIND, L""); SetWindowTextW(E_SIDES, L""); LOADING = 0; return; }
    setTxt(E_ID, n->id);
    for (int a = 0; a < 3; a++) { setNum(E_V[a], n->p[a]); setNum(E_V[3 + a], n->r[a]); setNum(E_V[6 + a], n->s[a]); if (n->body) setNum(E_V[12 + a], n->cm[a]); else SetWindowTextW(E_V[12 + a], L""); }
    if (n->body == 2) { setNum(E_V[9], n->brad); SetWindowTextW(E_V[10], L""); SetWindowTextW(E_V[11], L""); EnableWindow(E_V[10], 0); EnableWindow(E_V[11], 0); }
    else for (int a = 0; a < 3; a++) { if (n->body) setNum(E_V[9 + a], n->bs[a]); else SetWindowTextW(E_V[9 + a], L""); }
    if (FACE > 0 && strcmp(n->kind, "cube")) FACE = 0; SendMessageW(C_FACE, CB_SETCURSEL, FACE, 0);
    setTxt(E_COL, grp ? "" : FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color);
    SendMessageW(C_BODY, CB_SETCURSEL, grp ? 0 : n->body, 0);
    if (n->sides) setNum(E_SIDES, n->sides); else SetWindowTextW(E_SIDES, L"");
    wchar_t kd[64]; MultiByteToWideChar(CP_UTF8, 0, n->kind, -1, kd, 64); kd[63] = 0;
    SetWindowTextW(L_KIND, grp ? T(L"K_GROUP") : !strcmp(n->kind, "cube") ? T(L"K_CUBE") : !strcmp(n->kind, "sphere") ? T(L"K_SPHERE") : !strcmp(n->kind, "plane") ? T(L"K_PLANE") : !strcmp(n->kind, "mesh") ? T(L"K_MESH") : kd);
    InvalidateRect(B_PICK, NULL, TRUE); LOADING = 0;
}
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
static void propApply(int which) {   /* which = 바뀐 칸 (ID) */
    if (LOADING || SELN < 0 || SELN >= NN) return; Node *n = &ND[SELN]; int grp = isGroup(SELN);
    if (which == ID_PID) { wchar_t w[64]; GetWindowTextW(E_ID, w, 64); char u[64]; WideCharToMultiByte(CP_UTF8, 0, w, -1, u, 64, NULL, NULL); u[63] = 0;
        if (!strcmp(u, n->id)) return; if (!validId(u)) { H->status(T(L"M_IDBAD")); propLoad(); return; } if (findN(u) >= 0) { H->status(T(L"M_IDDUP")); propLoad(); return; }
        snap(); snprintf(n->id, sizeof n->id, "%s", u); refresh(1); return; }
    if (which == ID_PCOL) { if (grp) return; wchar_t w[32]; GetWindowTextW(E_COL, w, 32); char u[32]; WideCharToMultiByte(CP_UTF8, 0, w, -1, u, 32, NULL, NULL); u[8] = 0; if (u[0] != '#') { memmove(u + 1, u, 7); u[0] = '#'; u[8] = 0; }
        const char *cur = FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color; if (!_stricmp(u, cur)) return;
        if (hexC(u, 0xFFFFFFFF) == 0xFFFFFFFF) { propLoad(); return; } snap();
        if (FACE > 0) snprintf(n->fcol[FACE - 1], 8, "%s", u); else { snprintf(n->color, 8, "%s", u); memset(n->fcol, 0, sizeof n->fcol); } refresh(0); return; }
    if (which == ID_PSIDES) { int k = (int)getNum(E_SIDES, n->sides); if (k == n->sides || !n->sides) return; snap(); prism(n, k); refresh(0); return; }
    double v[15]; for (int k = 0; k < 15; k++) v[k] = getNum(E_V[k], 0);
    for (int a = 0; a < 3; a++) { v[a] = getNum(E_V[a], n->p[a]); v[3 + a] = getNum(E_V[3 + a], n->r[a]); v[6 + a] = getNum(E_V[6 + a], n->s[a]); }
    int changed = 0; for (int a = 0; a < 9; a++) { double old = a < 3 ? n->p[a] : a < 6 ? n->r[a - 3] : n->s[a - 6]; if (fabs(old - v[a]) > 1e-9) changed = 1; }
    if (!grp && n->body) { if (n->body == 2) { if (fabs(v[9] - n->brad) > 1e-9) changed = 1; } else for (int a = 0; a < 3; a++) if (fabs(v[9 + a] - n->bs[a]) > 1e-9) changed = 1; for (int a = 0; a < 3; a++) if (fabs(v[12 + a] - n->cm[a]) > 1e-9) changed = 1; }
    if (!changed) return; snap();
    if (grp) {
        double d[3] = {v[0] - n->p[0], v[1] - n->p[1], v[2] - n->p[2]}; moveTree(SELN, d); for (int a = 0; a < 3; a++) n->p[a] = v[a];
        if (fabs(v[3] - n->r[0]) + fabs(v[4] - n->r[1]) + fabs(v[5] - n->r[2]) > 1e-9) { double Ro[9], Rn[9], Rd[9], Rt[9]; rotMat(n->r, Ro); rotMat(v + 3, Rn); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) Rt[i * 3 + j] = Ro[j * 3 + i]; mul3(Rn, Rt, Rd); groupXf(SELN, Rd, NULL); memcpy(n->r, v + 3, sizeof n->r); }
        double sc[3]; int ss = 0; for (int a = 0; a < 3; a++) { sc[a] = fabs(n->s[a]) > 1e-12 ? v[6 + a] / n->s[a] : 1; if (fabs(sc[a] - 1) > 1e-9) ss = 1; } if (ss) { groupXf(SELN, NULL, sc); memcpy(n->s, v + 6, sizeof n->s); }
    } else {
        for (int a = 0; a < 3; a++) { n->p[a] = v[a]; n->r[a] = v[3 + a]; n->s[a] = v[6 + a]; }
        if (n->body == 2) n->brad = v[9]; else if (n->body) for (int a = 0; a < 3; a++) n->bs[a] = v[9 + a];
        if (n->body) for (int a = 0; a < 3; a++) n->cm[a] = v[12 + a];
    }
    groupsCm(); refresh(0);
}
static LRESULT CALLBACK EdProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {   /* 칸: Enter = 적용 · Esc = 되돌림 · 칸을 떠나면 적용 */
    if (m == WM_KEYDOWN && wp == VK_RETURN) { propApply(GetDlgCtrlID(h)); SendMessageW(h, EM_SETSEL, 0, -1); return 0; }
    if (m == WM_KEYDOWN && wp == VK_ESCAPE) { propLoad(); return 0; }
    if (m == WM_CHAR && (wp == L'\r' || wp == 27)) return 0;
    if (m == WM_KILLFOCUS) propApply(GetDlgCtrlID(h));
    return CallWindowProcW(OLDED, h, m, wp, lp);
}

/* ================= 편집 동작 ================= */
static void uniqueId(const char *base, char *o, int on) { for (int k = 1; k < 10000; k++) { snprintf(o, on, "%s%d", base, k); if (findN(o) < 0) return; } }
static void selectNode(int i);
static void addShape(int what) {   /* 0 큐브 · 1 공 · 2 판 · 3 다각형 */
    static const char *B[] = {"cube", "ball", "plate", "poly"}, *K[] = {"cube", "sphere", "plane", "mesh"};
    snap(); int par = SELN >= 0 && SELN < NN ? (isGroup(SELN) ? SELN : ND[SELN].par) : -1;
    double at[3] = {0, 0, 0}; if (SELN >= 0 && SELN < NN) { memcpy(at, ND[SELN].p, sizeof at); if (!isGroup(SELN)) at[0] += fabs(ND[SELN].s[0]) + 0.2; }
    Node *n = addNode(); uniqueId(B[what], n->id, sizeof n->id); snprintf(n->kind, sizeof n->kind, "%s", K[what]); snprintf(n->color, 8, what == 1 ? "#b69cff" : what == 2 ? "#7fbf7f" : what == 3 ? "#ffd166" : "#e08040");
    memcpy(n->p, at, sizeof at); n->par = par; if (what == 2) { n->s[0] = n->s[2] = 4; }
    if (what == 3) prism(n, 6);
    parentsFirst(); groupsCm(); if (NN == 1) fitView(); treeBuild(); selectNode(findN(n->id) >= 0 ? findN(ND[NN - 1].id) : NN - 1);
    if (E_ID) { SetFocus(E_ID); SendMessageW(E_ID, EM_SETSEL, 0, -1); }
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
    int sel[256], n = 0, par = -2;
    for (int i = 0; i < NN && n < 256; i++) if (TreeView_GetCheckState(TREE, ND[i].ti) == 1) { int skip = 0; for (int k = 0; k < n; k++) if (under(i, sel[k])) skip = 1; if (skip) continue; if (par == -2) par = ND[i].par; else if (par != ND[i].par) { H->status(T(L"M_NEEDTWO")); return; } sel[n++] = i; }
    if (n < 2) { H->status(T(L"M_NEEDTWO")); return; }
    snap(); Node *g = addNode(); uniqueId("group", g->id, sizeof g->id); snprintf(g->kind, sizeof g->kind, "group"); g->par = par; int gi = NN - 1; char gid[64]; snprintf(gid, sizeof gid, "%s", g->id);
    for (int k = 0; k < n; k++) ND[sel[k]].par = gi;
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
static void doPaste(void) { char *t = fromClip(); if (!t) { H->status(T(L"M_NOCODE")); return; } snap(); int got = parseCode(t); free(t); if (!got) undoDrop(); afterParse(got, NULL); }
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
        snap(); int oldN = NN; NN = 0; SELN = -1; int got = parseCode(!strncmp(t, "\xEF\xBB\xBF", 3) ? t + 3 : t); free(t);
        if (!got) { NN = oldN; memcpy(ND, UNDO[NU - 1].n, sizeof(Node) * NN); undoDrop(); }
        const wchar_t *bn = path; for (const wchar_t *q = path; *q; q++) if (*q == L'\\' || *q == L'/') bn = q + 1; afterParse(got, bn);
    }
}
static void pickColor(void) {
    if (SELN < 0 || SELN >= NN || isGroup(SELN)) return; typedef BOOL (WINAPI *Fn)(CHOOSECOLORW *); Fn fn = comdlg() ? (Fn)(void *)GetProcAddress(comdlg(), "ChooseColorW") : NULL; if (!fn) return;
    static COLORREF cust[16]; Node *n = &ND[SELN]; CHOOSECOLORW c; ZeroMemory(&c, sizeof c); c.lStructSize = sizeof c; c.hwndOwner = GetAncestor(VW, GA_ROOT); c.lpCustColors = cust;
    c.rgbResult = hexC(FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color, RGB(208, 208, 208)); c.Flags = CC_RGBINIT | CC_FULLOPEN;
    if (!fn(&c)) return; wchar_t w[16]; _snwprintf(w, 16, L"#%02x%02x%02x", GetRValue(c.rgbResult), GetGValue(c.rgbResult), GetBValue(c.rgbResult)); SetWindowTextW(E_COL, w); propApply(ID_PCOL);
}
static void setFull(int on) { FULL = on; if (H->sideMax) H->sideMax(SIDE, on ? 2 : 0); SetWindowTextW(BT[ID_FULL - ID_ALL], on ? L"▣" : L"□"); }

/* ================= 미리보기 (GDI · 삼각형을 깊이 차례로 · 빛 하나) ================= */
typedef struct { POINT p[3]; double z; COLORREF c; int sel, node, face, tex; } Tri;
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
static int CUR_N, CUR_F, CUR_T;
static void triAdd(const double *a, const double *b, const double *c, COLORREF col, int sel) {
    double z0, z1, z2; Tri t; if (!proj(a, &t.p[0], &z0) || !proj(b, &t.p[1], &z1) || !proj(c, &t.p[2], &z2)) return;
    double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]}, nn[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
    double L = sqrt(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]); if (L < 1e-12) return;
    double toE[3] = {CE[0] - a[0], CE[1] - a[1], CE[2] - a[2]}; if (nn[0] * toE[0] + nn[1] * toE[1] + nn[2] * toE[2] <= 0) return;   /* 뒷면 */
    static const double LI[3] = {0.35, 0.8, 0.48}; double k = 0.45 + 0.55 * fmax(0, (nn[0] * LI[0] + nn[1] * LI[1] + nn[2] * LI[2]) / L);
    t.c = RGB((int)(GetRValue(col) * k), (int)(GetGValue(col) * k), (int)(GetBValue(col) * k)); t.z = (z0 + z1 + z2) / 3; t.sel = sel; t.node = CUR_N; t.face = CUR_F; t.tex = CUR_T;
    if (NT == CAPT) { CAPT = CAPT ? CAPT * 2 : 1024; TB = realloc(TB, sizeof(Tri) * CAPT); } TB[NT++] = t;
}
static const double CUBE[6][4][3] = {   /* 실행기의 단위 큐브와 같은 면 차례 (1 위 · 2 +X · 3 -Z · 4 -X · 5 +Z · 6 아래) */
    {{-.5, .5, -.5}, {.5, .5, -.5}, {.5, .5, .5}, {-.5, .5, .5}}, {{.5, .5, .5}, {.5, .5, -.5}, {.5, -.5, -.5}, {.5, -.5, .5}},
    {{.5, .5, -.5}, {-.5, .5, -.5}, {-.5, -.5, -.5}, {.5, -.5, -.5}}, {{-.5, .5, -.5}, {-.5, .5, .5}, {-.5, -.5, .5}, {-.5, -.5, -.5}},
    {{-.5, .5, .5}, {.5, .5, .5}, {.5, -.5, .5}, {-.5, -.5, .5}}, {{-.5, -.5, .5}, {.5, -.5, .5}, {.5, -.5, -.5}, {-.5, -.5, -.5}} };
static void nodeTris(int i) {
    Node *n = &ND[i]; double R[9]; rotMat(n->r, R); COLORREF base = hexC(n->color, RGB(220, 220, 220)); int sel = 0;
    if (SELN >= 0 && !ONLY) for (int k = i; k >= 0 && !sel; k = ND[k].par) if (k == SELN) sel = 1;
    CUR_N = i; CUR_F = 0; CUR_T = n->tex[0][0] != 0;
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
    for (int i = 0; i < NN; i++) { Node *n = &ND[i]; if (!inSel(i) || (n->body != 1 && n->body != 2)) continue; double R[9]; rotMat(n->r, R); double c[3] = {n->p[0] + n->bo[0], n->p[1] + n->bo[1], n->p[2] + n->bo[2]};
        if (n->body == 1) { double P[8][3]; for (int k = 0; k < 8; k++) { double l[3] = {(k & 1 ? .5 : -.5) * n->bs[0], (k & 2 ? .5 : -.5) * n->bs[1], (k & 4 ? .5 : -.5) * n->bs[2]}; for (int a = 0; a < 3; a++) P[k][a] = c[a] + R[a * 3] * l[0] + R[a * 3 + 1] * l[1] + R[a * 3 + 2] * l[2]; }
            for (int k = 0; k < 8; k++) for (int b = 1; b < 8; b <<= 1) if (!(k & b)) line3(dc, P[k], P[k | b]); }
        else for (int ax = 0; ax < 3; ax++) { double prev[3]; for (int s = 0; s <= 32; s++) { double t = s * M_PI / 16, l[3] = {0, 0, 0}, w[3]; l[(ax + 1) % 3] = cos(t) * n->brad; l[(ax + 2) % 3] = sin(t) * n->brad; for (int a = 0; a < 3; a++) w[a] = c[a] + l[a]; if (s) line3(dc, prev, w); memcpy(prev, w, sizeof w); } }
    }
    SelectObject(dc, op); DeleteObject(pn);
}
static void pivotMark(HDC dc) {   /* 고른 것의 무게 중심 (묶음 = 묶음 무게 중심 · 부분 = 몸 가운데 + 무게 중심 칸) */
    if (SELN < 0 || SELN >= NN) return; double c[3]; if (isGroup(SELN)) memcpy(c, ND[SELN].p, sizeof c); else partCm(&ND[SELN], c);
    POINT p; double z; if (!proj(c, &p, &z)) return; int r = S(6);
    HPEN pn = CreatePen(PS_SOLID, S(2), RGB(255, 209, 102)); HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, p.x - r, p.y - r, p.x + r, p.y + r); MoveToEx(dc, p.x - r - S(4), p.y, NULL); LineTo(dc, p.x + r + S(4), p.y); MoveToEx(dc, p.x, p.y - r - S(4), NULL); LineTo(dc, p.x, p.y + r + S(4));
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(pn);
}
static void buildTris(int w, int h) { camSet(w, h); NT = 0; for (int i = 0; i < NN; i++) if (!isGroup(i) && inSel(i)) nodeTris(i); if (NT) qsort(TB, NT, sizeof(Tri), triCmp); }
static void paintPrev(HWND h, HDC dc) {
    RECT r; GetClientRect(h, &r); HBRUSH bg = CreateSolidBrush(H->color(JDH_C_DEEP)); FillRect(dc, &r, bg); DeleteObject(bg);
    SetBkMode(dc, TRANSPARENT); HGDIOBJ of = SelectObject(dc, FN);
    if (!NN) { SetTextColor(dc, H->color(JDH_C_DIM)); RECT t = {S(12), S(12), r.right - S(12), r.bottom}; DrawTextW(dc, T(L"EMPTY"), -1, &t, DT_WORDBREAK); SelectObject(dc, of); return; }
    buildTris(r.right, r.bottom);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH)), op = SelectObject(dc, GetStockObject(DC_PEN));
    HBRUSH hat = CreateHatchBrush(HS_DIAGCROSS, RGB(255, 255, 255));
    for (int i = 0; i < NT; i++) {
        if (COLV) { SetDCPenColor(dc, TB[i].c); SelectObject(dc, GetStockObject(NULL_BRUSH)); Polygon(dc, TB[i].p, 3); SelectObject(dc, GetStockObject(DC_BRUSH)); continue; }   /* 콜라이더 보기: 모델은 선만 (반투명처럼) */
        SetDCBrushColor(dc, TB[i].c); SetDCPenColor(dc, TB[i].sel ? RGB(255, 159, 67) : TB[i].c); Polygon(dc, TB[i].p, 3);
        if (TB[i].tex) { SelectObject(dc, hat); SetDCPenColor(dc, TB[i].c); Polygon(dc, TB[i].p, 3); SelectObject(dc, GetStockObject(DC_BRUSH)); }   /* 텍스쳐 면 = 빗금 (그림은 실행기에서) */
    }
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(hat);
    if (COLV) colliders(dc);
    pivotMark(dc);
    SetTextColor(dc, H->color(JDH_C_DIM)); RECT t = {S(8), r.bottom - S(22), r.right - S(8), r.bottom - S(4)}; DrawTextW(dc, T(L"HINT"), -1, &t, DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(dc, of);
}
static int inTri(const POINT *p, int x, int y) {
    long long d1 = (long long)(x - p[1].x) * (p[0].y - p[1].y) - (long long)(p[0].x - p[1].x) * (y - p[1].y), d2 = (long long)(x - p[2].x) * (p[1].y - p[2].y) - (long long)(p[1].x - p[2].x) * (y - p[2].y), d3 = (long long)(x - p[0].x) * (p[2].y - p[0].y) - (long long)(p[2].x - p[0].x) * (y - p[0].y);
    return !((d1 < 0 || d2 < 0 || d3 < 0) && (d1 > 0 || d2 > 0 || d3 > 0));
}
static int hitTri(int x, int y) { RECT r; GetClientRect(PREV, &r); buildTris(r.right, r.bottom); for (int i = NT - 1; i >= 0; i--) if (inTri(TB[i].p, x, y)) return i; return -1; }   /* 가장 앞 */
static void selectNode(int i) { SELN = i; if (i >= 0 && i < NN && TREE) TreeView_SelectItem(TREE, ND[i].ti); refresh(0); }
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
static POINT DRAG, DOWN; static int DRAGGING;
static LRESULT CALLBACK PrevProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_PAINT: { PAINTSTRUCT ps; HDC w = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); HDC dc = CreateCompatibleDC(w); HBITMAP bm = CreateCompatibleBitmap(w, r.right, r.bottom); HGDIOBJ ob = SelectObject(dc, bm);
        paintPrev(h, dc); BitBlt(w, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY); SelectObject(dc, ob); DeleteObject(bm); DeleteDC(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN: SetCapture(h); DRAGGING = 1; DRAG.x = DOWN.x = (short)LOWORD(lp); DRAG.y = DOWN.y = (short)HIWORD(lp); SetFocus(h); return 0;
    case WM_MOUSEMOVE: if (DRAGGING) { int x = (short)LOWORD(lp), y = (short)HIWORD(lp); YAW -= (x - DRAG.x) * 0.01; PIT += (y - DRAG.y) * 0.01; if (PIT > 1.5) PIT = 1.5; if (PIT < -1.5) PIT = -1.5; DRAG.x = x; DRAG.y = y; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_LBUTTONUP: { int x = (short)LOWORD(lp), y = (short)HIWORD(lp); int click = DRAGGING && abs(x - DOWN.x) + abs(y - DOWN.y) < S(4); DRAGGING = 0; ReleaseCapture();
        if (click && NN) { int t = hitTri(x, y); if (t >= 0) { int hit = TB[t].node, i;
                if (SELN >= 0 && SELN < NN && SELN != hit && under(hit, SELN)) { i = hit; while (ND[i].par != SELN) i = ND[i].par; }   /* 고른 묶음 안을 또 누르면 한 겹 안으로 */
                else if (SELN == hit) i = hit;
                else { i = hit; while (ND[i].par >= 0) i = ND[i].par; }   /* 처음 누르면 가장 바깥 묶음 */
                if (i == hit && !strcmp(ND[hit].kind, "cube")) FACE = TB[t].face + 1; else FACE = 0;
                selectNode(i); } }
        return 0; }
    case WM_MOUSEWHEEL: DIST *= pow(0.88, GET_WHEEL_DELTA_WPARAM(wp) / 120.0); if (DIST < RAD * 0.3) DIST = RAD * 0.3; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_LBUTTONDBLCLK: YAW = 0.6; PIT = 0.45; fitView(); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_DROPFILES: dropFile((HDROP)wp); return 0;
    case WM_KEYDOWN: if (wp == VK_DELETE) { delSel(); return 0; } break;
    }
    return DefWindowProcW(h, m, wp, lp);
}

/* ================= 배치 · 머리 줄 ================= */
static void btnText(void) {
    wchar_t b[64]; _snwprintf(b, 64, ONLY ? L"%ls" : L"● %ls", T(L"ALL")); SetWindowTextW(BT[0], b); _snwprintf(b, 64, ONLY ? L"● %ls" : L"%ls", T(L"ONE")); SetWindowTextW(BT[1], b);
    _snwprintf(b, 64, COLV ? L"● %ls" : L"%ls", T(L"COL")); SetWindowTextW(BT[2], b);
}
static void PUT(HWND h, int x, int y, int w, int hh) { MoveWindow(h, x, y, w > 1 ? w : 1, hh > 1 ? hh : 1, TRUE); }
static void layout(void) {
    RECT r; GetClientRect(SIDE, &r); MoveWindow(VW, 0, 0, r.right, r.bottom, TRUE); int W = r.right, g = S(4), bh = S(24);
    int bw = S(66); PUT(BT[0], S(6), S(6), bw, bh); PUT(BT[1], S(6) + bw + g, S(6), bw, bh); PUT(BT[2], S(6) + 2 * (bw + g), S(6), bw + S(12), bh); PUT(BT[3], W - S(6) - S(30), S(6), S(30), bh);
    int y = S(6) + bh + g; { int n = 7, w = (W - S(12) - g * (n - 1)) / n; for (int k = 0; k < n; k++) PUT(BT[4 + k], S(6) + k * (w + g), y, w, bh); }
    y += bh + g; { int n = 4, w = (W - S(12) - g * (n - 1)) / n; for (int k = 0; k < n; k++) PUT(BT[11 + k], S(6) + k * (w + g), y, w, bh); }
    y += bh + S(6);
    int rh = S(26); PROPH = rh * 8 + S(8); int rest = r.bottom - y - PROPH - S(2); int th = rest * 2 / 5; if (th > S(220)) th = S(220); if (th < S(54)) th = S(54); if (rest - th < S(120)) { th = rest / 3; if (th < S(40)) th = S(40); }   /* 미리보기를 먼저 (좁으면 트리를 줄임) */
    PUT(TREE, 0, y, W, th); y += th + S(2);
    PUT(PROP, 0, y, W, PROPH);
    { int lw = S(70), x0 = S(6) + lw, fw = (W - x0 - S(6) - 2 * g) / 3, yy = S(4);
      for (int k = 0; k < 8; k++) PUT(PL[k], S(6), yy + k * rh + S(3), lw - S(4), rh - S(6));
      PUT(E_ID, x0, yy, fw * 2 + g, rh - S(4)); PUT(L_KIND, x0 + 2 * (fw + g), yy + S(3), fw, rh - S(6));
      for (int row = 0; row < 3; row++) for (int a = 0; a < 3; a++) PUT(E_V[row * 3 + a], x0 + a * (fw + g), yy + (row + 1) * rh, fw, rh - S(4));
      PUT(E_COL, x0, yy + 4 * rh, fw, rh - S(4)); PUT(B_PICK, x0 + fw + g, yy + 4 * rh, S(26), rh - S(4)); PUT(C_FACE, x0 + fw + g + S(30), yy + 4 * rh, W - S(6) - (x0 + fw + g + S(30)), S(200));
      PUT(C_BODY, x0, yy + 5 * rh, fw, S(200)); PUT(E_SIDES, x0 + 2 * (fw + g), yy + 5 * rh, fw, rh - S(4));
      for (int a = 0; a < 3; a++) PUT(E_V[9 + a], x0 + a * (fw + g), yy + 6 * rh, fw, rh - S(4));
      for (int a = 0; a < 3; a++) PUT(E_V[12 + a], x0 + a * (fw + g), yy + 7 * rh, fw, rh - S(4)); }
    y += PROPH; PUT(PREV, 0, y, W, r.bottom - y);
}
static LRESULT CALLBACK PropProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_ERASEBKGND: { RECT r; GetClientRect(h, &r); HBRUSH b = CreateSolidBrush(H->color(JDH_C_PANEL)); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1; }
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); if (E_SIDES && IsWindowEnabled(E_SIDES)) { RECT er; GetWindowRect(E_SIDES, &er); MapWindowPoints(NULL, h, (POINT *)&er, 2); SetBkMode(dc, TRANSPARENT); SetTextColor(dc, H->color(JDH_C_DIM)); HGDIOBJ of = SelectObject(dc, FN);
            RECT t = {er.left - S(60), er.top, er.left - S(4), er.bottom}; DrawTextW(dc, T(L"P_SIDES"), -1, &t, DT_RIGHT | DT_VCENTER | DT_SINGLELINE); SelectObject(dc, of); } EndPaint(h, &ps); return 0; }
    case WM_CTLCOLORSTATIC: { HWND c = (HWND)lp; wchar_t cls[16]; GetClassNameW(c, cls, 16); if (_wcsicmp(cls, L"Static")) break;
        SetBkMode((HDC)wp, TRANSPARENT); SetTextColor((HDC)wp, c == L_KIND ? H->color(JDH_C_TEXT) : H->color(JDH_C_DIM)); static HBRUSH b; static COLORREF bc = 1; COLORREF cc = H->color(JDH_C_PANEL); if (!b || bc != cc) { if (b) DeleteObject(b); b = CreateSolidBrush(cc); bc = cc; } return (LRESULT)b; }
    case WM_DRAWITEM: { DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)lp; if (d->CtlID != ID_PPICK) break; COLORREF c = H->color(JDH_C_PANEL);
        if (SELN >= 0 && SELN < NN && !isGroup(SELN)) { Node *n = &ND[SELN]; c = hexC(FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color, c); }
        HBRUSH b = CreateSolidBrush(c); FillRect(d->hDC, &d->rcItem, b); DeleteObject(b); FrameRect(d->hDC, &d->rcItem, (HBRUSH)GetStockObject(GRAY_BRUSH)); return TRUE; }
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (id == ID_PPICK) { pickColor(); return 0; }
        if (id == ID_PFACE && code == CBN_SELCHANGE) { FACE = (int)SendMessageW(C_FACE, CB_GETCURSEL, 0, 0); if (FACE < 0) FACE = 0; propLoad(); return 0; }
        if (id == ID_PBODY && code == CBN_SELCHANGE && SELN >= 0 && SELN < NN && !isGroup(SELN)) { int b = (int)SendMessageW(C_BODY, CB_GETCURSEL, 0, 0); Node *n = &ND[SELN]; if (b < 0 || b == n->body) return 0; snap(); if (!n->body) { n->rest = 0.3; n->nograv = 0; } n->body = b;
            if (b == 1) { for (int a = 0; a < 3; a++) n->bs[a] = fabs(n->s[a]); if (!strcmp(n->kind, "plane")) n->bs[1] = 0.05; } if (b == 2) n->brad = fmax(fabs(n->s[0]), fmax(fabs(n->s[1]), fabs(n->s[2]))) / 2;
            memset(n->bo, 0, sizeof n->bo); if (!b) memset(n->cm, 0, sizeof n->cm);
            groupsCm(); refresh(1); return 0; }
        break; }
    }
    return DefWindowProcW(h, m, wp, lp);
}
static LRESULT CALLBACK ViewProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_ERASEBKGND: { RECT r; GetClientRect(h, &r); HBRUSH b = CreateSolidBrush(H->color(JDH_C_PANEL)); FillRect((HDC)wp, &r, b); DeleteObject(b); return 1; }
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT r; GetClientRect(h, &r); SetBkMode(dc, TRANSPARENT); HGDIOBJ of = SelectObject(dc, FB); SetTextColor(dc, H->color(JDH_C_DIM));
        RECT t = {S(6) + S(66) * 3 + S(32), S(6), r.right - S(42), S(30)}; DrawTextW(dc, SRC[0] ? SRC : L"ModelList", -1, &t, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); SelectObject(dc, of); EndPaint(h, &ps); return 0; }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_ALL: case ID_ONE: ONLY = LOWORD(wp) == ID_ONE; btnText(); fitView(); InvalidateRect(PREV, NULL, FALSE); return 0;
        case ID_COL: COLV = !COLV; btnText(); InvalidateRect(PREV, NULL, FALSE); return 0;
        case ID_FULL: setFull(!FULL); return 0;
        case ID_CUBE: addShape(0); return 0; case ID_BALL: addShape(1); return 0; case ID_PLANE: addShape(2); return 0; case ID_POLY: addShape(3); return 0;
        case ID_GROUP: groupChecked(); return 0; case ID_UNGROUP: ungroupSel(); return 0; case ID_DEL: delSel(); return 0;
        case ID_COPY: doCopy(); return 0; case ID_PASTE: doPaste(); return 0; case ID_OPEN: fileDlg(0); return 0; case ID_SAVE: fileDlg(1); return 0;
        }
        break;
    case WM_NOTIFY: { NMHDR *nh = (NMHDR *)lp;
        if (nh->hwndFrom == TREE && nh->code == TVN_SELCHANGEDW) { NMTREEVIEWW *tv = (NMTREEVIEWW *)lp; if (tv->itemNew.hItem && tv->action != TVC_UNKNOWN) { SELN = (int)tv->itemNew.lParam; FACE = 0; if (ONLY) fitView(); propLoad(); InvalidateRect(PREV, NULL, FALSE); } }
        if (nh->hwndFrom == TREE && nh->code == TVN_KEYDOWN && ((NMTVKEYDOWN *)lp)->wVKey == VK_DELETE) { delSel(); return 0; } break; }
    }
    return DefWindowProcW(h, m, wp, lp);
}
static LRESULT CALLBACK SideProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    LRESULT r = CallWindowProcW(OLDSIDE, h, m, wp, lp);
    if (m == WM_SIZE && VW) layout();
    return r;
}
static void toggle(void *ud) { (void)ud; if (H->sideOn) H->sideOn(SIDE, !H->sideShown(SIDE)); }
static void undo(void) { if (!NU) return; NU--; NN = UNDO[NU].nn; if (NN > CAPN) { CAPN = NN; ND = realloc(ND, sizeof(Node) * CAPN); } memcpy(ND, UNDO[NU].n, sizeof(Node) * NN); free(UNDO[NU].n); if (SELN >= NN) SELN = NN - 1; refresh(1); }
static int onKey(UINT m, WPARAM wp, LPARAM lp, HWND to, void *ud) {   /* Ctrl+Z · Ctrl+C · Ctrl+V (이 사이드바 안에서만) */
    (void)lp; (void)ud; if (m != WM_KEYDOWN || !to || !VW || (to != VW && !IsChild(VW, to))) return 0;
    int ctl = GetKeyState(VK_CONTROL) < 0, edit = 0; { wchar_t cls[16]; GetClassNameW(to, cls, 16); edit = !_wcsicmp(cls, L"Edit"); }
    if (wp == 'Z' && ctl && GetKeyState(VK_SHIFT) >= 0) { if (edit && SendMessageW(to, EM_CANUNDO, 0, 0)) return 0; undo(); return 1; }
    if (wp == 'C' && ctl && !edit) { doCopy(); return 1; }
    if (wp == 'V' && ctl && !edit) { doPaste(); return 1; }
    if (wp == VK_DELETE && !edit) { delSel(); return 1; }
    return 0;
}

/* ---- Emulator 가 부름 (GetProcAddress) — 글 = 실행기 「model id」 의 답 (UTF-8 · 첫 줄 ok) · from = 보일 이름 ---- */
JDH_PLUGIN int modellist_open(const char *text, const wchar_t *from) {
    if (!H || !text) return 0;
    if (strncmp(text, "ok", 2)) return 0;
    _snwprintf(SRC, 200, T(L"FROM"), from ? from : L""); SRC[199] = 0;
    int n = loadText(text); if (H->sideOn) H->sideOn(SIDE, 1); layout(); InvalidateRect(VW, NULL, TRUE);
    if (n) selectNode(0);
    wchar_t lg[300]; _snwprintf(lg, 300, T(L"LOG_OPEN"), SRC, n); lg[299] = 0; H->log(lg);
    return n;
}
/* 다른 플러그인 · 시험: 코드 글 (UTF-8) → 노드 (지금 것을 바꿈) · 지금 노드 → 코드 (full 1 = 파일 꼴 · 돌려준 글은 modellist_free) */
JDH_PLUGIN int modellist_code_in(const char *code) { if (!H || !code) return 0; snap(); NN = 0; SELN = -1; int g = parseCode(code); afterParse(g, L"code"); return g; }
JDH_PLUGIN char *modellist_code_out(int full) { Buf b = {0}; emitAll(&b, full, NULL); return b.s; }
JDH_PLUGIN void modellist_free(void *p) { free(p); }

static void onEvent(int ev, const wchar_t *arg, void *ud) { (void)arg; (void)ud; if (ev == JDH_EV_THEME) { TreeView_SetBkColor(TREE, H->color(JDH_C_PANEL)); TreeView_SetTextColor(TREE, H->color(JDH_C_TEXT)); InvalidateRect(VW, NULL, TRUE); InvalidateRect(PROP, NULL, TRUE); InvalidateRect(PREV, NULL, FALSE); } }
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    if (h->api < 2 || !h->side) { if (h->log) h->log(L"[ModelList] 이 Dev. 에는 오른쪽 사이드바가 없습니다 (0.9.3c 부터)"); return 0; }
    H = h;
    { HDC d = GetDC(NULL); DPI = GetDeviceCaps(d, LOGPIXELSY); ReleaseDC(NULL, d); if (DPI < 96) DPI = 96; }
    FN = CreateFontW(-S(13), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    FB = CreateFontW(-S(13), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SIDE = h->side(L"ModelList", L"◆"); if (!SIDE) return 0;
    HINSTANCE hi = GetModuleHandleW(NULL);
    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof wc); wc.cbSize = sizeof wc; wc.lpfnWndProc = ViewProc; wc.hInstance = hi; wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = L"JBModelListView"; RegisterClassExW(&wc);
    wc.lpfnWndProc = PropProc; wc.lpszClassName = L"JBModelListProp"; RegisterClassExW(&wc);
    wc.lpfnWndProc = PrevProc; wc.lpszClassName = L"JBModelListPrev"; wc.style = CS_DBLCLKS; RegisterClassExW(&wc);
    VW = CreateWindowExW(0, L"JBModelListView", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 10, 10, SIDE, NULL, hi, NULL);
    static const wchar_t *BK[NB] = {L"", L"", L"", L"□", L"ADD_CUBE", L"ADD_BALL", L"ADD_PLANE", L"ADD_POLY", L"GROUP", L"UNGROUP", L"DEL", L"COPY", L"PASTE", L"OPEN", L"SAVE"};
    for (int k = 0; k < NB; k++) { BT[k] = CreateWindowExW(0, L"BUTTON", k >= 4 ? T(BK[k]) : BK[k], WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 0, 0, 10, 10, VW, (HMENU)(INT_PTR)(ID_ALL + k), hi, NULL); SendMessageW(BT[k], WM_SETFONT, (WPARAM)FN, FALSE); }
    TREE = CreateWindowExW(0, WC_TREEVIEWW, L"", WS_CHILD | WS_VISIBLE | TVS_HASLINES | TVS_LINESATROOT | TVS_HASBUTTONS | TVS_SHOWSELALWAYS | TVS_CHECKBOXES, 0, 0, 10, 10, VW, NULL, hi, NULL);
    PROP = CreateWindowExW(0, L"JBModelListProp", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 10, 10, VW, NULL, hi, NULL);
    PREV = CreateWindowExW(WS_EX_ACCEPTFILES, L"JBModelListPrev", L"", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, VW, NULL, hi, NULL);
    static const wchar_t *PK[8] = {L"P_ID", L"P_POS", L"P_ROT", L"P_SCALE", L"P_COLOR", L"P_BODY", L"P_BSIZE", L"P_CM"};
    for (int k = 0; k < 8; k++) { PL[k] = CreateWindowExW(0, L"STATIC", T(PK[k]), WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 10, 10, PROP, NULL, hi, NULL); SendMessageW(PL[k], WM_SETFONT, (WPARAM)FN, FALSE); }
    #define MKED(var, id) do { var = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 10, 10, PROP, (HMENU)(INT_PTR)(id), hi, NULL); SendMessageW(var, WM_SETFONT, (WPARAM)FN, FALSE); OLDED = (WNDPROC)SetWindowLongPtrW(var, GWLP_WNDPROC, (LONG_PTR)EdProc); } while (0)
    MKED(E_ID, ID_PID); for (int k = 0; k < 15; k++) MKED(E_V[k], ID_PV + k); MKED(E_COL, ID_PCOL); MKED(E_SIDES, ID_PSIDES);
    L_KIND = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT, 0, 0, 10, 10, PROP, NULL, hi, NULL); SendMessageW(L_KIND, WM_SETFONT, (WPARAM)FN, FALSE);
    B_PICK = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW, 0, 0, 10, 10, PROP, (HMENU)ID_PPICK, hi, NULL);
    C_FACE = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | CBS_DROPDOWNLIST, 0, 0, 10, 10, PROP, (HMENU)ID_PFACE, hi, NULL); SendMessageW(C_FACE, WM_SETFONT, (WPARAM)FN, FALSE);
    SendMessageW(C_FACE, CB_ADDSTRING, 0, (LPARAM)T(L"F_ALL")); for (int k = 1; k <= 6; k++) { wchar_t t[48]; _snwprintf(t, 48, T(L"F_N"), k); t[47] = 0; SendMessageW(C_FACE, CB_ADDSTRING, 0, (LPARAM)t); }
    C_BODY = CreateWindowExW(0, L"COMBOBOX", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | CBS_DROPDOWNLIST, 0, 0, 10, 10, PROP, (HMENU)ID_PBODY, hi, NULL); SendMessageW(C_BODY, WM_SETFONT, (WPARAM)FN, FALSE);
    SendMessageW(C_BODY, CB_ADDSTRING, 0, (LPARAM)T(L"B_NONE")); SendMessageW(C_BODY, CB_ADDSTRING, 0, (LPARAM)T(L"B_BOX")); SendMessageW(C_BODY, CB_ADDSTRING, 0, (LPARAM)T(L"B_BALL"));
    { HWND tip = CreateWindowExW(0, TOOLTIPS_CLASSW, NULL, WS_POPUP | TTS_ALWAYSTIP, 0, 0, 0, 0, VW, NULL, hi, NULL);
      struct { HWND w; const wchar_t *k; } tt[] = {{BT[3], L"TIP_FULL"}, {BT[8], L"TIP_GROUP"}, {BT[11], L"TIP_COPY"}, {BT[12], L"TIP_PASTE"}, {E_V[12], L"TIP_CM"}, {E_V[13], L"TIP_CM"}, {E_V[14], L"TIP_CM"}};
      for (unsigned k = 0; k < sizeof tt / sizeof tt[0]; k++) { TOOLINFOW ti; ZeroMemory(&ti, sizeof ti); ti.cbSize = sizeof ti; ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS; ti.hwnd = GetParent(tt[k].w); ti.uId = (UINT_PTR)tt[k].w; ti.lpszText = (LPWSTR)T(tt[k].k); SendMessageW(tip, TTM_ADDTOOLW, 0, (LPARAM)&ti); } }
    SendMessageW(TREE, WM_SETFONT, (WPARAM)FN, FALSE);
    TreeView_SetBkColor(TREE, h->color(JDH_C_PANEL)); TreeView_SetTextColor(TREE, h->color(JDH_C_TEXT));
    btnText(); propLoad();
    OLDSIDE = (WNDPROC)SetWindowLongPtrW(SIDE, GWLP_WNDPROC, (LONG_PTR)SideProc);
    layout();
    h->command(T(L"MENU"), L"Ctrl+Shift+M", toggle, NULL);
    h->on(onEvent, NULL);
    if (h->key) h->key(onKey, NULL);
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) { for (int k = 0; k < NU; k++) free(UNDO[k].n); free(ND); free(TB); DeleteObject(FN); DeleteObject(FB); }
