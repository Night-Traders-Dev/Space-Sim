# E2E Test Runner Design & Analysis Report

This report provides a conceptual design and feasibility analysis for the Python-based End-to-End (E2E) test runner for the `SpaceSim` N-body simulation sandbox.

---

## 1. Build Structure and Binary Production

### Build Pipeline Summary
The application is built using a combination of a CMake build system and a bash script wrapper `build.sh`:
1. **Shader Compilation**: `build.sh` uses `glslc` (the Google GLSL compiler) to compile five shaders from `src/shaders/` to SPIR-V binaries under `build/shaders/`:
   - `src/shaders/particle.comp` $\rightarrow$ `build/shaders/particle.comp.spv` (Compute shader for particle gravity/interaction)
   - `src/shaders/particle.vert` $\rightarrow$ `build/shaders/particle.vert.spv` (Vertex shader for particles)
   - `src/shaders/particle.frag` $\rightarrow$ `build/shaders/particle.frag.spv` (Fragment shader for particles)
   - `src/shaders/grid.vert` $\rightarrow$ `build/shaders/grid.vert.spv` (Vertex shader for grid rendering)
   - `src/shaders/grid.frag` $\rightarrow$ `build/shaders/grid.frag.spv` (Fragment shader for grid rendering)
2. **CMake Configuration**: The script runs `cmake -B build -S .` to generate Makefiles.
   - External dependencies (GLFW, GLM, ImGui) are fetched dynamically using CMake's `FetchContent`.
   - The compiled `imgui` is built as a static library first.
3. **Compilation**: The script builds the `SpaceSim` target using `cmake --build build -j$(nproc)`.
4. **Binary Location**: The resulting executable is produced at `./build/SpaceSim`.

### Key System Dependencies and Constraints
- **Shader Location Dependency**: The executable reads compiled shader files at runtime from the relative path `build/shaders/*.spv` (see `ParticleSystem.cpp:134`). Therefore, **the executable must be launched from the project root directory** (where the `build` folder resides), or its working directory must be set to the project root during execution.
- **Display Server Dependency (GLFW)**: By default, `main.cpp` initializes GLFW and creates a GUI window. In headless CI/CD environments, this will crash. Bypassing GLFW initialization when `--headless` is supplied is mandatory.
- **Vulkan Validation Layers**: The application only enables the Khronos validation layer when `_DEBUG` is defined (`APP_USE_VULKAN_DEBUG_REPORT`). To reliably test for Vulkan errors, the headless mode or test runner should force validation layers to load (e.g. by setting `VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation` or programmatically enabling them for E2E runs).

---

## 2. Python Test Runner Architecture

### Proposed Modules/Libraries
To minimize external dependencies (crucial for code-only environments), the test runner should use Python's built-in libraries:
- **`subprocess`**: Used to launch `./build/SpaceSim`, pass CLI arguments, inject environment variables (like `VK_INSTANCE_LAYERS`), capture stdout/stderr, enforce timeouts, and retrieve exit codes.
- **`json`**: Used to parse frame statistics printed in JSON format.
- **`unittest`**: Standard testing framework. It requires no installation, is robust, and provides clean test discovery and categorization.
- **`tempfile`**: Used to test file redirection (`--output <file>`) in a clean, self-cleaning manner.
- **`math`**: Used for executing assertions on floating-point values with proper tolerance.

---

## 3. Structure for `test/test_runner.py`

Below is a robust conceptual structure designed to run the test cases, check for Vulkan Validation layers, and parse JSON logs from stdout or files.

```python
import subprocess
import json
import os
import sys
import unittest
import tempfile
import math
from typing import List, Dict, Any, Tuple

# Path to the SpaceSim binary relative to project root
BINARY_PATH = "./build/SpaceSim"

class SpaceSimRunner:
    """Helper class to spawn and monitor the SpaceSim process."""
    
    @staticmethod
    def run_sim(args: List[str], timeout: float = 10.0, cwd: str = ".") -> Tuple[int, List[str], List[str]]:
        """
        Launches the simulation binary with specified arguments.
        Enforces Vulkan validation layers and retrieves output.
        """
        binary = os.path.join(cwd, BINARY_PATH)
        if not os.path.exists(binary):
            raise FileNotFoundError(f"SpaceSim binary not found at {binary}. Please build the project first.")
        
        # Merge environment variables to enforce Vulkan validation
        env = os.environ.copy()
        env["VK_INSTANCE_LAYERS"] = "VK_LAYER_KHRONOS_validation"
        
        try:
            result = subprocess.run(
                [binary] + args,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                timeout=timeout,
                cwd=cwd,
                env=env
            )
            stdout_lines = [line.strip() for line in result.stdout.splitlines() if line.strip()]
            stderr_lines = [line.strip() for line in result.stderr.splitlines() if line.strip()]
            return result.returncode, stdout_lines, stderr_lines
        except subprocess.TimeoutExpired:
            return -1, [], ["TIMEOUT: Process hung or took too long to complete."]

class BaseSpaceSimTest(unittest.TestCase):
    """Base class providing shared assertions and helpers for E2E tests."""
    
    def assert_no_vulkan_errors(self, stderr_lines: List[str]):
        """Scans stderr for Vulkan validation issues."""
        validation_indicators = ["[vulkan]", "validation layer", "ERROR", "VkResult", "VK_LAYER"]
        for line in stderr_lines:
            # Look for indicators of Vulkan errors or validation warnings
            if any(indicator in line.lower() for indicator in validation_indicators):
                # Ignore non-error loader info lines if necessary, but fail on validation warnings/errors
                if "error" in line.lower() or "warning" in line.lower() or "validation" in line.lower():
                    self.fail(f"Vulkan Validation layer triggered an issue: {line}")
                    
    def parse_json_output(self, stdout_lines: List[str]) -> List[Dict[str, Any]]:
        """Extracts and parses JSON lines from the process stdout."""
        parsed_frames = []
        for line in stdout_lines:
            if line.startswith("{") and line.endswith("}"):
                try:
                    parsed_frames.append(json.loads(line))
                except json.JSONDecodeError as e:
                    self.fail(f"Failed to parse JSON line: {line}. Error: {e}")
        return parsed_frames

    def assert_approx_equal(self, val1: float, val2: float, rel_tol: float = 1e-4, abs_tol: float = 1e-4):
        """Asserts that two float values are close, to accommodate floating-point variations in simulation."""
        self.assertTrue(
            math.isclose(val1, val2, rel_tol=rel_tol, abs_tol=abs_tol),
            msg=f"Values {val1} and {val2} are not close enough (tol={rel_tol})"
        )

# Example Tier 1 test organization
class Tier1FeatureCoverage(BaseSpaceSimTest):
    def test_headless_1_frame(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1"])
        self.assertEqual(exit_code, 0)
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 1)
        self.assertEqual(frames[0]["frame"], 0)

if __name__ == "__main__":
    unittest.main()
```

---

## 4. Specific Assertions for Tier 1 and Tier 2 Tests

Here are the designated inputs, execution commands, and expected assertions for all 25 Tier 1 and 25 Tier 2 tests.

### Tier 1 - Feature Coverage

| Test Case ID | CLI Command Arguments | Core Assertions & Verification Logic |
|---|---|---|
| `T1_HEADLESS_1_FRAME` | `["--headless", "1"]` | `exit_code == 0`; `stdout` contains exactly 1 JSON line with `"frame": 0`. |
| `T1_HEADLESS_10_FRAMES` | `["--headless", "10"]` | `exit_code == 0`; `stdout` contains exactly 10 JSON lines (frames 0 to 9). |
| `T1_PARTICLES_DEFAULT` | `["--headless", "1"]` | `exit_code == 0`; First frame JSON has `"particles": 10000` (the program default). |
| `T1_PARTICLES_100` | `["--headless", "1", "--particles", "100"]` | `exit_code == 0`; First frame JSON has `"particles": 100`. |
| `T1_PARTICLES_1000` | `["--headless", "1", "--particles", "1000"]` | `exit_code == 0`; First frame JSON has `"particles": 1000`. |
| `T1_GRAVITY_ZERO` | `["--headless", "10", "--gravity", "0.0", "--particles", "2", "--spawn", "0.0", "0.0", "1.0", "1.0", "1.0", "--spawn", "10.0", "10.0", "0.0", "0.0", "1.0"]` | `exit_code == 0`; Verify linear motion. $p_0$ position at frame $N$ must equal $pos\_init + N \times dt \times vel\_init$ within small precision limits, and $p_1$ remains completely stationary at `[10.0, 10.0]`. |
| `T1_GRAVITY_NORMAL` | `["--headless", "5", "--gravity", "9.81"]` | `exit_code == 0`; Check that simulation runs without failure. |
| `T1_GRAVITY_HIGH` | `["--headless", "5", "--gravity", "50.0"]` | `exit_code == 0`; Check that simulation runs without failure. |
| `T1_TIMESCALE_ZERO` | `["--headless", "5", "--time-scale", "0.0", "--particles", "2", "--spawn", "1.0", "1.0", "10.0", "10.0", "1.0"]` | `exit_code == 0`; Check that positions of all particles across all 5 frames are identical to their initial spawn positions (dt = 0 results in no state updates). |
| `T1_TIMESCALE_NORMAL` | `["--headless", "5", "--time-scale", "1.0"]` | `exit_code == 0`; Check that simulation runs without failure. |
| `T1_TIMESCALE_FAST` | `["--headless", "5", "--time-scale", "2.5"]` | `exit_code == 0`; Particle displacement between frame 0 and 1 is 2.5x larger than the displacement in `T1_TIMESCALE_NORMAL` starting with identical conditions. |
| `T1_SPAWN_GALAXY` | `["--headless", "1", "--galaxy"]` | `exit_code == 0`; Output JSON lists `"particles": 100000`. |
| `T1_CLEAR_PARTICLES` | `["--headless", "1", "--clear"]` | `exit_code == 0`; Output JSON lists `"particles": 0`. |
| `T1_SPAWN_SINGLE` | `["--headless", "1", "--clear", "--spawn", "5.0", "-3.0", "1.5", "2.5", "10.0"]` | `exit_code == 0`; `"particles": 1`; Particle `p0` data has `pos == [5.0, -3.0]`, `vel == [1.5, 2.5]`, `mass == 10.0` at frame 0. |
| `T1_SPAWN_MULTIPLE` | `["--headless", "1", "--clear", "--spawn", "1.0", "2.0", "3.0", "4.0", "5.0", "--spawn", "-1.0", "-2.0", "-3.0", "-4.0", "10.0"]` | `exit_code == 0`; `"particles": 2`; `p0` matches spawn 1 and `p1` matches spawn 2 parameters. |
| `T1_MOUSE_REPEL` | `["--headless", "5", "--clear", "--spawn", "2.0", "0.0", "0.0", "0.0", "1.0", "--mouse", "0.0", "0.0", "-50000.0"]` | `exit_code == 0`; Particle X coordinate increases from 2.0 (moves away from mouse at origin). |
| `T1_MOUSE_ATTRACT` | `["--headless", "5", "--clear", "--spawn", "2.0", "0.0", "0.0", "0.0", "1.0", "--mouse", "0.0", "0.0", "50000.0"]` | `exit_code == 0`; Particle X coordinate decreases from 2.0 (moves towards mouse at origin). |
| `T1_RELATIVISTIC_ON` | `["--headless", "5", "--relativistic"]` | `exit_code == 0`; Check that simulation runs without failure. |
| `T1_RELATIVISTIC_OFF` | `["--headless", "5"]` | `exit_code == 0`; Check that simulation runs without failure. |
| `T1_OUTPUT_FILE` | `["--headless", "5", "--output", "<temp_file>"]` | `exit_code == 0`; `stdout` is empty of JSON logs; `<temp_file>` contains exactly 5 lines of valid JSON logs. |
| `T1_STDOUT_DEFAULT` | `["--headless", "5"]` | `exit_code == 0`; `stdout` contains exactly 5 JSON lines. |
| `T1_PARTICLE_COUNT_LIMIT_50000` | `["--headless", "1", "--particles", "50000"]` | `exit_code == 0`; Output JSON lists `"particles": 50000`. |
| `T1_PARTICLE_COUNT_LIMIT_100000` | `["--headless", "1", "--particles", "100000"]` | `exit_code == 0`; Output JSON lists `"particles": 100000`. |
| `T1_STABILITY_30_FRAMES` | `["--headless", "30"]` | `exit_code == 0`; No crash, produces exactly 30 valid JSON lines. |
| `T1_VULKAN_VALIDATION` | `["--headless", "5"]` | `exit_code == 0`; `stderr` has absolutely zero Vulkan validation warnings/errors. |

### Tier 2 - Boundary & Corner Cases

| Test Case ID | CLI Command Arguments | Core Assertions & Verification Logic |
|---|---|---|
| `T2_PARTICLES_EMPTY` | `["--headless", "1", "--particles", "0"]` | `exit_code == 0`; JSON output indicates `"particles": 0`. |
| `T2_PARTICLES_MAX` | `["--headless", "1", "--particles", "1000000"]` | `exit_code == 0`; JSON output indicates `"particles": 1000000`. |
| `T2_PARTICLES_NEGATIVE` | `["--headless", "1", "--particles", "-100"]` | **Either** `exit_code != 0` (rejection) **or** `exit_code == 0` with particle count clamped to 0 (`"particles": 0`). |
| `T2_PARTICLES_OVER_LIMIT` | `["--headless", "1", "--particles", "1000001"]` | `exit_code == 0`; Particle count clamped to maximum allowed limit (`"particles": 1000000`). |
| `T2_HEADLESS_ZERO` | `["--headless", "0"]` | `exit_code == 0`; stdout outputs zero frame JSON lines. |
| `T2_HEADLESS_NEGATIVE` | `["--headless", "-5"]` | `exit_code != 0`; Process terminates with error status; `stderr` contains a usage or constraint message. |
| `T2_GRAVITY_NEGATIVE` | `["--headless", "5", "--clear", "--spawn", "2.0", "0.0", "0.0", "0.0", "1.0", "--spawn", "0.0", "0.0", "0.0", "0.0", "100.0", "--gravity", "-9.81"]` | `exit_code == 0`; Repulsive gravity logic: particle at `[2.0, 0.0]` has X position increasing over frames (moves away from source). |
| `T2_GRAVITY_MAX` | `["--headless", "5", "--gravity", "100.0"]` | `exit_code == 0`; Verification of maximum configured gravity without crash. |
| `T2_GRAVITY_OVER_MAX` | `["--headless", "5", "--gravity", "150.0"]` | `exit_code == 0`; Gravity is clamped to 100.0. Sim matches identical execution with `--gravity 100.0`. |
| `T2_TIMESCALE_NEGATIVE` | `["--headless", "1", "--time-scale", "-1.0"]` | **Either** `exit_code != 0` (rejection) **or** `exit_code == 0` with time-scale clamped to 0.0. |
| `T2_TIMESCALE_MAX` | `["--headless", "5", "--time-scale", "10.0"]` | `exit_code == 0`; Verification of maximum configured time-scale. |
| `T2_TIMESCALE_OVER_MAX` | `["--headless", "5", "--time-scale", "15.0"]` | `exit_code == 0`; Time-scale is clamped to 10.0. Sim matches identical execution with `--time-scale 10.0`. |
| `T2_SPAWN_MAX_MASS` | `["--headless", "1", "--clear", "--spawn", "0.0", "0.0", "0.0", "0.0", "10000.0"]` | `exit_code == 0`; Spawned particle has mass exactly equal to 10000.0. |
| `T2_SPAWN_MIN_MASS` | `["--headless", "1", "--clear", "--spawn", "0.0", "0.0", "0.0", "0.0", "1.0"]` | `exit_code == 0`; Spawned particle has mass exactly equal to 1.0. |
| `T2_SPAWN_OVER_MAX_MASS` | `["--headless", "1", "--clear", "--spawn", "0.0", "0.0", "0.0", "0.0", "20000.0"]` | `exit_code == 0`; Mass clamped to max mass limit of 10000.0. |
| `T2_SPAWN_UNDER_MIN_MASS` | `["--headless", "1", "--clear", "--spawn", "0.0", "0.0", "0.0", "0.0", "0.5"]` | `exit_code == 0`; Mass clamped to min mass limit of 1.0. |
| `T2_SPAWN_SAME_COORDS` | `["--headless", "5", "--clear", "--spawn", "0.0", "0.0", "0.0", "0.0", "10.0", "--spawn", "0.0", "0.0", "0.0", "0.0", "10.0"]` | `exit_code == 0`; The simulation handles potential division-by-zero smoothly. Assert that positions/velocities do not contain `NaN` or `Infinity`. |
| `T2_SPAWN_EXTREME_COORDS_POSITIVE`| `["--headless", "1", "--clear", "--spawn", "100000.0", "100000.0", "0.0", "0.0", "1.0"]` | `exit_code == 0`; Verify coordinates match spawned position. |
| `T2_SPAWN_EXTREME_COORDS_NEGATIVE`| `["--headless", "1", "--clear", "--spawn", "-100000.0", "-100000.0", "0.0", "0.0", "1.0"]` | `exit_code == 0`; Verify coordinates match spawned position. |
| `T2_MOUSE_MAX_REPEL` | `["--headless", "5", "--clear", "--spawn", "2.0", "0.0", "0.0", "0.0", "1.0", "--mouse", "0.0", "0.0", "-50000.0"]` | `exit_code == 0`; Simulation behaves normally at maximum repulsion slider bound. |
| `T2_MOUSE_OVER_MAX_REPEL` | `["--headless", "5", "--clear", "--spawn", "2.0", "0.0", "0.0", "0.0", "1.0", "--mouse", "0.0", "0.0", "-100000.0"]` | `exit_code == 0`; Repulsion mass is clamped to `-50000.0`. Sim matches identical execution with `--mouse 0.0 0.0 -50000.0`. |
| `T2_MOUSE_EXTREME_COORDS` | `["--headless", "2", "--clear", "--spawn", "0.0", "0.0", "0.0", "0.0", "1.0", "--mouse", "1000000.0", "1000000.0", "50000.0"]` | `exit_code == 0`; Verification of out-of-bounds mouse coords. No crash or `NaN` outputs. |
| `T2_INVALID_ARGUMENT` | `["--invalid-flag"]` | `exit_code != 0` (typically 1 or 2); `stderr` contains standard usage helper content. |
| `T2_INVALID_PARTICLE_VALUE` | `["--headless", "1", "--particles", "abc"]` | `exit_code != 0`; Parse failure checks for type mismatch. `stderr` contains formatting error hints. |
| `T2_INVALID_HEADLESS_VALUE` | `["--headless", "abc"]` | `exit_code != 0`; Parse failure checks for type mismatch. `stderr` contains formatting error hints. |

---

## 5. Critical Implementation Guidelines

For the E2E implementation agent, the following guidelines are recommended:

1. **Headless Window Avoidance**: Bypassing `glfwInit` and window creation in headless mode is mandatory to ensure tests pass on headless CI systems.
2. **GPU-to-CPU Readback Pipeline**: Because the simulation coordinates and state updates occur inside a `DEVICE_LOCAL` compute buffer, a staging buffer with `HOST_VISIBLE` and `HOST_COHERENT` properties must be allocated in C++. Prior to printing each frame's statistics, a command to copy `particleBuffer` to the staging buffer must be recorded and submitted, followed by a synchronization wait (e.g. `vkQueueWaitIdle` or fencing) to ensure CPU-side visibility before reading and serializing coordinates to stdout/file.
3. **Command Line Parsing Validation**: Ensure that parsing utilizes robust techniques (e.g., standard `getopt` or simple parsing loops) and checks for conversion errors (using `std::stoi`/`std::stof` and catching `std::invalid_argument`).
4. **Vulkan Layer Activation**: Programmatically request layers and extensions if `--headless` is active or if validation is desired, guaranteeing that errors will surface on `stderr` when tests are executed.
