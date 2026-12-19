"""Tests for priwo.presto.pfd."""

import numpy as np
import pytest

from priwo import readpfd, writepfd


def test_roundtrip(datadir, tmp_path):
    pfd = readpfd(datadir / "test.pfd")
    out = tmp_path / "x.pfd"
    writepfd(pfd, out)
    original = (datadir / "test.pfd").read_bytes()
    written = out.read_bytes()
    assert len(written) == len(original)
    # Bytes 369-370 are the unused filler after the fold power, which PRESTO
    # leaves uninitialised; priwo writes zeros there.
    diff = [
        i
        for i, (a, b) in enumerate(zip(original, written, strict=True))
        if a != b
    ]
    assert diff == [369, 370]


def test_shapes(datadir):
    pfd = readpfd(datadir / "test.pfd")
    assert pfd["profs"].shape == (pfd["npart"], pfd["nsub"], pfd["nbins"])
    assert pfd["stats"].shape == (pfd["npart"], pfd["nsub"], 7)
    assert pfd["dms"].shape == (pfd["ndms"],)
    assert pfd["profs"].dtype.isnative


def test_big_endian(datadir, tmp_path):
    pfd = readpfd(datadir / "test.pfd")
    writepfd({**pfd, "endian": "big"}, tmp_path / "big.pfd")
    big = readpfd(tmp_path / "big.pfd")
    assert big["endian"] == "big"
    np.testing.assert_array_equal(big["profs"], pfd["profs"])
    assert big["topo"] == pfd["topo"]


def test_long_ra_rejected(datadir, tmp_path):
    pfd = readpfd(datadir / "test.pfd")
    out = tmp_path / "x.pfd"
    with pytest.raises(ValueError, match="RA LONGER THAN 16 BYTES"):
        writepfd({**pfd, "ra": "1" * 17}, out)
    assert not out.exists()


def test_wrong_array_size_rejected(datadir, tmp_path):
    pfd = readpfd(datadir / "test.pfd")
    out = tmp_path / "x.pfd"
    with pytest.raises(ValueError, match="PROFS"):
        writepfd({**pfd, "profs": pfd["profs"][:1]}, out)
    assert not out.exists()


def test_truncated(datadir, tmp_path):
    bad = tmp_path / "bad.pfd"
    bad.write_bytes((datadir / "test.pfd").read_bytes()[:-8])
    with pytest.raises(ValueError, match="UNEXPECTED END"):
        readpfd(bad)
