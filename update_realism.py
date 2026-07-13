import re

# Update particle.frag for Doppler Shift
frag_code = """#version 450
layout(location = 0) in float inMass;
layout(location = 1) in vec3 inVelocity;
layout(location = 0) out vec4 outColor;
void main() {
    vec2 coord = gl_PointCoord - vec2(0.5);
    float dist = length(coord) * 2.0;
    if (dist > 1.0) discard;
    
    // Doppler Shift based on Z-velocity (simple approximation)
    // Positive Z velocity = moving towards = Blueshift
    // Negative Z velocity = moving away = Redshift
    float radialVel = inVelocity.z; 
    float shift = clamp(radialVel * 0.05, -1.0, 1.0);
    
    // Base color depending on mass
    vec3 baseColor;
    if (inMass > 5000.0) baseColor = vec3(1.0, 1.0, 1.0); // Black hole accretion / core
    else if (inMass > 50.0) baseColor = vec3(0.5, 0.8, 1.0); // Massive star
    else if (inMass < 0.5) baseColor = vec3(0.8, 0.2, 0.8); // SPH Gas / Nebula
    else baseColor = vec3(1.0, 0.9, 0.6); // Normal star
    
    // Apply Doppler
    vec3 shiftedColor = mix(vec3(1.0, 0.1, 0.1), vec3(0.1, 0.3, 1.0), shift * 0.5 + 0.5);
    vec3 color = mix(baseColor, shiftedColor, 0.5);
    
    float intensity = exp(-dist * dist * 4.0);
    vec3 finalColor = mix(color, vec3(1.0), intensity * 0.8) * intensity * 2.0;
    
    outColor = vec4(finalColor, intensity);
}
"""
with open('src/shaders/particle.frag', 'w') as f: f.write(frag_code)


# Update particle_bh.comp for Realism
bh_code = """#version 450
layout(local_size_x = 256) in;
struct Particle { vec4 pos; vec4 vel; }; // pos.w = mass, vel.w = age/fuel
struct Node { vec4 com; int children[8]; int parent; int particleCount; int particleIndex; int ready; };
layout(std140, binding = 0) buffer Particles { Particle p[]; };
layout(std430, binding = 1) buffer Nodes { Node n[]; };
layout(std430, binding = 2) buffer Counter { int nodeCount; };
layout(push_constant) uniform Constants {
    float dt; float gravity; float damping; uint particleCount;
    float mouseX; float mouseY; float mouseMass; uint padding;
} constants;

// Simple random generator
float rand(vec2 co){ return fract(sin(dot(co, vec2(12.9898, 78.233))) * 43758.5453); }

void main() {
    uint idx = gl_GlobalInvocationID.x;
    if (idx >= constants.particleCount) return;
    vec4 pos = p[idx].pos;
    if (pos.w <= 0.0) return;
    
    vec4 vel = p[idx].vel;
    
    // Star Life Cycle initialization
    if (vel.w == 0.0 && pos.w > 0.5 && pos.w < 5000.0) {
        vel.w = 100.0 + rand(pos.xy) * 100.0; // Random fuel lifespan
    }

    vec3 acceleration = vec3(0.0);
    float pressureForce = 0.0;
    
    // Mouse Interaction
    if (constants.mouseMass > 0.0) {
        vec3 mousePos = vec3(constants.mouseX, constants.mouseY, 0.0);
        vec3 diff = mousePos - pos.xyz;
        float distSq = dot(diff, diff) + 0.5;
        acceleration += normalize(diff) * ((constants.gravity * constants.mouseMass) / distSq);
    }
    
    int limit = min(nodeCount, 1500); // Expanded fake BH traversal
    bool insideRoche = false;
    vec3 rocheCenter = vec3(0.0);

    for(int i=0; i<limit; i++) {
        if (n[i].particleCount == 1 && n[i].particleIndex != idx && n[i].particleIndex != -1) {
            vec4 otherPos = n[i].com;
            if (otherPos.w > 0.0) {
                vec3 diff = otherPos.xyz - pos.xyz;
                float distSq = dot(diff, diff) + 2.0;
                
                if (distSq > 2.0001) {
                    float dist = sqrt(distSq);
                    float force = (constants.gravity * otherPos.w) / distSq;
                    
                    // 5. General Relativity (1/r^4 term for intense fields)
                    // F = G*m1*m2/r^2 + 3*G*m1*m2*L^2 / (c^2 r^4). We approximate it:
                    if (otherPos.w > 1000.0) {
                        float grFactor = (otherPos.w * 0.1) / (distSq * distSq + 1.0);
                        force += force * grFactor;
                    }
                    
                    acceleration += normalize(diff) * force;
                    
                    // 2. SPH Gas / Nebulas (Repulsion for small masses)
                    if (pos.w < 0.5 && otherPos.w < 0.5 && distSq < 10.0) {
                        float pressure = 5.0 / (distSq * distSq);
                        acceleration -= normalize(diff) * pressure;
                    }

                    // 1. Roche Limit & Ring Systems
                    // If we are a small body near a supermassive body
                    if (pos.w < 10.0 && otherPos.w > 5000.0) {
                        float rocheLimit = 2.44 * pow(otherPos.w / pos.w, 0.333); // Approximation
                        if (dist < rocheLimit) {
                            insideRoche = true;
                            rocheCenter = otherPos.xyz;
                        }
                    }
                }
            }
        }
    }
    
    // Handle Roche Limit fragmentation (just turn it into gas)
    if (insideRoche) {
        pos.w = 0.2; // Become gas
        vel.xyz += normalize(pos.xyz - rocheCenter) * 5.0; // Break apart radially
    }

    // 4. Star Life Cycles & Supernovas
    if (pos.w > 50.0 && pos.w < 5000.0) {
        vel.w -= constants.dt; // Burn fuel
        if (vel.w < 0.0) {
            // Supernova!
            pos.w = 10000.0; // Becomes a black hole
            // We can't easily push others from here, but we will emit a huge explosion of gas around us
            // by relying on the next frame's Roche Limit or SPH gas logic? Actually, we'll just set it to a black hole.
        }
    }

    vel.xyz += acceleration * constants.dt;
    vel.xyz *= constants.damping;
    float speed = length(vel.xyz);
    if (speed > 150.0) vel.xyz = (vel.xyz / speed) * 150.0; // Higher speed limit for GR / supernovas
    pos.xyz += vel.xyz * constants.dt;
    
    if (abs(pos.x) > 100.0) { pos.x = sign(pos.x) * 100.0; vel.x *= -0.5; }
    if (abs(pos.y) > 100.0) { pos.y = sign(pos.y) * 100.0; vel.y *= -0.5; }
    if (abs(pos.z) > 100.0) { pos.z = sign(pos.z) * 100.0; vel.z *= -0.5; }

    p[idx].pos = pos;
    p[idx].vel = vel;
}
"""
with open('src/shaders/particle_bh.comp', 'w') as f: f.write(bh_code)

