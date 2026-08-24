import json
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.config import deep_merge, load_config_set


class ConfigTest(unittest.TestCase):
    def test_deep_merge_preserves_nested_defaults(self):
        merged = deep_merge({"adapter": {"type": "mock", "path": "a"}, "actions": {"stop": {}}}, {"adapter": {"type": "jsonl_handoff"}})

        self.assertEqual(merged["adapter"]["type"], "jsonl_handoff")
        self.assertEqual(merged["adapter"]["path"], "a")
        self.assertIn("stop", merged["actions"])

    def test_load_config_set_applies_actions_overlay(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            config_dir = workspace / "config"
            config_dir.mkdir()
            for name in ["model", "audio", "knowledge", "vision"]:
                (config_dir / f"{name}.json").write_text("{}", encoding="utf-8")
            (config_dir / "actions.json").write_text(
                json.dumps({"adapter": {"type": "mock", "path": "logs/actions.jsonl"}, "actions": {"stop": {}}}),
                encoding="utf-8",
            )
            (config_dir / "actions.handoff.example.json").write_text(
                json.dumps({"adapter": {"type": "jsonl_handoff"}}),
                encoding="utf-8",
            )

            configs = load_config_set(workspace, overrides={"actions": "actions.handoff.example.json"})

            self.assertEqual(configs["actions"]["adapter"]["type"], "jsonl_handoff")
            self.assertEqual(configs["actions"]["adapter"]["path"], "logs/actions.jsonl")
            self.assertIn("stop", configs["actions"]["actions"])


if __name__ == "__main__":
    unittest.main()
