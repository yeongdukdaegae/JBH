/* u04b_interop.c — 함수 부르기 · 다른 언어와 주고받기
 * run.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* run call 이름 loadedAtStart { } 부르기 — 이름(); · jaw.runLoaded("이름"); (끝날 때까지 기다림)
 *   같은 파일에서 부르면 부른 쪽의 파일 변수 위에서 (func 와 같음) · 다른 파일에서 부르면 그 파일의 변수 위에서 */
static Env *loadedEnv(Module *m) { /* 가장 나중에 실행된 그 파일의 변수 · 실행된 적이 없으면 켜질 때 만들어 둔 것 */
    if (!m->startEnv) {
        Env *e = env_new(NULL);
        m->startEnv = e;
        const char *ps = C.selfNow;
        C.selfNow = NULL;
        rt_module_vars(m, e);
        C.selfNow = ps;
    }
    return m->startEnv;
}

static int loadedCall(Node *c, Module *m, Node *def, Env *env) {
    int own = 0;
    {
        int k = 0;
        for (Module *a = c->file ? task_by_path(c->file) : NULL; a && k < 64; a = a->ext, k++)
            if (a == m) own = 1;
    }
    Env *base = own ? envRoot(env) : loadedEnv(m);
    Dc *dc = dcOf(env);
    if (dc->n >= 200) RT(c, "run 부르기가 너무 깊습니다 (무한 재귀?)");
    Env *fenv = env_take(base);
    fenv->dc = dc;
    fenv->tk = env->tk;
    const char *ps = C.selfNow;
    if (!own) C.selfNow = NULL;
    dc->n++;
    int r = seq(&def->body, 0, fenv);
    dc->n--;
    C.selfNow = ps;
    if (r == S_RET) {
        v_free(&C.ret);
        r = S_OK;
    }
    if (r == S_GOTO)
        jb_fail(
            C.gotoFile, C.gotoAt,
            "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)",
            C.gotoLine, C.gotoLine);
    env_give(fenv);
    return r;
}

/* 오브젝트의 메서드 — hero.iceTea(…) · <태그>.iceTea(…) (태그면 그 메서드가 있는 오브젝트마다 · 없는 것은 건너뜀)
 *   그 오브젝트의 귀속 파일 (jaw.extends 부모 포함 · 내 것이 먼저) 의 func 를 그 오브젝트의 변수 · obj. (자기 자신)
 *     위에서 · 인자는 한 번만 계산 */
static int methCall(Node *c, Env *env, Value *out) {
    Node *d0 = c->tdef;
    int np = c->args.n;
    Value *av = jb_alloc(sizeof(Value) * (np + 1));
    for (int i = 0; i < np; i++) av[i] = chkd(ev(c->args.v[i], env), c->args.v[i]);
    if (out) *out = dflt(d0->retTy, d0->retDims);
    const char **ids = NULL;
    int n = gfx_method_targets(c, env, &ids), r = S_OK;
    for (int k = 0; k < n; k++) {
        Node *def = NULL;
        Env *ie = gfx_method_find(ids[k], c->name, &def);
        if (!ie) {
            if (c->tagCall) continue;
            RT(c, "오브젝트 '%s' 에 귀속된 파일에 메서드 '%s' 이(가) 없습니다", ids[k], c->name);
        }
        Dc *dc = dcOf(env);
        if (dc->n >= 200) RT(c, "함수 호출이 너무 깊습니다 (무한 재귀?)");
        Env *fenv = env_new(ie);
        fenv->dc = dc;
        fenv->tk = out ? NULL : env->tk;
        for (int i = 0; i < def->nparams; i++)
            env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims,
                    dcoD(v_copy(av[i]), def->params[i].ty, def->params[i].dims));
        const char *ps = C.selfNow;
        C.selfNow = ids[k];
        dc->n++;
        if (out && C.sync++ == 0) {
            C.syncNode = c;
            C.syncStart = perf_now();
        }
        int rr = seq(&def->body, 0, fenv);
        dc->n--;
        if (out) C.sync--;
        C.selfNow = ps;
        if (rr == S_GOTO)
            jb_fail(
                C.gotoFile, C.gotoAt,
                "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)",
                C.gotoLine, C.gotoLine);
        if (rr == S_RET) {
            if (out) {
                v_free(out);
                *out = C.ret;
            } else v_free(&C.ret);
            C.ret = v_num(0);
            rr = S_OK;
        }
        env_free(fenv);
        if (rr != S_OK) {
            if (out) {
                if (rr == S_SEND || rr == S_DEAD) C.sig = rr;
            } else r = rr;
            break;
        }
    }
    for (int i = 0; i < np; i++) v_free(&av[i]);
    free(av);
    free(ids);
    return r;
}

/* 함수 형식 변수로 부르기 — 문장 (out = NULL · 기다리는 명령 가능) · 식 (out · 값 함수처럼 기다리지 못함) */
static int fnvRun(Node *c, Env *env, Value *out) {
    Slot *sl = slot_of(c->info, c->name, env, c);
    int fi = sl->v.k == V_FN ? (int)sl->v.u.n : -1;
    if (fi < 0 || fi >= JB_NFNS) RT(c, "'%s' 에 함수가 들어 있지 않습니다", c->name);
    int n = c->args.n;
    Value *av = jb_alloc(sizeof(Value) * (n + 1));
    for (int i = 0; i < n; i++) av[i] = chkd(ev(c->args.v[i], env), c->args.v[i]);
    int r = rt_fn_invoke(fi, c, av, n, env, out);
    free(av);
    return r;
}

/* 함수 값 하나를 부름 — 값은 av (가져감) · 메서드 값은 그 오브젝트 (지금 귀속된 파일의 같은 이름 메서드) 위에서 */
int rt_fn_invoke(int fi, Node *c, Value *av, int n, Env *env, Value *out) {
    fn_retain(fi); /* 도는 동안 클로저가 지워지지 않게 (몸통이 그 변수를 바꿔도) */
    FnRef R = JB_FNS[fi];
    Node *def = R.def;
    Dc *dc = dcOf(env);
    Env *base;
    if (dc->n >= 200) RT(c, "함수 호출이 너무 깊습니다 (무한 재귀?)");
    if (R.obj) {
        gfx_need_obj(c); /* methCall 과 같은 오류 */
        Node *d2 = NULL;
        base = gfx_method_find(R.obj, def->name, &d2);
        if (!base) RT(c, "오브젝트 '%s' 에 귀속된 파일에 메서드 '%s' 이(가) 없습니다", R.obj, def->name);
        def = d2;
    } else base = fnEnv(&R, env);
    Env *fenv = env_new(base);
    fenv->dc = dc;
    fenv->tk = out ? NULL : env->tk;
    for (int i = 0; i < def->nparams && i < n; i++)
        env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims,
                dcoD(av[i], def->params[i].ty, def->params[i].dims));
    const char *prevSelf = C.selfNow;
    if (R.obj) C.selfNow = R.obj;
    dc->n++;
    if (out && C.sync++ == 0) {
        C.syncNode = c;
        C.syncStart = perf_now();
    }
    int r = seq(&def->body, 0, fenv);
    dc->n--;
    if (out) C.sync--;
    C.selfNow = prevSelf;
    if (r == S_GOTO)
        jb_fail(
            C.gotoFile, C.gotoAt,
            "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)",
            C.gotoLine, C.gotoLine);
    if (out) {
        if (r == S_RET) *out = C.ret;
        else {
            if (r == S_SEND || r == S_DEAD) C.sig = r;
            *out = dflt(def->retTy, def->retDims);
        }
        C.ret = v_num(0);
        r = S_OK;
        fnBind(out, env);
    } else if (r == S_RET) {
        v_free(&C.ret);
        r = S_OK;
    }
    env_free(fenv);
    fn_release(fi);
    return r;
}

static Value callValue(Node *c, Env *env) {
    Node *def = c->tdef;
    Dc *dc = dcOf(env);
    if (dc->n >= 200) RT(c, "함수 호출이 너무 깊습니다 (무한 재귀?)");
    if (c->target == M_METH) {
        Value out;
        methCall(c, env, &out);
        return out;
    }
    if (def->cfn) { /* 컴파일된 함수 (cgen.c) — 인자 · 깊이 · 8초 감시는 아래와 같게 */
        double sa[16], *a = def->nparams > 16 ? jb_alloc(sizeof(double) * def->nparams) : sa;
        for (int i = 0; i < def->nparams; i++) {
            Value v = dcoD(chkd(ev(c->args.v[i], env), c->args.v[i]), def->params[i].ty, def->params[i].dims);
            a[i] = v.k == V_NUM ? v.u.n : 0;
            v_free(&v);
        }
        dc->n++;
        if (C.sync++ == 0) {
            C.syncNode = c;
            C.syncStart = perf_now();
        }
        extern __thread int *JBC_DN;
        int *pdn = JBC_DN;
        JBC_DN = &dc->n;
        double r = ((double (*)(const double *))def->cfn)(a);
        JBC_DN = pdn;
        dc->n--;
        C.sync--;
        if (a != sa) free(a);
        return v_num(r);
    }
    Env *fenv = env_take(c->tmod->isLib ? lib_env(c->tmod->name) : envRoot(env));
    fenv->dc = dc;
    fenv->tk = NULL;
    for (int i = 0; i < def->nparams; i++)
        env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims,
                dcoD(chkd(ev(c->args.v[i], env), c->args.v[i]), def->params[i].ty, def->params[i].dims));
    const char *prevSelf = C.selfNow;
    dc->n++;
    if (C.sync++ == 0) {
        C.syncNode = c;
        C.syncStart = perf_now();
    }
    int r = seq(&def->body, 0, fenv);
    dc->n--;
    C.sync--;
    C.selfNow = prevSelf;
    Value out;
    if (r == S_RET) out = C.ret;
    else {
        if (r == S_GOTO)
            jb_fail(
                C.gotoFile, C.gotoAt,
                "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)",
                C.gotoLine, C.gotoLine);
        if (r == S_SEND || r == S_DEAD) C.sig = r;
        out = dflt(def->retTy, def->retDims);
    }
    C.ret = v_num(0);
    env_give(fenv);
    return out;
}

/* C · C++ · .jbx 에서 JB 함수 부르기 (엔진 1.8 · jdh.h 의 jdh_call) — "라이브러리id.함수" · 인자 JSON 배열 → 돌려준 값 JSON
 *   JB 가 부른 명령 · 값 안에서만 (EXT_NODE · 같은 스레드) · 값 함수처럼 그 안에서는 기다리는 명령을 못 씀 — 에디터의
 *     jbCallJson 과 같은 문구 */
static char *callDup(const char *fn, const char *args) { /* → malloc 한 JSON · 없는 함수 = NULL */
    if (!EXT_NODE)
        jdh_error("jdh_call 은 JB 가 부른 명령 · 값 안에서만 쓸 수 있습니다 (JDH_INIT · JDH_FRAME 에서는 안 됨)");
    const char *dot = fn ? strrchr(fn, '.') : NULL;
    if (!dot || dot == fn) return NULL;
    char lib[256];
    snprintf(lib, sizeof lib, "%.*s", (int)(dot - fn), fn);
    Module *m = NULL;
    for (int i = 0; i < NLIB_ENVS; i++)
        if (!strcmp(LIB_MODS[i]->name, lib)) m = LIB_MODS[i];
    Node *def = NULL;
    if (m)
        for (int i = 0; i < m->nfuncs; i++)
            if (!strcmp(m->funcs[i]->name, dot + 1)) def = m->funcs[i];
    if (!def) return NULL;
    Value a;
    int ok = args && *args ? json_parse(args, &a) : (a = v_list(1), 1);
    if (ok <= 0) jdh_error("jdh_call 의 인자는 JSON 배열이어야 합니다 (예: \"[1, \\\"a\\\"]\")");
    if (a.k != V_LIST) {
        Value l = v_list(1);
        list_push(l.u.l, a);
        a = l;
    }
    Node *at = EXT_NODE;
    if (a.u.l->n != def->nparams)
        RT(at, "'%s' 은(는) 값 %d개가 필요합니다 (jdh_call 이 넘긴 값: %d개)", fn, def->nparams, a.u.l->n);
    Dc *dc = &dc0;
    if (dc->n >= 200) RT(at, "함수 호출이 너무 깊습니다 (무한 재귀?)");
    Env *fenv = env_new(lib_env(m->name));
    fenv->dc = dc;
    fenv->tk = NULL;
    for (int i = 0; i < def->nparams; i++) {
        Value x = v_copy(a.u.l->items[i]);
        int ty = def->params[i].ty;
        int okt = ty == TY_STRING                                    ? x.k == V_STR
                  : (ty == TY_INT || ty == TY_FLOAT || ty == TY_BIT) ? x.k == V_NUM
                  : (ty == TY_LIST || ty == TY_COMPOUND)             ? x.k == V_LIST
                                                                     : ty == TY_DATA || ty == TY_ANY;
        if (!okt) {
            char *j = json_of(x);
            RT(at, "jdh_call: '%s' 의 %d번째 값 %s 은(는) %s 형식이 아닙니다", fn, i + 1, j, ty_name(ty));
        }
        if (x.k == V_LIST) {
            l_mut(&x);
            x.u.l->comp = ty == TY_COMPOUND;
        }
        env_def(fenv, def->params[i].name, ty, def->params[i].dims, dcoD(x, ty, def->params[i].dims));
    }
    v_free(&a);
    const char *prevSelf = C.selfNow;
    const char *pc = EXT_CUR;
    dc->n++;
    if (C.sync++ == 0) {
        C.syncNode = at;
        C.syncStart = perf_now();
    }
    int r = seq(&def->body, 0, fenv);
    dc->n--;
    C.sync--;
    C.selfNow = prevSelf;
    EXT_CUR = pc;
    EXT_NODE = at;
    Value res = r == S_RET ? C.ret : dflt(def->retTy, def->retDims);
    C.ret = v_num(0);
    env_free(fenv);
    char *j = def->retTy ? json_of(res) : jb_strdup("0");
    v_free(&res);
    return j;
}

/* ---- JawHelper: C · 파이썬 파일을 .jb 처럼 실행 (jaw.setup · sendto · setUpJaw · sendJaw) ----
 *   흐름 하나 = 스레드 하나 (run 과 같음 · 전역 잠금 아래) · C 는 JAW_MAIN 함수 · 파이썬은 파일 맨 위부터
 *   sendJaw: 이 흐름은 여기서 끝나고 그 파일로 넘어감 (C 는 setjmp · longjmp · 파이썬은 예외) */
int rt_foreign_kind(const char *p) {
    size_t L = p ? strlen(p) : 0;
    if (L > 3 && !strcmp(p + L - 3, ".py")) return 1;
    if ((L > 2 && !strcmp(p + L - 2, ".c")) || (L > 4 && !strcmp(p + L - 4, ".cpp"))) return 2;
    if (L > 3 && (!strcmp(p + L - 3, ".js") || !strcmp(p + L - 4, ".mjs"))) return 3; /* JS (QuickJS · js.c) */
    return 0;
}

static const JdhLib *cflowLib(const char *path) { /* jdh 가 정한 이름 (src_ + 경로의 영문 · 숫자 밖은 _) */
    char *id = jb_fmt("src_%s", path);
    for (char *q = id + 4; *q; q++)
        if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9'))) *q = '_';
    const JdhLib *r = NULL;
    for (int i = 0; i < JDH_NLIBS; i++)
        if (!strcmp(JDH_LIBS[i].id, id)) r = &JDH_LIBS[i];
    free(id);
    return r;
}
#ifndef JB_WASM
#include <setjmp.h>
static __thread jmp_buf *CFLOW_J;
static __thread const char *CFLOW_TO;
#endif
static int runForeign(const char *path) {
    for (;;) {
        const char *next = NULL;
        if (rt_foreign_kind(path) == 1) next = py_flow(path);
        else if (rt_foreign_kind(path) == 3) {
            extern const char *js_flow(const char *);
            next = js_flow(path);
        } else {
#ifdef JB_WASM
            jb_fail(path, 0, "C 파일을 흐름으로 실행하는 것 (JAW_MAIN) 은 아직 EXE 에서만 됩니다");
#else
            const JdhLib *L = cflowLib(path);
            if (!L || !L->main)
                jb_fail(
                    path, 0,
                    "C 파일 '%s' 을(를) 실행할 수 없습니다 — JAW_MAIN { } 이 있어야 하고, jdh run (· build) 으로 실행해야 EXE 에 컴파일되어 들어갑니다",
                    path);
            jmp_buf j;
            jmp_buf *sv = CFLOW_J;
            CFLOW_J = &j;
            const char *svc = EXT_CUR;
            if (!setjmp(j)) {
                EXT_CUR = L->id;
                L->main();
            } else next = CFLOW_TO;
            CFLOW_J = sv;
            EXT_CUR = svc;
#endif
        }
        if (!next) return S_OK;
        rt_sys("→ sendJaw %s", next);
        if (!rt_foreign_kind(next)) return rt_run_task_here(next);
        path = next;
    }
}

/* C · 파이썬이 준 경로 → 프로젝트 파일 (프로젝트 맨 위 기준 · .jb 는 검사 때 읽어 둔 것만) */
static const char *flowPath(const char *raw, const char *what) {
    char *n = path_resolve(raw ? raw : "", "");
    if (!n || !proj_file(n)) {
        char sh[200];
        snprintf(sh, sizeof sh, "%.180s", raw ? raw : "");
        free(n);
        jb_fail("", 0, "%s: 프로젝트에 '%s' 파일이 없습니다", what, sh);
    }
    const char *p = proj_file(n)->path;
    free(n);
    if (!rt_foreign_kind(p)) {
        size_t L = strlen(p);
        if (L < 3 || strcmp(p + L - 3, ".jb"))
            jb_fail("", 0, "%s: .jb · .py · .c · .cpp 파일만 실행할 수 있습니다 (%s)", what, p);
    }
    /* .jb · .py · .c 모두 같은 규칙 */
    if (rt_foreign_kind(p) ? !foreign_seen(p) : !task_by_path(p))
        jb_fail("", 0,
                "%s(\"%s\"): 검사 때 찾지 못한 파일입니다 — 경로를 따옴표 안의 글자 상수로 적어야 실행 전에 검사됩니다",
                what, p);
    return p;
}

void jdh_jaw_setup(const char *raw) {
    const char *p = flowPath(raw, "setUpJaw");
    if (rt_alive() >= 4096) jb_fail("", 0, "setUpJaw 으로 동시에 실행 중인 파일이 너무 많습니다");
    rt_sys("⇉ setUpJaw %s", p);
    if (!rt_scene_only(p)) rt_setup_task(p, NULL);
}

void jdh_jaw_send(const char *raw) {
    const char *p = flowPath(raw, "sendJaw");
#ifndef JB_WASM
    if (!CFLOW_J)
        jb_fail(
            "", 0,
            "sendJaw 는 jaw.setup · sendto 로 실행한 C 파일 (JAW_MAIN) 의 흐름 안에서만 씁니다 — JB 가 부른 C 함수 안에서는 못 씀");
    CFLOW_TO = p;
    longjmp(*CFLOW_J, 1);
#else
    (void)p;
    jb_fail("", 0, "sendJaw 는 아직 EXE 에서만 됩니다");
#endif
}

/* (0.10.2) 전송 — jaw.transmittToOther("id", 값[, 형식]) · 모든 언어 (JB · C · 파이썬 · JS) 가 같은 우편함 (전역 잠금 안)
 *   내용은 글자로 둠: string = 그대로 · 다른 형식 = JSON · 형식 = "int" · "float" · "bit" · "string" · "matrix[행,
 *     열]" · "list" · "compound"
 *   받기: isTransmitted / jaw.isTmed (bit) = 아직 읽지 않은 것이 있음 · transmittContent / jaw.TmCn = 가장 최근 내용
 *     (형식을 적으면 그 형식으로 · 다르면 오류) · 읽으면 isTmed = 0 */
typedef struct {
    char *id, *msg, *rd, *ty;
    int fresh;
} TmBox;

static TmBox *TMS;
static int NTM, CTM;

static TmBox *tmFind(const char *id, int make) {
    for (int i = 0; i < NTM; i++)
        if (!strcmp(TMS[i].id, id)) return &TMS[i];
    if (!make) return NULL;
    if (NTM >= 65536) jb_fail("", 0, "transmittToOther: 전송 id 가 너무 많습니다 (65536 개까지)");
    if (NTM == CTM) {
        CTM = CTM ? CTM * 2 : 16;
        TMS = realloc(TMS, sizeof *TMS * CTM);
    }
    TmBox *t = &TMS[NTM++];
    t->id = jb_strdup(id);
    t->msg = NULL;
    t->rd = NULL;
    t->ty = NULL;
    t->fresh = 0;
    return t;
}

static char *tmTyNorm(const char *ty,
                      const char *who) { /* 형식 글자를 한 꼴로 ("matrix[2,3]" → "matrix[2, 3]") · 모르는 형식 = 오류 */
    if (!ty || !*ty) return jb_strdup("string");
    static const char *K[] = {"int", "float", "bit", "string", "list", "compound"};
    for (int i = 0; i < 6; i++)
        if (!strcmp(ty, K[i])) return jb_strdup(K[i]);
    if (!strcmp(ty, "double")) return jb_strdup("float");
    int r, c;
    if (!strncmp(ty, "matrix[", 7) && sscanf(ty + 7, "%d ,%d", &r, &c) == 2 && r >= 1 && c >= 1 && strchr(ty, ']'))
        return jb_fmt("matrix[%d, %d]", r, c);
    char sh[60];
    snprintf(sh, sizeof sh, "%.50s", ty);
    jb_fail("", 0,
            "%s: 형식 \"%s\" 은(는) 쓸 수 없습니다 (int · float · bit · string · matrix[행, 열] · list · compound)",
            who, sh);
    return NULL;
}

void jdh_jaw_transmit(const char *id, const char *msg, const char *ty) {
    if (!id || !*id) jb_fail("", 0, "transmittToOther: 전송 id 가 비었습니다");
    char *t = tmTyNorm(ty, "transmittToOther");
    const char *m = msg ? msg : "";
    if (strcmp(t, "string")) { /* C · 파이썬 · JS 가 보낸 글자가 그 형식인지 */
        int ok;
        if (!strcmp(t, "int") || !strcmp(t, "float") || !strcmp(t, "bit")) {
            char *e;
            strtod(m, &e);
            while (*e == ' ') e++;
            ok = *m && !*e;
        } else {
            Value v;
            ok = json_parse(m, &v) > 0;
            if (ok) {
                ok = v.k == V_LIST;
                v_free(&v);
            }
        }
        if (!ok) {
            char sh[60];
            snprintf(sh, sizeof sh, "%.50s", m);
            char *tt = t;
            jb_fail(
                "", 0,
                "transmittToOther(\"%s\"): 내용 \"%s\" 은(는) %s 가 아닙니다 (string 이 아니면 JSON 글자로 보냅니다)",
                id, sh, tt);
        }
    }
    TmBox *b = tmFind(id, 1);
    free(b->msg);
    free(b->ty);
    b->msg = jb_strdup(m);
    b->ty = t;
    b->fresh = 1;
}

int jdh_jaw_tmed(const char *id) {
    TmBox *t = id ? tmFind(id, 0) : NULL;
    return t && t->fresh;
}

const char *jdh_jaw_tmty(const char *id) {
    TmBox *t = id ? tmFind(id, 0) : NULL;
    return t && t->ty ? t->ty : "";
} /* 온 형식 ("" = 온 적 없음) */

const char *jdh_jaw_tmcn(
    const char *id,
    const char
        *want) { /* 돌려준 글자는 같은 id 를 다시 읽을 때까지 그대로 · want = 받을 형식 (NULL · "" = 검사 안 함) */
    TmBox *t = id ? tmFind(id, 0) : NULL;
    if (want && *want) {
        char *w = tmTyNorm(want, "transmittContent");
        if (!t) {
            free(w);
            jb_fail("", 0, "TmCn(\"%s\"): 아직 온 것이 없습니다 (isTmed 로 먼저 확인)", id ? id : "");
        }
        if (strcmp(w, t->ty)) {
            char sh[160];
            snprintf(sh, sizeof sh, "TmCn(\"%.60s\"): %s 로 왔습니다 (%s 로 받으려 함)", id, t->ty, w);
            free(w);
            jb_fail("", 0, "%s", sh);
        }
        free(w);
    }
    if (!t) return "";
    free(t->rd);
    t->rd = jb_strdup(t->msg ? t->msg : "");
    t->fresh = 0;
    return t->rd;
}

static Value tmDecode(Node *e, const char *ty, const char *txt) { /* JB 의 jaw.TmCn("id", 형식) → 값 */
    if (!strcmp(ty, "string")) return v_str(txt);
    if (!strcmp(ty, "int") || !strcmp(ty, "float") || !strcmp(ty, "bit")) return v_num(strtod(txt, NULL));
    char *o = jb_obj_pairs(txt);
    Value v;
    int ok = json_parse(o ? o : txt, &v) > 0;
    free(o);
    if (!ok || v.k != V_LIST) RT(e, "TmCn: %s 로 바꿀 수 없는 내용입니다", ty);
    if (!strncmp(ty, "matrix[", 7)) {
        int r = 0, c = 0;
        sscanf(ty + 7, "%d, %d", &r, &c);
        Value m = v_mat(r, c);
        List *L = v.u.l;
        int bad = 0;
        if (r == 1 && L->n == c && (c == 0 || L->items[0].k == V_NUM)) {
            for (int j = 0; j < c; j++) {
                if (L->items[j].k != V_NUM) bad = 1;
                else m.u.m->d[j] = L->items[j].u.n;
            }
        } else if (L->n == r) {
            for (int i = 0; i < r && !bad; i++) {
                Value row = L->items[i];
                if (row.k != V_LIST || row.u.l->n != c) {
                    bad = 1;
                    break;
                }
                for (int j = 0; j < c; j++) {
                    if (row.u.l->items[j].k != V_NUM) bad = 1;
                    else m.u.m->d[i * c + j] = row.u.l->items[j].u.n;
                }
            }
        } else bad = 1;
        v_free(&v);
        if (bad) {
            v_free(&m);
            RT(e, "TmCn: 내용이 %s 모양이 아닙니다", ty);
        }
        return m;
    }
    v.u.l->comp = !strcmp(ty, "compound");
    return v;
}

/* 차례를 놓고 기다림 (jaw.wait 와 같음 · 집 변수는 놓을 때 · 받을 때 맞춤) */
void jdh_jaw_wait(double ms) {
    if (!(ms >= 0)) ms = 0;
    rt_sleep_ms(ms);
}

void *jdh_jaw_var(const char *name, int kind, int rows, int cols) { /* kind: 1 int · 2 float · 3 bit · 4 matrix */
    static const char *KN[] = {"", "int", "float", "bit", "matrix"};
    int ty, r, c;
    void *p;
    if (!HOUSE)
        jb_fail("", 0, "jawVar(\"%s\"): 변수 집이 없습니다 — JB 에서 jaw.setVarHouse(공유 버퍼); 를 먼저 씁니다",
                name ? name : "");
    if (!name || !house_find(name, &ty, &r, &c, &p))
        jb_fail("", 0, "jawVar(\"%s\"): 집에 그 변수가 없습니다 — JB 의 var house … call %s 이 먼저 실행되어야 합니다",
                name ? name : "", name ? name : "");
    int want = ty == TY_INT ? 1 : ty == TY_FLOAT ? 2 : ty == TY_BIT ? 3 : 4;
    if (kind && kind != want)
        jb_fail("", 0, "jawVar(\"%s\"): 집의 '%s' 은(는) %s 입니다 (%s 로 가져오려 함)", name, name,
                ty == TY_MATRIX ? "matrix" : KN[want], kind >= 1 && kind <= 4 ? KN[kind] : "?");
    if (want == 4 && (rows || cols) && (rows != r || cols != c))
        jb_fail("", 0, "jawVar(\"%s\"): 집의 '%s' 은(는) matrix[%d, %d] 입니다 (matrix[%d, %d] 로 가져오려 함)", name,
                name, r, c, rows, cols);
    return p;
}

void *jdh_jaw_house(int bytes, int *n) { /* 집이 없으면 만듦 (파이썬 · C 가 시작 파일일 때) · 있으면 그것 */
    if (!HOUSE) {
        if (!(bytes >= 1 && bytes <= 1073741824))
            jb_fail("", 0, "jawHouse 의 크기는 1 ~ 1073741824 바이트입니다 (받은 값: %d)", bytes);
        Value v = v_data_own(jb_calloc((size_t)bytes), (size_t)bytes);
        v.u.dt->shared = 1;
        HOUSE = v.u.dt;
    }
    if (n) *n = (int)HOUSE->n;
    return HOUSE->b;
}

int jdh_call(const char *fn, const char *args, char *out, int n) {
    char *j = callDup(fn, args);
    if (!j) return -1;
    int L = (int)strlen(j);
    if (out && n > 0) {
        int k = L < n - 1 ? L : n - 1;
        memcpy(out, j, k);
        out[k] = 0;
    }
    free(j);
    return L;
}

/* 파이썬 jb.call (py.c) — 오류가 나도 파이썬 안에서 멈추지 않게 잡아 "e글" 로 돌려줌 · 성공 = "j" + JSON */
typedef struct {
    int dcn, sync;
    const char *self, *cur;
    Node *node;
} CallSave;

static CallSave CSV;

static void callSave(void) {
    CSV.dcn = dc0.n;
    CSV.sync = C.sync;
    CSV.self = C.selfNow;
    CSV.cur = EXT_CUR;
    CSV.node = EXT_NODE;
}

void jdh__save(void);
void jdh__restore(void);

static void callRestore(void) {
    dc0.n = CSV.dcn;
    C.sync = CSV.sync;
    C.selfNow = CSV.self;
    EXT_CUR = CSV.cur;
    EXT_NODE = CSV.node;
}

void jdh__save(void) { callSave(); } /* (0.10.2) 파이썬 · JS 의 JawHelper 가 오류를 그 언어의 예외로 바꿀 때 */

void jdh__restore(void) { callRestore(); }

static char *callRes(const char *fn, char *j) {
    if (!j) return jb_fmt("eJB 함수 '%s' 이(가) 없습니다 (Use 한 .jbl 의 '별칭.함수' 꼴로 적습니다)", fn ? fn : "");
    char *r = jb_fmt("j%s", j);
    free(j);
    return r;
}
#ifndef JB_WASM
#include <setjmp.h>
extern __thread jmp_buf *JB_CATCH;
extern __thread char JB_CATCH_MSG[1024];
extern __thread const char *JB_CATCH_FILE;
extern __thread int JB_CATCH_LINE;
#else
extern char JB_CATCH_MSG[1024];
extern const char *JB_CATCH_FILE;
extern int JB_CATCH_LINE;
#endif
static char *callErr(void) {
    if (JB_CATCH_FILE && *JB_CATCH_FILE) return jb_fmt("e%s (%s:%d)", JB_CATCH_MSG, JB_CATCH_FILE, JB_CATCH_LINE);
    return jb_fmt("e%s", JB_CATCH_MSG);
}
#ifndef JB_WASM
char *jdh__call_safe(const char *fn, const char *args) {
    callSave();
    jmp_buf jb;
    jmp_buf *prev = JB_CATCH;
    JB_CATCH = &jb;
    if (setjmp(jb)) {
        JB_CATCH = prev;
        callRestore();
        return callErr();
    }
    char *j = callDup(fn, args);
    JB_CATCH = prev;
    return callRes(fn, j);
}
#else
int PY_TRY; /* wasm.c 의 jb_fail: 켜져 있으면 글을 남기고 jbw_throw(4) → wasm/jbw/ 가 잡아 jbw_py_fail */

__attribute__((export_name("jbw_py_call"))) char *jbw_py_call(const char *fn, const char *args) {
    callSave();
    PY_TRY = 1;
    char *j = callDup(fn, args);
    PY_TRY = 0;
    return callRes(fn, j);
}

__attribute__((export_name("jbw_py_fail"))) char *jbw_py_fail(void) {
    PY_TRY = 0;
    callRestore();
    return callErr();
}
#endif
/* ---- JawHelper 의 jawCall — C · 파이썬이 엔진 명령을 바로 ("라이브러리.명령", JSON 인자) ----
 *   "DisPlayer.setObjPos" · 별칭 ("dis.setObjPos" — jawUse("DisPlayer", "dis") 로 정한 것)
 *   인자 형식 (JSON 글자에서): 따옴표 = string · true / false = bit · 점 · e 가 없는 숫자 = int · 있으면 float · 숫자
 *     배열 = matrix[1, n] · 숫자 배열의 배열 = matrix[r, c] · 그 밖 = compound
 *   명령 + 인자 형식마다 한 번만 검사 (JB 코드 조각) 하고 다시 씀 — 값을 돌려주는 명령이면 그 값을 JSON 으로 */
typedef struct {
    const char *id, *al;
} JUse;

static JUse *JUSES;
static int NJUSE;

void jdh_jaw_use(const char *id, const char *alias) {
    if (!id || !alias || !*id || !*alias) return;
    for (int i = 0; i < NJUSE; i++)
        if (!strcmp(JUSES[i].al, alias)) {
            JUSES[i].id = jb_in(id);
            return;
        }
    JUSES = jb_realloc(JUSES, sizeof(JUse) * (NJUSE + 1));
    JUSES[NJUSE].id = jb_in(id);
    JUSES[NJUSE].al = jb_in(alias);
    NJUSE++;
}

typedef struct {
    const char *key;
    Module *m;
    int val, na;
} Snip;

static Snip *SNIPS;
static int NSNIP;

static const char *jsSkip(const char *p) { /* 값 하나 건너뜀 */
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p == '"') {
        p++;
        while (*p && *p != '"') {
            if (*p == '\\' && p[1]) p++;
            p++;
        }
        return *p ? p + 1 : p;
    }
    if (*p == '[' || *p == '{') {
        int d = 0;
        char q = 0;
        for (; *p; p++) {
            if (q) {
                if (*p == '\\' && p[1]) p++;
                else if (*p == '"') q = 0;
                continue;
            }
            if (*p == '"') q = 1;
            else if (*p == '[' || *p == '{') d++;
            else if (*p == ']' || *p == '}') {
                if (--d == 0) return p + 1;
            }
        }
        return p;
    }
    while (*p && *p != ',' && *p != ']') p++;
    return p;
}

static void jsType(const char *a, const char *e, char *o, size_t on) { /* 값 하나의 JB 형식 */
    while (a < e && (*a == ' ' || *a == '\t' || *a == '\n' || *a == '\r')) a++;
    if (*a == '"') {
        snprintf(o, on, "string");
        return;
    }
    if (*a == 't' || *a == 'f') {
        snprintf(o, on, "bit");
        return;
    }
    if (*a == '[') { /* 숫자만 → 행렬 · 아니면 compound */
        int rows = 0, cols = -1, cur = 0, depth = 0, nested = 0, ok = 1, any = 0;
        for (const char *p = a; p < e && ok; p++) {
            if (*p == '[') {
                depth++;
                if (depth == 2) {
                    nested = 1;
                    cur = 0;
                    any = 0;
                }
                if (depth > 2) ok = 0;
            } else if (*p == ']') {
                if (depth == 2) {
                    cur += any;
                    if (cols < 0) cols = cur;
                    else if (cols != cur) ok = 0;
                    rows++;
                } else if (depth == 1 && !nested) {
                    cur += any;
                    rows = 1;
                    cols = cur;
                }
                depth--;
            } else if (*p == ',') {
                if ((depth == 2) || (depth == 1 && !nested)) {
                    cur += any;
                    any = 0;
                }
            } else if (*p == '-' || *p == '.' || (*p >= '0' && *p <= '9') || *p == 'e' || *p == 'E' || *p == '+')
                any = 1;
            else if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') ok = 0;
        }
        if (ok && rows > 0 && cols > 0) snprintf(o, on, "matrix[%d, %d]", rows, cols);
        else snprintf(o, on, "compound");
        return;
    }
    for (const char *p = a; p < e; p++)
        if (*p == '.' || *p == 'e' || *p == 'E') {
            snprintf(o, on, "float");
            return;
        }
    snprintf(o, on, "int");
}

static Snip *snipOf(const char *cmd, const char *args) {
    const char *dot = strchr(cmd, '.');
    if (!dot || dot == cmd)
        jb_fail("", 0, "jawCall(\"%s\"): \"라이브러리.명령\" 꼴로 적습니다 (예: \"DisPlayer.setObjPos\")", cmd);
    char lib[128];
    snprintf(lib, sizeof lib, "%.*s", (int)(dot - cmd), cmd);
    const char *id = lib;
    for (int i = 0; i < NJUSE; i++)
        if (!strcmp(JUSES[i].al, lib)) id = JUSES[i].id;
    char *tys = jb_strdup(""), *decl = jb_strdup(""), *call = jb_strdup("");
    int na = 0;
    const char *p = args;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p == '[') {
        p++;
        for (;;) {
            while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
            if (!*p || *p == ']') break;
            const char *e = jsSkip(p);
            char ty[48];
            jsType(p, e, ty, sizeof ty);
            char *t2 = jb_fmt("%s%s;", tys, ty);
            free(tys);
            tys = t2;
            t2 = jb_fmt("%svar %s call __a%d;\n", decl, ty, na);
            free(decl);
            decl = t2;
            t2 = jb_fmt("%s%s__a%d", call, na ? ", " : "", na);
            free(call);
            call = t2;
            na++;
            p = e;
            while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
            if (*p == ',') p++;
        }
    }
    char *key = jb_fmt("%s|%s(%s)", id, dot + 1, tys);
    free(tys);
    for (int i = 0; i < NSNIP; i++)
        if (!strcmp(SNIPS[i].key, key)) {
            free(key);
            free(decl);
            free(call);
            return &SNIPS[i];
        }
    Module *m = NULL;
    int val = 1;
    { /* 값을 돌려주는 명령인지 먼저 (안 되면 문장으로) */
        char *src =
            jb_fmt("Use %s call __L;\n%srun{ var compound call __jr = [__L.%s(%s)]; }\n", id, decl, dot + 1, call);
#ifndef JB_WASM
        jmp_buf jb;
        jmp_buf *prev = JB_CATCH;
        JB_CATCH = &jb;
        if (!setjmp(jb)) m = jb_snippet(src);
        JB_CATCH = prev;
#endif
        free(src);
    }
    if (!m) {
        val = 0;
        char *src = jb_fmt("Use %s call __L;\n%srun{ __L.%s(%s); }\n", id, decl, dot + 1, call);
        m = jb_snippet(src);
        free(src);
    }
    free(decl);
    free(call);
    SNIPS = jb_realloc(SNIPS, sizeof(Snip) * (NSNIP + 1));
    SNIPS[NSNIP] = (Snip){key, m, val, na};
    return &SNIPS[NSNIP++];
}

static Value jsToTy(Value v, int ty) { /* JSON 값 → 그 칸의 형식 (행렬은 리스트에서) */
    if (ty != TY_MATRIX || v.k != V_LIST) return v;
    List *L = v.u.l;
    int r = L->n, c = 1, nested = r && L->items[0].k == V_LIST;
    if (nested) c = L->items[0].u.l->n;
    else {
        c = r;
        r = 1;
    }
    Value m = v_mat(r, c);
    for (int i = 0; i < r; i++)
        for (int j = 0; j < c; j++) {
            Value x = nested
                          ? (L->items[i].k == V_LIST && j < L->items[i].u.l->n ? L->items[i].u.l->items[j] : v_num(0))
                          : L->items[j];
            m.u.m->d[i * c + j] = x.k == V_NUM ? x.u.n : 0;
        }
    v_free(&v);
    return m;
}

char *rt_jaw_call(const char *cmd, const char *args) { /* → JSON (값) 또는 NULL (문장) · 오류는 jb_fail */
    Snip *s = snipOf(cmd ? cmd : "", args && *args ? args : "[]");
    Env *env = env_new(NULL);
    rt_module_vars(s->m, env);
    if (s->na) {
        Value a;
        if (json_parse(args, &a) <= 0 || a.k != V_LIST)
            jb_fail("", 0, "jawCall(\"%s\"): 인자는 JSON 배열입니다 (받은 것: %.60s)", cmd, args);
        for (int i = 0; i < s->na && i < a.u.l->n; i++) {
            char nm[16];
            snprintf(nm, sizeof nm, "__a%d", i);
            Slot *sl = env_get(env, jb_in(nm));
            if (!sl) continue;
            Value x = jsToTy(v_copy(a.u.l->items[i]), sl->ty);
            if (sl->ty == TY_BIT && x.k == V_NUM) x.u.n = x.u.n != 0;
            v_free(&sl->v);
            sl->v = x;
        }
        v_free(&a);
    }
    Node *run = NULL;
    for (int i = 0; i < s->m->ast.n; i++)
        if (s->m->ast.v[i]->k == N_RUN) run = s->m->ast.v[i];
    Env *renv = env_new(env);
    renv->tk = NULL;
    const char *svExt = EXT_CUR;
    seq(&run->body, 0, renv);
    EXT_CUR = svExt;
    char *out = NULL;
    if (s->val) {
        Slot *r = env_get(renv, jb_in("__jr"));
        if (r && r->v.k == V_LIST && r->v.u.l->n) out = json_of(r->v.u.l->items[0]);
    }
    env_free(renv);
    env_free(env);
    return out;
}

/* C: 오류는 게임 오류 · 돌려준 값 (JSON) 을 out 에 · 길이 (없으면 0) */
int jdh_jaw_cmd(const char *cmd, const char *args, char *out, int n) {
    char *j = rt_jaw_call(cmd, args);
    int L = j ? (int)strlen(j) : 0;
    if (out && n > 0) {
        snprintf(out, (size_t)n, "%s", j ? j : "");
    }
    free(j);
    return L;
}
#ifndef JB_WASM
char *jdh__jawcall_safe(const char *cmd, const char *args) { /* 파이썬: 오류를 "e…" 로 */
    callSave();
    jmp_buf jb;
    jmp_buf *prev = JB_CATCH;
    JB_CATCH = &jb;
    if (setjmp(jb)) {
        JB_CATCH = prev;
        callRestore();
        return callErr();
    }
    char *j = rt_jaw_call(cmd, args);
    JB_CATCH = prev;
    if (!j) return jb_strdup("n");
    char *r = jb_fmt("j%s", j);
    free(j);
    return r;
}
#endif
