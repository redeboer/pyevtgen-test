"""Data files that are bundled with the package."""

from __future__ import annotations

from pathlib import Path

from pyevtgen import _core

DATA_DIR = Path(_core.__file__).parent / "data"
DECAY_FILE = DATA_DIR / "DECAY.DEC"
PARTICLE_TABLE = DATA_DIR / "evt.pdl"
PYTHIA8_XML_DIR = DATA_DIR / "pythia8" / "xmldoc"
