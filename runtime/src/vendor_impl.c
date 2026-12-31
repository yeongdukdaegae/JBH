/* 바깥 라이브러리 (한 파일 헤더) — 이미지 · 글꼴 · PNG 저장 · 소리 디코더 */
#define STB_IMAGE_IMPLEMENTATION
#define stbi_load_from_memory jb_stbi_load
#define stbi_load_16_from_memory jb_stbi_load16
#define stbi_loadf_from_memory jb_stbi_loadf
#include "stb_image.h"
#undef stbi_load_from_memory
#undef stbi_load_16_from_memory
#undef stbi_loadf_from_memory

/* 적힌 크기가 파일 크기로는 나올 수 없으면 읽지 않음 (몇십 바이트짜리 파일이 몇 GB 를 잡게 하던 것) — 가장 잘
 * 줄어드는 PNG 도 바이트 하나가 8256 픽셀을 넘지 못함 */
static int jb_img_ok(const unsigned char *b, int n) {
    int w, h, c;
    return n > 0 && (!stbi_info_from_memory(b, n, &w, &h, &c) || (double)w * h <= (double)n * 10000 + 65536);
}

STBIDEF unsigned char *stbi_load_from_memory(const unsigned char *b, int n, int *w, int *h, int *c, int k) {
    return jb_img_ok(b, n) ? jb_stbi_load(b, n, w, h, c, k) : NULL;
}

STBIDEF unsigned short *stbi_load_16_from_memory(const unsigned char *b, int n, int *w, int *h, int *c, int k) {
    return jb_img_ok(b, n) ? jb_stbi_load16(b, n, w, h, c, k) : NULL;
}

STBIDEF float *stbi_loadf_from_memory(const unsigned char *b, int n, int *w, int *h, int *c, int k) {
    return jb_img_ok(b, n) ? jb_stbi_loadf(b, n, w, h, c, k) : NULL;
}

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_assert(x) ((void)0) /* 깨진 글꼴에 프로그램이 멈추지 않게 */
#include "stb_truetype.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"
#undef L
#undef R
#undef C
#define STB_VORBIS_NO_COMMENTS /* 설명글은 안 씀 — 길이를 속인 파일이 여기서 오래 멈추던 것 */
#include "stb_vorbis.c"
