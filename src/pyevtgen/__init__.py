"""Python bindings for the EvtGen particle decay generator.

The classes and methods have the same names as in the EvtGen C++ API, so that
EvtGen's documentation and C++ examples carry over to Python. The package ships a
statically linked build of `EvtGen <https://gitlab.cern.ch/evtgen/evtgen>`_ together
with its default decay table (:data:`DECAY_FILE`), particle table
(:data:`PARTICLE_TABLE`), and the Pythia8 data (:data:`PYTHIA8_XML_DIR`).

>>> d0 = EvtPDL.getId("D0")
>>> EvtPDL.getStdHep(d0), EvtPDL.getMeanMass(d0)
(421, 1.86483)
"""

from pyevtgen._batch import Decays, generate_decays
from pyevtgen._core import (
    EVTGEN_VERSION,
    HEPMC3_VERSION,
    PYTHIA8_VERSION,
    EvtAbsRadCorr,
    EvtDecayBase,
    EvtDecayTable,
    EvtDiracSpinor,
    EvtExternalGenList,
    EvtGen,
    EvtGenKine,
    EvtId,
    EvtLeptonACurrent,
    EvtLeptonPCurrent,
    EvtLeptonSCurrent,
    EvtLeptonTCurrent,
    EvtLeptonVACurrent,
    EvtLeptonVCurrent,
    EvtMTRandomEngine,
    EvtParticle,
    EvtParticleFactory,
    EvtPDL,
    EvtRandom,
    EvtRandomEngine,
    EvtRaritaSchwinger,
    EvtSpinDensity,
    EvtSpinType,
    EvtTensor3C,
    EvtTensor4C,
    EvtVector3C,
    EvtVector3R,
    EvtVector4C,
    EvtVector4R,
    boostTo,
    conj,
    cont,
    cont11,
    cont22,
    cross,
    directProd,
    dirProd,
    dual,
    eps,
    rotateEuler,
)
from pyevtgen._data import DECAY_FILE, PARTICLE_TABLE, PYTHIA8_XML_DIR
from pyevtgen._phase_space import phase_space

__all__ = [
    "DECAY_FILE",
    "EVTGEN_VERSION",
    "HEPMC3_VERSION",
    "PARTICLE_TABLE",
    "PYTHIA8_VERSION",
    "PYTHIA8_XML_DIR",
    "Decays",
    "EvtAbsRadCorr",
    "EvtDecayBase",
    "EvtDecayTable",
    "EvtDiracSpinor",
    "EvtExternalGenList",
    "EvtGen",
    "EvtGenKine",
    "EvtId",
    "EvtLeptonACurrent",
    "EvtLeptonPCurrent",
    "EvtLeptonSCurrent",
    "EvtLeptonTCurrent",
    "EvtLeptonVACurrent",
    "EvtLeptonVCurrent",
    "EvtMTRandomEngine",
    "EvtPDL",
    "EvtParticle",
    "EvtParticleFactory",
    "EvtRandom",
    "EvtRandomEngine",
    "EvtRaritaSchwinger",
    "EvtSpinDensity",
    "EvtSpinType",
    "EvtTensor3C",
    "EvtTensor4C",
    "EvtVector3C",
    "EvtVector3R",
    "EvtVector4C",
    "EvtVector4R",
    "boostTo",
    "conj",
    "cont",
    "cont11",
    "cont22",
    "cross",
    "dirProd",
    "directProd",
    "dual",
    "eps",
    "generate_decays",
    "phase_space",
    "rotateEuler",
]


def _set_public_module() -> None:
    """Make objects report this module, under which they are documented."""
    for name in __all__:
        try:
            globals()[name].__module__ = __name__
        except (AttributeError, TypeError):
            continue  # constants and nanobind functions


_set_public_module()
