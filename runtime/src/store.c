/* Store — 저장 (Use Store call db;) · 엔진 내장 · 웹 판 에디터의 STORE 와 같은 규칙
 *   모음 (collection) 마다 파일 하나: <실행 폴더>/data/<이름>.json = [[["키", 값], …], [쌓인 값, …]] (JB 의 JSON 꼴 · json_of)
 *     실행 폴더 = P.root (jdh run · EXE 는 <EXE 이름>_data · 폴더로 열면 프로젝트) — 쓸 때는 .tmp 에 쓴 뒤 바꿔 넣음 (쓰는 도중 꺼져도 깨지지 않게)
 *   db.set("users", "lee", 값); · db.get("users", "lee") as ("v"); (없으면 그 형식의 기본값) · db.remove · db.keys("users") as ("k"); · db.clear("users");
 *   db.append("log", 값); · db.items("log") as ("c"); · 식: db.has("users", "lee") (bit) · db.count("users") (키 수) · db.length("log") (쌓인 수) */
#include "rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define mkdir(p, m) _mkdir(p)
__declspec(dllimport) int __stdcall MoveFileExA(const char *from, const char *to, unsigned long flags);   /* windows.h 없이 (rt.h 와 이름이 부딪히지 않게) */
#else
#include <unistd.h>
#endif

typedef struct { char *name; Value pairs, items; } Col;
static Col *COLS; static int NCOLS;

static int nameOk(const char *n) {
    size_t L = strlen(n); if (!L || L > 64) return 0;
    for (const char *p = n; *p; p++) { unsigned char c = (unsigned char)*p; if (!(c == '_' || c == '-' || (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) return 0; }
    return 1;
}
#ifdef JB_WASM   /* wasm 판 (HTML · APK): 브라우저 저장 공간 (localStorage jawbreaker.store.<프로젝트>.<모음>) — 내용은 EXE 의 파일과 같음 */
__attribute__((import_module("jbw"), import_name("store_get"))) char *jbw_store_get(const char *col);   /* 없으면 0 · 있으면 jbw_alloc 으로 받은 글자 */
__attribute__((import_module("jbw"), import_name("store_set"))) int jbw_store_set(const char *col, const char *txt);   /* txt 0 = 지움 */
#endif
static char *colFile(const char *nm, const char *ext) { return jb_fmt("%s/data/%s.json%s", P.root, nm, ext); }
#ifndef JB_WASM
/* 안전하게 바꿔 넣기 (0.10.1): .tmp 를 디스크까지 쓴 뒤 (fsync) 한 번에 바꿈 — 예전에는 Windows 에서 본 파일을 지운 뒤 rename 해서
 *   그 사이에 꺼지면 본 파일이 없어지고 → 다음에 빈 모음으로 열어 → 다음 저장이 빈 내용으로 덮어씀 (데이터를 모두 잃음) */
static int fileSync(FILE *f) {
    if (fflush(f) != 0) return 0;
#ifdef _WIN32
    return _commit(_fileno(f)) == 0;
#else
    return fsync(fileno(f)) == 0;
#endif
}
static int fileSwap(const char *tmp, const char *fp) {   /* 1 = 바꿈 · 본 파일은 언제나 옛 것이나 새 것 (없는 순간이 없음) */
#ifdef _WIN32
    return MoveFileExA(tmp, fp, 0x1 | 0x8) != 0;   /* MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH */
#else
    return rename(tmp, fp) == 0;
#endif
}
static int writeWhole(const char *fp, const char *tmp, const char *txt, size_t n) {   /* tmp 에 쓰고 → 디스크까지 → 바꿔 넣음 */
    FILE *f = fopen(tmp, "wb"); if (!f) return 0;
    int ok = fwrite(txt, 1, n, f) == n; ok &= fileSync(f); ok &= fclose(f) == 0;
    if (ok) ok = fileSwap(tmp, fp);
    if (!ok) remove(tmp);
    return ok;
}
#endif
static Col *colOf(const char *nm, Node *c) {
    if (!nameOk(nm)) RT(c, "저장 모음 이름은 글자 · 숫자 · _ · - 로 64자까지입니다 (받은 값: \"%s\")", nm);
    for (int i = 0; i < NCOLS; i++) if (!strcmp(COLS[i].name, nm)) return &COLS[i];
    Col tmp, *k = &tmp;   /* 읽기에 성공한 뒤에만 목록에 넣음 (깨진 파일을 빈 모음으로 기억했다가 덮어쓰지 않게) */
    k->name = jb_strdup(nm); k->pairs = v_list(1); k->items = v_list(1);
    char *fp = colFile(nm, "");
#ifdef JB_WASM
    char *t = jbw_store_get(nm);
    if (t) {
#else
    char *tp = colFile(nm, ".tmp"); FILE *f = fopen(fp, "rb");
    if (f) remove(tp);   /* 본 파일이 있으면 남은 .tmp 는 쓰다 만 것 */
    else if ((f = fopen(tp, "rb"))) {   /* 본 파일이 없고 .tmp 만 있음 = 예전 판이 바꿔 넣는 도중에 꺼짐 → .tmp 로 살림 (아래에서 읽은 뒤 본 파일로) */
        fclose(f); f = fileSwap(tp, fp) ? fopen(fp, "rb") : fopen(tp, "rb");
    }
    free(tp);
    if (f) {
        fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
        char *t = jb_alloc((size_t)(n > 0 ? n : 0) + 1); size_t got = n > 0 ? fread(t, 1, (size_t)n, f) : 0; t[got] = 0; fclose(f);
#endif
        Value v; int ok = json_parse(t, &v) > 0 && v.k == V_LIST && v.u.l->n == 2 && v.u.l->items[0].k == V_LIST && v.u.l->items[1].k == V_LIST;
        free(t);
        if (!ok) RT(c, "저장 파일이 깨졌습니다: data/%s.json — 고치거나 지운 뒤 다시 하십시오", nm);
        v_free(&k->pairs); v_free(&k->items); k->pairs = v_copy(v.u.l->items[0]); k->items = v_copy(v.u.l->items[1]); v_free(&v);
        k->pairs.u.l->comp = 1; k->items.u.l->comp = 1;
    }
    free(fp);
    COLS = jb_realloc(COLS, sizeof(Col) * (NCOLS + 1)); COLS[NCOLS] = tmp; return &COLS[NCOLS++];
}
static void colSave(Col *k, Node *c) {
#ifdef JB_WASM
    { Value all = v_list(1); list_push(all.u.l, v_copy(k->pairs)); list_push(all.u.l, v_copy(k->items));
      char *txt = json_of(all); v_free(&all); int ok = jbw_store_set(k->name, txt); free(txt);
      if (!ok) RT(c, "저장하지 못했습니다: data/%s.json (쓸 수 없는 폴더이거나 디스크가 가득 참)", k->name);
      return; }
#endif
    { char *d = jb_fmt("%s/data", P.root); mkdir(d, 0755); free(d); }
    Value all = v_list(1); list_push(all.u.l, v_copy(k->pairs)); list_push(all.u.l, v_copy(k->items));
    char *txt = json_of(all); v_free(&all);
    char *fp = colFile(k->name, ""), *tmp = colFile(k->name, ".tmp");
    int ok = writeWhole(fp, tmp, txt, strlen(txt));
    free(txt);
    if (!ok) { free(fp); free(tmp); RT(c, "저장하지 못했습니다: data/%s.json (쓸 수 없는 폴더이거나 디스크가 가득 참)", k->name); }
    free(fp); free(tmp);
}
static int keyAt(Col *k, const char *key) {
    List *l = k->pairs.u.l;
    for (int i = 0; i < l->n; i++) { Value *e = &l->items[i]; if (e->k == V_LIST && e->u.l->n == 2 && e->u.l->items[0].k == V_STR && !strcmp(e->u.l->items[0].u.s, key)) return i; }
    return -1;
}
static Value defOf(int ty) { return ty == TY_STRING ? v_str("") : (ty == TY_LIST || ty == TY_COMPOUND) ? v_list(ty == TY_COMPOUND) : v_num(0); }
static Value asType(Value v, Info *info, Node *c) {   /* 꺼낸 값 → 받는 변수의 형식 (zer.ask 의 답과 같은 규칙) */
    int ty = info->ty;
    if (ty == TY_COMPOUND) { if (v.k == V_LIST) { v.u.l->comp = 1; return v; } Value l = v_list(1); list_push(l.u.l, v); return l; }
    if (ty == TY_LIST) {
        if (v.k != V_LIST) { Value l = v_list(0); list_push(l.u.l, v); return l; }
        for (int i = 0; i < v.u.l->n; i++) if (v.u.l->items[i].k == V_LIST) { char *j = json_of(v); RT(c, "저장된 값 %s 은(는) 안에 목록이 있어 list 변수에 넣을 수 없습니다 — compound 를 쓰십시오", j); }
        v.u.l->comp = 0; return v;
    }
    if (ty == TY_STRING) { if (v.k != V_STR) { char *j = json_of(v); RT(c, "저장된 값 %s 은(는) 문자열이 아니라 string 변수 '%s' 에 넣을 수 없습니다", j, c->asName); } return v; }
    if (v.k != V_NUM) { char *j = json_of(v); RT(c, "저장된 값 %s 은(는) 숫자가 아니라 %s 변수 '%s' 에 넣을 수 없습니다", j, ty_name(ty), c->asName); }
    if (ty == TY_INT) { double d = v.u.n; long long t = (long long)d; return v_num((double)(int)(unsigned)(t & 0xffffffffLL)); }
    if (ty == TY_BIT) return v_num(v.u.n != 0);
    return v;
}
static void norm(Value *v) {   /* JSON 으로 한 번 돌림 — 행렬 → 목록 · data → 16진수 글자 (웹의 storeNorm 과 같게) */
    char *j = json_of(*v); Value w; if (json_parse(j, &w) > 0) { v_free(v); *v = w; } free(j);
    if (v->k == V_LIST) v->u.l->comp = 1;
}
static void putAs(Node *c, Env *env, Value v) { Slot *sl = slot_of(c->asInfo, c->asName, env, c); v_free(&sl->v); sl->v = v; }
int store_stmt(Node *c, Env *env, int *st) {
    (void)st; const char *n = c->name;
    char *nm = evs(c->args.v[0], env); Col *k = colOf(nm, c); free(nm);
    if (!strcmp(n, "set")) {
        char *key = evs(c->args.v[1], env); Value v = ev(c->args.v[2], env);
        norm(&v);
        int i = keyAt(k, key);
        if (i >= 0) { Value *e = &k->pairs.u.l->items[i].u.l->items[1]; v_free(e); *e = v; }
        else { Value e = v_list(1); list_push(e.u.l, v_str(key)); list_push(e.u.l, v); list_push(k->pairs.u.l, e); }
        free(key); colSave(k, c); return 1;
    }
    if (!strcmp(n, "get")) {
        char *key = evs(c->args.v[1], env); int i = keyAt(k, key); free(key);
        putAs(c, env, i < 0 ? defOf(c->asInfo->ty) : asType(v_copy(k->pairs.u.l->items[i].u.l->items[1]), c->asInfo, c)); return 1;
    }
    if (!strcmp(n, "remove")) {
        char *key = evs(c->args.v[1], env); int i = keyAt(k, key); free(key);
        if (i >= 0) { List *l = k->pairs.u.l; v_free(&l->items[i]); memmove(l->items + i, l->items + i + 1, sizeof(Value) * (l->n - i - 1)); l->n--; colSave(k, c); }
        return 1;
    }
    if (!strcmp(n, "keys")) {
        Value out = v_list(1); List *l = k->pairs.u.l; for (int i = 0; i < l->n; i++) list_push(out.u.l, v_copy(l->items[i].u.l->items[0]));
        putAs(c, env, out); return 1;
    }
    if (!strcmp(n, "append")) {
        Value v = ev(c->args.v[1], env);
        norm(&v);
        list_push(k->items.u.l, v); colSave(k, c); return 1;
    }
    if (!strcmp(n, "items")) { putAs(c, env, v_copy(k->items)); return 1; }
    if (!strcmp(n, "clear")) {
        v_free(&k->pairs); v_free(&k->items); k->pairs = v_list(1); k->items = v_list(1);
#ifdef JB_WASM
        jbw_store_set(k->name, NULL); return 1;
#else
        char *fp = colFile(k->name, ""); remove(fp); free(fp); return 1;
#endif
    }
    return 0;
}
Value store_query(Node *e, Env *env) {   /* 식: has · count · length */
    char *nm = evs(e->args.v[0], env); Col *k = colOf(nm, e); free(nm);
    if (!strcmp(e->name, "has")) { char *key = evs(e->args.v[1], env); int i = keyAt(k, key); free(key); return v_num(i >= 0); }
    if (!strcmp(e->name, "count")) return v_num(k->pairs.u.l->n);
    return v_num(k->items.u.l->n);
}
