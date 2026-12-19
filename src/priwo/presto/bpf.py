"""Reads and writes PRESTO best-profile (`*.bestprof`) files."""

import numpy as np

from priwo import _core
from priwo._paths import Path, checkpath


def readbpf(fn: Path) -> tuple[dict, np.ndarray]:
    """Reads a PRESTO best-profile file, as written by prepfold.

    Values that PRESTO writes as "N/A" come back as None. A measured value
    such as `ptopo` comes with its uncertainty in `ptopo_err`. Epochs are
    returned as a float (`tepoch`) and, to keep every digit, as an integer
    day and a fractional day (`tepochi`, `tepochf`).

    Args:
        fn: Path to the file.

    Returns:
        The header and the profile, a float64 array with one value per bin.

    Raises:
        TypeError: If `fn` is not a path.
        ValueError: If the file is invalid, or has an unknown key.
        OSError: If the file cannot be read.
    """
    return _core.readbpf(checkpath(fn))


def writebpf(meta: dict, data: np.ndarray, fn: Path) -> None:
    """Writes a PRESTO best-profile file, with PRESTO's exact formatting.

    Values that are None or missing are written as "N/A"; `dm` is written
    only when present. The file is written atomically: on any error, nothing
    is left at `fn`.

    Args:
        meta: The header, as returned by `readbpf`.
        data: The profile, one value per bin; `meta["nbins"]` values.
        fn: Path of the file to write.

    Raises:
        TypeError: If `fn` is not a path, or a value has the wrong type.
        ValueError: If a required key is missing, or `data` does not have
            `meta["nbins"]` values.
        OSError: If the file cannot be written.
    """
    profile = np.ascontiguousarray(data, dtype=np.float64).ravel()
    _core.writebpf(meta, profile, checkpath(fn))


__all__ = ["readbpf", "writebpf"]
