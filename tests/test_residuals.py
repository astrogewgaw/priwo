"""Tests for priwo.timing.readresiduals/writeresiduals."""

import filecmp

import numpy as np
import pytest

from priwo.timing import readresiduals, writeresiduals


def test_file(datadir):
    # resid2.tmp follows TEMPO's layout (src/fit.f): 4-byte markers around
    # nine float64 values per TOA, for the first 200 TOAs of toas_parkes.tim.
    res = readresiduals(datadir / "resid2.tmp")
    assert res["endian"] == "little"
    assert res["ntoas"] == 200
    assert res["barytoas"][0] == 49373.2743634850894
    assert res["baryfreq"][0] == 1522.369
    np.testing.assert_allclose(res["uncertainty"][:4], 0.2e-6)
    np.testing.assert_allclose(
        res["postfittime"], res["postfitphz"] / 173.6879491745311270
    )
    np.testing.assert_allclose(
        res["prefittime"], res["prefitphz"] / 173.6879491745311270
    )
    assert np.all((res["orbitphz"] >= 0) & (res["orbitphz"] < 1))
    assert "ddm" not in res


def test_file_roundtrip(datadir, tmp_path):
    writeresiduals(readresiduals(datadir / "resid2.tmp"), tmp_path / "r.tmp")
    assert filecmp.cmp(datadir / "resid2.tmp", tmp_path / "r.tmp", False)


def test_missing_column(datadir, tmp_path):
    res = readresiduals(datadir / "resid2.tmp")
    del res["prefitphz"]
    with pytest.raises(ValueError, match="prefitphz"):
        writeresiduals(res, tmp_path / "r.tmp")
    assert not (tmp_path / "r.tmp").exists()
