import sys
import os
import unittest

# Add Space-Sim/test directory to python path so we can import test_runner
sys.path.append(os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "test")))

from proposed_tests import Tier5AdversarialCoverageHardening

if __name__ == "__main__":
    suite = unittest.TestLoader().loadTestsFromTestCase(Tier5AdversarialCoverageHardening)
    runner = unittest.TextTestRunner(verbosity=2)
    result = runner.run(suite)
    sys.exit(0 if result.wasSuccessful() else 1)
