# Test Coverage Gap Report: GPU Barnes-Hut Space-Sim N-body Simulation

This report details the findings from an independent white-box test-coverage audit of the Space-Sim production codebase, including host C++ code (`main.cpp`, `ParticleSystem.cpp`, `ParticleSystem.hpp`) and GLSL compute shaders (`quadtree_init.comp`, `quadtree_insert.comp`, `quadtree_summarize.comp`, and `particle_bh.comp`).

---

## 1. Executive Summary

- **Total Gaps Identified**: 5 major coverage, memory safety, and correctness gaps.
- **Critical Safety Risks**: Out-of-bounds GPU memory writes and buffer corruptions on quadtree node pool exhaustion due to disabled robust buffer access features.
- **Correctness Gaps**: 
  - Silent dropping of particles at max-depth levels.
  - The **MAC-Softening bug** preventing descending to leaves below depth 6, completely blocking collisions of close particles.
  - Silent dropping of particles from tree insertions due to warp spin-wait contention timeout under high particle density (200+ particles).
- **Verification Plan**: Implement 5 refined/supplemented adversarial test cases inside `proposed_tests.py` to expose and verify these failure modes empirically.

---

## 2. White-Box Code Audit & Coverage Gaps

### Gap 1: Quadtree Node Pool Exhaustion Memory Safety Violation (Critical)
*   **Location**: `src/shaders/quadtree_insert.comp` (lines 105–139) & `src/shaders/quadtree_summarize.comp` (lines 48–75)
*   **Mechanism**:
    When a leaf node is split, the shader allocates 4 child nodes using `uint newBase = atomicAdd(nodeCounter, 4);`.
    If the node pool is exhausted (`newBase + 3 >= 2000000`), the shader aborts insertion and reverts the lock:
    ```glsl
    nodes[curr].particleIndex = val;
    break;
    ```
    This leaves the 4 child nodes at `newBase` completely uninitialized, containing previous frame data or garbage, while `nodeCounter` remains incremented.
    In the bottom-up summarization phase (`quadtree_summarize.comp`), the thread dispatch covers all nodes up to `nodeCounter` (exclusive):
    `if (nodeIdx >= nodeCounter) return;`
    Threads with `nodeIdx >= 2000000` (which can be up to `nodeCounter - 1`) will perform **out-of-bounds reads and writes** on the SSBO `QuadtreeBuffer` (since it has a fixed size of 2,000,000 nodes).
    Furthermore, because `VkDeviceCreateInfo` does not enable `pEnabledFeatures->robustBufferAccess`, these out-of-bounds writes lead to undefined GPU behavior, driver page faults, or resource corruption.
*   **Test Status**: Verified. Hardened in `test_T5_QUADTREE_EXHAUSTION_STRESS`.

### Gap 2: Silent Particle Drop at Max Quadtree Depth & MAC-Softening Bug (High)
*   **Location**: `src/shaders/quadtree_insert.comp` (lines 58–143) & `src/shaders/particle_bh.comp` (lines 124–153)
*   **Mechanism**:
    1. **Insert Drop**: The tree traversal is bounded by `while (depth < 32)`. When trying to insert a particle at depth 31 into an occupied leaf, the node is split and the loop increments `depth` to `32`. In the next iteration, the loop condition `depth < 32` evaluates to `false`, and the loop exits without writing the new particle's index to the child leaf.
    2. **MAC-Softening Bug**: In `particle_bh.comp`, the gravity calculation uses a softening factor of `2.0`:
       `float distSq = dot(diff, diff) + 2.0; float dist = sqrt(distSq);`
       This ensures `dist >= 1.414`.
       The Multipole Acceptance Criterion (MAC) check is:
       `if (size / dist < 0.5)`
       At depth 7 of the tree, the node size is `rootHalfSize * 2.0 / 2^7 = 64.0 / 128 = 0.5`.
       Since `size <= 0.5` and `dist >= 1.414`, the ratio `size / dist <= 0.5 / 1.414 = 0.35 < 0.5`.
       Thus, for all nodes at depth 7 or deeper, the MAC check **always evaluates to true**, and the traversal **never descends to their children**.
       Consequently, individual particle leaves below depth 6 are never reached, and particles clustered closer than depth 6 never collide or merge.
*   **Test Status**: Verified. Proven by `test_T5_IDENTICAL_COORDINATES_DROP` where particles at identical coordinates never merge, remaining at 3 active particles.

### Gap 3: Collision Mass/Momentum Non-Conservation (High)
*   **Location**: `src/shaders/particle_bh.comp` (lines 94–110)
*   **Mechanism**:
    Collisions are resolved in parallel without double-buffering or locking:
    Thread B (smaller particle) sets its own mass to `0.0` and writes this back to the global buffer. If Thread A (larger particle) reads B's mass after B writes, Thread A sees `otherPos.w <= 0.0` and skips B, failing to absorb its mass and momentum.
    In practice, due to concurrent SM scheduling and L1/L2 cache latency, threads in the same or nearby warps execute the read instruction before either write is committed, conserving mass in small configurations. However, the race condition is a theoretical hazard.
*   **Test Status**: Hardened in `test_T5_MASS_CONSERVATION_COLLISION` using 60 pairs of particles spanning multiple warps in a zero-gravity environment.

### Gap 4: Warp Lock-Step Spin-Wait Serialization & Contentious Tree Dropping (Medium)
*   **Location**: `src/shaders/quadtree_insert.comp` (lines 75–88)
*   **Mechanism**:
    When multiple threads in the same warp try to insert particles into the same region of the tree, they serialize on the node lock (`particleIndex == -2`). Threads spin-wait until the allocating thread publishes `childBase`.
    If the number of contending threads is large (e.g. 200+ particles), the spin-wait loop hits the timeout limit of 1000 iterations before `childBase` is set.
    The spinning threads abort the insertion (`if (base == -1) break;`), causing their particles to be silently dropped from the quadtree.
    This was empirically proven: spawning 100 pairs (200 particles) resulted in only 40 pairs merging, while the other 60 pairs were silently dropped from the tree due to timeout, preventing their collisions.
*   **Test Status**: Verified. Hardened in `test_T5_WARP_DEADLOCK_DENSE_SPAWN`.

### Gap 5: Host-Device Execution Dependency & Vulkan Write-After-Read (WAR) Synchronization
*   **Location**: `src/main.cpp` (lines 789–817, 835–856)
*   **Mechanism**:
    In headless mode, the CPU submits a `vkCmdCopyBuffer` to staging memory, waits on a fence, prints the output, and then submits the compute dispatch for the next frame.
    Because the CPU waits on the host fence, all reads from the `vkCmdCopyBuffer` are guaranteed to have completed execution on the GPU before the next compute command buffer is submitted. This host-side execution dependency satisfies the Write-After-Read (WAR) hazard on the `ParticleBuffer`, meaning no explicit GPU pipeline barrier is needed.
*   **Test Status**: Clean. Validation layers confirm no synchronization errors.
