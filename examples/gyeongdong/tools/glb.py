"""작은 .glb 쓰기 — 재질마다 삼각형 묶음 하나 (꼭짓점 · 법선 · 그림 좌표) · 단위 m · 위 = +Y"""
import os, json, struct, numpy as np
def cells(V, N, U):
    """그림 한 장 (uv 0 ~ 1 칸) 의 경계에서 삼각형을 자름 — 엔진은 그림을 되풀이하지 않고 넘친 곳을 끝 색으로 늘림"""
    A = np.concatenate([V, N, U], 1).astype(float).reshape(-1, 3, 8); E = 1e-4
    for ax in (6, 7):
        done = []
        while len(A):
            u = A[:, :, ax]; k = np.floor(u.min(1) + E) + 1; c = u.max(1) > k + E; done.append(A[~c]); A = A[c]; k = k[c]
            if not len(A): break
            s = A[:, :, ax] > k[:, None]; lone = np.where(s.sum(1) == 1, s.argmax(1), (~s).argmax(1)); r = np.arange(len(A)); a, b, d = (A[r, (lone + j) % 3] for j in range(3))
            t = lambda p, q: p + (q - p) * np.clip((k - p[:, ax]) / np.where(np.abs(q[:, ax] - p[:, ax]) < 1e-9, 1e-9, q[:, ax] - p[:, ax]), 0, 1)[:, None]
            p, q = t(a, b), t(a, d); A = np.concatenate([np.stack(x, 1) for x in ((a, p, q), (p, b, d), (p, d, q))]); A = A[np.linalg.norm(np.cross(A[:, 1, :3] - A[:, 0, :3], A[:, 2, :3] - A[:, 0, :3]), axis=1) > 1e-7]
        A = np.concatenate(done) if done else A
    A[:, :, 6:] -= np.floor(A[:, :, 6:].min(1, keepdims=True) + E); A = A.reshape(-1, 8); return A[:, :3], A[:, 3:6], np.clip(A[:, 6:], 0, 1)
class Mesh:
    def __init__(s): s.m = {}; s.mat = {}; s.ext = {}; s.plain = set()
    def mat_(s, name, color, metal=0., rough=.9, tex=None, double=False, alpha=None, nrm=None, rtex=None, glow=0., scale=None, ns=1., plain=False):      # tex · nrm · rtex = 바탕 · 요철 · 거칠기 그림 (png · jpg 바이트 = 모델 안에 담음 · 파일 이름 = 여러 모델이 한 장을 함께 씀) · alpha = 비침 · glow = 스스로 빛남 · scale = 그림 한 장의 크기 m (자리에서 uv 를 저절로 셈)
        s.ext[name] = (nrm, rtex, glow, scale, ns)
        s.plain |= {name} if plain else set(); s.mat[name] = (color, metal, rough, tex, double, alpha); s.m.setdefault(name, [[], [], []]); return name
    def tri(s, mat, v, n=None, uv=None):                 # v: (k*3, 3) 삼각형 목록 · 법선이 없으면 면 법선
        v = np.asarray(v, np.float32).reshape(-1, 3)
        if n is None: a, b, c = v[0::3], v[1::3], v[2::3]; f = np.cross(b - a, c - a); f /= np.maximum(np.linalg.norm(f, axis=1, keepdims=True), 1e-9); n = np.repeat(f, 3, 0)
        sc = s.ext[mat][3]
        if sc and uv is None:                             # 면이 보는 쪽에 따라 펴 바름
            f = np.repeat(np.abs(np.cross(v[1::3] - v[0::3], v[2::3] - v[0::3])), 3, 0); k = f.argmax(1); uv = np.where((k == 1)[:, None], v[:, [0, 2]], np.where((k == 0)[:, None], v[:, [2, 1]], v[:, [0, 1]])) * [1, -1] / sc
            if len(v) % 6 == 0: g = uv.reshape(-1, 6, 2); lo, hi = g.min(1, keepdims=True), g.max(1, keepdims=True); uv = (g - np.where(hi - lo <= 1, lo, np.floor(lo))).reshape(-1, 2)      # 한 장보다 작은 네모는 경계에 걸리지 않게 옮김
        uv = np.zeros((len(v), 2)) if uv is None else uv
        for q, x in zip(s.m[mat], (v, np.asarray(n, np.float32).reshape(-1, 3), np.asarray(uv, np.float32).reshape(-1, 2))): q.append(x)
    def quad(s, mat, a, b, c, d, uv=None):               # 밖에서 볼 때 시계 반대
        t = None if uv is None else np.array([uv[i] for i in (0, 1, 2, 0, 2, 3)]); s.tri(mat, [a, b, c, a, c, d], None, t)
    def box(s, mat, c, sz, skip='', R=None):             # 가운데 · 크기 · 뺄 면 (t b l r f k = 위 아래 x- x+ z+ z-)
        x, y, z = np.array(sz) / 2; P = lambda *q: (np.array(q) if R is None else np.array(R) @ np.array(q)) + np.array(c)
        F = {'t': ((-x, y, z), (x, y, z), (x, y, -z), (-x, y, -z)), 'b': ((-x, -y, -z), (x, -y, -z), (x, -y, z), (-x, -y, z)), 'l': ((-x, -y, -z), (-x, -y, z), (-x, y, z), (-x, y, -z)),
             'r': ((x, -y, z), (x, -y, -z), (x, y, -z), (x, y, z)), 'f': ((-x, -y, z), (x, -y, z), (x, y, z), (-x, y, z)), 'k': ((x, -y, -z), (-x, -y, -z), (-x, y, -z), (x, y, -z))}
        for k, q in F.items():
            if k not in skip: s.quad(mat, *[P(*p) for p in q], uv=None if s.ext[mat][3] else ((0, 1), (1, 1), (1, 0), (0, 0)))
    def rbox(s, mat, c, sz, r=.02, R=None, rot=0.):       # 모서리를 r 만큼 둥글린 상자 (부드러운 법선 · 삼각형 44) · rot = x 축으로 기울임 (도)
        h = np.array(sz, float) / 2; r = min(r, h.min() * .98); q = np.radians(rot); R = np.array([[1, 0, 0], [0, np.cos(q), -np.sin(q)], [0, np.sin(q), np.cos(q)]]) if R is None else np.array(R); V, NN = [], []
        def put(ps):
            p = np.array([a for a, _ in ps]); n = np.array([b for _, b in ps], float); n /= np.linalg.norm(n, axis=1, keepdims=True)
            if np.cross(p[1] - p[0], p[2] - p[0]) @ n.sum(0) < 0: p, n = p[::-1], n[::-1]
            for t in ((0, 1, 2), (0, 2, 3))[:len(p) - 2]: V.extend(p[list(t)]); NN.extend(n[list(t)])
        def pt(g, k): e = np.array(g, float); a = e * (h - r); a[k] = e[k] * h[k]; n = np.zeros(3); n[k] = e[k]; return a, n * .93 + e * .07
        for k in range(3):
            i, j = [x for x in range(3) if x != k]
            for e in (-1, 1):
                def g(a, b): v = [0, 0, 0]; v[k] = e; v[i] = a; v[j] = b; return v
                put([pt(g(a, b), k) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
        for k in range(3):                                # 모서리 12 · 꼭짓점 8
            i, j = [x for x in range(3) if x != k]
            for a in (-1, 1):
                for b in (-1, 1):
                    def g(t): v = [0, 0, 0]; v[i] = a; v[j] = b; v[k] = t; return v
                    put([pt(g(-1), i), pt(g(-1), j), pt(g(1), j), pt(g(1), i)])
        for a in (-1, 1):
            for b in (-1, 1):
                for d in (-1, 1): put([pt((a, b, d), k) for k in range(3)])
        s.tri(mat, np.array(V) @ R.T + np.array(c, float), np.array(NN) @ R.T)
    def cyl(s, mat, a, b, r, n=8, r2=None, cap=True):    # a → b 원기둥 (둥근 법선)
        a, b = np.array(a, float), np.array(b, float); r2 = r if r2 is None else r2; w = (b - a) / np.linalg.norm(b - a); u = np.cross(w, [1, 0, 0] if abs(w[0]) < .9 else [0, 1, 0]); u /= np.linalg.norm(u); v = np.cross(w, u)
        t = np.arange(n + 1) * 2 * np.pi / n; N = np.cos(t)[:, None] * u + np.sin(t)[:, None] * v; A, B = a + N * r, b + N * r2; i = np.arange(n)
        V = np.stack([A[i], A[i + 1], B[i + 1], A[i], B[i + 1], B[i]], 1).reshape(-1, 3); M = np.stack([N[i], N[i + 1], N[i + 1], N[i], N[i + 1], N[i]], 1).reshape(-1, 3); s.tri(mat, V, M)
        if cap:
            for C, c, e in ((A, a, -1), (B, b, 1)): s.tri(mat, np.stack([np.repeat(c[None], n, 0), C[i + (e < 0)], C[i + (e > 0)]], 1).reshape(-1, 3))
    def add(s, o, off=(0, 0, 0), yaw=0.):                # 다른 묶음을 옮겨 붙임
        c, k = np.cos(np.radians(yaw)), np.sin(np.radians(yaw)); R = np.array([[c, 0, k], [0, 1, 0], [-k, 0, c]])
        for m, q in o.m.items():
            if m not in s.mat: s.mat[m] = o.mat[m]; s.ext[m] = o.ext[m]; s.m[m] = [[], [], []]
            for v, n, t in zip(*q): s.m[m][0].append((v @ R.T + np.array(off)).astype(np.float32)); s.m[m][1].append((n @ R.T).astype(np.float32)); s.m[m][2].append(t)
    def save(s, path):
        J = {'asset': {'version': '2.0'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0}], 'meshes': [{'primitives': []}], 'materials': [], 'accessors': [], 'bufferViews': [], 'buffers': []}; B = bytearray(); T = 0; seen = {}
        def view(b, tgt=None):
            while len(B) % 4: B.append(0)
            J['bufferViews'].append({'buffer': 0, 'byteOffset': len(B), 'byteLength': len(b), **({'target': tgt} if tgt else {})}); B.extend(b); return len(J['bufferViews']) - 1
        for m, q in s.m.items():
            if not q[0]: continue
            V, N, U = [np.concatenate(x) for x in q]
            if s.mat[m][3] or s.ext[m][0]: V, N, U = cells(V, N, U)
            K = np.concatenate([V, N, U], 1); K, ix = np.unique(K.round(4), axis=0, return_inverse=True); ix = ix.ravel(); T += len(ix) // 3; col, me, ro, tex, dbl, al = s.mat[m]
            acc = {}
            for nme, d, ty in (('POSITION', K[:, :3], 'VEC3'), ('NORMAL', K[:, 3:6], 'VEC3')) + ((('TEXCOORD_0', K[:, 6:], 'VEC2'),) if tex or s.ext[m][0] else ()):
                d = d.astype('<f4'); J['accessors'].append({'bufferView': view(d.tobytes(), 34962), 'componentType': 5126, 'count': len(d), 'type': ty, **({'min': d.min(0).tolist(), 'max': d.max(0).tolist()} if nme == 'POSITION' else {})}); acc[nme] = len(J['accessors']) - 1
            big = len(K) > 65535; J['accessors'].append({'bufferView': view(ix.astype('<u4' if big else '<u2').tobytes(), 34963), 'componentType': 5125 if big else 5123, 'count': len(ix), 'type': 'SCALAR'})
            h = col.lstrip('#'); lin = [((int(h[i:i + 2], 16) / 255 + .055) / 1.055) ** 2.4 if int(h[i:i + 2], 16) > 10 else int(h[i:i + 2], 16) / 255 / 12.92 for i in (0, 2, 4)]
            M = {'name': m, 'pbrMetallicRoughness': {'baseColorFactor': lin + [1 if al is None else al], 'metallicFactor': me, 'roughnessFactor': ro}, 'doubleSided': dbl}
            if al is not None: M['alphaMode'] = 'BLEND'
            nrm, rtex, glow, _, ns = s.ext[m]
            def tx(tex):
                if tex not in seen:                          # 같은 그림은 한 번만 담음
                    J.setdefault('images', []).append({'uri': os.path.relpath(tex, os.path.dirname(path)).replace(os.sep, '/')} if isinstance(tex, str) else {'bufferView': view(tex), 'mimeType': 'image/png' if tex[:4] == b'\x89PNG' else 'image/jpeg'}); J.setdefault('textures', []).append({'source': len(J['images']) - 1}); seen[tex] = len(J['textures']) - 1
                return seen[tex]
            if tex: M['pbrMetallicRoughness']['baseColorTexture'] = {'index': tx(tex)}
            if nrm: M['normalTexture'] = {'index': tx(nrm), 'scale': ns}
            if rtex: M['pbrMetallicRoughness']['metallicRoughnessTexture'] = {'index': tx(rtex)}
            if rtex and str(rtex).endswith('water_r.png'): M['occlusionTexture'] = {'index': tx(rtex)}      # 물: 하늘이 비치는 몫을 줄임
            if glow:
                M['emissiveFactor'] = lin; M['extensions'] = {'KHR_materials_emissive_strength': {'emissiveStrength': glow}}; J['extensionsUsed'] = ['KHR_materials_emissive_strength']
                if tex: M['emissiveTexture'] = {'index': tx(tex)}
            if m in s.plain: p_ = M.pop('pbrMetallicRoughness'); M.pop('emissiveFactor', None); M['extensions'] = {'KHR_materials_pbrSpecularGlossiness': {'diffuseFactor': p_['baseColorFactor'], **({'diffuseTexture': p_['baseColorTexture']} if tex else {})}}; J['extensionsUsed'] = ['KHR_materials_pbrSpecularGlossiness']      # 하늘 반사 없이 (넓은 풀밭 · 아스팔트가 허옇게 뜨지 않음)
            J['materials'].append(M); J['meshes'][0]['primitives'].append({'attributes': acc, 'indices': len(J['accessors']) - 1, 'material': len(J['materials']) - 1})
        while len(B) % 4: B.append(0)
        J['buffers'] = [{'byteLength': len(B)}]; j = json.dumps(J, separators=(',', ':')).encode(); j += b' ' * (-len(j) % 4)
        open(path, 'wb').write(struct.pack('<III', 0x46546C67, 2, 28 + len(j) + len(B)) + struct.pack('<II', len(j), 0x4E4F534A) + j + struct.pack('<II', len(B), 0x004E4942) + bytes(B)); return T
def both(m, names, keep=False):
    """뒤에서도 보이게 뒷면을 덧붙임 (엔진은 glb 의 doubleSided 를 읽지 않음) · keep = 법선은 그대로 (잎: 앞뒤 밝기가 같게)"""
    for n in names:
        if n not in m.m or not m.m[n][0]: continue
        V, N, U = m.m[n]; ix = lambda a: a.reshape(-1, 3, a.shape[-1])[:, ::-1].reshape(-1, a.shape[-1]); v, q, u = [ix(np.concatenate(k)) for k in (V, N, U)] if U and all(k is not None for k in U) else (ix(np.concatenate(V)), ix(np.concatenate(N)), None)
        V.append(v); N.append(q if keep else -q)
        if u is not None: U.append(u)
def one(m, names, img, name='pal', glow=0., rough=.7):
    """무늬 없는 재질들을 색판 그림 하나 (16 칸 × 16 칸) 의 재질로 합침 → 그리기 한 번   (img = glb 에서 본 그림 자리 · 실제 파일은 images/f_pal.png)"""
    from PIL import Image
    f = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'images', 'f_pal.png'); im = Image.open(f).convert('RGB') if os.path.exists(f) else Image.new('RGB', (128, 128), (255, 255, 255)); seen = [im.getpixel((k % 16 * 8 + 4, k // 16 * 8 + 4)) for k in range(256)]; m.mat_(name, '#ffffff', .05, rough, img, double=True, glow=glow); m.ext[name] = (None, None, glow, None, 1.)
    for n in names:
        if n not in m.m: continue
        V, N, U = m.m.pop(n); h = m.mat.pop(n)[0].lstrip('#'); c = tuple(int(h[i:i + 2], 16) for i in (0, 2, 4)); k = seen.index(c) if c in seen else None
        if k is None: raise SystemExit(f'색판에 없는 색 {h}: tools/8a_fields.py 의 PAL 에 넣을 것')
        for v, nn in zip(V, N): m.m[name][0].append(v); m.m[name][1].append(nn); m.m[name][2].append(np.full((len(v), 2), 0, np.float32) + [(k % 16 + .5) / 16, (k // 16 + .5) / 16])
