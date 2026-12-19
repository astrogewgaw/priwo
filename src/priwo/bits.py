"""Pack and unpack 1-, 2- and 4-bit samples.

With `bitorder="little"` the first sample sits in the least significant bits
of each byte (SIGPROC, PRESTO); with `bitorder="big"` it sits in the most
significant bits (numpy.unpackbits).
"""

import numpy as np

from priwo import _core


def unpack(
    x: np.ndarray,
    nbits: int,
    bitorder: str = "big",
    parallel: bool = False,
) -> np.ndarray:
    """Unpacks bytes into one uint8 per sample.

    Args:
        x: A C-contiguous uint8 array of packed bytes.
        nbits: Bits per sample: 1, 2 or 4.
        bitorder: "little" or "big".
        parallel: Use OpenMP threads, if priwo was built with OpenMP.

    Returns:
        A 1-D uint8 array with `x.size * 8 // nbits` samples.

    Raises:
        ValueError: If `nbits` or `bitorder` is invalid.
    """
    return _core.unpack(x, nbits, bitorder, parallel)


def pack(
    x: np.ndarray,
    nbits: int,
    bitorder: str = "big",
    parallel: bool = False,
) -> np.ndarray:
    """Packs uint8 samples into 1-, 2- or 4-bit samples.

    Args:
        x: A C-contiguous uint8 array, one sample per element.
        nbits: Bits per sample: 1, 2 or 4.
        bitorder: "little" or "big".
        parallel: Use OpenMP threads, if priwo was built with OpenMP.

    Returns:
        A 1-D uint8 array with `x.size * nbits // 8` bytes.

    Raises:
        ValueError: If `nbits` or `bitorder` is invalid, if the samples do not
            fill whole bytes, or if a value does not fit in `nbits` bits.
    """
    return _core.pack(x, nbits, bitorder, parallel)


__all__ = ["pack", "unpack"]
