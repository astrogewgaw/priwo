"""Tests for priwo.timing.readtoas/writetoas."""

import filecmp

import pytest

from priwo.timing import readtoas, writetoas

FILES = {
    "toas_tempo2.tim": ("tempo2", 12),
    "toas_princeton.tim": ("princeton", 62),
    "toas_parkes.tim": ("parkes", 5163),
    "toas_itoa.tim": ("itoa", 62),
}


def _toas(entries):
    return [entry for entry in entries if entry["kind"] == "toa"]


@pytest.mark.parametrize("name", FILES)
def test_read(datadir, name):
    fmt, count = FILES[name]
    toas = _toas(readtoas(datadir / name))
    assert len(toas) == count
    assert {toa["format"] for toa in toas} == {fmt}


@pytest.mark.parametrize("name", FILES)
def test_roundtrip(datadir, tmp_path, name):
    writetoas(readtoas(datadir / name), tmp_path / name)
    assert filecmp.cmp(datadir / name, tmp_path / name, shallow=False)


def test_other_lines(datadir):
    entries = readtoas(datadir / "toas_tempo2.tim")
    kinds = [entry["kind"] for entry in entries[:8]]
    assert kinds[:4] == ["comment"] * 4
    assert entries[4] == {"kind": "command", "text": "MODE 1", "eol": "\n"}
    assert entries[5]["text"] == "FORMAT 1"
    princeton = readtoas(datadir / "toas_princeton.tim")
    assert princeton[0]["kind"] == "command"
    assert princeton[0]["eol"] == "\r\n"


def test_values(datadir):
    toa = _toas(readtoas(datadir / "toas_tempo2.tim"))[0]
    assert toa["toamjdi"] == 53393
    assert toa["toamjdf"] == 0.561383615118386
    assert toa["decimals"] == 15
    assert toa["toaerr"] == 0.178
    assert toa["obs"] == "ao"
    assert toa["flags"]["fe"] == "L-wide"
    assert list(toa["flags"])[:3] == ["fe", "be", "f"]
    parkes = _toas(readtoas(datadir / "toas_parkes.tim"))[0]
    assert parkes["phase"] == 0.0
    assert parkes["dm"] is None


def test_edit_reformats_only_that_line(datadir, tmp_path):
    entries = readtoas(datadir / "toas_princeton.tim")
    toas = _toas(entries)
    toas[0]["toaerr"] = 1.5
    writetoas(entries, tmp_path / "x.tim")
    before = (datadir / "toas_princeton.tim").read_bytes().split(b"\r\n")
    after = (tmp_path / "x.tim").read_bytes().split(b"\r\n")
    changed = [
        i for i, (a, b) in enumerate(zip(before, after, strict=True)) if a != b
    ]
    assert changed == [1]
    assert _toas(readtoas(tmp_path / "x.tim"))[0]["toaerr"] == 1.5


def test_convert_format(datadir, tmp_path):
    entries = readtoas(datadir / "toas_itoa.tim")
    writetoas(entries, tmp_path / "x.tim", "tempo2")
    back = _toas(readtoas(tmp_path / "x.tim"))
    assert {toa["format"] for toa in back} == {"tempo2"}
    assert [t["toamjdf"] for t in back] == [
        t["toamjdf"] for t in _toas(entries)
    ]


def test_field_too_wide(datadir, tmp_path):
    entries = readtoas(datadir / "toas_princeton.tim")
    _toas(entries)[0]["obs"] = "ao"
    with pytest.raises(ValueError, match="WIDER"):
        writetoas(entries, tmp_path / "x.tim")
    assert not (tmp_path / "x.tim").exists()


def test_unrecognised_line(datadir, tmp_path):
    lines = (datadir / "toas_itoa.tim").read_text().splitlines()
    lines[3] = "this is not a toa"
    (tmp_path / "x.tim").write_text("\n".join(lines) + "\n")
    with pytest.raises(ValueError, match="RECOGNISE"):
        readtoas(tmp_path / "x.tim")
