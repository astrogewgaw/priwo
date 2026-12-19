"""Tests for priwo.bits."""

import numpy as np
import pytest

from priwo.bits import pack, unpack


@pytest.mark.parametrize("nbits", [1, 2, 4])
@pytest.mark.parametrize("bitorder", ["little", "big"])
@pytest.mark.parametrize("parallel", [False, True])
def test_unpack_matches_numpy(nbits, bitorder, parallel):
    rng = np.random.default_rng(42)
    packed = rng.integers(0, 256, 4096, dtype=np.uint8)
    bits = np.unpackbits(packed, bitorder=bitorder).reshape(-1, nbits)
    if bitorder == "little":
        weights = 1 << np.arange(nbits)
    else:
        weights = 1 << np.arange(nbits)[::-1]
    expected = (bits * weights).sum(axis=1).astype(np.uint8)
    result = unpack(packed, nbits, bitorder=bitorder, parallel=parallel)
    np.testing.assert_array_equal(result, expected)


@pytest.mark.parametrize("nbits", [1, 2, 4])
@pytest.mark.parametrize("bitorder", ["little", "big"])
def test_pack_unpack_roundtrip(nbits, bitorder):
    rng = np.random.default_rng(7)
    samples = rng.integers(0, 1 << nbits, 8 * 1000, dtype=np.uint8)
    packed = pack(samples, nbits, bitorder=bitorder)
    assert packed.size == samples.size * nbits // 8
    np.testing.assert_array_equal(unpack(packed, nbits, bitorder), samples)


def test_sigproc_little_order():
    # First sample in the least significant bits.
    np.testing.assert_array_equal(
        unpack(np.array([0b11100100], dtype=np.uint8), 2, "little"),
        [0, 1, 2, 3],
    )


def test_empty():
    assert unpack(np.zeros(0, np.uint8), 2).size == 0
    assert pack(np.zeros(0, np.uint8), 2).size == 0


@pytest.mark.parametrize("nbits", [0, 3, 8])
def test_invalid_nbits(nbits):
    with pytest.raises(ValueError, match="NBITS"):
        unpack(np.zeros(4, np.uint8), nbits)
    with pytest.raises(ValueError, match="NBITS"):
        pack(np.zeros(8, np.uint8), nbits)


def test_invalid_bitorder():
    with pytest.raises(ValueError, match="BITORDER"):
        unpack(np.zeros(4, np.uint8), 2, bitorder="middle")


def test_pack_partial_byte():
    with pytest.raises(ValueError, match="WHOLE BYTES"):
        pack(np.zeros(5, np.uint8), 1)


def test_pack_value_too_large():
    with pytest.raises(ValueError, match="DOES NOT FIT"):
        pack(np.array([0, 1, 2, 7], np.uint8), 2)
