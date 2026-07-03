#version 450

layout(location = 0) out vec2 outUV;

void main() {
    // Procedurally generate a full-screen quad using 3 vertices (a large triangle)
    vec2 uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
    outUV = uv * 2.0 - 1.0; // Map from [-1, 1]
}
