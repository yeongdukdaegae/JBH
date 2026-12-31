/* g13b_calls.c — 나머지 명령 나눠 보내기 (gfxCallInner)
 * gfx.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* Brothers Burst: 한 장면은 2D (DisPlayer · colliders · SeongBin) 아니면 3D (obJector · jook · YunMint) — 다른 장면은
 * 상관없음 */
static int OVL2D; /* 3D 장면에서 2D 층을 쓴 적 있음 */

static const char *sceneNm(void) {
    return !sceneOn                                                                  ? "처음 장면"
           : curScene < nSceneNames && sceneNames[curScene] && *sceneNames[curScene] ? sceneNames[curScene]
                                                                                     : "처음 장면";
}

static void sceneKind(Node *c, int want) {
    unsigned char *f = skf(SCN);
    int k = *f & 12;
    /* (2D 층) 3D 장면 위의 2D 층: dis. · colliders · SeongBin 은 2D 장면처럼 (3D 위에 그림) */
    if (k == 8 && want == 4) {
        OVL2D = 1;
        return;
    }
    if (k && k != want)
        RT(c,
           "Brothers Burst — 장면 '%s' 은(는) %s 장면입니다. '%s.%s' 은(는) "
           "%s 명령이라 같은 장면에서 쓸 수 없습니다 (DisPlayer 와 obJector 는 형제라 한 장면에 하나만 · 다른 장면에서 쓰세요: can.setScene · "
           "can.sendtoScene)",
           sceneNm(), k == 4 ? "2D (DisPlayer)" : "3D (obJector)", c->lib ? c->lib : "", c->name,
           want == 4 ? "2D" : "3D");
    if (!k) {
        *f |= (unsigned char)want;
        if (want == 8) anyOje = 1;
    }
}

ColGrade CGR[2] = {{0, 1, 1, 1, 0, 1, {1, 1, 1}, 0, 0, 0.75f}, {0, 1, 1, 1, 0, 1, {1, 1, 1}, 0, 0, 0.75f}};

static int cgName(const char *n) {
    return !strcmp(n, "setBright") || !strcmp(n, "setContrast") || !strcmp(n, "setSaturation") ||
           !strcmp(n, "setWarmth") || !strcmp(n, "setGamma") || !strcmp(n, "setTint") || !strcmp(n, "setVignette") ||
           !strcmp(n, "resetColor");
}

static int cgCmd(Node *c, Env *env, int k) { /* 색 보정 — dis. = 2D 판 (UI 는 그대로) · oje. = 3D 장면 */
    const char *n = c->name;
    ColGrade *G = &CGR[k];
#define CGV(i, lo, hi, what) \
    ({ \
        double v_ = evn(c->args.v[i], env); \
        if (!(v_ >= lo && v_ <= hi)) \
            RT(c->args.v[i], "%s 은(는) %g ~ %g 입니다 (지금 %g)", what, (double)(lo), (double)(hi), v_); \
        (float)v_; \
    })
    if (IS("resetColor")) {
        ColGrade d = {0, 1, 1, 1, 0, 1, {1, 1, 1}, 0, 0, 0.75f};
        d.fx = G->fx;
        *G = d;
    } else if (IS("setBright")) G->b = CGV(0, 0, 4, "밝기");
    else if (IS("setContrast")) G->c = CGV(0, 0, 4, "대비");
    else if (IS("setSaturation")) G->s = CGV(0, 0, 4, "채도");
    else if (IS("setWarmth")) G->w = CGV(0, -1, 1, "색온도");
    else if (IS("setGamma")) G->g = CGV(0, 0.2, 5, "감마");
    else if (IS("setTint")) {
        char *h = strArg(c->args.v[0], env);
        if (!jb_hex_ok(h)) RT(c, "색은 헥스코드여야 합니다 (예: \"#ffcc88\") — 받은 값: \"%s\"", h);
        double rgb[3];
        hexRgb(h, rgb);
        free(h);
        for (int q = 0; q < 3; q++) G->t[q] = (float)(rgb[q] / 255);
        G->tk = CGV(1, 0, 1, "색 입히기 세기");
    } else if (IS("setVignette")) {
        G->vk = CGV(0, 0, 1, "가장자리 어둡게 세기");
        G->vr = CGV(1, 0, 1.5, "가장자리 시작 거리");
    }
#undef CGV
    G->on = G->b != 1 || G->c != 1 || G->s != 1 || G->w != 0 || G->g != 1 || G->tk > 0 || G->vk > 0;
    redraw();
    return S_OK;
}

static void objRemove(Obj *o) { /* 오브젝트 하나를 지움 — 붙은 run · 움직임 · 자식 연결도 (removeObj · 끝난 동영상) */
    if (o->kind == OK_M3D && o->m3)
        for (int k = 0; k < o->m3->nf; k++) {
            Obj *f = obj_get(o->m3->fids[k]);
            if (f && f->kind == OK_F3D) {
                IdSet *fk = setOf(&kids, o->id, 0);
                if (fk) is_del(fk, f->id);
                obj_delete(f->id);
            }
        }
    An *a = animOf(o->id);
    if (a) animEnd(a);
    for (int i = 0; i < nTw; i++)
        if (tweens[i]->active && tweens[i]->o == o) twEnd(tweens[i]);
    if (o->parent) {
        IdSet *ks = setOf(&kids, o->parent, 0);
        if (ks) is_del(ks, o->id);
    }
    IdSet *ks = setOf(&kids, o->id, 0);
    if (ks)
        for (int i = 0; i < ks->n; i++) {
            Obj *ch = obj_get(ks->v[i]);
            if (ch) ch->parent = NULL;
        }
    hm_del(&kids, o->id);
    obj_delete(o->id);
    unlinkAll(o->id);
    for (int i = 0; i < o->ninsts; i++) o->insts[i]->tk->dead = 1;
    rt_class_obj(o->id, 0);
    if (trigAny) FOR_OBJ(t) if (t->trigId == o->id) {
            if (!t->trigHold) {
                t->isTrig = 0;
                t->trigId = "";
            }
        }
    redraw();
}

static int gfxCallInner(Node *c, Env *env) {
    const char *n = c->name;
    int T_ = c->target;
    if (T_ == M_DIS && cgName(n)) return cgCmd(c, env, c->oje ? 1 : 0);
    if (!(IS("setBoneLook") || IS("setBoneIK") || IS("setIKBend") || IS("setFootIK") || IS("setModelAnimSpeed") ||
          IS("playModelAnim") || IS("nudgeObj") || IS("moveObj") || IS("setModelPos") || IS("moveModel") ||
          IS("moveEase") || IS("setObjPos") || IS("setObjScale") || IS("setRotation") || IS("rotateObj") ||
          IS("setCamera") || IS("lookAt") || IS("setFov") || IS("setText") || IS("setTextNudge") || IS("waitF")))
        /* 자리 · 각도 · 시점 · 글자만 바꾸는 명령은 목록 (그리기 · 몸 후보) 을 그대로 둠 — 새 오브젝트는 obj_set,
         * 지우기는 bury 가 따로 올림 */
        OBJ_GEN++;
    { /* 장면 종류 검사 (정해진 뒤에만 · 정하는 것은 setDisplay · setupObject) */
        int want =
            T_ == M_DIS
                ? (c->oje ? 8
                   : (IS("setDisplayColor") || IS("setVsync") || IS("setFullscreen") || IS("setResol") || IS("waitF"))
                       ? 0
                       : 4)
            /* 화면 전체 명령 (색 · vsync · 해상도 · 프레임 기다리기) 은 오브젝트를 만들지 않아 3D 장면에서도 dis.
                 * 로 씀 */
            : (T_ == M_COL || T_ == M_CAM)                               ? 4
            : (T_ == M_BOX || T_ == M_YUN || T_ == M_FLW || T_ == M_TRA) ? 8
                                                                         : 0;
        if (want && (*skf(SCN) & 12) && (*skf(SCN) & 12) != want) sceneKind(c, want);
    }
    /* 동영상 (g03d) */
    if (T_ == M_DIS && (!strncmp(n, "video", 5) || IS("setVideoPlayer"))) {
        int r = vidCall(c, env);
        if (r >= 0) return r;
    }
    /* 3D 장면의 dis. 화면 명령 = oje. 와 같게 */
    if (c->oje || (T_ == M_DIS && (*skf(SCN) & 12) == 8 &&
                   (IS("setDisplayColor") || IS("setVsync") || IS("setFullscreen") || IS("setResol") || IS("waitF")))) {
        int r = ojeCall(c, env, n);
        if (r != -999) return r;
    }
    if (T_ == M_DIS && !c->oje && IS("setPoint")) return kefDisPoint(c, env); /* (KefRame) 2D 포인트 */
    if (T_ == M_MAG) {
        if (IS("importFolder")) {
            for (int i = 0; i < c->nfolder; i++) {
                hm_put(&imgAlias, c->folderNames[i], (void *)c->folderPaths[i]);
                if (jb_is_vid(c->folderPaths[i])) {
                } else if (jb_is_aud(c->folderPaths[i])) au_load(c->folderPaths[i]);
                else if (jb_is_img(c->folderPaths[i])) imgOf(c->folderPaths[i], c);
            }
            rt_sys("📁 importFolder: %d개", c->nfolder);
            return S_OK;
        }
        if (IS("importFile")) {
            char *id = strArg(c->saveAs, env);
            if (!*id) RT(c->saveAs, "이름(id)이 비어 있습니다");
            hm_put(&imgAlias, jb_in(id), (void *)c->imgPath);
            free(id);
            if (jb_is_aud(c->imgPath)) au_load(c->imgPath);
            else if (jb_is_img(c->imgPath)) imgOf(c->imgPath, c);
            return S_OK;
        }
        if (IS("setasTexture")) {
            char *img = strArg(c->args.v[0], env);
            double a[2], b[2];
            mat12(c->args.v[1], env, a);
            mat12(c->args.v[2], env, b);
            char *id = strArg(c->saveAs, env);
            if (!*id) RT(c->saveAs, "이름(id)이 비어 있습니다");
            const char *path = hm_get(&imgAlias, jb_in(img));
            if (!path || !jb_is_img(path))
                RT(c->args.v[0],
                   "'%s' 은(는) 이미지 이름이 아닙니다 (mag.importFile(\"경로\") save as (\"%s\"); 로 먼저 이름을 붙이세요)",
                   img, img);
            ImgE *tx = imgOf(path, c);
            if (tx->w && (fmin(a[0], b[0]) < 0 || fmin(a[1], b[1]) < 0 || fmax(a[0], b[0]) > tx->w ||
                          fmax(a[1], b[1]) > tx->h)) {
                char *s1 = fmt_any(v_num(a[0])), *s2 = fmt_any(v_num(a[1])), *s3 = fmt_any(v_num(b[0])),
                     *s4 = fmt_any(v_num(b[1]));
                RT(c, "텍스쳐 범위 [%s, %s] ~ [%s, %s] 이(가) 이미지 크기 %d × %d 를 벗어났습니다", s1, s2, s3, s4,
                   tx->w, tx->h);
            }
            if (a[0] == b[0] || a[1] == b[1]) RT(c, "텍스쳐 범위의 가로나 세로가 0 입니다");
            TexDef *d = jb_calloc(sizeof(TexDef));
            d->img = jb_in(img);
            d->path = path;
            d->x1 = a[0];
            d->y1 = a[1];
            d->x2 = b[0];
            d->y2 = b[1];
            d->n = c;
            hm_put(&texDefs, jb_in(id), d);
            free(img);
            free(id);
            return S_OK;
        }
        if (IS("setasAnime")) {
            Value L = ev(c->args.v[0], env);
            double ms = numArg(c->args.v[1], env);
            char *id = strArg(c->args.v[2], env);
            if (!*id) RT(c->args.v[2], "이름(id)이 비어 있습니다");
            if (L.k != V_LIST || !L.u.l->n)
                RT(c->args.v[0], "애니메이션에 넣을 텍스쳐가 없습니다 (리스트가 비어 있음)");
            if (!(ms >= 1)) {
                char *s = fmt_any(v_num(ms));
                RT(c->args.v[1], "프레임마다 기다리는 시간은 1ms 이상이어야 합니다 (받은 값: %s)", s);
            }
            AnimeDef *A = jb_calloc(sizeof(AnimeDef));
            A->frames = jb_alloc(sizeof(char *) * L.u.l->n);
            A->n = L.u.l->n;
            A->ms = ms;
            for (int i = 0; i < L.u.l->n; i++) {
                Value f = L.u.l->items[i];
                if (f.k != V_STR) {
                    char *s = fmt_any(f);
                    RT(c->args.v[0], "애니메이션의 프레임은 텍스쳐 id 문자열입니다 (받은 값: %s)", s);
                }
                if (!hm_get(&texDefs, jb_in(f.u.s)))
                    RT(c->args.v[0],
                       "텍스쳐 '%s' 이(가) 없습니다 (mag.setasTexture(\"이미지\", [x1, y1], [x2, y2]) save as (\"%s\"); 로 먼저 만드세요)",
                       f.u.s, f.u.s);
                A->frames[i] = jb_in(f.u.s);
            }
            hm_put(&animes, jb_in(id), A);
            v_free(&L);
            free(id);
            return S_OK;
        }
        Obj *o = objOf(idArg(c, 0, env), c);
        if (o->kind == OK_TEXT || o->kind == OK_NONE)
            RT(c, "'%s' 은(는) %s 오브젝트라 텍스쳐를 입힐 수 없습니다 (사각형 · 원 · 다각형만)", o->id,
               o->kind == OK_TEXT ? "글자" : "보이지 않는");
        if (IS("breakAnime")) {
            animeStop(o);
            return S_OK;
        }
        if (IS("rotateTexture")) { /* mag.rotateTexture("id", 각도); — 텍스쳐만 그 각도만큼 더 돌림 (오브젝트 · 모양은 그대로 · 밖으로 나간 모서리는 잘림 · 빈 곳은 투명) */
            double a = numArg(c->args.v[1], env);
            if (!isfinite(a)) RT(c->args.v[1], "각도가 수가 아닙니다");
            double r = fmod(o->texRot + a, 360);
            if (r < 0) r += 360;
            if (fabs(r) < 1e-9 || fabs(r - 360) < 1e-9) r = 0;
            if (r != o->texRot) {
                o->texRot = r;
                redraw();
            }
            return S_OK;
        }
        if (IS("wearTexture")) {
            animeStop(o);
            char *tid = strArg(c->args.v[1], env);
            if (!*tid) {
                if (o->hasTex) {
                    o->hasTex = 0;
                    redraw();
                }
                free(tid);
                return S_OK;
            }
            if (!hm_get(&texDefs, jb_in(tid)))
                RT(c->args.v[1],
                   "텍스쳐 '%s' 이(가) 없습니다 (mag.setasTexture(\"이미지\", [x1, y1], [x2, y2]) save as (\"%s\"); 로 먼저 만드세요)",
                   tid, tid);
            showTex(o, jb_in(tid), c);
            free(tid);
            return S_OK;
        }
        if (IS("applyAnime") || IS("runAnime")) {
            char *aid = strArg(c->args.v[1], env);
            double sp = IS("runAnime") ? numArg(c->args.v[2], env) : 1;
            if (!hm_get(&animes, jb_in(aid)))
                RT(c->args.v[1],
                   "애니메이션 '%s' 이(가) 없습니다 (mag.setasAnime([...], ms, \"%s\"); 로 먼저 만드세요)", aid, aid);
            if (!(sp > 0)) {
                char *s = fmt_any(v_num(sp));
                RT(c->args.v[2], "배속은 0 보다 커야 합니다 (받은 값: %s)", s);
            }
            if (o->an) {
                o->an->hasNext = 1;
                o->an->nextId = jb_in(aid);
                o->an->nextSp = sp;
            } else animeStart(o, jb_in(aid), sp, perf_now(), c);
            free(aid);
            return S_OK;
        }
        /* setObjTexture */
        char *tid = strArg(c->args.v[1], env);
        double a[2], b[2];
        mat12(c->args.v[2], env, a);
        mat12(c->args.v[3], env, b);
        if (!*tid) {
            if (o->hasTex) {
                o->hasTex = 0;
                redraw();
            }
            free(tid);
            return S_OK;
        }
        const char *path = hm_get(&imgAlias, jb_in(tid));
        if (!path || !jb_is_img(path))
            RT(c->args.v[1],
               "'%s' 은(는) 이미지 이름이 아닙니다 (mag.importFile(\"경로\") save as (\"%s\"); 로 먼저 이름을 붙이세요)",
               tid, tid);
        ImgE *tx = imgOf(path, c);
        if (tx->w &&
            (fmin(a[0], b[0]) < 0 || fmin(a[1], b[1]) < 0 || fmax(a[0], b[0]) > tx->w || fmax(a[1], b[1]) > tx->h)) {
            char *s1 = fmt_any(v_num(a[0])), *s2 = fmt_any(v_num(a[1])), *s3 = fmt_any(v_num(b[0])),
                 *s4 = fmt_any(v_num(b[1]));
            RT(c, "텍스쳐 범위 [%s, %s] ~ [%s, %s] 이(가) 이미지 크기 %d × %d 를 벗어났습니다", s1, s2, s3, s4, tx->w,
               tx->h);
        }
        if (a[0] == b[0] || a[1] == b[1]) RT(c, "텍스쳐 범위의 가로나 세로가 0 입니다");
        o->hasTex = 1;
        o->tex.ref = tx->img;
        o->tex.tid = jb_in(tid);
        o->tex.path = path;
        o->tex.x1 = a[0];
        o->tex.y1 = a[1];
        o->tex.x2 = b[0];
        o->tex.y2 = b[1];
        strcpy(o->color, "#ffffff");
        redraw();
        free(tid);
        return S_OK;
    }
    /* can.setText([x, y], …) = 화면 2D 글자 (2D 장면은 dis.setText · 3D 장면은 oje.setText([x, y]) 와 같음) */
    if (T_ == M_CAN && IS("setText")) {
        int o0 = c->oje;
        c->target = M_DIS;
        c->oje = (*skf(SCN) & 12) == 8;
        int r = gfxCallInner(c, env);
        c->target = M_CAN;
        c->oje = o0;
        return r;
    }
    if (T_ == M_CAN) {
        if (IS("setPIPScene") || IS("offPIPScene")) return pipCmd(c, env, n); /* 장면 칸 */
        if (IS("lockMouse")) {
            rd_lock_mouse(numArg(c->args.v[0], env) != 0);
            return S_OK;
        }
        if (IS("bindInput")) {
            Obj *o = objOf(idArg(c, 0, env), c);
            char *k0 = strArg(c->toExpr, env);
            char kb[64];
            key_canon(k0, kb, sizeof kb);
            free(k0);
            if (!o->btn) {
                o->btn = 1;
                o->btnSeen = o->relSeen = perf_now();
            }
            for (int i = 0; i < keyBinds.cap; i++)
                if (keyBinds.t[i].k && keyBinds.t[i].v) is_del(keyBinds.t[i].v, o->id);
            if (*kb) is_add(setOf(&keyBinds, jb_in(kb), 1), o->id);
            return S_OK;
        }
        {
            int r = inbCall(c, env);
            if (r >= 0) return r;
            r = sldCall(c, env);
            if (r >= 0) return r;
        } /* 입력칸 (g03c) */
        {
            int r = vidCall(c, env);
            if (r >= 0) return r;
        } /* 동영상 (g03d) */
        if (IS("setUi")) {
            uiTree(objOf(idArg(c, 0, env), c));
            redraw();
            return S_OK;
        }
        if (IS("setasButton")) {
            Obj *o = objOf(idArg(c, 0, env), c);
            if (!o->btn) {
                o->btn = 1;
                o->btnSeen = o->relSeen = perf_now();
            }
            return S_OK;
        }
        if (IS("setUpScene")) {
            if (sceneOn) return S_OK;
            sceneOn = 1;
            curScene = 0;
            sceneN = 0;
            nSceneNames = 1;
            sceneNames = jb_realloc(sceneNames, sizeof(char *));
            sceneNames[0] = "";
            FOR_OBJ(o) if (!o->hasScenes) scenesSet1(o, o->spk ? -1 : 0);
            rt_sys("Canvas: 장면 기능 활성화");
            return S_OK;
        }
        if (!sceneOn) RT(c, "%s", NOSCENE);
        if (IS("closeScene")) {
            if (!nPop)
                RT(c, "열려 있는 팝업 장면이 없습니다 (can.popupScene(\"장면\"); 으로 연 장면만 닫을 수 있습니다)");
            Pop *f = popStack[--nPop];
            rt_sys("⧉ 팝업 장면 닫음 → %s", f->scene < nSceneNames && sceneNames[f->scene] && *sceneNames[f->scene]
                                                ? sceneNames[f->scene]
                                                : "처음 장면");
            popClose(f, 1);
            redraw();
            physStart();
            return S_OK;
        }
        char *nm = c->canObj ? NULL : strArg(c->args.v[0], env);
        if (nm && (!*nm || !strcmp(nm, "*")))
            RT(c->args.v[0], "장면 이름이 올바르지 않습니다 (비어 있거나 '*'): \"%s\"", nm);
        const char *inm = nm ? jb_in(nm) : NULL;
        if (IS("nameScene")) {
            const char *old = curScene < nSceneNames ? sceneNames[curScene] : NULL;
            if (old && old == inm) return S_OK;
            if (hm_get(&sceneByName, inm)) RT(c->args.v[0], "장면 이름 '%s' 은(는) 이미 다른 장면이 쓰고 있습니다", nm);
            leaveScene();
            if (old && *old) hm_del(&sceneByName, old);
            hm_put(&sceneByName, inm, (void *)(intptr_t)(curScene + 1));
            if (curScene >= nSceneNames) {
                sceneNames = jb_realloc(sceneNames, sizeof(char *) * (curScene + 1));
                for (int i = nSceneNames; i <= curScene; i++) sceneNames[i] = "";
                nSceneNames = curScene + 1;
            }
            sceneNames[curScene] = inm;
            runSceneCode(inm);
            return S_OK;
        }
        if (IS("popupScene")) {
            intptr_t k = (intptr_t)hm_get(&sceneByName, inm);
            if (!k)
                RT(c->args.v[0],
                   "장면 '%s' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)",
                   nm);
            if (k - 1 == curScene)
                RT(c->args.v[0], "장면 '%s' 은(는) 지금 장면입니다 — 다른 장면을 팝업으로 여세요", nm);
            for (int i = 0; i < nPop; i++)
                if (popStack[i]->scene == k - 1)
                    RT(c->args.v[0], "장면 '%s' 은(는) 이미 팝업 아래에 멈춰 있습니다", nm);
            rt_need_async(c);
            {
                int pi_ = pipIdx((int)k - 1);
                if (pi_ >= 0) pipStop(pi_);
            }
            Pop *f = popOpen((int)k - 1, inm);
            return rt_wait_until(popClosed, f, env, 0);
        }
        if (IS("setScene")) {
            if (hm_get(&sceneByName, inm)) RT(c->args.v[0], "장면 '%s' 은(는) 이미 있습니다", nm);
            int k = ++sceneN;
            hm_put(&sceneByName, inm, (void *)(intptr_t)(k + 1));
            if (k >= nSceneNames) {
                sceneNames = jb_realloc(sceneNames, sizeof(char *) * (k + 1));
                for (int i = nSceneNames; i <= k; i++) sceneNames[i] = "";
                nSceneNames = k + 1;
            }
            sceneNames[k] = inm;
            return S_OK;
        }
        if (IS("sendtoScene")) {
            intptr_t k = (intptr_t)hm_get(&sceneByName, inm);
            if (!k)
                RT(c->args.v[0],
                   "장면 '%s' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)",
                   nm);
            if (k - 1 == curScene) return S_OK;
            /* 칸에 있던 장면으로 가면 칸은 닫음 (run 은 새로) */
            {
                int pi_ = pipIdx((int)k - 1);
                if (pi_ >= 0) pipStop(pi_);
            }
            popAll();
            leaveScene();
            curScene = (int)k - 1;
            camDefault();
            sceneBg();
            rt_sys("→ 장면 %s", nm);
            redraw();
            physStart();
            runSceneCode(inm);
            return S_OK;
        }
        if (IS("setExistableScene")) {
            char *sn = strArg(c->args.v[0], env);
            Obj *o = objOf(idArg(c, 1, env), c);
            if (!*sn) RT(c->args.v[0], "장면 이름이 비어 있습니다");
            intptr_t k = strcmp(sn, "*") ? (intptr_t)hm_get(&sceneByName, jb_in(sn)) : 0;
            if (strcmp(sn, "*") && !k)
                RT(c->args.v[0],
                   "장면 '%s' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)",
                   sn);
            if (!o->hasScenes) scenesSet1(o, curScene);
            scenesAdd(o, !strcmp(sn, "*") ? -1 : (int)k - 1);
            free(sn);
            redraw();
            physStart();
            return S_OK;
        }
        return S_OK;
    }
    if (T_ == M_MOZ && IS("setAsVInst")) { /* moz.setAsVInst("파일", 옥타브, 음, 번호) — 소리 파일을 악기로 등록 */
        char *f = strArg(c->args.v[0], env);
        int oc = i32(numArg(c->args.v[1], env)), id = i32(numArg(c->args.v[3], env));
        double nt = numArg(c->args.v[2], env), hz = au_note_hz(nt, oc);
        if (oc < 0 || oc > 8) RT(c->args.v[1], "파일의 옥타브는 0 ~ 8 입니다 (4 = 피아노 가운데 · 받은 값: %d)", oc);
        if (!hz)
            RT(c->args.v[2],
               "파일의 음은 1 ~ 7 (도 ~ 시) 이고 올림음은 1.5 · 2.5 · 4.5 · 5.5 · 6.5 입니다 (받은 값: %g)", nt);
        if (id >= 0 && id <= 14) RT(c->args.v[3], "0 ~ 14 번은 기본 악기입니다 — 15 ~ 999 를 쓰세요 (받은 값: %d)", id);
        if (id < 0 || id > 999) RT(c->args.v[3], "악기 번호는 15 ~ 999 입니다 (받은 값: %d)", id);
        /* 붙인 이름이 먼저 · 아니면 프로젝트 안의 경로 */
        size_t len;
        const char *pa = !hm_get(&imgAlias, jb_in(f)) && jb_is_aud(f) && proj_bytes(jb_in(f), &len) ? jb_in(f) : NULL;
        if (!pa && !hm_get(&imgAlias, jb_in(f)))
            RT(c->args.v[0],
               "소리 파일 '%s' 이(가) 없습니다 (프로젝트 안의 .wav · .mp3 · .ogg 경로나 mag.importFile 로 붙인 이름)",
               f);
        au_inst(id, pa ? pa : sndPath(f, c->args.v[0]), hz);
        free(f);
        return S_OK;
    }
    if (T_ == M_MOZ) { /* moz.playNote("스피커", 음, 옥타브, 악기, 초(, 세기)) */
        char *sid = strArg(c->args.v[0], env);
        SpkE *k = spkOf(sid, c->args.v[0]);
        free(sid);
        double nt = numArg(c->args.v[1], env), sec = numArg(c->args.v[4], env);
        int oc = i32(numArg(c->args.v[2], env)), st = i32(numArg(c->args.v[3], env));
        double hz = au_note_hz(nt, oc);
        if (!hz)
            RT(c->args.v[1], "음은 1 ~ 7 (도 ~ 시) 이고 올림음은 1.5 · 2.5 · 4.5 · 5.5 · 6.5 입니다 (받은 값: %g)", nt);
        if (oc < 0 || oc > 8) RT(c->args.v[2], "옥타브는 0 ~ 8 입니다 (4 = 피아노 가운데 · 받은 값: %d)", oc);
        if (st > 14 && !au_inst_has(st))
            RT(c->args.v[3],
               "%d 번 악기가 없습니다 — moz.setAsVInst(\"파일\", 옥타브, 음, %d); 로 먼저 등록하세요 (기본 악기는 0 ~ 14)",
               st, st);
        if (st < 0)
            RT(c->args.v[3],
               "악기는 0 ~ 14 입니다 (0 비트음 · 1 피아노 · 2 전자 피아노 · 3 오르간 · 4 통기타 · 5 전기 기타 · 6 베이스 · 7 바이올린 · 8 첼로 · 9 플루트 "
               "· 10 클라리넷 · 11 색소폰 · 12 트럼펫 · 13 마림바 · 14 오르골 · 받은 값: %d)",
               st);
        if (!(sec > 0) || sec > 600)
            RT(c->args.v[4], "길이는 0 보다 크고 600 이하인 초입니다 (0.5 = 반 초 · 받은 값: %g)", sec);
        double sg = c->args.n > 5 ? numArg(c->args.v[5], env) : .7;
        if (!(sg >= 0 && sg <= 1))
            RT(c->args.v[5], "세기는 0 ~ 1 입니다 (0 소리 없음 · 0.7 보통 · 1 가장 세게 · 받은 값: %g)", sg);
        au_note(k->k, hz, st, sec, sg);
        return S_OK;
    }
    if (T_ == M_SND) {
        char *sid = strArg(c->args.v[0], env);
        if (!*sid) RT(c->args.v[0], "스피커 id 가 비어 있습니다");
        if (IS("setSpeaker")) {
            if (strpbrk(sid, "<>.")) RT(c->args.v[0], "스피커 이름에는 < > . 를 쓸 수 없습니다: \"%s\"", sid);
            const char *isid = jb_in(sid), *oid = jb_in(jb_fmt("spk.%s", sid));
            if (hm_get(&spks, isid) && obj_has(oid)) {
                free(sid);
                return S_OK;
            }
            if (!obj_has(oid)) {
                Obj *o = obj_new(oid, OK_NONE);
                o->spk = 1;
                obj_set(o);
                born(o, c);
                if (sceneOn) scenesSet1(o, -1);
            }
            if (!hm_get(&spks, isid)) {
                SpkE *s = jb_calloc(sizeof(SpkE));
                s->id = isid;
                s->oid = oid;
                s->k = au_speaker(isid);
                hm_put(&spks, isid, s);
                spkList = jb_realloc(spkList, sizeof(SpkE *) * (nSpk + 1));
                spkList[nSpk++] = s;
            }
            spatial();
            free(sid);
            return S_OK;
        }
        SpkE *k = spkOf(sid, c->args.v[0]);
        free(sid);
        if (IS("playSfx")) {
            char *f = strArg(c->args.v[1], env);
            const char *pa = sndPath(f, c->args.v[1]);
            double ms = numArg(c->args.v[2], env);
            au_play(k->k, pa, ms, -1, 0, 0, 0, 0);
            free(f);
            return S_OK;
        }
        if (IS("repeatingPlay")) {
            char *f = strArg(c->args.v[1], env);
            const char *pa = sndPath(f, c->args.v[1]);
            int cnt = i32(numArg(c->args.v[2], env));
            if (cnt < 0) RT(c->args.v[2], "반복 횟수는 0 (무한) 이상이어야 합니다 (받은 값: %d)", cnt);
            au_play(k->k, pa, 0, cnt, 0, 0, 0, 0);
            free(f);
            return S_OK;
        }
        if (IS("repeatPart") || IS("repatPart") || IS("introPart")) {
            char *f = strArg(c->args.v[1], env);
            const char *pa = sndPath(f, c->args.v[1]);
            int a = i32(numArg(c->args.v[2], env)), e = i32(numArg(c->args.v[3], env));
            if (a < 0) RT(c->args.v[2], "시작 지점은 0 이상이어야 합니다 (받은 값: %d)", a);
            if (e >= 0 && e <= a)
                RT(c->args.v[3],
                   "끝 지점은 시작 지점보다 뒤여야 합니다 (받은 값: %d ~ %d) — 끝을 음수로 하면 소리 끝까지", a, e);
            au_play(k->k, pa, 0, 0, 1, a, e, IS("introPart"));
            free(f);
            return S_OK;
        }
        if (IS("setVol")) {
            int v = i32(numArg(c->args.v[1], env));
            if (v < 0) v = 0;
            if (v > 255) v = 255;
            au_set_vol(k->k, v);
            return S_OK;
        }
        if (IS("break")) {
            au_break(k->k, c->args.n > 1 && numArg(c->args.v[1], env) != 0);
            return S_OK;
        }
        if (IS("setFadein") || IS("setFadeout")) {
            int ms = i32(numArg(c->args.v[1], env));
            if (ms < 0) RT(c->args.v[1], "페이드 시간은 0 이상이어야 합니다 (받은 값: %d)", ms);
            au_set_fade(k->k, IS("setFadein"), ms);
            return S_OK;
        }
        if (IS("belongtoScene")) {
            if (!sceneOn) RT(c, "%s", NOSCENE);
            char *sn = strArg(c->args.v[1], env);
            Obj *so = obj_get(k->oid);
            if (!*sn) RT(c->args.v[1], "장면 이름이 비어 있습니다");
            intptr_t sk = strcmp(sn, "*") ? (intptr_t)hm_get(&sceneByName, jb_in(sn)) : 0;
            if (strcmp(sn, "*") && !sk)
                RT(c->args.v[1],
                   "장면 '%s' 이(가) 없습니다 (can.setScene 으로 먼저 만들거나 can.nameScene 으로 이름을 붙이세요)",
                   sn);
            if (so) scenesSet1(so, !strcmp(sn, "*") ? -1 : (int)sk - 1);
            free(sn);
            spatial();
            return S_OK;
        }
        if (IS("belongto")) {
            char *tid = strArg(c->args.v[1], env);
            Obj *so = obj_get(k->oid);
            if (so && so->parent) {
                IdSet *ks = setOf(&kids, so->parent, 0);
                if (ks) is_del(ks, so->id);
            }
            if (so) so->parent = NULL;
            if (*tid) {
                Obj *g = objOf(tid, c->args.v[1]);
                if (g->spk || g->cam) RT(c->args.v[1], "스피커는 오브젝트에만 귀속됩니다 ('%s')", g->id);
                if (so) {
                    movePos(so, g->pos[0], g->pos[1]);
                    so->parent = g->id;
                    is_add(setOf(&kids, g->id, 1), so->id);
                }
            }
            k->obj = *tid ? jb_in(tid) : NULL;
            free(tid);
            spatial();
            return S_OK;
        }
        return S_OK;
    }
    if (T_ == M_YUN) return yunCall(c, env, n);
    if (T_ == M_BOX) return boxCall(c, env, n);
    if (T_ == M_WAK) return wakCall(c, env, n);
    if (T_ == M_FLW) return fluCall(c, env, n);
    if (T_ == M_TRA) return terCall(c, env, n);
    if (T_ == M_OPX) return opxCall(c, env, n);
    if (T_ == M_SFK) return sfkCall(c, env, n);
    if (T_ == M_KEF) return kefCall(c, env, n);
    if (T_ == M_CAM) {
        if (IS("setUpCam")) {
            if (!camOn) {
                camOn = 1;
                camDefault();
                rt_sys("SeongBin: 카메라 기능 활성화 (cam.default)");
                redraw();
            }
            return S_OK;
        }
        if (!camOn) RT(c, "카메라 기능이 꺼져 있습니다 — 먼저 seo.setUpCam(); 을 실행하세요");
        needObj(c);
        char *nm = strArg(c->args.v[0], env);
        if (!*nm || strpbrk(nm, "<>."))
            RT(c->args.v[0], "카메라 이름이 올바르지 않습니다 (비어 있거나 < > . 이 들어감): \"%s\"", nm);
        const char *id = jb_in(jb_fmt("cam.%s", nm));
        if (IS("setCam")) {
            if (obj_has(id)) RT(c->args.v[0], "카메라 '%s' 은(는) 이미 있습니다", nm);
            Obj *o = obj_new(id, OK_NONE);
            o->cam = 1;
            o->zoom = 1;
            obj_set(o);
            camOrder = jb_realloc(camOrder, sizeof(char *) * (nCamOrder + 1));
            camOrder[nCamOrder++] = id;
            born(o, c);
            redraw();
            free(nm);
            return S_OK;
        }
        Obj *o = obj_get(id);
        if (!o || !o->cam)
            RT(c->args.v[0], "카메라 '%s' 이(가) 없습니다 (seo.setCam(\"%s\"); 으로 먼저 만드세요)", nm, nm);
        free(nm);
        if (IS("setMainCamas")) {
            hm_put(&camMainByScene, (void *)(intptr_t)((sceneOn ? curScene : 0) + 1), (void *)id);
            redraw();
            return S_OK;
        }
        if (IS("setZoom")) {
            double z = numArg(c->args.v[1], env);
            if (!(z > 0)) {
                char *s = fmt_any(v_num(z));
                RT(c->args.v[1], "배율은 0 보다 커야 합니다 (받은 값: %s)", s);
            }
            if (o->zoom != z) {
                o->zoom = z;
                redraw();
            }
            return S_OK;
        }
        if (IS("moveCamto")) {
            double to[2];
            C.curObj = o;
            mat12(c->args.v[1], env, to);
            C.curObj = NULL;
            double ms = c->forExpr ? numArg(c->forExpr, env) : 0;
            if (ms < 0) {
                char *s = fmt_any(v_num(ms));
                RT(c->forExpr, "이동 시간은 0 이상이어야 합니다 (받은 값: %s)", s);
            }
            o->follow = NULL;
            if (ms == 0) {
                setPos(o, to);
                return S_OK;
            }
            return moveAnim(o, to, ms, 0, 0, env, c);
        }
        if (IS("follow")) {
            char *tid = strArg(c->args.v[1], env);
            Obj *g = objOf(tid, c->args.v[1]);
            free(tid);
            if (g->cam) RT(c->args.v[1], "카메라는 다른 카메라를 따라갈 수 없습니다 ('%s')", g->id);
            o->follow = g->id;
            physStart();
            redraw();
            return S_OK;
        }
        if (IS("followOut")) {
            o->follow = NULL;
            return S_OK;
        }
        return S_OK;
    }
    if (T_ == M_COL) {
        if (IS("setLink")) {
            setLink(c, env);
            return S_OK;
        }
        if (IS("setMaterial")) {
            matSet(c, env);
            return S_OK;
        }
        if (IS("setObjMaterialAs")) {
            Obj *o = objOf(idArg(c, 0, env), c);
            PhysMat *m = matOf(c, env, 1);
            o->cFric = m->f;
            o->cFricSet = 1;
            o->cDens = m->d;
            o->cMassSet = 0;
            o->colE = m->e;
            softAttach(o, m);
            return S_OK;
        }
        /* 무게 중심 (콜라이더 가운데 기준 · 오브젝트를 돌리기 전 좌표) — 정하면 회전 물리가 켜짐 */
        if (IS("setCenter") || IS("setMassCenter")) {
            Obj *o = objOf(idArg(c, 0, env), c);
            double v[2];
            C.curObj = o;
            mat12(c->args.v[1], env, v);
            C.curObj = NULL;
            if (!o->hasCol) RT(c, "'%s' 에 콜라이더가 없습니다 (col.setCollider 로 먼저 붙이십시오)", o->id);
            o->cCom[0] = v[0];
            o->cCom[1] = v[1];
            o->cRot = 1;
            physKick(o);
            return S_OK;
        }
        /* 각속도 (도/초 · 반시계 +) — setCenter 로 회전 물리를 켠 것만 돎 */
        if (IS("setSpin")) {
            Obj *o = objOf(idArg(c, 0, env), c);
            double w = numArg(c->args.v[1], env);
            if (!isfinite(w)) RT(c->args.v[1], "각속도가 수가 아닙니다");
            o->angVel = w * D2R;
            physKick(o);
            return S_OK;
        }
        if (IS("setMass")) {
            Obj *o = objOf(idArg(c, 0, env), c);
            double m = numArg(c->args.v[1], env);
            if (!(m > 0) || !isfinite(m)) {
                char *t = fmt_any(v_num(m));
                RT(c->args.v[1], "질량은 0 보다 커야 합니다 (받은 값: %s)", t);
            }
            o->cMass = m;
            o->cMassSet = 1;
            return S_OK;
        }
        if (IS("push")) { /* 충격량 (질량 × 속도) — 무거우면 덜 움직임 */
            Obj *o = objOf(idArg(c, 0, env), c);
            double J[2];
            C.curObj = o;
            mat12(c->args.v[1], env, J);
            C.curObj = NULL;
            if (o->anchored) return S_OK;
            double im = o->hasCol ? colInvM(o, 1) : 1;
            o->vel[0] += J[0] * im;
            o->vel[1] += J[1] * im;
            physKick(o);
            return S_OK;
        }
        if (IS("setVelocity")) {
            Obj *o = objOf(idArg(c, 0, env), c);
            double v[2];
            C.curObj = o;
            mat12(c->args.v[1], env, v);
            C.curObj = NULL;
            o->vel[0] = v[0];
            o->vel[1] = v[1];
            physKick(o);
            return S_OK;
        }
        if (IS("setVelocityX") || IS("setVelocityY")) {
            Obj *o = objOf(idArg(c, 0, env), c);
            int k = IS("setVelocityX") ? 0 : 1;
            C.curObj = o;
            double v = numArg(c->args.v[1], env);
            C.curObj = NULL;
            if (!isfinite(v)) {
                char *s = fmt_any(v_num(v));
                RT(c->args.v[1], "속도가 숫자가 아닙니다 (받은 값: %s)", s);
            }
            o->vel[k] = v;
            physKick(o);
            return S_OK;
        }
        if (IS("setAnchor")) {
            Obj *o = objOf(idArg(c, 0, env), c);
            int on = numArg(c->args.v[1], env) != 0;
            o->anchored = on;
            if (on) {
                o->vel[0] = o->vel[1] = 0;
            } else physKick(o);
            return S_OK;
        }
        if (IS("setCollider") || IS("setColider")) {
            needObj(c);
            double pos[2], size[2];
            mat12(c->args.v[0], env, pos);
            mat12(c->args.v[1], env, size);
            const char *id = idArg(c, 2, env);
            double e = numArg(c->args.v[3], env);
            int grav = numArg(c->args.v[4], env) != 0;
            if (!*id) RT(c->args.v[2], "콜라이더 id 가 비어 있습니다");
            if (!(e >= 0 && e <= 1)) {
                char *s = fmt_any(v_num(e));
                RT(c->args.v[3], "탄성계수는 0 ~ 1 사이입니다 (받은 값: %s)", s);
            }
            Obj *o = obj_get(id);
            if (o) {
                o->hasCol = 1;
                o->colOff[0] = pos[0] - o->pos[0];
                o->colOff[1] = pos[1] - o->pos[1];
                o->colSize[0] = size[0];
                o->colSize[1] = size[1];
                o->colE = e;
                o->colGrav = grav;
            } else {
                o = obj_new(id, OK_NONE);
                o->pos[0] = pos[0];
                o->pos[1] = pos[1];
                o->scale[0] = size[0];
                o->scale[1] = size[1];
                o->hasCol = 1;
                o->colSize[0] = size[0];
                o->colSize[1] = size[1];
                o->colE = e;
                o->colGrav = grav;
                camName(id, c);
                obj_set(o);
                born(o, c);
            }
            colOn = 1;
            physKick(o);
            redraw();
            return S_OK;
        }
        if (IS("setGravity")) {
            double f = numArg(c->args.v[0], env);
            if (!isfinite(f)) {
                char *s = fmt_any(v_num(f));
                RT(c->args.v[0], "중력 값이 숫자가 아닙니다 (받은 값: %s)", s);
            }
            gravScale = f;
            FOR_OBJ(o) if (o->hasCol && o->colGrav) {
                physStart();
                break;
            }
            return S_OK;
        }
        if (IS("setTrigger")) {
            needObj(c);
            double pos[2], size[2];
            mat12(c->args.v[0], env, pos);
            mat12(c->args.v[1], env, size);
            const char *id = idArg(c, 2, env);
            int hold = numArg(c->args.v[3], env) != 0;
            if (!*id) RT(c->args.v[2], "트리거 id 가 비어 있습니다");
            Obj *o = obj_get(id);
            int nw = 0;
            if (o) {
                o->hasTrig = 1;
                o->trigOff[0] = pos[0] - o->pos[0];
                o->trigOff[1] = pos[1] - o->pos[1];
                o->trigSize[0] = size[0];
                o->trigSize[1] = size[1];
                o->trigHold = hold;
            } else {
                o = obj_new(id, OK_NONE);
                o->pos[0] = pos[0];
                o->pos[1] = pos[1];
                o->scale[0] = size[0];
                o->scale[1] = size[1];
                o->hasTrig = 1;
                o->trigSize[0] = size[0];
                o->trigSize[1] = size[1];
                o->trigHold = hold;
                camName(id, c);
                obj_set(o);
                nw = 1;
            }
            o->isTrig = 0;
            o->trigId = "";
            trigOn = 1;
            checkTriggers();
            redraw();
            if (nw) born(o, c);
            return S_OK;
        }
        if (IS("setColliderVisible")) {
            GFX_SHOW_COL = numArg(c->args.v[0], env) != 0;
            redraw();
            return S_OK;
        }
        return S_OK;
    }
    /* ---------- DisPlayer ---------- */
    if (IS("setDisplay")) {
        sceneKind(c, c->oje ? 8 : 4);
        *skf(SCN) |= 1;
        rd_open();
        return S_OK;
    }
    if (IS("waitF")) return waitFrames(numArg(c->args.v[0], env), env, c);
    if (IS("setLink")) {
        setLink(c, env);
        return S_OK;
    }
    if (IS("escParent")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        skUnbone(o->id);
        if (o->parent) {
            IdSet *ks = setOf(&kids, o->parent, 0);
            if (ks) is_del(ks, o->id);
            o->parent = NULL;
        }
        return S_OK;
    }
    if (IS("splitParent")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        IdSet *ks = setOf(&kids, o->id, 0);
        if (ks) {
            for (int i = 0; i < ks->n; i++) {
                Obj *ch = obj_get(ks->v[i]);
                if (ch && ch->parent == o->id) ch->parent = NULL;
            }
            hm_del(&kids, o->id);
        }
        return S_OK;
    }
    if (IS("setObjPlg")) {
        needObj(c);
        int nv = c->args.n - 2;
        const char *id = idArg(c, nv, env);
        if (!*id) RT(c->args.v[nv], "오브젝트 id 가 비어 있습니다");
        C.curObj = obj_get(id);
        double vs[4][2];
        for (int i = 0; i < nv; i++) mat12(c->args.v[i], env, vs[i]);
        char color[8];
        colorArg(c->args.v[nv + 1], env, color);
        C.curObj = NULL;
        double x0 = INFINITY, x1 = -INFINITY, y0 = INFINITY, y1 = -INFINITY;
        for (int i = 0; i < nv; i++) {
            x0 = fmin(x0, vs[i][0]);
            x1 = fmax(x1, vs[i][0]);
            y0 = fmin(y0, vs[i][1]);
            y1 = fmax(y1, vs[i][1]);
        }
        double cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, w = x1 - x0, h = y1 - y0;
        Obj *old = obj_get(id);
        if (old && old->kind == OK_POLY && !strcmp(old->color, color) && old->pos[0] == cx && old->pos[1] == cy &&
            old->scale[0] == w && old->scale[1] == h && old->npts == nv) {
            int same = 1;
            for (int i = 0; i < nv; i++)
                if (old->pts[i][0] != vs[i][0] - cx || old->pts[i][1] != vs[i][1] - cy) same = 0;
            if (same) return S_OK;
        }
        Obj *no = obj_new(id, OK_POLY);
        no->pos[0] = cx;
        no->pos[1] = cy;
        no->scale[0] = w;
        no->scale[1] = h;
        strcpy(no->color, color);
        velNew(no, old);
        no->pts = jb_alloc(sizeof(double) * 2 * nv);
        no->npts = nv;
        for (int i = 0; i < nv; i++) {
            no->pts[i][0] = vs[i][0] - cx;
            no->pts[i][1] = vs[i][1] - cy;
        }
        no->pbase[0] = w ? w : 1;
        no->pbase[1] = h ? h : 1;
        keepRel(old, no);
        camName(id, c);
        obj_set(no);
        redraw();
        if (!old) born(no, c);
        return S_OK;
    }
    if (IS("setObjCyl")) {
        needObj(c);
        const char *id = idArg(c, 1, env);
        if (!*id) RT(c->args.v[1], "오브젝트 id 가 비어 있습니다");
        C.curObj = obj_get(id);
        double pos[2];
        mat12(c->args.v[0], env, pos);
        double r = numArg(c->args.v[2], env);
        char color[8];
        colorArg(c->args.v[3], env, color);
        C.curObj = NULL;
        if (!(r >= 0)) {
            char *s = fmt_any(v_num(r));
            RT(c->args.v[2], "반지름은 0 이상이어야 합니다 (받은 값: %s)", s);
        }
        Obj *old = obj_get(id);
        if (old && old->kind == OK_CIRCLE && !strcmp(old->color, color) && old->pos[0] == pos[0] &&
            old->pos[1] == pos[1] && old->scale[0] == r * 2 && old->scale[1] == r * 2)
            return S_OK;
        Obj *no = obj_new(id, OK_CIRCLE);
        no->pos[0] = pos[0];
        no->pos[1] = pos[1];
        no->scale[0] = no->scale[1] = r * 2;
        strcpy(no->color, color);
        velNew(no, old);
        keepRel(old, no);
        camName(id, c);
        obj_set(no);
        redraw();
        if (!old) born(no, c);
        return S_OK;
    }
    if (IS("saveAsSvg")) { /* ("id", "경로.svg") — 그 오브젝트와 자식 (setParent · 귀속) 을 벡터 그림으로 · 사각형 · 원 · 다각형 · 부채꼴 · 글자만 (그림 텍스쳐 · 3D 는 뺌) */
        Obj *root = objOf(idArg(c, 0, env), c);
        char *raw = strArg(c->args.v[1], env);
        size_t rl = strlen(raw);
        if (rl < 5 || strcasecmp(raw + rl - 4, ".svg")) {
            char m[300];
            snprintf(m, sizeof m, "%s", raw);
            free(raw);
            RT(c->args.v[1], "saveAsSvg 의 경로는 이름.svg 여야 합니다 (받은 값: \"%s\")", m);
        }
        if (root->kind == OK_M3D || root->kind == OK_F3D || root->kind == OK_NONE) {
            free(raw);
            RT(c->args.v[0],
               "'%s' 은(는) 2D 도형이 아닙니다 — saveAsSvg 는 사각형 · 원 · 다각형 · 부채꼴 · 글자만 그립니다",
               root->id);
        }
        if (root->hasTex && root->tex.ref) {
            free(raw);
            RT(c->args.v[0], "'%s' 은(는) 그림 텍스쳐 (mag) 가 입혀져 있어 SVG 로 바꿀 수 없습니다", root->id);
        }
        Obj **L = NULL;
        int nl = 0, cap = 0, skipT = 0, skip3 = 0;
        IdSet seen = {0};
        /* 부모 먼저 · 자식은 붙인 차례 */
        {
            Obj **Q = jb_alloc(sizeof(Obj *) * 64);
            int qn = 0, qc = 64;
            Q[qn++] = root;
            is_add(&seen, root->id);
            for (int h = 0; h < qn; h++) {
                Obj *o = Q[h];
                if (o->kind == OK_M3D || o->kind == OK_F3D || o->kind == OK_NONE) skip3++;
                else if (o->hasTex && o->tex.ref) skipT++;
                else if (!o->off && o->alpha != 0) {
                    if (nl == cap) {
                        cap = cap ? cap * 2 : 32;
                        L = jb_realloc(L, sizeof(Obj *) * cap);
                    }
                    L[nl++] = o;
                }
                IdSet *ks = setOf(&kids, o->id, 0);
                if (ks)
                    for (int i = 0; i < ks->n; i++) {
                        Obj *k = obj_get(ks->v[i]);
                        if (k && !k->dead && !is_has(&seen, k->id)) {
                            is_add(&seen, k->id);
                            if (qn == qc) {
                                qc *= 2;
                                Q = jb_realloc(Q, sizeof(Obj *) * qc);
                            }
                            Q[qn++] = k;
                        }
                    }
            }
            free(Q);
        }
        free(seen.v);
        /* 그리기 순서 = 층 (같은 층은 부모 먼저) */
        for (int i = 1; i < nl; i++) {
            Obj *t = L[i];
            int j = i - 1, lt = t->hasLayer ? t->layer : 0;
            while (j >= 0 && (L[j]->hasLayer ? L[j]->layer : 0) > lt) {
                L[j + 1] = L[j];
                j--;
            }
            L[j + 1] = t;
        }
        /* 오브젝트마다 세계 좌표 꼭짓점 (글자는 대략 상자) → 전체 범위 */
        double bx0 = 1e300, by0 = 1e300, bx1 = -1e300, by1 = -1e300;
#define SVB(x, y) \
    do { \
        double _x = (x), _y = (y); \
        if (_x < bx0) bx0 = _x; \
        if (_x > bx1) bx1 = _x; \
        if (_y < by0) by0 = _y; \
        if (_y > by1) by1 = _y; \
    } while (0)
        for (int i = 0; i < nl; i++) {
            Obj *o = L[i];
            double px = o->pos[0], py = o->pos[1], sw = fabs(o->scale[0]), sh = fabs(o->scale[1]), rot = o->angle * D2R,
                   cr = cos(rot), sr = sin(rot);
            int lines = 1;
            if (o->kind == OK_TEXT)
                for (const char *q = o->text; *q; q++)
                    if (*q == '\n') lines++;
            if (o->kind == OK_TEXT) {
                int mx = 0, cur = 0;
                for (const char *q = o->text;; q++) {
                    if (!*q || *q == '\n') {
                        if (cur > mx) mx = cur;
                        cur = 0;
                        if (!*q) break;
                    } else if (((unsigned char)*q & 0xC0) != 0x80) cur += ((unsigned char)*q >= 0xE0) ? 2 : 1;
                }
                sw = mx * fabs(o->size) * 0.5;
                sh = fabs(o->size) * 1.2 * lines;
            }
            if (o->hasNud) {
                px += o->nud[0] * sw / 2;
                py += o->nud[1] * sh / 2;
            }
            if (o->kind == OK_POLY && o->npts >= 3) {
                double fx = o->scale[0] / o->pbase[0], fy = o->scale[1] / o->pbase[1];
                for (int k = 0; k < o->npts; k++) {
                    double x = o->pts[k][0] * fx, y = o->pts[k][1] * fy;
                    SVB(px + x * cr - y * sr, py + x * sr + y * cr);
                }
            } else {
                double e = o->kind == OK_TEXT && o->outline ? fmax(2, fabs(o->size) / 8) : 0;
                for (int k = 0; k < 4; k++) {
                    double x = (k & 1 ? 1 : -1) * (sw / 2 + e), y = (k & 2 ? 1 : -1) * (sh / 2 + e);
                    SVB(px + x * cr - y * sr, py + x * sr + y * cr);
                }
            }
        }
#undef SVB
        if (!nl) {
            bx0 = by0 = 0;
            bx1 = by1 = 1;
        }
        bx0 -= 1;
        by0 -= 1;
        bx1 += 1;
        by1 += 1;
        SvgB B = {0};
        double W = bx1 - bx0, H = by1 - by0;
        buf_fmt(&B,
                "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%.6g\" "
                "height=\"%.6g\" viewBox=\"0 0 %.6g %.6g\">\n",
                W, H, W, H);
#define SX(x) ((x) - bx0)
#define SY(y) (by1 - (y))
        for (int i = 0; i < nl; i++) {
            Obj *o = L[i];
            double px = o->pos[0], py = o->pos[1], sw = fabs(o->scale[0]), sh = fabs(o->scale[1]), deg = o->angle,
                   al = o->alpha < 0 ? 1 : o->alpha / 255.0;
            char fill[40];
            char oc_[8];
            snprintf(oc_, sizeof oc_, "%s", o->color[0] ? o->color : "#ffffff");
            if (o->caOn) {
                double v_[3];
                hexRgb(oc_, v_);
                rd_adj_rgb(o, v_);
                rgbHex(v_, oc_);
            }
            snprintf(fill, sizeof fill, "fill=\"%s\"", oc_);
            char op[40] = "";
            if (al < 1) snprintf(op, sizeof op, " fill-opacity=\"%.3g\"", al);
            int lines = 1;
            if (o->kind == OK_TEXT)
                for (const char *q = o->text; *q; q++)
                    if (*q == '\n') lines++;
            if (o->kind == OK_TEXT) {
                double fs = fabs(o->size);
                sh = fs * 1.2 * lines;
                int mx = 0, cur = 0;
                for (const char *q = o->text;; q++) {
                    if (!*q || *q == '\n') {
                        if (cur > mx) mx = cur;
                        cur = 0;
                        if (!*q) break;
                    } else if (((unsigned char)*q & 0xC0) != 0x80) cur += ((unsigned char)*q >= 0xE0) ? 2 : 1;
                }
                sw = mx * fs * 0.5;
            }
            if (o->hasNud) {
                px += o->nud[0] * sw / 2;
                py += o->nud[1] * sh / 2;
            }
            char tr[96] = "";
            if (deg) snprintf(tr, sizeof tr, " transform=\"rotate(%.6g %.6g %.6g)\"", -deg, SX(px), SY(py));
            buf_fmt(&B, "  <!-- %s -->\n", o->id);
            if (o->kind == OK_RECT)
                buf_fmt(&B, "  <rect x=\"%.6g\" y=\"%.6g\" width=\"%.6g\" height=\"%.6g\" %s%s%s/>\n", SX(px - sw / 2),
                        SY(py + sh / 2), sw, sh, fill, op, tr);
            else if (o->kind == OK_CIRCLE)
                buf_fmt(&B, "  <ellipse cx=\"%.6g\" cy=\"%.6g\" rx=\"%.6g\" ry=\"%.6g\" %s%s%s/>\n", SX(px), SY(py),
                        sw / 2, sh / 2, fill, op, tr);
            else if (o->kind == OK_POLY && o->npts >= 3) {
                double fx = o->scale[0] / o->pbase[0], fy = o->scale[1] / o->pbase[1];
                buf_fmt(&B, "  <polygon points=\"");
                for (int k = 0; k < o->npts; k++)
                    buf_fmt(&B, "%s%.6g,%.6g", k ? " " : "", SX(px + o->pts[k][0] * fx), SY(py + o->pts[k][1] * fy));
                buf_fmt(&B, "\" %s%s%s/>\n", fill, op, tr);
            } else if (o->kind == OK_TEXT) {
                double fs = fabs(o->size), ol = o->outline ? fmax(2, fs / 8) : 0, top = py + sh / 2;
                buf_fmt(&B, "  <text font-family=\"sans-serif\" font-size=\"%.6g\" %s%s", fs, fill, op);
                if (ol)
                    buf_fmt(
                        &B,
                        " stroke=\"#000000\" stroke-width=\"%.6g\" stroke-linejoin=\"round\" paint-order=\"stroke\"",
                        ol * 2);
                buf_fmt(&B, "%s>", tr);
                const char *q = o->text;
                int ln = 0;
                while (1) {
                    const char *e = strchr(q, '\n');
                    size_t n = e ? (size_t)(e - q) : strlen(q);
                    char a = ln < 32 ? o->lal[ln] : 0;
                    const char *an = a == 'l' ? "start" : a == 'r' ? "end" : "middle";
                    double x = a == 'l' ? px - sw / 2 : a == 'r' ? px + sw / 2 : px;
                    buf_fmt(&B, "<tspan x=\"%.6g\" y=\"%.6g\" text-anchor=\"%s\" dominant-baseline=\"central\">", SX(x),
                            SY(top - fs * 1.2 * (ln + 0.5)), an);
                    for (size_t k = 0; k < n; k++) {
                        char ch = q[k];
                        if (ch == '&') buf_str(&B, "&amp;");
                        else if (ch == '<') buf_str(&B, "&lt;");
                        else if (ch == '>') buf_str(&B, "&gt;");
                        else if (ch == '"') buf_str(&B, "&quot;");
                        else if (ch != '\r') buf_ch(&B, ch);
                    }
                    buf_str(&B, "</tspan>");
                    ln++;
                    if (!e) break;
                    q = e + 1;
                }
                buf_str(&B, "</text>\n");
            }
        }
#undef SX
#undef SY
        buf_str(&B, "</svg>\n");
        char *path = NULL;
        int ok = jb_write_proj(raw, c->file, (const unsigned char *)B.s, B.n, &path);
        free(L);
        free(B.s);
        if (!ok) {
            char m[300];
            snprintf(m, sizeof m, "%s", raw);
            free(raw);
            RT(c->args.v[1], "쓸 수 없는 경로입니다 (받은 값: \"%s\")", m);
        }
        rt_sys("🖼 %s → %s (%d개)", root->id, path, nl);
        if (skipT || skip3) rt_sys("⚠ saveAsSvg: 그림 텍스쳐 %d개 · 3D/빈 오브젝트 %d개는 뺐습니다", skipT, skip3);
        free(path);
        free(raw);
        return S_OK;
    }
    {
        int r = tblCall(c, env);
        if (r >= 0) return r;
    } /* 표 (g12b) */
    /* 부채꼴 — [x, y] = 꼭짓점 (원 가운데) · 반지름 · 벌어진 각 (0 ~ 360) · 가운데 방향 (도 · 0 = 오른쪽 · 90 = 위)
     * */
    if (IS("setObjFan") || IS("setFanAngle") || IS("setFanPivot")) {
        if (!IS("setObjFan")) {
            Obj *o = objOf(idArg(c, 0, env), c);
            double v = numArg(c->args.v[1], env);
            if (!o->isFan) RT(c->args.v[0], "'%s' 은(는) 부채꼴 (dis.setObjFan) 이 아닙니다", o->id);
            if (!isfinite(v)) RT(c->args.v[1], "각도가 수가 아닙니다");
            if (IS("setFanAngle") && (v < 0 || v > 360)) {
                char *s = fmt_any(v_num(v));
                RT(c->args.v[1], "벌어진 각은 0 ~ 360 이어야 합니다 (받은 값: %s)", s);
            }
            int ez = c->args.n >= 3 ? easeTypeAt(c, env, 2) : 0;
            double ms = tweenMs(c, env);
            int pr = IS("setFanAngle") ? 8 : 9;
            if (ms > 0) {
                double to[1] = {v};
                TW_EASE = ez;
                return tween(o, pr, to, 1, ms, env, c);
            }
            Tw *pw = twOf(o, pr);
            if (pw) twEnd(pw);
            o->fan[pr - 7] = v;
            fanBuild(o);
            redraw();
            return S_OK;
        }
        needObj(c);
        const char *id = idArg(c, 1, env);
        if (!*id) RT(c->args.v[1], "오브젝트 id 가 비어 있습니다");
        C.curObj = obj_get(id);
        double pos[2];
        mat12(c->args.v[0], env, pos);
        double r = numArg(c->args.v[2], env), a = numArg(c->args.v[3], env), pv = numArg(c->args.v[4], env);
        char color[8];
        colorArg(c->args.v[5], env, color);
        C.curObj = NULL;
        if (!(r >= 0)) {
            char *s = fmt_any(v_num(r));
            RT(c->args.v[2], "반지름은 0 이상이어야 합니다 (받은 값: %s)", s);
        }
        if (!(a >= 0 && a <= 360)) {
            char *s = fmt_any(v_num(a));
            RT(c->args.v[3], "벌어진 각은 0 ~ 360 이어야 합니다 (받은 값: %s)", s);
        }
        if (!isfinite(pv)) RT(c->args.v[4], "가운데 방향이 수가 아닙니다");
        Obj *old = obj_get(id);
        if (old && old->isFan && !strcmp(old->color, color) && old->pos[0] == pos[0] && old->pos[1] == pos[1] &&
            old->fan[0] == r && old->fan[1] == a && old->fan[2] == pv)
            return S_OK;
        Obj *no = obj_new(id, OK_POLY);
        no->pos[0] = pos[0];
        no->pos[1] = pos[1];
        no->scale[0] = no->scale[1] = r * 2;
        strcpy(no->color, color);
        velNew(no, old);
        no->isFan = 1;
        no->fan[0] = r;
        no->fan[1] = a;
        no->fan[2] = pv;
        no->pbase[0] = no->pbase[1] = r > 0 ? r * 2 : 1;
        fanBuild(no);
        keepRel(old, no);
        camName(id, c);
        obj_set(no);
        redraw();
        if (!old) born(no, c);
        return S_OK;
    }
    if (IS("setObjAlpha")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        double av0 = numArg(c->args.v[1], env);
        /* 소수 = 0 ~ 1 (0.5 = 반투명) · 정수 = 0 ~ 255 (예전 그대로) */
        if (c->args.v[1]->ty == TY_FLOAT && !c->args.v[1]->anyInt) av0 *= 255;
        double av = floor(av0 + 0.5);
        if (!isfinite(av)) av = 0;
        int a = av < 0 ? 0 : av > 255 ? 255 : (int)av;
        double ms = tweenMs(c, env);
        if (ms > 0) {
            double to[1] = {a};
            return tween(o, 2, to, 1, ms, env, c);
        }
        if ((o->alpha < 0 ? 255 : o->alpha) != a) {
            o->alpha = a;
            redraw();
        }
        return S_OK;
    }
    if (IS("setObjColor")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        char cl[8];
        colorArg(c->args.v[1], env, cl);
        double ms = tweenMs(c, env);
        if (ms > 0) {
            double to[3];
            hexRgb(cl, to);
            return tween(o, 5, to, 3, ms, env, c);
        }
        if (strcmp(o->color, cl)) {
            strcpy(o->color, cl);
            redraw();
        }
        return S_OK;
    }
    if (IS("setObjHue") || IS("setObjSat") ||
        IS("setObjBright")) { /* ("id", 값(, "mul" | "set")) — "mul" = 원래 색 기준 (색조는 더할 각도 · 채도 · 명도는 배율) · "set" = 그 값으로 */
        int k = IS("setObjHue") ? 0 : IS("setObjSat") ? 1 : 2, set = 0;
        Obj *o = objOf(idArg(c, 0, env), c);
        double v = numArg(c->args.v[1], env);
        if (c->args.n > 2) {
            char *m = strArg(c->args.v[2], env);
            set = !strcmp(m, "set");
            if (!set && strcmp(m, "mul"))
                RT(c->args.v[2], "%s 의 방식은 \"mul\" (원래 색 기준) · \"set\" (그 값으로) 입니다 (받은 값: \"%s\")",
                   n, m);
            free(m);
        }
        if (o->ter || o->gas) RT(c->args.v[0], "%s 은(는) 지형 · 기체에는 쓸 수 없습니다 ('%s')", n, o->id);
        double hi = set ? 1 : 4;
        if (!isfinite(v) || (k && (v < 0 || v > hi))) {
            char *s = fmt_any(v_num(v));
            if (!k) RT(c->args.v[1], "색조는 각도 (수) 입니다 (받은 값: %s)", s);
            RT(c->args.v[1], "%s는 \"%s\" 에서 0 ~ %d 입니다 (받은 값: %s)", k == 1 ? "채도" : "명도",
               set ? "set" : "mul", (int)hi, s);
        }
        double ms = tweenMs(c, env);
        if (ms > 0) {
            double to[2] = {v, set};
            return tween(o, 10 + k, to, 2, ms, env, c);
        }
        Tw *pw = twOf(o, 10 + k);
        if (pw) twEnd(pw);
        if (!k) v = fmod(v, 360);
        caPut(o, k, v, set);
        redraw();
        return S_OK;
    }
    if (IS("setObjOverlay")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        char cl[8];
        colorArg(c->args.v[1], env, cl);
        double av = floor(numArg(c->args.v[2], env) + 0.5);
        if (!isfinite(av)) av = 0;
        int a = av < 0 ? 0 : av > 255 ? 255 : (int)av;
        double ms = tweenMs(c, env);
        if (ms > 0) {
            if (!o->hasOv || !o->ovA) {
                o->hasOv = 1;
                strcpy(o->ovColor, cl);
                o->ovA = 0;
            }
            double to[4];
            hexRgb(cl, to);
            to[3] = a;
            return tween(o, 4, to, 4, ms, env, c);
        }
        Tw *pw = twOf(o, 4);
        if (pw) twEnd(pw);
        if (!o->hasOv || strcmp(o->ovColor, cl) || o->ovA != a) {
            o->hasOv = 1;
            strcpy(o->ovColor, cl);
            o->ovA = a;
            redraw();
        }
        return S_OK;
    }
    if (IS("setGlow")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        char cl[8];
        colorArg(c->args.v[1], env, cl);
        double st = numArg(c->args.v[2], env);
        if (!(st >= 0)) {
            char *s = fmt_any(v_num(st));
            RT(c->args.v[2], "빛 번짐 세기는 0 이상이어야 합니다 (받은 값: %s)", s);
        }
        int ng = st > 0;
        if (o->hasGlow != ng || (ng && (strcmp(o->glowColor, cl) || o->glowS != st))) {
            o->hasGlow = ng;
            if (ng) {
                strcpy(o->glowColor, cl);
                o->glowS = st;
            }
            redraw();
        }
        return S_OK;
    }
    if (IS("rotateObj")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        double a = numArg(c->args.v[1], env);
        if (!isfinite(a)) a = 0;
        double ms = numArg(c->args.v[2], env);
        if (!(ms >= 0)) {
            char *s = fmt_any(v_num(ms));
            RT(c->args.v[2], "돌리는 시간은 0 이상이어야 합니다 (받은 값: %s)", s);
        }
        Tw *p = twOf(o, 3);
        double to = (p ? p->to[0] : o->angle) + a;
        if (ms > 0) {
            double t1[1] = {to};
            return tween(o, 3, t1, 1, ms, env, c);
        }
        if (p) twEnd(p);
        if (o->angle != to) {
            setAng(o, to);
            redraw();
        }
        return S_OK;
    }
    if (IS("setRenderLimit")) {
        double r = numArg(c->args.v[0], env);
        if (!(r >= 0)) {
            char *s = fmt_any(v_num(r));
            RT(c->args.v[0], "그리기 반지름은 0 이상이어야 합니다 (받은 값: %s) — 0 = 제한 없음", s);
        }
        renderLim = r;
        redraw();
        return S_OK;
    }
    /* 화면 2배 범위 밖에서도 얼리지 않음 (어디서나 그리기 준비) · Out = 되돌림 */
    if (IS("setObjRenderable") || IS("setObjRenderableOut")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        int on = IS("setObjRenderable");
        if (o->rAny != on) {
            o->rAny = on;
            o->frz = 0;
            redraw();
        }
        return S_OK;
    }
    if (IS("setStream")) { /* oje.setStream("id", bit) — 월드 반경 (없으면 500) 밖이면 잠듦: 그리기 · 물리 멈춤 (지워지지 않음 · 값은 그대로 읽고 씀) */
        Obj *o = objOf(idArg(c, 0, env), c);
        if (o->kind != OK_M3D) RT(c->args.v[0], "'%s' 은(는) 3D 모델이 아닙니다 (setStream 은 obJector 모델에)", o->id);
        o->strm = numArg(c->args.v[1], env) != 0;
        return S_OK;
    }
    if (IS("disableObj") || IS("enableObj")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        int off = IS("disableObj");
        if (o->cam && off) RT(c, "카메라 '%s' 는 비활성화할 수 없습니다", o->id);
        o->slpOff = 0; /* 사용자가 직접 켜고 끔 — 잠들기 (setStream) 가 깨울 때 되돌리지 않음 */
        if (!!o->off == off) return S_OK;
        o->off = off;
        if (off) offOn = 1;
        redraw();
        if (!off) physStart();
        return S_OK;
    }
    if (IS("setTxtContent")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        char *v = strArg(c->args.v[1], env);
        textOf(o, c);
        if (strcmp(o->text, v)) {
            free(o->text);
            o->text = v;
            redraw();
        } else free(v);
        return S_OK;
    }
    if (IS("setTilemap")) {
        needObj(c);
        double pos[2];
        mat12(c->args.v[0], env, pos);
        char *raw = strArg(c->args.v[1], env);
        const char *path = hm_get(&imgAlias, jb_in(raw));
        if (!path) {
            char *nn = path_resolve(raw, c->file);
            if (nn && proj_file(nn)) path = proj_file(nn)->path;
            free(nn);
        }
        if (!path || !jb_is_tl(path))
            RT(c->args.v[1],
               "'%s' 은(는) 타일맵(.tl)이 아닙니다 (mag.importFile(\"경로.tl\") save as (\"%s\"); 로 이름을 붙이거나 .tl 경로를 쓰세요)",
               raw, raw);
        int r = tilemapPlace(raw, path, pos[0], pos[1], c);
        free(raw);
        return r;
    }
    if (IS("setObjLayer")) {
        /* 장면 칸의 레이어 (id = 장면 이름) */
        if (nPIP && pipLayer(idArg(c, 0, env), i32(numArg(c->args.v[1], env)))) return S_OK;
        Obj *o = objOf(idArg(c, 0, env), c);
        int k = i32(numArg(c->args.v[1], env));
        if (o->layer != k || !layerOn) {
            o->layer = k;
            o->hasLayer = 1;
            layerOn = 1;
            redraw();
        }
        return S_OK;
    }
    if (IS("ascendObjLayer")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        int k = i32(numArg(c->args.v[1], env));
        IdSet seen = {0};
        Obj **st = jb_alloc(sizeof(Obj *) * 16);
        int ns = 0, cs_ = 16;
        st[ns++] = o;
        while (ns) {
            Obj *x = st[--ns];
            if (is_has(&seen, x->id)) continue;
            is_add(&seen, x->id);
            x->layer += k;
            x->hasLayer = 1;
            IdSet *ks = setOf(&kids, x->id, 0);
            if (ks)
                for (int i = ks->n - 1; i >= 0; i--) {
                    Obj *m = obj_get(ks->v[i]);
                    if (m) {
                        if (ns == cs_) {
                            cs_ *= 2;
                            st = jb_realloc(st, sizeof(Obj *) * cs_);
                        }
                        st[ns++] = m;
                    }
                }
        }
        free(st);
        free(seen.v);
        layerOn = 1;
        redraw();
        return S_OK;
    }
    if (IS("tagObj")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        char *tg = strArg(c->args.v[1], env);
        if (!*tg || strpbrk(tg, "<>"))
            RT(c->args.v[1], "태그 이름은 비어 있거나 < > 가 들어갈 수 없습니다 — 받은 값: \"%s\"", tg);
        const char *it = jb_in(tg);
        free(tg);
        for (int i = 0; i < o->ntags; i++)
            if (o->tags[i] == it) return S_OK;
        o->tags = jb_realloc((void *)o->tags, sizeof(char *) * (o->ntags + 1));
        o->tags[o->ntags++] = it;
        return S_OK;
    }
    if (IS("cloneObj")) { /* dis.cloneObj("원본", "새 id"); — 모양 · 위치 · 크기 · 색 · 글자 · 태그 · 충돌 · 부모를 복사하고 귀속 코드를 처음부터 (변수는 처음 값 · 자식 · 움직이는 중인 것은 복사하지 않음) */
        needObj(c);
        Obj *s = objOf(idArg(c, 0, env), c);
        const char *id;
        if (c->args.n > 1) id = idArg(c, 1, env);
        /* 새 id 를 안 적음 = 원본.1 · 원본.2 … (복제본을 복제해도 처음 원본 이름) */
        else {
            char *t = jb_fmt("%s.%%count%%", s->clo ? s->clo : s->id);
            id = jb_in(t);
            free(t);
        }
        if (!*id) RT(c->args.v[1], "새 오브젝트 id 가 비어 있습니다");
        if (isTagId(id)) RT(c->args.v[1], "새 id 에는 태그 (\"<태그>\") 를 쓸 수 없습니다");
        if (c->args.n > 1) camName(id, c);
        if (s->cam || s->spk) RT(c, "카메라 · 스피커는 복제할 수 없습니다 ('%s')", s->id);
        if (s->kind == OK_F3D)
            RT(c, "'%s' 은(는) 3D 모델의 면이라 복제할 수 없습니다 — 모델 ('%s') 을 복제하십시오", s->id,
               s->m3 ? s->m3->owner : "?");
        id = cloneId(id);
        if (obj_has(id))
            RT(c->args.v[1],
               "'%s' 오브젝트가 이미 있습니다 — 복제는 새 id 로 만듭니다 (\"%s.%%count%%\" 처럼 적으면 번호가 붙음)",
               id, s->id);
        Obj *o = obj_new(id, s->kind);
        *o = *s;
        o->caTw = 0;
        o->id = id;
        o->dead = 0;
        o->rc = NULL;
        o->an = NULL;
        o->bst = NULL;
        o->soft = softDup(s->soft);
        if (o->soft) softAny = 1;
        o->tbl = tblDup(s->tbl);
        o->inb = NULL;
        o->sld = sldDup(s, o);
        o->vid = NULL;
        o->clo = s->clo ? s->clo : s->id;
        o->afi = NULL;
        if (s->afi) {
            double af[3];
            rd_afi_get(s, af);
            rd_afi_set(o, af[0], af[1], (int)af[2]);
        }
        o->insts = NULL;
        o->ninsts = 0;
        o->colN = 0;
        o->colWith = NULL;
        o->hits = NULL;
        o->isTrig = 0;
        o->trigId = "";
        o->text = s->text ? jb_strdup(s->text) : NULL;
        o->fitT = NULL;
        o->fitOk = 0;
        if (s->npts) {
            o->pts = jb_alloc(sizeof(double[2]) * s->npts);
            memcpy(o->pts, s->pts, sizeof(double[2]) * s->npts);
        }
        if (s->ntags) {
            o->tags = jb_alloc(sizeof(char *) * s->ntags);
            memcpy((void *)o->tags, s->tags, sizeof(char *) * s->ntags);
        }
        if (s->nscenes) {
            o->scenes = jb_alloc(sizeof(int) * s->nscenes);
            memcpy(o->scenes, s->scenes, sizeof(int) * s->nscenes);
        }
        if (o->parent) is_add(setOf(&kids, o->parent, 1), o->id);
        obj_set(o);
        if (s->vid) vidDup(s, o);
        if (s->kind == OK_M3D && s->m3) { /* 3D 모델: 면 (id_k) 도 새 id 로 (색 · 투명도 · 텍스쳐 그대로) */
            o->m3 = jb_alloc(sizeof(M3));
            *o->m3 = *s->m3;
            o->m3->fids = jb_alloc(sizeof(char *) * (s->m3->nf ? s->m3->nf : 1));
            /* 빛 · 그림자 캐시는 따로 (같이 쓰면 한쪽이 놓을 때 다른 쪽이 놓인 것을 읽음) */
            {
                M3 *m = o->m3;
                m->svm = NULL;
                m->svN = 0;
                m->svKey = 0;
                m->fco = NULL;
                m->fcg = 0;
                m->slc = NULL;
                m->slcKey = 0;
                m->dvl = NULL;
                m->ndvl = m->cdvl = 0;
                m->dvf = NULL;
                m->dvKey = 0;
                m->lodCur = m->lodPrev = 0;
                m->sa = SKA(s->m3) ? saDup(s->m3->sa) : NULL;
                if (m->sa) skList(o->id);
            }
            for (int k = 0; k < s->m3->nf; k++) {
                char *t = jb_fmt("%s_%d", id, k + 1);
                o->m3->fids[k] = jb_in(t);
                free(t);
                Obj *sf = obj_get(s->m3->fids[k]);
                Obj *f = faceNew(o, k, sf ? sf->color : s->color, NULL);
                if (sf && sf->vid) {
                    vidDup(sf, f);
                    vidFaces(f);
                }
                if (sf) {
                    f->hasTex = sf->hasTex;
                    f->tex = sf->tex;
                    f->texRot = sf->texRot;
                    f->alpha = sf->alpha;
                    caCopy(f, sf);
                    if (sf->ntags) {
                        f->tags = jb_alloc(sizeof(char *) * sf->ntags);
                        f->ntags = sf->ntags;
                        memcpy((void *)f->tags, sf->tags, sizeof(char *) * sf->ntags);
                    }
                }
            }
        }
        if (o->vid) vidFaces(o);
        redraw();
        if (o->hasCol) physKick(o);
        Inst **made = jb_alloc(sizeof(Inst *) * (s->ninsts + 1));
        int nm = 0;
        for (int i = 0; i < s->ninsts; i++)
            if (!s->insts[i]->rt) {
                Inst *in = initInst(o, s->insts[i]->path);
                if (in) {
                    privSeed(in, s->insts[i]);
                    made[nm++] = in;
                }
            }
        for (int i = 0; i < nm; i++)
            if (!made[i]->tk->dead) startInst(o, made[i]);
        free(made);
        return S_OK;
    }
    if (IS("removeObj")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        if (o->kind == OK_F3D)
            RT(c, "'%s' 은(는) 3D 모델의 면이라 따로 지울 수 없습니다 — 모델 ('%s') 을 지우거나 투명도를 0 으로", o->id,
               o->m3 ? o->m3->owner : "?");
        objRemove(o);
        return S_OK;
    }
    if (IS("enableScreenScale") || IS("disableScreenScale")) {
        rd_screen_scale(IS("enableScreenScale"));
        return S_OK;
    }
    if (IS("setResol")) { /* dis.setResol(짧은 쪽) — 0 = 화면에 맞춤 (기본) · 웹과 같은 문구 */
        double v = evn(c->args.v[0], env);
        int n = (int)v;
        if (!(n == 0 || (n >= 16 && n <= 100000)))
            RT(c->args.v[0], "setResol 의 값은 0 (화면에 맞춤) 이나 16 ~ 100000 입니다 (받은 값: %d)", n);
        rd_set_resol(n);
        redraw();
        return S_OK;
    }
    if (IS("setVector")) { /* dis/oje.setVector("vid", "a", "b") */
        const char *v = idArg(c, 0, env), *a = idArg(c, 1, env), *b = idArg(c, 2, env);
        objOf(a, c->args.v[1]);
        objOf(b, c->args.v[2]);
        if (a == b) RT(c, "선은 서로 다른 두 오브젝트를 잇습니다 ('%s')", a);
        VLine *L = NULL;
        for (int i = 0; i < nVLN; i++)
            if (VLN[i].id == v) L = &VLN[i];
        if (!L) {
            if (nVLN >= VLN_MAX) RT(c, "선 (setVector) 은 %d 개까지입니다", VLN_MAX);
            L = &VLN[nVLN++];
            memset(L, 0, sizeof *L);
            L->id = v;
            L->th = 0;
        }
        L->a = a;
        L->b = b;
        L->dim = c->oje ? 3 : 2;
        redraw();
        return S_OK;
    }
    if (IS("setLine")) { /* dis/oje.setLine("vid", 굵기, 색) — 굵기 0 = 안 그림 */
        const char *v = idArg(c, 0, env);
        VLine *L = NULL;
        for (int i = 0; i < nVLN; i++)
            if (VLN[i].id == v) L = &VLN[i];
        if (!L)
            RT(c->args.v[0], "선 '%s' 이(가) 없습니다 (먼저 setVector(\"%s\", \"오브젝트1\", \"오브젝트2\");)", v, v);
        double th = numArg(c->args.v[1], env);
        if (!(th >= 0)) RT(c->args.v[1], "선 굵기는 0 이상입니다");
        char *h = strArg(c->args.v[2], env);
        if (!jb_hex_ok(h)) RT(c->args.v[2], "색은 헥스코드여야 합니다 (예: \"#1e90ff\") — 받은 값: \"%s\"", h);
        unsigned r, g, b, a = 255;
        const char *x = h[0] == '#' ? h + 1 : h;
        if (strlen(x) >= 8) sscanf(x, "%2x%2x%2x%2x", &r, &g, &b, &a);
        else sscanf(x, "%2x%2x%2x", &r, &g, &b);
        free(h);
        L->th = th;
        L->c[0] = r;
        L->c[1] = g;
        L->c[2] = b;
        L->c[3] = a;
        redraw();
        return S_OK;
    }
    /* 2D · 3D 같음 (3D 는 m3Set 이 자식 · 묶음을 따라 옮김) */
    if (IS("setParent") || IS("setParentOf") || IS("setChildOf")) {
        char *a = strArg(c->relChild, env), *b = strArg(c->relParent, env);
        Obj *ch = objOf(rid(a), c->relChild), *pa = objOf(rid(b), c->relParent);
        free(a);
        free(b);
        if (ch == pa) RT(c, "오브젝트 '%s' 을(를) 자기 자신의 부모로 할 수 없습니다", ch->id);
        skUnbone(ch->id);
        if (isAncestor(ch->id, pa->id))
            RT(c, "'%s' 은(는) 이미 '%s' 의 자식이라 부모로 할 수 없습니다 (순환)", pa->id, ch->id);
        if (ch->parent) {
            IdSet *ks = setOf(&kids, ch->parent, 0);
            if (ks) is_del(ks, ch->id);
        }
        ch->parent = pa->id;
        is_add(setOf(&kids, pa->id, 1), ch->id);
        if (pa->ui && !ch->ui) {
            uiTree(ch);
            redraw();
        }
        return S_OK;
    }
    if (IS("setFont")) {
        char *v = strArg(c->args.v[0], env);
        const char *path = c->fontPath ? c->fontPath : hm_get(&imgAlias, jb_in(v));
        if (!path) {
            char *nn = path_resolve(v, c->file);
            if (nn && proj_file(nn)) path = proj_file(nn)->path;
            free(nn);
        }
        if (!path)
            RT(c->args.v[0],
               "'%s' 은(는) 글꼴 경로나 이름이 아닙니다 (프로젝트 안 .ttf 경로 · mag.importFile 로 붙인 이름)", v);
        if (!jb_is_ttf(path)) RT(c->args.v[0], "setFont 은 .ttf · .otf 글꼴 파일만 씁니다: %s", path);
        if (!rd_set_font(path)) RT(c->args.v[0], "글꼴 '%s' 을(를) 읽지 못했습니다 (손상되었거나 .ttf 가 아님)", path);
        gfx_font_changed();
        redraw();
        free(v);
        return S_OK;
    }
    /* 칸 장면이 창을 바꾸지 않게 */
    if ((IS("setVsync") || IS("setFullscreen")) && PIP_IN >= 0) {
        static int warned;
        if (!warned) {
            warned = 1;
            rt_sys(
                "⚠ 장면 칸 안의 장면에서는 %s 을(를) 쓰지 않습니다 — 창 전체에 걸리는 명령이라 바깥 장면에서 부르세요",
                n);
        }
        return S_OK;
    }
    if (IS("setVsync")) {
        rd_set_vsync(evn(c->args.v[0], env) != 0);
        return S_OK;
    }
    /* dis · oje.setVsync(bit) */
    if (IS("setFullscreen")) {
        rd_set_fullscreen(evn(c->args.v[0], env) != 0);
        return S_OK;
    } /* dis · oje.setFullscreen(bit) */
    if (IS("setDisplayColor")) {
        char *h = strArg(c->args.v[0], env);
        if (!jb_hex_ok(h)) RT(c, "색은 헥스코드여야 합니다 (예: \"#1e90ff\") — 받은 값: \"%s\"", h);
        snprintf(bgColor, sizeof bgColor, "#%s", h[0] == '#' ? h + 1 : h);
        skf(SCN);
        memcpy(BGS[SCN], bgColor, 8);
        rd_set_bg(bgColor);
        free(h);
        return S_OK;
    }
    if (IS("setupObject")) {
        sceneKind(c, c->oje ? 8 : 4);
        *skf(SCN) |= 2;
        rt_sys(c->oje ? "obJector: 오브젝트 기능 활성화" : "DisPlayer: 오브젝트 기능 활성화");
        return S_OK;
    }
    if (IS("setParticle")) return ptcCmd(c, env, 2);
    if (fogCmd(c, env, n, 2)) return S_OK;
    if (IS("setObject")) {
        needObj(c);
        const char *id = idArg(c, 1, env);
        if (!*id) RT(c->args.v[1], "오브젝트 id 가 비어 있습니다");
        C.curObj = obj_get(id);
        double pos[2], scale[2];
        char color[8];
        mat12(c->args.v[0], env, pos);
        mat12(c->args.v[2], env, scale);
        colorArg(c->args.v[3], env, color);
        C.curObj = NULL;
        Obj *old = obj_get(id);
        if (old && old->kind == OK_RECT && !strcmp(old->color, color) && old->pos[0] == pos[0] &&
            old->pos[1] == pos[1] && old->scale[0] == scale[0] && old->scale[1] == scale[1])
            return S_OK;
        Obj *no = obj_new(id, OK_RECT);
        no->pos[0] = pos[0];
        no->pos[1] = pos[1];
        no->scale[0] = scale[0];
        no->scale[1] = scale[1];
        strcpy(no->color, color);
        velNew(no, old);
        keepRel(old, no);
        camName(id, c);
        obj_set(no);
        redraw();
        if (!old) born(no, c);
        return S_OK;
    }
    if (IS("setText")) {
        needObj(c);
        {
            int r = inbSetTextCmd(c, env);
            if (r >= 0) return r;
        } /* 입력칸 id 면 글자 크기 · 색 · 내용 */
        const char *id = idArg(c, 2, env);
        if (!*id) RT(c->args.v[2], "글자 오브젝트 id 가 비어 있습니다");
        Obj *old = obj_get(id);
        C.curObj = old;
        double pos[2];
        mat12(c->args.v[0], env, pos);
        char *text = strArg(c->args.v[1], env);
        double size = numArg(c->args.v[3], env);
        int outline = numArg(c->args.v[4], env) != 0;
        char color[8];
        colorArg(c->args.v[5], env, color);
        C.curObj = NULL;
        if (!(size > 0)) {
            char *s = fmt_any(v_num(size));
            RT(c->args.v[3], "폰트 크기는 0 보다 커야 합니다 (받은 값: %s)", s);
        }
        old = obj_get(id);
        if (old && old->kind == OK_TEXT && !strcmp(old->text, text) && old->size == size && old->outline == outline &&
            !strcmp(old->color, color) && old->pos[0] == pos[0] && old->pos[1] == pos[1]) {
            free(text);
            return S_OK;
        }
        Obj *no = obj_new(id, OK_TEXT);
        no->text = text;
        no->size = size;
        no->outline = outline;
        strcpy(no->color, color);
        no->pos[0] = pos[0];
        no->pos[1] = pos[1];
        no->scale[0] = 0;
        no->scale[1] = size;
        velNew(no, old);
        keepRel(old, no);
        camName(id, c);
        obj_set(no);
        redraw();
        if (!old) born(no, c);
        return S_OK;
    }
    if (IS("setTextNudge") &&
        c->args.n ==
            3) { /* ("id", 줄, 종류) — 줄 0 = 글자 전체 (기준점) · 1 부터 = 그 줄만 가로 정렬 (종류의 left · center · right) */
        Obj *o = objOf(idArg(c, 0, env), c);
        int ln = (int)numArg(c->args.v[1], env);
        char *v = strArg(c->args.v[2], env);
        int nx, ny, ok = jb_parse_nudge(v, &nx, &ny);
        if (o->kind != OK_TEXT)
            RT(c, "'%s' 은(는) 글자 오브젝트가 아니라 기준점을 바꿀 수 없습니다 (setText 로 만든 오브젝트만)", o->id);
        if (!ok)
            RT(c->args.v[2],
               "기준점은 \"center\" · \"left\" · \"right\" · \"top\" · \"bottom\" 또는 \"top left\" 처럼 둘을 합친 것입니다 (받은 값: \"%s\")",
               v);
        free(v);
        if (ln < 0 || ln > 32) RT(c->args.v[1], "줄은 0 (글자 전체) 또는 1 ~ 32 입니다 (받은 값: %d)", ln);
        if (ln == 0) {
            if (nx || ny) {
                o->hasNud = 1;
                o->nud[0] = nx;
                o->nud[1] = ny;
            } else o->hasNud = 0;
        } else {
            for (int i = 0; i < ln - 1; i++)
                if (!o->lal[i]) o->lal[i] = 'c';
            o->lal[ln - 1] = nx < 0 ? 'l' : nx > 0 ? 'r' : 'c';
        }
        if (o->hasCol) physKick(o);
        redraw();
        return S_OK;
    }
    if (IS("setTextNudge") || IS("setObjNudge")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        char *v = strArg(c->args.v[1], env);
        int nx, ny, ok = jb_parse_nudge(v, &nx, &ny);
        if (IS("setTextNudge") && o->kind != OK_TEXT)
            RT(c, "'%s' 은(는) 글자 오브젝트가 아니라 기준점을 바꿀 수 없습니다 (dis.setText 로 만든 오브젝트만)",
               o->id);
        if (!ok)
            RT(c->args.v[1],
               "기준점은 \"center\" · \"left\" · \"right\" · \"top\" · \"bottom\" 또는 \"top left\" 처럼 둘을 합친 것입니다 (받은 값: \"%s\")",
               v);
        free(v);
        if (o->hasNud && o->nud[0] == nx && o->nud[1] == ny) return S_OK;
        if (nx || ny) {
            o->hasNud = 1;
            o->nud[0] = nx;
            o->nud[1] = ny;
        } else o->hasNud = 0;
        if (o->hasCol) physKick(o);
        redraw();
        return S_OK;
    }
    /* 회전축 — [x, y] = 오브젝트 가운데에서 잰 자리 (돌리기 전 · px) · [0, 0] = 가운데로 되돌림 · 지금 자리와 각도는
     * 그대로 */
    if (IS("setObjPivot")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        double v[2];
        mat12(c->args.v[1], env, v);
        if (o->kind == OK_M3D || o->kind == OK_F3D)
            RT(c,
               "'%s' 은(는) 3D 모델이라 setObjPivot 을 쓸 수 없습니다 (2D 오브젝트만 · 3D 는 KefRame 의 피벗이나 jook.setCenter)",
               o->id);
        if (!isfinite(v[0]) || !isfinite(v[1])) RT(c->args.v[1], "회전축 위치가 수가 아닙니다");
        o->hasPiv = v[0] != 0 || v[1] != 0;
        o->piv[0] = v[0];
        o->piv[1] = v[1];
        return S_OK;
    }
    if (IS("nudgeObj")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        double side[2];
        mat12(c->args.v[1], env, side);
        double gx = numArg(c->args.v[2], env), gy = numArg(c->args.v[3], env);
        if (!disOn) RT(c, "화면이 없습니다 — 먼저 dis.setDisplay(); 를 실행하세요");
        if (o->kind == OK_TEXT) fitText(o);
        double W, H;
        rd_size(&W, &H);
        double w = fabs(o->scale[0]), h = fabs(o->scale[1]);
        double ox = nudX(o), oy = nudY(o);
        double m[2] = {(side[0] != 0 ? -W / 2 + gx + w / 2 : W / 2 - gx - w / 2) - ox,
                       (side[1] != 0 ? H / 2 - gy - h / 2 : -H / 2 + gy + h / 2) - oy};
        setPos(o, m);
        return S_OK;
    }
    if (IS("setObjScale") || IS("setObjPos")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        double m[2];
        C.curObj = o;
        mat12(c->args.v[1], env, m);
        C.curObj = NULL;
        double ms = tweenMs(c, env);
        if (ms > 0) {
            if (IS("setObjPos")) return moveAnim(o, m, ms, 1, easeOf(c, env), env, c);
            return tween(o, 1, m, 2, ms, env, c);
        }
        if (IS("setObjPos")) setPos(o, m);
        else setScale(o, m);
        return S_OK;
    }
    if (IS("moveObj")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        double to[2];
        C.curObj = o;
        mat12(c->toExpr, env, to);
        C.curObj = NULL;
        double ms = c->forExpr ? numArg(c->forExpr, env) : 0;
        if (ms < 0) {
            char *s = fmt_any(v_num(ms));
            RT(c->forExpr, "이동 시간은 0 이상이어야 합니다 (받은 값: %s)", s);
        }
        if (ms == 0) {
            if (!pathBlocked(o, to)) setPos(o, to);
            return S_OK;
        }
        return moveAnim(o, to, ms, 0, easeOf(c, env), env, c);
    }
    if (IS("moveEase")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        double to[2];
        C.curObj = o;
        mat12(c->args.v[1], env, to);
        C.curObj = NULL;
        int ez = easeTypeArg(c, env);
        double ms = easeMs(c, env);
        if (ms == 0) {
            if (!pathBlocked(o, to)) setPos(o, to);
            return S_OK;
        }
        return moveAnim(o, to, ms, 0, ez, env, c);
    }
    if (IS("getVar")) {
        Obj *o = objOf(idArg(c, 0, env), c);
        char *nm = strArg(c->args.v[1], env);
        int key, idx[2];
        if (!jb_parse_objvar(nm, &key, idx))
            RT(c, "getVar 이름은 coord(position) · scale · color · text 중 하나입니다 — 받은 값: \"%s\"", nm);
        Value val;
        int ty;
        if (o->kind == OK_TEXT) fitText(o);
        if (idx[0]) {
            if (key == K_COLOR || key == K_TEXT || key == K_TRIGID)
                RT(c, "%s 에는 [행, 열] 성분이 없습니다", key == K_COLOR ? "color" : key == K_TEXT ? "text" : "trigid");
            if (key == K_ISTRIG) RT(c, "istrig 에는 [행, 열] 성분이 없습니다");
            double *m = propMat(o, key);
            if (idx[0] != 1) RT(c, "행렬의 행 번호 %d 이(가) 범위(1~1)를 벗어났습니다", idx[0]);
            if (idx[1] < 1 || idx[1] > 2) RT(c, "행렬의 열 번호 %d 이(가) 범위(1~2)를 벗어났습니다", idx[1]);
            val = v_num(m[idx[1] - 1]);
            ty = TY_FLOAT;
        } else if (key == K_COLOR) {
            val = v_str(o->color);
            ty = TY_STRING;
        } else if (key == K_ISTRIG) {
            val = v_num(trigOf(o, c)->isTrig);
            ty = TY_BIT;
        } else if (key == K_TRIGID) {
            val = v_str(trigOf(o, c)->trigId ? o->trigId : "");
            ty = TY_STRING;
        } else if (key == K_TEXT) {
            val = v_str(textOf(o, c));
            ty = TY_STRING;
        } else {
            val = matv(propMat(o, key));
            ty = TY_MATRIX;
        }
        Slot *sl = slot_of(c->asInfo, c->asName, env, c);
        if (ty == TY_MATRIX ? (sl->ty != TY_MATRIX || sl->v.k != V_MAT || sl->v.u.m->r != 1 || sl->v.u.m->c != 2)
                            : !jb_assignable(sl->ty, ty))
            RT(c, "%s 값을 변수 '%s' 에 넣을 수 없습니다", ty == TY_MATRIX ? "matrix[1, 2]" : ty_name(ty), c->asName);
        Value nv = co(val, sl->ty);
        v_free(&val);
        v_free(&sl->v);
        sl->v = nv;
        free(nm);
        return S_OK;
    }
    return S_OK;
}

#undef IS
