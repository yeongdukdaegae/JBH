// Claude — Claude API (Messages) 를 JB 에서 부르기 (C 라이브러리 · 권한 "network")
//   cl.setKey("sk-ant-…");  또는  if [cl.envKey()] { … }   (EXE: 환경 변수 ANTHROPIC_API_KEY)
//   cl.setSystem("너는 …");        시스템 프롬프트 (선택)
//   cl.ask("질문");                 요청을 걸어 둠 — 기다리지 않음
//   loop [cl.state == 1]{ dis.waitF(1); }   1 = 진행 중 · 2 = 끝남 (cl.text) · -1 = 실패 (cl.error) · 0 = 아직 안 물음
//   · 한 번에 하나: 진행 중에 ask 를 다시 부르면 앞 요청은 버림 · cl.cancel() 로 그만둠
//   · 한 번 묻고 한 번 답함 (대화 기록을 남기지 않음) — 앞의 내용이 필요하면 질문에 같이 넣음
//   · 응답은 stream (SSE) 으로 받아 연결이 오래 조용하지 않게 함 · 화면에는 다 받은 뒤에 한 번에 들어옴
#include "jdh.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------- 설정 ---------- */
static char key[512];
static char model[96] = "claude-opus-5-6";
static char effort[16] = "medium";
static char base[256] = "https://api.anthropic.com";
static int maxTok = 16000;
static char *sysPrompt;

/* ---------- 요청 상태 ---------- */
static int req, state;          /* state: 0 없음 · 1 진행 중 · 2 끝남 · -1 실패 */
static char *text, *err, stopR[40], usedModel[96];
static int inTok, outTok;
static double waited;

/* ---------- 늘어나는 버퍼 ---------- */
typedef struct { char *p; size_t n, cap; } B;
static void bAdd(B *b, const char *s, size_t n) {
    if (b->n + n + 1 > b->cap) { size_t c = b->cap ? b->cap * 2 : 1024; while (c < b->n + n + 1) c *= 2; char *q = realloc(b->p, c); if (!q) return; b->p = q; b->cap = c; }
    memcpy(b->p + b->n, s, n); b->n += n; b->p[b->n] = 0;
}
static void bS(B *b, const char *s) { bAdd(b, s, strlen(s)); }
static void bJ(B *b, const char *s) {   /* JSON 글자 (따옴표 포함) */
    bS(b, "\"");
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        char e[8];
        if (*p == '"') bS(b, "\\\""); else if (*p == '\\') bS(b, "\\\\"); else if (*p == '\n') bS(b, "\\n"); else if (*p == '\r') bS(b, "\\r"); else if (*p == '\t') bS(b, "\\t");
        else if (*p < 0x20) { snprintf(e, sizeof e, "\\u%04x", *p); bS(b, e); } else bAdd(b, (const char *)p, 1);
    }
    bS(b, "\"");
}
static void setStr(char **dst, const char *s) { free(*dst); *dst = s ? strdup(s) : NULL; }

/* ---------- 작은 JSON 읽기 ---------- */
static const char *ws_(const char *p) { while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++; return p; }
static const char *skipVal(const char *p) {   /* 값 하나를 건너뜀 · 잘못되면 NULL */
    p = ws_(p);
    if (*p == '"') { for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++; return *p ? p + 1 : NULL; }
    if (*p == '{' || *p == '[') {
        int d = 0;
        for (; *p; p++) {
            if (*p == '"') { for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++; if (!*p) return NULL; }
            else if (*p == '{' || *p == '[') d++;
            else if ((*p == '}' || *p == ']') && --d == 0) return p + 1;
        }
        return NULL;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']') p++;
    return p;
}
/* 객체 obj 의 key 값 시작 위치 (바로 아래 칸만) · 없으면 NULL */
static const char *jGet(const char *obj, const char *k) {
    const char *p = ws_(obj); if (*p != '{') return NULL; p++;
    size_t kl = strlen(k);
    for (;;) {
        p = ws_(p); if (*p != '"') return NULL;
        const char *ks = p + 1, *ke = skipVal(p); if (!ke) return NULL;
        p = ws_(ke); if (*p != ':') return NULL; p = ws_(p + 1);
        if ((size_t)(ke - 1 - ks) == kl && !memcmp(ks, k, kl)) return p;
        p = skipVal(p); if (!p) return NULL; p = ws_(p);
        if (*p == ',') { p++; continue; } return NULL;
    }
}
static void putU(B *b, unsigned u) {
    char o[4]; int n;
    if (u < 0x80) { o[0] = (char)u; n = 1; } else if (u < 0x800) { o[0] = (char)(0xC0 | u >> 6); o[1] = (char)(0x80 | (u & 63)); n = 2; }
    else if (u < 0x10000) { o[0] = (char)(0xE0 | u >> 12); o[1] = (char)(0x80 | (u >> 6 & 63)); o[2] = (char)(0x80 | (u & 63)); n = 3; }
    else { o[0] = (char)(0xF0 | u >> 18); o[1] = (char)(0x80 | (u >> 12 & 63)); o[2] = (char)(0x80 | (u >> 6 & 63)); o[3] = (char)(0x80 | (u & 63)); n = 4; }
    bAdd(b, o, n);
}
/* p 가 "…" 이면 풀어서 b 에 붙임 · 1 = 글자였음 */
static int jStr(const char *p, B *b) {
    if (!p || *p != '"') return 0;
    for (p++; *p && *p != '"'; p++) {
        if (*p != '\\') { bAdd(b, p, 1); continue; }
        p++;
        switch (*p) {
        case 'n': bS(b, "\n"); break; case 't': bS(b, "\t"); break; case 'r': break; case 'b': case 'f': break;
        case 'u': {
            unsigned u = (unsigned)strtoul((char[]){p[1], p[2], p[3], p[4], 0}, NULL, 16); p += 4;
            if (u >= 0xD800 && u < 0xDC00 && p[1] == '\\' && p[2] == 'u') {
                unsigned l = (unsigned)strtoul((char[]){p[3], p[4], p[5], p[6], 0}, NULL, 16);
                if (l >= 0xDC00 && l < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00); p += 6; }
            }
            putU(b, u); break;
        }
        case 0: return 1;
        default: bAdd(b, p, 1);
        }
    }
    return 1;
}
static void jStrTo(const char *p, char *out, size_t n) { B b = {0}; jStr(p, &b); snprintf(out, n, "%s", b.p ? b.p : ""); free(b.p); }

/* ---------- 응답 풀기 ---------- */
/* HTTP/1.1 chunked 가 풀리지 않은 채로 온 본문 (리눅스 EXE 의 소켓 클라이언트) 이면 풂 */
static char *dechunk(char *s, int *n) {
    const char *p = s; int hex = 0;
    while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) { p++; hex++; }
    if (!hex || p[0] != '\r' || p[1] != '\n') return s;
    B b = {0}; p = s;
    for (;;) {
        char *e; long L = strtol(p, &e, 16); if (e == p) break;
        const char *d = strstr(e, "\r\n"); if (!d) break; d += 2;
        if (L <= 0 || d + L > s + *n) break;
        bAdd(&b, d, (size_t)L); p = d + L; if (p[0] == '\r' && p[1] == '\n') p += 2;
    }
    if (!b.p) return s;
    free(s); *n = (int)b.n; return b.p;
}
static void fail(const char *why) { setStr(&err, why); state = -1; }
static void apiError(const char *obj) {   /* {"type":"error","error":{"type":…,"message":…}} */
    const char *e = jGet(obj, "error"); char ty[64] = "", msg[1024] = "";
    if (e) { jStrTo(jGet(e, "type"), ty, sizeof ty); jStrTo(jGet(e, "message"), msg, sizeof msg); }
    char o[1200]; snprintf(o, sizeof o, "Claude API 오류: %s%s%s", ty[0] ? ty : "알 수 없음", msg[0] ? " — " : "", msg);
    fail(o);
}
static void finish(char *body, int n, int status) {
    body = dechunk(body, &n);
    const char *p = ws_(body);
    if (*p == '{') {   /* stream 이 아닌 JSON — 보통 오류 (400 · 401 · 429 · 529 …) */
        if (jGet(p, "error")) apiError(p);
        else { char o[160]; snprintf(o, sizeof o, "Claude API 가 알 수 없는 답을 했습니다 (HTTP %d)", status); fail(o); }
        free(body); return;
    }
    if (status != 200) { char o[400]; snprintf(o, sizeof o, "Claude API HTTP %d: %.300s", status, body); fail(o); free(body); return; }
    /* SSE: 줄마다 "data: {…}" — 글자 조각을 이어 붙임 */
    B t = {0}; int ended = 0, bad = 0;
    for (char *line = body; line && *line; ) {
        char *nl = strchr(line, '\n'); if (nl) *nl = 0;
        size_t L = strlen(line); if (L && line[L - 1] == '\r') line[--L] = 0;
        if (!strncmp(line, "data:", 5)) {
            const char *d = ws_(line + 5), *ty = jGet(d, "type"); char tn[48] = ""; jStrTo(ty, tn, sizeof tn);
            if (!strcmp(tn, "content_block_delta")) {
                const char *dl = jGet(d, "delta"); char dt[32] = ""; if (dl) jStrTo(jGet(dl, "type"), dt, sizeof dt);
                if (!strcmp(dt, "text_delta")) jStr(jGet(dl, "text"), &t);
            } else if (!strcmp(tn, "message_start")) {
                const char *m = jGet(d, "message"); if (m) { jStrTo(jGet(m, "model"), usedModel, sizeof usedModel); const char *u = jGet(m, "usage"); if (u && jGet(u, "input_tokens")) inTok = atoi(jGet(u, "input_tokens")); }
            } else if (!strcmp(tn, "message_delta")) {
                const char *dl = jGet(d, "delta"); if (dl && jGet(dl, "stop_reason") && *jGet(dl, "stop_reason") == '"') jStrTo(jGet(dl, "stop_reason"), stopR, sizeof stopR);
                const char *u = jGet(d, "usage"); if (u && jGet(u, "output_tokens")) outTok = atoi(jGet(u, "output_tokens"));
            } else if (!strcmp(tn, "message_stop")) ended = 1;
            else if (!strcmp(tn, "error")) { apiError(d); bad = 1; break; }
        }
        line = nl ? nl + 1 : NULL;
    }
    free(body);
    if (bad) { free(t.p); return; }
    setStr(&text, t.p ? t.p : ""); free(t.p);
    if (!strcmp(stopR, "refusal")) { fail("Claude 가 이 요청에는 답하지 않았습니다 (stop_reason: refusal)"); return; }
    if (!ended && !stopR[0]) { fail("응답이 중간에 끊겼습니다 (다시 시도하세요)"); return; }
    state = 2;
}
static void poll(void) {
    if (state != 1 || !req) return;
    int st = jdh_http_status(req);
    if (st == -1) return;
    if (st == 0) {
        jdh_http_close(req); req = 0;
        fail("Claude API 에 접속하지 못했습니다 (인터넷 · 방화벽 · 웹은 네트워크 허락 · 리눅스 EXE 는 30초 넘게 조용하면 끊김)");
        return;
    }
    int n = jdh_http_size(req); char *b = malloc((size_t)n + 1); int g = n > 0 ? jdh_http_read(req, 0, b, n) : 0; b[g > 0 ? g : 0] = 0;
    jdh_http_close(req); req = 0;
    finish(b, g > 0 ? g : 0, st);
}

/* ---------- 명령 ---------- */
JDH_COMMAND(setKey, const char *k) { snprintf(key, sizeof key, "%s", k); }
JDH_FUNCTION(int, envKey, void) {
#if defined(__wasm__)
    return 0;   /* 웹에는 환경 변수가 없음 */
#else
    const char *e = getenv("ANTHROPIC_API_KEY"); if (!e || !*e) return 0;
    snprintf(key, sizeof key, "%s", e); return 1;
#endif
}
JDH_COMMAND(setModel, const char *m) { if (*m) snprintf(model, sizeof model, "%s", m); }
JDH_COMMAND(setEffort, const char *e) {
    if (strcmp(e, "low") && strcmp(e, "medium") && strcmp(e, "high") && strcmp(e, "xhigh") && strcmp(e, "max")) { char o[160]; snprintf(o, sizeof o, "Claude: setEffort 는 \"low\" · \"medium\" · \"high\" · \"xhigh\" · \"max\" 중 하나입니다 (받은 값: \"%s\")", e); jdh_error(o); return; }
    snprintf(effort, sizeof effort, "%s", e);
}
JDH_COMMAND(setMaxTokens, int n) { if (n < 256 || n > 128000) { jdh_error("Claude: setMaxTokens 는 256 ~ 128000 입니다"); return; } maxTok = n; }
JDH_COMMAND(setSystem, const char *s) { setStr(&sysPrompt, *s ? s : NULL); }
JDH_COMMAND(setBase, const char *u) {   /* 시험용 서버 · 사내 중계 서버 — "" = 기본 */
    snprintf(base, sizeof base, "%s", *u ? u : "https://api.anthropic.com");
    size_t L = strlen(base); while (L && base[L - 1] == '/') base[--L] = 0;
}
JDH_COMMAND(cancel, void) { if (req) jdh_http_close(req); req = 0; if (state == 1) state = 0; }
JDH_COMMAND(ask, const char *prompt) {
    if (req) jdh_http_close(req); req = 0;
    setStr(&text, ""); setStr(&err, ""); stopR[0] = usedModel[0] = 0; inTok = outTok = 0; waited = 0;
    if (!key[0]) { fail("API 키가 없습니다 — cl.setKey(\"sk-ant-…\"); 또는 cl.envKey() (환경 변수 ANTHROPIC_API_KEY)"); return; }
    if (!*prompt) { fail("빈 질문입니다"); return; }
    B b = {0};
    char num[32];
    bS(&b, "{\"model\":"); bJ(&b, model);
    snprintf(num, sizeof num, "%d", maxTok); bS(&b, ",\"max_tokens\":"); bS(&b, num);
    bS(&b, ",\"stream\":true,\"thinking\":{\"type\":\"adaptive\"},\"output_config\":{\"effort\":"); bJ(&b, effort); bS(&b, "}");
    bS(&b, ",\"fallbacks\":\"default\"");   /* 안전 분류기가 거절하면 서버가 알맞은 모델로 다시 시도 */
    if (sysPrompt) { bS(&b, ",\"system\":"); bJ(&b, sysPrompt); }
    bS(&b, ",\"messages\":[{\"role\":\"user\",\"content\":"); bJ(&b, prompt); bS(&b, "}]}");
    char url[300]; snprintf(url, sizeof url, "%s/v1/messages", base);
    B h = {0};
    bS(&h, "Content-Type: application/json\nanthropic-version: 2026-10-21\nanthropic-beta: server-side-fallback-2026-07-01\n");
    bS(&h, "anthropic-dangerous-direct-browser-access: true\nAccept: text/event-stream\nx-api-key: "); bS(&h, key);
    req = jdh_http_request("POST", url, h.p, b.p, (int)b.n);
    memset(h.p, 0, h.n); free(h.p); free(b.p);
    if (!req) { fail("요청을 시작하지 못했습니다 (권한 network · 웹은 사용자 허락이 필요)"); return; }
    state = 1;
}
JDH_INIT() {   /* EXE: ANTHROPIC_BASE_URL 이 있으면 그 주소로 (공식 SDK 와 같은 규칙 · 사내 중계 서버 · 시험 서버) */
#if !defined(__wasm__)
    const char *u = getenv("ANTHROPIC_BASE_URL"); if (u && *u) { snprintf(base, sizeof base, "%s", u); size_t L = strlen(base); while (L && base[L - 1] == '/') base[--L] = 0; }
#endif
}
JDH_FRAME(dt) { if (state == 1) { waited += dt; poll(); } }
JDH_STOP() { if (req) jdh_http_close(req); req = 0; memset(key, 0, sizeof key); }

/* ---------- 값 ---------- */
JDH_VALUE(int, state) { poll(); return state; }
JDH_VALUE(const char *, text) { return text ? text : ""; }
JDH_VALUE(const char *, error) { return err ? err : ""; }
JDH_VALUE(const char *, stopReason) { return stopR; }
JDH_VALUE(const char *, model) { return usedModel[0] ? usedModel : model; }
JDH_VALUE(int, inTokens) { return inTok; }
JDH_VALUE(int, outTokens) { return outTok; }
JDH_VALUE(double, seconds) { return waited; }
JDH_VALUE(int, hasKey) { return key[0] != 0; }
