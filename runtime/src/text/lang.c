/* text/lang.c — 어느 말인가 (0.11.1 · nplus.c 가 포함하는 조각 · 앞에 sent.c · lang_table.h)
 *   글자 종류로 가려지는 말은 그것으로 · 라틴 글자는 문장째로: 기능어가 뚜렷하면 그 말, 아니면 글자 조각의 점수 (정수만 써서 어느 컴퓨터에서나 같음)
 *   설계와 잰 값: docs/design/NeuronPlus-lang.md 4.1 */
enum { L_NO, L_EN, L_FR, L_ES, L_IT, L_DE, L_PT, L_LAT, L_KO, L_JA, L_ZH, L_RU, L_UK, L_EL, L_AR, L_FA, L_HE, L_TH, L_HI, L_N };   /* L_LAT = 라틴 글자인데 아직 모름 */
static const char *LNAME[L_N] = {"", "en", "fr", "es", "it", "de", "pt", "", "ko", "ja", "zh", "ru", "uk", "el", "ar", "fa", "he", "th", "hi"};
static int isHan(U c) { return IN(0x4E00, 0x9FFF) || IN(0x3400, 0x4DBF) || IN(0xF900, 0xFAFF) || IN(0x20000, 0x3FFFF) || c == 0x3005; }
static int isKana(U c) { return (IN(0x3041, 0x30FF) && c != 0x30FB) || IN(0xFF66, 0xFF9F); }
static U lowU(U c) {   /* 라틴 · 키릴 · 그리스의 큰 글자 → 작은 글자 */
    if (sjCase(c) <= 0) return c;
    if (c == 0x178) return 0xFF;
    if (IN(0x410, 0x42F) || IN('A', 'Z') || IN(0xC0, 0xDE) || IN(0x391, 0x3A9) || IN(0xFF21, 0xFF3A)) return c + 32;
    if (IN(0x400, 0x40F)) return c + 80;
    return c + 1;
}
/* 어절 하나의 글자 종류 → L_… (글자가 많은 쪽 · L_NO = 글자가 없음) · *let = 글자 수 */
static int wordLang(const U *w, int n, int *let) {
    int k[L_N] = {0}, uk = 0, fa = 0; *let = 0;
    for (int i = 0; i < n; i++) {
        U c = w[i]; int g = L_NO;
        if (c < 0x250) g = sjLatin(c) ? L_LAT : L_NO;
        else if (sjHangul(c)) g = L_KO; else if (isKana(c)) g = L_JA; else if (isHan(c)) g = L_ZH; else if (sjLatin(c)) g = L_LAT;
        else if (IN(0x400, 0x52F)) { g = L_RU; uk |= c == 0x404 || c == 0x406 || c == 0x407 || c == 0x454 || c == 0x456 || c == 0x457 || c == 0x490 || c == 0x491; }
        else if (IN(0x370, 0x3FF) || IN(0x1F00, 0x1FFF)) g = L_EL;
        else if (IN(0x620, 0x64A) || IN(0x66E, 0x6D3) || IN(0xFB50, 0xFDFF) || IN(0xFE70, 0xFEFC)) { g = L_AR; fa |= c == 0x67E || c == 0x686 || c == 0x698 || c == 0x6AF; }
        else if (IN(0x5D0, 0x5EA)) g = L_HE; else if (IN(0xE01, 0xE4E)) g = L_TH; else if (IN(0x900, 0x97F)) g = L_HI;
        if (g) { k[g]++; ++*let; }
    }
    if (k[L_JA]) { k[L_JA] += k[L_ZH]; k[L_ZH] = 0; }   /* 가나 + 한자 = 일본어 */
    int b = L_NO; for (int g = 1; g < L_N; g++) if (k[g] > k[b]) b = g;
    return b == L_RU && uk ? L_UK : b == L_AR && fa ? L_FA : b;
}

/* ---- 라틴 글자 여섯 말 ---- */
#include "lang_table.h"
static const char *FWORD[6] = {   /* 기능어 (직접 고름) */
    "the a i of and to in is that it for was on are as with his they at be this from have or by not but what all were when we there can an your which their if do will each about how up out them then she many some so these would other into has more her two him see could no than been its who now my over did down only way may 's 't 're 'll 've 'm",
    "le la les un une des du de et en est que qui dans pour pas sur au aux avec ce cette ces il elle ils elles je tu nous vous ne se sa son ses plus par mais ou où être avoir sont été fait comme tout leur leurs si même sans aussi bien peut cet dont très était ont quand à l' d' j' m' t' s' n' c' qu'",
    "a el la los las un una unos unas de del y en es que por para con no se su sus al lo como más pero o este esta esto estos estas ese esa si ya le les me mi muy sin sobre también hay fue son ser está están cuando todo todos porque qué donde desde nos hasta puede debe",
    "a il lo la i gli le un uno una di del della dei delle dello e è che in per con non si su sul sulla al alla ai da dal dalla come più ma o questo questa questi queste sono essere ha hanno era se anche nel nella ci mi molto suo sua loro quando tutto tutti deve può cosa perché dove l' un' d' c' dell' all' dall' nell' sull'",
    "der die das ein eine einer eines einem einen und ist in zu den dem des von mit sich auf für nicht auch es an als wie im am bei aus nach er sie ich wir ihr sind war hat haben werden wird oder aber nur noch um so dass kann muss mehr über vor zum zur durch wenn sein ihre keine",
    "o a os as um uma uns umas de do da dos das e em no na nos nas é que por para com não se seu sua seus suas ao à mais mas ou este esta isto esse essa isso ele ela eles elas eu você como muito já são foi ser está estão quando também tem pelo pela até sem sobre pode deve"};
#define LG_H 16384
static unsigned short LGH[LG_H];   /* 조각 → 표의 자리 + 1 */
#define FW_H 1024
static struct { char w[12]; unsigned char on, n; } FWH[FW_H];
static unsigned fnv(const char *s) { unsigned h = 2166136261u; while (*s) h = (h ^ (unsigned char)*s++) * 16777619u; return h; }
static void langInit(void) {
    static int on; if (on) return; on = 1;
    for (int i = 0; i < LT_N; i++) { unsigned h = LT[i].k * 2654435761u >> 18; while (LGH[h]) h = (h + 1) & (LG_H - 1); LGH[h] = (unsigned short)(i + 1); }
    for (int l = 0; l < 6; l++) for (const char *p = FWORD[l]; *p; ) {
        char w[12]; int n = 0; while (*p && *p != ' ') { if (n < 11) w[n++] = *p; p++; } w[n] = 0; while (*p == ' ') p++;
        unsigned h = fnv(w) & (FW_H - 1); while (FWH[h].on && strcmp(FWH[h].w, w)) h = (h + 1) & (FW_H - 1);
        strcpy(FWH[h].w, w); if (!(FWH[h].on >> l & 1)) { FWH[h].on |= 1 << l; FWH[h].n++; }
    }
}
typedef struct { int n, fw[6]; long long gr[6]; int ng; } LangS;   /* 문장 하나의 셈: 라틴 낱말 수 · 기능어 (60 / 나누어 가진 말의 수) · 조각의 -log 합 (작을수록 가까움) */
static int fwAdd(LangS *s, const char *t) {
    for (unsigned h = fnv(t) & (FW_H - 1); FWH[h].on; h = (h + 1) & (FW_H - 1)) if (!strcmp(FWH[h].w, t)) { for (int l = 0; l < 6; l++) if (FWH[h].on >> l & 1) s->fw[l] += 60 / FWH[h].n; return 1; }
    return 0;
}
static void langAdd(LangS *s, const U *w, int n) {
    U b[66]; int m = 0; char t[12]; int k = 0;
    b[m++] = ' '; for (int i = 0; i < n && m < 65; i++) { U c = lowU(w[i]); if (c == 0x2019) c = '\''; if (c == '\'' || sjLatin(c)) { b[m++] = c; if (k >= 0) { char e[4]; int q = sjEnc(c, e); if (k + q > 11) k = -1; else { memcpy(t + k, e, (size_t)q); k += q; } } } } b[m++] = ' ';
    if (m < 3) return;
    s->n++; int wt = sjCase(w[0]) > 0 ? 1 : 2;   /* 큰 글자로 시작하는 낱말 = 다른 나라의 이름일 수 있어 절반만 침 */
    if (k > 0) {   /* 기능어: 낱말 전체 · 아니면 따옴표의 앞 (l'acteur 의 l') · 뒤 (it's 의 's) */
        t[k] = 0; if (!fwAdd(s, t)) { char *q = strchr(t, '\''); if (q && q > t && q[1]) { fwAdd(s, q); q[1] = 0; fwAdd(s, t); } }
    }
    for (int i = 0; i < m; i++) { unsigned key = 0; for (int q = 0; q < 3 && i + q < m; q++) {
        const unsigned char *v = LT_NONE;
        if (b[i + q] < 0x400) { key |= b[i + q] << (10 * q); for (unsigned h = key * 2654435761u >> 18; LGH[h]; h = (h + 1) & (LG_H - 1)) if (LT[LGH[h] - 1].k == key) { v = LT[LGH[h] - 1].v; break; } }
        for (int l = 0; l < 6; l++) s->gr[l] += v[l] * wt; s->ng += wt;
        if (b[i + q] >= 0x400) break; } }
}
/* → L_EN … L_PT · L_LAT = 모름: 낱말이 셋보다 적음 · 여섯 말 어느 것과도 멂 (터키 · 폴란드 …) · 첫째와 둘째가 거의 같음 (틀리게 적느니 비움) */
static int langBest(const LangS *s) {
    if (s->n < 3) return L_LAT;
    int a = 0, b = -1; for (int l = 1; l < 6; l++) if (s->gr[l] < s->gr[a]) a = l;
    if (s->gr[a] > s->ng * 107LL) return L_LAT;   /* 조각 하나의 평균이 6.7 (× 16) 을 넘음 */
    int f = 0, g = -1; for (int l = 1; l < 6; l++) if (s->fw[l] > s->fw[f]) f = l;
    for (int l = 0; l < 6; l++) if (l != f && (g < 0 || s->fw[l] > s->fw[g])) g = l;
    if (s->fw[f] - s->fw[g] >= 60) return L_EN + f;
    for (int l = 0; l < 6; l++) if (l != a && (b < 0 || s->gr[l] < s->gr[b])) b = l;
    return s->gr[b] - s->gr[a] < 128 ? L_LAT : L_EN + a;   /* 4 (× 16 × 무게 2) */
}
static int isBig(int l) { return l >= L_EN && l <= L_LAT; }   /* 라틴 글자의 말인가 */
