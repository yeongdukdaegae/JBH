export function add(a, b) { return a + b; }
export function greet(n) { return "hi " + n; }
export function stats(xs) { return { n: xs.length, sum: xs.reduce((a, b) => a + b, 0) }; }
export function poke(buf) { const f = new Float64Array(buf); f[1] = 42.5; return buf.byteLength; }
function oops() { throw new Error("boom"); }
