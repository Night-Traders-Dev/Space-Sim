# Space-Time Simulation Sandbox

![Vulkan](https://img.shields.io/badge/Vulkan-1.3-red?style=for-the-badge&logo=vulkan)
![C++](https://img.shields.io/badge/C++-20-blue?style=for-the-badge&logo=c%2B%2B)
![License](https://img.shields.io/badge/License-MIT-green?style=for-the-badge)

A high-performance, GPU-accelerated space N-body simulation sandbox with realistic gas dynamics, procedural celestial rendering, and star formation. Built with C++20, Vulkan 1.3, and Dear ImGui.

## Features

### Gas Dynamics & Star Formation
- **Four gas species**: Hydrogen, Helium, Nitrogen, Oxygen — each with distinct visual colors (H-alpha red, He pale yellow, N blue-purple, O green-blue)
- **SPH gas pressure**: Smooth particle hydrodynamics repulsion proportional to local gas density
- **Hydrogen self-gravity**: Extra gravitational attraction between hydrogen particles simulates molecular cloud collapse
- **Star formation**: Hydrogen gas that accumulates enough mass under self-gravity ignites into a star
- **Gas coalescence**: Nearby hydrogen particles merge, feeding mass into protostars
- **Gas cloud spawning**: "Spawn Gas Cloud" button creates 500 hydrogen particles at the mouse cursor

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
- **General Relativity**: 1/r⁴ correction term near supermassive bodies
- **Roche limit**: Small bodies fragment near massive objects
- **Collision physics**: Mass-dependent merging (absorb lighter) and fragmentation (similar-mass breakup)
- **Star life cycles**: Stars burn fuel, go supernova → black hole
- **Infinite universe**: No boundary walls, camera can zoom out forever

### Interactive Sandbox
- Spawn spiral galaxies or hydrogen gas clouds
- Left-click particle spawning with configurable mass and velocity
- Spacebar repulsion force
- Real-time time scale and gravity controls
- Free camera: WASD pan, Q/E zoom, right-click orbit
- "Stop All Motion" freezes all particles instantly

### Procedural Rendering
- Every object type has a unique procedural fragment shader texture
- Stars: FBM noise surface, temperature color, corona, bloom
- Planets: Banded gas giants or rocky with vegetation, atmospheric glow, shadow terminator
- Moons: Multi-crater system on procedural terrain
- Gas: Diffuse nebula structures with element emission colors
- Velocity Doppler shift overlay on all objects
- Gravitational lensing grid background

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
| W / S | Pan camera forward / backward |
| A / D | Pan camera left / right |
| Q / E | Zoom out / in |
| Mouse wheel | Zoom in / out |
| Left drag | Pan camera |
| Right drag | Orbit camera |
| Left click (spawn mode) | Spawn particle |
| Space (hold) | Repel particles |

## UI Panel

- **Time Scale**: Slow down or speed up simulation (0–10x)
- **Gravity (G)**: Adjust gravitational constant
- **Relativistic Effects**: Toggle GR corrections
- **Spawn Spiral Galaxy**: Reset to galaxy with black hole
- **Stop All Motion**: Freeze all particle velocities
- **Spawn Gas Cloud**: Create 500 hydrogen particles at cursor
- **Spawn Particle Tool**: Enable click-to-spawn with custom mass/velocity

## Architecture

- C++ host code handles Vulkan setup, ImGui UI, camera, and particle spawning
- GPU compute shaders handle all physics: octree construction, Barnes-Hut traversal, gas dynamics, star formation
- GPU vertex/fragment shaders handle procedural rendering of each celestial object type
- All particle data lives in a single GPU SSBO (up to 1,000,000 particles × 48 bytes each)

### Shader Pipeline

1. `octree_reset.comp` — Reset octree root node
2. `octree_insert.comp` — Insert all particles into octree
3. `octree_summarize.comp` — Bottom-up center-of-mass summary
4. `particle_bh.comp` — Barnes-Hut gravity + gas physics + type classification
5. `particle.vert` / `particle.frag` — Procedural point sprite rendering
6. `grid.vert` / `grid.frag` — Camera-relative grid with gravitational lensing
