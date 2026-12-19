"""Reads and writes TEMPO binary residuals (`resid2.tmp`).

Each TOA is a Fortran unformatted record of nine float64 values (TEMPO
`src/fit.f`): barycentric TOA (MJD), postfit residual (phase), postfit
residual (s), orbital phase, barycentric frequency (MHz), weight, TOA
uncertainty (us), prefit residual (phase) and DM correction.
"""

import numpy as np

from priwo import _core
from priwo._paths import Path, checkpath

_ARRAYS = (
    "barytoas",
    "postfitphz",
    "postfittime",
    "orbitphz",
    "baryfreq",
    "weight",
    "uncertainty",
    "prefitphz",
    "ddm",
)


def readresiduals(fn: Path) -> dict:
    """Reads TEMPO binary residuals.

    The byte order and the record-marker size (4 or 8 bytes) are detected.

    Args:
        fn: Path to the file.

    Returns:
        `endian`, `ntoas`, and one float64 array per column: `barytoas`,
        `postfitphz`, `postfittime`, `uncertainty` (in seconds),
        `prefitphz` and the derived `prefittime` (prefit phase times the
        period implied by the postfit residuals). `orbitphz`, `baryfreq`,
        `weight` and `ddm` are present only when not all zero.

    Raises:
        TypeError: If `fn` is not a path.
        ValueError: If the file is not a residuals file, or is truncated.
        OSError: If the file cannot be read.
    """
    return _core.readresiduals(checkpath(fn))


def writeresiduals(res: dict, fn: Path) -> None:
    """Writes TEMPO binary residuals, with 4-byte record markers.

    Missing optional columns (`orbitphz`, `baryfreq`, `weight`, `ddm`) are
    written as zeros; derived keys are ignored. The file is written
    atomically: on any error, nothing is left at `fn`.

    Args:
        res: The residuals, as returned by `readresiduals`.
        fn: Path of the file to write.

    Raises:
        TypeError: If `fn` is not a path, or a value has the wrong type.
        ValueError: If a required column is missing, or the columns have
            different lengths.
        OSError: If the file cannot be written.
    """
    arrays = {
        key: np.ascontiguousarray(res[key], dtype=np.float64).ravel()
        for key in _ARRAYS
        if key in res
    }
    _core.writeresiduals({**res, **arrays}, checkpath(fn))


__all__ = ["readresiduals", "writeresiduals"]
