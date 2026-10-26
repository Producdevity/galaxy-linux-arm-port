#!/usr/bin/env python3
"""Extract the pinned game's three embedded assets from a user-supplied main.dol."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import tempfile

ROOT = Path(__file__).resolve().parents[1]
ASSETS = {
    "cStoryProgressTable": "StoryProgressTable.bcsv",
    "cGalaxyInfoTable": "GalaxyInfoTable.bcsv",
    "cErrorMessageArchive": "ErrorMessageArchive.arc",
}


def section_spans(data):
    if len(data) < 0x100:
        raise ValueError("Truncated DOL header")
    words = struct.unpack_from(">54I", data)
    spans = []
    for index in range(18):
        offset, address, size = words[index], words[18 + index], words[36 + index]
        if not size:
            continue
        if offset < 0x100 or offset + size > len(data) or address + size > 1 << 32:
            raise ValueError("DOL section is outside file or address bounds")
        for previous_offset, previous_address, previous_size in spans:
            if (offset < previous_offset + previous_size and previous_offset < offset + size) or (
                    address < previous_address + previous_size and previous_address < address + size):
                raise ValueError("Overlapping DOL sections")
        spans.append((offset, address, size))
    return spans


def extract_span(data, spans, address, size):
    if size <= 0:
        raise ValueError("Empty embedded asset")
    matches = [(offset + address - base, size) for offset, base, length in spans
               if base <= address and address + size <= base + length]
    if len(matches) != 1:
        raise ValueError("Embedded asset does not fit exactly one DOL section")
    offset, size = matches[0]
    return data[offset:offset + size]


def pinned_contract():
    lock = json.loads((ROOT / "third_party/petari.lock.json").read_text())
    if lock["region"] != "RMGE01" or lock["disc_revision"] != 0:
        raise ValueError("Embedded asset extraction supports RMGE01 revision 0")
    config = ROOT / "third_party/petari/config/RMGE01"
    configuration = (config / "config.yml").read_text()
    hashes = re.findall(r"^hash: ([0-9A-Fa-f]{40})$", configuration, re.MULTILINE)
    if len(hashes) != 1:
        raise ValueError("Pinned DOL hash is ambiguous or missing")
    symbols = (config / "symbols.txt").read_text()
    spans = {}
    for symbol, output in ASSETS.items():
        declaration = rf"^- symbol: {re.escape(symbol)}\n  binary: assets/{re.escape(output)}\n"
        if len(re.findall(declaration, configuration, re.MULTILINE)) != 1:
            raise ValueError(f"Pinned extraction mapping changed: {symbol}")
        pattern = rf"^{symbol} = \.rodata:(0x[0-9A-Fa-f]+); // .*?size:(0x[0-9A-Fa-f]+)(?: |$)"
        entries = re.findall(pattern, symbols, re.MULTILINE)
        if len(entries) != 1:
            raise ValueError(f"Pinned symbol is ambiguous or missing: {symbol}")
        spans[output] = tuple(int(value, 16) for value in entries[0])
    return hashes[0].lower(), spans


def extract(dol, output, expected_hash, symbols):
    if dol.stat().st_size > 64 * 1024 * 1024:
        raise ValueError("DOL exceeds the supported input bound")
    data = dol.read_bytes()
    if hashlib.sha1(data).hexdigest() != expected_hash:
        raise ValueError("main.dol does not match the pinned RMGE01 revision 0 hash")
    spans = section_spans(data)
    files = {name: extract_span(data, spans, *span) for name, span in symbols.items()}
    if output.is_symlink() or (output.exists() and not output.is_dir()):
        raise ValueError("Output must be a directory, not a symlink")
    for name, payload in files.items():
        if Path(name).name != name:
            raise ValueError("Embedded asset name must be a single path component")
        target = output / name
        if target.is_symlink() or (target.exists() and (not target.is_file() or target.read_bytes() != payload)):
            raise ValueError(f"Refusing to replace existing output: {name}")
    output.mkdir(parents=True, exist_ok=True)
    for name, payload in files.items():
        target = output / name
        if target.exists():
            continue
        temporary = None
        try:
            with tempfile.NamedTemporaryFile(dir=output, prefix=".embedded-", delete=False) as stream:
                temporary = Path(stream.name)
                stream.write(payload)
            # Link publishes the complete file without replacing a concurrent writer.
            os.link(temporary, target)
        finally:
            if temporary is not None:
                temporary.unlink()
    return {name: {"bytes": len(payload), "sha256": hashlib.sha256(payload).hexdigest()}
            for name, payload in files.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dol", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        expected, symbols = pinned_contract()
        print(json.dumps(extract(args.dol, args.output, expected, symbols), indent=2))
    except (OSError, ValueError) as error:
        parser.exit(1, f"Embedded asset extraction failed: {error}\n")


if __name__ == "__main__":
    main()
