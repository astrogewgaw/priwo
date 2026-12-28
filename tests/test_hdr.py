"""Tests for priwo.sigproc.hdr."""

import os
import sys
from pathlib import Path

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


def test_rejected_write_keeps_existing_file(datadir, tmp_path):
    meta = readhdr(datadir / "test.fil")
    out = tmp_path / "x.hdr"
    writehdr(meta, out)
    before = out.read_bytes()
    with pytest.raises(ValueError, match='"bogus"'):
        writehdr({**meta, "bogus": 1}, out)
    assert out.read_bytes() == before
    assert list(tmp_path.iterdir()) == [out]


def test_truncated(datadir, tmp_path):
    bad = tmp_path / "bad.fil"
    bad.write_bytes((datadir / "test.fil").read_bytes()[:100])
    with pytest.raises(ValueError, match="UNEXPECTED END OF SIGPROC HDR"):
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


def test_wrong_value_type(datadir, tmp_path):
    meta = readhdr(datadir / "test.fil")
    with pytest.raises(TypeError, match='"nchans"'):
        writehdr({**meta, "nchans": 1.5}, tmp_path / "x.hdr")
    with pytest.raises(TypeError, match='"source_name"'):
        writehdr({**meta, "source_name": 3}, tmp_path / "x.hdr")
    assert not (tmp_path / "x.hdr").exists()


def test_unknown_key_in_file(datadir, tmp_path):
    raw = (datadir / "test.fil").read_bytes()
    bad = tmp_path / "bad.fil"
    bad.write_bytes(raw.replace(b"source_name", b"bogus_names"))
    with pytest.raises(ValueError, match='"bogus_names"'):
        readhdr(bad)


@pytest.mark.skipif(sys.platform == "win32", reason="symlinks need privileges")
def test_write_follows_symlink(datadir, tmp_path):
    meta = readhdr(datadir / "test.fil")
    (tmp_path / "disk").mkdir()
    link = tmp_path / "x.hdr"
    link.symlink_to(Path("disk") / "real.hdr")
    writehdr(meta, link)
    assert link.is_symlink()
    assert readhdr(tmp_path / "disk" / "real.hdr") == meta


@pytest.mark.skipif(sys.platform == "win32", reason="POSIX modes")
def test_write_keeps_mode(datadir, tmp_path):
    meta = readhdr(datadir / "test.fil")
    path = tmp_path / "x.hdr"
    writehdr(meta, path)
    path.chmod(0o640)
    writehdr(meta, path)
    assert path.stat().st_mode & 0o777 == 0o640


def test_read_only_file_not_replaced(datadir, tmp_path):
    path = tmp_path / "x.hdr"
    path.write_bytes(b"keep")
    path.chmod(0o444)
    if os.access(path, os.W_OK):
        pytest.skip("this user may write to read-only files")
    with pytest.raises(OSError, match="CANNOT WRITE"):
        writehdr(readhdr(datadir / "test.fil"), path)
    assert path.read_bytes() == b"keep"
    assert list(tmp_path.iterdir()) == [path]
    path.chmod(0o644)


@pytest.mark.skipif(not hasattr(os, "mkfifo"), reason="no named pipes")
def test_write_to_pipe(datadir, tmp_path):
    path = tmp_path / "pipe"
    os.mkfifo(path)
    reader = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
    try:
        writehdr(readhdr(datadir / "test.fil"), path)
        assert b"HEADER_END" in os.read(reader, 65536)
    finally:
        os.close(reader)
    assert path.is_fifo()


def test_names(datadir, tmp_path):
    meta = readhdr(datadir / "test_2bit.fil")
    assert (meta["telescope_name"], meta["machine_name"]) == ("Parkes", "FAKE")

    out = tmp_path / "x.hdr"
    writehdr({**meta, "telescope_id": 7, "machine_id": 999}, out)
    back = readhdr(out)
    assert (back["telescope_name"], back["machine_name"]) == ("GMRT", "Unknown")

    del meta["telescope_id"]
    writehdr(meta, out)
    assert "telescope_name" not in readhdr(out)
