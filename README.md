<div style="font-family:JetBrainsMono Nerd Font">
<div align="center">
<img
    alt="priwo: I/O for common pulsar data formats."
    src=https://raw.githubusercontent.com/astrogewgaw/logos/main/priwo/priwo.png
/>
</div>
<br/>

![License][license-badge]
![Version][version-badge]
![Python versions][pyversions-badge]

![Tests][tests-badge]
[![Interrogate][interrogate-badge]][interrogate]

![Stars][stars-badge]
![Downloads][dm-badge]
[![Issues][issues-badge]][issues]

[![Gitmoji][gitmoji-badge]][gitmoji]
[![Ruff][ruff-badge]][ruff]

<div align="justify">

<h2>What is this?</h2>

[**`priwo`**][priwo] is a library that allows you to read in and write out
pulsar data from the following data formats:

- [**`SIGPROC`**][sigproc] headers,
- [**`SIGPROC`**][sigproc] filterbank (`*.fil`) files,
- [**`SIGPROC`**][sigproc] time series (`*.tim`) files,
- [**`PRESTO`**][presto] infodata (`*.inf`) files,
- [**`PRESTO`**][presto] time series (`*.dat`) files,
- [**`PRESTO`**][presto] FFT (`*.fft`) files,
- [**`PRESTO`**][presto] folded data (`*.pfd`) files,
- [**`PRESTO`**][presto] best pulse profile (`*.bestprof`) files,
- [**`TEMPO`**][tempo]/[**`TEMPO2`**][tempo2] pulsar ephemeris (`*.par`) files,
- [**`TEMPO`**][tempo] polynomial ephemerides (`*.polycos`) files,
- [**`TEMPO`**][tempo]/[**`TEMPO2`**][tempo2] times of arrival, in the
  `TEMPO2`, Princeton, Parkes and ITOA formats,
- [**`TEMPO`**][tempo] binary timing residuals (`resid2.tmp`).

It can also read raw data and headers from the [**GMRT**][gmrt], write GMRT ASCII
headers, and read and write beam headers from [**`SPOTLIGHT`**][spotlight].

`priwo`'s API is deliberately _low-level_: each function in `priwo` deals with a
single file format and takes/returns a Python dictionary, along with a NumPy
array for formats that hold data. This allows users to design arbitrary
high-level APIs on top of `priwo`'s functionality. Reading a file and writing it
back gives a byte-identical file, if it was written by the format's own tools.
(Mixed line endings, blank lines between polycos, empty or differently padded
values in `*.inf` files, and unknown lines in GMRT and SPOTLIGHT headers are not
kept.) That includes big-endian data, the
uninitialised padding in `*.pfd` files, the exact digits of every value in text
formats (MJDs are split into a day and a fraction, so they keep sub-nanosecond
precision), comments and commands in `*.par` and `*.tim` files, and Windows line
endings; when you change a value, only that value is reformatted. This is unlike
most other contemporary libraries, such as [**`your`**][your]. `your` (to which
this library has been frequently compared to) provides a high-level API for
reading in pulsar data, while also providing modules to help process and analyze
it, which makes the number of dependencies it uses a bit high. On the other
hand, `priwo` has just a single dependency: [**`numpy`**][numpy]. This makes it
an ideal choice to drop into your projects, without worrying about
[**dependency hell**][dependency_hell].

Every format is parsed in C++, and bound to Python with
[**`nanobind`**][nanobind][^1]. The C++ code follows the
[**Google C++ Style Guide**][google-style], and sits right next to the Python
package, in [`src/priwo`](src/priwo).

```python
import priwo
from priwo.timing import readpar, readtoas

meta, data = priwo.readfil("observation.fil")  # data: (nchans, nsamples)
priwo.writefil(meta, data, "copy.fil")

par = readpar("J0437-4715.par")
toas = readtoas("J0437-4715.tim")  # the format is recognised line by line
```

`priwo` is well-tested (via [**`pytest`**][pytest]) and actively maintained. No
major changes to the API are expected before `v0.1.0`. Support for many more
formats, such as [`PSRFITS`][psrfits], is on the way. If you find a bug, feel
free to open an [issue][issues]. If you would like to suggest support for any
data format(s) I have missed, suggest a feature, or just chat, feel free to jump
into the [discussions][discussions].

<h2>Installing</h2>

Installing `priwo` is as easy as:

```bash
pip install priwo
```

Installing from source builds the C++ extension with [**`CMake`**][cmake],
[**`scikit-build-core`**][scikit-build-core] and `nanobind`, so it needs a
compiler that supports C++20. If [**OpenMP**][openmp] is available, it is used
to unpack 1, 2 and 4-bit data in parallel:

```bash
pip install .
```

<h2>Developing</h2>

The development tasks are run with [**`just`**][just]:

```bash
just install   # Editable install; C++ changes are rebuilt on import.
just test      # Run the tests.
just lint      # Check style: clang-format, cpplint, clang-tidy and ruff.
just fmt       # Format the C++ and Python code in place.
```

<br/>

[^1]:
    [**`nanobind`**][nanobind] is only needed to build `priwo`, not to use it.
    The wheels contain a single compiled module, built against Python's stable
    ABI.

</div>

[numpy]: https://numpy.org
[gitmoji]: https://gitmoji.dev
[cmake]: https://cmake.org
[openmp]: https://www.openmp.org
[pytest]: https://pytest.org
[just]: https://github.com/casey/just
[ruff]: https://github.com/astral-sh/ruff
[tempo]: https://tempo.sourceforge.net
[gmrt]: https://www.gmrt.ncra.tifr.res.in
[sigproc]: http://sigproc.sourceforge.net
[tempo2]: https://bitbucket.org/psrsoft/tempo2
[nanobind]: https://github.com/wjakob/nanobind
[priwo]: https://github.com/astrogewgaw/priwo
[presto]: https://github.com/scottransom/presto
[your]: https://github.com/thepetabyteproject/your
[issues]: https://github.com/astrogewgaw/priwo/issues
[interrogate]: https://github.com/econchick/interrogate
[spotlight]: https://spotlight.ncra.tifr.res.in
[google-style]: https://google.github.io/styleguide/cppguide.html
[discussions]: https://github.com/astrogewgaw/priwo/discussions
[scikit-build-core]: https://github.com/scikit-build/scikit-build-core
[dependency_hell]: https://en.wikipedia.org/wiki/Dependency_hell
[psrfits]: https://www.atnf.csiro.au/research/pulsar/psrfits_definition/Psrfits.html
[dm-badge]: https://img.shields.io/pypi/dm/priwo?style=for-the-badge
[version-badge]: https://img.shields.io/pypi/v/priwo?style=for-the-badge
[stars-badge]: https://img.shields.io/github/stars/astrogewgaw/priwo?style=for-the-badge
[pyversions-badge]: https://img.shields.io/pypi/pyversions/priwo.svg?style=for-the-badge
[issues-badge]: https://img.shields.io/github/issues/astrogewgaw/priwo?style=for-the-badge
[license-badge]: https://img.shields.io/github/license/astrogewgaw/priwo?style=for-the-badge
[ruff-badge]: https://img.shields.io/endpoint?url=https://raw.githubusercontent.com/astral-sh/ruff/main/assets/badge/v2.json&style=for-the-badge
[interrogate-badge]: https://raw.githubusercontent.com/astrogewgaw/priwo/main/assets/interrogate.svg
[gitmoji-badge]: https://img.shields.io/badge/gitmoji-%20😜%20😍-FFDD67.svg?style=for-the-badge
[tests-badge]: https://img.shields.io/github/actions/workflow/status/astrogewgaw/priwo/test.yml?branch=main&style=for-the-badge
