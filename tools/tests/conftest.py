"""Shared test settings: where Blender and pwsh are, and the marker for tests that need them.

Test modules import these names (`from conftest import BLENDER, needs_blender`), so the Blender
path is written once here and in tools/blender/run.ps1, which uses the same default.
"""

import os
import shutil
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[2]
RUN_PS1 = ROOT / "tools" / "blender" / "run.ps1"
BLENDER = Path(os.environ.get(
    "BLENDER_PATH", r"C:\Program Files\Blender Foundation\Blender 5.1\blender.exe"))
PWSH = shutil.which("pwsh")

needs_blender = pytest.mark.skipif(
    os.name != "nt" or PWSH is None or not BLENDER.exists(),
    reason="needs Windows, pwsh and Blender 5.1 (set BLENDER_PATH); skipped on CI without Blender")
