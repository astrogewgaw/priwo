"""Tests for priwo.gmrt.readgmrthdr (no GMRT files in tests/data)."""

import pytest

from priwo.gmrt import readgmrthdr, writegmrthdr

HEADER = """\
# GMRT raw data header
Site            : GMRT
Observer        : Someone
Num Channels    : 4096
Channel width   : -0.048828125
Frequency Ch.1  : 500.0
Num bits/sample : 16
Date            : 2024-01-01
UTC             : 12:00:00.000000
Source          : J0000+0000
Coordinates     : 05:34:31.9, 22:00:52.0
Sampling Time   : 0.00008192
Polarizations   : Total I
Drift Rate      : 0.0, 0.5
"""


def test_read(tmp_path):
    (tmp_path / "x.raw.hdr").write_text(HEADER)
    meta = readgmrthdr(tmp_path / "x.raw.hdr")
    assert meta["nf"] == 4096
    assert meta["npol"] == 1
    assert meta["ra"] == "05h34m31.9s"
    assert meta["dec"] == "22d00m52.0s"
    assert meta["df"] == 0.048828125
    assert meta["fh"] == 500.0
    assert meta["bw"] == 4096 * 0.048828125
    assert meta["driftrates"] == [0.0, 0.5]
    assert meta["istdatetime"] == "2024-01-01 12:00:00.000"


def test_missing_field(tmp_path):
    (tmp_path / "x.hdr").write_text(HEADER.replace("Num bits/sample", "Bits"))
    with pytest.raises(ValueError, match="nbits"):
        readgmrthdr(tmp_path / "x.hdr")


def test_write_not_supported(tmp_path):
    with pytest.raises(NotImplementedError):
        writegmrthdr({}, tmp_path / "x.hdr")
