/* Canvas 입력칸 — can.setInputBox([x, y], [w, h], "id", "안내 글", #색) · setInputMode · setInputMax · setInputText ·
 *   focusInput
 *   값: can.input.id.text (완성된 글자) · can.input.id.done (Enter → 1 · 읽으면 0) · can.FocusedInput (지금 고른 칸 id)
 *   칸 = UI 층 사각형 오브젝트 (o->inb) — 글 · 커서 · 선택은 여기서 · 그리기 · 줄 나눔은 render (r01 inbDraw · rd_inb_hit)
 *   고르기: 칸을 누름 · 빈 곳을 누르거나 Esc = 풂 · Tab = 다음 칸 (만든 순서) · 고른 동안 isKeyInput 은 글자 키에 0
 *     (r10 in_key)
 *   EXE: SDL 글자 입력 (r10) · HTML: wasm/jbw/ 의 숨은 글자 칸을 칸 자리로 옮겨 내용 · 선택을 받음 (gfx_inb_web) */
#ifdef JB_WASM
__attribute__((import_module("jbw"), import_name("inb_set"))) void jbw_inb_set(int on, const char *text, int s0, int s1,
                                                                               int mode, int max, double x, double y,
                                                                               double w, double h);
#endif
static InBox **INBS;
static int nINB, capINB, INB_ORD;
static InBox *INB_F;
static int INB_DRAG;
static const char *INB_MODES[] = {"text", "number", "password", "multi"};

/* 바이트 n 까지 글자 수 */
static int u8n(const char *s, int n) {
    int k = 0;
    for (int i = 0; i < n && s[i]; i++)
        if (((unsigned char)s[i] & 0xC0) != 0x80) k++;
    return k;
}

/* 글자 k 개 = 바이트 */
static int u8b(const char *s, int k) {
    int i = 0;
    while (s[i] && k > 0) {
        i++;
        while (s[i] && ((unsigned char)s[i] & 0xC0) == 0x80) i++;
        k--;
    }
    return i;
}

static int u8pv(const char *s, int i) {
    if (i <= 0) return 0;
    i--;
    while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--;
    return i;
}

static int u8nx(const char *s, int i) {
    if (!s[i]) return i;
    i++;
    while (s[i] && ((unsigned char)s[i] & 0xC0) == 0x80) i++;
    return i;
}

static int inbLive(InBox *b) { return b && b->o && b->o->inb == b && live(b->o) && !b->o->off && b->o->alpha != 0; }

static void inbWeb(void) { /* HTML: 숨은 글자 칸을 고른 칸에 맞춤 (EXE 는 아무것도 안 함) */
#ifdef JB_WASM
    InBox *b = INB_F;
    if (!b || !inbLive(b)) {
        jbw_inb_set(0, NULL, 0, 0, 0, 0, 0, 0, 0, 0);
        return;
    }
    Obj *o = b->o;
    int a = b->anc < b->cur ? b->anc : b->cur, z = b->anc < b->cur ? b->cur : b->anc;
    double x, y, k;
    rd_units_win(o->pos[0], o->pos[1], &x, &y, &k); /* 창 (CSS) 좌표 */
    jbw_inb_set(1, b->t, u8n(b->t, a), u8n(b->t, z), b->mode, b->max, x, y, fabs(o->scale[0]) * k,
                fabs(o->scale[1]) * k);
#endif
}

static void inbFocus(InBox *b) {
    if (b && !inbLive(b)) b = NULL;
    if (b == INB_F) return;
    if (INB_F) {
        free(INB_F->comp);
        INB_F->comp = NULL;
    }
    INB_F = b;
    INB_DRAG = 0;
    if (b) {
        b->cur = b->anc = (int)strlen(b->t);
        b->blink = perf_now();
    }
    inbWeb();
    redraw();
}

InBox *gfx_inb_focus(void) {
    if (INB_F && !inbLive(INB_F)) {
        INB_F = NULL;
        inbWeb();
    }
    return INB_F;
}

static void inbGone(Obj *o) { /* 오브젝트를 놓을 때 (gfx_reap) */
    InBox *b = o->inb;
    if (!b) return;
    for (int i = 0; i < nINB; i++)
        if (INBS[i] == b) {
            INBS[i] = INBS[--nINB];
            break;
        }
    if (INB_F == b) {
        INB_F = NULL;
        inbWeb();
    }
    free(b->t);
    free(b->comp);
    free(b->ph);
    free(b);
    o->inb = NULL;
}

/* 글을 넣음 — 고른 것을 지우고 종류에 맞는 글자만 · 최대 길이까지 */
static void inbDelSel(InBox *b) {
    int a = b->anc < b->cur ? b->anc : b->cur, z = b->anc < b->cur ? b->cur : b->anc;
    if (a == z) return;
    memmove(b->t + a, b->t + z, strlen(b->t + z) + 1);
    b->cur = b->anc = a;
}

static void inbIns(InBox *b, const char *s) {
    inbDelSel(b);
    size_t n = strlen(s);
    char *f = jb_alloc(n + 1);
    int k = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch == '\r') continue;
        /* number: 숫자 · - · . 만 */
        if (b->mode == 1) {
            if ((ch >= '0' && ch <= '9') || ch == '-' || ch == '.') f[k++] = (char)ch;
            continue;
        }
        if (ch == '\n' || ch == '\t') {
            f[k++] = b->mode == 3 && ch == '\n' ? '\n' : ' ';
            continue;
        }
        if (ch < 32) continue;
        f[k++] = (char)ch;
    }
    f[k] = 0;
    /* 넘는 글은 버림 */
    if (b->max > 0) {
        int room = b->max - u8n(b->t, (int)strlen(b->t));
        if (room <= 0) {
            free(f);
            return;
        }
        int cut = u8b(f, room);
        f[cut] = 0;
        k = cut;
    }
    if (k) {
        size_t L = strlen(b->t);
        char *t = jb_alloc(L + k + 1);
        memcpy(t, b->t, b->cur);
        memcpy(t + b->cur, f, k);
        memcpy(t + b->cur + k, b->t + b->cur, L - b->cur + 1);
        free(b->t);
        b->t = t;
        b->cur += k;
        b->anc = b->cur;
    }
    free(f);
    b->blink = perf_now();
    redraw();
}

static void inbSetText(InBox *b, const char *s) {
    free(b->t);
    b->t = jb_strdup("");
    b->cur = b->anc = 0;
    free(b->comp);
    b->comp = NULL;
    int m = b->max;
    inbIns(b, s);
    b->max = m;
    b->done = 0;
    if (b == INB_F) inbWeb();
}

static int lineStart(const char *t, int i) {
    while (i > 0 && t[i - 1] != '\n') i--;
    return i;
}

static int lineEnd(const char *t, int i) {
    while (t[i] && t[i] != '\n') i++;
    return i;
}

extern int rd_inb_vmove(InBox *b, int dir); /* multi: 화면에 보이는 (나눈) 줄로 위 · 아래 — render */
extern int rd_inb_hit(InBox *b, double ux, double uy); /* 누른 자리 → 바이트 자리 — render */

int gfx_inb_key(int key, int ctl, int shift) {
    InBox *b = gfx_inb_focus();
    if (!b) return 0;
    int L = (int)strlen(b->t), a = b->anc < b->cur ? b->anc : b->cur, z = b->anc < b->cur ? b->cur : b->anc,
        sel = a != z;
    b->blink = perf_now();
    switch (key) {
        case INK_LEFT:
        case INK_RIGHT:
        case INK_HOME:
        case INK_END:
        case INK_UP:
        case INK_DOWN: {
            int c = b->cur;
            if (!shift && sel && (key == INK_LEFT || key == INK_RIGHT)) c = key == INK_LEFT ? a : z;
            else if (key == INK_LEFT) {
                c = u8pv(b->t, c);
                if (ctl) {
                    while (c > 0 && b->t[c - 1] == ' ') c--;
                    while (c > 0 && b->t[c - 1] != ' ' && b->t[c - 1] != '\n') c = u8pv(b->t, c);
                }
            } else if (key == INK_RIGHT) {
                c = u8nx(b->t, c);
                if (ctl) {
                    while (c < L && b->t[c] != ' ' && b->t[c] != '\n') c = u8nx(b->t, c);
                    while (c < L && b->t[c] == ' ') c++;
                }
            } else if (key == INK_HOME) c = ctl || b->mode != 3 ? (ctl ? 0 : lineStart(b->t, c)) : lineStart(b->t, c);
            else if (key == INK_END) c = ctl ? L : lineEnd(b->t, c);
            else if (b->mode == 3) c = rd_inb_vmove(b, key == INK_UP ? -1 : 1);
            else c = key == INK_UP ? 0 : L;
            b->cur = c;
            if (!shift) b->anc = c;
            break;
        }
        case INK_BS:
            if (sel) inbDelSel(b);
            else if (b->cur > 0) {
                b->anc = u8pv(b->t, b->cur);
                inbDelSel(b);
            }
            break;
        case INK_DEL:
            if (sel) inbDelSel(b);
            else if (b->cur < L) {
                b->anc = u8nx(b->t, b->cur);
                inbDelSel(b);
            }
            break;
        case INK_ENTER:
            if (b->mode == 3 && !ctl) inbIns(b, "\n");
            else b->done = 1;
            break;
        case INK_TAB: { /* 다음 칸 (만든 순서 · 끝이면 처음) · Shift = 앞 칸 */
            InBox *nx = NULL, *wr = NULL;
            for (int i = 0; i < nINB; i++) {
                InBox *q = INBS[i];
                if (q == b || !inbLive(q)) continue;
                if (!shift) {
                    if (q->ord > b->ord && (!nx || q->ord < nx->ord)) nx = q;
                    if (!wr || q->ord < wr->ord) wr = q;
                } else {
                    if (q->ord < b->ord && (!nx || q->ord > nx->ord)) nx = q;
                    if (!wr || q->ord > wr->ord) wr = q;
                }
            }
            if (nx || wr) inbFocus(nx ? nx : wr);
            return 1;
        }
        case INK_ESC: inbFocus(NULL); return 1;
        case INK_A:
            if (ctl) {
                b->anc = 0;
                b->cur = L;
            }
            break;
        case INK_C:
        case INK_X:
            /* 비밀번호는 복사 안 함 */
            if (ctl && sel && b->mode != 2) {
                extern int jb_clip_set(const char *s);
                char *t = jb_strndup(b->t + a, z - a);
                jb_clip_set(t);
                free(t);
                if (key == INK_X) inbDelSel(b);
            }
            break;
        case INK_V:
            if (ctl) {
                extern char *jb_clip_get(Env * env, Node * c, int *st);
                int st;
                char *t = jb_clip_get(NULL, NULL, &st);
                if (t) {
                    inbIns(b, t);
                    free(t);
                }
            }
            break;
        default: return 0;
    }
    redraw();
    return 1;
}

void gfx_inb_text(const char *s) {
    InBox *b = gfx_inb_focus();
    if (!b || !s) return;
    free(b->comp);
    b->comp = NULL;
    inbIns(b, s);
}

void gfx_inb_comp(const char *s) {
    InBox *b = gfx_inb_focus();
    if (!b) return;
    free(b->comp);
    b->comp = s && *s ? jb_strdup(s) : NULL;
    b->blink = perf_now();
    redraw();
}

/* 누르면 그 칸을 고르고 커서를 그 자리로 · 끌면 고르기 · 칸 밖을 누르면 풂 */
int gfx_inb_ptr(int ph, double ux, double uy) {
    if (ph == 1) {
        if (!INB_DRAG || !gfx_inb_focus()) return 0;
        INB_F->cur = rd_inb_hit(INB_F, ux, uy);
        INB_F->blink = perf_now();
        redraw();
        return 1;
    }
    if (ph == 2) {
        int d = INB_DRAG;
        INB_DRAG = 0;
        return d;
    }
    InBox *hit = NULL;
    int hl = -(1 << 30);
    for (int i = 0; i < nINB; i++) {
        InBox *q = INBS[i];
        if (!inbLive(q)) continue;
        Obj *o = q->o;
        double x = o->ui ? ux : ux, y = o->ui ? uy : uy; /* 칸은 UI 층 (화면 단위) */
        if (!inObj(o, x, y)) continue;
        int ly = o->hasLayer ? o->layer : 0;
        if (!hit || ly >= hl) {
            hit = q;
            hl = ly;
        }
    }
    if (!hit) {
        if (INB_F) inbFocus(NULL);
        return 0;
    }
    if (hit != INB_F) inbFocus(hit);
    hit->cur = hit->anc = rd_inb_hit(hit, ux, uy);
    hit->blink = perf_now();
    INB_DRAG = 1;
    inbWeb();
    redraw();
    return 1;
}

/* HTML: 숨은 글자 칸이 내용을 들고 있음 — 바뀔 때마다 통째로 (s0 · s1 = 글자 수 자리 · comp = 조합 중) */
void gfx_inb_web(const char *t, int s0, int s1,
                 const char *comp) { /* HTML: 숨은 칸의 내용 (조합 중 글자는 comp 로 따로) */
    InBox *b = gfx_inb_focus();
    if (!b) return;
    free(b->t);
    b->t = jb_strdup("");
    b->cur = b->anc = 0;
    free(b->comp);
    b->comp = comp && *comp ? jb_strdup(comp) : NULL;
    int m = b->max;
    b->max = 0;
    inbIns(b, t ? t : "");
    b->max = m;
    b->anc = u8b(b->t, s0);
    b->cur = u8b(b->t, s1);
    b->blink = perf_now();
    redraw();
}

void gfx_inb_web_enter(void) {
    InBox *b = gfx_inb_focus();
    if (b) b->done = 1;
}
#ifdef JB_WASM
__attribute__((export_name("jbw_inb_text"))) void jbw_inb_text(const char *t, int s0, int s1, const char *comp) {
    gfx_inb_web(t, s0, s1, comp);
}

__attribute__((export_name("jbw_inb_enter"))) void jbw_inb_enter(void) { gfx_inb_web_enter(); }

/* Tab · Esc (숨은 칸이 받지 못하는 것) */
__attribute__((export_name("jbw_inb_key"))) void jbw_inb_key(int k) { gfx_inb_key(k < 0 ? -k : k, 0, k < 0); }
#endif

/* 명령 (can.) — 우리 것이 아니면 -1 */
static int inbBox(Node *c, Env *env, int k, InBox **out) {
    const char *id = idArg(c, k, env);
    Obj *o = objOn && *id && id[0] != '&' ? obj_get(jb_in(id)) : NULL;
    if (objOn && *id && id[0] != '&' && !o)
        RT(c->args.v[k], "입력칸 '%s' 이(가) 없습니다 (먼저 can.setInputBox(…, \"%s\", …);)", id, id);
    if (!o) o = objOf(id, c);
    if (!o->inb) RT(c->args.v[k], "'%s' 은(는) 입력칸이 아닙니다 (먼저 can.setInputBox(…, \"%s\", …);)", o->id, o->id);
    *out = o->inb;
    return 0;
}

static int inbCall(Node *c, Env *env) {
    const char *n = c->name;
    if (IS("setInputBox")) {
        needObj(c);
        const char *id = idArg(c, 2, env);
        if (!*id) RT(c->args.v[2], "입력칸 id 가 비어 있습니다");
        double pos[2], sc[2];
        char color[8];
        mat12(c->args.v[0], env, pos);
        mat12(c->args.v[1], env, sc);
        char *ph = strArg(c->args.v[3], env);
        colorArg(c->args.v[4], env, color);
        if (!(sc[0] > 0) || !(sc[1] > 0)) RT(c->args.v[1], "입력칸 크기 [가로, 세로] 는 0 보다 커야 합니다");
        Obj *old = obj_get(id);
        if (old && old->inb && live(old)) { /* 같은 칸 — 자리 · 크기 · 색 · 안내 글만 바꿈 (친 글은 그대로) */
            old->pos[0] = pos[0];
            old->pos[1] = pos[1];
            old->scale[0] = sc[0];
            old->scale[1] = sc[1];
            strcpy(old->color, color);
            free(old->inb->ph);
            old->inb->ph = ph;
            if (old == (INB_F ? INB_F->o : NULL)) inbWeb();
            redraw();
            return S_OK;
        }
        Obj *no = obj_new(id, OK_RECT);
        no->pos[0] = pos[0];
        no->pos[1] = pos[1];
        no->scale[0] = sc[0];
        no->scale[1] = sc[1];
        strcpy(no->color, color);
        keepRel(old, no);
        camName(id, c);
        obj_set(no);
        uiTree(no);
        InBox *b = jb_calloc(sizeof(InBox));
        b->t = jb_strdup("");
        b->ph = ph;
        b->ord = ++INB_ORD;
        b->o = no;
        no->inb = b;
        if (nINB == capINB) {
            capINB = capINB ? capINB * 2 : 8;
            INBS = jb_realloc(INBS, sizeof(InBox *) * capINB);
        }
        INBS[nINB++] = b;
        redraw();
        if (!old) born(no, c);
        return S_OK;
    }
    if (IS("setInputMode")) {
        InBox *b;
        inbBox(c, env, 0, &b);
        char *m = strArg(c->args.v[1], env);
        int k = -1;
        for (int i = 0; i < 4; i++)
            if (!strcmp(m, INB_MODES[i])) k = i;
        if (k < 0)
            RT(c->args.v[1], "입력칸 종류는 \"text\" · \"number\" · \"password\" · \"multi\" 입니다 (받은 값: \"%s\")",
               m);
        free(m);
        b->mode = k;
        if (k != 3)
            for (char *p = b->t; *p; p++)
                if (*p == '\n') *p = ' ';
        if (k == 1) {
            char *s = jb_strdup(b->t);
            inbSetText(b, s);
            free(s);
        }
        if (b == INB_F) inbWeb();
        redraw();
        return S_OK;
    }
    if (IS("setInputMax")) {
        InBox *b;
        inbBox(c, env, 0, &b);
        double n = numArg(c->args.v[1], env);
        if (n < 0 || n != floor(n)) RT(c->args.v[1], "최대 길이는 0 (없음) 또는 양의 정수입니다");
        b->max = (int)n;
        if (b->max > 0 && u8n(b->t, (int)strlen(b->t)) > b->max) {
            int cut = u8b(b->t, b->max);
            b->t[cut] = 0;
            if (b->cur > cut) b->cur = cut;
            if (b->anc > cut) b->anc = cut;
        }
        if (b == INB_F) inbWeb();
        redraw();
        return S_OK;
    }
    if (IS("setInputText")) {
        InBox *b;
        inbBox(c, env, 0, &b);
        char *s = strArg(c->args.v[1], env);
        inbSetText(b, s);
        free(s);
        redraw();
        return S_OK;
    }
    if (IS("focusInput")) {
        const char *id = idArg(c, 0, env);
        if (!*id) {
            inbFocus(NULL);
            return S_OK;
        }
        InBox *b;
        inbBox(c, env, 0, &b);
        inbFocus(b);
        return S_OK;
    }
    return -1;
}

/* setText 를 입력칸 id 에 — 글자 크기 · 테두리 · 글자 색 · 자리 · 내용 */
static int inbSetTextCmd(Node *c, Env *env) {
    if (c->args.n != 6) return -1;
    const char *id = idArg(c, 2, env);
    Obj *o = obj_get(id);
    if (!o || !o->inb || !live(o)) return -1;
    double pos[2];
    mat12(c->args.v[0], env, pos);
    char *text = strArg(c->args.v[1], env);
    double size = numArg(c->args.v[3], env);
    int outline = numArg(c->args.v[4], env) != 0;
    char color[8];
    colorArg(c->args.v[5], env, color);
    if (!(size > 0)) RT(c->args.v[3], "폰트 크기는 0 보다 커야 합니다");
    InBox *b = o->inb;
    o->pos[0] = pos[0];
    o->pos[1] = pos[1];
    b->size = size;
    b->outline = outline;
    strcpy(b->tcol, color);
    b->hasCol = 1;
    if (strcmp(b->t, text)) inbSetText(b, text);
    free(text);
    if (b == INB_F) inbWeb();
    redraw();
    return S_OK;
}

static Value sldQuery(Node *e, Env *env);

/* 값: can.input.id.text · done */
Value gfx_inb_query(Node *e, Env *env) {
    if (!strncmp(e->name, "video.", 6)) return gfx_vid_query(e, env);
    if (!strncmp(e->name, "slider.", 7)) return sldQuery(e, env);
    const char *id = idArg(e, 0, env);
    Obj *o = obj_get(id);
    if (!o || !o->inb) RT(e, "'%s' 은(는) 입력칸이 아닙니다 (먼저 can.setInputBox(…, \"%s\", …);)", id, id);
    InBox *b = o->inb;
    if (!strcmp(e->name, "input.done")) {
        int d = b->done;
        b->done = 0;
        return v_num(d);
    }
    return v_str(b->t);
}
