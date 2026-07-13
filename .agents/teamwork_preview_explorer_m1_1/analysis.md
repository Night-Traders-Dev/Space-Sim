# Milestone 1: Vulkan GPU Barnes-Hut Space-Sim Refactoring Analysis and Design

This document details the analysis of the existing $O(N^2)$ gravity and collision simulation in the Vulkan Space-Sim codebase, and presents the architectural and mathematical design for the GPU-based Barnes-Hut Quadtree refactoring.

---

## 1. Project Compilation Verification

The project compiles successfully. Running `./build.sh build` generates the following output:

```
Compiling shaders...
Configuring CMake...
-- Including X11 support
CMake Warning (dev) at /usr/share/cmake-4.2/Modules/FetchContent.cmake:1963 (message):
  Calling FetchContent_Populate(glm) is deprecated, call
  FetchContent_MakeAvailable(glm) instead.
...
-- Configuring done (0.8s)
-- Generating done (0.0s)
-- Build files have been written to: /home/kraken/Devel/Space-Sim/build
Building project...
[ 68%] Built target glfw
[ 91%] Built target imgui
[100%] Built target SpaceSim
```

---

## 2. Existing Codebase Analysis

### `src/main.cpp`
*   **Initialization**: 
    The `ParticleSystem` is instantiated as a global variable `g_ParticleSystem` (line 48) and initialized inside `main()` (line 515) by calling `g_ParticleSystem.init(psInfo)`. The `ParticleSystemInitInfo` struct passes the Vulkan logical device, physical device, queue, render pass, a temporary command pool, and a maximum particle limit of `1,000,000`.
*   **Main Loop Integration**:
    *   **Spawning**: If `g_WantsToSpawn` is enabled and `g_ParticleCount < 100,000`, the main loop calls `g_ParticleSystem.spawnParticle(...)` to add a new particle using `vkCmdUpdateBuffer`, then increments `g_ParticleCount` (lines 352-354). A memory barrier (`VK_ACCESS_TRANSFER_WRITE_BIT` $\to$ `VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT`) is recorded to synchronize transfer writes with compute shader reads/writes.
    *   **Simulation**: `g_ParticleSystem.compute(...)` is dispatched (line 364) to update positions and velocities in the compute shader.
    *   **Synchronization**: A pipeline barrier (`VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT` $\to$ `VK_PIPELINE_STAGE_VERTEX_INPUT_BIT` with memory access `VK_ACCESS_SHADER_WRITE_BIT` $\to$ `VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT`) synchronizes the compute shader's writes with the vertex input reader (lines 366-370).
    *   **Rendering**: The main loop calls `g_ParticleSystem.renderGrid(...)` and `g_ParticleSystem.render(...)` (lines 387-388) inside the render pass to draw the particles and interactive grid.
*   **Particle Count Capping**:
    *   The particle count `g_ParticleCount` is initially set to `10,000` (line 51) and is capped at `100,000` during interactive spawning (`g_ParticleCount < 100000` on line 352).
    *   The ImGui settings slider restricts the count to a maximum of `100,000` (line 580).

### `src/ParticleSystem.hpp` / `src/ParticleSystem.cpp`
*   **Buffer Allocation**:
    *   A single Shader Storage Buffer Object (SSBO) named `particleBuffer` is allocated with size `sizeof(Particle) * maxParticles`.
    *   Usage flags: `VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT`.
    *   Memory property: `VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT` (high-performance GPU memory, requiring staging buffer for initial upload).
    *   This buffer dual-purposes as both the compute SSBO (Descriptor Set Binding 0) and the Graphics Vertex Buffer (bound in `render()` using `vkCmdBindVertexBuffers`).
*   **Pipeline Creation**:
    *   **Compute Pipeline**:
        *   Loads `particle.comp.spv` shader.
        *   Binds Descriptor Set Layout with a single storage buffer.
        *   Accepts a 32-byte push constant block containing simulation parameters (`dt`, `gravity`, `damping`, `count`, `mouseX`, `mouseY`, `mouseMass`, `padding`).
    *   **Graphics Pipeline**:
        *   Loads `particle.vert.spv` and `particle.frag.spv`.
        *   Configures vertex layout for `Particle` vertex bindings (offset 0: position `vec4`, offset 16: velocity `vec4`).
        *   Topology is configured as `VK_PRIMITIVE_TOPOLOGY_POINT_LIST`.
        *   Enables additive alpha blending (`SRC_ALPHA` to `ONE`).
        *   Accepts a 64-byte push constant containing the `viewProj` matrix.
    *   **Grid Pipeline**:
        *   Loads `grid.vert.spv` and `grid.frag.spv`.
        *   Uses an empty vertex input layout and draws 3 vertices to generate a full-screen triangle.

### `src/shaders/particle.comp`
*   **O(N^2) Gravity Loop**:
    *   The compute shader uses a tiled thread-group-shared memory design (group size 256).
    *   Each thread group loads blocks of 256 particle positions and velocities into `sharedPositions` and `sharedVelocities` arrays.
    *   A loop runs over all tiles (`numTiles = (particleCount + 255) / 256`). For each tile, the thread group calls `barrier()` to synchronize, and then each thread loops through all 256 elements in the tile to compute gravity.
    *   The gravity calculation between particle `index` and `otherIndex` uses a softening factor:
        $$\text{distSq} = \text{dot}(\text{diff}, \text{diff}) + 2.0$$
        $$\vec{a} \mathrel{+}= \text{normalize}(\vec{\text{diff}}) \times \frac{G \times m_{\text{other}}}{\text{distSq}}$$
*   **Collision Detection and Resolution**:
    *   Inside the inner loop, collision radii are computed based on mass:
        $$r_i = \text{clamp}(m_i \times 0.005, 0.1, 1.5)$$
    *   If the distance squared $\text{distSq}$ is less than $(\text{colDist})^2$ (where $\text{colDist} = r_{\text{self}} + r_{\text{other}}$), a collision is detected.
    *   **Resolution Rules**:
        *   The lighter particle (or lower index in case of equal mass) is marked as dead by setting its mass to `0.0` (`pos.w = 0.0`).
        *   The heavier particle absorbs the mass: $m_{\text{new}} = m_{\text{self}} + m_{\text{other}}$.
        *   Momentum is conserved: $\vec{v}_{\text{new}} = \frac{\vec{v}_{\text{self}} \times m_{\text{self}} + \vec{v}_{\text{other}} \times m_{\text{other}}}{m_{\text{self}} + m_{\text{other}}}$.
        *   The gravity loop skips force calculation for colliding bodies (`continue`).

---

## 3. GPU Barnes-Hut Quadtree Algorithm Design

The Barnes-Hut algorithm reduces gravity calculation complexity from $O(N^2)$ to $O(N \log N)$ by grouping distant particles into Quadtree nodes and approximating their forces.

### 3.1 Quadtree Buffer Structure & Layout

To implement this on the GPU, we allocate a global node pool buffer. We present two options for the `QuadtreeNode` structure. **Option B** is highly recommended as it reduces memory size by 33%, improving cache performance.

#### Option A: Explicit Child Pointers (48 Bytes, std430 Aligned)
Every child index is explicitly stored.
*   **GLSL Struct Definition**:
    ```glsl
    struct QuadtreeNode {
        vec2 centerOfMass;  // 8 bytes
        float totalMass;    // 4 bytes
        int particleIndex;  // 4 bytes: >=0: particle index, -1: empty leaf, -2: internal node
        ivec4 children;     // 16 bytes: Indices of the 4 children (-1 if none)
        int parent;         // 4 bytes: Parent node index
        int readyCount;     // 4 bytes: Atomic counter used in bottom-up summarization
        int pad0;           // 4 bytes: Padding for 16-byte alignment
        int pad1;           // 4 bytes: Padding for 16-byte alignment
    };
    ```
*   **C++ Struct Definition**:
    ```cpp
    struct QuadtreeNode {
        alignas(8) float centerOfMass[2];
        alignas(4) float totalMass;
        alignas(4) int32_t particleIndex;
        alignas(16) int32_t children[4];
        alignas(4) int32_t parent;
        alignas(4) int32_t readyCount;
        alignas(4) int32_t pad0;
        alignas(4) int32_t pad1;
    };
    ```

#### Option B: Contiguous Child Block (32 Bytes, std430 Aligned) [Recommended]
Children are allocated in blocks of 4. A single index `childBase` is stored. The children are located at `childBase`, `childBase + 1`, `childBase + 2`, and `childBase + 3`.
*   **GLSL Struct Definition**:
    ```glsl
    struct QuadtreeNode {
        vec2 centerOfMass;  // 8 bytes
        float totalMass;    // 4 bytes
        int particleIndex;  // 4 bytes: >=0: particle index, -1: empty leaf, -2: internal node
        int childBase;      // 4 bytes: Start index of the 4 child nodes (-1 if none)
        int parent;         // 4 bytes: Parent node index
        int readyCount;     // 4 bytes: Atomic counter used in bottom-up summarization
        int pad;            // 4 bytes: Alignment padding
    };
    ```
*   **C++ Struct Definition**:
    ```cpp
    struct QuadtreeNode {
        alignas(8) float centerOfMass[2];
        alignas(4) float totalMass;
        alignas(4) int32_t particleIndex;
        alignas(4) int32_t childBase;
        alignas(4) int32_t parent;
        alignas(4) int32_t readyCount;
        alignas(4) int32_t pad;
    };
    ```

---

### 3.2 Quadtree Initialization Pass (`quadtree_init.comp`)

Before building the tree, the global node pool and allocation counter must be reset.
*   **Mechanism**: A single-threaded shader resets the root node (Node 0) and sets the `nodeCounter` to 1.
*   **GLSL Skeleton**:
    ```glsl
    #version 450
    
    struct QuadtreeNode {
        vec2 centerOfMass;
        float totalMass;
        int particleIndex;
        int childBase;
        int parent;
        int readyCount;
        int pad;
    };

    layout(std430, binding = 0) buffer QuadtreeBuffer {
        QuadtreeNode nodes[];
    };

    layout(std430, binding = 1) buffer CounterBuffer {
        uint nodeCounter;
    };

    layout(local_size_x = 1, local_size_y = 1, local_size_z = 1) in;

    void main() {
        nodeCounter = 1; // Node 0 is root

        nodes[0].centerOfMass = vec2(0.0);
        nodes[0].totalMass = 0.0;
        nodes[0].particleIndex = -1; // Empty leaf
        nodes[0].childBase = -1;     // No children
        nodes[0].parent = -1;        // No parent
        nodes[0].readyCount = 0;
    }
    ```

---

### 3.3 Particle Insertion Pass (`quadtree_insert.comp`)

Each thread inserts one active particle into the tree by traversing from the root.

#### Dynamic Lock-free Subdivision
When a thread wants to insert its particle into a leaf node that is already occupied by another particle:
1.  The thread locks the node by atomically changing `particleIndex` from `p_old` to `-2` (internal) using `atomicCompareExchange`.
2.  If successful, the thread is responsible for:
    *   Allocating 4 new children by doing `atomicAdd(nodeCounter, 4)`.
    *   Initializing the 4 new children.
    *   Setting `childBase` of the parent node to point to the newly allocated block.
    *   Re-inserting `p_old` into the appropriate child node.
3.  If the exchange fails, it means another thread is currently splitting the node. The current thread waits (spin-locks) until `childBase` is no longer `-1`, and then descends.

#### Handling Edge Cases (Max Depth & Duplicates)
*   **Max Depth**: Set a maximum depth constraint of 32.
*   **Identical Coordinates**: If two particles are extremely close or at the exact same coordinates, they would trigger infinite splits.
    *   *Resolution*: If the traversal reaches `depth == 32`, the thread **stops splitting**. It leaves the existing particle in the tree and skips inserting itself.
    *   *Safety*: Since both particles are at the exact same location, they will trigger a collision during the physics simulation phase anyway. The particle not in the tree will traverse the tree, detect the collision, and be marked dead. This prevents infinite GPU splits while preserving correct physics resolution.

#### GLSL Skeleton:
```glsl
#version 450

struct Particle {
    vec4 position; // xy = pos, w = mass
    vec4 velocity; // xy = vel
};

struct QuadtreeNode {
    vec2 centerOfMass;
    float totalMass;
    int particleIndex;
    int childBase;
    int parent;
    int readyCount;
    int pad;
};

layout(std430, binding = 0) buffer ParticleBuffer {
    Particle particles[];
};

layout(std430, binding = 1) buffer QuadtreeBuffer {
    QuadtreeNode nodes[];
};

layout(std430, binding = 2) buffer CounterBuffer {
    uint nodeCounter;
};

layout(push_constant) uniform Constants {
    uint particleCount;
} constants;

#define BLOCK_SIZE 256
layout(local_size_x = BLOCK_SIZE, local_size_y = 1, local_size_z = 1) in;

void main() {
    uint index = gl_GlobalInvocationID.x;
    if (index >= constants.particleCount) return;

    vec4 pos = particles[index].position;
    if (pos.w <= 0.0) return; // Ignore dead particles

    int curr = 0; // Start at root
    float centerX = 0.0;
    float centerY = 0.0;
    float halfSize = 32.0; // Bounding box: [-32, 32]
    int depth = 0;

    while (depth < 32) {
        int val = nodes[curr].particleIndex;

        // Case 1: Empty leaf node
        if (val == -1) {
            int oldVal = atomicCompareExchange(nodes[curr].particleIndex, -1, int(index));
            if (oldVal == -1) {
                // Successfully inserted particle!
                break;
            }
            // Failed, re-evaluate node
            continue;
        }

        // Case 2: Already an internal node
        if (val == -2) {
            // Spin-wait until child base is allocated and published
            int base = nodes[curr].childBase;
            while (base == -1) {
                base = nodes[curr].childBase;
            }

            int quad = (pos.x >= centerX ? 1 : 0) + (pos.y >= centerY ? 2 : 0);
            curr = base + quad;

            halfSize *= 0.5;
            centerX += (pos.x >= centerX ? halfSize : -halfSize);
            centerY += (pos.y >= centerY ? halfSize : -halfSize);
            depth++;
            continue;
        }

        // Case 3: Occupied leaf node (val >= 0)
        if (val >= 0) {
            // Attempt to split by changing leaf to internal (-2)
            int oldVal = atomicCompareExchange(nodes[curr].particleIndex, val, -2);
            if (oldVal == val) {
                // We locked the node! Allocate 4 children
                uint newBase = atomicAdd(nodeCounter, 4);

                // Initialize children
                for (int q = 0; q < 4; q++) {
                    nodes[newBase + q].centerOfMass = vec2(0.0);
                    nodes[newBase + q].totalMass = 0.0;
                    nodes[newBase + q].particleIndex = -1;
                    nodes[newBase + q].childBase = -1;
                    nodes[newBase + q].parent = curr;
                    nodes[newBase + q].readyCount = 0;
                }

                // Publish childBase
                memoryBarrierBuffer();
                nodes[curr].childBase = int(newBase);

                // Insert the old particle (val) into the correct child
                vec4 oldPos = particles[val].position;
                int oldQuad = (oldPos.x >= centerX ? 1 : 0) + (oldPos.y >= centerY ? 2 : 0);
                nodes[newBase + oldQuad].particleIndex = val;

                // Descend into the correct child for our particle
                int quad = (pos.x >= centerX ? 1 : 0) + (pos.y >= centerY ? 2 : 0);
                curr = int(newBase) + quad;

                halfSize *= 0.5;
                centerX += (pos.x >= centerX ? halfSize : -halfSize);
                centerY += (pos.y >= centerY ? halfSize : -halfSize);
                depth++;
            }
            continue;
        }
    }
}
```

---

### 3.4 Summarization Pass (`quadtree_summarize.comp`)

This pass performs a bottom-up summarization of mass and center of mass using atomic counters.

#### Bottom-Up Propagation via Ready Counter
1.  We launch one thread per allocated node in the pool (`nodes[1]` to `nodes[nodeCounter - 1]`).
2.  If the node is a leaf (empty or occupied):
    *   It immediately calculates its mass and center of mass.
    *   It issues a memory barrier and increments its parent's `readyCount` using `atomicAdd`.
3.  If the node is internal, it does nothing initially.
4.  When a thread performs the 4th increment on a parent node's `readyCount` (returning `ticket == 3`), it knows that all 4 children are fully computed.
5.  This thread then summarizes the parent's total mass and center of mass:
    $$M = \sum m_i, \quad \vec{R} = \frac{\sum m_i \vec{r}_i}{M}$$
6.  It then propagates up to the grandparent, repeating the process until reaching the root.

#### GLSL Skeleton:
```glsl
#version 450

struct Particle {
    vec4 position;
    vec4 velocity;
};

struct QuadtreeNode {
    vec2 centerOfMass;
    float totalMass;
    int particleIndex;
    int childBase;
    int parent;
    int readyCount;
    int pad;
};

layout(std430, binding = 0) buffer ParticleBuffer {
    Particle particles[];
};

layout(std430, binding = 1) buffer QuadtreeBuffer {
    QuadtreeNode nodes[];
};

layout(std430, binding = 2) buffer CounterBuffer {
    uint nodeCounter;
};

#define BLOCK_SIZE 256
layout(local_size_x = BLOCK_SIZE, local_size_y = 1, local_size_z = 1) in;

void main() {
    uint nodeIdx = gl_GlobalInvocationID.x;
    if (nodeIdx == 0) return; // Root processed at the end of propagation
    if (nodeIdx >= nodeCounter) return;

    int partIdx = nodes[nodeIdx].particleIndex;

    // Only leaf nodes initiate the bottom-up propagation
    if (partIdx >= -1) {
        if (partIdx >= 0) {
            // Leaf node with particle
            nodes[nodeIdx].totalMass = particles[partIdx].position.w;
            nodes[nodeIdx].centerOfMass = particles[partIdx].position.xy;
        } else {
            // Empty leaf node
            nodes[nodeIdx].totalMass = 0.0;
            nodes[nodeIdx].centerOfMass = vec2(0.0);
        }

        // Propagate up to parent
        int curr = int(nodeIdx);
        while (curr != 0) {
            int currParent = nodes[curr].parent;

            // Ensure mass/centerOfMass writes are visible
            memoryBarrierBuffer();

            int ticket = atomicAdd(nodes[currParent].readyCount, 1);
            if (ticket < 3) {
                // Not the last child to finish; stop here
                break;
            }

            // We are the 4th child to finish. Summarize the parent
            int childBase = nodes[currParent].childBase;
            float sumMass = 0.0;
            vec2 sumCoM = vec2(0.0);

            for (int q = 0; q < 4; q++) {
                int childIdx = childBase + q;
                float m = nodes[childIdx].totalMass;
                if (m > 0.0) {
                    sumMass += m;
                    sumCoM += m * nodes[childIdx].centerOfMass;
                }
            }

            nodes[currParent].totalMass = sumMass;
            nodes[currParent].centerOfMass = (sumMass > 0.0) ? (sumCoM / sumMass) : vec2(0.0);

            // Move up to parent
            curr = currParent;
        }
    }
}
```

---

### 3.5 Traversal & Physics Pass (`particle_bh.comp`)

Each thread representing a particle traverses the tree to calculate gravity and collisions.

#### Fixed-Stack Traversal
*   A register-based local stack of size 32 is used. This is fast and has zero global memory overhead.
*   The stack stores `nodeIndex` and the node `size`.
*   We start by pushing the root (Node 0) with size 64.0.

#### Multipole Acceptance Criterion (MAC)
*   For each popped internal node, we compute the distance $d$ between our particle and the node's center of mass.
*   If $\frac{\text{size}}{d} < \theta$ (with $\theta = 0.5$):
    *   We treat the node as a single body and add its gravity:
        $$\vec{a} \mathrel{+}= \text{normalize}(\vec{\text{diff}}) \times \frac{G \times M_{\text{node}}}{\text{distSq}}$$
    *   We do not descend into the node's children.
*   Otherwise, we push the 4 children onto the stack with size $0.5 \times \text{size}$.

#### Collision Detection
*   If we descend to a leaf node containing particle $j \neq i$, we check for physical collision.
*   If a collision occurs:
    *   If particle $i$ is the lighter particle (or loses the tiebreaker), it is marked dead by setting $m_i = 0.0$ and we immediately `break` the traversal loop.
    *   If particle $i$ is the heavier particle, it absorbs $j$'s mass and momentum, and continues the simulation.

#### GLSL Skeleton:
```glsl
#version 450

struct Particle {
    vec4 position; // xy = pos, w = mass
    vec4 velocity; // xy = vel
};

struct QuadtreeNode {
    vec2 centerOfMass;
    float totalMass;
    int particleIndex;
    int childBase;
    int parent;
    int readyCount;
    int pad;
};

layout(std140, binding = 0) buffer ParticleBuffer {
    Particle particles[];
};

layout(std430, binding = 1) buffer QuadtreeBuffer {
    QuadtreeNode nodes[];
};

layout(push_constant) uniform Constants {
    float dt;
    float gravity;
    float damping;
    uint particleCount;
    float mouseX;
    float mouseY;
    float mouseMass;
    uint padding;
} constants;

#define BLOCK_SIZE 256
layout(local_size_x = BLOCK_SIZE, local_size_y = 1, local_size_z = 1) in;

void main() {
    uint index = gl_GlobalInvocationID.x;
    if (index >= constants.particleCount) return;

    vec4 pos = particles[index].position;
    if (pos.w <= 0.0) return; // Skip dead particles

    vec4 vel = particles[index].velocity;
    vec3 acceleration = vec3(0.0);

    // Mouse Interaction (Black Hole)
    if (constants.mouseMass > 0.0) {
        vec3 mousePos = vec3(constants.mouseX, constants.mouseY, 0.0);
        vec3 diff = mousePos - pos.xyz;
        float distSq = dot(diff, diff) + 0.5;
        float force = (constants.gravity * constants.mouseMass) / distSq;
        acceleration += normalize(diff) * force;
    }

    // Traversal Stack
    int stack[32];
    float sizeStack[32];
    int stackPtr = 0;

    // Push root node
    stack[stackPtr] = 0;
    sizeStack[stackPtr] = 64.0; // Bounding box size: [-32, 32]
    stackPtr++;

    while (stackPtr > 0) {
        stackPtr--;
        int curr = stack[stackPtr];
        float size = sizeStack[stackPtr];

        int partIdx = nodes[curr].particleIndex;

        // Case 1: Leaf node containing particle
        if (partIdx >= 0) {
            if (partIdx != int(index)) {
                vec4 otherPos = particles[partIdx].position;
                if (otherPos.w > 0.0) {
                    vec3 diff = otherPos.xyz - pos.xyz;
                    float distSq = dot(diff, diff) + 2.0; // Softening

                    // Collision radii
                    float myRadius = clamp(pos.w * 0.005, 0.1, 1.5);
                    float otherRadius = clamp(otherPos.w * 0.005, 0.1, 1.5);
                    float colDist = myRadius + otherRadius;

                    if (distSq < colDist * colDist) {
                        // Collision detected
                        if (otherPos.w > pos.w || (otherPos.w == pos.w && partIdx > int(index))) {
                            pos.w = 0.0; // We die
                            break;       // Stop traversal immediately
                        } else {
                            // We absorb other particle
                            vec4 otherVel = particles[partIdx].velocity;
                            vel.xyz = (vel.xyz * pos.w + otherVel.xyz * otherPos.w) / (pos.w + otherPos.w);
                            pos.w += otherPos.w;
                        }
                    } else {
                        // Regular gravity
                        if (distSq > 2.0001) {
                            float force = (constants.gravity * otherPos.w) / distSq;
                            acceleration += normalize(diff) * force;
                        }
                    }
                }
            }
        }
        // Case 2: Internal Node
        else if (partIdx == -2) {
            float nodeMass = nodes[curr].totalMass;
            if (nodeMass > 0.0) {
                vec2 nodeCoM = nodes[curr].centerOfMass;
                vec3 diff = vec3(nodeCoM, 0.0) - pos.xyz;
                float distSq = dot(diff, diff) + 2.0; // Softening
                float dist = sqrt(distSq);

                // Multipole Acceptance Criterion (MAC)
                if (size / dist < 0.5) {
                    // Approximate gravity
                    float force = (constants.gravity * nodeMass) / distSq;
                    acceleration += normalize(diff) * force;
                } else {
                    // Descend to children
                    int base = nodes[curr].childBase;
                    if (base >= 0) {
                        float childSize = size * 0.5;
                        for (int q = 0; q < 4; q++) {
                            stack[stackPtr] = base + q;
                            sizeStack[stackPtr] = childSize;
                            stackPtr++;
                        }
                    }
                }
            }
        }
    }

    // Integrate forces
    if (pos.w > 0.0) {
        vel.xyz += acceleration * constants.dt;
        vel.xyz *= constants.damping;

        // Speed limit
        float speed = length(vel.xyz);
        if (speed > 75.0) {
            vel.xyz = (vel.xyz / speed) * 75.0;
        }

        pos.xyz += vel.xyz * constants.dt;

        // Bounding box bounce
        if (abs(pos.x) > 30.0) { pos.x = sign(pos.x) * 30.0; vel.x *= -0.5; }
        if (abs(pos.y) > 20.0) { pos.y = sign(pos.y) * 20.0; vel.y *= -0.5; }

        particles[index].position = pos;
        particles[index].velocity = vel;
    } else {
        // Publish dead state
        particles[index].position = pos;
    }
}
```

---

## 4. Pipeline Sync & Memory Barriers

To coordinate these 4 passes in Vulkan (Milestone 2), the following memory barriers must be inserted between command dispatches:

1.  **After Initialization Pass (`quadtree_init.comp`)**:
    *   Barrier on `QuadtreeBuffer` and `CounterBuffer` (`VK_ACCESS_SHADER_WRITE_BIT` $\to$ `VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT`) with stage `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT` $\to$ `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT`.
2.  **After Insertion Pass (`quadtree_insert.comp`)**:
    *   Barrier on `QuadtreeBuffer` and `CounterBuffer` (`VK_ACCESS_SHADER_WRITE_BIT` $\to$ `VK_ACCESS_SHADER_READ_BIT`) with stage `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT` $\to$ `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT`.
3.  **After Summarization Pass (`quadtree_summarize.comp`)**:
    *   Barrier on `QuadtreeBuffer` (`VK_ACCESS_SHADER_WRITE_BIT` $\to$ `VK_ACCESS_SHADER_READ_BIT`) with stage `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT` $\to$ `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT`.
4.  **After Physics Pass (`particle_bh.comp`)**:
    *   Pipeline barrier synchronizing particle buffer write to vertex input read:
        *   Stage: `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT` $\to$ `VK_PIPELINE_STAGE_VERTEX_INPUT_BIT`.
        *   Access: `VK_ACCESS_SHADER_WRITE_BIT` $\to$ `VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT`.
