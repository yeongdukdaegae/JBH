/* p2_stmt.c — 조건 · 문장
 * parse.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static int termStart(void) {
    Tok *t = T();
    if (t->t == T_STR || t->t == T_INT || t->t == T_FLOAT) return 1;
    if (t->t == T_OP) return !strcmp(t->v, "(");
    if (t->t == T_KW)
        return !strcmp(t->v, "obj") || !strcmp(t->v, "cam") || !strcmp(t->v, "spk") || !strcmp(t->v, "true") ||
               !strcmp(t->v, "false");
    return t->t == T_ID && !NOTJ(t->v);
}

static const char *LV[6][5] = {{"||"}, {"&&"}, {"==", "!="}, {"<", ">", "<=", ">="}, {"+", "-"}, {"*", "/", "%"}};

static int opCode(const char *v) {
    if (!strcmp(v, "<=")) return 'l';
    if (!strcmp(v, ">=")) return 'g';
    if (!strcmp(v, "==")) return 'e';
    if (!strcmp(v, "!=")) return 'n';
    if (!strcmp(v, "&&")) return '&';
    if (!strcmp(v, "||")) return '|';
    return v[0];
}

static int inLv(int l, const char *v) {
    for (int q = 0; q < 5 && LV[l][q]; q++)
        if (!strcmp(LV[l][q], v)) return 1;
    return 0;
}

static Node *binL(int l) {
    if (l >= 6) return unary();
    Node *a = binL(l + 1);
    int lastLit = a->lit;
    for (;;) {
        if (T()->t == T_OP && inLv(l, T()->v)) {
            Tok *o = &S->toks[S->p++];
            if (l == 4 && T()->t == T_OP && !strcmp(T()->v, o->v) && TK(1)->t == T_OP && strchr(");,]}", TK(1)->v[0]))
                E("++ · -- 는 값 안에서는 쓸 수 없습니다 — 따로 한 문장으로 쓰세요 (예: i++;)");
            Node *b = binL(l + 1);
            a = binN(opCode(o->v), a, b, o->line);
            lastLit = b->lit;
            continue;
        }
        if (l == 4 && (T()->t == T_STR || (lastLit && termStart()))) {
            int ln = T()->line;
            Node *b = binL(l + 1);
            a = binN('+', a, b, ln);
            lastLit = b->lit;
            continue;
        }
        return a;
    }
}

static Node *expr(void) { return binL(0); }

/* [ ] 안에서도 and · or · xor · nand · nor · not — if [a and b]{ } = if [a] and [b]{ } */
static Node *inJoin(int lv) {
    if (lv == 3) {
        if (LW("not")) {
            Tok *o = &S->toks[S->p++];
            return unN('!', inJoin(3), o->line);
        }
        return expr();
    }
    Node *a = inJoin(lv + 1);
    for (;;) {
        Tok *t = T();
        if (t->t != T_ID) return a;
        const char *w = t->v;
        int ok = lv == 0   ? (!strcmp(w, "or") || !strcmp(w, "nor"))
                 : lv == 1 ? !strcmp(w, "xor")
                           : (!strcmp(w, "and") || !strcmp(w, "nand"));
        if (!ok) return a;
        S->p++;
        Node *b = inJoin(lv + 1);
        if (lv == 2) {
            a = binN('&', a, b, t->line);
            if (w[0] == 'n') a = unN('!', a, t->line);
        } else if (lv == 0) {
            a = binN('|', a, b, t->line);
            if (w[0] == 'n') a = unN('!', a, t->line);
        } else a = binN('n', unN('!', unN('!', a, t->line), t->line), unN('!', unN('!', b, t->line), t->line), t->line);
    }
}

static Node *inOr(void) { return getenv("JDH_OLDNOT") ? expr() : inJoin(0); }

static Node *condUnit(void) {
    if (LW("not")) {
        Tok *o = &S->toks[S->p++];
        return unN('!', condUnit(), o->line);
    }
    if (isOp("(") && ((TK(1)->t == T_OP && !strcmp(TK(1)->v, "[")) ||
                      (TK(1)->t == T_ID && !strcmp(TK(1)->v, "not") && TK(2)->t == T_OP &&
                       (!strcmp(TK(2)->v, "[") || !strcmp(TK(2)->v, "("))))) {
        S->p++;
        Node *e = condOr();
        opx(")");
        return e;
    }
    const char *close;
    if (isOp("[")) close = "]";
    else if (isOp("(")) close = ")";
    else {
        E("조건은 [ ] 안에 써야 합니다 (현재: %s)", desc(T()));
        return NULL;
    }
    S->p++;
    Node *e = inOr();
    opx(close);
    return e;
}

static Node *boolN(Node *e) { return unN('!', unN('!', e, e->line), e->line); }

static Node *condJoin(Node *(*next)(void), const char **words) {
    Node *a = next();
    for (;;) {
        Tok *t = T();
        const char *w = NULL;
        int has_and = 0, has_or = 0;
        for (int q = 0; words[q]; q++) {
            if (!strcmp(words[q], "and")) has_and = 1;
            if (!strcmp(words[q], "or")) has_or = 1;
        }
        if (t->t == T_ID)
            for (int q = 0; words[q]; q++)
                if (!strcmp(words[q], t->v)) w = words[q];
        if (!w && t->t == T_OP && !strcmp(t->v, "&&") && has_and) w = "and";
        if (!w && t->t == T_OP && !strcmp(t->v, "||") && has_or) w = "or";
        if (!w) return a;
        S->p++;
        if (!(isOp("[") || isOp("(") || LW("not")))
            E("'%s' 다음에는 [조건] 이 와야 합니다 (예: if [a > 1] %s [b < 2]{ })", t->v, w);
        Node *b = next();
        if (!strcmp(w, "and") || !strcmp(w, "nand")) {
            a = binN('&', a, b, t->line);
            if (!strcmp(w, "nand")) a = unN('!', a, t->line);
        } else if (!strcmp(w, "or") || !strcmp(w, "nor")) {
            a = binN('|', a, b, t->line);
            if (!strcmp(w, "nor")) a = unN('!', a, t->line);
        } else a = binN('n', boolN(a), boolN(b), t->line);
    }
}

static const char *W_AND[] = {"and", "nand", NULL}, *W_XOR[] = {"xor", NULL}, *W_OR[] = {"or", "nor", NULL};

static Node *condAnd(void) { return condJoin(condUnit, W_AND); }

static Node *condXor(void) { return condJoin(condAnd, W_XOR); }

static Node *condOr(void) { return condJoin(condXor, W_OR); }

static Node *stmt(void);

static NodeList block(void) {
    opx("{");
    NodeList b = {0};
    while (!isOp("}")) {
        if (T()->t == T_EOF)
            EL(S->toks[S->p > 0 ? S->p - 1 : 0].line, "'}' 이(가) 필요합니다 — 블록이 닫히지 않았습니다");
        nl_push(&b, stmt());
    }
    S->p++;
    return b;
}

static int tyOf(const char *v) {
    if (!strcmp(v, "int")) return TY_INT;
    if (!strcmp(v, "float")) return TY_FLOAT;
    if (!strcmp(v, "string")) return TY_STRING;
    if (!strcmp(v, "bit")) return TY_BIT;
    if (!strcmp(v, "matrix")) return TY_MATRIX;
    if (!strcmp(v, "list")) return TY_LIST;
    if (!strcmp(v, "data")) return TY_DATA;
    return TY_COMPOUND;
}

static void mDims(int *d, int isVar) {
    if (!isOp("["))
        E(isVar ? "행렬은 크기를 정해야 합니다 (예: var matrix[2, 3] call 이름;)"
                : "행렬은 크기를 정해야 합니다 (예: matrix[2, 3])");
    S->p++;
    for (int k = 0; k < 2; k++) {
        Tok *x = T();
        if (x->t != T_INT || x->num < 1)
            E("행렬의 %s 개수는 1 이상의 정수여야 합니다 (예: matrix[2, 3])", k ? "열" : "행");
        S->p++;
        d[k] = (int)x->num;
        if (!k) opx(",");
    }
    opx("]");
}

/* 함수 형식 func(형식, …) 돌려주는형식 → 글자 "func(int, matrix[1, 2], Vec) float" (검사기가 번호로) */
static int isFnTy(void) { return isKw("func") && TK(1)->t == T_OP && !strcmp(TK(1)->v, "("); }

static char *fnTyText(void);

static char *tyText1(const char *what) { /* 형식 하나 (함수 형식 안) */
    if (isFnTy()) return fnTyText();
    if (T()->t == T_TYPE) {
        const char *v = S->toks[S->p++].v;
        if (!strcmp(v, "matrix")) {
            int d[2];
            mDims(d, 0);
            return jb_fmt("matrix[%d, %d]", d[0], d[1]);
        }
        return jb_strdup(v);
    }
    if (T()->t == T_ID) return jb_strdup(S->toks[S->p++].v);
    E("%s 형식이 필요합니다 (int · float · string · bit · matrix[행, 열] · list · compound · data · 타입 이름 · func(…)) (현재: %s)",
      what, desc(T()));
    return NULL;
}

static char *fnTyText(void) {
    S->p++;
    opx("(");
    size_t cap = 64, n = 0;
    char *b = jb_alloc(cap);
    b[0] = 0;
#define FTPUT(x) \
    do { \
        const char *_x = (x); \
        size_t _l = strlen(_x); \
        if (n + _l + 1 > cap) { \
            cap = (n + _l + 1) * 2; \
            b = jb_realloc(b, cap); \
        } \
        memcpy(b + n, _x, _l + 1); \
        n += _l; \
    } while (0)
    FTPUT("func(");
    if (!isOp(")"))
        for (int k = 0;; k++) {
            char *t = tyText1("매개변수");
            if (k) FTPUT(", ");
            FTPUT(t);
            free(t);
            if (T()->t == T_ID && (TK(1)->t == T_OP && (!strcmp(TK(1)->v, ",") || !strcmp(TK(1)->v, ")"))))
                E("함수 형식에는 매개변수 이름을 쓰지 않습니다 — 형식만 (예: func(int, float) float)");
            if (isOp(",")) {
                S->p++;
                continue;
            }
            break;
        }
    opx(")");
    FTPUT(")");
    /* 돌려주는 형식 (없으면 값을 돌려주지 않는 함수) — 다음이 이름 · call 이면 없음 */
    int ret = T()->t == T_TYPE || isFnTy() ||
              (T()->t == T_ID && (TK(1)->t == T_ID || (TK(1)->t == T_KW && !strcmp(TK(1)->v, "call"))));
    if (ret) {
        char *t = tyText1("돌려주는");
        FTPUT(" ");
        FTPUT(t);
        free(t);
    }
#undef FTPUT
    return b;
}

static Node *varDeclX(int atTop, int sh);

static Node *varDecl(int atTop) { return varDeclX(atTop, 0); }

/* 짧은 선언: int a; · int a = 5; · matrix[2, 2] m; · public int a; (파일 최상위) — var 형식 call 이름 과 같음 */
static int shortDeclAt(void) {
    int k = 0;
    if (isKw("public")) k = 1;
    Tok *a = TK(k);
    if (a->t != T_TYPE) return 0;
    Tok *b = TK(k + 1);
    if (b->t == T_ID) {
        Tok *c = TK(k + 2);
        return c->t == T_OP && (!strcmp(c->v, "=") || !strcmp(c->v, ";"));
    }
    return !strcmp(a->v, "matrix") && b->t == T_OP && !strcmp(b->v, "[");
}

static Node *varDeclX(int atTop, int sh) {
    Tok *t = sh ? T() : &S->toks[S->p++];
    int pub = 0, priv = 0;
    /* run 전용 함수 — run 몸통에서 따로 읽음 · var private 형식 call 이름 (변수) 은 아래 */
    if (LW("private") && TK(1)->t == T_KW && !strcmp(TK(1)->v, "func") && !(TK(2)->t == T_OP && !strcmp(TK(2)->v, "(")))
        E("var private func … 는 run{ } 바로 아래에만 씁니다 (그 run 만 쓰는 함수 · if · loop · 파일 최상위에는 못 씀)");
    if (isKw("public")) {
        if (!atTop) E("public 변수는 파일 최상위에서만 선언할 수 있습니다 (run{ } · func 밖)");
        S->p++;
        pub = 1;
    }
    /* var private 형식 call 이름 */
    else if (LW("private") &&
             (TK(1)->t == T_TYPE || (TK(1)->t == T_ID && TK(2)->t == T_KW && !strcmp(TK(2)->v, "call")) ||
              (TK(1)->t == T_KW && !strcmp(TK(1)->v, "func")))) {
        if (atTop) E("private 변수는 run{ } 안에서만 선언할 수 있습니다 (파일 최상위 · func 안에서는 못 씀)");
        S->p++;
        priv = 1;
    }
    int house = 0;
    /* var house 형식 call 이름 */
    if (!pub && !priv && LW("house") && (TK(1)->t == T_TYPE)) {
        if (atTop) E("house 변수는 run{ } 안에서만 선언할 수 있습니다 (파일 최상위 · func 안에서는 못 씀)");
        S->p++;
        house = 1;
    }
    Node *n = N(N_VAR, t->line);
    n->pub = pub;
    n->priv = priv;
    n->house = house;
    if (isFnTy()) {
        n->tyName = fnTyText();
        n->ty = TY_NONE;
    } /* var func(int) int call f = dbl; */
    /* var 타입이름 call 이름; */
    else if (T()->t == T_ID && TK(1)->t == T_KW && !strcmp(TK(1)->v, "call")) {
        n->tyName = T()->v;
        n->ty = TY_NONE;
        S->p++;
    } else if (T()->t != T_TYPE)
        E("변수 형식(int, float, string, bit, matrix, list, compound · Type 으로 만든 타입)이 필요합니다 (현재: %s)",
          desc(T()));
    else n->ty = tyOf(S->toks[S->p++].v);
    if (n->ty == TY_MATRIX) {
        mDims(n->dims, 1);
        n->hasDims = 1;
        if ((long)n->dims[0] * n->dims[1] > 100000) E("행렬이 너무 큽니다 (성분 100000개까지)");
    }
    if (!sh) {
        if (!isKw("call")) {
            if (n->ty == TY_MATRIX)
                E("'call' 이(가) 필요합니다 (예: var matrix[%d, %d] call 이름;)", n->dims[0], n->dims[1]);
            E("'call' 이(가) 필요합니다 (예: var %s call 이름;)", n->tyName ? n->tyName : ty_name(n->ty));
        }
        S->p++;
    }
    Tok *nm = ident("변수 이름");
    n->name = nm->v;
    if (isOp("=")) {
        if (pub) E("public 변수는 선언할 때 값을 넣을 수 없습니다 — run{ } 안에서 '%s = 값;' 으로 넣으세요", nm->v);
        S->p++;
        n->expr = expr();
    }
    semi();
    return n;
}

static Node *ifStmt(void) {
    Tok *t = &S->toks[S->p++];
    Node *n = N(N_IF, t->line);
    n->expr = condOr();
    n->then = block();
    if (isKw("else")) {
        S->p++;
        n->hasEls = 1;
        if (isKw("if")) {
            nl_push(&n->els, ifStmt());
            n->elseIf = 1;
        } else n->els = block();
    }
    return n;
}

/* try { … } catch { … } · catch (e) { … } — e = 오류 글 (string) */
static Node *tryStmt(void) {
    Tok *t = &S->toks[S->p++];
    Node *n = N(N_IF, t->line);
    n->isTry = 1;
    n->expr = numN(1, t->line);
    n->then = block();
    if (!LW("catch")) EL(missLine(), "try { } 다음에는 catch { } 가 필요합니다 (예: try { … } catch (e) { print(e); })");
    S->p++;
    if (isOp("(")) {
        S->p++;
        n->name = ident("오류 글을 받을 이름")->v;
        opx(")");
    }
    n->hasEls = 1;
    n->els = block();
    return n;
}

static Node *loopStmt(void) {
    Tok *t = &S->toks[S->p++];
    Node *n = N(N_LOOP, t->line);
    if (isOp("[") && TK(1)->t == T_KW && !strcmp(TK(1)->v, "for")) { /* loop [for (횟수)]{ } — 횟수만큼 되풀이 (n->a) */
        S->p += 2;
        if (!isOp("(")) E("loop [for (횟수)]{ } 처럼 횟수를 ( ) 안에 씁니다 (예: loop [for (10)]{ })");
        S->p++;
        n->a = expr();
        opx(")");
        opx("]");
        if (LW("and") || LW("or") || LW("xor") || LW("nand") || LW("nor"))
            E("loop [for (횟수)] 는 다른 조건과 이을 수 없습니다 — 조건은 안에서 if [ ]{ break(); } 로 쓰세요");
    } else n->expr = (isOp("[") || isOp("(")) ? condOr() : NULL;
    if (isKw("for")) {
        S->p++;
        if (isOp("{"))
            E("loop for 다음에는 반복할 시간(ms)을 씁니다 (예: loop for 1000{ } · loop [hp > 0] for 3000{ })");
        n->ms = expr();
    }
    n->body = block();
    return n;
}

/* 복합 대입: 왼쪽 += 식;  →  왼쪽 = 왼쪽 + (식);  (-= *= /= 도) — 왼쪽을 식으로 한 번 더 읽어 새 마디로 */
/* 이름++ · 이름-- */
static int incOp(void) {
    Tok *a = T(), *b = TK(1);
    return a->t == T_OP && b->t == T_OP && !strcmp(a->v, b->v) && (!strcmp(a->v, "+") || !strcmp(a->v, "-")) ? a->v[0]
                                                                                                             : 0;
}

static int cmpOp(void) {
    Tok *t = T();
    if (incOp()) return incOp();
    if (t->t != T_OP || strlen(t->v) != 2 || t->v[1] != '=') return 0;
    char c = t->v[0];
    return c == '+' || c == '-' || c == '*' || c == '/' ? c : 0;
}

static Node *cmpVal(int start, int line) { /* S->p = 연산자 자리 · start = 왼쪽의 첫 토큰 */
    int at = S->p, op = cmpOp(), inc = incOp();
    S->p = start;
    Node *cur = primary();
    if (S->p != at)
        EL(line, "복합 대입 (+= -= *= /= ++ --) 의 왼쪽은 변수 · 리스트 항목 · 행렬 성분 · 오브젝트 속성이어야 합니다");
    if (inc) {
        S->p = at + 2;
        semi();
        Node *r = binN(op, cur, numN(1, line), line);
        r->tagCall = 1;
        return r;
    }
    S->p = at + 1;
    Node *e = expr();
    semi();
    return binN(op, cur, e, line);
}

static void incFront(void) { /* ++이름;  →  이름++;  (토큰 두 개를 ';' 앞으로) */
    int p = S->p, e = p + 2, d = 0;
    Tok a = S->toks[p], b = S->toks[p + 1];
    for (; e < S->n; e++) {
        Tok *q = &S->toks[e];
        if (q->t != T_OP) continue;
        char c = q->v[0];
        if (c == '(' || c == '[') d++;
        else if (c == ')' || c == ']') d--;
        else if (c == ';' || c == '{' || c == '}') break;
    }
    if (e >= S->n || S->toks[e].v[0] != ';' || d || S->toks[e].line != a.line)
        EL(a.line, "문장 끝에 ';' 이(가) 필요합니다");
    memmove(&S->toks[p], &S->toks[p + 2], sizeof(Tok) * (size_t)(e - p - 2));
    S->toks[e - 2] = a;
    S->toks[e - 1] = b;
}

static Node *stmt(void) {
    if (incOp()) incFront();
    Tok *t = T();
    if (t->t == T_TYPE && shortDeclAt()) return varDeclX(0, 1); /* int a = 5; · matrix[2, 2] m; */
    if (TK(1)->t == T_OP)
        dblName(t); /* 문장 머리: double = 3; · double(…); 은 이름 · int x 같은 실수는 원래 안내 그대로 */
    if (t->t == T_KW) {
        if (!strcmp(t->v, "var")) return varDecl(0);
        if (!strcmp(t->v, "public") && shortDeclAt()) return varDeclX(0, 1); /* 안에서는 varDeclX 가 public 을 막음 */
        if (!strcmp(t->v, "if")) return ifStmt();
        if (!strcmp(t->v, "loop")) return loopStmt();
        if (!strcmp(t->v, "while")) E("while 은 loop 로 바뀌었습니다 — 'loop [조건]{ }' 형태로 쓰세요");
        if (!strcmp(t->v, "obj") || !strcmp(t->v, "cam") || !strcmp(t->v, "spk")) {
            int start = S->p;
            S->p++;
            Node *r0 = !strcmp(t->v, "obj") ? objRef(t) : camRef(t);
            Node *r = r0->k == N_OBJKEEP ? objComp(t->line, NULL, r0->name) : r0->k == N_IDX ? r0 : withIdx(r0);
            Node *e;
            if (cmpOp()) e = cmpVal(start, t->line);
            else {
                if (!isOp("="))
                    E("obj.id.속성 은 '= 값;' (또는 += -= *= /= ++ --) 으로 값을 넣을 때 문장으로 쓸 수 있습니다");
                S->p++;
                e = expr();
                semi();
            }
            if (r->k == N_IDX) {
                Node *n = N(N_EASSIGN, t->line);
                n->a = r->a;
                n->b = r->b;
                n->c = r->c;
                n->expr = e;
                return n;
            }
            Node *n = N(N_OASSIGN, t->line);
            n->a = r;
            n->expr = e;
            return n;
        }
        if (!strcmp(t->v, "Use") || !strcmp(t->v, "use") || !strcmp(t->v, "Lib") || !strcmp(t->v, "func") ||
            !strcmp(t->v, "run"))
            E("'%s' 은(는) 블록 안에서 쓸 수 없습니다 (파일 최상위에만 쓸 수 있습니다)", t->v);
        if (!strcmp(t->v, "else"))
            E("else 앞에 짝이 되는 if 가 없습니다 — 바로 위 if 에 이미 else 가 있거나, 위쪽 if 의 { } 가 닫히지 않았는지 확인하세요 (} 하나 빠짐)");
        E("여기서는 '%s' 을(를) 쓸 수 없습니다", t->v);
    }
    if (t->t == T_TYPE && !strcmp(t->v, "data") && TK(1)->t == T_OP && !strcmp(TK(1)->v, ".")) {
        Node *n = dataRef(N_DSET, t);
        semi();
        return n;
    }
    /* <태그>.메서드(…); — 그 태그가 붙은 오브젝트마다 */
    if (t->t == T_OP && !strcmp(t->v, "<") && TK(1)->t == T_ID && TK(2)->t == T_OP && !strcmp(TK(2)->v, ">") &&
        TK(3)->t == T_OP && !strcmp(TK(3)->v, ".")) {
        Tok *tg = TK(1);
        S->p += 4;
        Tok *m = ident("메서드 이름");
        if (!isOp("(")) EL(m->line, "'<%s>.%s' 다음에는 ( ) 가 필요합니다 (예: <%s>.%s();)", tg->v, m->v, tg->v, m->v);
        Node *c = callN(t->line, jb_in(jb_fmt("<%s>", tg->v)), m->v);
        c->args = argsList();
        c->tagCall = 1;
        semi();
        return c;
    }
    if (t->t == T_TYPE && shortDeclAt()) return varDeclX(0, 1); /* int a = 5; */
    if (t->t == T_TYPE && (TK(1)->t == T_KW || TK(1)->t == T_TYPE) && TK(1)->line == t->line && TK(2)->t == T_OP &&
        (!strcmp(TK(2)->v, "=") || !strcmp(TK(2)->v, ";")))
        E("'%s' 은(는) 예약어라 이름으로 쓸 수 없습니다 — 다른 이름을 쓰세요",
          TK(1)->raw[0] ? TK(1)->raw : TK(1)->v);
    if (t->t == T_TYPE)
        E("변수는 '%s 이름;' · '%s 이름 = 값;' (또는 'var %s call 이름;') 형태로 만듭니다", t->v, t->v, t->v);
    if (t->t == T_ID) {
        Tok *nx = TK(1);
        int start = S->p;
        if (nx->t == T_OP && !strcmp(nx->v, "{")) {
            if (!strcmp(t->v, "try")) return tryStmt();
            if (!strcmp(t->v, "catch")) E("catch 앞에 짝이 되는 try { } 가 없습니다");
        }
        if (nx->t == T_OP && !strcmp(nx->v, "=")) {
            S->p += 2;
            Node *n = N(N_ASSIGN, t->line);
            n->name = t->v;
            n->expr = expr();
            semi();
            return n;
        }
        S->p++;
        int cp = cmpOp();
        S->p--;
        if (cp) { /* 이름 += 값; · 이름++; */
            S->p++;
            Node *n = N(N_ASSIGN, t->line);
            n->name = t->v;
            n->expr = cmpVal(start, t->line);
            return n;
        }
        if (nx->t == T_OP && !strcmp(nx->v, "[")) {
            S->p++;
            Node *b = N(N_ID, t->line);
            b->name = t->v;
            Node *r = withIdx(b);
            if (isOp(".")) { /* 리스트[번호].필드 = 값; — 검사기가 막음 (항목의 타입을 모름) */
                r = fieldChain(r);
                if (!isOp("=")) E("값만 단독으로 쓸 수 없습니다 — 필드에 넣으려면 '= 값;' 을 씁니다");
                S->p++;
                Node *n = N(N_FASSIGN, t->line);
                n->a = r;
                n->expr = expr();
                semi();
                return n;
            }
            Node *n = N(N_EASSIGN, t->line);
            n->a = r->a;
            n->b = r->b;
            n->c = r->c;
            if (cmpOp()) {
                n->expr = cmpVal(start, t->line);
                return n;
            }
            if (!isOp("=")) E("행렬 성분은 '이름[행, 열] = 값;', 리스트 항목은 '이름[번호] = 값;' 으로 넣습니다");
            S->p++;
            n->expr = expr();
            semi();
            return n;
        }
        if (nx->t == T_OP && (!strcmp(nx->v, "(") || !strcmp(nx->v, "."))) {
            Node *c = primary();
            /* jook.obj.id.angle.X += 각도; */
            if (c->k == N_OBJPROP && c->key >= K_ROTX && cmpOp()) {
                Node *e = cmpVal(start, t->line);
                Node *n = N(N_OASSIGN, t->line);
                n->a = c;
                n->expr = e;
                return n;
            }
            /* jook.obj.id.angle.X = 각도; · wak.obj.id.squashable = bit; */
            if (c->k == N_OBJPROP && c->key >= K_ROTX && isOp("=")) {
                S->p++;
                Node *e = expr();
                semi();
                Node *n = N(N_OASSIGN, t->line);
                n->a = c;
                n->expr = e;
                return n;
            }
            /* 값.필드 = 식; */
            if ((c->k == N_MEMBER || c->k == N_FIELD) && isOp("=")) {
                S->p++;
                Node *n = N(N_FASSIGN, t->line);
                n->a = c;
                n->expr = expr();
                semi();
                return n;
            }
            /* 값.필드[번호] = 식; */
            if (c->k == N_IDX && (c->a->k == N_MEMBER || c->a->k == N_FIELD) && isOp("=")) {
                S->p++;
                Node *n = N(N_EASSIGN, t->line);
                n->a = c->a;
                n->b = c->b;
                n->c = c->c;
                n->expr = expr();
                semi();
                return n;
            }
            if (cmpOp())
                EL(t->line,
                   "복합 대입 (+= -= *= /= ++ --) 의 왼쪽은 변수 · 리스트 항목 · 행렬 성분 · 오브젝트 속성이어야 합니다");
            if (c->k != N_CALL)
                EL(t->line, "값만 단독으로 쓸 수 없습니다 — 명령어 호출이어야 합니다 (예: jaw.log(\"hi\");)");
            if (!strcmp(c->name, "setParent") && isOp("(")) {
                S->p++;
                Node *ch = expr();
                opx(")");
                if (!isKw("as")) E("'as' 가 필요합니다 (예: dis.setParent() (\"자식\") as (\"부모\");)");
                S->p++;
                opx("(");
                Node *pa = expr();
                opx(")");
                c->relChild = ch;
                c->relParent = pa;
            } else if (!strcmp(c->name, "setParent") && isKw("obj")) {
                S->p++;
                opx(".");
                Tok *ch = ident("자식 오브젝트 id");
                if (!isKw("as")) E("'as' 가 필요합니다 (예: dis.setParent() (\"자식\") as (\"부모\");)");
                S->p++;
                if (!isKw("obj")) E("'as' 다음에는 obj.부모id 를 씁니다 (예: dis.setParent() obj.자식 as obj.부모;)");
                S->p++;
                opx(".");
                Tok *pa = ident("부모 오브젝트 id");
                c->relChild = strN(ch->v, ch->line, 0);
                c->relParent = strN(pa->v, pa->line, 0);
            }
            if ((!strcmp(c->name, "setParentOf") || !strcmp(c->name, "setChildOf")) &&
                c->args.n == 1) { /* setParentOf("부모") as ("자식") · setChildOf("자식") as ("부모") */
                if (!isKw("as")) E("'as' 가 필요합니다 (예: oje.setParentOf(\"부모\") as (\"자식\");)");
                S->p++;
                opx("(");
                Node *o2 = expr();
                opx(")");
                if (c->name[3] == 'P') {
                    c->relParent = c->args.v[0];
                    c->relChild = o2;
                } else {
                    c->relChild = c->args.v[0];
                    c->relParent = o2;
                }
            }
            if (!strcmp(c->name, "setBoneChild") && c->args.n == 2) { /* setBoneChild("id", "뼈") as ("물체") */
                if (!isKw("as")) E("'as' 가 필요합니다 (예: oje.setBoneChild(\"hero\", \"Hand_R\") as (\"sword\");)");
                S->p++;
                opx("(");
                Node *o2 = expr();
                opx(")");
                c->relParent = c->args.v[0];
                c->relChild = o2;
            }
            if (LW("save")) {
                S->p++;
                if (!isKw("as"))
                    E("'save' 다음에는 'as' 가 필요합니다 (예: mag.importFile(\"img/a.png\") save as (\"hero\");)");
                S->p++;
                c->saveAs = expr();
            }
            if (isKw("to")) {
                S->p++;
                c->toExpr = expr();
                if (isKw("for")) {
                    S->p++;
                    c->forExpr = expr();
                }
            } else if (isKw("for")) {
                S->p++;
                c->forExpr = expr();
            }
            if (LW("ease")) {
                S->p++;
                c->easeExpr = expr();
            }
            if (isKw("as")) { /* dis.getVar(…) as 변수;  ·  jaw.copyFileData(…) as ("data 변수"); */
                S->p++;
                if (isOp("(")) {
                    S->p++;
                    Tok *t = T();
                    if (t->t != T_STR)
                        E("as ( ) 안에는 받을 data 변수 이름을 \"따옴표\" 로 씁니다 (예: jaw.copyFileData(\"doc/a.txt\") as (\"doc\");)");
                    S->p++;
                    opx(")");
                    c->asName = t->v;
                    c->asQ = 1;
                    c->asLine = t->line;
                } else {
                    c->asName = ident("받을 변수 이름")->v;
                    c->asLine = S->toks[S->p - 1].line;
                }
            }
            semi();
            return c;
        }
    }
    E("알 수 없는 문장입니다: %s", desc(t));
    return NULL;
}
