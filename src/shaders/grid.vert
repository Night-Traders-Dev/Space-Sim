#version 450

layout(location = 0) out vec2 outUV;

layout(push_constant) uniform Constants {
    mat4 viewProj;
    float mouseX;
    float mouseY;
    float mouseMass;
    float aspect;
    float cx;
    float cy;
    float cz;
} push;

void main() {
    vec2 uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    // Camera-relative grid: size dynamically to always cover the view
    float visibleHeight = 2.0 * push.cz * tan(3.14159265 * 0.25 / 2.0);
    float visibleWidth = visibleHeight * push.aspect;
    float gridSize = max(visibleWidth, visibleHeight) * 3.0;
    vec2 worldPos = (uv * 2.0 - 1.0) * gridSize + vec2(push.cx, push.cy);
    gl_Position = push.viewProj * vec4(worldPos.x, worldPos.y, 0.0, 1.0);
    outUV = worldPos;
}
