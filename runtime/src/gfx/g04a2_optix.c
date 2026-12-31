/* g04a2_optix.c — optix 명령 · YunMint · 모델과 재질 찾기
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static int opxCall(Node *c, Env *env, const char *n) {
    needObj(c);
    if (IS("setObjAfI")) { /* opx.setObjAfI("id", 켬, 진하기, 남는 시간 (초), 간격 (픽셀)) — 잔상 · 2D · 3D */
        Obj *o = objOf(idArg(c, 0, env), c);
        double on = numArg(c->args.v[1], env), st = numArg(c->args.v[2], env), se = numArg(c->args.v[3], env),
               ga = numArg(c->args.v[4], env);
        if (o->kind == OK_F3D)
            RT(c, "'%s' 은(는) 3D 모델의 면이라 잔상을 따로 둘 수 없습니다 — 모델 id 를 넣으십시오", o->id);
        if (!(st >= 0 && st <= 1)) RT(c->args.v[2], "잔상의 진하기는 0 ~ 1 입니다 (받은 값: %g)", st);
        if (!(se > 0 && se <= 10))
            RT(c->args.v[3], "잔상이 남는 시간은 0 보다 크고 10 이하인 초입니다 (받은 값: %g)", se);
        if (!(ga >= 1 && ga <= 10000))
            RT(c->args.v[4], "잔상의 간격은 1 이상인 픽셀 수 (정수) 입니다 (받은 값: %g)", ga);
        rd_afi_set(o, on ? st : 0, se, (int)ga);
        redraw();
        return S_OK;
    }
    if (!gfx_oje()) return opxCall2(c, env, n);
    if (IS("setLight")) { /* opx.setLight([x, y, z], 세기, "#색"[, 방향 [dx, dy, dz] 또는 "비출 모델 id", 원뿔 각 (도)]) */
        if (nOPX >= OPX_MAX) RT(c, "optix 빛은 %d 개까지입니다 (opx.clearLights() 로 비울 수 있음)", OPX_MAX);
        OpxL L;
        memset(&L, 0, sizeof L);
        mat13(c->args.v[0], env, L.p);
        L.s = numArg(c->args.v[1], env);
        if (!(L.s > 0 && L.s <= 1000))
            RT(c->args.v[1], "빛의 세기는 0 보다 크고 1000 이하입니다 (1 = 횃불 · 받은 값: %g)", L.s);
        char cc[8];
        colorArg(c->args.v[2], env, cc);
        hexRgb(cc, L.c);
        for (int q = 0; q < 3; q++) L.c[q] /= 255;
        if (c->args.n == 5) {
            Value v = ev(c->args.v[3], env);
            if (v.k == V_STR) {
                Obj *t = objOf(v.u.s, c->args.v[3]);
                (void)t;
                snprintf(L.aim, sizeof L.aim, "%s", v.u.s);
            } else if (v.k == V_MAT && v.u.m->r == 1 && v.u.m->c == 3) {
                memcpy(L.d, v.u.m->d, sizeof L.d);
                double l = sqrt(L.d[0] * L.d[0] + L.d[1] * L.d[1] + L.d[2] * L.d[2]);
                if (l < 1e-9) {
                    v_free(&v);
                    RT(c->args.v[3], "방향 [dx, dy, dz] 가 0 입니다");
                }
                for (int q = 0; q < 3; q++) L.d[q] /= l;
            } else {
                char *k = kind_txt(v);
                RT(c->args.v[3], "방향에는 [dx, dy, dz] 나 비출 모델 id (문자열) 를 넣습니다 (받은 값: %s)", k);
            }
            v_free(&v);
            L.ang = numArg(c->args.v[4], env);
            if (!(L.ang > 0 && L.ang < 180))
                RT(c->args.v[4], "원뿔 각은 0 보다 크고 180 보다 작은 도입니다 (전체 각 · 받은 값: %g)", L.ang);
            L.spot = 1;
        }
        OPX[nOPX++] = L;
        OPX_VER++;
        redraw();
        return S_OK;
    }
    if (IS("clearLights")) {
        nOPX = 0;
        OPX_VER++;
        redraw();
        return S_OK;
    }
    if (IS("setSpark")) { /* opx.setSpark([x, y, z], "#색", 반지름, 세기, 켜지는 ms, 꺼지는 ms) — 화소마다 빛나는 불꽃 (가산 블렌딩) + 그동안 둘레를 비춤 · 끝나면 저절로 사라짐 */
        OpxSpark S;
        memset(&S, 0, sizeof S);
        mat13(c->args.v[0], env, S.p);
        int o = c->args.n == 8
                    ? 2
                    : 0; /* 8 개 = [x, y, z] 뒤에 방향 (빛처럼 [dx, dy, dz] 또는 "모델 id") + 원뿔 각 (도 · 전체) */
        if (o) {
            Value v = ev(c->args.v[1], env);
            if (v.k == V_STR) {
                Obj *t = objOf(v.u.s, c->args.v[1]);
                (void)t;
                snprintf(S.aim, sizeof S.aim, "%s", v.u.s);
            } else if (v.k == V_MAT && v.u.m->r == 1 && v.u.m->c == 3) {
                memcpy(S.d, v.u.m->d, sizeof S.d);
                double l = sqrt(S.d[0] * S.d[0] + S.d[1] * S.d[1] + S.d[2] * S.d[2]);
                if (l < 1e-9) {
                    v_free(&v);
                    RT(c->args.v[1], "방향 [dx, dy, dz] 가 0 입니다");
                }
                for (int q = 0; q < 3; q++) S.d[q] /= l;
            } else {
                char *k = kind_txt(v);
                RT(c->args.v[1], "방향에는 [dx, dy, dz] 나 모델 id (문자열) 를 넣습니다 (받은 값: %s)", k);
            }
            v_free(&v);
            S.dir = 1;
            S.ang = numArg(c->args.v[2], env);
            if (!(S.ang > 0 && S.ang < 180))
                RT(c->args.v[2], "원뿔 각은 0 보다 크고 180 보다 작은 도입니다 (전체 각 · 받은 값: %g)", S.ang);
        }
        char cc[8];
        colorArg(c->args.v[1 + o], env, cc);
        hexRgb(cc, S.c);
        for (int q = 0; q < 3; q++) S.c[q] /= 255;
        S.rad = numArg(c->args.v[2 + o], env);
        if (!(S.rad > 0 && S.rad <= 1e5)) RT(c->args.v[2 + o], "불꽃 반지름은 0 보다 큽니다 (받은 값: %g)", S.rad);
        S.str = numArg(c->args.v[3 + o], env);
        if (!(S.str > 0 && S.str <= 1000))
            RT(c->args.v[3 + o], "불꽃 세기는 0 보다 크고 1000 이하입니다 (받은 값: %g)", S.str);
        double g = numArg(c->args.v[4 + o], env), d = numArg(c->args.v[5 + o], env);
        if (!(g >= 0 && g <= 600000)) RT(c->args.v[4 + o], "켜지는 시간은 0 ~ 600000 ms 입니다 (받은 값: %g)", g);
        if (!(d >= 0 && d <= 600000)) RT(c->args.v[5 + o], "꺼지는 시간은 0 ~ 600000 ms 입니다 (받은 값: %g)", d);
        if (g + d < 1) RT(c->args.v[5 + o], "켜지는 시간 + 꺼지는 시간이 0 이면 보이지 않습니다");
        S.gen = (int)g;
        S.dem = (int)d;
        S.t0 = perf_now();
        /* 가득하면 가장 오래된 것을 뺌 */
        if (nSPKS >= SPARK_MAX) {
            memmove(SPKS, SPKS + 1, sizeof(OpxSpark) * (SPARK_MAX - 1));
            nSPKS--;
        }
        SPKS[nSPKS++] = S;
        redraw();
        return S_OK;
    }
    if (IS("setLaser")) { /* opx.setLaser("id", [x, y, z], [dx, dy, dz] 또는 "오브젝트 id", 세기, "#색", 굵기) — 같은 id = 바꿈 */
        Node **A = c->args.v;
        char *id = strArg(A[0], env);
        if (!*id) RT(A[0], "레이저의 이름이 비어 있습니다");
        OpxLaser Z;
        memset(&Z, 0, sizeof Z);
        snprintf(Z.id, sizeof Z.id, "%s", id);
        free(id);
        mat13(A[1], env, Z.p);
        Value v = ev(A[2], env);
        if (v.k == V_STR) {
            Obj *t = objOf(v.u.s, A[2]);
            (void)t;
            snprintf(Z.aim, sizeof Z.aim, "%s", v.u.s);
        } else if (v.k == V_MAT && v.u.m->r == 1 && v.u.m->c == 3) {
            memcpy(Z.d, v.u.m->d, sizeof Z.d);
            double l = sqrt(Z.d[0] * Z.d[0] + Z.d[1] * Z.d[1] + Z.d[2] * Z.d[2]);
            if (!(l > 1e-9)) {
                v_free(&v);
                RT(A[2], "방향 [dx, dy, dz] 가 0 입니다");
            }
            for (int q = 0; q < 3; q++) Z.d[q] /= l;
        } else {
            char *k = kind_txt(v);
            RT(A[2], "방향에는 [dx, dy, dz] 나 겨눌 오브젝트 id (문자열) 를 넣습니다 (받은 값: %s)", k);
        }
        v_free(&v);
        Z.s = numArg(A[3], env);
        if (!(Z.s > 0 && Z.s <= 100))
            RT(A[3], "레이저의 세기는 0 보다 크고 100 이하입니다 (1 = 보통 · 받은 값: %g)", Z.s);
        char cc[8];
        colorArg(A[4], env, cc);
        hexRgb(cc, Z.c);
        for (int q = 0; q < 3; q++) Z.c[q] /= 255;
        /* 보이는 지름 ≈ 가우스 굵기의 4 배 */
        double w = numArg(A[5], env);
        if (!(w > 0 && w <= 10)) RT(A[5], "레이저의 굵기는 0 보다 크고 10 이하입니다 (받은 값: %g)", w);
        Z.w = w / 4;
        /* [30, 0] = 부채꼴 · [30, 30] = 원뿔 */
        if (c->args.n > 6) {
            mat12(A[6], env, Z.sp);
            if (!(Z.sp[0] >= 0 && Z.sp[0] <= 120 && Z.sp[1] >= 0 && Z.sp[1] <= 120))
                RT(A[6], "퍼지는 각도 [가로, 세로] 는 0 ~ 120 도입니다 (받은 값: [%g, %g])", Z.sp[0], Z.sp[1]);
        }
        int k = 0;
        while (k < nLZR && strcmp(LZR[k].id, Z.id)) k++;
        if (k == LASER_MAX) RT(c, "레이저는 %d 개까지입니다 (opx.offLaser 로 지울 수 있음)", LASER_MAX);
        LZR[k] = Z;
        if (k == nLZR) nLZR++;
        redraw();
        return S_OK;
    }
    if (IS("offLaser")) {
        char *id = strArg(c->args.v[0], env);
        int k = 0;
        while (k < nLZR && strcmp(LZR[k].id, id)) k++;
        if (k == nLZR) RT(c->args.v[0], "레이저 '%s' 이(가) 없습니다", id);
        free(id);
        nLZR--;
        memmove(LZR + k, LZR + k + 1, sizeof(OpxLaser) * (size_t)(nLZR - k));
        redraw();
        return S_OK;
    }
    if (IS("setAirFog")) { /* opx.setAirFog(진하기, "#색") — 레이저가 보이는 공기의 뿌연 정도 */
        double k = numArg(c->args.v[0], env);
        if (!(k >= 0 && k <= 10)) RT(c->args.v[0], "공기 안개의 진하기는 0 ~ 10 입니다 (0 = 맑음 · 받은 값: %g)", k);
        char cc[8];
        colorArg(c->args.v[1], env, cc);
        double q[3];
        hexRgb(cc, q);
        OPX_AIR = k;
        for (int j = 0; j < 3; j++) OPX_AIRC[j] = q[j] / 255;
        redraw();
        return S_OK;
    }
    if (IS("setObjGlow")) { /* opx.setObjGlow("id", 세기, bit) — 오브젝트 겉면이 제 색으로 빛나고 (발광) 그 자리에서 둘레를 비춤 (opx.setLight 와 같은 세기 식 · 닿는 거리 24 √세기) · false = 끔 */
        Obj *o = objOf(idArg(c, 0, env), c);
        if (!o) return S_OK;
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (o->kind != OK_M3D || !o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        double s = numArg(c->args.v[1], env);
        if (!(s >= -1 && s <= 1000))
            RT(c->args.v[1],
               "빛의 세기는 -1 ~ 1000 입니다 (0 = 형광 · -1 쪽으로 갈수록 형광이 줄어 -1 = 보통 물체 · 0 보다 크면 둘레도 비춤 · 1 = 횃불 · 받은 값: %g)",
               s);
        int on = numArg(c->args.v[2], env) != 0, k = -1;
        for (int i = 0; i < nOGLOW; i++)
            if (!strcmp(OGLOW_ID[i], o->id)) k = i;
        if (on) {
            if (k < 0) {
                if (nOGLOW >= OGLOW_MAX) RT(c, "빛나는 오브젝트는 %d 개까지입니다", OGLOW_MAX);
                k = nOGLOW++;
                snprintf(OGLOW_ID[k], sizeof OGLOW_ID[k], "%s", o->id);
            }
            OGLOW_S[k] = s;
            /* 겉면 = 제 색으로 발광 */
            double q[3];
            hexRgb(o->color, q);
            o->m3->fluo = fmin(1, 1 + s);
            o->m3->glow =
                s > 0 ? 0.12 * fmin(1, s)
                      /* -1 ~ 0 = 형광 정도 (0 = 빛 · 그늘 없이 제 색 그대로 · -1 = 보통) · 0 보다 크면 조금 더 밝게 +
                     * 둘레를 비춤 */
                      : 0;
            for (int j = 0; j < 3; j++) o->m3->glowC[j] = q[j] / 255.0;
        } else {
            if (k >= 0) {
                memmove(OGLOW_ID + k, OGLOW_ID + k + 1, sizeof OGLOW_ID[0] * (nOGLOW - k - 1));
                memmove(OGLOW_S + k, OGLOW_S + k + 1, sizeof(double) * (nOGLOW - k - 1));
                nOGLOW--;
            }
            o->m3->glow = 0;
            o->m3->fluo = 0;
        }
        OPX_VER++;
        redraw();
        return S_OK;
    }
    if (IS("setObjBlend")) { /* opx.setObjBlend("id", bit) — 그 오브젝트의 색을 뒤에 더함 (가산 블렌딩 · 빛 · 불 · 유령) · false = 보통 */
        Obj *o = objOf(idArg(c, 0, env), c);
        if (!o) return S_OK;
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        /* 3D 장면 위의 2D 오브젝트 */
        if (o->kind != OK_M3D && o->kind != OK_F3D) {
            o->bm = numArg(c->args.v[1], env) != 0 ? 1 : 0;
            redraw();
            return S_OK;
        }
        if (o->kind != OK_M3D || !o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        o->m3->blend = numArg(c->args.v[1], env) != 0;
        redraw();
        return S_OK;
    }
    /* 사실적 투명: 두께만큼 흡수 · 굴절 · 산란 · 한 몸 안의 경계 · 접합부 색 없음 (깊이 버퍼 그리기) */
    if (IS("setRealTransp")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        if (!o) return S_OK;
        if (!o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        o->m3->rtr = numArg(c->args.v[1], env) != 0;
        redraw();
        return S_OK;
    }
    if (IS("setObjRefract")) { /* opx.setObjRefract("id", 굴절률) — 사실적 투명 물체의 굴절률 (1 = 안 꺾임 · 물 1.33 · 유리 1.5 · 다이아몬드 2.42 · 기본 1.4) · 색 갈라짐도 이 값을 따름 */
        Obj *o = objOf(idArg(c, 0, env), c);
        if (!o) return S_OK;
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (!o) return S_OK;
        if (!o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        double v = numArg(c->args.v[1], env);
        if (!(v >= 1 && v <= 3)) RT(c, "optix: 굴절률은 1 ~ 3 이어야 합니다 (받은 값 %g)", v);
        o->m3->ior = (float)v;
        redraw();
        return S_OK;
    }
    if (IS("setBlendMode") ||
        IS("setBlentMode")) { /* opx.setBlendMode(mode, "id") — 0 보통 · 1 더하기 · 2 곱하기 · 3 스크린 · 4 오버레이 · 5 빼기 · 6 색만 · 7 밝기만 · id 가 "" (또는 없음) 이면 따로 정하지 않은 모든 3D 오브젝트 */
        int m = (int)numArg(c->args.v[0], env);
        if (m < 0 || m > 7) RT(c, "optix: 섞기 방식은 0 ~ 7 입니다 (지금 %d)", m);
        const char *id = c->args.n > 1 ? idArg(c, 1, env) : "";
        if (!id || !*id) {
            OPX_BLEND = m;
            redraw();
            return S_OK;
        }
        Obj *o = objOf(id, c);
        if (!o) return S_OK;
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (!o) return S_OK;
        if (o->kind != OK_M3D && o->kind != OK_F3D) {
            o->bm = m ? m : 8;
            redraw();
            return S_OK;
        }
        if (!o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        o->m3->blend = m ? m : 8;
        redraw();
        return S_OK;
    }
    if (IS("setRefraction")) { /* opx.setRefraction(bit, "id") — 사실적 투명 물체의 빛 꺾임 켜기 · 끄기 (끄면 굴절률 1 = 곧게 지나감) · id 가 "" 이면 전체 (모든 물체의 따로 정한 값도 지움) */
        int on = numArg(c->args.v[0], env) != 0;
        const char *id = c->args.n > 1 ? idArg(c, 1, env) : "";
        if (!id || !*id) {
            OPX_REFR = on;
            FOR_OBJ(q) if (q->m3) q->m3->refr = 0;
            redraw();
            return S_OK;
        }
        Obj *o = objOf(id, c);
        if (!o) return S_OK;
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (!o) return S_OK;
        if (!o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        o->m3->refr = on ? 1 : 2;
        redraw();
        return S_OK;
    }
    if (IS("setObjMetal")) { /* opx.setObjMetal("id", 반사율 0 ~ 1, 색) — 주변 (하늘 · 땅) 을 비추는 금속 + 금속 색 반짝임 · 0 = 끔 */
        Obj *o = objOf(idArg(c, 0, env), c);
        if (!o) return S_OK;
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (o->kind != OK_M3D || !o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        double k = numArg(c->args.v[1], env);
        if (!(k >= 0 && k <= 1)) RT(c->args.v[1], "반사율은 0 ~ 1 입니다 (받은 값: %g)", k);
        char cc[8];
        colorArg(c->args.v[2], env, cc);
        double q[3];
        hexRgb(cc, q);
        o->m3->metal = k;
        if (k > 0 && o->m3->pb) {
            o->m3->pb = 0;
            rd_mat_changed();
        }
        for (int i = 0; i < 3; i++) o->m3->metalC[i] = q[i] / 255.0;
        redraw();
        return S_OK;
    }
    /* 사실적 투명의 투명한 정도: 1 = 유리처럼 (기본) · 0 = 불투명 (두께만큼 흡수 · 산란이 세짐) */
    if (IS("setRealTransRate")) {
        double r = numArg(c->args.v[0], env);
        if (!(r >= 0 && r <= 1)) RT(c->args.v[0], "투명 비율은 0 ~ 1 입니다 (받은 값: %g)", r);
        OPX_TR = r;
        redraw();
        return S_OK;
    }
    /* opx.setMaterial("id", 금속 0 ~ 1, 거칠기 0 ~ 1) — 현실적인 재질 (빛 · 하늘 · 땅 반사를 화소마다) · 마지막에
     * 부른 쪽이 이김 (setObjMetal 과) */
    if (IS("setMaterial") || IS("setMaterialMap")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        if (!o) return S_OK;
        if (o->kind == OK_F3D && o->m3) o = objOf(o->m3->owner, c);
        if (o->kind != OK_M3D || !o->m3) RT(c, "optix: '%s' 은(는) 3D 오브젝트가 아닙니다", o->id);
        M3 *m = o->m3;
        if (IS("setMaterial")) {
            double k = numArg(c->args.v[1], env), r = numArg(c->args.v[2], env);
            if (!(k >= 0 && k <= 1)) RT(c->args.v[1], "금속 정도는 0 ~ 1 입니다 (받은 값: %g)", k);
            if (!(r >= 0 && r <= 1)) RT(c->args.v[2], "거칠기는 0 ~ 1 입니다 (받은 값: %g)", r);
            if (!m->pb) {
                m->pb = 1;
            }
            m->pbM = (float)k;
            m->pbR = (float)r;
            m->metal = 0;
            rd_mat_changed();
            redraw();
            return S_OK;
        }
        static const char *KN[5] = {"normal", "rough", "metal", "ao", "glow"};
        char *kn = strArg(c->args.v[1], env);
        int k = 0;
        while (k < 5 && strcmp(kn, KN[k])) k++;
        if (k == 5)
            RT(c->args.v[1],
               "그림 종류는 \"normal\" · \"rough\" · \"metal\" · \"ao\" · \"glow\" 입니다 (받은 값: '%s')", kn);
        free(kn);
        char *f = strArg(c->args.v[2], env);
        void *im = NULL;
        if (*f) {
            const char *ip = imgPathOf(f);
            if (!ip || !proj_file(ip)) RT(c->args.v[2], "그림 '%s' 이(가) 프로젝트에 없습니다", f);
            im = imgOf(ip, c->args.v[2])->img;
        }
        free(f);
        if (!m->pb) {
            m->pb = 1;
            m->pbM = m->pbR = -1;
        }
        m->pbt[k] = im;
        m->metal = 0;
        rd_mat_changed();
        redraw();
        return S_OK;
    }
    /* opx.setHDR(bit) — 3D 를 16 비트로 그린 뒤 끝에서 화면 색으로 */
    if (IS("setHDR")) {
        OPX_HDR = numArg(c->args.v[0], env) != 0;
        rd_mat_changed();
        redraw();
        return S_OK;
    }
    if (IS("setExposure")) {
        double x = numArg(c->args.v[0], env);
        if (!(x >= 0 && x <= 32)) RT(c->args.v[0], "노출은 0 ~ 32 입니다 (0 = 자동 · 받은 값: %g)", x);
        OPX_EXPO = x;
        redraw();
        return S_OK;
    }
    if (IS("setToneMap")) {
        int k = (int)numArg(c->args.v[0], env);
        if (k < 0 || k > 2) RT(c->args.v[0], "톤매핑은 0 (없음) · 1 (부드럽게) · 2 (영화) 입니다 (받은 값: %d)", k);
        OPX_TONE = k;
        redraw();
        return S_OK;
    }
    if (IS("setEnvMap")) { /* opx.setEnvMap("sky.hdr") — 재질에 비치는 둘레 · "" = 지금 하늘 · 비우면 끔 */
        if (c->args.n == 0) {
            rd_env_map(NULL, 0);
            redraw();
            return S_OK;
        }
        char *f = strArg(c->args.v[0], env);
        if (!*f) {
            free(f);
            rd_env_map((const unsigned char *)"", 0);
            redraw();
            return S_OK;
        }
        extern const unsigned char *proj_bytes(const char *path, size_t *len);
        size_t len = 0;
        const unsigned char *b = proj_bytes(f, &len);
        if (!b) RT(c->args.v[0], "환경 그림 '%s' 이(가) 프로젝트에 없습니다", f);
        if (!len || !rd_env_map(b, (int)len))
            RT(c->args.v[0], "환경 그림 '%s' 을(를) 읽지 못했습니다 (.hdr · png · jpg 를 씁니다)", f);
        free(f);
        redraw();
        return S_OK;
    }
    if (IS("setReflectZone")) {
        double p[3], s[3];
        mat13(c->args.v[0], env, p);
        mat13(c->args.v[1], env, s);
        for (int q = 0; q < 3; q++)
            if (!(s[q] > 0)) RT(c->args.v[1], "반사 구역의 크기는 0 보다 커야 합니다 (받은 값: %g)", s[q]);
        char *id = strArg(c->args.v[2], env);
        if (!*id) RT(c->args.v[2], "반사 구역의 이름이 비어 있습니다");
        if (!rd_env_zone(id, p, s)) RT(c, "반사 구역은 8 개까지입니다");
        free(id);
        redraw();
        return S_OK;
    }
    if (IS("offReflectZone")) {
        char *id = strArg(c->args.v[0], env);
        if (!rd_env_zone_off(id)) RT(c->args.v[0], "반사 구역 '%s' 이(가) 없습니다", id);
        free(id);
        redraw();
        return S_OK;
    }
    if (IS("setQuality")) { /* opx.setQuality(0 ~ 3) — 고퀄리티 기능 묶음 · 뒤에 하나씩 따로 켜고 끌 수 있음 */
        int k = (int)numArg(c->args.v[0], env);
        if (k < 0 || k > 3) RT(c->args.v[0], "품질은 0 ~ 3 입니다 (받은 값: %d)", k);
        OPX_HDR = k >= 1;
        OPX_TONE = k >= 3 ? 2 : k >= 1 ? 1 : 0;
        OPX_PX = OPX_SHADOW = OPX_AO = k >= 2;
        OPX_BLOOM = k >= 3;
        if (OPX_ENV != 2 && (k >= 2) != (OPX_ENV == 1)) rd_env_map(k >= 2 ? (const unsigned char *)"" : NULL, 0);
        OPX_VER++;
        rd_mat_changed();
        redraw();
        return S_OK;
    }
    /* 바다 · 호수 속에서 보이는 햇빛 (GL · HTML) */
    if (IS("setWaterRay")) {
        double k = numArg(c->args.v[0], env);
        if (!(k >= 0 && k <= 10)) RT(c->args.v[0], "물속 빛기둥의 세기는 0 ~ 10 입니다 (0 = 끔 · 받은 값: %g)", k);
        OPX_WRAY = k;
        redraw();
        return S_OK;
    }
    /* opx.setGodRay(float) — 해 그림자 지도를 따라 비치는 빛줄기 (그림자를 함께 켬) */
    if (IS("setGodRay")) {
        double k = numArg(c->args.v[0], env);
        if (!(k >= 0)) RT(c->args.v[0], "빛줄기의 세기는 0 보다 크거나 같아야 합니다 (받은 값: %g)", k);
        OPX_GOD = k;
        if (k > 0) OPX_SHADOW = 1;
        redraw();
        return S_OK;
    }
    /* opx.setIndirect(float) — 물체에 맞고 튄 빛이 둘레를 물들임 (하늘빛은 트인 만큼만 · 해 그림자를 함께 켬) */
    if (IS("setIndirect")) {
        double k = numArg(c->args.v[0], env);
        if (!(k >= 0 && k <= 10)) RT(c->args.v[0], "간접광의 세기는 0 ~ 10 입니다 (0 = 끔 · 받은 값: %g)", k);
        OPX_GI = k;
        if (k > 0) OPX_SHADOW = 1;
        OPX_VER++;
        redraw();
        return S_OK;
    }
    /* opx.setAO(bit) — 구석 · 틈 · 맞닿은 곳이 어두워짐 (화면 공간 둘레 가림) */
    if (IS("setAO")) {
        OPX_AO = numArg(c->args.v[0], env) != 0;
        redraw();
        return S_OK;
    }
    /* opx.setShadow(bit) — 해 (빛 방향) 그림자 지도 */
    if (IS("setShadow")) {
        OPX_SHADOW = numArg(c->args.v[0], env) != 0;
        OPX_VER++;
        redraw();
        return S_OK;
    }
    /* opx.setShadowLevel(1 ~ 3) — 해 그림자 품질: 1 두 장 (기본) · 2 거리별 세 장 (멀리까지) · 3 거기에 멀어질수록
     * 번지는 가장자리 */
    if (IS("setShadowLevel")) {
        int k = (int)numArg(c->args.v[0], env);
        if (k < 1 || k > 3) RT(c->args.v[0], "그림자 품질은 1 ~ 3 입니다 (받은 값: %d)", k);
        OPX_SHLV = k;
        OPX_VER++;
        redraw();
        return S_OK;
    }
    /* opx.setLightShadow(bit) — 카메라에 가까운 점광 · 원뿔 빛 네 개까지 그림자 (GPU 그리기 · 빛을 화소마다 셈함) */
    if (IS("setLightShadow")) {
        OPX_LSH = numArg(c->args.v[0], env) != 0;
        OPX_VER++;
        redraw();
        return S_OK;
    }
    /* opx.setBloom(bit) — 밝은 곳이 둘레로 번짐 (블룸) */
    if (IS("setBloom")) {
        OPX_BLOOM = numArg(c->args.v[0], env) != 0;
        redraw();
        return S_OK;
    }
    /* opx.setShader(bit) — 사실적 빛 (사실적 투명 · 굴절 · 금속 반사 · 거울 · 화소 빛) 켜기 · 끄기 (기본 1) · 끄면
     * 보통 반투명 · 보통 색 */
    if (IS("setShader")) {
        OPX_SHADER = numArg(c->args.v[0], env) != 0;
        OPX_VER++;
        redraw();
        return S_OK;
    }
    /* 1 = 해 · optix 빛을 화소마다 (GPU 그리기 · 그림자 광선을 켜면 그 빛은 꼭짓점 그대로) */
    if (IS("setPixeLight")) {
        OPX_PX = numArg(c->args.v[0], env) != 0;
        OPX_VER++;
        redraw();
        return S_OK;
    }
    /* 1 = 그림자 광선 (동굴 바위 · 지형 · 모델) · 0 = 그림자 없음 (빠름) */
    if (IS("setRayTrace")) {
        OPX_RT = numArg(c->args.v[0], env) != 0;
        OPX_VER++;
        redraw();
        return S_OK;
    }
    RT(c, "optix 에 '%s' 명령어가 없습니다", n);
    return S_OK;
}

static void yunTarget(Node *a, Env *env, double *out) { /* "모델 id" 또는 [x, y, z] */
    Value v = ev(a, env);
    if (v.k == V_STR) {
        Obj *t = objOf(v.u.s, a);
        if (t->kind == OK_F3D && t->m3) t = objOf(t->m3->owner, a);
        if (t->kind != OK_M3D || !t->m3) RT(a, "'%s' 은(는) 3D 모델이 아닙니다", t->id);
        out[0] = t->pos[0];
        out[1] = t->pos[1];
        out[2] = t->m3->z;
        v_free(&v);
        return;
    }
    if (v.k == V_MAT && v.u.m->r == 1 && v.u.m->c == 3) {
        memcpy(out, v.u.m->d, sizeof(double) * 3);
        v_free(&v);
        return;
    }
    char *k = kind_txt(v);
    RT(a, "lookAt 에는 모델 id (문자열) 나 [x, y, z] 를 넣습니다 (받은 값: %s)", k);
}

static int yunCall(Node *c, Env *env, const char *n) {
    if (IS("setUpCam")) {
        if (!yunOn) {
            yunOn = 1;
            capYun = 8;
            YUN = jb_calloc(sizeof(Yun) * capYun);
            YUN[0].name = jb_in("default");
            YUN[0].c = CAM3;
            nYun = 1;
            yunMain = 0;
            rt_sys("YunMint: 3D 카메라 기능 활성화 (cam.default)");
        }
        return S_OK;
    }
    if (!yunOn) RT(c, "카메라 기능이 꺼져 있습니다 — 먼저 %s.setUpCam(); 을 실행하십시오", c->lib);
    if (!c->sub && IS("followObj"))
        return yunLook(c, env, yunMain, c->args.v[0]); /* yun.followObj("id") = 메인 카메라 */
    if (!c->sub && IS("followOut")) return yunLook(c, env, yunMain, NULL);
    char *nm = strArg(c->args.v[0], env);
    if (!*nm || strpbrk(nm, "<>."))
        RT(c->args.v[0], "카메라 이름이 올바르지 않습니다 (비어 있거나 < > . 이 들어감): \"%s\"", nm);
    const char *id = jb_in(nm);
    free(nm);
    int i = -1;
    for (int q = 0; q < nYun; q++)
        if (YUN[q].name == id) i = q;
    if (IS("setCam")) {
        if (i >= 0) RT(c->args.v[0], "카메라 '%s' 이(가) 이미 있습니다", id);
        if (nYun == capYun) {
            capYun *= 2;
            YUN = jb_realloc(YUN, sizeof(Yun) * capYun);
        }
        memset(&YUN[nYun], 0, sizeof(Yun));
        YUN[nYun].name = id;
        YUN[nYun].c = CAM3;
        YUN[nYun].c.zoom = 1;
        nYun++;
        return S_OK;
    }
    if (i < 0)
        RT(c->args.v[0], "카메라 '%s' 이(가) 없습니다 (%s.setCam(\"%s\"); 으로 먼저 만드십시오)", id, c->lib, id);
    Yun *y = &YUN[i];
    Cam3 *k = ycam(i);
    if (IS("setMainCamas")) {
        if (i != yunMain) {
            Cam3 g = CAM3;
            YUN[yunMain].c = CAM3;
            CAM3 = y->c;
            yunMain = i;
            /* 빛 · 끌기는 카메라와 따로 */
            memcpy(CAM3.light, g.light, sizeof g.light);
            CAM3.amb = g.amb;
            CAM3.drag = g.drag;
            redraw();
        }
        return S_OK;
    }
    if (IS("setZoom")) {
        double z = numArg(c->args.v[1], env);
        if (!(z > 0)) {
            char *s = fmt_any(v_num(z));
            RT(c->args.v[1], "배율은 0 보다 커야 합니다 (받은 값: %s)", s);
        }
        k->zoom = z;
        if (i == yunMain) redraw();
        return S_OK;
    }
    if (IS("moveCamto")) {
        double to[3];
        mat13(c->args.v[1], env, to);
        double ms = c->forExpr ? numArg(c->forExpr, env) : 0;
        if (!(ms >= 0)) {
            char *s = fmt_any(v_num(ms));
            RT(c->forExpr, "이동 시간은 0 이상이어야 합니다 (받은 값: %s)", s);
        }
        y->follow = NULL;
        if (ms == 0) {
            y->mv = 0;
            yunMoveTo(k, to);
            camFromEyeK(k);
            if (i == yunMain) redraw();
            return S_OK;
        }
        memcpy(y->mf, k->eye, sizeof y->mf);
        memcpy(y->mt, to, sizeof y->mt);
        y->ms0 = perf_now();
        y->mms = ms;
        y->mv = 1;
        return S_OK;
    }
    if (IS("rotateCam")) {
        double d[3];
        mat13(c->args.v[1], env, d);
        double ms = c->forExpr ? numArg(c->forExpr, env) : 0;
        if (!(ms >= 0)) {
            char *s = fmt_any(v_num(ms));
            RT(c->forExpr, "돌리는 시간은 0 이상이어야 합니다 (받은 값: %s)", s);
        }
        /* 도는 중이면 그 목표에서 더 */
        y->look = NULL;
        double a[3];
        if (y->rv) memcpy(a, y->rt, sizeof a);
        else lookAngles(k, a);
        double to[3] = {fmax(-89.9, fmin(89.9, a[0] + d[0])), a[1] + d[1], a[2] + d[2]};
        if (ms == 0) {
            y->rv = 0;
            lookSet(k, to);
            if (i == yunMain) redraw();
            return S_OK;
        }
        lookAngles(k, y->rf);
        memcpy(y->rt, to, sizeof y->rt);
        y->rs0 = perf_now();
        y->rms = ms;
        y->rv = 1;
        return S_OK;
    }
    if (IS("follow")) {
        char *tid = strArg(c->args.v[1], env);
        Obj *g = objOf(tid, c->args.v[1]);
        free(tid);
        if (g->kind != OK_M3D && g->kind != OK_F3D)
            RT(c->args.v[1], "YunMint 카메라는 3D 모델만 따라갑니다 ('%s' 은(는) UI)", g->id);
        y->follow = g->id;
        y->look = NULL;
        return S_OK;
    }
    if (IS("followOut")) return yunLook(c, env, i, NULL);
    if (IS("followObj")) return yunLook(c, env, i, c->args.v[1]);
    if (IS("lookAt")) {
        double t[3];
        yunTarget(c->args.v[1], env, t);
        y->follow = NULL;
        y->look = NULL;
        y->rv = 0;
        memcpy(k->at, t, sizeof t);
        camFromEyeK(k);
        if (i == yunMain) redraw();
        return S_OK;
    }
    if (IS("setFov")) {
        double f = numArg(c->args.v[1], env);
        if (!(f >= 5 && f <= 170)) RT(c->args.v[1], "시야각은 5 ~ 170 도입니다");
        k->fov = f;
        if (i == yunMain) redraw();
        return S_OK;
    }
    if (IS("orbit")) {
        double yw = numArg(c->args.v[1], env), p = numArg(c->args.v[2], env), d = numArg(c->args.v[3], env);
        if (!(d > 0)) RT(c->args.v[3], "거리는 0 보다 커야 합니다");
        y->mv = y->rv = 0;
        y->look = NULL;
        k->yaw = yw;
        k->pitch = fmax(-89, fmin(89, p));
        k->dist = d;
        k->orbit = 1;
        camOrbitK(k);
        if (i == yunMain) redraw();
        return S_OK;
    }
    return S_OK;
}

static void wlTick(void);
static void seaTick(void);
static void skTick(void);

/* 바람에 흔들리는 풀은 늘 다시 그림 */
void gfx_oje_tick(void) {
    if (!anyOje) return;
    wlTick();
    seaTick();
    t3Step();
    skTick();
    ojeDrag();
    yunStep();
    boxStep();
    for (int t = 0; t < nTERS; t++)
        if (TERS[t]->ng && TERS[t]->gwk > 0 && TERS[t]->o && !TERS[t]->o->dead) {
            redraw();
            break;
        }
}

/* 모델 파일 읽기 (경로마다 한 번 · setModel · Terra 흩뿌리기가 같이 씀) */
static HM ojeModels;

static Model3 *modelFile(Node *c, Node *arg, const char *path) {
    Model3 *md = hm_get(&ojeModels, path);
    if (!md) {
        char err[300];
        md = m3_load(path, err, sizeof err);
        if (!md) RT(arg, "%s", err);
        hm_put(&ojeModels, path, md);
        int nt = 0;
        for (int k = 0; k < md->np; k++) nt += md->p[k].ntri;
        rt_sys("🧊 모델 '%s' — 꼭짓점 %d · 삼각형 %d · 부분 %d", path, md->nv, nt, md->np);
    }
    return md;
}

static void modelTex(Obj *no, Model3 *md, const char *path, Node *c);

/* 모델의 면 오브젝트 (부분마다 "id_k") */
static Obj *faceNew(Obj *m, int k, const char *color, Obj *old) {
    const char *fid = m->m3->fids[k];
    Obj *f = obj_new(fid, OK_F3D);
    f->m3 = jb_calloc(sizeof(M3));
    f->m3->owner = m->id;
    f->m3->part = k;
    f->m3->model = m->m3->model;
    strcpy(f->color, color);
    caCopy(f, old && old->kind == OK_F3D ? old : m);
    if (old && old->kind == OK_F3D) {
        f->hasTex = old->hasTex;
        f->tex = old->tex;
        f->texRot = old->texRot;
        f->alpha = old->alpha;
        f->tags = old->tags;
        f->ntags = old->ntags;
        f->btn = old->btn;
        memcpy(f->bst, old->bst, sizeof f->bst);
        f->an = old->an;
        if (f->an) {
            animObjDel(old);
            animObjAdd(f);
        }
        old->an = NULL;
    }
    if (old && old->kind == OK_F3D && old->vid) vidMove(old, f);
    f->parent = m->id;
    is_add(setOf(&kids, m->id, 1), fid);
    obj_set(f);
    return f;
}

static int MP_NOFACE;

static Obj *modelPut(const char *id, Model3 *md, const double *pos, const double *size, const char *color, Node *c) {
    if (!*id) RT(c, "오브젝트 id 가 비어 있습니다");
    if (strchr(id, '<') || strchr(id, '>'))
        RT(c, "모델 id 에 < > 는 쓸 수 없습니다 (태그는 dis.tagObj · oje.tagObj 로)");
    camName(id, c);
    Obj *old = obj_get(id);
    if (old && old->kind != OK_M3D) RT(c, "'%s' 은(는) 이미 3D 모델이 아닌 오브젝트입니다", id);
    /* 현실적인 나무: 둥근 수관 음영 */
    Obj *no = obj_new(id, OK_M3D);
    no->m3 = jb_calloc(sizeof(M3));
    no->m3->model = md;
    if (md->leafy || md->sk) no->m3->smo = 1;
    if (old && old->m3 && old->m3->sa && old->m3->sa->md == md) {
        no->m3->sa = old->m3->sa;
        old->m3->sa = NULL;
        no->m3->smo = old->m3->smo;
    } /* 뼈 자세는 같은 모델이면 이어감 */
    no->pos[0] = pos[0];
    no->pos[1] = pos[1];
    no->m3->z = pos[2];
    no->scale[0] = size[0];
    no->scale[1] = size[1];
    no->m3->sz = size[2];
    strcpy(no->color, color);
    if (old && old->m3) { /* 같은 id 로 다시 만들어도 돌림 · jook 몸은 그대로 */
        M3 *a = no->m3, *b = old->m3;
        memcpy(a->rot, b->rot, sizeof a->rot);
        a->body = b->body;
        a->btrig = b->btrig;
        a->bhold = b->bhold;
        a->bisTrig = b->bisTrig;
        a->bgrav = b->bgrav;
        a->banch = b->banch;
        a->bkin = b->bkin;
        a->bcolN = b->bcolN;
        memcpy(a->bvel, b->bvel, sizeof a->bvel);
        memcpy(a->boff, b->boff, sizeof a->boff);
        memcpy(a->bsize, b->bsize, sizeof a->bsize);
        a->brad = b->brad;
        a->be = b->be;
        a->bmass = b->bmass;
        a->bfric = b->bfric;
        a->bfricSet = b->bfricSet;
        a->btrigId = b->btrigId;
        a->bcolWith = b->bcolWith;
        a->poly = b->poly;
        a->bdens = b->bdens;
        a->brot = b->brot;
        a->glow = b->glow;
        a->lightK = b->lightK;
        memcpy(a->glowC, b->glowC, sizeof a->glowC);
        memcpy(a->lightC, b->lightC, sizeof a->lightC);
        memcpy(a->bcom, b->bcom, sizeof a->bcom);
        memcpy(a->bw, b->bw, sizeof a->bw);
    }
    /* 심은 나무: 면은 함께 쓰는 것 (scatFaces) */
    if (MP_NOFACE) {
        no->m3->nf = 0;
        no->m3->fids = NULL;
        keepRel(old, no);
        obj_set(no);
        redraw();
        if (!old) born(no, c);
        return no;
    }
    no->m3->nf = md->np;
    no->m3->fids = jb_alloc(sizeof(char *) * (md->np ? md->np : 1));
    for (int k = 0; k < md->np; k++) {
        char *t = jb_fmt("%s_%d", id, k + 1);
        no->m3->fids[k] = jb_in(t);
        free(t);
    }
    int keepCol = old && !strcmp(old->color, color);
    /* 모델이 바뀌면 폴리곤 몸도 다시 */
    if (old && old->m3 && old->m3->poly && old->m3->model != md) {
        extern void gfx_poly_set(Obj * o, int type);
        int ty = old->m3->poly->mode;
        no->m3->poly = NULL;
        gfx_poly_set(no, ty);
    }
    keepRel(old, no);
    obj_set(no);
    for (int k = 0; k < md->np; k++) {
        Obj *of = obj_get(no->m3->fids[k]);
        const char *fc = keepCol && of && of->kind == OK_F3D
                             ? of->color
                             : (md->p[k].color[0] && !old && !strcmp(color, "#ffffff") ? md->p[k].color : color);
        char fcb[8];
        strcpy(fcb, fc);
        faceNew(no, k, fcb, of);
    }
    /* 입힌 동영상은 다시 만들어도 그대로 (판의 동영상은 끝) */
    if (old && old->vid && old->vid->worn) {
        vidMove(old, no);
        vidFaces(no);
    }
    redraw();
    if (!old) born(no, c);
    return no;
}

static void modelTex(Obj *no, Model3 *md, const char *path, Node *c) {
    /* .mtl 의 map_Kd · glTF 의 baseColorTexture — 처음 만들 때만 (뒤에 바꾼 텍스쳐는 그대로) */
    for (int k = 0; k < md->np && k < no->m3->nf; k++)
        if (md->p[k].texPath) {
            Obj *f = obj_get(no->m3->fids[k]);
            if (!f || f->hasTex) continue;
            if (!proj_file(md->p[k].texPath)) {
                rt_sys("⚠ 모델 '%s' 의 텍스쳐 '%s' 이(가) 프로젝트에 없습니다", path, md->p[k].texPath);
                continue;
            }
            ImgE *e = imgOf(md->p[k].texPath, c);
            f->hasTex = 1;
            f->tex.ref = e->img;
            f->tex.path = md->p[k].texPath;
            f->tex.tid = NULL;
            f->tex.x1 = 0;
            f->tex.y1 = 0;
            f->tex.x2 = e->w;
            f->tex.y2 = e->h;
        }
}

/* 면 곡선을 바탕 (cbase) 부터 다시 만들고 m->smo 만큼 다듬음 — 0 = 면 번호가 없음 */
static int curveRebuild(M3 *m, const float *cv, int n, int *nfaces) {
    extern Model3 *m3_bulges(Model3 * base, const float *cv, int n, int coarse, int *nfaces);
    int lv = m->smo - 1;
    Model3 *nb = m3_bulges(m->cbase, cv, n, lv >= 1, nfaces);
    if (!nb) return 0;
    if (lv >= 1) {
        m->base = nb;
        m->model = m3_smooth(nb, lv);
    } else {
        m->model = nb;
        m->base = NULL;
    }
    return 1;
}

static Obj *modelOf(Node *c, Env *env) {
    Obj *o = objOf(idArg(c, 0, env), c);
    if (o->kind != OK_M3D) RT(c, "'%s' 은(는) 3D 모델이 아닙니다 (oje.setCube 등으로 만든 것만)", o->id);
    return o;
}

/* ---------- jook — obJector 의 3D 충돌 (colliders 의 3D 판 · 뉴턴 역학) ----------
 *   몸 (body) = 3D 모델에 붙은 상자 (축에 맞춘 · 돌림 무시) 또는 공 · 모델이 없으면 보이지 않는 벽 (움직이지 않음)
 *   질량 = 부피 (setMass 로 바꿈) · 묶어둔 몸 · 보이지 않는 몸 = 질량 무한 · 부딪히면 충격량 (탄성계수 = 두 몸 중 큰
 *     값) · 중력 9.8 단위/초² × setGravity */
static void matSet(Node *c, Env *env) {
    char *id = strArg(c->args.v[0], env);
    if (!*id) RT(c->args.v[0], "머티리얼 id 가 비어 있습니다");
    double f = numArg(c->args.v[1], env), d = numArg(c->args.v[2], env), e = numArg(c->args.v[3], env);
    if (!(f >= 0) || !isfinite(f)) RT(c->args.v[1], "마찰계수는 0 이상입니다 (0 = 미끄러움)");
    if (!(d > 0) || !isfinite(d)) RT(c->args.v[2], "밀도는 0 보다 커야 합니다");
    if (!(e >= 0 && e <= 1)) RT(c->args.v[3], "반발계수는 0 ~ 1 입니다");
    int wn = 0, wl = 0;
    double w[7] = {0, 0, 0, 0, 0, 1, 0};
    /* wakppuBall 다섯째 칸 [분할, 블렌딩, 강성, 감쇠(, 변형 경향성, 탄성, 변형 마찰)] — 검사기가 그 파일에 Use
     * wakppuBall 이 있을 때만 받음 */
    if (c->args.n >= 5) {
        Node *a = c->args.v[4];
        Value L = ev(a, env);
        if (L.k != V_LIST || L.u.l->n < 4 || L.u.l->n > 7) {
            char *k = kind_txt(L);
            RT(a,
               "말랑함 칸은 [분할, 블렌딩, 강성, 감쇠] 네 수 (+ 변형 경향성, 탄성, 변형 마찰 · 7개까지) 입니다 (받은 값: %s)",
               k);
        }
        wl = L.u.l->n;
        for (int q = 0; q < wl; q++) {
            Value x = L.u.l->items[q];
            if (x.k != V_NUM || !isfinite(x.u.n)) {
                char *k = fmt_any(x);
                RT(a, "말랑함 칸 %d번째가 수가 아닙니다 (받은 값: %s)", q + 1, k);
            }
            w[q] = x.u.n;
        }
        v_free(&L);
        if (w[0] != floor(w[0]) || w[0] < 1 || w[0] > 8)
            RT(a, "분할은 1 ~ 8 의 정수입니다 (1 = 말랑함 없음 · 받은 값: %g)", w[0]);
        static const char *WN[7] = {"분할", "블렌딩", "강성", "감쇠", "변형 경향성", "탄성", "변형 마찰"};
        for (int q = 1; q < 7; q++)
            if (!(w[q] >= 0 && w[q] <= 1)) RT(a, "%s 은(는) 0 ~ 1 입니다 (받은 값: %g)", WN[q], w[q]);
        wn = (int)w[0];
    }
    const char *in = jb_in(id);
    free(id);
    PhysMat *m = NULL;
    for (int i = 0; i < nPMats; i++)
        if (PMATS[i].id == in) m = &PMATS[i];
    if (!m) {
        PMATS = jb_realloc(PMATS, sizeof(PhysMat) * (nPMats + 1));
        m = &PMATS[nPMats++];
        memset(m, 0, sizeof *m);
        m->id = in;
    }
    m->f = f;
    m->d = d;
    m->e = e;
    m->wn = wn;
    m->wb = w[1];
    m->wk = w[2];
    m->wd = w[3];
    m->wx = wl >= 5;
    m->wt = w[4];
    m->we = w[5];
    m->wf = w[6];
}

static PhysMat *matOf(Node *c, Env *env, int k) {
    char *id = strArg(c->args.v[k], env);
    const char *in = jb_in(id);
    for (int i = 0; i < nPMats; i++)
        if (PMATS[i].id == in) {
            free(id);
            return &PMATS[i];
        }
    RT(c->args.v[k], "머티리얼 '%s' 이(가) 없습니다 (setMaterial(\"%s\", 마찰, 밀도, 반발계수); 로 먼저 만드십시오)",
       id, id);
    return NULL;
}
