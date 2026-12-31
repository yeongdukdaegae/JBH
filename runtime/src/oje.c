/* obJector 의 모델 — .obj · .mtl 읽기 · glTF (.gltf · .glb) · STL · PLY · 기본 도형 (구 · 평면) · compound 로 만든 메쉬
 *   그리기 · 오브젝트는 render.c (render3d) · gfx.c (setCube · setModel …) — 이 파일은 모양만 만듦 (SDL 없음 · wasm 도 같음)
 *   Model3: 꼭짓점 (위치) + 부분 (삼각형 · 삼각형마다 UV 3개 · 기본 색 · 텍스쳐 경로) — 부분 k 가 오브젝트 "id_k" */
#include "oje/o1_obj.c" /* 모델 틀 · .obj · .mtl */
#include "oje/o2_gltf.c" /* glTF · GLB */
#include "oje/o3_formats.c" /* .stl · .ply */
#include "oje/o4_shape.c" /* 도형 · 3D 글자 · 부드럽게 */
#include "oje/o5_builtin.c" /* 기본 모델 (나무 · 바위 …) */
