/* l3_relay.c — 공개 중계 (MQTT) · 직접 연결
 * locmitt.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* MQTT 3.1.1 (QoS 0 만) — WebSocket 의 바이너리 틀 하나 = 패킷 (모아서 나눔) */
static void mqPacket(RL *r, int type, const unsigned char *body, int n) {
    unsigned char *f = malloc((size_t)n + 5);
    int k = 0;
    f[k++] = (unsigned char)type;
    int x = n;
    do {
        unsigned char d = x % 128;
        x /= 128;
        if (x) d |= 128;
        f[k++] = d;
    } while (x);
    memcpy(f + k, body, (size_t)n);
    jdh_ws_send(r->ws, f, k + n, 0);
    free(f);
}

static int putStr(unsigned char *b, const char *s) {
    int n = (int)strlen(s);
    b[0] = (unsigned char)(n >> 8);
    b[1] = (unsigned char)n;
    memcpy(b + 2, s, (size_t)n);
    return n + 2;
}

static void mqConnect(RL *r) {
    unsigned char b[128];
    int k = 0;
    k += putStr(b, "MQTT");
    b[k++] = 4;
    b[k++] = 2;
    b[k++] = 0;
    b[k++] = 60;
    char cid[24];
    char *h = jb_rand_token(16);
    snprintf(cid, sizeof cid, "lm%s", h);
    free(h);
    k += putStr(b + k, cid);
    mqPacket(r, 0x10, b, k);
}

static void mqSubscribe(RL *r, const char *topic) {
    unsigned char b[160];
    int k = 0;
    b[k++] = 0;
    b[k++] = 1;
    k += putStr(b + k, topic);
    b[k++] = 0;
    mqPacket(r, 0x82, b, k);
}

static void rlPublish(const char *topic, const unsigned char *d, int n) {
    unsigned char *b = malloc((size_t)n + 200);
    int k = putStr(b, topic);
    memcpy(b + k, d, (size_t)n);
    for (int i = 0; i < NRL; i++)
        if (RLS[i].st == 2) mqPacket(&RLS[i], 0x30, b, k + n);
    free(b);
}

static int rlReady(void) {
    for (int i = 0; i < NRL; i++)
        if (RLS[i].st == 2) return 1;
    return 0;
}

/* 중계 연결만 닫음 */
static void rlDrop(void) {
    for (int i = 0; i < NRL; i++) {
        if (RLS[i].ws > 0) jdh_ws_close(RLS[i].ws);
        free(RLS[i].buf);
    }
    NRL = 0;
}

static void rlOpenAll(void) {
    rlDrop();
    const char *e = getenv("JDH_LOCMITT_RELAY");
    char *list = strdup(e && *e ? e : RELAYS_DEF), *save = NULL;
    for (char *u = strtok_r(list, ",", &save); u && NRL < 4; u = strtok_r(NULL, ",", &save)) {
        int ws = jdh_ws_open_proto(u, "mqtt");
        if (ws <= 0) continue;
        memset(&RLS[NRL], 0, sizeof(RL));
        RLS[NRL].ws = ws;
        RLS[NRL].t0 = peer_ms();
        NRL++;
    }
    free(list);
}

static void rlCloseAll(void) {
    rlDrop();
    for (int i = 0; i < NHP; i++) {
        if (HPS[i].rtc > 0) lm_rtc_close(HPS[i].rtc);
        free(HPS[i].ans);
    }
    NHP = 0;
    free(GOFFER);
    GOFFER = NULL;
    GOFN = 0;
    GRTC = 0;
    GANS = 0;
    CODE[0] = 0;
    TOPIC[0] = 0;
    SUBT[0] = 0;
}

static void relayMsg(const char *topic, const unsigned char *pl, int pn);

static void rlPump(void) {
    long long now = peer_ms();
    for (int i = 0; i < NRL; i++) {
        RL *r = &RLS[i];
        if (r->st == 3) continue;
        int s = jdh_ws_state(r->ws);
        if (s >= 2 || s < 0 || (r->st < 2 && now - r->t0 > 15000)) {
            jdh_ws_close(r->ws);
            r->ws = 0;
            r->st = 3;
            continue;
        }
        if (s == 1 && r->st == 0) {
            mqConnect(r);
            r->st = 1;
            r->ping = now;
        }
        for (int n; (n = jdh_ws_peek(r->ws)) >= 0;) {
            /* 중계가 끝나지 않는 메시지를 보냄 → 그 중계는 그만 씀 */
            if (r->bn + n > (32 << 20)) {
                jdh_ws_close(r->ws);
                r->ws = 0;
                r->st = 3;
                break;
            }
            r->buf = realloc(r->buf, (size_t)r->bn + (size_t)n + 1);
            jdh_ws_recv(r->ws, r->buf + r->bn, n);
            r->bn += n;
            for (;;) { /* 다 온 패킷마다 */
                if (r->bn < 2) break;
                int len = 0, mul = 1, k = 1;
                unsigned char d;
                do {
                    if (k >= r->bn) {
                        len = -1;
                        break;
                    }
                    d = r->buf[k++];
                    len += (d & 127) * mul;
                    mul *= 128;
                } while ((d & 128) && k < 5);
                if (len < 0 || k + len > r->bn) break;
                int type = r->buf[0] >> 4;
                unsigned char *body = r->buf + k;
                if (type == 2 && r->st == 1) {
                    r->st = 2;
                    if (SUBT[0]) mqSubscribe(r, SUBT);
                } /* CONNACK */
                else if (type == 3 && len >= 2) { /* PUBLISH */
                    int tl = body[0] << 8 | body[1], q = (r->buf[0] >> 1) & 3, off = 2 + tl + (q ? 2 : 0);
                    if (off <= len) {
                        char tp[128];
                        int cl = tl < 127 ? tl : 127;
                        memcpy(tp, body + 2, (size_t)cl);
                        tp[cl] = 0;
                        relayMsg(tp, body + off, len - off);
                    }
                }
                memmove(r->buf, r->buf + k + len, (size_t)(r->bn - k - len));
                r->bn -= k + len;
            }
        }
        if (r->st == 2 && now - r->ping > 25000) {
            mqPacket(r, 0xC0, NULL, 0);
            r->ping = now;
        }
    }
}

static void relaySend(const char *topic, const char *json) {
    int n;
    unsigned char *b = seal(json, &n);
    rlPublish(topic, b, n);
    free(b);
}

static void relayMsg(const char *topic, const unsigned char *pl, int pn) {
    char *m = unseal(pl, pn);
    if (!m) return; /* 코드를 모르는 쪽이 보낸 것 · 깨진 것은 버림 */
    char *t = peer_jstr(m, "t");
    if (t && ROLE == 1 && !strcmp(t, "o")) { /* 방장: 참가자의 연결 정보 → 답 */
        char *g = peer_jstr(m, "g"), *cs = peer_jstr(m, "s");
        if (g && cs && strlen(g) < 24) {
            int hi = -1;
            for (int i = 0; i < NHP; i++)
                if (!strcmp(HPS[i].gid, g)) hi = i;
            char gt[128];
            snprintf(gt, sizeof gt, "%s/g/%s", TOPIC, g);
            /* 같은 것을 또 보냄 = 답을 못 받음 → 다시 */
            if (hi >= 0) {
                if (HPS[hi].ans) rlPublish(gt, HPS[hi].ans, HPS[hi].an);
            } else {
                int kind, slot;
                uint32_t gm;
                unsigned pn2;
                char *sdp = sdpUnpack(cs, &kind, &slot, &gm, &pn2);
                const char *why = !sdp                                      ? NULL
                                  : gm != (uint32_t)strtoul(GAME, NULL, 16) ? "game"
                                  : NMEM + NHP >= MAXP                      ? "full"
                                                                            : NULL;
                if (sdp && why) {
                    char *d = fmtS("{\"t\":\"d\",\"why\":\"%s\"}", why);
                    relaySend(gt, d);
                    free(d);
                } else if (sdp && NHP < 16) {
                    int r = lm_rtc_new(0, LM_STUN);
                    if (r > 0 && lm_rtc_remote(r, sdp)) {
                        memset(&HPS[NHP], 0, sizeof(HP));
                        snprintf(HPS[NHP].gid, 24, "%s", g);
                        HPS[NHP].rtc = r;
                        HPS[NHP].t0 = peer_ms();
                        NHP++;
                        char ks[24], kj[32];
                        snprintf(ks, sizeof ks, "%.3s-%.3s", g, g + 3);
                        snprintf(kj, sizeof kj, "\"%s\"", ks);
                        qpush("knock", 0, kj);
                    } /* 누가 들어오려 함 → receive 에 ["knock", 0, "답신 코드"] · lm.accept 로 허락 */
                    else if (r > 0)
                        lm_rtc_close(r);
                }
                free(sdp);
            }
        }
        free(g);
        free(cs);
    } else if (t && ROLE == 2 && GRTC && !strcmp(t, "a") && !GANS) { /* 참가자: 방장의 답 */
        char *cs = peer_jstr(m, "s");
        int kind, slot;
        uint32_t gm;
        unsigned pn2;
        char *sdp = cs ? sdpUnpack(cs, &kind, &slot, &gm, &pn2) : NULL;
        if (sdp && lm_rtc_remote(GRTC, sdp)) {
            GANS = 1;
            PIN = pn2;
        }
        free(sdp);
        free(cs);
    } else if (t && ROLE == 2 && !strcmp(t, "d")) {
        char *w = peer_jstr(m, "why");
        snprintf(DENY, sizeof DENY, "%s", w ? w : "?");
        free(w);
        GST = 3;
    }
    free(t);
    free(m);
}

static void hpPump(void) { /* 방장: 중계로 온 참가자의 답을 보내고 · 열리면 참가자 연결로 */
    if (!NRL && !NHP) return;
    rlPump();
    long long now = peer_ms();
    for (int i = 0; i < NHP; i++) {
        HP *h = &HPS[i];
        if (!h->ans && h->ok) { /* 방장이 허락한 뒤에만 답함 */
            char buf[8192];
            int r = lm_rtc_local(h->rtc, buf, sizeof buf);
            if (r > 0) {
                buf[r < (int)sizeof buf ? r : (int)sizeof buf - 1] = 0;
                char *code = sdpPack(buf, 2, 0);
                if (code) {
                    char *j = fmtS("{\"t\":\"a\",\"s\":\"%s\"}", code);
                    h->ans = seal(j, &h->an);
                    free(j);
                    free(code);
                    char gt[128];
                    snprintf(gt, sizeof gt, "%s/g/%s", TOPIC, h->gid);
                    rlPublish(gt, h->ans, h->an);
                }
            }
        }
        int s = lm_rtc_state(h->rtc);
        if (s == 1 && NG < LM_MAXP + 8) {
            G[NG].id = 0;
            G[NG].link = -h->rtc;
            G[NG].hello = 0;
            G[NG].t0 = now;
            NG++;
            free(h->ans);
            HPS[i--] = HPS[--NHP];
            continue;
        }
        /* 허락을 5분 · 이어지기를 1분 기다림 */
        if (s >= 2 || s < 0 || now - h->t0 > (h->ok ? 60000 : 300000)) {
            lm_rtc_close(h->rtc);
            free(h->ans);
            HPS[i--] = HPS[--NHP];
        }
    }
}

static void gcPump(
    void) { /* 참가자 (코드): 내 연결 정보를 방장 주제에 (답이 올 때까지 3초마다) · 이어지면 중계를 닫음 */
    if (!GRTC) return;
    if (GST >= 1) {
        rlDrop();
        return;
    }
    rlPump();
    if (!GOFFER) {
        char buf[8192];
        int r = lm_rtc_local(GRTC, buf, sizeof buf);
        if (r > 0) {
            buf[r < (int)sizeof buf ? r : (int)sizeof buf - 1] = 0;
            char *code = sdpPack(buf, 1, 0);
            if (code) {
                char *j = fmtS("{\"t\":\"o\",\"g\":\"%s\",\"s\":\"%s\"}", GID, code);
                GOFFER = seal(j, &GOFN);
                free(j);
                free(code);
            }
        }
    }
    long long now = peer_ms();
    if (GOFFER && !GANS && rlReady() && now - GSENT > 3000) {
        char ht[96];
        snprintf(ht, sizeof ht, "%s/h", TOPIC);
        rlPublish(ht, GOFFER, GOFN);
        GSENT = now;
    }
}
