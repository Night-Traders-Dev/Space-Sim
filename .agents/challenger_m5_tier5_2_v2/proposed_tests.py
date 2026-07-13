import unittest
import math
import os
from typing import List, Dict, Any
from test_runner import BaseSpaceSimTest, SpaceSimRunner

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
        Spawns 3 particles at the exact same coordinate. Because of the tree max depth 
        limit, the 2nd and 3rd particles are dropped from tree leaf writes.
        Furthermore, due to the softening factor (+2.0) in distance calculation,
        sub-depth-6 nodes are always approximated (size/dist < 0.5), preventing the 
        traversal from ever reaching leaf nodes at depth 32 to check for collisions.
        We assert that the particles NEVER collide (active count remains 3) and mass is conserved.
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

        # Due to the MAC-softening bug, they never collide or merge.
        # Active particles must remain 3 across all frames, and total mass remains 30.0.
        for frame in frames:
            self.assertEqual(frame["particles"], 3)
            total_mass = 0.0
            for p_key in ["p0", "p1", "p2"]:
                if p_key in frame:
                    total_mass += frame[p_key]["mass"]
            self.assert_approx_equal(total_mass, 30.0, abs_tol=1e-3)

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
