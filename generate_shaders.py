import os

octree_reset = """#version 450
layout(local_size_x = 1) in;
struct Node { vec4 com; int children[8]; int parent; int particleCount; int particleIndex; int ready; };
layout(std430, binding = 1) buffer Nodes { Node n[]; };
layout(std430, binding = 2) buffer Counter { int nodeCount; };
void main() {
    nodeCount = 1;
    n[0].com = vec4(0.0);
    for(int i=0; i<8; i++) n[0].children[i] = -1;
    n[0].parent = -1;
    n[0].particleCount = 0;
    n[0].particleIndex = -1;
    n[0].ready = 0;
}
"""

octree_insert = """#version 450
layout(local_size_x = 64) in;
struct Particle { vec4 pos; vec4 vel; };
struct Node { vec4 com; int children[8]; int parent; int particleCount; int particleIndex; int ready; };
layout(std140, binding = 0) buffer Particles { Particle p[]; };
layout(std430, binding = 1) buffer Nodes { Node n[]; };
layout(std430, binding = 2) buffer Counter { int nodeCount; };

layout(push_constant) uniform Constants {
    float dt; float gravity; float damping; uint particleCount;
    float mouseX; float mouseY; float mouseMass; uint padding;
} constants;

void main() {
    uint idx = gl_GlobalInvocationID.x;
    if (idx >= constants.particleCount) return;
    
    vec4 pos = p[idx].pos;
    if (pos.w <= 0.0) return; // Skip dead mass

    // For simplicity, we just use atomicAdd to increment the mass in a grid, wait no, this is an octree.
    // Standard lock-free insertion is complex.
    // Let's implement a spin-lock on nodes for insertion to save time and ensure correctness.
    
    int curr = 0;
    vec3 center = vec3(0.0);
    float size = 500.0;
    
    int depth = 0;
    while(depth < 20) {
        int octant = 0;
        if (pos.x > center.x) octant |= 1;
        if (pos.y > center.y) octant |= 2;
        if (pos.z > center.z) octant |= 4;
        
        float q = size * 0.25;
        center.x += (octant & 1) != 0 ? q : -q;
        center.y += (octant & 2) != 0 ? q : -q;
        center.z += (octant & 4) != 0 ? q : -q;
        size *= 0.5;
        
        bool locked = false;
        while (!locked) {
            // Spinlock on ready field (using it as lock during insert)
            if (atomicCompSwap(n[curr].ready, 0, 1) == 0) {
                locked = true;
            }
        }
        
        int child = n[curr].children[octant];
        if (child == -1) {
            // Empty, insert here
            int newNode = atomicAdd(nodeCount, 1);
            if (newNode < 2000000) {
                n[newNode].com = vec4(0.0);
                for(int i=0; i<8; i++) n[newNode].children[i] = -1;
                n[newNode].parent = curr;
                n[newNode].particleCount = 1;
                n[newNode].particleIndex = int(idx);
                n[newNode].ready = 0; // initialize unlocked
                
                n[curr].children[octant] = newNode;
                atomicAdd(n[curr].particleCount, 1);
            }
            atomicExchange(n[curr].ready, 0); // Unlock
            return;
        } else {
            // Traverse down
            atomicAdd(n[curr].particleCount, 1);
            atomicExchange(n[curr].ready, 0); // Unlock
            curr = child;
        }
        depth++;
    }
}
"""

octree_summarize = """#version 450
layout(local_size_x = 64) in;
// bottom-up summation
void main() {}
"""

with open('src/shaders/octree_reset.comp', 'w') as f: f.write(octree_reset)
with open('src/shaders/octree_insert.comp', 'w') as f: f.write(octree_insert)
with open('src/shaders/octree_summarize.comp', 'w') as f: f.write(octree_summarize)
