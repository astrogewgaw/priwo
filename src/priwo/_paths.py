"""Path checks shared by the wrappers around the C++ backend."""

import os

import numpy as np

Path = str | os.PathLike[str]


def checkpath(fn: object) -> str | os.PathLike[str]:
    """Checks that `fn` is a path, not a file object.

    Args:
        fn: The value passed by the user as a file name.

    Returns:
        `fn` unchanged.

    Raises:
        TypeError: If `fn` is not a `str` or an `os.PathLike`.
    """
    if isinstance(fn, (str, os.PathLike)):
        return fn
    msg = f"EXPECTED PATH, GOT {type(fn).__name__}. ABORT."
    raise TypeError(msg)


def native(data: np.ndarray) -> np.ndarray:
    """Returns `data` in native byte order, copying only if needed.

    Args:
        data: Any numpy array.

    Returns:
        A native-order array with the same values.
    """
    if data.dtype.isnative:
        return data
    return data.astype(data.dtype.newbyteorder("="))


__all__ = ["Path", "checkpath", "native"]
