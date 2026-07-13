import subprocess
import json
import os
import unittest
import tempfile
import math
from typing import List, Dict, Any, Tuple

# Resolve project root relative to this file
PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
BINARY_PATH = os.path.join(PROJECT_ROOT, "build", "SpaceSim")

class SpaceSimRunner:
    """Helper class to spawn and monitor the SpaceSim process."""
    
    @staticmethod
    def run_sim(args: List[str], timeout: float = 15.0) -> Tuple[int, List[str], List[str]]:
        """
        Launches the simulation binary with specified arguments.
        Enforces Vulkan validation layers and retrieves output.
        """
        if not os.path.exists(BINARY_PATH):
            raise FileNotFoundError(f"SpaceSim binary not found at {BINARY_PATH}. Please build the project first.")
        
        # Merge environment variables to enforce Vulkan validation
        env = os.environ.copy()
        env["VK_INSTANCE_LAYERS"] = "VK_LAYER_KHRONOS_validation"
        
        try:
            result = subprocess.run(
                [BINARY_PATH] + args,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                timeout=timeout,
                cwd=PROJECT_ROOT,
                env=env
            )
            stdout_lines = [line.strip() for line in result.stdout.splitlines() if line.strip()]
            stderr_lines = [line.strip() for line in result.stderr.splitlines() if line.strip()]
            return result.returncode, stdout_lines, stderr_lines
        except subprocess.TimeoutExpired as e:
            stdout_decoded = e.stdout.decode('utf-8', errors='ignore') if isinstance(e.stdout, bytes) else (e.stdout or "")
            stderr_decoded = e.stderr.decode('utf-8', errors='ignore') if isinstance(e.stderr, bytes) else (e.stderr or "")
            stdout_lines = [line.strip() for line in stdout_decoded.splitlines() if line.strip()]
            stderr_lines = [line.strip() for line in stderr_decoded.splitlines() if line.strip()]
            # Return a special code/message for timeouts so the test assertions fail gracefully
            return -999, stdout_lines, stderr_lines + [f"TIMEOUT after {timeout} seconds. Process hung."]

class BaseSpaceSimTest(unittest.TestCase):
    """Base class providing shared assertions and helpers for E2E tests."""
    
    def assert_no_vulkan_errors(self, stderr_lines: List[str]):
        """Scans stderr for Vulkan validation issues."""
        validation_indicators = ["[vulkan]", "validation layer", "ERROR", "VkResult", "VK_LAYER"]
        for line in stderr_lines:
            line_lower = line.lower()
            if "is active" in line_lower:
                continue
            if any(indicator in line for indicator in validation_indicators):
                severity_markers = [
                    "[error]", "[warning]", 
                    "validation error:", "validation warning:", 
                    "error", "warning", 
                    "critical", "failed"
                ]
                if any(marker in line_lower for marker in severity_markers):
                    self.fail(f"Vulkan Validation layer triggered an issue: {line}")
                    
    def parse_json_output(self, stdout_lines: List[str]) -> List[Dict[str, Any]]:
        """Extracts and parses JSON lines from the process output lines."""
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
            msg=f"Values {val1} and {val2} are not close enough (rel_tol={rel_tol}, abs_tol={abs_tol})"
        )


class Tier1FeatureCoverage(BaseSpaceSimTest):
    """Tier 1: Feature Coverage (25 tests, T1_HEADLESS_1_FRAME to T1_VULKAN_VALIDATION)"""

    def test_T1_HEADLESS_1_FRAME(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 1)
        self.assertEqual(frames[0]["frame"], 0)

    def test_T1_HEADLESS_10_FRAMES(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "10"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 10)
        for idx, frame in enumerate(frames):
            self.assertEqual(frame["frame"], idx)

    def test_T1_PARTICLES_DEFAULT(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 0)
        self.assertEqual(frames[0]["particles"], 10000)

    def test_T1_PARTICLES_100(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1", "--particles", "100"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 0)
        self.assertEqual(frames[0]["particles"], 100)

    def test_T1_PARTICLES_1000(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1", "--particles", "1000"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 0)
        self.assertEqual(frames[0]["particles"], 1000)

    def test_T1_GRAVITY_ZERO(self):
        # Gravity G = 0 means particles move in straight lines with no acceleration
        args = [
            "--headless", "10", 
            "--gravity", "0.0", 
            "--particles", "2", 
            "--spawn", "0.0", "0.0", "1.0", "1.0", "1.0", 
            "--spawn", "10.0", "10.0", "0.0", "0.0", "1.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreaterEqual(len(frames), 2)
        
        # Calculate dt from frame 0 and frame 1 displacement of p0
        p0_0 = frames[0]["p0"]
        p0_1 = frames[1]["p0"]
        dt = p0_1["pos"][0] - p0_0["pos"][0] # Since vx = 1.0, dt = dx
        
        for idx, frame in enumerate(frames):
            p0 = frame["p0"]
            p1 = frame["p1"]
            
            # Verify linear motion for p0
            expected_x = idx * dt * 1.0
            expected_y = idx * dt * 1.0
            self.assert_approx_equal(p0["pos"][0], expected_x, abs_tol=1e-3)
            self.assert_approx_equal(p0["pos"][1], expected_y, abs_tol=1e-3)
            
            # Verify stationary motion for p1
            self.assert_approx_equal(p1["pos"][0], 10.0, abs_tol=1e-3)
            self.assert_approx_equal(p1["pos"][1], 10.0, abs_tol=1e-3)

    def test_T1_GRAVITY_NORMAL(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "5", "--gravity", "9.81"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 5)

    def test_T1_GRAVITY_HIGH(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "5", "--gravity", "50.0"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 5)

    def test_T1_TIMESCALE_ZERO(self):
        # dt = 0 results in no state updates
        args = [
            "--headless", "5", 
            "--time-scale", "0.0", 
            "--particles", "2", 
            "--spawn", "1.0", "1.0", "10.0", "10.0", "1.0",
            "--spawn", "2.0", "2.0", "10.0", "10.0", "1.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 5)
        
        initial_frame = frames[0]
        for frame in frames[1:]:
            for p_id in ["p0", "p1"]:
                if p_id in initial_frame and p_id in frame:
                    self.assert_approx_equal(frame[p_id]["pos"][0], initial_frame[p_id]["pos"][0], abs_tol=1e-5)
                    self.assert_approx_equal(frame[p_id]["pos"][1], initial_frame[p_id]["pos"][1], abs_tol=1e-5)


    def test_T1_TIMESCALE_NORMAL(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "5", "--time-scale", "1.0"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 5)

    def test_T1_TIMESCALE_FAST(self):
        # Spawn a moving particle in normal and fast timescales and compare displacement
        spawn_args = ["--clear", "--spawn", "0.0", "0.0", "10.0", "10.0", "1.0"]
        
        exit_code_n, stdout_n, stderr_n = SpaceSimRunner.run_sim(["--headless", "2", "--time-scale", "1.0"] + spawn_args)
        self.assertEqual(exit_code_n, 0)
        frames_n = self.parse_json_output(stdout_n)
        self.assertEqual(len(frames_n), 2)
        disp_normal = frames_n[1]["p0"]["pos"][0] - frames_n[0]["p0"]["pos"][0]
        self.assertGreater(abs(disp_normal), 1e-4, "disp_normal should be non-zero to verify movement")
        
        exit_code_f, stdout_f, stderr_f = SpaceSimRunner.run_sim(["--headless", "2", "--time-scale", "2.5"] + spawn_args)
        self.assertEqual(exit_code_f, 0)
        frames_f = self.parse_json_output(stdout_f)
        self.assertEqual(len(frames_f), 2)
        disp_fast = frames_f[1]["p0"]["pos"][0] - frames_f[0]["p0"]["pos"][0]
        
        self.assert_approx_equal(disp_fast, 2.5 * disp_normal, rel_tol=1e-3)

    def test_T1_SPAWN_GALAXY(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1", "--galaxy"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 0)
        self.assertEqual(frames[0]["particles"], 100000)

    def test_T1_CLEAR_PARTICLES(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1", "--clear"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 0)
        self.assertEqual(frames[0]["particles"], 0)

    def test_T1_SPAWN_SINGLE(self):
        args = ["--headless", "1", "--clear", "--spawn", "5.0", "-3.0", "1.5", "2.5", "10.0"]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(frames[0]["particles"], 1)
        self.assertIn("p0", frames[0])
        p0 = frames[0]["p0"]
        self.assert_approx_equal(p0["pos"][0], 5.0)
        self.assert_approx_equal(p0["pos"][1], -3.0)
        self.assert_approx_equal(p0["vel"][0], 1.5)
        self.assert_approx_equal(p0["vel"][1], 2.5)
        self.assert_approx_equal(p0["mass"], 10.0)

    def test_T1_SPAWN_MULTIPLE(self):
        args = [
            "--headless", "1", "--clear", 
            "--spawn", "1.0", "2.0", "3.0", "4.0", "5.0", 
            "--spawn", "-1.0", "-2.0", "-3.0", "-4.0", "10.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(frames[0]["particles"], 2)
        
        p0 = frames[0]["p0"]
        self.assert_approx_equal(p0["pos"][0], 1.0)
        self.assert_approx_equal(p0["pos"][1], 2.0)
        self.assert_approx_equal(p0["vel"][0], 3.0)
        self.assert_approx_equal(p0["vel"][1], 4.0)
        self.assert_approx_equal(p0["mass"], 5.0)
        
        p1 = frames[0]["p1"]
        self.assert_approx_equal(p1["pos"][0], -1.0)
        self.assert_approx_equal(p1["pos"][1], -2.0)
        self.assert_approx_equal(p1["vel"][0], -3.0)
        self.assert_approx_equal(p1["vel"][1], -4.0)
        self.assert_approx_equal(p1["mass"], 10.0)

    def test_T1_MOUSE_REPEL(self):
        args = [
            "--headless", "5", "--clear", 
            "--spawn", "2.0", "0.0", "0.0", "0.0", "1.0", 
            "--mouse", "0.0", "0.0", "-50000.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        x_coords = [f["p0"]["pos"][0] for f in frames if "p0" in f]
        self.assertGreater(len(x_coords), 1)
        for i in range(1, len(x_coords)):
            self.assertGreater(x_coords[i], x_coords[i-1], "Particle did not move away from repulsive mouse")

    def test_T1_MOUSE_ATTRACT(self):
        args = [
            "--headless", "5", "--clear", 
            "--spawn", "2.0", "0.0", "0.0", "0.0", "1.0", 
            "--mouse", "0.0", "0.0", "50000.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        x_coords = [f["p0"]["pos"][0] for f in frames if "p0" in f]
        self.assertGreater(len(x_coords), 1)
        for i in range(1, len(x_coords)):
            self.assertLess(x_coords[i], x_coords[i-1], "Particle did not move toward attractive mouse")

    def test_T1_RELATIVISTIC_ON(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "5", "--relativistic"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 5)

    def test_T1_RELATIVISTIC_OFF(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "5"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 5)

    def test_T1_OUTPUT_FILE(self):
        with tempfile.NamedTemporaryFile(delete=False) as tmp:
            tmp_path = tmp.name
        try:
            exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "5", "--output", tmp_path])
            self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
            self.assert_no_vulkan_errors(stderr)
            
            # stdout should be empty of JSON frames
            frames_stdout = self.parse_json_output(stdout)
            self.assertEqual(len(frames_stdout), 0)
            
            # Check temp file output
            with open(tmp_path, "r") as f:
                lines = [line.strip() for line in f.readlines() if line.strip()]
            frames_file = self.parse_json_output(lines)
            self.assertEqual(len(frames_file), 5)
        finally:
            if os.path.exists(tmp_path):
                os.remove(tmp_path)

    def test_T1_STDOUT_DEFAULT(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "5"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 5)

    def test_T1_PARTICLE_COUNT_LIMIT_50000(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1", "--particles", "50000"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(frames[0]["particles"], 50000)

    def test_T1_PARTICLE_COUNT_LIMIT_100000(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1", "--particles", "100000"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(frames[0]["particles"], 100000)

    def test_T1_STABILITY_30_FRAMES(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "30"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 30)

    def test_T1_VULKAN_VALIDATION(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "5"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)


class Tier2BoundaryCornerCases(BaseSpaceSimTest):
    """Tier 2: Boundary & Corner Cases (25 tests, T2_PARTICLES_EMPTY to T2_INVALID_HEADLESS_VALUE)"""

    def test_T2_PARTICLES_EMPTY(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1", "--particles", "0"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(frames[0]["particles"], 0)

    def test_T2_PARTICLES_MAX(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1", "--particles", "1000000"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(frames[0]["particles"], 1000000)

    def test_T2_PARTICLES_NEGATIVE(self):
        # Expect either exit_code != 0 (rejected) or clamped to 0
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1", "--particles", "-100"])
        if exit_code == 0:
            frames = self.parse_json_output(stdout)
            self.assertEqual(frames[0]["particles"], 0)
        else:
            self.assertNotEqual(exit_code, 0)

    def test_T2_PARTICLES_OVER_LIMIT(self):
        # Clamped to maximum limit (1,000,000)
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1", "--particles", "1000001"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(frames[0]["particles"], 1000000)

    def test_T2_HEADLESS_ZERO(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "0"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 0)

    def test_T2_HEADLESS_NEGATIVE(self):
        # Reject negative frames with error
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "-5"])
        self.assertNotEqual(exit_code, 0)
        # Verify stderr has usage or constraint hints
        self.assertTrue(any(x in "".join(stderr).lower() for x in ["usage", "headless", "invalid", "error", "range", "argument"]))

    def test_T2_GRAVITY_NEGATIVE(self):
        # Repulsive gravity
        args = [
            "--headless", "5", "--clear", 
            "--spawn", "2.0", "0.0", "0.0", "0.0", "1.0", 
            "--spawn", "0.0", "0.0", "0.0", "0.0", "100.0", 
            "--gravity", "-9.81"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        x_coords = [f["p0"]["pos"][0] for f in frames if "p0" in f]
        self.assertGreater(len(x_coords), 1)
        for i in range(1, len(x_coords)):
            self.assertGreater(x_coords[i], x_coords[i-1], "Gravity is not repulsive under negative value")

    def test_T2_GRAVITY_MAX(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "5", "--gravity", "100.0"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)

    def test_T2_GRAVITY_OVER_MAX(self):
        # Clamped to 100.0. Sim matches identical execution with --gravity 100.0
        spawn_args = ["--clear", "--spawn", "1.0", "1.0", "0.1", "0.1", "10.0", "--spawn", "-1.0", "-1.0", "-0.1", "-0.1", "10.0"]
        
        exit_code_max, stdout_max, stderr_max = SpaceSimRunner.run_sim(["--headless", "5", "--gravity", "100.0"] + spawn_args)
        self.assertEqual(exit_code_max, 0)
        frames_max = self.parse_json_output(stdout_max)
        
        exit_code_over, stdout_over, stderr_over = SpaceSimRunner.run_sim(["--headless", "5", "--gravity", "150.0"] + spawn_args)
        self.assertEqual(exit_code_over, 0)
        frames_over = self.parse_json_output(stdout_over)
        
        self.assertGreater(len(frames_max), 0, "No frames parsed from output")
        self.assertEqual(len(frames_max), len(frames_over))
        for f_max, f_over in zip(frames_max, frames_over):
            for p_id in ["p0", "p1"]:
                self.assert_approx_equal(f_max[p_id]["pos"][0], f_over[p_id]["pos"][0], abs_tol=1e-5)
                self.assert_approx_equal(f_max[p_id]["pos"][1], f_over[p_id]["pos"][1], abs_tol=1e-5)

    def test_T2_TIMESCALE_NEGATIVE(self):
        # Reject or clamp to 0.0
        args = ["--headless", "2", "--time-scale", "-1.0", "--clear", "--spawn", "1.0", "1.0", "10.0", "10.0", "1.0"]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        if exit_code == 0:
            frames = self.parse_json_output(stdout)
            self.assertEqual(len(frames), 2)
            # Particle should not move if timescale was clamped to 0.0
            self.assert_approx_equal(frames[1]["p0"]["pos"][0], frames[0]["p0"]["pos"][0], abs_tol=1e-5)
        else:
            self.assertNotEqual(exit_code, 0)

    def test_T2_TIMESCALE_MAX(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "5", "--time-scale", "10.0"])
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)

    def test_T2_TIMESCALE_OVER_MAX(self):
        # Clamped to 10.0
        spawn_args = ["--clear", "--spawn", "1.0", "1.0", "0.1", "0.1", "10.0"]
        
        exit_code_max, stdout_max, stderr_max = SpaceSimRunner.run_sim(["--headless", "5", "--time-scale", "10.0"] + spawn_args)
        self.assertEqual(exit_code_max, 0)
        frames_max = self.parse_json_output(stdout_max)
        
        exit_code_over, stdout_over, stderr_over = SpaceSimRunner.run_sim(["--headless", "5", "--time-scale", "15.0"] + spawn_args)
        self.assertEqual(exit_code_over, 0)
        frames_over = self.parse_json_output(stdout_over)
        
        self.assertGreater(len(frames_max), 0, "No frames parsed from output")
        self.assertEqual(len(frames_max), len(frames_over))
        for f_max, f_over in zip(frames_max, frames_over):
            self.assert_approx_equal(f_max["p0"]["pos"][0], f_over["p0"]["pos"][0], abs_tol=1e-5)
            self.assert_approx_equal(f_max["p0"]["pos"][1], f_over["p0"]["pos"][1], abs_tol=1e-5)

    def test_T2_SPAWN_MAX_MASS(self):
        args = ["--headless", "1", "--clear", "--spawn", "0.0", "0.0", "0.0", "0.0", "10000.0"]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assert_approx_equal(frames[0]["p0"]["mass"], 10000.0)

    def test_T2_SPAWN_MIN_MASS(self):
        args = ["--headless", "1", "--clear", "--spawn", "0.0", "0.0", "0.0", "0.0", "1.0"]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assert_approx_equal(frames[0]["p0"]["mass"], 1.0)

    def test_T2_SPAWN_OVER_MAX_MASS(self):
        # Clamped to 10000.0
        args = ["--headless", "1", "--clear", "--spawn", "0.0", "0.0", "0.0", "0.0", "20000.0"]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assert_approx_equal(frames[0]["p0"]["mass"], 10000.0)

    def test_T2_SPAWN_UNDER_MIN_MASS(self):
        # Clamped to 1.0
        args = ["--headless", "1", "--clear", "--spawn", "0.0", "0.0", "0.0", "0.0", "0.5"]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assert_approx_equal(frames[0]["p0"]["mass"], 1.0)

    def test_T2_SPAWN_SAME_COORDS(self):
        # Avoid division by zero
        args = [
            "--headless", "5", "--clear", 
            "--spawn", "0.0", "0.0", "0.0", "0.0", "10.0", 
            "--spawn", "0.0", "0.0", "0.0", "0.0", "10.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        for frame in frames:
            for p_id in ["p0", "p1"]:
                if p_id in frame:
                    for val in frame[p_id]["pos"] + frame[p_id]["vel"]:
                        self.assertTrue(math.isfinite(val), f"Non-finite value {val} encountered")

    def test_T2_SPAWN_EXTREME_COORDS_POSITIVE(self):
        args = ["--headless", "1", "--clear", "--spawn", "100000.0", "100000.0", "0.0", "0.0", "1.0"]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        p0 = frames[0]["p0"]
        self.assert_approx_equal(p0["pos"][0], 100000.0)
        self.assert_approx_equal(p0["pos"][1], 100000.0)

    def test_T2_SPAWN_EXTREME_COORDS_NEGATIVE(self):
        args = ["--headless", "1", "--clear", "--spawn", "-100000.0", "-100000.0", "0.0", "0.0", "1.0"]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        p0 = frames[0]["p0"]
        self.assert_approx_equal(p0["pos"][0], -100000.0)
        self.assert_approx_equal(p0["pos"][1], -100000.0)

    def test_T2_MOUSE_MAX_REPEL(self):
        args = [
            "--headless", "5", "--clear", 
            "--spawn", "2.0", "0.0", "0.0", "0.0", "1.0", 
            "--mouse", "0.0", "0.0", "-50000.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        x_coords = [f["p0"]["pos"][0] for f in frames if "p0" in f]
        self.assertGreater(len(x_coords), 1)
        for i in range(1, len(x_coords)):
            self.assertGreater(x_coords[i], x_coords[i-1])

    def test_T2_MOUSE_OVER_MAX_REPEL(self):
        # Clamped to -50000.0
        spawn_args = ["--clear", "--spawn", "2.0", "0.0", "0.0", "0.0", "1.0"]
        
        exit_code_max, stdout_max, stderr_max = SpaceSimRunner.run_sim(["--headless", "5"] + spawn_args + ["--mouse", "0.0", "0.0", "-50000.0"])
        self.assertEqual(exit_code_max, 0)
        frames_max = self.parse_json_output(stdout_max)
        
        exit_code_over, stdout_over, stderr_over = SpaceSimRunner.run_sim(["--headless", "5"] + spawn_args + ["--mouse", "0.0", "0.0", "-100000.0"])
        self.assertEqual(exit_code_over, 0)
        frames_over = self.parse_json_output(stdout_over)
        
        self.assertGreater(len(frames_max), 0, "No frames parsed from output")
        self.assertEqual(len(frames_max), len(frames_over))
        for f_max, f_over in zip(frames_max, frames_over):
            self.assert_approx_equal(f_max["p0"]["pos"][0], f_over["p0"]["pos"][0], abs_tol=1e-5)

    def test_T2_MOUSE_EXTREME_COORDS(self):
        args = [
            "--headless", "2", "--clear", 
            "--spawn", "0.0", "0.0", "0.0", "0.0", "1.0", 
            "--mouse", "1000000.0", "1000000.0", "50000.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        for frame in frames:
            if "p0" in frame:
                for val in frame["p0"]["pos"] + frame["p0"]["vel"]:
                    self.assertTrue(math.isfinite(val))

    def test_T2_INVALID_ARGUMENT(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--invalid-flag"])
        self.assertNotEqual(exit_code, 0)
        self.assertTrue(any(x in "".join(stderr).lower() for x in ["usage", "invalid", "error", "unknown", "argument", "option"]))

    def test_T2_INVALID_PARTICLE_VALUE(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "1", "--particles", "abc"])
        self.assertNotEqual(exit_code, 0)
        self.assertTrue(any(x in "".join(stderr).lower() for x in ["invalid", "format", "error", "particles", "number", "abc", "type"]))

    def test_T2_INVALID_HEADLESS_VALUE(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "abc"])
        self.assertNotEqual(exit_code, 0)
        self.assertTrue(any(x in "".join(stderr).lower() for x in ["invalid", "format", "error", "headless", "number", "abc", "type"]))


class Tier3CrossFeature(BaseSpaceSimTest):
    """Tier 3: Cross-Feature Combinations (5 tests, T3_GALAXY_WITH_MOUSE to T3_MAX_PARTICLES_WITH_MOUSE_AND_GRAVITY)"""

    def test_T3_GALAXY_WITH_MOUSE(self):
        args = ["--headless", "10", "--galaxy", "--mouse", "10.0", "10.0", "50000.0"]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 10)

    def test_T3_CLEAR_AND_SPAWN(self):
        args = [
            "--headless", "5", "--clear", 
            "--spawn", "1.0", "2.0", "0.1", "0.2", "10.0", 
            "--spawn", "-3.0", "4.0", "-0.3", "0.5", "20.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 5)
        self.assertEqual(frames[0]["particles"], 2)
        
        # Verify initial coordinates
        self.assert_approx_equal(frames[0]["p0"]["pos"][0], 1.0)
        self.assert_approx_equal(frames[0]["p0"]["pos"][1], 2.0)
        self.assert_approx_equal(frames[0]["p1"]["pos"][0], -3.0)
        self.assert_approx_equal(frames[0]["p1"]["pos"][1], 4.0)
        
        # Verify coordinates have changed by frame 4 (non-stationary)
        self.assertNotEqual(frames[4]["p0"]["pos"], frames[0]["p0"]["pos"])
        self.assertNotEqual(frames[4]["p1"]["pos"], frames[0]["p1"]["pos"])

    def test_T3_GALAXY_RELATIVISTIC_HIGH_GRAVITY(self):
        args = ["--headless", "10", "--galaxy", "--relativistic", "--gravity", "80.0"]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 10)

    def test_T3_SPAWN_AT_MOUSE(self):
        # Spawn particle directly at mouse gravity center (avoid/handle division by zero)
        args = [
            "--headless", "5", "--clear", 
            "--mouse", "5.0", "-5.0", "50000.0", 
            "--spawn", "5.0", "-5.0", "0.0", "0.0", "10.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        for frame in frames:
            if "p0" in frame:
                for val in frame["p0"]["pos"] + frame["p0"]["vel"]:
                    self.assertTrue(math.isfinite(val))

    def test_T3_MAX_PARTICLES_WITH_MOUSE_AND_GRAVITY(self):
        args = ["--headless", "5", "--particles", "1000000", "--gravity", "12.5", "--mouse", "0.0", "0.0", "-25000.0"]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 5)


class Tier4RealWorld(BaseSpaceSimTest):
    """Tier 4: Real-world Application Scenarios (5 tests, T4_GALAXY_STABILITY_100_FRAMES to T4_HIGH_VELOCITY_DISPERSAL)"""

    def test_T4_GALAXY_STABILITY_100_FRAMES(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "100", "--galaxy"], timeout=45.0)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 100)

    def test_T4_CHAOTIC_THREE_BODY(self):
        args = [
            "--headless", "200", "--clear",
            "--spawn", "-0.97000436", "0.24308753", "0.46620531", "0.43236573", "1.0",
            "--spawn", "0.97000436", "-0.24308753", "0.46620531", "0.43236573", "1.0",
            "--spawn", "0.0", "0.0", "-0.93241062", "-0.86473146", "1.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args, timeout=30.0)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 200)
        for frame in frames:
            for p_id in ["p0", "p1", "p2"]:
                if p_id in frame:
                    for val in frame[p_id]["pos"] + frame[p_id]["vel"]:
                        self.assertTrue(math.isfinite(val))

    def test_T4_MAX_PARTICLES_100_FRAMES(self):
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(["--headless", "100", "--particles", "1000000"], timeout=60.0)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertEqual(len(frames), 100)

    def test_T4_HIGH_GRAVITY_COLLAPSE(self):
        args = [
            "--headless", "50", "--clear", "--gravity", "100.0",
            "--spawn", "-1.0", "0.0", "0.0", "0.0", "1000.0",
            "--spawn", "1.0", "0.0", "0.0", "0.0", "1000.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        
        dist = []
        for frame in frames:
            if "p0" in frame and "p1" in frame:
                dx = frame["p0"]["pos"][0] - frame["p1"]["pos"][0]
                dy = frame["p0"]["pos"][1] - frame["p1"]["pos"][1]
                dist.append(math.sqrt(dx*dx + dy*dy))
        
        self.assertGreater(len(dist), 1)
        # Collapse means they get closer overall
        self.assertLess(dist[-1], dist[0])

    def test_T4_HIGH_VELOCITY_DISPERSAL(self):
        args = [
            "--headless", "50", "--clear",
            "--spawn", "-0.5", "0.0", "-50.0", "0.0", "1.0",
            "--spawn", "0.5", "0.0", "50.0", "0.0", "1.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        
        dist = []
        for frame in frames:
            if "p0" in frame and "p1" in frame:
                dx = frame["p0"]["pos"][0] - frame["p1"]["pos"][0]
                dy = frame["p0"]["pos"][1] - frame["p1"]["pos"][1]
                dist.append(math.sqrt(dx*dx + dy*dy))
        
        if len(dist) <= 1:
            print("HIGH_VELOCITY_DISPERSAL stdout:", stdout)
            print("HIGH_VELOCITY_DISPERSAL stderr:", stderr)
        self.assertGreater(len(dist), 1)
        # Dispersal means they move further apart
        self.assertGreater(dist[-1], dist[0])


class Tier5AdversarialCoverageHardening(BaseSpaceSimTest):
    """Tier 5: Adversarial Coverage Hardening (5 tests)"""

    def parse_json_output(self, stdout_lines: List[str]) -> List[Dict[str, Any]]:
        """Override to replace lowercase 'nan' and 'inf' with Python-compatible values."""
        preprocessed = []
        for line in stdout_lines:
            # Replace lowercase 'nan' with 'NaN' and 'inf' with 'Infinity' to allow Python json loads to parse them
            fixed_line = line.replace("nan", "NaN").replace("inf", "Infinity")
            preprocessed.append(fixed_line)
        return super().parse_json_output(preprocessed)

    def test_T5_QUADTREE_EXHAUSTION_STRESS(self):
        """
        Adversarial Test 1: Node Pool Exhaustion Stress.
        Forces the quadtree node pool (2,000,000 nodes) to its limit by spawning 
        1,000,000 particles under high gravity and attractive mouse force.
        This triggers tree depth splitting. We check that it completes without GPU hangs/crashes,
        that no Vulkan validation errors are triggered, and that particle positions remain finite.
        """
        args = [
            "--headless", "5", 
            "--particles", "1000000", 
            "--gravity", "100.0", 
            "--mouse", "0.0", "0.0", "50000.0"
        ]
        # Set a reasonable timeout to detect GPU hangs/crashes
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args, timeout=60.0)
        self.assertEqual(exit_code, 0, f"Process crashed or hung under node exhaustion stress. Stderr: {os.linesep.join(stderr)}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 0)
        
        # Verify that the active particles printed do not have NaN or Infinite positions
        for frame in frames:
            for p_key, p_val in frame.items():
                if p_key.startswith("p") and p_key not in ["particles", "frame"]:
                    for coord in p_val["pos"]:
                        self.assertTrue(math.isfinite(coord), f"Particle {p_key} has non-finite position: {coord}")

    def test_T5_MASS_CONSERVATION_COLLISION(self):
        """
        Adversarial Test 2: Mass Conservation During Parallel Collisions.
        Spawns 60 pairs of particles (120 particles in total, spanning multiple GPU warps) 
        on direct head-on collision courses in a zero-gravity environment.
        This tests memory safety, synchronization, and mass conservation during dense concurrent collisions.
        Asserts that after collision (Frame 13+), all 60 pairs merge exactly into 60 particles, 
        and the total mass remains conserved at exactly 900.0.
        """
        args = ["--headless", "15", "--clear", "--gravity", "0.0"]
        # Spawn 60 pairs. Spaced vertically by 0.6 so they do not collide with other pairs.
        # Particle i is at x = -1.0, vx = 5.0, mass = 10.0
        # Particle i+60 is at x = 1.0, vx = -5.0, mass = 5.0
        for i in range(60):
            y = -18.0 + i * 0.6
            args += ["--spawn", "-1.0", f"{y:.2f}", "5.0", "0.0", "10.0"]
        for i in range(60):
            y = -18.0 + i * 0.6
            args += ["--spawn", "1.0", f"{y:.2f}", "-5.0", "0.0", "5.0"]

        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {stderr}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 13)

        # Before collision (Frame 0 to 12), active count must be 120
        for frame in frames[:13]:
            self.assertEqual(frame["particles"], 120)

        # After collision (Frame 13 and 14), active count must be 60 (all pairs merged)
        # And the total mass of the 60 active particles must be exactly 900.0
        for frame in frames[13:]:
            self.assertEqual(frame["particles"], 60)
            total_mass = 0.0
            p_keys = [k for k in frame.keys() if k.startswith("p") and k not in ["particles", "frame"]]
            for p_key in p_keys:
                total_mass += frame[p_key]["mass"]
            self.assert_approx_equal(total_mass, 900.0, abs_tol=1e-3)

    def test_T5_IDENTICAL_COORDINATES_DROP(self):
        """
        Adversarial Test 3: Identical Coordinates Tree Drop and MAC-Softening.
        Spawns 3 particles at the exact same coordinate.
        Asserts that they merge into 1 particle of mass 30.0.
        """
        args = [
            "--headless", "5", "--clear",
            "--spawn", "0.0", "0.0", "0.0", "0.0", "10.0",
            "--spawn", "0.0", "0.0", "0.0", "0.0", "10.0",
            "--spawn", "0.0", "0.0", "0.0", "0.0", "10.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {stderr}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 0)

        last_frame = frames[-1]
        self.assertEqual(last_frame["particles"], 1)
        self.assert_approx_equal(last_frame["p0"]["mass"], 30.0, abs_tol=1e-3)

    def test_T5_WARP_DEADLOCK_DENSE_SPAWN(self):
        """
        Adversarial Test 4: Dense Cluster Warp Contention.
        Spawns 1000 particles in a tiny grid of size 0.0001. This causes extreme warp-level 
        contention in the spin-wait loop of the insert shader.
        This test checks that the timeout protection prevents a full GPU hang/deadlock,
        enabling the simulation to complete within the timeout, even if some particles are dropped.
        """
        spawn_args = []
        grid_size = 10
        spacing = 0.00001
        for i in range(grid_size):
            for j in range(grid_size):
                for k in range(10): # 1000 particles
                    x = (i - grid_size/2) * spacing
                    y = (j - grid_size/2) * spacing
                    spawn_args += ["--spawn", f"{x:.6f}", f"{y:.6f}", "0.0", "0.0", "1.0"]
        
        args = ["--headless", "5", "--clear"] + spawn_args
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args, timeout=25.0)
        self.assertEqual(exit_code, 0, f"Process hung or failed under dense spawn contention: {stderr}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 0)

    def test_T5_NAN_COORDINATE_PROPAGATION(self):
        """
        Adversarial Test 5: NaN Coordinate Propagation.
        Spawns a particle with NaN coordinates. Confirms that IEEE 754 NaN comparison
        failure rules in GLSL correctly isolate the NaN particle, preventing it from 
        corrupting normal particles (which would propagate NaN to their positions).
        Asserts that the normal particle's coordinates remain finite across all frames.
        """
        args = [
            "--headless", "5", "--clear",
            "--spawn", "1.0", "1.0", "0.0", "0.0", "10.0",
            "--spawn", "nan", "nan", "0.0", "0.0", "10.0"
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process crashed when handling NaN coordinates: {stderr}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 1)

        # Check if the normal particle (p0) was corrupted by NaN propagation
        # If NaN propagates through the quadtree, p0's coordinates in frame 1+ will become NaN
        for frame in frames[1:]:
            if "p0" in frame:
                pos = frame["p0"]["pos"]
                for coord in pos:
                    self.assertTrue(math.isfinite(coord), "Normal particle pos corrupted to NaN/Inf by tree propagation!")


if __name__ == "__main__":
    unittest.main()


