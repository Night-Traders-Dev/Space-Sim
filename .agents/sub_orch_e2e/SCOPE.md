# Scope: E2E Testing Track

## Architecture
- **Test Runner (`test/test_runner.py` or similar)**: A Python test runner that drives the simulation executable `./build/SpaceSim` in headless mode (using `--headless <frames>`), parses output data, and runs assertions.
- **Vulkan Validation Monitor**: Detects whether any Vulkan validation errors are printed to stdout/stderr.

## Milestones
| # | Name | Scope | Dependencies | Status |
|---|---|---|---|---|
| E2E.1 | Test Infra Setup | Design the testing framework, output formats, and verification scripts. | None | DONE |
| E2E.2 | Tier 1: Feature Coverage | Implement tests verifying basic simulation steps, mouse interactions, and galaxy resets. | E2E.1 | DONE |
| E2E.3 | Tier 2: Boundary & Corner | Implement tests for limits (1M particles, 0 particles, particles at identical positions). | E2E.2 | DONE |
| E2E.4 | Tier 3: Cross-Feature | Implement tests for combining features (e.g. mouse interaction during galaxy reset). | E2E.3 | DONE |
| E2E.5 | Tier 4: Real-World Workload | Implement long-running chaotic N-body simulation stability checks. | E2E.4 | DONE |
| E2E.6 | Test Suite Release | Finalize test runner integration, verify reporting, and publish `TEST_READY.md`. | E2E.5 | DONE |
