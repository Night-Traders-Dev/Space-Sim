# E2E Test Suite Ready

## Test Runner
- Command: `python3 -m unittest test_runner` (run from the `test/` directory)
- Expected: all tests pass with exit code 0

## Coverage Summary
| Tier | Count | Description |
|------|------:|-------------|
| 1. Feature Coverage | 25 | Verifies individual features like headless mode, spawn coordinates, relativistic settings, and mouse input |
| 2. Boundary & Corner | 25 | Verifies edge cases including empty system, 1M particles, out-of-bounds coordinates, division by zero, and invalid inputs |
| 3. Cross-Feature | 5 | Verifies interactions between features, e.g. galaxy resets with mouse interaction and G settings |
| 4. Real-World Application | 5 | Long-running galaxy stability, chaotic three-body orbits, high gravity collapses, and high velocity dispersal |
| **Total** | **60** | |

## Feature Checklist
| Feature | Tier 1 | Tier 2 | Tier 3 | Tier 4 |
|---------|:------:|:------:|:------:|:------:|
| F1: Headless Execution | 2 | 2 | ✓ | ✓ |
| F2: Particle Initialization | 3 | 3 | ✓ | ✓ |
| F3: Galaxy Spawning | 1 | 0 | ✓ | ✓ |
| F4: Clear Simulation | 1 | 0 | ✓ | ✓ |
| F5: Particle Spawning | 2 | 7 | ✓ | ✓ |
| F6: Gravity Settings | 3 | 3 | ✓ | ✓ |
| F7: Time Scale Settings | 3 | 3 | ✓ | ✓ |
| F8: Mouse Interaction | 2 | 3 | ✓ | ✓ |
| F9: Relativistic Effects | 2 | 0 | ✓ | ✓ |
| F10: Output Logging | 2 | 0 | ✓ | ✓ |
| F11: Vulkan validation | 4 | 4 | ✓ | ✓ |
