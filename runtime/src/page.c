/* PageJaw — 웹페이지 만들기 (Use PageJaw call pj;) · 엔진 내장
 *   run{} 안에서 위에서 아래로 쌓음: pj.addTitle("id", "글") · addText · addImage("id", "그림.png", 너비) ·
 *     addLink("id", "글", "주소")
 *     addButton("id", "글") (식 pj.isClicked("id") = 눌렸으면 1 · 읽으면 지움) · addSpace(높이 px) · addCanvas("id",
 *       [너비, 높이]) = 게임 화면 칸
 *     setText("id", "글") · setColor("id", "#색") · removeItem("id") · clearPage() · setPageTitle("탭 제목") ·
 *       setPageColor("#배경", "#글자") · scrollTo("id")
 *   EXE · Dev. ▶ = render.c 가 창 안에 같은 배치로 그림 (휠 · 끌기 스크롤) · HTML · APK = wasm/jbw/ 가 진짜 HTML 요소로
 *     (글자 선택 · 복사 · 브라우저 스크롤)
 *   블록이 하나라도 있으면 페이지 모드 — 게임 화면은 addCanvas 칸 안에만 (없으면 게임 화면 없음) */
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

static PgItem *PG;
static int NPG, CAPPG;
static char PG_BG[16] = "#ffffff", PG_FG[16] = "#1f2328", *PG_TITLE_S;
static volatile int PG_SEQ, PG_SCROLL_SEQ;
static char *PG_SCROLL_ID;
static pthread_mutex_t PGM = PTHREAD_MUTEX_INITIALIZER;

void pg_lock(void) { pthread_mutex_lock(&PGM); }

void pg_unlock(void) { pthread_mutex_unlock(&PGM); }

int pg_on(void) { return NPG > 0; }

int pg_seq(void) { return PG_SEQ; }

PgItem *pg_items(int *n) {
    *n = NPG;
    return PG;
}

const char *pg_bg(void) { return PG_BG; }

const char *pg_fg(void) { return PG_FG; }

const char *pg_title(void) { return PG_TITLE_S; }

const char *pg_scroll_req(int *seq) {
    *seq = PG_SCROLL_SEQ;
    return PG_SCROLL_ID;
}

int pg_canvas(int *w, int *h) {
    for (int i = 0; i < NPG; i++)
        if (PG[i].k == PG_CANVAS) {
            *w = PG[i].w;
            *h = PG[i].h;
            return 1;
        }
    return 0;
}

static int find(const char *id) {
    for (int i = 0; i < NPG; i++)
        if (PG[i].id && !strcmp(PG[i].id, id)) return i;
    return -1;
}

static void itFree(PgItem *it) {
    free(it->id);
    free(it->text);
    free(it->url);
    free(it->color);
}

static int colorOk(const char *c) {
    size_t n = strlen(c);
    if (c[0] != '#' || (n != 4 && n != 7)) return 0;
    for (size_t i = 1; i < n; i++)
        if (!strchr("0123456789abcdefABCDEF", c[i])) return 0;
    return 1;
}

#ifdef JB_WASM
/* 페이지 전체 (JSON) — wasm/jbw/ 가 HTML 요소로 */
__attribute__((import_module("jbw"), import_name("page_set"))) void jbw_page_set(const char *json);

static void push(void) {
    Value all = v_list(1);
    Value hd = v_list(1);
    list_push(hd.u.l, v_str(PG_BG));
    list_push(hd.u.l, v_str(PG_FG));
    list_push(hd.u.l, v_str(PG_TITLE_S ? PG_TITLE_S : ""));
    list_push(hd.u.l, v_str(PG_SCROLL_ID ? PG_SCROLL_ID : ""));
    list_push(hd.u.l, v_num(PG_SCROLL_SEQ));
    list_push(all.u.l, hd);
    for (int i = 0; i < NPG; i++) {
        PgItem *it = &PG[i];
        Value e = v_list(1);
        list_push(e.u.l, v_num(it->k));
        list_push(e.u.l, v_str(it->id ? it->id : ""));
        list_push(e.u.l, v_str(it->text ? it->text : ""));
        list_push(e.u.l, v_str(it->url ? it->url : ""));
        list_push(e.u.l, v_str(it->color ? it->color : ""));
        list_push(e.u.l, v_num(it->w));
        list_push(e.u.l, v_num(it->h));
        list_push(all.u.l, e);
    }
    char *j = json_of(all);
    v_free(&all);
    jbw_page_set(j);
    free(j);
}

__attribute__((export_name("jbw_page_click"))) void jbw_page_click(const char *id) { pg_click(id); }
#else
static void push(void) {}
#endif

static volatile double PG_VX, PG_VY; /* 지금 보는 자리: 처음 (맨 위 · 왼쪽) = 0, 0 · 한 화면 (창 너비 · 높이) = 1 */
static volatile int PG_PX, PG_PY; /* 페이지 좌표 (pcd · 정수 px · 페이지 맨 위 · 왼쪽 = 0) — 보는 곳의 왼쪽 위 */

/* 그리는 쪽이 부름 (잠그지 않음) */
void pg_view_set(double x, double y, int px, int py) {
    PG_VX = x;
    PG_VY = y;
    PG_PX = px;
    PG_PY = py;
}

double pg_view(int axis) { return axis == 0 ? PG_VX : axis == 1 ? PG_VY : axis == 2 ? PG_PX : PG_PY; }
#ifdef JB_WASM
__attribute__((export_name("jbw_page_view"))) void jbw_page_view(double x, double y, int px, int py) {
    pg_view_set(x, y, px, py);
}
#endif
void pg_click(const char *id) {
    pg_lock();
    int i = find(id);
    if (i >= 0 && PG[i].k == PG_BUTTON) PG[i].clicks++;
    pg_unlock();
}

#define PRT(...) \
    do { \
        pg_unlock(); \
        RT(c, __VA_ARGS__); \
    } while (0) /* 잠근 채로 오류를 내지 않게 */

static PgItem *add(Node *c, int k, char *id) {
    if (id) {
        if (!*id) PRT("PageJaw 의 id 가 비었습니다");
        if (find(id) >= 0) PRT("PageJaw 에 이미 '%s' 이(가) 있습니다 — 다른 id 를 쓰거나 setText 로 바꾸십시오", id);
    }
    if (k == PG_CANVAS)
        for (int i = 0; i < NPG; i++)
            if (PG[i].k == PG_CANVAS) PRT("게임 화면 칸 (addCanvas) 은 페이지에 하나만 둡니다 (이미 '%s')", PG[i].id);
    if (NPG == CAPPG) {
        CAPPG = CAPPG ? CAPPG * 2 : 16;
        PG = jb_realloc(PG, sizeof(PgItem) * CAPPG);
    }
    PgItem *it = &PG[NPG++];
    memset(it, 0, sizeof *it);
    it->k = k;
    it->id = id;
    return it;
}

static int needItem(Node *c, const char *id) {
    int i = find(id);
    if (i < 0) PRT("PageJaw 에 '%s' 이(가) 없습니다", id);
    return i;
}

int page_stmt(Node *c, Env *env, int *st) {
    (void)st;
    const char *n = c->name;
    int a = c->args.n;
    /* 값은 잠그기 전에 모두 셈 (식이 오류를 내도 잠금이 남지 않게) */
    char *s[3] = {NULL, NULL, NULL};
    Value v = v_num(0);
    int num = !strcmp(n, "addSpace") ? 0 : !strcmp(n, "addImage") ? 2 : !strcmp(n, "addCanvas") ? 1 : -1;
    for (int i = 0; i < a && i < 3; i++) {
        if (i == num) v = ev(c->args.v[i], env);
        else s[i] = evs(c->args.v[i], env);
    }
    if (!strcmp(n, "setColor") && !colorOk(s[1])) RT(c, "색은 \"#rgb\" 나 \"#rrggbb\" 입니다 (받은 값: \"%s\")", s[1]);
    if (!strcmp(n, "setPageColor") && (!colorOk(s[0]) || !colorOk(s[1]))) RT(c, "색은 \"#rgb\" 나 \"#rrggbb\" 입니다");
    int cw = 0, ch = 0;
    if (!strcmp(n, "addCanvas")) {
        if (v.k == V_MAT && v.u.m->r * v.u.m->c >= 2) {
            cw = (int)v.u.m->d[0];
            ch = (int)v.u.m->d[1];
        } else if (v.k == V_LIST && v.u.l->n >= 2 && v.u.l->items[0].k == V_NUM && v.u.l->items[1].k == V_NUM) {
            cw = (int)v.u.l->items[0].u.n;
            ch = (int)v.u.l->items[1].u.n;
        } else RT(c, "addCanvas 의 둘째 값은 [너비, 높이] 입니다");
        if (cw < 16 || ch < 16 || cw > 4096 || ch > 4096)
            RT(c, "addCanvas 크기는 16 ~ 4096 px 입니다 (받은 값: [%d, %d])", cw, ch);
    }
    pg_lock();
    if (!strcmp(n, "addTitle") || !strcmp(n, "addText") || !strcmp(n, "addButton")) {
        PgItem *it = add(c, !strcmp(n, "addTitle") ? PG_TITLE : !strcmp(n, "addText") ? PG_TEXT : PG_BUTTON, s[0]);
        s[0] = NULL;
        it->text = s[1];
        s[1] = NULL;
    } else if (!strcmp(n, "addLink")) {
        PgItem *it = add(c, PG_LINK, s[0]);
        s[0] = NULL;
        it->text = s[1];
        it->url = s[2];
        s[1] = s[2] = NULL;
    } else if (!strcmp(n, "addImage")) {
        PgItem *it = add(c, PG_IMAGE, s[0]);
        s[0] = NULL;
        it->url = s[1];
        s[1] = NULL;
        it->w = v.k == V_NUM && v.u.n > 0 ? (int)v.u.n : 0;
    } else if (!strcmp(n, "addSpace")) {
        PgItem *it = add(c, PG_SPACE, NULL);
        it->h = v.k == V_NUM && v.u.n > 0 ? (int)v.u.n : 0;
        if (it->h > 4000) it->h = 4000;
    } else if (!strcmp(n, "addCanvas")) {
        PgItem *it = add(c, PG_CANVAS, s[0]);
        s[0] = NULL;
        it->w = cw;
        it->h = ch;
    } else if (!strcmp(n, "setText")) {
        int i = needItem(c, s[0]);
        free(PG[i].text);
        PG[i].text = s[1];
        s[1] = NULL;
    } else if (!strcmp(n, "setColor")) {
        int i = needItem(c, s[0]);
        free(PG[i].color);
        PG[i].color = s[1];
        s[1] = NULL;
    } else if (!strcmp(n, "removeItem")) {
        int i = find(s[0]);
        if (i >= 0) {
            itFree(&PG[i]);
            memmove(PG + i, PG + i + 1, sizeof(PgItem) * (NPG - i - 1));
            NPG--;
        }
    } else if (!strcmp(n, "clearPage")) {
        for (int i = 0; i < NPG; i++) itFree(&PG[i]);
        NPG = 0;
    } else if (!strcmp(n, "setPageTitle")) {
        free(PG_TITLE_S);
        PG_TITLE_S = s[0];
        s[0] = NULL;
    } else if (!strcmp(n, "setPageColor")) {
        snprintf(PG_BG, sizeof PG_BG, "%s", s[0]);
        snprintf(PG_FG, sizeof PG_FG, "%s", s[1]);
    } else if (!strcmp(n, "scrollTo")) {
        needItem(c, s[0]);
        free(PG_SCROLL_ID);
        PG_SCROLL_ID = s[0];
        s[0] = NULL;
        PG_SCROLL_SEQ++;
    } else {
        pg_unlock();
        for (int i = 0; i < 3; i++) free(s[i]);
        v_free(&v);
        return 0;
    }
    PG_SEQ++;
    pg_unlock();
    if (NPG) rd_open(); /* 페이지가 있으면 창 (HTML 은 페이지) 을 엶 — run 이 끝나도 창을 닫을 때까지 */
    for (int i = 0; i < 3; i++) free(s[i]);
    v_free(&v);
    push();
    return 1;
}

Value page_query(Node *e, Env *env) { /* 식: isClicked("id") */
    char *id = evs(e->args.v[0], env);
    pg_lock();
    int i = find(id), r = 0;
    if (i >= 0 && PG[i].clicks > 0) {
        PG[i].clicks--;
        r = 1;
    }
    pg_unlock();
    free(id);
    return v_num(r);
}
