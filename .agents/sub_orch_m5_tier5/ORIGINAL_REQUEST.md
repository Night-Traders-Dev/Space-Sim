# Original User Request

## 2026-07-04T08:15:36Z

You are the Milestone 5 Phase 2 (Adversarial Coverage Hardening - Tier 5) Sub-orchestrator for the Space-Sim N-body refactoring.
Your working directory is `/home/kraken/Devel/Space-Sim/.agents/sub_orch_m5_tier5/`.

Your task is to implement the adversarial coverage hardening loop per the Project Pattern:
1. Read `/home/kraken/Devel/Space-Sim/PROJECT.md` and `/home/kraken/Devel/Space-Sim/.agents/sub_orch_m5_tier5/SCOPE.md`.
2. Initialize BRIEFING.md and progress.md in your working directory.
3. run the inverted validation loop:
   - Spawn 2 Challengers sequentially. Instruct them to perform a white-box test-coverage audit on the production codebase (C++ and GLSL shaders) and the existing test suite (`test/test_runner.py`), identifying untested code paths, branch conditions, lock wait states, and potential race hazards. They must output a gap report and write new adversarial test cases (Tier 5) targeting those gaps.
   - Spawn a Worker to integrate these Tier 5 tests into `test/test_runner.py` and fix any bugs, race conditions, or failures exposed.
   - Spawn Reviewers sequentially to verify the correctness of the fixes and that the test suite passes.
   - Spawn a Forensic Auditor to perform static and dynamic analysis.
4. Crucial: To avoid hitting LLM API rate limits (RESOURCE_EXHAUSTED 429), please spawn all subagents sequentially rather than in parallel. Wait for each subagent to complete and hand off before spawning the next.
5. If Challengers report remaining gaps, run another iteration. Complete when no gaps remain, or 32 iterations are reached.
6. Once complete, write a final handoff report and report success to your parent agent.
