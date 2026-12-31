/* run/u07_start.c — 시작 · 사용자 정의 타입 기본값
 * run.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀) */
/* ---------- 시작 ---------- */
static void mainTask(void *ud) {
    (void)ud;
    rt_run_task_here(P.main);
}
#ifndef JB_WASM
int emu_repaint(void);

void jb_run(void) {
#ifndef JB_WASM
    rt_vcore_set(-2); /* 본 루프 (그리기 · 틱) = 엔진 — 코어 몫과 상관없이 늘 먼저 */
#endif
    rt_debug_start();
    /* 게임 시계 기준도 0 으로 (emu_init 의 빨리 감기 · 배속이 RT_T0 전에 기준을 잡아 시계가 음수로 굳던 것) */
    {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        RT_T0 = t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
        gBase = mBase = gFrozen = 0;
    }
    srand((unsigned)time(NULL));
    for (int i = 0; i < P.ntasks + P.nlibs; i++) {
        Module *m = i < P.ntasks ? P.tasks[i] : P.libs[i - P.ntasks];
        if (mod_uses_lib(m, "DisPlayer") || mod_uses_lib(m, "obJector")) {
            rd_prep();
            break;
        }
    }
    gil_lock();
    memset(&C, 0, sizeof C);
    PUB = env_new(NULL);
    for (int i = 0; i < P.npublics; i++)
        env_def(PUB, P.publics[i]->name, P.publics[i]->ty, P.publics[i]->hasDims ? P.publics[i]->dims : NULL,
                dflt(P.publics[i]->ty, P.publics[i]->dims));
    NLIB_ENVS = P.nlibs;
    LIB_ENVS = jb_calloc(sizeof(Env *) * (P.nlibs + 1));
    LIB_MODS = jb_calloc(sizeof(Module *) * (P.nlibs + 1));
    for (int i = 0; i < P.nlibs; i++) {
        Module *m = P.libs[i];
        LIB_MODS[i] = m;
        LIB_ENVS[i] = env_new(m->parentId ? lib_env(m->parentId) : NULL);
    }
    gfx_init();
    ext_init_all();
    for (int i = 0; i < P.nlibs; i++)
        for (int q = 0; q < P.libs[i]->ast.n; q++)
            if (P.libs[i]->ast.v[q]->k == N_VAR) exec(P.libs[i]->ast.v[q], LIB_ENVS[i]);
    rt_spawn(mainTask, NULL);
    /* 메인 스레드: 입력 · 내부 틱 (250 tps) · 화면 (60 fps) */
    double last = perf_now(), nextFrame = perf_now();
    int flr = getenv("JDH_FRAMELOG") && *getenv("JDH_FRAMELOG");
    double fq;
    /* JDH_FRAMELOG: 그리기 밖 시간 나눔 → RT_FLR */
    if (getenv("JDH_DRAWPRIO"))
        jb_thread_prio(
            /* 그리는 (주) 스레드를 높이는 것은 JDH_DRAWPRIO=1 일 때만 — 화면이 vsync 로 기다리지 않으면 (CI ·
             * 헤드리스 · 코어 2 개) 스크립트 · 물리 스레드를 굶겨 시간이 크게 튀고 물체가 땅을 뚫음 · 뒤 일 (지형
             * 굽기 · 일꾼) 을 낮추는 것은 그대로 */
            1);
    /* JDH_FRAME_STATS=1: 2 초마다 프레임 수 · 틱 · 그리기 (GIL 안) · 내보내기 평균 ms 를 stderr 로 (성능 재기용) */
    int fst = getenv("JDH_FRAME_STATS") != NULL;
    double fsT = perf_now(), fsTick = 0, fsPaint = 0, fsPres = 0;
    int fsN = 0;
    for (;;) {
        double now = perf_now();
        if (flr) fq = perf_now();
        rd_poll();
        if (flr) {
            RT_FLR[0] += perf_now() - fq;
            fq = perf_now();
        }
        gfx_tick_loop(now - last);
        last = now;
        if (flr) RT_FLR[1] += perf_now() - fq;
        if (fst) fsTick += perf_now() - now;
        rt_tick_signal();
        if (now >= nextFrame || emu_repaint()) {
            double p0 = fst ? perf_now() : 0;
            if (flr) fq = perf_now();
            ext_frame_all(now);
            /* 죽은 오브젝트를 놓음 (그리기 직전 · GIL 안) · jaw.collectGarbage 면 캐시까지 */
            if (RT_GC_REQ) {
                RT_GC_REQ = 0;
                gfx_gc();
            } else gfx_reap();
            int fast = RT_FAST; /* 빨리 감는 동안은 그리지 않음 (도착하면 그 다음 프레임부터) */
            if (flr) {
                RT_FLR[6] += perf_now() - fq;
                fq = perf_now();
            }
            if (rd_is_open() && !fast) rd_paint();
            if (flr) RT_FLR[7] += perf_now() - fq;
            /* vsync 켠 빠른 모니터면 그리는 간격을 모니터 주기보다 짧게 잡지 않음 — jaw.setFps(240) 의 4.2 ms 박자와
             * 165 Hz 의 6.1 ms 가 어긋나 가끔 화면 갱신을 놓치던 것 · JDH_NOVSYNCPACE=1 끔 */
            static int vpOff = -1;
            if (vpOff < 0) vpOff = getenv("JDH_NOVSYNCPACE") != NULL;
            extern double rd_refresh_ms(void);
            double rms = vpOff ? 0 : rd_refresh_ms(), per = 1000.0 / RT_FPS;
            if (rms > per) per = rms;
            nextFrame += per;
            if (nextFrame < now) nextFrame = now + per;
            double p1 = fst ? perf_now() : 0;
            gfx_frame_mark();
            gil_unlock();
            rt_frame_signal(); /* 내보내기 (vsync 기다림) 전에 깨움 — run 이 다음 프레임을 계산하는 동안 GPU 는 화면을 냄 */
            if (rd_is_open() && !fast) {
                double q0 = perf_now();
                rd_present();
                double q1 = perf_now();
                /* vsync 가 박자를 잡는 동안 (jaw.setFps ≥ 모니터 주사율) 은 자체 시계로 쉬지 않고 내보내기가 돌아오면
                 *   바로 다음 그림
                 *   — 자체 시계 (1000 / Hz) 와 실제 화면 갱신이 조금씩 어긋나 가끔 갱신을 놓치던 것 (159 ~ 163) · CPU
                 *     는 GPU 가 이 프레임을 그리는 동안 다음 프레임을 준비
                 *   내보내기가 실제로 기다리지 않으면 (드라이버가 vsync 를 끔 등 · 간격이 주기의 0.8 배 아래)
                 *     예전처럼 시계로 · JDH_NOVSYNCLEAD=1 = 끔 */
                static int vlOff = -1;
                static double lastP, emaP;
                if (vlOff < 0) vlOff = getenv("JDH_NOVSYNCLEAD") != NULL;
                if (lastP > 0) {
                    double dt = q1 - lastP;
                    if (dt > 0 && dt < 100) emaP = emaP > 0 ? emaP * 0.9 + dt * 0.1 : dt;
                }
                lastP = q1;
                int lead = !vlOff && rms > 0 && 1000.0 / RT_FPS <= rms * 1.02 && emaP > rms * 0.8;
                if (lead) nextFrame = q1;
                /* vsync 가 실제로 기다렸으면 방금이 화면 갱신 — 다음 그림을 바로 시작 (다음 갱신까지 한 주기를 다 씀
                 * · 다음 내보내기가 다시 갱신을 기다리므로 두 번 그리지 않음) */
                else if (rms > 0 && q1 - q0 > 1 && nextFrame > q1) nextFrame = q1;
            }
            if (fst) {
                fsPaint += p1 - p0;
                fsPres += perf_now() - p1;
                fsN++;
            }
            if (flr) fq = perf_now();
            /* 깨운 run 이 한 바퀴 돌 때까지 (최대 한 프레임) */
            rt_frame_settle(fast ? (RT_REC ? 40 : 1.5) : fmax(1, 1000.0 / RT_FPS));
            if (flr) {
                RT_FLR[2] += perf_now() - fq;
                fq = perf_now();
            }
            gil_lock();
            if (flr) RT_FLR[3] += perf_now() - fq;
        }
        if (fst && perf_now() - fsT >= 2000) {
            double el = perf_now() - fsT;
            int nn = fsN ? fsN : 1;
            static double cpu0;
            double cpu = 0;
#ifdef CLOCK_THREAD_CPUTIME_ID
            {
                struct timespec ct;
                clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ct);
                cpu = ct.tv_sec * 1000.0 + ct.tv_nsec / 1e6;
            }
#endif
            fprintf(stderr,
                    "[frame] %.1f fps · 틱 %.2f ms/s · 그리기 %.2f ms · 내보내기 %.2f ms · 주 스레드 CPU %.0f%%\n",
                    fsN * 1000.0 / el, fsTick * 1000.0 / el, fsPaint / nn, fsPres / nn,
                    cpu0 > 0 ? (cpu - cpu0) * 100 / el : 0);
            cpu0 = cpu;
            fsT = perf_now();
            fsTick = fsPaint = fsPres = 0;
            fsN = 0;
        }
        if (RT_REC && rec_step()) break; /* Recorder: 프레임 시각이면 그려서 영상에 · 중지 · 길이 끝 = 실행 끝 */
        int done = rt_alive() == 0;
        if (done && !rd_is_open()) break;
        gil_unlock();
        int fastNow = RT_FAST && !RT_PAUSE;
        if (fastNow) rt_fast_settle(); /* 빨리 감기: 실제로 기다리지 않음 — 깨운 run 들이 돈 뒤 바로 다음 걸음 */
        /* 다음 프레임 차례까지만 쉼 — 전에는 내보내기 (vsync) 바로 뒤에도 4 ms 를 쉬어 165 Hz (6 ms) 에서 그리기가 2
         * ms 만 넘어도 다음 화면 갱신을 놓침 (165 ↔ 82 널뛰기) */
        else {
            double
                pn = perf_now(),
                wait =
                    rd_fast_vsync()
                        ? fmin(4 - (pn - now), nextFrame - pn)
                        : 4 - (pn -
                               /* 진짜 빠른 모니터 (vsync · 90 Hz 이상) 면 다음 프레임 차례까지만 · 아니면 (헤드리스 ·
                                * vsync 끔 · 60 Hz) 예전처럼 4 ms — 주 스레드가 쉬지 않고 GIL 을 잡으면 스크립트 ·
                                * 물리 스레드가 굶어 물리가 튐 (Windows CI) */
                               now);
            if (wait > 0) {
                if (flr) fq = perf_now();
                psleep(wait);
                if (flr) {
                    double sl = perf_now() - fq;
                    RT_FLR[4] += sl;
                    if (sl - wait > RT_FLR[5]) RT_FLR[5] = sl - wait;
                }
            }
        }
        if (flr) fq = perf_now();
        gil_lock();
        if (flr) RT_FLR[3] += perf_now() - fq;
        /* 녹화: 프레임 시각에 정확히 멈춤 */
        if (fastNow) {
            double g = perf_now(), st = rt_fast_next(g);
            if (RT_REC) {
                double u = rec_until(g);
                if (u > 1e-6 && u < st) st = u;
            }
            rt_fast_step(st);
        }
    }
    rec_end();
    ext_stop_all();
    gfx_end();
    gil_unlock();
    fflush(stdout);
    au_quit();
    vid_quit();
    rd_quit();
}
#else
/* wasm 판: JS 가 jbw_start 뒤 jbw_step 을 되풀이 (그 사이 코루틴을 돌림) · 끝나면 jbw_end */
static double STEP_LAST, STEP_NEXT;

__attribute__((export_name("jbw_start"))) void jbw_start(void) {
    rt_debug_start();
    /* 게임 시계 기준도 0 으로 (emu_init 의 빨리 감기 · 배속이 RT_T0 전에 기준을 잡아 시계가 음수로 굳던 것) */
    {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        RT_T0 = t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
        gBase = mBase = gFrozen = 0;
    }
    srand((unsigned)time(NULL));
    memset(&C, 0, sizeof C);
    PUB = env_new(NULL);
    for (int i = 0; i < P.npublics; i++)
        env_def(PUB, P.publics[i]->name, P.publics[i]->ty, P.publics[i]->hasDims ? P.publics[i]->dims : NULL,
                dflt(P.publics[i]->ty, P.publics[i]->dims));
    NLIB_ENVS = P.nlibs;
    LIB_ENVS = jb_calloc(sizeof(Env *) * (P.nlibs + 1));
    LIB_MODS = jb_calloc(sizeof(Module *) * (P.nlibs + 1));
    for (int i = 0; i < P.nlibs; i++) {
        Module *m = P.libs[i];
        LIB_MODS[i] = m;
        LIB_ENVS[i] = env_new(m->parentId ? lib_env(m->parentId) : NULL);
    }
    gfx_init();
    ext_init_all();
    for (int i = 0; i < P.nlibs; i++)
        for (int q = 0; q < P.libs[i]->ast.n; q++)
            if (P.libs[i]->ast.v[q]->k == N_VAR) exec(P.libs[i]->ast.v[q], LIB_ENVS[i]);
    rt_spawn(mainTask, NULL);
    STEP_LAST = STEP_NEXT = perf_now();
}

/* 한 번: 입력 · 틱 · (때가 되면) 화면 — 돌려줌: 1 = 끝 (실행이 모두 끝났고 화면도 닫힘) */
__attribute__((export_name("jbw_step"))) int jbw_step(void) {
    double now = perf_now();
    rd_poll();
    gfx_tick_loop(now - STEP_LAST);
    STEP_LAST = now;
    rt_tick_signal();
    /* 브라우저는 화면 주사 (60 Hz) 마다 부름 — 정확히 16.67 ms 를 따지면 조금 일찍 온 차례를 건너뛰어 60 · 30 이 섞여
     * (평균 45) 끊겨 보임 → 5 ms 일찍 와도 그림 */
    if (now >= STEP_NEXT - fmin(5, 300.0 / RT_FPS)) {
        ext_frame_all(now);
        if (RT_GC_REQ) {
            RT_GC_REQ = 0;
            gfx_gc();
        } else gfx_reap();
        if (rd_is_open()) {
            rd_paint();
            rd_present();
        }
        STEP_NEXT += 1000.0 / RT_FPS;
        if (STEP_NEXT < now - 5) STEP_NEXT = now + 1000.0 / RT_FPS;
        gfx_frame_mark();
        rt_frame_signal();
    }
    return rt_alive() == 0 && !rd_is_open();
}

/* 코루틴 시작 함수: 함수 포인터로 부르지 않고 직접 (Asyncify 는 포인터 호출을 멈추지 않는 것으로 봄 — build.sh 의
 * asyncify-ignore-indirect) */
int gfx_co_entry(void (*fn)(void *), void *ud);

void rt_co_entry(void (*fn)(void *), void *ud) {
    if (fn == runThread) runThread(ud);
    else if (fn == extThread) extThread(ud);
    else if (fn == debugRun) debugRun(ud);
    else if (fn == debugThread) debugThread(ud);
    else if (fn == setupThread) setupThread(ud);
    else if (fn == mainTask) mainTask(ud);
    else if (fn == tryBody) tryBody(ud);
    else if (!gfx_co_entry(fn, ud)) {
        fprintf(stderr, "✖ 알 수 없는 실행 시작 함수 (wasm)\n");
        fn(ud);
    }
}

__attribute__((export_name("jbw_end"))) void jbw_end(void) {
    ext_stop_all();
    gfx_end();
    fflush(stdout);
    au_quit();
    vid_quit();
    rd_quit();
}
#endif

/* ---------- 사용자 정의 타입: 기본값 (처음 쓸 때 한 번 계산 · 다른 타입을 품으면 그것부터) ---------- */
static void recReady(int ty) {
    RecType *R = &JB_RECS[ty - TY_REC];
    if (R->state == 3) return;
    for (int q = 0; q < R->nf; q++) {
        RecField *f = &R->f[q];
        f->dv = f->def ? dcoD(chkd(ev(f->def, NULL), f->def), f->ty, f->dims) : dflt(f->ty, f->dims);
    }
    R->state = 3;
}

Value rec_new(int ty) {
    recReady(ty);
    RecType *R = &JB_RECS[ty - TY_REC];
    Value r = v_list(0);
    r.u.l->rec = ty;
    for (int q = 0; q < R->nf; q++) list_push(r.u.l, v_copy(R->f[q].dv));
    return r;
}

void rec_ready_all(void) {
    for (int i = 0; i < JB_NREC; i++) recReady(TY_REC + i);
}
