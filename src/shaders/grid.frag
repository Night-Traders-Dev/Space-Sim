#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform Constants {
    mat4 viewProj;
    float mouseX;
    float mouseY;
    float mouseMass;
    float aspect;
} push;

void main() {
    vec2 worldPos = inUV * vec2(push.aspect, 1.0) * 20.0;
    
    vec2 mouseWorld = vec2(push.mouseX, push.mouseY);
    vec2 diff = worldPos - mouseWorld;
    float distSq = dot(diff, diff) + 0.1;
    
    // Bending logic based on gravitational pull
    float distortion = 0.0;
    if (abs(push.mouseMass) > 0.1) {
        distortion = sign(push.mouseMass) * (3.0 / distSq); 
    }
    
    vec2 distortedPos = worldPos - normalize(diff) * distortion;
    
    // Generate Grid Pattern
    vec2 grid = fract(distortedPos);
    float line = min(grid.x, grid.y);
    float thickness = 0.05;
    
    float intensity = 1.0 - smoothstep(0.0, thickness, line);
    intensity = max(intensity, 1.0 - smoothstep(0.0, thickness, 1.0 - grid.x));
    intensity = max(intensity, 1.0 - smoothstep(0.0, thickness, 1.0 - grid.y));
    
    // Falloff towards edges
    float alpha = 1.0 - smoothstep(10.0, 20.0, length(worldPos));
    
    vec3 baseColor = mix(vec3(0.0, 0.3, 0.5), vec3(0.8, 0.1, 0.9), clamp(distortion, 0.0, 1.0));
    
    outColor = vec4(baseColor * intensity * alpha, intensity * alpha * 0.5);
}
