/* ml_gizmo.h — 옮기기 · 돌리기 손잡이 · 도구 줄
 * modellist.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ---- 손잡이 (오른쪽 위 도구 넷: 위치 · 크기 · 방향 · 피벗) — 실행기 Emulator 편집과 같은 모양 · 같은 축 (X 빨강 · Y
 * 초록 · Z 파랑) ---- */
/* 피벗 = 켜고 끄는 단추 (켜면 옮기기 손잡이가 피벗을 옮김 · 다시 누르면 앞 도구로) */
static void setTool(int t) {
    if (t == 3 && GTOOL == 3) t = GPREV;
    else if (t == 3) GPREV = GTOOL;
    GTOOL = t;
}

static struct {
    int on;
    POINT o, a[3], ring[3][33];
    int rok[3][33];
    double L, ax[3][3];
} GZ;

static struct {
    int axis, moved;
    POINT m0;
    double v0[15], a0;
} GD;

static const COLORREF GZC[3] = {RGB(235, 77, 75), RGB(106, 186, 76), RGB(72, 126, 232)};

static int gzCenter(double *c) {
    if (SELN < 0 || SELN >= NN) return 0;
    Node *n = &ND[SELN];
    if (GTOOL == 3) {
        if (isGroup(SELN) || !n->body) return 0;
        partCm(n, c);
        return 1;
    }
    memcpy(c, n->p, sizeof(double) * 3);
    return 1;
}

static void gzBuild(void) {
    GZ.on = 0;
    double c[3];
    if (!gzCenter(c)) return;
    POINT o;
    double z;
    if (!proj(c, &o, &z)) return;
    Node *n = &ND[SELN];
    double R[9];
    rotMat(n->r, R);
    GZ.L = S(70) * z / CFOC;
    GZ.o = o;
    GZ.on = 1;
    double ry = n->r[1] * M_PI / 180;
    for (int k = 0; k < 3; k++) {
        double *A = GZ.ax[k];
        /* 각도 = Ry · Rx · Rz */
        if (GTOOL == 2) {
            if (k == 0) {
                A[0] = cos(ry);
                A[1] = 0;
                A[2] = -sin(ry);
            } else if (k == 1) {
                A[0] = 0;
                A[1] = 1;
                A[2] = 0;
            } else {
                A[0] = R[2];
                A[1] = R[5];
                A[2] = R[8];
            }
        } else if (GTOOL == 1) {
            A[0] = R[k];
            A[1] = R[3 + k];
            A[2] = R[6 + k];
        } else {
            A[0] = k == 0;
            A[1] = k == 1;
            A[2] = k == 2;
        }
        if (GTOOL == 2) {
            double u[3], v[3], t[3] = {fabs(A[0]) < .9, fabs(A[0]) >= .9, 0};
            u[0] = A[1] * t[2] - A[2] * t[1];
            u[1] = A[2] * t[0] - A[0] * t[2];
            u[2] = A[0] * t[1] - A[1] * t[0];
            double L = sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
            for (int q = 0; q < 3; q++) u[q] /= L;
            v[0] = A[1] * u[2] - A[2] * u[1];
            v[1] = A[2] * u[0] - A[0] * u[2];
            v[2] = A[0] * u[1] - A[1] * u[0];
            for (int i = 0; i <= 32; i++) {
                double a = i * M_PI / 16, P[3];
                for (int q = 0; q < 3; q++) P[q] = c[q] + GZ.L * .8 * (cos(a) * u[q] + sin(a) * v[q]);
                GZ.rok[k][i] = proj(P, &GZ.ring[k][i], &z);
            }
        } else {
            double P[3] = {c[0] + A[0] * GZ.L, c[1] + A[1] * GZ.L, c[2] + A[2] * GZ.L};
            if (!proj(P, &GZ.a[k], &z)) GZ.a[k] = o;
        }
    }
    /* 2D: X · Y 축 · 돌림은 Z 고리 하나 */
    if (DIM2) {
        if (GTOOL == 2) memset(GZ.rok, 0, sizeof GZ.rok[0] * 2);
        else GZ.a[2] = o;
    }
}

static void gzDraw(HDC dc) {
    gzBuild();
    if (!GZ.on) return;
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH));
    for (int k = 0; k < 3; k++) {
        int hot = GDRAG == k;
        HPEN pn = CreatePen(PS_SOLID, S(hot ? 4 : 3), hot ? RGB(255, 230, 120) : GZC[k]);
        HGDIOBJ op = SelectObject(dc, pn);
        SetDCBrushColor(dc, hot ? RGB(255, 230, 120) : GZC[k]);
        if (GTOOL == 2) {
            for (int i = 0; i < 32; i++)
                if (GZ.rok[k][i] && GZ.rok[k][i + 1]) {
                    MoveToEx(dc, GZ.ring[k][i].x, GZ.ring[k][i].y, NULL);
                    LineTo(dc, GZ.ring[k][i + 1].x, GZ.ring[k][i + 1].y);
                }
        } else {
            if (DIM2 && k == 2) {
                SelectObject(dc, op);
                DeleteObject(pn);
                continue;
            }
            POINT a = GZ.a[k];
            double dx = a.x - GZ.o.x, dy = a.y - GZ.o.y, L = sqrt(dx * dx + dy * dy);
            if (L > 4) {
                MoveToEx(dc, GZ.o.x, GZ.o.y, NULL);
                LineTo(dc, a.x, a.y);
                double ux = dx / L, uy = dy / L;
                int h = S(6);
                if (GTOOL == 1) {
                    Rectangle(dc, a.x - h / 2 - 1, a.y - h / 2 - 1, a.x + h / 2 + 1, a.y + h / 2 + 1);
                } else {
                    POINT t[3] = {{(LONG)(a.x + ux * h * 2), (LONG)(a.y + uy * h * 2)},
                                  {(LONG)(a.x - uy * h), (LONG)(a.y + ux * h)},
                                  {(LONG)(a.x + uy * h), (LONG)(a.y - ux * h)}};
                    Polygon(dc, t, 3);
                }
            }
        }
        SelectObject(dc, op);
        DeleteObject(pn);
    }
    SelectObject(dc, ob);
}

static double gzSeg(double px, double py, double x0, double y0, double x1, double y1) {
    double dx = x1 - x0, dy = y1 - y0, L = dx * dx + dy * dy, t = L > 1e-9 ? ((px - x0) * dx + (py - y0) * dy) / L : 0;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    double ex = x0 + t * dx - px, ey = y0 + t * dy - py;
    return sqrt(ex * ex + ey * ey);
}

static int gzHit(int x, int y) {
    RECT r;
    GetClientRect(PREV, &r);
    camSet(r.right, r.bottom);
    /* 그려진 자세 그대로 손잡이를 찾음 */
    Node *bk = NULL;
    if (PAN[P_ANIM] && KSELA >= 0 && KSELA < NKAN && NN && (bk = malloc(sizeof(Node) * NN))) {
        memcpy(bk, ND, sizeof(Node) * NN);
        kPose(&KAN_[KSELA], KTIME);
    }
    gzBuild();
    if (bk) {
        memcpy(ND, bk, sizeof(Node) * NN);
        free(bk);
    }
    if (!GZ.on) return -1;
    int best = -1;
    double bd = S(8);
    for (int k = 0; k < 3; k++) {
        if (GTOOL == 2) {
            for (int i = 0; i < 32; i++)
                if (GZ.rok[k][i] && GZ.rok[k][i + 1]) {
                    double d = gzSeg(x, y, GZ.ring[k][i].x, GZ.ring[k][i].y, GZ.ring[k][i + 1].x, GZ.ring[k][i + 1].y);
                    if (d < bd) {
                        bd = d;
                        best = k;
                    }
                }
        } else {
            if (abs(GZ.a[k].x - GZ.o.x) + abs(GZ.a[k].y - GZ.o.y) < 4) continue;
            double d = gzSeg(x, y, GZ.o.x, GZ.o.y, GZ.a[k].x, GZ.a[k].y);
            if (d < bd) {
                bd = d;
                best = k;
            }
        }
    }
    return best;
}

static void gzStart(int k, int x, int y) {
    MVON = 0;
    {
        double v[15];
        nodeVals(&ND[SELN], v);
        kMvEdit(v);
        MVON = 1;
    }
    GDRAG = k;
    GD.axis = k;
    GD.moved = 0;
    GD.m0.x = x;
    GD.m0.y = y;
    nodeVals(&ND[SELN], GD.v0);
    GD.a0 = atan2(-(double)(y - GZ.o.y), (double)(x - GZ.o.x));
}

static void gzMove(int x, int y) {
    if (GDRAG < 0 || SELN < 0 || SELN >= NN) return;
    int k = GD.axis, fine = GetKeyState(VK_SHIFT) < 0, snapv = GetKeyState(VK_CONTROL) < 0;
    if (!GD.moved) {
        if (abs(x - GD.m0.x) + abs(y - GD.m0.y) < S(2)) return;
        snap();
        GD.moved = 1;
    }
    double v[15];
    memcpy(v, GD.v0, sizeof v);
    if (GTOOL == 2) {
        double a = atan2(-(double)(y - GZ.o.y), (double)(x - GZ.o.x)), d = (a - GD.a0) * 180 / M_PI;
        while (d > 180) d -= 360;
        while (d < -180) d += 360;
        double toward = -(GZ.ax[k][0] * CF[0] + GZ.ax[k][1] * CF[1] + GZ.ax[k][2] * CF[2]) >= 0 ? 1 : -1;
        if (fine) d *= 0.2;
        v[3 + k] = GD.v0[3 + k] + d * toward;
        v[3 + k] = snapv ? round(v[3 + k] / 15) * 15 : round(v[3 + k] * 10) / 10;
    } else {
        double Ax = GZ.a[k].x - GZ.o.x, Ay = GZ.a[k].y - GZ.o.y, L2 = Ax * Ax + Ay * Ay;
        if (L2 < 1) return;
        double t = ((x - GD.m0.x) * Ax + (y - GD.m0.y) * Ay) / L2;
        if (fine) t *= 0.2;
        if (GTOOL == 1) {
            double f = 1 + t;
            if (f < 0.02) f = 0.02;
            v[6 + k] = GD.v0[6 + k] * f;
            v[6 + k] = snapv ? round(v[6 + k] * 10) / 10 : round(v[6 + k] * 1000) / 1000;
            if (fabs(v[6 + k]) < 0.001) v[6 + k] = 0.001;
        } else if (GTOOL == 0) {
            double dw = t * GZ.L;
            for (int q = 0; q < 3; q++) v[q] = GD.v0[q] + GZ.ax[k][q] * dw;
            for (int q = 0; q < 3; q++) v[q] = snapv ? round(v[q] * 2) / 2 : round(v[q] * 1000) / 1000;
        }
        /* 세계에서 옮긴 만큼 → 돌리기 전 좌표 */
        else {
            double dw = t * GZ.L, R[9], d[3];
            rotMat(ND[SELN].r, R);
            for (int q = 0; q < 3; q++) d[q] = GZ.ax[k][q] * dw;
            for (int q = 0; q < 3; q++) {
                v[12 + q] = GD.v0[12 + q] + R[q] * d[0] + R[3 + q] * d[1] + R[6 + q] * d[2];
                v[12 + q] = snapv ? round(v[12 + q] * 10) / 10 : round(v[12 + q] * 1000) / 1000;
            }
        }
    }
    applyVals(v, 0);
}

/* 오른쪽 위 작은 메뉴 (GDI 선 그림) */
static void gtIcon(HDC dc, int t, int x, int y, int s, COLORREF c) {
    HPEN pn = CreatePen(PS_SOLID, S(2) > 2 ? S(2) : 2, c);
    HGDIOBJ op = SelectObject(dc, pn), ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    int cx = x + s / 2, cy = y + s / 2, r = s * 3 / 10, h = S(3);
    if (t == 0) {
        MoveToEx(dc, cx - r, cy, NULL);
        LineTo(dc, cx + r + 1, cy);
        MoveToEx(dc, cx, cy - r, NULL);
        LineTo(dc, cx, cy + r + 1);
        POINT A[4][3] = {{{cx + r - h, cy - h}, {cx + r, cy}, {cx + r - h, cy + h}},
                         {{cx - r + h, cy - h}, {cx - r, cy}, {cx - r + h, cy + h}},
                         {{cx - h, cy - r + h}, {cx, cy - r}, {cx + h, cy - r + h}},
                         {{cx - h, cy + r - h}, {cx, cy + r}, {cx + h, cy + r - h}}};
        for (int i = 0; i < 4; i++) Polyline(dc, A[i], 3);
    } else if (t == 1) {
        Rectangle(dc, cx - r, cy - r / 4, cx + r / 4, cy + r);
        MoveToEx(dc, cx, cy, NULL);
        LineTo(dc, cx + r, cy - r);
        POINT a[3] = {{cx + r - h * 2, cy - r}, {cx + r, cy - r}, {cx + r, cy - r + h * 2}};
        Polyline(dc, a, 3);
    } else if (t == 2) {
        Arc(dc, cx - r, cy - r, cx + r, cy + r, cx + r, cy - r / 2, cx + r, cy + r / 2);
        POINT a[3] = {{cx + r - h, cy + r / 2 - h * 2}, {cx + r - 1, cy + r / 2}, {cx + r + h * 2 - 2, cy + r / 2 - h}};
        Polyline(dc, a, 3);
    } else {
        SelectObject(dc, op);
        DeleteObject(pn);
        pn = CreatePen(PS_SOLID, 2, RGB(255, 209, 102));
        SelectObject(dc, pn);
        Ellipse(dc, cx - r * 2 / 3, cy - r * 2 / 3, cx + r * 2 / 3 + 1, cy + r * 2 / 3 + 1);
        MoveToEx(dc, cx - r, cy, NULL);
        LineTo(dc, cx + r + 1, cy);
        MoveToEx(dc, cx, cy - r, NULL);
        LineTo(dc, cx, cy + r + 1);
    }
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(pn);
}

static const wchar_t *GKEY[4] = {L"G_MOVE", L"G_SCALE", L"G_ROT", L"G_PIVOT"};

static void drawTools(HDC dc, int W) {
    int s = S(24), g = S(3), x0 = W - S(6) - 4 * s - 3 * g, y = S(6), dw = S(30);
    if (TREEB && x0 - dw - S(6) < TREER) y = TREEB + S(6);
    glass(dc, x0 - dw - S(6), y - S(3), W - S(3), y + s + S(3), H->color(JDH_C_PANEL), 190);
    if (!LAYERCAKE_ON) {
        int dx = x0 - dw - S(3);
        chip(dc, dx, y, dx + dw, y + s, DIM2 ? L"2D" : L"3D", DIM2, isHov(K_TOOL, 4), K_TOOL, 4);
        if (isHov(K_TOOL, 4)) {
            HGDIOBJ of = SelectObject(dc, FS);
            txt(dc, T(DIM2 ? L"TO3D" : L"TO2D"), x0 - S(160), y + s + S(4), W - S(6), y + s + S(20),
                H->color(JDH_C_TEXT), DT_RIGHT);
            SelectObject(dc, of);
        }
    }
    for (int i = 0; i < 4; i++) {
        int x = x0 + i * (s + g), on = GTOOL == i, hv = isHov(K_TOOL, i);
        if (on || hv) {
            RECT q = {x, y, x + s, y + s};
            HBRUSH b =
                CreateSolidBrush(on ? H->color(JDH_C_ACCENT) : mix(H->color(JDH_C_PANEL), H->color(JDH_C_TEXT), 40));
            FillRect(dc, &q, b);
            DeleteObject(b);
        }
        gtIcon(dc, i, x, y, s, on ? RGB(255, 255, 255) : H->color(JDH_C_TEXT));
        addHit(x, y, x + s, y + s, K_TOOL, i);
        if (hv) {
            HGDIOBJ of = SelectObject(dc, FS);
            txt(dc, T(GKEY[i]), x0 - S(120), y + s + S(4), W - S(6), y + s + S(20), H->color(JDH_C_TEXT), DT_RIGHT);
            SelectObject(dc, of);
        }
    }
}
