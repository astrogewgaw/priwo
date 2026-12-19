"""Tests for priwo.guppi."""

import numpy as np
import pytest

from priwo.guppi import readguppi, writeguppi


def test_read(datadir):
    blocks = readguppi(datadir / "guppi.raw")
    assert len(blocks) >= 1
    meta, data = blocks[0]
    assert meta["SRC_NAME"] == "J1810+1744"
    assert meta["OBSNCHAN"] == 4
    nt = meta["BLOCSIZE"] // (meta["OBSNCHAN"] * meta["NPOL"])
    assert data.shape == (meta["OBSNCHAN"], nt, 2)
    assert data.dtype == np.complex64


def test_values_match_raw_bytes(datadir):
    raw = (datadir / "guppi.raw").read_bytes()
    meta, data = readguppi(datadir / "guppi.raw")[0]
    start = raw.index(b"END" + b" " * 77) + 80
    if meta.get("DIRECTIO", 0) == 1 and start % 512:
        start += 512 - start % 512
    samples = np.frombuffer(raw, np.int8, meta["BLOCSIZE"], start)
    samples = samples.reshape(meta["OBSNCHAN"], -1, 4)
    expected = samples[..., 0:2] + 1j * samples[..., 2:4]
    np.testing.assert_array_equal(data, expected)


def test_write_not_supported(tmp_path):
    with pytest.raises(NotImplementedError):
        writeguppi([], tmp_path / "x.raw")
