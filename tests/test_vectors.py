"""Tests for the vectors, tensors and spinors, and for their array overloads."""

from __future__ import annotations

import numpy as np
import pytest

from pyevtgen import (
    EvtDiracSpinor,
    EvtLeptonVCurrent,
    EvtRaritaSchwinger,
    EvtTensor3C,
    EvtTensor4C,
    EvtVector3C,
    EvtVector3R,
    EvtVector4C,
    EvtVector4R,
    boostTo,
    cont,
    cross,
    directProd,
    dual,
    rotateEuler,
)


@pytest.fixture
def momenta() -> np.ndarray:
    rng = np.random.default_rng(0)
    p = rng.normal(size=(5, 3, 4))
    p[..., 0] = np.linalg.norm(p[..., 1:], axis=-1) + rng.uniform(0.1, 1, size=(5, 3))
    return p


def to_vector(p: np.ndarray) -> EvtVector4R:
    return EvtVector4R(*p)


def test_real_vectors():
    v = EvtVector3R(1.0, 2.0, 3.0)
    assert list(v + v) == [2.0, 4.0, 6.0]
    assert v * v == pytest.approx(14.0)
    assert list(cross(v, EvtVector3R(0.0, 0.0, 1.0))) == [2.0, -1.0, 0.0]
    p = EvtVector4R(5.0, 1.0, 2.0, 3.0)
    p += p
    assert list(p) == [10.0, 2.0, 4.0, 6.0]
    assert list(p.cross(EvtVector4R(0.0, 0.0, 0.0, 1.0))) == [0.0, 4.0, -2.0, 0.0]


def test_complex_vectors():
    e = EvtVector4C(1 + 2j, 0, 1j, 0)
    assert e.get(0) == 1 + 2j
    assert e.conj().get(2) == -1j
    assert e * e == (1 + 2j) ** 2 - (1j) ** 2
    assert EvtVector4C(EvtVector4R(2.0, 0.0, 0.0, 1.0)) * EvtVector4R(
        2.0, 0.0, 0.0, 1.0
    ) == pytest.approx(3.0)
    assert list(EvtVector3C(1j, 0, 0).conj()) == [-1j, 0, 0]


def test_tensors():
    p = EvtVector4R(2.0, 0.0, 0.0, 1.0)
    t = directProd(p, p)
    assert t.get(0, 3) == pytest.approx(2.0)
    assert cont(EvtTensor4C.g(), EvtTensor4C.g()) == pytest.approx(4.0)
    assert dual(EvtTensor4C.g()).trace() == pytest.approx(0.0)
    assert EvtTensor3C.id().trace() == pytest.approx(3.0)


def test_spinors():
    u = EvtDiracSpinor(1, 0, 0, 0)
    assert u * u == pytest.approx(1.0)
    assert EvtLeptonVCurrent(u, u).get(0) == pytest.approx(1.0)
    rs = EvtRaritaSchwinger()
    rs.setSpinor(0, u)
    assert rs.getSpinor(0).get_spinor(0) == pytest.approx(1.0)


@pytest.mark.parametrize("method", ["mass", "mass2", "d3mag"])
def test_unary_array_methods(momenta: np.ndarray, method: str):
    result = getattr(EvtVector4R, method)(momenta)
    assert result.shape == momenta.shape[:-1]
    expected = [getattr(to_vector(p), method)() for p in momenta.reshape(-1, 4)]
    np.testing.assert_allclose(result.ravel(), expected)


@pytest.mark.parametrize("method", ["cont", "dot", "mag2r3", "magr3", "cross"])
def test_binary_array_methods_broadcast(momenta: np.ndarray, method: str):
    other = momenta[0, 0]
    result = getattr(EvtVector4R, method)(momenta, other)
    expected = [
        getattr(to_vector(p), method)(to_vector(other)) for p in momenta.reshape(-1, 4)
    ]
    expected = np.array([
        list(e) if isinstance(e, EvtVector4R) else e for e in expected
    ])
    np.testing.assert_allclose(result.reshape(expected.shape), expected)


def test_boost_and_rotate_arrays(momenta: np.ndarray):
    frame = momenta[:, :1]
    boosted = boostTo(momenta, frame)
    assert boosted.shape == momenta.shape
    expected = boostTo(to_vector(momenta[2, 1]), to_vector(frame[2, 0]))
    np.testing.assert_allclose(boosted[2, 1], list(expected))
    np.testing.assert_allclose(boostTo(boosted, frame, inverse=True), momenta)

    angles = np.linspace(0, 1, 3)
    rotated = rotateEuler(momenta, angles, 0.2, 0.3)
    expected = rotateEuler(to_vector(momenta[4, 2]), angles[2], 0.2, 0.3)
    np.testing.assert_allclose(rotated[4, 2], list(expected))
    np.testing.assert_allclose(EvtVector4R.mass(rotated), EvtVector4R.mass(momenta))


def test_array_shape_errors():
    with pytest.raises(ValueError, match="last dimension of 4"):
        EvtVector4R.mass(np.zeros((3, 3)))
    with pytest.raises(ValueError, match="broadcast"):
        EvtVector4R.cont(np.zeros((3, 4)), np.zeros((2, 4)))
