import subprocess
import sys
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "wait_l1w_gateway_network.py"


def run_check(local, robot):
    return subprocess.run(
        [sys.executable, str(SCRIPT), local, robot, "--timeout", "0.1"],
        capture_output=True,
        text=True,
        timeout=2,
    )


def test_accepts_bound_address_with_matching_route():
    assert run_check("127.0.0.1", "127.0.0.1").returncode == 0


def test_rejects_missing_address_and_wrong_route():
    assert run_check("192.0.2.123", "127.0.0.1").returncode == 1
    assert run_check("127.0.0.2", "127.0.0.1").returncode == 1
