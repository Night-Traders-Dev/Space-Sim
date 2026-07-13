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
        This triggers tree depth splitting and checks for out-of-bounds GPU writes or crashes.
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

    def test_T5_MASS_CONSERVATION_COLLISION(self):
        """
        Adversarial Test 2: Mass Conservation During Collision.
        Spawns two particles on a head-on collision course. Calculates the sum of masses 
        before and after collision to ensure that mass is not lost due to parallel write races.
        """
        args = [
            "--headless", "15", "--clear",
            "--spawn", "-1.0", "0.0", "5.0", "0.0", "10.0",  # p0: x=-1.0, vx=5.0, mass=10.0
            "--spawn", "1.0", "0.0", "-5.0", "0.0", "5.0"    # p1: x=1.0, vx=-5.0, mass=5.0
        ]
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args)
        self.assertEqual(exit_code, 0, f"Process failed with stderr: {stderr}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 0)

        # Check total mass in each frame. It must be exactly 15.0
        for idx, frame in enumerate(frames):
            total_mass = 0.0
            for p_key in ["p0", "p1"]:
                if p_key in frame:
                    total_mass += frame[p_key]["mass"]
            self.assert_approx_equal(total_mass, 15.0, abs_tol=1e-3)

    def test_T5_IDENTICAL_COORDINATES_DROP(self):
        """
        Adversarial Test 3: Identical Coordinates Tree Drop.
        Spawns 3 particles at the exact same coordinate. This triggers depth subdivisions 
        down to the max depth (32). Checks that the third particle is not silently dropped, 
        and mass conservation is preserved.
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

        # In a correct physics simulation, overlapping particles at identical coordinates must merge.
        # So in the last frame, only 1 particle should remain active, with mass 30.0.
        # The current buggy implementation fails to merge them (active count remains 3) 
        # because the insert loop silently drops particles during identical coordinate splits.
        last_frame = frames[-1]
        self.assertEqual(last_frame["particles"], 1, f"Expected particles to merge into 1, but got {last_frame['particles']} active particles due to identical coordinate tree drop.")
        self.assert_approx_equal(last_frame["p0"]["mass"], 30.0, abs_tol=1e-3)

    def test_T5_WARP_DEADLOCK_DENSE_SPAWN(self):
        """
        Adversarial Test 4: Dense Cluster Warp Contention.
        Spawns 1000 particles in a tiny grid of size 0.0001. This causes extreme warp-level 
        serialization and contention in the spin-wait loop of the insert shader.
        Checks if it completes without deadlock/hang and simulates correctly.
        """
        # Generate 1000 spawn arguments in a tiny grid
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
        exit_code, stdout, stderr = SpaceSimRunner.run_sim(args, timeout=20.0)
        self.assertEqual(exit_code, 0, f"Process hung or failed under dense spawn contention: {stderr}")
        self.assert_no_vulkan_errors(stderr)
        frames = self.parse_json_output(stdout)
        self.assertGreater(len(frames), 0)

        # Because the particles are extremely dense and overlapping, they should merge.
        # But warp contention and spin-wait timeouts cause massive silent particle drops,
        # meaning they are never inserted into the tree and fail to collide/merge.
        # We assert that the number of active particles decreases as they merge.
        last_frame = frames[-1]
        self.assertLess(last_frame["particles"], 500, f"Expected particles to merge, but got {last_frame['particles']} active particles due to warp contention drops.")

    def test_T5_NAN_COORDINATE_PROPAGATION(self):
        """
        Adversarial Test 5: NaN Coordinate Propagation.
        Spawns a particle with NaN coordinates. Checks if the simulation handles it 
        safely or if the NaN propagates and corrupts other particles in the tree.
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
                    # We assert that the normal particle's coordinates are NOT NaN/Inf
                    # This test will FAIL if the implementation has the propagation bug, proving the vulnerability!
                    self.assertTrue(math.isfinite(coord), "Normal particle pos corrupted to NaN/Inf by tree propagation!")

if __name__ == "__main__":
    unittest.main()
