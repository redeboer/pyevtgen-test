# cspell:ignore pytestmark
"""Tests for the command line interface, which runs in a process of its own."""

from __future__ import annotations

import subprocess
import sys
from typing import TYPE_CHECKING

import numpy as np
import pytest

if TYPE_CHECKING:
    from pathlib import Path

pytestmark = pytest.mark.skipif(
    sys.platform == "emscripten", reason="Pyodide cannot start processes"
)


def pyevtgen(*args: str | Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(  # ruff: ignore[subprocess-without-shell-equals-true]
        [sys.executable, "-m", "pyevtgen", *map(str, args)],
        capture_output=True,
        check=False,
        text=True,
    )


def test_final_states():
    result = pyevtgen("generate", "D*+", "-n", "500", "--seed", "1")
    assert result.returncode == 0, result.stderr
    lines = result.stdout.splitlines()
    assert lines[0] == "fraction  final state"
    assert len(lines) == 11
    assert "EvtGen" not in result.stdout


def test_final_state_radiation(tmp_path: Path):
    outputs = {fsr: tmp_path / f"{fsr}.npz" for fsr in [False, True]}
    for fsr, output in outputs.items():
        args = ["generate", "J/psi", "-n", "300", "--seed", "1", "-o", output]
        result = pyevtgen(*args, *(["--fsr"] if fsr else []))
        assert result.returncode == 0, result.stderr
    photons = {fsr: np.sum(np.load(output)["pdg"] == 22) for fsr, output in outputs.items()}
    assert photons[True] > photons[False]


def test_npz(tmp_path: Path):
    output = tmp_path / "decays.npz"
    result = pyevtgen("generate", "D0", "-n", "50", "-o", output, "--seed", "1")
    assert result.returncode == 0, result.stderr
    arrays = np.load(output)
    assert len(arrays["event_offsets"]) == 51
    assert (arrays["pdg"][arrays["event_offsets"][:-1]] == 421).all()


def test_hepmc(tmp_path: Path):
    pyhepmc = pytest.importorskip("pyhepmc")
    decay_file = tmp_path / "user.dec"
    decay_file.write_text("Decay D+\n1.0 K- pi+ pi+ PHSP;\nEnddecay\nEnd\n")
    output = tmp_path / "decays.hepmc3.gz"
    args = [
        "-n",
        "20",
        "-o",
        output,
        "--decay-file",
        decay_file,
        "--momentum",
        "0",
        "0",
        "3",
    ]
    result = pyevtgen("generate", "D+", *args)
    assert result.returncode == 0, result.stderr
    with pyhepmc.open(output) as events:
        names = [
            sorted(p.pid for p in event.particles if p.status == 1) for event in events
        ]
    assert names == [[-321, 211, 211]] * 20


def test_seed_is_reproducible(tmp_path: Path):
    outputs = [tmp_path / f"{i}.npz" for i in range(3)]
    for output, seed in zip(outputs, [7, 7, 8], strict=True):
        pyevtgen("generate", "B0", "-n", "20", "-o", output, "--seed", str(seed))
    p4 = [np.load(output)["p4"] for output in outputs]
    np.testing.assert_array_equal(p4[0], p4[1])
    assert p4[0].shape != p4[2].shape or not np.array_equal(p4[0], p4[2])


def test_phase_space(tmp_path: Path):
    output = tmp_path / "phase-space.npz"
    result = pyevtgen(
        "phase-space", "3.097", "0.135", "0.14", "0.14", "-n", "10", "-o", output
    )
    assert result.returncode == 0, result.stderr
    assert np.load(output)["momenta"].shape == (10, 3, 4)


def test_particle():
    result = pyevtgen("particle", "J/psi")
    assert result.returncode == 0, result.stderr
    assert "PDG ID   443" in result.stdout


@pytest.mark.parametrize(
    ("args", "message"),
    [
        (["generate", "X_unknown"], "Unknown particle"),
        (["generate", "D0", "-o", "decays.txt"], "Unsupported output file"),
        (
            ["phase-space", "1.0", "0.6", "0.6", "-o", "ps.npz"],
            "Parent mass must exceed",
        ),
    ],
)
def test_errors(
    args: list[str], message: str, tmp_path: Path, monkeypatch: pytest.MonkeyPatch
):
    monkeypatch.chdir(tmp_path)
    result = pyevtgen(*args)
    assert result.returncode == 2
    assert message in result.stderr
