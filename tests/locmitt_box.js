// Locmitt 코드 교환 시험용 상자 — 두 게임이 코드를 주고받는 곳 (실제로는 사람이 메신저 등으로 복사 · 붙여넣기)
//   node tests/locmitt_box.js [포트=7099] · put(키, 값) · get(키) → 값 ("" = 아직)
const jdh = require('../sdk/bridge/jdh_bridge.js');
const b = jdh.serve({ port: +(process.argv[2] || 7099) }); const box = new Map();
b.expose('put', (k, v) => { box.set(k, v); return 1; });
b.expose('get', k => box.get(k) || '');
