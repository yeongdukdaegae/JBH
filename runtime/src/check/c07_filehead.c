/* check/c07_filehead.c — 파일의 겉 (확장자) 과 속 (앞머리 바이트) 이 맞는지 (builtins.c 에 포함됨)
 *   그림 · 소리 · 동영상 · 글꼴 · 모델이라고 이름 붙인 파일의 속이 실행 파일 · 스크립트 · 웹페이지 · 압축 파일이거나
 *     다른 갈래면 열지 않음
 *   같은 갈래 안에서 다른 것 (속이 jpg 인 .png · 속이 wav 인 .mp3) 은 해가 없으므로 그대로 엶 · 속을 알아보지 못하면
 *     여기서는 넘기고 읽는 쪽이 정함 */
enum { FH_IMG = 1, FH_AUD = 2, FH_VID = 4, FH_FONT = 8, FH_MODEL = 16, FH_PDF = 32, FH_BAD = 64 };

static int fhTag(const unsigned char *b, size_t n, size_t at, const char *t, size_t k) {
    return n >= at + k && !memcmp(b + at, t, k);
}

static unsigned fhLe32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }

static int fhWord(const unsigned char *b, size_t n, const char *w) {
    size_t k = strlen(w);
    if (n < k) return 0;
    for (size_t i = 0; i < k; i++)
        if (tolower(b[i]) != w[i]) return 0;
    return 1;
}

/* 앞머리로 알아낸 갈래 (0 = 모름) + 이름 — b 는 파일의 앞부분만 있어도 됨 (4 KB 면 충분) */
int jb_head_kind(const unsigned char *b, size_t n, const char **name) {
#define FH(k, s) \
    do { \
        *name = s; \
        return k; \
    } while (0)
    *name = "";
    if (!b || n < 2) return 0;
    if (fhTag(b, n, 0, "\x89PNG\r\n\x1a\n", 8)) FH(FH_IMG, "png 그림");
    if (fhTag(b, n, 0, "\xFF\xD8\xFF", 3)) FH(FH_IMG, "jpg 그림");
    if (fhTag(b, n, 0, "GIF87a", 6) || fhTag(b, n, 0, "GIF89a", 6)) FH(FH_IMG, "gif 그림");
    if (fhTag(b, n, 0, "RIFF", 4) && n >= 12) {
        if (!memcmp(b + 8, "WEBP", 4)) FH(FH_IMG, "webp 그림");
        if (!memcmp(b + 8, "WAVE", 4)) FH(FH_AUD, "wav 소리");
        if (!memcmp(b + 8, "AVI ", 4)) FH(FH_VID, "avi 동영상");
        return 0;
    }
    if (fhTag(b, n, 0, "BM", 2) && n >= 18 && !fhLe32(b + 6) && fhLe32(b + 14) >= 12 && fhLe32(b + 14) <= 124)
        FH(FH_IMG, "bmp 그림");
    if (fhTag(b, n, 0, "OggS", 4)) FH(FH_AUD | FH_VID, "ogg 소리");
    if (fhTag(b, n, 0, "fLaC", 4)) FH(FH_AUD, "flac 소리");
    if (fhTag(b, n, 0, "ID3", 3) && n > 3 && b[3] < 10) FH(FH_AUD, "mp3 소리");
    if (fhTag(b, n, 4, "ftyp", 4)) {
        if (fhTag(b, n, 8, "avif", 4) || fhTag(b, n, 8, "heic", 4) || fhTag(b, n, 8, "mif1", 4))
            FH(FH_IMG, "avif · heic 그림");
        FH(FH_AUD | FH_VID, "mp4 동영상 · 소리");
    }
    if (fhTag(b, n, 0, "\x1A\x45\xDF\xA3", 4)) FH(FH_AUD | FH_VID, "webm · mkv 동영상");
    if (fhTag(b, n, 0, "OTTO", 4) || fhTag(b, n, 0, "ttcf", 4) || fhTag(b, n, 0, "wOFF", 4) ||
        fhTag(b, n, 0, "wOF2", 4) || (fhTag(b, n, 0, "\0\1\0\0", 4) && n >= 12 && !b[4] && b[5] > 3 && b[5] < 64))
        FH(FH_FONT, "글꼴");
    if (fhTag(b, n, 0, "glTF", 4)) FH(FH_MODEL, "glb 모델");
    if (fhTag(b, n, 0, "%PDF-", 5)) FH(FH_PDF, "pdf 문서");
    if (fhTag(b, n, 0, "MZ", 2) && n >= 64) {
        unsigned pe = fhLe32(b + 60);
        if (pe >= 64 && pe < 0x10000 && ((size_t)pe + 4 > n || !memcmp(b + pe, "PE\0\0", 4)))
            FH(FH_BAD, "Windows 실행 파일");
    }
    if (fhTag(b, n, 0,
              "\x7F"
              "ELF",
              4))
        FH(FH_BAD, "리눅스 실행 파일");
    if (fhTag(b, n, 0, "\xCF\xFA\xED\xFE", 4) || fhTag(b, n, 0, "\xCE\xFA\xED\xFE", 4) ||
        fhTag(b, n, 0, "\xCA\xFE\xBA\xBE", 4))
        FH(FH_BAD, "실행 파일");
    if (fhTag(b, n, 0, "dex\n", 4)) FH(FH_BAD, "안드로이드 실행 코드");
    if (fhTag(b, n, 0, "L\0\0\0\1\x14\2\0", 8)) FH(FH_BAD, "Windows 바로 가기");
    if (fhTag(b, n, 0, "PK\3\4", 4) || fhTag(b, n, 0, "PK\5\6", 4)) FH(FH_BAD, "zip 압축 파일");
    if (fhTag(b, n, 0, "Rar!\x1A\7", 6) || fhTag(b, n, 0, "7z\xBC\xAF\x27\x1C", 6) || fhTag(b, n, 0, "\x1F\x8B\x08", 3))
        FH(FH_BAD, "압축 파일");
    if (fhTag(b, n, 0, "\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1", 8)) FH(FH_BAD, "Office 문서 · 설치 파일");
    {
        size_t i = fhTag(b, n, 0, "\xEF\xBB\xBF", 3) ? 3 : 0; /* 글자로 된 것: 앞의 빈칸은 건너뜀 */
        if (fhTag(b, n, i, "#!/", 3) || fhTag(b, n, i, "#! /", 4)) FH(FH_BAD, "실행 스크립트");
        while (i < n && (b[i] == ' ' || b[i] == '\t' || b[i] == '\r' || b[i] == '\n')) i++;
        if (i < n && b[i] == '<') {
            static const char *const W[] = {"<!doctype html", "<html", "<head",   "<body", "<script", "<svg",
                                            "<?php",          "<?xml", "<iframe", "<!--",  NULL};
            for (int k = 0; W[k]; k++)
                if (fhWord(b + i, n - i, W[k]))
                    FH(FH_BAD, k == 6 ? "PHP 코드" : k == 5 || k == 7 ? "svg · xml 글" : "웹페이지 (HTML)");
        }
    }
    return 0;
#undef FH
}

/* 겉이 약속하는 갈래 (0 = 따지지 않는 종류) */
static int fhWant(const char *path) {
    static const char *const IM[] = {"hdr", "tga", "avif", NULL}, *const AU[] = {"flac", "aac", "opus", NULL},
                             *const FO[] = {"ttc", "woff", "woff2", NULL}, *const PD[] = {"pdf", NULL};
    return jb_is_img(path) || extIn(path, IM)   ? FH_IMG
           : jb_is_aud(path) || extIn(path, AU) ? FH_AUD
           : jb_is_vid(path)                    ? FH_VID
           : jb_is_ttf(path) || extIn(path, FO) ? FH_FONT
           : jb_is_obj(path) || jb_is_tl(path)  ? FH_MODEL
           : extIn(path, PD)                    ? FH_PDF
                                                : 0;
}

/* 겉과 속이 다르면 그 까닭 (malloc) · 맞거나 알 수 없으면 NULL — all = 파일 전체 크기 */
char *jb_head_lie(const char *path, const unsigned char *b, size_t n, size_t all) {
    int want = path ? fhWant(path) : 0;
    if (!want || !b) return NULL;
    /* 이진 STL 의 머리 80 바이트에는 아무 글이나 들어감 */
    static const char *const STL[] = {"stl", NULL};
    if (extIn(path, STL) && n >= 84 && (unsigned long long)fhLe32(b + 80) * 50 + 84 == all) return NULL;
    const char *is;
    int k = jb_head_kind(b, n, &is);
    if (!k || (k & want)) return NULL;
    const char *say = want == FH_IMG    ? "그림"
                      : want == FH_AUD  ? "소리"
                      : want == FH_VID  ? "동영상"
                      : want == FH_FONT ? "글꼴"
                      : want == FH_PDF  ? "문서"
                      : jb_is_tl(path)  ? "타일맵"
                                        : "3D 모델";
    const char *dot = strrchr(path, '.');
    return jb_fmt("'%s' 은(는) 이름은 %s (%s) 인데 속은 %s 입니다 — 겉과 속이 다른 파일은 열지 않습니다", path, say,
                  dot ? dot : "", is);
}
