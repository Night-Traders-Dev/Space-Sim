# Handoff Report: E2E Test runner Framework Investigation

This handoff report outlines the key findings, design recommendations, and structural setup for the E2E test runner of the `SpaceSim` simulation project.

---

## 1. Observation

- **CLI Parsing Lack**: In `src/main.cpp` line 437:
  ```cpp
  int main(int, char**)
  {
      glfwSetErrorCallback(glfw_error_callback);
      if (!glfwInit())
          ...
  ```
  The main entry point has no command-line argument processing logic and always attempts to initialize GLFW and create a GUI window.
- **GPU Buffer Location**: In `src/ParticleSystem.cpp` line 83:
  ```cpp
  createBuffer(bufferSize, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, particleBuffer, particleBufferMemory);
  ```
  The active particles are allocated in a Vulkan `DEVICE_LOCAL_BIT` memory buffer, meaning their positions and velocities are not directly readable from CPU RAM without a transfer staging pipeline.
- **Relative Path Shader Load**: In `src/ParticleSystem.cpp` line 134:
  ```cpp
  auto compCode = readFile("build/shaders/particle.comp.spv");
  ```
  The binary loads compiled shaders at runtime using relative paths.
- **Vulkan Validation Setup**: In `src/main.cpp` line 166:
  ```cpp
  #ifdef APP_USE_VULKAN_DEBUG_REPORT
          const char* layers[] = { "VK_LAYER_KHRONOS_validation" };
          create_info.enabledLayerCount = 1;
          create_info.ppEnabledLayerNames = layers;
          instance_extensions.push_back("VK_EXT_debug_report");
  #endif
  ```
  Vulkan validation layers are only requested programmatically if `APP_USE_VULKAN_DEBUG_REPORT` is defined (which is tied to `#ifdef _DEBUG` builds).

---

## 2. Logic Chain

1. **Need for Argument Parsing**: Because `main.cpp` currently has no CLI processing, the implementation track must introduce a robust CLI argument parser.
2. **Headless Execution Compatibility**: Since `glfwInit()` and `glfwCreateWindow()` require a display server and can fail in GUI-less setups (like CI/CD agents), the application must bypass GLFW initialization entirely when `--headless` is parsed.
3. **GPU-to-CPU Readback Pipeline**: Because the particle buffer is `DEVICE_LOCAL`, the C++ application must implement a staging buffer (`HOST_VISIBLE` and `HOST_COHERENT`) and submit a transfer command (`vkCmdCopyBuffer`) to read particle positions/velocities prior to serialization.
4. **Current Working Directory Constraint**: Because the compiled shaders are read relative to the execution path (`build/shaders/*.spv`), the Python test runner must ensure the process is spawned with the working directory set to the project root, or else the executable will fail to find shaders and throw an unhandled runtime error.
5. **Python Runner Selection**: Since python's `unittest` and `subprocess` libraries are available in the base image and require no external package installations (essential for code-only offline environments), utilizing standard libraries is selected over third-party dependencies.

---

## 3. Caveats

- **Driver/Hardware Availability**: The headless execution relies on the target machine having support for Vulkan (either through physical GPUs or virtualized software rasterizers like SwiftShader). If Vulkan loader or hardware is absent, even headless execution will fail.
- **Time/Damping constants**: The simulation integrates physics using fixed timestamps (`0.016f * g_TimeScale`). Test runner assertions must accommodate minor integration divergence by using standard floating-point tolerances (e.g. `math.isclose`).

---

## 4. Conclusion

The E2E testing runner framework can be conceptually structured using a Python `unittest`-based script that executes `./build/SpaceSim` via `subprocess.run()`. However, the test suite can only run successfully after the following C++ modifications are implemented:
1. Argument parsing to support all options listed in `TEST_INFRA.md`.
2. Fully headless Vulkan pipeline (bypassing GLFW init/window creation).
3. A Vulkan memory copy and synchronization routine to dump the active particles to `stdout` / output file in JSON format.

A detailed design has been produced and saved to `/home/kraken/Devel/Space-Sim/.agents/explorer_e2e_setup/analysis.md`.

---

## 5. Verification Method

To verify the runner design conceptually:
1. Inspect the detailed design inside `/home/kraken/Devel/Space-Sim/.agents/explorer_e2e_setup/analysis.md`.
2. Ensure the structure of `test/test_runner.py` matches the guidelines.
3. When the runner is implemented, run the following verification command:
   ```bash
   python3 -m unittest discover -s test/ -p "test_runner.py"
   ```
   (Once C++ CLI parsing and headless Vulkan features are completed).
