from __future__ import annotations

import argparse
import re
import sqlite3
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable

from .config import load_json, resolve_under, resolve_workspace


@dataclass(frozen=True)
class KnowledgeRef:
    id: int
    path: str
    title: str
    content: str
    score: float = 0.0


def chunk_markdown(path: Path, chunk_chars: int = 900) -> Iterable[tuple[str, str]]:
    title = path.stem
    buffer: list[str] = []
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("#"):
            if buffer:
                yield title, "\n".join(buffer).strip()
                buffer = []
            title = line.lstrip("#").strip() or path.stem
            continue
        if not line.strip() and buffer:
            text = "\n".join(buffer).strip()
            while len(text) > chunk_chars:
                yield title, text[:chunk_chars].strip()
                text = text[chunk_chars:]
            if text:
                yield title, text
            buffer = []
            continue
        buffer.append(line)
    if buffer:
        text = "\n".join(buffer).strip()
        while len(text) > chunk_chars:
            yield title, text[:chunk_chars].strip()
            text = text[chunk_chars:]
        if text:
            yield title, text


class KnowledgeIndex:
    def __init__(self, knowledge_dir: Path, db_path: Path, chunk_chars: int = 900):
        self.knowledge_dir = knowledge_dir
        self.db_path = db_path
        self.chunk_chars = chunk_chars

    def rebuild(self) -> int:
        self.db_path.parent.mkdir(parents=True, exist_ok=True)
        with sqlite3.connect(self.db_path) as conn:
            conn.execute("DROP TABLE IF EXISTS chunks")
            conn.execute("DROP TABLE IF EXISTS chunks_fts")
            conn.execute(
                "CREATE TABLE chunks (id INTEGER PRIMARY KEY, path TEXT NOT NULL, title TEXT NOT NULL, content TEXT NOT NULL)"
            )
            fts_available = True
            try:
                conn.execute("CREATE VIRTUAL TABLE chunks_fts USING fts5(path, title, content)")
            except sqlite3.OperationalError:
                fts_available = False

            count = 0
            for md_path in sorted(self.knowledge_dir.rglob("*.md")):
                rel_path = str(md_path.relative_to(self.knowledge_dir))
                for title, content in chunk_markdown(md_path, self.chunk_chars):
                    if not content:
                        continue
                    cursor = conn.execute(
                        "INSERT INTO chunks(path, title, content) VALUES (?, ?, ?)",
                        (rel_path, title, content),
                    )
                    rowid = cursor.lastrowid
                    if fts_available:
                        conn.execute(
                            "INSERT INTO chunks_fts(rowid, path, title, content) VALUES (?, ?, ?, ?)",
                            (rowid, rel_path, title, content),
                        )
                    count += 1
            conn.commit()
            return count

    def ensure(self) -> None:
        if not self.db_path.exists():
            self.rebuild()
            return
        try:
            with sqlite3.connect(self.db_path) as conn:
                row = conn.execute("SELECT COUNT(*) FROM chunks").fetchone()
            if not row or row[0] == 0:
                self.rebuild()
        except sqlite3.Error:
            self.rebuild()

    def search(self, query: str, limit: int = 3) -> list[KnowledgeRef]:
        self.ensure()
        query = query.strip()
        if not query:
            return []
        with sqlite3.connect(self.db_path) as conn:
            if self._table_exists(conn, "chunks_fts"):
                refs = self._search_fts(conn, query, limit)
                if refs:
                    return refs
            return self._search_like(conn, query, limit)

    def _search_fts(self, conn: sqlite3.Connection, query: str, limit: int) -> list[KnowledgeRef]:
        match_query = sanitize_fts_query(query)
        if not match_query:
            return []
        try:
            rows = conn.execute(
                """
                SELECT chunks.id, chunks.path, chunks.title, chunks.content, bm25(chunks_fts) AS score
                FROM chunks_fts
                JOIN chunks ON chunks.id = chunks_fts.rowid
                WHERE chunks_fts MATCH ?
                ORDER BY score
                LIMIT ?
                """,
                (match_query, limit),
            ).fetchall()
        except sqlite3.Error:
            return []
        return [KnowledgeRef(*row) for row in rows]

    def _search_like(self, conn: sqlite3.Connection, query: str, limit: int) -> list[KnowledgeRef]:
        pattern = f"%{query.lower()}%"
        rows = conn.execute(
            """
            SELECT id, path, title, content, 0.0
            FROM chunks
            WHERE lower(title) LIKE ? OR lower(content) LIKE ?
            LIMIT ?
            """,
            (pattern, pattern, limit),
        ).fetchall()
        return [KnowledgeRef(*row) for row in rows]

    @staticmethod
    def _table_exists(conn: sqlite3.Connection, table: str) -> bool:
        row = conn.execute("SELECT name FROM sqlite_master WHERE type='table' AND name=?", (table,)).fetchone()
        return bool(row)


def sanitize_fts_query(query: str) -> str:
    terms = re.findall(r"[\w\u4e00-\u9fff]+", query.lower())
    terms = [term for term in terms if len(term) > 1 or re.search(r"[\u4e00-\u9fff]", term)]
    return " OR ".join(terms[:12])


def build_from_workspace(workspace: Path) -> KnowledgeIndex:
    config = load_json(workspace / "config" / "knowledge.json")
    knowledge_dir = resolve_under(workspace, config.get("knowledge_dir", "knowledge"))
    db_path = resolve_under(workspace, config.get("index_path", ".cache/knowledge.sqlite"))
    return KnowledgeIndex(knowledge_dir=knowledge_dir, db_path=db_path, chunk_chars=int(config.get("chunk_chars", 900)))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Build or query the local voice-agent knowledge index.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--rebuild", action="store_true")
    parser.add_argument("--query", default="")
    parser.add_argument("--limit", type=int, default=3)
    args = parser.parse_args(argv)

    workspace = resolve_workspace(args.workspace)
    index = build_from_workspace(workspace)
    if args.rebuild:
        count = index.rebuild()
        print(f"Indexed {count} knowledge chunks into {index.db_path}")
    if args.query:
        for ref in index.search(args.query, args.limit):
            print(f"[{ref.id}] {ref.path} :: {ref.title}\n{ref.content}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
