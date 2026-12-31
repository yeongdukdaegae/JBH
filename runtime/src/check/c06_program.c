/* check/c06_program.c — 프로그램 만들기 · 사용자 정의 타입
 * check.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- 프로그램 만들기 ---------- */
static Module *loading[256];
static int nloading;

static NodeList parseFile(const char *path, int isLib) {
    SrcFile *f = proj_file(path);
    int nt;
    Tok *t = jb_lex(f->text, f->path, &nt);
    return jb_parse(t, nt, f->path, isLib);
}

static const char *scanLibId(SrcFile *f) {
    /* 맨 앞 세 토큰이 Lib id 이름 이면 그 이름 · 아니면 파일 이름 (렉서 오류는 무시) */
    const char *s = f->text;
    int line = 1;
    (void)line;
    /* 간단한 앞부분 렉스: 공백 · 주석 건너뛰기 */
    const char *w[3];
    size_t wl[3];
    int nw = 0;
    while (*s && nw < 3) {
        if (*s == '\n' || *s == ' ' || *s == '\t' || *s == '\r') {
            s++;
            continue;
        }
        if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) {
            s += 3;
            continue;
        }
        if (s[0] == '/' && s[1] == '/') {
            while (*s && *s != '\n') s++;
            continue;
        }
        if (s[0] == '/' && s[1] == '*') {
            const char *e = strstr(s + 2, "*/");
            if (!e) break;
            s = e + 2;
            continue;
        }
        const unsigned char c = (unsigned char)*s;
        if (c == '_' || isalpha(c) || c >= 0x80) {
            const char *b = s;
            while (*s && ((unsigned char)*s == '_' || isalnum((unsigned char)*s) || (unsigned char)*s >= 0x80)) s++;
            w[nw] = b;
            wl[nw] = s - b;
            nw++;
            continue;
        }
        break;
    }
    if (nw == 3 && wl[0] == 3 && !strncmp(w[0], "Lib", 3) && wl[1] == 2 && !strncmp(w[1], "id", 2)) {
        /* 세 번째 낱말이 키워드 · 형식이면 id 가 아님 */
        return jb_intern(w[2], wl[2]);
    }
    const char *b = strrchr(f->path, '/');
    b = b ? b + 1 : f->path;
    size_t L = strlen(b);
    if (L > 4 && !strcmp(b + L - 4, ".jbl")) L -= 4;
    return jb_intern(b, L);
}

static void bindUses(Module *mod);

static Module *loadLib(const char *id, const char *fromFile, int fromLine) {
    Module *have = lib_by_id(id);
    if (have) return have;
    const char *paths[16];
    int np = 0;
    for (int i = 0; i < P.nfiles; i++) {
        const char *f = P.files[i].path;
        size_t L = strlen(f);
        if (strncmp(f, "lib/", 4) || L < 9 || strcmp(f + L - 4, ".jbl")) continue;
        if (!strcmp(scanLibId(&P.files[i]), id) && np < 16) paths[np++] = f;
    }
    if (!np && !strncmp(id, "src_", 4) && strlen(id) > 7 && !strcmp(id + strlen(id) - 3, "_cs"))
        jb_fail(
            fromFile, fromLine,
            "C# 소스가 컴파일되지 않았습니다 — jdh (JawBreaker Dev. 의 ▶ · jdh run · jdh build exe) 로 실행하면 같이 컴파일합니다 (.NET SDK 필요)");
    if (!np && !strncmp(id, "src_", 4))
        jb_fail(
            fromFile, fromLine,
            "C · C++ 소스가 컴파일되지 않았습니다 — jdh (JawBreaker Dev. 의 ▶ · jdh run · jdh build) 로 실행하면 같이 컴파일합니다");
    /* 대소문자만 틀린 기본 라이브러리 (Use objector) */
    if (!np) {
        static const char *BI[] = {"jawbreaker", ZER_ID, STORE_ID, LM_ID,  DIS_ID, OJE_ID, COL_ID, CAN_ID,
                                   MAG_ID,       SND_ID, CAM_ID,   YUN_ID, BOX_ID, WAK_ID, FLW_ID, SFK_ID,
                                   GLM_ID,       KEF_ID, PJ_ID,    TRA_ID, OPX_ID, MOZ_ID};
        for (size_t q = 0; q < sizeof BI / sizeof *BI; q++)
            if (!strcasecmp(id, BI[q]))
                jb_fail(fromFile, fromLine,
                        "라이브러리 id '%s' 은(는) 없습니다 — 대소문자가 다릅니다: 'Use %s call …;' 로 씁니다", id,
                        BI[q]);
    }
    if (!np)
        jb_fail(
            fromFile, fromLine,
            "라이브러리 id '%s' 을(를) 찾을 수 없습니다 (lib/ 폴더의 .jbl 파일 맨 위에 'Lib id %s;' 가 있어야 합니다)",
            id, id);
    if (np > 1) {
        char b[1024] = "";
        for (int q = 0; q < np; q++) {
            if (q) strcat(b, ", ");
            strncat(b, paths[q], 200);
        }
        jb_fail(fromFile, fromLine, "라이브러리 id '%s' 이(가) 여러 파일에 중복되었습니다: %s", id, b);
    }
    for (int q = 0; q < nloading; q++)
        if (!strcmp(loading[q]->name, id)) {
            char b[2048] = "";
            for (int k = 0; k < nloading; k++) {
                strncat(b, loading[k]->name, 100);
                strcat(b, " → ");
            }
            strncat(b, id, 100);
            jb_fail(fromFile, fromLine, "라이브러리가 서로를 순환 참조합니다: %s", b);
        }
    Module *mod = jb_calloc(sizeof(Module));
    mod->name = jb_in(id);
    mod->file = paths[0];
    mod->isLib = 1;
    loading[nloading++] = mod;
    mod->ast = parseFile(paths[0], 1);
    Node *h = mod->ast.n && mod->ast.v[0]->k == N_LIB ? mod->ast.v[0] : NULL;
    if (h && h->parent && strcmp(h->parent, "jawbreaker")) {
        mod->parentId = h->parent;
        loadLib(h->parent, paths[0], h->line);
    }
    bindUses(mod);
    nloading--;
    P.libs = jb_realloc(P.libs, sizeof(Module *) * (P.nlibs + 1));
    P.libs[P.nlibs++] = mod;
    return mod;
}

static void bindUses(Module *mod) {
    for (int i = 0; i < mod->ast.n; i++) {
        Node *s = mod->ast.v[i];
        if (s->k != N_USE) continue;
        if (mod_use(mod, s->alias)) jb_fail(mod->file, s->line, "별칭 '%s' 이(가) 중복되었습니다", s->alias);
        if (jbExpBlocked(s->libId, NULL))
            jb_fail(
                mod->file, s->line,
                "라이브러리 '%s' 은(는) 시범적 기능입니다 — 설정 「중요 설정」 에서 「시범적 기능」 을 켜고 저장 및 재시작하거나, 이 Use 줄과 그 라이브러리를 쓰는 코드를 지우십시오",
                s->libId);
        if (!is_builtin_lib(s->libId) && !ext_find(s->libId)) loadLib(s->libId, mod->file, s->line);
        if (mod->nuses >= 64) jb_fail(mod->file, s->line, "Use 가 너무 많습니다");
        mod->uses[mod->nuses].alias = s->alias;
        mod->uses[mod->nuses].lib = s->libId;
        mod->nuses++;
    }
}

static void walkCalls(NodeList *l, void (*fn)(Node *, void *), void *ud) {
    for (int i = 0; i < l->n; i++) {
        Node *s = l->v[i];
        if (s->k == N_CALL) fn(s, ud);
        else if (s->k == N_RUN || s->k == N_LOOP || (s->k == N_FUNC && s->atStart)) walkCalls(&s->body, fn, ud);
        else if (s->k == N_IF) {
            walkCalls(&s->then, fn, ud);
            walkCalls(&s->els, fn, ud);
        }
    }
}

typedef struct {
    Module *m;
    Node **v;
    int n;
} Found;

static void findTask(Node *c, void *ud) {
    Found *f = ud;
    if (strcmp(c->name, "sendto") && strcmp(c->name, "setup") && strcmp(c->name, "deBug")) return;
    if (c->lib && (!mod_use(f->m, c->lib) || strcmp(mod_use(f->m, c->lib), "jawbreaker"))) return;
    if (c->args.n != 1) return;
    if (c->args.v[0]->k != N_STR)
        jb_fail(f->m->file, c->line, "%s 경로는 따옴표 안의 문자열 상수여야 합니다 (예: jaw.%s(\"tools/a.jb\");)",
                c->name, c->name);
    f->v = jb_realloc(f->v, sizeof(Node *) * (f->n + 1));
    f->v[f->n++] = c;
}

/* .py · .c · .cpp 를 흐름으로 실행 — 그 파일 안의 setUpJaw("…") · sendJaw("…") 글자 상수를 따라가 .jb 를 미리 읽어 검사 */
static const char **FSEEN;
static int NFSEEN;
static Module *loadTask(const char *path);

int foreign_seen(const char *path) {
    for (int i = 0; i < NFSEEN; i++)
        if (!strcmp(FSEEN[i], path)) return 1;
    return 0;
}

static void foreignScan(const char *path) {
    for (int i = 0; i < NFSEEN; i++)
        if (!strcmp(FSEEN[i], path)) return;
    FSEEN = jb_realloc(FSEEN, sizeof(char *) * (NFSEEN + 1));
    FSEEN[NFSEEN++] = jb_in(path);
    const char *t = proj_text(path);
    if (!t) return;
    int line = 1;
    for (const char *q = t; *q; q++) {
        if (*q == '\n') {
            line++;
            continue;
        }
        int k = !strncmp(q, "setUpJaw", 8) ? 8 : !strncmp(q, "sendJaw", 7) ? 7 : 0;
        if (!k || (q > t && (isalnum((unsigned char)q[-1]) || q[-1] == '_'))) continue;
        const char *e = q + k;
        while (*e == ' ' || *e == '\t') e++;
        if (*e != '(') continue;
        e++;
        while (*e == ' ' || *e == '\t') e++;
        if (*e != '"' && *e != '\'') continue;
        char qc = *e++;
        const char *s0 = e;
        while (*e && *e != qc && *e != '\n') e++;
        if (*e != qc) continue;
        char *raw = jb_fmt("%.*s", (int)(e - s0), s0), *n = path_resolve(raw, "");
        if (!n || !proj_file(n)) jb_fail(path, line, "%.*s: 프로젝트에 '%s' 파일이 없습니다", k, q, raw);
        const char *p = proj_file(n)->path;
        size_t L = strlen(p);
        if (rt_foreign_kind(p)) foreignScan(p);
        else if (L > 3 && !strcmp(p + L - 3, ".jb")) loadTask(p);
        else jb_fail(path, line, "%.*s 는 .jb · .py · .js · .c · .cpp 파일만 실행할 수 있습니다: %s", k, q, p);
        free(raw);
        free(n);
    }
}

static Module *loadTask(const char *path) {
    Module *have = task_by_path(path);
    if (have) return have;
    Module *mod = jb_calloc(sizeof(Module));
    mod->name = jb_in(jb_fmt("@%s", path));
    mod->file = proj_file(path)->path;
    mod->isLib = 0;
    P.tasks = jb_realloc(P.tasks, sizeof(Module *) * (P.ntasks + 1));
    P.tasks[P.ntasks++] = mod;
    mod->ast = parseFile(path, 0);
    bindUses(mod);
    for (int i = 0; i < mod->ast.n; i++) {
        Node *r = mod->ast.v[i];
        if (r->k != N_RUN) continue;
        for (int q = 0; q < r->body.n; q++) {
            Node *c = r->body.v[q];
            if (c->k != N_CALL || !c->lib || (strcmp(c->name, "BelongObj") && strcmp(c->name, "BelongScene"))) continue;
            int scene = !strcmp(c->name, "BelongScene");
            const char *al = mod_use(mod, c->lib);
            if (!al)
                jb_fail(path, c->line,
                        "'%s' 은(는) 라이브러리 별칭이 아닙니다 (파일 위쪽에 'Use %s call %s;' 이 필요합니다)", c->lib,
                        scene ? "Canvas" : "DisPlayer", c->lib);
            if (scene ? strcmp(al, CAN_ID) : (strcmp(al, DIS_ID) && strcmp(al, OJE_ID))) continue;
            char ex_[128];
            snprintf(ex_, sizeof ex_, "%s.%s(\"%s\");", c->lib, c->name, scene ? "title" : "player");
            if (c->args.n != 1 || c->args.v[0]->k != N_STR)
                jb_fail(path, c->line, "%s 에는 %s을(를) 따옴표 안의 문자열 하나로 씁니다 (예: %s)", c->name,
                        scene ? "장면 이름" : "오브젝트 id", ex_);
            const char *id = c->args.v[0]->str;
            if (!*id)
                jb_fail(path, c->line, "%s 의 %s 이(가) 비어 있습니다 — 귀속시킬 %s을(를) 써야 합니다 (예: %s)",
                        c->name, scene ? "장면 이름" : "id", scene ? "장면" : "오브젝트", ex_);
            if (scene && !strcmp(id, "*")) jb_fail(path, c->line, "'*' 은(는) 장면 이름으로 쓸 수 없습니다");
            if (!scene && (strchr(id, '<') || strchr(id, '>')))
                jb_fail(path, c->line, "BelongObj 에는 태그(\"<태그>\")가 아니라 오브젝트 id 를 씁니다");
            if (!strcmp(path, P.main) && scene)
                jb_fail(path, c->line,
                        "처음 실행하는 파일(%s)은 장면에 귀속시킬 수 없습니다 — 장면 코드는 다른 .jb 파일에 두세요",
                        path);
            c->belongOk = 1;
            if (mod->nbelong < 16) {
                mod->belong[mod->nbelong].scene = scene;
                mod->belong[mod->nbelong].id = jb_in(id);
                mod->nbelong++;
            }
        }
    }
    for (
        int i = 0; i < mod->ast.n;
        i++) { /* run{ jaw.belongToClass("id"); … } = run belongClass("id"){ … } (run 몸통 바로 안 · 여러 번 = 여러 클래스) */
        Node *r = mod->ast.v[i];
        if (r->k != N_RUN) continue;
        for (int q = 0; q < r->body.n; q++) {
            Node *c = r->body.v[q];
            if (!c || c->k != N_CALL || !c->lib || strcmp(c->name, "belongToClass")) continue;
            const char *al = mod_use(mod, c->lib);
            if (!al || strcmp(al, "jawbreaker")) continue;
            if (c->args.n != 1 || c->args.v[0]->k != N_STR || !*c->args.v[0]->str)
                jb_fail(
                    path, c->line,
                    "jaw.belongToClass 에는 클래스 id 를 따옴표 문자열 하나로 씁니다 (예: jaw.belongToClass(\"ai\");)");
            if (r->str && *r->str) jb_fail(path, c->line, "run belongObj 와 jaw.belongToClass 를 함께 쓸 수 없습니다");
            const char *id = c->args.v[0]->str;
            int dup = 0;
            for (int k = 0; k < r->args.n; k++)
                if (!strcmp(r->args.v[k]->str, id)) dup = 1;
            if (dup) jb_fail(path, c->line, "이 run 은 이미 클래스 '%s' 에 속합니다", id);
            Node *s = jb_calloc(sizeof(Node));
            s->k = N_STR;
            s->line = c->line;
            s->file = c->file;
            s->str = jb_strdup(id);
            nl_push(&r->args, s);
            r->str = (char *)"";
            c->belongOk = 1;
        }
    }
    { /* run belongObj("id") { } — 이 run 하나만 귀속 (scene 2) · 파일 전체 귀속 (dis.BelongObj) 과 함께 쓰지 않음 */
        int fileB = 0;
        for (int q = 0; q < mod->nbelong; q++)
            if (mod->belong[q].scene == 0) fileB = 1;
        for (int i = 0; i < mod->ast.n; i++) {
            Node *r = mod->ast.v[i];
            if (r->k != N_RUN || !r->str || !*r->str) continue;
            if (fileB)
                jb_fail(
                    path, r->line,
                    "이 파일은 dis.BelongObj 로 파일 전체가 귀속되어 있어 run belongObj 를 함께 쓸 수 없습니다 — 둘 중 하나만 쓰세요");
            if (mod->nbelong < 16) {
                mod->belong[mod->nbelong].scene = 2;
                mod->belong[mod->nbelong].id = jb_in(r->str);
                mod->nbelong++;
            }
        }
    }
    /* run isCloned { } — 어느 오브젝트의 복제본인지 정해져 있어야 함 */
    for (int i = 0; i < mod->ast.n; i++) {
        Node *r = mod->ast.v[i];
        if (r->k != N_RUN || !r->clo || (r->str && *r->str)) continue;
        int fb = 0;
        for (int q = 0; q < mod->nbelong; q++)
            if (mod->belong[q].scene == 0) fb = 1;
        if (!fb)
            jb_fail(
                path, r->line,
                "run isCloned 는 어느 오브젝트의 복제본인지 정해야 합니다 — run belongObj(\"원본 id\") isCloned { … } 로 쓰거나, dis.BelongObj 로 귀속된 파일 안에 씁니다");
    }
    for (int i = 0; i < mod->ast.n;
         i++) { /* jaw.extends("부모.jb"); — run{ } 맨 위 · 파일마다 하나 (자리가 틀리면 검사에서 알림) */
        Node *r = mod->ast.v[i];
        if (r->k != N_RUN || !r->body.n) continue;
        for (int q = 1; q < r->body.n; q++) {
            Node *x = r->body.v[q];
            if (x->k == N_CALL && x->lib && !strcmp(x->name, "extends") && mod_use(mod, x->lib) &&
                !strcmp(mod_use(mod, x->lib), "jawbreaker"))
                jb_fail(path, x->line, "jaw.extends(\"부모.jb\"); 는 run{ } 맨 위 (첫 줄) 에 씁니다");
        }
        Node *c = r->body.v[0];
        if (c->k != N_CALL || !c->lib || strcmp(c->name, "extends")) continue;
        const char *al = mod_use(mod, c->lib);
        if (!al || strcmp(al, "jawbreaker")) continue;
        if (c->args.n != 1 || c->args.v[0]->k != N_STR)
            jb_fail(path, c->line,
                    "jaw.extends 의 경로는 따옴표 안의 문자열 상수로 씁니다 (예: jaw.extends(\"enemy.jb\");)");
        if (mod->ext) jb_fail(path, c->line, "jaw.extends 는 파일마다 한 번만 씁니다 (부모 파일은 하나)");
        const char *raw = c->args.v[0]->str;
        char *n = path_resolve(raw, path);
        if (!n) jb_fail(path, c->line, "경로가 프로젝트 폴더 밖을 가리킵니다: %s", raw);
        if (!proj_file(n)) jb_fail(path, c->line, "프로젝트에 '%s' 파일이 없습니다", n);
        size_t L = strlen(n);
        if (L < 3 || strcmp(n + L - 3, ".jb"))
            jb_fail(path, c->line, "jaw.extends 는 .jb 코드 파일만 물려받습니다: %s", n);
        if (!strcmp(proj_file(n)->path, mod->file)) jb_fail(path, c->line, "자기 자신을 jaw.extends 할 수 없습니다");
        c->extOk = 1;
        c->taskPath = proj_file(n)->path;
        mod->extLine = c->line;
        mod->ext = loadTask(n);
    }
    Found f = {mod, NULL, 0};
    walkCalls(&mod->ast, findTask, &f);
    for (int i = 0; i < f.n; i++) {
        Node *c = f.v[i];
        const char *raw = c->args.v[0]->str;
        char *n = path_resolve(raw, path);
        if (!n) jb_fail(path, c->line, "경로가 프로젝트 폴더 밖을 가리킵니다: %s", raw);
        if (!proj_file(n)) jb_fail(path, c->line, "프로젝트에 '%s' 파일이 없습니다", n);
        size_t L = strlen(n);
        /* 파이썬 · C 파일 = 그 언어의 흐름 */
        if (rt_foreign_kind(n) && strcmp(c->name, "deBug")) {
            c->taskPath = proj_file(n)->path;
            foreignScan(c->taskPath);
            continue;
        }
        if (L < 3 || strcmp(n + L - 3, ".jb"))
            jb_fail(path, c->line, "%s 는 .jb (· .py · .js · .c · .cpp) 파일만 실행할 수 있습니다: %s", c->name, n);
        c->taskPath = proj_file(n)->path;
        if (!strcmp(
                c->name,
                "deBug")) { /* jaw.deBug("파일.jb") save as ("id"); — id 는 식 id.bugLine … 에 쓰므로 이름 꼴의 글자 상수 */
            if (!c->saveAs || c->saveAs->k != N_STR)
                jb_fail(
                    path, c->line,
                    "deBug 는 save as (\"id\") 로 이름을 정합니다 (예: jaw.deBug(\"tools/a.jb\") save as (\"a\");)");
            const char *id = c->saveAs->str;
            int ok = (id[0] == '_' || (id[0] >= 'A' && id[0] <= 'Z') || (id[0] >= 'a' && id[0] <= 'z'));
            for (const char *q = id; *q && ok; q++)
                ok = *q == '_' || (*q >= '0' && *q <= '9') || (*q >= 'A' && *q <= 'Z') || (*q >= 'a' && *q <= 'z');
            if (!ok)
                jb_fail(path, c->line,
                        "deBug 의 id 는 영문 · 숫자 · _ 로 된 이름이어야 합니다 (id.bugLine 처럼 씀 · 받은 값: \"%s\")",
                        id);
            dbg_add_id(jb_in(id));
        }
        loadTask(n);
    }
    free(f.v);
    return mod;
}

static char *stripComments(const char *s) {
    size_t L = strlen(s);
    char *o = jb_alloc(L + 1);
    size_t n = 0;
    for (size_t i = 0; i < L;) {
        if (s[i] == '/' && s[i + 1] == '/') {
            while (i < L && s[i] != '\n') i++;
            continue;
        }
        if (s[i] == '/' && s[i + 1] == '*') {
            const char *e = strstr(s + i + 2, "*/");
            i = e ? (size_t)(e - s) + 2 : L;
            continue;
        }
        o[n++] = s[i++];
    }
    o[n] = 0;
    return o;
}

static int hasLoadedRun(const char *src) { /* run … loadedAtStart — setup 하지 않아도 켜질 때 불러옴 */
    if (!strstr(src, "loadedAtStart")) return 0;
    char *s = stripComments(src);
    int r = 0;
    for (char *p = s; (p = strstr(p, "loadedAtStart")) && !r; p += 13) {
        char b = p > s ? p[-1] : ' ', a = p[13];
        if (b == '"' || b == '.' || b == '_' || isalnum((unsigned char)b) || a == '_' || isalnum((unsigned char)a))
            continue;
        r = 1;
    }
    free(s);
    return r;
}

static int hasBelongDecl(const char *src) { /* /\.\s*Belong(?:Obj|Scene)\s*\(/ */
    char *s = stripComments(src);
    int r = 0;
    for (char *p = s; *p && !r; p++) {
        if (*p != '.') continue;
        char *q = p + 1;
        while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
        if (!strncmp(q, "Belong", 6)) {
            q += 6;
            if (!strncmp(q, "Obj", 3)) q += 3;
            else if (!strncmp(q, "Scene", 5)) q += 5;
            else continue;
            while (*q == ' ' || *q == '\t' || *q == '\n' || *q == '\r') q++;
            if (*q == '(') r = 1;
        }
    }
    free(s);
    return r;
}

static Belong *belongAdd(Belong **arr, int *n, const char *id, const char *file) {
    Belong *b = NULL;
    for (int i = 0; i < *n; i++)
        if (!strcmp((*arr)[i].id, id)) b = &(*arr)[i];
    if (!b) {
        *arr = jb_realloc(*arr, sizeof(Belong) * (*n + 1));
        b = &(*arr)[(*n)++];
        b->id = id;
        b->files = NULL;
        b->n = 0;
    }
    for (int i = 0; i < b->n; i++)
        if (!strcmp(b->files[i], file)) return b;
    b->files = jb_realloc(b->files, sizeof(char *) * (b->n + 1));
    b->files[b->n++] = file;
    return b;
}

static int dimsEq(Info *a, int ty, const int *d) {
    return a->ty == ty && (ty != TY_MATRIX || (a->dims[0] == d[0] && a->dims[1] == d[1]));
}

/* ---------- 사용자 정의 타입: 모든 파일의 Type 을 모으고 형식 이름을 번호로 ---------- */
/* 함수 형식 글자 "func(int, matrix[1, 2], Vec) float" (parse.c 가 만듦) → TY_FN + 번호 */
static int fnTyText(const char *file, int line, const char **pp, int *dims) {
    const char *p = *pp;
    while (*p == ' ') p++;
    char w[128];
    int n = 0;
    while (*p && (isalnum((unsigned char)*p) || *p == '_' || (unsigned char)*p >= 0x80) && n < 127) w[n++] = *p++;
    w[n] = 0;
    int ty;
    if (!strcmp(w, "func") && *p == '(') {
        p++;
        int pt[64], pd[64][2], np = 0;
        while (*p == ' ') p++;
        if (*p != ')')
            for (;;) {
                if (np >= 64) jb_fail(file, line, "함수 형식의 매개변수가 너무 많습니다 (64개까지)");
                pd[np][0] = pd[np][1] = 0;
                pt[np] = fnTyText(file, line, &p, pd[np]);
                np++;
                while (*p == ' ') p++;
                if (*p == ',') {
                    p++;
                    continue;
                }
                break;
            }
        if (*p == ')') p++;
        while (*p == ' ') p++;
        int rt = 0, rd[2] = {0, 0};
        if (*p && *p != ',' && *p != ')') rt = fnTyText(file, line, &p, rd);
        ty = fn_sig(np, pt, (const int(*)[2])pd, rt, rd);
    } else if (!strcmp(w, "matrix") && *p == '[') {
        ty = TY_MATRIX;
        dims[0] = (int)strtol(p + 1, (char **)&p, 10);
        while (*p == ',' || *p == ' ') p++;
        dims[1] = (int)strtol(p, (char **)&p, 10);
        if (*p == ']') p++;
    } else {
        static const char *B[] = {"int", "float", "string", "bit", "list", "compound", "data"};
        static const int BT[] = {TY_INT, TY_FLOAT, TY_STRING, TY_BIT, TY_LIST, TY_COMPOUND, TY_DATA};
        ty = 0;
        for (int i = 0; i < 7; i++)
            if (!strcmp(w, B[i])) ty = BT[i];
        if (!ty) {
            ty = rec_find(w);
            if (!ty) jb_fail(file, line, "타입 '%s' 이(가) 없습니다 (Type %s{ … } 로 만듭니다)", w, w);
        }
    }
    *pp = p;
    return ty;
}

static void recTy(const char *file, int line, const char *nm, int *ty) {
    if (!strncmp(nm, "func(", 5)) {
        const char *p = nm;
        int d[2];
        *ty = fnTyText(file, line, &p, d);
        return;
    }
    int r = rec_find(nm);
    if (!r) jb_fail(file, line, "타입 '%s' 이(가) 없습니다 (Type %s{ … } 로 만듭니다)", nm, nm);
    *ty = r;
}

static void recWalk(NodeList *l, const char *file) {
    for (int i = 0; i < l->n; i++) {
        Node *s = l->v[i];
        if (!s) continue;
        if (s->k == N_VAR && s->tyName && !s->ty) recTy(file, s->line, s->tyName, &s->ty);
        if (s->k == N_FUNC) {
            if (s->tyName && !s->retTy) recTy(file, s->line, s->tyName, &s->retTy);
            for (int q = 0; q < s->nparams; q++)
                if (s->params[q].tyName && !s->params[q].ty)
                    recTy(file, s->line, s->params[q].tyName, &s->params[q].ty);
            if (rec_find(s->name))
                jb_fail(
                    file, s->line,
                    "함수 '%s' 은(는) 타입 이름과 같습니다 — %s(…) 는 타입을 만드는 데 씁니다 (함수 이름을 바꾸세요)",
                    s->name, s->name);
        }
        recWalk(&s->body, file);
        recWalk(&s->then, file);
        recWalk(&s->els, file);
    }
}

static void recCycle(int ti) {
    RecType *R = &JB_RECS[ti];
    if (R->state == 2) return;
    if (R->state == 1)
        jb_fail(R->file, R->line,
                "타입 '%s' 이(가) 자기 자신을 필드로 가집니다 (돌고 돎) — 여러 개를 담으려면 compound 필드를 씁니다",
                R->name);
    R->state = 1;
    for (int q = 0; q < R->nf; q++)
        if (isRec(R->f[q].ty)) recCycle(R->f[q].ty - TY_REC);
    R->state = 2;
}

static void recCollect(void) {
    JB_NREC = 0;
    Module **ms = jb_alloc(sizeof(Module *) * (P.nlibs + P.ntasks + 1));
    int nm = 0;
    for (int i = 0; i < P.nlibs; i++) ms[nm++] = P.libs[i];
    for (int i = 0; i < P.ntasks; i++) ms[nm++] = P.tasks[i];
    for (int m = 0; m < nm; m++)
        for (int i = 0; i < ms[m]->ast.n; i++) {
            Node *s = ms[m]->ast.v[i];
            if (s->k != N_TYPE) continue;
            int dup = rec_find(s->name);
            if (dup)
                jb_fail(ms[m]->file, s->line,
                        "타입 '%s' 이(가) 이미 있습니다 (%s:%d) — 타입 이름은 프로젝트 전체에서 하나입니다", s->name,
                        JB_RECS[dup - TY_REC].file, JB_RECS[dup - TY_REC].line);
            if (!s->fields.n)
                jb_fail(ms[m]->file, s->line, "타입 '%s' 에 필드가 없습니다 (예: Type %s{ var int call hp = 100; })",
                        s->name, s->name);
            JB_RECS = jb_realloc(JB_RECS, sizeof(RecType) * (JB_NREC + 1));
            RecType *R = &JB_RECS[JB_NREC++];
            memset(R, 0, sizeof *R);
            R->name = s->name;
            R->file = ms[m]->file;
            R->line = s->line;
            R->f = jb_calloc(sizeof(RecField) * s->fields.n);
            for (int q = 0; q < s->fields.n; q++) {
                Node *f = s->fields.v[q];
                for (int k = 0; k < R->nf; k++)
                    if (!strcmp(R->f[k].name, f->name))
                        jb_fail(ms[m]->file, f->line, "타입 '%s' 에 필드 '%s' 이(가) 두 번 있습니다", s->name, f->name);
                if (f->ty == TY_DATA) jb_fail(ms[m]->file, f->line, "타입의 필드에는 data 를 쓸 수 없습니다");
                if (f->tyName && !strncmp(f->tyName, "func(", 5) && !f->expr)
                    jb_fail(
                        ms[m]->file, f->line,
                        "함수 형식 필드 '%s' 에는 기본값 (함수 이름) 이 필요합니다 (예: var %s call %s = 함수이름;)",
                        f->name, f->tyName, f->name);
                RecField *rf = &R->f[R->nf++];
                rf->name = f->name;
                rf->tyName = f->tyName;
                rf->ty = f->ty;
                rf->def = f->expr;
                rf->line = f->line;
                if (f->hasDims) {
                    rf->dims[0] = f->dims[0];
                    rf->dims[1] = f->dims[1];
                    rf->hasDims = 1;
                }
            }
        }
    for (int i = 0; i < JB_NREC; i++)
        for (int q = 0; q < JB_RECS[i].nf; q++) { /* 필드의 타입 이름 */
            RecField *f = &JB_RECS[i].f[q];
            if (f->tyName && !f->ty) recTy(JB_RECS[i].file, f->line, f->tyName, &f->ty);
        }
    for (int m = 0; m < nm; m++)
        for (int i = 0; i < ms[m]->ast.n; i++) { /* 필드 노드 (검사기 N_TYPE) 도 같은 형식으로 */
            Node *s = ms[m]->ast.v[i];
            if (s->k != N_TYPE) continue;
            RecType *R = &JB_RECS[rec_find(s->name) - TY_REC];
            for (int q = 0; q < s->fields.n; q++) s->fields.v[q]->ty = R->f[q].ty;
        }
    for (int i = 0; i < JB_NREC; i++) recCycle(i);
    for (int m = 0; m < nm; m++) recWalk(&ms[m]->ast, ms[m]->file);
    free(ms);
}

/* JawHelper 의 jawCall — 짧은 JB 코드 (Use · var · run{ 명령 }) 하나를 실행 중에 검사 (오류는 jb_fail) */
Module *jb_snippet(const char *src) {
    Module *saveM = M;
    int sr = runK, sn = runN;
    Node *sf = curFn;
    int so = objCtx;
    Module *mod = jb_calloc(sizeof(Module));
    mod->name = jb_in("@JawHelper");
    mod->file = "JawHelper";
    mod->isLib = 0;
    int nt;
    Tok *t = jb_lex(src, mod->file, &nt);
    mod->ast = jb_parse(t, nt, mod->file, 0);
    bindUses(mod);
    jb_check(mod);
    M = saveM;
    runK = sr;
    runN = sn;
    curFn = sf;
    objCtx = so;
    return mod;
}

const char *JB_CHECK_REL; /* main.c 의 checkSrcOverride 가 정함 */

void jb_build(void) {
    if (!proj_file(P.main)) jb_fail("", 1, "실행할 .jb 파일이 없습니다: %s", P.main);
    if (rt_foreign_kind(P.main)) foreignScan(P.main);
    else loadTask(P.main); /* 시작 파일이 .py · .c 일 수 있음 */
    for (int i = 0; i < P.nfiles; i++) {
        const char *f = P.files[i].path;
        size_t L = strlen(f);
        if (L < 3 || strcmp(f + L - 3, ".jb") || task_by_path(f)) continue;
        if (hasBelongDecl(P.files[i].text) || hasLoadedRun(P.files[i].text)) loadTask(f);
    }
    /* Dev. 의 실시간 검사: 고치는 파일이 main 에서 닿지 않아도 (sendto · setup 없이) 검사 — .jb = 코드 파일처럼 ·
     * .jbl = 문법만 */
    if (JB_CHECK_REL) {
        size_t L = strlen(JB_CHECK_REL);
        SrcFile *sf = proj_file(JB_CHECK_REL);
        if (sf && L > 3 && !strcmp(JB_CHECK_REL + L - 3, ".jb") && !task_by_path(sf->path)) loadTask(sf->path);
        else if (sf && L > 4 && !strcmp(JB_CHECK_REL + L - 4, ".jbl")) (void)parseFile(sf->path, 1);
    }
    for (int i = 0; i < P.ntasks; i++) { /* jaw.extends 가 돌고 도는지 */
        Module *m = P.tasks[i];
        int k = 0;
        for (Module *a = m->ext; a && k < 64; a = a->ext, k++)
            if (a == m)
                jb_fail(m->file, m->extLine, "jaw.extends 가 돌고 돕니다 (부모를 따라가면 이 파일 '%s' 로 돌아옴)",
                        m->file);
    }
    /* run call 이름 — 한 파일 안에서는 겹치지 않게 (다른 파일끼리는 같은 이름 = 함께 멈춤 · 얼림) */
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i];
        for (int a = 0; a < m->ast.n; a++) {
            Node *x = m->ast.v[a];
            if (x->k != N_RUN || !x->name) continue;
            for (int b = 0; b < a; b++) {
                Node *y = m->ast.v[b];
                if (y->k == N_RUN && y->name && !strcmp(y->name, x->name))
                    jb_fail(m->file, x->line, "run 이름 '%s' 은(는) 이 파일 %d번째 줄에서 이미 썼습니다", x->name,
                            y->line);
            }
        }
    }
    for (int i = 0; i < P.ntasks; i++) { /* run call 이름 loadedAtStart — 이름은 프로젝트 전체에서 하나 */
        Module *m = P.tasks[i];
        for (int q = 0; q < m->ast.n; q++) {
            Node *s = m->ast.v[q];
            if (s->k != N_FUNC || !s->atStart) continue;
            m->hasStart = 1;
            for (int b = 0; b < m->nbelong; b++)
                if (m->belong[b].scene == 0)
                    jb_fail(
                        m->file, s->line,
                        "이 파일은 dis.BelongObj 로 귀속되어 있어 loadedAtStart 를 쓸 수 없습니다 — 귀속된 파일에서는 func 를 만들고 오브젝트id.%s(); 로 부릅니다",
                        s->name);
            if (spec(BUILTINS, s->name) || math_n(s->name) >= 0)
                jb_fail(m->file, s->line,
                        "loadedAtStart 의 이름 '%s' 은(는) 이미 있는 명령어 이름입니다 — 다른 이름을 씁니다", s->name);
            for (int j = 0; j <= i; j++) {
                Module *o = P.tasks[j];
                for (int k = 0; k < o->ast.n && (j < i || k < q); k++) {
                    Node *y = o->ast.v[k];
                    if (y->k == N_FUNC && y->atStart && !strcmp(y->name, s->name))
                        jb_fail(
                            m->file, s->line,
                            "loadedAtStart 의 이름 '%s' 은(는) %s 파일 %d번째 줄에서 이미 썼습니다 — 어느 파일에서나 부르므로 이름이 겹치면 안 됩니다",
                            s->name, o->file, y->line);
                }
            }
            for (int k = 0; k < m->ast.n; k++) {
                Node *y = m->ast.v[k];
                if (y->k == N_RUN && y->name && !strcmp(y->name, s->name))
                    jb_fail(m->file, s->line, "run 이름 '%s' 은(는) 이 파일 %d번째 줄에서 이미 썼습니다", s->name,
                            y->line);
            }
        }
    }
    recCollect(); /* Type — public 변수 · 함수 표보다 먼저 */
    for (int i = 0; i < P.ntasks; i++) { /* .jb 의 func — 메서드를 다른 파일에서 찾으므로 검사 전에 모두 모음 */
        Module *m = P.tasks[i];
        for (int q = 0; q < m->ast.n; q++) {
            Node *s = m->ast.v[q];
            if (s->k != N_FUNC) continue;
            if (mod_func(m, s->name)) jb_fail(m->file, s->line, "함수 '%s' 이(가) 중복 정의되었습니다", s->name);
            m->funcs = jb_realloc(m->funcs, sizeof(Node *) * (m->nfuncs + 1));
            m->funcs[m->nfuncs++] = s;
        }
        m->funcsDone = 1;
    }

    /* public 변수 */
    typedef struct {
        NodeList ast;
        const char *file;
    } Decl;

    Decl *ds = NULL;
    int nd = 0;
    for (int i = 0; i < P.nlibs; i++) {
        ds = jb_realloc(ds, sizeof(Decl) * (nd + 1));
        ds[nd].ast = P.libs[i]->ast;
        ds[nd].file = P.libs[i]->file;
        nd++;
    }
    for (int i = 0; i < P.ntasks; i++) {
        ds = jb_realloc(ds, sizeof(Decl) * (nd + 1));
        ds[nd].ast = P.tasks[i]->ast;
        ds[nd].file = P.tasks[i]->file;
        nd++;
    }
    for (int i = 0; i < P.nfiles; i++) {
        const char *f = P.files[i].path;
        size_t L = strlen(f);
        int isjb = L >= 3 && !strcmp(f + L - 3, ".jb"), isjbl = L >= 4 && !strcmp(f + L - 4, ".jbl");
        if (!isjb && !isjbl) continue;
        int loaded = 0;
        for (int q = 0; q < nd; q++)
            if (!strcmp(ds[q].file, f)) loaded = 1;
        if (loaded) continue;
        if (isjbl && strncmp(f, "lib/", 4)) continue;
        extern int jb_try_parse(const char *path, int isLib, NodeList *out);
        NodeList ast;
        if (!jb_try_parse(f, isjbl, &ast)) {
            badAdd(f, isjbl);
            continue;
        }
        ds = jb_realloc(ds, sizeof(Decl) * (nd + 1));
        ds[nd].ast = ast;
        ds[nd].file = f;
        nd++;
    }
    for (int q = 0; q < nd; q++)
        for (int i = 0; i < ds[q].ast.n; i++) {
            Node *s = ds[q].ast.v[i];
            if (s->k != N_VAR || !s->pub) continue;
            if (s->tyName && !s->ty) { /* 불러오지 않은 파일의 var public 타입 — 형식은 recCollect 가 모은 것에서 */
                if (strncmp(s->tyName, "func(", 5) && !rec_find(s->tyName)) continue;
                recTy(ds[q].file, s->line, s->tyName, &s->ty);
            }
            Info *ex_ = publicOf(s->name);
            if (ex_ && !dimsEq(ex_, s->ty, s->dims)) {
                char a[64], b[64];
                if (ex_->ty == TY_MATRIX) snprintf(a, sizeof a, "matrix[%d, %d]", ex_->dims[0], ex_->dims[1]);
                else snprintf(a, sizeof a, "%s", ty_name(ex_->ty));
                if (s->ty == TY_MATRIX) snprintf(b, sizeof b, "matrix[%d, %d]", s->dims[0], s->dims[1]);
                else snprintf(b, sizeof b, "%s", ty_name(s->ty));
                jb_fail(ds[q].file, s->line, "public 변수 '%s' 의 형식이 다릅니다 (%s:%d 에서는 %s, 여기서는 %s)",
                        s->name, ex_->file, ex_->line, a, b);
            }
            if (!ex_) {
                Info *in = info_new(s->name, s->ty, s->hasDims ? s->dims : NULL);
                in->kind = VK_PUBLIC;
                in->mod = "public";
                in->file = ds[q].file;
                in->line = s->line;
                P.publics = jb_realloc(P.publics, sizeof(Info *) * (P.npublics + 1));
                P.publics[P.npublics++] = in;
            }
        }
    free(ds);

    /* 귀속 */
    typedef struct {
        const char *file;
        const char *ids[16];
        int n;
    } Bound;

    Bound *bd = jb_calloc(sizeof(Bound) * (P.ntasks + 1));
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i];
        bd[i].file = m->file;
        for (int q = 0; q < m->nbelong; q++) {
            if (m->belong[q].scene == 1) {
                belongAdd(&P.sceneBelongs, &P.nsceneBelongs, m->belong[q].id, m->file);
                m->sceneBound = 1;
                continue;
            }
            int dup = 0;
            for (int k = 0; k < bd[i].n; k++)
                if (!strcmp(bd[i].ids[k], m->belong[q].id)) dup = 1;
            if (!dup && bd[i].n < 16) bd[i].ids[bd[i].n++] = m->belong[q].id;
            /* run belongObj 는 처음 파일에서도 오브젝트마다 */
            if (!strcmp(m->file, P.main) && m->belong[q].scene != 2) continue;
            belongAdd(&P.belongs, &P.nbelongs, m->belong[q].id, m->file);
        }
    }
    for (int i = 0; i < P.ntasks; i++) {
        Module *m = P.tasks[i];
        m->bound = bd[i].n > 0;
        /* 클래스 부품 = hookClass 하면 그 오브젝트가 자기 자신 */
        for (int q = 0; q < m->ast.n && !m->bound; q++) {
            Node *r = m->ast.v[q];
            if (r->k == N_RUN && r->str && !*r->str) m->bound = 1;
        }

        /* 파일 최상위 var + run{ } 바로 안의 var */
        typedef struct {
            Node *s;
            int runK;
        } OV;

        OV *ov = NULL;
        int nov = 0;
        for (Module *a = m; a; a = a->ext) /* 내 것 + jaw.extends 로 물려받은 파일 변수 */
            for (int q = 0; q < a->ast.n; q++) {
                Node *s = a->ast.v[q];
                if (s->k == N_VAR && !s->pub) {
                    ov = jb_realloc(ov, sizeof(OV) * (nov + 1));
                    ov[nov].s = s;
                    ov[nov].runK = -1;
                    nov++;
                }
            }
        int rk = 0;
        for (int q = 0; q < m->ast.n; q++) {
            Node *r = m->ast.v[q];
            if (r->k != N_RUN) continue;
            for (int k = 0; k < r->body.n; k++) {
                Node *s = r->body.v[k];
                if (s->k == N_VAR && !s->pub && !s->priv) { /* private 은 obj.id 로 못 읽음 */
                    ov = jb_realloc(ov, sizeof(OV) * (nov + 1));
                    ov[nov].s = s;
                    ov[nov].runK = rk;
                    nov++;
                }
            }
            rk++;
        }
        for (int q = 0; q < nov; q++) {
            Node *s = ov[q].s;
            for (int k = 0; k < bd[i].n; k++) {
                const char *id = bd[i].ids[k];
                int oi = -1;
                for (int z = 0; z < P.nobjVars; z++)
                    if (!strcmp(P.objVars[z].id, id)) oi = z;
                if (oi < 0) {
                    P.objVars = jb_realloc(P.objVars, sizeof(*P.objVars) * (P.nobjVars + 1));
                    oi = P.nobjVars++;
                    P.objVars[oi].id = id;
                    P.objVars[oi].v = NULL;
                    P.objVars[oi].n = 0;
                }
                Info *ex_ = NULL;
                for (int z = 0; z < P.objVars[oi].n; z++)
                    if (P.objVars[oi].v[z]->name == s->name) ex_ = P.objVars[oi].v[z];
                if (ex_ && !dimsEq(ex_, s->ty, s->dims))
                    jb_fail(m->file, s->line,
                            "오브젝트 '%s' 에 귀속된 파일들에서 변수 '%s' 의 형식이 다릅니다 (%s 과 여기)", id, s->name,
                            ex_->file);
                if (!ex_) {
                    Info *in = info_new(s->name, s->ty, s->hasDims ? s->dims : NULL);
                    in->file = m->file;
                    in->runK = ov[q].runK;
                    in->kind = VK_LOCAL;
                    P.objVars[oi].v = jb_realloc(P.objVars[oi].v, sizeof(Info *) * (P.objVars[oi].n + 1));
                    P.objVars[oi].v[P.objVars[oi].n++] = in;
                }
            }
        }
        free(ov);
    }
    for (int z = 0; z < P.nobjVars; z++)
        for (int q = 0; q < P.objVars[z].n; q++) {
            Info *i = P.objVars[z].v[q], *ex_ = parentVarOf(i->name);
            if (!ex_) {
                Info *in = info_new(i->name, i->ty, i->hasDims ? i->dims : NULL);
                in->kind = VK_PVAR;
                in->file = i->file;
                P.parentVars = jb_realloc(P.parentVars, sizeof(Info *) * (P.nparentVars + 1));
                P.parentVars[P.nparentVars++] = in;
            } else if (!dimsEq(ex_, i->ty, i->dims)) ex_->clash = i->file;
        }
    free(bd);
    for (int i = 0; i < P.ntasks; i++)
        if (P.tasks[i]->bound)
            for (Module *a = P.tasks[i]->ext; a; a = a->ext)
                a->bound = 1; /* 귀속된 파일의 부모도 그 오브젝트 기준 (obj.Xpos · "" id) */
    /* DisPlayer 와 obJector: 같은 장면에서만 못 씀 (실행 중 Brothers Burst · gfx.c sceneKind) — 다른 장면이면 한
     * 프로젝트에 같이 있어도 됨 */
    {
        int o = 0;
        for (int i = 0; i < P.ntasks + P.nlibs && !o; i++)
            o = mod_uses_lib(i < P.ntasks ? P.tasks[i] : P.libs[i - P.ntasks], OJE_ID);
        P.oje = o;
    }
    for (int i = 0; i < P.nlibs; i++) jb_check(P.libs[i]);
    for (int i = 0; i < P.ntasks; i++) { /* 부모 (jaw.extends) 를 먼저 — 변수를 물려받으므로 */
        Module *ch[64];
        int n = 0;
        for (Module *a = P.tasks[i]; a && n < 64 && !a->checked; a = a->ext) ch[n++] = a;
        while (n--) {
            ch[n]->checked = 1;
            jb_check(ch[n]);
        }
    }
}
