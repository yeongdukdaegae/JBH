/* v3_api.c — 동영상 명령의 창구
 * video.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 잠근 채 */
static void repos(Vid *v, double ms) {
    v->want = (v->want > v->decGen ? v->want : v->decGen) + 1;
    v->wantPos = ms;
    v->base = ms;
    v->t0 = perf_now();
    v->wait = 1;
}

Vid *vid_open(const char *path, double st, double en, char *err, size_t en_) {
    Vid *v = jb_calloc(sizeof(Vid));
    v->st = st < 0 ? 0 : st;
    v->en = en;
    v->vol = 1;
    v->play = v->shown = 1;
    v->m = SDL_CreateMutex();
    v->c = SDL_CreateCond();
    v->base = v->st;
    if (!VM) VM = SDL_CreateMutex();
    {
        char *lie = proj_lie(path);
        if (lie) {
            snprintf(v->err, sizeof v->err, "%s", lie);
            free(lie);
            goto bad;
        }
    }
    int r = aviOpen(v, path);
    if (r < 0) goto bad;
#ifdef JB_WASM
    if (!r) {
        size_t n;
        const unsigned char *b = proj_bytes(path, &n);
        const char *x = strrchr(path, '.');
        if (x && !strcasecmp(x, ".avi")) {
            snprintf(v->err, sizeof v->err, "HTML 에서는 MJPEG 으로 만든 .avi 만 풀 수 있습니다 (.mp4 를 권합니다)");
            goto bad;
        }
        v->kind = VK_WEB;
        v->web = jbwg_vid_new(b, (int)n, path);
        if (!v->web) {
            snprintf(v->err, sizeof v->err, "동영상은 브라우저에서만 볼 수 있습니다");
            goto bad;
        }
        return v;
    }
    v->cur = jb_alloc((size_t)v->w * v->h * 4);
    repos(v, v->st);
    v->decGen = v->want;
#else
    if (!r) {
        v->kind = VK_SYS;
        v->disk = diskOf(path);
        if (!v->disk) {
            snprintf(v->err, sizeof v->err, "파일을 읽을 수 없습니다");
            goto bad;
        }
        v->tv = SDL_CreateThread(vMain, "jb-video", v);
        if (!v->tv) goto bad;
        LK(v);
        for (int i = 0; !v->opened && i < 200; i++) SDL_CondWaitTimeout(v->c, v->m, 100);
        r = v->opened;
        if (r == 1) {
            for (int i = 0; i < VQ + 1; i++) v->fr[v->nfr++] = jb_alloc((size_t)v->w * v->h * 4);
            v->cur = jb_alloc((size_t)v->w * v->h * 4);
            repos(v, v->st);
            SDL_CondBroadcast(v->c);
        }
        UL(v);
        if (r != 1) {
            if (!r) snprintf(v->err, sizeof v->err, "동영상을 여는 데 너무 오래 걸립니다");
            goto bad;
        }
    } else {
        for (int i = 0; i < VQ + 1; i++) v->fr[v->nfr++] = jb_alloc((size_t)v->w * v->h * 4);
        v->cur = jb_alloc((size_t)v->w * v->h * 4);
        repos(v, v->st);
        v->tv = SDL_CreateThread(vMain, "jb-video", v);
    }
#endif
    if (v->hasA) {
        au_init();
        SDL_LockMutex(VM);
        v->next = VL;
        VL = v;
        SDL_UnlockMutex(VM);
    }
    return v;
bad:
    snprintf(err, en_, "%s", v->err);
    vid_close(v);
    return NULL;
}

void vid_close(Vid *v) {
    if (!v) return;
    if (VM) {
        SDL_LockMutex(VM);
        for (Vid **p = &VL; *p; p = &(*p)->next)
            if (*p == v) {
                *p = v->next;
                break;
            }
        SDL_UnlockMutex(VM);
    }
#ifdef JB_WASM
    if (v->web) jbwg_vid_del(v->web);
#else
    LK(v);
    v->quit = 1;
    SDL_CondBroadcast(v->c);
    UL(v);
    if (v->kind == VK_SYS) sysKill(v);
    if (v->tv) SDL_WaitThread(v->tv, NULL);
    if (v->ta) SDL_WaitThread(v->ta, NULL);
    SDL_DestroyMutex(v->m);
    SDL_DestroyCond(v->c);
#endif
    for (int i = 0; i < v->nfr; i++) free(v->fr[i]);
    for (int i = 0; i < v->qn; i++) free(v->q[i].px);
    free(v->cur);
    if (v->blk) {
        for (long i = 0; i < v->nblk; i++) free(v->blk[i]);
        free(v->blk);
    }
    free(v->fo);
    free(v->fs);
    free(v->disk);
    free(v);
}
#ifndef JB_WASM
void vid_quit(void) { tmpClean(); }
#else
void vid_quit(void) {}
#endif
/* 프레임마다 (메인): shown = 그 장면이 보임 (아니면 멈춰 둠) → 1 새 장면 · 2 방금 끝남 · −1 못 읽음 (HTML) */
int vid_tick(Vid *v, int shown) {
    int fl = 0;
#ifdef JB_WASM
    if (v->web) {
        jbwg_vid_get(v->web, WO);
        if (WO[0] < 0) {
            v->done = 1;
            return -1;
        }
        if (WO[0] < 1) return 0;
        if (!v->w) {
            v->w = (int)WO[1];
            v->h = (int)WO[2];
            v->len = WO[3];
            if (!range(v)) {
                v->st = 0;
                v->en = v->len;
            }
            v->base = v->st;
            jbwg_vid_set(v->web, 0, v->vol, v->st);
            fl = 1;
        }
        v->shown = shown;
        int go = v->play && shown && !v->done;
        double sk = -1;
        if (v->wait) {
            sk = v->base;
            v->wait = 0;
        } else if (go && fl == 0) v->base = WO[4];
        if (go && !fl && sk < 0 && (WO[5] || v->base >= v->en - 1)) {
            if (v->loop) sk = v->base = v->st;
            else {
                v->done = 1;
                v->base = v->en;
                go = 0;
                fl |= 2;
            }
        }
        jbwg_vid_set(v->web, go, v->vol, sk);
        return fl | 1;
    }
#endif
    LK(v);
    if (shown != v->shown) {
        hold(v);
        v->shown = shown;
    }
#ifndef JB_WASM
    if (RT_REC && shown && !v->done)
        for (int w = 0; w < 2000; w++) { /* 녹화: 이 시각의 장면이 풀릴 때까지 */
            int ok = v->eof && v->decGen >= v->want;
            for (int i = 0; i < v->qn; i++)
                if (v->q[i].gen == v->want && (v->wait || v->q[i].t > vclk(v))) ok = 1;
                else if (v->q[i].gen > v->want) ok = 1;
            if (!ok && v->qn == VQ) {
                int late = 0;
                for (int i = 0; i < v->qn; i++) late |= v->q[i].gen == v->want;
                if (!late) break;
                v->fr[v->nfr++] = v->cur;
                v->cur = v->q[0].px;
                memmove(v->q, v->q + 1, sizeof(VF) * (size_t)--v->qn);
                v->isNew = 1;
            }
            if (ok) break;
            SDL_CondBroadcast(v->c);
            SDL_CondWaitTimeout(v->c, v->m, 5);
        }
#endif
    double pos = vclk(v);
    if (pos >= v->en && !v->done && !v->wait) {
        if (v->loop) {
            double D = v->en - v->st;
            v->base = v->st + fmod(pos - v->st, D > 1 ? D : 1);
            v->t0 = perf_now();
            v->want++;
            v->wantPos = v->st;
            pos = v->base;
        } else {
            pos = v->en;
            v->base = v->en;
            v->done = 1;
            fl |= 2;
        }
    }
#ifdef JB_WASM
    if (v->wait) {
        v->wait = 0;
        v->t0 = perf_now();
    }
    long k = aviAt(v, pos >= v->en ? v->en - 500 / v->fps : pos);
    if (k != v->curF) {
        v->curF = k;
        if (aviJpg(v, k, v->cur)) fl |= 1;
    }
#else
    while (v->qn && (v->q[0].gen < v->want || (v->q[0].gen == v->want && (v->wait || v->q[0].t <= pos + 0.5)))) {
        VF f = v->q[0];
        memmove(v->q, v->q + 1, sizeof(VF) * (size_t)--v->qn);
        if (f.gen == v->want) {
            v->fr[v->nfr++] = v->cur;
            v->cur = f.px;
            v->isNew = 1;
            if (v->wait) {
                v->wait = 0;
                v->t0 = perf_now();
                break;
            }
        } else v->fr[v->nfr++] = f.px;
    }
    if (v->wait && v->eof && v->decGen >= v->want) {
        v->wait = 0;
        v->t0 = perf_now();
    }
    if (v->isNew) {
        v->isNew = 0;
        fl |= 1;
    }
    SDL_CondBroadcast(v->c);
#endif
    UL(v);
    return fl;
}

void vid_play(Vid *v, int on) {
    LK(v);
    hold(v);
    v->play = on;
    UL(v);
}

void vid_loop(Vid *v, int on) {
    LK(v);
    v->loop = on;
    if (on && v->done) {
        v->done = 0;
        repos(v, v->st);
    }
    SDL_CondBroadcast(v->c);
    UL(v);
}

void vid_vol(Vid *v, double g) {
    LK(v);
    v->vol = (float)g;
    UL(v);
}

void vid_seek(Vid *v, double ms) {
    LK(v);
    if (ms < v->st) ms = v->st;
    if (v->en > 0 && ms > v->en) ms = v->en;
    v->done = 0;
    repos(v, ms);
    v->curF = -1;
    SDL_CondBroadcast(v->c);
    UL(v);
}

void vid_info(Vid *v, double *pos, double *len, int *done, int *w, int *h) {
    LK(v);
    double p = vclk(v);
    if (pos) *pos = v->en > 0 && p > v->en ? v->en : p;
    if (len) *len = v->noLen ? 0 : v->len;
    if (done) *done = v->done;
    if (w) *w = v->w;
    if (h) *h = v->h;
    UL(v);
}

const unsigned char *vid_px(Vid *v) { return v->cur; }

int vid_web(Vid *v) { return v->web; }
