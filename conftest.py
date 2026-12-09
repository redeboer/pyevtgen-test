# cspell:ignore autouse
from __future__ import annotations

import pytest

from pyevtgen import (
    DECAY_FILE,
    PARTICLE_TABLE,
    PYTHIA8_XML_DIR,
    EvtExternalGenList,
    EvtGen,
    EvtMTRandomEngine,
)


@pytest.fixture(scope="session")
def random_engine() -> EvtMTRandomEngine:
    return EvtMTRandomEngine(0)


@pytest.fixture(scope="session")
def evtgen(random_engine: EvtMTRandomEngine) -> EvtGen:
    """The single EvtGen instance of the test session, set up with Pythia8."""
    gen_list = EvtExternalGenList(
        convertPythiaCodes=False,
        pythiaXmlDir=str(PYTHIA8_XML_DIR),
        photonType="gamma",
        useEvtGenRandom=True,
    )
    return EvtGen(
        [str(DECAY_FILE)],
        str(PARTICLE_TABLE),
        random_engine,
        None,
        gen_list.getListOfModels(),
        1,
    )


@pytest.fixture(autouse=True)
def _initialize_evtgen_for_doctests(doctest_namespace: dict, evtgen: EvtGen) -> None:
    doctest_namespace["evtgen"] = evtgen
