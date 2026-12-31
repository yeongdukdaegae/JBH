/* 글꼴 읽기: 모든 글자의 점이 글꼴이 말한 상자 안에 있는지 (보호 코드가 점을 잘못 읽으면 벗어남)
 * cc -w -I runtime/vendor tests/font_shape.c -o fs -lm && ./fs 글꼴.ttf ... */
#include <stdio.h>
#include <stdlib.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

static int one(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return printf("✖ 열 수 없음: %s\n", path), 1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    unsigned char *b = malloc((size_t)n);
    n = (long)fread(b, 1, (size_t)n, f);
    fclose(f);
    stbtt_fontinfo t;
    stbtt_guard(b, (size_t)n);
    if (!stbtt_InitFont(&t, b, stbtt_GetFontOffsetForIndex(b, 0))) return printf("✖ 글꼴로 읽지 못함: %s\n", path), 1;
    int seen = 0, bad = 0;
    for (int g = 0; g < t.numGlyphs; g++) {
        int x0, y0, x1, y1;
        stbtt_vertex *v;
        int k = stbtt_GetGlyphShape(&t, g, &v);
        if (k <= 0 || !stbtt_GetGlyphBox(&t, g, &x0, &y0, &x1, &y1)) continue;
        int out = 0;
        for (int i = 0; i < k; i++)
            if (v[i].x < x0 - 2 || v[i].x > x1 + 2 || v[i].y < y0 - 2 || v[i].y > y1 + 2) out = 1;
        seen++;
        bad += out;
        free(v);
    }
    int fail = seen < 50 || bad * 100 > seen; /* 상자를 틀리게 적은 글자가 드물게 있음 */
    printf("%s %s 글자 %d 벗어남 %d\n", fail ? "✖" : "✔", path, seen, bad);
    return fail;
}

int main(int argc, char **argv) {
    int r = 0;
    for (int i = 1; i < argc; i++) r |= one(argv[i]);
    return r;
}
