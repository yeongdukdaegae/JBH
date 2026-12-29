/* check/c04_call.c — 도달 검사 · 라벨 · 명령 호출 검사 (call)
 * check.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
static int findReach(NodeList *l, LS *st, Node *target, LS *out) {
    LS st2 = *st; if (st2.n < 256) st2.v[st2.n++] = l;
    for (int i = 0; i < l->n; i++) {
        Node *x = l->v[i];
        if (x == target) { *out = st2; return 1; }
        if (x->k == N_LOOP) { if (findReach(&x->body, &st2, target, out)) return 1; }
        else if (x->k == N_RUN || x->k == N_FUNC) { LS z = {{0}, 0}; if (findReach(&x->body, &z, target, out)) return 1; }
        if (x->k == N_IF) { if (findReach(&x->then, &st2, target, out)) return 1; if (findReach(&x->els, &st2, target, out)) return 1; }
    }
    return 0;
}
static void allLines(NodeList *l) {
    for (int i = 0; i < l->n; i++) {
        Node *x = l->v[i];
        M->stmtLines = jb_realloc(M->stmtLines, sizeof(int) * (M->nstmt + 1)); M->stmtLines[M->nstmt++] = x->line;
        allLines(&x->body); allLines(&x->then); allLines(&x->els);
    }
}
static void walkLabels(NodeList *l) {
    for (int i = 0; i < l->n; i++) {
        Node *x = l->v[i];
        if (x->k == N_CALL && !strcmp(x->name, "label") && x->args.n == 1 && x->args.v[0]->k == N_STR && (!x->lib || (mod_use(M, x->lib) && !strcmp(mod_use(M, x->lib), "jawbreaker")))) {
            for (int q = 0; q < M->nlabels; q++) if (!strcmp(M->labels[q].name, x->args.v[0]->str))
                E(x, "label(\"%s\") 이(가) 두 번 있습니다 (%d번째 줄 · %d번째 줄) — 한 파일 안에서 라벨 이름은 하나씩", x->args.v[0]->str, M->labels[q].line, x->line);
            if (M->nlabels < 512) { M->labels[M->nlabels].name = x->args.v[0]->str; M->labels[M->nlabels].line = x->line; M->nlabels++; }
        }
        walkLabels(&x->body); walkLabels(&x->then); walkLabels(&x->els);
    }
}
static struct { const char *name; int line; } labelSeen[512]; static int nLabelSeen; static Module *labelSeenMod;

/* cloneObj 의 새 id 안의 %count%: count 라는 변수가 없으면 글자 그대로 두고 실행할 때 번호로 바꿈 */
static void countLit(Node *e, InfoMap **sc, int ns) {
    if (e->k == N_BIN && e->op == '+') { countLit(e->a, sc, ns); countLit(e->b, sc, ns); return; }
    if (e->k == N_ID && !strcmp(e->name, "count") && !look(e->name, sc, ns)) { e->k = N_STR; e->str = jb_strdup("%count%"); e->lit = 0; }
}
static int caCmd(const char *n) { return !strcmp(n, "setObjHue") || !strcmp(n, "setObjSat") || !strcmp(n, "setObjBright"); }
static void vidMode(Node *m) {   /* setVideoPlayer 의 마지막 값 */
    if (m->k == N_STR && strcmp(m->str, "hold") && strcmp(m->str, "off") && strcmp(m->str, "loop")) E(m, "끝났을 때는 \"hold\" (마지막 장면에서 멈춤) · \"off\" (사라짐) · \"loop\" (반복) 입니다 (받은 값: \"%s\")", m->str);
}
static void call(Node *c, InfoMap **sc, int ns, CS *cs, int ncs) {
    if (c->name && !strcmp(c->name, "setCoreShare") && c->lib && mod_use(M, c->lib) && !strcmp(mod_use(M, c->lib), "jawbreaker") && (runK >= 0 || curFn))   /* 변수 자리에서만 */
        E(c, "%s.setCoreShare 는 변수처럼 Use 와 run 사이 (파일 최상위) 에만 씁니다 — run{ } · 함수 안에서는 쓸 수 없습니다", c->lib);
    if (c->name && !strcmp(c->name, "setMaxCore") && c->lib && mod_use(M, c->lib) && !strcmp(mod_use(M, c->lib), "jawbreaker") && (runK >= 0 || curFn))   /* 변수 자리 (Use 와 run 사이) 에서만 */
        E(c, "%s.setMaxCore 는 변수처럼 Use 와 run 사이 (파일 최상위) 에만 씁니다 — run{ } · 함수 안에서는 쓸 수 없습니다", c->lib);
    const Spec *sp = NULL; int params[64]; int np = 0;
    int ismath = math_n(c->name) >= 0, isstrf; { const char *sg; int r; isstrf = strf_n(c->name, &sg, &r) >= 0; }
    Node *dd;
    int libJaw = !c->lib || (mod_use(M, c->lib) && !strcmp(mod_use(M, c->lib), "jawbreaker"));
    if (libJaw && c->name && (!strcmp(c->name, "revMatrix") || !strcmp(c->name, "determinant") || !strcmp(c->name, "eigenValues") || !strcmp(c->name, "eigenVector") || !strcmp(c->name, "isSymmetric") || !strcmp(c->name, "compEigenValues") || !strcmp(c->name, "compEigenVector")) && !(!c->lib && (M->isLib ? resolveFunc(M->name, c->name, &dd) : taskFunc(M, c->name, &dd))))
        E(c, "'%s' 은(는) 값을 돌려주는 함수라 식 안에서 씁니다 (예: %s)", c->name, !strcmp(c->name, "revMatrix") ? "var matrix[0, 0] call r = revMatrix(m);" : !strcmp(c->name, "determinant") ? "var float call d = determinant(m);" : !strcmp(c->name, "eigenValues") ? "var matrix[0, 0] call L = eigenValues(m);" : !strcmp(c->name, "eigenVector") ? "var matrix[0, 0] call V = eigenVector(m);" : !strcmp(c->name, "isSymmetric") ? "if [isSymmetric(m)]{ … }" : !strcmp(c->name, "compEigenValues") ? "var list call L = compEigenValues(m);" : "var list call v = compEigenVector(m, 1);");
    if (ismath && libJaw && !(!c->lib && (M->isLib ? resolveFunc(M->name, c->name, &dd) : taskFunc(M, c->name, &dd))))   /* 같은 이름의 사용자 함수가 있으면 그것 */
        E(c, "'%s' 은(는) 값을 돌려주는 함수라 식 안에서 씁니다 (예: var float call y = %s(%s);)", c->name, c->name, math_n(c->name) ? "30" : "");
    if (isstrf && libJaw && !(!c->lib && M->isLib && resolveFunc(M->name, c->name, &dd)))
        E(c, "'%s' 은(는) 값을 돌려주는 함수라 식 안에서 씁니다 (예: var int call n = strLen(\"abc\");)", c->name);
#define SETSPEC(t, mod) do { np = (t)->n; memcpy(params, (t)->p, sizeof(int) * np); c->target = (mod); } while (0)
    { Info *fv = c->lib ? NULL : look(c->name, sc, ns);
      if (fv && isFn(fv->ty)) { fnvArgs(c, &JB_SIGS[fv->ty - TY_FN], sc, ns); c->target = M_FNV; c->info = fv; return; }   /* f(3); */
      if (fv && fv->ty == TY_DYN) { dynArgs(c, fv, sc, ns); c->target = M_DYN; c->info = fv; return; }   /* dynFunc f(1, 2); — 매개변수 변수만 바꾸고 값은 버림 */
      fnFieldCall(c, sc, ns); }
    if (!c->lib) {
        Node *def = NULL; Module *f = M->isLib ? resolveFunc(M->name, c->name, &def) : taskFunc(M, c->name, &def);
        if (f) { np = def->nparams; for (int i = 0; i < np && i < 64; i++) params[i] = def->params[i].ty; c->target = M_USER; c->tmod = f; c->tdef = def; }
        else if ((sp = spec(BUILTINS, c->name))) SETSPEC(sp, M_JAW);
        else E(c, "함수 '%s' 을(를) 찾을 수 없습니다", c->name);
    } else {
        Info *li = listOf(c->lib, sc, ns); if (li && strcmp(c->name, "find")) capRO(c, li);   /* 값으로 붙잡은 리스트는 add · insert · remove · clear 못 함 */
        if (li) {
            if (!strcmp(c->name, "find")) E(c, "%s.find(값) 은(는) 번호를 돌려주는 값이라 식 안에서 씁니다 (예: var int call k = %s.find(3);)", c->lib, c->lib);
            const char *ps = !strcmp(c->name, "add") ? "v" : !strcmp(c->name, "insert") ? "iv" : !strcmp(c->name, "remove") ? "i" : !strcmp(c->name, "clear") ? "" : NULL;
            if (!ps) E(c, "리스트 명령어는 add, insert, remove, clear 입니다 (값: find, length) — 받은 이름: %s", c->name);
            if (c->args.n != (int)strlen(ps)) E(c, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", c->name, (int)strlen(ps), c->args.n);
            for (int i = 0; i < c->args.n; i++) {
                Node *a = c->args.v[i];
                if (ps[i] == 'v' && li->ty == TY_COMPOUND) compMark(a, sc, ns);
                int t = ex(a, sc, ns);
                if (ps[i] == 'v') itemOk(a, t, li->ty == TY_COMPOUND);
                else if (t == TY_ANY) a->chk = TY_INT;
                else if (t != TY_INT && t != TY_BIT && !(t == TY_FLOAT && a->anyInt)) E(a, "리스트 번호는 int 여야 합니다 (받은 형식: %s)", tyTxt(t, a));
            }
            c->target = M_LIST; c->lnode = lnode(c->lib, li, c->line);
            return;
        }
        if (c->tagCall || !mod_use(M, c->lib)) {   /* 오브젝트의 메서드: hero.iceTea(…) · <태그>.iceTea(…) */
            Node *d = NULL; Module *o = methodFn(c, &d); if (!o) methErr(c);
            np = d->nparams; for (int i = 0; i < np && i < 64; i++) params[i] = d->params[i].ty;
            c->target = M_METH; c->tmod = o; c->tdef = d;
            goto argCheck;
        }
        const char *al = mod_use(M, c->lib);
        if (jbExpBlocked(al, c->name)) E(c, "'%s%s%s' 은(는) 시범적 기능입니다 — 설정 「중요 설정」 에서 「시범적 기능」 을 켜고 저장 및 재시작하거나, 이 줄을 지우십시오", c->lib, ".", c->name);
        if (((!strcmp(al, DIS_ID) || !strcmp(al, OJE_ID)) && !strcmp(c->name, "BelongObj")) || (!strcmp(al, CAN_ID) && !strcmp(c->name, "BelongScene"))) {
            if (!strcmp(al, CAN_ID)) needDis(c, "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            if (!c->belongOk) E(c, "%s 은(는) .jb 파일의 run{ } 바로 안에 씁니다 (if · loop · 함수 안은 안 됨) — 그 파일 전체가 귀속됩니다", c->name);
            c->target = M_BELONG; return;
        }
        if (!strcmp(al, CAN_ID)) {
            needDis(c, "Canvas 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->canObj ? "obj." : "", c->name);
            sp = spec(CAN_FUNCS, key);
            if (!sp) {
                if (!strcmp(c->name, "setExistableScene")) E(c, "setExistableScene 은 %s.obj.setExistableScene(\"장면\", \"id\"); 로 씁니다", c->lib);
                char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib);
                E(c, "Canvas 에 '%s%s' 명령어가 없습니다 (사용 가능: %s · 값: ScreenClicked, MouseX, MouseY, Wheel, TouchCount, Touch1X, Touch1Y, Touch2X, Touch2Y, SceneName)", c->canObj ? "obj." : "", c->name, specList(CAN_FUNCS, pre, 0));
            }
            SETSPEC(sp, M_CAN);
        } else if (!strcmp(al, SND_ID)) {
            if (!mod_uses_lib(M, MAG_ID) || !usesDisp(M)) E(c, "soundMaster 는 Magellan(DisPlayer · obJector 하위)의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' (또는 obJector) 과 'Use Magellan call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->sub && !strcmp(c->sub, "spk") ? "spk." : "", c->name);
            sp = spec(SND_FUNCS, key);
            if (!sp) {
                if (!strcmp(c->name, "belongto") || !strcmp(c->name, "belongSpeakerto")) E(c, "스피커 귀속은 %s.spk.스피커id.belongto(\"오브젝트 id\"); 로 씁니다", c->lib);
                char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib);
                E(c, "soundMaster 에 '%s%s%s' 명령어가 없습니다 (사용 가능: %s)", c->sub ? c->sub : "", c->sub ? ".id." : "", c->name, specList(SND_FUNCS, pre, 2));
            }
            SETSPEC(sp, M_SND);
        } else if (!strcmp(al, CAM_ID)) {
            if (!mod_uses_lib(M, CAN_ID) || !usesDisp(M)) E(c, "SeongBin 은 Canvas(DisPlayer · obJector 하위)의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' (또는 obJector) 과 'Use Canvas call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->sub && !strcmp(c->sub, "cam") ? "cam." : "", c->name);
            sp = spec(CAM_FUNCS, key);
            if (!sp) {
                char k2[128]; snprintf(k2, sizeof k2, "cam.%s", c->name);
                if (!c->sub && spec(CAM_FUNCS, k2)) E(c, "%s 은(는) 카메라마다 씁니다 — %s.cam.카메라id.%s(…);", c->name, c->lib, c->name);
                char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib);
                E(c, "SeongBin 에 '%s%s%s' 명령어가 없습니다 (사용 가능: %s)", c->sub ? c->sub : "", c->sub ? ".id." : "", c->name, specList(CAM_FUNCS, pre, 3));
            }
            SETSPEC(sp, M_CAM);
        } else if (!strcmp(al, KEF_ID)) {
            if (!mod_uses_lib(M, WAK_ID) || !usesDisp(M)) E(c, "KefRame 은 wakppuBall (DisPlayer · obJector 하위) 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' (또는 obJector) 과 'Use wakppuBall call 별칭;' 도 필요합니다");
            const Spec *T = mod_uses_lib(M, OJE_ID) ? KEF_FUNCS3 : KEF_FUNCS2;
            sp = spec(T, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "KefRame 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %sevent(\"id\"))", c->name, specList(T, pre, 0), pre); }
            SETSPEC(sp, M_KEF);
        } else if (!strcmp(al, WAK_ID)) {
            needDis(c, "wakppuBall 은 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            const Spec *T = mod_uses_lib(M, OJE_ID) ? WAK_FUNCS3 : WAK_FUNCS2;
            sp = spec(T, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "wakppuBall 에 '%s' 명령어가 없습니다 (사용 가능: %s · 말랑함은 머티리얼 다섯째 칸으로: setMaterial(\"id\", 마찰, 밀도, 반발, [분할, 블렌딩, 강성, 감쇠]))", c->name, specList(T, pre, 0)); }
            SETSPEC(sp, M_WAK);
        } else if (!strcmp(al, SFK_ID)) {
            needDis(c, "SteamFunk 는 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            const Spec *T = mod_uses_lib(M, OJE_ID) ? SFK_FUNCS3 : SFK_FUNCS2;
            sp = spec(T, c->name); if (sp && !strcmp(c->name, "setWind") && c->args.n == 6) sp = T == SFK_FUNCS3 ? &RWIND3 : &RWIND2;
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "SteamFunk 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %sdensity(\"id\", 자리) · %stotal(\"id\"))", c->name, specList(T, pre, 0), pre, pre); }
            SETSPEC(sp, M_SFK);
        } else if (!strcmp(al, GLM_ID)) {
            sp = spec(GLM_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "GLManager 에 '%s' 명령어가 없습니다 (사용 가능: %s)", c->name, specList(GLM_FUNCS, pre, 0)); }
            P.gl = 1;   /* 어느 파일에서든 glm.setGL(); 이 있으면 프로젝트 전체 (창을 만들기 전에 정해야 해서 검사 때) */
            SETSPEC(sp, M_GLM);
        } else if (!strcmp(al, OPX_ID)) {
            if (!usesDisp(M)) E(c, "optix 는 obJector · DisPlayer 의 빛이라 이 파일에 'Use obJector call 별칭;' 이나 'Use DisPlayer call 별칭;' 도 필요합니다");
            sp = spec(OPX_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "optix 에 '%s' 명령어가 없습니다 (사용 가능: %s)", c->name, specList(OPX_FUNCS, pre, 0)); }
            if (!strcmp(c->name, "setEnvMap") && c->args.n == 0) sp = &OPX_ENV0;
            if (!strcmp(c->name, "setLight") && c->args.n == 5) sp = &OPX_SPOT;
            if (!strcmp(c->name, "setSpark") && c->args.n == 8) sp = &OPX_SPARK8;
            if ((!strcmp(c->name, "setBlendMode") || !strcmp(c->name, "setBlentMode")) && c->args.n == 1) sp = &OPX_BM1[0];
            if (!strcmp(c->name, "setSpark") && c->args.n != 6 && c->args.n != 8) E(c, "'setSpark' 은(는) 값 6개 ([x, y, z], \"#색\", 반지름, 세기, 켜지는 ms, 꺼지는 ms) 또는 8개 ([x, y, z] 뒤에 방향 [dx, dy, dz] 또는 \"모델 id\", 원뿔 각) 가 필요합니다 (받은 값: %d개)", c->args.n);
            if (!strcmp(c->name, "setLight") && c->args.n != 3 && c->args.n != 5) E(c, "'setLight' 은(는) 값 3개 (점광: [x, y, z], 세기, \"#색\") 또는 5개 (방향광: … , 방향 [dx, dy, dz] 또는 \"모델 id\", 원뿔 각) 가 필요합니다 (받은 값: %d개)", c->args.n);
            if (mod_uses_lib(M, DIS_ID)) { int k = mod_uses_lib(M, OJE_ID) ? 1 : 0;   /* 2D 의 자리는 [x, y] */
                if (!strcmp(c->name, "setLight")) sp = &OPX_L2[k][c->args.n == 5]; else if (!strcmp(c->name, "setSpark")) sp = &OPX_S2[k][c->args.n == 8]; }
            SETSPEC(sp, M_OPX);
        } else if (!strcmp(al, TRA_ID)) {
            if (!mod_uses_lib(M, OJE_ID) || !mod_uses_lib(M, BOX_ID)) E(c, "%s", TRA_NEED);   /* obJector → jook → Terra */
            sp = spec(TRA_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Terra 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %sheightAt(\"id\", [x, z]) · %sslopeAt(\"id\", [x, z]) · %sscatterCount(\"id\", \"종류\"))", c->name, specList(TRA_FUNCS, pre, 0), pre, pre, pre); }
            if (!strcmp(c->name, "setTerrain") && c->args.n == 5) sp = &TRA_SET5;
            if (!strcmp(c->name, "setTerrain") && c->args.n != 4 && c->args.n != 5) E(c, "'setTerrain' 은(는) 값 4개 (pos, [가로, 높이, 깊이], \"id\", \"그림\") 또는 5개 (… , 칸 크기 = 픽셀 하나가 덮는 세계 단위) 가 필요합니다 (받은 값: %d개)", c->args.n);
            if (!strcmp(c->name, "setCloud") && c->args.n == 0) sp = &TRA_CLOUD0;
            else if (!strcmp(c->name, "setCloud") && c->args.n != 4) E(c, "'setCloud' 은(는) 값 4개 (\"그림\", 높이, 움직이는 방향 (각도 또는 [x, z]), 빠르기) 또는 0개 (없앰) 가 필요합니다 (받은 값: %d개)", c->args.n);
            if (!strcmp(c->name, "setSun") || !strcmp(c->name, "setMoon")) { int mo = c->name[3] == 'M';   /* 값 4개 (그림까지) · 3개 · 0개 (없앰) */
                if (c->args.n == 3) sp = &TRA_SKY[mo * 2]; else if (c->args.n == 0) sp = &TRA_SKY[mo * 2 + 1];
                else if (c->args.n != 4) E(c, "'%s' 은(는) 값 3개 (각도, 반지름 각도, 빛 세기) · 4개 (… , \"그림\") 또는 0개 (없앰) 가 필요합니다 (받은 값: %d개)", c->name, c->args.n); }
            SETSPEC(sp, M_TRA);
        } else if (!strcmp(al, FLW_ID)) {
            if (!mod_uses_lib(M, OJE_ID) || !mod_uses_lib(M, BOX_ID)) E(c, "%s", FLW_NEED);   /* obJector → jook → Fluwery */
            sp = spec(FLW_FUNCS, c->name); if (sp && !strcmp(c->name, "setAutoSimplify") && c->args.n == 2) sp = &FLW_AUTO2;
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Fluwery 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %scount(\"id\") · %smode(\"id\"))", c->name, specList(FLW_FUNCS, pre, 0), pre, pre); }
            if (!strcmp(c->name, "setMode") && c->args.n == 2 && c->args.v[1] && c->args.v[1]->k == N_STR) {   /* 글자 그대로면 검사 때 */
                const char *m = c->args.v[1]->str; if (strcmp(m, "height") && strcmp(m, "particle") && strcmp(m, "visual")) E(c->args.v[1], "액체 방식은 \"height\" · \"particle\" · \"visual\" 중 하나입니다 (받은 값: \"%s\")", m);
            }
            SETSPEC(sp, M_FLW);
        } else if (!strcmp(al, YUN_ID)) {
            if (!mod_uses_lib(M, OJE_ID)) E(c, "YunMint 는 obJector 의 3D 카메라라 이 파일에 'Use obJector call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->sub && !strcmp(c->sub, "cam") ? "cam." : "", c->name);
            sp = spec(YUN_FUNCS, key);
            if (!sp) {
                char k2[128]; snprintf(k2, sizeof k2, "cam.%s", c->name);
                if (!c->sub && spec(YUN_FUNCS, k2)) E(c, "%s 은(는) 카메라마다 씁니다 — %s.cam.카메라id.%s(…);", c->name, c->lib, c->name);
                char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib);
                E(c, "YunMint 에 '%s%s%s' 명령어가 없습니다 (사용 가능: %s)", c->sub ? c->sub : "", c->sub ? ".id." : "", c->name, specList(YUN_FUNCS, pre, 3));
            }
            SETSPEC(sp, M_YUN);
        } else if (!strcmp(al, BOX_ID)) {
            if (!mod_uses_lib(M, OJE_ID)) E(c, "jook 은 obJector 의 3D 충돌이라 이 파일에 'Use obJector call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->canObj ? "obj." : "", c->name);
            sp = matSpec(c, spec(BOX_FUNCS, key));
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "jook 에 '%s%s' 명령어가 없습니다 (사용 가능: %s · 값: obj.id.Xvel · Yvel · Zvel · isCollided · collidedObj · collidedObjId · collidedPointX · Y · Z · IsTrigged · TriggedId)", c->canObj ? "obj." : "", c->name, specList(BOX_FUNCS, pre, 1)); }
            if (c->canObj && !c->objId) {
                if (!M->bound) E(c, "%s.obj.%s(…) 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.%s(…))", c->lib, c->name, c->lib, c->name);
                Node *s0 = node_new(N_STR, c->line, c->file); s0->str = jb_strdup("");
                nl_push(&c->args, NULL); memmove(&c->args.v[1], &c->args.v[0], sizeof(Node*) * (c->args.n - 1)); c->args.v[0] = s0;
                c->objId = 1;
            }
            SETSPEC(sp, M_BOX);
        } else if (!strcmp(al, MAG_ID)) {
            needDis(c, "Magellan 은 DisPlayer · obJector 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 또는 'Use obJector call 별칭;' 도 필요합니다");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->canObj ? "obj." : "", c->name);
            sp = spec(MAG_FUNCS, key);
            if (!sp) E(c, "Magellan 에 '%s%s' 명령어가 없습니다 (사용 가능: %s)", c->canObj ? "obj." : "", c->name, specList(MAG_FUNCS, "", 1));
            if (c->canObj && !c->objId) {
                if (!M->bound) E(c, "%s.obj.%s(…) 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.%s(…))", c->lib, c->name, c->lib, c->name);
                Node *s0 = node_new(N_STR, c->line, c->file); s0->str = jb_strdup("");
                nl_push(&c->args, NULL); memmove(&c->args.v[1], &c->args.v[0], sizeof(Node*) * (c->args.n - 1)); c->args.v[0] = s0;
                c->objId = 1;
            }
            SETSPEC(sp, M_MAG);
        } else if (!strcmp(al, PJ_ID)) {
            sp = spec(PJ_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "PageJaw 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %sisClicked(\"id\"))", c->name, specList(PJ_FUNCS, pre, 0), pre); }
            SETSPEC(sp, M_JAW); c->page = 1;
        } else if (!strcmp(al, STORE_ID)) {
            sp = spec(STORE_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Store 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %shas(\"모음\", \"키\") · %scount(\"모음\") · %slength(\"모음\"))", c->name, specList(STORE_FUNCS, pre, 0), pre, pre, pre); }
            SETSPEC(sp, M_JAW); c->store = 1;
        } else if (!strcmp(al, NN_ID)) {
            sp = spec(NN_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Neuron 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %s)", c->name, specList(NN_FUNCS, pre, 0), NN_VAL_LIST); }
            SETSPEC(sp, M_JAW); c->nn = 1;
        } else if (!strcmp(al, NUP_ID)) {
            sp = spec(NUP_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "NeuronPlus 에 '%s' 명령어가 없습니다%s (사용 가능: %s · 값: %s)", c->name, spec(NN_FUNCS, c->name) ? " — 이 명령은 Neuron 에 있습니다 (Use Neuron call nn;)" : "", specList(NUP_FUNCS, pre, 0), NUP_VAL_LIST); }
            SETSPEC(sp, M_JAW); c->nup = 1;
        } else if (!strcmp(al, NPP_ID)) {
            sp = spec(NPP_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "NeuronPP 에 '%s' 명령어가 없습니다%s (사용 가능: %s · 값: %s)", c->name, spec(NUP_FUNCS, c->name) ? " — 이 명령은 NeuronPlus 에 있습니다 (Use NeuronPlus call nup;)" : "", specList(NPP_FUNCS, pre, 0), NPP_VAL_LIST); }
            SETSPEC(sp, M_JAW); c->npp = 1;
        } else if (!strcmp(al, ADV_ID)) {
            sp = spec(ADV_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "advMath 에 '%s' 명령어가 없습니다%s (사용 가능: %s · 값: %s)", c->name, spec(GPH_FUNCS, c->name) ? " — 그래프 시각화는 Graphite 로 옮겼습니다: 파일 위쪽에 Use Graphite call gph; 를 쓰고 gph.… 로" : "", specList(ADV_FUNCS, pre, 0), ADV_VAL_LIST); }
            SETSPEC(sp, M_JAW); c->avm = 1;
        } else if (!strcmp(al, GPH_ID)) {
            sp = spec(GPH_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Graphite 에 '%s' 명령어가 없습니다%s (사용 가능: %s · 값: %s)", c->name, spec(ADV_FUNCS, c->name) ? " — 이 명령은 advMath 에 있습니다 (avM.…)" : "", specList(GPH_FUNCS, pre, 0), GPH_VAL_LIST); }
            if (!mod_uses_lib(M, ADV_ID)) E(c, "Graphite 는 advMath 의 하위 기능입니다 — 같은 파일 위쪽에 Use advMath call avM; 도 쓰십시오 (평면은 avM.setCompCoord(\"p\"); 로 만듦)");
            SETSPEC(sp, M_JAW); c->avm = 1;
        } else if (!strcmp(al, LM_ID)) {
            sp = spec(LM_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Locmitt 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %s)", c->name, specList(LM_FUNCS, pre, 0), LM_VAL_LIST); }
            SETSPEC(sp, M_JAW); c->lm = 1;
        } else if (!strcmp(al, ZER_ID)) {
            sp = spec(ZER_FUNCS, c->name);
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "Zerver 에 '%s' 명령어가 없습니다 (사용 가능: %s · 값: %speerOn(\"이름\") · %speerMsgs(\"이름\"))", c->name, specList(ZER_FUNCS, pre, 0), pre, pre); }
            SETSPEC(sp, M_JAW);
            zerH = !strcmp(c->name, "handle");
        } else if (!strcmp(al, "jawbreaker")) {
            if (spec(ZER_FUNCS, c->name)) E(c, "'%s' 은(는) Zerver 로 옮겼습니다 — 파일 위쪽에 'Use Zerver call zer;' 을 쓰고 zer.%s(…) 로 쓰십시오", c->name, c->name);
            sp = spec(BUILTINS, c->name);
            if (!sp) E(c, "jawbreaker 라이브러리에 '%s' 명령어가 없습니다 (사용 가능: %s)", c->name, specList(BUILTINS, "", 0));
            SETSPEC(sp, M_JAW);
            if ((!strcmp(c->name, "breakRun") || !strcmp(c->name, "freezeRun") || !strcmp(c->name, "reviveRun")) && c->args.n == 1 && c->args.v[0] && c->args.v[0]->k == N_STR && c->args.v[0]->str) {   /* 글자로 쓴 id 는 검사 때 확인 */
                char id[160]; snprintf(id, sizeof id, "%s", c->args.v[0]->str); { char *d = strchr(id, '.'); if (d) { *d = 0; if (!usesDis(M)) E(c->args.v[0], "\"run.오브젝트\" 꼴은 오브젝트 코드의 run 을 고릅니다 — 이 파일에 Use DisPlayer (또는 obJector) 가 있어야 합니다"); } } int ok = 0;   /* "run.오브젝트" 는 run 부분만 */
                for (int i = 0; i < P.ntasks && !ok; i++) { Module *tm = P.tasks[i]; for (int j = 0; j < tm->ast.n && !ok; j++) if (tm->ast.v[j]->k == N_RUN && !strcmp(rt_run_id(tm->ast.v[j], tm), id)) ok = 1; }
                if (!ok) E(c->args.v[0], "\"%s\" 라는 id 의 run 이 없습니다 — run call 이름 { } 으로 이름을 붙이거나 jaw.runId() 로 자동 id 를 보십시오", id);
            }
        } else if (!strcmp(al, OJE_ID)) {   /* obJector: 3D 명령 + DisPlayer 와 같은 이름의 명령 (2D 는 UI) */
            static const Spec OJE_ROT = {"rotateObj",3,{S_,A_,I_}};   /* 3D 모델: [x, y, z] 축마다 (rotateModel 과 같은 뜻) · UI (2D) 는 각도 — 실행 때 오브젝트로 가름 */
            static const Spec OJE_ROT4 = {"rotateObj",4,{S_,S_,F_,I_}};   /* oje.rotateObj("id", "축", 각도, 이징) for ms; — 3D 모델 · 축 하나 · 이징 0 ~ 6 (moveEase 와 같음 · 0 = 없음) */
            static const Spec OJE_GLOW = {"setLight",3,{S_,F_,C_}};   /* oje.setLight("id", 세기, 색) = 자체 발광 (2 인자는 빛 방향) */
            static const Spec OJE_BL2 = {"setBoneLook",2,{S_,S_}};   /* 겨누기 그만 */
            sp = spec(OJE_FUNCS, c->name); if (sp && !strcmp(c->name, "setBoneLook") && c->args.n == 2) sp = &OJE_BL2; if (sp && !strcmp(c->name, "setLight") && c->args.n == 3) sp = &OJE_GLOW; if (!sp && !strcmp(c->name, "rotateObj")) sp = c->args.n == 4 ? &OJE_ROT4 : &OJE_ROT; if (!sp) sp = spec(DIS_FUNCS, c->name);
            if (sp && !strcmp(c->name, "setTilemap")) sp = NULL;
            if (sp && !strcmp(c->name, "setPoint") && c->args.n == 2 && c->args.v[0] && c->args.v[0]->k == N_MAT) { Node *t = c->args.v[0]; c->args.v[0] = c->args.v[1]; c->args.v[1] = t; }   /* (KefRame) oje.setPoint([x, y, z], "id") 순서도 됨 */
            if (!sp) E(c, "obJector 에 '%s' 명령어가 없습니다 (3D: %s · 그 밖에 DisPlayer 와 같은 명령)", c->name, specList(OJE_FUNCS, "", 0));
            SETSPEC(sp, M_DIS); c->oje = 1;
        } else if (!strcmp(al, DIS_ID)) {
            static const Spec DIS_PT = {"setPoint",2,{S_,M12}};   /* (KefRame) dis.setPoint([x, y], "id") = 보이지 않는 2D 포인트 (("id", [x, y]) 도 됨) */
            sp = spec(DIS_FUNCS, c->name);
            if (!sp && !strcmp(c->name, "setPoint")) { sp = &DIS_PT; if (c->args.n == 2 && c->args.v[0] && c->args.v[0]->k == N_MAT) { Node *t = c->args.v[0]; c->args.v[0] = c->args.v[1]; c->args.v[1] = t; } }
            if (!sp && (!strcmp(c->name, "setPIPScene") || !strcmp(c->name, "offPIPScene"))) E(c, "%s 은(는) Canvas 로 옮겼습니다 — can.%s(…) 로 쓰십시오 (Use Canvas call can;)", c->name, c->name);
            if (!sp) E(c, "DisPlayer 에 '%s' 명령어가 없습니다 (사용 가능: %s)", c->name, specList(DIS_FUNCS, "", 0));
            SETSPEC(sp, M_DIS);
        } else if (!strcmp(al, COL_ID)) {
            /* obJector 와 같은 파일도 됨 — 3D 장면 위의 2D 층 (dis. 오브젝트끼리) */
            needDis(c, "colliders 는 DisPlayer 의 하위 라이브러리라 이 파일에 'Use DisPlayer call 별칭;' 도 필요합니다");
            if (!strcmp(c->name, "setColliderof")) E(c, "setColliderof 는 setLink 로 바뀌었습니다 — dis.setLink(\"id1\", \"id2\"); (둘이 묶여 같이 움직임)");
            char key[128]; snprintf(key, sizeof key, "%s%s", c->canObj ? "obj." : "", c->name);
            sp = matSpec(c, spec(COL_FUNCS, key));
            if (!sp) { char pre[64]; snprintf(pre, sizeof pre, "%s.", c->lib); E(c, "colliders 에 '%s%s' 명령어가 없습니다 (사용 가능: %s)", c->canObj ? "obj." : "", c->name, specList(COL_FUNCS, pre, 1)); }
            if (c->canObj && !c->objId) {
                if (!M->bound) E(c, "%s.obj.%s(…) 처럼 id 없이 쓰려면 이 파일이 dis.BelongObj 로 오브젝트에 귀속되어 있어야 합니다 (아니면 %s.obj.id.%s(…))", c->lib, c->name, c->lib, c->name);
                Node *s0 = node_new(N_STR, c->line, c->file); s0->str = jb_strdup("");
                nl_push(&c->args, NULL); memmove(&c->args.v[1], &c->args.v[0], sizeof(Node*) * (c->args.n - 1)); c->args.v[0] = s0;
                c->objId = 1;
            }
            SETSPEC(sp, M_COL);
        } else if (ext_find(al)) {
            const JdhLib *xl = ext_find(al); const JdhCmd *xc = NULL;
            for (int q = 0; q < xl->ncmds; q++) if (!strcmp(xl->cmds[q].name, c->name)) xc = &xl->cmds[q];
            if (!xc && !strncmp(xl->id, "js:", 3)) E(c, "%s 에 맨 위 단계의 function %s(...) 이(가) 없습니다 (이름이 _ 로 시작하면 부를 수 없음)", xl->id + 3, c->name);
            if (!xc && !strncmp(xl->id, "py:", 3)) E(c, "%s 에 맨 위 단계의 def %s(...) 이(가) 없습니다 (이름이 _ 로 시작하면 부를 수 없음)", xl->id + 3, c->name);
            if (!xc) E(c, "라이브러리 '%s' 에 '%s' 명령어가 없습니다", xl->id, c->name);
            if ((!strcmp(xl->id, "python") || !strcmp(xl->id, "js")) && (!strcmp(c->name, "exec") || !strcmp(c->name, "eval")) && proj_file("jdh.lock"))
                E(c, "잠긴 프로젝트 (jdh.lock) 에서는 '%s' 을(를) 쓸 수 없습니다 — 글자로 만든 코드는 검수할 수 없습니다. 코드를 .%s 파일로 옮기고 Use %s \"파일\" 로 부르십시오", c->name, !strcmp(xl->id, "js") ? "js" : "py", xl->id);
            np = xc->np; for (int i = 0; i < np; i++) params[i] = ext_ty(xc->p[i].t);
            if (xc->py) {   /* 기본값이 있는 매개변수 · *args — 받은 개수만큼 (넘는 것은 아무 값) */
                int n = c->args.n;
                if (n < xc->npmin || (!xc->varg && n > np)) {
                    if (xc->varg) E(c, "'%s' 은(는) 값 %d개 이상이 필요합니다 (받은 값: %d개)", c->name, xc->npmin, n);
                    if (xc->npmin != np) E(c, "'%s' 은(는) 값 %d ~ %d개가 필요합니다 (받은 값: %d개)", c->name, xc->npmin, np, n);
                }
                else { if (n > 64) E(c, "'%s' 에 값이 너무 많습니다 (64개까지)", c->name); for (int i = np; i < n; i++) params[i] = TY_ANY; np = n; }
            }
            c->target = M_EXT; c->ext = xc; c->extLib = xl->id;
        } else {
            Node *def = NULL; Module *f = resolveFunc(al, c->name, &def);
            if (!f) E(c, "라이브러리 '%s' (부모 포함) 에 함수 '%s' 이(가) 없습니다", al, c->name);
            np = def->nparams; for (int i = 0; i < np && i < 64; i++) params[i] = def->params[i].ty;
            c->target = M_USER; c->tmod = f; c->tdef = def;
        }
    }
argCheck:;
    int T_ = c->target;
#define IS(mod, nm) (T_ == (mod) && !strcmp(c->name, nm))
    if (IS(M_JAW, "setVarHouse") && c->args.n == 1) { int t = ex(c->args.v[0], sc, ns); if (t != TY_ANY && t != TY_DATA) E(c->args.v[0], "setVarHouse 에는 공유 버퍼 (var data call 이름 = jaw.share(바이트 수);) 를 넣습니다 — 받은 형식: %s", tyTxt(t, c->args.v[0])); }
    if (IS(M_JAW, "transmittToOther") && c->args.n == 3) {   /* (0.10.2) jaw.transmittToOther("id", 값, 형식); — 내용 = 변수 · 식 (그 형식이어야 함) */
        int d[2] = {0, 0}; int w = tyLitTy(c->args.v[2], d, "transmittToOther"); Node *v = c->args.v[1]; int t = ex(v, sc, ns);
        if (w == TY_MATRIX) { if (t != TY_ANY && (t != TY_MATRIX || (v->hasDims && (v->dims[0] != d[0] || v->dims[1] != d[1])))) E(v, "transmittToOther: 내용은 %s 이어야 합니다 (받은 형식: %s)", c->args.v[2]->str, tyTxt(t, v)); }
        else if (!fit(v, t, w)) E(v, "transmittToOther: 내용은 %s 이어야 합니다 (받은 형식: %s)", c->args.v[2]->str, tyTxt(t, v));
        np = 3; params[0] = TY_STRING; params[1] = TY_ANY; params[2] = TY_ANY;
    }
    if (IS(M_JAW, "belongToClass") && !c->belongOk) E(c, "jaw.belongToClass(\"id\"); 는 .jb 파일의 run{ } 바로 안에 씁니다 (if · loop · 함수 안은 안 됨) — 그 run 이 클래스의 부품이 됩니다");
    if (IS(M_JAW, "hookClass")) {   /* jaw.hookClass("클래스") to ("오브젝트"); */
        if (!c->toExpr) E(c, "hookClass 는 jaw.hookClass(\"클래스 id\") to (\"오브젝트 id\"); 로 씁니다");
        if (c->forExpr) E(c->forExpr, "hookClass 뒤에는 for 를 쓸 수 없습니다");
        int kt = ex(c->toExpr, sc, ns);
        if (!fit(c->toExpr, kt, TY_STRING)) E(c->toExpr, "hookClass 의 to 에는 오브젝트 id (문자열) 를 넣습니다 (예: to (\"enemy\")) — 받은 형식: %s", tyTxt(kt, c->toExpr));
    }
    if (IS(M_JAW, "extends") && !c->extOk) E(c, "jaw.extends(\"부모.jb\"); 는 .jb 파일의 run{ } 맨 위 (첫 줄) 에 파일마다 한 번 씁니다");
    if (IS(M_JAW, "__leave")) {   /* returnVal; — 값 없는 함수를 중간에 끝냄 */
        if (!curFn) E(c, "returnVal(); 은 함수(func 이름(...) { }) 안에서 그 함수를 끝낼 때 씁니다 — run{ } 하나를 끝내려면 jaw.terminateThis();");
        if (curFn->retTy) E(c, "값을 돌려주는 함수는 returnVal(값); 으로 끝냅니다");
        return;
    }
    if (IS(M_JAW, "return") && c->args.n == 1) {
        if (!curFn) E(c, "returnVal(값) 은 값을 돌려주는 함수(func 형식 이름(...) { }) 안에서만 씁니다");
        if (!curFn->retTy && !*curFn->name) E(c, "이 익명 함수는 값을 돌려주지 않습니다 — func(…) 형식 { } 처럼 ) 뒤에 돌려줄 형식을 쓰세요");
        if (!curFn->retTy) E(c, "함수 '%s' 은(는) 값을 돌려주지 않습니다 — 'func 형식 %s(...)' 처럼 돌려줄 형식을 쓰세요", curFn->name, curFn->name);
        Node *a = c->args.v[0];
        if (isL(curFn->retTy) && a->k == N_MAT) { a->asList = 1; a->comp = curFn->retTy == TY_COMPOUND; }
        int t = ex(a, sc, ns);
        char who[128]; if (*curFn->name) snprintf(who, sizeof who, "함수 '%s'", curFn->name); else snprintf(who, sizeof who, "익명 함수");
        if (curFn->retTy == TY_MATRIX) { char w[160]; snprintf(w, sizeof w, "%s 이(가) 돌려줄 값", who); needMat(a, t, curFn->retDims, w); }
        else if (!fit(a, t, curFn->retTy)) E(a, "%s 값을 돌려줄 수 없습니다 (%s 은(는) %s 를 돌려줌)", tyTxt(t, a), who, ty_name(curFn->retTy));
        c->ret = 1; c->retTy = curFn->retTy; c->retDims[0] = curFn->retDims[0]; c->retDims[1] = curFn->retDims[1]; return;
    }
    if (IS(M_SND, "break") && c->args.n == 2) { np = 2; params[0] = TY_STRING; params[1] = TY_BIT; }
    if (IS(M_SND, "break") && c->args.n > 2) E(c, "sou.break 는 (\"스피커\") 또는 (\"스피커\", 페이드 무시 bit) 입니다 (받은 값: %d개)", c->args.n);
    if (IS(M_DIS, "setPolyPanel") && c->args.n == 5) { np = 5; params[0] = params[1] = params[2] = TY_MAT12; params[3] = TY_STRING; params[4] = TY_COLOR; }
    if (IS(M_DIS, "setPolyPanel") && c->args.n != 5 && c->args.n != 6) E(c, "setPolyPanel 은 꼭짓점 3개 또는 4개 ([x, y]) 다음에 \"id\" · 색을 씁니다 (예: oje.setPolyPanel([0, 0], [2, 0], [1, 2], \"tri\", \"#ffffff\");)");
    if (IS(M_DIS, "setObjPlg") && c->args.n == 5) { np = 5; params[0] = params[1] = params[2] = TY_MAT12; params[3] = TY_STRING; params[4] = TY_COLOR; }
    if (IS(M_DIS, "setObjPlg") && c->args.n != 5 && c->args.n != 6) E(c, "setObjPlg 는 꼭짓점 3개 또는 4개 다음에 \"id\" · 색을 씁니다 (예: dis.setObjPlg([0, 0], [100, 0], [50, 80], \"tri\", \"#ffffff\");)");
    if (IS(M_JAW, "label") && c->args.n == 1) {
        Node *a = c->args.v[0];
        if (a->k != N_STR) E(a, "label 이름은 따옴표 안의 문자열 상수여야 합니다 (예: label(\"메뉴\");)");
        for (const char *p = a->str; *p; p++) if (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' || *p == '"' || *p == '\f' || *p == '\v') E(a, "label 이름은 빈칸 없이 한 단어로 씁니다 (받은 값: \"%s\")", a->str);
        if (!*a->str) E(a, "label 이름은 빈칸 없이 한 단어로 씁니다 (받은 값: \"%s\")", a->str);
        if (labelSeenMod != M) { labelSeenMod = M; nLabelSeen = 0; }
        for (int q = 0; q < nLabelSeen; q++) if (!strcmp(labelSeen[q].name, a->str) && labelSeen[q].line != c->line)
            E(a, "label(\"%s\") 이(가) 두 번 있습니다 (%d번째 줄 · %d번째 줄) — 한 파일 안에서 라벨 이름은 하나씩", a->str, labelSeen[q].line, c->line);
        if (nLabelSeen < 512) { labelSeen[nLabelSeen].name = a->str; labelSeen[nLabelSeen].line = c->line; nLabelSeen++; }
    }
    if (IS(M_JAW, "goTo") && c->args.n == 1 && c->args.v[0]->k == N_STR) {
        if (!M->labelsBuilt) { M->labelsBuilt = 1; walkLabels(&M->ast); }
        Node *a = c->args.v[0]; int ln = -1;
        for (int q = 0; q < M->nlabels; q++) if (!strcmp(M->labels[q].name, a->str)) ln = M->labels[q].line;
        if (ln < 0) E(a, "goTo(\"%s\"): 이 파일에 label(\"%s\"); 이(가) 없습니다", a->str, a->str);
        c->gotoLabel = a->str;
        Node *nn = node_new(N_NUM, a->line, a->file); nn->num = ln; snprintf(nn->raw, sizeof nn->raw, "%d", ln);
        c->args.v[0] = nn;
    }
    if (IS(M_DIS, "setText") && c->oje && c->args.n == 6) { int t0 = ex(c->args.v[0], sc, ns); Node *a0 = c->args.v[0]; if (t0 == TY_MATRIX && a0->hasDims && a0->dims[0] == 1 && a0->dims[1] == 3) { params[0] = M13; params[4] = F_; } }   /* oje.setText([x, y, z], 글자, id, 크기, 두께, 색) = 3D 돌출 글자 */
    if (T_ == M_DIS && c->oje && !strcmp(c->name, "setVideoPlayer") && (c->args.n == 5 || c->args.n == 6) && ex(c->args.v[0], sc, ns) == TY_STRING) {   /* oje.setVideoPlayer("면 id", "동영상", 시작, 끝, 볼륨(, 끝났을 때)) */
        np = 0; params[np++] = TY_STRING; params[np++] = TY_STRING; for (int i = 0; i < 3; i++) params[np++] = TY_INT; if (c->args.n == 6) { params[np++] = TY_STRING; vidMode(c->args.v[5]); }
    }
    else if ((T_ == M_CAN || T_ == M_DIS) && !strcmp(c->name, "setVideoPlayer") && c->args.n >= 6 && c->args.n <= 8) {   /* [x, y] (oje 는 [x, y, z] 도) 뒤에 [w, h] · 맨 뒤에 "hold" | "off" | "loop" 를 더할 수 있음 */
        int k = c->args.n == 8 || (c->args.n == 7 && ex(c->args.v[1], sc, ns) == TY_MATRIX); np = 0; params[np++] = TY_MAT12; if (k) params[np++] = TY_MAT12;
        if (c->oje) { Node *a0 = c->args.v[0]; int t0 = ex(a0, sc, ns), d2 = t0 == TY_MATRIX && a0->hasDims && a0->dims[0] == 1 && a0->dims[1] == 2; if (!d2) { params[0] = TY_MAT13; if (!k) E(c, "3D 동영상 판은 크기가 필요합니다 — %s.setVideoPlayer([x, y, z], [가로, 세로], \"id\", \"동영상\", 시작 ms, 끝 ms, 볼륨);", c->lib); } }
        params[np++] = TY_STRING; params[np++] = TY_STRING; for (int i = 0; i < 3; i++) params[np++] = TY_INT;
        if (c->args.n > np) { vidMode(c->args.v[np]); params[np++] = TY_STRING; }
    }
    if (T_ == M_DIS && caCmd(c->name) && c->args.n >= 2) {   /* ("id", 값(, "mul" | "set")) */
        Node *m = c->args.n == 3 ? c->args.v[2] : NULL; if (m) { np = 3; params[2] = TY_STRING; }
        if (m && m->k == N_STR && strcmp(m->str, "mul") && strcmp(m->str, "set")) E(m, "%s 의 방식은 \"mul\" (원래 색 기준) · \"set\" (그 값으로) 입니다 (받은 값: \"%s\")", c->name, m->str);
        Node *a = c->args.v[1]; int st = m && m->k == N_STR && !strcmp(m->str, "set");
        if (strcmp(c->name, "setObjHue") && a->k == N_NUM && (!m || m->k == N_STR) && (a->num < 0 || a->num > (st ? 1 : 4))) E(a, "%s는 \"%s\" 에서 0 ~ %d 입니다 (받은 값: %s)", !strcmp(c->name, "setObjSat") ? "채도" : "명도", st ? "set" : "mul", st ? 1 : 4, a->raw);
    }
    if (IS(M_DIS, "setTextNudge") && c->args.n == 2) { np = 2; params[0] = params[1] = TY_STRING; }   /* ("id", 종류) = 글자 전체 (예전 꼴) */
    if (T_ == M_KEF) {   /* KefRame: 값의 개수가 바뀌는 명령 */
        int o3 = mod_uses_lib(M, OJE_ID), MV = o3 ? TY_MAT13 : TY_MAT12; const char *xyz = o3 ? "[x, y, z]" : "[x, y]";
        if (IS(M_KEF, "outObjKef") && c->args.n == 3) { np = 3; params[0] = TY_LIST; params[1] = params[2] = TY_STRING; }   /* (["k1", …], "objid", "routeid") 도 됨 */
        if (IS(M_KEF, "setBone") && c->args.n == 2) { np = 2; params[0] = params[1] = TY_STRING; }   /* 강도를 빼면 1 (안 구부러짐) */
        if (IS(M_KEF, "stopAnim") && c->args.n == 2) { np = 2; params[0] = params[1] = TY_STRING; }
        if (IS(M_KEF, "moveasKef") && c->args.n == 5) { np = 5; params[0] = params[1] = TY_STRING; params[2] = TY_FLOAT; params[3] = TY_INT; params[4] = TY_STRING; }
        if (IS(M_KEF, "setPointMovement")) {
            Node *ta = c->args.n >= 3 ? c->args.v[2] : NULL; int ty = ta && ta->k == N_NUM ? (int)ta->num : 0;
            if (c->args.n == 7) { np = 7; params[0] = TY_STRING; params[1] = TY_LIST; params[2] = TY_INT; params[3] = TY_STRING; params[4] = TY_FLOAT; params[5] = TY_BIT; params[6] = TY_INT;
                if (ta && ta->k == N_NUM && ty != 2) E(ta, "setPointMovement 의 값 7개 꼴은 type 2 (회전: \"축\", 각도, 라디안 bit) 입니다 (받은 type: %d)", ty); }
            else if (c->args.n == 6) {
                if (ta && ta->k == N_NUM && ty == 2) E(ta, "type 2 (회전) 는 \"축\", 각도, 라디안 bit 를 씁니다 — %s.setPointMovement(\"파트\", [\"p1\", \"p2\"], 2, \"X\", 90, false, 이징);", c->lib);
                if (ta && ta->k == N_NUM && (ty < 1 || ty > 5)) E(ta, "setPointMovement 의 type 은 1 (위치) · 2 (회전) · 3 (크기) · 4 (피벗) · 5 (뼈의 자리) 입니다 (받은 값: %d)", ty); }
            else E(c, "setPointMovement 는 (\"파트\", [\"p1\", \"p2\"], type, 시작 %s, 끝 %s, 이징) 또는 type 2 회전 (\"파트\", [\"p1\", \"p2\"], 2, \"축\", 각도, 라디안 bit, 이징) 입니다 (받은 값: %d개)", xyz, xyz, c->args.n);
            (void)MV;
        }
        if (IS(M_KEF, "setPose") && (!c->asName || !c->asQ)) E(c, "setPose 는 포즈 id 를 as (\"id\") 로 정합니다 (예: %s.setPose(\"hero\", \"wave\", 400) as (\"handUp\");)", c->lib);
        if (IS(M_KEF, "setPose") && !*c->asName) EL(c->asLine, "포즈 id 가 비어 있습니다");
        if (IS(M_KEF, "setCurve") && c->args.n == 2 && c->args.v[1]->k == N_NUM && c->args.v[1]->num == 0) E(c->args.v[1], "setCurve 의 type 0 은 쓸 수 없습니다 (1 = 원 · 2 이상 = n차 곡선 · -1 = 유리곡선 · 소수 = 무리곡선)");
    }
    if (IS(M_BOX, "groupizeObj")) {   /* jook.groupizeObj("a", "b", …) as ("묶음") */
        if (c->args.n < 2) E(c, "groupizeObj 는 묶을 id 를 2개 이상 씁니다 (예: jook.groupizeObj(\"body\", \"wheel\") as (\"car\");)");
        if (c->args.n > 64) E(c, "groupizeObj 는 한 번에 64개까지 묶습니다 (더 많으면 하위 묶음을 만들어 묶습니다)");
        np = c->args.n; for (int i = 0; i < np; i++) params[i] = TY_STRING;
        if (!c->asName || !c->asQ) E(c, "groupizeObj 는 묶음 id 를 as (\"id\") 로 정합니다 (예: jook.groupizeObj(\"body\", \"wheel\") as (\"car\");)");
        if (!*c->asName) EL(c->asLine, "묶음 id 가 비어 있습니다");
    }
    for (int i = 0; i < c->args.n; i++) if (c->args.v[i]->argKey) {   /* 이름 붙은 값: gph.setFuncDisplayed 의 둘째 값 axisY= 만 */
        Node *a = c->args.v[i];
        if (c->avm && !strcmp(c->name, "setPath")) {
            if (i == 3 && c->args.n >= 5) continue;   /* 곡선 변수 t = … */
            if (i != 2 || strcmp(a->argKey, "z")) E(a, "setPath 의 이름 붙은 값은 셋째 자리의 z= 입니다 — gph.setPath(\"p\", \"C\", z = circle(0, 1), \"#ffe066\");");
            continue;
        }
        if (c->avm && !strcmp(c->name, "setDomainColor")) {
            if (i != 1) E(a, "setDomainColor 의 이름 붙은 값은 둘째 자리입니다 — gph.setDomainColor(\"p\", axisZ=f(z));");
            if (strcmp(a->argKey, "axisZ")) E(a, "setDomainColor 의 이름 붙은 값은 axisZ= 입니다 (z = 평면의 복소수 · 색 = f(z) · 받은 이름: %s)", a->argKey);
            continue;
        }
        if (!(c->avm && !strcmp(c->name, "setFuncDisplayed"))) E(a, "'%s=' 처럼 이름 붙은 값은 gph.setFuncDisplayed · gph.setDomainColor · avM.isContinuous 에서만 씁니다", a->argKey);
        if (i != 1) E(a, "setFuncDisplayed 의 이름 붙은 값은 둘째 자리입니다 — gph.setFuncDisplayed(\"p\", axisY=f(x, a, b));");
        if (strcmp(a->argKey, "axisY")) E(a, "setFuncDisplayed 의 이름 붙은 값은 axisY= 입니다 (세로축 = 식 · x 는 가로축 · 받은 이름: %s)", a->argKey);
    }
    if (c->avm && !strcmp(c->name, "setDomainColor")) {   /* gph.setDomainColor("p", axisZ=f(z), 칸 픽셀) — 칸 크기는 생략 가능 */
        if (c->args.n == 2) np = 2;
        else if (c->args.n != 3) E(c, "setDomainColor 는 값 2개 또는 3개입니다 — gph.setDomainColor(\"p\", axisZ=z * z - 1); · 셋째 = 칸 크기 1 ~ 16 픽셀 (생략 = 2 · 받은 값: %d개)", c->args.n);
        if (!c->args.v[1]->argKey) E(c->args.v[1], "setDomainColor 의 둘째 값은 axisZ= 식입니다 — gph.setDomainColor(\"p\", axisZ=f(z)); (z = 평면의 복소수)");
    }
    if (c->avm && !strcmp(c->name, "setPath")) {   /* gph.setPath("p", "id", z = 경로, 색) — 색은 생략 가능 */
        if (c->args.n >= 5 && c->args.v[3]->argKey) { np = c->args.n; if (np > 6) E(c, "곡선 setPath 는 (\"p\", \"id\", z = g(t), t = t0, t1, 색) 입니다 (받은 값: %d개)", np); }
        else if (c->args.n == 3) np = 3;
        else if (c->args.n != 4) E(c, "setPath 는 값 3개 또는 4개입니다 — gph.setPath(\"p\", \"C\", z = circle(0, 1), \"#ffe066\"); (색은 생략 가능 · 받은 값: %d개)", c->args.n);
        if (c->args.n >= 3 && (!c->args.v[2]->argKey || strcmp(c->args.v[2]->argKey, "z"))) E(c->args.v[2], "setPath 의 셋째 값은 z = 경로입니다 — z = circle(중심, 반지름) · z = arc(중심, 반지름, 시작각, 끝각) · z = [점, …] (직선은 [시작, 끝])");
    }
    if (c->avm && !strcmp(c->name, "setVector")) {   /* gph.setVector([x1, y1], [x2, y2], "id", "평면", 색) — 색은 생략 가능 */
        if (c->args.n == 4) np = 4;
        else if (c->args.n != 5) E(c, "setVector 는 값 4개 또는 5개입니다 — gph.setVector([x1, y1], [x2, y2], \"벡터 id\", \"평면 id\", \"#ffcc00\"); (색은 생략 가능 · 받은 값: %d개)", c->args.n);
        for (int i = 0; i < 2; i++) { Node *a = c->args.v[i];
            if (a->k == N_MAT && !a->asList && !(a->args.n == 2 || (a->hasDims && a->dims[0] * a->dims[1] == 2)))
                E(a, "setVector 의 %s 은(는) [x, y] (숫자 두 개) 또는 복소수입니다 (예: [1, 2] · 1 + 2i)", i ? "끝점" : "시작점"); }
    }
    if (T_ == M_DIS && (!strcmp(c->name, "setFanAngle") || !strcmp(c->name, "setFanPivot")) && c->args.n == 3) {   /* ("id", 각도, 이징 종류) for ms */
        np = 3; params[2] = TY_INT; Node *e = c->args.v[2];
        if (e->k == N_NUM && !(e->num >= 0 && e->num <= 6 && e->num == (int)e->num)) E(e, "%s 의 이징 종류는 0 ~ 6 입니다 (0 이징 없음 · 1 ease in-out · 2 ease in · 3 ease out · 4 sin in-out · 5 sin in · 6 sin out — 받은 값: %s)", c->name, e->raw);
    }
    if (T_ == M_DIS && !strcmp(c->name, "setGphCont") && c->args.n == 2) np = 2;
    if (T_ == M_DIS && !strcmp(c->name, "cloneObj")) { if (c->args.n < 1 || c->args.n > 2) E(c, "cloneObj 는 (\"원본\") 또는 (\"원본\", \"새 id\") 로 씁니다 (받은 값: %d개)", c->args.n); if (c->args.n == 1) np = 1; else countLit(c->args.v[1], sc, ns); }   /* 새 id 는 빼도 됨 (원본.1 …) · "이름.%count%" = 복제 번호 */
    if (T_ == M_DIS && c->oje && !strcmp(c->name, "setBoneIK")) { if (c->args.n == 2) np = 2; else { if (c->args.n == 4) { np = 4; params[3] = TY_INT; } Node *t = c->args.n > 2 ? c->args.v[2] : NULL; if (t && t->k == N_MAT) params[2] = TY_MAT13; else if (t && t->k == N_STR) params[2] = TY_STRING; else if (t && t->k == N_NUM) E(t, "setBoneIK 의 셋째 값은 자리 [x, y, z] 또는 따라갈 오브젝트의 \"id\" 입니다"); } }   /* 두 값 = 그만 · 넷째 = 뼈 수 */
    if (T_ == M_DIS && c->oje && !strcmp(c->name, "setIKBend") && c->args.n == 2) np = 2;
    if (T_ == M_DIS && c->oje && !strcmp(c->name, "setFootIK") && c->args.n == 1) np = 1;
    if (T_ == M_JAW && !strcmp(c->name, "padRumble") && c->args.n < 2) np = 1;   /* 번호를 안 적으면 첫째 패드 */
    if (T_ == M_JAW && !strcmp(c->name, "openExFile") && c->args.n == 1) np = 1;   /* 경로로 열 때 종류는 빼도 됨 */   /* 시작 칸은 빼도 됨 (= [1, 1]) */
    if (T_ == M_DIS && !c->oje && !strcmp(c->name, "setGraph")) {   /* 표: 값 4 · 5 (+칸 너비 비율) · 9 · 10 개 */
        int n = c->args.n;
        if (n == 4) np = 4;
        else if (n == 5) np = 5;
        else if (n == 9) { np = 9; params[4] = TY_FLOAT; params[5] = TY_MAT12; params[6] = params[7] = params[8] = TY_COLOR; }
        else if (n != 10) E(c, "setGraph 는 ([x, y], [가로, 세로], \"id\", [칸 x, 칸 y]) · + [칸 너비 비율] · + 선 굵기, [강조 x, y], #선, #칸, #강조 를 씁니다 (값 4 · 5 · 9 · 10개 · 받은 값: %d개)", n);
    }
    int isJwR = IS(M_JAW, "readJWST"); if (isJwR && c->args.n == 1) np = 1; if (IS(M_JAW, "genJWST") && c->args.n == 2) np = 2;   /* 들여 쓸 칸 수는 빼도 됨 */
    if (c->nup && c->args.n == np - 1 && (!strncmp(c->name, "mark", 4) || !strcmp(c->name, "addTexts"))) np--;
    if (c->npp && c->args.n == np - 1 && !strcmp(c->name, "addTexts")) np--;   /* 열은 .csv 에만 */   /* 끝의 "again" · markKind 의 낱말 · addTexts 의 열 (.csv 에만) 은 빼도 됨 */
    if (T_ == M_JAW && c->jw) np = c->args.n;   /* setJWST · addJWST: 글 안의 %변수% 가 뒤에 붙음 (parse.c) */
    if (c->args.n != np) E(c, "'%s' 은(는) 값 %d개가 필요합니다 (받은 값: %d개)", c->name, np, c->args.n);
    int isObjSet = (T_ == M_DIS || T_ == M_COL) && (!strcmp(c->name,"setObject")||!strcmp(c->name,"setObjScale")||!strcmp(c->name,"setObjPos")||!strcmp(c->name,"moveObj")||!strcmp(c->name,"moveEase")||
        !strcmp(c->name,"setText")||!strcmp(c->name,"setVelocity")||!strcmp(c->name,"setVelocityX")||!strcmp(c->name,"setVelocityY")||!strcmp(c->name,"setObjCyl")||!strcmp(c->name,"setObjFan")||!strcmp(c->name,"setObjPlg"));
    int zh = zerH; zerH = 0;   /* 안쪽 (익명 함수 몸통) 의 명령이 덮어쓰지 않게 */
    for (int i = 0; i < c->args.n; i++) {
        if (T_ == M_JAW && c->jw && i >= 2) {   /* %변수% */
            Node *a = c->args.v[i]; int t = ex(a, sc, ns);
            if (isRec(t) || isFn(t) || t == TY_DYN) E(a, "%s 은(는) JWST 에 담을 수 없습니다", tyTxt(t, a));
            continue;
        }
        if (isJwR && i == 1 && c->args.v[1]->k == N_STR) c->args.v[1]->tyOk = 1;
        Node *a = c->args.v[i]; int pt = params[i];
        objCtx = isObjSet;
        if (pt == TY_JSON && a->k == N_MAT) { a->asList = 1; a->comp = 1; }
        if (isL(pt) && a->k == N_MAT) { a->asList = 1; a->comp = pt == TY_COMPOUND; }
        if (pt == TY_ANY && T_ == M_EXT && a->k == N_MAT) { a->asList = 1; a->comp = 1; }   /* 파이썬의 아무 값: [ ] = 리스트 */
        if (zh && i == 1 && a->k == N_MAT) a->asList = 1;   /* zer.handle 의 키 [키, …] = 글자 리스트 */
        if (c->avm && !strcmp(c->name, "setPath") && c->args.n >= 5 && c->args.v[3]->argKey && i >= 2 && i <= 4) { if (i == 2) chkCurve(&c->args, 2, sc, ns, "setPath"); objCtx = 0; continue; }
        if (c->avm && !strcmp(c->name, "setPath") && c->args.n >= 5 && c->args.v[3]->argKey && i == 5) { int t5 = ex(a, sc, ns); colorCheck(a, t5, "'setPath' 의 6번째 값(색)"); objCtx = 0; continue; }
        if (c->avm && i == 2 && !strcmp(c->name, "setPath")) { chkPathNode(a, sc, ns, "z = circle(중심, 반지름[, -1]) · z = arc(중심, 반지름, 시작각, 끝각) · z = [점, …] (직선은 [시작, 끝])"); objCtx = 0; continue; }
        int t = (c->avm && i == 1 && !strcmp(c->name, "setFuncDisplayed")) ? exX(a, sc, ns) : (c->avm && i == 1 && !strcmp(c->name, "setDomainColor")) ? exZ(a, sc, ns) : ex(a, sc, ns);
        if (c->avm && i == 1 && !strcmp(c->name, "setDomainColor")) { if (t != TY_COMP && !isNumA(a, t, 0)) E(a, "setDomainColor 의 axisZ= 식은 z 로 계산하는 복소수 (또는 숫자) 식입니다 — 받은 형식: %s", tyTxt(t, a)); t = TY_FLOAT; }
        if (c->avm && i == 1 && !strcmp(c->name, "setFuncDisplayed") && t == TY_COMP) t = TY_FLOAT;   /* comp 식도 됨 (허수부가 남는 x 는 정의 안 됨) */
        objCtx = 0;
        if (zh && i == 2) {   /* zer.handle 의 처리 함수: func(compound) 또는 func(compound) string */
            FnSig *S = isFn(t) ? &JB_SIGS[t - TY_FN] : NULL;
            if (!S || S->np != 1 || S->pt[0] != TY_COMPOUND || (S->ret && S->ret != TY_STRING)) E(a, "zer.handle 의 3번째 값은 func(compound) 또는 func(compound) string 함수입니다 (받은 값: %s) — 받은 것 m 을 받고, 글자를 돌려주면 그것으로 답함", tyTxt(t, a));
            continue;
        }
        if (ty_has_fn(t) && (T_ != M_USER || pt == TY_DATA) && !(T_ == M_JAW && (!strcmp(c->name, "print") || !strcmp(c->name, "log")))) { char w0[160]; snprintf(w0, sizeof w0, "'%s'", c->name); noFn(a, t, w0); }
        char w[160]; snprintf(w, sizeof w, "'%s' 의 %d번째 값", c->name, i + 1);
        if (pt == TY_JSON) continue;
        if (c->oje && i < 2 && !strcmp(c->name, "setPanel")) {   /* [x, y] (XY 판 · Z 는 0) 또는 [x, y, z] (두 점이 마주 보는 꼭짓점인 직사각형) */
            if (t == TY_ANY) continue;
            if (t != TY_MATRIX || (a->hasDims && !(a->dims[0] == 1 && (a->dims[1] == 2 || a->dims[1] == 3)))) E(a, "setPanel 의 %d번째 값은 꼭짓점 [x, y, z] (또는 [x, y]) 입니다 (받은 값: %s)", i + 1, tyTxt(t, a));
            continue;
        }
        if (T_ == M_EXT && (pt == TY_LIST || pt == TY_MATRIX)) { ext_arg(c, i, a, t, &((const JdhCmd *)c->ext)->p[i]); continue; }
        if (pt == TY_MAT12) { int d[2] = {1, 2}; needMat(a, t, d, w); continue; }
        if (pt == TY_MAT13) { int d[2] = {1, 3}; needMat(a, t, d, w); continue; }
        if (pt == TY_MATRIX && c->tdef) { needMat(a, t, c->tdef->params[i].dims, w); continue; }
        if (c->tdef && (pt == TY_DATA || t == TY_DATA)) continue;   /* 함수의 data 매개변수 ↔ 무엇이든 */
        if (pt == TY_COLOR) { char w2[180]; snprintf(w2, sizeof w2, "%s(색)", w); colorCheck(a, t, w2); continue; }
        if (pt != TY_ANY && !fit(a, t, pt)) E(a, "'%s' 의 %d번째 값은 %s 형식이어야 합니다 (받은 형식: %s)", c->name, i + 1, ty_name(pt), tyTxt(t, a));
    }
    if (IS(M_JAW, "loadJson")) {
        Node *a = c->args.v[1];
        if (a->k != N_STR) E(a, "loadJson 의 두 번째 값은 compound 변수 이름을 \"따옴표\" 로 씁니다 (예: jaw.loadJson(\"save.json\", \"sav\");)");
        const char *nm = jb_in(a->str);
        Info *i = look(nm, sc, ns);
        if (!i) E(a, "변수 '%s' 이(가) 선언되지 않았습니다 (var compound call %s; 로 먼저 만드세요)", a->str, a->str);
        if (i->ty != TY_COMPOUND) E(a, "loadJson 은 compound 변수에만 넣을 수 있습니다 ('%s' 은(는) %s)", a->str, ty_name(i->ty));
        c->jinfo = i; c->jname = nm;
    }
    if (IS(M_JAW, "setInfinite")) {   /* jaw.setInfinite("n") — 그 int 변수는 선언부터 무한 자릿수 (0.11.1) */
        Node *a = c->args.v[0];
        if (a->k != N_STR) E(a, "setInfinite 의 값은 int 변수 이름을 \"따옴표\" 로 씁니다 (예: jaw.setInfinite(\"n\");)");
        Info *i = look(jb_in(a->str), sc, ns);
        if (!i) E(a, "변수 '%s' 이(가) 선언되지 않았습니다 (var int call %s; 를 먼저)", a->str, a->str);
        if (i->ty != TY_INT) E(a, "setInfinite 는 int 변수에만 씁니다 ('%s' 은(는) %s)", a->str, ty_name(i->ty));
        if (i->param) E(a, "함수의 매개변수 '%s' 는 무한 자릿수로 바꿀 수 없습니다 — 함수 안에서 var int call 로 새 변수를 만들어 받으십시오", a->str);
        if (i->cap) E(a, "익명 함수가 붙잡은 '%s' 는 무한 자릿수로 바꿀 수 없습니다", a->str);
        if (i->kind == VK_PUBLIC) E(a, "public 변수 '%s' 는 무한 자릿수로 바꿀 수 없습니다 (파일 · run · 함수 안의 변수만)", a->str);
        i->inf = 1; c->jinfo = i; c->jname = jb_in(a->str); NINF++;
    }
    if (IS(M_JAW, "setMatrixRow") || IS(M_JAW, "setMatrixColumn")) {   /* jaw.setMatrixRow(행 수, "행렬 변수") — 선언에서 0 으로 둔 쪽만 (0.11.1) */
        int col = !strcmp(c->name, "setMatrixColumn"); Node *a = c->args.v[1];
        if (a->k != N_STR) E(a, "%s 의 두 번째 값은 행렬 변수 이름을 \"따옴표\" 로 씁니다 (예: jaw.%s(5, \"m\");)", c->name, c->name);
        const char *nm = jb_in(a->str); Info *i = look(nm, sc, ns);
        if (!i) E(a, "변수 '%s' 이(가) 선언되지 않았습니다 (var matrix[0, 0] call %s; 로 먼저 만드세요)", a->str, a->str);
        if (i->ty != TY_MATRIX) E(a, "%s 은(는) 행렬 변수에만 씁니다 ('%s' 은(는) %s)", c->name, a->str, ty_name(i->ty));
        if (i->cap == 1) E(a, "익명 함수가 값으로 붙잡은 '%s' 의 크기는 바꿀 수 없습니다 — ref(%s) 로 붙잡습니다", a->str, a->str);
        if (i->hasDims && i->dims[col]) E(a, "'%s' 은(는) matrix[%d, %d] 로 %s 수가 정해져 있습니다 — 실행 중에 바꿀 쪽은 선언에서 0 으로 둡니다 (예: var matrix[%s] call %s;)", a->str, i->dims[0], i->dims[1], col ? "열" : "행", col ? "3, 0" : "0, 3", a->str);
        Node *n0 = c->args.v[0]; if (n0->k == N_NUM && n0->num < 0) E(n0, "%s 수는 0 이상입니다", col ? "열" : "행");
        c->jinfo = i; c->jname = nm;
    }
    if (IS(M_DIS, "setParentOf") || IS(M_DIS, "setChildOf")) {
        if (!c->relChild) E(c, "%s 는 'oje.%s(\"…\") as (\"…\");' 형태로 씁니다", c->name, c->name);
        int t = ex(c->relChild == c->args.v[0] ? c->relParent : (c->relParent == c->args.v[0] ? c->relChild : c->relParent), sc, ns); Node *x2 = c->relChild == c->args.v[0] ? c->relParent : c->relChild;
        if (!fit(x2, t, TY_STRING)) E(x2, "as ( ) 안에는 오브젝트 id (문자열)를 씁니다 (받은 형식: %s)", tyTxt(t, x2));
    }
    if (IS(M_DIS, "setBoneChild")) { if (!c->relChild) E(c, "setBoneChild 는 'oje.setBoneChild(\"id\", \"뼈\") as (\"물체\");' 형태로 씁니다"); int t = ex(c->relChild, sc, ns); if (!fit(c->relChild, t, TY_STRING)) E(c->relChild, "as ( ) 안에는 오브젝트 id (문자열)를 씁니다 (받은 형식: %s)", tyTxt(t, c->relChild)); }
    if (IS(M_DIS, "setParent")) {
        if (!c->relChild) E(c, "setParent 는 'dis.setParent() (\"자식\") as (\"부모\");' 형태로 씁니다");
        Node *xs[2] = {c->relChild, c->relParent};
        for (int q = 0; q < 2; q++) { int t = ex(xs[q], sc, ns); if (!fit(xs[q], t, TY_STRING)) E(xs[q], "setParent 의 ( ) 안에는 오브젝트 id (문자열)를 씁니다 (받은 형식: %s)", tyTxt(t, xs[q])); }
    }
    if (T_ == M_COL && (!strcmp(c->name, "setCollider") || !strcmp(c->name, "setColider")) && c->args.v[3]->k == N_NUM && (c->args.v[3]->num < 0 || c->args.v[3]->num > 1))
        E(c->args.v[3], "탄성계수는 0 ~ 1 사이입니다 (받은 값: %s)", c->args.v[3]->raw);
    int isMove = IS(M_DIS, "moveObj");
    if (c->oje && IS(M_DIS, "rotateObj") && c->args.n == 4) {
        Node *ax = c->args.v[1], *e = c->args.v[3];
        if (ax->k == N_STR && !(strlen(ax->str) == 1 && strchr("xyzXYZ", ax->str[0]))) E(ax, "rotateObj 의 축은 \"x\" · \"y\" · \"z\" 입니다 (받은 값: \"%s\")", ax->str);
        if (e->k == N_NUM && !(e->num >= 0 && e->num <= 6 && e->num == (int)e->num)) E(e, "rotateObj 의 이징 종류는 0 ~ 6 입니다 (0 이징 없음 · 1 ease in-out · 2 ease in · 3 ease out · 4 sin in-out · 5 sin in · 6 sin out — 받은 값: %s)", e->raw);
        if (c->toExpr) E(c->toExpr, "rotateObj 뒤에는 to 를 쓸 수 없습니다 — %s.rotateObj(\"id\", \"y\", 90, 종류) for ms; 로 씁니다", c->lib);
    }
    if (IS(M_DIS, "moveEase")) {
        Node *e = c->args.v[2];
        if (e->k == N_NUM && !(e->num >= 0 && e->num <= 6 && e->num == (int)e->num)) E(e, "moveEase 의 이징 종류는 0 ~ 6 입니다 (0 이징 없음 · 1 ease in-out · 2 ease in · 3 ease out · 4 sin in-out · 5 sin in · 6 sin out — 받은 값: %s)", e->raw);
        if (c->toExpr) E(c->toExpr, "moveEase 뒤에는 to 를 쓸 수 없습니다 — %s.moveEase(\"id\", [x, y], 종류) for ms; 로 씁니다", c->lib);
    }
    if (IS(M_CAN, "bindInput")) {
        if (!c->toExpr) E(c, "bindInput 은 %s.bindInput(\"버튼 id\") to (\"키\"); 로 씁니다", c->lib);
        if (c->forExpr) E(c->forExpr, "bindInput 뒤에는 for 를 쓸 수 없습니다");
        int kt = ex(c->toExpr, sc, ns);
        if (!fit(c->toExpr, kt, TY_STRING)) E(c->toExpr, "bindInput 의 to 에는 키 이름(문자열)을 넣습니다 (예: to (\"space\")) — 받은 형식: %s", tyTxt(kt, c->toExpr));
    } else if (c->toExpr && !isMove && !IS(M_JAW, "hookClass")) E(c, "'to' 는 dis.moveObj(...) · can.bindInput(...) 뒤에서만 쓸 수 있습니다");
    if (c->forExpr && !isMove && !IS(M_JAW, "hookClass")) {
        int tw = T_ == M_DIS && ((c->oje && !strcmp(c->name,"rotateObj") && c->args.n == 4)||!strcmp(c->name,"moveEase")||!strcmp(c->name,"setObjPos")||!strcmp(c->name,"setObjScale")||!strcmp(c->name,"setObjAlpha")||!strcmp(c->name,"setObjColor")||!strcmp(c->name,"setObjOverlay")||caCmd(c->name)||!strcmp(c->name,"setFanAngle")||!strcmp(c->name,"setFanPivot"));
        if (!tw && !(T_ == M_DIS && c->oje && (!strcmp(c->name, "orbitTarget") || !strcmp(c->name, "playModelAnim") || !strcmp(c->name, "setBoneIK") || !strcmp(c->name, "setAnimLayer"))) && !IS(M_KEF, "loadPose") && !IS(M_CAM, "moveCamto") && !IS(M_YUN, "moveCamto") && !IS(M_YUN, "rotateCam") && !IS(M_JAW, "setAlert") && !IS(M_JAW, "padRumble") && !IS(M_JAW, "moveCs")) E(c->forExpr, "'for' 는 moveObj · moveEase · setObjPos · setObjScale · setObjAlpha · setObjColor · setObjOverlay · setObjHue · setObjSat · setObjBright 뒤에서만 쓸 수 있습니다 (예: dis.setObjAlpha(\"id\", 0) for 500;)");
        int ft = ex(c->forExpr, sc, ns);
        if (ft == TY_ANY) c->forExpr->chk = TY_INT;
        else if (ft != TY_INT && ft != TY_BIT) E(c->forExpr, "for 다음은 걸리는 시간 ms(int)입니다 (받은 형식: %s)", tyTxt(ft, c->forExpr));
    }
    if (c->easeExpr) {
        int isCs = IS(M_JAW, "moveCs");
        if (!(isMove || isCs || IS(M_DIS, "setObjPos"))) E(c->easeExpr, "'ease' 는 dis.moveObj · dis.setObjPos 뒤에서만 쓸 수 있습니다 (예: dis.moveObj(\"id\") to [100, 0] for 500 ease (\"sinleft\");)");
        if (!c->forExpr && !isCs) E(c->easeExpr, "'ease' 는 'for ms' 와 함께 씁니다 (예: dis.moveObj(\"id\") to [100, 0] for 500 ease (\"sin\");)");
        int et = ex(c->easeExpr, sc, ns);
        if (isCs && (et == TY_INT || et == TY_BIT)) ;   /* moveCs 는 moveEase 의 번호 0 ~ 6 도 됨 */
        else if (et != TY_STRING && et != TY_ANY) E(c->easeExpr, "ease 다음은 이름(문자열)입니다 — \"linear\" · \"sin\" · \"sinleft\" · \"sinright\" (받은 형식: %s)", tyTxt(et, c->easeExpr));
        if (c->easeExpr->k == N_STR && !jb_ease_ok(c->easeExpr->str)) E(c->easeExpr, "ease 이름은 \"linear\" · \"sin\" · \"sinleft\" · \"sinright\" 중 하나입니다 (받은 값: \"%s\")", c->easeExpr->str);
    }
    if (isMove) {
        if (!c->toExpr) E(c, "moveObj 는 갈 위치를 'to' 로 정해야 합니다 (예: dis.moveObj(\"yaju\") to [100, 200] for 500;)");
        objCtx = 1; int t = ex(c->toExpr, sc, ns); objCtx = 0;
        int d[2] = {1, 2}; needMat(c->toExpr, t, d, "moveObj 의 to (위치 [x, y])");
        if (c->forExpr) { int ft = ex(c->forExpr, sc, ns); if (ft != TY_INT && ft != TY_BIT) E(c->forExpr, "for 다음은 걸리는 시간 ms(int)입니다 (받은 형식: %s)", tyTxt(ft, c->forExpr)); }
    }
    int isImport = IS(M_MAG, "importFile");
    if (c->saveAs && !isImport && !IS(M_MAG, "setasTexture") && !IS(M_JAW, "deBug")) E(c, "'save as' 는 mag.importFile(...) · mag.setasTexture(...) · jaw.deBug(...) 뒤에서만 쓸 수 있습니다");
    if (IS(M_JAW, "deBug") && (!c->saveAs || c->saveAs->k != N_STR)) E(c, "deBug 는 save as (\"id\") 로 이름을 정합니다 (예: jaw.deBug(\"tools/a.jb\") save as (\"a\");)");
    if (IS(M_MAG, "setasTexture")) {
        if (!c->saveAs) E(c, "setasTexture 는 텍스쳐 id 를 'save as' 로 정해야 합니다 (예: %s.setasTexture(\"hero\", [0, 0], [32, 32]) save as (\"walk1\");)", c->lib);
        int st = ex(c->saveAs, sc, ns);
        if (st != TY_STRING && st != TY_ANY) E(c->saveAs, "save as 다음은 id 문자열입니다 (받은 형식: %s)", tyTxt(st, c->saveAs));
        if (st == TY_ANY) c->saveAs->chk = TY_STRING;
    }
    if (IS(M_MAG, "setasAnime") && c->args.v[0]->k == N_MAT) for (int q = 0; q < c->args.v[0]->args.n; q++) {
        Node *x = c->args.v[0]->args.v[q];
        if (x->ty == TY_ANY) x->chk = TY_STRING;
        else if (x->ty != TY_STRING) E(x, "애니메이션의 프레임은 텍스쳐 id 문자열입니다 (받은 형식: %s)", tyTxt(x->ty, x));
    }
    if (IS(M_MAG, "importFolder")) {
        Node *a = c->args.v[0];
        if (a->k != N_STR) E(a, "importFolder 경로는 따옴표 안의 문자열 상수여야 합니다 (예: %s.importFolder(\"assets/sounds\");)", c->lib);
        char *raw = jb_strdup(a->str); size_t L = strlen(raw); while (L && raw[L-1] == '/') raw[--L] = 0;
        char *n = (!*raw || !strcmp(raw, ".")) ? jb_strdup("") : path_resolve(raw, M->file);
        if (!n) E(a, "경로가 프로젝트 폴더 밖을 가리킵니다: %s", a->str);
        char *pre = *n ? jb_fmt("%s/", n) : jb_strdup("");
        size_t pl = strlen(pre);
        int cap = 16; c->folderNames = jb_alloc(sizeof(char*) * cap); c->folderPaths = jb_alloc(sizeof(char*) * cap);
        extern int jb_is_img(const char *), jb_is_aud(const char *), jb_is_ttf(const char *), jb_is_tl(const char *), jb_is_obj(const char *), jb_is_vid(const char *);
        for (int i = 0; i < P.nfiles; i++) {   /* P.files 는 경로 순으로 정렬돼 있음 */
            const char *f = P.files[i].path;
            if (strncmp(f, pre, pl)) continue;
            if (!jb_is_img(f) && !jb_is_aud(f) && !jb_is_ttf(f) && !jb_is_tl(f) && !jb_is_obj(f) && !jb_is_vid(f)) continue;
            const char *b = strrchr(f, '/'); b = b ? b + 1 : f;
            const char *dot = strrchr(b, '.'); char *nm = jb_strndup(b, dot ? (size_t)(dot - b) : strlen(b));
            for (int q = 0; q < c->nfolder; q++) if (!strcmp(c->folderNames[q], nm))
                E(a, "importFolder: 이름 '%s' 이(가) 겹칩니다 — %s · %s (파일 이름을 바꾸거나 importFile 로 따로 이름을 붙이세요)", nm, c->folderPaths[q], f);
            if (c->nfolder == cap) { cap *= 2; c->folderNames = jb_realloc(c->folderNames, sizeof(char*) * cap); c->folderPaths = jb_realloc(c->folderPaths, sizeof(char*) * cap); }
            c->folderNames[c->nfolder] = jb_in(nm); c->folderPaths[c->nfolder] = f; c->nfolder++; free(nm);
        }
        if (!c->nfolder) E(a, "'%s' 폴더에 불러올 파일이 없습니다 (이미지 · 소리 · 글꼴 · 타일맵 · 3D 모델)", *n ? n : "(프로젝트 최상위)");
    }
    if (isImport) {
        if (!c->saveAs) E(c, "importFile 은 저장할 id 를 'save as' 로 정해야 합니다 (예: %s.importFile(\"img/hero.png\") save as (\"hero\");)", c->lib);
        Node *a = c->args.v[0];
        if (a->k != N_STR) E(a, "importFile 경로는 따옴표 안의 문자열 상수여야 합니다 (예: %s.importFile(\"img/hero.png\") save as (\"hero\");)", c->lib);
        char *n = path_resolve(a->str, M->file);
        if (!n) E(a, "경로가 프로젝트 폴더 밖을 가리킵니다: %s", a->str);
        if (!proj_file(n)) E(a, "프로젝트에 '%s' 파일이 없습니다 (이미지는 불러오기 · 끌어다 놓기로 프로젝트에 넣으세요)", n);
        extern int jb_is_img(const char *), jb_is_aud(const char *), jb_is_ttf(const char *), jb_is_tl(const char *), jb_is_obj(const char *), jb_is_vid(const char *);
        if (!jb_is_img(n) && !jb_is_aud(n) && !jb_is_ttf(n) && !jb_is_tl(n) && !jb_is_obj(n) && !jb_is_vid(n)) E(a, "importFile 은 이미지(.png · .jpg · .gif · .webp · .bmp) · 소리(.wav · .mp3 · .ogg · .m4a) · 동영상(.mp4 · .webm · .mov · .avi …) · 글꼴(.ttf · .otf) · 타일맵(.tl) · 3D 모델(.obj · .gltf · .glb · .stl · .ply) 파일만 불러옵니다: %s", n);
        c->imgPath = n;
        int st = ex(c->saveAs, sc, ns);
        if (st != TY_STRING && st != TY_ANY) E(c->saveAs, "save as 다음은 id 문자열입니다 (받은 형식: %s)", tyTxt(st, c->saveAs));
        if (st == TY_ANY) c->saveAs->chk = TY_STRING;
    }
    int isStore = c->store && (!strcmp(c->name, "get") || !strcmp(c->name, "keys") || !strcmp(c->name, "items") || !strcmp(c->name, "itemsRange") || !strcmp(c->name, "keysRange") || !strcmp(c->name, "itemAt"));
    int isLm = c->lm && (!strcmp(c->name, "receive") || !strcmp(c->name, "offer") || !strcmp(c->name, "answer"));
    if (isLm) {   /* lm.receive() as ("m") (compound) · lm.offer() as ("코드") · lm.answer("코드") as ("답신") (string) */
        int rcv = !strcmp(c->name, "receive");
        if (!c->asName || !c->asQ) E(c, "%s 은(는) 받을 변수를 as (\"이름\") 으로 정합니다 (예: %s.%s as (\"%s\");)", c->name, c->lib, rcv ? "receive()" : !strcmp(c->name, "offer") ? "offer()" : "answer(\"코드\")", rcv ? "m" : !strcmp(c->name, "offer") ? "code" : "reply");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (rcv && i->ty != TY_COMPOUND) EL(c->asLine, "lm.receive 는 compound 변수에 [종류, 보낸 번호, 값] 으로 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        if (!rcv && i->ty != TY_STRING) EL(c->asLine, "lm.%s 의 코드는 string 변수에 넣습니다 ('%s' 은(는) %s)", c->name, c->asName, ty_name(i->ty));
        c->asInfo = i;
    } else if (c->lm && c->asName) E(c, "Locmitt 의 %s 는 as 없이 씁니다 (as 는 receive · offer · answer 뒤에)", c->name);
    if (IS(M_JAW, "pasteText") || IS(M_JAW, "readLine")) {   /* jaw.pasteText() as ("s"); · jaw.readLine("물음 > ") as ("s"); */
        if (!c->asName || !c->asQ) E(c, "%s 는 받을 string 변수를 as (\"이름\") 으로 정합니다 (예: jaw.%s as (\"s\");)", c->name, c->name[0] == 'r' ? "readLine(\"> \")" : "pasteText()");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (i->ty != TY_STRING) EL(c->asLine, "%s 는 string 변수에 넣습니다 ('%s' 은(는) %s)", c->name, c->asName, ty_name(i->ty));
        c->asInfo = i;
    }
    if (isJwR) {   /* jaw.readJWST("id/항목/자료/이름"[, 형식]) as 변수; */
        if (!c->asName) E(c, "readJWST 는 받을 변수를 as 로 정합니다 (예: jaw.readJWST(\"words/1/n\", int) as n;)");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (isRec(i->ty) || isFn(i->ty)) EL(c->asLine, "readJWST 는 int · float · string · bit · list · compound · matrix · comp · quatro · data 변수에 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        if (c->args.n == 2) {
            Node *a = c->args.v[1]; int d[2] = {0, 0}, w = a->k == N_STR ? jwst_type(a->str, d) : 0;
            if (!w) E(a, "readJWST 의 둘째 값은 읽을 형식입니다 (int · float · string · bit · list · compound · matrix[행, 열] · comp · quatro · data)");
            if (w != i->ty && !(w == TY_INT && i->ty == TY_FLOAT)) E(a, "readJWST 로 %s 을(를) 읽어 %s 변수 '%s' 에 넣을 수 없습니다", ty_name(w), ty_name(i->ty), c->asName);
            if (w == TY_MATRIX && i->hasDims) for (int k = 0; k < 2; k++) if (d[k] && i->dims[k] && d[k] != i->dims[k]) E(a, "matrix[%d, %d] 을(를) matrix[%d, %d] 변수 '%s' 에 넣을 수 없습니다", d[0], d[1], i->dims[0], i->dims[1], c->asName);
        }
        c->asInfo = i;
    }
    if (c->nup && (!strcmp(c->name, "setNames") || !strcmp(c->name, "setCell")) && c->args.v[c->args.n - 1]->k == N_STR) {   /* 바로 쓴 이름은 실행 전에 봄 */
        char *nup_names(const char *s, const char **out); Node *a = c->args.v[c->args.n - 1]; char *bad = nup_names(c->args.n > 1 ? jb_fmt("word=%s", a->str) : a->str, NULL); if (bad) E(a, "%s: %s", c->name, bad);
    }
    if (c->nup && strcmp(c->name, "markKind") && !strncmp(c->name, "mark", 4)) for (int f = c->name[4] ? 2 : 1, i = f; i < c->args.n; i++) {   /* 바로 쓴 단계 · "again" 은 실행 전에 봄 */
        const char *nup_steps(const char *s, int *on); Node *a = c->args.v[i]; int on; if (a->k != N_STR) continue;
        if (i > f) { if (strcmp(a->str, "again")) E(a, "'%s' 의 끝 값은 \"again\" (이미 적은 l · b 도 다시) 뿐입니다 (받은 값: \"%s\")", c->name, a->str); }
        else { const char *bad = nup_steps(a->str, &on); if (bad) E(a, "'%s' 의 단계 \"%s\" 을(를) 모릅니다 (쓸 수 있는 단계: lang · base — 예: \"lang, base\")", c->name, bad); }
    }
    if (c->npp && c->asName) E(c, "NeuronPP 의 %s 는 as 없이 씁니다 (만든 문장은 값으로 받음 — var string call s = npp.write(\"모델\");)", c->name);
    if (c->nup && c->asName) E(c, "NeuronPlus 의 %s 는 as 없이 씁니다 (결과는 JWST 문서의 칸에 적힘 — jaw.readJWST 로 읽음)", c->name);
    int isJwA = IS(M_JAW, "addJWST");
    if (isJwA && c->asName) {   /* jaw.addJWST("문서/1", "w:a") as n; — 더한 소켓의 번호 */
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (i->ty != TY_INT) EL(c->asLine, "addJWST 의 as 는 더한 소켓의 번호를 int 변수에 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        c->asInfo = i;
    }
    int isExOpen = IS(M_JAW, "openExFile");
    int isCopy = IS(M_JAW, "copyFileData") || isExOpen, isPeer = !c->store && !c->lm && (IS(M_JAW, "ask") || IS(M_JAW, "receive") || IS(M_JAW, "receiveFor")), isWeb = !c->store && !c->lm && (IS(M_JAW, "get") || IS(M_JAW, "request"));
    if (isStore) {   /* db.get("모음", "키") as ("v") · db.keys("모음") as ("k") · db.list("모음") as ("c") */
        if (!c->asName || !c->asQ) E(c, "%s 은(는) 받을 변수를 as (\"이름\") 으로 정합니다 (예: %s.%s as (\"v\");)", c->name, c->lib, !strcmp(c->name, "get") ? "get(\"users\", \"lee\")" : !strcmp(c->name, "keys") ? "keys(\"users\")" : "items(\"log\")");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (strcmp(c->name, "get") && strcmp(c->name, "itemAt") && i->ty != TY_COMPOUND) EL(c->asLine, "%s 는 compound 변수에 넣습니다 ('%s' 은(는) %s)", c->name, c->asName, ty_name(i->ty));
        if (i->ty == TY_MATRIX || i->ty == TY_DATA) EL(c->asLine, "저장된 값은 int · float · string · bit · list · compound 변수에 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        c->asInfo = i;
    } else if (c->store && c->asName) E(c, "Store 의 %s 는 as 없이 씁니다 (as 는 get · keys · items · itemsRange · keysRange · itemAt 뒤에)", c->name);
    int isNn = c->nn && (!strcmp(c->name, "predict") || !strcmp(c->name, "exportModel") || !strcmp(c->name, "history") || !strcmp(c->name, "crossValidate") || !strcmp(c->name, "predictInterval")
        || !strcmp(c->name, "meanInterval") || !strcmp(c->name, "summary") || !strcmp(c->name, "optimum") || !strcmp(c->name, "importance"));
    if (isNn) {   /* nn.predict("m", 입력) as ("out") (list · compound · float) · nn.exportModel("m") as ("s") (string) */
        int pr = !strcmp(c->name, "predict"), hi = !strcmp(c->name, "history"), cv = !strcmp(c->name, "crossValidate") || !strcmp(c->name, "summary") || !strcmp(c->name, "importance"), pv = !strcmp(c->name, "predictInterval") || !strcmp(c->name, "meanInterval"), op = !strcmp(c->name, "optimum");
        if (!c->asName || !c->asQ) E(c, "%s 은(는) 받을 변수를 as (\"이름\") 으로 정합니다 (예: %s.%s as (\"%s\");)", c->name, c->lib, pr ? "predict(\"m\", [0, 1])" : hi ? "history(\"m\")" : cv ? "summary(\"m\")" : pv ? "predictInterval(\"m\", [0, 1])" : op ? "optimum(\"m\", \"x\")" : "exportModel(\"m\")", pr ? "out" : hi ? "h" : cv ? "s" : pv ? "pi" : op ? "o" : "s");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (pr && i->ty != TY_LIST && i->ty != TY_COMPOUND && i->ty != TY_FLOAT) EL(c->asLine, "nn.predict 는 list · compound (출력 전부) 또는 float (첫 출력) 변수에 넣습니다 ('%s' 은(는) %s · 번호는 nn.classify(…) 식으로)", c->asName, ty_name(i->ty));
        if (cv && i->ty != TY_COMPOUND) EL(c->asLine, "nn.%s 는 compound 변수에 [[\"이름\", 값], …] 으로 넣습니다 ('%s' 은(는) %s)", c->name, c->asName, ty_name(i->ty));
        if (op && i->ty != TY_LIST) EL(c->asLine, "nn.optimum 은 list 변수에 [꼭짓점, 아래, 위, 표준오차, 1 = 최대 · -1 = 최소] 로 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        if (pv && i->ty != TY_LIST && i->ty != TY_COMPOUND) EL(c->asLine, "nn.predictInterval · meanInterval 은 list ([평균, 아래, 위]) 또는 compound (출력마다) 변수에 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        if (hi && i->ty != TY_COMPOUND) EL(c->asLine, "nn.history 는 compound 변수에 [[세대, 손실, 검증 손실], …] 으로 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        if (!pr && !hi && !cv && !pv && !op && i->ty != TY_STRING) EL(c->asLine, "nn.exportModel 은 string 변수에 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        c->asInfo = i;
    } else if (c->nn && c->asName) E(c, "Neuron 의 %s 는 as 없이 씁니다 (as 는 predict · predictInterval · meanInterval · crossValidate · summary · optimum · importance · exportModel · history 뒤에)", c->name);
    if (c->asName && !IS(M_DIS, "getVar") && !IS(M_BOX, "groupizeObj") && !IS(M_KEF, "setPose") && !isCopy && !isPeer && !isWeb && !isStore && !isNn && !isLm && !isJwR && !isJwA && !IS(M_JAW, "pasteText") && !IS(M_JAW, "readLine")) E(c, "'as' 는 dis.getVar(...) · jaw.copyFileData(...) · jaw.openExFile(...) · jaw.pasteText() · jaw.readLine(...) · zer.ask · receive · get · request 뒤에서만 쓸 수 있습니다");
    if (isWeb) {   /* zer.get("주소") as ("v") · zer.request(방법, 주소, 본문, 머리) as ("v") — string = 본문 · int = 상태 · compound = [상태, 본문 (JSON 이면 값)] */
        if (!c->asName || !c->asQ) E(c, "%s 은(는) 답을 받을 변수를 as (\"이름\") 으로 정합니다 (예: zer.get(\"https://…\") as (\"v\");)", c->name);
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (i->ty != TY_STRING && i->ty != TY_INT && i->ty != TY_COMPOUND) EL(c->asLine, "%s 의 답은 string (본문) · int (상태) · compound ([상태, 본문]) 변수에 넣습니다 ('%s' 은(는) %s)", c->name, c->asName, ty_name(i->ty));
        c->asInfo = i;
    }
    if (isPeer) {   /* jaw.ask(…) as ("변수") · jaw.receive("이름") as ("compound 변수") — 에디터와 같은 문구 */
        if (!c->asName || !c->asQ) E(c, "%s 은(는) 받을 변수를 as (\"이름\") 으로 정합니다 (예: zer.%s as (\"v\");)", c->name, !strcmp(c->name, "ask") ? "ask(\"p\", \"score\", [3, 4])" : "receive(\"p\")");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다", c->asName);
        if (strcmp(c->name, "ask") && i->ty != TY_COMPOUND) EL(c->asLine, "receive 는 compound 변수에 [이름, 값] 으로 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        if (i->ty == TY_MATRIX || i->ty == TY_DATA) EL(c->asLine, "ask 의 답은 int · float · string · bit · list · compound 변수에 넣습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        c->asInfo = i;
    }
    if (isCopy) {   /* jaw.copyFileData("경로") as ("data 변수"); */
        if (isExOpen && (!c->asName || !c->asQ)) E(c, "openExFile 은 받을 변수를 as (\"이름\") 으로 정합니다 (예: jaw.openExFile(\"png|jpg\") as (\"pic\");)");
        if (!c->asName || !c->asQ) E(c, "copyFileData 는 받을 data 변수를 as (\"이름\") 으로 정합니다 (예: jaw.copyFileData(\"doc/a.txt\") as (\"doc\");)");
        c->asName = jb_in(c->asName); Info *i = look(c->asName, sc, ns);
        if (!i) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다 (var data call %s; 로 먼저 만드세요)", c->asName, c->asName);
        if (isExOpen ? i->ty != TY_DATA && i->ty != TY_STRING : i->ty != TY_DATA) EL(c->asLine, isExOpen ? "openExFile 은 data 나 string 변수에 넣습니다 ('%s' 은(는) %s)" : "copyFileData 는 data 변수에만 넣을 수 있습니다 ('%s' 은(는) %s)", c->asName, ty_name(i->ty));
        c->asInfo = i;
    }
    if (IS(M_DIS, "getVar")) {
        if (!c->asName) E(c, "getVar 는 받을 변수를 'as' 로 정해야 합니다 (예: dis.getVar(\"yaju\", \"scale[0, 1]\") as s;)");
        Info *info = look(c->asName, sc, ns);
        if (!info) EL(c->asLine, "변수 '%s' 이(가) 선언되지 않았습니다 (getVar 로 받을 변수를 먼저 만드세요)", c->asName);
        c->asInfo = info;
        Node *nameArg = c->args.v[1];
        if (nameArg->k == N_STR) {
            int key, idx[2];
            if (!jb_parse_objvar(nameArg->str, &key, idx)) E(nameArg, "getVar 이름은 coord(position) · scale · color · text 중 하나입니다 (성분은 \"scale[0, 1]\") — 받은 값: \"%s\"", nameArg->str);
            const char *kn = key == K_POS ? "pos" : key == K_SCALE ? "scale" : key == K_COLOR ? "color" : key == K_TEXT ? "text" : key == K_VEL ? "vel" : key == K_ISTRIG ? "istrig" : "trigid";
            if (idx[0] >= 0) {
                if (STR_KEY(key) || key == K_ISTRIG) E(nameArg, "%s 에는 [행, 열] 성분이 없습니다", kn);
                if (idx[0] != 0 || idx[1] < 0 || idx[1] > 1) E(nameArg, "%s 는 (1, 2) 행렬이라 성분은 [0, 0] 또는 [0, 1] 입니다 (번호는 0 부터)", key == K_POS ? "coord" : "scale");
                if (!assignable(info->ty, TY_FLOAT)) EL(c->asLine, "행렬 성분(float)은 %s 변수 '%s' 에 넣을 수 없습니다 (float 변수가 필요)", ty_name(info->ty), c->asName);
            } else if (key == K_ISTRIG) {
                if (!assignable(info->ty, TY_BIT)) EL(c->asLine, "istrigged(bit)는 %s 변수 '%s' 에 넣을 수 없습니다", ty_name(info->ty), c->asName);
            } else if (STR_KEY(key)) {
                if (info->ty != TY_STRING) EL(c->asLine, "%s(string)는 %s 변수 '%s' 에 넣을 수 없습니다 (string 변수가 필요)", kn, ty_name(info->ty), c->asName);
            } else if (info->ty != TY_MATRIX || !info->hasDims || info->dims[0] != 1 || info->dims[1] != 2)
                EL(c->asLine, "%s 는 matrix[1, 2] 라서 %s 변수 '%s' 에 넣을 수 없습니다", key == K_POS ? "coord" : "scale", ty_name(info->ty), c->asName);
        }
    }
    if (IS(M_JAW, "deBug") && !c->taskPath) E(c, "deBug 경로는 따옴표 안의 문자열 상수여야 합니다 (예: jaw.deBug(\"tools/a.jb\") save as (\"a\");)");
    if (IS(M_JAW, "sendto") || IS(M_JAW, "setup")) {
        if (M->isLib) E(c, "%s 는 코드 파일(.jb) 의 run{ } 안에서만 쓸 수 있습니다", c->name);
        if (!c->taskPath) E(c, "%s 경로는 따옴표 안의 문자열 상수여야 합니다 (예: jaw.%s(\"tools/a.jb\");)", c->name, c->name);
    }
    if (IS(M_JAW, "goTo") && c->args.v[0] && c->args.v[0]->k == N_NUM) {
        double ln = c->args.v[0]->num;
        if (ln != floor(ln) || ln < 1) E(c->args.v[0], "goTo 의 줄 번호는 1 이상의 정수입니다 (받은 값: %s)", c->args.v[0]->raw);
        if (!M->stmtBuilt) { M->stmtBuilt = 1; for (int i = 0; i < M->ast.n; i++) { Node *x = M->ast.v[i]; M->stmtLines = jb_realloc(M->stmtLines, sizeof(int) * (M->nstmt + 1)); M->stmtLines[M->nstmt++] = x->line; allLines(&x->body); } }
        int has = 0; for (int q = 0; q < M->nstmt; q++) if (M->stmtLines[q] == (int)ln) has = 1;
        if (!has) E(c->args.v[0], "goTo(%d): %d번째 줄에 문장이 없습니다 (그 줄에서 시작하는 문장으로만 갈 수 있음)", (int)ln, (int)ln);
        LS st = {{0}, 0}, out = {{0}, 0}; int found = 0;
        for (int i = 0; i < M->ast.n && !found; i++) { Node *x = M->ast.v[i]; if (x->k == N_RUN || x->k == N_FUNC) found = findReach(&x->body, &st, c, &out); }
        if (found) {
            int ok = 0;
            for (int q = 0; q < out.n && !ok; q++) for (int k = 0; k < out.v[q]->n; k++) if (out.v[q]->v[k]->line == (int)ln) { ok = 1; break; }
            if (!ok) {
                if (c->gotoLabel) E(c->args.v[0], "goTo(\"%s\" → %d): %d번째 줄은 지금 있는 블록이나 그 바깥 블록의 문장이 아닙니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", c->gotoLabel, (int)ln, (int)ln);
                E(c->args.v[0], "goTo(%d): %d번째 줄은 지금 있는 블록이나 그 바깥 블록의 문장이 아닙니다 (안쪽 블록 · 다른 함수 · 다른 run 으로는 못 감)", (int)ln, (int)ln);
            }
        }
    }
    if (IS(M_JAW, "break") || IS(M_JAW, "return")) {
        Node *tg = NULL;
        for (int i = ncs - 1; i >= 0; i--) if (cs[i].kind == 1) { tg = cs[i].node; break; }
        if (!tg && ncs) tg = cs[ncs - 1].node;
        if (!tg) E(c, "%s() 는 반복문(loop)이나 조건문(if) 안에서만 쓸 수 있습니다", c->name);
        c->jump = tg; c->jumpIsBreak = !strcmp(c->name, "break"); if (tg->k == N_IF) tg->jumpTarget = 1;
    }
    if (IS(M_DIS, "setObjAlpha") && c->args.v[1]->k == N_NUM && c->args.v[1]->ty == TY_FLOAT && (c->args.v[1]->num < 0 || c->args.v[1]->num > 1))
        E(c->args.v[1], "투명도는 소수면 0 (안 보임) ~ 1 (불투명), 정수면 0 ~ 255 입니다 (받은 값: %s)", c->args.v[1]->raw);
    if (IS(M_DIS, "setObjAlpha") && c->args.v[1]->k == N_NUM && c->args.v[1]->ty != TY_FLOAT && (c->args.v[1]->num < 0 || c->args.v[1]->num > 255))
        E(c->args.v[1], "투명도는 0 (안 보임) ~ 255 (불투명) 입니다 · 소수로 쓰면 0 ~ 1 (받은 값: %s)", c->args.v[1]->raw);
    if (IS(M_DIS, "setObjCyl") && c->args.v[2]->k == N_NUM && c->args.v[2]->num < 0)
        E(c->args.v[2], "반지름은 0 이상이어야 합니다 (받은 값: %s)", c->args.v[2]->raw);
    if (IS(M_DIS, "tagObj") && c->args.v[1]->k == N_STR && (!*c->args.v[1]->str || strchr(c->args.v[1]->str, '<') || strchr(c->args.v[1]->str, '>')))
        E(c->args.v[1], "태그 이름은 비어 있거나 < > 가 들어갈 수 없습니다 (붙일 때는 \"enemy\", 부를 때는 \"<enemy>\") — 받은 값: \"%s\"", c->args.v[1]->str);
    if ((IS(M_DIS, "setTextNudge") || IS(M_DIS, "setObjNudge")) && c->args.v[1]->k == N_STR) { int a, b; if (!jb_parse_nudge(c->args.v[1]->str, &a, &b))
        E(c->args.v[1], "기준점은 \"center\" · \"left\" · \"right\" · \"top\" · \"bottom\" 또는 \"top left\" 처럼 둘을 합친 것입니다 (받은 값: \"%s\")", c->args.v[1]->str); }
    if (IS(M_DIS, "setFont") && c->args.v[0]->k == N_STR) {
        Node *a = c->args.v[0]; char *n = path_resolve(a->str, M->file); int mag = mod_uses_lib(M, MAG_ID);
        extern int jb_is_ttf(const char *);
        if (n && proj_file(n)) { if (!jb_is_ttf(n)) E(a, "setFont 은 .ttf · .otf 글꼴 파일만 씁니다: %s", n); c->fontPath = n; }
        else if (!mag) {
            if (jb_is_ttf(a->str)) E(a, "프로젝트에 '%s' 파일이 없습니다 (글꼴은 불러오기 · 끌어다 놓기로 프로젝트에 넣으세요)", n && *n ? n : a->str);
            E(a, "setFont 에는 .ttf 경로를 씁니다 (Magellan 을 쓰면 mag.importFile 로 붙인 이름도) — 받은 값: \"%s\"", a->str);
        }
    }
    if (IS(M_DIS, "setTilemap")) {
        if (!mod_uses_lib(M, COL_ID)) E(c, "setTilemap 은 콜라이더도 깔아서 이 파일에 'Use colliders call 별칭;' 이 필요합니다");
        Node *a = c->args.v[1]; extern int jb_is_tl(const char *);
        if (a->k == N_STR && jb_is_tl(a->str)) {
            char *n = path_resolve(a->str, M->file);
            if (!n || !proj_file(n)) E(a, "프로젝트에 '%s' 파일이 없습니다 (타일맵 에디터에서 저장한 .tl 을 프로젝트에 넣으세요)", n && *n ? n : a->str);
            c->tlPath = n;
        }
    }
    if (IS(M_DIS, "setDisplayColor") && c->args.v[0]->k == N_STR && !HEX_ok(c->args.v[0]->str))
        E(c->args.v[0], "색은 헥스코드여야 합니다 (예: \"#1e90ff\", \"#fff\") — 받은 값: \"%s\"", c->args.v[0]->str);
#undef IS
}

/* 필드에 넣을 때: 맨 앞이 변수여야 함 (함수가 돌려준 값 · 리스트 항목의 필드는 넣어도 남지 않음) */
