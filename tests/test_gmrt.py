"""Tests for priwo.gmrt.readgmrtahdr/writegmrtahdr."""

import random

import pytest

from priwo.gmrt import readgmrtahdr, writegmrtahdr


@pytest.fixture
def text(datadir):
    return (datadir / "test_gmrt.ahdr").read_bytes().decode()


def read(tmp_path, text):
    path = tmp_path / "in.ahdr"
    path.write_bytes(text.encode())
    return readgmrtahdr(path)


def write(tmp_path, meta):
    path = tmp_path / "out.ahdr"
    writegmrtahdr(meta, path)
    return path.read_bytes().decode()


@pytest.mark.parametrize(
    ("old", "new"),
    [
        ("", ""),
        ("= 48828.125", "= -48828.125"),
        ("= F240114A Campaign\n", "= F240114A Campaign \n"),
        # The stated bandwidth is not channels x channel width.
        ("= 200.000000", "= 199.500000"),
        ("Host ID  ", "Beam ID                    = 2\nHost ID  "),
        (
            "PFB                        = OFF ",
            "PFB                        = ON ",
        ),
        ("taps         = NA", "taps         = 4"),
        ("DM            = 0.000000", "DM            = NA"),
        ("Observer                   = Ujjwal Panda\n", ""),
    ],
)
def test_roundtrip(tmp_path, text, old, new):
    changed = text.replace(old, new) if old else text
    assert changed != text or not old
    assert write(tmp_path, read(tmp_path, changed)) == changed


def test_units(tmp_path, text):
    meta = read(tmp_path, text)
    assert meta["f0"] == meta["fl"] == 550.0
    assert meta["bw"] == 200.0
    assert meta["dt"] == 655.36 * 1e-6
    assert meta["pfb"] is False
    assert meta["pfbtaps"] is None


def test_numbers_keep_their_digits(tmp_path, text):
    rng = random.Random(0)
    for _ in range(3000):
        f0 = f"{rng.uniform(1e8, 1.5e9):.6f}"
        df = f"{rng.choice([-1, 1]) * rng.uniform(1e3, 1e6):.6f}"
        dt = f"{rng.uniform(1, 1e5):.2f}"
        changed = text.replace("550000000.000000", f0)
        changed = changed.replace("48828.125000", df).replace("655.36", dt)
        assert write(tmp_path, read(tmp_path, changed)) == changed


@pytest.mark.parametrize(
    "key", ["f0", "df", "nf", "dt", "nbits", "istdate", "isttime"]
)
def test_missing_key(tmp_path, text, key):
    meta = read(tmp_path, text)
    del meta[key]
    with pytest.raises(ValueError, match=f'"{key}"'):
        write(tmp_path, meta)
    assert not (tmp_path / "out.ahdr").exists()


@pytest.mark.parametrize(
    ("change", "error"),
    [
        ({"gtactitle": "a = b"}, ValueError),
        ({"f0": 600.0}, ValueError),
        ({"pfb": "OFF"}, TypeError),
        ({"walsh": 1}, TypeError),
        ({"beamid": None}, TypeError),
    ],
)
def test_invalid_values(tmp_path, text, change, error):
    with pytest.raises(error):
        write(tmp_path, {**read(tmp_path, text), **change})
    assert not (tmp_path / "out.ahdr").exists()
