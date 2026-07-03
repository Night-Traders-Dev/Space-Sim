# Space-Time Simulation Sandbox

![Vulkan](https://img.shields.io/badge/Vulkan-1.3-red?style=for-the-badge&logo=vulkan)
![C++](https://img.shields.io/badge/C++-20-blue?style=for-the-badge&logo=c%2B%2B)
![License](https://img.shields.io/badge/License-MIT-green?style=for-the-badge)

A high-performance, GPU-accelerated Space-Time N-Body simulation sandbox built with C++, Vulkan, and ImGui.

## Features
- **O(N^2) GPU Compute Pipeline**: Computes gravitational forces for up to 1,000,000 particles in real-time.
- **Relativistic Space-Time Grid**: A procedurally generated background grid that visually warps and bends around gravitational masses.
- **Interactive Sandbox**:
  - Spawn spiral galaxies with a central supermassive black hole.
  - Dynamically clear and place custom celestial bodies (planets, stars, black holes).
  - Dial in specific mass and velocity vectors for new orbital bodies.
  - Real-time time scaling, global gravity constants, and relativistic toggles.

## Build Instructions
Ensure you have CMake, Vulkan SDK, and a C++20 compatible compiler installed.

```bash
# Clean, Build, and Compile Shaders
./build.sh all

# Run Simulation
./build.sh run
```

## Controls
- **Left Click**: Spawn a particle at your cursor with the mass and velocity specified in the UI panel.
- **Right Click**: Emit a repulsive force to push particles away.
- **UI Panel**: Adjust rendering settings, particle counts, and physics constants.
