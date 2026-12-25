// 흑백 — 밝기만 남김 (oje.setShader("shaders/gray.glsl");)
vec3 shader(vec3 color, vec2 uv) {
    float l = dot(color, vec3(0.299, 0.587, 0.114));
    return vec3(l);
}
