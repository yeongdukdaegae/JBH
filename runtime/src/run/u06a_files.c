/* run/u06a_files.c — 출력 · 파일 · 저장 · 클래스 찾기
 * run.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---------- jawbreaker · 리스트 명령 ---------- */
static Out *outs;
static int nouts;

static struct {
    const char *id;
    Value v;
} *jsons;

static int njsons;

static const char *outText(const char *path) {
    for (int i = 0; i < nouts; i++)
        if (!strcmp(outs[i].path, path)) return outs[i].text;
    return NULL;
}

int rt_file_exists(const char *path) {
    if (outText(path) || proj_file(path)) return 1;
    size_t L = strlen(path);
    for (int i = 0; i < nouts; i++)
        if (!strncmp(outs[i].path, path, L) && outs[i].path[L] == '/') return 1;
    for (int i = 0; i < P.nfiles; i++)
        if (!strncmp(P.files[i].path, path, L) && P.files[i].path[L] == '/') return 1;
    return 0;
}

static int jsonPathOk(const char *p) { /* ^([\p{L}\p{N}_-]+/)*[\p{L}\p{N}_-]+\.json$ */
    size_t L = strlen(p);
    if (L < 6 || strcmp(p + L - 5, ".json")) return 0;
    const char *seg = p;
    for (const char *q = p;; q++) {
        if (*q == '/' || q == p + L - 5) {
            if (q == seg) return 0;
            if (q == p + L - 5) break;
            seg = q + 1;
            continue;
        }
        unsigned char c = (unsigned char)*q;
        if (!(c == '_' || c == '-' || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              c >= 0x80))
            return 0;
    }
    return 1;
}

/* jaw.overWriteFile 로 쓸 수 없는 프로젝트 경로 (코드 · 프로젝트 파일 · 사용자 라이브러리) — 편집기의 noWritePath 와 같음 */
/* jaw.openExFile 로 연 바깥 파일 (EXE = 전체 경로 · HTML = 파일 이름) — jaw.updateExFile 이 다시 씀 · jaw.exFile */
static char *XF_PATH;

/* 파일 종류 검사 — 확장자가 목록에 있어야 하고, 앞 바이트를 아는 종류는 내용도 맞아야 함 · NULL = 맞음 · 아니면 실제
 * 종류 ("" = 모름) */
static const char *xfMagic(const unsigned char *b, size_t n) {
    if (n >= 8 && !memcmp(b, "\x89PNG\r\n\x1a\n", 8)) return "png";
    if (n >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return "jpg";
    if (n >= 4 && !memcmp(b, "GIF8", 4)) return "gif";
    if (n >= 2 && b[0] == 'B' && b[1] == 'M') return "bmp";
    if (n >= 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WEBP", 4)) return "webp";
    if (n >= 12 && !memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WAVE", 4)) return "wav";
    if (n >= 3 && (!memcmp(b, "ID3", 3) || (b[0] == 0xFF && (b[1] & 0xE0) == 0xE0))) return "mp3";
    if (n >= 4 && !memcmp(b, "OggS", 4)) return "ogg";
    if (n >= 4 && !memcmp(b, "%PDF", 4)) return "pdf";
    if (n >= 4 && !memcmp(b, "PK\x03\x04", 4)) return "zip";
    return "";
}

/* 확장자가 요구하는 내용 종류 ("" = 검사 안 함) — docx · xlsx 같은 문서는 속이 zip */
static const char *xfExpect(const char *e) {
    static const char *K[] = {"png", "jpg", "gif", "bmp", "webp", "wav", "mp3", "ogg", "pdf", "zip", NULL};
    static const char *Z[] = {"docx", "xlsx", "pptx", "odt", "ods", "odp", "epub", NULL};
    if (!strcasecmp(e, "jpeg")) return "jpg";
    for (int i = 0; K[i]; i++)
        if (!strcasecmp(e, K[i])) return K[i];
    for (int i = 0; Z[i]; i++)
        if (!strcasecmp(e, Z[i])) return "zip";
    return "";
}

/* 내용이 m 종류일 때 목록 (png|docx …) 에서 그 내용에 맞는 첫 확장자 — 없으면 m (저장 창을 띄우기 전 검사용) */
static const char *xfFitExt(const char *exts, const char *m, char *buf, size_t bn) {
    const char *q = exts ? exts : "";
    while (*q) {
        while (*q == '|' || *q == ' ' || *q == '*' || *q == '.') q++;
        const char *e0 = q;
        while (*q && *q != '|' && *q != ' ') q++;
        size_t L = (size_t)(q - e0);
        if (!L || L >= bn) continue;
        memcpy(buf, e0, L);
        buf[L] = 0;
        if (!strcasecmp(xfExpect(buf), m)) return buf;
    }
    return m;
}

/* NULL = 맞음 · 아니면 오류 글 */
static char *xfCheck(const char *exts, const char *name, const unsigned char *b, size_t n) {
    const char *dot = strrchr(name, '.'), *sl = strrchr(name, '/'), *bs = strrchr(name, '\\');
    if (sl && dot < sl) dot = NULL;
    if (bs && dot < bs) dot = NULL;
    char ext[32] = "";
    if (dot) snprintf(ext, sizeof ext, "%s", dot + 1);
    const char *q = exts ? exts : "";
    int inList = !*q; /* 종류를 주지 않았으면 확장자와 내용만 맞춰 봄 */
    while (*q) {
        while (*q == '|' || *q == ' ' || *q == '*' || *q == '.') q++;
        const char *e0 = q;
        while (*q && *q != '|' && *q != ' ') q++;
        size_t L = (size_t)(q - e0);
        if (!L) continue;
        char e[32];
        snprintf(e, sizeof e, "%.*s", (int)(L < 31 ? L : 31), e0);
        if (!strcasecmp(e, ext) || ((!strcasecmp(e, "jpg") || !strcasecmp(e, "jpeg")) &&
                                    (!strcasecmp(ext, "jpg") || !strcasecmp(ext, "jpeg"))))
            inList = 1;
    }
    if (!inList) return jb_fmt("'%s' 은(는) 고를 수 있는 종류 (%s) 가 아닙니다", name, exts);
    const char *m = xfMagic(b, n);
    if (!strcasecmp(ext, "json")) {
        Value t;
        char *z = jb_alloc(n + 1);
        memcpy(z, b, n);
        z[n] = 0;
        int ok = json_parse(z, &t);
        free(z);
        if (ok == 1) v_free(&t);
        if (!ok) return jb_fmt("'%s' 은(는) 올바른 JSON 이 아닙니다", name);
        return NULL;
    }
    /* 이름은 그림 · 소리인데 속은 실행 파일 · 웹페이지 … */
    {
        char *lie = jb_head_lie(name, b, n, n);
        if (lie) return lie;
    }
    const char *want = xfExpect(ext);
    if (*want) {
        int same = !strcasecmp(m, want);
        if (!same)
            return *m ? jb_fmt("'%s' 은(는) 확장자는 %s 이지만 내용은 %s 파일입니다", name, ext, m)
                      : jb_fmt("'%s' 은(는) 확장자는 %s 이지만 내용이 %s 파일이 아닙니다", name, ext, ext);
    }
    return NULL;
}

const char *jb_exfile(void) { return XF_PATH ? XF_PATH : ""; }
#ifdef JB_WASM
__attribute__((import_module("jbw"), import_name("xf_open"))) void jbw_xf_open(const char *exts);
__attribute__((import_module("jbw"), import_name("xf_state"))) int jbw_xf_state(
    void); /* -1 기다림 · 0 취소 · 1 골랐음 */
__attribute__((import_module("jbw"), import_name("xf_size"))) int jbw_xf_size(void);
__attribute__((import_module("jbw"), import_name("xf_read"))) void jbw_xf_read(void *buf);
__attribute__((import_module("jbw"), import_name("xf_name"))) char *jbw_xf_name(void);
/* 저장 창 → xf_state 1 저장 · 2 내려받음 · 0 취소 */
__attribute__((import_module("jbw"), import_name("xf_save"))) void jbw_xf_save(const void *buf, int n,
                                                                               const char *exts);
/* 1 = 파일에 씀 · 2 = 내려받음 · 0 = 못 씀 */
__attribute__((import_module("jbw"), import_name("xf_write"))) int jbw_xf_write(const void *buf, int n);
#endif
static int noWritePath(const char *p) {
    if (!p || !strncmp(p, "ext/", 4)) return 1;
    const char *x = strrchr(p, '.');
    if (!x || strchr(x, '/')) return 0;
    return !strcasecmp(x, ".jb") || !strcasecmp(x, ".jbl") || !strcasecmp(x, ".jbs") || !strcasecmp(x, ".jbx");
}

static int writeOutB(const char *path, const unsigned char *b, size_t n) { /* 1 = 파일에 씀 */
    int k = -1;
    for (int i = 0; i < nouts; i++)
        if (!strcmp(outs[i].path, path)) k = i;
    if (k < 0) {
        outs = jb_realloc(outs, sizeof(Out) * (nouts + 1));
        k = nouts++;
        outs[k].path = jb_strdup(path);
        outs[k].text = NULL;
    }
    free(outs[k].text);
    outs[k].text = jb_alloc(n + 1);
    if (n) memcpy(outs[k].text, b, n);
    outs[k].text[n] = 0;
    outs[k].len = n;
    char *full = jb_fmt("%s/%s", P.root, path);
    for (char *q = full + strlen(P.root) + 1; *q; q++)
        if (*q == '/') {
            *q = 0;
            mkdir(full, 0755);
            *q = '/';
        }
    FILE *f = fopen(full, "wb");
    int ok = 0;
    if (f) {
        ok = fwrite(b, 1, n, f) == n;
        ok &= fclose(f) == 0;
    }
    free(full);
    return ok;
}

int jb_write_proj(const char *raw, const char *from, const unsigned char *b, size_t n, char **outPath) {
    char *path = path_resolve(raw, from);
    if (!path || noWritePath(path)) {
        free(path);
        return 0;
    }
    writeOutB(path, b, n);
    if (outPath) *outPath = path;
    else free(path);
    return 1;
}

static void writeOut(const char *path, const char *text) { writeOutB(path, (const unsigned char *)text, strlen(text)); }

static const Out *outOf(const char *path) {
    for (int i = 0; i < nouts; i++)
        if (!strcmp(outs[i].path, path)) return &outs[i];
    return NULL;
}

const unsigned char *jb_out_bytes(const char *path, size_t *len) {
    const Out *o = outOf(path);
    if (!o) return NULL;
    *len = o->len;
    return (const unsigned char *)o->text;
}

/* 난독화 (jaw.exportFile · openFile): xorshift 키 · base64 · 뒤집기 · "JBX1" */
static void keyStream(unsigned char *k, size_t n) {
    uint32_t x = 0x6A62786Bu;
    for (size_t i = 0; i < n; i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        k[i] = (unsigned char)((x ^ (uint32_t)(i * 131)) & 255);
    }
}

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static char *obf(const char *t) {
    size_t n = strlen(t);
    unsigned char *k = jb_alloc(n + 1), *b = jb_alloc(n + 1);
    keyStream(k, n);
    for (size_t i = 0; i < n; i++) b[i] = (unsigned char)t[i] ^ k[i];
    size_t on = 4 * ((n + 2) / 3);
    char *o = jb_alloc(on + 5);
    size_t q = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = b[i] << 16 | (i + 1 < n ? b[i + 1] << 8 : 0) | (i + 2 < n ? b[i + 2] : 0);
        o[q++] = B64[v >> 18 & 63];
        o[q++] = B64[v >> 12 & 63];
        o[q++] = i + 1 < n ? B64[v >> 6 & 63] : '=';
        o[q++] = i + 2 < n ? B64[v & 63] : '=';
    }
    char *r = jb_alloc(on + 5);
    memcpy(r, "JBX1", 4);
    for (size_t i = 0; i < q; i++) r[4 + i] = o[q - 1 - i];
    r[4 + q] = 0;
    free(k);
    free(b);
    free(o);
    return r;
}

static char *deobf(const char *t0) {
    while (*t0 == ' ' || *t0 == '\n' || *t0 == '\r' || *t0 == '\t') t0++;
    if (strncmp(t0, "JBX1", 4)) return jb_strdup(t0);
    char *s = jb_strdup(t0 + 4);
    size_t L = strlen(s);
    while (L && (s[L - 1] == ' ' || s[L - 1] == '\n' || s[L - 1] == '\r')) s[--L] = 0;
    for (size_t i = 0; i < L / 2; i++) {
        char c = s[i];
        s[i] = s[L - 1 - i];
        s[L - 1 - i] = c;
    }
    unsigned char *b = jb_alloc(L + 1);
    size_t n = 0;
    uint32_t acc = 0;
    int bits = 0;
    for (size_t i = 0; i < L; i++) {
        const char *p = strchr(B64, s[i]);
        if (!p || !s[i]) continue;
        acc = acc << 6 | (uint32_t)(p - B64);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            b[n++] = (unsigned char)(acc >> bits & 255);
        }
    }
    unsigned char *k = jb_alloc(n + 1);
    keyStream(k, n);
    for (size_t i = 0; i < n; i++) b[i] ^= k[i];
    b[n] = 0;
    free(k);
    free(s);
    return (char *)b;
}

static int needAsync(Node *c) {
    if (C.sync > 0)
        RT(c, "값을 돌려주는 함수 안에서는 기다리는 명령(wait · dis.waitF · moveObj … for · sendto)을 쓸 수 없습니다");
    return 1;
}

int rt_need_async(Node *c) { return needAsync(c); }

static double SLEEP_MIN = 0;

static int doSleep(double ms, Env *env, Node *c) {
    needAsync(c);
    double end = perf_now() + (ms > 0 ? (double)i32(ms) : 0), last = perf_now();
    int waited = 0;
    if (ms > 0 && (double)i32(ms) < 0) end = perf_now();
    for (;;) {
        if (env->tk && tk_dead(env->tk)) return S_DEAD;
        double now = perf_now();
        if (rt_frozen_env(env->tk, env)) end += now - last;
        last = now;
        double rem = end - perf_now();
        if (rem <= 0 && waited) break;
        double w = rem < 0 ? 0 : rem > 50 ? 50 : rem;
        if (w < SLEEP_MIN) w = SLEEP_MIN;
        rt_sleep_ms(w);
        waited = 1;
    }
    C.sliceT = rt_mono();
    return S_OK;
}

/* ---------- 클래스 (실행자) — 위치 · 형태 없는 오브젝트 (고스트) · 장면에 매이지 않음
 *   run belongClass("a", "b"){ } (또는 run 안 jaw.belongToClass("a");) = 그 클래스의 부품
 *   jaw.setClass("a") = 지금 시작 (이름당 하나) · jaw.hookClass("a") to ("obj") = 오브젝트마다 따로 하나 (파일 변수도
 *     따로) · 그 오브젝트가 있을 때만 존재
 *   jaw.runClass("a") = 부품 run 들을 함수처럼 지금 한 번씩 (이 run 안에서 차례로) */
typedef struct {
    const char *id, *hook;
    Tk *tk;
    int set;
} Cls;

static Cls *CLS;
static int NCLS;

static int clsHas(Node *r, const char *id) {
    if (r->k != N_RUN || !r->str || *r->str) return 0;
    for (int q = 0; q < r->args.n; q++)
        if (!strcmp(r->args.v[q]->str, id)) return 1;
    return 0;
}

static int clsKnown(const char *id) {
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i];
        for (int j = 0; j < m->ast.n; j++)
            if (clsHas(m->ast.v[j], id)) return 1;
    }
    return 0;
}

static Cls *clsOf(const char *id,
                  const char *hook) { /* (클래스, 후킹 오브젝트) 마다 하나 · hook NULL = setClass 의 것 */
    id = jb_in(id);
    if (hook) hook = jb_in(hook);
    for (int i = 0; i < NCLS; i++)
        if (CLS[i].id == id && CLS[i].hook == hook) return &CLS[i];
    CLS = jb_realloc(CLS, sizeof(Cls) * (NCLS + 1));
    memset(&CLS[NCLS], 0, sizeof(Cls));
    CLS[NCLS].id = id;
    CLS[NCLS].hook = hook;
    return &CLS[NCLS++];
}

static int clsLive(Cls *k) { return k->tk && !tk_dead(k->tk); }

static void clsStop(Cls *k) {
    if (k->tk) {
        k->tk->dead = 1;
        rt_sys(k->hook ? "⊖ 클래스 %s · %s" : "⊖ 클래스 %s", k->id, k->hook);
    }
    k->tk = NULL;
}

static void clsStart(Cls *k) {
    if (clsLive(k)) return;
    Tk *tk = jb_calloc(sizeof(Tk));
    if (k->hook) tk->scn = gfx_pip_scn();
    k->tk = tk;
    rt_sys(k->hook ? "⊕ 클래스 %s · %s" : "⊕ 클래스 %s", k->id, k->hook);
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i];
        int any = 0;
        for (int j = 0; j < m->ast.n; j++)
            if (clsHas(m->ast.v[j], k->id)) any = 1;
        if (!any) continue;
        Env *menv = env_new(NULL);
        menv->tk = tk; /* 파일 변수 = 클래스마다 따로 */
        if (k->hook) {
            menv->hasSelf = 1;
            menv->self = k->hook;
        } /* 후킹 = 그 오브젝트가 자기 자신 (obj. · "" id) */
        const char *prev = C.selfNow;
        C.selfNow = k->hook;
        rt_module_vars(m, menv);
        C.selfNow = prev;
        for (int j = 0; j < m->ast.n; j++) {
            Node *r = m->ast.v[j];
            if (!clsHas(r, k->id)) continue;
            Env *renv = rt_run_env(menv, r, m);
            env_add_run(menv, renv);
            RunArg *a = jb_alloc(sizeof *a);
            a->body = &r->body;
            a->env = renv;
            rt_spawn_now(extThread, a);
        }
    }
}

void rt_class_obj(const char *obj,
                  int alive) { /* gfx: 오브젝트가 생김 (1) · 지워짐 (0) → 그 오브젝트에 후킹된 클래스 */
    obj = jb_in(obj);
    for (int i = 0; i < NCLS; i++) {
        Cls *k = &CLS[i];
        if (k->hook != obj) continue;
        if (alive) clsStart(k);
        else clsStop(k);
    }
}

/* jaw.runClass — 부품 run 들을 이 스레드에서 차례로 (파일 변수는 이번 한 번만) */
static int clsRunNow(const char *id, Env *env) {
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i];
        Env *menv = NULL;
        for (int j = 0; j < m->ast.n; j++) {
            Node *r = m->ast.v[j];
            if (!clsHas(r, id)) continue;
            if (!menv) {
                menv = env_new(NULL);
                menv->tk = env->tk;
                rt_module_vars(m, menv);
            }
            Env *renv = rt_run_env(menv, r, m);
            int s = rt_run_body_thread(&r->body, renv);
            if (s == S_DEAD || (env->tk && tk_dead(env->tk))) return S_DEAD;
        }
    }
    return S_OK;
}

int rt_peer_sleep(double ms, Env *env, Node *c) { return doSleep(ms, env, c); }
