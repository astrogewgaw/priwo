"""Tests for priwo.sigproc.hdr."""

import struct

import pytest

from priwo import readhdr, writehdr

FILES = [
    "test.fil",
    "test_1bit.fil",
    "test_2bit.fil",
    "test_4bit.fil",
    "test_8bit.fil",
    "test_16bit.fil",
    "test_32bit.fil",
    "test.tim",
    "test_f32.tim",
    "test_i8.tim",
    "test_ui8.tim",
]


@pytest.mark.parametrize("name", FILES)
def test_roundtrip(datadir, tmp_path, name):
    meta = readhdr(datadir / name)
    out = tmp_path / "out.hdr"
    writehdr(meta, out)
    original = (datadir / name).read_bytes()[: meta["size"]]
    assert out.read_bytes() == original
    assert readhdr(out) == meta


def test_values(datadir):
    meta = readhdr(datadir / "test_2bit.fil")
    assert meta["nchans"] == 832
    assert meta["nbits"] == 2
    assert meta["endian"] == "little"
    assert meta["size"] == 351
    assert meta["rahms"] == "5h34m31.9000000000s"
    assert meta["decdms"] == "22d0m52.0000000000s"
    assert isinstance(meta["nchans"], int)


def test_big_endian(datadir, tmp_path):
    meta = readhdr(datadir / "test_8bit.fil")
    out = tmp_path / "big.hdr"
    writehdr({**meta, "endian": "big"}, out)
    big = readhdr(out)
    assert big["endian"] == "big"
    assert {k: v for k, v in big.items() if k != "endian"} == {
        k: v for k, v in meta.items() if k != "endian"
    }


def test_non_ascii(tmp_path):
    out = tmp_path / "x.hdr"
    writehdr({"source_name": "Pulsär", "nbits": 8}, out)
    assert readhdr(out)["source_name"] == "Pulsär"


def test_unknown_key_named(tmp_path):
    out = tmp_path / "x.hdr"
    with pytest.raises(ValueError, match='"bogus"'):
        writehdr({"bogus": 1}, out)
    assert not out.exists()


def test_wrong_value_type(tmp_path):
    out = tmp_path / "x.hdr"
    with pytest.raises(TypeError, match='"nchans"'):
        writehdr({"nchans": 1.5}, out)
    with pytest.raises(TypeError, match='"source_name"'):
        writehdr({"source_name": 3}, out)
    assert not out.exists()


def test_rejected_write_keeps_existing_file(datadir, tmp_path):
    out = tmp_path / "x.hdr"
    out.write_bytes(b"precious")
    with pytest.raises(ValueError):
        writehdr({"bogus": 1}, out)
    assert out.read_bytes() == b"precious"
    assert list(tmp_path.iterdir()) == [out]


def test_not_a_header(tmp_path):
    bad = tmp_path / "bad.fil"
    bad.write_bytes(b"\x00" * 64)
    with pytest.raises(ValueError, match="NOT A VALID SIGPROC HDR"):
        readhdr(bad)


def test_truncated(datadir, tmp_path):
    bad = tmp_path / "bad.fil"
    bad.write_bytes((datadir / "test.fil").read_bytes()[:100])
    with pytest.raises(ValueError, match="UNEXPECTED END OF SIGPROC HDR"):
        readhdr(bad)


def test_unknown_key_in_file(tmp_path):
    def s(text):
        return struct.pack("<i", len(text)) + text.encode()

    bad = tmp_path / "bad.fil"
    bad.write_bytes(s("HEADER_START") + s("bogus") + s("HEADER_END"))
    with pytest.raises(ValueError, match='"bogus"'):
        readhdr(bad)


def test_file_object_rejected(datadir):
    with open(datadir / "test.fil", "rb") as f, pytest.raises(TypeError):
        readhdr(f)


def test_missing_file(tmp_path):
    with pytest.raises(FileNotFoundError):
        readhdr(tmp_path / "nope.fil")


def test_str_path(datadir, tmp_path):
    meta = readhdr(str(datadir / "test.fil"))
    writehdr(meta, str(tmp_path / "x.hdr"))
    assert readhdr(tmp_path / "x.hdr") == meta
