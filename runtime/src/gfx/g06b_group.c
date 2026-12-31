/* g06b_group.c — jook: 묶음 · 폴리곤 몸 · 입자 부딪힘
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void leafI(Obj *o, double ms, double *Iw) { /* 부분 하나의 세계 관성 (자기 무게 중심 기준) */
    M3 *m = o->m3;
    double I[3], R[9];
    if (m->body == 2) I[0] = I[1] = I[2] = 0.4 * ms * m->brad * m->brad;
    else {
        double w = m->bsize[0], h = m->bsize[1], d = m->bsize[2];
        I[0] = ms * (h * h + d * d) / 12;
        I[1] = ms * (w * w + d * d) / 12;
        I[2] = ms * (w * w + h * h) / 12;
    }
    bodyR(o, R);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            Iw[i * 3 + j] =
                R[i * 3] * I[0] * R[j * 3] + R[i * 3 + 1] * I[1] * R[j * 3 + 1] + R[i * 3 + 2] * I[2] * R[j * 3 + 2];
}

/* S = Σ (Iᵢ + mᵢ (cᵢ·cᵢ E − cᵢcᵢᵀ)) (원점 기준 · 뒤에 무게 중심으로 옮김) */
typedef struct {
    double ms, gm, c[3], S[9];
    int anch;
} GAcc;

static void grpAcc(Obj *g, GAcc *A) {
    JGrp *G = g->m3->grp;
    for (int i = 0; i < G->n; i++) {
        Obj *c = G->ch[i];
        M3 *k = c->m3;
        if (k->grp) {
            grpAcc(c, A);
            continue;
        }
        double ms = bodyMass0(k), p[3], Iw[9];
        bodyCom0(c, p);
        leafI(c, ms, Iw);
        if (k->banch || k->bkin || !k->model) A->anch = 1;
        A->ms += ms;
        if (k->bgrav) A->gm += ms;
        double pp = dot3g(p, p);
        for (int a = 0; a < 3; a++) {
            A->c[a] += ms * p[a];
            for (int b = 0; b < 3; b++) A->S[a * 3 + b] += Iw[a * 3 + b] + ms * ((a == b ? pp : 0) - p[a] * p[b]);
        }
    }
}

/* 질량 · 무게 중심 · 관성 · 부분의 자리 (지금 세계 자리에서) — 묶음의 돌림 (rot) 은 그대로 · 자리는 새 무게 중심으로 */
static void grpCalc(Obj *g) {
    M3 *m = g->m3;
    JGrp *G = m->grp;
    GAcc A;
    memset(&A, 0, sizeof A);
    grpAcc(g, &A);
    double C[3] = {g->pos[0], g->pos[1], m->z};
    if (A.ms > 1e-12)
        for (int a = 0; a < 3; a++) C[a] = A.c[a] / A.ms;
    double cc = dot3g(C, C), Iw[9], R[9];
    /* 평행축 정리 (원점 → 무게 중심) */
    for (int a = 0; a < 3; a++)
        for (int b = 0; b < 3; b++) Iw[a * 3 + b] = A.S[a * 3 + b] - A.ms * ((a == b ? cc : 0) - C[a] * C[b]);
    rotMat(m->rot, R);
    double T[9];
    m9tmul(R, Iw, T);
    m9mul(T, R, G->I);
    m9inv(G->I, G->Il); /* 묶음 틀: Rᵀ I R */
    G->ms = A.ms;
    G->gf = A.ms > 1e-12 ? A.gm / A.ms : 0;
    m->banch = A.anch || G->uanch;
    g->pos[0] = C[0];
    g->pos[1] = C[1];
    m->z = C[2];
    for (int i = 0; i < G->n; i++) {
        Obj *c = G->ch[i];
        double ref[3], d[3], Rc[9];
        if (c->m3->grp) {
            ref[0] = c->pos[0];
            ref[1] = c->pos[1];
            ref[2] = c->m3->z;
        } else bodyC(c, ref);
        for (int a = 0; a < 3; a++) d[a] = ref[a] - C[a];
        mvRT(R, d, G->l[i]);
        rotMat(c->m3->rot, Rc);
        m9tmul(R, Rc, G->Q[i]);
    }
}

static void grpCalcUp(Obj *o) {
    for (Obj *p = o->m3->gpar; p; p = p->m3->gpar) grpCalc(p);
}

/* 부분을 묶음의 자리 · 돌림에 맞춤 */
static void grpSync(Obj *g) {
    M3 *m = g->m3;
    JGrp *G = m->grp;
    double R[9], C[3] = {g->pos[0], g->pos[1], m->z};
    rotMat(m->rot, R);
    for (int i = 0; i < G->n; i++) {
        Obj *c = G->ch[i];
        M3 *k = c->m3;
        double w[3], Rc[9], R0[9];
        mvR(R, G->l[i], w);
        m9mul(R, G->Q[i], Rc);
        rotMat(k->rot, R0);
        double df = 0;
        for (int q = 0; q < 9; q++) df = fmax(df, fabs(R0[q] - Rc[q]));
        /* 안 돌았으면 각도 표기를 그대로 (angle.X 가 바뀌지 않게) */
        if (df > 1e-12) rotEul(Rc, k->rot);
        else memcpy(Rc, R0, sizeof Rc);
        double ref[3] = {C[0] + w[0], C[1] + w[1], C[2] + w[2]};
        if (k->grp) {
            c->pos[0] = ref[0];
            c->pos[1] = ref[1];
            k->z = ref[2];
            grpSync(c);
            continue;
        }
        double d[3];
        if (k->brot) mvR(Rc, k->boff, d);
        else memcpy(d, k->boff, sizeof d);
        c->pos[0] = ref[0] - d[0];
        c->pos[1] = ref[1] - d[1];
        k->z = ref[2] - d[2];
    }
}

static void grpSpin(Obj *g, double h) { /* bodySpin 과 같음 · 자리 = 무게 중심이라 돌리기만 */
    M3 *m = g->m3;
    double w = sqrt(dot3g(m->bw, m->bw));
    if (w < 1e-9) return;
    double ang = w * h, k[3] = {m->bw[0] / w, m->bw[1] / w, m->bw[2] / w}, c = cos(ang), s_ = sin(ang), t = 1 - c;
    double dR[9] = {t * k[0] * k[0] + c,         t * k[0] * k[1] - s_ * k[2], t * k[0] * k[2] + s_ * k[1],
                    t * k[0] * k[1] + s_ * k[2], t * k[1] * k[1] + c,         t * k[1] * k[2] - s_ * k[0],
                    t * k[0] * k[2] - s_ * k[1], t * k[1] * k[2] + s_ * k[0], t * k[2] * k[2] + c},
           R[9], Rn[9];
    rotMat(m->rot, R);
    m9mul(dR, R, Rn);
    rotEul(Rn, m->rot);
    double damp = 1 - 0.05 * h;
    for (int q = 0; q < 3; q++) m->bw[q] *= damp;
    grpSync(g);
}

static void grpChildVel(Obj *c, double *v) {
    if (c->m3->gpar) {
        Obj *t = grpTop(c);
        double r[3], p[3], u[3];
        if (c->m3->grp) {
            p[0] = c->pos[0];
            p[1] = c->pos[1];
            p[2] = c->m3->z;
        } else bodyCom0(c, p);
        r[0] = p[0] - t->pos[0];
        r[1] = p[1] - t->pos[1];
        r[2] = p[2] - t->m3->z;
        cross3(t->m3->bw, r, u);
        for (int a = 0; a < 3; a++) v[a] = t->m3->bvel[a] + u[a];
    } else memcpy(v, c->m3->bvel, sizeof(double) * 3);
}

/* 묶음 풀기: 부분이 그 자리의 속도 (v + ω × r) · 각속도를 이어받음 · 하위 묶음은 남음 · 위 묶음이 있으면 부분이 그 위
 * 묶음으로 들어감 */
static void grpSplit(Obj *g) {
    M3 *m = g->m3;
    JGrp *G = m->grp;
    if (!G) return;
    Obj *p = m->gpar;
    if (p) {
        JGrp *P = p->m3->grp;
        int at = -1;
        for (int i = 0; i < P->n; i++)
            if (P->ch[i] == g) at = i;
        if (at >= 0) {
            int nn = P->n - 1 + G->n;
            Obj **ch = jb_alloc(sizeof(Obj *) * (nn ? nn : 1));
            int k = 0;
            for (int i = 0; i < P->n; i++)
                if (i != at) ch[k++] = P->ch[i];
            for (int i = 0; i < G->n; i++) {
                ch[k++] = G->ch[i];
                G->ch[i]->m3->gpar = p;
            }
            free(P->ch);
            free(P->l);
            free(P->Q);
            P->ch = ch;
            P->n = nn;
            P->l = jb_alloc(sizeof(double) * 3 * (nn ? nn : 1));
            P->Q = jb_alloc(sizeof(double) * 9 * (nn ? nn : 1));
            grpCalc(p);
            grpCalcUp(p);
        }
    } else {
        for (int i = 0; i < G->n; i++) {
            Obj *c = G->ch[i];
            double v[3];
            grpChildVel(c, v);
            c->m3->gpar = NULL;
            memcpy(c->m3->bvel, v, sizeof v);
            if (m->brot) memcpy(c->m3->bw, m->bw, sizeof v);
            else memset(c->m3->bw, 0, sizeof v);
            if (c->m3->grp) grpCalc(c);
        }
    }
    free(G->ch);
    free(G->l);
    free(G->Q);
    free(G);
    m->grp = NULL;
    m->gpar = NULL;
}

static void grpGone(Obj *o) {
    M3 *m = o->m3;
    if (m->grp) {
        grpSplit(o);
        return;
    }
    Obj *p = m->gpar;
    JGrp *P = p->m3->grp;
    m->gpar = NULL;
    if (!P) return;
    for (int i = 0; i < P->n; i++)
        if (P->ch[i] == o) {
            memmove(&P->ch[i], &P->ch[i + 1], sizeof(Obj *) * (P->n - 1 - i));
            P->n--;
            break;
        }
    if (!P->n) {
        obj_delete(p->id);
        return;
    } /* 빈 묶음은 지움 */
    grpCalc(p);
    grpCalcUp(p);
}

/* 부분의 속도를 묶음에서 (읽기 · 바람 · 액체가 밀기 전) */
static void grpVelOut(Obj **B, int nb) {
    for (int i = 0; i < nb; i++)
        if (B[i]->m3->gpar) {
            M3 *t = dm(B[i]);
            grpChildVel(B[i], B[i]->m3->bvel);
            memcpy(B[i]->m3->bw, t->bw, sizeof t->bw);
        }
}

/* 바람 · 액체 · 기체가 부분에 준 속도 변화를 묶음으로 (운동량: mᵢ Δvᵢ / M · 각운동량은 근사로 뺌) */
static double *grpSnap(Obj **B, int nb) {
    double *s = NULL;
    for (int i = 0; i < nb; i++)
        if (B[i]->m3->gpar) {
            if (!s) s = jb_alloc(sizeof(double) * 3 * nb);
            memcpy(s + 3 * i, B[i]->m3->bvel, sizeof(double) * 3);
        }
    return s;
}

static void grpTake(Obj **B, int nb, double *s) {
    if (!s) return;
    for (int i = 0; i < nb; i++)
        if (B[i]->m3->gpar) {
            Obj *t = grpTop(B[i]);
            double im = bodyInvM(t);
            if (im <= 0) continue;
            double f = bodyMass0(B[i]->m3) * im;
            for (int a = 0; a < 3; a++) t->m3->bvel[a] += (B[i]->m3->bvel[a] - s[3 * i + a]) * f;
        }
    free(s);
}

static void grpFric(Obj *g, double f) {
    JGrp *G = g->m3->grp;
    for (int i = 0; i < G->n; i++) {
        M3 *k = G->ch[i]->m3;
        if (k->grp) grpFric(G->ch[i], f);
        else {
            k->bfric = f;
            k->bfricSet = 1;
        }
    }
}

static Obj *grpMake(Node *c, const char *gid, Obj **ch, int n) {
    camName(gid, c);
    Obj *g = obj_new(gid, OK_M3D);
    g->m3 = jb_calloc(sizeof(M3));
    g->scale[0] = g->scale[1] = 1;
    g->m3->sz = 1;
    M3 *m = g->m3;
    m->body = 3;
    m->brot = JOOK_ROT;
    m->bgrav = 1;
    JGrp *G = jb_calloc(sizeof(JGrp));
    G->n = n;
    G->ch = ch;
    G->l = jb_alloc(sizeof(double) * 3 * n);
    G->Q = jb_alloc(sizeof(double) * 9 * n);
    m->grp = G;
    /* 운동량 보존: 묶기 전 부분들의 운동량 · 각운동량 (무게 중심 기준) */
    double P[3] = {0, 0, 0}, L[3] = {0, 0, 0}, M = 0;
    for (int i = 0; i < n; i++) {
        ch[i]->m3->gpar = g;
    }
    g->pos[0] = g->pos[1] = m->z = 0;
    grpCalc(g);
    for (int i = 0; i < n; i++) {
        Obj *k = ch[i];
        M3 *q = k->m3;
        double ms, p[3], Iw[9];
        if (q->grp) {
            ms = q->grp->ms;
            p[0] = k->pos[0];
            p[1] = k->pos[1];
            p[2] = q->z;
            double R[9], T[9];
            rotMat(q->rot, R);
            m9mul(R, q->grp->I, T);
            for (int a = 0; a < 3; a++)
                for (int b = 0; b < 3; b++)
                    Iw[a * 3 + b] = T[a * 3] * R[b * 3] + T[a * 3 + 1] * R[b * 3 + 1] + T[a * 3 + 2] * R[b * 3 + 2];
        } else {
            ms = bodyMass0(q);
            bodyCom0(k, p);
            leafI(k, ms, Iw);
        }
        double r[3] = {p[0] - g->pos[0], p[1] - g->pos[1], p[2] - m->z},
               mv[3] = {ms * q->bvel[0], ms * q->bvel[1], ms * q->bvel[2]}, x[3], iw[3];
        cross3(r, mv, x);
        mvR(Iw, q->bw, iw);
        for (int a = 0; a < 3; a++) {
            P[a] += mv[a];
            L[a] += x[a] + (q->brot ? iw[a] : 0);
        }
        M += ms;
        memset(q->bw, 0, sizeof q->bw);
    }
    if (!m->banch && M > 1e-12) {
        for (int a = 0; a < 3; a++) m->bvel[a] = P[a] / M;
        /* ω = I⁻¹ L */
        if (m->brot) {
            double Iwi[9], w[3];
            bodyIinv(g, 1 / M, NULL, Iwi);
            mvR(Iwi, L, w);
            memcpy(m->bw, w, sizeof w);
        }
    }
    obj_set(g);
    born(g, c);
    if (!boxOn) {
        boxOn = 1;
        boxLast = perf_now();
    }
    grpVelOut(ch, n);
    redraw();
    return g;
}

/* 폴리곤 몸 붙이기 — type 0 = 뗌 · 1 = 상자/공 하나 · 2 = 여러 개 · 3 = 볼록 껍질 · 4 = 삼각형 그대로 (Terra 콜라이더
 * 종류와 같은 번호) */
void gfx_poly_set(Obj *o, int type) {
    M3 *m = o->m3;
    if (!m) return;
    if (m->body == 4) {
        jp_free(m->poly);
        m->poly = NULL;
        m->body = 0;
        m->banch = 0;
    }
    if (type <= 0 || !m->model) return;
    const Model3 *cm = m->model->col ? m->model->col : m->model; /* 현실적인 나무 = 줄기만 */
    m->poly = type == 4 ? jp_new_mesh(cm) : type == 3 ? jp_new_hull(cm, 64) : jp_new_parts(cm, type == 2);
    m->body = 4;
    m->banch = 1;
    m->btrig = 0;
    m->bvel[0] = m->bvel[1] = m->bvel[2] = 0;
    m->boff[0] = m->boff[1] = m->boff[2] = 0;
    polyUpd(o);
    for (int q = 0; q < 3; q++) m->bsize[q] = m->poly->hi[q] - m->poly->lo[q];
    if (!boxOn) {
        boxOn = 1;
        boxLast = perf_now();
    }
}

static int bodyOverlapAABB(Obj *a, Obj *b) { /* 트리거 판정 (둘레 상자끼리) */
    double ca[3], cb[3];
    bodyC(a, ca);
    bodyC(b, cb);
    for (int q = 0; q < 3; q++) {
        double ha = a->m3->body == 2 ? a->m3->brad : a->m3->bsize[q] / 2,
               hb = b->m3->body == 2 ? b->m3->brad : b->m3->bsize[q] / 2;
        if (fabs(cb[q] - ca[q]) > ha + hb) return 0;
    }
    return 1;
}

/* ---- 입자 · 콜라이더 (setParticle 의 interferedWithCollider) ----
 * 3D: jook 몸 (상자 1 · 공 2 · 폴리곤 4 = 감싸는 상자) + Terra 지형 · 2D: colliders 사각형 (돌린 각도 포함)
 * 이번 프레임에 지나간 선분 (p − v·dt → p) 으로 검사 — 빠른 불티가 얇은 바닥을 뚫지 않게
 * 닿으면 그 면 바로 밖으로 놓고, 면 방향 속도는 0.35 로 튕기고 옆 속도는 0.6 (마찰) · 입자 전체를 감싸는 상자와 닿는
 *   물체만 봄 */
static void ptcBounce(float *v, const double *n) {
    double vn = v[0] * n[0] + v[1] * n[1] + v[2] * n[2];
    if (vn >= 0) return;
    for (int k = 0; k < 3; k++) {
        double t = v[k] - vn * n[k];
        v[k] = (float)(t * 0.6 - vn * n[k] * 0.35);
    }
}

/* 선분 a → b (몸 안 좌표) 과 상자 [-h, h] — 처음 닿는 t · 면 축 · 부호 (a 가 이미 안이면 가장 얕은 면) */
static int ptcSegBox(const double *a, const double *b, const double *h, double *tOut, int *axOut, double *sgOut) {
    double t0 = 0, t1 = 1;
    int ax = -1;
    double sg = 0;
    for (int k = 0; k < 3; k++) {
        double d = b[k] - a[k];
        if (fabs(d) < 1e-12) {
            if (a[k] < -h[k] || a[k] > h[k]) return 0;
            continue;
        }
        double u0 = (-h[k] - a[k]) / d, u1 = (h[k] - a[k]) / d, s = -1;
        if (u0 > u1) {
            double w = u0;
            u0 = u1;
            u1 = w;
            s = 1;
        }
        if (u0 > t0) {
            t0 = u0;
            ax = k;
            sg = d > 0 ? -1 : 1;
            (void)s;
        }
        if (u1 < t1) t1 = u1;
        if (t0 > t1) return 0;
    }
    if (ax < 0) { /* 처음부터 안: 가장 얕은 면 밖으로 */
        double best = 1e30;
        for (int k = 0; k < 3; k++) {
            double e = h[k] - fabs(b[k]);
            if (e < best) {
                best = e;
                ax = k;
                sg = b[k] < 0 ? -1 : 1;
            }
        }
        *tOut = -1;
        *axOut = ax;
        *sgOut = sg;
        return 1;
    }
    *tOut = t0;
    *axOut = ax;
    *sgOut = sg;
    return 1;
}

void gfx_ptc_collide(int dim, double dt) {
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    int any = 0;
    for (int i = 0; i < nPTCL; i++) {
        const Ptc *q = &PTCL[i];
        if (q->dim != dim || !q->col) continue;
        any = 1;
        for (int k = 0; k < 3; k++) {
            float a = q->p[k], b = q->p[k] - q->v[k] * (float)dt;
            float l = a < b ? a : b, u = a < b ? b : a;
            if (l < lo[k]) lo[k] = l;
            if (u > hi[k]) hi[k] = u;
        }
    }
    if (!any) return;
    static Obj **C;
    static int capC;
    int nC = 0;
    for (int j = 0; j < NORD; j++) {
        Obj *o = ORD[j];
        if (!o || o->dead || o->off) continue;
        if (dim == 3) {
            M3 *m = o->m3;
            if (o->kind != OK_M3D || !m || !(m->body == 1 || m->body == 2 || m->body == 4) || m->btrig || m->bisTrig)
                continue;
            if (m->body == 4) {
                if (!m->poly) continue;
                if (m->poly->lo[0] > hi[0] || m->poly->hi[0] < lo[0] || m->poly->lo[1] > hi[1] ||
                    m->poly->hi[1] < lo[1] || m->poly->lo[2] > hi[2] || m->poly->hi[2] < lo[2])
                    continue;
            } else {
                double r =
                    m->body == 2
                        ? m->brad
                        : 0.5 * sqrt(m->bsize[0] * m->bsize[0] + m->bsize[1] * m->bsize[1] + m->bsize[2] * m->bsize[2]);
                double c[3] = {o->pos[0], o->pos[1], m->z},
                       rr = r + sqrt(m->boff[0] * m->boff[0] + m->boff[1] * m->boff[1] + m->boff[2] * m->boff[2]);
                if (c[0] - rr > hi[0] || c[0] + rr < lo[0] || c[1] - rr > hi[1] || c[1] + rr < lo[1] ||
                    c[2] - rr > hi[2] || c[2] + rr < lo[2])
                    continue;
            }
        } else {
            if (!o->hasCol || o->m3) continue;
            double cx = o->pos[0] + o->colOff[0], cy = o->pos[1] + o->colOff[1],
                   rr = 0.5 * hypot(o->colSize[0], o->colSize[1]);
            if (cx - rr > hi[0] || cx + rr < lo[0] || cy - rr > hi[1] || cy + rr < lo[1]) continue;
        }
        if (nC == capC) {
            capC = capC ? capC * 2 : 64;
            C = realloc(C, sizeof *C * capC);
        }
        C[nC++] = o;
    }
    int ter = dim == 3 && nTERS > 0;
    if (!nC && !ter) return;
    for (int i = 0; i < nPTCL; i++) {
        Ptc *q = &PTCL[i];
        if (q->dim != dim || !q->col) continue;
        float *p = q->p, *v = q->v;
        double pa[3] = {p[0] - v[0] * dt, p[1] - v[1] * dt, p[2] - v[2] * dt}; /* 이번 프레임 시작 위치 */
        for (int j = 0; j < nC; j++) {
            Obj *o = C[j];
            M3 *m = o->m3;
            if (dim == 3 && m->body == 2) {
                double c[3] = {o->pos[0] + m->boff[0], o->pos[1] + m->boff[1], m->z + m->boff[2]},
                       d[3] = {p[0] - c[0], p[1] - c[1], p[2] - c[2]},
                       L = sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                if (L >= m->brad || L < 1e-9) continue;
                double n[3] = {d[0] / L, d[1] / L, d[2] / L};
                for (int k = 0; k < 3; k++) p[k] = (float)(c[k] + n[k] * (m->brad + 1e-4));
                ptcBounce(v, n);
                continue;
            }
            double R[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, ctr[3], hs[3];
            if (dim == 2) {
                double a = o->angle * 0.017453292519943295, cs = cos(a), sn = sin(a);
                R[0] = cs;
                R[1] = -sn;
                R[3] = sn;
                R[4] = cs;
                ctr[0] = o->pos[0] + o->colOff[0];
                ctr[1] = o->pos[1] + o->colOff[1];
                ctr[2] = 0;
                hs[0] = fabs(o->colSize[0]) / 2;
                hs[1] = fabs(o->colSize[1]) / 2;
                hs[2] = 1e9;
            } else if (m->body == 4) {
                for (int k = 0; k < 3; k++) {
                    ctr[k] = (m->poly->lo[k] + m->poly->hi[k]) / 2;
                    hs[k] = (m->poly->hi[k] - m->poly->lo[k]) / 2;
                }
            } else {
                rotMat(m->rot, R);
                double w[3];
                mvR(R, m->boff, w);
                ctr[0] = o->pos[0] + w[0];
                ctr[1] = o->pos[1] + w[1];
                ctr[2] = m->z + w[2];
                for (int k = 0; k < 3; k++) hs[k] = fabs(m->bsize[k]) / 2;
            }
            double la[3], lb[3], da[3] = {pa[0] - ctr[0], pa[1] - ctr[1], pa[2] - ctr[2]},
                                 db[3] = {p[0] - ctr[0], p[1] - ctr[1], p[2] - ctr[2]};
            /* Rᵀ · d */
            for (int k = 0; k < 3; k++) {
                la[k] = R[k] * da[0] + R[3 + k] * da[1] + R[6 + k] * da[2];
                lb[k] = R[k] * db[0] + R[3 + k] * db[1] + R[6 + k] * db[2];
            }
            double t;
            int ax;
            double sg;
            if (!ptcSegBox(la, lb, hs, &t, &ax, &sg)) continue;
            double hp[3];
            if (t < 0) memcpy(hp, lb, sizeof hp);
            else
                for (int k = 0; k < 3; k++) hp[k] = la[k] + (lb[k] - la[k]) * t;
            hp[ax] = sg * (hs[ax] + 1e-4); /* 면 바로 밖 */
            double w[3];
            mvR(R, hp, w);
            for (int k = 0; k < 3; k++) {
                p[k] = (float)(ctr[k] + w[k]);
                pa[k] = p[k];
            }
            double n[3] = {R[ax] * sg, R[3 + ax] * sg, R[6 + ax] * sg};
            ptcBounce(v, n);
        }
        if (ter)
            for (int t = 0; t < nTERS; t++) {
                double y, n[3];
                if (!ter_at(TERS[t], p[0], p[2], &y, n)) continue;
                if (p[1] >= y) continue;
                double L = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                if (L < 1e-9) {
                    n[0] = n[2] = 0;
                    n[1] = 1;
                    L = 1;
                }
                for (int k = 0; k < 3; k++) n[k] /= L;
                p[1] = (float)y;
                ptcBounce(v, n);
            }
    }
}
