/* j11_download.c — 내려받기 · 받은 파일 확인
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- 업데이트 ----------
 *   새 버전은 GitHub 릴리스에: jdh-latest.txt (버전 · 목록의 SHA-256) · jdh-manifest.txt (파일 목록) · jdh-*.pack
 *     (파일을 이어 붙인 묶음)
 *   방식 (바뀐 파일을 미리 앎 · 0.8.6 부터): jdh-changes.txt 가 파일마다 "마지막으로 바뀐 버전" 과 지워진 파일을 알려 줌
 *     → 지금 버전보다 뒤에 바뀐 파일 · 없거나 크기가 다른 파일만 묶음에서 그 자리(Range)만 받음 (설치된 파일을 모두
 *       검사하지 않음)
 *     → 받은 파일을 다시 SHA-256 으로 검사 → 모두 맞을 때만 한꺼번에 바꿈 (하나라도 틀리면 아무것도 바꾸지 않음 ·
 *       바꾸다 실패하면 되돌림)
 *   무결성 검사 (설치된 파일마다 크기 · SHA-256 대조): 같은 버전일 때 · --repair · jdh-changes.txt 가 없거나 맞지 않을 때.
 *   jdh-changes.txt:  "JDHUPDATE 1" · "version 0.8.6" · "manifest <크기> <sha256>" (jdh-latest.txt 와 같아야 함)
 *                     · "since <버전> <경로>" (지금 파일마다) · "gone <버전> <경로>" (지워진 파일)
 *     — CI 가 지난 릴리스의 목록 (jdh pack-update … --prev <폴더>) 과 SHA-256 을 비교해 만듦. 0.8.5 이하는 이 파일을
 *       모르고 무결성 검사로 업데이트함.
 *   jdh-latest.txt:   "JDHUPDATE 1" · "version 0.6.0" · "manifest <크기> <sha256>"
 *   jdh-manifest.txt: "JDHUPDATE 1" · "version 0.6.0" · "file <묶음> <시작> <크기> <sha256> <경로>" …
 *   JDH_UPDATE_URL = 받는 곳을 바꿈 (http(s) 주소 또는 폴더 · 시험용) · JDH_NO_UPDATE=1 = 시작할 때 확인하지 않음
 */
#define JDH_UPDATE_BASE "https://github.com/yeongdukdaegae/JBH/releases"
#define UPD_GAP 65536 /* 받을 파일 사이가 이만큼 이하면 한 번에 이어 받음 */

/* SHA-256 */
typedef struct {
    uint32_t h[8];
    uint64_t len;
    unsigned char buf[64];
    size_t n;
} Sha;

static const uint32_t SHA_K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void shaBlock(Sha *s, const unsigned char *p) {
    uint32_t w[64], a[8];
    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t x = w[i - 15], y = w[i - 2];
        w[i] = w[i - 16] + (ROR(x, 7) ^ ROR(x, 18) ^ (x >> 3)) + w[i - 7] + (ROR(y, 17) ^ ROR(y, 19) ^ (y >> 10));
    }
    memcpy(a, s->h, sizeof a);
    for (int i = 0; i < 64; i++) {
        uint32_t t1 =
            a[7] + (ROR(a[4], 6) ^ ROR(a[4], 11) ^ ROR(a[4], 25)) + ((a[4] & a[5]) ^ (~a[4] & a[6])) + SHA_K[i] + w[i];
        uint32_t t2 = (ROR(a[0], 2) ^ ROR(a[0], 13) ^ ROR(a[0], 22)) + ((a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]));
        a[7] = a[6];
        a[6] = a[5];
        a[5] = a[4];
        a[4] = a[3] + t1;
        a[3] = a[2];
        a[2] = a[1];
        a[1] = a[0];
        a[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) s->h[i] += a[i];
}

static void shaInit(Sha *s) {
    static const uint32_t H0[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(s->h, H0, sizeof H0);
    s->len = 0;
    s->n = 0;
}

static void shaAdd(Sha *s, const unsigned char *p, size_t n) {
    s->len += n;
    while (n) {
        size_t k = 64 - s->n;
        if (k > n) k = n;
        memcpy(s->buf + s->n, p, k);
        s->n += k;
        p += k;
        n -= k;
        if (s->n == 64) {
            shaBlock(s, s->buf);
            s->n = 0;
        }
    }
}

static void shaHex(Sha *s, char out[65]) {
    uint64_t bits = s->len * 8;
    unsigned char pad[72];
    size_t k = (s->n < 56 ? 56 : 120) - s->n;
    memset(pad, 0, sizeof pad);
    pad[0] = 0x80;
    for (int i = 0; i < 8; i++) pad[k + i] = (unsigned char)(bits >> (56 - 8 * i));
    shaAdd(s, pad, k + 8);
    for (int i = 0; i < 8; i++) sprintf(out + i * 8, "%08x", s->h[i]);
}

static void shaMem(const unsigned char *p, size_t n, char out[65]) {
    Sha s;
    shaInit(&s);
    shaAdd(&s, p, n);
    shaHex(&s, out);
}

static int shaFile(const char *path, char out[65], uint64_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    static unsigned char b[65536];
    Sha s;
    shaInit(&s);
    size_t r;
    uint64_t t = 0;
    while ((r = fread(b, 1, sizeof b, f)) > 0) {
        shaAdd(&s, b, r);
        t += r;
    }
    int bad = ferror(f);
    fclose(f);
    if (bad) return 0;
    shaHex(&s, out);
    if (size) *size = t;
    return 1;
}

static uint64_t fileSize(const char *p) {
    struct stat st;
    return stat(p, &st) ? 0 : (uint64_t)st.st_size;
}

/* 받기: url 의 [off, off + len) 을 sink 로 (len = 0 이면 전부) — http(s) 주소 (Windows) 또는 파일 경로 */
typedef int (*Sink)(void *ud, const unsigned char *b, size_t n); /* 0 = 계속 */

static int isHttp(const char *u) { return !strncmp(u, "http://", 7) || !strncmp(u, "https://", 8); }
#ifdef _WIN32
#include <winhttp.h>

static int httpFetch(const char *url, uint64_t off, uint64_t len, int tmo, Sink sink, void *ud, char *err, size_t en) {
    wchar_t wurl[2048], host[256], path[1800], hdr[96];
    int ok = 0;
    HINTERNET s = NULL, c = NULL, r = NULL;
    if (!MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, 2048)) {
        snprintf(err, en, "주소가 너무 깁니다");
        return 0;
    }
    URL_COMPONENTS uc;
    memset(&uc, 0, sizeof uc);
    uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host;
    uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 1800;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) {
        snprintf(err, en, "주소를 읽을 수 없습니다: %s", url);
        return 0;
    }
    s = WinHttpOpen(L"jdh/"
                    L"" JDH_VERSION,
                    WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (s) {
        WinHttpSetTimeouts(s, tmo, tmo, tmo, tmo);
        c = WinHttpConnect(s, host, uc.nPort, 0);
    }
    if (c)
        r = WinHttpOpenRequest(c, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                               uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!r) {
        snprintf(err, en, "연결할 수 없습니다 (오류 %lu)", GetLastError());
        goto done;
    }
    if (len)
        _snwprintf(hdr, 96, L"Range: bytes=%I64u-%I64u\r\n", (unsigned long long)off,
                   (unsigned long long)(off + len - 1));
    if (!WinHttpSendRequest(r, len ? hdr : WINHTTP_NO_ADDITIONAL_HEADERS, len ? (DWORD)-1L : 0, WINHTTP_NO_REQUEST_DATA,
                            0, 0, 0) ||
        !WinHttpReceiveResponse(r, NULL)) {
        snprintf(err, en, "서버에 닿지 못했습니다 (오류 %lu)", GetLastError());
        goto done;
    }
    DWORD st = 0, sz = sizeof st;
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &st,
                        &sz, WINHTTP_NO_HEADER_INDEX);
    if (st != 200 && st != 206) {
        snprintf(err, en, "서버가 %lu 을(를) 돌려주었습니다", st);
        goto done;
    }
    uint64_t skip = len && st == 200 ? off : 0, left = len; /* 서버가 Range 를 무시하면 (200) 앞부분을 버림 */
    static unsigned char buf[65536];
    for (;;) {
        DWORD got = 0;
        if (!WinHttpReadData(r, buf, sizeof buf, &got)) {
            snprintf(err, en, "받다가 끊겼습니다 (오류 %lu)", GetLastError());
            goto done;
        }
        if (!got) break;
        unsigned char *p = buf;
        size_t n = got;
        if (skip) {
            size_t k = skip < n ? (size_t)skip : n;
            p += k;
            n -= k;
            skip -= k;
        }
        if (len) {
            if (n > left) n = (size_t)left;
            left -= n;
        }
        if (n && sink(ud, p, n)) {
            snprintf(err, en, "받은 것을 쓰지 못했습니다");
            goto done;
        }
        if (len && !left) break;
    }
    if (len && left) {
        snprintf(err, en, "받은 크기가 모자랍니다");
        goto done;
    }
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
        (void)tmo;
        snprintf(err, en, "인터넷에서 받는 것은 Windows 에서만 됩니다");
        return 0;
#endif
    }
    FILE *f = fopen(url, "rb");
    if (!f) {
        snprintf(err, en, "파일이 없습니다: %s", url);
        return 0;
    }
    if (off > 0x7fffffff || fseek(f, (long)off, SEEK_SET)) {
        fclose(f);
        snprintf(err, en, "읽을 위치가 잘못되었습니다");
        return 0;
    }
    static unsigned char b[65536];
    uint64_t left = len;
    int ok = 1;
    for (;;) {
        size_t want = sizeof b;
        if (len && left < want) want = (size_t)left;
        if (!want) break;
        size_t r = fread(b, 1, want, f);
        if (!r) break;
        if (sink(ud, b, r)) {
            snprintf(err, en, "받은 것을 쓰지 못했습니다");
            ok = 0;
            break;
        }
        left -= len ? r : 0;
    }
    if (ok && len && left) {
        snprintf(err, en, "받은 크기가 모자랍니다");
        ok = 0;
    }
    fclose(f);
    return ok;
}

typedef struct {
    unsigned char *b;
    size_t n, cap, max;
} MemSink;

static int memSink(void *ud, const unsigned char *p, size_t n) {
    MemSink *m = ud;
    if (m->n + n > m->max) return 1;
    if (m->n + n + 1 > m->cap) {
        m->cap = (m->n + n + 1) * 2;
        m->b = realloc(m->b, m->cap);
        if (!m->b) return 1;
    }
    memcpy(m->b + m->n, p, n);
    m->n += n;
    m->b[m->n] = 0;
    return 0;
}

static char *updUrl(const char *ver, const char *name) { /* ver = NULL: 가장 새 릴리스 */
    const char *o = getenv("JDH_UPDATE_URL");
    if (o && *o) return fmtdup("%s/%s", o, name);
    return ver ? fmtdup(JDH_UPDATE_BASE "/download/v%s/%s", ver, name)
               : fmtdup(JDH_UPDATE_BASE "/latest/download/%s", name);
}

/* 버전 비교 (a.b.c) */
/* 버전: 0.8.7 꼴 (숫자 · 점 · 4마디까지) + 끝에 소문자 하나 (0.8.7a = 0.8.7 다음의 고친 판) */
static int verOk(const char *v) {
    int dots = 0;
    if (!isdigit((unsigned char)*v)) return 0;
    for (const char *p = v; *p; p++) {
        if (*p == '.') {
            dots++;
            if (!isdigit((unsigned char)p[1])) return 0;
        } else if (*p >= 'a' && *p <= 'z') {
            if (p[1] || !isdigit((unsigned char)p[-1])) return 0;
        } else if (!isdigit((unsigned char)*p)) return 0;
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
    char la = (*a >= 'a' && *a <= 'z') ? *a : 0, lb = (*b >= 'a' && *b <= 'z') ? *b : 0; /* 없음 < a < b … */
    return la == lb ? 0 : la < lb ? -1 : 1;
}

/* 목록 */
typedef struct {
    char *path, *pack;
    uint64_t off, size;
    char sha[65];
    int need;
} UFile;

typedef struct {
    char ver[24];
    UFile *f;
    int n;
    uint64_t msize;
    char msha[65];
} UMan;

static int shaOk(const char *s) {
    if (strlen(s) != 64) return 0;
    for (; *s; s++)
        if (!isxdigit((unsigned char)*s) || isupper((unsigned char)*s)) return 0;
    return 1;
}

static int packNameOk(const char *s) {
    if (!*s || *s == '.' || strlen(s) > 64) return 0;
    for (; *s; s++)
        if (!(isalnum((unsigned char)*s) || *s == '.' || *s == '-' || *s == '_')) return 0;
    return 1;
}

static int updPathOk(const char *p) { /* 설치 폴더 안의 상대 경로만 */
    if (!okRelPath(p) || strchr(p, '\\') || strlen(p) > 400) return 0;
    for (const char *q = p; *q; q++)
        if ((unsigned char)*q < 32 || (*q == '/' && (q[1] == '/' || !q[1]))) return 0;
    return !endsWith(p, ".old-jdh") && strncmp(p, ".jdh-update/", 12) && strcmp(p, "jdh-manifest.txt");
}

/* 글을 읽어 목록으로 (틀리면 0) — latest 와 manifest 가 같은 꼴 */
static int manParse(char *text, UMan *m) {
    memset(m, 0, sizeof *m);
    int cap = 0, head = 0;
    for (char *ln = text; ln && *ln;) {
        char *nl = strchr(ln, '\n');
        if (nl) *nl = 0;
        size_t L = strlen(ln);
        if (L && ln[L - 1] == '\r') ln[--L] = 0;
        if (!head) {
            if (strcmp(ln, "JDHUPDATE 1")) return 0;
            head = 1;
        } else if (!strncmp(ln, "version ", 8)) {
            if (!verOk(ln + 8)) return 0;
            strcpy(m->ver, ln + 8);
        } else if (!strncmp(ln, "manifest ", 9)) {
            char sh[80];
            unsigned long long sz;
            if (sscanf(ln + 9, "%llu %79s", &sz, sh) != 2 || !shaOk(sh)) return 0;
            m->msize = sz;
            strcpy(m->msha, sh);
        } else if (!strncmp(ln, "file ", 5)) {
            char pk[80], sh[80];
            unsigned long long off, sz;
            int used = 0;
            if (sscanf(ln + 5, "%79s %llu %llu %79s %n", pk, &off, &sz, sh, &used) != 4 || !used) return 0;
            const char *path = ln + 5 + used;
            if (!packNameOk(pk) || !shaOk(sh) || !updPathOk(path) || off > 0x7fffffff || sz > 0x7fffffff) return 0;
            if (m->n == cap) {
                cap = cap ? cap * 2 : 256;
                m->f = realloc(m->f, sizeof(UFile) * cap);
            }
            UFile *f = &m->f[m->n++];
            memset(f, 0, sizeof *f);
            f->path = xdup(path);
            f->pack = xdup(pk);
            f->off = off;
            f->size = sz;
            strcpy(f->sha, sh);
        } else if (L) return 0;
        ln = nl ? nl + 1 : NULL;
    }
    return head && m->ver[0];
}

/* jdh-changes.txt: since · gone (틀리면 0) */
typedef struct {
    char *path;
    char ver[24];
    int gone;
} UChg;

typedef struct {
    char ver[24];
    uint64_t msize;
    char msha[65];
    UChg *c;
    int n;
} UChgs;

static int chgParse(char *text, UChgs *m) {
    memset(m, 0, sizeof *m);
    int cap = 0, head = 0;
    for (char *ln = text; ln && *ln;) {
        char *nl = strchr(ln, '\n');
        if (nl) *nl = 0;
        size_t L = strlen(ln);
        if (L && ln[L - 1] == '\r') ln[--L] = 0;
        if (!head) {
            if (strcmp(ln, "JDHUPDATE 1")) return 0;
            head = 1;
        } else if (!strncmp(ln, "version ", 8)) {
            if (!verOk(ln + 8)) return 0;
            strcpy(m->ver, ln + 8);
        } else if (!strncmp(ln, "manifest ", 9)) {
            char sh[80];
            unsigned long long sz;
            if (sscanf(ln + 9, "%llu %79s", &sz, sh) != 2 || !shaOk(sh)) return 0;
            m->msize = sz;
            strcpy(m->msha, sh);
        } else if (!strncmp(ln, "since ", 6) || !strncmp(ln, "gone ", 5)) {
            int g = ln[0] == 'g';
            char v[40];
            int used = 0;
            if (sscanf(ln + (g ? 5 : 6), "%39s %n", v, &used) != 1 || !used || !verOk(v)) return 0;
            const char *path = ln + (g ? 5 : 6) + used;
            if (!updPathOk(path)) return 0;
            if (m->n == cap) {
                cap = cap ? cap * 2 : 256;
                m->c = realloc(m->c, sizeof(UChg) * cap);
            }
            UChg *c = &m->c[m->n++];
            c->path = xdup(path);
            strcpy(c->ver, v);
            c->gone = g;
        } else if (L) return 0;
        ln = nl ? nl + 1 : NULL;
    }
    return head && m->ver[0] && m->msha[0];
}

static int cmpUChg(const void *a, const void *b) {
    const UChg *x = a, *y = b;
    int c = strcmp(x->path, y->path);
    return c ? c : x->gone - y->gone;
}

static UChg *chgFind(UChgs *m, const char *path, int gone) {
    UChg k = {(char *)path, "", gone};
    return m->n ? bsearch(&k, m->c, m->n, sizeof(UChg), cmpUChg) : NULL;
}

static int cmpUPath(const void *a, const void *b) { return strcmp(((const UFile *)a)->path, ((const UFile *)b)->path); }

static int cmpUPack(const void *a, const void *b) {
    const UFile *x = a, *y = b;
    int c = strcmp(x->pack, y->pack);
    return c ? c : x->off < y->off ? -1 : x->off > y->off ? 1 : strcmp(x->path, y->path);
}

static int isLink(const char *p) {
#ifdef _WIN32
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    struct stat st;
    return !lstat(p, &st) && S_ISLNK(st.st_mode);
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
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char *p = fmtdup("%s/%s", dir, e->d_name);
        /* 링크 (정션) 는 링크만 지움 — 가리키는 폴더는 그대로 */
        if (isLink(p)) unLink(p);
        else if (isDir(p)) rmTree(p);
        else remove(p);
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
    char *dir = *rel ? fmtdup("%s/%s", root, rel) : xdup(root);
    DIR *d = opendir(dir);
    if (!d) {
        free(dir);
        return;
    }
    struct dirent *e;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char *r2 = *rel ? fmtdup("%s/%s", rel, e->d_name) : xdup(e->d_name), *f2 = fmtdup("%s/%s", root, r2);
        if (isDir(f2)) {
            walkAll(root, r2, pl);
            free(r2);
        } else if (isFile(f2)) {
            pl->path = realloc(pl->path, sizeof(char *) * (pl->n + 1));
            pl->path[pl->n++] = r2;
        } else free(r2);
        free(f2);
    }
    closedir(d);
    free(dir);
}
