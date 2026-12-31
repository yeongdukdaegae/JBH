/* p3_port.c — 서버 설정 · 포트 자동 열기 · 요청 스레드
 * peer.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* 서버 설정 파일 serverSettings.json (프로젝트 최상위 · { } 꼴 · 없으면 기본값) — zer.start 는 모두 · zer.host ·
 *   hostTls 는 port · pfx 를 뺀 나머지
 *   {"port": 7000, "host": "0.0.0.0", "pfx": "", "password": "", "maxPacket": 0, "perSec": 0, "maxClients": 0}
 *   "cert": "fullchain.pem", "key": "privkey.pem" = PEM 인증서 (Let's Encrypt) — pfx 대신 · 디스크의 파일이 바뀌면 다시 읽음
 *   "upnp": true = PortBreaker — 켤 때 공유기에 포트를 열고 (UPnP · TCP · 2시간 · 켜진 동안 다시) 끌 때 닫음 (EXE 만
 *     · 기본 false)
 *   host = "0.0.0.0" (같은 네트워크도) · "127.0.0.1" / "localhost" (이 PC 만) · maxPacket = HTTP 본문 · 메시지 최대
 *     바이트 (0 = 16MB) · perSec = 초당 새 접속 (IP 마다) · 메시지 (연결마다) · maxClients = 동시 접속 (0 = 제한
 *     없음) */
typedef struct {
    int found, port, local, maxPacket, perSec, maxClients, upnp;
    char *pfx, *pw, *cert, *key;
} SrvSet;

static void srvSettings(SrvSet *S, Node *c) {
    memset(S, 0, sizeof *S);
    S->port = 7000;
    /* EXE 옆의 serverSettings.json 이 먼저 (서버 EXE 를 다시 만들지 않고 설정만 고침) · 없으면 프로젝트에 든 것 */
    char *disk = NULL;
    {
        char *fp = jb_fmt("%s/serverSettings.json", JB_EXE_DIR ? JB_EXE_DIR : ".");
        FILE *f = fopen(fp, "rb");
        free(fp);
        if (f) {
            fseek(f, 0, SEEK_END);
            long n = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (n >= 0 && n < (1 << 20)) {
                disk = jb_alloc((size_t)n + 1);
                size_t got = fread(disk, 1, (size_t)n, f);
                disk[got] = 0;
            }
            fclose(f);
        }
    }
    const char *t = disk ? disk : proj_text("serverSettings.json");
    if (!t) return;
    if ((unsigned char)t[0] == 0xEF && (unsigned char)t[1] == 0xBB && (unsigned char)t[2] == 0xBF) t += 3;
    S->found = 1;
    Value v;
    char *o = objPairs(t);
    if (!o || json_parse(o, &v) <= 0 || v.k != V_LIST) {
        free(o);
        RT(c,
           "serverSettings.json 을 읽지 못했습니다 — { \"port\": 7000, \"maxPacket\": 1048576 } 꼴의 JSON 이어야 합니다");
    }
    free(o);
    free(disk);
    for (int i = 0; i < v.u.l->n; i++) {
        Value *e = &v.u.l->items[i];
        if (e->k != V_LIST || e->u.l->n != 2 || e->u.l->items[0].k != V_STR) continue;
        const char *k = e->u.l->items[0].u.s;
        Value *x = &e->u.l->items[1];
        int num = x->k == V_NUM;
        double d = num ? x->u.n : 0;
        const char *str = x->k == V_STR ? x->u.s : NULL;
        if (!strcmp(k, "port")) {
            if (!num || d < 1 || d > 65535) RT(c, "serverSettings.json 의 port 는 1 ~ 65535 입니다");
            S->port = (int)d;
        } else if (!strcmp(k, "host")) {
            if (!str)
                RT(c,
                   "serverSettings.json 의 host 는 \"0.0.0.0\" (같은 네트워크도) 또는 \"127.0.0.1\" (이 PC 만) 입니다");
            S->local = !strcmp(str, "127.0.0.1") || !strcmp(str, "localhost");
        } else if (!strcmp(k, "pfx")) {
            if (str && *str) S->pfx = jb_strdup(str);
        } else if (!strcmp(k, "password")) {
            if (str) S->pw = jb_strdup(str);
        } else if (!strcmp(k, "cert")) {
            if (str && *str) S->cert = jb_strdup(str);
        } else if (!strcmp(k, "key")) {
            if (str && *str) S->key = jb_strdup(str);
        } else if (!strcmp(k, "upnp")) {
            if (!num || (d != 0 && d != 1)) RT(c, "serverSettings.json 의 upnp 는 true 또는 false 입니다");
            S->upnp = (int)d;
        } else if (!strcmp(k, "maxPacket") || !strcmp(k, "perSec") || !strcmp(k, "maxClients")) {
            if (!num || d < 0) RT(c, "serverSettings.json 의 %s 는 0 이상의 수입니다 (0 = 기본 · 제한 없음)", k);
            if (!strcmp(k, "maxPacket")) {
                if (d > 16777216) RT(c, "serverSettings.json 의 maxPacket 은 16777216 (16MB) 까지입니다");
                S->maxPacket = (int)d;
            } else if (!strcmp(k, "perSec")) S->perSec = (int)d;
            else S->maxClients = (int)d;
        } else
            RT(c,
               "serverSettings.json 에 모르는 항목 '%s' 이(가) 있습니다 (port · host · pfx · password · cert · key · maxPacket · perSec · maxClients · upnp)",
               k);
    }
    v_free(&v);
    if (S->cert && S->pfx)
        RT(c,
           "serverSettings.json 에 pfx 와 cert 를 같이 쓸 수 없습니다 — .pfx 하나 또는 cert (PEM 인증서) + key (PEM 개인 키)");
    if (!!S->cert != !!S->key)
        RT(c,
           "serverSettings.json 의 cert (PEM 인증서) 와 key (PEM 개인 키) 는 같이 씁니다 (예: \"cert\": \"fullchain.pem\", \"key\": \"privkey.pem\")");
    /* net.c 는 내용으로 PEM 을 알아봄 (pw 자리 = 개인 키 파일) */
    if (S->cert) {
        S->pfx = S->cert;
        free(S->pw);
        S->pw = S->key;
        S->cert = S->key = NULL;
    }
}

/* ---- PortBreaker: serverSettings.json 의 "upnp": true (EXE 만 · upnp.c) — 서버를 열면 뒤에서 공유기에 포트를 열고 ·
 * 50분마다 다시 · 닫거나 끝날 때 지움 ---- */
#ifndef JB_WASM
#include "../upnp.h"
#define NPBM 8

static struct {
    int port, on, gen;
    PbGw g;
} PBM[NPBM];

static pthread_mutex_t PBMU = PTHREAD_MUTEX_INITIALIZER;
static int PBGEN, PBHOOK;

static void pbUnmapAll(void) {
    pthread_mutex_lock(&PBMU);
    for (int i = 0; i < NPBM; i++)
        if (PBM[i].on == 2) {
            PBM[i].on = 0;
            pb_del(&PBM[i].g, "TCP", PBM[i].port);
        }
    for (int i = 0; i < NPBM; i++) PBM[i].on = 0;
    pthread_mutex_unlock(&PBMU);
}
#ifdef _WIN32
static BOOL WINAPI pbCtrl(DWORD t) {
    (void)t;
    pbUnmapAll();
    return FALSE;
} /* Ctrl+C · 창 닫기: 지우고 원래대로 끝남 */
#endif
static void pbName(char *out, int n) { /* 공유기 목록에 보일 이름 = JawBreaker:<project.jbs 의 name> */
    const char *t = proj_text("project.jbs"), *q = t ? strstr(t, "name") : NULL;
    char nm[80] = "server";
    if (q) {
        q = strchr(q, '=');
        if (q) {
            q++;
            while (*q == ' ' || *q == '\t' || *q == '"') q++;
            int L = 0;
            while (q[L] && q[L] != '\r' && q[L] != '\n' && q[L] != '"' && L < 79) L++;
            while (L && q[L - 1] == ' ') L--;
            if (L) {
                memcpy(nm, q, (size_t)L);
                nm[L] = 0;
            }
        }
    }
    snprintf(out, (size_t)n, "JawBreaker:%s", nm);
    for (char *c = out; *c; c++)
        if (strchr("<>&\"'", *c)) *c = '_';
}

static void *pbThread(void *a) {
    int slot = (int)(intptr_t)a;
    PbGw g;
    char why[200], desc[128], ext[64] = "", pub[64] = "";
    int used = 0;
    pthread_mutex_lock(&PBMU);
    int port = PBM[slot].port, gen = PBM[slot].gen;
    pthread_mutex_unlock(&PBMU);
    pbName(desc, sizeof desc);
    int ok =
        pb_find(&g, why, sizeof why) && g.lan[0] && pb_add(&g, "TCP", port, g.lan, desc, 7200, &used, why, sizeof why);
    if (ok) {
        pb_extip(&g, ext, sizeof ext);
        pb_stun(PB_STUN, pub, sizeof pub);
    }
    pthread_mutex_lock(&PBMU);
    int live = PBM[slot].on == 1 && PBM[slot].gen == gen;
    if (ok && live) {
        PBM[slot].g = g;
        PBM[slot].on = 2;
    }
    pthread_mutex_unlock(&PBMU);
    if (ok && !live) {
        pb_del(&g, "TCP", port);
        return NULL;
    } /* 그 사이 서버를 닫음 */
    if (!ok) {
        if (!g.lan[0] && !why[0]) snprintf(why, sizeof why, "이 PC 의 주소를 모름");
        printf(
            "⚠ PortBreaker — 공유기에 포트 %d 을(를) 열지 못했습니다: %s (같은 네트워크에서는 그대로 됨 · jdh port 로 진단)\n",
            port, why);
        fflush(stdout);
        return NULL;
    }
    int ek = pb_ip_kind(ext);
    printf("⇄ PortBreaker — 공유기 (%s) 에 포트 %d 을(를) 열었습니다 → %s:%d · 인터넷 주소 ws://%s:%d\n", g.gw, port,
           g.lan, port, ext[0] ? ext : pub, port);
    if (ek == 2 || pb_ip_kind(pub) == 2)
        printf("⚠ PortBreaker — 통신사 NAT (100.64.x.x) 라 인터넷에서는 들어올 수 없습니다 (jdh port 로 진단)\n");
    else if (ek == 1)
        printf(
            "⚠ PortBreaker — 공유기의 바깥 주소 %s 이(가) 사설 주소입니다 (이중 공유기) — 앞쪽 공유기에서도 포워딩해야 합니다\n",
            ext);
    else if (ext[0] && pub[0] && strcmp(ext, pub))
        printf(
            "⚠ PortBreaker — 공유기의 바깥 주소 (%s) 와 공인 주소 (%s) 가 다릅니다 — 공유기 바깥에 또 NAT 가 있어 못 들어올 수 있습니다\n",
            ext, pub);
    else printf("  들어오는지는 다른 네트워크 (휴대폰 데이터 등) 에서 접속해 확인하십시오\n");
    fflush(stdout);
    for (long t = 0; used; t++) { /* 임대 2시간 → 50분마다 다시 (영구로 열었으면 그대로) */
        for (int k = 0; k < 3000 * 2; k++) {
            pthread_mutex_lock(&PBMU);
            int still = PBM[slot].on == 2 && PBM[slot].gen == gen;
            pthread_mutex_unlock(&PBMU);
            if (!still) return NULL;
#ifdef _WIN32
            Sleep(500);
#else
            usleep(500000);
#endif
        }
        if (!pb_add(&g, "TCP", port, g.lan, desc, 7200, &used, why, sizeof why)) {
            printf("⚠ PortBreaker — 포트 %d 을(를) 다시 열지 못했습니다: %s\n", port, why);
            fflush(stdout);
        }
    }
    return NULL;
}

static void pbOpen(int port) {
    pthread_mutex_lock(&PBMU);
    if (!PBHOOK) {
        PBHOOK = 1;
        atexit(pbUnmapAll);
#ifdef _WIN32
        SetConsoleCtrlHandler(pbCtrl, TRUE);
#endif
    }
    int slot = -1;
    for (int i = 0; i < NPBM; i++)
        if (!PBM[i].on) {
            slot = i;
            break;
        }
    if (slot >= 0) {
        PBM[slot].port = port;
        PBM[slot].on = 1;
        PBM[slot].gen = ++PBGEN;
    }
    pthread_mutex_unlock(&PBMU);
    if (slot < 0) return;
    printf("  PortBreaker — 공유기에 포트 %d 을(를) 여는 중…\n", port);
    fflush(stdout);
    pthread_t th;
    if (pthread_create(&th, NULL, pbThread, (void *)(intptr_t)slot) == 0) pthread_detach(th);
    else {
        pthread_mutex_lock(&PBMU);
        PBM[slot].on = 0;
        pthread_mutex_unlock(&PBMU);
    }
}

static void pbClose(int port) { /* 서버를 닫음 (zer.disconnect) → 그 포트를 지움 */
    pthread_mutex_lock(&PBMU);
    for (int i = 0; i < NPBM; i++)
        if (PBM[i].on && PBM[i].port == port) {
            if (PBM[i].on == 2) pb_del(&PBM[i].g, "TCP", port);
            PBM[i].on = 0;
        }
    pthread_mutex_unlock(&PBMU);
}
#endif
/* 같은 네트워크의 다른 기기 (휴대폰 등) 가 쓸 이 PC 의 주소 — 바깥으로 UDP 를 "연결" 만 해 보고 고른 주소 (보내지는 않음) */
static void lanAddr(char *out, int n) {
    snprintf(out, n, "이 PC 의 주소");
#ifdef JB_WASM
    return; /* wasm 판에는 서버가 없음 */
#else
#ifdef _WIN32
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s == INVALID_SOCKET) return;
#else
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return;
#endif
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(80);
    a.sin_addr.s_addr = htonl(0x08080808);
    if (connect(s, (struct sockaddr *)&a, sizeof a) == 0) {
        struct sockaddr_in m;
#ifdef _WIN32
        int ml = sizeof m;
#else
        socklen_t ml = sizeof m;
#endif
        if (getsockname(s, (struct sockaddr *)&m, &ml) == 0 && m.sin_addr.s_addr) {
            unsigned char *b = (unsigned char *)&m.sin_addr.s_addr;
            snprintf(out, n, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
        }
    }
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
#endif
}

static Peer *hostOf(const char *nm, Node *c) {
    Peer *P = peerFind(nm);
    if (!P || P->kind != 3) RT(c, "'%s' 서버가 없습니다 — 먼저 zer.host(\"%s\", 포트) 로 여십시오", nm, nm);
    hostPump(P);
    return P;
}

/* 문장 — 처리했으면 1 (*st 에 S_OK 등) */
/* 0 = 같음 (대소문자 무시) */
static int ciEqN(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return 1;
        if (!x) return 0;
    }
    return 0;
}

static int ciEq(const char *a, const char *b) { return strlen(a) == strlen(b) && !ciEqN(a, b, strlen(a)); }

/* 받은 HTTP 머리 글자 ("이름: 값\n…" · m[4][3]) 에서 — 이름은 대소문자 무시 · 같은 이름이 여러 줄이면 ", " 로 이음
 * (Cookie 는 "; ") */
static char *headerOf(const char *h, const char *name) {
    size_t nl = strlen(name), cap = 64, len = 0;
    char *out = jb_alloc(cap);
    out[0] = 0;
    int cookie = ciEq(name, "cookie");
    for (const char *p = h; *p;) {
        const char *e = strchr(p, '\n');
        size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln > nl && p[nl] == ':' && !ciEqN(p, name, nl)) {
            const char *v = p + nl + 1;
            size_t vl = ln - nl - 1;
            while (vl && (*v == ' ' || *v == '\t')) {
                v++;
                vl--;
            }
            while (vl && (v[vl - 1] == '\r' || v[vl - 1] == ' ' || v[vl - 1] == '\t')) vl--;
            const char *sep = len ? (cookie ? "; " : ", ") : "";
            size_t need = len + strlen(sep) + vl + 1;
            if (need > cap) {
                cap = need * 2;
                out = jb_realloc(out, cap);
            }
            len += (size_t)sprintf(out + len, "%s", sep);
            memcpy(out + len, v, vl);
            len += vl;
            out[len] = 0;
        }
        p = e ? e + 1 : p + ln;
    }
    return out;
}

static char *cookieOf(const char *h, const char *name) { /* Cookie: a=1; b=2 → 그 이름의 값 (없으면 "") */
    char *all = headerOf(h, "cookie"), *r = jb_strdup("");
    size_t nl = strlen(name);
    for (char *p = all; *p;) {
        while (*p == ' ' || *p == ';') p++;
        char *e = strchr(p, ';');
        size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln > nl && p[nl] == '=' && !strncmp(p, name, nl)) {
            free(r);
            r = jb_alloc(ln - nl);
            memcpy(r, p + nl + 1, ln - nl - 1);
            r[ln - nl - 1] = 0;
            size_t rl = strlen(r);
            while (rl && r[rl - 1] == ' ') r[--rl] = 0;
            break;
        }
        p = e ? e + 1 : p + ln;
    }
    free(all);
    return r;
}

static int hdrHas(const char *h, const char *name) { /* 머리 글자에 그 이름의 줄이 있는지 */
    size_t nl = strlen(name);
    for (const char *p = h; *p;) {
        const char *e = strchr(p, '\n');
        size_t ln = e ? (size_t)(e - p) : strlen(p);
        if (ln > nl && p[nl] == ':' && !ciEqN(p, name, nl)) return 1;
        p = e ? e + 1 : p + ln;
    }
    return 0;
}

/* 요청 req 에 답함 (zer.reply · replyErr · respond · handle 의 돌려준 값) — 이미 답했거나 끊겼으면 아무것도 안 함 · v
 * 는 놓지 않음 */
static void peerReply(Peer *P, int req, const char *n, int isResp, int status, Value v) {
    /* HTTP: 글자는 그대로 (text/plain) · 그 밖은 JSON · CORS 머리는 엔진이 정책 (zer.cors · 기본 *) 대로 붙임 */
    for (int k = 0; k < P->npend; k++)
        if (P->pend[k].req == req && P->pend[k].ws < 0) {
            char *body = v.k == V_STR ? jb_strdup(v.u.s) : json_of(v), *uh = P->pend[k].hdr;
            /* zer.setHeader 로 Content-Type 을 정했으면 그것 */
            char *hd = uh && hdrHas(uh, "content-type")
                           ? jb_strdup(uh)
                           : jb_fmt("Content-Type: %s; charset=utf-8\n%s",
                                    v.k == V_STR ? "text/plain" : "application/json", uh ? uh : "");
            jdh_req_respond(-P->pend[k].ws, status, hd, body, (int)strlen(body));
            free(hd);
            free(body);
            free(uh);
            P->pend[k] = P->pend[--P->npend];
            return;
        }
    if (isResp) n = status < 400 ? "reply" : "replyErr"; /* WebSocket 의 ask 에 respond 를 쓰면 상태로 갈라 */
    for (int k = 0; k < P->npend; k++)
        if (P->pend[k].req == req) { /* 이미 답했거나 연결이 끊겼으면 아무것도 하지 않음 */
            char *m;
            if (!strcmp(n, "reply")) {
                char *j = json_of(v);
                m = jb_fmt("{\"t\":\"ret\",\"id\":%s,\"v\":%s}", P->pend[k].id, j);
                free(j);
            } else {
                char *t = v.k == V_STR ? jb_strdup(v.u.s) : fmt_any(v), *j = json_of(v_str(t));
                m = jb_fmt("{\"t\":\"err\",\"id\":%s,\"msg\":%s}", P->pend[k].id, j);
                free(t);
                free(j);
            }
            hostSend(P, P->pend[k].ws, m);
            free(m);
            free(P->pend[k].id);
            P->pend[k] = P->pend[--P->npend];
            break;
        }
}

/* 키에 맞는 받은 것 하나를 꺼냄 (receiveFor · handle) — 없으면 0 · 서버가 닫혔거나 끊겼으면 오류 */
/* quiet: 닫혔거나 끊겨도 오류 없이 0 (handle — 다시 열거나 reconnect 하면 이어서 받음) */
static int peerTake(Peer *P, char **keys, int nk, Value *out, Node *c, const char *nm, int quiet) {
    if (P->kind == 3) {
        for (int i = 0; i < P->nhq; i++) {
            List *L = P->hq[i].u.l;
            const char *kd = L->items[0].u.s, *nm2 = L->items[2].u.s;
            int hit = 0;
            for (int q = 0; q < nk && !hit; q++) {
                size_t kl = strlen(keys[q]);
                hit = !strcmp(kd, keys[q]) || !strcmp(nm2, keys[q]) ||
                      (!strcmp(kd, "http") && !strncmp(nm2, keys[q], kl) && (nm2[kl] == '?' || nm2[kl] == 0));
            }
            if (!hit) continue;
            Value l = hqTake(P, i);
            *out = l;
            return 1;
        }
        if (P->srv <= 0 && !quiet) RT(c, "서버 '%s' 이(가) 닫혔습니다", nm);
    } else {
        for (int i = 0; i < P->nq; i++) {
            int hit = 0;
            for (int q = 0; q < nk && !hit; q++) hit = !strcmp(P->q[i].name, keys[q]);
            if (!hit) continue;
            PEv e = P->q[i];
            memmove(P->q + i, P->q + i + 1, sizeof(PEv) * (P->nq - i - 1));
            P->nq--;
            Value l = v_list(1);
            list_push(l.u.l, v_str(e.name));
            list_push(l.u.l, e.v);
            free(e.name);
            *out = l;
            return 1;
        }
        if (P->st == 2 && !quiet) RT(c, "백엔드 '%s' 와의 연결이 끊어졌습니다", nm);
    }
    return 0;
}

/* zer.handle — 키에 맞는 것을 받을 때마다 함수를 부르는 실행 하나 (receiveFor 반복을 엔진이 대신) */
typedef struct {
    char *nm;
    char **keys;
    int nk;
    int fi;
    Node *c;
    Env *env;
    const char *self;
} HArg;

static void handleThread(void *ud) {
    HArg h = *(HArg *)ud;
    free(ud);
    C.selfNow = h.self;
    int wantRet = JB_SIGS[JB_FNS[h.fi].sig - TY_FN].ret == TY_STRING;
    for (;;) {
        Peer *P = peerFind(h.nm);
        Value m;
        if (!P) {
            int r = sleepTick(h.env, h.c);
            if (r != S_OK) return;
            continue;
        } /* 닫혀 없어졌으면 다시 열릴 때까지 */
        peerPump(P);
        if (peerTake(P, h.keys, h.nk, &m, h.c, h.nm, 1)) {
            int req = P->kind == 3 && m.u.l->n >= 5 ? (int)m.u.l->items[4].u.n : 0;
            Value out = v_num(0);
            int r = rt_fn_invoke(h.fi, h.c, &m, 1, h.env, wantRet ? &out : NULL); /* m 은 매개변수가 가져감 */
            if (wantRet) { /* 돌려준 글자 = 답 (HTTP 200 · ask 의 reply) — 요청이 아니면 (알림 · open 등) 버림 */
                if (req > 0) {
                    Peer *Q = peerFind(h.nm);
                    if (Q && Q->kind == 3) peerReply(Q, req, "reply", 0, 200, out);
                }
                v_free(&out);
            }
            if (C.sig == S_DEAD || C.sig == S_SEND) return;
            if (r != S_OK) return;
            continue;
        }
        int r = sleepTick(h.env, h.c);
        if (r != S_OK) return;
    }
}
