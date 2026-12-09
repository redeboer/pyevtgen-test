# cspell:ignore enddecay jpsi mumu
"""Generate decays with EvtGen in the same way as in C++."""

from __future__ import annotations

import subprocess
import sys
from textwrap import dedent
from typing import TYPE_CHECKING

import numpy as np
import pytest

from pyevtgen import EvtParticleFactory, EvtPDL, EvtRandom, EvtVector4R

if TYPE_CHECKING:
    from collections.abc import Iterator
    from pathlib import Path

    from pyevtgen import EvtGen, EvtMTRandomEngine, EvtParticle

requires_processes = pytest.mark.skipif(
    sys.platform == "emscripten", reason="Pyodide cannot start processes"
)

STABLE_PARTICLES = {
    "K+", "K-", "K_L0", "anti-n0", "anti-nu_e", "anti-nu_mu", "anti-nu_tau",
    "anti-p-", "e+", "e-", "gamma", "mu+", "mu-", "n0", "nu_e", "nu_mu",
    "nu_tau", "p+", "pi+", "pi-",
}  # fmt: skip


def final_state(particle: EvtParticle) -> Iterator[EvtParticle]:
    if particle.getNDaug() == 0:
        yield particle
    for i in range(particle.getNDaug()):
        yield from final_state(particle.getDaug(i))


def decay(evtgen: EvtGen, name: str, p4: EvtVector4R | None = None) -> EvtParticle:
    evt_id = EvtPDL.getId(name)
    if p4 is None:
        p4 = EvtVector4R(EvtPDL.getMeanMass(evt_id), 0.0, 0.0, 0.0)
    parent = EvtParticleFactory.particleFactory(evt_id, p4)
    parent.setDiagonalSpinDensity()
    evtgen.generateDecay(parent)
    return parent


@pytest.mark.parametrize("parent", ["B0", "B+", "J/psi", "Upsilon(4S)", "Lambda_b0"])
def test_decays_to_stable_particles(evtgen: EvtGen, parent: str):
    for _ in range(200):
        root = decay(evtgen, parent)
        assert root.getName() == parent
        assert root.getNDaug() > 0
        assert root.getChannel() >= 0
        assert {p.getName() for p in final_state(root)} <= STABLE_PARTICLES


def test_four_momentum_conservation(evtgen: EvtGen):
    p4 = EvtVector4R(10.0, 1.0, 2.0, 8.0)
    for _ in range(100):
        root = decay(evtgen, "D0", p4)
        np.testing.assert_allclose(list(root.getP4Lab()), list(p4))
        total = np.sum([list(p.getP4Lab()) for p in final_state(root)], axis=0)
        np.testing.assert_allclose(total, list(p4), atol=1e-9)


def test_reproducible_with_seed(evtgen: EvtGen, random_engine: EvtMTRandomEngine):
    def final_state_names(seed: int) -> list[list[str]]:
        random_engine.setSeed(seed)
        assert random_engine.lastSeed() == seed
        names = []
        for _ in range(20):
            root = decay(evtgen, "B0")
            names.append([p.getName() for p in final_state(root)])
        return names

    assert final_state_names(7) == final_state_names(7)
    assert final_state_names(7) != final_state_names(8)


def test_seed_through_evt_random(random_engine: EvtMTRandomEngine):
    EvtRandom.setSeed(11)
    assert EvtRandom.lastSeed() == random_engine.lastSeed() == 11
    first = [EvtRandom.Flat() for _ in range(3)]
    EvtRandom.setSeed(11)
    assert [EvtRandom.Flat() for _ in range(3)] == first


def run_in_subprocess(code: str) -> str:
    result = subprocess.run(  # ruff: ignore[subprocess-without-shell-equals-true]
        [sys.executable, "-c", dedent(code)],
        capture_output=True,
        check=True,
        text=True,
    )
    return result.stdout.splitlines()[-1]


SETUP_EVTGEN = """
    from pyevtgen import *
    engine = EvtMTRandomEngine(1)
    gen_list = EvtExternalGenList(False, str(PYTHIA8_XML_DIR), "gamma", True)
    fsr = gen_list.getVinciaQEDModel() if {fsr} else None
    evtgen = EvtGen(
        [str(DECAY_FILE)], str(PARTICLE_TABLE), engine, fsr,
        gen_list.getListOfModels(), 1,
    )
    evtgen.readUDecay({decay_file!r})
    jpsi = EvtPDL.getId("J/psi")
    p4 = EvtVector4R(EvtPDL.getMeanMass(jpsi), 0, 0, 0)
"""


@pytest.fixture
def jpsi_to_mumu(tmp_path: Path) -> Path:
    path = tmp_path / "jpsi.dec"
    path.write_text(
        dedent("""
        Decay J/psi
        1.0 mu+ mu- FSR VLL;
        Enddecay
        End
        """)
    )
    return path


@requires_processes
@pytest.mark.parametrize("fsr", [False, True])
def test_user_decay_file_and_fsr(jpsi_to_mumu: Path, fsr: bool):
    setup = dedent(SETUP_EVTGEN).format(fsr=fsr, decay_file=str(jpsi_to_mumu))
    output = run_in_subprocess(
        setup
        + dedent("""
        n_photons = 0
        for _ in range(1000):
            parent = EvtParticleFactory.particleFactory(jpsi, p4)
            parent.setDiagonalSpinDensity()
            evtgen.generateDecay(parent)
            names = [parent.getDaug(i).getName() for i in range(parent.getNDaug())]
            assert names[:2] == ["mu+", "mu-"]
            n_photons += names.count("gamma")
        print(n_photons)
        """)
    )
    if fsr:
        assert int(output) > 100
    else:
        assert int(output) == 0
