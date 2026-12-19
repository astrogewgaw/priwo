"""Reads and writes TEMPO polynomial ephemerides (`*.polycos`) files.

The format is described in TEMPO's `tz-polyco.txt`. Each block has two
header lines (pulsar, date, UTC, TMID, DM, doppler shift and log10 rms; then
reference phase, F0, site, data span, number of coefficients, observing
frequency and binary phase) followed by the coefficients, three per line.
"""

import numpy as np

from priwo import _core
from priwo._paths import Path, checkpath


def readpolycos(fn: Path) -> list[tuple[dict, np.ndarray]]:
    """Reads a TEMPO polycos file.

    Args:
        fn: Path to the file.

    Returns:
        One (metadata, coefficients) pair per block. TMID comes as an
        integer day `tmidi`, a fractional day `tmidf` and the derived float
        `tmid`. `doppler` is a fraction (the file stores units of 1e-4).
        `doppler`, `log10rms` and `binphz` are None when absent. `obs` is an
        int for numeric site codes and a str otherwise.

    Raises:
        TypeError: If `fn` is not a path.
        ValueError: If the file is invalid or truncated.
        OSError: If the file cannot be read.
    """
    return _core.readpolycos(checkpath(fn))


def writepolycos(polycos: list[tuple[dict, np.ndarray]], fn: Path) -> None:
    """Writes a TEMPO polycos file, in TEMPO's column layout.

    TMID is written from `tmidi` and `tmidf` when present. The file is
    written atomically: on any error, nothing is left at `fn`.

    Args:
        polycos: (metadata, coefficients) pairs, as returned by
            `readpolycos`.
        fn: Path of the file to write.

    Raises:
        TypeError: If `fn` is not a path, or a value has the wrong type.
        ValueError: If a key is missing, or `ncoeff` does not match the
            number of coefficients.
        OSError: If the file cannot be written.
    """
    blocks = [
        (meta, np.ascontiguousarray(coeffs, dtype=np.float64).ravel())
        for meta, coeffs in polycos
    ]
    _core.writepolycos(blocks, checkpath(fn))


__all__ = ["readpolycos", "writepolycos"]
