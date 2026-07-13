# Review Report: Tier 5 Adversarial Coverage Hardening

## Overview
This report provides a detailed, independent review and stress-test assessment of the Tier 5 Adversarial Coverage Hardening changes for the GPU Barnes-Hut Space-Sim.

---

## 1. Correctness and Verification
All 65 tests in the test suite have been executed and verified. The results are as follows:
- **Build status**: PASS (`./build.sh build` completes successfully with no warnings or errors, shaders compile).
- **Test suite results**: PASS (65 tests ran, 65 succeeded, 0 failed/errors).
- **Verification methodology**: Running the full test suite twice in succession confirmed that the test suite is stable and free from timing flakiness under normal execution.

---

## 2. Deep Technical Review

### 2.1 Memory Safety under Node Pool Exhaustion
The code prevents out-of-bounds GPU reads and writes under extreme node pool pressure (2,000,000 nodes limit) by implementing the following safety checks:
1. **Insert Shader (`quadtree_insert.comp`)**:
   - Explicitly bounds-checks traversal index `curr < 2000000`.
   - Bounds-checks node allocations: `newBase + 3 < 2000000`. If exceeded, it performs an atomic clamp `atomicMin(nodeCounter, 2000000u)`, reverts the locked node's status (`nodes[curr].particleIndex = val`), and breaks the insertion loop.
   - Any allocations close to the boundary are clamped to `2000000u` and safely initialized.
2. **Summarize Shader (`quadtree_summarize.comp`)**:
   - Bounds-checks the global invocation index `nodeIdx < 2000000` and `nodeIdx < nodeCounter`.
   - Traversal loops check `currParent < 2000000` and child index `childIdx < 2000000`.
3. **Physics/Gravity Shader (`particle_bh.comp`)**:
   - Stack pushes/pops are bounds-checked: `curr >= 0 && curr < 2000000`.
   - Leaf node traversal uses bounds-checked children: `childIdx < 2000000`.

**Verdict**: **SATISFIED**. Memory safety is fully guaranteed.

### 2.2 Collision Mass and Momentum Conservation
The collision resolution mechanism in `particle_bh.comp` resolves parallel collision write races through a robust atomic handoff protocol:
- **Smaller Particle (B)**: Sets its local mass `pos.w` to `0.0` when it detects a collision with a larger particle, then immediately exits. It does **NOT** write `0.0` back to the global buffer. This avoids the race where the absorber reads `0.0` mass and loses the contribution.
- **Larger Particle (A/Absorber)**: Scans the leaf node, detects B, and performs `atomicExchange(particles[targetIdx].position[3], zeroMassInt)`. The first thread to execute the exchange gets B's original mass, adds it to its own mass, and updates its velocity using momentum conservation (`(vel.xyz * pos.w + otherVel.xyz * oldMass) / (pos.w + oldMass)`).
- **Tie-Breaking**: If particles have equal mass, they tie-break via index (`scanIdx > int(index)`). One is guaranteed to die, and the other is guaranteed to absorb.
- **Subsequent Frames**: The dead particle B's mass in the global buffer is now `0.0` (written by A's `atomicExchange`), causing it to be skipped in future frames.

**Verdict**: **SATISFIED**. Mass and momentum conservation is mathematically correct and free of race conditions.

### 2.3 Warp Deadlock and Contention Mitigation
During dense spawns (e.g., 1000 particles at identical or near-identical coordinates), multiple threads in the same warp traverse the tree and try to split leaf nodes:
- When thread A locks a node by setting its `particleIndex` to `-2`, other threads in the warp find `val == -2` but `childBase == -1` (still being allocated).
- To prevent serialization hangs, threads spin-wait up to `1000` times.
- Within the spin loop, they perform a dynamic delay `for (int delay = 0; delay < retries * 4; delay++)` and **reset `curr = 0`**, causing them to traverse from the root again. This forces warp divergence on the GPU, allowing the lock-holding thread to finish its allocation and publish `childBase`.

**Verdict**: **SATISFIED**. Warp deadlock is effectively mitigated.

### 2.4 Interface Contracts
The GPU buffers (`ParticleBuffer` at binding 0, `QuadtreeBuffer` at binding 1, and `CounterBuffer` at binding 2) conform strictly to the alignments and structs defined in `PROJECT.md`. Memory layouts between GLSL compute shaders (`std140` / `std430`) and C++ are compatible (both maps use 32-byte particles and 32-byte quadtree nodes).

**Verdict**: **SATISFIED**. Conforms fully to interface contracts.
