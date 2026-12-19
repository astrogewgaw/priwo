"""Reads and writes SIGPROC filterbank (`*.fil`) files."""

import numpy as np

from priwo import _core
from priwo._paths import Path, checkpath, native


def readfil(fn: Path) -> tuple[dict, np.ndarray]:
    """Reads a SIGPROC filterbank file.

    Args:
        fn: Path to the file.

    Returns:
        The header (see `readhdr`) and the data, in native byte order, with
        shape `(nchans, nsamples)`, or `(nifs, nchans, nsamples)` when
        `nifs > 1`. 1-, 2- and 4-bit data is unpacked to uint8.

    Raises:
        TypeError: If `fn` is not a path.
        ValueError: If the header is invalid or the data is truncated.
        OSError: If the file cannot be read.
    """
    return _core.readfil(checkpath(fn))


def writefil(meta: dict, data: np.ndarray, fn: Path) -> None:
    """Writes a SIGPROC filterbank file.

    The data is converted to `meta["endian"]` and packed for 1-, 2- and 4-bit
    files. The file is written atomically: on any error, nothing is left at
    `fn`.

    Args:
        meta: Header fields, as returned by `readfil`.
        data: Array of shape `(nchans, nsamples)`, or
            `(nifs, nchans, nsamples)` when `nifs > 1`, with the dtype that
            `nbits` and `signed` imply.
        fn: Path of the file to write.

    Raises:
        TypeError: If `fn` is not a path, or `data` has the wrong dtype.
        ValueError: If `data` is empty, has the wrong shape or number of
            channels, or holds values that do not fit in `nbits`.
        OSError: If the file cannot be written.
    """
    _core.writefil(meta, native(data), checkpath(fn))


__all__ = ["readfil", "writefil"]
