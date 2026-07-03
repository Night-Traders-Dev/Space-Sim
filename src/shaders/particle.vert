#version 450

layout(location = 0) in vec4 inPosition; // w = mass
layout(location = 1) in vec4 inVelocity;

layout(location = 0) out float outMass;
layout(location = 1) out vec3 outVelocity;

layout(push_constant) uniform Constants {
    mat4 viewProj;
} constants;

void main() {
    if (inPosition.w <= 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0); // off-clip space
        gl_PointSize = 0.0;
        return;
    }
    gl_PointSize = clamp(inPosition.w * 0.5, 1.0, 30.0); // Size based on mass, clamped so black holes don't eat the screen
    gl_Position = constants.viewProj * vec4(inPosition.xyz, 1.0);
    outMass = inPosition.w;
    outVelocity = inVelocity.xyz;
}
