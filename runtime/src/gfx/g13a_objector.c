/* gfx/g13a_objector.c — 글자 모으기 · obJector 명령 (ojeCall)
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
/* dis.saveAsSvg 의 글자 모으기 */
typedef struct {
    char *s;
    size_t n, cap;
} SvgB;

static void buf_ch(SvgB *b, char c) {
    if (b->n + 2 > b->cap) {
        b->cap = b->cap ? b->cap * 2 : 4096;
        b->s = jb_realloc(b->s, b->cap);
    }
    b->s[b->n++] = c;
    b->s[b->n] = 0;
}

static void buf_str(SvgB *b, const char *t) {
    while (*t) buf_ch(b, *t++);
}

static void buf_fmt(SvgB *b, const char *f, ...) {
    char tmp[512];
    va_list ap;
    va_start(ap, f);
    vsnprintf(tmp, sizeof tmp, f, ap);
    va_end(ap);
    buf_str(b, tmp);
}

/* dis.setParticle([x, y], "텍스쳐 id", [가로, 세로], 중력 bit, 개수, 힘, "#색") · oje.setParticle([x, y, z], "텍스쳐
 *   id", [가로, 세로, 깊이], …)
 *   한 자리에서 개수만큼 사방으로 (힘 = 처음 속도 · 단위/초 · 0.5 ~ 1 배로 흩음) · 중력 1 = 아래로 떨어짐 · 수명 0.8
 *     ~ 1.4 초 · 끝의 40 % 동안 흐려짐
 *   텍스쳐 id = mag.setasTexture 로 만든 이름 · "" = 기본 (부드러운 점) · 색 = 텍스쳐에 곱함 */
static unsigned PTC_RNG = 0x9e3779b9u;

static double ptcRnd(void) {
    PTC_RNG ^= PTC_RNG << 13;
    PTC_RNG ^= PTC_RNG >> 17;
    PTC_RNG ^= PTC_RNG << 5;
    return (PTC_RNG & 0xffffff) / 16777216.0;
}

static int ptcCmd(Node *c, Env *env, int dim) {
    double P[3] = {0, 0, 0}, S[3] = {1, 1, 1};
    if (dim == 3) {
        mat13(c->args.v[0], env, P);
        mat13(c->args.v[2], env, S);
    } else {
        mat12(c->args.v[0], env, P);
        mat12(c->args.v[2], env, S);
    }
    char *tid = strArg(c->args.v[1], env);
    int grav = numArg(c->args.v[3], env) != 0, col = numArg(c->args.v[4], env) != 0;
    double cn = numArg(c->args.v[5], env), force = numArg(c->args.v[6], env);
    char cc[8];
    colorArg(c->args.v[7], env, cc);
    double q3[3];
    hexRgb(cc, q3);
    int r = (int)q3[0], g = (int)q3[1], b = (int)q3[2];
    if (!(cn >= 0)) RT(c->args.v[5], "입자 개수는 0 이상이어야 합니다 (받은 값 %g)", cn);
    void *img = NULL;
    float uv[4] = {0, 0, 1, 1};
    if (*tid) {
        TexDef *d = hm_get(&texDefs, jb_in(tid));
        if (!d)
            RT(c->args.v[1], "'%s' 은(는) 텍스쳐 이름이 아닙니다 (mag.setasTexture 로 만든 이름 · 기본 점은 \"\")",
               tid);
        ImgE *e = imgOf(d->path, c);
        img = e->img;
        if (e->w > 0 && e->h > 0) {
            uv[0] = (float)(fmin(d->x1, d->x2) / e->w);
            uv[1] = (float)(fmin(d->y1, d->y2) / e->h);
            uv[2] = (float)(fmax(d->x1, d->x2) / e->w);
            uv[3] = (float)(fmax(d->y1, d->y2) / e->h);
        }
    }
    int n = (int)cn;
    if (n > PTC_MAX) n = PTC_MAX;
    /* 가득 차면 아무거나 바꿈 */
    for (int i = 0; i < n; i++) {
        Ptc *q;
        if (nPTCL < PTC_MAX) q = &PTCL[nPTCL++];
        else q = &PTCL[(int)(ptcRnd() * PTC_MAX) % PTC_MAX];
        double d[3];
        if (dim == 3) {
            double z = ptcRnd() * 2 - 1, a = ptcRnd() * 6.283185307, rr = sqrt(fmax(0, 1 - z * z));
            d[0] = rr * cos(a);
            d[1] = z;
            d[2] = rr * sin(a);
        } else {
            double a = ptcRnd() * 6.283185307;
            d[0] = cos(a);
            d[1] = sin(a);
            d[2] = 0;
        }
        double sp = force * (0.5 + 0.5 * ptcRnd());
        for (int k = 0; k < 3; k++) {
            q->p[k] = (float)P[k];
            q->v[k] = (float)(d[k] * sp);
        }
        q->age = 0;
        q->life = (float)(0.8 + 0.6 * ptcRnd());
        q->s[0] = (float)S[0];
        q->s[1] = (float)S[1];
        memcpy(q->uv, uv, sizeof uv);
        q->c[0] = (unsigned char)r;
        q->c[1] = (unsigned char)g;
        q->c[2] = (unsigned char)b;
        q->dim = (unsigned char)dim;
        q->grav = (unsigned char)grav;
        q->col = (unsigned char)col;
        q->img = img;
    }
    free(tid);
    redraw();
    return S_OK;
}

static int ojeCall(Node *c, Env *env, const char *n) {
    if (IS("setParticle")) return ptcCmd(c, env, 3);
    if (fogCmd(c, env, n, 3)) return S_OK;
    if (IS("setCube")) {
        needObj(c);
        double pos[3], size[3];
        mat13(c->args.v[0], env, pos);
        mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env);
        char color[8];
        colorArg(c->args.v[3], env, color);
        modelPut(id, m3_cube(), pos, size, color, c);
        return S_OK;
    }
    if (IS("setSphere") || IS("setPlane")) {
        needObj(c);
        double pos[3], size[3];
        mat13(c->args.v[0], env, pos);
        mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env);
        char color[8];
        colorArg(c->args.v[3], env, color);
        static Model3 *sph;
        if (!sph) sph = m3_sphere(32); /* 32 칸 — 가까이서도 테두리가 둥글게 */
        if (IS("setPlane")) size[1] = 1;
        modelPut(id, IS("setSphere") ? sph : m3_plane(), pos, size, color, c);
        /* 공은 기본으로 부드러운 음영 (면이 보이지 않게) */
        if (IS("setSphere")) {
            Obj *o = obj_get(jb_in(id));
            if (o && o->m3 && !o->m3->smo) o->m3->smo = 1;
        }
        return S_OK;
    }
    if (IS("setPanel")) { /* 판 (양면 · 부분 1 앞 · 2 뒤) — 두 점이 마주 보는 꼭짓점인 직사각형
                                 · 앞 (id_1) = 1점이 왼아래 · 2점이 오른위로 보이는 쪽 · 그림은 그 쪽에서 바로 (위 =
                                   1점 → 2점 쪽)
                                 · [x, y, z] 둘: y 가 다르면 선 판 (가로 = 아랫변 (x1, z1) → (x2, z2) · 높이 y1 ~ y2 ·
                                   1점이 위면 판이 뒤집힘) · y 가 같으면 누운 판 (가로 = x · 세로 = z)
                                 · [x, y] 둘 (예전 꼴): Z 가 같은 [x, y, z] 둘과 같음 · Z 는 0 (같은 id 를 다시 만들면
                                   지금 Z 그대로) */
        needObj(c);
        double a[3] = {0}, b[3] = {0};
        int dim[2];
        for (int i = 0; i < 2; i++) {
            Value v = ev(c->args.v[i], env);
            double *o = i ? b : a;
            if (v.k != V_MAT || v.u.m->r != 1 || (v.u.m->c != 2 && v.u.m->c != 3)) {
                char *k = kind_txt(v);
                RT(c->args.v[i], "setPanel 의 %d번째 값은 꼭짓점 [x, y, z] (또는 [x, y]) 입니다 (받은 값: %s)", i + 1,
                   k);
            }
            dim[i] = v.u.m->c;
            for (int q = 0; q < dim[i]; q++) o[q] = v.u.m->d[q];
            v_free(&v);
        }
        if (dim[0] != dim[1])
            RT(c->args.v[1], "setPanel 의 두 꼭짓점은 같은 꼴 ([x, y, z] 둘 또는 [x, y] 둘) 이어야 합니다");
        const char *id = idArg(c, 2, env);
        char color[8];
        colorArg(c->args.v[3], env, color);
        if (dim[0] == 2) {
            Obj *old = obj_get(id);
            a[2] = b[2] = old && old->kind == OK_M3D && old->m3 ? old->m3->z : 0;
        }
        double dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2],
               pos[3] = {(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2}, size[3] = {1, 1, 1};
        double r[3], u[3]; /* 판의 오른쪽 · 위 (앞에서 볼 때) — 2점 - 1점 = 가로 · r + 세로 · u (둘 다 양수) */
        if (fabs(dy) > 1e-12) {
            double w = sqrt(dx * dx + dz * dz);
            if (!(w > 1e-12))
                RT(c, "패널의 가로가 0 입니다 (두 꼭짓점의 x · z 가 같음 — 선 판은 x 나 z 가 달라야 합니다)");
            r[0] = dx / w;
            r[1] = 0;
            r[2] = dz / w;
            u[0] = 0;
            u[1] = dy > 0 ? 1 : -1;
            u[2] = 0;
            size[0] = w;
            size[1] = fabs(dy);
        } else {
            if (!(fabs(dx) > 1e-12) || !(fabs(dz) > 1e-12))
                RT(c, dim[0] == 2
                          ? "패널의 가로 · 세로가 0 입니다 (꼭짓점이 한 줄 위에 있음)"
                          : "패널의 가로 · 세로가 0 입니다 (두 꼭짓점의 y 가 같으면 x 와 z 가 모두 달라야 합니다)");
            r[0] = dx > 0 ? 1 : -1;
            r[1] = 0;
            r[2] = 0;
            u[0] = 0;
            u[1] = 0;
            u[2] = dz > 0 ? 1 : -1;
            size[0] = fabs(dx);
            size[1] = fabs(dz);
        }
        /* 앞 = 오른쪽 × 위 (보는 사람 쪽) */
        double n[3] = {r[1] * u[2] - r[2] * u[1], r[2] * u[0] - r[0] * u[2], r[0] * u[1] - r[1] * u[0]}, R[9], rot[3];
        for (int q = 0; q < 3; q++) {
            R[q * 3] = r[q];
            R[q * 3 + 1] = u[q];
            R[q * 3 + 2] = n[q];
        }
        rotEul(R, rot);
        for (int q = 0; q < 3; q++)
            if (fabs(rot[q]) < 1e-9) rot[q] = 0;
        modelPut(id, m3_panel(NULL, 0), pos, size, color, c);
        Obj *o = obj_get(id);
        if (o && o->kind == OK_M3D && o->m3) {
            memcpy(o->m3->rot, rot, sizeof rot);
            for (int i = 0; i < nT3; i++)
                if (T3S[i].id == o->id && T3S[i].prop == 1) T3S[i--] = T3S[--nT3];
            redraw();
        }
        return S_OK;
    }
    /* 꼭짓점 3 · 4 개 (dis.setObjPlg 처럼 · XY · 앞 +Z · 양면) · 높이 Z 는 0 (같은 id 를 다시 만들면 지금 Z 그대로)
     * */
    if (IS("setPolyPanel")) {
        needObj(c);
        int nv = c->args.n - 2;
        double vs[4][2] = {{0}};
        for (int i = 0; i < nv; i++) mat12(c->args.v[i], env, vs[i]);
        const char *id = idArg(c, nv, env);
        char color[8];
        colorArg(c->args.v[nv + 1], env, color);
        double x0 = vs[0][0], x1 = x0, y0 = vs[0][1], y1 = y0;
        for (int i = 1; i < nv; i++) {
            x0 = fmin(x0, vs[i][0]);
            x1 = fmax(x1, vs[i][0]);
            y0 = fmin(y0, vs[i][1]);
            y1 = fmax(y1, vs[i][1]);
        }
        double w = x1 - x0, h = y1 - y0;
        if (!(w > 0) || !(h > 0)) RT(c, "패널의 가로 · 세로가 0 입니다 (꼭짓점이 한 줄 위에 있음)");
        Obj *old = obj_get(id);
        double pos[3] = {(x0 + x1) / 2, (y0 + y1) / 2, old && old->kind == OK_M3D && old->m3 ? old->m3->z : 0},
               size[3] = {w, h, 1};
        double p[4][2];
        for (int i = 0; i < nv; i++) {
            p[i][0] = (vs[i][0] - pos[0]) / w;
            p[i][1] = (vs[i][1] - pos[1]) / h;
        }
        modelPut(id, m3_panel((const double(*)[2])p, nv), pos, size, color, c);
        return S_OK;
    }
    if (IS("setMesh")) { /* oje.setMesh([위치], [크기], "id", 꼭짓점, 면, 색) — 면마다 부분 (id_k) */
        needObj(c);
        double pos[3], size[3];
        mat13(c->args.v[0], env, pos);
        mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env);
        Value vv = ev(c->args.v[3], env), ff = ev(c->args.v[4], env);
        char color[8];
        colorArg(c->args.v[5], env, color);
        Obj *old = obj_get(id);
        char err[200];
        extern Model3 *m3_mesh(Value verts, Value faces, char *err, int en);
        Model3 *md = m3_mesh(vv, ff, err, sizeof err);
        v_free(&vv);
        v_free(&ff);
        if (!md) RT(c, "setMesh: %s", err);
        (void)old;
        modelPut(id, md, pos, size, color, c);
        return S_OK;
    }
    /* 부드러운 모델링 — 도형 · 회전체 · 메타볼 · 면 (runtime/src/shapes.h · ModelList 미리보기와 같은 코드) · 기본 =
     * 부드러운 음영 (oje.setSmooth("id", -1) = 평평) */
    if (IS("setShape")) { /* oje.setShape([위치], [크기], "id", "도형", [값…], 색) */
        needObj(c);
        double pos[3], size[3], prm[4];
        mat13(c->args.v[0], env, pos);
        mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env);
        char *kind = strArg(c->args.v[3], env);
        int np = numsArg(c->args.v[4], env, prm, 4);
        char color[8];
        colorArg(c->args.v[5], env, color);
        char err[300];
        Model3 *md = m3_shape(kind, prm, np, err, sizeof err);
        if (!md) RT(c->args.v[3], "%s", err);
        Obj *o = modelPut(id, md, pos, size, color, c);
        o->m3->smo = 1;
        o->m3->base = NULL;
        return S_OK;
    }
    if (IS("setText") && c->args.n == 6 && c->args.v[0]->hasDims &&
        c->args.v[0]->dims[1] ==
            3) { /* oje.setText([x, y, z], "글자", "id", 크기, 두께, 색) — 글꼴 외곽선을 두께만큼 돌출 · 앞 id_1 · 뒤 id_2 · 옆 id_3 */
        const char *id = idArg(c, 2, env);
        if (!*id) RT(c->args.v[2], "글자 오브젝트 id 가 비어 있습니다");
        double pos[3];
        mat13(c->args.v[0], env, pos);
        char *text = strArg(c->args.v[1], env);
        double sz = numArg(c->args.v[3], env), th = numArg(c->args.v[4], env);
        char color[8];
        colorArg(c->args.v[5], env, color);
        if (!(sz > 0)) {
            free(text);
            RT(c->args.v[3], "글자 크기는 0 보다 커야 합니다");
        }
        if (!(th > 0)) {
            free(text);
            RT(c->args.v[4], "3D 글자 두께는 0 보다 커야 합니다");
        }
        if (!*text) {
            free(text);
            RT(c->args.v[1], "3D 글자가 비어 있습니다");
        }

        enum { PX = 96 };

        int W, H;
        float *mk = rd_text_mask(text, PX, &W, &H);
        free(text);
        if (!mk) RT(c->args.v[1], "글자 모양을 만들지 못했습니다 (글꼴이 없거나 너무 김)");
        Model3 *md = m3_text3d(mk, W, H, sz / PX, th);
        free(mk);
        if (!md || !md->np) RT(c->args.v[1], "글자 모양을 만들지 못했습니다 (그릴 글자가 없음)");
        double size[3] = {1, 1, 1};
        Obj *o = modelPut(id, md, pos, size, color, c);
        o->m3->base = NULL;
        return S_OK;
    }
    if (IS("setExtrude")) {
        needObj(c); /* 외곽선 · 구멍들 · 두께 → 앞 id_1 · 뒤 id_2 · 옆 id_3 */
        double pos[3], size[3];
        mat13(c->args.v[0], env, pos);
        mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env);
        int n0 = 0;
        double *ol = rowsArg(c->args.v[3], env, 2, &n0, "외곽선 점은 [x, y]");
        if (n0 < 3) {
            free(ol);
            RT(c, "외곽선 점은 3 개 이상이어야 합니다 (받은 수: %d)", n0);
        }
        Value hv = ev(c->args.v[4], env);
        int nh = 0;
        if (hv.k == V_LIST) nh = hv.u.l->n;
        else if (!(hv.k == V_MAT && hv.u.m->r * hv.u.m->c == 0)) {
            char *t = kind_txt(hv);
            free(ol);
            v_free(&hv);
            RT(c, "구멍들은 [[[x, y], …], …] 처럼 구멍마다 점 목록입니다 (없으면 []) (받은 값: %s)", t);
        }
        int nl = 1 + nh, *lo = malloc(sizeof(int) * nl), *ln = malloc(sizeof(int) * nl), np = n0, cap = n0 + 16;
        double(*P)[2] = malloc(sizeof(double) * 2 * cap);
        memcpy(P, ol, sizeof(double) * 2 * n0);
        free(ol);
        lo[0] = 0;
        ln[0] = n0;
        for (int h = 0; h < nh; h++) {
            Value *x = &hv.u.l->items[h];
            int k = 0;
            double *q = NULL;
            if (x->k == V_MAT && x->u.m->c == 2) {
                k = x->u.m->r;
                q = malloc(sizeof(double) * 2 * (k ? k : 1));
                memcpy(q, x->u.m->d, sizeof(double) * 2 * k);
            } else if (x->k == V_LIST) {
                k = x->u.l->n;
                q = malloc(sizeof(double) * 2 * (k ? k : 1));
                for (int j = 0; j < k; j++) {
                    Value *y = &x->u.l->items[j];
                    if (y->k == V_MAT && y->u.m->r * y->u.m->c == 2) {
                        q[j * 2] = y->u.m->d[0];
                        q[j * 2 + 1] = y->u.m->d[1];
                    } else if (y->k == V_LIST && y->u.l->n == 2 && y->u.l->items[0].k == V_NUM &&
                               y->u.l->items[1].k == V_NUM) {
                        q[j * 2] = y->u.l->items[0].u.n;
                        q[j * 2 + 1] = y->u.l->items[1].u.n;
                    } else {
                        free(q);
                        free(P);
                        free(lo);
                        free(ln);
                        v_free(&hv);
                        RT(c, "구멍 %d 의 %d 번째 점이 [x, y] 가 아닙니다", h + 1, j + 1);
                    }
                }
            } else {
                free(P);
                free(lo);
                free(ln);
                v_free(&hv);
                RT(c, "구멍 %d 은(는) [[x, y], …] 점 목록이어야 합니다", h + 1);
            }
            if (k < 3) {
                free(q);
                free(P);
                free(lo);
                free(ln);
                v_free(&hv);
                RT(c, "구멍 %d 의 점은 3 개 이상이어야 합니다 (받은 수: %d)", h + 1, k);
            }
            if (np + k > cap) {
                cap = (np + k) * 2;
                P = realloc(P, sizeof(double) * 2 * cap);
            }
            memcpy(P + np, q, sizeof(double) * 2 * k);
            free(q);
            lo[1 + h] = np;
            ln[1 + h] = k;
            np += k;
        }
        v_free(&hv);
        double d = numArg(c->args.v[5], env);
        if (!(d > 0)) {
            free(P);
            free(lo);
            free(ln);
            RT(c, "두께는 0 보다 커야 합니다 (받은 값: %g)", d);
        }
        char color[8];
        colorArg(c->args.v[6], env, color);
        Model3 *md = m3_extrude((const double(*)[2])P, np, lo, ln, nl, d);
        free(P);
        free(lo);
        free(ln);
        Obj *o = modelPut(id, md, pos, size, color, c);
        o->m3->smo = 1;
        o->m3->base = NULL;
        return S_OK;
    }
    if (IS("setLathe")) { /* oje.setLathe([위치], [크기], "id", [[반지름, 높이], …], 둘레 칸, 색) */
        needObj(c);
        double pos[3], size[3];
        mat13(c->args.v[0], env, pos);
        mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env);
        int n = 0;
        double *pr = rowsArg(c->args.v[3], env, 2, &n, "옆모양 점은 [반지름, 높이]");
        int seg = (int)numArg(c->args.v[4], env);
        char color[8];
        colorArg(c->args.v[5], env, color);
        if (n < 2) {
            free(pr);
            RT(c->args.v[3], "옆모양 점은 2 개 이상입니다 ([[반지름, 높이], …])");
        }
        if (seg < 3 || seg > 128) {
            free(pr);
            RT(c->args.v[4], "둘레 칸 수는 3 ~ 128 입니다 (받은 값: %d)", seg);
        }
        Model3 *md = m3_lathe((const double(*)[2])pr, n, seg);
        free(pr);
        Obj *o = modelPut(id, md, pos, size, color, c);
        o->m3->smo = 1;
        o->m3->base = NULL;
        return S_OK;
    }
    if (IS("setBlob")) { /* oje.setBlob([위치], [크기], "id", [[x, y, z, 반지름], …], 촘촘함, 색) — 반지름이 음수면 그 자리를 파냄 */
        needObj(c);
        double pos[3], size[3];
        mat13(c->args.v[0], env, pos);
        mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env);
        int n = 0;
        double *bl = rowsArg(c->args.v[3], env, 4, &n, "메타볼은 [x, y, z, 반지름]");
        int res = (int)numArg(c->args.v[4], env);
        char color[8];
        colorArg(c->args.v[5], env, color);
        if (n < 1) {
            free(bl);
            RT(c->args.v[3], "메타볼이 없습니다 ([[x, y, z, 반지름], …])");
        }
        if (res < 6 || res > 96) {
            free(bl);
            RT(c->args.v[4], "촘촘함은 6 ~ 96 입니다 (받은 값: %d)", res);
        }
        Model3 *md = m3_blob((const double(*)[4])bl, n, res);
        free(bl);
        if (!md->nv) RT(c->args.v[3], "메타볼 면이 없습니다 (반지름이 모두 음수이거나 0)");
        /* 같은 id 의 메타볼을 다시 만들면 (애니메이션) 예전 모델 자리에 내용만 바꿔 넣음 — 프레임마다 메모리가 쌓이지
         * 않음 */
        {
            Obj *ex = obj_get(id);
            extern void m3_refill(Model3 * dst, Model3 * src);
            if (ex && ex->kind == OK_M3D && ex->m3 && !ex->m3->grp) {
                Model3 *old = ex->m3->base ? ex->m3->base : ex->m3->model;
                if (old && old->relive) {
                    m3_refill(old, md);
                    md = old;
                }
            }
        }
        Obj *o = modelPut(id, md, pos, size, color, c);
        o->m3->smo = 1;
        o->m3->base = NULL;
        return S_OK;
    }
    if (IS("setSurface")) { /* oje.setSurface([위치], [크기], "id", 꼭짓점, 면 (3 개 이상), 색) — 부분 하나 (id_1) · 부드러운 음영 */
        needObj(c);
        double pos[3], size[3];
        mat13(c->args.v[0], env, pos);
        mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env);
        Value vv = ev(c->args.v[3], env), ff = ev(c->args.v[4], env);
        char color[8];
        colorArg(c->args.v[5], env, color);
        char err[200];
        extern Model3 *m3_surface(Value verts, Value faces, char *err, int en);
        Model3 *md = m3_surface(vv, ff, err, sizeof err);
        v_free(&vv);
        v_free(&ff);
        if (!md) RT(c, "setSurface: %s", err);
        Obj *o = modelPut(id, md, pos, size, color, c);
        o->m3->smo = 1;
        o->m3->base = NULL;
        return S_OK;
    }
    if (IS("setFaceCurve")) { /* oje.setFaceCurve("id", 면, 높이, 이징) — 면 (1 부터 · 0 = 모든 면) 을 바깥 (음수 = 안) 으로 부풀림 · 이징 = moveEase 번호 0 ~ 6 (곡선 모양) · 겹쳐 부를 수 있음 · setSmooth 와 차례 상관없음 */
        Obj *o = modelOf(c, env);
        M3 *m = o->m3;
        int face = (int)numArg(c->args.v[1], env);
        double h = numArg(c->args.v[2], env);
        int ease = (int)numArg(c->args.v[3], env);
        if (ease < 0 || ease > 6) RT(c->args.v[3], "이징은 0 ~ 6 입니다 (moveEase 와 같음 · 받은 값: %d)", ease);
        if (m->grp || !m->model) RT(c, "'%s' 은(는) 모양이 없습니다 (묶음은 부분마다)", o->id);
        if (!m->cbase) m->cbase = m->base ? m->base : m->model;
        float *nl = jb_alloc(sizeof(float) * 3 * (m->ncv + 1));
        if (m->ncv) memcpy(nl, m->cvl, sizeof(float) * 3 * m->ncv);
        nl[m->ncv * 3] = (float)face;
        nl[m->ncv * 3 + 1] = (float)h;
        nl[m->ncv * 3 + 2] = (float)ease;
        if (m->smo < 1) m->smo = 1; /* 곡면은 부드러운 음영으로 (평평이었으면) */
        int nf = 0;
        if (!curveRebuild(m, nl, m->ncv + 1, &nf)) {
            free(nl);
            RT(c->args.v[1], "'%s' 의 면은 1 ~ %d 입니다 (0 = 모든 면 · 받은 값: %d)", o->id, nf, face);
        }
        m->cvl = nl;
        m->ncv++;
        redraw();
        return S_OK;
    }
    if (IS("setSmooth")) { /* oje.setSmooth("id", 단계) — -1 = 평평 · 0 = 부드러운 음영 · 1 ~ 4 = 세분화 (둥글게 · 한 단계마다 면 4 배) */
        Obj *o = modelOf(c, env);
        M3 *m = o->m3;
        int lv = (int)numArg(c->args.v[1], env);
        if (lv < -1 || lv > 4)
            RT(c->args.v[1], "단계는 -1 (평평) · 0 (부드러운 음영) · 1 ~ 4 (세분화) 입니다 (받은 값: %d)", lv);
        if (m->grp || !m->model) RT(c, "'%s' 은(는) 모양이 없습니다 (묶음은 부분마다)", o->id);
        /* 면 곡선이 있으면 그 바탕부터 다시 (세분화하면 거친 곡선 → 둥근 혹) */
        if (m->ncv) {
            m->smo = lv + 1;
            curveRebuild(m, m->cvl, m->ncv, NULL);
            redraw();
            return S_OK;
        }
        Model3 *base = m->base ? m->base : m->model;
        if (lv <= 0) {
            m->model = base;
            m->base = NULL;
        } else {
            Model3 *sm = m3_smooth(base, lv);
            m->base = base;
            m->model = sm;
        }
        m->smo = lv + 1;
        redraw();
        return S_OK;
    }
    if (skCmd(c, env, n)) return S_OK;
    if (IS("setModel")) { /* oje.setModel([위치], [크기], "id", "모델") — 모델 = mag.importFile 로 붙인 이름 또는 프로젝트의 모델 경로 (.obj · .gltf · .glb · .stl · .ply) */
        needObj(c);
        double pos[3], size[3];
        mat13(c->args.v[0], env, pos);
        mat13(c->args.v[1], env, size);
        const char *id = idArg(c, 2, env);
        char *nm = strArg(c->args.v[3], env);
        const char *path = hm_get(&imgAlias, jb_in(nm));
        if (!path) {
            const char *q = nm;
            while (q[0] == '.' && q[1] == '/') q += 2;
            path = jb_in(q);
        }
        extern int jb_is_obj(const char *);
        if (!jb_is_obj(path))
            RT(c->args.v[3],
               "'%s' 은(는) 3D 모델 (.obj · .gltf · .glb · .stl · .ply) 이 아닙니다 — mag.importFile(\"모델.glb\") "
               "save as (\"%s\"); 로 이름을 붙이거나 모델 파일 경로를 씁니다",
               nm, nm);
        Model3 *md = modelFile(c, c->args.v[3], path);
        free(nm);
        Obj *no = modelPut(id, md, pos, size, "#ffffff", c);
        modelTex(no, md, path, c);
        return S_OK;
    }
    if (IS("setCamera")) {
        mat13(c->args.v[0], env, CAM3.eye);
        mat13(c->args.v[1], env, CAM3.at);
        camFromEye();
        CAM3.orbit = 0;
        redraw();
        return S_OK;
    }
    if (IS("setFov")) {
        double f = numArg(c->args.v[0], env);
        if (!(f >= 5 && f <= 170)) RT(c->args.v[0], "시야각은 5 ~ 170 도입니다");
        CAM3.fov = f;
        redraw();
        return S_OK;
    }
    if (IS("orbitCamera")) {
        CAM3.yaw = numArg(c->args.v[0], env);
        CAM3.pitch = fmax(-89, fmin(89, numArg(c->args.v[1], env)));
        double d = numArg(c->args.v[2], env);
        if (!(d > 0)) RT(c->args.v[2], "거리는 0 보다 커야 합니다");
        CAM3.dist = d;
        CAM3.orbit = 1;
        camOrbitApply();
        redraw();
        return S_OK;
    }
    /* 1 = 끌기 · 2 = 끌기 + 휠 · 두 손가락 거리 */
    if (IS("orbitDrag")) {
        double v = evn(c->args.v[0], env);
        CAM3.drag = v >= 1.5 ? 2 : v != 0;
        if (CAM3.drag && !CAM3.orbit) {
            camFromEye();
            CAM3.orbit = 1;
        }
        return S_OK;
    }
    if (IS("orbitTarget")) { /* 각도 · 거리는 그대로 두고 보는 곳만 (for ms = 부드럽게) */
        double p[3];
        mat13(c->args.v[0], env, p);
        if (!CAM3.orbit) {
            camFromEye();
            CAM3.orbit = 1;
        }
        double ms = c->forExpr ? numArg(c->forExpr, env) : 0;
        if (ms < 0) RT(c->forExpr, "이동 시간은 0 이상이어야 합니다");
        if (ms <= 0) {
            OT_on = 0;
            for (int q = 0; q < 3; q++) CAM3.at[q] = p[q];
            camOrbitApply();
            redraw();
            return S_OK;
        }
        for (int q = 0; q < 3; q++) {
            OT_from[q] = CAM3.at[q];
            OT_to[q] = p[q];
        }
        OT_t0 = perf_now();
        OT_ms = ms;
        OT_on = 1;
        return S_OK;
    }
    if (IS("orbitLimit")) { /* 끌기 · 휠의 한계 — 거리 [최소, 최대] (최대 0 = 없음) · 고도 [최소, 최대] (도) */
        double d0 = numArg(c->args.v[0], env), d1 = numArg(c->args.v[1], env), p0 = numArg(c->args.v[2], env),
               p1 = numArg(c->args.v[3], env);
        if (d0 < 0 || (d1 > 0 && d1 < d0)) RT(c, "거리 한계는 0 ≤ 최소 ≤ 최대 입니다 (최대 0 = 한계 없음)");
        if (p0 > p1) RT(c, "고도 한계는 최소 ≤ 최대 입니다");
        OL_D0 = d0;
        OL_D1 = d1;
        OL_P0 = fmax(-89, p0);
        OL_P1 = fmin(89, p1);
        OL_ON = 1;
        if (CAM3.orbit) {
            olClamp(&CAM3);
            camOrbitApply();
            redraw();
        }
        return S_OK;
    }
    if (IS("setLight") &&
        c->args.n == 3) { /* oje.setLight("id", 세기, 색) = 그 오브젝트 (모델 · 면) 자체의 발광 · 0 = 끔 */
        Obj *o = objOf(idArg(c, 0, env), c);
        if (!o->m3 || (o->kind != OK_M3D && o->kind != OK_F3D))
            RT(c, "'%s' 은(는) 3D 오브젝트가 아닙니다 (setLight 의 발광은 3D 모델 · 면만)", o->id);
        double k = numArg(c->args.v[1], env);
        if (!(k >= 0)) RT(c->args.v[1], "발광 세기는 0 이상입니다 (0 = 끔)");
        char cc[8];
        colorArg(c->args.v[2], env, cc);
        double r, g, b, q[3];
        hexRgb(cc, q);
        r = q[0];
        g = q[1];
        b = q[2];
        o->m3->glow = k;
        o->m3->glowC[0] = r / 255.0;
        o->m3->glowC[1] = g / 255.0;
        o->m3->glowC[2] = b / 255.0;
        redraw();
        return S_OK;
    }
    if (IS("setObjLight")) { /* oje.setObjLight("id", 세기, 색) = 그 오브젝트가 광원 (점광 · 따라 움직임 · 4 단위에서 절반 · 0 = 끔) — 면이면 그 모델 */
        Obj *o = objOf(idArg(c, 0, env), c);
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (o->kind != OK_M3D || !o->m3)
            RT(c, "'%s' 은(는) 3D 오브젝트가 아닙니다 (광원은 3D 모델 · setPoint 마커만)", o->id);
        double k = numArg(c->args.v[1], env);
        if (!(k >= 0)) RT(c->args.v[1], "빛의 세기는 0 이상입니다 (0 = 끔)");
        char cc[8];
        colorArg(c->args.v[2], env, cc);
        double r, g, b, q[3];
        hexRgb(cc, q);
        r = q[0];
        g = q[1];
        b = q[2];
        o->m3->lightK = k;
        o->m3->lightC[0] = r / 255.0;
        o->m3->lightC[1] = g / 255.0;
        o->m3->lightC[2] = b / 255.0;
        redraw();
        return S_OK;
    }
    if (IS("setPoint")) { /* oje.setPoint("id", [x, y, z]) = 보이지 않는 점 마커 (위치만 · 다시 쓰면 옮김 · follow · lookAt · setObjLight 에 씀) */
        const char *id = idArg(c, 0, env);
        double p[3];
        mat13(c->args.v[1], env, p);
        if (!*id) RT(c, "오브젝트 id 가 비어 있습니다");
        if (strchr(id, '<') || strchr(id, '>')) RT(c, "id 에 < > 는 쓸 수 없습니다 (태그는 oje.tagObj 로)");
        Obj *o = obj_get(id);
        if (o && !(o->kind == OK_M3D && o->m3 && o->m3->point))
            RT(c, "'%s' 은(는) 이미 포인트가 아닌 오브젝트입니다", id);
        if (!o) {
            camName(id, c);
            o = obj_new(jb_in(id), OK_M3D);
            o->m3 = jb_calloc(sizeof(M3));
            o->m3->point = 1;
            o->scale[0] = o->scale[1] = 1;
            o->m3->sz = 1;
            o->pos[0] = p[0];
            o->pos[1] = p[1];
            o->m3->z = p[2];
            obj_set(o);
            born(o, c);
        } else {
            o->pos[0] = p[0];
            o->pos[1] = p[1];
            o->m3->z = p[2];
        }
        redraw();
        return S_OK;
    }
    if (IS("setLight")) {
        double d[3];
        mat13(c->args.v[0], env, d);
        double L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (L < 1e-9) RT(c->args.v[0], "빛의 방향이 [0, 0, 0] 입니다");
        for (int q = 0; q < 3; q++) CAM3.light[q] = d[q] / L;
        double k = numArg(c->args.v[1], env);
        (void)k;
        redraw();
        return S_OK;
    }
    if (IS("setRenderMode")) { /* "all" = 전부 (처음) · "range" = 눈에서 setRenderDistance 안의 폴리곤만 · "watchable" = 화면에 보이는 폴리곤만 (거리도 함께) */
        char *m = strArg(c->args.v[0], env);
        int k = !strcmp(m, "all")                                     ? 0
                : !strcmp(m, "range")                                 ? 1
                : (!strcmp(m, "watchable") || !strcmp(m, "wathable")) ? 2
                                                                      : -1;
        if (k < 0) RT(c->args.v[0], "그리기 모드는 \"all\" · \"range\" · \"watchable\" 입니다 (받은 값: \"%s\")", m);
        free(m);
        if (k != OJE_RMODE) {
            OJE_RMODE = k;
            redraw();
        }
        return S_OK;
    }
    if (IS("setAntiAliasing")) {
        int k = (int)evn(c->args.v[0], env);
        if (k < 0 || k > 2)
            RT(c->args.v[0], "계단 없애기는 0 (끔) · 1 (모서리) · 2 (시간 누적) 입니다 (받은 값: %d)", k);
        if (k != OJE_AA) {
            OJE_AA = k;
            redraw();
        }
        return S_OK;
    }
    if (IS("setFocus")) { /* oje.setFocus(거리 또는 "id", 흐림) */
        Value v = ev(c->args.v[0], env);
        double b = numArg(c->args.v[1], env);
        if (!(b >= 0)) RT(c->args.v[1], "흐림은 0 보다 크거나 같아야 합니다 (받은 값: %g)", b);
        if (v.k == V_STR) {
            double p[3];
            if (b > 0 && !gfx_obj_pos3(v.u.s, p)) RT(c->args.v[0], "3D 오브젝트 '%s' 이(가) 없습니다", v.u.s);
            snprintf(OJE_FOCID, sizeof OJE_FOCID, "%s", v.u.s);
        } else {
            double d = v.k == V_NUM ? v.u.n : NAN;
            if (!(d > 0)) RT(c->args.v[0], "초점 거리는 0 보다 커야 합니다 (받은 값: %g)", d);
            OJE_FOCID[0] = 0;
            OJE_FOCD = d;
        }
        v_free(&v);
        OJE_FOCB = b;
        redraw();
        return S_OK;
    }
    if (IS("setMotionBlur")) {
        double k = numArg(c->args.v[0], env);
        if (!(k >= 0 && k <= 1)) RT(c->args.v[0], "움직임 흐림은 0 ~ 1 입니다 (받은 값: %g)", k);
        OJE_MBLUR = k;
        redraw();
        return S_OK;
    }
    if (IS("setShader")) { /* oje.setShader("파일") — 3D 화면을 프로젝트의 GLSL 파일로 고쳐 그림 ("" = 끔 · 2D · UI 는 그대로) */
        extern const unsigned char *proj_bytes(const char *path, size_t *len);
        size_t len = 0;
        char *f = strArg(c->args.v[0], env);
        if (*f && !proj_bytes(f, &len)) RT(c->args.v[0], "셰이더 파일 '%s' 이(가) 프로젝트에 없습니다", f);
        CGR[1].fx = *f ? jb_in(f) : NULL;
        free(f);
        redraw();
        return S_OK;
    }
    if (IS("setExRender")) {
        double d = numArg(c->args.v[0], env);
        if (!(d >= 0)) RT(c->args.v[0], "흐리게 그리기 시작 거리는 0 이상입니다 (0 = 끔)");
        if (d != OJE_EXR) {
            OJE_EXR = d;
            redraw();
        }
        return S_OK;
    }
    if (IS("setRenderDistance")) {
        double d = numArg(c->args.v[0], env);
        if (!(d >= 0)) RT(c->args.v[0], "그리기 거리는 0 이상입니다 (0 = 끝 없음)");
        if (d != OJE_RDIST) {
            OJE_RDIST = d;
            redraw();
        }
        return S_OK;
    }
    if (IS("setAmbient")) {
        double a = numArg(c->args.v[0], env);
        if (!(a >= 0 && a <= 1)) RT(c->args.v[0], "주변광은 0 ~ 1 입니다");
        CAM3.amb = a;
        redraw();
        return S_OK;
    }
    if (IS("setModelPos")) {
        Obj *o = modelOf(c, env);
        double p[3];
        mat13(c->args.v[1], env, p);
        t3Add(o, 0, p, 0);
        return S_OK;
    }
    if (IS("moveModel")) {
        Obj *o = modelOf(c, env);
        double p[3];
        mat13(c->args.v[1], env, p);
        double ms = numArg(c->args.v[2], env);
        if (ms < 0) RT(c->args.v[2], "시간은 0 이상입니다");
        t3Add(o, 0, p, ms);
        return S_OK;
    }
    if (IS("moveEase")) { /* 3D 모델 (면이면 그 모델) = [x, y, z] · UI (2D) 는 [x, y] 만 쓰고 DisPlayer 처럼 */
        Obj *o = objOf(idArg(c, 0, env), c);
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        double p[3];
        mat13(c->args.v[1], env, p);
        int ez = easeTypeArg(c, env);
        double ms = easeMs(c, env);
        if (o->kind != OK_M3D) {
            double to[2] = {p[0], p[1]};
            if (ms == 0) {
                if (!pathBlocked(o, to)) setPos(o, to);
                return S_OK;
            }
            return moveAnim(o, to, ms, 0, ez, env, c);
        }
        t3Add(o, 0, p, ms);
        if (ms > 0)
            for (int i = 0; i < nT3; i++)
                if (T3S[i].id == o->id && T3S[i].prop == 0) T3S[i].ease = ez;
        return S_OK;
    }
    if (IS("setRotation")) {
        Obj *o = modelOf(c, env);
        double r[3];
        mat13(c->args.v[1], env, r);
        t3Add(o, 1, r, 0);
        return S_OK;
    }
    if (IS("rotateObj") &&
        c->args.n ==
            4) { /* oje.rotateObj("id", "축", 각도, 이징) for ms; — 지금 각도 (도는 중이면 그 목표) 에서 그 축으로 더 돌림 · 기다리지 않음 */
        Obj *o = objOf(idArg(c, 0, env), c);
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (o->kind != OK_M3D)
            RT(c,
               "축 · 이징으로 돌리기는 3D 모델 (면이면 그 모델) 에만 씁니다 — UI 오브젝트는 %s.rotateObj(\"id\", 각도, ms);",
               c->lib);
        char *ax = strArg(c->args.v[1], env);
        int k = strlen(ax) == 1 ? (ax[0] | 32) - 'x' : -1;
        free(ax);
        if (k < 0 || k > 2) RT(c->args.v[1], "rotateObj 의 축은 \"x\" · \"y\" · \"z\" 입니다");
        double ang = numArg(c->args.v[2], env);
        int ez = easeTypeAt(c, env, 3);
        double ms = easeMs(c, env);
        double base[3];
        memcpy(base, o->m3->rot, sizeof base);
        for (int i = 0; i < nT3; i++)
            if (T3S[i].id == o->id && T3S[i].prop == 1) memcpy(base, T3S[i].to, sizeof base);
        base[k] += ang;
        t3Add(o, 1, base, ms);
        if (ms > 0)
            for (int i = 0; i < nT3; i++)
                if (T3S[i].id == o->id && T3S[i].prop == 1) T3S[i].ease = ez;
        return S_OK;
    }
    if (IS("rotateModel") || IS("rotateObj")) {
        Obj *o;
        if (IS("rotateObj")) { /* 3D 모델 (면이면 그 모델) = [x, y, z] · UI (2D) 는 DisPlayer 와 같이 각도 */
            o = objOf(idArg(c, 0, env), c);
            if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
            if (o->kind != OK_M3D) return -999;
        } else o = modelOf(c, env);
        double r[3];
        mat13(c->args.v[1], env, r);
        double ms = numArg(c->args.v[2], env);
        if (ms < 0) RT(c->args.v[2], "시간은 0 이상입니다");
        double base[3];
        memcpy(base, o->m3->rot, sizeof base);
        /* 도는 중이면 그 목표에서 더 */
        for (int i = 0; i < nT3; i++)
            if (T3S[i].id == o->id && T3S[i].prop == 1) memcpy(base, T3S[i].to, sizeof base);
        double to[3] = {base[0] + r[0], base[1] + r[1], base[2] + r[2]};
        t3Add(o, 1, to, ms);
        return S_OK;
    }
    if (IS("setModelScale")) {
        Obj *o = modelOf(c, env);
        double s[3];
        mat13(c->args.v[1], env, s);
        o->scale[0] = s[0];
        o->scale[1] = s[1];
        o->m3->sz = s[2];
        redraw();
        return S_OK;
    }
    return -999;
}
