/* o2_gltf.c — glTF · GLB
 * oje.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- glTF 2.0 (.gltf · .glb) · STL · PLY — m3_load 가 확장자로 고름 · 부분은 .obj 처럼 재질마다 ("id_1" …)
 *   모두 믿을 수 없는 파일: 자리 · 개수 · 번호를 전부 확인하고, 틀리면 NULL + err (멈추지 않음) · 읽는 것은 처음 한
 *     번뿐 (프레임마다 드는 것 없음)
 *   좌표는 그대로 (glTF = Y 위 · 오른손 · +Z 앞 = obJector 와 같음 · STL · PLY 는 정해진 축이 없어 파일 그대로) */
extern const unsigned char *proj_bytes(const char *path, size_t *len);
extern int stbi_info_from_memory(const unsigned char *buffer, int len, int *x, int *y, int *comp);
#define M3_MAXV (1 << 22) /* 꼭짓점 · 요소 한도 (약 400만) */
#define M3_MAXT (1 << 23) /* 삼각형 한도 */

static uint32_t le32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static float lef32(const unsigned char *p) {
    uint32_t u = le32(p);
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static void m3Free(Model3 *m, MB *b) {
    /* 틀린 파일 */
    if (m) {
        for (int i = 0; i < m->np; i++) {
            free(m->p[i].t);
            free(m->p[i].uv);
        }
        free(m->p);
        free(m->v);
        free(m->vn);
        free(m->uq);
        free(m->uqS);
        free(m->uqL);
        free(m);
    }
    if (b) free(b->capt);
}

static long mbTris(MB *b) {
    long n = 0;
    for (int i = 0; i < b->m->np; i++) n += b->m->p[i].ntri;
    return n;
}

static int wordIs(const char *w, size_t L, const char *k) {
    size_t n = strlen(k);
    if (L != n) return 0;
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)w[i]) != k[i]) return 0;
    return 1;
}

/* 작은 JSON (glTF 용 · 깊이 64 까지 · 끝에 0 이 없어도 됨) — k: o 객체 · a 배열 · s 글자 · n 수 · b 참거짓 · z null */
typedef struct JN {
    char k;
    int n;
    double d;
    char *s;
    struct JN **a;
    char **key;
} JN;

typedef struct {
    const char *p, *e;
    int depth, bad;
} JP;

static void jnFree(JN *j) {
    if (!j) return;
    for (int i = 0; i < j->n; i++) {
        jnFree(j->a[i]);
        if (j->key) free(j->key[i]);
    }
    free(j->a);
    free(j->key);
    free(j->s);
    free(j);
}

static void jpWs(JP *p) {
    while (p->p < p->e && (*p->p == ' ' || *p->p == '\t' || *p->p == '\n' || *p->p == '\r')) p->p++;
}

static int hexv(int c) {
    return c >= '0' && c <= '9'   ? c - '0'
           : c >= 'a' && c <= 'f' ? c - 'a' + 10
           : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                  : -1;
}

static char *jpStr(JP *p) { /* p->p 는 '"' */
    p->p++;
    size_t cap = 32, n = 0;
    char *o = jb_alloc(cap);
    for (;;) {
        if (p->p >= p->e) {
            p->bad = 1;
            break;
        }
        unsigned char c = (unsigned char)*p->p++;
        unsigned cp = c;
        int esc = 0;
        if (c == '"') break;
        if (c == '\\') {
            if (p->p >= p->e) {
                p->bad = 1;
                break;
            }
            char x = *p->p++;
            esc = 1;
            if (x == 'n') cp = '\n';
            else if (x == 't') cp = '\t';
            else if (x == 'r') cp = '\r';
            else if (x == 'b') cp = '\b';
            else if (x == 'f') cp = '\f';
            else if (x == 'u') {
                cp = 0;
                for (int i = 0; i < 4; i++) {
                    int h = p->p < p->e ? hexv(*p->p) : -1;
                    if (h < 0) {
                        p->bad = 1;
                        break;
                    }
                    cp = cp * 16 + (unsigned)h;
                    p->p++;
                }
                if (p->bad) break;
                if (cp >= 0xD800 && cp < 0xDC00 && p->e - p->p >= 6 && p->p[0] == '\\' &&
                    p->p[1] == 'u') { /* 대리 짝 */
                    unsigned lo = 0;
                    int ok = 1;
                    for (int i = 2; i < 6; i++) {
                        int h = hexv(p->p[i]);
                        if (h < 0) {
                            ok = 0;
                            break;
                        }
                        lo = lo * 16 + (unsigned)h;
                    }
                    if (ok && lo >= 0xDC00 && lo < 0xE000) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        p->p += 6;
                    }
                }
            } else cp = (unsigned char)x;
        }
        if (n + 5 >= cap) {
            cap *= 2;
            o = jb_realloc(o, cap);
        }
        if (!esc || cp < 0x80) o[n++] = (char)cp;
        else if (cp < 0x800) {
            o[n++] = (char)(0xC0 | cp >> 6);
            o[n++] = (char)(0x80 | (cp & 63));
        } else if (cp < 0x10000) {
            o[n++] = (char)(0xE0 | cp >> 12);
            o[n++] = (char)(0x80 | (cp >> 6 & 63));
            o[n++] = (char)(0x80 | (cp & 63));
        } else {
            o[n++] = (char)(0xF0 | cp >> 18);
            o[n++] = (char)(0x80 | (cp >> 12 & 63));
            o[n++] = (char)(0x80 | (cp >> 6 & 63));
            o[n++] = (char)(0x80 | (cp & 63));
        }
    }
    o[n] = 0;
    return o;
}

static JN *jpVal(JP *p) {
    jpWs(p);
    if (p->bad || p->p >= p->e || ++p->depth > 64) {
        p->bad = 1;
        return NULL;
    }
    JN *j = jb_calloc(sizeof(JN));
    char c = *p->p;
    if (c == '{' || c == '[') {
        int ob = c == '{', cap = 0;
        char close = ob ? '}' : ']';
        j->k = ob ? 'o' : 'a';
        p->p++;
        jpWs(p);
        if (p->p < p->e && *p->p == close) p->p++;
        else
            while (!p->bad) {
                char *key = NULL;
                if (ob) {
                    jpWs(p);
                    if (p->p >= p->e || *p->p != '"') {
                        p->bad = 1;
                        break;
                    }
                    key = jpStr(p);
                    jpWs(p);
                    if (p->bad || p->p >= p->e || *p->p != ':') {
                        free(key);
                        p->bad = 1;
                        break;
                    }
                    p->p++;
                }
                JN *v = jpVal(p);
                if (!v) {
                    free(key);
                    p->bad = 1;
                    break;
                }
                if (j->n == cap) {
                    cap = cap ? cap * 2 : 4;
                    j->a = jb_realloc(j->a, sizeof(JN *) * cap);
                    if (ob) j->key = jb_realloc(j->key, sizeof(char *) * cap);
                }
                j->a[j->n] = v;
                if (ob) j->key[j->n] = key;
                j->n++;
                jpWs(p);
                if (p->p >= p->e) {
                    p->bad = 1;
                    break;
                }
                if (*p->p == ',') {
                    p->p++;
                    continue;
                }
                if (*p->p == close) {
                    p->p++;
                    break;
                }
                p->bad = 1;
            }
    } else if (c == '"') {
        j->k = 's';
        j->s = jpStr(p);
    } else if (c == 't' || c == 'f' || c == 'n') {
        const char *w = c == 't' ? "true" : c == 'f' ? "false" : "null";
        size_t L = strlen(w);
        if ((size_t)(p->e - p->p) < L || memcmp(p->p, w, L)) p->bad = 1;
        else {
            p->p += L;
            j->k = c == 'n' ? 'z' : 'b';
            j->d = c == 't';
        }
    } else {
        char nb[64];
        int L = 0;
        while (p->p < p->e && L < 63 && *p->p && strchr("+-0123456789.eE", *p->p)) nb[L++] = *p->p++;
        nb[L] = 0;
        char *end;
        j->k = 'n';
        j->d = strtod(nb, &end);
        if (!L || *end || !isfinite(j->d)) p->bad = 1;
    }
    p->depth--;
    if (p->bad) {
        jnFree(j);
        return NULL;
    }
    return j;
}

static JN *jg(const JN *o, const char *k) {
    if (!o || o->k != 'o') return NULL;
    for (int i = 0; i < o->n; i++)
        if (!strcmp(o->key[i], k)) return o->a[i];
    return NULL;
}

static JN *ji(const JN *a, long i) { return a && a->k == 'a' && i >= 0 && i < a->n ? a->a[i] : NULL; }

static int jlen(const JN *a) { return a && a->k == 'a' ? a->n : 0; }

static double jnum(const JN *j, double def) { return j && j->k == 'n' ? j->d : def; }

/* 0 이상 정수 (아니면 def) */
static long jint(const JN *j, long def) {
    return j && j->k == 'n' && j->d >= 0 && j->d <= 2147483647.0 && j->d == floor(j->d) ? (long)j->d : def;
}

static const char *jstr(const JN *j) { return j && j->k == 's' ? j->s : ""; }

static unsigned char *b64dec(const char *s, size_t *on) {
    size_t L = strlen(s), n = 0;
    unsigned char *o = jb_alloc(L / 4 * 3 + 4);
    unsigned v = 0;
    int bits = 0;
    for (; *s && *s != '='; s++) {
        int c = (unsigned char)*s, d = c >= 'A' && c <= 'Z'   ? c - 'A'
                                       : c >= 'a' && c <= 'z' ? c - 'a' + 26
                                       : c >= '0' && c <= '9' ? c - '0' + 52
                                       : c == '+' || c == '-' ? 62
                                       : c == '/' || c == '_' ? 63
                                                              : -1;
        if (d < 0) continue;
        v = v << 6 | (unsigned)d;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            o[n++] = (unsigned char)(v >> bits);
        }
    }
    *on = n;
    return o;
}

static char *pctDec(const char *s) { /* URI 의 %XX */
    char *o = jb_alloc(strlen(s) + 1), *w = o;
    for (; *s; s++) {
        int a, b;
        if (*s == '%' && (a = hexv(s[1])) >= 0 && (b = hexv(s[2])) >= 0) {
            *w++ = (char)(a * 16 + b);
            s += 2;
        } else *w++ = *s;
    }
    *w = 0;
    return o;
}

typedef struct {
    const unsigned char *b;
    size_t n;
    unsigned char *own;
} GBuf;

typedef struct {
    JN *root;
    GBuf *buf;
    int nbuf;
    const char *path;
    char *err;
    int en;
    int bad;
    const char **img;
    int nimg;
    Skel *sk;
    int cn, cs;
} GL;

static int gErr(GL *g, const char *fmt, ...) {
    if (!g->bad) {
        va_list ap;
        va_start(ap, fmt);
        int k = snprintf(g->err, g->en, "%s: ", g->path);
        if (k < 0 || k >= g->en) k = 0;
        vsnprintf(g->err + k, g->en - k, fmt, ap);
        va_end(ap);
    }
    g->bad = 1;
    return 0;
}

/* uri (data: 또는 .gltf 기준 상대 경로) → 바이트 (own = 새로 잡은 것) */
static const unsigned char *gUri(GL *g, const char *uri, size_t *n, unsigned char **own, const char *what) {
    *own = NULL;
    if (!strncmp(uri, "data:", 5)) {
        const char *cm = strchr(uri, ',');
        if (!cm || cm - uri < 12 || strncmp(cm - 7, ";base64", 7)) {
            gErr(g, "%s 의 data: 주소는 base64 만 읽습니다", what);
            return NULL;
        }
        *own = b64dec(cm + 1, n);
        return *own;
    }
    if (strstr(uri, "://")) {
        gErr(g, "%s 이(가) 인터넷 주소입니다 (프로젝트 안의 파일만 읽습니다): %.80s", what, uri);
        return NULL;
    }
    char *u = pctDec(uri), *f = pathJoin(g->path, u);
    free(u);
    const unsigned char *b = proj_bytes(f, n);
    if (!b) gErr(g, "%s '%s' 이(가) 프로젝트에 없습니다", what, f);
    free(f);
    return b;
}

static int gView(GL *g, long bv, const unsigned char **p, size_t *len, size_t *stride) {
    JN *v = ji(jg(g->root, "bufferViews"), bv);
    if (!v) return gErr(g, "bufferView %ld 이(가) 없습니다", bv);
    long bi = jint(jg(v, "buffer"), -1);
    if (bi < 0 || bi >= g->nbuf) return gErr(g, "bufferView %ld 의 buffer 번호가 올바르지 않습니다", bv);
    double off = jnum(jg(v, "byteOffset"), 0), L = jnum(jg(v, "byteLength"), -1), st = jnum(jg(v, "byteStride"), 0);
    if (!(off >= 0 && L >= 0 && off + L <= (double)g->buf[bi].n))
        return gErr(g, "bufferView %ld 이(가) 버퍼 밖을 가리킵니다", bv);
    if (!(st == 0 || (st >= 1 && st <= 252))) return gErr(g, "bufferView %ld 의 byteStride 가 올바르지 않습니다", bv);
    *p = g->buf[bi].b + (size_t)off;
    *len = (size_t)L;
    *stride = (size_t)st;
    return 1;
}

static int gCompSize(long ct) {
    return ct == 5120 || ct == 5121 ? 1 : ct == 5122 || ct == 5123 ? 2 : ct == 5125 || ct == 5126 ? 4 : 0;
}

static double gComp(const unsigned char *q, long ct, int norm) { /* 리틀 엔디언 (glTF) */
    switch (ct) {
        case 5126: return lef32(q);
        case 5121: return norm ? q[0] / 255.0 : q[0];
        case 5120: {
            int c = (signed char)q[0];
            return norm ? fmax(c / 127.0, -1) : c;
        }
        case 5123: {
            unsigned v = q[0] | q[1] << 8;
            return norm ? v / 65535.0 : v;
        }
        case 5122: {
            int v = (short)(q[0] | q[1] << 8);
            return norm ? fmax(v / 32767.0, -1) : v;
        }
        case 5125: {
            uint32_t v = le32(q);
            return norm ? v / 4294967295.0 : v;
        }
    }
    return 0;
}

/* 접근자 → 촘촘한 double 배열 (count × want · 없는 성분은 0 · sparse 도 반영) · 실패하면 NULL */
static double *gAcc(GL *g, long ai, int want, long *cntOut) {
    JN *a = ji(jg(g->root, "accessors"), ai);
    if (!a) {
        gErr(g, "접근자 %ld 이(가) 없습니다", ai);
        return NULL;
    }
    long ct = jint(jg(a, "componentType"), 0), cnt = jint(jg(a, "count"), -1);
    int cs = gCompSize(ct);
    const char *ty = jstr(jg(a, "type"));
    int nc = !strcmp(ty, "SCALAR") ? 1
             : !strcmp(ty, "VEC2") ? 2
             : !strcmp(ty, "VEC3") ? 3
             : !strcmp(ty, "VEC4") ? 4
             : !strcmp(ty, "MAT2") ? 4
             : !strcmp(ty, "MAT3") ? 9
             : !strcmp(ty, "MAT4") ? 16
                                   : 0;
    JN *nj = jg(a, "normalized");
    int norm = nj && nj->k == 'b' && nj->d;
    if (!cs || !nc || cnt < 0) {
        gErr(g, "접근자 %ld 의 형식이 올바르지 않습니다", ai);
        return NULL;
    }
    if (cnt > M3_MAXV) {
        gErr(g, "접근자 %ld 이(가) 너무 큽니다 (%ld 개 · 한도 %d)", ai, cnt, M3_MAXV);
        return NULL;
    }
    double *o = jb_calloc(sizeof(double) * want * (cnt ? cnt : 1));
    int m = nc < want ? nc : want;
    size_t el = (size_t)cs * nc;
    JN *bvj = jg(a, "bufferView");
    if (bvj) {
        const unsigned char *p;
        size_t len, stride;
        if (!gView(g, jint(bvj, -1), &p, &len, &stride)) {
            free(o);
            return NULL;
        }
        double off = jnum(jg(a, "byteOffset"), 0);
        if (!stride) stride = el;
        if (!(off >= 0 && off <= (double)len) || (cnt && off + (double)(cnt - 1) * stride + el > (double)len)) {
            gErr(g, "접근자 %ld 이(가) bufferView 밖을 읽습니다", ai);
            free(o);
            return NULL;
        }
        const unsigned char *q = p + (size_t)off;
        for (long i = 0; i < cnt; i++, q += stride)
            for (int k = 0; k < m; k++) o[i * want + k] = gComp(q + k * cs, ct, norm);
    }
    JN *sp = jg(a, "sparse");
    if (sp) {
        long sc = jint(jg(sp, "count"), -1);
        JN *ix = jg(sp, "indices"), *vv = jg(sp, "values");
        long ict = jint(jg(ix, "componentType"), 0);
        int ics = ict == 5121 || ict == 5123 || ict == 5125 ? gCompSize(ict) : 0;
        const unsigned char *ip, *vp;
        size_t il, vl, st;
        if (sc < 1 || sc > cnt || !ics || !vv) {
            gErr(g, "접근자 %ld 의 sparse 가 올바르지 않습니다", ai);
            free(o);
            return NULL;
        }
        if (!gView(g, jint(jg(ix, "bufferView"), -1), &ip, &il, &st) ||
            !gView(g, jint(jg(vv, "bufferView"), -1), &vp, &vl, &st)) {
            free(o);
            return NULL;
        }
        double io = jnum(jg(ix, "byteOffset"), 0), vo = jnum(jg(vv, "byteOffset"), 0);
        if (!(io >= 0 && vo >= 0 && io + (double)sc * ics <= (double)il && vo + (double)sc * el <= (double)vl)) {
            gErr(g, "접근자 %ld 의 sparse 가 버퍼 밖을 읽습니다", ai);
            free(o);
            return NULL;
        }
        for (long j = 0; j < sc; j++) {
            double id = gComp(ip + (size_t)io + j * ics, ict, 0);
            if (id >= cnt) {
                gErr(g, "접근자 %ld 의 sparse 번호가 범위 밖입니다", ai);
                free(o);
                return NULL;
            }
            for (int k = 0; k < m; k++) o[(long)id * want + k] = gComp(vp + (size_t)vo + j * el + k * cs, ct, norm);
        }
    }
    *cntOut = cnt;
    return o;
}

/* 텍스쳐 → 그림 경로 (바깥 파일 = .gltf 기준 · 안에 든 그림 = 메모리 안의 파일 "모델#image<n>.png") · 못 쓰면 NULL
 * (기본 색만 · --log 에 ⚠) */
static const char *gImage(GL *g, long ti) {
    JN *t = ji(jg(g->root, "textures"), ti);
    if (!t) return NULL;
    long si = jint(jg(t, "source"), -1);
    JN *im = ji(jg(g->root, "images"), si);
    if (!im) {
        rt_sys("⚠ 모델 '%s' 의 텍스쳐 %ld 은(는) 읽을 수 없는 형식입니다 (png · jpg 만) — 기본 색으로 그립니다",
               g->path, ti);
        return NULL;
    }
    if (si < g->nimg && g->img[si]) return g->img[si][0] ? g->img[si] : NULL;
    if (si >= g->nimg) {
        g->img = jb_realloc(g->img, sizeof(char *) * (si + 1));
        for (long k = g->nimg; k <= si; k++) g->img[k] = NULL;
        g->nimg = (int)si + 1;
    }
    const char *res = "";
    JN *uj = jg(im, "uri"), *bvj = jg(im, "bufferView");
    if (uj && strncmp(jstr(uj), "data:", 5)) { /* 바깥 그림 파일 — .mtl 의 map_Kd 처럼 (없으면 setModel 이 ⚠) */
        if (strstr(jstr(uj), "://")) rt_sys("⚠ 모델 '%s' 의 그림이 인터넷 주소입니다 — 기본 색으로 그립니다", g->path);
        else {
            char *u = pctDec(jstr(uj)), *f = pathJoin(g->path, u);
            res = jb_in(f);
            free(u);
            free(f);
        }
    } else {
        const unsigned char *b = NULL;
        size_t n = 0;
        unsigned char *own = NULL;
        /* 그림이 틀려도 모델은 씀 */
        if (uj) {
            b = gUri(g, jstr(uj), &n, &own, "그림");
            if (g->bad) {
                g->bad = 0;
                b = NULL;
            }
        } else if (bvj) {
            size_t st;
            if (gView(g, jint(bvj, -1), &b, &n, &st)) {
                own = jb_alloc(n ? n : 1);
                memcpy(own, b, n);
                b = own;
            } else {
                g->bad = 0;
                b = NULL;
            }
        }
        int w, h, c;
        if (b && n && n < 0x7fffffff && stbi_info_from_memory(b, (int)n, &w, &h, &c)) {
            char *vp = jb_fmt("%s#image%ld.%s", g->path, si, b[0] == 0x89 ? "png" : "jpg");
            proj_put(vp, b, n);
            res = jb_in(vp);
            free(vp);
            own = NULL; /* 메모리 안의 파일이 가짐 */
        } else
            rt_sys("⚠ 모델 '%s' 안의 그림 %ld 을(를) 읽지 못했습니다 (png · jpg 만) — 기본 색으로 그립니다", g->path,
                   si);
        free(own);
    }
    g->img[si] = res;
    return res[0] ? res : NULL;
}

/* glTF 색은 선형 → 화면 (sRGB) */
static double lin2s(double c) {
    c = fmax(0, fmin(1, c));
    return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1 / 2.4) - 0.055;
}

static int gMatPart(GL *g, MB *b, long mi, int *tc) {
    JN *mat = ji(jg(g->root, "materials"), mi), *pbr = jg(mat, "pbrMetallicRoughness"),
       *fac = jg(pbr, "baseColorFactor"), *tex = jg(pbr, "baseColorTexture");
    JN *sg = jg(jg(mat, "extensions"), "KHR_materials_pbrSpecularGlossiness");
    if (!pbr && sg) {
        fac = jg(sg, "diffuseFactor");
        tex = jg(sg, "diffuseTexture");
    }
    char hx[8];
    hex3(lin2s(jnum(ji(fac, 0), 1)), lin2s(jnum(ji(fac, 1), 1)), lin2s(jnum(ji(fac, 2), 1)), hx);
    int P = mbPart(b, hx);
    *tc = 0;
    if (tex) {
        *tc = (int)jint(jg(tex, "texCoord"), 0);
        if (*tc > 7) *tc = 0;
        const char *tp = gImage(g, jint(jg(tex, "index"), -1));
        if (tp) b->m->p[P].texPath = tp;
    }
    { /* 재질 값 · 그림 (opx.setHDR · setQuality 가 켜졌거나 opx.setMaterialMap 을 부르면 씀) */
        JN *mr = jg(pbr, "metallicRoughnessTexture"), *nt = jg(mat, "normalTexture"), *ot = jg(mat, "occlusionTexture"),
           *et = jg(mat, "emissiveTexture"), *ef = jg(mat, "emissiveFactor");
        if (pbr || nt || ot || et || ef) {
            PbMat *q = jb_calloc(sizeof *q);
            q->m = (float)jnum(jg(pbr, "metallicFactor"), pbr ? 1 : 0);
            q->r = (float)jnum(jg(pbr, "roughnessFactor"), 1);
            q->ns = (float)jnum(jg(nt, "scale"), 1);
            double es = jnum(jg(jg(jg(mat, "extensions"), "KHR_materials_emissive_strength"), "emissiveStrength"), 1);
            for (int k = 0; k < 3; k++) q->em[k] = (float)(jnum(ji(ef, k), 0) * es);
#define GMT(n) \
    ((n) && jint(jg((n), "texCoord"), 0) == *tc ? gImage(g, jint(jg((n), "index"), -1)) \
                                                : NULL) /* 바탕 그림과 다른 uv 를 쓰는 그림은 건너뜀 */
            q->mr = GMT(mr);
            q->nor = GMT(nt);
            q->ao = GMT(ot);
            q->emt = GMT(et);
#undef GMT
            b->m->p[P].pm = q;
        }
    }
    return P;
}

#include "a01_anim.c"

typedef struct {
    int *part, *tc, nmat, defPart;
} GMat;

static int gPrim(GL *g, MB *b, JN *pr, const double *M, GMat *mt) {
    long mode = jint(jg(pr, "mode"), 4);
    if (mode < 4 || mode > 6) return 1; /* 점 · 선은 건너뜀 */
    JN *at = jg(pr, "attributes"), *pj = jg(at, "POSITION");
    if (!pj) return 1;
    if (jg(jg(pr, "extensions"), "KHR_draco_mesh_compression"))
        return gErr(g, "Draco 로 압축된 메쉬는 읽지 않습니다 (압축 없이 내보내세요)");
    long mi = jint(jg(pr, "material"), -1), part, tc = 0;
    if (mi >= 0 && mi < mt->nmat) {
        if (mt->part[mi] < 0) {
            int t;
            mt->part[mi] = gMatPart(g, b, mi, &t);
            mt->tc[mi] = t;
        }
        part = mt->part[mi];
        tc = mt->tc[mi];
    } else {
        if (mt->defPart < 0) mt->defPart = mbPart(b, "#ffffff");
        part = mt->defPart;
    }
    long nv, nt = 0, ni;
    double *P = gAcc(g, jint(pj, -1), 3, &nv), *T = NULL, *I = NULL;
    if (!P) return 0;
    for (long i = 0; i < nv * 3; i++)
        if (!isfinite(P[i])) {
            free(P);
            return gErr(g, "꼭짓점 좌표가 수가 아닙니다 (NaN · 무한)");
        }
    if (b->m->nv + nv > M3_MAXV) {
        free(P);
        return gErr(g, "꼭짓점이 너무 많습니다 (한도 %d)", M3_MAXV);
    }
    char tn[24];
    snprintf(tn, sizeof tn, "TEXCOORD_%ld", tc);
    JN *tj = jg(at, tn);
    if (tj) {
        T = gAcc(g, jint(tj, -1), 2, &nt);
        if (!T) {
            free(P);
            return 0;
        }
        if (nt < nv) {
            free(T);
            T = NULL;
        } else
            for (long i = 0; i < nv * 2; i++)
                if (!isfinite(T[i])) T[i] = 0;
    }
    double *NR = NULL;
    if (jg(at, "NORMAL")) {
        long nn;
        NR = gAcc(g, jint(jg(at, "NORMAL"), -1), 3, &nn);
        if (!NR) {
            free(P);
            free(T);
            return 0;
        }
        if (nn < nv) {
            free(NR);
            NR = NULL;
        }
    }
    static const double ID_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (g->sk && g->cn >= 0) {
        int sk = g->cs >= 0 && jg(at, "JOINTS_0") && jg(at, "WEIGHTS_0") ? g->cs : -1;
        double dt = M[0] * (M[5] * M[10] - M[9] * M[6]) - M[4] * (M[1] * M[10] - M[9] * M[2]) +
                    M[8] * (M[1] * M[6] - M[5] * M[2]);
        /* 스킨 메쉬는 마디 변환을 쓰지 않음 (glTF 규칙) */
        if (!skPrim(g, at, P, NR, nv, b->m->nv, g->cn, sk, dt)) {
            free(P);
            free(T);
            free(NR);
            return 0;
        }
        if (sk >= 0) M = ID_;
    }
    /* 법선 = 역전치 (여인수) */
    double NM[9] = {M[5] * M[10] - M[6] * M[9], M[6] * M[8] - M[4] * M[10], M[4] * M[9] - M[5] * M[8],
                    M[2] * M[9] - M[1] * M[10], M[0] * M[10] - M[2] * M[8], M[1] * M[8] - M[0] * M[9],
                    M[1] * M[6] - M[2] * M[5],  M[2] * M[4] - M[0] * M[6],  M[0] * M[5] - M[1] * M[4]};
    JN *ij = jg(pr, "indices");
    if (ij) {
        I = gAcc(g, jint(ij, -1), 1, &ni);
        if (!I) {
            free(P);
            free(T);
            free(NR);
            return 0;
        }
        for (long k = 0; k < ni; k++)
            if (!(I[k] >= 0 && I[k] < nv && I[k] == floor(I[k]))) {
                double bad = I[k];
                free(P);
                free(T);
                free(I);
                free(NR);
                return gErr(g, "면의 꼭짓점 번호 %.0f 이(가) 범위 밖입니다 (꼭짓점 %ld 개)", bad, nv);
            }
    } else ni = nv;
    long ntri = mode == 4 ? ni / 3 : ni >= 3 ? ni - 2 : 0;
    if (mbTris(b) + ntri > M3_MAXT) {
        free(P);
        free(T);
        free(I);
        free(NR);
        return gErr(g, "삼각형이 너무 많습니다 (한도 %d)", M3_MAXT);
    }
    int base = b->m->nv;
    for (long i = 0; i < nv; i++) {
        const double *p = P + i * 3;
        mbV(b, M[0] * p[0] + M[4] * p[1] + M[8] * p[2] + M[12], M[1] * p[0] + M[5] * p[1] + M[9] * p[2] + M[13],
            M[2] * p[0] + M[6] * p[1] + M[10] * p[2] + M[14]);
    }
    double det =
        M[0] * (M[5] * M[10] - M[9] * M[6]) - M[4] * (M[1] * M[10] - M[9] * M[2]) + M[8] * (M[1] * M[6] - M[5] * M[2]);
    for (long k = 0; k < ntri; k++) {
        long q[3], v[3];
        if (mode == 4) {
            q[0] = k * 3;
            q[1] = k * 3 + 1;
            q[2] = k * 3 + 2;
        }
        /* 띠: 홀수 번째는 순서를 바꿔 같은 방향 */
        else if (mode == 5) {
            q[0] = k + (k & 1);
            q[1] = k + 1 - (k & 1);
            q[2] = k + 2;
        } else {
            q[0] = 0;
            q[1] = k + 1;
            q[2] = k + 2;
        } /* 부채 */
        for (int z = 0; z < 3; z++) v[z] = I ? (long)I[q[z]] : q[z];
        if (v[0] == v[1] || v[1] == v[2] || v[0] == v[2]) continue; /* 띠를 잇는 퇴화 삼각형 */
        if (det < 0) {
            long s = v[1];
            v[1] = v[2];
            v[2] = s;
        } /* 거울 변환이면 감는 방향을 되돌림 */
        /* glTF 의 UV 는 왼쪽 위가 0 (뒤집지 않음) */
        float uv[6];
        if (T)
            for (int z = 0; z < 3; z++) {
                uv[z * 2] = (float)T[v[z] * 2];
                uv[z * 2 + 1] = (float)T[v[z] * 2 + 1];
            }
        mbTri(b, (int)part, base + (int)v[0], base + (int)v[1], base + (int)v[2], T ? uv : NULL);
        if (NR || b->m->p[part].fnrm) {
            Part3 *pt = &b->m->p[part];
            int n = pt->ntri;
            if (!pt->fnrm || (n & (n - 1)) == 0) {
                int z = 16;
                while (z < n + 1) z *= 2;
                float(*f)[9] = jb_calloc(sizeof(float) * 9 * z);
                if (pt->fnrm) memcpy(f, pt->fnrm, sizeof(float) * 9 * (n - 1));
                free(pt->fnrm);
                pt->fnrm = f;
            }
            float *o = pt->fnrm[n - 1];
            double sg = det < 0 ? -1 : 1;
            for (int z = 0; z < 3; z++) {
                static const double Z0[3];
                const double *e = NR ? NR + v[z] * 3 : Z0;
                for (int c = 0; c < 3; c++)
                    o[z * 3 + c] = (float)(sg * (NM[c] * e[0] + NM[3 + c] * e[1] + NM[6 + c] * e[2]));
            }
        }
    }
    free(P);
    free(T);
    free(I);
    free(NR);
    return 1;
}

static void mat4mul(const double *A, const double *B, double *O) {
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++) {
            double s = 0;
            for (int k = 0; k < 4; k++) s += A[k * 4 + r] * B[c * 4 + k];
            O[c * 4 + r] = s;
        }
}

static int gNode(GL *g, MB *b, long ni, const double *PM, unsigned char *seen, int depth, GMat *mt) {
    /* 고리 · 두 번 나오는 마디는 한 번만 */
    JN *n = ji(jg(g->root, "nodes"), ni);
    if (!n || seen[ni] || depth > 64) return 1;
    seen[ni] = 1;
    double L[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, W[16];
    JN *mj = jg(n, "matrix");
    if (jlen(mj) == 16)
        for (int k = 0; k < 16; k++) L[k] = jnum(mj->a[k], L[k]); /* 열 우선 */
    else { /* T · R (사원수 x y z w) · S */
        JN *tj = jg(n, "translation"), *rj = jg(n, "rotation"), *sj = jg(n, "scale");
        double t[3], s[3], q[4];
        for (int k = 0; k < 3; k++) {
            t[k] = jnum(ji(tj, k), 0);
            s[k] = jnum(ji(sj, k), 1);
        }
        for (int k = 0; k < 4; k++) q[k] = jnum(ji(rj, k), k == 3);
        double ql = sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        if (ql > 1e-12)
            for (int k = 0; k < 4; k++) q[k] /= ql;
        else {
            q[0] = q[1] = q[2] = 0;
            q[3] = 1;
        }
        double x = q[0], y = q[1], z = q[2], w = q[3];
        double R[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)},
                          {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)},
                          {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
        for (int c = 0; c < 3; c++)
            for (int r = 0; r < 3; r++) L[c * 4 + r] = R[r][c] * s[c];
        for (int k = 0; k < 3; k++) L[12 + k] = t[k];
    }
    mat4mul(PM, L, W);
    if (jg(n, "mesh")) {
        long mi = jint(jg(n, "mesh"), -1);
        JN *ms = ji(jg(g->root, "meshes"), mi), *pa = jg(ms, "primitives");
        if (!ms) return gErr(g, "메쉬 %ld 이(가) 없습니다", mi);
        long sk = jint(jg(n, "skin"), -1);
        g->cn = (int)ni;
        g->cs = sk >= 0 && sk < jlen(jg(g->root, "skins")) ? (int)sk : -1;
        for (int k = 0; k < jlen(pa); k++)
            if (!gPrim(g, b, pa->a[k], W, mt)) return 0;
    }
    JN *ch = jg(n, "children");
    for (int k = 0; k < jlen(ch); k++)
        if (!gNode(g, b, jint(ch->a[k], -1), W, seen, depth + 1, mt)) return 0;
    return 1;
}

/* glTF 2.0 — .gltf (JSON + 바깥 .bin · 그림 · data: 주소) · .glb (한 파일 · 안에 든 그림)
 *   장면 (scene · 없으면 0번 · 장면이 없으면 부모 없는 마디 · 마디도 없으면 모든 메쉬) 의 메쉬에 마디 변환 (matrix ·
 *     TRS) 을 곱해 한 모델로
 *   부분 = 재질마다 (baseColorFactor → 색 · baseColorTexture → 텍스쳐) · 삼각형 · 띠 · 부채 (점 · 선은 건너뜀) · 뼈 ·
 *     동작은 oje/a01_anim.c · 모프는 읽지 않음 (모양만) */
static Model3 *m3_load_gltf(const char *path, char *err, int en) {
    size_t n;
    const unsigned char *d = proj_bytes(path, &n);
    if (!d) {
        snprintf(err, en, "프로젝트에 '%s' 파일이 없습니다", path);
        return NULL;
    }
    const char *js = (const char *)d, *je = js + n;
    const unsigned char *bin = NULL;
    size_t binN = 0;
    if (n >= 12 && !memcmp(d, "glTF", 4)) { /* glb: 머리 12 바이트 · 조각 (길이 · 종류 · 내용) — JSON 하나 + BIN 하나 */
        uint32_t ver = le32(d + 4), tot = le32(d + 8);
        if (ver != 2) {
            snprintf(err, en, "%s: glTF %u 판은 읽지 않습니다 (2.0 만)", path, ver);
            return NULL;
        }
        if (tot > n) {
            snprintf(err, en, "%s: glb 파일이 잘렸습니다", path);
            return NULL;
        }
        js = je = NULL;
        for (size_t off = 12; off + 8 <= tot;) {
            uint32_t cl = le32(d + off), ty = le32(d + off + 4);
            if (cl > tot - off - 8) {
                snprintf(err, en, "%s: glb 조각의 길이가 파일 밖을 가리킵니다", path);
                return NULL;
            }
            if (ty == 0x4E4F534A && !js) {
                js = (const char *)d + off + 8;
                je = js + cl;
            } else if (ty == 0x004E4942 && !bin) {
                bin = d + off + 8;
                binN = cl;
            }
            off += 8 + (size_t)cl;
        }
        if (!js) {
            snprintf(err, en, "%s: glb 에 JSON 조각이 없습니다", path);
            return NULL;
        }
    }
    if (je - js >= 3 && !memcmp(js, "\xEF\xBB\xBF", 3)) js += 3;
    JP jp = {js, je, 0, 0};
    JN *root = jpVal(&jp);
    if (!root || root->k != 'o') {
        jnFree(root);
        snprintf(err, en, "%s: glTF 의 JSON 을 읽지 못했습니다", path);
        return NULL;
    }
    const char *ver = jstr(jg(jg(root, "asset"), "version"));
    if (*ver && ver[0] != '2') {
        snprintf(err, en, "%s: glTF %.20s 판은 읽지 않습니다 (2.0 만)", path, ver);
        jnFree(root);
        return NULL;
    }
    GL g = {root, NULL, 0, path, err, en, 0, NULL, 0, NULL, -1, -1};
    JN *bufs = jg(root, "buffers");
    g.nbuf = jlen(bufs);
    g.buf = jb_calloc(sizeof(GBuf) * (g.nbuf + 1));
    for (int i = 0; i < g.nbuf && !g.bad; i++) {
        JN *bj = bufs->a[i], *uj = jg(bj, "uri");
        double bl = jnum(jg(bj, "byteLength"), -1);
        size_t k = 0;
        const unsigned char *p;
        if (uj) p = gUri(&g, jstr(uj), &k, &g.buf[i].own, "버퍼");
        else {
            p = bin;
            k = binN;
            if (!p) gErr(&g, "버퍼 %d 에 uri 가 없고 glb 의 BIN 조각도 없습니다", i);
        }
        if (g.bad) break;
        if (!(bl >= 0 && bl <= (double)k)) {
            gErr(&g, "버퍼 %d 의 byteLength (%.0f) 가 실제 크기 (%zu) 보다 큽니다", i, bl, k);
            break;
        }
        g.buf[i].b = p;
        g.buf[i].n = (size_t)bl;
    }
    MB b;
    Model3 *m = mbNew(path, &b);
    if (!g.bad) g.sk = skNew(&g);
    JN *nodes = jg(root, "nodes");
    GMat mt = {NULL, NULL, jlen(jg(root, "materials")), -1};
    mt.part = jb_alloc(sizeof(int) * (mt.nmat + 1));
    mt.tc = jb_alloc(sizeof(int) * (mt.nmat + 1));
    for (int i = 0; i < mt.nmat; i++) mt.part[i] = -1;
    int nn = jlen(nodes);
    unsigned char *seen = jb_calloc(nn + 1);
    static const double ID[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (!g.bad) {
        JN *scs = jg(root, "scenes"), *sc = ji(scs, jint(jg(root, "scene"), 0));
        if (!sc) sc = ji(scs, 0);
        JN *rn = jg(sc, "nodes");
        if (sc) {
            for (int k = 0; k < jlen(rn) && !g.bad; k++) gNode(&g, &b, jint(rn->a[k], -1), ID, seen, 0, &mt);
        } else if (nn) { /* 장면이 없음: 부모 없는 마디 */
            unsigned char *child = jb_calloc(nn + 1);
            for (int i = 0; i < nn; i++) {
                JN *ch = jg(nodes->a[i], "children");
                for (int k = 0; k < jlen(ch); k++) {
                    long c = jint(ch->a[k], -1);
                    if (c >= 0 && c < nn) child[c] = 1;
                }
            }
            for (int i = 0; i < nn && !g.bad; i++)
                if (!child[i]) gNode(&g, &b, i, ID, seen, 0, &mt);
            free(child);
        } else { /* 마디도 없음: 모든 메쉬 */
            JN *ms = jg(root, "meshes");
            for (int i = 0; i < jlen(ms) && !g.bad; i++) {
                JN *pa = jg(ms->a[i], "primitives");
                for (int k = 0; k < jlen(pa) && !g.bad; k++) gPrim(&g, &b, pa->a[k], ID, &mt);
            }
        }
    }
    skDone(&g, m);
    for (int i = 0; i < g.nbuf; i++) free(g.buf[i].own);
    free(g.buf);
    free(g.img);
    free(mt.part);
    free(mt.tc);
    free(seen);
    jnFree(root);
    if (!g.bad && (!m->nv || !mbTris(&b))) {
        snprintf(err, en, "'%s' 에 삼각형 메쉬가 없습니다", path);
        g.bad = 1;
    }
    if (g.bad) {
        m3Free(m, &b);
        return NULL;
    }
    free(b.capt);
    return m;
}
