"""Cancellation and game changes must not corrupt retained traversal buffers."""
import os
from pathlib import Path
import subprocess


def test_traversal_buffers_survive_cancellation_and_game_changes(tmp_path):
    root = Path(__file__).resolve().parents[1]
    target = tmp_path / "buffer-safety"
    compiler = os.environ.get("CXX", "/usr/bin/clang++" if os.uname().sysname == "Darwin" else "c++")
    subprocess.run(
        [compiler, "-std=c++17", "-O2", "-pthread", "-I", str(root / "engine"),
         str(root / "tests/traversal_buffers_harness.cpp"), "-o", str(target)],
        check=True, capture_output=True, timeout=180,
    )
    result = subprocess.run([str(target)], capture_output=True, text=True, timeout=90)
    assert result.returncode == 0, result.stderr
    assert result.stdout.strip() == '{"ok":true}'
