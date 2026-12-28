"""Tests for priwo.presto.bpf."""

import filecmp

import pytest

from priwo import readbpf, writebpf


def test_roundtrip(datadir, tmp_path):
    meta, data = readbpf(datadir / "test.bestprof")
    out = tmp_path / "x.bestprof"
    writebpf(meta, data, out)
    assert filecmp.cmp(datadir / "test.bestprof", out, shallow=False)


def test_values(datadir):
    meta, data = readbpf(datadir / "test.bestprof")
    assert meta["nbins"] == 128 and isinstance(meta["nbins"], int)
    assert meta["nsamp"] == 263664000 and isinstance(meta["nsamp"], int)
    assert meta["prob"] == 0.0
    assert meta["sigma"] == 112.9
    assert meta["tepochi"] == 58679
    assert meta["bepoch"] is None
    assert meta["ptopo_err"] == 5.16e-08
    assert data.shape == (128,)


def test_unknown_key_kept(datadir, tmp_path):
    text = (datadir / "test.bestprof").read_text()
    (tmp_path / "in.bestprof").write_text(
        text.replace("# Telescope ", "# Telescopy ")
    )
    meta, data = readbpf(tmp_path / "in.bestprof")
    assert ("Telescopy", "=", "GMRT") in meta["header"]
    writebpf(meta, data, tmp_path / "out.bestprof")
    assert filecmp.cmp(tmp_path / "in.bestprof", tmp_path / "out.bestprof")


def test_edit_reformats_only_that_entry(datadir, tmp_path):
    meta, data = readbpf(datadir / "test.bestprof")
    meta["dm"] = 30.0
    writebpf(meta, data, tmp_path / "x.bestprof")
    before = (datadir / "test.bestprof").read_text().splitlines()
    after = (tmp_path / "x.bestprof").read_text().splitlines()
    changed = [b for a, b in zip(before, after, strict=True) if a != b]
    assert changed == ["# Best DM          =  30.000"]


def test_crlf(datadir, tmp_path):
    text = (datadir / "test.bestprof").read_bytes().replace(b"\n", b"\r\n")
    (tmp_path / "in.bestprof").write_bytes(text)
    meta, data = readbpf(tmp_path / "in.bestprof")
    assert meta["crlf"] is True
    writebpf(meta, data, tmp_path / "out.bestprof")
    assert (tmp_path / "out.bestprof").read_bytes() == text


def test_wrong_profile_length_rejected(datadir, tmp_path):
    lines = (datadir / "test.bestprof").read_text().splitlines(True)
    (tmp_path / "in.bestprof").write_text("".join(lines[:-1]))
    with pytest.raises(ValueError, match="127 BINS, EXPECTED 128"):
        readbpf(tmp_path / "in.bestprof")
    meta, data = readbpf(datadir / "test.bestprof")
    with pytest.raises(ValueError, match="127 BINS, EXPECTED 128"):
        writebpf(meta, data[:-1], tmp_path / "out.bestprof")


def test_bad_value_rejected(datadir, tmp_path):
    lines = (datadir / "test.bestprof").read_text().splitlines()
    lines = [
        "# Reduced chi-sqr  =  junk" if "chi-sqr" in line else line
        for line in lines
    ]
    (tmp_path / "in.bestprof").write_text("\n".join(lines))
    with pytest.raises(ValueError, match="junk"):
        readbpf(tmp_path / "in.bestprof")


@pytest.mark.parametrize("frac", [1.25, -0.25])
def test_bad_epoch_fraction_rejected(datadir, tmp_path, frac):
    meta, data = readbpf(datadir / "test.bestprof")
    with pytest.raises(ValueError, match="FRACTION"):
        writebpf({**meta, "tepochf": frac}, data, tmp_path / "x.bestprof")
