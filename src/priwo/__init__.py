"""I/O for common pulsar data formats.

Every format is implemented in C++ (see the sources next to this file) and
bound to Python with nanobind in the `priwo._priwo` extension module. This
file only re-exports it, so that `import priwo.timing` and similar work.
"""

import sys
from importlib import metadata

from priwo import _priwo
from priwo._priwo import bits, gmrt, guppi, presto, sigproc, spotlight, timing
from priwo._priwo.presto import (
    readbpf,
    readdat,
    readfft,
    readinf,
    readpfd,
    writebpf,
    writedat,
    writefft,
    writeinf,
    writepfd,
)
from priwo._priwo.sigproc import (
    readfil,
    readhdr,
    readtim,
    writefil,
    writehdr,
    writetim,
)

for _name in (
    "bits",
    "gmrt",
    "guppi",
    "presto",
    "sigproc",
    "spotlight",
    "timing",
):
    sys.modules[f"{__name__}.{_name}"] = getattr(_priwo, _name)
del _name

try:
    __version__ = metadata.version("priwo")
except metadata.PackageNotFoundError:  # pragma: no cover
    __version__ = "unknown"

__all__ = [
    "bits",
    "gmrt",
    "guppi",
    "presto",
    "readbpf",
    "readdat",
    "readfft",
    "readfil",
    "readhdr",
    "readinf",
    "readpfd",
    "readtim",
    "sigproc",
    "spotlight",
    "timing",
    "writebpf",
    "writedat",
    "writefft",
    "writefil",
    "writehdr",
    "writeinf",
    "writepfd",
    "writetim",
]
