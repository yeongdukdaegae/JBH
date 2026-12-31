/* jdh_port.h — OS 공통 플러그인 도우미 (헤더만 · jdh_plugin.h 다음에 include)
 *   OS 마다 다른 것 (파일 · 폴더 · 경로 · wchar_t 크기) 을 한곳에 — 플러그인 코드는 이것만 쓰면 Windows · 리눅스 ·
 *     맥에서 같게 돎
 *   글: 플러그인 안에서 wchar_t 로 다루고 싶으면 jpU2W · jpW2U 로 바꿈 (Windows = UTF-16 · 리눅스 · 맥 = UTF-32 를 알아서)
 *   경로: JP_SEP (Windows '\\' · 그 밖 '/') · jpNorm (. · .. 정리 · / \\ 맞춤) · jpExists · jpIsDir
 *   폴더: jpDirEach(폴더, 함수, ud) — 이름마다 fn(이름, 전체 경로, 폴더인지, ud) · 0 을 돌려주면 멈춤
 *   파일: jpReadW(경로) = UTF-8 파일 → wchar_t 글 (BOM 빼고 · free 로 풂 · 1 MB 까지) */
#ifndef JDH_PORT_H
#define JDH_PORT_H
#include <wchar.h>
#include <wctype.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#ifdef _WIN32
#define JP_SEP L'\\'
#define JP_SEPS L"\\"
#else
#include <dirent.h>
#include <sys/stat.h>
#define JP_SEP L'/'
#define JP_SEPS L"/"
#endif
#ifndef MAX_PATH
#define MAX_PATH 1024 /* 리눅스 · 맥: 플러그인 안의 경로 칸 (wchar_t 4 바이트라 4096 이면 노드마다 16 KB) */
#endif
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
static int jpIcmp(const wchar_t *a, const wchar_t *b) {
    for (;; a++, b++) {
        wint_t x = towlower((wint_t)*a), y = towlower((wint_t)*b);
        if (x != y) return x < y ? -1 : 1;
        if (!x) return 0;
    }
}

static int jpNicmp(const wchar_t *a, const wchar_t *b, size_t n) {
    for (; n; n--, a++, b++) {
        wint_t x = towlower((wint_t)*a), y = towlower((wint_t)*b);
        if (x != y) return x < y ? -1 : 1;
        if (!x) return 0;
    }
    return 0;
}

static wchar_t *jpWdup(const wchar_t *s) {
    size_t n = wcslen(s) + 1;
    wchar_t *d = (wchar_t *)malloc(n * sizeof(wchar_t));
    if (d) memcpy(d, s, n * sizeof(wchar_t));
    return d;
}

/* UTF-8 → wchar_t (새 글 · n = 바이트 수 · -1 = 끝까지) */
static wchar_t *jpU2Wn(const char *s, long n) {
    if (!s) s = "";
    if (n < 0) n = (long)strlen(s);
    wchar_t *o = (wchar_t *)malloc(((size_t)n + 1) * sizeof(wchar_t));
    size_t k = 0;
    long i = 0;
    if (!o) return NULL;
    while (i < n) {
        unsigned c = (unsigned char)s[i];
        unsigned cp;
        int m;
        if (c < 0x80) {
            cp = c;
            m = 1;
        } else if ((c >> 5) == 6 && i + 1 < n) {
            cp = ((c & 31) << 6) | (s[i + 1] & 63);
            m = 2;
        } else if ((c >> 4) == 14 && i + 2 < n) {
            cp = ((c & 15) << 12) | ((s[i + 1] & 63) << 6) | (s[i + 2] & 63);
            m = 3;
        } else if ((c >> 3) == 30 && i + 3 < n) {
            cp = ((c & 7) << 18) | ((s[i + 1] & 63) << 12) | ((s[i + 2] & 63) << 6) | (s[i + 3] & 63);
            m = 4;
        } else {
            cp = c;
            m = 1;
        }
        i += m;
        /* Windows: surrogate 둘 */
        if (sizeof(wchar_t) == 2 && cp >= 0x10000) {
            cp -= 0x10000;
            o[k++] = (wchar_t)(0xD800 | (cp >> 10));
            o[k++] = (wchar_t)(0xDC00 | (cp & 0x3FF));
        } else o[k++] = (wchar_t)cp;
    }
    o[k] = 0;
    return o;
}

static wchar_t *jpU2W(const char *s) { return jpU2Wn(s, -1); }

/* wchar_t → UTF-8 (새 글) */
static char *jpW2U(const wchar_t *w) {
    if (!w) w = L"";
    size_t n = wcslen(w);
    char *o = (char *)malloc(n * 4 + 1), *q = o;
    if (!o) return NULL;
    for (size_t i = 0; i < n; i++) {
        unsigned c = (unsigned)w[i];
        if (sizeof(wchar_t) == 2 && c >= 0xD800 && c < 0xDC00 && i + 1 < n && (unsigned)w[i + 1] >= 0xDC00 &&
            (unsigned)w[i + 1] < 0xE000) {
            c = 0x10000 + ((c - 0xD800) << 10) + ((unsigned)w[i + 1] - 0xDC00);
            i++;
        }
        if (c < 0x80) *q++ = (char)c;
        else if (c < 0x800) {
            *q++ = (char)(0xC0 | c >> 6);
            *q++ = (char)(0x80 | (c & 63));
        } else if (c < 0x10000) {
            *q++ = (char)(0xE0 | c >> 12);
            *q++ = (char)(0x80 | ((c >> 6) & 63));
            *q++ = (char)(0x80 | (c & 63));
        } else {
            *q++ = (char)(0xF0 | c >> 18);
            *q++ = (char)(0x80 | ((c >> 12) & 63));
            *q++ = (char)(0x80 | ((c >> 6) & 63));
            *q++ = (char)(0x80 | (c & 63));
        }
    }
    *q = 0;
    return o;
}

static FILE *jpOpen(const wchar_t *p, const char *mode) {
#ifdef _WIN32
    wchar_t m[8];
    size_t i = 0;
    for (; mode[i] && i < 7; i++) m[i] = (wchar_t)mode[i];
    m[i] = 0;
    return _wfopen(p, m);
#else
    char *u = jpW2U(p);
    FILE *f = u ? fopen(u, mode) : NULL;
    free(u);
    return f;
#endif
}

static wchar_t *jpReadW(const wchar_t *p) { /* UTF-8 파일 → wchar_t (1 MB 까지) */
    FILE *f = jpOpen(p, "rb");
    if (!f) return NULL;
    char *b = (char *)malloc((1 << 20) + 1);
    if (!b) {
        fclose(f);
        return NULL;
    }
    size_t n = fread(b, 1, 1 << 20, f);
    fclose(f);
    b[n] = 0;
    int off =
        n >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF ? 3 : 0;
    wchar_t *w = jpU2Wn(b + off, (long)n - off);
    free(b);
    return w;
}

static int jpIsDir(const wchar_t *p) {
#ifdef _WIN32
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
#else
    char *u = jpW2U(p);
    struct stat st;
    int r = u && stat(u, &st) == 0 && S_ISDIR(st.st_mode);
    free(u);
    return r;
#endif
}

static int jpExists(const wchar_t *p) {
#ifdef _WIN32
    return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES;
#else
    char *u = jpW2U(p);
    struct stat st;
    int r = u && stat(u, &st) == 0;
    free(u);
    return r;
#endif
}

typedef int (*JpDirFn)(const wchar_t *name, const wchar_t *full, int isDir, void *ud);

static void jpDirEach(const wchar_t *dir, JpDirFn fn, void *ud) { /* 점으로 시작하는 이름도 넘김 (거를지는 fn 이) */
    wchar_t full[MAX_PATH];
#ifdef _WIN32
    wchar_t pat[MAX_PATH];
    swprintf(pat, MAX_PATH, L"%ls\\*", dir);
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(pat, &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        swprintf(full, MAX_PATH, L"%ls\\%ls", dir, f.cFileName);
        if (!fn(f.cFileName, full, (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, ud)) break;
    } while (FindNextFileW(h, &f));
    FindClose(h);
#else
    char *u = jpW2U(dir);
    DIR *d = u ? opendir(u) : NULL;
    struct dirent *e;
    free(u);
    if (!d) return;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        wchar_t *nm = jpU2W(e->d_name);
        if (!nm) continue;
        swprintf(full, MAX_PATH, L"%ls/%ls", dir, nm);
        int r = fn(nm, full, jpIsDir(full), ud);
        free(nm);
        if (!r) break;
    }
    closedir(d);
#endif
}

static void jpNorm(const wchar_t *in, wchar_t *out) { /* / \\ → JP_SEP · . · .. 정리 (절대 경로를 가정) */
    wchar_t t[MAX_PATH];
    wcsncpy(t, in, MAX_PATH - 1);
    t[MAX_PATH - 1] = 0;
    for (wchar_t *q = t; *q; q++)
        if (*q == L'/' || *q == L'\\') *q = JP_SEP;
    wchar_t *seg[256];
    int ns = 0;
    wchar_t pre[8] = L"";
    wchar_t *p = t;
#ifdef _WIN32
    if (p[0] && p[1] == L':') {
        pre[0] = p[0];
        pre[1] = L':';
        pre[2] = 0;
        p += 2;
    }
#endif
    int abs_ = *p == JP_SEP;
    for (wchar_t *s = p, *nx; s && *s; s = nx) {
        while (*s == JP_SEP) s++;
        if (!*s) break;
        nx = wcschr(s, JP_SEP);
        if (nx) *nx++ = 0;
        if (!wcscmp(s, L".")) continue;
        if (!wcscmp(s, L"..")) {
            if (ns) ns--;
            continue;
        }
        if (ns < 256) seg[ns++] = s;
    }
    swprintf(out, MAX_PATH, L"%ls%ls", pre, abs_ ? JP_SEPS : L"");
    for (int i = 0; i < ns; i++) {
        size_t L = wcslen(out);
        if (i && L < MAX_PATH - 1) {
            out[L++] = JP_SEP;
            out[L] = 0;
        }
        wcsncat(out, seg[i], MAX_PATH - 1 - L);
    }
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif
