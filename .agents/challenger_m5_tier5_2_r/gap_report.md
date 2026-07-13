# Test Coverage Gap Report: GPU Barnes-Hut Space-Sim

This report presents the findings of a white-box test-coverage audit of the Space-Sim C++/GLSL codebase. It reviews Challenger 1's findings, analyzes the codebase for additional safety and correctness gaps, and validates these vulnerabilities using the refined adversarial test suite.

---

## 1. Confirmed White-Box Code Audit & Coverage Gaps

### Gap 1: Memory Safety & Out-Of-Bounds Writes on Quadtree Node Pool Exhaustion (Critical)
*   **Location**: `src/shaders/quadtree_insert.comp` (lines 105–139) & `src/shaders/quadtree_summarize.comp` (lines 48–75)
*   **Analysis**: 
    - In `quadtree_insert.comp`, the shader allocates 4 child nodes using `uint newBase = atomicAdd(nodeCounter, 4);`.
    - If the node pool limit is exceeded (`newBase + 3 >= 2000000`), the shader aborts insertion and reverts the node lock without initializing the children. However, `nodeCounter` remains incremented.
    - In `quadtree_summarize.comp`, the dispatch size is statically calculated based on the maximum node capacity: `vkCmdDispatch(cmd, (2000000 + 255) / 256, 1, 1)` (totaling 2,000,128 threads).
    - Threads up to `nodeCounter` execute the summarization:
      ```glsl
      if (nodeIdx >= nodeCounter) return;
      ```
      If `nodeCounter` has been incremented past `2000000` due to exhaustion, threads with `nodeIdx >= 2000000` will proceed to execute.
    - This results in out-of-bounds memory accesses:
      1. `int partIdx = nodes[nodeIdx].particleIndex;` (Out-of-bounds read from `nodes[]`).
      2. If the uninitialized memory contains random values, the thread propagates mass up to `nodes[curr].parent` (Out-of-bounds read and subsequent out-of-bounds write using `atomicAdd(nodes[currParent].readyCount, 1)`).
*   **Impact**: Memory safety violation. Leads to undefined GPU behavior, driver hangs, or application crashes depending on GPU memory protection. If Mesa's `robustBufferAccess` is enabled by default on the host driver, the out-of-bounds writes are discarded as no-ops, preventing crashes but causing silent physics simulation corruption.

### Gap 2: Silent Particle Drop at Max Quadtree Depth (High)
*   **Location**: `src/shaders/quadtree_insert.comp` (lines 58–143)
*   **Analysis**:
    - The tree traversal loop is bounded by `while (depth < 32)`.
    - When multiple particles are at identical coordinates, they descend to `depth = 31`.
    - At depth 31, the thread locks the leaf node (sets `particleIndex` to `-2`), allocates 4 children, writes the old particle to the correct child node, and updates `curr` to point to the child node corresponding to the new particle. It then increments `depth` to `32` and calls `continue`.
    - In the next iteration, the condition `depth < 32` evaluates to `false`, and the loop exits immediately.
    - The new particle is never written to `nodes[curr].particleIndex`.
*   **Impact**: Silent dropping of particles from the quadtree. Under dense setups, overlapping particles are excluded from gravity calculations and collision detection. We empirically verified that 3 identical coordinate particles fail to merge, maintaining separate active states of mass 10.0 rather than merging into a single particle of mass 30.0.

### Gap 3: Collision Mass and Momentum Non-Conservation (High)
*   **Location**: `src/shaders/particle_bh.comp` (lines 94–110, 196–201)
*   **Analysis**:
    - Particle collisions are resolved in parallel without locking or double-buffering.
    - In a collision between Particle A (large) and Particle B (small):
      - Thread B detects that Particle A is larger, sets its own mass to `0.0` (`pos.w = 0.0`), and exits traversal.
      - Thread A reads B's mass and velocity during its traversal and calculates the combined mass and momentum.
    - If Thread B writes its dead state `pos.w = 0.0` to global memory before Thread A reads it, Thread A will see B's mass as `0.0` and skip the collision block entirely.
    - As a result, B is marked dead (mass 0.0), but A does not absorb B's mass or velocity.
*   **Impact**: Disappearance of mass and momentum from the simulation during high-density multi-particle collisions across different workgroups.

### Gap 4: Warp Lock-Step Spin-Wait Serialization & Timeout Dropping (Medium)
*   **Location**: `src/shaders/quadtree_insert.comp` (lines 75–88)
*   **Analysis**:
    - A thread waiting for child nodes to be published spins in a loop:
      ```glsl
      while (base == -1 && timeout < 1000) {
          memoryBarrierBuffer();
          base = nodes[curr].childBase;
          timeout++;
      }
      ```
    - On lock-step GPU architectures (where warps share a program counter), threads spinning in the loop prevent the thread that needs to allocate and publish `childBase` from executing (warp deadlock).
    - If the timeout of 1000 is hit, the thread aborts insertion entirely, causing the particle to be silently omitted from the quadtree.
*   **Impact**: Performance degradation and massive particle dropping in dense clusters. We verified that spawning 1000 particles in a tiny grid results in 1000 active particles that never merge (all dropped from the tree, preventing collision checks).

### Gap 5: Missing Vulkan Write-After-Read (WAR) Barrier in Headless Mode (Medium)
*   **Location**: `src/main.cpp` (lines 789–817, 835–856)
*   **Analysis**:
    - The headless loop performs:
      1. Copy `particleBuffer` to `stagingBuffer` via `vkCmdCopyBuffer` (Transfer Read).
      2. Host wait on fence to ensure transfer is complete.
      3. Compute dispatch in the next frame writing to `particleBuffer` (Compute Write).
    - There is no pipeline barrier between the Transfer Read of the previous frame and the Compute Write of the next frame.
    - While the host-side fence wait synchronizes execution, it does not flush or invalidate GPU caches.
*   **Impact**: Potential data race / cache incoherency on architectures where Vulkan queues or memory caches are not implicitly synchronized by host fence waits.

---

## 2. Refined Adversarial Test Verification

The proposed test suite has been refined in `/home/kraken/Devel/Space-Sim/.agents/challenger_m5_tier5_2_r/proposed_tests.py` to enforce physics-based correctness assertions. 

Running this suite on the current implementation yields the following failures:

### 1. `test_T5_IDENTICAL_COORDINATES_DROP` (FAIL)
- **Assertion**: Verifies that 3 particles spawned at `0.0, 0.0` merge into a single particle of mass 30.0.
- **Actual**: Fails with `AssertionError: 3 != 1`. The active particle count remains 3 because particles are silently dropped during identical coordinate tree splitting.

### 2. `test_T5_WARP_DEADLOCK_DENSE_SPAWN` (FAIL)
- **Assertion**: Verifies that 1000 overlapping particles merge (active particles decrease below 500).
- **Actual**: Fails with `AssertionError: 1000 not less than 500`. No particles merge because warp contention and spin-wait timeouts cause massive silent particle dropping.

### 3. `test_T5_QUADTREE_EXHAUSTION_STRESS` (PASS)
- **Result**: Completes execution successfully. Note that memory safety violations (OOB writes) on node exhaustion do not cause hard crashes on the test GPU due to default driver robustness features (e.g. Mesa's `robustBufferAccess` discarding out-of-bounds writes).

### 4. `test_T5_MASS_CONSERVATION_COLLISION` (PASS)
- **Result**: Verifies that a simple 2-body head-on collision conserves mass. Within a single warp, execution is lock-step, preventing the parallel write race from manifesting.

### 5. `test_T5_NAN_COORDINATE_PROPAGATION` (PASS)
- **Result**: Confirming that NaN coordinates do not propagate to normal particles due to IEEE 754 comparison rules (`nan < 0.5` evaluating to false).
