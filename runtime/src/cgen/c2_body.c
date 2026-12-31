/* c2_body.c — 함수 몸통 → C · 파일 쓰기
 * cgen.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static int refs(Node *n, Info *v);
static const char *SPE = "e0"; /* spill 이 sp = 2 칸을 만들 환경 */

static void spill(G2 *g, Node *n, int post, Info *skip) { /* 넘기기 전: C → 칸 · 돌아온 뒤: 칸 → C */
    if (g->dry) return;
    for (int v = 0; v < g->npv; v++)
        if (g->sp[v] && g->pv[v] != skip && refs(n, g->pv[v])) {
            if (g->sp[v] == 2) {
                if (post) bput(g->b, "v%d = jbc_ld(z%d); ", v, v);
                else bput(g->b, "z%d = jbc_lzs(%s, %d, v%d); ", v, SPE, ndref(g, g->pn[v]), v);
                continue;
            }
            bput(g->b, post ? "if (s%d) v%d = jbc_ld(s%d); " : "if (s%d) jbc_st(s%d, v%d); ", v, v, v);
        }
}

/* 식을 C 로 만들 수 있나 (아니면 실행기의 evn) */
static int okFast(Node *e) { /* obj.id.Xpos · Ypos · Xscale · Yscale · Xvel · Yvel (오브젝트 이름이 글자 그대로) */
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOCOKEEP") != NULL;
    if (off) return 0;
    Node *a = e->a;
    return e->k == N_IDX && a && a->k == N_OBJPROP && a->id && a->id[0] && strcmp(a->id, "&") && a->id[0] != '<' &&
           (a->key == K_POS || a->key == K_SCALE || a->key == K_VEL) && e->b && e->b->k == N_NUM && e->b->num == 1 &&
           e->c && e->c->k == N_NUM && (e->c->num == 1 || e->c->num == 2);
}

static int can2(G2 *g, Node *e) {
    if (!numExpr(e)) return 0;
    switch (e->k) {
        case N_IDX: return okFast(e);
        case N_NUM:
        case N_BOOL: return 1;
        case N_ID: return pidx(g, e->info) >= 0 || gvar(g, e) >= 0;
        case N_UN: return (e->op == '!' || e->op == '-') && numExpr(e->a);
        case N_BIN:
            if (e->ty == TY_ANY || !numExpr(e->a) || !numExpr(e->b)) return 0;
            return strchr("&|+-*/%<>lgen", e->op) != NULL;
        case N_CALL:
            if (!e->isMath || e->args.n > 2) return 0;
            for (int i = 0; i < e->args.n; i++)
                if (!numExpr(e->args.v[i])) return 0;
            return 1;
    }
    return 0;
}

static int may2(G2 *g, Node *e) { /* 오류 · 부작용이 있을 수 있음 → 왼쪽부터 계산 */
    if (!can2(g, e)) return 1;
    switch (e->k) {
        case N_NUM:
        case N_BOOL:
        case N_ID: return 0;
        case N_UN: return may2(g, e->a);
        case N_BIN:
            if (e->op == '%' || (e->op == '/' && (e->ty == TY_INT || e->idv))) return 1;
            return may2(g, e->a) || may2(g, e->b);
    }
    return 1;
}

static void x2(G2 *g, Node *e, const char *E);

/* (3단계) 리스트 빠른 길: 리스트 항목 (형식이 정해지지 않은 값) 이 숫자라고 보고 C 로 계산 — 아니면 (_o = 0) 그 식 ·
 * 문장 전체를 실행기가 다시 (부작용 · 오류가 없는 식만) */
static int sp3(G2 *g, Node *e) {
    static int nc = -1;
    if (nc < 0) nc = getenv("JDH_NOCLIST") != NULL;
    if (!e || nc) return 0;
    if (can2(g, e) && !may2(g, e)) return 1;
    switch (e->k) {
        /* 리스트[i] · 행렬[r, c] */
        case N_IDX:
            return !e->strKey && e->a && e->a->k == N_ID && e->a->info && sp3(g, e->b) && (!e->c || sp3(g, e->c));
        case N_BIN:
            if (e->ty == TY_ANY) return e->op == '+' && sp3(g, e->a) && sp3(g, e->b);
            if (!numT(e->ty) || ((e->ty == TY_INT || e->idv) && e->op == '/') || e->chk) return 0;
            return strchr("+-*/<>lgen", e->op) && sp3(g, e->a) && sp3(g, e->b);
    }
    return 0;
}

static void xs(G2 *g, Node *e, const char *E, int o) {
    if (can2(g, e) && !may2(g, e)) {
        x2(g, e, E);
        return;
    }
    if (e->k == N_IDX && e->c) {
        bput(g->b, "jbc_mget(%d, %s, ", ndref(g, e), E);
        xs(g, e->b, E, o);
        bput(g->b, ", ");
        xs(g, e->c, E, o);
        bput(g->b, ", &_o%d)", o);
        return;
    }
    if (e->k == N_IDX) {
        bput(g->b, "jbc_lget(%d, %s, ", ndref(g, e), E);
        xs(g, e->b, E, o);
        bput(g->b, ", &_o%d)", o);
        return;
    }
    if (e->ty == TY_ANY) {
        bput(g->b, "jbc_chkn(%d, (", ndref(g, e));
        xs(g, e->a, E, o);
        bput(g->b, ") + (");
        xs(g, e->b, E, o);
        bput(g->b, "), &_o%d)", o);
        return;
    }
    int I = e->ty == TY_INT;
    const char *fn = "";
    switch (e->op) {
        case '+': fn = I ? "jbc_addi" : "jbc_add"; break;
        case '-': fn = I ? "jbc_subi" : "jbc_sub"; break;
        case '*': fn = I ? "jbc_muli" : "jbc_mul"; break;
        case '/': fn = "jbc_div"; break;
        case '<': fn = "jbc_lt"; break;
        case '>': fn = "jbc_gt"; break;
        case 'l': fn = "jbc_le"; break;
        case 'g': fn = "jbc_ge"; break;
        case 'e': fn = "jbc_eq"; break;
        case 'n': fn = "jbc_ne"; break;
    }
    bput(g->b, "%s(", fn);
    xs(g, e->a, E, o);
    bput(g->b, ", ");
    xs(g, e->b, E, o);
    bput(g->b, ")");
}

static void bin2(G2 *g, const char *fn, Node *e, int withPos, const char *E) {
    int both = may2(g, e->a) && may2(g, e->b);
    if (both) {
        int t = g->lab++;
        bput(g->b, "({ double _x%d = ", t);
        x2(g, e->a, E);
        bput(g->b, "; double _y%d = ", t);
        x2(g, e->b, E);
        bput(g->b, "; %s(_x%d, _y%d", fn, t, t);
    } else {
        bput(g->b, "%s(", fn);
        x2(g, e->a, E);
        bput(g->b, ", ");
        x2(g, e->b, E);
    }
    if (withPos) {
        bput(g->b, ", ");
        bstr(g->b, e->file);
        bput(g->b, ", %d", e->line);
    }
    bput(g->b, both ? "); })" : ")");
}

static void x2(G2 *g, Node *e, const char *E) {
    if (chkInt(e)) {
        e->chk = 0;
        bput(g->b, "jbc_trunc(");
        x2(g, e, E);
        bput(g->b, ")");
        e->chk = TY_INT;
        return;
    }
    if (!can2(g, e) && sp3(g, e)) { /* 리스트 빠른 길 (실패하면 evn 과 같게 실행기로) */
        int o = g->lab++, sv = DLF;
        DLF = 1;
        deleg(g, e);
        DLF = sv;
        bput(g->b, "({ int _o%d = 1; double _s%d = ", o, o);
        xs(g, e, E, o);
        SPE = E;
        bput(g->b, "; if (!_o%d) { ", o);
        DLF = 1;
        spill(g, e, 0, NULL);
        bput(g->b, "_s%d = jbc_evn(%d, %s); ", o, ndref(g, e), E);
        spill(g, e, 1, NULL);
        DLF = sv;
        bput(g->b, "} _s%d; })", o);
        return;
    }
    if (!can2(g, e)) {
        deleg(g, e);
        int t = g->lab++;
        SPE = E;
        bput(g->b, "({ ");
        spill(g, e, 0, NULL);
        bput(g->b, "double _d%d = jbc_evn(%d, %s); ", t, ndref(g, e), E);
        spill(g, e, 1, NULL);
        bput(g->b, "_d%d; })", t);
        return;
    }
    switch (e->k) {
        case N_IDX: bput(g->b, "jbc_okeep(%d, %s, %d)", ndref(g, e), E, (int)e->c->num - 1); return;
        case N_NUM: bnum(g->b, e->num); return;
        case N_BOOL: bput(g->b, e->num ? "1.0" : "0.0"); return;
        case N_ID: {
            int v = pidx(g, e->info);
            if (v >= 0) {
                bput(g->b, "v%d", v);
                return;
            }
            int k = gvar(g, e);
            bput(g->b, "(*(g%d ? g%d : (g%d = jbc_gp(%d, %s))))", k, k, k, ndref(g, e), E);
            return;
        }
        case N_UN:
            if (e->op == '!') {
                bput(g->b, "((");
                x2(g, e->a, E);
                bput(g->b, ") == 0 ? 1.0 : 0.0)");
                return;
            }
            bput(g->b, e->ty == TY_INT ? "jbc_i32(-(" : "(-(");
            x2(g, e->a, E);
            bput(g->b, "))");
            return;
        case N_BIN: {
            int I = e->ty == TY_INT;
            switch (e->op) {
                case '&':
                    bput(g->b, "((");
                    x2(g, e->a, E);
                    bput(g->b, ") == 0 ? 0.0 : ((");
                    x2(g, e->b, E);
                    bput(g->b, ") != 0 ? 1.0 : 0.0))");
                    return;
                case '|':
                    bput(g->b, "((");
                    x2(g, e->a, E);
                    bput(g->b, ") != 0 ? 1.0 : ((");
                    x2(g, e->b, E);
                    bput(g->b, ") != 0 ? 1.0 : 0.0))");
                    return;
                case '+': bin2(g, I ? "jbc_addi" : "jbc_add", e, 0, E); return;
                case '-': bin2(g, I ? "jbc_subi" : "jbc_sub", e, 0, E); return;
                case '*': bin2(g, I ? "jbc_muli" : "jbc_mul", e, 0, E); return;
                case '/':
                    if (I) bin2(g, "jbc_divi", e, 1, E);
                    else if (e->idv) bin2(g, "jbc_divz", e, 1, E);
                    else bin2(g, "jbc_div", e, 0, E);
                    return;
                case '%': bin2(g, "jbc_mod", e, 1, E); return;
                case '<': bin2(g, "jbc_lt", e, 0, E); return;
                case '>': bin2(g, "jbc_gt", e, 0, E); return;
                case 'l': bin2(g, "jbc_le", e, 0, E); return;
                case 'g': bin2(g, "jbc_ge", e, 0, E); return;
                case 'e': bin2(g, "jbc_eq", e, 0, E); return;
                case 'n': bin2(g, "jbc_ne", e, 0, E); return;
            }
            return;
        }
        case N_CALL: {
            int t = g->lab++;
            bput(g->b, "({ ");
            for (int i = 0; i < e->args.n; i++) {
                bput(g->b, "double _m%d_%d = ", t, i);
                x2(g, e->args.v[i], E);
                bput(g->b, "; ");
            }
            bput(g->b, "jbc_math(");
            bstr(g->b, e->name);
            bput(g->b, ", %d", e->args.n);
            for (int i = 0; i < 2; i++) {
                if (i < e->args.n) bput(g->b, ", _m%d_%d", t, i);
                else bput(g->b, ", 0.0");
            }
            bput(g->b, ", %d, ", e->ty == TY_INT);
            bstr(g->b, e->file);
            bput(g->b, ", %d); })", e->line);
            return;
        }
    }
}

static void co2(G2 *g, int ty, Node *e, const char *E) {
    if (ty == TY_INT) {
        bput(g->b, "jbc_i32(");
        x2(g, e, E);
        bput(g->b, ")");
    } else if (ty == TY_BIT) {
        bput(g->b, "((");
        x2(g, e, E);
        bput(g->b, ") != 0)");
    } else x2(g, e, E);
}

/* 이 문장이 C 로만 도나 (실행기로 넘기는 문장이 없음 — 식은 넘겨도 됨: 변수를 만들지 않음) */
static int pure2(G2 *g, Node *s);

static int pureL(G2 *g, NodeList *l) {
    for (int i = 0; i < l->n; i++)
        if (!pure2(g, l->v[i])) return 0;
    return 1;
}

static int pure2(G2 *g, Node *s) {
    switch (s->k) {
        case N_VAR: {
            if (s->priv) return 0; /* private = 실행기 (다시 실행 검사) */
            int v = s->pub ? -1 : pidx(g, s->info);
            return v >= 0 && g->sp[v] != 1;
        }
        case N_ASSIGN: return (pidx(g, s->info) >= 0 || gvar(g, s) >= 0) && numExpr(s->expr);
        case N_IF: return !s->isTry && pureL(g, &s->then) && (!s->hasEls || (s->elseIf ? pure2(g, s->els.v[0]) : pureL(g, &s->els)));
        case N_LOOP:
        case N_RUN: return pureL(g, &s->body);
    }
    return 0;
}

static int hasVar(NodeList *l) {
    for (int i = 0; i < l->n; i++)
        if (l->v[i]->k == N_VAR && !l->v[i]->pub) return 1;
    return 0;
}

static void st2(G2 *g, Node *s, const char *E, const char *H, int ind);

static void nullSp(G2 *g, NodeList *l) {
    for (int i = 0; i < l->n; i++) {
        Node *s = l->v[i];
        int v = s->k == N_VAR && !s->pub ? pidx(g, s->info) : -1;
        if (v >= 0 && g->sp[v] == 1) bput(g->b, " s%d = 0;", v);
        nullSp(g, &s->body);
        nullSp(g, &s->then);
        nullSp(g, &s->els);
    }
}

static void list2(G2 *g, NodeList *l, const char *E, const char *H, int ind, int root) {
    char E2[24], H2[24];
    const char *Hp = H;
    int env = !root && hasVar(l) && !pureL(g, l), k = 0;
    if (env) { /* block() 와 같게: var 가 있는 블록은 새 환경 */
        k = g->lab++;
        snprintf(E2, sizeof E2, "e%d", k);
        snprintf(H2, sizeof H2, "H%d", k);
        bput(g->b, "%*s{ void *e%d = jbc_take(%s);\n", ind * 4, "", k, E);
        E = E2;
        H = H2;
    }
    int Q = -1, li = 0;
    /* goTo 가 있는 몸통: 이 목록의 문장마다 이름표 · 신호가 S_GOTO 면 이 목록에서 그 줄을 찾음 (seq 와 같음) */
    if (g->gto) {
        Q = g->lab++;
        li = nlref(g, l);
    }
    for (int i = 0; i < l->n; i++) {
        char Hq[24];
        const char *Hs = H;
        if (Q >= 0) {
            snprintf(Hq, sizeof Hq, "Q%d", Q);
            Hs = Hq;
            bput(g->b, "%*sQ%d_%d: ;\n", ind * 4, "", Q, i);
        }
        bput(g->b, "%*sif ((r = jbc_gate2(%s, &bd)) != 0) goto %s;   /* %d */\n", ind * 4, "", E, Hs, l->v[i]->line);
        st2(g, l->v[i], E, Hs, ind);
        bput(g->b, "%*sif ((r = jbc_sig(r)) != 0) goto %s;\n", ind * 4, "", Hs);
    }
    if (Q >= 0) {
        bput(g->b, "%*sgoto Q%d_end;\n%*sQ%d: if (r == %d) switch (jbc_goto(%d)) {", ind * 4, "", Q, ind * 4, "", Q,
             S_GOTO, li);
        for (int i = 0; i < l->n; i++) bput(g->b, " case %d: goto Q%d_%d;", i, Q, i);
        bput(g->b, " }\n%*sgoto %s;\n%*sQ%d_end: ;\n", ind * 4, "", H, ind * 4, "", Q);
    }
    if (env) {
        /* 이 환경을 돌려주면 그 안의 칸은 없어짐 */
        Buf z = {0};
        Buf *ob = g->b;
        g->b = &z;
        bput(&z, " ");
        nullSp(g, l);
        g->b = ob;
        bput(g->b, "%*sjbc_give(e%d);%s goto N%d;\n%*sH%d: jbc_give(e%d);%s goto %s;\n%*sN%d: ; }\n", ind * 4, "", k,
             z.b, k, ind * 4, "", k, k, z.b, Hp, ind * 4, "", k);
        free(z.b);
    }
}

static void st2(G2 *g, Node *s, const char *E, const char *H, int ind) {
    int I = ind * 4;
    switch (s->k) {
        case N_VAR: {
            int v = s->pub ? -1 : pidx(g, s->info);
            if (v < 0) break;
            if (g->sp[v] == 1) { /* 실행기가 칸을 만들고 (값 계산 포함) → C 로 읽음 */
                int i = ndref(g, s);
                deleg(g, s);
                SPE = E;
                bput(g->b, "%*s", I, "");
                spill(g, s, 0, s->info);
                bput(g->b, "r = jbc_exec(%d, %s); s%d = jbc_slot(%d, %s); v%d = jbc_ld(s%d); ", i, E, v, i, E, v, v);
                spill(g, s, 1, s->info);
                bput(g->b, "\n");
                return;
            }
            bput(g->b, "%*sv%d = ", I, "", v);
            if (s->expr) co2(g, s->ty, s->expr, E);
            else bput(g->b, "0.0");
            bput(g->b, "; r = 0;\n");
            return;
        }
        case N_ASSIGN: {
            if (!numExpr(s->expr)) break;
            int v = pidx(g, s->info);
            if (v >= 0) {
                bput(g->b, "%*sv%d = ", I, "", v);
                co2(g, s->info->ty, s->expr, E);
                bput(g->b, "; r = 0;\n");
                return;
            }
            int k = gvar(g, s);
            if (k < 0) break; /* 오른쪽을 먼저 계산 (실행기와 같은 차례) 한 뒤 칸에 씀 */
            int t = g->lab++;
            bput(g->b, "%*s{ double _w%d = ", I, "", t);
            co2(g, s->info->ty, s->expr, E);
            bput(g->b, "; *(g%d ? g%d : (g%d = jbc_gp(%d, %s))) = _w%d; } r = 0;\n", k, k, k, ndref(g, s), E, t);
            return;
        }
        case N_IF: { /* runIf 와 같음 */
            if (s->isTry) break; /* 실행기가 (runTry) */
            int L = g->lab++, i = ndref(g, s);
            char Hh[24];
            snprintf(Hh, sizeof Hh, "L%d_h", L);
            bput(g->b, "%*sL%d_top: if ((", I, "", L);
            x2(g, s->expr, E);
            bput(g->b, ") != 0) {\n");
            list2(g, &s->then, E, Hh, ind + 1, 0);
            bput(g->b, "%*s}", I, "");
            if (s->hasEls) {
                bput(g->b, " else {\n");
                if (s->elseIf) st2(g, s->els.v[0], E, Hh, ind + 1);
                else list2(g, &s->els, E, Hh, ind + 1, 0);
                bput(g->b, "%*s}", I, "");
            }
            bput(g->b, "\n%*sgoto L%d_end;\n", I, "", L);
            bput(
                g->b,
                "%*sL%d_h: if ((r == %d || r == %d) && jbc_jump(%d)) { if (r == %d) goto L%d_end; jbc_slice(); goto L%d_top; }\n",
                I, "", L, S_BREAK, S_CONT, i, S_BREAK, L, L);
            bput(g->b, "%*sgoto %s;\n%*sL%d_end: r = 0;\n", I, "", H, I, "", L);
            return;
        }
        case N_LOOP: { /* runLoop 와 같음 */
            int L = g->lab++, i = ndref(g, s);
            char Hh[24];
            snprintf(Hh, sizeof Hh, "L%d_h", L);
            bput(g->b, "%*s{ double t%d = -1, c%d = 0, k%d = 0; (void)t%d; (void)c%d; (void)k%d;\n", I, "", L, L, L, L,
                 L, L);
            if (s->ms) {
                bput(g->b, "%*st%d = jbc_perf() + ", I + 4, "", L);
                x2(g, s->ms, E);
                bput(g->b, ";\n");
            }
            if (s->a) {
                bput(g->b, "%*sc%d = floor(", I + 4, "", L);
                x2(g, s->a, E);
                bput(g->b, ");\n");
            }
            bput(g->b, "%*sfor (;;) {\n", I + 4, "");
            if (s->a) bput(g->b, "%*sif (k%d++ >= c%d) break;\n", I + 8, "", L, L);
            if (s->ms) bput(g->b, "%*sif (jbc_perf() >= t%d) break;\n", I + 8, "", L);
            if (s->expr) {
                bput(g->b, "%*sif ((", I + 8, "");
                x2(g, s->expr, E);
                bput(g->b, ") == 0) break;\n");
            }
            list2(g, &s->body, E, Hh, ind + 2, 0);
            bput(g->b, "%*sgoto L%d_c;\n", I + 8, "", L);
            bput(g->b, "%*sL%d_h: if ((r == %d || r == %d) && jbc_jump(%d)) { if (r == %d) break; goto L%d_c; }\n",
                 I + 8, "", L, S_BREAK, S_CONT, i, S_BREAK, L);
            bput(g->b, "%*sgoto %s;\n%*sL%d_c: jbc_slice();\n", I + 8, "", H, I + 8, "", L);
            bput(g->b, "%*s}\n%*s}\n%*sr = 0;\n", I + 4, "", I, "", I, "");
            return;
        }
        case N_RUN:
            list2(g, &s->body, E, H, ind, 0);
            bput(g->b, "%*sr = 0;\n", I, "");
            return;
    }
    /* 숫자 변수 = 리스트 항목 식 */
    if (s->k == N_ASSIGN && !numExpr(s->expr) && numT(s->info ? s->info->ty : 0) && sp3(g, s->expr) &&
        (pidx(g, s->info) >= 0 || gvar(g, s) >= 0)) {
        int o = g->lab++, v = pidx(g, s->info), k = v < 0 ? gvar(g, s) : -1, sv = DLF;
        bput(g->b, "%*s{ int _o%d = 1; double _w%d = ", I, "", o, o);
        xs(g, s->expr, E, o);
        bput(g->b, ";\n%*s  if (_o%d) { ", I, "", o);
        if (v >= 0) {
            bput(g->b, "v%d = ", v);
        } else bput(g->b, "*(g%d ? g%d : (g%d = jbc_gp(%d, %s))) = ", k, k, k, ndref(g, s), E);
        bput(g->b, s->info->ty == TY_INT ? "jbc_i32(_w%d)" : s->info->ty == TY_BIT ? "(_w%d != 0)" : "_w%d", o);
        DLF = 1;
        deleg(g, s);
        SPE = E;
        bput(g->b, "; r = 0; } else { ");
        spill(g, s, 0, NULL);
        bput(g->b, "r = jbc_exec(%d, %s); ", ndref(g, s), E);
        spill(g, s, 1, NULL);
        bput(g->b, "} }\n");
        DLF = sv;
        return;
    }
    /* 리스트[번호] = 숫자 식 */
    if (s->k == N_EASSIGN && s->isList && !s->strKey && s->a && s->a->k == N_ID && s->a->info && sp3(g, s->b) &&
        sp3(g, s->expr)) {
        int o = g->lab++, sv = DLF;
        bput(g->b, "%*s{ int _o%d = 1; double _i%d = ", I, "", o, o);
        xs(g, s->b, E, o);
        bput(g->b, ", _w%d = ", o);
        xs(g, s->expr, E, o);
        DLF = 1;
        deleg(g, s);
        SPE = E;
        bput(g->b, ";\n%*s  if (_o%d && jbc_lset(%d, %s, _i%d, _w%d)) r = 0; else { ", I, "", o, ndref(g, s), E, o, o);
        spill(g, s, 0, NULL);
        bput(g->b, "r = jbc_exec(%d, %s); ", ndref(g, s), E);
        spill(g, s, 1, NULL);
        bput(g->b, "} }\n");
        DLF = sv;
        return;
    }
    /* 행렬[행, 열] = 숫자 식 */
    if (s->k == N_EASSIGN && !s->isList && s->c && s->a && s->a->k == N_ID && s->a->info && sp3(g, s->b) &&
        sp3(g, s->c) && sp3(g, s->expr)) {
        int o = g->lab++, sv = DLF;
        bput(g->b, "%*s{ int _o%d = 1; double _i%d = ", I, "", o, o);
        xs(g, s->b, E, o);
        bput(g->b, ", _j%d = ", o);
        xs(g, s->c, E, o);
        bput(g->b, ", _w%d = ", o);
        xs(g, s->expr, E, o);
        DLF = 1;
        deleg(g, s);
        SPE = E;
        bput(g->b, ";\n%*s  if (_o%d && jbc_mset(%d, %s, _i%d, _j%d, _w%d)) r = 0; else { ", I, "", o, ndref(g, s), E,
             o, o, o);
        spill(g, s, 0, NULL);
        bput(g->b, "r = jbc_exec(%d, %s); ", ndref(g, s), E);
        spill(g, s, 1, NULL);
        bput(g->b, "} }\n");
        DLF = sv;
        return;
    }
    deleg(g, s);
    SPE = E;
    bput(g->b, "%*s", I, "");
    spill(g, s, 0, NULL);
    bput(g->b, "r = jbc_exec(%d, %s); ", ndref(g, s), E);
    spill(g, s, 1, NULL);
    bput(g->b, "\n");
}

/* 실행기로 넘기는 마디가 이 변수를 건드리나 (조금이라도 의심되면 건드린다고 봄) */
static int refsD;
static int refs(Node *n, Info *v);

static int refsL(NodeList *l, Info *v) {
    for (int i = 0; i < l->n; i++)
        if (refs(l->v[i], v)) return 1;
    return 0;
}

static int refs(Node *n, Info *v) {
    if (!n) return 0;
    if (refsD > 400) return 1; /* 너무 깊음 = 건드린다고 봄 */
    if (n->info == v || n->asInfo == v || n->jinfo == v) return 1;
    if (n->k != N_CALL && n->name && !strcmp(n->name, v->name)) return 1;
    if ((n->asName && !strcmp(n->asName, v->name)) || (n->jname && !strcmp(n->jname, v->name))) return 1;
    refsD++;
    int r = 0;
    Node *ch[] = {n->a,         n->b,      n->c,      n->expr,    n->ms,       n->relChild,
                  n->relParent, n->saveAs, n->toExpr, n->forExpr, n->easeExpr, n->lnode};
    for (unsigned i = 0; i < sizeof ch / sizeof *ch && !r; i++)
        if (ch[i] && ch[i] != n && refs(ch[i], v)) r = 1;
    if (!r) r = refsL(&n->args, v) || refsL(&n->body, v) || refsL(&n->then, v) || refsL(&n->els, v);
    refsD--;
    return r;
}

/* goTo · label 이 있는 몸통은 실행기로 (줄 번호로 뛰는 것) */
static int hasGoto(NodeList *l);

static int goto1(Node *s) {
    if (s->k == N_CALL && s->target == M_JAW && s->name && (!strcmp(s->name, "goTo") || !strcmp(s->name, "label")))
        return 1;
    return hasGoto(&s->body) || hasGoto(&s->then) || hasGoto(&s->els);
}

static int hasGoto(NodeList *l) {
    for (int i = 0; i < l->n; i++)
        if (goto1(l->v[i])) return 1;
    return 0;
}

/* 올릴 수 있는 변수 후보: 이 몸통에서 선언한 숫자 var (+ 함수의 숫자 매개변수) */
static int candOk(Info *in, Module *m) {
    /* 익명 함수가 붙잡은 변수는 칸에 (클로저가 그 칸을 읽고 씀) */
    if (!in || in->hasDims || !numT(in->ty) || in->cap || in->capd) return 0;
    if (in->kind == VK_LOCAL) return 1;
    /* run{ } 바로 안의 var — 귀속 파일이면 다른 오브젝트가 obj.id.이름 으로 읽음 */
    return in->kind == VK_RVAR && !m->isLib && !m->bound;
}

static void cands(G2 *g, NodeList *l, Module *m) {
    for (int i = 0; i < l->n; i++) {
        Node *s = l->v[i];
        if (s->k == N_VAR && !s->pub && !s->hasDims && candOk(s->info, m) && pidx(g, s->info) < 0) {
            g->pv = jb_realloc(g->pv, sizeof(Info *) * (g->npv + 1));
            g->pn = jb_realloc(g->pn, sizeof(Node *) * (g->npv + 1));
            g->pn[g->npv] = s;
            g->pv[g->npv++] = s->info;
        }
        cands(g, &s->body, m);
        cands(g, &s->then, m);
        cands(g, &s->els, m);
    }
}

static void body2(G2 *g, Bd *bd, int k) {
    Node *d = bd->def;
    int di = d ? ndref(g, d) : 0;
    bput(g->b, "static int jbc_b%d(void *e0) {   /* %s:%d %s */\n    int r = 0, bd = -1;\n", k,
         d ? d->file : bd->m->file, d ? d->line : (bd->l->n ? bd->l->v[0]->line : 0), d ? d->name : "run");
    if (g->npv) {
        bput(g->b, "    double ");
        for (int i = 0; i < g->npv; i++) bput(g->b, "%sv%d = 0", i ? ", " : "", i);
        bput(g->b, ";\n");
        bput(g->b, "    void ");
        for (int i = 0; i < g->npv; i++) bput(g->b, "%s*s%d = 0", i ? ", " : "", i);
        bput(g->b, ";\n");
        for (int i = 0; i < g->npv; i++) bput(g->b, "    (void)s%d;\n", i);
    }
    for (int i = 0; i < g->ngi; i++) bput(g->b, "    double *g%d = 0; (void)g%d;\n", i, i);
    for (int i = 0; i < g->npv; i++)
        if (g->sp && g->sp[i] == 2) bput(g->b, "    void *z%d = 0; (void)z%d;\n", i, i);
    if (d)
        for (int p = 0; p < d->nparams; p++) {
            int v = pidx(g, d->params[p].info);
            if (v >= 0) bput(g->b, "    s%d = jbc_pslot(e0, %d, %d); v%d = jbc_ld(s%d);\n", v, di, p, v, v);
        }
    list2(g, bd->l, "e0", "Hret", 1, 1);
    bput(g->b, "    return 0;\n  Hret: return r;\n}\n");
}

/* 몸통 하나 → C (올릴 변수를 정한 뒤) */
static void genBody(Buf *out, int k) {
    Bd *bd = &BD[k];
    G2 g = {0};
    g.m = bd->m;
    g.gto = hasGoto(bd->l);
    cands(&g, bd->l, bd->m);
    if (bd->def)
        for (int p = 0; p < bd->def->nparams; p++) {
            Info *in = bd->def->params[p].info;
            if (candOk(in, bd->m) && pidx(&g, in) < 0) {
                g.pv = jb_realloc(g.pv, sizeof(Info *) * (g.npv + 1));
                g.pn = jb_realloc(g.pn, sizeof(Node *) * (g.npv + 1));
                g.pn[g.npv] = NULL;
                g.pv[g.npv++] = in;
            }
        }
    g.sp = jb_calloc(g.npv + 1);
    /* 넘기는 마디가 건드리는 변수 = sp — 더 바뀌지 않을 때까지 (sp 가 되면 그 var 도 넘기므로) */
    for (int changed = 1, first = 1; (changed && g.npv) || first; first = 0) { /* 한 번은 꼭 (gi 를 모음) */
        changed = 0;
        Buf t = {0};
        g.b = &t;
        g.dry = 1;
        g.ndl = 0;
        g.lab = 0;
        body2(&g, bd, k);
        free(t.b);
        for (int i = 0; i < g.npv; i++)
            if (g.sp[i] != 1) {
                int hit = 0, hitF = 0;
                for (int q = 0; q < g.ndl && !hit; q++)
                    if (refs(g.dl[q], g.pv[i])) {
                        if (g.dlf[q] && g.pn[i]) hitF = 1;
                        else hit = 1;
                    }
                if (hit) {
                    g.sp[i] = 1;
                    changed = 1;
                } else g.sp[i] = hitF ? 2 : 0;
            }
    }
    g.b = out;
    g.dry = 0;
    g.lab = 0;
    body2(&g, bd, k);
    free(g.pv);
    free(g.dl);
    free(g.sp);
    free(g.gi);
    free(g.dlf);
    free(g.pn);
}

static void collectBodies(void) {
    BD = NULL;
    NBD = 0;
#define ADDB(L_, M_, D_) \
    do { \
        NodeList *l_ = (L_); \
        int dup_ = 0; \
        for (int z = 0; z < NBD; z++) \
            if (BD[z].l == l_) dup_ = 1; \
        if (!dup_ && l_->n && (!hasGoto(l_) || !getenv("JDH_NOCGOTO"))) { \
            BD = jb_realloc(BD, sizeof(Bd) * (NBD + 1)); \
            BD[NBD].l = l_; \
            BD[NBD].m = (M_); \
            BD[NBD].def = (D_); \
            BD[NBD].ok = 1; \
            NBD++; \
        } \
    } while (0)
    for (int k = 0; k < NFN; k++)
        if (!FN[k].ok) ADDB(&FN[k].def->body, FN[k].m, FN[k].def);
    Module **ms[2] = {P.libs, P.tasks};
    int ns[2] = {P.nlibs, P.ntasks};
    for (int gi = 0; gi < 2; gi++)
        for (int i = 0; i < ns[gi]; i++) {
            Module *m = ms[gi][i];
            for (int q = 0; q < m->ast.n; q++)
                if (m->ast.v[q]->k == N_RUN) ADDB(&m->ast.v[q]->body, m, NULL);
        }
#undef ADDB
}

static const char *HEAD =
    "/* 자동으로 만든 파일 — jawbreaker --cgen (runtime/src/cgen.c) · 고치지 마세요 */\n"
    "#include <math.h>\n#include <stdint.h>\n#pragma GCC diagnostic ignored \"-Wunused-label\"\n#pragma GCC "
    "diagnostic ignored \"-Wunused-function\"\n"
    "typedef double (*JbcFn)(const double *a);\n"
    "typedef struct { const char *mod, *fn; JbcFn f; } JbcEnt;\n"
    "extern __thread int *JBC_DN;\n"
    "void jbc_slice(void); void jbc_fail(const char *file, int line, const char *msg);\n"
    "double jbc_math(const char *name, int n, double x0, double x1, int isInt, const char *file, int line);\n"
    "double jbc_mget(int i, void *env, double r, double c, int *ok); int jbc_mset(int i, void *env, double r, double c, double x);\n"
    "double jbc_lget(int i, void *env, double ix, int *ok); "
    "int jbc_lset(int i, void *env, double ix, double x); double jbc_chkn(int i, double x, int *ok); "
    "void *jbc_lzs(void *env, int i, double x);\n"
    "int jbc_gate(void *env); int jbc_gate2(void *env, int *bd); int jbc_goto(int li); "
    "double *jbc_gp(int i, void *env); int jbc_sig(int r); int jbc_exec(int i, void *env); "
    "double jbc_okeep(int i, void *env, int k); double jbc_evn(int i, void *env); int jbc_jump(int i);\n"
    "void *jbc_take(void *env); void jbc_give(void *env); double jbc_perf(void); "
    "void *jbc_pslot(void *env, int i, int p); void *jbc_slot(int i, void *env);\n"
    "double jbc_ld(void *s); void jbc_st(void *s, double x);\n"
    "static inline double jbc_i32(double x) {\n"
    "    if (x > -2147483649.0 && x < 2147483648.0) return (int32_t)x;\n"
    "    if (!isfinite(x)) return 0; double t = fmod(trunc(x), 4294967296.0); "
    "if (t < 0) t += 4294967296.0; return (int32_t)(uint32_t)t;\n"
    "}\n"
    "static inline void jbc_deep(const char *f, int l) { if (*JBC_DN >= 200) jbc_fail(f, l, \"함수 호출이 너무 깊습니다 (무한 재귀?)\"); }\n"
    "static inline double jbc_add(double x, double y) { return x + y; }\n"
    "static inline double jbc_sub(double x, double y) { return x - y; }\n"
    "static inline double jbc_mul(double x, double y) { return x * y; }\n"
    "static inline double jbc_div(double x, double y) { return x / y; }\n"
    "static inline double jbc_addi(double x, double y) { return jbc_i32(x + y); }\n"
    "static inline double jbc_subi(double x, double y) { return jbc_i32(x - y); }\n"
    "static inline double jbc_muli(double x, double y) { return (double)(int32_t)((uint32_t)jbc_i32(x) * (uint32_t)jbc_i32(y)); }\n"
    "static inline double jbc_trunc(double x) { return __builtin_trunc(x); }\n"
    "static inline double jbc_divz(double x, double y, const char *f, int l) { "
    "if (y == 0) jbc_fail(f, l, \"0으로 나눌 수 없습니다\"); return x / y; }\n"
    "static inline double jbc_divi(double x, double y, const char *f, int l) { "
    "if (y == 0) jbc_fail(f, l, \"0으로 나눌 수 없습니다\"); return jbc_i32(trunc(x / y)); }\n"
    "static inline double jbc_mod(double x, double y, const char *f, int l) { "
    "if (y == 0) jbc_fail(f, l, \"0으로 나눈 나머지는 구할 수 없습니다\"); return fmod(x, y); }\n"
    "static inline double jbc_lt(double x, double y) { return x < y; }\n"
    "static inline double jbc_gt(double x, double y) { return x > y; }\n"
    "static inline double jbc_le(double x, double y) { return x <= y; }\n"
    "static inline double jbc_ge(double x, double y) { return x >= y; }\n"
    "static inline double jbc_eq(double x, double y) { return x == y; }\n"
    "static inline double jbc_ne(double x, double y) { return x != y; }\n";

/* 파일 전체 (해시 줄 빼고) — --cgen 과 cgen_link 가 똑같이 만듦 */
static char *genAll(int *count) {
    collect();
    /* 컴파일할 수 있는 것만 남을 때까지 (못 하는 함수를 부르는 함수도 못 함) */
    for (int changed = 1; changed;) {
        changed = 0;
        for (int k = 0; k < NFN; k++)
            if (FN[k].ok) {
                Buf t = {0};
                if (!genFn(&t, k)) {
                    FN[k].ok = 0;
                    changed = 1;
                }
                free(t.b);
            }
    }
    Buf b = {0};
    int n = 0;
    bput(&b, "%s", HEAD);
    for (int k = 0; k < NFN; k++)
        if (FN[k].ok) { /* 서로 부를 수 있게 먼저 선언 */
            Node *d = FN[k].def;
            bput(&b, "static double jbc_f%d(", k);
            for (int i = 0; i < d->nparams; i++) bput(&b, "%sdouble", i ? ", " : "");
            bput(&b, d->nparams ? ");\n" : "void);\n");
        }
    for (int k = 0; k < NFN; k++)
        if (FN[k].ok) {
            genFn(&b, k);
            n++;
        }
    for (int k = 0; k < NFN; k++)
        if (FN[k].ok) {
            Node *d = FN[k].def;
            bput(&b, "static double jbc_w%d(const double *a) { (void)a; return jbc_f%d(", k, k);
            for (int i = 0; i < d->nparams; i++) bput(&b, "%sa[%d]", i ? ", " : "", i);
            bput(&b, "); }\n");
        }
    bput(&b, "const int JBC_N = %d;\nconst JbcEnt JBC_TAB[%d] = {\n", n, n ? n : 1);
    for (int k = 0; k < NFN; k++)
        if (FN[k].ok) {
            bput(&b, "    { ");
            bstr(&b, FN[k].m->name);
            bput(&b, ", ");
            bstr(&b, FN[k].def->name);
            bput(&b, ", jbc_w%d },\n", k);
        }
    bput(&b, "};\n");
    /* 2단계: run{ } · 함수 몸통 */
    free(ND);
    ND = NULL;
    NND = 0;
    free(NLS);
    NLS = NULL;
    NNL = 0;
    collectBodies();
    for (int k = 0; k < NBD; k++) genBody(&b, k);
    bput(&b, "const int JBC_NB = %d;\nint jbc_body(int k, void *e) {\n    switch (k) {\n", NBD);
    for (int k = 0; k < NBD; k++) bput(&b, "    case %d: return jbc_b%d(e);\n", k, k);
    bput(&b, "    }\n    return 0;\n}\n");
    if (count) *count = n;
    return b.b;
}

static void hashOf(const char *s, char out[17]) { /* FNV-1a 64 */
    unsigned long long h = 1469598103934665603ULL;
    for (const unsigned char *q = (const unsigned char *)s; *q; q++) {
        h ^= *q;
        h *= 1099511628211ULL;
    }
    snprintf(out, 17, "%016llx", h);
}

/* jawbreaker --cgen 나온파일.c — 검사가 끝난 뒤 (jb_build) */
int cgen_write(const char *path) {
    int n;
    char *t = genAll(&n);
    char h[17];
    hashOf(t, h);
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "쓸 수 없습니다: %s\n", path);
        free(t);
        return 1;
    }
    fputs(t, f);
    fprintf(f, "const char JBC_HASH[] = \"%s\";\n", h);
    fclose(f);
    printf("컴파일: 값 함수 %d / %d 개를 C 로 (%s)\n", n, NFN, path);
    printf("컴파일: run{ } · 함수 몸통 %d 개를 C 로\n", NBD);
    for (int k = 0; k < NFN; k++)
        if (!FN[k].ok && getenv("JDH_CGEN_WHY"))
            printf("  실행기로: %s:%d %s\n", FN[k].def->file, FN[k].def->line, FN[k].def->name);
    free(t);
    return 0;
}

/* 시작할 때 — 컴파일된 코드가 지금 코드와 같으면 이어 붙임 */
void cgen_link(void) {
    if (JBC_N <= 0 && JBC_NB <= 0) return;
    const char *ip = getenv("JDH_INTERP");
    if (ip && *ip && *ip != '0') return;
    char *t = genAll(NULL);
    char h[17];
    hashOf(t, h);
    free(t);
    int st = getenv("JDH_CGEN_STAT") != NULL;
    /* 코드가 바뀜 → 전부 실행기 */
    if (strcmp(h, JBC_HASH)) {
        if (st) fprintf(stderr, "[cgen] 해시 다름 → 실행기\n");
        return;
    }
    if (st) fprintf(stderr, "[cgen] 이어 붙임: 값 함수 %d · 몸통 %d\n", JBC_N, RT_OPT.debug ? 0 : NBD);
    for (int i = 0; i < JBC_N; i++)
        for (int k = 0; k < NFN; k++)
            if (FN[k].ok && !strcmp(FN[k].m->name, JBC_TAB[i].mod) && !strcmp(FN[k].def->name, JBC_TAB[i].fn))
                FN[k].def->cfn = (void *)JBC_TAB[i].f;
    if (RT_OPT.debug || JBC_NB != NBD) return; /* 디버거 (--debug) 는 문장마다 멈춰야 하므로 몸통은 실행기가 */
    for (int k = 0; k < NBD; k++) BD[k].l->cb = k + 1;
}
