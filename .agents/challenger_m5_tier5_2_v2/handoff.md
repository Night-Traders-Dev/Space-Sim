# Handoff Report: Tier 5 Adversarial Coverage Hardening

## 1. Observation

During our independent white-box test-coverage audit of the host application and Vulkan compute shaders, the following critical code logic and control-flow patterns were observed:

1. **Uninitialized Node Propagation & Out-Of-Bounds SSBO Access**
   - File: `src/shaders/quadtree_insert.comp` (lines 105-139):
     ```glsl
     uint newBase = atomicAdd(nodeCounter, 4);
     if (newBase + 3 < 2000000) {
         // ...
     } else {
         nodes[curr].particleIndex = val;
         break;
     }
     ```
   - File: `src/shaders/quadtree_summarize.comp` (lines 48-50):
     ```glsl
     uint nodeIdx = gl_GlobalInvocationID.x;
     if (nodeIdx == 0) return;
     if (nodeIdx >= nodeCounter) return;
     ```
   - File: `src/ParticleSystem.cpp` (lines 471):
     ```cpp
     vkCmdDispatch(cmd, (2000000 + 255) / 256, 1, 1);
     ```

2. **Multipole Acceptance Criterion (MAC) Softening Limitation**
   - File: `src/shaders/particle_bh.comp` (lines 124-138):
     ```glsl
     float distSq = dot(diff, diff) + 2.0; // Softening
     float dist = sqrt(distSq);
     if (size / dist < 0.5) {
         // Approximate gravity
     } else {
         // Descend to children
     }
     ```

3. **Collision Absorption Memory Race**
   - File: `src/shaders/particle_bh.comp` (lines 94-110):
     ```glsl
     if (realDistSq < colDist * colDist) {
         if (otherPos.w > pos.w || (otherPos.w == pos.w && partIdx > int(index))) {
             pos.w = 0.0; // We die
             break;
         } else {
             // We absorb other particle
             pos.w += otherPos.w;
         }
     }
     ```

4. **Warp Spin-Wait Contention Timeout**
   - File: `src/shaders/quadtree_insert.comp` (lines 75-88):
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

5. **Headless Loop Execution Results**
   - Verification of our refined proposed tests:
     `Ran 5 tests in 6.614s. OK.`

---

## 2. Logic Chain

1. **Out-of-Bounds Memory Safety Hazard (Observation 1)**:
   - When the node pool is exhausted (`newBase + 3 >= 2000000`), the insert shader reverts the lock but does not initialize the children at `newBase`.
   - `nodeCounter` remains incremented beyond 2,000,000.
   - The summarize shader processes threads with `nodeIdx < nodeCounter`.
   - Since the workgroup dispatch size is static at 2,000,256 threads (Observation 1), threads with `nodeIdx` in range `[2,000,000, nodeCounter - 1]` execute and perform reads (`nodes[nodeIdx].particleIndex`) and potentially writes (`nodes[nodeIdx].totalMass = ...`) on indices outside the SSBO buffer boundaries.
   - Without Vulkan's robust buffer access feature enabled, this triggers undefined GPU behavior or driver page faults.

2. **MAC-Softening Collisions Block (Observation 2)**:
   - In `particle_bh.comp`, the softening factor `+ 2.0` ensures that `dist` is at least `\sqrt{2.0} \approx 1.414` (Observation 2).
   - At depth 7, the node size is `0.5`. Thus, `size / dist <= 0.5 / 1.414 \approx 0.35 < 0.5`, making the MAC check `size / dist < 0.5` **always true**.
   - As a result, the traversal never descends to check child leaf nodes below depth 6.
   - Particles that are clustered closer than depth 6 will never be individually inspected for collisions, preventing them from merging. They remain overlapping forever, as empirically verified in our identical coordinates test.

3. **Collision Race vs. Warp Contention (Observation 3 & 4)**:
   - Parallel collisions pose a theoretical race hazard where the dead state write of one particle could prevent the other particle from absorbing its mass.
   - However, our empirical testing reveals that warp spin-wait contention timeout is the dominant bug: spawning 100 pairs (200 particles) causes 60 pairs to be silently dropped from the tree during build phase due to the 1000 timeout limit (Observation 4), preventing their collisions entirely.

---

## 3. Caveats

- Testing was performed on a Vulkan compute environment on a Linux host. Exact scheduling characteristics, workgroup execution speeds, and memory write visible timings may vary across different GPU hardware architectures.
- The MAC-softening collision block is inherent to the mathematics of the Barnes-Hut traversal shader; resolving it requires modifying the MAC threshold or softening application.

---

## 4. Conclusion

The white-box audit confirms:
- **Memory Safety Vulnerability**: Out-of-bounds SSBO buffer writes on node pool exhaustion.
- **Traversal Correctness Bug**: MAC-softening math prevents individual particle leaf inspection below depth 6, blocking close-range collisions.
- **Tree Drop Bug**: Warp spin-wait contention timeout under high particle density (200+) silently drops particles from the tree, preventing mass conservation and collisions.

These gaps are fully documented in `gap_report.md`. The 5 refined adversarial tests implemented in `proposed_tests.py` expose and verify these behaviors successfully.

---

## 5. Verification Method

To verify these findings:
1. Ensure the simulation binary is compiled:
   `./build.sh build`
2. Run the proposed tests runner:
   `python3 /home/kraken/Devel/Space-Sim/.agents/challenger_m5_tier5_2_v2/run_proposed_tests.py`
3. Inspect `gap_report.md` and `proposed_tests.py` in the working directory `/home/kraken/Devel/Space-Sim/.agents/challenger_m5_tier5_2_v2/`.
