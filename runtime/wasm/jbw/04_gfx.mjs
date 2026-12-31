function makeGfx(io, memOf, cstr, alloc) {
  const cv = io.canvas || null,
    doc = typeof document !== 'undefined' ? document : null;
  let gl = null,
    prog,
    vb,
    ib,
    uRes,
    uMod,
    uUse,
    texs = [null],
    W = io.size?.[0] || 1280,
    H = io.size?.[1] || 720,
    CW = W,
    CH = H,
    opened = false,
    ex = null,
    offs = [];
  const BV = new Uint8Array(20 * 65536),
    BI = new Uint16Array(65536 * 3);
  let nv = 0,
    ni = 0,
    bTex = -1,
    bMod = '',
    bBm = 0,
    uBmode,
    uBdT,
    bdS = { t: null, w: 0, h: 0 };
  // glm.setGL: render.c 의 GL 3D 와 같은 셰이더 (GLSL 300 es) — 꼭짓점 40 바이트 (x y z · rgba · u v · 안개 rgba · 세계 x y z)
  const g3 = {
    v2: false,
    prog: null,
    vao: null,
    vb: null,
    U: {},
    an: 0,
    ti: [],
    p2: null,
    U2: {},
    vao2: null,
    rb: [null],
  };
