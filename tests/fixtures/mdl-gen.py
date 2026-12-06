# obJector 모델 형식 시험 파일을 만듦 (0.9.6a · CI 의 ModelGame) — python3 tests/fixtures/mdl-gen.py
#   mdl-box.gltf + mdl-box.bin (+ data: 버퍼) · mdl-tex.glb (안에 든 PNG) · mdl-cube.stl (바이너리 · "solid" 로 시작) · mdl-tri.ply (ascii · 꼭짓점 색)
import base64, json, os, struct, zlib

D = os.path.dirname(os.path.abspath(__file__))

def png(w, h, rgb):
    raw = b''.join(b'\x00' + bytes(rgb) * w for _ in range(h))
    def ch(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    return b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw)) + ch(b'IEND', b'')

def f32(*v): return struct.pack('<%df' % len(v), *v)
def pad4(b): return b + b'\x00' * (-len(b) % 4)
def s2l(s): return ((s + 0.055) / 1.055) ** 2.4   # sRGB → 선형 (glTF 색)

# ---- mdl-box.gltf: 마디 (이동 → 크기 · matrix) · 재질 3 · 삼각형 (ushort 번호) · 띠 · 부채 (data: 버퍼 · UV)
quad = f32(-0.5, -0.5, 0, 0.5, -0.5, 0, 0.5, 0.5, 0, -0.5, 0.5, 0)          # 48 바이트
idx = struct.pack('<6H', 0, 1, 2, 0, 2, 3)                                   # 12 바이트
strip = f32(-0.5, -0.5, 0.1, 0.5, -0.5, 0.1, -0.5, 0.5, 0.1, 0.5, 0.5, 0.1)  # 48 바이트
binb = quad + idx + strip
open(os.path.join(D, 'mdl-box.bin'), 'wb').write(binb)
fan = f32(0, 0, 0.2, 0.5, 0, 0.2, 0, 0.5, 0.2, -0.5, 0, 0.2, 0, -0.5, 0.2) + f32(0.5, 0.5, 1, 0.5, 0.5, 0, 0, 0.5, 0.5, 1)   # 위치 5 + UV 5
g = {
    'asset': {'version': '2.0', 'generator': 'mdl-gen.py'},
    'scene': 0, 'scenes': [{'nodes': [0]}],
    'nodes': [
        {'translation': [0, -1, 0], 'children': [1, 2]},
        {'scale': [2, 2, 2], 'mesh': 0},
        {'matrix': [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 2, 0, 1], 'mesh': 1},
    ],
    'meshes': [
        {'primitives': [
            {'attributes': {'POSITION': 0}, 'indices': 1, 'material': 0},
            {'attributes': {'POSITION': 2}, 'mode': 5, 'material': 1},
        ]},
        {'primitives': [{'attributes': {'POSITION': 3, 'TEXCOORD_0': 4}, 'mode': 6, 'material': 2}, {'attributes': {'POSITION': 3}, 'mode': 1}]},
    ],
    'materials': [
        {'pbrMetallicRoughness': {'baseColorFactor': [1, 0, 0, 1]}},
        {'pbrMetallicRoughness': {'baseColorFactor': [s2l(128 / 255), s2l(128 / 255), 1, 1]}},
        {'pbrMetallicRoughness': {'baseColorFactor': [1, 1, 0, 1]}},
    ],
    'buffers': [
        {'uri': 'mdl-box.bin', 'byteLength': len(binb)},
        {'uri': 'data:application/octet-stream;base64,' + base64.b64encode(fan).decode(), 'byteLength': len(fan)},
    ],
    'bufferViews': [
        {'buffer': 0, 'byteOffset': 0, 'byteLength': 48},
        {'buffer': 0, 'byteOffset': 48, 'byteLength': 12},
        {'buffer': 0, 'byteOffset': 60, 'byteLength': 48},
        {'buffer': 1, 'byteOffset': 0, 'byteLength': 60},
        {'buffer': 1, 'byteOffset': 60, 'byteLength': 40},
    ],
    'accessors': [
        {'bufferView': 0, 'componentType': 5126, 'count': 4, 'type': 'VEC3', 'min': [-0.5, -0.5, 0], 'max': [0.5, 0.5, 0]},
        {'bufferView': 1, 'componentType': 5123, 'count': 6, 'type': 'SCALAR'},
        {'bufferView': 2, 'componentType': 5126, 'count': 4, 'type': 'VEC3', 'min': [-0.5, -0.5, 0.1], 'max': [0.5, 0.5, 0.1]},
        {'bufferView': 3, 'componentType': 5126, 'count': 5, 'type': 'VEC3', 'min': [-0.5, -0.5, 0.2], 'max': [0.5, 0.5, 0.2]},
        {'bufferView': 4, 'componentType': 5126, 'count': 5, 'type': 'VEC2'},
    ],
}
open(os.path.join(D, 'mdl-box.gltf'), 'w', newline='\n').write(json.dumps(g, indent=1) + '\n')

# ---- mdl-tex.glb: 사각형 (ubyte 번호 · UV) · baseColorTexture = glb 안의 초록 PNG
img = png(4, 4, (0, 255, 0))
pos = f32(-0.5, -0.5, 0, 0.5, -0.5, 0, 0.5, 0.5, 0, -0.5, 0.5, 0)
uv = f32(0, 1, 1, 1, 1, 0, 0, 0)
ib = struct.pack('<6B', 0, 1, 2, 0, 2, 3)
binc = pad4(pos) + pad4(uv) + pad4(ib)
o_uv, o_ib, o_img = 48, 80, 80 + 8
binc += pad4(img)
t = {
    'asset': {'version': '2.0'}, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0}],
    'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'TEXCOORD_0': 1}, 'indices': 2, 'material': 0}]}],
    'materials': [{'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}}}],
    'textures': [{'source': 0, 'sampler': 0}], 'samplers': [{}],
    'images': [{'bufferView': 3, 'mimeType': 'image/png'}],
    'buffers': [{'byteLength': len(binc)}],
    'bufferViews': [{'buffer': 0, 'byteOffset': 0, 'byteLength': 48}, {'buffer': 0, 'byteOffset': o_uv, 'byteLength': 32},
                    {'buffer': 0, 'byteOffset': o_ib, 'byteLength': 6}, {'buffer': 0, 'byteOffset': o_img, 'byteLength': len(img)}],
    'accessors': [{'bufferView': 0, 'componentType': 5126, 'count': 4, 'type': 'VEC3', 'min': [-0.5, -0.5, 0], 'max': [0.5, 0.5, 0]},
                  {'bufferView': 1, 'componentType': 5126, 'count': 4, 'type': 'VEC2'},
                  {'bufferView': 2, 'componentType': 5121, 'count': 6, 'type': 'SCALAR'}],
}
js = json.dumps(t, separators=(',', ':')).encode()
js += b' ' * (-len(js) % 4)
glb = struct.pack('<4sII', b'glTF', 2, 12 + 8 + len(js) + 8 + len(binc)) + struct.pack('<I4s', len(js), b'JSON') + js + struct.pack('<I4s', len(binc), b'BIN\x00') + binc
open(os.path.join(D, 'mdl-tex.glb'), 'wb').write(glb)

# ---- mdl-cube.stl: 바이너리 정육면체 (삼각형 12 · 꼭짓점 8 로 합쳐짐) · 머리가 "solid" 로 시작 (크기로 가림)
C = [(x, y, z) for x in (-0.5, 0.5) for y in (-0.5, 0.5) for z in (-0.5, 0.5)]
F = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
tris = [t for a, b, c, d in F for t in ((a, b, c), (a, c, d))]
stl = b'solid cube (binary)'.ljust(80, b' ') + struct.pack('<I', len(tris))
for tr in tris: stl += f32(0, 0, 0) + b''.join(f32(*C[i]) for i in tr) + b'\x00\x00'
open(os.path.join(D, 'mdl-cube.stl'), 'wb').write(stl)

# ---- mdl-tri.ply: ascii · 꼭짓점 5 (색 · 평균 = #800080) · 면 = 사각형 하나 + 삼각형 하나 (삼각형 3)
ply = '''ply
format ascii 1.0
comment mdl-gen.py
element vertex 5
property float x
property float y
property float z
property uchar red
property uchar green
property uchar blue
element face 2
property list uchar int vertex_indices
end_header
-0.5 -0.5 0 255 0 0
0.5 -0.5 0 0 0 255
0.5 0.5 0 255 0 0
-0.5 0.5 0 0 0 255
0 1 0 128 0 128
4 0 1 2 3
3 3 2 4
'''
open(os.path.join(D, 'mdl-tri.ply'), 'w', newline='\n').write(ply)
print('ok', len(binb), len(fan), len(glb), len(stl))
