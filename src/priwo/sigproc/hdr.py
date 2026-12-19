"""Reads and writes SIGPROC headers.

The parsing is done by the C++ backend (`cpp/priwo/sigproc/header.cpp`).
"""

from priwo import _core
from priwo._paths import Path, checkpath

telids: dict[str, int] = {
    "Fake": 0,
    "Arecibo": 1,
    "ARECIBO 305m": 1,
    "Ooty": 2,
    "Nancay": 3,
    "Parkes": 4,
    "Jodrell": 5,
    "GBT": 6,
    "GMRT": 7,
    "Effelsberg": 8,
    "ATA": 9,
    "SRT": 10,
    "LOFAR": 11,
    "VLA": 12,
    "CHIME": 20,
    "FAST": 21,
    "MWA": 30,
    "NC": 40,
    "NGNC": 41,
    "MeerKAT": 64,
    "KAT-7": 65,
}
id2tel: dict[int, str] = {v: k for k, v in telids.items()}

macids: dict[str, int] = {
    "FAKE": 0,
    "PSPM": 1,
    "WAPP": 2,
    "AOFTM": 3,
    "BCPM1": 4,
    "BPP": 4,
    "OOTY": 5,
    "SCAMP": 6,
    "GMRTFB": 7,
    "PULSAR2000": 8,
    "PARSPEC": 9,
    "BPSR": 10,
    "COBALT": 11,
    "GMRTNEW": 14,
    "BG/P": 11,
    "PDEV": 12,
    "CHIME+PSR": 20,
    "MWA-VCS": 30,
    "MWAX-VCS": 31,
    "MWAX-RTB": 32,
    "ADU": 40,
    "iTPM": 41,
    "KAT": 64,
    "KAT-DC2": 65,
}
id2mac: dict[int, str] = {v: k for k, v in macids.items()}


def readhdr(fn: Path) -> dict:
    """Reads a SIGPROC header.

    Args:
        fn: Path to a SIGPROC file (`.fil`, `.tim`, ...).

    Returns:
        The header fields in file order, followed by the derived keys
        `endian`, `size` (header length in bytes) and, when the position is
        present, `decdms`/`decrad`/`decdeg` and `rahms`/`rarad`/`radeg`.

    Raises:
        TypeError: If `fn` is not a path.
        ValueError: If the header is invalid, truncated or has an unknown
            key.
        OSError: If the file cannot be read.
    """
    return _core.readhdr(checkpath(fn))


def writehdr(meta: dict, fn: Path) -> None:
    """Writes a file holding only a SIGPROC header.

    Fields are written in the order of `meta`; derived keys are skipped. The
    file is written atomically: on any error, nothing is left at `fn`.

    Args:
        meta: Header fields, as returned by `readhdr`.
        fn: Path of the file to write.

    Raises:
        TypeError: If `fn` is not a path, or a value has the wrong type.
        ValueError: If `meta` has an unknown key or an invalid `endian`.
        OSError: If the file cannot be written.
    """
    _core.writehdr(meta, checkpath(fn))


__all__ = ["readhdr", "writehdr"]
