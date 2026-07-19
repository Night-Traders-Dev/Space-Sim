# Architecture

## Overview

Space-Time Simulation Sandbox is a GPU-driven N-body simulation where all physics runs on the GPU via Vulkan compute shaders, and all rendering uses Vulkan graphics pipelines. The host (C++) manages Vulkan resources, ImGui UI, camera controls, and particle spawning.

## Shader Pipeline (per frame)

```
1. octree_reset.comp       Clear octree root node
2. octree_insert.comp      Insert all particles into octree cells
3. octree_summarize.comp   Bottom-up center-of-mass calculation
4. particle_bh.comp        Barnes-Hut gravity, time dilation, GW loss, classification
5. (barrier)               Compute → graphics
6. particle.vert/frag      Render particles as procedural point sprites
7. grid.vert/frag          Render spacetime curvature grid (optional)
8. ImGui overlay           UI rendering
```

## Particle System (`ParticleSystem` class)

### Particle Buffer

- `VkBuffer particleBuffer` — GPU-only SSBO, up to `maxParticles` (1,000,000)
- Each particle = 48 bytes: `pos[4] (xyz+mass)`, `vel[4] (xyz+age)`, `dat[4] (type+seed+radius+temp)`
- Staging buffer for CPU readback (selection, info display)

### Octree Buffers

- `VkBuffer nodeBuffer` — 2,000,000 nodes × 64 bytes each (128 MB). Each node: `vec4 com` + `int children[8]` + `int parent + particleCount + particleIndex + ready`
- `VkBuffer counterBuffer` — single `int32` node count

### Descriptor Set Layout

| Binding | Resource | Stages |
|---------|----------|--------|
| 0 | `particleBuffer` | Compute + Vertex + Fragment |
| 1 | `nodeBuffer` | Compute + Vertex |
| 2 | `counterBuffer` | Compute + Vertex |

Bindings 1 and 2 include `VK_SHADER_STAGE_VERTEX_BIT` so the grid vertex shader can read the octree.

### Pipelines

| Pipeline | Topology | Push Constants |
|---|---|---|
| `graphicsPipeline` (particles) | `POINT_LIST` | 64 bytes (mat4 viewProj) |
| `gridPipeline` | `LINE_LIST` | 96 bytes (mat4 + 8 floats) |
| `computePipeline` (physics) | — | (via specialization constants) |

### Grid Vertex Count

```
gridVertexCount = SHELLS * SEGS * SEGS * 6
                = 8 * 32 * 32 * 6 = 49,152
```

Broken down:
- 8 spherical shells
- 32 × 32 quads per shell
- 6 vertices per quad (2 triangles × 3 vertices)

### Spawning

`spawnParticle(cmd, index, x, y, z, mass, vx, vy, vz)` writes a `Particle` struct to the GPU buffer via `vkCmdUpdateBuffer`. Batch spawns support up to 200 particles per frame with circular spread in XY and Z offset.

---

## Camera System (`OrbitCamera` class)

### State

| Member | Type | Default | Description |
|---|---|---|---|
| `target` | `glm::vec3` | `(0,0,0)` | Orbit center |
| `distance` | `float` | `70.0` | Orbit radius (clamped ≥ 0.001) |
| `yaw` | `float` | `0.0` | Horizontal orbit angle (radians) |
| `pitch` | `float` | `0.7` | Vertical orbit angle (radians, clamped ±89°) |

### Coordinate system

- +X = right
- +Y = up
- +Z = toward viewer (right-handed)

### View matrix

```
camPos = target + orbitalOffset
orbitalOffset = (distance * cos(pitch) * sin(yaw),
                 distance * sin(pitch),
                 distance * cos(pitch) * cos(yaw))
view = lookAt(camPos, target, (0,1,0))
```

### Camera-local movement

Basis vectors derived from the spherical orbit:

```
forward = normalize(target - camPos)      // view direction
right   = normalize(cross(forward, up))  // horizontal
up      = cross(right, forward)          // camera-local up
```

WASD moves `target` along `(forward, right)`, R/F moves along `(up)`.

### Mouse projection (`screenToWorld`)

Projects a screen-space NDC point onto a 3D plane through `target` perpendicular to `viewDir`. Used for cursor position in world space for spawning and selection.

### Pan

Middle-drag or left-drag (non-spawn mode) moves the target in camera-local space:

```
panScale = 2 * distance * tan(fov/2)
target -= right * (dx / screenW) * panScale * aspect
target += up    * (dy / screenH) * panScale
```

---

## UI Components

### Main Toolbar

- **Simulation controls**: Time Scale slider, Gravity slider, Stop button
- **Toggles**: Show Grid, GW Visualization, Relativistic Effects
- **Spawn buttons**: Spiral Galaxy, Gas Cloud, Clear
- **Spawn Particle tool**: Mass input with unit dropdown (Earth/Solar/Jupiter/kg/g/µg), velocity sliders (X/Y/Z)

### Info Panel

Appears on selection. Displays:
- Object name/type
- Mass (in M☉/M_Jup/M_Earth/kg)
- Radius
- Temperature
- Velocity (3 components)
- **Time Dilation factor**

### Offscreen Preview

256×256 render of the selected object. Auto-rotates (yaw += 0.005 rad/frame) and auto-zooms based on object radius.

### Mass Unit Conversion

| Unit | Symbol | Value (sim units) |
|---|---|---|
| Earth | M_E | 1.0 |
| Solar | M☉ | 332,946 |
| Jupiter | M_Jup | 317.8 |
| Kilogram | kg | 1.674 × 10⁻²⁵ |
| Gram | g | 1.674 × 10⁻²⁸ |
| Microgram | µg | 1.674 × 10⁻³¹ |

---

## Grid Shader (`grid.vert` / `grid.frag`)

### Vertex shader

Generates 49,152 vertices from `gl_VertexIndex`:
- 8 concentric spherical shells
- 32 latitudinal × 32 longitudinal segments per shell
- 6 vertices per quad (2 triangles × 3 vertices)
- Total: 8 × 32 × 32 × 6 = 49,152 vertices

Each vertex position is computed in spherical coordinates, then offset by the camera target position (`camX, camY, camZ`) to follow the viewport center in full 3D.

### Displacement computation

```glsl
float pot = 0;
for (int i = 1; i < min(nodeCount, 500); i++) {
    vec3 d = node[i].com.xyz - wp;
    float dist = length(d) + 1.0;
    pot += node[i].com.w / dist;
}
float disp = pot * strength;
```

- `wp` = vertex world position on spherical shell
- `strength = G * 0.002` (gravity × tuning factor)
- GW ripples added when enabled: `wave = sin(d * 0.5 − t * 2.0) * 0.3 * exp(−d * 0.008)`
  - `d` = distance from camera target (spherical waves)
- Radial displacement applied: `wpDisp = wp + normalize(wp - center) * disp`

### Time dilation overlay

```glsl
float td = 1.0 / sqrt(max(1.0 - min(pot * 0.0005, 0.99), 0.01));
```

Passed to fragment shader as `outTimeDil`. Shells turn red where `td > 1.05`.

---

## Physics Shader (`particle_bh.comp`)

Per-particle logic executed every frame:

1. **Octree traversal**: Walk the Barnes-Hut tree, accumulate gravitational acceleration
2. **Time dilation**: `dt_eff = dt * sqrt(max(1 − sum(m/r) * 0.001, 0.01))`
3. **Gravity update**: `v += a * dt_eff`, `pos += v * dt_eff`
4. **GW energy loss**: `v *= (1 − min(|a|² * 1e−6, 0.1))`
5. **Classification**: Set `dat[0]` based on mass thresholds
6. **Gas physics**: SPH pressure, hydrogen self-gravity, coalescence
7. **Collisions**: Merging/fragmentation when particles overlap

---

## Dependencies

| Library | Version | Purpose |
|---|---|---|
| Vulkan SDK | 1.3+ | GPU compute + graphics |
| GLFW | 3.4 | Window + input |
| GLM | 0.9.9.8 | Math (vectors, matrices, lookAt, perspective) |
| Dear ImGui | 1.90.9 | UI overlay |
| glslc | (in SDK) | Shader compilation |

---

## Build System

`CMakeLists.txt` fetches all dependencies via `FetchContent`. The `build.sh` script:

1. Compiles all `.comp`, `.vert`, `.frag` shaders to SPIR-V via `glslc`
2. Runs CMake configure + build
3. Launches the executable
