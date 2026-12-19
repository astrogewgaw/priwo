"""Reads and writes PRESTO time series (`*.dat`) files.

The metadata is read from, and written to, the `.inf` file with the same
stem.
"""

import numpy as np

from priwo import _core
from priwo._paths import Path, checkpath


def readdat(fn: Path) -> tuple[dict, np.ndarray]:
    """Reads a PRESTO time series file and its `.inf` file.

    Args:
        fn: Path to the `.dat` file.

    Returns:
        The `.inf` metadata (see `readinf`) and the float32 data.

    Raises:
        TypeError: If `fn` is not a path.
        ValueError: If the data is truncated, its length does not match
            `nsamples` from the `.inf` file, or the `.inf` file is invalid.
        OSError: If a file cannot be read.
    """
    return _core.readdat(checkpath(fn))


def writedat(meta: dict, data: np.ndarray, fn: Path) -> None:
    """Writes a PRESTO time series file and its `.inf` file.

    The data is cast to little-endian float32. Both files are validated before
    either is written, and each is written atomically.

    Args:
        meta: The `.inf` metadata, as returned by `readdat`.
        data: A 1-D array with `nsamples` values.
        fn: Path of the `.dat` file to write.

    Raises:
        TypeError: If `fn` is not a path, or a value has the wrong type.
        ValueError: If `data` is not 1-D or has the wrong length, or
            `meta` is not valid `.inf` metadata.
        OSError: If a file cannot be written.
    """
    values = np.ascontiguousarray(data, dtype=np.float32)
    _core.writedat(meta, values, checkpath(fn))


__all__ = ["readdat", "writedat"]
