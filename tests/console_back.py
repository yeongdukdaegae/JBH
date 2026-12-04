# 서버 콘솔 시험용 python 서버 (tests/console_test.js 가 띄움) — console-main.jb 와 같은 줄을 찍음
import json, os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sdk', 'bridge'))
import jdh_bridge as jdh
b = jdh.serve(port=7470, use_settings=False)
def login(v, peer):
    b.set_id(peer, v); print('login %s id %s' % (v, peer.id), flush=True); b.send('welcome', v, peer)
b.on('login', login)
b.on('kickme', lambda v, peer: b.kick(peer))
def con(line):
    print('console ' + line, flush=True)
    if line == 'code ban carl': b.ban_id('carl')
    if line == 'code unban carl': b.unban('carl')
    if line == 'count': print('bans ' + json.dumps(b.bans()), flush=True); print('clients %d' % len(b.peers), flush=True)
    if line == 'quit': print('console done', flush=True); os._exit(0)
b.console(con)
b.run()
