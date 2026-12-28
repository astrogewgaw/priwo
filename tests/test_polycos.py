"""Tests for priwo.timing.polycos."""

import filecmp

import numpy as np
import pytest

from priwo.timing import readpolycos, writepolycos


def test_roundtrip(datadir, tmp_path):
    polycos = readpolycos(datadir / "test.polycos")
    writepolycos(polycos, tmp_path / "x.polycos")
    assert filecmp.cmp(datadir / "test.polycos", tmp_path / "x.polycos", False)


def test_values(datadir):
    meta, coeffs = readpolycos(datadir / "test.polycos")[0]
    assert meta["tmidi"] == 58678
    assert meta["obs"] == "27"
    assert meta["refphzi"] == 30728623742
    assert meta["refphzf"] == 0.970901
    assert meta["binfreq"] is None
    assert meta["ncoeff"] == coeffs.size == 12
    assert meta["doppler"] == pytest.approx(0.605e-4)


def test_partial_row_and_letter_site(datadir, tmp_path):
    meta, coeffs = readpolycos(datadir / "test.polycos")[0]
    meta = {**meta, "ncoeff": 11, "obs": "ao", "doppler": None}
    writepolycos([(meta, coeffs[:11])], tmp_path / "x.polycos")
    back, backcoeffs = readpolycos(tmp_path / "x.polycos")[0]
    assert back["obs"] == "ao"
    assert back["doppler"] is None
    np.testing.assert_array_equal(backcoeffs, coeffs[:11])


def test_ncoeff_mismatch(datadir, tmp_path):
    meta, coeffs = readpolycos(datadir / "test.polycos")[0]
    with pytest.raises(ValueError, match="NCOEFF"):
        writepolycos([(meta, coeffs[:5])], tmp_path / "x.polycos")
    assert not (tmp_path / "x.polycos").exists()


def test_blank_lines_tolerated(datadir, tmp_path):
    text = (datadir / "test.polycos").read_text()
    (tmp_path / "x.polycos").write_text("\n" + text + "\n\n")
    assert len(readpolycos(tmp_path / "x.polycos")) == 72


def test_long_site_rejected(datadir, tmp_path):
    meta, coeffs = readpolycos(datadir / "test.polycos")[0]
    with pytest.raises(ValueError, match="SITE"):
        writepolycos([({**meta, "obs": "arecibo"}, coeffs)], tmp_path / "x")
