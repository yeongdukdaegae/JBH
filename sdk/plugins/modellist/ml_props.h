/* ml_props.h — 노드 목록 · 속성 값
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 값 적용 (칩 · 끌기 · 칸 입력) ================= */
static void treeBuild(void) {
    if (PREV) InvalidateRect(PREV, NULL, FALSE);
}

static void propLoad(void) {
    if (PREV) InvalidateRect(PREV, NULL, FALSE);
}

static int validId(const char *s) {
    if (!*s || isdigit((unsigned char)*s)) return 0;
    for (; *s; s++)
        if (!(isalnum((unsigned char)*s) || *s == '_' || (unsigned char)*s >= 0x80)) return 0;
    return 1;
}

static void moveTree(int g, const double *d) {
    for (int i = 0; i < NN; i++)
        if (under(i, g))
            for (int a = 0; a < 3; a++) ND[i].p[a] += d[a];
}

/* 묶음의 부분을 무게 중심 둘레로 돌림 (Rd · 세계) · 늘림 (sc · 묶음 축) */
static void groupXf(int g, const double *Rd, const double *sc) {
    double c[3];
    memcpy(c, ND[g].p, sizeof c);
    double Rg[9], Rt[9];
    rotMat(ND[g].r, Rg);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) Rt[i * 3 + j] = Rg[j * 3 + i];
    for (int i = 0; i < NN; i++) {
        if (!under(i, g)) continue;
        Node *n = &ND[i];
        double d[3] = {n->p[0] - c[0], n->p[1] - c[1], n->p[2] - c[2]}, l[3], w[3];
        if (sc) {
            for (int a = 0; a < 3; a++) l[a] = Rt[a * 3] * d[0] + Rt[a * 3 + 1] * d[1] + Rt[a * 3 + 2] * d[2];
            for (int a = 0; a < 3; a++) l[a] *= sc[a];
            for (int a = 0; a < 3; a++) w[a] = Rg[a * 3] * l[0] + Rg[a * 3 + 1] * l[1] + Rg[a * 3 + 2] * l[2];
            if (!isGroup(i)) {
                for (int a = 0; a < 3; a++) {
                    n->s[a] *= sc[a];
                    n->bs[a] *= sc[a];
                    n->bo[a] *= sc[a];
                    n->cm[a] *= sc[a];
                }
                n->brad *= fmax(sc[0], fmax(sc[1], sc[2]));
            }
        } else {
            for (int a = 0; a < 3; a++) w[a] = Rd[a * 3] * d[0] + Rd[a * 3 + 1] * d[1] + Rd[a * 3 + 2] * d[2];
            double Rn[9];
            rotMat(n->r, Rn);
            mul3(Rd, Rn, Rn);
            matEuler(Rn, n->r);
            double bo[3];
            for (int a = 0; a < 3; a++)
                bo[a] = Rd[a * 3] * n->bo[0] + Rd[a * 3 + 1] * n->bo[1] + Rd[a * 3 + 2] * n->bo[2];
            memcpy(n->bo, bo, sizeof bo);
        }
        for (int a = 0; a < 3; a++) n->p[a] = c[a] + w[a];
    }
}

/* 칸 번호: 0~2 위치 · 3~5 돌림 · 6~8 크기 · 9~11 몸 크기 (공 = 9 반지름) · 12~14 무게 중심 · 20 id · 23 색 (#) · 24 변 */
/* 페이지 좌표 (pcd · PageJaw) — 2D 위치를 페이지 px (맨 위 · 왼쪽 = 0 · 아래로 +) 로 보이고 고침 (값은 세계 좌표 그대로 저장)
 *   변환 = 실행기가 쓴 build/jdh/pcd.txt (게임 칸이 있는 PageJaw 게임을 Dev. 에서 한 번 실행하면 생김): 페이지 x = A
 *     + B·x · y = C − B·y */
static int PCDV;
static double PCDM[3];

static int pcdOn(void) { return PCDV && DIM2; }

static int pcdLoad(void) {
    const wchar_t *pj = H->project ? H->project() : NULL;
    if (!pj || !pj[0]) return 0;
    wchar_t f[600];
    _snwprintf(f, 600, L"%ls\\build\\jdh\\pcd.txt", pj);
    f[599] = 0;
    FILE *o = _wfopen(f, L"rb");
    if (!o) return 0;
    double m[6];
    int on = 0, k = fscanf(o, "pcd %d %lf %lf %lf %lf %lf %lf", &on, &m[0], &m[1], &m[2], &m[3], &m[4], &m[5]);
    fclose(o);
    if (k != 7 || !on || fabs(m[4]) < 1e-9) return 0;
    PCDM[0] = m[3];
    PCDM[1] = m[4];
    PCDM[2] = m[5];
    return 1;
}

static double pcdTo(int a, double v) { return a == 0 ? PCDM[0] + PCDM[1] * v : PCDM[2] - PCDM[1] * v; }

static double pcdFrom(int a, double v) { return a == 0 ? (v - PCDM[0]) / PCDM[1] : (PCDM[2] - v) / PCDM[1]; }

static void nodeVals(const Node *n, double *v) {
    for (int a = 0; a < 3; a++) {
        v[a] = n->p[a];
        v[3 + a] = n->r[a];
        v[6 + a] = n->s[a];
        v[9 + a] = n->body == 2 ? (a ? 0 : n->brad) : n->bs[a];
        v[12 + a] = n->cm[a];
    }
}

static int kMvEdit(const double *v);
static int MVON;

static void applyVals(const double *v, int undoable) {
    if (SELN < 0 || SELN >= NN) return;
    if (kMvEdit(v)) return; /* 무브먼트를 고른 채 = 그 끝값을 고침 */
    Node *n = &ND[SELN];
    int grp = isGroup(SELN);
    int changed = 0;
    for (int a = 0; a < 9; a++) {
        double old = a < 3 ? n->p[a] : a < 6 ? n->r[a - 3] : n->s[a - 6];
        if (fabs(old - v[a]) > 1e-9) changed = 1;
    }
    if (!grp && n->body) {
        if (n->body == 2) {
            if (fabs(v[9] - n->brad) > 1e-9) changed = 1;
        } else
            for (int a = 0; a < 3; a++)
                if (fabs(v[9 + a] - n->bs[a]) > 1e-9) changed = 1;
        for (int a = 0; a < 3; a++)
            if (fabs(v[12 + a] - n->cm[a]) > 1e-9) changed = 1;
    }
    if (!changed) return;
    if (undoable) snap();
    if (grp) {
        double d[3] = {v[0] - n->p[0], v[1] - n->p[1], v[2] - n->p[2]};
        moveTree(SELN, d);
        for (int a = 0; a < 3; a++) n->p[a] = v[a];
        if (fabs(v[3] - n->r[0]) + fabs(v[4] - n->r[1]) + fabs(v[5] - n->r[2]) > 1e-9) {
            double Ro[9], Rn[9], Rd[9], Rt[9];
            rotMat(n->r, Ro);
            rotMat(v + 3, Rn);
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++) Rt[i * 3 + j] = Ro[j * 3 + i];
            mul3(Rn, Rt, Rd);
            groupXf(SELN, Rd, NULL);
            memcpy(n->r, v + 3, sizeof n->r);
        }
        double sc[3];
        int ss = 0;
        for (int a = 0; a < 3; a++) {
            sc[a] = fabs(n->s[a]) > 1e-12 ? v[6 + a] / n->s[a] : 1;
            if (fabs(sc[a] - 1) > 1e-9) ss = 1;
        }
        if (ss) {
            groupXf(SELN, NULL, sc);
            memcpy(n->s, v + 6, sizeof n->s);
        }
    } else {
        double piv[3] = {0, 0, 0}, Ro[9], Rn[9], Rt[9], Rd[9], dp[3] = {v[0] - n->p[0], v[1] - n->p[1], v[2] - n->p[2]};
        int hasB = 0;
        for (int j = 0; j < NN && !hasB; j++)
            if (kBoneParN(j, NULL) == SELN) hasB = 1;
        if (hasB) {
            KT T0;
            kOwn(NULL, n->id, 0, 0, &T0);
            memcpy(piv, T0.piv, sizeof piv);
            rotMat(n->r, Ro);
            rotMat(v + 3, Rn);
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++) Rt[i * 3 + j] = Ro[j * 3 + i];
            mul3(Rn, Rt, Rd);
        }
        /* 뼈 자식이 따라옴 (관절 둘레로) */
        if (hasB) {
            char *seen = calloc((size_t)NN, 1);
            if (seen) {
                seen[SELN] = 1;
                kBoneFollow(SELN, piv, Rd, dp, seen, 0);
                free(seen);
            }
            n = &ND[SELN];
        }
        for (int a = 0; a < 3; a++) {
            n->p[a] = v[a];
            n->r[a] = v[3 + a];
            n->s[a] = v[6 + a];
        }
        if (n->body == 2) n->brad = fabs(v[9]);
        else if (n->body)
            for (int a = 0; a < 3; a++) n->bs[a] = v[9 + a];
        if (n->body)
            for (int a = 0; a < 3; a++) n->cm[a] = v[12 + a];
    }
    groupsCm();
    refresh(0);
}

static void setBody(int b) {
    if (SELN < 0 || SELN >= NN || isGroup(SELN)) return;
    Node *n = &ND[SELN];
    if (b < 0 || b > 2 || b == n->body) return;
    if (is2k(n->kind)) {
        if (b == 2) return;
        snap();
        n->body = b;
        if (b) {
            n->rest = 0;
            n->nograv = 0;
            n->bs[0] = fabs(n->s[0]);
            n->bs[1] = fabs(n->s[1]);
            n->bs[2] = 1;
        }
        memset(n->bo, 0, sizeof n->bo);
        if (!b) memset(n->cm, 0, sizeof n->cm);
        refresh(1);
        return;
    }
    snap();
    if (!n->body) {
        n->rest = 0.3;
        n->nograv = 0;
    }
    n->body = b;
    if (b == 1) {
        for (int a = 0; a < 3; a++) n->bs[a] = fabs(n->s[a]);
        if (!strcmp(n->kind, "plane")) n->bs[1] = 0.05;
    }
    if (b == 2) n->brad = fmax(fabs(n->s[0]), fmax(fabs(n->s[1]), fabs(n->s[2]))) / 2;
    memset(n->bo, 0, sizeof n->bo);
    if (!b) memset(n->cm, 0, sizeof n->cm);
    groupsCm();
    refresh(1);
}

static void applyField(int f, const wchar_t *txt) {
    if (SELN < 0 || SELN >= NN) return;
    Node *n = &ND[SELN];
    int grp = isGroup(SELN);
    char u[64];
    WideCharToMultiByte(CP_UTF8, 0, txt, -1, u, 64, NULL, NULL);
    u[63] = 0;
    {
        char *a = u;
        while (*a == ' ') a++;
        memmove(u, a, strlen(a) + 1);
        size_t L = strlen(u);
        while (L && u[L - 1] == ' ') u[--L] = 0;
    }
    if (f == 20) {
        if (!strcmp(u, n->id)) return;
        if (!validId(u)) {
            H->status(T(L"M_IDBAD"));
            return;
        }
        if (findN(u) >= 0) {
            H->status(T(L"M_IDDUP"));
            return;
        }
        snap();
        kBoneRename(n->id, u);
        snprintf(n->id, sizeof n->id, "%s", u);
        refresh(1);
        return;
    }
    if (f == 23) {
        if (grp) return;
        if (u[0] != '#') {
            memmove(u + 1, u, 62);
            u[0] = '#';
        }
        u[7] = 0;
        const char *cur = FACE > 0 && n->fcol[FACE - 1][0] ? n->fcol[FACE - 1] : n->color;
        if (!_stricmp(u, cur)) return;
        if (hexC(u, 0xFFFFFFFF) == 0xFFFFFFFF) return;
        snap();
        if (FACE > 0) snprintf(n->fcol[FACE - 1], 8, "%s", u);
        else {
            snprintf(n->color, 8, "%s", u);
            memset(n->fcol, 0, sizeof n->fcol);
        }
        refresh(0);
        return;
    }
    /* 레이어 */
    if (f == 31) {
        char *e;
        long v = strtol(u, &e, 10);
        if (e == u || v == n->layer) return;
        snap();
        ND[SELN].layer = (int)v;
        refresh(0);
        return;
    }
    /* 값 여럿 (띄어 씀) */
    if (f == 26 || f == 29 || f == 30) {
        double q[4];
        int k = sscanf(u, "%lf %lf %lf %lf", &q[0], &q[1], &q[2], &q[3]);
        if (k < 0) k = 0;
        if (f == 26 && hasPts(n)) {
            if (k < 1) return;
            int r = (int)q[0], bl = !strcmp(n->kind, "blob");
            if (r < (bl ? 6 : 3)) r = bl ? 6 : 3;
            if (r > (bl ? 96 : 128)) r = bl ? 96 : 128;
            if (r == n->res) return;
            snap();
            ND[SELN].res = r;
        } else if (f == 26) {
            if (strcmp(n->kind, "shape")) return;
            snap();
            n = &ND[SELN];
            n->npr = k;
            for (int z = 0; z < k; z++) n->prm[z] = q[z];
        } else if (f == 29) {
            int bl = !strcmp(n->kind, "blob");
            if (!hasPts(n) || k < (bl ? 4 : 2) || PTI >= n->nbl) return;
            snap();
            n = &ND[SELN];
            for (int z = 0; z < (bl ? 4 : 2); z++) n->bl[PTI][z] = (float)q[z];
        } else {
            if (!n->ncv || k < 3 || q[2] < 0 || q[2] > 6) return;
            snap();
            n = &ND[SELN];
            float *c = n->cv[n->ncv - 1];
            c[0] = (float)(int)q[0];
            c[1] = (float)q[1];
            c[2] = (float)(int)q[2];
        }
        refresh(0);
        return;
    }
    char *e;
    double d = strtod(u, &e);
    if (e == u) return;
    if (f == 24) {
        int k = (int)d;
        if (!n->sides || k == n->sides) return;
        snap();
        if (!strcmp(n->kind, "plg")) plg2(n, k);
        else prism(n, k);
        refresh(0);
        return;
    }
    if (f < 2 && pcdOn()) d = pcdFrom(f, d); /* 페이지 px → 세계 좌표 */
    if (f < 0 || f > 14) return;
    double v[15];
    nodeVals(n, v);
    v[f] = d;
    applyVals(v, 1);
}
