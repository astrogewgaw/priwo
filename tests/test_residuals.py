"""Tests for priwo.timing.residuals (no TEMPO output in tests/data)."""

import struct

import numpy as np
import pytest

from priwo.timing import readresiduals, writeresiduals


def _residuals(n=10, endian="little"):
    rng = np.random.default_rng(3)
    phz = rng.random(n) - 0.5
    return {
        "endian": endian,
        "barytoas": 55000 + rng.random(n),
        "postfitphz": phz,
        "postfittime": phz * 0.005,
        "uncertainty": rng.random(n) * 1e-6,
        "prefitphz": rng.random(n),
    }


@pytest.mark.parametrize("endian", ["little", "big"])
def test_roundtrip(tmp_path, endian):
    res = _residuals(endian=endian)
    writeresiduals(res, tmp_path / "r.tmp")
    back = readresiduals(tmp_path / "r.tmp")
    assert back["endian"] == endian
    assert back["ntoas"] == 10
    for key in ["barytoas", "postfitphz", "postfittime", "prefitphz"]:
        np.testing.assert_array_equal(back[key], res[key])
    np.testing.assert_allclose(back["uncertainty"], res["uncertainty"])
    np.testing.assert_allclose(back["prefittime"], res["prefitphz"] * 0.005)
    assert "weight" not in back


def test_record_layout(tmp_path):
    writeresiduals(_residuals(n=1), tmp_path / "r.tmp")
    raw = (tmp_path / "r.tmp").read_bytes()
    assert len(raw) == 80
    assert struct.unpack("<i", raw[:4])[0] == 72
    assert struct.unpack("<i", raw[-4:])[0] == 72


def test_zero_postfit_phase(tmp_path):
    res = _residuals()
    res["postfitphz"][0] = 0.0
    res["postfittime"][0] = 0.0
    writeresiduals(res, tmp_path / "r.tmp")
    back = readresiduals(tmp_path / "r.tmp")
    assert np.all(np.isfinite(back["prefittime"]))


def test_eight_byte_markers(tmp_path):
    values = np.arange(9, dtype="<f8").tobytes()
    marker = struct.pack("<q", 72)
    (tmp_path / "r.tmp").write_bytes((marker + values + marker) * 2)
    back = readresiduals(tmp_path / "r.tmp")
    assert back["ntoas"] == 2
    assert back["barytoas"].tolist() == [0.0, 0.0]


def test_not_residuals(tmp_path):
    (tmp_path / "r.tmp").write_bytes(b"\x01" * 100)
    with pytest.raises(ValueError):
        readresiduals(tmp_path / "r.tmp")


def test_missing_column(tmp_path):
    res = _residuals()
    del res["prefitphz"]
    with pytest.raises(ValueError, match="prefitphz"):
        writeresiduals(res, tmp_path / "r.tmp")
    assert not (tmp_path / "r.tmp").exists()
