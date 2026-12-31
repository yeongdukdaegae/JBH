/* 동영상 재생 (can.setVideoPlayer · gfx/g03d_video.c 가 부름)
 *   AVI (MJPEG + PCM · MP3): 직접 풂 — 모든 판
 *   그 밖 (mp4 · webm · mov …): Windows = Media Foundation · 리눅스 · 맥 = 설치된 ffmpeg 프로그램 (파이프) · HTML ·
 *     APK = 브라우저의 <video>
 *   시계 = 게임 시계 (perf_now) — 일시 정지 · 녹화에서도 맞음 (HTML 의 <video> 만 브라우저의 시계)
 *   장면: 푸는 스레드가 VQ 장 앞서 풀어 둠 · gen = 이동 · 반복마다 1 씩 (지난 것은 버림) · 반복은 끝에서 미리 처음을
 *     풀어 끊기지 않게
 *   소리: 시작 ~ 끝을 48 kHz 스테레오로 1 초씩 (blk) 풀어 두고 vid_mix (audio.c 의 mix 가 부름) 가 게임 시계 자리에서 섞음 */
#include "video/v1_avi.c" /* 재생 상태 · AVI */
#ifndef JB_WASM
#include "video/v2_decode.c" /* Media Foundation · ffmpeg */
#else
/* ---------- HTML · APK: 브라우저의 <video> ---------- */
#define VI(n) __attribute__((import_module("jbwg"), import_name("vid_" n)))
VI("new") int jbwg_vid_new(const void *b, int n, const char *name);
/* 상태 (0 읽는 중 · 1 준비 · −1 못 읽음) · 가로 · 세로 · 길이 · 자리 (ms) · 끝남 */
VI("get") void jbwg_vid_get(int id, double *o);
VI("set") void jbwg_vid_set(int id, int play, double vol, double seek);
VI("del") void jbwg_vid_del(int id);
static double WO[6];
#endif
#include "video/v3_api.c" /* 동영상 명령의 창구 */
