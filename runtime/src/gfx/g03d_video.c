/* 동영상 — can · dis.setVideoPlayer([x, y], "id", "동영상 이름", 시작 ms, 끝 ms, 볼륨) · [x, y] 뒤에 [w, h] · 맨 뒤에
 *   "hold" | "off" | "loop"
 *   videoOff · videoPause · videoSeek · videoVol · videoLoop · 값: can.video.id.time · length · done
 *   oje.setVideoPlayer([x, y, z], [w, h], …) = 3D 공간에 선 판 (양면 · 앞 +Z · 늘 제 색) — 면의 M3.vsrc 가 이
 *     동영상을 가리킴 (render faceTex)
 *   사각형 오브젝트 (o->vid) — 위치 · 크기 · 투명도 · 레이어는 다른 오브젝트처럼 · 푸는 것은 video.c · 그리기는
 *     render (r01 vidDraw) */
void rd_vid_gone(VidO *V);
static VidO **VIDS;
static int nVID, capVID;
static const char *VID_MODES[] = {"hold", "off", "loop"};

static void vidGone(Obj *o) { /* 오브젝트를 놓을 때 */
    VidO *V = o->vid;
    for (int i = 0; i < nVID; i++)
        if (VIDS[i] == V) {
            VIDS[i] = VIDS[--nVID];
            break;
        }
    rd_vid_gone(V);
    vid_close(V->v);
    free(V);
    o->vid = NULL;
}

static int vidAttach(Obj *o, const char *path, double st, double en, double vol, int mode, char *err, size_t n) {
    Vid *v = vid_open(path, st, en, err, n);
    if (!v) return 0;
    VidO *V = jb_calloc(sizeof(VidO));
    V->v = v;
    V->path = path;
    V->st = st;
    V->en = en;
    V->vol = vol;
    V->mode = mode;
    V->o = o;
    o->vid = V;
    vid_vol(v, vol / 255);
    vid_loop(v, mode == 2);
    if (nVID == capVID) {
        capVID = capVID ? capVID * 2 : 4;
        VIDS = jb_realloc(VIDS, sizeof(VidO *) * capVID);
    }
    VIDS[nVID++] = V;
    return 1;
}

static void vidDup(Obj *s, Obj *o) { /* cloneObj — 같은 동영상을 처음부터 따로 */
    VidO *A = s->vid;
    char err[200];
    if (!vidAttach(o, A->path, A->st, A->en, A->vol, A->mode, err, sizeof err)) return;
    o->vid->autoSz = A->autoSz;
    o->vid->worn = A->worn;
    if (A->pause) {
        o->vid->pause = 1;
        vid_play(o->vid->v, 0);
    }
}

static void vidSize(
    VidO *V) { /* 크기를 적지 않음: 원래 픽셀 크기 (HTML 은 읽힌 뒤 앎 · 그 앞에 setObjScale 하면 그대로) */
    int w, h;
    Obj *o = V->o;
    if (!V->autoSz) return;
    vid_info(V->v, NULL, NULL, NULL, &w, &h);
    if (!w) return;
    V->autoSz = 0;
    if (o->scale[0] == 0 && o->scale[1] == 0) {
        o->scale[0] = w;
        o->scale[1] = h;
        redraw();
    }
}

static void vidFaces(Obj *o) { /* 3D: 판 · 모델 = 모든 면 (제 동영상이 있는 면은 그대로) · 면 = 그 면만 */
    if (!o->m3) return;
    if (o->kind == OK_F3D) {
        Obj *m = o->vid ? NULL : obj_get(o->m3->owner);
        o->m3->vsrc = o->vid ? o->vid : m ? m->vid : NULL;
        o->m3->fluo = o->m3->vsrc && o->m3->vsrc->worn ? 1 : 0;
        return;
    }
    if (o->kind == OK_M3D)
        for (int k = 0; k < o->m3->nf; k++) {
            Obj *f = obj_get(o->m3->fids[k]);
            if (f && f->kind == OK_F3D) vidFaces(f);
        }
}

/* 같은 id 로 다시 만든 면 · 모델 */
static void vidMove(Obj *a, Obj *b) {
    b->vid = a->vid;
    a->vid = NULL;
    b->vid->o = b;
    if (b->kind == OK_F3D) vidFaces(b);
}

/* 입힌 동영상만 벗김 (오브젝트는 그대로) */
static void vidDrop(Obj *o) {
    if (!o->vid) return;
    vidGone(o);
    vidFaces(o);
    redraw();
}

static void vidEnd(Obj *o) {
    if (o->vid && o->vid->worn) vidDrop(o);
    else objRemove(o);
}

static int vidShown(Obj *o) {
    if (o->kind == OK_F3D && o->m3) {
        Obj *m = obj_get(o->m3->owner);
        if (!m || !gfx_shown(m)) return 0;
    }
    return gfx_shown(o);
}

static void vidStep(void) { /* 프레임마다 */
    for (int i = 0; i < nVID; i++) {
        VidO *V = VIDS[i];
        Obj *o = V->o;
        if (o->dead) {
            vid_tick(V->v, 0);
            VIDS[i--] = VIDS[--nVID];
            continue;
        }
        int f = vid_tick(V->v, vidShown(o));
        vidSize(V);
        if (f < 0) {
            fprintf(stderr, "⚠ 동영상 '%s' 을(를) 풀 수 없습니다 (%s)\n", o->id, V->path);
            VIDS[i--] = VIDS[--nVID];
            continue;
        }
        if (f & 1) V->isNew = V->isNew == 2 && vid_web(V->v) ? 2 : 1;
        if (f & 2 && V->mode == 1) {
            VIDS[i--] = VIDS[--nVID];
            vidEnd(o);
        }
    }
}

static VidO *vidArg(Node *c, Env *env) {
    Obj *o = objOf(idArg(c, 0, env), c);
    if (!o->vid)
        RT(c->args.v[0], "'%s' 은(는) 동영상이 아닙니다 (먼저 %s.setVideoPlayer(…, \"%s\", …);)", o->id,
           c->lib ? c->lib : "can", o->id);
    return o->vid;
}

static double vidVolArg(Node *a, Env *env) {
    double v = numArg(a, env);
    if (!(v >= 0 && v <= 255)) RT(a, "볼륨은 0 ~ 255 입니다 (받은 값: %g)", v);
    return v;
}

/* 명령 (can · dis · oje) — 우리 것이 아니면 -1 */
static int vidCall(Node *c, Env *env) {
    const char *n = c->name;
    if (IS("setVideoPlayer")) {
        needObj(c);
        int wear = c->oje &&
                   c->args.v[0]->ty ==
                       TY_STRING; /* oje.setVideoPlayer("면 id" 나 "모델 id", "동영상", …) = 입히기 · 제어도 그 id 로 */
        /* k = [w, h] 가 있음 */
        int k = wear ? -1 : c->args.n >= 7 && c->args.v[1]->ty == TY_MATRIX;
        Node **a = c->args.v + k;
        const char *id = idArg(c, 1 + k, env);
        Obj *wo = NULL;
        if (wear) {
            wo = objOf(id, c);
            if ((wo->kind != OK_F3D && wo->kind != OK_M3D) || !wo->m3 || (wo->vid && !wo->vid->worn))
                RT(a[1], "'%s' 은(는) 동영상을 입힐 수 있는 3D 오브젝트 · 면이 아닙니다", id);
            const Model3 *wm = wo->m3->model;
            int any = 0;
            for (int q = 0; wm && q < wm->np; q++)
                if ((wo->kind == OK_M3D || q == wo->m3->part) && wm->p[q].uv) any = 1;
            if (!any) RT(a[1], "'%s' 에는 텍스쳐 좌표 (UV) 가 없어 동영상을 입힐 수 없습니다", id);
        }
        if (!*id) RT(a[1], "동영상 오브젝트 id 가 비어 있습니다");
        double pos[3] = {0, 0, 0}, sc[2] = {0, 0};
        int d3 = 0;
        if (wear) {
        } else if (c->oje) {
            Value v = ev(c->args.v[0], env);
            if (v.k != V_MAT || v.u.m->r != 1 || (v.u.m->c != 2 && v.u.m->c != 3)) {
                char *t = kind_txt(v);
                RT(c->args.v[0], "위치는 [x, y, z] (3D 공간) 또는 [x, y] (화면 위) 입니다 (받은 값: %s)", t);
            }
            d3 = v.u.m->c == 3;
            for (int q = 0; q < v.u.m->c; q++) pos[q] = v.u.m->d[q];
            v_free(&v);
        } else mat12(c->args.v[0], env, pos);
        if (d3 && !k)
            RT(c, "3D 동영상 판은 크기가 필요합니다 — %s.setVideoPlayer([x, y, z], [가로, 세로], \"%s\", …);",
               c->lib ? c->lib : "oje", id);
        if (k > 0) {
            mat12(c->args.v[1], env, sc);
            if (!(sc[0] > 0) || !(sc[1] > 0)) RT(c->args.v[1], "동영상 크기 [가로, 세로] 는 0 보다 커야 합니다");
        }
        char *nm = strArg(a[2], env);
        const char *path = hm_get(&imgAlias, jb_in(nm));
        if (!path || !jb_is_vid(path))
            RT(a[2],
               "'%s' 은(는) 동영상 이름이 아닙니다 (mag.importFile(\"영상.mp4\") save as (\"%s\"); 로 먼저 이름을 붙이세요)",
               nm, nm);
        free(nm);
        double st = numArg(a[3], env), en = numArg(a[4], env), vol = vidVolArg(a[5], env);
        int mode = 0;
        if (st < 0) RT(a[3], "시작 시각 (ms) 은 0 이상입니다");
        if (en < 0) RT(a[4], "끝 시각 (ms) 은 0 (영상 끝까지) 이상입니다");
        if (en > 0 && en <= st) RT(a[4], "끝 시각 (%g ms) 은 시작 시각 (%g ms) 보다 뒤여야 합니다", en, st);
        if (c->args.n - k > 6) {
            char *m = strArg(a[6], env);
            mode = -1;
            for (int i = 0; i < 3; i++)
                if (!strcmp(m, VID_MODES[i])) mode = i;
            if (mode < 0)
                RT(a[6],
                   "끝났을 때는 \"hold\" (마지막 장면에서 멈춤) · \"off\" (사라짐) · \"loop\" (반복) 입니다 (받은 값: \"%s\")",
                   m);
            free(m);
        }
        if (wear) {
            char err[240];
            Obj tmp;
            memset(&tmp, 0, sizeof tmp);
            if (!vidAttach(&tmp, path, st, en, vol, mode, err, sizeof err))
                RT(c, "동영상 '%s' 을(를) 열 수 없습니다: %s", path, err);
            if (wo->vid) vidGone(wo);
            tmp.vid->worn = 1;
            vidMove(&tmp, wo);
            vidFaces(wo);
            redraw();
            return S_OK;
        }
        if (d3) { /* 3D 판 — 다시 만들면 돌림 · 몸은 그대로 (setPanel 과 같음) */
            char err[240];
            Obj tmp;
            memset(&tmp, 0, sizeof tmp);
            double size[3] = {sc[0], sc[1], 1};
            if (!vidAttach(&tmp, path, st, en, vol, mode, err, sizeof err))
                RT(c, "동영상 '%s' 을(를) 열 수 없습니다: %s", path, err);
            nVID--; /* 오브젝트가 다 만들어진 뒤에 목록에 */
            {
                Obj *old = obj_get(id);
                if (old && old->vid && old->vid->worn) vidGone(old);
            }
            Obj *o = modelPut(id, m3_panel(NULL, 0), pos, size, "#ffffff", c);
            o->vid = tmp.vid;
            o->vid->o = o;
            VIDS[nVID++] = o->vid;
            o->m3->fluo = 1;
            for (int q = 0; q < o->m3->nf; q++) {
                Obj *f = obj_get(o->m3->fids[q]);
                if (f) {
                    f->hasTex = 0;
                    strcpy(f->color, "#ffffff");
                }
            }
            vidFaces(o);
            redraw();
            return S_OK;
        }
        Obj *old = obj_get(id), *o = obj_new(id, OK_RECT);
        o->pos[0] = pos[0];
        o->pos[1] = pos[1];
        o->scale[0] = sc[0];
        o->scale[1] = sc[1];
        strcpy(o->color, "#ffffff");
        char err[240];
        if (!vidAttach(o, path, st, en, vol, mode, err, sizeof err))
            RT(c, "동영상 '%s' 을(를) 열 수 없습니다: %s", path, err);
        o->vid->autoSz = !k;
        vidSize(o->vid);
        /* 3D 장면에서는 화면 (UI) 층 */
        keepRel(old, o);
        o->hasTex = 0;
        camName(id, c);
        obj_set(o);
        if ((*skf(SCN) & 12) == 8) uiTree(o);
        redraw();
        if (!old) born(o, c);
        return S_OK;
    }
    if (IS("videoOff")) {
        VidO *V = vidArg(c, env);
        vidEnd(V->o);
        return S_OK;
    }
    if (IS("videoPause")) {
        VidO *V = vidArg(c, env);
        V->pause = numArg(c->args.v[1], env) != 0;
        vid_play(V->v, !V->pause);
        return S_OK;
    }
    if (IS("videoSeek")) {
        VidO *V = vidArg(c, env);
        double t = numArg(c->args.v[1], env);
        if (t < 0) RT(c->args.v[1], "옮길 시각 (ms) 은 0 이상입니다");
        vid_seek(V->v, t);
        return S_OK;
    }
    if (IS("videoVol")) {
        VidO *V = vidArg(c, env);
        V->vol = vidVolArg(c->args.v[1], env);
        vid_vol(V->v, V->vol / 255);
        return S_OK;
    }
    if (IS("videoLoop")) {
        VidO *V = vidArg(c, env);
        int on = numArg(c->args.v[1], env) != 0;
        if (on) V->mode = 2;
        else if (V->mode == 2) V->mode = 0;
        vid_loop(V->v, on);
        return S_OK;
    }
    return -1;
}

/* 값: can.video.id.time · length (ms) · done — 이미 사라진 동영상 ("off" · videoOff) 은 0 · 0 · 1 */
Value gfx_vid_query(Node *e, Env *env) {
    const char *id = idArg(e, 0, env);
    Obj *o = obj_get(id);
    int t = !strcmp(e->name, "video.time"), l = !strcmp(e->name, "video.length");
    /* 3D: 입힌 동영상이 끝나 벗겨진 면 · 모델도 */
    if (!o || (!o->vid && (o->kind == OK_F3D || o->kind == OK_M3D))) return v_num(t || l ? 0 : 1);
    if (!o->vid)
        RT(e, "'%s' 은(는) 동영상이 아닙니다 (먼저 %s.setVideoPlayer(…, \"%s\", …);)", id, e->lib ? e->lib : "can", id);
    double pos, len;
    int done;
    vid_info(o->vid->v, &pos, &len, &done, NULL, NULL);
    return v_num(t ? floor(pos + 0.5) : l ? floor(len + 0.5) : done);
}
