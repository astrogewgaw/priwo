"""Tests for priwo.presto.dat."""

import filecmp
import shutil

import numpy as np
import pytest

from priwo import readdat, writedat


def test_roundtrip(datadir, tmp_path):
    meta, data = readdat(datadir / "test.dat")
    assert data.dtype == np.float32
    assert data.size == meta["nsamples"]
    writedat(meta, data, tmp_path / "test.dat")
    assert filecmp.cmp(datadir / "test.dat", tmp_path / "test.dat", False)
    assert (tmp_path / "test.inf").exists()


def test_casts_float64(datadir, tmp_path):
    meta, data = readdat(datadir / "test.dat")
    writedat(meta, data.astype(np.float64), tmp_path / "test.dat")
    assert filecmp.cmp(datadir / "test.dat", tmp_path / "test.dat", False)


def test_wrong_length_rejected(datadir, tmp_path):
    meta, data = readdat(datadir / "test.dat")
    with pytest.raises(ValueError, match="IMPLIES"):
        writedat(meta, data[:-1], tmp_path / "test.dat")
    assert list(tmp_path.iterdir()) == []


def test_length_checked_on_read(datadir, tmp_path):
    shutil.copy(datadir / "test.inf", tmp_path / "test.inf")
    (tmp_path / "test.dat").write_bytes(
        (datadir / "test.dat").read_bytes()[:-4]
    )
    with pytest.raises(ValueError, match="IMPLIES"):
        readdat(tmp_path / "test.dat")


def test_missing_inf(datadir, tmp_path):
    shutil.copy(datadir / "test.dat", tmp_path / "test.dat")
    with pytest.raises(FileNotFoundError):
        readdat(tmp_path / "test.dat")
