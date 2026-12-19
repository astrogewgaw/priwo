"""Reads and writes times of arrival (TOAs).

Four formats are supported, as described in TEMPO's `toa.txt`: TEMPO2
("FORMAT 1", whitespace-separated fields and `-flag value` pairs), and the
fixed-column Princeton, Parkes and ITOA formats. Comment lines, command
lines (MODE, FORMAT, INCLUDE, JUMP, ...) and blank lines are skipped, so
they are not written back.
"""

from typing import Literal

from priwo import _core
from priwo._paths import Path, checkpath

Format = Literal["tempo2", "princeton", "parkes", "itoa"]


def readtoas(fn: Path, fmt: Format | None = None) -> list[dict]:
    """Reads TOAs.

    Args:
        fn: Path to the file.
        fmt: The format of every TOA line. If None, each line's format is
            recognised from its layout, as PINT does, and a "FORMAT 1" line
            switches to TEMPO2 format.

    Returns:
        One dict per TOA, with `toamjdi` (int) and `toamjdf` (float) for the
        TOA, `toaerr` (us), `freq` (MHz), `dm`, `obs`, `name`, `flags` (the
        TEMPO2 flags, in file order, without the leading "-") and `format`.

    Raises:
        TypeError: If `fn` is not a path.
        ValueError: If a line is not a valid TOA, or `fmt` is unknown.
        OSError: If the file cannot be read.
    """
    return _core.readtoas(checkpath(fn), fmt)


def writetoas(toas: list[dict], fn: Path, fmt: Format | None = None) -> None:
    """Writes TOAs.

    TEMPO2 files start with a "FORMAT 1" line; TEMPO2 cannot be mixed with
    the other formats. The file is written atomically: on any error, nothing
    is left at `fn`.

    Args:
        toas: TOAs, as returned by `readtoas`.
        fn: Path of the file to write.
        fmt: The format to write every TOA in. If None, each TOA's `format`
            key is used (TEMPO2 if absent).

    Raises:
        TypeError: If `fn` is not a path, or a value has the wrong type.
        ValueError: If a key is missing, a value does not fit the format, or
            `fmt` is unknown.
        OSError: If the file cannot be written.
    """
    _core.writetoas(toas, checkpath(fn), fmt)


__all__ = ["readtoas", "writetoas"]
