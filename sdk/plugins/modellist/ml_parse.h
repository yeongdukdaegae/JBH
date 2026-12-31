/* ml_parse.h — 코드 → 모양
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 코드 → 노드 (복사한 줄 · 저장한 파일 · 손으로 쓴 setCube … 줄) */
/* t: 0 수 · 1 글 · 2 [수 3] · 3 [[…], …] (arr = 줄마다 8 칸 · 빈 칸 = -1e300) · 4 그 밖 */
typedef struct {
    int t;
    double v[3];
    char s[200];
    double *arr;
    int na;
} Arg;

static const char *skipWs(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

static const char *parseArg(const char *p, Arg *a) {
    p = skipWs(p);
    memset(a, 0, sizeof *a);
    if (*p == '"') {
        p++;
        int k = 0;
        while (*p && *p != '"') {
            if (k < 199) a->s[k++] = *p;
            p++;
        }
        a->s[k] = 0;
        if (*p == '"') p++;
        a->t = 1;
        return p;
    }
    if (*p == '[') {
        p = skipWs(p + 1);
        if (*p == '[') {
            a->t = 3;
            int cap = 0;
            while (*p == '[') {
                p++;
                if (a->na == cap) {
                    cap = cap ? cap * 2 : 32;
                    a->arr = realloc(a->arr, sizeof(double) * 8 * cap);
                }
                double *q = a->arr + a->na * 8;
                q[0] = q[1] = q[2] = 0;
                for (int z = 3; z < 8; z++) q[z] = -1e300;
                int k = 0;
                while (*p && *p != ']') {
                    p = skipWs(p);
                    char *e;
                    double d = strtod(p, &e);
                    if (e == p) {
                        p++;
                        continue;
                    }
                    if (k < 8) q[k++] = d;
                    p = skipWs(e);
                    if (*p == ',') p++;
                }
                if (*p == ']') p++;
                a->na++;
                p = skipWs(p);
                if (*p == ',') p = skipWs(p + 1);
            }
            if (*p == ']') p++;
            return p;
        }
        a->t = 2;
        int k = 0;
        while (*p && *p != ']') {
            p = skipWs(p);
            char *e;
            double d = strtod(p, &e);
            if (e == p) {
                p++;
                continue;
            }
            if (k < 3) a->v[k++] = d;
            p = skipWs(e);
            if (*p == ',') p++;
        }
        if (*p == ']') p++;
        return p;
    }
    char *e;
    a->v[0] = strtod(p, &e);
    if (e == p) {
        int k = 0;
        while (*p && *p != ',' && *p != ')') {
            if (k < 199 && *p != ' ') a->s[k++] = *p;
            p++;
        }
        a->s[k] = 0;
        a->t = 4;
        return p;
    }
    a->t = 0;
    return e;
}

static int callArgs(const char *p, Arg *A, int max) { /* p = '(' 다음 */
    int n = 0;
    for (;;) {
        p = skipWs(p);
        if (*p == ')' || !*p) break;
        if (n < max) p = parseArg(p, &A[n++]);
        else {
            Arg t;
            p = parseArg(p, &t);
            free(t.arr);
        }
        p = skipWs(p);
        if (*p == ',') p++;
        else if (*p != ')') {
            if (!*p) break;
            p++;
        }
    }
    return n;
}

static Node *nodeFor(const char *id, const char *kind) {
    int i = findN(id);
    Node *n = i >= 0 ? &ND[i] : addNode();
    if (i < 0) snprintf(n->id, sizeof n->id, "%s", id);
    snprintf(n->kind, sizeof n->kind, "%s", kind);
    return n;
}

static void parentsFirst(void) { /* 묶음 차례: 부모가 자식보다 앞 (트리 · 내보내기) */
    for (int pass = 0; pass < NN * NN + 1; pass++) {
        int moved = 0;
        /* 부모 g 를 i 자리로 */
        for (int i = 0; i < NN; i++)
            if (ND[i].par > i) {
                int g = ND[i].par;
                Node t = ND[g];
                memmove(&ND[i + 1], &ND[i], sizeof(Node) * (g - i));
                ND[i] = t;
                for (int k = 0; k < NN; k++) {
                    int p = ND[k].par;
                    if (p == g) ND[k].par = i;
                    else if (p >= i && p < g) ND[k].par = p + 1;
                }
                moved = 1;
                break;
            }
        if (!moved) break;
    }
}

#include "fnexpand.h" /* 같은 파일의 func 을 펼쳐 읽음 */
static void kefParse(const char *src);

static int parseCode(const char *src) {
    int got = 0;
    char *fx = fnExpand(src);
    if (fx) src = fx;
    static char imp[64][2][200];
    int nimp = 0; /* importFile 이름 → 경로 */
    static const char *names[] = {".setCube(", ".setSphere(", ".setPlane(", ".setMesh(", ".setModel(", ".setRotation(",
                                  ".setObjColor(", ".setBox(", ".setBall(", ".setCenter(", ".setMassCenter(",
                                  ".groupizeObj(", ".importFile(", ".setObjTexture(", ".setObject(", ".setObjCyl(",
                                  ".setObjPlg(", ".rotateObj(", ".setCollider(", ".setColider(", ".setObjScale(",
                                  /* 21 ~ 26 = 부드러운 모델링 */
                                  ".setShape(", ".setLathe(", ".setBlob(", ".setSurface(", ".setSmooth(",
                                  ".setFaceCurve(", ".setObjLayer("}; /* 27 = 2D 레이어 */
    for (const char *ln = src; ln && *ln;) {
        const char *e = strchr(ln, '\n');
        size_t L = e ? (size_t)(e - ln + 1) : strlen(ln);
        char *b = malloc(L + 1);
        memcpy(b, ln, L);
        b[L] = 0;
        ln = e ? e + 1 : NULL;
        {
            int inq = 0;
            for (char *q = b; *q; q++) {
                if (*q == '"') inq = !inq;
                else if (!inq && q[0] == '/' && q[1] == '/') {
                    *q = 0;
                    break;
                }
            }
        }
        for (int w = 0; w < 28; w++) {
            char *q = strstr(b, names[w]);
            if (!q) continue;
            /* 모드에 맞는 줄만 */
            if (DIM2 ? (w <= 5 || w == 7 || w == 8 || w == 11 || (w >= 21 && w != 27))
                     : ((w >= 14 && w < 21) || w == 27))
                continue;
            Arg A[64];
            int n = callArgs(q + strlen(names[w]), A, 64); /* groupizeObj 는 부분 64 개까지 (엔진과 같음) */
            if (w == 14 && n >= 3 && A[0].t == 2 && A[1].t == 1) {
                Node *d = nodeFor(A[1].s, "rect");
                d->p[0] = A[0].v[0];
                d->p[1] = A[0].v[1];
                d->p[2] = 0;
                if (A[2].t == 2) {
                    d->s[0] = A[2].v[0];
                    d->s[1] = A[2].v[1];
                    d->s[2] = 1;
                }
                if (n > 3 && A[3].t == 1 && A[3].s[0] == '#') snprintf(d->color, 8, "%s", A[3].s);
                got++;
            } else if (w == 15 && n >= 3 && A[0].t == 2 && A[1].t == 1) {
                Node *d = nodeFor(A[1].s, "circle");
                d->p[0] = A[0].v[0];
                d->p[1] = A[0].v[1];
                d->p[2] = 0;
                d->s[0] = d->s[1] = 2 * A[2].v[0];
                d->s[2] = 1;
                if (n > 3 && A[3].t == 1 && A[3].s[0] == '#') snprintf(d->color, 8, "%s", A[3].s);
                got++;
            } else if (w == 16 && n >= 5) {
                int np = 0;
                double P[4][2];
                int ii = -1;
                for (int k = 0; k < n; k++) {
                    if (A[k].t == 2 && np < 4 && ii < 0) {
                        P[np][0] = A[k].v[0];
                        P[np][1] = A[k].v[1];
                        np++;
                    } else if (A[k].t == 1 && ii < 0) ii = k;
                }
                if (np >= 3 && ii >= 0) {
                    Node *d = nodeFor(A[ii].s, "plg");
                    double lo[2] = {1e300, 1e300}, hi[2] = {-1e300, -1e300};
                    for (int k = 0; k < np; k++)
                        for (int c = 0; c < 2; c++) {
                            lo[c] = fmin(lo[c], P[k][c]);
                            hi[c] = fmax(hi[c], P[k][c]);
                        }
                    for (int c = 0; c < 2; c++) {
                        d->p[c] = (lo[c] + hi[c]) / 2;
                        d->s[c] = hi[c] - lo[c] > 1e-9 ? hi[c] - lo[c] : 1;
                    }
                    d->p[2] = 0;
                    d->s[2] = 1;
                    d->nv = np;
                    d->sides = np;
                    for (int k = 0; k < np; k++) {
                        d->v[k][0] = (float)((P[k][0] - d->p[0]) / d->s[0]);
                        d->v[k][1] = (float)((P[k][1] - d->p[1]) / d->s[1]);
                        d->v[k][2] = 0;
                    }
                    if (n > ii + 1 && A[ii + 1].t == 1 && A[ii + 1].s[0] == '#')
                        snprintf(d->color, 8, "%s", A[ii + 1].s);
                    got++;
                }
            } else if (w == 17 && n >= 2 && A[0].t == 1 && A[1].t == 0) {
                int i = findN(A[0].s);
                if (i >= 0) ND[i].r[2] += A[1].v[0];
            } else if ((w == 18 || w == 19) && n >= 3 && A[0].t == 2 && A[2].t == 1) {
                int i = findN(A[2].s);
                Node *d = i >= 0 ? &ND[i] : NULL;
                if (!d) {
                    d = nodeFor(A[2].s, "rect");
                    d->p[0] = A[0].v[0];
                    d->p[1] = A[0].v[1];
                    if (A[1].t == 2) {
                        d->s[0] = A[1].v[0];
                        d->s[1] = A[1].v[1];
                    }
                    snprintf(d->color, 8, "#808080");
                    got++;
                }
                d->body = 1;
                d->rest = n > 3 && A[3].t == 0 ? A[3].v[0] : 0;
                d->nograv = !(n > 4 && A[4].t == 4 && !strcmp(A[4].s, "true"));
                d->bo[0] = A[0].v[0] - d->p[0];
                d->bo[1] = A[0].v[1] - d->p[1];
                d->bo[2] = 0;
                if (A[1].t == 2) {
                    d->bs[0] = A[1].v[0];
                    d->bs[1] = A[1].v[1];
                    d->bs[2] = 1;
                }
            } else if (w == 21 && n >= 4 && A[0].t == 2 && A[2].t == 1 && A[3].t == 1 && shkIndex(A[3].s) >= 0) {
                Node *d = nodeFor(A[2].s, "shape");
                snprintf(d->shp, sizeof d->shp, "%s", A[3].s);
                memcpy(d->p, A[0].v, sizeof d->p);
                if (A[1].t == 2) memcpy(d->s, A[1].v, sizeof d->s);
                d->npr = 0;
                if (n > 4 && A[4].t == 0) {
                    d->prm[0] = A[4].v[0];
                    d->npr = 1;
                } else if (n > 4 && A[4].t == 2) {
                    for (int k = 0; k < 3; k++) d->prm[k] = A[4].v[k];
                    d->npr = 3;
                    while (d->npr > 1 && d->prm[d->npr - 1] == 0) d->npr--;
                }
                if (n > 5 && A[5].t == 1 && A[5].s[0] == '#') snprintf(d->color, 8, "%s", A[5].s);
                got++;
            } else if ((w == 22 || w == 23) && n >= 5 && A[0].t == 2 && A[2].t == 1 && A[3].t == 3 && A[3].na > 0) {
                Node *d = nodeFor(A[2].s, w == 23 ? "blob" : "lathe");
                memcpy(d->p, A[0].v, sizeof d->p);
                if (A[1].t == 2) memcpy(d->s, A[1].v, sizeof d->s);
                d->nbl = A[3].na < 32 ? A[3].na : 32;
                for (int k = 0; k < d->nbl; k++)
                    for (int c = 0; c < 4; c++) {
                        double x = A[3].arr[k * 8 + c];
                        d->bl[k][c] = (float)(x > -1e299 ? x : 0);
                    }
                d->res = A[4].t == 0 ? (int)A[4].v[0] : w == 23 ? 32 : 24;
                if (n > 5 && A[5].t == 1 && A[5].s[0] == '#') snprintf(d->color, 8, "%s", A[5].s);
                got++;
            } else if (w == 24 && n >= 5 && A[0].t == 2 && A[2].t == 1 && A[3].t == 3 && A[4].t == 3) {
                Node *d = nodeFor(A[2].s, "surface");
                memcpy(d->p, A[0].v, sizeof d->p);
                if (A[1].t == 2) memcpy(d->s, A[1].v, sizeof d->s);
                d->nv = A[3].na < MV ? A[3].na : MV;
                for (int k = 0; k < d->nv; k++)
                    for (int c = 0; c < 3; c++) d->v[k][c] = (float)A[3].arr[k * 8 + c];
                d->nf = 0;
                for (int k = 0; k < A[4].na && d->nf < MF; k++) {
                    double *f = A[4].arr + k * 8;
                    int m = 0, ok = 1;
                    while (m < 8 && f[m] > -1e299) m++;
                    if (m < 3) continue;
                    for (int c = 0; c < 8; c++) {
                        int ix = c < m ? (int)f[c] - 1 : -1;
                        if (c < m && (ix < 0 || ix >= d->nv)) ok = 0;
                        d->f[d->nf][c] = (short)ix;
                    }
                    if (ok) d->fk[d->nf++] = (unsigned char)m;
                }
                d->sides = 0;
                if (n > 5 && A[5].t == 1 && A[5].s[0] == '#') snprintf(d->color, 8, "%s", A[5].s);
                got++;
            } else if (w == 26 && n >= 4 && A[0].t == 1 && A[1].t == 0 && A[2].t == 0 && A[3].t == 0) {
                int i = findN(A[0].s);
                if (i >= 0 && ND[i].ncv < 8) {
                    float *c = ND[i].cv[ND[i].ncv++];
                    c[0] = (float)A[1].v[0];
                    c[1] = (float)A[2].v[0];
                    c[2] = (float)A[3].v[0];
                }
            } else if (w == 25 && n >= 2 && A[0].t == 1 && A[1].t == 0) {
                int i = findN(A[0].s);
                if (i >= 0) {
                    int lv = (int)A[1].v[0];
                    ND[i].smo = lv < -1 ? 1 : lv > 4 ? 6 : lv + 2;
                }
            } else if (w == 27 && n >= 2 && A[0].t == 1 && A[1].t == 0) {
                int i = findN(A[0].s);
                if (i >= 0) ND[i].layer = (int)A[1].v[0];
            } else if (w == 20 && n >= 2 && A[0].t == 1 && A[1].t == 2) {
                int i = findN(A[0].s);
                if (i >= 0) {
                    ND[i].s[0] = A[1].v[0];
                    ND[i].s[1] = A[1].v[1];
                }
            }
            if (w <= 4 && n >= 3 && A[0].t == 2 && A[2].t == 1) {
                static const char *K[] = {"cube", "sphere", "plane", "mesh"};
                char kd[48];
                if (w == 4) snprintf(kd, sizeof kd, "model:%s", n >= 4 && A[3].t == 1 ? A[3].s : "?");
                else snprintf(kd, sizeof kd, "%s", K[w]);
                Node *d = nodeFor(A[2].s, kd);
                memcpy(d->p, A[0].v, sizeof d->p);
                if (A[1].t == 2) memcpy(d->s, A[1].v, sizeof d->s);
                if (w == 2) d->s[1] = 1;
                int ci = w == 3 ? 5 : 3;
                if (w != 4 && n > ci && A[ci].t == 1 && A[ci].s[0] == '#')
                    snprintf(d->color, sizeof d->color, "%s", A[ci].s);
                if (w == 3 && n >= 5 && A[3].t == 3 && A[4].t == 3) {
                    d->nv = A[3].na < MV ? A[3].na : MV;
                    for (int k = 0; k < d->nv; k++)
                        for (int c = 0; c < 3; c++) d->v[k][c] = (float)A[3].arr[k * 8 + c];
                    d->nf = 0;
                    for (int k = 0; k < A[4].na && d->nf < MF; k++) {
                        double *f = A[4].arr + k * 8;
                        short *o = d->f[d->nf];
                        int ok = 1;
                        for (int c = 0; c < 3; c++) {
                            int ix = (int)f[c] - 1;
                            if (ix < 0 || ix >= d->nv) ok = 0;
                            o[c] = (short)ix;
                        }
                        int i4 = f[3] > -1e299 ? (int)f[3] - 1 : -1;
                        o[3] = i4 >= 0 && i4 < d->nv ? (short)i4 : -1;
                        if (ok) d->nf++;
                    }
                    d->sides = 0;
                }
                got++;
            } else if (w == 5 && n >= 2 && A[0].t == 1 && A[1].t == 2) {
                int i = findN(A[0].s);
                if (i >= 0) memcpy(ND[i].r, A[1].v, sizeof ND[i].r);
            } else if (w == 6 && n >= 2 && A[0].t == 1 && A[1].t == 1) {
                char id[64];
                snprintf(id, sizeof id, "%s", A[0].s);
                char *us = strrchr(id, '_');
                int i = findN(id), f = 0;
                if (i < 0 && us) {
                    f = atoi(us + 1);
                    *us = 0;
                    i = findN(id);
                }
                if (i >= 0) {
                    if (f >= 1 && f <= 6) snprintf(ND[i].fcol[f - 1], 8, "%s", A[1].s);
                    else {
                        snprintf(ND[i].color, 8, "%s", A[1].s);
                        memset(ND[i].fcol, 0, sizeof ND[i].fcol);
                    }
                }
            } else if ((w == 7 || w == 8) && n >= 3 && A[0].t == 2 && A[2].t == 1) {
                int i = findN(A[2].s);
                Node *d = i >= 0 ? &ND[i] : NULL;
                if (!d) {
                    d = nodeFor(A[2].s, w == 8 ? "sphere" : "cube");
                    memcpy(d->p, A[0].v, sizeof d->p);
                    if (w == 7 && A[1].t == 2) memcpy(d->s, A[1].v, sizeof d->s);
                    else d->s[0] = d->s[1] = d->s[2] = 2 * A[1].v[0];
                    snprintf(d->color, 8, "#d0d0d0");
                    got++;
                }
                d->body = w == 7 ? 1 : 2;
                d->rest = n > 3 && A[3].t == 0 ? A[3].v[0] : 0.3;
                d->nograv = n > 4 && A[4].t == 4 && !strcmp(A[4].s, "false");
                for (int c = 0; c < 3; c++) d->bo[c] = A[0].v[c] - d->p[c];
                if (w == 7 && A[1].t == 2) memcpy(d->bs, A[1].v, sizeof d->bs);
                else d->brad = A[1].v[0];
            } else if ((w == 9 || w == 10) && n >= 2 && A[0].t == 1 && A[1].t == 2) {
                int i = findN(A[0].s);
                if (i >= 0) memcpy(ND[i].cm, A[1].v, sizeof ND[i].cm);
            } else if (w == 11 && n >= 2) {
                char *cl = strchr(q, ')');
                char *as = cl ? strstr(cl, "as") : NULL;
                char gid[64] = "";
                if (as) {
                    char *o = strchr(as, '"');
                    if (o) {
                        o++;
                        int k = 0;
                        while (*o && *o != '"' && k < 63) gid[k++] = *o++;
                        gid[k] = 0;
                    }
                }
                if (gid[0]) {
                    int g = findN(gid);
                    if (g < 0) {
                        Node *d = addNode();
                        snprintf(d->id, sizeof d->id, "%s", gid);
                        snprintf(d->kind, sizeof d->kind, "group");
                        g = NN - 1;
                        got++;
                    }
                    for (int k = 0; k < n; k++)
                        if (A[k].t == 1) {
                            int i = findN(A[k].s);
                            if (i >= 0 && i != g) ND[i].par = g;
                        }
                }
            } else if (w == 12 && n >= 1 && A[0].t == 1) {
                char *cl = strchr(q, ')');
                char *as = cl ? strstr(cl, "as") : NULL;
                char *o = as ? strchr(as, '"') : NULL;
                if (o && nimp < 64) {
                    o++;
                    int k = 0;
                    while (*o && *o != '"' && k < 199) imp[nimp][0][k++] = *o++;
                    imp[nimp][0][k] = 0;
                    snprintf(imp[nimp][1], 200, "%s", A[0].s);
                    nimp++;
                }
            } else if (w == 13 && n >= 2 && A[0].t == 1 && A[1].t == 1) {
                char id[64];
                snprintf(id, sizeof id, "%s", A[0].s);
                int f = 1, i = findN(id);
                if (i < 0 || !is2k(ND[i].kind)) {
                    char *us = strrchr(id, '_');
                    if (us) {
                        f = atoi(us + 1);
                        *us = 0;
                    }
                    i = findN(id);
                }
                if (i >= 0 && f >= 1 && f <= 6) {
                    const char *path = A[1].s;
                    for (int k = 0; k < nimp; k++)
                        if (!strcmp(imp[k][0], A[1].s)) path = imp[k][1];
                    snprintf(ND[i].tex[f - 1], 200, "%s", path);
                }
            }
            for (int k = 0; k < n; k++) free(A[k].arr);
            break;
        }
        free(b);
    }
    parentsFirst();
    groupsCm();
    kefParse(src);
    free(fx);
    return got;
}
