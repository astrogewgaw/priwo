"""Reads and writes SIGPROC time series (`*.tim`) files."""

import numpy as np

from priwo import _core
from priwo._paths import Path, checkpath, native


def readtim(fn: Path) -> tuple[dict, np.ndarray]:
    """Reads a SIGPROC time series file.

    Args:
        fn: Path to the file.

    Returns:
        The header (see `readhdr`) and the 1-D data, in native byte order.

    Raises:
        TypeError: If `fn` is not a path.
        ValueError: If the header is invalid or the data is truncated.
        OSError: If the file cannot be read.
    """
    return _core.readtim(checkpath(fn))


def writetim(meta: dict, data: np.ndarray, fn: Path) -> None:
    """Writes a SIGPROC time series file.

    The file is written atomically: on any error, nothing is left at `fn`.

    Args:
        meta: Header fields, as returned by `readtim`.
        data: 1-D array with the dtype that `nbits` and `signed` imply.
        fn: Path of the file to write.

    Raises:
        TypeError: If `fn` is not a path, or `data` has the wrong dtype.
        ValueError: If `data` is empty or not 1-D, `meta["nchans"]` is not 1,
            or a value does not fit in `nbits`.
        OSError: If the file cannot be written.
    """
    _core.writetim(meta, native(data), checkpath(fn))


__all__ = ["readtim", "writetim"]
