/* d04_color.c — 코드 색칠 (JB · 다른 언어 · JSON)
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 색칠 (주석 · 문자열 · 키워드 · 형식 · 숫자) ================= */
static const wchar_t *KW[] = {L"Use",  L"use",   L"Lib", L"call",   L"var",  L"public", L"private", L"if",  L"else",
                              L"loop", L"while", L"run", L"func",   L"true", L"false",  L"as",      L"obj", L"cam",
                              L"spk",  L"to",    L"for", L"parent", L"id",   L"Type",
                              L"try",  L"catch", NULL};
static const wchar_t *TY[] = {L"int",    L"float", L"double",   L"string", L"bit",
                              L"matrix", L"list",  L"compound", L"data",   NULL};

enum { C_TEXT, C_KW, C_TYPE, C_STR, C_NUM, C_COM, C_JKEY, C_JSTR, C_JNUM, C_JLIT, C_BR1, C_BR2, C_BR3, C_N };

/* 웹 판 #hl 의 색: 키워드 분홍 (굵게) · 형식 민트 · 문자열 노랑 · 숫자 보라 · 주석 흐린 보라 (기울임) */
/* JSON (VS Code 처럼): 키 하늘색 · 문자열 값 주황 · 숫자 연두 · true/false/null 파랑 · 괄호는 깊이마다 금색 · 자주 ·
 * 파랑 (밝은 테마는 진한 색) */
static int synLight(void) { return GetRValue(SY.code) + GetGValue(SY.code) + GetBValue(SY.code) < 384; }

static COLORREF jsonCol(int c) {
    static const COLORREF D[7] = {RGB(156, 220, 254), RGB(206, 145, 120), RGB(181, 206, 168), RGB(86, 156, 214),
                                  RGB(255, 215, 0),   RGB(218, 112, 214), RGB(23, 159, 255)};
    static const COLORREF Lt[7] = {RGB(4, 81, 165), RGB(163, 21, 21), RGB(9, 134, 88), RGB(0, 0, 255),
                                   RGB(4, 49, 250), RGB(49, 147, 49), RGB(123, 56, 20)};
    return (synLight() ? Lt : D)[c - C_JKEY];
}

static COLORREF colOf(int c) {
    if (c >= C_JKEY && c <= C_BR3) return jsonCol(c);
    return c == C_KW     ? CR_PINK
           : c == C_TYPE ? CR_MINT
           : c == C_STR  ? CR_YELLOW
           : c == C_NUM  ? CR_VIOLET
           : c == C_COM  ? CR_COM
                         : CR_CODE;
}

static int inList(const wchar_t *w, int n, const wchar_t **L) {
    for (int i = 0; L[i]; i++)
        if ((int)wcslen(L[i]) == n && !wcsncmp(L[i], w, n)) return 1;
    return 0;
}

static void paintRange(int a, int b, int c) {
    CHARFORMAT2W cf;
    ZeroMemory(&cf, sizeof cf);
    cf.cbSize = sizeof cf;
    cf.dwMask = CFM_COLOR | CFM_ITALIC | CFM_BOLD;
    cf.crTextColor = colOf(c);
    cf.dwEffects = (c == C_COM ? CFE_ITALIC : 0) | (c == C_KW ? CFE_BOLD : 0);
    CHARRANGE cr = {a, b};
    SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
    SendMessageW(hEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
}

static wchar_t *editTextRE(int *len) { /* RichEdit 위치와 같은 글자 (\r 하나가 한 칸) */
    int L = GetWindowTextLengthW(hEdit);
    wchar_t *w = malloc((L + 1) * sizeof(wchar_t));
    GETTEXTEX gt = {(DWORD)((L + 1) * sizeof(wchar_t)), GT_DEFAULT, 1200, NULL, NULL};
    L = (int)SendMessageW(hEdit, EM_GETTEXTEX, (WPARAM)&gt, (LPARAM)w);
    w[L] = 0;
    *len = L;
    return w;
}

/* ---- 다른 언어 (js · Node · C · C++ · C# · Python · 배치 · JSON) 의 색칠: 같은 색 (키워드 분홍 · 형식 민트 · 문자열
 *   노랑 · 숫자 보라 · 주석) ----
 *   여러 줄 주석 (슬래시 별 … 별 슬래시) 만 줄을 넘음 → 칠할 범위 앞의 글자를 훑어 시작 상태를 앎 (blockBefore) · 그
 *     밖 (문자열 · 파이썬 세 따옴표) 은 줄 안에서 */
enum { LG_JB, LG_C, LG_CPP, LG_CS, LG_JS, LG_PY, LG_BAT, LG_JSON, LG_PLAIN, LG_MD };

static int extIs(const wchar_t *p, const wchar_t *list);

static int langOf(const wchar_t *p) {
    if (extIs(p, L".jb.jbl.jbs")) return LG_JB;
    if (extIs(p, L".c.h")) return LG_C;
    if (extIs(p, L".cpp.hpp.cc.cxx.hh")) return LG_CPP;
    if (extIs(p, L".cs")) return LG_CS;
    if (extIs(p, L".js.mjs.cjs.ts.php"))
        return LG_JS; /* PHP 도 JS 색칠 (// 와 블록 주석 · 문자열 · 거의 같은 키워드) */
    if (extIs(p, L".py")) return LG_PY;
    if (extIs(p, L".bat.cmd")) return LG_BAT;
    if (extIs(p, L".json.csproj")) return LG_JSON;
    if (extIs(p, L".md.jbx")) return LG_MD; /* .jbx = 사용자 라이브러리 설명서 (마크다운으로 보여 줌 · jbxDocA) */
    return p[0] ? LG_PLAIN : LG_JB; /* 그 밖 = 색 없이 */
}

static const wchar_t *KW_C[] = {L"if",      L"else",     L"for",      L"while",  L"do",     L"switch", L"case",
                                L"default", L"break",    L"continue", L"return", L"goto",   L"sizeof", L"typedef",
                                L"struct",  L"union",    L"enum",     L"static", L"extern", L"const",  L"volatile",
                                L"inline",  L"register", L"restrict", L"NULL",   L"true",   L"false",  NULL};
static const wchar_t *KW_CPP[] = {
    L"class",    L"namespace", L"template",    L"typename",         L"public",     L"private",      L"protected",
    L"virtual",  L"override",  L"new",         L"delete",           L"this",       L"try",          L"catch",
    L"throw",    L"using",     L"nullptr",     L"operator",         L"friend",     L"constexpr",    L"noexcept",
    L"explicit", L"mutable",   L"static_cast", L"reinterpret_cast", L"const_cast", L"dynamic_cast", L"final",
    NULL};
static const wchar_t *KW_CS[] = {
    L"if",        L"else",  L"for",      L"foreach", L"in",        L"while",    L"do",       L"switch",    L"case",
    L"default",   L"break", L"continue", L"return",  L"goto",      L"class",    L"struct",   L"interface", L"enum",
    L"namespace", L"using", L"public",   L"private", L"protected", L"internal", L"static",   L"readonly",  L"const",
    L"new",       L"this",  L"base",     L"try",     L"catch",     L"finally",  L"throw",    L"null",      L"true",
    L"false",     L"async", L"await",    L"var",     L"override",  L"virtual",  L"abstract", L"sealed",    L"partial",
    L"out",       L"ref",   L"params",   L"is",      L"as",        L"typeof",   L"unsafe",   L"fixed",     L"lock",
    L"get",       L"set",   L"record",   NULL};
static const wchar_t *KW_JS[] = {
    L"if",        L"else",    L"for",    L"of",         L"in",      L"while",    L"do",      L"switch",
    L"case",      L"default", L"break",  L"continue",   L"return",  L"function", L"class",   L"extends",
    L"new",       L"this",    L"super",  L"const",      L"let",     L"var",      L"try",     L"catch",
    L"finally",   L"throw",   L"typeof", L"instanceof", L"delete",  L"void",     L"yield",   L"async",
    L"await",     L"import",  L"export", L"from",       L"require", L"module",   L"exports", L"null",
    L"undefined", L"true",    L"false",  L"static",     L"get",     L"set",      NULL};
static const wchar_t *KW_PY[] = {
    L"if",      L"elif",  L"else",   L"for",   L"while",    L"in",     L"not",    L"and",      L"or",     L"is",
    L"def",     L"class", L"return", L"yield", L"import",   L"from",   L"as",     L"with",     L"try",    L"except",
    L"finally", L"raise", L"pass",   L"break", L"continue", L"lambda", L"global", L"nonlocal", L"assert", L"del",
    L"async",   L"await", L"None",   L"True",  L"False",    L"self",   NULL};
static const wchar_t *KW_BAT[] = {L"echo",  L"set",   L"if",    L"else", L"goto",     L"call",       L"exit",
                                  L"for",   L"in",    L"do",    L"not",  L"exist",    L"errorlevel", L"defined",
                                  L"cd",    L"pause", L"where", L"chcp", L"setlocal", L"endlocal",   L"start",
                                  L"shift", L"off",   L"on",    L"nul",  NULL};
static const wchar_t *KW_JSON[] = {L"true", L"false", L"null", NULL};
static const wchar_t *TY_C[] = {L"int",      L"char",    L"short",    L"long",     L"float",    L"double",  L"void",
                                L"unsigned", L"signed",  L"bool",     L"size_t",   L"int8_t",   L"int16_t", L"int32_t",
                                L"int64_t",  L"uint8_t", L"uint16_t", L"uint32_t", L"uint64_t", L"wchar_t", L"FILE",
                                L"auto",     L"string",  L"vector",   L"map",      L"std",      NULL};
static const wchar_t *TY_CS[] = {L"int",   L"long",       L"short",  L"byte",   L"sbyte",   L"uint",
                                 L"ulong", L"ushort",     L"float",  L"double", L"decimal", L"bool",
                                 L"char",  L"string",     L"object", L"void",   L"dynamic", L"nint",
                                 L"List",  L"Dictionary", L"Task",   NULL};
static const wchar_t *TY_JS[] = {L"Array", L"Object", L"String",  L"Number",  L"Boolean", L"Map",  L"Set",   L"Promise",
                                 L"JSON",  L"Math",   L"console", L"process", L"Buffer",  L"Date", L"Error", NULL};
static const wchar_t *TY_PY[] = {L"int",   L"float",  L"str",   L"bool", L"list",  L"dict", L"tuple", L"set",
                                 L"bytes", L"object", L"print", L"len",  L"range", L"open", NULL};

static int inListI(const wchar_t *w, int n, const wchar_t **L) {
    for (int i = 0; L[i]; i++)
        if ((int)wcslen(L[i]) == n && !_wcsnicmp(L[i], w, n)) return 1;
    return 0;
}

static int lgBlock(int lg) { return lg == LG_C || lg == LG_CPP || lg == LG_CS || lg == LG_JS; }

/* 문자 위치 ca 앞에서 여러 줄 주석 안인지 (그 앞 글자를 모두 훑음 · 문자열 · // 주석 안의 여는 표시는 셈하지 않음) */
static int blockBefore(LONG ca, int lg) {
    if (!lgBlock(lg) || ca <= 0) return 0;
    wchar_t *w = malloc((ca + 2) * sizeof(wchar_t));
    TEXTRANGEW tr = {{0, ca}, w};
    int L = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr), in = 0;
    w[L] = 0;
    for (int i = 0; i < L; i++) {
        wchar_t c = w[i];
        if (in) {
            if (c == L'*' && w[i + 1] == L'/') {
                in = 0;
                i++;
            }
            continue;
        }
        if (c == L'/' && w[i + 1] == L'*') {
            in = 1;
            i++;
            continue;
        }
        if (c == L'/' && w[i + 1] == L'/') {
            while (i < L && w[i] != L'\r' && w[i] != L'\n') i++;
            continue;
        }
        if (c == L'"' || c == L'\'' || (c == L'`' && lg == LG_JS)) {
            wchar_t q = c;
            i++;
            while (i < L && w[i] != q && w[i] != L'\r' && w[i] != L'\n') {
                if (w[i] == L'\\') i++;
                i++;
            }
        }
    }
    free(w);
    return in;
}

/* 줄들 w[0..L) (ca 부터) 을 lg 규칙으로 칠함 — PAINT(시작, 끝, 색) */
#define CPAINT(x, y, c) paintFn(ca + (x), ca + (y), (c))

/* 마크다운 (.md · .jbx 설명서): 줄마다 — # 제목 = 분홍 · ``` 울타리 · > 인용 = 주석색 · 목록 표시 = 보라 · `코드` =
 * 노랑 · **굵게** = 민트 (울타리 안 여러 줄은 색 없이 · 줄 안에서 끝남) */
static void mdColor(const wchar_t *w, int L, LONG ca, void (*paintFn)(long, long, int)) {
    for (int i = 0; i < L;) {
        int e = i;
        while (e < L && w[e] != L'\r' && w[e] != L'\n') e++;
        int b = i;
        while (b < e && (w[b] == L' ' || w[b] == L'\t')) b++;
        if (b < e && w[b] == L'#') CPAINT(b, e, C_KW);
        else if (b + 2 < e + 1 && e - b >= 3 && w[b] == L'`' && w[b + 1] == L'`' && w[b + 2] == L'`')
            CPAINT(b, e, C_COM);
        else if (b < e && w[b] == L'>') CPAINT(b, e, C_COM);
        else {
            int k = b;
            if (k + 1 < e && (w[k] == L'-' || w[k] == L'*' || w[k] == L'+') && w[k + 1] == L' ')
                CPAINT(k, k + 1, C_NUM);
            else {
                int d = k;
                while (d < e && iswdigit(w[d])) d++;
                if (d > k && d + 1 < e && w[d] == L'.' && w[d + 1] == L' ') CPAINT(k, d + 1, C_NUM);
            }
            for (int j = b; j < e; j++) {
                if (w[j] == L'`') {
                    int q = j + 1;
                    while (q < e && w[q] != L'`') q++;
                    if (q < e) {
                        CPAINT(j, q + 1, C_STR);
                        j = q;
                    }
                } else if (w[j] == L'*' && j + 1 < e && w[j + 1] == L'*') {
                    int q = j + 2;
                    while (q + 1 < e && !(w[q] == L'*' && w[q + 1] == L'*')) q++;
                    if (q + 1 < e) {
                        CPAINT(j, q + 2, C_TYPE);
                        j = q + 1;
                    }
                }
            }
        }
        i = e;
        while (i < L && (w[i] == L'\r' || w[i] == L'\n')) i++;
    }
}

static void codeColor(const wchar_t *w, int L, LONG ca, int lg, int inB, void (*paintFn)(long, long, int)) {
    const wchar_t **kw = lg == LG_C     ? KW_C
                         : lg == LG_CPP ? KW_CPP
                         : lg == LG_CS  ? KW_CS
                         : lg == LG_JS  ? KW_JS
                         : lg == LG_PY  ? KW_PY
                         : lg == LG_BAT ? KW_BAT
                                        : KW_JSON;
    const wchar_t **ty = lg == LG_C || lg == LG_CPP ? TY_C
                         : lg == LG_CS              ? TY_CS
                         : lg == LG_JS              ? TY_JS
                         : lg == LG_PY              ? TY_PY
                                                    : NULL;
    int bol = 1; /* 줄 첫머리 (빈칸만 지남) */
    for (int i = 0; i < L;) {
        wchar_t c = w[i];
        if (c == L'\r' || c == L'\n') {
            bol = 1;
            i++;
            continue;
        }
        if (inB) {
            int j = i;
            while (j < L && !(w[j] == L'*' && j + 1 < L && w[j + 1] == L'/')) j++;
            if (j < L) {
                j += 2;
                inB = 0;
            }
            CPAINT(i, j, C_COM);
            i = j;
            bol = 0;
            continue;
        }
        if (c == L' ' || c == L'\t') {
            i++;
            continue;
        }
        int lineCom = (lgBlock(lg) && c == L'/' && i + 1 < L && w[i + 1] == L'/') || (lg == LG_PY && c == L'#') ||
                      (lg == LG_BAT && bol &&
                       ((c == L':' && i + 1 < L && w[i + 1] == L':') ||
                        ((c == L'r' || c == L'R') && i + 3 <= L && !_wcsnicmp(w + i, L"rem", 3) &&
                         (i + 3 == L || w[i + 3] == L' ' || w[i + 3] == L'\r' || w[i + 3] == L'\n'))));
        if (lineCom) {
            int j = i;
            while (j < L && w[j] != L'\r' && w[j] != L'\n') j++;
            CPAINT(i, j, C_COM);
            i = j;
            continue;
        }
        if (lgBlock(lg) && c == L'/' && i + 1 < L && w[i + 1] == L'*') {
            inB = 1;
            int j = i + 2;
            while (j < L && !(w[j] == L'*' && j + 1 < L && w[j + 1] == L'/')) j++;
            if (j < L) {
                j += 2;
                inB = 0;
            }
            CPAINT(i, j, C_COM);
            i = j;
            bol = 0;
            continue;
        }
        if ((lg == LG_C || lg == LG_CPP || lg == LG_CS) && bol && c == L'#') { /* #include <x.h> · #define … */
            int j = i + 1;
            while (j < L && (w[j] == L' ' || w[j] == L'\t')) j++;
            while (j < L && iswalpha(w[j])) j++;
            CPAINT(i, j, C_KW);
            int k = j;
            while (k < L && (w[k] == L' ' || w[k] == L'\t')) k++;
            if (k < L && w[k] == L'<') {
                int e = k;
                while (e < L && w[e] != L'>' && w[e] != L'\r' && w[e] != L'\n') e++;
                if (e < L && w[e] == L'>') e++;
                CPAINT(k, e, C_STR);
                j = e;
            }
            i = j;
            bol = 0;
            continue;
        }
        bol = 0;
        if (c == L'"' || (c == L'\'' && lg != LG_BAT && lg != LG_JSON) || (c == L'`' && lg == LG_JS)) {
            int j = i + 1;
            if (lg == LG_PY && i + 2 < L && w[i + 1] == c && w[i + 2] == c) { /* 세 따옴표 (줄 안에서만) */
                j = i + 3;
                while (j < L && !(w[j] == c && j + 2 < L && w[j + 1] == c && w[j + 2] == c) && w[j] != L'\r' &&
                       w[j] != L'\n')
                    j++;
                if (j + 2 < L && w[j] == c) j += 3;
            } else {
                while (j < L && w[j] != c && w[j] != L'\r' && w[j] != L'\n') {
                    if (w[j] == L'\\' && lg != LG_BAT && j + 1 < L) j++;
                    j++;
                }
                if (j < L && w[j] == c) j++;
            }
            CPAINT(i, j, C_STR);
            i = j;
            continue;
        }
        if (lg == LG_BAT && c == L'%') { /* %이름% · %~dp0 · %1 */
            int j = i + 1;
            if (j < L && w[j] == L'~') {
                while (j < L && iswalnum(w[j])) j++;
            } else if (j < L && iswdigit(w[j])) j++;
            else {
                while (j < L && w[j] != L'%' && w[j] != L'\r' && w[j] != L'\n' && w[j] != L' ') j++;
                if (j < L && w[j] == L'%') j++;
            }
            CPAINT(i, j, C_NUM);
            i = j;
            continue;
        }
        /* 이름표 */
        if (lg == LG_BAT && c == L':' && (i == 0 || w[i - 1] == L'\n' || w[i - 1] == L'\r')) {
            int j = i;
            while (j < L && w[j] != L'\r' && w[j] != L'\n' && w[j] != L' ') j++;
            CPAINT(i, j, C_KW);
            i = j;
            continue;
        }
        if ((c >= L'0' && c <= L'9') && (i == 0 || !(iswalnum(w[i - 1]) || w[i - 1] == L'_'))) {
            int j = i;
            while (j < L && (iswalnum(w[j]) || w[j] == L'.' || w[j] == L'_')) j++;
            CPAINT(i, j, C_NUM);
            i = j;
            continue;
        }
        if (iswalpha(c) || c == L'_' || (c == L'@' && lg == LG_BAT)) {
            int j = i + (c == L'@');
            while (j < L && (iswalnum(w[j]) || w[j] == L'_')) j++;
            int a = i + (c == L'@');
            if (lg == LG_BAT ? inListI(w + a, j - a, kw) : inList(w + a, j - a, kw)) CPAINT(i, j, C_KW);
            else if (ty && inList(w + a, j - a, ty)) CPAINT(i, j, C_TYPE);
            i = j;
            continue;
        }
        i++;
    }
}

static void jsonColor(const wchar_t *w, int L, LONG ca, int depth, void (*paintFn)(long, long, int)) {
    for (int i = 0; i < L;) {
        wchar_t c = w[i];
        if (c == L'"') {
            int j = i + 1;
            while (j < L && w[j] != L'"' && w[j] != L'\r' && w[j] != L'\n') {
                if (w[j] == L'\\' && j + 1 < L) j++;
                j++;
            }
            if (j < L && w[j] == L'"') j++;
            int k = j;
            while (k < L && (w[k] == L' ' || w[k] == L'\t')) k++;
            CPAINT(i, j, k < L && w[k] == L':' ? C_JKEY : C_JSTR);
            i = j;
            continue;
        }
        /* jsonc */
        if (c == L'/' && i + 1 < L && w[i + 1] == L'/') {
            int j = i;
            while (j < L && w[j] != L'\r' && w[j] != L'\n') j++;
            CPAINT(i, j, C_COM);
            i = j;
            continue;
        }
        if (c == L'{' || c == L'[') {
            CPAINT(i, i + 1, C_BR1 + depth % 3);
            depth++;
            i++;
            continue;
        }
        if (c == L'}' || c == L']') {
            if (depth > 0) depth--;
            CPAINT(i, i + 1, C_BR1 + depth % 3);
            i++;
            continue;
        }
        if ((c >= L'0' && c <= L'9') || (c == L'-' && i + 1 < L && w[i + 1] >= L'0' && w[i + 1] <= L'9')) {
            int j = i + 1;
            while (j < L && (iswalnum(w[j]) || w[j] == L'.' ||
                             ((w[j] == L'+' || w[j] == L'-') && (w[j - 1] == L'e' || w[j - 1] == L'E'))))
                j++;
            CPAINT(i, j, C_JNUM);
            i = j;
            continue;
        }
        if (iswalpha(c)) {
            int j = i;
            while (j < L && iswalnum(w[j])) j++;
            if (inList(w + i, j - i, KW_JSON)) CPAINT(i, j, C_JLIT);
            i = j;
            continue;
        }
        i++;
    }
}

/* JB (.jb · .jbl): 주석 · 문자열 (%이름% · 이스케이프) · 링크 · 숫자 · 키워드 · 형식 */
static void jbColor(const wchar_t *w, int L, LONG ca, void (*paintFn)(long, long, int)) {
    for (int i = 0; i < L;) {
        wchar_t c = w[i];
        if (c == L'/' && i + 1 < L && w[i + 1] == L'/') {
            int j = i;
            while (j < L && w[j] != L'\r' && w[j] != L'\n') j++;
            CPAINT(i, j, C_COM);
            i = j;
            continue;
        }
        if (c == L'"') {
            int j = i + 1;
            while (j < L && w[j] != L'"' && w[j] != L'\r' && w[j] != L'\n') {
                if (w[j] == L'\\' && j + 1 < L) j++;
                j++;
            }
            if (j < L && w[j] == L'"') j++;
            CPAINT(i, j, C_STR);
            for (
                int k = i + 1; k < j - 1;
                k++) { /* "…%이름%…" 의 %이름% · %별칭.변수% 를 강조 (웹 판 Lite 와 같게 · %% = % 글자라 건너뜀) · \n \t \" \\ 같은 이스케이프는 민트 */
                if (w[k] == L'\\' && k + 1 < j) {
                    CPAINT(k, k + 2, C_TYPE);
                    k++;
                    continue;
                }
                if (w[k] != L'%') continue;
                if (w[k + 1] == L'%') {
                    k++;
                    continue;
                }
                int q = k + 1, dots = 0;
                if (!(iswalpha(w[q]) || w[q] == L'_' || w[q] > 0x7f)) continue;
                while (q < j && (iswalnum(w[q]) || w[q] == L'_' || w[q] > 0x7f ||
                                 (w[q] == L'.' && !dots && q + 1 < j &&
                                  (iswalpha(w[q + 1]) || w[q + 1] == L'_' || w[q + 1] > 0x7f)))) {
                    if (w[q] == L'.') dots++;
                    q++;
                }
                if (q < j && w[q] == L'%') {
                    CPAINT(k, q + 1, C_KW);
                    k = q;
                }
            }
            i = j;
            continue;
        }
        /* 링크 [[주소|색]] (웹 판 urlish 와 거의 같게: 빈칸 · 따옴표 · 쉼표 · 대괄호 없음 + . 또는 :) */
        if (c == L'[' && i + 1 < L && w[i + 1] == L'[') {
            int j = i + 2, dot = 0;
            while (j + 1 < L && !(w[j] == L']' && w[j + 1] == L']') && w[j] > L' ' && w[j] != L'"' && w[j] != L',' &&
                   w[j] != L'[' && w[j] != L']') {
                if (w[j] == L'.' || w[j] == L':') dot = 1;
                j++;
            }
            if (dot && j + 1 < L && w[j] == L']' && w[j + 1] == L']') {
                CPAINT(i, j + 2, C_STR);
                i = j + 2;
                continue;
            }
        }
        if ((c >= L'0' && c <= L'9') && (i == 0 || !(iswalnum(w[i - 1]) || w[i - 1] == L'_'))) {
            int j = i;
            while (j < L && (iswalnum(w[j]) || w[j] == L'.')) j++;
            CPAINT(i, j, C_NUM);
            i = j;
            continue;
        }
        if (iswalpha(c) || c == L'_') {
            int j = i;
            while (j < L && (iswalnum(w[j]) || w[j] == L'_')) j++;
            if (inList(w + i, j - i, KW)) CPAINT(i, j, C_KW);
            else if (inList(w + i, j - i, TY)) CPAINT(i, j, C_TYPE);
            i = j;
            continue;
        }
        i++;
    }
}

#undef CPAINT

/* 줄 끝의 상태 (다음 줄 시작 상태): 여러 줄 주석 언어 = 주석 안인지 · JSON = 괄호 깊이 · 그 밖 0 */
static int lineState(const wchar_t *w, int L, int lg, int st) {
    if (lg == LG_JSON) {
        for (int i = 0; i < L; i++) {
            wchar_t c = w[i];
            if (c == L'"') {
                i++;
                while (i < L && w[i] != L'"' && w[i] != L'\r' && w[i] != L'\n') {
                    if (w[i] == L'\\') i++;
                    i++;
                }
            } else if (c == L'/' && i + 1 < L && w[i + 1] == L'/') break;
            else if (c == L'{' || c == L'[') st++;
            else if ((c == L'}' || c == L']') && st > 0) st--;
        }
        return st;
    }
    if (!lgBlock(lg)) return 0;
    for (int i = 0; i < L; i++) {
        wchar_t c = w[i];
        if (st) {
            if (c == L'*' && i + 1 < L && w[i + 1] == L'/') {
                st = 0;
                i++;
            }
            continue;
        }
        if (c == L'/' && i + 1 < L && w[i + 1] == L'*') {
            st = 1;
            i++;
            continue;
        }
        if (c == L'/' && i + 1 < L && w[i + 1] == L'/') break;
        if (c == L'"' || c == L'\'' || (c == L'`' && lg == LG_JS)) {
            wchar_t q = c;
            i++;
            while (i < L && w[i] != q && w[i] != L'\r' && w[i] != L'\n') {
                if (w[i] == L'\\') i++;
                i++;
            }
        }
    }
    return st;
}

static int jsonDepthBefore(LONG ca) {
    if (ca <= 0) return 0;
    wchar_t *w = malloc((ca + 2) * sizeof(wchar_t));
    if (!w) return 0;
    TEXTRANGEW tr = {{0, ca}, w};
    int L = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
    w[L] = 0;
    int d = lineState(w, L, LG_JSON, 0);
    free(w);
    return d;
}

/* 줄마다 칠한 내용 (글자 + 시작 상태) 의 지문 — 같으면 다시 칠하지 않음 (칠할 때마다 화면 전체가 다시 그려져 글자가
 *   깜빡이던 것)
 *   고칠 때 (EN_CHANGE) 커서 줄 둘레를 지우고 · 줄 수가 바뀌면 그 뒤 줄 지문을 함께 밀어 둠 · 파일 · 테마 · 글꼴이
 *     바뀌면 (recolor) 모두 지움 */
static unsigned *LKEY;
static int LKN, LKLINES = -1;

static void lkReset(void) {
    if (LKEY) memset(LKEY, 0, LKN * sizeof *LKEY);
    LKLINES = -1;
}

static void lkEnsure(int n) {
    if (n <= LKN) return;
    int m = n + 256;
    unsigned *p = realloc(LKEY, m * sizeof *p);
    if (!p) return;
    memset(p + LKN, 0, (m - LKN) * sizeof *p);
    LKEY = p;
    LKN = m;
}

static void lkEdit(void) {
    if (!hEdit) return;
    int n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0);
    CHARRANGE cr;
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    int c = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax), d = LKLINES >= 0 ? n - LKLINES : 0,
        ad = d < 0 ? -d : d;
    lkEnsure(n + ad + 2);
    if (!LKEY || c < 0) {
        LKLINES = n;
        return;
    }
    if (d > 0) {
        for (int i = LKN - 1; i > c; i--) LKEY[i] = i - d >= 0 ? LKEY[i - d] : 0;
    } else if (d < 0) {
        for (int i = c + 1; i < LKN; i++) LKEY[i] = i - d < LKN ? LKEY[i - d] : 0;
    }
    for (int i = c - ad - 1; i <= c + 1; i++)
        if (i >= 0 && i < LKN) LKEY[i] = 0;
    LKLINES = n;
}

/* 색칠은 줄 안에서 끝남 (주석 · 문자열이 줄을 넘지 않음) → 아무 줄 범위나 따로 칠해도 결과가 같음
 *   고친 뒤: 보이는 줄 (+ 커서 줄) 만 바로 · 나머지는 TIMER_BGCOLOR 로 조금씩 (긴 파일에서 멈추지 않게)
 *   TOM (ITextDocument) 범위로 칠함 — 선택 · 스크롤을 건드리지 않고 · 되돌리기 기록에 남기지 않고 (tomSuspend) ·
 *     Freeze 로 다시 그리기를 한 번만 */
static ITextDocument *TDOC;
static int BGLINE = -1, COMPOSING; /* 다음에 칠할 화면 밖 줄 (-1 = 끝남) · 한글 등 조합 중 */
/* 이름 (run call) 이 없는 최상위 run 줄 끝에 그 run 의 자동 id 를 흐리게 — 실행기 rt_run_id 와 같은 값 (프로젝트 기준
 *   경로 + 그 파일의 몇 번째 run · FNV-1a 64)
 *   최상위 run = 줄 맨 앞 (들여쓰기 없음) 의 run · 고칠 때마다 (ver) 다시 셈 */
static int RIDDOC = -1, RIDVER = -1, NRID;
static int RIDLN[512];
static wchar_t RIDTX[512][24];

static void ridCompute(void) {
    if (CURD < 0) {
        NRID = 0;
        return;
    }
    if (RIDDOC == CURD && RIDVER == DOCS[CURD].ver) return;
    RIDDOC = CURD;
    RIDVER = DOCS[CURD].ver;
    NRID = 0;
    const wchar_t *p = DOCS[CURD].path;
    size_t pl = wcslen(PROJ);
    if (DOCS[CURD].kind || !extIs(p, L".jb") || !pl || _wcsnicmp(p, PROJ, pl) || (p[pl] != L'\\' && p[pl] != L'/'))
        return;
    char rel[MAX_PATH * 3];
    WideCharToMultiByte(CP_UTF8, 0, p + pl + 1, -1, rel, sizeof rel, NULL, NULL);
    rel[sizeof rel - 1] = 0;
    int n = GetWindowTextLengthW(hEdit);
    wchar_t *w = malloc((n + 1) * sizeof(wchar_t));
    if (!w) return;
    GetWindowTextW(hEdit, w, n + 1);
    int line = 0, k = 0;
    for (wchar_t *q = w; *q;) {
        wchar_t *e = q;
        while (*e && *e != L'\r' && *e != L'\n') e++;
        if (e - q >= 3 && !wcsncmp(q, L"run", 3) && !(iswalnum(q[3]) || q[3] == L'_')) {
            int named = 0;
            for (wchar_t *z = q + 3; z < e && *z != L'{'; z++)
                if (!wcsncmp(z, L"call", 4) && (z == q + 3 || !iswalnum(z[-1])) && !iswalnum(z[4])) {
                    named = 1;
                    break;
                }
            if (!named && NRID < 512) {
                unsigned long long hsh = 0xcbf29ce484222325ULL;
                for (const unsigned char *c = (const unsigned char *)rel; *c; c++) {
                    hsh ^= *c == '\\' ? '/' : *c;
                    hsh *= 0x100000001b3ULL;
                }
                char ks[24];
                snprintf(ks, sizeof ks, "#%d", k);
                for (const unsigned char *c = (const unsigned char *)ks; *c; c++) {
                    hsh ^= *c;
                    hsh *= 0x100000001b3ULL;
                }
                RIDLN[NRID] = line;
                _snwprintf(RIDTX[NRID], 24, L"%04llx-%04llx-%04llx-%04llx", (hsh >> 48) & 0xffff, (hsh >> 32) & 0xffff,
                           (hsh >> 16) & 0xffff, hsh & 0xffff);
                RIDTX[NRID][23] = 0;
                NRID++;
            }
            k++;
        }
        if (*e == L'\r' && e[1] == L'\n') e++;
        q = *e ? e + 1 : e;
        line++;
    }
    free(w);
}

static void ridPaint(HWND h) {
    ridCompute();
    if (!NRID) return;
    RECT rc;
    GetClientRect(h, &rc);
    int first = (int)SendMessageW(h, EM_GETFIRSTVISIBLELINE, 0, 0), lh = SC(22 * ZOOM / 100);
    HDC dc = GetDC(h);
    if (!dc) return;
    for (int i = 0; i < NRID; i++) {
        if (RIDLN[i] < first) continue;
        int ci = (int)SendMessageW(h, EM_LINEINDEX, RIDLN[i], 0);
        if (ci < 0) continue;
        int len = (int)SendMessageW(h, EM_LINELENGTH, ci, 0);
        POINTL pt;
        SendMessageW(h, EM_POSFROMCHAR, (WPARAM)&pt, ci + len);
        if (pt.y > rc.bottom) break;
        if (len > 0) {
            POINTL p0;
            SendMessageW(h, EM_POSFROMCHAR, (WPARAM)&p0, ci + len - 1);
            if (pt.x <= p0.x) pt.x = p0.x + SC(8);
        }
        textAt(dc, hFontCode, mix(TH.bg, TH.text, 70), pt.x + SC(18), pt.y, rc.right - pt.x - SC(18), lh, RIDTX[i],
               DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    ReleaseDC(h, dc);
}

/* 한글 등 조합 중에는 색칠하지 않음 */
static LRESULT CALLBACK editSub(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref) {
    (void)id;
    (void)ref;
    if (msg == WM_IME_STARTCOMPOSITION) COMPOSING = 1;
    else if (msg == WM_IME_ENDCOMPOSITION) COMPOSING = 0;
    if (msg == WM_PAINT) {
        LRESULT r = DefSubclassProc(h, msg, wp, lp);
        ridPaint(h);
        return r;
    } /* run 의 자동 id */
    return DefSubclassProc(h, msg, wp, lp);
}

static void tomInit(void) {
    SetWindowSubclass(hEdit, editSub, 1, 0);
    IRichEditOle *ole = NULL;
    static const GUID IID_TDoc = {0x8CC497C0, 0xA1DF, 0x11CE, {0x80, 0x98, 0x00, 0xAA, 0x00, 0x47, 0xBE, 0x5D}};
    if (SendMessageW(hEdit, EM_GETOLEINTERFACE, 0, (LPARAM)&ole) && ole) {
        ole->lpVtbl->QueryInterface(ole, &IID_TDoc, (void **)&TDOC);
        ole->lpVtbl->Release(ole);
    }
}

static void tomPaint(long a, long b, int c) {
    ITextRange *r = NULL;
    ITextFont *f = NULL;
    if (FAILED(TDOC->lpVtbl->Range(TDOC, a, b, &r)) || !r) return;
    if (SUCCEEDED(r->lpVtbl->GetFont(r, &f)) && f) {
        f->lpVtbl->SetForeColor(f, (long)colOf(c));
        f->lpVtbl->SetItalic(f, c == C_COM ? tomTrue : tomFalse);
        f->lpVtbl->SetBold(f, c == C_KW ? tomTrue : tomFalse);
        f->lpVtbl->Release(f);
    }
    r->lpVtbl->Release(r);
}

static void tomPaintL(long a, long b, int c) { tomPaint(a, b, c); }

/* 글꼴 이름을 코드 글꼴 (CODEFACE · 기본 Consolas) 로 되돌림 (한글 · 한자 · 가나 밖의 글자만): 한국어 입력기로 친
 *   영문 · 빈칸이 RichEdit 의 자동 글꼴 (맑은 고딕) 로 들어가
 *   띄어쓰기 폭이 불러온 글과 달라지던 것 (0.9.7 뒤) — 칠할 때마다 그 줄의 영문 묶음을 고정폭 글꼴로 */
/* 0x2000~ = 문장 부호 (— · …) 는 고정폭 쪽 */
static int cjkCh(wchar_t c) { return c >= 0x1100 && !(c >= 0x2000 && c <= 0x206F); }

static void codeFace(long ca, const wchar_t *w, int L) {
    for (int i = 0; i < L;) {
        if (cjkCh(w[i])) {
            i++;
            continue;
        }
        int j = i;
        while (j < L && !cjkCh(w[j])) j++;
        if (TDOC) {
            ITextRange *r = NULL;
            ITextFont *f = NULL;
            if (SUCCEEDED(TDOC->lpVtbl->Range(TDOC, ca + i, ca + j, &r)) && r) {
                if (SUCCEEDED(r->lpVtbl->GetFont(r, &f)) && f) {
                    f->lpVtbl->SetName(f, (BSTR)CODEF_B.s);
                    f->lpVtbl->Release(f);
                }
                r->lpVtbl->Release(r);
            }
        } else {
            CHARFORMAT2W cf;
            ZeroMemory(&cf, sizeof cf);
            cf.cbSize = sizeof cf;
            cf.dwMask = CFM_FACE;
            wcscpy(cf.szFaceName, CODEFACE);
            CHARRANGE cr = {ca + i, ca + j};
            SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&cr);
            SendMessageW(hEdit, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&cf);
        }
        i = j;
    }
}

static void paintRangeL(long a, long b, int c) { paintRange((int)a, (int)b, c); }

/* [la, lb] 줄을 칠함 */
static void colorLines(int la, int lb) {
    if (!hEdit || CURD < 0) return;
    int n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0);
    if (la < 0) la = 0;
    if (lb >= n) lb = n - 1;
    if (la > lb) return;
    LONG ca = (LONG)SendMessageW(hEdit, EM_LINEINDEX, la, 0),
         cb = lb + 1 < n ? (LONG)SendMessageW(hEdit, EM_LINEINDEX, lb + 1, 0) : -1;
    if (ca < 0) return;
    if (cb < 0) {
        GETTEXTLENGTHEX gl = {GTL_NUMCHARS | GTL_PRECISE, 1200};
        cb = (LONG)SendMessageW(hEdit, EM_GETTEXTLENGTHEX, (WPARAM)&gl, 0);
    }
    if (cb <= ca) return;
    int L = cb - ca;
    wchar_t *w = malloc((L + 2) * sizeof(wchar_t));
    TEXTRANGEW tr = {{ca, cb}, w};
    L = (int)SendMessageW(hEdit, EM_GETTEXTRANGE, 0, (LPARAM)&tr);
    w[L] = 0;
    int lg = langOf(DOCS[CURD].path),
        st = lgBlock(lg)     ? blockBefore(ca, lg)
             : lg == LG_JSON ? jsonDepthBefore(ca)
                             : 0,
        fr = 0;
    COLORING = 1;
    DWORD em = (DWORD)SendMessageW(hEdit, EM_SETEVENTMASK, 0, 0);
    long fz = 0;
    CHARRANGE sel;
    POINT sp;
    int ro = 0;
    void (*pf)(long, long, int) = TDOC ? tomPaintL : paintRangeL;
    lkEnsure(lb + 2);
    int line = la, rs = -1, rst = 0;
    for (int s0 = 0; s0 <= L; line++) {
        int e = s0;
        while (e < L && w[e] != L'\r' && w[e] != L'\n') e++;
        int ne = e;
        if (ne < L && w[ne] == L'\r') ne++;
        if (ne < L && w[ne] == L'\n') ne++;
        int fin = s0 >= L;
        if (!fin) {
            unsigned key = 2166136261u ^ (unsigned)lg * 16777619u ^ (unsigned)st * 2654435761u;
            for (int k = s0; k < ne; k++) {
                key ^= w[k];
                key *= 16777619u;
            }
            if (!key) key = 1;
            int dirty = !LKEY || line >= LKN || LKEY[line] != key;
            if (dirty && rs < 0) {
                rs = s0;
                rst = st;
            }
            if (!dirty && rs >= 0) fin = 2;
            if (LKEY && line < LKN) LKEY[line] = key;
        }
        if (fin && rs >= 0) { /* 바뀐 줄 묶음 [rs, s0) 만 칠함 */
            if (!fr) {
                /* 읽기 전용이면 TOM 이 서식을 바꾸지 않음 → 칠하는 동안만 풂 */
                fr = 1;
                ro = (GetWindowLongPtrW(hEdit, GWL_STYLE) & ES_READONLY) != 0;
                if (ro && TDOC) SendMessageW(hEdit, EM_SETREADONLY, FALSE, 0);
                if (TDOC) {
                    TDOC->lpVtbl->Undo(TDOC, tomSuspend, NULL);
                    TDOC->lpVtbl->Freeze(TDOC, &fz);
                } else {
                    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&sel);
                    SendMessageW(hEdit, EM_GETSCROLLPOS, 0, (LPARAM)&sp);
                    SendMessageW(hEdit, WM_SETREDRAW, FALSE, 0);
                }
            }
            int n = s0 - rs;
            const wchar_t *ws = w + rs;
            LONG cs = ca + rs;
            pf(cs, cs + n, C_TEXT);
            codeFace(cs, ws, n);
            if (lg == LG_MD) mdColor(ws, n, cs, pf);
            else if (lg == LG_JSON) jsonColor(ws, n, cs, rst, pf);
            else if (lg == LG_JB) jbColor(ws, n, cs, pf);
            /* JB 가 아닌 파일 (js · C · … · 글자만은 색 없이) */
            else if (lg != LG_PLAIN) codeColor(ws, n, cs, lg, rst, pf);
            rs = -1;
        }
        if (s0 >= L) break;
        st = lineState(w + s0, ne - s0, lg, st);
        s0 = ne > s0 ? ne : L;
    }
    if (fr) {
        if (TDOC) {
            TDOC->lpVtbl->Unfreeze(TDOC, &fz);
            TDOC->lpVtbl->Undo(TDOC, tomResume, NULL);
            if (ro) SendMessageW(hEdit, EM_SETREADONLY, TRUE, 0);
        } else {
            SendMessageW(hEdit, EM_EXSETSEL, 0, (LPARAM)&sel);
            SendMessageW(hEdit, EM_SETSCROLLPOS, 0, (LPARAM)&sp);
            SendMessageW(hEdit, WM_SETREDRAW, TRUE, 0);
            InvalidateRect(hEdit, NULL, FALSE);
        }
    }
    SendMessageW(hEdit, EM_SETEVENTMASK, 0, em);
    COLORING = 0;
    free(w);
}

/* 보이는 줄 (+ 위아래 조금 · 커서 줄) */
static void colorVisible(void) {
    if (!hEdit || CURD < 0 || COMPOSING) return;
    RECT r;
    GetClientRect(hEdit, &r);
    int vis = r.bottom / (SC(20) * ZOOM / 100 > 4 ? SC(20) * ZOOM / 100 : 4) + 2;
    int first = (int)SendMessageW(hEdit, EM_GETFIRSTVISIBLELINE, 0, 0);
    CHARRANGE cr;
    SendMessageW(hEdit, EM_EXGETSEL, 0, (LPARAM)&cr);
    int cl = (int)SendMessageW(hEdit, EM_EXLINEFROMCHAR, 0, cr.cpMax);
    colorLines(first - 4, first + vis + 4);
    if (cl < first - 4 || cl > first + vis + 4) colorLines(cl - 2, cl + 2);
}

/* 파일 전체: 보이는 줄은 바로 · 나머지는 뒤에서 */
static void recolor(void) {
    if (!hEdit || CURD < 0) return;
    lkReset();
    LKLINES = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0);
    colorVisible();
    BGLINE = 0;
    SetTimer(hMain, TIMER_BGCOLOR, 15, NULL);
}

static void colorBackground(void) {
    if (BGLINE < 0 || CURD < 0) {
        KillTimer(hMain, TIMER_BGCOLOR);
        BGLINE = -1;
        return;
    }
    if (COMPOSING) return;
    int n = (int)SendMessageW(hEdit, EM_GETLINECOUNT, 0, 0);
    DWORD t0 = GetTickCount();
    /* 한 번에 12ms 까지 */
    while (BGLINE < n && GetTickCount() - t0 < 12) {
        colorLines(BGLINE, BGLINE + 79);
        BGLINE += 80;
    }
    if (BGLINE >= n) {
        KillTimer(hMain, TIMER_BGCOLOR);
        BGLINE = -1;
    }
}
