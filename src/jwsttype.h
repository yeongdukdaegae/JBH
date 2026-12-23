/* .jwst 를 칠 때의 자동 들여쓰기 (0.11.1) — Windows · Linux JawDev 가 함께 씀 (JWCH = wchar_t · char, JWNL = 줄바꿈 글자)
 *   data{#a{w:a;}} 를 그대로 치면
 *       data{
 *           #a{
 *               w:a;
 *           }
 *       }
 *   '{' = 닫는 괄호까지 세 줄로 · ';' = 다음 줄로 · '}' = 이미 있는 닫는 괄호로 넘어감 (빈 줄은 지움) · '}' 바로 뒤의 새 소켓 = 다음 줄에서
 *   뒤에 글이 이어지는 줄 · 주석 · < ) 안 · 한 줄로 쓰던 괄호 안에서는 아무것도 하지 않음 (이미 쓴 글을 고칠 때)
 *   bef = 줄 처음 ~ 커서 · aft = 커서 뒤의 글 · 돌려줌: 1 = [커서-*db, 커서+*da) 를 ins (0 으로 끝남) 로 바꾸고 커서를 그 처음 + *caret 에 */
#define JWT_MAX 1024
static int jwBl(JWCH c) { return c == ' ' || c == '\t'; }
static int jwNl(JWCH c) { return c == '\r' || c == '\n'; }
static int jwType(int ch, const JWCH *bef, const JWCH *aft, JWCH *ins, int *caret, int *db, int *da) {
    int n = 0, ni = 0, op = 0, lit = 0, o = 0; *db = *da = *caret = 0;
    while (bef[n]) n++;
    while (jwBl(bef[ni])) ni++;
    if (ni > 400) return 0;
    for (int i = 0; i < n; i++) {
        JWCH c = bef[i];
        if (lit) { if (c == ')') lit = 0; }
        else if (c == '<') lit = 1;
        else if (c == '/' && bef[i + 1] == '/') return 0;
        else if (c == '{') op++;
        else if (c == '}' && op) op--;
    }
    if (lit) return 0;
    int r = 0; while (jwBl(aft[r])) r++;
    if (aft[r] && !jwNl(aft[r])) return 0;                      /* 이 줄에 글이 이어짐 */
    int k = r, ls = r; while (aft[k] && (jwBl(aft[k]) || jwNl(aft[k]))) { if (jwNl(aft[k])) ls = k + 1; k++; }
    int ki = k - ls, blank = ni == n;                           /* 다음 글의 들여쓰기 · 지금 줄이 비었나 */
    if (ki > 400) return 0;
    int e = n; while (e > ni && jwBl(bef[e - 1])) e--;
    int after = !op && !blank && bef[e - 1] == '}';             /* 닫은 소켓 바로 뒤 */
#define JWP(c) (ins[o++] = (JWCH)(c))
#define JWI() do { JWP(JWNL); for (int q = 0; q < ni; q++) JWP(bef[q]); } while (0)
    if (ch == '{') {
        if (op) return 0;
        if (aft[k] && (ki > ni || (aft[k] == '}' && ki == ni))) return 0;   /* 이미 있는 안쪽 · 짝 앞에 다시 치는 '{' */
        if (after || (!blank && bef[e - 1] == '/')) { *db = n - e; JWI(); }   /* 'l:en/' 뒤의 소켓도 다음 줄에서 */
        JWP('{'); JWI(); for (int q = 0; q < 4; q++) JWP(' ');
        *caret = o; JWI(); JWP('}'); *da = r; ins[o] = 0; return 1;
    }
    if (ch == '}') {
        if (op) return 0;
        if (aft[k] == '}' && ki < ni) {
            if (blank) *db = n; else { *db = n - e; JWP(JWNL); }
            for (int q = 0; q < ki; q++) JWP(aft[ls + q]);
            JWP('}'); *caret = o; *da = k + 1; ins[o] = 0; return 1;
        }
        if (!blank || !n) return 0;
        *db = bef[n - 1] == '\t' ? 1 : n < 4 ? n : 4; JWP('}'); *caret = o; ins[o] = 0; return 1;
    }
    if (ch == ';') {
        if (op || blank || (aft[k] && aft[k] != '}')) return 0;
        JWP(';'); JWI(); *caret = o; *da = r; ins[o] = 0; return 1;
    }
    if (after && (ch == '#' || (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))) { *db = n - e; JWI(); JWP(ch); *caret = o; *da = r; ins[o] = 0; return 1; }
    return 0;
}
#undef JWP
#undef JWI
