/* Store — 저장 (Use Store call db;) · 엔진 내장 · 웹 판 에디터의 STORE 와 같은 규칙
 *   모음 (collection) 마다:
 *     data/<이름>.json = 스냅숏 [[["키", 값], …], [쌓인 값, …], 차례번호] (JB 의 JSON 꼴 · json_of · 예전 판의 두
 *       칸짜리도 읽음)
 *     data/<이름>.log  = 스냅숏 뒤에 바뀐 것을 한 줄씩 덧붙임 — [차례, "s", 키, 값] · [차례, "r", 키] · [차례, "a",
 *       값] · [차례, "u", 키, 칸, 값]
 *       · 쓸 때마다 한 줄만 씀 (예전: 모음 전체를 다시 씀) · 로그가 64KB 를 넘고 스냅숏보다 커지면 합쳐 새 스냅숏
 *         (.tmp → fsync → 바꿔 넣기) 뒤 로그를 지움
 *       · 열 때: 스냅숏 → 로그를 차례대로 (스냅숏의 차례번호 이하는 건너뜀 = 합치다 꺼져도 두 번 넣지 않음) · 마지막
 *         줄이 잘렸으면 (쓰다 꺼짐) 그 줄만 버림
 *       · 줄마다 fflush (프로그램이 죽어도 남음) · 전원이 나가는 것까지 막으려면 db.flush("모음") (fsync)
 *     키 → 자리는 해시 색인 (get · set · has 가 키 수와 상관없이 빠름) · keys 의 차례는 넣은 차례 그대로
 *     실행 폴더 = P.root (jdh run · EXE 는 <EXE 이름>_data · 폴더로 열면 프로젝트)
 *   웹 · HTML · APK (wasm): 브라우저 저장 공간에 스냅숏을 통째로 (로그 없음 · 용량이 작아서)
 *   db.set("users", "lee", 값); · db.get("users", "lee") as ("v"); (없으면 그 형식의 기본값) · db.remove ·
 *     db.keys("users") as ("k"); · db.clear("users");
 *   db.append("log", 값); · db.items("log") as ("c"); · 식: db.has("users", "lee") (bit) · db.count("users") (키 수)
 *     · db.length("log") (쌓인 수)
 *   db.itemsRange("log", 시작, 개수) as ("c") · db.itemAt("log", 번호) as ("v") · db.keysRange("users", 시작, 개수)
 *     as ("k") — 번호는 1 부터 · 음수 = 뒤에서 (-1 = 마지막)
 *            db.update("users", "lee", "lv", 값); — [["이름", 값], …] 꼴 값의 한 칸만 바꿈 (없으면 덧붙임 · 키가
 *              없으면 새로) · db.flush("모음"); — 디스크까지 (fsync) */
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir(p, m) _mkdir(p)
/* windows.h 없이 (rt.h 와 이름이 부딪히지 않게) */
__declspec(dllimport) int __stdcall MoveFileExA(const char *from, const char *to, unsigned long flags);
#else
#include <unistd.h>
#endif

#define LOG_MIN (64 * 1024) /* 로그가 이보다 크고 스냅숏보다 크면 합침 */

typedef struct {
    char *name;
    Value pairs, items;
    int *ix, ixCap; /* 키 → pairs 번호 + 1 (열린 주소 · 0 = 빈칸) */
    FILE *log;
    long long logBytes, snapBytes, seq; /* seq = 마지막으로 넣은 차례번호 */
} Col;

static Col **COLS;
static int NCOLS;

static int nameOk(const char *n) {
    size_t L = strlen(n);
    if (!L || L > 64) return 0;
    for (const char *p = n; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (!(c == '_' || c == '-' || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')))
            return 0;
    }
    return 1;
}
#ifdef JB_WASM /* wasm 판 (HTML · APK): 브라우저 저장 공간 (localStorage jawbreaker.store.<프로젝트>.<모음>) — 내용은 EXE 의 스냅숏과 같음 */
/* 없으면 0 · 있으면 jbw_alloc 으로 받은 글자 */
__attribute__((import_module("jbw"), import_name("store_get"))) char *jbw_store_get(const char *col);
/* txt 0 = 지움 */
__attribute__((import_module("jbw"), import_name("store_set"))) int jbw_store_set(const char *col, const char *txt);
#endif
static char *colFile(const char *nm, const char *ext) { return jb_fmt("%s/data/%s%s", P.root, nm, ext); }
#ifndef JB_WASM
/* 안전하게 바꿔 넣기: .tmp 를 디스크까지 쓴 뒤 (fsync) 한 번에 바꿈 (본 파일이 없는 순간이 없음) */
static int fileSync(FILE *f) {
    if (fflush(f) != 0) return 0;
#ifdef _WIN32
    return _commit(_fileno(f)) == 0;
#else
    return fsync(fileno(f)) == 0;
#endif
}

static int fileSwap(const char *tmp, const char *fp) {
#ifdef _WIN32
    return MoveFileExA(tmp, fp, 0x1 | 0x8) != 0; /* MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH */
#else
    return rename(tmp, fp) == 0;
#endif
}

static int writeWhole(const char *fp, const char *tmp, const char *txt, size_t n) {
    FILE *f = fopen(tmp, "wb");
    if (!f) return 0;
    int ok = fwrite(txt, 1, n, f) == n;
    ok &= fileSync(f);
    ok &= fclose(f) == 0;
    if (ok) ok = fileSwap(tmp, fp);
    if (!ok) remove(tmp);
    return ok;
}

static char *readFile(const char *fp, long long *n) {
    FILE *f = fopen(fp, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long L = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *t = jb_alloc((size_t)(L > 0 ? L : 0) + 1);
    size_t got = L > 0 ? fread(t, 1, (size_t)L, f) : 0;
    t[got] = 0;
    fclose(f);
    if (n) *n = (long long)got;
    return t;
}
#endif
/* ---- 키 색인 ---- */
static unsigned hstr(const char *s) {
    unsigned h = 2166136261u;
    for (; *s; s++) {
        h ^= (unsigned char)*s;
        h *= 16777619u;
    }
    return h;
}

static const char *keyOf(Col *k, int i) { return k->pairs.u.l->items[i].u.l->items[0].u.s; }

static void ixBuild(Col *k) {
    int n = k->pairs.u.l->n, cap = 16;
    while (cap < n * 2 + 2) cap <<= 1;
    free(k->ix);
    k->ix = jb_calloc(sizeof(int) * (size_t)cap);
    k->ixCap = cap;
    for (int i = 0; i < n; i++) {
        unsigned h = hstr(keyOf(k, i)) & (unsigned)(cap - 1);
        while (k->ix[h]) h = (h + 1) & (unsigned)(cap - 1);
        k->ix[h] = i + 1;
    }
}

static int keyAt(Col *k, const char *key) {
    if (!k->ixCap) return -1;
    unsigned m = (unsigned)(k->ixCap - 1), h = hstr(key) & m;
    for (int v; (v = k->ix[h]); h = (h + 1) & m)
        if (!strcmp(keyOf(k, v - 1), key)) return v - 1;
    return -1;
}

/* ---- 바꾸기 (명령 · 로그 다시 넣기가 같이 씀 · v 는 넘겨받음) ---- */
static void opSet(Col *k, const char *key, Value v) {
    int i = keyAt(k, key);
    if (i >= 0) {
        Value *e = &k->pairs.u.l->items[i].u.l->items[1];
        v_free(e);
        *e = v;
        return;
    }
    Value e = v_list(1);
    list_push(e.u.l, v_str(key));
    list_push(e.u.l, v);
    list_push(k->pairs.u.l, e);
    int n = k->pairs.u.l->n;
    if (n * 2 + 2 > k->ixCap) ixBuild(k);
    else {
        unsigned m = (unsigned)(k->ixCap - 1), h = hstr(key) & m;
        while (k->ix[h]) h = (h + 1) & m;
        k->ix[h] = n;
    }
}

static int opRemove(Col *k, const char *key) {
    int i = keyAt(k, key);
    if (i < 0) return 0;
    List *l = k->pairs.u.l;
    v_free(&l->items[i]);
    memmove(l->items + i, l->items + i + 1, sizeof(Value) * (size_t)(l->n - i - 1));
    l->n--;
    ixBuild(k);
    return 1; /* 뒤의 번호가 바뀜 (드묾) */
}

static int isPairs(Value v) { /* [["이름", 값], …] 꼴 */
    if (v.k != V_LIST) return 0;
    for (int i = 0; i < v.u.l->n; i++) {
        Value e = v.u.l->items[i];
        if (e.k != V_LIST || e.u.l->n != 2 || e.u.l->items[0].k != V_STR) return 0;
    }
    return 1;
}

static int opUpdate(Col *k, const char *key, const char *field,
                    Value v) { /* 0 = 그 키의 값이 [["이름", 값], …] 꼴이 아님 (v 는 버림) */
    int i = keyAt(k, key);
    if (i < 0) {
        Value e = v_list(1), pr = v_list(1);
        list_push(pr.u.l, v_str(field));
        list_push(pr.u.l, v);
        list_push(e.u.l, pr);
        opSet(k, key, e);
        return 1;
    }
    Value *cur = &k->pairs.u.l->items[i].u.l->items[1];
    if (!isPairs(*cur)) {
        v_free(&v);
        return 0;
    }
    List *l = cur->u.l;
    for (int j = 0; j < l->n; j++)
        if (!strcmp(l->items[j].u.l->items[0].u.s, field)) {
            v_free(&l->items[j].u.l->items[1]);
            l->items[j].u.l->items[1] = v;
            return 1;
        }
    Value pr = v_list(1);
    list_push(pr.u.l, v_str(field));
    list_push(pr.u.l, v);
    list_push(l, pr);
    l->comp = 1;
    return 1;
}

/* ---- 스냅숏 · 로그 ---- */
static char *snapText(Col *k) {
    Value all = v_list(1);
    list_push(all.u.l, v_copy(k->pairs));
    list_push(all.u.l, v_copy(k->items));
#ifndef JB_WASM
    list_push(all.u.l, v_num((double)k->seq));
#endif
    char *txt = json_of(all);
    v_free(&all);
    return txt;
}

static int snapLoad(Col *k, const char *t, Node *c) { /* 1 = 읽음 · 0 = 깨짐 */
    Value v;
    if (json_parse(t, &v) <= 0) return 0;
    int ok = v.k == V_LIST && (v.u.l->n == 2 || v.u.l->n == 3) && v.u.l->items[0].k == V_LIST &&
             v.u.l->items[1].k == V_LIST && isPairs(v.u.l->items[0]) && (v.u.l->n == 2 || v.u.l->items[2].k == V_NUM);
    if (ok) {
        v_free(&k->pairs);
        v_free(&k->items);
        k->pairs = v_copy(v.u.l->items[0]);
        k->items = v_copy(v.u.l->items[1]);
        l_mut(&k->pairs);
        l_mut(&k->items);
        k->pairs.u.l->comp = 1;
        k->items.u.l->comp = 1;
        k->seq = v.u.l->n == 3 ? (long long)v.u.l->items[2].u.n : 0;
    }
    v_free(&v);
    (void)c;
    return ok;
}
#ifndef JB_WASM
static int logApply(Col *k, const char *ln) { /* 1 = 넣음 (또는 이미 스냅숏에 있음) · 0 = 줄이 깨짐 */
    Value v;
    if (json_parse(ln, &v) <= 0) return 0;
    List *l = v.k == V_LIST ? v.u.l : NULL;
    int ok = 0;
    if (l && l->n >= 2 && l->items[0].k == V_NUM && l->items[1].k == V_STR && strlen(l->items[1].u.s) == 1) {
        long long sq = (long long)l->items[0].u.n;
        char op = l->items[1].u.s[0];
        Value *a = l->items + 2;
        int na = l->n - 2;
        ok = (op == 's' && na == 2 && a[0].k == V_STR) || (op == 'r' && na == 1 && a[0].k == V_STR) ||
             (op == 'a' && na == 1) || (op == 'u' && na == 3 && a[0].k == V_STR && a[1].k == V_STR);
        if (ok && sq > k->seq) {
            if (op == 's') opSet(k, a[0].u.s, v_copy(a[1]));
            else if (op == 'r') opRemove(k, a[0].u.s);
            else if (op == 'a') {
                Value x = v_copy(a[0]);
                if (x.k == V_LIST) {
                    l_mut(&x);
                    x.u.l->comp = 1;
                }
                list_push(k->items.u.l, x);
            } else opUpdate(k, a[0].u.s, a[1].u.s, v_copy(a[2]));
            k->seq = sq;
        }
    }
    v_free(&v);
    return ok;
}
#endif
#ifndef JB_WASM
static void storeCompact(Col *k, Node *c);
#endif
static Col *colOf(const char *nm, Node *c) {
    if (!nameOk(nm)) RT(c, "저장 모음 이름은 글자 · 숫자 · _ · - 로 64자까지입니다 (받은 값: \"%s\")", nm);
    for (int i = 0; i < NCOLS; i++)
        if (!strcmp(COLS[i]->name, nm)) return COLS[i];
    /* 읽기에 성공한 뒤에만 목록에 넣음 (깨진 파일을 빈 모음으로 기억했다가 덮어쓰지 않게) */
    Col *k = jb_calloc(sizeof(Col));
    k->name = jb_strdup(nm);
    k->pairs = v_list(1);
    k->items = v_list(1);
#ifdef JB_WASM
    char *t = jbw_store_get(nm);
    if (t) {
        int ok = snapLoad(k, t, c);
        free(t);
        if (!ok) RT(c, "저장 파일이 깨졌습니다: data/%s.json — 고치거나 지운 뒤 다시 하십시오", nm);
    }
#else
    char *fp = colFile(nm, ".json"), *tp = colFile(nm, ".json.tmp"), *lp = colFile(nm, ".log");
    FILE *f = fopen(fp, "rb");
    if (f) {
        fclose(f);
        remove(tp);
    } /* 본 파일이 있으면 남은 .tmp 는 쓰다 만 것 */
    /* 본 파일이 없고 .tmp 만 있음 = 예전 판이 바꿔 넣는 도중에 꺼짐 → .tmp 로 살림 */
    else if ((f = fopen(tp, "rb"))) {
        fclose(f);
        fileSwap(tp, fp);
    }
    long long sn = 0;
    char *t = readFile(fp, &sn);
    if (!t) {
        t = readFile(tp, &sn);
    }
    if (t) {
        int ok = snapLoad(k, t, c);
        free(t);
        if (!ok) RT(c, "저장 파일이 깨졌습니다: data/%s.json — 고치거나 지운 뒤 다시 하십시오", nm);
    }
    k->snapBytes = sn;
    long long ln = 0;
    char *lg = readFile(lp, &ln);
    if (lg) {
        int lno = 0;
        for (char *q = lg, *nx; q && *q; q = nx) {
            nx = strchr(q, '\n');
            int last = !nx;
            if (nx) *nx++ = 0;
            lno++;
            size_t L = strlen(q);
            while (L && (q[L - 1] == '\r' || q[L - 1] == ' ')) q[--L] = 0;
            if (!L) continue;
            if (!logApply(k, q)) {
                /* 마지막 줄이 잘림 (쓰다 꺼짐) → 버리고 아래에서 합침 */
                if (last || !*nx) {
                    k->logBytes = LOG_MIN + ln + 1;
                    break;
                }
                RT(c, "저장 파일이 깨졌습니다: data/%s.log %d줄 — 고치거나 지운 뒤 다시 하십시오", nm, lno);
            }
        }
        free(lg);
        if (!k->logBytes) k->logBytes = ln;
    }
    free(fp);
    free(tp);
    free(lp);
#endif
    ixBuild(k);
    COLS = jb_realloc(COLS, sizeof(Col *) * (NCOLS + 1));
    COLS[NCOLS++] = k;
#ifndef JB_WASM
    if (k->logBytes > LOG_MIN && k->logBytes > k->snapBytes) storeCompact(k, c);
#endif
    return k;
}

static void dataDir(void) {
#ifndef JB_WASM
    char *d = jb_fmt("%s/data", P.root);
    mkdir(d, 0755);
    free(d);
#endif
}
#ifndef JB_WASM
static void storeCompact(Col *k, Node *c) { /* 스냅숏을 새로 쓰고 로그를 지움 */
    dataDir();
    char *txt = snapText(k), *fp = colFile(k->name, ".json"), *tmp = colFile(k->name, ".json.tmp"),
         *lp = colFile(k->name, ".log");
    size_t n = strlen(txt);
    int ok = writeWhole(fp, tmp, txt, n);
    free(txt);
    if (ok) {
        if (k->log) {
            fclose(k->log);
            k->log = NULL;
        }
        remove(lp);
        k->logBytes = 0;
        k->snapBytes = (long long)n;
    }
    free(fp);
    free(tmp);
    free(lp);
    if (!ok) RT(c, "저장하지 못했습니다: data/%s.json (쓸 수 없는 폴더이거나 디스크가 가득 참)", k->name);
}
#endif
/* 바꾼 것을 남김: 로그 한 줄 (wasm = 스냅숏 통째로) · line 은 넘겨받음 ([op, …] · 차례는 여기서 앞에 붙임) */
static void persist(Col *k, Value line, Node *c) {
    k->seq++;
#ifdef JB_WASM
    v_free(&line);
    char *txt = snapText(k);
    int ok = jbw_store_set(k->name, txt);
    free(txt);
    if (!ok) RT(c, "저장하지 못했습니다: data/%s.json (쓸 수 없는 폴더이거나 디스크가 가득 참)", k->name);
#else
    l_mut(&line);
    Value full = v_list(1);
    list_push(full.u.l, v_num((double)k->seq));
    for (int i = 0; i < line.u.l->n; i++) list_push(full.u.l, line.u.l->items[i]);
    line.u.l->n = 0;
    v_free(&line);
    char *j = json_of(full);
    v_free(&full);
    if (!k->log) {
        dataDir();
        char *lp = colFile(k->name, ".log");
        k->log = fopen(lp, "ab");
        free(lp);
    }
    size_t L = strlen(j);
    int ok = k->log && fwrite(j, 1, L, k->log) == L && fputc('\n', k->log) != EOF && fflush(k->log) == 0;
    free(j);
    if (!ok) RT(c, "저장하지 못했습니다: data/%s.log (쓸 수 없는 폴더이거나 디스크가 가득 참)", k->name);
    k->logBytes += (long long)L + 1;
    if (k->logBytes > LOG_MIN && k->logBytes > k->snapBytes) storeCompact(k, c);
#endif
}

static Value opLine(const char *op) {
    Value l = v_list(1);
    list_push(l.u.l, v_str(op));
    return l;
}

Value rec_new(int ty);

static Value defOf(int ty) {
    if (isRec(ty)) return rec_new(ty);
    return ty == TY_STRING ? v_str("") : (ty == TY_LIST || ty == TY_COMPOUND) ? v_list(ty == TY_COMPOUND) : v_num(0);
}

static Value asType(Value v, Info *info, Node *c) { /* 꺼낸 값 → 받는 변수의 형식 (zer.ask 의 답과 같은 규칙) */
    int ty = info->ty;
    /* */
    if (isRec(ty)) {
        Value r;
        if (rec_from(v, ty, &r)) {
            v_free(&v);
            return r;
        }
        char *j = json_of(v);
        RT(c, "저장된 값 %s 은(는) %s 이(가) 아니라 변수 '%s' 에 넣을 수 없습니다 (필드 이름과 형식이 맞아야 함)", j,
           ty_name(ty), c->asName);
    }
    if (ty == TY_COMPOUND) {
        if (v.k == V_LIST) {
            l_mut(&v);
            v.u.l->comp = 1;
            return v;
        }
        Value l = v_list(1);
        list_push(l.u.l, v);
        return l;
    }
    if (ty == TY_LIST) {
        if (v.k != V_LIST) {
            Value l = v_list(0);
            list_push(l.u.l, v);
            return l;
        }
        for (int i = 0; i < v.u.l->n; i++)
            if (v.u.l->items[i].k == V_LIST) {
                char *j = json_of(v);
                RT(c, "저장된 값 %s 은(는) 안에 목록이 있어 list 변수에 넣을 수 없습니다 — compound 를 쓰십시오", j);
            }
        l_mut(&v);
        v.u.l->comp = 0;
        return v;
    }
    if (ty == TY_STRING) {
        if (v.k != V_STR) {
            char *j = json_of(v);
            RT(c, "저장된 값 %s 은(는) 문자열이 아니라 string 변수 '%s' 에 넣을 수 없습니다", j, c->asName);
        }
        return v;
    }
    if (v.k != V_NUM) {
        char *j = json_of(v);
        RT(c, "저장된 값 %s 은(는) 숫자가 아니라 %s 변수 '%s' 에 넣을 수 없습니다", j, ty_name(ty), c->asName);
    }
    if (ty == TY_INT) {
        double d = v.u.n;
        long long t = (long long)d;
        return v_num((double)(int)(unsigned)(t & 0xffffffffLL));
    }
    if (ty == TY_BIT) return v_num(v.u.n != 0);
    return v;
}

static void norm(Value *v) { /* JSON 으로 한 번 돌림 — 행렬 → 목록 · data → 16진수 글자 (웹의 storeNorm 과 같게) */
    /* 타입 ({ }) → [이름, 값] 짝 */
    char *j = json_of(*v), *o = jb_obj_pairs(j);
    Value w;
    if (json_parse(o ? o : j, &w) > 0) {
        v_free(v);
        *v = w;
    }
    free(o);
    free(j);
    if (v->k == V_LIST) {
        l_mut(v);
        v->u.l->comp = 1;
    }
}

static void putAs(Node *c, Env *env, Value v) {
    Slot *sl = slot_of(c->asInfo, c->asName, env, c);
    v_free(&sl->v);
    sl->v = v;
}

/* 1 부터 · 음수 = 뒤에서 (-1 = 마지막) → 0 부터의 자리 (앞으로 넘치면 0) */
static int rangeStart(long long start, int n, Node *c) {
    if (start == 0) RT(c, "번호는 1 부터입니다 (뒤에서 세려면 -1 = 마지막)");
    long long s = start > 0 ? start - 1 : n + start;
    return s < 0 ? 0 : s > n ? n : (int)s;
}

static Value slice(List *l, int s, long long cnt, int keys) {
    Value out = v_list(1);
    if (cnt < 0) cnt = 0;
    for (long long i = s; i < l->n && i < s + cnt; i++)
        list_push(out.u.l, v_copy(keys ? l->items[i].u.l->items[0] : l->items[i]));
    return out;
}

int store_stmt(Node *c, Env *env, int *st) {
    (void)st;
    const char *n = c->name;
    char *nm = evs(c->args.v[0], env);
    Col *k = colOf(nm, c);
    free(nm);
    if (!strcmp(n, "set")) {
        char *key = evs(c->args.v[1], env);
        Value v = ev(c->args.v[2], env);
        norm(&v);
        Value ln = opLine("s");
        list_push(ln.u.l, v_str(key));
        list_push(ln.u.l, v_copy(v));
        opSet(k, key, v);
        free(key);
        persist(k, ln, c);
        return 1;
    }
    if (!strcmp(n, "get")) {
        char *key = evs(c->args.v[1], env);
        int i = keyAt(k, key);
        free(key);
        putAs(c, env,
              i < 0 ? defOf(c->asInfo->ty) : asType(v_copy(k->pairs.u.l->items[i].u.l->items[1]), c->asInfo, c));
        return 1;
    }
    if (!strcmp(n, "remove")) {
        char *key = evs(c->args.v[1], env);
        if (opRemove(k, key)) {
            Value ln = opLine("r");
            list_push(ln.u.l, v_str(key));
            persist(k, ln, c);
        }
        free(key);
        return 1;
    }
    if (!strcmp(n, "keys")) {
        putAs(c, env, slice(k->pairs.u.l, 0, k->pairs.u.l->n, 1));
        return 1;
    }
    if (!strcmp(n, "keysRange")) {
        long long s0 = (long long)evn(c->args.v[1], env), cnt = (long long)evn(c->args.v[2], env);
        putAs(c, env, slice(k->pairs.u.l, rangeStart(s0, k->pairs.u.l->n, c->args.v[1]), cnt, 1));
        return 1;
    }
    if (!strcmp(n, "append")) {
        Value v = ev(c->args.v[1], env);
        norm(&v);
        Value ln = opLine("a");
        list_push(ln.u.l, v_copy(v));
        list_push(k->items.u.l, v);
        persist(k, ln, c);
        return 1;
    }
    if (!strcmp(n, "items")) {
        putAs(c, env, v_copy(k->items));
        return 1;
    }
    if (!strcmp(n, "itemsRange")) {
        long long s0 = (long long)evn(c->args.v[1], env), cnt = (long long)evn(c->args.v[2], env);
        putAs(c, env, slice(k->items.u.l, rangeStart(s0, k->items.u.l->n, c->args.v[1]), cnt, 0));
        return 1;
    }
    if (!strcmp(n, "itemAt")) {
        long long at = (long long)evn(c->args.v[1], env);
        int nn = k->items.u.l->n;
        if (at == 0) RT(c->args.v[1], "번호는 1 부터입니다 (뒤에서 세려면 -1 = 마지막)");
        long long i = at > 0 ? at - 1 : nn + at;
        putAs(c, env, i < 0 || i >= nn ? defOf(c->asInfo->ty) : asType(v_copy(k->items.u.l->items[i]), c->asInfo, c));
        return 1;
    }
    if (!strcmp(n, "update")) {
        char *key = evs(c->args.v[1], env), *field = evs(c->args.v[2], env);
        Value v = ev(c->args.v[3], env);
        norm(&v);
        Value cp = v_copy(v);
        if (!opUpdate(k, key, field, v)) {
            v_free(&cp);
            char *j = json_of(k->pairs.u.l->items[keyAt(k, key)].u.l->items[1]);
            RT(c, "db.update 는 [[\"이름\", 값], …] 꼴의 값에만 씁니다 — '%s' 의 값: %s (통째로 바꾸려면 db.set)", key,
               j);
        }
        Value ln = opLine("u");
        list_push(ln.u.l, v_str(key));
        list_push(ln.u.l, v_str(field));
        list_push(ln.u.l, cp);
        free(key);
        free(field);
        persist(k, ln, c);
        return 1;
    }
    if (!strcmp(n, "flush")) {
#ifndef JB_WASM
        if (k->log && !fileSync(k->log)) RT(c, "디스크에 쓰지 못했습니다: data/%s.log", k->name);
#endif
        return 1;
    }
    if (!strcmp(n, "clear")) {
        v_free(&k->pairs);
        v_free(&k->items);
        k->pairs = v_list(1);
        k->items = v_list(1);
        ixBuild(k);
        k->seq = 0;
#ifdef JB_WASM
        jbw_store_set(k->name, NULL);
        return 1;
#else
        if (k->log) {
            fclose(k->log);
            k->log = NULL;
        }
        k->logBytes = k->snapBytes = 0;
        char *fp = colFile(k->name, ".json"), *lp = colFile(k->name, ".log"), *tp = colFile(k->name, ".json.tmp");
        remove(fp);
        remove(lp);
        remove(tp);
        free(fp);
        free(lp);
        free(tp);
        return 1;
#endif
    }
    return 0;
}

Value store_query(Node *e, Env *env) { /* 식: has · count · length */
    char *nm = evs(e->args.v[0], env);
    Col *k = colOf(nm, e);
    free(nm);
    if (!strcmp(e->name, "has")) {
        char *key = evs(e->args.v[1], env);
        int i = keyAt(k, key);
        free(key);
        return v_num(i >= 0);
    }
    if (!strcmp(e->name, "count")) return v_num(k->pairs.u.l->n);
    return v_num(k->items.u.l->n);
}

/* 사용자 라이브러리 (.jbx · "store" 권한) 의 C 함수 — 값은 JSON 글자로 주고받음 · 같은 모음 · 같은 파일 */
static Node *xNode(void) {
    static Node n;
    n.file = "(라이브러리)";
    n.line = 0;
    return &n;
}

static Col *xCol(const char *nm) { return nm && nameOk(nm) ? colOf(nm, xNode()) : NULL; }

static int xParse(const char *json, Value *v) {
    if (!json || !json_parse(json, v)) return 0;
    norm(v);
    return 1;
}

int store_x_set(const char *col, const char *key, const char *json) {
    Col *k = xCol(col);
    Value v;
    if (!k || !key || !xParse(json, &v)) return 0;
    Value ln = opLine("s");
    list_push(ln.u.l, v_str(key));
    list_push(ln.u.l, v_copy(v));
    opSet(k, key, v);
    persist(k, ln, xNode());
    return 1;
}

int store_x_get(const char *col, const char *key, char *out, int n) { /* JSON 글자 바이트 수 (끝 0 빼고) · 없으면 -1 */
    Col *k = xCol(col);
    if (!k || !key) return -1;
    int i = keyAt(k, key);
    if (i < 0) return -1;
    char *j = json_of(k->pairs.u.l->items[i].u.l->items[1]);
    int L = (int)strlen(j);
    if (out && n > 0) {
        int c = L < n - 1 ? L : n - 1;
        memcpy(out, j, c);
        out[c] = 0;
    }
    free(j);
    return L;
}

int store_x_remove(const char *col, const char *key) {
    Col *k = xCol(col);
    if (!k || !key) return 0;
    if (!opRemove(k, key)) return 0;
    Value ln = opLine("r");
    list_push(ln.u.l, v_str(key));
    persist(k, ln, xNode());
    return 1;
}

int store_x_append(const char *col, const char *json) {
    Col *k = xCol(col);
    Value v;
    if (!k || !xParse(json, &v)) return 0;
    Value ln = opLine("a");
    list_push(ln.u.l, v_copy(v));
    list_push(k->items.u.l, v);
    persist(k, ln, xNode());
    return k->items.u.l->n;
}
