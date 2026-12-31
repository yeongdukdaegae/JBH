/* j15_update.c — 업데이트 묶음 · jdh update
 * jdh.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

static int cmdPackUpdate(const char *dist, const char *out, const char *ver, const char *prev) {
    if (!isDir(dist)) die("폴더가 없습니다: %s", dist);
    if (!verOk(ver)) die("버전은 0.6.0 꼴로 씁니다 (받은 값: %s)", ver);
    /* 지난 릴리스 (--prev 폴더: jdh-manifest.txt · 있으면 jdh-changes.txt) — 파일마다 SHA-256 이 같으면 "바뀐 버전"
     * 을 이어받음 */
    UMan pm;
    UChgs pc;
    int hasPm = 0, hasPc = 0;
    memset(&pm, 0, sizeof pm);
    memset(&pc, 0, sizeof pc);
    if (prev) {
        char *a = fmtdup("%s/jdh-manifest.txt", prev), *b = fmtdup("%s/jdh-changes.txt", prev);
        size_t n;
        unsigned char *t = readAll(a, &n);
        if (t && manParse((char *)t, &pm) && verCmp(pm.ver, ver) < 0) {
            hasPm = 1;
            qsort(pm.f, pm.n, sizeof(UFile), cmpUPath);
        } else printf("⚠ 지난 목록을 읽지 못했습니다 (%s) — 모든 파일을 이번 버전에서 바뀐 것으로 적습니다\n", a);
        t = readAll(b, &n);
        if (hasPm && t && chgParse((char *)t, &pc) && !strcmp(pc.ver, pm.ver)) {
            hasPc = 1;
            qsort(pc.c, pc.n, sizeof(UChg), cmpUChg);
        }
        free(a);
        free(b);
    }
    char *chg = NULL;
    int nchg = 0;
    PList pl = {NULL, 0};
    walkAll(dist, "", &pl);
    qsort(pl.path, pl.n, sizeof(char *), cmpStr);
    mkdirs(out);
    const char *packs[2] = {"jdh-core.pack", "jdh-zig.pack"};
    FILE *pf[2];
    uint64_t pos[2] = {0, 0};
    for (int k = 0; k < 2; k++) {
        char *p = fmtdup("%s/%s", out, packs[k]);
        pf[k] = fopen(p, "wb");
        if (!pf[k]) die("파일을 쓸 수 없습니다: %s", p);
        free(p);
    }
    char *man = fmtdup("JDHUPDATE 1\nversion %s\n", ver);
    int nf = 0;
    for (int i = 0; i < pl.n; i++) {
        if (!strcmp(pl.path[i], "jdh-manifest.txt")) continue;
        if (!updPathOk(pl.path[i])) die("업데이트에 넣을 수 없는 경로입니다: %s", pl.path[i]);
        int k = !strncmp(pl.path[i], "toolchain/", 10);
        char *fp = fmtdup("%s/%s", dist, pl.path[i]);
        size_t len;
        unsigned char *b = readAll(fp, &len);
        if (!b) die("파일을 읽을 수 없습니다: %s", fp);
        char sh[65];
        shaMem(b, len, sh);
        if (pos[k] + len > 0x7fffffff) die("묶음이 너무 큽니다 (2GB 까지): %s", packs[k]);
        if (len && fwrite(b, 1, len, pf[k]) != len) die("묶음을 쓰다가 실패했습니다: %s", packs[k]);
        man = catf(man, "file %s %llu %llu %s %s\n", packs[k], (unsigned long long)pos[k], (unsigned long long)len, sh,
                   pl.path[i]);
        const char *since = ver;
        if (hasPm) {
            UFile key;
            memset(&key, 0, sizeof key);
            key.path = pl.path[i];
            UFile *o = bsearch(&key, pm.f, pm.n, sizeof(UFile), cmpUPath);
            if (o && o->size == len && !strcmp(o->sha, sh)) {
                UChg *c = hasPc ? chgFind(&pc, pl.path[i], 0) : NULL;
                since = c ? c->ver : pm.ver;
            }
        }
        if (!strcmp(since, ver)) nchg++;
        chg = catf(chg ? chg : xdup(""), "since %s %s\n", since, pl.path[i]);
        pos[k] += len;
        nf++;
        free(b);
        free(fp);
    }
    for (int k = 0; k < 2; k++)
        if (fclose(pf[k])) die("묶음을 쓰다가 실패했습니다: %s", packs[k]);
    char msh[65];
    shaMem((unsigned char *)man, strlen(man), msh);
    /* 지워진 파일: 지난 목록에 있고 이번에 없는 것 (이번 버전) · 지난 변경 목록의 gone 도 이어받음 (다시 생긴 것은 뺌) */
    int ngone = 0;
    qsort(pl.path, pl.n, sizeof(char *), cmpStr);
    for (int i = 0; hasPm && i < pm.n; i++)
        if (!bsearch(&pm.f[i].path, pl.path, pl.n, sizeof(char *), cmpStr)) {
            chg = catf(chg ? chg : xdup(""), "gone %s %s\n", ver, pm.f[i].path);
            ngone++;
        }
    for (int i = 0; hasPc && i < pc.n; i++) {
        if (!pc.c[i].gone || bsearch(&pc.c[i].path, pl.path, pl.n, sizeof(char *), cmpStr)) continue;
        UFile key;
        memset(&key, 0, sizeof key);
        key.path = pc.c[i].path;
        /* 지난 버전에 다시 있던 것은 위에서 이번 버전으로 적음 */
        if (bsearch(&key, pm.f, pm.n, sizeof(UFile), cmpUPath)) continue;
        chg = catf(chg, "gone %s %s\n", pc.c[i].ver, pc.c[i].path);
    }
    char *chgAll = fmtdup("JDHUPDATE 1\nversion %s\nmanifest %llu %s\n%s", ver, (unsigned long long)strlen(man), msh,
                          chg ? chg : "");
    char *mp = fmtdup("%s/jdh-manifest.txt", out), *lp = fmtdup("%s/jdh-latest.txt", out),
         *cp = fmtdup("%s/jdh-changes.txt", out);
    char *lat = fmtdup("JDHUPDATE 1\nversion %s\nmanifest %llu %s\n", ver, (unsigned long long)strlen(man), msh);
    writeAll(mp, man, strlen(man));
    writeAll(lp, lat, strlen(lat));
    writeAll(cp, chgAll, strlen(chgAll));
    printf("✔ 업데이트 파일을 만들었습니다: %s — 버전 %s · 파일 %d개 (core %.1f MB · zig %.1f MB)\n", out, ver, nf,
           pos[0] / 1048576.0, pos[1] / 1048576.0);
    if (hasPm) printf("  지난 버전 %s 와 비교: 바뀐 파일 %d개 · 지운 파일 %d개\n", pm.ver, nchg, ngone);
    return 0;
}

/* jdh update --progress (Dev. 의 업데이트 창이 읽음): "@P <단계> <한 것> <모두>" 를 한 줄씩 — check 검사 · get 받기
 *   (바이트) · verify 받은 것 검사 · ready 바꾸기 직전 · apply 바꾸기 · done 끝
 *   ready 에서 표준 입력으로 go 를 받아야 바꿈 (아니면 받은 것을 지우고 3) — 창에서 취소해도 바꾸는 도중에 끊기지 않음 */
static int UPD_PROG;

static void updP(const char *stage, uint64_t done, uint64_t total) {
    static char ls[16];
    static int lp = -1;
    if (!UPD_PROG) return;
    int pct = total ? (int)(done * 100 / total) : 100;
    if (!strcmp(ls, stage) && pct == lp) return;
    snprintf(ls, sizeof ls, "%s", stage);
    lp = pct;
    printf("@P %s %llu %llu\n", stage, (unsigned long long)done, (unsigned long long)total);
    fflush(stdout);
}

/* 묶음의 한 구간을 받아 파일들로 나눠 씀 */
typedef struct {
    UFile *f;
    int i, end;
    uint64_t pos;
    FILE *out;
    const char *stage;
    uint64_t *done;
    uint64_t total;
    int lastPct;
} CutSink;

static char *stagePath(const char *stage, const UFile *f) { return fmtdup("%s/%s", stage, f->path); }

static int cutSink(void *ud, const unsigned char *p, size_t n) {
    CutSink *c = ud;
    while (n) {
        while (c->i < c->end && (!c->f[c->i].need || !c->f[c->i].size)) c->i++;
        if (c->i >= c->end) return 0;
        UFile *f = &c->f[c->i];
        if (c->pos < f->off) {
            uint64_t k = f->off - c->pos;
            if (k > n) k = n;
            p += k;
            n -= (size_t)k;
            c->pos += k;
            continue;
        }
        if (!c->out) {
            char *sp = stagePath(c->stage, f);
            char *sl = strrchr(sp, '/');
            *sl = 0;
            mkdirs(sp);
            *sl = '/';
            c->out = fopen(sp, "wb");
            free(sp);
            if (!c->out) return 1;
        }
        uint64_t k = f->off + f->size - c->pos;
        if (k > n) k = n;
        if (fwrite(p, 1, (size_t)k, c->out) != k) return 1;
        p += k;
        n -= (size_t)k;
        c->pos += k;
        *c->done += k;
        if (c->pos == f->off + f->size) {
            if (fclose(c->out)) {
                c->out = NULL;
                return 1;
            }
            c->out = NULL;
            c->i++;
        }
        int pct = c->total ? (int)(*c->done * 100 / c->total) : 100;
        updP("get", *c->done, c->total);
        if (pct != c->lastPct && !UPD_PROG) {
            c->lastPct = pct;
            printf("\r  받는 중… %3d%%", pct);
            fflush(stdout);
        }
    }
    return 0;
}

/* jdh update [--check | --yes] [--pause] [--progress]
 *   --check: 새 버전이 있으면 그 버전을 찍고 10 을 돌려줌 (없거나 확인하지 못하면 0 · 아무것도 찍지 않음) — jbdev 가
 *     시작할 때 씀 */
static int cmdUpdate(int check, int yes, int repair) {
#ifndef _WIN32
    /* 리눅스판의 릴리스 자산 (JDH-linux-*.tar.gz 만 받기) 은 3단계 — 지금 릴리스의 파일은 Windows 판이라 받으면 안 됨
     * */
    (void)yes;
    (void)repair;
    if (check) return 0;
    die("리눅스판은 아직 jdh update 로 바꾸지 않습니다 — 새 JDH-linux-*.tar.gz (또는 .deb) 를 받아 install.sh 를 다시 실행하십시오");
#endif
    char err[256] = "";
    char *root = homeDir();
    if (!root) {
        if (check) return 0;
        die("JDH 설치 폴더를 찾을 수 없습니다");
    }
    if (check) { /* 지난 업데이트 때 쓰고 있어서 못 지운 파일 */
        const char *olds[] = {"bin/jdh.exe.old-jdh", "bin/jbdev.exe.old-jdh"};
        for (int i = 0; i < 2; i++) {
            char *p = fmtdup("%s/%s", root, olds[i]);
            remove(p);
            free(p);
        }
        const char *no = getenv("JDH_NO_UPDATE");
        if (no && *no && strcmp(no, "0")) return 0;
    }
    char *lu = updUrl(NULL, "jdh-latest.txt");
    MemSink ms = {NULL, 0, 0, 4096};
    UMan lat;
    if (!fetch(lu, 0, 0, check ? 4000 : 20000, memSink, &ms, err, sizeof err) || !ms.b ||
        !manParse((char *)ms.b, &lat) || !lat.msha[0]) {
        if (check) return 0;
        die("새 버전을 확인하지 못했습니다 — %s", err[0] ? err : "받은 내용을 읽을 수 없습니다");
    }
    int vc = verCmp(lat.ver, JDH_VERSION);
    if (check) {
        if (vc > 0) {
            printf("%s\n", lat.ver);
            return 10;
        }
        return 0;
    }
    if (vc < 0) {
        printf("✔ 설치된 버전 (%s) 이 게시된 버전 (%s) 보다 새 것입니다 — 바꾸지 않았습니다\n", JDH_VERSION, lat.ver);
        updP("done", 0, 0);
        return 0;
    }
    printf("지금 버전: %s · 게시된 버전: %s\n", JDH_VERSION, lat.ver);
    /* 1. 파일 목록 (jdh-latest.txt 에 적힌 크기 · SHA-256 과 같아야 함) */
    char *mu = updUrl(lat.ver, "jdh-manifest.txt");
    MemSink mm = {NULL, 0, 0, 64u << 20};
    UMan man;
    char sh[65];
    if (!fetch(mu, 0, 0, 30000, memSink, &mm, err, sizeof err) || !mm.b) die("파일 목록을 받지 못했습니다 — %s", err);
    shaMem(mm.b, mm.n, sh);
    if (mm.n != lat.msize || strcmp(sh, lat.msha))
        die("파일 목록이 손상되었습니다 (SHA-256 이 다름) — 아무것도 바꾸지 않았습니다");
    char *mtext = xalloc(mm.n + 1);
    memcpy(mtext, mm.b, mm.n + 1);
    if (!manParse((char *)mm.b, &man) || strcmp(man.ver, lat.ver) || !man.n)
        die("파일 목록을 읽을 수 없습니다 — 아무것도 바꾸지 않았습니다");
    qsort(man.f, man.n, sizeof(UFile), cmpUPath);
    for (int i = 1; i < man.n; i++)
        if (!strcmp(man.f[i].path, man.f[i - 1].path))
            die("파일 목록에 같은 경로가 두 번 있습니다 — 아무것도 바꾸지 않았습니다");
    /* 2. 바꿀 파일 정하기
     *    새 버전: 변경 목록 (jdh-changes.txt) — 지금 버전보다 뒤에 바뀐 파일 (설치된 것과 SHA-256 이 다를 때) ·
     *      없거나 크기가 다른 파일만
     *    같은 버전 · --repair · 변경 목록을 못 쓰면: 설치된 파일을 모두 크기 · SHA-256 으로 대조 (무결성 검사) */
    UChgs chg;
    int useChg = 0;
    memset(&chg, 0, sizeof chg);
    if (vc > 0 && !repair) {
        char *cu = updUrl(lat.ver, "jdh-changes.txt");
        MemSink cm = {NULL, 0, 0, 64u << 20};
        char e2[256] = "";
        if (fetch(cu, 0, 0, 30000, memSink, &cm, e2, sizeof e2) && cm.b && chgParse((char *)cm.b, &chg) &&
            !strcmp(chg.ver, lat.ver) && chg.msize == lat.msize && !strcmp(chg.msha, lat.msha)) {
            useChg = 1;
            qsort(chg.c, chg.n, sizeof(UChg), cmpUChg);
        } else printf("  변경 목록을 쓰지 못해 설치된 파일을 모두 검사합니다 (%s)\n", e2[0] ? e2 : "목록이 맞지 않음");
        free(cu);
    }
    int need = 0;
    uint64_t total = 0;
    if (useChg) printf("  변경 목록으로 %s 뒤에 바뀐 파일을 고릅니다…\n", JDH_VERSION);
    else printf("  설치된 파일 %d개를 검사합니다…\n", man.n);
    fflush(stdout);
    uint64_t seen = 0, all = 0;
    for (int i = 0; i < man.n; i++) all += man.f[i].size;
    updP("check", 0, all);
    for (int i = 0; i < man.n; i++) {
        UFile *f = &man.f[i];
        char *p = fmtdup("%s/%s", root, f->path);
        char cur[65];
        if (!isFile(p) || fileSize(p) != f->size) f->need = 1;
        else if (useChg) {
            UChg *c = chgFind(&chg, f->path, 0);
            f->need = (!c || verCmp(c->ver, JDH_VERSION) > 0) && !(shaFile(p, cur, NULL) && !strcmp(cur, f->sha));
        } else f->need = !(shaFile(p, cur, NULL) && !strcmp(cur, f->sha));
        if (f->need) {
            need++;
            total += f->size;
        }
        free(p);
        updP("check", seen += f->size, all);
    }
    char *lmp = fmtdup("%s/jdh-manifest.txt", root);
    if (!need) {
        int gone = 0;
        for (int i = 0; useChg && i < chg.n; i++)
            if (chg.c[i].gone && verCmp(chg.c[i].ver, JDH_VERSION) > 0) {
                char *p = fmtdup("%s/%s", root, chg.c[i].path);
                if (!remove(p)) gone++;
                free(p);
            }
        if (vc) writeAll(lmp, mtext, strlen(mtext));
        if (useChg)
            printf("✔ 바꿀 파일이 없습니다 (%s · 변경 목록 기준%s)\n", lat.ver, gone ? " · 지운 파일 있음" : "");
        else printf("✔ 최신 버전이고 파일이 모두 온전합니다 (%s)\n", lat.ver);
        updP("done", 0, 0);
        return 0;
    }
    printf("  %s: 파일 %d개 · %.1f MB\n", vc ? "바뀐 것" : "손상되었거나 없는 것", need, total / 1048576.0);
    if (!yes) {
        printf("%s [y/N] ", vc ? "업데이트하시겠습니까?" : "고치시겠습니까?");
        fflush(stdout);
        char ans[16];
        if (!fgets(ans, sizeof ans, stdin) || (ans[0] != 'y' && ans[0] != 'Y')) {
            puts("그만두었습니다 — 아무것도 바꾸지 않았습니다");
            return 0;
        }
    }
    /* 3. 받기: 다른 파일만 · 묶음에서 그 자리만 (가까이 붙은 것은 한 번에) → 임시 폴더 */
    char *stage = fmtdup("%s/.jdh-update", root);
    rmTree(stage);
    mkdirs(stage);
    qsort(man.f, man.n, sizeof(UFile), cmpUPack);
    uint64_t done = 0;
    int lastPct = -1;
    updP("get", 0, total);
    /* 빈 파일 */
    for (int i = 0; i < man.n; i++)
        if (man.f[i].need && !man.f[i].size) {
            char *sp = stagePath(stage, &man.f[i]);
            char *sl = strrchr(sp, '/');
            *sl = 0;
            mkdirs(sp);
            *sl = '/';
            writeAll(sp, "", 0);
            free(sp);
        }
    for (int i = 0; i < man.n;) {
        UFile *f = &man.f[i];
        if (!f->need) {
            i++;
            continue;
        }
        if (!f->size) {
            i++;
            continue;
        }
        int j = i + 1;
        uint64_t end = f->off + f->size;
        for (int k = j; k < man.n && !strcmp(man.f[k].pack, f->pack); k++) {
            if (!man.f[k].need || !man.f[k].size) continue;
            if (man.f[k].off < end || man.f[k].off - end > UPD_GAP) break;
            end = man.f[k].off + man.f[k].size;
            j = k + 1;
        }
        CutSink cs = {man.f, i, j, f->off, NULL, stage, &done, total, lastPct};
        char *pu = updUrl(lat.ver, f->pack);
        int ok = fetch(pu, f->off, end - f->off, 30000, cutSink, &cs, err, sizeof err);
        if (cs.out) fclose(cs.out);
        lastPct = cs.lastPct;
        if (!ok) {
            putchar('\n');
            rmTree(stage);
            die("받지 못했습니다 (%s) — %s · 아무것도 바꾸지 않았습니다", f->pack, err);
        }
        free(pu);
        i = j;
    }
    if (!UPD_PROG) printf("\r  받는 중… 100%%\n");
    /* 4. 받은 파일 검사 — 하나라도 틀리면 아무것도 바꾸지 않음 */
    uint64_t chk = 0;
    updP("verify", 0, total);
    for (int i = 0; i < man.n; i++) {
        UFile *f = &man.f[i];
        if (!f->need) continue;
        char *sp = stagePath(stage, f);
        char cur[65];
        uint64_t sz = 0;
        if (!shaFile(sp, cur, &sz) || sz != f->size || strcmp(cur, f->sha)) {
            rmTree(stage);
            die("받은 파일이 손상되었습니다 (SHA-256 이 다름): %s — 아무것도 바꾸지 않았습니다", f->path);
        }
        free(sp);
        updP("verify", chk += f->size, total);
    }
    if (UPD_PROG) {
        char go[16];
        updP("ready", 0, 0);
        if (!fgets(go, sizeof go, stdin) || strncmp(go, "go", 2)) {
            rmTree(stage);
            return 3;
        }
        updP("apply", 0, (uint64_t)need);
    }
    /* 5. 바꾸기: 원래 파일을 옆으로 치우고 새 파일을 넣음 (쓰는 중인 실행 파일도 됨) · 실패하면 되돌림 */
    int applied = 0, fail = -1;
    for (int i = 0; i < man.n && fail < 0; i++) {
        UFile *f = &man.f[i];
        if (!f->need) continue;
        char *tp = fmtdup("%s/%s", root, f->path), *old = fmtdup("%s.old-jdh", tp), *sp = stagePath(stage, f);
        char *sl = strrchr(tp, '/');
        *sl = 0;
        mkdirs(tp);
        *sl = '/';
        remove(old);
        int had = isFile(tp);
        if (had && rename(tp, old)) fail = i;
        else if (rename(sp, tp)) {
            if (had) rename(old, tp);
            fail = i;
        }
        /* 2 = 바꿈 (옛 파일이 옆에 있음) · 3 = 새로 넣음 */
        else {
            f->need = had ? 2 : 3;
            applied++;
            updP("apply", (uint64_t)applied, (uint64_t)need);
        }
        free(tp);
        free(old);
        free(sp);
    }
    if (fail >= 0) {
        for (int i = 0; i < man.n; i++) {
            UFile *f = &man.f[i];
            if (f->need < 2) continue;
            char *tp = fmtdup("%s/%s", root, f->path), *old = fmtdup("%s.old-jdh", tp);
            remove(tp);
            if (f->need == 2) rename(old, tp);
            free(tp);
            free(old);
        }
        rmTree(stage);
        die("파일을 바꾸지 못했습니다: %s — 되돌렸습니다 (JawBreaker Dev. 나 jdh 가 그 파일을 쓰고 있으면 닫고 다시 해 보세요)",
            man.f[fail].path);
    }
    for (int i = 0; i < man.n; i++)
        if (man.f[i].need == 2) {
            char *old = fmtdup("%s/%s.old-jdh", root, man.f[i].path);
            remove(old);
            free(old);
        }
    rmTree(stage);
    /* 6. 새 버전에서 없어진 파일 지우기 (지난 목록에는 있고 새 목록에는 없는 것) · 새 목록을 기억 */
    size_t ol;
    unsigned char *ot = readAll(lmp, &ol);
    UMan om;
    int gone = 0;
    qsort(man.f, man.n, sizeof(UFile), cmpUPath);
    if (ot && manParse((char *)ot, &om))
        for (int i = 0; i < om.n; i++) {
            if (bsearch(&om.f[i], man.f, man.n, sizeof(UFile), cmpUPath)) continue;
            char *p = fmtdup("%s/%s", root, om.f[i].path);
            if (!remove(p)) gone++;
            free(p);
        }
    /* 변경 목록의 지워진 파일 (지금 버전보다 뒤에 지운 것 · 새 목록에 없는 것만) */
    for (int i = 0; useChg && i < chg.n; i++) {
        if (!chg.c[i].gone || verCmp(chg.c[i].ver, JDH_VERSION) <= 0) continue;
        UFile key;
        memset(&key, 0, sizeof key);
        key.path = chg.c[i].path;
        if (bsearch(&key, man.f, man.n, sizeof(UFile), cmpUPath)) continue;
        char *p = fmtdup("%s/%s", root, chg.c[i].path);
        if (!remove(p)) gone++;
        free(p);
    }
    writeAll(lmp, mtext, strlen(mtext));
#ifdef _WIN32
    if (vc) { /* Windows 「앱」 목록의 버전 · 이름 (설치 프로그램이 만든 열쇠가 있을 때만) */
        HKEY k;
        wchar_t wv[32];
        MultiByteToWideChar(CP_UTF8, 0, lat.ver, -1, wv, 32);
        if (!RegOpenKeyExW(
                HKEY_CURRENT_USER,
                L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{6B1E6C0E-5E0B-4B1B-9C0E-4A44483D4831}_is1",
                0, KEY_SET_VALUE, &k)) {
            RegSetValueExW(k, L"DisplayVersion", 0, REG_SZ, (const BYTE *)wv,
                           (DWORD)((wcslen(wv) + 1) * sizeof(wchar_t)));
            wchar_t nm[64];
            swprintf(nm, 64, L"%ls", L"JawBreaker Development"); /* 이름만 (버전은 DisplayVersion 칸) */
            RegSetValueExW(k, L"DisplayName", 0, REG_SZ, (const BYTE *)nm, (DWORD)((wcslen(nm) + 1) * sizeof(wchar_t)));
            RegCloseKey(k);
        }
    }
#endif
    if (vc) printf("✔ 업데이트했습니다: %s → %s (파일 %d개", JDH_VERSION, lat.ver, applied);
    else printf("✔ 고쳤습니다: %s (파일 %d개", lat.ver, applied);
    if (gone) printf(" · 지운 것 %d개", gone);
    puts(")");
    updP("done", 0, 0);
    return 0;
}
