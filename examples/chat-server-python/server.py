# 채팅 · 점수판 서버 예제 (Python 3.8+) — server.bat 을 두 번 누르거나 JawBreaker Dev. 의 ▶ · chat-server-jb 와 같은 일 · 같은 게임 (examples/chat-game) 이 접속
#   설정: serverSettings.json (jdh_bridge 의 serve() 가 읽음) · 저장: data/scores.json · data/chat.json
import json, os, threading
import jdh_bridge as jdh

HERE = os.path.dirname(os.path.abspath(__file__)); DATA = os.path.join(HERE, 'data'); os.makedirs(DATA, exist_ok=True)
lock = threading.Lock()   # 접속마다 스레드가 따로 돎 → 같이 쓰는 값은 잠그고

def load(n, d):
    try:
        with open(os.path.join(DATA, n), encoding='utf-8') as f: return json.load(f)
    except (OSError, ValueError): return d

def save(n, v):   # 쓰는 도중 꺼져도 깨지지 않게 (.tmp 에 쓴 뒤 바꿔 넣음)
    p = os.path.join(DATA, n)
    with open(p + '.tmp', 'w', encoding='utf-8') as f: json.dump(v, f, ensure_ascii=False)
    os.replace(p + '.tmp', p)

scores, chat, names = load('scores.json', {}), load('chat.json', []), {}   # names: 연결 (peer) → 이름
def top(n): return sorted(scores.items(), key=lambda kv: -kv[1])[:n]       # [["이름", 점수], …]

b = jdh.serve()
jdh.show_urls(b)

def on_join(name, peer):
    with lock: names[peer] = str(name)
    b.send('history', chat[-20:], peer)              # 들어온 사람에게만 최근 대화
    b.send('chat', '[서버] %s 님이 들어왔습니다' % name)
def on_chat(text, peer):
    with lock:
        line = '%s: %s' % (names.get(peer, '?'), text)
        chat.append(line); del chat[:-200]; save('chat.json', chat)
    b.send('chat', line)
def on_score(v, peer):
    with lock:
        who = names.get(peer)
        if not who or (who in scores and v <= scores[who]): return
        scores[who] = v; save('scores.json', scores)
    b.send('chat', '[서버] %s 님의 새 최고 점수: %s' % (who, v))
b.on('join', on_join); b.on('chat', on_chat); b.on('score', on_score)
def on_close(peer):
    with lock: who = names.pop(peer, None)
    if who: b.send('chat', '[서버] %s 님이 나갔습니다' % who)
b.on_close = on_close
b.expose('top', lambda: top(5))                      # 게임의 zer.ask("srv", "top", [])
b.http('/api/top', lambda req: top(10))              # 브라우저: http://127.0.0.1:7000/api/top
b.run()
