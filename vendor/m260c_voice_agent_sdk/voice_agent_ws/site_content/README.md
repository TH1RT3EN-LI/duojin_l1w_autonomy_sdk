# M260C Site Content

This directory is the operator-maintained content bundle for the robot-side
voice module.

- `guide_scenes.json`: guide scene registry. Edit scene IDs, titles, spoken
  text, and the matching local WAV path here.
- `guide_audio/`: local guide narration WAV files stored on WSL/the robot
  industrial PC.
- `knowledge/`: Markdown files used by the local RAG index for Qwen Omni
  Realtime dialogue mode.

Paths in `guide_scenes.json` are relative to `voice_agent_ws/`. After editing
Markdown knowledge files, run `scripts/rebuild_knowledge_index.sh`.
