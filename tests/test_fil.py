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


def test_truncated(datadir, tmp_path):
    bad = tmp_path / "bad.fil"
    bad.write_bytes((datadir / "test_8bit.fil").read_bytes()[:-1])
    with pytest.raises(ValueError, match="TRUNCATED"):
        readfil(bad)


@pytest.mark.parametrize(
    ("change", "error", "match"),
    [
        (lambda d: d[:, :0], ValueError, "NO DATA"),
        (lambda d: d[0], ValueError, "WRONG SHAPE"),
        (lambda d: d[:3], ValueError, r"CHANNELS \(= 3\)"),
        (lambda d: d.astype(np.float32), TypeError, "WRONG TYPE"),
        (lambda d: d.astype(np.int64), TypeError, "WRONG TYPE"),
    ],
)
def test_rejected(datadir, tmp_path, change, error, match):
    meta, data = readfil(datadir / "test_8bit.fil")
    out = tmp_path / "x.fil"
    with pytest.raises(error, match=match):
        writefil(meta, change(data), out)
    assert not out.exists()


def test_value_too_large_rejected(datadir, tmp_path):
    meta, data = readfil(datadir / "test_2bit.fil")
    data = data.copy()
    data[0, 0] = 7
    with pytest.raises(ValueError, match="DOES NOT FIT"):
        writefil(meta, data, tmp_path / "x.fil")
    assert list(tmp_path.iterdir()) == []


def test_missing_nchans(datadir, tmp_path):
    meta, data = readfil(datadir / "test_8bit.fil")
    del meta["nchans"]
    with pytest.raises(ValueError, match='"nchans"'):
        writefil(meta, data, tmp_path / "x.fil")
