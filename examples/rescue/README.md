# Rescue — 랜섬웨어 피해 파일의 암호화 양상 · 파괴 검사 · 복구

화면은 **JAW**, 판정과 복구는 **파이썬**, 바이트 계산과 암호는 **C** 로 만든 방어용 예제입니다.
원본은 읽기만 하고, 결과는 늘 겹치지 않는 새 폴더에만 씁니다.

## 켜기

```
cd examples/rescue
jdh run .
```

1. 처음이면 「연습 표본 만들기」 → 「검사」 → 「복구」 를 눌러 보세요 (지어낸 파일로만 만듭니다).
2. 표의 줄이나 「암호화 양상」 을 누르면 파일 하나를 자세히 봅니다: 엔트로피 곡선 · 바이트 분포 · 범위 · 방식 · 열쇠 쓰임 · 풀 길.
   줄마다 확신 (확인 · 유력 · 짐작 · 모름) 이 붙습니다. Esc = 목록으로.
3. 「복구」 도중 다시 누르면 오래 걸리는 시각 씨앗 찾기를 건너뜁니다.

화면 없이 쓰려면 (C 컴파일러 필요):

```
python3 rescue.py scan    <폴더>
python3 rescue.py analyze <폴더>                         파일마다 암호화 양상
python3 rescue.py recover <폴더> --out <새 폴더> [--originals 원본폴더] [--keys 키파일] [--memdump 덤프]
python3 rescue.py carve   <디스크 이미지> --out <새 폴더>   지워진 원본 찾기
python3 rescue.py keys    <메모리 덤프>                     AES 키 찾기
```

키 파일은 줄마다 `[알고리즘] 키 [IV]` (16진수 · `base64:…` · `text:…`, `#` 뒤는 설명).

## 키 없이 풀리는 것 · 안 풀리는 것

| 잠근 꼴 | 결과 |
|---|---|
| 되풀이 XOR · 흐름을 넘기지 않은 띄엄띄엄 암호 (Black Basta 2022.11 ~ 2023.12 꼴) | 통계로 풂 — 원래 내용이 압축 자료면 (docx · png · mp4 …) 대개 못 풂 |
| 시각으로 만든 키 (Linux.Encoder.1 · Rhysida 꼴 · 그 밖의 `srand(time)`) | 파일 시각 앞뒤 36 시간을 모두 대입 (`--window`) — 파일 시각이 바뀌었으면 못 찾음 |
| 모든 파일이 같은 키 흐름 (DoNex 꼴) | 온전한 원본 하나가 있으면 그 길이까지 풂 |
| 앞부분 · 띄엄띄엄만 암호화 | 남은 부분에서 글 · PDF 쪽 · ZIP / 오피스 항목을 건짐 |
| 파일마다 안전한 난수 키 + RSA (WannaCry 와 요즘 대부분) | **키 없이는 못 풂** — 암호문을 보관하고 공식 도구를 확인 |
| 0 이나 난수로 덮어쓴 것 · 빈 파일 | 바이트가 없어 못 살림 — 백업 · `carve` |

- 확장자로 아는 머리글 (`%PDF`, `PK`, `SQLite format 3` …) 은 두 곳에 씁니다: 후보 열쇠가 맞는지 가려내기, XOR · 흐름 암호의 앞 몇 바이트를 거꾸로 구하기.
  AES 에서는 머리글을 알아도 열쇠가 나오지 않습니다. 머리글만 새로 붙여 살아나는 것은 앞부분만 망가진 파일뿐입니다.
- RSA 를 깨는 기능은 없습니다. 풀리는 것은 모두 파일 키를 잘못 만든 옆길입니다.
- 난수로 덮어쓴 파괴와 제대로 된 암호문은 바이트로 구별할 수 없습니다.
- '복구됨' 은 압축 CRC 등 내용까지, '복구됨 (겉만 확인)' 은 구조만 맞춰 본 것입니다. 열어서 확인하세요.

## 시험

```
pip install pycryptodome pillow python-docx openpyxl pypdf
python3 tests/rescue_test.py       시나리오별
python3 tests/rescue_blind.py      눈가림: 유명한 꼴로 무작위로 잠그고, 폴더만 준 채 풀어 원본과 바이트로 채점
```

눈가림 시험은 공개 분석에 적힌 **암호화 꼴을 흉내 낸 것**이고 진짜 랜섬웨어 표본으로 시험한 것이 아닙니다.
실제 피해에는 먼저 [No More Ransom](https://www.nomoreransom.org) 과 KISA 보호나라 (118) 를 확인하세요.

참고: [Rhysida 논문](https://arxiv.org/pdf/2402.06440) · [Black Basta Buster (SRLabs)](https://srlabs.de/blog/black-basta-buster-decrypting-files-without-paying-the-ransom) · [Linux.Encoder.1 (Bitdefender)](https://www.bitdefender.com/en-us/blog/labs/linux-ransomware-debut-fails-on-predictable-encryption-key) · [DoNex](https://defion.security/en/research-labs/donex-darkrace-ransomware-decryptor/)
