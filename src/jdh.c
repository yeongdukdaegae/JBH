/* jdh — JawBreaker Development Helper 명령
 *   라이브러리 틀 만들기 · 검사 · 굽기(.jbx) · 프로젝트에 적용
 *   라이브러리는 C 로 한 번만 씀 — jdh lib build 가 웹용(WebAssembly)으로 컴파일해 C 소스와 함께 .jbx 에 담음
 *   .jbx: "JBLX" u32 개수 · (u32 경로 길이 · 경로 · u32 크기 · 내용)…   (모두 little-endian)
 *         jdl.json (선언) · lib.wasm (웹용) · native/… (C 소스 · EXE 용) · doc/… (설명서 · 폴더의 lore.md 는 doc/lore.md 로)
 */
#include "../win/version.h"   /* JDH_VERSION ("0.8.7a" 꼴 · 끝 글자 = 같은 번호의 고친 판) · 설치 프로그램 · exe 버전 정보도 여기서 */
#define JDH_ENGINE_MAJOR 1
#define JDH_ENGINE_MINOR 9   /* 이 JDH 와 짝인 엔진 버전 (에디터의 JB_VER = 주.부.수) */
#define JDH_ENGINE_PATCH 3
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <stdint.h>
#include <ctype.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/wait.h>
#include <fcntl.h>
#endif
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#define MKDIR(p) mkdir(p, 0755)
#endif

/* ---------- 작은 도구 ---------- */
static int DIE_PAUSE = 0;   /* 오류로 끝날 때 Enter 를 기다림 (jbdev 가 띄운 창이 바로 닫히지 않게) */
static void die(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); fputs("✖ ", stderr); vfprintf(stderr, fmt, ap); fputc('\n', stderr); va_end(ap);
    if (DIE_PAUSE) { fputs("Enter 를 누르면 닫힙니다…", stderr); fflush(stderr); getchar(); }
    exit(1);
}
static void *xalloc(size_t n) { void *p = malloc(n ? n : 1); if (!p) die("메모리가 부족합니다"); return p; }
static char *xdup(const char *s) { size_t n = strlen(s); char *r = xalloc(n + 1); memcpy(r, s, n + 1); return r; }
static char *fmtdup(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); int n = vsnprintf(NULL, 0, fmt, ap); va_end(ap);
    char *r = xalloc(n + 1); va_start(ap, fmt); vsnprintf(r, n + 1, fmt, ap); va_end(ap); return r;
}
static int isDir(const char *p) { struct stat st; return !stat(p, &st) && S_ISDIR(st.st_mode); }
static int isFile(const char *p) { struct stat st; return !stat(p, &st) && S_ISREG(st.st_mode); }
static unsigned char *readAll(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = xalloc(n + 1); size_t r = fread(b, 1, n, f); fclose(f); b[r] = 0; if (len) *len = r; return b;
}
static void writeAll(const char *path, const void *data, size_t len) {
    FILE *f = fopen(path, "wb"); if (!f) die("파일을 쓸 수 없습니다: %s", path);
    if (len && fwrite(data, 1, len, f) != len) die("파일을 쓰다가 실패했습니다: %s", path);
    fclose(f);
}
static void mkdirs(const char *path) {   /* 중간 폴더까지 */
    char *p = xdup(path);
    for (char *q = p + 1; *q; q++) if (*q == '/' || *q == '\\') { char c = *q; *q = 0; MKDIR(p); *q = c; }
    MKDIR(p); free(p);
}
static const char *baseName(const char *p) { const char *a = strrchr(p, '/'), *b = strrchr(p, '\\'); const char *s = a > b ? a : b; return s ? s + 1 : p; }
static int endsWith(const char *s, const char *t) { size_t a = strlen(s), b = strlen(t); return a >= b && !strcmp(s + a - b, t); }

/* ---------- JSON (읽기만) ---------- */
enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ };
typedef struct JV { int k; double num; char *str; struct JV **items; char **keys; int n; } JV;
typedef struct { const char *s; const char *err; } JP;
static void jws(JP *p) { while (*p->s == ' ' || *p->s == '\t' || *p->s == '\n' || *p->s == '\r') p->s++; }
static JV *jnew(int k) { JV *v = xalloc(sizeof *v); memset(v, 0, sizeof *v); v->k = k; return v; }
static void utf8put(char **w, unsigned c) {
    if (c < 0x80) *(*w)++ = (char)c;
    else if (c < 0x800) { *(*w)++ = (char)(0xC0 | (c >> 6)); *(*w)++ = (char)(0x80 | (c & 63)); }
    else if (c < 0x10000) { *(*w)++ = (char)(0xE0 | (c >> 12)); *(*w)++ = (char)(0x80 | ((c >> 6) & 63)); *(*w)++ = (char)(0x80 | (c & 63)); }
    else { *(*w)++ = (char)(0xF0 | (c >> 18)); *(*w)++ = (char)(0x80 | ((c >> 12) & 63)); *(*w)++ = (char)(0x80 | ((c >> 6) & 63)); *(*w)++ = (char)(0x80 | (c & 63)); }
}
static char *jstr(JP *p) {
    if (*p->s != '"') { p->err = "문자열이 필요합니다"; return NULL; }
    p->s++;
    char *out = xalloc(strlen(p->s) + 1), *w = out;
    while (*p->s && *p->s != '"') {
        if (*p->s == '\\') {
            p->s++;
            switch (*p->s) {
                case 'n': *w++ = '\n'; break; case 't': *w++ = '\t'; break; case 'r': *w++ = '\r'; break;
                case 'b': *w++ = '\b'; break; case 'f': *w++ = '\f'; break;
                case 'u': {
                    unsigned c = 0; for (int i = 1; i <= 4; i++) { if (!isxdigit((unsigned char)p->s[i])) { p->err = "\\u 뒤에는 16진수 4자리가 옵니다"; free(out); return NULL; } char h[2] = { p->s[i], 0 }; c = c * 16 + (unsigned)strtol(h, NULL, 16); }
                    p->s += 4;
                    if (c >= 0xD800 && c < 0xDC00 && p->s[1] == '\\' && p->s[2] == 'u') {
                        unsigned d = 0; int okh = 1; for (int i = 3; i <= 6; i++) { if (!isxdigit((unsigned char)p->s[i])) { okh = 0; break; } char h[2] = { p->s[i], 0 }; d = d * 16 + (unsigned)strtol(h, NULL, 16); }
                        if (okh && d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); p->s += 6; }
                    }
                    utf8put(&w, c); break;
                }
                case 0: p->err = "문자열이 끝나지 않았습니다"; free(out); return NULL;
                default: *w++ = *p->s;
            }
            p->s++;
        } else *w++ = *p->s++;
    }
    if (*p->s != '"') { p->err = "문자열이 끝나지 않았습니다"; free(out); return NULL; }
    p->s++; *w = 0; return out;
}
static JV *jval(JP *p, int depth) {
    if (depth > 64) { p->err = "너무 깊게 겹쳐 있습니다"; return NULL; }
    jws(p);
    if (*p->s == '"') { char *s = jstr(p); if (!s) return NULL; JV *v = jnew(J_STR); v->str = s; return v; }
    if (*p->s == '{' || *p->s == '[') {
        int obj = *p->s == '{'; JV *v = jnew(obj ? J_OBJ : J_ARR); p->s++; jws(p);
        if (*p->s == (obj ? '}' : ']')) { p->s++; return v; }
        for (;;) {
            char *key = NULL;
            if (obj) { jws(p); key = jstr(p); if (!key) return NULL; jws(p); if (*p->s != ':') { p->err = "':' 이 필요합니다"; return NULL; } p->s++; }
            JV *it = jval(p, depth + 1); if (!it) return NULL;
            v->items = realloc(v->items, sizeof(JV*) * (v->n + 1)); v->keys = realloc(v->keys, sizeof(char*) * (v->n + 1));
            v->items[v->n] = it; v->keys[v->n] = key; v->n++;
            jws(p);
            if (*p->s == ',') { p->s++; continue; }
            if (*p->s == (obj ? '}' : ']')) { p->s++; return v; }
            p->err = obj ? "',' 나 '}' 이 필요합니다" : "',' 나 ']' 이 필요합니다"; return NULL;
        }
    }
    if (!strncmp(p->s, "true", 4)) { p->s += 4; JV *v = jnew(J_BOOL); v->num = 1; return v; }
    if (!strncmp(p->s, "false", 5)) { p->s += 5; return jnew(J_BOOL); }
    if (!strncmp(p->s, "null", 4)) { p->s += 4; return jnew(J_NULL); }
    char *end; double d = strtod(p->s, &end);
    if (end == p->s) { p->err = "값이 필요합니다"; return NULL; }
    p->s = end; JV *v = jnew(J_NUM); v->num = d; return v;
}
static JV *jparse(const char *text, const char **err, int *line) {
    JP p = { text, NULL };
    if ((unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) p.s += 3;   /* BOM */
    JV *v = jval(&p, 0);
    if (v) { jws(&p); if (*p.s) { p.err = "선언 뒤에 남는 글자가 있습니다"; v = NULL; } }
    if (!v) { *err = p.err ? p.err : "읽을 수 없습니다"; int ln = 1; for (const char *q = text; q < p.s; q++) if (*q == '\n') ln++; *line = ln; }
    return v;
}
static JV *jget(JV *o, const char *key) { if (!o || o->k != J_OBJ) return NULL; for (int i = 0; i < o->n; i++) if (!strcmp(o->keys[i], key)) return o->items[i]; return NULL; }
static const char *jgets(JV *o, const char *key) { JV *v = jget(o, key); return v && v->k == J_STR ? v->str : NULL; }

/* ---------- 라이브러리 폴더 읽기 · 검사 ---------- */
typedef struct { char *name; unsigned char *data; size_t len; } Ent;
typedef struct {
    char *dir, *id, *version;
    char **csrc; int ncsrc;      /* native/ 의 C 파일 (폴더 기준 경로) */
    unsigned char *man; size_t manLen;
    JV *json;
    Ent *ents; int nents;
    int errors, warns;
    int reqMa, reqMi, needEng;   /* 선언의 requires.engine (없으면 -1) · 리스트 · 행렬 인자를 쓰면 needEng = 3 (엔진 1.3 부터) */
} Lib;
static void lerr(Lib *L, const char *fmt, ...) { va_list ap; va_start(ap, fmt); fputs("  ✖ ", stdout); vprintf(fmt, ap); putchar('\n'); va_end(ap); L->errors++; }
static void lwarn(Lib *L, const char *fmt, ...) { va_list ap; va_start(ap, fmt); fputs("  ⚠ ", stdout); vprintf(fmt, ap); putchar('\n'); va_end(ap); L->warns++; }
static int inSet(const char *s, const char **set) { for (; *set; set++) if (!strcmp(s, *set)) return 1; return 0; }
/* 인자 형식 — 하나짜리 (int · float · string · bit · color · mat12) · 리스트 "[int, string]" (정해진 개수) · "[int, ...]" (몇 개든 · 0개도)
 *   · 행렬 "matrix[2, 3]" (크기 자리에 ... 를 쓰면 아무 크기) — 에디터의 jbxPT 와 같은 규칙 */
enum { PK_INT = 1, PK_FLOAT, PK_STRING, PK_BIT, PK_COLOR, PK_MAT12, PK_LIST, PK_MAT, PK_JSON, PK_ANY_, PK_BUF };   /* PK_BUF = 공유 버퍼 "buffer" (C: void * · int 바이트 수) — 실행기의 JDH_T_BUF 와 같은 번호 */   /* PK_JSON = compound 인자 (엔진 1.8 · C 에는 JSON 글자) */
typedef struct { int k, n, var, el[8], r, c; } PTy;
#define PT_HELP "int · float · string · bit · color · mat12 · compound (JSON 글자 · 엔진 1.8) · buffer (공유 버퍼 · void * · int 바이트 수 · 0.10.2) · [int, float] (리스트 · 항목은 int · float · string · bit 를 8개까지) · [int, ...] (몇 개든) · matrix[2, 3] (행렬 · 크기 자리에 ... 를 쓰면 아무 크기)"
static int ptCode(const char *t, size_t n) {
    static const char *nm[] = { "int", "float", "string", "bit", "color", "mat12" };
    for (int i = 0; i < 6; i++) if (strlen(nm[i]) == n && !strncmp(t, nm[i], n)) return i + 1;
    if (n == 8 && !strncmp(t, "compound", 8)) return PK_JSON;
    if (n == 6 && !strncmp(t, "buffer", 6)) return PK_BUF;
    return 0;
}
static const char *ptSkip(const char *p) { while (*p == ' ' || *p == '\t') p++; return p; }
static int ptParse(const char *s, PTy *o) {
    memset(o, 0, sizeof *o);
    const char *p = ptSkip(s), *e = p + strlen(p); while (e > p && (e[-1] == ' ' || e[-1] == '\t')) e--;
    if (e == p) return 0;
    if (*p != '[' && strncmp(p, "matrix", 6)) { o->k = ptCode(p, (size_t)(e - p)); return o->k != 0; }
    if (*p == 'm') {   /* matrix[행, 열] */
        p = ptSkip(p + 6); if (*p != '[' || e[-1] != ']') return 0; p++;
        int d[2];
        for (int q = 0; q < 2; q++) {
            p = ptSkip(p);
            if (!strncmp(p, "...", 3)) { d[q] = 0; p += 3; }
            else { if (*p < '1' || *p > '9') return 0; long v = 0; while (*p >= '0' && *p <= '9') { v = v * 10 + (*p++ - '0'); if (v > 100000) return 0; } d[q] = (int)v; }
            p = ptSkip(p);
            if (*p != (q ? ']' : ',')) return 0;
            p++;
        }
        if (ptSkip(p) != e) return 0;
        o->k = PK_MAT; o->r = d[0]; o->c = d[1]; return 1;
    }
    /* [형식, 형식] · [형식, ...] */
    if (e[-1] != ']') return 0;
    p++; e--;
    for (;;) {
        p = ptSkip(p); const char *q = p; while (q < e && *q != ',' && *q != ' ' && *q != '\t') q++;
        if (q - p == 3 && !strncmp(p, "...", 3)) {
            if (o->n != 1 || o->var) return 0;   /* ... 는 [형식, ...] 꼴로만 */
            o->var = 1;
        } else {
            int c = ptCode(p, (size_t)(q - p));
            if (!c || c > PK_BIT || o->var || o->n >= 8) return 0;
            o->el[o->n++] = c;
        }
        p = ptSkip(q);
        if (p == e) break;
        if (*p != ',') return 0;
        p++;
    }
    if (!o->n) return 0;
    o->k = PK_LIST; return 1;
}
/* 이 인자가 C 에서 몇 칸인지 (EXE 의 JdhArg 칸 · wasm 의 인자) */
static int ptSlots(const PTy *t) { return t->k == PK_MAT12 || t->k == PK_BUF ? 2 : t->k == PK_LIST ? (t->var ? 2 : t->n) : t->k == PK_MAT ? 1 + !t->r + !t->c : 1; }
static const char *ptCty(int k) { return k == PK_FLOAT ? "double" : k == PK_STRING || k == PK_COLOR || k == PK_JSON ? "const char *" : "int"; }
/* C 의 인자 꼴 (안내 문구용) */
static char *ptProto(const PTy *t, char *b, size_t n) {
    if (t->k == PK_MAT12) snprintf(b, n, "double x, double y");
    else if (t->k == PK_BUF) snprintf(b, n, "void *buf, int bytes");
    else if (t->k == PK_LIST && t->var) snprintf(b, n, "%s, int n", t->el[0] == PK_FLOAT ? "const double *items" : t->el[0] == PK_STRING ? "const char *const *items" : "const int *items");
    else if (t->k == PK_LIST) { b[0] = 0; for (int i = 0; i < t->n; i++) { size_t L = strlen(b); snprintf(b + L, n - L, "%s%s", i ? ", " : "", ptCty(t->el[i])); } }
    else if (t->k == PK_MAT) snprintf(b, n, "const double *m%s%s", t->r ? "" : ", int rows", t->c ? "" : ", int cols");
    else snprintf(b, n, "%s", ptCty(t->k));
    return b;
}
static const char *VT[] = { "int", "float", "string", "bit", "compound", NULL };
static const char *ctyOf(const char *t);
static const char *PERMS[] = { "draw", "objects.read", "objects.write", "files.read", "files.write", "store", "network", "server", NULL };
static const char *BUILTIN[] = { "jawbreaker", "Zerver", "Store", "Locmitt", "DisPlayer", "obJector", "colliders", "Canvas", "Magellan", "soundMaster", "mozzarella", "SeongBin", "YunMint", "jook", "wakppuBall", "Fluwery", "SteamFunk", "GLManager", "KefRame", "PageJaw", "Terra", "optix", NULL };
static const char *HOSTKEYS[] = { "values", NULL };
/* 이름 규칙: 영문 · 숫자 · _ (첫 글자는 숫자 아님) · UTF-8 글자(한글 등)도 허용 */
static int okName(const char *s) {
    if (!*s || isdigit((unsigned char)*s)) return 0;
    for (; *s; s++) { unsigned char c = (unsigned char)*s; if (!(isalnum(c) || c == '_' || c >= 0x80)) return 0; }
    return 1;
}
static int okRelPath(const char *p) { return *p && p[0] != '/' && p[0] != '\\' && !strstr(p, "..") && !strchr(p, ':'); }
static void addEnt(Lib *L, const char *name, unsigned char *data, size_t len) {
    L->ents = realloc(L->ents, sizeof(Ent) * (L->nents + 1));
    L->ents[L->nents].name = xdup(name); L->ents[L->nents].data = data; L->ents[L->nents].len = len; L->nents++;
}
static int cmpStr(const void *a, const void *b) { return strcmp(*(char*const*)a, *(char*const*)b); }
static void addFolder(Lib *L, const char *sub) {   /* doc/ · native/ 바로 아래 파일을 이름 순으로 */
    char *dir = fmtdup("%s/%s", L->dir, sub); DIR *d = opendir(dir); if (!d) { free(dir); return; }
    char **names = NULL; int n = 0; struct dirent *e;
    while ((e = readdir(d))) { if (e->d_name[0] == '.') continue; names = realloc(names, sizeof(char*) * (n + 1)); names[n++] = xdup(e->d_name); }
    closedir(d);
    qsort(names, n, sizeof(char*), cmpStr);
    for (int i = 0; i < n; i++) {
        char *p = fmtdup("%s/%s", dir, names[i]);
        if (isFile(p)) { size_t len; unsigned char *b = readAll(p, &len); if (b) { char *nm = fmtdup("%s/%s", sub, names[i]); addEnt(L, nm, b, len); free(nm); } }
        free(p); free(names[i]);
    }
    free(names); free(dir);
}
static Lib *libLoad(const char *dir) {
    Lib *L = xalloc(sizeof *L); memset(L, 0, sizeof *L); L->reqMa = L->reqMi = -1;
    L->dir = xdup(dir);
    size_t dl = strlen(L->dir); while (dl > 1 && (L->dir[dl-1] == '/' || L->dir[dl-1] == '\\')) L->dir[--dl] = 0;
    char *mp = fmtdup("%s/jdl.json", L->dir);
    L->man = readAll(mp, &L->manLen);
    if (!L->man) die("%s 가 없습니다 — 라이브러리 폴더(jdl.json 이 있는 곳)에서 실행하거나 폴더를 적어 주세요", mp);
    const char *err; int line = 0;
    L->json = jparse((char*)L->man, &err, &line);
    if (!L->json) die("%s:%d  선언을 읽을 수 없습니다 — %s", mp, line, err);
    free(mp);
    return L;
}
static void libCheck(Lib *L) {
    JV *j = L->json;
    if (j->k != J_OBJ) { lerr(L, "jdl.json 은 { } 로 시작해야 합니다"); return; }
    JV *ver = jget(j, "jdl");
    if (!ver || ver->k != J_NUM || ver->num != 1) lerr(L, "\"jdl\": 1 이 필요합니다 (선언 형식 번호)");
    const char *id = jgets(j, "id");
    if (!id) lerr(L, "\"id\" (라이브러리 이름) 가 필요합니다");
    else if (!okName(id)) lerr(L, "id '%s' 은(는) 쓸 수 없습니다 — 글자 · 숫자 · _ 만, 숫자로 시작하지 않게", id);
    else if (inSet(id, BUILTIN)) lerr(L, "id '%s' 은(는) 내장 라이브러리 이름이라 쓸 수 없습니다", id);
    else L->id = xdup(id);
    const char *v = jgets(j, "version");
    if (!v) lerr(L, "\"version\" 이 필요합니다 (예: \"1.0.0\")");
    else { int ok = *v != 0; for (const char *q = v; *q; q++) if (!(isalnum((unsigned char)*q) || *q == '.' || *q == '-' || *q == '_')) ok = 0; if (!ok) lerr(L, "version '%s' 에는 글자 · 숫자 · . - _ 만 씁니다", v); else L->version = xdup(v); }
    /* 권한 */
    JV *pm = jget(j, "permissions");
    if (pm) {
        if (pm->k != J_ARR) lerr(L, "\"permissions\" 는 [ ] 목록이어야 합니다");
        else for (int i = 0; i < pm->n; i++) {
            if (pm->items[i]->k == J_STR && !strcmp(pm->items[i]->str, "server") && L->needEng < 6) L->needEng = 6;
            if (pm->items[i]->k != J_STR || !inSet(pm->items[i]->str, PERMS)) lerr(L, "알 수 없는 권한입니다: %s (쓸 수 있는 것: draw · objects.read · objects.write · files.read · files.write · store · network · server)", pm->items[i]->k == J_STR ? pm->items[i]->str : "(문자열 아님)");
        }
    }
    { const char *en = jgets(jget(j, "requires"), "engine");
      JV *enj = jget(jget(j, "requires"), "engine");
      if (enj && !en) lerr(L, "requires.engine 은 \">=1.2\" 꼴의 문자열이어야 합니다");
      if (en) {
          /* 에디터와 같은 규칙: 앞뒤 빈칸 · ">=" · 빈칸 · 주.부[.수] 만 */
          int ma = -1, mi = -1, pa = 0, okf = 0; const char *q = en; while (*q == ' ' || *q == '\t') q++;
          if (!strncmp(q, ">=", 2)) {
              q += 2; while (*q == ' ' || *q == '\t') q++;
              if (isdigit((unsigned char)*q)) { ma = (int)strtol(q, (char **)&q, 10);
                  if (*q == '.' && isdigit((unsigned char)q[1])) { mi = (int)strtol(q + 1, (char **)&q, 10);
                      if (*q == '.' && isdigit((unsigned char)q[1])) pa = (int)strtol(q + 1, (char **)&q, 10);
                      while (*q == ' ' || *q == '\t') q++;
                      okf = !*q; } }
          }
          if (okf) { L->reqMa = ma; L->reqMi = mi; }
          if (!okf) lerr(L, "requires.engine 은 \">=1.2\" 꼴로 씁니다 (받은 값: %s)", en);
          else if (ma > JDH_ENGINE_MAJOR || (ma == JDH_ENGINE_MAJOR && (mi > JDH_ENGINE_MINOR || (mi == JDH_ENGINE_MINOR && pa > JDH_ENGINE_PATCH)))) lerr(L, "requires.engine 이 이 JDH 의 엔진(%d.%d.%d)보다 높습니다: %s", JDH_ENGINE_MAJOR, JDH_ENGINE_MINOR, JDH_ENGINE_PATCH, en);
      } }
    /* 필요한 내장 라이브러리 */
    JV *rq = jget(jget(j, "requires"), "libs");
    if (rq) {
        if (rq->k != J_ARR) lerr(L, "\"requires\".\"libs\" 는 [ ] 목록이어야 합니다");
        else for (int i = 0; i < rq->n; i++) if (rq->items[i]->k != J_STR || !inSet(rq->items[i]->str, BUILTIN)) lerr(L, "requires.libs 에는 내장 라이브러리 이름만 씁니다: %s", rq->items[i]->k == J_STR ? rq->items[i]->str : "(문자열 아님)");
    }
    if (jget(j, "web")) lerr(L, "\"web\" (JS 구현) 은 더 이상 쓰지 않습니다 — 구현은 C 로 한 번만 쓰고 \"native\" 에 적습니다");
    /* C 구현 */
    JV *nt = jget(j, "native");
    if (!nt || nt->k != J_ARR || !nt->n) lerr(L, "\"native\" (C 구현 파일 목록) 가 필요합니다 (예: [\"native/%s.c\"])", L->id ? L->id : "lib");
    else for (int i = 0; i < nt->n; i++) {
        if (nt->items[i]->k != J_STR || !okRelPath(nt->items[i]->str)) { lerr(L, "native 경로가 올바르지 않습니다"); continue; }
        const char *np = nt->items[i]->str;
        if (strncmp(np, "native/", 7) || strchr(np + 7, '/') || !(endsWith(np, ".c") || endsWith(np, ".cpp"))) { lerr(L, "C · C++ 파일은 native/ 폴더 바로 아래의 .c · .cpp 파일이어야 합니다: %s", np); continue; }
        char *fp = fmtdup("%s/%s", L->dir, np);
        if (!isFile(fp)) lerr(L, "C 구현 파일이 없습니다: %s", np);
        else { L->csrc = realloc(L->csrc, sizeof(char*) * (L->ncsrc + 1)); L->csrc[L->ncsrc++] = xdup(np); }
        free(fp);
    }
    /* 명령어 */
    JV *cm = jget(j, "commands"); int ncmd = 0;
    if (cm && cm->k != J_OBJ) lerr(L, "\"commands\" 는 { } 여야 합니다");
    else if (cm) for (int i = 0; i < cm->n; i++) {
        const char *name = cm->keys[i]; JV *c = cm->items[i]; ncmd++;
        if (!okName(name)) { lerr(L, "명령어 이름 '%s' 은(는) 쓸 수 없습니다", name); continue; }
        if (inSet(name, HOSTKEYS)) { lerr(L, "'%s' 은(는) 명령어 이름으로 쓸 수 없습니다 (값 목록에 쓰는 이름)", name); continue; }
        for (int k = 0; k < i; k++) if (!strcmp(cm->keys[k], name)) lerr(L, "명령어 '%s' 이(가) 두 번 선언되었습니다", name);
        if (c->k != J_OBJ) { lerr(L, "명령어 '%s' 의 선언은 { \"params\": [ … ] } 꼴이어야 합니다", name); continue; }
        JV *ps = jget(c, "params");
        if (!ps || ps->k != J_ARR) lerr(L, "명령어 '%s': \"params\" 목록이 필요합니다 (인자가 없으면 [])", name);
        else if (ps->n > 8) lerr(L, "명령어 '%s': 인자는 8개까지입니다 (받은 것: %d개)", name, ps->n);
        else { int slots = 0, coll = 0; PTy pt;
            for (int k = 0; k < ps->n; k++) {
                if (ps->items[k]->k != J_STR || !ptParse(ps->items[k]->str, &pt)) { lerr(L, "명령어 '%s' 의 %d번째 인자 형식 '%s' 은(는) 쓸 수 없습니다 (%s)", name, k + 1, ps->items[k]->k == J_STR ? ps->items[k]->str : "?", PT_HELP); continue; }
                slots += ptSlots(&pt); if (pt.k == PK_LIST || pt.k == PK_MAT) coll = 1;
                if (pt.k == PK_JSON && L->needEng < 8) L->needEng = 8;
            }
            if (slots > 64) lerr(L, "명령어 '%s': 인자가 C 에서 너무 많습니다 (리스트 항목을 모두 합쳐 64칸까지 · 받은 것: %d칸)", name, slots);
            if (coll && L->needEng < 3) L->needEng = 3;
        }
        { JV *rv = jget(c, "returns");   /* 돌려주는 값 (엔진 1.8) — 식 안에서 별칭.명령어(…) 로 받음 */
          if (rv) { if (rv->k != J_STR || !inSet(rv->str, VT)) lerr(L, "명령어 '%s': \"returns\" 는 int · float · string · bit · compound 중 하나입니다", name);
                    else if (L->needEng < 8) L->needEng = 8; } }
    }
    /* 값 */
    JV *vs = jget(j, "values"); int nval = 0;
    if (vs && vs->k != J_OBJ) lerr(L, "\"values\" 는 { \"이름\": \"형식\" } 꼴이어야 합니다");
    else if (vs) for (int i = 0; i < vs->n; i++) {
        const char *name = vs->keys[i]; nval++;
        if (!okName(name)) { lerr(L, "값 이름 '%s' 은(는) 쓸 수 없습니다", name); continue; }
        if (vs->items[i]->k != J_STR || !inSet(vs->items[i]->str, VT)) lerr(L, "값 '%s' 의 형식은 int · float · string · bit · compound 중 하나여야 합니다", name);
        else if (!strcmp(vs->items[i]->str, "compound") && L->needEng < 6) L->needEng = 6;
        if (cm && cm->k == J_OBJ && jget(cm, name)) lerr(L, "'%s' 이(가) 명령어와 값 양쪽에 선언되었습니다", name);
    }
    if (!ncmd && !nval) lwarn(L, "명령어도 값도 선언하지 않았습니다");
    if (L->needEng && (L->reqMa < 1 || (L->reqMa == 1 && L->reqMi < L->needEng)))
        lwarn(L, "%s 엔진 1.%d 부터 씁니다 — \"requires\": { \"engine\": \">=1.%d\" } 로 적어 두면 예전 에디터가 알기 쉬운 오류를 냅니다", L->needEng >= 8 ? "명령어의 \"returns\" 는" : L->needEng >= 6 ? "compound 값 · server 권한은" : "리스트 · 행렬 인자는", L->needEng, L->needEng);
}

/* ---------- C → WebAssembly 컴파일 · 결과 검사 ---------- */
static char *EXEDIR = NULL;   /* jdh 실행 파일이 있는 폴더 (찾지 못하면 NULL) */
static char *homeDir(void) {   /* JDH 설치 폴더: JDH_HOME, 없으면 실행 파일의 위 폴더 */
    const char *h = getenv("JDH_HOME");
    if (h && *h && isDir(h)) return xdup(h);
    if (EXEDIR) { char *p = fmtdup("%s/..", EXEDIR); if (isDir(p)) return p; free(p); }
    return NULL;
}
static char *sdkDir(void) {
    const char *e = getenv("JDH_SDK"); if (e && *e) return xdup(e);
    char *h = homeDir(); if (h) { char *p = fmtdup("%s/sdk", h), *f = fmtdup("%s/jdh.h", p); int ok = isFile(f); free(f); if (ok) return p; free(p); }
    return NULL;
}
/* 컴파일러 명령 (따옴표까지 붙인 꼴): JDH_ZIG → 설치 폴더의 toolchain/zig → PATH 의 zig */
static char *zigCmd(void) {
    const char *e = getenv("JDH_ZIG"); if (e && *e) return xdup(e);
    char *h = homeDir();
    if (h) {
#ifdef _WIN32
        char *p = fmtdup("%s\\toolchain\\zig\\zig.exe", h);
#else
        char *p = fmtdup("%s/toolchain/zig/zig", h);
#endif
        if (isFile(p)) { char *q = fmtdup("\"%s\"", p); free(p); return q; }
        free(p);
    }
    return xdup("zig");
}
static char *catf(char *a, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt); int n = vsnprintf(NULL, 0, fmt, ap); va_end(ap);
    size_t al = strlen(a); a = realloc(a, al + n + 1); va_start(ap, fmt); vsnprintf(a + al, n + 1, fmt, ap); va_end(ap); return a;
}
static int compileWasm(Lib *L, const char *out) {
    char *sdk = sdkDir();
    if (!sdk) { lerr(L, "jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요"); return 0; }
    char *zig = zigCmd();
    int cpp = 0; for (int i = 0; i < L->ncsrc; i++) if (endsWith(L->csrc[i], ".cpp")) cpp = 1;   /* C++ 가 있으면 zig c++ (libc++ · 예외 끔) */
    char *cmd = fmtdup("%s %s -target wasm32-wasi -mexec-model=reactor -O2 -s -Wall -Wno-unused-function%s -I\"%s\" -o \"%s\"", zig, cpp ? "c++" : "cc", cpp ? " -fno-exceptions" : "", sdk, out);
    for (int i = 0; i < L->ncsrc; i++) cmd = catf(cmd, " \"%s/%s\"", L->dir, L->csrc[i]);
#ifdef _WIN32
    char *full = fmtdup("\"%s\"", cmd);   /* cmd.exe: 따옴표로 시작하는 명령은 통째로 한 번 더 감쌈 */
#else
    char *full = xdup(cmd);
#endif
    remove(out);
    fflush(stdout);
    int r = system(full);
    free(full); free(cmd); free(zig); free(sdk);
    if (r != 0 || !isFile(out)) { lerr(L, "C 구현을 컴파일하지 못했습니다 (위 메시지를 확인하세요 · 컴파일러가 없으면 JDH 를 다시 설치)"); return 0; }
    return 1;
}
/* wasm 읽기: 내보낸 함수 이름 → 꼴 (인자 형식들 '>' 결과 형식들 · i = 32비트 정수, d = double, 그 밖은 ?) */
typedef struct { const unsigned char *p, *end; int bad; } WR;
static uint32_t wleb(WR *r) { uint32_t v = 0; int sh = 0; for (;;) { if (r->p >= r->end) { r->bad = 1; return 0; } unsigned char b = *r->p++; v |= (uint32_t)(b & 0x7F) << sh; if (!(b & 0x80)) return v; sh += 7; if (sh > 35) { r->bad = 1; return 0; } } }
static char wty(unsigned char t) { return t == 0x7F ? 'i' : t == 0x7C ? 'd' : t == 0x7E ? 'l' : t == 0x7D ? 'f' : '?'; }
typedef struct { char *name; char *sig; } WExp;
static char **WIMP; static int NWIMP;   /* 마지막으로 읽은 wasm 이 엔진(jdh)에서 가져다 쓰는 함수 */
/* host 함수 → 필요한 권한 (NULL = 늘 쓸 수 있음) — 에디터의 JBX_HOST 와 같게 */
static const char *HOSTFN[][2] = {
    {"log", NULL}, {"error", NULL}, {"call", NULL}, {"lang", NULL}, {"tr", NULL},
    {"draw_clear", "draw"}, {"draw_layer", "draw"}, {"draw_rect", "draw"}, {"draw_circle", "draw"}, {"draw_line", "draw"}, {"draw_text", "draw"},
    {"obj_exists", "objects.read"}, {"obj_pos", "objects.read"}, {"obj_scale", "objects.read"}, {"obj_vel", "objects.read"}, {"obj_color", "objects.read"}, {"obj_text", "objects.read"},
    {"obj_set_pos", "objects.write"}, {"obj_set_scale", "objects.write"}, {"obj_set_vel", "objects.write"}, {"obj_set_color", "objects.write"}, {"obj_set_text", "objects.write"},
    {"file_size", "files.read"}, {"file_read", "files.read"}, {"file_write", "files.write"},
    {"store_set", "store"}, {"store_get", "store"}, {"store_remove", "store"}, {"store_append", "store"},
    {"http_request", "network"}, {"http_status", "network"}, {"http_size", "network"}, {"http_read", "network"}, {"http_close", "network"},
    {"ws_open", "network"}, {"ws_state", "network|server"}, {"ws_send", "network|server"}, {"ws_peek", "network|server"}, {"ws_recv", "network|server"}, {"ws_close", "network|server"},   /* | = 둘 중 하나 (서버가 받은 WebSocket 도 같은 함수) */
    {"srv_listen", "server"}, {"srv_listen_tls", "server"}, {"srv_port", "server"}, {"srv_limit", "server"}, {"srv_close", "server"}, {"srv_next", "server"}, {"srv_ws", "server"},
    {"req_info", "server"}, {"req_size", "server"}, {"req_read", "server"}, {"req_respond", "server"},
    {"jaw_setup", NULL}, {"jaw_send", NULL}, {"jaw_wait", NULL}, {"jaw_var", NULL}, {"jaw_house", NULL}, {"jaw_cmd", NULL}, {"jaw_use", NULL}, {"jaw_transmit", NULL}, {"jaw_tmed", NULL}, {"jaw_tmty", NULL}, {"jaw_tmcn", NULL},   /* JawHelper */
    {NULL, NULL}
};
/* 가져다 쓰는 host 함수가 모두 있는 것이고 그 권한이 선언에 있는지 — 문제마다 msg 를 부름 */
static int hostCheck(JV *perms, void (*msg)(void *, const char *, const char *), void *ud) {
    int bad = 0;
    for (int i = 0; i < NWIMP; i++) {
        int k = 0; while (HOSTFN[k][0] && strcmp(HOSTFN[k][0], WIMP[i])) k++;
        if (!HOSTFN[k][0]) { msg(ud, WIMP[i], NULL); bad++; continue; }
        const char *need = HOSTFN[k][1]; if (!need) continue;
        int has = 0; if (perms && perms->k == J_ARR) for (int q = 0; q < perms->n; q++) if (perms->items[q]->k == J_STR) {
            const char *pn = perms->items[q]->str; size_t pl = strlen(pn);
            for (const char *a = need; *a; ) { const char *b = strchr(a, '|'); size_t al = b ? (size_t)(b - a) : strlen(a); if (al == pl && !strncmp(a, pn, al)) has = 1; a += al + (b != NULL); }
        }
        if (!has) { msg(ud, WIMP[i], need); bad++; }
    }
    return bad;
}
static WExp *wasmExports(const unsigned char *b, size_t len, int *count) {
    *count = 0; NWIMP = 0;
    if (len < 8 || memcmp(b, "\0asm", 4)) return NULL;
    char **types = NULL; int ntypes = 0; uint32_t *ftype = NULL; int nfunc = 0, nimp = 0; uint32_t *itype = NULL;
    WExp *ex = NULL; WR r = { b + 8, b + len, 0 };
    while (r.p < r.end && !r.bad) {
        unsigned char id = *r.p++; uint32_t sz = wleb(&r); if (r.bad || (size_t)(r.end - r.p) < sz) break;
        WR s = { r.p, r.p + sz, 0 }; r.p += sz;
        if (id == 1) {
            uint32_t n = wleb(&s);
            for (uint32_t i = 0; i < n && !s.bad; i++) {
                if (s.p >= s.end || *s.p++ != 0x60) { s.bad = 1; break; }
                uint32_t np = wleb(&s); char *sig = xalloc(np + 40); uint32_t w = 0;
                for (uint32_t k = 0; k < np && s.p < s.end; k++) sig[w++] = wty(*s.p++);
                sig[w++] = '>';
                uint32_t nr = wleb(&s); for (uint32_t k = 0; k < nr && s.p < s.end && w < np + 38; k++) sig[w++] = wty(*s.p++);
                sig[w] = 0;
                types = realloc(types, sizeof(char*) * (ntypes + 1)); types[ntypes++] = sig;
            }
        } else if (id == 2) {
            uint32_t n = wleb(&s);
            for (uint32_t i = 0; i < n && !s.bad; i++) {
                uint32_t a = wleb(&s); const unsigned char *mod = s.p; s.p += a; uint32_t c = wleb(&s); const unsigned char *fn = s.p; s.p += c;
                if (s.p >= s.end) { s.bad = 1; break; }
                unsigned char kind = *s.p++;
                if (kind == 0) {
                    uint32_t t = wleb(&s); itype = realloc(itype, sizeof(uint32_t) * (nimp + 1)); itype[nimp++] = t;
                    if (a == 3 && !memcmp(mod, "jdh", 3) && c < 64) { char nm[64]; memcpy(nm, fn, c); nm[c] = 0; WIMP = realloc(WIMP, sizeof(char*) * (NWIMP + 1)); WIMP[NWIMP++] = xdup(nm); }
                }
                else if (kind == 1) { s.p++; uint32_t fl = wleb(&s); wleb(&s); if (fl & 1) wleb(&s); }
                else if (kind == 2) { uint32_t fl = wleb(&s); wleb(&s); if (fl & 1) wleb(&s); }
                else if (kind == 3) { s.p += 2; }
                else { s.bad = 1; }
            }
        } else if (id == 3) {
            uint32_t n = wleb(&s);
            for (uint32_t i = 0; i < n && !s.bad; i++) { uint32_t t = wleb(&s); ftype = realloc(ftype, sizeof(uint32_t) * (nfunc + 1)); ftype[nfunc++] = t; }
        } else if (id == 7) {
            uint32_t n = wleb(&s);
            for (uint32_t i = 0; i < n && !s.bad; i++) {
                uint32_t nl = wleb(&s); if ((size_t)(s.end - s.p) < nl + 1) { s.bad = 1; break; }
                char *name = xalloc(nl + 1); memcpy(name, s.p, nl); name[nl] = 0; s.p += nl;
                unsigned char kind = *s.p++; uint32_t idx = wleb(&s);
                if (kind != 0) { free(name); continue; }
                uint32_t t = idx < (uint32_t)nimp ? itype[idx] : (idx - nimp < (uint32_t)nfunc ? ftype[idx - nimp] : 0xFFFFFFFFu);
                ex = realloc(ex, sizeof(WExp) * (*count + 1));
                ex[*count].name = name; ex[*count].sig = t < (uint32_t)ntypes ? types[t] : "?"; (*count)++;
            }
        }
    }
    return ex;
}
static const char *expSig(WExp *ex, int n, const char *prefix, const char *name) {
    size_t pl = strlen(prefix);
    for (int i = 0; i < n; i++) if (!strncmp(ex[i].name, prefix, pl) && !strcmp(ex[i].name + pl, name)) return ex[i].sig;
    return NULL;
}
static void libHostMsg(void *ud, const char *fn, const char *perm) {
    Lib *L = ud;
    if (!perm) lerr(L, "jdh_%s 은(는) 엔진이 주는 함수가 아닙니다 (jdh.h 에 있는 것만 쓸 수 있습니다)", fn);
    else if (strchr(perm, '|')) lerr(L, "jdh_%s 을(를) 쓰려면 선언의 \"permissions\" 에 \"network\" 나 \"server\" 가 있어야 합니다", fn);
    else lerr(L, "jdh_%s 을(를) 쓰려면 선언의 \"permissions\" 에 \"%s\" 가 있어야 합니다", fn, perm);
}
/* 컴파일된 것이 선언과 맞는지: 명령어 · 값이 모두 있고 인자 형식이 같은지 */
static void checkWasm(Lib *L, const unsigned char *b, size_t len) {
    int n; WExp *ex = wasmExports(b, len, &n);
    if (!ex && !n) { lerr(L, "컴파일 결과를 읽을 수 없습니다"); return; }
    JV *cm = jget(L->json, "commands"), *vs = jget(L->json, "values");
    if (cm && cm->k == J_OBJ) for (int i = 0; i < cm->n; i++) {
        const char *name = cm->keys[i]; JV *ps = jget(cm->items[i], "params"); if (!ps || ps->k != J_ARR) continue;
        char want[256]; size_t w = 0; char proto[1024] = ""; int okp = 1;
        for (int k = 0; k < ps->n && w < sizeof want - 12; k++) {
            PTy t; char pb[256];
            if (ps->items[k]->k != J_STR || !ptParse(ps->items[k]->str, &t)) { okp = 0; break; }
            /* wasm 인자: float → f64 (d) · 나머지 (int · bit · 글자 주소 · 리스트 주소 · 개수) → i32 (i) */
            if (t.k == PK_LIST && !t.var) for (int q = 0; q < t.n && w < sizeof want - 12; q++) want[w++] = t.el[q] == PK_FLOAT ? 'd' : 'i';
            else if (t.k == PK_FLOAT || t.k == PK_MAT12) for (int q = 0; q < ptSlots(&t); q++) want[w++] = 'd';
            else for (int q = 0; q < ptSlots(&t); q++) want[w++] = 'i';
            ptProto(&t, pb, sizeof pb);
            if (strlen(proto) + strlen(pb) + 3 < sizeof proto) { if (k) strcat(proto, ", "); strcat(proto, pb); }
        }
        if (!okp) continue;
        JV *rv = jget(cm->items[i], "returns"); const char *rt = rv && rv->k == J_STR ? rv->str : NULL;
        want[w++] = '>'; if (rt) want[w++] = !strcmp(rt, "float") ? 'd' : 'i'; want[w] = 0; if (!ps->n) strcpy(proto, "void");
        char how[1200]; if (rt) snprintf(how, sizeof how, "JDH_FUNCTION(%s, %s, %s)", ctyOf(rt), name, proto); else snprintf(how, sizeof how, "JDH_COMMAND(%s, %s)", name, proto);
        const char *sig = expSig(ex, n, "jdh_cmd_", name);
        if (!sig) lerr(L, "명령어 '%s' 이(가) C 구현에 없습니다 — %s { … } 가 필요합니다", name, how);
        else if (strcmp(sig, want)) lerr(L, "명령어 '%s' 의 인자 · 돌려주는 값이 선언과 다릅니다 — 선언대로라면 %s", name, how);
    }
    if (vs && vs->k == J_OBJ) for (int i = 0; i < vs->n; i++) {
        const char *name = vs->keys[i]; if (vs->items[i]->k != J_STR) continue;
        const char *t = vs->items[i]->str, *want = !strcmp(t, "float") ? ">d" : ">i", *ct = !strcmp(t, "float") ? "double" : !strcmp(t, "string") || !strcmp(t, "compound") ? "const char *" : "int";
        const char *sig = expSig(ex, n, "jdh_val_", name);
        if (!sig) lerr(L, "값 '%s' 이(가) C 구현에 없습니다 — JDH_VALUE(%s, %s) { return …; } 가 필요합니다", name, ct, name);
        else if (strcmp(sig, want)) lerr(L, "값 '%s' 의 형식이 선언과 다릅니다 — 선언대로라면 JDH_VALUE(%s, %s)", name, ct, name);
    }
    /* 엔진 기능 (host 함수) 과 권한 */
    hostCheck(jget(L->json, "permissions"), libHostMsg, L);
    /* 선언에 없는데 구현에만 있는 것 */
    for (int i = 0; i < n; i++) {
        if (!strncmp(ex[i].name, "jdh_cmd_", 8) && !(cm && cm->k == J_OBJ && jget(cm, ex[i].name + 8))) lwarn(L, "C 구현의 명령어 '%s' 이(가) 선언(jdl.json)에 없습니다 — 코드에서 쓸 수 없습니다", ex[i].name + 8);
        if (!strncmp(ex[i].name, "jdh_val_", 8) && !(vs && vs->k == J_OBJ && jget(vs, ex[i].name + 8))) lwarn(L, "C 구현의 값 '%s' 이(가) 선언(jdl.json)에 없습니다 — 코드에서 쓸 수 없습니다", ex[i].name + 8);
    }
}
/* 선언 검사 → 컴파일 → 결과 검사 → 담을 파일 목록 */
static void libPrepare(Lib *L) {
    libCheck(L);
    if (L->errors) return;
    char *bd = fmtdup("%s/build", L->dir); mkdirs(bd);
    char *out = fmtdup("%s/lib.wasm", bd);
    if (compileWasm(L, out)) {
        size_t len; unsigned char *b = readAll(out, &len);
        if (!b) lerr(L, "컴파일 결과를 읽을 수 없습니다: %s", out);
        else { checkWasm(L, b, len); addEnt(L, "lib.wasm", b, len); }
    }
    for (int i = 0; i < L->ncsrc; i++) {
        char *fp = fmtdup("%s/%s", L->dir, L->csrc[i]); size_t len; unsigned char *b = readAll(fp, &len);
        if (b) addEnt(L, L->csrc[i], b, len);
        free(fp);
    }
    {   /* lore.md (라이브러리 폴더 바로 아래) = 설명서 한 장 → doc/lore.md 로 맨 앞에 · doc/ 폴더도 그대로 (doc/lore.md 도 있으면 폴더의 lore.md 가 이김) */
        char *lp = fmtdup("%s/lore.md", L->dir); size_t len; unsigned char *b = isFile(lp) ? readAll(lp, &len) : NULL;
        if (b) addEnt(L, "doc/lore.md", b, len);
        free(lp);
        int n0 = L->nents; addFolder(L, "doc");
        for (int i = n0; b && i < L->nents; i++) if (!strcmp(L->ents[i].name, "doc/lore.md")) {
            free(L->ents[i].name); free(L->ents[i].data); memmove(&L->ents[i], &L->ents[i + 1], sizeof(Ent) * (L->nents - i - 1)); L->nents--; break; }
    }
    {   /* lang/<언어>.json = 보이는 글 {"키": "글"} — jdh.h 의 jdh_tr · jdh_t 가 읽음 */
        int n0 = L->nents; addFolder(L, "lang");
        static const char *const CODES[] = {"lang/ko.json", "lang/en.json", "lang/ja.json", "lang/zh-CN.json", "lang/zh-TW.json", NULL};
        for (int i = n0; i < L->nents; i++) {
            int ok = 0; for (int c = 0; CODES[c]; c++) if (!strcmp(L->ents[i].name, CODES[c])) ok = 1;
            if (!ok) { lwarn(L, "%s: 언어 파일 이름은 ko · en · ja · zh-CN · zh-TW .json 중 하나입니다 — 쓰이지 않습니다", L->ents[i].name); continue; }
            char *t = xalloc(L->ents[i].len + 1); memcpy(t, L->ents[i].data, L->ents[i].len); t[L->ents[i].len] = 0;
            const char *err; int line; JV *j = jparse(t, &err, &line);
            if (!j) lerr(L, "%s %d번째 줄: JSON 이 올바르지 않습니다 — %s", L->ents[i].name, line, err);
            else if (j->k != J_OBJ) lerr(L, "%s: 맨 바깥은 {\"키\": \"글\", …} 이어야 합니다", L->ents[i].name);
            else for (int q = 0; q < j->n; q++) if (j->items[q]->k != J_STR) { lerr(L, "%s: '%s' 의 값이 글자가 아닙니다 (\"…\" 로)", L->ents[i].name, j->keys[q]); break; }
            free(t);
        }
    }
    free(out); free(bd);
}

/* ---------- .jbx 쓰기 · 읽기 ---------- */
static void put32(FILE *f, uint32_t v) { unsigned char b[4] = { (unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24) }; fwrite(b, 1, 4, f); }
static uint32_t get32(const unsigned char *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void jbxWrite(Lib *L, const char *out) {
    FILE *f = fopen(out, "wb"); if (!f) die("파일을 쓸 수 없습니다: %s", out);
    fwrite("JBLX", 1, 4, f); put32(f, (uint32_t)(L->nents + 1));
    put32(f, 8); fwrite("jdl.json", 1, 8, f); put32(f, (uint32_t)L->manLen); fwrite(L->man, 1, L->manLen, f);
    for (int i = 0; i < L->nents; i++) {
        size_t nl = strlen(L->ents[i].name);
        put32(f, (uint32_t)nl); fwrite(L->ents[i].name, 1, nl, f); put32(f, (uint32_t)L->ents[i].len); fwrite(L->ents[i].data, 1, L->ents[i].len, f);
    }
    if (fclose(f)) die("파일을 쓰다가 실패했습니다: %s", out);
}
/* .jbx 의 선언을 읽음 (id · version) — 없거나 깨졌으면 끝 */
static JV *jbxManifest(const char *path, unsigned char **raw, size_t *rawLen) {
    size_t len; unsigned char *b = readAll(path, &len);
    if (!b) die("파일을 열 수 없습니다: %s", path);
    if (len < 8 || memcmp(b, "JBLX", 4)) die("%s 은(는) .jbx 파일이 아니거나 손상되었습니다", path);
    uint32_t n = get32(b + 4); size_t p = 8;
    for (uint32_t k = 0; k < n; k++) {
        if (p + 4 > len) die("%s 이(가) 손상되었습니다", path);
        uint32_t nl = get32(b + p); p += 4; if (p + nl + 4 > len) die("%s 이(가) 손상되었습니다", path);
        const unsigned char *name = b + p; p += nl;
        uint32_t sz = get32(b + p); p += 4; if (p + sz > len) die("%s 이(가) 손상되었습니다", path);
        if (nl == 8 && !memcmp(name, "jdl.json", 8)) {
            char *t = xalloc(sz + 1); memcpy(t, b + p, sz); t[sz] = 0;
            const char *err; int line; JV *j = jparse(t, &err, &line);
            if (!j) die("%s 의 선언을 읽을 수 없습니다 — %s", path, err);
            if (raw) { *raw = b; *rawLen = len; } else free(b);
            return j;
        }
        p += sz;
    }
    die("%s 에 선언(jdl.json)이 없습니다", path); return NULL;
}

/* ---------- 명령 ---------- */
static const char *TPL_C =
"// %s — C 구현 (한 번만 씁니다: 웹에서는 WebAssembly 로, EXE 에서는 실행기와 함께 컴파일됩니다)\n"
"//   웹에서는 격리된 공간에서 실행됩니다: 에디터 · 저장 공간 · 프로젝트 파일에는 닿지 못합니다.\n"
"#include \"jdh.h\"\n"
"#include <stdio.h>\n"
"\n"
"static int count;\n"
"\n"
"// 명령어: 코드에서  별칭.hello(\"이름\");\n"
"JDH_COMMAND(hello, const char *name) {\n"
"    char line[256];\n"
"    count++;\n"
"    snprintf(line, sizeof line, \"%%s, %%s\", jdh_t(\"HELLO\"), name);   // 보이는 글은 lang/<언어>.json 에서 (jdh_t · 없으면 키 그대로)\n"
"    jdh_log(line);\n"
"}\n"
"\n"
"// 인자가 없는 명령어는 void\n"
"JDH_COMMAND(reset, void) { count = 0; }\n"
"\n"
"// 값: 코드에서  별칭.count   (명령어는 값을 돌려주지 않습니다 — 돌려줄 것은 값으로)\n"
"JDH_VALUE(int, count) { return count; }\n"
"\n"
"// 리스트 · 행렬 인자: jdl.json 에 \"[int, ...]\" · \"[float, string]\" · \"matrix[2, 3]\" 처럼 쓰고, C 에서 받는 꼴은 jdh.h 맨 위에 있습니다.\n"
"//   예)  \"avg\": { \"params\": [\"[float, ...]\"] }   →   JDH_COMMAND(avg, const double *items, int n) { … }\n"
"//\n"
"// 선택: JDH_INIT() { }  실행을 시작할 때 · JDH_FRAME(dt) { }  프레임마다 (dt = 지난 시간 ms) · JDH_STOP() { }  끝날 때\n"
"//\n"
"// 값 형식: int · float · string · bit · compound (C 는 JSON 글자를 돌려줌 — 예: return \"[1, \\\"a\\\", [2, 3]]\";)\n"
"//\n"
"// 엔진 기능 (그리기 · 오브젝트 읽기 · 쓰기 · 프로젝트 파일 읽기 · 네트워크 · 서버) 은 jdh.h 에 있습니다.\n"
"//   쓰려면 jdl.json 의 \"permissions\" 에 \"draw\" · \"objects.read\" · \"objects.write\" · \"files.read\" · \"files.write\" · \"store\" · \"network\" · \"server\" 중 필요한 것을 적습니다.\n"
"//   server = 이 PC 의 포트를 열고 HTTP · WebSocket 을 받음 (EXE 에서만): jdh_srv_listen(포트, JDH_SRV_LOCAL) 로 열고 JDH_FRAME 에서 jdh_srv_next · jdh_srv_ws 로 꺼냄.\n";
static const char *TPL_JDL =
"{\n"
"  \"jdl\": 1,\n"
"  \"id\": \"%s\",\n"
"  \"version\": \"0.1.0\",\n"
"  \"requires\": { \"engine\": \">=1.6\", \"libs\": [] },\n"
"  \"permissions\": [],\n"
"  \"commands\": {\n"
"    \"hello\": { \"params\": [\"string\"], \"doc\": { \"ko\": \"이름을 받아 인사를 로그에 찍음\" } },\n"
"    \"reset\": { \"params\": [] }\n"
"  },\n"
"  \"values\": { \"count\": \"int\" },\n"
"  \"native\": [\"native/%s.c\"]\n"
"}\n";
static const char *TPL_DOC =
"# %s\n"
"\n"
"이 파일 (lore.md) 이 라이브러리 설명서입니다. jdh lib build 가 .jbx 에 넣고, 편집기에서 .jbx 를 열면 보입니다.\n"
"\n"
"```\n"
"Use %s call 별칭;\n"
"\n"
"별칭.hello(\"이름\");     // 인사를 디버그 로그에 찍음\n"
"별칭.reset();            // 횟수를 0 으로\n"
"별칭.count               // 지금까지 hello 를 부른 횟수 (int)\n"
"```\n";
static int cmdNewLib(const char *id) {
    if (!okName(id)) die("라이브러리 이름 '%s' 은(는) 쓸 수 없습니다 — 글자 · 숫자 · _ 만, 숫자로 시작하지 않게", id);
    if (inSet(id, BUILTIN)) die("'%s' 은(는) 내장 라이브러리 이름이라 쓸 수 없습니다", id);
    if (isDir(id) || isFile(id)) die("이미 '%s' 이(가) 있습니다", id);
    char *p;
    p = fmtdup("%s/native", id); mkdirs(p); free(p);
    char *t;
    p = fmtdup("%s/jdl.json", id); t = fmtdup(TPL_JDL, id, id); writeAll(p, t, strlen(t)); free(p); free(t);
    p = fmtdup("%s/native/%s.c", id, id); t = fmtdup(TPL_C, id); writeAll(p, t, strlen(t)); free(p); free(t);
    p = fmtdup("%s/lore.md", id); t = fmtdup(TPL_DOC, id, id); writeAll(p, t, strlen(t)); free(p); free(t);
    p = fmtdup("%s/lang", id); mkdirs(p); free(p);   /* 보이는 글 — ko · en · ja · zh-CN · zh-TW */
    { static const char *const LF[][2] = {{"ko", "안녕하세요"}, {"en", "hello"}, {"ja", "こんにちは"}, {"zh-CN", "你好"}, {"zh-TW", "你好"}};
      for (int i = 0; i < 5; i++) { p = fmtdup("%s/lang/%s.json", id, LF[i][0]); t = fmtdup("{\n  \"HELLO\": \"%s\"\n}\n", LF[i][1]); writeAll(p, t, strlen(t)); free(p); free(t); } }
    printf("✔ 라이브러리 틀을 만들었습니다: %s/\n    jdl.json        선언 (명령어 · 값 · 권한)\n    native/%s.c  C 구현\n    lore.md         설명서 (doc/ 폴더에 여러 장을 둬도 됨)\n    lang/           보이는 글 (언어마다 {\"키\": \"글\"} · C 에서 jdh_t(\"키\"))\n  다음: cd %s → jdh lib check → jdh lib build\n", id, id, id);
    return 0;
}
/* 프로젝트의 run.bat — main 을 실행 (jdh run) · 줄 끝은 CRLF (cmd.exe) */
static const char *TPL_RUNBAT =
    "@echo off\r\n"
    "chcp 65001 >nul\r\n"
    "rem Jawbreaker: run this project's main (jdh run). Stop a long-running program (server) with Ctrl+C.\r\n"
    "cd /d \"%~dp0\"\r\n"
    "where jdh >nul 2>nul\r\n"
    "if errorlevel 1 (\r\n"
    "  echo jdh 를 찾을 수 없습니다 - JDH 가 설치되어 있는지 확인하세요.\r\n"
    "  pause\r\n"
    "  exit /b 1\r\n"
    ")\r\n"
    "jdh run .\r\n"
    "set JB_CODE=%errorlevel%\r\n"
    "rem JawBreaker Dev. (JDH_NOPAUSE=1) runs this without a window - only keep the window open when double-clicked\r\n"
    "if not defined JDH_NOPAUSE (\r\n"
    "  echo.\r\n"
    "  echo 실행이 끝났습니다 ^(종료 코드 %JB_CODE%^). 아무 키나 누르면 창을 닫습니다.\r\n"
    "  pause >nul\r\n"
    ")\r\n"
    "exit /b %JB_CODE%\r\n";
/* 리눅스 · macOS 의 run.sh — run.bat 과 같은 일 (터미널에서 ./run.sh · 파일 관리자에서 「실행」) */
static const char *TPL_RUNSH =
    "#!/bin/sh\n"
    "# Jawbreaker: run this project's main (jdh run). Stop a long-running program (server) with Ctrl+C.\n"
    "cd \"$(dirname \"$0\")\" || exit 1\n"
    "if ! command -v jdh >/dev/null 2>&1; then echo 'jdh 를 찾을 수 없습니다 - JDH 가 설치되어 있는지 (~/.local/bin) 확인하세요.'; exit 1; fi\n"
    "jdh run .\n"
    "code=$?\n"
    "if [ -z \"$JDH_NOPAUSE\" ] && [ -t 0 ]; then echo; printf '실행이 끝났습니다 (종료 코드 %s). Enter 를 누르면 닫습니다.' \"$code\"; read -r _; fi\n"
    "exit $code\n";
/* 리눅스 · macOS 의 server.sh — server.bat 과 같은 일 (jdh run . 이 main 의 종류 (jb · node · python · php) 를 보고 돌림) */
static const char *TPL_SERVERSH =
    "#!/bin/sh\n"
    "# Jawbreaker server: ./server.sh to start. Stop with Ctrl+C.\n"
    "cd \"$(dirname \"$0\")\" || exit 1\n"
    "if ! command -v jdh >/dev/null 2>&1; then echo 'jdh 를 찾을 수 없습니다 - JDH 가 설치되어 있는지 (~/.local/bin) 확인하세요.'; exit 1; fi\n"
    "exec jdh run .\n";
#ifdef _WIN32
#define SRV_SCRIPT "server.bat"
#else
#define SRV_SCRIPT "server.sh"
#endif
static int isServerProj(const char *pd) {   /* server.bat 또는 server.sh 가 있으면 서버 프로젝트 (다른 OS 에서 만든 것도) */
    char *a = fmtdup("%s/server.bat", pd), *b = fmtdup("%s/server.sh", pd); int r = isFile(a) || isFile(b); free(a); free(b); return r;
}
static int cmdNewProject(const char *name) {
    if (isDir(name) || isFile(name)) die("이미 '%s' 이(가) 있습니다", name);
    char *p = fmtdup("%s/lib", name); mkdirs(p); free(p);
    char *t = fmtdup("// Jawbreaker 프로젝트 파일 — 이 파일이 있는 폴더가 프로젝트 최상위입니다.\njbs 1\nname = %s\nmain = main.jb\n", baseName(name));
    p = fmtdup("%s/project.jbs", name); writeAll(p, t, strlen(t)); free(p); free(t);
    t = fmtdup("// 코드는 run{ } 안에 써야 실행됩니다.\nUse jawbreaker call jaw;\n\nrun{\n    print(\"Hello, %s\");\n}\n", baseName(name));
    p = fmtdup("%s/main.jb", name); writeAll(p, t, strlen(t)); free(p); free(t);
#ifdef _WIN32
    p = fmtdup("%s/run.bat", name); writeAll(p, TPL_RUNBAT, strlen(TPL_RUNBAT)); free(p);
    printf("✔ 프로젝트를 만들었습니다: %s/\n    run.bat  두 번 누르면 main 을 실행 (서버도 이 창에서 · 끝내려면 Ctrl+C)\n", name);
#else
    p = fmtdup("%s/run.sh", name); writeAll(p, TPL_RUNSH, strlen(TPL_RUNSH)); chmod(p, 0755); free(p);
    printf("✔ 프로젝트를 만들었습니다: %s/\n    run.sh  ./run.sh 로 main 을 실행 (서버도 이 창에서 · 끝내려면 Ctrl+C)\n", name);
#endif
    return 0;
}
/* 서버 틀은 SDK 의 templates/server/ 에 (server.jb · server.js · server.py · server-<종류>.bat · serverSettings.json · index.html) — 웹 판 에디터도 같은 파일을 씀 (editor/build.py 가 넣음) */
static unsigned char *tplRead(const char *sdk, const char *name, size_t *n) {
    char *src = fmtdup("%s/templates/server/%s", sdk, name); unsigned char *b = readAll(src, n);
    if (!b) die("서버 틀 파일이 없습니다: %s — JDH 를 다시 설치해 주세요", src);
    free(src); return b;
}
static void tplCopy(const char *sdk, const char *name, const char *dst) { size_t n; unsigned char *b = tplRead(sdk, name, &n); writeAll(dst, b, n); free(b); }
static void setMain(const char *pd, const char *mainf) {   /* project.jbs 의 main = 을 바꿈 (없으면 덧붙임) */
    char *jp = fmtdup("%s/project.jbs", pd); size_t n; char *t = (char *)readAll(jp, &n); if (!t) die("%s 을(를) 읽지 못했습니다", jp);
    char *o = xdup(""); int done = 0;
    for (char *l = t; *l; ) {
        char *e = strchr(l, '\n'); size_t L = e ? (size_t)(e - l) : strlen(l);
        char *q = l; while (*q == ' ' || *q == '\t') q++;
        if (!done && !strncmp(q, "main", 4) && (q[4] == ' ' || q[4] == '\t' || q[4] == '=')) { o = catf(o, "main = %s\n", mainf); done = 1; }
        else o = catf(o, "%.*s\n", (int)L, l);
        if (!e) break; l = e + 1;
    }
    if (!done) o = catf(o, "main = %s\n", mainf);
    writeAll(jp, o, strlen(o)); free(o); free(t); free(jp);
}
/* jdh new server <이름> [jb|node|python|php] — 서버 프로젝트 (main = server.jb · server.js · server.py · server.php · server.bat 으로 돎 · run.bat 없음 · serverSettings.json)
 *   이미 있는 프로젝트 폴더면 그 프로젝트를 서버로 지정 (main 을 서버 코드로 · 손대지 않은 run.bat 은 지움 · 원래 main 파일은 그대로 남음) */
static int cmdNewServer(const char *pd, const char *kind) {
    if (!kind) kind = "jb";
    if (strcmp(kind, "jb") && strcmp(kind, "node") && strcmp(kind, "python") && strcmp(kind, "php")) die("서버 종류는 jb · node · python · php 중 하나입니다: %s", kind);
    int conv = 0;
    if (isDir(pd)) { char *jbs = fmtdup("%s/project.jbs", pd); if (!isFile(jbs)) die("이미 '%s' 이(가) 있고 프로젝트 폴더 (project.jbs) 가 아닙니다", pd); free(jbs); conv = 1; }
    else if (isFile(pd)) die("이미 '%s' 이(가) 있습니다", pd);
    int js = !strcmp(kind, "node"), jb = !strcmp(kind, "jb"), ph = !strcmp(kind, "php");
    const char *code = jb ? "server.jb" : js ? "server.js" : ph ? "server.php" : "server.py";
    const char *bridgeF = jb ? NULL : js ? "jdh_bridge.js" : ph ? "jdh_bridge.php" : "jdh_bridge.py";
    const char *mine[] = {"server.bat", "server.sh", code, "serverSettings.json", bridgeF, NULL};
    for (int q = 0; mine[q]; q++) { char *x = fmtdup("%s/%s", pd, mine[q]); if (isFile(x)) die("이미 %s 이(가) 있습니다 — 이미 서버로 지정된 프로젝트입니다 (지우거나 이름을 바꾼 뒤 다시)", x); free(x); }
    char *p, *t;
    char *sdk = sdkDir(); if (!sdk) die("jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
    if (!conv) {
        p = fmtdup("%s/lib", pd); mkdirs(p); free(p);
        t = fmtdup("// Jawbreaker 프로젝트 파일 — 이 파일이 있는 폴더가 프로젝트 최상위입니다.\njbs 1\nname = %s\nmain = %s\n", baseName(pd), code);
        p = fmtdup("%s/project.jbs", pd); writeAll(p, t, strlen(t)); free(p); free(t);
    } else {
        setMain(pd, code);
        for (int q = 0; q < 2; q++) {   /* 서버는 server.bat · server.sh 로 — jdh 가 만든 그대로인 run.bat · run.sh 만 지움 */
            const char *rn = q ? "run.sh" : "run.bat", *tp = q ? TPL_RUNSH : TPL_RUNBAT;
            p = fmtdup("%s/%s", pd, rn); size_t n; unsigned char *b = readAll(p, &n);
            if (b && n == strlen(tp) && !memcmp(b, tp, n)) remove(p);
            else if (b) printf("  %s 을 고친 적이 있어 남겨 두었습니다 — 서버는 " SRV_SCRIPT " 로 띄우십시오\n", rn);
            free(b); free(p);
        }
    }
    if (jb) {
        p = fmtdup("%s/lib", pd); mkdirs(p); free(p);
        p = fmtdup("%s/server.jb", pd); tplCopy(sdk, "server.jb", p); free(p);
        /* 기본 서버 세팅: lib/zerkit.jbl (설정 · 기록 · HTTP 도우미) · lib/ServerKit.jbx (게임 파일을 웹으로 · C) · www/ — 이미 있으면 그대로 */
        const char *kit[][2] = {{"libs/zerkit.jbl", "lib/zerkit.jbl"}, {"libs/ServerKit.jbx", "lib/ServerKit.jbx"}};
        for (int q = 0; q < 2; q++) {
            p = fmtdup("%s/%s", pd, kit[q][1]); if (isFile(p)) { free(p); continue; }
            char *src = fmtdup("%s/%s", sdk, kit[q][0]); size_t n; unsigned char *b = readAll(src, &n);
            if (!b) die("기본 서버 세팅 파일이 없습니다: %s — JDH 를 다시 설치해 주세요", src);
            writeAll(p, b, n); free(p); free(b); free(src);
        }
        p = fmtdup("%s/www", pd); mkdirs(p); free(p);
        p = fmtdup("%s/www/index.html", pd);
        if (!isFile(p)) tplCopy(sdk, "index.html", p);
        free(p);
    } else {
        const char *bf = bridgeF;
        char *src = fmtdup("%s/bridge/%s", sdk, bf); size_t n; unsigned char *b = readAll(src, &n);
        if (!b) die("도우미 파일이 없습니다: %s — JDH 를 다시 설치해 주세요", src);
        p = fmtdup("%s/%s", pd, bf); writeAll(p, b, n); free(p); free(b); free(src);
        p = fmtdup("%s/%s", pd, code); tplCopy(sdk, code, p); free(p);
    }
    p = fmtdup("%s/serverSettings.json", pd); tplCopy(sdk, "serverSettings.json", p); free(p);
#ifdef _WIN32
    { char *bn = fmtdup("server-%s.bat", kind); p = fmtdup("%s/server.bat", pd); tplCopy(sdk, bn, p); free(p); free(bn); }
    printf("✔ %s (%s): %s/\n    server.bat           두 번 누르면 서버가 돎 (main = %s · 주소가 창에 나옴 · 끝내려면 Ctrl+C)\n    serverSettings.json  포트 · 이 PC 만 · 패킷 최대 · 초당 · 동시 접속 · 인증서\n    게임 (다른 프로젝트 · HTML · APK · EXE): zer.connect(\"srv\", \"ws://주소:7000\");\n",
        conv ? "프로젝트를 서버로 지정했습니다" : "서버 프로젝트를 만들었습니다", kind, pd, code);
#else
    p = fmtdup("%s/server.sh", pd); writeAll(p, TPL_SERVERSH, strlen(TPL_SERVERSH)); chmod(p, 0755); free(p);
    printf("✔ %s (%s): %s/\n    server.sh            ./server.sh 로 서버가 돎 (main = %s · 주소가 창에 나옴 · 끝내려면 Ctrl+C)\n    serverSettings.json  포트 · 이 PC 만 · 패킷 최대 · 초당 · 동시 접속 · 인증서\n    게임 (다른 프로젝트 · HTML · APK · EXE): zer.connect(\"srv\", \"ws://주소:7000\");\n",
        conv ? "프로젝트를 서버로 지정했습니다" : "서버 프로젝트를 만들었습니다", kind, pd, code);
#endif
    return 0;
}
static int cmdLibCheck(const char *dir, Lib **out) {
    Lib *L = libLoad(dir);
    printf("검사: %s\n", L->dir);
    libPrepare(L);
    if (L->errors) printf("✖ 오류 %d개%s\n", L->errors, L->warns ? fmtdup(" · 주의 %d개", L->warns) : "");
    else printf("✔ 문제 없음%s — %s %s\n", L->warns ? fmtdup(" (주의 %d개)", L->warns) : "", L->id, L->version);
    if (out) *out = L;
    return L->errors ? 1 : 0;
}
static int cmdLibBuild(const char *dir, const char *outArg) {
    Lib *L; if (cmdLibCheck(dir, &L)) { puts("  굽지 않았습니다 — 위 오류를 먼저 고치세요"); return 1; }
    char *out = outArg ? xdup(outArg) : fmtdup("%s/%s-%s.jbx", L->dir, L->id, L->version);
    jbxWrite(L, out);
    size_t total; unsigned char *b = readAll(out, &total); free(b);
    printf("✔ 구웠습니다: %s (%lu 바이트 · 파일 %d개)\n  적용: 프로젝트 폴더에서  jdh lib add %s\n", out, (unsigned long)total, L->nents + 1, out);
    return 0;
}
static const char *projDir(const char *arg) {
    const char *d = arg ? arg : ".";
    char *p = fmtdup("%s/project.jbs", d);
    if (!isFile(p)) die("%s 에 project.jbs 가 없습니다 — 프로젝트 폴더에서 실행하거나 폴더를 적어 주세요", d);
    free(p); return d;
}
/* 프로젝트의 사용자 라이브러리: lib 폴더의 .jbx (예전 프로젝트의 ext 폴더 것도 읽음) — 프로젝트 기준 상대 경로 ("lib/X.jbx") 를 이름 순으로 */
static char **jbxFind(const char *pd, int *count) {
    char **v = NULL; int n = 0;
    static const char *DIRS[] = {"lib", "ext"};
    for (int k = 0; k < 2; k++) {
        char *dir = fmtdup("%s/%s", pd, DIRS[k]); DIR *d = opendir(dir);
        if (d) { struct dirent *e; while ((e = readdir(d))) if (e->d_name[0] != '.' && endsWith(e->d_name, ".jbx")) { v = realloc(v, sizeof(char*) * (n + 1)); v[n++] = fmtdup("%s/%s", DIRS[k], e->d_name); } closedir(d); }
        free(dir);
    }
    if (n) qsort(v, n, sizeof(char*), cmpStr);
    *count = n; return v;
}
static int cmdLibAdd(const char *jbx, const char *projArg) {
    const char *pd = projDir(projArg);
    unsigned char *raw; size_t len;
    JV *j = jbxManifest(jbx, &raw, &len);
    const char *id = jgets(j, "id"), *ver = jgets(j, "version");
    if (!id || !okName(id)) die("%s 의 선언에 올바른 id 가 없습니다", jbx);
    char *ext = fmtdup("%s/lib", pd); mkdirs(ext);
    char *dst = fmtdup("%s/%s.jbx", ext, id);
    int had = isFile(dst);
    { char *old = fmtdup("%s/ext/%s.jbx", pd, id); if (isFile(old)) remove(old); free(old); }   /* 예전 자리 (ext/) 의 같은 라이브러리는 뺌 */
    writeAll(dst, raw, len);
    printf("✔ %s %s — %s: %s\n  코드에서:  Use %s call 별칭;\n", id, ver ? ver : "", had ? "새 파일로 바꿨습니다" : "프로젝트에 적용했습니다", dst, id);
    return 0;
}
static int cmdLibList(const char *projArg) {
    const char *pd = projDir(projArg);
    int nj; char **jl = jbxFind(pd, &nj);
    for (int q = 0; q < nj; q++) {
        char *p = fmtdup("%s/%s", pd, jl[q]); JV *j = jbxManifest(p, NULL, NULL);
        const char *id = jgets(j, "id"), *ver = jgets(j, "version");
        JV *cm = jget(j, "commands"), *vs = jget(j, "values"), *pm = jget(j, "permissions");
        printf("  %s %s — 명령어 %d개 · 값 %d개 · 권한: ", id ? id : "?", ver ? ver : "", cm && cm->k == J_OBJ ? cm->n : 0, vs && vs->k == J_OBJ ? vs->n : 0);
        if (!pm || pm->k != J_ARR || !pm->n) fputs("없음", stdout);
        else for (int i = 0; i < pm->n; i++) printf("%s%s", i ? ", " : "", pm->items[i]->k == J_STR ? pm->items[i]->str : "?");
        printf("  (%s)\n", jl[q]); free(p);
    }
    if (!nj) puts("  적용된 라이브러리가 없습니다 (lib/ 에 .jbx 가 없음)");
    return 0;
}
static int cmdLibRemove(const char *id, const char *projArg) {
    const char *pd = projDir(projArg);
    if (!okName(id)) die("라이브러리 이름이 올바르지 않습니다: %s", id);
    char *p = fmtdup("%s/lib/%s.jbx", pd, id);
    if (!isFile(p)) { free(p); p = fmtdup("%s/ext/%s.jbx", pd, id); }   /* 예전 자리 */
    if (!isFile(p)) die("이 프로젝트에 '%s' 라이브러리가 없습니다 (lib/%s.jbx)", id, id);
    if (remove(p)) die("지울 수 없습니다: %s", p);
    printf("✔ %s 을(를) 프로젝트에서 뺐습니다\n", id);
    return 0;
}

/* ---------- jdh build exe — 프로젝트를 Windows 실행 파일로 (사용자 라이브러리의 C 구현을 실행기와 함께 컴파일) ---------- */
typedef struct { char *name; const unsigned char *data; size_t len; } JEnt;
static JEnt *jbxEntries(const char *path, int *count) {
    size_t len; unsigned char *b = readAll(path, &len); *count = 0;
    if (!b) die("파일을 열 수 없습니다: %s", path);
    if (len < 8 || memcmp(b, "JBLX", 4)) die("%s 은(는) .jbx 파일이 아니거나 예전 형식입니다 — jdh lib build 로 다시 구워 주세요", path);
    uint32_t n = get32(b + 4); size_t p = 8; JEnt *e = xalloc(sizeof(JEnt) * (n + 1));
    for (uint32_t k = 0; k < n; k++) {
        if (p + 4 > len) die("%s 이(가) 손상되었습니다", path);
        uint32_t nl = get32(b + p); p += 4; if (p + nl + 4 > len) die("%s 이(가) 손상되었습니다", path);
        e[k].name = xalloc(nl + 1); memcpy(e[k].name, b + p, nl); e[k].name[nl] = 0; p += nl;
        uint32_t sz = get32(b + p); p += 4; if (p + sz > len) die("%s 이(가) 손상되었습니다", path);
        e[k].data = b + p; e[k].len = sz; p += sz;
    }
    *count = (int)n; return e;
}
static JEnt *jent(JEnt *e, int n, const char *name) { for (int i = 0; i < n; i++) if (!strcmp(e[i].name, name)) return &e[i]; return NULL; }
static int run(const char *cmd) {
#ifdef _WIN32
    char *full = fmtdup("\"%s\"", cmd);
#else
    char *full = xdup(cmd);
#endif
    fflush(stdout); int r = system(full); free(full); return r;
}
static const char *ctyOf(const char *t) { return !strcmp(t, "float") ? "double" : !strcmp(t, "string") || !strcmp(t, "color") || !strcmp(t, "compound") ? "const char *" : "int"; }
static int tcode(const char *t) { return !strcmp(t, "int") ? 1 : !strcmp(t, "float") ? 2 : !strcmp(t, "string") ? 3 : !strcmp(t, "bit") ? 4 : !strcmp(t, "color") ? 5 : !strcmp(t, "mat12") ? 6 : !strcmp(t, "compound") ? 9 : 0; }
static const char *slotOf(int k) { return k == PK_FLOAT ? "d" : k == PK_STRING || k == PK_COLOR || k == PK_JSON ? "s" : "i"; }
static char *cstrLit(const char *s) {   /* C 문자열 상수 (따옴표 포함) */
    char *o = xalloc(strlen(s) * 4 + 3), *w = o; *w++ = '"';
    for (; *s; s++) { unsigned char c = (unsigned char)*s; if (c == '"' || c == '\\') { *w++ = '\\'; *w++ = (char)c; } else if (c < 32) { w += sprintf(w, "\\%03o", c); } else *w++ = (char)c; }
    *w++ = '"'; *w = 0; return o;
}
/* 프로젝트 파일을 실행 파일 끝에 붙임: "JBPK" u32 개수 · (u32 경로 길이 · 경로 · u32 크기 · 내용)… · u64 시작 위치 · "JBPAYLD1" */
typedef struct { char **path; int n; } PList;
/* 게임에 넣지 않는 파일: 같은 프로젝트의 서버 쪽 (server.js · server.py · 도우미 · .bat) — 게임 (EXE · HTML · APK) 은 JB 만 돌림 */
static int KEEP_SRV;   /* node · python · php 서버 EXE: 서버 쪽 파일도 넣음 (실행기가 풀어서 node · python · php 로 돌림) */
static int KEEP_PY;    /* Use python: .py 는 게임 코드 (실행기 안의 파이썬이 돌림) */
static char *PY_BUNDLE;   /* build exe: SDK 의 python/ (Windows) · python-unix/ (리눅스 · 맥) 를 "__python/…" 로 같이 붙임 (실행기가 처음 실행 때 <EXE 이름>_data/python 에 풂) */
static const char *PY_SUB[4];   /* 그 가운데 넣을 폴더 (python-unix: common + 대상 CPU) · 없으면 전부 */
static int KEEP_JS; static PList JS_MODS;   /* JS 하위 언어: Use js · 흐름 .js · 그 파일들이 import 하는 .js — 이것만 게임에 들어감 */
static int codeUsesJs(const char *pd); static void jsModules(const char *pd, PList *out);
static int jsIsMod(const char *rel) { for (int i = 0; i < JS_MODS.n; i++) if (!strcmp(JS_MODS.path[i], rel)) return 1; return 0; }
static PList PY_MODS;   /* Use python 의 모듈 (Use 한 .py + 그 파일들이 import 하는 프로젝트 .py) — 이것만 게임에 들어감 · 서버 쪽 .py 는 따로 */
static int pyIsMod(const char *rel) { for (int i = 0; i < PY_MODS.n; i++) if (!strcmp(PY_MODS.path[i], rel)) return 1; return 0; }
static int srvSide(const char *n, const char *rel) {
    if (KEEP_SRV) return endsWith(n, ".bat") || endsWith(n, ".cmd") || endsWith(n, ".sh") || endsWith(n, ".pyc");
    if (KEEP_PY && !strncmp(rel, "lib/site/", 9)) return endsWith(n, ".pyc");   /* lib/site/ = pip 꾸러미 (sys.path) · 통째로 */
    if (KEEP_PY && endsWith(n, ".py")) return !pyIsMod(rel);
    if (KEEP_JS && (endsWith(n, ".js") || endsWith(n, ".mjs"))) return !jsIsMod(rel);
    static const char *X[] = {".js", ".mjs", ".cjs", ".ts", ".py", ".pyc", ".php", ".bat", ".cmd", ".sh", NULL};
    for (int i = 0; X[i]; i++) if (endsWith(n, X[i])) return 1;
    return 0;
}
static int isElf(const char *f) {   /* 리눅스 실행 파일 (확장자 없음 · 만든 게임 자신 · 예전에 만든 것) — .exe 처럼 넣지 않음 */
    FILE *h = fopen(f, "rb"); if (!h) return 0; char m[4] = {0}; size_t n = fread(m, 1, 4, h); fclose(h);
    return n == 4 && !memcmp(m, "\x7f" "ELF", 4);
}
/* zer.serve 로 내보내는 폴더 (예: public) — 그 안의 .js · .mjs · .ts 는 서버 쪽 스크립트가 아니라 브라우저가 받을 파일이라 EXE 에 넣음 */
static void allScan(const char *root, const char *rel, PList *pl);
static char **SERVE_DIRS; static int NSERVE;
static void serveDirsOf(const char *t) {
    for (const char *p = t; (p = strstr(p, "serve(")); p += 6) {
        if (p > t && (isalnum((unsigned char)p[-1]) || p[-1] == '_')) continue;
        const char *q = p + 6; char *arg[3] = {0}; int k = 0;
        while (k < 3) {
            while (*q == ' ' || *q == '\t') q++;
            if (*q != '"') break;
            const char *e = strchr(q + 1, '"'); if (!e) break;
            arg[k++] = fmtdup("%.*s", (int)(e - q - 1), q + 1); q = e + 1;
            while (*q == ' ' || *q == '\t') q++;
            if (k < 3 && *q++ != ',') break;
        }
        if (k == 3) {
            char *d = arg[2]; size_t L = strlen(d); while (L && d[L - 1] == '/') d[--L] = 0;
            if (*d && d[0] != '/' && !strchr(d, ':') && !strstr(d, "..")) { SERVE_DIRS = realloc(SERVE_DIRS, sizeof(char *) * (NSERVE + 1)); SERVE_DIRS[NSERVE++] = xdup(d); }
        }
        for (int i = 0; i < k; i++) free(arg[i]);
    }
}
static int inServeDir(const char *rel) {
    for (int i = 0; i < NSERVE; i++) { size_t L = strlen(SERVE_DIRS[i]); if (!strncmp(rel, SERVE_DIRS[i], L) && rel[L] == '/') return 1; }
    return 0;
}
static void projScan(const char *root, const char *rel, PList *pl) {
    char *dir = *rel ? fmtdup("%s/%s", root, rel) : xdup(root); DIR *d = opendir(dir); if (!d) { free(dir); return; }
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char *r2 = *rel ? fmtdup("%s/%s", rel, e->d_name) : xdup(e->d_name), *f2 = fmtdup("%s/%s", root, r2);
        if (isDir(f2)) {
            if ((!*rel && (!strcmp(e->d_name, "build") || !strcmp(e->d_name, "ext") || endsWith(e->d_name, "_data"))) || !strcmp(e->d_name, "node_modules") || !strcmp(e->d_name, "__pycache__")) { free(r2); free(f2); continue; }
            projScan(root, r2, pl); free(r2);
        } else if (isFile(f2) && !endsWith(e->d_name, ".exe") && !endsWith(e->d_name, ".zip") && !endsWith(e->d_name, ".apk") && !endsWith(e->d_name, ".aab") && !endsWith(e->d_name, ".nro") && !endsWith(e->d_name, ".jbx") && (inServeDir(r2) || !srvSide(e->d_name, r2)) && !(isElf(f2) && strncmp(r2, "lib/site/", 9))) {
            pl->path = realloc(pl->path, sizeof(char*) * (pl->n + 1)); pl->path[pl->n++] = r2;
        } else free(r2);
        free(f2);
    }
    closedir(d); free(dir);
}
static void rawScan(const char *root, const char *rel, PList *pl) {   /* 폴더 전부 (파이썬 묶음 · python.exe 는 뺌) */
    char *dir = *rel ? fmtdup("%s/%s", root, rel) : xdup(root); DIR *d = opendir(dir); if (!d) { free(dir); return; }
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || !strcmp(e->d_name, "__pycache__")) continue;
        char *r2 = *rel ? fmtdup("%s/%s", rel, e->d_name) : xdup(e->d_name), *f2 = fmtdup("%s/%s", root, r2);
        if (isDir(f2)) { rawScan(root, r2, pl); free(r2); }
        else if (isFile(f2) && strcmp(e->d_name, "python.exe") && strcmp(e->d_name, "pythonw.exe") && !endsWith(e->d_name, ".pyc")) { pl->path = realloc(pl->path, sizeof(char*) * (pl->n + 1)); pl->path[pl->n++] = r2; }
        else free(r2);
        free(f2);
    }
    closedir(d); free(dir);
}
static void put64(FILE *f, uint64_t v) { for (int i = 0; i < 8; i++) fputc((int)((v >> (8 * i)) & 255), f); }
static void appendPayload(const char *exe, const char *root) {
    PList pl = { NULL, 0 };
    { PList js = { NULL, 0 }; allScan(root, "", &js);   /* zer.serve 폴더 먼저 찾음 */
      for (int i = 0; i < js.n; i++) { if (endsWith(js.path[i], ".jb") || endsWith(js.path[i], ".jbl")) { char *fp = fmtdup("%s/%s", root, js.path[i]); char *t = (char *)readAll(fp, NULL); if (t) { serveDirsOf(t); free(t); } free(fp); } free(js.path[i]); }
      free(js.path); }
    projScan(root, "", &pl);
    int nproj = pl.n;
    if (PY_BUNDLE) { PList py = { NULL, 0 }; if (!PY_SUB[0]) rawScan(PY_BUNDLE, "", &py); for (int k = 0; k < 4 && PY_SUB[k]; k++) rawScan(PY_BUNDLE, PY_SUB[k], &py); for (int i = 0; i < py.n; i++) { pl.path = realloc(pl.path, sizeof(char*) * (pl.n + 1)); pl.path[pl.n++] = fmtdup("__python/%s", py.path[i]); free(py.path[i]); } free(py.path); }
    qsort(pl.path, pl.n, sizeof(char*), cmpStr);
    FILE *f = fopen(exe, "ab"); if (!f) die("실행 파일에 프로젝트를 붙일 수 없습니다: %s", exe);
    fseek(f, 0, SEEK_END); long start = ftell(f);
    fwrite("JBPK", 1, 4, f); put32(f, (uint32_t)pl.n);
    for (int i = 0; i < pl.n; i++) {
        char *fp = !strncmp(pl.path[i], "__python/", 9) ? fmtdup("%s/%s", PY_BUNDLE, pl.path[i] + 9) : fmtdup("%s/%s", root, pl.path[i]); size_t len; unsigned char *b = readAll(fp, &len);
        if (!b) die("파일을 읽을 수 없습니다: %s", fp);
        size_t nl = strlen(pl.path[i]);
        put32(f, (uint32_t)nl); fwrite(pl.path[i], 1, nl, f); put32(f, (uint32_t)len); fwrite(b, 1, len, f);
        free(b); free(fp);
    }
    put64(f, (uint64_t)start); fwrite("JBPAYLD1", 1, 8, f);
    if (fclose(f)) die("실행 파일을 쓰다가 실패했습니다: %s", exe);
    printf("  프로젝트 파일 %d개를 넣었습니다\n", nproj);
    if (pl.n > nproj) printf("  파이썬 (%d개 파일) 을 같이 넣었습니다 — 처음 실행할 때 <EXE 이름>_data/python 에 풉니다\n", pl.n - nproj);
}
static char *projName(const char *pd) {
    char *p = fmtdup("%s/project.jbs", pd); unsigned char *t = readAll(p, NULL); free(p);
    char *name = NULL;
    for (char *ln = strtok((char*)t, "\n"); ln; ln = strtok(NULL, "\n")) {
        while (*ln == ' ' || *ln == '\t') ln++;
        if (!strncmp(ln, "name", 4)) { char *eq = strchr(ln, '='); if (eq) { eq++; while (*eq == ' ' || *eq == '\t') eq++; size_t L = strlen(eq); while (L && (eq[L-1] == '\r' || eq[L-1] == ' ' || eq[L-1] == '\t')) eq[--L] = 0; if (L) name = xdup(eq); } }
    }
    if (!name) name = xdup("game");
    for (char *q = name; *q; q++) if (strchr("\\/:*?\"<>|", *q)) *q = '_';
    return name;
}
static void exeHostMsg(void *ud, const char *fn, const char *perm) {
    if (!perm) fprintf(stderr, "  ✖ %s: jdh_%s 은(는) 엔진이 주는 함수가 아닙니다\n", (const char *)ud, fn);
    else fprintf(stderr, "  ✖ %s: jdh_%s 은(는) \"%s\" 권한이 필요합니다\n", (const char *)ud, fn, strchr(perm, '|') ? "network\" 나 \"server" : perm);
}
/* console: 콘솔 창 프로그램으로 (print 가 그 창에 보임 · jdh run) · base: 실행기 (프로젝트를 붙이기 전) 를 여기에 두고
 *   다음에 같은 라이브러리 · 같은 SDK 면 다시 컴파일하지 않고 프로젝트만 붙임 (key 파일로 비교) */
static void copyFile(const char *from, const char *to) { size_t n; unsigned char *b = readAll(from, &n); writeAll(to, b, n); free(b); }
/* ---------- C · C++ 하위 언어 (엔진 1.8): 코드의  Use c "lib/x.c" call al;  ·  Use cpp "lib/x.cpp" call al;
 *   소스의 JB_EXPORT 함수 선언을 읽어 라이브러리 꼴 (jdl.json · 감싸는 jb_wrap.c) 을 만들고 .jbx 로 구움 → 다른 라이브러리와 같은 길
 *   id = "src_" + 경로 (글자 · 숫자 말고는 _) — 에디터 · 실행기의 srcId 와 같게 ---------- */
static char **SRCMAP; static int NSRCMAP;   /* build html: 프로젝트 경로 "lib/<id>.jbx" → 실제로 구운 파일 */
static char *srcId(const char *path) { char *id = fmtdup("src_%s", path); for (char *q = id + 4; *q; q++) if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9'))) *q = '_'; return id; }
typedef struct { char *id, *path, *jbx; int cs; } SrcLib;
static char **CSDLL; static int NCSDLL;   /* C# 하위 언어: 실행 파일 옆에 둘 DLL */
static char *cStrip(const char *t) {   /* 주석 · 글자 상수를 빈칸으로 (줄 수는 그대로) */
    char *o = xdup(t); size_t n = strlen(o);
    for (size_t i = 0; i < n; i++) {
        if (o[i] == '/' && o[i + 1] == '/') { while (i < n && o[i] != '\n') o[i++] = ' '; }
        else if (o[i] == '/' && o[i + 1] == '*') { o[i++] = ' '; o[i++] = ' '; while (i < n && !(o[i] == '*' && o[i + 1] == '/')) { if (o[i] != '\n') o[i] = ' '; i++; } if (i < n) { o[i++] = ' '; o[i] = ' '; } }
        else if (o[i] == '"' || o[i] == '\'') { char q = o[i++]; while (i < n && o[i] != q && o[i] != '\n') { if (o[i] == '\\' && i + 1 < n) o[i++] = ' '; o[i++] = ' '; } }
    }
    return o;
}
static void squash(char *t) {   /* 빈칸 정리: 앞뒤 · 여러 개 → 하나 · '*' 앞뒤 빈칸 없앰 */
    char *w = t; int sp = 0;
    for (char *r = t; *r; r++) { if (isspace((unsigned char)*r)) { sp = 1; continue; } if (sp && w > t && *r != '*' && w[-1] != '*') *w++ = ' '; sp = 0; *w++ = *r; }
    *w = 0;
}
/* C 형식 → jdl 형식 ("" = void) · 0 = 쓸 수 없음 */
static const char *cType(char *t, int ret) {
    squash(t);
    if (!strcmp(t, "int")) return "int";
    if (!strcmp(t, "bool") || !strcmp(t, "_Bool")) return "bit";
    if (!strcmp(t, "double")) return "float";
    if (!strcmp(t, "const char*") || !strcmp(t, "char const*") || !strcmp(t, "const char *")) return "string";
    if (!strcmp(t, "jb_json")) return "compound";
    if (!ret && !strcmp(t, "jb_buf")) return "buffer";   /* 공유 버퍼 (jaw.share) — 복사 없이 같은 메모리 */   /* JSON 글자 ↔ compound (jdh.h) */
    if (!ret && !strcmp(t, "jb_ints")) return "@int";      /* 뒤에 int 개수 → [int, ...] */
    if (!ret && !strcmp(t, "jb_floats")) return "@float";
    if (!ret && !strcmp(t, "jb_strs")) return "@string";
    if (!ret && !strcmp(t, "jb_matrix")) return "@matrix";   /* 뒤에 int 행 · int 열 → matrix[..., ...] */
    if (ret && !strcmp(t, "void")) return "";
    return NULL;
}
static void csBuild(const char *pd, SrcLib *S);
static SrcLib *srcLibs(const char *pd, int *count, int allowCs) {
    SrcLib *v = NULL; int n = 0;
    PList pl = { NULL, 0 }; projScan(pd, "", &pl);
    for (int i = 0; i < pl.n; i++) {
        if (!endsWith(pl.path[i], ".jb") && !endsWith(pl.path[i], ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, pl.path[i]); size_t tl; char *tx = (char *)readAll(fp, &tl); free(fp); if (!tx) continue;
        for (char *q = tx; (q = strstr(q, "se")); q++) {
            if (q == tx || (q[-1] != 'U' && q[-1] != 'u') || (q - 1 > tx && (isalnum((unsigned char)q[-2]) || q[-2] == '_'))) continue;
            char *r = q + 2; if (!isspace((unsigned char)*r)) continue; while (isspace((unsigned char)*r)) r++;
            int cpp = !strncmp(r, "cpp", 3) && isspace((unsigned char)r[3]), c = *r == 'c' && isspace((unsigned char)r[1]), cs = !strncmp(r, "cs", 2) && isspace((unsigned char)r[2]);
            if (!cpp && !c && !cs) continue;
            r += cpp ? 3 : cs ? 2 : 1; while (isspace((unsigned char)*r)) r++;
            if (*r != '"') continue; char *e = strchr(r + 1, '"'); if (!e) continue;
            char *path = xalloc(e - r); memcpy(path, r + 1, e - r - 1); path[e - r - 1] = 0;
            char *pp = path; while (pp[0] == '.' && pp[1] == '/') pp += 2;
            int dup = 0; for (int k = 0; k < n; k++) if (!strcmp(v[k].path, pp)) dup = 1;
            if (dup || !okRelPath(pp)) { free(path); continue; }
            if (cs) { if (!endsWith(pp, ".cs")) die("%s: Use cs 에는 .cs 파일을 적습니다 (받은 것: \"%s\")", pl.path[i], pp);
                      if (!allowCs) die("%s: Use cs (C# 하위 언어) 는 EXE 에서만 씁니다 — HTML · APK 로는 내보낼 수 없습니다 (웹에서는 C# 을 백엔드로: sdk/bridge/JdhBridge.cs)", pl.path[i]); }
            else if (cpp != endsWith(pp, ".cpp") || (!cpp && !endsWith(pp, ".c"))) die("%s: Use %s 에는 %s 파일을 적습니다 (받은 것: \"%s\")", pl.path[i], cpp ? "cpp" : "c", cpp ? ".cpp" : ".c", pp);
            v = realloc(v, sizeof(SrcLib) * (n + 1)); v[n].path = xdup(pp); v[n].id = srcId(pp); v[n].jbx = NULL; v[n].cs = cs; n++; free(path);
        }
        free(tx);
    }
    for (int i = 0; i < pl.n; i++) {   /* JAW_MAIN 이 있는 .c · .cpp = 흐름 (jaw.setup · sendto · setUpJaw · 시작 파일) — Use c 가 없어도 컴파일해 넣음 */
        const char *pp = pl.path[i]; if (!endsWith(pp, ".c") && !endsWith(pp, ".cpp")) continue;
        int dup = 0; for (int k = 0; k < n; k++) if (!strcmp(v[k].path, pp)) dup = 1;
        if (dup || !okRelPath(pp)) continue;
        char *fp = fmtdup("%s/%s", pd, pp); char *tx = (char *)readAll(fp, NULL); free(fp); if (!tx) continue;
        if (strstr(tx, "JAW_MAIN")) { v = realloc(v, sizeof(SrcLib) * (n + 1)); v[n].path = xdup(pp); v[n].id = srcId(pp); v[n].jbx = NULL; v[n].cs = 0; n++; }
        free(tx);
    }
    for (int k = 0; k < n; k++) {
        SrcLib *S = &v[k];
        if (S->cs) { csBuild(pd, S); continue; }
        char *src = fmtdup("%s/%s", pd, S->path); struct stat st;
        if (stat(src, &st) || !S_ISREG(st.st_mode)) die("Use %s \"%s\": 프로젝트에 그 파일이 없습니다", endsWith(S->path, ".cpp") ? "cpp" : "c", S->path);
        char *dir = fmtdup("%s/build/jdh/src/%s", pd, S->id), *out = fmtdup("%s.jbx", dir), *kp = fmtdup("%s.key", dir);
        char *key = fmtdup("jdh %s\n%s %lld %lld\n", JDH_VERSION, S->path, (long long)st.st_size, (long long)st.st_mtime);
        size_t kl = 0; unsigned char *kb = isFile(kp) && isFile(out) ? readAll(kp, &kl) : NULL;
        S->jbx = out;
        if (kb && kl == strlen(key) && !memcmp(kb, key, kl)) { free(kb); continue; }   /* 바뀌지 않았으면 다시 굽지 않음 */
        free(kb);
        /* JB_EXPORT 선언 읽기 */
        size_t sl; char *raw = (char *)readAll(src, &sl), *t = cStrip(raw);
        const char *base = strrchr(S->path, '/') ? strrchr(S->path, '/') + 1 : S->path;
        int isCpp = endsWith(S->path, ".cpp");
        char *cmds = xdup(""), *wrap = fmtdup("/* jdh 가 만든 파일 — %s 의 JB_EXPORT 함수를 엔진에 잇는 곳 */\n#include \"jdh.h\"\n#include <stdbool.h>\n", S->path);
        int nf = 0;
        for (char *q = t; (q = strstr(q, "JB_EXPORT")); q += 9) {
            if ((q > t && (isalnum((unsigned char)q[-1]) || q[-1] == '_')) || isalnum((unsigned char)q[9]) || q[9] == '_') continue;
            int line = 1; for (char *z = t; z < q; z++) if (*z == '\n') line++;
            char *lp = strchr(q, '('), *rp = lp ? strchr(lp, ')') : NULL;
            if (!lp || !rp) die("%s:%d  JB_EXPORT 뒤에는 함수 선언이 와야 합니다 (예: JB_EXPORT int add(int a, int b) { … })", S->path, line);
            char head[256]; size_t hl = lp - (q + 9); if (hl >= sizeof head) hl = sizeof head - 1; memcpy(head, q + 9, hl); head[hl] = 0;
            char *ne = head + strlen(head); while (ne > head && isspace((unsigned char)ne[-1])) ne--; *ne = 0;
            char *nb = ne; while (nb > head && (isalnum((unsigned char)nb[-1]) || nb[-1] == '_')) nb--;
            char name[128]; snprintf(name, sizeof name, "%s", nb); *nb = 0;
            if (!*name || !okName(name)) die("%s:%d  JB_EXPORT 함수의 이름을 읽을 수 없습니다", S->path, line);
            char rt[256]; snprintf(rt, sizeof rt, "%s", head); char rtc[256]; snprintf(rtc, sizeof rtc, "%s", rt); squash(rtc);
            const char *jr = cType(rt, 1);
            if (!jr) die("%s:%d  '%s' 의 돌려주는 형식 '%s' 은(는) 쓸 수 없습니다 (int · bool · double · const char * · void)", S->path, line, name, rtc);
            char ps[1024]; size_t pn = rp - lp - 1; if (pn >= sizeof ps) die("%s:%d  '%s' 의 인자가 너무 깁니다", S->path, line, name); memcpy(ps, lp + 1, pn); ps[pn] = 0;
            char pchk[1024]; snprintf(pchk, sizeof pchk, "%s", ps); squash(pchk);
            char *jp = xdup(""), *wp = xdup(""), *wc = xdup(""); int np = 0, nw = 0;
            char tys[24][256]; int nty = 0;   /* 인자마다 형식 (이름은 뗌) */
            if (*pchk && strcmp(pchk, "void")) for (char *tok = strtok(ps, ","); tok && nty < 24; tok = strtok(NULL, ",")) {
                char pt[256]; snprintf(pt, sizeof pt, "%s", tok); squash(pt);
                char *pe = pt + strlen(pt), *pb = pe; while (pb > pt && (isalnum((unsigned char)pb[-1]) || pb[-1] == '_')) pb--;
                snprintf(tys[nty], sizeof tys[nty], "%s", pt);
                if (pb > pt && (pb[-1] == ' ' || pb[-1] == '*')) tys[nty][pb - pt] = 0;   /* 끝의 이름을 뗌 */
                nty++;
            }
            for (int q = 0; q < nty; q++) {
                char tyc[256]; snprintf(tyc, sizeof tyc, "%s", tys[q]); squash(tyc);
                const char *jt = cType(tys[q], 0);
                if (!jt) die("%s:%d  '%s' 의 %d번째 인자 형식 '%s' 은(는) 쓸 수 없습니다 (int · bool · double · const char * · jb_ints · jb_floats · jb_strs + int 개수 · jb_matrix + int 행 · int 열 · jb_json · jb_buf)", S->path, line, name, q + 1, tyc);
                if (np >= 8) die("%s:%d  '%s' 의 인자는 8개까지입니다", S->path, line, name);
                const char *sep = np ? "," : "", *ws = nw ? ", " : "";
                if (jt[0] == '@') {   /* 배열 + 개수 · 행렬 + 행 · 열 */
                    int mat = !strcmp(jt, "@matrix"), need = mat ? 2 : 1;
                    for (int r = 1; r <= need; r++) { char nx[256]; snprintf(nx, sizeof nx, "%s", q + r < nty ? tys[q + r] : ""); squash(nx); if (strcmp(nx, "int")) die("%s:%d  '%s': %s 뒤에는 %s 가 와야 합니다", S->path, line, name, tyc, mat ? "int 행, int 열" : "int 개수"); }
                    const char *ct = !strcmp(jt, "@float") || mat ? "const double *" : !strcmp(jt, "@string") ? "const char *const *" : "const int *";
                    if (mat) { jp = catf(jp, "%s\"matrix[..., ...]\"", sep); wp = catf(wp, "%s%s a%d, int a%d, int a%d", ws, ct, nw, nw + 1, nw + 2); wc = catf(wc, "%sa%d, a%d, a%d", ws, nw, nw + 1, nw + 2); nw += 3; q += 2; }
                    else { jp = catf(jp, "%s\"[%s, ...]\"", sep, jt + 1); wp = catf(wp, "%s%s a%d, int a%d", ws, ct, nw, nw + 1); wc = catf(wc, "%sa%d, a%d", ws, nw, nw + 1); nw += 2; q += 1; }
                    np++; continue;
                }
                if (!strcmp(jt, "buffer")) { jp = catf(jp, "%s\"buffer\"", sep); wp = catf(wp, "%svoid *a%d, int a%d", ws, nw, nw + 1); wc = catf(wc, "%s(jb_buf){a%d, a%d}", ws, nw, nw + 1); nw += 2; np++; continue; }
                const char *jc = !strcmp(jt, "float") ? "double" : !strcmp(jt, "string") || !strcmp(jt, "compound") ? "const char *" : "int";
                jp = catf(jp, "%s\"%s\"", sep, jt);
                wp = catf(wp, "%s%s a%d", ws, jc, nw);
                wc = catf(wc, "%s%sa%d", ws, !strcmp(jt, "bit") ? "(bool)" : "", nw);
                nw++; np++;
            }
            /* 원래 함수의 C 선언 (C++ 도 extern "C" 이름이라 C 로 부를 수 있음) */
            char *proto = xdup("");
            { char pp2[1024]; size_t pn2 = rp - lp - 1; memcpy(pp2, lp + 1, pn2); pp2[pn2] = 0; char *pt2 = cStrip(pp2); squash(pt2); proto = catf(proto, "%s %s(%s);\n", rtc, name, *pt2 ? pt2 : "void"); free(pt2); }
            const char *wr = !strcmp(jr, "float") ? "double" : !strcmp(jr, "string") || !strcmp(jr, "compound") ? "const char *" : "int";
            wrap = catf(wrap, "%s", proto);
            if (*jr) wrap = catf(wrap, "JDH_FUNCTION(%s, %s, %s) { return %s%s(%s); }\n", wr, name, np ? wp : "void", !strcmp(jr, "bit") ? "(int)" : "", name, wc);
            else wrap = catf(wrap, "JDH_COMMAND(%s, %s) { %s(%s); }\n", name, np ? wp : "void", name, wc);
            cmds = catf(cmds, "%s\"%s\":{\"params\":[%s]%s%s%s}", nf ? "," : "", name, jp, *jr ? ",\"returns\":\"" : "", jr, *jr ? "\"" : "");
            nf++; free(jp); free(wp); free(wc); free(proto);
        }
        if (!nf && !strstr(t, "JAW_MAIN")) die("%s: JB_EXPORT 를 붙인 함수가 없습니다 — Jawbreaker 에서 부를 함수 앞에 JB_EXPORT 를 붙이세요 (#include \"jdh.h\")", S->path);
        mkdirs(dir); char *nd = fmtdup("%s/native", dir); mkdirs(nd);
        char *man = fmtdup("{\"jdl\":1,\"id\":\"%s\",\"version\":\"0\",\"permissions\":[\"draw\",\"objects.read\",\"objects.write\",\"files.read\",\"network\",\"server\"],\"requires\":{\"engine\":\">=1.8\"},\"commands\":{%s},\"native\":[\"native/%s\",\"native/jb_wrap.c\"]}", S->id, cmds, base);
        char *p1 = fmtdup("%s/jdl.json", dir), *p2 = fmtdup("%s/%s", nd, base), *p3 = fmtdup("%s/jb_wrap.c", nd);
        writeAll(p1, man, strlen(man)); writeAll(p2, raw, sl); writeAll(p3, wrap, strlen(wrap));
        (void)isCpp;
        printf("  %s → 함수 %d개를 굽습니다\n", S->path, nf);
        if (cmdLibBuild(dir, out)) die("%s 을(를) 컴파일하지 못했습니다 (위 메시지를 확인하세요)", S->path);
        writeAll(kp, key, strlen(key));
        free(raw); free(t); free(cmds); free(wrap); free(man); free(p1); free(p2); free(p3); free(nd);
    }
    *count = n; return v;
}
/* C# 하위 언어 (EXE 만): Use cs "lib/X.cs" call al;  — [JbExport] 를 붙인 정적 메서드를 jdh 가 읽어
 *   ① UnmanagedCallersOnly 받침 (JbExports.g.cs) 을 만들어 .NET NativeAOT 로 네이티브 DLL (<id>.dll) 을 만들고
 *   ② 그 DLL 을 불러 부르는 jb_wrap.c 와 jdl.json 을 .jbx (wasm 없음 · "lang": "cs") 로 묶음 → EXE 는 다른 라이브러리와 같은 길 · DLL 은 실행 파일 옆에
 *   형식: int · bool · double · string · void (C# 쪽) */
static const char *csType(char *t, int ret) {
    squash(t);
    if (!strcmp(t, "int") || !strcmp(t, "Int32") || !strcmp(t, "System.Int32")) return "int";
    if (!strcmp(t, "double") || !strcmp(t, "Double")) return "float";
    if (!strcmp(t, "bool") || !strcmp(t, "Boolean")) return "bit";
    if (!strcmp(t, "string") || !strcmp(t, "String")) return "string";
    if (ret && !strcmp(t, "void")) return "";
    return NULL;
}
static void jbxPack(const char *out, const char **names, const char **datas, int n) {   /* "JBLX" · 개수 · (이름 · 내용)… */
    FILE *f = fopen(out, "wb"); if (!f) die("파일을 쓸 수 없습니다: %s", out);
    fwrite("JBLX", 1, 4, f); put32(f, (uint32_t)n);
    for (int i = 0; i < n; i++) { put32(f, (uint32_t)strlen(names[i])); fputs(names[i], f); put32(f, (uint32_t)strlen(datas[i])); fputs(datas[i], f); }
    fclose(f);
}
static void csBuild(const char *pd, SrcLib *S) {
    char *src = fmtdup("%s/%s", pd, S->path); struct stat st;
    if (stat(src, &st) || !S_ISREG(st.st_mode)) die("Use cs \"%s\": 프로젝트에 그 파일이 없습니다", S->path);
    char *dir = fmtdup("%s/build/jdh/src/%s", pd, S->id), *out = fmtdup("%s.jbx", dir), *kp = fmtdup("%s.key", dir), *dll = fmtdup("%s/out/%s.dll", dir, S->id);
    char *key = fmtdup("jdh %s cs\n%s %lld %lld\n", JDH_VERSION, S->path, (long long)st.st_size, (long long)st.st_mtime);
    S->jbx = out; CSDLL = realloc(CSDLL, sizeof(char*) * (NCSDLL + 1)); CSDLL[NCSDLL++] = dll;
    size_t kl = 0; unsigned char *kb = isFile(kp) && isFile(out) && isFile(dll) ? readAll(kp, &kl) : NULL;
    if (kb && kl == strlen(key) && !memcmp(kb, key, kl)) { free(kb); return; }
    free(kb);
    size_t sl; char *raw = (char *)readAll(src, &sl), *t = cStrip(raw);
    const char *base = strrchr(S->path, '/') ? strrchr(S->path, '/') + 1 : S->path;
    char ns[256] = ""; { char *q = strstr(t, "namespace "); if (q) { q += 10; while (isspace((unsigned char)*q)) q++; size_t k = 0; while (k < sizeof ns - 1 && (isalnum((unsigned char)q[k]) || q[k] == '_' || q[k] == '.')) { ns[k] = q[k]; k++; } ns[k] = 0; } }
    char *shim = fmtdup("// jdh 가 만든 파일 — %s 의 [JbExport] 메서드를 네이티브로 내보내는 받침\nusing System;\nusing System.Runtime.InteropServices;\n"
        "[AttributeUsage(AttributeTargets.Method)] public sealed class JbExportAttribute : Attribute { }\n"
        "static unsafe class __JbExports {\n    static IntPtr __s, __e;\n"
        "    static IntPtr __keep(string s) { if (__s != IntPtr.Zero) Marshal.FreeCoTaskMem(__s); __s = Marshal.StringToCoTaskMemUTF8(s ?? \"\"); return __s; }\n"
        "    static void __err(Exception x) { if (__e != IntPtr.Zero) Marshal.FreeCoTaskMem(__e); __e = Marshal.StringToCoTaskMemUTF8(x.GetType().Name + \": \" + x.Message); }\n"
        "    [UnmanagedCallersOnly(EntryPoint = \"jbcs__err\")] static IntPtr jbcs__err() { var e = __e; __e = IntPtr.Zero; return e; }   // 마지막 예외 (C 가 읽고 그 줄 오류로)\n", S->path);
    char *wrap = fmtdup("/* jdh 가 만든 파일 — %s.dll (C# NativeAOT) 의 함수를 엔진에 잇는 곳 */\n#include \"jdh.h\"\n#ifdef _WIN32\n#include <windows.h>\n#include <string.h>\n"
        "static HMODULE M; static const char *(*E_)(void);\n"
        "static void *fn(const char *n) {\n    if (!M) { char p[MAX_PATH + 64]; DWORD k = GetModuleFileNameA(NULL, p, MAX_PATH); while (k && p[k - 1] != '\\\\' && p[k - 1] != '/') k--; p[k] = 0; strcat(p, \"%s.dll\");\n"
        "        M = LoadLibraryA(p); if (!M) { jdh_error(\"C# DLL (%s.dll) 을 실행 파일 옆에서 찾지 못했습니다\"); return 0; } E_ = (const char *(*)(void))GetProcAddress(M, \"jbcs__err\"); }\n"
        "    void *f = (void *)GetProcAddress(M, n); if (!f) jdh_error(\"C# DLL 에 함수가 없습니다\"); return f;\n}\n"
        "static void chk(void) { const char *e = E_ ? E_() : 0; if (e) jdh_error(e); }\n#define JBCS_OK 1\n#else\nstatic void *fn(const char *n) { (void)n; jdh_error(\"C# 하위 언어 (Use cs) 는 Windows EXE 에서만 됩니다\"); return 0; }\nstatic void chk(void) { }\n#define JBCS_OK 0\n#endif\n", S->id, S->id, S->id);
    char *cmds = xdup(""); int nf = 0;
    for (char *q = t; (q = strstr(q, "[JbExport]")); q += 10) {
        int line = 1; for (char *z = t; z < q; z++) if (*z == '\n') line++;
        char cls[128] = ""; for (char *z = t; (z = strstr(z, "class ")) && z < q; z += 6) { if (z > t && (isalnum((unsigned char)z[-1]) || z[-1] == '_')) continue; char *w = z + 6; while (isspace((unsigned char)*w)) w++; size_t k = 0; while (k < sizeof cls - 1 && (isalnum((unsigned char)w[k]) || w[k] == '_')) { cls[k] = w[k]; k++; } cls[k] = 0; }
        if (!*cls) die("%s:%d  [JbExport] 메서드는 클래스 안에 있어야 합니다", S->path, line);
        char *lp = strchr(q, '('), *rp = lp ? strchr(lp, ')') : NULL;
        if (!lp || !rp) die("%s:%d  [JbExport] 뒤에는 public static 메서드가 와야 합니다", S->path, line);
        char head[512]; size_t hl = lp - (q + 10); if (hl >= sizeof head) hl = sizeof head - 1; memcpy(head, q + 10, hl); head[hl] = 0;
        for (char *z = head; (z = strchr(z, '[')); ) { char *e = strchr(z, ']'); if (!e) break; memset(z, ' ', e - z + 1); }   /* 다른 특성 [ ] 는 지움 */
        char *ne = head + strlen(head); while (ne > head && isspace((unsigned char)ne[-1])) ne--; *ne = 0;
        char *nb = ne; while (nb > head && (isalnum((unsigned char)nb[-1]) || nb[-1] == '_')) nb--;
        char name[128]; snprintf(name, sizeof name, "%s", nb); *nb = 0;
        if (!strstr(head, "static")) die("%s:%d  [JbExport] '%s' 은(는) static 메서드여야 합니다", S->path, line, name);
        char rt[256]; snprintf(rt, sizeof rt, "%s", head);
        for (const char *kw[] = {"public", "internal", "static", "private", "unsafe", NULL}, **w = kw; *w; w++) for (char *z; (z = strstr(rt, *w)); ) memset(z, ' ', strlen(*w));
        char rtc[256]; snprintf(rtc, sizeof rtc, "%s", rt); squash(rtc);
        const char *jr = csType(rt, 1);
        if (!jr || !okName(name)) die("%s:%d  '%s' 의 돌려주는 형식 '%s' 은(는) 쓸 수 없습니다 (int · bool · double · string · void)", S->path, line, name, rtc);
        char ps[1024]; size_t pn = rp - lp - 1; if (pn >= sizeof ps) die("%s:%d  '%s' 의 인자가 너무 깁니다", S->path, line, name); memcpy(ps, lp + 1, pn); ps[pn] = 0;
        char pchk[1024]; snprintf(pchk, sizeof pchk, "%s", ps); squash(pchk);
        char *jp = xdup(""), *sp = xdup(""), *sc = xdup(""), *cp = xdup(""), *cc = xdup(""), *cw = xdup(""); int np = 0;
        if (*pchk) for (char *tok = strtok(ps, ","); tok; tok = strtok(NULL, ",")) {
            char pt[256]; snprintf(pt, sizeof pt, "%s", tok); squash(pt);
            char *pe = pt + strlen(pt), *pb = pe; while (pb > pt && (isalnum((unsigned char)pb[-1]) || pb[-1] == '_')) pb--;
            char ty[256]; snprintf(ty, sizeof ty, "%s", pt); if (pb > pt) ty[pb - pt] = 0;
            char tyc[256]; snprintf(tyc, sizeof tyc, "%s", ty); squash(tyc);
            const char *jt = csType(ty, 0);
            if (!jt) die("%s:%d  '%s' 의 %d번째 인자 형식 '%s' 은(는) 쓸 수 없습니다 (int · bool · double · string)", S->path, line, name, np + 1, tyc);
            if (np >= 8) die("%s:%d  '%s' 의 인자는 8개까지입니다", S->path, line, name);
            const char *sty = !strcmp(jt, "float") ? "double" : !strcmp(jt, "string") ? "IntPtr" : "int";
            const char *cty = !strcmp(jt, "float") ? "double" : !strcmp(jt, "string") ? "const char *" : "int";
            jp = catf(jp, "%s\"%s\"", np ? "," : "", jt);
            sp = catf(sp, "%s%s a%d", np ? ", " : "", sty, np);
            sc = catf(sc, "%s%s", np ? ", " : "", !strcmp(jt, "string") ? fmtdup("Marshal.PtrToStringUTF8(a%d) ?? \"\"", np) : !strcmp(jt, "bit") ? fmtdup("a%d != 0", np) : fmtdup("a%d", np));
            cp = catf(cp, "%s%s a%d", np ? ", " : "", cty, np); cc = catf(cc, "%sa%d", np ? ", " : "", np); cw = catf(cw, "%s%s", np ? ", " : "", cty);
            np++;
        }
        char full[512]; snprintf(full, sizeof full, "global::%s%s%s.%s", ns, *ns ? "." : "", cls, name);
        const char *sret = !strcmp(jr, "float") ? "double" : !strcmp(jr, "string") ? "IntPtr" : !*jr ? "void" : "int";
        const char *conv = !strcmp(jr, "string") ? "__keep(%s)" : !strcmp(jr, "bit") ? "(%s ? 1 : 0)" : "%s";
        char callx[700]; snprintf(callx, sizeof callx, "%s(%s)", full, sc); char retx[900]; snprintf(retx, sizeof retx, conv, callx);
        shim = catf(shim, "    [UnmanagedCallersOnly(EntryPoint = \"jbcs_%s\")] static %s jbcs_%s(%s) { try { %s%s; } catch (Exception x) { __err(x); %s } }\n",
            name, sret, name, sp, *jr ? "return " : "", *jr ? retx : callx, *jr ? (!strcmp(jr, "string") ? "return IntPtr.Zero;" : !strcmp(jr, "float") ? "return 0.0;" : "return 0;") : "");
        const char *cr = !strcmp(jr, "float") ? "double" : !strcmp(jr, "string") ? "const char *" : !*jr ? "void" : "int";
        if (*jr) wrap = catf(wrap, "JDH_FUNCTION(%s, %s, %s) { static %s (*f)(%s); if (!f) f = (%s (*)(%s))fn(\"jbcs_%s\"); %s r = f(%s); chk(); return r%s; }\n",
            cr, name, np ? cp : "void", cr, np ? cw : "void", cr, np ? cw : "void", name, cr, cc, !strcmp(jr, "string") ? " ? r : \"\"" : "");
        else wrap = catf(wrap, "JDH_COMMAND(%s, %s) { static void (*f)(%s); if (!f) f = (void (*)(%s))fn(\"jbcs_%s\"); f(%s); chk(); }\n", name, np ? cp : "void", np ? cw : "void", np ? cw : "void", name, cc);
        cmds = catf(cmds, "%s\"%s\":{\"params\":[%s]%s%s%s}", nf ? "," : "", name, jp, *jr ? ",\"returns\":\"" : "", jr, *jr ? "\"" : "");
        nf++; free(jp); free(sp); free(sc); free(cp); free(cc); free(cw);
    }
    if (!nf) die("%s: [JbExport] 를 붙인 메서드가 없습니다 — Jawbreaker 에서 부를 public static 메서드 앞에 [JbExport] 를 붙이세요", S->path);
    shim = catf(shim, "}\n");
    mkdirs(dir);
    char *csproj = fmtdup("<Project Sdk=\"Microsoft.NET.Sdk\">\n  <PropertyGroup>\n    <TargetFramework>net8.0</TargetFramework>\n    <OutputType>Library</OutputType>\n    <PublishAot>true</PublishAot>\n    <NativeLib>Shared</NativeLib>\n"
        "    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>\n    <InvariantGlobalization>true</InvariantGlobalization>\n    <ImplicitUsings>enable</ImplicitUsings>\n    <Nullable>disable</Nullable>\n    <AssemblyName>%s</AssemblyName>\n    <RuntimeIdentifier>win-x64</RuntimeIdentifier>\n  </PropertyGroup>\n</Project>\n", S->id);
    char *p1 = fmtdup("%s/%s.csproj", dir, S->id), *p2 = fmtdup("%s/%s", dir, base), *p3 = fmtdup("%s/JbExports.g.cs", dir);
    writeAll(p1, csproj, strlen(csproj)); writeAll(p2, raw, sl); writeAll(p3, shim, strlen(shim));
    printf("  %s → C# 메서드 %d개를 NativeAOT 로 컴파일합니다 (처음에는 몇 분 걸릴 수 있습니다)…\n", S->path, nf);
    if (run("dotnet --version >NUL 2>&1") && run("dotnet --version > /dev/null 2>&1")) die("C# 하위 언어 (Use cs) 를 쓰려면 .NET SDK 8 이상이 필요합니다 — https://dot.net 에서 설치하십시오");
    char *cmd = fmtdup("dotnet publish \"%s\" -c Release -r win-x64 -o \"%s/out\" --nologo -v q", p1, dir);
    remove(dll);
    if (run(cmd) || !isFile(dll)) die("%s 을(를) NativeAOT 로 컴파일하지 못했습니다 (위 메시지를 확인하세요 · Visual Studio 의 C++ 도구가 필요합니다)", S->path);
    char *man = fmtdup("{\"jdl\":1,\"id\":\"%s\",\"version\":\"0\",\"lang\":\"cs\",\"permissions\":[],\"requires\":{\"engine\":\">=1.8\"},\"commands\":{%s},\"native\":[\"native/jb_wrap.c\"]}", S->id, cmds);
    const char *nm[2] = {"jdl.json", "native/jb_wrap.c"}, *dt[2] = {man, wrap};
    jbxPack(out, nm, dt, 2);
    writeAll(kp, key, strlen(key));
    free(raw); free(t); free(shim); free(wrap); free(cmds); free(csproj); free(p1); free(p2); free(p3); free(cmd); free(man);
}
static void csCopyDlls(const char *exeOut) {   /* C# DLL 을 실행 파일 옆에 */
    char *d = xdup(exeOut); char *s = strrchr(d, '/'), *b = strrchr(d, '\\'); if (b > s) s = b; if (s) *s = 0; else { free(d); d = xdup("."); }
    for (int i = 0; i < NCSDLL; i++) { const char *bn = strrchr(CSDLL[i], '/') ? strrchr(CSDLL[i], '/') + 1 : CSDLL[i]; char *to = fmtdup("%s/%s", d, bn); copyFile(CSDLL[i], to); printf("  C# DLL: %s\n", to); free(to); }
    free(d);
}
/* 사용자 라이브러리 (.jbx) → 실행기에 잇는 표 (bd/jdh_ext_gen.c) · 라이브러리 C 소스를 bd/x<번호>/ 에 풂 — EXE · wasm (HTML · APK) 이 같이 씀 */
static char *genExtTable(const char *bd, char **jbx, int nj, char ***objsrcO, int **objlibO, int *nobjO) {
    char *gen = xdup("/* jdh build exe 가 만든 파일 — 사용자 라이브러리를 실행기에 잇는 표 */\n#include \"jdh_native.h\"\n");
    char *tbl = xdup("");
    char **objsrc = NULL; int *objlib = NULL; int nobj = 0;
    for (int li = 0; li < nj; li++) {
        int ne; JEnt *en = jbxEntries(jbx[li], &ne);
        JEnt *me = jent(en, ne, "jdl.json"), *we = jent(en, ne, "lib.wasm");
        if (!me) die("%s 에 선언(jdl.json)이 없습니다", jbx[li]);
        char *mt = xalloc(me->len + 1); memcpy(mt, me->data, me->len); mt[me->len] = 0;
        const char *err; int line; JV *j = jparse(mt, &err, &line); if (!j) die("%s 의 선언을 읽을 수 없습니다 — %s", jbx[li], err);
        const char *id = jgets(j, "id"); if (!id) die("%s 의 선언에 id 가 없습니다", jbx[li]);
        int isCs = jgets(j, "lang") && !strcmp(jgets(j, "lang"), "cs");   /* C# 하위 언어: wasm 없음 (EXE 만) */
        if (!we && !isCs) die("%s 에 컴파일된 구현(lib.wasm)이 없습니다 — jdh lib build 로 다시 구워 주세요", jbx[li]);
        int hasInit = 0, hasFrame = 0, hasStop = 0, hasMain = 0;
        if (we) { int nx; WExp *ex = wasmExports(we->data, we->len, &nx);
            if (hostCheck(jget(j, "permissions"), exeHostMsg, jbx[li])) die("라이브러리 '%s' 가 선언하지 않은 권한의 기능을 씁니다 — jdh lib build 로 다시 구워 주세요", id);
            for (int q = 0; q < nx; q++) { if (!strcmp(ex[q].name, "jdh_init")) hasInit = 1; if (!strcmp(ex[q].name, "jdh_frame")) hasFrame = 1; if (!strcmp(ex[q].name, "jdh_stop")) hasStop = 1; if (!strcmp(ex[q].name, "jdh_main")) hasMain = 1; } }
        int nsrc = 0;
        for (int q = 0; q < ne; q++) {
            if (strncmp(en[q].name, "native/", 7) || !(endsWith(en[q].name, ".c") || endsWith(en[q].name, ".cpp")) || strchr(en[q].name + 7, '/') || strstr(en[q].name, "..")) continue;
            char *ld = fmtdup("%s/x%d", bd, li); mkdirs(ld);
            char *fp = fmtdup("%s/%s", ld, en[q].name + 7); writeAll(fp, en[q].data, en[q].len);
            objsrc = realloc(objsrc, sizeof(char*) * (nobj + 1)); objlib = realloc(objlib, sizeof(int) * (nobj + 1)); objsrc[nobj] = fp; objlib[nobj++] = li; nsrc++; free(ld);
        }
        if (!nsrc) die("라이브러리 '%s' 에 C 소스가 없어 EXE 에 넣을 수 없습니다 (%s)", id, jbx[li]);
        JV *cm = jget(j, "commands"), *vs = jget(j, "values");
        int nc = cm && cm->k == J_OBJ ? cm->n : 0, nv = vs && vs->k == J_OBJ ? vs->n : 0;
        char *ct = xdup(""), *vt = xdup("");
        for (int q = 0; q < nc; q++) {
            JV *ps = jget(cm->items[q], "params"); int np = ps && ps->k == J_ARR ? ps->n : 0;
            if (np > 8) die("라이브러리 '%s' 의 명령어 '%s': 인자는 8개까지입니다", id, cm->keys[q]);
            char *proto = xdup(""), *call = xdup(""), *codes = xdup(""); int k = 0;
            for (int a = 0; a < np; a++) {
                const char *t = ps->items[a]->k == J_STR ? ps->items[a]->str : "int"; PTy pt;
                if (!ptParse(t, &pt)) die("라이브러리 '%s' 의 명령어 '%s': 알 수 없는 인자 형식 '%s'", id, cm->keys[q], t);
                if (k + ptSlots(&pt) > 64) die("라이브러리 '%s' 의 명령어 '%s': 인자가 C 에서 64칸을 넘습니다", id, cm->keys[q]);
                /* 표: {형식, 항목 수, 몇 개든, {항목 형식}, 행, 열} — 실행기의 JdhPT */
                char els[64] = "0"; if (pt.k == PK_LIST) { els[0] = 0; for (int e = 0; e < pt.n; e++) snprintf(els + strlen(els), sizeof els - strlen(els), "%s%d", e ? ", " : "", pt.el[e]); }
                codes = catf(codes, "%s{%d, %d, %d, {%s}, %d, %d}", a ? ", " : "", pt.k, pt.n, pt.var, els, pt.r, pt.c);
                const char *sep = k ? ", " : "";
                if (pt.k == PK_BUF) { proto = catf(proto, "%svoid *, int", sep); call = catf(call, "%s(void *)a[%d].p, a[%d].i", sep, k, k + 1); k += 2; }
                else if (pt.k == PK_MAT12) { proto = catf(proto, "%sdouble, double", sep); call = catf(call, "%sa[%d].d, a[%d].d", sep, k, k + 1); k += 2; }
                else if (pt.k == PK_LIST && pt.var) {
                    const char *pty = pt.el[0] == PK_FLOAT ? "const double *" : pt.el[0] == PK_STRING ? "const char *const *" : "const int *";
                    proto = catf(proto, "%s%s, int", sep, pty); call = catf(call, "%s(%s)a[%d].p, a[%d].i", sep, pty, k, k + 1); k += 2;
                } else if (pt.k == PK_LIST) for (int e = 0; e < pt.n; e++) {
                    proto = catf(proto, "%s%s", k ? ", " : "", ptCty(pt.el[e])); call = catf(call, "%sa[%d].%s", k ? ", " : "", k, slotOf(pt.el[e])); k++;
                } else if (pt.k == PK_MAT) {
                    proto = catf(proto, "%sconst double *", sep); call = catf(call, "%s(const double *)a[%d].p", sep, k); k++;
                    if (!pt.r) { proto = catf(proto, ", int"); call = catf(call, ", a[%d].i", k); k++; }
                    if (!pt.c) { proto = catf(proto, ", int"); call = catf(call, ", a[%d].i", k); k++; }
                } else { proto = catf(proto, "%s%s", sep, ptCty(pt.k)); call = catf(call, "%sa[%d].%s", sep, k, slotOf(pt.k)); k++; }
            }
            if (!np) proto = catf(proto, "void");
            JV *rv = jget(cm->items[q], "returns"); const char *rt = rv && rv->k == J_STR ? rv->str : NULL; int rc = rt ? tcode(rt) : 0;
            if (rt) gen = catf(gen, "%s jdh_x%d_cmd_%s(%s);\nstatic void c_%d_%d(const JdhArg *a, JdhArg *o) { (void)a; o->%s = jdh_x%d_cmd_%s(%s); }\n", ctyOf(rt), li, cm->keys[q], proto, li, q, rc == 2 ? "d" : rc == 3 || rc == 9 ? "s" : "i", li, cm->keys[q], call);
            else gen = catf(gen, "void jdh_x%d_cmd_%s(%s);\nstatic void c_%d_%d(const JdhArg *a, JdhArg *o) { (void)a; (void)o; jdh_x%d_cmd_%s(%s); }\n", li, cm->keys[q], proto, li, q, li, cm->keys[q], call);
            char *nm = cstrLit(cm->keys[q]);
            ct = catf(ct, "    {%s, %d, {%s}, c_%d_%d, %d},\n", nm, np, np ? codes : "{0}", li, q, rc);
            free(nm); free(proto); free(call); free(codes);
        }
        for (int q = 0; q < nv; q++) {
            const char *t = vs->items[q]->k == J_STR ? vs->items[q]->str : "int"; int tc = tcode(t);
            gen = catf(gen, "%s jdh_x%d_val_%s(void);\nstatic void v_%d_%d(JdhArg *o) { o->%s = jdh_x%d_val_%s(); }\n", ctyOf(t), li, vs->keys[q], li, q, tc == 2 ? "d" : tc == 3 || tc == 9 ? "s" : "i", li, vs->keys[q]);
            char *nm = cstrLit(vs->keys[q]);
            vt = catf(vt, "    {%s, %d, v_%d_%d},\n", nm, tc, li, q); free(nm);
        }
        if (hasInit) gen = catf(gen, "void jdh_x%d_init(void);\n", li);
        if (hasFrame) gen = catf(gen, "void jdh_x%d_frame(double);\n", li);
        if (hasStop) gen = catf(gen, "void jdh_x%d_stop(void);\n", li);
        if (hasMain) gen = catf(gen, "void jdh_x%d_main(void);\n", li);
        gen = catf(gen, "static const JdhCmd cmds_%d[] = {\n%s    {0}\n};\nstatic const JdhVal vals_%d[] = {\n%s    {0}\n};\n", li, ct, li, vt);
        char *lt = xdup("");   /* lang/<언어>.json → {"ko", "…", …, NULL} (jdh_tr) */
        for (int q = 0; q < ne; q++) {
            if (strncmp(en[q].name, "lang/", 5) || !endsWith(en[q].name, ".json") || strchr(en[q].name + 5, '/')) continue;
            char *code = xalloc(strlen(en[q].name)); snprintf(code, strlen(en[q].name) - 9, "%s", en[q].name + 5);
            char *txt = xalloc(en[q].len + 1); memcpy(txt, en[q].data, en[q].len); txt[en[q].len] = 0;
            char *cl = cstrLit(code), *tl = cstrLit(txt); lt = catf(lt, "%s, %s, ", cl, tl); free(cl); free(tl); free(txt); free(code);
        }
        if (*lt) gen = catf(gen, "static const char *const lang_%d[] = {%s0};\n", li, lt);
        char *idl = cstrLit(id), *fi = hasInit ? fmtdup("jdh_x%d_init", li) : xdup("0"), *ff = hasFrame ? fmtdup("jdh_x%d_frame", li) : xdup("0"), *fs = hasStop ? fmtdup("jdh_x%d_stop", li) : xdup("0");
        char *lp = *lt ? fmtdup("lang_%d", li) : xdup("0");
        tbl = catf(tbl, "    {%s, cmds_%d, %d, vals_%d, %d, %s, %s, %s, %s, %s},\n", idl, li, nc, li, nv, fi, ff, fs, lp, hasMain ? fmtdup("jdh_x%d_main", li) : "0"); free(lp); free(lt);
        printf("  라이브러리 %s %s — C 파일 %d개\n", id, jgets(j, "version") ? jgets(j, "version") : "", nsrc);
    }
    gen = catf(gen, "const JdhLib JDH_LIBS[] = {\n%s    {0}\n};\nconst int JDH_NLIBS = %d;\n", tbl, nj);
    char *genp = fmtdup("%s/jdh_ext_gen.c", bd); writeAll(genp, gen, strlen(gen));
    *objsrcO = objsrc; *objlibO = objlib; *nobjO = nobj;
    return genp;
}
static int codeUsesLocmitt(const char *pd);
static int codeUsesPython(const char *pd);
static void pyModules(const char *pd, PList *out);
/* 코드 (.jb · .jbl) 에 `Use <이름>` 이 있는지 — 줄의 // 뒤 · 따옴표 안은 셈하지 않음 (어느 파일이든 하나라도 있으면 씀 · 넉넉하게) */
static int codeUsesId(const char *pd, const char *id) {
    PList pl = { NULL, 0 }; projScan(pd, "", &pl); int r = 0; size_t il = strlen(id);
    for (int i = 0; i < pl.n && !r; i++) {
        if (!endsWith(pl.path[i], ".jb") && !endsWith(pl.path[i], ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, pl.path[i]); char *t = (char *)readAll(fp, NULL); free(fp); if (!t) continue;
        int inStr = 0, inCom = 0;
        for (char *q = t; *q && !r; q++) {
            if (*q == '\n') { inStr = 0; inCom = 0; continue; }
            if (inCom) continue;
            if (*q == '"') { inStr = !inStr; continue; }
            if (inStr) continue;
            if (q[0] == '/' && q[1] == '/') { inCom = 1; continue; }
            if (strncmp(q, "Use", 3) || (q > t && (isalnum((unsigned char)q[-1]) || q[-1] == '_'))) continue;
            char *e = q + 3; if (*e != ' ' && *e != '\t') continue;
            while (*e == ' ' || *e == '\t') e++;
            if (!strncmp(e, id, il) && !isalnum((unsigned char)e[il]) && e[il] != '_') r = 1;
        }
        free(t);
    }
    for (int i = 0; i < pl.n; i++) free(pl.path[i]);
    free(pl.path);
    return r;
}
/* 넣을 사용자 라이브러리: lib/*.jbx 가운데 코드가 Use 하는 것만 (선언의 id 로 · 0.9.3b) — requires.libs 는 내장 라이브러리만이라 따라 넣을 것 없음 */
static char **jbxUsed(const char *pd, int *count) {
    int n; char **v = jbxFind(pd, &n), **o = NULL; int m = 0;
    for (int i = 0; i < n; i++) {
        char *full = fmtdup("%s/%s", pd, v[i]); JV *j = jbxManifest(full, NULL, NULL); free(full);
        const char *id = jgets(j, "id");
        if (id && codeUsesId(pd, id)) { o = realloc(o, sizeof(char*) * (m + 1)); o[m++] = v[i]; }
        else { printf("  · %s — 코드에 Use %s 가 없어 넣지 않습니다\n", v[i], id ? id : "?"); free(v[i]); }
    }
    free(v); *count = m; return o;
}
/* 실행 파일의 대상 (jdh build exe --target) — 기본 = jdh 가 도는 운영체제 */
enum { TG_WIN = 1, TG_LINUX_X64, TG_LINUX_ARM64, TG_MAC_ARM64, TG_MAC_X64, TG_MAC };   /* TG_MAC = arm64 + x64 를 합친 universal */
#define IS_MAC(t) ((t) >= TG_MAC_ARM64)
#ifdef _WIN32
static int TARGET = TG_WIN;
#elif defined(__APPLE__) && defined(__aarch64__)
static int TARGET = TG_MAC_ARM64;
#elif defined(__APPLE__)
static int TARGET = TG_MAC_X64;
#elif defined(__aarch64__)
static int TARGET = TG_LINUX_ARM64;
#else
static int TARGET = TG_LINUX_X64;
#endif
static int targetParse(const char *t) {
    if (!strcmp(t, "windows") || !strcmp(t, "win") || !strcmp(t, "windows-x64")) return TG_WIN;
    if (!strcmp(t, "linux") || !strcmp(t, "linux-x64") || !strcmp(t, "linux-x86_64")) return TG_LINUX_X64;
    if (!strcmp(t, "linux-arm64") || !strcmp(t, "linux-aarch64")) return TG_LINUX_ARM64;
    if (!strcmp(t, "mac") || !strcmp(t, "macos") || !strcmp(t, "mac-universal")) return TG_MAC;
    if (!strcmp(t, "mac-arm64") || !strcmp(t, "macos-arm64")) return TG_MAC_ARM64;
    if (!strcmp(t, "mac-x64") || !strcmp(t, "macos-x64") || !strcmp(t, "mac-intel")) return TG_MAC_X64;
    die("알 수 없는 대상입니다: %s (windows · linux · linux-arm64 · mac · mac-arm64 · mac-x64)", t); return 0;
}
static const char *EXT(void) { return TARGET == TG_WIN ? ".exe" : ""; }   /* 실행 파일 끝 */
static int hostRuns(void) {   /* 만든 실행 파일을 이 PC 에서 바로 돌릴 수 있는지 (jdh run · check) */
#ifdef _WIN32
    return TARGET == TG_WIN;
#elif defined(__APPLE__)
    return IS_MAC(TARGET);   /* Apple Silicon 은 Rosetta 로 x64 도 돎 */
#elif defined(__aarch64__)
    return TARGET == TG_LINUX_ARM64;
#else
    return TARGET == TG_LINUX_X64;
#endif
}
static const char *targetName(void) { return TARGET == TG_WIN ? "Windows x64" : TARGET == TG_LINUX_ARM64 ? "리눅스 arm64" : TARGET == TG_LINUX_X64 ? "리눅스 x64" : TARGET == TG_MAC_ARM64 ? "맥 arm64" : TARGET == TG_MAC_X64 ? "맥 x64" : "맥 (arm64 + x64)"; }
/* 리눅스 대상의 SDL2: 실행 때는 그 PC 의 libSDL2-2.0.so.0 (거의 모든 데스크톱 배포판에 있음) — 링크에는 이름만 있는 빈 판 (stub) 을 그 자리에서 만들어 씀
 *   (어느 운영체제 · CPU 에서든 zig 로 만들 수 있게 · 시스템 SDL2 개발 파일이 없어도 됨) · 함수 이름 = SDK 의 runtime/linux/sdl2.syms */
static char *linuxSdlStub(const char *zig, const char *tg, const char *rt, const char *bd) {
    char *syms = fmtdup("%s/linux/sdl2.syms", rt); size_t n; char *list = (char *)readAll(syms, &n);
    if (!list) die("SDL2 함수 목록이 없습니다: %s — JDH 를 다시 설치해 주세요", syms);
    int mac = IS_MAC(TARGET);
    char *dir = fmtdup("%s/sdl-%s%s", bd, mac ? "mac-" : "", TARGET == TG_LINUX_ARM64 || TARGET == TG_MAC_ARM64 ? "arm64" : "x64"); mkdirs(dir);
    char *so = fmtdup(mac ? "%s/libSDL2-2.0.0.dylib" : "%s/libSDL2-2.0.so.0", dir), *kp = fmtdup("%s/key", dir), *key = fmtdup("%s\n%zu\n%s\n%s", tg, n, JDH_VERSION, mac ? "framework\n" : "");
    size_t kl = 0; unsigned char *kb = isFile(so) && isFile(kp) ? readAll(kp, &kl) : NULL;
    if (!(kb && kl == strlen(key) && !memcmp(kb, key, kl))) {
        char *c = xdup("/* jdh 가 만든 파일 — 링크용 SDL2 (함수 이름만 · 실행 때는 시스템의 libSDL2-2.0.so.0) */\n");
        for (char *p = list, *e; p < list + n; p = e + 1) {
            e = memchr(p, '\n', (size_t)(list + n - p)); if (!e) e = list + n;
            size_t L = (size_t)(e - p); while (L && (p[L - 1] == '\r' || p[L - 1] == ' ')) L--;
            if (L) c = catf(c, "void %.*s(void) {}\n", (int)L, p);
        }
        char *cf = fmtdup("%s/stub.c", dir); writeAll(cf, c, strlen(c));
        char *cmd = mac ? fmtdup("%s cc -target %s -shared -fPIC -O0 -w -Wl,-install_name,@rpath/SDL2.framework/Versions/A/SDL2 -o \"%s\" \"%s\"", zig, tg, so, cf)   /* 맥: 실행 때는 .app/Contents/Frameworks 의 진짜 SDL2 */
                        : fmtdup("%s cc -target %s -shared -fPIC -O0 -w -Wl,-soname,libSDL2-2.0.so.0 -o \"%s\" \"%s\"", zig, tg, so, cf);
        remove(so);
        if (run(cmd) || !isFile(so)) die("링크용 SDL2 를 만들지 못했습니다 (위 메시지를 확인하세요)");
        writeAll(kp, key, strlen(key)); free(c); free(cf); free(cmd);
    }
    free(kb); free(kp); free(key); free(syms); free(list); free(dir);
    return so;
}
/* 리눅스 대상의 SDL2 머리 파일: SDK 의 runtime/linux/include/SDL2 (tools/linux/sdl-headers.sh 가 만든 것) */
static char *linuxSdlInc(const char *rt) {
    if (IS_MAC(TARGET)) { char *m = fmtdup("%s/mac/include/SDL2", rt), *mf = fmtdup("%s/SDL.h", m); int ok = isFile(mf); free(mf); if (ok) return m; free(m); }   /* 맥: SDL 공식 맥 판의 머리 파일 */
    char *p = fmtdup("%s/linux/include/SDL2", rt), *f = fmtdup("%s/SDL.h", p); int ok = isFile(f); free(f); if (ok) return p;
    die("SDL2 머리 파일이 없습니다 (%s) — JDH 를 다시 설치해 주세요", p); return NULL;
}
/* 컴파일러 1단계 (runtime/src/cgen.c) — 숫자만 쓰는 값 함수를 C 로 바꿔 실행기와 함께 컴파일
 *   CFN_PATH = build/jdh/cfn.c (실행기의 --cgen 이 만든 것) — 있으면 cfn_none.c 대신 넣음 · 실행기를 다시 쓰는 열쇠에도 그 내용이 들어감
 *   jdh build exe: 기본으로 켬 (--interp = 끔) · jdh run (Emulator 포함): --compile 이나 JDH_COMPILE=1 일 때만 (고칠 때마다 다시 컴파일하지 않게) */
static const char *CFN_PATH; static int CFN_OFF;
static char *cfnFile(const char *pd) { return fmtdup("%s/build/jdh/cfn.c", pd); }
static int cfnHas(const char *p) {   /* 컴파일된 함수 · 몸통 (2단계) 이 하나라도 있는 cfn.c */
    size_t n; unsigned char *b = isFile(p) ? readAll(p, &n) : NULL; if (!b) return 0;
    char *z = malloc(n + 1); memcpy(z, b, n); z[n] = 0; int r = !strstr(z, "const int JBC_N = 0;") || (strstr(z, "const int JBC_NB = ") && !strstr(z, "const int JBC_NB = 0;")); free(z); free(b); return r;
}
/* 지금 코드로 cfn.c 를 다시 만듦 (gen = 이 PC 에서 돌릴 수 있는 실행기) — 내용이 바뀌었으면 1 */
static int cfnRegen(const char *pd, const char *gen, const char *mainArg) {
    char *cf = cfnFile(pd), *nf = fmtdup("%s.new", cf); remove(nf);
    char *mo = mainArg ? fmtdup(" --main \"%s\"", mainArg) : xdup("");
    char *cmd = fmtdup("\"%s\" --no-box%s --cgen \"%s\" \"%s\"", gen, mo, nf, pd);
    int r = run(cmd); free(cmd); free(mo);
    if (r || !isFile(nf)) { printf("  ⚠ 컴파일러: 값 함수를 C 로 바꾸지 못해 모두 실행기가 해석합니다\n"); remove(nf); int had = isFile(cf); remove(cf); free(cf); free(nf); return had; }
    size_t a = 0, b = 0; unsigned char *x = isFile(cf) ? readAll(cf, &a) : NULL, *y = readAll(nf, &b);
    int same = x && y && a == b && !memcmp(x, y, a);
    if (!same) { remove(cf); rename(nf, cf); } else remove(nf);
    free(x); free(y); free(cf); free(nf); return !same;
}
/* (3단계) 컴파일된 코드 준비: 이 PC 에서 도는 실행기 (run-base) 로 cfn.c 를 만듦 — 다른 OS 대상 (--target) 이면 잠깐 이 PC 대상으로 바꿔 만든 뒤 되돌림
 *   (cfn.c 는 OS 와 무관한 C · 숫자는 16진 실수로 적어 어느 libc 로 만들어도 글자가 같음 · 해시가 다르면 실행기가 해석하므로 안전) · 돌려줌 = cfn.c (없으면 NULL) */
static int cmdBuildExe(const char *proj, const char *outPath, int console, const char *keepBase);
static char *cfnPrep(const char *pd) {
    int sv = TARGET;
#ifdef _WIN32
    TARGET = TG_WIN;
#elif defined(__APPLE__) && defined(__aarch64__)
    TARGET = TG_MAC_ARM64;
#elif defined(__APPLE__)
    TARGET = TG_MAC_X64;
#elif defined(__aarch64__)
    TARGET = TG_LINUX_ARM64;
#else
    TARGET = TG_LINUX_X64;
#endif
    if (sv != TARGET) printf("  다른 OS 대상 — 이 PC 용 실행기로 먼저 컴파일한 뒤 대상용으로 만듭니다\n");
    char *cf = cfnFile(pd), *base = fmtdup("%s/build/jdh/run-base%s", pd, EXT()), *rd = fmtdup("%s/build/jdh/run", pd); mkdirs(rd);
    char *tmp = fmtdup("%s/%s%s", rd, projName(pd), EXT());
    CFN_PATH = cfnHas(cf) ? cf : NULL;
    cmdBuildExe(pd, tmp, 1, base);
    cfnRegen(pd, base, NULL);
    CFN_PATH = NULL; TARGET = sv;
    free(base); free(rd); free(tmp);
    if (cfnHas(cf)) return cf;
    printf("  컴파일할 값 함수가 없어 모두 실행기가 해석합니다\n"); free(cf); return NULL;
}
static unsigned cfnHash(const char *p) { size_t n; unsigned char *b = readAll(p, &n); unsigned h = 2166136261u; for (size_t i = 0; b && i < n; i++) { h ^= b[i]; h *= 16777619u; } free(b); return h; }
/* 프로젝트 아이콘: project.jbs 의  icon = 폴더/그림.png (또는 .ico)  — 프로젝트 폴더 안의 파일 · 없으면 예전처럼 icon.ico (EXE) · icon.png (HTML · APK)
 *   kind 0 = ICO 가 필요 (EXE: PNG 면 PNG 를 담은 ICO 로 감쌈 · Windows Vista 이후) · 1 = PNG 가 필요 (APK: ICO 면 안의 PNG 칸을 꺼냄) · 2 = 아무거나 (HTML 파비콘) · *isPng = 돌려준 것이 PNG 인지 · *from = 쓴 파일 (안내용) */
static int pngWH(const unsigned char *b, size_t n, int *w, int *h) { if (n < 24 || memcmp(b, "\x89PNG", 4)) return 0; *w = b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19]; *h = b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23]; return 1; }
static int isIco(const unsigned char *b, size_t n) { return n >= 6 && !b[0] && !b[1] && b[2] == 1 && !b[3]; }
static char *projField(const char *pd, const char *key);
static unsigned char *projIcon(const char *pd, int kind, size_t *len, int *isPng, char **from) {
    char *f = projField(pd, "icon"); unsigned char *b = NULL; size_t n = 0; *isPng = 0; *from = NULL;
    if (f && *f) {
        if (strstr(f, "..") || f[0] == '/' || f[0] == '\\' || strchr(f, ':')) die("project.jbs 의 icon 은 프로젝트 폴더 안의 파일입니다 (받은 값: %s)", f);
        char *ip = fmtdup("%s/%s", pd, f); b = readAll(ip, &n); free(ip);
        if (!b) die("project.jbs 의 icon 파일이 없습니다: %s", f);
        int w, h; if (!pngWH(b, n, &w, &h) && !isIco(b, n)) die("아이콘은 PNG 나 ICO 그림만 씁니다: %s", f);
        *from = f;
    } else {
        free(f); const char *nm = kind == 0 ? "icon.ico" : "icon.png"; char *ip = fmtdup("%s/%s", pd, nm); b = readAll(ip, &n); free(ip);
        if (!b) return NULL; *from = xdup(nm);
    }
    int w, h, png = pngWH(b, n, &w, &h);
    if (kind == 0 && png) {   /* PNG → ICO (PNG 칸 하나 · 256 이상은 0 = 256) */
        unsigned char *o = malloc(n + 22); if (!o) die("메모리가 모자랍니다");
        memset(o, 0, 22); o[2] = 1; o[4] = 1; o[6] = (unsigned char)(w >= 256 ? 0 : w); o[7] = (unsigned char)(h >= 256 ? 0 : h); o[10] = 1; o[12] = 32;
        o[14] = (unsigned char)(n & 255); o[15] = (unsigned char)(n >> 8 & 255); o[16] = (unsigned char)(n >> 16 & 255); o[17] = (unsigned char)(n >> 24 & 255); o[18] = 22;
        memcpy(o + 22, b, n); free(b); *len = n + 22; return o;
    }
    if (kind == 1 && !png) {   /* ICO → 안의 가장 큰 PNG 칸 */
        int cnt = b[4] | b[5] << 8; size_t bo = 0, bn = 0; int bw = -1;
        for (int i = 0; i < cnt && 6 + 16 * (size_t)(i + 1) <= n; i++) { const unsigned char *e = b + 6 + 16 * i; size_t sz = e[8] | e[9] << 8 | e[10] << 16 | (size_t)e[11] << 24, of = e[12] | e[13] << 8 | e[14] << 16 | (size_t)e[15] << 24; int ew = e[0] ? e[0] : 256;
            if (of + sz <= n && sz > 8 && !memcmp(b + of, "\x89PNG", 4) && ew > bw) { bw = ew; bo = of; bn = sz; } }
        if (bw < 0) { printf("  ⚠ %s 에 PNG 칸이 없어 APK 는 기본 아이콘을 씁니다 (PNG 로 된 아이콘을 쓰십시오)\n", *from); free(b); return NULL; }
        unsigned char *o = malloc(bn); memcpy(o, b + bo, bn); free(b); *len = bn; *isPng = 1; return o;
    }
    *isPng = png; *len = n; return b;
}
typedef struct { unsigned char *b; size_t n, cap; } Bb;   /* 바이트 버퍼 */
static void bbPut(Bb *o, const void *p, size_t n) { if (o->n + n > o->cap) { o->cap = (o->n + n) * 2 + 64; o->b = realloc(o->b, o->cap); if (!o->b) die("메모리가 부족합니다"); } memcpy(o->b + o->n, p, n); o->n += n; }
static void bbU8(Bb *o, unsigned v) { unsigned char c = (unsigned char)v; bbPut(o, &c, 1); }
static void bbU16(Bb *o, unsigned v) { unsigned char c[2] = {(unsigned char)v, (unsigned char)(v >> 8)}; bbPut(o, c, 2); }
static void bbU32(Bb *o, uint32_t v) { unsigned char c[4] = {(unsigned char)v, (unsigned char)(v >> 8), (unsigned char)(v >> 16), (unsigned char)(v >> 24)}; bbPut(o, c, 4); }
static void bbU64(Bb *o, uint64_t v) { bbU32(o, (uint32_t)v); bbU32(o, (uint32_t)(v >> 32)); }
static void bbBb(Bb *o, const Bb *x) { bbPut(o, x->b, x->n); }
static void put32at(unsigned char *p, uint32_t v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24); }
static uint32_t crc32b(const unsigned char *p, size_t n) {
    static uint32_t T[256]; static int ok;
    if (!ok) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; T[i] = c; } ok = 1; }
    uint32_t c = 0xFFFFFFFFu; for (size_t i = 0; i < n; i++) c = T[(c ^ p[i]) & 255] ^ (c >> 8); return c ^ 0xFFFFFFFFu;
}
/* ---------- 맥 (.app) ----------
 *   게임.app/Contents/{Info.plist · MacOS/게임 · Resources/game.jbp · Resources/icon.icns · Frameworks/SDL2.framework}
 *   프로젝트는 실행 파일 밖 (끝에 붙이면 서명이 깨짐) · 결과 = zip (Windows 에서 만들어도 실행 권한이 들어가게 zip 의 유닉스 속성으로) */
static int MAC_SLICE;   /* universal 을 만들 때 한 CPU 몫: 실행기만 (프로젝트 · .app 없이) */
static void macPayloadFile(const char *path, const char *pd) { remove(path); FILE *f = fopen(path, "wb"); if (!f) die("파일을 만들 수 없습니다: %s", path); fclose(f); appendPayload(path, pd); }
static uint32_t rdLE32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void wrBE32(unsigned char *p, uint32_t v) { p[0] = (unsigned char)(v >> 24); p[1] = (unsigned char)(v >> 16); p[2] = (unsigned char)(v >> 8); p[3] = (unsigned char)v; }
/* arm64 + x64 Mach-O 두 개 → fat (universal) — 머리 + 16 KB 맞춘 두 조각 (조각마다 서명은 그대로) */
static void macFat(const char *a, const char *x, const char *out) {
    size_t na, nx; unsigned char *A = readAll(a, &na), *X = readAll(x, &nx);
    if (!A || !X || na < 32 || nx < 32 || rdLE32(A) != 0xFEEDFACFu || rdLE32(X) != 0xFEEDFACFu) die("맥 실행기 조각을 읽지 못했습니다");
    size_t al = 16384, oa = al, ox = (oa + nx + al - 1) / al * al;
    unsigned char h[48] = {0}; wrBE32(h, 0xCAFEBABEu); wrBE32(h + 4, 2);
    unsigned char *e = h + 8;
    wrBE32(e, rdLE32(X + 4)); wrBE32(e + 4, rdLE32(X + 8) & 0x00FFFFFFu); wrBE32(e + 8, (uint32_t)oa); wrBE32(e + 12, (uint32_t)nx); wrBE32(e + 16, 14);
    e += 20; wrBE32(e, rdLE32(A + 4)); wrBE32(e + 4, rdLE32(A + 8) & 0x00FFFFFFu); wrBE32(e + 8, (uint32_t)ox); wrBE32(e + 12, (uint32_t)na); wrBE32(e + 16, 14);
    /* x64 먼저 · arm64 뒤 (Apple 의 lipo 와 같은 차례) */
    size_t tot = ox + na; unsigned char *o = calloc(1, tot); if (!o) die("메모리가 부족합니다");
    memcpy(o, h, 48); memcpy(o + oa, X, nx); memcpy(o + ox, A, na);
    writeAll(out, o, tot); free(o); free(A); free(X);
#ifdef __APPLE__
    { char *c = fmtdup("codesign --force -s - \"%s\" >/dev/null 2>&1", out); if (system(c)) {} free(c); }   /* x64 조각에는 링커 서명이 없음 → 맥에서는 통째로 ad-hoc 서명 */
#endif
}
static void macZipAdd(Bb *body, Bb *cd, int *ne, const char *name, const unsigned char *data, size_t n, unsigned mode) {
    size_t nl = strlen(name); uint32_t crc = data ? crc32b(data, n) : 0, off = (uint32_t)body->n;
    bbU32(body, 0x04034b50); bbU16(body, 20); bbU16(body, 0x0800); bbU16(body, 0); bbU16(body, 0); bbU16(body, 0x21);
    bbU32(body, crc); bbU32(body, (uint32_t)n); bbU32(body, (uint32_t)n); bbU16(body, (unsigned)nl); bbU16(body, 0);
    bbPut(body, name, nl); if (n) bbPut(body, data, n);
    bbU32(cd, 0x02014b50); bbU16(cd, 0x0314); bbU16(cd, 20); bbU16(cd, 0x0800); bbU16(cd, 0); bbU16(cd, 0); bbU16(cd, 0x21);   /* 만든 곳 = 유닉스 (3) → 속성 = 권한 */
    bbU32(cd, crc); bbU32(cd, (uint32_t)n); bbU32(cd, (uint32_t)n); bbU16(cd, (unsigned)nl); bbU16(cd, 0); bbU16(cd, 0); bbU16(cd, 0); bbU16(cd, 0);
    bbU32(cd, (uint32_t)mode << 16); bbU32(cd, off); bbPut(cd, name, nl); (*ne)++;
}
static void plistEsc(char **o, const char *t) { for (; *t; t++) { if (*t == '&') *o = catf(*o, "&amp;"); else if (*t == '<') *o = catf(*o, "&lt;"); else if (*t == '>') *o = catf(*o, "&gt;"); else *o = catf(*o, "%c", *t); } }
/* bin = 이 대상의 실행기 · out = .zip (기본) 또는 .app 폴더 */
static void macPackage(const char *pd, const char *rt, const char *bin, const char *outArg) {
    char *name = projName(pd), *bd = fmtdup("%s/build/jdh/mac", pd); mkdirs(bd);
    int asApp = endsWith(outArg, ".app");
    char *app = asApp ? xdup(outArg) : fmtdup("%s/%s.app", bd, name);
    char *mo = fmtdup("%s/Contents/MacOS", app), *re = fmtdup("%s/Contents/Resources", app), *fw = fmtdup("%s/Contents/Frameworks", app);
    mkdirs(mo); mkdirs(re); mkdirs(fw);
    char *exe = fmtdup("%s/%s", mo, name); remove(exe); copyFile(bin, exe);
#ifndef _WIN32
    chmod(exe, 0755);
#endif
    char *pl = fmtdup("%s/game.jbp", re); macPayloadFile(pl, pd);
    /* 아이콘: 프로젝트의 icon (PNG · ICO 의 PNG 칸) → icns (PNG 를 그대로 담는 칸) · 없으면 기본 아이콘의 가장 큰 PNG */
    size_t il = 0; int ipng = 0; char *from = NULL; unsigned char *ib = projIcon(pd, 1, &il, &ipng, &from);
    if (!ib) { char *dp = fmtdup("%s/win/icon.png", rt); ib = readAll(dp, &il); free(dp); }
    if (!ib) { char *di = fmtdup("%s/win/icon.ico", rt); size_t n; unsigned char *b = readAll(di, &n);
        if (b && isIco(b, n)) { int cnt = b[4] | b[5] << 8, bw = -1; size_t bo = 0, bn = 0;
            for (int i = 0; i < cnt && 6 + 16 * (size_t)(i + 1) <= n; i++) { const unsigned char *e = b + 6 + 16 * i; size_t sz = e[8] | e[9] << 8 | e[10] << 16 | (size_t)e[11] << 24, of = e[12] | e[13] << 8 | e[14] << 16 | (size_t)e[15] << 24; int ew = e[0] ? e[0] : 256;
                if (of + sz <= n && sz > 8 && !memcmp(b + of, "\x89PNG", 4) && ew > bw) { bw = ew; bo = of; bn = sz; } }
            if (bw > 0) { ib = malloc(bn); memcpy(ib, b + bo, bn); il = bn; } }
        free(b); free(di); }
    int hasIcon = 0;
    if (ib) { int w, h; if (pngWH(ib, il, &w, &h)) {
        const char *ty = w >= 1024 ? "ic10" : w >= 512 ? "ic09" : w >= 256 ? "ic08" : "ic07";
        Bb ic = {0}; unsigned char hd[8]; memcpy(hd, "icns", 4); wrBE32(hd + 4, (uint32_t)(16 + il)); bbPut(&ic, hd, 8);
        memcpy(hd, ty, 4); wrBE32(hd + 4, (uint32_t)(8 + il)); bbPut(&ic, hd, 8); bbPut(&ic, ib, il);
        char *ip = fmtdup("%s/icon.icns", re); writeAll(ip, ic.b, ic.n); free(ip); free(ic.b); hasIcon = 1;
        printf("  아이콘: %s\n", from ? from : "기본 아이콘"); }
        free(ib); }
    /* SDL2: SDK 의 runtime/mac/SDL2.framework (SDL 공식 맥 판 그대로 · arm64 + x64 · 서명 보존) — 없으면 넣지 않고 알림 */
    const char *se = getenv("JDH_SDL_MAC"); char *sdl = se && *se ? xdup(se) : fmtdup("%s/mac/SDL2.framework/Versions/A/SDL2", rt);
    char *fwd = fmtdup("%s/SDL2.framework/Versions/A/Resources", fw); mkdirs(fwd);
    char *fsdl = fmtdup("%s/SDL2.framework/Versions/A/SDL2", fw), *fpl = fmtdup("%s/Info.plist", fwd), *spl = xdup(sdl); remove(fsdl);
    { char *sl = strrchr(spl, '/'); if (sl) { *sl = 0; char *t = fmtdup("%s/Resources/Info.plist", spl); free(spl); spl = t; } }
    int hasSdl = isFile(sdl), hasSpl = hasSdl && isFile(spl); if (hasSpl) copyFile(spl, fpl);
    if (hasSdl) { copyFile(sdl, fsdl);
#ifndef _WIN32
        chmod(fsdl, 0755);
#endif
    } else printf("  ⚠ 맥용 SDL2 가 없어 (%s) .app 에 넣지 못했습니다 — 이대로는 맥에서 열리지 않습니다 (JDH 를 다시 설치하거나 JDH_SDL_MAC)\n", sdl);
    /* Info.plist */
    char *bid = xdup("com.jawbreaker."); for (const char *q = name; *q; q++) { unsigned char c = (unsigned char)*q; bid = catf(bid, "%c", isalnum(c) ? c : '-'); }
    char *ver = projField(pd, "version"); if (!ver || !*ver) { free(ver); ver = xdup("1.0"); }
    char *ip = xdup("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\">\n<dict>\n");
    ip = catf(ip, "  <key>CFBundleExecutable</key><string>"); plistEsc(&ip, name); ip = catf(ip, "</string>\n");
    ip = catf(ip, "  <key>CFBundleName</key><string>"); plistEsc(&ip, name); ip = catf(ip, "</string>\n");
    ip = catf(ip, "  <key>CFBundleDisplayName</key><string>"); plistEsc(&ip, name); ip = catf(ip, "</string>\n");
    ip = catf(ip, "  <key>CFBundleIdentifier</key><string>%s</string>\n", bid);
    ip = catf(ip, "  <key>CFBundleShortVersionString</key><string>"); plistEsc(&ip, ver); ip = catf(ip, "</string>\n  <key>CFBundleVersion</key><string>"); plistEsc(&ip, ver); ip = catf(ip, "</string>\n");
    ip = catf(ip, "  <key>CFBundlePackageType</key><string>APPL</string>\n  <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>\n");
    ip = catf(ip, "  <key>LSMinimumSystemVersion</key><string>11.0</string>\n  <key>NSHighResolutionCapable</key><true/>\n  <key>LSApplicationCategoryType</key><string>public.app-category.games</string>\n");
    if (hasIcon) ip = catf(ip, "  <key>CFBundleIconFile</key><string>icon</string>\n");
    ip = catf(ip, "</dict>\n</plist>\n");
    char *ipf = fmtdup("%s/Contents/Info.plist", app); writeAll(ipf, ip, strlen(ip));
    if (asApp) printf("✔ 만들었습니다: %s (%s)\n", app, targetName());
    else {
        char *out = endsWith(outArg, ".zip") ? xdup(outArg) : fmtdup("%s-mac.zip", outArg);
        Bb body = {0}, cd = {0}, eo = {0}; int ne = 0;
        const char *dirs[] = {"", "/Contents", "/Contents/MacOS", "/Contents/Resources", "/Contents/Frameworks", "/Contents/Frameworks/SDL2.framework", "/Contents/Frameworks/SDL2.framework/Versions", "/Contents/Frameworks/SDL2.framework/Versions/A", "/Contents/Frameworks/SDL2.framework/Versions/A/Resources"};
        for (int i = 0; i < (hasSdl ? 9 : 5); i++) { char *d = fmtdup("%s.app%s/", name, dirs[i]); macZipAdd(&body, &cd, &ne, d, NULL, 0, 040755); free(d); }
        struct { const char *src, *rel; unsigned mode; } F[] = {{ipf, "Contents/Info.plist", 0100644}, {exe, NULL, 0100755}, {pl, "Contents/Resources/game.jbp", 0100644},
            {hasIcon ? "icon" : NULL, "Contents/Resources/icon.icns", 0100644}, {hasSdl ? fsdl : NULL, "Contents/Frameworks/SDL2.framework/Versions/A/SDL2", 0100755},
            {hasSpl ? fpl : NULL, "Contents/Frameworks/SDL2.framework/Versions/A/Resources/Info.plist", 0100644}};
        for (int i = 0; i < 6; i++) {
            if (!F[i].src) continue;
            char *src = i == 3 ? fmtdup("%s/icon.icns", re) : xdup(F[i].src);
            char *rel = F[i].rel ? fmtdup("%s.app/%s", name, F[i].rel) : fmtdup("%s.app/Contents/MacOS/%s", name, name);
            size_t n; unsigned char *b = readAll(src, &n); if (!b) die("파일을 읽을 수 없습니다: %s", src);
            macZipAdd(&body, &cd, &ne, rel, b, n, F[i].mode); free(b); free(src); free(rel);
        }
        bbU32(&eo, 0x06054b50); bbU16(&eo, 0); bbU16(&eo, 0); bbU16(&eo, (unsigned)ne); bbU16(&eo, (unsigned)ne);
        bbU32(&eo, (uint32_t)cd.n); bbU32(&eo, (uint32_t)body.n); bbU16(&eo, 0);
        FILE *f = fopen(out, "wb"); if (!f) die("파일을 만들 수 없습니다: %s", out);
        fwrite(body.b, 1, body.n, f); fwrite(cd.b, 1, cd.n, f); fwrite(eo.b, 1, eo.n, f); if (fclose(f)) die("파일을 쓰다가 실패했습니다: %s", out);
        printf("✔ 만들었습니다: %s (%.1f MB · %s · %s.app)\n", out, (body.n + cd.n + eo.n) / 1048576.0, targetName(), name);
        printf("  맥에서 처음 열 때 「확인되지 않은 개발자」 경고가 나오면: 시스템 설정 › 개인정보 보호 및 보안 › 「그래도 열기」 (터미널: xattr -cr %s.app)\n", name);
        free(body.b); free(cd.b); free(eo.b); free(out);
    }
    free(name); free(bd); free(app); free(mo); free(re); free(fw); free(exe); free(pl); free(sdl); free(fsdl); free(fwd); free(fpl); free(spl); free(bid); free(ver); free(ip); free(ipf);
}
/* 리눅스 · 맥 파이썬 묶음 (sdk/python-unix/ · tools/pybundle.py) 안의 대상 폴더 이름 — 실행기 (py.c 의 JB_PYTARGET) 와 같음 */
static const char *pyTargetDir(int t) { return t == TG_LINUX_ARM64 ? "linux-arm64" : t == TG_LINUX_X64 ? "linux-x64" : t == TG_MAC_X64 ? "mac-x64" : "mac-arm64"; }
static int PY_MISS;
static void pyBundleSet(char *dir) {
    PY_BUNDLE = dir; for (int i = 0; i < 4; i++) PY_SUB[i] = NULL;
    if (TARGET == TG_WIN) return;
    PY_SUB[0] = "common"; PY_SUB[1] = pyTargetDir(TARGET == TG_MAC ? TG_MAC_ARM64 : TARGET); if (TARGET == TG_MAC) PY_SUB[2] = "mac-x64";
}
static int hasBytes(const unsigned char *b, size_t n, const char *k) { size_t m = strlen(k); for (size_t i = 0; i + m <= n; i++) if (b[i] == (unsigned char)k[0] && !memcmp(b + i, k, m)) return 1; return 0; }
static int BASE_ONLY;   /* Dev. 의 저장 검사: 실행기 (base) 만 준비하고 프로젝트는 붙이지 않음 (폴더를 바로 검사) · 2 = 컴파일이 필요하면 하지 않고 3 을 돌려줌 */
static int cmdBuildExe(const char *projArg, const char *outArg, int console, const char *base) {
    const char *pd = projDir(projArg);
    if (TARGET == TG_MAC && !MAC_SLICE) {   /* universal: arm64 · x64 를 따로 컴파일 → fat 하나로 → .app */
        char *bdm = fmtdup("%s/build/jdh/mac", pd); mkdirs(bdm);
        char *a = fmtdup("%s/slice-arm64", bdm), *x = fmtdup("%s/slice-x64", bdm), *u = fmtdup("%s/universal", bdm);
        MAC_SLICE = 1;
        printf("  맥 universal — arm64 (Apple 칩) 부터\n"); TARGET = TG_MAC_ARM64; cmdBuildExe(projArg, a, console, NULL);
        printf("  맥 universal — x64 (인텔)\n"); TARGET = TG_MAC_X64; cmdBuildExe(projArg, x, console, NULL);
        MAC_SLICE = 0; TARGET = TG_MAC;
        macFat(a, x, u);
        const char *ra = getenv("JDH_RUNTIME"); char *sdk0 = sdkDir(); char *rt0 = ra && *ra ? xdup(ra) : fmtdup("%s/runtime", sdk0 ? sdk0 : ".");
        if (codeUsesPython(pd)) {
            char *pyd = fmtdup("%s/python-unix", sdk0 ? sdk0 : "."), *z = fmtdup("%s/common/lib/python313.zip", pyd), *t1 = fmtdup("%s/mac-arm64", pyd), *t2 = fmtdup("%s/mac-x64", pyd);
            if (isFile(z) && isDir(t1) && isDir(t2)) { pyBundleSet(pyd); printf("  Use python — SDK 의 파이썬 (arm64 + x64) 을 앱에 같이 넣습니다\n"); }
            free(z); free(t1); free(t2);
        }
        char *nm = projName(pd), *o = outArg ? xdup(outArg) : fmtdup("%s/%s-mac.zip", pd, nm);
        macPackage(pd, rt0, u, o);
        free(a); free(x); free(u); free(bdm); free(nm); free(o); free(rt0); return 0;
    }
    char *home = homeDir(), *sdk = sdkDir();
    if (!sdk) die("jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
    const char *rte = getenv("JDH_RUNTIME"), *sdle = getenv("JDH_SDL");
    char *rt = rte && *rte ? xdup(rte) : fmtdup("%s/runtime", sdk), *sdl = sdle && *sdle ? xdup(sdle) : fmtdup("%s/SDL2", sdk);
    char *rtsrc = fmtdup("%s/src", rt);
    if (!isDir(rtsrc)) die("실행기 소스가 없습니다: %s — JDH 를 다시 설치해 주세요", rtsrc);
    (void)home;
    char *bd = fmtdup("%s/build/jdh", pd); mkdirs(bd);
    /* 1. 라이브러리 풀기 · 잇는 표 만들기 */
    int nj; char **jbx = jbxUsed(pd, &nj);
    for (int li = 0; li < nj; li++) { char *full = fmtdup("%s/%s", pd, jbx[li]); free(jbx[li]); jbx[li] = full; }
    { int ns; SrcLib *sl = srcLibs(pd, &ns, 1);   /* C · C++ · C# 하위 언어 → 구운 .jbx 도 같이 */
      for (int k = 0; k < ns; k++) { jbx = realloc(jbx, sizeof(char*) * (nj + 1)); jbx[nj++] = xdup(sl[k].jbx); } }
    /* Locmitt 의 코드 교환 (WebRTC): 프로젝트가 Use Locmitt 을 쓰면 SDK 의 runtime/rtc (libdatachannel · libjuice · usrsctp · mbedTLS) 를 붙임 */
    int useRtc = 0; char *rtcInc = fmtdup("%s/rtc/include", rt), *rtcLib = fmtdup("%s/rtc/lib", rt);
    if (TARGET != TG_WIN) { free(rtcLib); rtcLib = fmtdup("%s/rtc/lib-%s", rt, TARGET == TG_LINUX_ARM64 ? "linux-arm64" : "linux-x64"); }   /* 대상마다 따로 컴파일한 것 */
    if (codeUsesLocmitt(pd) && IS_MAC(TARGET)) { if (!MAC_SLICE || TARGET == TG_MAC_ARM64) printf("  ⚠ 맥 판에는 아직 WebRTC 라이브러리가 없어 Locmitt 의 코드 교환 (lm.offer · answer · accept) 을 쓸 수 없습니다 — 일련번호 (lm.host · join) 는 됨\n"); }
    else if (codeUsesLocmitt(pd)) {
        char *probe = fmtdup("%s/libdatachannel.a", rtcLib); useRtc = isFile(probe); free(probe);
        if (!useRtc) printf("  ⚠ WebRTC 라이브러리가 없어 (%s) 이 EXE 에서는 Locmitt 의 코드 교환 (lm.offer · answer · accept) 을 쓸 수 없습니다 — 일련번호 (lm.host · join) 는 됨\n", rtcLib);
    }
    /* Use python: .py 를 게임 파일로 · 내보내는 EXE 에는 SDK 의 python/ (Windows 용 embeddable) 도 같이 (jdh run 은 JDH_PYHOME 으로 SDK 의 것을 바로 씀) */
    if (codeUsesPython(pd)) {
        pyModules(pd, &PY_MODS); KEEP_PY = 1;
        printf("  Use python — 모듈 %d 개 (Use 한 .py + import 하는 프로젝트 .py) 만 넣습니다 · 그 밖의 .py (서버 쪽 등) 는 넣지 않음\n", PY_MODS.n);
        for (int i = 0; i < PY_MODS.n; i++) printf("    · %s\n", PY_MODS.path[i]);
        char *pyd = fmtdup("%s/%s", sdk, TARGET == TG_WIN ? "python" : "python-unix");
        if (TARGET != TG_WIN) { char *z = fmtdup("%s/common/lib/python313.zip", pyd), *t = fmtdup("%s/%s", pyd, pyTargetDir(TARGET)); if (!isFile(z) || !isDir(t)) { free(pyd); pyd = fmtdup("%s/python-unix/%s", sdk, pyTargetDir(TARGET)); PY_MISS = 1; } free(z); free(t); }
        if (PY_MISS) printf("  ⚠ 같이 넣을 파이썬이 없어 (%s) 실행하는 PC 에 깔린 파이썬 (libpython3) 을 씁니다 — JDH 를 다시 설치하면 넣을 수 있습니다\n", pyd);
        else if (!isDir(pyd)) printf("  ⚠ 파이썬이 없어 (%s) Use python 이 실행 때 「파이썬을 찾지 못했습니다」 오류가 납니다 — JDH 를 다시 설치해 주세요\n", pyd);
        else if (MAC_SLICE) { }   /* 파이썬은 .app 을 묶을 때 (두 CPU 것 모두) */
        else if (!base) { pyBundleSet(pyd); printf("  Use python — SDK 의 파이썬을 실행 파일에 같이 넣습니다\n"); }
        else {
#ifdef _WIN32
            { const char *ph = getenv("JDH_PYHOME"); if (!ph || !*ph) { char *e = fmtdup("JDH_PYHOME=%s", pyd); _putenv(e); } }   /* 빈 값 = 없음 */
#else
            { const char *ph = getenv("JDH_PYHOME"); if (!ph || !*ph) setenv("JDH_PYHOME", pyd, 1); }
#endif
        }
    }
    int useJs = codeUsesJs(pd);
    if (useJs) {
        jsModules(pd, &JS_MODS); KEEP_JS = 1;
        printf("  Use js — JS 엔진 (QuickJS) 을 실행기에 같이 넣고, .js %d 개 (Use js · 흐름 · 그 파일들이 import 하는 것) 를 넣습니다\n", JS_MODS.n);
        for (int i = 0; i < JS_MODS.n; i++) printf("    · %s\n", JS_MODS.path[i]);
    }
    char *key = NULL;
    if (base) {   /* 실행기를 다시 쓸 수 있는지: JDH 버전 · SDK 위치 · 라이브러리 (이름 · 크기 · 고친 때) · WebRTC 가 같으면 */
        key = fmtdup("jdh %s\nsdk %s\n%s\nrtc %d\njs %d\ntarget %d\n", JDH_VERSION, sdk, console ? "console" : "window", useRtc, useJs, TARGET);
        if (CFN_PATH) key = catf(key, "cfn %08x\n", cfnHash(CFN_PATH));
        for (int li = 0; li < nj; li++) { struct stat st; if (!stat(jbx[li], &st)) key = catf(key, "%s %lld %lld\n", jbx[li], (long long)st.st_size, (long long)st.st_mtime); }
        char *kp = fmtdup("%s.key", base); size_t kl = 0;
        unsigned char *kb = isFile(kp) && isFile(base) ? readAll(kp, &kl) : NULL;
        if (kb && kl == strlen(key) && !memcmp(kb, key, kl)) {
            if (BASE_ONLY) { if (TARGET == TG_WIN) csCopyDlls(base); free(kb); free(kp); return 0; }
            char *out = outArg ? xdup(outArg) : fmtdup("%s/%s%s", pd, projName(pd), EXT());
            remove(out); copyFile(base, out);
            if (IS_MAC(TARGET)) { char *jp = fmtdup("%s.jbp", out); macPayloadFile(jp, pd); free(jp); } else appendPayload(out, pd);
#ifndef _WIN32
            chmod(out, 0755);
#endif
            printf("✔ 실행기는 그대로 · 프로젝트 파일만 새로 붙였습니다: %s\n", out);
            if (TARGET == TG_WIN) csCopyDlls(out);
            free(kb); free(kp); return 0;
        }
        free(kb); free(kp);
        if (BASE_ONLY == 2) return 3;
    }
    char **objsrc = NULL; int *objlib = NULL; int nobj = 0;
    char *genp = genExtTable(bd, jbx, nj, &objsrc, &objlib, &nobj);
    if (getenv("JDH_GEN_ONLY")) { printf("✔ 표를 만들었습니다: %s\n", genp); return 0; }
    /* 2. 컴파일: 라이브러리 C (라이브러리마다 이름을 구분) → 실행기 + 표 + 라이브러리 */
    char *zig = zigCmd();
    const char *tgn = TARGET == TG_WIN ? "x86_64-windows-gnu" : TARGET == TG_MAC_ARM64 ? "aarch64-macos.11.0" : TARGET == TG_MAC_X64 ? "x86_64-macos.11.0" : TARGET == TG_LINUX_ARM64 ? "aarch64-linux-gnu.2.28" : "x86_64-linux-gnu.2.28";   /* glibc 2.28 = Debian 10 · Ubuntu 18.10 · RHEL 8 부터 */
    char *tgs = fmtdup("-target %s", tgn); const char *tg = tgs;
    char *objs = xdup("");
    for (int q = 0; q < nobj; q++) {
        char *o = fmtdup("%s/x%d_%d.o", bd, objlib[q], q);
        char *cmd = fmtdup("%s %s %s -O2 -c -Wall -Wno-unused-function -DJDH_LIB=x%d -I\"%s\" -o \"%s\" \"%s\"", zig, endsWith(objsrc[q], ".cpp") ? "c++" : "cc", tg, objlib[q], sdk, o, objsrc[q]);   /* C++ 는 zig c++ (libc++ 헤더) */
        if (run(cmd)) die("라이브러리의 C 구현을 컴파일하지 못했습니다: %s", objsrc[q]);
        objs = catf(objs, " \"%s\"", o); free(cmd);
    }
    char *name = projName(pd);
    char *out = outArg ? xdup(outArg) : fmtdup("%s/%s%s", pd, name, EXT());
    char *macOut = NULL;   /* 맥: 실행기만 여기 컴파일 → .app 으로 묶음 (base · 조각 빼고) */
    if (IS_MAC(TARGET) && !MAC_SLICE && !base) { macOut = outArg ? xdup(outArg) : fmtdup("%s/%s-mac.zip", pd, name); free(out); char *md = fmtdup("%s/mac", bd); mkdirs(md); out = fmtdup("%s/runner", md); free(md); }
    char *srcs = xdup(""); DIR *sd = opendir(rtsrc); struct dirent *se; int nrt = 0;
    while (sd && (se = readdir(sd))) if (endsWith(se->d_name, ".c") && strcmp(se->d_name, "ext_none.c") && strncmp(se->d_name, "wasm", 4) && !(CFN_PATH && !strcmp(se->d_name, "cfn_none.c")))   /* wasm*.c = HTML · APK 판 (runtime/wasm) */ { srcs = catf(srcs, " \"%s/%s\"", rtsrc, se->d_name); nrt++; }
    if (sd) closedir(sd);
    if (!nrt) die("실행기 소스가 비어 있습니다: %s", rtsrc);
    if (CFN_PATH) { srcs = catf(srcs, " \"%s\"", CFN_PATH); printf("  컴파일된 값 함수를 같이 넣습니다 (%s)\n", CFN_PATH); }
    char *sdla = NULL, *sdlInc = NULL;
    if (TARGET == TG_WIN) {
        sdla = fmtdup("%s/lib/libSDL2.a", sdl); sdlInc = fmtdup("%s/include/SDL2", sdl);
        if (!isFile(sdla)) die("SDL2 가 없습니다: %s — JDH 를 다시 설치해 주세요", sdla);
    } else { sdlInc = linuxSdlInc(rt); sdla = linuxSdlStub(zig, tgn, rt, bd); }
    /* 아이콘 · 고해상도 화면 설정 (리소스 · Windows 만): 프로젝트 폴더에 icon.ico 가 있으면 그것을, 없으면 기본 아이콘 */
    char *rcarg = xdup("");
    if (TARGET == TG_WIN) {
        char *mf = fmtdup("%s/win/app.manifest", rt), *di = fmtdup("%s/win/icon.ico", rt), *pi = NULL;
        size_t ml, il; int ipng; unsigned char *mb = isFile(mf) ? readAll(mf, &ml) : NULL, *ib = projIcon(pd, 0, &il, &ipng, &pi);   /* project.jbs 의 icon = … (PNG · ICO) · 없으면 icon.ico */
        const char *ic = ib ? pi : di; if (!ib && isFile(di)) ib = readAll(di, &il);
        if (mb && ib) {
            if (!isIco(ib, il)) die("아이콘 파일이 .ico 형식이 아닙니다: %s", ic);
            char *p1 = fmtdup("%s/app.manifest", bd), *p2 = fmtdup("%s/icon.ico", bd), *p3 = fmtdup("%s/app.rc", bd);
            const char *rc = "1 24 \"app.manifest\"\n1 ICON \"icon.ico\"\n";
            writeAll(p1, mb, ml); writeAll(p2, ib, il); writeAll(p3, rc, strlen(rc));
            free(rcarg); rcarg = fmtdup(" \"%s\"", p3);
            if (pi) printf("  아이콘: 프로젝트의 %s\n", pi); else printf("  아이콘: 기본 아이콘\n");
        } else printf("  ⚠ 아이콘 · 화면 설정 파일이 없어 넣지 않았습니다 (%s/win) — JDH 를 다시 설치해 주세요\n", rt);
    }
    remove(out);
    const char *cout = base ? base : out;   /* 실행기를 둘 곳 (base 면 나중에 다시 씀) */
    if (base) remove(base);
    printf("  실행기를 컴파일합니다 (처음에는 1분쯤 걸릴 수 있습니다)…\n");
    int anyCpp = useRtc; for (int q = 0; q < nobj; q++) if (endsWith(objsrc[q], ".cpp")) anyCpp = 1;   /* C++ 가 있으면 libc++ 와 같이 링크 (libdatachannel 도 C++) */
    char *rtcArg = useRtc ? fmtdup(" -DJB_RTC -I\"%s\"", rtcInc) : xdup("");
    if (useJs) rtcArg = catf(rtcArg, " -DJB_JS");
    if (TARGET == TG_WIN && !console) rtcArg = catf(rtcArg, " -DJB_HIDECON");   /* zig 가 -mwindows 를 무시해 콘솔 EXE 가 됨 → 혼자 쓰는 콘솔 (더블클릭) 이면 실행기가 바로 닫음 */   /* js.c · qjs_*.c (QuickJS) */
    char *rtcLibs = useRtc ? fmtdup(" \"%s/libdatachannel.a\" \"%s/libjuice.a\" \"%s/libusrsctp.a\" \"%s/libmbedtls.a\" \"%s/libmbedx509.a\" \"%s/libmbedcrypto.a\" -liphlpapi -lbcrypt", rtcLib, rtcLib, rtcLib, rtcLib, rtcLib, rtcLib) : xdup("");
    if (useRtc) printf("  WebRTC (Locmitt 의 코드 교환) 를 같이 붙입니다\n");
    if (TARGET != TG_WIN && useRtc) { free(rtcLibs); rtcLibs = fmtdup(" \"%s/libdatachannel.a\" \"%s/libjuice.a\" \"%s/libusrsctp.a\" \"%s/libmbedtls.a\" \"%s/libmbedx509.a\" \"%s/libmbedcrypto.a\"", rtcLib, rtcLib, rtcLib, rtcLib, rtcLib, rtcLib); }
    char macRp[4200] = "";   /* 맥 jdh run (.app 이 아님): SDK 의 runtime/mac/SDL2.framework 를 찾게 */
#ifndef _WIN32
    if (IS_MAC(TARGET) && !macOut && !MAC_SLICE) { char ab[4096]; if (realpath(rt, ab)) snprintf(macRp, sizeof macRp, " -Wl,-rpath,\"%s/mac\"", ab); }
#endif
    char *cmd = TARGET == TG_WIN
        ? fmtdup("%s %s %s -O2 -s %s -w%s -I\"%s/vendor\" -I\"%s\" -I\"%s\" -I\"%s\" -D_REENTRANT -DSDL_MAIN_HANDLED -o \"%s\"%s \"%s\"%s%s \"%s\"%s -lm -lpthread -lcomdlg32 -lsetupapi -lcfgmgr32 -lwinmm -limm32 -lversion -lole32 -loleaut32 -lgdi32 -luuid -lshell32 -luser32 -ladvapi32 -lwinhttp -lws2_32 -lsecur32 -lcrypt32 -lncrypt",
            zig, anyCpp ? "c++" : "cc", tg, console ? "-mconsole" : "-mwindows", rtcArg, rt, sdlInc, rtsrc, sdk, cout, srcs, genp, objs, rcarg, sdla, rtcLibs)
        : IS_MAC(TARGET)
        ? fmtdup("%s %s %s -O2 -w%s -I\"%s/vendor\" -I\"%s\" -I\"%s\" -I\"%s\" -D_REENTRANT -o \"%s\"%s \"%s\"%s \"%s\"%s -lm -lpthread -Wl,-rpath,@executable_path/../Frameworks -Wl,-rpath,@executable_path%s",   /* 맥: SDL2 = .app/Contents/Frameworks · 링커가 ad-hoc 서명 */
            zig, anyCpp ? "c++" : "cc", tg, rtcArg, rt, sdlInc, rtsrc, sdk, cout, srcs, genp, objs, sdla, rtcLibs, macRp)
        : fmtdup("%s %s %s -O2 -s -w%s -I\"%s/vendor\" -I\"%s\" -I\"%s\" -I\"%s\" -D_REENTRANT -o \"%s\"%s \"%s\"%s \"%s\"%s -lm -lpthread -ldl",   /* 리눅스: SDL2 · OpenSSL · 파이썬은 실행 때 그 PC 의 것 */
            zig, anyCpp ? "c++" : "cc", tg, rtcArg, rt, sdlInc, rtsrc, sdk, cout, srcs, genp, objs, sdla, rtcLibs);
    if (run(cmd) || !isFile(cout)) die("실행 파일을 만들지 못했습니다 (위 메시지를 확인하세요)");
    if (TARGET == TG_WIN) {   /* 링커가 EXE 옆에 남기는 가져오기 .lib (GPU 선택 표시 내보내기 때문 · 실행에 필요 없음) 지우기 */
        char *dir = xdup(cout); char *sl = (char *)baseName(dir); if (sl > dir) sl[-1] = 0; else strcpy(dir, ".");
        DIR *d = opendir(dir); struct dirent *e;
        if (d) { while ((e = readdir(d))) { if (!endsWith(e->d_name, ".lib")) continue; char *lp = fmtdup("%s/%s", dir, e->d_name); size_t ln; unsigned char *lb = readAll(lp, &ln);
                int imp = lb && ln > 8 && !memcmp(lb, "!<arch>", 7) && hasBytes(lb, ln, "__IMPORT_DESCRIPTOR_") && hasBytes(lb, ln, "NvOptimusEnablement");
                free(lb); if (imp) remove(lp); free(lp); } closedir(d); }
        free(dir); }
    if (base) { char *kp = fmtdup("%s.key", base); writeAll(kp, key, strlen(key)); free(kp); if (BASE_ONLY) { if (TARGET == TG_WIN) csCopyDlls(base); return 0; } copyFile(base, out); }
    if (IS_MAC(TARGET)) {   /* 맥: 프로젝트는 실행 파일 밖 (서명 보존) */
#ifndef _WIN32
        chmod(out, 0755);
#endif
        if (MAC_SLICE) return 0;
        if (macOut) { macPackage(pd, rt, out, macOut); return 0; }
        char *jp = fmtdup("%s.jbp", out); macPayloadFile(jp, pd); free(jp);
        printf("✔ 만들었습니다: %s (%s)\n", out, targetName()); return 0;
    }
    /* 3. 프로젝트 붙이기 */
    appendPayload(out, pd);
#ifndef _WIN32
    chmod(out, 0755);
#endif
    size_t total; unsigned char *b = readAll(out, &total); free(b);
    printf("✔ 만들었습니다: %s (%.1f MB · %s)\n", out, total / 1048576.0, targetName());
    if (TARGET == TG_WIN) csCopyDlls(out);
    return 0;
}
/* jdh run [프로젝트] — main 을 실행 (프로젝트의 run.bat 이 부름)
 *   콘솔 판 실행기를 build/jdh/run-base.exe 에 두고 (라이브러리가 바뀔 때만 다시 컴파일) 프로젝트를 붙여 build/jdh/run/<이름>.exe 로 실행
 *   print 는 이 창에 나옴 · 서버처럼 계속 도는 프로그램은 Ctrl+C 로 끝냄 · 돌려주는 값 = 프로그램의 종료 코드 */
static char *projField(const char *pd, const char *key);
static int pyFlowFile(const char *pd, const char *rel); static int jsFlowFile(const char *pd, const char *rel);
/* main 이 JB 가 아닌 서버 (server.js · server.py · server.php) — jdh run 은 node · python · php 로 돌림 · jdh check 는 건너뜀 */
static const char *nonJbMain(const char *pd, const char *mainArg) {
    const char *m = mainArg ? mainArg : projField(pd, "main");
    if (m && (endsWith(m, ".py") || endsWith(m, ".js") || endsWith(m, ".mjs"))) { char *r = xdup(m); char *q = r; while (q[0] == '.' && q[1] == '/') q += 2; int fl;
        if (isServerProj(pd)) { char *fp = fmtdup("%s/%s", pd, q), *t = (char *)readAll(fp, NULL); fl = t && strstr(t, "JawHelper"); free(t); free(fp); }   /* 서버 프로젝트 (server.bat · server.sh) 의 .py · .js = 서버 (JawHelper 를 쓰면 게임) */
        else fl = pyFlowFile(pd, q) || jsFlowFile(pd, q);
        free(r); if (fl) return NULL; }   /* JawHelper 를 쓰는 .js 도 */   /* JawHelper 를 쓰는 .py = 게임의 시작 파일 (흐름) */
    return m && (endsWith(m, ".js") || endsWith(m, ".mjs") || endsWith(m, ".cjs") || endsWith(m, ".py") || endsWith(m, ".php")) ? m : NULL;
}
/* 파이썬 서버를 JDH 의 파이썬으로: 서버와 그것이 import 하는 프로젝트 .py 가 쓰는 모듈이 모두 있으면 그대로 돌리고, 없는 것이 있으면 97 로 끝냄 (→ 그 PC 의 파이썬) */
static const char *PYSRV =
"import sys, os\n"
"sys.pycache_prefix = os.path.join(os.getcwd(), 'build', 'jdh', 'pyc')\n"   /* 프로젝트의 __pycache__ 를 읽지 않음 — 소스와 다른 코드가 들어 있을 수 있음 (jdh lock 은 이 폴더를 비움) */
"import ast, runpy, importlib.util as iu\n"
"f = sys.argv[1]; root = os.getcwd(); top = os.path.dirname(os.path.abspath(f))\n"
"sys.path[:0] = [p for p in dict.fromkeys([top, root, os.path.join(root, 'lib', 'site')]) if os.path.isdir(p)]\n"
"def lacks():\n"
"    seen, todo = set(), [f]\n"
"    while todo:\n"
"        p = todo.pop()\n"
"        if p in seen: continue\n"
"        seen.add(p)\n"
"        try: t = ast.parse(open(p, 'rb').read())\n"
"        except Exception: continue\n"
"        for n in ast.walk(t):\n"
"            for m in ([a.name for a in n.names] if isinstance(n, ast.Import) else [n.module] if isinstance(n, ast.ImportFrom) and n.module and not n.level else []):\n"
"                m = m.split('.')[0]\n"
"                if m == 'multiprocessing' and os.name != 'nt': return m\n"
"                try: s = iu.find_spec(m)\n"
"                except Exception: s = None\n"
"                if s is None: return m\n"
"                o = os.path.abspath(s.origin or '')\n"
"                if o.endswith('.py') and o.startswith(root + os.sep) and os.sep + 'site' + os.sep not in o: todo.append(o)\n"
"if not os.environ.pop('JDH_PYSRV_FORCE', ''):\n"
"    m = lacks()\n"
"    if m: print('  ' + m + ' — JDH 의 파이썬으로는 쓸 수 없어 이 PC 에 깔린 파이썬으로 돌립니다', flush=True); sys.exit(97)\n"
"sys.argv = sys.argv[1:]\n"
"runpy.run_path(f, run_name='__main__')\n";
static int haveCmd(const char *name);
/* → 끝난 코드 · -2 = JDH 의 파이썬이 없거나 맞지 않음 */
static int runPyServer(const char *pd, const char *nj, int force) {
    char *sdk = sdkDir(); if (!sdk) return -2;
    char *bd = fmtdup("%s/build/jdh", pd); mkdirs(bd); char *sp = fmtdup("%s/pysrv.py", bd); writeAll(sp, PYSRV, strlen(PYSRV));
#ifdef _WIN32
    char *ex = fmtdup("%s/python/python.exe", sdk); if (!isFile(ex)) return -2;
    for (char *q = ex; *q; q++) if (*q == '/') *q = '\\';
    _putenv(force ? "JDH_PYSRV_FORCE=1" : "JDH_PYSRV_FORCE="); _putenv("PYTHONUTF8=1");
    char *cmd = fmtdup("cd /d \"%s\" && \"%s\" -X utf8 build/jdh/pysrv.py \"%s\"", pd, ex, nj);
#else
    char *home = homeDir(), *ex = home ? fmtdup("%s/bin/jawbreaker", home) : NULL;
    char *z = fmtdup("%s/python-unix/common/lib/python313.zip", sdk), *py = fmtdup("%s/python-unix", sdk), ab[4096], ax[4096];
    if (!ex || !isFile(ex) || !isFile(z) || !realpath(py, ab) || !realpath(ex, ax)) return -2;
    setenv("JDH_PYHOME", ab, 1); if (force) setenv("JDH_PYSRV_FORCE", "1", 1); else unsetenv("JDH_PYSRV_FORCE");
    char *cmd = fmtdup("cd \"%s\" && \"%s\" --python build/jdh/pysrv.py \"%s\"", pd, ax, nj);
#endif
    int r = run(cmd);
#ifndef _WIN32
    unsetenv("JDH_PYHOME"); unsetenv("JDH_PYSRV_FORCE");
    if (r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#endif
    return r == 97 || r == 96 ? -2 : r;
}
static int LOCKED;   /* jdh.lock 이 있는 프로젝트 (lockGate) */
static int RUN_DEBUG; static char RUN_PASS[1200]; static int RUN_PREVIEW; static int RUN_COMPILE;   /* --compile = 값 함수를 C 로 (컴파일러 1단계) */   /* 미리보기 (--shot · --hide …) = 실행기에 그대로 · 실행 파일은 <이름>-preview.exe (▶ 실행과 안 부딪침) */
static int cmdRun(const char *projArg, const char *mainArg) {
    const char *pd = projDir(projArg);
    const char *nj = nonJbMain(pd, mainArg);
    if (nj) {   /* node · python · php 서버 프로젝트 */
        int py = endsWith(nj, ".py"), ph = endsWith(nj, ".php");
        printf("▶ %s %s\n", py ? "python" : ph ? "php" : "node", nj); fflush(stdout);
        if (py) {
            int r = runPyServer(pd, nj, LOCKED); if (r != -2) return r;
            if (LOCKED) die("잠긴 프로젝트의 서버는 JDH 에 든 파이썬으로만 돕니다 — JDH 를 다시 설치해 주세요 (sdk 의 python 이 없습니다)");
            if (!haveCmd("python3") && !haveCmd("python") && !haveCmd("py")) { r = runPyServer(pd, nj, 1); if (r != -2) return r; }   /* 깔린 파이썬도 없음 → 없는 모듈의 오류를 그대로 보여 줌 */
        }
#ifdef _WIN32
        const char *pyx = py && system("where py >nul 2>nul") == 0 ? "py -3" : "python";
        char *cmd = fmtdup("cd /d \"%s\" && %s \"%s\"", pd, py ? pyx : ph ? "php" : "node", nj);
#else
        char *cmd = fmtdup("cd \"%s\" && %s \"%s\"", pd, py ? "python3" : ph ? "php" : "node", nj);
#endif
        int r = run(cmd);
#ifndef _WIN32
        if (r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#endif
        return r;
    }
    char *bd = fmtdup("%s/build/jdh/run", pd); mkdirs(bd);
    if (mainArg) {   /* 같은 프로젝트의 다른 .jb (서버 server.jb 등) — 게임과 같이 돌 수 있게 실행 파일 이름을 따로 */
        char *mp = fmtdup("%s/%s", pd, mainArg);
        if (!endsWith(mainArg, ".jb") || !isFile(mp)) die("실행할 .jb 파일이 없습니다: %s", mainArg);
        free(mp);
    }
    char *tag = xdup(mainArg ? baseName(mainArg) : ""); { size_t tl = strlen(tag); if (tl > 3) tag[tl - 3] = 0; for (char *q = tag; *q; q++) if (*q == ' ') *q = '_'; }
    char *base = fmtdup("%s/build/jdh/run-base%s", pd, EXT()), *out = mainArg ? fmtdup("%s/%s-%s%s", bd, projName(pd), tag, EXT()) : fmtdup("%s/%s%s%s", bd, projName(pd), RUN_PREVIEW ? "-preview" : "", EXT());
    const char *jc = getenv("JDH_COMPILE"); int comp = RUN_COMPILE || (jc && *jc && *jc != '0');
    char *cf = cfnFile(pd);
    if (comp && hostRuns()) CFN_PATH = cfnHas(cf) ? cf : NULL;
    cmdBuildExe(pd, out, 1, base);
    if (comp && hostRuns() && cfnRegen(pd, base, mainArg)) { CFN_PATH = cfnHas(cf) ? cf : NULL; cmdBuildExe(pd, out, 1, base); }   /* 값 함수가 바뀜 → 실행기를 다시 */
    printf("▶ %s%s%s\n", out, mainArg ? "  · " : "", mainArg ? mainArg : "");
    char *mopt = mainArg ? fmtdup(" --main \"%s\"%s", mainArg, RUN_DEBUG ? " --debug" : "") : xdup(RUN_DEBUG ? " --debug" : "");   /* --debug = 디버거 (JawBreaker Dev. 가 표준 입출력으로 다룸) */
    char *cmd = fmtdup("%s\"%s\" --no-box%s%s", hostRuns() ? "" : "wine ", out, mopt, RUN_PASS);   /* 오류는 이 창에만 (메시지 상자 없이) · 리눅스에서 Windows 대상이면 wine 으로 (시험용) */
    int r = run(cmd);
#ifndef _WIN32
    if (r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#endif
    return r;
}
/* jdh check [프로젝트] — 실행하지 않고 검사만 (jdh run 과 같은 실행기 · 오류는 "✖ 파일:줄  메시지") */
/* ---- 다른 언어 파일의 문법 검사 (jdh check) — 오류는 "✖ 파일:줄  메시지" (JawBreaker Dev. 가 두 번 누르면 그 줄로)
 *   C · C++ = JDH 의 zig (cc -fsyntax-only · sdk 의 jdh.h 를 찾음) · js = node --check · py = python 의 ast · php = php -l · json = jdh 의 읽개
 *   C# · 검사기 (node · python) 가 없을 때 = 괄호 · 따옴표 짝 (brCheck — 웹 판 에디터의 brCheck 와 같은 규칙) */
static int haveCmd(const char *name) {
#ifdef _WIN32
    char *c = fmtdup("where %s >nul 2>nul", name);
#else
    char *c = fmtdup("command -v %s >/dev/null 2>&1", name);
#endif
    int r = system(c); free(c); return r == 0;
}
static char *capture(const char *pd, const char *cmd, int *code) {   /* 명령의 출력 (표준 출력 + 오류) */
    { char *d = fmtdup("%s/build/jdh", pd); mkdirs(d); free(d); }
    char *tmp = fmtdup("%s/build/jdh/check-out.txt", pd);
    char *full = fmtdup("%s > \"%s\" 2>&1", cmd, tmp); int r = run(full); free(full);
#ifndef _WIN32
    if (r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#endif
    size_t n; char *o = (char *)readAll(tmp, &n); remove(tmp); free(tmp); if (code) *code = r; return o ? o : xdup("");
}
/* 괄호 ( [ { 와 따옴표의 짝 — lang 'c' = C · C++ · C# · JS (// 와 슬래시-별 주석 · ' " ` 문자열) · 'p' = Python (# 주석 · 세 따옴표) · 돌려줌 = 문제 줄 (0 = 없음) */
static int brCheck(const char *t, char lang, char *msg, size_t mn) {
    char st[512]; int sl[512], sp = 0, ln = 1;
    for (const char *p = t; *p; p++) {
        if (*p == '\n') { ln++; continue; }
        if (lang == 'c' && p[0] == '/' && p[1] == '/') { while (p[1] && p[1] != '\n') p++; continue; }
        if (lang == 'c' && p[0] == '/' && p[1] == '*') { int l0 = ln; p += 2; while (*p && !(p[0] == '*' && p[1] == '/')) { if (*p == '\n') ln++; p++; } if (!*p) { snprintf(msg, mn, "여러 줄 주석이 닫히지 않았습니다"); return l0; } p++; continue; }
        if (lang == 'p' && *p == '#') { while (p[1] && p[1] != '\n') p++; continue; }
        if (lang == 'p' && (p[0] == '\'' || p[0] == '"') && p[1] == p[0] && p[2] == p[0]) { char q = *p; int l0 = ln; p += 3; while (*p && !(p[0] == q && p[1] == q && p[2] == q)) { if (*p == '\n') ln++; p++; } if (!*p) { snprintf(msg, mn, "%c%c%c 문자열이 닫히지 않았습니다", q, q, q); return l0; } p += 2; continue; }
        if (*p == '"' || *p == '\'' || (*p == '`' && lang == 'c')) {
            char q = *p; int l0 = ln; p++;
            while (*p && *p != q) { if (*p == '\\' && p[1]) p++; else if (*p == '\n') { if (q != '`') { snprintf(msg, mn, "%c 문자열이 그 줄에서 닫히지 않았습니다", q); return l0; } ln++; } p++; }
            if (!*p) { snprintf(msg, mn, "%c 문자열이 닫히지 않았습니다", q); return l0; }
            continue;
        }
        if (*p == '(' || *p == '[' || *p == '{') { if (sp < 512) { st[sp] = *p; sl[sp] = ln; } sp++; continue; }
        if (*p == ')' || *p == ']' || *p == '}') {
            char want = *p == ')' ? '(' : *p == ']' ? '[' : '{';
            if (!sp) { snprintf(msg, mn, "'%c' 에 맞는 여는 괄호가 없습니다", *p); return ln; }
            sp--; if (sp < 512 && st[sp] != want) { snprintf(msg, mn, "'%c' 가 %d 줄의 '%c' 와 짝이 맞지 않습니다", *p, sl[sp], st[sp]); return ln; }
        }
    }
    if (sp) { int k = sp > 512 ? 511 : sp - 1; snprintf(msg, mn, "'%c' 가 닫히지 않았습니다", st[k]); return sl[k]; }
    return 0;
}
static const char *PYCHK =   /* python 검사 (build/jdh/pychk.py) — 문법 오류면 "JBLINE 줄 글" */
    "import ast, sys\n"
    "try:\n"
    "    ast.parse(open(sys.argv[1], encoding='utf-8-sig').read(), sys.argv[1])\n"
    "except SyntaxError as e:\n"
    "    print('JBLINE', e.lineno or 1, e.msg); sys.exit(1)\n";
static int chkOne(const char *pd, const char *rel, const char *sdk, int *skipped) {
    char *fp = fmtdup("%s/%s", pd, rel); size_t n; char *t = (char *)readAll(fp, &n); if (!t) { free(fp); return 0; }
    int bad = 0, ln = 0; char msg[512] = "";
    int isC = endsWith(rel, ".c") || endsWith(rel, ".h"), isCpp = endsWith(rel, ".cpp") || endsWith(rel, ".cc") || endsWith(rel, ".cxx") || endsWith(rel, ".hpp") || endsWith(rel, ".hh");
    int isJs = endsWith(rel, ".js") || endsWith(rel, ".mjs") || endsWith(rel, ".cjs"), isPy = endsWith(rel, ".py");
    if (endsWith(rel, ".json")) {
        const char *err = NULL; JV *j = jparse(t, &err, &ln); if (!j) { snprintf(msg, sizeof msg, "JSON: %s", err); bad = 1; }
    } else if (isC || isCpp) {
        char *zig = zigCmd(); int code;
        const char *xl = endsWith(rel, ".h") ? " -x c" : endsWith(rel, ".hpp") || endsWith(rel, ".hh") ? " -x c++" : "";
        char *ob = fmtdup("%s/build/jdh/syntax.o", pd); { char *d = fmtdup("%s/build/jdh", pd); mkdirs(d); free(d); }   /* -fsyntax-only 은 zig 가 오류 없이도 실패를 알려서, 목적 파일까지 컴파일함 */
        char *cmd = fmtdup("%s %s -c -w%s -I\"%s\" -I\"%s/lib\" -o \"%s\" \"%s\"", zig, isCpp ? "c++" : "cc", xl, sdk, pd, ob, fp);
        char *o = capture(pd, cmd, &code); free(cmd); free(zig); remove(ob); free(ob);
        if (code) {
            for (char *l = o; *l && !bad; ) {   /* 경로:줄:열: error: 글 */
                char *e = strchr(l, '\n'); if (e) *e = 0;
                char *er = strstr(l, ": error: ");
                if (er) {
                    char *q = er - 1; while (q > l && *q != ':') q--;          /* :열 */
                    char *q2 = q - 1; while (q2 > l && *q2 != ':') q2--;      /* :줄 */
                    ln = q2 > l ? atoi(q2 + 1) : 0; snprintf(msg, sizeof msg, "%s", er + 9); bad = 1;
                }
                if (!e) break; l = e + 1;
            }
            if (!bad) { char *f = o; while (*f == '\n' || *f == '\r') f++; snprintf(msg, sizeof msg, "C 컴파일러: %.300s", *f ? f : "알 수 없는 오류 (zig 가 있는지 확인하십시오)"); ln = 1; bad = 1; }
        }
        free(o);
    } else if (isJs || isPy) {
        const char *tool = NULL;
        if (isJs) tool = haveCmd("node") ? "node" : NULL;
#ifdef _WIN32
        else tool = haveCmd("py") ? "py -3" : haveCmd("python") ? "python" : NULL;
#else
        else tool = haveCmd("python3") ? "python3" : haveCmd("python") ? "python" : NULL;
#endif
        if (!tool) { (*skipped)++; ln = brCheck(t, isPy ? 'p' : 'c', msg, sizeof msg); bad = ln > 0; }
        else {
            char *cmd;
            if (isJs) cmd = fmtdup("node --check \"%s\"", fp);
            else { char *sc = fmtdup("%s/build/jdh/pychk.py", pd); { char *d = fmtdup("%s/build/jdh", pd); mkdirs(d); free(d); } writeAll(sc, PYCHK, strlen(PYCHK)); cmd = fmtdup("%s \"%s\" \"%s\"", tool, sc, fp); free(sc); }
            int code; char *o = capture(pd, cmd, &code); free(cmd);
            if (code) {
                bad = 1; ln = 1;
                if (isPy) {
                    char *q = strstr(o, "JBLINE ");
                    if (q) { ln = atoi(q + 7); char *m = strchr(q + 7, ' '); if (m) { char *e = strchr(m, '\n'); if (e) *e = 0; snprintf(msg, sizeof msg, "%s", m + 1); } }
                    else snprintf(msg, sizeof msg, "python: %.300s", o);
                } else {   /* node --check: 첫 줄 = 경로:줄 · 아래 SyntaxError: 글 */
                    char *e = strchr(o, '\n'); if (e) { *e = 0; char *c = strrchr(o, ':'); if (c) ln = atoi(c + 1); *e = '\n'; }
                    char *se = strstr(o, "SyntaxError: "); if (!se) se = strstr(o, "Error: ");
                    if (se) { char *e2 = strchr(se, '\n'); if (e2) *e2 = 0; snprintf(msg, sizeof msg, "%s", se); } else snprintf(msg, sizeof msg, "node: %.300s", o);
                    if (ln <= 0) ln = 1;
                }
            }
            free(o);
        }
    } else if (endsWith(rel, ".php")) {   /* php -l: "PHP Parse error:  글 in 경로 on line 줄" (php 가 없으면 괄호 · 따옴표 짝) */
        if (!haveCmd("php")) { (*skipped)++; ln = brCheck(t, 'c', msg, sizeof msg); bad = ln > 0; }
        else {
            char *cmd = fmtdup("php -n -l \"%s\"", fp); int code; char *o = capture(pd, cmd, &code); free(cmd);
            if (code) {
                bad = 1; ln = 1;
                char *pe = strstr(o, "error: "); char *on = strstr(o, " on line ");
                if (on) ln = atoi(on + 9);
                if (pe) { pe += 7; while (*pe == ' ') pe++; char *in = strstr(pe, " in "); if (in && (!on || in < on)) *in = 0; else { char *e = strchr(pe, '\n'); if (e) *e = 0; } snprintf(msg, sizeof msg, "%s", pe); }
                else snprintf(msg, sizeof msg, "php: %.300s", o);
                if (ln <= 0) ln = 1;
            }
            free(o);
        }
    } else if (endsWith(rel, ".cs")) {
        (*skipped)++; ln = brCheck(t, 'c', msg, sizeof msg); bad = ln > 0;
    }
    if (bad) { for (char *q = msg; *q; q++) if (*q == '\r' || *q == '\n') *q = ' '; printf("✖ %s:%d  %s\n", rel, ln > 0 ? ln : 1, msg); fflush(stdout); }
    free(t); free(fp); return bad;
}
static void allScan(const char *root, const char *rel, PList *pl) {   /* 검사할 파일 (build · ext · _data · node_modules · __pycache__ · 숨긴 것 빼고) */
    char *dir = *rel ? fmtdup("%s/%s", root, rel) : xdup(root); DIR *d = opendir(dir); if (!d) { free(dir); return; }
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char *r2 = *rel ? fmtdup("%s/%s", rel, e->d_name) : xdup(e->d_name), *f2 = fmtdup("%s/%s", root, r2);
        if (isDir(f2)) {
            if ((!*rel && (!strcmp(e->d_name, "build") || !strcmp(e->d_name, "ext") || endsWith(e->d_name, "_data"))) || !strcmp(e->d_name, "node_modules") || !strcmp(e->d_name, "__pycache__")) free(r2);
            else { allScan(root, r2, pl); free(r2); }
        } else { pl->path = realloc(pl->path, sizeof(char*) * (pl->n + 1)); pl->path[pl->n++] = r2; }
        free(f2);
    }
    closedir(d); free(dir);
}
static int chkExt(const char *r) {
    static const char *X[] = {".json", ".c", ".h", ".cpp", ".cc", ".cxx", ".hpp", ".hh", ".js", ".mjs", ".cjs", ".py", ".php", ".cs", NULL};
    for (int i = 0; X[i]; i++) if (endsWith(r, X[i])) return 1;
    return 0;
}
static int chkFiles(const char *pd, const char *only) {   /* 돌려줌: 오류가 난 파일 수 */
    char *sdk = sdkDir(); if (!sdk) sdk = xdup(".");
    PList pl = {NULL, 0};
    if (only) { pl.path = malloc(sizeof(char*)); pl.path[0] = xdup(only); pl.n = 1; } else allScan(pd, "", &pl);
    if (pl.n > 1) qsort(pl.path, pl.n, sizeof(char*), cmpStr);
    int bad = 0, nchk = 0, skipped = 0;
    for (int i = 0; i < pl.n; i++) if (chkExt(pl.path[i])) { nchk++; bad += chkOne(pd, pl.path[i], sdk, &skipped); }
    if (nchk) printf("%s 다른 언어 파일 %d개 검사 · %s%s\n", bad ? "✖" : "✔", nchk, bad ? "오류가 있습니다" : "문제 없음", skipped ? " (C# · 검사기 (node · python · php) 가 없는 것은 괄호 · 따옴표 짝만)" : "");
    else if (only) printf("검사할 수 없는 파일입니다: %s\n", only);
    return bad;
}
/* jdh check [프로젝트] [파일] — 실행하지 않고 검사만 (JB = jdh run 과 같은 실행기 · 다른 언어 = 위 검사 · 오류는 "✖ 파일:줄  메시지")
 *   파일을 주면 그 파일만 (프로젝트 기준 경로 · .jb · .jbl 이면 프로젝트의 JB 검사) */
static int cmdCheck(const char *projArg, const char *only) {
    const char *pd = projDir(projArg);
    if (only && !(endsWith(only, ".jb") || endsWith(only, ".jbl") || endsWith(only, ".jbs"))) return chkFiles(pd, only) ? 1 : 0;
    int fb = only ? 0 : chkFiles(pd, NULL);
    { const char *nj = nonJbMain(pd, NULL); if (nj) { printf("JB 검사 없음: main 이 JB 코드가 아닙니다 (%s · node · python · php 서버)\n", nj); return fb ? 1 : 0; } }
    char *bd = fmtdup("%s/build/jdh/run", pd); mkdirs(bd);
    const char *live = getenv("JB_CHECK_SRC");   /* Dev. 의 실시간 검사 — 실행 중인 게임의 EXE 와 겹치지 않게 따로 (-live) */
    char *base = fmtdup("%s/build/jdh/run-base%s", pd, EXT()), *out = fmtdup("%s/%s%s%s", bd, projName(pd), live && *live ? "-live" : "", EXT());
    { char *cf = cfnFile(pd); if (cfnHas(cf)) CFN_PATH = cf; }   /* 컴파일해 둔 cfn.c 가 있으면 같은 run-base 를 씀 (jdh run --compile 과 번갈아 다시 컴파일하지 않게 · 검사는 함수를 돌리지 않음) */
    char *cmd;
    if (live && *live) {   /* 저장할 때마다: 프로젝트를 통째로 넣은 EXE 를 새로 만들지 않고 실행기에 폴더를 줌 (큰 프로젝트 · 새 EXE 를 살피는 백신 때문에 느렸음) */
        const char *nw = getenv("JB_CHECK_NOWAIT"); BASE_ONLY = nw && *nw ? 2 : 1;
        if (cmdBuildExe(pd, out, 1, base) == 3) { printf("검사 미룸: 실행기를 먼저 만들어야 합니다\n"); return 3; }
        cmd = fmtdup("%s\"%s\" --no-box --check \"%s\"", hostRuns() ? "" : "wine ", base, pd);
    } else {
        cmdBuildExe(pd, out, 1, base);
        cmd = fmtdup("%s\"%s\" --no-box --check", hostRuns() ? "" : "wine ", out);
    }
    int r = run(cmd);
#ifndef _WIN32
    if (r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#endif
    return r ? r : fb ? 1 : 0;
}
/* jdh build html [프로젝트] [-o 파일] [--lang ko|en|ja|zh-CN|zh-TW] — 브라우저에서 따로 여는 HTML 하나 (웹 판 실행기 · 사용자 라이브러리 포함)
 *   틀: SDK 의 html/game-<언어>.html (editor/native/ 에 둔 것 · 나중에 C 엔진 wasm 으로 바꿈) — /\*__JB_PROJECT__*\/ 자리에 프로젝트 JSON · __JB_TITLE__ 자리에 이름
 *   라이브러리의 권한 (files.read · network) 은 선언한 대로 허락해 넣음 (만드는 사람이 그 프로젝트의 주인) */
typedef struct { char *s; size_t n, cap; } Sb;   /* 이어 붙이는 버퍼 */
static void sbPut(Sb *b, const char *t, size_t n) {
    if (b->n + n + 1 > b->cap) { b->cap = (b->n + n + 1) * 2; b->s = realloc(b->s, b->cap); if (!b->s) die("메모리가 부족합니다"); }
    memcpy(b->s + b->n, t, n); b->n += n; b->s[b->n] = 0;
}
static void sbStr(Sb *b, const char *t) { sbPut(b, t, strlen(t)); }
static void jsonStr(Sb *o, const char *s, size_t n) {
    sbPut(o, "\"", 1);
    size_t run0 = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i]; char e[8]; int el = 0;
        if (c == '"' || c == '\\') { e[0] = '\\'; e[1] = (char)c; el = 2; }
        else if (c == '\n') { memcpy(e, "\\n", 2); el = 2; }
        else if (c == '\t') { memcpy(e, "\\t", 2); el = 2; }
        else if (c < 0x20 || c == '<') { snprintf(e, sizeof e, "\\u%04x", c); el = 6; }
        if (el) { sbPut(o, s + run0, i - run0); sbPut(o, e, (size_t)el); run0 = i + 1; }
    }
    sbPut(o, s + run0, n - run0); sbPut(o, "\"", 1);
}
static int utf8Text(const unsigned char *b, size_t n) {   /* 올바른 UTF-8 · 0 바이트 없음 */
    for (size_t i = 0; i < n;) {
        unsigned c = b[i]; if (!c) return 0;
        int k = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        if (k < 0 || (k && i + k >= n)) return 0;
        for (int q = 1; q <= k; q++) if ((b[i + q] & 0xC0) != 0x80) return 0;
        i += k + 1;
    }
    return 1;
}
static const char *mimeOf(const char *p) {
    const char *x = strrchr(p, '.'); if (!x) return "application/octet-stream";
    static const char *M[][2] = {{".png","image/png"},{".jpg","image/jpeg"},{".jpeg","image/jpeg"},{".gif","image/gif"},{".webp","image/webp"},{".bmp","image/bmp"},
        {".wav","audio/wav"},{".mp3","audio/mpeg"},{".ogg","audio/ogg"},{".m4a","audio/mp4"},{".ttf","font/ttf"},{".otf","font/otf"},{NULL,NULL}};
    for (int i = 0; M[i][0]; i++) if (!strcasecmp(x, M[i][0])) return M[i][1];
    return "application/octet-stream";
}
static int binExt(const char *p) {   /* 언제나 base64 로 (글자처럼 보여도 \r\n 을 바꾸면 안 됨) — 그림 · 소리 · 글꼴 · .jbx · 3D 모델의 바이너리 (.glb · glTF 의 .bin · STL · PLY) */
    const char *m = mimeOf(p); if (strcmp(m, "application/octet-stream") || endsWith(p, ".jbx")) return 1;
    const char *x = strrchr(p, '.'); return x && (!strcasecmp(x, ".glb") || !strcasecmp(x, ".bin") || !strcasecmp(x, ".stl") || !strcasecmp(x, ".hdr") || !strcasecmp(x, ".ply"));
}
static char *b64(const unsigned char *b, size_t n) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char *o = xalloc((n + 2) / 3 * 4 + 1), *w = o;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = b[i] << 16 | (i + 1 < n ? b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
        *w++ = T[v >> 18 & 63]; *w++ = T[v >> 12 & 63]; *w++ = i + 1 < n ? T[v >> 6 & 63] : '='; *w++ = i + 2 < n ? T[v & 63] : '=';
    }
    *w = 0; return o;
}
static char *projField(const char *pd, const char *key) {   /* project.jbs 의 "키 = 값" (없으면 NULL) */
    char *p = fmtdup("%s/project.jbs", pd); unsigned char *t = readAll(p, NULL); free(p); if (!t) return NULL;
    size_t kl = strlen(key); char *val = NULL;
    for (char *ln = strtok((char*)t, "\n"); ln; ln = strtok(NULL, "\n")) {
        while (*ln == ' ' || *ln == '\t') ln++;
        if (!strncmp(ln, key, kl) && (ln[kl] == ' ' || ln[kl] == '\t' || ln[kl] == '=')) { char *eq = strchr(ln, '='); if (eq) { eq++; while (*eq == ' ' || *eq == '\t') eq++; size_t L = strlen(eq); while (L && (eq[L-1] == '\r' || eq[L-1] == ' ' || eq[L-1] == '\t')) eq[--L] = 0; val = xdup(eq); } }
    }
    free(t); return val;
}
static const char *uiLang(void) {
    const char *e = getenv("JDH_LANG"); if (e && *e) return e;
#ifdef _WIN32
    LANGID id = GetUserDefaultUILanguage(); WORD pri = PRIMARYLANGID(id), sub = SUBLANGID(id);
    return pri == LANG_KOREAN ? "ko" : pri == LANG_JAPANESE ? "ja" : pri == LANG_CHINESE ? (sub == SUBLANG_CHINESE_SIMPLIFIED || sub == SUBLANG_CHINESE_SINGAPORE ? "zh-CN" : "zh-TW") : "en";
#else
    return "ko";
#endif
}
/* 게임 HTML 한 파일 (HTML 만들기 · APK 의 assets/index.html) — ram: 램 한도 ("auto" · MB · "0" = 무제한 · NULL = 틀 그대로) */
/* HTML · APK 의 엔진 (C 엔진 wasm · runtime/wasm) — 라이브러리 (.jbx · Use c · cpp) 가 없으면 미리 만든 SDK 의 wasm/jbw.wasm,
 *   있으면 EXE 처럼 엔진 소스 + 라이브러리 C + 표를 wasm32-wasi 로 같이 컴파일하고 wasm-opt --asyncify (runtime/wasm/build.sh 와 같은 설정)
 *   돌려줌: wasm 파일 경로 · 같은 라이브러리면 다시 컴파일하지 않음 (build/jdh/wasm/game.wasm.key) */
/* 폴더 안의 .c · .h 전부 (하위 폴더 포함) 의 이름 · 크기 · 수정 시각 → 해시 (엔진 캐시 열쇠) */
static unsigned srcTreeHash(const char *dir, int depth) {
    unsigned h = 2166136261u; DIR *d = opendir(dir); if (!d || depth > 4) { if (d) closedir(d); return h; }
    struct dirent *e; while ((e = readdir(d))) { const char *n = e->d_name; if (n[0] == '.') continue;
        char *p = fmtdup("%s/%s", dir, n); struct stat st;
        if (!stat(p, &st)) { unsigned x = 0;
            if (S_ISDIR(st.st_mode)) x = srcTreeHash(p, depth + 1);
            else if (endsWith(n, ".c") || endsWith(n, ".h") || endsWith(n, ".inc")) { char *k = fmtdup("%s %lld %lld", n, (long long)st.st_size, (long long)st.st_mtime); for (const char *c = k; *c; c++) x = (x ^ (unsigned char)*c) * 16777619u; free(k); }
            h += x * 2654435761u; }   /* 더하기 = 읽는 순서와 상관없음 */
        free(p); }
    closedir(d); return h;
}
static const char *WASM_SRC[] = { "lex", "parse", "cgen", "cfn_none", "check", "value", "builtins", "store", "page", "terra", "cave", "assets", "jpoly", "rec", "run", "main", "gfx", "peer", "locmitt", "clip", "alert", "comp", "pad", "textin", "video", "emu", "oje", "render", "audio", "py", "js", "vendor_impl", "wasm", "wasm_sdl", "wasm_net", NULL };
static char *wasmOptCmd(void) {
    const char *e = getenv("JDH_WASM_OPT"); if (e && *e) return xdup(e);
    char *h = homeDir();
    if (h) {
#ifdef _WIN32
        char *p = fmtdup("%s\\toolchain\\binaryen\\bin\\wasm-opt.exe", h);
#else
        char *p = fmtdup("%s/toolchain/binaryen/bin/wasm-opt", h);
#endif
        if (isFile(p)) { char *q = fmtdup("\"%s\"", p); free(p); return q; }
        free(p);
    }
    return xdup("wasm-opt");
}
/* wasm 의 디버그 정보 (.debug_* 사용자 정의 부분) 를 잘라 냄 — 이름 (name) 은 남김 · Windows 의 wasm-opt 는 zig libc 의 DWARF 5 를 읽다 멈춤 */
static void wasmStripDebug(const char *path) {
    size_t n; unsigned char *b = readAll(path, &n); if (!b || n < 8) { free(b); return; }
    unsigned char *o = xalloc(n); size_t on = 8, i = 8; memcpy(o, b, 8);
    #define LEB(v_, p_) do { uint32_t r_ = 0; int s_ = 0; unsigned char c_; do { if ((p_) >= n) goto bad; c_ = b[(p_)++]; r_ |= (uint32_t)(c_ & 0x7f) << s_; s_ += 7; } while (c_ & 0x80); (v_) = r_; } while (0)
    while (i < n) {
        size_t st = i; unsigned char sid = b[i++]; uint32_t len; LEB(len, i); size_t end = i + len; if (end > n) goto bad;
        if (sid == 0) { size_t k = i; uint32_t nl; LEB(nl, k); if (k + nl <= end && nl >= 6 && !memcmp(b + k, ".debug", 6)) { i = end; continue; } }
        memcpy(o + on, b + st, end - st); on += end - st; i = end;
    }
    #undef LEB
    writeAll(path, o, on);
bad:
    free(b); free(o);
}
static char *gameWasm(const char *pd) {
    char *sdk = sdkDir(); if (!sdk) die("jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
    int nj; char **jbx = jbxUsed(pd, &nj);
    for (int li = 0; li < nj; li++) { char *full = fmtdup("%s/%s", pd, jbx[li]); free(jbx[li]); jbx[li] = full; }
    { int ns; SrcLib *sl = srcLibs(pd, &ns, 0);   /* C · C++ 하위 언어 (C# 은 EXE 에서만 — srcLibs 가 거부) */
      for (int k = 0; k < ns; k++) { jbx = realloc(jbx, sizeof(char*) * (nj + 1)); jbx[nj++] = xdup(sl[k].jbx); } }
    char *cfn = NULL;   /* 컴파일러 1단계: 값 함수를 C 로 바꿔 엔진과 같이 (jdh build exe 와 같음 · --interp = 끔) */
    if (!CFN_OFF && nonJbMain(pd, NULL) == NULL) {
        cfn = cfnPrep(pd);
    }
    if (!nj && !cfn) {   /* 라이브러리 · 컴파일된 함수 없음: 미리 만든 엔진 */
        const char *e = getenv("JDH_WASM"); char *w = e && *e ? xdup(e) : fmtdup("%s/wasm/jbw.wasm", sdk);
        if (!isFile(w)) die("게임 엔진 (wasm) 이 없습니다: %s — JDH 를 다시 설치해 주세요", w);
        return w;
    }
    const char *rte = getenv("JDH_RUNTIME"); char *rt = rte && *rte ? xdup(rte) : fmtdup("%s/runtime", sdk), *rtsrc = fmtdup("%s/src", rt), *sdlw = fmtdup("%s/wasm/sdl", rt);
    if (!isDir(rtsrc) || !isDir(sdlw)) die("실행기 소스가 없습니다: %s — JDH 를 다시 설치해 주세요", isDir(rtsrc) ? sdlw : rtsrc);
    char *bd = fmtdup("%s/build/jdh/wasm", pd); mkdirs(bd);
    char *out = fmtdup("%s/game.wasm", bd), *kp = fmtdup("%s.key", out);
    char *key = fmtdup("jdh %s\nsdk %s\nwasm\n", JDH_VERSION, sdk);
    if (cfn) key = catf(key, "cfn %08x\n", cfnHash(cfn));
    for (int li = 0; li < nj; li++) { struct stat st; if (!stat(jbx[li], &st)) key = catf(key, "%s %lld %lld\n", jbx[li], (long long)st.st_size, (long long)st.st_mtime); }
    key = catf(key, "rt %08x\n", srcTreeHash(rtsrc, 0));   /* 실행기 소스가 바뀌면 다시 컴파일 (예전: 판 번호 · 라이브러리만 봐서 고친 엔진이 HTML 에 안 들어감) */
    { size_t kl = 0; unsigned char *kb = isFile(kp) && isFile(out) ? readAll(kp, &kl) : NULL;
      if (kb && kl == strlen(key) && !memcmp(kb, key, kl)) { free(kb); printf("  게임 엔진 (wasm): 라이브러리가 그대로라 다시 컴파일하지 않음\n"); return out; } free(kb); }
    char **objsrc; int *objlib, nobj; char *genp = genExtTable(bd, jbx, nj, &objsrc, &objlib, &nobj);
    char *zig = zigCmd(), *opt = wasmOptCmd(); const char *tg = "-target wasm32-wasi";
    printf("  게임 엔진 (wasm) 을 라이브러리와 같이 컴파일합니다 (처음에는 1분쯤 걸릴 수 있습니다)…\n");
    char *objs = xdup(""); int anyCpp = 0;
    for (int q = 0; q < nobj; q++) {
        int cpp = endsWith(objsrc[q], ".cpp"); anyCpp |= cpp;
        char *o = fmtdup("%s/x%d_%d.o", bd, objlib[q], q);
        char *cmd = fmtdup("%s %s %s -O2 -g0 -c -w%s -DJDH_IN_ENGINE -DJDH_LIB=x%d -I\"%s\" -o \"%s\" \"%s\"", zig, cpp ? "c++" : "cc", tg, cpp ? " -fno-exceptions" : "", objlib[q], sdk, o, objsrc[q]);
        if (run(cmd)) die("라이브러리의 C 구현을 컴파일하지 못했습니다: %s", objsrc[q]);
        objs = catf(objs, " \"%s\"", o); free(cmd); free(o);
    }
    if (cfn) printf("  컴파일된 값 함수를 같이 넣습니다 (%s)\n", cfn);
    for (int q = 0; WASM_SRC[q]; q++) {
        char *o = fmtdup("%s/rt_%s.o", bd, WASM_SRC[q]);
        char *sp = cfn && !strcmp(WASM_SRC[q], "cfn_none") ? xdup(cfn) : fmtdup("%s/%s.c", rtsrc, WASM_SRC[q]);
        char *cmd = fmtdup("%s cc %s -O2 -g0 -c -w -DJB_WASM -I\"%s\" -I\"%s/vendor\" -I\"%s\" -I\"%s\" -o \"%s\" \"%s\"", zig, tg, sdlw, rt, rtsrc, sdk, o, sp); free(sp);
        if (run(cmd)) die("게임 엔진 소스를 컴파일하지 못했습니다: %s.c", WASM_SRC[q]);
        objs = catf(objs, " \"%s\"", o); free(cmd); free(o);
    }
    { char *o = fmtdup("%s/ext_gen.o", bd), *cmd = fmtdup("%s cc %s -O2 -g0 -c -w -I\"%s\" -I\"%s\" -o \"%s\" \"%s\"", zig, tg, rtsrc, sdk, o, genp);
      if (run(cmd)) die("라이브러리 표를 컴파일하지 못했습니다"); objs = catf(objs, " \"%s\"", o); free(cmd); free(o); }
    char *raw = fmtdup("%s/game0.wasm", bd);
    char *cmd = fmtdup("%s %s %s -O2 -mexec-model=reactor -Wl,--export=__stack_pointer -o \"%s\"%s", zig, anyCpp ? "c++" : "cc", tg, raw, objs);
    if (run(cmd)) die("게임 엔진 (wasm) 을 링크하지 못했습니다");
    free(cmd); wasmStripDebug(raw);
    cmd = fmtdup("%s \"%s\" -O2 --enable-bulk-memory --enable-bulk-memory-opt --enable-sign-ext --enable-mutable-globals --enable-nontrapping-float-to-int --enable-multivalue --enable-reference-types --asyncify --pass-arg=asyncify-imports@jbw.yield --pass-arg=asyncify-ignore-indirect --pass-arg=asyncify-removelist@ev,evn,binNum,chkd,dco -o \"%s\"", opt, raw, out);
    if (run(cmd) || !isFile(out)) die("wasm-opt 를 돌리지 못했습니다 (%s) — JDH 를 다시 설치하거나 JDH_WASM_OPT 를 확인하십시오", opt);
    writeAll(kp, key, strlen(key));
    return out;
}
static Sb gameHtml(const char *pd, const char *lang, const char *ram, int *nfOut, int *netOut, int *grantOut) {
    char *sdk = sdkDir(); if (!sdk) die("jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
    /* Use python: 모듈 (Use 한 .py + import 하는 것) · lib/site/ 만 넣고 Pyodide (sdk/html/jbpy.js · 오프라인) 를 틀에 같이 */
    char *pyjs = NULL; size_t pyl = 0;
    if (codeUsesPython(pd)) {
        pyModules(pd, &PY_MODS); KEEP_PY = 1;
        const char *pe = getenv("JDH_PYODIDE_JS"); char *pp = pe && *pe ? xdup(pe) : fmtdup("%s/html/jbpy.js", sdk);
        pyjs = (char *)readAll(pp, &pyl);
        if (!pyjs) die("Use python — HTML · APK 용 파이썬 (Pyodide) 이 없습니다: %s — JDH 를 다시 설치해 주세요", pp);
        printf("  Use python — 모듈 %d 개 + Pyodide (파이썬 %.1f MB) 를 넣습니다 · C 확장 꾸러미는 EXE 에서만\n", PY_MODS.n, pyl / 1048576.0);
        for (int i = 0; i < PY_MODS.n; i++) printf("    · %s\n", PY_MODS.path[i]);
        free(pp);
    }
    if (!lang) lang = uiLang();
    const char *te = getenv("JDH_HTML_TEMPLATE");   /* 시험용: 틀 파일 */
    char *tp = te && *te ? xdup(te) : fmtdup("%s/html/game.html", sdk);   /* C 엔진 wasm 의 틀 (runtime/wasm/game.html) */
    if (!isFile(tp)) { free(tp); tp = fmtdup("%s/html/game-%s.html", sdk, lang); }   /* 예전 틀 (웹 엔진) */
    if (!isFile(tp)) { free(tp); tp = fmtdup("%s/html/game-ko.html", sdk); }
    size_t tl; unsigned char *tpl = readAll(tp, &tl);
    if (!tpl) die("HTML 틀이 없습니다: %s — JDH 를 다시 설치해 주세요", tp);
    int cw = strstr((char *)tpl, "/*__JBW_WASM__*/") != NULL;   /* C 엔진 틀: 라이브러리는 엔진에 같이 컴파일 (.jbx 를 파일로 넣지 않음 · EXE 와 같음) */
    /* 파일들 */
    PList pl = { NULL, 0 }; projScan(pd, "", &pl);
    Sb grant = {0}, net = {0}; int nj; char **jl = jbxUsed(pd, &nj);
    { int ns; SrcLib *sl = srcLibs(pd, &ns, 0);   /* C · C++ 하위 언어: 구운 것을 lib/<id>.jbx 자리로 (웹이 같은 스레드의 wasm 으로 돌림) */
      for (int k = 0; k < ns && !cw; k++) {
          unsigned char *raw; size_t rl; JV *j = jbxManifest(sl[k].jbx, &raw, &rl); (void)j;
          char *rel = fmtdup("lib/%s.jbx", sl[k].id), *dst = fmtdup("%s/build/jdh/src/%s.jbx", pd, sl[k].id); (void)dst;
          pl.path = realloc(pl.path, sizeof(char*) * (pl.n + 1)); pl.path[pl.n++] = rel;
          /* 내 코드라 파일 읽기 · 네트워크를 허락한 것으로 */
          if (grant.n) sbStr(&grant, ","); jsonStr(&grant, sl[k].id, strlen(sl[k].id));
          if (net.n) sbStr(&net, ","); jsonStr(&net, sl[k].id, strlen(sl[k].id));
          SRCMAP = realloc(SRCMAP, sizeof(char*) * 2 * (NSRCMAP + 1)); SRCMAP[2 * NSRCMAP] = xdup(rel); SRCMAP[2 * NSRCMAP + 1] = xdup(sl[k].jbx); NSRCMAP++;
      } }
    for (int q0 = 0; q0 < nj; q0++) {
        if (!cw) { pl.path = realloc(pl.path, sizeof(char*) * (pl.n + 1)); pl.path[pl.n++] = xdup(jl[q0]); }
        char *jp = fmtdup("%s/%s", pd, jl[q0]); unsigned char *raw; size_t rl; JV *j = jbxManifest(jp, &raw, &rl);
        const char *id = jgets(j, "id"); JV *pm = jget(j, "permissions");
        int gf = 0;   /* files.read · files.write 는 같은 파일 허락 (한 번만) */
        if (id && pm && pm->k == J_ARR) for (int q = 0; q < pm->n; q++) if (pm->items[q]->k == J_STR) {
            if (!gf && (!strcmp(pm->items[q]->str, "files.read") || !strcmp(pm->items[q]->str, "files.write"))) { gf = 1; if (grant.n) sbStr(&grant, ","); jsonStr(&grant, id, strlen(id)); }
            if (!strcmp(pm->items[q]->str, "network")) { if (net.n) sbStr(&net, ","); jsonStr(&net, id, strlen(id)); }
        }
        free(jp);
    }
    qsort(pl.path, pl.n, sizeof(char*), cmpStr);
    char *name = projField(pd, "name"), *mainf = projField(pd, "main");
    Sb js = {0}; sbStr(&js, "{\"name\":"); jsonStr(&js, name ? name : "", name ? strlen(name) : 0);
    sbStr(&js, ",\"main\":"); jsonStr(&js, mainf ? mainf : "main.jb", strlen(mainf ? mainf : "main.jb"));
    sbStr(&js, ",\"files\":{");
    int nf = 0;
    for (int i = 0; i < pl.n; i++) {
        if (endsWith(pl.path[i], ".bat") || endsWith(pl.path[i], ".sh") || endsWith(pl.path[i], ".html")) continue;   /* run.bat · run.sh · 만든 HTML 등은 넣지 않음 */
        if (cw && (endsWith(pl.path[i], ".jbx") || !strncmp(pl.path[i], "build/", 6))) continue;   /* C 엔진: 라이브러리는 엔진 안에 */
        char *fp = fmtdup("%s/%s", pd, pl.path[i]);
        for (int k = 0; k < NSRCMAP; k++) if (!strcmp(SRCMAP[2 * k], pl.path[i])) { free(fp); fp = xdup(SRCMAP[2 * k + 1]); }   /* C · C++ 하위 언어를 구운 것 */
        size_t len; unsigned char *b = readAll(fp, &len); free(fp);
        if (!b) continue;
        if (nf++) sbStr(&js, ",");
        jsonStr(&js, pl.path[i], strlen(pl.path[i])); sbStr(&js, ":");
        if (!binExt(pl.path[i]) && utf8Text(b, len)) {   /* 글자 파일 (줄 끝 \r\n → \n) */
            size_t o = 0; for (size_t q = 0; q < len; q++) if (!(b[q] == '\r' && q + 1 < len && b[q + 1] == '\n')) b[o++] = b[q];
            jsonStr(&js, (const char *)b, o);
        } else { char *e64 = b64(b, len); sbStr(&js, "\"data:"); sbStr(&js, mimeOf(pl.path[i])); sbStr(&js, ";base64,"); sbStr(&js, e64); sbStr(&js, "\""); free(e64); }
        free(b);
    }
    sbStr(&js, "}");
    if (grant.n) { sbStr(&js, ",\"extGrant\":["); sbStr(&js, grant.s); sbStr(&js, "]"); }
    if (net.n) { sbStr(&js, ",\"extNet\":["); sbStr(&js, net.s); sbStr(&js, "]"); }
    sbStr(&js, "}");
    /* 틀에 넣기 */
    const char *mk = "/*__JB_PROJECT__*/"; char *t = (char *)tpl; char *at = strstr(t, mk);
    if (!at) die("HTML 틀이 올바르지 않습니다 (%s) — JDH 를 다시 설치해 주세요", tp);
    Sb esc = {0}; const char *nm = name ? name : "Jawbreaker";
    for (const char *q = nm; *q; q++) { if (*q == '<') sbStr(&esc, "&lt;"); else if (*q == '>') sbStr(&esc, "&gt;"); else if (*q == '&') sbStr(&esc, "&amp;"); else if (*q == '"') sbStr(&esc, "&quot;"); else sbPut(&esc, q, 1); }
    Sb html = {0}; *at = 0; char *rest = at + strlen(mk);
    char *ti = strstr(t, "__JB_TITLE__");
    if (ti) { *ti = 0; sbStr(&html, t); sbStr(&html, esc.s ? esc.s : ""); sbStr(&html, ti + 12); } else sbStr(&html, t);
    sbStr(&html, js.s);
    /* 램 한도 (설정) — 틀은 JBMEM.set("auto"); */
    const char *rm = "JBMEM.set(\"auto\");"; char *ra = ram ? strstr(rest, rm) : NULL;
    if (ra) {
        int ok = !strcmp(ram, "auto"); for (const char *q = ram; *q && !ok; q++) if (!isdigit((unsigned char)*q)) break; else if (!q[1]) ok = 1;
        if (!ok) die("--ram 은 auto 또는 MB 수 (0 = 무제한) 입니다: %s", ram);
        *ra = 0; sbStr(&html, rest); sbStr(&html, "JBMEM.set("); sbStr(&html, strcmp(ram, "auto") ? ram : "\"auto\""); sbStr(&html, ");"); sbStr(&html, ra + strlen(rm));
    } else sbStr(&html, rest);
    if (cw) {   /* 엔진 (wasm) 을 base64 로 */
        char *wp = gameWasm(pd); size_t wl; unsigned char *wb = readAll(wp, &wl); if (!wb) die("게임 엔진 (wasm) 을 읽을 수 없습니다: %s", wp);
        char *w64 = b64(wb, wl); free(wb);
        char *at2 = strstr(html.s, "/*__JBW_WASM__*/");
        if (at2) { Sb h2 = {0}; *at2 = 0; sbStr(&h2, html.s); sbStr(&h2, w64); sbStr(&h2, at2 + strlen("/*__JBW_WASM__*/")); free(html.s); html = h2; }
        free(w64);
    }
    if (pyjs) {
        char *at3 = strstr(html.s, "/*__JB_PY__*/");
        if (!at3 || !cw) die("HTML 틀에 파이썬 자리가 없습니다 (%s) — JDH 를 다시 설치해 주세요", tp);
        Sb h3 = {0}; *at3 = 0; sbStr(&h3, html.s); sbPut(&h3, pyjs, pyl); sbStr(&h3, at3 + strlen("/*__JB_PY__*/")); free(html.s); html = h3; free(pyjs);
    }
    if (nfOut) *nfOut = nf;
    if (netOut) *netOut = net.n > 0;
    if (grantOut) *grantOut = grant.n > 0;
    {   /* 프로젝트 아이콘 (icon.png · Dev. 의 「프로젝트 아이콘」) → 파비콘 */
        size_t il; int ipng; char *ifrom = NULL; unsigned char *ib = projIcon(pd, 2, &il, &ipng, &ifrom); free(ifrom);   /* project.jbs 의 icon = … (PNG · ICO) · 없으면 icon.png */
        char *tc = ib ? strstr(html.s, "</title>") : NULL;
        if (tc) { char *e64 = b64(ib, il); Sb h4 = {0}; tc += 8; char keep = *tc; *tc = 0; sbStr(&h4, html.s); *tc = keep;
            sbStr(&h4, ipng ? "<link rel=\"icon\" type=\"image/png\" href=\"data:image/png;base64," : "<link rel=\"icon\" type=\"image/x-icon\" href=\"data:image/x-icon;base64,"); sbStr(&h4, e64); sbStr(&h4, "\">"); sbStr(&h4, tc); free(html.s); html = h4; free(e64); }
        free(ib);
    }
    free(tpl); free(js.s); free(esc.s); free(grant.s); free(net.s);
    return html;
}
static int cmdBuildHtml(const char *projArg, const char *outArg, const char *lang, const char *ram) {
    const char *pd = projDir(projArg); int nf, net, grant;
    Sb html = gameHtml(pd, lang, ram, &nf, &net, &grant);
    char *out = outArg ? xdup(outArg) : fmtdup("%s/%s.html", pd, projName(pd));
    writeAll(out, html.s, html.n);
    printf("✔ 만들었습니다: %s (%.1f MB · 파일 %d개%s)\n  브라우저로 열면 바로 실행됩니다\n", out, html.n / 1048576.0, nf, grant || net ? " · 라이브러리 권한은 선언한 대로" : "");
    return 0;
}
/* ---------- 업데이트 ----------
 *   새 버전은 GitHub 릴리스에: jdh-latest.txt (버전 · 목록의 SHA-256) · jdh-manifest.txt (파일 목록) · jdh-*.pack (파일을 이어 붙인 묶음)
 *   방식 (바뀐 파일을 미리 앎 · 0.8.6 부터): jdh-changes.txt 가 파일마다 "마지막으로 바뀐 버전" 과 지워진 파일을 알려 줌
 *     → 지금 버전보다 뒤에 바뀐 파일 · 없거나 크기가 다른 파일만 묶음에서 그 자리(Range)만 받음 (설치된 파일을 모두 검사하지 않음)
 *     → 받은 파일을 다시 SHA-256 으로 검사 → 모두 맞을 때만 한꺼번에 바꿈 (하나라도 틀리면 아무것도 바꾸지 않음 · 바꾸다 실패하면 되돌림)
 *   무결성 검사 (설치된 파일마다 크기 · SHA-256 대조): 같은 버전일 때 · --repair · jdh-changes.txt 가 없거나 맞지 않을 때.
 *   jdh-changes.txt:  "JDHUPDATE 1" · "version 0.8.6" · "manifest <크기> <sha256>" (jdh-latest.txt 와 같아야 함)
 *                     · "since <버전> <경로>" (지금 파일마다) · "gone <버전> <경로>" (지워진 파일)
 *     — CI 가 지난 릴리스의 목록 (jdh pack-update … --prev <폴더>) 과 SHA-256 을 비교해 만듦. 0.8.5 이하는 이 파일을 모르고 무결성 검사로 업데이트함.
 *   jdh-latest.txt:   "JDHUPDATE 1" · "version 0.6.0" · "manifest <크기> <sha256>"
 *   jdh-manifest.txt: "JDHUPDATE 1" · "version 0.6.0" · "file <묶음> <시작> <크기> <sha256> <경로>" …
 *   JDH_UPDATE_URL = 받는 곳을 바꿈 (http(s) 주소 또는 폴더 · 시험용) · JDH_NO_UPDATE=1 = 시작할 때 확인하지 않음
 */
#define JDH_UPDATE_BASE "https://github.com/yeongdukdaegae/JBH/releases"
#define UPD_GAP 65536   /* 받을 파일 사이가 이만큼 이하면 한 번에 이어 받음 */
/* SHA-256 */
typedef struct { uint32_t h[8]; uint64_t len; unsigned char buf[64]; size_t n; } Sha;
static const uint32_t SHA_K[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void shaBlock(Sha *s, const unsigned char *p) {
    uint32_t w[64], a[8];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) { uint32_t x = w[i - 15], y = w[i - 2]; w[i] = w[i - 16] + (ROR(x, 7) ^ ROR(x, 18) ^ (x >> 3)) + w[i - 7] + (ROR(y, 17) ^ ROR(y, 19) ^ (y >> 10)); }
    memcpy(a, s->h, sizeof a);
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = a[7] + (ROR(a[4], 6) ^ ROR(a[4], 11) ^ ROR(a[4], 25)) + ((a[4] & a[5]) ^ (~a[4] & a[6])) + SHA_K[i] + w[i];
        uint32_t t2 = (ROR(a[0], 2) ^ ROR(a[0], 13) ^ ROR(a[0], 22)) + ((a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]));
        a[7] = a[6]; a[6] = a[5]; a[5] = a[4]; a[4] = a[3] + t1; a[3] = a[2]; a[2] = a[1]; a[1] = a[0]; a[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) s->h[i] += a[i];
}
static void shaInit(Sha *s) {
    static const uint32_t H0[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
    memcpy(s->h, H0, sizeof H0); s->len = 0; s->n = 0;
}
static void shaAdd(Sha *s, const unsigned char *p, size_t n) {
    s->len += n;
    while (n) { size_t k = 64 - s->n; if (k > n) k = n; memcpy(s->buf + s->n, p, k); s->n += k; p += k; n -= k; if (s->n == 64) { shaBlock(s, s->buf); s->n = 0; } }
}
static void shaHex(Sha *s, char out[65]) {
    uint64_t bits = s->len * 8; unsigned char pad[72]; size_t k = (s->n < 56 ? 56 : 120) - s->n;
    memset(pad, 0, sizeof pad); pad[0] = 0x80;
    for (int i = 0; i < 8; i++) pad[k + i] = (unsigned char)(bits >> (56 - 8 * i));
    shaAdd(s, pad, k + 8);
    for (int i = 0; i < 8; i++) sprintf(out + i * 8, "%08x", s->h[i]);
}
static void shaMem(const unsigned char *p, size_t n, char out[65]) { Sha s; shaInit(&s); shaAdd(&s, p, n); shaHex(&s, out); }
static int shaFile(const char *path, char out[65], uint64_t *size) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    static unsigned char b[65536]; Sha s; shaInit(&s); size_t r; uint64_t t = 0;
    while ((r = fread(b, 1, sizeof b, f)) > 0) { shaAdd(&s, b, r); t += r; }
    int bad = ferror(f); fclose(f); if (bad) return 0;
    shaHex(&s, out); if (size) *size = t; return 1;
}
static uint64_t fileSize(const char *p) { struct stat st; return stat(p, &st) ? 0 : (uint64_t)st.st_size; }

/* 받기: url 의 [off, off + len) 을 sink 로 (len = 0 이면 전부) — http(s) 주소 (Windows) 또는 파일 경로 */
typedef int (*Sink)(void *ud, const unsigned char *b, size_t n);   /* 0 = 계속 */
static int isHttp(const char *u) { return !strncmp(u, "http://", 7) || !strncmp(u, "https://", 8); }
#ifdef _WIN32
#include <winhttp.h>
static int httpFetch(const char *url, uint64_t off, uint64_t len, int tmo, Sink sink, void *ud, char *err, size_t en) {
    wchar_t wurl[2048], host[256], path[1800], hdr[96]; int ok = 0; HINTERNET s = NULL, c = NULL, r = NULL;
    if (!MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, 2048)) { snprintf(err, en, "주소가 너무 깁니다"); return 0; }
    URL_COMPONENTS uc; memset(&uc, 0, sizeof uc); uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host; uc.dwHostNameLength = 256; uc.lpszUrlPath = path; uc.dwUrlPathLength = 1800;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) { snprintf(err, en, "주소를 읽을 수 없습니다: %s", url); return 0; }
    s = WinHttpOpen(L"jdh/" L"" JDH_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (s) { WinHttpSetTimeouts(s, tmo, tmo, tmo, tmo); c = WinHttpConnect(s, host, uc.nPort, 0); }
    if (c) r = WinHttpOpenRequest(c, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!r) { snprintf(err, en, "연결할 수 없습니다 (오류 %lu)", GetLastError()); goto done; }
    if (len) _snwprintf(hdr, 96, L"Range: bytes=%I64u-%I64u\r\n", (unsigned long long)off, (unsigned long long)(off + len - 1));
    if (!WinHttpSendRequest(r, len ? hdr : WINHTTP_NO_ADDITIONAL_HEADERS, len ? (DWORD)-1L : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(r, NULL)) {
        snprintf(err, en, "서버에 닿지 못했습니다 (오류 %lu)", GetLastError()); goto done;
    }
    DWORD st = 0, sz = sizeof st;
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st, &sz, WINHTTP_NO_HEADER_INDEX);
    if (st != 200 && st != 206) { snprintf(err, en, "서버가 %lu 을(를) 돌려주었습니다", st); goto done; }
    uint64_t skip = len && st == 200 ? off : 0, left = len;   /* 서버가 Range 를 무시하면 (200) 앞부분을 버림 */
    static unsigned char buf[65536];
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(r, buf, sizeof buf, &got)) { snprintf(err, en, "받다가 끊겼습니다 (오류 %lu)", GetLastError()); goto done; }
        if (!got) break;
        unsigned char *p = buf; size_t n = got;
        if (skip) { size_t k = skip < n ? (size_t)skip : n; p += k; n -= k; skip -= k; }
        if (len) { if (n > left) n = (size_t)left; left -= n; }
        if (n && sink(ud, p, n)) { snprintf(err, en, "받은 것을 쓰지 못했습니다"); goto done; }
        if (len && !left) break;
    }
    if (len && left) { snprintf(err, en, "받은 크기가 모자랍니다"); goto done; }
    ok = 1;
done:
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return ok;
}
#endif
static int fetch(const char *url, uint64_t off, uint64_t len, int tmo, Sink sink, void *ud, char *err, size_t en) {
    if (isHttp(url)) {
#ifdef _WIN32
        return httpFetch(url, off, len, tmo, sink, ud, err, en);
#else
        (void)tmo; snprintf(err, en, "인터넷에서 받는 것은 Windows 에서만 됩니다"); return 0;
#endif
    }
    FILE *f = fopen(url, "rb"); if (!f) { snprintf(err, en, "파일이 없습니다: %s", url); return 0; }
    if (off > 0x7fffffff || fseek(f, (long)off, SEEK_SET)) { fclose(f); snprintf(err, en, "읽을 위치가 잘못되었습니다"); return 0; }
    static unsigned char b[65536]; uint64_t left = len; int ok = 1;
    for (;;) {
        size_t want = sizeof b; if (len && left < want) want = (size_t)left;
        if (!want) break;
        size_t r = fread(b, 1, want, f); if (!r) break;
        if (sink(ud, b, r)) { snprintf(err, en, "받은 것을 쓰지 못했습니다"); ok = 0; break; }
        left -= len ? r : 0;
    }
    if (ok && len && left) { snprintf(err, en, "받은 크기가 모자랍니다"); ok = 0; }
    fclose(f); return ok;
}
typedef struct { unsigned char *b; size_t n, cap, max; } MemSink;
static int memSink(void *ud, const unsigned char *p, size_t n) {
    MemSink *m = ud; if (m->n + n > m->max) return 1;
    if (m->n + n + 1 > m->cap) { m->cap = (m->n + n + 1) * 2; m->b = realloc(m->b, m->cap); if (!m->b) return 1; }
    memcpy(m->b + m->n, p, n); m->n += n; m->b[m->n] = 0; return 0;
}
static char *updUrl(const char *ver, const char *name) {   /* ver = NULL: 가장 새 릴리스 */
    const char *o = getenv("JDH_UPDATE_URL");
    if (o && *o) return fmtdup("%s/%s", o, name);
    return ver ? fmtdup(JDH_UPDATE_BASE "/download/v%s/%s", ver, name) : fmtdup(JDH_UPDATE_BASE "/latest/download/%s", name);
}
/* 버전 비교 (a.b.c) */
/* 버전: 0.8.7 꼴 (숫자 · 점 · 4마디까지) + 끝에 소문자 하나 (0.8.7a = 0.8.7 다음의 고친 판) */
static int verOk(const char *v) {
    int dots = 0; if (!isdigit((unsigned char)*v)) return 0;
    for (const char *p = v; *p; p++) {
        if (*p == '.') { dots++; if (!isdigit((unsigned char)p[1])) return 0; }
        else if (*p >= 'a' && *p <= 'z') { if (p[1] || !isdigit((unsigned char)p[-1])) return 0; }
        else if (!isdigit((unsigned char)*p)) return 0;
    }
    return dots <= 3 && strlen(v) < 24;
}
static int verCmp(const char *a, const char *b) {
    for (int i = 0; i < 4; i++) {
        long x = strtol(a, (char **)&a, 10), y = strtol(b, (char **)&b, 10);
        if (x != y) return x < y ? -1 : 1;
        if (*a == '.') a++;
        if (*b == '.') b++;
    }
    char la = (*a >= 'a' && *a <= 'z') ? *a : 0, lb = (*b >= 'a' && *b <= 'z') ? *b : 0;   /* 없음 < a < b … */
    return la == lb ? 0 : la < lb ? -1 : 1;
}
/* 목록 */
typedef struct { char *path, *pack; uint64_t off, size; char sha[65]; int need; } UFile;
typedef struct { char ver[24]; UFile *f; int n; uint64_t msize; char msha[65]; } UMan;
static int shaOk(const char *s) { if (strlen(s) != 64) return 0; for (; *s; s++) if (!isxdigit((unsigned char)*s) || isupper((unsigned char)*s)) return 0; return 1; }
static int packNameOk(const char *s) { if (!*s || *s == '.' || strlen(s) > 64) return 0; for (; *s; s++) if (!(isalnum((unsigned char)*s) || *s == '.' || *s == '-' || *s == '_')) return 0; return 1; }
static int updPathOk(const char *p) {   /* 설치 폴더 안의 상대 경로만 */
    if (!okRelPath(p) || strchr(p, '\\') || strlen(p) > 400) return 0;
    for (const char *q = p; *q; q++) if ((unsigned char)*q < 32 || (*q == '/' && (q[1] == '/' || !q[1]))) return 0;
    return !endsWith(p, ".old-jdh") && strncmp(p, ".jdh-update/", 12) && strcmp(p, "jdh-manifest.txt");
}
/* 글을 읽어 목록으로 (틀리면 0) — latest 와 manifest 가 같은 꼴 */
static int manParse(char *text, UMan *m) {
    memset(m, 0, sizeof *m); int cap = 0, head = 0;
    for (char *ln = text; ln && *ln; ) {
        char *nl = strchr(ln, '\n'); if (nl) *nl = 0;
        size_t L = strlen(ln); if (L && ln[L - 1] == '\r') ln[--L] = 0;
        if (!head) { if (strcmp(ln, "JDHUPDATE 1")) return 0; head = 1; }
        else if (!strncmp(ln, "version ", 8)) { if (!verOk(ln + 8)) return 0; strcpy(m->ver, ln + 8); }
        else if (!strncmp(ln, "manifest ", 9)) { char sh[80]; unsigned long long sz; if (sscanf(ln + 9, "%llu %79s", &sz, sh) != 2 || !shaOk(sh)) return 0; m->msize = sz; strcpy(m->msha, sh); }
        else if (!strncmp(ln, "file ", 5)) {
            char pk[80], sh[80]; unsigned long long off, sz; int used = 0;
            if (sscanf(ln + 5, "%79s %llu %llu %79s %n", pk, &off, &sz, sh, &used) != 4 || !used) return 0;
            const char *path = ln + 5 + used;
            if (!packNameOk(pk) || !shaOk(sh) || !updPathOk(path) || off > 0x7fffffff || sz > 0x7fffffff) return 0;
            if (m->n == cap) { cap = cap ? cap * 2 : 256; m->f = realloc(m->f, sizeof(UFile) * cap); }
            UFile *f = &m->f[m->n++]; memset(f, 0, sizeof *f); f->path = xdup(path); f->pack = xdup(pk); f->off = off; f->size = sz; strcpy(f->sha, sh);
        } else if (L) return 0;
        ln = nl ? nl + 1 : NULL;
    }
    return head && m->ver[0];
}
/* jdh-changes.txt: since · gone (틀리면 0) */
typedef struct { char *path; char ver[24]; int gone; } UChg;
typedef struct { char ver[24]; uint64_t msize; char msha[65]; UChg *c; int n; } UChgs;
static int chgParse(char *text, UChgs *m) {
    memset(m, 0, sizeof *m); int cap = 0, head = 0;
    for (char *ln = text; ln && *ln; ) {
        char *nl = strchr(ln, '\n'); if (nl) *nl = 0;
        size_t L = strlen(ln); if (L && ln[L - 1] == '\r') ln[--L] = 0;
        if (!head) { if (strcmp(ln, "JDHUPDATE 1")) return 0; head = 1; }
        else if (!strncmp(ln, "version ", 8)) { if (!verOk(ln + 8)) return 0; strcpy(m->ver, ln + 8); }
        else if (!strncmp(ln, "manifest ", 9)) { char sh[80]; unsigned long long sz; if (sscanf(ln + 9, "%llu %79s", &sz, sh) != 2 || !shaOk(sh)) return 0; m->msize = sz; strcpy(m->msha, sh); }
        else if (!strncmp(ln, "since ", 6) || !strncmp(ln, "gone ", 5)) {
            int g = ln[0] == 'g'; char v[40]; int used = 0;
            if (sscanf(ln + (g ? 5 : 6), "%39s %n", v, &used) != 1 || !used || !verOk(v)) return 0;
            const char *path = ln + (g ? 5 : 6) + used; if (!updPathOk(path)) return 0;
            if (m->n == cap) { cap = cap ? cap * 2 : 256; m->c = realloc(m->c, sizeof(UChg) * cap); }
            UChg *c = &m->c[m->n++]; c->path = xdup(path); strcpy(c->ver, v); c->gone = g;
        } else if (L) return 0;
        ln = nl ? nl + 1 : NULL;
    }
    return head && m->ver[0] && m->msha[0];
}
static int cmpUChg(const void *a, const void *b) { const UChg *x = a, *y = b; int c = strcmp(x->path, y->path); return c ? c : x->gone - y->gone; }
static UChg *chgFind(UChgs *m, const char *path, int gone) { UChg k = { (char *)path, "", gone }; return m->n ? bsearch(&k, m->c, m->n, sizeof(UChg), cmpUChg) : NULL; }
static int cmpUPath(const void *a, const void *b) { return strcmp(((const UFile *)a)->path, ((const UFile *)b)->path); }
static int cmpUPack(const void *a, const void *b) {
    const UFile *x = a, *y = b; int c = strcmp(x->pack, y->pack);
    return c ? c : x->off < y->off ? -1 : x->off > y->off ? 1 : strcmp(x->path, y->path);
}
static int isLink(const char *p) {
#ifdef _WIN32
    DWORD a = GetFileAttributesA(p); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    struct stat st; return !lstat(p, &st) && S_ISLNK(st.st_mode);
#endif
}
static void unLink(const char *p) {
#ifdef _WIN32
    if (_rmdir(p)) remove(p);
#else
    remove(p);
#endif
}
static void rmTree(const char *dir) {
    DIR *d = opendir(dir); if (!d) return; struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char *p = fmtdup("%s/%s", dir, e->d_name);
        if (isLink(p)) unLink(p); else if (isDir(p)) rmTree(p); else remove(p);   /* 링크 (정션) 는 링크만 지움 — 가리키는 폴더는 그대로 */
        free(p);
    }
    closedir(d);
#ifdef _WIN32
    _rmdir(dir);
#else
    rmdir(dir);
#endif
}
/* 배포 폴더 → 업데이트 파일 (jdh-latest.txt · jdh-manifest.txt · jdh-core.pack · jdh-zig.pack) — CI 가 씀 */
static void walkAll(const char *root, const char *rel, PList *pl) {
    char *dir = *rel ? fmtdup("%s/%s", root, rel) : xdup(root); DIR *d = opendir(dir); if (!d) { free(dir); return; }
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char *r2 = *rel ? fmtdup("%s/%s", rel, e->d_name) : xdup(e->d_name), *f2 = fmtdup("%s/%s", root, r2);
        if (isDir(f2)) { walkAll(root, r2, pl); free(r2); }
        else if (isFile(f2)) { pl->path = realloc(pl->path, sizeof(char*) * (pl->n + 1)); pl->path[pl->n++] = r2; }
        else free(r2);
        free(f2);
    }
    closedir(d); free(dir);
}
/* ---------- APK 변환 (jdh build apk) — 웹 판 에디터의 JBX.apk 와 같은 결과 ----------
 *   WebView 실행기 (classes.dex · resources.arsc · 기본 아이콘 — SDK 의 apk/apk-tpl.json · editor/native/ 에 둔 것)
 *   + HTML 만들기와 같은 게임 파일 (assets/index.html) + 여기서 만든 AndroidManifest.xml (바이너리 XML)
 *   zip (모두 압축 없이 · 4 바이트 정렬) → APK 서명 v2 (RSA 2048 · SHA-256)
 *   서명 키: {"pkcs8": base64, "cert": base64, "made": ms} — 웹 판의 「키 내보내기」 파일과 같은 꼴 (서로 가져올 수 있음)
 *     기본 자리 = %APPDATA%\JDH\apk-key.json (그 밖: ~/.config/jdh/apk-key.json) · JDH_APK_KEY 로 바꿈 · 없으면 새로 만듦
 *   RSA: Windows 는 CNG (NCrypt) · 그 밖 (시험용) 은 openssl 명령 */
static unsigned char *unb64(const char *s, size_t *n) {
    size_t L = strlen(s); unsigned char *o = xalloc(L / 4 * 3 + 4); size_t k = 0; unsigned v = 0; int bits = 0;
    for (const char *p = s; *p; p++) {
        int c = *p >= 'A' && *p <= 'Z' ? *p - 'A' : *p >= 'a' && *p <= 'z' ? *p - 'a' + 26 : *p >= '0' && *p <= '9' ? *p - '0' + 52 : *p == '+' ? 62 : *p == '/' ? 63 : -1;
        if (c < 0) continue;
        v = v << 6 | (unsigned)c; bits += 6; if (bits >= 8) { bits -= 8; o[k++] = (unsigned char)(v >> bits); }
    }
    *n = k; return o;
}
static void sha256raw(const unsigned char *p, size_t n, unsigned char out[32]) {
    Sha s; shaInit(&s); shaAdd(&s, p, n); char hx[65]; shaHex(&s, hx);
    for (int i = 0; i < 32; i++) { unsigned v; sscanf(hx + 2 * i, "%2x", &v); out[i] = (unsigned char)v; }
}
/* ----- 바이너리 XML (AndroidManifest.xml) ----- */
typedef struct { const char *name; uint32_t id; int ns; int type; const char *s; uint32_t v; } AxAttr;   /* type: 3 문자열 · 0x10 정수 · 0x11 16진 · 0x12 참거짓 · 1 참조 */
typedef struct AxEl { const char *name; AxAttr at[8]; int nat; struct AxEl *kid[6]; int nkid; } AxEl;
static const char *AX_NS = "http://schemas.android.com/apk/res/android";
static char *AXS[64]; static int AXN;
static int axS(const char *s) { for (int i = 0; i < AXN; i++) if (!strcmp(AXS[i], s)) return i; if (AXN >= 64) die("axml: 문자열이 너무 많습니다"); AXS[AXN] = xdup(s); return AXN++; }
static uint32_t AXR[32]; static int AXRN;
static void axWalkRes(AxEl *e) {
    for (int i = 0; i < e->nat; i++) if (e->at[i].id) {
        int have = 0; for (int q = 0; q < AXN; q++) if (!strcmp(AXS[q], e->at[i].name)) have = 1;
        if (!have) { AXS[AXN] = xdup(e->at[i].name); AXR[AXRN++] = e->at[i].id; AXN++; }
    }
    for (int k = 0; k < e->nkid; k++) axWalkRes(e->kid[k]);
}
static void axWalkStr(AxEl *e) { axS(e->name); for (int i = 0; i < e->nat; i++) { axS(e->at[i].name); if (e->at[i].type == 3) axS(e->at[i].s); } for (int k = 0; k < e->nkid; k++) axWalkStr(e->kid[k]); }
static int AXLINE;
static void axNode(Bb *o, int type, uint32_t size) { bbU16(o, (unsigned)type); bbU16(o, 16); bbU32(o, size); bbU32(o, (uint32_t)AXLINE++); bbU32(o, 0xFFFFFFFFu); }
static int axAtCmp(const void *a, const void *b) { uint32_t x = ((const AxAttr *)a)->id ? ((const AxAttr *)a)->id : 0x7fffffff, y = ((const AxAttr *)b)->id ? ((const AxAttr *)b)->id : 0x7fffffff; return x < y ? -1 : x > y; }
static void axElem(Bb *o, AxEl *e) {
    qsort(e->at, (size_t)e->nat, sizeof(AxAttr), axAtCmp);
    axNode(o, 0x0102, 36 + 20 * (uint32_t)e->nat);
    bbU32(o, 0xFFFFFFFFu); bbU32(o, (uint32_t)axS(e->name)); bbU16(o, 20); bbU16(o, 20); bbU16(o, (unsigned)e->nat); bbU16(o, 0); bbU16(o, 0); bbU16(o, 0);
    for (int i = 0; i < e->nat; i++) {
        AxAttr *a = &e->at[i];
        bbU32(o, a->ns ? (uint32_t)axS(AX_NS) : 0xFFFFFFFFu); bbU32(o, (uint32_t)axS(a->name)); bbU32(o, a->type == 3 ? (uint32_t)axS(a->s) : 0xFFFFFFFFu);
        bbU16(o, 8); bbU8(o, 0); bbU8(o, (unsigned)a->type);
        bbU32(o, a->type == 3 ? (uint32_t)axS(a->s) : a->v);
    }
    for (int k = 0; k < e->nkid; k++) axElem(o, e->kid[k]);
    axNode(o, 0x0103, 24); bbU32(o, 0xFFFFFFFFu); bbU32(o, (uint32_t)axS(e->name));
}
static int resCmp(const void *a, const void *b) { uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return x < y ? -1 : x > y; }
static Bb axml(AxEl *root) {
    AXN = 0; AXRN = 0; AXLINE = 1;
    /* 리소스 id 가 있는 속성 이름을 문자열 풀 맨 앞에 (리소스 맵과 같은 순서 · id 순) */
    axWalkRes(root);
    { int n = AXRN; for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (AXR[j] < AXR[i]) { uint32_t t = AXR[i]; AXR[i] = AXR[j]; AXR[j] = t; char *ts = AXS[i]; AXS[i] = AXS[j]; AXS[j] = ts; } }
    (void)resCmp;
    axS("android"); axS(AX_NS); axWalkStr(root);
    /* 문자열 풀 (UTF-16 · ASCII 만 씀 — 앱 이름은 UTF-8 → UTF-16) */
    Bb data = {0}; uint32_t offs[64];
    for (int i = 0; i < AXN; i++) {
        offs[i] = (uint32_t)data.n;
        /* UTF-8 → UTF-16 */
        uint16_t w[512]; int wn = 0; const unsigned char *p = (const unsigned char *)AXS[i];
        while (*p && wn < 500) {
            unsigned c = *p++;
            if (c >= 0xF0) { c = (c & 7) << 18; c |= (*p++ & 63) << 12; c |= (*p++ & 63) << 6; c |= (*p++ & 63); c -= 0x10000; w[wn++] = (uint16_t)(0xD800 + (c >> 10)); w[wn++] = (uint16_t)(0xDC00 + (c & 1023)); continue; }
            if (c >= 0xE0) { c = (c & 15) << 12; c |= (*p++ & 63) << 6; c |= (*p++ & 63); }
            else if (c >= 0xC0) { c = (c & 31) << 6; c |= (*p++ & 63); }
            w[wn++] = (uint16_t)c;
        }
        bbU16(&data, (unsigned)wn); for (int q = 0; q < wn; q++) bbU16(&data, w[q]); bbU16(&data, 0);
    }
    while (data.n % 4) bbU8(&data, 0);
    Bb pool = {0}; uint32_t hdr = 28, poolSize = hdr + 4 * (uint32_t)AXN + (uint32_t)data.n;
    bbU16(&pool, 1); bbU16(&pool, hdr); bbU32(&pool, poolSize); bbU32(&pool, (uint32_t)AXN); bbU32(&pool, 0); bbU32(&pool, 0); bbU32(&pool, hdr + 4 * (uint32_t)AXN); bbU32(&pool, 0);
    for (int i = 0; i < AXN; i++) bbU32(&pool, offs[i]);
    bbBb(&pool, &data);
    Bb rm = {0}; bbU16(&rm, 0x0180); bbU16(&rm, 8); bbU32(&rm, 8 + 4 * (uint32_t)AXRN); for (int i = 0; i < AXRN; i++) bbU32(&rm, AXR[i]);
    Bb body = {0}; bbBb(&body, &pool); bbBb(&body, &rm);
    int nsA = axS("android"), nsU = axS(AX_NS);
    axNode(&body, 0x0100, 24); bbU32(&body, (uint32_t)nsA); bbU32(&body, (uint32_t)nsU);
    axElem(&body, root);
    axNode(&body, 0x0101, 24); bbU32(&body, (uint32_t)nsA); bbU32(&body, (uint32_t)nsU);
    if ((uint32_t)AXN * 4 + hdr + data.n != poolSize) die("axml: 문자열 풀이 바뀌었습니다");   /* 쓰는 중에 새 문자열이 생기면 안 됨 */
    Bb out = {0}; bbU16(&out, 3); bbU16(&out, 8); bbU32(&out, 8 + (uint32_t)body.n); bbBb(&out, &body);
    free(data.b); free(pool.b); free(rm.b); free(body.b);
    return out;
}
/* 코드 (.jb · .jbl) 가 zer.connect 를 쓰는지 — 별칭.connect( 꼴을 찾음 (주석까지 보므로 넉넉하게) · 웹 판 apkNet 과 같음 */
static int codeConnects(const char *pd) {
    PList pl = { NULL, 0 }; projScan(pd, "", &pl); int r = 0;
    for (int i = 0; i < pl.n && !r; i++) {
        if (!endsWith(pl.path[i], ".jb") && !endsWith(pl.path[i], ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, pl.path[i]); char *t = (char *)readAll(fp, NULL); free(fp); if (!t) continue;
        for (char *q = t; (q = strstr(q, ".connect")); q += 8) {
            char *e = q + 8; while (*e == ' ' || *e == '\t') e++;
            if (*e == '(' && q > t && (isalnum((unsigned char)q[-1]) || q[-1] == '_' || (unsigned char)q[-1] >= 0x80)) { r = 1; break; }
        }
        free(t);
    }
    return r;
}
static int codeUsesWord(const char *pd, const char *w);
/* 코드 (.jb · .jbl) 가 Use Locmitt 을 쓰는지 — EXE 는 그때만 WebRTC (libdatachannel) 를 붙임 · APK 는 INTERNET 권한 */
static int codeUsesLocmitt(const char *pd) { return codeUsesWord(pd, "Locmitt"); }
/* Use python (안쪽 · "파일.py") — EXE 만 (실행기 안의 CPython) */
static void projScanAll(const char *pd, PList *pl) { int k = KEEP_SRV; KEEP_SRV = 1; projScan(pd, "", pl); KEEP_SRV = k; }   /* 서버 쪽으로 빼는 .py 도 (흐름 찾기용) */
/* 파이썬 파일 흐름: JawHelper 를 import 하는 .py · jaw.setup / sendto("….py") · 시작 파일 (project.jbs 의 main) 이 .py */
static int flowFile(const char *pd, const char *rel);
static int pyFlowFile(const char *pd, const char *rel) { return endsWith(rel, ".py") && flowFile(pd, rel); }
static int jsFlowFile(const char *pd, const char *rel) { return (endsWith(rel, ".js") || endsWith(rel, ".mjs")) && flowFile(pd, rel); }
static int flowFile(const char *pd, const char *rel) {
    if (!strncmp(rel, "lib/site/", 9) || !strncmp(rel, "build/", 6)) return 0;
    char *fp = fmtdup("%s/%s", pd, rel); char *t = (char *)readAll(fp, NULL); free(fp); int r = t && strstr(t, "JawHelper"); free(t);
    if (r) return 1;
    PList pl = { NULL, 0 }; projScanAll(pd, &pl);
    for (int i = 0; i < pl.n && !r; i++) {
        const char *fn = pl.path[i];
        if (!endsWith(fn, ".jb") && !endsWith(fn, ".jbs") && !endsWith(fn, ".py") && !endsWith(fn, ".js") && !endsWith(fn, ".mjs") && !endsWith(fn, ".c") && !endsWith(fn, ".cpp")) continue;
        char *f2 = fmtdup("%s/%s", pd, fn); char *t2 = (char *)readAll(f2, NULL); free(f2); if (!t2) continue;
        for (char *q = t2; !r && (q = strstr(q, rel)); q++) {
            char *ls = q; while (ls > t2 && ls[-1] != '\n') ls--;
            static const char *K[] = {"setup(", "sendto(", "setUpJaw(", "sendJaw(", NULL};
            for (int k = 0; K[k] && !r; k++) { char *h = strstr(ls, K[k]); if (h && h < q) r = 1; }
            if (endsWith(fn, ".jbs") && !strncmp(ls, "main", 4)) r = 1;
        }
        free(t2);
    }
    for (int i = 0; i < pl.n; i++) free(pl.path[i]);
    free(pl.path); return r;
}
static char *pyNdup(const char *s, size_t n); static void pyAdd(PList *l, const char *rel); static char *pyDirOf(const char *rel);
/* JS 하위 언어를 쓰는지 (Use js · 흐름 .js) · 넣을 .js (Use js 한 것 · 흐름 · 그 파일들의 import / require 를 따라감) */
static int codeUsesJs(const char *pd) {
    if (codeUsesWord(pd, "js")) return 1;
    PList pl = { NULL, 0 }; projScanAll(pd, &pl); int r = 0;
    for (int i = 0; i < pl.n && !r; i++) r = jsFlowFile(pd, pl.path[i]);
    for (int i = 0; i < pl.n; i++) free(pl.path[i]);
    free(pl.path); return r;
}
static void jsAddPath(const char *pd, const char *from, const char *spec, PList *out) {
    if (!strcmp(spec, "JawHelper")) return;
    char *rel; if (!strncmp(spec, "./", 2) || !strncmp(spec, "../", 3)) { char *d = pyDirOf(from); rel = *d ? fmtdup("%s/%s", d, spec) : xdup(spec); free(d); } else rel = xdup(spec);
    /* ./ · ../ 풀기 */
    char *o = xalloc(strlen(rel) + 1); o[0] = 0;
    for (char *tok = strtok(rel, "/"); tok; tok = strtok(NULL, "/")) {
        if (!strcmp(tok, ".")) continue;
        if (!strcmp(tok, "..")) { char *sl = strrchr(o, '/'); if (sl) *sl = 0; else o[0] = 0; continue; }
        if (*o) strcat(o, "/"); strcat(o, tok);
    }
    free(rel);
    char *f = fmtdup("%s/%s", pd, o);
    if (!isFile(f)) { free(f); char *w = fmtdup("%s.js", o); free(o); o = w; f = fmtdup("%s/%s", pd, o); }
    if (isFile(f) && okRelPath(o)) pyAdd(out, o);
    free(f); free(o);
}
static void jsModules(const char *pd, PList *out) {
    PList pl = { NULL, 0 }; projScanAll(pd, &pl);
    for (int i = 0; i < pl.n; i++) {
        const char *fn = pl.path[i];
        if (jsFlowFile(pd, fn)) pyAdd(out, fn);
        if (!endsWith(fn, ".jb") && !endsWith(fn, ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, fn); char *t = (char *)readAll(fp, NULL); free(fp); if (!t) continue;
        for (char *q = t; (q = strstr(q, "Use")); q += 3) {   /* Use js "경로" */
            char *e = q + 3; if (*e != ' ' && *e != '\t') continue; while (*e == ' ' || *e == '\t') e++;
            if (strncmp(e, "js", 2) || (e[2] != ' ' && e[2] != '\t')) continue; e += 2; while (*e == ' ' || *e == '\t') e++;
            if (*e != '"') continue; char *s0 = ++e; while (*e && *e != '"' && *e != '\n') e++; if (*e != '"') continue;
            char *rel = pyNdup(s0, e - s0); char *r = rel; while (r[0] == '.' && r[1] == '/') r += 2; jsAddPath(pd, "", r, out); free(rel);
        }
        free(t);
    }
    for (int i = 0; i < out->n; i++) {   /* import … from "x" · import "x" · require("x") — 넓이 먼저 */
        char *fp = fmtdup("%s/%s", pd, out->path[i]); char *t = (char *)readAll(fp, NULL); free(fp); if (!t) continue;
        char *from = xdup(out->path[i]);
        for (char *q = t; *q; q++) {
            int hit = (!strncmp(q, "from", 4) && !isalnum((unsigned char)q[4])) || (!strncmp(q, "import", 6) && !isalnum((unsigned char)q[6])) || !strncmp(q, "require(", 8);
            if (!hit || (q > t && (isalnum((unsigned char)q[-1]) || q[-1] == '_' || q[-1] == '.'))) continue;
            char *e = q + (q[0] == 'f' ? 4 : q[0] == 'i' ? 6 : 8); while (*e == ' ' || *e == '\t' || *e == '(') e++;
            if (*e != '"' && *e != '\'') continue; char c = *e++; char *s0 = e; while (*e && *e != c && *e != '\n') e++; if (*e != c) continue;
            char *spec = pyNdup(s0, e - s0); jsAddPath(pd, from, spec, out); free(spec);
        }
        free(from); free(t);
    }
    for (int i = 0; i < pl.n; i++) free(pl.path[i]);
    free(pl.path);
}
static int codeUsesPython(const char *pd) {
    if (codeUsesWord(pd, "python")) return 1;
    PList pl = { NULL, 0 }; projScanAll(pd, &pl); int r = 0;
    for (int i = 0; i < pl.n && !r; i++) r = pyFlowFile(pd, pl.path[i]);
    for (int i = 0; i < pl.n; i++) free(pl.path[i]);
    free(pl.path); return r;
}
/* Use python 모듈 그래프: .jb · .jbl 의 Use python "경로" → 그 .py 들의 import / from … import (상대 . 포함) 를 따라감
   찾는 곳 = 실행기와 같음 (가져오는 파일의 폴더 · Use 한 파일들의 폴더 · 프로젝트 맨 위 · lib/) · 꾸러미는 __init__.py 도
   importlib · __import__ 처럼 실행 때 정해지는 이름은 못 봄 */
static char *pyNdup(const char *s, size_t n) { char *r = malloc(n + 1); memcpy(r, s, n); r[n] = 0; return r; }
static void pyAdd(PList *l, const char *rel) {
    for (int i = 0; i < l->n; i++) if (!strcmp(l->path[i], rel)) return;
    l->path = realloc(l->path, sizeof(char*) * (l->n + 1)); l->path[l->n++] = xdup(rel);
}
static char *pyDirOf(const char *rel) { const char *s = strrchr(rel, '/'); return s ? pyNdup(rel, s - rel) : xdup(""); }
static char *pyJoin(const char *a, const char *b) { return *a ? fmtdup("%s/%s", a, b) : xdup(b); }
/* 폴더 dir 아래 점 이름 name (a.b) 을 찾아 넣음 · 찾으면 1 */
static int pyTry(const char *pd, const char *dir, const char *name, PList *out) {
    char *nm = xdup(name); for (char *q = nm; *q; q++) if (*q == '.') *q = '/';
    char *base = pyJoin(dir, nm), *c1 = fmtdup("%s.py", base), *c2 = fmtdup("%s/__init__.py", base); int ok = 0;
    char *f1 = fmtdup("%s/%s", pd, c1), *f2 = fmtdup("%s/%s", pd, c2);
    if (isFile(f1)) { pyAdd(out, c1); ok = 1; } else if (isFile(f2)) { pyAdd(out, c2); ok = 1; }
    if (ok) {   /* 위 꾸러미들의 __init__.py */
        for (char *q = strchr(nm, '/'); q; q = strchr(q + 1, '/')) {
            *q = 0; char *ip = pyJoin(dir, nm), *ii = fmtdup("%s/__init__.py", ip), *fi = fmtdup("%s/%s", pd, ii);
            if (isFile(fi)) pyAdd(out, ii);
            free(ip); free(ii); free(fi); *q = '/';
        }
    }
    free(nm); free(base); free(c1); free(c2); free(f1); free(f2); return ok;
}
static void pyResolve(const char *pd, const char *from, int dots, const char *name, PList *roots, PList *out) {
    char *d = pyDirOf(from);
    if (dots) {   /* 상대: 점 1 개 = 같은 폴더 · 하나 늘 때마다 위로 */
        for (int k = 1; k < dots; k++) { char *u = pyDirOf(d); free(d); d = u; }
        if (*name) pyTry(pd, d, name, out);
        else { char *ii = pyJoin(d, "__init__.py"), *fi = fmtdup("%s/%s", pd, ii); if (isFile(fi)) pyAdd(out, ii); free(ii); free(fi); }
    } else {
        if (!pyTry(pd, d, name, out)) for (int r = 0; r < roots->n; r++) if (pyTry(pd, roots->path[r], name, out)) break;
    }
    free(d);
}
static void pyModules(const char *pd, PList *out) {
    PList pl = { NULL, 0 }, roots = { NULL, 0 }; projScan(pd, "", &pl);
    for (int i = 0; i < pl.n; i++) {   /* Use python "경로" */
        if (!endsWith(pl.path[i], ".jb") && !endsWith(pl.path[i], ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, pl.path[i]); char *t = (char *)readAll(fp, NULL); free(fp); if (!t) continue;
        for (char *q = t; (q = strstr(q, "Use")); q += 3) {
            char *e = q + 3; if (*e != ' ' && *e != '\t') continue;
            char *ls = q; while (ls > t && ls[-1] != '\n') ls--; char *cm = strstr(ls, "//"); if (cm && cm < q) continue;
            while (*e == ' ' || *e == '\t') e++; if (strncmp(e, "python", 6)) continue; e += 6;
            while (*e == ' ' || *e == '\t') e++; if (*e != '"') continue;
            char *s = ++e; while (*e && *e != '"' && *e != '\n') e++; if (*e != '"') continue;
            char *rel = pyNdup(s, e - s); char *r = rel; while (r[0] == '.' && r[1] == '/') r += 2;
            char *f = fmtdup("%s/%s", pd, r); if (isFile(f) && endsWith(r, ".py")) { pyAdd(out, r); char *dd = pyDirOf(r); pyAdd(&roots, dd); free(dd); }
            free(f); free(rel);
        }
        free(t);
    }
    PList fl = { NULL, 0 }; projScanAll(pd, &fl);
    for (int i = 0; i < fl.n; i++) if (pyFlowFile(pd, fl.path[i])) { pyAdd(out, fl.path[i]); char *dd = pyDirOf(fl.path[i]); pyAdd(&roots, dd); free(dd); }   /* 흐름으로 실행하는 .py */
    pyAdd(&roots, ""); pyAdd(&roots, "lib");
    for (int i = 0; i < out->n; i++) {   /* 넓이 먼저: out 이 늘어나는 동안 계속 */
        char *fp = fmtdup("%s/%s", pd, out->path[i]); char *t = (char *)readAll(fp, NULL); free(fp); if (!t) continue;
        char *from = xdup(out->path[i]);
        for (char *ln = t; ln && *ln; ) {
            char *nl = strchr(ln, '\n'); if (nl) *nl = 0;
            char *p = ln; while (*p == ' ' || *p == '\t') p++;
            char *h = strchr(p, '#'); if (h) *h = 0;
            if (!strncmp(p, "import ", 7) || !strncmp(p, "import\t", 7)) {
                for (char *it = strtok(p + 7, ","); it; it = strtok(NULL, ",")) {
                    while (*it == ' ' || *it == '\t' || *it == '(') it++;
                    char nm[256]; int k = 0; while (k < 255 && (isalnum((unsigned char)it[k]) || it[k] == '_' || it[k] == '.' || (unsigned char)it[k] >= 0x80)) { nm[k] = it[k]; k++; } nm[k] = 0;
                    if (k) pyResolve(pd, from, 0, nm, &roots, out);
                }
            } else if (!strncmp(p, "from ", 5) || !strncmp(p, "from\t", 5)) {
                char *m = p + 5; while (*m == ' ' || *m == '\t') m++;
                int dots = 0; while (*m == '.') { dots++; m++; }
                char nm[256]; int k = 0; while (k < 255 && (isalnum((unsigned char)m[k]) || m[k] == '_' || m[k] == '.' || (unsigned char)m[k] >= 0x80)) { nm[k] = m[k]; k++; } nm[k] = 0;
                pyResolve(pd, from, dots, nm, &roots, out);
                char *im = strstr(m + k, "import");
                if (im) for (char *it = strtok(im + 6, ",()"); it; it = strtok(NULL, ",()")) {   /* from 꾸러미 import 하위모듈 */
                    while (*it == ' ' || *it == '\t') it++;
                    char sub[256]; int j = 0; while (j < 255 && (isalnum((unsigned char)it[j]) || it[j] == '_' || (unsigned char)it[j] >= 0x80)) { sub[j] = it[j]; j++; } sub[j] = 0;
                    if (!j) continue;
                    char *full = *nm ? fmtdup("%s.%s", nm, sub) : xdup(sub);
                    if (dots) pyResolve(pd, from, dots, full, &roots, out);
                    else { char *dd = pyDirOf(from); int ok = 0; for (int r = -1; r < roots.n && !ok; r++) ok = pyTry(pd, r < 0 ? dd : roots.path[r], full, out); free(dd); }
                    free(full);
                }
            }
            ln = nl ? nl + 1 : NULL;
        }
        free(from); free(t);
    }
    for (int i = 0; i < pl.n; i++) free(pl.path[i]); free(pl.path);
    for (int i = 0; i < roots.n; i++) free(roots.path[i]); free(roots.path);
}
static int codeUsesWord(const char *pd, const char *w) {
    size_t wl = strlen(w);
    PList pl = { NULL, 0 }; projScan(pd, "", &pl); int r = 0;
    for (int i = 0; i < pl.n && !r; i++) {
        if (!endsWith(pl.path[i], ".jb") && !endsWith(pl.path[i], ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, pl.path[i]); char *t = (char *)readAll(fp, NULL); free(fp); if (!t) continue;
        for (char *q = t; !r && (q = strstr(q, "Use")); q += 3) {
            char *e = q + 3; if (*e != ' ' && *e != '\t') continue;
            char *ls = q; while (ls > t && ls[-1] != '\n') ls--; char *cm = strstr(ls, "//"); if (cm && cm < q) continue;   /* // 주석 안 */
            while (*e == ' ' || *e == '\t') e++; if (!strncmp(e, w, wl) && (e[wl] == ' ' || e[wl] == '\t' || e[wl] == '"')) r = 1;
        }
        free(t);
    }
    return r;
}
#define AA(n_, id_, t_, s_, v_) (AxAttr){ n_, id_, 1, t_, s_, v_ }
static int codeAlerts(const char *pd) {   /* .setAlert( 를 쓰는지 — 알림 권한 · 받는 쪽 (Alert) 을 manifest 에 */
    PList pl = { NULL, 0 }; projScan(pd, "", &pl); int r = 0;
    for (int i = 0; i < pl.n; i++) {
        if (!r && (endsWith(pl.path[i], ".jb") || endsWith(pl.path[i], ".jbl"))) { char *fp = fmtdup("%s/%s", pd, pl.path[i]); char *t = (char *)readAll(fp, NULL); free(fp); if (t && strstr(t, ".setAlert")) r = 1; free(t); }
        free(pl.path[i]);
    }
    free(pl.path); return r;
}
static AxEl *apkManifest(const char *pkg, uint32_t vcode, const char *vname, const char *label, int orient, int net, int alert, int editor) {
    static AxEl man, sdk, perm, app, act, filt, action, cat, pn, pb, rcv, rf, ra;
    memset(&pn, 0, sizeof pn); memset(&pb, 0, sizeof pb); memset(&rcv, 0, sizeof rcv); memset(&rf, 0, sizeof rf); memset(&ra, 0, sizeof ra);
    memset(&man, 0, sizeof man); memset(&sdk, 0, sizeof sdk); memset(&perm, 0, sizeof perm); memset(&app, 0, sizeof app);
    memset(&act, 0, sizeof act); memset(&filt, 0, sizeof filt); memset(&action, 0, sizeof action); memset(&cat, 0, sizeof cat);
    man.name = "manifest"; man.at[0] = AA("versionCode", 0x0101021b, 0x10, NULL, vcode); man.at[1] = AA("versionName", 0x0101021c, 3, vname, 0);
    man.at[2] = (AxAttr){ "package", 0, 0, 3, pkg, 0 }; man.nat = 3;
    sdk.name = "uses-sdk"; sdk.at[0] = AA("minSdkVersion", 0x0101020c, 0x10, NULL, 24); sdk.at[1] = AA("targetSdkVersion", 0x01010270, 0x10, NULL, 36); sdk.nat = 2;
    man.kid[man.nkid++] = &sdk;
    if (net) { perm.name = "uses-permission"; perm.at[0] = AA("name", 0x01010003, 3, "android.permission.INTERNET", 0); perm.nat = 1; man.kid[man.nkid++] = &perm; }
    if (alert) {   /* 알림 (Android 13+) · 휴대폰을 다시 켠 뒤 예약 되살리기 */
        pn.name = pb.name = "uses-permission"; pn.nat = pb.nat = 1; man.kid[man.nkid++] = &pn; man.kid[man.nkid++] = &pb;
        pn.at[0] = AA("name", 0x01010003, 3, "android.permission.POST_NOTIFICATIONS", 0); pb.at[0] = AA("name", 0x01010003, 3, "android.permission.RECEIVE_BOOT_COMPLETED", 0);
        rcv.name = "receiver"; rcv.at[0] = AA("name", 0x01010003, 3, "com.jawbreaker.app.Alert", 0); rcv.at[1] = AA("exported", 0x01010010, 0x12, NULL, 0); rcv.nat = 2;
        rf.name = "intent-filter"; rcv.kid[rcv.nkid++] = &rf; ra.name = "action"; ra.at[0] = AA("name", 0x01010003, 3, "android.intent.action.BOOT_COMPLETED", 0); ra.nat = 1; rf.kid[rf.nkid++] = &ra;
    }
    app.name = "application"; app.at[0] = AA("label", 0x01010001, 3, label, 0); app.at[1] = AA("icon", 0x01010002, 1, NULL, 0x7f010000);
    app.at[2] = AA("hardwareAccelerated", 0x010102d3, 0x12, NULL, 0xffffffffu); app.at[3] = AA("allowBackup", 0x01010280, 0x12, NULL, 0xffffffffu); app.nat = 4;
    if (net) app.at[app.nat++] = AA("usesCleartextTraffic", 0x010104ec, 0x12, NULL, 0xffffffffu);   /* ws:// · http:// (같은 네트워크의 PC 서버 등) — Android 9 부터는 기본으로 막힘 */
    app.at[app.nat++] = AA("appCategory", 0x01010545, 0x10, NULL, editor ? 7 : 0);   /* 0 = 게임 (큰 화면에서도 화면 방향을 지킴) · 7 = 생산성 */
    app.at[app.nat++] = AA("enableOnBackInvokedCallback", 0x0101066c, 0x12, NULL, 0xffffffffu);   /* 뒤로 단추 새 방식 (Android 13+) */
    man.kid[man.nkid++] = &app;
    act.name = "activity"; act.at[0] = AA("theme", 0x01010000, 1, NULL, 0x01030007); act.at[1] = AA("name", 0x01010003, 3, "com.jawbreaker.app.MainActivity", 0);
    act.at[2] = AA("exported", 0x01010010, 0x12, NULL, 0xffffffffu); act.at[3] = AA("screenOrientation", 0x0101001e, 0x10, NULL, (uint32_t)orient);
    act.at[4] = AA("configChanges", 0x0101001f, 0x11, NULL, 0x0ff0); act.at[5] = AA("launchMode", 0x0101001d, 0x10, NULL, 2); act.nat = 6;
    app.kid[app.nkid++] = &act; if (alert) app.kid[app.nkid++] = &rcv;
    filt.name = "intent-filter"; act.kid[act.nkid++] = &filt;
    action.name = "action"; action.at[0] = AA("name", 0x01010003, 3, "android.intent.action.MAIN", 0); action.nat = 1;
    cat.name = "category"; cat.at[0] = AA("name", 0x01010003, 3, "android.intent.category.LAUNCHER", 0); cat.nat = 1;
    filt.kid[filt.nkid++] = &action; filt.kid[filt.nkid++] = &cat;
    return &man;
}
/* ----- AAB (Google Play 에 올리는 꼴) — 같은 manifest 를 protobuf (aapt2 의 Resources.proto) 로 · 리소스 표 · BundleConfig ----- */
static void pbVar(Bb *o, uint64_t v) { do { bbU8(o, (unsigned)(v & 127) | (v > 127 ? 128u : 0u)); v >>= 7; } while (v); }
static void pbInt(Bb *o, int f, uint64_t v) { pbVar(o, (uint64_t)f << 3); pbVar(o, v); }
static void pbRaw(Bb *o, int f, const void *p, size_t n) { pbVar(o, (uint64_t)f << 3 | 2); pbVar(o, n); bbPut(o, p, n); }
static void pbStr(Bb *o, int f, const char *t) { pbRaw(o, f, t, strlen(t)); }
static void pbMsg(Bb *o, int f, Bb *m) { pbRaw(o, f, m->b ? (const void *)m->b : "", m->n); free(m->b); memset(m, 0, sizeof *m); }
static void axProto(Bb *o, const AxEl *e, int root) {   /* XmlNode { element = 1 } */
    Bb el = {0};
    if (root) { Bb ns = {0}; pbStr(&ns, 1, "android"); pbStr(&ns, 2, AX_NS); pbMsg(&el, 1, &ns); }
    pbStr(&el, 3, e->name);
    for (int i = 0; i < e->nat; i++) {
        const AxAttr *a = &e->at[i]; Bb at = {0}, item = {0}, v = {0}; char t[48] = "";
        if (a->ns) pbStr(&at, 1, AX_NS);
        pbStr(&at, 2, a->name);
        if (a->type == 1) { const char *rn = a->v >> 24 == 1 ? "android:style/Theme.NoTitleBar.Fullscreen" : "drawable/icon"; snprintf(t, sizeof t, "@%s", rn); pbInt(&v, 2, a->v); pbStr(&v, 3, rn); pbMsg(&item, 1, &v); }
        else if (a->type == 0x12) { snprintf(t, sizeof t, a->v ? "true" : "false"); pbInt(&v, 8, a->v ? 1 : 0); pbMsg(&item, 7, &v); }
        else if (a->type == 0x11) { snprintf(t, sizeof t, "0x%x", a->v); pbInt(&v, 7, a->v); pbMsg(&item, 7, &v); }
        else if (a->type == 0x10) { snprintf(t, sizeof t, "%u", a->v); pbInt(&v, 6, a->v); pbMsg(&item, 7, &v); }
        pbStr(&at, 3, a->type == 3 ? a->s : t);
        if (a->id) pbInt(&at, 5, a->id);
        if (a->type != 3) pbMsg(&at, 6, &item);
        pbMsg(&el, 4, &at);
    }
    for (int k = 0; k < e->nkid; k++) { Bb kid = {0}; axProto(&kid, e->kid[k], 0); pbMsg(&el, 5, &kid); }
    pbMsg(o, 1, &el);
}
static Bb aabResources(const char *pkg) {   /* 리소스 하나: drawable/icon (0x7f010000) = res/drawable/icon.png */
    Bb o = {0}, pk = {0}, id = {0}, ty = {0}, en = {0}, cv = {0}, cfg = {0}, val = {0}, item = {0}, file = {0};
    pbStr(&file, 1, "res/drawable/icon.png"); pbInt(&file, 2, 1); pbMsg(&item, 5, &file); pbMsg(&val, 4, &item);
    pbMsg(&cv, 1, &cfg); pbMsg(&cv, 2, &val);
    pbInt(&id, 1, 0); pbMsg(&en, 1, &id); pbStr(&en, 2, "icon"); pbMsg(&en, 6, &cv);
    pbInt(&id, 1, 1); pbMsg(&ty, 1, &id); pbStr(&ty, 2, "drawable"); pbMsg(&ty, 3, &en);
    pbInt(&id, 1, 0x7f); pbMsg(&pk, 1, &id); pbStr(&pk, 2, pkg); pbMsg(&pk, 3, &ty);
    pbMsg(&o, 2, &pk); return o;
}
static Bb aabConfig(void) { Bb o = {0}, t = {0}; pbStr(&t, 2, "1.18.3"); pbMsg(&o, 1, &t); return o; }   /* 형식의 기준이 되는 bundletool 판 */
/* ----- zip (모두 압축 없이 · 4 바이트 정렬) ----- */
typedef struct { const char *name; const unsigned char *data; size_t n; } ZEnt;
static void apkZip(ZEnt *e, int ne, Bb *body, Bb *cd, Bb *eocd) {
    for (int i = 0; i < ne; i++) {
        size_t nl = strlen(e[i].name); uint32_t crc = crc32b(e[i].data, e[i].n), off = (uint32_t)body->n;
        size_t pos = body->n + 30 + nl; unsigned extra = (unsigned)((4 - pos % 4) % 4);
        bbU32(body, 0x04034b50); bbU16(body, 20); bbU16(body, 0x0800); bbU16(body, 0); bbU16(body, 0); bbU16(body, 0x21);
        bbU32(body, crc); bbU32(body, (uint32_t)e[i].n); bbU32(body, (uint32_t)e[i].n); bbU16(body, (unsigned)nl); bbU16(body, extra);
        bbPut(body, e[i].name, nl); for (unsigned q = 0; q < extra; q++) bbU8(body, 0);
        bbPut(body, e[i].data, e[i].n);
        bbU32(cd, 0x02014b50); bbU16(cd, 20); bbU16(cd, 20); bbU16(cd, 0x0800); bbU16(cd, 0); bbU16(cd, 0); bbU16(cd, 0x21);
        bbU32(cd, crc); bbU32(cd, (uint32_t)e[i].n); bbU32(cd, (uint32_t)e[i].n); bbU16(cd, (unsigned)nl); bbU16(cd, 0); bbU16(cd, 0); bbU16(cd, 0); bbU16(cd, 0);
        bbU32(cd, 0); bbU32(cd, off); bbPut(cd, e[i].name, nl);
    }
    bbU32(eocd, 0x06054b50); bbU16(eocd, 0); bbU16(eocd, 0); bbU16(eocd, (unsigned)ne); bbU16(eocd, (unsigned)ne);
    bbU32(eocd, (uint32_t)cd->n); bbU32(eocd, (uint32_t)body->n); bbU16(eocd, 0);
}
/* ----- DER ----- */
static void derLen(Bb *o, size_t n) { if (n < 128) { bbU8(o, (unsigned)n); return; } unsigned char t[8]; int k = 0; for (size_t x = n; x; x >>= 8) t[k++] = (unsigned char)x; bbU8(o, 0x80 | (unsigned)k); while (k) bbU8(o, t[--k]); }
static Bb der(int tag, const Bb *c) { Bb o = {0}; bbU8(&o, (unsigned)tag); derLen(&o, c->n); bbBb(&o, c); return o; }
static Bb derRaw(int tag, const unsigned char *p, size_t n) { Bb c = {0}; bbPut(&c, p, n); Bb o = der(tag, &c); free(c.b); return o; }
static Bb derSeq(Bb *parts, int n) { Bb c = {0}; for (int i = 0; i < n; i++) { bbBb(&c, &parts[i]); free(parts[i].b); } Bb o = der(0x30, &c); free(c.b); return o; }
static Bb derOid(const char *s) {
    unsigned long p[16]; int n = 0; for (const char *q = s; *q && n < 16; ) { p[n++] = strtoul(q, (char **)&q, 10); if (*q == '.') q++; }
    Bb c = {0}; bbU8(&c, (unsigned)(40 * p[0] + p[1]));
    for (int i = 2; i < n; i++) { unsigned char t[8]; int k = 0; unsigned long v = p[i]; t[k++] = v & 127; for (v >>= 7; v; v >>= 7) t[k++] = (unsigned char)((v & 127) | 128); while (k) bbU8(&c, t[--k]); }
    Bb o = der(0x06, &c); free(c.b); return o;
}
static Bb derInt(const unsigned char *be, size_t n) {   /* 큰 수 (big-endian · 양수) */
    while (n > 1 && !be[0]) { be++; n--; }
    Bb c = {0}; if (be[0] & 0x80) bbU8(&c, 0); bbPut(&c, be, n); Bb o = der(0x02, &c); free(c.b); return o;
}
/* 인증서 DER → SubjectPublicKeyInfo (tbs 의 7 번째 원소) */
static size_t derHdr(const unsigned char *u, size_t p, size_t *len) {
    size_t L = u[p + 1], h = 2; if (L & 0x80) { int k = (int)(L & 0x7f); L = 0; for (int i = 0; i < k; i++) L = L * 256 + u[p + 2 + i]; h = 2 + (size_t)k; }
    *len = L; return h;
}
static int spkiOf(const unsigned char *cert, size_t cn, size_t *off, size_t *n) {
    size_t L, h = derHdr(cert, 0, &L); if (cert[0] != 0x30 || h + L > cn) return 0;
    size_t tl, th = derHdr(cert, h, &tl), p = h + th;
    for (int i = 0; i < 6; i++) { size_t l, hh = derHdr(cert, p, &l); p += hh + l; if (p >= cn) return 0; }
    size_t l, hh = derHdr(cert, p, &l); if (cert[p] != 0x30 || p + hh + l > cn) return 0;
    *off = p; *n = hh + l; return 1;
}
/* ----- RSA (서명 · 키 만들기) ----- */
#ifdef _WIN32
#include <ncrypt.h>
#ifndef NCRYPT_PKCS8_PRIVATE_KEY_BLOB
#define NCRYPT_PKCS8_PRIVATE_KEY_BLOB L"PKCS8_PRIVATEKEY"
#endif
static NCRYPT_KEY_HANDLE rsaImport(const unsigned char *p8, size_t n) {
    NCRYPT_PROV_HANDLE pv; NCRYPT_KEY_HANDLE k = 0;
    if (NCryptOpenStorageProvider(&pv, MS_KEY_STORAGE_PROVIDER, 0)) return 0;
    if (NCryptImportKey(pv, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, NULL, &k, (PBYTE)p8, (DWORD)n, 0)) {
        k = 0;
        if (!NCryptImportKey(pv, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, NULL, &k, (PBYTE)p8, (DWORD)n, NCRYPT_DO_NOT_FINALIZE_FLAG)) { if (NCryptFinalizeKey(k, 0)) { NCryptFreeObject(k); k = 0; } }
        else k = 0;
    }
    NCryptFreeObject(pv); return k;
}
static Bb rsaSign(const unsigned char *p8, size_t p8n, const unsigned char *data, size_t n) {
    NCRYPT_KEY_HANDLE k = rsaImport(p8, p8n); if (!k) die("APK 서명 키를 읽지 못했습니다 (PKCS#8 RSA 가 아님)");
    unsigned char h[32]; sha256raw(data, n, h);
    BCRYPT_PKCS1_PADDING_INFO pi = { BCRYPT_SHA256_ALGORITHM }; unsigned char sig[1024]; DWORD sl = 0;
    if (NCryptSignHash(k, &pi, h, 32, sig, sizeof sig, &sl, BCRYPT_PAD_PKCS1)) die("APK 에 서명하지 못했습니다 (NCryptSignHash)");
    NCryptFreeObject(k); Bb o = {0}; bbPut(&o, sig, sl); return o;
}
/* 새 RSA 2048 → PKCS#8 · SPKI */
static void rsaNew(Bb *p8, Bb *spki) {
    NCRYPT_PROV_HANDLE pv; NCRYPT_KEY_HANDLE k;
    if (NCryptOpenStorageProvider(&pv, MS_KEY_STORAGE_PROVIDER, 0) || NCryptCreatePersistedKey(pv, &k, BCRYPT_RSA_ALGORITHM, NULL, 0, 0)) die("서명 키를 만들지 못했습니다 (CNG)");
    DWORD len = 2048, pol = NCRYPT_ALLOW_EXPORT_FLAG | NCRYPT_ALLOW_PLAINTEXT_EXPORT_FLAG;
    NCryptSetProperty(k, NCRYPT_LENGTH_PROPERTY, (PBYTE)&len, sizeof len, 0);
    NCryptSetProperty(k, NCRYPT_EXPORT_POLICY_PROPERTY, (PBYTE)&pol, sizeof pol, 0);
    if (NCryptFinalizeKey(k, 0)) die("서명 키를 만들지 못했습니다 (CNG finalize)");
    DWORD n = 0; unsigned char *b;
    if (NCryptExportKey(k, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, NULL, NULL, 0, &n, 0)) die("서명 키를 내보내지 못했습니다 (PKCS#8)");
    b = xalloc(n); NCryptExportKey(k, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, NULL, b, n, &n, 0); bbPut(p8, b, n); free(b);
    if (NCryptExportKey(k, 0, BCRYPT_RSAPUBLIC_BLOB, NULL, NULL, 0, &n, 0)) die("공개 키를 내보내지 못했습니다");
    b = xalloc(n); NCryptExportKey(k, 0, BCRYPT_RSAPUBLIC_BLOB, NULL, b, n, &n, 0);
    BCRYPT_RSAKEY_BLOB *kb = (BCRYPT_RSAKEY_BLOB *)b; unsigned char *e = b + sizeof *kb, *m = e + kb->cbPublicExp;
    Bb ints[2] = { derInt(m, kb->cbModulus), derInt(e, kb->cbPublicExp) }; Bb rsapub = derSeq(ints, 2);
    Bb bit = {0}; bbU8(&bit, 0); bbBb(&bit, &rsapub); Bb bits = der(0x03, &bit);
    Bb algp[2] = { derOid("1.2.840.113549.1.1.1"), derRaw(0x05, NULL, 0) }; Bb alg = derSeq(algp, 2);
    Bb sp[2] = { alg, bits }; Bb s = derSeq(sp, 2); bbBb(spki, &s); free(s.b); free(rsapub.b); free(bit.b); free(b);
    NCryptFreeObject(k); NCryptFreeObject(pv);
}
#else
static char *tmpPath(const char *tag) { const char *t = getenv("TMPDIR"); return fmtdup("%s/jdh-apk-%d-%s", t && *t ? t : "/tmp", (int)getpid(), tag); }
static Bb readBb(const char *p) { size_t n; unsigned char *b = readAll(p, &n); if (!b) die("읽지 못했습니다: %s", p); Bb o = { b, n, n }; return o; }
static Bb rsaSign(const unsigned char *p8, size_t p8n, const unsigned char *data, size_t n) {
    char *kp = tmpPath("key.der"), *dp = tmpPath("data"), *sp = tmpPath("sig");
    writeAll(kp, p8, p8n); writeAll(dp, data, n);
    char *cmd = fmtdup("openssl dgst -sha256 -keyform DER -sign '%s' -out '%s' '%s'", kp, sp, dp);
    if (run(cmd)) die("APK 에 서명하지 못했습니다 (openssl)");
    Bb o = readBb(sp); remove(kp); remove(dp); remove(sp); free(cmd); free(kp); free(dp); free(sp); return o;
}
static void rsaNew(Bb *p8, Bb *spki) {
    char *kp = tmpPath("new.der"), *pp = tmpPath("pub.der");
    char *c1 = fmtdup("openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 2>/dev/null | openssl pkcs8 -topk8 -nocrypt -outform DER -out '%s'", kp), *c2 = fmtdup("openssl pkey -inform DER -in '%s' -pubout -outform DER -out '%s'", kp, pp);   /* PKCS#8 (웹 판의 키와 같은 꼴) */
    if (run(c1) || run(c2)) die("서명 키를 만들지 못했습니다 (openssl)");
    Bb a = readBb(kp), b = readBb(pp); bbBb(p8, &a); bbBb(spki, &b); free(a.b); free(b.b); remove(kp); remove(pp); free(c1); free(c2); free(kp); free(pp);
}
#endif
/* 스스로 서명한 인증서 (웹 판 JBX.cert 와 같은 꼴: CN · 50 년 · sha256WithRSA) */
static Bb certMake(const Bb *p8, const Bb *spki, const char *cn) {
    Bb ap[2] = { derOid("1.2.840.113549.1.1.11"), derRaw(0x05, NULL, 0) };
    Bb alg = derSeq(ap, 2);
    Bb atv[2] = { derOid("2.5.4.3"), derRaw(0x0c, (const unsigned char *)cn, strlen(cn)) }; Bb atvs = derSeq(atv, 2);
    Bb rdn = der(0x31, &atvs); Bb nm[1] = { rdn }; Bb name = derSeq(nm, 1);
    time_t now = time(NULL); struct tm g = *gmtime(&now); char t1[20], t2[20];
    strftime(t1, sizeof t1, "%Y%m%d%H%M%SZ", &g); g.tm_year += 50; strftime(t2, sizeof t2, "%Y%m%d%H%M%SZ", &g);
    Bb tv[2] = { derRaw(0x18, (const unsigned char *)t1, strlen(t1)), derRaw(0x18, (const unsigned char *)t2, strlen(t2)) }; Bb validity = derSeq(tv, 2);
    unsigned char ser[8]; for (int i = 0; i < 8; i++) ser[i] = (unsigned char)(rand() ^ (int)(now >> (i * 3))); ser[0] = (ser[0] & 0x7f) | 1;
    unsigned char two = 2; Bb v = derRaw(0x02, &two, 1); Bb ver = der(0xa0, &v); free(v.b);
    Bb algCopy = {0}; bbBb(&algCopy, &alg); Bb nameCopy = {0}; bbBb(&nameCopy, &name); Bb sp = {0}; bbBb(&sp, spki);
    Bb tp[7] = { ver, derRaw(0x02, ser, 8), algCopy, nameCopy, validity, name, sp }; Bb tbs = derSeq(tp, 7);
    Bb sig = rsaSign(p8->b, p8->n, tbs.b, tbs.n);
    Bb sb = {0}; bbU8(&sb, 0); bbBb(&sb, &sig); Bb sbits = der(0x03, &sb); free(sb.b); free(sig.b);
    Bb cp[3] = { tbs, alg, sbits }; free(atvs.b);
    return derSeq(cp, 3);
}
/* JDH 설정 폴더: Windows = %APPDATA%\\JDH · 리눅스 = $XDG_CONFIG_HOME/jdh (없으면 ~/.config/jdh) */
static char *cfgDir(void) {
#ifdef _WIN32
    const char *a = getenv("APPDATA"); return fmtdup("%s\\JDH", a && *a ? a : ".");
#else
    const char *x = getenv("XDG_CONFIG_HOME"); if (x && *x == '/') return fmtdup("%s/jdh", x);
    const char *h = getenv("HOME"); return fmtdup("%s/.config/jdh", h && *h ? h : ".");
#endif
}
static char *apkKeyPath(void) {
    const char *e = getenv("JDH_APK_KEY"); if (e && *e) return xdup(e);
    char *d = cfgDir(), *p = fmtdup("%s/apk-key.json", d); free(d); return p;
}
typedef struct { Bb p8, cert; double made; } ApkKey;
static int apkKeyRead(const char *path, ApkKey *k) {
    unsigned char *t = readAll(path, NULL); if (!t) return 0;
    const char *err; int line; JV *j = jparse((char *)t, &err, &line);
    const char *p8 = jgets(j, "pkcs8"), *ce = jgets(j, "cert"); JV *m = jget(j, "made");
    if (!p8 || !ce) die("APK 서명 키 파일이 아닙니다 (pkcs8 · cert 가 없음): %s", path);
    size_t n; unsigned char *b = unb64(p8, &n); k->p8 = (Bb){ b, n, n }; b = unb64(ce, &n); k->cert = (Bb){ b, n, n };
    k->made = m && m->k == J_NUM ? m->num : 0;
    size_t o, sn; if (!spkiOf(k->cert.b, k->cert.n, &o, &sn)) die("APK 서명 키 파일의 인증서를 읽지 못했습니다: %s", path);
    free(t); return 1;
}
static void apkKeyWrite(const char *path, const ApkKey *k) {
    char *a = b64(k->p8.b, k->p8.n), *c = b64(k->cert.b, k->cert.n);
    char *txt = fmtdup("{\n \"pkcs8\": \"%s\",\n \"cert\": \"%s\",\n \"made\": %.0f,\n \"note\": \"Jawbreaker APK 서명 키 — 잃어버리면 이미 설치된 앱을 업데이트할 수 없습니다. 남에게 주지 마세요.\"\n}\n", a, c, k->made);
    char *dir = xdup(path); char *sl = strrchr(dir, '/'), *bs = strrchr(dir, '\\'); if (bs > sl) sl = bs; if (sl) { *sl = 0; mkdirs(dir); }
    writeAll(path, txt, strlen(txt)); free(a); free(c); free(txt); free(dir);
}
static void apkKeyGet(ApkKey *k, int *made) {
    char *p = apkKeyPath(); *made = 0;
    if (!apkKeyRead(p, k)) {
        Bb p8 = {0}, spki = {0}; rsaNew(&p8, &spki);
        k->p8 = p8; k->cert = certMake(&p8, &spki, "Jawbreaker"); k->made = (double)time(NULL) * 1000.0; free(spki.b);
        apkKeyWrite(p, k); *made = 1;
        printf("🔑 새 APK 서명 키를 만들어 저장했습니다: %s\n   백업해 두세요 (잃어버리면 설치된 앱을 업데이트할 수 없음 · jdh apk-key export <파일>)\n", p);
    }
    free(p);
}
/* ----- APK 서명 v2 ----- */
static void lp(Bb *o, const Bb *x) { bbU32(o, (uint32_t)x->n); bbBb(o, x); }
static void v2digest(Bb *secs[3], unsigned char out[32]) {
    Bb all = {0}; int nch = 0; Bb ch = {0};
    for (int s = 0; s < 3; s++) for (size_t i = 0; i < secs[s]->n || (i == 0 && !secs[s]->n && 0); i += 1048576) {
        size_t k = secs[s]->n - i < 1048576 ? secs[s]->n - i : 1048576;
        Bb c = {0}; bbU8(&c, 0xa5); bbU32(&c, (uint32_t)k); bbPut(&c, secs[s]->b + i, k);
        unsigned char h[32]; sha256raw(c.b, c.n, h); bbPut(&ch, h, 32); nch++; free(c.b);
    }
    bbU8(&all, 0x5a); bbU32(&all, (uint32_t)nch); bbBb(&all, &ch);
    sha256raw(all.b, all.n, out); free(all.b); free(ch.b);
}
static Bb apkSign(Bb *body, Bb *cd, Bb *eocd, const ApkKey *k) {
    Bb *secs[3] = { body, cd, eocd }; unsigned char dg[32]; v2digest(secs, dg);
    const uint32_t ALG = 0x0103;
    Bb dgv = {0}; bbPut(&dgv, dg, 32);
    Bb d1 = {0}; bbU32(&d1, ALG); lp(&d1, &dgv);
    Bb d2 = {0}; lp(&d2, &d1); Bb digests = {0}; lp(&digests, &d2);
    Bb c1 = {0}; lp(&c1, &k->cert); Bb certs = {0}; lp(&certs, &c1);
    Bb none = {0}; Bb attrs = {0}; lp(&attrs, &none);
    Bb signedData = {0}; bbBb(&signedData, &digests); bbBb(&signedData, &certs); bbBb(&signedData, &attrs);
    Bb sig = rsaSign(k->p8.b, k->p8.n, signedData.b, signedData.n);
    Bb s1 = {0}; bbU32(&s1, ALG); lp(&s1, &sig); Bb s2 = {0}; lp(&s2, &s1); Bb sigs = {0}; lp(&sigs, &s2);
    size_t so, sn; spkiOf(k->cert.b, k->cert.n, &so, &sn); Bb spk = {0}; bbPut(&spk, k->cert.b + so, sn);
    Bb signer = {0}; lp(&signer, &signedData); bbBb(&signer, &sigs); lp(&signer, &spk);
    Bb s3 = {0}; lp(&s3, &signer); Bb value = {0}; lp(&value, &s3);
    Bb pair = {0}; bbU64(&pair, 4 + value.n); bbU32(&pair, 0x7109871a); bbBb(&pair, &value);
    uint64_t size = pair.n + 8 + 16;
    Bb block = {0}; bbU64(&block, size); bbBb(&block, &pair); bbU64(&block, size); bbPut(&block, "APK Sig Block 42", 16);
    put32at(eocd->b + 16, (uint32_t)(body->n + block.n));
    Bb out = {0}; bbBb(&out, body); bbBb(&out, &block); bbBb(&out, cd); bbBb(&out, eocd);
    return out;
}
static char *apkPkgOf(const char *name) {
    char s[40]; int n = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p && n < 30; p++) { unsigned c = *p; if (c >= 'A' && c <= 'Z') c += 32; if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) s[n++] = (char)c; }
    s[n] = 0;
    if (n && s[0] >= 'a' && s[0] <= 'z') return fmtdup("com.jawbreaker.%s", s);
    uint32_t h = 0; for (const unsigned char *p = (const unsigned char *)name; *p; p++) h = h * 31 + *p;
    char b36[16]; int k = 0; do { int d = h % 36; b36[k++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); h /= 36; } while (h); b36[k] = 0;
    for (int i = 0; i < k / 2; i++) { char t = b36[i]; b36[i] = b36[k - 1 - i]; b36[k - 1 - i] = t; }
    return fmtdup("com.jawbreaker.game%s", b36);
}
static int pkgOk(const char *p) {
    int parts = 0; const char *q = p;
    for (;;) { if (!isalpha((unsigned char)*q)) return 0; while (isalnum((unsigned char)*q) || *q == '_') q++; parts++; if (!*q) break; if (*q != '.') return 0; q++; }
    return parts >= 2;
}
/* ----- AAB 서명 = JAR 서명 (META-INF/MANIFEST.MF · JBKEY.SF · JBKEY.RSA) — 업로드 키 = APK 서명 키 ----- */
static void mfLine(Bb *o, const char *k, const char *v) {   /* 한 줄 72 바이트까지 (넘으면 다음 줄 앞에 빈칸) */
    char *t = fmtdup("%s: %s", k, v); size_t n = strlen(t), at = 0, room = 70;
    while (n - at > room) { bbPut(o, t + at, room); bbPut(o, "\r\n ", 3); at += room; room = 69; }
    bbPut(o, t + at, n - at); bbPut(o, "\r\n", 2); free(t);
}
static void mfDigest(Bb *o, const char *k, const unsigned char *p, size_t n) { unsigned char h[32]; sha256raw(p, n, h); char *t = b64(h, 32); mfLine(o, k, t); free(t); }
static Bb jarPkcs7(const Bb *sf, const ApkKey *k) {
    Bb sig = rsaSign(k->p8.b, k->p8.n, sf->b, sf->n);
    /* 인증서에서 일련번호 · 발급자를 그대로 (tbs 의 1 · 3 번째 원소, 0 번째 = 버전) */
    const unsigned char *c = k->cert.b; size_t l, p = derHdr(c, 0, &l); p += derHdr(c, p, &l); size_t at[4], ln[4];
    for (int i = 0; i < 4; i++) { size_t h = derHdr(c, p, &l); at[i] = p; ln[i] = h + l; p += h + l; }
    int v3 = c[at[0]] == 0xa0; Bb iss = {0}, ser = {0}; bbPut(&ser, c + at[v3], ln[v3]); bbPut(&iss, c + at[v3 + 2], ln[v3 + 2]);
    unsigned char one = 1;
    Bb is[2] = { iss, ser }, a1[2] = { derOid("2.16.840.1.101.3.4.2.1"), derRaw(0x05, NULL, 0) }, a2[2] = { derOid("1.2.840.113549.1.1.1"), derRaw(0x05, NULL, 0) };
    Bb si[5] = { derRaw(0x02, &one, 1), derSeq(is, 2), derSeq(a1, 2), derSeq(a2, 2), derRaw(0x04, sig.b, sig.n) }; free(sig.b);
    Bb signer = derSeq(si, 5), signers = der(0x31, &signer); free(signer.b);
    Bb a3[2] = { derOid("2.16.840.1.101.3.4.2.1"), derRaw(0x05, NULL, 0) }; Bb alg = derSeq(a3, 2), algs = der(0x31, &alg); free(alg.b);
    Bb ci[1] = { derOid("1.2.840.113549.1.7.1") };
    Bb sd[5] = { derRaw(0x02, &one, 1), algs, derSeq(ci, 1), der(0xa0, &k->cert), signers }; Bb sdq = derSeq(sd, 5), ex = der(0xa0, &sdq); free(sdq.b);
    Bb top[2] = { derOid("1.2.840.113549.1.7.2"), ex }; return derSeq(top, 2);
}
static void jarSign(const ZEnt *e, int ne, const ApkKey *k, Bb *mf, Bb *sf, Bb *rsa) {
    Bb secs = {0}; mfLine(mf, "Manifest-Version", "1.0"); mfLine(mf, "Created-By", "1.0 (jdh)"); bbPut(mf, "\r\n", 2);
    size_t mainN = mf->n;
    for (int i = 0; i < ne; i++) {
        size_t a = mf->n; mfLine(mf, "Name", e[i].name); mfDigest(mf, "SHA-256-Digest", e[i].data, e[i].n); bbPut(mf, "\r\n", 2);
        mfLine(&secs, "Name", e[i].name); mfDigest(&secs, "SHA-256-Digest", mf->b + a, mf->n - a); bbPut(&secs, "\r\n", 2);
    }
    mfLine(sf, "Signature-Version", "1.0"); mfLine(sf, "Created-By", "1.0 (jdh)");
    mfDigest(sf, "SHA-256-Digest-Manifest-Main-Attributes", mf->b, mainN); mfDigest(sf, "SHA-256-Digest-Manifest", mf->b, mf->n); bbPut(sf, "\r\n", 2);
    bbBb(sf, &secs); free(secs.b); *rsa = jarPkcs7(sf, k);
}
typedef struct { const char *out, *lang, *label, *pkg, *vname, *orient, *icon, *ram, *html; long vcode; int editor, aab; } ApkOpt;
static int cmdBuildApk(const char *projArg, ApkOpt *o) {
    /* --html 파일: 프로젝트 대신 그 HTML 을 그대로 넣음 (JawBreaker Lite 같은 완성된 페이지) · --editor = 편집기 모드 (글자판 · 전체 화면 숨김 없음) */
    const char *pd = o->html ? "." : projDir(projArg);
    char *sdk = sdkDir(); if (!sdk) die("jdh.h 를 찾을 수 없습니다 — JDH 를 다시 설치하거나 환경 변수 JDH_HOME 을 확인하세요");
    const char *te = getenv("JDH_APK_TEMPLATE"); char *tp = te && *te ? xdup(te) : fmtdup("%s/apk/apk-tpl.json", sdk);
    unsigned char *tt = readAll(tp, NULL); if (!tt) die("Android 실행기 틀이 없습니다: %s — JDH 를 다시 설치해 주세요", tp);
    const char *err; int line; JV *tj = jparse((char *)tt, &err, &line);
    const char *tdex = jgets(tj, "dex"), *tarsc = jgets(tj, "arsc"), *ticon = jgets(tj, "icon");
    if (!tdex || !tarsc || !ticon) die("Android 실행기 틀이 올바르지 않습니다: %s", tp);
    char *name = NULL;
    if (o->html) { const char *b = strrchr(o->html, '/'), *b2 = strrchr(o->html, '\\'); if (b2 > b) b = b2; name = xdup(b ? b + 1 : o->html); char *d = strrchr(name, '.'); if (d) *d = 0; }
    else name = projField(pd, "name");
    const char *nm = name && *name ? name : "Jawbreaker";
    const char *label = o->label && *o->label ? o->label : nm;
    char *pkg = o->pkg && *o->pkg ? xdup(o->pkg) : apkPkgOf(nm);
    if (!pkgOk(pkg)) die("패키지 이름은 영문 · 숫자 · _ 로 된 두 마디 이상입니다 (예: com.example.game): %s", pkg);
    long vc = o->vcode ? o->vcode : 1; if (vc < 1 || vc > 2100000000) die("버전 번호는 1 이상의 정수입니다: %ld", vc);
    const char *vn = o->vname && *o->vname ? o->vname : "1.0";
    const char *or = o->orient && *o->orient ? o->orient : "auto";
    int orient = !strcmp(or, "auto") ? 10 : !strcmp(or, "portrait") ? 7 : !strcmp(or, "landscape") ? 6 : -1;
    if (orient < 0) die("화면 방향은 auto · landscape · portrait 중 하나입니다: %s", or);
    /* 아이콘: 프로젝트의 PNG (그대로 · 크기는 Android 가 맞춤) */
    size_t iconN; unsigned char *icon = NULL;
    if (o->icon && *o->icon) {
        char *ip = o->html ? xdup(o->icon) : fmtdup("%s/%s", pd, o->icon); icon = readAll(ip, &iconN); free(ip);   /* --html 이면 지금 폴더 기준 */
        if (!icon) die("아이콘 그림이 없습니다: %s", o->icon);
        if (iconN < 8 || memcmp(icon, "\x89PNG", 4)) die("아이콘은 PNG 그림만 씁니다: %s", o->icon);
    } else {   /* --icon 이 없으면 프로젝트 아이콘 — project.jbs 의 icon = … (PNG · ICO 안의 PNG) · 없으면 icon.png */
        int ipng; char *ifrom = NULL; icon = projIcon(pd, 1, &iconN, &ipng, &ifrom);
        if (icon && !ipng) { free(icon); icon = NULL; }
        if (icon) printf("  아이콘: 프로젝트의 %s\n", ifrom); free(ifrom);
    }
    int nf = 0, net = 0, grant = 0; Sb html = {0};
    if (o->html) {
        size_t hn; unsigned char *hb = readAll(o->html, &hn); if (!hb) die("HTML 파일이 없습니다: %s", o->html);
        html.s = (char *)hb; html.n = hn;
    } else {
        html = gameHtml(pd, o->lang, o->ram, &nf, &net, &grant);
        if (!net && (codeConnects(pd) || codeUsesLocmitt(pd))) net = 1;
    }
    (void)nf; (void)grant;   /* zer.connect (서버 · 백엔드에 접속) 를 쓰면 INTERNET 권한 · ws:// 허용 */
    AxEl *mx = apkManifest(pkg, (uint32_t)vc, vn, label, orient, net, o->html ? o->editor : codeAlerts(pd), o->editor);
    size_t dn, an, in; unsigned char *dex = unb64(tdex, &dn), *arsc = unb64(tarsc, &an), *dicon = unb64(ticon, &in);
    ApkKey key; int made; const char *ext = o->aab ? "aab" : "apk";
    char *out = o->out ? xdup(o->out) : o->html ? fmtdup("%s.%s", nm, ext) : fmtdup("%s/%s.%s", pd, projName(pd), ext);
    if (o->aab) {
        Bb pm = {0}; axProto(&pm, mx, 1); Bb rs = aabResources(pkg), cf = aabConfig(), mf = {0}, sf = {0}, rsa = {0}, body = {0}, cd = {0}, eocd = {0};
        ZEnt e[10] = { {"BundleConfig.pb", cf.b, cf.n}, {"base/manifest/AndroidManifest.xml", pm.b, pm.n}, {"base/dex/classes.dex", dex, dn}, {"base/resources.pb", rs.b, rs.n},
                       {"base/res/drawable/icon.png", icon ? icon : dicon, icon ? iconN : in}, {"base/assets/index.html", (unsigned char *)html.s, html.n} };
        int ne = 6; if (o->editor) e[ne++] = (ZEnt){"base/assets/jbeditor.txt", (unsigned char *)"1", 1};
        apkKeyGet(&key, &made); jarSign(e, ne, &key, &mf, &sf, &rsa);
        memmove(e + 3, e, (size_t)ne * sizeof *e); ne += 3;   /* 서명 파일은 맨 앞에 */
        e[0] = (ZEnt){"META-INF/MANIFEST.MF", mf.b, mf.n}; e[1] = (ZEnt){"META-INF/JBKEY.SF", sf.b, sf.n}; e[2] = (ZEnt){"META-INF/JBKEY.RSA", rsa.b, rsa.n};
        apkZip(e, ne, &body, &cd, &eocd); bbBb(&body, &cd); bbBb(&body, &eocd); writeAll(out, body.b, body.n);
        printf("✔ 만들었습니다: %s (%.1f MB · %s · 버전 %s (%ld)%s)\n  Google Play Console 에 올리는 파일입니다 (휴대폰에 바로 설치하려면 jdh build apk) · 올릴 때마다 버전 번호를 더 크게\n",
            out, body.n / 1048576.0, pkg, vn, vc, net ? " · 인터넷 권한" : "");
        if (!(o->pkg && *o->pkg)) printf("  ⚠ 패키지 이름 %s 는 자동으로 만든 것입니다. Google Play 에 한 번 올리면 바꿀 수 없습니다 — 자기 이름으로 정하려면 --pkg com.내이름.게임\n", pkg);
        return 0;
    }
    Bb man = axml(mx);
    ZEnt e[6] = { {"AndroidManifest.xml", man.b, man.n}, {"classes.dex", dex, dn}, {"resources.arsc", arsc, an},
                  {"res/drawable/icon.png", icon ? icon : dicon, icon ? iconN : in}, {"assets/index.html", (unsigned char *)html.s, html.n},
                  {"assets/jbeditor.txt", (unsigned char *)"1", 1} };
    Bb body = {0}, cd = {0}, eocd = {0}; apkZip(e, o->editor ? 6 : 5, &body, &cd, &eocd);
    apkKeyGet(&key, &made);
    Bb apk = apkSign(&body, &cd, &eocd, &key);
    writeAll(out, apk.b, apk.n);
    printf("✔ 만들었습니다: %s (%.1f MB · %s · 버전 %s (%ld)%s)\n  휴대폰으로 옮겨 열면 설치됩니다 (Android 7.0 이상 · \"출처를 알 수 없는 앱\" 허용)\n",
        out, apk.n / 1048576.0, pkg, vn, vc, net ? " · 인터넷 권한" : "");
    return 0;
}
/* jdh apk-key [path | export <파일> | import <파일>] — APK 서명 키 (웹 판의 키 파일과 같은 꼴) */
static int cmdApkKey(const char *what, const char *file) {
    char *p = apkKeyPath();
    if (!what || !strcmp(what, "path")) { ApkKey k; int have = apkKeyRead(p, &k); printf("%s%s\n", p, have ? "" : "  (아직 없음 — 처음 APK 를 만들 때 생김)"); if (have) printf("made %.0f\n", k.made); return 0; }
    if (!strcmp(what, "export")) { if (!file) die("jdh apk-key export <파일>"); size_t n; unsigned char *b = readAll(p, &n); if (!b) die("저장된 서명 키가 없습니다: %s", p); writeAll(file, b, n); printf("✔ 서명 키를 내보냈습니다: %s\n", file); return 0; }
    if (!strcmp(what, "import")) { if (!file) die("jdh apk-key import <파일>"); ApkKey k; if (!apkKeyRead(file, &k)) die("키 파일을 읽지 못했습니다: %s", file);
        Bb t = rsaSign(k.p8.b, k.p8.n, (const unsigned char *)"jdh", 3); free(t.b);   /* 서명이 되는 키인지 */
        apkKeyWrite(p, &k); printf("✔ 서명 키를 가져왔습니다: %s\n", p); return 0; }
    die("jdh apk-key [path | export <파일> | import <파일>]"); return 1;
}
static int cmdPackUpdate(const char *dist, const char *out, const char *ver, const char *prev) {
    if (!isDir(dist)) die("폴더가 없습니다: %s", dist);
    if (!verOk(ver)) die("버전은 0.6.0 꼴로 씁니다 (받은 값: %s)", ver);
    /* 지난 릴리스 (--prev 폴더: jdh-manifest.txt · 있으면 jdh-changes.txt) — 파일마다 SHA-256 이 같으면 "바뀐 버전" 을 이어받음 */
    UMan pm; UChgs pc; int hasPm = 0, hasPc = 0; memset(&pm, 0, sizeof pm); memset(&pc, 0, sizeof pc);
    if (prev) {
        char *a = fmtdup("%s/jdh-manifest.txt", prev), *b = fmtdup("%s/jdh-changes.txt", prev); size_t n;
        unsigned char *t = readAll(a, &n);
        if (t && manParse((char *)t, &pm) && verCmp(pm.ver, ver) < 0) { hasPm = 1; qsort(pm.f, pm.n, sizeof(UFile), cmpUPath); }
        else printf("⚠ 지난 목록을 읽지 못했습니다 (%s) — 모든 파일을 이번 버전에서 바뀐 것으로 적습니다\n", a);
        t = readAll(b, &n);
        if (hasPm && t && chgParse((char *)t, &pc) && !strcmp(pc.ver, pm.ver)) { hasPc = 1; qsort(pc.c, pc.n, sizeof(UChg), cmpUChg); }
        free(a); free(b);
    }
    char *chg = NULL; int nchg = 0;
    PList pl = { NULL, 0 }; walkAll(dist, "", &pl);
    qsort(pl.path, pl.n, sizeof(char*), cmpStr);
    mkdirs(out);
    const char *packs[2] = { "jdh-core.pack", "jdh-zig.pack" }; FILE *pf[2]; uint64_t pos[2] = { 0, 0 };
    for (int k = 0; k < 2; k++) { char *p = fmtdup("%s/%s", out, packs[k]); pf[k] = fopen(p, "wb"); if (!pf[k]) die("파일을 쓸 수 없습니다: %s", p); free(p); }
    char *man = fmtdup("JDHUPDATE 1\nversion %s\n", ver); int nf = 0;
    for (int i = 0; i < pl.n; i++) {
        if (!strcmp(pl.path[i], "jdh-manifest.txt")) continue;
        if (!updPathOk(pl.path[i])) die("업데이트에 넣을 수 없는 경로입니다: %s", pl.path[i]);
        int k = !strncmp(pl.path[i], "toolchain/", 10);
        char *fp = fmtdup("%s/%s", dist, pl.path[i]); size_t len; unsigned char *b = readAll(fp, &len);
        if (!b) die("파일을 읽을 수 없습니다: %s", fp);
        char sh[65]; shaMem(b, len, sh);
        if (pos[k] + len > 0x7fffffff) die("묶음이 너무 큽니다 (2GB 까지): %s", packs[k]);
        if (len && fwrite(b, 1, len, pf[k]) != len) die("묶음을 쓰다가 실패했습니다: %s", packs[k]);
        man = catf(man, "file %s %llu %llu %s %s\n", packs[k], (unsigned long long)pos[k], (unsigned long long)len, sh, pl.path[i]);
        const char *since = ver;
        if (hasPm) {
            UFile key; memset(&key, 0, sizeof key); key.path = pl.path[i];
            UFile *o = bsearch(&key, pm.f, pm.n, sizeof(UFile), cmpUPath);
            if (o && o->size == len && !strcmp(o->sha, sh)) { UChg *c = hasPc ? chgFind(&pc, pl.path[i], 0) : NULL; since = c ? c->ver : pm.ver; }
        }
        if (!strcmp(since, ver)) nchg++;
        chg = catf(chg ? chg : xdup(""), "since %s %s\n", since, pl.path[i]);
        pos[k] += len; nf++; free(b); free(fp);
    }
    for (int k = 0; k < 2; k++) if (fclose(pf[k])) die("묶음을 쓰다가 실패했습니다: %s", packs[k]);
    char msh[65]; shaMem((unsigned char *)man, strlen(man), msh);
    /* 지워진 파일: 지난 목록에 있고 이번에 없는 것 (이번 버전) · 지난 변경 목록의 gone 도 이어받음 (다시 생긴 것은 뺌) */
    int ngone = 0;
    qsort(pl.path, pl.n, sizeof(char*), cmpStr);
    for (int i = 0; hasPm && i < pm.n; i++) if (!bsearch(&pm.f[i].path, pl.path, pl.n, sizeof(char*), cmpStr)) { chg = catf(chg ? chg : xdup(""), "gone %s %s\n", ver, pm.f[i].path); ngone++; }
    for (int i = 0; hasPc && i < pc.n; i++) {
        if (!pc.c[i].gone || bsearch(&pc.c[i].path, pl.path, pl.n, sizeof(char*), cmpStr)) continue;
        UFile key; memset(&key, 0, sizeof key); key.path = pc.c[i].path;
        if (bsearch(&key, pm.f, pm.n, sizeof(UFile), cmpUPath)) continue;   /* 지난 버전에 다시 있던 것은 위에서 이번 버전으로 적음 */
        chg = catf(chg, "gone %s %s\n", pc.c[i].ver, pc.c[i].path);
    }
    char *chgAll = fmtdup("JDHUPDATE 1\nversion %s\nmanifest %llu %s\n%s", ver, (unsigned long long)strlen(man), msh, chg ? chg : "");
    char *mp = fmtdup("%s/jdh-manifest.txt", out), *lp = fmtdup("%s/jdh-latest.txt", out), *cp = fmtdup("%s/jdh-changes.txt", out);
    char *lat = fmtdup("JDHUPDATE 1\nversion %s\nmanifest %llu %s\n", ver, (unsigned long long)strlen(man), msh);
    writeAll(mp, man, strlen(man)); writeAll(lp, lat, strlen(lat)); writeAll(cp, chgAll, strlen(chgAll));
    printf("✔ 업데이트 파일을 만들었습니다: %s — 버전 %s · 파일 %d개 (core %.1f MB · zig %.1f MB)\n", out, ver, nf, pos[0] / 1048576.0, pos[1] / 1048576.0);
    if (hasPm) printf("  지난 버전 %s 와 비교: 바뀐 파일 %d개 · 지운 파일 %d개\n", pm.ver, nchg, ngone);
    return 0;
}
/* jdh update --progress (Dev. 의 업데이트 창이 읽음): "@P <단계> <한 것> <모두>" 를 한 줄씩 — check 검사 · get 받기 (바이트) · verify 받은 것 검사 · ready 바꾸기 직전 · apply 바꾸기 · done 끝
 *   ready 에서 표준 입력으로 go 를 받아야 바꿈 (아니면 받은 것을 지우고 3) — 창에서 취소해도 바꾸는 도중에 끊기지 않음 */
static int UPD_PROG;
static void updP(const char *stage, uint64_t done, uint64_t total) {
    static char ls[16]; static int lp = -1; if (!UPD_PROG) return;
    int pct = total ? (int)(done * 100 / total) : 100; if (!strcmp(ls, stage) && pct == lp) return;
    snprintf(ls, sizeof ls, "%s", stage); lp = pct;
    printf("@P %s %llu %llu\n", stage, (unsigned long long)done, (unsigned long long)total); fflush(stdout);
}
/* 묶음의 한 구간을 받아 파일들로 나눠 씀 */
typedef struct { UFile *f; int i, end; uint64_t pos; FILE *out; const char *stage; uint64_t *done; uint64_t total; int lastPct; } CutSink;
static char *stagePath(const char *stage, const UFile *f) { return fmtdup("%s/%s", stage, f->path); }
static int cutSink(void *ud, const unsigned char *p, size_t n) {
    CutSink *c = ud;
    while (n) {
        while (c->i < c->end && (!c->f[c->i].need || !c->f[c->i].size)) c->i++;
        if (c->i >= c->end) return 0;
        UFile *f = &c->f[c->i];
        if (c->pos < f->off) { uint64_t k = f->off - c->pos; if (k > n) k = n; p += k; n -= (size_t)k; c->pos += k; continue; }
        if (!c->out) { char *sp = stagePath(c->stage, f); char *sl = strrchr(sp, '/'); *sl = 0; mkdirs(sp); *sl = '/'; c->out = fopen(sp, "wb"); free(sp); if (!c->out) return 1; }
        uint64_t k = f->off + f->size - c->pos; if (k > n) k = n;
        if (fwrite(p, 1, (size_t)k, c->out) != k) return 1;
        p += k; n -= (size_t)k; c->pos += k; *c->done += k;
        if (c->pos == f->off + f->size) { if (fclose(c->out)) { c->out = NULL; return 1; } c->out = NULL; c->i++; }
        int pct = c->total ? (int)(*c->done * 100 / c->total) : 100;
        updP("get", *c->done, c->total);
        if (pct != c->lastPct && !UPD_PROG) { c->lastPct = pct; printf("\r  받는 중… %3d%%", pct); fflush(stdout); }
    }
    return 0;
}
/* jdh update [--check | --yes] [--pause] [--progress]
 *   --check: 새 버전이 있으면 그 버전을 찍고 10 을 돌려줌 (없거나 확인하지 못하면 0 · 아무것도 찍지 않음) — jbdev 가 시작할 때 씀 */
static int cmdUpdate(int check, int yes, int repair) {
#ifndef _WIN32
    (void)yes; (void)repair;   /* 리눅스판의 릴리스 자산 (JDH-linux-*.tar.gz 만 받기) 은 3단계 — 지금 릴리스의 파일은 Windows 판이라 받으면 안 됨 */
    if (check) return 0;
    die("리눅스판은 아직 jdh update 로 바꾸지 않습니다 — 새 JDH-linux-*.tar.gz (또는 .deb) 를 받아 install.sh 를 다시 실행하십시오");
#endif
    char err[256] = ""; char *root = homeDir();
    if (!root) { if (check) return 0; die("JDH 설치 폴더를 찾을 수 없습니다"); }
    if (check) {   /* 지난 업데이트 때 쓰고 있어서 못 지운 파일 */
        const char *olds[] = { "bin/jdh.exe.old-jdh", "bin/jbdev.exe.old-jdh" };
        for (int i = 0; i < 2; i++) { char *p = fmtdup("%s/%s", root, olds[i]); remove(p); free(p); }
        const char *no = getenv("JDH_NO_UPDATE"); if (no && *no && strcmp(no, "0")) return 0;
    }
    char *lu = updUrl(NULL, "jdh-latest.txt"); MemSink ms = { NULL, 0, 0, 4096 }; UMan lat;
    if (!fetch(lu, 0, 0, check ? 4000 : 20000, memSink, &ms, err, sizeof err) || !ms.b || !manParse((char *)ms.b, &lat) || !lat.msha[0]) {
        if (check) return 0;
        die("새 버전을 확인하지 못했습니다 — %s", err[0] ? err : "받은 내용을 읽을 수 없습니다");
    }
    int vc = verCmp(lat.ver, JDH_VERSION);
    if (check) { if (vc > 0) { printf("%s\n", lat.ver); return 10; } return 0; }
    if (vc < 0) { printf("✔ 설치된 버전 (%s) 이 게시된 버전 (%s) 보다 새 것입니다 — 바꾸지 않았습니다\n", JDH_VERSION, lat.ver); updP("done", 0, 0); return 0; }
    printf("지금 버전: %s · 게시된 버전: %s\n", JDH_VERSION, lat.ver);
    /* 1. 파일 목록 (jdh-latest.txt 에 적힌 크기 · SHA-256 과 같아야 함) */
    char *mu = updUrl(lat.ver, "jdh-manifest.txt"); MemSink mm = { NULL, 0, 0, 64u << 20 }; UMan man; char sh[65];
    if (!fetch(mu, 0, 0, 30000, memSink, &mm, err, sizeof err) || !mm.b) die("파일 목록을 받지 못했습니다 — %s", err);
    shaMem(mm.b, mm.n, sh);
    if (mm.n != lat.msize || strcmp(sh, lat.msha)) die("파일 목록이 손상되었습니다 (SHA-256 이 다름) — 아무것도 바꾸지 않았습니다");
    char *mtext = xalloc(mm.n + 1); memcpy(mtext, mm.b, mm.n + 1);
    if (!manParse((char *)mm.b, &man) || strcmp(man.ver, lat.ver) || !man.n) die("파일 목록을 읽을 수 없습니다 — 아무것도 바꾸지 않았습니다");
    qsort(man.f, man.n, sizeof(UFile), cmpUPath);
    for (int i = 1; i < man.n; i++) if (!strcmp(man.f[i].path, man.f[i - 1].path)) die("파일 목록에 같은 경로가 두 번 있습니다 — 아무것도 바꾸지 않았습니다");
    /* 2. 바꿀 파일 정하기
     *    새 버전: 변경 목록 (jdh-changes.txt) — 지금 버전보다 뒤에 바뀐 파일 (설치된 것과 SHA-256 이 다를 때) · 없거나 크기가 다른 파일만
     *    같은 버전 · --repair · 변경 목록을 못 쓰면: 설치된 파일을 모두 크기 · SHA-256 으로 대조 (무결성 검사) */
    UChgs chg; int useChg = 0; memset(&chg, 0, sizeof chg);
    if (vc > 0 && !repair) {
        char *cu = updUrl(lat.ver, "jdh-changes.txt"); MemSink cm = { NULL, 0, 0, 64u << 20 }; char e2[256] = "";
        if (fetch(cu, 0, 0, 30000, memSink, &cm, e2, sizeof e2) && cm.b && chgParse((char *)cm.b, &chg)
            && !strcmp(chg.ver, lat.ver) && chg.msize == lat.msize && !strcmp(chg.msha, lat.msha)) { useChg = 1; qsort(chg.c, chg.n, sizeof(UChg), cmpUChg); }
        else printf("  변경 목록을 쓰지 못해 설치된 파일을 모두 검사합니다 (%s)\n", e2[0] ? e2 : "목록이 맞지 않음");
        free(cu);
    }
    int need = 0; uint64_t total = 0;
    if (useChg) printf("  변경 목록으로 %s 뒤에 바뀐 파일을 고릅니다…\n", JDH_VERSION);
    else printf("  설치된 파일 %d개를 검사합니다…\n", man.n);
    fflush(stdout);
    uint64_t seen = 0, all = 0; for (int i = 0; i < man.n; i++) all += man.f[i].size;
    updP("check", 0, all);
    for (int i = 0; i < man.n; i++) {
        UFile *f = &man.f[i]; char *p = fmtdup("%s/%s", root, f->path); char cur[65];
        if (!isFile(p) || fileSize(p) != f->size) f->need = 1;
        else if (useChg) { UChg *c = chgFind(&chg, f->path, 0); f->need = (!c || verCmp(c->ver, JDH_VERSION) > 0) && !(shaFile(p, cur, NULL) && !strcmp(cur, f->sha)); }
        else f->need = !(shaFile(p, cur, NULL) && !strcmp(cur, f->sha));
        if (f->need) { need++; total += f->size; }
        free(p); updP("check", seen += f->size, all);
    }
    char *lmp = fmtdup("%s/jdh-manifest.txt", root);
    if (!need) {
        int gone = 0;
        for (int i = 0; useChg && i < chg.n; i++) if (chg.c[i].gone && verCmp(chg.c[i].ver, JDH_VERSION) > 0) { char *p = fmtdup("%s/%s", root, chg.c[i].path); if (!remove(p)) gone++; free(p); }
        if (vc) writeAll(lmp, mtext, strlen(mtext));
        if (useChg) printf("✔ 바꿀 파일이 없습니다 (%s · 변경 목록 기준%s)\n", lat.ver, gone ? " · 지운 파일 있음" : "");
        else printf("✔ 최신 버전이고 파일이 모두 온전합니다 (%s)\n", lat.ver);
        updP("done", 0, 0); return 0;
    }
    printf("  %s: 파일 %d개 · %.1f MB\n", vc ? "바뀐 것" : "손상되었거나 없는 것", need, total / 1048576.0);
    if (!yes) {
        printf("%s [y/N] ", vc ? "업데이트하시겠습니까?" : "고치시겠습니까?"); fflush(stdout);
        char ans[16]; if (!fgets(ans, sizeof ans, stdin) || (ans[0] != 'y' && ans[0] != 'Y')) { puts("그만두었습니다 — 아무것도 바꾸지 않았습니다"); return 0; }
    }
    /* 3. 받기: 다른 파일만 · 묶음에서 그 자리만 (가까이 붙은 것은 한 번에) → 임시 폴더 */
    char *stage = fmtdup("%s/.jdh-update", root); rmTree(stage); mkdirs(stage);
    qsort(man.f, man.n, sizeof(UFile), cmpUPack);
    uint64_t done = 0; int lastPct = -1; updP("get", 0, total);
    for (int i = 0; i < man.n; i++) if (man.f[i].need && !man.f[i].size) { char *sp = stagePath(stage, &man.f[i]); char *sl = strrchr(sp, '/'); *sl = 0; mkdirs(sp); *sl = '/'; writeAll(sp, "", 0); free(sp); }   /* 빈 파일 */
    for (int i = 0; i < man.n; ) {
        UFile *f = &man.f[i];
        if (!f->need) { i++; continue; }
        if (!f->size) { i++; continue; }
        int j = i + 1; uint64_t end = f->off + f->size;
        for (int k = j; k < man.n && !strcmp(man.f[k].pack, f->pack); k++) {
            if (!man.f[k].need || !man.f[k].size) continue;
            if (man.f[k].off < end || man.f[k].off - end > UPD_GAP) break;
            end = man.f[k].off + man.f[k].size; j = k + 1;
        }
        CutSink cs = { man.f, i, j, f->off, NULL, stage, &done, total, lastPct };
        char *pu = updUrl(lat.ver, f->pack);
        int ok = fetch(pu, f->off, end - f->off, 30000, cutSink, &cs, err, sizeof err);
        if (cs.out) fclose(cs.out);
        lastPct = cs.lastPct;
        if (!ok) { putchar('\n'); rmTree(stage); die("받지 못했습니다 (%s) — %s · 아무것도 바꾸지 않았습니다", f->pack, err); }
        free(pu); i = j;
    }
    if (!UPD_PROG) printf("\r  받는 중… 100%%\n");
    /* 4. 받은 파일 검사 — 하나라도 틀리면 아무것도 바꾸지 않음 */
    uint64_t chk = 0; updP("verify", 0, total);
    for (int i = 0; i < man.n; i++) {
        UFile *f = &man.f[i]; if (!f->need) continue;
        char *sp = stagePath(stage, f); char cur[65]; uint64_t sz = 0;
        if (!shaFile(sp, cur, &sz) || sz != f->size || strcmp(cur, f->sha)) { rmTree(stage); die("받은 파일이 손상되었습니다 (SHA-256 이 다름): %s — 아무것도 바꾸지 않았습니다", f->path); }
        free(sp); updP("verify", chk += f->size, total);
    }
    if (UPD_PROG) {
        char go[16]; updP("ready", 0, 0);
        if (!fgets(go, sizeof go, stdin) || strncmp(go, "go", 2)) { rmTree(stage); return 3; }
        updP("apply", 0, (uint64_t)need);
    }
    /* 5. 바꾸기: 원래 파일을 옆으로 치우고 새 파일을 넣음 (쓰는 중인 실행 파일도 됨) · 실패하면 되돌림 */
    int applied = 0, fail = -1;
    for (int i = 0; i < man.n && fail < 0; i++) {
        UFile *f = &man.f[i]; if (!f->need) continue;
        char *tp = fmtdup("%s/%s", root, f->path), *old = fmtdup("%s.old-jdh", tp), *sp = stagePath(stage, f);
        char *sl = strrchr(tp, '/'); *sl = 0; mkdirs(tp); *sl = '/';
        remove(old);
        int had = isFile(tp);
        if (had && rename(tp, old)) fail = i;
        else if (rename(sp, tp)) { if (had) rename(old, tp); fail = i; }
        else { f->need = had ? 2 : 3; applied++; updP("apply", (uint64_t)applied, (uint64_t)need); }   /* 2 = 바꿈 (옛 파일이 옆에 있음) · 3 = 새로 넣음 */
        free(tp); free(old); free(sp);
    }
    if (fail >= 0) {
        for (int i = 0; i < man.n; i++) {
            UFile *f = &man.f[i]; if (f->need < 2) continue;
            char *tp = fmtdup("%s/%s", root, f->path), *old = fmtdup("%s.old-jdh", tp);
            remove(tp); if (f->need == 2) rename(old, tp);
            free(tp); free(old);
        }
        rmTree(stage);
        die("파일을 바꾸지 못했습니다: %s — 되돌렸습니다 (JawBreaker Dev. 나 jdh 가 그 파일을 쓰고 있으면 닫고 다시 해 보세요)", man.f[fail].path);
    }
    for (int i = 0; i < man.n; i++) if (man.f[i].need == 2) { char *old = fmtdup("%s/%s.old-jdh", root, man.f[i].path); remove(old); free(old); }
    rmTree(stage);
    /* 6. 새 버전에서 없어진 파일 지우기 (지난 목록에는 있고 새 목록에는 없는 것) · 새 목록을 기억 */
    size_t ol; unsigned char *ot = readAll(lmp, &ol); UMan om; int gone = 0;
    qsort(man.f, man.n, sizeof(UFile), cmpUPath);
    if (ot && manParse((char *)ot, &om)) for (int i = 0; i < om.n; i++) {
        if (bsearch(&om.f[i], man.f, man.n, sizeof(UFile), cmpUPath)) continue;
        char *p = fmtdup("%s/%s", root, om.f[i].path); if (!remove(p)) gone++; free(p);
    }
    for (int i = 0; useChg && i < chg.n; i++) {   /* 변경 목록의 지워진 파일 (지금 버전보다 뒤에 지운 것 · 새 목록에 없는 것만) */
        if (!chg.c[i].gone || verCmp(chg.c[i].ver, JDH_VERSION) <= 0) continue;
        UFile key; memset(&key, 0, sizeof key); key.path = chg.c[i].path;
        if (bsearch(&key, man.f, man.n, sizeof(UFile), cmpUPath)) continue;
        char *p = fmtdup("%s/%s", root, chg.c[i].path); if (!remove(p)) gone++; free(p);
    }
    writeAll(lmp, mtext, strlen(mtext));
#ifdef _WIN32
    if (vc) {   /* Windows 「앱」 목록의 버전 · 이름 (설치 프로그램이 만든 열쇠가 있을 때만) */
        HKEY k; wchar_t wv[32]; MultiByteToWideChar(CP_UTF8, 0, lat.ver, -1, wv, 32);
        if (!RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{6B1E6C0E-5E0B-4B1B-9C0E-4A44483D4831}_is1", 0, KEY_SET_VALUE, &k)) {
            RegSetValueExW(k, L"DisplayVersion", 0, REG_SZ, (const BYTE *)wv, (DWORD)((wcslen(wv) + 1) * sizeof(wchar_t)));
            wchar_t nm[64]; swprintf(nm, 64, L"%ls", L"JawBreaker Development");   /* 이름만 (버전은 DisplayVersion 칸) */
            RegSetValueExW(k, L"DisplayName", 0, REG_SZ, (const BYTE *)nm, (DWORD)((wcslen(nm) + 1) * sizeof(wchar_t)));
            RegCloseKey(k);
        }
    }
#endif
    if (vc) printf("✔ 업데이트했습니다: %s → %s (파일 %d개", JDH_VERSION, lat.ver, applied);
    else printf("✔ 고쳤습니다: %s (파일 %d개", lat.ver, applied);
    if (gone) printf(" · 지운 것 %d개", gone);
    puts(")"); updP("done", 0, 0);
    return 0;
}
/* ---------- PortBreaker (jdh port · 0.9.2) — 공유기 포트 포워딩 (UPnP) · 진단 · Windows 방화벽 규칙 ----------
 *   코어는 runtime/src/upnp.c (서버 자동 열기 "upnp": true · Locmitt 와 같은 코드)
 *   jdh port [check] [포트] [tcp|udp]  진단 · open · close · list · firewall · router */
#include "../runtime/src/upnp.h"
#ifdef PB_STANDALONE
#define PBC "PortBreaker"   /* 따로 받는 PortBreaker.exe (jdh 없이 · 마인크래프트 서버 등) */
#else
#define PBC "jdh port"
#endif
static volatile int PB_STOP;
#ifdef _WIN32
static BOOL WINAPI pbCtrl(DWORD t) { (void)t; PB_STOP = 1; return TRUE; }
static DWORD WINAPI pbStdin(LPVOID a) { (void)a; HANDLE h = GetStdHandle(STD_INPUT_HANDLE); char b[256]; DWORD got; while (ReadFile(h, b, sizeof b - 1, &got, NULL) && got) { b[got] = 0; if (strstr(b, "stop")) break; } PB_STOP = 1; return 0; }
#else
#include <signal.h>
#include <poll.h>
static void pbSig(int s) { (void)s; PB_STOP = 1; }
#endif
static int pbDefPort(void) {   /* 이 폴더의 serverSettings.json 의 port · 없으면 7000 */
    size_t n; unsigned char *t = readAll("serverSettings.json", &n); int port = 7000;
    if (t) { const char *e; int ln; const char *s = (const char *)t; if (n >= 3 && t[0] == 0xEF && t[1] == 0xBB && t[2] == 0xBF) s += 3; JV *v = jparse(s, &e, &ln); JV *p = jget(v, "port"); if (p && p->k == J_NUM && p->num >= 1 && p->num <= 65535) port = (int)p->num; free(t); }
    return port;
}
static int pbFirewallHas(const char *proto, int port) {
#ifdef _WIN32
    char c[200]; snprintf(c, sizeof c, "netsh advfirewall firewall show rule name=\"PortBreaker %s %d\" >nul 2>nul", proto, port); return system(c) == 0;
#else
    (void)proto; (void)port; return -1;
#endif
}
static void pbDesc(char *out, int n) {   /* 공유기 목록에 보일 이름: JawBreaker:<프로젝트> (XML 에 넣을 수 있게 <>&" 는 뺌) */
    char *nm = isFile("project.jbs") ? projName(".") : NULL; snprintf(out, (size_t)n, "JawBreaker:%s", nm ? nm : "PortBreaker"); free(nm);
    for (char *q = out; *q; q++) if (strchr("<>&\"'", *q)) *q = '_';
}
static int pbFind(PbGw *g, int quiet) { char why[200]; if (pb_find(g, why, sizeof why)) return 1; if (!quiet) fprintf(stderr, "✖ %s\n", why); return 0; }
static int cmdPortCheck(int port, const char *proto) {
    PbGw g; char why[200], ext[64] = "", pub[64] = "", gw[64] = ""; PbEntry e; int found = pb_find(&g, why, sizeof why), have = 0;
    printf("PortBreaker — 포트 %d (%s)\n", port, proto);
    if (found) { snprintf(gw, sizeof gw, "%s", g.gw); pb_extip(&g, ext, sizeof ext); have = pb_get(&g, proto, port, &e); }
    else pb_gateway(gw, sizeof gw);
    char lan[64] = ""; if (found && g.lan[0]) snprintf(lan, sizeof lan, "%s", g.lan);
    int stun = pb_stun(PB_STUN, pub, sizeof pub);
    printf("  이 PC 의 주소          %s\n", lan[0] ? lan : "(모름)");
    printf("  공유기                 %s%s\n", gw[0] ? gw : "(모름)", found ? "  · UPnP 켜짐" : "");
    if (!found) printf("  ✖ %s\n", why);
    if (found) printf("  공유기의 바깥 주소     %s\n", ext[0] ? ext : "(공유기가 알려 주지 않음)");
    printf("  공인 주소 (STUN)       %s\n", stun ? pub : "(알 수 없음 — 인터넷에 연결되지 않았거나 STUN 이 막힘)");
    int fw = pbFirewallHas(proto, port);
    if (fw >= 0) printf("  방화벽 규칙            %s\n", fw ? "있음 (PortBreaker 규칙)" : "없음 — 서버를 처음 열 때 Windows 가 묻거나 막을 수 있음 · " PBC " firewall 로 추가");
#ifndef _WIN32
    printf("  방화벽                 리눅스는 직접 확인 — " PBC " firewall %d 이 명령을 알려 줌%s\n", port, port < 1024 ? " · ⚠ 1024 아래 포트는 root 권한 필요" : "");
#endif
    if (found) { if (have) printf("  공유기에 열린 포트     있음 → %s:%d%s%s (%s)\n", e.client, e.in, e.lease ? "" : " · 영구", e.enabled ? "" : " · 꺼짐", e.desc); else printf("  공유기에 열린 포트     없음\n"); }
    printf("\n");
    int ek = pb_ip_kind(ext), pk = pb_ip_kind(pub), lk = pb_ip_kind(lan);
    if (!stun && !found) { printf("✖ 인터넷 연결을 확인할 수 없습니다 (STUN 도 공유기도 응답 없음)\n"); return 1; }
    if (lk == 0 && stun && !strcmp(lan, pub)) { printf("✔ 이 PC 가 공인 주소를 직접 가집니다 (공유기 없음) — 포워딩은 필요 없고 방화벽만 열면 됩니다\n   인터넷 주소: ws://%s:%d\n", pub, port); return 0; }
    if (found && ek == 2) { printf("✖ 통신사 NAT (CGNAT) — 공유기의 바깥 주소 %s 이(가) 100.64.x.x 대역입니다.\n   포워딩해도 인터넷에서 들어올 수 없습니다. 통신사에 공인 IP 를 요청하거나, 같은 네트워크에서만 쓰십시오.\n", ext); return 1; }
    if (found && ek == 1) { printf("✖ 이중 공유기 — 공유기의 바깥 주소 %s 이(가) 사설 주소입니다 (공유기 앞에 또 공유기 · 모뎀).\n   앞쪽 공유기에서도 같은 포트를 이 공유기 (%s) 로 포워딩하거나, 앞쪽을 브리지 모드로 바꾸십시오.\n", ext, ext); return 1; }
    if (found && ek == 0 && stun && strcmp(ext, pub)) { printf("⚠ 공유기의 바깥 주소 (%s) 와 공인 주소 (%s) 가 다릅니다 — 공유기 바깥에 또 NAT 가 있습니다 (통신사 NAT · 회사 · 학교 망).\n   포워딩해도 인터넷에서 들어오지 못할 가능성이 큽니다.\n", ext, pub); return 1; }
    if (stun && pk == 2) { printf("✖ 통신사 NAT (CGNAT) — 공인 주소가 100.64.x.x 입니다. 포워딩으로는 들어올 수 없습니다.\n"); return 1; }
    if (found && have && lan[0] && !strcmp(e.client, lan)) { printf("✔ 열려 있습니다 — 인터넷 주소: ws://%s:%d\n   정말 들어오는지는 다른 네트워크 (휴대폰 데이터 등) 에서 접속해 확인하십시오 (자기 자신으로는 확인할 수 없음).\n", ext[0] ? ext : pub, port); return 0; }
    if (found && have) { printf("⚠ 그 포트는 이미 다른 기기 (%s) 로 열려 있습니다 — 다른 포트를 쓰거나 공유기 관리 페이지 (http://%s/) 에서 정리하십시오\n", e.client, gw); return 1; }
    if (found) { printf("✔ 포워딩할 수 있습니다 — " PBC " open %d%s   (서버는 serverSettings.json 에 \"upnp\": true 로 켤 때마다 자동)\n", port, strcmp(proto, "TCP") ? " udp" : ""); return 0; }
    printf("⚠ UPnP 로 열 수 없습니다 — 공유기 관리 페이지에서 직접 포워딩하십시오:\n   주소 http://%s/  ·  내부 주소 %s  ·  포트 %d  ·  %s\n", gw[0] ? gw : "공유기 주소", lan[0] ? lan : "이 PC", port, proto);
    return 1;
}
static int cmdPortOpen(int port, const char *proto, int mode, const char *descArg) {   /* mode 0 = 2시간 · 1 = --hold · 2 = --forever */
    PbGw g; if (!pbFind(&g, 0)) { char gw[64] = ""; pb_gateway(gw, sizeof gw); fprintf(stderr, "  공유기 관리 페이지 (http://%s/) 에서 직접 포워딩하십시오 — " PBC " 로 진단\n", gw[0] ? gw : "공유기 주소"); return 1; }
    if (!g.lan[0]) { fprintf(stderr, "✖ 이 PC 의 같은 네트워크 주소를 모릅니다\n"); return 1; }
    char desc[128], why[200]; if (descArg) { snprintf(desc, sizeof desc, "%s", descArg); for (char *q = desc; *q; q++) if (strchr("<>&\"'", *q)) *q = '_'; } else pbDesc(desc, sizeof desc);
    int used = 0;
    if (!pb_add(&g, proto, port, g.lan, desc, mode == 2 ? 0 : 7200, &used, why, sizeof why)) { fprintf(stderr, "✖ %s\n", why); return 1; }
    char ext[64] = ""; pb_extip(&g, ext, sizeof ext);
    printf("✔ 공유기 (%s) 에 포트 %d (%s) 을(를) 열었습니다 → %s:%d  [%s]\n", g.gw, port, proto, g.lan, port, desc);
    if (ext[0]) printf("  인터넷 주소: %s:%d%s\n", ext, port, pb_ip_kind(ext) ? "  ⚠ 사설 · 통신사 주소 — 밖에서는 못 들어올 수 있음 (" PBC " 로 진단)" : "");
    if (mode == 2 || !used) printf("  영구로 열었습니다 — 다 쓰면 " PBC " close %d%s\n", port, strcmp(proto, "TCP") ? " udp" : "");
    else if (mode == 0) printf("  2시간 뒤 저절로 닫힙니다 (계속 열어 두기 = --hold · 영구 = --forever · 지금 닫기 = " PBC " close %d)\n", port);
    fflush(stdout);
    if (mode != 1) return 0;
#ifdef _WIN32
    SetConsoleCtrlHandler(pbCtrl, TRUE);
    int pipeIn = GetFileType(GetStdHandle(STD_INPUT_HANDLE)) == FILE_TYPE_PIPE;
    if (pipeIn) CloseHandle(CreateThread(NULL, 0, pbStdin, NULL, 0, NULL));   /* 띄운 쪽 (Dev. · 서버) 이 끝나면 파이프가 닫힘 → 닫기 */
#else
    signal(SIGINT, pbSig); signal(SIGTERM, pbSig);
    struct stat st; int pipeIn = !fstat(0, &st) && (S_ISFIFO(st.st_mode) || S_ISSOCK(st.st_mode));
#endif
    printf(pipeIn ? "  열어 두는 중 — 띄운 프로그램 (서버 · Dev.) 이 끝나면 닫습니다\n" : "  열어 두는 중 — Ctrl+C 로 끝내면 닫습니다\n"); fflush(stdout);
    time_t last = time(NULL);
    while (!PB_STOP) {
#ifdef _WIN32
        Sleep(500);
#else
        if (pipeIn) { struct pollfd pf = {0, POLLIN, 0}; if (poll(&pf, 1, 500) > 0) { char b[256]; ssize_t k = read(0, b, sizeof b - 1); if (k <= 0) break; b[k] = 0; if (strstr(b, "stop")) break; } }
        else usleep(500000);
#endif
        if (used && time(NULL) - last >= 3000) {   /* 임대 2시간 → 50분마다 다시 */
            if (!pb_add(&g, proto, port, g.lan, desc, 7200, &used, why, sizeof why)) { fprintf(stderr, "⚠ 다시 열지 못했습니다: %s\n", why); }
            last = time(NULL);
        }
    }
    (void)pipeIn;
    int ok = pb_del(&g, proto, port) || pb_del(&g, proto, port);
    if (ok) printf("✔ 포트 %d (%s) 을(를) 닫았습니다\n", port, proto); else fprintf(stderr, "⚠ 포트 %d (%s) 을(를) 닫지 못했습니다 — %s 뒤 저절로 닫힙니다 (지금 닫기 = " PBC " close %d)\n", port, proto, used ? "2시간" : "공유기를 다시 켜면", port);
    fflush(stdout); return ok ? 0 : 1;
}
static int cmdPortClose(int port, const char *proto) {
    PbGw g; if (!pbFind(&g, 0)) return 1;
    PbEntry e; if (!pb_get(&g, proto, port, &e)) { printf("  포트 %d (%s) 은(는) 공유기에 열려 있지 않습니다\n", port, proto); return 0; }
    if (!pb_del(&g, proto, port)) { fprintf(stderr, "✖ 공유기가 포트 %d 을(를) 닫아 주지 않았습니다\n", port); return 1; }
    printf("✔ 포트 %d (%s) 을(를) 닫았습니다 (%s:%d · %s)\n", port, proto, e.client, e.in, e.desc); return 0;
}
static int cmdPortList(void) {
    PbGw g; if (!pbFind(&g, 0)) return 1;
    printf("공유기 %s 에 열린 포워딩 (★ = JawBreaker 가 연 것 · 이 PC = %s)\n", g.gw, g.lan);
    int n = 0;
    for (int i = 0; i < 256; i++) {
        PbEntry e; if (!pb_entry(&g, i, &e)) break;
        int mine = !strncmp(e.desc, "JawBreaker", 10) || !strcmp(e.desc, "Locmitt");
        printf("  %s %-4s %5d → %s:%d%s%s  %s%s\n", mine ? "★" : " ", e.proto, e.ext, e.client, e.in, e.lease ? "" : " · 영구", e.enabled ? "" : " · 꺼짐", e.desc, !strcmp(e.client, g.lan) ? "  (이 PC)" : "");
        n++;
    }
    if (!n) printf("  (없음)\n");
    return 0;
}
static int cmdPortFirewall(int port, const char *proto, int remove) {
#ifdef _WIN32
    wchar_t args[300];
    if (remove) _snwprintf(args, 300, L"advfirewall firewall delete rule name=\"PortBreaker %hs %d\"", proto, port);
    else _snwprintf(args, 300, L"advfirewall firewall add rule name=\"PortBreaker %hs %d\" dir=in action=allow protocol=%hs localport=%d", proto, port, proto, port);
    args[299] = 0;
    if (!remove && pbFirewallHas(proto, port)) { printf("  방화벽 규칙 'PortBreaker %s %d' 이(가) 이미 있습니다\n", proto, port); return 0; }
    printf("  관리자 권한을 묻는 창이 뜹니다 (Windows 방화벽 규칙 %s)\n", remove ? "지우기" : "추가"); fflush(stdout);
    SHELLEXECUTEINFOW se; ZeroMemory(&se, sizeof se); se.cbSize = sizeof se; se.fMask = SEE_MASK_NOCLOSEPROCESS; se.lpVerb = L"runas"; se.lpFile = L"netsh.exe"; se.lpParameters = args; se.nShow = SW_HIDE;
    if (!ShellExecuteExW(&se) || !se.hProcess) { fprintf(stderr, "✖ 관리자 권한을 받지 못했습니다 (취소)\n"); return 1; }
    WaitForSingleObject(se.hProcess, 30000); DWORD code = 1; GetExitCodeProcess(se.hProcess, &code); CloseHandle(se.hProcess);
    if (code) { fprintf(stderr, "✖ 방화벽 규칙을 %s 못했습니다 (netsh %lu)\n", remove ? "지우지" : "만들지", (unsigned long)code); return 1; }
    printf("✔ 방화벽 규칙 'PortBreaker %s %d' 을(를) %s\n", proto, port, remove ? "지웠습니다" : "만들었습니다 (들어오는 연결 허용)"); return 0;
#else
    /* 리눅스: 관리자 권한 (sudo) 이 필요한 명령은 jdh 가 직접 돌리지 않고 알려 줌 — 배포판마다 방화벽이 다름 (ufw · firewalld · 없음) */
    char pl[8]; snprintf(pl, sizeof pl, "%s", proto); for (char *q = pl; *q; q++) *q = (char)tolower((unsigned char)*q); proto = pl;   /* ufw · firewalld 는 소문자 (tcp) */
    printf("  리눅스의 방화벽은 jdh 가 직접 바꾸지 않습니다. 쓰는 방화벽에 맞춰 아래 명령을 실행하십시오.\n");
    printf("    ufw (Ubuntu · Debian · Mint)   sudo ufw %s%d/%s\n", remove ? "delete allow " : "allow ", port, proto);
    printf("    firewalld (Fedora · RHEL)      sudo firewall-cmd --permanent --%s-port=%d/%s && sudo firewall-cmd --reload\n", remove ? "remove" : "add", port, proto);
    printf("  방화벽이 꺼져 있으면 (sudo ufw status = inactive) 따로 할 일이 없습니다.\n");
    if (port < 1024) printf("  ⚠ 1024 아래 포트는 root 권한이 있어야 열 수 있습니다 — 서버는 1024 이상 (예: 7000 · 8080) 을 쓰십시오.\n");
    return 0;
#endif
}
static int cmdPort(int argc, char **argv) {
    const char *sub = argc > 2 && !isdigit((unsigned char)argv[2][0]) ? argv[2] : "check";
    int i0 = !strcmp(sub, "check") && !(argc > 2 && !strcmp(argv[2], "check")) ? 2 : 3;
    int port = 0, mode = 0, remove = 0; const char *proto = "TCP", *desc = NULL;
    for (int i = i0; i < argc; i++) {
        const char *x = argv[i];
        if (!strcasecmp(x, "tcp")) proto = "TCP"; else if (!strcasecmp(x, "udp")) proto = "UDP";
        else if (!strcmp(x, "--hold")) mode = 1; else if (!strcmp(x, "--forever")) mode = 2; else if (!strcmp(x, "--remove")) remove = 1;
        else if (!strcmp(x, "--desc")) { if (++i >= argc) die("--desc 뒤에 글이 필요합니다"); desc = argv[i]; }
        else if (isdigit((unsigned char)x[0])) { port = atoi(x); if (port < 1 || port > 65535) die("포트는 1 ~ 65535 입니다: %s", x); }
        else die("알 수 없는 것입니다: %s (" PBC " help)", x);
    }
    if (!port) port = pbDefPort();
    if (!strcmp(sub, "check")) return cmdPortCheck(port, proto);
    if (!strcmp(sub, "open")) return cmdPortOpen(port, proto, mode, desc);
    if (!strcmp(sub, "close")) return cmdPortClose(port, proto);
    if (!strcmp(sub, "list")) return cmdPortList();
    if (!strcmp(sub, "firewall")) return cmdPortFirewall(port, proto, remove);
    if (!strcmp(sub, "router")) { PbGw g; char gw[64] = ""; if (pb_find(&g, gw, sizeof gw)) snprintf(gw, sizeof gw, "%s", g.gw); else pb_gateway(gw, sizeof gw); if (!gw[0]) { fprintf(stderr, "✖ 공유기 주소를 모릅니다\n"); return 1; } printf("http://%s/\n", gw); return 0; }
    puts("PortBreaker — 공유기 포트 포워딩 (UPnP)\n"
         "  " PBC " [포트] [tcp|udp]                 진단 (이 PC · 공유기 · 바깥 주소 · 공인 주소 · 통신사 NAT · 이중 공유기 · 방화벽) · 포트 기본 = serverSettings.json 의 port (없으면 7000)\n"
         "  " PBC " open <포트> [tcp|udp] [--hold | --forever] [--desc 이름]  공유기에 포트 열기 (2시간 · --hold = 끝낼 때까지 열어 두고 닫음 · --forever = 영구)\n"
         "  " PBC " close <포트> [tcp|udp]           닫기\n"
         "  " PBC " list                             공유기에 열린 포워딩 (★ = JawBreaker 가 연 것)\n"
         "  " PBC " firewall <포트> [tcp|udp] [--remove]  Windows 방화벽 규칙 (관리자 권한)\n"
         "  " PBC " router                           공유기 관리 페이지 주소\n"
         "  서버: serverSettings.json 에 \"upnp\": true 면 켤 때 열고 끌 때 닫음");
    return strcmp(sub, "help") ? 2 : 0;
}
#ifndef _WIN32
static int devLaunch(const char *a1, const char *a2) {   /* 리눅스 Dev. (jdh 옆 jbdev) 를 띄움 — 터미널과 떨어져 (setsid) */
    char *dev = EXEDIR ? fmtdup("%s/jbdev", EXEDIR) : xdup("jbdev");
    if (EXEDIR && access(dev, X_OK)) die("jbdev 가 없습니다: %s (리눅스 Dev. 는 0.10.1 묶음부터 들어 있습니다)", dev);
    if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) die("화면 (DISPLAY) 이 없습니다 — 바탕화면 세션에서 실행하십시오");
    pid_t p = fork(); if (p < 0) die("JawBreaker Dev. 를 열 수 없습니다");
    if (p == 0) { setsid(); if (fork() == 0) { int nul = open("/dev/null", O_RDWR); if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); }
            const char *av[4] = { dev, a1, a2, NULL }; if (!a1) av[1] = NULL; else if (!a2) av[2] = NULL; execv(dev, (char *const *)av); _exit(127); } _exit(0); }
    int st = 0; waitpid(p, &st, 0); free(dev); return 0;
}
#endif
static int cmdOpen(const char *arg) {
#ifndef _WIN32
    if (arg) { char *rp = realpath(arg, NULL); if (!rp) die("없는 경로입니다: %s", arg); devLaunch(rp, NULL); free(rp); } else devLaunch(NULL, NULL);
    printf("✔ JawBreaker Dev. 를 열었습니다\n"); return 0;
#else
    (void)arg;
    char exe[MAX_PATH]; DWORD n = GetModuleFileNameA(NULL, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) die("jdh 의 위치를 알 수 없습니다");
    char *sl = strrchr(exe, '\\'); if (sl) *sl = 0;
    char *dev = fmtdup("%s\\jbdev.exe", exe);
    if (!isFile(dev)) die("jbdev.exe 가 없습니다: %s", dev);
    if ((INT_PTR)ShellExecuteA(NULL, "open", dev, NULL, NULL, SW_SHOWNORMAL) <= 32) die("JawBreaker Dev. 를 열 수 없습니다");
    return 0;
#endif
}

/* ================= jdh plugin — JawBreaker Dev. 플러그인 (C 로 만든 DLL · sdk/jdh_plugin.h) =================
 *   new <이름> = 이름/이름.c · build <폴더> [--windows | --linux | --mac | --all] = 폴더/<폴더 이름>.dll (zig · x86_64-windows-gnu · -shared) · .so (리눅스 · cc 또는 zig · -fPIC · 0.10.1)
 *   기본 = 지금 OS 용 · install <dll | so> = 플러그인 폴더에 복사 · list */
#include "jbp.h"
#ifdef __APPLE__
int removexattr(const char *path, const char *name, int options);   /* <sys/xattr.h> (교차 컴파일 도구에 없을 때도) */
#endif
#define JDH_PLUGIN_API_NOW 2   /* = sdk/jdh_plugin.h 의 JDH_PLUGIN_API */
static int jbpPutDisk(void *ud, const char *rel, const uint8_t *d, size_t len) {
    char *p = fmtdup("%s/%s", (const char *)ud, rel);
    if (!d) { mkdirs(p); free(p); return 0; }
    char *sl = strrchr(p, '/'); if (sl) { *sl = 0; mkdirs(p); *sl = '/'; }
    FILE *f = fopen(p, "wb"); int bad = !f || (len && fwrite(d, 1, len, f) != len); if (f) fclose(f);
#ifdef __APPLE__
    removexattr(p, "com.apple.quarantine", 0);   /* 맥: 인터넷에서 받은 .jbp 의 격리 표시가 풀린 파일에 남지 않게 (.dylib 를 불러오도록) */
#endif
    free(p); return bad;
}
static void packWalk(JbpOut *o, const char *root, const char *rel, int *n) {
    char *dir = *rel ? fmtdup("%s/%s", root, rel) : xdup(root); DIR *d = opendir(dir); struct dirent *e;
    if (d) { while ((e = readdir(d))) {
        const char *nm = e->d_name;
        if (nm[0] == '.' || endsWith(nm, ".c") || endsWith(nm, ".cpp") || endsWith(nm, ".cc") || endsWith(nm, ".cxx") || endsWith(nm, ".h") || endsWith(nm, ".hpp") || endsWith(nm, ".hh") || endsWith(nm, ".o") || endsWith(nm, ".jbp") || endsWith(nm, ".pdb") || endsWith(nm, ".lib")) continue;   /* 소스 · 빌드 부산물 (.pdb · 가져오기 .lib) 은 뺌 */
        char *r = *rel ? fmtdup("%s/%s", rel, nm) : xdup(nm), *full = fmtdup("%s/%s", root, r);
        if (isDir(full)) packWalk(o, root, r, n);
        else { size_t k; unsigned char *b = readAll(full, &k); if (b) { jbpAdd(o, r, b, k); free(b); (*n)++; } }
        free(r); free(full);
    } closedir(d); }
    free(dir);
}
static char *plugDir(void) { char *d = cfgDir(), *p = fmtdup("%s/plugins", d); free(d); return p; }
/* jdh plugin build: 폴더와 그 하위 폴더의 .c · .cpp 를 모두 모음 (점으로 시작하는 폴더 · 이름은 건너뜀 · 깊이 16 까지) */
static void plSrcs(const char *d, int depth, char **srcs, int *nc, int *ncpp) {
    DIR *dd = opendir(d); struct dirent *e; if (!dd) return;
    while ((e = readdir(dd))) {
        if (e->d_name[0] == '.') continue;
        char *f = fmtdup("%s/%s", d, e->d_name);
        if (isDir(f)) { if (depth < 16) plSrcs(f, depth + 1, srcs, nc, ncpp); free(f); continue; }
        const char *x = strrchr(e->d_name, '.');
        int isC = x && !strcmp(x, ".c"), isCpp = x && (!strcmp(x, ".cpp") || !strcmp(x, ".cc") || !strcmp(x, ".cxx"));
        if (isC || isCpp) { *srcs = catf(*srcs, " -x %s \"%s\"", isC ? "c" : "c++", f); (*nc)++; *ncpp += isCpp; }
        free(f);
    }
    closedir(dd);
}
static void plJsonAdd(const char *d, const char *key, const char *nm, const char *ext) {   /* plugin.json 에 "so" · "dylib" 가 없으면 "dll" 줄 뒤에 넣음 */
    char *jp = fmtdup("%s/plugin.json", d), *k = fmtdup("\"%s\"", key); unsigned char *js = isFile(jp) ? readAll(jp, NULL) : NULL;
    if (js && !strstr((char *)js, k)) { char *q = strstr((char *)js, "\"dll\""); if (!q) q = strstr((char *)js, "\"so\""); char *e = q ? strchr(q, '\n') : NULL;
        if (e) { size_t at = (size_t)(e - (char *)js); char *nj = fmtdup("%.*s\n    \"%s\": \"%s%s\"%s", (int)at, (char *)js, key, nm, ext, e); char *c = nj + at; while (c > nj && (c[-1] == ' ' || c[-1] == '\r')) c--; if (c > nj && c[-1] != ',') { memmove(c + 1, c, strlen(c) + 1); *c = ','; }
            writeAll(jp, (unsigned char *)nj, strlen(nj)); printf("  plugin.json 에 \"%s\": \"%s%s\" 를 넣었습니다\n", key, nm, ext); free(nj); } }
    free(js); free(jp); free(k);
}
static int cmdPlugin(int argc, char **argv) {
    const char *b = argc > 2 ? argv[2] : NULL;
    if (b && !strcmp(b, "new")) {
        if (argc < 4) die("이름이 필요합니다: jdh plugin new <이름> [--cpp]");
        int cpp = 0; const char *nm = NULL;
        for (int i = 3; i < argc; i++) { if (!strcmp(argv[i], "--cpp")) cpp = 1; else if (!nm) nm = argv[i]; }
        if (!nm) die("이름이 필요합니다: jdh plugin new <이름> [--cpp]"); for (const char *q = nm; *q; q++) if (!isalnum((unsigned char)*q) && *q != '_' && *q != '-') die("플러그인 이름은 영문 · 숫자 · _ · - 만 씁니다: %s", nm);
        if (isDir(nm)) die("이미 있는 폴더입니다: %s", nm);
        mkdirs(nm); char *c = fmtdup("%s/%s.%s", nm, nm, cpp ? "cpp" : "c");
        char *src = fmtdup("/* %s — JawBreaker Dev. 플러그인 · 표준 API = API II (JDH_PLUGIN_API 2)\n"
            " *   jdh plugin build %s → %s/%s.dll · jdh plugin pack %s → .jbp (배포) · jdh plugin install %s.jbp · 설정 「중요 설정」 에서 켜고 「저장 및 재시작」\n"
            " *   헤더 jdh_plugin.h = JDH 설치 폴더의 sdk (jdh plugin build 가 찾아 줌) — 에디터는 바꿀 수 있지만 컴파일러는 바꾸지 못함\n"
            " *   보이는 글은 lang/<언어>.json 에 (ko · en · ja · zh-CN · zh-TW · {\"키\": \"글\"}) — 코드에는 키만 · T(L\"키\") · 없는 언어는 en → ko → 키 */\n"
            "#include \"jdh_plugin.h\"\n"
            "static const JdhHost *H;\n"
            "static const wchar_t *T(const wchar_t *key) { return jdhTr(H, L\"%s\", key, key); }\n"
            "%s"
            "static void hello(void *ud) { (void)ud; H->replace(L\"print(\\\"%s\\\");\"); }\n"
            "JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {\n"
            "    if (h->api < 2) return 0;   /* API II (0.9.3) */\n"
            "    H = h;\n"
            "    h->command(T(L\"MENU\"), L\"Ctrl+Alt+H\", hello, NULL);\n"
            "    h->button(L\"✦\", T(L\"BUTTON\"), hello, NULL);   /* 도구 막대 단추 (API II) */\n"
            "    h->log(T(L\"LOADED\"));\n"
            "    return 1;\n"
            "}\n"
            "JDH_PLUGIN void jdh_plugin_stop(void) {}\n", nm, nm, nm, nm, nm, nm, nm,
            cpp ? "/* C++: 같은 헤더 (JDH_PLUGIN = extern \"C\") · zig c++ 로 링크 · 예외는 Dev. 로 넘기지 말 것 (콜백 안에서 try / catch) */\n" : "",
            nm);
        writeAll(c, (unsigned char *)src, strlen(src));
        {   /* 언어 파일 — 두 언어만 만들어 둠 · 다른 언어는 같은 키로 파일을 더 넣으면 됨 */
            char *ld = fmtdup("%s/lang", nm); mkdirs(ld);
            char *ko = fmtdup("{\n  \"MENU\": \"%s: 인사 넣기\",\n  \"BUTTON\": \"인사 넣기\",\n  \"LOADED\": \"[%s] 불러왔습니다\"\n}\n", nm, nm);
            char *en = fmtdup("{\n  \"MENU\": \"%s: insert greeting\",\n  \"BUTTON\": \"Insert greeting\",\n  \"LOADED\": \"[%s] loaded\"\n}\n", nm, nm);
            char *kp = fmtdup("%s/ko.json", ld), *ep = fmtdup("%s/en.json", ld);
            writeAll(kp, (unsigned char *)ko, strlen(ko)); writeAll(ep, (unsigned char *)en, strlen(en));
            free(ko); free(en); free(kp); free(ep); free(ld);
        }
        char *jp = fmtdup("%s/plugin.json", nm), *js = fmtdup("{\n    \"id\": \"%s\",\n    \"name\": \"%s\",\n    \"version\": \"1.0\",\n    \"author\": \"\",\n    \"description\": \"\",\n    \"api\": %d,\n    \"jdhMin\": \"%s\",\n    \"dll\": \"%s.dll\",\n    \"so\": \"%s.so\",\n    \"dylib\": \"%s.dylib\"\n}\n", nm, nm, JDH_PLUGIN_API_NOW, JDH_VERSION, nm, nm, nm);
        writeAll(jp, (unsigned char *)js, strlen(js));
        printf("✔ 만들었습니다: %s · %s\n  다음: jdh plugin build %s → jdh plugin pack %s (배포용 .jbp)\n", c, jp, nm, nm); free(js); free(jp); free(src); free(c); return 0;
    }
    if (b && !strcmp(b, "build")) {
        const char *dir = argc > 3 ? argv[3] : ".";
        if (!isDir(dir)) die("폴더가 없습니다: %s", dir);
        char full[4096]; const char *d = dir;
#ifdef _WIN32
        if (_fullpath(full, dir, sizeof full)) d = full;
#else
        if (realpath(dir, full)) d = full;
#endif
        const char *nm = baseName(d); if (!*nm) die("폴더 이름을 알 수 없습니다: %s", dir);
        int tWin = 0, tLin = 0, tMac = 0; for (int i = 4; i < argc; i++) { if (!strcmp(argv[i], "--windows")) tWin = 1; else if (!strcmp(argv[i], "--linux")) tLin = 1; else if (!strcmp(argv[i], "--mac")) tMac = 1; else if (!strcmp(argv[i], "--all")) tWin = tLin = tMac = 1; }
#ifdef _WIN32
        if (!tWin && !tLin && !tMac) tWin = 1;
#elif defined(__APPLE__)
        if (!tWin && !tLin && !tMac) tMac = 1;
#else
        if (!tWin && !tLin && !tMac) tLin = 1;   /* 리눅스에서는 리눅스 Dev. 용 .so */
#endif
        char *sdk = sdkDir(), *zig = zigCmd();
        char *srcs = strdup(""); int nc = 0, ncpp = 0; plSrcs(d, 0, &srcs, &nc, &ncpp);   /* 하위 폴더까지 (점으로 시작하는 폴더 제외) */
        if (!nc) die("%s 에 .c · .cpp 파일이 없습니다", dir);
        printf("  플러그인 빌드: %s (소스 %d개%s)\n", nm, nc, ncpp ? " · C++" : "");
        if (tWin) {   /* C · C++ 공용: C++ 파일이 하나라도 있으면 zig c++ 로 링크 (libc++ 를 DLL 안에) · 파일마다 -x c / -x c++ 라 .c 는 C 로 컴파일됨 */
            char *out = fmtdup("%s/%s.dll", d, nm);
            char *cmd = fmtdup("%s %s -target x86_64-windows-gnu -shared -O2 -I \"%s\" -o \"%s\"%s", zig, ncpp ? "c++" : "cc", sdk, out, srcs); cmd = catf(cmd, " -x none");
            cmd = catf(cmd, " -luser32 -lgdi32 -lcomctl32 -lshell32 -lole32");
            if (run(cmd)) die("빌드하지 못했습니다 (위의 컴파일러 오류를 보십시오)");
            printf("✔ 만들었습니다: %s (Windows Dev.)\n", out); free(cmd); free(out);
        }
        if (tLin) {   /* 리눅스 Dev.: 리눅스에서는 cc (없으면 zig) · Windows 에서는 zig 로 x86_64-linux-gnu */
            char *out = fmtdup("%s/%s.so", d, nm), *cmd;
#ifdef _WIN32
            int sysCc = 0;
#else
            int sysCc = system(ncpp ? "command -v c++ >/dev/null 2>&1" : "command -v cc >/dev/null 2>&1") == 0;
#endif
            if (sysCc) cmd = fmtdup("%s -shared -fPIC -O2 -I \"%s\" -o \"%s\"%s -x none", ncpp ? "c++" : "cc", sdk, out, srcs);
            else cmd = fmtdup("%s %s -target x86_64-linux-gnu -shared -fPIC -O2 -I \"%s\" -o \"%s\"%s -x none", zig, ncpp ? "c++" : "cc", sdk, out, srcs);
            if (run(cmd)) die("빌드하지 못했습니다 (위의 컴파일러 오류를 보십시오)");
            printf("✔ 만들었습니다: %s (리눅스 Dev.)\n", out); free(cmd); free(out);
            plJsonAdd(d, "so", nm, ".so");
        }
        if (tMac) {   /* 맥 Dev. 용 (미리): zig 로 arm64 (Apple Silicon) — zig 가 ad-hoc 서명을 넣음 */
            char *out = fmtdup("%s/%s.dylib", d, nm), *cmd = fmtdup("%s %s -target aarch64-macos -shared -fPIC -O2 -I \"%s\" -o \"%s\"%s -x none", zig, ncpp ? "c++" : "cc", sdk, out, srcs);
            if (run(cmd)) die("빌드하지 못했습니다 (위의 컴파일러 오류를 보십시오)");
            printf("✔ 만들었습니다: %s (맥 Dev. · arm64)\n", out); free(cmd); free(out); plJsonAdd(d, "dylib", nm, ".dylib");
        }
        printf("  다음: jdh plugin pack \"%s\" (배포용 .jbp · 만든 OS 용 파일을 함께 담음) · jdh plugin install <.jbp>\n", dir); free(srcs); free(sdk); free(zig); return 0;
    }
    if (b && !strcmp(b, "pack")) {   /* 폴더 → <id>.jbp (plugin.json · DLL · 그 밖의 파일 · 폴더 — 소스 · .o · .pdb · .lib 는 뺌) */
        const char *dir = argc > 3 && argv[3][0] != '-' ? argv[3] : "."; const char *out = NULL;
        for (int i = 3; i < argc - 1; i++) if (!strcmp(argv[i], "-o")) out = argv[i + 1];
        char *jp = fmtdup("%s/plugin.json", dir); if (!isFile(jp)) die("plugin.json 이 없습니다: %s (jdh plugin new 가 만들어 줍니다)", jp);
        unsigned char *js = readAll(jp, NULL); JbpInfo in; char err[300];
        if (jbpInfoParse((const char *)js, &in, err, sizeof err)) die("%s", err);
        char *dp = fmtdup("%s/%s", dir, in.dll[0] ? in.dll : in.so[0] ? in.so : in.dylib), *sp = in.so[0] ? fmtdup("%s/%s", dir, in.so) : NULL, *yp = in.dylib[0] ? fmtdup("%s/%s", dir, in.dylib) : NULL;
        int hasD = in.dll[0] && isFile(dp), hasS = sp && isFile(sp), hasY = yp && isFile(yp); free(yp);
        if (!hasD && !hasS && !hasY) die("DLL · .so · .dylib 가 없습니다: %s (먼저 jdh plugin build %s)", dp, dir);
        if (in.dylib[0] && !hasY) printf("※ 맥용 .dylib 가 없습니다: jdh plugin build %s --mac\n", dir);
        if (in.dll[0] && !hasD) printf("※ Windows 용 DLL 이 없습니다 (리눅스 Dev. 에서만 돎): jdh plugin build %s --windows\n", dir);
        if (in.so[0] && !hasS) printf("※ 리눅스용 .so 가 없습니다 (Windows Dev. 에서만 돎): jdh plugin build %s --linux\n", dir);
        free(sp);
        JbpOut o; memset(&o, 0, sizeof o); int n = 0; packWalk(&o, dir, "", &n);
        size_t len; uint8_t *z = jbpEnd(&o, &len); char *op = out ? xdup(out) : fmtdup("%s.jbp", in.id);
        if (jbpCheck(z, len, &in, JDH_PLUGIN_API_NOW, err, sizeof err)) die("만든 묶음이 맞지 않습니다: %s", err);
        writeAll(op, z, len); printf("✔ 만들었습니다: %s (파일 %d개 · %zu 바이트 · id %s · %s %s)\n  설치: jdh plugin install %s\n", op, n, len, in.id, in.name, in.version, op);
        free(z); free(op); free(dp); free(js); free(jp); return 0;
    }
    if (b && !strcmp(b, "install") && argc > 3 && strlen(argv[3]) > 4 && !strcmp(argv[3] + strlen(argv[3]) - 4, ".jbp")) {   /* .jbp = 묶음 → plugins/<id>/ */
        const char *f = argv[3]; int yes = 0; for (int i = 4; i < argc; i++) if (!strcmp(argv[i], "--yes")) yes = 1;
        size_t n; unsigned char *z = isFile(f) ? readAll(f, &n) : NULL; if (!z) die("파일이 없습니다: %s", f);
        JbpInfo in; char err[300]; if (jbpCheck(z, n, &in, JDH_PLUGIN_API_NOW, err, sizeof err)) die("%s: %s", f, err);
        printf("플러그인: %s (%s)  버전 %s%s%s\n", in.name, in.id, in.version[0] ? in.version : "-", in.author[0] ? " · 만든 사람 " : "", in.author);
        if (in.desc[0]) printf("  %s\n", in.desc);
        if (in.jdhMin[0] || in.jdhMax[0]) printf("  지원하는 Dev. 판: %s ~ %s\n", in.jdhMin, in.jdhMax);
        if (jbpVerFit(&in, JDH_VERSION)) printf("\n※ 이 플러그인은 이 판 (%s) 을 지원하지 않습니다 — 설치해도 Dev. 가 불러오지 않습니다\n", JDH_VERSION);
        printf("\n" JBP_WARN_KO "\n");
        if (!yes) { char a[16]; printf("설치하겠습니까? (y/n) "); fflush(stdout); if (!fgets(a, sizeof a, stdin) || (a[0] != 'y' && a[0] != 'Y')) { printf("설치하지 않았습니다\n"); free(z); return 1; } }
        char *pd = plugDir(), *to = fmtdup("%s/%s", pd, in.id); mkdirs(pd);
        int up = isDir(to), staged = 0; if (up) rmTree(to);
        if (isDir(to)) {   /* Dev. 가 불러와 DLL 이 잠김 → _new 에 받아 두고 Dev. 를 다시 열 때 바꿈 */
            char *nd = fmtdup("%s/_new", pd); mkdirs(nd); free(to); to = fmtdup("%s/_new/%s", pd, in.id); free(nd);
            if (isDir(to)) rmTree(to);
            staged = 1;
        }
        mkdirs(to); if (jbpExtract(z, n, jbpPutDisk, to, err, sizeof err)) die("%s", err);
        if (staged) printf("✔ 새 판을 받았습니다: %s\n  JawBreaker Dev. 가 쓰는 중이라 Dev. 를 다시 열면 바뀝니다\n", to);
#ifdef _WIN32
        else printf("✔ %s: %s\n  JawBreaker Dev. 의 설정 → 기능 → 「중요 설정」 → 「플러그인 적용」 에서 켜면 다음에 열 때부터 불러옵니다 (이미 켜 둔 것은 그대로)\n", up ? "새 판으로 바꿨습니다" : "설치했습니다", to);
#else
        else printf("✔ %s: %s\n  JawBreaker Dev. (리눅스) 의 설정 메뉴 → 「플러그인: %s」 를 켜면 다음에 열 때부터 불러옵니다 (이미 켜 둔 것은 그대로)%s\n", up ? "새 판으로 바꿨습니다" : "설치했습니다", to, in.name, in.so[0] ? "" : "\n※ 이 묶음에는 리눅스용 .so 가 없습니다 (Windows Dev. 전용)");
#endif
        free(to); free(pd); free(z); return 0;
    }
    if (b && !strcmp(b, "install")) {
        if (argc < 4) die("파일이 필요합니다: jdh plugin install <파일.jbp | 파일.dll | 파일.so>");
        const char *f = argv[3]; size_t L = strlen(f);
        if (((L < 5 || strcmp(f + L - 4, ".dll")) && (L < 4 || strcmp(f + L - 3, ".so"))) || !isFile(f)) die(".dll · .so 파일이 아닙니다: %s", f);
        char *pd = plugDir(); mkdirs(pd); char *to = fmtdup("%s/%s", pd, baseName(f)); copyFile(f, to);
        printf("✔ 넣었습니다: %s\n  JawBreaker Dev. 의 설정 창 「중요 설정」 에서 켜면 다음에 열 때부터 불러옵니다 (격리 없음 — 믿을 수 있는 것만)\n", to); free(to); free(pd); return 0;
    }
    if (b && !strcmp(b, "list")) {
        char *pd = plugDir(); printf("플러그인 폴더: %s\n", pd); int n = 0; DIR *dd = opendir(pd); struct dirent *e;
        if (dd) { while ((e = readdir(dd))) { size_t L = strlen(e->d_name); if ((L > 4 && !strcmp(e->d_name + L - 4, ".dll")) || (L > 3 && !strcmp(e->d_name + L - 3, ".so"))) { printf("  %s\n", e->d_name); n++; }
            else if (e->d_name[0] != '.' && e->d_name[0] != '_') { char *jp = fmtdup("%s/%s/plugin.json", pd, e->d_name); unsigned char *js = isFile(jp) ? readAll(jp, NULL) : NULL;
                if (js) { JbpInfo in; char err[200]; if (!jbpInfoParse((const char *)js, &in, err, sizeof err)) printf("  %s/  — %s %s\n", e->d_name, in.name, in.version); else printf("  %s/  ✖ %s\n", e->d_name, err); n++; free(js); } free(jp); } } closedir(dd); }
        if (!n) printf("  (없음)\n"); free(pd); return 0;
    }
    die("jdh plugin new <이름> · build <폴더> [--windows | --linux | --mac | --all] · pack <폴더> [-o 파일.jbp] · install <파일.jbp | 파일.dll | 파일.so> [--yes] · list");
    return 2;
}
/* ================= jdh safe — 플러그인 안전 모드 (플러그인끼리 충돌해 Dev. 가 안 열릴 때) =================
 *   콘솔 메뉴: 목록 (켜짐 · 꺼짐) · 번호 = 켜기 / 끄기 · d 번호 = 지우기 · r = 전부 초기화 · e = 안전 모드로 Dev. 열기 (--safe = 플러그인 없이) · q = 끝
 *   jdh safe open = 메뉴 없이 바로 안전 모드로 Dev. · 항목 = 플러그인 폴더의 *.dll · 하위 폴더 (.jbp 로 설치한 것) */
typedef struct { char name[256], parent[64]; int dir, on; } SafeItem;   /* parent = plugin.json 의 부모 id (위계) */
static char *plugList(void) { char *pd = plugDir(); char *sl = strrchr(pd, '\\'); char *s2 = strrchr(pd, '/'); if (s2 > sl) sl = s2; if (sl) *sl = 0; char *r = fmtdup("%s/plugins.txt", pd); free(pd); return r; }
static int safeScan(SafeItem *it, int max) {
    char *pd = plugDir(), *lp = plugList(); size_t ln = 0; unsigned char *lb = isFile(lp) ? readAll(lp, &ln) : NULL; char *list = lb ? (char *)lb : NULL;
    int n = 0; DIR *dd = opendir(pd); struct dirent *e;
    if (dd) {
        while ((e = readdir(dd)) && n < max) {
            if (e->d_name[0] == '.' || e->d_name[0] == '_') continue;
            char *p = fmtdup("%s/%s", pd, e->d_name); int isd = isDir(p); size_t L = strlen(e->d_name); free(p);
            if (!isd && (L < 5 || strcmp(e->d_name + L - 4, ".dll"))) continue;
            SafeItem *s = &it[n]; snprintf(s->name, sizeof s->name, "%s", e->d_name); s->dir = isd; s->on = 0; s->parent[0] = 0;
            if (isd) { char *jp = fmtdup("%s/%s/plugin.json", pd, e->d_name); size_t jn = 0; unsigned char *js = isFile(jp) ? readAll(jp, &jn) : NULL; JbpInfo in; char er[200];
                if (js && !jbpInfoParse((const char *)js, &in, er, sizeof er)) snprintf(s->parent, sizeof s->parent, "%s", in.parent); free(js); free(jp); }
            if (list) for (char *q = list; (q = strstr(q, s->name)); q += L) if ((q == list || q[-1] == '\n') && (q[L] == '\r' || q[L] == '\n' || !q[L])) { s->on = 1; break; }
            n++;
        }
        closedir(dd);
    }
    for (int i = 1; i < n; i++) for (int j = i; j > 0 && strcmp(it[j - 1].name, it[j].name) > 0; j--) { SafeItem t = it[j]; it[j] = it[j - 1]; it[j - 1] = t; }
    free(lb); free(pd); free(lp); return n;
}
static void safeSave(SafeItem *it, int n) {
    char *lp = plugList(), *b = xdup(""); for (int i = 0; i < n; i++) if (it[i].on) b = catf(b, "%s\n", it[i].name);
    writeAll(lp, (unsigned char *)b, strlen(b)); free(b); free(lp);
}
static int safeOpenDev(void) {
#ifdef _WIN32
    char exe[MAX_PATH]; DWORD n = GetModuleFileNameA(NULL, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) die("jdh 의 위치를 알 수 없습니다");
    char *sl = strrchr(exe, '\\'); if (sl) *sl = 0;
    char *dev = fmtdup("%s\\jbdev.exe", exe);
    if (!isFile(dev)) die("jbdev.exe 가 없습니다: %s", dev);
    if ((INT_PTR)ShellExecuteA(NULL, "open", dev, "--safe", NULL, SW_SHOWNORMAL) <= 32) die("JawBreaker Dev. 를 열 수 없습니다");
    printf("✔ 안전 모드로 JawBreaker Dev. 를 열었습니다 (플러그인을 불러오지 않음)\n"); free(dev); return 0;
#else
    devLaunch("--safe", NULL); printf("✔ 안전 모드로 JawBreaker Dev. 를 열었습니다 (플러그인을 불러오지 않음)\n"); return 0;
#endif
}
static int safeYes(const char *q) { char b[32]; printf("%s (y/n) ", q); fflush(stdout); if (!fgets(b, sizeof b, stdin)) return 0; return b[0] == 'y' || b[0] == 'Y'; }
static int cmdSafe(int argc, char **argv) {
    if (argc > 2 && !strcmp(argv[2], "open")) return safeOpenDev();
    char *pd = plugDir(); SafeItem it[128];
    printf("JawBreaker Dev. 안전 모드\n  플러그인끼리 충돌해 Dev. 가 열리지 않거나 이상할 때 씁니다. 여기서 끄거나 지운 뒤 Dev. 를 엽니다.\n  플러그인 폴더: %s\n  (먼저 JawBreaker Dev. 를 모두 닫으십시오 — 열린 동안에는 DLL 을 지울 수 없습니다)\n", pd);
    for (;;) {
        int n = safeScan(it, 128);
        printf("\n");
        if (!n) printf("  (설치된 플러그인이 없습니다)\n");
        for (int i = 0; i < n; i++) printf("  %2d. [%s] %s%s%s%s%s\n", i + 1, it[i].on ? "켜짐" : "꺼짐", it[i].name, it[i].dir ? "/" : "", it[i].parent[0] ? "  (부모 " : "", it[i].parent, it[i].parent[0] ? ")" : "");
        printf("\n  번호 = 켜기 / 끄기 · a = 모두 끄기 · d 번호 = 지우기 · r = 전부 초기화 (모두 지움) · e = 안전 모드로 Dev. 열기 · q = 끝\n> "); fflush(stdout);
        char b[64]; if (!fgets(b, sizeof b, stdin)) break;
        char *c = b; while (*c == ' ') c++; size_t L = strlen(c); while (L && (c[L - 1] == '\n' || c[L - 1] == '\r' || c[L - 1] == ' ')) c[--L] = 0;
        if (!*c) continue;
        if (!strcmp(c, "q")) break;
        if (!strcmp(c, "e")) { free(pd); return safeOpenDev(); }
        if (!strcmp(c, "a")) { for (int i = 0; i < n; i++) it[i].on = 0; safeSave(it, n); printf("✔ 모두 껐습니다\n"); continue; }
        if (!strcmp(c, "r")) {
            if (!safeYes("설치한 플러그인을 모두 지우고 켜진 목록도 비웁니다. 되돌릴 수 없습니다. 진행하겠습니까?")) continue;
            int bad = 0; for (int i = 0; i < n; i++) { char *p = fmtdup("%s/%s", pd, it[i].name); if (it[i].dir) rmTree(p); else remove(p); if (isFile(p) || isDir(p)) { printf("✖ 지우지 못했습니다 (Dev. 가 열려 있습니까?): %s\n", it[i].name); bad = 1; } free(p); }
            { char *dd = fmtdup("%s/_docs", pd); rmTree(dd); free(dd); }
            safeSave(it, 0); printf(bad ? "✖ 일부를 지우지 못했습니다\n" : "✔ 전부 초기화했습니다\n"); continue;
        }
        if (c[0] == 'd') { int k = atoi(c + 1); if (k < 1 || k > n) { printf("✖ 번호가 없습니다\n"); continue; }
            char q[400]; snprintf(q, sizeof q, "'%s' 을(를) 지우겠습니까?", it[k - 1].name); if (!safeYes(q)) continue;
            char *p = fmtdup("%s/%s", pd, it[k - 1].name); if (it[k - 1].dir) rmTree(p); else remove(p);
            if (isFile(p) || isDir(p)) printf("✖ 지우지 못했습니다 (Dev. 가 열려 있습니까?): %s\n", it[k - 1].name);
            else { it[k - 1].on = 0; safeSave(it, n); printf("✔ 지웠습니다: %s\n", it[k - 1].name); }
            free(p); continue; }
        { int k = atoi(c); if (k < 1 || k > n) { printf("✖ 알 수 없는 입력입니다: %s\n", c); continue; }
          it[k - 1].on = !it[k - 1].on;
          for (int g = 0; g < 8; g++) for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) if (it[i].parent[0] && !strcmp(it[i].parent, it[j].name)) {   /* 위계: 자식을 켜면 부모도 · 부모를 끄면 자식도 */
              if (it[k - 1].on && it[i].on && !it[j].on) { it[j].on = 1; printf("  부모 '%s' 도 켰습니다\n", it[j].name); }
              if (!it[j].on && it[i].on) { it[i].on = 0; printf("  자식 '%s' 도 껐습니다\n", it[i].name); } }
          safeSave(it, n); printf("✔ %s: %s\n", it[k - 1].name, it[k - 1].on ? "켰습니다" : "껐습니다"); }
    }
    free(pd); return 0;
}
static void usage(void) {
    puts("jdh " JDH_VERSION " — JawBreaker Development Helper\n"
         "\n"
         "  jdh version                      버전\n"
         "  jdh new project <이름>           빈 프로젝트 폴더 만들기\n"
         "  jdh new server <이름> [jb|node|python|php]  서버 프로젝트 (server.bat · 리눅스는 server.sh 로 돎 · serverSettings.json · 이미 있는 프로젝트면 서버로 지정)\n"
         "  jdh new lib <id>                 라이브러리 틀 만들기\n"
         "  jdh lib check [폴더]             선언과 C 구현이 맞는지 검사 (컴파일해 봄)\n"
         "  jdh lib build [폴더] [-o 파일]   라이브러리 폴더를 .jbx 하나로 굽기\n"
         "  jdh lib add <.jbx> [프로젝트]    프로젝트의 lib/ 에 적용\n"
         "  jdh lib list [프로젝트]          적용된 라이브러리 보기\n"
         "  jdh lib remove <id> [프로젝트]   프로젝트에서 빼기\n"
         "  jdh build exe [프로젝트] [-o 파일] [--console]  Windows 실행 파일 만들기 (라이브러리 포함 · --console = 디버그 창 같이)\n"
         "  jdh check [프로젝트] [파일]      실행하지 않고 검사만 — JB · C · C++ · js · py · json · C# (오류는 ✖ 파일:줄 · 파일을 주면 그 파일만)\n"
         "  jdh lock [프로젝트]              검수가 끝난 프로젝트를 잠금 (jdh.lock: JDH 판 · 파이썬 꾸러미 · 파일마다 해시) — 하나라도 바뀌면 run · build 를 거절\n"
         "  jdh verify [프로젝트]            잠근 뒤 바뀐 파일 보기 (그대로면 0 · 바뀌었으면 1)\n"
         "  jdh build html [프로젝트] [-o 파일] [--lang ko] [--ram auto|MB]  브라우저에서 따로 여는 HTML 만들기\n"
         "  jdh build apk [프로젝트 | --html 파일 [--editor]] [-o 파일] [--label 앱 이름] [--pkg com.example.game] [--version-code N] [--version-name 1.0]\n"
         "                [--orientation auto|landscape|portrait] [--icon 그림.png] [--lang ko] [--ram auto|MB]  Android 앱 (APK) 만들기\n"
         "  jdh build aab [프로젝트] [jdh build apk 와 같은 옵션]  Google Play 에 올리는 파일 (AAB) 만들기 (같은 서명 키)\n"
         "  jdh build deck [프로젝트] [-o 파일.zip]  스팀 덱 (리눅스 실행 파일 + 전체 화면으로 켜는 run.sh)\n"
         "  jdh build switch [프로젝트] [-o 파일.nro]  닌텐도 스위치 홈브루 — devkitPro 를 먼저 설치 (정식 게임이 아님)\n"
         "  jdh build port [프로젝트] [--console switch|xbox|ps] [-o 파일.zip]  콘솔 정식 이식용 소스 묶음 (승인받은 뒤의 SDK 로 컴파일)\n"
         "  jdh apk-key [path | export <파일> | import <파일>]  APK 서명 키 (웹 판의 키 파일과 같은 꼴)\n"
         "  jdh run [프로젝트] [--main 파일.jb] [--debug] [--shot 그림.png|.bmp --shot-at ms --size WxH --hide --mute]  main (또는 그 파일) 실행 (이 창에 print · 서버는 Ctrl+C 로 끝냄 · run.bat · server.bat 이 부름 · --debug = 디버거 · --shot … = 미리보기 그림만 찍고 끝냄 · <이름>-preview.exe)\n"
         "  jdh port [open|close|list|firewall|router] [포트]  PortBreaker — 공유기 포트 포워딩 (UPnP) · 진단 (jdh port help)\n"
         "  jdh open [폴더|파일]              JawBreaker Dev. 열기 (리눅스: 그 프로젝트 · 파일로)\n"
         "  jdh update [--yes] [--repair]    새 버전 확인 · 업데이트 (변경 목록으로 바뀐 파일만 받음 · --repair = 설치된 파일을 모두 검사해 깨진 것도 고침)");
}
#ifdef PB_STANDALONE
/* ---------- PortBreaker.exe — jdh 없이 따로 받는 포트 포워딩 도구 (마인크래프트 서버 등 · 0.9.2) ----------
 *   PortBreaker [포트] · open · close · list · firewall · router  = jdh port 와 같음
 *   인자 없이 (더블클릭) = 메뉴: 포트 · TCP/UDP 를 고르고 진단 · 열기 · 닫기 … (창이 바로 닫히지 않게) */
static int pbAsk(const char *q, char *buf, int n) {
    printf("%s", q); fflush(stdout);
    if (!fgets(buf, n, stdin)) return 0;
    buf[strcspn(buf, "\r\n")] = 0; return 1;
}
static int pbMenu(void) {
    char b[64]; int port = 0; const char *proto = "TCP";
    puts("PortBreaker " JDH_VERSION " — 공유기 포트 포워딩 (UPnP)\n"
         "  게임 · 마인크래프트 서버처럼 밖에서 들어와야 하는 포트를 공유기에 엽니다.\n"
         "  예) 마인크래프트 자바판 25565 TCP · 베드락판 19132 UDP\n");
    for (;;) {
        if (!pbAsk("포트 번호 (1 ~ 65535): ", b, sizeof b)) return 0;
        port = atoi(b); if (port >= 1 && port <= 65535) break;
        puts("  1 ~ 65535 사이의 수를 넣으십시오.");
    }
    if (!pbAsk("1 = TCP (기본) · 2 = UDP: ", b, sizeof b)) return 0;
    if (b[0] == '2' || !strcasecmp(b, "udp")) proto = "UDP";
    for (;;) {
        printf("\n[포트 %d %s]\n  1 진단   2 열기 (이 창을 닫으면 닫힘)   3 영구로 열기   4 닫기\n  5 목록   6 방화벽 허용 (관리자)   7 공유기 관리 페이지   8 포트 바꾸기   0 끝\n", port, proto);
        if (!pbAsk("> ", b, sizeof b)) return 0;
        switch (b[0]) {
        case '1': cmdPortCheck(port, proto); break;
        case '2': puts("열어 둔 동안 이 창을 닫지 마십시오 — Ctrl+C 를 누르거나 창을 닫으면 포트를 닫습니다."); PB_STOP = 0; cmdPortOpen(port, proto, 1, NULL); PB_STOP = 0; break;
        case '3': cmdPortOpen(port, proto, 2, NULL); break;
        case '4': cmdPortClose(port, proto); break;
        case '5': cmdPortList(); break;
        case '6': cmdPortFirewall(port, proto, 0); break;
        case '7': {
            PbGw g; char gw[64] = ""; if (pb_find(&g, gw, sizeof gw)) snprintf(gw, sizeof gw, "%s", g.gw); else { gw[0] = 0; pb_gateway(gw, sizeof gw); }
            if (!gw[0]) { puts("✖ 공유기 주소를 모릅니다"); break; }
            char url[96]; snprintf(url, sizeof url, "http://%s/", gw); printf("%s\n", url);
#ifdef _WIN32
            ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);
#endif
            break; }
        case '8': for (;;) { if (!pbAsk("포트 번호: ", b, sizeof b)) return 0; int p2 = atoi(b); if (p2 >= 1 && p2 <= 65535) { port = p2; break; } }
                  if (!pbAsk("1 = TCP · 2 = UDP: ", b, sizeof b)) return 0; proto = b[0] == '2' || !strcasecmp(b, "udp") ? "UDP" : "TCP"; break;
        case '0': case 'q': case 'Q': return 0;
        default: break;
        }
    }
}
#ifdef _WIN32
#include "pbgui.inc"   /* 인자 없이 열면 창 (콘솔 대신) */
#endif
int main(int argc, char **argv) {
#ifdef _WIN32
    { char me[MAX_PATH]; DWORD mn = GetModuleFileNameA(NULL, me, MAX_PATH); if (mn && mn < MAX_PATH) { char *sl = strrchr(me, '\\'); if (sl) { *sl = 0; EXEDIR = xdup(me); } } }
    if (argc < 2 && !getenv("PB_CONSOLE")) return pbGui();
    {   /* 창 프로그램 (-mwindows) — 출력이 파이프 · 파일로 넘어오면 그대로, 아니면 부른 콘솔에 붙어서 찍음 */
        DWORD t = GetFileType(GetStdHandle(STD_OUTPUT_HANDLE));
        if ((t == FILE_TYPE_UNKNOWN || t == FILE_TYPE_CHAR) && (GetConsoleWindow() || AttachConsole(ATTACH_PARENT_PROCESS) || (argc < 2 && AllocConsole()))) {
            if (!freopen("CONOUT$", "w", stdout)) {} if (!freopen("CONOUT$", "w", stderr)) {} if (GetFileType(GetStdHandle(STD_INPUT_HANDLE)) != FILE_TYPE_PIPE && !freopen("CONIN$", "r", stdin)) {} } }
    SetConsoleOutputCP(65001); SetConsoleCP(65001);
#endif
    if (argc < 2) return pbMenu();
    if (!strcmp(argv[1], "version") || !strcmp(argv[1], "--version")) { puts("PortBreaker " JDH_VERSION); return 0; }
    char **av = malloc(sizeof(char *) * (size_t)(argc + 2)); av[0] = argv[0]; av[1] = "port";
    for (int i = 1; i < argc; i++) av[i + 1] = !strcmp(argv[i], "-h") || !strcmp(argv[i], "--help") ? "help" : argv[i];
    av[argc + 1] = NULL; return cmdPort(argc + 1, av);
}
#define main jdh_main_unused
#endif
/* 시범적 기능 (runtime/src/exp.h): JDH_EXPERIMENTAL 이 없으면 Dev. 설정 (%APPDATA%\JDH\dev-settings.txt 의 experimental=) 을 읽어 넘김 — 실행 · 검사 · 빌드 (자식 실행기) 가 같은 값을 봄 · 기본 = 꺼짐 (0) */
static void expEnv(void) {
    const char *v = getenv("JDH_EXPERIMENTAL"); if (v && *v) return;
    int on = 0;
    { char *d = cfgDir(), *p = fmtdup("%s/dev-settings.txt", d); FILE *f = fopen(p, "rb"); free(p); free(d);
        if (f) { char ln[512]; while (fgets(ln, sizeof ln, f)) if (!strncmp(ln, "experimental=", 13)) on = atoi(ln + 13) != 0; fclose(f); } }
#ifdef _WIN32
    _putenv(on ? "JDH_EXPERIMENTAL=1" : "JDH_EXPERIMENTAL=0");
#else
    setenv("JDH_EXPERIMENTAL", on ? "1" : "0", 1);
#endif
}
/* ---------- jdh lock · jdh verify: 검수가 끝난 프로젝트를 잠금 ----------
 *   jdh.lock = "lock 1" · "jdh <판>" · "python <판>" · "package <이름> <판> <라이선스>" (탭으로 나눔) · "file <sha256> <경로>"
 *   글자 파일은 줄 끝 (CRLF) 을 LF 로 보고 셈 (git 이 바꿔도 같음) · 다르면 jdh run · build 를 거절 */
static int lockCode(const char *n) {
    static const char *E[] = {".jb", ".jbl", ".jbs", ".jbx", ".py", ".pyc", ".pyw", ".pyd", ".pth", ".node", ".js", ".mjs", ".cjs", ".ts", ".c", ".h", ".cpp", ".hpp", ".cc", ".cs", ".csproj", ".php", ".bat", ".cmd", ".sh", ".ps1", ".dll", ".so", ".dylib", ".exe", ".wasm", NULL};
    size_t L = strlen(n), k = L > 15 ? L - 15 : 0; char t[16]; int j = 0; for (; k < L; k++) t[j++] = (char)tolower((unsigned char)n[k]); t[j] = 0;   /* .PY 도 */
    for (int i = 0; E[i]; i++) if (endsWith(t, E[i])) return 1;
    return strstr(n, ".so.") != NULL;
}
static int lockSrc(const char *n) { static const char *E[] = {".c", ".h", ".cpp", ".hpp", ".cc", ".cs", NULL}; for (int i = 0; E[i]; i++) if (endsWith(n, E[i])) return 1; return 0; }
/* only: 0 = 모든 파일 · 1 = 코드만 (점으로 시작하는 것) · 2 = C · C# 소스만 (build/ · _data/ = 게임에 안 묶이지만 Use c 의 경로로는 읽힘) */
static void lockScan(const char *root, const char *rel, const char *name, PList *pl, int only) {
    char *dir = *rel ? fmtdup("%s/%s", root, rel) : xdup(root); DIR *d = opendir(dir); if (!d) { free(dir); return; }
    struct dirent *e;
    while ((e = readdir(d))) {
        const char *n = e->d_name; if (!strcmp(n, ".") || !strcmp(n, "..") || !strcmp(n, ".git") || !strcmp(n, "__pycache__")) continue;   /* __pycache__ 는 잠긴 채로 돌 때 읽지 않음 (PYSRV) */
        char *r2 = *rel ? fmtdup("%s/%s", rel, n) : xdup(n), *f2 = fmtdup("%s/%s", root, r2); int skip = 0, on = only ? only : n[0] == '.';
        if (!strcmp(r2, "build/jdh")) skip = 1;   /* 캐시 — 잠긴 채로 돌 때 비우고 다시 만듦 (lockGate) */
        if (!*rel) {   /* 만든 것: build/ · <이름>_data/ · 내보낸 게임 */
            size_t L = strlen(name);
            if (!strcmp(n, "jdh.lock")) skip = 1;
            else if ((!strcmp(n, "build") || endsWith(n, "_data")) && isDir(f2)) on = nonJbMain(root, NULL) ? 1 : 2;
            else if (!strncmp(n, name, L)) { const char *x = n + L; skip = !strcmp(x, ".exe") || !strcmp(x, ".apk") || !strcmp(x, ".html") || !strcmp(x, "-mac.zip") || !strcmp(x, ".app") || (!*x && isElf(f2)); }
        }
        if (!skip && (!strncmp(r2, "emulator/", 9) || !strncmp(r2, "recordings/", 11)) && !isDir(f2) && !lockCode(n)) skip = 1;   /* 에디터가 남기는 기록 */
        if (!isDir(f2) && ((on == 1 && !lockCode(n)) || (on == 2 && !lockSrc(n)))) skip = 1;
        if (skip) free(r2);
        else if (isDir(f2)) { lockScan(root, r2, name, pl, on); free(r2); }
        else if (isFile(f2)) { pl->path = realloc(pl->path, sizeof(char*) * (pl->n + 1)); pl->path[pl->n++] = r2; }
        else free(r2);
        free(f2);
    }
    closedir(d); free(dir);
}
static void lockHash(const char *path, char out[65]) {
    size_t n = 0; unsigned char *b = readAll(path, &n); if (!b) { strcpy(out, "-"); return; }
    if (!memchr(b, 0, n)) { size_t o = 0; for (size_t i = 0; i < n; i++) if (!(b[i] == '\r' && i + 1 < n && b[i + 1] == '\n')) b[o++] = b[i]; n = o; }
    shaMem(b, n, out); free(b);
}
static char *pyBundleVer(void) {   /* 같이 넣는 파이썬의 판 (tools/pybundle.py 의 VERSION) */
    char *sdk = sdkDir(); if (!sdk) return NULL;
    const char *W[] = {"python-unix/common/VERSION", "python/VERSION", NULL};
    for (int i = 0; W[i]; i++) { char *p = fmtdup("%s/%s", sdk, W[i]); char *t = (char *)readAll(p, NULL); free(p); if (t) { t[strcspn(t, "\r\n")] = 0; return t; } }
    return NULL;
}
typedef struct { char *name, *ver, *lic; } PyPkg;
static int cmpPkg(const void *a, const void *b) { return strcmp(((const PyPkg *)a)->name, ((const PyPkg *)b)->name); }
static PyPkg *pyPkgs(const PList *pl, const char *pd, int *cnt) {   /* lib/site 의 꾸러미 이름 · 판 · 라이선스 (dist-info/METADATA) */
    PyPkg *v = NULL; int n = 0;
    for (int i = 0; i < pl->n; i++) {
        if (strncmp(pl->path[i], "lib/site/", 9) || !endsWith(pl->path[i], ".dist-info/METADATA")) continue;
        char *fp = fmtdup("%s/%s", pd, pl->path[i]); char *t = (char *)readAll(fp, NULL); free(fp); if (!t) continue;
        char *nm = NULL, *vr = NULL, *le = NULL, *lc = NULL, *cl = NULL;
        for (char *q = t; *q && *q != '\n' && *q != '\r';) {
            size_t L = strcspn(q, "\r\n"); char *ln = fmtdup("%.*s", (int)L, q);
            for (char *z = ln; *z; z++) if (*z == '\t') *z = ' ';
            if (!nm && !strncmp(ln, "Name: ", 6)) nm = xdup(ln + 6);
            else if (!vr && !strncmp(ln, "Version: ", 9)) vr = xdup(ln + 9);
            else if (!le && !strncmp(ln, "License-Expression: ", 20)) le = xdup(ln + 20);
            else if (!lc && !strncmp(ln, "License: ", 9)) lc = xdup(ln + 9);
            else if (!strncmp(ln, "Classifier: License :: ", 23)) { char *k = ln + 23, *z; while ((z = strstr(k, " :: "))) k = z + 4; char *c2 = cl ? fmtdup("%s, %s", cl, k) : xdup(k); free(cl); cl = c2; }
            free(ln); q += L; if (*q == '\r') q++; if (*q == '\n') q++;
        }
        free(t);
        v = realloc(v, sizeof *v * (n + 1)); v[n].name = nm ? nm : xdup("?"); v[n].ver = vr ? vr : xdup("?");
        v[n].lic = le ? le : cl && lc && strlen(lc) > 60 ? cl : cl && lc ? fmtdup("%s (%s)", lc, cl) : cl ? cl : lc ? lc : xdup("?");
        if (strlen(v[n].lic) > 160) v[n].lic[160] = 0;
        n++;
    }
    if (n) qsort(v, n, sizeof *v, cmpPkg);
    *cnt = n; return v;
}
static int isCopyleft(const char *l) { return strstr(l, "GPL") || strstr(l, "General Public License"); }
static int cmdLock(const char *projArg) {
    const char *pd = projDir(projArg); PList pl = { NULL, 0 }; lockScan(pd, "", projName(pd), &pl, 0); qsort(pl.path, pl.n, sizeof(char*), cmpStr);
    Sb o = {0}; int py = 0, js = 0;
    for (int i = 0; i < pl.n; i++) if (endsWith(pl.path[i], ".py")) py = 1; else if (endsWith(pl.path[i], ".js")) js = 1;
    (void)js; py |= codeUsesPython(pd);
    sbStr(&o, "# JDH 잠금 파일 — 검수가 끝난 상태의 기록 (jdh lock 으로 만듦 · 손으로 고치지 않음)\nlock 1\njdh " JDH_VERSION "\n");
    char *pv = py ? pyBundleVer() : NULL; if (pv) { sbStr(&o, "python "); sbStr(&o, pv); sbStr(&o, "\n"); }
    int np; PyPkg *pk = pyPkgs(&pl, pd, &np);
    for (int i = 0; i < np; i++) { char *l = fmtdup("package\t%s\t%s\t%s\n", pk[i].name, pk[i].ver, pk[i].lic); sbStr(&o, l); free(l); }
    for (int i = 0; i < pl.n; i++) { char *fp = fmtdup("%s/%s", pd, pl.path[i]), h[65]; lockHash(fp, h); char *l = fmtdup("file %s %s\n", h, pl.path[i]); sbStr(&o, l); free(l); free(fp); }
    char *lp = fmtdup("%s/jdh.lock", pd); writeAll(lp, o.s, o.n);
    char h[65]; lockHash(lp, h);
    printf("✔ 잠갔습니다: %s — 파일 %d개 · JDH " JDH_VERSION "%s%s\n", lp, pl.n, pv ? " · 파이썬 " : "", pv ? pv : "");
    for (int i = 0; i < np; i++) printf("  꾸러미 %s %s — %s\n", pk[i].name, pk[i].ver, pk[i].lic);
    for (int i = 0; i < np; i++) if (isCopyleft(pk[i].lic)) printf("⚠ %s: GPL 계열 라이선스입니다 — 게임에 넣어 배포하면 코드 공개 등의 조건이 붙을 수 있으니 확인하십시오\n", pk[i].name);
    printf("  이 잠금의 해시 (검수자가 따로 적어 둠): %s\n  바뀐 것 확인 = jdh verify · 다시 검수했으면 = jdh lock · 풀기 = jdh.lock 을 지움\n", h);
    return 0;
}
/* 잠금과 다른 것의 수 (jdh.lock 이 없으면 -1) · show = 화면에 */
static int lockDiff(const char *pd, int show) {
    char *lp = fmtdup("%s/jdh.lock", pd); char *t = (char *)readAll(lp, NULL); free(lp); if (!t) return -1;
    int bad = 0, note = 0, okv = 0; PList pl = { NULL, 0 }; lockScan(pd, "", projName(pd), &pl, 0); qsort(pl.path, pl.n, sizeof(char*), cmpStr);
    char *seen = calloc(pl.n + 1, 1);
    #define BAD(...) do { if (++bad <= (show ? 200 : 12)) { printf("  ✖ " __VA_ARGS__); printf("\n"); } } while (0)
    for (char *ln = strtok(t, "\r\n"); ln; ln = strtok(NULL, "\r\n")) {
        if (*ln == '#') continue;
        if (!strcmp(ln, "lock 1")) okv = 1;
        else if (!strncmp(ln, "jdh ", 4)) { if (strcmp(ln + 4, JDH_VERSION)) BAD("JDH 판이 다릅니다: 검수한 판 %s · 지금 " JDH_VERSION, ln + 4); }
        else if (!strncmp(ln, "python ", 7)) { char *pv = pyBundleVer(); if (pv && strcmp(ln + 7, pv)) BAD("파이썬 판이 다릅니다: 검수한 판 %s · 지금 %s", ln + 7, pv); }
        else if (!strncmp(ln, "file ", 5) && strlen(ln) > 70) {
            const char *rel = ln + 70; char want[65], h[65]; memcpy(want, ln + 5, 64); want[64] = 0;
            char **at = pl.n ? bsearch(&rel, pl.path, pl.n, sizeof(char*), cmpStr) : NULL;
            if (!at) { BAD("없어짐: %s", rel); continue; }
            seen[at - pl.path] = 1; char *fp = fmtdup("%s/%s", pd, rel); lockHash(fp, h); free(fp);
            if (strcmp(h, want)) BAD("바뀜: %s", rel);
        }
    }
    if (!okv) BAD("jdh.lock 을 읽을 수 없습니다 (이 JDH 가 모르는 꼴)");
    for (int i = 0; i < pl.n; i++) if (!seen[i]) {
        if (lockCode(pl.path[i]) || !strncmp(pl.path[i], "lib/site/", 9)) BAD("검수하지 않은 코드 파일: %s", pl.path[i]);
        else if (show) { printf("  · 새 데이터 파일 (막지 않음): %s\n", pl.path[i]); note++; }
    }
    #undef BAD
    if (bad > (show ? 200 : 12)) printf("  … 모두 %d개\n", bad);
    (void)note; free(seen); free(t); return bad;
}
static int cmdVerify(const char *projArg) {
    const char *pd = projDir(projArg); int r = lockDiff(pd, 1);
    if (r < 0) { printf("✖ 잠그지 않은 프로젝트입니다 (jdh.lock 없음) — 검수가 끝나면 jdh lock\n"); return 1; }
    char *lp = fmtdup("%s/jdh.lock", pd), h[65]; lockHash(lp, h); free(lp);
    if (r) { printf("✖ 검수한 것과 다릅니다 (%d개)\n", r); return 1; }
    printf("✔ 검수한 그대로입니다\n  이 잠금의 해시: %s\n", h); return 0;
}
/* jdh run · build 앞에서: 잠긴 프로젝트면 검수한 그대로일 때만 */
static int codeUsesPad(const char *pd) {   /* 게임패드 명령을 쓰는지 (넉넉하게) */
    PList pl = { NULL, 0 }; projScan(pd, "", &pl); int r = 0;
    for (int i = 0; i < pl.n; i++) { if (!r && (endsWith(pl.path[i], ".jb") || endsWith(pl.path[i], ".jbl"))) { char *fp = fmtdup("%s/%s", pd, pl.path[i]), *t = (char *)readAll(fp, NULL); if (t && (strstr(t, "isPadInput") || strstr(t, ".pad.") || strstr(t, ".pad2."))) r = 1; free(t); free(fp); } free(pl.path[i]); }
    free(pl.path); return r;
}
#include "jdh_console.c"
static void lockGate(const char *projArg) {
    char *lp = fmtdup("%s/jdh.lock", projArg ? projArg : "."); int on = isFile(lp); free(lp); if (!on) return;
    LOCKED = 1; if (lockDiff(projDir(projArg), 0)) die("잠긴 프로젝트인데 검수한 것과 다릅니다 — 다시 검수했으면 jdh lock 으로 새로 잠그십시오 (자세히 = jdh verify)");
    /* 컴파일해 둔 것 (build/jdh: .jbx · 실행기 · cfn.c …) 은 검수에 없음 → 비우고 검수한 소스로 다시 만듦 · run/ 은 저장한 데이터가 있어 그대로 (실행 파일은 어차피 새로 씀) */
    char *bd = fmtdup("%s/build/jdh", projDir(projArg)); DIR *d = opendir(bd); struct dirent *e; if (!d) { free(bd); return; }
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") || !strcmp(e->d_name, "run")) continue;
        char *p = fmtdup("%s/%s", bd, e->d_name); if (isLink(p)) unLink(p); else if (isDir(p)) rmTree(p); else remove(p);
        if (isDir(p) || isFile(p)) die("잠긴 프로젝트의 컴파일 캐시를 비우지 못했습니다: %s — 이 게임이 켜져 있으면 끄고 다시 해 주십시오", p);
        free(p);
    }
    closedir(d); free(bd);
}
int main(int argc, char **argv) {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    { char me[MAX_PATH]; DWORD mn = GetModuleFileNameA(NULL, me, MAX_PATH); if (mn && mn < MAX_PATH) { char *sl = strrchr(me, '\\'); if (sl) { *sl = 0; EXEDIR = xdup(me); } } }
#elif defined(__APPLE__)
    { char me0[4096], me[4096]; uint32_t sz = sizeof me0; if (!_NSGetExecutablePath(me0, &sz) && realpath(me0, me)) { char *sl = strrchr(me, '/'); if (sl) { *sl = 0; EXEDIR = xdup(me); } } }
#else
    { char me[4096]; ssize_t mn = readlink("/proc/self/exe", me, sizeof me - 1); if (mn > 0) { me[mn] = 0; char *sl = strrchr(me, '/'); if (sl) { *sl = 0; EXEDIR = xdup(me); } } }
#endif
    if (argc < 2 || !strcmp(argv[1], "-h") || !strcmp(argv[1], "--help") || !strcmp(argv[1], "help")) { usage(); return argc < 2 ? 2 : 0; }
    expEnv();
    for (int i = 2; i < argc; i++) if (!strcmp(argv[i], "--target") || !strncmp(argv[i], "--target=", 9)) {   /* jdh build exe · run · check --target windows|linux|linux-arm64 */
        const char *v = argv[i][8] == '=' ? argv[i] + 9 : i + 1 < argc ? argv[i + 1] : NULL; if (!v) die("--target 뒤에 대상이 필요합니다 (windows · linux · linux-arm64)");
        TARGET = targetParse(v); int k = argv[i][8] == '=' ? 1 : 2;
        for (int j = i; j + k < argc; j++) argv[j] = argv[j + k];
        argc -= k; i--;
    }
    const char *a = argv[1], *b = argc > 2 ? argv[2] : NULL;
    if (!strcmp(a, "version")) { puts("jdh " JDH_VERSION); return 0; }
    if (!strcmp(a, "open")) return cmdOpen(b);
    if (!strcmp(a, "safe")) return cmdSafe(argc, argv);
    if (!strcmp(a, "port")) return cmdPort(argc, argv);
    if (!strcmp(a, "plugin")) return cmdPlugin(argc, argv);
    if (!strcmp(a, "update")) {
        int check = 0, yes = 0, repair = 0;
        for (int i = 2; i < argc; i++) { if (!strcmp(argv[i], "--check")) check = 1; else if (!strcmp(argv[i], "--yes") || !strcmp(argv[i], "-y")) yes = 1; else if (!strcmp(argv[i], "--repair")) repair = 1; else if (!strcmp(argv[i], "--pause")) DIE_PAUSE = 1; else if (!strcmp(argv[i], "--progress")) UPD_PROG = 1; else die("알 수 없는 옵션입니다: %s (jdh update [--check | --yes | --repair])", argv[i]); }
        return cmdUpdate(check, yes, repair);
    }
    if (!strcmp(a, "pack-update")) {
        if (argc != 5 && !(argc == 7 && !strcmp(argv[5], "--prev"))) die("jdh pack-update <배포 폴더> <만들 폴더> <버전> [--prev <지난 릴리스 파일 폴더>]");
        return cmdPackUpdate(argv[2], argv[3], argv[4], argc == 7 ? argv[6] : NULL);
    }
    if (!strcmp(a, "new") && b) {
        if (argc < 4 && strcmp(b, "server")) die("이름이 필요합니다: jdh new %s <이름>", b);
        if (!strcmp(b, "lib")) return cmdNewLib(argv[3]);
        if (!strcmp(b, "project")) return cmdNewProject(argv[3]);
    }
    if (!strcmp(a, "new") && b && !strcmp(b, "server")) {   /* jdh new server [jb|node|python|php] [프로젝트] — 순서는 아무렇게나 (예전 꼴 <이름> [종류] 도) */
        const char *kind = NULL, *pj = NULL;
        for (int i = 3; i < argc; i++) { if (!strcmp(argv[i], "jb") || !strcmp(argv[i], "node") || !strcmp(argv[i], "python") || !strcmp(argv[i], "php")) kind = argv[i]; else if (argv[i][0] == '-') die("알 수 없는 옵션입니다: %s", argv[i]); else pj = argv[i]; }
        return cmdNewServer(pj ? pj : ".", kind);
    }
    if (!strcmp(a, "run")) {
        const char *pj = NULL, *mf = NULL;
        for (int i = 2; i < argc; i++) { if (!strcmp(argv[i], "--main")) { if (++i >= argc) die("--main 뒤에 .jb 파일이 필요합니다"); mf = argv[i]; } else if (!strcmp(argv[i], "--debug")) RUN_DEBUG = 1;
            else if (!strcmp(argv[i], "--compile")) RUN_COMPILE = 1;
            else if ((!strcmp(argv[i], "--shot") || !strcmp(argv[i], "--shot-at") || !strcmp(argv[i], "--size") || !strcmp(argv[i], "--ref") || !strcmp(argv[i], "--record") || !strncmp(argv[i], "--rec-", 6)) && i + 1 < argc) { size_t L = strlen(RUN_PASS); snprintf(RUN_PASS + L, sizeof RUN_PASS - L, " %s \"%s\"", argv[i], argv[i + 1]); i++; RUN_PREVIEW = 1; }   /* 미리보기 (Emulator 플러그인) */
            else if (!strcmp(argv[i], "--hide") || !strcmp(argv[i], "--mute")) { size_t L = strlen(RUN_PASS); snprintf(RUN_PASS + L, sizeof RUN_PASS - L, " %s", argv[i]); RUN_PREVIEW = 1; }
            else if (argv[i][0] == '-') die("알 수 없는 옵션입니다: %s", argv[i]); else pj = argv[i]; }
        lockGate(pj); return cmdRun(pj, mf);
    }
    if (!strcmp(a, "lock")) return cmdLock(b);
    if (!strcmp(a, "verify")) return cmdVerify(b);
    if (!strcmp(a, "check")) return cmdCheck(b, argc > 3 ? argv[3] : NULL);
    if (!strcmp(a, "build") && b && !strcmp(b, "html")) {
        const char *pj = NULL, *out = NULL, *lang = NULL;
        const char *ram = NULL;
        for (int i = 3; i < argc; i++) { if (!strcmp(argv[i], "-o")) { if (++i >= argc) die("-o 뒤에 파일 이름이 필요합니다"); out = argv[i]; } else if (!strcmp(argv[i], "--lang")) { if (++i >= argc) die("--lang 뒤에 언어가 필요합니다 (ko · en · ja · zh-CN · zh-TW)"); lang = argv[i]; } else if (!strcmp(argv[i], "--ram")) { if (++i >= argc) die("--ram 뒤에 auto 나 MB 수가 필요합니다"); ram = argv[i]; } else if (!strcmp(argv[i], "--interp")) CFN_OFF = 1; else pj = argv[i]; }
        lockGate(pj); return cmdBuildHtml(pj, out, lang, ram);
    }
    if (!strcmp(a, "build") && b && (!strcmp(b, "apk") || !strcmp(b, "aab"))) {
        const char *pj = NULL; ApkOpt o; memset(&o, 0, sizeof o); o.aab = !strcmp(b, "aab");
        for (int i = 3; i < argc; i++) {
            const char *x = argv[i]; const char **dst = NULL;
            if (!strcmp(x, "-o")) dst = &o.out; else if (!strcmp(x, "--lang")) dst = &o.lang; else if (!strcmp(x, "--label")) dst = &o.label; else if (!strcmp(x, "--pkg")) dst = &o.pkg;
            else if (!strcmp(x, "--version-name")) dst = &o.vname; else if (!strcmp(x, "--orientation")) dst = &o.orient; else if (!strcmp(x, "--icon")) dst = &o.icon; else if (!strcmp(x, "--ram")) dst = &o.ram;
            else if (!strcmp(x, "--version-code")) { if (++i >= argc) die("--version-code 뒤에 수가 필요합니다"); o.vcode = strtol(argv[i], NULL, 10); continue; }
            else if (!strcmp(x, "--interp")) { CFN_OFF = 1; continue; }
            else if (!strcmp(x, "--html")) dst = &o.html;
            else if (!strcmp(x, "--editor")) { o.editor = 1; continue; }
            else if (x[0] == '-') die("알 수 없는 옵션입니다: %s", x);
            else { pj = x; continue; }
            if (++i >= argc) die("%s 뒤에 값이 필요합니다", x);
            *dst = argv[i];
        }
        if (!o.html) lockGate(pj);
        return cmdBuildApk(pj, &o);
    }
    if (!strcmp(a, "apk-key")) return cmdApkKey(b, argc > 3 ? argv[3] : NULL);
    if (!strcmp(a, "build") && b && (!strcmp(b, "deck") || !strcmp(b, "switch") || !strcmp(b, "port"))) {   /* 콘솔 (jdh_console.c) */
        const char *pj = NULL, *out = NULL, *con = NULL;
        for (int i = 3; i < argc; i++) {
            const char *x = argv[i];
            if (!strcmp(x, "-o")) { if (++i >= argc) die("-o 뒤에 파일 이름이 필요합니다"); out = argv[i]; }
            else if (!strcmp(x, "--console") && !strcmp(b, "port")) { if (++i >= argc) die("--console 뒤에 콘솔이 필요합니다 (switch · xbox · ps)"); con = argv[i]; }
            else if (!strcmp(x, "--interp")) CFN_OFF = 1;
            else if (x[0] == '-') die("알 수 없는 옵션입니다: %s", x);
            else pj = x;
        }
        lockGate(pj); return !strcmp(b, "deck") ? cmdBuildDeck(pj, out) : !strcmp(b, "switch") ? cmdBuildSwitch(pj, out) : cmdBuildPort(pj, out, con);
    }
    if (!strcmp(a, "build") && b && !strcmp(b, "exe")) {
        const char *pj = NULL, *out = NULL;
        int con = 0;   /* --console: 디버그 창 (콘솔 · print · 오류) 이 같이 뜨는 EXE (Dev. 이 빌드 전에 물음) */
        for (int i = 3; i < argc; i++) { if (!strcmp(argv[i], "-o")) { if (++i >= argc) die("-o 뒤에 파일 이름이 필요합니다"); out = argv[i]; } else if (!strcmp(argv[i], "--interp")) CFN_OFF = 1; else if (!strcmp(argv[i], "--console")) con = 1; else pj = argv[i]; }
        {   /* 서버 프로젝트 (server.bat): jb 면 콘솔 창 + (dis 를 쓰면) 모니터 창 · node · python 은 EXE 로 만들 수 없음 */
            lockGate(pj);
            const char *pd = projDir(pj); int srv = isServerProj(pd);
            const char *nj = nonJbMain(pd, NULL);
            if (nj) { KEEP_SRV = 1; srv = 1; printf("  %s 서버 — 콘솔 EXE 가 프로젝트 파일을 <이름>_data/ 에 풀고 그 PC 의 %s 로 돌립니다 (상호 운용 · %s 가 깔려 있어야 함)\n", endsWith(nj, ".py") ? "Python" : endsWith(nj, ".php") ? "PHP" : "Node.js", endsWith(nj, ".py") ? "python" : endsWith(nj, ".php") ? "php" : "node", endsWith(nj, ".py") ? "Python" : endsWith(nj, ".php") ? "PHP" : "Node.js"); }
            if (srv) printf("  서버 프로젝트 — 콘솔 창이 있는 EXE 로 만듭니다 (serverSettings.json 은 EXE 옆의 것을 먼저 읽음)\n");
            if (!nj && !CFN_OFF) {   /* 컴파일러 1단계: 이 PC 에서 도는 실행기 (jdh run 과 같은 run-base) 로 값 함수를 C 로 바꾼 뒤 같이 컴파일 */
                CFN_PATH = cfnPrep(pd);
            }
            if (con && !srv) printf("  디버그 창 (콘솔) 이 같이 뜨는 EXE 로 만듭니다 (print · 오류가 그 창에 보임)\n");
            return cmdBuildExe(pj, out, srv || con, NULL);
        }
    }
    if (!strcmp(a, "lib") && b) {
        if (!strcmp(b, "check")) return cmdLibCheck(argc > 3 ? argv[3] : ".", NULL);
        if (!strcmp(b, "build")) {
            const char *dir = ".", *out = NULL;
            for (int i = 3; i < argc; i++) { if (!strcmp(argv[i], "-o")) { if (++i >= argc) die("-o 뒤에 파일 이름이 필요합니다"); out = argv[i]; } else dir = argv[i]; }
            return cmdLibBuild(dir, out);
        }
        if (!strcmp(b, "add")) { if (argc < 4) die(".jbx 파일이 필요합니다: jdh lib add <.jbx> [프로젝트 폴더]"); return cmdLibAdd(argv[3], argc > 4 ? argv[4] : NULL); }
        if (!strcmp(b, "list")) return cmdLibList(argc > 3 ? argv[3] : NULL);
        if (!strcmp(b, "remove")) { if (argc < 4) die("라이브러리 이름이 필요합니다: jdh lib remove <id> [프로젝트 폴더]"); return cmdLibRemove(argv[3], argc > 4 ? argv[4] : NULL); }
    }
    usage(); return 2;
}
