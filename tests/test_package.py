# cspell:ignore libstdc
from __future__ import annotations

import re
import subprocess
import sys
from textwrap import dedent

import pytest

import pyevtgen


@pytest.mark.skipif(
    sys.platform == "emscripten", reason="Pyodide cannot start processes"
)
def test_import_after_numpy():
    # NumPy loads the system libstdc++, which may be older than the build compiler's
    result = subprocess.run(  # ruff: ignore[subprocess-without-shell-equals-true]
        [
            sys.executable,
            "-c",
            dedent("""
                import numpy
                import pyevtgen
                print(pyevtgen.EVTGEN_VERSION)
            """),
        ],
        capture_output=True,
        check=True,
        text=True,
    )
    assert pyevtgen.EVTGEN_VERSION in result.stdout


def test_bundled_data_files():
    assert pyevtgen.DECAY_FILE.is_file()
    assert pyevtgen.PARTICLE_TABLE.is_file()
    assert (pyevtgen.PYTHIA8_XML_DIR / "Welcome.xml").is_file()


def test_versions():
    assert re.fullmatch(r"R\d\d-\d\d-\d\d", pyevtgen.EVTGEN_VERSION)
    assert pyevtgen.HEPMC3_VERSION.startswith("3.")
    assert re.fullmatch(r"8\d{3}", pyevtgen.PYTHIA8_VERSION)
