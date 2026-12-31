/* j12_apk.c — APK: 쓰는 기능 훑기 · 바이너리 manifest
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---------- APK 변환 (jdh build apk) — 웹 판 에디터의 JBX.apk 와 같은 결과 ----------
 *   WebView 실행기 (classes.dex · resources.arsc · 기본 아이콘 — SDK 의 apk/apk-tpl.json · editor/native/ 에 둔 것)
 *   + HTML 만들기와 같은 게임 파일 (assets/index.html) + 여기서 만든 AndroidManifest.xml (바이너리 XML)
 *   zip (모두 압축 없이 · 4 바이트 정렬) → APK 서명 v2 (RSA 2048 · SHA-256)
 *   서명 키: {"pkcs8": base64, "cert": base64, "made": ms} — 웹 판의 「키 내보내기」 파일과 같은 꼴 (서로 가져올 수 있음)
 *     기본 자리 = %APPDATA%\JDH\apk-key.json (그 밖: ~/.config/jdh/apk-key.json) · JDH_APK_KEY 로 바꿈 · 없으면 새로 만듦
 *   RSA: Windows 는 CNG (NCrypt) · 그 밖 (시험용) 은 openssl 명령 */
static unsigned char *unb64(const char *s, size_t *n) {
    size_t L = strlen(s);
    unsigned char *o = xalloc(L / 4 * 3 + 4);
    size_t k = 0;
    unsigned v = 0;
    int bits = 0;
    for (const char *p = s; *p; p++) {
        int c = *p >= 'A' && *p <= 'Z'   ? *p - 'A'
                : *p >= 'a' && *p <= 'z' ? *p - 'a' + 26
                : *p >= '0' && *p <= '9' ? *p - '0' + 52
                : *p == '+'              ? 62
                : *p == '/'              ? 63
                                         : -1;
        if (c < 0) continue;
        v = v << 6 | (unsigned)c;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            o[k++] = (unsigned char)(v >> bits);
        }
    }
    *n = k;
    return o;
}

static void sha256raw(const unsigned char *p, size_t n, unsigned char out[32]) {
    Sha s;
    shaInit(&s);
    shaAdd(&s, p, n);
    char hx[65];
    shaHex(&s, hx);
    for (int i = 0; i < 32; i++) {
        unsigned v;
        sscanf(hx + 2 * i, "%2x", &v);
        out[i] = (unsigned char)v;
    }
}

/* ----- 바이너리 XML (AndroidManifest.xml) ----- */
/* type: 3 문자열 · 0x10 정수 · 0x11 16진 · 0x12 참거짓 · 1 참조 */
typedef struct {
    const char *name;
    uint32_t id;
    int ns;
    int type;
    const char *s;
    uint32_t v;
} AxAttr;

typedef struct AxEl {
    const char *name;
    AxAttr at[8];
    int nat;
    struct AxEl *kid[6];
    int nkid;
} AxEl;

static const char *AX_NS = "http://schemas.android.com/apk/res/android";
static char *AXS[64];
static int AXN;

static int axS(const char *s) {
    for (int i = 0; i < AXN; i++)
        if (!strcmp(AXS[i], s)) return i;
    if (AXN >= 64) die("axml: 문자열이 너무 많습니다");
    AXS[AXN] = xdup(s);
    return AXN++;
}

static uint32_t AXR[32];
static int AXRN;

static void axWalkRes(AxEl *e) {
    for (int i = 0; i < e->nat; i++)
        if (e->at[i].id) {
            int have = 0;
            for (int q = 0; q < AXN; q++)
                if (!strcmp(AXS[q], e->at[i].name)) have = 1;
            if (!have) {
                AXS[AXN] = xdup(e->at[i].name);
                AXR[AXRN++] = e->at[i].id;
                AXN++;
            }
        }
    for (int k = 0; k < e->nkid; k++) axWalkRes(e->kid[k]);
}

static void axWalkStr(AxEl *e) {
    axS(e->name);
    for (int i = 0; i < e->nat; i++) {
        axS(e->at[i].name);
        if (e->at[i].type == 3) axS(e->at[i].s);
    }
    for (int k = 0; k < e->nkid; k++) axWalkStr(e->kid[k]);
}

static int AXLINE;

static void axNode(Bb *o, int type, uint32_t size) {
    bbU16(o, (unsigned)type);
    bbU16(o, 16);
    bbU32(o, size);
    bbU32(o, (uint32_t)AXLINE++);
    bbU32(o, 0xFFFFFFFFu);
}

static int axAtCmp(const void *a, const void *b) {
    uint32_t x = ((const AxAttr *)a)->id ? ((const AxAttr *)a)->id : 0x7fffffff,
             y = ((const AxAttr *)b)->id ? ((const AxAttr *)b)->id : 0x7fffffff;
    return x < y ? -1 : x > y;
}

static void axElem(Bb *o, AxEl *e) {
    qsort(e->at, (size_t)e->nat, sizeof(AxAttr), axAtCmp);
    axNode(o, 0x0102, 36 + 20 * (uint32_t)e->nat);
    bbU32(o, 0xFFFFFFFFu);
    bbU32(o, (uint32_t)axS(e->name));
    bbU16(o, 20);
    bbU16(o, 20);
    bbU16(o, (unsigned)e->nat);
    bbU16(o, 0);
    bbU16(o, 0);
    bbU16(o, 0);
    for (int i = 0; i < e->nat; i++) {
        AxAttr *a = &e->at[i];
        bbU32(o, a->ns ? (uint32_t)axS(AX_NS) : 0xFFFFFFFFu);
        bbU32(o, (uint32_t)axS(a->name));
        bbU32(o, a->type == 3 ? (uint32_t)axS(a->s) : 0xFFFFFFFFu);
        bbU16(o, 8);
        bbU8(o, 0);
        bbU8(o, (unsigned)a->type);
        bbU32(o, a->type == 3 ? (uint32_t)axS(a->s) : a->v);
    }
    for (int k = 0; k < e->nkid; k++) axElem(o, e->kid[k]);
    axNode(o, 0x0103, 24);
    bbU32(o, 0xFFFFFFFFu);
    bbU32(o, (uint32_t)axS(e->name));
}

static int resCmp(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

static Bb axml(AxEl *root) {
    AXN = 0;
    AXRN = 0;
    AXLINE = 1;
    /* 리소스 id 가 있는 속성 이름을 문자열 풀 맨 앞에 (리소스 맵과 같은 순서 · id 순) */
    axWalkRes(root);
    {
        int n = AXRN;
        for (int i = 0; i < n; i++)
            for (int j = i + 1; j < n; j++)
                if (AXR[j] < AXR[i]) {
                    uint32_t t = AXR[i];
                    AXR[i] = AXR[j];
                    AXR[j] = t;
                    char *ts = AXS[i];
                    AXS[i] = AXS[j];
                    AXS[j] = ts;
                }
    }
    (void)resCmp;
    axS("android");
    axS(AX_NS);
    axWalkStr(root);
    /* 문자열 풀 (UTF-16 · ASCII 만 씀 — 앱 이름은 UTF-8 → UTF-16) */
    Bb data = {0};
    uint32_t offs[64];
    for (int i = 0; i < AXN; i++) {
        offs[i] = (uint32_t)data.n;
        /* UTF-8 → UTF-16 */
        uint16_t w[512];
        int wn = 0;
        const unsigned char *p = (const unsigned char *)AXS[i];
        while (*p && wn < 500) {
            unsigned c = *p++;
            if (c >= 0xF0) {
                c = (c & 7) << 18;
                c |= (*p++ & 63) << 12;
                c |= (*p++ & 63) << 6;
                c |= (*p++ & 63);
                c -= 0x10000;
                w[wn++] = (uint16_t)(0xD800 + (c >> 10));
                w[wn++] = (uint16_t)(0xDC00 + (c & 1023));
                continue;
            }
            if (c >= 0xE0) {
                c = (c & 15) << 12;
                c |= (*p++ & 63) << 6;
                c |= (*p++ & 63);
            } else if (c >= 0xC0) {
                c = (c & 31) << 6;
                c |= (*p++ & 63);
            }
            w[wn++] = (uint16_t)c;
        }
        bbU16(&data, (unsigned)wn);
        for (int q = 0; q < wn; q++) bbU16(&data, w[q]);
        bbU16(&data, 0);
    }
    while (data.n % 4) bbU8(&data, 0);
    Bb pool = {0};
    uint32_t hdr = 28, poolSize = hdr + 4 * (uint32_t)AXN + (uint32_t)data.n;
    bbU16(&pool, 1);
    bbU16(&pool, hdr);
    bbU32(&pool, poolSize);
    bbU32(&pool, (uint32_t)AXN);
    bbU32(&pool, 0);
    bbU32(&pool, 0);
    bbU32(&pool, hdr + 4 * (uint32_t)AXN);
    bbU32(&pool, 0);
    for (int i = 0; i < AXN; i++) bbU32(&pool, offs[i]);
    bbBb(&pool, &data);
    Bb rm = {0};
    bbU16(&rm, 0x0180);
    bbU16(&rm, 8);
    bbU32(&rm, 8 + 4 * (uint32_t)AXRN);
    for (int i = 0; i < AXRN; i++) bbU32(&rm, AXR[i]);
    Bb body = {0};
    bbBb(&body, &pool);
    bbBb(&body, &rm);
    int nsA = axS("android"), nsU = axS(AX_NS);
    axNode(&body, 0x0100, 24);
    bbU32(&body, (uint32_t)nsA);
    bbU32(&body, (uint32_t)nsU);
    axElem(&body, root);
    axNode(&body, 0x0101, 24);
    bbU32(&body, (uint32_t)nsA);
    bbU32(&body, (uint32_t)nsU);
    /* 쓰는 중에 새 문자열이 생기면 안 됨 */
    if ((uint32_t)AXN * 4 + hdr + data.n != poolSize) die("axml: 문자열 풀이 바뀌었습니다");
    Bb out = {0};
    bbU16(&out, 3);
    bbU16(&out, 8);
    bbU32(&out, 8 + (uint32_t)body.n);
    bbBb(&out, &body);
    free(data.b);
    free(pool.b);
    free(rm.b);
    free(body.b);
    return out;
}

/* 코드 (.jb · .jbl) 가 zer.connect 를 쓰는지 — 별칭.connect( 꼴을 찾음 (주석까지 보므로 넉넉하게) · 웹 판 apkNet 과 같음 */
static int codeConnects(const char *pd) {
    PList pl = {NULL, 0};
    projScan(pd, "", &pl);
    int r = 0;
    for (int i = 0; i < pl.n && !r; i++) {
        if (!endsWith(pl.path[i], ".jb") && !endsWith(pl.path[i], ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, pl.path[i]);
        char *t = (char *)readAll(fp, NULL);
        free(fp);
        if (!t) continue;
        for (char *q = t; (q = strstr(q, ".connect")); q += 8) {
            char *e = q + 8;
            while (*e == ' ' || *e == '\t') e++;
            if (*e == '(' && q > t && (isalnum((unsigned char)q[-1]) || q[-1] == '_' || (unsigned char)q[-1] >= 0x80)) {
                r = 1;
                break;
            }
        }
        free(t);
    }
    return r;
}

static int codeUsesWord(const char *pd, const char *w);

/* 코드 (.jb · .jbl) 가 Use Locmitt 을 쓰는지 — EXE 는 그때만 WebRTC (libdatachannel) 를 붙임 · APK 는 INTERNET 권한 */
static int codeUsesLocmitt(const char *pd) { return codeUsesWord(pd, "Locmitt"); }

/* Use python (안쪽 · "파일.py") — EXE 만 (실행기 안의 CPython) */
/* 서버 쪽으로 빼는 .py 도 (흐름 찾기용) */
static void projScanAll(const char *pd, PList *pl) {
    int k = KEEP_SRV;
    KEEP_SRV = 1;
    projScan(pd, "", pl);
    KEEP_SRV = k;
}

/* 파이썬 파일 흐름: JawHelper 를 import 하는 .py · jaw.setup / sendto("….py") · 시작 파일 (project.jbs 의 main) 이 .py */
static int flowFile(const char *pd, const char *rel);

static int pyFlowFile(const char *pd, const char *rel) { return endsWith(rel, ".py") && flowFile(pd, rel); }

static int jsFlowFile(const char *pd, const char *rel) {
    return (endsWith(rel, ".js") || endsWith(rel, ".mjs")) && flowFile(pd, rel);
}

static int flowFile(const char *pd, const char *rel) {
    if (!strncmp(rel, "lib/site/", 9) || !strncmp(rel, "build/", 6)) return 0;
    char *fp = fmtdup("%s/%s", pd, rel);
    char *t = (char *)readAll(fp, NULL);
    free(fp);
    int r = t && strstr(t, "JawHelper");
    free(t);
    if (r) return 1;
    PList pl = {NULL, 0};
    projScanAll(pd, &pl);
    for (int i = 0; i < pl.n && !r; i++) {
        const char *fn = pl.path[i];
        if (!endsWith(fn, ".jb") && !endsWith(fn, ".jbs") && !endsWith(fn, ".py") && !endsWith(fn, ".js") &&
            !endsWith(fn, ".mjs") && !endsWith(fn, ".c") && !endsWith(fn, ".cpp"))
            continue;
        char *f2 = fmtdup("%s/%s", pd, fn);
        char *t2 = (char *)readAll(f2, NULL);
        free(f2);
        if (!t2) continue;
        for (char *q = t2; !r && (q = strstr(q, rel)); q++) {
            char *ls = q;
            while (ls > t2 && ls[-1] != '\n') ls--;
            static const char *K[] = {"setup(", "sendto(", "setUpJaw(", "sendJaw(", NULL};
            for (int k = 0; K[k] && !r; k++) {
                char *h = strstr(ls, K[k]);
                if (h && h < q) r = 1;
            }
            if (endsWith(fn, ".jbs") && !strncmp(ls, "main", 4)) r = 1;
        }
        free(t2);
    }
    for (int i = 0; i < pl.n; i++) free(pl.path[i]);
    free(pl.path);
    return r;
}

static char *pyNdup(const char *s, size_t n);
static void pyAdd(PList *l, const char *rel);
static char *pyDirOf(const char *rel);

/* JS 하위 언어를 쓰는지 (Use js · 흐름 .js) · 넣을 .js (Use js 한 것 · 흐름 · 그 파일들의 import / require 를 따라감) */
static int codeUsesJs(const char *pd) {
    if (codeUsesWord(pd, "js")) return 1;
    PList pl = {NULL, 0};
    projScanAll(pd, &pl);
    int r = 0;
    for (int i = 0; i < pl.n && !r; i++) r = jsFlowFile(pd, pl.path[i]);
    for (int i = 0; i < pl.n; i++) free(pl.path[i]);
    free(pl.path);
    return r;
}

static void jsAddPath(const char *pd, const char *from, const char *spec, PList *out) {
    if (!strcmp(spec, "JawHelper")) return;
    char *rel;
    if (!strncmp(spec, "./", 2) || !strncmp(spec, "../", 3)) {
        char *d = pyDirOf(from);
        rel = *d ? fmtdup("%s/%s", d, spec) : xdup(spec);
        free(d);
    } else rel = xdup(spec);
    /* ./ · ../ 풀기 */
    char *o = xalloc(strlen(rel) + 1);
    o[0] = 0;
    for (char *tok = strtok(rel, "/"); tok; tok = strtok(NULL, "/")) {
        if (!strcmp(tok, ".")) continue;
        if (!strcmp(tok, "..")) {
            char *sl = strrchr(o, '/');
            if (sl) *sl = 0;
            else o[0] = 0;
            continue;
        }
        if (*o) strcat(o, "/");
        strcat(o, tok);
    }
    free(rel);
    char *f = fmtdup("%s/%s", pd, o);
    if (!isFile(f)) {
        free(f);
        char *w = fmtdup("%s.js", o);
        free(o);
        o = w;
        f = fmtdup("%s/%s", pd, o);
    }
    if (isFile(f) && okRelPath(o)) pyAdd(out, o);
    free(f);
    free(o);
}

static void jsModules(const char *pd, PList *out) {
    PList pl = {NULL, 0};
    projScanAll(pd, &pl);
    for (int i = 0; i < pl.n; i++) {
        const char *fn = pl.path[i];
        if (jsFlowFile(pd, fn)) pyAdd(out, fn);
        if (!endsWith(fn, ".jb") && !endsWith(fn, ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, fn);
        char *t = (char *)readAll(fp, NULL);
        free(fp);
        if (!t) continue;
        for (char *q = t; (q = strstr(q, "Use")); q += 3) { /* Use js "경로" */
            char *e = q + 3;
            if (*e != ' ' && *e != '\t') continue;
            while (*e == ' ' || *e == '\t') e++;
            if (strncmp(e, "js", 2) || (e[2] != ' ' && e[2] != '\t')) continue;
            e += 2;
            while (*e == ' ' || *e == '\t') e++;
            if (*e != '"') continue;
            char *s0 = ++e;
            while (*e && *e != '"' && *e != '\n') e++;
            if (*e != '"') continue;
            char *rel = pyNdup(s0, e - s0);
            char *r = rel;
            while (r[0] == '.' && r[1] == '/') r += 2;
            jsAddPath(pd, "", r, out);
            free(rel);
        }
        free(t);
    }
    for (int i = 0; i < out->n; i++) { /* import … from "x" · import "x" · require("x") — 넓이 먼저 */
        char *fp = fmtdup("%s/%s", pd, out->path[i]);
        char *t = (char *)readAll(fp, NULL);
        free(fp);
        if (!t) continue;
        char *from = xdup(out->path[i]);
        for (char *q = t; *q; q++) {
            int hit = (!strncmp(q, "from", 4) && !isalnum((unsigned char)q[4])) ||
                      (!strncmp(q, "import", 6) && !isalnum((unsigned char)q[6])) || !strncmp(q, "require(", 8);
            if (!hit || (q > t && (isalnum((unsigned char)q[-1]) || q[-1] == '_' || q[-1] == '.'))) continue;
            char *e = q + (q[0] == 'f' ? 4 : q[0] == 'i' ? 6 : 8);
            while (*e == ' ' || *e == '\t' || *e == '(') e++;
            if (*e != '"' && *e != '\'') continue;
            char c = *e++;
            char *s0 = e;
            while (*e && *e != c && *e != '\n') e++;
            if (*e != c) continue;
            char *spec = pyNdup(s0, e - s0);
            jsAddPath(pd, from, spec, out);
            free(spec);
        }
        free(from);
        free(t);
    }
    for (int i = 0; i < pl.n; i++) free(pl.path[i]);
    free(pl.path);
}

static int codeUsesPython(const char *pd) {
    if (codeUsesWord(pd, "python")) return 1;
    PList pl = {NULL, 0};
    projScanAll(pd, &pl);
    int r = 0;
    for (int i = 0; i < pl.n && !r; i++) r = pyFlowFile(pd, pl.path[i]);
    for (int i = 0; i < pl.n; i++) free(pl.path[i]);
    free(pl.path);
    return r;
}

/* Use python 모듈 그래프: .jb · .jbl 의 Use python "경로" → 그 .py 들의 import / from … import (상대 . 포함) 를 따라감
   찾는 곳 = 실행기와 같음 (가져오는 파일의 폴더 · Use 한 파일들의 폴더 · 프로젝트 맨 위 · lib/) · 꾸러미는 __init__.py 도
   importlib · __import__ 처럼 실행 때 정해지는 이름은 못 봄 */
static char *pyNdup(const char *s, size_t n) {
    char *r = malloc(n + 1);
    memcpy(r, s, n);
    r[n] = 0;
    return r;
}

static void pyAdd(PList *l, const char *rel) {
    for (int i = 0; i < l->n; i++)
        if (!strcmp(l->path[i], rel)) return;
    l->path = realloc(l->path, sizeof(char *) * (l->n + 1));
    l->path[l->n++] = xdup(rel);
}

static char *pyDirOf(const char *rel) {
    const char *s = strrchr(rel, '/');
    return s ? pyNdup(rel, s - rel) : xdup("");
}

static char *pyJoin(const char *a, const char *b) { return *a ? fmtdup("%s/%s", a, b) : xdup(b); }

/* 폴더 dir 아래 점 이름 name (a.b) 을 찾아 넣음 · 찾으면 1 */
static int pyTry(const char *pd, const char *dir, const char *name, PList *out) {
    char *nm = xdup(name);
    for (char *q = nm; *q; q++)
        if (*q == '.') *q = '/';
    char *base = pyJoin(dir, nm), *c1 = fmtdup("%s.py", base), *c2 = fmtdup("%s/__init__.py", base);
    int ok = 0;
    char *f1 = fmtdup("%s/%s", pd, c1), *f2 = fmtdup("%s/%s", pd, c2);
    if (isFile(f1)) {
        pyAdd(out, c1);
        ok = 1;
    } else if (isFile(f2)) {
        pyAdd(out, c2);
        ok = 1;
    }
    if (ok) { /* 위 꾸러미들의 __init__.py */
        for (char *q = strchr(nm, '/'); q; q = strchr(q + 1, '/')) {
            *q = 0;
            char *ip = pyJoin(dir, nm), *ii = fmtdup("%s/__init__.py", ip), *fi = fmtdup("%s/%s", pd, ii);
            if (isFile(fi)) pyAdd(out, ii);
            free(ip);
            free(ii);
            free(fi);
            *q = '/';
        }
    }
    free(nm);
    free(base);
    free(c1);
    free(c2);
    free(f1);
    free(f2);
    return ok;
}

static void pyResolve(const char *pd, const char *from, int dots, const char *name, PList *roots, PList *out) {
    char *d = pyDirOf(from);
    if (dots) { /* 상대: 점 1 개 = 같은 폴더 · 하나 늘 때마다 위로 */
        for (int k = 1; k < dots; k++) {
            char *u = pyDirOf(d);
            free(d);
            d = u;
        }
        if (*name) pyTry(pd, d, name, out);
        else {
            char *ii = pyJoin(d, "__init__.py"), *fi = fmtdup("%s/%s", pd, ii);
            if (isFile(fi)) pyAdd(out, ii);
            free(ii);
            free(fi);
        }
    } else {
        if (!pyTry(pd, d, name, out))
            for (int r = 0; r < roots->n; r++)
                if (pyTry(pd, roots->path[r], name, out)) break;
    }
    free(d);
}

static void pyModules(const char *pd, PList *out) {
    PList pl = {NULL, 0}, roots = {NULL, 0};
    projScan(pd, "", &pl);
    for (int i = 0; i < pl.n; i++) { /* Use python "경로" */
        if (!endsWith(pl.path[i], ".jb") && !endsWith(pl.path[i], ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, pl.path[i]);
        char *t = (char *)readAll(fp, NULL);
        free(fp);
        if (!t) continue;
        for (char *q = t; (q = strstr(q, "Use")); q += 3) {
            char *e = q + 3;
            if (*e != ' ' && *e != '\t') continue;
            char *ls = q;
            while (ls > t && ls[-1] != '\n') ls--;
            char *cm = strstr(ls, "//");
            if (cm && cm < q) continue;
            while (*e == ' ' || *e == '\t') e++;
            if (strncmp(e, "python", 6)) continue;
            e += 6;
            while (*e == ' ' || *e == '\t') e++;
            if (*e != '"') continue;
            char *s = ++e;
            while (*e && *e != '"' && *e != '\n') e++;
            if (*e != '"') continue;
            char *rel = pyNdup(s, e - s);
            char *r = rel;
            while (r[0] == '.' && r[1] == '/') r += 2;
            char *f = fmtdup("%s/%s", pd, r);
            if (isFile(f) && endsWith(r, ".py")) {
                pyAdd(out, r);
                char *dd = pyDirOf(r);
                pyAdd(&roots, dd);
                free(dd);
            }
            free(f);
            free(rel);
        }
        free(t);
    }
    PList fl = {NULL, 0};
    projScanAll(pd, &fl);
    /* 흐름으로 실행하는 .py */
    for (int i = 0; i < fl.n; i++)
        if (pyFlowFile(pd, fl.path[i])) {
            pyAdd(out, fl.path[i]);
            char *dd = pyDirOf(fl.path[i]);
            pyAdd(&roots, dd);
            free(dd);
        }
    pyAdd(&roots, "");
    pyAdd(&roots, "lib");
    for (int i = 0; i < out->n; i++) { /* 넓이 먼저: out 이 늘어나는 동안 계속 */
        char *fp = fmtdup("%s/%s", pd, out->path[i]);
        char *t = (char *)readAll(fp, NULL);
        free(fp);
        if (!t) continue;
        char *from = xdup(out->path[i]);
        for (char *ln = t; ln && *ln;) {
            char *nl = strchr(ln, '\n');
            if (nl) *nl = 0;
            char *p = ln;
            while (*p == ' ' || *p == '\t') p++;
            char *h = strchr(p, '#');
            if (h) *h = 0;
            if (!strncmp(p, "import ", 7) || !strncmp(p, "import\t", 7)) {
                for (char *it = strtok(p + 7, ","); it; it = strtok(NULL, ",")) {
                    while (*it == ' ' || *it == '\t' || *it == '(') it++;
                    char nm[256];
                    int k = 0;
                    while (k < 255 && (isalnum((unsigned char)it[k]) || it[k] == '_' || it[k] == '.' ||
                                       (unsigned char)it[k] >= 0x80)) {
                        nm[k] = it[k];
                        k++;
                    }
                    nm[k] = 0;
                    if (k) pyResolve(pd, from, 0, nm, &roots, out);
                }
            } else if (!strncmp(p, "from ", 5) || !strncmp(p, "from\t", 5)) {
                char *m = p + 5;
                while (*m == ' ' || *m == '\t') m++;
                int dots = 0;
                while (*m == '.') {
                    dots++;
                    m++;
                }
                char nm[256];
                int k = 0;
                while (k < 255 &&
                       (isalnum((unsigned char)m[k]) || m[k] == '_' || m[k] == '.' || (unsigned char)m[k] >= 0x80)) {
                    nm[k] = m[k];
                    k++;
                }
                nm[k] = 0;
                pyResolve(pd, from, dots, nm, &roots, out);
                char *im = strstr(m + k, "import");
                /* from 꾸러미 import 하위모듈 */
                if (im)
                    for (char *it = strtok(im + 6, ",()"); it; it = strtok(NULL, ",()")) {
                        while (*it == ' ' || *it == '\t') it++;
                        char sub[256];
                        int j = 0;
                        while (j < 255 &&
                               (isalnum((unsigned char)it[j]) || it[j] == '_' || (unsigned char)it[j] >= 0x80)) {
                            sub[j] = it[j];
                            j++;
                        }
                        sub[j] = 0;
                        if (!j) continue;
                        char *full = *nm ? fmtdup("%s.%s", nm, sub) : xdup(sub);
                        if (dots) pyResolve(pd, from, dots, full, &roots, out);
                        else {
                            char *dd = pyDirOf(from);
                            int ok = 0;
                            for (int r = -1; r < roots.n && !ok; r++)
                                ok = pyTry(pd, r < 0 ? dd : roots.path[r], full, out);
                            free(dd);
                        }
                        free(full);
                    }
            }
            ln = nl ? nl + 1 : NULL;
        }
        free(from);
        free(t);
    }
    for (int i = 0; i < pl.n; i++) free(pl.path[i]);
    free(pl.path);
    for (int i = 0; i < roots.n; i++) free(roots.path[i]);
    free(roots.path);
}

static int codeUsesWord(const char *pd, const char *w) {
    size_t wl = strlen(w);
    PList pl = {NULL, 0};
    projScan(pd, "", &pl);
    int r = 0;
    for (int i = 0; i < pl.n && !r; i++) {
        if (!endsWith(pl.path[i], ".jb") && !endsWith(pl.path[i], ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, pl.path[i]);
        char *t = (char *)readAll(fp, NULL);
        free(fp);
        if (!t) continue;
        for (char *q = t; !r && (q = strstr(q, "Use")); q += 3) {
            char *e = q + 3;
            if (*e != ' ' && *e != '\t') continue;
            /* // 주석 안 */
            char *ls = q;
            while (ls > t && ls[-1] != '\n') ls--;
            char *cm = strstr(ls, "//");
            if (cm && cm < q) continue;
            while (*e == ' ' || *e == '\t') e++;
            if (!strncmp(e, w, wl) && (e[wl] == ' ' || e[wl] == '\t' || e[wl] == '"')) r = 1;
        }
        free(t);
    }
    return r;
}

#define AA(n_, id_, t_, s_, v_) \
    (AxAttr) { n_, id_, 1, t_, s_, v_ }

static int codeAlerts(const char *pd) { /* .setAlert( 를 쓰는지 — 알림 권한 · 받는 쪽 (Alert) 을 manifest 에 */
    PList pl = {NULL, 0};
    projScan(pd, "", &pl);
    int r = 0;
    for (int i = 0; i < pl.n; i++) {
        if (!r && (endsWith(pl.path[i], ".jb") || endsWith(pl.path[i], ".jbl"))) {
            char *fp = fmtdup("%s/%s", pd, pl.path[i]);
            char *t = (char *)readAll(fp, NULL);
            free(fp);
            if (t && strstr(t, ".setAlert")) r = 1;
            free(t);
        }
        free(pl.path[i]);
    }
    free(pl.path);
    return r;
}

static AxEl *apkManifest(const char *pkg, uint32_t vcode, const char *vname, const char *label, int orient, int net,
                         int alert, int editor) {
    static AxEl man, sdk, perm, app, act, filt, action, cat, pn, pb, rcv, rf, ra;
    memset(&pn, 0, sizeof pn);
    memset(&pb, 0, sizeof pb);
    memset(&rcv, 0, sizeof rcv);
    memset(&rf, 0, sizeof rf);
    memset(&ra, 0, sizeof ra);
    memset(&man, 0, sizeof man);
    memset(&sdk, 0, sizeof sdk);
    memset(&perm, 0, sizeof perm);
    memset(&app, 0, sizeof app);
    memset(&act, 0, sizeof act);
    memset(&filt, 0, sizeof filt);
    memset(&action, 0, sizeof action);
    memset(&cat, 0, sizeof cat);
    man.name = "manifest";
    man.at[0] = AA("versionCode", 0x0101021b, 0x10, NULL, vcode);
    man.at[1] = AA("versionName", 0x0101021c, 3, vname, 0);
    man.at[2] = (AxAttr){"package", 0, 0, 3, pkg, 0};
    man.nat = 3;
    sdk.name = "uses-sdk";
    sdk.at[0] = AA("minSdkVersion", 0x0101020c, 0x10, NULL, 24);
    sdk.at[1] = AA("targetSdkVersion", 0x01010270, 0x10, NULL, 36);
    sdk.nat = 2;
    man.kid[man.nkid++] = &sdk;
    if (net) {
        perm.name = "uses-permission";
        perm.at[0] = AA("name", 0x01010003, 3, "android.permission.INTERNET", 0);
        perm.nat = 1;
        man.kid[man.nkid++] = &perm;
    }
    if (alert) { /* 알림 (Android 13+) · 휴대폰을 다시 켠 뒤 예약 되살리기 */
        pn.name = pb.name = "uses-permission";
        pn.nat = pb.nat = 1;
        man.kid[man.nkid++] = &pn;
        man.kid[man.nkid++] = &pb;
        pn.at[0] = AA("name", 0x01010003, 3, "android.permission.POST_NOTIFICATIONS", 0);
        pb.at[0] = AA("name", 0x01010003, 3, "android.permission.RECEIVE_BOOT_COMPLETED", 0);
        rcv.name = "receiver";
        rcv.at[0] = AA("name", 0x01010003, 3, "com.jawbreaker.app.Alert", 0);
        rcv.at[1] = AA("exported", 0x01010010, 0x12, NULL, 0);
        rcv.nat = 2;
        rf.name = "intent-filter";
        rcv.kid[rcv.nkid++] = &rf;
        ra.name = "action";
        ra.at[0] = AA("name", 0x01010003, 3, "android.intent.action.BOOT_COMPLETED", 0);
        ra.nat = 1;
        rf.kid[rf.nkid++] = &ra;
    }
    app.name = "application";
    app.at[0] = AA("label", 0x01010001, 3, label, 0);
    app.at[1] = AA("icon", 0x01010002, 1, NULL, 0x7f010000);
    app.at[2] = AA("hardwareAccelerated", 0x010102d3, 0x12, NULL, 0xffffffffu);
    app.at[3] = AA("allowBackup", 0x01010280, 0x12, NULL, 0xffffffffu);
    app.nat = 4;
    /* ws:// · http:// (같은 네트워크의 PC 서버 등) — Android 9 부터는 기본으로 막힘 */
    if (net) app.at[app.nat++] = AA("usesCleartextTraffic", 0x010104ec, 0x12, NULL, 0xffffffffu);
    /* 0 = 게임 (큰 화면에서도 화면 방향을 지킴) · 7 = 생산성 */
    app.at[app.nat++] = AA("appCategory", 0x01010545, 0x10, NULL, editor ? 7 : 0);
    /* 뒤로 단추 새 방식 (Android 13+) */
    app.at[app.nat++] = AA("enableOnBackInvokedCallback", 0x0101066c, 0x12, NULL, 0xffffffffu);
    man.kid[man.nkid++] = &app;
    act.name = "activity";
    act.at[0] = AA("theme", 0x01010000, 1, NULL, 0x01030007);
    act.at[1] = AA("name", 0x01010003, 3, "com.jawbreaker.app.MainActivity", 0);
    act.at[2] = AA("exported", 0x01010010, 0x12, NULL, 0xffffffffu);
    act.at[3] = AA("screenOrientation", 0x0101001e, 0x10, NULL, (uint32_t)orient);
    act.at[4] = AA("configChanges", 0x0101001f, 0x11, NULL, 0x0ff0);
    act.at[5] = AA("launchMode", 0x0101001d, 0x10, NULL, 2);
    act.nat = 6;
    app.kid[app.nkid++] = &act;
    if (alert) app.kid[app.nkid++] = &rcv;
    filt.name = "intent-filter";
    act.kid[act.nkid++] = &filt;
    action.name = "action";
    action.at[0] = AA("name", 0x01010003, 3, "android.intent.action.MAIN", 0);
    action.nat = 1;
    cat.name = "category";
    cat.at[0] = AA("name", 0x01010003, 3, "android.intent.category.LAUNCHER", 0);
    cat.nat = 1;
    filt.kid[filt.nkid++] = &action;
    filt.kid[filt.nkid++] = &cat;
    return &man;
}
