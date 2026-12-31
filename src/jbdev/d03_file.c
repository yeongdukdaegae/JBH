/* d03_file.c — 파일 읽기 · 쓰기 (UTF-8 ↔ 글자)
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 파일 (UTF-8 ↔ 글자) ================= */
static char *readFileA(const wchar_t *p, DWORD *len) {
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    DWORD n = GetFileSize(f, NULL), got = 0;
    char *b = malloc(n + 1);
    if (!b || !ReadFile(f, b, n, &got, NULL)) {
        CloseHandle(f);
        free(b);
        return NULL;
    }
    CloseHandle(f);
    b[got] = 0;
    if (len) *len = got;
    return b;
}

static int writeFileA(const wchar_t *p, const char *b, DWORD n) {
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD w = 0;
    int ok = WriteFile(f, b, n, &w, NULL) && w == n;
    CloseHandle(f);
    return ok;
}

static int isTextName(const wchar_t *p) {
    const wchar_t *x = wcsrchr(p, L'.');
    if (!x) return 0;
    static const wchar_t *E[] = {L".jb",  L".jbl",    L".jbx", L".jbs",  L".json", L".txt", L".md",  L".bat",  L".cmd",
                                 L".tl",  L".csv",    L".js",  L".mjs",  L".cjs",  L".ts",  L".c",   L".h",    L".cpp",
                                 L".hpp", L".cc",     L".cxx", L".hh",   L".cs",   L".py",  L".php", L".html", L".css",
                                 L".xml", L".csproj", L".yml", L".yaml", L".ini",  L".cfg", NULL};
    for (int i = 0; E[i]; i++)
        if (!_wcsicmp(x, E[i])) return 1;
    return 0;
}

/* UTF-8 → 코드 칸 글자 (줄 끝 \r\n) */
static wchar_t *utf8ToEdit(const char *b, int n) {
    int off =
        (n >= 3 && (unsigned char)b[0] == 0xEF && (unsigned char)b[1] == 0xBB && (unsigned char)b[2] == 0xBF) ? 3 : 0;
    int m = MultiByteToWideChar(CP_UTF8, 0, b + off, n - off, NULL, 0);
    wchar_t *w = malloc((m * 2 + 1) * sizeof(wchar_t)), *t = malloc((m + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, b + off, n - off, t, m);
    t[m] = 0;
    int o = 0;
    for (int i = 0; i < m; i++) {
        if (t[i] == L'\r') continue;
        if (t[i] == L'\n') w[o++] = L'\r';
        w[o++] = t[i];
    }
    w[o] = 0;
    free(t);
    return w;
}

/* 파일의 글자 방식: 0 UTF-8 · 1 UTF-8 (BOM) · 2 UTF-16 LE · 3 UTF-16 BE · 4 이 PC 의 옛 방식 (한국어 Windows = CP949)
 * · 5 그 방식으로도 못 읽는 바이트가 있음 (바이트 하나 = 글자 하나) — 저장할 때 그대로 */
enum { EN_U8, EN_BOM, EN_16L, EN_16B, EN_ANSI, EN_RAW };

/* Windows 의 옛 글자 방식 번호 (한국어 = 949) — 이 프로그램은 매니페스트로 UTF-8 이라 CP_ACP 는 늘 65001 */
static UINT sysCp(void) {
    static UINT cp;
    if (cp) return cp;
    wchar_t v[16] = L"";
    DWORD n = sizeof v - sizeof(wchar_t);
    HKEY k;
    if (!RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Nls\\CodePage", 0, KEY_READ, &k)) {
        RegQueryValueExW(k, L"ACP", NULL, NULL, (BYTE *)v, &n);
        RegCloseKey(k);
    }
    cp = (UINT)_wtoi(v);
    if (!cp || cp == CP_UTF8) {
        DWORD u = 0;
        if (GetLocaleInfoW(GetUserDefaultLCID(), LOCALE_IDEFAULTANSICODEPAGE | LOCALE_RETURN_NUMBER, (wchar_t *)&u,
                           sizeof u / sizeof(wchar_t)) &&
            u)
            cp = u;
    }
    if (!cp || !IsValidCodePage(cp)) cp = 1252;
    return cp;
}

/* 옛 방식으로 읽었다가 다시 써도 같은 바이트인지 (아니면 못 읽는 바이트가 ? 로 바뀌어 저장됨) */
static int ansiExact(const char *b, int n) {
    int m = MultiByteToWideChar(sysCp(), 0, b, n, NULL, 0);
    if (m <= 0) return 0;
    wchar_t *w = malloc(m * sizeof(wchar_t));
    char *c = malloc(n + 1);
    MultiByteToWideChar(sysCp(), 0, b, n, w, m);
    int k = WideCharToMultiByte(sysCp(), 0, w, m, c, n, NULL, NULL), ok = k == n && !memcmp(b, c, n);
    free(w);
    free(c);
    return ok;
}

static int fileEnc(const unsigned char *b, DWORD n) { /* -1 = 글자 파일이 아님 */
    if (n >= 2 && b[0] == 0xFF && b[1] == 0xFE) return EN_16L;
    if (n >= 2 && b[0] == 0xFE && b[1] == 0xFF) return EN_16B;
    DWORD m = n < 1u << 20 ? n : 1u << 20, odd = 0;
    for (DWORD i = 0; i < m; i++) {
        if (!b[i]) return -1;
        if (b[i] < 32 && b[i] != '\n' && b[i] != '\r' && b[i] != '\t' && b[i] != 12 && b[i] != 27) odd++;
    }
    if (odd > m / 20) return -1;
    if (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) return EN_BOM;
    return !n || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)b, (int)n, NULL, 0) > 0 ? EN_U8
           : ansiExact((const char *)b, (int)n)                                                           ? EN_ANSI
                                                                                                          : EN_RAW;
}

static wchar_t *crlfW(wchar_t *t, int m) { /* 줄 끝을 코드 칸의 \r\n 으로 · t 는 여기서 놓음 */
    wchar_t *w = malloc((m * 2 + 1) * sizeof(wchar_t));
    int o = 0;
    for (int i = 0; i < m; i++) {
        if (t[i] == L'\r') continue;
        if (t[i] == L'\n') w[o++] = L'\r';
        w[o++] = t[i];
    }
    w[o] = 0;
    free(t);
    return w;
}

static wchar_t *fileToEdit(const char *b, DWORD n, int enc) {
    if (enc == EN_U8 || enc == EN_BOM) return utf8ToEdit(b, (int)n);
    int m;
    wchar_t *t;
    if (enc == EN_ANSI) {
        m = MultiByteToWideChar(sysCp(), 0, b, (int)n, NULL, 0);
        t = malloc((m + 1) * sizeof(wchar_t));
        MultiByteToWideChar(sysCp(), 0, b, (int)n, t, m);
    } else if (enc == EN_RAW) {
        m = (int)n;
        t = malloc((m + 1) * sizeof(wchar_t));
        for (int i = 0; i < m; i++) t[i] = (unsigned char)b[i];
    } else {
        m = (int)(n / 2) - 1;
        if (m < 0) m = 0;
        t = malloc((m + 1) * sizeof(wchar_t));
        for (int i = 0; i < m; i++) {
            unsigned char x = (unsigned char)b[2 + 2 * i], y = (unsigned char)b[3 + 2 * i];
            t[i] = (wchar_t)(enc == EN_16L ? x | y << 8 : y | x << 8);
        }
    }
    return crlfW(t, m);
}

static int fileCrlf(const char *b, DWORD n, int enc) { /* 첫 줄의 끝이 \r\n 인지 */
    int st = enc == EN_16L || enc == EN_16B ? 2 : 1, lo = enc == EN_16B ? 1 : 0;
    for (DWORD i = lo; i < n; i += st)
        if (b[i] == '\n' && (st == 1 || !b[lo ? i - 1 : i + 1])) return i >= (DWORD)(st + lo) && b[i - st] == '\r';
    return 0;
}

/* 글자 → UTF-8 (줄 끝 \n) */
static char *wideToUtf8(const wchar_t *src, DWORD *n) {
    size_t L = wcslen(src);
    wchar_t *w = malloc((L + 1) * sizeof(wchar_t));
    int o = 0;
    for (size_t i = 0; i < L; i++) {
        if (src[i] == L'\r') {
            w[o++] = L'\n';
            if (src[i + 1] == L'\n') i++;
        } else w[o++] = src[i];
    }
    w[o] = 0;
    int m = WideCharToMultiByte(CP_UTF8, 0, w, o, NULL, 0, NULL, NULL);
    char *b = malloc(m + 1);
    WideCharToMultiByte(CP_UTF8, 0, w, o, b, m, NULL, NULL);
    b[m] = 0;
    free(w);
    *n = (DWORD)m;
    return b;
}

static wchar_t *editText(void) {
    int L = GetWindowTextLengthW(hEdit);
    wchar_t *w = malloc((L + 1) * sizeof(wchar_t));
    GetWindowTextW(hEdit, w, L + 1);
    return w;
}
