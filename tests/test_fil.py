"""Tests for priwo.sigproc.fil."""

import filecmp

import numpy as np
import pytest

from priwo import readfil, writefil


def swapped(data):
    """Returns `data` stored in the opposite byte order, same values."""
    return data.astype(data.dtype.newbyteorder("S"))


FILES = [
    "test.fil",
    "test_1bit.fil",
    "test_2bit.fil",
    "test_4bit.fil",
    "test_8bit.fil",
    "test_16bit.fil",
    "test_32bit.fil",
]


@pytest.mark.parametrize("name", FILES)
def test_roundtrip(datadir, tmp_path, name):
    meta, data = readfil(datadir / name)
    assert data.shape[0] == meta["nchans"]
    out = tmp_path / name
    writefil(meta, data, out)
    assert filecmp.cmp(datadir / name, out, shallow=False)


@pytest.mark.parametrize("name", ["test_2bit.fil", "test_16bit.fil"])
def test_big_endian(datadir, tmp_path, name):
    meta, data = readfil(datadir / name)
    out = tmp_path / "big.fil"
    writefil({**meta, "endian": "big"}, data, out)
    bigmeta, bigdata = readfil(out)
    assert bigmeta["endian"] == "big"
    assert bigdata.dtype.isnative
    np.testing.assert_array_equal(bigdata, data)
    # Non-native input is accepted and converted.
    writefil(meta, swapped(data), tmp_path / "little.fil")
    assert filecmp.cmp(datadir / name, tmp_path / "little.fil", shallow=False)


def test_multiple_ifs(datadir, tmp_path):
    meta, data = readfil(datadir / "test_8bit.fil")
    meta = {**meta, "nifs": 2}
    stacked = np.stack([data, 255 - data])
    out = tmp_path / "ifs.fil"
    writefil(meta, stacked, out)
    newmeta, newdata = readfil(out)
    assert newdata.shape == (2, *data.shape)
    np.testing.assert_array_equal(newdata, stacked)


def _meta(nbits=8, nchans=4):
    return {"nchans": nchans, "nbits": nbits, "nifs": 1, "endian": "little"}


@pytest.mark.parametrize(
    ("data", "error", "match"),
    [
        (np.zeros((4, 0), np.uint8), ValueError, "NO DATA"),
        (np.zeros(4, np.uint8), ValueError, "WRONG SHAPE"),
        (np.zeros((3, 5), np.uint8), ValueError, r"CHANNELS \(= 3\)"),
        (np.zeros((4, 5), np.float32), TypeError, "WRONG TYPE"),
        (np.zeros((4, 5), np.int64), TypeError, "WRONG TYPE"),
    ],
)
def test_rejected(tmp_path, data, error, match):
    out = tmp_path / "x.fil"
    with pytest.raises(error, match=match):
        writefil(_meta(), data, out)
    assert not out.exists()


def test_partial_byte_rejected(tmp_path):
    out = tmp_path / "x.fil"
    with pytest.raises(ValueError, match="WHOLE BYTES"):
        writefil(_meta(nbits=1, nchans=3), np.zeros((3, 5), np.uint8), out)
    assert not out.exists()


def test_value_too_large_rejected(tmp_path):
    out = tmp_path / "x.fil"
    data = np.full((4, 8), 7, np.uint8)
    with pytest.raises(ValueError, match="DOES NOT FIT"):
        writefil(_meta(nbits=2), data, out)
    assert list(tmp_path.iterdir()) == []


def test_missing_nchans(tmp_path):
    with pytest.raises(ValueError, match='"nchans"'):
        writefil({"nbits": 8}, np.zeros((4, 5), np.uint8), tmp_path / "x")


def test_truncated(datadir, tmp_path):
    bad = tmp_path / "bad.fil"
    bad.write_bytes((datadir / "test_8bit.fil").read_bytes()[:-1])
    with pytest.raises(ValueError, match="TRUNCATED"):
        readfil(bad)
