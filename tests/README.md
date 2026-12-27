# Test data shared by the three priwo implementations

The files in `data/` are the test data of all three priwo implementations: this
Python package, the C++ library and the Rust crate. The C++ and Rust test
suites read them from here: from a checkout of this repository next to theirs
(`../../py/priwo/tests/data`), or from wherever `PRIWO_TEST_DATA` points. Their
CI checks out this directory.

`resid2.tmp` was written by TEMPO, from `test.par` and `toas_parkes.tim`.
`test_gmrt.ahdr` and `test_spotlight.ahdr` are headers of real
observations.

## Expected values

`data/expected/<file>.json` holds what every implementation must read from
`<file>`. Each record has four fields:

- `file`: the test file's name.
- `format`: the format it is read as, such as `sigproc.fil`, `presto.inf`
  or `timing.toas`.
- `roundtrip`: always `"bytes"`. Writing back what was read must reproduce
  the file byte for byte.
- `values`: the values read, under the Python package's dictionary keys.
  Each implementation maps its own field names to these keys in its
  conformance test.

How values are recorded:

- **Numbers.** Integers and floats are kept apart: an implementation must
  produce an integer where the record has one, and a float where it has a
  float. Floats must match exactly, except that NaN equals NaN.
- **Precise MJDs.** MJDs that need more than a double's precision are split
  into an integer day and a fraction: `toamjdi`/`toamjdf`, `tmidi`/`tmidf`,
  `refphzi`/`refphzf`.
- **Arrays.** An array is recorded as `{dtype, shape, sha256, first}`.
  `sha256` is the hash of its samples in file order, each written
  little-endian; `first` holds the first four values. A complex array lists
  its first four values as (re, im) pairs.
- **Long TOA and residual files.** These are summarised. A TOA file with more
  than 100 TOAs records its first and last three TOAs and the sums of `freq`,
  `toaerr`, `toamjdi` and `toamjdf`. A residuals file records its first row
  and the sum of each column. Every sum is taken in file order.
- **Lines that are not values.** Comments, blank lines and commands in par and
  TOA files are recorded verbatim, with their line numbers.
- **GMRT and SPOTLIGHT headers.** The whole record, derived keys included.
  An antenna mask is a list of booleans and `NA` is null.
- **Line endings.** `crlf` and `final_newline` record how a text file ends its
  lines.

The Rust and C++ suites compare objects without regard to key order; the
Python suite also checks the order of keys.

## Changing the expected values

After a deliberate change, regenerate the records with:

```bash
python tests/test_conformance.py
```

Review the diff before committing it: these records are the contract between
the three implementations. A change here must be matched in the C++ and Rust
implementations, whose CI checks these files.
