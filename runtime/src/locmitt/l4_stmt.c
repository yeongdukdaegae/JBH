/* l4_stmt.c — Locmitt 명령과 값
 * locmitt.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

int lm_stmt(Node *c, Env *env, int *st) {
    const char *n = c->name;
    *st = S_OK;
    /* 값은 잠그기 전에 셈 (셈 오류가 잠근 채로 나가지 않게) */
    int isSendTo = !strcmp(n, "sendTo");
    double d0 = (!strcmp(n, "host") || !strcmp(n, "kick") || isSendTo) ? evn(c->args.v[0], env) : 0;
    char *s0 = (!strcmp(n, "join") || !strcmp(n, "answer") || !strcmp(n, "accept")) ? evs(c->args.v[0], env) : NULL;
    char *jv = NULL;
    if (!strcmp(n, "send") || isSendTo) {
        Value v = ev(c->args.v[isSendTo ? 1 : 0], env);
        jv = json_of(v);
        v_free(&v);
    }
    pthread_mutex_lock(&LMU);
    pumpL();
    if (!strcmp(n, "host")) { /* lm.host(최대 인원); — 일련번호 방 (EXE · APK) */
        if (ROLE) LRT(c, "이미 방에 있습니다 — 먼저 lm.leave(); 로 나가십시오");
        int mx = (int)d0;
        if (mx < 2 || mx > LM_MAXP)
            LRT(c->args.v[0], "최대 인원은 2 ~ %d 명입니다 (방장 포함 · 받은 값: %d)", LM_MAXP, mx);
        int s = 0, port = 0; /* 먼저 엶 (Windows 는 소켓을 쓰기 전에 WSAStartup — net.c 가 함) */
        for (int p = LM_PORT; p < LM_PORT + 10 && s <= 0; p++) {
            s = lmListen(p);
            port = p;
        }
        if (s <= 0) {
#ifdef JB_WASM
            if (!getenv("JDH_LOCMITT_LOOPBACK"))
                LRT(c,
                    "HTML (브라우저) 게임은 일련번호 방장이 될 수 없습니다 (브라우저는 포트를 열 수 없음) — lm.offer() as (\"코드\") 로 코드를 만들어 참가자에게 보내십시오 (EXE · APK 는 lm.host)");
#endif
            LRT(c, "방을 열지 못했습니다 (포트 %d ~ %d 을(를) 모두 쓰는 중이거나 막힘)", LM_PORT, LM_PORT + 9);
        }
        char ip[64] = "";
        unsigned a = 0;
        /* 시험: 이 PC 안에서만 */
        {
            const char *lb = getenv("JDH_LOCMITT_LOOPBACK");
            if (lb && *lb == '1') a = 0x7f000001u;
        }
#ifdef JB_WASM
        if (!a && jbwl_lan(ip, sizeof ip) > 0) a = ipParse(ip);
#else
        /* 시험: 같은 네트워크 주소를 정함 */
        {
            const char *fl = getenv("JDH_LOCMITT_LAN");
            if (!a && fl && *fl) {
                snprintf(ip, sizeof ip, "%s", fl);
                a = ipParse(ip);
            }
        }
        if (!a) a = lanPrivate(ip, sizeof ip);
#endif
        char sb[40];
        if (!a || !serialMake(a, LM_PORT, 0, sb, sizeof sb)) {
            lmUnlisten(s);
            LRT(c,
                "같은 네트워크 (공유기 · 와이파이) 주소가 없습니다 (받은 주소: %s) — 와이파이 · 랜에 연결한 뒤 다시 하십시오",
                ip[0] ? ip : "없음");
        }
        /* 시험: 늘 같은 일련번호 */
        {
            const char *fp = getenv("JDH_LOCMITT_PIN");
            PIN = fp && *fp ? (unsigned)atoi(fp) & 4095 : rnd12();
        }
        serialMake(a, port, PIN, SERIAL, sizeof SERIAL);
        gameHash();
        SRV = s;
        PORT = port;
        MAXP = mx;
        NEXTID = 1;
        ME = 1;
        NMEM = 0;
        memAdd(1);
        NG = 0;
        qclear();
        ROLE = 1;
        startPump();
        NETSERIAL[0] = 0;
        UPNP_GEN++;
#ifndef JB_WASM
        if (a != 0x7f000001u && !getenv("JDH_LOCMITT_NOUPNP")) {
            UpArg *u = malloc(sizeof *u);
            u->port = port;
            u->gen = UPNP_GEN;
            snprintf(u->lan, sizeof u->lan, "%s", ip);
            pthread_t th;
            if (pthread_create(&th, NULL, upnpThread, u) == 0) pthread_detach(th);
            else free(u);
        }
#endif
        rt_sys("⇄ Locmitt 방을 열었습니다 — 일련번호 %s (%s:%d · 최대 %d명)", SERIAL,
               a == 0x7f000001u ? "127.0.0.1" : ip, port, mx);
        pthread_mutex_unlock(&LMU);
        return 1;
    }
    if (!strcmp(n, "join")) { /* lm.join("일련번호"); — 들어갈 때까지 기다림 (8초) */
        rt_need_async(c);
        if (ROLE) LRT(c, "이미 방에 있습니다 — 먼저 lm.leave(); 로 나가십시오");
        char *sr = s0;
        unsigned ip = 0, pin = 0;
        int port = 0;
        if (!serialRead(sr, &ip, &port, &pin)) {
            char t[64];
            snprintf(t, sizeof t, "%s", sr);
            free(sr);
            LRT(c->args.v[0], "일련번호가 아닙니다 (받은 값: \"%s\") — 방장의 lm.serial 을 그대로 넣으십시오", t);
        }
        char url[64];
        snprintf(url, sizeof url, "ws://%u.%u.%u.%u:%d/", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, port);
        gameHash();
        PIN = pin;
        snprintf(SERIAL, sizeof SERIAL, "%s", sr);
        free(sr);
        LINK = jdh_ws_open(url);
        GST = 0;
        HELLO = 0;
        DENY[0] = 0;
        ME = 0;
        NMEM = 0;
        qclear();
        ROLE = 2;
        startPump();
        double t0 = perf_now();
        while (GST == 0 && perf_now() - t0 < 8000) {
            int r = sleepT(env, c);
            if (r != S_OK) {
                closeAll();
                pthread_mutex_unlock(&LMU);
                *st = r;
                return 1;
            }
        }
        if (GST != 1) {
            char why[16];
            snprintf(why, sizeof why, "%s", DENY);
            int g = GST;
            closeAll();
            if (g == 3 && !strcmp(why, "slow"))
                LRT(c, "틀린 일련번호를 너무 많이 넣어 방장이 잠시 막았습니다 — 1분쯤 뒤에 다시 하십시오");
            if (g == 3 && !strcmp(why, "pin"))
                LRT(c, "일련번호가 맞지 않습니다 — 방장의 lm.serial 을 다시 확인하십시오");
            if (g == 3 && !strcmp(why, "game")) LRT(c, "다른 게임의 방입니다 — 같은 게임끼리만 들어갈 수 있습니다");
            if (g == 3 && !strcmp(why, "full")) LRT(c, "방이 꽉 찼습니다");
            LRT(c,
                "방을 찾지 못했습니다 (%s) — 일련번호가 맞는지 · 방장이 방을 열어 두었는지 확인하십시오 (보통 일련번호는 같은 와이파이 · 공유기에서만 · 인터넷은 방장의 "
                "lm.netSerial 이나 짧은 코드 · https 로 연 웹 페이지에서는 일련번호로 들어갈 수 없음)",
                url);
        }
        rt_sys("⇄ Locmitt 방에 들어갔습니다 — 내 번호 %d (%d명)", ME, NMEM);
        pthread_mutex_unlock(&LMU);
        return 1;
    }
    if (!strcmp(n, "send") ||
        isSendTo) { /* lm.send(값); · lm.sendTo(번호, 값); — 끊긴 뒤에는 아무것도 하지 않음 (receive 가 "end" 를 줌) */
        int to = isSendTo ? (int)d0 : 0;
        if (!ROLE && WASIN) {
            free(jv);
            pthread_mutex_unlock(&LMU);
            return 1;
        } /* 방에서 나온 뒤 (lm.on 을 본 바로 뒤에 다른 run 이 "end" 를 받거나 나갈 수 있음) */
        if (!ROLE) LRT(c, "방에 들어가 있지 않습니다 — lm.host · lm.join · lm.offer · lm.answer 로 먼저 들어가십시오");
        if (ROLE == 1) {
            char *o = fmtS("{\"t\":\"msg\",\"from\":%d,\"v\":%s}", ME, jv);
            for (int k = 0; k < NG; k++)
                if (G[k].hello == 1 && (!to || G[k].id == to)) lkSend(G[k].link, o);
            free(o);
        } else if (ROLE == 2 && GST == 1 && to != ME) {
            char *d = fmtS("{\"t\":\"msg\",\"v\":%s}", jv), sk[LM_MAXP * 6 + 4];
            int w = 0;
            sk[0] = 0;
            /* 참가자끼리 바로 */
            for (int i = 0; i < ND; i++)
                if ((!to || D[i].id == to) && dlOpen(D[i].id) && lkSend(-D[i].rtc, d))
                    w += snprintf(sk + w, sizeof sk - w, "%s%d", w ? "," : "", D[i].id);
            free(d);
            /* 나머지는 방장을 거쳐 */
            if (!(to && w)) {
                char *o = fmtS("{\"t\":\"msg\",\"to\":%d,\"skip\":[%s],\"v\":%s}", to, sk, jv);
                lkSend(LINK, o);
                free(o);
            }
        }
        free(jv);
        pthread_mutex_unlock(&LMU);
        return 1;
    }
    if (!strcmp(n, "receive")) { /* lm.receive() as ("m"); — 올 때까지 기다림 · m = [종류, 보낸 번호, 값] */
        rt_need_async(c);
        int in = ROLE;
        for (;;) {
            if (NQ) break;
            if (!ROLE &&
                in) { /* 기다리는 동안 이 쪽에서 lm.leave() — 방이 닫힌 것과 같이 "end" (오류로 받는 run 이 죽으면 다음 방에서 아무것도 못 받음) */
                pthread_mutex_unlock(&LMU);
                Value l = v_list(1);
                list_push(l.u.l, v_str("end"));
                list_push(l.u.l, v_num(0));
                list_push(l.u.l, v_num(0));
                Slot *sl = slot_of(c->asInfo, c->asName, env, c);
                v_free(&sl->v);
                sl->v = l;
                return 1;
            }
            if (ROLE) in = ROLE;
            if (!ROLE) LRT(c, "방에 들어가 있지 않습니다 — lm.host · lm.join 으로 먼저 들어가십시오");
            if (ROLE == 2 && GST >= 2) LRT(c, "방이 닫혔습니다 (\"end\" 를 받은 뒤) — 다시 lm.join 하십시오");
            int r = sleepT(env, c);
            if (r != S_OK) {
                pthread_mutex_unlock(&LMU);
                *st = r;
                return 1;
            }
            pumpL();
        }
        LQ e = Q[0];
        QB -= (long long)strlen(e.json);
        memmove(Q, Q + 1, sizeof(LQ) * (NQ - 1));
        NQ--;
        if (ROLE == 2 && GST >= 2 && !NQ) closeAll(); /* "end" 를 꺼냈으면 방에서 나온 것 */
        pthread_mutex_unlock(&LMU);
        Value v;
        if (peer_jparse(e.json, &v) <= 0) v = v_str(e.json);
        Value l = v_list(1);
        list_push(l.u.l, v_str(e.kind));
        list_push(l.u.l, v_num(e.from));
        list_push(l.u.l, v);
        free(e.kind);
        free(e.json);
        Slot *sl = slot_of(c->asInfo, c->asName, env, c);
        v_free(&sl->v);
        sl->v = l;
        return 1;
    }
    if (!strcmp(n, "leave")) {
        closeAll();
        pthread_mutex_unlock(&LMU);
        return 1;
    }
    if (!strcmp(n, "kick")) { /* lm.kick(번호); — 방장만 · 없는 번호는 무시 */
        int id = (int)d0;
        if (ROLE != 1) LRT(c, "lm.kick 은 방장만 씁니다");
        for (int k = 0; k < NG; k++)
            if (G[k].hello == 1 && G[k].id == id) {
                lkClose(G[k].link);
            }
        pumpL();
        pthread_mutex_unlock(&LMU);
        return 1;
    }
    if (!strcmp(
            n,
            "offer")) { /* lm.offer() as ("코드"); — 방장: 짧은 코드 방 (공개 중계 · 인터넷 · 셋 다) · 일련번호 방에도 더할 수 있음 · 다시 부르면 같은 코드 */
        rt_need_async(c);
        if (ROLE == 2)
            LRT(c,
                "참가자는 방 코드를 만들 수 없습니다 — 코드는 방장이 lm.offer 로 만들고, 참가자는 lm.answer(\"코드\") 로 들어갑니다");
        int fresh = !ROLE;
        if (!ROLE) {
            gameHash();
            {
                const char *fp = getenv("JDH_LOCMITT_PIN");
                PIN = fp && *fp ? (unsigned)atoi(fp) & 4095 : rnd12();
            }
            SRV = 0;
            SERIAL[0] = 0;
            MAXP = LM_MAXP;
            NEXTID = 1;
            ME = 1;
            NMEM = 0;
            memAdd(1);
            NG = 0;
            qclear();
            ROLE = 1;
            startPump();
        }
        if (!CODE[0]) {
            codeMake(CODE);
            codeDerive(CODE);
            rlOpenAll();
            snprintf(SUBT, sizeof SUBT, "%s/h", TOPIC);
            double t0 = perf_now();
            while (!rlReady() && perf_now() - t0 < 12000) {
                int r = sleepT(env, c);
                if (r != S_OK) {
                    *st = r;
                    pthread_mutex_unlock(&LMU);
                    return 1;
                }
            }
            if (!rlReady()) {
                rlCloseAll();
                CODE[0] = 0;
                if (fresh) closeAll();
                LRT(c,
                    "중계 (공개 서버) 에 연결하지 못했습니다 — 인터넷 연결을 확인하십시오 (같은 와이파이라면 lm.host 의 일련번호는 중계 없이 됨)");
            }
        }
        char shown[20];
        codeShow(CODE, shown);
        pthread_mutex_unlock(&LMU);
        Slot *sl = slot_of(c->asInfo, c->asName, env, c);
        v_free(&sl->v);
        sl->v = v_str(shown);
        return 1;
    }
    if (!strcmp(
            n,
            "answer")) { /* lm.answer("코드") as ("답신"); — 참가자: 방장의 코드로 들어가기를 청함 → 답신 코드 (6자) 를 방장에게 · 방장이 lm.accept 하면 이어짐 (lm.on · receive) */
        rt_need_async(c);
        if (ROLE) LRT(c, "이미 방에 있습니다 — 먼저 lm.leave(); 로 나가십시오");
        char cd[16];
        int ok = codeNorm(s0, cd, 10);
        char got[64];
        snprintf(got, sizeof got, "%s", s0);
        free(s0);
        if (!ok)
            LRT(c->args.v[0],
                "방 코드가 아닙니다 (받은 값: \"%s\") — 방장의 코드 (예: K7QM-2XAP-9F · 10자) 를 그대로 넣으십시오",
                got);
        int id = lm_rtc_new(1, LM_STUN);
        if (id <= 0) LRT(c, "이 판에서는 코드 (WebRTC) 를 쓸 수 없습니다");
        /* 답신 코드 6자 */
        gameHash();
        codeDerive(cd);
        {
            unsigned char rb[6];
            randBytes(rb, 6);
            for (int q = 0; q < 6; q++) GID[q] = C32[rb[q] & 31];
            GID[6] = 0;
        }
        snprintf(SUBT, sizeof SUBT, "%s/g/%s", TOPIC, GID);
        GRTC = id;
        GANS = 0;
        free(GOFFER);
        GOFFER = NULL;
        GSENT = 0;
        SERIAL[0] = 0;
        LINK = -id;
        GST = 0;
        HELLO = 0;
        DENY[0] = 0;
        ME = 0;
        NMEM = 0;
        qclear();
        ROLE = 2;
        rlOpenAll();
        startPump();
        double t0 = perf_now();
        while (!GSENT && GST == 0 && perf_now() - t0 < 12000) {
            int r = sleepT(env, c);
            if (r != S_OK) {
                closeAll();
                pthread_mutex_unlock(&LMU);
                *st = r;
                return 1;
            }
        }
        if (!GSENT || GST == 3) {
            char why[16];
            snprintf(why, sizeof why, "%s", DENY);
            int g = GST;
            closeAll();
            if (g == 3 && !strcmp(why, "game")) LRT(c, "다른 게임의 방입니다 — 같은 게임끼리만 들어갈 수 있습니다");
            if (g == 3 && !strcmp(why, "full")) LRT(c, "방이 꽉 찼습니다");
            LRT(c, "중계 (공개 서버) 에 연결하지 못했습니다 — 인터넷 연결을 확인하십시오");
        }
        char rc[12];
        snprintf(rc, sizeof rc, "%.3s-%.3s", GID, GID + 3);
        rt_sys("⇄ Locmitt 들어가기를 청했습니다 — 답신 코드 %s 를 방장에게", rc);
        pthread_mutex_unlock(&LMU);
        Slot *sl = slot_of(c->asInfo, c->asName, env, c);
        v_free(&sl->v);
        sl->v = v_str(rc);
        return 1;
    }
    if (!strcmp(
            n,
            "accept")) { /* lm.accept("답신 코드"); — 방장: 그 참가자를 들임 (청함이 아직 안 왔으면 10초 기다림) · 열리면 receive 에 "join" */
        rt_need_async(c);
        if (ROLE != 1 || !CODE[0]) LRT(c, "lm.accept 는 lm.offer 로 코드 방을 연 방장이 씁니다");
        char rc[12];
        int ok = codeNorm(s0, rc, 6);
        char got[64];
        snprintf(got, sizeof got, "%s", s0);
        free(s0);
        if (!ok)
            LRT(c->args.v[0],
                "답신 코드가 아닙니다 (받은 값: \"%s\") — 참가자의 답신 코드 (예: 7KQ-2MX · 6자) 를 그대로 넣으십시오",
                got);
        double t0 = perf_now();
        int hit = 0;
        for (;;) {
            for (int q = 0; q < NHP; q++)
                if (!strcmp(HPS[q].gid, rc)) {
                    HPS[q].ok = 1;
                    HPS[q].t0 = peer_ms();
                    hit = 1;
                }
            if (hit || perf_now() - t0 > 10000) break;
            int r = sleepT(env, c);
            if (r != S_OK) {
                pthread_mutex_unlock(&LMU);
                *st = r;
                return 1;
            }
        }
        if (!hit)
            LRT(c->args.v[0],
                "이 답신 코드로 들어오려는 사람이 없습니다 (%s) — 참가자가 lm.answer 로 코드를 넣었는지 확인하십시오",
                got);
        pthread_mutex_unlock(&LMU);
        return 1;
    }
    free(s0);
    free(jv);
    pthread_mutex_unlock(&LMU);
    return 0;
}

/* 식: lm.on · isHost · me · count · msgs · serial · peers · direct (key 0 ~ 7) */
static const char *const LM_VALS[] = {"on",     "isHost", "me",     "count", "msgs",
                                      "serial", "peers",  "direct", "code",  "netSerial"};

int lm_value_key(const char *name) {
    for (int i = 0; i < 10; i++)
        if (!strcmp(name, LM_VALS[i])) return i;
    return -1;
}

Value lm_value(int k) {
    pthread_mutex_lock(&LMU);
    pumpL();
    Value r;
    switch (k) {
        case 0: r = v_num(ROLE == 1 || (ROLE == 2 && GST == 1)); break;
        case 1: r = v_num(ROLE == 1); break;
        case 2: r = v_num(ROLE ? ME : 0); break;
        case 3: r = v_num(ROLE ? NMEM : 0); break;
        case 4: r = v_num(NQ); break;
        case 5: r = v_str(ROLE == 1 ? SERIAL : ""); break;
        case 9: r = v_str(ROLE == 1 ? NETSERIAL : ""); break; /* 인터넷용 일련번호 (UPnP) */
        case 8: {
            char sh[20] = "";
            if (ROLE == 1 && CODE[0]) codeShow(CODE, sh);
            r = v_str(sh);
            break;
        } /* 방장의 짧은 코드 */
        /* 참가자끼리 바로 이어진 수 */
        case 7: {
            int n = 0;
            if (ROLE == 2)
                for (int i = 0; i < ND; i++)
                    if (dlOpen(D[i].id)) n++;
            r = v_num(n);
            break;
        }
        default: {
            int ids[LM_MAXP + 1], n = ROLE ? NMEM : 0;
            memcpy(ids, MEM, sizeof(int) * n);
            pthread_mutex_unlock(&LMU);
            Value l = v_list(1);
            for (int i = 0; i < n; i++) list_push(l.u.l, v_num(ids[i]));
            return l;
        }
    }
    pthread_mutex_unlock(&LMU);
    return r;
}
#ifdef JB_WASM
/* 브라우저의 RTCPeerConnection (wasm/jbw/ 의 jbwr) */
__attribute__((import_module("jbwr"), import_name("new"))) int jbwr_new(int offerer, const char *stun);
__attribute__((import_module("jbwr"), import_name("remote"))) int jbwr_remote(int id, const char *sdp);
__attribute__((import_module("jbwr"), import_name("local"))) int jbwr_local(int id, char *out, int n);
__attribute__((import_module("jbwr"), import_name("state"))) int jbwr_state(int id);
__attribute__((import_module("jbwr"), import_name("send"))) int jbwr_send(int id, const char *s, int n);
__attribute__((import_module("jbwr"), import_name("peek"))) int jbwr_peek(int id);
__attribute__((import_module("jbwr"), import_name("recv"))) int jbwr_recv(int id, char *buf, int n);
__attribute__((import_module("jbwr"), import_name("close"))) void jbwr_close(int id);

int lm_rtc_new(int offerer, const char *stun) { return jbwr_new(offerer, stun); }

int lm_rtc_remote(int id, const char *sdp) { return jbwr_remote(id, sdp); }

int lm_rtc_local(int id, char *out, int n) { return jbwr_local(id, out, n); }

int lm_rtc_state(int id) { return jbwr_state(id); }

int lm_rtc_send(int id, const char *s, int n) { return jbwr_send(id, s, n); }

int lm_rtc_peek(int id) { return jbwr_peek(id); }

int lm_rtc_recv(int id, char *buf, int n) { return jbwr_recv(id, buf, n); }

void lm_rtc_close(int id) { jbwr_close(id); }
#endif
