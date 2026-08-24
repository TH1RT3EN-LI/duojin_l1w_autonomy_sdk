import importlib.util
from pathlib import Path
import unittest


SCRIPT = Path(__file__).parents[1] / "scripts" / "run_l1w_esp32_valve_relay.py"
SPEC = importlib.util.spec_from_file_location("valve_relay", SCRIPT)
RELAY = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(RELAY)


class SerialResponseTest(unittest.TestCase):
    def test_accepts_matching_ack(self):
        self.assertEqual(RELAY.parse_serial_response("ACK 17 W", 17, "W"), (True, ""))

    def test_ignores_stale_ack(self):
        self.assertIsNone(RELAY.parse_serial_response("ACK 16 W", 17, "W"))

    def test_rejects_wrong_relay(self):
        self.assertEqual(
            RELAY.parse_serial_response("ACK 17 S", 17, "W"),
            (False, "valve_serial_ack_mismatch"),
        )

    def test_propagates_firmware_error(self):
        self.assertEqual(
            RELAY.parse_serial_response("ERR 17 bad_relay", 17, "W"),
            (False, "valve_esp32_bad_relay"),
        )

    def test_ignores_startup_banner(self):
        self.assertIsNone(
            RELAY.parse_serial_response("READY valve-relay-v1", 17, "W")
        )


if __name__ == "__main__":
    unittest.main()
