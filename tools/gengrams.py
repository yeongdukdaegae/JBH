#!/usr/bin/env python3
"""runtime/src/text/lang_table.h 를 만듦 — 라틴 글자 여섯 말을 가리는 글자 조각 표 (nup.lang · nup.mark 의 lang)
쓰는 법: pip install wordfreq==3.1.1 · python3 tools/gengrams.py
말마다 흔한 낱말 1,000 개 · 낱말의 무게 = √빈도 · 앞뒤에 빈칸을 붙인 글자 1 ~ 3 개 조각 · 값 = -log(조각이 나올 몫) × 16
자료는 wordfreq (CC BY-SA 4.0) 라 만든 표도 CC BY-SA 4.0 — 출처는 표 파일의 머리와 NOTICE 에 적음. 엔진의 다른 코드 (Apache 2.0) 와 섞이지 않게 표는 그 파일에만 둠."""
import math, os
from collections import Counter
from wordfreq import top_n_list, word_frequency
L = ['en', 'fr', 'es', 'it', 'de', 'pt']; N = 1000
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'runtime', 'src', 'text', 'lang_table.h')
M = {}
for l in L:
    c = Counter()
    for w in sorted(top_n_list(l, N)):
        w = w.replace('’', "'")
        if not all(('a' <= x <= 'z') or x == "'" or 0xDF <= ord(x) < 0x180 for x in w): continue   # 숫자 · 다른 글자가 든 낱말은 뺌
        f = word_frequency(w, l) ** .5; p = ' ' + w + ' '
        for k in (1, 2, 3):
            for i in range(len(p) - k + 1): c[p[i:i + k]] += f
    M[l] = c
A = sorted(set().union(*M.values())); Z = []; R = {g: [] for g in A}
for l in L:
    t = sum(M[l].values()); a = t / len(A) * .05
    q = lambda v: min(255, round(-math.log((v + a) / (t + a * len(A))) * 16))
    Z.append(q(0))
    for g in A: R[g].append(q(M[l][g]))
key = lambda g: sum((ord(x)) << (10 * i) for i, x in enumerate(g))   # 글자는 모두 0x180 아래 → 10 비트씩
rows = sorted((key(g), R[g]) for g in A)
with open(OUT, 'w', encoding='utf-8', newline='\n') as f:
    f.write('''/* text/lang_table.h — 라틴 글자 여섯 말의 글자 조각 표 (tools/gengrams.py 가 만듦 · 손으로 고치지 않음)
 *
 * 이 파일만 Creative Commons Attribution-ShareAlike 4.0 (CC BY-SA 4.0) 입니다. 엔진의 다른 파일은 Apache License 2.0.
 *   https://creativecommons.org/licenses/by-sa/4.0/
 * 출처: wordfreq 3.1.1 — Robyn Speer · https://github.com/rspeer/wordfreq · https://doi.org/10.5281/zenodo.7199437
 *   wordfreq 의 자료: Google Books Ngrams (http://books.google.com/ngrams) · Leeds Internet Corpus · Wikipedia · ParaCrawl ·
 *   OPUS OpenSubtitles 2018 (http://www.opensubtitles.org/) · SUBTLEX 낱말 목록 (Marc Brysbaert 외 · 무료로 쓸 수 있는 자료 ·
 *   http://crr.ugent.be/programs-data/subtitle-frequencies) · Twitter 의 낱말 통계
 * 바꾼 것: 말마다 흔한 낱말 %d 개의 빈도에서 글자 1 ~ 3 개 조각의 통계를 새로 냄 (낱말과 빈도 자체는 들어 있지 않음).
 *
 * k = 글자 셋 (10 비트씩 · 앞 글자가 아래쪽) · v = 말마다 -log(몫) x 16 */
#define LT_N %d
static const unsigned char LT_NONE[6] = {%s};   /* 표에 없는 조각 */
static const struct { unsigned k; unsigned char v[6]; } LT[LT_N] = {   /* %s */
''' % (N, len(rows), ','.join(map(str, Z)), ' '.join(L)))
    for i in range(0, len(rows), 6): f.write(''.join('{%d,{%s}},' % (k, ','.join(map(str, v))) for k, v in rows[i:i + 6]) + '\n')
    f.write('};\n')
print(len(rows), Z, os.path.getsize(OUT))
