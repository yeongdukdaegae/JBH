/* ml_emit.h — 모양 → 코드
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 코드 ↔ 노드 ================= */
/* Use <lib> call <별칭>; (지금 탭) */
static void aliasOf(const wchar_t *txt, const wchar_t *lib, const char *def, char *o, int on) {
    snprintf(o, on, "%s", def);
    if (!txt) return;
    for (const wchar_t *q = txt; (q = wcsstr(q, lib)); q++) {
        const wchar_t *b = q;
        while (b > txt && (b[-1] == L' ' || b[-1] == L'\t')) b--;
        if (b - 3 < txt || _wcsnicmp(b - 3, L"use", 3)) continue;
        const wchar_t *c = wcsstr(q, L"call");
        const wchar_t *nl = wcschr(q, L'\n');
        if (!c || (nl && c > nl)) continue;
        c += 4;
        while (*c == L' ') c++;
        int k = 0;
        while (k < on - 1 && (iswalnum(*c) || *c == L'_')) o[k++] = (char)*c++;
        o[k] = 0;
        if (!k) snprintf(o, on, "%s", def);
        return;
    }
}

typedef struct {
    char *s;
    size_t n, cap;
} Buf;

static void bput(Buf *b, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char t[4096];
    int k = vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    if (k < 0) return;
    if (k >= (int)sizeof t) k = sizeof t - 1;
    if (b->n + k + 1 > b->cap) {
        b->cap = (b->n + k + 1) * 2;
        b->s = realloc(b->s, b->cap);
    }
    memcpy(b->s + b->n, t, k);
    b->n += k;
    b->s[b->n] = 0;
}

static const char *g3(const double *v, char *o) {
    snprintf(o, 96, "[%g, %g, %g]", fabs(v[0]) < 1e-9 ? 0 : v[0], fabs(v[1]) < 1e-9 ? 0 : v[1],
             fabs(v[2]) < 1e-9 ? 0 : v[2]);
    return o;
}

static int imgSize(const wchar_t *path, int *w,
                   int *h) { /* png · jpg · gif · bmp 의 크기 (텍스쳐 칸 [0, 0] ~ [w, h]) */
    FILE *f = _wfopen(path, L"rb");
    if (!f) return 0;
    unsigned char b[64];
    size_t n = fread(b, 1, sizeof b, f);
    int ok = 0;
    *w = *h = 0;
    if (n >= 24 && !memcmp(b, "\x89PNG", 4)) {
        *w = b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19];
        *h = b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23];
        ok = 1;
    } else if (n >= 10 && !memcmp(b, "GIF", 3)) {
        *w = b[6] | b[7] << 8;
        *h = b[8] | b[9] << 8;
        ok = 1;
    } else if (n >= 26 && b[0] == 'B' && b[1] == 'M') {
        *w = b[18] | b[19] << 8 | b[20] << 16 | b[21] << 24;
        int hh = b[22] | b[23] << 8 | b[24] << 16 | b[25] << 24;
        *h = hh < 0 ? -hh : hh;
        ok = 1;
    } else if (n >= 4 && b[0] == 0xFF && b[1] == 0xD8) {
        fseek(f, 2, SEEK_SET);
        for (;;) {
            int c = fgetc(f);
            if (c != 0xFF) break;
            int m = fgetc(f);
            while (m == 0xFF) m = fgetc(f);
            if (m < 0) break;
            int hi = fgetc(f), lo = fgetc(f);
            int L = hi << 8 | lo;
            if (L < 2) break;
            if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
                fgetc(f);
                int a = fgetc(f), bb = fgetc(f), c2 = fgetc(f), d = fgetc(f);
                *h = a << 8 | bb;
                *w = c2 << 8 | d;
                ok = 1;
                break;
            }
            fseek(f, L - 2, SEEK_CUR);
        }
    }
    fclose(f);
    return ok && *w > 0 && *h > 0;
}

static void texName(const char *path, char *o, int on) { /* 파일 이름 (확장자 빼고) → importFile 이름 */
    const char *b = path;
    for (const char *q = path; *q; q++)
        if (*q == '/' || *q == '\\') b = q + 1;
    int k = 0;
    for (const char *q = b; *q && *q != '.' && k < on - 1; q++)
        o[k++] = isalnum((unsigned char)*q) || (unsigned char)*q >= 0x80 ? *q : '_';
    o[k] = 0;
    if (!k) snprintf(o, on, "tex");
}

static void emitPart(Buf *b, int i, const char *oj, const char *jk, const char *mg, int grouped) {
    Node *n = &ND[i];
    char a[96], c[96];
    const char *col = n->color[0] ? n->color : "#d0d0d0";
    if (!strcmp(n->kind, "cube"))
        bput(b, "%s.setCube(%s, %s, \"%s\", \"%s\");\r\n", oj, g3(n->p, a), g3(n->s, c), n->id, col);
    else if (!strcmp(n->kind, "sphere"))
        bput(b, "%s.setSphere(%s, %s, \"%s\", \"%s\");\r\n", oj, g3(n->p, a), g3(n->s, c), n->id, col);
    else if (!strcmp(n->kind, "plane")) {
        double s2[3] = {n->s[0], 0, n->s[2]};
        bput(b, "%s.setPlane(%s, %s, \"%s\", \"%s\");\r\n", oj, g3(n->p, a), g3(s2, c), n->id, col);
    } else if (!strcmp(n->kind, "mesh") && n->nv) {
        bput(b, "%s.setMesh(%s, %s, \"%s\", [", oj, g3(n->p, a), g3(n->s, c), n->id);
        for (int k = 0; k < n->nv; k++) bput(b, "%s[%g, %g, %g]", k ? ", " : "", n->v[k][0], n->v[k][1], n->v[k][2]);
        bput(b, "], [");
        for (int k = 0; k < n->nf; k++) {
            bput(b, "%s[%d, %d, %d", k ? ", " : "", n->f[k][0] + 1, n->f[k][1] + 1, n->f[k][2] + 1);
            if (n->f[k][3] >= 0) bput(b, ", %d", n->f[k][3] + 1);
            bput(b, "]");
        }
        bput(b, "], \"%s\");\r\n", col);
    } else if (!strncmp(n->kind, "model:", 6))
        bput(b, "%s.setModel(%s, %s, \"%s\", \"%s\");\r\n", oj, g3(n->p, a), g3(n->s, c), n->id, n->kind + 6);
    else if (!strcmp(n->kind, "shape")) {
        int k = shkIndex(n->shp);
        char pv[160];
        if (n->npr <= 0) snprintf(pv, sizeof pv, "%g", k >= 0 ? SHD[k] : 0);
        else if (n->npr == 1) snprintf(pv, sizeof pv, "%g", n->prm[0]);
        else {
            int L = snprintf(pv, sizeof pv, "[");
            for (int q = 0; q < n->npr && q < 4; q++)
                L += snprintf(pv + L, sizeof pv - L, "%s%g", q ? ", " : "", n->prm[q]);
            snprintf(pv + L, sizeof pv - L, "]");
        }
        bput(b, "%s.setShape(%s, %s, \"%s\", \"%s\", %s, \"%s\");\r\n", oj, g3(n->p, a), g3(n->s, c), n->id, n->shp, pv,
             col);
    } else if (hasPts(n) && n->nbl) {
        int bl = !strcmp(n->kind, "blob");
        bput(b, "%s.%s(%s, %s, \"%s\", [", oj, bl ? "setBlob" : "setLathe", g3(n->p, a), g3(n->s, c), n->id);
        for (int k = 0; k < n->nbl; k++) {
            if (bl) bput(b, "%s[%g, %g, %g, %g]", k ? ", " : "", n->bl[k][0], n->bl[k][1], n->bl[k][2], n->bl[k][3]);
            else bput(b, "%s[%g, %g]", k ? ", " : "", n->bl[k][0], n->bl[k][1]);
        }
        bput(b, "], %d, \"%s\");\r\n", n->res, col);
    } else if (!strcmp(n->kind, "surface") && n->nv && n->nf) {
        bput(b, "%s.setSurface(%s, %s, \"%s\", [", oj, g3(n->p, a), g3(n->s, c), n->id);
        for (int k = 0; k < n->nv; k++) bput(b, "%s[%g, %g, %g]", k ? ", " : "", n->v[k][0], n->v[k][1], n->v[k][2]);
        bput(b, "], [");
        for (int k = 0; k < n->nf; k++) {
            int m = n->fk[k] ? n->fk[k] : n->f[k][3] >= 0 ? 4 : 3;
            bput(b, "%s[", k ? ", " : "");
            for (int q = 0; q < m; q++) bput(b, "%s%d", q ? ", " : "", n->f[k][q] + 1);
            bput(b, "]");
        }
        bput(b, "], \"%s\");\r\n", col);
    } else return;
    if (fabs(n->r[0]) + fabs(n->r[1]) + fabs(n->r[2]) > 1e-9)
        bput(b, "%s.setRotation(\"%s\", %s);\r\n", oj, n->id, g3(n->r, a));
    /* 면 곡선 */
    for (int k = 0; k < n->ncv; k++)
        bput(b, "%s.setFaceCurve(\"%s\", %d, %g, %d);\r\n", oj, n->id, (int)n->cv[k][0], n->cv[k][1], (int)n->cv[k][2]);
    if (n->smo) bput(b, "%s.setSmooth(\"%s\", %d);\r\n", oj, n->id, n->smo - 2); /* 다듬기 */
    int nfc = !strcmp(n->kind, "cube") ? 6 : 1;
    for (int k = 0; k < nfc; k++) {
        if (n->fcol[k][0] && _stricmp(n->fcol[k], col))
            bput(b, "%s.setObjColor(\"%s_%d\", \"%s\");\r\n", oj, n->id, k + 1, n->fcol[k]);
        if (n->tex[k][0]) {
            char nm[64];
            texName(n->tex[k], nm, sizeof nm);
            int w = 0, h = 0;
            wchar_t wp[400], full[600];
            MultiByteToWideChar(CP_UTF8, 0, n->tex[k], -1, wp, 400);
            wp[399] = 0;
            const wchar_t *pj = H->project ? H->project() : L"";
            if (wp[0] && wp[1] != L':' && wp[0] != L'\\' && pj && pj[0]) _snwprintf(full, 600, L"%ls/%ls", pj, wp);
            else wcscpy(full, wp);
            full[599] = 0;
            if (!imgSize(full, &w, &h)) {
                w = 64;
                h = 64;
            }
            bput(
                b,
                "%s.importFile(\"%s\") save as (\"%s\");\r\n%s.setObjTexture(\"%s_%d\", \"%s\", [0, 0], [%d, %d]);\r\n",
                mg, n->tex[k], nm, mg, n->id, k + 1, nm, w, h);
        }
    }
    int body = n->body;
    if (!body && grouped) body = !strcmp(n->kind, "sphere") ? 2 : 1; /* 묶을 부분은 몸이 있어야 함 → 모양대로 */
    if (body == 1) {
        double c0[3], bs[3];
        for (int k = 0; k < 3; k++) {
            c0[k] = n->p[k] + n->bo[k];
            bs[k] = n->body ? n->bs[k] : fabs(n->s[k]);
        }
        if (!strcmp(n->kind, "plane") && !n->body) bs[1] = 0.05;
        bput(b, "%s.setBox(%s, %s, \"%s\", %g, %s);\r\n", jk, g3(c0, a), g3(bs, c), n->id, n->body ? n->rest : 0.3,
             n->nograv ? "false" : "true");
    } else if (body == 2) {
        double c0[3], r = n->body ? n->brad : fmax(fabs(n->s[0]), fmax(fabs(n->s[1]), fabs(n->s[2]))) / 2;
        for (int k = 0; k < 3; k++) c0[k] = n->p[k] + n->bo[k];
        bput(b, "%s.setBall(%s, %g, \"%s\", %g, %s);\r\n", jk, g3(c0, a), r, n->id, n->body ? n->rest : 0.3,
             n->nograv ? "false" : "true");
    }
    if (body && fabs(n->cm[0]) + fabs(n->cm[1]) + fabs(n->cm[2]) > 1e-9)
        bput(b, "%s.setCenter(\"%s\", %s);\r\n", jk, n->id, g3(n->cm, a));
}

static void emitGroup(Buf *b, int g, const char *jk) { /* 하위 묶음 먼저 */
    for (int i = 0; i < NN; i++)
        if (ND[i].par == g && isGroup(i)) emitGroup(b, i, jk);
    int k = 0;
    for (int i = 0; i < NN; i++)
        if (ND[i].par == g) k++;
    if (k < 2) return;
    bput(b, "%s.groupizeObj(", jk);
    k = 0;
    for (int i = 0; i < NN; i++)
        if (ND[i].par == g) bput(b, "%s\"%s\"", k++ ? ", " : "", ND[i].id);
    bput(b, ") as (\"%s\");\r\n", ND[g].id);
}

static void plgPts(const Node *n, double (*o)[2]) {
    for (int k = 0; k < n->nv && k < 4; k++) {
        o[k][0] = n->p[0] + n->v[k][0] * n->s[0];
        o[k][1] = n->p[1] + n->v[k][1] * n->s[1];
    }
}

static const char *g2(const double *v, char *o) {
    snprintf(o, 96, "[%g, %g]", fabs(v[0]) < 1e-9 ? 0 : v[0], fabs(v[1]) < 1e-9 ? 0 : v[1]);
    return o;
}

/* 2D: 모양 → 콜라이더 · 무게 중심 → 돌림 (rotateObj 가 콜라이더도 같이 돌림) */
static void emitPart2(Buf *b, int i, const char *ds, const char *cl, const char *mg) {
    Node *n = &ND[i];
    char a[96], c[96];
    const char *col = n->color[0] ? n->color : "#d0d0d0";
    if (!strcmp(n->kind, "rect"))
        bput(b, "%s.setObject(%s, \"%s\", %s, \"%s\");\r\n", ds, g2(n->p, a), n->id, g2(n->s, c), col);
    else if (!strcmp(n->kind, "circle")) {
        bput(b, "%s.setObjCyl(%s, \"%s\", %g, \"%s\");\r\n", ds, g2(n->p, a), n->id, fabs(n->s[0]) / 2, col);
        if (fabs(fabs(n->s[0]) - fabs(n->s[1])) > 1e-9)
            bput(b, "%s.setObjScale(\"%s\", %s);\r\n", ds, n->id, g2(n->s, c));
    } else if (!strcmp(n->kind, "plg") && n->nv >= 3) {
        double P[4][2];
        plgPts(n, P);
        bput(b, "%s.setObjPlg(", ds);
        for (int k = 0; k < n->nv && k < 4; k++) bput(b, "%s, ", g2(P[k], a));
        bput(b, "\"%s\", \"%s\");\r\n", n->id, col);
    } else return;
    if (n->tex[0][0]) {
        char nm[64];
        texName(n->tex[0], nm, sizeof nm);
        int w = 0, h = 0;
        wchar_t wp[400], full[600];
        MultiByteToWideChar(CP_UTF8, 0, n->tex[0], -1, wp, 400);
        wp[399] = 0;
        const wchar_t *pj = H->project ? H->project() : L"";
        if (wp[0] && wp[1] != L':' && wp[0] != L'\\' && pj && pj[0]) _snwprintf(full, 600, L"%ls/%ls", pj, wp);
        else wcscpy(full, wp);
        full[599] = 0;
        if (!imgSize(full, &w, &h)) {
            w = 64;
            h = 64;
        }
        bput(b, "%s.importFile(\"%s\") save as (\"%s\");\r\n%s.setObjTexture(\"%s\", \"%s\", [0, 0], [%d, %d]);\r\n",
             mg, n->tex[0], nm, mg, n->id, nm, w, h);
    }
    if (n->body == 1) {
        double c0[2] = {n->p[0] + n->bo[0], n->p[1] + n->bo[1]};
        bput(b, "%s.setCollider(%s, %s, \"%s\", %g, %s);\r\n", cl, g2(c0, a), g2(n->bs, c), n->id, n->rest,
             n->nograv ? "false" : "true");
        if (fabs(n->cm[0]) + fabs(n->cm[1]) > 1e-9) bput(b, "%s.setCenter(\"%s\", %s);\r\n", cl, n->id, g2(n->cm, a));
    }
    if (n->layer) bput(b, "%s.setObjLayer(\"%s\", %d);\r\n", ds, n->id, n->layer);
    if (fabs(n->r[2]) > 1e-9) bput(b, "%s.rotateObj(\"%s\", %g, 0);\r\n", ds, n->id, n->r[2]);
}

static int emitBones(Buf *b, const char *kf); /* 뼈 (kef.setBone) 도 코드로 (아래 KefRame 쪽) */
static int emitAnims(Buf *b, const char *kf); /* 애니메이션 (setAnim · setPoint · setPointMovement) */

static int emitAll(Buf *b, int full, int *uses) { /* full = 파일 (Use 줄 + run) · uses: 1 = jook · 2 = Magellan */
    wchar_t *txt = !full && H && H->text ? H->text() : NULL;
    char oj[40], jk[40], mg[40];
    aliasOf(txt, L"obJector", "oje", oj, sizeof oj);
    aliasOf(txt, L"jook", "jook", jk, sizeof jk);
    aliasOf(txt, L"Magellan", "mag", mg, sizeof mg);
    if (txt && H->free) H->free(txt);
    int u = 0, lines = 0;
    if (DIM2) {
        char ds[40], cl[40];
        wchar_t *t2 = !full && H && H->text ? H->text() : NULL;
        aliasOf(t2, L"DisPlayer", "dis", ds, sizeof ds);
        aliasOf(t2, L"colliders", "col", cl, sizeof cl);
        if (t2 && H->free) H->free(t2);
        for (int i = 0; i < NN; i++) {
            if (!inSel(i)) continue;
            if (ND[i].body) u |= 1;
            if (ND[i].tex[0][0]) u |= 2;
        }
        if (full) {
            bput(b, "Use DisPlayer call %s;\r\n", ds);
            if (u & 1) bput(b, "Use colliders call %s;\r\n", cl);
            if (u & 2) bput(b, "Use Magellan call %s;\r\n", mg);
            bput(b,
                 LAYERCAKE_ON ? "\r\n// LayerCake\r\nrun{"
                              : "\r\n// ModelList (2D)\r\nrun{\r\n    %s.setupObject();\r\n",
                 ds);
        }
        size_t st2 = b->n;
        for (int i = 0; i < NN; i++)
            if (!isGroup(i) && inSel(i)) emitPart2(b, i, ds, cl, mg);
        for (size_t q = st2; q < b->n; q++)
            if (b->s[q] == '\n') lines++;
        if (full) {
            Buf o = {0};
            bput(&o, "%.*s", (int)st2, b->s);
            const char *p = b->s + st2;
            while (*p) {
                const char *e = strchr(p, '\n');
                int L = e ? (int)(e - p + 1) : (int)strlen(p);
                bput(&o, "    %.*s", L, p);
                p += L;
            }
            bput(&o, "}\r\n");
            free(b->s);
            *b = o;
        }
        if (uses) *uses = u;
        return lines;
    }
    for (int i = 0; i < NN; i++) {
        if (!inSel(i)) continue;
        if (ND[i].body || (ND[i].par >= 0 && !isGroup(i))) u |= 1;
        for (int k = 0; k < 6; k++)
            if (ND[i].tex[k][0]) u |= 2;
    }
    char kf[40];
    {
        wchar_t *t3 = !full && H && H->text ? H->text() : NULL;
        aliasOf(t3, L"KefRame", "kef", kf, sizeof kf);
        if (t3 && H->free) H->free(t3);
    }
    int nb = emitBones(NULL, kf) + emitAnims(NULL, kf);
    if (full) {
        bput(b, "Use obJector call %s;\r\n", oj);
        if (u & 1) bput(b, "Use jook call %s;\r\n", jk);
        if (u & 2) bput(b, "Use Magellan call %s;\r\n", mg);
        if (nb) bput(b, "Use wakppuBall call wak;\r\nUse KefRame call %s;\r\n", kf);
        bput(b, "\r\n// ModelList\r\nrun{\r\n");
    }
    size_t st = b->n;
    for (int i = 0; i < NN; i++)
        if (!isGroup(i) && inSel(i)) emitPart(b, i, oj, jk, mg, ND[i].par >= 0);
    for (int i = 0; i < NN; i++)
        if (isGroup(i) && inSel(i) && (ND[i].par < 0 || !inSel(ND[i].par) || i == SELN)) emitGroup(b, i, jk);
    if (nb) {
        emitBones(b, kf);
        emitAnims(b, kf);
    }
    for (size_t q = st; q < b->n; q++)
        if (b->s[q] == '\n') lines++;
    if (full) { /* run 안은 네 칸 들여쓰기 */
        Buf o = {0};
        bput(&o, "%.*s", (int)st, b->s);
        const char *p = b->s + st;
        while (*p) {
            const char *e = strchr(p, '\n');
            int L = e ? (int)(e - p + 1) : (int)strlen(p);
            if (L > 4000) {
                bput(&o, "    ");
                size_t need = o.n + L + 1;
                if (need > o.cap) {
                    o.cap = need * 2;
                    o.s = realloc(o.s, o.cap);
                }
                memcpy(o.s + o.n, p, L);
                o.n += L;
                o.s[o.n] = 0;
            } else bput(&o, "    %.*s", L, p);
            p += L;
        }
        bput(&o, "}\r\n");
        free(b->s);
        *b = o;
    }
    if (uses) *uses = u;
    return lines;
}
