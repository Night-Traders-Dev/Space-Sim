# Scope: Milestone 2 — C++ Host and Vulkan Pipeline Refactoring

## Architecture
- **Host Code (`src/ParticleSystem.hpp` / `src/ParticleSystem.cpp`)**: Allocates the new Vulkan buffers for the Quadtree nodes and allocation counter, sets up descriptor set layouts, updates the descriptor pool and sets, and creates the pipeline layouts and pipelines for the clear, build, summarize, and physics dispatches.
- **`src/main.cpp`**: Adjusts the maximum particle settings slider and interactive spawn boundaries to handle up to 1,000,000 particles. Integrates support for command-line arguments to run in a test/headless mode (e.g. `--headless <frames>`) and outputs simulation results for verification.

## Milestones
| # | Name | Scope | Dependencies | Status |
|---|---|---|---|---|
| 2.1 | Shader Compilation & build.sh | Update `build.sh` to compile the new shaders (`quadtree_init.comp`, `quadtree_insert.comp`, `quadtree_summarize.comp`, and `particle_bh.comp`). | None | PLANNED |
| 2.2 | Buffer Allocation | Declare and create `quadtreeBuffer` and `counterBuffer` in `ParticleSystem`. | M2.1 | PLANNED |
| 2.3 | Descriptor & Pipeline Layouts | Modify descriptor set layout and pool size, and create pipeline layouts for all four compute passes. | M2.2 | PLANNED |
| 2.4 | Pipeline Initialization | Initialize the four compute pipelines using the compiled shader modules. | M2.3 | PLANNED |
| 2.5 | Main CLI & UI Refactoring | Add `--headless <frames>` option and output logging in `main.cpp`, and increase the particle slider limit to 1,000,000. | M2.4 | PLANNED |

## Interface Contracts
- **Descriptor Set**:
  - Binding 0: Particle Buffer (Storage Buffer, read/write)
  - Binding 1: Quadtree Node Buffer (Storage Buffer, read/write)
  - Binding 2: Counter Buffer (Storage Buffer, read/write)
- **Shaders**:
  - `quadtree_init.comp`
  - `quadtree_insert.comp`
  - `quadtree_summarize.comp`
  - `particle_bh.comp`
