"""Tests for priwo.sigproc.tim."""

import filecmp

import numpy as np
import pytest

from priwo import readtim, writetim

FILES = ["test.tim", "test_f32.tim", "test_i8.tim", "test_ui8.tim"]


@pytest.mark.parametrize("name", FILES)
def test_roundtrip(datadir, tmp_path, name):
    meta, data = readtim(datadir / name)
    out = tmp_path / name
    writetim(meta, data, out)
    assert filecmp.cmp(datadir / name, out, shallow=False)


def test_dtypes(datadir):
    assert readtim(datadir / "test_i8.tim")[1].dtype == np.int8
    assert readtim(datadir / "test_ui8.tim")[1].dtype == np.uint8
    assert readtim(datadir / "test_f32.tim")[1].dtype == np.float32


def test_big_endian(datadir, tmp_path):
    meta, data = readtim(datadir / "test_f32.tim")
    out = tmp_path / "big.tim"
    writetim({**meta, "endian": "big"}, data, out)
    bigmeta, bigdata = readtim(out)
    assert bigmeta["endian"] == "big"
    np.testing.assert_array_equal(bigdata, data)


def test_packed(tmp_path):
    meta = {"nbits": 2, "nchans": 1}
    data = np.array([0, 1, 2, 3, 3, 2, 1, 0], np.uint8)
    writetim(meta, data, tmp_path / "x.tim")
    np.testing.assert_array_equal(readtim(tmp_path / "x.tim")[1], data)


def test_partial_byte_rejected(tmp_path):
    out = tmp_path / "x.tim"
    with pytest.raises(ValueError, match="WHOLE BYTES"):
        writetim({"nbits": 1}, np.zeros(5, np.uint8), out)
    assert not out.exists()


def test_wrong_nchans(tmp_path):
    with pytest.raises(ValueError, match=r"CHANNELS \(= 2\)"):
        writetim({"nbits": 8, "nchans": 2}, np.zeros(5, np.uint8), tmp_path)


def test_truncated(datadir, tmp_path):
    bad = tmp_path / "bad.tim"
    bad.write_bytes((datadir / "test.tim").read_bytes()[:-1])
    with pytest.raises(ValueError, match="TRUNCATED"):
        readtim(bad)
