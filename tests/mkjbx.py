# 창 그림 (shots.yml) 용 작은 .jbx — "JBLX" · 개수 · (길이 · 이름 · 크기 · 내용)… · lib.wasm 은 빈 것 (설명서 탭만 봄)
import struct, sys
jdl = '''{
  "jdl": 1,
  "id": "Demo",
  "version": "1.2.0",
  "requires": { "engine": ">=1.6", "libs": [] },
  "permissions": ["draw"],
  "commands": {
    "hello": { "params": ["string"], "doc": { "ko": "이름을 받아 인사를 로그에 찍음" } },
    "box": { "params": ["mat12", "color"] }
  },
  "values": { "count": "int" },
  "native": ["native/Demo.c"]
}
'''
lore = '''# Demo

작은 예제 라이브러리입니다. 이 글은 라이브러리 폴더의 lore.md 입니다.

```
Use Demo call dm;

dm.hello("철수");          // 인사를 디버그 로그에 찍음
dm.box([10, 10], #ff5d8f); // 그 자리에 상자
print(dm.count);           // hello 를 부른 횟수
```
'''
ents = [('jdl.json', jdl), ('lib.wasm', ''), ('doc/lore.md', lore), ('doc/more.md', '## 더 보기\n\n여러 장이 필요하면 doc/ 폴더에 둡니다.\n')]
out = b'JBLX' + struct.pack('<I', len(ents))
for n, t in ents:
    nb, tb = n.encode(), t.encode('utf-8')
    out += struct.pack('<I', len(nb)) + nb + struct.pack('<I', len(tb)) + tb
open(sys.argv[1], 'wb').write(out)
