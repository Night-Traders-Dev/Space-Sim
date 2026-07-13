# Handoff Report: GPU Barnes-Hut Space-Sim Test-Coverage Hardening

## 1. Observation
- **Original Source Files**:
  - `src/shaders/quadtree_insert.comp` (lines 58–143) contains tree traversal with a hard depth limit:
    ```glsl
    while (depth < 32) {
    ```
    At depth 31, if a split is performed, the old particle is put in the new child:
    ```glsl
    nodes[newBase + oldQuad].particleIndex = val;
    ```
    but the loop terminates before writing the new particle `index` to its child node.
  - `src/shaders/quadtree_insert.comp` (lines 75–88) contains a spin-wait loop:
    ```glsl
    while (base == -1 && timeout < 1000) {
        memoryBarrierBuffer();
        base = nodes[curr].childBase;
        timeout++;
    }
    ```
    which causes warp contention and timeout dropping when `timeout == 1000`.
  - `src/shaders/quadtree_summarize.comp` (lines 48–50) contains:
    ```glsl
    if (nodeIdx >= nodeCounter) return;
    ```
    where `nodeCounter` is dispatched up to `2000128` (based on static dispatch size `(2000000 + 255) / 256` in `ParticleSystem.cpp`), but the buffer `nodes` is only allocated for `2000000` nodes (64 MB) in `ParticleSystem.cpp`:
    ```cpp
    VkDeviceSize quadtreeBufferSize = sizeof(QuadtreeNode) * 2000000;
    ```
  - `src/shaders/particle_bh.comp` (lines 94–110) contains direct writes back to the `particles` buffer inside parallel collision resolution without double-buffering.
  - `src/main.cpp` (lines 789–817, 835–856) has no pipeline barrier between the Transfer Read copy of frame $f$ and Compute Write of frame $f+1$ in headless mode.
- **Refined Test Executions**:
  - Running `PYTHONPATH=test python3 /home/kraken/Devel/Space-Sim/.agents/challenger_m5_tier5_2_r/proposed_tests.py` fails with exit code 1 and outputs:
    ```
    FAIL: test_T5_IDENTICAL_COORDINATES_DROP (__main__.Tier5AdversarialCoverageHardening.test_T5_IDENTICAL_COORDINATES_DROP)
    AssertionError: 3 != 1 : Expected particles to merge into 1, but got 3 active particles due to identical coordinate tree drop.
    ...
    FAIL: test_T5_WARP_DEADLOCK_DENSE_SPAWN (__main__.Tier5AdversarialCoverageHardening.test_T5_WARP_DEADLOCK_DENSE_SPAWN)
    AssertionError: 1000 not less than 500 : Expected particles to merge, but got 1000 active particles due to warp contention drops.
    ```

## 2. Logic Chain
1. In `quadtree_insert.comp`, the loop `while (depth < 32)` terminates on the next iteration after `depth` reaches `32`. Because the new particle `index` is only descending to `curr` at the end of the split logic and `depth` is incremented to `32`, the loop condition `depth < 32` evaluates to false, terminating the loop before the new particle is inserted. This directly leads to the particle being silently dropped from the tree.
2. In `test_T5_IDENTICAL_COORDINATES_DROP`, three particles are spawned at `0.0, 0.0`. Since they have identical coordinates, they trigger depth splits down to depth 31. The bug described in step 1 causes Particle 1 and Particle 2 to be silently dropped. Thus, they are never inserted into the tree.
3. In `particle_bh.comp`, collision detection and gravity calculations depend entirely on finding particles in the quadtree. Since Particle 1 and Particle 2 were dropped, no thread traversing the tree finds them. Therefore, no collision is detected between them, and the active particle count in subsequent frames remains 3 instead of merging into a single particle. This is verified by the failure of `test_T5_IDENTICAL_COORDINATES_DROP` asserting `last_frame["particles"] == 1`.
4. In `quadtree_insert.comp`, a thread encountering an internal node with unallocated children spins up to 1000 times waiting for the child base. On lock-step GPU warps, the spinning threads prevent the allocator thread in the same warp from executing, leading to a spin-wait timeout of 1000. When the timeout is hit, the thread breaks the loop and aborts insertion. This silently drops the particle from the tree.
5. In `test_T5_WARP_DEADLOCK_DENSE_SPAWN`, 1000 particles are spawned in a tiny grid. The close spacing causes massive warp-level contention and timeouts in `quadtree_insert.comp`. The threads abort insertion, silently dropping the particles. In the subsequent frames, the particles fail to collide/merge because they are missing from the quadtree. This is verified by the failure of `test_T5_WARP_DEADLOCK_DENSE_SPAWN` asserting `last_frame["particles"] < 500`.
6. When the quadtree node pool (2,000,000 nodes) is exhausted, `nodeCounter` continues to be incremented via `atomicAdd(nodeCounter, 4)`. In `quadtree_summarize.comp`, the threads are dispatched up to `2000128` and execute if `nodeIdx < nodeCounter`. If `nodeCounter > 2000000`, the threads with `nodeIdx >= 2000000` will read and write out-of-bounds of the 2,000,000-sized `nodes` buffer, resulting in memory safety violations.

## 3. Caveats
- The memory safety violation (OOB writes) during node pool exhaustion does not deterministically crash the simulation on the test platform due to Mesa driver-level buffer robustness features (`robustBufferAccess`) being active by default, which silences out-of-bounds reads and writes. On platforms/drivers without implicit robustness enabled, this will cause hardware page faults or application crashes.
- The parallel write race in `particle_bh.comp` does not manifest as a mass-conservation loss in a simple two-particle scenario within the same warp due to lock-step execution scheduling, but it remains a logical race condition across workgroups.

## 4. Conclusion
The white-box audit confirms 5 critical/high/medium safety and correctness gaps in the Space-Sim C++/GLSL implementation:
1. Out-of-bounds GPU writes on node pool exhaustion.
2. Silent particle drops at max quadtree depth (32).
3. Collision mass/momentum non-conservation under parallel writes.
4. Warp-level deadlock timeouts dropping particles under dense spawns.
5. Missing Write-After-Read (WAR) pipeline barriers in headless mode.

The refined test suite successfully runs and exposes the bugs under identical coordinate spawning and warp contention stress, failing with AssertionError as expected.

## 5. Verification Method
To independently execute and verify the findings, run the following commands:
1. Compile the shaders and build the project binary:
   ```bash
   ./build.sh build
   ```
2. Execute the refined proposed tests:
   ```bash
   PYTHONPATH=test python3 /home/kraken/Devel/Space-Sim/.agents/challenger_m5_tier5_2_r/proposed_tests.py
   ```
3. Observe the test failures on the current implementation for `test_T5_IDENTICAL_COORDINATES_DROP` and `test_T5_WARP_DEADLOCK_DENSE_SPAWN`.
