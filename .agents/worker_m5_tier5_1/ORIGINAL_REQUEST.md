## 2026-07-04T13:05:26Z

You are the Worker (teamwork_preview_worker) for the Space-Sim N-body refactoring Tier 5 Adversarial Coverage Hardening.
Your working directory is `/home/kraken/Devel/Space-Sim/.agents/worker_m5_tier5_1/`.

Your tasks:
1. Initialize `progress.md` and `BRIEFING.md` in your working directory.
2. Read the global project description at `/home/kraken/Devel/Space-Sim/PROJECT.md` and the scope at `/home/kraken/Devel/Space-Sim/.agents/sub_orch_m5_tier5/SCOPE.md`.
3. Read Challenger 2's gap report at `/home/kraken/Devel/Space-Sim/.agents/challenger_m5_tier5_2_v2/gap_report.md` and proposed tests at `/home/kraken/Devel/Space-Sim/.agents/challenger_m5_tier5_2_v2/proposed_tests.py`.
4. Integrate the 5 new Tier 5 adversarial test cases from Challenger 2 into `test/test_runner.py`. Ensure they are properly defined under the class `Tier5AdversarialCoverageHardening` and can be run using the standard Python unittest runner.
5. Audit and modify the production codebase (`src/shaders/quadtree_insert.comp`, `src/shaders/quadtree_summarize.comp`, `src/shaders/particle_bh.comp`, `src/ParticleSystem.cpp`, `src/ParticleSystem.hpp`) to fix the identified bugs, race conditions, and safety violations:
   - **Quadtree Node Pool Exhaustion memory safety**: Ensure that allocating nodes past the 2,000,000 node pool limit does not write or read out of bounds on the GPU in either the insert shader or the summarize shader. Clamp work dispatches or wrap node index checks in both host and compute shaders.
   - **Collision Mass and Momentum Conservation**: Fix the collision race condition where parallel threads resolving mergers can read stale/zeroed-out particle states, losing mass/momentum. Implement robust atomic or double-buffered / staging-based resolution to guarantee conservation of total mass.
   - **Warp Spin-Wait Contention Timeout / Tree Drop**: Optimize the spin-lock wait loops in tree insertion to prevent warp serialization hangs, and ensure that particles are not dropped on timeout or depth limits, or if they are, they are handled safely without violating mass conservation.
   - **Any other bugs** exposed by the new Tier 5 tests or existing tests.
6. Verify your implementation by running the build script:
   `./build.sh build` (or matching compile commands)
   And running the full test suite:
   `python3 -m unittest test_runner` (run from the `test/` directory)
7. Make sure all 65 tests (60 existing + 5 new Tier 5 tests) compile and pass successfully.
8. Document all your changes, build command outputs, and test suite execution logs in your `handoff.md`.
9. Report your completion and send the content of `handoff.md` via `send_message` to the parent sub-orchestrator (conversation ID: f68f3d04-853a-4f43-81e3-43794e38ad38).

MANDATORY INTEGRITY WARNING — DO NOT CHEAT:
DO NOT CHEAT. All implementations must be genuine. DO NOT hardcode test results, create dummy/facade implementations, or circumvent the intended task. A Forensic Auditor will independently verify your work. Integrity violations WILL be detected and your work WILL be rejected.
