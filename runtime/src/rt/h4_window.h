/* rt/h4_window.h — 창 · 입력 · 게임패드 · 소리 · 동영상
 * rt.h 가 차례대로 포함함 */

/* ---------- 화면 (render.c) ---------- */
int rd_open(void);
int rd_is_open(void);
int rd_fast_vsync(void);
void rd_set_bg(const char *hex);
void rd_pip_ctx(int on, const float *r, int w,
                int h); /* 장면 칸: 화면 크기 · 입력 좌표를 칸 안으로 (on 0 = 원래대로) */
void gfx_pip_unlock(void);
void gfx_pip_lock(void); /* 장면 칸 run: 차례를 내줄 때 · 받을 때 */
void rd_set_vsync(int on);
void rd_set_fullscreen(int on); /* setFullscreen */ /* setVsync */
void rd_size(double *w, double *h); /* 화면 단위 (기본 = 논리 픽셀 · dis.setResol 이면 짧은 쪽 n) */
void rd_prep(void); /* 시작할 때 모니터 크기 · 배율을 재 둠 (주 스레드) */
void rd_set_resol(int n); /* dis.setResol (0 = 화면에 맞춤) */
double rd_measure(const char *t, double size);
int rd_set_font(const char *path);
void rd_user_mip(void *img, int lv, void *user); /* tra.setPoliageMipmap */
Img *rd_image(const char *path, int *w, int *h, int *failed);
void rd_poll(void);
void rd_paint(void);
void rd_present(void);
void rd_screen_scale(int on);
void rd_quit(void);
int rd_shot(const char *png);
unsigned char *rd_read_pixels(int *w, int *h); /* 지금 그린 화면 (RGBA · 창 전체) — 녹화 (rec.c) · free 로 놓음 */
extern int RT_REC; /* Recorder 녹화 중 (rec.c) */
int rec_arg(const char *a, const char *v);
void rec_init(void);
double rec_until(double now);
int rec_step(void);
void rec_end(void);

/* 입력 */
typedef struct {
    double dx, dy, ux, uy, t;
    long f, df;
} Click;

/* 게임패드 (pad.c) — p = 1 ~ 4 */
int pad_btn(const char *n);
int pad_axis(const char *n);
int pad_down(int b, int p);
double pad_value(int k);
void pad_rumble(double k, double ms, int p);
int pad_inject(const char *key, int down);
int pad_event(void *ev, int block);
void pad_begin(void);
void pad_end(int block);
int in_key(const char *canon);
/* 아래 b: 0 = 왼쪽 단추 · 터치 · 펜 · 1 = 오른쪽 단추 */
int in_clicked(int b);
int in_mouse_in(void);
void in_mouse(double *x, double *y);
int in_clicks(int b, Click **out);

typedef struct {
    long s;
    int id;
    char k;
    double x, y, t;
} PtrEv;

int in_ptrlog(int b, PtrEv **out);
int in_pointers(int b, double (**xy)[3]); /* [id, x, y] */
/* can.lockMouse · MouseLocked · MoveX (0) · MoveY (1) */
int rd_locked(void);
void rd_lock_mouse(int on);
double in_move(int k);
double in_wheel(void); /* can.Wheel */
int in_touch(int i, double *x, double *y); /* i < 0 = 손가락 수 · 아니면 i 번째 (0 부터) 위치 */

/* ---------- 소리 (audio.c) ---------- */
typedef struct Spk Spk;
void au_init(void);
int au_load(const char *path); /* 미리 디코드 시작 · 실패하면 0 */
Spk *au_speaker(const char *id);
void au_play(Spk *k, const char *path, double ms, int loops, int hasPart, double a, double e, int intro);
void au_inst(int id, const char *path, double hz);
int au_inst_has(int id); /* moz.setAsVInst */
/* mozzarella (audio/synth.c) */
void au_note(Spk *k, double hz, int style, double sec, double sg);
double au_note_hz(double n, int oct);
void au_break(Spk *k, int noFade);
void au_set_vol(Spk *k, int v);
void au_set_fade(Spk *k, int in, int ms);
int au_vol(Spk *k);
void au_spatial(Spk *k, double gain, double pan);
void au_stop_all(void);
void au_quit(void);
/* 동영상 (video.c) — 게임 시계로 돎 */
typedef struct Vid Vid;
Vid *vid_open(const char *path, double st, double en, char *err, size_t en_); /* en 0 = 끝까지 · 못 열면 NULL + 이유 */
void vid_close(Vid *v);
void vid_quit(void);
int vid_tick(Vid *v, int shown);
void vid_play(Vid *v, int on);
void vid_loop(Vid *v, int on);
void vid_vol(Vid *v, double g);
void vid_seek(Vid *v, double ms);
void vid_info(Vid *v, double *pos, double *len, int *done, int *w, int *h);
const unsigned char *vid_px(Vid *v);
int vid_web(Vid *v);
void vid_mix(float *out, int n);
Value gfx_vid_query(Node *e, Env *env); /* can · dis · oje.video.id.time · length · done */
