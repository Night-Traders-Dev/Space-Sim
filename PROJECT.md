# Project: GPU Barnes-Hut Space-Sim

## Architecture
- **Host Application (C++)**: Main entry point in `src/main.cpp`, manages window, UI (ImGui), and Vulkan rendering/compute loops.
- **Particle System Manager (`ParticleSystem.hpp` / `ParticleSystem.cpp`)**: Handles Vulkan initialization, buffer management, compute pipelines, and layout bindings.
- **Compute Pipelines**:
  - Clear Pipeline: Resets quadtree buffers before building.
  - Build Pipeline (New): Inserts particles into the GPU quadtree.
  - Summarize Pipeline (New): Bottom-up reduction of mass and center-of-mass.
  - Physics/Gravity Pipeline (`particle.comp`): Traverses the quadtree to compute gravity forces and handle collisions.

## Milestones
| # | Name | Scope | Dependencies | Status |
|---|---|---|---|---|
| 1 | Exploration & Design | Research quadtree representation on GPU, design shaders and buffers, check compilation. | None | DONE |
| 2 | Host Code Refactoring | Create Quadtree Vulkan buffers, allocate descriptors, initialize pipeline layouts. | M1 | DONE |
| 3 | GPU Tree Construction | Implement Clear, Build, and Summarize compute shaders. | M2 | DONE |
| 4 | Physics Tree Traversal | Update `particle.comp` to traverse the quadtree, compute gravity, and handle collisions. | M3 | DONE |
| 5 | Verification & Optimization | Run validations, verify correctness, benchmark at 1M particles, optimize workgroups. | M4 | IN_PROGRESS |

## Code Layout
- `src/main.cpp` - Application entry point, window and UI management, rendering loop.
- `src/ParticleSystem.hpp` & `src/ParticleSystem.cpp` - Host Vulkan management, pipeline and buffer creations.
- `src/shaders/` - GLSL compute and graphics shaders.
- `build.sh` - Compilation script.

## Interface Contracts
### C++ ↔ GPU Compute Shaders
- **Particle Buffer**: Binding 0. Array of `struct Particle { vec4 position; vec4 velocity; }`.
- **Quadtree Node Buffer**: Binding 1 (New). Array of nodes.
- **Quadtree Allocation Counter**: Binding 2 (New). Dynamic allocator for nodes.
- **Push Constants**: Used to pass timestep (`dt`), gravity coefficient (`G`), active particle count, mouse input, and quadtree root bounds.

## Future Milestones (Backlog)
Once the GPU Barnes-Hut quadtree core architecture is fully stabilized and verified, the following realism features will be implemented:
| # | Feature Name | Description | Status |
|---|---|---|---|
| F1 | Roche Limits & Ring Systems | Particle fragmentation when getting too close to massive bodies. | BACKLOG |
| F2 | SPH Gas & Nebulas | Smoothed-Particle Hydrodynamics for simulating gas and nebulas. | BACKLOG |
| F3 | Doppler Shift Rendering | Redshift/Blueshift rendering based on particle relative velocities. | BACKLOG |
| F4 | Star Life Cycles & Supernovas | Massive particles turn into stars and explode as supernovas. | BACKLOG |
| F5 | General Relativity | Space-Time Curvature and Gravitational Lensing simulation. | BACKLOG |

