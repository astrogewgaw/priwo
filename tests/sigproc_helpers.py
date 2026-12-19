"""Helpers shared by the SIGPROC tests."""

import numpy as np


def swapped(data: np.ndarray) -> np.ndarray:
    """Returns `data` stored in the opposite byte order, same values."""
    return data.astype(data.dtype.newbyteorder("S"))
