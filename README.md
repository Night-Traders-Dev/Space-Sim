# Space-Time Simulation Sandbox

![Vulkan](https://img.shields.io/badge/Vulkan-1.3-red?style=for-the-badge&logo=vulkan)
![C++](https://img.shields.io/badge/C++-20-blue?style=for-the-badge&logo=c%2B%2B)
![License](https://img.shields.io/badge/License-MIT-green?style=for-the-badge)

A high-performance, GPU-accelerated 3D space N-body simulation sandbox with curved spacetime visualization, gravitational waves, time dilation, and procedural celestial rendering. Built with C++20, Vulkan 1.3, and Dear ImGui.

## Documentation

- [**PHYSICS.md**](docs/PHYSICS.md) — Detailed formulas for gravity, time dilation, gravitational waves, and spacetime curvature
- [**ARCHITECTURE.md**](docs/ARCHITECTURE.md) — Code architecture, shader pipeline, and component overview

## Features

### Gas Dynamics & Star Formation
- **Four gas species**: Hydrogen, Helium, Nitrogen, Oxygen — each with distinct visual colors (H-alpha red, He pale yellow, N blue-purple, O green-blue)
- **SPH gas pressure**: Smooth particle hydrodynamics repulsion proportional to local gas density
- **Hydrogen self-gravity**: Extra gravitational attraction between hydrogen particles simulates molecular cloud collapse
- **Star formation**: Hydrogen gas that accumulates enough mass under self-gravity ignites into a star
- **Gas coalescence**: Nearby hydrogen particles merge, feeding mass into protostars

### Celestial Object Classification
Objects are classified by mass with procedural visual rendering:

| Mass Range | Type | Visual |
|---|---|---|
| > 5000 | Black Hole | Dark core + accretion disk glow |
| > 50 | Star | Temperature-based color (red→blue-white), corona, surface noise |
| > 10 | Planet | Gas giants (banded) or rocky (terrain + vegetation + atmosphere) |
| > 1 | Moon | Gray cratered body with rim lighting |
| > 0.3 | Asteroid | Rocky texture with speckle detail |
| > 0.01 | Gas (H/He/N/O) | Diffuse nebula with element-specific color |
| ≤ 0.01 | Comet | Icy body with velocity-aligned tail |

### Physics Engine
- **Barnes-Hut tree**: O(N log N) gravity approximation via GPU octree
- **Gravitational time dilation**: Proper-time scaling based on gravitational potential
- **Gravitational waves**: Quadrupole-approximation energy loss in tight orbits
- **General Relativity**: 1/r⁴ correction term near supermassive bodies
- **Roche limit**: Small bodies fragment near massive objects
- **Collision physics**: Mass-dependent merging (absorb lighter) and fragmentation (similar-mass breakup)
- **Star life cycles**: Stars burn fuel, go supernova → black hole
- **Infinite universe**: No boundary walls, camera can zoom out forever

### Interactive Sandbox
- Spawn spiral galaxies or hydrogen gas clouds
- Left-click particle spawning with configurable mass (Earth/Solar/Jupiter/kg) and 3D velocity
- Spacebar repulsion force
- Real-time time scale and gravity controls
- **OrbitCamera**: True 3D camera with WASD local-frame movement, right-drag orbit, middle-drag pan
- **Focus Camera**: Toggle continuous tracking of selected objects
- "Stop All Motion" freezes all particles instantly
- **Empty default scene**: Start with a clean slate and spawn what you want

### Spacetime Visualization
- **3D volumetric grid**: 8 concentric spherical shells (32×32 segments each = 49,152 vertices) showing gravitational deformation in true 3D
- **Gravitational wave visualization**: Animated spherical ripple waves radiating outward from camera target
- **Time dilation display**: Red-tinted shell overlay where time slows down
- **Color-coded curvature**: Blue (shallow) → red (deep) gradient on shell surfaces

### Procedural Rendering
- Every object type has a unique procedural fragment shader texture
- Stars: FBM noise surface, temperature color, corona, bloom
- Planets: Banded gas giants or rocky with vegetation, atmospheric glow, shadow terminator
- Moons: Multi-crater system on procedural terrain
- Gas: Diffuse nebula structures with element emission colors
- Velocity Doppler shift overlay on all objects

## Build Instructions

Requires CMake, Vulkan SDK 1.3+, and a C++20 compiler.

```bash
./build.sh all    # Clean, compile shaders, build, run
./build.sh build  # Compile shaders and build only
./build.sh run    # Run the simulation
./build.sh clean  # Remove build artifacts
```

## Controls

| Input | Action |
|---|---|
| W / S | Move camera forward / backward |
| A / D | Move camera left / right |
| R / F | Move camera up / down |
| Q / E | Zoom out / in |
| Mouse wheel | Zoom in / out |
| Right drag | Orbit camera around target |
| Middle drag | Pan camera |
| Left click (spawn mode) | Spawn particle |
| Left click (normal mode) | Select particle |
| Left drag (normal mode) | Pan camera |
| Space (hold) | Repel particles |

## UI Panel

- **Time Scale**: Slow down or speed up simulation (0–10×)
- **Gravity (G)**: Adjust gravitational constant
- **Relativistic Effects**: Toggle GR corrections
- **GW Visualization**: Toggle gravitational wave ripple display
- **Show Grid**: Toggle spacetime curvature grid
- **Spawn Spiral Galaxy**: Reset to spiral galaxy with central black hole
- **Stop All Motion**: Freeze all particle velocities
- **Spawn Gas Cloud**: Create 500 hydrogen particles at cursor
- **Spawn Particle Tool**: Enable click-to-spawn with custom mass/velocity (supports Earth/Solar/Jupiter/kg units)
- **Focus Camera**: Follow selected object continuously
- **Selected Object Info**: Real-time mass, radius, velocity, time dilation display

## Architecture

- C++ host code handles Vulkan setup, ImGui UI, camera, and particle spawning
- GPU compute shaders handle all physics: octree construction, Barnes-Hut traversal, gas dynamics, star formation, time dilation, gravitational wave energy loss
- GPU vertex/fragment shaders handle procedural rendering of each celestial object type
- All particle data lives in a single GPU SSBO (up to 1,000,000 particles × 48 bytes each)

### Shader Pipeline

1. `octree_reset.comp` — Reset octree root node
2. `octree_insert.comp` — Insert all particles into octree
3. `octree_summarize.comp` — Bottom-up center-of-mass summary
4. `particle_bh.comp` — Barnes-Hut gravity + gas physics + time dilation + gravitational wave loss
5. `particle.vert` / `particle.frag` — Procedural point sprite rendering
6. `grid.vert` / `grid.frag` — **3D volumetric** spacetime curvature grid (8 spherical shells)

### Key Source Files

| File | Purpose |
|---|---|
| `src/main.cpp` | Application loop, UI, camera controls, rendering orchestration |
| `src/Camera.hpp` / `src/Camera.cpp` | OrbitCamera: 3D orbit, local-frame movement, ray projection |
| `src/ParticleSystem.hpp` / `src/ParticleSystem.cpp` | Particle management, Vulkan resources, pipelines, spawning |
| `src/shaders/particle_bh.comp` | Main physics compute shader (gravity, time dilation, GW, classification) |
| `src/shaders/grid.vert` | **3D grid vertex shader** (8 spherical shells, deformation, GW ripples, time dilation coloring) |
| `src/shaders/grid.frag` | Grid fragment shader (color gradient, red tint overlay) |
