/* Git — 공식 플러그인 (기본으로 켜짐) — PC 에 설치된 git 을 뒤에서 실행 (uSpawn) · OS 공통 칸만 써서 Windows · 리눅스 같은 소스
 *   왼쪽 도구 창: 브랜치 · ↑↓ · 바뀐 파일 (스테이지 · 차이) · 커밋 메시지 · ⋯ 메뉴 (Fetch · Pull · Push · 브랜치 · 원격 연결 · 가져오기 · 이름 · 이메일)
 *   프로젝트 트리 색 (uTreeMark) · 상태 줄 칸 (uStatusSlot) · 차이 탭 (cvTab)
 *   로그인 정보는 받지 않음 (Git 의 자격 증명 관리자) · force push · reset --hard · rebase 는 하지 않음
 *   jdh plugin build sdk/plugins/git --all */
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
typedef struct { char *path; char x, y; } GF;
static GF *F; static int NF;
static char CMSG[2048]; static int CMSGF;
static char INFO[700]; static int INFOERR;
static int SCROLL;

/* ── 화면 줄 (그릴 때 만들고 누를 때 씀) ── */
enum { R_HEAD, R_FILE };
typedef struct { int kind, idx, staged, y; } Row;
static Row RW[4096]; static int NRW;
static int HIT_REFRESH[4], HIT_MORE[4], HIT_INIT[4], HIT_CLONE[4], HIT_RECHECK[4], HIT_MSG[4], HIT_COMMIT[4], HIT_PUSH[4], HIT_TUT[4], HIT_BACK[4];
static int TUT;   /* 설치 · 적용 안내 화면 */
enum { NLINK = 8 }; static int HIT_LINK[NLINK][4]; static const char *LINKU[NLINK]; static int NLK;
static int rowH, listTop, listBot;
static int inBox(const int *b, int x, int y) { return b[2] > 0 && x >= b[0] && y >= b[1] && x < b[0] + b[2] && y < b[1] + b[3]; }
static void box(int *b, int x, int y, int w, int h) { b[0] = x; b[1] = y; b[2] = w; b[3] = h; }

/* ── 차이 탭 ── */
static char *DIFF; static char DIFFPATH[600]; static int DTOP;

/* ── git 실행 (한 번에 하나 · 차례대로) ── */
typedef void (*Done)(int code, const char *out, void *ud);
typedef struct { char *argv[24]; char cwd[4096]; Done done; void *ud; char label[48]; } Job;
static Job Q[48]; static int QH, QN, BUSY;
static void info(int err, const char *fmt, ...);
static void qRun(void); static void slowStop(void); static void slowStart(const char *label);
static int SPID, SLOW, SLOWT, CANCELED, HIT_CANCEL[4];   /* 오래 걸리는 원격 작업 (로그인 창을 기다리는 중일 수 있음) */
static void jobDone(int code, const char *out, void *ud) {
    Job *j = (Job *)ud; BUSY = 0; SPID = 0; slowStop();
    if (j->done) j->done(code, out ? out : "", j->ud);
    if (CANCELED) { CANCELED = 0; info(0, "%s", T("CANCELED")); }
    for (int i = 0; j->argv[i]; i++) free(j->argv[i]);
    free(j); qRun();
}
static void qRun(void) {
    if (BUSY || !QN) return;
    Job *j = (Job *)malloc(sizeof(Job)); *j = Q[QH]; QH = (QH + 1) % 48; QN--;
    BUSY = 1; slowStart(j->label);
    SPID = H->uSpawn((const char *const *)j->argv, j->cwd, jobDone, j); if (!SPID) jobDone(-1, "", j);
}
static void slowTick(void *ud) { (void)ud; if (SLOWT) { H->uTimerStop(SLOWT); SLOWT = 0; } if (BUSY) { SLOW = 1; info(0, "%s", T("WAITLOGIN")); } }
static void slowStart(const char *label) { if (!strcmp(label, "push") || !strcmp(label, "pull") || !strcmp(label, "fetch") || !strcmp(label, "clone")) SLOWT = H->uTimer(4000, slowTick, NULL); }
static void slowStop(void) { SLOW = 0; if (SLOWT) { H->uTimerStop(SLOWT); SLOWT = 0; } }
static void gitv(Done done, void *ud, const char *cwd, const char *label, const char *const *args) {
    if (QN >= 48) return;
    Job *j = &Q[(QH + QN) % 48]; memset(j, 0, sizeof *j); QN++;
    int k = 0; j->argv[k++] = strdup("git"); j->argv[k++] = strdup("-c"); j->argv[k++] = strdup("core.quotePath=false");
    for (int i = 0; args[i] && k < 23; i++) j->argv[k++] = strdup(args[i]);
    j->argv[k] = NULL;
    snprintf(j->cwd, sizeof j->cwd, "%s", cwd && *cwd ? cwd : (H->uConfigDir ? H->uConfigDir() : "."));
    snprintf(j->label, sizeof j->label, "%s", label ? label : ""); j->done = done; j->ud = ud;
    qRun();
}
#define GIT(done, ud, cwd, label, ...) do { const char *a_[] = { __VA_ARGS__, NULL }; gitv(done, ud, cwd, label, a_); } while (0)

static void redraw(void) { if (PANEL) H->cvRedraw(PANEL); }
static void info(int err, const char *fmt, ...) { va_list ap; va_start(ap, fmt); vsnprintf(INFO, sizeof INFO, fmt, ap); va_end(ap); INFOERR = err; redraw(); }
static const char *firstLine(const char *out, char *b, size_t n) {   /* 쓸모 있는 첫 줄 (hint: 는 건너뜀) */
    const char *q = out; b[0] = 0;
    while (*q) { const char *e = strchr(q, '\n'); size_t L = e ? (size_t)(e - q) : strlen(q);
        while (L && (q[L - 1] == '\r' || q[L - 1] == ' ')) L--;
        if (L && strncmp(q, "hint:", 5)) { snprintf(b, n, "%.*s", (int)L, q); if (!strncmp(b, "fatal: ", 7) || !strncmp(b, "error: ", 7)) memmove(b, b + 7, strlen(b + 7) + 1); return b; }
        if (!e) break; q = e + 1; }
    return b;
}
static void failMsg(const char *what, const char *out) {   /* 흔한 실패를 알아듣게 */
    char b[400];
    if (strstr(out, "Please tell me who you are") || strstr(out, "unable to auto-detect email")) info(1, "%s", T("IDENT"));
    else if (strstr(out, "could not read Username") || strstr(out, "terminal prompts disabled") || strstr(out, "Authentication failed") || strstr(out, "Permission denied (publickey)")) info(1, "%s", T("AUTH"));
    else if (strstr(out, "No configured push destination") || strstr(out, "does not appear to be a git repository") || strstr(out, "no upstream") || strstr(out, "There is no tracking information")) info(1, "%s", T("NOUPSTREAM"));
    else if (strstr(out, "CONFLICT") || strstr(out, "Merge conflict")) info(1, "%s", T("CONFLICT"));
    else if (strstr(out, "nothing to commit")) info(0, "%s", T("NOCHANGE"));
    else info(1, T("FAIL"), what, firstLine(out, b, sizeof b));
}

/* ── 상태 읽기 ── */
static void statusRead(void);
static void clearMarks(void) { if (JDH_HAS_GITAPI(H)) { H->uTreeMark(NULL, 0, NULL); H->uStatusSlot(""); } }
static void freeFiles(void) { for (int i = 0; i < NF; i++) free(F[i].path); NF = 0; }
static char *unq(const char *s, size_t n) {   /* "…" 로 감싼 경로 (\" · \\ · \t · \n 만) */
    char *o = (char *)malloc(n + 1); size_t k = 0;
    if (n >= 2 && s[0] == '"' && s[n - 1] == '"') { for (size_t i = 1; i + 1 < n; i++) { if (s[i] == '\\' && i + 2 < n) { i++; o[k++] = s[i] == 't' ? '\t' : s[i] == 'n' ? '\n' : s[i]; } else o[k++] = s[i]; } }
    else { memcpy(o, s, n); k = n; }
    o[k] = 0; return o;
}
static int isConflict(const GF *f) { char x = f->x, y = f->y; return (x == 'U' || y == 'U') || (x == 'A' && y == 'A') || (x == 'D' && y == 'D'); }
static void marks(void) {
    if (!JDH_HAS_GITAPI(H)) return;
    H->uTreeMark(NULL, 0, NULL);
    size_t pl = strlen(PREFIX);
    for (int i = 0; i < NF; i++) {
        const GF *f = &F[i]; if (strncmp(f->path, PREFIX, pl)) continue;
        const char *rel = f->path + pl; if (!*rel) continue;
        JdhColor c; const char *b;
        if (isConflict(f)) { c = RGB(240, 98, 98); b = "!"; }
        else if (f->x == '?') { c = RGB(115, 201, 145); b = "U"; }
        else if (f->x == 'A') { c = RGB(115, 201, 145); b = "A"; }
        else if (f->x == 'D' || f->y == 'D') continue;   /* 지운 파일은 트리에 없음 */
        else { c = RGB(226, 192, 110); b = "M"; }
        H->uTreeMark(rel, c, b);
    }
    char s[260]; if (AHEAD || BEHIND) snprintf(s, sizeof s, "⎇ %s  ↑%d ↓%d", BRANCH, AHEAD, BEHIND); else snprintf(s, sizeof s, "⎇ %s", BRANCH);
    H->uStatusSlot(s);
}
static void statusDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0) { STATE = ST_NOREPO; freeFiles(); clearMarks(); redraw(); return; }
    freeFiles(); BRANCH[0] = UPSTREAM[0] = 0; AHEAD = BEHIND = NOCOMMIT = 0;
    for (const char *q = out; *q; ) {
        const char *e = strchr(q, '\n'); size_t L = e ? (size_t)(e - q) : strlen(q);
        if (L && q[L - 1] == '\r') L--;
        if (L >= 3 && q[0] == '#' && q[1] == '#') {   /* ## main...origin/main [ahead 1, behind 2] · ## No commits yet on main */
            char ln[600]; snprintf(ln, sizeof ln, "%.*s", (int)L - 3, q + 3);
            if (!strncmp(ln, "No commits yet on ", 18)) { snprintf(BRANCH, sizeof BRANCH, "%s", ln + 18); NOCOMMIT = 1; }
            else { char *dots = strstr(ln, "..."), *br = strstr(ln, " ["), *sp = strchr(ln, ' ');
                if (dots) { *dots = 0; snprintf(BRANCH, sizeof BRANCH, "%s", ln); char *u = dots + 3; char *ue = strchr(u, ' '); snprintf(UPSTREAM, sizeof UPSTREAM, "%.*s", ue ? (int)(ue - u) : (int)strlen(u), u); }
                else snprintf(BRANCH, sizeof BRANCH, "%.*s", sp ? (int)(sp - ln) : (int)strlen(ln), ln);
                if (br) { char *a = strstr(br, "ahead "), *b = strstr(br, "behind "); if (a) AHEAD = atoi(a + 6); if (b) BEHIND = atoi(b + 7); } }
        } else if (L > 3) {
            GF g; g.x = q[0]; g.y = q[1]; const char *p = q + 3; size_t pn = L - 3;
            const char *ar = NULL; for (size_t i = 0; i + 3 < pn; i++) if (!memcmp(p + i, " -> ", 4)) ar = p + i;   /* R · C: 옛 이름 -> 새 이름 */
            if (ar && (g.x == 'R' || g.x == 'C')) { pn -= (size_t)(ar + 4 - p); p = ar + 4; }
            g.path = unq(p, pn);
            F = (GF *)realloc(F, sizeof(GF) * (NF + 1)); F[NF++] = g;
        }
        if (!e) break; q = e + 1;
    }
    STATE = ST_OK; marks(); redraw();
}
static void statusRead(void) { if (STATE == ST_OK || STATE == ST_NOREPO) GIT(statusDone, NULL, ROOT[0] ? ROOT : PROJ, "status", "status", "--porcelain=v1", "--branch", "--untracked-files=all"); }
static void prefixDone(int code, const char *out, void *ud) {
    (void)ud; PREFIX[0] = 0;
    if (code == 0) { size_t L = strcspn(out, "\r\n"); snprintf(PREFIX, sizeof PREFIX, "%.*s", (int)L, out); }
    STATE = ST_OK; statusRead();
}
static void rootDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0) { STATE = ST_NOREPO; ROOT[0] = 0; freeFiles(); clearMarks(); redraw(); return; }
    size_t L = strcspn(out, "\r\n"); snprintf(ROOT, sizeof ROOT, "%.*s", (int)L, out);
    GIT(prefixDone, NULL, PROJ, "rev-parse", "rev-parse", "--show-prefix");
}
static void detect(void);
static void versionDone(int code, const char *out, void *ud) {
    (void)ud; HAVEGIT = code == 0 && strstr(out, "git version") != NULL;
    if (!HAVEGIT) { STATE = ST_NOGIT; clearMarks(); redraw(); return; }
    detect();
}
static void detect(void) {
    if (!PROJ[0]) { STATE = ST_NOPROJ; clearMarks(); redraw(); return; }
    if (HAVEGIT < 0) { GIT(versionDone, NULL, NULL, "version", "--version"); return; }
    if (!HAVEGIT) { STATE = ST_NOGIT; redraw(); return; }
    GIT(rootDone, NULL, PROJ, "rev-parse", "rev-parse", "--show-toplevel");
}

/* ── 동작 ── */
static void afterOp(int code, const char *out, void *ud) {   /* 끝나면 상태를 다시 · 실패면 알림 */
    const char *what = (const char *)ud;
    if (code != 0) failMsg(what, out); else info(0, T("DONE"), what);
    statusRead();
}
static const char *wd(void) { return ROOT[0] ? ROOT : PROJ; }
static void doFetch(void) { info(0, T("RUNNING"), "fetch"); GIT(afterOp, "fetch", wd(), "fetch", "fetch"); }
static void doPull(void) { info(0, T("RUNNING"), "pull"); GIT(afterOp, "pull", wd(), "pull", "pull", "--no-edit"); }
static void pushDone(int code, const char *out, void *ud) {   /* git 은 올릴 것이 없어도 성공 — 무엇이 올라갔는지 · 커밋 안 한 파일이 남았는지 알림 */
    (void)ud; if (code != 0) { failMsg("push", out); statusRead(); return; }
    int none = strstr(out, "Everything up-to-date") != NULL;
    if (none && NF) info(1, T("PUSHNOCOMMIT"), NF); else if (none) info(0, T("PUSHNONE"), BRANCH); else if (NF) info(0, T("PUSHEDLEFT"), BRANCH, NF); else info(0, T("PUSHED"), BRANCH);
    statusRead();
}
static void doPush(void) {
    info(0, T("RUNNING"), "push");
    if (UPSTREAM[0]) GIT(pushDone, NULL, wd(), "push", "push");
    else GIT(pushDone, NULL, wd(), "push", "push", "-u", "origin", "HEAD");
}
static void stageToggle(int idx, int staged) {
    if (idx < 0 || idx >= NF) return; const char *p = F[idx].path;
    if (staged) { if (NOCOMMIT) GIT(afterOp, "rm --cached", wd(), "unstage", "rm", "--cached", "-q", "--", p); else GIT(afterOp, "restore --staged", wd(), "unstage", "restore", "--staged", "--", p); }
    else GIT(afterOp, "add", wd(), "add", "add", "-A", "--", p);
}
static void commitDone(int code, const char *out, void *ud) {
    (void)ud; if (code != 0) { failMsg("commit", out); statusRead(); return; }
    CMSG[0] = 0; char b[300]; info(0, "%s", firstLine(out, b, sizeof b)); statusRead();
}
static void addedDone(int code, const char *out, void *ud) {   /* 담지 못했으면 커밋하지 않고 그 까닭을 */
    (void)ud; if (code != 0) { failMsg("add", out); statusRead(); return; }
    GIT(commitDone, NULL, wd(), "commit", "commit", "-m", CMSG);
}
/* 빈 폴더 — git 은 파일이 없는 폴더를 담지 않으므로 .gitkeep 을 하나 넣어 폴더 모양이 그대로 올라가게 */
typedef struct { int items, depth, made; } KeepD;
static int keepSkip(const wchar_t *n) {   /* 무시하는 폴더 (.gitignore 의 처음 내용과 같음) · 점으로 시작하는 폴더 */
    size_t L = wcslen(n); return n[0] == L'.' || !wcscmp(n, L"build") || !wcscmp(n, L"__pycache__") || !wcscmp(n, L"node_modules") || (L > 5 && !wcscmp(n + L - 5, L"_data"));
}
static int keepFn(const wchar_t *name, const wchar_t *full, int dir, void *ud) {
    KeepD *d = (KeepD *)ud; if (!wcscmp(name, L".") || !wcscmp(name, L"..")) return 1;
    d->items++;
    if (!dir || keepSkip(name) || d->depth > 40 || d->made > 500) return 1;
    KeepD s = {0, d->depth + 1, d->made}; jpDirEach(full, keepFn, &s); d->made = s.made;
    if (!s.items) { size_t L = wcslen(full); wchar_t *p = (wchar_t *)malloc((L + 12) * sizeof(wchar_t)); if (p) { wcscpy(p, full); wcscat(p, L"/.gitkeep"); FILE *f = jpOpen(p, "wb"); if (f) { fclose(f); d->made++; } free(p); } }
    return 1;
}
static int keepEmpty(void) { wchar_t *w = jpU2W(PROJ); KeepD d = {0, 0, 0}; if (w) jpDirEach(w, keepFn, &d); free(w); return d.made; }
static void commitNow(void *ud) { (void)ud; GIT(commitDone, NULL, wd(), "commit", "commit", "-m", CMSG); }
static void keptDone(int code, const char *out, void *ud) { (void)code; (void)out; commitNow(ud); }   /* .gitkeep 을 못 담아도 고른 파일은 커밋 */
static void doCommit(void) {
    if (STATE != ST_OK) return;
    if (!CMSG[0]) { info(0, "%s", T("NOMSG")); return; }
    int staged = 0; for (int i = 0; i < NF; i++) if (F[i].x != ' ' && F[i].x != '?') staged++;
    int kept = keepEmpty();
    info(0, T("RUNNING"), "commit");
    if (!staged) GIT(addedDone, NULL, wd(), "add", "add", "-A");   /* 스테이지한 것이 없으면 모두 */
    else if (kept) GIT(keptDone, NULL, PROJ, "add", "add", "--", ":(glob)**/.gitkeep");   /* 고른 파일 + 방금 만든 .gitkeep 만 */
    else commitNow(NULL);
}
static void initDone(int code, const char *out, void *ud) {
    (void)ud; if (code != 0) { failMsg("init", out); return; }
    char p[4200]; snprintf(p, sizeof p, "%s/.gitignore", PROJ);
    wchar_t *w = jpU2W(p);
    if (w && !jpExists(w)) { FILE *f = jpOpen(w, "wb"); if (f) { fputs("# JawBreaker\nbuild/\n*_data/\n__pycache__/\n*.pyc\nnode_modules/\n", f); fclose(f); } }
    free(w); info(0, T("DONE"), "init"); detect();
}
static void doInit(void) { if (PROJ[0]) GIT(initDone, NULL, PROJ, "init", "init"); }
static void cloneDone(int code, const char *out, void *ud) {
    char *dir = (char *)ud;
    if (code != 0) failMsg("clone", out);
    else { info(0, T("CLONED"), dir); if (JDH_HAS_GITAPI(H)) H->uOpenProject(dir); }
    free(dir);
}
static char CLONEURL[1200];
static void askCloneDir(const char *t, void *ud) {
    (void)ud; if (!t || !*t) return;
    info(0, T("RUNNING"), "clone"); GIT(cloneDone, strdup(t), NULL, "clone", "clone", "--", CLONEURL, t);
}
static void askCloneUrl(const char *t, void *ud) {
    (void)ud; if (!t || !*t) return; snprintf(CLONEURL, sizeof CLONEURL, "%s", t);
    const char *e = t + strlen(t); while (e > t && (e[-1] == '/' || e[-1] == ' ')) e--;
    const char *s = e; while (s > t && s[-1] != '/' && s[-1] != ':') s--;
    char nm[200]; snprintf(nm, sizeof nm, "%.*s", (int)(e - s), s); size_t L = strlen(nm); if (L > 4 && !strcmp(nm + L - 4, ".git")) nm[L - 4] = 0;
    char base[4096]; snprintf(base, sizeof base, "%s", PROJ);
    char *sl = strrchr(base, '/'); char *bs = strrchr(base, '\\'); if (bs > sl) sl = bs;
    if (PROJ[0] && sl) *sl = 0; else if (H->uConfigDir) snprintf(base, sizeof base, "%s", H->uConfigDir());
    char def[4400]; snprintf(def, sizeof def, "%s%c%s", base, bs ? '\\' : '/', nm[0] ? nm : "repo");
    H->uAsk(T("ASKDIR"), def, askCloneDir, NULL);
}
static void doClone(void) { H->uAsk(T("ASKURL"), "", askCloneUrl, NULL); }
static void cmdClone(void *ud) { (void)ud; doClone(); }
static char REMOTEURL[1200];
static void remoteSetDone(int code, const char *out, void *ud) { (void)ud; if (code != 0) failMsg("remote", out); else info(0, "%s", T("REMOTEOK")); statusRead(); }
static void remoteAddDone(int code, const char *out, void *ud) {
    (void)ud;
    if (code != 0 && strstr(out, "already exists")) { GIT(remoteSetDone, NULL, wd(), "remote", "remote", "set-url", "origin", REMOTEURL); return; }
    remoteSetDone(code, out, NULL);
}
static void askRemote(const char *t, void *ud) { (void)ud; if (!t || !*t) return; snprintf(REMOTEURL, sizeof REMOTEURL, "%s", t); GIT(remoteAddDone, NULL, wd(), "remote", "remote", "add", "origin", REMOTEURL); }
static char *BRS; static int NBR; static char **BRV;
static void pickBranch(int i, void *ud) {
    (void)ud; if (i >= 0 && i < NBR) { info(0, T("RUNNING"), "switch"); GIT(afterOp, "switch", wd(), "switch", "switch", BRV[i]); }
}
static void branchesDone(int code, const char *out, void *ud) {
    (void)ud; if (code != 0) { failMsg("branch", out); return; }
    free(BRS); free(BRV); BRS = strdup(out); NBR = 0; BRV = NULL;
    size_t L = strlen(BRS); while (L && (BRS[L - 1] == '\n' || BRS[L - 1] == '\r')) BRS[--L] = 0;
    if (!L) return;
    for (char *q = BRS; q && *q; ) { char *e = strchr(q, '\n'); if (e) *e = 0; size_t n = strlen(q); if (n && q[n - 1] == '\r') q[n - 1] = 0;
        BRV = (char **)realloc(BRV, sizeof(char *) * (NBR + 1)); BRV[NBR++] = q; q = e ? e + 1 : NULL; }
    H->uMenu(BRS, pickBranch, NULL);
}
static void askBranch(const char *t, void *ud) { (void)ud; if (!t || !*t) return; info(0, T("RUNNING"), "switch -c"); GIT(afterOp, "switch -c", wd(), "switch", "switch", "-c", t); }
static char IDNAME[300];
static void askEmail(const char *t, void *ud) { (void)ud; if (!t || !*t) return; GIT(NULL, NULL, wd(), "config", "config", "--global", "user.name", IDNAME); GIT(afterOp, "config", wd(), "config", "config", "--global", "user.email", t); }
static void askName(const char *t, void *ud) { (void)ud; if (!t || !*t) return; snprintf(IDNAME, sizeof IDNAME, "%s", t); H->uAsk(T("ASKEMAIL"), "", askEmail, NULL); }
static void pickMore(int i, void *ud) {
    (void)ud;
    switch (i) {
    case 0: doFetch(); break; case 1: doPull(); break; case 2: doPush(); break;
    case 3: GIT(branchesDone, NULL, wd(), "branch", "branch", "--format=%(refname:short)"); break;
    case 4: H->uAsk(T("ASKBRANCH"), "", askBranch, NULL); break;
    case 5: H->uAsk(T("ASKREMOTE"), "", askRemote, NULL); break;
    case 6: doClone(); break;
    case 7: H->uAsk(T("ASKNAME"), "", askName, NULL); break;
    case 8: HAVEGIT = -1; detect(); break;
    case 9: TUT = 1; SCROLL = 0; H->cvRedraw(PANEL); break;
    }
}

/* ── 차이 ── */
static void diffDone(int code, const char *out, void *ud) {
    (void)ud; if (code != 0 && code != 1) { failMsg("diff", out); return; }
    free(DIFF); DIFF = strdup(*out ? out : T("NODIFF")); DTOP = 0;
    H->cvShow(TAB, 1); H->cvRedraw(TAB);
}
static void showDiff(int idx, int staged) {
    if (idx < 0 || idx >= NF) return; const GF *f = &F[idx]; snprintf(DIFFPATH, sizeof DIFFPATH, "%s", f->path);
    if (f->x == '?') GIT(diffDone, NULL, wd(), "diff", "diff", "--no-index", "--", "/dev/null", f->path);
    else if (staged) GIT(diffDone, NULL, wd(), "diff", "diff", "--cached", "--", f->path);
    else GIT(diffDone, NULL, wd(), "diff", "--", f->path);
}
static int FMIDX, FMSTAGED;
static void pickRestore(int i, void *ud) {
    (void)ud; if (i != 0 || FMIDX < 0 || FMIDX >= NF) return;
    const GF *f = &F[FMIDX]; if (f->x == '?') return;   /* 새 파일은 지우지 않음 (직접) */
    if (f->x == 'A') GIT(afterOp, "restore", wd(), "restore", "rm", "--cached", "--", f->path);
    else GIT(afterOp, "restore", wd(), "restore", "restore", "--source=HEAD", "--staged", "--worktree", "--", f->path);
}
static void pickFile(int i, void *ud) {
    (void)ud; if (FMIDX < 0 || FMIDX >= NF) return;
    if (i == 0) showDiff(FMIDX, FMSTAGED);
    else if (i == 1) { char p[4700]; snprintf(p, sizeof p, "%s/%s", wd(), F[FMIDX].path); H->uOpen(p); }
    else if (i == 2) stageToggle(FMIDX, FMSTAGED);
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
static void openUrl(const char *u) {   /* 기본 브라우저로 */
#ifdef _WIN32   /* ShellExecute (Dev. 의 uSpawn 은 작업 묶음 안이라 새로 뜬 브라우저가 같이 닫힐 수 있음) */
    typedef void *(__stdcall *SE)(void *, const char *, const char *, const char *, const char *, int);
    void *m = LoadLibraryA("shell32.dll"); SE f = m ? (SE)(void *)GetProcAddress(m, "ShellExecuteA") : NULL;
    if (f) f(NULL, "open", u, NULL, NULL, 1);
    return;
#elif defined(__APPLE__)
    const char *a[] = { "open", u, NULL };
#else
    const char *a[] = { "xdg-open", u, NULL };
#endif
#ifndef _WIN32
    H->uSpawn(a, NULL, NULL, NULL);
#endif
}
static int linkText(JdhCanvas *cv, int x, int y, const char *t, const char *url) {   /* 밑줄 친 링크 · 누르면 브라우저 */
    int w = H->cvTextW(cv, t, JDH_F_UI), lh = H->cvLineH(cv, JDH_F_UI);
    H->cvText(cv, x, y, t, col(JDH_C_ACCENT), JDH_F_UI); H->cvFill(cv, x, y + lh - 1, w, 1, col(JDH_C_ACCENT));
    if (NLK < NLINK) { box(HIT_LINK[NLK], x, y, w, lh); LINKU[NLK++] = url; }
    return w;
}
#ifdef _WIN32
#define GIT_DL "https://git-scm.com/download/win"
#elif defined(__APPLE__)
#define GIT_DL "https://git-scm.com/download/mac"
#else
#define GIT_DL "https://git-scm.com/download/linux"
#endif
static int drawTut(JdhCanvas *cv, int w, int y) {   /* 설치 · 적용 안내 (단계마다 한 줄 머리 + 설명 줄) */
    int lh = H->cvLineH(cv, JDH_F_UI); (void)w;
    H->cvText(cv, 12, y, T("TUT_TITLE"), col(JDH_C_TEXT), JDH_F_BOLD); y += lh + 10;
    for (int k = 1; k <= 6; k++) {
        char key[16]; snprintf(key, sizeof key, "TUT%d", k);
        const char *t = T(key); char line[400]; int first = 1;
        while (*t) {   /* 줄바꿈으로 나눔 · 첫 줄 = 굵게 · {link} = 그 단계의 링크 */
            const char *e = strchr(t, '\n'); size_t n = e ? (size_t)(e - t) : strlen(t); if (n >= sizeof line) n = sizeof line - 1;
            memcpy(line, t, n); line[n] = 0;
            if (!strcmp(line, "{dl}")) linkText(cv, 30, y, GIT_DL, GIT_DL);
            else if (!strcmp(line, "{gh}")) linkText(cv, 30, y, "https://github.com/new", "https://github.com/new");
            else H->cvText(cv, first ? 12 : 30, y, line, first ? col(JDH_C_TEXT) : col(JDH_C_DIM), first ? JDH_F_BOLD : JDH_F_UI);
            y += lh + 3; first = 0; t += n; if (*t == '\n') t++;
        }
        y += 8;
    }
    button(cv, HIT_BACK, 12, y, T("TUT_BACK"), 0); return y + lh + 18;
}
static void drawPanel(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud; int lh = H->cvLineH(cv, JDH_F_UI); rowH = lh + 8; NRW = 0;
    box(HIT_REFRESH, 0, 0, 0, 0); box(HIT_MORE, 0, 0, 0, 0); box(HIT_INIT, 0, 0, 0, 0); box(HIT_CLONE, 0, 0, 0, 0); box(HIT_RECHECK, 0, 0, 0, 0); box(HIT_MSG, 0, 0, 0, 0); box(HIT_COMMIT, 0, 0, 0, 0); box(HIT_PUSH, 0, 0, 0, 0); box(HIT_TUT, 0, 0, 0, 0); box(HIT_BACK, 0, 0, 0, 0); NLK = 0;
    int y = 10;
    if (TUT) { H->cvClip(cv, 0, 0, w, h); y = drawTut(cv, w, y - SCROLL); goto foot; }
    if (STATE == ST_NOPROJ || STATE == ST_UNKNOWN) { H->cvText(cv, 12, y, T("NOPROJ"), col(JDH_C_DIM), JDH_F_UI); y += lh + 14; button(cv, HIT_CLONE, 12, y, T("CLONE"), 0); y += lh + 18; button(cv, HIT_TUT, 12, y, T("TUT"), 0); goto foot; }
    if (STATE == ST_NOGIT) { H->cvText(cv, 12, y, T("NOGIT"), col(JDH_C_ERROR), JDH_F_BOLD); y += lh + 4; H->cvText(cv, 12, y, T("NOGIT2"), col(JDH_C_DIM), JDH_F_UI); y += lh + 4; linkText(cv, 12, y, GIT_DL, GIT_DL); y += lh + 14;
        button(cv, HIT_RECHECK, 12, y, T("RECHECK"), 1); y += lh + 18; button(cv, HIT_TUT, 12, y, T("TUT"), 0); goto foot; }
    if (STATE == ST_NOREPO) { H->cvText(cv, 12, y, T("NOREPO"), col(JDH_C_DIM), JDH_F_UI); y += lh + 14; button(cv, HIT_INIT, 12, y, T("INIT"), 1); y += lh + 18; button(cv, HIT_CLONE, 12, y, T("CLONE"), 0); y += lh + 18; button(cv, HIT_TUT, 12, y, T("TUT"), 0); goto foot; }
    {   /* 머리: ⎇ 브랜치 ↑ ↓ · ↻ · ⋯ */
        char b[300]; if (AHEAD || BEHIND) snprintf(b, sizeof b, "⎇ %s   ↑%d ↓%d", BRANCH, AHEAD, BEHIND); else snprintf(b, sizeof b, "⎇ %s", BRANCH[0] ? BRANCH : "?");
        H->cvText(cv, 12, y, b, col(JDH_C_TEXT), JDH_F_BOLD);
        int bx = w - 12 - 24; H->cvText(cv, bx + 6, y, "⋯", col(JDH_C_DIM), JDH_F_BOLD); box(HIT_MORE, bx, y - 4, 24, lh + 8);
        bx -= 28; H->cvText(cv, bx + 6, y, "↻", BUSY ? col(JDH_C_ACCENT) : col(JDH_C_DIM), JDH_F_BOLD); box(HIT_REFRESH, bx, y - 4, 24, lh + 8);
        y += lh + 12; H->cvFill(cv, 0, y - 6, w, 1, col(JDH_C_LINE));
    }
    {   /* 아래: 커밋 메시지 · 단추 (자리를 먼저) */
        int mh = lh * 3 + 12, by = h - (mh + lh + 24 + (INFO[0] ? lh + 8 : 0));
        listTop = y; listBot = by - 6;
        /* 목록 */
        H->cvClip(cv, 0, listTop, w, listBot - listTop);
        int ry = listTop - SCROLL, nst = 0, nch = 0;
        for (int i = 0; i < NF; i++) { if (F[i].x != ' ' && F[i].x != '?') nst++; if (F[i].y != ' ' || F[i].x == '?') nch++; }
        if (!NF) { H->cvText(cv, 12, ry + 4, T("CLEAN"), col(JDH_C_DIM), JDH_F_UI); ry += rowH; }
        for (int sec = 0; sec < 2; sec++) {
            int n = sec ? nch : nst; if (!n) continue;
            char hb[120]; snprintf(hb, sizeof hb, "%s  %d", sec ? T("CHANGES") : T("STAGED"), n);
            H->cvText(cv, 12, ry + 4, hb, col(JDH_C_DIM), JDH_F_BOLD); if (NRW < 4096) RW[NRW++] = (Row){R_HEAD, -1, !sec, ry}; ry += rowH;
            for (int i = 0; i < NF; i++) {
                const GF *f = &F[i]; int inSec = sec ? (f->y != ' ' || f->x == '?') : (f->x != ' ' && f->x != '?'); if (!inSec) continue;
                JdhColor c = stCol(f, !sec);
                H->cvFrame(cv, 14, ry + (rowH - 14) / 2, 14, 14, col(JDH_C_DIM));
                if (!sec) H->cvFill(cv, 17, ry + (rowH - 14) / 2 + 3, 8, 8, col(JDH_C_ACCENT));
                char L[4] = { isConflict(f) ? '!' : sec ? (f->x == '?' ? 'U' : f->y) : f->x, 0 };
                H->cvText(cv, 36, ry + 4, L, c, JDH_F_BOLD);
                H->cvText(cv, 56, ry + 4, f->path, c, JDH_F_UI);
                if (NRW < 4096) RW[NRW++] = (Row){R_FILE, i, !sec, ry};
                ry += rowH;
            }
        }
        int maxS = ry + SCROLL - listBot; if (SCROLL > 0 && maxS < 0) SCROLL = 0;
        H->cvClip(cv, 0, 0, -1, -1);
        y = by; H->cvFill(cv, 0, y - 6, w, 1, col(JDH_C_LINE));
        H->cvRound(cv, 12, y, w - 24, mh, 5, col(JDH_C_BG), CMSGF ? col(JDH_C_ACCENT) : col(JDH_C_LINE)); box(HIT_MSG, 12, y, w - 24, mh);
        H->cvClip(cv, 14, y + 2, w - 28, mh - 4);
        if (CMSG[0]) { int ly = y + 6; char ln[2048]; const char *q = CMSG; while (*q) { const char *e = strchr(q, '\n'); size_t L = e ? (size_t)(e - q) : strlen(q); snprintf(ln, sizeof ln, "%.*s", (int)L, q);
                int ex = H->cvText(cv, 20, ly, ln, col(JDH_C_TEXT), JDH_F_UI); if (!e && CMSGF) H->cvFill(cv, ex + 1, ly, 2, lh, col(JDH_C_ACCENT)); ly += lh; if (!e) break; q = e + 1; if (!*q && CMSGF) H->cvFill(cv, 20, ly, 2, lh, col(JDH_C_ACCENT)); } }
        else { H->cvText(cv, 20, y + 6, T("MSGHINT"), col(JDH_C_DIM), JDH_F_UI); if (CMSGF) H->cvFill(cv, 19, y + 6, 2, lh, col(JDH_C_ACCENT)); }
        H->cvClip(cv, 0, 0, -1, -1);
        y += mh + 8;
        char cb[80]; snprintf(cb, sizeof cb, "%s", nst ? T("COMMIT") : T("COMMITALL"));
        button(cv, HIT_COMMIT, 12, y, cb, CMSG[0] && NF);
        if (AHEAD) snprintf(cb, sizeof cb, "Push ↑%d", AHEAD); else snprintf(cb, sizeof cb, "Push");
        button(cv, HIT_PUSH, HIT_COMMIT[0] + HIT_COMMIT[2] + 8, y, cb, !NF && !NOCOMMIT && (AHEAD || !UPSTREAM[0]));   /* 올릴 커밋이 있으면 색 단추 */
        y += lh + 18;
    }
foot:
    box(HIT_CANCEL, 0, 0, 0, 0); if (SLOW && !TUT) button(cv, HIT_CANCEL, w - 32 - H->cvTextW(cv, T("CANCEL"), JDH_F_UI), h - 2 * lh - 24, T("CANCEL"), 0);
    if (INFO[0]) { H->cvClip(cv, 0, 0, w, h); H->cvText(cv, 12, h - lh - 8, INFO, INFOERR ? col(JDH_C_ERROR) : col(JDH_C_DIM), JDH_F_UI); H->cvClip(cv, 0, 0, -1, -1); }
}
static size_t u8back(const char *s, size_t n) { if (!n) return 0; n--; while (n && ((unsigned char)s[n] & 0xC0) == 0x80) n--; return n; }
static int inPanel(const JdhInput *in, void *ud) {
    (void)ud;
    if (in->kind == JDH_IN_WHEEL) { SCROLL -= in->wheel * rowH * 3; if (SCROLL < 0) SCROLL = 0; return 1; }
    if (in->kind == JDH_IN_DOWN) {
        int x = in->x, y = in->y;
        CMSGF = inBox(HIT_MSG, x, y);
        if (inBox(HIT_CANCEL, x, y)) { if (SPID) { CANCELED = 1; H->uSpawnKill(SPID); } return 1; }
        if (inBox(HIT_REFRESH, x, y)) { detect(); return 1; }
        if (inBox(HIT_MORE, x, y)) { H->uMenu(T("MORE"), pickMore, NULL); return 1; }
        if (inBox(HIT_INIT, x, y)) { doInit(); return 1; }
        if (inBox(HIT_CLONE, x, y)) { doClone(); return 1; }
        if (inBox(HIT_RECHECK, x, y)) { HAVEGIT = -1; detect(); return 1; }
        for (int k = 0; k < NLK; k++) if (inBox(HIT_LINK[k], x, y)) { openUrl(LINKU[k]); return 1; }
        if (inBox(HIT_TUT, x, y)) { TUT = 1; SCROLL = 0; return 1; }
        if (inBox(HIT_BACK, x, y)) { TUT = 0; SCROLL = 0; HAVEGIT = -1; detect(); return 1; }
        if (inBox(HIT_COMMIT, x, y)) { doCommit(); return 1; }
        if (inBox(HIT_PUSH, x, y)) { if (NOCOMMIT) info(0, "%s", T("PUSHFIRST")); else doPush(); return 1; }
        if (y >= listTop && y < listBot) for (int r = 0; r < NRW; r++) if (RW[r].kind == R_FILE && y >= RW[r].y && y < RW[r].y + rowH) {
            if (in->button == 3) { FMIDX = RW[r].idx; FMSTAGED = RW[r].staged; H->uMenu(T("FILEMENU"), pickFile, NULL); }
            else if (x < 32) stageToggle(RW[r].idx, RW[r].staged);
            else showDiff(RW[r].idx, RW[r].staged);
            return 1;
        }
        return 1;
    }
    if (!CMSGF) return 0;
    size_t n = strlen(CMSG);
    if (in->kind == JDH_IN_CHAR && in->text) { size_t k = strlen(in->text); if ((unsigned char)in->text[0] >= 32 && n + k < sizeof CMSG) memcpy(CMSG + n, in->text, k + 1); return 1 | JDH_EAT; }
    if (in->kind == JDH_IN_KEY) {
        if (in->key == JDH_K_ENTER && (in->mods & JDH_MOD_CTRL)) { doCommit(); return 1 | JDH_EAT; }
        if (in->key == JDH_K_ENTER) { if (n + 1 < sizeof CMSG) { CMSG[n] = '\n'; CMSG[n + 1] = 0; } return 1 | JDH_EAT; }
        if (in->key == JDH_K_BACK && n) { CMSG[u8back(CMSG, n)] = 0; return 1 | JDH_EAT; }
        if (in->key == JDH_K_ESC) { CMSGF = 0; return 1; }
        if ((in->mods & JDH_MOD_CTRL) && in->key == 'V' && H->uClipGet) { char *c = H->uClipGet(); if (c) { size_t k = strlen(c); if (n + k < sizeof CMSG) memcpy(CMSG + n, c, k + 1); H->free(c); } return 1 | JDH_EAT; }
    }
    return 0;
}
static void drawTab(JdhCanvas *cv, int w, int h, void *ud) {
    (void)ud; int lh = H->cvLineH(cv, JDH_F_CODE);
    H->cvFill(cv, 0, 0, w, h, col(JDH_C_BG));
    H->cvText(cv, 12, 8, DIFFPATH, col(JDH_C_TEXT), JDH_F_BOLD);
    int y = 8 + H->cvLineH(cv, JDH_F_BOLD) + 8; H->cvFill(cv, 0, y - 4, w, 1, col(JDH_C_LINE));
    if (!DIFF) return;
    int ln = 0; char b[2048];
    for (const char *q = DIFF; *q && y < h; ln++) {
        const char *e = strchr(q, '\n'); size_t L = e ? (size_t)(e - q) : strlen(q); if (L && q[L - 1] == '\r') L--;
        if (ln >= DTOP) {
            snprintf(b, sizeof b, "%.*s", (int)(L < 2000 ? L : 2000), q);
            for (char *t = b; *t; t++) if (*t == '\t') *t = ' ';
            JdhColor c = col(JDH_C_TEXT);
            if (!strncmp(b, "+++", 3) || !strncmp(b, "---", 3) || !strncmp(b, "diff ", 5) || !strncmp(b, "index ", 6) || !strncmp(b, "new file", 8)) c = col(JDH_C_DIM);
            else if (b[0] == '+') { c = RGB(115, 201, 145); H->cvAlpha(cv, 0, y, w, lh, RGB(115, 201, 145), 28); }
            else if (b[0] == '-') { c = RGB(240, 98, 98); H->cvAlpha(cv, 0, y, w, lh, RGB(240, 98, 98), 28); }
            else if (!strncmp(b, "@@", 2)) c = col(JDH_C_ACCENT);
            H->cvText(cv, 12, y, b, c, JDH_F_CODE); y += lh;
        }
        if (!e) break; q = e + 1;
    }
}
static int inTab(const JdhInput *in, void *ud) { (void)ud; if (in->kind == JDH_IN_WHEEL) { DTOP -= in->wheel * 3; if (DTOP < 0) DTOP = 0; return 1; } return 0; }

/* ── 사건 · 시작 ── */
static void tick(void *ud) { (void)ud; if (TIMER) { H->uTimerStop(TIMER); TIMER = 0; } statusRead(); }
static void later(void) { if (TIMER) H->uTimerStop(TIMER); TIMER = H->uTimer(400, tick, NULL); }   /* 저장을 몰아서 한 번 */
static void onEvent(int ev, const char *arg, void *ud) {
    (void)ud;
    if (ev == JDH_EV_PROJECT) { snprintf(PROJ, sizeof PROJ, "%s", arg ? arg : ""); ROOT[0] = 0; STATE = ST_UNKNOWN; freeFiles(); clearMarks(); detect(); }
    else if (ev == JDH_EV_SAVE || ev == JDH_EV_FOCUS) { if (STATE == ST_OK) later(); else if (STATE == ST_NOREPO && ev == JDH_EV_FOCUS) detect(); }
}
static void openPanel(void *ud) { (void)ud; H->cvShow(PANEL, 1); if (STATE != ST_NOGIT) detect(); }
JDH_PLUGIN int jdh_plugin_init(const JdhHost *h) {
    H = h;
    if (!JDH_HAS_PORTABLE(h)) return 0;
#ifdef _WIN32
    _putenv("GIT_TERMINAL_PROMPT=0");   /* 비밀번호를 터미널에서 묻지 않음 (창이 없어 멈춤) — 자격 증명 관리자 창은 그대로 */
#else
    setenv("GIT_TERMINAL_PROMPT", "0", 1);
#endif
    PANEL = h->cvPanel(T("PANEL"), jdhVerAtLeast__(h, 0, 10, 4, 0) ? "@git" : "G", drawPanel, inPanel, NULL);   /* "@git" = Dev. 가 그리는 Git 로고 (0.10.4 부터) */
    TAB = h->cvTab(T("DIFF"), drawTab, inTab, NULL);
    h->uCommand(T("MENU"), "Ctrl+Shift+G", openPanel, NULL);
    h->uCommand(T("CLONE"), NULL, cmdClone, NULL);
    h->uDoc("Git", T("DOC"));
    h->uOn(onEvent, NULL);
    const char *p = h->uProject ? h->uProject() : NULL;
    if (p && *p) { snprintf(PROJ, sizeof PROJ, "%s", p); detect(); } else STATE = ST_NOPROJ;
    return 1;
}
JDH_PLUGIN void jdh_plugin_stop(void) { clearMarks(); }
