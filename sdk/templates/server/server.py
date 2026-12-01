# 서버 — server.bat 을 두 번 누르면 python 으로 이 파일이 돕니다 (Python 3.8+ · 끝내려면 Ctrl+C)
# 게임 (HTML · APK · EXE) 은 같은 코드로 접속합니다 — 주소는 서버를 켜면 이 창에 나옵니다:
#   zer.connect("srv", "ws://192.168.0.5:7000");
# 값: 게임의 int · float → 숫자 · string → str · list · compound → list · bit → 1/0
#     돌려줄 때 True/False → 1/0 · None → 0 · dict → [["이름", 값], …] (게임에서 c["이름"]) · 예외 → 게임의 그 줄 오류
import jdh_bridge as jdh
b = jdh.serve()   # serverSettings.json 대로 (port · host · maxPacket · perSec · maxClients · pfx 는 node 만 · upnp = 공유기 포트 자동 열기)
jdh.show_urls(b)

# ① 게임의 zer.ask("srv", "함수", [인자…]) as ("v") — return 한 값이 v 에 들어감
b.expose('add', lambda a, c: a + c)                       # zer.ask("srv", "add", [3, 4]) → 7
b.expose('upper', lambda s: str(s).upper())               # ["abc"] → "ABC"
def stats(*n): return [sum(n), max(n), round(sum(n) / len(n), 2)]
b.expose('stats', stats)                                  # [3, 4, 5] → [12, 5, 4]

# ② 게임의 zer.emit("srv", "알림", 값) — 보낸 게임에만 send(이름, 값, peer) · 모두에게 send(이름, 값) → 게임의 zer.receive
def on_move(v, peer):                                     # [10, 20] → 보낸 게임에 ["moved", [20, 40]]
    x, y = v
    b.send('moved', [x * 2, y * 2], peer)
b.on('move', on_move)
b.on('chat', lambda v, peer: b.send('chat', '[알림] ' + str(v)))   # 모두에게

# ③ HTTP (브라우저 · curl · 다른 프로그램): http://주소:7000/api/hello?name=lee → JSON (str 은 text · 누구나 읽게 CORS *)
b.http('/api/hello', lambda req: {'hello': req['query'].get('name', 'world'), 'method': req['method'], 'body': req['body']})
b.run()
