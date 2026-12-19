"""Reads and writes the formats defined by SIGPROC."""

from priwo.sigproc.fil import readfil, writefil
from priwo.sigproc.hdr import readhdr, writehdr
from priwo.sigproc.tim import readtim, writetim

__all__ = [
    "readfil",
    "readhdr",
    "readtim",
    "writefil",
    "writehdr",
    "writetim",
]
