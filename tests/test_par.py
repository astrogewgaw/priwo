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


def test_jumps_and_noise(tmp_path):
    (tmp_path / "in.par").write_text(
        "PSRJ J1713+0747\n"
        "JUMP -fe L-wide 0.000001 1 1e-7\n"
        "JUMP -fe 430 0 1\n"
        "JUMP MJD 50000 50100 0.5\n"
        "T2EFAC -f L-wide_ASP 1.1\n"
        "NEWPARAM some text here\n"
        "F1 -1.2d-15 1 2D-20\n"
    )
    par = readpar(tmp_path / "in.par")
    assert par["JUMP"] == [
        {"selector": ["-fe", "L-wide"], "value": 1e-6, "fit": 1, "err": 1e-7},
        {"selector": ["-fe", "430"], "value": 0.0, "fit": 1, "err": None},
        {
            "selector": ["MJD", "50000", "50100"],
            "value": 0.5,
            "fit": None,
            "err": None,
        },
    ]
    assert par["T2EFAC"][0]["selector"] == ["-f", "L-wide_ASP"]
    assert par["NEWPARAM"] == "some text here"
    assert par["F1"] == -1.2e-15 and par["F1_ERR"] == 2e-20
    writepar(par, tmp_path / "out.par")
    assert readpar(tmp_path / "out.par") == par


def test_modified_float_without_split(datadir, tmp_path):
    par = readpar(datadir / "test.par")
    del par["PEPOCH_I"], par["PEPOCH_F"]
    par["PEPOCH"] = 55000.5
    writepar(par, tmp_path / "x.par")
    assert readpar(tmp_path / "x.par")["PEPOCH_F"] == 0.5


def test_wrong_type(tmp_path):
    with pytest.raises(TypeError, match="F0"):
        writepar({"F0": None}, tmp_path / "x.par")
    assert not (tmp_path / "x.par").exists()
