/* gfx/g12_emu.c — Emulator 편집 채널 (gfx_emu_cmd · 손잡이 · 도구)
 * gfx.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- Emulator 편집 채널 — emu.c 가 제어 파일의 cmd 를 GIL 안에서 넘김 · 답은 글 (탭으로 나눈 줄)
 *   pick X Y          창 픽셀 (X, Y) 의 가장 앞 오브젝트 → "ok\t부분\t묶음\t위 묶음…" (없으면 "ok")
 *   info id · list    "id\t종류 (3d · 2d · group)\tx\ty\tz\tsx\tsy\tsz\trx\try\trz\t파일\t줄\t든 묶음\t피벗 있음 (0 ·
 *     1)\t피벗 x y z" (list = 면 · 카메라 · 내부 것을 뺀 모두)
 *   set id pos|scale|rot|cm|cml x y z    실행 중에만 바꿈 (cm = 피벗 세계 좌표 · cml = setCenter 값) (코드는 그대로)
 *     · 묶음 · 부분은 서로 맞춤
 *   cam on ex ey ez ax ay az [fov] · cam off · cam get    자유 시점 (게임 카메라 대신 그림 · 게임 코드의 카메라는 그대로 둠)
 *   outline [id] · collider on|off
 *   shot 파일 → 지금 화면을 PNG · BMP 로 (시험 · 예시)
 *   edit on|off · tool move|scale|rot|pivot · sel [id] (= outline) · state → "ok\t편집\t도구\t고른 것\t바뀐 횟수\t자유 시점"
 *   model id → ModelList 로 넘길 모델 (node · face 줄 · emuModel)
 *   gizmo → 손잡이 가운데 · 축 끝 (창 픽셀)
 *   mouse down|move|up|rdown|rup|mdown|mup X Y · mouse wheel D — 편집 모드의 마우스와 같은 길 (시험 · render.c
 *     rd_emu_mouse) */
int EMU_CAM_ON, EMU_FREE;
Cam3 EMU_CAM;
const char *EMU_OUTLINE;
int EMU_EDIT, EMU_TOOL, EMU_SEQ;
/* 오버레이 (게임 화면 우클릭) · 다중 선택 (가운데 클릭) · 발광 (오브젝트 창) — render.c 가 그림
 *   ovl on|off · msel [id…] (바꿈) · msel+ id (넣거나 뺌) · glow [id…] (그 오브젝트 + 하위 · 빈 것 = 끔) · mlreq =
 *     ModelList 열기 요청 횟수 (오버레이 단추) */
/* EDIT = 편집 모드 (마우스 · 키를 게임 대신 손잡이로) · TOOL 0 옮기기 1 크기 2 돌리기 · SEQ = 바뀐 횟수 (플러그인이
 * 다시 읽음) */
int EMU_OVL, EMU_MLREQ, EMU_EDITP, EMU_PREVTOOL, EMU_NMSEL, EMU_NGLOW;
const char *EMU_MSEL[32], *EMU_GLOW[32];

static int emuListed(Obj *o) {
    return !o->dead && o->kind != OK_F3D && !o->cam && o->id[0] != '\x01' && o->kind != OK_NONE;
}

static void emuInfo(Obj *o, char *out, int cap) {
    const char *k = o->kind == OK_M3D ? (o->m3 && o->m3->grp ? "group" : "3d") : "2d";
    double z = o->m3 ? o->m3->z : 0, sz = o->m3 ? o->m3->sz : 1, r[3] = {0, 0, o->kind == OK_M3D ? 0 : o->angle};
    if (o->m3) memcpy(r, o->m3->rot, sizeof r);
    /* 피벗 (몸 · 콜라이더 기준 · 돌리기 전) */
    double cm[3] = {0, 0, 0};
    int hb = o->m3 ? (o->m3->body == 1 || o->m3->body == 2) && !o->m3->grp : o->hasCol;
    if (o->m3) memcpy(cm, o->m3->bcom, sizeof cm);
    else {
        cm[0] = o->cCom[0];
        cm[1] = o->cCom[1];
    }
    snprintf(out, cap, "%s\t%s\t%g\t%g\t%g\t%g\t%g\t%g\t%g\t%g\t%g\t%s\t%d\t%s\t%d\t%g\t%g\t%g", o->id, k, o->pos[0],
             o->pos[1], z, o->scale[0], o->scale[1], sz, r[0], r[1], r[2], o->srcFile ? o->srcFile : "", o->srcLine,
             o->m3 && o->m3->gpar ? o->m3->gpar->id : "", hb, cm[0], cm[1], cm[2]);
    /* 층 · 장면: 18 = 캔버스 (UI) 층이면 1 · 19 = 레이어 · 20 = 있을 수 있는 장면 번호 (쉼표 · -1 = 모든 장면 · 빈 칸
     * = 장면 기능 없음 또는 모든 장면) · 21 = 2D 모양 (rect text circle poly none) */
    size_t L = strlen(out);
    if ((int)L >= cap - 120) return;
    L += (size_t)snprintf(out + L, cap - L, "\t%d\t%d\t", o->ui ? 1 : 0, o->layer);
    for (int i = 0; i < o->nscenes && o->hasScenes && (int)L < cap - 40; i++)
        L += (size_t)snprintf(out + L, cap - L, "%s%d", i ? "," : "", o->scenes[i]);
    static const char *K2[] = {"rect", "text", "circle", "poly", "none", "3d", "face"};
    snprintf(out + L, cap - L, "\t%s", o->kind >= 0 && o->kind <= OK_F3D ? K2[o->kind] : "none");
}

/* Emulator 장면 보기: 게임은 그대로 두고 그림만 다른 장면으로 (render.c 가 rd_paint 앞뒤로 gfx_view_begin · end) */
int EMU_VSC = -1;
static char VBG[8];

int gfx_view_begin(void) {
    if (EMU_VSC < 0 || !sceneOn || EMU_VSC >= sceneN + 1 || EMU_VSC == curScene) return -1;
    int k = curScene;
    memcpy(VBG, bgColor, 8);
    curScene = EMU_VSC;
    sceneBg();
    return k;
}

void gfx_view_end(int k) {
    if (k >= 0) {
        curScene = k;
        memcpy(bgColor, VBG, 8);
        rd_set_bg(bgColor);
    }
}

const char *gfx_view_frozen(void) { /* 보는 장면이 지금 켜진 장면이 아니면 그 이름 (멈춤 표시) · 아니면 NULL */
    if (EMU_VSC < 0 || !sceneOn || EMU_VSC == curScene || EMU_VSC > sceneN) return NULL;
    return EMU_VSC < nSceneNames && sceneNames[EMU_VSC] && *sceneNames[EMU_VSC] ? sceneNames[EMU_VSC] : "처음 장면";
}

static int emuInScene(Obj *o, int sc) {
    if (!sceneOn || sc < 0 || !o->hasScenes) return 1;
    for (int i = 0; i < o->nscenes; i++)
        if (o->scenes[i] == -1 || o->scenes[i] == sc) return 1;
    return 0;
}

/* 층을 LayerCake (2D) 가 읽는 DisPlayer 코드로 — 사각형 · 글자 (테두리 상자) · 원 · 다각형 · 레이어 · 돌림 */
static void emuLayerCode(int ui, int sc, char *out, int cap) {
    int L = snprintf(out, cap, "ok\ndis.setupObject();");
    FOR_OBJ(o) {
        if (!emuListed(o) || o->kind > OK_POLY || (o->ui ? 1 : 0) != ui || !emuInScene(o, sc) || L >= cap - 400)
            continue;
        const char *c = o->color[0] ? o->color : "#d0d0d0";
        double w = fabs(o->scale[0]), h = fabs(o->scale[1]);
        if (o->kind == OK_TEXT && (w < 1e-9 || h < 1e-9)) {
            double sz = fabs(o->size) > 0 ? fabs(o->size) : 1;
            int n = o->text ? (int)strlen(o->text) : 4;
            w = sz * 0.6 * (n > 0 ? n : 1);
            h = sz;
        }
        if (o->kind == OK_POLY && o->isFan)
            L += snprintf(out + L, cap - L, "\ndis.setObjFan([%g, %g], \"%s\", %g, %g, %g, \"%s\");", o->pos[0],
                          o->pos[1], o->id, o->fan[0] * o->scale[0] / (o->pbase[0] ? o->pbase[0] : 1), o->fan[1],
                          o->fan[2], c);
        else if (o->kind == OK_CIRCLE)
            L += snprintf(out + L, cap - L, "\ndis.setObjCyl([%g, %g], \"%s\", %g, \"%s\");", o->pos[0], o->pos[1],
                          o->id, w / 2, c);
        else if (o->kind == OK_POLY && o->npts >= 3 && o->npts <= 4) {
            L += snprintf(out + L, cap - L, "\ndis.setObjPlg(");
            for (int k = 0; k < o->npts; k++)
                L += snprintf(out + L, cap - L, "[%g, %g], ", o->pos[0] + o->pts[k][0], o->pos[1] + o->pts[k][1]);
            L += snprintf(out + L, cap - L, "\"%s\", \"%s\");", o->id, c);
        } else
            L += snprintf(out + L, cap - L, "\ndis.setObject([%g, %g], \"%s\", [%g, %g], \"%s\");", o->pos[0],
                          o->pos[1], o->id, w, h, c);
        if (o->layer) L += snprintf(out + L, cap - L, "\ndis.setObjLayer(\"%s\", %d);", o->id, o->layer);
        if (fabs(o->angle) > 1e-9) L += snprintf(out + L, cap - L, "\ndis.rotateObj(\"%s\", %g, 0);", o->id, o->angle);
    }
}

/* ModelList 줄: node	id	종류	위 묶음	x y z	rx ry rz	sx sy sz	색	몸 (0 없음 1 상자 2 공 3 묶음)	몸 크기 x y
 *   z	반지름	몸 어긋남 x y z
 *              face	주인 id	번호	면 id	색	텍스쳐 경로 (세계 좌표 · 종류 = group · cube · sphere · plane · model:이름) */
static void emuModel(Obj *o, Obj *par, char *out, int cap, int *L) {
    M3 *m = o->m3;
    if (*L >= cap - 600) return;
    const char *k = m->grp ? "group" : !m->model ? "none" : m->model->name ? m->model->name : "mesh";
    int pre = m->model && m->model->name && strcmp(k, "cube") && strcmp(k, "sphere") && strcmp(k, "plane") && !m->grp;
    *L += snprintf(out + *L, cap - *L,
                   "\nnode\t%s\t%s%s\t%s\t%g %g %g\t%g %g %g\t%g %g %g\t%s\t%d\t%g %g %g\t%g\t%g %g %g", o->id,
                   pre ? "model:" : "", k, par ? par->id : "", o->pos[0], o->pos[1], m->z, m->rot[0], m->rot[1],
                   m->rot[2], o->scale[0], o->scale[1], m->sz, o->color[0] ? o->color : "#ffffff", m->body, m->bsize[0],
                   m->bsize[1], m->bsize[2], m->brad, m->boff[0], m->boff[1], m->boff[2]);
    for (int i = 0; i < m->nf && *L < cap - 400; i++) {
        Obj *f = obj_get(m->fids[i]);
        if (!f) continue;
        *L += snprintf(out + *L, cap - *L, "\nface\t%s\t%d\t%s\t%s\t%s", o->id, i + 1, f->id,
                       f->color[0] ? f->color : (m->model && i < m->model->np ? m->model->p[i].color : ""),
                       f->hasTex && f->tex.path ? f->tex.path : "");
    }
    if (m->grp)
        for (int i = 0; i < m->grp->n; i++) emuModel(m->grp->ch[i], o, out, cap, L);
}

static void emuBones(Obj *top, char *out, int cap, int *L); /* 그 모델 안의 뼈 (kef.setBone) — bone 줄 */

void gfx_emu_cmd(const char *cmd, char *out, int cap) {
    OBJ_GEN++;
    char w[8][128];
    int n = 0;
    const char *p = cmd;
    while (*p && n < 8) {
        while (*p == ' ') p++;
        if (!*p) break;
        int L = 0;
        while (*p && *p != ' ' && L < 127) w[n][L++] = *p++;
        w[n][L] = 0;
        while (*p && *p != ' ') p++;
        n++;
    }
    out[0] = 0;
    if (!n) {
        snprintf(out, cap, "err 빈 명령");
        return;
    }
    if (!strcmp(w[0], "pick") && n >= 3) {
        double ux, uy, wx, wy;
        rd_to_units(atoi(w[1]), atoi(w[2]), &ux, &uy);
        toW(ux, uy, &wx, &wy);
        Obj *hit = NULL;
        if (gfx_oje()) {
            double x = ux, y = uy;
            Obj *m = NULL, *f = rd_pick3d(x, y, &m);
            hit = m ? m : f;
        }
        if (!hit) {
            DrawList dl;
            gfx_draw_list(&dl);
            for (int i = dl.n - 1; i >= 0 && !hit; i--) {
                Obj *o = dl.v[i];
                if (o->kind >= OK_M3D || o->kind == OK_NONE) continue;
                double ax = wx, ay = wy;
                if (o->ui) {
                    ax = ux;
                    ay = uy;
                }
                if (inObj(o, ax, ay)) hit = o;
            }
        }
        int L = snprintf(out, cap, "ok");
        for (Obj *o = hit; o && L < cap - 1; o = o->m3 ? o->m3->gpar : NULL)
            L += snprintf(out + L, cap - L, "\t%s", o->id);
        return;
    }
    if (!strcmp(
            w[0],
            "scenes")) { /* "ok\t켜짐 (0 · 1)\t지금 번호\t보는 번호 (-1)" + 줄마다 "번호\t이름\t종류 (2d · 3d · -)\t상태 (now · popup = 팝업 밑에 멈춤 · idle)" */
        int L = snprintf(out, cap, "ok\t%d\t%d\t%d", sceneOn, curScene, EMU_VSC);
        if (sceneOn)
            for (int k = 0; k <= sceneN && L < cap - 200; k++) {
                int f = *skf(k) & 12, st = k == curScene ? 1 : 0;
                for (int i = 0; i < nPop; i++)
                    if (popStack[i]->scene == k) st = 2;
                L += snprintf(out + L, cap - L, "\n%d\t%s\t%s\t%s", k,
                              k < nSceneNames && sceneNames[k] ? sceneNames[k] : "",
                              f == 8   ? "3d"
                              : f == 4 ? "2d"
                                       : "-",
                              st == 1   ? "now"
                              : st == 2 ? "popup"
                                        : "idle");
            }
        return;
    }
    if (!strcmp(w[0], "sceneview") && n >= 2) {
        EMU_VSC = !strcmp(w[1], "off") ? -1 : atoi(w[1]);
        if (sceneOn && EMU_VSC > sceneN) EMU_VSC = -1;
        EMU_SEQ++;
        redraw();
        snprintf(out, cap, "ok\t%d", EMU_VSC);
        return;
    }
    if (!strcmp(w[0], "layercode") && n >= 2) {
        emuLayerCode(!strcmp(w[1], "ui"), n >= 3 ? atoi(w[2]) : (sceneOn ? curScene : -1), out, cap);
        return;
    }
    if (!strcmp(w[0], "layermodel")) { /* 오브젝트 층의 3D 오브젝트 전부 (맨 위 묶음 · 낱개) → ModelList */
        int sc = n >= 2 ? atoi(w[1]) : (sceneOn ? curScene : -1), L = snprintf(out, cap, "ok");
        FOR_OBJ(o) {
            if (!emuListed(o) || o->kind != OK_M3D || !o->m3 || o->m3->gpar || o->ter || o->gas || !emuInScene(o, sc) ||
                L >= cap - 800)
                continue;
            emuModel(o, NULL, out, cap, &L);
        }
        return;
    }
    if (!strcmp(w[0], "info") && n >= 2) {
        Obj *o = obj_get(jb_in(w[1]));
        if (!o) {
            snprintf(out, cap, "err 없음");
            return;
        }
        int L = snprintf(out, cap, "ok\n");
        emuInfo(o, out + L, cap - L);
        return;
    }
    if (!strcmp(w[0], "list")) {
        int L = snprintf(out, cap, "ok");
        FOR_OBJ(o) {
            if (!emuListed(o) || L >= cap - 200) continue;
            out[L++] = '\n';
            emuInfo(o, out + L, cap - L);
            L += (int)strlen(out + L);
        }
        return;
    }
    if (!strcmp(w[0], "set") && n >= 6) {
        Obj *o = obj_get(jb_in(w[1]));
        if (!o || o->dead) {
            snprintf(out, cap, "err '%s' 이(가) 없습니다", w[1]);
            return;
        }
        if (o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
        double v[3] = {atof(w[3]), atof(w[4]), atof(w[5])};
        M3 *m = o->m3;
        /* 다중 선택: 바뀐 만큼을 나머지에도 */
        double o0[9] = {o->pos[0],         o->pos[1],         m ? m->z : 0,
                        m ? m->rot[0] : 0, m ? m->rot[1] : 0, m ? m->rot[2] : o->angle,
                        o->scale[0],       o->scale[1],       m ? m->sz : 1};
        if (!strcmp(w[2], "pos")) {
            if (m && m->grp) {
                double d[3] = {v[0] - o->pos[0], v[1] - o->pos[1], v[2] - m->z};
                grpMove(o, d);
            } else {
                o->pos[0] = v[0];
                o->pos[1] = v[1];
                if (m) m->z = v[2];
            }
        } else if (!strcmp(w[2], "scale")) {
            if (m && m->grp) {
                snprintf(out, cap, "err 묶음은 크기를 바꿀 수 없습니다 (부분마다)");
                return;
            }
            if (!(v[0] > 0 && v[1] > 0 && (!m || v[2] > 0))) {
                snprintf(out, cap, "err 크기는 0 보다 커야 합니다");
                return;
            }
            if (m && m->body == 1) {
                double o3[3] = {o->scale[0], o->scale[1], m->sz};
                for (int q = 0; q < 3; q++)
                    if (o3[q] > 0) m->bsize[q] *= v[q] / o3[q];
            }
            if (m && m->body == 2) {
                double k = fmax(v[0] / fmax(o->scale[0], 1e-9),
                                fmax(v[1] / fmax(o->scale[1], 1e-9), v[2] / fmax(m->sz, 1e-9)));
                m->brad *= k;
            }
            o->scale[0] = v[0];
            o->scale[1] = v[1];
            if (m) m->sz = v[2];
        } else if (!strcmp(w[2], "rot")) {
            if (m) memcpy(m->rot, v, sizeof v);
            else o->angle = v[2];
            if (m && m->grp) grpSync(o);
        } else if (!strcmp(w[2], "cml")) { /* 피벗 (몸 · 콜라이더 기준 · 돌리기 전 좌표 그대로 = setCenter 의 값) */
            if (m) {
                if (m->grp || m->body < 1 || m->body > 2) {
                    snprintf(out, cap, "err 피벗은 jook 몸 (setBox · setBall) 이 있는 3D 오브젝트만");
                    return;
                }
                memcpy(m->bcom, v, sizeof v);
                if (m->gpar) grpCalcUp(o);
            } else {
                if (!o->hasCol) {
                    snprintf(out, cap, "err 피벗은 콜라이더가 있는 2D 오브젝트만");
                    return;
                }
                o->cCom[0] = v[0];
                o->cCom[1] = v[1];
                o->cRot = 1;
            }
        } else if (!strcmp(w[2], "cm")) { /* 피벗 (무게 중심 · 세계 좌표로 받아 몸 · 콜라이더 기준 돌리기 전 좌표로) */
            if (m) {
                if (m->grp || m->body < 1 || m->body > 2) {
                    snprintf(out, cap, "err 피벗은 jook 몸 (setBox · setBall) 이 있는 3D 오브젝트만");
                    return;
                }
                double c[3], R[9], d[3];
                bodyC(o, c);
                rotMat(m->rot, R);
                for (int q = 0; q < 3; q++) d[q] = v[q] - c[q];
                for (int q = 0; q < 3; q++) m->bcom[q] = R[q] * d[0] + R[3 + q] * d[1] + R[6 + q] * d[2];
                if (m->gpar) grpCalcUp(o);
            } else {
                if (!o->hasCol) {
                    snprintf(out, cap, "err 피벗은 콜라이더가 있는 2D 오브젝트만");
                    return;
                }
                double r = o->angle * D2R, ca = cos(r), sa = sin(r), dx = v[0] - nudX(o) - o->pos[0],
                       dy = v[1] - nudY(o) - o->pos[1];
                o->cCom[0] = dx * ca + dy * sa - o->colOff[0];
                o->cCom[1] = -dx * sa + dy * ca - o->colOff[1];
                o->cRot = 1;
            }
        } else {
            snprintf(out, cap, "err pos · scale · rot · cm 중 하나");
            return;
        }
        if (m && (m->gpar || m->grp)) {
            if (m->grp) grpSync(o);
            grpCalcUp(o);
        }
        static int inMulti;
        if (!inMulti && EMU_NMSEL && EMU_OUTLINE &&
            (o == obj_get(EMU_OUTLINE) ||
             (obj_get(EMU_OUTLINE) && obj_get(EMU_OUTLINE)->m3 && obj_get(EMU_OUTLINE)->m3->owner == o->id)) &&
            strcmp(w[2], "cm") && strcmp(w[2], "cml")) {
            inMulti = 1;
            for (int i = 0; i < EMU_NMSEL; i++) {
                Obj *b = obj_get(EMU_MSEL[i]);
                if (!b || b->dead || b == o) continue;
                M3 *bm = b->m3;
                double nv[3];
                char c2[300], r2[200];
                if (!strcmp(w[2], "pos")) {
                    double cur[3] = {b->pos[0], b->pos[1], bm ? bm->z : 0};
                    for (int q = 0; q < 3; q++)
                        nv[q] = cur[q] + (q == 0 ? o->pos[0] : q == 1 ? o->pos[1] : m ? m->z : 0) - o0[q];
                } else if (!strcmp(w[2], "rot")) {
                    double cur[3] = {bm ? bm->rot[0] : 0, bm ? bm->rot[1] : 0, bm ? bm->rot[2] : b->angle},
                           now[3] = {m ? m->rot[0] : 0, m ? m->rot[1] : 0, m ? m->rot[2] : o->angle};
                    for (int q = 0; q < 3; q++) nv[q] = cur[q] + now[q] - o0[3 + q];
                } else {
                    if (bm && bm->grp) continue;
                    double cur[3] = {b->scale[0], b->scale[1], bm ? bm->sz : 1},
                           now[3] = {o->scale[0], o->scale[1], m ? m->sz : 1};
                    for (int q = 0; q < 3; q++) nv[q] = cur[q] * (fabs(o0[6 + q]) > 1e-12 ? now[q] / o0[6 + q] : 1);
                }
                snprintf(c2, sizeof c2, "set %s %s %.9g %.9g %.9g", b->id, w[2], nv[0], nv[1], nv[2]);
                gfx_emu_cmd(c2, r2, sizeof r2);
            }
            inMulti = 0;
        }
        redraw();
        snprintf(out, cap, "ok");
        return;
    }
    if (!strcmp(w[0], "cam")) {
        if (n >= 2 && !strcmp(w[1], "off")) {
            EMU_CAM_ON = 0;
            EMU_FREE = 0;
            EMU_SEQ++;
            redraw();
            snprintf(out, cap, "ok");
            return;
        }
        if (n >= 2 && !strcmp(w[1], "free") && !anyOje) {
            snprintf(out, cap, "err 3D 장면 (obJector) 이 아닙니다");
            return;
        }
        /* 카메라 벗어나기: 지금 게임 카메라 자리에서 자유 시점 (왼쪽 끌기 돌리기 · 가운데 끌기 옮기기 · 휠) · 게임
         * 카메라는 아이콘으로 · 「cam off」 = 카메라 맞추기 */
        if (n >= 2 && !strcmp(w[1], "free")) {
            if (!EMU_CAM_ON) {
                EMU_CAM = CAM3;
                if (CAM3.zoom > 0 && CAM3.zoom != 1)
                    for (int q = 0; q < 3; q++) EMU_CAM.eye[q] = CAM3.at[q] + (CAM3.eye[q] - CAM3.at[q]) / CAM3.zoom;
                EMU_CAM.zoom = 1;
                EMU_CAM.roll = 0;
                EMU_CAM_ON = 1;
            }
            EMU_FREE = 1;
            EMU_SEQ++;
            redraw();
            snprintf(out, cap, "ok");
            return;
        }
        if (n >= 2 && !strcmp(w[1], "get")) {
            Cam3 *c = EMU_CAM_ON ? &EMU_CAM : &CAM3;
            snprintf(out, cap, "ok\t%g\t%g\t%g\t%g\t%g\t%g\t%g", c->eye[0], c->eye[1], c->eye[2], c->at[0], c->at[1],
                     c->at[2], c->fov);
            return;
        }
        if (n >= 8 && !strcmp(w[1], "on")) {
            if (!EMU_CAM_ON) EMU_CAM = CAM3;
            const char *q = cmd;
            for (int k = 0; k < 2; k++) {
                while (*q == ' ') q++;
                while (*q && *q != ' ') q++;
            }
            double v[7] = {0};
            int got = sscanf(q, "%lf %lf %lf %lf %lf %lf %lf", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]);
            if (got < 6) {
                snprintf(out, cap, "err cam on ex ey ez ax ay az [fov]");
                return;
            }
            memcpy(EMU_CAM.eye, v, sizeof(double) * 3);
            memcpy(EMU_CAM.at, v + 3, sizeof(double) * 3);
            if (got >= 7 && v[6] >= 5 && v[6] <= 170) EMU_CAM.fov = v[6];
            EMU_CAM.zoom = 1;
            EMU_CAM.roll = 0;
            EMU_CAM_ON = 1;
            redraw();
            snprintf(out, cap, "ok");
            return;
        }
        snprintf(out, cap, "err cam on … · cam free · cam off · cam get");
        return;
    }
    if (!strcmp(w[0], "outline") || !strcmp(w[0], "sel")) {
        EMU_OUTLINE = n >= 2 ? jb_in(w[1]) : NULL;
        EMU_SEQ++;
        redraw();
        snprintf(out, cap, "ok");
        return;
    }
    /* EDITP = 플러그인 「편집」 (오버레이를 닫아도 그대로) */
    if (!strcmp(w[0], "edit") && n >= 2) {
        EMU_EDIT = EMU_EDITP = !strcmp(w[1], "on");
        if (!EMU_EDIT) EMU_OVL = 0;
        EMU_SEQ++;
        redraw();
        snprintf(out, cap, "ok");
        return;
    }
    if (!strcmp(w[0], "tool") && n >= 2) {
        int t = !strcmp(w[1], "move")    ? 0
                : !strcmp(w[1], "scale") ? 1
                : !strcmp(w[1], "rot")   ? 2
                : !strcmp(w[1], "pivot") ? 3
                                         : -1;
        if (t < 0) {
            snprintf(out, cap, "err move · scale · rot · pivot 중 하나");
            return;
        }
        /* 피벗 = 켜고 끄는 단추 (켜면 옮기기 · 크기 · 돌리기가 피벗을 옮김 · 끄면 앞 도구로) */
        if (t == 3 && EMU_TOOL == 3) t = EMU_PREVTOOL;
        else if (t == 3) EMU_PREVTOOL = EMU_TOOL;
        EMU_TOOL = t;
        EMU_SEQ++;
        redraw();
        snprintf(out, cap, "ok");
        return;
    }
    if (!strcmp(w[0], "state")) {
        int L = snprintf(out, cap, "ok\t%d\t%s\t%s\t%d\t%d\t%d\t%d\t", EMU_EDIT,
                         EMU_TOOL == 0   ? "move"
                         : EMU_TOOL == 1 ? "scale"
                         : EMU_TOOL == 2 ? "rot"
                                         : "pivot",
                         EMU_OUTLINE ? EMU_OUTLINE : "", EMU_SEQ, EMU_CAM_ON, EMU_OVL, EMU_MLREQ);
        for (int i = 0; i < EMU_NMSEL && L < cap - 140; i++)
            L += snprintf(out + L, cap - L, "%s%s", i ? "," : "", EMU_MSEL[i]);
        /* … \t오버레이\tModelList 요청 횟수\t다중 선택 (쉼표)\t멈춤 */
        snprintf(out + L, cap - L, "\t%d", RT_PAUSE);
        return;
    }
    if (!strcmp(w[0], "ovl") && n >= 2 && !strcmp(w[1], "get")) {
        rd_emu_ovl(out, cap);
        return;
    }
    if (!strcmp(w[0], "ovl") && n >= 2) {
        EMU_OVL = !strcmp(w[1], "on");
        if (EMU_OVL) EMU_EDIT = 1;
        else EMU_EDIT = EMU_EDITP;
        EMU_SEQ++;
        redraw();
        snprintf(out, cap, "ok");
        return;
    }
    if (!strcmp(w[0], "msel")) {
        EMU_NMSEL = 0;
        for (int i = 1; i < n && EMU_NMSEL < 32; i++) EMU_MSEL[EMU_NMSEL++] = jb_in(w[i]);
        EMU_SEQ++;
        redraw();
        snprintf(out, cap, "ok");
        return;
    }
    if (!strcmp(w[0], "msel+") && n >= 2) {
        const char *id = jb_in(w[1]);
        int k = -1;
        for (int i = 0; i < EMU_NMSEL; i++)
            if (EMU_MSEL[i] == id) k = i;
        if (k >= 0) EMU_MSEL[k] = EMU_MSEL[--EMU_NMSEL];
        else if (EMU_NMSEL < 32) EMU_MSEL[EMU_NMSEL++] = id;
        EMU_SEQ++;
        redraw();
        snprintf(out, cap, "ok\t%d", k < 0);
        return;
    }
    if (!strcmp(w[0], "glow")) {
        EMU_NGLOW = 0;
        for (int i = 1; i < n && EMU_NGLOW < 32; i++) EMU_GLOW[EMU_NGLOW++] = jb_in(w[i]);
        redraw();
        snprintf(out, cap, "ok");
        return;
    }
    if (!strcmp(w[0], "model") && n >= 2) { /* ModelList 로 넘길 모델 (묶음이면 그 안 전부) */
        Obj *o = obj_get(jb_in(w[1]));
        if (!o || o->dead) {
            snprintf(out, cap, "err '%s' 이(가) 없습니다", w[1]);
            return;
        }
        if (o->kind == OK_F3D && o->m3) o = obj_get(o->m3->owner);
        if (!o || o->kind != OK_M3D || !o->m3) {
            snprintf(out, cap, "err 3D 모델 · 묶음만 열 수 있습니다");
            return;
        }
        int L = snprintf(out, cap, "ok");
        emuModel(o, NULL, out, cap, &L);
        emuBones(o, out, cap, &L);
        return;
    }
    /* 페이지 좌표 변환: ok 1 · UI A B C · 세계 A B C (페이지 x = A + B·x · y = C − B·y) · 페이지 게임 칸이 없거나 3D
     * = ok 0 */
    if (!strcmp(w[0], "pcd")) {
        double m[6];
#ifdef JB_WASM
        (void)m;
        snprintf(out, cap, "ok\t0");
        return;
#else
        if (gfx_oje() || !rd_pcd(m)) {
            snprintf(out, cap, "ok\t0");
            return;
        }
#endif
        snprintf(out, cap, "ok\t1\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g\t%.9g", m[0], m[1], m[2], m[3], m[4], m[5]);
        return;
    }
    if (!strcmp(w[0], "gizmo")) {
        rd_emu_gizmo(out, cap);
        return;
    }
    /* 지금 화면을 파일로 (시험 · 예시 그림) */
    if (!strcmp(w[0], "shot") && n >= 2) {
        const char *q = cmd;
        while (*q == ' ') q++;
        q += 4;
        while (*q == ' ') q++;
        rd_paint();
        snprintf(out, cap, rd_shot(q) ? "ok" : "err 저장 못 함");
        return;
    }
    if (!strncmp(w[0], "ter", 3) || !strncmp(w[0], "cave", 4)) { /* Terra 붓 (Emulator 「지형 붓」)
     *   terlist → "ok" + 줄마다 "\nid\t겹 수\t겹 1 그림…" · terbrush off · terbrush raise|lower|flatten|smooth|paint
     *     반지름 세기 [겹 번호 (1 부터)]
     *   tersave id 폴더 → 폴더/id-height.png (16 비트) + (칠했거나 스플랫이 있으면) id-splat.png · 답 "ok\t코드 줄\t코드 줄"
     *   terhit X Y → 창 픽셀의 지형 점 (시험) */
        extern int TBR_ON, TBR_MODE, TBR_L;
        extern double TBR_R, TBR_S;
        int rd_ter_hit(double x, double y, char *out, int cap);
        if (!strcmp(w[0], "terlist")) {
            int L = snprintf(out, cap, "ok");
            for (int k = 0; k < nTERS && L < cap - 200; k++) {
                Terra *T = TERS[k];
                if (!T || !T->o || T->o->dead) continue;
                L += snprintf(out + L, cap - L, "\n%s\t%d", T->id, T->nl);
                for (int i = 0; i < T->nl && L < cap - 100; i++)
                    L += snprintf(out + L, cap - L, "\t%s", T->L[i].img ? T->L[i].img : "");
            }
            return;
        }
        if (!strcmp(w[0], "terbrush") && n >= 2) {
            if (!strcmp(w[1], "off")) {
                TBR_ON = 0;
                snprintf(out, cap, "ok");
                return;
            }
            static const char *M[] = {"raise", "lower", "flatten", "smooth", "paint", "cavecut", "cavefill"};
            int m = -1;
            for (int i = 0; i < 7; i++)
                if (!strcmp(w[1], M[i])) m = i;
            if (m < 0 || n < 4) {
                snprintf(out, cap, "err terbrush raise|lower|flatten|smooth|paint|cavecut|cavefill 반지름 세기 [겹]");
                return;
            }
            if (m >= 5 && !nCAVES) {
                snprintf(out, cap, "err 동굴이 없습니다 (tra.addCave 로 먼저 만드십시오)");
                return;
            }
            double r = atof(w[2]), st = atof(w[3]);
            if (!(r > 0) || !(st >= 0)) {
                snprintf(out, cap, "err 반지름 > 0 · 세기 >= 0");
                return;
            }
            TBR_MODE = m;
            TBR_R = r;
            TBR_S = fmin(1, st);
            TBR_L = n >= 5 ? atoi(w[4]) - 1 : 0;
            TBR_ON = 1;
            snprintf(out, cap, "ok");
            return;
        }
        if (!strcmp(w[0], "terhit") && n >= 3) {
            rd_ter_hit(atof(w[1]), atof(w[2]), out, cap);
            return;
        }
        if (!strcmp(w[0], "cavelist")) {
            int L = snprintf(out, cap, "ok"); /* 동굴: "\nid\t지형\t칸 크기\t조각 수" */
            for (int k = 0; k < nCAVES && L < cap - 200; k++) {
                Cave *C = CAVES[k];
                if (!C->T && !C->solid) continue;
                L += snprintf(out + L, cap - L, "\n%s\t%s\t%g\t%d", C->id, C->T ? C->T->id : "(바위)", C->cs, C->nch);
            }
            return;
        }
        if (!strcmp(w[0], "cavehit") && n >= 3) {
            int rd_cave_hit(double x, double y, char *out, int cap);
            rd_cave_hit(atof(w[1]), atof(w[2]), out, cap);
            return;
        }
        if (!strcmp(w[0], "tersave") && n >= 3) {
            Terra *T = NULL;
            for (int k = 0; k < nTERS; k++)
                if (TERS[k] && TERS[k]->o && !TERS[k]->o->dead && !strcmp(TERS[k]->id, w[1])) T = TERS[k];
            if (!T) {
                snprintf(out, cap, "err 지형 '%s' 이(가) 없습니다", w[1]);
                return;
            }
            /* 폴더 (빈칸이 있어도 됨) */
            const char *q = cmd;
            while (*q == ' ') q++;
            q += 7;
            while (*q == ' ') q++;
            q += strlen(w[1]);
            while (*q == ' ') q++;
            char path[1100];
            snprintf(path, sizeof path, "%s/%s-height.png", q, T->id);
            if (!ter_save_png(T, path, 0)) {
                snprintf(out, cap, "err 저장 못 함: %s", path);
                return;
            }
            double c[3] = {T->lo[0] + T->ext[0] / 2, T->lo[1] + T->ext[1] / 2, T->lo[2] + T->ext[2] / 2};
            int L =
                snprintf(out, cap, "ok\ttra.setTerrain([%g, %g, %g], [%g, %g, %g], \"%s\", \"terrain/%s-height.png\");",
                         c[0], c[1], c[2], T->ext[0], T->ext[1], T->ext[2], T->id, T->id);
            if (T->paint || T->splat) {
                snprintf(path, sizeof path, "%s/%s-splat.png", q, T->id);
                if (!ter_save_png(T, path, 1)) {
                    snprintf(out, cap, "err 저장 못 함: %s", path);
                    return;
                }
                L += snprintf(out + L, cap - L, "\ttra.setSplatMap(\"%s\", \"terrain/%s-splat.png\");", T->id, T->id);
            }
            /* 그 지형의 동굴 = <동굴>.cave + 코드 줄 */
            for (int k = 0; k < nCAVES && L < cap - 400; k++) {
                Cave *C = CAVES[k];
                if (C->T != T || !C->nch) continue;
                snprintf(path, sizeof path, "%s/%s.cave", q, C->id);
                if (!cave_save(C, path, NULL, NULL)) {
                    snprintf(out, cap, "err 저장 못 함: %s", path);
                    return;
                }
                L += snprintf(out + L, cap - L,
                              "\ttra.addCave(\"%s\", \"%s\", %g);\ttra.loadCave(\"%s\", \"terrain/%s.cave\");", T->id,
                              C->id, C->cs, C->id, C->id);
            }
            return;
        }
        snprintf(out, cap, "err terlist · terbrush · tersave · terhit · cavelist · cavehit");
        return;
    }
    if (!strcmp(w[0], "mouse") && n >= 3) {
        static const char *K[] = {"down", "move", "up", "rdown", "rup", "mdown", "mup", "wheel"};
        int k = -1;
        for (int i = 0; i < 8; i++)
            if (!strcmp(w[1], K[i])) k = i;
        if (k < 0) {
            snprintf(out, cap, "err mouse down|move|up|rdown|rup|mdown|mup|wheel");
            return;
        }
        rd_emu_mouse(k, atof(w[2]), n >= 4 ? atof(w[3]) : 0, 0);
        snprintf(out, cap, "ok");
        return;
    }
    if (!strcmp(w[0], "collider") && n >= 2) {
        BOX_VIS = !strcmp(w[1], "on");
        redraw();
        snprintf(out, cap, "ok");
        return;
    }
    snprintf(out, cap, "err 모르는 명령: %s", w[0]);
}

/* 부분들의 꼭짓점을 묶음의 좌표 (G = 묶음 돌림 · gp = 묶음 위치) 로 → 상자 */
static void emuBox(Obj *o, const double *G, const double *gp, double *lo, double *hi) {
    if (o->m3 && o->m3->grp) {
        JGrp *P = o->m3->grp;
        for (int i = 0; i < P->n; i++) emuBox(P->ch[i], G, gp, lo, hi);
        return;
    }
    double R[9], h[3] = {fabs(o->scale[0]) / 2, fabs(o->scale[1]) / 2, fabs(o->m3->sz) / 2},
                 c[3] = {o->pos[0], o->pos[1], o->m3->z};
    rotMat(o->m3->rot, R);
    for (int k = 0; k < 8; k++) {
        double l[3] = {k & 1 ? h[0] : -h[0], k & 2 ? h[1] : -h[1], k & 4 ? h[2] : -h[2]}, w[3];
        for (int a = 0; a < 3; a++) w[a] = c[a] + R[a * 3] * l[0] + R[a * 3 + 1] * l[1] + R[a * 3 + 2] * l[2] - gp[a];
        /* Gᵀ w */
        for (int a = 0; a < 3; a++) {
            double v = G[a] * w[0] + G[3 + a] * w[1] + G[6 + a] * w[2];
            lo[a] = fmin(lo[a], v);
            hi[a] = fmax(hi[a], v);
        }
    }
}

int gfx_emu_outline(double *c, double *h, double *R, int *dim) {
    if (!EMU_OUTLINE) return 0;
    Obj *o = obj_get(EMU_OUTLINE);
    if (!o || o->dead || !live(o)) return 0;
    if (o->kind == OK_M3D && o->m3) {
        *dim = 3;
        if (o->m3->grp) { /* 묶음 = 묶음과 같이 돈 상자 (예전: 세계 축 상자라 묶음이 기울어도 안 기울었음) */
            double lo[3] = {1e300, 1e300, 1e300}, hi[3] = {-1e300, -1e300, -1e300},
                   gp[3] = {o->pos[0], o->pos[1], o->m3->z};
            rotMat(o->m3->rot, R);
            emuBox(o, R, gp, lo, hi);
            if (lo[0] > hi[0]) return 0;
            for (int a = 0; a < 3; a++) h[a] = (hi[a] - lo[a]) / 2;
            for (int a = 0; a < 3; a++) {
                double m[3] = {(lo[0] + hi[0]) / 2, (lo[1] + hi[1]) / 2, (lo[2] + hi[2]) / 2};
                c[a] = gp[a] + R[a * 3] * m[0] + R[a * 3 + 1] * m[1] + R[a * 3 + 2] * m[2];
            }
            return 1;
        }
        c[0] = o->pos[0];
        c[1] = o->pos[1];
        c[2] = o->m3->z;
        h[0] = fabs(o->scale[0]) / 2;
        h[1] = fabs(o->scale[1]) / 2;
        h[2] = fabs(o->m3->sz) / 2;
        rotMat(o->m3->rot, R);
        return 1;
    }
    if (o->kind == OK_F3D) return 0;
    *dim = 2;
    c[0] = o->pos[0] + nudX(o);
    c[1] = o->pos[1] + nudY(o);
    h[0] = fabs(o->scale[0]) / 2;
    h[1] = (o->kind == OK_TEXT ? textH(o) : fabs(o->scale[1])) / 2;
    R[0] = o->angle;
    R[1] = o->ui;
    return 1;
}

/* 빛낼 것: 발광 (오브젝트 창 · 색 0) · 오버레이로 고른 것 (1) · 다중 선택 (2) — 묶음은 그 안의 부분 하나하나 (그 하위
 * 묶음까지) */
static void emuGlowAdd(Obj *o, int c, Obj **v, int *col, int *n, int cap, int depth) {
    if (!o || o->dead || !live(o) || *n >= cap || depth > 16) return;
    if (o->kind == OK_F3D && o->m3) {
        emuGlowAdd(obj_get(o->m3->owner), c, v, col, n, cap, depth + 1);
        return;
    }
    if (o->m3 && o->m3->grp) {
        for (int i = 0; i < o->m3->grp->n; i++) emuGlowAdd(o->m3->grp->ch[i], c, v, col, n, cap, depth + 1);
        return;
    }
    for (int i = 0; i < *n; i++)
        if (v[i] == o) {
            if (c > col[i]) col[i] = c;
            return;
        }
    v[*n] = o;
    col[*n] = c;
    (*n)++;
}

int gfx_emu_glow(Obj **v, int *col, int cap) {
    int n = 0;
    for (int i = 0; i < EMU_NGLOW; i++) emuGlowAdd(obj_get(EMU_GLOW[i]), 0, v, col, &n, cap, 0);
    if (EMU_OVL && EMU_OUTLINE) emuGlowAdd(obj_get(EMU_OUTLINE), 1, v, col, &n, cap, 0);
    for (int i = 0; i < EMU_NMSEL; i++) emuGlowAdd(obj_get(EMU_MSEL[i]), 2, v, col, &n, cap, 0);
    return n;
}

/* 손잡이 자리 = 오브젝트의 pos (묶음 = 무게 중심) · R = 돌림 · s = 크기 · rot = 각도 */
int gfx_emu_pivot(double *p, double *R, double *s, double *rot, int *dim) {
    if (!EMU_OUTLINE) return 0;
    Obj *o = obj_get(EMU_OUTLINE);
    if (!o || o->dead || !live(o) || o->kind == OK_F3D) return 0;
    static const double I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    if (o->kind == OK_M3D && o->m3) {
        *dim = o->m3->grp ? 4 : 3;
        p[0] = o->pos[0];
        p[1] = o->pos[1];
        p[2] = o->m3->z;
        rotMat(o->m3->rot, R);
        s[0] = o->scale[0];
        s[1] = o->scale[1];
        s[2] = o->m3->sz;
        memcpy(rot, o->m3->rot, sizeof(double) * 3);
        /* 피벗 = 무게 중심 (jook 몸만) */
        if (EMU_TOOL == 3) {
            if (o->m3->grp || o->m3->body < 1 || o->m3->body > 2) return 0;
            double d[3];
            bodyC(o, p);
            mvR(R, o->m3->bcom, d);
            for (int q = 0; q < 3; q++) p[q] += d[q];
        }
        return 1;
    }
    *dim = o->ui ? 5 : 2;
    p[0] = o->pos[0] + nudX(o);
    p[1] = o->pos[1] + nudY(o);
    p[2] = 0;
    memcpy(R, I, sizeof I);
    s[0] = o->scale[0];
    s[1] = o->scale[1];
    s[2] = 1;
    rot[0] = rot[1] = 0;
    rot[2] = o->angle;
    /* 2D 피벗 = 콜라이더 무게 중심 */
    if (EMU_TOOL == 3) {
        if (!o->hasCol || o->ui) return 0;
        colCom(o, p);
        p[0] += nudX(o);
        p[1] += nudY(o);
    }
    return 1;
}

/* 피벗 도구로 묶음을 골랐을 때 부분마다 피벗 (세계 좌표) — 관절 맞춤 확인용 점 */
int gfx_emu_grp_pivots(double (*out)[3], int max) {
    if (!EMU_OUTLINE || EMU_TOOL != 3) return 0;
    Obj *o = obj_get(EMU_OUTLINE);
    if (!o || o->dead || !live(o) || !o->m3 || !o->m3->grp) return 0;
    JGrp *g = o->m3->grp;
    int k = 0;
    for (int i = 0; i < g->n && k < max; i++) {
        Obj *c = g->ch[i];
        if (!c || c->dead || !c->m3 || c->m3->grp || c->m3->body < 1 || c->m3->body > 2) continue;
        double R[9], d[3];
        rotMat(c->m3->rot, R);
        bodyC(c, out[k]);
        mvR(R, c->m3->bcom, d);
        for (int q = 0; q < 3; q++) out[k][q] += d[q];
        k++;
    }
    return k;
}
