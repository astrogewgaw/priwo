"""Tests for priwo.presto.bpf."""

import filecmp

import numpy as np
import pytest

from priwo import readbpf, writebpf


def test_roundtrip(datadir, tmp_path):
    meta, data = readbpf(datadir / "test.bestprof")
    out = tmp_path / "x.bestprof"
    writebpf(meta, data, out)
    assert filecmp.cmp(datadir / "test.bestprof", out, shallow=False)


def test_values(datadir):
    meta, data = readbpf(datadir / "test.bestprof")
    assert meta["nbins"] == 128 and isinstance(meta["nbins"], int)
    assert meta["nsamp"] == 263664000 and isinstance(meta["nsamp"], int)
    assert meta["prob"] == 0.0
    assert meta["sigma"] == 112.9
    assert meta["tepochi"] == 58679
    assert meta["bepoch"] is None
    assert meta["ptopo_err"] == 5.16e-08
    assert data.shape == (128,)


def test_long_profile_and_bary(datadir, tmp_path):
    meta, data = readbpf(datadir / "test.bestprof")
    data = np.arange(1500, dtype=np.float64)
    meta = {
        **meta,
        "nbins": 1500,
        "bepoch": 58679.5,
        "pbary": 5.8,
        "pbary_err": 1e-8,
        "pdbary": 0.0,
        "pdbary_err": 1e-13,
        "pddbary": 0.0,
        "pddbary_err": 1e-16,
    }
    out = tmp_path / "x.bestprof"
    writebpf(meta, data, out)
    back, profile = readbpf(out)
    np.testing.assert_array_equal(profile, data)
    assert back["bepoch"] == 58679.5
    assert back["pbary"] == 5.8


def test_wrong_nbins(datadir, tmp_path):
    meta, data = readbpf(datadir / "test.bestprof")
    with pytest.raises(ValueError, match="NBINS"):
        writebpf(meta, data[:-1], tmp_path / "x.bestprof")
    assert not (tmp_path / "x.bestprof").exists()


def test_unknown_key(datadir, tmp_path):
    bad = tmp_path / "bad.bestprof"
    text = (datadir / "test.bestprof").read_text()
    bad.write_text(text.replace("# Telescope ", "# Telescopy "))
    with pytest.raises(ValueError, match="UNKNOWN KEY"):
        readbpf(bad)
