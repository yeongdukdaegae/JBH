// OfficeMaster — 워드 (.docx) · 엑셀 (.xlsx) · 파워포인트 (.pptx) 문서 만들기 (C · .jbx)
//   ofm.setDocx("docs", "report");      새 워드 문서 — 저장할 곳은 docs/report.docx (".docx" 는 빼도 붙여 줌 · 폴더 "" = 프로젝트 맨 위)
//     ofm.addTitle · addHeading · addText · addBullet · addNumber · addTable · addPageBreak   내용을 차례로 덧붙임
//   ofm.setXlsx("docs", "scores");      새 엑셀 통합 문서 — docs/scores.xlsx (첫 시트 "Sheet1")
//     ofm.addSheet · setCell · setNum · setFormula · addRow · setWidth · setFill   시트 · 칸
//   ofm.setPptx("docs", "deck");        새 파워포인트 — addTitleSlide · addSlide · addBullet · addSubBullet · addNumber · addText · addTable · addMarkdown
//   ofm.setFont · setSize · setBold · setItalic · setUnderline · setColor · setAlign · resetStyle   그 뒤에 넣는 글 (칸) 의 모양
//   저장: ofm.save();   — ofm.file 에 씀 (권한 files.write · 엔진 1.9.3 부터 · jdh_file_write)
//     PC 아무 곳에: var data call b = jaw.share(ofm.size);  ofm.writeTo(b);  jaw.saveExFile(b, "docx");   (저장 창 · 공유 버퍼에 파일 바이트를 채움)
//   값: ofm.file (저장할 경로) · ofm.size (지금 내용의 파일 바이트 수) · ofm.count (넣은 단락 · 표 · 칸 수) · ofm.row (엑셀: addRow 가 다음에 채울 행)
//
//   .docx · .xlsx · .pptx = ZIP (압축하지 않고 담음 · STORED) 안에 XML 몇 개 — 표준 Office Open XML
#include "jdh.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* ---- 늘어나는 글자 버퍼 ---- */
typedef struct { char *p; size_t n, cap; } SB;
static void sbPut(SB *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) {
        size_t c = b->cap ? b->cap : 4096; while (c < b->n + n + 1) c *= 2;
        char *q = (char *)realloc(b->p, c); if (!q) { jdh_error("OfficeMaster: 메모리가 모자랍니다"); return; }
        b->p = q; b->cap = c;
    }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void sbS(SB *b, const char *s) { sbPut(b, s, strlen(s)); }
static void sbF(SB *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void sbF(SB *b, const char *fmt, ...) {
    char t[1024]; va_list a; va_start(a, fmt); int n = vsnprintf(t, sizeof t, fmt, a); va_end(a);
    if (n > 0) sbPut(b, t, (size_t)n < sizeof t ? (size_t)n : sizeof t - 1);
}
static void sbFree(SB *b) { free(b->p); b->p = 0; b->n = b->cap = 0; }

/* XML 글자 — & < > " 를 바꾸고, XML 에 못 넣는 제어 문자는 버림 (\t \n 은 run 에서 따로) */
static void sbX(SB *b, const char *s, size_t n) {
    size_t i0 = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i]; const char *r = 0;
        if (c == '&') r = "&amp;"; else if (c == '<') r = "&lt;"; else if (c == '>') r = "&gt;"; else if (c == '"') r = "&quot;";
        else if (c < 0x20) r = "";
        if (r) { sbPut(b, s + i0, i - i0); sbS(b, r); i0 = i + 1; }
    }
    sbPut(b, s + i0, n - i0);
}

/* ---- 상태 ---- */
static int opened, mode, count, nlists, last;   /* mode: 1 = 워드 · 2 = 엑셀 · 3 = 파워포인트 */
   /* last: 바로 앞에 넣은 것 (0 그 밖 · 1 점 목록 · 2 번호 목록 · 3 표) — 번호 목록은 끊기면 1 부터 다시 */
static char file[600], title[256];
static SB body;
static char font[128], color[8], align[8], fill[8]; static int halfpt, bold, italic, underline;
static char docFont[128]; static int docHalfpt;   /* 문서 전체의 기본 글꼴 · 크기 (setDocFont · setDocSize) */
static unsigned char *zip; static int zipn, dirty = 1;

static void style0(void) { font[0] = color[0] = align[0] = fill[0] = 0; halfpt = bold = italic = underline = 0; }
static int need(const char *what, int want) {   /* want: 0 = 모두 · 1 = 워드만 · 2 = 엑셀만 · 3 = 파워포인트만 · 13 = 워드 · 파워포인트 */
    char m[300];
    static const char *NM[] = {"", "워드 (setDocx)", "엑셀 (setXlsx)", "파워포인트 (setPptx)"}, *SH[] = {"", "워드", "엑셀", "파워포인트"}, *OP[] = {"setDocx", "setDocx", "setXlsx", "setPptx"};
    if (!opened) snprintf(m, sizeof m, "OfficeMaster: %s 전에 먼저 ofm.%s(\"폴더\", \"이름\"); 으로 문서를 만드세요", what, OP[want >= 0 && want <= 3 ? want : 0]);
    else if (want == 13 && mode == 2) snprintf(m, sizeof m, "OfficeMaster: %s 는 워드 · 파워포인트 문서에서 씁니다 — 지금 문서는 엑셀 (%s) 입니다", what, file);
    else if (want && want != 13 && want != mode) snprintf(m, sizeof m, "OfficeMaster: %s 는 %s 문서에서만 씁니다 — 지금 문서는 %s (%s) 입니다", what, NM[want], SH[mode], file);
    else return 1;
    jdh_error(m); return 0;
}

/* 글 한 덩이 (run) — \n 은 줄 바꿈 · \t 는 탭 */
static void run(SB *b, const char *t, int forceBold) {
    sbS(b, "<w:r>");
    int B = bold || forceBold;
    if (font[0] || B || italic || color[0] || halfpt || underline) {
        sbS(b, "<w:rPr>");
        if (font[0]) { sbS(b, "<w:rFonts w:ascii=\""); sbX(b, font, strlen(font)); sbS(b, "\" w:hAnsi=\""); sbX(b, font, strlen(font)); sbS(b, "\" w:eastAsia=\""); sbX(b, font, strlen(font)); sbS(b, "\" w:cs=\""); sbX(b, font, strlen(font)); sbS(b, "\"/>"); }
        if (B) sbS(b, "<w:b/><w:bCs/>");
        if (italic) sbS(b, "<w:i/><w:iCs/>");
        if (color[0]) sbF(b, "<w:color w:val=\"%s\"/>", color);
        if (halfpt) sbF(b, "<w:sz w:val=\"%d\"/><w:szCs w:val=\"%d\"/>", halfpt, halfpt);
        if (underline) sbS(b, "<w:u w:val=\"single\"/>");
        sbS(b, "</w:rPr>");
    }
    const char *p = t;
    for (;;) {
        const char *q = p; while (*q && *q != '\n' && *q != '\t' && *q != '\r') q++;
        if (q > p) { sbS(b, "<w:t xml:space=\"preserve\">"); sbX(b, p, (size_t)(q - p)); sbS(b, "</w:t>"); }
        if (!*q) break;
        if (*q == '\n') sbS(b, "<w:br/>"); else if (*q == '\t') sbS(b, "<w:tab/>");
        p = q + 1;
    }
    sbS(b, "</w:r>");
}
/* 단락 하나 — 스타일 (없으면 NULL) · 목록 번호 (0 = 아님) */
static void para(SB *b, const char *styleId, int numId, const char *t, int forceBold) {
    sbS(b, "<w:p>");
    if (styleId || numId || align[0]) {
        sbS(b, "<w:pPr>");
        if (styleId) sbF(b, "<w:pStyle w:val=\"%s\"/>", styleId);
        if (numId) sbF(b, "<w:numPr><w:ilvl w:val=\"0\"/><w:numId w:val=\"%d\"/></w:numPr>", numId);
        if (align[0]) sbF(b, "<w:jc w:val=\"%s\"/>", align);
        sbS(b, "</w:pPr>");
    }
    if (*t) run(b, t, forceBold);
    sbS(b, "</w:p>");
}
static void added(int kind) { last = kind; count++; dirty = 1; }

/* ---- 명령 ---- */
static void xReset(void);
static void pReset(void);
typedef struct Slide_ Slide;
static Slide *pNew(int kind, const char *t, const char *sub);
static void pPara(int kind, const char *t, size_t n, int md);
static void pMarkdown(const char *md);
/* 저장할 경로 정하기 — 폴더 · 이름 (확장자 ext 는 빼도 붙여 줌) */
static int openFile(const char *cmd, const char *path, const char *name, const char *ext) {
    while (*name == ' ') name++;
    char m[400];
    if (!*name) { snprintf(m, sizeof m, "OfficeMaster: %s 의 이름이 비었습니다 (예: ofm.%s(\"docs\", \"report\");)", cmd, cmd); jdh_error(m); return 0; }
    if (strpbrk(name, "/\\:*?\"<>|")) { snprintf(m, sizeof m, "OfficeMaster: %s 의 이름에는 / \\ : * ? \" < > | 를 쓸 수 없습니다 — 폴더는 첫 번째 인자로 (받은 이름: \"%.200s\")", cmd, name); jdh_error(m); return 0; }
    char dir[400]; snprintf(dir, sizeof dir, "%s", path);
    for (char *c = dir; *c; c++) if (*c == '\\') *c = '/';
    char *d = dir; while (d[0] == '.' && d[1] == '/') d += 2; while (*d == '/') d++;
    size_t L = strlen(d); while (L && d[L - 1] == '/') d[--L] = 0;
    if (!strcmp(d, ".")) d[0] = 0;
    size_t nl = strlen(name), el = strlen(ext); int hasExt = nl >= el;
    for (size_t k = 0; hasExt && k < el; k++) hasExt = (name[nl - el + k] | 32) == ext[k];
    snprintf(file, sizeof file, "%s%s%s%s", d, *d ? "/" : "", name, hasExt ? "" : ext);
    snprintf(title, sizeof title, "%.*s", (int)(hasExt ? nl - el : nl), name);
    body.n = 0; if (body.p) body.p[0] = 0;
    xReset(); pReset();
    opened = 1; count = nlists = last = 0; dirty = 1; style0(); docFont[0] = 0; docHalfpt = 0;
    return 1;
}
JDH_COMMAND(setDocx, const char *path, const char *name) { if (openFile("setDocx", path, name, ".docx")) mode = 1; }
JDH_COMMAND(addTitle, const char *t) { if (opened && mode == 3) { if (pNew(1, t, "")) count++; return; } if (!need("addTitle", 1)) return; para(&body, "Title", 0, t, 0); added(0); }
JDH_COMMAND(addHeading, const char *t, int level) {
    if (!need("addHeading", 1)) return;
    if (level < 1) level = 1;
    if (level > 6) level = 6;
    char s[16]; snprintf(s, sizeof s, "Heading%d", level); para(&body, s, 0, t, 0); added(0);
}
JDH_COMMAND(addText, const char *t) { if (opened && mode == 3) { pPara(0, t, strlen(t), 0); return; } if (!need("addText", 1)) return; para(&body, NULL, 0, t, 0); added(0); }
JDH_COMMAND(addBullet, const char *t) { if (opened && mode == 3) { pPara(1, t, strlen(t), 0); return; } if (!need("addBullet", 1)) return; para(&body, "ListParagraph", 1, t, 0); added(1); }
JDH_COMMAND(addNumber, const char *t) {
    if (opened && mode == 3) { pPara(2, t, strlen(t), 0); return; }
    if (!need("addNumber", 1)) return;
    if (last != 2) nlists++;   /* 새 번호 목록 — 1 부터 */
    para(&body, "ListParagraph", 1 + nlists, t, 0); added(2);
}
JDH_COMMAND(addPageBreak, void) { if (!need("addPageBreak", 1)) return; sbS(&body, "<w:p><w:r><w:br w:type=\"page\"/></w:r></w:p>"); added(0); }

/* ---- 표: compound (JSON) [[칸, 칸, …], …] — 칸은 글자 · 숫자 · true/false · null (빈 칸) ---- */
typedef struct { char **c; int n; } Row;
static const char *jws(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; return p; }
static const char *jskip(const char *p) {   /* 값 하나를 건너뜀 (틀리면 NULL) */
    p = jws(p);
    if (*p == '"') { for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++; return *p ? p + 1 : NULL; }
    if (*p == '[' || *p == '{') {
        char cl = *p == '[' ? ']' : '}'; p = jws(p + 1);
        if (*p == cl) return p + 1;
        for (;;) { p = jskip(p); if (!p) return NULL; p = jws(p); if (*p == ':') { p = jskip(p + 1); if (!p) return NULL; p = jws(p); } if (*p == ',') { p++; continue; } return *p == cl ? p + 1 : NULL; }
    }
    const char *q = p; while (*q && *q != ',' && *q != ']' && *q != '}' && *q != ' ' && *q != '\t' && *q != '\n' && *q != '\r') q++;
    return q > p ? q : NULL;
}
static void putU8(SB *o, unsigned u) {
    char t[4]; int n;
    if (u < 0x80) { t[0] = (char)u; n = 1; }
    else if (u < 0x800) { t[0] = (char)(0xC0 | u >> 6); t[1] = (char)(0x80 | (u & 63)); n = 2; }
    else if (u < 0x10000) { t[0] = (char)(0xE0 | u >> 12); t[1] = (char)(0x80 | (u >> 6 & 63)); t[2] = (char)(0x80 | (u & 63)); n = 3; }
    else { t[0] = (char)(0xF0 | u >> 18); t[1] = (char)(0x80 | (u >> 12 & 63)); t[2] = (char)(0x80 | (u >> 6 & 63)); t[3] = (char)(0x80 | (u & 63)); n = 4; }
    sbPut(o, t, (size_t)n);
}
static unsigned hex4(const char *p) { unsigned v = 0; for (int i = 0; i < 4; i++) { char c = p[i]; v = v * 16 + (unsigned)(c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0); } return v; }
/* 값 → 글 · kind: 0 = 글자 · 1 = 숫자 · 2 = true/false · 3 = null · 4 = 그 밖 ([ ] · { } 는 JSON 그대로) */
static char *jval(const char *p, const char *e, int *kind) {
    SB o = {0}; p = jws(p); int k = 4;
    if (*p == '"') { k = 0;
        for (p++; p < e && *p != '"'; p++) {
            if (*p != '\\') { sbPut(&o, p, 1); continue; }
            p++;
            switch (*p) {
            case 'n': sbS(&o, "\n"); break; case 't': sbS(&o, "\t"); break; case 'r': break;
            case 'b': case 'f': break;
            case 'u': if (e - p >= 5) { unsigned u = hex4(p + 1); p += 4;
                        if (u >= 0xD800 && u < 0xDC00 && p[1] == '\\' && p[2] == 'u') { unsigned l = hex4(p + 3); if (l >= 0xDC00 && l < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00); p += 6; } }
                        putU8(&o, u); } break;
            default: sbPut(&o, p, 1);
            }
        }
    } else if (!strncmp(p, "null", 4)) { k = 3; sbS(&o, ""); }
    else if (!strncmp(p, "true", 4)) { k = 2; sbS(&o, "1"); }
    else if (!strncmp(p, "false", 5)) { k = 2; sbS(&o, "0"); }
    else {   /* 숫자 · [ ] 는 그대로 */
        const char *q = e; while (q > p && (q[-1] == ' ' || q[-1] == '\n' || q[-1] == '\r' || q[-1] == '\t')) q--; sbPut(&o, p, (size_t)(q - p));
        if (o.p) { char *x; strtod(o.p, &x); if (x != o.p && !*x && (*o.p == '-' || (*o.p >= '0' && *o.p <= '9'))) k = 1; }
    }
    if (!o.p) sbS(&o, "");
    if (kind) *kind = k;
    return o.p;
}
static char *cellText(const char *p, const char *e) { return jval(p, e, NULL); }   /* 값 → 칸의 글 */
/* 표 내보내기 — rows[nr] (줄마다 칸 n 개) · 칸 수 = cols · 다 쓴 칸은 풀어 줌 */
static void tableOut(Row *rows, int nr, int cols, int header) {
    int tw = 9026, cw = tw / cols;   /* A4 · 여백 2.54cm 의 글 너비 (twip) 를 칸 수로 나눔 */
    sbF(&body, "<w:tbl><w:tblPr><w:tblStyle w:val=\"TableGrid\"/><w:tblW w:w=\"%d\" w:type=\"dxa\"/><w:tblLook w:val=\"04A0\" w:firstRow=\"%d\" w:lastRow=\"0\" w:firstColumn=\"0\" w:lastColumn=\"0\" w:noHBand=\"0\" w:noVBand=\"1\"/></w:tblPr><w:tblGrid>", tw, header ? 1 : 0);
    for (int c = 0; c < cols; c++) sbF(&body, "<w:gridCol w:w=\"%d\"/>", cw);
    sbS(&body, "</w:tblGrid>");
    for (int r = 0; r < nr; r++) {
        sbS(&body, "<w:tr>");
        if (r == 0 && header) sbS(&body, "<w:trPr><w:tblHeader/></w:trPr>");
        for (int c = 0; c < cols; c++) {
            sbF(&body, "<w:tc><w:tcPr><w:tcW w:w=\"%d\" w:type=\"dxa\"/>%s</w:tcPr>", cw, r == 0 && header ? "<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"D9E2F3\"/>" : "");
            para(&body, NULL, 0, c < rows[r].n ? rows[r].c[c] : "", r == 0 && header);
            sbS(&body, "</w:tc>");
        }
        sbS(&body, "</w:tr>");
    }
    sbS(&body, "</w:tbl>");
    for (int r = 0; r < nr; r++) { for (int c = 0; c < rows[r].n; c++) free(rows[r].c[c]); free(rows[r].c); }
    free(rows);
}
static void pTable(Row *rows, int nr, int cols, int header);
JDH_COMMAND(addTable, const char *json, int header) {
    if (!need("addTable", 13)) return;
    const char *p = jws(json);
    if (*p != '[') { jdh_error("OfficeMaster: addTable 은 [[\"칸\", \"칸\"], [1, 2]] 꼴의 compound 를 받습니다"); return; }
    Row *rows = 0; int nr = 0, cols = 0;
    p = jws(p + 1);
    while (*p && *p != ']') {
        Row r = {0, 0};
        if (*p == '[') {   /* 줄 하나 */
            p = jws(p + 1);
            while (*p && *p != ']') {
                const char *e = jskip(p); if (!e) break;
                r.c = (char **)realloc(r.c, sizeof(char *) * (size_t)(r.n + 1)); r.c[r.n++] = cellText(p, e);
                p = jws(e); if (*p == ',') p = jws(p + 1);
            }
            if (*p == ']') p++;
        } else {   /* 줄이 아닌 값 = 칸 하나짜리 줄 */
            const char *e = jskip(p); if (!e) break;
            r.c = (char **)malloc(sizeof(char *)); r.c[0] = cellText(p, e); r.n = 1; p = e;
        }
        rows = (Row *)realloc(rows, sizeof(Row) * (size_t)(nr + 1)); rows[nr++] = r; if (r.n > cols) cols = r.n;
        p = jws(p); if (*p == ',') p = jws(p + 1);
    }
    if (!nr || !cols) { free(rows); jdh_error("OfficeMaster: addTable 에 넣을 줄이 없습니다 (예: [[\"이름\", \"점수\"], [\"lee\", 90]])"); return; }
    if (mode == 3) { pTable(rows, nr, cols, header); return; }
    tableOut(rows, nr, cols, header);
    added(3);
}

/* ---- 마크다운 → 워드 (Claude 같은 AI 의 답을 그대로 넣기) ----
 *   # ~ ###### 제목 (Heading1 ~ 6) · - * • 점 목록 · 1. 번호 목록 · | 칸 | 칸 | 표 (첫 줄 = 머리) · 빈 줄 = 단락 나눔
 *   **굵게** · `코드` (따옴표만 뺌) · --- 와 ``` 줄은 건너뜀 · > 인용은 기울임 단락 */
static void mdRuns(SB *b, const char *t, size_t n, int forceBold) {   /* ** 로 굵기를 바꾸며 run 을 냄 */
    char *buf = (char *)malloc(n + 1); size_t k = 0; int on = 0;
    for (size_t i = 0; i <= n; i++) {
        int star2 = i + 1 < n && t[i] == '*' && t[i + 1] == '*';
        if (i == n || star2) {
            buf[k] = 0; if (k) run(b, buf, forceBold || on); k = 0;
            if (star2) { on = !on; i++; }
            continue;
        }
        if (t[i] == '`') continue;
        buf[k++] = t[i];
    }
    free(buf);
}
static void mdPara(const char *styleId, int numId, const char *t, size_t n, int italicOn) {
    sbS(&body, "<w:p>");
    if (styleId || numId || align[0]) {
        sbS(&body, "<w:pPr>");
        if (styleId) sbF(&body, "<w:pStyle w:val=\"%s\"/>", styleId);
        if (numId) sbF(&body, "<w:numPr><w:ilvl w:val=\"0\"/><w:numId w:val=\"%d\"/></w:numPr>", numId);
        if (align[0]) sbF(&body, "<w:jc w:val=\"%s\"/>", align);
        sbS(&body, "</w:pPr>");
    }
    int was = italic; if (italicOn) italic = 1;
    mdRuns(&body, t, n, 0);
    italic = was;
    sbS(&body, "</w:p>");
}
static char *mdCell(const char *p, size_t n) {   /* 칸 글 — 앞뒤 빈칸 · ** · ` 를 뺌 */
    while (n && (*p == ' ' || *p == '\t')) { p++; n--; }
    while (n && (p[n - 1] == ' ' || p[n - 1] == '\t')) n--;
    char *o = (char *)malloc(n + 1); size_t k = 0;
    for (size_t i = 0; i < n; i++) { if (p[i] == '`') continue; if (p[i] == '*' && i + 1 < n && p[i + 1] == '*') { i++; continue; } o[k++] = p[i]; }
    o[k] = 0; return o;
}
static int mdIsSep(const char *l, size_t n) {   /* |---|:--:| 줄 */
    int dash = 0;
    for (size_t i = 0; i < n; i++) { char c = l[i]; if (c == '-') dash = 1; else if (c != '|' && c != ':' && c != ' ' && c != '\t') return 0; }
    return dash;
}
JDH_COMMAND(addMarkdown, const char *md) {
    if (!need("addMarkdown", 13)) return;
    if (mode == 3) { pMarkdown(md); return; }
    SB para0 = {0};   /* 이어지는 글 줄을 모은 단락 */
    Row *rows = 0; int nr = 0, cols = 0;
    int inCode = 0;
    const char *p = md;
#define FLUSH_P() do { if (para0.n) { mdPara(NULL, 0, para0.p, para0.n, 0); added(0); para0.n = 0; } } while (0)
#define FLUSH_T() do { if (nr) { tableOut(rows, nr, cols, 1); rows = 0; nr = cols = 0; added(3); } } while (0)
    while (*p) {
        const char *e = strchr(p, '\n'); size_t n = e ? (size_t)(e - p) : strlen(p);
        const char *l = p; size_t ln = n;
        if (ln && l[ln - 1] == '\r') ln--;
        p = e ? e + 1 : p + n;
        size_t ind = 0; while (ind < ln && (l[ind] == ' ' || l[ind] == '\t')) ind++;
        const char *t = l + ind; size_t tn = ln - ind;
        if (tn >= 3 && !strncmp(t, "```", 3)) { inCode = !inCode; FLUSH_P(); FLUSH_T(); continue; }
        if (inCode) { FLUSH_T(); if (para0.n) { sbS(&para0, "\n"); } sbPut(&para0, t, tn); continue; }
        if (!tn) { FLUSH_P(); FLUSH_T(); continue; }
        if (t[0] == '|') {   /* 표 줄 */
            FLUSH_P();
            if (mdIsSep(t, tn)) continue;
            Row r = {0, 0};
            const char *c = t + 1, *end = t + tn;
            if (end > c && end[-1] == '|') end--;
            while (c <= end) {
                const char *bar = c; while (bar < end && *bar != '|') bar++;
                r.c = (char **)realloc(r.c, sizeof(char *) * (size_t)(r.n + 1)); r.c[r.n++] = mdCell(c, (size_t)(bar - c));
                if (bar >= end) break;
                c = bar + 1;
            }
            rows = (Row *)realloc(rows, sizeof(Row) * (size_t)(nr + 1)); rows[nr++] = r; if (r.n > cols) cols = r.n;
            continue;
        }
        FLUSH_T();
        int h = 0; while (h < (int)tn && t[h] == '#') h++;
        if (h >= 1 && h <= 6 && h < (int)tn && t[h] == ' ') {
            FLUSH_P();
            const char *x = t + h; size_t xn = tn - (size_t)h; while (xn && *x == ' ') { x++; xn--; }
            while (xn && (x[xn - 1] == '#' || x[xn - 1] == ' ')) xn--;
            char st[16]; snprintf(st, sizeof st, "Heading%d", h); mdPara(st, 0, x, xn, 0); added(0); continue;
        }
        if ((tn >= 3 && (!strncmp(t, "---", 3) || !strncmp(t, "***", 3) || !strncmp(t, "___", 3))) && strspn(t, "-*_ ") == tn) { FLUSH_P(); continue; }
        if (tn >= 2 && (t[0] == '-' || t[0] == '*' || t[0] == '+') && t[1] == ' ') { FLUSH_P(); mdPara("ListParagraph", 1, t + 2, tn - 2, 0); added(1); continue; }
        if (tn >= 4 && !strncmp(t, "\xE2\x80\xA2", 3) && t[3] == ' ') { FLUSH_P(); mdPara("ListParagraph", 1, t + 4, tn - 4, 0); added(1); continue; }
        size_t dg = 0; while (dg < tn && t[dg] >= '0' && t[dg] <= '9') dg++;
        if (dg && dg < 4 && dg + 1 < tn && (t[dg] == '.' || t[dg] == ')') && t[dg + 1] == ' ') {
            FLUSH_P();
            if (last != 2) nlists++;
            mdPara("ListParagraph", 1 + nlists, t + dg + 2, tn - dg - 2, 0); added(2); continue;
        }
        if (t[0] == '>') { FLUSH_P(); size_t s0 = tn > 1 && t[1] == ' ' ? 2 : 1; mdPara(NULL, 0, t + s0, tn - s0, 1); added(0); continue; }
        if (para0.n) sbS(&para0, " ");
        sbPut(&para0, t, tn);
    }
    FLUSH_P(); FLUSH_T();
#undef FLUSH_P
#undef FLUSH_T
    sbFree(&para0);
}

/* ---- 글 모양 (그 뒤에 넣는 것부터) ---- */
JDH_COMMAND(setFont, const char *f) { snprintf(font, sizeof font, "%s", f); }
JDH_COMMAND(setSize, double pt) {
    if (pt != 0 && (pt < 1 || pt > 1638)) { char m[200]; snprintf(m, sizeof m, "OfficeMaster: setSize 는 1 ~ 1638 (pt) 입니다 · 0 = 기본 (받은 값: %g)", pt); jdh_error(m); return; }
    halfpt = (int)(pt * 2 + 0.5);
}
JDH_COMMAND(setBold, int on) { bold = on != 0; }
JDH_COMMAND(setItalic, int on) { italic = on != 0; }
JDH_COMMAND(setUnderline, int on) { underline = on != 0; }
JDH_COMMAND(setColor, const char *c) {
    const char *h = c; if (*h == '#') h++;
    size_t n = strlen(h); int ok = n == 3 || n == 6;
    for (size_t i = 0; ok && i < n; i++) { char x = h[i]; ok = (x >= '0' && x <= '9') || ((x | 32) >= 'a' && (x | 32) <= 'f'); }
    if (!*c) { color[0] = 0; return; }
    if (!ok) { char m[200]; snprintf(m, sizeof m, "OfficeMaster: setColor 는 \"#rgb\" · \"#rrggbb\" 꼴입니다 (받은 값: \"%.60s\")", c); jdh_error(m); return; }
    if (n == 3) snprintf(color, sizeof color, "%c%c%c%c%c%c", h[0], h[0], h[1], h[1], h[2], h[2]); else snprintf(color, sizeof color, "%s", h);
    for (char *x = color; *x; x++) if (*x >= 'a' && *x <= 'f') *x -= 32;
}
JDH_COMMAND(setAlign, const char *a) {
    if (!*a || !strcmp(a, "left")) align[0] = 0;
    else if (!strcmp(a, "center")) strcpy(align, "center");
    else if (!strcmp(a, "right")) strcpy(align, "right");
    else if (!strcmp(a, "justify")) strcpy(align, "both");
    else { char m[200]; snprintf(m, sizeof m, "OfficeMaster: setAlign 은 \"left\" · \"center\" · \"right\" · \"justify\" 중 하나입니다 (받은 값: \"%.60s\")", a); jdh_error(m); }
}
JDH_COMMAND(resetStyle, void) { style0(); }
/* 문서 전체의 기본 글꼴 · 크기 — 제목 · 표 · 목록까지 (예: 명조체 "바탕" · "나눔명조" · 고딕 "맑은 고딕") · "" = 기본 */
JDH_COMMAND(setDocFont, const char *f) { if (!need("setDocFont", 13)) return; snprintf(docFont, sizeof docFont, "%s", f); dirty = 1; }
JDH_COMMAND(setDocSize, double pt) {
    if (!need("setDocSize", 13)) return;
    if (pt < 6 || pt > 72) { jdh_error("OfficeMaster: setDocSize 는 6 ~ 72 (포인트) 입니다"); return; }
    docHalfpt = (int)(pt * 2 + 0.5); dirty = 1;
}

/* ---- .docx 묶기 (ZIP · STORED) ---- */
static unsigned crcT[256];
static unsigned crc32_(const unsigned char *p, size_t n) {
    if (!crcT[1]) for (unsigned i = 0; i < 256; i++) { unsigned c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crcT[i] = c; }
    unsigned c = 0xFFFFFFFFu; for (size_t i = 0; i < n; i++) c = crcT[(c ^ p[i]) & 255] ^ (c >> 8); return c ^ 0xFFFFFFFFu;
}
static void le16(SB *b, unsigned v) { char t[2] = {(char)(v & 255), (char)(v >> 8 & 255)}; sbPut(b, t, 2); }
static void le32(SB *b, unsigned v) { char t[4] = {(char)(v & 255), (char)(v >> 8 & 255), (char)(v >> 16 & 255), (char)(v >> 24 & 255)}; sbPut(b, t, 4); }
typedef struct { const char *name; SB data; unsigned crc, off; } Ent;

static const char *CT =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
    "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
    "<Default Extension=\"xml\" ContentType=\"application/xml\"/>"
    "<Override PartName=\"/word/document.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml\"/>"
    "<Override PartName=\"/word/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.styles+xml\"/>"
    "<Override PartName=\"/word/numbering.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml.numbering+xml\"/>"
    "<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>"
    "</Types>";
static const char *RELS =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"word/document.xml\"/>"
    "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/>"
    "</Relationships>";
static const char *DOCRELS =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
    "<Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>"
    "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/numbering\" Target=\"numbering.xml\"/>"
    "</Relationships>";
#define HSTYLE(n, sz, extra) \
    "<w:style w:type=\"paragraph\" w:styleId=\"Heading" #n "\"><w:name w:val=\"heading " #n "\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/><w:uiPriority w:val=\"9\"/><w:qFormat/>" \
    "<w:pPr><w:keepNext/><w:keepLines/><w:spacing w:before=\"240\" w:after=\"80\"/><w:outlineLvl w:val=\"" #extra "\"/></w:pPr>" \
    "<w:rPr><w:b/><w:bCs/><w:color w:val=\"1F3864\"/><w:sz w:val=\"" #sz "\"/><w:szCs w:val=\"" #sz "\"/></w:rPr></w:style>"
static const char *STYLES =
    "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
    "<w:styles xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
    "<w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"Calibri\" w:hAnsi=\"Calibri\" w:eastAsia=\"Malgun Gothic\" w:cs=\"Calibri\"/>"
    "<w:sz w:val=\"22\"/><w:szCs w:val=\"22\"/><w:lang w:val=\"ko-KR\" w:eastAsia=\"ko-KR\" w:bidi=\"ar-SA\"/></w:rPr></w:rPrDefault>"
    "<w:pPrDefault><w:pPr><w:spacing w:after=\"160\" w:line=\"259\" w:lineRule=\"auto\"/></w:pPr></w:pPrDefault></w:docDefaults>"
    "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/><w:qFormat/></w:style>"
    "<w:style w:type=\"paragraph\" w:styleId=\"Title\"><w:name w:val=\"Title\"/><w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/><w:uiPriority w:val=\"10\"/><w:qFormat/>"
    "<w:pPr><w:spacing w:after=\"240\"/></w:pPr><w:rPr><w:b/><w:bCs/><w:kern w:val=\"28\"/><w:sz w:val=\"56\"/><w:szCs w:val=\"56\"/></w:rPr></w:style>"
    HSTYLE(1, 36, 0) HSTYLE(2, 30, 1) HSTYLE(3, 26, 2) HSTYLE(4, 24, 3) HSTYLE(5, 22, 4) HSTYLE(6, 22, 5)
    "<w:style w:type=\"paragraph\" w:styleId=\"ListParagraph\"><w:name w:val=\"List Paragraph\"/><w:basedOn w:val=\"Normal\"/><w:uiPriority w:val=\"34\"/><w:qFormat/>"
    "<w:pPr><w:spacing w:after=\"60\"/><w:ind w:left=\"720\"/><w:contextualSpacing/></w:pPr></w:style>"
    "<w:style w:type=\"character\" w:default=\"1\" w:styleId=\"DefaultParagraphFont\"><w:name w:val=\"Default Paragraph Font\"/><w:uiPriority w:val=\"1\"/><w:semiHidden/></w:style>"
    "<w:style w:type=\"table\" w:default=\"1\" w:styleId=\"TableNormal\"><w:name w:val=\"Normal Table\"/><w:uiPriority w:val=\"99\"/><w:semiHidden/>"
    "<w:tblPr><w:tblInd w:w=\"0\" w:type=\"dxa\"/><w:tblCellMar><w:top w:w=\"0\" w:type=\"dxa\"/><w:left w:w=\"108\" w:type=\"dxa\"/><w:bottom w:w=\"0\" w:type=\"dxa\"/><w:right w:w=\"108\" w:type=\"dxa\"/></w:tblCellMar></w:tblPr></w:style>"
    "<w:style w:type=\"table\" w:styleId=\"TableGrid\"><w:name w:val=\"Table Grid\"/><w:basedOn w:val=\"TableNormal\"/><w:uiPriority w:val=\"39\"/>"
    "<w:pPr><w:spacing w:before=\"40\" w:after=\"40\" w:line=\"240\" w:lineRule=\"auto\"/></w:pPr>"
    "<w:tblPr><w:tblBorders><w:top w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/><w:left w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/>"
    "<w:bottom w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/><w:right w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/>"
    "<w:insideH w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/><w:insideV w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"auto\"/></w:tblBorders></w:tblPr></w:style>"
    "</w:styles>";

/* ZIP (STORED) 로 묶어 zip · zipn 에 — 넣은 것은 비움 */
static void zipUp(Ent *E, int ne) {
    SB z = {0};
    for (int i = 0; i < ne; i++) {
        E[i].crc = crc32_((const unsigned char *)E[i].data.p, E[i].data.n); E[i].off = (unsigned)z.n;
        unsigned nl = (unsigned)strlen(E[i].name), sz = (unsigned)E[i].data.n;
        le32(&z, 0x04034b50); le16(&z, 20); le16(&z, 0); le16(&z, 0); le16(&z, 0); le16(&z, 0x21);
        le32(&z, E[i].crc); le32(&z, sz); le32(&z, sz); le16(&z, nl); le16(&z, 0);
        sbPut(&z, E[i].name, nl); sbPut(&z, E[i].data.p, sz);
    }
    unsigned cd = (unsigned)z.n;
    for (int i = 0; i < ne; i++) {
        unsigned nl = (unsigned)strlen(E[i].name), sz = (unsigned)E[i].data.n;
        le32(&z, 0x02014b50); le16(&z, 20); le16(&z, 20); le16(&z, 0); le16(&z, 0); le16(&z, 0); le16(&z, 0x21);
        le32(&z, E[i].crc); le32(&z, sz); le32(&z, sz); le16(&z, nl); le16(&z, 0); le16(&z, 0); le16(&z, 0); le16(&z, 0); le32(&z, 0); le32(&z, E[i].off);
        sbPut(&z, E[i].name, nl);
    }
    unsigned cdn = (unsigned)z.n - cd;
    le32(&z, 0x06054b50); le16(&z, 0); le16(&z, 0); le16(&z, (unsigned)ne); le16(&z, (unsigned)ne); le32(&z, cdn); le32(&z, cd); le16(&z, 0);
    for (int i = 0; i < ne; i++) sbFree(&E[i].data);
    free(zip); zip = (unsigned char *)z.p; zipn = (int)z.n; dirty = 0;
}
static void coreXml(SB *c) {
    sbS(c, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<cp:coreProperties xmlns:cp=\"http://schemas.openxmlformats.org/package/2006/metadata/core-properties\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:title>");
    sbX(c, title, strlen(title)); sbS(c, "</dc:title><dc:creator>JawBreaker OfficeMaster</dc:creator></cp:coreProperties>");
}
static void buildDocx(void) {
    Ent E[7] = {{"[Content_Types].xml"}, {"_rels/.rels"}, {"docProps/core.xml"}, {"word/_rels/document.xml.rels"}, {"word/document.xml"}, {"word/styles.xml"}, {"word/numbering.xml"}};
    sbS(&E[0].data, CT); sbS(&E[1].data, RELS); sbS(&E[3].data, DOCRELS);
    {   /* 기본 글꼴 · 크기를 바꾼 styles.xml */
        const char *st = STYLES, *f0 = strstr(st, "<w:rFonts "), *f1 = f0 ? strstr(f0, "/>") + 2 : NULL;
        const char *z0 = strstr(st, "<w:sz w:val=\"22\"/><w:szCs w:val=\"22\"/>"), *z1 = z0 ? z0 + strlen("<w:sz w:val=\"22\"/><w:szCs w:val=\"22\"/>") : NULL;
        SB *y = &E[5].data;
        if ((docFont[0] || docHalfpt) && f0 && z0 && z0 >= f1) {
            sbPut(y, st, (size_t)(f0 - st));
            if (docFont[0]) { sbS(y, "<w:rFonts w:ascii=\""); sbX(y, docFont, strlen(docFont)); sbS(y, "\" w:hAnsi=\""); sbX(y, docFont, strlen(docFont)); sbS(y, "\" w:eastAsia=\""); sbX(y, docFont, strlen(docFont)); sbS(y, "\" w:cs=\""); sbX(y, docFont, strlen(docFont)); sbS(y, "\"/>"); }
            else sbPut(y, f0, (size_t)(f1 - f0));
            sbPut(y, f1, (size_t)(z0 - f1));
            if (docHalfpt) sbF(y, "<w:sz w:val=\"%d\"/><w:szCs w:val=\"%d\"/>", docHalfpt, docHalfpt); else sbPut(y, z0, (size_t)(z1 - z0));
            sbS(y, z1);
        } else sbS(y, STYLES);
    }
    coreXml(&E[2].data);
    SB *d = &E[4].data;
    sbS(d, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<w:document xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><w:body>");
    if (body.n) sbPut(d, body.p, body.n);
    if (!body.n || last == 3) sbS(d, "<w:p/>");   /* 빈 문서 · 표로 끝나면 빈 단락 (Word 가 바라는 꼴) */
    sbS(d, "<w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/><w:pgMar w:top=\"1440\" w:right=\"1440\" w:bottom=\"1440\" w:left=\"1440\" w:header=\"851\" w:footer=\"992\" w:gutter=\"0\"/></w:sectPr></w:body></w:document>");
    SB *n = &E[6].data;
    sbS(n, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<w:numbering xmlns:w=\"http://schemas.openxmlformats.org/wordprocessingml/2006/main\">"
           "<w:abstractNum w:abstractNumId=\"0\"><w:multiLevelType w:val=\"singleLevel\"/><w:lvl w:ilvl=\"0\"><w:start w:val=\"1\"/><w:numFmt w:val=\"bullet\"/><w:lvlText w:val=\"\xE2\x80\xA2\"/><w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"720\" w:hanging=\"360\"/></w:pPr></w:lvl></w:abstractNum>"
           "<w:abstractNum w:abstractNumId=\"1\"><w:multiLevelType w:val=\"singleLevel\"/><w:lvl w:ilvl=\"0\"><w:start w:val=\"1\"/><w:numFmt w:val=\"decimal\"/><w:lvlText w:val=\"%1.\"/><w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"720\" w:hanging=\"360\"/></w:pPr></w:lvl></w:abstractNum>"
           "<w:num w:numId=\"1\"><w:abstractNumId w:val=\"0\"/></w:num>");
    for (int i = 1; i <= nlists; i++) sbF(n, "<w:num w:numId=\"%d\"><w:abstractNumId w:val=\"1\"/><w:lvlOverride w:ilvl=\"0\"><w:startOverride w:val=\"1\"/></w:lvlOverride></w:num>", 1 + i);
    sbS(n, "</w:numbering>");

    zipUp(E, 7);
}

/* ==== 엑셀 (.xlsx) ==== */
typedef struct { int r, c, kind, xf; char *v; } XCell;   /* kind: 0 글자 · 1 숫자 · 2 참/거짓 · 3 수식 */
typedef struct { int c; double w; } XCol;
typedef struct { char name[128]; XCell *cells; int n, cap, maxRow; XCol *cols; int ncols; } Sheet;
typedef struct { char font[128], color[8]; int hp, b, i, u; } XFont;
typedef struct { int font, fill, wrap; char align[8]; } XXf;
static Sheet *sheets; static int nsheets, cur;
static XFont *xfonts; static int nxfonts;
static char (*xfills)[8]; static int nxfills;   /* 0 · 1 은 엑셀이 바라는 none · gray125 자리 */
static XXf *xxfs; static int nxxfs;

static void xReset(void) {
    for (int s = 0; s < nsheets; s++) { for (int i = 0; i < sheets[s].n; i++) free(sheets[s].cells[i].v); free(sheets[s].cells); free(sheets[s].cols); }
    free(sheets); sheets = 0; nsheets = cur = 0;
    free(xfonts); xfonts = (XFont *)calloc(1, sizeof(XFont)); nxfonts = 1;
    free(xfills); xfills = (char (*)[8])calloc(2, 8); nxfills = 2;
    free(xxfs); xxfs = (XXf *)calloc(1, sizeof(XXf)); nxxfs = 1;
}
/* 시트 이름: 1 ~ 31자 · [ ] : * ? / \ 없음 · 겹치지 않음 */
static int sheetNameOk(const char *nm, char *why, int wn) {
    size_t L = 0; for (const unsigned char *u = (const unsigned char *)nm; *u; u++) if ((*u & 0xC0) != 0x80) L++;
    if (!L || L > 31) { snprintf(why, (size_t)wn, "시트 이름은 1 ~ 31 글자입니다 (받은 값: \"%.60s\")", nm); return 0; }
    if (strpbrk(nm, "[]:*?/\\")) { snprintf(why, (size_t)wn, "시트 이름에는 [ ] : * ? / \\ 를 쓸 수 없습니다 (받은 값: \"%.60s\")", nm); return 0; }
    if (nm[0] == '\'' || nm[strlen(nm) - 1] == '\'') { snprintf(why, (size_t)wn, "시트 이름은 ' 로 시작하거나 끝날 수 없습니다 (받은 값: \"%.60s\")", nm); return 0; }
    for (int s = 0; s < nsheets; s++) {
        const char *a = sheets[s].name, *b = nm; while (*a && *b && ((*a >= 'A' && *a <= 'Z' ? *a | 32 : *a) == (*b >= 'A' && *b <= 'Z' ? *b | 32 : *b))) { a++; b++; }
        if (!*a && !*b) { snprintf(why, (size_t)wn, "같은 이름의 시트가 이미 있습니다: \"%.60s\"", nm); return 0; }
    }
    return 1;
}
static void newSheet(const char *nm) {
    sheets = (Sheet *)realloc(sheets, sizeof(Sheet) * (size_t)(nsheets + 1));
    memset(&sheets[nsheets], 0, sizeof(Sheet)); snprintf(sheets[nsheets].name, sizeof sheets[0].name, "%s", nm);
    cur = nsheets++; dirty = 1;
}
/* 지금 글 모양 → 칸 스타일 번호 (같은 것은 다시 씀) */
static int curXf(int wrap) {
    XFont f; memset(&f, 0, sizeof f); snprintf(f.font, sizeof f.font, "%s", font); snprintf(f.color, sizeof f.color, "%s", color); f.hp = halfpt; f.b = bold; f.i = italic; f.u = underline;
    int fi = -1; for (int i = 0; i < nxfonts && fi < 0; i++) if (!memcmp(&xfonts[i], &f, sizeof f)) fi = i;
    if (fi < 0) { xfonts = (XFont *)realloc(xfonts, sizeof(XFont) * (size_t)(nxfonts + 1)); xfonts[nxfonts] = f; fi = nxfonts++; }
    int li = 0;
    if (fill[0]) { for (int i = 2; i < nxfills && !li; i++) if (!strcmp(xfills[i], fill)) li = i;
        if (!li) { xfills = (char (*)[8])realloc(xfills, 8 * (size_t)(nxfills + 1)); memcpy(xfills[nxfills], fill, 8); li = nxfills++; } }
    XXf x; memset(&x, 0, sizeof x); x.font = fi; x.fill = li; x.wrap = wrap; snprintf(x.align, sizeof x.align, "%s", align);
    for (int i = 0; i < nxxfs; i++) if (!memcmp(&xxfs[i], &x, sizeof x)) return i;
    xxfs = (XXf *)realloc(xxfs, sizeof(XXf) * (size_t)(nxxfs + 1)); xxfs[nxxfs] = x; return nxxfs++;
}
/* "B12" → 열 2 · 행 12 ($ 는 무시 · 소문자도) — 틀리면 0 */
static int parseRef(const char *ref, int *row, int *col) {
    const char *p = ref; int c = 0, r = 0;
    if (*p == '$') p++;
    while ((*p | 32) >= 'a' && (*p | 32) <= 'z') { c = c * 26 + ((*p | 32) - 'a' + 1); p++; if (c > 16384) return 0; }
    if (*p == '$') p++;
    if (!c || *p < '1' || *p > '9') return 0;
    while (*p >= '0' && *p <= '9') { r = r * 10 + (*p - '0'); p++; if (r > 1048576) return 0; }
    if (*p) return 0;
    *row = r; *col = c; return 1;
}
static void colName(int c, char *out) { char t[8]; int n = 0; while (c) { c--; t[n++] = (char)('A' + c % 26); c /= 26; } for (int i = 0; i < n; i++) out[i] = t[n - 1 - i]; out[n] = 0; }
static void putCell(int r, int c, int kind, const char *v) {
    Sheet *S = &sheets[cur]; int wrap = kind == 0 && strchr(v, '\n') != NULL;
    XCell x = {r, c, kind, curXf(wrap), NULL};
    size_t L = strlen(v); x.v = (char *)malloc(L + 1); memcpy(x.v, v, L + 1);
    for (int i = S->n - 1; i >= 0; i--) if (S->cells[i].r == r && S->cells[i].c == c) { free(S->cells[i].v); S->cells[i] = x; dirty = 1; count++; return; }
    if (S->n == S->cap) { S->cap = S->cap ? S->cap * 2 : 64; S->cells = (XCell *)realloc(S->cells, sizeof(XCell) * (size_t)S->cap); }
    S->cells[S->n++] = x; if (r > S->maxRow) S->maxRow = r;
    dirty = 1; count++;
}
static int refOr(const char *cmd, const char *ref, int *r, int *c) {
    if (parseRef(ref, r, c)) return 1;
    char m[300]; snprintf(m, sizeof m, "OfficeMaster: %s 의 칸 주소는 \"A1\" · \"C12\" 꼴입니다 (열 XFD · 행 1048576 까지 · 받은 값: \"%.60s\")", cmd, ref); jdh_error(m); return 0;
}

JDH_COMMAND(setXlsx, const char *path, const char *name) { if (openFile("setXlsx", path, name, ".xlsx")) { mode = 2; newSheet("Sheet1"); } }
JDH_COMMAND(addSheet, const char *nm) {
    if (!need("addSheet", 2)) return;
    char why[200];
    /* 아직 아무것도 넣지 않은 첫 시트 "Sheet1" 은 이름만 바꿈 */
    if (nsheets == 1 && !sheets[0].n && !sheets[0].ncols && !strcmp(sheets[0].name, "Sheet1")) { nsheets = 0; if (!sheetNameOk(nm, why, sizeof why)) { nsheets = 1; char m[260]; snprintf(m, sizeof m, "OfficeMaster: %s", why); jdh_error(m); return; } nsheets = 1; snprintf(sheets[0].name, sizeof sheets[0].name, "%s", nm); cur = 0; dirty = 1; return; }
    if (!sheetNameOk(nm, why, sizeof why)) { char m[260]; snprintf(m, sizeof m, "OfficeMaster: %s", why); jdh_error(m); return; }
    newSheet(nm);
}
JDH_COMMAND(useSheet, const char *nm) {
    if (!need("useSheet", 2)) return;
    for (int s = 0; s < nsheets; s++) if (!strcmp(sheets[s].name, nm)) { cur = s; return; }
    char m[260]; snprintf(m, sizeof m, "OfficeMaster: 그런 시트가 없습니다: \"%.60s\" (만들려면 ofm.addSheet)", nm); jdh_error(m);
}
JDH_COMMAND(setCell, const char *ref, const char *text) { int r, c; if (!need("setCell", 2) || !refOr("setCell", ref, &r, &c)) return; putCell(r, c, 0, text); }
JDH_COMMAND(setNum, const char *ref, double v) {
    int r, c; if (!need("setNum", 2) || !refOr("setNum", ref, &r, &c)) return;
    if (v != v || v - v != 0) { jdh_error("OfficeMaster: setNum 에 숫자가 아닌 값 (NaN · 무한) 은 넣을 수 없습니다"); return; }
    char t[40]; snprintf(t, sizeof t, "%.17g", v);
    for (int k = 15; k <= 17; k++) { char u[40]; snprintf(u, sizeof u, "%.*g", k, v); if (strtod(u, NULL) == v) { snprintf(t, sizeof t, "%s", u); break; } }   /* 0.1 → "0.1" (짧은 꼴) */
    putCell(r, c, 1, t);
}
JDH_COMMAND(setFormula, const char *ref, const char *f) {
    int r, c; if (!need("setFormula", 2) || !refOr("setFormula", ref, &r, &c)) return;
    while (*f == ' ') f++;
    if (*f == '=') f++;
    if (!*f) { jdh_error("OfficeMaster: setFormula 의 수식이 비었습니다 (예: ofm.setFormula(\"B4\", \"SUM(B2:B3)\");)"); return; }
    putCell(r, c, 3, f);
}
/* 한 행 ([값, 값]) 또는 여러 행 ([[값, 값], [값]]) 을 지금 시트의 마지막 행 다음에 */
static void rowAt(int r, const char *p, const char *e) {
    p = jws(p + 1); int c = 0;
    while (p < e && *p && *p != ']') {
        const char *x = jskip(p); if (!x) break;
        int k; char *v = jval(p, x, &k); c++;
        if (k == 0) putCell(r, c, 0, v); else if (k == 1) putCell(r, c, 1, v); else if (k == 2) putCell(r, c, 2, v); else if (k == 4) putCell(r, c, 0, v);
        free(v);   /* null = 빈 칸 (건너뜀) */
        p = jws(x); if (*p == ',') p = jws(p + 1);
    }
    if (r > sheets[cur].maxRow) sheets[cur].maxRow = r;   /* 빈 행도 행 하나 */
}
JDH_COMMAND(addRow, const char *json) {
    if (!need("addRow", 2)) return;
    const char *p = jws(json), *e = jskip(p);
    if (*p != '[' || !e) { jdh_error("OfficeMaster: addRow 는 [\"이름\", 90] (한 행) 이나 [[\"이름\", \"점수\"], [\"lee\", 90]] (여러 행) 꼴의 리스트 · compound 를 받습니다"); return; }
    const char *q = jws(p + 1);
    if (*q != '[') { rowAt(sheets[cur].maxRow + 1, p, e); dirty = 1; return; }
    while (*q == '[') {
        const char *x = jskip(q); if (!x) break;
        rowAt(sheets[cur].maxRow + 1, q, x);
        q = jws(x); if (*q == ',') q = jws(q + 1);
    }
    dirty = 1;
}
JDH_COMMAND(setWidth, const char *cols, double w) {
    if (!need("setWidth", 2)) return;
    int a = 0, b = 0; char t[32]; snprintf(t, sizeof t, "%s", cols); char *colon = strchr(t, ':'); if (colon) *colon = 0;
    int r; char ta[40], tb[40];
    snprintf(ta, sizeof ta, "%s1", t); snprintf(tb, sizeof tb, "%s1", colon ? colon + 1 : t);
    if (!parseRef(ta, &r, &a) || !parseRef(tb, &r, &b) || w < 0 || w > 255) {
        char m[300]; snprintf(m, sizeof m, "OfficeMaster: setWidth 는 (\"A\" 또는 \"A:C\", 너비 0 ~ 255 글자) 입니다 (받은 값: \"%.40s\", %g)", cols, w); jdh_error(m); return; }
    if (a > b) { int s = a; a = b; b = s; }
    Sheet *S = &sheets[cur];
    for (int c = a; c <= b; c++) {
        int k = 0; while (k < S->ncols && S->cols[k].c != c) k++;
        if (k == S->ncols) { S->cols = (XCol *)realloc(S->cols, sizeof(XCol) * (size_t)(S->ncols + 1)); S->ncols++; }
        S->cols[k].c = c; S->cols[k].w = w;
    }
    dirty = 1;
}
JDH_COMMAND(setFill, const char *c) {
    if (!*c) { fill[0] = 0; return; }
    const char *h = c; if (*h == '#') h++;
    size_t n = strlen(h); int ok = n == 3 || n == 6;
    for (size_t i = 0; ok && i < n; i++) { char x = h[i]; ok = (x >= '0' && x <= '9') || ((x | 32) >= 'a' && (x | 32) <= 'f'); }
    if (!ok) { char m[200]; snprintf(m, sizeof m, "OfficeMaster: setFill 은 \"#rgb\" · \"#rrggbb\" 꼴입니다 (받은 값: \"%.60s\")", c); jdh_error(m); return; }
    if (n == 3) snprintf(fill, sizeof fill, "%c%c%c%c%c%c", h[0], h[0], h[1], h[1], h[2], h[2]); else snprintf(fill, sizeof fill, "%s", h);
    for (char *x = fill; *x; x++) if (*x >= 'a' && *x <= 'f') *x -= 32;
}

/* 엑셀 글자 — 줄 바꿈 · 탭은 남김 */
static void sbXt(SB *b, const char *s) {
    size_t n = strlen(s), i0 = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i]; const char *r = 0;
        if (c == '&') r = "&amp;"; else if (c == '<') r = "&lt;"; else if (c == '>') r = "&gt;"; else if (c == '"') r = "&quot;";
        else if (c < 0x20 && c != '\n' && c != '\t') r = "";
        if (r) { sbPut(b, s + i0, i - i0); sbS(b, r); i0 = i + 1; }
    }
    sbPut(b, s + i0, n - i0);
}
static int cellCmp(const void *a, const void *b) { const XCell *x = (const XCell *)a, *y = (const XCell *)b; return x->r != y->r ? (x->r < y->r ? -1 : 1) : (x->c < y->c ? -1 : x->c > y->c); }
static int colCmp(const void *a, const void *b) { return ((const XCol *)a)->c - ((const XCol *)b)->c; }
#define XNS "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
#define RNS "http://schemas.openxmlformats.org/officeDocument/2006/relationships"
static void buildXlsx(void) {
    int ne = 6 + nsheets; Ent *E = (Ent *)calloc((size_t)ne, sizeof(Ent));
    char **names = (char **)calloc((size_t)nsheets, sizeof(char *));
    E[0].name = "[Content_Types].xml"; E[1].name = "_rels/.rels"; E[2].name = "docProps/core.xml";
    E[3].name = "xl/workbook.xml"; E[4].name = "xl/_rels/workbook.xml.rels"; E[5].name = "xl/styles.xml";
    for (int s = 0; s < nsheets; s++) { names[s] = (char *)malloc(40); snprintf(names[s], 40, "xl/worksheets/sheet%d.xml", s + 1); E[6 + s].name = names[s]; }

    SB *b = &E[0].data;
    sbS(b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\">"
           "<Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>"
           "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
           "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>"
           "<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>");
    for (int s = 0; s < nsheets; s++) sbF(b, "<Override PartName=\"/xl/worksheets/sheet%d.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>", s + 1);
    sbS(b, "</Types>");
    sbS(&E[1].data, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
           "<Relationship Id=\"rId1\" Type=\"" RNS "/officeDocument\" Target=\"xl/workbook.xml\"/>"
           "<Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/></Relationships>");
    coreXml(&E[2].data);
    b = &E[3].data;
    sbS(b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<workbook xmlns=\"" XNS "\" xmlns:r=\"" RNS "\"><bookViews><workbookView/></bookViews><sheets>");
    for (int s = 0; s < nsheets; s++) { sbS(b, "<sheet name=\""); sbX(b, sheets[s].name, strlen(sheets[s].name)); sbF(b, "\" sheetId=\"%d\" r:id=\"rId%d\"/>", s + 1, s + 1); }
    sbS(b, "</sheets><calcPr calcId=\"191029\" fullCalcOnLoad=\"1\"/></workbook>");
    b = &E[4].data;
    sbS(b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">");
    for (int s = 0; s < nsheets; s++) sbF(b, "<Relationship Id=\"rId%d\" Type=\"" RNS "/worksheet\" Target=\"worksheets/sheet%d.xml\"/>", s + 1, s + 1);
    sbF(b, "<Relationship Id=\"rId%d\" Type=\"" RNS "/styles\" Target=\"styles.xml\"/></Relationships>", nsheets + 1);

    b = &E[5].data;   /* 스타일: 글꼴 · 채우기 · 칸 모양 */
    sbF(b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<styleSheet xmlns=\"" XNS "\"><fonts count=\"%d\">", nxfonts);
    for (int i = 0; i < nxfonts; i++) {
        XFont *f = &xfonts[i]; sbS(b, "<font>");
        if (f->b) sbS(b, "<b/>");
        if (f->i) sbS(b, "<i/>");
        if (f->u) sbS(b, "<u/>");
        if (f->hp) sbF(b, "<sz val=\"%g\"/>", f->hp / 2.0); else sbS(b, "<sz val=\"11\"/>");
        if (f->color[0]) sbF(b, "<color rgb=\"FF%s\"/>", f->color);
        sbS(b, "<name val=\""); if (f->font[0]) sbX(b, f->font, strlen(f->font)); else sbS(b, "Calibri"); sbS(b, "\"/>");
        if (!f->font[0]) sbS(b, "<family val=\"2\"/>");
        sbS(b, "</font>");
    }
    sbF(b, "</fonts><fills count=\"%d\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill>", nxfills);
    for (int i = 2; i < nxfills; i++) sbF(b, "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FF%s\"/><bgColor indexed=\"64\"/></patternFill></fill>", xfills[i]);
    sbF(b, "</fills><borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
           "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs><cellXfs count=\"%d\">", nxxfs);
    for (int i = 0; i < nxxfs; i++) {
        XXf *x = &xxfs[i];
        sbF(b, "<xf numFmtId=\"0\" fontId=\"%d\" fillId=\"%d\" borderId=\"0\" xfId=\"0\"%s%s", x->font, x->fill, x->font ? " applyFont=\"1\"" : "", x->fill ? " applyFill=\"1\"" : "");
        if (x->align[0] || x->wrap) {
            sbS(b, " applyAlignment=\"1\"><alignment");
            if (x->align[0]) sbF(b, " horizontal=\"%s\"", !strcmp(x->align, "both") ? "justify" : x->align);
            if (x->wrap) sbS(b, " wrapText=\"1\"");
            sbS(b, "/></xf>");
        } else sbS(b, "/>");
    }
    sbS(b, "</cellXfs><cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles></styleSheet>");

    for (int s = 0; s < nsheets; s++) {
        Sheet *S = &sheets[s]; b = &E[6 + s].data;
        if (S->n) qsort(S->cells, (size_t)S->n, sizeof(XCell), cellCmp);
        if (S->ncols) qsort(S->cols, (size_t)S->ncols, sizeof(XCol), colCmp);
        sbS(b, "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n<worksheet xmlns=\"" XNS "\" xmlns:r=\"" RNS "\">");
        if (s == 0) sbS(b, "<sheetViews><sheetView tabSelected=\"1\" workbookViewId=\"0\"/></sheetViews>"); else sbS(b, "<sheetViews><sheetView workbookViewId=\"0\"/></sheetViews>");
        if (S->ncols) {
            sbS(b, "<cols>");
            for (int i = 0; i < S->ncols; i++) sbF(b, "<col min=\"%d\" max=\"%d\" width=\"%g\" customWidth=\"1\"/>", S->cols[i].c, S->cols[i].c, S->cols[i].w);
            sbS(b, "</cols>");
        }
        if (!S->n) sbS(b, "<sheetData/>");
        else {
            sbS(b, "<sheetData>");
            int row = 0;
            for (int i = 0; i < S->n; i++) {
                XCell *x = &S->cells[i]; char cn[8]; colName(x->c, cn);
                if (x->r != row) { if (row) sbS(b, "</row>"); row = x->r; sbF(b, "<row r=\"%d\">", row); }
                sbF(b, "<c r=\"%s%d\"", cn, x->r); if (x->xf) sbF(b, " s=\"%d\"", x->xf);
                if (x->kind == 0) { sbS(b, " t=\"inlineStr\"><is><t xml:space=\"preserve\">"); sbXt(b, x->v); sbS(b, "</t></is></c>"); }
                else if (x->kind == 1) { sbS(b, "><v>"); sbS(b, x->v); sbS(b, "</v></c>"); }
                else if (x->kind == 2) sbF(b, " t=\"b\"><v>%s</v></c>", x->v);
                else { sbS(b, "><f>"); sbX(b, x->v, strlen(x->v)); sbS(b, "</f></c>"); }
            }
            sbS(b, "</row></sheetData>");
        }
        sbS(b, "<pageMargins left=\"0.7\" right=\"0.7\" top=\"0.75\" bottom=\"0.75\" header=\"0.3\" footer=\"0.3\"/></worksheet>");
    }
    zipUp(E, ne);
    for (int s = 0; s < nsheets; s++) free(names[s]);
    free(names); free(E);
}
/* ==== 파워포인트 (.pptx) ====
 *   ofm.setPptx("docs", "deck");  addTitleSlide("제목", "부제") · addSlide("제목") · addBullet · addSubBullet · addNumber · addText · addTable · addMarkdown
 *   슬라이드 16:9 · 마스터 1개 (제목 + 내용 · 표지) · 글꼴 = setDocFont (테마 글꼴) */
struct Slide_ { int kind; SB title, sub, paras, tbl; int npara, trows, tcols, theader; };   /* kind 1 = 표지 · 2 = 제목 + 내용 */
static Slide *slides; static int nslides, capslides, pnum;   /* pnum: 번호 목록이 이어지는지 */
static void pReset(void) {
    for (int i = 0; i < nslides; i++) { sbFree(&slides[i].title); sbFree(&slides[i].sub); sbFree(&slides[i].paras); sbFree(&slides[i].tbl); }
    free(slides); slides = NULL; nslides = capslides = 0; pnum = 0;
}
static Slide *pNew(int kind, const char *t, const char *sub) {
    if (nslides >= 1000) { jdh_error("OfficeMaster: 슬라이드는 1000 장까지입니다"); return NULL; }
    if (nslides == capslides) { capslides = capslides ? capslides * 2 : 16; slides = (Slide *)realloc(slides, sizeof(Slide) * (size_t)capslides); }
    Slide *s = &slides[nslides++]; memset(s, 0, sizeof *s); s->kind = kind;
    sbS(&s->title, t ? t : ""); sbS(&s->sub, sub ? sub : "");
    pnum = 0; dirty = 1; return s;
}
static Slide *pCur(void) { return nslides && slides[nslides - 1].kind == 2 ? &slides[nslides - 1] : pNew(2, "", ""); }
/* 글 한 덩이 — 지금 글 모양 (setFont · setSize · setBold · setColor …) · \n = 줄 바꿈 */
static void pRun(SB *b, const char *t, size_t n, int forceBold, int sz) {
    const char *p = t, *e = t + n;
    while (p < e) {
        const char *q = p; while (q < e && *q != '\n' && *q != '\r') q++;
        if (q > p) {
            sbS(b, "<a:r><a:rPr lang=\"ko-KR\" altLang=\"en-US\" dirty=\"0\"");
            int hs = sz ? sz : halfpt * 50; if (hs) sbF(b, " sz=\"%d\"", hs);
            if (bold || forceBold) sbS(b, " b=\"1\"");
            if (italic) sbS(b, " i=\"1\"");
            if (underline) sbS(b, " u=\"sng\"");
            sbS(b, ">");
            if (color[0]) sbF(b, "<a:solidFill><a:srgbClr val=\"%s\"/></a:solidFill>", color);
            if (font[0]) { sbS(b, "<a:latin typeface=\""); sbX(b, font, strlen(font)); sbS(b, "\"/><a:ea typeface=\""); sbX(b, font, strlen(font)); sbS(b, "\"/>"); }
            sbS(b, "</a:rPr><a:t>"); sbX(b, p, (size_t)(q - p)); sbS(b, "</a:t></a:r>");
        }
        if (q >= e) break;
        if (*q == '\n') sbS(b, "<a:br><a:rPr lang=\"ko-KR\" altLang=\"en-US\"/></a:br>");
        p = q + 1;
    }
}
static void pRunsMd(SB *b, const char *t, size_t n, int sz) {   /* **굵게** · `코드` */
    size_t i = 0, s0 = 0; int on = 0;
    char *buf = (char *)malloc(n + 1); size_t k = 0;
    for (i = 0; i <= n; i++) {
        int star2 = i + 1 < n && t[i] == '*' && t[i + 1] == '*';
        if (i == n || star2) { if (k) pRun(b, buf, k, on, sz); k = 0; if (star2) { on = !on; i++; } continue; }
        if (t[i] == '`') continue;
        buf[k++] = t[i];
    }
    (void)s0; free(buf);
}
static const char *pAlgn(void) { return !strcmp(align, "center") ? "ctr" : !strcmp(align, "right") ? "r" : !strcmp(align, "both") ? "just" : NULL; }
/* 단락 — kind 0 = 글 (점 없음) · 1 = 점 · 2 = 번호 · 3 = 작은 점 (둘째 단계) */
static void pPara(int kind, const char *t, size_t n, int md) {
    if (!need("슬라이드 글", 3)) return;
    Slide *s = pCur(); if (!s) return;
    SB *b = &s->paras; const char *al = pAlgn();
    sbS(b, "<a:p>");
    if (kind == 0) { sbS(b, "<a:pPr marL=\"0\" indent=\"0\""); if (al) sbF(b, " algn=\"%s\"", al); sbS(b, "><a:buNone/></a:pPr>"); }
    else if (kind == 2) { sbS(b, "<a:pPr marL=\"457200\" indent=\"-457200\""); if (al) sbF(b, " algn=\"%s\"", al); sbF(b, "><a:buFont typeface=\"+mj-lt\"/><a:buAutoNum type=\"arabicPeriod\"%s/></a:pPr>", pnum ? "" : " startAt=\"1\""); }
    else if (kind == 3) { sbS(b, "<a:pPr lvl=\"1\""); if (al) sbF(b, " algn=\"%s\"", al); sbS(b, "/>"); }
    else if (al) sbF(b, "<a:pPr algn=\"%s\"/>", al);
    if (md) pRunsMd(b, t, n, 0); else pRun(b, t, n, 0, 0);
    sbS(b, "<a:endParaRPr lang=\"ko-KR\" altLang=\"en-US\" dirty=\"0\"/></a:p>");
    s->npara++; pnum = kind == 2; count++; dirty = 1;
}
/* 표 — 지금 슬라이드에 하나 (이미 있으면 같은 제목의 새 슬라이드 "(계속)") · 다 쓴 칸은 풀어 줌 */
static void pTable(Row *rows, int nr, int cols, int header) {
    Slide *s = pCur();
    if (s && s->tbl.n) { char t[600]; snprintf(t, sizeof t, "%s (계속)", s->title.p ? s->title.p : ""); s = pNew(2, t, ""); }
    if (!s) { for (int r = 0; r < nr; r++) { for (int c = 0; c < rows[r].n; c++) free(rows[r].c[c]); free(rows[r].c); } free(rows); return; }
    SB *b = &s->tbl;
    sbF(b, "<a:tbl><a:tblPr firstRow=\"%d\" bandRow=\"1\"/><a:tblGrid>", header ? 1 : 0);
    for (int c = 0; c < cols; c++) sbF(b, "<a:gridCol w=\"%d\"/>", 10972800 / cols);
    sbS(b, "</a:tblGrid>");
    for (int r = 0; r < nr; r++) {
        sbS(b, "<a:tr h=\"@ROWH@\">");
        int hd = r == 0 && header;
        for (int c = 0; c < cols; c++) {
            const char *v = c < rows[r].n ? rows[r].c[c] : "";
            sbS(b, "<a:tc><a:txBody><a:bodyPr/><a:lstStyle/><a:p>");
            if (*v) {
                char keep[8]; snprintf(keep, sizeof keep, "%s", color);
                if (hd) snprintf(color, sizeof color, "FFFFFF");
                pRun(b, v, strlen(v), hd, 1600);
                snprintf(color, sizeof color, "%s", keep);
            }
            sbS(b, "<a:endParaRPr lang=\"ko-KR\" altLang=\"en-US\" sz=\"1600\" dirty=\"0\"/></a:p></a:txBody><a:tcPr marL=\"91440\" marR=\"91440\" marT=\"45720\" marB=\"45720\" anchor=\"ctr\">");
            const char *ln = "<a:solidFill><a:srgbClr val=\"BFBFBF\"/></a:solidFill>";
            sbF(b, "<a:lnL w=\"6350\">%s</a:lnL><a:lnR w=\"6350\">%s</a:lnR><a:lnT w=\"6350\">%s</a:lnT><a:lnB w=\"6350\">%s</a:lnB>", ln, ln, ln, ln);
            sbF(b, "<a:solidFill><a:srgbClr val=\"%s\"/></a:solidFill></a:tcPr></a:tc>", hd ? "1F3864" : (r % 2 ? "FFFFFF" : "EEF2F8"));
        }
        sbS(b, "</a:tr>");
    }
    sbS(b, "</a:tbl>");
    s->trows = nr; s->tcols = cols; s->theader = header;
    for (int r = 0; r < nr; r++) { for (int c = 0; c < rows[r].n; c++) free(rows[r].c[c]); free(rows[r].c); }
    free(rows);
    pnum = 0; count++; dirty = 1;
}
/* 마크다운 → 슬라이드: # 표지 (다음 글 줄 = 부제) · ## 새 슬라이드 · ### 굵은 글 · - 점 (들여 쓰면 둘째 단계) · 1. 번호 · | 표 | · 글 */
static void pMarkdown(const char *md) {
    Row *rows = 0; int nr = 0, cols = 0; int wantSub = 0;
    const char *p = md;
#define PFLUSH_T() do { if (nr) { pTable(rows, nr, cols, 1); rows = 0; nr = cols = 0; } } while (0)
    while (*p) {
        const char *e = strchr(p, '\n'); size_t n = e ? (size_t)(e - p) : strlen(p);
        const char *l = p; size_t ln = n; if (ln && l[ln - 1] == '\r') ln--;
        p = e ? e + 1 : p + n;
        size_t ind = 0; while (ind < ln && (l[ind] == ' ' || l[ind] == '\t')) ind++;
        const char *t = l + ind; size_t tn = ln - ind;
        if (!tn) { PFLUSH_T(); continue; }
        if (tn >= 3 && (!strncmp(t, "```", 3))) { PFLUSH_T(); continue; }
        if (t[0] == '|') {
            if (mdIsSep(t, tn)) continue;
            Row r = {0, 0}; const char *c = t + 1, *end = t + tn; if (end > c && end[-1] == '|') end--;
            while (c <= end) { const char *bar = c; while (bar < end && *bar != '|') bar++; r.c = (char **)realloc(r.c, sizeof(char *) * (size_t)(r.n + 1)); r.c[r.n++] = mdCell(c, (size_t)(bar - c)); if (bar >= end) break; c = bar + 1; }
            rows = (Row *)realloc(rows, sizeof(Row) * (size_t)(nr + 1)); rows[nr++] = r; if (r.n > cols) cols = r.n;
            continue;
        }
        PFLUSH_T();
        int h = 0; while (h < (int)tn && t[h] == '#') h++;
        if (h >= 1 && h <= 6 && h < (int)tn && t[h] == ' ') {
            const char *x = t + h; size_t xn = tn - (size_t)h; while (xn && *x == ' ') { x++; xn--; } while (xn && (x[xn - 1] == '#' || x[xn - 1] == ' ')) xn--;
            char *tt = mdCell(x, xn);
            if (h == 1) { pNew(1, tt, ""); wantSub = 1; count++; }
            else if (h == 2) { pNew(2, tt, ""); count++; wantSub = 0; }
            else { int wb = bold; bold = 1; pPara(0, tt, strlen(tt), 0); bold = wb; }
            free(tt); continue;
        }
        if ((tn >= 3 && (!strncmp(t, "---", 3) || !strncmp(t, "***", 3))) && strspn(t, "-* ") == tn) continue;
        if (wantSub && nslides && slides[nslides - 1].kind == 1) {   /* 표지 바로 뒤 글 = 부제 */
            char *tt = mdCell(t, tn); SB *sb = &slides[nslides - 1].sub; if (sb->n) sbS(sb, "\n"); sbS(sb, tt); free(tt); dirty = 1; continue;
        }
        wantSub = 0;
        if (tn >= 2 && (t[0] == '-' || t[0] == '*' || t[0] == '+') && t[1] == ' ') { pPara(ind >= 2 ? 3 : 1, t + 2, tn - 2, 1); continue; }
        if (tn >= 4 && !strncmp(t, "\xE2\x80\xA2", 3) && t[3] == ' ') { pPara(ind >= 2 ? 3 : 1, t + 4, tn - 4, 1); continue; }
        size_t dg = 0; while (dg < tn && t[dg] >= '0' && t[dg] <= '9') dg++;
        if (dg && dg < 4 && dg + 1 < tn && (t[dg] == '.' || t[dg] == ')') && t[dg + 1] == ' ') { pPara(2, t + dg + 2, tn - dg - 2, 1); continue; }
        if (t[0] == '>') { size_t s0 = tn > 1 && t[1] == ' ' ? 2 : 1; int wi = italic; italic = 1; pPara(0, t + s0, tn - s0, 1); italic = wi; continue; }
        pPara(0, t, tn, 1);
    }
    PFLUSH_T();
#undef PFLUSH_T
}

/* ---- .pptx 묶기 ---- */
#define PNS "xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\" xmlns:p=\"http://schemas.openxmlformats.org/presentationml/2006/main\""
#define XMLH "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
#define GRP "<p:nvGrpSpPr><p:cNvPr id=\"1\" name=\"\"/><p:cNvGrpSpPr/><p:nvPr/></p:nvGrpSpPr><p:grpSpPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"0\" cy=\"0\"/><a:chOff x=\"0\" y=\"0\"/><a:chExt cx=\"0\" cy=\"0\"/></a:xfrm></p:grpSpPr>"
#define REL_NS "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
#define RT "http://schemas.openxmlformats.org/officeDocument/2006/relationships/"
static void pPhL(SB *b, int id, const char *name, const char *ph, const char *xfrm, const char *bodyPr, const char *lst, const char *text);
static void pPh(SB *b, int id, const char *name, const char *ph, const char *xfrm, const char *bodyPr, const char *text) { pPhL(b, id, name, ph, xfrm, bodyPr, NULL, text); }
static void pPhL(SB *b, int id, const char *name, const char *ph, const char *xfrm, const char *bodyPr, const char *lst, const char *text) {
    sbF(b, "<p:sp><p:nvSpPr><p:cNvPr id=\"%d\" name=\"%s\"/><p:cNvSpPr><a:spLocks noGrp=\"1\"/></p:cNvSpPr><p:nvPr>", id, name); sbS(b, ph); sbS(b, "</p:nvPr></p:nvSpPr><p:spPr>"); if (xfrm) { sbS(b, xfrm); sbS(b, "<a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom>"); } sbS(b, "</p:spPr>");
    sbS(b, "<p:txBody>"); sbS(b, bodyPr); sbS(b, lst ? lst : "<a:lstStyle/>"); sbS(b, text); sbS(b, "</p:txBody></p:sp>");   /* 글은 길 수 있음 — sbF (1KB) 를 쓰지 않음 */
}
static void xfrmOf(char *o, size_t n, long x, long y, long cx, long cy) { snprintf(o, n, "<a:xfrm><a:off x=\"%ld\" y=\"%ld\"/><a:ext cx=\"%ld\" cy=\"%ld\"/></a:xfrm>", x, y, cx, cy); }
static void pTheme(SB *b) {
    const char *mj = docFont[0] ? docFont : "맑은 고딕", *mn = docFont[0] ? docFont : "맑은 고딕";
    sbS(b, XMLH "<a:theme xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" name=\"OfficeMaster\"><a:themeElements>"
        "<a:clrScheme name=\"OfficeMaster\"><a:dk1><a:srgbClr val=\"1B1B1B\"/></a:dk1><a:lt1><a:srgbClr val=\"FFFFFF\"/></a:lt1><a:dk2><a:srgbClr val=\"1F3864\"/></a:dk2><a:lt2><a:srgbClr val=\"E7E6E6\"/></a:lt2>"
        "<a:accent1><a:srgbClr val=\"2F5FB8\"/></a:accent1><a:accent2><a:srgbClr val=\"ED7D31\"/></a:accent2><a:accent3><a:srgbClr val=\"A5A5A5\"/></a:accent3><a:accent4><a:srgbClr val=\"FFC000\"/></a:accent4>"
        "<a:accent5><a:srgbClr val=\"5B9BD5\"/></a:accent5><a:accent6><a:srgbClr val=\"70AD47\"/></a:accent6><a:hlink><a:srgbClr val=\"0563C1\"/></a:hlink><a:folHlink><a:srgbClr val=\"954F72\"/></a:folHlink></a:clrScheme>"
        "<a:fontScheme name=\"OfficeMaster\"><a:majorFont><a:latin typeface=\"");
    sbX(b, docFont[0] ? mj : "Calibri Light", strlen(docFont[0] ? mj : "Calibri Light")); sbS(b, "\"/><a:ea typeface=\""); sbX(b, mj, strlen(mj)); sbS(b, "\"/><a:cs typeface=\"\"/><a:font script=\"Hang\" typeface=\""); sbX(b, mj, strlen(mj));
    sbS(b, "\"/></a:majorFont><a:minorFont><a:latin typeface=\""); sbX(b, docFont[0] ? mn : "Calibri", strlen(docFont[0] ? mn : "Calibri")); sbS(b, "\"/><a:ea typeface=\""); sbX(b, mn, strlen(mn)); sbS(b, "\"/><a:cs typeface=\"\"/><a:font script=\"Hang\" typeface=\""); sbX(b, mn, strlen(mn));
    sbS(b, "\"/></a:minorFont></a:fontScheme><a:fmtScheme name=\"OfficeMaster\">"
        "<a:fillStyleLst><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:fillStyleLst>"
        "<a:lnStyleLst><a:ln w=\"6350\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln><a:ln w=\"12700\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln><a:ln w=\"19050\"><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:ln></a:lnStyleLst>"
        "<a:effectStyleLst><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle><a:effectStyle><a:effectLst/></a:effectStyle></a:effectStyleLst>"
        "<a:bgFillStyleLst><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill><a:solidFill><a:schemeClr val=\"phClr\"/></a:solidFill></a:bgFillStyleLst>"
        "</a:fmtScheme></a:themeElements><a:objectDefaults/><a:extraClrSchemeLst/></a:theme>");
}
#define DEFR(sz, extra, clr, mj) "<a:defRPr sz=\"" #sz "\"" extra " kern=\"1200\"><a:solidFill><a:schemeClr val=\"" clr "\"/></a:solidFill><a:latin typeface=\"+" mj "-lt\"/><a:ea typeface=\"+" mj "-ea\"/><a:cs typeface=\"+" mj "-cs\"/></a:defRPr>"
static void pMaster(SB *b) {
    int bsz = docHalfpt ? docHalfpt * 50 : 2400;   /* 본문 1 단계 크기 (1/100 pt) */
    sbS(b, XMLH "<p:sldMaster " PNS "><p:cSld><p:bg><p:bgRef idx=\"1001\"><a:schemeClr val=\"bg1\"/></p:bgRef></p:bg><p:spTree>" GRP);
    pPh(b, 2, "Title Placeholder 1", "<p:ph type=\"title\"/>", "<a:xfrm><a:off x=\"609600\" y=\"320040\"/><a:ext cx=\"10972800\" cy=\"1005840\"/></a:xfrm>", "<a:bodyPr vert=\"horz\" lIns=\"91440\" tIns=\"45720\" rIns=\"91440\" bIns=\"45720\" anchor=\"b\"><a:normAutofit/></a:bodyPr>", "<a:p><a:r><a:rPr lang=\"ko-KR\" altLang=\"en-US\"/><a:t>제목</a:t></a:r></a:p>");
    pPh(b, 3, "Text Placeholder 2", "<p:ph type=\"body\" idx=\"1\"/>", "<a:xfrm><a:off x=\"609600\" y=\"1554480\"/><a:ext cx=\"10972800\" cy=\"4754880\"/></a:xfrm>", "<a:bodyPr vert=\"horz\" lIns=\"91440\" tIns=\"45720\" rIns=\"91440\" bIns=\"45720\"><a:normAutofit/></a:bodyPr>", "<a:p><a:r><a:rPr lang=\"ko-KR\" altLang=\"en-US\"/><a:t>내용</a:t></a:r></a:p>");
    /* 꾸밈: 위 띠 · 제목 밑줄 */
    sbS(b, "<p:sp><p:nvSpPr><p:cNvPr id=\"4\" name=\"Top Bar\"/><p:cNvSpPr/><p:nvPr userDrawn=\"1\"/></p:nvSpPr><p:spPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext cx=\"12192000\" cy=\"109728\"/></a:xfrm><a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom><a:solidFill><a:schemeClr val=\"accent1\"/></a:solidFill><a:ln><a:noFill/></a:ln></p:spPr><p:txBody><a:bodyPr/><a:lstStyle/><a:p><a:endParaRPr lang=\"ko-KR\"/></a:p></p:txBody></p:sp>");
    sbS(b, "</p:spTree></p:cSld><p:clrMap bg1=\"lt1\" tx1=\"dk1\" bg2=\"lt2\" tx2=\"dk2\" accent1=\"accent1\" accent2=\"accent2\" accent3=\"accent3\" accent4=\"accent4\" accent5=\"accent5\" accent6=\"accent6\" hlink=\"hlink\" folHlink=\"folHlink\"/>"
        "<p:sldLayoutIdLst><p:sldLayoutId id=\"2147483649\" r:id=\"rId1\"/><p:sldLayoutId id=\"2147483650\" r:id=\"rId2\"/></p:sldLayoutIdLst><p:txStyles>"
        "<p:titleStyle><a:lvl1pPr algn=\"l\" defTabSz=\"914400\" rtl=\"0\" eaLnBrk=\"1\" latinLnBrk=\"0\" hangingPunct=\"1\"><a:lnSpc><a:spcPct val=\"90000\"/></a:lnSpc><a:spcBef><a:spcPct val=\"0\"/></a:spcBef><a:buNone/>" DEFR(3600, " b=\"1\"", "tx2", "mj") "</a:lvl1pPr></p:titleStyle><p:bodyStyle>");
    sbF(b, "<a:lvl1pPr marL=\"342900\" indent=\"-342900\" algn=\"l\" defTabSz=\"914400\" rtl=\"0\" eaLnBrk=\"1\" latinLnBrk=\"0\" hangingPunct=\"1\"><a:lnSpc><a:spcPct val=\"100000\"/></a:lnSpc><a:spcBef><a:spcPts val=\"1000\"/></a:spcBef><a:buClr><a:schemeClr val=\"accent1\"/></a:buClr><a:buFont typeface=\"Arial\"/><a:buChar char=\"\xE2\x80\xA2\"/><a:defRPr sz=\"%d\" kern=\"1200\"><a:solidFill><a:schemeClr val=\"tx1\"/></a:solidFill><a:latin typeface=\"+mn-lt\"/><a:ea typeface=\"+mn-ea\"/><a:cs typeface=\"+mn-cs\"/></a:defRPr></a:lvl1pPr>", bsz);
    sbF(b, "<a:lvl2pPr marL=\"800100\" indent=\"-342900\" algn=\"l\" defTabSz=\"914400\" rtl=\"0\" eaLnBrk=\"1\" latinLnBrk=\"0\" hangingPunct=\"1\"><a:lnSpc><a:spcPct val=\"100000\"/></a:lnSpc><a:spcBef><a:spcPts val=\"500\"/></a:spcBef><a:buClr><a:schemeClr val=\"accent1\"/></a:buClr><a:buFont typeface=\"Arial\"/><a:buChar char=\"\xE2\x80\x93\"/><a:defRPr sz=\"%d\" kern=\"1200\"><a:solidFill><a:schemeClr val=\"tx1\"><a:lumMod val=\"75000\"/><a:lumOff val=\"25000\"/></a:schemeClr></a:solidFill><a:latin typeface=\"+mn-lt\"/><a:ea typeface=\"+mn-ea\"/><a:cs typeface=\"+mn-cs\"/></a:defRPr></a:lvl2pPr>", bsz * 5 / 6);
    sbS(b, "</p:bodyStyle><p:otherStyle><a:lvl1pPr marL=\"0\" algn=\"l\" defTabSz=\"914400\" rtl=\"0\" eaLnBrk=\"1\" latinLnBrk=\"0\" hangingPunct=\"1\">" DEFR(1800, "", "tx1", "mn") "</a:lvl1pPr></p:otherStyle></p:txStyles></p:sldMaster>");
}
static void pLayout(SB *b, int which) {
    if (which == 1) {
        sbS(b, XMLH "<p:sldLayout " PNS " type=\"obj\" preserve=\"1\"><p:cSld name=\"Title and Content\"><p:spTree>" GRP);
        pPh(b, 2, "Title 1", "<p:ph type=\"title\"/>", NULL, "<a:bodyPr/>", "<a:p><a:endParaRPr lang=\"ko-KR\"/></a:p>");
        pPh(b, 3, "Content Placeholder 2", "<p:ph idx=\"1\"/>", NULL, "<a:bodyPr/>", "<a:p><a:endParaRPr lang=\"ko-KR\"/></a:p>");
    } else {
        sbS(b, XMLH "<p:sldLayout " PNS " type=\"title\" preserve=\"1\"><p:cSld name=\"Title Slide\"><p:spTree>" GRP);
        pPhL(b, 2, "Title 1", "<p:ph type=\"ctrTitle\"/>", "<a:xfrm><a:off x=\"914400\" y=\"2011680\"/><a:ext cx=\"10363200\" cy=\"1554480\"/></a:xfrm>", "<a:bodyPr anchor=\"b\"><a:normAutofit/></a:bodyPr>",
            "<a:lstStyle><a:lvl1pPr algn=\"ctr\"><a:defRPr sz=\"4400\"/></a:lvl1pPr></a:lstStyle>", "<a:p><a:endParaRPr lang=\"ko-KR\"/></a:p>");
        pPhL(b, 3, "Subtitle 2", "<p:ph type=\"subTitle\" idx=\"1\"/>", "<a:xfrm><a:off x=\"1828800\" y=\"3749040\"/><a:ext cx=\"8534400\" cy=\"1463040\"/></a:xfrm>", "<a:bodyPr><a:normAutofit/></a:bodyPr>",
            "<a:lstStyle><a:lvl1pPr marL=\"0\" indent=\"0\" algn=\"ctr\"><a:buNone/><a:defRPr sz=\"2000\"><a:solidFill><a:schemeClr val=\"tx1\"><a:lumMod val=\"65000\"/><a:lumOff val=\"35000\"/></a:schemeClr></a:solidFill></a:defRPr></a:lvl1pPr></a:lstStyle>", "<a:p><a:endParaRPr lang=\"ko-KR\"/></a:p>");
    }
    sbS(b, "</p:spTree></p:cSld><p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sldLayout>");
}
static void pSlideXml(SB *b, Slide *s) {
    sbS(b, XMLH "<p:sld " PNS "><p:cSld><p:spTree>" GRP);
    SB tp = {0}; sbS(&tp, "<a:p>"); if (s->title.n) pRun(&tp, s->title.p, s->title.n, 0, 0); sbS(&tp, "<a:endParaRPr lang=\"ko-KR\" altLang=\"en-US\" dirty=\"0\"/></a:p>");
    if (s->kind == 1) {
        pPh(b, 2, "Title 1", "<p:ph type=\"ctrTitle\"/>", NULL, "<a:bodyPr><a:normAutofit/></a:bodyPr>", tp.p);
        if (s->sub.n) { SB sp = {0}; sbS(&sp, "<a:p>"); pRun(&sp, s->sub.p, s->sub.n, 0, 0); sbS(&sp, "<a:endParaRPr lang=\"ko-KR\" altLang=\"en-US\" dirty=\"0\"/></a:p>"); pPh(b, 3, "Subtitle 2", "<p:ph type=\"subTitle\" idx=\"1\"/>", NULL, "<a:bodyPr><a:normAutofit/></a:bodyPr>", sp.p); sbFree(&sp); }
    } else {
        pPh(b, 2, "Title 1", "<p:ph type=\"title\"/>", NULL, "<a:bodyPr><a:normAutofit/></a:bodyPr>", tp.p);
        long top = 1554480, bottom = 6309360, bodyH = bottom - top;
        if (s->npara && s->tbl.n) { bodyH = (long)s->npara * 480000; if (bodyH > 2286000) bodyH = 2286000; }
        if (s->npara) {
            char xf[200]; xfrmOf(xf, sizeof xf, 609600, top, 10972800, bodyH);
            pPh(b, 3, "Content Placeholder 2", "<p:ph idx=\"1\"/>", s->tbl.n ? xf : NULL, "<a:bodyPr><a:normAutofit/></a:bodyPr>", s->paras.p);
        }
        if (s->tbl.n) {
            long ty = s->npara ? top + bodyH + 137160 : top, avail = bottom - ty, rh = s->trows ? avail / s->trows : 370840;
            if (rh > 411480) rh = 411480;
            if (rh < 228600) rh = 228600;
            char hs[24]; snprintf(hs, sizeof hs, "%ld", rh);
            sbF(b, "<p:graphicFrame><p:nvGraphicFramePr><p:cNvPr id=\"4\" name=\"Table 3\"/><p:cNvGraphicFramePr><a:graphicFrameLocks noGrp=\"1\"/></p:cNvGraphicFramePr><p:nvPr/></p:nvGraphicFramePr>"
                   "<p:xfrm><a:off x=\"609600\" y=\"%ld\"/><a:ext cx=\"%d\" cy=\"%ld\"/></p:xfrm><a:graphic><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/table\">", ty, (10972800 / (s->tcols ? s->tcols : 1)) * (s->tcols ? s->tcols : 1), rh * s->trows);
            /* 줄 높이 자리 @ROWH@ 를 채움 */
            const char *q = s->tbl.p, *m;
            while ((m = strstr(q, "@ROWH@"))) { sbPut(b, q, (size_t)(m - q)); sbS(b, hs); q = m + 6; }
            sbS(b, q);
            sbS(b, "</a:graphicData></a:graphic></p:graphicFrame>");
        }
    }
    sbFree(&tp);
    sbS(b, "</p:spTree></p:cSld><p:clrMapOvr><a:masterClrMapping/></p:clrMapOvr></p:sld>");
}
static void buildPptx(void) {
    int ne = 16 + 2 * nslides;   /* 고정 16 개 + 슬라이드마다 2 개 */
    Ent *E = (Ent *)calloc((size_t)ne, sizeof(Ent));
    static char (*names)[48]; static int nnames;
    if (nnames < 2 * nslides) { free(names); nnames = 2 * nslides + 16; names = (char (*)[48])malloc(sizeof(*names) * (size_t)nnames); }
    int k = 0;
    SB *ct = &E[k].data; E[k++].name = "[Content_Types].xml";
    sbS(ct, XMLH "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>"
        "<Override PartName=\"/ppt/presentation.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.presentation.main+xml\"/>"
        "<Override PartName=\"/ppt/slideMasters/slideMaster1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.slideMaster+xml\"/>"
        "<Override PartName=\"/ppt/slideLayouts/slideLayout1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.slideLayout+xml\"/>"
        "<Override PartName=\"/ppt/slideLayouts/slideLayout2.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.slideLayout+xml\"/>"
        "<Override PartName=\"/ppt/theme/theme1.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.theme+xml\"/>"
        "<Override PartName=\"/ppt/presProps.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.presProps+xml\"/>"
        "<Override PartName=\"/ppt/viewProps.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.viewProps+xml\"/>"
        "<Override PartName=\"/ppt/tableStyles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.tableStyles+xml\"/>"
        "<Override PartName=\"/docProps/core.xml\" ContentType=\"application/vnd.openxmlformats-package.core-properties+xml\"/>"
        "<Override PartName=\"/docProps/app.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.extended-properties+xml\"/>");
    for (int i = 0; i < nslides; i++) sbF(ct, "<Override PartName=\"/ppt/slides/slide%d.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.presentationml.slide+xml\"/>", i + 1);
    sbS(ct, "</Types>");
    SB *r = &E[k].data; E[k++].name = "_rels/.rels";
    sbS(r, XMLH REL_NS "<Relationship Id=\"rId1\" Type=\"" RT "officeDocument\" Target=\"ppt/presentation.xml\"/><Relationship Id=\"rId2\" Type=\"http://schemas.openxmlformats.org/package/2006/relationships/metadata/core-properties\" Target=\"docProps/core.xml\"/><Relationship Id=\"rId3\" Type=\"" RT "extended-properties\" Target=\"docProps/app.xml\"/></Relationships>");
    coreXml(&E[k].data); E[k++].name = "docProps/core.xml";
    sbF(&E[k].data, XMLH "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\"><Application>JawBreaker OfficeMaster</Application><Slides>%d</Slides></Properties>", nslides); E[k++].name = "docProps/app.xml";
    SB *pr = &E[k].data; E[k++].name = "ppt/presentation.xml";
    sbS(pr, XMLH "<p:presentation " PNS " saveSubsetFonts=\"1\"><p:sldMasterIdLst><p:sldMasterId id=\"2147483648\" r:id=\"rId1\"/></p:sldMasterIdLst>");
    if (nslides) { sbS(pr, "<p:sldIdLst>"); for (int i = 0; i < nslides; i++) sbF(pr, "<p:sldId id=\"%d\" r:id=\"rId%d\"/>", 256 + i, 10 + i); sbS(pr, "</p:sldIdLst>"); }
    sbS(pr, "<p:sldSz cx=\"12192000\" cy=\"6858000\"/><p:notesSz cx=\"6858000\" cy=\"9144000\"/><p:defaultTextStyle><a:lvl1pPr marL=\"0\" algn=\"l\" defTabSz=\"914400\" rtl=\"0\" eaLnBrk=\"1\" latinLnBrk=\"0\" hangingPunct=\"1\"><a:defRPr sz=\"1800\" kern=\"1200\"><a:solidFill><a:schemeClr val=\"tx1\"/></a:solidFill><a:latin typeface=\"+mn-lt\"/><a:ea typeface=\"+mn-ea\"/><a:cs typeface=\"+mn-cs\"/></a:defRPr></a:lvl1pPr></p:defaultTextStyle></p:presentation>");
    SB *prr = &E[k].data; E[k++].name = "ppt/_rels/presentation.xml.rels";
    sbS(prr, XMLH REL_NS "<Relationship Id=\"rId1\" Type=\"" RT "slideMaster\" Target=\"slideMasters/slideMaster1.xml\"/><Relationship Id=\"rId2\" Type=\"" RT "presProps\" Target=\"presProps.xml\"/><Relationship Id=\"rId3\" Type=\"" RT "viewProps\" Target=\"viewProps.xml\"/><Relationship Id=\"rId4\" Type=\"" RT "theme\" Target=\"theme/theme1.xml\"/><Relationship Id=\"rId5\" Type=\"" RT "tableStyles\" Target=\"tableStyles.xml\"/>");
    for (int i = 0; i < nslides; i++) sbF(prr, "<Relationship Id=\"rId%d\" Type=\"" RT "slide\" Target=\"slides/slide%d.xml\"/>", 10 + i, i + 1);
    sbS(prr, "</Relationships>");
    sbS(&E[k].data, XMLH "<p:presentationPr " PNS "/>"); E[k++].name = "ppt/presProps.xml";
    sbS(&E[k].data, XMLH "<p:viewPr " PNS "><p:normalViewPr><p:restoredLeft sz=\"15620\"/><p:restoredTop sz=\"94660\"/></p:normalViewPr><p:gridSpacing cx=\"72008\" cy=\"72008\"/></p:viewPr>"); E[k++].name = "ppt/viewProps.xml";
    sbS(&E[k].data, XMLH "<a:tblStyleLst xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\" def=\"{5C22544A-7EE6-4342-B048-85BDC9FD1C3A}\"/>"); E[k++].name = "ppt/tableStyles.xml";
    pTheme(&E[k].data); E[k++].name = "ppt/theme/theme1.xml";
    pMaster(&E[k].data); E[k++].name = "ppt/slideMasters/slideMaster1.xml";
    sbS(&E[k].data, XMLH REL_NS "<Relationship Id=\"rId1\" Type=\"" RT "slideLayout\" Target=\"../slideLayouts/slideLayout1.xml\"/><Relationship Id=\"rId2\" Type=\"" RT "slideLayout\" Target=\"../slideLayouts/slideLayout2.xml\"/><Relationship Id=\"rId3\" Type=\"" RT "theme\" Target=\"../theme/theme1.xml\"/></Relationships>"); E[k++].name = "ppt/slideMasters/_rels/slideMaster1.xml.rels";
    for (int l = 1; l <= 2; l++) {
        pLayout(&E[k].data, l); E[k++].name = l == 1 ? "ppt/slideLayouts/slideLayout1.xml" : "ppt/slideLayouts/slideLayout2.xml";
        sbS(&E[k].data, XMLH REL_NS "<Relationship Id=\"rId1\" Type=\"" RT "slideMaster\" Target=\"../slideMasters/slideMaster1.xml\"/></Relationships>"); E[k++].name = l == 1 ? "ppt/slideLayouts/_rels/slideLayout1.xml.rels" : "ppt/slideLayouts/_rels/slideLayout2.xml.rels";
    }
    for (int i = 0; i < nslides; i++) {
        snprintf(names[2 * i], 48, "ppt/slides/slide%d.xml", i + 1); pSlideXml(&E[k].data, &slides[i]); E[k++].name = names[2 * i];
        snprintf(names[2 * i + 1], 48, "ppt/slides/_rels/slide%d.xml.rels", i + 1);
        sbF(&E[k].data, XMLH REL_NS "<Relationship Id=\"rId1\" Type=\"" RT "slideLayout\" Target=\"../slideLayouts/slideLayout%d.xml\"/></Relationships>", slides[i].kind == 1 ? 2 : 1); E[k++].name = names[2 * i + 1];
    }
    zipUp(E, k);
    free(E);
}

/* ---- 명령 ---- */
JDH_COMMAND(setPptx, const char *path, const char *name) { if (openFile("setPptx", path, name, ".pptx")) mode = 3; }
JDH_COMMAND(addTitleSlide, const char *t, const char *sub) { if (!need("addTitleSlide", 3)) return; if (pNew(1, t, sub)) count++; }
JDH_COMMAND(addSlide, const char *t) { if (!need("addSlide", 3)) return; if (pNew(2, t, "")) count++; }
JDH_COMMAND(addSubBullet, const char *t) { if (!need("addSubBullet", 3)) return; pPara(3, t, strlen(t), 0); }

static void build(void) {
    if (!dirty && zip) return;
    if (mode == 2) buildXlsx(); else if (mode == 3) buildPptx(); else buildDocx();
}

JDH_COMMAND(writeTo, void *p, int n) {
    if (!need("writeTo", 0)) return;
    build();
    if (n != zipn) {
        char m[400]; snprintf(m, sizeof m, "OfficeMaster: writeTo 의 버퍼 크기 (%d 바이트) 가 문서 크기 (%d 바이트) 와 다릅니다 — var data call b = jaw.share(ofm.size); 로 만든 뒤 내용을 더 넣지 말고 바로 writeTo 하세요", n, zipn);
        jdh_error(m); return;
    }
    memcpy(p, zip, (size_t)zipn);
}

JDH_COMMAND(save, void) {
    if (!need("save", 0)) return;
    build();
    if (jdh_file_write(file, zip, zipn) != zipn) {
        char m[600]; snprintf(m, sizeof m, "OfficeMaster: '%s' 에 저장하지 못했습니다 — 웹에서는 파일 허락이 필요하고, 프로젝트 밖 (.. · 절대 경로) 에는 못 씀 (PC 아무 곳에 저장하려면 writeTo + jaw.saveExFile)", file);
        jdh_error(m);
    }
}

JDH_VALUE(const char *, file) { return file; }
JDH_VALUE(int, size) { if (!opened) return 0; build(); return zipn; }
JDH_VALUE(int, count) { return count; }
JDH_VALUE(int, slides) { return opened && mode == 3 ? nslides : 0; }
JDH_VALUE(int, row) { return opened && mode == 2 && nsheets ? sheets[cur].maxRow + 1 : 0; }
