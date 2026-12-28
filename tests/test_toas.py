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


def _toa(**fields):
    return {
        "name": "a.ar",
        "freq": 1400.0,
        "toamjdi": 55000,
        "toamjdf": 0.25,
        "toaerr": 1.0,
        "obs": "1",
        **fields,
    }


def test_edit_keeps_small_values(tmp_path):
    path = tmp_path / "x.tim"
    path.write_text("FORMAT 1\na.ar 1400.12345678 55000.25 0.00012 ao\n")
    entries = readtoas(path)
    entries[1]["obs"] = "gbt"
    writetoas(entries, path)
    line = path.read_text().splitlines()[1]
    assert line == "a.ar 1400.12345678 55000.25 0.00012 gbt"


@pytest.mark.parametrize(
    ("fmt", "fields"),
    [
        ("itoa", {"toaerr": 1000.0}),
        ("itoa", {"dm": 1000.0}),
        ("parkes", {"toaerr": 100000.0}),
        ("parkes", {"phase": 100000.0}),
        ("princeton", {"toaerr": 1000000.0}),
        ("princeton", {"freq": 100000.0}),
        ("princeton", {"toaerr": 0.004}),
        ("tempo2", {"name": "a b"}),
        ("tempo2", {"flags": {"fe": "", "be": "x"}}),
    ],
)
def test_unwritable_value_rejected(tmp_path, fmt, fields):
    with pytest.raises(ValueError):
        writetoas([_toa(**fields)], tmp_path / "x.tim", fmt)
    assert list(tmp_path.iterdir()) == []


def test_decimals_rounded_to_fit(tmp_path):
    toa = _toa(toamjdf=0.12345678901239, decimals=15)
    writetoas([toa], tmp_path / "x.tim", "itoa")
    assert "55000.1234567890124" in (tmp_path / "x.tim").read_text()


@pytest.mark.parametrize(
    "line",
    [" " + "x" * n + " 1400.000 55000.123456789 1.0 ao" for n in range(1, 40)]
    + ["a 1400.000 55000.123456789 1.0 ao"],
)
def test_format_1_is_always_tempo2(tmp_path, line):
    path = tmp_path / "x.tim"
    path.write_text(f"FORMAT 1\nc a note\n{line}\n")
    _, comment, toa = readtoas(path)
    assert comment["kind"] == "comment"
    assert (toa["format"], toa["freq"], toa["obs"]) == ("tempo2", 1400.0, "ao")
