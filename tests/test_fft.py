"""Tests for priwo.presto.fft."""

import filecmp

import numpy as np
import pytest

from priwo import readfft, writefft


def test_roundtrip(datadir, tmp_path):
    meta, data = readfft(datadir / "test.fft")
    assert data.dtype == np.complex64
    assert data.size == meta["nsamples"] // 2
    writefft(meta, data, tmp_path / "test.fft")
    assert filecmp.cmp(datadir / "test.fft", tmp_path / "test.fft", False)


def test_casts_complex128(datadir, tmp_path):
    meta, data = readfft(datadir / "test.fft")
    writefft(meta, data.astype(np.complex128), tmp_path / "test.fft")
    assert filecmp.cmp(datadir / "test.fft", tmp_path / "test.fft", False)


def test_wrong_shape_rejected(datadir, tmp_path):
    meta, data = readfft(datadir / "test.fft")
    with pytest.raises(ValueError, match="WRONG SHAPE"):
        writefft(meta, data.reshape(2, -1), tmp_path / "test.fft")
    assert list(tmp_path.iterdir()) == []
