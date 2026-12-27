"""Tests for priwo.spotlight.readspotlighthdr/writespotlighthdr.

HEADER is synthetic: it has the layout that arachne writes, which is that of
SPOTLIGHT's own tools.
"""

import random

import numpy as np
import pytest

from priwo.spotlight import readspotlighthdr, writespotlighthdr

BEAMS = "".join(
    f"{0.25 + 0.0625 * i:15.10f}   -0.5000000000       {30 + i}           3\n"
    for i in range(10)
)
HEADER = f"""\
Header file                = d.raw.3.ahdr
Beam ID                    = 3
Host ID                    = 3
Host name                  = rggpu23
GTAC code                  = 50_042
Observer                   = Second
GTAC title                 = A test
Source                     = CRAB
Source RA (Rad)            = 2.500000
Source DEC (Rad)           = 0.250000
Channels                   = 4096
Bandwidth (MHz)            = 200.000000
Frequency Ch. 0  (Hz)      = 550000000.000000
Channel width (Hz)         = 48828.125000
Sampling time  (uSec)      = 1310.72
Antenna mask pol1          = 0x5
Antennas pol1              = C00 C02{" "}
Antenna mask pol2          = 0x20000000
Antennas pol2              = W06{" "}
Beam mode                  = PC
No. of stokes              = 1
Num bits/sample            = 8
De-Disperion DM            = 12.500000
## -------------------------------------------------------
No. of PC Baselines        = 6
Total No. of Beams         = 160{" "}
Total No. of Beams/host    = 10
## -         RA             DEC   BM-Idx   BM-SubIdx
{BEAMS}Date                       = 27/12/2026
IST Time                   = 16:44:03.123456789
"""
TOP_DOWN = HEADER.replace("= 550000000.0", "= 750000000.0").replace(
    "= 48828.125", "= -48828.125"
)


def read(tmp_path, text):
    path = tmp_path / "in.ahdr"
    path.write_bytes(text.encode())
    return readspotlighthdr(path)


def write(tmp_path, meta):
    path = tmp_path / "out.ahdr"
    writespotlighthdr(meta, path)
    return path.read_bytes().decode()


@pytest.mark.parametrize(
    "text",
    [
        HEADER,
        TOP_DOWN,
        HEADER.replace("= A test\n", "= A test  \n"),
        HEADER.replace(BEAMS, ""),
        HEADER.replace("= 12.500000", "= NA"),
        # The stated bandwidth is not channels x channel width.
        HEADER.replace("= 200.000000", "= 199.500000"),
        HEADER.replace("= 0x5\n", "= 0x0\n").replace("= C00 C02 ", "= "),
        HEADER.replace("Observer                   = Second\n", ""),
        # A single channel: f0 is still only one of fl and fh.
        TOP_DOWN.replace("= 4096", "= 1"),
    ],
)
def test_roundtrip(tmp_path, text):
    assert write(tmp_path, read(tmp_path, text)) == text


def test_units(tmp_path):
    meta = read(tmp_path, TOP_DOWN)
    assert meta["f0"] == meta["fh"] == 750.0
    assert meta["df"] == 0.048828125
    assert meta["bw"] == 200.0
    assert meta["fl"] == 750.0 - 200.0 + 0.048828125 / 2
    assert meta["dt"] == 1310.72
    meta = read(tmp_path, HEADER)
    assert meta["f0"] == meta["fl"] == 550.0
    assert meta["fh"] == 550.0 + 200.0 - 0.048828125 / 2


def test_beams(tmp_path):
    meta = read(tmp_path, HEADER)
    assert [b["bmidx"] for b in meta["beams"]] == list(range(30, 40))
    assert meta["beams"][1] == {
        "ra": 0.3125,
        "dec": -0.5,
        "bmidx": 31.0,
        "bmsubidx": 3.0,
    }
    assert meta["coords"] == meta["beams"][-1]
    del meta["beams"]
    assert write(tmp_path, meta) == HEADER.replace(
        BEAMS, BEAMS.splitlines(keepends=True)[-1]
    )


def test_frequencies_keep_their_digits(tmp_path):
    rng = random.Random(0)
    for _ in range(300):
        f0 = f"{rng.uniform(1e8, 1.5e9):.6f}"
        df = f"{rng.choice([-1, 1]) * rng.uniform(1e3, 1e6):.6f}"
        text = HEADER.replace("550000000.000000", f0)
        text = text.replace("48828.125000", df)
        assert write(tmp_path, read(tmp_path, text)) == text


def test_zero_mask(tmp_path):
    meta = read(tmp_path, HEADER.replace("= 0x5\n", "= 0x0\n"))
    assert meta["maskX"] == [False]


def test_signed_channel_width(tmp_path):
    meta = read(tmp_path, HEADER)
    meta |= {"f0": 750, "df": -meta["df"]}
    del meta["fl"], meta["fh"]
    assert write(tmp_path, meta) == TOP_DOWN


def test_numpy_values(tmp_path):
    meta = read(tmp_path, HEADER)
    meta |= {
        "nf": np.int64(meta["nf"]),
        "f0": np.float64(meta["f0"]),
        "df": np.float32(meta["df"]),
        "maskX": np.array(meta["maskX"]),
        "antX": np.array(meta["antX"]),
        "beams": tuple(
            {k: np.float64(v) for k, v in b.items()} for b in meta["beams"]
        ),
        "extra": object(),
    }
    assert write(tmp_path, meta) == HEADER


@pytest.mark.parametrize(
    "key", ["f0", "df", "nf", "dt", "nbits", "nbeams", "istdate", "isttime"]
)
def test_missing_key(tmp_path, key):
    meta = read(tmp_path, HEADER)
    del meta[key]
    with pytest.raises(ValueError, match=f'"{key}"'):
        write(tmp_path, meta)
    assert not (tmp_path / "out.ahdr").exists()


@pytest.mark.parametrize(
    ("change", "error"),
    [
        ({"gtactitle": "a = b"}, ValueError),
        ({"gtactitle": "a\nb"}, ValueError),
        ({"dt": float("nan")}, ValueError),
        ({"f0": 600.0}, ValueError),
        ({"antX": ["C00 C01"]}, ValueError),
        ({"maskX": [True] * 65}, ValueError),
        ({"beams": [{"ra": 0.1, "dec": 0.1, "bmidx": 1}]}, ValueError),
        (
            {"beams": [{"ra": 0.1, "dec": 0.1, "bmidx": 1.5, "bmsubidx": 0}]},
            ValueError,
        ),
        (
            {"beams": [{"ra": 1e4, "dec": 0.1, "bmidx": 1, "bmsubidx": 0}]},
            ValueError,
        ),
        ({"nbeams": None}, TypeError),
        ({"nf": 4096.0}, TypeError),
        ({"nf": True}, TypeError),
        ({"f0": "550"}, TypeError),
        ({"source": 1}, TypeError),
        ({"source": object()}, TypeError),
        ({"antX": "C00"}, TypeError),
        ({"antX": ["C00", 1]}, TypeError),
        ({"beams": [1.0]}, TypeError),
    ],
)
def test_invalid_values(tmp_path, change, error):
    out = tmp_path / "out.ahdr"
    out.write_text("untouched")
    with pytest.raises(error):
        writespotlighthdr({**read(tmp_path, HEADER), **change}, out)
    assert out.read_text() == "untouched"
    assert sorted(p.name for p in tmp_path.iterdir()) == ["in.ahdr", "out.ahdr"]
