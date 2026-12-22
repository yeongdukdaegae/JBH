"""작은 .glb 쓰기 — 재질마다 삼각형 묶음 하나 (꼭짓점 · 법선 · 그림 좌표) · 단위 m · 위 = +Y"""
import json, struct, numpy as np
class Mesh:
    def __init__(s): s.m = {}; s.mat = {}
    def mat_(s, name, color, metal=0., rough=.9, tex=None, double=False, alpha=None):      # tex = 그림 파일 (png · jpg 바이트) · alpha = 비침 (0 ~ 1)
        s.mat[name] = (color, metal, rough, tex, double, alpha); s.m.setdefault(name, [[], [], []]); return name
    def tri(s, mat, v, n=None, uv=None):                 # v: (k*3, 3) 삼각형 목록 · 법선이 없으면 면 법선
        v = np.asarray(v, np.float32).reshape(-1, 3)
        if n is None: a, b, c = v[0::3], v[1::3], v[2::3]; f = np.cross(b - a, c - a); f /= np.maximum(np.linalg.norm(f, axis=1, keepdims=True), 1e-9); n = np.repeat(f, 3, 0)
        uv = np.zeros((len(v), 2)) if uv is None else uv
        for q, x in zip(s.m[mat], (v, np.asarray(n, np.float32).reshape(-1, 3), np.asarray(uv, np.float32).reshape(-1, 2))): q.append(x)
    def quad(s, mat, a, b, c, d, uv=None):               # 밖에서 볼 때 시계 반대
        t = None if uv is None else np.array([uv[i] for i in (0, 1, 2, 0, 2, 3)]); s.tri(mat, [a, b, c, a, c, d], None, t)
    def box(s, mat, c, sz, skip='', R=None):             # 가운데 · 크기 · 뺄 면 (t b l r f k = 위 아래 x- x+ z+ z-)
        x, y, z = np.array(sz) / 2; P = lambda *q: (np.array(q) if R is None else np.array(R) @ np.array(q)) + np.array(c)
        F = {'t': ((-x, y, z), (x, y, z), (x, y, -z), (-x, y, -z)), 'b': ((-x, -y, -z), (x, -y, -z), (x, -y, z), (-x, -y, z)), 'l': ((-x, -y, -z), (-x, -y, z), (-x, y, z), (-x, y, -z)),
             'r': ((x, -y, z), (x, -y, -z), (x, y, -z), (x, y, z)), 'f': ((-x, -y, z), (x, -y, z), (x, y, z), (-x, y, z)), 'k': ((x, -y, -z), (-x, -y, -z), (-x, y, -z), (x, y, -z))}
        for k, q in F.items():
            if k not in skip: s.quad(mat, *[P(*p) for p in q], uv=((0, 1), (1, 1), (1, 0), (0, 0)))
    def cyl(s, mat, a, b, r, n=8, r2=None, cap=True):    # a → b 원기둥 (둥근 법선)
        a, b = np.array(a, float), np.array(b, float); r2 = r if r2 is None else r2; w = (b - a) / np.linalg.norm(b - a); u = np.cross(w, [1, 0, 0] if abs(w[0]) < .9 else [0, 1, 0]); u /= np.linalg.norm(u); v = np.cross(w, u)
        t = np.arange(n + 1) * 2 * np.pi / n; N = np.cos(t)[:, None] * u + np.sin(t)[:, None] * v; A, B = a + N * r, b + N * r2; i = np.arange(n)
        V = np.stack([A[i], A[i + 1], B[i + 1], A[i], B[i + 1], B[i]], 1).reshape(-1, 3); M = np.stack([N[i], N[i + 1], N[i + 1], N[i], N[i + 1], N[i]], 1).reshape(-1, 3); s.tri(mat, V, M)
        if cap:
            for C, c, e in ((A, a, -1), (B, b, 1)): s.tri(mat, np.stack([np.repeat(c[None], n, 0), C[i + (e < 0)], C[i + (e > 0)]], 1).reshape(-1, 3))
    def add(s, o, off=(0, 0, 0), yaw=0.):                # 다른 묶음을 옮겨 붙임
        c, k = np.cos(np.radians(yaw)), np.sin(np.radians(yaw)); R = np.array([[c, 0, k], [0, 1, 0], [-k, 0, c]])
        for m, q in o.m.items():
            if m not in s.mat: s.mat[m] = o.mat[m]; s.m[m] = [[], [], []]
            for v, n, t in zip(*q): s.m[m][0].append((v @ R.T + np.array(off)).astype(np.float32)); s.m[m][1].append((n @ R.T).astype(np.float32)); s.m[m][2].append(t)
    def save(s, path):
        J = {'asset': {'version': '2.0'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0}], 'meshes': [{'primitives': []}], 'materials': [], 'accessors': [], 'bufferViews': [], 'buffers': []}; B = bytearray(); T = 0; seen = {}
        def view(b, tgt=None):
            while len(B) % 4: B.append(0)
            J['bufferViews'].append({'buffer': 0, 'byteOffset': len(B), 'byteLength': len(b), **({'target': tgt} if tgt else {})}); B.extend(b); return len(J['bufferViews']) - 1
        for m, q in s.m.items():
            if not q[0]: continue
            V, N, U = [np.concatenate(x) for x in q]; K = np.concatenate([V, N, U], 1); K, ix = np.unique(K.round(4), axis=0, return_inverse=True); ix = ix.ravel(); T += len(ix) // 3; col, me, ro, tex, dbl, al = s.mat[m]
            acc = {}
            for nme, d, ty in (('POSITION', K[:, :3], 'VEC3'), ('NORMAL', K[:, 3:6], 'VEC3')) + ((('TEXCOORD_0', K[:, 6:], 'VEC2'),) if tex else ()):
                d = d.astype('<f4'); J['accessors'].append({'bufferView': view(d.tobytes(), 34962), 'componentType': 5126, 'count': len(d), 'type': ty, **({'min': d.min(0).tolist(), 'max': d.max(0).tolist()} if nme == 'POSITION' else {})}); acc[nme] = len(J['accessors']) - 1
            big = len(K) > 65535; J['accessors'].append({'bufferView': view(ix.astype('<u4' if big else '<u2').tobytes(), 34963), 'componentType': 5125 if big else 5123, 'count': len(ix), 'type': 'SCALAR'})
            h = col.lstrip('#'); lin = [((int(h[i:i + 2], 16) / 255 + .055) / 1.055) ** 2.4 if int(h[i:i + 2], 16) > 10 else int(h[i:i + 2], 16) / 255 / 12.92 for i in (0, 2, 4)]
            M = {'name': m, 'pbrMetallicRoughness': {'baseColorFactor': lin + [1 if al is None else al], 'metallicFactor': me, 'roughnessFactor': ro}, 'doubleSided': dbl}
            if al is not None: M['alphaMode'] = 'BLEND'
            if tex:
                if tex not in seen:                          # 같은 그림은 한 번만 담음
                    J.setdefault('images', []).append({'bufferView': view(tex), 'mimeType': 'image/png' if tex[:4] == b'\x89PNG' else 'image/jpeg'}); J.setdefault('textures', []).append({'source': len(J['images']) - 1}); seen[tex] = len(J['textures']) - 1
                M['pbrMetallicRoughness']['baseColorTexture'] = {'index': seen[tex]}
            J['materials'].append(M); J['meshes'][0]['primitives'].append({'attributes': acc, 'indices': len(J['accessors']) - 1, 'material': len(J['materials']) - 1})
        while len(B) % 4: B.append(0)
        J['buffers'] = [{'byteLength': len(B)}]; j = json.dumps(J, separators=(',', ':')).encode(); j += b' ' * (-len(j) % 4)
        open(path, 'wb').write(struct.pack('<III', 0x46546C67, 2, 28 + len(j) + len(B)) + struct.pack('<II', len(j), 0x4E4F534A) + j + struct.pack('<II', len(B), 0x004E4942) + bytes(B)); return T
