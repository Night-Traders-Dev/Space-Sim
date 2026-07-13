# Original User Request

## Initial Request — 2026-07-03T22:47:00Z

# Teamwork Project Prompt — Draft

> Status: Launched
> Goal: Wait for the teamwork multi-agent system to complete the task

Refactor the existing Space-Sim N-body sandbox engine to use a dynamic GPU Barnes-Hut quadtree algorithm in Vulkan for O(N log N) performance, allowing up to 1,000,000 particles at 60 FPS.

Working directory: ~/Devel/Space-Sim
Integrity mode: development

## Requirements

### R1. GPU Barnes-Hut Architecture
Implement a multi-pass compute pipeline that allocates and builds a spatial quadtree on the GPU every frame using atomic operations.

### R2. O(N log N) Gravity Computation
Update the physics compute shader to traverse the generated tree for gravity calculations, replacing the existing O(N^2) direct summation. The team is free to decide the optimal Multipole Acceptance Criterion parameters.

### R3. Performance
The simulation must sustain high frame rates when simulating 1,000,000 particles on modern GPU hardware.

## Acceptance Criteria

### Verification
- [ ] Code compiles successfully via `./build.sh build`.
- [ ] Simulation executable runs without crashing or triggering Vulkan Validation Layer errors.
- [ ] Visual accuracy matches the expected chaotic N-body behavior.

---
*Next: when approved → delegate via invoke_subagent (see Delegation Protocol)*

## Follow-up — 2026-07-03T22:53:58Z

The USER has requested that we add the following 5 realism features to the simulation:
1. Roche Limits & Ring Systems (fragmentation of particles getting too close to massive bodies).
2. SPH (Smoothed-Particle Hydrodynamics) for Gas & Nebulas.
3. Doppler Shift (Redshift/Blueshift rendering based on relative velocity).
4. Star Life Cycles & Supernovas (Massive particles turn into stars and explode).
5. General Relativity (Space-Time Curvature / Gravitational Lensing).

Please add these to your project backlog as Milestone 3 or future features to implement once the current Barnes-Hut GPU architecture is fully stabilized and working.
