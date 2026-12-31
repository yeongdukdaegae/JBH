/* gt_ops.h — git 명령 (상태 · 커밋 · 올리기 · 원격 저장소)
 * git.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#include "jdh_plugin.h"
#include "jdh_port.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#ifdef _WIN32
#include <windows.h>
#endif

static const JdhHost *H;
static int PANEL, TAB, TIMER;

static const char *T(const char *k) { return jdhTrU(H, "git", k); }

/* ── 상태 ── */
enum { ST_UNKNOWN, ST_NOPROJ, ST_NOGIT, ST_NOREPO, ST_OK };

static int STATE, HAVEGIT = -1;
static char PROJ[4096], ROOT[4096], PREFIX[1024], BRANCH[160], UPSTREAM[200];
static int AHEAD, BEHIND, NOCOMMIT;

typedef struct {
    char *path;
    char x, y;
} GF;

static GF *F;
static int NF;
static char CMSG[2048];
static int CMSGF;
static char INFO[700];
static int INFOERR;
static int SCROLL;

/* ── 화면 줄 (그릴 때 만들고 누를 때 씀) ── */
enum { R_HEAD, R_FILE };

typedef struct {
    int kind, idx, staged, y;
} Row;

static Row RW[4096];
static int NRW;
static int HIT_REFRESH[4], HIT_MORE[4], HIT_INIT[4], HIT_CLONE[4], HIT_RECHECK[4], HIT_MSG[4], HIT_COMMIT[4],
    HIT_PUSH[4], HIT_TUT[4], HIT_BACK[4];
static int TUT; /* 설치 · 적용 안내 화면 */

enum { NLINK = 8 };

static int HIT_LINK[NLINK][4];
static const char *LINKU[NLINK];
static int NLK;
static int rowH, listTop, listBot;

static int inBox(const int *b, int x, int y) {
    return b[2] > 0 && x >= b[0] && y >= b[1] && x < b[0] + b[2] && y < b[1] + b[3];
}

static void box(int *b, int x, int y, int w, int h) {
    b[0] = x;
    b[1] = y;
    b[2] = w;
    b[3] = h;
}

/* ── 차이 탭 ── */
static char *DIFF;
static char DIFFPATH[600];
static int DTOP;

/* ── git 실행 (한 번에 하나 · 차례대로) ── */
typedef void (*Done)(int code, const char *out, void *ud);

typedef struct {
    char *argv[24];
    char cwd[4096];
    Done done;
    void *ud;
    char label[48];
} Job;

static Job Q[48];
static int QH, QN, BUSY;
static void info(int err, const char *fmt, ...);
static void qRun(void);
static void slowStop(void);
static void slowStart(const char *label);
static int SPID, SLOW, SLOWT, CANCELED, HIT_CANCEL[4]; /* 오래 걸리는 원격 작업 (로그인 창을 기다리는 중일 수 있음) */

static void jobDone(int code, const char *out, void *ud) {
    Job *j = (Job *)ud;
    BUSY = 0;
    SPID = 0;
    slowStop();
    if (j->done) j->done(code, out ? out : "", j->ud);
    if (CANCELED) {
        CANCELED = 0;
        info(0, "%s", T("CANCELED"));
    }
    for (int i = 0; j->argv[i]; i++) free(j->argv[i]);
    free(j);
    qRun();
}

static void qRun(void) {
    if (BUSY || !QN) return;
    Job *j = (Job *)malloc(sizeof(Job));
    *j = Q[QH];
    QH = (QH + 1) % 48;
    QN--;
    BUSY = 1;
    slowStart(j->label);
    SPID = H->uSpawn((const char *const *)j->argv, j->cwd, jobDone, j);
    if (!SPID) jobDone(-1, "", j);
}

static void slowTick(void *ud) {
    (void)ud;
    if (SLOWT) {
        H->uTimerStop(SLOWT);
        SLOWT = 0;
    }
    if (BUSY) {
        SLOW = 1;
        info(0, "%s", T("WAITLOGIN"));
    }
}

static void slowStart(const char *label) {
    if (!strcmp(label, "push") || !strcmp(label, "pull") || !strcmp(label, "fetch") || !strcmp(label, "clone"))
        SLOWT = H->uTimer(4000, slowTick, NULL);
}

static void slowStop(void) {
    SLOW = 0;
    if (SLOWT) {
        H->uTimerStop(SLOWT);
        SLOWT = 0;
    }
}

static void gitv(Done done, void *ud, const char *cwd, const char *label, const char *const *args) {
    if (QN >= 48) return;
    Job *j = &Q[(QH + QN) % 48];
    memset(j, 0, sizeof *j);
    QN++;
    int k = 0;
    j->argv[k++] = strdup("git");
    j->argv[k++] = strdup("-c");
    j->argv[k++] = strdup("core.quotePath=false");
    for (int i = 0; args[i] && k < 23; i++) j->argv[k++] = strdup(args[i]);
    j->argv[k] = NULL;
    snprintf(j->cwd, sizeof j->cwd, "%s", cwd && *cwd ? cwd : (H->uConfigDir ? H->uConfigDir() : "."));
    snprintf(j->label, sizeof j->label, "%s", label ? label : "");
    j->done = done;
    j->ud = ud;
    qRun();
}

#define GIT(done, ud, cwd, label, ...) \
    do { \
        const char *a_[] = {__VA_ARGS__, NULL}; \
        gitv(done, ud, cwd, label, a_); \
    } while (0)

static void redraw(void) {
    if (PANEL) H->cvRedraw(PANEL);
}

static void info(int err, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(INFO, sizeof INFO, fmt, ap);
    va_end(ap);
    INFOERR = err;
    redraw();
}

static const char *firstLine(const char *out, char *b, size_t n) { /* 쓸모 있는 첫 줄 (hint: 는 건너뜀) */
    const char *q = out;
    b[0] = 0;
    while (*q) {
        const char *e = strchr(q, '\n');
        size_t L = e ? (size_t)(e - q) : strlen(q);
        while (L && (q[L - 1] == '\r' || q[L - 1] == ' ')) L--;
        if (L && strncmp(q, "hint:", 5)) {
            snprintf(b, n, "%.*s", (int)L, q);
            if (!strncmp(b, "fatal: ", 7) || !strncmp(b, "error: ", 7)) memmove(b, b + 7, strlen(b + 7) + 1);
            return b;
        }
        if (!e) break;
        q = e + 1;
    }
    return b;
}

static void failMsg(const char *what, const char *out) { /* 흔한 실패를 알아듣게 */
    char b[400];
    if (strstr(out, "Please tell me who you are") || strstr(out, "unable to auto-detect email"))
        info(1, "%s", T("IDENT"));
    else if (strstr(out, "could not read Username") || strstr(out, "terminal prompts disabled") ||
             strstr(out, "Authentication failed") || strstr(out, "Permission denied (publickey)"))
        info(1, "%s", T("AUTH"));
    else if (strstr(out, "No configured push destination") || strstr(out, "does not appear to be a git repository") ||
             strstr(out, "no upstream") || strstr(out, "There is no tracking information"))
        info(1, "%s", T("NOUPSTREAM"));
    else if (strstr(out, "CONFLICT") || strstr(out, "Merge conflict")) info(1, "%s", T("CONFLICT"));
    else if (strstr(out, "nothing to commit")) info(0, "%s", T("NOCHANGE"));
    else info(1, T("FAIL"), what, firstLine(out, b, sizeof b));
}

/* ── 상태 읽기 ── */
static void statusRead(void);

static void clearMarks(void) {
    if (JDH_HAS_GITAPI(H)) {
        H->uTreeMark(NULL, 0, NULL);
        H->uStatusSlot("");
    }
}

static void freeFiles(void) {
    for (int i = 0; i < NF; i++) free(F[i].path);
    NF = 0;
}

static char *unq(const char *s, size_t n) { /* "…" 로 감싼 경로 (\" · \\ · \t · \n 만) */
    char *o = (char *)malloc(n + 1);
    size_t k = 0;
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') {
        for (size_t i = 1; i + 1 < n; i++) {
            if (s[i] == '\\' && i + 2 < n) {
                i++;
                o[k++] = s[i] == 't' ? '\t' : s[i] == 'n' ? '\n' : s[i];
            } else o[k++] = s[i];
        }
    } else {
        memcpy(o, s, n);
        k = n;
    }
    o[k] = 0;
    return o;
}

static int isConflict(const GF *f) {
    char x = f->x, y = f->y;
    return (x == 'U' || y == 'U') || (x == 'A' && y == 'A') || (x == 'D' && y == 'D');
}

static void marks(void) {
    if (!JDH_HAS_GITAPI(H)) return;
    H->uTreeMark(NULL, 0, NULL);
    size_t pl = strlen(PREFIX);
    for (int i = 0; i < NF; i++) {
        const GF *f = &F[i];
        if (strncmp(f->path, PREFIX, pl)) continue;
        const char *rel = f->path + pl;
        if (!*rel) continue;
        JdhColor c;
        const char *b;
        if (isConflict(f)) {
            c = RGB(240, 98, 98);
            b = "!";
        } else if (f->x == '?') {
            c = RGB(115, 201, 145);
            b = "U";
        } else if (f->x == 'A') {
            c = RGB(115, 201, 145);
            b = "A";
        } else if (f->x == 'D' || f->y == 'D') continue; /* 지운 파일은 트리에 없음 */
        else {
            c = RGB(226, 192, 110);
            b = "M";
        }
        H->uTreeMark(rel, c, b);
    }
    char s[260];
    if (AHEAD || BEHIND) snprintf(s, sizeof s, "⎇ %s  ↑%d ↓%d", BRANCH, AHEAD, BEHIND);
    else snprintf(s, sizeof s, "⎇ %s", BRANCH);
    H->uStatusSlot(s);
}

static void statusDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0) {
        STATE = ST_NOREPO;
        freeFiles();
        clearMarks();
        redraw();
        return;
    }
    freeFiles();
    BRANCH[0] = UPSTREAM[0] = 0;
    AHEAD = BEHIND = NOCOMMIT = 0;
    for (const char *q = out; *q;) {
        const char *e = strchr(q, '\n');
        size_t L = e ? (size_t)(e - q) : strlen(q);
        if (L && q[L - 1] == '\r') L--;
        /* ## main...origin/main [ahead 1, behind 2] · ## No commits yet on main */
        if (L >= 3 && q[0] == '#' && q[1] == '#') {
            char ln[600];
            snprintf(ln, sizeof ln, "%.*s", (int)L - 3, q + 3);
            if (!strncmp(ln, "No commits yet on ", 18)) {
                snprintf(BRANCH, sizeof BRANCH, "%s", ln + 18);
                NOCOMMIT = 1;
            } else {
                char *dots = strstr(ln, "..."), *br = strstr(ln, " ["), *sp = strchr(ln, ' ');
                if (dots) {
                    *dots = 0;
                    snprintf(BRANCH, sizeof BRANCH, "%s", ln);
                    char *u = dots + 3;
                    char *ue = strchr(u, ' ');
                    snprintf(UPSTREAM, sizeof UPSTREAM, "%.*s", ue ? (int)(ue - u) : (int)strlen(u), u);
                } else snprintf(BRANCH, sizeof BRANCH, "%.*s", sp ? (int)(sp - ln) : (int)strlen(ln), ln);
                if (br) {
                    char *a = strstr(br, "ahead "), *b = strstr(br, "behind ");
                    if (a) AHEAD = atoi(a + 6);
                    if (b) BEHIND = atoi(b + 7);
                }
            }
        } else if (L > 3) {
            GF g;
            g.x = q[0];
            g.y = q[1];
            const char *p = q + 3;
            size_t pn = L - 3;
            /* R · C: 옛 이름 -> 새 이름 */
            const char *ar = NULL;
            for (size_t i = 0; i + 3 < pn; i++)
                if (!memcmp(p + i, " -> ", 4)) ar = p + i;
            if (ar && (g.x == 'R' || g.x == 'C')) {
                pn -= (size_t)(ar + 4 - p);
                p = ar + 4;
            }
            g.path = unq(p, pn);
            F = (GF *)realloc(F, sizeof(GF) * (NF + 1));
            F[NF++] = g;
        }
        if (!e) break;
        q = e + 1;
    }
    STATE = ST_OK;
    marks();
    redraw();
}

static void statusRead(void) {
    if (STATE == ST_OK || STATE == ST_NOREPO)
        GIT(statusDone, NULL, ROOT[0] ? ROOT : PROJ, "status", "status", "--porcelain=v1", "--branch",
            "--untracked-files=all");
}

static void prefixDone(int code, const char *out, void *ud) {
    (void)ud;
    PREFIX[0] = 0;
    if (code == 0) {
        size_t L = strcspn(out, "\r\n");
        snprintf(PREFIX, sizeof PREFIX, "%.*s", (int)L, out);
    }
    STATE = ST_OK;
    statusRead();
}

static void rootDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0) {
        STATE = ST_NOREPO;
        ROOT[0] = 0;
        freeFiles();
        clearMarks();
        redraw();
        return;
    }
    size_t L = strcspn(out, "\r\n");
    snprintf(ROOT, sizeof ROOT, "%.*s", (int)L, out);
    GIT(prefixDone, NULL, PROJ, "rev-parse", "rev-parse", "--show-prefix");
}

static void detect(void);

static void versionDone(int code, const char *out, void *ud) {
    (void)ud;
    HAVEGIT = code == 0 && strstr(out, "git version") != NULL;
    if (!HAVEGIT) {
        STATE = ST_NOGIT;
        clearMarks();
        redraw();
        return;
    }
    detect();
}

static void detect(void) {
    if (!PROJ[0]) {
        STATE = ST_NOPROJ;
        clearMarks();
        redraw();
        return;
    }
    if (HAVEGIT < 0) {
        GIT(versionDone, NULL, NULL, "version", "--version");
        return;
    }
    if (!HAVEGIT) {
        STATE = ST_NOGIT;
        redraw();
        return;
    }
    GIT(rootDone, NULL, PROJ, "rev-parse", "rev-parse", "--show-toplevel");
}

/* ── 동작 ── */
static void afterOp(int code, const char *out, void *ud) { /* 끝나면 상태를 다시 · 실패면 알림 */
    const char *what = (const char *)ud;
    if (code != 0) failMsg(what, out);
    else info(0, T("DONE"), what);
    statusRead();
}

static const char *wd(void) { return ROOT[0] ? ROOT : PROJ; }

static void doFetch(void) {
    info(0, T("RUNNING"), "fetch");
    GIT(afterOp, "fetch", wd(), "fetch", "fetch");
}

static void doPull(void) {
    info(0, T("RUNNING"), "pull");
    GIT(afterOp, "pull", wd(), "pull", "pull", "--no-edit");
}

/* git 은 올릴 것이 없어도 성공 — 무엇이 올라갔는지 · 커밋 안 한 파일이 남았는지 알림 */
static void pushDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0) {
        failMsg("push", out);
        statusRead();
        return;
    }
    int none = strstr(out, "Everything up-to-date") != NULL;
    if (none && NF) info(1, T("PUSHNOCOMMIT"), NF);
    else if (none) info(0, T("PUSHNONE"), BRANCH);
    else if (NF) info(0, T("PUSHEDLEFT"), BRANCH, NF);
    else info(0, T("PUSHED"), BRANCH);
    statusRead();
}

static void doPush(void) {
    info(0, T("RUNNING"), "push");
    if (UPSTREAM[0]) GIT(pushDone, NULL, wd(), "push", "push");
    else GIT(pushDone, NULL, wd(), "push", "push", "-u", "origin", "HEAD");
}

static void stageToggle(int idx, int staged) {
    if (idx < 0 || idx >= NF) return;
    const char *p = F[idx].path;
    if (staged) {
        if (NOCOMMIT) GIT(afterOp, "rm --cached", wd(), "unstage", "rm", "--cached", "-q", "--", p);
        else GIT(afterOp, "restore --staged", wd(), "unstage", "restore", "--staged", "--", p);
    } else GIT(afterOp, "add", wd(), "add", "add", "-A", "--", p);
}

static void commitDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0) {
        failMsg("commit", out);
        statusRead();
        return;
    }
    CMSG[0] = 0;
    char b[300];
    info(0, "%s", firstLine(out, b, sizeof b));
    statusRead();
}

static void addedDone(int code, const char *out, void *ud) { /* 담지 못했으면 커밋하지 않고 그 까닭을 */
    (void)ud;
    if (code != 0) {
        failMsg("add", out);
        statusRead();
        return;
    }
    GIT(commitDone, NULL, wd(), "commit", "commit", "-m", CMSG);
}

/* 빈 폴더 — git 은 파일이 없는 폴더를 담지 않으므로 .gitkeep 을 하나 넣어 폴더 모양이 그대로 올라가게 */
typedef struct {
    int items, depth, made;
} KeepD;

static int keepSkip(const wchar_t *n) { /* 무시하는 폴더 (.gitignore 의 처음 내용과 같음) · 점으로 시작하는 폴더 */
    size_t L = wcslen(n);
    return n[0] == L'.' || !wcscmp(n, L"build") || !wcscmp(n, L"__pycache__") || !wcscmp(n, L"node_modules") ||
           (L > 5 && !wcscmp(n + L - 5, L"_data"));
}

static int keepFn(const wchar_t *name, const wchar_t *full, int dir, void *ud) {
    KeepD *d = (KeepD *)ud;
    if (!wcscmp(name, L".") || !wcscmp(name, L"..")) return 1;
    d->items++;
    if (!dir || keepSkip(name) || d->depth > 40 || d->made > 500) return 1;
    KeepD s = {0, d->depth + 1, d->made};
    jpDirEach(full, keepFn, &s);
    d->made = s.made;
    if (!s.items) {
        size_t L = wcslen(full);
        wchar_t *p = (wchar_t *)malloc((L + 12) * sizeof(wchar_t));
        if (p) {
            wcscpy(p, full);
            wcscat(p, L"/.gitkeep");
            FILE *f = jpOpen(p, "wb");
            if (f) {
                fclose(f);
                d->made++;
            }
            free(p);
        }
    }
    return 1;
}

static int keepEmpty(void) {
    wchar_t *w = jpU2W(PROJ);
    KeepD d = {0, 0, 0};
    if (w) jpDirEach(w, keepFn, &d);
    free(w);
    return d.made;
}

static void commitNow(void *ud) {
    (void)ud;
    GIT(commitDone, NULL, wd(), "commit", "commit", "-m", CMSG);
}

/* .gitkeep 을 못 담아도 고른 파일은 커밋 */
static void keptDone(int code, const char *out, void *ud) {
    (void)code;
    (void)out;
    commitNow(ud);
}

static void doCommit(void) {
    if (STATE != ST_OK) return;
    if (!CMSG[0]) {
        info(0, "%s", T("NOMSG"));
        return;
    }
    int staged = 0;
    for (int i = 0; i < NF; i++)
        if (F[i].x != ' ' && F[i].x != '?') staged++;
    int kept = keepEmpty();
    info(0, T("RUNNING"), "commit");
    if (!staged) GIT(addedDone, NULL, wd(), "add", "add", "-A"); /* 스테이지한 것이 없으면 모두 */
    /* 고른 파일 + 방금 만든 .gitkeep 만 */
    else if (kept) GIT(keptDone, NULL, PROJ, "add", "add", "--", ":(glob)**/.gitkeep");
    else commitNow(NULL);
}

static void initDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0) {
        failMsg("init", out);
        return;
    }
    char p[4200];
    snprintf(p, sizeof p, "%s/.gitignore", PROJ);
    wchar_t *w = jpU2W(p);
    if (w && !jpExists(w)) {
        FILE *f = jpOpen(w, "wb");
        if (f) {
            fputs("# JawBreaker\nbuild/\n*_data/\n__pycache__/\n*.pyc\nnode_modules/\n", f);
            fclose(f);
        }
    }
    free(w);
    info(0, T("DONE"), "init");
    detect();
}

static void doInit(void) {
    if (PROJ[0]) GIT(initDone, NULL, PROJ, "init", "init");
}

static void cloneDone(int code, const char *out, void *ud) {
    char *dir = (char *)ud;
    if (code != 0) failMsg("clone", out);
    else {
        info(0, T("CLONED"), dir);
        if (JDH_HAS_GITAPI(H)) H->uOpenProject(dir);
    }
    free(dir);
}

static char CLONEURL[1200];

static void askCloneDir(const char *t, void *ud) {
    (void)ud;
    if (!t || !*t) return;
    info(0, T("RUNNING"), "clone");
    GIT(cloneDone, strdup(t), NULL, "clone", "clone", "--", CLONEURL, t);
}

static void askCloneUrl(const char *t, void *ud) {
    (void)ud;
    if (!t || !*t) return;
    snprintf(CLONEURL, sizeof CLONEURL, "%s", t);
    const char *e = t + strlen(t);
    while (e > t && (e[-1] == '/' || e[-1] == ' ')) e--;
    const char *s = e;
    while (s > t && s[-1] != '/' && s[-1] != ':') s--;
    char nm[200];
    snprintf(nm, sizeof nm, "%.*s", (int)(e - s), s);
    size_t L = strlen(nm);
    if (L > 4 && !strcmp(nm + L - 4, ".git")) nm[L - 4] = 0;
    char base[4096];
    snprintf(base, sizeof base, "%s", PROJ);
    char *sl = strrchr(base, '/');
    char *bs = strrchr(base, '\\');
    if (bs > sl) sl = bs;
    if (PROJ[0] && sl) *sl = 0;
    else if (H->uConfigDir) snprintf(base, sizeof base, "%s", H->uConfigDir());
    char def[4400];
    snprintf(def, sizeof def, "%s%c%s", base, bs ? '\\' : '/', nm[0] ? nm : "repo");
    H->uAsk(T("ASKDIR"), def, askCloneDir, NULL);
}

static void doClone(void) { H->uAsk(T("ASKURL"), "", askCloneUrl, NULL); }

static void cmdClone(void *ud) {
    (void)ud;
    doClone();
}

static char REMOTEURL[1200];

static void remoteSetDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0) failMsg("remote", out);
    else info(0, "%s", T("REMOTEOK"));
    statusRead();
}

static void remoteAddDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0 && strstr(out, "already exists")) {
        GIT(remoteSetDone, NULL, wd(), "remote", "remote", "set-url", "origin", REMOTEURL);
        return;
    }
    remoteSetDone(code, out, NULL);
}

static void askRemote(const char *t, void *ud) {
    (void)ud;
    if (!t || !*t) return;
    snprintf(REMOTEURL, sizeof REMOTEURL, "%s", t);
    GIT(remoteAddDone, NULL, wd(), "remote", "remote", "add", "origin", REMOTEURL);
}

static char *BRS;
static int NBR;
static char **BRV;

static void pickBranch(int i, void *ud) {
    (void)ud;
    if (i >= 0 && i < NBR) {
        info(0, T("RUNNING"), "switch");
        GIT(afterOp, "switch", wd(), "switch", "switch", BRV[i]);
    }
}

static void branchesDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0) {
        failMsg("branch", out);
        return;
    }
    free(BRS);
    free(BRV);
    BRS = strdup(out);
    NBR = 0;
    BRV = NULL;
    size_t L = strlen(BRS);
    while (L && (BRS[L - 1] == '\n' || BRS[L - 1] == '\r')) BRS[--L] = 0;
    if (!L) return;
    for (char *q = BRS; q && *q;) {
        char *e = strchr(q, '\n');
        if (e) *e = 0;
        size_t n = strlen(q);
        if (n && q[n - 1] == '\r') q[n - 1] = 0;
        BRV = (char **)realloc(BRV, sizeof(char *) * (NBR + 1));
        BRV[NBR++] = q;
        q = e ? e + 1 : NULL;
    }
    H->uMenu(BRS, pickBranch, NULL);
}

static void askBranch(const char *t, void *ud) {
    (void)ud;
    if (!t || !*t) return;
    info(0, T("RUNNING"), "switch -c");
    GIT(afterOp, "switch -c", wd(), "switch", "switch", "-c", t);
}

static char IDNAME[300];

static void askEmail(const char *t, void *ud) {
    (void)ud;
    if (!t || !*t) return;
    GIT(NULL, NULL, wd(), "config", "config", "--global", "user.name", IDNAME);
    GIT(afterOp, "config", wd(), "config", "config", "--global", "user.email", t);
}

static void askName(const char *t, void *ud) {
    (void)ud;
    if (!t || !*t) return;
    snprintf(IDNAME, sizeof IDNAME, "%s", t);
    H->uAsk(T("ASKEMAIL"), "", askEmail, NULL);
}

static void pickMore(int i, void *ud) {
    (void)ud;
    switch (i) {
        case 0: doFetch(); break;
        case 1: doPull(); break;
        case 2: doPush(); break;
        case 3: GIT(branchesDone, NULL, wd(), "branch", "branch", "--format=%(refname:short)"); break;
        case 4: H->uAsk(T("ASKBRANCH"), "", askBranch, NULL); break;
        case 5: H->uAsk(T("ASKREMOTE"), "", askRemote, NULL); break;
        case 6: doClone(); break;
        case 7: H->uAsk(T("ASKNAME"), "", askName, NULL); break;
        case 8:
            HAVEGIT = -1;
            detect();
            break;
        case 9:
            TUT = 1;
            SCROLL = 0;
            H->cvRedraw(PANEL);
            break;
    }
}

/* ── 차이 ── */
static void diffDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0 && code != 1) {
        failMsg("diff", out);
        return;
    }
    free(DIFF);
    DIFF = strdup(*out ? out : T("NODIFF"));
    DTOP = 0;
    H->cvShow(TAB, 1);
    H->cvRedraw(TAB);
}

static void showDiff(int idx, int staged) {
    if (idx < 0 || idx >= NF) return;
    const GF *f = &F[idx];
    snprintf(DIFFPATH, sizeof DIFFPATH, "%s", f->path);
    if (f->x == '?') GIT(diffDone, NULL, wd(), "diff", "diff", "--no-index", "--", "/dev/null", f->path);
    else if (staged) GIT(diffDone, NULL, wd(), "diff", "diff", "--cached", "--", f->path);
    else GIT(diffDone, NULL, wd(), "diff", "--", f->path);
}

static int FMIDX, FMSTAGED;

static void pickRestore(int i, void *ud) {
    (void)ud;
    if (i != 0 || FMIDX < 0 || FMIDX >= NF) return;
    const GF *f = &F[FMIDX];
    if (f->x == '?') return; /* 새 파일은 지우지 않음 (직접) */
    if (f->x == 'A') GIT(afterOp, "restore", wd(), "restore", "rm", "--cached", "--", f->path);
    else GIT(afterOp, "restore", wd(), "restore", "restore", "--source=HEAD", "--staged", "--worktree", "--", f->path);
}

static void pickFile(int i, void *ud) {
    (void)ud;
    if (FMIDX < 0 || FMIDX >= NF) return;
    if (i == 0) showDiff(FMIDX, FMSTAGED);
    else if (i == 1) {
        char p[4700];
        snprintf(p, sizeof p, "%s/%s", wd(), F[FMIDX].path);
        H->uOpen(p);
    } else if (i == 2) stageToggle(FMIDX, FMSTAGED);
    else if (i == 3) H->uMenu(T("RESTOREQ"), pickRestore, NULL);
}

/* ── 그리기 ── */
static JdhColor col(int k) { return H->color(k); }

static JdhColor stCol(const GF *f, int staged) {
    if (isConflict(f)) return RGB(240, 98, 98);
    char c = staged ? f->x : f->y;
    return c == '?' || c == 'A' ? RGB(115, 201, 145) : c == 'D' ? RGB(240, 98, 98) : RGB(226, 192, 110);
}

static void button(JdhCanvas *cv, int *b, int x, int y, const char *t, int primary) {
    int w = H->cvTextW(cv, t, JDH_F_UI) + 20, h = H->cvLineH(cv, JDH_F_UI) + 10;
    H->cvRound(cv, x, y, w, h, 5, primary ? col(JDH_C_ACCENT) : col(JDH_C_PANEL2), JDH_NOCOLOR);
    H->cvText(cv, x + 10, y + 5, t, primary ? RGB(255, 255, 255) : col(JDH_C_TEXT), JDH_F_UI);
    box(b, x, y, w, h);
}

static void openUrl(const char *u) { /* 기본 브라우저로 */
#ifdef _WIN32 /* ShellExecute (Dev. 의 uSpawn 은 작업 묶음 안이라 새로 뜬 브라우저가 같이 닫힐 수 있음) */
    typedef void *(__stdcall * SE)(void *, const char *, const char *, const char *, const char *, int);
    void *m = LoadLibraryA("shell32.dll");
    SE f = m ? (SE)(void *)GetProcAddress(m, "ShellExecuteA") : NULL;
    if (f) f(NULL, "open", u, NULL, NULL, 1);
    return;
#elif defined(__APPLE__)
    const char *a[] = {"open", u, NULL};
#else
    const char *a[] = {"xdg-open", u, NULL};
#endif
#ifndef _WIN32
    H->uSpawn(a, NULL, NULL, NULL);
#endif
}

static int linkText(JdhCanvas *cv, int x, int y, const char *t, const char *url) { /* 밑줄 친 링크 · 누르면 브라우저 */
    int w = H->cvTextW(cv, t, JDH_F_UI), lh = H->cvLineH(cv, JDH_F_UI);
    H->cvText(cv, x, y, t, col(JDH_C_ACCENT), JDH_F_UI);
    H->cvFill(cv, x, y + lh - 1, w, 1, col(JDH_C_ACCENT));
    if (NLK < NLINK) {
        box(HIT_LINK[NLK], x, y, w, lh);
        LINKU[NLK++] = url;
    }
    return w;
}
