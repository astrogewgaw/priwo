"""Tests for priwo.presto.readinf/writeinf."""

import filecmp

import pytest

from priwo import readinf, writeinf

FILES = ["test.inf", "test_radio.inf", "test_radio_breaks.inf", "test_xray.inf"]
# test.inf has one extra trailing blank line and test_xray.inf uses the
# pre-2014 labels, so these two come back cleaned up rather than identical.
IDENTICAL = ["test_radio.inf", "test_radio_breaks.inf"]


@pytest.mark.parametrize("name", FILES)
def test_reread(datadir, tmp_path, name):
    meta = readinf(datadir / name)
    writeinf(meta, tmp_path / name)
    assert readinf(tmp_path / name) == meta


@pytest.mark.parametrize("name", IDENTICAL)
def test_roundtrip(datadir, tmp_path, name):
    writeinf(readinf(datadir / name), tmp_path / name)
    assert filecmp.cmp(datadir / name, tmp_path / name, shallow=False)


def test_xray_labels(datadir, tmp_path):
    meta = readinf(datadir / "test_xray.inf")
    assert meta["barycentered"] is True
    writeinf(meta, tmp_path / "x.inf")
    assert "(1 yes, 0 no)" in (tmp_path / "x.inf").read_text()


def test_epoch_precision(datadir):
    meta = readinf(datadir / "test.inf")
    assert meta["mjdi"] == 59313
    assert meta["mjdf"] == 0.309837974340741


def test_onoffs(datadir):
    meta = readinf(datadir / "test_radio_breaks.inf")
    assert meta["breaks"] is True
    assert meta["onoffs"] == [[0, 14], [15, 15]]


def test_missing_key(datadir, tmp_path):
    meta = readinf(datadir / "test_radio.inf")
    del meta["dm"]
    with pytest.raises(ValueError, match="'dm'"):
        writeinf(meta, tmp_path / "x.inf")
    assert not (tmp_path / "x.inf").exists()


def test_unknown_label(datadir, tmp_path):
    text = (datadir / "test_radio.inf").read_text()
    (tmp_path / "x.inf").write_text(
        text.replace("Beam diameter", "Beam radius")
    )
    with pytest.raises(ValueError, match="UNKNOWN KEY"):
        readinf(tmp_path / "x.inf")
