"""Tests for priwo.bits."""

import numpy as np
import pytest

from priwo.bits import pack, unpack


@pytest.mark.parametrize(
    ("nbits", "bitorder", "samples"),
    [
        (1, "big", [1, 0, 1, 1, 0, 0, 1, 0]),
        (1, "little", [0, 1, 0, 0, 1, 1, 0, 1]),
        (2, "big", [2, 3, 0, 2]),
        (2, "little", [2, 0, 3, 2]),
        (4, "big", [11, 2]),
        (4, "little", [2, 11]),
    ],
)
@pytest.mark.parametrize("parallel", [False, True])
def test_known_byte(nbits, bitorder, samples, parallel):
    byte = np.array([0b10110010], np.uint8)
    out = unpack(byte, nbits, bitorder, parallel)
    assert out.tolist() == samples
    assert pack(out, nbits, bitorder, parallel).tolist() == byte.tolist()


def test_value_too_large_rejected():
    with pytest.raises(ValueError, match="DOES NOT FIT"):
        pack(np.array([4, 0, 0, 0], np.uint8), 2)
