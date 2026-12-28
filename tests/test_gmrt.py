"""Tests for priwo.gmrt.readgmrtahdr/writegmrtahdr."""

import random

import numpy as np
import pytest

from priwo.gmrt import (
    readgmrt,
    readgmrt2,
    readgmrtahdr,
    readgmrthdr,
    writegmrt,
    writegmrt2,
    writegmrtahdr,
)


@pytest.fixture
def text(datadir):
    return (datadir / "test_gmrt.ahdr").read_bytes().decode()


def read(tmp_path, text):
    path = tmp_path / "in.ahdr"
    path.write_bytes(text.encode())
    return readgmrtahdr(path)


def write(tmp_path, meta):
    path = tmp_path / "out.ahdr"
    writegmrtahdr(meta, path)
    return path.read_bytes().decode()


@pytest.mark.parametrize(
    ("old", "new"),
    [
        ("", ""),
        ("= 48828.125", "= -48828.125"),
        ("= F240114A Campaign\n", "= F240114A Campaign \n"),
        # The stated bandwidth is not channels x channel width.
        ("= 200.000000", "= 199.500000"),
        ("Host ID  ", "Beam ID                    = 2\nHost ID  "),
        (
            "PFB                        = OFF ",
            "PFB                        = ON ",
        ),
        ("taps         = NA", "taps         = 4"),
        ("DM            = 0.000000", "DM            = NA"),
        ("Observer                   = Ujjwal Panda\n", ""),
    ],
)
def test_roundtrip(tmp_path, text, old, new):
    changed = text.replace(old, new) if old else text
    assert changed != text or not old
    assert write(tmp_path, read(tmp_path, changed)) == changed


def test_units(tmp_path, text):
    meta = read(tmp_path, text)
    assert meta["f0"] == meta["fl"] == 550.0
    assert meta["bw"] == 200.0
    assert meta["dt"] == 655.36 * 1e-6
    assert meta["pfb"] is False
    assert meta["pfbtaps"] is None


def test_numbers_keep_their_digits(tmp_path, text):
    rng = random.Random(0)
    for _ in range(3000):
        f0 = f"{rng.uniform(1e8, 1.5e9):.6f}"
        df = f"{rng.choice([-1, 1]) * rng.uniform(1e3, 1e6):.6f}"
        dt = f"{rng.uniform(1, 1e5):.2f}"
        changed = text.replace("550000000.000000", f0)
        changed = changed.replace("48828.125000", df).replace("655.36", dt)
        assert write(tmp_path, read(tmp_path, changed)) == changed


@pytest.mark.parametrize(
    "key", ["f0", "df", "nf", "dt", "nbits", "istdate", "isttime"]
)
def test_missing_key(tmp_path, text, key):
    meta = read(tmp_path, text)
    del meta[key]
    with pytest.raises(ValueError, match=f'"{key}"'):
        write(tmp_path, meta)
    assert not (tmp_path / "out.ahdr").exists()


@pytest.mark.parametrize(
    ("change", "error"),
    [
        ({"gtactitle": "a = b"}, ValueError),
        ({"f0": 600.0}, ValueError),
        ({"pfb": "OFF"}, TypeError),
        ({"walsh": 1}, TypeError),
        ({"beamid": None}, TypeError),
    ],
)
def test_invalid_values(tmp_path, text, change, error):
    with pytest.raises(error):
        write(tmp_path, {**read(tmp_path, text), **change})
    assert not (tmp_path / "out.ahdr").exists()


HDR = """\
# A made-up header.
Site : GMRT
Proposal :
Date : 27/12/2026
Num Channels : 4
Channel width : -0.5
Frequency Ch.1 : 500.0
Num bits/sample : 16
UTC : 12:34:56
Coordinates : 05:34:31.9, 22:00:52
Sampling Time : 0.001
"""


def test_raw_with_hdr(tmp_path):
    (tmp_path / "x.raw.hdr").write_text(HDR)
    data = np.arange(12, dtype="<u2").reshape(3, 4)
    data.tofile(tmp_path / "x.raw")
    meta, read = readgmrt(tmp_path / "x.raw")
    np.testing.assert_array_equal(read, data.T)
    assert meta == readgmrthdr(tmp_path / "x.raw.hdr")
    assert meta["dt"] == 1000.0
    assert (meta["fl"], meta["fh"], meta["bw"]) == (498.25, 500.0, 2.0)
    assert (meta["ra"], meta["dec"]) == ("05h34m31.9s", "22d00m52s")
    assert meta["istdatetime"] == "27/12/2026 12:34:56"
    assert meta["proposal"] == ""


def test_raw_with_ahdr(tmp_path, text):
    (tmp_path / "x.raw.ahdr").write_bytes(text.encode())
    data = np.arange(3 * 4096, dtype="<u2").reshape(3, 4096)
    data.tofile(tmp_path / "x.raw")
    np.testing.assert_array_equal(readgmrt2(tmp_path / "x.raw")[1], data.T)
    with open(tmp_path / "x.raw", "ab") as file:
        file.write(b"0")
    with pytest.raises(ValueError, match="TRUNCATED"):
        readgmrt2(tmp_path / "x.raw")


def test_huge_channel_count_rejected(tmp_path):
    header = HDR.replace(": 4\n", f": {2**61}\n").replace(": 16", ": 64")
    (tmp_path / "x.raw.hdr").write_text(header)
    (tmp_path / "x.raw").write_bytes(bytes(8))
    with pytest.raises(ValueError, match="TOO LARGE"):
        readgmrt(tmp_path / "x.raw")


@pytest.mark.parametrize("write", [writegmrt, writegmrt2])
def test_raw_writers_not_supported(tmp_path, write):
    with pytest.raises(NotImplementedError):
        write({}, np.zeros((2, 2)), tmp_path / "x.raw")
