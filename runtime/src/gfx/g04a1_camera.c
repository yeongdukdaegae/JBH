/* gfx/g04a1_camera.c — obJector: 카메라 · 회전 · 3D 자리
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* ---------- obJector (3D · 0.9.2) — DisPlayer 의 형제 (같이 못 씀) · 오브젝트 표는 같이 씀 (태그 · 귀속 코드 ·
 *   cloneObj · removeObj · obj.id.…)
 *   모델 = OK_M3D (위치 = pos[0..1] + m3->z · 크기 = scale[0..1] + m3->sz · 돌림 m3->rot (도 · Z → X → Y 차례)) · 면
 *     = OK_F3D 오브젝트 "id_k" (색 · 투명도 · 텍스쳐)
 *   그리기는 render.c 의 render3d (투영 · 뒷면 감추기 · 깊이 정렬 · 빛) · 2D 는 UI 로만 (born) */
Cam3 CAM3 = {{0, 2, 6}, {0, 0, 0}, 50, {-0.4, 1, 0.6}, 0.35, 1, 0, 30, 20, 6.5, 1};

int gfx_oje(void) { return (*skf(SCN) & 8) != 0; } /* 지금 장면이 3D (obJector) 장면인지 */

/* 그리기 범위 (oje.setRenderMode · setRenderDistance) · setExRender = 흐리게 시작하는 거리 (0 = 끔) */
int OJE_RMODE = 0;
double OJE_RDIST = 100;
double OJE_EXR = 0;
int OJE_AA = 0;
double OJE_FOCD, OJE_FOCB, OJE_MBLUR;
char OJE_FOCID[128];

Obj *gfx_obj(const char *id) { return obj_get(id); }

static void mat13(Node *a, Env *env, double *out) {
    Value v = ev(a, env);
    if (v.k != V_MAT || v.u.m->r != 1 || v.u.m->c != 3) {
        char *k = kind_txt(v);
        RT(a, "matrix[1, 3] 행렬 ([x, y, z]) 이 필요합니다 (받은 값: %s)", k);
    }
    out[0] = v.u.m->d[0];
    out[1] = v.u.m->d[1];
    out[2] = v.u.m->d[2];
    v_free(&v);
}

/* 숫자 몇 개 — 숫자 하나 · [a, b, …] 행렬 · 리스트 (setShape 의 값) */
static int numsArg(Node *a, Env *env, double *out, int max) {
    Value v = ev(a, env);
    int n = 0;
    if (v.k == V_NUM) out[n++] = v.u.n;
    else if (v.k == V_MAT) {
        for (int i = 0; i < v.u.m->r * v.u.m->c && n < max; i++) out[n++] = v.u.m->d[i];
    } else if (v.k == V_LIST) {
        for (int i = 0; i < v.u.l->n && n < max; i++) {
            if (v.u.l->items[i].k != V_NUM) {
                v_free(&v);
                RT(a, "값 리스트의 %d 번째가 숫자가 아닙니다", i + 1);
            }
            out[n++] = v.u.l->items[i].u.n;
        }
    } else {
        char *k = kind_txt(v);
        RT(a, "값은 숫자 · [숫자, …] 입니다 (받은 값: %s)", k);
    }
    v_free(&v);
    return n;
}

/* compound [[a, b, …], …] — 줄마다 k 개 (malloc · 줄 수 *n) */
static double *rowsArg(Node *a, Env *env, int k, int *n, const char *what) {
    Value v = ev(a, env);
    if (v.k == V_MAT && v.u.m->c == k) {
        double *o = malloc(sizeof(double) * k * (v.u.m->r ? v.u.m->r : 1));
        memcpy(o, v.u.m->d, sizeof(double) * k * v.u.m->r);
        *n = v.u.m->r;
        v_free(&v);
        return o;
    }
    if (v.k != V_LIST) {
        char *t = kind_txt(v);
        RT(a, "%s 의 compound ([[…], …]) 입니다 (받은 값: %s)", what, t);
    }
    double *o = malloc(sizeof(double) * k * (v.u.l->n ? v.u.l->n : 1));
    *n = v.u.l->n;
    for (int i = 0; i < v.u.l->n; i++) {
        Value *x = &v.u.l->items[i];
        if (x->k == V_MAT && x->u.m->r * x->u.m->c == k) {
            memcpy(o + i * k, x->u.m->d, sizeof(double) * k);
            continue;
        }
        if (x->k == V_LIST && x->u.l->n == k) {
            int ok = 1;
            for (int q = 0; q < k; q++) {
                if (x->u.l->items[q].k != V_NUM) ok = 0;
                else o[i * k + q] = x->u.l->items[q].u.n;
            }
            if (ok) continue;
        }
        free(o);
        v_free(&v);
        RT(a, "%s 입니다 — %d 번째가 숫자 %d 개가 아닙니다", what, i + 1, k);
    }
    v_free(&v);
    return o;
}

static void camOrbitK(Cam3 *k) {
    double y = k->yaw * D2R, p = k->pitch * D2R;
    k->eye[0] = k->at[0] + k->dist * cos(p) * sin(y);
    k->eye[1] = k->at[1] + k->dist * sin(p);
    k->eye[2] = k->at[2] + k->dist * cos(p) * cos(y);
}

static void camFromEyeK(Cam3 *k) {
    double dx = k->eye[0] - k->at[0], dy = k->eye[1] - k->at[1], dz = k->eye[2] - k->at[2],
           d = sqrt(dx * dx + dy * dy + dz * dz);
    if (d < 1e-9) d = 1e-9;
    k->dist = d;
    k->pitch = asin(fmax(-1, fmin(1, dy / d))) / D2R;
    k->yaw = atan2(dx, dz) / D2R;
}

static void camOrbitApply(void) { camOrbitK(&CAM3); }

/* 끌기 한계 (orbitLimit) · 보는 곳 트윈 (orbitTarget for ms) */
static double OL_D0 = 0, OL_D1 = 0, OL_P0 = -89, OL_P1 = 89;
static int OL_ON;

static void olClamp(Cam3 *k) {
    if (!OL_ON) return;
    if (OL_D1 > 0 && k->dist > OL_D1) k->dist = OL_D1;
    if (k->dist < OL_D0) k->dist = OL_D0;
    k->pitch = fmax(OL_P0, fmin(OL_P1, k->pitch));
}

static double OT_from[3], OT_to[3], OT_t0, OT_ms;
static int OT_on;
static void camFromEyeK(Cam3 *k);

/* 0 yaw · 1 pitch · 2 dist · 3..5 눈 · 6..8 보는 곳 · 9 배율 — 궤도가 아니어도 눈 · 보는 곳에서 계산 (CAM3 는 그대로)
 * */
double gfx_cam_val(int q) {
    Cam3 k = CAM3;
    if (!k.orbit) camFromEyeK(&k);
    switch (q) {
        case 0: return k.yaw;
        case 1: return k.pitch;
        case 2: return k.dist;
        case 3:
        case 4:
        case 5: return k.eye[q - 3];
        case 6:
        case 7:
        case 8: return k.at[q - 6];
        case 9: return k.zoom > 0 ? k.zoom : 1;
    }
    return 0;
}

static void camFromEye(void) { camFromEyeK(&CAM3); }

/* 이동 · 돌림 트윈 (ms) */
typedef struct {
    const char *id;
    int prop, ease;
    double from[3], to[3], start, ms;
} T3; /* prop 0 = 위치 · 1 = 돌림 */

static T3 *T3S;
static int nT3, capT3;
static int kBoneKids(Obj *o);
static void kBoneFollow(Obj *o, const double *p0, const double *r0, int depth);
static void rotMat(const double *rot, double *R);
static void rotEul(const double *R, double *rot);
static void mvR(const double *R, const double *v, double *o);
static void m9mul(const double *A, const double *B, double *O);

/* 3D 부모 (setParentOf · setChildOf) · 묶음 (setLink) — o 가 p0 · r0 에서 지금 자리로 옮겨진 만큼 자식 · 묶인 것을
 * 그대로 따라 옮김 */
static void m3Rigid(Obj *o, const double *p0, const double *r0, IdSet *seen, int depth) {
    if (depth > 64) return;
    double R0[9], R1[9], R0T[9], Rd[9], p1[3] = {o->pos[0], o->pos[1], o->m3->z};
    rotMat(r0, R0);
    rotMat(o->m3->rot, R1);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) R0T[i * 3 + j] = R0[j * 3 + i];
    m9mul(R1, R0T, Rd);
    IdSet *sets[2] = {setOf(&kids, o->id, 0), setOf(&links, o->id, 0)};
    for (int s = 0; s < 2; s++) {
        IdSet *ks = sets[s];
        if (!ks) continue;
        for (int i = 0; i < ks->n; i++) {
            Obj *c = obj_get(ks->v[i]);
            if (!c || c->kind != OK_M3D || !c->m3 || is_has(seen, c->id)) continue;
            if (s == 0 && c->parent != o->id) continue;
            is_add(seen, c->id);
            double cp0[3] = {c->pos[0], c->pos[1], c->m3->z}, cr0[3], d[3], e[3], Rc[9], Rn[9];
            memcpy(cr0, c->m3->rot, sizeof cr0);
            for (int q = 0; q < 3; q++) d[q] = cp0[q] - p0[q];
            mvR(Rd, d, e);
            c->pos[0] = p1[0] + e[0];
            c->pos[1] = p1[1] + e[1];
            c->m3->z = p1[2] + e[2];
            rotMat(c->m3->rot, Rc);
            m9mul(Rd, Rc, Rn);
            rotEul(Rn, c->m3->rot);
            if (kBoneKids(c)) kBoneFollow(c, cp0, cr0, 0);
            m3Rigid(c, cp0, cr0, seen, depth + 1);
        }
    }
}

/* 코드로 위치 · 돌림 (setObjPos · setRotation · rotateObj · 이징) — 뼈 자식 (kef.setBone) 이 관절 둘레로 따라옴 · 3D
 * 부모 자식 · 묶음도 따라옴 */
static void m3Set(Obj *o, int prop, const double *v) {
    double p0[3] = {o->pos[0], o->pos[1], o->m3->z}, r0[3];
    memcpy(r0, o->m3->rot, sizeof r0);
    if (prop == 0) {
        o->pos[0] = v[0];
        o->pos[1] = v[1];
        o->m3->z = v[2];
    } else memcpy(o->m3->rot, v, sizeof(double) * 3);
    if (kBoneKids(o)) kBoneFollow(o, p0, r0, 0);
    if (setOf(&kids, o->id, 0) || setOf(&links, o->id, 0)) {
        IdSet seen = {0};
        is_add(&seen, o->id);
        m3Rigid(o, p0, r0, &seen, 0);
        free(seen.v);
    }
}

static void t3Add(Obj *o, int prop, const double *to, double ms) {
    for (int i = 0; i < nT3; i++)
        if (T3S[i].id == o->id && T3S[i].prop == prop) T3S[i--] = T3S[--nT3];
    if (ms <= 0) {
        m3Set(o, prop, to);
        redraw();
        return;
    }
    if (nT3 == capT3) {
        capT3 = capT3 ? capT3 * 2 : 16;
        T3S = jb_realloc(T3S, sizeof(T3) * capT3);
    }
    T3 *t = &T3S[nT3++];
    t->id = o->id;
    t->prop = prop;
    t->ease = 0;
    t->start = perf_now();
    t->ms = ms;
    memcpy(t->to, to, sizeof t->to);
    if (prop == 0) {
        t->from[0] = o->pos[0];
        t->from[1] = o->pos[1];
        t->from[2] = o->m3->z;
    } else memcpy(t->from, o->m3->rot, sizeof t->from);
}

static void t3Step(void) {
    double now = perf_now();
    for (int i = 0; i < nT3; i++) {
        T3 *t = &T3S[i];
        Obj *o = obj_get(t->id);
        if (!o || o->kind != OK_M3D) {
            T3S[i--] = T3S[--nT3];
            continue;
        }
        double k = (now - t->start) / t->ms;
        if (k > 1) k = 1;
        if (t->ease && k < 1) k = jb_ease(t->ease, k);
        double v[3];
        for (int q = 0; q < 3; q++) v[q] = t->from[q] + (t->to[q] - t->from[q]) * k;
        m3Set(o, t->prop, v);
        redraw();
        if (k >= 1) T3S[i--] = T3S[--nT3];
    }
}

/* 화면을 누른 채 끌면 카메라가 가운데 (보는 곳) 를 돎 — 블렌더식 턴테이블 · 물체가 마우스를 따라 돎 */
static void otStep(void) { /* orbitTarget for ms — 보는 곳만 부드럽게 (ease out) · 각도 · 거리는 그대로 */
    if (!OT_on) return;
    double k = OT_ms > 0 ? (perf_now() - OT_t0) / OT_ms : 1;
    if (k >= 1) {
        k = 1;
        OT_on = 0;
    }
    double e = 1 - (1 - k) * (1 - k) * (1 - k);
    for (int q = 0; q < 3; q++) CAM3.at[q] = OT_from[q] + (OT_to[q] - OT_from[q]) * e;
    CAM3.orbit = 1;
    camOrbitApply();
    redraw();
}

static void ojeDrag(void) {
    static int held, pin, wOn;
    static double lx, ly, pd, lw;
    otStep();
    if (!CAM3.drag || !rd_is_open() || gfx_sld_held()) { /* 슬라이더를 끄는 동안에는 돌지 않음 */
        held = 0;
        pin = 0;
        wOn = 0;
        return;
    }
    if (CAM3.drag == 2) { /* 휠 · 두 손가락 오므리기 = 거리 (휠 값은 누적 → 지난 프레임과의 차) */
        double wn = in_wheel(), w = wOn ? wn - lw : 0;
        lw = wn;
        wOn = 1;
        if (w != 0) {
            if (!CAM3.orbit) {
                camFromEye();
                CAM3.orbit = 1;
            }
            CAM3.dist *= pow(0.9, w);
            if (CAM3.dist < 1e-3) CAM3.dist = 1e-3;
            olClamp(&CAM3);
            camOrbitApply();
            redraw();
        }
        double ax, ay, bx, by;
        if (in_touch(-1, NULL, NULL) >= 2 && in_touch(0, &ax, &ay) && in_touch(1, &bx, &by)) {
            double d = hypot(bx - ax, by - ay);
            if (pin && pd > 1 && d > 1) {
                if (!CAM3.orbit) {
                    camFromEye();
                    CAM3.orbit = 1;
                }
                CAM3.dist *= pd / d;
                if (CAM3.dist < 1e-3) CAM3.dist = 1e-3;
                olClamp(&CAM3);
                camOrbitApply();
                redraw();
            }
            pin = 1;
            pd = d;
            held = 0;
            return;
        }
        pin = 0;
    }
    if (!in_clicked(0)) {
        held = 0;
        return;
    }
    double mx, my;
    in_mouse(&mx, &my);
    if (held && (mx != lx || my != ly)) {
        CAM3.yaw -= (mx - lx) * 0.4;
        CAM3.pitch = fmax(-89, fmin(89, CAM3.pitch - (my - ly) * 0.4));
        CAM3.orbit = 1;
        olClamp(&CAM3);
        camOrbitApply();
        redraw();
    }
    held = 1;
    lx = mx;
    ly = my;
}

/* YunMint — obJector 의 3D 카메라 (SeongBin 과 같은 이름 + rotateCam · lookAt · setFov · orbit)
 *   followObj = 눈은 그대로 · 매 프레임 그 오브젝트의 피벗 (또는 KefRame 포인트) 을 봄 — followOut · 다른 것을 보면
 *     (lookAt · follow · rotateCam · orbit) 풀림
 *   메인 카메라 = CAM3 그 자체 (oje.setCamera · orbitCamera · orbitDrag 도 메인 카메라에) · 다른 카메라는 사본 · 빛 ·
 *     주변광 · 끌기는 카메라와 따로 (바꿔도 그대로) */
typedef struct {
    const char *name;
    Cam3 c;
    const char *follow, *look;
    double mf[3], mt[3], ms0, mms;
    int mv;
    double rf[3], rt[3], rs0, rms;
    int rv;
} Yun;

static Yun *YUN;
static int nYun, capYun, yunMain = -1, yunOn;

static Cam3 *ycam(int i) { return i == yunMain ? &CAM3 : &YUN[i].c; }

static void lookAngles(Cam3 *k, double *a) { /* 보는 방향의 [위아래, 좌우, 기울임] (도) */
    double f[3] = {k->at[0] - k->eye[0], k->at[1] - k->eye[1], k->at[2] - k->eye[2]},
           L = sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (L < 1e-9) L = 1e-9;
    a[0] = asin(fmax(-1, fmin(1, f[1] / L))) / D2R;
    a[1] = atan2(f[0], f[2]) / D2R;
    a[2] = k->roll;
}

static void lookSet(Cam3 *k, const double *a) {
    double f[3] = {k->at[0] - k->eye[0], k->at[1] - k->eye[1], k->at[2] - k->eye[2]},
           L = sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (L < 1e-9) L = 1;
    double p = fmax(-89.9, fmin(89.9, a[0])) * D2R, y = a[1] * D2R;
    k->at[0] = k->eye[0] + L * cos(p) * sin(y);
    k->at[1] = k->eye[1] + L * sin(p);
    k->at[2] = k->eye[2] + L * cos(p) * cos(y);
    k->roll = a[2];
    camFromEyeK(k);
}

static void rotMat(const double *rot, double *R);

/* 오브젝트의 피벗 (jook.setCenter · ModelList 피벗) — 면이면 그 모델 · KefRame 포인트는 그 자리 */
static int yunLookPt(const char *id, double *p) {
    Obj *t = obj_get(id);
    if (t && t->kind == OK_F3D && t->m3) t = obj_get(t->m3->owner);
    if (!t || t->kind != OK_M3D || !t->m3) return 0;
    double R[9],
        l[3] = {t->m3->boff[0] + t->m3->bcom[0], t->m3->boff[1] + t->m3->bcom[1], t->m3->boff[2] + t->m3->bcom[2]},
        w[3];
    rotMat(t->m3->rot, R);
    for (int a = 0; a < 3; a++) w[a] = R[a * 3] * l[0] + R[a * 3 + 1] * l[1] + R[a * 3 + 2] * l[2];
    p[0] = t->pos[0] + w[0];
    p[1] = t->pos[1] + w[1];
    p[2] = t->m3->z + w[2];
    return 1;
}

static int yunLook(Node *c, Env *env, int i, Node *a) { /* followObj ("id") · followOut (a = NULL) */
    Yun *y = &YUN[i];
    if (!a) {
        y->look = NULL;
        y->follow = NULL;
        return S_OK;
    }
    char *tid = strArg(a, env);
    Obj *g = objOf(tid, a);
    free(tid);
    if (g->kind != OK_M3D && g->kind != OK_F3D)
        RT(a, "followObj 는 3D 오브젝트 · 포인트만 봅니다 ('%s' 은(는) UI)", g->id);
    y->look = g->id;
    y->follow = NULL;
    y->rv = 0;
    (void)c;
    Cam3 *k = ycam(i);
    double at[3];
    if (yunLookPt(g->id, at)) {
        memcpy(k->at, at, sizeof at);
        camFromEyeK(k);
        if (i == yunMain) redraw();
    }
    return S_OK;
}

static void yunMoveTo(Cam3 *k, const double *e) {
    for (int q = 0; q < 3; q++) {
        k->at[q] += e[q] - k->eye[q];
        k->eye[q] = e[q];
    }
}

static void yunStep(void) {
    if (!yunOn) return;
    double now = perf_now();
    for (int i = 0; i < nYun; i++) {
        Yun *y = &YUN[i];
        Cam3 *k = ycam(i);
        int ch = 0;
        if (y->mv) {
            double t = (now - y->ms0) / y->mms;
            if (t > 1) t = 1;
            double e[3];
            for (int q = 0; q < 3; q++) e[q] = y->mf[q] + (y->mt[q] - y->mf[q]) * t;
            yunMoveTo(k, e);
            camFromEyeK(k);
            ch = 1;
            if (t >= 1) y->mv = 0;
        }
        if (y->rv) {
            double t = (now - y->rs0) / y->rms;
            if (t > 1) t = 1;
            double a[3];
            for (int q = 0; q < 3; q++) a[q] = y->rf[q] + (y->rt[q] - y->rf[q]) * t;
            lookSet(k, a);
            ch = 1;
            if (t >= 1) y->rv = 0;
        }
        if (y->follow) { /* 따라가기: 보는 곳 = 그 모델 · 눈은 같은 만큼 움직임 */
            Obj *t = obj_get(y->follow);
            if (t && t->kind == OK_F3D && t->m3) t = obj_get(t->m3->owner);
            if (t && t->kind == OK_M3D && t->m3) {
                double at[3] = {t->pos[0], t->pos[1], t->m3->z};
                if (at[0] != k->at[0] || at[1] != k->at[1] || at[2] != k->at[2]) {
                    for (int q = 0; q < 3; q++) {
                        k->eye[q] += at[q] - k->at[q];
                        k->at[q] = at[q];
                    }
                    ch = 1;
                }
            }
        }
        if (y->look) {
            double at[3];
            if (yunLookPt(y->look, at) && (at[0] != k->at[0] || at[1] != k->at[1] || at[2] != k->at[2])) {
                double d = 0;
                for (int q = 0; q < 3; q++) d += (at[q] - k->eye[q]) * (at[q] - k->eye[q]);
                if (d > 1e-12) {
                    memcpy(k->at, at, sizeof at);
                    camFromEyeK(k);
                    ch = 1;
                }
            }
        }
        if (ch && i == yunMain) redraw();
    }
}

/* optix — 빛 (obJector · DisPlayer 하위 · Use optix call opx;) · 옛 oje.setLight / setObjLight 는 그대로 (레거시) */
OpxSpark SPKS[SPARK_MAX];
int nSPKS;
OpxLaser LZR[LASER_MAX];
int nLZR;
double OPX_AIR = 0.4, OPX_AIRC[3] = {1, 1, 1}, OPX_WRAY;
Ptc PTCL[PTC_MAX];
int nPTCL;
VLine VLN[VLN_MAX];
int nVLN;

int gfx_vline_end(const VLine *L, int k, double *p) {
    Obj *o = obj_get(k ? L->b : L->a);
    if (!o) return 0;
    p[0] = o->pos[0];
    p[1] = o->pos[1];
    p[2] = o->m3 ? o->m3->z : 0;
    return 1;
}

char OGLOW_ID[OGLOW_MAX][64];
double OGLOW_S[OGLOW_MAX];
int nOGLOW;
static const char *imgPathOf(const char *s);
OpxL OPX[OPX_MAX];
int nOPX;
unsigned OPX_VER = 1;
int OPX_RT, OPX_PX, TRA_QLT, OPX_SHADER = 1, OPX_REFR = 1, OPX_BLOOM, OPX_AO, OPX_SHADOW, OPX_SHLV = 1, OPX_LSH,
                             OPX_BLEND, OPX_HDR, OPX_TONE;
double OPX_TR = 1, OPX_EXPO = 1, OPX_GOD, OPX_GI; /* OPX_GI = opx.setIndirect */

int gfx_obj_pos3(const char *id, double *p) {
    Obj *o = obj_get(jb_in(id));
    if (!o || !o->m3) return 0;
    p[0] = o->pos[0];
    p[1] = o->pos[1];
    p[2] = o->m3->z;
    return 1;
}

/* 2D (DisPlayer) 몫 — 3D 와 따로 · 장면마다 따로 (PIP 칸과 바깥이 섞이지 않게) · 자리는 p[0] · p[1] */
OpxSpark SPK2[SPARK_MAX];
int nSPK2, nOPX2;
OpxL OPX2[OPX_MAX];

int opx2scn(void) { return SCN; }

int *opx2f(int sc) {
    static int F[64][3], n;
    for (int i = 0; i < n; i++)
        if (F[i][2] == sc) return F[i];
    if (n >= 64) return F[63];
    F[n][2] = sc;
    F[n][0] = F[n][1] = 0;
    return F[n++];
}

/* 2D 의 방향 칸: [dx, dy] 또는 "오브젝트 id" */
static void opxDir2(Node *a, Env *env, double *d, char *aim, size_t cap) {
    Value v = ev(a, env);
    if (v.k == V_STR) {
        Obj *t = objOf(v.u.s, a);
        (void)t;
        snprintf(aim, cap, "%s", v.u.s);
    } else if (v.k == V_MAT && v.u.m->r == 1 && v.u.m->c == 2) {
        d[0] = v.u.m->d[0];
        d[1] = v.u.m->d[1];
        d[2] = 0;
        double l = hypot(d[0], d[1]);
        if (l < 1e-9) {
            v_free(&v);
            RT(a, "방향 [dx, dy] 가 0 입니다");
        }
        d[0] /= l;
        d[1] /= l;
    } else {
        char *k = kind_txt(v);
        RT(a, "2D 의 방향에는 [dx, dy] 나 오브젝트 id (문자열) 를 넣습니다 (받은 값: %s)", k);
    }
    v_free(&v);
}

static double opxAng(Node *a, Env *env) {
    double g = numArg(a, env);
    if (!(g > 0 && g < 180)) RT(a, "원뿔 각은 0 보다 크고 180 보다 작은 도입니다 (전체 각 · 받은 값: %g)", g);
    return g;
}

/* 2D 장면의 optix: 빛 · 불꽃 · 발광 · 섞기 · 블룸만 동작 · 나머지는 받기만 하고 아무 일도 하지 않음 */
static int opxCall2(Node *c, Env *env, const char *n) {
    Node **A = c->args.v;
    char cc[8];
    if (IS("setLight")) {
        if (nOPX2 >= OPX_MAX) RT(c, "optix 빛은 %d 개까지입니다 (opx.clearLights() 로 비울 수 있음)", OPX_MAX);
        OpxL L;
        memset(&L, 0, sizeof L);
        mat12(A[0], env, L.p);
        L.s = numArg(A[1], env);
        if (!(L.s > 0 && L.s <= 1000)) RT(A[1], "빛의 세기는 0 보다 크고 1000 이하입니다 (받은 값: %g)", L.s);
        colorArg(A[2], env, cc);
        hexRgb(cc, L.c);
        for (int q = 0; q < 3; q++) L.c[q] /= 255;
        if (c->args.n == 5) {
            opxDir2(A[3], env, L.d, L.aim, sizeof L.aim);
            L.ang = opxAng(A[4], env);
            L.spot = 1;
        }
        L.sc = SCN;
        OPX2[nOPX2++] = L;
        redraw();
        return S_OK;
    }
    if (IS("clearLights")) {
        int k = 0;
        for (int i = 0; i < nOPX2; i++)
            if (OPX2[i].sc != SCN) OPX2[k++] = OPX2[i];
        nOPX2 = k;
        redraw();
        return S_OK;
    }
    if (IS("setSpark")) {
        OpxSpark S;
        memset(&S, 0, sizeof S);
        mat12(A[0], env, S.p);
        int o = c->args.n == 8 ? 2 : 0;
        if (o) {
            opxDir2(A[1], env, S.d, S.aim, sizeof S.aim);
            S.dir = 1;
            S.ang = opxAng(A[2], env);
        }
        colorArg(A[1 + o], env, cc);
        hexRgb(cc, S.c);
        for (int q = 0; q < 3; q++) S.c[q] /= 255;
        S.rad = numArg(A[2 + o], env);
        if (!(S.rad > 0 && S.rad <= 1e5)) RT(A[2 + o], "불꽃 반지름은 0 보다 큽니다 (받은 값: %g)", S.rad);
        S.str = numArg(A[3 + o], env);
        if (!(S.str > 0 && S.str <= 1000)) RT(A[3 + o], "불꽃 세기는 0 보다 크고 1000 이하입니다 (받은 값: %g)", S.str);
        double g = numArg(A[4 + o], env), d = numArg(A[5 + o], env);
        if (!(g >= 0 && g <= 600000)) RT(A[4 + o], "켜지는 시간은 0 ~ 600000 ms 입니다 (받은 값: %g)", g);
        if (!(d >= 0 && d <= 600000)) RT(A[5 + o], "꺼지는 시간은 0 ~ 600000 ms 입니다 (받은 값: %g)", d);
        if (g + d < 1) RT(A[5 + o], "켜지는 시간 + 꺼지는 시간이 0 이면 보이지 않습니다");
        S.gen = (int)g;
        S.dem = (int)d;
        S.t0 = perf_now();
        if (nSPK2 >= SPARK_MAX) {
            memmove(SPK2, SPK2 + 1, sizeof(OpxSpark) * (SPARK_MAX - 1));
            nSPK2--;
        }
        S.sc = SCN;
        SPK2[nSPK2++] = S;
        redraw();
        return S_OK;
    }
    if (IS("setObjGlow")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        if (!o) return S_OK;
        double s = numArg(A[1], env);
        if (!(s >= -1 && s <= 1000))
            RT(A[1], "빛의 세기는 -1 ~ 1000 입니다 (0 보다 크면 둘레를 비춤 · 받은 값: %g)", s);
        o->lit = numArg(A[2], env) != 0;
        o->litS = s;
        redraw();
        return S_OK;
    }
    if (IS("setObjBlend")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        if (!o) return S_OK;
        o->bm = numArg(A[1], env) != 0 ? 1 : 0;
        redraw();
        return S_OK;
    }
    if (IS("setBlendMode") || IS("setBlentMode")) {
        int m = (int)numArg(A[0], env);
        if (m < 0 || m > 7) RT(c, "optix: 섞기 방식은 0 ~ 7 입니다 (지금 %d)", m);
        const char *id = c->args.n > 1 ? idArg(c, 1, env) : "";
        if (!id || !*id) {
            opx2f(SCN)[1] = m;
            redraw();
            return S_OK;
        }
        Obj *o = objOf(id, c);
        if (!o) return S_OK;
        o->bm = m ? m : 8;
        redraw();
        return S_OK;
    }
    if (IS("setBloom")) {
        opx2f(SCN)[0] = numArg(A[0], env) != 0;
        redraw();
        return S_OK;
    }
    /* 2D 에 해당하는 것이 없는 명령 = 값만 셈하고 끝 */
    for (int i = 0; i < c->args.n; i++) {
        Value v = ev(A[i], env);
        v_free(&v);
    }
    return S_OK;
}

int gfx_shown(Obj *o) { return !o->dead && !o->off && gfx_live(o); }
