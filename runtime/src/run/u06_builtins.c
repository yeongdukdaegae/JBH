/* run/u06_builtins.c — jawbreaker · 리스트 명령 (파일 · 잠 · jaw_call)
 * run.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- jawbreaker · 리스트 명령 ---------- */
static Out *outs; static int nouts;
static struct { const char *id; Value v; } *jsons; static int njsons;
static const char *outText(const char *path) { for (int i = 0; i < nouts; i++) if (!strcmp(outs[i].path, path)) return outs[i].text; return NULL; }
int rt_file_exists(const char *path) {
    if (outText(path) || proj_file(path)) return 1;
    size_t L = strlen(path);
    for (int i = 0; i < nouts; i++) if (!strncmp(outs[i].path, path, L) && outs[i].path[L] == '/') return 1;
    for (int i = 0; i < P.nfiles; i++) if (!strncmp(P.files[i].path, path, L) && P.files[i].path[L] == '/') return 1;
    return 0;
}
static int jsonPathOk(const char *p) {   /* ^([\p{L}\p{N}_-]+/)*[\p{L}\p{N}_-]+\.json$ */
    size_t L = strlen(p); if (L < 6 || strcmp(p + L - 5, ".json")) return 0;
    const char *seg = p;
    for (const char *q = p; ; q++) {
        if (*q == '/' || q == p + L - 5) {
            if (q == seg) return 0;
            if (q == p + L - 5) break;
            seg = q + 1; continue;
        }
        unsigned char c = (unsigned char)*q;
        if (!(c == '_' || c == '-' || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0x80)) return 0;
    }
    return 1;
}
/* jaw.overWriteFile 로 쓸 수 없는 프로젝트 경로 (코드 · 프로젝트 파일 · 사용자 라이브러리) — 편집기의 noWritePath 와 같음 */
/* jaw.openExFile 로 연 바깥 파일 (EXE = 전체 경로 · HTML = 파일 이름) — jaw.updateExFile 이 다시 씀 · jaw.exFile */
static char *XF_PATH;
/* 파일 종류 검사 — 확장자가 목록에 있어야 하고, 앞 바이트를 아는 종류는 내용도 맞아야 함 · NULL = 맞음 · 아니면 실제 종류 ("" = 모름) */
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
    static const char *K[] = {"png","jpg","gif","bmp","webp","wav","mp3","ogg","pdf","zip",NULL};
    static const char *Z[] = {"docx","xlsx","pptx","odt","ods","odp","epub",NULL};
    if (!strcasecmp(e, "jpeg")) return "jpg";
    for (int i = 0; K[i]; i++) if (!strcasecmp(e, K[i])) return K[i];
    for (int i = 0; Z[i]; i++) if (!strcasecmp(e, Z[i])) return "zip";
    return "";
}
/* 내용이 m 종류일 때 목록 (png|docx …) 에서 그 내용에 맞는 첫 확장자 — 없으면 m (저장 창을 띄우기 전 검사용) */
static const char *xfFitExt(const char *exts, const char *m, char *buf, size_t bn) {
    const char *q = exts ? exts : "";
    while (*q) { while (*q == '|' || *q == ' ' || *q == '*' || *q == '.') q++; const char *e0 = q; while (*q && *q != '|' && *q != ' ') q++;
        size_t L = (size_t)(q - e0); if (!L || L >= bn) continue;
        memcpy(buf, e0, L); buf[L] = 0; if (!strcasecmp(xfExpect(buf), m)) return buf; }
    return m;
}
static char *xfCheck(const char *exts, const char *name, const unsigned char *b, size_t n) {   /* NULL = 맞음 · 아니면 오류 글 */
    const char *dot = strrchr(name, '.'), *sl = strrchr(name, '/'), *bs = strrchr(name, '\\');
    if (sl && dot < sl) dot = NULL; if (bs && dot < bs) dot = NULL;
    char ext[32] = ""; if (dot) snprintf(ext, sizeof ext, "%s", dot + 1);
    const char *q = exts ? exts : ""; int inList = !*q;   /* 종류를 주지 않았으면 확장자와 내용만 맞춰 봄 */
    while (*q) { while (*q == '|' || *q == ' ' || *q == '*' || *q == '.') q++; const char *e0 = q; while (*q && *q != '|' && *q != ' ') q++;
        size_t L = (size_t)(q - e0); if (!L) continue;
        char e[32]; snprintf(e, sizeof e, "%.*s", (int)(L < 31 ? L : 31), e0);
        if (!strcasecmp(e, ext) || ((!strcasecmp(e, "jpg") || !strcasecmp(e, "jpeg")) && (!strcasecmp(ext, "jpg") || !strcasecmp(ext, "jpeg")))) inList = 1; }
    if (!inList) return jb_fmt("'%s' 은(는) 고를 수 있는 종류 (%s) 가 아닙니다", name, exts);
    const char *m = xfMagic(b, n);
    if (!strcasecmp(ext, "json")) { Value t; char *z = jb_alloc(n + 1); memcpy(z, b, n); z[n] = 0; int ok = json_parse(z, &t); free(z); if (ok == 1) v_free(&t); if (!ok) return jb_fmt("'%s' 은(는) 올바른 JSON 이 아닙니다", name); return NULL; }
    const char *want = xfExpect(ext);
    if (*want) { int same = !strcasecmp(m, want);
        if (!same) return *m ? jb_fmt("'%s' 은(는) 확장자는 %s 이지만 내용은 %s 파일입니다", name, ext, m) : jb_fmt("'%s' 은(는) 확장자는 %s 이지만 내용이 %s 파일이 아닙니다", name, ext, ext); }
    return NULL;
}
const char *jb_exfile(void) { return XF_PATH ? XF_PATH : ""; }
#ifdef JB_WASM
__attribute__((import_module("jbw"), import_name("xf_open"))) void jbw_xf_open(const char *exts);
__attribute__((import_module("jbw"), import_name("xf_state"))) int jbw_xf_state(void);   /* -1 기다림 · 0 취소 · 1 골랐음 */
__attribute__((import_module("jbw"), import_name("xf_size"))) int jbw_xf_size(void);
__attribute__((import_module("jbw"), import_name("xf_read"))) void jbw_xf_read(void *buf);
__attribute__((import_module("jbw"), import_name("xf_name"))) char *jbw_xf_name(void);
__attribute__((import_module("jbw"), import_name("xf_save"))) void jbw_xf_save(const void *buf, int n, const char *exts);   /* 저장 창 → xf_state 1 저장 · 2 내려받음 · 0 취소 */
__attribute__((import_module("jbw"), import_name("xf_write"))) int jbw_xf_write(const void *buf, int n);   /* 1 = 파일에 씀 · 2 = 내려받음 · 0 = 못 씀 */
#endif
static int noWritePath(const char *p) {
    if (!p || !strncmp(p, "ext/", 4)) return 1;
    const char *x = strrchr(p, '.'); if (!x || strchr(x, '/')) return 0;
    return !strcasecmp(x, ".jb") || !strcasecmp(x, ".jbl") || !strcasecmp(x, ".jbs") || !strcasecmp(x, ".jbx");
}
static int writeOutB(const char *path, const unsigned char *b, size_t n) {   /* 1 = 파일에 씀 */
    jwst_touched(path);
    int k = -1; for (int i = 0; i < nouts; i++) if (!strcmp(outs[i].path, path)) k = i;
    if (k < 0) { outs = jb_realloc(outs, sizeof(Out) * (nouts + 1)); k = nouts++; outs[k].path = jb_strdup(path); outs[k].text = NULL; }
    free(outs[k].text); outs[k].text = jb_alloc(n + 1); if (n) memcpy(outs[k].text, b, n); outs[k].text[n] = 0; outs[k].len = n;
    char *full = jb_fmt("%s/%s", P.root, path);
    for (char *q = full + strlen(P.root) + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(full, 0755); *q = '/'; }
    FILE *f = fopen(full, "wb"); int ok = 0; if (f) { ok = fwrite(b, 1, n, f) == n; ok &= fclose(f) == 0; }
    free(full); return ok;
}
int jb_write_proj(const char *raw, const char *from, const unsigned char *b, size_t n, char **outPath) {
    char *path = path_resolve(raw, from); if (!path || noWritePath(path)) { free(path); return 0; }
    writeOutB(path, b, n); if (outPath) *outPath = path; else free(path); return 1;
}
static void writeOut(const char *path, const char *text) { writeOutB(path, (const unsigned char *)text, strlen(text)); }
static const Out *outOf(const char *path) { for (int i = 0; i < nouts; i++) if (!strcmp(outs[i].path, path)) return &outs[i]; return NULL; }
/* 다른 파일 (neuron.c 의 CSV) 에서 쓰는 출입구 — 이번 실행에서 쓴 것 → 프로젝트 파일 차례로 읽음 · 쓰기는 overWriteFile 과 같은 규칙 */
const char *rt_read_text(const char *path) { const char *t = outText(path); return t ? t : proj_text(path); }
int rt_write_text(const char *path, const char *text) { if (noWritePath(path)) return 0; writeOut(path, text); return 1; }
const unsigned char *rt_read_bytes(const char *path, size_t *len) { const Out *o = outOf(path); if (o) { *len = o->len; return (const unsigned char *)o->text; } return jbxPath(path) ? NULL : proj_bytes(path, len); }
const unsigned char *jb_out_bytes(const char *path, size_t *len) { const Out *o = outOf(path); if (!o) return NULL; *len = o->len; return (const unsigned char *)o->text; }
/* 큰 파일을 조금씩: "이름.part" 에 쓰고 다 쓰면 이름을 바꿈 (멈춰도 반쪽 파일이 남지 않음) · 디스크에 쓸 수 없으면 메모리에 모아 writeOutB */
struct OutF { char *path, *full, *part; FILE *f; char *b; size_t n, cap, all; int bad; };
void proj_disk(const char *path, size_t len);
static OutF *OUT1;   /* 쓰는 중인 것 — 오류로 멈추면 .part 를 지움 */
static void outDrop(void) { if (OUT1 && OUT1->f) { fclose(OUT1->f); OUT1->f = NULL; remove(OUT1->part); } OUT1 = NULL; }
OutF *rt_out_open(const char *path) {
    if (noWritePath(path)) return NULL;
    static int reg; if (!reg) { reg = 1; atexit(outDrop); } outDrop();
    OutF *o = jb_calloc(sizeof *o); o->path = jb_strdup(path);
#ifndef JB_WASM
    o->full = jb_fmt("%s/%s", P.root, path); o->part = jb_fmt("%s.part", o->full);
    for (char *q = o->full + strlen(P.root) + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(o->full, 0755); *q = '/'; }
    o->f = fopen(o->part, "wb");
#endif
    return OUT1 = o;
}
void rt_out_put(OutF *o, const char *b, size_t n) {
    o->all += n; if (o->f) { if (fwrite(b, 1, n, o->f) != n) o->bad = 1; return; }
    if (o->n + n + 1 > o->cap) { o->cap = (o->n + n + 1) * 2; o->b = jb_realloc(o->b, o->cap); } memcpy(o->b + o->n, b, n); o->n += n; o->b[o->n] = 0;
}
int rt_out_done(OutF *o) {   /* 1 = 됨 */
    int ok = 1; OUT1 = NULL;
    if (o->f) {
        ok = fclose(o->f) == 0 && !o->bad;
        if (ok) { jwst_touched(o->path); remove(o->full); ok = rename(o->part, o->full) == 0; }
        if (!ok) remove(o->part);
        else { for (int i = 0; i < nouts; i++) if (!strcmp(outs[i].path, o->path)) { free(outs[i].path); free(outs[i].text); outs[i] = outs[--nouts]; break; } proj_disk(o->path, o->all); }
    } else writeOutB(o->path, (const unsigned char *)(o->b ? o->b : ""), o->n);
    free(o->path); free(o->full); free(o->part); free(o->b); free(o); return ok;
}
/* 난독화 (jaw.exportFile · openFile): xorshift 키 · base64 · 뒤집기 · "JBX1" */
static void keyStream(unsigned char *k, size_t n) { uint32_t x = 0x6A62786Bu; for (size_t i = 0; i < n; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; k[i] = (unsigned char)((x ^ (uint32_t)(i * 131)) & 255); } }
static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static char *obf(const char *t) {
    size_t n = strlen(t); unsigned char *k = jb_alloc(n + 1), *b = jb_alloc(n + 1); keyStream(k, n);
    for (size_t i = 0; i < n; i++) b[i] = (unsigned char)t[i] ^ k[i];
    size_t on = 4 * ((n + 2) / 3); char *o = jb_alloc(on + 5); size_t q = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = b[i] << 16 | (i + 1 < n ? b[i+1] << 8 : 0) | (i + 2 < n ? b[i+2] : 0);
        o[q++] = B64[v >> 18 & 63]; o[q++] = B64[v >> 12 & 63]; o[q++] = i + 1 < n ? B64[v >> 6 & 63] : '='; o[q++] = i + 2 < n ? B64[v & 63] : '=';
    }
    char *r = jb_alloc(on + 5); memcpy(r, "JBX1", 4); for (size_t i = 0; i < q; i++) r[4 + i] = o[q - 1 - i]; r[4 + q] = 0;
    free(k); free(b); free(o); return r;
}
static char *deobf(const char *t0) {
    while (*t0 == ' ' || *t0 == '\n' || *t0 == '\r' || *t0 == '\t') t0++;
    if (strncmp(t0, "JBX1", 4)) return jb_strdup(t0);
    char *s = jb_strdup(t0 + 4); size_t L = strlen(s); while (L && (s[L-1] == ' ' || s[L-1] == '\n' || s[L-1] == '\r')) s[--L] = 0;
    for (size_t i = 0; i < L / 2; i++) { char c = s[i]; s[i] = s[L-1-i]; s[L-1-i] = c; }
    unsigned char *b = jb_alloc(L + 1); size_t n = 0; uint32_t acc = 0; int bits = 0;
    for (size_t i = 0; i < L; i++) { const char *p = strchr(B64, s[i]); if (!p || !s[i]) continue; acc = acc << 6 | (uint32_t)(p - B64); bits += 6; if (bits >= 8) { bits -= 8; b[n++] = (unsigned char)(acc >> bits & 255); } }
    unsigned char *k = jb_alloc(n + 1); keyStream(k, n);
    for (size_t i = 0; i < n; i++) b[i] ^= k[i];
    b[n] = 0; free(k); free(s); return (char *)b;
}
static int needAsync(Node *c) {
    if (C.sync > 0) RT(c, "값을 돌려주는 함수 안에서는 기다리는 명령(wait · dis.waitF · moveObj … for · sendto)을 쓸 수 없습니다");
    return 1;
}
int rt_need_async(Node *c) { return needAsync(c); }
static char *conLine(void) {   /* 표준 입력에서 한 줄 (줄 끝 글자는 뗌) · 입력이 없으면 "" — Windows 콘솔 창은 UTF-16 으로 읽어 한글이 깨지지 않게 */
#ifdef JB_WASM
    return jb_strdup("");
#else
#ifdef _WIN32
    static char *acc; HANDLE h = GetStdHandle(STD_INPUT_HANDLE); DWORD md;
    if (h && h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &md)) {
        if (!acc) acc = jb_strdup("");
        for (;;) {
            char *nl = strchr(acc, '\n');
            if (nl) { *nl = 0; size_t L = strlen(acc); if (L && acc[L - 1] == '\r') acc[L - 1] = 0; char *line = jb_strdup(acc), *rest = jb_strdup(nl + 1); free(acc); acc = rest; return line; }
            wchar_t wb[1024]; DWORD got = 0; if (!ReadConsoleW(h, wb, 1023, &got, NULL) || !got) { char *line = acc; acc = NULL; return line; }
            if (wb[0] == 0x1A && !*acc) return jb_strdup("");   /* Ctrl+Z = 입력 끝 (콘솔에서는 글자로 들어옴) */
            wb[got] = 0; int k = WideCharToMultiByte(CP_UTF8, 0, wb, -1, NULL, 0, NULL, NULL); char *u = jb_alloc((size_t)k + 1); WideCharToMultiByte(CP_UTF8, 0, wb, -1, u, k, NULL, NULL); u[k] = 0;
            char *j = jb_fmt("%s%s", acc, u); free(acc); free(u); acc = j;
        }
    }
#endif
    size_t cap = 256, n = 0; char *b = jb_alloc(cap); int ch;
    while ((ch = getc(stdin)) != EOF && ch != '\n') { if (n + 2 > cap) b = jb_realloc(b, cap *= 2); b[n++] = (char)ch; }
    while (n && b[n - 1] == '\r') n--; b[n] = 0; return b;
#endif
}
static double SLEEP_MIN = 0;
static int doSleep(double ms, Env *env, Node *c) {
    needAsync(c);
    double end = perf_now() + (ms > 0 ? (double)i32(ms) : 0), last = perf_now(); int waited = 0;
    if (ms > 0 && (double)i32(ms) < 0) end = perf_now();
    for (;;) {
        if (env->tk && tk_dead(env->tk)) return S_DEAD;
        double now = perf_now(); if (rt_frozen_env(env->tk, env)) end += now - last; last = now;
        double rem = end - perf_now(); if (rem <= 0 && waited) break;
        double w = rem < 0 ? 0 : rem > 50 ? 50 : rem; if (w < SLEEP_MIN) w = SLEEP_MIN;
        rt_sleep_ms(w); waited = 1;
    }
    C.sliceT = rt_mono();
    return S_OK;
}
/* ---------- 클래스 (실행자) — 위치 · 형태 없는 오브젝트 (고스트) · 장면에 매이지 않음
 *   run belongClass("a", "b"){ } (또는 run 안 jaw.belongToClass("a");) = 그 클래스의 부품
 *   jaw.setClass("a") = 지금 시작 (이름당 하나) · jaw.hookClass("a") to ("obj") = 오브젝트마다 따로 하나 (파일 변수도 따로) · 그 오브젝트가 있을 때만 존재
 *   jaw.runClass("a") = 부품 run 들을 함수처럼 지금 한 번씩 (이 run 안에서 차례로) */
typedef struct { const char *id, *hook; Tk *tk; int set; } Cls;
static Cls *CLS; static int NCLS;
static int clsHas(Node *r, const char *id) { if (r->k != N_RUN || !r->str || *r->str) return 0; for (int q = 0; q < r->args.n; q++) if (!strcmp(r->args.v[q]->str, id)) return 1; return 0; }
static int clsKnown(const char *id) { for (int i = 0; i < P.ntasks; i++) { Module *m = P.tasks[i]; for (int j = 0; j < m->ast.n; j++) if (clsHas(m->ast.v[j], id)) return 1; } return 0; }
static Cls *clsOf(const char *id, const char *hook) {   /* (클래스, 후킹 오브젝트) 마다 하나 · hook NULL = setClass 의 것 */
    id = jb_in(id); if (hook) hook = jb_in(hook);
    for (int i = 0; i < NCLS; i++) if (CLS[i].id == id && CLS[i].hook == hook) return &CLS[i];
    CLS = jb_realloc(CLS, sizeof(Cls) * (NCLS + 1)); memset(&CLS[NCLS], 0, sizeof(Cls)); CLS[NCLS].id = id; CLS[NCLS].hook = hook; return &CLS[NCLS++];
}
static int clsLive(Cls *k) { return k->tk && !tk_dead(k->tk); }
static void clsStop(Cls *k) { if (k->tk) { k->tk->dead = 1; rt_sys(k->hook ? "⊖ 클래스 %s · %s" : "⊖ 클래스 %s", k->id, k->hook); } k->tk = NULL; }
static void clsStart(Cls *k) {
    if (clsLive(k)) return;
    Tk *tk = jb_calloc(sizeof(Tk)); if (k->hook) tk->scn = gfx_pip_scn(); k->tk = tk; rt_sys(k->hook ? "⊕ 클래스 %s · %s" : "⊕ 클래스 %s", k->id, k->hook);
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i]; int any = 0; for (int j = 0; j < m->ast.n; j++) if (clsHas(m->ast.v[j], k->id)) any = 1;
        if (!any) continue;
        Env *menv = env_new(NULL); menv->tk = tk;   /* 파일 변수 = 클래스마다 따로 */
        if (k->hook) { menv->hasSelf = 1; menv->self = k->hook; }   /* 후킹 = 그 오브젝트가 자기 자신 (obj. · "" id) */
        const char *prev = C.selfNow; C.selfNow = k->hook; rt_module_vars(m, menv); C.selfNow = prev;
        for (int j = 0; j < m->ast.n; j++) {
            Node *r = m->ast.v[j]; if (!clsHas(r, k->id)) continue;
            Env *renv = rt_run_env(menv, r, m); env_add_run(menv, renv);
            RunArg *a = jb_alloc(sizeof *a); a->body = &r->body; a->env = renv; rt_spawn_now(extThread, a);
        }
    }
}
void rt_class_obj(const char *obj, int alive) {   /* gfx: 오브젝트가 생김 (1) · 지워짐 (0) → 그 오브젝트에 후킹된 클래스 */
    obj = jb_in(obj); for (int i = 0; i < NCLS; i++) { Cls *k = &CLS[i]; if (k->hook != obj) continue; if (alive) clsStart(k); else clsStop(k); }
}
static int clsRunNow(const char *id, Env *env) {   /* jaw.runClass — 부품 run 들을 이 스레드에서 차례로 (파일 변수는 이번 한 번만) */
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i]; Env *menv = NULL;
        for (int j = 0; j < m->ast.n; j++) {
            Node *r = m->ast.v[j]; if (!clsHas(r, id)) continue;
            if (!menv) { menv = env_new(NULL); menv->tk = env->tk; rt_module_vars(m, menv); }
            Env *renv = rt_run_env(menv, r, m);
            int s = rt_run_body_thread(&r->body, renv);
            if (s == S_DEAD || (env->tk && tk_dead(env->tk))) return S_DEAD;
        }
    }
    return S_OK;
}
int rt_peer_sleep(double ms, Env *env, Node *c) { return doSleep(ms, env, c); }
int jaw_call(Node *c, Env *env) {
    C.selfNow = env_self(env);
    const char *n = c->name;
    if (c->store) { int st = S_OK; if (store_stmt(c, env, &st)) return S_OK; }   /* Use Store call db; */
    if (c->avm) { int st = S_OK; if (avm_stmt(c, env, &st)) return S_OK; RT(c, "advMath 에 '%s' 명령어가 없습니다", n); }   /* Use advMath call avM; (advmath.c) */
    if (c->nn) { int st = S_OK; if (nn_stmt(c, env, &st)) return S_OK; RT(c, "Neuron 에 '%s' 명령어가 없습니다", n); }   /* Use Neuron call nn; (neuron.c) */
    if (c->nup) { int st = S_OK; if (nup_stmt(c, env, &st)) return S_OK; RT(c, "NeuronPlus 에 '%s' 명령어가 없습니다", n); }   /* Use NeuronPlus call nup; (nplus.c) */
    if (c->npp) { int st = S_OK; if (npp_stmt(c, env, &st)) return S_OK; RT(c, "NeuronPP 에 '%s' 명령어가 없습니다", n); }   /* Use NeuronPP call npp; (text/write.c) */
    if (c->page) { int st = S_OK; if (page_stmt(c, env, &st)) return S_OK; }   /* Use PageJaw call pj; */
    if (c->lm) { int st = S_OK; if (lm_stmt(c, env, &st)) return st; RT(c, "Locmitt 에 '%s' 명령어가 없습니다", n); }   /* Use Locmitt call lm; (locmitt.c) */
    if (c->target == M_JAW) {   /* break() · return() 은 아래의 긴 이름 비교를 거치지 않음 (뜻은 아래와 같음) */
        if (!c->jawJump) c->jawJump = !strcmp(n, "break") ? 1 : !strcmp(n, "return") ? 2 : 3;
        if (c->jawJump < 3) {
            if (c->ret) { C.ret = dcoD(chkd(ev(c->args.v[0], env), c->args.v[0]), c->retTy, c->retDims); return S_RET; }
            C.jump = c->jump; return c->jawJump == 1 ? S_BREAK : S_CONT;
        }
    }
    if (c->target == M_JAW && !c->notPeer) { int st; if (peer_stmt(c, env, &st)) return st; c->notPeer = 1; }   /* 밖의 프로그램 (백엔드) */
    if (c->target == M_LIST) {
        Value *L = ev_refw(c->lnode, env);
        if (!strcmp(n, "add")) { Value v = v_own(chkd(ev(c->args.v[0], env), c->args.v[0])); L = ev_refw(c->lnode, env); l_mut(L); list_push(L->u.l, v); return S_OK; }
        if (!strcmp(n, "insert")) {
            double i = chkd(ev(c->args.v[0], env), c->args.v[0]).u.n; L = ev_refw(c->lnode, env);
            int k = lix(i, L->u.l, c, 1);
            Value v = v_own(chkd(ev(c->args.v[1], env), c->args.v[1])); L = ev_refw(c->lnode, env);
            l_mut(L); list_push(L->u.l, v_num(0)); if (k > L->u.l->n - 1) k = L->u.l->n - 1;
            memmove(&L->u.l->items[k + 1], &L->u.l->items[k], sizeof(Value) * (L->u.l->n - 1 - k)); L->u.l->items[k] = v;
            return S_OK;
        }
        if (!strcmp(n, "remove")) {
            double i = chkd(ev(c->args.v[0], env), c->args.v[0]).u.n; L = ev_refw(c->lnode, env);
            int k = lix(i, L->u.l, c, 0);
            l_mut(L); v_free(&L->u.l->items[k]); memmove(&L->u.l->items[k], &L->u.l->items[k + 1], sizeof(Value) * (L->u.l->n - 1 - k)); L->u.l->n--;
            return S_OK;
        }
        if (!strcmp(n, "clear")) { l_mut(L); for (int i = 0; i < L->u.l->n; i++) v_free(&L->u.l->items[i]); L->u.l->n = 0; return S_OK; }
        return S_OK;
    }
    if (!strcmp(n, "log") || !strcmp(n, "print")) {
        Value *r = ev_ref(c->args.v[0], env); char *s;
        if (r && !c->args.v[0]->chk) s = fmt_val(*r, c->args.v[0]->ty);
        else { Value v = chkd(ev(c->args.v[0], env), c->args.v[0]); s = fmt_val(v, c->args.v[0]->ty); v_free(&v); }
        if (strchr(s, 0x1d)) { char *t = jb_link_term(s); free(s); s = t; }   /* 링크 [[…]] → 터미널 링크 (OSC 8) + 색 */
        { size_t L = strlen(s); char *o = jb_alloc(L + 1); memcpy(o, s, L); o[L] = '\n'; gil_unlock(); fwrite(o, 1, L + 1, stdout); fflush(stdout); gil_lock(); free(o); }   /* 줄과 줄바꿈을 한 번에 (다른 스레드 · C 라이브러리 출력이 사이에 끼지 않게) */
        free(s); return S_OK;
    }
    if (!strcmp(n, "setVarHouse")) {   /* 이 공유 버퍼를 변수 집으로 (한 번만 · 같은 버퍼는 다시 써도 됨) */
        Value v = chkd(ev(c->args.v[0], env), c->args.v[0]);
        if (v.k != V_DATA || !v.u.dt->shared) { v_free(&v); RT(c, "setVarHouse 에는 공유 버퍼 (jaw.share 로 만든 data) 만 넣습니다 — 일반 data 는 자리가 바뀔 수 있어 C · 파이썬과 나눌 수 없습니다"); }
        if (HOUSE && HOUSE != v.u.dt) { v_free(&v); RT(c, "변수 집은 하나만 씁니다 — 이미 다른 공유 버퍼가 집입니다"); }
        if (!HOUSE) { HOUSE = v.u.dt; HOUSE->rc++; }
        v_free(&v); return S_OK;
    }
    if (!strcmp(n, "wait")) { double ms = chkd(ev(c->args.v[0], env), c->args.v[0]).u.n; return doSleep(ms, env, c); }
    if (!strcmp(n, "keyClick") || !strcmp(n, "keyPush") || !strcmp(n, "keyRlse")) {
        char *k = evs(c->args.v[0], env); char kb[64]; key_canon(k, kb, sizeof kb); free(k);
        if (!*kb) RT(c->args.v[0], "키 이름이 비어 있습니다");
        extern void in_virtual_key(const char *k, int mode);
        in_virtual_key(kb, !strcmp(n, "keyClick") ? 0 : !strcmp(n, "keyPush") ? 1 : 2);
        return S_OK;
    }
    if (c->target == M_JAW && strlen(n) > 4 && !strcmp(n + strlen(n) - 4, "JWST")) return jwst_stmt(c, env);   /* jwst.c */
    if (!strcmp(n, "setJson")) {
        char *id = evs(c->args.v[0], env);
        if (!*id) RT(c->args.v[0], "JSON id 가 비어 있습니다");
        Value v = ev(c->args.v[1], env); const char *iid = jb_in(id); free(id);
        for (int i = 0; i < njsons; i++) if (jsons[i].id == iid) { v_free(&jsons[i].v); jsons[i].v = v; return S_OK; }
        jsons = jb_realloc(jsons, sizeof(*jsons) * (njsons + 1)); jsons[njsons].id = iid; jsons[njsons].v = v; njsons++;
        return S_OK;
    }
    if (!strcmp(n, "genJson")) {
        char *raw = evs(c->args.v[0], env), *id = evs(c->args.v[1], env), *path = path_resolve(raw, c->file);
        if (!path || !jsonPathOk(path)) RT(c->args.v[0], "genJson 의 경로는 이름.json 형태여야 합니다 (폴더/이름.json 가능 · 받은 값: \"%s\")", raw);
        const char *iid = jb_in(id); int k = -1; for (int i = 0; i < njsons; i++) if (jsons[i].id == iid) k = i;
        if (k < 0) RT(c->args.v[1], "JSON '%s' 이(가) 없습니다 (먼저 jaw.setJson(\"%s\", 값);)", id, id);
        char *txt = json_of(jsons[k].v); writeOut(path, txt); free(txt);
        rt_sys("💾 %s ← JSON '%s'", path, id);
        free(raw); free(id); free(path); return S_OK;
    }
    if (!strcmp(n, "exportFile")) {
        char *raw = evs(c->args.v[0], env), *name = evs(c->args.v[1], env), *path = path_resolve(raw, c->file);
        if (!*name) { free(name); name = jb_strdup("file.jbx"); }
        if (!path || !jsonPathOk(path)) RT(c->args.v[0], "exportFile 의 경로는 이름.json 형태여야 합니다 (받은 값: \"%s\")", raw);
        const char *txt = outText(path); if (!txt) txt = proj_text(path);
        if (!txt) RT(c->args.v[0], "프로젝트에 '%s' 파일이 없습니다", path);
        char *o = obf(txt);
        const char *b = strrchr(name, '/'); b = b ? b + 1 : name;   /* 내려받기 = 지금 폴더에 그 이름으로 */
#ifndef JB_WASM
        /* 저장 창 (취소하면 저장 안 함 · 리눅스에서 고르기 창이 없으면 지금 폴더에 그 이름으로) */
        char sp[4096]; gil_unlock(); int picked = jb_win_pick(1, b, sp, sizeof sp); gil_lock();
        if (!picked) { rt_sys("📤 %s 저장 취소", b); free(o); free(raw); free(name); free(path); return S_OK; }
        if (picked > 0) b = sp;
#endif
        FILE *f = fopen(b, "wb"); if (f) { fputs(o, f); fclose(f); }
        rt_sys("📤 %s → %s (난독화)", path, b);
        free(o); free(raw); free(name); free(path); return S_OK;
    }
    if (!strcmp(n, "copyFileData")) {   /* jaw.copyFileData("경로") as ("data 변수") — 프로젝트 파일의 바이트 (이번 실행에서 쓴 것도) */
        char *raw = evs(c->args.v[0], env); Value d;
        {
            char *path = path_resolve(raw, c->file); int ok = path && !jbxPath(path);
            const Out *o = ok ? outOf(path) : NULL; size_t n = 0; const unsigned char *b = NULL;
            if (o) d = v_data((const unsigned char *)o->text, o->len);
            else if (ok && (b = proj_bytes(path, &n))) d = v_data(b, n);
            else RT(c->args.v[0], "프로젝트에 '%s' 파일이 없습니다", path ? path : raw);
            free(path);
        }
        Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = d;
        free(raw); return S_OK;
    }
    if (!strcmp(n, "setInfinite")) {   /* 검사기가 선언부터 무한 자릿수로 정함 — 여기서는 그 칸을 확인 (값이 이미 보통 int 면 바꿈) */
        Slot *sl = slot_of(c->jinfo, c->jname, env, c);
        if (!sl->inf) { Big *b = bOf(sl->v, c); v_free(&sl->v); sl->v = bVal(b); sl->inf = 1; }
        return S_OK;
    }
    if (!strcmp(n, "setMatrixRow") || !strcmp(n, "setMatrixColumn")) {   /* 행렬 크기 바꾸기 — 줄이면 잘린 칸은 사라짐 · 늘리면 새 칸은 0 */
        int col = n[9] == 'C'; double k = evn(c->args.v[0], env);
        if (!(k >= 0 && k <= 100000)) RT(c->args.v[0], "%s 수는 0 ~ 100000 입니다 (받은 값: %g)", col ? "열" : "행", k);
        Slot *sl = slot_of(c->jinfo, c->jname, env, c);
        if (sl->v.k != V_MAT) RT(c, "'%s' 은(는) 행렬이 아닙니다", c->jname);
        Mat *o = sl->v.u.m; int r = col ? o->r : (int)k, cc = col ? (int)k : o->c;
        if ((double)(r > 0 ? r : 0) * (cc > 0 ? cc : 0) > 100000) RT(c, "행렬이 너무 큽니다 (성분 100000개까지 · matrix[%d, %d])", r, cc);
        Value nv = v_mat(r, cc);
        for (int i = 0; i < r && i < o->r; i++) for (int j = 0; j < cc && j < o->c; j++) nv.u.m->d[i * cc + j] = o->d[i * o->c + j];
        v_free(&sl->v); sl->v = nv; return S_OK;
    }
    if (!strcmp(n, "overWriteFile")) {   /* jaw.overWriteFile(값, "경로") — 값의 바이트로 덮어씀 (genJson 과 같은 곳) */
        Value t = ev(c->args.v[0], env), v = to_data(t); v_free(&t); char *raw = evs(c->args.v[1], env);
        char *path = path_resolve(raw, c->file);
        if (noWritePath(path))
            RT(c->args.v[1], "overWriteFile 로 쓸 수 없는 경로입니다 — 코드 (.jb · .jbl) · project.jbs · 라이브러리 (.jbx) 는 안 됨 (받은 값: \"%s\")", raw);
        writeOutB(path, v.u.dt->b, v.u.dt->n);
        rt_sys("💾 %s ← %zu B", path, v.u.dt->n);
        v_free(&v); free(raw); free(path); return S_OK;
    }
    if (!strcmp(n, "openExFile")) {   /* jaw.openExFile("png|jpg") as ("v") = 고르는 창 · jaw.openExFile("C:/a.txt") as ("v") = 그 경로 (EXE) */
        char *raw = evs(c->args.v[0], env); int isPath = raw[0] != '*' && (strpbrk(raw, "/\\") || (strchr(raw, '.') && !strchr(raw, '|')));
        unsigned char *b = NULL; size_t bn = 0; char *nm = NULL;
#ifdef JB_WASM
        if (isPath) RT(c->args.v[0], "HTML · APK 에서는 경로로 열 수 없습니다 — jaw.openExFile(\"png|jpg\") 처럼 종류를 주면 고르는 창이 뜹니다 (받은 값: \"%s\")", raw);
        needAsync(c);
        extern int rt_peer_sleep(double ms, Env *env, Node *c);
        jbw_xf_open(raw); int xs;
        while ((xs = jbw_xf_state()) < 0) { int r = rt_peer_sleep(16, env, c); if (r != S_OK) { free(raw); return r; } }
        if (xs == 1) { bn = (size_t)jbw_xf_size(); b = jb_alloc(bn + 1); jbw_xf_read(b); b[bn] = 0; nm = jbw_xf_name(); }
#else
        char line[4096] = "";
        if (isPath) snprintf(line, sizeof line, "%s", raw);
        else {
            needAsync(c);
            const char *envp = getenv("JB_OPEN_FILE");
            if (envp) snprintf(line, sizeof line, "%s", envp);
            else { gil_unlock(); jb_pick_exts = raw; int pk = jb_win_pick(0, NULL, line, sizeof line); jb_pick_exts = NULL; gil_lock(); if (pk <= 0) line[0] = 0; }
        }
        size_t L = strlen(line); while (L && (line[L-1] == '\n' || line[L-1] == '\r')) line[--L] = 0;
        if (*line) {
            FILE *f = fopen(line, "rb");
            if (!f) { if (isPath) RT(c->args.v[0], "파일을 열 수 없습니다: %s", line); }
            else { fseek(f, 0, SEEK_END); long fl = ftell(f); fseek(f, 0, SEEK_SET); if (fl < 0) fl = 0; b = jb_alloc((size_t)fl + 1); bn = fread(b, 1, (size_t)fl, f); b[bn] = 0; fclose(f); nm = jb_strdup(line); }
        }
#endif
        if (nm) {
            char *ex2 = isPath ? (c->args.n > 1 ? evs(c->args.v[1], env) : NULL) : jb_strdup(raw);
            char *bad = xfCheck(ex2, nm, b, bn); free(ex2);
            if (bad) { free(b); free(nm); free(raw); RT(c->args.v[0], "%s", bad); }
        }
        free(XF_PATH); XF_PATH = nm;
        if (nm) {
            Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v);
            sl->v = c->asInfo->ty == TY_DATA ? v_data(b, bn) : v_str((const char *)b);
            rt_sys("📂 %s (%zu B)", nm, bn);
        } else rt_sys("📂 열기 취소");
        free(b); free(raw); return S_OK;
    }
    if (!strcmp(n, "saveExFile")) {   /* jaw.saveExFile(값, "png|jpg") = 저장 창 · jaw.saveExFile(값, "C:/out/a.png") = 그 경로에 새로 (EXE) — 그 뒤 exFile 이 됨 */
        Value t = ev(c->args.v[0], env), v = to_data(t); v_free(&t); char *raw = evs(c->args.v[1], env);
        int isPath = raw[0] != '*' && (strpbrk(raw, "/\\") || (strchr(raw, '.') && !strchr(raw, '|')));
        const unsigned char *db = v.u.dt->b; size_t dn = v.u.dt->n; char *nm = NULL;
#ifdef JB_WASM
        if (isPath) { v_free(&v); RT(c->args.v[1], "HTML · APK 에서는 경로로 저장할 수 없습니다 — jaw.saveExFile(값, \"png\") 처럼 종류를 주면 저장 창이 뜹니다 (받은 값: \"%s\")", raw); }
        needAsync(c);
        extern int rt_peer_sleep(double ms, Env *env, Node *c);
        { const char *m = xfMagic(db, dn); char *bad = NULL;   /* 종류 검사: 내용이 아는 종류면 고를 수 있는 종류 안에 있어야 함 */
          if (m && *m && *raw) { char fe[32], fake[64]; snprintf(fake, sizeof fake, "file.%s", xfFitExt(raw, m, fe, sizeof fe)); bad = xfCheck(raw, fake, db, dn); }
          if (bad) { v_free(&v); free(raw); RT(c->args.v[0], "%s", bad); } }
        jbw_xf_save(db, (int)dn, raw); int xs;
        while ((xs = jbw_xf_state()) < 0) { int r = rt_peer_sleep(16, env, c); if (r != S_OK) { v_free(&v); free(raw); return r; } }
        if (xs > 0) { nm = jbw_xf_name(); if (xs == 2) rt_sys("💾 %s ← %zu B (이 브라우저는 저장 창이 없어 내려받음)", nm, dn); }
#else
        char line[4096] = "";
        if (isPath) snprintf(line, sizeof line, "%s", raw);
        else {
            needAsync(c);
            const char *envp = getenv("JB_SAVE_FILE");
            if (envp) snprintf(line, sizeof line, "%s", envp);
            else { gil_unlock(); jb_pick_exts = raw; int pk = jb_win_pick(1, NULL, line, sizeof line); jb_pick_exts = NULL; gil_lock(); if (pk <= 0) line[0] = 0; }
            size_t L = strlen(line); while (L && (line[L-1] == '\n' || line[L-1] == '\r')) line[--L] = 0;
            if (*line && !strrchr(line, '.') ) {   /* 확장자 없이 고르면 첫 종류를 붙임 */
                const char *q = raw; while (*q == '|' || *q == ' ' || *q == '*' || *q == '.') q++;
                size_t k = strcspn(q, "| "); if (k && L + k + 2 < sizeof line) { line[L] = '.'; memcpy(line + L + 1, q, k); line[L + 1 + k] = 0; }
            }
        }
        if (*line) {
            char *bad = xfCheck(isPath ? NULL : raw, line, db, dn);
            if (bad) { v_free(&v); free(raw); RT(c->args.v[0], "%s", bad); }
            FILE *f = fopen(line, "wb"); int ok = f && fwrite(db, 1, dn, f) == dn; if (f) ok &= fclose(f) == 0;
            if (!ok) { v_free(&v); free(raw); RT(c->args.v[1], "'%s' 에 저장하지 못했습니다 (없는 폴더 · 읽기 전용 · 다른 프로그램이 쓰는 중)", line); }
            nm = jb_strdup(line);
        }
#endif
        if (nm) { free(XF_PATH); XF_PATH = nm; rt_sys("💾 %s ← %zu B (새 파일)", nm, dn); }
        else rt_sys("💾 저장 취소");
        v_free(&v); free(raw); return S_OK;
    }
    if (!strcmp(n, "updateExFile")) {   /* jaw.updateExFile(값) — openExFile 로 연 그 파일에 다시 씀 */
        if (!XF_PATH) RT(c, "jaw.openExFile 로 연 파일이 없습니다 (취소했거나 아직 열지 않음 · jaw.exFile 이 \"\" 이면 열린 파일 없음)");
        Value t = ev(c->args.v[0], env), v = to_data(t); v_free(&t);
#ifdef JB_WASM
        int r = jbw_xf_write(v.u.dt->b, (int)v.u.dt->n);
        if (!r) { v_free(&v); RT(c, "'%s' 에 다시 저장하지 못했습니다 (브라우저가 거절함)", XF_PATH); }
        rt_sys(r == 2 ? "💾 %s ← %zu B (이 브라우저는 파일에 바로 쓰지 못해 같은 이름으로 내려받음)" : "💾 %s ← %zu B", XF_PATH, v.u.dt->n);
#else
        FILE *f = fopen(XF_PATH, "wb"); int ok = f && fwrite(v.u.dt->b, 1, v.u.dt->n, f) == v.u.dt->n; if (f) ok &= fclose(f) == 0;
        if (!ok) { v_free(&v); RT(c, "'%s' 에 다시 저장하지 못했습니다 (쓸 수 없는 폴더 · 읽기 전용 · 다른 프로그램이 쓰는 중)", XF_PATH); }
        rt_sys("💾 %s ← %zu B", XF_PATH, v.u.dt->n);
#endif
        v_free(&v); return S_OK;
    }
    if (!strcmp(n, "openFile")) {
        char *raw = evs(c->args.v[0], env), *path = path_resolve(raw, c->file);
        if (!path || !jsonPathOk(path)) RT(c->args.v[0], "openFile 의 경로는 이름.json 형태여야 합니다 (받은 값: \"%s\")", raw);
        needAsync(c);
        /* 파일 고르기: 터미널에서 경로를 입력 (없으면 취소) — 환경 변수 JB_OPEN_FILE 이 있으면 그 파일 */
        char line[4096] = "";
        const char *envp = getenv("JB_OPEN_FILE");
        gil_unlock();
        if (envp) snprintf(line, sizeof line, "%s", envp);
#ifdef _WIN32
        else if (!jb_win_pick(0, NULL, line, sizeof line)) line[0] = 0;   /* Windows: 열기 창 */
#elif !defined(JB_WASM)
        else { int pk = jb_win_pick(0, NULL, line, sizeof line);   /* 리눅스: 포털 · zenity · kdialog — 없으면 터미널에서 경로 입력 */
            if (pk == 0) line[0] = 0;
            else if (pk < 0) { line[0] = 0; if (isatty(0)) { fprintf(stderr, "📥 jaw.openFile(\"%s\") — 열 파일 경로 (빈 줄 = 취소): ", path); fflush(stderr); if (!fgets(line, sizeof line, stdin)) line[0] = 0; } } }
#else
        else if (isatty(0)) { fprintf(stderr, "📥 jaw.openFile(\"%s\") — 열 파일 경로 (빈 줄 = 취소): ", path); fflush(stderr); if (!fgets(line, sizeof line, stdin)) line[0] = 0; }
#endif
        gil_lock();
        size_t L = strlen(line); while (L && (line[L-1] == '\n' || line[L-1] == '\r')) line[--L] = 0;
        if (*line) {
            FILE *f = fopen(line, "rb");
            if (f) {
                fseek(f, 0, SEEK_END); long fl = ftell(f); fseek(f, 0, SEEK_SET);
                char *b = jb_alloc(fl + 1); size_t rr = fread(b, 1, fl, f); b[rr] = 0; fclose(f);
                char *t = deobf(b); Value tmp; int ok = json_parse(t, &tmp);
                if (ok == 1) { v_free(&tmp); writeOut(path, t); rt_sys("📥 %s → %s", line, path); }
                else if (ok == -1) { writeOut(path, t); rt_sys("📥 %s → %s", line, path); }
                else rt_sys("📥 %s: 읽을 수 없는 파일 (JSON 이 아님)", line);
                free(t); free(b);
            }
        }
        free(raw); free(path); return S_OK;
    }
    if (!strcmp(n, "loadJson")) {
        char *raw = evs(c->args.v[0], env), *path = path_resolve(raw, c->file);
        if (!path || !jsonPathOk(path)) RT(c->args.v[0], "loadJson 의 경로는 이름.json 형태여야 합니다 (받은 값: \"%s\")", raw);
        const char *txt = outText(path); if (!txt) txt = proj_text(path);
        if (!txt) RT(c->args.v[0], "프로젝트에 '%s' 파일이 없습니다", path);
        Value v; int ok = json_parse(txt, &v);
        if (ok == 0) RT(c->args.v[0], "'%s' 은(는) 올바른 JSON 이 아닙니다", path);
        if (ok < 0) RT(c->args.v[0], "'%s' 에 { } (객체)가 있습니다 — loadJson 은 [ ] · 숫자 · 문자열 · true/false · null 만 읽습니다", path);
        if (v.k != V_LIST) { Value l = v_list(1); list_push(l.u.l, v); v = l; }
        Slot *sl = slot_of(c->jinfo, c->jname, env, c);
        v_free(&sl->v); sl->v = v;
        rt_sys("📂 %s → %s", path, c->jname);
        free(raw); free(path); return S_OK;
    }
    if (!strcmp(n, "terminate")) { extern void comp_release_all(void); comp_release_all(); fflush(stdout); au_stop_all(); _exit(0); }
    if (!strcmp(n, "collectGarbage")) { RT_GC_REQ = 1; return S_OK; }   /* 다음 그리기 직전에 정리 (그리는 스레드에서 · 텍스쳐는 그 스레드만 지울 수 있음) */
    if (!strcmp(n, "terminateThis")) return S_DEAD;   /* 이 run{ } 하나만 끝 (함수 안이면 C.sig 로 run 까지 올라감 · 다른 run · 화면은 계속) */
    if (!strcmp(n, "sendto")) { C.send = c->taskPath; return S_SEND; }
    if (!strcmp(n, "goTo")) { C.gotoLine = i32(evn(c->args.v[0], env)); C.gotoFile = c->file; C.gotoAt = c->line; return S_GOTO; }
    if (!strcmp(n, "label")) return S_OK;
    if (n[0] == '_' && !strcmp(n, "__leave")) { v_free(&C.ret); C.ret = v_num(0); return S_RET; }   /* returnVal; */
    if (!strcmp(n, "break") || !strcmp(n, "return")) {
        if (c->ret) { C.ret = dcoD(chkd(ev(c->args.v[0], env), c->args.v[0]), c->retTy, c->retDims); return S_RET; }
        C.jump = c->jump; return !strcmp(n, "break") ? S_BREAK : S_CONT;
    }
    if (!strcmp(n, "textInput")) { ti_enable(evn(c->args.v[0], env) != 0); return S_OK; }   /* jaw.textInput(1); — 글자 입력 켜기 (휴대폰 = 화면 키보드) */
    if (!strcmp(n, "setInput")) { char *t = evs(c->args.v[0], env); ti_set(t); free(t); return S_OK; }   /* jaw.setInput("글자"); — 입력 줄을 바꿈 · inputDone 을 0 으로 */
    if (!strcmp(n, "copyText")) {   /* jaw.copyText("글자"); — 클립보드에 (clip.c · 못 넣어도 멈추지 않음) */
        char *t = evs(c->args.v[0], env); extern int jb_clip_set(const char *s); jb_clip_set(t); free(t); return S_OK;
    }
    if (!strcmp(n, "padRumble")) {   /* jaw.padRumble(세기 0 ~ 1(, 패드 번호)) [for ms = 200]; (pad.c) */
        double k = evn(c->args.v[0], env), ms = c->forExpr ? evn(c->forExpr, env) : 200, p = c->args.n > 1 ? evn(c->args.v[1], env) : 1;
        if (!(p >= 1 && p <= 4)) RT(c->args.v[1], "패드 번호는 1 ~ 4 입니다");
        if (!(k >= 0 && k <= 1)) RT(c->args.v[0], "진동 세기는 0 ~ 1 입니다"); if (!(ms >= 0)) RT(c->forExpr, "진동 시간은 0 이상이어야 합니다");
        pad_rumble(k, ms, (int)p); return S_OK;
    }
    if (!strcmp(n, "setAlert")) {   /* jaw.setAlert("글자") [for ms]; — 운영체제 알림 (alert.c · 못 띄워도 멈추지 않음) */
        extern int jb_alert(const char *s, double ms); static double t0; static int cnt, said, over;
        double ms = c->forExpr ? evn(c->forExpr, env) : 0; if (!(ms >= 0)) RT(c->forExpr, "알림까지의 시간은 0 이상이어야 합니다");
        if (perf_now() - t0 > 1000) { t0 = perf_now(); cnt = 0; }
        if (++cnt > 10) { if (!over++) printf("⚠ %s:%d  알림이 1초에 10개를 넘어 나머지는 띄우지 않습니다 (되풀이 안에서 부르고 있지 않은지 보세요)\n", c->file ? c->file : "", c->line); return S_OK; }
        char *t = evs(c->args.v[0], env); size_t k = strlen(t); if (k > 1000) { k = 1000; while (k && ((unsigned char)t[k] & 0xC0) == 0x80) k--; t[k] = 0; }
        int ok = jb_alert(t, ms); if (getenv("JDH_ALERTLOG")) printf("[alert] %.0f %d\n", ms, ok);   /* 시험용 */
        if (!ok && !said++) printf("⚠ %s:%d  이 컴퓨터에서 운영체제 알림을 띄우지 못했습니다\n", c->file ? c->file : "", c->line);
        free(t); return S_OK;
    }
    /* 컴퓨터 입력 제어 (comp.c) — 사람이 허락 창에서 허락한 뒤에만 */
    if (!strcmp(n, "getInputPermit")) { extern int comp_ask(void); rt_need_async(c); gil_unlock(); int ok = comp_ask(); gil_lock(); if (!ok) printf("⚠ %s:%d  컴퓨터 입력 제어를 허락받지 못했습니다 (jaw.hasInputPermit = 0)\n", c->file ? c->file : "", c->line); return S_OK; }
    if (!strcmp(n, "compClick") || !strcmp(n, "compHold") || !strcmp(n, "compReleaseKey")) {   /* ("a, ctrl, lmb, rmb, scroll …") — 쓴 차례대로 */
        extern int comp_permit(void), comp_key(const char *n), comp_send(int k, int down), comp_is_scroll(int k); static int said;
        char *t = evs(c->args.v[0], env); int ks[64], nk = 0; int md = !strcmp(n, "compClick") ? 0 : !strcmp(n, "compHold") ? 1 : 2;
        for (char *p = t; ; ) {   /* 쉼표로 나눔 · 대소문자 · 빈칸은 상관없음 */
            char *e = strchr(p, ','); size_t k = e ? (size_t)(e - p) : strlen(p); while (k && (*p == ' ' || *p == '\t')) { p++; k--; } while (k && (p[k - 1] == ' ' || p[k - 1] == '\t')) k--;
            char b[32]; if (k >= sizeof b) k = sizeof b - 1; for (size_t i = 0; i < k; i++) b[i] = (char)(p[i] >= 'A' && p[i] <= 'Z' ? p[i] + 32 : p[i]); b[k] = 0;
            if (k) { int id = comp_key(b); if (id < 0) RT(c->args.v[0], "'%s' 은(는) 모르는 키입니다 (a ~ z · 0 ~ 9 · f1 ~ f12 · ctrl · shift · alt · win · enter · esc · space · tab · backspace · delete · up · down · left · right … · lmb · rmb · mmb · scroll · scrollup)", b); if (nk < 64) ks[nk++] = id; }
            if (!e) break; p = e + 1; }
        free(t); if (!nk) RT(c->args.v[0], "누를 키가 비어 있습니다 (예: jaw.%s(\"a, lmb\");)", n);
        if (!comp_permit()) RT(c, "컴퓨터 입력 제어를 허락받지 않았습니다 — 먼저 jaw.getInputPermit(); 을 부르고 jaw.hasInputPermit 이 1 인지 보십시오");
        for (int i = 0; i < nk; i++) { int ok = 1; if (md != 2 || !comp_is_scroll(ks[i])) ok = comp_send(ks[i], md != 2);
            if (md == 0 && ok && !comp_is_scroll(ks[i])) { int st = doSleep(12, env, c); comp_send(ks[i], 0); if (st != S_OK) return st; }   /* 한 번 누름: 12 ms 뒤 뗌 (너무 짧으면 못 알아채는 프로그램이 있음) */
            if (!ok && !said++) printf("⚠ %s:%d  이 컴퓨터에서는 입력을 보내지 못했습니다\n", c->file ? c->file : "", c->line); }
        return S_OK;
    }
    if (!strcmp(n, "moveCs")) {   /* jaw.moveCs([x, y]) [for ms] [ease 종류]; — 커서를 화면 자리 (화소) 로 · for 동안 그 run 이 기다림 */
        extern int comp_permit(void), comp_move(double x, double y), comp_pos(double *p); extern int jb_ease_id(const char *s); extern double jb_ease(int id, double k); static int said;
        Value v = ev(c->args.v[0], env); if (v.k != V_MAT || v.u.m->r * v.u.m->c != 2) { v_free(&v); RT(c->args.v[0], "커서 자리는 [x, y] 입니다"); } double q[2] = {v.u.m->d[0], v.u.m->d[1]}; v_free(&v); if (!isfinite(q[0]) || !isfinite(q[1]) || fabs(q[0]) > 1e6 || fabs(q[1]) > 1e6) RT(c->args.v[0], "커서 자리가 알맞지 않습니다");
        double ms = c->forExpr ? evn(c->forExpr, env) : c->easeExpr ? 300 : 0; if (!(ms >= 0)) RT(c->forExpr, "옮기는 시간은 0 이상이어야 합니다"); int ez = 0;
        if (c->easeExpr) { Value w = ev(c->easeExpr, env); if (w.k == V_STR) { ez = jb_ease_id(w.u.s); if (ez < 0) { v_free(&w); RT(c->easeExpr, "ease 는 \"linear\" · \"sin\" · \"sinleft\" · \"sinright\" 나 번호 0 ~ 6 입니다"); } }
            else if (w.k == V_NUM && w.u.n >= 0 && w.u.n <= 6 && w.u.n == (int)w.u.n) ez = w.u.n == 0 ? 0 : 10 + (int)w.u.n; else { v_free(&w); RT(c->easeExpr, "ease 는 \"linear\" · \"sin\" · \"sinleft\" · \"sinright\" 나 번호 0 ~ 6 입니다"); } v_free(&w); }
        if (!comp_permit()) RT(c, "컴퓨터 입력 제어를 허락받지 않았습니다 — 먼저 jaw.getInputPermit(); 을 부르고 jaw.hasInputPermit 이 1 인지 보십시오");
        double p[2], t0 = perf_now(); if (ms > 0 && comp_pos(p)) for (;;) { double k = (perf_now() - t0) / ms; if (k >= 1) break; double e = ez > 0 && k > 0 ? jb_ease(ez, k) : k; comp_move(p[0] + (q[0] - p[0]) * e, p[1] + (q[1] - p[1]) * e); int st = doSleep(6, env, c); if (st != S_OK) return st; }
        if (!comp_move(q[0], q[1]) && !said++) printf("⚠ %s:%d  이 컴퓨터에서는 커서를 옮기지 못했습니다\n", c->file ? c->file : "", c->line);
        return S_OK;
    }
    if (!strcmp(n, "clearAlert")) { extern void jb_alert_clear(void); jb_alert_clear(); return S_OK; }   /* 예약한 알림을 모두 없앰 */
    if (!strcmp(n, "readLine")) {   /* jaw.readLine("물음 > ") as ("s"); — 디버그 창 (콘솔) 에서 한 줄 · 창이 없거나 입력이 끝났으면 "" */
        char *q = evs(c->args.v[0], env); if (*q) { fputs(q, stdout); fflush(stdout); } free(q);
        gil_unlock(); char *t = conLine(); gil_lock();
        Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = v_strown(t); return S_OK;
    }
    if (!strcmp(n, "pasteText")) {   /* jaw.pasteText() as ("s"); — 클립보드의 글자 (없거나 못 읽으면 "" · HTML 은 브라우저가 허락을 물음) */
        rt_need_async(c);
        extern char *jb_clip_get(Env *env, Node *c, int *st); int st = S_OK; char *t = jb_clip_get(env, c, &st);
        if (st != S_OK) { free(t); return st; }
        Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = v_strown(t); return S_OK;
    }
    if (!strcmp(n, "__runCore") || !strcmp(n, "__runCores")) {   /* run setCore(n){ } · run setMultiCore([…]){ } — 이 run 의 스레드를 그 코어에 묶음 (0 부터 · PC 코어 밖 = 로그 + 자동) */
        Value v = ev(c->args.v[0], env); int want[256], nw = 0, bad = 0, autoAll = 0, one = n[8] == 'e' && n[9] == 0;   /* "__runCore" · setMultiCore 목록에 -1 = 자동 배정 */
        int nc = jb_core_count();
        #define CORE_ADD(x) do { double q_ = (x); if (isfinite(q_) && q_ >= 0 && q_ < nc && q_ == floor(q_)) { if (nw < 256) want[nw++] = (int)q_; } else bad++; } while (0)
        if (v.k == V_NUM) CORE_ADD(v.u.n);
        else if (v.k == V_MAT) for (int i = 0; i < v.u.m->r * v.u.m->c; i++) { if (v.u.m->d[i] == -1) autoAll = 1; else CORE_ADD(v.u.m->d[i]); }
        else if (v.k == V_LIST) for (int i = 0; i < v.u.l->n; i++) { if (v.u.l->items[i].k == V_NUM && v.u.l->items[i].u.n == -1) autoAll = 1; else if (v.u.l->items[i].k == V_NUM) CORE_ADD(v.u.l->items[i].u.n); else bad++; }
        else bad++;
        #undef CORE_ADD
        v_free(&v);
        if (autoAll) { jb_pin_thread(NULL, 0); return S_OK; }   /* 목록에 -1 → 이 run 은 자동 (다른 번호 · 잘못된 번호는 보지 않음) */
        if (bad) { printf("⚠ %s:%d  %s — PC 코어는 0 ~ %d 입니다 · %s\n", c->file ? c->file : "", c->line, one ? "setCore 의 코어 번호가 PC 코어 밖입니다" : "setMultiCore 의 코어 번호 중 PC 코어 밖 (또는 숫자가 아닌) 것을 뺐습니다", nc - 1, nw ? "남은 코어에 묶습니다" : "자동 배정합니다"); fflush(stdout); }
        jb_pin_thread(want, nw); return S_OK;
    }
    if (!strcmp(n, "__runVCore")) {   /* run setVirtualCore(k){ } — 이 run 은 jaw.setCoreShare 의 k 번 몫으로 차례를 받음 (몫 밖의 번호 = 로그 + 등록 안 함) */
        double f = evn(c->args.v[0], env);
#ifndef JB_WASM
        extern void rt_vcore_set(int); extern int rt_core_share_n(void); int nv = rt_core_share_n();
        if (!isfinite(f) || f < 0 || f != floor(f) || (nv && f >= nv) || f >= 64) { printf("⚠ %s:%d  setVirtualCore 의 번호가 jaw.setCoreShare 의 몫 밖입니다 (0 ~ %d) · 이 run 은 등록하지 않습니다 (남는 몫)\n", c->file ? c->file : "", c->line, (nv ? nv : 64) - 1); fflush(stdout); rt_vcore_set(-1); }
        else rt_vcore_set((int)f);
#else
        (void)f;
#endif
        return S_OK;
    }
    if (!strcmp(n, "setCoreShare")) {   /* jaw.setCoreShare([70, 20, 10]); — 가상 코어 0, 1, 2 … 의 몫 (합 100 기준 · 남으면 등록 안 한 run 몫) · [] = 자동 */
        Value v = ev(c->args.v[0], env); double sh[64]; int ns = 0, bad = 0;
        if (v.k == V_NUM) { if (ns < 64) sh[ns++] = v.u.n; }
        else if (v.k == V_MAT) for (int i = 0; i < v.u.m->r * v.u.m->c && ns < 64; i++) sh[ns++] = v.u.m->d[i];
        else if (v.k == V_LIST) for (int i = 0; i < v.u.l->n && ns < 64; i++) { if (v.u.l->items[i].k == V_NUM) sh[ns++] = v.u.l->items[i].u.n; else bad = 1; }
        else bad = 1;
        v_free(&v);
        for (int i = 0; i < ns; i++) if (!isfinite(sh[i]) || sh[i] < 0) bad = 1;
        if (bad) RT(c->args.v[0], "코어 몫은 0 이상 숫자의 목록입니다 (예: [70, 20, 10] · 빈 목록 = 자동)");
#ifndef JB_WASM
        extern void rt_core_share(const double *, int); rt_core_share(sh, ns);
#endif
        return S_OK;
    }
    if (!strcmp(n, "setMaxCore")) {   /* jaw.setMaxCore(n); — 엔진이 나눠 쓰는 코어 수 (본 스레드 포함) · 0 = 자동 · PC 코어보다 크면 PC 코어 수 */
        double f = evn(c->args.v[0], env); extern void jb_set_max_core(int);
        if (!isfinite(f) || f < 0) RT(c->args.v[0], "코어 수는 0 (자동) 이상입니다 (받은 값: %g)", f);
        jb_set_max_core(f > 4096 ? 4096 : (int)f); return S_OK;
    }
    if (!strcmp(n, "setFps")) {   /* jaw.setFps(n); — 초당 프레임 (1 ~ 1000 · 기본 60) · 모니터 주사율보다 높이면 주사율까지 (vsync) */
        double f = evn(c->args.v[0], env);
        if (!isfinite(f) || f < 1 || f > 1000) RT(c->args.v[0], "초당 프레임은 1 ~ 1000 입니다 (받은 값: %g)", f);
        RT_FPS = f; return S_OK;
    }
    if (!strcmp(n, "timeSetUtc")) {   /* jaw.timeSetUtc(시간); — 그 뒤의 jaw.now… 를 UTC+시간 으로 (예: 9 = 한국 · 5.5 = 인도) */
        extern void jaw_time_set_utc(double h);
        double h = evn(c->args.v[0], env);
        if (!isfinite(h) || h < -14 || h > 14) RT(c->args.v[0], "시차는 -14 ~ 14 시간입니다 (받은 값: %g)", h);
        jaw_time_set_utc(h); return S_OK;
    }
    if (!strcmp(n, "throw")) { char *m = evs(c->args.v[0], env); RT(c, "%s", m); }   /* throw("메시지"); — 일부러 오류 (deBug 로 띄운 파일이면 그 항목에 남음) */
    if (!strcmp(n, "deBug")) {   /* jaw.deBug("파일.jb") save as ("id"); — setup 처럼 띄우되 오류가 나도 전체를 멈추지 않고 id 에 남김 */
        if (rt_alive() >= 4096) RT(c, "setup 으로 동시에 실행 중인 파일이 너무 많습니다");
        rt_sys("⇉ deBug %s (%s)", c->taskPath, c->saveAs->str);
        rt_debug_task(c->taskPath, jb_in(c->saveAs->str), rt_pip_tk(env));
        return S_OK;
    }
    if (!strcmp(n, "setClass") || !strcmp(n, "hookClass") || !strcmp(n, "runClass")) {
        char *id = evs(c->args.v[0], env); char sh[80]; snprintf(sh, sizeof sh, "%.70s", id);
        if (!*id) { free(id); RT(c, "%s: 클래스 id 가 비었습니다", n); }
        if (!clsKnown(id)) { free(id); RT(c, "%s: \"%s\" 클래스의 부품 run 이 없습니다 (run belongClass(\"%s\") { } 또는 run 안 jaw.belongToClass(\"%s\");)", n, sh, sh, sh); }
        if (n[0] == 'r') { int r = clsRunNow(jb_in(id), env); free(id); return r; }
        if (n[0] == 's') { Cls *k = clsOf(id, NULL); free(id); k->set = 1; clsStart(k); return S_OK; }
        char *ob = evs(c->toExpr, env); if (!*ob) { free(id); free(ob); RT(c, "hookClass: 오브젝트 id 가 비었습니다"); }
        Cls *k = clsOf(id, ob); free(id); free(ob);   /* 같은 짝을 다시 후킹하면 그대로 */
        if (gfx_obj_live(k->hook)) clsStart(k);
        return S_OK;
    }
    if (!strcmp(n, "belongToClass")) return S_OK;   /* 검사기가 run 을 클래스 부품으로 바꿔 둠 */
    if (!strcmp(n, "transmittToOther")) {   /* jaw.transmittToOther("id", "내용"); — C · 파이썬 · JS · 다른 JB 파일이 isTmed · TmCn 으로 받음 */
        char *id = evs(c->args.v[0], env);
        if (!*id) { free(id); RT(c, "transmittToOther: 전송 id 가 비었습니다"); }
        const char *ty = c->args.n == 3 ? c->args.v[2]->str : "string"; char *m;
        if (!strcmp(ty, "string")) m = evs(c->args.v[1], env); else { Value v = ev(c->args.v[1], env); m = json_of(v); v_free(&v); }
        jdh_jaw_transmit(id, m, ty); free(id); free(m); return S_OK;
    }
    if (!strcmp(n, "breakRun") || !strcmp(n, "freezeRun") || !strcmp(n, "reviveRun")) {   /* jaw.breakRun("id") 멈춤 · freezeRun 얼림 · reviveRun 되살림 (얼린 것만 · 멈춘 run 은 되살리지 않음) */
        char *id = evs(c->args.v[0], env);
        if (strchr(id, '.') && !runDisOk(c->file)) { free(id); RT(c, "%s: \"run.오브젝트\" 꼴은 Use DisPlayer (또는 obJector) 가 있는 파일에서만 씁니다", n); }
        int r = rt_run_ctl(id, n[0] == 'b' ? 0 : n[0] == 'f' ? 1 : 2);
        if (r < 0) { char sh[80]; snprintf(sh, sizeof sh, "%.70s", id); free(id); RT(c, "%s: \"%s\" 라는 id 의 run 이 없습니다 (run call 이름 { } 또는 jaw.runId())", n, sh); }
        free(id); return S_OK;
    }
    if (!strcmp(n, "termDebug")) { char *id = evs(c->args.v[0], env); rt_debug_term(jb_in(id)); free(id); return S_OK; }
    if (!strcmp(n, "extends")) {   /* jaw.extends("부모.jb"); — run{ } 맨 위 · 부모 파일의 run{ } 들도 이 파일 (이 오브젝트) 의 변수 위에서 시작 (변수 · 함수는 검사 · 시작 때 이미 물려받음) */
        Module *pm = task_by_path(c->taskPath); Env *root = envRoot(env);
        for (int i = 0; i < pm->ast.n; i++) {
            Node *rn = pm->ast.v[i]; if (rn->k != N_RUN || rn->str) continue;
            Env *renv = rt_run_env(root, rn, pm); env_add_run(root, renv);
            RunArg *a = jb_alloc(sizeof *a); a->body = &rn->body; a->env = renv; rt_spawn_now(extThread, a);
        }
        return S_OK;
    }
    if (!strcmp(n, "setup")) {
        if (rt_alive() >= 4096) RT(c, "setup 으로 동시에 실행 중인 파일이 너무 많습니다");
        if (rt_scene_only(c->taskPath)) { rt_sys("⇉ setup %s — 장면에 귀속된 파일이라 그 장면이 열릴 때 (칸에 넣을 때) 만 실행됩니다", c->taskPath); return S_OK; }
        rt_sys("⇉ setup %s", c->taskPath);
        rt_setup_task(c->taskPath, rt_pip_tk(env));
        return S_OK;
    }
    return S_OK;
}

