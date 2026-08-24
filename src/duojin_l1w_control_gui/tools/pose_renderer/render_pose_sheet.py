"""Render the canonical L1W standing pose into the Android action-card sheet."""

from __future__ import annotations

import os
import sys
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "xcb" if os.environ.get("DISPLAY") else "offscreen")
os.environ.setdefault("QT_SCALE_FACTOR", "1")
os.environ.setdefault("QSG_RHI_BACKEND", "opengl")
os.environ.setdefault("LIBGL_ALWAYS_SOFTWARE", "1")

from PySide6.QtCore import Qt, QTimer, QUrl
from PySide6.QtGui import QColor, QGuiApplication, QImage, QPainter
from PySide6.QtQml import QQmlApplicationEngine
from PySide6.QtQuick import QQuickWindow


TILE_SIZE = 512
COLUMNS = 3
ROWS = 2


def main() -> int:
    if len(sys.argv) != 2:
        print("Usage: render_pose_sheet.py OUTPUT.png", file=sys.stderr)
        return 2

    output_path = Path(sys.argv[1]).expanduser().resolve()
    output_path.parent.mkdir(parents=True, exist_ok=True)

    app = QGuiApplication(sys.argv)
    engine = QQmlApplicationEngine()
    qml_path = Path(__file__).with_name("StandPoseRenderer.qml").resolve()
    engine.load(QUrl.fromLocalFile(str(qml_path)))
    if not engine.rootObjects():
        print("Could not load the L1W pose-renderer window", file=sys.stderr)
        return 3

    window = engine.rootObjects()[0]
    if not isinstance(window, QQuickWindow):
        print("The L1W pose-renderer root is not a QQuickWindow", file=sys.stderr)
        return 4

    result = {"code": 0}

    def capture() -> None:
        frame = window.grabWindow()
        if frame.isNull():
            print("The rendered L1W window capture is empty", file=sys.stderr)
            result["code"] = 5
            app.quit()
            return

        tile = frame.scaled(
            TILE_SIZE,
            TILE_SIZE,
            aspectMode=Qt.AspectRatioMode.IgnoreAspectRatio,
            mode=Qt.TransformationMode.SmoothTransformation,
        )
        sheet = QImage(
            TILE_SIZE * COLUMNS,
            TILE_SIZE * ROWS,
            QImage.Format.Format_RGBA8888,
        )
        sheet.fill(QColor("#071019"))

        painter = QPainter(sheet)
        for row in range(ROWS):
            for column in range(COLUMNS):
                painter.drawImage(column * TILE_SIZE, row * TILE_SIZE, tile)
        painter.end()

        if not sheet.save(str(output_path), "PNG"):
            print(f"Could not save {output_path}", file=sys.stderr)
            result["code"] = 6
        app.quit()

    QTimer.singleShot(2200, capture)
    app.exec()
    return result["code"]


if __name__ == "__main__":
    raise SystemExit(main())
