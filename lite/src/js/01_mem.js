/*CORE-START*/
// data: 주소 → ArrayBuffer — fetch 를 쓰지 않고 직접 풂 (미리보기 · 샌드박스처럼 fetch(data:) 가 막힌 곳에서도 소리 · 글꼴을 읽게)
function jbDataBuf(u) {
  u = String(u || '');
  const m = /^data:[^,]*?(;base64)?,/i.exec(u);
  if (!m) return fetch(u).then(r => r.arrayBuffer());
  return new Promise((ok, no) => {
    try {
      const body = u.slice(m[0].length);
      if (!m[1]) {
        ok(new TextEncoder().encode(decodeURIComponent(body)).buffer);
        return;
      }
      const bin = atob(body),
        n = bin.length,
        a = new Uint8Array(n);
      for (let k = 0; k < n; k++) a[k] = bin.charCodeAt(k);
      ok(a.buffer);
    } catch (e) {
      no(e);
    }
  });
}

/* ===================== 램 한도 (☰ → 설정 → 램) ===================== */
// 실행 중에 풀어 둔 것 (이미지 · 소리 · 타일맵 레이어 · 글자/색을 입힌 그림) 의 크기를 세고, 한도를 넘으면 가장 오래 안 쓴 것부터 비움
//   · 비운 것은 다시 쓰일 때 다시 읽음(그림) · 지금 화면에 그리는 것 · 재생 중인 소리는 남김
//   · 크기는 풀린 크기로 어림 (그림 = 가로 × 세로 × 4 · 소리 = 샘플 × 채널 × 4)
const JBMEM = (() => {
  const MB = 1048576,
    WR = typeof WeakRef === 'function' ? WeakRef : null,
    items = new Set();
  let used = 0,
    limit = 0,
    cfg = 'auto',
    note = null,
    told = 0,
    failAt = 0,
    failN = 0,
    sweepAt = 0,
    inP = false,
    timer = 0;
  const fmt = b => (b >= 1024 * MB ? +(b / 1024 / MB).toFixed(1) + ' GB' : Math.round(b / MB) + ' MB');
  const over = () => limit > 0 && used > limit;
  const out = it => {
    // 비움
    M.drop(it);
    try {
      if (it.ref) {
        const o = it.ref.deref();
        if (o) it.free(o);
      } else it.free();
    } catch (e) {}
  };
  const tick = () => {
    timer = 0;
    if (over()) M.trim();
  }; // 그리기 사이 (멈춰 있는 화면에서도 비우게)
  const M = {
    n: 1, // 그리기 프레임 번호 — 쓸 때마다 item.t = JBMEM.n (최근에 쓴 순서)
    fmt,
    // free: 비우는 법 (없으면 세기만 · 비우지 않음) · opt.owner: 주인 (약한 참조 — 주인이 사라지면 같이 빠짐 · free(주인) 으로 부름)
    // opt.pin(): true 면 지금은 못 비움 · opt.tmp: 다시 만들기 쉬운 것 (오래 안 쓰면 한도와 상관없이 비움)
    add(bytes, free, opt) {
      const it = { b: bytes, t: M.n, free: free || null, pin: null, tmp: false, ref: null, on: true };
      if (opt) {
        it.pin = opt.pin || null;
        it.tmp = !!opt.tmp;
        if (opt.owner) it.ref = WR ? new WR(opt.owner) : { deref: () => opt.owner };
      }
      items.add(it);
      used += bytes;
      if (over() && M.n >= failAt) M.trim(it);
      return it;
    },
    // 주인에 딸린 그림 (글자 · 색을 입힌 그림): 이미 세고 있으면 크기만 고침
    own(it, bytes, owner, free) {
      if (it && it.on) {
        used += bytes - it.b;
        it.b = bytes;
        it.t = M.n;
        if (over() && M.n >= failAt) M.trim(it);
        return it;
      }
      return M.add(bytes, free, { owner, tmp: true });
    },
    drop(it) {
      if (it && it.on) {
        it.on = false;
        items.delete(it);
        used -= it.b;
      }
    }, // 세는 것에서만 뺌
    trim(keep) {
      if (!over()) return;
      // 남기는 것: 마지막으로 그린 프레임에 쓴 것 (그리는 중이면 지난 프레임에 쓴 것도 — 아직 차례가 안 왔을 수 있음) · 재생 중인 소리
      const goal = limit * 0.9,
        floor = inP ? M.n - 1 : M.n,
        list = []; // 한 번 비울 때 한도의 90% 까지 (프레임마다 조금씩 비우지 않게)
      for (const it of items) {
        if (it.ref && !it.ref.deref()) {
          M.drop(it);
          continue;
        } // 주인이 사라짐
        if (it !== keep && it.free && (it.pin ? !it.pin() : it.t < floor)) list.push(it);
      }
      list.sort((a, b) => a.t - b.t);
      let k = 0;
      for (const it of list) {
        if (used <= goal) break;
        out(it);
        k++;
      }
      if (k && !(told & 1)) {
        told |= 1;
        if (note) note(`🧹 램 한도 ${fmt(limit)} 를 넘어 오래 안 쓴 캐시를 비웠습니다 (다시 쓰일 때 다시 읽음)`);
      }
      if (used > limit) {
        // 지금 쓰는 것만으로 넘침 — 30 프레임 뒤에 다시 봄
        failAt = M.n + 30;
        if (!inP && ++failN >= 2 && !(told & 2)) {
          told |= 2;
          if (note)
            note(
              `⚠ 지금 쓰는 것만으로 램 한도 ${fmt(limit)} 를 넘습니다 (${fmt(used)} 사용 중) — ☰ → 설정에서 램 한도를 올리십시오`,
            );
        }
      } else {
        failN = 0;
        failAt = 0;
      }
    },
    frame() {
      // 그리기 시작 (disUI.paint)
      M.n++;
      inP = true;
      if (over() && M.n >= failAt) M.trim();
      if (M.n >= sweepAt) {
        // 가끔: 주인이 사라진 것은 빼고 · 600 프레임 넘게 안 쓴 글자/색 그림은 비움
        sweepAt = M.n + 120;
        for (const it of items) {
          if (it.ref && !it.ref.deref()) M.drop(it);
          else if (it.tmp && it.free && it.t < M.n - 600) out(it);
        }
      }
    },
    end() {
      inP = false;
      if (over() && !timer) timer = setTimeout(tick, 250);
    }, // 그리기 끝 — 아직 넘쳐 있으면 조금 뒤에 이번에 안 그린 것을 비움
    // 한도: 'auto' (기기에 맞춤) · MB 수 · 0 = 무제한
    set(v) {
      cfg = v === 'auto' ? 'auto' : Math.max(0, +v || 0);
      limit = (cfg === 'auto' ? M.auto() : cfg) * MB;
      failAt = 0;
      failN = 0;
      told &= ~2;
      if (over()) M.trim();
    },
    auto() {
      // 기기 램의 1/4 (256 MB ~ 2 GB) · 기기 램을 알 수 없으면 휴대폰 512 MB · 그 밖 1 GB
      const dm = (typeof navigator !== 'undefined' && +navigator.deviceMemory) || 0;
      const mb = dm
        ? dm * 256
        : typeof matchMedia === 'function' && matchMedia('(pointer:coarse)').matches
          ? 512
          : 1024;
      return Math.min(2048, Math.max(256, Math.round(mb)));
    },
    reset(fn) {
      for (const it of items) it.on = false;
      items.clear();
      used = 0;
      note = fn || null;
      told = 0;
      failAt = 0;
      failN = 0;
    }, // 새 실행
    stat() {
      return { used, limit, cfg, n: items.size };
    },
  };
  M.set('auto');
  return M;
})();

