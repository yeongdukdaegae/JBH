/* 시작점 — 프로젝트 폴더를 읽고 (project.jbs → main) 검사한 뒤 실행
 *   사용법: jawbreaker [옵션] <프로젝트 폴더 | 파일.jb>
 */
#define _GNU_SOURCE
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <ctype.h>
#include "jb.h"
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <dirent.h>
#include <sys/stat.h>
#include <pthread.h>
#ifndef JB_WASM
#include <setjmp.h>
#endif
#include <unistd.h>
#include <limits.h>
#ifdef _WIN32 /* MinGW-w64 — 파일 이름은 UTF-8 (실행 파일의 manifest 가 UTF-8 코드 페이지를 켬) */
#include <direct.h>
#include <windows.h>
#define realpath(p, r) _fullpath(NULL, (p), PATH_MAX)
#define mkdir(p, m) _mkdir(p)
#endif
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

Project P;
const char *JB_EXE_DIR = ".";

/* project.jbs 의 hide_directory (기본 1): 빌드한 프로그램의 오류 메시지에서 프로젝트 파일 이름을 *** 로 가림 · 편집기
 * · jdh run 에서는 그대로 (오류 줄로 가야 함) */
int JB_BUILT, JB_HIDEDIR = 1;

const char *jb_efile(const char *file) { return !file ? "" : *file && JB_BUILT && JB_HIDEDIR ? "***" : file; }

void jb_hide_names(char *m, size_t cap) { /* 글 안에 나오는 프로젝트 파일 이름도 */
    if (!JB_BUILT || !JB_HIDEDIR) return;
    for (char *p = m; *p; p++) {
        if (p > m && (isalnum((unsigned char)p[-1]) || p[-1] == '_' || p[-1] == '/' || p[-1] == '.' || p[-1] == '-'))
            continue;
        size_t best = 0;
        for (int i = 0; i < P.nfiles; i++) {
            const char *f = P.files[i].path;
            size_t L = strlen(f);
            if (L > best && f[0] == *p && !strncmp(p, f, L) && !isalnum((unsigned char)p[L]) && p[L] != '_') best = L;
        }
        if (!best) continue;
        size_t rest = strlen(p + best) + 1, at = (size_t)(p - m);
        if (best < 3 && at + 3 + rest > cap) return;
        memmove(p + 3, p + best, rest);
        memcpy(p, "***", 3);
        p += 2;
    }
}
#ifndef JB_WASM /* wasm 판은 wasm.c (setjmp 대신 JS 예외 · 코루틴마다 잡음) */
/* 오류: 시도 중(jb_try_parse)이면 되돌아감 · 아니면 찍고 끝 */
static __thread jmp_buf *tryJmp;
/* jaw.deBug 로 띄운 파일의 스레드: 오류를 여기서 잡아 그 항목에 남기고 그 run 만 끝냄 (run.c 의 debugRun) */
__thread jmp_buf *RUN_CATCH;
int RUN_ERRORS; /* run 마다 (spawnMain) · 오류가 난 run 수 (끝날 때 종료 코드 1) */
__thread jmp_buf *JB_CATCH;
__thread char JB_CATCH_MSG[1024];
__thread const char *JB_CATCH_FILE;
__thread int JB_CATCH_LINE;

void jb_fail(const char *file, int line, const char *fmt, ...) {
    va_list ap;
    if (JB_CATCH) {
        va_start(ap, fmt);
        vsnprintf(JB_CATCH_MSG, sizeof JB_CATCH_MSG, fmt, ap);
        va_end(ap);
        JB_CATCH_FILE = file;
        JB_CATCH_LINE = line;
        longjmp(*JB_CATCH, 1);
    }
    if (tryJmp) {
        longjmp(*tryJmp, 1);
    }
    /* run{ } 안의 실행 오류: 실패 신호 (✖ 줄) 만 내고 그 run 만 끝냄 — 다른 run · 화면은 계속 (run.c 의 spawnMain) */
    if (RUN_CATCH) {
        char m[4096];
        va_start(ap, fmt);
        vsnprintf(m, sizeof m, fmt, ap);
        va_end(ap);
        jb_hide_names(m, sizeof m);
        file = jb_efile(file);
        fflush(stdout);
        if (file && *file) fprintf(stderr, "✖ %s:%d  %s\n", file, line, m);
        else fprintf(stderr, "✖ %s\n", m);
        fflush(stderr);
        __atomic_add_fetch(&RUN_ERRORS, 1, __ATOMIC_SEQ_CST);
        longjmp(*RUN_CATCH, 1);
    }
    static pthread_mutex_t once = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&once);
    fflush(stdout);
    char msg[4096];
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    jb_hide_names(msg, sizeof msg);
    file = jb_efile(file);
    if (file && *file) fprintf(stderr, "✖ %s:%d  %s\n", file, line, msg);
    else fprintf(stderr, "✖ %s\n", msg);
    fflush(stderr);
    rt_show_error(file, line, msg); /* 화면이 열려 있으면 오류를 보여 주고 닫힐 때까지 */
    _exit(1);
}

int jb_try_parse(const char *path, int isLib, NodeList *out) {
    jmp_buf jb;
    jmp_buf *prev = tryJmp;
    tryJmp = &jb;
    if (setjmp(jb)) {
        tryJmp = prev;
        return 0;
    }
    SrcFile *f = proj_file(path);
    int nt;
    Tok *t = jb_lex(f->text, f->path, &nt);
    *out = jb_parse(t, nt, f->path, isLib);
    tryJmp = prev;
    return 1;
}
#endif
void *jb_alloc(size_t n) {
    void *p = malloc(n ? n : 1);
    if (!p) {
        fputs("메모리가 부족합니다\n", stderr);
        _exit(1);
    }
    return p;
}

void *jb_calloc(size_t n) {
    void *p = calloc(1, n ? n : 1);
    if (!p) {
        fputs("메모리가 부족합니다\n", stderr);
        _exit(1);
    }
    return p;
}

void *jb_realloc(void *p, size_t n) {
    p = realloc(p, n ? n : 1);
    if (!p) {
        fputs("메모리가 부족합니다\n", stderr);
        _exit(1);
    }
    return p;
}

char *jb_strdup(const char *s) {
    size_t L = strlen(s);
    char *r = jb_alloc(L + 1);
    memcpy(r, s, L + 1);
    return r;
}

char *jb_strndup(const char *s, size_t n) {
    char *r = jb_alloc(n + 1);
    memcpy(r, s, n);
    r[n] = 0;
    return r;
}

char *jb_fmt(const char *fmt, ...) {
    va_list ap, aq;
    va_start(ap, fmt);
    va_copy(aq, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    char *r = jb_alloc(n + 1);
    vsnprintf(r, n + 1, fmt, aq);
    va_end(aq);
    return r;
}

static pthread_mutex_t IM = PTHREAD_MUTEX_INITIALIZER;

typedef struct In {
    struct In *next;
    size_t n;
    char s[];
} In;

static In *ITab[8192];

const char *jb_intern(const char *s, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= (unsigned char)s[i];
        h *= 16777619u;
    }
    pthread_mutex_lock(&IM);
    In **b = &ITab[h & 8191];
    for (In *e = *b; e; e = e->next)
        if (e->n == n && !memcmp(e->s, s, n)) {
            pthread_mutex_unlock(&IM);
            return e->s;
        }
    In *e = jb_alloc(sizeof(In) + n + 1);
    e->n = n;
    memcpy(e->s, s, n);
    e->s[n] = 0;
    e->next = *b;
    *b = e;
    pthread_mutex_unlock(&IM);
    return e->s;
}

const char *jb_in(const char *s) { return jb_intern(s, strlen(s)); }

const char *jb_intern_cat(const char *a, const char *b) {
    char t[200];
    snprintf(t, sizeof t, "%s%s", a, b);
    return jb_in(t);
}

/* ---------- 프로젝트 파일 ---------- */
static int endsWith(const char *s, const char *t) {
    size_t a = strlen(s), b = strlen(t);
    return a >= b && !strcmp(s + a - b, t);
}

static char *readAll(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = jb_alloc(n + 1);
    size_t r = fread(b, 1, n, f);
    b[r] = 0;
    fclose(f);
    *len = r;
    return b;
}

static int isText(const char *p) {
    return endsWith(p, ".jbs") || endsWith(p, ".jb") || endsWith(p, ".jbl") || endsWith(p, ".json") ||
           endsWith(p, ".tl");
}

static void scan(const char *dir, const char *rel) {
    char full[PATH_MAX];
    snprintf(full, sizeof full, "%s%s%s", dir, *rel ? "/" : "", rel);
    DIR *d = opendir(full);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char r2[PATH_MAX];
        snprintf(r2, sizeof r2, "%s%s%s", rel, *rel ? "/" : "", e->d_name);
        char f2[PATH_MAX * 2];
        snprintf(f2, sizeof f2, "%s/%s", dir, r2);
        struct stat st;
        if (stat(f2, &st)) continue;
        if (S_ISDIR(st.st_mode)) {
            if (RT_OPT.checkOnly && ((!*rel && (!strcmp(r2, "build") || !strcmp(r2, "ext") || endsWith(r2, "_data"))) ||
                                     !strcmp(e->d_name, "node_modules") || !strcmp(e->d_name, "__pycache__")))
                continue; /* 검사: EXE 에 넣지 않는 폴더 (만든 것 · 저장 데이터) 는 읽지 않음 */
            scan(dir, r2);
            continue;
        }
        P.files = jb_realloc(P.files, sizeof(SrcFile) * (P.nfiles + 1));
        SrcFile *sf = &P.files[P.nfiles++];
        sf->path = jb_strdup(r2);
        sf->text = NULL;
        sf->len = (size_t)st.st_size;
        sf->head = 0;
        if (isText(r2)) {
            size_t L;
            char *t = readAll(f2, &L);
            if (t && !endsWith(r2, ".tl")) {
                char *w = t;
                for (char *q = t; *q; q++)
                    if (!(*q == '\r' && q[1] == '\n')) *w++ = *q;
                *w = 0;
                L = w - t;
            }
            sf->text = t ? t : jb_strdup("");
            sf->len = L;
        }
    }
    closedir(d);
}

static int cmpFile(const void *a, const void *b) {
    return strcmp(((const SrcFile *)a)->path, ((const SrcFile *)b)->path);
}

static SrcFile **VFILE;
static int
    nVFILE; /* 메모리 안의 파일 (glTF · glb 안에 든 그림 "모델.glb#image0.png" · 폴더 목록에는 없음 · 자리가 바뀌지 않게 하나씩 잡음) */

SrcFile *proj_file(const char *path) {
    if (!path) return NULL;
    SrcFile key;
    key.path = (char *)path;
    SrcFile *f = bsearch(&key, P.files, P.nfiles, sizeof(SrcFile), cmpFile);
    if (f) return f;
    for (int i = 0; i < nVFILE; i++)
        if (!strcmp(VFILE[i]->path, path)) return VFILE[i];
    static int inAsset;
    extern int jb_asset_make(const char *); /* Terra 내장 에셋 "terra/<이름>.png" — 처음 찾을 때 만들어 메모리 파일로 */
    if (!inAsset && !strncmp(path, "terra/", 6)) {
        inAsset = 1;
        int ok = jb_asset_make(path);
        inAsset = 0;
        if (ok)
            for (int i = 0; i < nVFILE; i++)
                if (!strcmp(VFILE[i]->path, path)) return VFILE[i];
    }
    return NULL;
}

/* 메모리 안의 파일을 붙임 (data 는 그대로 씀 · 끝에 0 이 없어도 됨 — 글자로 읽지 않는 그림만) · 이미 있으면 그대로 */
void proj_put(const char *path, const unsigned char *data, size_t len) {
    if (proj_file(path)) return;
    SrcFile *f = jb_calloc(sizeof(SrcFile));
    f->path = jb_strdup(path);
    f->text = (char *)data;
    f->len = len;
    VFILE = jb_realloc(VFILE, sizeof(SrcFile *) * (nVFILE + 1));
    VFILE[nVFILE++] = f;
}

const char *proj_text(const char *path) {
    SrcFile *f = proj_file(path);
    if (!f) return NULL;
    if (!f->text) {
        char full[PATH_MAX * 2];
        snprintf(full, sizeof full, "%s/%s", P.root, f->path);
        size_t L;
        f->text = readAll(full, &L);
        if (!f->text) f->text = jb_strdup("");
        else f->len = L;
    }
    return f->text;
}

/* 겉 (확장자) 과 속이 다른 파일인지 — 앞머리만 읽음 */
char *proj_lie(const char *path) {
    SrcFile *f = proj_file(path);
    if (!f || f->head == 1) return NULL;
    char *r;
    if (f->text) r = jb_head_lie(f->path, (const unsigned char *)f->text, f->len, f->len);
    else {
        char full[PATH_MAX * 2];
        snprintf(full, sizeof full, "%s/%s", P.root, f->path);
        FILE *q = fopen(full, "rb");
        if (!q) return NULL;
        unsigned char h[4096];
        size_t n = fread(h, 1, sizeof h, q);
        fclose(q);
        r = jb_head_lie(f->path, h, n, f->len);
    }
    f->head = r ? 2 : 1;
    return r;
}

/* 바이너리 파일 (이미지 · 소리 · 글꼴) — 처음 쓸 때 읽음 · 겉과 속이 다르면 주지 않음 */
const unsigned char *proj_bytes(const char *path, size_t *len) {
    SrcFile *f = proj_file(path);
    if (!f) return NULL;
    if (f->head != 1) {
        int first = !f->head;
        char *w = proj_lie(path);
        if (w) {
            if (first) {
                fprintf(stderr, "✖ %s\n", w);
                fflush(stderr);
            }
            free(w);
            *len = 0;
            return NULL;
        }
    }
    proj_text(path);
    *len = f->len;
    return (const unsigned char *)f->text;
}

static char *normPath(const char *p) {
    char *buf = jb_strdup(p), *out = jb_alloc(strlen(p) + 2);
    out[0] = 0;
    char *segs[1024];
    int n = 0;
    for (char *q = buf; *q; q++)
        if (*q == '\\') *q = '/';
    char *save = NULL;
    for (char *s = strtok_r(buf, "/", &save); s; s = strtok_r(NULL, "/", &save)) {
        if (!strcmp(s, ".")) continue;
        if (!strcmp(s, "..")) {
            if (!n) {
                free(buf);
                free(out);
                return NULL;
            }
            n--;
            continue;
        }
        if (n < 1024) segs[n++] = s;
    }
    for (int i = 0; i < n; i++) {
        if (i) strcat(out, "/");
        strcat(out, segs[i]);
    }
    free(buf);
    return out;
}

char *path_resolve(const char *raw, const char *fromFile) {
    while (*raw == ' ' || *raw == '\t' || *raw == '\n' || *raw == '\r') raw++;
    char *p = jb_strdup(raw);
    size_t L = strlen(p);
    while (L && (p[L - 1] == ' ' || p[L - 1] == '\t' || p[L - 1] == '\n' || p[L - 1] == '\r')) p[--L] = 0;
    for (char *q = p; *q; q++)
        if (*q == '\\') *q = '/';
    int rel = !strncmp(p, "./", 2) || !strncmp(p, "../", 3);
    char *s = p;
    if (*s == '/') s++;
    char *full = jb_alloc(strlen(fromFile) + strlen(s) + 3);
    full[0] = 0;
    if (rel) {
        strcpy(full, fromFile);
        char *sl = strrchr(full, '/');
        if (sl) sl[1] = 0;
        else full[0] = 0;
        if (!*full) strcpy(full, "/");
    }
    strcat(full, s);
    char *r = normPath(full);
    free(full);
    free(p);
    return r;
}

/* ---------- 실행 파일 안에 묶은 프로젝트 (편집기의 EXE 변환) ----------
 *   실행 파일 끝: … "JBPK" u32 개수 · (u32 경로 길이 · 경로 · u32 크기 · 내용)… · u64 시작 위치 · "JBPAYLD1"
 *   쓰는 파일 (genJson · 저장) 은 실행 파일 옆 "<이름>_data" 폴더 — 다음 실행 때 묶은 파일보다 먼저 읽음
 */
static char *selfExe(void) {
#ifdef JB_CONSOLE
    return jb_strdup(jbp_game()); /* 게임 묶음 game.jbp (runtime/console) */
#elif defined(_WIN32)
    wchar_t w[32768];
    DWORD n = GetModuleFileNameW(NULL, w, 32767);
    if (!n) return NULL;
    w[n] = 0;
    int L = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *r = jb_alloc(L + 1);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, r, L, NULL, NULL);
    for (char *q = r; *q; q++)
        if (*q == '\\') *q = '/';
    return r;
#elif defined(__APPLE__)
    char buf[PATH_MAX];
    uint32_t sz = sizeof buf;
    if (_NSGetExecutablePath(buf, &sz)) return NULL;
    char *r = realpath(buf, NULL);
    if (!r) return jb_strdup(buf);
    char *o = jb_strdup(r);
    free(r);
    return o;
#else
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return NULL;
    buf[n] = 0;
    return jb_strdup(buf);
#endif
}

/* 맥: 게임.app/Contents/MacOS/게임 → 프로젝트는 실행 파일 밖 ../Resources/game.jbp (끝에 붙이면 서명이 깨짐) */
static char *macPayload(const char *exe) {
#ifdef __APPLE__
    const char *sl = strrchr(exe, '/');
    if (!sl) return NULL;
    char *p = jb_fmt("%.*s/../Resources/game.jbp", (int)(sl - exe), exe);
    FILE *f = fopen(p, "rb");
    if (f) {
        fclose(f);
        return p;
    }
    free(p);
    p = jb_fmt("%s.jbp", exe); /* jdh run 이 실행기 옆에 둔 것 */
    f = fopen(p, "rb");
    if (f) {
        fclose(f);
        return p;
    }
    free(p);
#else
    (void)exe;
#endif
    return NULL;
}

static uint32_t rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static int loadPayload(const char *exe) {
    FILE *f = fopen(exe, "rb");
    if (!f) return 0;
    unsigned char tail[16];
    if (fseek(f, -16, SEEK_END) || fread(tail, 1, 16, f) != 16 || memcmp(tail + 8, "JBPAYLD1", 8)) {
        fclose(f);
        return 0;
    }
    uint64_t off = 0;
    for (int i = 7; i >= 0; i--) off = off << 8 | tail[i];
    long end = ftell(f) - 16;
    if ((long)off >= end) {
        fclose(f);
        return 0;
    }
    size_t len = (size_t)(end - (long)off);
    unsigned char *b = jb_alloc(len);
    fseek(f, (long)off, SEEK_SET);
    if (fread(b, 1, len, f) != len || len < 8 || memcmp(b, "JBPK", 4)) {
        fclose(f);
        free(b);
        return 0;
    }
    fclose(f);
    uint32_t n = rd32(b + 4);
    size_t p = 8;
    for (uint32_t i = 0; i < n && p + 8 <= len; i++) {
        uint32_t pl = rd32(b + p);
        p += 4;
        if (pl > len - p || len - p - pl < 4) break;
        char *path = jb_strndup((char *)b + p, pl);
        p += pl;
        uint32_t dl = rd32(b + p);
        p += 4;
        if (dl > len - p) {
            free(path);
            break;
        }
#if defined(__APPLE__) && defined(__aarch64__)
        if (!strncmp(path, "__python/mac-x64/", 17)) {
            p += dl;
            free(path);
            continue;
        } /* 다른 CPU 의 파이썬 */
#elif defined(__APPLE__)
        if (!strncmp(path, "__python/mac-arm64/", 19)) {
            p += dl;
            free(path);
            continue;
        }
#endif
        P.files = jb_realloc(P.files, sizeof(SrcFile) * (P.nfiles + 1));
        SrcFile *sf = &P.files[P.nfiles++];
        sf->path = path;
        sf->head = 0;
        char *t = jb_alloc(dl + 1);
        memcpy(t, b + p, dl);
        t[dl] = 0;
        p += dl;
        size_t L = dl;
        if (isText(path) && !endsWith(path, ".tl")) {
            char *w = t;
            for (char *q = t; q < t + L; q++)
                if (!(*q == '\r' && q[1] == '\n')) *w++ = *q;
            *w = 0;
            L = w - t;
        }
        sf->text = t;
        sf->len = L;
    }
    free(b);
    return P.nfiles > 0;
}

/* 코드 파일 — 게임이 저장하는 데이터가 아님 */
static int isCode(const char *p) {
    static const char *E[] = {".jb",  ".jbl", ".jbs", ".jbx", ".py",  ".pyc", ".pyd", ".js", ".mjs",
                              ".cjs", ".c",   ".h",   ".cpp", ".hpp", ".cc",  ".cs",  NULL};
    for (int i = 0; E[i]; i++)
        if (endsWith(p, E[i])) return 1;
    return !strcmp(p, "jdh.lock");
}

/* 저장 폴더의 파일이 묶은 파일을 덮음 (코드 파일은 덮지도 더하지도 않음 — EXE 안의 코드만 돎) */
static void overlay(const char *dir, const char *rel) {
    char full[PATH_MAX];
    snprintf(full, sizeof full, "%s%s%s", dir, *rel ? "/" : "", rel);
    DIR *d = opendir(full);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char r2[PATH_MAX];
        snprintf(r2, sizeof r2, "%s%s%s", rel, *rel ? "/" : "", e->d_name);
        char f2[PATH_MAX * 2];
        snprintf(f2, sizeof f2, "%s/%s", dir, r2);
        struct stat st;
        if (stat(f2, &st)) continue;
        if (S_ISDIR(st.st_mode)) {
            if (!*rel && !strcmp(r2, "python")) { /* 실행기가 풀어 둔 파이썬 — 저장 파일이 아님 (읽으면 수십 MB) */
                char m1[PATH_MAX * 2 + 40];
                struct stat ms;
                snprintf(m1, sizeof m1, "%s/common/lib/python313.zip", f2);
                if (!stat(m1, &ms)) continue;
                snprintf(m1, sizeof m1, "%s/python313.dll", f2);
                if (!stat(m1, &ms)) continue;
            }
            /* 실행기가 풀어 둔 lib/site */
            if (!*rel && !strcmp(r2, "site")) {
                int own = 0;
                for (int i = 0; i < P.nfiles && !own; i++) own = !strncmp(P.files[i].path, "lib/site/", 9);
                if (own) continue;
            }
            overlay(dir, r2);
            continue;
        }
        if (isCode(r2)) continue;
        size_t L;
        char *t = readAll(f2, &L);
        if (!t) continue;
        SrcFile *sf = NULL;
        for (int i = 0; i < P.nfiles; i++)
            if (!strcmp(P.files[i].path, r2)) sf = &P.files[i];
        if (!sf) {
            P.files = jb_realloc(P.files, sizeof(SrcFile) * (P.nfiles + 1));
            sf = &P.files[P.nfiles++];
            sf->path = jb_strdup(r2);
            sf->head = 0;
        } else free(sf->text);
        sf->text = t;
        sf->len = L;
    }
    closedir(d);
}

/* ---------- project.jbs ---------- */
static void readJbs(const char *pickMain) {
    const char *jbs = NULL;
    int njbs = 0;
    for (int i = 0; i < P.nfiles; i++)
        if (!strchr(P.files[i].path, '/') && endsWith(P.files[i].path, ".jbs")) {
            if (!jbs) jbs = P.files[i].path;
            njbs++;
        }
    if (!jbs)
        jb_fail("", 1, "프로젝트 최상위에 .jbs 파일이 없습니다 (디렉토리임을 나타내는 프로젝트 파일이 필요합니다)");
    if (njbs > 1) jb_fail(jbs, 1, ".jbs 파일이 여러 개입니다");
    const char *src = proj_text(jbs);
    int ver = -1, ln = 0;
    const char *p = src;
    /* BOM 있는 UTF-8 (메모장 · PowerShell 이 붙임) */
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    while (*p) {
        const char *e = strchr(p, '\n');
        if (!e) e = p + strlen(p);
        ln++;
        char *line = jb_strndup(p, e - p);
        /* 줄 처음이나 공백 뒤의 // 만 주석 */
        for (char *q = line; *q; q++)
            if (q[0] == '/' && q[1] == '/' && (q == line || q[-1] == ' ' || q[-1] == '\t')) {
                *q = 0;
                break;
            }
        char *a = line;
        while (*a == ' ' || *a == '\t' || *a == '\r') a++;
        size_t L = strlen(a);
        while (L && (a[L - 1] == ' ' || a[L - 1] == '\t' || a[L - 1] == '\r')) a[--L] = 0;
        if (*a) {
            if (ver < 0) {
                if (strncmp(a, "jbs", 3) || !(a[3] == ' ' || a[3] == '\t'))
                    jb_fail(jbs, ln, "프로젝트 파일의 첫 줄은 'jbs 1' 이어야 합니다");
                char *v = a + 3;
                while (*v == ' ' || *v == '\t') v++;
                for (char *q = v; *q; q++)
                    if (*q < '0' || *q > '9') jb_fail(jbs, ln, "프로젝트 파일의 첫 줄은 'jbs 1' 이어야 합니다");
                ver = atoi(v);
                if (ver != 1) jb_fail(jbs, ln, "지원하지 않는 jbs 버전입니다: %d", ver);
            } else {
                char *eq = strchr(a, '=');
                char *k = a;
                size_t kl = 0;
                while (k[kl] && (k[kl] == '_' || (k[kl] >= 'A' && k[kl] <= 'Z') || (k[kl] >= 'a' && k[kl] <= 'z')))
                    kl++;
                char *after = k + kl;
                while (*after == ' ' || *after == '\t') after++;
                if (!kl || !eq || after != eq) jb_fail(jbs, ln, "'키 = 값' 형식이어야 합니다 (예: main = main.jb)");
                char *v = eq + 1;
                while (*v == ' ' || *v == '\t') v++;
                if (kl == 4 && !strncmp(k, "name", 4)) P.name = jb_strdup(v);
                else if (kl == 4 && !strncmp(k, "main", 4)) P.main = jb_strdup(v);
                else if (kl == 2 && !strncmp(k, "id", 2)) {
                }
                /* 프로젝트 일련번호 (Emulator 의 매크로 · 지점 자리 · 0.9.3) — 실행에는 안 씀 */
                else if (kl == 4 && !strncmp(k, "icon", 4)) {
                } /* 빌드 아이콘 (jdh build exe/html/apk · 0.10.1) — 실행에는 안 씀 */
                else if (kl == 14 && !strncmp(k, "hide_directory", 14)) {
                    if (strcmp(v, "0") && strcmp(v, "1"))
                        jb_fail(
                            jbs, ln,
                            "hide_directory 는 1 (오류 메시지의 파일 이름을 가림 · 기본) 또는 0 (보임) 입니다 (받은 값: %s)",
                            v);
                    JB_HIDEDIR = v[0] == '1';
                } else {
                    k[kl] = 0;
                    jb_fail(jbs, ln, "알 수 없는 항목 '%s' (사용 가능: name, main, icon, hide_directory)", k);
                }
            }
        }
        free(line);
        p = *e ? e + 1 : e;
    }
    if (ver < 0) jb_fail(jbs, 1, "프로젝트 파일에 'jbs 1' 줄이 필요합니다");
    /* 실행할 파일: 지정한 .jb → project.jbs 의 main → main.jb (편집기의 pickMain) */
    char *m = NULL;
    if (pickMain) {
        char *n = normPath(pickMain);
        if (n && proj_file(n) && (endsWith(n, ".jb") || rt_foreign_kind(n))) m = n;
        else jb_fail("", 1, "실행할 .jb 파일이 없습니다: %s", pickMain);
    }
    if (!m && P.main) {
        char *n = normPath(P.main);
        if (n && proj_file(n)) m = n;
    }
    if (!m && proj_file("main.jb")) m = jb_strdup("main.jb");
    if (!m || !(endsWith(m, ".jb") || rt_foreign_kind(m)))
        jb_fail("", 1, "실행할 .jb (· .py · .c) 파일이 없습니다: %s", m ? m : (P.main ? P.main : "main.jb"));
    P.main = proj_file(m)->path;
}

#ifndef JB_WASM
/* node · python · php 서버 EXE (jdh build exe 가 서버 프로젝트를 묶은 것): project.jbs 의 main 이 .js · .py · .php 면
 *   프로젝트 파일을 <EXE 이름>_data/ 에 풀고 (그 폴더에 서버가 만든 다른 파일은 그대로) · EXE 옆 serverSettings.json
 *     이 있으면 그것을 덮어 · 그 폴더에서 node · python · php 로 돌림 (이 콘솔 창 그대로)
 *   돌려줌: 종료 코드 · JB 서버 (게임) 면 -1 */
static void mkParents(const char *path) {
    char *d = jb_strdup(path);
    for (char *q = d + 1; *q; q++)
        if (*q == '/') {
            *q = 0;
            mkdir(d, 0755);
            *q = '/';
        }
    free(d);
}

static int runOtherServer(const char *exeDir) {
    const char *jbs = NULL;
    for (int i = 0; i < P.nfiles; i++)
        if (endsWith(P.files[i].path, ".jbs") && !strchr(P.files[i].path, '/')) jbs = P.files[i].text;
    if (!jbs) return -1;
    const char *m = strstr(jbs, "\nmain");
    if (!m) return -1;
    m = strchr(m, '=');
    if (!m) return -1;
    m++;
    while (*m == ' ' || *m == '\t') m++;
    size_t ml = strcspn(m, "\r\n");
    while (ml && (m[ml - 1] == ' ' || m[ml - 1] == '\t')) ml--;
    char *mainf = jb_strndup(m, ml);
    int py = endsWith(mainf, ".py"), ph = endsWith(mainf, ".php"),
        js = endsWith(mainf, ".js") || endsWith(mainf, ".mjs") || endsWith(mainf, ".cjs");
    if (!py && !js && !ph) {
        free(mainf);
        return -1;
    }
    if (!ph) { /* .py · .js 로 시작하는 게임 (JawHelper 를 쓰거나 서버 설정이 없는 것) 은 실행기 안에서 */
        const char *t = NULL;
        int set = 0;
        for (int i = 0; i < P.nfiles; i++) {
            if (!strcmp(P.files[i].path, mainf)) t = P.files[i].text;
            if (!strcmp(P.files[i].path, "serverSettings.json")) set = 1;
        }
        if (!set || (t && strstr(t, "JawHelper"))) {
            free(mainf);
            return -1;
        }
    }
    for (int i = 0; i < P.nfiles; i++) {
        char *fp = jb_fmt("%s/%s", P.root, P.files[i].path);
        mkParents(fp);
        FILE *f = fopen(fp, "wb");
        if (f) {
            fwrite(P.files[i].text, 1, P.files[i].len, f);
            fclose(f);
        }
        free(fp);
    }
    {
        char *src = jb_fmt("%s/serverSettings.json", exeDir);
        size_t L;
        char *t = readAll(src, &L); /* EXE 옆 설정이 먼저 */
        if (t) {
            char *dst = jb_fmt("%s/serverSettings.json", P.root);
            FILE *f = fopen(dst, "wb");
            if (f) {
                fwrite(t, 1, L, f);
                fclose(f);
            }
            free(dst);
            free(t);
        }
        free(src);
    }
    if (chdir(P.root)) {
        fprintf(stderr, "폴더를 열 수 없습니다: %s\n", P.root);
        return 1;
    }
#ifdef _WIN32
#define HAVE(x) (system("where " x " >nul 2>nul") == 0)
    const char *tool = js               ? (HAVE("node") ? "node" : NULL)
                       : ph             ? (HAVE("php") ? "php" : NULL)
                       : HAVE("py")     ? "py -3"
                       : HAVE("python") ? "python"
                                        : NULL;
#else
#define HAVE(x) (system("command -v " x " >/dev/null 2>&1") == 0)
    const char *tool = js                ? (HAVE("node") ? "node" : NULL)
                       : ph              ? (HAVE("php") ? "php" : NULL)
                       : HAVE("python3") ? "python3"
                       : HAVE("python")  ? "python"
                                         : NULL;
#endif
#undef HAVE
    if (!tool) {
        const char *nm = js ? "Node.js" : ph ? "PHP" : "Python";
        fprintf(stderr, "%s 이(가) 없습니다 — 이 서버 EXE 는 그 PC 의 %s 로 돕니다 (%s 에서 설치하십시오)\n", nm, nm,
                js   ? "https://nodejs.org"
                : ph ? "https://www.php.net"
                     : "https://www.python.org");
#ifdef _WIN32
        system("pause");
#endif
        return 1;
    }
    char *cmd = jb_fmt("%s \"%s\"", tool, mainf);
    printf("▶ %s %s  (%s)\n", tool, mainf, P.root);
    fflush(stdout);
    int r = system(cmd);
#ifndef _WIN32
    if (r != -1 && WIFEXITED(r)) r = WEXITSTATUS(r);
#else
    if (r) {
        printf("\n서버가 끝났습니다 (종료 코드 %d). 아무 키나 누르면 창을 닫습니다.\n", r);
        fflush(stdout);
        system("pause >nul");
    }
#endif
    free(cmd);
    free(mainf);
    return r;
}

static void usage(const char *a0) {
    fprintf(stderr,
            "Jawbreaker (C 판)\n"
            "사용법: %s [옵션] <프로젝트 폴더 | 프로젝트 안의 파일.jb>\n"
            "  폴더 안의 .jbs 를 읽고 main 파일을 실행합니다 (파일.jb 를 주면 그 파일을 실행).\n"
            "옵션:\n"
            "  --size WxH        창 크기 (기본 1280x720)\n"
            "  --fullscreen      전체 화면\n"
            "  --check           검사만 하고 실행하지 않음\n"
            "  --main 파일.jb    project.jbs 의 main 대신 이 파일을 실행 (프로젝트 안의 경로)\n"
            "  --no-box          오류를 메시지 상자로 보이지 않음 (콘솔에만)\n"
            "  --mute            소리 끔\n"
            "  --shot 파일.png --shot-at ms   그 시각의 화면을 PNG 로 저장하고 끝 (테스트용)\n"
            "  --keys \"ms:키:d|u,…\"   그 시각에 키를 누르고 뗌 (테스트용)\n"
            "  --record 파일.mp4 [--rec-fps n --rec-kbps n --rec-macro 키.txt --rec-stop 파일 --rec-status 파일 "
            "--rec-max ms --rec-sound 0|1]   숨긴 창을 영상으로 (Recorder)\n"
            "  --log             시스템 메시지(귀속 · 장면 등)도 찍음\n",
            a0);
}

/* Dev. 의 실시간 검사: JB_CHECK_SRC="프로젝트 기준 경로|임시 파일|경로|임시 파일…" — 그 파일들을 저장하지 않은 글 (임시
 * 파일) 로 바꿔서 검사 · 첫 것 = 지금 고치는 파일 · 나머지 = 저장하지 않은 다른 탭 */
static void checkSrcOverride(void) {
    const char *e = getenv("JB_CHECK_SRC");
    if (!e || !*e || !RT_OPT.checkOnly) return;
    for (int first = 1; e && *e; first = 0) {
        const char *bar = strchr(e, '|'), *z = bar ? strchr(bar + 1, '|') : NULL;
        if (!bar) return;
        if (!z) z = bar + strlen(bar);
        char rel[PATH_MAX], tmp[PATH_MAX];
        size_t rl = (size_t)(bar - e), tl = (size_t)(z - bar - 1);
        if (rl >= sizeof rel || tl >= sizeof tmp) return;
        memcpy(rel, e, rl);
        rel[rl] = 0;
        memcpy(tmp, bar + 1, tl);
        tmp[tl] = 0;
        e = *z ? z + 1 : NULL;
        for (char *q = rel; *q; q++)
            if (*q == '\\') *q = '/';
        size_t L;
        char *t = readAll(tmp, &L);
        if (!t) continue;
        char *w = t;
        for (char *q = t; *q; q++)
            if (!(*q == '\r' && q[1] == '\n')) *w++ = *q;
        *w = 0;
        L = (size_t)(w - t);
        SrcFile *f = proj_file(rel);
        if (!f) continue;
        f->text = t;
        f->len = L;
        extern const char *JB_CHECK_REL;
        if (first) JB_CHECK_REL = f->path;
    }
}
#ifdef _WIN32
/* 노트북 (내장 + 외장 그래픽) 에서 Windows 가 이 EXE 를 내장 그래픽에 두지 않도록 — NVIDIA Optimus · AMD PowerXpress
 * 가 읽는 표시 */
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
#endif
int main(int argc, char **argv) {
#ifdef JB_CONSOLE
    static char *noArg[] = {"game", NULL};
    jbp_init();
    if (argc < 1 || !argv || !argv[0]) {
        argc = 1;
        argv = noArg;
    }
#endif
#if !defined(_WIN32) && !defined(JB_WASM)
    {
        extern int py_main(int, char **);
        if (argc > 2 && !strcmp(argv[1], "--python")) return py_main(argc - 1, argv + 1);
    }
#endif
#if defined(_WIN32) && defined(JB_HIDECON)
    /* 창 게임 EXE: 탐색기에서 더블클릭해 콘솔이 이 EXE 혼자의 것이면 닫음 (cmd · PowerShell · Dev. 에서 부르면 그대로
     * — 출력이 그 창 · 파이프로 감) */
    {
        DWORD pl[2];
        if (!getenv("JDH_KEEPCON") && GetConsoleWindow() && GetConsoleProcessList(pl, 2) == 1) FreeConsole();
    }
#endif
    { /* 실행 파일이 있는 폴더 (기본 글꼴 찾기) */
#ifndef _WIN32
        char *se = selfExe();
        if (se) {
            char *sl = strrchr(se, '/');
            if (sl) {
                *sl = 0;
                JB_EXE_DIR = se;
            } else free(se);
        }
#endif
        if (!strcmp(JB_EXE_DIR, ".") && strchr(argv[0], '/')) {
            char *d = jb_strdup(argv[0]);
            *strrchr(d, '/') = 0;
            JB_EXE_DIR = d;
        }
    }
    const char *target = NULL, *mainOpt = NULL, *cgenOut = NULL;
    int noBox = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
            usage(argv[0]);
            return 0;
        } else if (!strcmp(a, "--ref") &&
                   i + 1 < argc) { /* 화면 단위의 기준 (JDH_RUN_REF 와 같음 · Emulator 미리보기) */
#ifdef _WIN32
            _putenv_s("JDH_RUN_REF", argv[++i]);
#else
            setenv("JDH_RUN_REF", argv[++i], 1);
#endif
        } else if (!strcmp(a, "--size") && i + 1 < argc) {
            sscanf(argv[++i], "%dx%d", &RT_OPT.winW, &RT_OPT.winH);
        } else if (!strcmp(a, "--fullscreen")) RT_OPT.fullscreen = 1;
        else if (!strcmp(a, "--check")) RT_OPT.checkOnly = 1;
        /* 컴파일러 1단계: 값 함수를 C 로 (cgen.c) */
        else if (!strcmp(a, "--cgen") && i + 1 < argc) {
            cgenOut = argv[++i];
            RT_OPT.checkOnly = 1;
        }
        /* 프로젝트 안의 다른 .jb 를 main 으로 (jdh run --main server.jb) */
        else if (!strcmp(a, "--main") && i + 1 < argc)
            mainOpt = argv[++i];
        else if (!strcmp(a, "--no-box")) noBox = 1;
        /* jdh run · check: 오류는 콘솔에만 (메시지 상자 없이) */
        else if (!strcmp(a, "--debug"))
            RT_OPT.debug = 1; /* 디버거: 표준 입력으로 중단점 · 명령 · 표준 출력에 @@JBDBG 줄 */
        else if (!strcmp(a, "--mute")) RT_OPT.mute = 1;
        else if (!strcmp(a, "--log")) RT_OPT.sysLog = 1;
        else if (!strcmp(a, "--shot") && i + 1 < argc) RT_OPT.shot = argv[++i];
        else if (!strcmp(a, "--shot-at") && i + 1 < argc) RT_OPT.shotAt = atof(argv[++i]);
        else if (!strcmp(a, "--keys") && i + 1 < argc) RT_OPT.keys = argv[++i];
        else if (!strncmp(a, "--rec", 5) && i + 1 < argc && rec_arg(a, argv[i + 1])) i++; /* Recorder 녹화 (rec.c) */
        /* 창을 숨긴 채 (--shot 과 함께 · Dev. 의 Emulator 플러그인 미리보기) */
        else if (!strcmp(a, "--hide")) RT_OPT.hide = 1;
        else if (a[0] == '-') {
            usage(argv[0]);
            return 2;
        } else target = a;
    }
#ifdef _WIN32
    /* 콘솔 창이면 VT (색 · 링크) 를 켬 — 켜지 않으면 링크 [[…]] 는 주소만 (파이프 · 파일은 그대로 표시 문자 →
     * JawBreaker Dev. 의 로그 칸이 읽음) */
    {
        HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD md;
        if (h && h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &md))
            RT_LINK_VT = SetConsoleMode(h, md | 0x0004 /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */) ? 1 : 0;
    }
    timeBeginPeriod(1); /* 1ms 타이머 (틱 · 프레임 간격) */
#endif
    emu_init(); /* Emulator (JDH_RUN_* · 없으면 아무것도 안 함) */
    rec_init(); /* --record: 걸음 시계 · 매크로 */
    char *exe = selfExe(), *mpl = exe && !target ? macPayload(exe) : NULL;
    if (!target && exe && loadPayload(mpl ? mpl : exe)) { /* 편집기에서 EXE 로 변환한 게임 */
        RT_OPT.box = !noBox;
        char *dir = jb_strdup(exe);
        char *sl = strrchr(dir, '/');
        if (sl) *sl = 0;
        JB_EXE_DIR = dir;
        char *base = sl ? sl + 1 : exe;
        size_t bl = strlen(base);
        if (bl > 4 && (!strcmp(base + bl - 4, ".exe") || !strcmp(base + bl - 4, ".EXE"))) bl -= 4;
        P.root = jb_fmt("%s/%.*s_data", dir, (int)bl, base);
        /* .app 안은 쓰면 서명이 깨짐 → ~/Library/Application Support/<이름> */
        if (mpl && strstr(mpl, "/Resources/game.jbp")) {
            const char *h = getenv("HOME");
            char *as = jb_fmt("%s/Library/Application Support", h && *h ? h : "/tmp");
            mkdir(as, 0755);
            P.root = jb_fmt("%s/%.*s", as, (int)bl, base);
        }
#ifdef JB_CONSOLE
        P.root = jb_strdup(jbp_save_dir());
#endif
        /* Emulator 지점마다 따로 */
        if (emu_data_dir()) {
            P.root = jb_strdup(emu_data_dir());
            for (char *q = P.root; *q; q++)
                if (*q == '\\') *q = '/';
        }
        mkdir(P.root, 0755);
        {
            const char *sn = getenv("JDH_RUN_SNAP");
            if (sn && *sn) emu_copy_tree(P.root, sn);
        } /* 지점의 처음 파일 상태 */
        {
            int r = runOtherServer(dir);
            if (r >= 0) return r;
        } /* node · python · php 서버 EXE */
        overlay(P.root, "");
        qsort(P.files, P.nfiles, sizeof(SrcFile), cmpFile);
        checkSrcOverride();
        JB_BUILT = !noBox; /* --no-box = jdh run · check · Dev. 의 ▶ (프로젝트를 붙여 돌리지만 개발 중) */
        readJbs(mainOpt);
        jb_build();
        if (cgenOut) return cgen_write(cgenOut);
        if (RT_OPT.checkOnly) {
            printf("검사 통과: %s\n", P.main);
            return 0;
        }
        cgen_link();
        jb_run();
        return RUN_ERRORS ? 1 : 0;
    }
    if (!target) {
        usage(argv[0]);
        return 2;
    }
    char *rp = realpath(target, NULL);
    if (!rp) {
        fprintf(stderr, "열 수 없습니다: %s\n", target);
        return 1;
    }
    for (char *q = rp; *q; q++)
        if (*q == '\\') *q = '/';
    struct stat st;
    stat(rp, &st);
    const char *pick = NULL;
    if (!S_ISDIR(st.st_mode)) { /* 파일 → 위로 올라가며 .jbs 가 있는 폴더 */
        char *dir = jb_strdup(rp);
        char *sl = strrchr(dir, '/');
        if (sl) *sl = 0;
        char *found = NULL;
        for (char *d = jb_strdup(dir);;) {
            DIR *dd = opendir(d);
            int has = 0;
            if (dd) {
                struct dirent *e;
                while ((e = readdir(dd)))
                    if (endsWith(e->d_name, ".jbs")) has = 1;
                closedir(dd);
            }
            if (has) {
                found = d;
                break;
            }
            char *s2 = strrchr(d, '/');
            if (!s2 || s2 == d) break;
            *s2 = 0;
        }
        if (!found) {
            fprintf(stderr, ".jbs 프로젝트 파일이 있는 폴더를 찾을 수 없습니다: %s\n", target);
            return 1;
        }
        P.root = found;
        pick = jb_strdup(rp + strlen(found) + 1);
    } else {
        P.root = rp;
        pick = mainOpt;
    }
    scan(P.root, "");
    qsort(P.files, P.nfiles, sizeof(SrcFile), cmpFile);
    checkSrcOverride();
    readJbs(pick);
    jb_build();
    if (cgenOut) return cgen_write(cgenOut);
    if (RT_OPT.checkOnly) {
        printf("검사 통과: %s (라이브러리 %d · 코드 파일 %d)\n", P.main, P.nlibs, P.ntasks);
        return 0;
    }
    cgen_link();
    jb_run();
    return RUN_ERRORS ? 1 : 0;
}
#else
/* wasm 판: JS 가 프로젝트 파일을 넣고 (jbw_file · 내용은 jbw_alloc 으로 받은 자리 · 끝에 0) 검사 (jbw_build) */
__attribute__((export_name("jbw_file"))) void jbw_file(const char *path, char *data, int len) {
    P.files = jb_realloc(P.files, sizeof(SrcFile) * (P.nfiles + 1));
    SrcFile *sf = &P.files[P.nfiles++];
    sf->path = jb_strdup(path);
    sf->head = 0;
    sf->text = data;
    sf->len = (size_t)len;
    if (isText(path) && !endsWith(path, ".tl")) {
        char *w = data;
        for (char *q = data; q < data + len; q++)
            if (!(*q == '\r' && q[1] == '\n')) *w++ = *q;
        *w = 0;
        sf->len = w - data;
    }
}

__attribute__((export_name("jbw_build"))) void jbw_build(const char *pick) {
    P.root = "";
    qsort(P.files, P.nfiles, sizeof(SrcFile), cmpFile);
    JB_BUILT = 1;
    readJbs(pick && *pick ? pick : NULL);
    jb_build();
    cgen_link();
}
#endif
