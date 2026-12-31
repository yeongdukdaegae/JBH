/* j05_sublang.c — C · C++ · C# 하위 언어 컴파일 · 확장 표
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static void csBuild(const char *pd, SrcLib *S);

static SrcLib *srcLibs(const char *pd, int *count, int allowCs) {
    SrcLib *v = NULL;
    int n = 0;
    PList pl = {NULL, 0};
    projScan(pd, "", &pl);
    for (int i = 0; i < pl.n; i++) {
        if (!endsWith(pl.path[i], ".jb") && !endsWith(pl.path[i], ".jbl")) continue;
        char *fp = fmtdup("%s/%s", pd, pl.path[i]);
        size_t tl;
        char *tx = (char *)readAll(fp, &tl);
        free(fp);
        if (!tx) continue;
        for (char *q = tx; (q = strstr(q, "se")); q++) {
            if (q == tx || (q[-1] != 'U' && q[-1] != 'u') ||
                (q - 1 > tx && (isalnum((unsigned char)q[-2]) || q[-2] == '_')))
                continue;
            char *r = q + 2;
            if (!isspace((unsigned char)*r)) continue;
            while (isspace((unsigned char)*r)) r++;
            int cpp = !strncmp(r, "cpp", 3) && isspace((unsigned char)r[3]),
                c = *r == 'c' && isspace((unsigned char)r[1]),
                cs = !strncmp(r, "cs", 2) && isspace((unsigned char)r[2]);
            if (!cpp && !c && !cs) continue;
            r += cpp ? 3 : cs ? 2 : 1;
            while (isspace((unsigned char)*r)) r++;
            if (*r != '"') continue;
            char *e = strchr(r + 1, '"');
            if (!e) continue;
            char *path = xalloc(e - r);
            memcpy(path, r + 1, e - r - 1);
            path[e - r - 1] = 0;
            char *pp = path;
            while (pp[0] == '.' && pp[1] == '/') pp += 2;
            int dup = 0;
            for (int k = 0; k < n; k++)
                if (!strcmp(v[k].path, pp)) dup = 1;
            if (dup || !okRelPath(pp)) {
                free(path);
                continue;
            }
            if (cs) {
                if (!endsWith(pp, ".cs")) die("%s: Use cs 에는 .cs 파일을 적습니다 (받은 것: \"%s\")", pl.path[i], pp);
                if (!allowCs)
                    die("%s: Use cs (C# 하위 언어) 는 EXE 에서만 씁니다 — HTML · APK 로는 내보낼 수 없습니다 (웹에서는 C# 을 백엔드로: sdk/bridge/JdhBridge.cs)",
                        pl.path[i]);
            } else if (cpp != endsWith(pp, ".cpp") || (!cpp && !endsWith(pp, ".c")))
                die("%s: Use %s 에는 %s 파일을 적습니다 (받은 것: \"%s\")", pl.path[i], cpp ? "cpp" : "c",
                    cpp ? ".cpp" : ".c", pp);
            v = realloc(v, sizeof(SrcLib) * (n + 1));
            v[n].path = xdup(pp);
            v[n].id = srcId(pp);
            v[n].jbx = NULL;
            v[n].cs = cs;
            n++;
            free(path);
        }
        free(tx);
    }
    /* JAW_MAIN 이 있는 .c · .cpp = 흐름 (jaw.setup · sendto · setUpJaw · 시작 파일) — Use c 가 없어도 컴파일해 넣음
     * */
    for (int i = 0; i < pl.n; i++) {
        const char *pp = pl.path[i];
        if (!endsWith(pp, ".c") && !endsWith(pp, ".cpp")) continue;
        int dup = 0;
        for (int k = 0; k < n; k++)
            if (!strcmp(v[k].path, pp)) dup = 1;
        if (dup || !okRelPath(pp)) continue;
        char *fp = fmtdup("%s/%s", pd, pp);
        char *tx = (char *)readAll(fp, NULL);
        free(fp);
        if (!tx) continue;
        if (strstr(tx, "JAW_MAIN")) {
            v = realloc(v, sizeof(SrcLib) * (n + 1));
            v[n].path = xdup(pp);
            v[n].id = srcId(pp);
            v[n].jbx = NULL;
            v[n].cs = 0;
            n++;
        }
        free(tx);
    }
    for (int k = 0; k < n; k++) {
        SrcLib *S = &v[k];
        if (S->cs) {
            csBuild(pd, S);
            continue;
        }
        char *src = fmtdup("%s/%s", pd, S->path);
        struct stat st;
        if (stat(src, &st) || !S_ISREG(st.st_mode))
            die("Use %s \"%s\": 프로젝트에 그 파일이 없습니다", endsWith(S->path, ".cpp") ? "cpp" : "c", S->path);
        char *dir = fmtdup("%s/build/jdh/src/%s", pd, S->id), *out = fmtdup("%s.jbx", dir), *kp = fmtdup("%s.key", dir);
        char *key =
            fmtdup("jdh %s\n%s %lld %lld\n", JDH_VERSION, S->path, (long long)st.st_size, (long long)st.st_mtime);
        size_t kl = 0;
        unsigned char *kb = isFile(kp) && isFile(out) ? readAll(kp, &kl) : NULL;
        S->jbx = out;
        if (kb && kl == strlen(key) && !memcmp(kb, key, kl)) {
            free(kb);
            continue;
        } /* 바뀌지 않았으면 다시 굽지 않음 */
        free(kb);
        /* JB_EXPORT 선언 읽기 */
        size_t sl;
        char *raw = (char *)readAll(src, &sl), *t = cStrip(raw);
        const char *base = strrchr(S->path, '/') ? strrchr(S->path, '/') + 1 : S->path;
        int isCpp = endsWith(S->path, ".cpp");
        char *
            cmds = xdup(""),
           *wrap = fmtdup(
               "/* jdh 가 만든 파일 — %s 의 JB_EXPORT 함수를 엔진에 잇는 곳 */\n#include \"jdh.h\"\n#include <stdbool.h>\n",
               S->path);
        int nf = 0;
        for (char *q = t; (q = strstr(q, "JB_EXPORT")); q += 9) {
            if ((q > t && (isalnum((unsigned char)q[-1]) || q[-1] == '_')) || isalnum((unsigned char)q[9]) ||
                q[9] == '_')
                continue;
            int line = 1;
            for (char *z = t; z < q; z++)
                if (*z == '\n') line++;
            char *lp = strchr(q, '('), *rp = lp ? strchr(lp, ')') : NULL;
            if (!lp || !rp)
                die("%s:%d  JB_EXPORT 뒤에는 함수 선언이 와야 합니다 (예: JB_EXPORT int add(int a, int b) { … })",
                    S->path, line);
            char head[256];
            size_t hl = lp - (q + 9);
            if (hl >= sizeof head) hl = sizeof head - 1;
            memcpy(head, q + 9, hl);
            head[hl] = 0;
            char *ne = head + strlen(head);
            while (ne > head && isspace((unsigned char)ne[-1])) ne--;
            *ne = 0;
            char *nb = ne;
            while (nb > head && (isalnum((unsigned char)nb[-1]) || nb[-1] == '_')) nb--;
            char name[128];
            snprintf(name, sizeof name, "%s", nb);
            *nb = 0;
            if (!*name || !okName(name)) die("%s:%d  JB_EXPORT 함수의 이름을 읽을 수 없습니다", S->path, line);
            char rt[256];
            snprintf(rt, sizeof rt, "%s", head);
            char rtc[256];
            snprintf(rtc, sizeof rtc, "%s", rt);
            squash(rtc);
            const char *jr = cType(rt, 1);
            if (!jr)
                die("%s:%d  '%s' 의 돌려주는 형식 '%s' 은(는) 쓸 수 없습니다 (int · bool · double · const char * · void)",
                    S->path, line, name, rtc);
            char ps[1024];
            size_t pn = rp - lp - 1;
            if (pn >= sizeof ps) die("%s:%d  '%s' 의 인자가 너무 깁니다", S->path, line, name);
            memcpy(ps, lp + 1, pn);
            ps[pn] = 0;
            char pchk[1024];
            snprintf(pchk, sizeof pchk, "%s", ps);
            squash(pchk);
            char *jp = xdup(""), *wp = xdup(""), *wc = xdup("");
            int np = 0, nw = 0;
            char tys[24][256];
            int nty = 0; /* 인자마다 형식 (이름은 뗌) */
            if (*pchk && strcmp(pchk, "void"))
                for (char *tok = strtok(ps, ","); tok && nty < 24; tok = strtok(NULL, ",")) {
                    char pt[256];
                    snprintf(pt, sizeof pt, "%s", tok);
                    squash(pt);
                    char *pe = pt + strlen(pt), *pb = pe;
                    while (pb > pt && (isalnum((unsigned char)pb[-1]) || pb[-1] == '_')) pb--;
                    snprintf(tys[nty], sizeof tys[nty], "%s", pt);
                    if (pb > pt && (pb[-1] == ' ' || pb[-1] == '*')) tys[nty][pb - pt] = 0; /* 끝의 이름을 뗌 */
                    nty++;
                }
            for (int q = 0; q < nty; q++) {
                char tyc[256];
                snprintf(tyc, sizeof tyc, "%s", tys[q]);
                squash(tyc);
                const char *jt = cType(tys[q], 0);
                if (!jt)
                    die("%s:%d  '%s' 의 %d번째 인자 형식 '%s' 은(는) "
                        "쓸 수 없습니다 (int · bool · double · const char * · jb_ints · jb_floats · jb_strs + int 개수 · jb_matrix + "
                        "int 행 · int 열 · jb_json · jb_buf)",
                        S->path, line, name, q + 1, tyc);
                if (np >= 8) die("%s:%d  '%s' 의 인자는 8개까지입니다", S->path, line, name);
                const char *sep = np ? "," : "", *ws = nw ? ", " : "";
                if (jt[0] == '@') { /* 배열 + 개수 · 행렬 + 행 · 열 */
                    int mat = !strcmp(jt, "@matrix"), need = mat ? 2 : 1;
                    for (int r = 1; r <= need; r++) {
                        char nx[256];
                        snprintf(nx, sizeof nx, "%s", q + r < nty ? tys[q + r] : "");
                        squash(nx);
                        if (strcmp(nx, "int"))
                            die("%s:%d  '%s': %s 뒤에는 %s 가 와야 합니다", S->path, line, name, tyc,
                                mat ? "int 행, int 열" : "int 개수");
                    }
                    const char *ct = !strcmp(jt, "@float") || mat ? "const double *"
                                     : !strcmp(jt, "@string")     ? "const char *const *"
                                                                  : "const int *";
                    if (mat) {
                        jp = catf(jp, "%s\"matrix[..., ...]\"", sep);
                        wp = catf(wp, "%s%s a%d, int a%d, int a%d", ws, ct, nw, nw + 1, nw + 2);
                        wc = catf(wc, "%sa%d, a%d, a%d", ws, nw, nw + 1, nw + 2);
                        nw += 3;
                        q += 2;
                    } else {
                        jp = catf(jp, "%s\"[%s, ...]\"", sep, jt + 1);
                        wp = catf(wp, "%s%s a%d, int a%d", ws, ct, nw, nw + 1);
                        wc = catf(wc, "%sa%d, a%d", ws, nw, nw + 1);
                        nw += 2;
                        q += 1;
                    }
                    np++;
                    continue;
                }
                if (!strcmp(jt, "buffer")) {
                    jp = catf(jp, "%s\"buffer\"", sep);
                    wp = catf(wp, "%svoid *a%d, int a%d", ws, nw, nw + 1);
                    wc = catf(wc, "%s(jb_buf){a%d, a%d}", ws, nw, nw + 1);
                    nw += 2;
                    np++;
                    continue;
                }
                const char *jc = !strcmp(jt, "float")                               ? "double"
                                 : !strcmp(jt, "string") || !strcmp(jt, "compound") ? "const char *"
                                                                                    : "int";
                jp = catf(jp, "%s\"%s\"", sep, jt);
                wp = catf(wp, "%s%s a%d", ws, jc, nw);
                wc = catf(wc, "%s%sa%d", ws, !strcmp(jt, "bit") ? "(bool)" : "", nw);
                nw++;
                np++;
            }
            /* 원래 함수의 C 선언 (C++ 도 extern "C" 이름이라 C 로 부를 수 있음) */
            char *proto = xdup("");
            {
                char pp2[1024];
                size_t pn2 = rp - lp - 1;
                memcpy(pp2, lp + 1, pn2);
                pp2[pn2] = 0;
                char *pt2 = cStrip(pp2);
                squash(pt2);
                proto = catf(proto, "%s %s(%s);\n", rtc, name, *pt2 ? pt2 : "void");
                free(pt2);
            }
            const char *wr = !strcmp(jr, "float")                               ? "double"
                             : !strcmp(jr, "string") || !strcmp(jr, "compound") ? "const char *"
                                                                                : "int";
            wrap = catf(wrap, "%s", proto);
            if (*jr)
                wrap = catf(wrap, "JDH_FUNCTION(%s, %s, %s) { return %s%s(%s); }\n", wr, name, np ? wp : "void",
                            !strcmp(jr, "bit") ? "(int)" : "", name, wc);
            else wrap = catf(wrap, "JDH_COMMAND(%s, %s) { %s(%s); }\n", name, np ? wp : "void", name, wc);
            cmds = catf(cmds, "%s\"%s\":{\"params\":[%s]%s%s%s}", nf ? "," : "", name, jp, *jr ? ",\"returns\":\"" : "",
                        jr, *jr ? "\"" : "");
            nf++;
            free(jp);
            free(wp);
            free(wc);
            free(proto);
        }
        if (!nf && !strstr(t, "JAW_MAIN"))
            die("%s: JB_EXPORT 를 붙인 함수가 없습니다 — Jawbreaker 에서 부를 함수 앞에 JB_EXPORT 를 붙이세요 (#include \"jdh.h\")",
                S->path);
        mkdirs(dir);
        char *nd = fmtdup("%s/native", dir);
        mkdirs(nd);
        char *man = fmtdup(
            "{\"jdl\":1,\"id\":\"%s\",\"version\":\"0\",\"permissions\":[\"draw\",\"objects.read\",\"objects.write\",\"files.read\",\""
            "network\",\"server\"],\"requires\":{\"engine\":\">=1.8\"},\"commands\":{%s},\"native\":[\"native/%s\",\"native/jb_wr"
            "ap.c\"]}",
            S->id, cmds, base);
        char *p1 = fmtdup("%s/jdl.json", dir), *p2 = fmtdup("%s/%s", nd, base), *p3 = fmtdup("%s/jb_wrap.c", nd);
        writeAll(p1, man, strlen(man));
        writeAll(p2, raw, sl);
        writeAll(p3, wrap, strlen(wrap));
        (void)isCpp;
        printf("  %s → 함수 %d개를 굽습니다\n", S->path, nf);
        if (cmdLibBuild(dir, out)) die("%s 을(를) 컴파일하지 못했습니다 (위 메시지를 확인하세요)", S->path);
        writeAll(kp, key, strlen(key));
        free(raw);
        free(t);
        free(cmds);
        free(wrap);
        free(man);
        free(p1);
        free(p2);
        free(p3);
        free(nd);
    }
    *count = n;
    return v;
}

/* C# 하위 언어 (EXE 만): Use cs "lib/X.cs" call al;  — [JbExport] 를 붙인 정적 메서드를 jdh 가 읽어
 *   ① UnmanagedCallersOnly 받침 (JbExports.g.cs) 을 만들어 .NET NativeAOT 로 네이티브 DLL (<id>.dll) 을 만들고
 *   ② 그 DLL 을 불러 부르는 jb_wrap.c 와 jdl.json 을 .jbx (wasm 없음 · "lang": "cs") 로 묶음 → EXE 는 다른
 *     라이브러리와 같은 길 · DLL 은 실행 파일 옆에
 *   형식: int · bool · double · string · void (C# 쪽) */
static const char *csType(char *t, int ret) {
    squash(t);
    if (!strcmp(t, "int") || !strcmp(t, "Int32") || !strcmp(t, "System.Int32")) return "int";
    if (!strcmp(t, "double") || !strcmp(t, "Double")) return "float";
    if (!strcmp(t, "bool") || !strcmp(t, "Boolean")) return "bit";
    if (!strcmp(t, "string") || !strcmp(t, "String")) return "string";
    if (ret && !strcmp(t, "void")) return "";
    return NULL;
}

static void jbxPack(const char *out, const char **names, const char **datas,
                    int n) { /* "JBLX" · 개수 · (이름 · 내용)… */
    FILE *f = fopen(out, "wb");
    if (!f) die("파일을 쓸 수 없습니다: %s", out);
    fwrite("JBLX", 1, 4, f);
    put32(f, (uint32_t)n);
    for (int i = 0; i < n; i++) {
        put32(f, (uint32_t)strlen(names[i]));
        fputs(names[i], f);
        put32(f, (uint32_t)strlen(datas[i]));
        fputs(datas[i], f);
    }
    fclose(f);
}

static void csBuild(const char *pd, SrcLib *S) {
    char *src = fmtdup("%s/%s", pd, S->path);
    struct stat st;
    if (stat(src, &st) || !S_ISREG(st.st_mode)) die("Use cs \"%s\": 프로젝트에 그 파일이 없습니다", S->path);
    char *dir = fmtdup("%s/build/jdh/src/%s", pd, S->id), *out = fmtdup("%s.jbx", dir), *kp = fmtdup("%s.key", dir),
         *dll = fmtdup("%s/out/%s.dll", dir, S->id);
    char *key =
        fmtdup("jdh %s cs\n%s %lld %lld\n", JDH_VERSION, S->path, (long long)st.st_size, (long long)st.st_mtime);
    S->jbx = out;
    CSDLL = realloc(CSDLL, sizeof(char *) * (NCSDLL + 1));
    CSDLL[NCSDLL++] = dll;
    size_t kl = 0;
    unsigned char *kb = isFile(kp) && isFile(out) && isFile(dll) ? readAll(kp, &kl) : NULL;
    if (kb && kl == strlen(key) && !memcmp(kb, key, kl)) {
        free(kb);
        return;
    }
    free(kb);
    size_t sl;
    char *raw = (char *)readAll(src, &sl), *t = cStrip(raw);
    const char *base = strrchr(S->path, '/') ? strrchr(S->path, '/') + 1 : S->path;
    char ns[256] = "";
    {
        char *q = strstr(t, "namespace ");
        if (q) {
            q += 10;
            while (isspace((unsigned char)*q)) q++;
            size_t k = 0;
            while (k < sizeof ns - 1 && (isalnum((unsigned char)q[k]) || q[k] == '_' || q[k] == '.')) {
                ns[k] = q[k];
                k++;
            }
            ns[k] = 0;
        }
    }
    char *shim = fmtdup(
        "// jdh 가 만든 파일 — %s 의 [JbExport] 메서드를 네이티브로 내보내는 받침\nusing System;\nusing System.Runtime.InteropServices;\n"
        "[AttributeUsage(AttributeTargets.Method)] public sealed class JbExportAttribute : Attribute { }\n"
        "static unsafe class __JbExports {\n    static IntPtr __s, __e;\n"
        "    static IntPtr __keep(string s) { if (__s != IntPtr.Zero) Marshal.FreeCoTaskMem(__s); "
        "__s = Marshal.StringToCoTaskMemUTF8(s ?? \"\"); return __s; }\n"
        "    static void __err(Exception x) { if (__e != IntPtr.Zero) Marshal.FreeCoTaskMem(__e); "
        "__e = Marshal.StringToCoTaskMemUTF8(x.GetType().Name + \": \" + x.Message); }\n"
        "    [UnmanagedCallersOnly(EntryPoint = \"jbcs__err\")] static IntPtr jbcs__err() { var e = __e; "
        "__e = IntPtr.Zero; return e; }   // 마지막 예외 (C 가 읽고 그 줄 오류로)\n",
        S->path);
    char *wrap = fmtdup(
        "/* jdh 가 만든 파일 — %s.dll (C# NativeAOT) "
        "의 함수를 엔진에 잇는 곳 */\n#include \"jdh.h\"\n#ifdef _WIN32\n#include <windows.h>\n#include <string.h>\n"
        "static HMODULE M; static const char *(*E_)(void);\n"
        "static void *fn(const char *n) {\n    if (!M) { char p[MAX_PATH + 64]; "
        "DWORD k = GetModuleFileNameA(NULL, p, MAX_PATH); "
        "while (k && p[k - 1] != '\\\\' && p[k - 1] != '/') k--; p[k] = 0; strcat(p, \"%s.dll\");\n"
        "        M = LoadLibraryA(p); if (!M) { jdh_error(\"C# DLL (%s.dll) 을 실행 파일 옆에서 찾지 못했습니다\"); return 0; "
        "} E_ = (const char *(*)(void))GetProcAddress(M, \"jbcs__err\"); }\n"
        "    void *f = (void *)GetProcAddress(M, n); if (!f) jdh_error(\"C# DLL 에 함수가 없습니다\"); return f;\n}\n"
        "static void chk(void) { const char *e = E_ ? E_() : 0; if (e) jdh_error(e); "
        "}\n#define JBCS_OK 1\n#else\nstatic void *fn(const char *n) { (void)n; "
        "jdh_error(\"C# 하위 언어 (Use cs) 는 Windows EXE 에서만 됩니다\"); return 0; }\nstatic void chk(void) { "
        "}\n#define JBCS_OK 0\n#endif\n",
        S->id, S->id, S->id);
    char *cmds = xdup("");
    int nf = 0;
    for (char *q = t; (q = strstr(q, "[JbExport]")); q += 10) {
        int line = 1;
        for (char *z = t; z < q; z++)
            if (*z == '\n') line++;
        char cls[128] = "";
        for (char *z = t; (z = strstr(z, "class ")) && z < q; z += 6) {
            if (z > t && (isalnum((unsigned char)z[-1]) || z[-1] == '_')) continue;
            char *w = z + 6;
            while (isspace((unsigned char)*w)) w++;
            size_t k = 0;
            while (k < sizeof cls - 1 && (isalnum((unsigned char)w[k]) || w[k] == '_')) {
                cls[k] = w[k];
                k++;
            }
            cls[k] = 0;
        }
        if (!*cls) die("%s:%d  [JbExport] 메서드는 클래스 안에 있어야 합니다", S->path, line);
        char *lp = strchr(q, '('), *rp = lp ? strchr(lp, ')') : NULL;
        if (!lp || !rp) die("%s:%d  [JbExport] 뒤에는 public static 메서드가 와야 합니다", S->path, line);
        char head[512];
        size_t hl = lp - (q + 10);
        if (hl >= sizeof head) hl = sizeof head - 1;
        memcpy(head, q + 10, hl);
        head[hl] = 0;
        /* 다른 특성 [ ] 는 지움 */
        for (char *z = head; (z = strchr(z, '['));) {
            char *e = strchr(z, ']');
            if (!e) break;
            memset(z, ' ', e - z + 1);
        }
        char *ne = head + strlen(head);
        while (ne > head && isspace((unsigned char)ne[-1])) ne--;
        *ne = 0;
        char *nb = ne;
        while (nb > head && (isalnum((unsigned char)nb[-1]) || nb[-1] == '_')) nb--;
        char name[128];
        snprintf(name, sizeof name, "%s", nb);
        *nb = 0;
        if (!strstr(head, "static")) die("%s:%d  [JbExport] '%s' 은(는) static 메서드여야 합니다", S->path, line, name);
        char rt[256];
        snprintf(rt, sizeof rt, "%s", head);
        for (const char *kw[] = {"public", "internal", "static", "private", "unsafe", NULL}, **w = kw; *w; w++)
            for (char *z; (z = strstr(rt, *w));) memset(z, ' ', strlen(*w));
        char rtc[256];
        snprintf(rtc, sizeof rtc, "%s", rt);
        squash(rtc);
        const char *jr = csType(rt, 1);
        if (!jr || !okName(name))
            die("%s:%d  '%s' 의 돌려주는 형식 '%s' 은(는) 쓸 수 없습니다 (int · bool · double · string · void)",
                S->path, line, name, rtc);
        char ps[1024];
        size_t pn = rp - lp - 1;
        if (pn >= sizeof ps) die("%s:%d  '%s' 의 인자가 너무 깁니다", S->path, line, name);
        memcpy(ps, lp + 1, pn);
        ps[pn] = 0;
        char pchk[1024];
        snprintf(pchk, sizeof pchk, "%s", ps);
        squash(pchk);
        char *jp = xdup(""), *sp = xdup(""), *sc = xdup(""), *cp = xdup(""), *cc = xdup(""), *cw = xdup("");
        int np = 0;
        if (*pchk)
            for (char *tok = strtok(ps, ","); tok; tok = strtok(NULL, ",")) {
                char pt[256];
                snprintf(pt, sizeof pt, "%s", tok);
                squash(pt);
                char *pe = pt + strlen(pt), *pb = pe;
                while (pb > pt && (isalnum((unsigned char)pb[-1]) || pb[-1] == '_')) pb--;
                char ty[256];
                snprintf(ty, sizeof ty, "%s", pt);
                if (pb > pt) ty[pb - pt] = 0;
                char tyc[256];
                snprintf(tyc, sizeof tyc, "%s", ty);
                squash(tyc);
                const char *jt = csType(ty, 0);
                if (!jt)
                    die("%s:%d  '%s' 의 %d번째 인자 형식 '%s' 은(는) 쓸 수 없습니다 (int · bool · double · string)",
                        S->path, line, name, np + 1, tyc);
                if (np >= 8) die("%s:%d  '%s' 의 인자는 8개까지입니다", S->path, line, name);
                const char *sty = !strcmp(jt, "float") ? "double" : !strcmp(jt, "string") ? "IntPtr" : "int";
                const char *cty = !strcmp(jt, "float") ? "double" : !strcmp(jt, "string") ? "const char *" : "int";
                jp = catf(jp, "%s\"%s\"", np ? "," : "", jt);
                sp = catf(sp, "%s%s a%d", np ? ", " : "", sty, np);
                sc = catf(sc, "%s%s", np ? ", " : "",
                          !strcmp(jt, "string") ? fmtdup("Marshal.PtrToStringUTF8(a%d) ?? \"\"", np)
                          : !strcmp(jt, "bit")  ? fmtdup("a%d != 0", np)
                                                : fmtdup("a%d", np));
                cp = catf(cp, "%s%s a%d", np ? ", " : "", cty, np);
                cc = catf(cc, "%sa%d", np ? ", " : "", np);
                cw = catf(cw, "%s%s", np ? ", " : "", cty);
                np++;
            }
        char full[512];
        snprintf(full, sizeof full, "global::%s%s%s.%s", ns, *ns ? "." : "", cls, name);
        const char *sret = !strcmp(jr, "float") ? "double" : !strcmp(jr, "string") ? "IntPtr" : !*jr ? "void" : "int";
        const char *conv = !strcmp(jr, "string") ? "__keep(%s)" : !strcmp(jr, "bit") ? "(%s ? 1 : 0)" : "%s";
        char callx[700];
        snprintf(callx, sizeof callx, "%s(%s)", full, sc);
        char retx[900];
        snprintf(retx, sizeof retx, conv, callx);
        shim = catf(shim,
                    "    [UnmanagedCallersOnly(EntryPoint = \"jbcs_%s\")] static %s jbcs_%s(%s) { try { %s%s; } "
                    "catch (Exception x) { __err(x); %s } }\n",
                    name, sret, name, sp, *jr ? "return " : "", *jr ? retx : callx,
                    *jr ? (!strcmp(jr, "string")  ? "return IntPtr.Zero;"
                           : !strcmp(jr, "float") ? "return 0.0;"
                                                  : "return 0;")
                        : "");
        const char *cr = !strcmp(jr, "float")    ? "double"
                         : !strcmp(jr, "string") ? "const char *"
                         : !*jr                  ? "void"
                                                 : "int";
        if (*jr)
            wrap = catf(
                wrap,
                "JDH_FUNCTION(%s, %s, %s) { static %s (*f)(%s); if (!f) f = (%s (*)(%s))fn(\"jbcs_%s\"); %s r = f(%s); chk(); return r%s; }\n",
                cr, name, np ? cp : "void", cr, np ? cw : "void", cr, np ? cw : "void", name, cr, cc,
                !strcmp(jr, "string") ? " ? r : \"\"" : "");
        else
            wrap = catf(
                wrap,
                "JDH_COMMAND(%s, %s) { static void (*f)(%s); if (!f) f = (void (*)(%s))fn(\"jbcs_%s\"); f(%s); chk(); }\n",
                name, np ? cp : "void", np ? cw : "void", np ? cw : "void", name, cc);
        cmds = catf(cmds, "%s\"%s\":{\"params\":[%s]%s%s%s}", nf ? "," : "", name, jp, *jr ? ",\"returns\":\"" : "", jr,
                    *jr ? "\"" : "");
        nf++;
        free(jp);
        free(sp);
        free(sc);
        free(cp);
        free(cc);
        free(cw);
    }
    if (!nf)
        die("%s: [JbExport] 를 붙인 메서드가 없습니다 — Jawbreaker 에서 부를 public static 메서드 앞에 [JbExport] 를 붙이세요",
            S->path);
    shim = catf(shim, "}\n");
    mkdirs(dir);
    char *csproj = fmtdup(
        "<Project Sdk=\"Microsoft.NET.Sdk\">\n  <PropertyGroup>\n    <TargetFramework>net8.0</TargetFramework>\n  "
        "  <OutputType>Library</OutputType>\n    <PublishAot>true</PublishAot>\n    "
        "<NativeLib>Shared</NativeLib>\n"
        "    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>\n    "
        "<InvariantGlobalization>true</InvariantGlobalization>\n    <ImplicitUsings>enable</ImplicitUsings>\n  "
        "  <Nullable>disable</Nullable>\n    <AssemblyName>%s</AssemblyName>\n    "
        "<RuntimeIdentifier>win-x64</RuntimeIdentifier>\n  </PropertyGroup>\n</Project>\n",
        S->id);
    char *p1 = fmtdup("%s/%s.csproj", dir, S->id), *p2 = fmtdup("%s/%s", dir, base),
         *p3 = fmtdup("%s/JbExports.g.cs", dir);
    writeAll(p1, csproj, strlen(csproj));
    writeAll(p2, raw, sl);
    writeAll(p3, shim, strlen(shim));
    printf("  %s → C# 메서드 %d개를 NativeAOT 로 컴파일합니다 (처음에는 몇 분 걸릴 수 있습니다)…\n", S->path, nf);
    if (run("dotnet --version >NUL 2>&1") && run("dotnet --version > /dev/null 2>&1"))
        die("C# 하위 언어 (Use cs) 를 쓰려면 .NET SDK 8 이상이 필요합니다 — https://dot.net 에서 설치하십시오");
    char *cmd = fmtdup("dotnet publish \"%s\" -c Release -r win-x64 -o \"%s/out\" --nologo -v q", p1, dir);
    remove(dll);
    if (run(cmd) || !isFile(dll))
        die("%s 을(를) NativeAOT 로 컴파일하지 못했습니다 (위 메시지를 확인하세요 · Visual Studio 의 C++ 도구가 필요합니다)",
            S->path);
    char *man = fmtdup(
        "{\"jdl\":1,\"id\":\"%s\",\"version\":\"0\",\"lang\":\"cs\",\"permissions\":[],\"requires\":{\"engine\":\">=1.8\"},\"command"
        "s\":{%s},\"native\":[\"native/jb_wrap.c\"]}",
        S->id, cmds);
    const char *nm[2] = {"jdl.json", "native/jb_wrap.c"}, *dt[2] = {man, wrap};
    jbxPack(out, nm, dt, 2);
    writeAll(kp, key, strlen(key));
    free(raw);
    free(t);
    free(shim);
    free(wrap);
    free(cmds);
    free(csproj);
    free(p1);
    free(p2);
    free(p3);
    free(cmd);
    free(man);
}

static void csCopyDlls(const char *exeOut) { /* C# DLL 을 실행 파일 옆에 */
    char *d = xdup(exeOut);
    char *s = strrchr(d, '/'), *b = strrchr(d, '\\');
    if (b > s) s = b;
    if (s) *s = 0;
    else {
        free(d);
        d = xdup(".");
    }
    for (int i = 0; i < NCSDLL; i++) {
        const char *bn = strrchr(CSDLL[i], '/') ? strrchr(CSDLL[i], '/') + 1 : CSDLL[i];
        char *to = fmtdup("%s/%s", d, bn);
        copyFile(CSDLL[i], to);
        printf("  C# DLL: %s\n", to);
        free(to);
    }
    free(d);
}

/* 사용자 라이브러리 (.jbx) → 실행기에 잇는 표 (bd/jdh_ext_gen.c) · 라이브러리 C 소스를 bd/x<번호>/ 에 풂 — EXE · wasm
 * (HTML · APK) 이 같이 씀 */
static char *genExtTable(const char *bd, char **jbx, int nj, char ***objsrcO, int **objlibO, int *nobjO) {
    char *gen =
        xdup("/* jdh build exe 가 만든 파일 — 사용자 라이브러리를 실행기에 잇는 표 */\n#include \"jdh_native.h\"\n");
    char *tbl = xdup("");
    char **objsrc = NULL;
    int *objlib = NULL;
    int nobj = 0;
    for (int li = 0; li < nj; li++) {
        int ne;
        JEnt *en = jbxEntries(jbx[li], &ne);
        JEnt *me = jent(en, ne, "jdl.json"), *we = jent(en, ne, "lib.wasm");
        if (!me) die("%s 에 선언(jdl.json)이 없습니다", jbx[li]);
        char *mt = xalloc(me->len + 1);
        memcpy(mt, me->data, me->len);
        mt[me->len] = 0;
        const char *err;
        int line;
        JV *j = jparse(mt, &err, &line);
        if (!j) die("%s 의 선언을 읽을 수 없습니다 — %s", jbx[li], err);
        const char *id = jgets(j, "id");
        if (!id) die("%s 의 선언에 id 가 없습니다", jbx[li]);
        int isCs = jgets(j, "lang") && !strcmp(jgets(j, "lang"), "cs"); /* C# 하위 언어: wasm 없음 (EXE 만) */
        if (!we && !isCs) die("%s 에 컴파일된 구현(lib.wasm)이 없습니다 — jdh lib build 로 다시 구워 주세요", jbx[li]);
        int hasInit = 0, hasFrame = 0, hasStop = 0, hasMain = 0;
        if (we) {
            int nx;
            WExp *ex = wasmExports(we->data, we->len, &nx);
            if (hostCheck(jget(j, "permissions"), exeHostMsg, jbx[li]))
                die("라이브러리 '%s' 가 선언하지 않은 권한의 기능을 씁니다 — jdh lib build 로 다시 구워 주세요", id);
            for (int q = 0; q < nx; q++) {
                if (!strcmp(ex[q].name, "jdh_init")) hasInit = 1;
                if (!strcmp(ex[q].name, "jdh_frame")) hasFrame = 1;
                if (!strcmp(ex[q].name, "jdh_stop")) hasStop = 1;
                if (!strcmp(ex[q].name, "jdh_main")) hasMain = 1;
            }
        }
        int nsrc = 0;
        for (int q = 0; q < ne; q++) {
            if (strncmp(en[q].name, "native/", 7) || !(endsWith(en[q].name, ".c") || endsWith(en[q].name, ".cpp")) ||
                strchr(en[q].name + 7, '/') || strstr(en[q].name, ".."))
                continue;
            char *ld = fmtdup("%s/x%d", bd, li);
            mkdirs(ld);
            char *fp = fmtdup("%s/%s", ld, en[q].name + 7);
            writeAll(fp, en[q].data, en[q].len);
            objsrc = realloc(objsrc, sizeof(char *) * (nobj + 1));
            objlib = realloc(objlib, sizeof(int) * (nobj + 1));
            objsrc[nobj] = fp;
            objlib[nobj++] = li;
            nsrc++;
            free(ld);
        }
        if (!nsrc) die("라이브러리 '%s' 에 C 소스가 없어 EXE 에 넣을 수 없습니다 (%s)", id, jbx[li]);
        JV *cm = jget(j, "commands"), *vs = jget(j, "values");
        int nc = cm && cm->k == J_OBJ ? cm->n : 0, nv = vs && vs->k == J_OBJ ? vs->n : 0;
        char *ct = xdup(""), *vt = xdup("");
        for (int q = 0; q < nc; q++) {
            JV *ps = jget(cm->items[q], "params");
            int np = ps && ps->k == J_ARR ? ps->n : 0;
            if (np > 8) die("라이브러리 '%s' 의 명령어 '%s': 인자는 8개까지입니다", id, cm->keys[q]);
            char *proto = xdup(""), *call = xdup(""), *codes = xdup("");
            int k = 0;
            for (int a = 0; a < np; a++) {
                const char *t = ps->items[a]->k == J_STR ? ps->items[a]->str : "int";
                PTy pt;
                if (!ptParse(t, &pt))
                    die("라이브러리 '%s' 의 명령어 '%s': 알 수 없는 인자 형식 '%s'", id, cm->keys[q], t);
                if (k + ptSlots(&pt) > 64)
                    die("라이브러리 '%s' 의 명령어 '%s': 인자가 C 에서 64칸을 넘습니다", id, cm->keys[q]);
                /* 표: {형식, 항목 수, 몇 개든, {항목 형식}, 행, 열} — 실행기의 JdhPT */
                char els[64] = "0";
                if (pt.k == PK_LIST) {
                    els[0] = 0;
                    for (int e = 0; e < pt.n; e++)
                        snprintf(els + strlen(els), sizeof els - strlen(els), "%s%d", e ? ", " : "", pt.el[e]);
                }
                codes = catf(codes, "%s{%d, %d, %d, {%s}, %d, %d}", a ? ", " : "", pt.k, pt.n, pt.var, els, pt.r, pt.c);
                const char *sep = k ? ", " : "";
                if (pt.k == PK_BUF) {
                    proto = catf(proto, "%svoid *, int", sep);
                    call = catf(call, "%s(void *)a[%d].p, a[%d].i", sep, k, k + 1);
                    k += 2;
                } else if (pt.k == PK_MAT12) {
                    proto = catf(proto, "%sdouble, double", sep);
                    call = catf(call, "%sa[%d].d, a[%d].d", sep, k, k + 1);
                    k += 2;
                } else if (pt.k == PK_LIST && pt.var) {
                    const char *pty = pt.el[0] == PK_FLOAT    ? "const double *"
                                      : pt.el[0] == PK_STRING ? "const char *const *"
                                                              : "const int *";
                    proto = catf(proto, "%s%s, int", sep, pty);
                    call = catf(call, "%s(%s)a[%d].p, a[%d].i", sep, pty, k, k + 1);
                    k += 2;
                } else if (pt.k == PK_LIST)
                    for (int e = 0; e < pt.n; e++) {
                        proto = catf(proto, "%s%s", k ? ", " : "", ptCty(pt.el[e]));
                        call = catf(call, "%sa[%d].%s", k ? ", " : "", k, slotOf(pt.el[e]));
                        k++;
                    }
                else if (pt.k == PK_MAT) {
                    proto = catf(proto, "%sconst double *", sep);
                    call = catf(call, "%s(const double *)a[%d].p", sep, k);
                    k++;
                    if (!pt.r) {
                        proto = catf(proto, ", int");
                        call = catf(call, ", a[%d].i", k);
                        k++;
                    }
                    if (!pt.c) {
                        proto = catf(proto, ", int");
                        call = catf(call, ", a[%d].i", k);
                        k++;
                    }
                } else {
                    proto = catf(proto, "%s%s", sep, ptCty(pt.k));
                    call = catf(call, "%sa[%d].%s", sep, k, slotOf(pt.k));
                    k++;
                }
            }
            if (!np) proto = catf(proto, "void");
            JV *rv = jget(cm->items[q], "returns");
            const char *rt = rv && rv->k == J_STR ? rv->str : NULL;
            int rc = rt ? tcode(rt) : 0;
            if (rt)
                gen = catf(
                    gen,
                    "%s jdh_x%d_cmd_%s(%s);\nstatic void c_%d_%d(const JdhArg *a, JdhArg *o) { (void)a; o->%s = jdh_x%d_cmd_%s(%s); }\n",
                    ctyOf(rt), li, cm->keys[q], proto, li, q,
                    rc == 2              ? "d"
                    : rc == 3 || rc == 9 ? "s"
                                         : "i",
                    li, cm->keys[q], call);
            else
                gen = catf(
                    gen,
                    "void jdh_x%d_cmd_%s(%s);\nstatic void c_%d_%d(const JdhArg *a, JdhArg *o) { (void)a; (void)o; jdh_x%d_cmd_%s(%s); }\n",
                    li, cm->keys[q], proto, li, q, li, cm->keys[q], call);
            char *nm = cstrLit(cm->keys[q]);
            ct = catf(ct, "    {%s, %d, {%s}, c_%d_%d, %d},\n", nm, np, np ? codes : "{0}", li, q, rc);
            free(nm);
            free(proto);
            free(call);
            free(codes);
        }
        for (int q = 0; q < nv; q++) {
            const char *t = vs->items[q]->k == J_STR ? vs->items[q]->str : "int";
            int tc = tcode(t);
            gen = catf(gen, "%s jdh_x%d_val_%s(void);\nstatic void v_%d_%d(JdhArg *o) { o->%s = jdh_x%d_val_%s(); }\n",
                       ctyOf(t), li, vs->keys[q], li, q,
                       tc == 2              ? "d"
                       : tc == 3 || tc == 9 ? "s"
                                            : "i",
                       li, vs->keys[q]);
            char *nm = cstrLit(vs->keys[q]);
            vt = catf(vt, "    {%s, %d, v_%d_%d},\n", nm, tc, li, q);
            free(nm);
        }
        if (hasInit) gen = catf(gen, "void jdh_x%d_init(void);\n", li);
        if (hasFrame) gen = catf(gen, "void jdh_x%d_frame(double);\n", li);
        if (hasStop) gen = catf(gen, "void jdh_x%d_stop(void);\n", li);
        if (hasMain) gen = catf(gen, "void jdh_x%d_main(void);\n", li);
        gen = catf(
            gen, "static const JdhCmd cmds_%d[] = {\n%s    {0}\n};\nstatic const JdhVal vals_%d[] = {\n%s    {0}\n};\n",
            li, ct, li, vt);
        char *lt = xdup(""); /* lang/<언어>.json → {"ko", "…", …, NULL} (jdh_tr) */
        for (int q = 0; q < ne; q++) {
            if (strncmp(en[q].name, "lang/", 5) || !endsWith(en[q].name, ".json") || strchr(en[q].name + 5, '/'))
                continue;
            char *code = xalloc(strlen(en[q].name));
            snprintf(code, strlen(en[q].name) - 9, "%s", en[q].name + 5);
            char *txt = xalloc(en[q].len + 1);
            memcpy(txt, en[q].data, en[q].len);
            txt[en[q].len] = 0;
            char *cl = cstrLit(code), *tl = cstrLit(txt);
            lt = catf(lt, "%s, %s, ", cl, tl);
            free(cl);
            free(tl);
            free(txt);
            free(code);
        }
        if (*lt) gen = catf(gen, "static const char *const lang_%d[] = {%s0};\n", li, lt);
        char *idl = cstrLit(id), *fi = hasInit ? fmtdup("jdh_x%d_init", li) : xdup("0"),
             *ff = hasFrame ? fmtdup("jdh_x%d_frame", li) : xdup("0"),
             *fs = hasStop ? fmtdup("jdh_x%d_stop", li) : xdup("0");
        char *lp = *lt ? fmtdup("lang_%d", li) : xdup("0");
        tbl = catf(tbl, "    {%s, cmds_%d, %d, vals_%d, %d, %s, %s, %s, %s, %s},\n", idl, li, nc, li, nv, fi, ff, fs,
                   lp, hasMain ? fmtdup("jdh_x%d_main", li) : "0");
        free(lp);
        free(lt);
        printf("  라이브러리 %s %s — C 파일 %d개\n", id, jgets(j, "version") ? jgets(j, "version") : "", nsrc);
    }
    gen = catf(gen, "const JdhLib JDH_LIBS[] = {\n%s    {0}\n};\nconst int JDH_NLIBS = %d;\n", tbl, nj);
    char *genp = fmtdup("%s/jdh_ext_gen.c", bd);
    writeAll(genp, gen, strlen(gen));
    *objsrcO = objsrc;
    *objlibO = objlib;
    *nobjO = nobj;
    return genp;
}
