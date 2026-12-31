/* o3_formats.c — .stl · .ply
 * oje.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 꼭짓점 합치기 (STL 은 삼각형마다 꼭짓점 3 개를 따로 적음) — 좌표가 같으면 같은 꼭짓점 */
typedef struct {
    int *t;
    unsigned cap, n;
} VH;

static unsigned vhHash(const double *p) {
    uint64_t h = 1469598103934665603ULL;
    for (int k = 0; k < 3; k++) {
        double v = p[k] + 0.0;
        uint64_t u;
        memcpy(&u, &v, 8);
        h = (h ^ u) * 1099511628211ULL;
        h ^= h >> 29;
    }
    return (unsigned)(h ^ h >> 32);
}

static int vhGet(VH *h, MB *b, double x, double y, double z) {
    Model3 *m = b->m;
    if ((h->n + 1) * 2 > h->cap) {
        unsigned nc = h->cap ? h->cap * 2 : 1024;
        free(h->t);
        h->t = jb_alloc(sizeof(int) * nc);
        memset(h->t, 0xff, sizeof(int) * nc);
        h->cap = nc;
        for (int i = 0; i < m->nv; i++) {
            unsigned k = vhHash(m->v[i]) & (nc - 1);
            while (h->t[k] >= 0) k = (k + 1) & (nc - 1);
            h->t[k] = i;
        }
    }
    double p[3] = {x + 0.0, y + 0.0, z + 0.0};
    unsigned k = vhHash(p) & (h->cap - 1); /* + 0.0: -0 → 0 */
    while (h->t[k] >= 0) {
        const double *q = m->v[h->t[k]];
        if (q[0] == p[0] && q[1] == p[1] && q[2] == p[2]) return h->t[k];
        k = (k + 1) & (h->cap - 1);
    }
    h->n++;
    return h->t[k] = mbV(b, p[0], p[1], p[2]);
}

/* STL — 바이너리 (크기 = 84 + 50 × 삼각형 수 로 가림 · "solid" 로 시작해도) · 글자 (vertex · outer loop 마다 부채꼴)
 * · 부분 하나 (흰색 · UV 없음) */
static Model3 *m3_load_stl(const char *path, char *err, int en) {
    size_t n;
    const unsigned char *d = proj_bytes(path, &n);
    if (!d) {
        snprintf(err, en, "프로젝트에 '%s' 파일이 없습니다", path);
        return NULL;
    }
    MB b;
    Model3 *m = mbNew(path, &b);
    int P = mbPart(&b, "#ffffff");
    VH h = {0};
    const char *why = NULL;
    if (n >= 84 && 84 + 50 * (uint64_t)le32(d + 80) == n) {
        uint32_t nt = le32(d + 80);
        if (nt > M3_MAXT) why = "삼각형이 너무 많습니다";
        for (uint32_t i = 0; i < nt && !why; i++) {
            const unsigned char *q = d + 84 + (size_t)i * 50 + 12;
            int v[3], ok = 1;
            for (int z = 0; z < 3 && ok; z++) {
                double x = lef32(q + z * 12), y = lef32(q + z * 12 + 4), w = lef32(q + z * 12 + 8);
                if (!isfinite(x) || !isfinite(y) || !isfinite(w)) ok = 0;
                else v[z] = vhGet(&h, &b, x, y, w);
            }
            if (ok && v[0] != v[1] && v[1] != v[2] && v[0] != v[2]) mbTri(&b, P, v[0], v[1], v[2], NULL);
        }
    } else { /* 글자 STL (프로젝트 파일은 끝에 0 이 있음 · 0 에서 멈춤) */
        const char *s = (const char *)d, *e = s + n;
        int lv[64], nl = 0;
        while (s < e && *s && !why) {
            while (s < e && *s && isspace((unsigned char)*s)) s++;
            const char *w = s;
            while (s < e && *s && !isspace((unsigned char)*s)) s++;
            size_t L = (size_t)(s - w);
            if (wordIs(w, L, "vertex")) {
                double c[3];
                for (int k = 0; k < 3 && !why; k++) {
                    char *z;
                    c[k] = strtod(s, &z);
                    if (z == s || !isfinite(c[k])) why = "vertex 다음에 수 3 개가 필요합니다";
                    else s = z;
                }
                if (why) break;
                if (m->nv >= M3_MAXV) why = "꼭짓점이 너무 많습니다";
                else if (nl < 64) lv[nl++] = vhGet(&h, &b, c[0], c[1], c[2]);
            } else if (wordIs(w, L, "endloop") || wordIs(w, L, "endfacet")) {
                for (int k = 1; k + 1 < nl; k++)
                    if (lv[0] != lv[k] && lv[k] != lv[k + 1] && lv[0] != lv[k + 1])
                        mbTri(&b, P, lv[0], lv[k], lv[k + 1], NULL);
                nl = 0;
                if (m->p[P].ntri > M3_MAXT) why = "삼각형이 너무 많습니다";
            }
        }
    }
    free(h.t);
    if (!why && (!m->nv || !m->p[P].ntri)) why = "삼각형이 없습니다 (STL 이 아니거나 비었습니다)";
    if (why) {
        snprintf(err, en, "%s: %s", path, why);
        m3Free(m, &b);
        return NULL;
    }
    free(b.capt);
    return m;
}

/* PLY — ascii · binary_little_endian · binary_big_endian · vertex (x y z · s t / u v · red green blue) · face
 *   (vertex_indices 목록 · 부채꼴 · texcoord 목록) · 다른 요소는 건너뜀
 *   부분 하나 — 꼭짓점 색이 있으면 그 평균이 부분 색 (부분은 색이 하나) · UV 는 .obj 처럼 위 = v 1 */
enum { PY_I8 = 1, PY_U8, PY_I16, PY_U16, PY_I32, PY_U32, PY_F32, PY_F64 };

static int plyType(const char *t) {
    static const char *N[][2] = {{"char", "int8"}, {"uchar", "uint8"}, {"short", "int16"},   {"ushort", "uint16"},
                                 {"int", "int32"}, {"uint", "uint32"}, {"float", "float32"}, {"double", "float64"}};
    for (int i = 0; i < 8; i++)
        if (!strcmp(t, N[i][0]) || !strcmp(t, N[i][1])) return i + 1;
    return 0;
}

static const int PY_SZ[] = {0, 1, 1, 2, 2, 4, 4, 4, 8};

typedef struct {
    const unsigned char *p, *e;
    int fmt;
} PR; /* fmt 0 = ascii · 1 = 리틀 · 2 = 빅 엔디언 */

static int plyRd(PR *r, int t, double *out) {
    if (!r->fmt) {
        while (r->p < r->e && isspace(*r->p)) r->p++;
        char nb[64];
        int L = 0;
        while (r->p < r->e && L < 63 && *r->p && !isspace(*r->p)) nb[L++] = (char)*r->p++;
        nb[L] = 0;
        char *z;
        *out = strtod(nb, &z);
        return L && !*z && isfinite(*out);
    }
    int sz = PY_SZ[t];
    if (r->e - r->p < sz) return 0;
    unsigned char q[8];
    for (int i = 0; i < sz; i++) q[i] = r->p[r->fmt == 2 ? sz - 1 - i : i];
    r->p += sz;
    switch (t) {
        case PY_I8: *out = (signed char)q[0]; break;
        case PY_U8: *out = q[0]; break;
        case PY_I16: *out = (short)(q[0] | q[1] << 8); break;
        case PY_U16: *out = q[0] | q[1] << 8; break;
        case PY_I32: *out = (int32_t)le32(q); break;
        case PY_U32: *out = le32(q); break;
        case PY_F32: *out = lef32(q); break;
        default: {
            uint64_t u = 0;
            for (int i = 7; i >= 0; i--) u = u << 8 | q[i];
            double v;
            memcpy(&v, &u, 8);
            *out = v;
            break;
        }
    }
    return isfinite(*out);
}

typedef struct {
    char name[32];
    int t, lt;
} PProp; /* lt = 목록의 개수 형식 (0 = 목록 아님) */

typedef struct {
    char name[32];
    long cnt;
    int np;
    PProp p[32];
} PElem;

static Model3 *m3_load_ply(const char *path, char *err, int en) {
    size_t n;
    const unsigned char *d = proj_bytes(path, &n);
    if (!d) {
        snprintf(err, en, "프로젝트에 '%s' 파일이 없습니다", path);
        return NULL;
    }
    if (n < 4 || memcmp(d, "ply", 3) || (d[3] != '\n' && d[3] != '\r')) {
        snprintf(err, en, "%s: PLY 파일이 아닙니다 (첫 줄이 ply 여야 합니다)", path);
        return NULL;
    }
    static PElem el[16];
    int ne = 0, fmt = -1;
    const unsigned char *s = d, *e = d + n, *body = NULL;
    const char *why = NULL;
    while (s < e && !why) { /* 머리 (줄마다 · end_header 까지) */
        const unsigned char *le = memchr(s, '\n', (size_t)(e - s));
        if (!le) le = e;
        char line[256];
        size_t L = (size_t)(le - s);
        if (L >= sizeof line) L = sizeof line - 1;
        memcpy(line, s, L);
        line[L] = 0;
        if (L && line[L - 1] == '\r') line[--L] = 0;
        s = le < e ? le + 1 : e;
        char a[64] = "", b2[64] = "", c[64] = "", d2[64] = "", e2[64] = "";
        int k = sscanf(line, "%63s %63s %63s %63s %63s", a, b2, c, d2, e2);
        if (!strcmp(a, "end_header")) {
            body = s;
            break;
        }
        if (!strcmp(a, "format"))
            fmt = !strcmp(b2, "ascii")                  ? 0
                  : !strcmp(b2, "binary_little_endian") ? 1
                  : !strcmp(b2, "binary_big_endian")    ? 2
                                                        : -2;
        else if (!strcmp(a, "element") && k >= 3) {
            char *z;
            double cnt = strtod(c, &z);
            if (ne == 16) why = "요소가 너무 많습니다";
            else if (*z || !(cnt >= 0 && cnt <= M3_MAXT)) why = "요소의 개수가 올바르지 않거나 너무 큽니다";
            else {
                PElem *E = &el[ne++];
                memset(E, 0, sizeof *E);
                snprintf(E->name, sizeof E->name, "%s", b2);
                E->cnt = (long)cnt;
            }
        } else if (!strcmp(a, "property") && ne) {
            PElem *E = &el[ne - 1];
            if (E->np == 32) {
                why = "속성이 너무 많습니다";
                break;
            }
            PProp *p = &E->p[E->np++];
            if (!strcmp(b2, "list")) {
                p->lt = plyType(c);
                p->t = plyType(d2);
                snprintf(p->name, sizeof p->name, "%s", e2);
                if (!p->lt || p->lt >= PY_F32 || !p->t) why = "목록 속성의 형식이 올바르지 않습니다";
            } else {
                p->t = plyType(b2);
                snprintf(p->name, sizeof p->name, "%s", c);
                if (!p->t) why = "속성 형식을 모릅니다";
            }
        }
    }
    if (!why && !body) why = "머리에 end_header 가 없습니다";
    if (!why && fmt < 0) why = "형식 (format ascii · binary_little_endian · binary_big_endian) 이 없거나 모릅니다";
    if (why) {
        snprintf(err, en, "%s: PLY %s", path, why);
        return NULL;
    }
    MB b;
    Model3 *m = mbNew(path, &b);
    int P = mbPart(&b, "#ffffff");
    double(*vuv)[2] = NULL;
    int hasUV = 0;
    long nCol = 0;
    double cs[3] = {0, 0, 0};
    /* 면: 꼭짓점 번호를 이어 붙임 (fn = 면마다 개수) · ft = 번호마다 UV 2 개 (texcoord) · fT = 그 면에 UV 가 있음 */
    int *fi = NULL, *fn = NULL;
    float *ft = NULL;
    unsigned char *fT = NULL;
    long nfi = 0, cfi = 0, nf = 0, cf = 0;
    static float tcb[2048];
    PR r = {body, e, fmt};
    for (int ei = 0; ei < ne && !why; ei++) {
        PElem *E = &el[ei];
        int isV = !strcmp(E->name, "vertex"), isF = !strcmp(E->name, "face");
        int ix = -1, iy = -1, iz = -1, iu = -1, iv = -1, ic[3] = {-1, -1, -1}, ivi = -1, itc = -1;
        for (int k = 0; k < E->np; k++) {
            const char *nm = E->p[k].name;
            int li = E->p[k].lt != 0;
            if (isV && !li) {
                if (!strcmp(nm, "x")) ix = k;
                else if (!strcmp(nm, "y")) iy = k;
                else if (!strcmp(nm, "z")) iz = k;
                else if (!strcmp(nm, "s") || !strcmp(nm, "u") || !strcmp(nm, "texture_u") || !strcmp(nm, "texture_s"))
                    iu = k;
                else if (!strcmp(nm, "t") || !strcmp(nm, "v") || !strcmp(nm, "texture_v") || !strcmp(nm, "texture_t"))
                    iv = k;
                else if (!strcmp(nm, "red") || !strcmp(nm, "diffuse_red")) ic[0] = k;
                else if (!strcmp(nm, "green") || !strcmp(nm, "diffuse_green")) ic[1] = k;
                else if (!strcmp(nm, "blue") || !strcmp(nm, "diffuse_blue")) ic[2] = k;
            }
            if (isF && li) {
                if (!strcmp(nm, "vertex_indices") || !strcmp(nm, "vertex_index")) ivi = k;
                else if (!strcmp(nm, "texcoord")) itc = k;
            }
        }
        int col = ic[0] >= 0 && ic[1] >= 0 && ic[2] >= 0;
        if (isF && itc >= 0 && cfi && !ft) ft = jb_calloc(sizeof(float) * 2 * cfi);
        if (isV) {
            if (ix < 0 || iy < 0 || iz < 0) {
                why = "vertex 에 x · y · z 가 없습니다";
                break;
            }
            if (m->nv || E->cnt > M3_MAXV) {
                why = "vertex 요소가 둘이거나 너무 큽니다";
                break;
            }
            hasUV = iu >= 0 && iv >= 0;
            if (hasUV) vuv = jb_alloc(sizeof(double) * 2 * (E->cnt + 1));
        }
        for (long i = 0; i < E->cnt && !why; i++) {
            double val[32] = {0};
            int ntc = 0;
            for (int k = 0; k < E->np && !why; k++) {
                PProp *p = &E->p[k];
                if (!p->lt) {
                    if (!plyRd(&r, p->t, &val[k])) why = "내용이 머리와 맞지 않거나 잘렸습니다";
                    continue;
                }
                double cn;
                if (!plyRd(&r, p->lt, &cn) || cn < 0 || cn > 1024 || cn != floor(cn)) {
                    why = "목록의 개수가 올바르지 않습니다 (0 ~ 1024)";
                    break;
                }
                int c = (int)cn;
                val[k] = c;
                if (isF && k == ivi) {
                    if (nfi + c > cfi) {
                        cfi = (nfi + c) * 2 + 64;
                        if (cfi > (long)M3_MAXT * 2) {
                            why = "면이 너무 많습니다";
                            break;
                        }
                        fi = jb_realloc(fi, sizeof(int) * cfi);
                        if (itc >= 0 || ft) ft = jb_realloc(ft, sizeof(float) * 2 * cfi);
                    }
                    for (int q = 0; q < c && !why; q++) {
                        double x;
                        if (!plyRd(&r, p->t, &x) || x < 0 || x != floor(x) || x >= M3_MAXV)
                            why = "면의 꼭짓점 번호가 올바르지 않습니다";
                        else fi[nfi + q] = (int)x;
                    }
                } else
                    for (int q = 0; q < c && !why; q++) {
                        double x;
                        if (!plyRd(&r, p->t, &x)) why = "내용이 머리와 맞지 않거나 잘렸습니다";
                        else if (isF && k == itc && q < 2048) {
                            tcb[q] = (float)x;
                            ntc = q + 1;
                        }
                    }
            }
            if (why) break;
            if (isV) {
                mbV(&b, val[ix], val[iy], val[iz]);
                if (hasUV) {
                    vuv[i][0] = val[iu];
                    vuv[i][1] = 1 - val[iv];
                }
                if (col) {
                    for (int z = 0; z < 3; z++) cs[z] += E->p[ic[z]].t >= PY_F32 ? val[ic[z]] : val[ic[z]] / 255.0;
                    nCol++;
                }
            } else if (isF && ivi >= 0) {
                int c = (int)val[ivi];
                if (nf == cf) {
                    cf = cf ? cf * 2 : 256;
                    fn = jb_realloc(fn, sizeof(int) * cf);
                    fT = jb_realloc(fT, cf);
                }
                fn[nf] = c;
                fT[nf] = itc >= 0 && ntc == c * 2;
                if (fT[nf])
                    for (int q = 0; q < c; q++) {
                        ft[(nfi + q) * 2] = tcb[q * 2];
                        ft[(nfi + q) * 2 + 1] = 1 - tcb[q * 2 + 1];
                    }
                nfi += c;
                nf++;
            }
        }
    }
    long o = 0;
    for (long f = 0; f < nf && !why; o += fn[f], f++) {
        int c = fn[f];
        for (int k = 0; k < c; k++)
            if (fi[o + k] >= m->nv) {
                snprintf(err, en, "%s: 면 %ld 의 꼭짓점 번호 %d 이(가) 없습니다 (꼭짓점 %d 개)", path, f, fi[o + k],
                         m->nv);
                why = "";
                break;
            }
        for (int k = 1; k + 1 < c && !why; k++) {
            int q[3] = {0, k, k + 1}, v[3] = {fi[o], fi[o + k], fi[o + k + 1]};
            if (v[0] == v[1] || v[1] == v[2] || v[0] == v[2]) continue;
            float uv[6];
            int has = fT[f] || hasUV;
            for (int z = 0; z < 3 && has; z++) {
                if (fT[f]) {
                    uv[z * 2] = ft[(o + q[z]) * 2];
                    uv[z * 2 + 1] = ft[(o + q[z]) * 2 + 1];
                } else {
                    uv[z * 2] = (float)vuv[v[z]][0];
                    uv[z * 2 + 1] = (float)vuv[v[z]][1];
                }
            }
            mbTri(&b, P, v[0], v[1], v[2], has ? uv : NULL);
        }
        if (m->p[P].ntri > M3_MAXT) why = "삼각형이 너무 많습니다";
    }
    free(vuv);
    free(fi);
    free(ft);
    free(fn);
    free(fT);
    if (!why && (!m->nv || !m->p[P].ntri)) why = "면이 없습니다 (vertex · face 가 필요합니다)";
    if (why) {
        if (*why) snprintf(err, en, "%s: PLY %s", path, why);
        m3Free(m, &b);
        return NULL;
    }
    if (nCol) hex3(cs[0] / nCol, cs[1] / nCol, cs[2] / nCol, m->p[P].color);
    free(b.capt);
    return m;
}

/* 확장자로 고름 — obj · gltf · glb · stl · ply (jb_is_obj 와 같은 목록) */
Model3 *m3_load(const char *path, char *err, int en) {
    const char *x = strrchr(path, '.');
    char e[8] = "";
    if (x)
        for (int i = 0; i < 7 && x[1 + i]; i++) {
            e[i] = (char)tolower((unsigned char)x[1 + i]);
            e[i + 1] = 0;
        }
    {
        extern char *proj_lie(const char *);
        char *lie = proj_lie(path);
        if (lie) {
            snprintf(err, en, "%s", lie);
            free(lie);
            return NULL;
        }
    }
    if (!strcmp(e, "gltf") || !strcmp(e, "glb")) return m3_load_gltf(path, err, en);
    if (!strcmp(e, "stl")) return m3_load_stl(path, err, en);
    if (!strcmp(e, "ply")) return m3_load_ply(path, err, en);
    return m3_load_obj(path, err, en);
}
