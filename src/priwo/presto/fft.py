"""Reads and writes PRESTO FFT (`*.fft`) files.

The metadata is read from, and written to, the `.inf` file with the same
stem.
"""

import numpy as np

from priwo import _core
from priwo._paths import Path, checkpath


def readfft(fn: Path) -> tuple[dict, np.ndarray]:
    """Reads a PRESTO FFT file and its `.inf` file.

    Args:
        fn: Path to the `.fft` file.

    Returns:
        The `.inf` metadata (see `readinf`) and the complex64 data.

    Raises:
        TypeError: If `fn` is not a path.
        ValueError: If the data is truncated, its length does not match
            `nsamples // 2` from the `.inf` file, or the `.inf` file is invalid.
        OSError: If a file cannot be read.
    """
    return _core.readfft(checkpath(fn))


def writefft(meta: dict, data: np.ndarray, fn: Path) -> None:
    """Writes a PRESTO FFT file and its `.inf` file.

    The data is cast to little-endian complex64. Both files are validated before
    either is written, and each is written atomically.

    Args:
        meta: The `.inf` metadata, as returned by `readfft`.
        data: A 1-D array with `nsamples // 2` values.
        fn: Path of the `.fft` file to write.

    Raises:
        TypeError: If `fn` is not a path, or a value has the wrong type.
        ValueError: If `data` is not 1-D or has the wrong length, or
            `meta` is not valid `.inf` metadata.
        OSError: If a file cannot be written.
    """
    values = np.ascontiguousarray(data, dtype=np.complex64)
    _core.writefft(meta, values, checkpath(fn))


__all__ = ["readfft", "writefft"]
