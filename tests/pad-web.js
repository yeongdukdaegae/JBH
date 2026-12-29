// 가짜 게임패드 (브라우저 표준 배치) — pad-main.jb 를 HTML 판으로 시험 (JBW_INIT)
{
  const t0 = performance.now(), B = k => ({ pressed: k > 0, touched: k > 0, value: k });
  navigator.getGamepads = () => {
    const t = performance.now() - t0 - 3000; if (t < 0 || t > 1500) return [null, null, null, null];
    const b = Array.from({ length: 17 }, () => B(0)), on = (a, z) => t >= a && t < z;
    if (on(200, 400) || on(600, 700)) b[0] = B(1);
    if (t >= 800) b[6] = B(1);
    if (t >= 1200) b[9] = B(1);
    return [{ id: 'fake', index: 0, connected: true, mapping: 'standard', buttons: b, axes: t >= 800 ? [1, -1, 0, 0] : [0.05, -0.08, 0, 0],
      vibrationActuator: { playEffect: (n, o) => { console.log('rumble ' + n + ' ' + o.strongMagnitude + ' ' + (o.duration > 150)); return Promise.resolve('complete'); }, reset: () => Promise.resolve() } }, null, null, null];
  };
}
