"""Tests for priwo.gmrt.readgmrt/readgmrt2."""

import numpy as np
import pytest
from test_gmrtahdr import AHDR
from test_gmrthdr import HEADER

from priwo.gmrt import readgmrt, readgmrt2, writegmrt


def test_readgmrt(tmp_path):
    (tmp_path / "x.raw.hdr").write_text(HEADER)
    samples = np.arange(4096 * 3, dtype=np.uint16)
    samples.tofile(tmp_path / "x.raw")
    meta, data = readgmrt(tmp_path / "x.raw")
    assert data.shape == (4096, 3)
    np.testing.assert_array_equal(data, samples.reshape(3, 4096).T)


def test_readgmrt2(tmp_path):
    (tmp_path / "x.raw.ahdr").write_text(AHDR)
    samples = np.arange(2048 * 2, dtype=np.uint8)
    samples.tofile(tmp_path / "x.raw")
    meta, data = readgmrt2(tmp_path / "x.raw")
    np.testing.assert_array_equal(data, samples.reshape(2, 2048).T)


def test_truncated(tmp_path):
    (tmp_path / "x.raw.hdr").write_text(HEADER)
    np.zeros(4097, np.uint16).tofile(tmp_path / "x.raw")
    with pytest.raises(ValueError, match="TRUNCATED"):
        readgmrt(tmp_path / "x.raw")


def test_write_not_supported(tmp_path):
    with pytest.raises(NotImplementedError):
        writegmrt({}, np.zeros((2, 2)), tmp_path / "x.raw")
