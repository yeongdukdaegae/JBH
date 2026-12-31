/* audio/synth.c — mozzarella 의 악기 소리 (audio.c 에 포함됨 · 녹음 파일 없이 실시간으로 만듦)
 *   소리 하나 = 배음 (사인파) 여러 개의 합: 배음마다 세기 · 줄어드는 빠르기 · 켜지는 빠르기가 다름 + 숨 · 활 · 망치
 *     소리 (걸러 낸 잡음) + 울림통 (정해진 주파수 근처를 키움) + 떨림
 *   사람이 연주한 것처럼: 음마다 음높이 · 배음 세기 · 떨림이 조금씩 다름 (같은 음을 눌러도 똑같지 않음) · 길게 내는
 *     악기는 음높이와 배음이 천천히 흔들림 · 세게 낼수록 높은 배음이 늘어 밝아짐 · 끝에 작은 방의 울림 (syRoom)
 *   사인파는 회전으로 만들고 (표본마다 곱셈만) 세기 · 떨림은 64 표본마다 다시 정함 */
#define SY_BLK 64
#define SY_MAXP 44

enum {
    SY_BEEP,
    SY_PIANO,
    SY_EPIANO,
    SY_ORGAN,
    SY_GUITAR,
    SY_EGUITAR,
    SY_BASS,
    SY_VIOLIN,
    SY_CELLO,
    SY_FLUTE,
    SY_CLARINET,
    SY_SAX,
    SY_TRUMPET,
    SY_MARIMBA,
    SY_MUSICBOX,
    SY_N
};

typedef struct {
    double f, bw, g;
} SyF; /* 울림통: 주파수 · 폭 · 키움 */

typedef struct {
    double atk, rel; /* 켜짐 · 놓은 뒤 줄어듦 (초) */
    double bright; /* 높은 배음이 늦게 켜지는 정도 (금관) */
    double vibHz, vibD, vibAt; /* 음높이 떨림: 빠르기 · 깊이 (비율) · 시작 (초) */
    double tremHz, tremD; /* 세기 떨림 */
    double nz, nzHz, nzDec; /* 잡음: 세기 · 가운데 주파수 (<0 = 음의 배수) · 줄어듦 (0 = 음이 나는 동안 계속) */
    double scoop; /* 시작할 때 낮은 음에서 올라오는 정도 (비율) */
    double vol; /* 귀에 비슷한 크기로 */
    SyF fm[4];
    double live; /* 길게 내는 소리의 살아 있음: 배음마다 천천히 흔들리는 정도 */
    double cent; /* 음마다 음높이가 다른 정도 (센트) */
    double tilt; /* 세기에 따라 밝아지는 정도 */
    double room; /* 방 울림으로 보내는 양 */
} SyI;

static const SyI SYI[SY_N] = {
    [SY_BEEP] = {.003, .02, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, .55, .live = 0, .cent = 0, .tilt = 0, .room = 0},
    [SY_PIANO] = {.002, .16, 0, 0, 0, 0, 0, 0, .10, 900, 45, 0, 1.25, .live = 0, .cent = 0.6, .tilt = 0.95,
                  .room = 0.2},
    [SY_EPIANO] = {.002, .14, 0, 0, 0, 0, 4.8, .14, .03, 1800, 60, 0, 1.15, .live = 0, .cent = 0.6, .tilt = 1.1,
                   .room = 0.16},
    [SY_ORGAN] = {.012, .05, 0, 6.6, .0022, 0, 6.6, .07, .015, 2500, 70, 0, .75, .live = 0.05, .cent = 0, .tilt = 0,
                  .room = 0.24},
    [SY_GUITAR] =
        {.002,
         .12,
         0,
         0,
         0,
         0,
         0,
         0,
         .10,
         2200,
         110,
         0,
         1.35,
         {{105, 40, 1.0}, {210, 60, .8}, {420, 120, .4}},
         .live = 0,
         .cent = 1.8,
         .tilt = 0.85,
         .room = 0.18},
    [SY_EGUITAR] = {.002, .09, 0, 5.2, .0022, .35, 0, 0, .03, 2600, 90, 0, .62, .live = 0, .cent = 1.8, .tilt = 0.5,
                    .room = 0.14},
    [SY_BASS] = {.004, .10, 0, 0, 0, 0, 0, 0, .06, 700, 70, 0, 1.35, .live = 0, .cent = 1.5, .tilt = 0.8, .room = 0.07},
    [SY_VIOLIN] =
        {.075,
         .13,
         .05,
         5.7,
         .0050,
         .18,
         5.7,
         .05,
         .012,
         -3,
         0,
         0,
         .95,
         {{285, 60, .9}, {470, 90, .9}, {1100, 260, .5}, {2700, 700, 1.3}},
         .live = 0.22,
         .cent = 4,
         .tilt = 0.7,
         .room = 0.26},
    [SY_CELLO] = {.095,
                  .17,
                  .06,
                  5.0,
                  .0045,
                  .25,
                  5.0,
                  .05,
                  .014,
                  -3,
                  0,
                  0,
                  1.05,
                  {{110, 40, .8}, {220, 60, .9}, {600, 180, .6}, {1500, 500, .6}},
                  .live = 0.2,
                  .cent = 3.5,
                  .tilt = 0.7,
                  .room = 0.24},
    [SY_FLUTE] = {.060, .09, .02, 5.0, .0032, .22, 5.0, .11, .055, -2, 0, 0, 1.0, .live = 0.16, .cent = 3, .tilt = 0.9,
                  .room = 0.26},
    [SY_CLARINET] = {.035,
                     .07,
                     .02,
                     0,
                     0,
                     0,
                     0,
                     0,
                     .010,
                     -4,
                     0,
                     0,
                     .95,
                     {{1500, 500, .5}},
                     .live = 0.12,
                     .cent = 2,
                     .tilt = 0.9,
                     .room = 0.22},
    [SY_SAX] = {.038,
                .09,
                .05,
                5.1,
                .0050,
                .28,
                5.1,
                .06,
                .018,
                2600,
                0,
                .022,
                .90,
                {{560, 200, 1.1}, {1250, 350, 1.2}, {2700, 600, .7}},
                .live = 0.16,
                .cent = 4,
                .tilt = 1,
                .room = 0.2},
    [SY_TRUMPET] = {.026,
                    .07,
                    .10,
                    5.3,
                    .0030,
                    .40,
                    0,
                    0,
                    .008,
                    3000,
                    0,
                    .008,
                    .85,
                    {{1200, 500, 1.3}, {2400, 800, .8}},
                    .live = 0.12,
                    .cent = 3,
                    .tilt = 1.3,
                    .room = 0.22},
    [SY_MARIMBA] = {.002, .20, 0, 0, 0, 0, 0, 0, .16, 1100, 160, 0, 1.45, .live = 0, .cent = 0.8, .tilt = 0.9,
                    .room = 0.2},
    [SY_MUSICBOX] = {.001, .45, 0, 0, 0, 0, 0, 0, .05, 5000, 260, 0, 1.0, .live = 0, .cent = 2.5, .tilt = 0.6,
                     .room = 0.24},
};

typedef struct Syn {
    int st, np, left;
    const SyI *I;
    double f0, hold, end, t, ph; /* t = 음을 시작한 뒤의 초 */
    float re[SY_MAXP], im[SY_MAXP], cs[SY_MAXP], sn[SY_MAXP], a[SY_MAXP], da[SY_MAXP];
    float jr[SY_MAXP], jp[SY_MAXP], jd[SY_MAXP]; /* 배음마다 흔들리는 빠르기 · 시작 · 깊이 */
    double vr, vd, dr, drTo, sg;
    int blk; /* 떨림의 빠르기 · 깊이 (음마다) · 음높이의 느린 흔들림 · 세기 */
    /* 세기 · 각속도 · 줄어듦 (1/초) · 두 번째 느린 줄어듦의 비율 · 켜지는 시간 */
    float amp[SY_MAXP], w[SY_MAXP], dec[SY_MAXP], d2[SY_MAXP], late[SY_MAXP];
    float nA, dnA, bp1, bp2, nf, dc;
    unsigned rng;
    float out;
} Syn;

static double syForm(const SyI *I, double f) {
    double g = 1;
    int any = 0;
    for (int i = 0; i < 4; i++)
        if (I->fm[i].bw > 0) {
            double x = (f - I->fm[i].f) / I->fm[i].bw;
            g += I->fm[i].g * 2 * exp(-x * x);
            any = 1;
        }
    return any ? g / 2 : 1;
}

/* -1 ~ 1 */
static double syRnd(Syn *s) {
    s->rng = s->rng * 1664525u + 1013904223u;
    return (double)(int)(s->rng ^ s->rng >> 15) / 2147483648.0;
}

static void syAdd(Syn *s, double ratio, double amp, double dec, double d2) {
    double f = s->f0 * ratio;
    if (s->np >= SY_MAXP || f > DEV_RATE * .42 || amp == 0) return;
    int i = s->np++;
    double ph =
        2 * M_PI * fmod(i * .6180339887 * (s->st == SY_ORGAN || s->st == SY_VIOLIN || s->st == SY_CELLO ? 1 : 0), 1);
    s->re[i] = (float)cos(ph);
    s->im[i] = (float)sin(ph);
    s->amp[i] = (float)(amp * syForm(s->I, f));
    s->w[i] = (float)(2 * M_PI * f / DEV_RATE);
    s->dec[i] = (float)dec;
    s->d2[i] = (float)d2;
    if (s->st != SY_ORGAN) s->amp[i] *= (float)(1 + syRnd(s) * (dec > 0 ? .10 : .07));
    if (dec > 0) s->dec[i] *= (float)(1 + syRnd(s) * .16); /* 진짜 줄 · 막대는 배음마다 줄어드는 빠르기가 고르지 않음 */
    s->jr[i] = (float)(1.1 + 2.3 * fabs(syRnd(s)) + ratio * .10);
    s->jp[i] = (float)(M_PI * syRnd(s));
    s->jd[i] = (float)(s->I->live * fmin(1, .35 + ratio * .09));
    s->late[i] = (float)(s->I->atk + s->I->bright * (ratio - 1) / 10);
    s->a[i] = 0;
}

static Syn *syNew(int st, double f0, double sec, double sg, unsigned seed) { /* sg = 세기 0 ~ 1 (.7 = 보통) */
    Syn *s = calloc(1, sizeof(Syn));
    if (!s) return NULL;
    s->st = st;
    s->I = &SYI[st];
    s->f0 = f0;
    s->hold = sec;
    s->end = sec + s->I->rel;
    s->rng = seed | 1;
    s->sg = sg;
    for (int i = 0; i < 4; i++) syRnd(s);
    s->f0 = f0 *= pow(2, s->I->cent * syRnd(s) / 1200);
    s->vr = s->I->vibHz * (1 + .06 * syRnd(s));
    s->vd = s->I->vibD * (.85 + .35 * sg) * (1 + .18 * syRnd(s));
    double oct = log2(f0 / 261.6256); /* 가운데 도에서 몇 옥타브 위 */
    switch (st) {
        case SY_BEEP:
            break; /* 사각파 (syRun 에서 바로) */
        /* 줄이 뻣뻣해 높은 배음이 조금씩 높음 · 낮은 음은 오래 울림 */
        case SY_PIANO: {
            double B = .00035 * pow(2, oct * 1.1), d = .55 * pow(2, oct * .75);
            for (int h = 1; h <= 20; h++) {
                double r = h * sqrt((1 + B * h * h) / (1 + B)),
                       a = pow(h, -1.15) * exp(-h * (.10 + .05 * fmax(0, oct + 1))) * (h % 8 == 0 ? .3 : 1);
                syAdd(s, r, a * .6, d * (1 + .28 * h) * 2.2, .35);
                if (h <= 6) syAdd(s, r * 1.0007, a * .4, d * (1 + .28 * h) * 1.7, .42);
                if (h <= 4) syAdd(s, r * .9994, a * .25, d * (1 + .28 * h) * 1.2, .5);
            }
            break;
        }
        case SY_EPIANO: {
            double d = .75 * pow(2, oct * .6);
            syAdd(s, 1, 1, d, 0);
            syAdd(s, 2, .16, d * 1.6, 0);
            syAdd(s, 3, .07, d * 2, 0);
            syAdd(s, 4, .05, d * 3, 0);
            syAdd(s, 7.1, .10, d * 11, 0);
            syAdd(s, 14.2, .05, d * 16, 0);
            syAdd(s, 1.002, .35, d, 0);
            break;
        }
        case SY_ORGAN: {
            static const double R[] = {.5, 1, 1.5, 2, 3, 4, 5, 6, 8}, A[] = {.55, 1, .42, .8, .5, .42, .14, .16, .22};
            for (int i = 0; i < 9; i++) syAdd(s, R[i], A[i], 0, 0);
            break;
        }
        /* 줄은 위아래 · 앞뒤로 따로 떨려 두 번에 걸쳐 잦아듦 */
        case SY_GUITAR: {
            double d = .85 * pow(2, oct * .7);
            for (int h = 1; h <= 24; h++)
                syAdd(s, h * sqrt(1 + .00006 * h * h), fabs(sin(M_PI * h * .19)) * pow(h, -1.25),
                      d * (1 + .16 * h) * 1.15, .12);
            for (int h = 1; h <= 8; h++)
                syAdd(s, h * 1.0005, fabs(sin(M_PI * h * .19)) * pow(h, -1.25) * .35, d * (1 + .16 * h) * .55, .2);
            break;
        }
        case SY_EGUITAR: {
            double d = .30 * pow(2, oct * .4);
            for (int h = 1; h <= 16; h++) syAdd(s, h, fabs(sin(M_PI * h * .23)) * pow(h, -1.1), d * (1 + .20 * h), 0);
            break;
        }
        case SY_BASS: {
            double d = .55 * pow(2, (oct + 2) * .4);
            for (int h = 1; h <= 14; h++)
                syAdd(s, h, fabs(sin(M_PI * h * .28)) * pow(h, -1.05) * exp(-h * .10), d * (1 + .35 * h), .1);
            break;
        }
        case SY_VIOLIN:
            for (int h = 1; h <= 30; h++) syAdd(s, h, pow(h, -1.05) * exp(-h * .030), 0, 0);
            break;
        case SY_CELLO:
            for (int h = 1; h <= 32; h++) syAdd(s, h, pow(h, -1.10) * exp(-h * .045), 0, 0);
            break;
        case SY_FLUTE:
            syAdd(s, 1, 1, 0, 0);
            syAdd(s, 2, .34 * pow(2, -fmax(0, oct) * .5), 0, 0);
            syAdd(s, 3, .13, 0, 0);
            syAdd(s, 4, .045, 0, 0);
            syAdd(s, 5, .02, 0, 0);
            break;
        case SY_CLARINET:
            for (int h = 1; h <= 21; h++)
                syAdd(s, h, (h & 1 ? pow(h, -.95) : pow(h, -.95) * fmin(.45, .02 * h)) * exp(-h * .05), 0, 0);
            break;
        case SY_SAX:
            for (int h = 1; h <= 26; h++) syAdd(s, h, (h == 1 ? .75 : pow(h, -.80)) * exp(-h * .075), 0, 0);
            break;
        case SY_TRUMPET:
            for (int h = 1; h <= 24; h++) syAdd(s, h, pow(h, -.55) * exp(-h * .11), 0, 0);
            break;
        case SY_MARIMBA: {
            double d = 3.0 * pow(2, oct * .55);
            syAdd(s, 1, 1, d, 0);
            syAdd(s, 3.93, .28, d * 3.5, 0);
            syAdd(s, 9.6, .10, d * 7, 0);
            break;
        }
        default: {
            double d = 1.0 * pow(2, oct * .4);
            syAdd(s, 1, 1, d, 0);
            syAdd(s, 2.002, .20, d * 1.3, 0);
            syAdd(s, 5.40, .24, d * 3.2, 0);
            syAdd(s, 8.93, .10, d * 6, 0);
            break;
        }
    }
    /* 세면 밝고 여리면 부드러움 */
    if (s->I->tilt > 0)
        for (int i = 0; i < s->np; i++)
            s->amp[i] *= (float)pow(fmax(1, s->w[i] * DEV_RATE / (2 * M_PI * f0)), (sg - .7) * s->I->tilt * 1.6);
    double e = 0;
    for (int i = 0; i < s->np; i++) e += s->amp[i] * s->amp[i];
    e = e > 0 ? .20 / sqrt(e) * s->I->vol * pow(sg / .7, 1.4) : 0;
    for (int i = 0; i < s->np; i++) s->amp[i] *= (float)e;
    double nf = s->I->nzHz < 0 ? -s->I->nzHz * f0 : s->I->nzHz;
    s->nf = (float)(2 * sin(M_PI * fmin(nf, DEV_RATE / 7.0) / DEV_RATE));
    return s;
}

static void syBlock(Syn *s) { /* 다음 64 표본의 세기 · 음높이 */
    const SyI *I = s->I;
    double t = s->t + (double)SY_BLK / DEV_RATE, r = 1, v = 1;
    if (t > s->hold) {
        double x = (t - s->hold) / I->rel;
        r = x >= 1 ? 0 : (1 - x) * (1 - x) * exp(-1.5 * x);
    }
    if (I->vibD > 0 && t > I->vibAt)
        v += s->vd * fmin(1, (t - I->vibAt) / .45 + (I->vibAt == 0)) *
             sin(2 * M_PI * s->vr * (t - I->vibAt) + s->dr * .5);
    /* 활 · 숨은 음높이가 가만히 있지 않음 */
    if (I->live > 0 && s->st != SY_ORGAN) {
        if (!(s->blk++ % 64)) s->drTo = syRnd(s);
        s->dr += (s->drTo - s->dr) * .02;
        v += s->dr * .0011;
    }
    if (I->scoop > 0) v -= I->scoop * (1.4 - s->sg) * exp(-t / .030);
    else if (s->st == SY_VIOLIN || s->st == SY_CELLO || s->st == SY_FLUTE) v -= .006 * exp(-t / .035);
    /* 힘주어 시작하고 조금 물러났다가 다시 부풂 */
    double tr = I->tremD > 0 ? 1 + I->tremD * fmin(1, t / .3) * sin(2 * M_PI * I->tremHz * t + 1) : 1, base = r * tr;
    if (I->live > 0 && s->st != SY_ORGAN)
        base *= .86 + .26 * s->sg * exp(-t / .16) + .05 * s->dr + .10 * fmin(1, t / .8);
    int moves = v != 1 || s->t == 0;
    for (int i = 0; i < s->np; i++) {
        double e = s->dec[i] > 0 ? (1 - s->d2[i]) * exp(-t * s->dec[i]) +
                                       (s->d2[i] > 0 ? s->d2[i] * exp(-t * s->dec[i] * .22) : 0)
                                 : 1,
               k = t < s->late[i] * 6 ? 1 - exp(-t * 3 / s->late[i]) : 1;
        if (s->jd[i] > 0) e *= 1 + s->jd[i] * sin(2 * M_PI * s->jr[i] * t + s->jp[i]);
        float to = (float)(s->amp[i] * e * k * base);
        s->da[i] = (to - s->a[i]) / SY_BLK;
        if (moves) {
            double w = s->w[i] * v;
            s->cs[i] = (float)cos(w);
            s->sn[i] = (float)sin(w);
        }
        /* 회전의 오차가 쌓이지 않게 */
        float m = 1.5f - .5f * (s->re[i] * s->re[i] + s->im[i] * s->im[i]);
        s->re[i] *= m;
        s->im[i] *= m;
    }
    double nz = I->nz * pow(s->sg / .7, 1.7) * (1 + .5 * s->dr) *
                (I->nzDec > 0 ? exp(-t * I->nzDec) : (1 - exp(-t * 3 / I->atk))) * base;
    s->dnA = (float)((nz - s->nA) / SY_BLK);
    s->t = t;
    s->left = SY_BLK;
}

static float syRun(Syn *s) { /* 표본 하나 */
    if (s->st == SY_BEEP) {
        double t = s->t, dt = s->f0 / DEV_RATE, p = s->ph, y = p < .5 ? 1 : -1,
               g = fmin(1, t / s->I->atk) * (.7 + .3 * exp(-t * 6));
        if (t > s->hold) g *= fmax(0, 1 - (t - s->hold) / s->I->rel);
        /* 모서리를 다듬어 거친 소리를 막음 */
        for (int k = 0; k < 2; k++) {
            double q = fmod(p + k * .5, 1), sg = k ? -1 : 1;
            if (q < dt) {
                q /= dt;
                y += sg * (q + q - q * q - 1);
            } else if (q > 1 - dt) {
                q = (q - 1) / dt;
                y += sg * (q * q + q + q + 1);
            }
        }
        s->ph = fmod(p + dt, 1);
        s->t = t + 1.0 / DEV_RATE;
        return (float)(y * g * .2 * s->I->vol * pow(s->sg / .7, 1.4));
    }
    if (!s->left) syBlock(s);
    s->left--;
    float o = 0;
    for (int i = 0; i < s->np; i++) {
        float a = s->re[i], b = s->im[i];
        s->a[i] += s->da[i];
        o += b * s->a[i];
        s->re[i] = a * s->cs[i] - b * s->sn[i];
        s->im[i] = a * s->sn[i] + b * s->cs[i];
    }
    s->nA += s->dnA;
    s->rng = s->rng * 1664525u + 1013904223u;
    float w = (float)(int)s->rng / 2147483648.0f;
    /* 가운데 주파수 둘레만 남긴 잡음 */
    s->bp1 += s->nf * s->bp2;
    s->bp2 += s->nf * (w - s->bp1 - .9f * s->bp2);
    o += s->bp2 * s->nA;
    /* 앰프의 찌그러짐 · 스피커 통이 높은 소리를 깎음 */
    if (s->st == SY_EGUITAR) {
        o = tanhf(o * 9 + .25f) * .30f;
        s->dc += (o - s->dc) * .002f;
        float q = o - s->dc;
        s->out += (q - s->out) * .42f;
        float g = s->t > s->hold ? (float)fmax(0, 1 - (s->t - s->hold) / s->I->rel) : 1;
        return s->out * g * (float)s->I->vol;
    }
    return o;
}

/* 작은 방의 울림 (좌우가 조금 다름): 되돌아오는 소리 여섯 갈래를 서로 섞어 되먹임 · 높은 소리부터 사라짐 · 들어오는
 * 소리가 없으면 잦아든 뒤 쉼 */
#define SYR_N 6
#define SYR_MAX 2600
static float syrB[SYR_N][SYR_MAX], syrL[SYR_N];
static int syrP[SYR_N], syrTail;

static void syRoom(const float *in, float *out, int n, int on) { /* in = 한 갈래 · out = 좌우 (더함) */
    /* 약 0.9 초에 걸쳐 사라짐 */
    static const int D[SYR_N] = {1123, 1361, 1553, 1801, 2113, 2459};
    static const float G[SYR_N] = {.832f, .800f, .775f, .744f, .706f, .666f};
    if (on) syrTail = DEV_RATE * 3 / 2;
    else if (syrTail <= 0) return;
    for (int i = 0; i < n; i++) {
        float v[SYR_N], sum = 0;
        for (int k = 0; k < SYR_N; k++) {
            float x = syrB[k][syrP[k]];
            syrL[k] += (x - syrL[k]) * .42f;
            v[k] = syrL[k] * G[k];
            sum += v[k];
        }
        float m = sum * (2.0f / SYR_N), a = on ? in[i] : 0;
        for (int k = 0; k < SYR_N; k++) {
            syrB[k][syrP[k]] = a + v[k] - m;
            if (++syrP[k] >= D[k]) syrP[k] = 0;
        }
        out[i * 2] += (v[0] - v[2] + v[4]) * .62f;
        out[i * 2 + 1] += (v[1] - v[3] + v[5]) * .62f;
    }
    if (!on && (syrTail -= n) <= 0) {
        memset(syrB, 0, sizeof syrB);
        memset(syrL, 0, sizeof syrL);
    }
}

/* 음 1 ~ 7 (.5 = 올림음) · 옥타브 → 주파수 (4 옥타브의 라 = 440) · 없는 음이면 0 */
double au_note_hz(double n, int oct) {
    static const int ST[] = {0, 2, 4, 5, 7, 9, 11};
    double k = floor(n);
    int half = n - k == .5;
    if (n < 1 || n > 7 || (n != k && !half) || (half && (k == 3 || k == 7))) return 0;
    return 440 * pow(2, (ST[(int)k - 1] + half - 9) / 12.0 + (oct - 4));
}
