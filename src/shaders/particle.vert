#version 450

layout(location = 0) in vec4 inPosition; // w = mass
layout(location = 1) in vec4 inVelocity;
layout(location = 2) in vec4 inData;     // x=type, y=seed, z=radius, w=temp

layout(location = 0) out float outMass;
layout(location = 1) out vec3 outVelocity;
layout(location = 2) out vec4 outData;

layout(push_constant) uniform Constants {
    mat4 viewProj;
} constants;

void main() {
    if (inPosition.w <= 0.0) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        gl_PointSize = 0.0;
        return;
    }
    gl_Position = constants.viewProj * vec4(inPosition.xyz, 1.0);
    float pointRadius = inData.z;
    if (inData.x == 5.0) pointRadius = 50.0;
    else if (inData.x == 0.0) pointRadius = max(10.0, inPosition.w * 0.02);
    else if (inData.x == 1.0) pointRadius = max(3.0, inPosition.w * 0.008);
    else if (inData.x == 2.0) pointRadius = max(1.5, inPosition.w * 0.005);
    else pointRadius = max(0.5, inPosition.w * 0.003);
    gl_PointSize = clamp(pointRadius * (50.0 / max(0.1, gl_Position.w)), 1.0, 150.0);
    outMass = inPosition.w;
    outVelocity = inVelocity.xyz;
    outData = inData;
}
