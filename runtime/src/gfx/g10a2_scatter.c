/* g10a2_scatter.c — Terra 흩뿌리기 (나무 · 풀)
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- Terra 흩뿌리기 (나무 · 바위 · 덤불) — 하나하나가 보통 3D 모델 오브젝트 "<지형>_<종류>_<n>" (그림 · 누르기 ·
 *   obj.id.* 그대로)
 *   모델 = 기본 ("pine" · "oak" · "bush" · "rock") · 이미 있는 3D 모델 id (그 모양 · 크기 · 면 색 · 텍스쳐를 본뜸) ·
 *     모델 파일 · 자리 = 같은 seed 면 늘 같음
 *   규칙 (높이 · 경사 · 크기) 을 바꾸면 그 seed 로 다시 심음 · 콜라이더 = jook 폴리곤 몸 (0 없음 · 1 단순화 · 2 약한
 *     단순화 · 3 사실화 · 4 극사실화) */
typedef struct TerScat {
    const char *ter, *kind, *tmpl, *mname;
    Model3 *md;
    int builtin;
    double base[3], ymin, ymax, rad;
    /* pv = 함께 쓰는 면 (색 칸 SCB 개 · 칸마다 md->np 개) */
    int count, seed, col, serial, n, cap;
    double h0, h1, s0, s1, k0, k1;
    unsigned rs;
    const char **ids;
    Model3 *pmd;
    const char *pmn;
    Obj ***pv;
} TerScat;

static TerScat **TSC;
static int nTSC;

typedef struct {
    const char *ter;
    double x, z, r;
} TerClr; /* tra.clearArea 공터 — 흩뿌리기가 비워 둠 */

static TerClr *TCL;
static int nTCL;

static int scatInClr(const char *ter, double x, double z, double reach) {
    for (int i = 0; i < nTCL; i++)
        if (TCL[i].ter == ter) {
            double dx = x - TCL[i].x, dz = z - TCL[i].z, m = TCL[i].r + reach;
            if (dx * dx + dz * dz < m * m) return 1;
        }
    return 0;
}

static TerScat *scatOf(const char *ter, const char *kind) {
    for (int i = 0; i < nTSC; i++)
        if (TSC[i]->ter == ter && TSC[i]->kind == kind) return TSC[i];
    return NULL;
}

/* 직접 만든 나무 · 풀숲 (모델 파일 · 본뜬 모델) 도 기본 나무처럼: 멀면 그림 나무 (임포스터 · GPU 묶음) · 단계 바뀔 때
 *   섞기 — lod 를 자기 자신으로
 *   본뜬 모델은 면 색 · 텍스쳐가 면 오브젝트에 있어서, 그 색 · 그림을 부분에 옮긴 사본을 씀 (그림 나무를 구울 때 부분
 *     색 · texPath 를 봄) · JDH_NOSCATLOD=1 = 예전 */
static void scatLod(TerScat *S) {
    static int off = -1;
    if (off < 0) off = getenv("JDH_NOSCATLOD") != NULL;
    if (off || S->builtin || !S->md || S->md->lod) return;
    if (!S->tmpl) {
        S->md->lod = S->md;
        return;
    }
    Obj *t = obj_get(S->tmpl);
    if (!t || !t->m3) return;
    Model3 *cp = jb_alloc(sizeof(Model3));
    *cp = *S->md;
    cp->p = jb_alloc(sizeof(Part3) * (cp->np ? cp->np : 1));
    memcpy(cp->p, S->md->p, sizeof(Part3) * cp->np);
    cp->rad = 0;
    cp->bbN = 0;
    cp->bbV = NULL;
    cp->sky = NULL;
    cp->cvs = NULL;
    cp->ncvs = 0;
    cp->opl = NULL;
    cp->oplKey = 0;
    cp->vn = NULL;
    cp->uq = cp->uqS = cp->uqL = NULL;
    cp->cvBBv = 0;
    cp->relive = 0;
    cp->name = NULL;
    for (int k = 0; k < cp->np && k < t->m3->nf; k++) {
        Obj *g = obj_get(t->m3->fids[k]);
        if (!g) continue;
        snprintf(cp->p[k].color, sizeof cp->p[k].color, "%s", g->color);
        cp->p[k].texPath = g->hasTex && g->tex.path ? g->tex.path : NULL;
    }
    cp->lod = cp;
    S->md = cp;
}

/* tra.setPoliageMipmap("종류 또는 그림", 단계, "그림"): 멀어져 밉맵 단계가 그 이상이 되면 (GL 1 = 가로세로 1/2 · 기본
 * 그리기 = 흐린 단계) 지정한 그림으로 */
static const char *imgPathOf(const char *s) {
    const char *p = hm_get(&imgAlias, jb_in(s));
    if (p) return p;
    while (s[0] == '.' && s[1] == '/') s += 2;
    return jb_in(s);
}

static int scatMipCmd(Node *c, Env *env) {
    char *id = strArg(c->args.v[0], env);
    double lv = numArg(c->args.v[1], env);
    char *tx = strArg(c->args.v[2], env);
    if (!(lv >= 1 && lv <= 12)) {
        free(id);
        free(tx);
        RT(c->args.v[1], "밉맵 단계는 1 ~ 12 입니다 (받은 값: %g · 1 = 가로세로 1/2 크기부터)", lv);
    }
    const char *up = imgPathOf(tx);
    free(tx);
    if (!proj_file(up)) {
        char m[200];
        snprintf(m, sizeof m, "%s", up);
        free(id);
        RT(c->args.v[2], "그림 '%s' 이(가) 프로젝트에 없습니다", m);
    }
    ImgE *ue = imgOf(up, c->args.v[2]);
    if (ue->failed) {
        free(id);
        return S_OK;
    }
    Img *tg[64];
    int nt = 0;
    const char *kin = jb_in(id);
#define TG_ADD(I) \
    do { \
        Img *I_ = (I); \
        int d_ = 0; \
        for (int q_ = 0; q_ < nt; q_++) d_ |= tg[q_] == I_; \
        if (I_ && !d_ && nt < 64) tg[nt++] = I_; \
    } while (0)
    for (int i = 0; i < nTSC; i++) {
        TerScat *S = TSC[i];
        if (S->kind != kin || !S->md) continue;
        for (int k = 0; k < S->md->np; k++)
            if (S->md->p[k].texPath && proj_file(S->md->p[k].texPath)) TG_ADD(imgOf(S->md->p[k].texPath, c)->img);
        Obj *t = S->tmpl ? obj_get(S->tmpl) : NULL;
        if (t && t->m3)
            for (int k = 0; k < t->m3->nf; k++) {
                Obj *g = obj_get(t->m3->fids[k]);
                if (g && g->hasTex) TG_ADD((Img *)g->tex.ref);
            }
    }
    int scat = 0;
    for (int i = 0; i < nTSC; i++) scat |= TSC[i]->kind == kin;
    if (!nt && !scat) {
        const char *ip = imgPathOf(id);
        if (proj_file(ip)) TG_ADD(imgOf(ip, c->args.v[0])->img);
    }
#undef TG_ADD
    if (!nt) {
        char m[200];
        snprintf(m, sizeof m, "%s", id);
        free(id);
        RT(c->args.v[0],
           scat ? "흩뿌림 종류 '%s' 에 텍스쳐가 없습니다 (텍스쳐를 입힌 모델만 밉맵을 바꿀 수 있습니다)"
                : "'%s' 은(는) tra.addScatter 의 종류도 프로젝트 그림도 아닙니다",
           m);
    }
    free(id);
    for (int i = 0; i < nt; i++) rd_user_mip(tg[i], (int)lv, ue->img);
    redraw();
    return S_OK;
}

static unsigned scRnd(unsigned *s) {
    unsigned x = *s ? *s : 2463534242u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return *s = x;
}

static double scUni(unsigned *s) { return (scRnd(s) & 0xffffff) / 16777216.0; }

static void scatDelObj(const char *id) {
    Obj *o = obj_get(id);
    if (!o || o->kind != OK_M3D || !o->m3) return;
    for (int k = 0; k < o->m3->nf; k++) {
        Obj *f = obj_get(o->m3->fids[k]);
        if (f && f->kind == OK_F3D) {
            IdSet *fk = setOf(&kids, o->id, 0);
            if (fk) is_del(fk, f->id);
            obj_delete(f->id);
        }
    }
    if (o->m3->body == 4) gfx_poly_set(o, 0);
    hm_del(&kids, o->id);
    obj_delete(o->id);
}

static void scatClear(TerScat *S) {
    for (int i = 0; i < S->n; i++) scatDelObj(S->ids[i]);
    S->n = 0;
}

/* JDH_SCATFACE=1 (전 방식 · 비교용): 나무마다 면 색을 조금씩 (밝기 ±18% · 잎 색) */
static void scatTint(Obj *o, TerScat *S, unsigned *rs) {
    double k = 0.82 + 0.36 * scUni(rs), y = scUni(rs) - 0.5;
    for (int p = 0; p < o->m3->nf; p++) {
        Obj *f = obj_get(o->m3->fids[p]);
        if (!f || f->kind != OK_F3D) continue;
        double q[3];
        hexRgb(f->color, q);
        int leaf = S->md->np > 1 ? p == 1 : strcmp(S->mname, "rock") != 0;
        double r = q[0] * k * (leaf ? 1 + 0.38 * y : 1), g = q[1] * k * (leaf ? 1 + 0.06 * y : 1),
               b = q[2] * k * (leaf ? 1 - 0.3 * y : 1);
        snprintf(f->color, sizeof f->color, "#%02x%02x%02x", (int)fmin(255, r), (int)fmin(255, g), (int)fmin(255, b));
    }
}

static int JDH_SCATFACE = -1;
#define SCB_K 32
#define SCB_Y 16

/* 심은 나무의 면 — 나무마다 면 오브젝트 (Obj + M3 ≈ 1.4 KB) 를 만들지 않고, 색 칸 (밝기 32 × 잎 색 16) 마다 한 벌을
 * 만들어 함께 씀 */
static Obj **scatFaces(TerScat *S, int b, double k, double y, Node *c) {
    /* 모델이 바뀜 → 새 벌 (전 벌은 아직 남은 나무가 쓸 수 있어 둠) */
    if (S->pmd != S->md || S->pmn != S->mname) {
        S->pv = jb_calloc(sizeof(Obj **) * SCB_K * SCB_Y);
        S->pmd = S->md;
        S->pmn = S->mname;
    }
    if (S->pv[b]) return S->pv[b];
    Model3 *md = S->md;
    int np = md->np ? md->np : 1;
    Obj **v = jb_calloc(sizeof(Obj *) * np);
    for (int p = 0; p < md->np; p++) {
        char *t = jb_fmt("%s_%s_face%d_%d", S->ter, S->kind, b, p + 1);
        Obj *f = obj_new(jb_in(t), OK_F3D);
        free(t);
        f->m3 = jb_calloc(sizeof(M3));
        f->m3->part = p;
        f->m3->model = md;
        snprintf(f->color, sizeof f->color, "%s", md->p[p].color[0] ? md->p[p].color : "#ffffff");
        if (S->builtin) {
            double q[3];
            hexRgb(f->color, q);
            int leaf = md->np > 1 ? p == 1 : strcmp(S->mname, "rock") != 0;
            double r = q[0] * k * (leaf ? 1 + 0.38 * y : 1), g = q[1] * k * (leaf ? 1 + 0.06 * y : 1),
                   bb = q[2] * k * (leaf ? 1 - 0.3 * y : 1);
            snprintf(f->color, sizeof f->color, "#%02x%02x%02x", (int)fmin(255, r), (int)fmin(255, g),
                     (int)fmin(255, bb));
        }
        if (md->p[p].texPath && proj_file(md->p[p].texPath)) {
            ImgE *e = imgOf(md->p[p].texPath, c);
            f->hasTex = 1;
            f->tex.ref = e->img;
            f->tex.path = md->p[p].texPath;
            f->tex.tid = NULL;
            f->tex.x1 = 0;
            f->tex.y1 = 0;
            f->tex.x2 = e->w;
            f->tex.y2 = e->h;
        }
        v[p] = f;
    }
    return S->pv[b] = v;
}

static Obj *scatPut(Node *c, TerScat *S, Terra *T, double x, double z, double k, unsigned *rs) {
    double y, n[3];
    if (!ter_at(T, x, z, &y, n)) return NULL;
    double sc[3] = {S->base[0] * k, S->base[1] * k, S->base[2] * k}, H = (S->ymax - S->ymin) * fabs(sc[1]);
    double pos[3] = {x, y - S->ymin * sc[1] - 0.03 * H, z}; /* 밑동이 땅에 조금 묻힘 (비탈에서 뜨지 않게) */
    char *id = jb_fmt("%s_%s_%d", S->ter, S->kind, ++S->serial);
    const char *in = jb_in(id);
    free(id);
    if (obj_get(in)) scatDelObj(in);
    if (JDH_SCATFACE < 0) {
        const char *e = getenv("JDH_SCATFACE");
        JDH_SCATFACE = e && *e == '1';
    }
    MP_NOFACE = !S->tmpl && !JDH_SCATFACE;
    Obj *o = modelPut(in, S->md, pos, sc, "#ffffff", c);
    MP_NOFACE = 0;
    o->m3->rot[1] = scUni(rs) * 360;
    if (!strcmp(S->mname, "rock") && S->builtin) {
        o->m3->rot[0] = (scUni(rs) - 0.5) * 24;
        o->m3->rot[2] = (scUni(rs) - 0.5) * 24;
    }
    if (!o->m3->fids) { /* 함께 쓰는 면: 기본 모델은 색 칸 (전과 같은 난수 두 개) */
        int b = 0;
        double k = 1, y = 0;
        if (S->builtin) {
            double u1 = scUni(rs), u2 = scUni(rs);
            int kb = (int)(u1 * SCB_K), yb = (int)(u2 * SCB_Y);
            if (kb >= SCB_K) kb = SCB_K - 1;
            if (yb >= SCB_Y) yb = SCB_Y - 1;
            b = kb * SCB_Y + yb;
            k = 0.82 + 0.36 * (kb + 0.5) / SCB_K;
            y = (yb + 0.5) / SCB_Y - 0.5;
        }
        o->m3->vf = scatFaces(S, b, k, y, c);
        o->m3->nvf = S->md->np; /* 먼 모델은 부분이 더 많을 수 있어 개수를 같이 둠 */
    } else if (S->tmpl) { /* 본뜬 모델의 면 색 · 투명도 · 텍스쳐 */
        Obj *t = obj_get(S->tmpl);
        if (t && t->m3)
            for (int p = 0; p < o->m3->nf && p < t->m3->nf; p++) {
                Obj *f = obj_get(o->m3->fids[p]), *g = obj_get(t->m3->fids[p]);
                if (!f || !g) continue;
                strcpy(f->color, g->color);
                f->alpha = g->alpha;
                f->hasTex = g->hasTex;
                f->tex = g->tex;
                f->texRot = g->texRot;
            }
        /* 현실적인 나무 = 내장 텍스쳐 (terra/bark.png …) */
    } else if (S->builtin) {
        scatTint(o, S, rs);
        modelTex(o, S->md, S->mname, c);
    } else modelTex(o, S->md, S->mname, c);
    if (S->col) gfx_poly_set(o, S->col);
    if (S->n == S->cap) {
        S->cap = S->cap ? S->cap * 2 : 64;
        S->ids = jb_realloc(S->ids, sizeof(char *) * S->cap);
    }
    S->ids[S->n++] = in;
    return o;
}

/* 그 seed 로 처음부터 다시 심음 — 규칙 (높이 · 경사) 안 · 서로 겹치지 않게 (수평 반지름 × 크기) */
static void scatPlace(Node *c, TerScat *S, Terra *T) {
    scatClear(S);
    S->serial = 0;
    unsigned rs = (unsigned)S->seed * 2654435761u + 0x9e3779b9u;
    if (!rs) rs = 1;
    double(*pt)[3] = jb_alloc(sizeof(double) * 3 * (S->count ? S->count : 1));
    int np = 0, tries = S->count * 30 + 50;
    double hr = S->rad * fmax(fabs(S->base[0]), fabs(S->base[2]));
    while (np < S->count && tries-- > 0) {
        double x = T->lo[0] + scUni(&rs) * T->ext[0], z = T->lo[2] + scUni(&rs) * T->ext[2],
               k = S->k0 + (S->k1 - S->k0) * scUni(&rs), y, n[3];
        if (!ter_at(T, x, z, &y, n)) continue;
        double sl = acos(fmin(1, fmax(-1, n[1]))) * 180 / M_PI;
        if (y < S->h0 || y > S->h1 || sl < S->s0 || sl > S->s1) continue;
        /* 공터 (가지가 반쯤 걸치는 것까지 비움) */
        if (scatInClr(S->ter, x, z, k * hr * 0.5) || (T->hole && terHoleAt(T, x, z))) continue;
        int ok = 1;
        for (int i = 0; i < np && ok; i++) {
            double dx = pt[i][0] - x, dz = pt[i][1] - z, m = (pt[i][2] + k) * hr * 0.9;
            if (dx * dx + dz * dz < m * m) ok = 0;
        }
        if (!ok) continue;
        pt[np][0] = x;
        pt[np][1] = z;
        pt[np][2] = k;
        np++;
    }
    for (int i = 0; i < np; i++) scatPut(c, S, T, pt[i][0], pt[i][1], pt[i][2], &rs);
    free(pt);
    S->rs = rs ^ 0x5bd1e995u;
    redraw();
}

/* 모델 (기본 · 3D 모델 id · 모델 파일) 을 읽어 S 에 · mn 은 여기서 free */
static void scatModel(Node *c, Node *an, TerScat *S, char *mn) {
    /* id 는 jb_in 으로 (OIDX 는 같은 포인터로 찾음) — setMesh · setCube 등 직접 만든 모델도 본으로 */
    Obj *t = obj_get(jb_in(mn));
    if (t && t->kind == OK_F3D && t->m3) t = obj_get(t->m3->owner);
    S->tmpl = NULL;
    S->builtin = 0;
    S->base[0] = S->base[1] = S->base[2] = 1;
    if (t && t->kind == OK_M3D && t->m3 && t->m3->model && !t->ter && !t->gas && t->m3->model->nv) {
        S->md = t->m3->model;
        S->tmpl = t->id;
        S->base[0] = t->scale[0];
        S->base[1] = t->scale[1];
        S->base[2] = t->m3->sz;
    } else if ((S->md = m3_builtin(mn))) S->builtin = 1;
    else {
        const char *path = hm_get(&imgAlias, jb_in(mn));
        if (!path) {
            const char *q = mn;
            while (q[0] == '.' && q[1] == '/') q += 2;
            path = jb_in(q);
        }
        extern int jb_is_obj(const char *);
        if (!jb_is_obj(path)) {
            char m[200];
            snprintf(m, sizeof m, "%s", mn);
            free(mn);
            RT(an,
               "'%s' 은(는) 기본 모델 (\"pine\" · \"oak\" · \"bush\" · \"rock\" · \"realoak\" · \"realbirch\" · \"realpine\" · "
               "\"realbush\") · 3D 모델 id · 모델 파일 (.obj · .gltf · .glb · .stl · .ply) 이 아닙니다",
               m);
        }
        S->md = modelFile(c, an, path);
        mn = (free(mn), jb_strdup(path));
    }
    S->mname = jb_in(mn);
    free(mn);
    scatLod(S);
    S->ymin = 1e300;
    S->ymax = -1e300;
    S->rad = 0;
    for (int i = 0; i < S->md->nv; i++) {
        double *v = S->md->v[i];
        S->ymin = fmin(S->ymin, v[1]);
        S->ymax = fmax(S->ymax, v[1]);
        S->rad = fmax(S->rad, sqrt(v[0] * v[0] + v[2] * v[2]));
    }
    if (!(S->ymax >= S->ymin)) {
        S->ymin = S->ymax = 0;
    }
}

/* ---- 식물 — tra.setPoliage("id", "모델", [최소, 최대 크기], 콜라이더 0 ~ 4, 최대 경사) 로 종류를 정하고
 *   tra.setPoliagePoint([x, z], 평균 개수, 반지름, "id") 로 그 둘레에 심음 (지형 상관없이 · 그 자리를 덮는 지형마다
 *     흩뿌리기 종류 "id")
 *   평균 개수 = 절댓값 · 정수 부분 + 남은 몫의 확률로 하나 더 · 반지름 안 고르게 · 서로 겹치지 않게 · 경사 · 공터 ·
 *     동굴 구멍은 건너뜀 */
typedef struct {
    const char *id;
    char *mn;
    double k0, k1, smax;
    int col;
} PolDef;

static PolDef *POL;
static int nPOL;
static unsigned POL_RS = 0x2545f491u;

static PolDef *polOf(const char *id) {
    for (int i = 0; i < nPOL; i++)
        if (POL[i].id == id) return &POL[i];
    return NULL;
}

static int polCall(Node *c, Env *env, const char *n) {
    if (IS("setPoliage")) {
        char *id = strArg(c->args.v[0], env), *mn = strArg(c->args.v[1], env);
        double kr[2];
        mat12(c->args.v[2], env, kr);
        double col = numArg(c->args.v[3], env), sm = numArg(c->args.v[4], env);
        if (!*id || strchr(id, ' ') || strchr(id, '<') || strchr(id, '>')) {
            free(id);
            free(mn);
            RT(c->args.v[0], "식물 id 는 빈칸 · < > 없이 씁니다 (예: \"pine\")");
        }
        for (int a = 0; a < 2; a++)
            if (!(kr[a] > 0)) {
                free(id);
                free(mn);
                RT(c->args.v[2], "크기 배율은 0 보다 큽니다 (받은 값: %g)", kr[a]);
            }
        if (!(col >= 0 && col <= 4 && col == floor(col))) {
            free(id);
            free(mn);
            RT(c->args.v[3],
               "콜라이더 종류는 0 ~ 4 입니다 (0 없음 · 1 단순화 · 2 약한 단순화 · 3 사실화 · 4 극사실화 · 받은 값: %g)",
               col);
        }
        if (!(sm >= 0 && sm <= 90)) {
            free(id);
            free(mn);
            RT(c->args.v[4], "최대 경사는 0 ~ 90 (도) 입니다 (받은 값: %g)", sm);
        }
        TerScat tmp = {0};
        scatModel(c, c->args.v[1], &tmp, jb_strdup(mn)); /* 모델이 맞는지 먼저 봄 (틀리면 여기서 오류) */
        const char *in = jb_in(id);
        free(id);
        PolDef *P = polOf(in);
        if (!P) {
            POL = jb_realloc(POL, sizeof(PolDef) * (nPOL + 1));
            P = &POL[nPOL++];
            memset(P, 0, sizeof *P);
            P->id = in;
        }
        free(P->mn);
        P->mn = mn;
        P->k0 = fmin(kr[0], kr[1]);
        P->k1 = fmax(kr[0], kr[1]);
        P->col = (int)col;
        P->smax = sm;
        /* 이미 심은 것: 콜라이더 · 모델은 새로 심는 것부터 */
        for (int i = 0; i < nTSC; i++)
            if (TSC[i]->kind == in) {
                TerScat *S = TSC[i];
                S->col = P->col;
                for (int j = 0; j < S->n; j++) {
                    Obj *o = obj_get(S->ids[j]);
                    if (o && o->m3) gfx_poly_set(o, S->col);
                }
                scatModel(c, c->args.v[1], S, jb_strdup(mn));
                S->k0 = P->k0;
                S->k1 = P->k1;
                S->s1 = P->smax;
            }
        return S_OK;
    }
    double xz[2];
    mat12(c->args.v[0], env, xz);
    double av = fabs(numArg(c->args.v[1], env)), r = numArg(c->args.v[2], env);
    char *id = strArg(c->args.v[3], env);
    const char *in = jb_in(id);
    PolDef *P = polOf(in);
    if (!P) {
        char m[200];
        snprintf(m, sizeof m, "%s", id);
        free(id);
        RT(c->args.v[3], "식물 '%s' 이(가) 없습니다 (tra.setPoliage 로 먼저)", m);
    }
    free(id);
    if (!isfinite(av) || av > 5000) RT(c->args.v[1], "평균 개수는 0 ~ 5000 입니다 (받은 값: %g)", av);
    if (!(r >= 0)) RT(c->args.v[2], "반지름은 0 이상입니다 (받은 값: %g)", r);
    unsigned rs = POL_RS;
    int cnt = (int)floor(av);
    if (scUni(&rs) < av - floor(av)) cnt++;
    for (int q = 0, tries = cnt * 20 + 10; q < cnt && tries-- > 0;) {
        double a = scUni(&rs) * 2 * M_PI, d = r * sqrt(scUni(&rs)), x = xz[0] + cos(a) * d, z = xz[1] + sin(a) * d,
               k = P->k0 + (P->k1 - P->k0) * scUni(&rs), y, nn[3];
        Terra *T = NULL;
        for (int t = 0; t < nTERS && !T; t++)
            if (ter_at(TERS[t], x, z, &y, nn)) T = TERS[t];
        if (!T) continue;
        if (acos(fmin(1, fmax(-1, nn[1]))) * 180 / M_PI > P->smax || (T->hole && terHoleAt(T, x, z))) continue;
        TerScat *S = scatOf(T->id, in);
        if (!S) {
            S = jb_calloc(sizeof(TerScat));
            S->ter = T->id;
            S->kind = in;
            S->h0 = -1e300;
            S->h1 = 1e300;
            S->s0 = 0;
            S->s1 = P->smax;
            S->k0 = P->k0;
            S->k1 = P->k1;
            S->col = P->col;
            TSC = jb_realloc(TSC, sizeof(TerScat *) * (nTSC + 1));
            TSC[nTSC++] = S;
            scatModel(c, c->args.v[3], S, jb_strdup(P->mn));
        }
        double hr = S->rad * fmax(fabs(S->base[0]), fabs(S->base[2]));
        if (scatInClr(T->id, x, z, k * hr * 0.5)) continue;
        int ok = 1;
        for (int i = 0; i < S->n && ok; i++) {
            Obj *o = obj_get(S->ids[i]);
            if (!o || !o->m3) continue;
            double dx = o->pos[0] - x, dz = o->m3->z - z,
                   m = (fabs(o->scale[0]) / fmax(1e-9, fabs(S->base[0])) + k) * hr * 0.45;
            if (dx * dx + dz * dz < m * m) ok = 0;
        }
        if (!ok) continue;
        scatPut(c, S, T, x, z, k, &rs);
        q++;
    }
    POL_RS = rs ? rs : 1;
    redraw();
    return S_OK;
}

static int scatCall(Node *c, Env *env, const char *n, Terra *T) {
    if (IS("polyBrush")) { /* tra.polyBrush("지형", "오브젝트", "cut | fill | seat | stamp | set", [폭, 값], 부드러움, "곡선") — 오브젝트 모양으로 깎기 */
        char *oid = strArg(c->args.v[1], env), *ty = strArg(c->args.v[2], env), *es = strArg(c->args.v[5], env);
        const char *ID = jb_in(oid);
        free(oid);
        static const char *TY[] = {"cut", "fill", "seat", "stamp", "set"},
                          *EA[] = {"linear", "smooth", "in", "out", "round"};
        int t = -1, ea = -1;
        for (int k = 0; k < 5; k++)
            if (!strcmp(ty, TY[k])) t = k;
        for (int k = 0; k < 5; k++)
            if (!strcmp(es, EA[k])) ea = k;
        if (t < 0) {
            RT(c->args.v[2],
               "종류는 \"cut\" (파기) · \"fill\" (쌓기) · \"seat\" (앉히기) · \"stamp\" (찍기) · \"set\" (맞추기) 중 하나입니다 (받은 값: \"%s\")",
               ty);
        }
        if (ea < 0) {
            RT(c->args.v[5],
               "곡선은 \"linear\" · \"smooth\" · \"in\" · \"out\" · \"round\" 중 하나입니다 (받은 값: \"%s\")", es);
        }
        free(ty);
        free(es);
        double pv[2];
        mat12(c->args.v[3], env, pv);
        double sf = numArg(c->args.v[4], env);
        if (!(pv[0] >= 0 && pv[0] <= 10000)) RT(c->args.v[3], "[폭, 값] 의 폭은 0 이상입니다 (받은 값: %g)", pv[0]);
        if (!isfinite(pv[1])) RT(c->args.v[3], "[폭, 값] 의 값이 숫자가 아닙니다");
        if (!(sf >= 0 && sf <= 1)) RT(c->args.v[4], "부드러움은 0 (직각) ~ 1 (부드러움) 입니다 (받은 값: %g)", sf);
        Obj *o = obj_get(ID);
        if (!o || o->kind != OK_M3D || !o->m3 || !o->m3->model)
            RT(c->args.v[1], "'%s' 은(는) obJector 3D 오브젝트가 아닙니다", ID);
        M3 *m = o->m3;
        JPoly *P = jp_new_mesh(m->model);
        if (!P || P->nt <= 0) {
            jp_free(P);
            RT(c->args.v[1], "'%s' 에 삼각형이 없습니다", ID);
        }
        double pos[3] = {o->pos[0], o->pos[1], m->z}, sc[3] = {o->scale[0], o->scale[1], m->sz};
        jp_update(P, pos, m->rot, sc);
        /* 흩뿌린 것: 바뀌기 전 땅 높이를 기억 → 발자국 안은 지움 · 밖은 땅을 따라 옮김 */
        double bx0 = 1e300, bx1 = -1e300, bz0 = 1e300, bz1 = -1e300;
        for (int k = 0; k < P->nt; k++)
            for (int e = 0; e < 3; e++) {
                bx0 = fmin(bx0, P->t[k][3 * e]);
                bx1 = fmax(bx1, P->t[k][3 * e]);
                bz0 = fmin(bz0, P->t[k][3 * e + 2]);
                bz1 = fmax(bz1, P->t[k][3 * e + 2]);
            }
        double reach = pv[0] + 3 * fmax(T->dx, T->dz);
        int nS = 0, capS = 0;
        Obj **SO = NULL;
        double *SY = NULL;
        for (int s = 0; s < nTSC; s++) {
            TerScat *S = TSC[s];
            if (S->ter != T->id) continue;
            for (int i = 0; i < S->n; i++) {
                Obj *so = obj_get(S->ids[i]);
                if (!so || !so->m3) continue;
                double x = so->pos[0], z = so->m3->z;
                if (x < bx0 - reach || x > bx1 + reach || z < bz0 - reach || z > bz1 + reach) continue;
                if (nS == capS) {
                    capS = capS ? capS * 2 : 64;
                    SO = jb_realloc(SO, capS * sizeof *SO);
                    SY = jb_realloc(SY, capS * sizeof *SY);
                }
                double y = 0, nn[3];
                ter_at(T, x, z, &y, nn);
                SO[nS] = so;
                SY[nS++] = y;
            }
        }
        int box[4];
        unsigned char *mk = NULL;
        ter_poly_brush(T, (const double(*)[9])P->t, P->nt, t, pv[0], pv[1], sf, ea, box, &mk);
        jp_free(P);
        gfx_cave_terchanged(T, c);
        int W = box[2] - box[0] + 1;
        for (int i = 0; i < nS; i++) {
            Obj *so = SO[i];
            double x = so->pos[0], z = so->m3->z, y = 0, nn[3];
            int gi = (int)floor((x - T->lo[0]) / T->dx + 0.5) - box[0],
                gj = (int)floor((z - T->lo[2]) / T->dz + 0.5) - box[1];
            /* 발자국 안 → 아래에서 지움 */
            if (t != 3 && mk && gi >= 0 && gj >= 0 && gi < W && gj <= box[3] - box[1] && mk[(size_t)gj * W + gi]) {
                so->pos[0] = -1e7;
                continue;
            }
            ter_at(T, x, z, &y, nn);
            if (fabs(y - SY[i]) > 1e-9) {
                double np[3] = {x, so->pos[1] + y - SY[i], z};
                m3Set(so, 0, np);
            }
        }
        for (int s = 0; s < nTSC; s++) {
            TerScat *S = TSC[s];
            if (S->ter != T->id) continue;
            int w = 0;
            for (int i = 0; i < S->n; i++) {
                Obj *so = obj_get(S->ids[i]);
                if (so && so->pos[0] == -1e7) {
                    scatDelObj(S->ids[i]);
                    continue;
                }
                S->ids[w++] = S->ids[i];
            }
            S->n = w;
        }
        free(SO);
        free(SY);
        redraw();
        return S_OK;
    }
    const char *ter = T->id;
    if (IS("clearArea")) { /* 공터: 그 안의 흩뿌린 것 (모든 종류) 을 지우고 풀을 없앰 · 뒤에 다시 심어도 비워 둠 */
        double xz[2];
        mat12(c->args.v[1], env, xz);
        double r = numArg(c->args.v[2], env);
        if (!(r > 0)) RT(c->args.v[2], "반지름은 0 보다 큽니다 (받은 값: %g)", r);
        TCL = jb_realloc(TCL, sizeof(TerClr) * (nTCL + 1));
        TCL[nTCL++] = (TerClr){ter, xz[0], xz[1], r};
        for (int s = 0; s < nTSC; s++) {
            TerScat *S = TSC[s];
            if (S->ter != ter) continue;
            int w = 0;
            for (int i = 0; i < S->n; i++) {
                Obj *o = obj_get(S->ids[i]);
                double reach = o && o->m3 ? S->rad * fabs(o->scale[0]) * 0.5 : 0;
                if (o && o->m3 && scatInClr(ter, o->pos[0], o->m3->z, reach)) scatDelObj(S->ids[i]);
                else S->ids[w++] = S->ids[i];
            }
            S->n = w;
        }
        ter_grass_clear(T, xz[0], xz[1], r);
        T->gver++;
        redraw();
        return S_OK;
    }
    if (IS("addScatter")) {
        char *kind = strArg(c->args.v[1], env), *mn = strArg(c->args.v[2], env);
        double cnt = numArg(c->args.v[3], env), seed = numArg(c->args.v[4], env);
        if (!*kind || strchr(kind, ' ') || strchr(kind, '<') || strchr(kind, '>')) {
            free(kind);
            free(mn);
            RT(c->args.v[1], "종류 이름은 빈칸 · < > 없이 씁니다 (예: \"tree\")");
        }
        if (!(cnt >= 0 && cnt <= 5000)) {
            free(kind);
            free(mn);
            RT(c->args.v[3], "개수는 0 ~ 5000 입니다 (받은 값: %g)", cnt);
        }
        const char *kin = jb_in(kind);
        free(kind);
        TerScat *S = scatOf(ter, kin);
        if (!S) {
            S = jb_calloc(sizeof(TerScat));
            S->ter = ter;
            S->kind = kin;
            S->h0 = -1e300;
            S->h1 = 1e300;
            S->s0 = 0;
            S->s1 = 35;
            S->k0 = 0.8;
            S->k1 = 1.2;
            S->col = 1;
            TSC = jb_realloc(TSC, sizeof(TerScat *) * (nTSC + 1));
            TSC[nTSC++] = S;
        }
        scatModel(c, c->args.v[2], S, mn);
        S->count = (int)cnt;
        S->seed = (int)seed;
        scatPlace(c, S, T);
        return S_OK;
    }
    char *kind = strArg(c->args.v[1], env);
    TerScat *S = scatOf(ter, jb_in(kind));
    if (!S) {
        char m[200];
        snprintf(m, sizeof m, "%s", kind);
        free(kind);
        RT(c->args.v[1], "지형 '%s' 에 흩뿌린 '%s' 이(가) 없습니다 (tra.addScatter 로 먼저)", ter, m);
    }
    free(kind);
    if (IS("setScatterRule")) {
        double hr[2], sr[2], kr[2];
        mat12(c->args.v[2], env, hr);
        mat12(c->args.v[3], env, sr);
        mat12(c->args.v[4], env, kr);
        for (int a = 0; a < 2; a++)
            if (!(sr[a] >= 0 && sr[a] <= 90)) RT(c->args.v[3], "경사는 0 ~ 90 (도) 입니다 (받은 값: %g)", sr[a]);
        for (int a = 0; a < 2; a++)
            if (!(kr[a] > 0)) RT(c->args.v[4], "크기 배율은 0 보다 큽니다 (받은 값: %g)", kr[a]);
        S->h0 = fmin(hr[0], hr[1]);
        S->h1 = fmax(hr[0], hr[1]);
        S->s0 = fmin(sr[0], sr[1]);
        S->s1 = fmax(sr[0], sr[1]);
        S->k0 = fmin(kr[0], kr[1]);
        S->k1 = fmax(kr[0], kr[1]);
        scatPlace(c, S, T);
        return S_OK;
    }
    if (IS("setScatterCollider")) {
        double ty = numArg(c->args.v[2], env);
        if (!(ty >= 0 && ty <= 4 && ty == floor(ty)))
            RT(c->args.v[2],
               "콜라이더 종류는 0 ~ 4 입니다 (0 없음 · 1 단순화 · 2 약한 단순화 · 3 사실화 · 4 극사실화 · 받은 값: %g)",
               ty);
        S->col = (int)ty;
        for (int i = 0; i < S->n; i++) {
            Obj *o = obj_get(S->ids[i]);
            if (o && o->m3) gfx_poly_set(o, S->col);
        }
        return S_OK;
    }
    if (IS("plant")) {
        double xz[2];
        mat12(c->args.v[2], env, xz);
        if (xz[0] < T->lo[0] || xz[0] > T->lo[0] + T->ext[0] || xz[1] < T->lo[2] || xz[1] > T->lo[2] + T->ext[2])
            RT(c->args.v[2], "[%g, %g] 은(는) 지형 '%s' 밖입니다", xz[0], xz[1], ter);
        unsigned rs = S->rs ? S->rs : 1;
        scatPut(c, S, T, xz[0], xz[1], S->k0 + (S->k1 - S->k0) * scUni(&rs), &rs);
        S->rs = rs;
        redraw();
        return S_OK;
    }
    if (IS("clearScatter")) {
        scatClear(S);
        redraw();
        return S_OK;
    }
    return -1;
}
