import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.image_capture import capture_image_if_requested, should_include_image_once, snapshot_from_config


class ImageCaptureTest(unittest.TestCase):
    def test_visual_request_terms(self):
        self.assertTrue(should_include_image_once("你看一下这是什么"))
        self.assertTrue(should_include_image_once("take a photo"))
        self.assertFalse(should_include_image_once("你好"))

    def test_disabled_capture_logs_requested_not_configured(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            result = capture_image_if_requested(
                "看一下",
                {"enabled": False},
                Path(tmpdir),
                Path(tmpdir) / "out",
            )

        self.assertTrue(result.requested)
        self.assertEqual(result.status, "requested_not_configured")
        self.assertIsNone(result.image_file)

    def test_static_file_capture_copies_snapshot(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            source = workspace / "source.jpg"
            source.write_bytes(b"image")
            result = capture_image_if_requested(
                "拍一张",
                {"enabled": True, "source": "static_file", "snapshot_path": "source.jpg"},
                workspace,
                workspace / "out",
            )

            self.assertEqual(result.status, "captured")
            self.assertIsNotNone(result.image_file)
            self.assertEqual(Path(result.image_file).read_bytes(), b"image")

    def test_command_capture_creates_snapshot(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            result = capture_image_if_requested(
                "camera",
                {
                    "enabled": True,
                    "source": "command",
                    "command": ["python3", "-c", "from pathlib import Path; Path(r'{output}').write_bytes(b'image')"],
                },
                workspace,
                workspace / "out",
            )

            self.assertEqual(result.status, "captured")
            self.assertEqual(Path(result.image_file).read_bytes(), b"image")

    def test_snapshot_from_config_resolves_relative_path(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            path = workspace / "source.jpg"
            path.write_bytes(b"image")

            self.assertEqual(snapshot_from_config({"snapshot_path": "source.jpg"}, workspace), path)


if __name__ == "__main__":
    unittest.main()
