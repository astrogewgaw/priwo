# priwo

I/O for common pulsar data formats: a Python package whose parsing is
implemented in C++ and bound with nanobind.

priwo reads and writes:

| Software | Formats |
| -------- | ------- |
| [SIGPROC](https://sigproc.sourceforge.net) | headers, filterbank (`*.fil`), time series (`*.tim`) |
| [PRESTO](https://github.com/scottransom/presto) | infodata (`*.inf`), time series (`*.dat`), FFTs (`*.fft`), folded data (`*.pfd`), best profiles (`*.bestprof`) |
| [TEMPO](https://tempo.sourceforge.net) / [TEMPO2](https://bitbucket.org/psrsoft/tempo2) | par files, polycos (`*.polycos`), TOAs (TEMPO2, Princeton, Parkes and ITOA), residuals (`resid2.tmp`) |
| Telescopes | GMRT raw data and headers, GUPPI raw data, SPOTLIGHT headers (read only) |

Its API is deliberately low-level: one `read*` and one `write*` function per
format, which return and take plain Python data (a `dict` of metadata, plus a
NumPy array where the format holds data). Reading a file and writing it back
gives a byte-identical file wherever the format allows it.

```python
import priwo
from priwo.timing import readtoas

meta, data = priwo.readfil("observation.fil")  # data: (nchans, nsamples)
priwo.writefil(meta, data, "copy.fil")

toas = readtoas("J1713+0747.tim")  # format recognised per line
```

## Installation

```bash
pip install .
```

This builds the C++ extension with CMake, scikit-build-core and nanobind; a
C++20 compiler is needed. OpenMP is used for bit unpacking when it is found.

## Development

```bash
just install   # editable install; C++ changes rebuild on import
just test      # tests (pytest)
just lint      # clang-format, cpplint, clang-tidy, ruff (Google style)
```

The C++ code, headers and bindings all live in `src/priwo/`. The core follows
the Google C++ Style Guide and reports errors with `Status`/`StatusOr` instead
of exceptions; the nanobind layer (`src/priwo/bindings`) turns them into
Python exceptions. See `CLAUDE.md` for the conventions.

## License

See [`LICENSE`](LICENSE).
