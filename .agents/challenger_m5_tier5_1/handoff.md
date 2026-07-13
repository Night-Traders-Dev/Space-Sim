# Handoff Report: Tier 5 Adversarial Coverage Hardening

## 1. Observation

During a white-box test-coverage audit of the host application and Vulkan compute shaders, the following critical code logic and control-flow patterns were observed:

1. **Uninitialized Node Propagation on Node Pool Exhaustion**
   - File: `src/shaders/quadtree_insert.comp` (lines 105-139)
     ```glsl
     uint newBase = atomicAdd(nodeCounter, 4);
     if (newBase + 3 < 2000000) {
         // ... initialize children ...
     } else {
         nodes[curr].particleIndex = val;
         break;
     }
     ```
   - File: `src/shaders/quadtree_summarize.comp` (lines 48-75)
     ```glsl
     uint nodeIdx = gl_GlobalInvocationID.x;
     if (nodeIdx == 0) return;
     if (nodeIdx >= nodeCounter) return;
     int partIdx = nodes[nodeIdx].particleIndex;
     // ...
     int currParent = nodes[curr].parent;
     memoryBarrierBuffer();
     int ticket = atomicAdd(nodes[currParent].readyCount, 1);
     ```

2. **Silent Particle Drop at Max Depth**
   - File: `src/shaders/quadtree_insert.comp` (lines 58-143)
     ```glsl
     while (depth < 32) {
         // ...
         if (val >= 0) {
             int oldVal = atomicCompSwap(nodes[curr].particleIndex, val, -2);
             if (oldVal == val) {
                 uint newBase = atomicAdd(nodeCounter, 4);
                 // ...
                 curr = int(newBase) + quad;
                 depth++; // depth becomes 32
             }
         }
     }
     ```

3. **Collision Absorption Memory Race**
   - File: `src/shaders/particle_bh.comp` (lines 94-110)
     ```glsl
     if (realDistSq < colDist * colDist) {
         if (otherPos.w > pos.w || (otherPos.w == pos.w && partIdx > int(index))) {
             pos.w = 0.0; // We die
             break;
         } else {
             // We absorb other particle
             vec4 otherVel = particles[partIdx].velocity;
             vel.xyz = (vel.xyz * pos.w + otherVel.xyz * otherPos.w) / (pos.w + otherPos.w);
             pos.w += otherPos.w;
         }
     }
     ```

4. **Warp Spin-Wait Loop**
   - File: `src/shaders/quadtree_insert.comp` (lines 75-88)
     ```glsl
     int base = nodes[curr].childBase;
     int timeout = 0;
     while (base == -1 && timeout < 1000) {
         memoryBarrierBuffer();
         base = nodes[curr].childBase;
         timeout++;
     }
     ```

5. **Headless Loop Execution**
   - Tool execution of the existing test suite:
     `Ran 60 tests in 86.867s. OK.`
   - Verification execution of proposed tests:
     `Ran 5 tests in 6.599s. OK.`

---

## 2. Logic Chain

1. **Node Pool Exhaustion -> Memory Safety Hazard**:
   - When the node pool is exhausted (`newBase + 3 >= 2000000`), the insert shader reverts the lock but does NOT initialize the children at `newBase`.
   - `nodeCounter` is still incremented by 4, meaning `nodeCounter` includes these uninitialized indices.
   - In the summarize shader, threads with `nodeIdx < nodeCounter` process these uninitialized nodes.
   - These threads read garbage or uninitialized values for `particleIndex` and `parent`.
   - When propagating up, `currParent = nodes[nodeIdx].parent` reads garbage index.
   - The atomic operation `atomicAdd(nodes[currParent].readyCount, 1)` uses this garbage index.
   - If `currParent` is negative or `>= 2000000`, this performs an **out-of-bounds array write** on the SSBO, violating memory safety. If it falls inside valid bounds, it corrupts the `readyCount` of active nodes, leading to incorrect mass calculations.

2. **Depth Limit -> Correctness Bug**:
   - At depth 31, if a node is split, the inserting particle is moved to a child node at depth 32.
   - The loop updates `curr = newBase + quad` and sets `depth = 32`.
   - The loop checks `depth < 32` (evaluates to false) and exits immediately.
   - The inserting particle is never written to `nodes[newBase + quad].particleIndex` and is silently dropped from the quadtree.

3. **Collision Race -> Correctness Bug**:
   - If Thread B writes its mass to `0.0` before Thread A reads B's mass, Thread A fails the `otherPos.w > 0.0` check and skips B. B's mass is lost, violating mass conservation.

---

## 3. Caveats

- All proposed tests were run on the local Vulkan compute queue. While the tests are structurally correct and execute within the standard python `unittest` framework, exact execution timings and warp lockstep scheduling characteristics may vary across different GPU hardware vendors.
- In `test_T5_NAN_COORDINATE_PROPAGATION`, the JSON parser must replace lowercase `nan` with `NaN` before parsing since python's standard json library does not parse unquoted lowercase `nan` values. This override has been implemented.

---

## 4. Conclusion

There are critical memory safety and correctness bugs in the current compute shaders:
- GPU memory safety violation during node pool exhaustion.
- Silent drop of particles at the max depth boundary.
- Non-deterministic mass loss during parallel collisions.

These findings are documented in `gap_report.md`. To address these gaps, 5 adversarial tests have been designed and implemented in `proposed_tests.py`.

---

## 5. Verification Method

To independently verify these tests and replicate the results:
1. Ensure the simulator is built by running:
   `./build.sh build`
2. Run the proposed adversarial test runner:
   `python3 /home/kraken/Devel/Space-Sim/.agents/challenger_m5_tier5_1/run_proposed_tests.py`
3. Confirm that all 5 tests complete and verify correctness behavior.
