// Use python 이 있는 HTML · APK 게임에 jdh build html 이 넣는 Pyodide (runtime/wasm/pyodide_pack.py 가 JBPY_FILES 를 채움)
//   파일 4개 (pyodide.asm.js · pyodide.mjs · pyodide.asm.wasm · python_stdlib.zip) = gzip + base64 → 여기서 풀어 그 자리에서 띄움 (인터넷 없이)
//   JBPY.load() → Pyodide 객체 → JBW.load(…, { py }) (wasm/jbw/ 의 py_boot · py_op · py_put)
const JBPY_FILES = /*__JBPY_FILES__*/;
const JBPY = {
  version: JBPY_FILES.version,
  async load() {
    const gun = async b64 => {
      const bin = atob(b64), u = new Uint8Array(bin.length); for (let i = 0; i < bin.length; i++) u[i] = bin.charCodeAt(i);
      const s = new Blob([u]).stream().pipeThrough(new DecompressionStream('gzip'));
      return new Uint8Array(await new Response(s).arrayBuffer());
    };
    const F = JBPY_FILES, url = (b, t) => URL.createObjectURL(new Blob([b], { type: t }));
    const [asm, mjs, wasm, std] = await Promise.all([gun(F.asm), gun(F.mjs), gun(F.wasm), gun(F.std)]);
    // pyodide.asm.js = 보통 스크립트 (전역 _createPyodideModule) — 먼저 띄워 두면 Pyodide 가 다시 받지 않음
    await new Promise((ok, no) => { const s = document.createElement('script'); s.src = url(asm, 'text/javascript'); s.onload = ok; s.onerror = () => no(new Error('pyodide.asm.js')); document.head.appendChild(s); });
    const mod = await import(url(mjs, 'text/javascript'));
    // pyodide.asm.wasm 은 indexURL + 이름으로 fetch → 그 하나만 넣어 둔 바이트로
    const of = globalThis.fetch;
    globalThis.fetch = (u, o) => String(u).endsWith('pyodide.asm.wasm') ? Promise.resolve(new Response(wasm, { headers: { 'Content-Type': 'application/wasm' } })) : of(u, o);
    try {
      return await mod.loadPyodide({ indexURL: './', stdLibURL: url(std, 'application/zip'), lockFileContents: F.lock, checkAPIVersion: false });
    } finally { globalThis.fetch = of; }
  },
};
