## 2026-07-04T07:56:29Z
You are C++ Vulkan Developer 2 (Revived). Your working directory is `/home/kraken/Devel/Space-Sim/.agents/worker_m2_2_rev/`.
Your task is to fix the synchronization bugs, implement the required command-line argument parsing, integrate JSON logging, and verify that the entire E2E test suite passes cleanly.

1. Initialize your own `progress.md` in `/home/kraken/Devel/Space-Sim/.agents/worker_m2_2_rev/progress.md`.
2. Inspect the codebase changes and review findings from `/home/kraken/Devel/Space-Sim/.agents/reviewer_m2_2/review.md`.
3. Implement the following fixes and refactorings:
   - **Fix the Lost Update Race Condition**: In `src/shaders/quadtree_insert.comp` (around line 117-125), move the insertion of the old leaf particle to the new child node so it runs *before* setting `nodes[curr].childBase = int(newBase)`. Insert a `memoryBarrierBuffer()` between the child node write and publishing `childBase`.
   - **Fix the Inter-frame WAR Hazard**: In `src/main.cpp` (before `g_ParticleSystem.compute(...)` is called in the frame loop), insert a pipeline memory barrier that synchronizes `VK_PIPELINE_STAGE_VERTEX_INPUT_BIT` (from previous frame's render pass) to `VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT` (current frame's compute pass), with access flags transitioning from `VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT` to `VK_ACCESS_SHADER_WRITE_BIT`.
   - **Refactor Command-Line Parsing**: In `src/main.cpp`, implement parsing for the following arguments with strict validation (invalid parameters or unknown flags must print error to `stderr` and exit with code 1):
     - `--headless <frames>`: specifies simulation frame count to run headless.
     - `--particles <count>`: sets active particle count. Clamp to range `[0, 1000000]`.
     - `--gravity <G>`: sets gravity `G`. Clamp to `[0, 100.0]`.
     - `--time-scale <dt>`: sets timescale factor. Clamp to `[0, 10.0]`.
     - `--galaxy`: triggers galaxy spawning. Sets count to 100,000.
     - `--clear`: clears all particles. Sets count to 0.
     - `--spawn <x> <y> <vx> <vy> <mass>`: spawns a single particle at given coordinates, velocity, and mass (clamp mass to `[1.0, 10000.0]`). Multiple `--spawn` options can be specified in order.
     - `--mouse <x> <y> <mass>`: sets mouse position and mass (clamp mass to `[-50000.0, 50000.0]`).
     - `--relativistic`: enables relativistic effects in simulation.
     - `--output <path>`: specifies output file path for JSON logging (instead of `stdout`).
   - **Implement JSON Logging**: In headless mode, format the simulation outputs as a single line of JSON per frame (either to `stdout` or to the file specified by `--output`). Each frame line must match the format:
     `{"frame": frame_index, "particles": active_particles, "p0": {"pos": [x, y, z], "vel": [vx, vy, vz], "mass": m}, ...}`
     Limit the printed particles to `min(activeParticles, 100)` to prevent massive string outputs and test timeouts.
4. Verify your implementation:
   - Configure the project with local overrides to compile offline:
     ```bash
     cmake -B build -S . \
       -DFETCHCONTENT_SOURCE_DIR_GLM=/home/kraken/Devel/Space-Sim/build/_deps/glm-src \
       -DFETCHCONTENT_SOURCE_DIR_GLFW=/home/kraken/Devel/Space-Sim/build/_deps/glfw-src \
       -DFETCHCONTENT_SOURCE_DIR_IMGUI=/home/kraken/Devel/Particle-Life/build/_deps/imgui-src
     ```
   - Build the project: `cmake --build build -j$(nproc)` and compile the shaders.
   - Run the E2E test suite:
     `python3 -m unittest test/test_runner.py`
     Confirm that all tests pass cleanly.
5. Write your handoff report to `/home/kraken/Devel/Space-Sim/.agents/worker_m2_2_rev/handoff.md`, detailing the verification results and exact test suite outputs.
6. MANDATORY INTEGRITY WARNING:
   DO NOT CHEAT. All implementations must be genuine. DO NOT hardcode test results, create dummy/facade implementations, or circumvent the intended task. A Forensic Auditor will independently verify your work. Integrity violations WILL be detected and your work WILL be rejected.
7. Send a message to the caller agent (parent) reporting completion and the path to your handoff report (conversation ID: 78ad5f23-22f9-4537-98d1-9a62557fc6c2).
