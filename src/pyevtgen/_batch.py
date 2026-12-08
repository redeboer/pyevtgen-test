# cspell:ignore intp
"""Generation of many decays at once, which would be too slow in a Python loop."""

from __future__ import annotations

from dataclasses import dataclass
from typing import TYPE_CHECKING

import numpy as np

from pyevtgen import _core

if TYPE_CHECKING:
    import pyhepmc

    from pyevtgen._core import EvtGen, EvtId, EvtSpinDensity, EvtVector4R


@dataclass(frozen=True)
class Decays:
    """Particles of generated decay trees, stored as flat arrays with one row each.

    The rows :code:`event_offsets[i]` up to :code:`event_offsets[i + 1]` hold the
    particles of event :code:`i`. The first row of an event is the decaying parent,
    and the daughters of each particle are consecutive rows, so that the decay tree
    can be followed with :attr:`parent`, :attr:`first_daughter` and
    :attr:`n_daughters`.
    """

    event_offsets: np.ndarray
    """First row of each event, followed by the total number of rows."""
    parent: np.ndarray
    """Row of the parent of each particle, -1 for the decaying parent of an event."""
    first_daughter: np.ndarray
    """Row of the first daughter of each particle, -1 if it has none."""
    n_daughters: np.ndarray
    pdg: np.ndarray
    """PDG code of each particle, as :meth:`.EvtParticle.getPDGId` returns."""
    id: np.ndarray
    """Index of each particle in the particle table, as :meth:`.EvtId.getId`."""
    alias: np.ndarray
    """Alias index of each particle, as :meth:`.EvtId.getAlias`."""
    channel: np.ndarray
    """Decay channel of each particle, -1 if it was not decayed."""
    p4: np.ndarray
    """Four-momentum :math:`(E, p_x, p_y, p_z)` in GeV in the lab frame."""
    x4: np.ndarray
    """Production four-position :math:`(ct, x, y, z)` in mm in the lab frame."""
    lifetime: np.ndarray
    r"""Sampled proper decay time as :math:`c\tau` in mm."""

    @property
    def n_events(self) -> int:
        return len(self.event_offsets) - 1

    @property
    def event(self) -> np.ndarray:
        """Event index of each row."""
        # np.repeat needs counts of the index type, which has 32 bits in WebAssembly
        counts = np.diff(self.event_offsets).astype(np.intp)
        return np.repeat(np.arange(self.n_events), counts)

    @property
    def is_final(self) -> np.ndarray:
        """Whether each particle is stable, that is, has no daughters."""
        return self.n_daughters == 0

    def to_hepmc(self, event: int) -> pyhepmc.GenEvent:
        """Decay tree of an event as a HepMC event of `pyhepmc <https://scikit-hep.org/pyhepmc>`__.

        Stable particles have the status 1 and decayed ones the status 2. The
        decaying parent comes from the root vertex of the event at the origin, and
        each decayed particle ends in a vertex at the production position of its
        daughters. Momenta are in GeV and positions in mm.

        >>> decays = generate_decays(evtgen, "D*+", n=2)
        >>> hepmc_event = decays.to_hepmc(0)
        >>> hepmc_event.particles[0].pid, hepmc_event.particles[0].status
        (413, 2)
        """
        import pyhepmc  # ruff: ignore[import-outside-top-level]

        first, last = self.event_offsets[event], self.event_offsets[event + 1]
        hepmc_event = pyhepmc.GenEvent(pyhepmc.Units.GEV, pyhepmc.Units.MM)
        hepmc_event.event_number = event
        particles = []
        for row in range(first, last):
            energy, px, py, pz = self.p4[row]
            status = 1 if self.n_daughters[row] == 0 else 2
            pid = int(self.pdg[row])
            particles.append(pyhepmc.GenParticle((px, py, pz, energy), pid, status))
        hepmc_event.add_particle(particles[0])
        for row in np.flatnonzero(self.n_daughters[first:last]) + first:
            first_daughter = self.first_daughter[row]
            vertex = pyhepmc.GenVertex(_position(self.x4[first_daughter]))
            vertex.add_particle_in(particles[row - first])
            for daughter in range(
                first_daughter, first_daughter + self.n_daughters[row]
            ):
                vertex.add_particle_out(particles[daughter - first])
            hepmc_event.add_vertex(vertex)
        return hepmc_event


def _position(x4: np.ndarray) -> tuple[float, float, float, float]:
    """HepMC orders four-positions as (x, y, z, ct), EvtGen as (ct, x, y, z)."""
    ct, x, y, z = x4.tolist()
    return x, y, z, ct


def generate_decays(
    evtgen: EvtGen,
    parent: str | EvtId,
    n: int,
    p4: EvtVector4R | None = None,
    rho: EvtSpinDensity | None = None,
) -> Decays:
    """Generate :code:`n` decays with :meth:`.EvtGen.generateDecay` in C++.

    This creates the parent with :meth:`.EvtParticleFactory.particleFactory`, decays
    it, stores its tree in arrays and deletes it, all in a loop in C++. The random
    engine of :class:`.EvtGen` is used, so the result depends on its seed and on the
    decays generated before.

    Args:
        evtgen: The :class:`.EvtGen` instance.
        parent: Name or :class:`.EvtId` of the decaying particle.
        n: Number of decays.
        p4: Four-momentum of the parent in the lab frame. By default, it is at rest
            with its mean mass.
        rho: Spin density matrix of the parent. By default, it is unpolarized.

    >>> decays = generate_decays(evtgen, "D*+", n=100)
    >>> decays.n_events
    100
    >>> decays.pdg[decays.event_offsets[:-1]].tolist() == [413] * 100
    True
    """
    if n < 0:
        msg = f"Number of decays must be non-negative, got {n}"
        raise ValueError(msg)
    if isinstance(parent, str):
        evt_id = _core.EvtPDL.getId(parent)
        if evt_id.getId() < 0:
            msg = f"Unknown particle {parent!r}"
            raise ValueError(msg)
        parent = evt_id
    arrays = _core.generate_decays(evtgen, parent, n, p4, rho)
    return Decays(**arrays)
