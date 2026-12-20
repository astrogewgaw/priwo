"""Tests for priwo.presto.pfd."""

import filecmp

import numpy as np
import pytest

from priwo import readpfd, writepfd


def test_roundtrip(datadir, tmp_path):
    pfd = readpfd(datadir / "test.pfd")
    out = tmp_path / "x.pfd"
    writepfd(pfd, out)
    # Byte-identical, including the struct padding after each power, which
    # PRESTO leaves uninitialised.
    assert out.read_bytes() == (datadir / "test.pfd").read_bytes()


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


def test_trailing_bytes(datadir, tmp_path):
    bad = tmp_path / "bad.pfd"
    bad.write_bytes((datadir / "test.pfd").read_bytes() + bytes(8))
    with pytest.raises(ValueError, match="8 UNEXPECTED BYTES"):
        readpfd(bad)


def test_without_position(datadir, tmp_path):
    # Older .pfd files have no RA/DEC strings.
    pfd = readpfd(datadir / "test.pfd")
    writepfd({**pfd, "ra": "Unknown", "dec": "Unknown"}, tmp_path / "x.pfd")
    assert (tmp_path / "x.pfd").stat().st_size == (
        datadir / "test.pfd"
    ).stat().st_size - 32
    old = readpfd(tmp_path / "x.pfd")
    assert old["ra"] == old["dec"] == "Unknown"
    assert old["tsamp"] == pfd["tsamp"]
    np.testing.assert_array_equal(old["profs"], pfd["profs"])
    writepfd(old, tmp_path / "y.pfd")
    assert filecmp.cmp(tmp_path / "x.pfd", tmp_path / "y.pfd", shallow=False)


def test_bad_ra_rejected(datadir, tmp_path):
    pfd = readpfd(datadir / "test.pfd")
    with pytest.raises(ValueError, match="RA MUST BE"):
        writepfd({**pfd, "ra": "12h34m"}, tmp_path / "x.pfd")
    assert not (tmp_path / "x.pfd").exists()
