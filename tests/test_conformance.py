"""Conformance tests shared by the Python, C++ and Rust priwo.

Every file in tests/data has an expected-values file in tests/data/expected,
which the C++ and Rust test suites check as well. This module checks them
for the Python priwo, along with a byte-identical round-trip of each file.

To regenerate the expected values after a deliberate change, run
`python tests/test_conformance.py`, then review the diff: the expected
values are the contract between the three implementations.
"""

import hashlib
import json
import math
import sys
from pathlib import Path

import numpy as np
import pytest

import priwo
from priwo.gmrt import readgmrtahdr, writegmrtahdr
from priwo.spotlight import readspotlighthdr, writespotlighthdr
from priwo.timing import (
    readpar,
    readpolycos,
    readresiduals,
    readtoas,
    writepar,
    writepolycos,
    writeresiduals,
    writetoas,
)

DATA = Path(__file__).parent / "data"
EXPECTED = DATA / "expected"
# TOA files longer than this are summarised rather than listed in full.
MAX_LISTED_TOAS = 100


def fmt(name: str) -> str:
    """The format of a test file, from its name."""
    suffix = Path(name).suffix
    if suffix == ".tim":
        return "timing.toas" if name.startswith("toas_") else "sigproc.tim"
    if suffix == ".ahdr":
        return "gmrt.ahdr" if "gmrt" in name else "spotlight.hdr"
    return {
        ".fil": "sigproc.fil",
        ".inf": "presto.inf",
        ".dat": "presto.dat",
        ".fft": "presto.fft",
        ".pfd": "presto.pfd",
        ".bestprof": "presto.bestprof",
        ".par": "timing.par",
        ".polycos": "timing.polycos",
        ".tmp": "timing.residuals",
    }[suffix]


def array(data: np.ndarray, file_order: np.ndarray | None = None) -> dict:
    """Describes an array: dtype, shape, and its samples in file order."""
    order = data if file_order is None else file_order
    flat = np.ascontiguousarray(order).ravel()
    little = flat.astype(flat.dtype.newbyteorder("<"))
    first = flat[:4]
    if np.iscomplexobj(first):
        first = np.column_stack([first.real, first.imag]).ravel()
    return {
        "dtype": str(data.dtype),
        "shape": list(data.shape),
        "sha256": hashlib.sha256(little.tobytes()).hexdigest(),
        "first": first.tolist(),
    }


def total(values) -> float:
    """The sum of `values`, added in order, as every implementation does."""
    out = 0.0
    for value in values:
        out += float(value)
    return out


def sigproc(path: Path) -> dict:
    """SIGPROC: the header fields as read, and the data in file order."""
    if fmt(path.name) == "sigproc.fil":
        meta, data = priwo.readfil(path)
        order = data.T if data.ndim == 2 else data.transpose(2, 0, 1)
    else:
        meta, data = priwo.readtim(path)
        order = data
    derived = {"telescope_name", "machine_name"}
    derived |= {"rahms", "rarad", "radeg", "decdms", "decrad", "decdeg"}
    header = {k: v for k, v in meta.items() if k not in derived}
    return {"header": header, "data": array(data, order)}


def inf(path: Path) -> dict:
    meta = priwo.readinf(path)
    return {k: v for k, v in meta.items() if k not in {"mjd", "breaks"}}


def series(path: Path) -> dict:
    read = priwo.readdat if path.suffix == ".dat" else priwo.readfft
    meta, data = read(path)
    return {"nsamples": meta["nsamples"], "data": array(data)}


def pfd(path: Path) -> dict:
    meta = priwo.readpfd(path)
    out = {}
    for key, value in meta.items():
        if key in {"nprofs", "ra_raw", "dec_raw"}:
            continue
        if isinstance(value, np.ndarray):
            out[key] = array(value)
        elif key in {"topo", "bary", "fold"}:
            keep = (
                ("power", "f", "fd", "fdd")
                if key == "fold"
                else ("power", "p", "pd", "pdd")
            )
            out[key] = {k: value[k] for k in keep}
        else:
            out[key] = value
    return out


def bestprof(path: Path) -> dict:
    meta, data = priwo.readbpf(path)
    return {
        "header": [list(entry) for entry in meta["header"]],
        "crlf": meta["crlf"],
        "profile": array(data),
    }


def par(path: Path) -> dict:
    meta = readpar(path)
    lines = []
    for line in meta["lines"]:
        if line["kind"] == "param":
            lines.append(
                {
                    k: line[k]
                    for k in (
                        "kind",
                        "name",
                        "selector",
                        "value",
                        "fit",
                        "err",
                        "extra",
                    )
                }
            )
        else:
            lines.append({"kind": line["kind"], "text": line["text"]})
    return {
        "lines": lines,
        "crlf": meta["crlf"],
        "final_newline": meta["final_newline"],
    }


TOA_KEYS = (
    "format",
    "name",
    "freq",
    "toamjdi",
    "toamjdf",
    "toaerr",
    "obs",
    "dm",
    "phase",
    "decimals",
)


def toa(entry: dict) -> dict:
    out = {k: entry[k] for k in TOA_KEYS}
    out["flags"] = [[k, v] for k, v in entry["flags"].items()]
    return out


def toas(path: Path) -> dict:
    entries = readtoas(path)
    found = [e for e in entries if e["kind"] == "toa"]
    others = [
        [i, e["kind"], e["text"]]
        for i, e in enumerate(entries)
        if e["kind"] != "toa"
    ]
    out = {
        "nlines": len(entries),
        "crlf": any(e["eol"] == "\r\n" for e in entries),
        "final_newline": entries[-1]["eol"] != "",
        "others": others,
        "ntoas": len(found),
    }
    if len(found) <= MAX_LISTED_TOAS:
        out["toas"] = [toa(e) for e in found]
    else:
        out["first"] = [toa(e) for e in found[:3]]
        out["last"] = [toa(e) for e in found[-3:]]
        out["sums"] = {
            "freq": total(e["freq"] for e in found),
            "toaerr": total(e["toaerr"] for e in found),
            "toamjdi": total(e["toamjdi"] for e in found),
            "toamjdf": total(e["toamjdf"] for e in found),
        }
    return out


POLYCO_KEYS = (
    "psr",
    "date",
    "utc",
    "tmidi",
    "tmidf",
    "dm",
    "doppler",
    "log10rms",
    "refphzi",
    "refphzf",
    "f0",
    "obs",
    "dataspan",
    "obsfreq",
    "binphz",
    "binfreq",
)


def polycos(path: Path) -> dict:
    blocks = readpolycos(path)
    return {
        "crlf": blocks[0][0]["crlf"],
        "final_newline": blocks[0][0]["final_newline"],
        "blocks": [
            {**{k: meta[k] for k in POLYCO_KEYS}, "coeffs": coeffs.tolist()}
            for meta, coeffs in blocks
        ],
    }


RESIDUAL_COLUMNS = (
    "barytoas",
    "postfitphz",
    "postfittime",
    "orbitphz",
    "baryfreq",
    "weight",
    "uncertainty",
    "prefitphz",
    "ddm",
)


def residuals(path: Path) -> dict:
    res = readresiduals(path)
    n = res["ntoas"]
    columns = {k: res.get(k, np.zeros(n)) for k in RESIDUAL_COLUMNS}
    return {
        "endian": res["endian"],
        "markersize": res["markersize"],
        "ntoas": n,
        "first": {k: float(v[0]) for k, v in columns.items()},
        "sums": {k: total(v) for k, v in columns.items()},
    }


DESCRIBE = {
    "gmrt.ahdr": readgmrtahdr,
    "spotlight.hdr": readspotlighthdr,
    "sigproc.fil": sigproc,
    "sigproc.tim": sigproc,
    "presto.inf": inf,
    "presto.dat": series,
    "presto.fft": series,
    "presto.pfd": pfd,
    "presto.bestprof": bestprof,
    "timing.par": par,
    "timing.toas": toas,
    "timing.polycos": polycos,
    "timing.residuals": residuals,
}


def describe(path: Path) -> dict:
    """The expected-values record for one test file."""
    kind = fmt(path.name)
    return {
        "file": path.name,
        "format": kind,
        "roundtrip": "bytes",
        "values": DESCRIBE[kind](path),
    }


def rewrite(path: Path, out: Path) -> None:
    """Reads a test file and writes it back with priwo."""
    kind = fmt(path.name)
    if kind == "sigproc.fil":
        priwo.writefil(*priwo.readfil(path), out)
    elif kind == "sigproc.tim":
        priwo.writetim(*priwo.readtim(path), out)
    elif kind == "presto.inf":
        priwo.writeinf(priwo.readinf(path), out)
    elif kind in {"presto.dat", "presto.fft"}:
        read, write = (
            (priwo.readdat, priwo.writedat)
            if kind == "presto.dat"
            else (priwo.readfft, priwo.writefft)
        )
        write(*read(path), out)
    elif kind == "presto.pfd":
        priwo.writepfd(priwo.readpfd(path), out)
    elif kind == "presto.bestprof":
        priwo.writebpf(*priwo.readbpf(path), out)
    elif kind == "timing.par":
        writepar(readpar(path), out)
    elif kind == "timing.toas":
        writetoas(readtoas(path), out)
    elif kind == "timing.polycos":
        writepolycos(readpolycos(path), out)
    elif kind == "timing.residuals":
        writeresiduals(readresiduals(path), out)
    elif kind == "gmrt.ahdr":
        writegmrtahdr(readgmrtahdr(path), out)
    elif kind == "spotlight.hdr":
        writespotlighthdr(readspotlighthdr(path), out)


def same(a, b, where="") -> None:
    """Asserts that two JSON-like values match exactly (NaN equals NaN)."""
    if isinstance(a, dict):
        assert isinstance(b, dict) and list(a) == list(b), (where, a, b)
        for key in a:
            same(a[key], b[key], f"{where}.{key}")
    elif isinstance(a, list):
        assert isinstance(b, list) and len(a) == len(b), (where, a, b)
        for i, (x, y) in enumerate(zip(a, b, strict=True)):
            same(x, y, f"{where}[{i}]")
    elif isinstance(a, float) and isinstance(b, float):
        assert a == b or (math.isnan(a) and math.isnan(b)), (where, a, b)
    else:
        assert type(a) is type(b) and a == b, (where, a, b)


def files() -> list[str]:
    return sorted(p.name for p in DATA.iterdir() if p.is_file())


@pytest.mark.parametrize("name", files())
def test_expected_values(name):
    expected = json.loads((EXPECTED / f"{name}.json").read_text())
    actual = json.loads(json.dumps(describe(DATA / name)))
    same(expected, actual, name)


@pytest.mark.parametrize("name", files())
def test_byte_identical_roundtrip(name, tmp_path):
    out = tmp_path / name
    rewrite(DATA / name, out)
    assert out.read_bytes() == (DATA / name).read_bytes()


def test_every_file_has_expected_values():
    expected = sorted(p.name.removesuffix(".json") for p in EXPECTED.iterdir())
    assert expected == files()


if __name__ == "__main__":
    for name in files():
        record = describe(DATA / name)
        text = json.dumps(record, indent=1, ensure_ascii=False) + "\n"
        (EXPECTED / f"{name}.json").write_text(text)
        print(f"wrote {name}.json", file=sys.stderr)
