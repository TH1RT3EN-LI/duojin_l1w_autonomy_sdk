from pathlib import Path

from duojin_l1w_remote_bridge.map_save import artifact_signatures
from duojin_l1w_remote_bridge.map_save import completed_map_save


def test_save_requires_every_artifact_to_be_replaced(tmp_path: Path) -> None:
    for name in ("map.pcd", "map.pgm", "map.yaml", "map.txt"):
        (tmp_path / name).write_bytes(b"old")
    previous = artifact_signatures(tmp_path)

    for name in ("map.pcd", "map.pgm", "map.yaml"):
        (tmp_path / name).write_bytes(b"new-content")
    assert not completed_map_save(tmp_path, previous)

    (tmp_path / "map.txt").write_bytes(b"new-content")
    assert completed_map_save(tmp_path, previous)


def test_save_rejects_empty_artifacts(tmp_path: Path) -> None:
    previous = artifact_signatures(tmp_path)
    for name in ("map.pcd", "map.pgm", "map.yaml", "map.txt"):
        (tmp_path / name).touch()
    assert not completed_map_save(tmp_path, previous)
