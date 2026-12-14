/* run/u04_exec.c — 문장 실행 · 디버거 · 함수 부르기 (exec · seq · jdh_call)
 * run.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- 문장 ---------- */
static void slice(void) {
    if ((++C.ops & 127) != 0) return;
    if (C.sync > 0) {
        if (perf_now() - C.syncStart > 8000) RT(C.syncNode, "값을 돌려주는 함수가 8초 넘게 끝나지 않습니다 (무한 반복?)");
        return;
    }
    if (rt_mono() - C.sliceT > 4) gil_yield();
}
void jbc_slice(void) { slice(); }   /* 컴파일된 함수 (cgen.c) 의 반복 — 8초 감시 */
int rt_frozen_env(Tk *tk, Env *env);
/* ---- 디버거 (--debug · JawBreaker Dev.) — 웹 판의 makeDbg 와 같은 규칙
 *   표준 입력: 시작 전에 "bp <파일> <줄>" … 다음 "go" · 멈춘 뒤 "run" · "over" · "into" · "out" · "stop" · 언제든 "bp" · "unbp" · "clear"
 *   표준 출력: "@@JBDBG pause <파일>\t<줄>" · "@@JBDBG var <이름>\t<형식>\t<값>" (안쪽 환경부터 · 300자) · "@@JBDBG wait" (명령을 기다림)
 *   멈춘 동안은 GIL 을 놓음 (다른 run · 화면은 계속) · 값을 돌려주는 함수 안 (C.sync) 에서는 멈추지 않음 */
typedef struct { const char *file; int line; } Bp;
static Bp *BPS_; static int NBPS_; static int DBG_MODE; static Dc *DBG_DC; static int DBG_DEPTH; static pthread_mutex_t DBG_MU = PTHREAD_MUTEX_INITIALIZER;
static int dbgReadLine(char *b, int n) { if (!fgets(b, n, stdin)) return 0; size_t L = strlen(b); while (L && (b[L - 1] == '\n' || b[L - 1] == '\r')) b[--L] = 0; return 1; }
static void dbgBp(const char *ln, int on) {   /* "bp 파일 줄" — 파일은 프로젝트 기준 (공백 없음 · \ 도 /) */
    char f[512]; int line = 0; if (sscanf(ln, "%511s %d", f, &line) != 2) return;
    for (char *q = f; *q; q++) if (*q == '\\') *q = '/';
    const char *in = jb_in(f);
    for (int i = 0; i < NBPS_; i++) if (BPS_[i].file == in && BPS_[i].line == line) { if (!on) BPS_[i] = BPS_[--NBPS_]; return; }
    if (on) { BPS_ = jb_realloc(BPS_, sizeof(Bp) * (NBPS_ + 1)); BPS_[NBPS_].file = in; BPS_[NBPS_].line = line; NBPS_++; }
}
static int dbgCmd(const char *ln) {   /* 0 = 계속 기다림 · 1 = 이어 감 */
    if (!strncmp(ln, "bp ", 3)) { dbgBp(ln + 3, 1); return 0; }
    if (!strncmp(ln, "unbp ", 5)) { dbgBp(ln + 5, 0); return 0; }
    if (!strcmp(ln, "clear")) { NBPS_ = 0; return 0; }
    if (!strcmp(ln, "go") || !strcmp(ln, "run")) { DBG_MODE = 0; return 1; }
    if (!strcmp(ln, "into")) { DBG_MODE = 1; return 1; }
    if (!strcmp(ln, "over")) { DBG_MODE = 2; return 1; }
    if (!strcmp(ln, "out")) { DBG_MODE = 3; return 1; }
    if (!strcmp(ln, "stop")) { fflush(stdout); _exit(0); }
    return 0;
}
void rt_debug_start(void) {   /* 시작 전: 중단점을 받고 "go" 까지 */
    if (!RT_OPT.debug) return;
    printf("@@JBDBG ready\n"); fflush(stdout);
    char b[1024]; while (dbgReadLine(b, sizeof b)) if (dbgCmd(b)) break;
}
static Dc *dcFind(Env *env) { for (Env *e = env; e; e = e->p) if (e->dc) return e->dc; return NULL; }
static int dbgHit(Node *st, Env *env) {
    if (!st->line || !st->file) return 0;
    for (int i = 0; i < NBPS_; i++) if (BPS_[i].line == st->line && !strcmp(BPS_[i].file, st->file)) return 1;
    if (!DBG_MODE) return 0;
    Dc *dc = dcFind(env); int n = dc ? dc->n : 0;
    if (DBG_MODE == 1) return 1;
    if (DBG_MODE == 2) return dc == DBG_DC && n <= DBG_DEPTH;
    return dc == DBG_DC && n < DBG_DEPTH;
}
static void dbgPause(Node *st, Env *env) {
    /* 1) GIL 을 잡은 채로 알릴 글을 모두 만듦 (변수) 2) GIL 을 놓고 디버그 잠금 (여러 run 이 같이 멈추면 차례로 — GIL 과 잠금이 엇갈려 굳지 않게) 3) 명령을 기다림 */
    size_t cap = 4096, len = 0; char *out = jb_alloc(cap); out[0] = 0;
    #define PUT(...) do { int k_ = snprintf(NULL, 0, __VA_ARGS__); if (len + k_ + 1 > cap) { cap = (len + k_ + 1) * 2; out = jb_realloc(out, cap); } snprintf(out + len, cap - len, __VA_ARGS__); len += k_; } while (0)
    PUT("@@JBDBG pause %s\t%d\n", st->file, st->line);
    const char *seen[512]; int ns = 0;
    for (Env *e = env; e; e = e->p) for (int i = e->n - 1; i >= 0; i--) {
        Slot *sl = e->s[i]; int dup = 0; for (int k = 0; k < ns; k++) if (seen[k] == sl->name) dup = 1;
        if (dup || ns >= 512) continue; seen[ns++] = sl->name;
        char *t = fmt_any(sl->v); size_t L = strlen(t); for (size_t q = 0; q < L; q++) if (t[q] == '\n' || t[q] == '\r' || t[q] == '\t') t[q] = ' ';
        PUT("@@JBDBG var %s\t%s\t%.300s%s\n", sl->name, ty_name(sl->ty), t, L > 300 ? "…" : ""); free(t);
    }
    PUT("@@JBDBG wait\n");
    #undef PUT
    Dc *dc = dcFind(env);
    gil_unlock();
    pthread_mutex_lock(&DBG_MU);
    fputs(out, stdout); fflush(stdout); free(out);
    char b[1024]; int go = 0;
    while (!go && dbgReadLine(b, sizeof b)) go = dbgCmd(b);
    DBG_DC = dc; DBG_DEPTH = dc ? dc->n : 0;
    printf("@@JBDBG resume\n"); fflush(stdout);
    pthread_mutex_unlock(&DBG_MU);
    gil_lock();
}
/* 문장마다 먼저 — 멈춤 (terminateThis) · 일시 정지 · 귀속 오브젝트의 차례 (컴파일된 몸통도 같은 것을 부름 · jbc_gate) */
static inline int seqGate(Env *env) {
    if (env->tk && tk_dead(env->tk)) return S_DEAD;
    if (env->tk && tk_paused(env->tk)) {   /* 팝업 장면 · jaw.freezeRun */
        while (tk_paused(env->tk) && !tk_dead(env->tk)) rt_wait_frame();
        if (tk_dead(env->tk)) return S_DEAD;
    }
    if (RT_PAUSE && C.sync == 0) {   /* 일시 정지 — 다른 run · 화면은 그대로 (GIL 을 놓고 기다림) */
        while (RT_PAUSE && !(env->tk && tk_dead(env->tk))) rt_wait_frame();
        if (env->tk && tk_dead(env->tk)) return S_DEAD;
    }
    if (C.sync == 0 && env_self(env)) { int g = gfx_seq_gate(env); if (g != S_OK) return g; }
    return S_OK;
}
int jbc_gate(void *env) { return seqGate(env); }
void *jbc_take(void *env) { return env_take(env); }
void jbc_give(void *env) { env_give(env); }
double jbc_perf(void) { return perf_now(); }
int seq(NodeList *l, int i, Env *env) {
    if (i == 0 && l->cb) { extern int jbc_body(int k, void *env); return jbc_body(l->cb - 1, env); }   /* 컴파일된 몸통 (cgen.c 2단계) — 함수 포인터가 아닌 직접 부르기 (wasm Asyncify 는 함수 포인터 안에서 멈추지 못함) */
    for (; i < l->n; i++) {
        { int g = seqGate(env); if (g != S_OK) return g; }
        if (RT_OPT.debug && C.sync == 0 && dbgHit(l->v[i], env)) dbgPause(l->v[i], env);   /* 디버거 (--debug 일 때만) */
        int r = exec(l->v[i], env);
        if (r == S_OK && C.sig) { r = C.sig; C.sig = 0; }   /* 식 안에서 부른 값 함수의 sendto · terminateThis · 귀속 해제 (문장 끝에서) */
        if (r == S_GOTO) {
            int g = -1; for (int q = 0; q < l->n; q++) if (l->v[q]->line == C.gotoLine && l->v[q]->file == C.gotoFile) { g = q; break; }
            if (g < 0) return r;
            slice();
            i = g - 1; continue;
        }
        if (r != S_OK) return r;
    }
    return S_OK;
}
/* 블록: var 가 없으면 새 환경 없이 (반복마다 만들고 지우지 않음) — 이 블록에서 새 변수가 생기지 않으므로 같음 */
int block(NodeList *l, Env *env) {
    if (!l->decl) { l->decl = 1; for (int i = 0; i < l->n; i++) if (l->v[i]->k == N_VAR && !l->v[i]->pub) { l->decl = 2; break; } }
    if (l->decl == 1) return seq(l, 0, env);
    Env *b = env_take(env); int r = seq(l, 0, b); env_give(b); return r;
}
static int runIf(Node *s, Env *env) {
    for (;;) {
        int r;
        if (evn(s->expr, env) != 0) r = block(&s->then, env);
        else if (s->hasEls) r = s->elseIf ? exec(s->els.v[0], env) : block(&s->els, env);
        else r = S_OK;
        if ((r == S_BREAK || r == S_CONT) && C.jump == s) { if (r == S_BREAK) return S_OK; slice(); continue; }
        return r;
    }
}
static int runLoop(Node *s, Env *env) {
    double end = -1, cnt = 0, k = 0;
    if (s->ms) end = perf_now() + evn(s->ms, env);
    if (s->a) cnt = floor(evn(s->a, env));   /* loop [for (횟수)] — 처음에 한 번 읽음 · 0 이하 = 돌지 않음 */
    for (;;) {
        if (s->a && k++ >= cnt) return S_OK;
        if (end >= 0 && perf_now() >= end) return S_OK;
        if (s->expr && evn(s->expr, env) == 0) return S_OK;
        int r = block(&s->body, env);
        if ((r == S_BREAK || r == S_CONT) && C.jump == s) { if (r == S_BREAK) return S_OK; r = S_OK; }
        if (r != S_OK) return r;
        slice();
    }
}
int exec(Node *s, Env *env) {
    switch (s->k) {
    case N_USE: case N_LIB: case N_FUNC: case N_TYPE: return S_OK;
    case N_FASSIGN: {   /* (0.10.1) 값.필드 = 식; — 식을 먼저 (식이 변수를 바꿀 수 있음) 그다음 자리를 찾음 */
        Value v = dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->a->hasDims ? s->a->dims : NULL);
        Value *p = ev_ref(s->a, env);
        if (!p) { v_free(&v); RT(s, "값을 넣을 수 있는 변수가 아닙니다"); }
        v_free(p); *p = v; return S_OK;
    }
    case N_VAR:
        if (s->pub) return S_OK;
        if (isRec(s->ty)) { Value v = s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, NULL) : dflt(s->ty, s->dims); fnBind(&v, env); env_def(env, s->name, s->ty, NULL, v); return S_OK; }
        env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL, s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->hasDims ? s->dims : NULL) : dflt(s->ty, s->dims));
        return S_OK;
    case N_DSET: {   /* data.이름.setPart(시작, 끝, 값); — 장치에 귀속돼 있으면 먼저 풂 (그 순간의 바이트를 고침) */
        Value t = ev(s->args.v[2], env), v = to_data(t); v_free(&t);
        Slot *sl = slot_of(s->info, s->name, env, s);
        Data *d = sl->v.u.dt; size_t a, e; dRange(s, env, d->n, &a, &e);
        size_t k = v.u.dt->n, m = a + k + (d->n - e);
        if (d->rc == 1 && v.u.dt != d) {   /* 혼자 쓰는 바이트: 그 자리에서 고침 (같은 길이면 복사 없음) */
            if (m > d->n) d->b = jb_realloc(d->b, m);
            if (m != d->n) memmove(d->b + a + k, d->b + e, d->n - e);
            if (k) memcpy(d->b + a, v.u.dt->b, k);
            d->n = m;
        } else {   /* 다른 값과 나눠 쓰는 중: 새로 만듦 */
            unsigned char *o = jb_alloc(m ? m : 1);
            memcpy(o, d->b, a); if (k) memcpy(o + a, v.u.dt->b, k); memcpy(o + a + k, d->b + e, d->n - e);
            v_free(&sl->v); sl->v = v_data_own(o, m);
        }
        v_free(&v); return S_OK;
    }
    case N_ASSIGN: {
        Slot *sl = slot_of(s->info, s->name, env, s);
        {   /* s = s + "글자" (· 숫자 · 다른 변수): 그 자리에 이어 붙임 (매번 통째로 복사하지 않음) — 오른쪽이 부작용 없는 것일 때만 */
            Node *x = s->expr;
            if (x->k == N_BIN && x->op == '+' && x->ty == TY_STRING && !x->chk && x->a->k == N_ID && x->a->name == s->name && x->a->info == s->info && !x->a->chk
                && (x->b->k == N_STR || x->b->k == N_NUM || (x->b->k == N_ID && !x->b->chk)) && sl->ty == TY_STRING && sl->v.k == V_STR) {
                Value b = ev(x->b, env); char *y = fmt_val(b, x->b->ty); v_free(&b);
#ifdef JB_WASM   /* wasm: strlen 이 느려서 길이를 기억 (value.c 의 JB_SLEN_*) · realloc 은 제자리로 못 늘리면 통째로 복사 → 칸을 1.5배씩 */
                extern const char *JB_SLEN_P; extern size_t JB_SLEN_N;
                size_t la = sl->v.u.s == JB_SLEN_P ? JB_SLEN_N : strlen(sl->v.u.s), lb = strlen(y);
                if (la + lb + 1 > malloc_usable_size(sl->v.u.s)) sl->v.u.s = jb_realloc(sl->v.u.s, (la + lb + 1) * 3 / 2 + 16);
                JB_SLEN_P = sl->v.u.s; JB_SLEN_N = la + lb;
#else
                size_t la = strlen(sl->v.u.s), lb = strlen(y);
                sl->v.u.s = jb_realloc(sl->v.u.s, la + lb + 1);
#endif
                memcpy(sl->v.u.s + la, y, lb + 1); free(y);
                return S_OK;
            }
        }
        if (numTy(sl->ty) && numTy(s->expr->ty) && !s->expr->chk && sl->v.k == V_NUM) {   /* 숫자 → 숫자 변수: 값을 만들지 않고 (dco · co 와 같은 변환) */
            double x = evn(s->expr, env);
            sl = slot_of(s->info, s->name, env, s);
            sl->v.u.n = sl->ty == TY_INT ? i32(x) : sl->ty == TY_BIT ? (x != 0) : x; return S_OK;
        }
        int sk; Value v = dco(chkd(ev(s->expr, env), s->expr), sl->ty, sl->dims, &sk);
        if (sk) return S_OK;   /* data 가 이 형식에 맞지 않음 → 그대로 둠 */
        sl = slot_of(s->info, s->name, env, s);
        v_free(&sl->v); sl->v = v; return S_OK;
    }
    case N_EASSIGN: {
        if (s->isList) {
            Value *L = ev_ref(s->a, env); Value tmp; int own = 0;
            if (!L) { tmp = ev(s->a, env); L = &tmp; own = 1; }
            if (s->anyBase && L->k != V_LIST) { char *k = kind_txt(*L); RT(s, "[번호] 는 리스트 · compound 에만 쓸 수 있습니다 (값: %s)", k); }
            if (s->strKey) {   /* c["이름"] = 값; — 있으면 바꾸고 없으면 [이름, 값] 을 덧붙임 */
                char *k = evs(s->b, env); Value v = chkd(ev(s->expr, env), s->expr);
                if (!own) L = ev_ref(s->a, env);
                Value *p = keyOf(L->u.l, k);
                if (p) { v_free(p); *p = v; }
                else { Value pr = v_list(1); list_push(pr.u.l, v_str(k)); list_push(pr.u.l, v); list_push(L->u.l, pr); }
                free(k); if (own) v_free(&tmp); return S_OK;
            }
            double i = chkd(ev(s->b, env), s->b).u.n;
            if (!(i >= 1) || !isfinite(i)) { char *t = fmt_any(v_num(i)); RT(s->b, "리스트 번호는 1 이상이어야 합니다 (받은 값: %s)", t); }
            if (!own) L = ev_ref(s->a, env);
            if (i > L->u.l->n && i > 1e6) { char *t = fmt_any(v_num(i)); RT(s->b, "리스트 번호 %s 이(가) 너무 큽니다 (최대 1000000)", t); }
            while (L->u.l->n < (int)trunc(i)) list_push(L->u.l, v_num(0));
            int k = lix(i, L->u.l, s, 0);
            Value v = chkd(ev(s->expr, env), s->expr);
            if (!own) L = ev_ref(s->a, env);
            if (!L->u.l->comp && (v.k == V_LIST || v.k == V_MAT)) { char *kt = kind_txt(v); RT(s->expr, "리스트에는 숫자나 문자열만 넣을 수 있습니다 (받은 값: %s) — compound 를 쓰세요", kt); }
            if (k >= L->u.l->n) k = L->u.l->n - 1;
            v_free(&L->u.l->items[k]); L->u.l->items[k] = v;
            if (own) v_free(&tmp);
            return S_OK;
        }
        int r = 0, cc = 0; double *d;
        Value *m = NULL;
        if (s->a->k == N_OBJPROP) d = gfx_objmat(s->a, env, &r, &cc);
        else {
            m = ev_ref(s->a, env);
            if (!m) RT(s, "값을 넣을 수 있는 변수가 아닙니다");
            if (s->anyMat && m->k != V_MAT) { char *k = kind_txt(*m); RT(s, "[행, 열] 은 행렬에만 쓸 수 있습니다 (값: %s)", k); }
            d = m->u.m->d; r = m->u.m->r; cc = m->u.m->c;
        }
        double vi = evn(s->b, env), vj = evn(s->c, env);
        double v = chkd(ev(s->expr, env), s->expr).u.n;
        if (s->a->k == N_OBJPROP) d = gfx_objmat(s->a, env, &r, &cc); else { m = ev_ref(s->a, env); d = m->u.m->d; }
        int k = ix(vi, r, "행", s) * cc + ix(vj, cc, "열", s);
        if (d[k] == v) return S_OK;
        double old = d[k]; d[k] = v;
        if (s->a->k == N_OBJPROP) gfx_eassign_obj(s->a, env, k, v, old);
        return S_OK;
    }
    case N_OASSIGN: return gfx_oassign(s, env);
    case N_IF: return runIf(s, env);
    case N_LOOP: return runLoop(s, env);
    case N_RUN: return block(&s->body, env);
    case N_CALL: {
        int r;
        if (s->target == M_JAW || s->target == M_LIST) r = jaw_call(s, env);
        else if (s->target == M_EXT) r = ext_call(s, env);
        else if (s->target == M_USER) {
            Node *def = s->tdef; Dc *dc = dcOf(env);
            if (dc->n >= 200) RT(s, "함수 호출이 너무 깊습니다 (무한 재귀?)");
            Env *fenv = env_take(s->tmod->isLib ? lib_env(s->tmod->name) : envRoot(env)); fenv->dc = dc; fenv->tk = env->tk;   /* .jb 의 func 는 그 파일 (그 오브젝트) 의 변수 위에서 */
            for (int i = 0; i < def->nparams; i++) env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims, dcoD(chkd(ev(s->args.v[i], env), s->args.v[i]), def->params[i].ty, def->params[i].dims));
            dc->n++;
            r = seq(&def->body, 0, fenv);
            dc->n--;
            if (r == S_RET) { v_free(&C.ret); r = S_OK; }
            if (r == S_GOTO) jb_fail(C.gotoFile, C.gotoAt, "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", C.gotoLine, C.gotoLine);
            env_give(fenv);
        }
        else if (s->target == M_METH) r = methCall(s, env, NULL);
        else if (s->target == M_FNV) r = fnvRun(s, env, NULL);
        else if (s->target == M_BELONG) r = gfx_belong(s, env);
        else if (s->target == M_GLM) r = S_OK;   /* glm.setGL(); 은 검사 때 정함 (P.gl) */
        else r = gfx_call(s, env);
        if (r == S_OK && C.sig) { r = C.sig; C.sig = 0; }   /* 값 함수 안의 sendto · 귀속 해제 */
        return r;
    }
    }
    RT(s, "알 수 없는 문장입니다");
    return S_OK;
}
/* 오브젝트의 메서드 — hero.iceTea(…) · <태그>.iceTea(…) (태그면 그 메서드가 있는 오브젝트마다 · 없는 것은 건너뜀)
 *   그 오브젝트의 귀속 파일 (jaw.extends 부모 포함 · 내 것이 먼저) 의 func 를 그 오브젝트의 변수 · obj. (자기 자신) 위에서 · 인자는 한 번만 계산 */
static int methCall(Node *c, Env *env, Value *out) {
    Node *d0 = c->tdef; int np = c->args.n;
    Value *av = jb_alloc(sizeof(Value) * (np + 1));
    for (int i = 0; i < np; i++) av[i] = chkd(ev(c->args.v[i], env), c->args.v[i]);
    if (out) *out = dflt(d0->retTy, d0->retDims);
    const char **ids = NULL; int n = gfx_method_targets(c, env, &ids), r = S_OK;
    for (int k = 0; k < n; k++) {
        Node *def = NULL; Env *ie = gfx_method_find(ids[k], c->name, &def);
        if (!ie) { if (c->tagCall) continue; RT(c, "오브젝트 '%s' 에 귀속된 파일에 메서드 '%s' 이(가) 없습니다", ids[k], c->name); }
        Dc *dc = dcOf(env); if (dc->n >= 200) RT(c, "함수 호출이 너무 깊습니다 (무한 재귀?)");
        Env *fenv = env_new(ie); fenv->dc = dc; fenv->tk = out ? NULL : env->tk;
        for (int i = 0; i < def->nparams; i++) env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims, dcoD(v_copy(av[i]), def->params[i].ty, def->params[i].dims));
        const char *ps = C.selfNow; C.selfNow = ids[k];
        dc->n++;
        if (out && C.sync++ == 0) { C.syncNode = c; C.syncStart = perf_now(); }
        int rr = seq(&def->body, 0, fenv);
        dc->n--; if (out) C.sync--; C.selfNow = ps;
        if (rr == S_GOTO) jb_fail(C.gotoFile, C.gotoAt, "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", C.gotoLine, C.gotoLine);
        if (rr == S_RET) { if (out) { v_free(out); *out = C.ret; } else v_free(&C.ret); C.ret = v_num(0); rr = S_OK; }
        env_free(fenv);
        if (rr != S_OK) { if (out) { if (rr == S_SEND || rr == S_DEAD) C.sig = rr; } else r = rr; break; }
    }
    for (int i = 0; i < np; i++) v_free(&av[i]);
    free(av); free(ids);
    return r;
}
/* (0.10.1) 함수 형식 변수로 부르기 — 문장 (out = NULL · 기다리는 명령 가능) · 식 (out · 값 함수처럼 기다리지 못함) */
static int fnvRun(Node *c, Env *env, Value *out) {
    Slot *sl = slot_of(c->info, c->name, env, c); int fi = sl->v.k == V_FN ? (int)sl->v.u.n : -1;
    if (fi < 0 || fi >= JB_NFNS) RT(c, "'%s' 에 함수가 들어 있지 않습니다", c->name);
    int n = c->args.n; Value *av = jb_alloc(sizeof(Value) * (n + 1));
    for (int i = 0; i < n; i++) av[i] = chkd(ev(c->args.v[i], env), c->args.v[i]);
    int r = rt_fn_invoke(fi, c, av, n, env, out);
    free(av); return r;
}
/* 함수 값 하나를 부름 — 값은 av (가져감) · 메서드 값은 그 오브젝트 (지금 귀속된 파일의 같은 이름 메서드) 위에서 */
int rt_fn_invoke(int fi, Node *c, Value *av, int n, Env *env, Value *out) {
    FnRef R = JB_FNS[fi]; Node *def = R.def; Dc *dc = dcOf(env); Env *base;
    if (dc->n >= 200) RT(c, "함수 호출이 너무 깊습니다 (무한 재귀?)");
    if (R.obj) {
        gfx_need_obj(c);   /* methCall 과 같은 오류 */
        Node *d2 = NULL; base = gfx_method_find(R.obj, def->name, &d2);
        if (!base) RT(c, "오브젝트 '%s' 에 귀속된 파일에 메서드 '%s' 이(가) 없습니다", R.obj, def->name);
        def = d2;
    } else base = fnEnv(&R, env);
    Env *fenv = env_new(base); fenv->dc = dc; fenv->tk = out ? NULL : env->tk;
    for (int i = 0; i < def->nparams && i < n; i++) env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims, dcoD(av[i], def->params[i].ty, def->params[i].dims));
    const char *prevSelf = C.selfNow; if (R.obj) C.selfNow = R.obj;
    dc->n++;
    if (out && C.sync++ == 0) { C.syncNode = c; C.syncStart = perf_now(); }
    int r = seq(&def->body, 0, fenv);
    dc->n--; if (out) C.sync--; C.selfNow = prevSelf;
    if (r == S_GOTO) jb_fail(C.gotoFile, C.gotoAt, "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", C.gotoLine, C.gotoLine);
    if (out) {
        if (r == S_RET) *out = C.ret;
        else { if (r == S_SEND || r == S_DEAD) C.sig = r; *out = dflt(def->retTy, def->retDims); }
        C.ret = v_num(0); r = S_OK;
        fnBind(out, env);
    } else if (r == S_RET) { v_free(&C.ret); r = S_OK; }
    env_free(fenv);
    return r;
}
static Value callValue(Node *c, Env *env) {
    Node *def = c->tdef; Dc *dc = dcOf(env);
    if (dc->n >= 200) RT(c, "함수 호출이 너무 깊습니다 (무한 재귀?)");
    if (c->target == M_METH) { Value out; methCall(c, env, &out); return out; }
    if (def->cfn) {   /* 컴파일된 함수 (cgen.c) — 인자 · 깊이 · 8초 감시는 아래와 같게 */
        double sa[16], *a = def->nparams > 16 ? jb_alloc(sizeof(double) * def->nparams) : sa;
        for (int i = 0; i < def->nparams; i++) { Value v = dcoD(chkd(ev(c->args.v[i], env), c->args.v[i]), def->params[i].ty, def->params[i].dims); a[i] = v.k == V_NUM ? v.u.n : 0; v_free(&v); }
        dc->n++;
        if (C.sync++ == 0) { C.syncNode = c; C.syncStart = perf_now(); }
        extern __thread int *JBC_DN; int *pdn = JBC_DN; JBC_DN = &dc->n;
        double r = ((double (*)(const double *))def->cfn)(a);
        JBC_DN = pdn; dc->n--; C.sync--;
        if (a != sa) free(a);
        return v_num(r);
    }
    Env *fenv = env_take(c->tmod->isLib ? lib_env(c->tmod->name) : envRoot(env)); fenv->dc = dc; fenv->tk = NULL;
    for (int i = 0; i < def->nparams; i++) env_def(fenv, def->params[i].name, def->params[i].ty, def->params[i].dims, dcoD(chkd(ev(c->args.v[i], env), c->args.v[i]), def->params[i].ty, def->params[i].dims));
    const char *prevSelf = C.selfNow;
    dc->n++;
    if (C.sync++ == 0) { C.syncNode = c; C.syncStart = perf_now(); }
    int r = seq(&def->body, 0, fenv);
    dc->n--; C.sync--; C.selfNow = prevSelf;
    Value out;
    if (r == S_RET) out = C.ret;
    else {
        if (r == S_GOTO) jb_fail(C.gotoFile, C.gotoAt, "goTo(%d): %d번째 줄의 문장을 찾을 수 없습니다 — 지금 있는 블록이나 그 바깥 블록의 문장으로만 갈 수 있습니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", C.gotoLine, C.gotoLine);
        if (r == S_SEND || r == S_DEAD) C.sig = r;
        out = dflt(def->retTy, def->retDims);
    }
    C.ret = v_num(0);
    env_give(fenv);
    return out;
}

/* C · C++ · .jbx 에서 JB 함수 부르기 (엔진 1.8 · jdh.h 의 jdh_call) — "라이브러리id.함수" · 인자 JSON 배열 → 돌려준 값 JSON
 *   JB 가 부른 명령 · 값 안에서만 (EXT_NODE · 같은 스레드) · 값 함수처럼 그 안에서는 기다리는 명령을 못 씀 — 에디터의 jbCallJson 과 같은 문구 */
static char *callDup(const char *fn, const char *args) {   /* → malloc 한 JSON · 없는 함수 = NULL */
    if (!EXT_NODE) jdh_error("jdh_call 은 JB 가 부른 명령 · 값 안에서만 쓸 수 있습니다 (JDH_INIT · JDH_FRAME 에서는 안 됨)");
    const char *dot = fn ? strrchr(fn, '.') : NULL; if (!dot || dot == fn) return NULL;
    char lib[256]; snprintf(lib, sizeof lib, "%.*s", (int)(dot - fn), fn);
    Module *m = NULL; for (int i = 0; i < NLIB_ENVS; i++) if (!strcmp(LIB_MODS[i]->name, lib)) m = LIB_MODS[i];
    Node *def = NULL; if (m) for (int i = 0; i < m->nfuncs; i++) if (!strcmp(m->funcs[i]->name, dot + 1)) def = m->funcs[i];
    if (!def) return NULL;
    Value a; int ok = args && *args ? json_parse(args, &a) : (a = v_list(1), 1);
    if (ok <= 0) jdh_error("jdh_call 의 인자는 JSON 배열이어야 합니다 (예: \"[1, \\\"a\\\"]\")");
    if (a.k != V_LIST) { Value l = v_list(1); list_push(l.u.l, a); a = l; }
    Node *at = EXT_NODE;
    if (a.u.l->n != def->nparams) RT(at, "'%s' 은(는) 값 %d개가 필요합니다 (jdh_call 이 넘긴 값: %d개)", fn, def->nparams, a.u.l->n);
    Dc *dc = &dc0; if (dc->n >= 200) RT(at, "함수 호출이 너무 깊습니다 (무한 재귀?)");
    Env *fenv = env_new(lib_env(m->name)); fenv->dc = dc; fenv->tk = NULL;
    for (int i = 0; i < def->nparams; i++) {
        Value x = v_copy(a.u.l->items[i]); int ty = def->params[i].ty;
        int okt = ty == TY_STRING ? x.k == V_STR : (ty == TY_INT || ty == TY_FLOAT || ty == TY_BIT) ? x.k == V_NUM : (ty == TY_LIST || ty == TY_COMPOUND) ? x.k == V_LIST : ty == TY_DATA || ty == TY_ANY;
        if (!okt) { char *j = json_of(x); RT(at, "jdh_call: '%s' 의 %d번째 값 %s 은(는) %s 형식이 아닙니다", fn, i + 1, j, ty_name(ty)); }
        if (x.k == V_LIST) x.u.l->comp = ty == TY_COMPOUND;
        env_def(fenv, def->params[i].name, ty, def->params[i].dims, dcoD(x, ty, def->params[i].dims));
    }
    v_free(&a);
    const char *prevSelf = C.selfNow; const char *pc = EXT_CUR;
    dc->n++;
    if (C.sync++ == 0) { C.syncNode = at; C.syncStart = perf_now(); }
    int r = seq(&def->body, 0, fenv);
    dc->n--; C.sync--; C.selfNow = prevSelf; EXT_CUR = pc; EXT_NODE = at;
    Value res = r == S_RET ? C.ret : dflt(def->retTy, def->retDims); C.ret = v_num(0);
    env_free(fenv);
    char *j = def->retTy ? json_of(res) : jb_strdup("0"); v_free(&res);
    return j;
}
int jdh_call(const char *fn, const char *args, char *out, int n) {
    char *j = callDup(fn, args); if (!j) return -1;
    int L = (int)strlen(j); if (out && n > 0) { int k = L < n - 1 ? L : n - 1; memcpy(out, j, k); out[k] = 0; }
    free(j); return L;
}
/* 파이썬 jb.call (py.c) — 오류가 나도 파이썬 안에서 멈추지 않게 잡아 "e글" 로 돌려줌 · 성공 = "j" + JSON */
typedef struct { int dcn, sync; const char *self, *cur; Node *node; } CallSave;
static CallSave CSV;
static void callSave(void) { CSV.dcn = dc0.n; CSV.sync = C.sync; CSV.self = C.selfNow; CSV.cur = EXT_CUR; CSV.node = EXT_NODE; }
static void callRestore(void) { dc0.n = CSV.dcn; C.sync = CSV.sync; C.selfNow = CSV.self; EXT_CUR = CSV.cur; EXT_NODE = CSV.node; }
static char *callRes(const char *fn, char *j) {
    if (!j) return jb_fmt("eJB 함수 '%s' 이(가) 없습니다 (Use 한 .jbl 의 '별칭.함수' 꼴로 적습니다)", fn ? fn : "");
    char *r = jb_fmt("j%s", j); free(j); return r;
}
#ifndef JB_WASM
#include <setjmp.h>
extern __thread jmp_buf *JB_CATCH; extern __thread char JB_CATCH_MSG[1024]; extern __thread const char *JB_CATCH_FILE; extern __thread int JB_CATCH_LINE;
#else
extern char JB_CATCH_MSG[1024]; extern const char *JB_CATCH_FILE; extern int JB_CATCH_LINE;
#endif
static char *callErr(void) {
    if (JB_CATCH_FILE && *JB_CATCH_FILE) return jb_fmt("e%s (%s:%d)", JB_CATCH_MSG, JB_CATCH_FILE, JB_CATCH_LINE);
    return jb_fmt("e%s", JB_CATCH_MSG);
}
#ifndef JB_WASM
char *jdh__call_safe(const char *fn, const char *args) {
    callSave(); jmp_buf jb; jmp_buf *prev = JB_CATCH; JB_CATCH = &jb;
    if (setjmp(jb)) { JB_CATCH = prev; callRestore(); return callErr(); }
    char *j = callDup(fn, args); JB_CATCH = prev;
    return callRes(fn, j);
}
#else
int PY_TRY;   /* wasm.c 의 jb_fail: 켜져 있으면 글을 남기고 jbw_throw(4) → jbw.mjs 가 잡아 jbw_py_fail */
__attribute__((export_name("jbw_py_call"))) char *jbw_py_call(const char *fn, const char *args) {
    callSave(); PY_TRY = 1;
    char *j = callDup(fn, args); PY_TRY = 0;
    return callRes(fn, j);
}
__attribute__((export_name("jbw_py_fail"))) char *jbw_py_fail(void) { PY_TRY = 0; callRestore(); return callErr(); }
#endif

