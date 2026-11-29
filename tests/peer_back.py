# 시험용 Python 백엔드 (sdk/bridge/jdh_bridge.py) — python tests/peer_back.py [포트]  ·  --stdio 면 표준 입출력
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sdk', 'bridge'))
import jdh_bridge as jdh
b = jdh.stdio() if '--stdio' in sys.argv else jdh.serve(port=int(sys.argv[1]) if len(sys.argv) > 1 else 7011)
b.expose('score', lambda a, c: a * c)
b.expose('greet', lambda n: 'hi ' + n)
b.expose('pair', lambda x: [x, 'x' + str(x)])
def fail(): raise RuntimeError('일부러 실패')
b.expose('fail', fail)
b.on('hit', lambda v, peer: b.send('boom', v[0] + v[1], peer))
if '--stdio' not in sys.argv: print('peer_back ready', flush=True)
b.run()
