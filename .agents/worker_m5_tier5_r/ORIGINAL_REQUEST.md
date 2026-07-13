## 2026-07-04T13:03:09Z
You are worker_m5_tier5_r, a teamwork_preview_worker agent.
Your working directory is /home/kraken/Devel/Space-Sim/.agents/worker_m5_tier5_r/.
Your task:
1. Initialize your BRIEFING.md and progress.md in your working directory.
2. Read Challenger 2's gap report and proposed tests at:
   - /home/kraken/Devel/Space-Sim/.agents/challenger_m5_tier5_2_r/gap_report.md
   - /home/kraken/Devel/Space-Sim/.agents/challenger_m5_tier5_2_r/proposed_tests.py
3. Integrate the 5 Tier-5 adversarial tests from Challenger 2's proposed_tests.py into the main test suite at /home/kraken/Devel/Space-Sim/test/test_runner.py. Add them as a new test class `Tier5AdversarialCoverageHardening` inheriting from `BaseSpaceSimTest`.
4. Implement the fixes for the 5 identified correctness and safety gaps in the production code:
   - Gap 1: Memory Safety & Out-Of-Bounds Writes on Node Pool Exhaustion
     - In src/shaders/quadtree_insert.comp: when newBase + 3 >= 2000000, call atomicMin(nodeCounter, 2000000) and initialize parents/indices for the nodes to prevent propagation:
       for (uint q = 0; q < 4; q++) {
           uint idx = newBase + q;
           if (idx < 2000000) {
               nodes[idx].parent = -1;
               nodes[idx].particleIndex = -2;
               nodes[idx].totalMass = 0.0;
               nodes[idx].readyCount = 999;
           }
       }
     - In src/shaders/quadtree_summarize.comp: check `if (nodeIdx >= 2000000) return;` and in the parent propagation loop check `if (currParent < 0 || currParent >= 2000000) break;`.
   - Gap 2 & 4: Silent Particle Drop at Max Quadtree Depth & Warp Lock-Step Deadlock
     - In src/shaders/quadtree_insert.comp: Replace the spin-wait loop in Case 2 (internal node) with a lock-free retry mechanism that resets curr to root (curr = 0, centerX = rootCenterX, centerY = rootCenterY, halfSize = rootHalfSize, depth = 0) and increments a retry counter (abort if retries >= 100).
     - In src/shaders/quadtree_insert.comp Case 2 and Case 3, if depth becomes 32 (max depth), write nodes[curr].particleIndex = int(index) and break to ensure the particle is written to the max-depth leaf node and not dropped.
   - Gap 3: Collision Mass and Momentum Non-Conservation
     - In src/shaders/particle_bh.comp: Declare the Particle struct with int array fields instead of vec4, e.g.:
       struct Particle {
           int position[4];
           int velocity[4];
       };
       Write getter/setter helper functions using intBitsToFloat and floatBitsToInt.
       Implement a thread-safe collision resolution: when absorbing, the absorber atomically sets the other particle's mass to 0.0 using atomicExchange. If the old mass was > 0.0, the absorber updates its own mass and velocity.
       At the end of the physics simulation, the particle writes back its new state to global memory ONLY if its mass has not been set to 0.0 (by using atomicCompSwap comparing global mass with its starting mass, aborting write-back if it fails).
   - Gap 5: Missing Vulkan Write-After-Read Barrier
     - In src/main.cpp: In the headless loop, before calling g_ParticleSystem.compute, add a vkCmdPipelineBarrier to transition VK_ACCESS_TRANSFER_READ_BIT to VK_ACCESS_SHADER_WRITE_BIT for pipeline stage VK_PIPELINE_STAGE_TRANSFER_BIT to VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT.
5. Compile and build the project using build.sh.
6. Run the entire test suite (using python3 test/test_runner.py) and confirm that all 65 tests pass.
7. Write a detailed handoff.md and report back to your parent (conversation ID: f2f68121-7bc3-4e89-a3d9-528c96360a70) with the paths to files modified and the test results.
