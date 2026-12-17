"""Writes yellow and red copies of an Xcursor theme: recolor.py SOURCE_THEME OUT_DIR"""
import shutil, struct, sys
from pathlib import Path
import numpy as np

OUTLINE = (0x20, 0x20, 0x20)
THEMES = {"cursor-alert-warning": (0xF8, 0xE4, 0x5C), "cursor-alert-error": (0xFF, 0x5C, 0x4D)}
IMAGE = 0xFFFD0002

def recolor(data, color):
    """The dark fill becomes `color` and the light outline becomes dark."""
    data = bytearray(data)
    assert data[:4] == b"Xcur"
    header, _, ntoc = struct.unpack_from("<III", data, 4)
    for i in range(ntoc):
        kind, _, pos = struct.unpack_from("<III", data, header + 12 * i)
        if kind != IMAGE:
            continue
        size = struct.unpack_from("<I", data, pos)[0]
        w, h = struct.unpack_from("<II", data, pos + 16)
        px = np.frombuffer(data, np.uint8, w * h * 4, pos + size).reshape(-1, 4)
        p = px.astype(float)
        alpha = p[:, 3:]
        light = p[:, :3].mean(axis=1, keepdims=True) / np.maximum(alpha, 1)
        fill, outline = np.array(color[::-1]), np.array(OUTLINE[::-1])
        px[:, :3] = np.clip((fill * (1 - light) + outline * light) * alpha / 255, 0, alpha)
    return data

source, out = Path(sys.argv[1]), Path(sys.argv[2])
for name, color in THEMES.items():
    if (out / name).exists():
        shutil.rmtree(out / name)
    cursors = out / name / "cursors"
    shutil.copytree(source / "cursors", cursors, symlinks=True)
    (out / name / "index.theme").write_text(f"[Icon Theme]\nName={name}\n")
    for f in cursors.iterdir():
        if not f.is_symlink():
            f.write_bytes(recolor(f.read_bytes(), color))
