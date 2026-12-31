/* v1_avi.c — 재생 상태 · AVI
 * video.c 가 차례대로 포함함 (따로 컴파일하지 않음) */
#define COBJMACROS
#include "../jb.h"
#include "../rt.h"
#include <SDL.h>
#include <math.h>
#include "stb_image.h"
#include "dr_mp3.h"
#ifdef JB_WASM /* 스레드가 없음 */
#define SDL_CondBroadcast(c) ((void)(c))
#define SDL_Delay(n) ((void)0)
#endif
const unsigned char *proj_bytes(const char *path, size_t *len);
#define VR 48000
#define VQ 4

enum { VK_AVI = 1, VK_SYS, VK_WEB };

typedef struct {
    unsigned char *px;
    double t;
    int gen;
} VF;

struct Vid {
    int kind, w, h, web, loop, play, shown, done, wait, isNew, noLen, hasA;
    double len, fps, st, en, base, t0;
    float vol;
    char *disk;
    const unsigned char *b;
    unsigned *fo, *fs;
    long nf, fi, curF; /* AVI: 장면마다 자리 · 크기 */
    VF q[VQ];
    int qn;
    unsigned char *fr[VQ + 2];
    int nfr;
    unsigned char *cur;
    int decGen, want, eof, quit, opened;
    double wantPos;
    char err[200];
    SDL_mutex *m;
    SDL_cond *c;
    SDL_Thread *tv, *ta;
    short **blk;
    long nblk, aN, aIn;
    int aEnd;
    short aL[2];
    double aPos; /* aN = 풀어 둔 소리 (48 kHz 프레임 · st 부터) */
    long pidV, pidA;
    int fdV, fdA;
    void *mf;
    struct Vid *next;
};

static Vid *VL;
static SDL_mutex *VM; /* 섞을 것 목록 */
#define LK(v) SDL_LockMutex((v)->m)
#define UL(v) SDL_UnlockMutex((v)->m)

static int running(Vid *v) { return v->play && v->shown && !v->done && !v->wait; }

static double vclk(Vid *v) { return running(v) ? v->base + (perf_now() - v->t0) : v->base; }

static void hold(Vid *v) {
    v->base = vclk(v);
    v->t0 = perf_now();
} /* 상태를 바꾸기 앞에 — 지금 자리에서 이어지게 */

/* ---------- 소리 ---------- */
static void aput(Vid *v, const short *s, long n, int rate,
                 int ch) { /* 이어지는 소리 n 프레임 → 48 kHz 스테레오 (선형) */
    if (n <= 0 || ch < 1 || rate < 1) return;
    long max = v->nblk * VR;
    double r = (double)rate / VR;
    for (;;) {
        long k = v->aN;
        if (k >= max) break;
        double p = k * r - v->aIn;
        long i = (long)floor(p);
        double f = p - i;
        if (i + 1 >= n) break;
        short *B = v->blk[k / VR];
        if (!B) B = v->blk[k / VR] = jb_calloc(sizeof(short) * 2 * VR);
        for (int c = 0; c < 2; c++) {
            int cc = ch > 1 ? c : 0;
            double a = i < 0 ? v->aL[c] : s[i * ch + cc], b = s[(i + 1) * ch + cc];
            B[(k % VR) * 2 + c] = (short)lrint(a + (b - a) * f);
        }
        __atomic_store_n(&v->aN, k + 1, __ATOMIC_RELEASE);
    }
    v->aL[0] = s[(n - 1) * ch];
    v->aL[1] = s[(n - 1) * ch + (ch > 1)];
    v->aIn += n;
}

static void aRoom(Vid *v) {
    v->nblk = (long)ceil((v->en - v->st) / 1000) + 1;
    v->blk = jb_calloc(sizeof(short *) * (size_t)v->nblk);
}

void vid_mix(float *out, int n) { /* 소리 스레드 */
    if (!VM) return;
    SDL_LockMutex(VM);
    for (Vid *v = VL; v; v = v->next) {
        if (!v->blk) continue;
        LK(v);
        int on = running(v), loop = v->loop;
        double pos = vclk(v), vol = v->vol;
        UL(v);
        if (!on) continue;
        double want = (pos - v->st) * VR / 1000, D = (v->en - v->st) * VR / 1000, d = v->aPos - want;
        if (loop && D > 0) {
            if (d > D / 2) d -= D;
            else if (d < -D / 2) d += D;
        }
        if (fabs(d) > VR * 0.08) v->aPos = want < 0 ? 0 : want;
        for (int i = 0; i < n; i++) {
            if (v->aPos >= D) {
                if (!loop || D < 1) break;
                v->aPos -= D;
            }
            long k = (long)v->aPos;
            v->aPos += 1;
            /* 녹화: 풀릴 때까지 */
            if (RT_REC)
                for (int w = 0; w < 10000 && k >= __atomic_load_n(&v->aN, __ATOMIC_ACQUIRE) && !v->aEnd; w++)
                    SDL_Delay(1);
            if (k >= __atomic_load_n(&v->aN, __ATOMIC_ACQUIRE)) continue;
            const short *B = v->blk[k / VR];
            if (!B) continue;
            out[i * 2] += (float)(B[(k % VR) * 2] / 32768.0 * vol);
            out[i * 2 + 1] += (float)(B[(k % VR) * 2 + 1] / 32768.0 * vol);
        }
    }
    SDL_UnlockMutex(VM);
}

/* ---------- AVI (MJPEG) ---------- */
static unsigned r32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }

static unsigned r16(const unsigned char *p) { return p[0] | p[1] << 8; }

typedef struct {
    int vs, as, ns, mjpg, tag, ch, bits;
    unsigned rate;
    double fps;
    long cap;
    unsigned *ao, *as_;
    long na, capA;
} AviP;

static void aviWalk(Vid *v, AviP *A, size_t i, size_t end, int dep) {
    const unsigned char *b = v->b;
    int cur = -1, isV = 0, isA = 0;
    while (i + 8 <= end) {
        unsigned sz = r32(b + i + 4);
        size_t d = i + 8, e = d + sz;
        if (e > end || !sz) e = sz ? end : d;
        if (!memcmp(b + i, "RIFF", 4) || !memcmp(b + i, "LIST", 4)) {
            if (d + 4 <= end && dep < 6) {
                if (!memcmp(b + d, "movi", 4) && !sz) e = end;
                aviWalk(v, A, d + 4, e, dep + 1);
            }
        } else if (!memcmp(b + i, "strh", 4) && e - d >= 28) {
            cur = A->ns++;
            isV = !memcmp(b + d, "vids", 4) && A->vs < 0;
            isA = !memcmp(b + d, "auds", 4) && A->as < 0;
            if (isV) {
                A->vs = cur;
                unsigned sc = r32(b + d + 20), ra = r32(b + d + 24);
                A->fps = sc ? (double)ra / sc : 0;
            }
            if (isA) A->as = cur;
        } else if (!memcmp(b + i, "strf", 4)) {
            if (isV && e - d >= 20) A->mjpg = !memcmp(b + d + 16, "MJPG", 4) || !memcmp(b + d + 16, "mjpg", 4);
            if (isA && e - d >= 16) {
                A->tag = (int)r16(b + d);
                A->ch = (int)r16(b + d + 2);
                A->rate = r32(b + d + 4);
                A->bits = (int)r16(b + d + 14);
            }
            isV = isA = 0;
        } else if (dep >= 2 && b[i] >= '0' && b[i] <= '9' && b[i + 1] >= '0' && b[i + 1] <= '9') {
            int st = (b[i] - '0') * 10 + b[i + 1] - '0';
            if (st == A->vs && b[i + 2] == 'd') {
                if (v->nf == A->cap) {
                    A->cap = A->cap ? A->cap * 2 : 1024;
                    v->fo = jb_realloc(v->fo, 4 * (size_t)A->cap);
                    v->fs = jb_realloc(v->fs, 4 * (size_t)A->cap);
                }
                /* 빈 칸 = 앞 장면 그대로 */
                if (e == d && v->nf) {
                    v->fo[v->nf] = v->fo[v->nf - 1];
                    v->fs[v->nf] = v->fs[v->nf - 1];
                } else {
                    v->fo[v->nf] = (unsigned)d;
                    v->fs[v->nf] = (unsigned)(e - d);
                }
                v->nf++;
            } else if (st == A->as && b[i + 2] == 'w') {
                if (A->na == A->capA) {
                    A->capA = A->capA ? A->capA * 2 : 1024;
                    A->ao = jb_realloc(A->ao, 4 * (size_t)A->capA);
                    A->as_ = jb_realloc(A->as_, 4 * (size_t)A->capA);
                }
                A->ao[A->na] = (unsigned)d;
                A->as_[A->na++] = (unsigned)(e - d);
            }
        }
        i = e + (sz & 1);
    }
}

static void aviSound(Vid *v, AviP *A) {
    size_t tot = 0;
    for (long i = 0; i < A->na; i++) tot += A->as_[i];
    if (!tot || (A->tag != 1 && A->tag != 0x55 && A->tag != 0xFFFE) || A->ch < 1 || A->ch > 8) return;
    unsigned char *all = jb_alloc(tot);
    size_t o = 0;
    for (long i = 0; i < A->na; i++) {
        memcpy(all + o, v->b + A->ao[i], A->as_[i]);
        o += A->as_[i];
    }
    short *s = NULL;
    long n = 0;
    int ch = A->ch, rate = (int)A->rate;
    int own = 0;
    if (A->tag == 0x55) {
        drmp3_config cf;
        drmp3_uint64 fr = 0;
        memset(&cf, 0, sizeof cf);
        s = drmp3_open_memory_and_read_pcm_frames_s16(all, tot, &cf, &fr, NULL);
        if (s) {
            n = (long)fr;
            ch = (int)cf.channels;
            rate = (int)cf.sampleRate;
            own = 1;
        }
    } else if (A->bits == 16) {
        s = (short *)all;
        n = (long)(tot / 2 / (size_t)ch);
    } else if (A->bits == 8) {
        s = jb_alloc(tot * 2);
        own = 2;
        for (size_t i = 0; i < tot; i++) s[i] = (short)((all[i] - 128) * 256);
        n = (long)(tot / (size_t)ch);
    }
    if (s && n > 0 && rate > 0) {
        long k = (long)(v->st * rate / 1000);
        if (k < n) {
            v->hasA = 1;
            aRoom(v);
            aput(v, s + k * ch, n - k, rate, ch);
        }
    }
    v->aEnd = 1;
    if (own == 1) drmp3_free(s, NULL);
    if (own == 2) free(s);
    free(all);
}

static int aviJpg(Vid *v, long k, unsigned char *px) {
    int w, h, n;
    unsigned char *p = stbi_load_from_memory(v->b + v->fo[k], (int)v->fs[k], &w, &h, &n, 4);
    if (!p) return 0;
    int ok = w == v->w && h == v->h;
    if (ok) memcpy(px, p, (size_t)w * h * 4);
    stbi_image_free(p);
    return ok;
}

static long aviAt(Vid *v, double ms) {
    long k = (long)floor(ms * v->fps / 1000 + 1e-6);
    return k < 0 ? 0 : k >= v->nf ? v->nf - 1 : k;
}

static int range(Vid *v) { /* 시작 · 끝을 길이에 맞춤 */
    if (!(v->en > 0) || v->en > v->len) v->en = v->len;
    if (v->st >= v->en) {
        snprintf(v->err, sizeof v->err, "시작 (%.0f ms) 이 끝 (%.0f ms) 보다 앞이어야 합니다", v->st, v->en);
        return 0;
    }
    return 1;
}

static int aviOpen(Vid *v, const char *path) { /* 1 열림 · 0 MJPEG 이 아님 · -1 오류 (v->err) */
    size_t n;
    v->b = proj_bytes(path, &n);
    if (!v->b || n < 32 || n > 0xFFFFFFF0u || memcmp(v->b, "RIFF", 4) || memcmp(v->b + 8, "AVI ", 4)) return 0;
    AviP A;
    memset(&A, 0, sizeof A);
    A.vs = A.as = -1;
    aviWalk(v, &A, 0, n, 0);
    int r = 0, c;
    if (A.mjpg && v->nf && A.fps > 0 && stbi_info_from_memory(v->b + v->fo[0], (int)v->fs[0], &v->w, &v->h, &c)) {
        v->kind = VK_AVI;
        v->fps = A.fps;
        v->len = v->nf * 1000.0 / A.fps;
        v->curF = -1;
        r = range(v) ? 1 : -1;
        if (r == 1) aviSound(v, &A);
    }
    free(A.ao);
    free(A.as_);
    return r;
}
