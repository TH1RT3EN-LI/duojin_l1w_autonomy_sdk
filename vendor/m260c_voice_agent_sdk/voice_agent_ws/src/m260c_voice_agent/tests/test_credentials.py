import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.credentials import CredentialError, load_credentials


class CredentialsTest(unittest.TestCase):
    def test_env_overrides_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            key_file = Path(tmp) / "api_key"
            key_file.write_text("DASHSCOPE_API_KEY=file-key\nDASHSCOPE_REGION=cn-beijing\n", encoding="utf-8")
            creds = load_credentials(
                env={"DASHSCOPE_API_KEY": "env-key", "DASHSCOPE_REGION": "ap-southeast-1"},
                key_file=key_file,
                search_start=tmp,
            )
            self.assertEqual(creds.api_key, "env-key")
            self.assertEqual(creds.region, "ap-southeast-1")

    def test_file_fallback(self):
        with tempfile.TemporaryDirectory() as tmp:
            key_file = Path(tmp) / "api_key"
            key_file.write_text("export DASHSCOPE_API_KEY='file-key'\n", encoding="utf-8")
            creds = load_credentials(env={}, key_file=key_file, search_start=tmp)
            self.assertEqual(creds.api_key, "file-key")

    def test_missing_key_has_clear_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            with self.assertRaises(CredentialError) as ctx:
                load_credentials(env={}, key_file=Path(tmp) / "missing", search_start=tmp)
            self.assertIn("DASHSCOPE_API_KEY", str(ctx.exception))


if __name__ == "__main__":
    unittest.main()
