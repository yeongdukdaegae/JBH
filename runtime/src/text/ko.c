/* text/ko.c — 한국어 조사 떼기 · 영 · 프 · 이 의 따옴표 (0.11.1 · nplus.c 가 포함하는 조각 · 앞에 sent.c · lang.c)
 *   규칙과 작은 목록뿐 (형태소 분석이 아님): 받침에 맞는 조사만 떼고, 동사 · 형용사의 꾸미는 꼴 (좋은 · 하는 · 없을) 과 조사처럼 끝나는 낱말 (고양이 · 결과) 은 둠
 *   모르면 떼지 않는 쪽으로. 줄기가 한 글자면 ONE 에 있는 낱말만 */
static const char *KEEP =   /* 통째로 두는 낱말 */
    " 거의 주의 회의 의의 정의 강의 동의 합의 논의 문의 항의 창의 결의 예의 편의 고의 호의 적의 악의 선의 명의 모의 상의 하의 유의 부주의 심의 토의 건의 열의 성의 의의 협의 임의 전의 본의 "
    " 많이 같이 없이 굳이 깊이 높이 길이 넓이 놀이 먹이 풀이 벌이 맏이 팽이 냉이 괭이 종이 고양이 어린이 젊은이 늙은이 빨갱이 멍청이 얼간이 원숭이 호랑이 지팡이 곰팡이 구덩이 엉덩이 웅덩이 달팽이 올챙이 떡볶이 목걸이 귀걸이 옷걸이 방망이 알맹이 꼬맹이 돌맹이 돌멩이 부엉이 귀염둥이 쌍둥이 막둥이 바람둥이 해돋이 미닫이 여닫이 손잡이 절름발이 외톨이 떠돌이 아지랑이 가랑이 지렁이 구렁이 우렁이 몽둥이 주둥이 궁둥이 일일이 틈틈이 곳곳이 겹겹이 낱낱이 샅샅이 나날이 다달이 번번이 간간이 촘촘이 끊임이 살살이 재떨이 뚱뚱이 못난이 반짝이 깜짝이 움직이 똑똑이 갓난이 외동이 신동이 오뚝이 "
    " 작가 평가 국가 휴가 추가 증가 화가 대가 참가 주가 물가 원가 유가 고가 저가 허가 아가 요가 투자가 만화가 정치가 휴가 인가 성가 상가 여가 처가 외가 본가 도대체가 "
    " 가을 마을 노을 고을 모를 다를 고를 부를 흐를 오를 따를 이를 기를 누를 서투를 머무를 구를 지를 치를 들를 "
    " 앞으로 참으로 으로 별로 바로 새로 서로 따로 홀로 주로 스스로 실제로 진짜로 정말로 의외로 억지로 함부로 저절로 절로 멜로 프로 히어로 에로 제로 가로 세로 위로 피로 도로 경로 통로 진로 미로 항로 기로 활로 회로 원로 선로 유로 고로 폐로 화로 난로 마찬가지로 여러모로 그야말로 이대로 그대로 저대로 제대로 대로 때때로 달로 "
    " 우와 나와 돌아와 들어와 다가와 이와 사과 결과 효과 성과 통과 초과 학과 내과 외과 치과 안과 교과 경과 투과 전과 불과 일과 공과 과과 여과 간과 수과 "
    " 정도 태도 속도 온도 각도 강도 제도 지도 시도 의도 년도 연도 용도 빈도 밀도 농도 고도 유도 한도 기도 감도 구도 파도 포도 복도 인도 독도 반도 수도 극도 절도 보도 효도 검도 태권도 전도 선도 별도 아마도 너무나도 아직도 아무도 그래도 적어도 해도 봐도 몰라도 제주도 전라도 강원도 경기도 경상도 충청도 함경도 완성도 몰입도 만족도 난이도 인지도 주기도 선호도 지지도 부도 주도 온도 습도 신도 철도 궤도 진도 의존도 "
    " 그만 다만 뿐만 불만 비만 오랜만 간만 자만 낭만 대만 만만 천만 백만 억만 이만 저만 조그만 웬만 하다만 "
    " 사랑 첫사랑 자랑 노랑 파랑 도랑 고랑 이랑 "
    " 모처럼 혹은 또는 많은 늦은 은은 다시는 하는 되는 가는 오는 보는 사는 아는 주는 드는 쓰는 자는 서는 나누는 "
    " 조차 마저 부터 까지 보다 처럼 에게 한테 이다 입니다 예요 이에요 랑 때마다 카페 ";
static const char *ONE = " 나 저 너 그 것 점 말 책 돈 눈 집 밤 낮 물 불 산 강 길 꿈 힘 일 분 번 편 년 명 때 수 곳 속 안 밖 앞 뒤 옆 위 밑 끝 손 발 몸 입 코 귀 맛 멋 면 빛 별 달 비 봄 꽃 풀 밥 국 빵 술 차 배 옷 신 방 문 벽 창 상 병 약 피 땀 뼈 살 딸 애 놈 팬 평 욕 짝 답 글 시 삶 남 적 총 칼 줄 선 원 표 뜻 덕 탓 뿐 중 전 후 생 세 극 컵 공 새 개 소 닭 곰 쥐 양 용 뱀 왕 법 죄 벌 땅 겁 맘 암 잠 숨 회 화 류 팀 역 형 값 군 층 절 탑 섬 숲 "
    " 해 외 둘 셋 바 혀 뭐 머 북 정 땜 몇 칸 등 감 틀 판 춤 목 반 씬 곡 색 뇌 악 선 액 급 데 게 걸 놀 쪽 벗 씨 네 ";
/* 은 · 을 · 는 앞에 오면 꾸미는 꼴이라 둠: …T = 낱말의 끝이 이것이면 · …W = 줄기 전체가 이것일 때만 (시작은 · 사람들은 은 떼야 함) */
static const char *EUN_T = " 좋 같 많 않 싶 찮 깊 높 낮 젊 찍 짧 잃 받 맡 늙 싫 넘 맞 찾 닮 잡 낳 겪 읽 앉 얻 씹 볶 엮 꺾 묶 섞 닦 깎 벗 씻 웃 솟 뺏 믿 묻 걷 굳 뜯 뻗 쏟 닫 돋 붙 맺 잊 꽂 짖 찢 늦 갚 덮 엎 밟 넓 얇 떫 굵 맑 밝 붉 긁 옳 끓 꿇 뚫 앓 닳 끊 뽑 쌓 옅 얕 같잖 덥잖 줍잖 아놓 어놓 아먹 어먹 ";
static const char *EUN_W = " 작 죽 담 숨 들 입 놓 식 녹 썩 심 품 접 곱 굽 검 업 남 적 ";
static const char *EUL_T = " 없 있 않 좋 같 많 싶 찮 잊 받 믿 웃 찾 잡 읽 앉 얻 찍 넘 맞 높 깊 낮 잃 맡 겪 벗 씻 묻 걷 닫 붙 맺 늦 갚 볶 묶 씹 닮 싫 끊 끓 앓 쌓 뽑 넣 려놓 어놓 아놓 쳐놓 ";
static const char *EUL_W = " 죽 먹 참 놓 입 ";
static const char *NEUN_T = " 하 되 꾸 히 려 라가 안가 져드 러나 감나 잼나 다루 이루 러내 겨내 겨보 안보 라지 다니 설레 하자 오글거리 어울거리 시키 나오 어오 아오 려오 져오 가오 라오 어주 아주 해주 려주 보여주 와주 춰주 워주 져주 해보 어보 아보 려보 바라보 돌아보 지켜보 영화보 다시보 고보 쳐보 만드 어드 아드 며드 힘드 그라드 "
    " 만나 끝나 생각나 냄새나 짜증나 빛나 일어나 어나 간지나 신나 기억나 소름나 혼나 떠나 지나 겁나 티나 열나 눈물나 느끼 아끼 웃기 남기 즐기 넘기 숨기 안기 챙기 맡기 옮기 벗기 당기 풍기 생기 튀기 새기 쫓기 뜯기 잠기 담기 "
    " 울리 달리 내리 버리 걸리 들리 살리 올리 그리 끌리 날리 흘리 말리 질리 틀리 누리 때리 놀리 알리 돌리 빌리 뜨리 드리 기다리 다스리 열리 풀리 팔리 물리 밀리 갈리 몰리 졸리 지키 일으키 비키 삼키 넘치 미치 망치 지치 펼치 고치 다치 겹치 스치 그치 바치 뭉치 해치 놓치 훔치 외치 합치 끼치 딪치 "
    " 하시 마시 보시 계시 모시 오시 가시 주시 으시 되시 감추 맞추 멈추 춤추 비추 갖추 낮추 들추 늦추 싸우 세우 채우 키우 피우 태우 지우 깨우 치우 외우 비우 메우 나누 거두 보내 지내 끝내 해내 어내 려내 써내 라내 모르 흐르 부르 떠오르 따르 누르 서두르 머무르 저지르 "
    " 보이 돋보이 죽이 쌓이 놓이 모이 움직이 속이 붙이 줄이 끓이 섞이 꺾이 쓰이 녹이 느껴지 떨어지 해지 어지 아지 려지 워지 와지 져지 겨지 터지 빠지 던지 꺼지 퍼지 만지 켜지 따지 번지 살아가 어가 아가 러가 려가 버금가 공감가 나가 올라가 애쓰 힘쓰 불타 돋구 바뀌 사귀 ";
static const char *NEUN_W = " 오 보 드 나누 화나 이기 가리 지 가 쓰 타 띠 뛰 쉬 쥐 세 쏘 꼬 쪼 싸 사 자 까 깨 떼 떠 켜 펴 끄 뜨 크 이르 오르 고르 자르 기르 다르 높이 들이 먹이 가지 재우 ";
static const char *NEUN_N = " 하나 누나 강아지 송아지 돼지 아버지 이미지 메시지 메세지 페이지 까지 ";   /* 는 앞이라도 이름씨 */
static int inL(const char *list, const char *s, size_t n) {   /* " a b c " 안에 낱말 s 가 있나 */
    char k[64]; if (n > 60) return 0; k[0] = ' '; memcpy(k + 1, s, n); k[n + 1] = ' '; k[n + 2] = 0; return strstr(list, k) != NULL;
}
static char **UW; static int NUW, CUW;   /* nup.addWord — 그대로 두는 낱말 */
static int userWord(const char *s, size_t n) { for (int i = 0; i < NUW; i++) if (strlen(UW[i]) == n && !memcmp(UW[i], s, n)) return 1; return 0; }
static int kSyl(const char *s) { return (((unsigned char)s[0] & 15) << 12 | ((unsigned char)s[1] & 63) << 6 | ((unsigned char)s[2] & 63)); }   /* 세 바이트 글자 → 코드 */
static int isSyl(const char *s, size_t n) { if (n < 3 || ((unsigned char)s[n - 3] & 0xF0) != 0xE0) return 0; int c = kSyl(s + n - 3); return c >= 0xAC00 && c <= 0xD7A3; }
static int endsW(const char *s, size_t n, const char *t) { size_t m = strlen(t); return n >= m && !memcmp(s + n - m, t, m); }
static int tailIn(const char *list, const char *s, size_t n, int upto) {   /* 끝의 글자 1 … upto 개가 목록에 있나 */
    for (int k = 1; k <= upto && n >= (size_t)(3 * k) && isSyl(s, n - 3 * (size_t)(k - 1)); k++) if (inL(list, s + n - 3 * k, (size_t)(3 * k))) return 1;
    return 0;
}
/* 받침: 1 있어야 함 · 0 없어야 함 (ㄹ 은 로 앞에 됨) · -1 상관없음 · two = 뒤에 는 · 도 · 만 · 의 가 더 붙을 수 있는 조사 */
static const struct { const char *j; signed char bat, two; } JOSA[] = {{"이에요", 1, 0}, {"입니다", -1, 0}, {"에서", -1, 1}, {"에게", -1, 1}, {"한테", -1, 1}, {"까지", -1, 1}, {"부터", -1, 1}, {"처럼", -1, 1}, {"보다", -1, 1}, {"마저", -1, 0}, {"조차", -1, 0}, {"밖에", -1, 1}, {"께서", -1, 1}, {"으로서", 1, 1}, {"으로써", 1, 1}, {"로서", 0, 1}, {"로써", 0, 1},
    {"이라도", 1, 0}, {"이나", 1, 0}, {"이랑", 1, 1}, {"이다", 1, 0}, {"예요", 0, 0}, {"라도", 0, 0}, {"으로", 1, 1}, {"로", 0, 1}, {"에", -1, 1}, {"은", 1, 0}, {"는", 0, 0}, {"이", 1, 0}, {"가", 0, 0}, {"을", 1, 0}, {"를", 0, 0}, {"의", -1, 0}, {"와", 0, 1}, {"과", 1, 1}, {"도", -1, 0}, {"만", -1, 1}, {"랑", 0, 1}, {NULL, 0, 0}};
static size_t koCut(const char *s, size_t n, int second) {   /* → 줄기의 바이트 수 (떼지 않으면 n) */
    if (inL(KEEP, s, n) || userWord(s, n)) return n;
    for (int i = 0; JOSA[i].j; i++) {
        const char *j = JOSA[i].j; size_t m = strlen(j), r = n - m; if (n <= m || !endsW(s, n, j) || (second && !JOSA[i].two)) continue;
        int syl = isSyl(s, r), bat = syl ? (kSyl(s + r - 3) - 0xAC00) % 28 : -1;
        if (!syl && !((unsigned char)s[r - 1] < 0x80 || r >= 6)) continue;
        if (syl) {
            if (JOSA[i].bat == 1 && (!bat || (!strcmp(j, "으로") && bat == 8))) continue;
            if (JOSA[i].bat == 0 && bat && !(!strncmp(j, "로", 3) && bat == 8)) continue;
            if (r == 3 && !inL(ONE, s, r) && !userWord(s, r)) return n;
        }
        if (userWord(s, r)) return r;
        /* 조사가 아니라 낱말 · 어미의 끝인 것 */
        if (!strcmp(j, "은") && (tailIn(EUN_T, s, r, 2) || inL(EUN_W, s, r))) return n;
        if (!strcmp(j, "을") && ((syl && bat == 20) || tailIn(EUL_T, s, r, 2) || inL(EUL_W, s, r))) return n;   /* 20 = ㅆ (했을 · 있을) */
        if (!strcmp(j, "는") && ((endsW(s, r, "다") && !inL(" 바다 ", s, r)) || (endsW(s, r, "라") && !endsW(s, r, "나라")) || inL(NEUN_W, s, r) || (tailIn(NEUN_T, s, r, 4) && !tailIn(NEUN_N, s, r, 3)))) return n;
        if ((!strcmp(j, "는") || !strcmp(j, "도")) && endsW(s, r, "고") && !tailIn(" 최고 사고 광고 창고 경고 냉장고 재고 금고 ", s, r, 3)) return n;   /* 빼고는 · 말고도 */
        if (!strcmp(j, "가") && (endsW(s, r, "다") || endsW(s, r, "론") || endsW(s, r, "설"))) return n;   /* 하다가 */
        if (!strcmp(j, "만") && (endsW(s, r, "지") || endsW(s, r, "구") || endsW(s, r, "더") || endsW(s, r, "건") || endsW(s, r, "다") || endsW(s, r, "라") || endsW(s, r, "볼") || endsW(s, r, "할") || endsW(s, r, "줄")) && !tailIn(" 이미지 메시지 메세지 아버지 할아버지 까지 ", s, r, 4)) return n;
        if (!strcmp(j, "도") && ((endsW(s, r, "지") && !tailIn(" 이미지 메시지 메세지 아버지 까지 ", s, r, 3)) || endsW(s, r, "정") || endsW(s, r, "완성") || endsW(s, r, "는데") || endsW(s, r, "은데") || endsW(s, r, "인데") || endsW(s, r, "닌데") || endsW(s, r, "한데") || (endsW(s, r, "서") && !endsW(s, r, "에서") && !endsW(s, r, "께서"))
            || (syl && !bat && tailIn(" 어 아 해 봐 줘 와 워 려 져 써 쳐 겨 켜 셔 춰 둬 돼 펴 몰라 골라 올라 달라 잘라 지나 끝나 만나 떠나 어나 흘러 눌러 불러 굴러 그래 무래 ", s, r, 2) && !tailIn(" 영어 단어 국어 언어 용어 본어 상어 이해 오해 피해 올해 방해 손해 시아 리아 피아 ", s, r, 2)))) return n;
        if (!strcmp(j, "라도") && (endsW(s, r, "더") || endsW(s, r, "서") || endsW(s, r, "나"))) return endsW(s, r, "나") && r > 3 ? n - 3 : n;   /* 우리나라도 */
        if (!strcmp(j, "보다") && tailIn(" 아 어 해 나 가 려 여 와 라 러 져 써 알 ", s, r, 1) && r > 3) return n;
        if (!strcmp(j, "로") && (endsW(s, r, "대") || endsW(s, r, "므")) && !tailIn(" 시대 기대 상대 무대 세대 군대 ", s, r, 2)) return n;
        if (!strcmp(j, "이") && (tailIn(" 없 많 같 깊 높 굳 ", s, r, 1) || (endsW(s, r, "쟁") && !tailIn(" 전쟁 논쟁 경쟁 분쟁 투쟁 항쟁 정쟁 ", s, r, 2)) || tailIn(" 놀 맹 챙 뱅 팽 댕 갱 둥 덩 숭 팡 ", s, r, 1))) return n;
        if ((!strcmp(j, "이다") || !strcmp(j, "이나")) && tailIn(" 움직 죽 먹 높 붙 속 줄 들 쌓 놓 섞 꺾 녹 썩 끓 ", s, r, r == 3 ? 1 : 0) + endsW(s, r, "움직")) return n;
        if (!strcmp(j, "랑") && (endsW(s, r, "사") || endsW(s, r, "자"))) return n;
        if (!second && (!strcmp(j, "는") || !strcmp(j, "도") || !strcmp(j, "만") || !strcmp(j, "의") || !strcmp(j, "은"))) return koCut(s, r, 1);   /* 초반에는 → 초반에 → 초반 */
        return r;
    }
    return n;
}
/* 어절의 바탕꼴 → out (UTF-8) · 0 = w 와 같음 (적지 않음) · lang = 그 문장의 말 (L_NO = 모름) */
static int baseOf(const char *w, int lang, char *out, size_t cap) {
    size_t n = strlen(w); if (n + 1 > cap) return 0;
    if (isSyl(w, n)) {   /* 한글로 끝나면 문장의 말과 관계없이 (iPhone이 · 라면을) */
        static const char *PRO[][2] = {{"내가", "나"}, {"제가", "저"}, {"네가", "너"}, {"니가", "너"}, {"누가", "누구"}, {"내게", "나"}, {"제게", "저"}, {"네게", "너"}};
        for (unsigned i = 0; i < sizeof PRO / sizeof *PRO; i++) if (!strcmp(w, PRO[i][0])) { strcpy(out, PRO[i][1]); return 1; }
        size_t m = koCut(w, n, 0); if (m == n) return 0; memcpy(out, w, m); out[m] = 0; return 1;
    }
    char t[256]; size_t k = 0; int ap = -1, na = 0, at = 0;   /* 따옴표를 ' 로 · 작은 글자로 (견주기만) */
    if (n > 200) return 0;
    for (const unsigned char *p = (const unsigned char *)w; *p; ) { U c; int q = sjDec(p, &c); if (c == 0x2019 || c == '\'') { c = '\''; na++; ap = (int)k; at = (int)(p - (const unsigned char *)w) + q; } char e[4]; int z = sjEnc(lowU(c), e); memcpy(t + k, e, (size_t)z); k += (size_t)z; p += q; }
    t[k] = 0; if (na != 1 || ap <= 0) return 0;
    if (lang == L_EN) {   /* 소유격만: wife's → wife (it's · let's 는 줄인 말이라 둠) */
        if (strcmp(t + ap, "'s") || inL(" it's he's she's that's what's there's here's who's where's how's when's why's let's this's everything's nothing's something's one's ", t, k)) return 0;
        size_t cut = (size_t)(w + at - w); do cut--; while (((unsigned char)w[cut] & 0xC0) == 0x80); memcpy(out, w, cut); out[cut] = 0; return 1;
    }
    if (lang == L_FR || lang == L_IT) {   /* l'acteur → acteur */
        t[ap] = 0; if (!t[ap + 1] || !inL(lang == L_FR ? " l d j m t s n c qu jusqu lorsqu puisqu quoiqu " : " l un d c s m t v ci dell all dall nell sull coll quell quest bell sant com dov ", t, (size_t)ap)) return 0;
        strcpy(out, w + at); return 1;
    }
    return 0;
}
/* nup.addWord("고양이, 떡볶이") */
static int addWords(const char *s) {
    int k = 0;
    while (*s) {
        while (*s == ' ' || *s == ',' || *s == '\n' || *s == '\t' || *s == '\r') s++;
        size_t n = strcspn(s, ","); const char *p = s; s += n; while (n && (p[n - 1] == ' ' || p[n - 1] == '\n' || p[n - 1] == '\t' || p[n - 1] == '\r')) n--;
        if (!n) continue; k++; if (userWord(p, n)) continue;
        if (NUW == CUW) { CUW = CUW ? CUW * 2 : 32; UW = realloc(UW, sizeof(char *) * (size_t)CUW); if (!UW) abort(); }
        UW[NUW] = malloc(n + 1); if (!UW[NUW]) abort(); memcpy(UW[NUW], p, n); UW[NUW++][n] = 0;
    }
    return k;
}
