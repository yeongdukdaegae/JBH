/* run/u04_exec.c — 문장 실행 · 디버거 · 함수 부르기 (exec · seq · jdh_call)
 * run.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- 문장 ---------- */
/* 빠른 길 (카운터 · 인라인) 과 느린 길 (시간 보기 · noinline) 을 나눔 — 느린 길은 128 번에 한 번 (docs/design/cgen-speed.md) */
static void slice_slow(void) __attribute__((noinline));
static inline void slice(void) { if (__builtin_expect((++C.ops & 127) != 0, 1)) return; slice_slow(); }
static void slice_slow(void) {
    if (C.sync > 0) {
        if (perf_now() - C.syncStart > 8000) RT(C.syncNode, "값을 돌려주는 함수가 8초 넘게 끝나지 않습니다 (무한 반복?)");
        return;
    }
    if (rt_mono() - C.sliceT > 4) gil_yield();
}
void jbc_slice(void) { slice(); }   /* 예전 cfn.c 용 (새로 만드는 C 는 jbc_tick) */
void jbc_tick(void) { slice_slow(); }   /* 컴파일된 반복이 128 바퀴마다 (생성된 C 의 지역 카운터 · JBC_TICK) — 8초 감시 · 차례 넘기기 */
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
    if (!strcmp(ln, "stop")) { extern void comp_release_all(void); comp_release_all(); fflush(stdout); _exit(0); }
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
/* (3단계) 컴파일된 몸통의 문 — 귀속 여부를 몸통마다 기억 (env_self 를 문장마다 끝까지 따라가지 않음 · 실행 중 BelongObj 하면 JBC_BGEN 이 바뀌어 다시 봄) */
int JBC_BGEN;
int jbc_gate2(void *ev, int *bd) {
    Env *env = ev;
    if (*bd != -2 && *bd != JBC_BGEN) *bd = env_self(env) ? -2 : JBC_BGEN;
    if (*bd == -2) return seqGate(env);
    if (env->tk && tk_dead(env->tk)) return S_DEAD;
    if (env->tk && tk_paused(env->tk)) { while (tk_paused(env->tk) && !tk_dead(env->tk)) rt_wait_frame(); if (tk_dead(env->tk)) return S_DEAD; }
    if (RT_PAUSE && C.sync == 0) { while (RT_PAUSE && !(env->tk && tk_dead(env->tk))) rt_wait_frame(); if (env->tk && tk_dead(env->tk)) return S_DEAD; }
    return S_OK;
}
/* (3단계) 리스트 빠른 길 — 숫자 항목이면 바로 · 아니면 *ok = 0 (오류를 내지 않음: 컴파일된 쪽이 그 식 · 문장을 실행기로 다시) */
extern Node *jbc_nd(int i);
static int jbcChkN(int w, double *x) {   /* dynChk 의 숫자 쪽 (w = 0 이면 확인 없음) */
    if (!w || w == TY_FLOAT || w == TY_BIT || w == -1) return 1;
    if (w == TY_INT) { *x = trunc(*x); return 1; }
    return 0;
}
double jbc_lget(int i, void *env, double ix, int *ok) {
    if (!*ok) return 0;
    Node *e = jbc_nd(i); Value *L = ev_ref(e->a, env);
    if (!L || L->k != V_LIST || !(ix >= 1 && ix <= L->u.l->n)) { *ok = 0; return 0; }
    Value *it = &L->u.l->items[(int)ix - 1];
    if (it->k != V_NUM) { *ok = 0; return 0; }
    double x = it->u.n; if (!jbcChkN(e->chk, &x)) { *ok = 0; return 0; }
    return x;
}
double jbc_chkn(int i, double x, int *ok) { if (*ok && !jbcChkN(jbc_nd(i)->chk, &x)) *ok = 0; return x; }
int jbc_lset(int i, void *env, double ix, double x) {
    Node *s = jbc_nd(i); Value *L = ev_refw(s->a, env);
    if (!L || L->k != V_LIST || !(ix >= 1 && isfinite(ix) && ix <= L->u.l->n)) return 0;
    if (!jbcChkN(s->expr->chk, &x)) return 0;
    l_mut(L); Value *it = &L->u.l->items[(int)ix - 1]; v_free(it); *it = v_num(x); return 1;
}
static double *jbcMat(Node *a, void *env, double r, double c) {   /* 행렬 칸 (범위 밖 · 행렬 아님 = NULL) */
    Value *m = ev_ref(a, env); if (!m || m->k != V_MAT) return NULL;
    if (!(r >= 0 && r < m->u.m->r && c >= 0 && c < m->u.m->c)) return NULL;   /* 0 부터 */
    return &m->u.m->d[(int)r * m->u.m->c + (int)c];
}
double jbc_mget(int i, void *env, double r, double c, int *ok) {
    if (!*ok) return 0;
    Node *e = jbc_nd(i); double *p = jbcMat(e->a, env, r, c); if (!p) { *ok = 0; return 0; }
    double x = *p; if (!jbcChkN(e->chk, &x)) { *ok = 0; return 0; }
    return x;
}
int jbc_mset(int i, void *env, double r, double c, double x) {
    Node *s = jbc_nd(i); if (!jbcChkN(s->expr->chk, &x)) return 0;
    double *p = jbcMat(s->a, env, r, c); if (!p) return 0;
    *p = x; return 1;
}
void *jbc_lzs(void *env, int i, double x) {   /* sp = 2 변수: 실행기가 읽을 칸을 지금 환경에 (있으면 값만) */
    Node *d = jbc_nd(i); Slot *s = env_own((Env *)env, d->name);
    if (s) { v_free(&s->v); s->v = v_num(x); return s; }
    return env_def((Env *)env, d->name, d->ty, NULL, v_num(x));
}
int jbc_goto(int li) {   /* seq 의 S_GOTO 와 같음: 이 목록에서 그 줄 (같은 파일) 을 찾으면 그 번호 · 없으면 -1 */
    extern NodeList *jbc_nl(int i); NodeList *l = jbc_nl(li);
    for (int q = 0; q < l->n; q++) if (l->v[q]->line == C.gotoLine && l->v[q]->file == C.gotoFile) { slice(); return q; }
    return -1;
}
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
    case N_FASSIGN: {   /* 값.필드 = 식; — 식을 먼저 (식이 변수를 바꿀 수 있음) 그다음 자리를 찾음 */
        if (s->a->cpx && JB_QMODE) {   /* 256 비트로 한쪽만 */
            Value ve = ev(s->expr, env); if (ve.k != V_NUM && ve.k != V_QD && ve.k != V_BIG) { char *k = kind_txt(ve); RT(s->expr, "복소수의 부분에는 숫자를 넣습니다 (값: %s)", k); }
            Q256 q = nQ(s->expr, ve); v_free(&ve); Value *p = ev_refw(s->a->a, env);
            if (!p) RT(s, "값을 넣을 수 있는 변수가 아닙니다");
            if (p->k != V_CPX) { Q256 z[2]; cQv(NULL, *p, z, s->a->a); v_free(p); *p = v_cpxq(z[0], z[1]); }
            cx_setq(p->u.cx, s->a->cpx - 1, q); return S_OK;
        }
        if (s->a->cpx) {   /* z.rl = 식; · z.im = 식; (복소수의 한쪽만 바꿈) */
            double x = evn(s->expr, env); Value *p = ev_refw(s->a->a, env);
            if (!p) RT(s, "값을 넣을 수 있는 변수가 아닙니다");
            if (p->k != V_CPX) { double z[2]; cOf(*p, z, s->a->a); v_free(p); *p = v_cpx(z[0], z[1]); }
            p->u.cx[s->a->cpx - 1] = x; return S_OK;
        }
        Value v = dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->a->hasDims ? s->a->dims : NULL);
        Value *p = ev_refw(s->a, env);
        if (!p) { v_free(&v); RT(s, "값을 넣을 수 있는 변수가 아닙니다"); }
        v_free(p); *p = v; return S_OK;
    }
    case N_VAR:
        if (s->pub) return S_OK;
        if (s->dyn) {   /* var dynFunc call f(…): 새 매개변수 변수 (이미 있던 것은 그대로) · f 칸 = 동적 함수 표의 번호 */
            for (int i = 0; i < s->nparams; i++) if (!s->dynOld[i]) env_def(env, s->params[i].name, s->params[i].ty, NULL, v_num(0));
            if (NDYN == CAPDYN) { CAPDYN = CAPDYN ? CAPDYN * 2 : 16; DYN = jb_realloc(DYN, sizeof(DynFn) * CAPDYN); }
            DYN[NDYN] = (DynFn){s, s->expr, env};
            env_def(env, s->name, TY_DYN, NULL, v_num(NDYN++));
            return S_OK;
        }
        if (s->house) {   /* var house: 같은 이름 · 같은 형식이면 같은 자리를 다시 씀 (값 그대로 · 초기값은 처음 한 번) */
            if (!HOUSE) RT(s, "house 변수 '%s' 을(를) 만들기 전에 jaw.setVarHouse(공유 버퍼); 가 필요합니다", s->name);
            int r = s->ty == TY_MATRIX ? s->dims[0] : 1, c = s->ty == TY_MATRIX ? s->dims[1] : 1, hi = -1;
            for (int i = 0; i < NHV; i++) if (!strcmp(HV[i].name, s->name)) hi = i;
            if (hi >= 0 && (HV[hi].ty != s->ty || HV[hi].r != r || HV[hi].c != c)) RT(s, "집에 이미 '%s' 이(가) 다른 형식으로 있습니다 (%s) — 같은 이름은 같은 형식으로만 씁니다", s->name, ty_name(HV[hi].ty));
            if (hi < 0) {
                int sz = s->ty == TY_INT ? 4 : s->ty == TY_BIT ? 1 : 8 * r * c, off = (HTOP + 7) & ~7;
                if ((size_t)off + sz > HOUSE->n) RT(s, "변수 집이 가득 찼습니다 (%zu 바이트) — jaw.share 의 크기를 늘립니다 ('%s' 에 %d 바이트가 더 필요)", HOUSE->n, s->name, (int)((size_t)off + sz - HOUSE->n));
                HV = jb_realloc(HV, sizeof(HVar) * (NHV + 1)); HV[NHV] = (HVar){jb_in(s->name), s->ty, r, c, off}; hi = NHV++; HTOP = off + sz;
                Value v0 = s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->hasDims ? s->dims : NULL) : dflt(s->ty, s->dims);
                for (int i = 0; i < r * c; i++) hvPut(&HV[hi], i, v0.k == V_MAT ? v0.u.m->d[i] : v0.k == V_NUM ? v0.u.n : 0);
                v_free(&v0);
            }
            Value v = s->ty == TY_MATRIX ? v_mat(r, c) : v_num(0);
            Slot *sl = env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL, v);
            if (sl->house) houseUnreg(sl);
            if (NHR == HRCAP) { HRCAP = HRCAP ? HRCAP * 2 : 16; HR = jb_realloc(HR, sizeof(HReg) * HRCAP); }
            HR[NHR] = (HReg){sl, hi, jb_alloc(sizeof(double) * r * c)}; sl->house = ++NHR;
            for (int i = 0; i < r * c; i++) { double x = hvGet(&HV[hi], i); HR[NHR - 1].sh[i] = x; slotSetNum(sl, i, x); }
            return S_OK;
        }
        if (s->priv) {   /* var private: 같은 run 에서 이 선언이 다시 실행되면 오류 (반복문 · goTo) */
            Tk *t = env->tk; while (t && !t->runId) t = t->up;
            if (t) { for (int q = 0; q < t->nprivDone; q++) if (t->privDone[q] == s) RT(s, "private 변수 '%s' 은(는) 한 run 에서 한 번만 선언합니다 — 이 줄이 다시 실행되었습니다 (반복문 · goTo 밖으로 옮깁니다)", s->name);
                t->privDone = jb_realloc(t->privDone, sizeof(Node *) * (t->nprivDone + 1)); t->privDone[t->nprivDone++] = s; }
            PrivSeed *sd = NULL;   /* 복제본: 원본의 값 이어받기 (같은 선언 먼저 · 없으면 같은 이름 · 형식) */
            if (t && t->up && t->up->nseed && !isRec(s->ty)) for (int k = 0; k < t->up->nseed; k++) { PrivSeed *z = &t->up->seed[k]; if (z->name != s->name || z->ty != s->ty || (s->hasDims && (z->dims[0] != s->dims[0] || z->dims[1] != s->dims[1]))) continue; if (z->n == s) { sd = z; break; } if (!sd) sd = z; }
            if (sd) { Slot *sl = env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL, v_copy(sd->v)); sl->priv = 1; return S_OK; }
            Slot *sl = env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL, s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->hasDims ? s->dims : NULL) : dflt(s->ty, s->dims));
            if (isRec(s->ty)) fnBind(&sl->v, env);
            sl->priv = 1; return S_OK;
        }
        if (isRec(s->ty)) { Value v = s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, NULL) : dflt(s->ty, s->dims); fnBind(&v, env); env_def(env, s->name, s->ty, NULL, v); return S_OK; }
        if (s->info && s->info->inf) {   /* jaw.setInfinite 가 고른 int: 선언부터 무한 자릿수 */
            Value v = s->expr ? chkd(ev(s->expr, env), s->expr) : v_num(0); Big *b = bOf(v, s->expr ? s->expr : s); v_free(&v);
            Slot *sl = env_def(env, s->name, s->ty, NULL, bVal(b)); sl->inf = 1; return S_OK;
        }
        env_def(env, s->name, s->ty, s->hasDims ? s->dims : NULL, s->expr ? dcoD(chkd(ev(s->expr, env), s->expr), s->ty, s->hasDims ? s->dims : NULL) : dflt(s->ty, s->dims));
        return S_OK;
    case N_DSET: {   /* data.이름.setPart(시작, 끝, 값); — 장치에 귀속돼 있으면 먼저 풂 (그 순간의 바이트를 고침) */
        if (s->str) {   /* setF64 · setI32 · setU8 — 그 자리를 고침 (공유 버퍼면 같이 쓰는 모두가 봄 · 아니면 나눠 쓰는 중일 때 새로 만듦) */
            Slot *sl = slot_of(s->info, s->name, env, s); Data *d = sl->v.u.dt;
            int w = s->str[3] == 'F' ? 8 : s->str[3] == 'I' ? 4 : 1; double ix = dIdx(s->args.v[0], env);
            if (ix < 0 || (ix + 1) * w > (double)d->n) RT(s, "data.%s.%s(%.0f, …): 번호가 범위 밖입니다 (0 ~ %zu)", s->name, s->str, ix, d->n / w ? d->n / w - 1 : 0);
            Value x = chkd(ev(s->args.v[1], env), s->args.v[1]); double xv = x.k == V_NUM ? x.u.n : 0; v_free(&x);
            if (d->rc > 1 && !d->shared) { unsigned char *o = jb_alloc(d->n ? d->n : 1); memcpy(o, d->b, d->n); size_t n = d->n; v_free(&sl->v); sl->v = v_data_own(o, n); d = sl->v.u.dt; }
            size_t o = (size_t)ix * w;
            if (d == HOUSE) house_flush();
            if (w == 8) memcpy(d->b + o, &xv, 8);
            else if (w == 4) { int32_t y = (int32_t)(xv != xv ? 0 : xv > 2147483647.0 ? 2147483647 : xv < -2147483648.0 ? (-2147483647 - 1) : (int64_t)xv); memcpy(d->b + o, &y, 4); }
            else d->b[o] = (unsigned char)((int64_t)xv & 255);
            if (d == HOUSE) house_load();   /* 집 버퍼를 직접 고침: 집 변수에 바로 보이게 */
            return S_OK;
        }
        Value t = ev(s->args.v[2], env), v = to_data(t); v_free(&t);
        Slot *sl = slot_of(s->info, s->name, env, s);
        Data *d = sl->v.u.dt; size_t a, e; dRange(s, env, d->n, &a, &e);
        size_t k = v.u.dt->n, m = a + k + (d->n - e);
        if (d->shared) {   /* 공유 버퍼: 크기 고정 · 같은 자리에 씀 */
            if (d == HOUSE) house_flush();
            if (m != d->n) { v_free(&v); RT(s, "data.%s 은(는) 공유 버퍼 (jaw.share) 라 크기를 바꿀 수 없습니다 — setPart 는 같은 길이로만 씁니다 (%zu 바이트 자리에 %zu 바이트)", s->name, e - a, k); }
            if (k) memcpy(d->b + a, v.u.dt->b, k);
            if (d == HOUSE) house_load();
            v_free(&v); return S_OK;
        }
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
        if (s->ty == TY_DYN) { dynOf(sl, s)->body = s->expr; return S_OK; }   /* f = 식; — 식을 기억 (계산하지 않음) */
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
        if (sl->inf) {   /* jaw.setInfinite 변수: 무한 자릿수로 받음 (float 은 소수점 아래 버림) */
            Value v = chkd(ev(s->expr, env), s->expr); Big *b = bOf(v, s->expr); v_free(&v);
            sl = slot_of(s->info, s->name, env, s); v_free(&sl->v); sl->v = bVal(b); return S_OK;
        }
        if (numTy(sl->ty) && numTy(s->expr->ty) && !s->expr->chk && !s->expr->big && sl->v.k == V_NUM) {   /* 숫자 → 숫자 변수: 값을 만들지 않고 (dco · co 와 같은 변환) */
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
            Value *L = ev_refw(s->a, env); Value tmp; int own = 0;
            if (!L) { tmp = ev(s->a, env); L = &tmp; own = 1; }
            if (s->anyBase && L->k != V_LIST) { char *k = kind_txt(*L); RT(s, "[번호] 는 리스트 · compound 에만 쓸 수 있습니다 (값: %s)", k); }
            if (s->strKey) {   /* c["이름"] = 값; — 있으면 바꾸고 없으면 [이름, 값] 을 덧붙임 */
                char *k = evs(s->b, env); Value v = chkd(ev(s->expr, env), s->expr);
                if (!own) L = ev_refw(s->a, env);
                l_mut(L); Value *p = keyOf(L->u.l, k);
                if (p) { v_free(p); *p = v; }
                else { Value pr = v_list(1); list_push(pr.u.l, v_str(k)); list_push(pr.u.l, v); list_push(L->u.l, pr); }
                free(k); if (own) v_free(&tmp); return S_OK;
            }
            double i = chkd(ev(s->b, env), s->b).u.n;
            if (!(i >= 1) || !isfinite(i)) { char *t = fmt_any(v_num(i)); RT(s->b, "리스트 번호는 1 이상이어야 합니다 (받은 값: %s)", t); }
            if (!own) L = ev_refw(s->a, env);
            if (i > L->u.l->n && i > 1e6) { char *t = fmt_any(v_num(i)); RT(s->b, "리스트 번호 %s 이(가) 너무 큽니다 (최대 1000000)", t); }
            l_mut(L); while (L->u.l->n < (int)trunc(i)) list_push(L->u.l, v_num(0));
            int k = lix(i, L->u.l, s, 0);
            Value v = chkd(ev(s->expr, env), s->expr);
            if (!own) L = ev_refw(s->a, env);
            if (!L->u.l->comp && (v.k == V_LIST || v.k == V_MAT)) { char *kt = kind_txt(v); RT(s->expr, "리스트에는 숫자나 문자열만 넣을 수 있습니다 (받은 값: %s) — compound 를 쓰세요", kt); }
            if (k >= L->u.l->n) k = L->u.l->n - 1;
            l_mut(L);
            v_free(&L->u.l->items[k]); L->u.l->items[k] = v;
            if (own) v_free(&tmp);
            return S_OK;
        }
        int r = 0, cc = 0; double *d;
        Value *m = NULL;
        if (s->a->k == N_OBJPROP) d = gfx_objmat(s->a, env, &r, &cc);
        else {
            m = ev_refw(s->a, env);
            if (!m) RT(s, "값을 넣을 수 있는 변수가 아닙니다");
            if (s->anyMat && m->k != V_MAT) { char *k = kind_txt(*m); RT(s, "[행, 열] 은 행렬에만 쓸 수 있습니다 (값: %s)", k); }
            d = m->u.m->d; r = m->u.m->r; cc = m->u.m->c;
        }
        double vi = evn(s->b, env), vj = evn(s->c, env);
        Value ve = chkd(ev(s->expr, env), s->expr); double v = ve.k == V_QD ? q_tod(qd_of(ve)) : ve.u.n;
        if (s->a->k == N_OBJPROP) d = gfx_objmat(s->a, env, &r, &cc); else { m = ev_refw(s->a, env); d = m->u.m->d; }
        int k = ix(vi, r, "행", s) * cc + ix(vj, cc, "열", s);
        if (JB_QMODE && s->a->k != N_OBJPROP && (ve.k == V_QD || (s->expr->k == N_NUM && !s->expr->cpx))) { Q256 q = nQ(s->expr, ve); v_free(&ve); m_setq(m->u.m, k, q); return S_OK; }   /* 256 비트 그림자 */
        v_free(&ve);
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
        else if (s->target == M_DYN) { Value v = dynCall(s, env); v_free(&v); r = S_OK; }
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
/* dynFunc — f(값, …): 값을 모두 먼저 계산 → 매개변수 변수 (선언한 자리의 칸 · 이미 있던 변수면 그 변수) 에 넣음 → 몸통을 선언한 자리의 환경에서 계산
 *   f() = 지금 매개변수 값 그대로 · 몸통은 선언한 곳에서 보이는 변수만 (검사기) 이라 그 환경에서 늘 찾음 */
static DynFn *dynOf(Slot *sl, Node *at) {
    int k = sl->v.k == V_NUM ? (int)sl->v.u.n : -1;
    if (sl->ty != TY_DYN || k < 0 || k >= NDYN) RT(at, "'%s' 은(는) dynFunc 가 아닙니다", sl->name);
    return &DYN[k];
}
/* advMath 기호 계산 (dfc · lim) 이 함수를 식으로 펼칠 때: 사용자 함수의 바탕 환경 · dynFunc 의 선언 · 지금 몸통 · 환경 */
Env *rt_fn_base(Node *c, Env *env) { return c->tmod && c->tmod->isLib ? lib_env(c->tmod->name) : envRoot(env); }
int rt_dyn_parts(Node *c, Env *env, Node **decl, Node **body, Env **denv) { DynFn *d = dynOf(slot_of(c->info, c->name, env, c), c); *decl = d->decl; *body = d->body; *denv = d->env; return d->body != NULL; }
static __thread int dynDepth;
static Value dynCall(Node *c, Env *env) {
    DynFn *d = dynOf(slot_of(c->info, c->name, env, c), c);
    Node *decl = d->decl; Env *de = d->env;
    if (!d->body) RT(c, "dynFunc '%s' 에 아직 식이 없습니다 — %s = 식; 으로 넣습니다 (예: %s = %s * 2;)", c->name, c->name, c->name, decl->nparams ? decl->params[0].name : "1");
    int np = c->args.n; Value av[32];
    for (int i = 0; i < np; i++) av[i] = chkd(ev(c->args.v[i], env), c->args.v[i]);
    for (int i = 0; i < np; i++) {
        Param *p = &decl->params[i]; Slot *ps = slot_of_slow(p->info, p->name, de, NULL);
        Value v = co(av[i], ps->ty); v_free(&av[i]); v_free(&ps->v); ps->v = v;
    }
    if (++dynDepth > 200) { dynDepth = 0; RT(c, "dynFunc '%s' 가 너무 깊게 서로 부릅니다 (200 단계) — 몸통이 자기 자신을 다시 부르는지 봅니다", c->name); }
    Node *b = d->body;
    Value r = chkd(ev(b, de), b); dynDepth--;
    double x = r.k == V_NUM ? r.u.n : 0; v_free(&r);
    return v_num(x);
}
/* 함수 형식 변수로 부르기 — 문장 (out = NULL · 기다리는 명령 가능) · 식 (out · 값 함수처럼 기다리지 못함) */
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
    fn_retain(fi);   /* 도는 동안 클로저가 지워지지 않게 (몸통이 그 변수를 바꿔도) */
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
    fn_release(fi);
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
        if (x.k == V_LIST) { l_mut(&x); x.u.l->comp = ty == TY_COMPOUND; }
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
/* ---- JawHelper: C · 파이썬 파일을 .jb 처럼 실행 (jaw.setup · sendto · setUpJaw · sendJaw) ----
 *   흐름 하나 = 스레드 하나 (run 과 같음 · 전역 잠금 아래) · C 는 JAW_MAIN 함수 · 파이썬은 파일 맨 위부터
 *   sendJaw: 이 흐름은 여기서 끝나고 그 파일로 넘어감 (C 는 setjmp · longjmp · 파이썬은 예외) */
int rt_foreign_kind(const char *p) {
    size_t L = p ? strlen(p) : 0;
    if (L > 3 && !strcmp(p + L - 3, ".py")) return 1;
    if ((L > 2 && !strcmp(p + L - 2, ".c")) || (L > 4 && !strcmp(p + L - 4, ".cpp"))) return 2;
    if (L > 3 && (!strcmp(p + L - 3, ".js") || !strcmp(p + L - 4, ".mjs"))) return 3;   /* JS (QuickJS · js.c) */
    return 0;
}
static const JdhLib *cflowLib(const char *path) {   /* jdh 가 정한 이름 (src_ + 경로의 영문 · 숫자 밖은 _) */
    char *id = jb_fmt("src_%s", path); for (char *q = id + 4; *q; q++) if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9'))) *q = '_';
    const JdhLib *r = NULL; for (int i = 0; i < JDH_NLIBS; i++) if (!strcmp(JDH_LIBS[i].id, id)) r = &JDH_LIBS[i];
    free(id); return r;
}
#ifndef JB_WASM
#include <setjmp.h>
static __thread jmp_buf *CFLOW_J; static __thread const char *CFLOW_TO;
#endif
static int runForeign(const char *path) {
    for (;;) {
        const char *next = NULL;
        if (rt_foreign_kind(path) == 1) next = py_flow(path);
        else if (rt_foreign_kind(path) == 3) { extern const char *js_flow(const char *); next = js_flow(path); }
        else {
#ifdef JB_WASM
            jb_fail(path, 0, "C 파일을 흐름으로 실행하는 것 (JAW_MAIN) 은 아직 EXE 에서만 됩니다");
#else
            const JdhLib *L = cflowLib(path);
            if (!L || !L->main) jb_fail(path, 0, "C 파일 '%s' 을(를) 실행할 수 없습니다 — JAW_MAIN { } 이 있어야 하고, jdh run (· build) 으로 실행해야 EXE 에 컴파일되어 들어갑니다", path);
            jmp_buf j; jmp_buf *sv = CFLOW_J; CFLOW_J = &j; const char *svc = EXT_CUR;
            if (!setjmp(j)) { EXT_CUR = L->id; L->main(); } else next = CFLOW_TO;
            CFLOW_J = sv; EXT_CUR = svc;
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
    if (!n || !proj_file(n)) { char sh[200]; snprintf(sh, sizeof sh, "%.180s", raw ? raw : ""); free(n); jb_fail("", 0, "%s: 프로젝트에 '%s' 파일이 없습니다", what, sh); }
    const char *p = proj_file(n)->path; free(n);
    if (!rt_foreign_kind(p)) {
        size_t L = strlen(p); if (L < 3 || strcmp(p + L - 3, ".jb")) jb_fail("", 0, "%s: .jb · .py · .c · .cpp 파일만 실행할 수 있습니다 (%s)", what, p);
        if (!task_by_path(p)) jb_fail("", 0, "%s(\"%s\"): 검사 때 찾지 못한 .jb 파일입니다 — 경로를 따옴표 안의 글자 상수로 적어야 실행 전에 검사됩니다", what, p);
    }
    return p;
}
void jdh_jaw_setup(const char *raw) {
    const char *p = flowPath(raw, "setUpJaw");
    if (rt_alive() >= 4096) jb_fail("", 0, "setUpJaw 으로 동시에 실행 중인 파일이 너무 많습니다");
    rt_sys("⇉ setUpJaw %s", p); if (!rt_scene_only(p)) rt_setup_task(p, NULL);
}
void jdh_jaw_send(const char *raw) {
    const char *p = flowPath(raw, "sendJaw");
#ifndef JB_WASM
    if (!CFLOW_J) jb_fail("", 0, "sendJaw 는 jaw.setup · sendto 로 실행한 C 파일 (JAW_MAIN) 의 흐름 안에서만 씁니다 — JB 가 부른 C 함수 안에서는 못 씀");
    CFLOW_TO = p; longjmp(*CFLOW_J, 1);
#else
    (void)p; jb_fail("", 0, "sendJaw 는 아직 EXE 에서만 됩니다");
#endif
}
/* (0.10.2) 전송 — jaw.transmittToOther("id", 값[, 형식]) · 모든 언어 (JB · C · 파이썬 · JS) 가 같은 우편함 (전역 잠금 안)
 *   내용은 글자로 둠: string = 그대로 · 다른 형식 = JSON · 형식 = "int" · "float" · "bit" · "string" · "matrix[행, 열]" · "list" · "compound"
 *   받기: isTransmitted / jaw.isTmed (bit) = 아직 읽지 않은 것이 있음 · transmittContent / jaw.TmCn = 가장 최근 내용 (형식을 적으면 그 형식으로 · 다르면 오류) · 읽으면 isTmed = 0 */
typedef struct { char *id, *msg, *rd, *ty; int fresh; } TmBox;
static TmBox *TMS; static int NTM, CTM;
static TmBox *tmFind(const char *id, int make) {
    for (int i = 0; i < NTM; i++) if (!strcmp(TMS[i].id, id)) return &TMS[i];
    if (!make) return NULL;
    if (NTM >= 65536) jb_fail("", 0, "transmittToOther: 전송 id 가 너무 많습니다 (65536 개까지)");
    if (NTM == CTM) { CTM = CTM ? CTM * 2 : 16; TMS = realloc(TMS, sizeof *TMS * CTM); }
    TmBox *t = &TMS[NTM++]; t->id = jb_strdup(id); t->msg = NULL; t->rd = NULL; t->ty = NULL; t->fresh = 0; return t;
}
static char *tmTyNorm(const char *ty, const char *who) {   /* 형식 글자를 한 꼴로 ("matrix[2,3]" → "matrix[2, 3]") · 모르는 형식 = 오류 */
    if (!ty || !*ty) return jb_strdup("string");
    static const char *K[] = {"int", "float", "bit", "string", "list", "compound"};
    for (int i = 0; i < 6; i++) if (!strcmp(ty, K[i])) return jb_strdup(K[i]);
    if (!strcmp(ty, "double")) return jb_strdup("float");
    int r, c; if (!strncmp(ty, "matrix[", 7) && sscanf(ty + 7, "%d ,%d", &r, &c) == 2 && r >= 1 && c >= 1 && strchr(ty, ']')) return jb_fmt("matrix[%d, %d]", r, c);
    char sh[60]; snprintf(sh, sizeof sh, "%.50s", ty);
    jb_fail("", 0, "%s: 형식 \"%s\" 은(는) 쓸 수 없습니다 (int · float · bit · string · matrix[행, 열] · list · compound)", who, sh); return NULL;
}
void jdh_jaw_transmit(const char *id, const char *msg, const char *ty) {
    if (!id || !*id) jb_fail("", 0, "transmittToOther: 전송 id 가 비었습니다");
    char *t = tmTyNorm(ty, "transmittToOther"); const char *m = msg ? msg : "";
    if (strcmp(t, "string")) {   /* C · 파이썬 · JS 가 보낸 글자가 그 형식인지 */
        int ok; if (!strcmp(t, "int") || !strcmp(t, "float") || !strcmp(t, "bit")) { char *e; strtod(m, &e); while (*e == ' ') e++; ok = *m && !*e; }
        else { Value v; ok = json_parse(m, &v) > 0; if (ok) { ok = v.k == V_LIST; v_free(&v); } }
        if (!ok) { char sh[60]; snprintf(sh, sizeof sh, "%.50s", m); char *tt = t; jb_fail("", 0, "transmittToOther(\"%s\"): 내용 \"%s\" 은(는) %s 가 아닙니다 (string 이 아니면 JSON 글자로 보냅니다)", id, sh, tt); }
    }
    TmBox *b = tmFind(id, 1); free(b->msg); free(b->ty); b->msg = jb_strdup(m); b->ty = t; b->fresh = 1;
}
int jdh_jaw_tmed(const char *id) { TmBox *t = id ? tmFind(id, 0) : NULL; return t && t->fresh; }
const char *jdh_jaw_tmty(const char *id) { TmBox *t = id ? tmFind(id, 0) : NULL; return t && t->ty ? t->ty : ""; }   /* 온 형식 ("" = 온 적 없음) */
const char *jdh_jaw_tmcn(const char *id, const char *want) {   /* 돌려준 글자는 같은 id 를 다시 읽을 때까지 그대로 · want = 받을 형식 (NULL · "" = 검사 안 함) */
    TmBox *t = id ? tmFind(id, 0) : NULL;
    if (want && *want) {
        char *w = tmTyNorm(want, "transmittContent");
        if (!t) { free(w); jb_fail("", 0, "TmCn(\"%s\"): 아직 온 것이 없습니다 (isTmed 로 먼저 확인)", id ? id : ""); }
        if (strcmp(w, t->ty)) { char sh[160]; snprintf(sh, sizeof sh, "TmCn(\"%.60s\"): %s 로 왔습니다 (%s 로 받으려 함)", id, t->ty, w); free(w); jb_fail("", 0, "%s", sh); }
        free(w);
    }
    if (!t) return "";
    free(t->rd); t->rd = jb_strdup(t->msg ? t->msg : ""); t->fresh = 0; return t->rd;
}
static Value tmDecode(Node *e, const char *ty, const char *txt) {   /* JB 의 jaw.TmCn("id", 형식) → 값 */
    if (!strcmp(ty, "string")) return v_str(txt);
    if (!strcmp(ty, "int") || !strcmp(ty, "float") || !strcmp(ty, "bit")) return v_num(strtod(txt, NULL));
    char *o = jb_obj_pairs(txt); Value v; int ok = json_parse(o ? o : txt, &v) > 0; free(o);
    if (!ok || v.k != V_LIST) RT(e, "TmCn: %s 로 바꿀 수 없는 내용입니다", ty);
    if (!strncmp(ty, "matrix[", 7)) {
        int r = 0, c = 0; sscanf(ty + 7, "%d, %d", &r, &c); Value m = v_mat(r, c); List *L = v.u.l; int bad = 0;
        if (r == 1 && L->n == c && (c == 0 || L->items[0].k == V_NUM)) { for (int j = 0; j < c; j++) { if (L->items[j].k != V_NUM) bad = 1; else m.u.m->d[j] = L->items[j].u.n; } }
        else if (L->n == r) { for (int i = 0; i < r && !bad; i++) { Value row = L->items[i]; if (row.k != V_LIST || row.u.l->n != c) { bad = 1; break; } for (int j = 0; j < c; j++) { if (row.u.l->items[j].k != V_NUM) bad = 1; else m.u.m->d[i * c + j] = row.u.l->items[j].u.n; } } }
        else bad = 1;
        v_free(&v); if (bad) { v_free(&m); RT(e, "TmCn: 내용이 %s 모양이 아닙니다", ty); } return m;
    }
    v.u.l->comp = !strcmp(ty, "compound"); return v;
}
void jdh_jaw_wait(double ms) { if (!(ms >= 0)) ms = 0; rt_sleep_ms(ms); }   /* 차례를 놓고 기다림 (jaw.wait 와 같음 · 집 변수는 놓을 때 · 받을 때 맞춤) */
void *jdh_jaw_var(const char *name, int kind, int rows, int cols) {   /* kind: 1 int · 2 float · 3 bit · 4 matrix */
    static const char *KN[] = {"", "int", "float", "bit", "matrix"};
    int ty, r, c; void *p;
    if (!HOUSE) jb_fail("", 0, "jawVar(\"%s\"): 변수 집이 없습니다 — JB 에서 jaw.setVarHouse(공유 버퍼); 를 먼저 씁니다", name ? name : "");
    if (!name || !house_find(name, &ty, &r, &c, &p)) jb_fail("", 0, "jawVar(\"%s\"): 집에 그 변수가 없습니다 — JB 의 var house … call %s 이 먼저 실행되어야 합니다", name ? name : "", name ? name : "");
    int want = ty == TY_INT ? 1 : ty == TY_FLOAT ? 2 : ty == TY_BIT ? 3 : 4;
    if (kind && kind != want) jb_fail("", 0, "jawVar(\"%s\"): 집의 '%s' 은(는) %s 입니다 (%s 로 가져오려 함)", name, name, ty == TY_MATRIX ? "matrix" : KN[want], kind >= 1 && kind <= 4 ? KN[kind] : "?");
    if (want == 4 && (rows || cols) && (rows != r || cols != c)) jb_fail("", 0, "jawVar(\"%s\"): 집의 '%s' 은(는) matrix[%d, %d] 입니다 (matrix[%d, %d] 로 가져오려 함)", name, name, r, c, rows, cols);
    return p;
}
void *jdh_jaw_house(int bytes, int *n) {   /* 집이 없으면 만듦 (파이썬 · C 가 시작 파일일 때) · 있으면 그것 */
    if (!HOUSE) {
        if (!(bytes >= 1 && bytes <= 1073741824)) jb_fail("", 0, "jawHouse 의 크기는 1 ~ 1073741824 바이트입니다 (받은 값: %d)", bytes);
        Value v = v_data_own(jb_calloc((size_t)bytes), (size_t)bytes); v.u.dt->shared = 1; HOUSE = v.u.dt;
    }
    if (n) *n = (int)HOUSE->n;
    return HOUSE->b;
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
void jdh__save(void);
void jdh__restore(void);
static void callRestore(void) { dc0.n = CSV.dcn; C.sync = CSV.sync; C.selfNow = CSV.self; EXT_CUR = CSV.cur; EXT_NODE = CSV.node; }
void jdh__save(void) { callSave(); }   /* (0.10.2) 파이썬 · JS 의 JawHelper 가 오류를 그 언어의 예외로 바꿀 때 */
void jdh__restore(void) { callRestore(); }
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
/* ---- JawHelper 의 jawCall — C · 파이썬이 엔진 명령을 바로 ("라이브러리.명령", JSON 인자) ----
 *   "DisPlayer.setObjPos" · 별칭 ("dis.setObjPos" — jawUse("DisPlayer", "dis") 로 정한 것)
 *   인자 형식 (JSON 글자에서): 따옴표 = string · true / false = bit · 점 · e 가 없는 숫자 = int · 있으면 float · 숫자 배열 = matrix[1, n] · 숫자 배열의 배열 = matrix[r, c] · 그 밖 = compound
 *   명령 + 인자 형식마다 한 번만 검사 (JB 코드 조각) 하고 다시 씀 — 값을 돌려주는 명령이면 그 값을 JSON 으로 */
typedef struct { const char *id, *al; } JUse;
static JUse *JUSES; static int NJUSE;
void jdh_jaw_use(const char *id, const char *alias) {
    if (!id || !alias || !*id || !*alias) return;
    for (int i = 0; i < NJUSE; i++) if (!strcmp(JUSES[i].al, alias)) { JUSES[i].id = jb_in(id); return; }
    JUSES = jb_realloc(JUSES, sizeof(JUse) * (NJUSE + 1)); JUSES[NJUSE].id = jb_in(id); JUSES[NJUSE].al = jb_in(alias); NJUSE++;
}
typedef struct { const char *key; Module *m; int val, na; } Snip;
static Snip *SNIPS; static int NSNIP;
static const char *jsSkip(const char *p) {   /* 값 하나 건너뜀 */
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p == '"') { p++; while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; } return *p ? p + 1 : p; }
    if (*p == '[' || *p == '{') { int d = 0; char q = 0; for (; *p; p++) { if (q) { if (*p == '\\' && p[1]) p++; else if (*p == '"') q = 0; continue; } if (*p == '"') q = 1; else if (*p == '[' || *p == '{') d++; else if (*p == ']' || *p == '}') { if (--d == 0) return p + 1; } } return p; }
    while (*p && *p != ',' && *p != ']') p++; return p;
}
static void jsType(const char *a, const char *e, char *o, size_t on) {   /* 값 하나의 JB 형식 */
    while (a < e && (*a == ' ' || *a == '\t' || *a == '\n' || *a == '\r')) a++;
    if (*a == '"') { snprintf(o, on, "string"); return; }
    if (*a == 't' || *a == 'f') { snprintf(o, on, "bit"); return; }
    if (*a == '[') {   /* 숫자만 → 행렬 · 아니면 compound */
        int rows = 0, cols = -1, cur = 0, depth = 0, nested = 0, ok = 1, any = 0;
        for (const char *p = a; p < e && ok; p++) {
            if (*p == '[') { depth++; if (depth == 2) { nested = 1; cur = 0; any = 0; } if (depth > 2) ok = 0; }
            else if (*p == ']') { if (depth == 2) { cur += any; if (cols < 0) cols = cur; else if (cols != cur) ok = 0; rows++; } else if (depth == 1 && !nested) { cur += any; rows = 1; cols = cur; } depth--; }
            else if (*p == ',') { if ((depth == 2) || (depth == 1 && !nested)) { cur += any; any = 0; } }
            else if (*p == '-' || *p == '.' || (*p >= '0' && *p <= '9') || *p == 'e' || *p == 'E' || *p == '+') any = 1;
            else if (*p != ' ' && *p != '\t' && *p != '\n' && *p != '\r') ok = 0;
        }
        if (ok && rows > 0 && cols > 0) snprintf(o, on, "matrix[%d, %d]", rows, cols); else snprintf(o, on, "compound");
        return;
    }
    for (const char *p = a; p < e; p++) if (*p == '.' || *p == 'e' || *p == 'E') { snprintf(o, on, "float"); return; }
    snprintf(o, on, "int");
}
static Snip *snipOf(const char *cmd, const char *args) {
    const char *dot = strchr(cmd, '.');
    if (!dot || dot == cmd) jb_fail("", 0, "jawCall(\"%s\"): \"라이브러리.명령\" 꼴로 적습니다 (예: \"DisPlayer.setObjPos\")", cmd);
    char lib[128]; snprintf(lib, sizeof lib, "%.*s", (int)(dot - cmd), cmd);
    const char *id = lib; for (int i = 0; i < NJUSE; i++) if (!strcmp(JUSES[i].al, lib)) id = JUSES[i].id;
    char *tys = jb_strdup(""), *decl = jb_strdup(""), *call = jb_strdup(""); int na = 0;
    const char *p = args; while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p == '[') { p++;
        for (;;) { while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; if (!*p || *p == ']') break;
            const char *e = jsSkip(p); char ty[48]; jsType(p, e, ty, sizeof ty);
            char *t2 = jb_fmt("%s%s;", tys, ty); free(tys); tys = t2;
            t2 = jb_fmt("%svar %s call __a%d;\n", decl, ty, na); free(decl); decl = t2;
            t2 = jb_fmt("%s%s__a%d", call, na ? ", " : "", na); free(call); call = t2; na++;
            p = e; while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; if (*p == ',') p++; }
    }
    char *key = jb_fmt("%s|%s(%s)", id, dot + 1, tys); free(tys);
    for (int i = 0; i < NSNIP; i++) if (!strcmp(SNIPS[i].key, key)) { free(key); free(decl); free(call); return &SNIPS[i]; }
    Module *m = NULL; int val = 1;
    {   /* 값을 돌려주는 명령인지 먼저 (안 되면 문장으로) */
        char *src = jb_fmt("Use %s call __L;\n%srun{ var compound call __jr = [__L.%s(%s)]; }\n", id, decl, dot + 1, call);
#ifndef JB_WASM
        jmp_buf jb; jmp_buf *prev = JB_CATCH; JB_CATCH = &jb;
        if (!setjmp(jb)) m = jb_snippet(src);
        JB_CATCH = prev;
#endif
        free(src);
    }
    if (!m) { val = 0; char *src = jb_fmt("Use %s call __L;\n%srun{ __L.%s(%s); }\n", id, decl, dot + 1, call); m = jb_snippet(src); free(src); }
    free(decl); free(call);
    SNIPS = jb_realloc(SNIPS, sizeof(Snip) * (NSNIP + 1)); SNIPS[NSNIP] = (Snip){key, m, val, na}; return &SNIPS[NSNIP++];
}
static Value jsToTy(Value v, int ty) {   /* JSON 값 → 그 칸의 형식 (행렬은 리스트에서) */
    if (ty != TY_MATRIX || v.k != V_LIST) return v;
    List *L = v.u.l; int r = L->n, c = 1, nested = r && L->items[0].k == V_LIST;
    if (nested) c = L->items[0].u.l->n; else { c = r; r = 1; }
    Value m = v_mat(r, c);
    for (int i = 0; i < r; i++) for (int j = 0; j < c; j++) {
        Value x = nested ? (L->items[i].k == V_LIST && j < L->items[i].u.l->n ? L->items[i].u.l->items[j] : v_num(0)) : L->items[j];
        m.u.m->d[i * c + j] = x.k == V_NUM ? x.u.n : 0;
    }
    v_free(&v); return m;
}
char *rt_jaw_call(const char *cmd, const char *args) {   /* → JSON (값) 또는 NULL (문장) · 오류는 jb_fail */
    Snip *s = snipOf(cmd ? cmd : "", args && *args ? args : "[]");
    Env *env = env_new(NULL); rt_module_vars(s->m, env);
    if (s->na) {
        Value a; if (json_parse(args, &a) <= 0 || a.k != V_LIST) jb_fail("", 0, "jawCall(\"%s\"): 인자는 JSON 배열입니다 (받은 것: %.60s)", cmd, args);
        for (int i = 0; i < s->na && i < a.u.l->n; i++) {
            char nm[16]; snprintf(nm, sizeof nm, "__a%d", i); Slot *sl = env_get(env, jb_in(nm)); if (!sl) continue;
            Value x = jsToTy(v_copy(a.u.l->items[i]), sl->ty);
            if (sl->ty == TY_BIT && x.k == V_NUM) x.u.n = x.u.n != 0;
            v_free(&sl->v); sl->v = x;
        }
        v_free(&a);
    }
    Node *run = NULL; for (int i = 0; i < s->m->ast.n; i++) if (s->m->ast.v[i]->k == N_RUN) run = s->m->ast.v[i];
    Env *renv = env_new(env); renv->tk = NULL;
    const char *svExt = EXT_CUR; seq(&run->body, 0, renv); EXT_CUR = svExt;
    char *out = NULL;
    if (s->val) { Slot *r = env_get(renv, jb_in("__jr")); if (r && r->v.k == V_LIST && r->v.u.l->n) out = json_of(r->v.u.l->items[0]); }
    env_free(renv); env_free(env);
    return out;
}
int jdh_jaw_cmd(const char *cmd, const char *args, char *out, int n) {   /* C: 오류는 게임 오류 · 돌려준 값 (JSON) 을 out 에 · 길이 (없으면 0) */
    char *j = rt_jaw_call(cmd, args); int L = j ? (int)strlen(j) : 0;
    if (out && n > 0) { snprintf(out, (size_t)n, "%s", j ? j : ""); }
    free(j); return L;
}
#ifndef JB_WASM
char *jdh__jawcall_safe(const char *cmd, const char *args) {   /* 파이썬: 오류를 "e…" 로 */
    callSave(); jmp_buf jb; jmp_buf *prev = JB_CATCH; JB_CATCH = &jb;
    if (setjmp(jb)) { JB_CATCH = prev; callRestore(); return callErr(); }
    char *j = rt_jaw_call(cmd, args); JB_CATCH = prev;
    if (!j) return jb_strdup("n");
    char *r = jb_fmt("j%s", j); free(j); return r;
}
#endif

