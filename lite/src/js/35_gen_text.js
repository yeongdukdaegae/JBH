/* ---------- C generator ---------- */
const objTxt = t => (t.id === null ? `obj.${t.prop}` : `obj.${t.id}.${t.k === 'objvar' ? t.name : t.prop}`);
// C 변환에서 DisPlayer · colliders · Canvas 를 쓰면 붙는 화면 런타임 (SDL2 · 글자는 SDL2_ttf)
