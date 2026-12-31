/* render/r05c_env.c — 환경 반사 (opx.setEnvMap · opx.setReflectZone)
 * render.c 가 차례대로 포함하는 조각 (따로 컴파일하지 않음 · 앞 조각의 static 을 그대로 씀)
 *   환경 한 벌 = 또렷한 둘레 그림 A (가로 = 방위 · 세로 = 위 → 아래 · 선형 빛) + 거칠기별로 미리 흐린 그림 B (줄 5 칸
 *     = 거칠기 0.15 0.3 0.5 0.7 1 · 마지막 칸 = 면이 받는 둘레 빛, 평균 밝기 1)
 *   흐리기는 CPU 가 GGX 분포대로 뽑아 한 번만 셈 → GL · WebGL · 기본 그리기가 같은 값 · 하늘이 바뀌면 여러 프레임에
 *     나눠 다시 만들고 다 되면 바꿔 끼움
 *   ENVS[0] = 장면 전체 (.hdr 파일 또는 지금 하늘 · 배경색) · ENVS[1 ~] = 반사 구역 (가운데에서 여섯 쪽을 찍은 방의
 *     모습 · 상자 벽까지의 거리로 비치는 자리를 바로잡음) */
enum { EN_NS = 48 };

static float EN_RGH[5] = {0.15f, 0.3f, 0.5f, 0.7f, 1.0f};

static void envDir(double u, double v, double *d) {
    double a = (u - 0.5) * 2 * M_PI, t = v * M_PI, s = sin(t);
    d[0] = cos(a) * s;
    d[1] = cos(t);
    d[2] = sin(a) * s;
}

static void envPix(const float *A, int w, int h, const double *d, double *o) { /* 방향 → 쌍선형 (가로는 이어짐) */
    double u = (atan2(d[2], d[0]) / (2 * M_PI) + 0.5) * w - 0.5, v = acos(d[1] < -1  ? -1
                                                                          : d[1] > 1 ? 1
                                                                                     : d[1]) /
                                                                         M_PI * h -
                                                                     0.5;
    if (v < 0) v = 0;
    if (v > h - 1) v = h - 1;
    int x = (int)floor(u), y = (int)v;
    double fx = u - x, fy = v - y;
    x = (x % w + w) % w;
    int x1 = (x + 1) % w, y1 = y + 1 < h ? y + 1 : y;
    const float *a = A + ((size_t)y * w + x) * 4, *b = A + ((size_t)y * w + x1) * 4, *c = A + ((size_t)y1 * w + x) * 4,
                *e = A + ((size_t)y1 * w + x1) * 4;
    for (int q = 0; q < 3; q++) o[q] = (a[q] * (1 - fx) + b[q] * fx) * (1 - fy) + (c[q] * (1 - fx) + e[q] * fx) * fy;
}

/* 하늘이 켜져 있으면 하늘 (해 원반은 빼고 — 해는 빛이 따로 비춤) + 구름 · 없으면 배경색으로 만든 부드러운 하늘 · 땅 */
static void envSky(const double *d, double *o) {
    double c[3];
    if (skyOnNow()) {
        double e = d[1], up[3] = {d[0], fmax(e, 0.0), d[2]};
        norm3(up);
        skyCol(up, c);
        if (SKY_CLOUD.on && e > 0.02) {
            Img *im = skyImg(cloudFlat());
            if (im && imgLoad(im) && im->px) {
                double T = 3.0, u = d[0] / e / T, v = d[2] / e / T;
                u -= floor(u);
                v -= floor(v);
                const unsigned char *p =
                    im->px + ((size_t)(int)(v * im->h) % im->h * im->w + (int)(u * im->w) % im->w) * 4;
                double a = p[3] / 255.0 * skySm(0.02, 0.2, e), lit = 0.25 + 0.75 * SKY_DAY;
                for (int q = 0; q < 3; q++) c[q] += (p[q] * lit - c[q]) * a;
            }
        }
        if (e < 0.02) {
            static const double GR[3] = {96, 90, 78};
            double t = skySm(-0.02, 0.06, -e), l = (0.12 + 0.88 * SKY_DAY);
            for (int q = 0; q < 3; q++) c[q] += ((GR[q] * l + c[q] * 0.15) - c[q]) * t;
        }
    } else {
        int b[3];
        hexRGB(bgNow, &b[0], &b[1], &b[2]);
        double t = skySm(-0.07, 0.07, d[1] + 0.0), h = 1 - fabs(d[1]);
        for (int q = 0; q < 3; q++) {
            double S = fmin(255, b[q] * 0.4 + 175), G_ = b[q] * 0.5 + 62;
            c[q] = G_ * (0.8 + 0.35 * h * h) * (1 - t) + S * (0.82 + 0.22 * h * h) * t;
        }
    }
    for (int q = 0; q < 3; q++) o[q] = pow(fmax(0, c[q]) / 255, 2.2);
}

/* --- 만들기 (줄 단위로 나눠 셈) */
typedef struct {
    float d[EN_NS][3], w[EN_NS];
    int m[EN_NS];
    float sw;
} EnSmp;

static EnSmp EN_SM[6];
static int EN_SMI;

static double envVdc(unsigned b) {
    b = (b << 16) | (b >> 16);
    b = ((b & 0x55555555u) << 1) | ((b & 0xAAAAAAAAu) >> 1);
    b = ((b & 0x33333333u) << 2) | ((b & 0xCCCCCCCCu) >> 2);
    b = ((b & 0x0F0F0F0Fu) << 4) | ((b & 0xF0F0F0F0u) >> 4);
    b = ((b & 0x00FF00FFu) << 8) | ((b & 0xFF00FF00u) >> 8);
    return b * 2.3283064365386963e-10;
}

static void envSmp(void) { /* 거칠기마다 볼 방향 · 몫 · 읽을 단계 (퍼진 만큼 흐린 단계를 읽어 점무늬 없음) */
    if (EN_SMI) return;
    EN_SMI = 1;
    double om0 = 4 * M_PI / (128 * 64);
    for (int k = 0; k < 6; k++) {
        EnSmp *S = &EN_SM[k];
        S->sw = 0;
        for (int i = 0; i < EN_NS; i++) {
            double u1 = (i + 0.5) / EN_NS, u2 = envVdc((unsigned)i), L[3], pdf, w;
            if (k == 5) {
                double ct = sqrt(1 - u1), st = sqrt(u1);
                L[0] = st * cos(2 * M_PI * u2);
                L[1] = st * sin(2 * M_PI * u2);
                L[2] = ct;
                pdf = ct / M_PI;
                w = 1;
            } else {
                double a = EN_RGH[k] * EN_RGH[k], ct = sqrt((1 - u1) / (1 + (a * a - 1) * u1)),
                       st = sqrt(fmax(0, 1 - ct * ct)), H[3] = {st * cos(2 * M_PI * u2), st * sin(2 * M_PI * u2), ct};
                L[0] = 2 * ct * H[0];
                L[1] = 2 * ct * H[1];
                L[2] = 2 * ct * ct - 1;
                double dd = ct * ct * (a * a - 1) + 1;
                pdf = a * a / (M_PI * dd * dd) / 4;
                w = fmax(0, L[2]);
            }
            double om = 1 / (EN_NS * fmax(pdf, 1e-6)), lv = 0.5 * log2(om / om0) + 0.7;
            for (int q = 0; q < 3; q++) S->d[i][q] = (float)L[q];
            S->w[i] = (float)w;
            S->sw += (float)w;
            S->m[i] = lv < 0 ? 0 : lv > 4 ? 4 : (int)(lv + 0.5);
        }
    }
}

static void envMips(EnvM *E) { /* 또렷한 그림 → 128 × 64 부터 5 단계 (넓이 평균) */
    int sw = E->jw, sh = E->jh, w = 128, h = 64;
    const float *s = E->jA;
    if (!E->mp[0])
        for (int l = 0; l < 5; l++) E->mp[l] = jb_alloc(sizeof(float) * 4 * (size_t)(128 >> l) * (64 >> l));
    for (int l = 0; l < 5; l++, w >>= 1, h >>= 1) {
        float *o = E->mp[l];
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int x0 = x * sw / w, x1 = (x + 1) * sw / w, y0 = y * sh / h, y1 = (y + 1) * sh / h;
                if (x1 <= x0) x1 = x0 + 1;
                if (y1 <= y0) y1 = y0 + 1;
                double c[3] = {0, 0, 0}, n = 0;
                for (int j = y0; j < y1; j++) {
                    double k = sin((j + 0.5) / sh * M_PI);
                    for (int i = x0; i < x1; i++) {
                        const float *p = s + ((size_t)j * sw + i) * 4;
                        for (int q = 0; q < 3; q++) c[q] += p[q] * k;
                        n += k;
                    }
                }
                for (int q = 0; q < 3; q++) o[((size_t)y * w + x) * 4 + q] = (float)(c[q] / fmax(n, 1e-9));
            }
        s = o;
        sw = w;
        sh = h;
    }
}

typedef struct {
    EnvM *E;
    int y0;
} EnJob;

static void envRowsA(void *cx, int a, int b) {
    EnJob *J = cx;
    EnvM *E = J->E;
    for (int y = J->y0 + a; y < J->y0 + b; y++)
        for (int x = 0; x < E->jw; x++) {
            double d[3], c[3];
            envDir((x + 0.5) / E->jw, (y + 0.5) / E->jh, d);
            envSky(d, c);
            float *o = E->jA + ((size_t)y * E->jw + x) * 4;
            for (int q = 0; q < 3; q++) o[q] = (float)c[q];
            o[3] = 1;
        }
}

static void envRowsB(void *cx, int a, int b) {
    EnJob *J = cx;
    EnvM *E = J->E;
    for (int r = J->y0 + a; r < J->y0 + b; r++) {
        int k = r / 64, y = r % 64;
        const EnSmp *S = &EN_SM[k];
        for (int x = 0; x < 128; x++) {
            double n[3], t[3], b3[3], c[3] = {0, 0, 0};
            envDir((x + 0.5) / 128, (y + 0.5) / 64, n);
            double up[3] = {0, 1, 0};
            if (fabs(n[1]) > 0.99) {
                up[0] = 1;
                up[1] = 0;
            }
            cross3(up, n, t);
            norm3(t);
            cross3(n, t, b3);
            for (int i = 0; i < EN_NS; i++) {
                if (S->w[i] <= 0) continue;
                double d[3], p[3];
                for (int q = 0; q < 3; q++) d[q] = t[q] * S->d[i][0] + b3[q] * S->d[i][1] + n[q] * S->d[i][2];
                int m = S->m[i];
                envPix(E->mp[m], 128 >> m, 64 >> m, d, p);
                for (int q = 0; q < 3; q++) c[q] += p[q] * S->w[i];
            }
            float *o = E->jB + ((size_t)r * 128 + x) * 4;
            for (int q = 0; q < 3; q++) o[q] = (float)(c[q] / S->sw);
            o[3] = 1;
        }
    }
}

static void envStart(EnvM *E, int w, int h) {
    if (E->jw != w || E->jh != h) {
        free(E->jA);
        E->jA = NULL;
    }
    if (!E->jA) E->jA = jb_alloc(sizeof(float) * 4 * (size_t)w * h);
    if (!E->jB) E->jB = jb_alloc(sizeof(float) * 4 * 128 * 64 * 6);
    E->jw = w;
    E->jh = h;
    E->ph = 1;
    E->jy = 0;
    envSmp();
}

static void envStep(EnvM *E, double ms) { /* ms 만큼만 (처음 만들 때는 끝까지) */
    /* 구름 그림은 일꾼 스레드로 나누기 전에 준비 */
    double t0 = perf_now();
    int all = !E->ready;
    if (E->ph == 1 && !E->src && SKY_CLOUD.on) skyImg(cloudFlat());
    while (E->ph && (all || perf_now() - t0 < ms)) {
        EnJob J = {E, E->jy};
        if (E->ph == 1) {
            if (E->src) {
                E->ph = 2;
                continue;
            }
            int n = E->jh - E->jy;
            if (n > (all ? 64 : 8)) n = all ? 64 : 8;
            jb_pfor(n, envRowsA, &J, 4);
            E->jy += n;
            if (E->jy >= E->jh) E->ph = 2;
        } else if (E->ph == 2) {
            envMips(E);
            E->ph = 3;
            E->jy = 0;
        } else {
            int n = 384 - E->jy;
            if (n > (all ? 64 : 8)) n = all ? 64 : 8;
            jb_pfor(n, envRowsB, &J, 4);
            E->jy += n;
            /* 둘레 빛 = 평균 밝기 1 (세기는 oje.setAmbient 그대로 · 색과 방향만) */
            if (E->jy >= 384) {
                double s = 0, k = 0;
                float *I = E->jB + (size_t)320 * 128 * 4;
                for (int y = 0; y < 64; y++) {
                    double c = sin((y + 0.5) / 64 * M_PI);
                    for (int x = 0; x < 128; x++) {
                        const float *p = I + ((size_t)y * 128 + x) * 4;
                        s += (p[0] * 0.2126 + p[1] * 0.7152 + p[2] * 0.0722) * c;
                        k += c;
                    }
                }
                s = s / k;
                if (s > 1e-5)
                    for (int i = 0; i < 64 * 128 * 4; i++) I[i] = (float)(I[i] / s);
                if (!E->src)
                    for (int i = 0; i < 64 * 128; i++) {
                        float *p = I + i * 4, l = p[0] * 0.2126f + p[1] * 0.7152f + p[2] * 0.0722f;
                        for (int q = 0; q < 3; q++) p[q] = l + (p[q] - l) * 0.45f;
                    } /* 하늘색은 화면용 색이라 그대로 쓰면 그늘이 너무 파래짐 */
                if (s > 1e-5) {
                } else
                    for (int i = 0; i < 64 * 128 * 4; i++) I[i] = 1;
                {
                    float *t = E->A;
                    int tw = E->aw, th = E->ah;
                    E->A = E->jA;
                    E->aw = E->jw;
                    E->ah = E->jh;
                    E->jA = t;
                    E->jw = tw;
                    E->jh = th;
                    t = E->B;
                    E->B = E->jB;
                    E->jB = t;
                }
                E->ph = 0;
                if (!E->ready) rd_mat_changed();
                E->ready = 1;
                E->up = 1;
            }
        }
    }
}

/* 프레임마다: 하늘 · 배경색이 눈에 띄게 바뀌었으면 다시 만들기 시작 · 만들던 것은 조금씩 */
static void envFrame(void) {
    EnvM *E = &ENVS[0];
    if (OPX_ENV == 1 && skyOnNow()) {
        if (SKY_SUN.on) skyDir(&SKY_SUN, SKY_S);
        else {
            SKY_S[0] = SKY_S[2] = 0;
            SKY_S[1] = -1;
        }
        SKY_DAY = SKY_SUN.on ? skySm(-0.12, 0.25, SKY_S[1]) : 0;
    }
    if (OPX_ENV == 1) {
        unsigned k = 2166136261u;
        const char *b = bgNow;
        if (skyOnNow()) {
            int v[10] = {(int)lrint(SKY_S[0] * 40),
                         (int)lrint(SKY_S[1] * 40),
                         (int)lrint(SKY_S[2] * 40),
                         SKY_SUN.on,
                         (int)(SKY_SUN.str * 8),
                         SKY_MOON.on,
                         SKY_CLOUD.on,
                         (int)lrint(SKY_CLOUD.h),
                         7,
                         0};
            for (int i = 0; i < 10; i++) k = (k ^ (unsigned)v[i]) * 16777619u;
            if (SKY_CLOUD.on)
                for (const char *c = SKY_CLOUD.tex; *c; c++) k = (k ^ (unsigned char)*c) * 16777619u;
        } else
            for (; *b; b++) k = (k ^ (unsigned char)*b) * 16777619u;
        if ((!E->ready || E->key != k) && (!E->ph || !E->ready)) {
            E->key = k;
            E->src = 0;
            envStart(E, 256, 128);
        }
    }
    for (int i = 0; i < EN_MAX; i++)
        if (ENVS[i].ph && (i || OPX_ENV)) envStep(&ENVS[i], 3);
}

/* opx.setEnvMap: NULL = 끔 · n = 0 → 지금 하늘 · 그 밖 = 그림 파일 (.hdr = 실제 밝기 · png / jpg = 보통 그림) */
int rd_env_map(const unsigned char *data, int n) {
    if (!data) {
        OPX_ENV = 0;
        rd_mat_changed();
        return 1;
    }
    if (!n) {
        if (OPX_ENV != 1) {
            ENVS[0].key = 0;
            ENVS[0].ph = 0;
            ENVS[0].ready = 0;
        }
        OPX_ENV = 1;
        rd_mat_changed();
        return 1;
    }
    int w, h, c;
    float *f = stbi_loadf_from_memory(data, n, &w, &h, &c, 3);
    if (!f) return 0;
    EnvM *E = &ENVS[0];
    int W = w > 1024 ? 1024 : w < 64 ? 64 : w, H = W / 2;
    E->ready = 0;
    envStart(E, W, H);
    E->src = 1;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int x0 = (int)((long)x * w / W), x1 = (int)((long)(x + 1) * w / W), y0 = (int)((long)y * h / H),
                y1 = (int)((long)(y + 1) * h / H);
            if (x1 <= x0) x1 = x0 + 1;
            if (y1 <= y0) y1 = y0 + 1;
            double s[3] = {0, 0, 0};
            int k = 0;
            for (int j = y0; j < y1 && j < h; j++)
                for (int i = x0; i < x1 && i < w; i++, k++)
                    for (int q = 0; q < 3; q++) s[q] += fmin(200, f[((size_t)j * w + i) * 3 + q]);
            float *o = E->jA + ((size_t)y * W + x) * 4;
            for (int q = 0; q < 3; q++) o[q] = (float)(s[q] / (k ? k : 1));
            o[3] = 1;
        }
    stbi_image_free(f);
    OPX_ENV = 2;
    rd_mat_changed();
    return 1;
}

int rd_env_zone(const char *id, const double *c, const double *s) { /* 반사 구역 만들기 · 다시 찍기 (자리가 없으면 0) */
    int k = 0;
    for (int i = 1; i < EN_MAX; i++)
        if (ENVS[i].on && !strcmp(ENVS[i].id, id)) {
            k = i;
            break;
        }
    if (!k)
        for (int i = 1; i < EN_MAX; i++)
            if (!ENVS[i].on) {
                k = i;
                break;
            }
    if (!k) return 0;
    EnvM *E = &ENVS[k];
    snprintf(E->id, sizeof E->id, "%s", id);
    for (int q = 0; q < 3; q++) {
        E->c[q] = c[q];
        E->lo[q] = c[q] - s[q] / 2;
        E->hi[q] = c[q] + s[q] / 2;
    }
    E->on = 1;
    E->cap = 6;
    rd_mat_changed();
    return 1;
}

int rd_env_zone_off(const char *id) {
    for (int i = 1; i < EN_MAX; i++)
        if (ENVS[i].on && !strcmp(ENVS[i].id, id)) {
            ENVS[i].on = ENVS[i].ready = ENVS[i].ph = 0;
            rd_mat_changed();
            return 1;
        }
    return 0;
}

/* 자리 P 의 물체가 쓸 환경: 가장 작은 구역 → 없으면 장면 전체 (0) · 아무것도 없으면 -1 */
static int envPick(const double *P) {
    int b = OPX_ENV && ENVS[0].ready ? 0 : -1;
    double bv = 1e300;
    for (int i = 1; i < EN_MAX; i++) {
        const EnvM *E = &ENVS[i];
        if (!E->on || !E->ready) continue;
        int in = 1;
        double v = 1;
        for (int q = 0; q < 3; q++) {
            if (P[q] < E->lo[q] || P[q] > E->hi[q]) in = 0;
            v *= E->hi[q] - E->lo[q];
        }
        if (in && v < bv) {
            bv = v;
            b = i;
        }
    }
    return b;
}

/* 기본 그리기: 반사 방향 r · 거칠기 ro 의 둘레 빛 (선형) · 법선 n 쪽 둘레 빛 색 */
static void envAt(int en, const double *P, const double *r0, const double *n, double ro, double *ev, double *ir) {
    const EnvM *E = &ENVS[en];
    double r[3] = {r0[0], r0[1], r0[2]};
    if (en) {
        double t = 1e30;
        for (int q = 0; q < 3; q++)
            if (fabs(r[q]) > 1e-9) t = fmin(t, fmax((E->hi[q] - P[q]) / r[q], (E->lo[q] - P[q]) / r[q]));
        if (t > 0 && t < 1e29) {
            for (int q = 0; q < 3; q++) r[q] = P[q] + r[q] * t - E->c[q];
            norm3(r);
        }
    }
    int k = 0;
    while (k < 4 && ro > EN_RGH[k]) k++;
    double a[3], b[3], f = k ? (ro - EN_RGH[k - 1]) / (EN_RGH[k] - EN_RGH[k - 1]) : (ro - 0.05) / 0.1;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    if (k) envPix(E->B + (size_t)(k - 1) * 64 * 128 * 4, 128, 64, r, a);
    else envPix(E->A, E->aw, E->ah, r, a);
    envPix(E->B + (size_t)k * 64 * 128 * 4, 128, 64, r, b);
    for (int q = 0; q < 3; q++) ev[q] = a[q] + (b[q] - a[q]) * f;
    envPix(E->B + (size_t)320 * 128 * 4, 128, 64, n, ir);
}

/* 반사 구역 찍기: 구역 가운데에서 여섯 쪽을 화면에 그려 읽고 → 둘레 그림으로 · 본 그림 전에 한 번 (장면이 자리 잡게
 * 몇 프레임 뒤) */
static void render3dIn(DrawList *dl);

static void envCapture(DrawList *dl) {
    EnvM *E = NULL;
    for (int i = 1; i < EN_MAX && !E; i++)
        if (ENVS[i].on && ENVS[i].cap > 0) {
            if (--ENVS[i].cap == 0) E = &ENVS[i];
            else jdh__redraw();
        }
    if (!E) return;
    int w, h;
    pixSize(&w, &h);
    int m = w < h ? w : h;
    {
        int ow = 0, oh = 0;
        SDL_GetRendererOutputSize(ren, &ow, &oh);
        if (ow != w || oh != h || m < 32 || SDL_GetRenderTarget(ren)) {
            E->cap = 2;
            jdh__redraw();
            return;
        }
    }
    double sv[3][3], fov = CAM3.fov, zm = CAM3.zoom, rl = CAM3.roll;
    memcpy(sv[0], CAM3.eye, 24);
    memcpy(sv[1], CAM3.at, 24);
    int hd = OPX_HDR, bm = OPX_BLOOM, ao = OPX_AO, tn = OPX_TONE;
    OPX_HDR = OPX_BLOOM = OPX_AO = OPX_TONE = 0;

    enum { FN = 256 };

    float *F = jb_alloc(sizeof(float) * 6 * FN * FN * 3);
    double B[6][3][3];
    unsigned char *px = jb_alloc((size_t)m * m * 4);
    int ok = 1, br, bg, bb;
    hexRGB(bgNow, &br, &bg, &bb);
    ENV_CAP = E;
    for (int f = 0; f < 6 && ok; f++) {
        static const double D[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        for (int q = 0; q < 3; q++) {
            CAM3.eye[q] = E->c[q];
            CAM3.at[q] = E->c[q] + D[f][q];
        }
        CAM3.zoom = 1;
        CAM3.roll = 0;
        CAM3.fov = 2 * atan((double)h / m) / D2R;
        SDL_SetRenderDrawColor(ren, (Uint8)br, (Uint8)bg, (Uint8)bb, 255);
        SDL_RenderClear(ren);
        render3dIn(dl);
        SDL_RenderFlush(ren);
        memcpy(B[f][0], C3R, 24);
        memcpy(B[f][1], C3U, 24);
        memcpy(B[f][2], C3F, 24);
        SDL_Rect rc = {(w - m) / 2, (h - m) / 2, m, m};
        if (SDL_RenderReadPixels(ren, &rc, SDL_PIXELFORMAT_ABGR8888, px, m * 4)) {
            ok = 0;
            break;
        }
        static float G22[256];
        if (G22[255] == 0)
            for (int i = 0; i < 256; i++) G22[i] = (float)pow(i / 255.0, 2.2);
        float *o = F + (size_t)f * FN * FN * 3;
        for (int y = 0; y < FN; y++)
            for (int x = 0; x < FN; x++) {
                int x0 = x * m / FN, x1 = (x + 1) * m / FN, y0 = y * m / FN, y1 = (y + 1) * m / FN;
                if (x1 <= x0) x1 = x0 + 1;
                if (y1 <= y0) y1 = y0 + 1;
                double s[3] = {0, 0, 0};
                int n = 0;
                for (int j = y0; j < y1 && j < m; j++)
                    for (int i = x0; i < x1 && i < m; i++, n++) {
                        const unsigned char *p = px + ((size_t)j * m + i) * 4;
                        for (int q = 0; q < 3; q++) s[q] += G22[p[q]];
                    }
                for (int q = 0; q < 3; q++) o[((size_t)y * FN + x) * 3 + q] = (float)(s[q] / (n ? n : 1));
            }
    }
    ENV_CAP = NULL;
    memcpy(CAM3.eye, sv[0], 24);
    memcpy(CAM3.at, sv[1], 24);
    CAM3.fov = fov;
    CAM3.zoom = zm;
    CAM3.roll = rl;
    OPX_HDR = hd;
    OPX_BLOOM = bm;
    OPX_AO = ao;
    OPX_TONE = tn;
    SDL_SetRenderDrawColor(ren, (Uint8)br, (Uint8)bg, (Uint8)bb, 255);
    SDL_RenderClear(ren);
    if (ok) {
        E->ready = 0;
        envStart(E, 512, 256);
        E->src = 1;
        for (int y = 0; y < 256; y++)
            for (int x = 0; x < 512; x++) {
                double d[3], bz = -1;
                int bf = 0;
                envDir((x + 0.5) / 512, (y + 0.5) / 256, d);
                for (int f = 0; f < 6; f++) {
                    double z = dot3(d, B[f][2]);
                    if (z > bz) {
                        bz = z;
                        bf = f;
                    }
                }
                double u = (dot3(d, B[bf][0]) / bz * 0.5 + 0.5) * FN - 0.5,
                       v = (0.5 - dot3(d, B[bf][1]) / bz * 0.5) * FN - 0.5;
                u = fmax(0, fmin(FN - 1.001, u));
                v = fmax(0, fmin(FN - 1.001, v));
                int xi = (int)u, yi = (int)v;
                double fx = u - xi, fy = v - yi;
                const float *p = F + ((size_t)bf * FN * FN + (size_t)yi * FN + xi) * 3;
                float *o = E->jA + ((size_t)y * 512 + x) * 4;
                for (int q = 0; q < 3; q++)
                    o[q] = (float)((p[q] * (1 - fx) + p[3 + q] * fx) * (1 - fy) +
                                   (p[FN * 3 + q] * (1 - fx) + p[FN * 3 + 3 + q] * fx) * fy);
                o[3] = 1;
            }
        envStep(E, 1e9);
        rd_mat_changed();
    }
    free(F);
    free(px);
    jdh__redraw();
}
