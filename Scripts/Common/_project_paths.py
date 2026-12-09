"""Shared project-relative path helpers for EbbingRainbow Python scripts.

Avoids hardcoded drive letters / machine-specific directories across dev machines.
"""
from __future__ import annotations

import os
import sys
from pathlib import Path

SCRIPTS_DIR: Path = Path(__file__).resolve().parent.parent
PROJECT_ROOT: Path = SCRIPTS_DIR.parent


def proj_path(*parts: str) -> str:
    """Return an OS-native path string relative to the project root."""
    return str(PROJECT_ROOT.joinpath(*parts))


def proj_posix(*parts: str) -> str:
    """Return a forward-slash path string relative to the project root."""
    return PROJECT_ROOT.joinpath(*parts).as_posix()


def find_steeragents_src() -> str | None:
    """Locate SteerAgents client/src via STEERAGENTS_HOME, in-tree, or sibling repo."""
    candidates = [
        os.environ.get("STEERAGENTS_HOME"),
        str(PROJECT_ROOT / "SteerAgents"),
        str(PROJECT_ROOT.parent / "SteerAgents"),
    ]
    for root in filter(None, candidates):
        for sub in ("client/src", "client"):
            p = Path(root) / sub
            if (p / "steeragents").is_dir():
                return str(p)
    return None


def ensure_steeragents() -> str | None:
    """Ensure `steeragents` is importable, adding the detected source path if needed."""
    src = find_steeragents_src()
    if src and src not in sys.path:
        sys.path.insert(0, src)
    return src


def find_font_file(filename: str) -> str | None:
    """Find a font file in repo source fonts or local user/system Windows font dirs."""
    candidates = [
        PROJECT_ROOT / "Content" / "UI" / "Fonts" / "Source" / filename,
        Path(os.environ.get("LOCALAPPDATA", "")) / "Microsoft" / "Windows" / "Fonts" / filename,
        Path(os.environ.get("WINDIR", r"C:\Windows")) / "Fonts" / filename,
    ]
    for p in candidates:
        if p.is_file():
            return str(p)
    return None
