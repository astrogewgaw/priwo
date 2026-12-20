"""Tests for priwo.timing.readresiduals/writeresiduals."""

import filecmp

import numpy as np
import pytest

from priwo.timing import readresiduals, writeresiduals


def test_file(datadir):
    # resid2.tmp is TEMPO's output for test.par and toas_parkes.tim (TEMPO's
    # own J0437-4715 test): 4-byte markers around nine float64 values per TOA.
    res = readresiduals(datadir / "resid2.tmp")
    assert res["endian"] == "little"
    assert res["ntoas"] == 5163
    assert res["barytoas"][0] == pytest.approx(49373.2757831397, abs=1e-10)
    assert res["baryfreq"][0] == pytest.approx(1522.4223178860395)
    assert np.all(res["weight"] == 1.0)
    assert res["uncertainty"].min() == pytest.approx(0.1e-6)
    assert res["uncertainty"].max() == pytest.approx(1.1e-6)
    assert np.all((res["orbitphz"] >= 0) & (res["orbitphz"] < 1))
    assert "ddm" not in res


def test_period(datadir):
    # TEMPO stores postfit residuals in both phase and seconds; their ratio
    # is the pulse period, which also gives prefittime.
    res = readresiduals(datadir / "resid2.tmp")
    period = 1.0 / 173.6879491745311270
    nonzero = res["postfitphz"] != 0
    np.testing.assert_allclose(
        res["postfittime"][nonzero] / res["postfitphz"][nonzero], period
    )
    np.testing.assert_allclose(
        res["prefittime"], res["prefitphz"] * period, rtol=1e-12, atol=0
    )


def test_file_roundtrip(datadir, tmp_path):
    writeresiduals(readresiduals(datadir / "resid2.tmp"), tmp_path / "r.tmp")
    assert filecmp.cmp(datadir / "resid2.tmp", tmp_path / "r.tmp", False)


def test_missing_column(datadir, tmp_path):
    res = readresiduals(datadir / "resid2.tmp")
    del res["prefitphz"]
    with pytest.raises(ValueError, match="prefitphz"):
        writeresiduals(res, tmp_path / "r.tmp")
    assert not (tmp_path / "r.tmp").exists()
