"""Reads and writes PRESTO folded data (`*.pfd`) files."""

import numpy as np

from priwo import _core
from priwo._paths import Path, checkpath


def readpfd(fn: Path) -> dict:
    """Reads a PRESTO folded data file, as written by prepfold.

    Args:
        fn: Path to the file.

    Returns:
        The header fields, the derived `nprofs`, the `topo`, `bary`, `fold`
        and `orbital` blocks (the `fold` block also holds the periods derived
        from `f`, `fd` and `fdd`), the native-order float64 arrays `dms`,
        `periods`, `pdots`, `profs` (npart, nsub, nbins) and `stats`
        (npart, nsub, 7), and the sniffed `endian`.

    Raises:
        TypeError: If `fn` is not a path.
        ValueError: If the file is invalid or truncated.
        OSError: If the file cannot be read.
    """
    return _core.readpfd(checkpath(fn))


def writepfd(pfd: dict, fn: Path) -> None:
    """Writes a PRESTO folded data file.

    Every length is checked before anything is written, and the file is
    written atomically: on any error, nothing is left at `fn`.

    Args:
        pfd: The data, as returned by `readpfd`.
        fn: Path of the file to write.

    Raises:
        TypeError: If `fn` is not a path, or a value has the wrong type.
        ValueError: If a key is missing, RA or DEC is longer than 16 bytes,
            or an array's size does not match the counts.
        OSError: If the file cannot be written.
    """

    def array(key: str) -> np.ndarray:
        try:
            values = pfd[key]
        except KeyError:
            raise ValueError(f'MISSING KEY "{key}". ABORT.') from None
        return np.ascontiguousarray(values, dtype=np.float64).ravel()

    _core.writepfd(
        pfd,
        array("dms"),
        array("periods"),
        array("pdots"),
        array("profs"),
        array("stats"),
        checkpath(fn),
    )


__all__ = ["readpfd", "writepfd"]
