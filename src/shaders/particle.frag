#version 450

layout(location = 0) in float inMass;
layout(location = 1) in vec3 inVelocity;

layout(location = 0) out vec4 outColor;

void main() {
    // Make particles circular
    vec2 coord = gl_PointCoord - vec2(0.5);
    if(length(coord) > 0.5) {
        discard;
    }

    // Map velocity to a color
    float speed = length(inVelocity);
    vec3 color = mix(vec3(0.4, 0.7, 1.0), vec3(1.0, 0.3, 0.1), clamp(speed * 0.05, 0.0, 1.0));
    
    // Core of particle is brighter
    float intensity = 1.0 - (length(coord) * 2.0);
    outColor = vec4(color * (intensity + 0.5), 1.0);
}
