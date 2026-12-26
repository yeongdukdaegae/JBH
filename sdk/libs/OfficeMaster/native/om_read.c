// OfficeMaster — xlsx 읽기 (원본 칸 · DESIGN.md 3 · 4.1 · 4.2 · 5 장)
//   ofm.openXlsx("data/sales.xlsx");   프로젝트 파일을 원본으로 엶 (files.read · 이번 실행에서 쓴 파일 먼저)
//   ofm.readRange("매출", "A1:D7") → compound [[칸, …], …] · readList · readNum · readText · usedRange · 값 sheets · source
//   칸 값: 숫자 → 숫자 (날짜 서식이면 "2026-12-26") · 글자 → 글자 · 참/거짓 → 1/0 · 오류 → "#DIV/0!" · 빈 칸 · 값이 저장되지 않은 수식 → ""
#include "jdh.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>

/* ---------- inflate (RFC 1951 · puff 와 같은 방식 · 틀린 자료 = 실패) ---------- */
typedef struct { const uint8_t *in; size_t inLen, inPos; uint32_t bitBuf; int bitCnt, err; uint8_t *out; size_t outLen, outPos; } JbpInf;
typedef struct { short count[16], symbol[288]; } JbpHuff;
static int jbpBits(JbpInf *s, int need) {
    uint32_t v = s->bitBuf;
    while (s->bitCnt < need) { if (s->inPos >= s->inLen) { s->err = 1; return 0; } v |= (uint32_t)s->in[s->inPos++] << s->bitCnt; s->bitCnt += 8; }
    s->bitBuf = v >> need; s->bitCnt -= need; return (int)(v & ((1u << need) - 1));
}
static int jbpBuild(JbpHuff *h, const short *length, int n) {
    short offs[16]; int left = 1;
    memset(h->count, 0, sizeof h->count);
    for (int s = 0; s < n; s++) h->count[length[s]]++;
    if (h->count[0] == n) return 0;
    for (int l = 1; l < 16; l++) { left <<= 1; left -= h->count[l]; if (left < 0) return left; }
    offs[1] = 0; for (int l = 1; l < 15; l++) offs[l + 1] = offs[l] + h->count[l];
    for (int s = 0; s < n; s++) if (length[s]) h->symbol[offs[length[s]]++] = (short)s;
    return left;
}
static int jbpDecode(JbpInf *s, const JbpHuff *h) {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; l++) {
        code |= jbpBits(s, 1); if (s->err) return -1;
        int count = h->count[l];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count; first += count; first <<= 1; code <<= 1;
    }
    return -1;
}
static int jbpCodes(JbpInf *s, const JbpHuff *lc, const JbpHuff *dc) {
    static const short LB[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const short LE[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const short DB[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const short DE[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    for (;;) {
        int sym = jbpDecode(s, lc); if (sym < 0) return -1;
        if (sym < 256) { if (s->outPos >= s->outLen) return -1; s->out[s->outPos++] = (uint8_t)sym; continue; }
        if (sym == 256) return 0;
        sym -= 257; if (sym >= 29) return -1;
        int len = LB[sym] + jbpBits(s, LE[sym]);
        int ds = jbpDecode(s, dc); if (ds < 0 || ds >= 30) return -1;
        size_t dist = (size_t)DB[ds] + (size_t)jbpBits(s, DE[ds]); if (s->err) return -1;
        if (dist > s->outPos || s->outPos + (size_t)len > s->outLen) return -1;
        while (len--) { s->out[s->outPos] = s->out[s->outPos - dist]; s->outPos++; }
    }
}
/* 0 = 됨 (outLen 바이트를 정확히 채워야 함) */
static int jbpInflate(const uint8_t *in, size_t inLen, uint8_t *out, size_t outLen) {
    JbpInf s; memset(&s, 0, sizeof s); s.in = in; s.inLen = inLen; s.out = out; s.outLen = outLen;
    int last;
    do {
        last = jbpBits(&s, 1); int type = jbpBits(&s, 2); if (s.err) return -1;
        if (type == 0) {   /* 압축 없는 덩이 */
            s.bitBuf = 0; s.bitCnt = 0;
            if (s.inPos + 4 > s.inLen) return -1;
            unsigned len = s.in[s.inPos] | (s.in[s.inPos + 1] << 8), nlen = s.in[s.inPos + 2] | (s.in[s.inPos + 3] << 8); s.inPos += 4;
            if (len != (~nlen & 0xffff) || s.inPos + len > s.inLen || s.outPos + len > s.outLen) return -1;
            memcpy(s.out + s.outPos, s.in + s.inPos, len); s.inPos += len; s.outPos += len;
        } else if (type == 1) {   /* 정해진 허프만 */
            static JbpHuff lc, dc; static int built;
            if (!built) {
                short l[288]; int i = 0;
                for (; i < 144; i++) l[i] = 8;
                for (; i < 256; i++) l[i] = 9;
                for (; i < 280; i++) l[i] = 7;
                for (; i < 288; i++) l[i] = 8;
                jbpBuild(&lc, l, 288);
                for (i = 0; i < 30; i++) l[i] = 5;
                jbpBuild(&dc, l, 30); built = 1;
            }
            if (jbpCodes(&s, &lc, &dc)) return -1;
        } else if (type == 2) {   /* 동적 허프만 */
            static const short ord[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            short l[320]; JbpHuff lc, dc;
            int nlen = jbpBits(&s, 5) + 257, ndist = jbpBits(&s, 5) + 1, ncode = jbpBits(&s, 4) + 4;
            if (s.err || nlen > 286 || ndist > 30) return -1;
            int i = 0; for (; i < ncode; i++) l[ord[i]] = (short)jbpBits(&s, 3); for (; i < 19; i++) l[ord[i]] = 0;
            if (s.err || jbpBuild(&lc, l, 19) != 0) return -1;
            for (i = 0; i < nlen + ndist;) {
                int sym = jbpDecode(&s, &lc); if (sym < 0) return -1;
                if (sym < 16) { l[i++] = (short)sym; continue; }
                short v = 0; int rep;
                if (sym == 16) { if (!i) return -1; v = l[i - 1]; rep = 3 + jbpBits(&s, 2); }
                else if (sym == 17) rep = 3 + jbpBits(&s, 3); else rep = 11 + jbpBits(&s, 7);
                if (s.err || i + rep > nlen + ndist) return -1;
                while (rep--) l[i++] = v;
            }
            if (!l[256]) return -1;
            int e = jbpBuild(&lc, l, nlen); if (e < 0 || (e > 0 && nlen - lc.count[0] != 1)) return -1;
            e = jbpBuild(&dc, l + nlen, ndist); if (e < 0 || (e > 0 && ndist - dc.count[0] != 1)) return -1;
            if (jbpCodes(&s, &lc, &dc)) return -1;
        } else return -1;
    } while (!last);
    return s.outPos == outLen ? 0 : -1;
}

/* ---------- 늘어나는 버퍼 ---------- */
typedef struct { char *p; size_t n, cap; } RB;
static void rbPut(RB *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) {
        size_t c = b->cap ? b->cap : 1024; while (c < b->n + n + 1) c *= 2;
        char *q = (char *)realloc(b->p, c); if (!q) { jdh_error("OfficeMaster: 메모리가 모자랍니다"); return; }
        b->p = q; b->cap = c;
    }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void rbS(RB *b, const char *s) { rbPut(b, s, strlen(s)); }
static void rbJ(RB *b, const char *s) {   /* JSON 글자 */
    rbS(b, "\"");
    for (const unsigned char *u = (const unsigned char *)s; *u; u++) {
        char t[8];
        if (*u == '"' || *u == '\\') { t[0] = '\\'; t[1] = (char)*u; rbPut(b, t, 2); }
        else if (*u == '\n') rbS(b, "\\n"); else if (*u == '\t') rbS(b, "\\t"); else if (*u == '\r') { }
        else if (*u < 0x20) { snprintf(t, sizeof t, "\\u%04x", *u); rbS(b, t); }
        else rbPut(b, (const char *)u, 1);
    }
    rbS(b, "\"");
}

/* ---------- 원본 상태 ---------- */
typedef struct { char *name; uint32_t off, csize, usize; int method; } ZEnt;
typedef struct { int r, c; char t; char *v; } RCell;   /* t: 'n' 숫자 · 'd' 날짜 숫자 · 's' 글자 · 'b' 참/거짓 · 'e' 오류 */
typedef struct { char name[128], part[300]; int loaded; RCell *cells; int n, cap, minR, minC, maxR, maxC; } RSheet;
static unsigned char *src; static size_t srcn;
static ZEnt *zents; static int nz;
static char srcPath[600];
static char **sst; static int nsst;
static unsigned char *xfDate; static int nxf;
static int date1904;
static RSheet *rsh; static int nrsh;
static RB outJ, sheetsJ; static char outS[2048];

static uint32_t r16(const unsigned char *p) { return p[0] | (p[1] << 8); }
static uint32_t r32(const unsigned char *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static void rerr(const char *fmt, const char *a, const char *b) { char m[700]; snprintf(m, sizeof m, fmt, a ? a : "", b ? b : ""); jdh_error(m); }

static void closeSrc(void) {
    free(src); src = 0; srcn = 0;
    for (int i = 0; i < nz; i++) free(zents[i].name);
    free(zents); zents = 0; nz = 0;
    for (int i = 0; i < nsst; i++) free(sst[i]);
    free(sst); sst = 0; nsst = 0;
    free(xfDate); xfDate = 0; nxf = 0;
    for (int s = 0; s < nrsh; s++) { for (int i = 0; i < rsh[s].n; i++) free(rsh[s].cells[i].v); free(rsh[s].cells); }
    free(rsh); rsh = 0; nrsh = 0;
    srcPath[0] = 0; date1904 = 0; sheetsJ.n = 0; if (sheetsJ.p) sheetsJ.p[0] = 0;
}

/* ZIP 가운데 목록 읽기 — 1 = 됨 */
static int zipIndex(void) {
    if (srcn < 22) return 0;
    size_t lo = srcn > 65557 ? srcn - 65557 : 0, e = 0; int found = 0;
    for (size_t i = srcn - 22 + 1; i-- > lo;) if (r32(src + i) == 0x06054b50) { e = i; found = 1; break; }
    if (!found) return 0;
    uint32_t cnt = r16(src + e + 10), cdsz = r32(src + e + 12), cdoff = r32(src + e + 16);
    if (cnt == 0xFFFF || cdoff == 0xFFFFFFFFu || (size_t)cdoff + cdsz > srcn || cnt > 8192) return 0;
    zents = (ZEnt *)calloc(cnt ? cnt : 1, sizeof(ZEnt));
    size_t p = cdoff;
    for (uint32_t k = 0; k < cnt; k++) {
        if (p + 46 > srcn || r32(src + p) != 0x02014b50) return 0;
        uint32_t flags = r16(src + p + 8), method = r16(src + p + 10), csize = r32(src + p + 20), usize = r32(src + p + 24);
        uint32_t nl = r16(src + p + 28), xl = r16(src + p + 30), cl = r16(src + p + 32), loff = r32(src + p + 42);
        if (p + 46 + nl > srcn) return 0;
        if (flags & 1) { rerr("OfficeMaster: '%s' 은(는) 암호가 걸린 파일이라 열 수 없습니다", srcPath, 0); return -1; }
        if (csize == 0xFFFFFFFFu || usize == 0xFFFFFFFFu || loff == 0xFFFFFFFFu) { rerr("OfficeMaster: '%s' 은(는) 너무 큰 파일 (zip64) 이라 열 수 없습니다", srcPath, 0); return -1; }
        if ((size_t)loff + 30 > srcn || r32(src + loff) != 0x04034b50) return 0;
        size_t data = loff + 30 + r16(src + loff + 26) + r16(src + loff + 28);
        if (data + csize > srcn) return 0;
        ZEnt *z = &zents[nz++];
        z->name = (char *)malloc(nl + 1); memcpy(z->name, src + p + 46, nl); z->name[nl] = 0;
        for (char *q = z->name; *q; q++) if (*q == '\\') *q = '/';
        z->off = (uint32_t)data; z->csize = csize; z->usize = usize; z->method = (int)method;
        p += 46 + nl + xl + cl;
    }
    return 1;
}
/* 부분 하나를 풀어 돌려줌 (끝에 0 · 없으면 NULL) — 대소문자 · 앞의 / 무시 */
static char *part(const char *name, size_t *len) {
    while (*name == '/') name++;
    for (int i = 0; i < nz; i++) {
        const char *a = zents[i].name, *b = name; while (*a == '/') a++;
        while (*a && *b && ((*a | 32) == (*b | 32))) { a++; b++; }
        if (*a || *b) continue;
        ZEnt *z = &zents[i];
        if (z->usize > (128u << 20)) { rerr("OfficeMaster: '%s' 의 %s 이(가) 너무 큽니다 (풀면 128 MB 넘음)", srcPath, z->name); return NULL; }
        char *out = (char *)malloc((size_t)z->usize + 1); if (!out) return NULL;
        if (z->method == 0) { if (z->csize != z->usize) { free(out); return NULL; } memcpy(out, src + z->off, z->usize); }
        else if (z->method == 8) { if (jbpInflate(src + z->off, z->csize, (uint8_t *)out, z->usize)) { free(out); rerr("OfficeMaster: '%s' 의 %s 을(를) 풀지 못했습니다 (깨진 파일)", srcPath, z->name); return NULL; } }
        else { free(out); rerr("OfficeMaster: '%s' 의 %s 은(는) 모르는 압축 방식입니다", srcPath, z->name); return NULL; }
        out[z->usize] = 0; if (len) *len = z->usize;
        return out;
    }
    return NULL;
}

/* ---------- 작은 XML 읽기 (접두사를 떼고 이름 비교) ---------- */
typedef struct { const char *p, *e; const char *name; size_t nl; const char *at, *ate; int end, self; } XT;
/* 다음 태그 — 1 = 찾음 · 0 = 끝 · -1 = DOCTYPE 등 거절 */
static int xNext(XT *x) {
    for (;;) {
        const char *q = (const char *)memchr(x->p, '<', (size_t)(x->e - x->p)); if (!q) return 0;
        if (q + 1 < x->e && q[1] == '?') { const char *z = strstr(q, "?>"); if (!z) return 0; x->p = z + 2; continue; }
        if (q + 3 < x->e && !strncmp(q, "<!--", 4)) { const char *z = strstr(q, "-->"); if (!z) return 0; x->p = z + 3; continue; }
        if (q + 8 < x->e && !strncmp(q, "<![CDATA[", 9)) { const char *z = strstr(q, "]]>"); if (!z) return 0; x->p = z + 3; continue; }
        if (q + 1 < x->e && q[1] == '!') return -1;
        const char *s = q + 1; x->end = 0; if (*s == '/') { x->end = 1; s++; }
        const char *n0 = s; while (s < x->e && *s != ' ' && *s != '>' && *s != '/' && *s != '\t' && *s != '\n' && *s != '\r') s++;
        const char *colon = (const char *)memchr(n0, ':', (size_t)(s - n0));
        x->name = colon ? colon + 1 : n0; x->nl = (size_t)(s - x->name);
        x->at = s;
        const char *g = s; char qc = 0;
        while (g < x->e && (qc || *g != '>')) { if (qc) { if (*g == qc) qc = 0; } else if (*g == '"' || *g == '\'') qc = *g; g++; }
        if (g >= x->e) return 0;
        x->self = g > x->at && g[-1] == '/';
        x->ate = x->self ? g - 1 : g;
        x->p = g + 1;
        return 1;
    }
}
static int xIs(const XT *x, const char *n) { size_t L = strlen(n); return x->nl == L && !memcmp(x->name, n, L); }
/* 엔티티 풀어 덧붙임 */
static void xDecode(RB *b, const char *s, const char *e) {
    while (s < e) {
        const char *a = (const char *)memchr(s, '&', (size_t)(e - s));
        if (!a) { rbPut(b, s, (size_t)(e - s)); return; }
        rbPut(b, s, (size_t)(a - s));
        const char *sc = (const char *)memchr(a, ';', (size_t)(e - a)); if (!sc || sc - a > 12) { rbS(b, "&"); s = a + 1; continue; }
        size_t L = (size_t)(sc - a - 1); const char *nm = a + 1;
        if (L == 3 && !strncmp(nm, "amp", 3)) rbS(b, "&"); else if (L == 2 && !strncmp(nm, "lt", 2)) rbS(b, "<"); else if (L == 2 && !strncmp(nm, "gt", 2)) rbS(b, ">");
        else if (L == 4 && !strncmp(nm, "quot", 4)) rbS(b, "\""); else if (L == 4 && !strncmp(nm, "apos", 4)) rbS(b, "'");
        else if (*nm == '#') {
            unsigned long u = nm[1] == 'x' || nm[1] == 'X' ? strtoul(nm + 2, NULL, 16) : strtoul(nm + 1, NULL, 10); char t[4]; int n;
            if (u < 0x80) { t[0] = (char)u; n = 1; } else if (u < 0x800) { t[0] = (char)(0xC0 | u >> 6); t[1] = (char)(0x80 | (u & 63)); n = 2; }
            else if (u < 0x10000) { t[0] = (char)(0xE0 | u >> 12); t[1] = (char)(0x80 | (u >> 6 & 63)); t[2] = (char)(0x80 | (u & 63)); n = 3; }
            else { t[0] = (char)(0xF0 | u >> 18); t[1] = (char)(0x80 | (u >> 12 & 63)); t[2] = (char)(0x80 | (u >> 6 & 63)); t[3] = (char)(0x80 | (u & 63)); n = 4; }
            if (u) rbPut(b, t, (size_t)n);
        } else rbPut(b, a, (size_t)(sc - a + 1));
        s = sc + 1;
    }
}
/* 속성 값 (접두사 뗀 이름) — 풀어서 out 에 · 1 = 있음 */
static int xAttr(const XT *x, const char *n, char *out, size_t on) {
    size_t L = strlen(n); const char *s = x->at;
    while (s < x->ate) {
        while (s < x->ate && (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r')) s++;
        const char *k = s; while (s < x->ate && *s != '=' && *s != ' ') s++;
        const char *ke = s; while (s < x->ate && *s != '"' && *s != '\'') s++;
        if (s >= x->ate) return 0;
        char qc = *s++; const char *v = s; while (s < x->ate && *s != qc) s++;
        const char *ve = s; if (s < x->ate) s++;
        const char *colon = (const char *)memchr(k, ':', (size_t)(ke - k)); const char *kl = colon ? colon + 1 : k;
        if ((size_t)(ke - kl) == L && !memcmp(kl, n, L)) { RB t = {0}; xDecode(&t, v, ve); snprintf(out, on, "%s", t.p ? t.p : ""); free(t.p); return 1; }
    }
    return 0;
}
/* 지금 태그 (<t>) 의 글 — 닫는 태그까지 */
static void xText(XT *x, RB *b) {
    if (x->self) return;
    const char *s = x->p, *q = s;
    for (;;) {
        q = (const char *)memchr(q, '<', (size_t)(x->e - q)); if (!q) { x->p = x->e; return; }
        if (!strncmp(q, "<![CDATA[", 9)) { xDecode(b, s, q); const char *z = strstr(q, "]]>"); if (!z) { x->p = x->e; return; } rbPut(b, q + 9, (size_t)(z - q - 9)); s = q = z + 3; continue; }
        break;
    }
    xDecode(b, s, q); x->p = q;
}

/* ---------- 경로 · rels ---------- */
static void joinPath(const char *base, const char *target, char *out, size_t on) {   /* base = 그 부분의 폴더 ("xl/") */
    if (target[0] == '/') { snprintf(out, on, "%s", target + 1); return; }
    char t[600]; snprintf(t, sizeof t, "%s%s", base, target);
    char *seg[64]; int ns = 0; char *tok = strtok(t, "/");
    while (tok && ns < 64) { if (!strcmp(tok, "..")) { if (ns) ns--; } else if (strcmp(tok, ".")) seg[ns++] = tok; tok = strtok(NULL, "/"); }
    out[0] = 0; for (int i = 0; i < ns; i++) { strncat(out, seg[i], on - strlen(out) - 1); if (i + 1 < ns) strncat(out, "/", on - strlen(out) - 1); }
}
typedef struct { char id[64], type[200], target[300]; } Rel;
static int readRels(const char *relPart, const char *base, Rel **out) {
    char *x = part(relPart, NULL); *out = NULL; if (!x) return 0;
    XT t = {x, x + strlen(x)}; int n = 0; Rel *R = NULL;
    while (xNext(&t) > 0) if (!t.end && xIs(&t, "Relationship")) {
        R = (Rel *)realloc(R, sizeof(Rel) * (size_t)(n + 1)); Rel *r = &R[n++]; char tg[300] = "";
        r->id[0] = r->type[0] = r->target[0] = 0;
        xAttr(&t, "Id", r->id, sizeof r->id); xAttr(&t, "Type", r->type, sizeof r->type); xAttr(&t, "Target", tg, sizeof tg);
        joinPath(base, tg, r->target, sizeof r->target);
    }
    free(x); *out = R; return n;
}
static int endsWith(const char *s, const char *e) { size_t a = strlen(s), b = strlen(e); return a >= b && !strcmp(s + a - b, e); }

/* ---------- 숫자 서식이 날짜인지 ---------- */
static int fmtIsDate(int id, const char *code) {
    if ((id >= 14 && id <= 22) || (id >= 45 && id <= 47) || (id >= 27 && id <= 36) || (id >= 50 && id <= 58)) return 1;   /* 27 ~ 36 · 50 ~ 58 = 동아시아 날짜 */
    if (!code || !*code) return 0;
    int q = 0, br = 0;
    for (const char *c = code; *c; c++) {
        if (q) { if (*c == '"') q = 0; continue; }
        if (*c == '"') { q = 1; continue; }
        if (*c == '\\' || *c == '_' || *c == '*') { if (c[1]) c++; continue; }
        if (*c == '[') { br = 1; continue; }
        if (br) { if (*c == ']') br = 0; continue; }
        char l = (char)(*c | 32);
        if (l == 'y' || l == 'd' || l == 'h' || l == 's' || l == 'm') return 1;
    }
    return 0;
}

/* ---------- 열기 ---------- */
JDH_COMMAND(openXlsx, const char *path) {
    closeSrc();
    snprintf(srcPath, sizeof srcPath, "%s", path);
    int n = jdh_file_size(path);
    if (n < 0) { rerr("OfficeMaster: '%s' 을(를) 찾지 못했습니다 (프로젝트 기준 경로 · 웹은 파일 허락이 필요 · 먼저 jaw.fileExists 로 확인)", path, 0); srcPath[0] = 0; return; }
    if (n > (64 << 20)) { rerr("OfficeMaster: '%s' 은(는) 64 MB 를 넘어 열지 않습니다", path, 0); srcPath[0] = 0; return; }
    src = (unsigned char *)malloc((size_t)n + 1); srcn = (size_t)jdh_file_read(path, src, n);
    if (srcn >= 8 && !memcmp(src, "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", 8)) { rerr("OfficeMaster: '%s' 은(는) 옛 엑셀 (.xls) 이거나 암호가 걸린 파일입니다 — 엑셀에서 .xlsx 로 다시 저장해 주세요", path, 0); closeSrc(); return; }
    int zi = zipIndex();
    if (zi <= 0) { if (!zi) rerr("OfficeMaster: '%s' 은(는) xlsx (zip) 파일이 아닙니다", path, 0); closeSrc(); return; }
    /* 통합 문서 부분 찾기 */
    Rel *R; int nr = readRels("_rels/.rels", "", &R); char wb[300] = "xl/workbook.xml";
    for (int i = 0; i < nr; i++) if (endsWith(R[i].type, "/officeDocument")) snprintf(wb, sizeof wb, "%s", R[i].target);
    free(R);
    char *w = part(wb, NULL);
    if (!w) { rerr("OfficeMaster: '%s' 에 통합 문서 (%s) 가 없습니다 — xlsx 가 아닌 것 같습니다", path, wb); closeSrc(); return; }
    if (strstr(w, "purl.oclc.org/ooxml")) { free(w); rerr("OfficeMaster: '%s' 은(는) Strict OOXML 형식이라 아직 못 읽습니다 — 엑셀에서 '통합 문서 (*.xlsx)' 로 다시 저장해 주세요", path, 0); closeSrc(); return; }
    char base[300]; snprintf(base, sizeof base, "%s", wb); char *sl = strrchr(base, '/'); if (sl) sl[1] = 0; else base[0] = 0;
    char relp[400]; snprintf(relp, sizeof relp, "%s_rels/%s.rels", base, sl ? strrchr(wb, '/') + 1 : wb);
    nr = readRels(relp, base, &R);
    XT t = {w, w + strlen(w)}; int rc;
    rbS(&sheetsJ, "[");
    while ((rc = xNext(&t)) > 0) {
        if (t.end) continue;
        if (xIs(&t, "workbookPr")) { char v[16]; if (xAttr(&t, "date1904", v, sizeof v)) date1904 = v[0] == '1' || v[0] == 't'; }
        else if (xIs(&t, "sheet")) {
            char nm[128] = "", id[64] = ""; xAttr(&t, "name", nm, sizeof nm); xAttr(&t, "id", id, sizeof id);
            rsh = (RSheet *)realloc(rsh, sizeof(RSheet) * (size_t)(nrsh + 1)); RSheet *s = &rsh[nrsh]; memset(s, 0, sizeof *s);
            snprintf(s->name, sizeof s->name, "%s", nm);
            for (int i = 0; i < nr; i++) if (!strcmp(R[i].id, id)) snprintf(s->part, sizeof s->part, "%s", R[i].target);
            if (nrsh) rbS(&sheetsJ, ", ");
            rbJ(&sheetsJ, nm); nrsh++;
        }
    }
    rbS(&sheetsJ, "]"); free(w);
    if (rc < 0) { free(R); rerr("OfficeMaster: '%s' 에 DOCTYPE 이 들어 있어 읽지 않습니다", path, 0); closeSrc(); return; }
    /* 공유 글자 */
    char sp[300] = "", stp[300] = "";
    for (int i = 0; i < nr; i++) { if (endsWith(R[i].type, "/sharedStrings")) snprintf(sp, sizeof sp, "%s", R[i].target); if (endsWith(R[i].type, "/styles")) snprintf(stp, sizeof stp, "%s", R[i].target); }
    free(R);
    char *x = *sp ? part(sp, NULL) : NULL;
    if (x) {
        XT s = {x, x + strlen(x)}; RB cur = {0}; int in = 0, ph = 0, cap = 0;
        while (xNext(&s) > 0) {
            if (xIs(&s, "si")) {
                if (!s.end && !s.self) { in = 1; cur.n = 0; if (cur.p) cur.p[0] = 0; }
                if (s.end || s.self) { if (nsst == cap) { cap = cap ? cap * 2 : 256; sst = (char **)realloc(sst, sizeof(char *) * (size_t)cap); } sst[nsst++] = strdup(cur.p && !s.self ? cur.p : ""); in = 0; }
            } else if (xIs(&s, "rPh")) ph = !s.end && !s.self;
            else if (in && !ph && !s.end && xIs(&s, "t")) xText(&s, &cur);
        }
        free(cur.p); free(x);
    }
    /* 칸 스타일 → 날짜 여부 */
    x = *stp ? part(stp, NULL) : NULL;
    if (x) {
        XT s = {x, x + strlen(x)}; int inX = 0, nf = 0; int *fid = NULL; char **fcode = NULL;
        while (xNext(&s) > 0) {
            if (xIs(&s, "numFmt") && !s.end) { char a[16] = "", c[256] = ""; xAttr(&s, "numFmtId", a, sizeof a); xAttr(&s, "formatCode", c, sizeof c);
                fid = (int *)realloc(fid, sizeof(int) * (size_t)(nf + 1)); fcode = (char **)realloc(fcode, sizeof(char *) * (size_t)(nf + 1)); fid[nf] = atoi(a); fcode[nf++] = strdup(c); }
            else if (xIs(&s, "cellXfs")) inX = !s.end && !s.self;
            else if (inX && !s.end && xIs(&s, "xf")) {
                char a[16] = "0"; xAttr(&s, "numFmtId", a, sizeof a); int id = atoi(a); const char *code = NULL;
                for (int i = 0; i < nf; i++) if (fid[i] == id) code = fcode[i];
                xfDate = (unsigned char *)realloc(xfDate, (size_t)nxf + 1); xfDate[nxf++] = (unsigned char)fmtIsDate(id, code);
            }
        }
        for (int i = 0; i < nf; i++) free(fcode[i]);
        free(fid); free(fcode); free(x);
    }
}
JDH_COMMAND(closeXlsx, void) { closeSrc(); }

/* ---------- 시트 읽기 (처음 쓸 때) ---------- */
static int parseRef(const char *p, int *row, int *col, const char **endp) {   /* "B12" · "$B$12" — 열만 · 행만도 (없는 쪽 0) */
    int c = 0, r = 0;
    if (*p == '$') p++;
    while (((*p | 32) >= 'a' && (*p | 32) <= 'z')) { c = c * 26 + ((*p | 32) - 'a' + 1); p++; if (c > 16384) return 0; }
    if (*p == '$') p++;
    while (*p >= '0' && *p <= '9') { r = r * 10 + (*p - '0'); p++; if (r > 1048576) return 0; }
    if (!c && !r) return 0;
    *row = r; *col = c; if (endp) *endp = p; return 1;
}
static int cellCmpR(const void *a, const void *b) { const RCell *x = (const RCell *)a, *y = (const RCell *)b; return x->r != y->r ? (x->r < y->r ? -1 : 1) : (x->c < y->c ? -1 : x->c > y->c); }
static RSheet *sheetOf(const char *cmd, const char *name) {
    if (!srcPath[0]) { char m[300]; snprintf(m, sizeof m, "OfficeMaster: %s 전에 먼저 ofm.openXlsx(\"경로\"); 로 원본 엑셀을 여세요", cmd); jdh_error(m); return NULL; }
    RSheet *S = NULL;
    if (!*name) S = nrsh ? &rsh[0] : NULL;
    else for (int i = 0; i < nrsh; i++) if (!strcmp(rsh[i].name, name)) S = &rsh[i];
    if (!S) { RB m = {0}; rbS(&m, "OfficeMaster: 원본에 그런 시트가 없습니다: \""); rbS(&m, name); rbS(&m, "\" (있는 시트: "); rbS(&m, sheetsJ.p ? sheetsJ.p : "[]"); rbS(&m, ")"); jdh_error(m.p); free(m.p); return NULL; }
    if (S->loaded) return S;
    S->loaded = 1; S->minR = S->minC = 0;
    char *x = *S->part ? part(S->part, NULL) : NULL; if (!x) return S;
    XT t = {x, x + strlen(x)}; int row = 0, col = 0; RB v = {0}, is = {0};
    while (xNext(&t) > 0) {
        if (!t.end && xIs(&t, "row")) { char a[16]; row = xAttr(&t, "r", a, sizeof a) ? atoi(a) : row + 1; col = 0; continue; }
        if (t.end || !xIs(&t, "c")) continue;
        char ra[24] = "", ta[12] = "", sa[12] = ""; int r = row, c = col + 1;
        if (xAttr(&t, "r", ra, sizeof ra)) { int rr, cc; if (parseRef(ra, &rr, &cc, NULL) && cc) { c = cc; if (rr) r = rr; } }
        xAttr(&t, "t", ta, sizeof ta); xAttr(&t, "s", sa, sizeof sa);
        col = c; if (!r) r = row ? row : 1;
        v.n = 0; if (v.p) v.p[0] = 0; is.n = 0; if (is.p) is.p[0] = 0; int hasV = 0, hasIs = 0;
        if (!t.self) {
            int inIs = 0, ph = 0;
            while (xNext(&t) > 0) {
                if (xIs(&t, "c") && t.end) break;
                if (xIs(&t, "is")) { inIs = !t.end; if (!t.end) hasIs = 1; }
                else if (xIs(&t, "rPh")) ph = !t.end && !t.self;
                else if (!t.end && xIs(&t, "v")) { xText(&t, &v); hasV = 1; }
                else if (!t.end && inIs && !ph && xIs(&t, "t")) xText(&t, &is);
            }
        }
        RCell cell = {r, c, 0, NULL};
        if (!strcmp(ta, "s")) { int k = hasV ? atoi(v.p) : -1; if (k >= 0 && k < nsst) { cell.t = 's'; cell.v = strdup(sst[k]); } }
        else if (!strcmp(ta, "inlineStr")) { if (hasIs) { cell.t = 's'; cell.v = strdup(is.p ? is.p : ""); } }
        else if (!strcmp(ta, "str") || !strcmp(ta, "d")) { if (hasV) { cell.t = 's'; cell.v = strdup(v.p ? v.p : ""); } }
        else if (!strcmp(ta, "b")) { if (hasV && v.p && *v.p) { cell.t = 'b'; cell.v = strdup(v.p[0] == '1' ? "1" : "0"); } }
        else if (!strcmp(ta, "e")) { if (hasV) { cell.t = 'e'; cell.v = strdup(v.p ? v.p : ""); } }
        else if (hasV && v.p && *v.p) { int xi = *sa ? atoi(sa) : 0; cell.t = xi >= 0 && xi < nxf && xfDate[xi] ? 'd' : 'n'; cell.v = strdup(v.p); }
        if (!cell.t) continue;
        if (cell.t == 's' && !*cell.v) { free(cell.v); continue; }
        if (S->n == S->cap) { S->cap = S->cap ? S->cap * 2 : 256; S->cells = (RCell *)realloc(S->cells, sizeof(RCell) * (size_t)S->cap); }
        if (S->n >= 2000000) { free(cell.v); break; }
        S->cells[S->n++] = cell;
        if (!S->minR || r < S->minR) S->minR = r;
        if (!S->minC || c < S->minC) S->minC = c;
        if (r > S->maxR) S->maxR = r;
        if (c > S->maxC) S->maxC = c;
    }
    free(v.p); free(is.p); free(x);
    if (S->n > 1) qsort(S->cells, (size_t)S->n, sizeof(RCell), cellCmpR);
    return S;
}
static RCell *cellAt(RSheet *S, int r, int c) {
    int lo = 0, hi = S->n - 1;
    while (lo <= hi) { int m = (lo + hi) / 2; RCell *x = &S->cells[m]; int d = x->r != r ? (x->r < r ? -1 : 1) : (x->c < c ? -1 : x->c > c); if (!d) return x; if (d < 0) lo = m + 1; else hi = m - 1; }
    return NULL;
}
/* 범위 "A1:D7" · "B2" · "A:C" · "2:5" · "" (값이 있는 범위) — 1 = 됨 */
static int rangeOf(const char *cmd, RSheet *S, const char *rg, int *r1, int *c1, int *r2, int *c2) {
    if (!*rg) { if (!S->n) { *r1 = *c1 = 1; *r2 = *c2 = 0; return 1; } *r1 = S->minR; *c1 = S->minC; *r2 = S->maxR; *c2 = S->maxC; return 1; }
    const char *e; int a, b, c, d;
    if (!parseRef(rg, &a, &b, &e)) goto bad;
    if (*e == ':') { if (!parseRef(e + 1, &c, &d, &e) || *e) goto bad; } else if (*e) goto bad; else { c = a; d = b; }
    if (!b != !d || !a != !c) goto bad;
    if (!b) { b = 1; d = S->maxC ? S->maxC : 1; }   /* "2:5" = 행 전체 */
    if (!a) { a = 1; c = S->maxR ? S->maxR : 1; }   /* "A:C" = 열 전체 (값 있는 데까지) */
    if (a > c) { int t = a; a = c; c = t; }
    if (b > d) { int t = b; b = d; d = t; }
    if ((double)(c - a + 1) * (d - b + 1) > 1000000) { char m[300]; snprintf(m, sizeof m, "OfficeMaster: %s 의 범위가 너무 큽니다 (칸 100 만 개까지 · 받은 값: \"%.60s\")", cmd, rg); jdh_error(m); return 0; }
    *r1 = a; *c1 = b; *r2 = c; *c2 = d; return 1;
bad: { char m[300]; snprintf(m, sizeof m, "OfficeMaster: %s 의 범위는 \"A1:D7\" · \"B2\" · \"A:C\" 꼴입니다 (받은 값: \"%.60s\")", cmd, rg); jdh_error(m); return 0; }
}

/* ---------- 값 → 글 ---------- */
static void shortNum(const char *raw, char *out, size_t on) {
    double v = strtod(raw, NULL); snprintf(out, on, "%.17g", v);
    for (int k = 15; k <= 17; k++) { char u[40]; snprintf(u, sizeof u, "%.*g", k, v); if (strtod(u, NULL) == v) { snprintf(out, on, "%s", u); break; } }
}
static void serialDate(double s, char *out, size_t on) {
    if (date1904) s += 1462;
    long days = (long)floor(s); double frac = s - (double)days;
    long secs = (long)floor(frac * 86400.0 + 0.5); if (secs >= 86400) { secs -= 86400; days++; }
    /* 엑셀 1900 체계: 1 = 1900-01-01 · 60 = 없는 1900-02-29 · 61 = 1900-03-01 */
    long d = days; int fake29 = 0;
    if (d == 60) fake29 = 1;
    if (d < 60) d += 1;   /* 60 앞은 하루 당김 */
    /* d = 1899-12-30 부터의 날 수 → 유닉스 날 (1970-01-01 = 25569) */
    long u = d - 25569;
    long zz = u + 719468, era = (zz >= 0 ? zz : zz - 146096) / 146097; long doe = zz - era * 146097;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; long y = yoe + era * 400; long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long mp = (5 * doy + 2) / 153; long dd = doy - (153 * mp + 2) / 5 + 1; long mm = mp + (mp < 10 ? 3 : -9); y += mm <= 2;
    if (fake29) { y = 1900; mm = 2; dd = 29; }
    if (!secs) snprintf(out, on, "%04ld-%02ld-%02ld", y, mm, dd);
    else if (secs % 60) snprintf(out, on, "%04ld-%02ld-%02ld %02ld:%02ld:%02ld", y, mm, dd, secs / 3600, secs / 60 % 60, secs % 60);
    else snprintf(out, on, "%04ld-%02ld-%02ld %02ld:%02ld", y, mm, dd, secs / 3600, secs / 60 % 60);
}
static void cellJson(RB *b, RCell *x) {
    char t[64];
    if (!x) { rbS(b, "\"\""); return; }
    switch (x->t) {
    case 'n': shortNum(x->v, t, sizeof t); rbS(b, t); break;
    case 'd': serialDate(strtod(x->v, NULL), t, sizeof t); rbJ(b, t); break;
    case 'b': rbS(b, x->v); break;
    default: rbJ(b, x->v);
    }
}

/* ---------- 읽기 명령 ---------- */
JDH_VALUE(const char *, sheets) { return sheetsJ.p ? sheetsJ.p : "[]"; }
JDH_VALUE(const char *, source) { return srcPath; }
JDH_FUNCTION(const char *, usedRange, const char *sheet) {
    RSheet *S = sheetOf("usedRange", sheet); outS[0] = 0; if (!S || !S->n) return outS;
    char a[8], b[8]; int c, n;
    for (c = S->minC, n = 0; c; c = (c - 1) / 26) a[n++] = (char)('A' + (c - 1) % 26); a[n] = 0;
    for (int i = 0; i < n / 2; i++) { char k = a[i]; a[i] = a[n - 1 - i]; a[n - 1 - i] = k; }
    for (c = S->maxC, n = 0; c; c = (c - 1) / 26) b[n++] = (char)('A' + (c - 1) % 26); b[n] = 0;
    for (int i = 0; i < n / 2; i++) { char k = b[i]; b[i] = b[n - 1 - i]; b[n - 1 - i] = k; }
    snprintf(outS, sizeof outS, "%s%d:%s%d", a, S->minR, b, S->maxR);
    return outS;
}
JDH_FUNCTION(const char *, readRange, const char *sheet, const char *range) {
    RSheet *S = sheetOf("readRange", sheet); int r1, c1, r2, c2;
    outJ.n = 0; rbS(&outJ, "");
    if (!S || !rangeOf("readRange", S, range, &r1, &c1, &r2, &c2)) return "[]";
    rbS(&outJ, "[");
    for (int r = r1; r <= r2; r++) {
        rbS(&outJ, r > r1 ? ", [" : "[");
        for (int c = c1; c <= c2; c++) { if (c > c1) rbS(&outJ, ", "); cellJson(&outJ, cellAt(S, r, c)); }
        rbS(&outJ, "]");
    }
    rbS(&outJ, "]");
    return outJ.p;
}
JDH_FUNCTION(const char *, readList, const char *sheet, const char *range) {
    RSheet *S = sheetOf("readList", sheet); int r1, c1, r2, c2;
    outJ.n = 0; rbS(&outJ, "");
    if (!S || !rangeOf("readList", S, range, &r1, &c1, &r2, &c2)) return "[]";
    rbS(&outJ, "[");
    for (int r = r1; r <= r2; r++) for (int c = c1; c <= c2; c++) { if (r > r1 || c > c1) rbS(&outJ, ", "); cellJson(&outJ, cellAt(S, r, c)); }
    rbS(&outJ, "]");
    return outJ.p;
}
static RCell *oneCell(const char *cmd, const char *sheet, const char *ref, int *ok) {
    RSheet *S = sheetOf(cmd, sheet); int r, c; const char *e; *ok = 0;
    if (!S) return NULL;
    if (!parseRef(ref, &r, &c, &e) || *e || !r || !c) { char m[300]; snprintf(m, sizeof m, "OfficeMaster: %s 의 칸 주소는 \"B2\" 꼴입니다 (받은 값: \"%.60s\")", cmd, ref); jdh_error(m); return NULL; }
    *ok = 1; return cellAt(S, r, c);
}
JDH_FUNCTION(double, readNum, const char *sheet, const char *ref) {
    int ok; RCell *x = oneCell("readNum", sheet, ref, &ok);
    if (!x) return 0;
    if (x->t == 'n' || x->t == 'd' || x->t == 'b') return strtod(x->v, NULL);
    if (x->t == 's') { char *e; double v = strtod(x->v, &e); return e != x->v && !*e ? v : 0; }
    return 0;
}
JDH_FUNCTION(const char *, readText, const char *sheet, const char *ref) {
    int ok; RCell *x = oneCell("readText", sheet, ref, &ok); outS[0] = 0;
    if (!x) return outS;
    if (x->t == 'n') shortNum(x->v, outS, sizeof outS);
    else if (x->t == 'd') serialDate(strtod(x->v, NULL), outS, sizeof outS);
    else if (x->t == 'b') snprintf(outS, sizeof outS, "%s", x->v[0] == '1' ? "TRUE" : "FALSE");
    else snprintf(outS, sizeof outS, "%s", x->v);
    return outS;
}
