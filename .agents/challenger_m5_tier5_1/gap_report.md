# Test Coverage Gap Report: GPU Barnes-Hut Space-Sim N-body Simulation

This report details the findings from a white-box test-coverage audit of the Space-Sim production codebase, including host C++ code (`main.cpp`, `ParticleSystem.cpp`, `ParticleSystem.hpp`) and GLSL compute shaders (`quadtree_init.comp`, `quadtree_insert.comp`, `quadtree_summarize.comp`, and `particle_bh.comp`).

---

## 1. Executive Summary

- **Total Gaps Identified**: 5 major coverage and safety gaps.
- **Critical Safety Risks**: Out-of-bounds GPU memory writes and buffer corruptions on quadtree node pool exhaustion.
- **Correctness/Precision Gaps**: Silent dropping of particles at max-depth levels, mass/momentum conservation violations due to race conditions during parallel collisions, and spin-lock timeouts during high-density warp serialization.
- **Verification Plan**: Implement 5 new adversarial test cases inside a proposed test suite to expose and verify these failure modes empirically.

---

## 2. White-Box Code Audit & Coverage Gaps

### Gap 1: Quadtree Node Pool Exhaustion Memory Safety Violation (Critical)
*   **Location**: `src/shaders/quadtree_insert.comp` (lines 105–139) & `src/shaders/quadtree_summarize.comp` (lines 48–75)
*   **Mechanism**:
    When a leaf node is split, the shader allocates 4 child nodes using `uint newBase = atomicAdd(nodeCounter, 4);`.
    If the node pool is exhausted (`newBase + 3 >= 2000000`), the shader executes:
    ```glsl
    } else {
        // Node pool exhausted! Revert node lock and stop.
        nodes[curr].particleIndex = val;
        break;
    }
    ```
    This leaves the 4 child nodes at `newBase` completely uninitialized (filled with previous frame data or random garbage). However, `nodeCounter` remains incremented.
    In the bottom-up summarization phase (`quadtree_summarize.comp`), the thread dispatch covers all nodes up to `nodeCounter`:
    ```glsl
    uint nodeIdx = gl_GlobalInvocationID.x;
    if (nodeIdx == 0) return;
    if (nodeIdx >= nodeCounter) return;
    int partIdx = nodes[nodeIdx].particleIndex; // Reads garbage memory!
    ```
    If `partIdx >= -1`, the thread treats the orphaned node as active and tries to propagate mass up to its parent:
    ```glsl
    int currParent = nodes[curr].parent; // Reads garbage parent index!
    memoryBarrierBuffer();
    int ticket = atomicAdd(nodes[currParent].readyCount, 1); // Out-of-bounds write / corruption!
    ```
*   **Impact**: If `currParent` is negative or `>= 2000000`, this causes an out-of-bounds memory write to `QuadtreeBuffer`, leading to undefined behavior, GPU page faults, or application crashes. If `currParent` lands on a valid node index, it corrupts its `readyCount`, breaking the mass summarization chain.
*   **Test Status**: Untested. Existing test suites do not stress the node pool capacity limit (2,000,000 nodes).

### Gap 2: Silent Particle Drop at Max Quadtree Depth (High)
*   **Location**: `src/shaders/quadtree_insert.comp` (lines 58–143)
*   **Mechanism**:
    The tree traversal is bounded by `while (depth < 32)`.
    If multiple particles have identical coordinates (or are clustered closer than the floating-point resolution of the root bounds allows), they descend to `depth = 31`.
    When trying to insert a particle at depth 31 into an occupied leaf:
    1. The leaf is locked (`particleIndex` set to `-2`).
    2. 4 children are allocated at `newBase`.
    3. The old particle is placed in `newBase + oldQuad`.
    4. The loop updates `curr = newBase + quad` and increments `depth` to `32`.
    5. The loop condition `depth < 32` is checked, evaluates to `false`, and the insertion loop terminates.
    The new particle is **never** written to `nodes[newBase + quad].particleIndex`.
*   **Impact**: The particle is silently excluded from the quadtree. Its mass is not summarized (violating conservation of mass), and other particles do not feel its gravitational pull.
*   **Test Status**: Untested. `test_T2_SPAWN_SAME_COORDS` only checks for NaNs/non-finites and does not verify whether all particles are actively tracked or if mass is conserved.

### Gap 3: Collision Mass and Momentum Non-Conservation (High)
*   **Location**: `src/shaders/particle_bh.comp` (lines 94–110, 196–201)
*   **Mechanism**:
    Collisions are resolved in parallel without double-buffering or locking:
    - Thread A (particle $i$) reads particle $j$'s mass and velocity.
    - Thread B (particle $j$) reads particle $i$'s mass and velocity.
    - If Thread B runs faster, it detects that it is smaller, sets its own mass to `0.0` (`pos.w = 0.0`), and writes this back to the global buffer.
    - If Thread A then reads B's mass, it sees `otherPos.w <= 0.0` and skips it. As a result, Thread A does not absorb B's mass or velocity.
    - B's mass and momentum disappear entirely from the simulation.
*   **Impact**: Severe violations of mass and momentum conservation under dense particle clusters or high-velocity collisions.
*   **Test Status**: Untested. Existing test runner does not assert conservation of total mass.

### Gap 4: Warp Lock-Step Spin-Wait Serialization & Timeout Dropping (Medium)
*   **Location**: `src/shaders/quadtree_insert.comp` (lines 75–88)
*   **Mechanism**:
    When a thread encounters an internal node (`particleIndex == -2`) whose children are still being allocated by another thread, it enters a spin-wait loop:
    ```glsl
    int base = nodes[curr].childBase;
    int timeout = 0;
    while (base == -1 && timeout < 1000) {
        memoryBarrierBuffer();
        base = nodes[curr].childBase;
        timeout++;
    }
    if (base == -1) break; // Abort insertion
    ```
    On lock-step architectures (where warps/subgroups share a program counter), threads spinning in the loop can prevent the thread that needs to write `childBase` from executing (warp deadlock). Even if independent thread scheduling is present, spinning for 1000 iterations wastes substantial compute cycles.
    If the timeout of 1000 is hit, the thread aborts insertion entirely, causing the particle to be silently omitted from the quadtree.
*   **Impact**: Silent dropping of particles and performance degradation in dense clusters.
*   **Test Status**: Untested.

### Gap 5: Missing Vulkan Write-After-Read (WAR) Barrier in Headless Mode (Medium)
*   **Location**: `src/main.cpp` (lines 789–817, 835–856)
*   **Mechanism**:
    In the headless simulation loop:
    1. Command buffer copies data from `particleBuffer` to `stagingBuffer` (Transfer Read).
    2. Host waits for the copy fence to ensure data is read.
    3. Command buffer is reset and records the next frame's compute dispatch (`g_ParticleSystem.compute`), which writes to `particleBuffer` (Compute Write).
    There is no pipeline barrier synchronizing the Transition Read (`VK_ACCESS_TRANSFER_READ_BIT`) from the previous frame to the Compute Write (`VK_ACCESS_SHADER_WRITE_BIT`) of the next frame.
*   **Impact**: Potential write-after-read race conditions on architectures where Vulkan queues or memory caches are not implicitly synchronized by host fence waits.
*   **Test Status**: Untested.
