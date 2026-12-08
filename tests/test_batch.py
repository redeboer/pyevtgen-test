"""Tests for the generation of many decays at once."""

from __future__ import annotations

from typing import TYPE_CHECKING

import numpy as np
import pytest

from pyevtgen import EvtPDL, EvtVector4R, generate_decays

if TYPE_CHECKING:
    from pyevtgen import EvtGen


def test_tree_structure(evtgen: EvtGen):
    decays = generate_decays(evtgen, "B0", n=50)
    roots = decays.event_offsets[:-1]
    assert decays.n_events == 50
    assert (decays.pdg[roots] == 511).all()
    assert (decays.parent[roots] == -1).all()
    assert decays.event_offsets[-1] == len(decays.pdg)
    np.testing.assert_array_equal(np.unique(decays.event), np.arange(50))
    for row in np.flatnonzero(~decays.is_final):
        first = decays.first_daughter[row]
        daughters = np.arange(first, first + decays.n_daughters[row])
        assert (decays.parent[daughters] == row).all()
        assert (decays.event[daughters] == decays.event[row]).all()


def test_momentum_conservation(evtgen: EvtGen):
    p4 = EvtVector4R(np.hypot(EvtPDL.getMeanMass(EvtPDL.getId("D*+")), 5.0), 0, 0, 5.0)
    decays = generate_decays(evtgen, EvtPDL.getId("D*+"), n=100, p4=p4)
    np.testing.assert_allclose(decays.p4[decays.event_offsets[:-1]], [list(p4)] * 100)
    final = decays.is_final
    total = np.zeros((decays.n_events, 4))
    np.add.at(total, decays.event[final], decays.p4[final])
    np.testing.assert_allclose(total, [list(p4)] * 100, atol=1e-9)


def test_unknown_particle(evtgen: EvtGen):
    with pytest.raises(ValueError, match="Unknown particle"):
        generate_decays(evtgen, "not a particle", n=1)


def test_to_hepmc(evtgen: EvtGen):
    pyhepmc = pytest.importorskip("pyhepmc")
    momentum = EvtVector4R(
        np.hypot(EvtPDL.getMeanMass(EvtPDL.getId("B0")), 5.0), 0, 0, 5.0
    )
    decays = generate_decays(evtgen, "B0", n=20, p4=momentum)
    for event in range(decays.n_events):
        hepmc_event = decays.to_hepmc(event)
        assert isinstance(hepmc_event, pyhepmc.GenEvent)
        first, last = decays.event_offsets[event : event + 2]
        assert len(hepmc_event.particles) == last - first
        assert [p.pid for p in hepmc_event.particles] == decays.pdg[first:last].tolist()
        for vertex in hepmc_event.vertices:
            total_in = sum(p.momentum.e for p in vertex.particles_in)
            total_out = sum(p.momentum.e for p in vertex.particles_out)
            assert total_out == pytest.approx(total_in)
            (parent,) = vertex.particles_in
            row = first + parent.id - 1
            expected = decays.x4[decays.first_daughter[row]]
            position = vertex.position
            assert [position.t, position.x, position.y, position.z] == pytest.approx(
                expected
            )
