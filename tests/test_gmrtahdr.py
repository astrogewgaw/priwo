"""Tests for priwo.gmrt.readgmrtahdr and priwo.spotlight."""

import pytest

from priwo.gmrt import readgmrtahdr, writegmrtahdr
from priwo.spotlight import readspotlight, readspotlighthdr

AHDR = """\
#Start time and date
Header file = beam.ahdr
Beam ID = 1
Channels = 2048
Frequency Ch.1  (Hz) = 500000000.0
Channel width (Hz) = 97656.25
Sampling time  (uSec) = 81.92
Antenna mask pol1 = 0x5
Antennas pol1 = C00 C01
Num bits/sample = 8
De-Disperion DM = NA
PFB = ON
Date = 2024:01:01
IST Time = 12:00:00.000000
"""

SPOTLIGHT = """\
Header file = beam.hdr
Channels = 2048
Frequency Ch. 0  (Hz) = 550.0
Channel width (Hz) = -0.1
Sampling time  (uSec) = 81.92
Num bits/sample = 8
Total No. of Beams = 160
Date = 2024:01:01
IST Time = 12:00:00.000000
# coordinates
# ra dec bmidx bmsubidx
 1.0 0.5 3 4
"""


def test_ahdr(tmp_path):
    (tmp_path / "x.ahdr").write_text(AHDR)
    meta = readgmrtahdr(tmp_path / "x.ahdr")
    assert meta["f0"] == 500.0
    assert meta["df"] == 0.09765625
    assert meta["dt"] == pytest.approx(81.92e-6)
    assert meta["maskX"] == [True, False, True]
    assert meta["antX"] == ["C00", "C01"]
    assert meta["dm"] is None
    assert meta["pfb"] is True
    assert meta["fl"] == 500.0


def test_ahdr_write_not_supported(tmp_path):
    with pytest.raises(NotImplementedError):
        writegmrtahdr({}, tmp_path / "x.ahdr")


def test_spotlight(tmp_path):
    (tmp_path / "x.hdr").write_text(SPOTLIGHT)
    meta = readspotlighthdr(tmp_path / "x.hdr")
    assert meta["nbeams"] == 160
    assert meta["fh"] == 550.0
    assert meta["coords"] == {
        "ra": 1.0,
        "dec": 0.5,
        "bmidx": 3.0,
        "bmsubidx": 4.0,
    }
    with pytest.raises(NotImplementedError):
        readspotlight(tmp_path / "x.raw")
