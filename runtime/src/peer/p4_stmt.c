/* p4_stmt.c — Zerver 명령과 값
 * peer.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

int peer_stmt(Node *c, Env *env, int *st) {
    const char *n = c->name;
    *st = S_OK;
    if (!strcmp(n, "connect")) {
        char *nm = evs(c->args.v[0], env), *url = evs(c->args.v[1], env);
        if (strncmp(url, "ws://", 5) && strncmp(url, "wss://", 6))
            RT(c->args.v[1], "connect 의 주소는 ws:// 나 wss:// 로 시작합니다 (받은 값: \"%s\")", url);
        Peer *P = peerNew(nm, 1);
        P->ws = jdh_ws_open(url);
        P->st = P->ws ? 0 : 2;
        P->url = jb_strdup(url);
        rt_sys("⇄ %s → %s", nm, url);
        free(nm);
        free(url);
        return 1;
    }
    if (!strcmp(
            n,
            "handle")) { /* zer.handle("이름", "키" · [키, …], 함수) — 키에 맞는 것을 받을 때마다 함수(m) · 함수가 글자를 돌려주면 그것으로 답함 */
        char *nm = evs(c->args.v[0], env);
        peerOf(nm, c);
        Value kv = ev(c->args.v[1], env), fv = ev(c->args.v[2], env);
        int nk = kv.k == V_LIST ? kv.u.l->n : 1;
        if (!nk)
            RT(c->args.v[1],
               "zer.handle 의 키가 비었습니다 (예: \"GET /api/score\" · \"chat\" · [\"open\", \"close\"])");
        HArg *h = jb_calloc(sizeof *h);
        h->nm = nm;
        h->nk = nk;
        h->keys = jb_alloc(sizeof(char *) * nk);
        h->fi = (int)fv.u.n;
        fn_retain(h->fi); /* 클로저면 붙잡아 둠 (라우트는 서버가 끝날 때까지) */
        h->c = c;
        h->self = C.selfNow;
        for (int q = 0; q < nk; q++) {
            Value x = kv.k == V_LIST ? kv.u.l->items[q] : kv;
            h->keys[q] = x.k == V_STR ? jb_strdup(x.u.s) : fmt_any(x);
        }
        v_free(&kv);
        Env *root = env;
        while (root->p) root = root->p;
        h->env = env_new(root);
        env_add_run(root, h->env);
        h->env->dc = jb_calloc(sizeof(Dc));
        rt_spawn_now(handleThread, h);
        return 1;
    }
    if (!strcmp(
            n,
            "reconnect")) { /* zer.reconnect("이름") — 같은 주소로 다시 (끊겼든 아니든 · 기다리지 않음 · 받지 않은 알림은 버림) */
        char *nm = evs(c->args.v[0], env);
        Peer *O = peerFind(nm);
        const char *u0 = O && O->kind == 1 ? O->url : !O ? lastGet(nm) : NULL;
        if (!u0)
            RT(c,
               "'%s' 은(는) zer.connect 로 연 연결이 아닙니다 — 처음에는 zer.connect(\"%s\", \"ws://…\") 로 접속하십시오",
               nm, nm);
        char *url = jb_strdup(u0);
        Peer *P = peerNew(nm, 1);
        P->ws = jdh_ws_open(url);
        P->st = P->ws ? 0 : 2;
        P->url = url;
        rt_sys("⇄ %s → %s (다시)", nm, url);
        free(nm);
        return 1;
    }
    if (!strcmp(n, "spawn")) { /* zer.spawn("이름", "명령", ["인자", …]) — 표준 입출력으로 (EXE 만) */
#ifdef JB_WASM /* HTML · APK: 웹 판과 같은 문구 */
        RT(c,
           "zer.spawn (프로그램 띄우기) 은 EXE 에서만 됩니다 — 웹에서는 zer.connect 로 따로 띄운 백엔드에 접속하십시오");
#endif
        char *nm = evs(c->args.v[0], env), *cmd = evs(c->args.v[1], env);
        Value a = ev(c->args.v[2], env);
        int na = a.k == V_LIST ? a.u.l->n : 1;
        char **av = jb_alloc(sizeof(char *) * (na + 2));
        av[0] = cmd;
        for (int i = 0; i < na; i++) {
            Value x = a.k == V_LIST ? a.u.l->items[i] : a;
            av[i + 1] = x.k == V_STR ? jb_strdup(x.u.s) : fmt_any(x);
        }
        av[na + 1] = NULL;
        Peer *P = peerNew(nm, 2);
        int ok = 0;
#ifdef _WIN32
        SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
        HANDLE inR, inW, outR, outW;
        if (CreatePipe(&inR, &inW, &sa, 0) && CreatePipe(&outR, &outW, &sa, 0)) {
            SetHandleInformation(inW, HANDLE_FLAG_INHERIT, 0);
            SetHandleInformation(outR, HANDLE_FLAG_INHERIT, 0);
            char *line = jb_strdup(""); /* 명령 줄: 인자마다 따옴표 (안의 " 는 \") */
            for (int i = 0; av[i]; i++) {
                char *q = jb_fmt("%s%s\"", line, i ? " " : "");
                free(line);
                line = q;
                for (const char *r = av[i]; *r; r++) {
                    q = jb_fmt("%s%s%c", line, *r == '"' ? "\\" : "", *r);
                    free(line);
                    line = q;
                }
                q = jb_fmt("%s\"", line);
                free(line);
                line = q;
            }
            int wl = MultiByteToWideChar(CP_UTF8, 0, line, -1, NULL, 0);
            wchar_t *wline = jb_alloc(sizeof(wchar_t) * wl);
            MultiByteToWideChar(CP_UTF8, 0, line, -1, wline, wl);
            STARTUPINFOW si;
            ZeroMemory(&si, sizeof si);
            si.cb = sizeof si;
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdInput = inR;
            si.hStdOutput = outW;
            si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
            PROCESS_INFORMATION pi;
            if (CreateProcessW(NULL, wline, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
                CloseHandle(pi.hThread);
                P->proc = pi.hProcess;
                P->in = inW;
                P->out = outR;
                ok = 1;
            }
            CloseHandle(inR);
            CloseHandle(outW);
            if (!ok) {
                CloseHandle(inW);
                CloseHandle(outR);
            }
            free(line);
            free(wline);
        }
#elif !defined(JB_WASM)
        int pin[2], pout[2];
        if (!pipe(pin) && !pipe(pout)) {
            pid_t pid = fork();
            if (pid == 0) {
                dup2(pin[0], 0);
                dup2(pout[1], 1);
                close(pin[1]);
                close(pout[0]);
                execvp(av[0], av);
                _exit(127);
            }
            if (pid > 0) {
                close(pin[0]);
                close(pout[1]);
                P->pid = pid;
                P->in = pin[1];
                P->out = pout[0];
                ok = 1;
                signal(SIGPIPE, SIG_IGN);
            }
        }
#endif
        if (!ok) {
            P->st = 2;
            RT(c, "프로그램을 띄우지 못했습니다: %s", cmd);
        }
        P->st = 1;
        pthread_t th;
        pthread_create(&th, NULL, readerThread, P);
        pthread_detach(th);
        rt_sys("⇄ %s → %s", nm, cmd);
        v_free(&a);
        free(nm);
        return 1;
    }
#ifdef JB_WASM
    if (!strcmp(n, "host") || !strcmp(n, "hostTls") || !strcmp(n, "start"))
        RT(c,
           "zer.host (서버 열기) 은 EXE 에서만 됩니다 — 서버 프로젝트는 server.bat (jdh run) 으로 띄우고, 여기서는 zer.connect 로 접속하십시오");
    if (!strcmp(n, "every") || !strcmp(n, "after") || !strcmp(n, "stopTimer") || !strcmp(n, "serve") ||
        !strcmp(n, "cors") || !strcmp(n, "setHeader"))
        RT(c, "zer.%s (서버) 은 EXE 에서만 됩니다 — 서버 프로젝트는 server.bat (jdh run) 으로 띄우십시오", n);
#endif
    if (!strcmp(n, "host") || !strcmp(n, "hostTls") ||
        !strcmp(
            n,
            "start")) { /* zer.host("이름", 포트) · zer.hostTls("이름", 포트, "인증서.pfx", "비밀번호") 또는 ("이름", 포트, "fullchain.pem", "privkey.pem") · zer.start("이름") = serverSettings.json 대로 — 모든 주소로 (같은 네트워크의 휴대폰 등도 · 방화벽이 물을 수 있음) */
        SrvSet S;
        srvSettings(&S, c);
        int st = !strcmp(n, "start"), tls = !strcmp(n, "hostTls") || (st && S.pfx);
        char *nm = evs(c->args.v[0], env);
        int port = st ? S.port : (int)evn(c->args.v[1], env);
        if (port < 1 || port > 65535) RT(st ? c : c->args.v[1], "포트는 1 ~ 65535 입니다 (받은 값: %d)", port);
        char *pfx = st    ? (S.pfx ? jb_strdup(S.pfx) : NULL)
                    : tls ? evs(c->args.v[2], env)
                          : NULL,
             *pw = st    ? jb_strdup(S.pw ? S.pw : "")
                   : tls ? evs(c->args.v[3], env)
                         : NULL;
        int fl = S.local ? 1 /* JDH_SRV_LOCAL */ : 0;
        Peer *P = peerNew(nm, 3);
        P->port = port;
        P->tls = tls;
        P->srv = tls ? jdh_srv_listen_tls(port, fl, pfx, pw) : jdh_srv_listen(port, fl);
        if (P->srv <= 0) {
            P->st = 2;
            if (tls) {
#if !defined(_WIN32) && !defined(JB_WASM)
                if (jb_tls_error()) RT(c, "보안 서버 (포트 %d) 를 열지 못했습니다 — %s", port, jb_tls_error());
#endif
#ifndef JB_WASM
                if (jdh_tls_why())
                    RT(c, "보안 서버 (포트 %d) 를 열지 못했습니다 — %s · 인증서 '%s'", port, jdh_tls_why(), pfx);
#endif
                RT(c,
                   "보안 서버 (포트 %d) 를 열지 못했습니다 — 인증서 '%s' 이(가) 없거나, 비밀번호 (.pfx) · 개인 키 파일 (PEM) 이 틀렸거나 짝이 맞지 않거나, 포트를 쓰는 중입니다",
                   port, pfx);
            }
            RT(c, "포트 %d 을(를) 열지 못했습니다 (다른 프로그램이 쓰는 중이거나 막힘)", port);
        }
        P->st = 1;
        char ip[64];
        lanAddr(ip, sizeof ip);
        const char *ws = tls ? "wss" : "ws", *ht = tls ? "https" : "http";
        if (S.found) { /* serverSettings.json 의 지키기 (zer.limit 로 나중에 바꿀 수 있음) */
            if (S.maxPacket || S.perSec) jdh_srv_limit(P->srv, S.maxPacket, S.perSec);
            P->maxClients = S.maxClients;
            P->maxPacket = S.maxPacket;
            P->perSec = S.perSec;
            printf("⇄ serverSettings.json — maxPacket %d · perSec %d · maxClients %d%s\n", S.maxPacket, S.perSec,
                   S.maxClients, S.local ? " · 이 PC 만 (127.0.0.1)" : "");
            fflush(stdout);
        }
#ifndef JB_WASM
        if (S.upnp) {
            if (S.local) {
                printf(
                    "⚠ PortBreaker — serverSettings.json 의 host 가 이 PC 만 (127.0.0.1) 이라 공유기 포트를 열지 않습니다\n");
                fflush(stdout);
            } else pbOpen(port);
        }
#endif
        free(S.pfx);
        free(S.pw);
        P->t0 = pmsNow();
        bansLoad();
        if (S.local) snprintf(ip, sizeof ip, "127.0.0.1");
        /* 주소는 늘 찍음 (server.bat 창에서 보고 게임의 zer.connect 에 씀) */
        printf(
            "⇄ %s서버 '%s' 열림 — 이 PC: %s://127.0.0.1:%d · 같은 네트워크 (휴대폰 등): %s://%s:%d · HTTP: %s://%s:%d/\n  게임에서: "
            "zer.connect(\"%s\", \"위 주소\");   %s\n",
            tls ? "보안 " : "", nm, ws, port, ws, ip, port, ht, ip, port, nm,
#ifdef _WIN32
            "(처음이면 Windows 방화벽이 물을 수 있음 — 허용)"
#else
            S.local ? "" : "(다른 PC 에서 안 되면 방화벽: jdh port firewall 포트)"
#endif
        );
        fflush(stdout);
        consoleStart();
        free(pfx);
        free(pw);
        free(nm);
        return 1;
    }
    if (!strcmp(
            n,
            "setId")) { /* zer.setId("srv", 연결번호, "id") — 그 연결에 이름을 붙임 (/list · /kick id · /banid) · 밴된 id 면 바로 끊음 */
        char *nm = evs(c->args.v[0], env);
        Peer *P = hostOf(nm, c);
        int w = (int)evn(c->args.v[1], env);
        char *id = evs(c->args.v[2], env);
        for (int i = 0; i < P->nconns; i++)
            if (P->conns[i] == w) {
                cidDrop(w);
                if (*id) {
                    NCIDS++;
                    CIDS = jb_realloc(CIDS, sizeof(struct CId) * NCIDS);
                    CIDS[NCIDS - 1].ws = w;
                    CIDS[NCIDS - 1].id = jb_strdup(id);
                }
                if (idBanned(id)) {
                    hostDrop(P, i, "id 밴");
                    P->blockedN++;
                }
                break;
            }
        free(id);
        free(nm);
        return 1;
    }
    if (!strcmp(n, "kick") || !strcmp(n, "banIp") || !strcmp(n, "banId") ||
        !strcmp(
            n,
            "unban")) { /* zer.kick("srv", 연결번호) · banIp("srv", "IP" 또는 연결번호) · banId("srv", "id" 또는 연결번호) · unban("srv", "IP 또는 id") */
        char *nm = evs(c->args.v[0], env);
        Peer *P = hostOf(nm, c);
        Value v = ev(c->args.v[1], env);
        char *who = v.k == V_STR ? jb_strdup(v.u.s) : jb_fmt("%d", (int)(v.k == V_NUM ? v.u.n : 0));
        v_free(&v);
        char *msg = banDo(P, n[0] == 'k' ? 'k' : n[0] == 'u' ? 'u' : n[4] == 'p' ? 'i' : 'd', who);
        free(who);
        free(nm);
        /* 강퇴 · 풀기: 없으면 조용히 */
        if (msg) {
            if (n[0] == 'k' || n[0] == 'u') free(msg);
            else {
                char *m2 = jb_strdup(msg + 4);
                free(msg);
                RT(c->args.v[1], "%s", m2);
            }
        }
        return 1;
    }
    if (!strcmp(
            n,
            "limit")) { /* zer.limit("이름", 최대 바이트, 초당 접속) — 디도스 막기 (jdh_srv_limit · 0 = 기본 / 제한 없음) */
        char *nm = evs(c->args.v[0], env);
        Peer *P = hostOf(nm, c);
        int mb = (int)evn(c->args.v[1], env), ps = (int)evn(c->args.v[2], env);
        if (mb < 0 || ps < 0) RT(c, "limit 의 값은 0 이상입니다 (0 = 기본 16MB · 제한 없음)");
        jdh_srv_limit(P->srv, mb, ps);
        P->maxPacket = mb;
        P->perSec = ps;
        free(nm);
        return 1;
    }
    if (!strcmp(n, "every") || !strcmp(n, "after") ||
        !strcmp(
            n,
            "stopTimer")) { /* zer.every("srv", "tick", 1000) · zer.after("srv", "save", 5000) · zer.stopTimer("srv", "tick") */
        char *nm = evs(c->args.v[0], env);
        Peer *P = hostOf(nm, c);
        char *tn = evs(c->args.v[1], env);
        /* 같은 이름은 바꿈 */
        for (int k = 0; k < P->ntm; k++)
            if (!strcmp(P->tm[k].name, tn)) {
                free(P->tm[k].name);
                P->tm[k--] = P->tm[--P->ntm];
            }
        if (strcmp(n, "stopTimer")) {
            double ms = evn(c->args.v[2], env);
            if (!(ms >= 10)) RT(c->args.v[2], "타이머 간격은 10ms 이상입니다 (받은 값: %g)", ms);
            if (P->ntm >= 256) RT(c, "타이머는 서버마다 256개까지입니다");
            P->tm = jb_realloc(P->tm, sizeof(*P->tm) * (P->ntm + 1));
            P->tm[P->ntm].name = tn;
            tn = NULL;
            P->tm[P->ntm].every = (long long)ms;
            P->tm[P->ntm].next = pmsNow() + (long long)ms;
            P->tm[P->ntm].repeat = !strcmp(n, "every");
            P->ntm++;
        }
        free(tn);
        free(nm);
        return 1;
    }
    if (!strcmp(
            n,
            "serve")) { /* zer.serve("이름", "/", "public") — 그 폴더의 파일을 그 경로로 (엔진이 바로 보냄 · 없는 파일은 JB 코드로) */
        char *nm = evs(c->args.v[0], env);
        Peer *SP = hostOf(nm, c);
        char *pre = evs(c->args.v[1], env), *dir = evs(c->args.v[2], env);
        if (pre[0] != '/') RT(c->args.v[1], "경로는 / 로 시작합니다 (예: \"/\" · \"/static\") — 받은 값: \"%s\"", pre);
        for (const char *q = pre; *q; q++)
            if ((unsigned char)*q <= 32 || *q == '?' || *q == '#' || *q == '%' || *q == '\\')
                RT(c->args.v[1], "경로에 빈칸 · ? · # · %% · \\ 는 쓸 수 없습니다 — 받은 값: \"%s\"", pre);
        {
            size_t L = strlen(pre);
            while (L > 1 && pre[L - 1] == '/') pre[--L] = 0;
        }
        for (char *q = dir; *q; q++)
            if (*q == '\\') *q = '/';
        char *d0 = dir;
        while (!strncmp(d0, "./", 2)) d0 += 2;
        {
            size_t L = strlen(d0);
            while (L && d0[L - 1] == '/') d0[--L] = 0;
        }
        if (!*d0 || d0[0] == '/' || strchr(d0, ':') || strstr(d0, ".."))
            RT(c->args.v[2], "폴더는 프로젝트 안의 경로입니다 (예: \"public\" · \"web/dist\") — 받은 값: \"%s\"", dir);
#ifndef JB_WASM
        char *disk = jb_fmt("%s/%s", projRoot(), d0), full[4096];
        struct stat sb;
        int onDisk = !stat(disk, &sb) && (sb.st_mode & S_IFMT) == S_IFDIR;
#ifdef _WIN32
        if (onDisk && !_fullpath(full, disk, sizeof full)) onDisk = 0;
#else
        if (onDisk && !realpath(disk, full)) onDisk = 0;
#endif
        int nf = 0;
        const char **rels = NULL;
        const unsigned char **bufs = NULL;
        size_t *lens = NULL, dl = strlen(d0);
        if (!onDisk)
            for (int i = 0; i < P.nfiles; i++) { /* EXE 에 든 파일: 그 폴더 아래 것 */
                const char *fp = P.files[i].path;
                if (strncmp(fp, d0, dl) || fp[dl] != '/') continue;
                size_t L = 0;
                const unsigned char *b = proj_bytes(fp, &L);
                if (!b) continue;
                rels = jb_realloc(rels, sizeof(char *) * (nf + 1));
                bufs = jb_realloc(bufs, sizeof(char *) * (nf + 1));
                lens = jb_realloc(lens, sizeof(size_t) * (nf + 1));
                rels[nf] = fp + dl + 1;
                bufs[nf] = b;
                lens[nf] = L;
                nf++;
            }
        if (!onDisk && !nf)
            RT(c->args.v[2], "폴더 '%s' 이(가) 없거나 비어 있습니다 (프로젝트 안의 폴더 · 예: public/index.html)", d0);
        jdh_srv_serve(SP->srv, pre, onDisk ? full : NULL, nf, rels, bufs, lens);
        if (onDisk) printf("⇄ '%s' 정적 파일: %s → %s/ (디스크 · 고치면 바로)\n", nm, pre, d0);
        else printf("⇄ '%s' 정적 파일: %s → %s/ (EXE 에 든 파일 %d 개)\n", nm, pre, d0, nf);
        fflush(stdout);
        free(rels);
        free(bufs);
        free(lens);
        free(disk);
#endif
        free(pre);
        free(dir);
        free(nm);
        return 1;
    }
    if (!strcmp(
            n,
            "cors")) { /* zer.cors("이름", "https://a.com https://b.com") — 그 주소의 웹 페이지만 읽게 (쿠키 허용) · "*" = 누구나 (기본) · "" = 끔 (같은 주소만) */
        char *nm = evs(c->args.v[0], env);
        Peer *P = hostOf(nm, c);
        char *o = evs(c->args.v[1], env);
        if (strcmp(o, "*"))
            for (char *p = o; *p;) { /* 주소마다: http(s)://호스트[:포트] (경로 · 끝의 / 없음) */
                while (*p == ' ' || *p == ',') p++;
                if (!*p) break;
                char *e = p;
                while (*e && *e != ' ' && *e != ',') e++;
                int okp = (!strncmp(p, "http://", 7) || !strncmp(p, "https://", 8));
                char *h = p + (p[4] == 's' ? 8 : 7);
                if (okp) {
                    okp = h < e;
                    for (char *q = h; q < e && okp; q++)
                        if (*q == '/' || *q == '*' || (unsigned char)*q < 33) okp = 0;
                }
                if (!okp)
                    RT(c->args.v[1],
                       "CORS 주소는 \"https://forum.example.com\" 꼴입니다 (경로 · 끝의 / 없이 · 여러 개는 빈칸으로 · 누구나 = \"*\" · 끔 = \"\") — 받은 값: \"%.*s\"",
                       (int)(e - p), p);
                p = e;
            }
        jdh_srv_cors(P->srv, o);
        free(o);
        free(nm);
        return 1;
    }
    if (!strcmp(
            n,
            "route")) { /* zer.route("이름", "GET /api/score") — 받을 HTTP 경로 (정하면 나머지는 404) · receive 의 이름 = 이 글자 */
        char *nm = evs(c->args.v[0], env);
        Peer *P = hostOf(nm, c);
        char *rt = evs(c->args.v[1], env);
        const char *sp = strchr(rt, ' '), *rp = rt[0] == '/' ? rt : sp ? sp + 1 : rt;
        if (rp[0] != '/')
            RT(c->args.v[1], "경로는 / 로 시작합니다 (예: \"GET /api/score\" · \"/api/*\") — 받은 값: \"%s\"", rt);
        P->routes = jb_realloc(P->routes, sizeof(char *) * (P->nroutes + 1));
        P->routes[P->nroutes++] = rt;
        free(nm);
        return 1;
    }
    if (!strcmp(n, "get") ||
        !strcmp(
            n,
            "request")) { /* 웹 API: zer.get("주소") as ("v") · zer.request(방법, 주소, 본문, 머리) as ("v") — 30초 · string = 본문 · int = 상태 · compound = [상태, 본문 (JSON 이면 값)] */
        rt_need_async(c);
        int g = !strcmp(n, "get");
        char *meth = g ? jb_strdup("GET") : evs(c->args.v[0], env), *url = evs(c->args.v[g ? 0 : 1], env), *body = NULL,
             *hd = NULL;
        int json = 0;
        if (strncmp(url, "http://", 7) && strncmp(url, "https://", 8))
            RT(c->args.v[g ? 0 : 1], "주소는 http:// 나 https:// 로 시작합니다 (받은 값: \"%s\")", url);
        if (!g) {
            Value b = ev(c->args.v[2], env);
            body = b.k == V_STR ? jb_strdup(b.u.s) : json_of(b);
            json = b.k != V_STR;
            v_free(&b);
            hd = evs(c->args.v[3], env);
            if (json && !strstr(hd, "ontent-")) {
                char *h2 = jb_fmt("%s%sContent-Type: application/json", hd, *hd ? "\n" : "");
                free(hd);
                hd = h2;
            }
        }
        int id = jdh_http_request(meth, url, hd && *hd ? hd : NULL, body, body ? (int)strlen(body) : 0);
        if (!id) RT(c, "요청을 시작하지 못했습니다 (동시에 64개까지): %s", url);
        double t0 = perf_now();
        int stt;
        while ((stt = jdh_http_status(id)) == -1) {
            if (perf_now() - t0 > 30000) {
                jdh_http_close(id);
                RT(c, "30초 안에 답이 오지 않았습니다: %s", url);
            }
            int r = sleepTick(env, c);
            if (r != S_OK) {
                jdh_http_close(id);
                *st = r;
                return 1;
            }
        }
        if (stt == 0) {
            jdh_http_close(id);
            RT(c, "접속하지 못했습니다: %s", url);
        }
        int bn = jdh_http_size(id);
        char *rb = malloc(bn + 1);
        int got = bn > 0 ? jdh_http_read(id, 0, rb, bn) : 0;
        rb[got > 0 ? got : 0] = 0;
        jdh_http_close(id);
        Value out;
        int ty = c->asInfo->ty;
        if (ty == TY_STRING) out = v_strown(rb), rb = NULL;
        else if (ty == TY_INT) out = v_num(stt);
        else {
            Value pv;
            out = v_list(1);
            list_push(out.u.l, v_num(stt));
            if (jparseP(rb, &pv) > 0) list_push(out.u.l, pv);
            else list_push(out.u.l, v_str(rb));
        }
        Slot *sl = slot_of(c->asInfo, c->asName, env, c);
        v_free(&sl->v);
        sl->v = out;
        free(rb);
        free(meth);
        free(url);
        free(body);
        free(hd);
        return 1;
    }
    if (!strcmp(
            n,
            "setHeader")) { /* zer.setHeader("이름", 요청번호, "머리 이름", "값") — 그 HTTP 요청의 답 (reply · respond) 에 붙일 머리 · 여러 번 = 여러 줄 (Set-Cookie 등) */
        char *nm = evs(c->args.v[0], env);
        Peer *P = hostOf(nm, c);
        int req = (int)evn(c->args.v[1], env);
        if (req < 1 || req > P->seq)
            RT(c->args.v[1],
               "요청 번호 %d 은(는) 받은 적이 없습니다 (zer.receive 로 받은 [종류, 연결, 이름, 값, 요청번호] 의 다섯째)",
               req);
        char *hn = evs(c->args.v[2], env), *hv = evs(c->args.v[3], env);
        if (!*hn) RT(c->args.v[2], "머리 이름이 비었습니다 (예: \"Set-Cookie\" · \"Location\" · \"Cache-Control\")");
        for (const char *q = hn; *q; q++)
            if (!strchr("!#$%&'*+-.^_`|~", *q) &&
                !((*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z')))
                RT(c->args.v[2],
                   "머리 이름 '%s' 에 쓸 수 없는 글자가 있습니다 (영문 · 숫자 · - 등 · 빈칸과 : 는 안 됨)", hn);
        if (ciEq(hn, "Content-Length") || ciEq(hn, "Connection") || ciEq(hn, "Transfer-Encoding"))
            RT(c->args.v[2], "'%s' 머리는 엔진이 정합니다 — 직접 넣을 수 없습니다", hn);
        for (const unsigned char *q = (const unsigned char *)hv; *q; q++)
            if ((*q < 32 && *q != '\t') || *q == 127)
                RT(c->args.v[3],
                   "머리 '%s' 의 값에 줄바꿈이나 제어 문자를 넣을 수 없습니다 (머리 끼워 넣기 공격을 막음)", hn);
        int found = 0;
        for (int k = 0; k < P->npend; k++)
            if (P->pend[k].req == req) {
                if (P->pend[k].ws >= 0)
                    RT(c->args.v[1],
                       "요청 번호 %d 은(는) WebSocket 의 ask 입니다 — setHeader 는 HTTP 요청 (m[1] == \"http\") 에만 씁니다",
                       req);
                char *o = P->pend[k].hdr;
                P->pend[k].hdr = jb_fmt("%s%s: %s\n", o ? o : "", hn, hv);
                free(o);
                if (strlen(P->pend[k].hdr) > 16384) RT(c, "한 답의 머리가 너무 깁니다 (16KB 까지)");
                found = 1;
                break;
            }
        (void)found; /* 이미 답했거나 끊긴 요청이면 아무것도 하지 않음 (reply 와 같게) */
        free(hn);
        free(hv);
        free(nm);
        return 1;
    }
    if (!strcmp(n, "reply") || !strcmp(n, "replyErr") ||
        !strcmp(
            n,
            "respond")) { /* zer.reply("이름", 요청번호, 값) · zer.replyErr("이름", 요청번호, "메시지") · zer.respond("이름", 요청번호, 상태, 값) (HTTP) */
        char *nm = evs(c->args.v[0], env);
        Peer *P = hostOf(nm, c);
        int req = (int)evn(c->args.v[1], env);
        if (req < 1 || req > P->seq)
            RT(c->args.v[1],
               "요청 번호 %d 은(는) 받은 적이 없습니다 (zer.receive 로 받은 [종류, 연결, 이름, 값, 요청번호] 의 다섯째)",
               req);
        int isResp = !strcmp(n, "respond"), status = isResp                ? (int)evn(c->args.v[2], env)
                                                     : !strcmp(n, "reply") ? 200
                                                                           : 500;
        if (isResp && (status < 100 || status > 599))
            RT(c->args.v[2], "HTTP 상태는 100 ~ 599 입니다 (받은 값: %d)", status);
        Value v = ev(c->args.v[isResp ? 3 : 2], env);
        peerReply(P, req, n, isResp, status, v);
        v_free(&v);
        free(nm);
        return 1;
    }
    if (!strcmp(n, "emitTo")) { /* zer.emitTo("이름", 연결번호, "알림", 값) — 한 클라이언트에만 (끊겼으면 무시) */
        char *nm = evs(c->args.v[0], env);
        Peer *P = hostOf(nm, c);
        int w = (int)evn(c->args.v[1], env);
        char *en = evs(c->args.v[2], env);
        Value v = ev(c->args.v[3], env);
        char *j = json_of(v), *ej = json_of(v_str(en));
        char *m = jb_fmt("{\"t\":\"ev\",\"name\":%s,\"v\":%s}", ej, j);
        for (int k = 0; k < P->nconns; k++)
            if (P->conns[k] == w) hostSend(P, w, m);
        free(m);
        free(j);
        free(ej);
        free(en);
        v_free(&v);
        free(nm);
        return 1;
    }
    if (!strcmp(n, "emit")) {
        char *nm = evs(c->args.v[0], env), *en = evs(c->args.v[1], env);
        Peer *P = peerOf(nm, c);
        peerPump(P);
        if (P->st != 1) RT(c, "백엔드 '%s' 에 아직 연결되지 않았습니다 (zer.peerOn 으로 확인)", nm);
        Value v = ev(c->args.v[2], env);
        char *j = json_of(v), *ej = json_of(v_str(en));
        char *m = jb_fmt("{\"t\":\"ev\",\"name\":%s,\"v\":%s}", ej, j);
        if (P->kind == 3)
            for (int k = 0; k < P->nconns; k++) hostSend(P, P->conns[k], m); /* 서버: 모든 클라이언트에 */
        else peerSend(P, m);
        free(m);
        free(j);
        free(ej);
        v_free(&v);
        free(nm);
        free(en);
        return 1;
    }
    if (!strcmp(n, "ask")) {
        rt_need_async(c);
        char *nm = evs(c->args.v[0], env), *fn = evs(c->args.v[1], env);
        Peer *P = peerOf(nm, c);
        if (P->kind == 3)
            RT(c,
               "'%s' 은(는) 이 프로그램이 연 서버라 ask 를 쓸 수 없습니다 — 클라이언트의 ask 는 zer.receive 로 받아 zer.reply 로 답합니다",
               nm);
        Value a = ev(c->args.v[2], env);
        char *aj = json_of(a), *fj = json_of(v_str(fn));
        double t0 = perf_now();
        for (peerPump(P); P->st == 0 && perf_now() - t0 < 10000; peerPump(P)) {
            int r = sleepTick(env, c);
            if (r != S_OK) {
                *st = r;
                return 1;
            }
        }
        if (P->st != 1) RT(c, "백엔드 '%s' 에 연결하지 못했습니다", nm);
        int id = ++P->seq;
        P->rets = jb_realloc(P->rets, sizeof(PRet) * (P->nrets + 1));
        memset(&P->rets[P->nrets], 0, sizeof(PRet));
        P->rets[P->nrets].id = id;
        int ri = P->nrets++;
        char *m = jb_fmt("{\"t\":\"call\",\"id\":%d,\"fn\":%s,\"args\":%s%s%s}", id, fj, a.k == V_LIST ? "" : "[", aj,
                         a.k == V_LIST ? "" : "]");
        peerSend(P, m);
        free(m);
        for (;;) {
            peerPump(P);
            if (P->rets[ri].done) break;
            if (P->st == 2) RT(c, "백엔드 '%s' 와의 연결이 끊어졌습니다", nm);
            if (perf_now() - t0 > 10000) RT(c, "백엔드 '%s' 이(가) 10초 안에 답하지 않았습니다 (%s)", nm, fn);
            int r = sleepTick(env, c);
            if (r != S_OK) {
                *st = r;
                return 1;
            }
        }
        PRet R = P->rets[ri];
        P->rets[ri] = P->rets[--P->nrets];
        if (R.isErr) RT(c, "백엔드 '%s': %s", nm, R.msg);
        Value got = peerVal(R.v, c->asInfo, c);
        Slot *sl = slot_of(c->asInfo, c->asName, env, c);
        v_free(&sl->v);
        sl->v = got;
        v_free(&a);
        free(aj);
        free(fj);
        free(nm);
        free(fn);
        return 1;
    }
    if (!strcmp(
            n,
            "receiveFor")) { /* zer.receiveFor("이름", "키") as ("m") — 키에 맞는 것만 (서버: 종류 · 이름 · HTTP 경로 / 클라이언트: 알림 이름) · 여러 파일이 나눠 받음 */
        rt_need_async(c);
        char *nm = evs(c->args.v[0], env);
        Peer *P = peerOf(nm, c);
        /* 키 하나 또는 [키, …] */
        Value kv = ev(c->args.v[1], env);
        int nk = kv.k == V_LIST ? kv.u.l->n : 1;
        char **keys = jb_alloc(sizeof(char *) * (nk ? nk : 1));
        for (int q = 0; q < nk; q++) {
            Value x = kv.k == V_LIST ? kv.u.l->items[q] : kv;
            keys[q] = x.k == V_STR ? jb_strdup(x.u.s) : fmt_any(x);
        }
        v_free(&kv);
        char *key = jb_strdup(nk ? keys[0] : "");
#define KEYS_FREE() \
    do { \
        for (int q = 0; q < nk; q++) free(keys[q]); \
        free(keys); \
    } while (0)
        for (;;) {
            peerPump(P);
            Value got;
            if (peerTake(P, keys, nk, &got, c, nm, 0)) {
                Slot *sl = slot_of(c->asInfo, c->asName, env, c);
                v_free(&sl->v);
                sl->v = got;
                free(nm);
                free(key);
                KEYS_FREE();
                return 1;
            }
            int r = sleepTick(env, c);
            if (r != S_OK) {
                *st = r;
                return 1;
            }
        }
    }
    if (!strcmp(n, "receive")) {
        rt_need_async(c);
        char *nm = evs(c->args.v[0], env);
        Peer *P = peerOf(nm, c);
        if (P->kind == 3) { /* 서버: [종류, 연결번호, 이름, 값, 요청번호] */
            for (;;) {
                hostPump(P);
                if (P->nhq) break;
                if (P->srv <= 0) RT(c, "서버 '%s' 이(가) 닫혔습니다", nm);
                int r = sleepTick(env, c);
                if (r != S_OK) {
                    *st = r;
                    return 1;
                }
            }
            Value l = hqTake(P, 0);
            Slot *sl = slot_of(c->asInfo, c->asName, env, c);
            v_free(&sl->v);
            sl->v = l;
            free(nm);
            return 1;
        }
        for (;;) {
            peerPump(P);
            if (P->nq) break;
            if (P->st == 2) RT(c, "백엔드 '%s' 와의 연결이 끊어졌습니다", nm);
            int r = sleepTick(env, c);
            if (r != S_OK) {
                *st = r;
                return 1;
            }
        }
        PEv e = P->q[0];
        memmove(P->q, P->q + 1, sizeof(PEv) * (P->nq - 1));
        P->nq--;
        Value l = v_list(1);
        list_push(l.u.l, v_str(e.name));
        list_push(l.u.l, e.v);
        free(e.name);
        Slot *sl = slot_of(c->asInfo, c->asName, env, c);
        v_free(&sl->v);
        sl->v = l;
        free(nm);
        return 1;
    }
    if (!strcmp(n, "disconnect")) {
        char *nm = evs(c->args.v[0], env);
        peerClose(nm);
        free(nm);
        return 1;
    }
    return 0;
}

/* 식: zer.peerOn("p") · zer.peerMsgs("p") · 서버 데이터 (dis 로 모니터를 그릴 때): zer.clients("srv") ·
 * zer.ping("srv"[, 연결번호]) · zer.stats("srv") · zer.conns("srv") */
static Value pair(const char *k, Value v) {
    Value e = v_list(1);
    list_push(e.u.l, v_str(k));
    list_push(e.u.l, v);
    return e;
}

static int avgPing(Peer *P) {
    long long s = 0;
    int n = 0;
    for (int k = 0; k < P->nconns; k++) {
        int r = jdh_ws_rtt(P->conns[k]);
        if (r >= 0) {
            s += r;
            n++;
        }
    }
    return n ? (int)(s / n) : -1;
}

Value peer_query(Node *e, Env *env) {
    if (!strcmp(e->name, "getHeader") ||
        !strcmp(e->name,
                "getCookie")) { /* zer.getHeader(m[4][3], "User-Agent") · zer.getCookie(m[4][3], "sid") — 없으면 "" */
        char *h = evs(e->args.v[0], env), *k = evs(e->args.v[1], env),
             *r = e->name[3] == 'H' ? headerOf(h, k) : cookieOf(h, k);
        Value v = v_str(r);
        free(r);
        free(h);
        free(k);
        return v;
    }
    char *nm = evs(e->args.v[0], env);
    Peer *P = peerFind(nm);
    free(nm);
    if (P) peerPump(P);
    const char *q = e->name;
    int srv = P && P->kind == 3 && P->srv > 0;
    if (!strcmp(q, "peerOn")) return v_num(P && P->st == 1 && (P->kind != 3 || P->srv > 0));
    if (!strcmp(q, "peerMsgs")) return v_num(P ? (P->kind == 3 ? P->nhq : P->nq) : 0);
    if (!strcmp(q, "clients")) return v_num(srv ? P->nconns : 0);
    if (!strcmp(q, "ping")) { /* ms · -1 = 아직 모름 (서버가 2초마다 핑) */
        /* 클라이언트: 서버까지 (처음 물을 때 재기 시작) */
        if (P && P->kind != 3) {
            if (!P->wantPing) {
                P->wantPing = 1;
                peerPump(P);
            }
            if (P->kind == 1) return v_num(jdh_ws_rtt(P->ws));
            pthread_mutex_lock(&P->mu);
            int r = P->rtt;
            pthread_mutex_unlock(&P->mu);
            return v_num(r);
        }
        if (!srv) return v_num(-1);
        if (e->args.n < 2) return v_num(avgPing(P));
        return v_num(jdh_ws_rtt((int)evn(e->args.v[1], env)));
    }
    if (!strcmp(q, "conns")) { /* [[연결번호, "보낸 곳", 핑, "id"], …] (id = zer.setId · 없으면 "") */
        Value out = v_list(1);
        out.u.l->comp = 1;
        if (srv)
            for (int k = 0; k < P->nconns; k++) {
                char addr[96] = "";
                jdh_req_info(P->conns[k], 3, addr, sizeof addr);
                Value r = v_list(1);
                r.u.l->comp = 1;
                list_push(r.u.l, v_num(P->conns[k]));
                list_push(r.u.l, v_str(addr));
                list_push(r.u.l, v_num(jdh_ws_rtt(P->conns[k])));
                {
                    const char *id = cidOf(P->conns[k]);
                    list_push(r.u.l, v_str(id ? id : ""));
                }
                list_push(out.u.l, r);
            }
        return out;
    }
    if (!strcmp(q, "bans")) { /* [["ip", "1.2.3.4"], ["id", "bob"], …] */
        Value out = v_list(1);
        out.u.l->comp = 1;
        bansLoad();
        for (int i = 0; i < NBIP; i++) list_push(out.u.l, pair("ip", v_str(BIP[i])));
        for (int i = 0; i < NBID; i++) list_push(out.u.l, pair("id", v_str(BID[i])));
        return out;
    }
    if (!strcmp(q, "idOf")) {
        const char *id = srv ? cidOf((int)evn(e->args.v[1], env)) : NULL;
        return v_str(id ? id : "");
    } /* zer.idOf("srv", 연결번호) — setId 로 붙인 이름 (없으면 "") */
    /* stats: [["이름", 값], …] — s["clients"] 처럼 꺼냄 */
    Value out = v_list(1);
    out.u.l->comp = 1;
    if (srv) {
        list_push(out.u.l, pair("port", v_num(P->port)));
        list_push(out.u.l, pair("tls", v_num(P->tls)));
        list_push(out.u.l, pair("tlsReloads", v_num(P->tls ? jdh_srv_tls_reloads(P->srv) : 0)));
        list_push(out.u.l, pair("clients", v_num(P->nconns)));
        list_push(out.u.l, pair("maxClients", v_num(P->maxClients)));
        list_push(out.u.l, pair("maxPacket", v_num(P->maxPacket > 0 ? P->maxPacket : 16777216)));
        list_push(out.u.l, pair("perSec", v_num(P->perSec)));
        list_push(out.u.l, pair("ping", v_num(avgPing(P))));
        list_push(out.u.l, pair("received", v_num((double)P->recvN)));
        list_push(out.u.l, pair("sent", v_num((double)P->sentN)));
        list_push(out.u.l, pair("http", v_num((double)P->httpN)));
        list_push(out.u.l, pair("static", v_num((double)jdh_srv_static_count(P->srv))));
        {
            int av, p95, sl;
            char sp[160];
            jdh_srv_timing(P->srv, &av, &p95, &sl, sp, sizeof sp);
            list_push(out.u.l, pair("avgMs", v_num(av)));
            list_push(out.u.l, pair("p95Ms", v_num(p95)));
            list_push(out.u.l, pair("slowMs", v_num(sl)));
            list_push(out.u.l, pair("slowPath", v_str(sp)));
        }
        list_push(out.u.l, pair("blocked", v_num((double)P->blockedN)));
        list_push(out.u.l, pair("queued", v_num(P->nhq)));
        list_push(out.u.l, pair("uptime", v_num((pmsNow() - P->t0) / 1000.0)));
    } else {
        list_push(out.u.l, pair("on", v_num(P && P->st == 1)));
        list_push(out.u.l, pair("queued", v_num(P ? P->nq : 0)));
    }
    return out;
}

/* Locmitt (locmitt.c) 가 같이 쓰는 것 — 메시지 읽기 · 이 PC 의 같은 네트워크 주소 · 단조 시계 */
char *peer_jfield(const char *s, const char *key) { return jfield(s, key); }

char *peer_jstr(const char *s, const char *key) { return jstr(s, key); }

int peer_jparse(const char *s, Value *v) { return jparseP(s, v); }

void peer_lan_addr(char *out, int n) { lanAddr(out, n); }

long long peer_ms(void) { return pmsNow(); }
