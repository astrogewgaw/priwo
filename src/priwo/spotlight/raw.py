"""Reads SPOTLIGHT raw data. A stub."""

from pathlib import Path

import numpy as np


def readspotlight(fn: str | Path) -> tuple[dict, np.ndarray]:
    """Reads SPOTLIGHT raw data. Not implemented.

    Raises:
        NotImplementedError: Always.
    """
    raise NotImplementedError


def writespotlight(meta: dict, data: np.ndarray, fn: str | Path) -> None:
    """Writes SPOTLIGHT raw data. Not implemented.

    Raises:
        NotImplementedError: Always.
    """
    raise NotImplementedError
