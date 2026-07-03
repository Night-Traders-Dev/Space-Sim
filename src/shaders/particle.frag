#version 450

layout(location = 0) in float inMass;
layout(location = 1) in vec3 inVelocity;

layout(location = 0) out vec4 outColor;

void main() {
    // Make particles circular
    vec2 coord = gl_PointCoord - vec2(0.5);
    float dist = length(coord) * 2.0; // 0 to 1
    if (dist > 1.0) discard;
    
    // Map velocity to a color
    float speed = length(inVelocity);
    vec3 color = mix(vec3(0.4, 0.7, 1.0), vec3(1.0, 0.3, 0.1), clamp(speed * 0.05, 0.0, 1.0));
    
    // Gaussian falloff for soft bloom effect
    float intensity = exp(-dist * dist * 4.0);
    
    // Mix core white with outer color for realistic star look
    vec3 core = vec3(1.0);
    vec3 finalColor = mix(color, core, intensity * 0.8) * intensity * 2.0;
    
    outColor = vec4(finalColor, intensity);
}
