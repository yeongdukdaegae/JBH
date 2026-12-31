/* g14c_calls.c — 키프레임: 카메라 · KefRame 명령
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- 카메라 애니메이션: kef.setAnim("cam.이름", "애님") — YunMint 카메라를 키프레임으로
 *   1 = 눈 자리 [x, y, z] · 2 = 돌림 (X 위아래 · Y 좌우 · Z 기울임 · 도 · 재생 시작 때 방향 기준) · 3 = 배율 (첫 칸)
 *     · 4 = 보는 곳 [x, y, z]
 *   끝에 닿으면 그 자리에 멈춤 (stopAnim 까지 · 시각이 그대로면 다시 쓰지 않아 코드로 더 움직일 수 있음) · followObj
 *     가 켜져 있으면 보는 방향은 followObj 가 이김 */
typedef struct {
    const char *cam, *aid;
    KAnim *A;
    double t, last;
    int alive;
    double e0[3], a0[3], z0;
} KCamI;

static KCamI *KCI;
static int nKCI;

static int kCamIx(const char *owner) {
    if (!owner || strncmp(owner, "cam.", 4) || !yunOn) return -1;
    const char *nm = jb_in(owner + 4);
    for (int i = 0; i < nYun; i++)
        if (YUN[i].name == nm) return i;
    return -1;
}

static double kAngAt(KAnim *A, const char *part, char ax, double t) { /* kRotAt 과 같은 셈 (축 하나 · 절대 각) */
    /* zl = 바로 앞이 길이 0 구간 (시작 각만 정함) → 같은 때 시작하는 구간을 이어서 */
    double ang = 0, prevEnd = 0, best = -1e300;
    int zl = 0;
    for (int pass = 0; pass < A->ntr; pass++) {
        KTrack *nx = NULL;
        double nt = 1e300;
        for (int i = 0; i < A->ntr; i++) {
            KTrack *T = &A->tr[i];
            if (T->part != part || T->ty != 2 || toupper((unsigned char)T->axis[0]) != ax || T->axis[1]) continue;
            double t1 = fmin(T->t1, T->t2), len = fabs(T->t2 - T->t1);
            if ((t1 > best || (zl && t1 == best && len > 0)) &&
                (t1 < nt || (t1 == nt && len == 0 && nx && nx->t1 != nx->t2))) {
                nt = t1;
                nx = T;
            }
        }
        if (!nx) break;
        best = nt;
        zl = nx->t1 == nx->t2;
        double t1 = fmin(nx->t1, nx->t2), t2 = fmax(nx->t1, nx->t2);
        if (t < t1) break;
        double k = t2 > t1 ? (t - t1) / (t2 - t1) : 1;
        if (k > 1) k = 1;
        k = kEaseK(nx->ease, k);
        ang = prevEnd + (nx->ang - prevEnd) * k;
        prevEnd = nx->ang;
    }
    return ang;
}

static double kAngAtC(KAnim *A, const char *part, char ax, double t) {
    double r = kClR(A, t);
    if (!(r > 1e-6)) return kAngAt(A, part, ax, t);
    double acc = 0;
    for (int k = 0; k < 7; k++) acc += KCW[k] * kAngAt(A, part, ax, t + (k - 3) * r / 3);
    return acc / 64;
}

static void kCamStep(double dt) {
    int w = 0;
    for (int i = 0; i < nKCI; i++) {
        KCamI *I = &KCI[i];
        int ix = kCamIx(I->cam);
        if (!I->alive || ix < 0) continue;
        KCI[w++] = *I;
        I = &KCI[w - 1];
        KAnim *A = I->A = kAnimOf(I->aid);
        if (!A) {
            w--;
            continue;
        }
        double mx = kAnimMax(A), t0 = I->t;
        I->t += dt * A->speed;
        if (I->t < 0) I->t = 0;
        if (I->t > mx) I->t = mx;
        for (int p = 0; p < A->np; p++) {
            double m = A->pms[p];
            if ((I->t > t0 && m > t0 && m <= I->t) || (I->t < t0 && m < t0 && m >= I->t)) kefEmit(I->cam, A->pid[p]);
        }
        if (I->t == I->last) continue;
        I->last = I->t;
        Cam3 *k = ycam(ix);
        const char *pt = A->owner;
        double e[3], v[3], a[3];
        memcpy(e, I->e0, sizeof e);
        kTrackValC(A, pt, 1, I->t, e, 3);
        yunMoveTo(k, e);
        if (kTrackValC(A, pt, 3, I->t, v, 3) && v[0] > 0) k->zoom = v[0];
        if (kTrackValC(A, pt, 4, I->t, v, 3)) {
            memcpy(k->at, v, sizeof v);
            camFromEyeK(k);
        } else {
            a[0] = I->a0[0] + kAngAtC(A, pt, 'X', I->t);
            a[1] = I->a0[1] + kAngAtC(A, pt, 'Y', I->t);
            a[2] = I->a0[2] + kAngAtC(A, pt, 'Z', I->t);
            lookSet(k, a);
        }
        if (ix == yunMain) redraw();
    }
    nKCI = w;
}

static void kefStep(void) {
    if (!nKRT && !nKIN && !nKCI) {
        kefLast = -1;
        nKDRV = 0;
        return;
    }
    double now = perf_now(), dt = kefLast < 0 ? 0 : now - kefLast;
    if (dt > 100) dt = 100;
    kefLast = now;
    kRouteStep(now);
    kAnimStep(now, dt);
    kCamStep(dt);
    nKDRV = 0;
    for (int i = 0; i < nKIN && nKDRV < 64; i++)
        if (KIN[i].alive) {
            Obj *o = obj_get(KIN[i].rig->id);
            if (o) KDRV[nKDRV++] = o;
        }
}

static void kStrList(Node *a, Env *env, const char **out, int cap, int *n, Node *c, int want) {
    Value v = ev(a, env);
    if (v.k != V_LIST) RT(a, "[\"id\", …] 리스트가 필요합니다");
    *n = 0;
    for (int i = 0; i < v.u.l->n && *n < cap; i++) {
        Value *x = &v.u.l->items[i];
        if (x->k != V_STR) RT(a, "리스트 항목은 id (문자열) 입니다");
        out[(*n)++] = jb_in(x->u.s);
    }
    v_free(&v);
    if (want > 0 && *n != want) RT(c, "%s 의 리스트는 id %d개입니다 (받은 값: %d개)", c->name, want, *n);
}

#define IS(nm) (!strcmp(n, nm))

static int kefCall(Node *c, Env *env, const char *n) {
    int d3 = (*skf(SCN) & 8) != 0;
    if (IS("setKeyFrame")) {
        const char *id = idArg(c, 0, env);
        if (!obj_get(id)) RT(c, "포인트 '%s' 이(가) 없습니다 — dis.setPoint · oje.setPoint 로 먼저 만듭니다", id);
        if (!kIsKf(id)) {
            const char **p = KGROW(KKF, nKKF);
            *p = id;
        }
        return S_OK;
    }
    if (IS("setObjKef")) {
        const char *L[256];
        int nl;
        kStrList(c->args.v[0], env, L, 256, &nl, c, 0);
        if (nl < 1) RT(c->args.v[0], "키프레임이 하나 이상 필요합니다");
        for (int i = 0; i < nl; i++) {
            if (!obj_get(L[i])) RT(c->args.v[0], "키프레임 '%s' 이(가) 없습니다", L[i]);
            if (!kIsKf(L[i]))
                RT(c->args.v[0], "'%s' 은(는) 키프레임이 아닙니다 — kef.setKeyFrame(\"%s\"); 을 먼저 씁니다", L[i],
                   L[i]);
        }
        const char *obj = idArg(c, 1, env), *rid_ = idArg(c, 2, env);
        Obj *o = obj_get(obj);
        if (!o) RT(c, "오브젝트 '%s' 이(가) 없습니다", obj);
        KRoute *R = kRouteOf(rid_);
        if (!R) {
            R = KGROW(KRT, nKRT);
            R->id = rid_;
        }
        R->obj = obj;
        R->kf = jb_realloc(R->kf, sizeof(char *) * nl);
        memcpy(R->kf, L, sizeof(char *) * nl);
        R->nk = nl;
        R->moving = 0;
        R->s = 0;
        double p[3], k0[3];
        kObjP(o, p);
        kPt(L[0], k0);
        for (int q = 0; q < 3; q++) R->off[q] = p[q] - k0[q];
        return S_OK;
    }
    if (IS("outObjKef")) {
        const char *rid_ = idArg(c, c->args.n == 3 ? 2 : 0, env);
        for (int i = 0; i < nKRT; i++)
            if (KRT[i].id == rid_) {
                KRT[i] = KRT[--nKRT];
                break;
            }
        return S_OK;
    }
    if (IS("setObjAnchored") || IS("outObjAnchored")) {
        int on = IS("setObjAnchored");
        Obj *o = objOf(idArg(c, 0, env), c);
        if (o->m3) {
            if (o->m3->gpar || o->m3->grp) {
                Obj *t = grpTop(o);
                t->m3->grp->uanch = on;
                grpCalc(t);
            } else o->m3->banch = on;
            M3 *m = dm(o);
            if (on) m->bvel[0] = m->bvel[1] = m->bvel[2] = m->bw[0] = m->bw[1] = m->bw[2] = 0;
        } else {
            o->anchored = on;
            if (on) o->vel[0] = o->vel[1] = 0;
            else physKick(o);
        }
        return S_OK;
    }
    if (IS("setMiddlePoint")) {
        const char *L[2];
        int nl;
        kStrList(c->args.v[0], env, L, 2, &nl, c, 2);
        double p[3] = {0, 0, 0};
        if (d3) mat13(c->args.v[1], env, p);
        else mat12(c->args.v[1], env, p);
        const char *id = idArg(c, 2, env);
        if (!*id) RT(c, "오브젝트 id 가 비어 있습니다");
        for (int i = 0; i < 2; i++)
            if (!kIsKf(L[i])) RT(c->args.v[0], "'%s' 은(는) 키프레임이 아닙니다", L[i]);
        kMakePt(id, p, c);
        if (!kIsKf(id)) {
            const char **q = KGROW(KKF, nKKF);
            *q = id;
        }
        KMid *M = KGROW(KMD, nKMD);
        M->a = L[0];
        M->b = L[1];
        M->m = id;
        return S_OK;
    }
    if (IS("setCurve")) {
        const char *L[3];
        int nl;
        kStrList(c->args.v[0], env, L, 3, &nl, c, 3);
        double nn = numArg(c->args.v[1], env);
        if (nn == 0 || !isfinite(nn))
            RT(c->args.v[1],
               "setCurve 의 type 0 은 쓸 수 없습니다 (1 = 원 · 2 이상 = n차 곡선 · -1 = 유리곡선 · 소수 = 무리곡선)");
        for (int i = 0; i < 3; i++)
            if (!kIsKf(L[i])) RT(c->args.v[0], "'%s' 은(는) 키프레임이 아닙니다", L[i]);
        if (nn != 1) { /* 지금 자리로 곡선이 되는지 미리 (안 되면 오류 · 원은 늘 됨) */
            double a[3] = {0}, b[3] = {0}, cc[3] = {0}, tmp[64][3];
            int mid;
            kPt(L[0], a);
            kPt(L[1], b);
            kPt(L[2], cc);
            if (kCurvePts(a, b, cc, nn, tmp, &mid) < 0)
                RT(c,
                   "세 점 %s · %s · %s 을(를) 지나는 y = A + B(x − C)^%g 곡선이 없습니다 (소수 차수는 x − C > 0 · 유리곡선은 사이에 끊김이 없어야 함)",
                   L[0], L[1], L[2], nn);
        }
        KCurve *K = KGROW(KCV, nKCV);
        K->a = L[0];
        K->b = L[1];
        K->c = L[2];
        K->n = nn;
        return S_OK;
    }
    if (IS("telePortObj")) {
        const char *obj = idArg(c, 0, env), *kf = idArg(c, 1, env);
        Obj *o = objOf(obj, c);
        for (int r = 0; r < nKRT; r++) {
            KRoute *R = &KRT[r];
            if (R->obj != obj) continue;
            const char *E[256];
            int V[256], nE, np = kPath(R, E, &nE, V);
            for (int i = 0; i < nE; i++)
                if (E[i] == kf) {
                    double p[3], cur[3], d[3];
                    kPathAt(np, KPS_[V[i]], p);
                    kObjP(o, cur);
                    for (int q = 0; q < 3; q++) d[q] = p[q] + R->off[q] - cur[q];
                    if (!d3) d[2] = 0;
                    kMoveBy(o, d);
                    R->s = KPS_[V[i]];
                    R->moving = 0;
                    return S_OK;
                }
        }
        RT(c, "'%s' 이(가) 따라가는 경로에 키프레임 '%s' 이(가) 없습니다 (kef.setObjKef 로 먼저 묶습니다)", obj, kf);
    }
    if (IS("moveasKef")) {
        const char *obj = idArg(c, 0, env), *rid_ = idArg(c, 1, env);
        double sp = numArg(c->args.v[2], env);
        int ez = easeTypeAt(c, env, 3);
        KRoute *R = kRouteOf(rid_);
        if (!R) RT(c, "경로 '%s' 이(가) 없습니다 (kef.setObjKef([…], \"%s\", \"%s\"); 로 만듭니다)", rid_, obj, rid_);
        if (R->obj != obj) RT(c, "경로 '%s' 은(는) '%s' 에 묶여 있습니다 (받은 오브젝트: %s)", rid_, R->obj, obj);
        if (!(sp != 0) || !isfinite(sp)) RT(c->args.v[2], "빠르기는 0 이 아닌 수입니다 (음수 = 거꾸로)");
        const char *E[256];
        int V[256], nE, np = kPath(R, E, &nE, V);
        double tot = np ? KPS_[np - 1] : 0, s1 = sp > 0 ? tot : 0;
        if (c->args.n == 5) {
            const char *dst = idArg(c, 4, env);
            int f = 0;
            for (int i = 0; i < nE; i++)
                if (E[i] == dst) {
                    s1 = KPS_[V[i]];
                    f = 1;
                }
            if (!f) RT(c->args.v[4], "경로 '%s' 에 키프레임 '%s' 이(가) 없습니다", rid_, dst);
        }
        R->s0 = R->s;
        R->s1 = s1;
        R->t0 = perf_now();
        R->dur = fabs(s1 - R->s) / fabs(sp) * 1000;
        R->ease = ez;
        R->moving = 1;
        return S_OK;
    }
    if (IS("setAnim")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env);
        if (!*aid) RT(c, "애니메이션 id 가 비어 있습니다");
        KAnim *A = kAnimOf(aid);
        if (A && A->owner != obj)
            RT(c, "애니메이션 '%s' 은(는) 이미 '%s' 의 것입니다 (다른 오브젝트에 쓰려면 kef.copyAnimTo)", aid,
               A->owner);
        if (!strncmp(obj, "cam.", 4) && kCamIx(obj) < 0)
            RT(c->args.v[0],
               "카메라 '%s' 이(가) 없습니다 (YunMint: yun.setUpCam(); 뒤 \"cam.default\" · yun.setCam(\"%s\"); 로 만든 \"cam.이름\")",
               obj + 4, obj + 4);
        if (!A) {
            A = KGROW(KAN, nKAN);
            A->id = aid;
            A->owner = obj;
            A->speed = 1;
        }
        if (kCamIx(obj) >= 0) return S_OK; /* 카메라 애니메이션 = 틀 (rig) 없음 */
        kRigAdd(kRigOf(obj, 1, c), aid);
        return S_OK;
    }
    if (IS("setPoint")) {
        const char *pid = idArg(c, 0, env), *aid = idArg(c, 1, env);
        double ms = numArg(c->args.v[2], env);
        KAnim *A = kAnimOf(aid);
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다 — kef.setAnim(\"오브젝트\", \"%s\"); 을 먼저 씁니다", aid, aid);
        if (!(ms >= 0)) RT(c->args.v[2], "시각 (ms) 은 0 이상입니다");
        for (int i = 0; i < A->np; i++)
            if (A->pid[i] == pid) {
                A->pms[i] = ms;
                return S_OK;
            }
        A->pid = jb_realloc(A->pid, sizeof(char *) * (A->np + 1));
        A->pms = jb_realloc(A->pms, sizeof(double) * (A->np + 1));
        A->pid[A->np] = pid;
        A->pms[A->np++] = ms;
        return S_OK;
    }
    if (IS("setPointMovement")) {
        const char *part = idArg(c, 0, env), *L[2];
        int nl;
        kStrList(c->args.v[1], env, L, 2, &nl, c, 2);
        int ty = (int)numArg(c->args.v[2], env);
        KAnim *A = NULL;
        for (int i = nKAN - 1; i >= 0 && !A; i--)
            if (!isnan(kPointMs(&KAN[i], L[0])) && !isnan(kPointMs(&KAN[i], L[1]))) A = &KAN[i];
        if (!A)
            RT(c->args.v[1],
               "포인트 '%s' · '%s' 이(가) 같은 애니메이션에 없습니다 (kef.setPoint(\"id\", \"애님\", ms); 로 먼저 만듭니다)",
               L[0], L[1]);
        int cam = kCamIx(A->owner) >= 0;
        if (cam && part != A->owner)
            RT(c->args.v[0], "카메라 애니메이션 '%s' 의 파트는 \"%s\" 입니다 (받은 값: %s)", A->id, A->owner, part);
        if (cam && ty == 2 && c->args.n == 7) {
            const char *ax = idArg(c, 3, env);
            if (strlen(ax) != 1 || !strchr("XYZxyz", ax[0]))
                RT(c->args.v[3], "카메라 회전 축은 \"X\" (위아래) · \"Y\" (좌우) · \"Z\" (기울임) 입니다 (받은 값: %s)",
                   ax);
        }
        if (cam && !d3) RT(c, "카메라 애니메이션은 3D 장면 (obJector · YunMint) 에서 씁니다");
        if (!cam && !kPartObj(part)) { /* "모델.뼈" = glTF 뼈 */
            int nd = -1;
            Obj *so = d3 ? skPart(part, &nd) : NULL;
            if (so && nd < 0) {
                char b[700];
                skNames(so->m3->model->sk, 1, b, sizeof b);
                RT(c->args.v[0], "'%s' 에 '%s' 라는 뼈가 없습니다 (있는 뼈: %s)", so->id, strrchr(part, '.') + 1, b);
            }
            if (so && ty == 4)
                RT(c->args.v[2], "뼈는 관절을 중심으로 돌아 피벗 (type 4) 을 쓰지 않습니다 (파트 '%s')", part);
            if (so && ty == 5 && ikUp(so->m3->model->sk, nd) < 2)
                RT(c->args.v[0], "type 5 (뼈의 자리) 는 위에 뼈가 두 개 있어야 합니다 ('%s' 위에는 %d 개)", part,
                   ikUp(so->m3->model->sk, nd));
            if (so) skGet(so, c);
            else
                RT(c->args.v[0],
                   "파트 '%s' 의 오브젝트가 없습니다 (\"묶음.부분\" 꼴이면 '.' 뒤의 id · \"모델.뼈\" 꼴이면 glTF 뼈를 찾습니다)",
                   part);
        }
        if (ty < 1 || ty > 5)
            RT(c->args.v[2], "type 은 1 (위치) · 2 (회전) · 3 (크기) · 4 (피벗) · 5 (뼈의 자리) 입니다");
        if (ty == 5 && (cam || kPartObj(part)))
            RT(c->args.v[2], "type 5 (뼈의 자리) 는 \"모델.뼈\" 파트에만 씁니다 (받은 파트: %s)", part);
        KTrack *T = KGROW(A->tr, A->ntr);
        T->part = part;
        T->p1 = L[0];
        T->p2 = L[1];
        T->ty = ty;
        T->t1 = kPointMs(A, L[0]);
        T->t2 = kPointMs(A, L[1]);
        if (ty == 2) {
            if (c->args.n != 7) {
                A->ntr--;
                RT(c, "type 2 (회전) 는 \"축\", 각도, 라디안 bit, 이징 을 씁니다");
            }
            T->axis = idArg(c, 3, env);
            T->ang = numArg(c->args.v[4], env);
            if (numArg(c->args.v[5], env) != 0) T->ang /= D2R;
            T->ease = easeTypeAt(c, env, 6);
            if (strcmp(T->axis, "X") && strcmp(T->axis, "Y") && strcmp(T->axis, "Z") && strcmp(T->axis, "x") &&
                strcmp(T->axis, "y") && strcmp(T->axis, "z") && !kVecOf(T->axis)) {
                A->ntr--;
                RT(c->args.v[3], "축은 \"X\" · \"Y\" · \"Z\" 또는 kef.setVector 로 만든 벡터 id 입니다 (받은 값: %s)",
                   T->axis);
            }
        } else {
            if (c->args.n != 6) {
                A->ntr--;
                RT(c, "type %d 는 시작 · 끝 값과 이징을 씁니다", ty);
            }
            if (d3) {
                mat13(c->args.v[3], env, T->a);
                mat13(c->args.v[4], env, T->b);
            } else {
                mat12(c->args.v[3], env, T->a);
                mat12(c->args.v[4], env, T->b);
                if (ty == 3) T->a[2] = T->b[2] = 1;
            }
            T->ease = easeTypeAt(c, env, 5);
        }
        KRig *G = kRigOf(A->owner, 0, c);
        if (G) kPartOf(G, part);
        return S_OK;
    }
    if (IS("playAnim")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env);
        KAnim *A = kAnimOf(aid);
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid);
        int ci = kCamIx(obj);
        /* 카메라: 지금 자리 · 방향 · 배율이 쉼 틀 (돌림의 기준) · 다시 재생 = 처음부터 (빠르기가 음수면 끝에서) */
        if (ci >= 0) {
            if (A->owner != obj) RT(c, "애니메이션 '%s' 은(는) '%s' 의 것입니다", aid, A->owner);
            for (int i = 0; i < nKCI; i++)
                if (KCI[i].cam == obj) KCI[i].alive = 0;
            KCamI *I = KGROW(KCI, nKCI);
            Cam3 *k = ycam(ci);
            I->cam = obj;
            I->aid = aid;
            I->A = A;
            I->alive = 1;
            I->t = A->speed < 0 ? kAnimMax(A) : 0;
            I->last = NAN;
            memcpy(I->e0, k->eye, sizeof I->e0);
            lookAngles(k, I->a0);
            I->z0 = k->zoom;
            YUN[ci].mv = YUN[ci].rv = 0;
            YUN[ci].follow = NULL;
            if (A->speed >= 0)
                for (int p = 0; p < A->np; p++)
                    if (A->pms[p] == 0) kefEmit(obj, A->pid[p]);
            if (kefLast < 0) kefLast = perf_now();
            kCamStep(0);
            return S_OK;
        }
        KRig *G = kRigOf(obj, 0, c);
        if (!G || !kRigHas(G, aid))
            RT(c, "'%s' 은(는) 애니메이션 '%s' 을(를) 받지 않았습니다 (kef.setAnim · kef.copyAnimTo)", obj, aid);
        int dir = A->speed < 0 ? -1 : 1;
        /* 도는 중에 방향을 바꿔 다시 재생 = 그 자리에서 거꾸로 (처음으로 튀지 않음) */
        for (int i = 0; i < nKIN; i++)
            if (KIN[i].alive && KIN[i].rig == G && KIN[i].aid == A->id && !KIN[i].to && KIN[i].dir != dir) {
                KIN[i].dir = dir;
                if (kefLast < 0) kefLast = perf_now();
                return S_OK;
            }
        for (int i = 0; i < nKIN; i++)
            if (KIN[i].rig == G && KIN[i].aid == A->id) KIN[i].alive = 0;
        int w = 0;
        for (int i = 0; i < nKIN; i++)
            if (KIN[i].alive) KIN[w++] = KIN[i];
        nKIN = w;
        KInst *I = KGROW(KIN, nKIN);
        I->rig = G;
        I->A = A;
        I->aid = A->id;
        I->alive = 1;
        I->dir = dir;
        I->t = dir < 0 ? kAnimMax(A) : 0;
        kInstParts(I);
        if (dir > 0)
            for (int p = 0; p < A->np; p++)
                if (A->pms[p] == 0) kefEmit(G->id, A->pid[p]);
        if (kefLast < 0) kefLast = perf_now();
        return S_OK;
    }
    if (IS("stopAnim")) {
        const char *obj = idArg(c, 0, env);
        const char *aid = c->args.n == 2 ? idArg(c, 1, env) : NULL;
        /* .A 는 KAN 이 늘면 (realloc) 옛 주소 — id 로 */
        for (int i = 0; i < nKCI; i++)
            if (KCI[i].cam == obj && (!aid || KCI[i].aid == aid)) KCI[i].alive = 0;
        KRig *G = kRigOf(obj, 0, c);
        if (!G) return S_OK;
        int w = 0;
        for (int i = 0; i < nKIN; i++)
            if (!(KIN[i].rig == G && (!aid || KIN[i].aid == aid))) KIN[w++] = KIN[i];
        nKIN = w;
        skKefClear(obj_get(G->id));
        return S_OK;
    }
    if (IS("setSpeed")) {
        double sp = numArg(c->args.v[0], env);
        const char *id = idArg(c, 1, env);
        KAnim *A = kAnimOf(id);
        if (!isfinite(sp)) RT(c->args.v[0], "빠르기가 수가 아닙니다");
        if (A) {
            A->speed = sp;
            return S_OK;
        }
        for (int i = 0; i < nKSP; i++)
            if (KSP[i].id == id) {
                KSP[i].sp = sp;
                return S_OK;
            }
        KSpd *S = KGROW(KSP, nKSP);
        S->id = id;
        S->sp = sp;
        return S_OK;
    }
    if (IS("copyAnimTo")) {
        const char *aid = idArg(c, 0, env), *obj = idArg(c, 1, env);
        if (!kAnimOf(aid)) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid);
        kRigAdd(kRigOf(obj, 1, c), aid);
        return S_OK;
    }
    if (IS("setPose")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env);
        double ms = numArg(c->args.v[2], env);
        KAnim *A = kAnimOf(aid);
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid);
        KRig *G = kRigOf(obj, 0, c);
        if (!G || !kRigHas(G, aid)) RT(c, "'%s' 은(는) 애니메이션 '%s' 을(를) 받지 않았습니다", obj, aid);
        const char *pid = jb_in(c->asName);
        KPose *P = NULL;
        for (int i = 0; i < nKPS; i++)
            if (KPS[i].id == pid) P = &KPS[i];
        if (!P) {
            P = KGROW(KPS, nKPS);
            P->id = pid;
        }
        P->rig = G;
        P->n = 0;
        KInst tmp;
        memset(&tmp, 0, sizeof tmp);
        tmp.A = A;
        tmp.t = ms;
        kInstParts(&tmp);
        KPoseUD ud = {P};
        kEval(G, A, tmp.up, tmp.pt, tmp.nup, kPoseCB, &ud);
        free(tmp.up);
        free(tmp.pt);
        return S_OK;
    }
    if (IS("loadPose")) {
        const char *obj = idArg(c, 0, env), *pid = idArg(c, 1, env);
        double ms = tweenMs(c, env);
        KPose *P = NULL;
        for (int i = 0; i < nKPS; i++)
            if (KPS[i].id == pid) P = &KPS[i];
        if (!P) RT(c, "포즈 '%s' 이(가) 없습니다 (kef.setPose(…) as (\"%s\"); 로 만듭니다)", pid, pid);
        KRig *G = kRigOf(obj, 0, c);
        if (!G || G != P->rig) RT(c, "포즈 '%s' 은(는) '%s' 의 것입니다", pid, P->rig->id);
        kRigFollow(G);
        kRigMark(G);
        KInst *I = KGROW(KIN, nKIN);
        I->rig = G;
        I->to = P;
        I->alive = 1;
        I->pms = ms;
        I->pt0 = perf_now();
        I->fc = jb_alloc(sizeof(*I->fc) * (P->n + 1));
        I->fQ = jb_alloc(sizeof(*I->fQ) * (P->n + 1));
        I->fs = jb_alloc(sizeof(*I->fs) * (P->n + 1));
        for (int j = 0; j < P->n; j++) {
            Obj *o = obj_get(G->L[P->li[j]].id);
            double cw[3], Qw[9];
            if (o) {
                kGet(o, cw, Qw, I->fs[j]);
                kRestOf(G, cw, Qw, I->fc[j], I->fQ[j]);
            } else {
                memcpy(I->fc[j], P->c[j], sizeof(double) * 3);
                memcpy(I->fQ[j], P->Q[j], sizeof(double) * 9);
                memcpy(I->fs[j], P->s[j], sizeof(double) * 3);
            }
        }
        if (kefLast < 0) kefLast = perf_now();
        if (ms <= 0) kAnimStep(perf_now(), 0);
        return S_OK;
    }
    /* 모션 클리닝 켜기 / 끄기 — 원본 키는 그대로 · 재생 중이면 다음 프레임부터 */
    if (IS("setClearMotion") || IS("offClearMotion")) {
        const char *aid = idArg(c, 0, env);
        KAnim *A = kAnimOf(aid);
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다 — kef.setAnim(\"오브젝트\", \"%s\"); 을 먼저 씁니다", aid, aid);
        A->clean = IS("setClearMotion") ? KCLR : 0;
        for (int i = 0; i < nKCI; i++)
            if (KCI[i].aid == aid) KCI[i].last = NAN; /* 카메라: 멈춰 있어도 다시 씀 */
        return S_OK;
    }
    if (IS("setAnimAnchor")) {
        const char *obj = idArg(c, 0, env), *aid = idArg(c, 1, env), *part = idArg(c, 2, env);
        KAnim *A = kAnimOf(aid);
        (void)obj;
        if (!A) RT(c, "애니메이션 '%s' 이(가) 없습니다", aid);
        if (!kPartObj(part)) RT(c->args.v[2], "파트 '%s' 의 오브젝트가 없습니다", part);
        A->anchor = part;
        return S_OK;
    }
    if (IS("setBone")) {
        const char *a = idArg(c, 0, env), *b = idArg(c, 1, env);
        double k = c->args.n == 3 ? numArg(c->args.v[2], env) : 1;
        if (!(k >= 0 && k <= 1)) RT(c->args.v[2], "뼈 강도는 0 ~ 1 입니다 (1 = 안 구부러짐 · 0 = 뼈 없음)");
        if (a == b) RT(c, "뼈는 서로 다른 두 파트를 잇습니다");
        if (!kPartObj(a)) RT(c->args.v[0], "파트 '%s' 의 오브젝트가 없습니다", a);
        if (!kPartObj(b)) RT(c->args.v[1], "파트 '%s' 의 오브젝트가 없습니다", b);
        for (const char *p = a; p;) {
            double kk;
            p = kBoneParent(p, &kk);
            if (p == b) RT(c, "뼈가 고리를 이룹니다 (%s ↔ %s)", a, b);
        }
        for (int i = 0; i < nKBN; i++)
            if (KBN[i].b == b) {
                KBN[i].a = a;
                KBN[i].k = k;
                return S_OK;
            }
        KBone *B = KGROW(KBN, nKBN);
        B->a = a;
        B->b = b;
        B->k = k;
        return S_OK;
    }
    if (IS("setVector") || IS("setVectorBy") || IS("setVectorOf")) {
        double v[3] = {0, 0, 0};
        const char *vid;
        if (IS("setVector")) {
            if (d3) mat13(c->args.v[0], env, v);
            else mat12(c->args.v[0], env, v);
            vid = idArg(c, 1, env);
        } else if (IS("setVectorBy")) {
            const char *L[2];
            int nl;
            kStrList(c->args.v[0], env, L, 2, &nl, c, 2);
            double a[3], b[3];
            if (!kPt(L[0], a)) RT(c->args.v[0], "'%s' 이(가) 없습니다", L[0]);
            if (!kPt(L[1], b)) RT(c->args.v[0], "'%s' 이(가) 없습니다", L[1]);
            for (int q = 0; q < 3; q++) v[q] = b[q] - a[q];
            vid = idArg(c, 1, env);
        } else {
            const char *part = idArg(c, 0, env), *dir = idArg(c, 1, env);
            Obj *o = kPartObj(part);
            if (!o) RT(c->args.v[0], "파트 '%s' 의 오브젝트가 없습니다", part);
            int col = !strcmp(dir, "right") ? 0 : !strcmp(dir, "up") ? 1 : !strcmp(dir, "front") ? 2 : -1;
            if (col < 0) RT(c->args.v[1], "방향은 \"up\" · \"front\" · \"right\" 입니다 (받은 값: %s)", dir);
            double R[9];
            if (o->m3) rotMat(o->m3->rot, R);
            else kRz(o->angle, R);
            for (int q = 0; q < 3; q++) v[q] = R[q * 3 + col];
            vid = idArg(c, 2, env);
        }
        if (!(v[0] || v[1] || v[2])) RT(c, "벡터가 [0, 0, 0] 입니다");
        const char *part = IS("setVectorOf") ? idArg(c, 0, env) : NULL;
        int col = 0;
        if (part) {
            const char *dir = idArg(c, 1, env);
            col = !strcmp(dir, "right") ? 0 : !strcmp(dir, "up") ? 1 : 2;
        }
        KVec *K = NULL;
        for (int i = 0; i < nKV; i++)
            if (KV[i].id == vid) K = &KV[i];
        if (!K) {
            K = KGROW(KV, nKV);
            K->id = vid;
        }
        memcpy(K->v, v, sizeof v);
        K->part = part;
        K->col = col;
        return S_OK;
    }
    if (IS("outVector")) {
        const char *vid = idArg(c, 0, env);
        for (int i = 0; i < nKV; i++)
            if (KV[i].id == vid) {
                KV[i] = KV[--nKV];
                break;
            }
        return S_OK;
    }
    RT(c, "KefRame 에 '%s' 명령어가 없습니다", n);
    return S_OK;
}

#undef IS

/* Emulator · ModelList 가 경로를 그릴 때 (gfx_kef_paths): 경로마다 꺾은선 점 · 키프레임 자리 */
int gfx_kef_route_n(void) { return nKRT; }

/* Emulator 카메라 아이콘: YunMint 카메라 (없으면 0 · 메인 = CAM3) */
int gfx_yun_cams(double (*eye)[3], double (*at)[3], int *mainIx, int cap) {
    *mainIx = -1;
    if (!yunOn) return 0;
    int n = 0;
    for (int i = 0; i < nYun && n < cap; i++, n++) {
        Cam3 *k = ycam(i);
        memcpy(eye[n], k->eye, sizeof(double) * 3);
        memcpy(at[n], k->at, sizeof(double) * 3);
        if (i == yunMain) *mainIx = n;
    }
    return n;
}

/* 카메라 애니메이션 a 번째 (cam.*) 의 눈 자리 꺾은선 · 키프레임 자리 — 없으면 -1 */
int gfx_kef_cam_path(int a, double (*out)[3], int cap, double (*kf)[3], int kcap, int *nk) {
    int k = -1;
    KAnim *A = NULL;
    for (int i = 0; i < nKAN; i++)
        if (kCamIx(KAN[i].owner) >= 0 && ++k == a) {
            A = &KAN[i];
            break;
        }
    *nk = 0;
    if (!A) return -1;
    int has = 0;
    for (int i = 0; i < A->ntr; i++)
        if (A->tr[i].ty == 1) has = 1;
    if (!has) return 0;
    Cam3 *c = ycam(kCamIx(A->owner));
    double e0[3];
    memcpy(e0, c->eye, sizeof e0);
    for (int i = 0; i < nKCI; i++)
        if (KCI[i].alive && KCI[i].A == A) memcpy(e0, KCI[i].e0, sizeof e0);
    double mx = kAnimMax(A);
    int n = 0;
    for (int s = 0; s <= 64 && n < cap; s++) {
        double v[3];
        memcpy(v, e0, sizeof v);
        kTrackVal(A, A->owner, 1, mx * s / 64, v, 3);
        memcpy(out[n++], v, sizeof v);
    }
    for (int p = 0; p < A->np && *nk < kcap; p++) {
        double v[3];
        memcpy(v, e0, sizeof v);
        kTrackVal(A, A->owner, 1, A->pms[p], v, 3);
        memcpy(kf[(*nk)++], v, sizeof v);
    }
    return n;
}

int gfx_kef_route(int r, double (*out)[3], int cap, double (*kf)[3], int kcap, int *nk) {
    if (r < 0 || r >= nKRT) return 0;
    const char *E[256];
    int V[256], nE, n = kPath(&KRT[r], E, &nE, V);
    int m = n < cap ? n : cap;
    memcpy(out, KPP, sizeof(*KPP) * m);
    *nk = 0;
    for (int i = 0; i < nE && *nk < kcap; i++) {
        memcpy(kf[*nk], KPP[V[i]], sizeof(double) * 3);
        (*nk)++;
    }
    return m;
}
