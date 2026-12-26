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
python3 rescue.py recover <폴더> --out <새 폴더> [--originals 원본폴더] [--keys 키파일] [--memdump 덤프] [--pubkey 공개키]
python3 rescue.py carve   <디스크 이미지> --out <새 폴더>   지워진 원본 찾기
python3 rescue.py keys    <메모리 덤프 · hiberfil.sys> [--pubkey 공개키] [--out 새 폴더]   AES 키 · RSA 소수 찾기
python3 rescue.py hiber   <hiberfil.sys> --out <새 파일>        절전 파일을 풀어 날 메모리로
```

키 파일은 줄마다 `[알고리즘] 키 [IV]` (16진수 · `base64:…` · `text:…`, `#` 뒤는 설명).
화면의 키 칸에는 `;` 로 여럿을 넣을 수 있고, 무엇인지는 내용으로 가립니다: 키 파일 · RSA 공개키 (PEM · DER · WannaCry 의 `00000000.pky`) · 메모리 덤프 · 절전 파일 (`hiberfil.sys`).

## 메모리에서 RSA 소수 찾기

랜섬웨어가 파일 키를 RSA 로 잠갔어도, 감염된 컴퓨터를 **재부팅하기 전에** 메모리를 떠 두었다면 개인키의 소수 p 가 남아 있을 수 있습니다
(2017 WannaCry: Windows XP · 7 의 CryptoAPI 가 키를 만든 뒤 소수를 지우지 않음 — wanakiwi · wannakey 가 쓴 약점).

- 공개키 n 을 알면 (공개키 파일 · 또는 덤프 안의 CryptoAPI 키 묶음) 덤프 전체를 4 바이트마다 n 의 절반 길이로 잘라 n 을 나눠 봅니다 (C · 리틀 · 빅 엔디언).
  자리가 어긋난 DER · PEM 개인키도 찾습니다.
- p 를 찾으면 q = n / p 로 개인키를 다시 만들고, WannaCry 파일은 머리의 잠긴 AES 키를 풀어 바로 복호화합니다.
  다른 꼴은 파일 머리 · 꼬리 1 KB 안에서 PKCS#1 v1.5 블록을 찾아 키 · IV 를 꺼내 봅니다 (OAEP 는 아직 안 됨).
- 되살린 개인키는 결과 폴더 `rsa/` 에 PEM 과 `00000000.dky` (WannaCry 자체의 Decrypt 단추가 읽는 꼴) 로 둡니다. 덤프에서 주운 다른 프로그램의 키는 내놓지 않습니다.
- 재부팅했거나 메모리가 다시 쓰였으면 남아 있지 않습니다. 이 기능도 RSA 를 깨는 것이 아닙니다.

## 절전 파일 (hiberfil.sys)

최대 절전 모드로 들어가면 Windows 는 RAM 을 압축해 `hiberfil.sys` 에 씁니다. 덤프를 뜨지 못했어도 이 파일에 키가 남아 있을 수 있습니다.
키 칸에 넣거나 `keys` · `hiber` 명령에 주면 먼저 풀고 (C) 그 결과에서 AES 키 · RSA 소수를 찾습니다.

- XP ~ 7: `\x81\x81xpress` 블록 (Xpress LZ77). 머리 꼴은 Rekall 의 구현으로 확인했습니다.
- 8 ~ 11: 압축 묶음 (Xpress LZ77 · LZ77+Huffman). **묶음 머리 꼴은 공개 분석을 기억으로 옮긴 것이라 확인하지 못했습니다.**
  그래서 머리를 몰라도 되게, Huffman 묶음 앞의 256 바이트 부호 길이 표 (꽉 찬 부호여야 함) 를 파일 전체에서 밀며 찾아 풉니다.
  깨어난 뒤 머리가 지워진 파일도 이 방법으로 남은 묶음을 건집니다.
- 풀린 페이지는 나온 차례로 이어 붙입니다 (원래 물리 주소 차례가 아님) — 키 찾기용이고, Volatility 같은 분석 도구에는 맞지 않습니다.
- 압축 풀기는 MS-XCA 규격대로 짰고, 시험용 압축기 출력을 독립 구현 (dissect.util) 과 대조했습니다. **실제 Windows 가 만든 hiberfil.sys 로는 시험하지 못했습니다.**

## 실제로 당했을 때 순서

1. 네트워크만 끊습니다 (랜선 · Wi-Fi). **끄거나 재부팅하지 않습니다** — 키는 RAM 에만 있습니다.
2. 그 PC 에 이것저것 설치하지 않습니다. 설치가 디스크의 지워진 원본과 RAM 의 키를 덮어씁니다.
3. USB 에 미리 넣어 둔 메모리 수집 도구 (WinPmem · DumpIt · Magnet RAM Capture 등) 로 덤프를 **외장 디스크에** 뜹니다.
   도구가 없으면 최대 절전 (`shutdown /h`, 켜져 있을 때만) 으로 RAM 을 `hiberfil.sys` 에 남기는 방법도 있습니다 — 그 뒤 **그 Windows 로 다시 켜지 마세요** (랜섬웨어가 이어서 돕니다).
4. 디스크를 떼어 다른 깨끗한 PC 에 읽기 전용으로 붙이고, 그 PC 에서 Rescue 를 돌립니다 (원본은 읽기만 함).

Rescue 는 피해 PC 에 미리 깔아 둘 필요가 없고, 분석용 PC 에 깔아 두면 됩니다. 미리 준비할 것은 메모리 수집 도구를 넣은 USB 와 백업입니다.

## 키 없이 풀리는 것 · 안 풀리는 것

| 잠근 꼴 | 결과 |
|---|---|
| 되풀이 XOR · 흐름을 넘기지 않은 띄엄띄엄 암호 (Black Basta 2022.11 ~ 2023.12 꼴) | 통계로 풂 — 원래 내용이 압축 자료면 (docx · png · mp4 …) 대개 못 풂 |
| 시각으로 만든 키 (Linux.Encoder.1 · Rhysida 꼴 · 그 밖의 `srand(time)`) | 파일 시각 앞뒤 36 시간을 모두 대입 (`--window`) — 파일 시각이 바뀌었으면 못 찾음 |
| 모든 파일이 같은 키 흐름 (DoNex 꼴) | 온전한 원본 하나가 있으면 그 길이까지 풂 |
| 앞부분 · 띄엄띄엄만 암호화 | 남은 부분에서 글 · PDF 쪽 · ZIP / 오피스 항목을 건짐 |
| 파일마다 안전한 난수 키 + RSA (WannaCry 와 요즘 대부분) | **키 없이는 못 풂** — 재부팅 전 메모리 덤프가 있으면 RSA 소수 찾기 · 없으면 암호문을 보관하고 공식 도구를 확인 |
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
