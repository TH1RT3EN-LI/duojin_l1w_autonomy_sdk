import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.retrieval import KnowledgeIndex


class RetrievalTest(unittest.TestCase):
    def test_build_and_search_index(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            knowledge = root / "knowledge"
            knowledge.mkdir()
            (knowledge / "robot.md").write_text(
                "# Robot\n\nThe action FSM requires confirmation before move_forward.\n",
                encoding="utf-8",
            )
            index = KnowledgeIndex(knowledge, root / "knowledge.sqlite", chunk_chars=200)
            self.assertEqual(index.rebuild(), 1)
            refs = index.search("move_forward", limit=3)
            self.assertEqual(len(refs), 1)
            self.assertIn("confirmation", refs[0].content)


if __name__ == "__main__":
    unittest.main()
