"""Tests for priwo.timing.readpar/writepar."""

import pytest

from priwo.timing import readpar, writepar


def test_values(datadir):
    par = readpar(datadir / "test.par")
    assert par["PSR"] == "0437-4715"
    assert par["RA"] == "04:37:15.74818078"
    assert par["RA_FIT"] == 1
    assert par["F1"] == -1.728577457548e-15
    assert par["TZRSITE"] == "7"
    assert par["NPRNT"] == 2
    assert par["NTOA"] == 5163


def test_precision(datadir):
    par = readpar(datadir / "test.par")
    assert par["TZRMJD_I"] == 50025
    assert par["TZRMJD_F"] == 0.82216446328543
    assert par["F0_I"] == 173
    assert par["F0_F"] == 0.687949174531127


def test_roundtrip(datadir, tmp_path):
    par = readpar(datadir / "test.par")
    writepar(par, tmp_path / "x.par")
    assert readpar(tmp_path / "x.par") == par
    text = (tmp_path / "x.par").read_text()
    assert text.endswith("\n")
    assert "50025.82216446328543" in text
    assert "_ERR" not in text and "_FIT" not in text


def test_modified_float_without_split(datadir, tmp_path):
    par = readpar(datadir / "test.par")
    del par["PEPOCH_I"], par["PEPOCH_F"]
    par["PEPOCH"] = 55000.5
    writepar(par, tmp_path / "x.par")
    assert readpar(tmp_path / "x.par")["PEPOCH_F"] == 0.5


def test_wrong_type(datadir, tmp_path):
    par = readpar(datadir / "test.par")
    del par["F0_I"], par["F0_F"]
    with pytest.raises(TypeError, match="F0"):
        writepar({**par, "F0": None}, tmp_path / "x.par")
    assert not (tmp_path / "x.par").exists()
