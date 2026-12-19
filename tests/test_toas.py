"""Tests for priwo.timing.toas."""

import pytest

from priwo.timing import readtoas, writetoas

FILES = {
    "toas_tempo2.tim": ("tempo2", 12),
    "toas_princeton.tim": ("princeton", 62),
    "toas_parkes.tim": ("parkes", 5163),
    "toas_itoa.tim": ("itoa", 62),
}


def _toa_lines(path):
    skip = ("C ", "#", "MODE", "FORMAT", "JUMP", "INCLUDE")
    return [
        line.rstrip()
        for line in path.read_text().splitlines()
        if line.strip() and not line.startswith(skip)
    ]


@pytest.mark.parametrize("name", FILES)
def test_read(datadir, name):
    fmt, count = FILES[name]
    toas = readtoas(datadir / name)
    assert len(toas) == count
    assert {toa["format"] for toa in toas} == {fmt}
    assert readtoas(datadir / name, fmt) == toas


@pytest.mark.parametrize("name", FILES)
def test_roundtrip(datadir, tmp_path, name):
    toas = readtoas(datadir / name)
    writetoas(toas, tmp_path / name)
    assert readtoas(tmp_path / name) == toas
    # Every TOA line comes back as it was, apart from trailing spaces.
    assert _toa_lines(tmp_path / name) == _toa_lines(datadir / name)


def test_precision(datadir):
    toa = readtoas(datadir / "toas_tempo2.tim")[0]
    assert toa["toamjdi"] == 53393
    assert toa["toamjdf"] == 0.561383615118386
    assert toa["flags"]["fe"] == "L-wide"
    assert list(toa["flags"])[:3] == ["fe", "be", "f"]


def test_convert_format(datadir, tmp_path):
    toas = readtoas(datadir / "toas_princeton.tim")
    writetoas(toas, tmp_path / "x.tim", "tempo2")
    back = readtoas(tmp_path / "x.tim")
    assert [t["toamjdf"] for t in back] == [t["toamjdf"] for t in toas]


def test_mixing_rejected(datadir, tmp_path):
    toas = readtoas(datadir / "toas_princeton.tim")
    toas[0] = {**toas[0], "format": "tempo2", "name": "x"}
    with pytest.raises(ValueError, match="MIX"):
        writetoas(toas, tmp_path / "x.tim")
    assert not (tmp_path / "x.tim").exists()


def test_unrecognised_line(datadir, tmp_path):
    lines = (datadir / "toas_itoa.tim").read_text().splitlines()
    lines[3] = "this is not a toa"
    (tmp_path / "x.tim").write_text("\n".join(lines) + "\n")
    with pytest.raises(ValueError, match="RECOGNISE"):
        readtoas(tmp_path / "x.tim")


def test_odd_flags(datadir, tmp_path):
    text = (datadir / "toas_tempo2.tim").read_text()
    (tmp_path / "x.tim").write_text(text.replace("-to -0.839e-6", "-to", 1))
    with pytest.raises(ValueError, match="PAIRS"):
        readtoas(tmp_path / "x.tim")
