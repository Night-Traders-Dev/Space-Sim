# E2E Test Infra: Space-Sim N-body Refactoring

## Test Philosophy
- Opaque-box, requirement-driven. No dependency on implementation design.
- Methodology: Category-Partition + BVA + Pairwise + Workload Testing.

## Feature Inventory
| # | Feature | Source (requirement) | Description |
|---|---------|---------------------|-------------|
| F1 | Headless Execution | ORIGINAL_REQUEST R3 | Runs simulation for specified frames and exits without GUI. |
| F2 | Particle Initialization | ORIGINAL_REQUEST R1 | Set custom particle count on start. |
| F3 | Galaxy Spawning | ORIGINAL_REQUEST R3 | Spawns a spiral galaxy setup. |
| F4 | Clear Simulation | ORIGINAL_REQUEST R3 | Clears all particles. |
| F5 | Particle Spawning | ORIGINAL_REQUEST R3 | Spawn a particle with position, velocity, and mass. |
| F6 | Gravity Settings | ORIGINAL_REQUEST R2 | Customize gravity constant G. |
| F7 | Time Scale Settings | ORIGINAL_REQUEST R3 | Customize dt time scale. |
| F8 | Mouse Interaction | ORIGINAL_REQUEST R3 | Attract/repel particles at target position. |
| F9 | Relativistic Effects | C++ GUI options | Toggle relativistic physics calculation. |
| F10| Output Logging | E2E Scope | Logs simulation state (frame, particles, active positions) to file/stdout. |
| F11| Vulkan validation | ORIGINAL_REQUEST (Vulkan) | Runs without Vulkan validation layer warnings/errors. |

## CLI Argument Interface Specification
To support E2E tests, the `./build/SpaceSim` executable must support the following arguments:
- `--headless <frames>`: Run headless for N frames (required to activate E2E mode).
- `--particles <count>`: Set initial particle count.
- `--gravity <value>`: Set gravity constant G.
- `--time-scale <value>`: Set time scale dt.
- `--galaxy`: Spawn spiral galaxy at start.
- `--clear`: Clear all particles at start.
- `--spawn <x> <y> <vx> <vy> <mass>`: Spawn a particle. Can be specified multiple times.
- `--mouse <x> <y> <mass>`: Set mouse interaction position and mass.
- `--relativistic`: Enable relativistic effects.
- `--output <file>`: Write frame-by-frame JSON log to this file instead of stdout.

## Log Output Format
When running with `--headless <frames>`, the application must print frame statistics in structured JSON format (either per-frame or at the end). To facilitate real-time check, it should output a JSON line per frame:
```json
{"frame": 0, "particles": 10000, "p0": {"pos": [0.0, 0.0], "vel": [0.0, 0.0], "mass": 100.0}, "p1": {"pos": [1.0, 1.0], "vel": [0.1, -0.1], "mass": 50.0}}
```

## Test Runner Design
- **Path**: `test/test_runner.py`
- **Execution**: `python3 test/test_runner.py`
- **Behavior**: Parses test definitions, spawns `./build/SpaceSim` with corresponding arguments, captures stdout/stderr, and executes assertions.
- **Vulkan Validation Monitor**: Scan stderr for standard Vulkan validation prefixes (`[vulkan]`, `validation layer`, `ERROR`, `VkResult`).

## Test Cases

### Tier 1 - Feature Coverage (25 tests)
1. `T1_HEADLESS_1_FRAME`: Runs for 1 frame.
2. `T1_HEADLESS_10_FRAMES`: Runs for 10 frames.
3. `T1_PARTICLES_DEFAULT`: Verifies default particle count.
4. `T1_PARTICLES_100`: Runs with 100 particles.
5. `T1_PARTICLES_1000`: Runs with 1000 particles.
6. `T1_GRAVITY_ZERO`: Verifies zero gravity (no movement or straight lines).
7. `T1_GRAVITY_NORMAL`: Runs with gravity 9.81.
8. `T1_GRAVITY_HIGH`: Runs with gravity 50.0.
9. `T1_TIMESCALE_ZERO`: Runs with time-scale 0.0 (no movement).
10. `T1_TIMESCALE_NORMAL`: Runs with time-scale 1.0.
11. `T1_TIMESCALE_FAST`: Runs with time-scale 2.5.
12. `T1_SPAWN_GALAXY`: Verifies spiral galaxy spawn.
13. `T1_CLEAR_PARTICLES`: Verifies clear operation resulting in 0 particles.
14. `T1_SPAWN_SINGLE`: Spawns 1 particle.
15. `T1_SPAWN_MULTIPLE`: Spawns 2 particles.
16. `T1_MOUSE_REPEL`: Simulates repulsive mouse interaction.
17. `T1_MOUSE_ATTRACT`: Simulates attractive mouse interaction.
18. `T1_RELATIVISTIC_ON`: Runs with relativistic effects enabled.
19. `T1_RELATIVISTIC_OFF`: Runs with relativistic effects disabled.
20. `T1_OUTPUT_FILE`: Verifies logging to a redirected output file.
21. `T1_STDOUT_DEFAULT`: Verifies logging to stdout.
22. `T1_PARTICLE_COUNT_LIMIT_50000`: Runs with 50,000 particles.
23. `T1_PARTICLE_COUNT_LIMIT_100000`: Runs with 100,000 particles.
24. `T1_STABILITY_30_FRAMES`: Runs for 30 frames to check stability.
25. `T1_VULKAN_VALIDATION`: Verifies no Vulkan errors are triggered during normal run.

### Tier 2 - Boundary & Corner Cases (25 tests)
1. `T2_PARTICLES_EMPTY`: Run with `--particles 0` (boundary).
2. `T2_PARTICLES_MAX`: Run with `--particles 1000000` (max scale).
3. `T2_PARTICLES_NEGATIVE`: Reject/clamp negative particle count (e.g. `--particles -100`).
4. `T2_PARTICLES_OVER_LIMIT`: Clamp to max particles (e.g. `--particles 1000001`).
5. `T2_HEADLESS_ZERO`: Verify zero frames run with `--headless 0`.
6. `T2_HEADLESS_NEGATIVE`: Reject negative frames (e.g. `--headless -5`).
7. `T2_GRAVITY_NEGATIVE`: Repulsive gravity (e.g. `--gravity -9.81`).
8. `T2_GRAVITY_MAX`: Gravity at max slider limit (`--gravity 100.0`).
9. `T2_GRAVITY_OVER_MAX`: Clamp gravity to max (`--gravity 150.0`).
10. `T2_TIMESCALE_NEGATIVE`: Reject/handle negative time scale (`--time-scale -1.0`).
11. `T2_TIMESCALE_MAX`: Time scale at max slider limit (`--time-scale 10.0`).
12. `T2_TIMESCALE_OVER_MAX`: Clamp time scale to max (`--time-scale 15.0`).
13. `T2_SPAWN_MAX_MASS`: Spawn particle with max mass (`10000.0`).
14. `T2_SPAWN_MIN_MASS`: Spawn particle with min mass (`1.0`).
15. `T2_SPAWN_OVER_MAX_MASS`: Spawn particle with mass clamped (`20000.0`).
16. `T2_SPAWN_UNDER_MIN_MASS`: Spawn particle with mass clamped (`0.5`).
17. `T2_SPAWN_SAME_COORDS`: Spawn two particles at identical positions (`0.0, 0.0`). Check for division-by-zero.
18. `T2_SPAWN_EXTREME_COORDS_POSITIVE`: Spawn at large positive coordinate (`100000, 100000`).
19. `T2_SPAWN_EXTREME_COORDS_NEGATIVE`: Spawn at large negative coordinate (`-100000, -100000`).
20. `T2_MOUSE_MAX_REPEL`: Mouse interaction with max repulsion (`-50000`).
21. `T2_MOUSE_OVER_MAX_REPEL`: Clamp mouse mass to max repulsion (`-100000`).
22. `T2_MOUSE_EXTREME_COORDS`: Mouse interaction at large bounds (`1000000, 1000000`).
23. `T2_INVALID_ARGUMENT`: Run with unrecognized option `--invalid-flag` (should print usage, return non-zero).
24. `T2_INVALID_PARTICLE_VALUE`: Reject invalid particles type (e.g. `--particles abc`).
25. `T2_INVALID_HEADLESS_VALUE`: Reject invalid headless frames type (e.g. `--headless abc`).

### Tier 3 - Cross-Feature Combinations (5 tests)
1. `T3_GALAXY_WITH_MOUSE`: Mouse influence on spawned spiral galaxy.
2. `T3_CLEAR_AND_SPAWN`: Clear all particles first, then spawn a few specific particles.
3. `T3_GALAXY_RELATIVISTIC_HIGH_GRAVITY`: High gravity relativistic galaxy simulation.
4. `T3_SPAWN_AT_MOUSE`: Spawning a particle directly at the mouse gravity center.
5. `T3_MAX_PARTICLES_WITH_MOUSE_AND_GRAVITY`: 1M particles, custom gravity, and active mouse repulsion.

### Tier 4 - Real-World Application Scenarios (5 tests)
1. `T4_GALAXY_STABILITY_100_FRAMES`: Long-term stability of spiral galaxy (100 frames).
2. `T4_CHAOTIC_THREE_BODY`: Classic chaotic three-body orbit (200 frames).
3. `T4_MAX_PARTICLES_100_FRAMES`: Max 1,000,000 particles stability (100 frames).
4. `T4_HIGH_GRAVITY_COLLAPSE`: Simulation of collapse under high gravity.
5. `T4_HIGH_VELOCITY_DISPERSAL`: Fast dispersing particle system.
