# Handoff Report — Milestone 1 Exploration

This handoff report summarizes the analysis of the existing $O(N^2)$ gravity/collision simulation and provides the architectural design and shader skeletons for the GPU-based Barnes-Hut Quadtree refactoring.

---

## 1. Observation

*   **Compilation check**: Running `./build.sh build` succeeded:
    ```
    Compiling shaders...
    Configuring CMake...
    ...
    [100%] Built target SpaceSim
    ```
*   **Particle Count Control in `src/main.cpp`**:
    *   `int g_ParticleCount = 10000;` (line 51)
    *   Capped at 100,000 for interactive spawn: `if (g_WantsToSpawn && g_ParticleCount < 100000)` (line 352).
    *   Capped at 100,000 in ImGui interface: `ImGui::SliderInt("Particles", &g_ParticleCount, 0, 100000);` (line 580).
*   **Buffer Allocation in `src/ParticleSystem.cpp`**:
    *   Lines 82-83:
        ```cpp
        VkDeviceSize bufferSize = sizeof(Particle) * info.maxParticles;
        createBuffer(bufferSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, particleBuffer, particleBufferMemory);
        ```
*   **Pipelines in `src/ParticleSystem.cpp`**:
    *   Compute pipeline created using `build/shaders/particle.comp.spv` (lines 134-160).
    *   Graphics pipeline created using `build/shaders/particle.vert.spv` and `build/shaders/particle.frag.spv` (lines 164-277).
*   **Gravity Loop and Collision Resolution in `src/shaders/particle.comp`**:
    *   The tile loop runs over all tiles of size 256 (lines 53-104) with shared memory caching.
    *   Line 78-80:
        ```glsl
        float myRadius = clamp(pos.w * 0.005, 0.1, 1.5); 
        float otherRadius = clamp(otherPos.w * 0.005, 0.1, 1.5);
        float colDist = myRadius + otherRadius;
        ```
    *   Collision resolution on lines 83-91:
        ```glsl
        if (distSq < colDist * colDist) {
            if (otherPos.w > pos.w || (otherPos.w == pos.w && otherIndex > index)) {
                pos.w = 0.0;
            } else {
                vec4 otherVel = sharedVelocities[i];
                vel.xyz = (vel.xyz * pos.w + otherVel.xyz * otherPos.w) / (pos.w + otherPos.w);
                pos.w += otherPos.w;
            }
            continue;
        }
        ```

---

## 2. Logic Chain

1.  **Buffer and Pipeline Structure**: The current system allocates a single device-local SSBO `particleBuffer` that acts as both a storage buffer for compute and a vertex buffer for rendering. Adding the Barnes-Hut algorithm will require allocating two additional SSBOs:
    *   `QuadtreeBuffer`: To store the nodes of the tree.
    *   `CounterBuffer`: An atomic counter tracking the number of allocated nodes.
2.  **Quadtree Struct Optimization**: Standard GLSL structures containing `ivec4` child indices consume 48 bytes due to alignment. By allocating child nodes in contiguous blocks of 4, we only need to store a single `int childBase`, reducing the struct to a compact 32-byte layout. This yields a 33% memory bandwidth reduction and higher cache utilization on the GPU.
3.  **Preventing Infinite Splits**: In a Quadtree, particles at the exact same coordinates split nodes infinitely.
    *   By enforcing a depth limit of 32 levels, we stop the splitting loop.
    *   If `depth == 32`, the thread leaves the new particle out of the tree. Since both particles occupy the same coordinates, they are physically colliding. In the compute shader, the thread for the un-inserted particle will traverse the tree, find the existing particle, detect the collision, and safely merge.
4.  **Bottom-Up Summarization**: Bottom-up computation requires that parent nodes are only summarized when all children are complete.
    *   By launching a thread for each node in the pool, leaf nodes (both empty and occupied) immediately calculate their values and increment their parent's `readyCount` atomic counter.
    *   Internal nodes wait until they receive exactly 4 increments. The thread making the 4th increment summarizes the parent's total mass and center of mass, and then propagates this up to the grandparent. This avoids level-by-level dispatch latency.
5.  **Fixed-Stack Traversal**: Implementing recursion in GLSL is impossible, and stackless traversal requires complex link-pointer passes. A register-allocated local stack of size 32 is fast, easy to implement, and uses only 128 bytes of registers per thread.

---

## 3. Caveats

*   **Tree Boundary Limits**: The root bounding box is assumed to be $[-32, 32] \times [-32, 32]$. If particles escape beyond these bounds, they will not be correctly inserted. Bounding box checks or adaptive root scaling may be considered if particles move further.
*   **Volta/Turing Spin Lock**: In `quadtree_insert.comp`, threads spin-wait if `childBase == -1` (waiting for the splitting thread to publish the allocated children). On pre-Volta GPU architectures that lack Independent Thread Scheduling, this could theoretically deadlock if threads in the same warp lock each other. To mitigate this, standard subgroup memory barriers are utilized.

---

## 4. Conclusion

A 4-pass GPU Barnes-Hut simulation is highly feasible and structured as follows:
1.  **Pass 1: Initialization** (`quadtree_init.comp`): Clears Node 0 and resets the allocation counter to 1.
2.  **Pass 2: Particle Insertion** (`quadtree_insert.comp`): Thread-per-particle insertion using `atomicCompareExchange` for node locking/splits, capped at depth 32.
3.  **Pass 3: Summarization** (`quadtree_summarize.comp`): Parallel bottom-up reduction using atomic ready counters on parent nodes.
4.  **Pass 4: Traversal & Physics** (`particle_bh.comp`): Particle thread traversal using a register-based stack (size 32), applying MAC ($\theta=0.5$), calculating gravity, and checking exact collisions on leaf nodes.

---

## 5. Verification Method

1.  **Verification of Analysis**:
    *   Confirm the path `/home/kraken/Devel/Space-Sim/.agents/teamwork_preview_explorer_m1_1/analysis.md` exists and contains the design specifications and shader skeletons.
2.  **Verification of Code Compilation**:
    *   Run `./build.sh build` to ensure the existing codebase builds without errors.
3.  **Invalidation Conditions**:
    *   If the compiler throws errors during shader or C++ compilation, the verification fails.
