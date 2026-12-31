/* p3_top.c — Use · 함수 · run · 파일 전체
 * parse.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* C · C++ 하위 언어 (엔진 1.8): Use c "lib/x.c" call al;  → 라이브러리 id = "src_" + 경로 (글자 · 숫자 말고는 _) —
 * jdh · 에디터의 srcId 와 같게 */
static const char *srcLibId(const char *path) {
    while (path[0] == '.' && path[1] == '/') path += 2;
    char *id = jb_fmt("src_%s", path);
    for (char *q = id + 4; *q; q++)
        if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9'))) *q = '_';
    return jb_in(id);
}

static Node *useStmt(void) {
    Tok *t = &S->toks[S->p++];
    Tok *lib = ident("라이브러리 id");
    const char *libId = lib->v;
    if ((!strcmp(lib->v, "c") || !strcmp(lib->v, "cpp") || !strcmp(lib->v, "cs")) && T()->t == T_STR) {
        Tok *ps = &S->toks[S->p++];
        const char *x = ps->v;
        size_t L = strlen(x);
        int cpp = !strcmp(lib->v, "cpp"), cs = !strcmp(lib->v, "cs");
        if (cs    ? !(L > 3 && !strcmp(x + L - 3, ".cs"))
            : cpp ? !(L > 4 && !strcmp(x + L - 4, ".cpp"))
                  : !(L > 2 && !strcmp(x + L - 2, ".c")))
            E("Use %s 에는 %s 파일을 적습니다 (받은 것: \"%s\")", lib->v, cs ? ".cs" : cpp ? ".cpp" : ".c", x);
        libId = srcLibId(x);
    } else if (!strcmp(lib->v, "js") &&
               T()->t == T_STR) { /* Use js "lib/x.js" call al; — JS 파일의 function 을 명령어로 (js.c · QuickJS) */
        Tok *ps = &S->toks[S->p++];
        const char *x = ps->v;
        size_t L = strlen(x);
        if (!((L > 3 && !strcmp(x + L - 3, ".js")) || (L > 4 && !strcmp(x + L - 4, ".mjs"))))
            E("Use js 에는 .js 파일을 적습니다 (받은 것: \"%s\")", x);
        while (x[0] == '.' && x[1] == '/') x += 2;
        char *id = jb_fmt("js:%s", x);
        libId = jb_in(id);
        free(id);
    } else if (!strcmp(lib->v, "python") &&
               T()->t == T_STR) { /* Use python "lib/x.py" call al; — 파이썬 파일의 def 를 명령어로 (py.c) */
        Tok *ps = &S->toks[S->p++];
        const char *x = ps->v;
        size_t L = strlen(x);
        if (!(L > 3 && !strcmp(x + L - 3, ".py"))) E("Use python 에는 .py 파일을 적습니다 (받은 것: \"%s\")", x);
        while (x[0] == '.' && x[1] == '/') x += 2;
        char *id = jb_fmt("py:%s", x);
        libId = jb_in(id);
        free(id);
    }
    if (!isKw("call")) E("'call' 이(가) 필요합니다 (예: Use %s call 이름)", lib->v);
    S->p++;
    Tok *al = ident("별칭 이름");
    if (isOp(";")) S->p++;
    Node *n = N(N_USE, t->line);
    n->libId = libId;
    n->alias = al->v;
    return n;
}

static Node *libHeader(void) {
    Tok *t = &S->toks[S->p++];
    if (S->nast) EL(t->line, "Lib 헤더는 파일 맨 위(첫 문장)에 있어야 합니다");
    if (!LW("id")) E("'Lib id 이름;' 형태로 써야 합니다 (예: Lib id greet parent base;)");
    S->p++;
    Tok *id = ident("라이브러리 id");
    Node *n = N(N_LIB, t->line);
    n->libId = id->v;
    if (LW("parent")) {
        S->p++;
        n->parent = ident("부모 라이브러리 id")->v;
    }
    semi();
    return n;
}

static Node *funcDef(void) {
    Tok *t = &S->toks[S->p++];
    Node *n = N(N_FUNC, t->line);
    if (T()->t == T_TYPE) {
        n->retTy = tyOf(S->toks[S->p++].v);
        if (n->retTy == TY_MATRIX) mDims(n->retDims, 0);
    } else if (isFnTy()) n->tyName = fnTyText(); /* func func(int) int 이름(…) — 함수를 돌려주는 함수 */
    else if (T()->t == T_ID && TK(1)->t == T_ID) n->tyName = S->toks[S->p++].v; /* func 타입이름 이름(…) */
    n->name = ident("함수 이름")->v;
    opx("(");
    funcParams(n);
    n->body = block();
    return n;
}

/* 익명 함수 (식): func(int x, string s) int { … } — 돌려주는 형식은 ) 뒤 (없으면 값을 돌려주지 않음) */
static Node *lambdaExpr(void) {
    Tok *t = &S->toks[S->p++];
    opx("(");
    Node *f = N(N_FUNC, t->line);
    f->name = "";
    funcParams(f);
#define REFCL (T()->t == T_ID && !strcmp(T()->v, "ref") && TK(1)->t == T_OP && !strcmp(TK(1)->v, "("))
    if (T()->t == T_TYPE) {
        f->retTy = tyOf(S->toks[S->p++].v);
        if (f->retTy == TY_MATRIX) mDims(f->retDims, 0);
    } else if (isFnTy()) f->tyName = fnTyText();
    else if (T()->t == T_ID && !REFCL) f->tyName = S->toks[S->p++].v;
    if (REFCL) { /* ref(a, b) — 바깥 변수를 함께 씀 (붙잡은 쪽에서 바꾸면 바깥도 바뀜) */
        S->p += 2;
        for (;;) {
            if (T()->t != T_ID) E("ref( ) 안에는 바깥 변수 이름을 씁니다 (예: ref(count))");
            for (int q = 0; q < f->nref; q++)
                if (!strcmp(f->refN[q], T()->v)) E("ref 에 '%s' 이(가) 두 번 있습니다", T()->v);
            f->refN = jb_realloc(f->refN, sizeof(char *) * (f->nref + 1));
            f->refN[f->nref++] = T()->v;
            S->p++;
            if (isOp(",")) {
                S->p++;
                continue;
            }
            opx(")");
            break;
        }
    }
#undef REFCL
    if (!isOp("{"))
        E("익명 함수는 func(형식 이름, …) 돌려주는형식 [ref(바깥 변수, …)] { … } 로 씁니다 (현재: %s)", desc(T()));
    f->body = block();
    Node *n = N(N_LAMBDA, t->line);
    n->a = f;
    return n;
}

static void funcParams(Node *n) {
    int cap = 4;
    n->params = jb_calloc(sizeof(Param) * cap);
    if (!isOp(")")) {
        for (;;) {
            Param pm;
            memset(&pm, 0, sizeof pm);
            if (isFnTy()) pm.tyName = fnTyText(); /* func(float) float g */
            else if (T()->t == T_ID && TK(1)->t == T_ID) pm.tyName = S->toks[S->p++].v; /* 타입이름 매개변수 */
            else if (T()->t != T_TYPE) E("매개변수 형식이 필요합니다 (현재: %s)", desc(T()));
            else {
                pm.ty = tyOf(S->toks[S->p++].v);
                if (pm.ty == TY_MATRIX) mDims(pm.dims, 0);
            }
            pm.name = ident("매개변수 이름")->v;
            if (n->nparams == cap) {
                cap *= 2;
                n->params = jb_realloc(n->params, sizeof(Param) * cap);
            }
            n->params[n->nparams++] = pm;
            if (isOp(",")) {
                S->p++;
                continue;
            }
            break;
        }
    }
    opx(")");
}

/* Type 이름{ var 형식 call 필드 (= 기본값); … } — 프로젝트 전체에서 쓰는 타입 */
static Node *typeDef(void) {
    Tok *t = &S->toks[S->p++];
    Tok *nm = ident("타입 이름 (예: Type Monster{ … })");
    Node *n = N(N_TYPE, t->line);
    n->name = nm->v;
    if (!isOp("{")) E("타입 이름 다음에는 { 필드 } 가 옵니다 (예: Type %s{ var int call hp = 100; })", nm->v);
    S->p++;
    while (!isOp("}")) {
        if (T()->t == T_EOF) EL(t->line, "'}' 이(가) 필요합니다 — Type %s{ … } 이(가) 닫히지 않았습니다", nm->v);
        if (!isKw("var"))
            E("타입 안에는 필드만 씁니다 — 'var 형식 call 이름;' 또는 'var 형식 call 이름 = 기본값;' (현재: %s)",
              desc(T()));
        nl_push(&n->fields, varDecl(0));
    }
    S->p++;
    if (isOp(";")) S->p++;
    return n;
}

static NodeList PRIV; /* run 전용 함수 — run 뒤에 파일 함수로 붙임 */

static void privRename(Node *x, const char **on, const char **nn, int k) {
    if (!x) return;
    if ((x->k == N_CALL && !x->lib) || (x->k == N_FNREF && !x->fnObj) || x->k == N_ID)
        for (int r = 0; r < k; r++)
            if (x->name == on[r]) {
                x->name = nn[r];
                break;
            }
    privRename(x->a, on, nn, k);
    privRename(x->b, on, nn, k);
    privRename(x->c, on, nn, k);
    privRename(x->expr, on, nn, k);
    privRename(x->ms, on, nn, k);
    privRename(x->relChild, on, nn, k);
    privRename(x->relParent, on, nn, k);
    privRename(x->saveAs, on, nn, k);
    privRename(x->toExpr, on, nn, k);
    privRename(x->forExpr, on, nn, k);
    privRename(x->easeExpr, on, nn, k);
    for (int q = 0; q < x->args.n; q++) privRename(x->args.v[q], on, nn, k);
    for (int q = 0; q < x->body.n; q++) privRename(x->body.v[q], on, nn, k);
    for (int q = 0; q < x->then.n; q++) privRename(x->then.v[q], on, nn, k);
    for (int q = 0; q < x->els.n; q++) privRename(x->els.v[q], on, nn, k);
}

static Node *top(void) {
    Tok *t = T();
    if (t->t == T_ID && !strcmp(t->v, "Type") && TK(1)->t == T_ID) return typeDef();
    if (t->t == T_TYPE && shortDeclAt()) return varDeclX(1, 1); /* 파일 최상위 int a = 5; */
    if (t->t == T_ID && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".") && TK(2)->t == T_ID &&
        (!strcmp(TK(2)->v, "BelongObj") || !strcmp(TK(2)->v, "BelongScene"))) {
        int sc = !strcmp(TK(2)->v, "BelongScene");
        E("%s 는 이제 경로 없이 run{ } 안에 씁니다 — 귀속시킬 파일의 run{ } 안에 %s.%s(\"%s\"); (그 파일 전체가 귀속됨)",
          TK(2)->v, t->v, TK(2)->v, sc ? "장면" : "id");
    }
    /* jaw.setMaxCore(n); 은 변수 자리 (Use 와 run 사이) 에 씀 */
    if (!S->isLib && t->t == T_ID && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".") && TK(2)->t == T_ID &&
        (!strcmp(TK(2)->v, "setMaxCore") || !strcmp(TK(2)->v, "setCoreShare")))
        return stmt();
    if (t->t == T_KW) {
        if (!strcmp(t->v, "Use") || !strcmp(t->v, "use")) return useStmt();
        if (!strcmp(t->v, "var")) return varDecl(1);
        if (!strcmp(t->v, "public") && shortDeclAt()) return varDeclX(1, 1);
        if (!strcmp(t->v, "Lib")) {
            if (!S->isLib) E("Lib 헤더는 라이브러리(.jbl) 파일에서만 쓸 수 있습니다");
            return libHeader();
        }
        if (!strcmp(t->v, "run")) {
            if (S->isLib) E("run{ } 은 코드 파일(.jb) 에서만 쓸 수 있습니다");
            S->p++;
            Node *n = N(N_RUN, t->line);
            /* run 과 { 사이 수식어를 아무 순서로 여러 개:
             *   call 이름 · setCore(n) / setMultiCore([…]) (둘 중 하나) · setVirtualCore(k) · belongObj("id") ·
             *     isCloned — 같은 것을 두 번 쓰면 오류
             *   코어 수식어 → 몸통 맨 앞에 숨은 명령 (__runCore · __runCores · __runVCore) · belongObj → n->str (이
             *     run 하나만 그 오브젝트에 귀속 · 오브젝트마다 따로 실행) */
            NodeList hid = {0};
            int hasCore = 0, hasV = 0;
            for (;;) {
                if (T()->t == T_KW && !strcmp(T()->v, "call")) {
                    if (n->name) E("run 의 이름 (call) 은 한 번만 씁니다");
                    S->p++;
                    if (T()->t != T_ID) E("run call 뒤에는 이름이 필요합니다 (예: run call mover { … })");
                    n->name = T()->v;
                    S->p++;
                    continue;
                }
                if (LW("belongClass") && TK(1)->t == T_OP &&
                    !strcmp(
                        TK(1)->v,
                        "(")) { /* belongClass("a", "b") — 이 run 을 클래스(실행자) 의 부품으로 · 여러 클래스 가능 · n->str = "" 표시 + 이름은 n->args */
                    if (n->str && *n->str) E("run 하나에 belongObj 와 belongClass 를 함께 쓸 수 없습니다");
                    if (n->str) E("run 의 belongClass 는 한 번만 씁니다 — 클래스가 여럿이면 belongClass(\"a\", \"b\")");
                    S->p++;
                    opx("(");
                    for (;;) {
                        if (T()->t != T_STR)
                            E("belongClass 에는 클래스 id 를 따옴표 문자열로 씁니다 (예: run belongClass(\"ai\", \"hp\") { … })");
                        if (!*T()->v) E("belongClass 의 클래스 id 가 비어 있습니다");
                        for (int q = 0; q < n->args.n; q++)
                            if (!strcmp(n->args.v[q]->str, T()->v))
                                E("belongClass 에 같은 클래스 '%s' 가 두 번 있습니다", T()->v);
                        nl_push(&n->args, strN(T()->v, T()->line, 0));
                        S->p++;
                        if (isOp(",")) {
                            S->p++;
                            continue;
                        }
                        break;
                    }
                    opx(")");
                    n->str = (char *)"";
                    continue;
                }
                if (LW("loadedAtStart") &&
                    (TK(1)->t == T_OP
                         ? !strcmp(TK(1)->v, "{")
                         : TK(1)->t == T_ID ||
                               TK(1)->t ==
                                   T_KW)) { /* loadedAtStart — 스스로 돌지 않고 이름(); · jaw.runLoaded("이름") 으로 부름 */
                    if (n->atStart) E("run 의 loadedAtStart 는 한 번만 씁니다");
                    n->atStart = 1;
                    S->p++;
                    continue;
                }
                /* isCloned — 복제본에서만 도는 run */
                if (LW("isCloned") &&
                    (TK(1)->t == T_OP ? !strcmp(TK(1)->v, "{") : TK(1)->t == T_ID || TK(1)->t == T_KW)) {
                    if (n->clo) E("run 의 isCloned 는 한 번만 씁니다");
                    n->clo = 1;
                    S->p++;
                    continue;
                }
                if ((LW("setCore") || LW("setMultiCore") || LW("setVirtualCore") || LW("belongObj")) &&
                    TK(1)->t == T_OP && !strcmp(TK(1)->v, "(")) {
                    if (LW("belongObj")) {
                        if (n->str && !*n->str) E("run 하나에 belongObj 와 belongClass 를 함께 쓸 수 없습니다");
                        if (n->str) E("run 의 belongObj 는 한 번만 씁니다");
                        S->p++;
                        opx("(");
                        if (T()->t != T_STR)
                            E("belongObj 에는 오브젝트 id 를 따옴표 문자열 하나로 씁니다 (예: run belongObj(\"hero\") { … })");
                        if (!*T()->v) E("belongObj 의 id 가 비어 있습니다");
                        if (strchr(T()->v, '<')) E("belongObj 에는 태그(\"<태그>\")가 아니라 오브젝트 id 를 씁니다");
                        n->str = (char *)T()->v;
                        S->p++;
                        opx(")");
                        continue;
                    }
                    int isV = LW("setVirtualCore");
                    if (isV) {
                        if (hasV) E("run 의 setVirtualCore 는 한 번만 씁니다");
                        hasV = 1;
                    } else {
                        if (hasCore) E("코어 수식어 (setCore · setMultiCore) 는 run 하나에 하나만 씁니다");
                        hasCore = 1;
                    }
                    const char *cm = LW("setCore") ? "__runCore" : isV ? "__runVCore" : "__runCores";
                    int cl = T()->line;
                    S->p++;
                    opx("(");
                    Node *ca = expr();
                    opx(")");
                    Node *c = callN(cl, NULL, cm);
                    nl_push(&c->args, ca);
                    nl_push(&hid, c);
                    continue;
                }
                break;
            }
            if (n->atStart) {
                if (!n->name)
                    E("loadedAtStart 를 쓴 run 에는 부를 이름이 필요합니다 (예: run call hit loadedAtStart { … })");
                if (n->str || n->clo || hasCore || hasV)
                    E("loadedAtStart 는 belongObj · belongClass · isCloned · setCore 와 함께 쓸 수 없습니다 — 부른 run 안에서 그대로 돕니다");
            }
            if (n->clo && n->str && !*n->str)
                E("run 하나에 isCloned 와 belongClass 를 함께 쓸 수 없습니다 (복제본은 오브젝트에만 있습니다)");
            /* run 몸통 바로 아래 var private func … = 이 run 안에서만 부르는 함수
             *   → 파일 함수로 올리되 이름을 '이름@줄' 로 바꾸고, 이 run (과 그 함수들) 안의 부르기만 그 이름으로 바꿈
             *     (다른 run · 파일에서는 안 보임) */
            opx("{");
            NodeList b = {0}, pf = {0};
            while (!isOp("}")) {
                if (T()->t == T_EOF)
                    EL(S->toks[S->p > 0 ? S->p - 1 : 0].line, "'}' 이(가) 필요합니다 — 블록이 닫히지 않았습니다");
                /* var private func 이름(…) = run 전용 함수 · var private func(…) 형식 call 이름 = private 변수 (stmt)
                 * */
                if (isKw("var") && TK(1)->t == T_ID && !strcmp(TK(1)->v, "private") && TK(2)->t == T_KW &&
                    !strcmp(TK(2)->v, "func") && !(TK(3)->t == T_OP && !strcmp(TK(3)->v, "("))) {
                    S->p += 2;
                    Node *f = funcDef();
                    nl_push(&pf, f);
                    continue;
                }
                nl_push(&b, stmt());
            }
            S->p++;
            n->body = b;
            if (pf.n) {
                const char *on[64], *nn[64];
                int k = 0;
                for (int q = 0; q < pf.n && k < 64; q++) {
                    Node *f = pf.v[q];
                    for (int r = 0; r < k; r++)
                        if (on[r] == f->name)
                            EL(f->line, "run 전용 함수 '%s' 이(가) 이 run 에 두 번 있습니다", f->name);
                    char buf[256];
                    snprintf(buf, sizeof buf, "%s@%d", f->name, f->line);
                    on[k] = f->name;
                    nn[k] = jb_in(buf);
                    f->name = nn[k];
                    k++;
                }
                for (int q = 0; q < n->body.n; q++) privRename(n->body.v[q], on, nn, k);
                for (int q = 0; q < pf.n; q++) {
                    Node *f = pf.v[q];
                    for (int r = 0; r < f->body.n; r++) privRename(f->body.v[r], on, nn, k);
                    f->pub = 0;
                    nl_push(&PRIV, f);
                }
            }
            if (n->atStart) {
                n->k = N_FUNC;
                return n;
            } /* 매개변수 · 반환값이 없는 func 와 같음 */
            for (int q = hid.n - 1; q >= 0; q--) {
                nl_push(&n->body, NULL);
                memmove(n->body.v + 1, n->body.v, sizeof(Node *) * (n->body.n - 1));
                n->body.v[0] = hid.v[q];
            }
            return n;
        }
        /* .jb 의 func = 그 파일 안에서 부름 · 귀속된 오브젝트의 메서드 (hero.iceTea()) */
        if (!strcmp(t->v, "func")) return funcDef();
    }
    if (!S->isLib)
        E("코드는 run{ ... } 안에 써야 실행됩니다 (파일 최상위에는 Use, var, func, Type, run 만 쓸 수 있습니다)");
    E("라이브러리 최상위에는 Lib, Use, var, func, Type 만 쓸 수 있습니다");
    return NULL;
}

#include "../abbr.h"

/* 준말: 'Use 라이브러리 call 별칭;' 을 모아 두고 '별칭.준말' 토큰을 원래 이름으로 바꿈 (검사 · 실행 · 식 안 값 함수
 * 모두 같은 이름을 봄) */
static void abbrExpand(Tok *t, int n) {
    const char *al[32], *lb[32];
    int na = 0;
    for (int i = 0; i + 3 < n && na < 32; i++) {
        if (t[i].t != T_KW || (strcmp(t[i].v, "Use") && strcmp(t[i].v, "use")) || t[i + 1].t != T_ID) continue;
        for (int k = i + 2; k < n && k < i + 5; k++)
            if (t[k].t == T_KW && !strcmp(t[k].v, "call") && k + 1 < n && t[k + 1].t == T_ID) {
                lb[na] = t[i + 1].v;
                al[na++] = t[k + 1].v;
                break;
            }
    }
    if (!na) return;
    for (int i = 0; i + 2 < n; i++) {
        if (t[i].t != T_ID || t[i + 1].t != T_OP || strcmp(t[i + 1].v, ".") || t[i + 2].t != T_ID ||
            (i > 0 && t[i - 1].t == T_OP && !strcmp(t[i - 1].v, ".")))
            continue;
        for (int a = 0; a < na; a++)
            if (!strcmp(al[a], t[i].v)) {
                for (int r = 0; JB_ABBR[r][0]; r++)
                    if (!strcasecmp(JB_ABBR[r][0], lb[a]) && !strcmp(JB_ABBR[r][1], t[i + 2].v)) {
                        t[i + 2].v = JB_ABBR[r][2];
                        break;
                    }
                break;
            }
    }
}

NodeList jb_parse(Tok *toks, int ntok, const char *file, int isLib) {
    if (!getenv("JDH_NOABBR")) abbrExpand(toks, ntok);
    PS st = {toks, ntok, 0, file, isLib, 0};
    PS *prev = S;
    S = &st;
    NodeList ast = {0};
    while (T()->t != T_EOF) {
        nl_push(&ast, top());
        st.nast++;
        for (int q = 0; q < PRIV.n; q++) nl_push(&ast, PRIV.v[q]);
        PRIV.n = 0;
    }
    S = prev;
    return ast;
}
