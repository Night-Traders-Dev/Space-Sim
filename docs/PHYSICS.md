# Physics Simulation

## Particle Structure

Each particle is a 48-byte struct with three `vec4` fields:

```
pos[4] = { x, y, z, mass }
vel[4] = { vx, vy, vz, age/fuel }
dat[4] = { type, seed, radius, temperature }
```

- **1 sim-mass unit** = 5.972 × 10²⁴ kg (1 Earth mass)
- **1 sim-distance unit** = arbitrary; grid and camera distances are in sim units
- **1 sim-time unit** = 1 frame tick (≈0.016 s at 60 fps)

---

## Barnes-Hut Tree Algorithm

An octree partitions 3D space into hierarchical cells. Each node stores:

- `com` — center of mass `(cx, cy, cz, total_mass)`
- `children[8]` — child node indices (-1 if empty)
- `particleIndex` / `particleCount` — particles in the node

### Build pipeline (GPU compute)

1. **Reset** (`octree_reset.comp`): Clear root node
2. **Insert** (`octree_insert.comp`): Insert each particle, subdividing as needed
3. **Summarize** (`octree_summarize.comp`): Bottom-up traversal computes center of mass for each node
4. **Traverse** (`particle_bh.comp`): For each particle, traverse the tree — use node COM if far enough, descend to children otherwise

### Multipole acceptance criterion (MAC)

A node is accepted as a single source when:

```
node_size / distance < θ    (θ ≈ 0.5)
```

When accepted, the node's total mass and center of mass approximate all particles within it.

---

## Gravity

### Newtonian gravity (point mass)

```
a_i = G * Σ (m_j / r²) * r̂
```

Implemented with Barnes-Hut for O(N log N) performance.

### Gravitational softening

To prevent singularities at close range, a softening length `ε = 1.0` is added:

```
a_i = G * Σ (m_j / (r² + ε²)) * r̂
```

---

## Gravitational Potential

Used by the grid deformation shader:

```
Φ(r) = −G * Σ (m_j / r)
```

Computed per grid vertex by summing over octree nodes up to 500 entries.

---

## Time Dilation

Special-relativistic time dilation from gravitational potential, computed in `particle_bh.comp` and displayed in the UI:

```
dt_eff = dt * sqrt(max(1 − Σ(m/r) · 0.001, 0.01))
```

- Σ(m/r) is the sum of mass/distance to all other particles (gravitational potential proxy)
- The factor `0.001` is a tuning constant for sim units
- Clamped to a minimum of 0.01 to prevent simulation freeze

Displayed as **Time Dilation** factor in the info window (1.0 = no dilation, 2.0 = time runs half as fast).

---

## Gravitational Waves

### Quadrupole approximation energy loss

Always active in `particle_bh.comp`:

```
a = acceleration from gravity
gw_loss = min(|a|² · 1e−6, 0.1)
v *= (1 − gw_loss)
```

- Energy radiates away proportional to the square of acceleration
- Capped at 10% loss per frame to prevent instability
- Most noticeable in tight binary orbits or near black holes

### Visualization

Toggled via **GW Visualization** checkbox in the UI. Adds animated sinusoidal ripples to the grid displacement:

```
d = distance from origin
wave = sin(d · 0.5 − t · 2.0) · 0.3 · exp(−d · 0.008)
```

- Amplitude 0.3 at origin, falls off exponentially with distance
- Expands outward over time (phase = `t · 2.0`)
- Visible as concentric ripple rings on the spacetime grid

---

## Spacetime Curvature Grid

The 3D volumetric grid displays gravitational potential as spherical shell deformation:

### Volumetric spherical shells

8 concentric spherical shells at radii proportional to camera distance:
- 32 latitudinal × 32 longitudinal segments per shell
- 49,152 vertices total (8 shells × 32 × 32 × 6 vertices per quad)
- Each shell centered on camera target in full 3D (X, Y, Z)

### Gravitational deformation

```
displacement = Φ(r) · strength
```

Where `Φ(r)` is gravitational potential computed per vertex by summing over octree nodes up to 500 entries.

### Vertical displacement (radial)

Each vertex is displaced along its radial vector from the camera target:
```
wpDisp = wp + normalize(wp - center) * disp
```

Where `center = (camX, camY, camZ)` is the camera target position.

### Gravitational wave visualization

Spherical wave ripples expanding from camera target:
```
d = distance from camera target
wave = sin(d · 0.5 − t · 2.0) · 0.3 · exp(−d · 0.008)
```

### Time dilation overlay

```
float td = 1.0 / sqrt(max(1.0 - min(pot * 0.0005, 0.99), 0.01));
```

Shells turn red where `td > 1.05`.

### Coloring

- Blue (shallow) → cyan → yellow → red (deep) gradient based on `|displacement|`
- Red tint overlay where time dilation > 5%

---

## Celestial Object Classification

| Mass Range | Type     | Code |
|------------|----------|------|
| > 5000     | Black Hole | dat[0] = 5 |
| 50–5000    | Star       | dat[0] = 4 |
| 10–50      | Planet     | dat[0] = 3 |
| 1–10       | Moon       | dat[0] = 2 |
| 0.3–1      | Asteroid   | dat[0] = 1 |
| ≤ 0.3      | Gas/Comet  | dat[0] = 0 |

Classification is performed every frame in `particle_bh.comp` based on current mass (gas particles that accumulate enough mass become stars, etc.).

---

## Mass Unit Conversion

The UI allows spawning with real-world mass units, auto-converted to sim units:

| Unit | Value in sim units |
|------|--------------------|
| Earth | 1.0 |
| Solar | 332,946 (≈ M☉ / M_Earth) |
| Jupiter | 317.8 (≈ M_Jup / M_Earth) |
| kg | 1.674 × 10⁻²⁵ |
| g | 1.674 × 10⁻²⁸ |
| µg | 1.674 × 10⁻³¹ |
