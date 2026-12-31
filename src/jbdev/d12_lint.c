/* d12_lint.c — 실시간 문법 검사
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 실시간 문법 검사 (JB) =================
 *   고친 뒤 0.7초 쉬면 뒤에서 jdh check (JB_CHECK_SRC = 저장하지 않은 글 · 실행기는 <이름>-live.exe 로 따로) → 그
 *     파일의 오류 줄 = 빨강 (줄 번호 칸 + 글 바탕)
 *   저장 (Ctrl+S · 모두 저장 · ▶ 전 저장 · 닫을 때 저장) 은 오류가 있으면 막음
 *   검사기를 못 돌리면 (jdh 없음 · 너무 늦음) 막지 않음 — 자동 저장은 검사를 통과한 글만 */
#define TIMER_LINT 8
#define WM_APP_LINT (WM_APP + 3)

#define LINT_MORE 24 /* 함께 보낼 저장하지 않은 다른 탭의 수 */

typedef struct {
    wchar_t path[MAX_PATH], proj[MAX_PATH], tmp[MAX_PATH];
    wchar_t *cmd, *env;
    char *text;
    DWORD n;
    int ver, gen;
    DWORD waitMs;
    /* 저장하지 않은 다른 탭 — 여기에 새로 적은 선언도 알게 */
    wchar_t *mtmp[LINT_MORE];
    char *mtext[LINT_MORE];
    DWORD mn[LINT_MORE];
    int nm;
} LintJob;

typedef struct {
    wchar_t path[MAX_PATH];
    int ver, gen, ran;
    wchar_t *out;
} LintRes;

static volatile LONG LINTBUSY;
static int LINTAGAIN, LINTMARKED = -1;

static int lintFresh(int i) { /* 지난 검사 결과를 그대로 써도 됨 */
    return DOCS[i].lintVer == DOCS[i].ver && (DOCS[i].lintLn <= 0 || DOCS[i].lintGen == LINTGEN);
}

static void lintFree(LintJob *j) {
    for (int k = 0; k < j->nm; k++) {
        free(j->mtmp[k]);
        free(j->mtext[k]);
    }
    free(j->cmd);
    free(j->env);
    free(j->text);
    free(j);
}

static int lintTmp(const wchar_t *p, const char *b, DWORD n) {
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD w;
    WriteFile(f, b, n, &w, NULL);
    CloseHandle(f);
    return 1;
}

static int lintable(int i) {
    if (i < 0 || i >= NDOCS || DOCS[i].kind || DOCS[i].ro || !PROJ[0] || langOf(DOCS[i].path) != LG_JB) return 0;
    /* 자체 시험은 따로 켤 때만 (저장마다 검사하면 느려짐) */
    if (SELFTEST && !GetEnvironmentVariableW(L"JDH_LINTTEST", NULL, 0)) return 0;
    size_t pl = wcslen(PROJ);
    return !_wcsnicmp(DOCS[i].path, PROJ, pl) && DOCS[i].path[pl] == L'\\';
}

/* nowait: 실행기를 컴파일해야 하면 검사하지 않고 바로 돌아옴 (저장이 멈추지 않게) */
static LintJob *lintJob(int i, const wchar_t *tmpName, DWORD waitMs, int nowait) {
    wchar_t jdh[MAX_PATH];
    _snwprintf(jdh, MAX_PATH, L"%ls\\jdh.exe", BINDIR);
    jdh[MAX_PATH - 1] = 0;
    if (!fileExists(jdh)) return NULL;
    docStash();
    LintJob *j = calloc(1, sizeof *j);
    wcscpy(j->path, DOCS[i].path);
    wcscpy(j->proj, PROJ);
    j->ver = DOCS[i].ver;
    j->gen = LINTGEN;
    j->waitMs = waitMs;
    j->text = wideToUtf8(DOCS[i].text ? DOCS[i].text : L"", &j->n);
    _snwprintf(j->tmp, MAX_PATH, L"%ls\\build\\jdh\\%ls", PROJ, tmpName);
    j->tmp[MAX_PATH - 1] = 0;
    const wchar_t *rel = DOCS[i].path + wcslen(PROJ) + 1;
    size_t cl = wcslen(jdh) + wcslen(PROJ) + wcslen(rel) + 32;
    j->cmd = malloc(cl * sizeof(wchar_t));
    _snwprintf(j->cmd, cl, L"\"%ls\" check \"%ls\" \"%ls\"", jdh, PROJ, rel);
    j->cmd[cl - 1] = 0;
    envGuard(); /* 지금 환경 + PATH 앞에 bin + JB_CHECK_SRC="경로|build/jdh/임시" (실행기는 프로젝트 폴더에서 돎) */
    wchar_t *cur = GetEnvironmentStringsW();
    size_t cn = 0;
    while (cur[cn] || cur[cn + 1]) cn++;
    cn += 1;
    size_t ac = (size_t)(LINT_MORE + 1) * (MAX_PATH + 48), ao;
    wchar_t *add = malloc(ac * sizeof(wchar_t));
    _snwprintf(add, ac, L"JB_CHECK_SRC=%ls|build/jdh/%ls", rel, tmpName);
    add[ac - 1] = 0;
    ao = wcslen(add);
    size_t pl = wcslen(PROJ);
    for (int k = 0; k < NDOCS && j->nm < LINT_MORE; k++) {
        const Doc *d = &DOCS[k];
        if (k == i || d->kind || d->ro || !d->dirty || !d->text || langOf(d->path) != LG_JB) continue;
        if (_wcsnicmp(d->path, PROJ, pl) || d->path[pl] != L'\\') continue;
        wchar_t nm[64], full[MAX_PATH];
        _snwprintf(nm, 64, L"%d-%ls", j->nm + 1, tmpName);
        nm[63] = 0;
        _snwprintf(full, MAX_PATH, L"%ls\\build\\jdh\\%ls", PROJ, nm);
        full[MAX_PATH - 1] = 0;
        _snwprintf(add + ao, ac - ao, L"|%ls|build/jdh/%ls", d->path + pl + 1, nm);
        add[ac - 1] = 0;
        ao = wcslen(add);
        j->mtmp[j->nm] = _wcsdup(full);
        j->mtext[j->nm] = wideToUtf8(d->text, &j->mn[j->nm]);
        j->nm++;
    }
    for (wchar_t *q = add; *q; q++)
        if (*q == L'\\') *q = L'/';
    size_t an = wcslen(add);
    j->env = malloc((cn + an + 32) * sizeof(wchar_t));
    size_t o = 0;
    for (wchar_t *e = cur; *e; e += wcslen(e) + 1) {
        if (!_wcsnicmp(e, L"JB_CHECK_", 9) || !_wcsnicmp(e, L"JDH_RUN_", 8)) continue;
        size_t k = wcslen(e) + 1;
        memcpy(j->env + o, e, k * sizeof(wchar_t));
        o += k;
    }
    memcpy(j->env + o, add, (an + 1) * sizeof(wchar_t));
    o += an + 1;
    free(add);
    if (nowait) {
        wcscpy(j->env + o, L"JB_CHECK_NOWAIT=1");
        o += 18;
    }
    j->env[o] = 0;
    FreeEnvironmentStringsW(cur);
    return j;
}

static LintRes *lintRun(LintJob *j) { /* 뒤 스레드에서도 씀 (전역을 건드리지 않음) */
    LintRes *r = calloc(1, sizeof *r);
    wcscpy(r->path, j->path);
    r->ver = j->ver;
    r->gen = j->gen;
    wchar_t d[MAX_PATH];
    _snwprintf(d, MAX_PATH, L"%ls\\build", j->proj);
    d[MAX_PATH - 1] = 0;
    CreateDirectoryW(d, NULL);
    wcscat(d, L"\\jdh");
    CreateDirectoryW(d, NULL);
    int ok = lintTmp(j->tmp, j->text, j->n);
    for (int k = 0; k < j->nm; k++) lintTmp(j->mtmp[k], j->mtext[k], j->mn[k]);
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE rd = NULL, wr = NULL;
    if (ok && CreatePipe(&rd, &wr, &sa, 0)) {
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
        STARTUPINFOW si;
        ZeroMemory(&si, sizeof si);
        si.cb = sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = wr;
        si.hStdError = wr;
        si.hStdInput = nul;
        PROCESS_INFORMATION pi;
        ZeroMemory(&pi, sizeof pi);
        HANDLE job = CreateJobObjectW(NULL, NULL); /* 늦으면 jdh 가 띄운 실행기까지 한꺼번에 끝냄 */
        if (job) {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION li;
            ZeroMemory(&li, sizeof li);
            li.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(job, JobObjectExtendedLimitInformation, &li, sizeof li);
        }
        if (CreateProcessW(NULL, j->cmd, NULL, NULL, TRUE,
                           CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT, j->env, j->proj, &si,
                           &pi)) {
            if (job) AssignProcessToJobObject(job, pi.hProcess);
            ResumeThread(pi.hThread);
            CloseHandle(wr);
            wr = NULL;
            char *out = malloc(65536);
            DWORD on = 0, t0 = GetTickCount();
            int done = 0;
            for (;;) {
                DWORD av = 0;
                while (PeekNamedPipe(rd, NULL, 0, NULL, &av, NULL) && av) {
                    char tmp[4096];
                    DWORD n = 0;
                    if (!ReadFile(rd, tmp, av < sizeof tmp ? av : sizeof tmp, &n, NULL) || !n) break;
                    if (on + n < 65535) {
                        memcpy(out + on, tmp, n);
                        on += n;
                    }
                }
                if (done) break;
                /* 끝남 → 남은 출력을 한 번 더 읽고 */
                if (WaitForSingleObject(pi.hProcess, 20) == WAIT_OBJECT_0) {
                    done = 1;
                    continue;
                }
                if (GetTickCount() - t0 > j->waitMs) {
                    if (job) TerminateJobObject(job, 1);
                    else TerminateProcess(pi.hProcess, 1);
                    break;
                }
            }
            /* 실행기가 아직 없음 = 검사 못 함 */
            {
                DWORD ec = 0;
                if (done && GetExitCodeProcess(pi.hProcess, &ec) && ec == 3 && strstr((out[on] = 0, out), "검사 미룸"))
                    done = 0;
            }
            r->ran = done;
            out[on] = 0;
            int m = MultiByteToWideChar(CP_UTF8, 0, out, (int)on + 1, NULL, 0);
            r->out = malloc((m + 1) * sizeof(wchar_t));
            MultiByteToWideChar(CP_UTF8, 0, out, (int)on + 1, r->out, m);
            r->out[m] = 0;
            free(out);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        if (wr) CloseHandle(wr);
        CloseHandle(rd);
        if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
        if (job) CloseHandle(job);
    }
    DeleteFileW(j->tmp);
    for (int k = 0; k < j->nm; k++) DeleteFileW(j->mtmp[k]);
    lintFree(j);
    return r;
}

static DWORD WINAPI lintThread(LPVOID a) {
    LintRes *r = lintRun((LintJob *)a);
    InterlockedExchange(&LINTBUSY, 0);
    PostMessageW(hMain, WM_APP_LINT, 0, (LPARAM)r);
    return 0;
}

/* 오류 줄의 글 바탕을 빨갛게 (TOM · 되돌리기 기록에 남기지 않음) — 앞에 칠한 것은 지움 */
static void lintMark(void) {
    if (!hEdit || !TDOC || CURD < 0 || DOCS[CURD].kind) return;
    /* 문법 오류가 먼저 · 없으면 실행 중에 난 오류 */
    int want = lintable(CURD) && DOCS[CURD].lintLn > 0 ? DOCS[CURD].lintLn - 1 : errIn(CURD) ? ERRLINE - 1 : -1;
    /* 빨간 줄일 때 친 글자는 빨간 배경을 물려받고, 지운 뒤에도 입력 위치 서식에 남아 다음에 친 글자가 빨개짐 (오류
     *   없음인데 'Pos' 만 빨감)
       → 이른 return 없이 늘 문서 전체 배경을 지우고 입력 위치 서식도 지움 */
    COLORING = 1;
    DWORD em = (DWORD)SendMessageW(hEdit, EM_SETEVENTMASK, 0, 0);
    long fz = 0;
    TDOC->lpVtbl->Undo(TDOC, tomSuspend, NULL);
    TDOC->lpVtbl->Freeze(TDOC, &fz);
    GETTEXTLENGTHEX gl = {GTL_NUMCHARS | GTL_PRECISE, 1200};
    long all = (long)SendMessageW(hEdit, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    ITextRange *r = NULL;
    ITextFont *f = NULL;
    if (SUCCEEDED(TDOC->lpVtbl->Range(TDOC, 0, all, &r)) && r) {
        if (SUCCEEDED(r->lpVtbl->GetFont(r, &f)) && f) {
            f->lpVtbl->SetBackColor(f, -9999997 /* tomAutoColor */);
            f->lpVtbl->Release(f);
        }
        r->lpVtbl->Release(r);
    }
    LINTMARKED = -1;
    int n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0);
    if (want >= 0 && want < n) {
        long a = (long)SendMessageW(hEdit, EM_LINEINDEX, want, 0),
             b = want + 1 < n ? (long)SendMessageW(hEdit, EM_LINEINDEX, want + 1, 0) : all;
        if (b > a && SUCCEEDED(TDOC->lpVtbl->Range(TDOC, a, b, &r)) && r) {
            if (SUCCEEDED(r->lpVtbl->GetFont(r, &f)) && f) {
                f->lpVtbl->SetBackColor(f, (long)mix(TH.bg, CR_RED, 95));
                f->lpVtbl->Release(f);
            }
            r->lpVtbl->Release(r);
        }
        LINTMARKED = want;
    }
    TDOC->lpVtbl->Unfreeze(TDOC, &fz);
    TDOC->lpVtbl->Undo(TDOC, tomResume, NULL);
    /* 입력 위치 (빈 선택) 의 배경 서식 = 자동 — 다음에 치는 글자가 빨간 배경을 물려받지 않게 */
    {
        CHARRANGE cs;
        SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cs);
        if (cs.cpMin == cs.cpMax) {
            CHARFORMAT2W cf;
            ZeroMemory(&cf, sizeof cf);
            cf.cbSize = sizeof cf;
            cf.dwMask = CFM_BACKCOLOR;
            cf.dwEffects = CFE_AUTOBACKCOLOR;
            SendMessageW(hEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
        }
    }
    SendMessageW(hEdit, EM_SETEVENTMASK, 0, em);
    COLORING = 0;
    if (hGut) InvalidateRect(hGut, NULL, FALSE);
}

/* 결과 → 그 문서 (돌려줌: 오류 줄 · 0 = 없음 · -1 = 검사 못 함) */
static int lintApply(LintRes *r) {
    int i = -1;
    for (int k = 0; k < NDOCS; k++)
        if (!_wcsicmp(DOCS[k].path, r->path)) i = k;
    int ln = -1;
    if (i >= 0 && r->ran && r->out) {
        ln = 0;
        wchar_t msg[160] = L"";
        for (wchar_t *s = r->out, *nx; s && *s; s = nx) {
            nx = wcschr(s, L'\n');
            if (nx) *nx++ = 0;
            wchar_t full[MAX_PATH];
            int l = 0;
            if (wcsstr(s, L"✖") && parseErr(s, full, &l) && l > 0 && !_wcsicmp(full, r->path)) {
                wchar_t *m = wcsstr(s, L"  ");
                m = m ? m + 2 : L"";
                while (*m == L' ') m++;
                size_t ml = wcslen(m);
                while (ml && (m[ml - 1] == L'\r' || m[ml - 1] == L' ')) m[--ml] = 0;
                wcsncpy(msg, m, 159);
                msg[159] = 0;
                ln = l;
                break;
            }
        }
        if (DOCS[i].ver == r->ver) {
            int was = DOCS[i].lintLn;
            DOCS[i].lintVer = r->ver;
            DOCS[i].lintLn = ln;
            DOCS[i].lintGen = r->gen;
            wcscpy(DOCS[i].lintMsg, msg);
            if (i == CURD) {
                lintMark();
                if (ln > 0) status(T(S_LINT_ERR), baseName(DOCS[i].path), ln, msg);
                else if (was > 0) status(T(S_LINT_OK), baseName(DOCS[i].path));
            }
            if (SELFTEST) logLine(L"[selftest] lint %ls %d", baseName(DOCS[i].path), ln);
        }
    }
    free(r->out);
    free(r);
    return ln;
}

static void lintStart(int i) {
    if (!lintable(i) || lintFresh(i)) return;
    if (InterlockedCompareExchange(&LINTBUSY, 1, 0)) {
        LINTAGAIN = 1;
        return;
    } /* 검사 중이면 끝난 뒤 한 번 더 */
    /* 처음 한 번은 실행기를 만드느라 오래 걸림 */
    LintJob *j = lintJob(i, L"live.jb", 300000, 0);
    if (!j) {
        LINTBUSY = 0;
        return;
    }
    HANDLE t = CreateThread(NULL, 0, lintThread, j, 0, NULL);
    if (t) CloseHandle(t);
    else {
        lintFree(j);
        LINTBUSY = 0;
    }
}

static void lintDone(LintRes *r) {
    lintApply(r);
    if (LINTAGAIN) {
        LINTAGAIN = 0;
        lintStart(CURD);
    } else if (ASPEND) {
        ASPEND = 0;
        autosaveNow();
    }
}

/* 저장 직전: 지금 글을 검사한 결과가 없으면 기다려서 검사 (≤ waitMs · 넘으면 -1 = 막지 않음) */
static int lintNow(int i, DWORD waitMs) {
    if (!lintable(i)) return 0;
    if (i == CURD) docStash();
    if (lintFresh(i)) return DOCS[i].lintLn;
    /* 뒤에서 도는 검사와 실행기 (-live.exe) 를 같이 쓰지 않게 */
    DWORD t0 = GetTickCount();
    while (LINTBUSY && GetTickCount() - t0 < waitMs) Sleep(20);
    if (LINTBUSY) return -1;
    if (lintFresh(i)) return DOCS[i].lintLn;
    DWORD used = GetTickCount() - t0, left = used + 1500 < waitMs ? waitMs - used : 1500;
    LintJob *j = lintJob(i, L"live-save.jb", left, waitMs <= LINT_SAVE_MS);
    if (!j) return 0;
    InterlockedExchange(&LINTBUSY, 1);
    HCURSOR oc = SetCursor(LoadCursor(NULL, IDC_WAIT));
    LintRes *r = lintRun(j);
    SetCursor(oc);
    LINTBUSY = 0;
    return lintApply(r);
}

static void lintShown(int i) { /* 탭을 보일 때: SetWindowText 로 서식이 지워졌으니 다시 칠함 */
    LINTMARKED = -1;
    if (ERRVER < 0 && errIn(i)) ERRVER = DOCS[i].ver;
    if (errIn(i)) {
        lintMark();
        status(T(S_LINT_ERR), baseName(ERRPATH), ERRLINE, ERRMSG);
    }
    if (!lintable(i)) return;
    /* 탭을 열 때 새로 검사하지 않음 (저장할 때만) — 지난 검사가 오류였고 그 뒤 다른 파일을 고쳤으면 다시 */
    if (DOCS[i].lintVer == DOCS[i].ver && !lintFresh(i)) lintStart(i);
    if (DOCS[i].lintVer == DOCS[i].ver) {
        lintMark();
        if (DOCS[i].lintLn > 0) status(T(S_LINT_ERR), baseName(DOCS[i].path), DOCS[i].lintLn, DOCS[i].lintMsg);
    }
}
