/* p2_host.c — 참가자 목록 · 차단 · 콘솔
 * peer.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static char **LASTN, **LASTU;
static int NLAST; /* 닫은 연결의 이름 → 주소 (zer.disconnect 뒤에도 zer.reconnect 가 됨) */

static void lastSet(const char *nm, const char *url) {
    for (int i = 0; i < NLAST; i++)
        if (!strcmp(LASTN[i], nm)) {
            free(LASTU[i]);
            LASTU[i] = jb_strdup(url);
            return;
        }
    LASTN = jb_realloc(LASTN, sizeof(char *) * (NLAST + 1));
    LASTU = jb_realloc(LASTU, sizeof(char *) * (NLAST + 1));
    LASTN[NLAST] = jb_strdup(nm);
    LASTU[NLAST++] = jb_strdup(url);
}

static const char *lastGet(const char *nm) {
    for (int i = 0; i < NLAST; i++)
        if (!strcmp(LASTN[i], nm)) return LASTU[i];
    return NULL;
}
#ifndef JB_WASM
static void pbClose(int port);
#endif
static void peerClose(const char *nm) {
    for (int i = 0; i < NPEERS; i++)
        if (!strcmp(PEERS[i]->name, nm)) {
            Peer *P = PEERS[i];
            P->st = 2;
            if (P->kind == 1) {
                jdh_ws_close(P->ws);
                if (P->url) lastSet(P->name, P->url);
            } else if (P->kind == 3) {
                for (int k = 0; k < P->nconns; k++) jdh_ws_close(P->conns[k]);
                P->nconns = 0;
                if (P->srv > 0) jdh_srv_close(P->srv);
                P->srv = 0;
#ifndef JB_WASM
                pbClose(P->port);
#endif
            } else {
#ifdef _WIN32
                CloseHandle(P->in);
                TerminateProcess(P->proc, 0);
                CloseHandle(P->proc);
#elif !defined(JB_WASM)
                close(P->in);
                kill(P->pid, SIGTERM);
                waitpid(P->pid, NULL, WNOHANG);
#endif
            }
            PEERS[i] = PEERS[--NPEERS]; /* 읽기 스레드가 아직 쓸 수 있어 Peer 자체는 놓아 둠 */
            return;
        }
}

void peer_close_all(void) {
    while (NPEERS) peerClose(PEERS[0]->name);
}

static Peer *peerNew(const char *nm, int kind) {
    peerClose(nm);
    Peer *P = jb_calloc(sizeof(Peer));
    P->name = jb_strdup(nm);
    P->kind = kind;
    P->rtt = -1;
    pthread_mutex_init(&P->mu, NULL);
    PEERS = jb_realloc(PEERS, sizeof(Peer *) * (NPEERS + 1));
    PEERS[NPEERS++] = P;
    return P;
}

static Peer *peerOf(const char *nm, Node *c) {
    Peer *P = peerFind(nm);
    if (!P) RT(c, "'%s' 연결이 없습니다 — 먼저 zer.connect(\"%s\", \"ws://…\") 로 접속하십시오", nm, nm);
    return P;
}

/* 받은 값 → 받는 변수의 형식 (에디터의 peerVal 과 같은 문구) */
static Value peerVal(Value v, Info *info, Node *c) {
    int ty = info->ty;
    /* */
    if (isRec(ty)) {
        Value r;
        if (rec_from(v, ty, &r)) {
            v_free(&v);
            return r;
        }
        char *j = json_of(v);
        RT(c, "답 %s 은(는) %s 이(가) 아니라 변수 '%s' 에 넣을 수 없습니다 (필드 이름과 형식이 맞아야 함)", j,
           ty_name(ty), c->asName);
    }
    if (ty == TY_COMPOUND) {
        if (v.k == V_LIST) {
            l_mut(&v);
            v.u.l->comp = 1;
            return v;
        }
        Value l = v_list(1);
        list_push(l.u.l, v);
        return l;
    }
    if (ty == TY_LIST) {
        if (v.k != V_LIST) {
            Value l = v_list(0);
            list_push(l.u.l, v);
            return l;
        }
        for (int i = 0; i < v.u.l->n; i++)
            if (v.u.l->items[i].k == V_LIST) {
                char *j = json_of(v);
                RT(c, "답 %s 은(는) 안에 목록이 있어 list 변수에 넣을 수 없습니다 — compound 를 쓰십시오", j);
            }
        l_mut(&v);
        v.u.l->comp = 0;
        return v;
    }
    if (ty == TY_STRING) {
        if (v.k != V_STR) {
            char *j = json_of(v);
            RT(c, "답 %s 은(는) 문자열이 아니라 string 변수 '%s' 에 넣을 수 없습니다", j, c->asName);
        }
        return v;
    }
    if (v.k != V_NUM) {
        char *j = json_of(v);
        RT(c, "답 %s 은(는) 숫자가 아니라 %s 변수 '%s' 에 넣을 수 없습니다", j, ty_name(ty), c->asName);
    }
    if (ty == TY_INT) return v_num((double)i32(v.u.n));
    if (ty == TY_BIT) return v_num(v.u.n != 0);
    return v;
}

static int sleepTick(Env *env, Node *c) {
    extern int rt_peer_sleep(double ms, Env *env, Node *c);
    return rt_peer_sleep(8, env, c);
}

/* ---- 서버 (zer.host) — 클라이언트는 zer.connect (웹 · HTML · APK · EXE) 나 sdk/bridge 의 같은 규약 ----
 *   받은 것 = [종류, 연결번호, 이름, 값, 요청번호] (compound): "open" (이름 = 보낸 곳) · "close" · "ev" (이름 = 알림)
 *     · "call" (이름 = 함수 · 값 = [인자] · 요청번호 → zer.reply) */
#define HQ_BYTES (64ll << 20)

static Value hqTake(Peer *P, int i) { /* 받은 줄에서 i 번째를 뺌 */
    Value l = P->hq[i];
    P->hqb -= P->hqn[i];
    memmove(P->hq + i, P->hq + i + 1, sizeof(Value) * (P->nhq - i - 1));
    memmove(P->hqn + i, P->hqn + i + 1, sizeof(int) * (P->nhq - i - 1));
    P->nhq--;
    return l;
}

static int HQSZ; /* 지금 넣는 것의 글자 수 (hostMsg · http 가 정함) */

static void hostPush(Peer *P, const char *kind, int ws, const char *name, Value v, int req) {
    /* 아무도 꺼내지 않는 것이 쌓이면 가장 오래된 것부터 버림 */
    while (P->nhq && (P->nhq >= 10000 || P->hqb + HQSZ > HQ_BYTES)) {
        Value o = hqTake(P, 0);
        v_free(&o);
    }
    Value l = v_list(1);
    list_push(l.u.l, v_str(kind));
    list_push(l.u.l, v_num(ws));
    list_push(l.u.l, v_str(name ? name : ""));
    list_push(l.u.l, v);
    list_push(l.u.l, v_num(req));
    P->hq = jb_realloc(P->hq, sizeof(Value) * (P->nhq + 1));
    P->hqn = jb_realloc(P->hqn, sizeof(int) * (P->nhq + 1));
    P->hqn[P->nhq] = HQSZ;
    P->hqb += HQSZ;
    P->hq[P->nhq++] = l;
}

static void hostSend(Peer *P, int ws, const char *m) {
    if (jdh_ws_send(ws, m, (int)strlen(m), 1)) P->sentN++;
}

static long long pmsNow(void) { /* 단조 시계 (ms) — 켜진 시간 · 핑 간격 */
#ifdef _WIN32
    return (long long)GetTickCount64();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

/* ---- 서버 콘솔 · 강퇴 · 밴 (EXE · server.bat 창에 명령을 쳐 넣음) ----
 *   콘솔 줄: /help · /list · /kick 번호|id · /banip IP|번호 · /banid id|번호 · /unban IP|id · /bans 는 엔진이 처리 ·
 *     그 밖의 줄은 zer.receive 에 ["console", 0, 줄, 0, 0]
 *   밴 목록 = <실행 폴더>/data/bans.json ({"ip": [...], "id": [...]} · 서버를 다시 켜도 그대로) · id =
 *     zer.setId("srv", 연결번호, "id") 로 서버 코드가 붙인 이름 */
static const char *projRoot(void) { return P.root ? P.root : "."; }

static char **BIP, **BID;
static int NBIP, NBID, BLOADED;

static struct CId {
    int ws;
    char *id;
} *CIDS;

static int NCIDS;
static pthread_mutex_t CMU = PTHREAD_MUTEX_INITIALIZER;
static char **CLINES;
static int NCLINES, CSTART;

static void ipOnly(const char *addr, char *ip, int n) {
    snprintf(ip, (size_t)n, "%s", addr);
    char *c = strrchr(ip, ':');
    if (c && strchr(ip, '.')) *c = 0;
}

static const char *cidOf(int ws) {
    for (int i = 0; i < NCIDS; i++)
        if (CIDS[i].ws == ws) return CIDS[i].id;
    return NULL;
}

static void cidDrop(int ws) {
    for (int i = 0; i < NCIDS; i++)
        if (CIDS[i].ws == ws) {
            free(CIDS[i].id);
            CIDS[i] = CIDS[--NCIDS];
            return;
        }
}

static int inList(char **L, int n, const char *x) {
    for (int i = 0; i < n; i++)
        if (!strcmp(L[i], x)) return i;
    return -1;
}

static void bansLoad(void) {
    if (BLOADED) return;
    BLOADED = 1;
    char *fp = jb_fmt("%s/data/bans.json", projRoot());
    FILE *f = fopen(fp, "rb");
    free(fp);
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > (8 << 20)) {
        fclose(f);
        return;
    }
    char *t = jb_alloc((size_t)n + 1);
    size_t got = fread(t, 1, (size_t)n, f);
    t[got] = 0;
    fclose(f);
    char *o = objPairs(t);
    Value v;
    free(t);
    if (!o || json_parse(o, &v) <= 0 || v.k != V_LIST) {
        free(o);
        printf("⚠ data/bans.json 을 읽지 못했습니다 — 밴 목록 없이 시작합니다\n");
        fflush(stdout);
        return;
    }
    free(o);
    for (int i = 0; i < v.u.l->n; i++) {
        Value *e = &v.u.l->items[i];
        if (e->k != V_LIST || e->u.l->n != 2 || e->u.l->items[0].k != V_STR || e->u.l->items[1].k != V_LIST) continue;
        int isIp = !strcmp(e->u.l->items[0].u.s, "ip");
        List *l = e->u.l->items[1].u.l;
        for (int k = 0; k < l->n; k++)
            if (l->items[k].k == V_STR) {
                if (isIp) {
                    BIP = jb_realloc(BIP, sizeof(char *) * (NBIP + 1));
                    BIP[NBIP++] = jb_strdup(l->items[k].u.s);
                } else {
                    BID = jb_realloc(BID, sizeof(char *) * (NBID + 1));
                    BID[NBID++] = jb_strdup(l->items[k].u.s);
                }
            }
    }
    v_free(&v);
}

static void bansSave(void) {
    char *d = jb_fmt("%s/data", projRoot());
#ifdef _WIN32
    CreateDirectoryA(d, NULL);
#elif !defined(JB_WASM)
    mkdir(d, 0755);
#endif
    free(d);
    char *t = jb_strdup("{\"ip\": [");
    for (int i = 0; i < NBIP; i++) {
        char *j = json_of(v_str(BIP[i])), *q = jb_fmt("%s%s%s", t, i ? ", " : "", j);
        free(j);
        free(t);
        t = q;
    }
    {
        char *q = jb_fmt("%s], \"id\": [", t);
        free(t);
        t = q;
    }
    for (int i = 0; i < NBID; i++) {
        char *j = json_of(v_str(BID[i])), *q = jb_fmt("%s%s%s", t, i ? ", " : "", j);
        free(j);
        free(t);
        t = q;
    }
    {
        char *q = jb_fmt("%s]}\n", t);
        free(t);
        t = q;
    }
    char *fp = jb_fmt("%s/data/bans.json", projRoot()), *tmp = jb_fmt("%s/data/bans.json.tmp", projRoot());
    FILE *f = fopen(tmp, "wb");
    int ok = f && fwrite(t, 1, strlen(t), f) == strlen(t);
    if (f) ok &= fclose(f) == 0;
    if (ok && rename(tmp, fp) != 0) {
        remove(fp);
        ok = rename(tmp, fp) == 0;
    }
    if (!ok) {
        remove(tmp);
        printf("⚠ data/bans.json 에 저장하지 못했습니다 (밴은 이번 실행 동안만)\n");
        fflush(stdout);
    }
    free(t);
    free(fp);
    free(tmp);
}

static int ipBanned(const char *addr) {
    char ip[96];
    ipOnly(addr, ip, sizeof ip);
    bansLoad();
    return inList(BIP, NBIP, ip) >= 0;
}

static int idBanned(const char *id) {
    bansLoad();
    return id && inList(BID, NBID, id) >= 0;
}

static void hostDrop(Peer *S, int i, const char *why) { /* 연결 i 를 끊음 (강퇴 · 밴) — 서버 코드는 "close" 를 받음 */
    int w = S->conns[i];
    char addr[96] = "";
    jdh_req_info(w, 3, addr, sizeof addr);
    const char *id = cidOf(w);
    printf("⛔ '%s' 연결 %d (%s%s%s) — %s\n", S->name, w, addr, id ? " · " : "", id ? id : "", why);
    fflush(stdout);
    jdh_ws_close(w);
    hostPush(S, "close", w, "", v_num(0), 0);
    cidDrop(w);
    for (int k = 0; k < S->npend; k++)
        if (S->pend[k].ws == w) {
            free(S->pend[k].id);
            S->pend[k--] = S->pend[--S->npend];
        }
    S->conns[i] = S->conns[--S->nconns];
}

static void banSweep(void) { /* 밴된 IP · id 의 연결을 모든 서버에서 끊음 */
    for (int q = 0; q < NPEERS; q++) {
        Peer *S = PEERS[q];
        if (S->kind != 3 || S->srv <= 0) continue;
        for (int i = 0; i < S->nconns; i++) {
            char addr[96] = "";
            jdh_req_info(S->conns[i], 3, addr, sizeof addr);
            if (ipBanned(addr)) {
                hostDrop(S, i--, "IP 밴");
                S->blockedN++;
            } else if (idBanned(cidOf(S->conns[i]))) {
                hostDrop(S, i--, "id 밴");
                S->blockedN++;
            }
        }
    }
}

static int connFind(Peer *S, const char *who, Peer **sp) { /* "번호" 나 id → 연결 (S 가 없으면 모든 서버) · 없으면 0 */
    char *e;
    long n = strtol(who, &e, 10);
    int isNum = *who && !*e;
    for (int q = 0; q < NPEERS; q++) {
        Peer *T = PEERS[q];
        if (T->kind != 3 || T->srv <= 0 || (S && T != S)) continue;
        for (int i = 0; i < T->nconns; i++) {
            const char *id = cidOf(T->conns[i]);
            if ((isNum && T->conns[i] == n) || (id && !strcmp(id, who))) {
                if (sp) *sp = T;
                return T->conns[i];
            }
        }
    }
    return 0;
}

/* 밴 · 풀기 · 강퇴 — what: 'i' IP · 'd' id · 'k' 강퇴 · 'u' 풀기 · 돌려줌: 알림 글 (콘솔 · 오류 문구에 씀) */
static char *banDo(Peer *S, int what, const char *who) {
    bansLoad();
    Peer *T = NULL;
    int w = *who ? connFind(S, who, &T) : 0;
    if (what == 'k') {
        if (!w) return jb_fmt("✖ 연결 '%s' 이(가) 없습니다 (/list 로 번호 · id 확인)", who);
        for (int i = 0; i < T->nconns; i++)
            if (T->conns[i] == w) hostDrop(T, i, "강퇴");
        return NULL;
    }
    if (what == 'u') {
        int a = inList(BIP, NBIP, who), b = inList(BID, NBID, who);
        if (a < 0 && b < 0) return jb_fmt("✖ '%s' 은(는) 밴 목록에 없습니다 (/bans)", who);
        if (a >= 0) {
            free(BIP[a]);
            BIP[a] = BIP[--NBIP];
        }
        if (b >= 0) {
            free(BID[b]);
            BID[b] = BID[--NBID];
        }
        bansSave();
        printf("✔ 밴 풀림: %s\n", who);
        fflush(stdout);
        return NULL;
    }
    char val[96];
    if (what == 'i') {
        if (w) {
            char addr[96] = "";
            jdh_req_info(w, 3, addr, sizeof addr);
            ipOnly(addr, val, sizeof val);
        } else snprintf(val, sizeof val, "%s", who);
        if (!val[0] || (!strchr(val, '.') && !strchr(val, ':')))
            return jb_fmt("✖ '%s' 은(는) IP 도 연결번호도 아닙니다 (예: /banip 192.168.0.12 · /banip 3)", who);
    } else {
        const char *id = w ? cidOf(w) : NULL;
        snprintf(val, sizeof val, "%s", id ? id : who);
        if (!val[0]) return jb_fmt("✖ id 가 비었습니다");
    }
    char ***L = what == 'i' ? &BIP : &BID;
    int *N = what == 'i' ? &NBIP : &NBID;
    if (inList(*L, *N, val) < 0) {
        *L = jb_realloc(*L, sizeof(char *) * (*N + 1));
        (*L)[(*N)++] = jb_strdup(val);
        bansSave();
    }
    printf("⛔ %s 밴: %s\n", what == 'i' ? "IP" : "id", val);
    fflush(stdout);
    banSweep();
    return NULL;
}
#ifndef JB_WASM
static void *consoleThread(void *a) { /* 표준 입력 한 줄씩 → CLINES (창이 없거나 NUL 이면 바로 끝남) */
    (void)a;
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    DWORD md;
    if (h && h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &md)) { /* 콘솔 창: 한글이 깨지지 않게 UTF-16 으로 읽음 */
        wchar_t wb[1024];
        char *acc = jb_strdup("");
        for (;;) {
            DWORD got = 0;
            if (!ReadConsoleW(h, wb, 1023, &got, NULL) || !got) break;
            wb[got] = 0;
            int n = WideCharToMultiByte(CP_UTF8, 0, wb, -1, NULL, 0, NULL, NULL);
            char *u = jb_alloc((size_t)n + 1);
            WideCharToMultiByte(CP_UTF8, 0, wb, -1, u, n, NULL, NULL);
            char *q = jb_fmt("%s%s", acc, u);
            free(acc);
            free(u);
            acc = q;
            for (char *nl; (nl = strchr(acc, '\n'));) {
                *nl = 0;
                size_t L = strlen(acc);
                if (L && acc[L - 1] == '\r') acc[L - 1] = 0;
                pthread_mutex_lock(&CMU);
                CLINES = jb_realloc(CLINES, sizeof(char *) * (NCLINES + 1));
                CLINES[NCLINES++] = jb_strdup(acc);
                pthread_mutex_unlock(&CMU);
                char *r = jb_strdup(nl + 1);
                free(acc);
                acc = r;
            }
        }
        free(acc);
        return NULL;
    }
#endif
    char buf[4096];
    while (fgets(buf, sizeof buf, stdin)) {
        size_t L = strlen(buf);
        while (L && (buf[L - 1] == '\n' || buf[L - 1] == '\r')) buf[--L] = 0;
        pthread_mutex_lock(&CMU);
        CLINES = jb_realloc(CLINES, sizeof(char *) * (NCLINES + 1));
        CLINES[NCLINES++] = jb_strdup(buf);
        pthread_mutex_unlock(&CMU);
    }
    return NULL;
}
#endif
static void consoleStart(void) {
#ifndef JB_WASM
    if (CSTART || RT_OPT.debug) return;
    CSTART = 1; /* --debug 는 표준 입력을 디버거가 씀 */
    pthread_t th;
    pthread_create(&th, NULL, consoleThread, NULL);
    pthread_detach(th);
    printf(
        "  콘솔 명령: /help · /list · /kick · /banip · /banid · /unban · /bans (그 밖의 줄은 zer.receive 에 [\"console\", 0, 줄, 0, 0])\n");
    fflush(stdout);
#endif
}

static void consoleCmd(const char *line) {
    char cmd[32] = "";
    const char *a = line + 1;
    int L = 0;
    while (*a && *a != ' ' && L < 31) cmd[L++] = *a++;
    cmd[L] = 0;
    while (*a == ' ') a++;
    char arg[256];
    snprintf(arg, sizeof arg, "%s", a);
    {
        size_t n = strlen(arg);
        while (n && arg[n - 1] == ' ') arg[--n] = 0;
    }
    char *msg = NULL;
    if (!strcmp(cmd, "help"))
        printf(
            "  /list = 접속 목록 · /kick 번호|id = 강퇴 · /banip IP|번호 = IP 밴 · /banid id|번호 = id 밴 · /unban IP|id = 밴 "
            "풀기 · /bans = 밴 목록\n  그 밖의 줄은 서버 코드가 zer.receive 로 받음 ([\"console\", 0, 줄, 0, 0])\n");
    else if (!strcmp(cmd, "list")) {
        int any = 0;
        for (int q = 0; q < NPEERS; q++) {
            Peer *S = PEERS[q];
            if (S->kind != 3 || S->srv <= 0) continue;
            printf("  서버 '%s' — 접속 %d\n", S->name, S->nconns);
            for (int i = 0; i < S->nconns; i++) {
                char addr[96] = "";
                jdh_req_info(S->conns[i], 3, addr, sizeof addr);
                const char *id = cidOf(S->conns[i]);
                printf("    %d  %s  %s  %dms\n", S->conns[i], addr, id ? id : "-", jdh_ws_rtt(S->conns[i]));
                any = 1;
            }
        }
        if (!any) printf("  접속한 클라이언트가 없습니다\n");
    } else if (!strcmp(cmd, "bans")) {
        bansLoad();
        printf("  IP 밴 %d · id 밴 %d\n", NBIP, NBID);
        for (int i = 0; i < NBIP; i++) printf("    ip  %s\n", BIP[i]);
        for (int i = 0; i < NBID; i++) printf("    id  %s\n", BID[i]);
    } else if (!arg[0]) printf("✖ /%s 다음에 대상을 씁니다 (/help)\n", cmd);
    else
        msg = banDo(NULL,
                    !strcmp(cmd, "kick")    ? 'k'
                    : !strcmp(cmd, "banip") ? 'i'
                    : !strcmp(cmd, "banid") ? 'd'
                                            : 'u',
                    arg);
    if (msg) {
        printf("%s\n", msg);
        free(msg);
    }
    fflush(stdout);
}

static int isBuiltinCmd(const char *line) {
    static const char *B[] = {"help", "list", "kick", "banip", "banid", "unban", "bans", NULL};
    if (line[0] != '/') return 0;
    for (int i = 0; B[i]; i++) {
        size_t n = strlen(B[i]);
        if (!strncmp(line + 1, B[i], n) && (line[1 + n] == 0 || line[1 + n] == ' ')) return 1;
    }
    return 0;
}

static void consolePump(void) { /* 콘솔 줄 → 내장 명령 또는 첫 서버의 받을 줄 */
    if (!NCLINES) return;
    pthread_mutex_lock(&CMU);
    char **ls = CLINES;
    int n = NCLINES;
    CLINES = NULL;
    NCLINES = 0;
    pthread_mutex_unlock(&CMU);
    for (int i = 0; i < n; i++) {
        if (isBuiltinCmd(ls[i])) consoleCmd(ls[i]);
        else if (ls[i][0]) {
            for (int q = 0; q < NPEERS; q++)
                if (PEERS[q]->kind == 3 && PEERS[q]->srv > 0) {
                    hostPush(PEERS[q], "console", 0, ls[i], v_num(0), 0);
                    break;
                }
        }
        free(ls[i]);
    }
    free(ls);
}

static void hostMsg(Peer *P, int ws, const char *line) {
    P->recvN++;
    char *t = jstr(line, "t");
    if (!t) return;
    if (!strcmp(t, "call")) {
        char *id = jfield(line, "id"), *fn = jstr(line, "fn"), *as = jfield(line, "args");
        Value a = v_list(1);
        int ok = 1;
        if (as) {
            Value x;
            if (jparseP(as, &x) <= 0) ok = 0;
            else if (x.k == V_LIST) {
                v_free(&a);
                a = x;
                a.u.l->comp = 1;
            } else list_push(a.u.l, x);
        }
        if (!ok || !fn) {
            char *m = jb_fmt(
                "{\"t\":\"err\",\"id\":%s,\"msg\":\"인자에 { } (객체) 가 있습니다 — [ ] · 숫자 · 문자열 · true/false · null 만 씁니다\"}",
                id ? id : "0");
            hostSend(P, ws, m);
            free(m);
            v_free(&a);
            free(id);
            free(fn);
            free(as);
            free(t);
            return;
        }
        int mine = 0, old = -1;
        for (int k = 0; k < P->npend; k++)
            if (P->pend[k].ws == ws) {
                mine++;
                if (old < 0 || P->pend[k].req < P->pend[old].req) old = k;
            }
        /* 한 연결이 답 없는 물음을 끝없이 쌓지 못하게 */
        if (mine >= 1000) {
            free(P->pend[old].id);
            free(P->pend[old].hdr);
            P->pend[old] = P->pend[--P->npend];
        }
        int req = ++P->seq;
        P->pend = jb_realloc(P->pend, sizeof(struct HPend) * (P->npend + 1));
        P->pend[P->npend].req = req;
        P->pend[P->npend].ws = ws;
        P->pend[P->npend].id = id ? id : jb_strdup("0");
        P->pend[P->npend].hdr = NULL;
        P->npend++;
        hostPush(P, "call", ws, fn, a, req);
        free(fn);
        free(as);
    } else if (!strcmp(
                   t, "ping")) { /* 클라이언트의 zer.ping — 받은 시각 (숫자) 을 그대로 돌려줌 · 받은 수에는 넣지 않음 */
        char *vs = jfield(line, "v");
        char *m = jb_fmt("{\"t\":\"pong\",\"v\":%lld}", vs ? atoll(vs) : 0LL);
        jdh_ws_send(ws, m, (int)strlen(m), 1);
        free(m);
        free(vs);
        P->recvN--;
    } else if (!strcmp(t, "ev")) {
        char *nm = jstr(line, "name"), *vs = jfield(line, "v");
        Value v = v_num(0);
        if (nm && (!vs || jparseP(vs, &v) > 0)) hostPush(P, "ev", ws, nm, v, 0);
        free(nm);
        free(vs);
    }
    free(t);
}

static void hostPump(Peer *P) {
    if (P->srv <= 0) return;
    consolePump();
    /* 2초마다 핑 (zer.ping) */
    {
        long long now = pmsNow();
        if (now - P->lastPing >= 2000) {
            P->lastPing = now;
            for (int k = 0; k < P->nconns; k++) jdh_ws_ping(P->conns[k]);
        }
    }
    {
        long long now =
            pmsNow(); /* 타이머: 때가 되면 받을 줄에 ["timer", 0, 이름, 0, 0] (늦어도 한 번만 · 몰아서 여러 번 넣지 않음) */
        for (int k = 0; k < P->ntm; k++)
            if (now >= P->tm[k].next) {
                hostPush(P, "timer", 0, P->tm[k].name, v_num(0), 0);
                if (P->tm[k].repeat) {
                    P->tm[k].next += P->tm[k].every;
                    if (P->tm[k].next <= now) P->tm[k].next = now + P->tm[k].every;
                } else {
                    free(P->tm[k].name);
                    P->tm[k--] = P->tm[--P->ntm];
                }
            }
    }
    for (int r;
         (r = jdh_srv_next(
              P->srv));) { /* HTTP: ["http", 0, 경로, [방법, 본문, 머리], 요청번호] → zer.reply · respond · replyErr */
        char meth[24] = "", path[4096] = "";
        jdh_req_info(r, 0, meth, sizeof meth);
        jdh_req_info(r, 1, path, sizeof path);
        /* IP 밴 */
        {
            char ra[96] = "";
            jdh_req_info(r, 3, ra, sizeof ra);
            if (ipBanned(ra)) {
                const char *b = "banned";
                jdh_req_respond(r, 403, "Content-Type: text/plain; charset=utf-8", b, (int)strlen(b));
                P->blockedN++;
                continue;
            }
        }
        /* OPTIONS (미리 묻기) 는 엔진 (net.c) 이 CORS 정책대로 바로 답함 */
        int hn = jdh_req_info(r, 2, NULL, 0);
        char *hd = malloc(hn > 0 ? hn + 1 : 1);
        hd[0] = 0;
        if (hn > 0) jdh_req_info(r, 2, hd, hn + 1);
        int bn = jdh_req_size(r);
        char *bd = malloc(bn + 1);
        int got = bn > 0 ? jdh_req_read(r, 0, bd, bn) : 0;
        bd[got > 0 ? got : 0] = 0;
        const char *rk =
            NULL; /* zer.route: "GET /api/x" · "/api/x" · "/api/*" (끝의 * = 그 아래 모두) — 맞는 것이 없으면 404 */
        if (P->nroutes) {
            size_t pl = strcspn(path, "?");
            for (int q = 0; q < P->nroutes && !rk; q++) {
                const char *R = P->routes[q], *sp = strchr(R, ' '), *rp = R;
                if (sp && R[0] != '/') {
                    if ((size_t)(sp - R) != strlen(meth) || strncmp(R, meth, sp - R)) continue;
                    rp = sp + 1;
                }
                size_t rl = strlen(rp);
                if (rl && rp[rl - 1] == '*' ? (pl >= rl - 1 && !strncmp(path, rp, rl - 1))
                                            : (pl == rl && !strncmp(path, rp, rl)))
                    rk = R;
            }
            if (!rk) {
                const char *nf = "not found";
                jdh_req_respond(r, 404, "Content-Type: text/plain; charset=utf-8", nf, (int)strlen(nf));
                free(hd);
                free(bd);
                continue;
            }
        }
        Value info = v_list(1);
        list_push(info.u.l, v_str(meth));
        list_push(info.u.l, v_str(bd));
        list_push(info.u.l, v_str(hd));
        list_push(info.u.l, v_str(path));
        free(hd);
        free(bd);
        int req = ++P->seq;
        P->pend = jb_realloc(P->pend, sizeof(struct HPend) * (P->npend + 1));
        P->pend[P->npend].req = req;
        P->pend[P->npend].ws = -r;
        P->pend[P->npend].id = NULL;
        P->pend[P->npend].hdr = NULL;
        P->npend++;
        P->httpN++;
        HQSZ = hn + bn;
        hostPush(P, "http", 0, rk ? rk : path, info, req);
        HQSZ = 0;
    }
    for (int w; (w = jdh_srv_ws(P->srv));) {
        char addr[96] = "";
        jdh_req_info(w, 3, addr, sizeof addr);
        if (P->maxClients > 0 && P->nconns >= P->maxClients) {
            jdh_ws_close(w);
            P->blockedN++;
            continue;
        }
        /* serverSettings.json 의 maxClients — 넘으면 받자마자 닫음 */
        if (ipBanned(addr)) {
            jdh_ws_close(w);
            P->blockedN++;
            printf("⛔ '%s' — 밴된 IP %s 의 접속을 막았습니다\n", P->name, addr);
            fflush(stdout);
            continue;
        }
        P->conns = jb_realloc(P->conns, sizeof(int) * (P->nconns + 1));
        P->conns[P->nconns++] = w;
        jdh_ws_ping(w); /* 접속하자마자 한 번 (zer.ping 이 빨리 값을 가짐) */
        hostPush(P, "open", w, addr, v_num(0), 0);
    }
    for (int i = 0; i < P->nconns; i++) {
        int w = P->conns[i];
        for (int n; (n = jdh_ws_peek(w)) >= 0;) {
            char *b = malloc(n + 1);
            jdh_ws_recv(w, b, n);
            b[n] = 0;
            HQSZ = n;
            hostMsg(P, w, b);
            HQSZ = 0;
            free(b);
        }
        if (jdh_ws_state(w) != 1) {
            jdh_ws_close(w);
            hostPush(P, "close", w, "", v_num(0), 0);
            cidDrop(w);
            for (int k = 0; k < P->npend; k++)
                if (P->pend[k].ws == w) {
                    free(P->pend[k].id);
                    P->pend[k--] = P->pend[--P->npend];
                }
            P->conns[i--] = P->conns[--P->nconns];
        }
    }
}
