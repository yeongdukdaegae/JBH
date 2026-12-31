/* d05_media.c — 그림 · 소리 보기 탭
 * jbdev.c 가 차례대로 포함함 (따로 컴파일하지 않음) */

/* ================= 그림 · 소리 보기 (웹 판 imgview 처럼 · 읽기 전용 탭) =================
 *   그림: WIC 로 읽음 (png · jpg · gif · bmp · webp · ico) → 모눈 바탕 위에 · 크면 줄이고 작으면 그대로 (픽셀 그대로)
 *     · 아래에 크기
 *   소리: MCI (wav · mp3 · m4a · ogg 는 코덱이 있으면) → ▶ / ⏸ · ■ · 진행 막대 (누르면 그 자리로) · Space = 재생 /
 *     일시 정지 */
static HWND hView, hWel;

static int mediaKind(const wchar_t *p) {
    const wchar_t *x = wcsrchr(p, L'.');
    if (!x) return 0;
    static const wchar_t *IMG[] = {L".png", L".jpg", L".jpeg", L".gif", L".bmp", L".webp", L".ico", NULL},
                         *AUD[] = {L".wav", L".mp3", L".ogg", L".m4a", NULL};
    for (int i = 0; IMG[i]; i++)
        if (!_wcsicmp(x, IMG[i])) return 1;
    for (int i = 0; AUD[i]; i++)
        if (!_wcsicmp(x, AUD[i])) return 2;
    return 0;
}

static struct {
    wchar_t path[MAX_PATH], tmp[MAX_PATH], err[160];
    int kind, ok, w, h, open, len, playing;
    unsigned char *px;
    unsigned long long bytes;
    RECT bPlay, bStop, bBar;
} MV;

static void mediaClose(void) {
    if (MV.open) {
        mciSendStringW(L"close jbaud", NULL, 0, NULL);
        MV.open = 0;
    }
    if (MV.tmp[0]) DeleteFileW(MV.tmp);
    if (hView) KillTimer(hView, 1);
    free(MV.px);
    ZeroMemory(&MV, sizeof MV);
}

static int imgLoad(const wchar_t *p) {
    static const GUID CLSID_WIC = {0xcacaf262, 0x9370, 0x4615, {0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a}};
    static const GUID IID_WICF = {0xec5ec8a9, 0xc395, 0x4314, {0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70}};
    static const GUID FMT_PBGRA = {0x6fddc324, 0x4e03, 0x4bfe, {0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x10}};
    IWICImagingFactory *f = NULL;
    IWICBitmapDecoder *dec = NULL;
    IWICBitmapFrameDecode *fr = NULL;
    IWICFormatConverter *cv = NULL;
    int ok = 0;
    if (FAILED(CoCreateInstance(&CLSID_WIC, NULL, CLSCTX_INPROC_SERVER, &IID_WICF, (void **)&f)) || !f) return 0;
    if (SUCCEEDED(
            f->lpVtbl->CreateDecoderFromFilename(f, p, NULL, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
        dec && SUCCEEDED(dec->lpVtbl->GetFrame(dec, 0, &fr)) && fr &&
        SUCCEEDED(f->lpVtbl->CreateFormatConverter(f, &cv)) && cv &&
        SUCCEEDED(cv->lpVtbl->Initialize(cv, (IWICBitmapSource *)fr, &FMT_PBGRA, WICBitmapDitherTypeNone, NULL, 0.0,
                                         WICBitmapPaletteTypeCustom))) {
        UINT w = 0, h = 0;
        cv->lpVtbl->GetSize(cv, &w, &h);
        if (w && h && (unsigned long long)w * h <= 64ull * 1024 * 1024) {
            MV.px = malloc((size_t)w * h * 4);
            if (MV.px && SUCCEEDED(cv->lpVtbl->CopyPixels(cv, NULL, w * 4, w * h * 4, MV.px))) {
                MV.w = (int)w;
                MV.h = (int)h;
                ok = 1;
            } else {
                free(MV.px);
                MV.px = NULL;
            }
        }
    }
    if (cv) cv->lpVtbl->Release(cv);
    if (fr) fr->lpVtbl->Release(fr);
    if (dec) dec->lpVtbl->Release(dec);
    f->lpVtbl->Release(f);
    return ok;
}

/* 비트레이트가 바뀌는 mp3 (VBR): MCI 는 길이를 첫 부분의 비트레이트로 어림잡아 길이와 옮길 자리가 틀림 → 임시 wav 로
 * 풀어 그것을 재생 (30 분까지) */
#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "../../runtime/vendor/dr_mp3.h"

static int mp3Vbr(const unsigned char *d, size_t n) {
    static const short BR[2][16] = {{0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0},
                                    {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0}};
    static const int SR[4] = {44100, 48000, 32000, 0};
    size_t i = 0;
    int first = 0;
    if (n > 10 && !memcmp(d, "ID3", 3))
        i = 10 + ((size_t)(d[6] & 127) << 21 | (size_t)(d[7] & 127) << 14 | (size_t)(d[8] & 127) << 7 |
                  (size_t)(d[9] & 127));
    while (i + 4 <= n && !(d[i] == 0xFF && (d[i + 1] & 0xE6) == 0xE2)) i++; /* 레이어 3 의 첫 프레임 */
    for (int k = 0; i + 4 <= n && d[i] == 0xFF && (d[i + 1] & 0xE6) == 0xE2; k++) {
        int v = (d[i + 1] >> 3) & 3, br = BR[v != 3][d[i + 2] >> 4],
            sr = SR[(d[i + 2] >> 2) & 3] / (v == 3   ? 1
                                            : v == 2 ? 2
                                                     : 4);
        if (!br || !sr || v == 1) return 0;
        /* 첫 프레임은 정보 프레임 (Xing · Info) 일 수 있어 뺌 */
        if (k) {
            if (!first) first = br;
            else if (br != first) return 1;
        }
        i += (size_t)((v == 3 ? 144 : 72) * br * 1000 / sr + ((d[i + 2] >> 1) & 1));
    }
    return 0;
}

static int mp3ToWav(const wchar_t *p, wchar_t *out) { /* VBR mp3 면 임시 wav 를 만들고 1 */
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                           0, NULL),
           w;
    if (f == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER sz;
    DWORD n = 0, wn;
    unsigned char *d = NULL;
    int ok = 0;
    drmp3 *m = NULL;
    short *b = NULL;
    if (GetFileSizeEx(f, &sz) && sz.QuadPart > 0 && sz.QuadPart < 100 << 20 && (d = malloc((size_t)sz.QuadPart)) &&
        !ReadFile(f, d, (DWORD)sz.QuadPart, &n, NULL))
        n = 0;
    CloseHandle(f);
    if (n && mp3Vbr(d, n) && (m = malloc(sizeof *m)) && (b = malloc(8192 * 4)) && drmp3_init_memory(m, d, n, NULL)) {
        wchar_t t[MAX_PATH];
        DWORD tl = GetTempPathW(MAX_PATH - 40, t);
        if (!tl || tl >= MAX_PATH - 40) t[0] = 0;
        _snwprintf(out, MAX_PATH, L"%lsjbdev-snd-%lu.wav", t, GetCurrentProcessId());
        out[MAX_PATH - 1] = 0;
        w = CreateFileW(out, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, NULL);
        if (w != INVALID_HANDLE_VALUE) {
            unsigned h[11] = {0x46464952,
                              0,
                              0x45564157,
                              0x20746d66,
                              16,
                              1 | m->channels << 16,
                              m->sampleRate,
                              m->sampleRate * m->channels * 2,
                              m->channels * 2 | 16u << 16,
                              0x61746164,
                              0};
            unsigned long long tot = 0, k;
            DWORD fb = m->channels * 2;
            ok = WriteFile(w, h, 44, &wn, NULL);
            while (ok && (k = drmp3_read_pcm_frames_s16(m, 8192, b)) > 0) {
                tot += k;
                if (tot > 1800ull * m->sampleRate) ok = 0;
                else ok = WriteFile(w, b, (DWORD)k * fb, &wn, NULL) && wn == (DWORD)k * fb;
            }
            h[10] = (unsigned)(tot * fb);
            h[1] = h[10] + 36;
            if (ok) ok = tot > 0 && SetFilePointer(w, 0, NULL, FILE_BEGIN) == 0 && WriteFile(w, h, 44, &wn, NULL);
            CloseHandle(w);
            if (!ok) DeleteFileW(out);
        }
        drmp3_uninit(m);
    }
    free(m);
    free(b);
    free(d);
    return ok;
}

static int mciInt(const wchar_t *what) {
    wchar_t c[64], r[64] = L"";
    _snwprintf(c, 64, L"status jbaud %ls", what);
    c[63] = 0;
    mciSendStringW(c, r, 64, NULL);
    return _wtoi(r);
}

static void mediaOpen(const wchar_t *p, int kind) {
    mediaClose();
    wcsncpy(MV.path, p, MAX_PATH - 1);
    MV.kind = kind;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(p, GetFileExInfoStandard, &fa))
        MV.bytes = ((unsigned long long)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    if (kind == 1) MV.ok = imgLoad(p);
    else {
        wchar_t c[MAX_PATH + 64];
        static const wchar_t *TYPES[] = {L" type mpegvideo", L" type waveaudio", L"", NULL};
        MCIERROR e = 1, e0 = 0;
        if (!_wcsicmp(wcsrchr(p, L'.'), L".mp3")) {
            if (mp3ToWav(p, MV.tmp)) {
                _snwprintf(c, MAX_PATH + 64, L"open \"%ls\" type waveaudio alias jbaud", MV.tmp);
                c[MAX_PATH + 63] = 0;
                e = mciSendStringW(c, NULL, 0, NULL);
                if (e) DeleteFileW(MV.tmp);
            }
            if (e) MV.tmp[0] = 0;
        }
        for (int t = 0; TYPES[t] && e; t++) {
            if (t == 1 && _wcsicmp(wcsrchr(p, L'.'), L".wav")) continue;
            _snwprintf(c, MAX_PATH + 64, L"open \"%ls\"%ls alias jbaud", p, TYPES[t]);
            c[MAX_PATH + 63] = 0;
            e = mciSendStringW(c, NULL, 0, NULL);
            if (e && !e0) e0 = e;
        }
        if (e) {
            mciGetErrorStringW(e0, MV.err, 160);
            MV.ok = 0;
            goto done;
        }
        MV.open = 1;
        mciSendStringW(L"set jbaud time format milliseconds", NULL, 0, NULL);
        MV.len = mciInt(L"length");
        MV.ok = 1;
    }
done:
    if (hView) InvalidateRect(hView, NULL, FALSE);
}

static void audPlay(void) {
    if (!MV.open) return;
    if (MV.playing) {
        mciSendStringW(L"pause jbaud", NULL, 0, NULL);
        MV.playing = 0;
        KillTimer(hView, 1);
    } else {
        if (MV.len && mciInt(L"position") >= MV.len - 30) mciSendStringW(L"seek jbaud to start", NULL, 0, NULL);
        mciSendStringW(L"play jbaud", NULL, 0, NULL);
        MV.playing = 1;
        SetTimer(hView, 1, 100, NULL);
    }
    InvalidateRect(hView, NULL, FALSE);
}

static void audStop(void) {
    if (!MV.open) return;
    mciSendStringW(L"stop jbaud", NULL, 0, NULL);
    mciSendStringW(L"seek jbaud to start", NULL, 0, NULL);
    MV.playing = 0;
    KillTimer(hView, 1);
    InvalidateRect(hView, NULL, FALSE);
}

static void audSeek(int ms) {
    if (!MV.open || !MV.len) return;
    if (ms < 0) ms = 0;
    if (ms > MV.len) ms = MV.len;
    wchar_t c[64];
    _snwprintf(c, 64, L"seek jbaud to %d", ms);
    c[63] = 0;
    mciSendStringW(c, NULL, 0, NULL);
    if (MV.playing) mciSendStringW(L"play jbaud", NULL, 0, NULL);
    InvalidateRect(hView, NULL, FALSE);
}

static void fmtTime(wchar_t *o, int ms) {
    int s = ms / 1000;
    _snwprintf(o, 16, L"%d:%02d", s / 60, s % 60);
    o[15] = 0;
}

static void fmtBytes(wchar_t *o, unsigned long long b) {
    if (b < 1024) _snwprintf(o, 32, L"%llu B", b);
    else if (b < 1048576) _snwprintf(o, 32, L"%.1f KB", b / 1024.0);
    else _snwprintf(o, 32, L"%.1f MB", b / 1048576.0);
    o[31] = 0;
}

static void viewPaint(HDC dc, int W, int H) {
    fillRect(dc, 0, 0, W, H, TH.bg);
    wchar_t sz[32], cap[MAX_PATH + 96];
    fmtBytes(sz, MV.bytes);
    if (MV.kind == 1) {
        if (!MV.ok) {
            textAt(dc, hFontUI, TH.dim, 0, 0, W, H, T(S_NOIMG), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            return;
        }
        int capH = SC(30), aw = W - SC(32), ah = H - SC(32) - capH;
        if (aw < 8 || ah < 8) return;
        double k = 1.0;
        if (MV.w > aw) k = (double)aw / MV.w;
        if (MV.h * k > ah) k = (double)ah / MV.h;
        int dw = (int)(MV.w * k + 0.5), dh = (int)(MV.h * k + 0.5);
        if (dw < 1) dw = 1;
        if (dh < 1) dh = 1;
        int x0 = (W - dw) / 2, y0 = SC(16) + (ah - dh) / 2;
        BITMAPINFO bi;
        ZeroMemory(&bi, sizeof bi);
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = dw;
        bi.bmiHeader.biHeight = -dh;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        unsigned char *out = NULL;
        HBITMAP db = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&out, NULL, 0);
        if (db && out) {
            int cell = SC(8);
            COLORREF c1 = TH.bg, c2 = mix(TH.bg, TH.text, 20);
            for (int y = 0; y < dh; y++) {
                int sy = (int)((long long)y * MV.h / dh);
                const unsigned char *srow = MV.px + (size_t)sy * MV.w * 4;
                unsigned char *d = out + (size_t)y * dw * 4;
                for (int x = 0; x < dw; x++) {
                    const unsigned char *sp = srow + (size_t)((long long)x * MV.w / dw) * 4;
                    COLORREF bg = ((x / cell + y / cell) & 1) ? c2 : c1;
                    int ia = 255 - sp[3];
                    d[0] = (unsigned char)(sp[0] + GetBValue(bg) * ia / 255);
                    d[1] = (unsigned char)(sp[1] + GetGValue(bg) * ia / 255);
                    d[2] = (unsigned char)(sp[2] + GetRValue(bg) * ia / 255);
                    d[3] = 255;
                    d += 4;
                }
            }
            HDC md = CreateCompatibleDC(dc);
            HGDIOBJ ob = SelectObject(md, db);
            BitBlt(dc, x0, y0, dw, dh, md, 0, 0, SRCCOPY);
            SelectObject(md, ob);
            DeleteDC(md);
        }
        if (db) DeleteObject(db);
        _snwprintf(cap, MAX_PATH + 96, L"%ls  ·  %d × %d  ·  %ls%ls", baseName(MV.path), MV.w, MV.h, sz,
                   k < 1.0 ? L"  ·  ↓" : L"");
        cap[MAX_PATH + 95] = 0;
        textAt(dc, hFontCode, TH.dim, 0, H - SC(16) - capH, W, capH, cap,
               DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        return;
    }
    /* 소리 */
    int cy = H / 2, bw = W - SC(80);
    if (bw > SC(520)) bw = SC(520);
    int bx = (W - bw) / 2;
    _snwprintf(cap, MAX_PATH + 96, L"%ls  ·  %ls", baseName(MV.path), sz);
    cap[MAX_PATH + 95] = 0;
    textAt(dc, hFontBold, TH.text, 0, cy - SC(86), W, SC(24), cap,
           DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (!MV.ok) {
        textAt(dc, hFontUI, TH.dim, 0, cy - SC(40), W, SC(24), T(S_NOAUDIO), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        /* MCI 가 알려 준 까닭 (소리 장치 없음 등) */
        if (MV.err[0])
            textAt(dc, hFontSmall, TH.dim, SC(20), cy - SC(12), W - SC(40), SC(40), MV.err,
                   DT_CENTER | DT_TOP | DT_WORDBREAK);
        ZeroMemory(&MV.bPlay, sizeof(RECT) * 3);
        return;
    }
    int pos = MV.open ? mciInt(L"position") : 0;
    if (MV.len && pos > MV.len) pos = MV.len;
    SetRect(&MV.bBar, bx, cy - SC(12), bx + bw, cy + SC(12));
    roundRect(dc, bx, cy - SC(3), bw, SC(6), SC(3), TH.panel2, TH.panel2);
    int fw = MV.len ? (int)((long long)bw * pos / MV.len) : 0;
    if (fw > 0) roundRect(dc, bx, cy - SC(3), fw, SC(6), SC(3), TH.accent, TH.accent);
    roundRect(dc, bx + fw - SC(6), cy - SC(6), SC(12), SC(12), SC(6), TH.text, TH.text);
    wchar_t t1[16], t2[16], tt[40];
    fmtTime(t1, pos);
    fmtTime(t2, MV.len);
    _snwprintf(tt, 40, L"%ls / %ls", t1, t2);
    tt[39] = 0;
    textAt(dc, hFontCode, TH.dim, 0, cy + SC(12), W, SC(24), tt, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    int s = SC(40), gy = cy + SC(46);
    SetRect(&MV.bPlay, W / 2 - s - SC(6), gy, W / 2 - SC(6), gy + s);
    SetRect(&MV.bStop, W / 2 + SC(6), gy, W / 2 + SC(6) + s, gy + s);
    roundRect(dc, MV.bPlay.left, gy, s, s, SC(6), TH.panel2, TH.panel2);
    roundRect(dc, MV.bStop.left, gy, s, s, SC(6), TH.panel2, TH.panel2);
    HBRUSH br = CreateSolidBrush(TH.text);
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    int px = MV.bPlay.left, m = SC(13);
    if (MV.playing) {
        Rectangle(dc, px + m, gy + m, px + m + SC(5), gy + s - m + 1);
        Rectangle(dc, px + s - m - SC(5), gy + m, px + s - m, gy + s - m + 1);
    } else {
        POINT tri[3] = {
            {px + m + SC(2), gy + m - SC(1)}, {px + s - m + SC(2), gy + s / 2}, {px + m + SC(2), gy + s - m + SC(1)}};
        Polygon(dc, tri, 3);
    }
    Rectangle(dc, MV.bStop.left + m, gy + m, MV.bStop.left + s - m + 1, gy + s - m + 1);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(br);
}

static LRESULT CALLBACK ViewProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC wdc = BeginPaint(h, &ps);
            RECT r;
            GetClientRect(h, &r);
            HDC dc = CreateCompatibleDC(wdc);
            HBITMAP bm = CreateCompatibleBitmap(wdc, r.right, r.bottom);
            HGDIOBJ ob = SelectObject(dc, bm);
            viewPaint(dc, r.right, r.bottom);
            BitBlt(wdc, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
            SelectObject(dc, ob);
            DeleteObject(bm);
            DeleteDC(dc);
            EndPaint(h, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_SIZE: InvalidateRect(h, NULL, FALSE); return 0;
        case WM_TIMER:
            if (wp == 1) {
                wchar_t md[32] = L"";
                mciSendStringW(L"status jbaud mode", md, 32, NULL);
                if (wcscmp(md, L"playing")) {
                    MV.playing = 0;
                    KillTimer(h, 1);
                }
                InvalidateRect(h, NULL, FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            SetFocus(h);
            if (MV.kind != 2) return 0;
            if (PtInRect(&MV.bPlay, pt)) audPlay();
            else if (PtInRect(&MV.bStop, pt)) audStop();
            else if (PtInRect(&MV.bBar, pt) && MV.bBar.right > MV.bBar.left)
                audSeek((int)((long long)(pt.x - MV.bBar.left) * MV.len / (MV.bBar.right - MV.bBar.left)));
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_SPACE && MV.kind == 2) {
                audPlay();
                return 0;
            }
            break;
        case WM_SETCURSOR: {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            if (MV.kind == 2 && (PtInRect(&MV.bPlay, pt) || PtInRect(&MV.bStop, pt) || PtInRect(&MV.bBar, pt))) {
                SetCursor(LoadCursor(NULL, IDC_HAND));
                return TRUE;
            }
            break;
        }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* 지금 탭이 그림 · 소리면 보기 · 아니면 코드 칸 */
static int plViewFor(int d);
static int sideMaxOn(void);

static void viewSync(void) {
    /* pv = 이 탭을 맡은 플러그인 화면 (API 2 view · -1 = 없음) */
    int media = CURD >= 0 && ISMEDIA(DOCS[CURD]), pv = plViewFor(CURD);
    if (hWel && IsWindowVisible(hWel)) return;
    /* 사이드바 전체화면 */
    if (sideMaxOn()) {
        if (hView) ShowWindow(hView, SW_HIDE);
        if (hEdit) ShowWindow(hEdit, SW_HIDE);
        if (hGut) ShowWindow(hGut, SW_HIDE);
        for (int k = 0; k < NPLV; k++) ShowWindow(PLV[k].h, SW_HIDE);
        return;
    }
    if (hView) ShowWindow(hView, media ? SW_SHOW : SW_HIDE);
    if (hEdit) ShowWindow(hEdit, media || pv >= 0 ? SW_HIDE : SW_SHOW);
    if (hGut) ShowWindow(hGut, media || pv >= 0 || HIDEP[JDH_PANE_GUTTER] ? SW_HIDE : SW_SHOW);
    for (int k = 0; k < NPLV; k++) ShowWindow(PLV[k].h, k == pv ? SW_SHOW : SW_HIDE);
}
