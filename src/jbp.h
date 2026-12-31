/* jbp.h — .jbp (JawBreaker Dev. 플러그인 묶음) = zip 파일 (jdh.c · jbdev.c 공용 · 헤더만)
 *   안: plugin.json (정보) + DLL + 폴더들 (그림 · 문서 …) — 설치하면 %APPDATA%\JDH\plugins\<id>\ 에 그대로 풂
 *   zip: 압축 없음 (0) · deflate (8) 둘 다 읽음 (Windows 「압축 폴더」 · 7-Zip 등으로 만든 것) · 쓰기는 압축 없음
 *     (jdh plugin pack)
 *   plugin.json: { "id": "blocks", "name": "블록 편집기", "version": "1.0", "author": "…", "description": "…", "api":
 *     1, "dll": "blocks.dll", "icon": "icon.png" }
 *     id = 영문 · 숫자 · _ · - (1 ~ 48 자 · 폴더 이름 · plugins.txt 에 적히는 이름) · dll = 묶음 안의 DLL 경로 (필수)
 *       · 나머지는 없어도 됨 (name = id · api = 1) */
#ifndef JBP_H
#define JBP_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

/* ---------- inflate (RFC 1951 · puff 와 같은 방식 · 틀린 자료 = 실패) ---------- */
typedef struct {
    const uint8_t *in;
    size_t inLen, inPos;
    uint32_t bitBuf;
    int bitCnt, err;
    uint8_t *out;
    size_t outLen, outPos;
} JbpInf;

typedef struct {
    short count[16], symbol[288];
} JbpHuff;

static int jbpBits(JbpInf *s, int need) {
    uint32_t v = s->bitBuf;
    while (s->bitCnt < need) {
        if (s->inPos >= s->inLen) {
            s->err = 1;
            return 0;
        }
        v |= (uint32_t)s->in[s->inPos++] << s->bitCnt;
        s->bitCnt += 8;
    }
    s->bitBuf = v >> need;
    s->bitCnt -= need;
    return (int)(v & ((1u << need) - 1));
}

static int jbpBuild(JbpHuff *h, const short *length, int n) {
    short offs[16];
    int left = 1;
    memset(h->count, 0, sizeof h->count);
    for (int s = 0; s < n; s++) h->count[length[s]]++;
    if (h->count[0] == n) return 0;
    for (int l = 1; l < 16; l++) {
        left <<= 1;
        left -= h->count[l];
        if (left < 0) return left;
    }
    offs[1] = 0;
    for (int l = 1; l < 15; l++) offs[l + 1] = offs[l] + h->count[l];
    for (int s = 0; s < n; s++)
        if (length[s]) h->symbol[offs[length[s]]++] = (short)s;
    return left;
}

static int jbpDecode(JbpInf *s, const JbpHuff *h) {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; l++) {
        code |= jbpBits(s, 1);
        if (s->err) return -1;
        int count = h->count[l];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1;
}

static int jbpCodes(JbpInf *s, const JbpHuff *lc, const JbpHuff *dc) {
    static const short LB[29] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const short LE[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const short DB[30] = {1,    2,    3,    4,    5,    7,    9,    13,    17,    25,
                                 33,   49,   65,   97,   129,  193,  257,  385,   513,   769,
                                 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const short DE[30] = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    for (;;) {
        int sym = jbpDecode(s, lc);
        if (sym < 0) return -1;
        if (sym < 256) {
            if (s->outPos >= s->outLen) return -1;
            s->out[s->outPos++] = (uint8_t)sym;
            continue;
        }
        if (sym == 256) return 0;
        sym -= 257;
        if (sym >= 29) return -1;
        int len = LB[sym] + jbpBits(s, LE[sym]);
        int ds = jbpDecode(s, dc);
        if (ds < 0 || ds >= 30) return -1;
        size_t dist = (size_t)DB[ds] + (size_t)jbpBits(s, DE[ds]);
        if (s->err) return -1;
        if (dist > s->outPos || s->outPos + (size_t)len > s->outLen) return -1;
        while (len--) {
            s->out[s->outPos] = s->out[s->outPos - dist];
            s->outPos++;
        }
    }
}

/* 0 = 됨 (outLen 바이트를 정확히 채워야 함) */
static int jbpInflate(const uint8_t *in, size_t inLen, uint8_t *out, size_t outLen) {
    JbpInf s;
    memset(&s, 0, sizeof s);
    s.in = in;
    s.inLen = inLen;
    s.out = out;
    s.outLen = outLen;
    int last;
    do {
        last = jbpBits(&s, 1);
        int type = jbpBits(&s, 2);
        if (s.err) return -1;
        if (type == 0) { /* 압축 없는 덩이 */
            s.bitBuf = 0;
            s.bitCnt = 0;
            if (s.inPos + 4 > s.inLen) return -1;
            unsigned len = s.in[s.inPos] | (s.in[s.inPos + 1] << 8),
                     nlen = s.in[s.inPos + 2] | (s.in[s.inPos + 3] << 8);
            s.inPos += 4;
            if (len != (~nlen & 0xffff) || s.inPos + len > s.inLen || s.outPos + len > s.outLen) return -1;
            memcpy(s.out + s.outPos, s.in + s.inPos, len);
            s.inPos += len;
            s.outPos += len;
        } else if (type == 1) { /* 정해진 허프만 */
            static JbpHuff lc, dc;
            static int built;
            if (!built) {
                short l[288];
                int i = 0;
                for (; i < 144; i++) l[i] = 8;
                for (; i < 256; i++) l[i] = 9;
                for (; i < 280; i++) l[i] = 7;
                for (; i < 288; i++) l[i] = 8;
                jbpBuild(&lc, l, 288);
                for (i = 0; i < 30; i++) l[i] = 5;
                jbpBuild(&dc, l, 30);
                built = 1;
            }
            if (jbpCodes(&s, &lc, &dc)) return -1;
        } else if (type == 2) { /* 동적 허프만 */
            static const short ord[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            short l[320];
            JbpHuff lc, dc;
            int nlen = jbpBits(&s, 5) + 257, ndist = jbpBits(&s, 5) + 1, ncode = jbpBits(&s, 4) + 4;
            if (s.err || nlen > 286 || ndist > 30) return -1;
            int i = 0;
            for (; i < ncode; i++) l[ord[i]] = (short)jbpBits(&s, 3);
            for (; i < 19; i++) l[ord[i]] = 0;
            if (s.err || jbpBuild(&lc, l, 19) != 0) return -1;
            for (i = 0; i < nlen + ndist;) {
                int sym = jbpDecode(&s, &lc);
                if (sym < 0) return -1;
                if (sym < 16) {
                    l[i++] = (short)sym;
                    continue;
                }
                short v = 0;
                int rep;
                if (sym == 16) {
                    if (!i) return -1;
                    v = l[i - 1];
                    rep = 3 + jbpBits(&s, 2);
                } else if (sym == 17) rep = 3 + jbpBits(&s, 3);
                else rep = 11 + jbpBits(&s, 7);
                if (s.err || i + rep > nlen + ndist) return -1;
                while (rep--) l[i++] = v;
            }
            if (!l[256]) return -1;
            int e = jbpBuild(&lc, l, nlen);
            if (e < 0 || (e > 0 && nlen - lc.count[0] != 1)) return -1;
            e = jbpBuild(&dc, l + nlen, ndist);
            if (e < 0 || (e > 0 && ndist - dc.count[0] != 1)) return -1;
            if (jbpCodes(&s, &lc, &dc)) return -1;
        } else return -1;
    } while (!last);
    return s.outPos == outLen ? 0 : -1;
}

/* ---------- zip ---------- */
static uint32_t jbpCrc(const uint8_t *p, size_t n) {
    static uint32_t T[256];
    static int ok;
    if (!ok) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            T[i] = c;
        }
        ok = 1;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = T[(c ^ p[i]) & 255] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static uint32_t jbpR16(const uint8_t *p) { return p[0] | (p[1] << 8); }

static uint32_t jbpR32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

typedef struct {
    char name[512];
    int method, dir;
    uint32_t csize, usize, crc, off;
} JbpEnt;

/* 안전한 상대 경로만 (\ → / · 빈 이름 · 절대 경로 · 드라이브 · .. · 제어 문자 거부) · 1 = 됨 */
static int jbpSafeName(char *nm) {
    if (!nm[0] || nm[0] == '/' || nm[0] == '\\') return 0;
    for (char *q = nm; *q; q++) {
        if (*q == '\\') *q = '/';
        if ((unsigned char)*q < 32 || *q == ':' || *q == '*' || *q == '?' || *q == '"' || *q == '<' || *q == '>' ||
            *q == '|')
            return 0;
    }
    for (char *q = nm; *q;) {
        char *e = strchr(q, '/');
        size_t L = e ? (size_t)(e - q) : strlen(q);
        if ((L == 2 && q[0] == '.' && q[1] == '.') || (L == 1 && q[0] == '.')) return 0;
        if (L && (q[L - 1] == '.' || q[L - 1] == ' '))
            return 0; /* Windows 는 이름 끝의 점 · 빈칸을 떼어 냄 (".. " → "..") */
        {
            char b[5] = "";
            size_t bl = 0;
            while (bl < L && q[bl] != '.') bl++; /* 장치 이름 (con · nul · com1 …) */
            if (bl == 3 || bl == 4) {
                for (size_t i = 0; i < bl; i++) b[i] = (char)(q[i] >= 'A' && q[i] <= 'Z' ? q[i] + 32 : q[i]);
                if (!strcmp(b, "con") || !strcmp(b, "prn") || !strcmp(b, "aux") || !strcmp(b, "nul") ||
                    (bl == 4 && (!strncmp(b, "com", 3) || !strncmp(b, "lpt", 3)) && b[3] >= '0' && b[3] <= '9'))
                    return 0;
            }
        }
        if (!e) break;
        q = e + 1;
    }
    return 1;
}

/* 항목 목록 (중앙 디렉터리) · 개수 또는 -1 */
static int jbpList(const uint8_t *z, size_t n, JbpEnt *e, int max) {
    if (n < 22) return -1;
    size_t lo = n > 22 + 65535 ? n - 22 - 65535 : 0, p = n - 22;
    for (;; p--) {
        if (jbpR32(z + p) == 0x06054b50u) break;
        if (p == lo) return -1;
    }
    uint32_t cnt = jbpR16(z + p + 10), cd = jbpR32(z + p + 16);
    int k = 0;
    uint64_t tot = 0;
    for (uint32_t i = 0; i < cnt; i++) {
        if ((size_t)cd + 46 > n || jbpR32(z + cd) != 0x02014b50u) return -1;
        uint32_t nl = jbpR16(z + cd + 28), xl = jbpR16(z + cd + 30), cl = jbpR16(z + cd + 32);
        if ((size_t)cd + 46 + nl > n || k >= max) return -1;
        JbpEnt *t = &e[k];
        memset(t, 0, sizeof *t);
        t->method = (int)jbpR16(z + cd + 10);
        t->crc = jbpR32(z + cd + 16);
        t->csize = jbpR32(z + cd + 20);
        t->usize = jbpR32(z + cd + 24);
        t->off = jbpR32(z + cd + 42);
        size_t L = nl < sizeof t->name - 1 ? nl : sizeof t->name - 1;
        memcpy(t->name, z + cd + 46, L);
        t->name[L] = 0;
        if (L && (t->name[L - 1] == '/' || t->name[L - 1] == '\\')) {
            t->dir = 1;
            t->name[--L] = 0;
        }
        if (L && !jbpSafeName(t->name)) return -1;
        if ((tot += t->usize) > (1ull << 30)) return -1; /* 풀면 1 GB 를 넘는 묶음 */
        if (L) k++;
        cd += 46 + nl + xl + cl;
    }
    return k;
}

/* 항목 내용 (malloc · 끝에 0 하나 더) · NULL = 깨짐 · CRC 확인 */
static uint8_t *jbpRead(const uint8_t *z, size_t n, const JbpEnt *e) {
    if (e->dir || (size_t)e->off + 30 > n || jbpR32(z + e->off) != 0x04034b50u || e->usize > (256u << 20)) return NULL;
    size_t at = (size_t)e->off + 30 + jbpR16(z + e->off + 26) + jbpR16(z + e->off + 28);
    if (at + e->csize > n) return NULL;
    uint8_t *o = malloc((size_t)e->usize + 1);
    if (!o) return NULL;
    o[e->usize] = 0;
    if (e->method == 0) {
        if (e->csize != e->usize) {
            free(o);
            return NULL;
        }
        memcpy(o, z + at, e->usize);
    } else if (e->method == 8) {
        if (jbpInflate(z + at, e->csize, o, e->usize)) {
            free(o);
            return NULL;
        }
    } else {
        free(o);
        return NULL;
    }
    if (jbpCrc(o, e->usize) != e->crc) {
        free(o);
        return NULL;
    }
    return o;
}

/* 쓰기 (압축 없음): jbpAdd 를 여러 번 → jbpEnd · 버퍼는 malloc */
typedef struct {
    uint8_t *b;
    size_t n, cap;
    uint8_t *cd;
    size_t cdn, cdcap;
    int cnt;
} JbpOut;

static void jbpPut(uint8_t **b, size_t *n, size_t *cap, const void *d, size_t k) {
    if (*n + k > *cap) {
        *cap = (*n + k) * 2 + 4096;
        *b = realloc(*b, *cap);
    }
    memcpy(*b + *n, d, k);
    *n += k;
}

static void jbpLe(uint8_t *p, uint32_t v, int k) {
    for (int i = 0; i < k; i++) p[i] = (uint8_t)(v >> (8 * i));
}

static void jbpAdd(JbpOut *o, const char *name, const uint8_t *d, size_t k) {
    uint8_t h[46];
    size_t nl = strlen(name);
    uint32_t crc = jbpCrc(d, k), off = (uint32_t)o->n;
    memset(h, 0, 30);
    jbpLe(h, 0x04034b50u, 4);
    jbpLe(h + 4, 20, 2);
    jbpLe(h + 6, 0x0800, 2);
    jbpLe(h + 14, crc, 4);
    jbpLe(h + 18, (uint32_t)k, 4);
    jbpLe(h + 22, (uint32_t)k, 4);
    jbpLe(h + 26, (uint32_t)nl, 2);
    jbpPut(&o->b, &o->n, &o->cap, h, 30);
    jbpPut(&o->b, &o->n, &o->cap, name, nl);
    jbpPut(&o->b, &o->n, &o->cap, d, k);
    memset(h, 0, 46);
    jbpLe(h, 0x02014b50u, 4);
    jbpLe(h + 4, 20, 2);
    jbpLe(h + 6, 20, 2);
    jbpLe(h + 8, 0x0800, 2);
    jbpLe(h + 16, crc, 4);
    jbpLe(h + 20, (uint32_t)k, 4);
    jbpLe(h + 24, (uint32_t)k, 4);
    jbpLe(h + 28, (uint32_t)nl, 2);
    jbpLe(h + 42, off, 4);
    jbpPut(&o->cd, &o->cdn, &o->cdcap, h, 46);
    jbpPut(&o->cd, &o->cdn, &o->cdcap, name, nl);
    o->cnt++;
}

static uint8_t *jbpEnd(JbpOut *o, size_t *len) {
    uint8_t e[22];
    uint32_t at = (uint32_t)o->n;
    jbpPut(&o->b, &o->n, &o->cap, o->cd, o->cdn);
    memset(e, 0, 22);
    jbpLe(e, 0x06054b50u, 4);
    jbpLe(e + 8, (uint32_t)o->cnt, 2);
    jbpLe(e + 10, (uint32_t)o->cnt, 2);
    jbpLe(e + 12, (uint32_t)o->cdn, 4);
    jbpLe(e + 16, at, 4);
    jbpPut(&o->b, &o->n, &o->cap, e, 22);
    free(o->cd);
    *len = o->n;
    return o->b;
}

/* ---------- plugin.json (작은 읽기: 맨 바깥 { } 의 "키": "글" / 숫자) ---------- */
/* so = 리눅스 Dev. 가 불러올 .so · dylib = 맥 (없으면 dll 의 .dll → .so · .dylib) — 한 묶음에 OS 마다 하나씩 */
typedef struct {
    char id[64], name[128], version[32], author[128], desc[512], dll[256], icon[256], parent[64], jdhMin[24],
        jdhMax[24], so[256], dylib[256];
    int api;
} JbpInfo;

/* JbpInfo: parent = 부모 플러그인 id (위계 · 0.9.3 · 없으면 "") · jdhMin · jdhMax = 지원하는 Dev. 판 (없으면 제한 없음) */
static const char *jbpKey(const char *js, const char *key) { /* "key" 다음 : 뒤 첫 글자 */
    size_t L = strlen(key);
    for (const char *q = js; (q = strchr(q, '"'));) {
        if (!strncmp(q + 1, key, L) && q[1 + L] == '"') {
            q += 2 + L;
            while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
            if (*q != ':') continue;
            q++;
            while (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n') q++;
            return q;
        }
        q++;
        while (*q && *q != '"') {
            if (*q == '\\' && q[1]) q++;
            q++;
        }
        if (*q) q++; /* 다른 글 건너뜀 */
    }
    return NULL;
}

static int jbpStr(const char *js, const char *key, char *out, int n) {
    const char *q = jbpKey(js, key);
    out[0] = 0;
    if (!q || *q != '"') return 0;
    q++;
    int k = 0;
    while (*q && *q != '"' && k < n - 4) {
        if (*q == '\\' && q[1]) {
            q++;
            if (*q == 'n') out[k++] = '\n';
            else if (*q == 't') out[k++] = '\t';
            else if (*q == 'r') out[k++] = '\r';
            else if (*q == 'b') out[k++] = '\b';
            else if (*q == 'f') out[k++] = '\f';
            else if (*q == 'u') {
                unsigned c = 0;
                for (int i = 1; i <= 4 && q[i]; i++) {
                    char h = q[i];
                    c = c * 16 + (h >= 'a' ? h - 'a' + 10 : h >= 'A' ? h - 'A' + 10 : h - '0');
                }
                q += 4;
                if (c < 0x80) out[k++] = (char)c;
                else if (c < 0x800) {
                    out[k++] = (char)(0xC0 | c >> 6);
                    out[k++] = (char)(0x80 | (c & 63));
                } else {
                    out[k++] = (char)(0xE0 | c >> 12);
                    out[k++] = (char)(0x80 | ((c >> 6) & 63));
                    out[k++] = (char)(0x80 | (c & 63));
                }
            } else out[k++] = *q;
            q++;
            continue;
        }
        out[k++] = *q++;
    }
    out[k] = 0;
    return 1;
}

/* 판 번호 비교: "0.9.5" · "0.10" · "0.9.5a" — 수는 수끼리 · 끝 글자 (a · b …) 는 없는 것보다 뒤
 *   prefix = 1 이면 b 에 적힌 자리까지만 견줌 (최대 "0.10" = 0.10.x 모두 · "0.9.5" = 0.9.5a · 0.9.5b 도) */
static int jbpVerOkStr(const char *v) {
    int dig = 0;
    if (!v[0]) return 1;
    for (const char *q = v; *q; q++) {
        if (*q >= '0' && *q <= '9') dig = 1;
        else if (*q == '.') {
            if (!dig) return 0;
            dig = 0;
        } else if (*q >= 'a' && *q <= 'z' && !q[1] && dig)
            ;
        else return 0;
    }
    return dig || (v[0] && v[strlen(v) - 1] >= 'a');
}

static int jbpVerCmp(const char *a, const char *b, int prefix) {
    while (*b) {
        if (*b >= 'a' && *b <= 'z') {
            char ca = *a >= 'a' && *a <= 'z' ? *a : 0;
            return ca < *b ? -1 : ca > *b;
        }
        long x = 0, y = 0;
        while (*a >= '0' && *a <= '9') x = x * 10 + *a++ - '0';
        while (*b >= '0' && *b <= '9') y = y * 10 + *b++ - '0';
        if (x != y) return x < y ? -1 : 1;
        if (*b == '.') {
            b++;
            if (*a == '.') a++;
            else if (!(*a >= 'a' && *a <= 'z')) {
                if (!*a) { /* a 가 짧음: 0 으로 봄 */
                    while (*b) {
                        if (*b >= '1' && *b <= '9') return -1;
                        b++;
                    }
                    return 0;
                }
            } else a++;
            continue;
        }
        if (*b >= 'a' && *b <= 'z') continue;
        break;
    }
    if (prefix) return 0;
    if (*a == '.') {
        for (a++; *a; a++)
            if (*a >= '1' && *a <= '9') return 1;
        return 0;
    }
    return *a >= 'a' && *a <= 'z' ? 1 : 0;
}

/* 이 Dev. 판 (cur) 이 plugin.json 의 jdhMin ~ jdhMax 안인지: 0 = 됨 · -1 = Dev. 가 낮음 · 1 = Dev. 가 높음 */
static int jbpVerFit(const JbpInfo *in, const char *cur) {
    if (in->jdhMin[0] && jbpVerCmp(cur, in->jdhMin, 0) < 0) return -1;
    if (in->jdhMax[0] && jbpVerCmp(cur, in->jdhMax, 1) > 0) return 1;
    return 0;
}

/* plugin.json 확인 · 0 = 됨 · err 에 까닭 (한국어) */
static int jbpInfoParse(const char *js, JbpInfo *in, char *err, int en) {
    memset(in, 0, sizeof *in);
    jbpStr(js, "id", in->id, sizeof in->id);
    jbpStr(js, "name", in->name, sizeof in->name);
    jbpStr(js, "version", in->version, sizeof in->version);
    jbpStr(js, "author", in->author, sizeof in->author);
    jbpStr(js, "description", in->desc, sizeof in->desc);
    jbpStr(js, "dll", in->dll, sizeof in->dll);
    jbpStr(js, "icon", in->icon, sizeof in->icon);
    jbpStr(js, "so", in->so, sizeof in->so);
    jbpStr(js, "dylib", in->dylib, sizeof in->dylib);
    {
        const char *q = jbpKey(js, "api");
        in->api = q && *q >= '0' && *q <= '9' ? atoi(q) : 1;
    }
    if (!in->id[0]) {
        snprintf(err, en, "plugin.json 에 \"id\" 가 없습니다");
        return 1;
    }
    for (const char *q = in->id; *q; q++)
        if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') || *q == '_' ||
              *q == '-')) {
            snprintf(err, en, "id 는 영문 · 숫자 · _ · - 만 씁니다: %s", in->id);
            return 1;
        }
    if (strlen(in->id) > 48 || in->id[0] == '_' || in->id[0] == '-') {
        snprintf(err, en, "id 가 너무 길거나 _ · - 로 시작합니다: %s", in->id);
        return 1;
    }
    if (!in->dll[0] && !in->so[0] && !in->dylib[0]) {
        snprintf(err, en, "plugin.json 에 \"dll\" (Windows) · \"so\" (리눅스) · \"dylib\" (맥) 이 없습니다");
        return 1;
    }
    if (in->dll[0] && !jbpSafeName(in->dll)) {
        snprintf(err, en, "dll 경로가 잘못되었습니다: %s", in->dll);
        return 1;
    }
    if (in->so[0] && !jbpSafeName(in->so)) {
        snprintf(err, en, "so 경로가 잘못되었습니다: %s", in->so);
        return 1;
    }
    if (in->dylib[0] && !jbpSafeName(in->dylib)) {
        snprintf(err, en, "dylib 경로가 잘못되었습니다: %s", in->dylib);
        return 1;
    }
    if (in->icon[0] && !jbpSafeName(in->icon)) in->icon[0] = 0;
    jbpStr(js, "parent", in->parent, sizeof in->parent);
    for (const char *q = in->parent; *q; q++)
        if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') || *q == '_' ||
              *q == '-')) {
            snprintf(err, en, "parent 는 플러그인 id (영문 · 숫자 · _ · -) 여야 합니다: %s", in->parent);
            return 1;
        }
    if (in->parent[0] && !strcmp(in->parent, in->id)) {
        snprintf(err, en, "parent 가 자기 자신입니다: %s", in->id);
        return 1;
    }
    jbpStr(js, "jdhMin", in->jdhMin, sizeof in->jdhMin);
    jbpStr(js, "jdhMax", in->jdhMax, sizeof in->jdhMax); /* 지원하는 Dev. 판 (예: "0.9.5" ~ "0.10") */
    if (!jbpVerOkStr(in->jdhMin) || !jbpVerOkStr(in->jdhMax)) {
        snprintf(err, en, "jdhMin · jdhMax 는 0.9.5 · 0.10 · 0.9.5a 꼴이어야 합니다: %s · %s", in->jdhMin, in->jdhMax);
        return 1;
    }
    if (in->jdhMin[0] && in->jdhMax[0] && jbpVerCmp(in->jdhMin, in->jdhMax, 1) > 0) {
        snprintf(err, en, "jdhMin (%s) 이 jdhMax (%s) 보다 높습니다", in->jdhMin, in->jdhMax);
        return 1;
    }
    if (!in->name[0]) snprintf(in->name, sizeof in->name, "%s", in->id);
    return 0;
}

/* .jbp 전체 확인: plugin.json 이 있고 · dll 이 묶음 안에 있고 · 모든 항목이 읽힘 · 0 = 됨 */
static int jbpCheckE(const uint8_t *z, size_t n, JbpInfo *in, int apiMax, char *err, int en, JbpEnt *E);

static int jbpCheck(const uint8_t *z, size_t n, JbpInfo *in, int apiMax, char *err, int en) {
    JbpEnt *E = (JbpEnt *)malloc(1024 * sizeof *E);
    if (!E) {
        snprintf(err, en, "메모리가 부족합니다");
        return 1;
    }
    int r = jbpCheckE(z, n, in, apiMax, err, en, E);
    free(E);
    return r;
}

/* 항목 표는 부르는 쪽이 잡음 (1024 개 · 548 KB 를 늘 들고 있지 않게) */
static int jbpCheckE(const uint8_t *z, size_t n, JbpInfo *in, int apiMax, char *err, int en, JbpEnt *E) {
    int k = jbpList(z, n, E, 1024);
    if (k < 0) {
        snprintf(err, en, ".jbp (zip) 파일이 아니거나 깨졌습니다 (항목 1024 개까지)");
        return 1;
    }
    int ji = -1;
    for (int i = 0; i < k; i++)
        if (!E[i].dir && !strcmp(E[i].name, "plugin.json")) ji = i;
    if (ji < 0) {
        snprintf(err, en, "묶음 맨 위에 plugin.json 이 없습니다");
        return 1;
    }
    uint8_t *js = jbpRead(z, n, &E[ji]);
    if (!js) {
        snprintf(err, en, "plugin.json 을 읽지 못했습니다");
        return 1;
    }
    int r = jbpInfoParse((const char *)js, in, err, en);
    free(js);
    if (r) return 1;
    if (in->api > apiMax) {
        snprintf(err, en, "이 플러그인은 더 새 JawBreaker Dev. 가 필요합니다 (api %d · 지금 %d)", in->api, apiMax);
        return 1;
    }
    int has = 0, hasSo = 0, hasDy = 0;
    for (int i = 0; i < k; i++)
        if (!E[i].dir) {
            if (in->dll[0] && !strcmp(E[i].name, in->dll)) has = 1;
            if (in->so[0] && !strcmp(E[i].name, in->so)) hasSo = 1;
            if (in->dylib[0] && !strcmp(E[i].name, in->dylib)) hasDy = 1;
        }
    /* OS 하나용 묶음도 됨 (하나는 있어야) */
    if (!has && !hasSo && !hasDy) {
        snprintf(err, en, "plugin.json 의 dll · so · dylib 가 하나도 묶음 안에 없습니다: %s",
                 in->dll[0]  ? in->dll
                 : in->so[0] ? in->so
                             : in->dylib);
        return 1;
    }
    for (int i = 0; i < k; i++)
        if (!E[i].dir && E[i].method != 0 && E[i].method != 8) {
            snprintf(err, en, "모르는 압축 방식입니다 (%d): %s", E[i].method, E[i].name);
            return 1;
        }
    return 0;
}

/* 풀기: 항목마다 put(ud, 상대 경로, 내용, 길이) (폴더는 내용 NULL) · 0 = 됨 */
typedef int (*JbpPutFn)(void *ud, const char *rel, const uint8_t *d, size_t len);
static int jbpExtractE(const uint8_t *z, size_t n, JbpPutFn put, void *ud, char *err, int en, JbpEnt *E);

static int jbpExtract(const uint8_t *z, size_t n, JbpPutFn put, void *ud, char *err, int en) {
    JbpEnt *E = (JbpEnt *)malloc(1024 * sizeof *E);
    if (!E) {
        snprintf(err, en, "메모리가 부족합니다");
        return 1;
    }
    int r = jbpExtractE(z, n, put, ud, err, en, E);
    free(E);
    return r;
}

static int jbpExtractE(const uint8_t *z, size_t n, JbpPutFn put, void *ud, char *err, int en, JbpEnt *E) {
    int k = jbpList(z, n, E, 1024);
    if (k < 0) {
        snprintf(err, en, ".jbp (zip) 파일이 깨졌습니다");
        return 1;
    }
    for (int i = 0; i < k; i++) {
        if (E[i].dir) {
            if (put(ud, E[i].name, NULL, 0)) {
                snprintf(err, en, "폴더를 만들지 못했습니다: %s", E[i].name);
                return 1;
            }
            continue;
        }
        uint8_t *d = jbpRead(z, n, &E[i]);
        if (!d) {
            snprintf(err, en, "읽지 못했습니다 (깨짐 · CRC): %s", E[i].name);
            return 1;
        }
        int r = put(ud, E[i].name, d, E[i].usize);
        free(d);
        if (r) {
            snprintf(err, en, "쓰지 못했습니다: %s", E[i].name);
            return 1;
        }
    }
    return 0;
}

/* 설치할 때 보이는 긴 경고 (콘솔 · 한국어) — Dev. 는 TR 표의 같은 글 */
#define JBP_WARN_KO \
    "⚠ 플러그인은 에디터 「모드」 입니다 — 꼭 읽으십시오\n" \
    "  · JawBreaker Dev. 의 화면 · 메뉴 · 코드 칸 · 편집 방식을 통째로 바꿀 수 있습니다 (예: 코드를 블록으로 짜는 편집기).\n" \
    "  · 격리가 없습니다. Dev. 와 같은 프로세스 · 같은 권한으로 돌아서, 내 컴퓨터의 파일을 읽고 · 쓰고 · 지우고 · 인터넷으로 보낼 수 있습니다.\n" \
    "  · 플러그인끼리 부딪히면 Dev. 가 열리지 않거나 이상하게 움직일 수 있습니다.\n" \
    "    그때는 콘솔에서 jdh safe 로 안전 모드를 켜고, 플러그인을 끄거나 지우거나 전부 초기화하십시오.\n" \
    "  · 만든 사람을 믿을 수 있을 때만 설치하십시오. 설치한 뒤에도 「중요 설정」 에서 켜야 다음에 열 때부터 돕니다.\n"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif
