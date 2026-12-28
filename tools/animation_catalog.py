"""Generate src/anim_catalog.inc from GTA SA and an 'id library name' SA-MP dump.

Python 3.10+. Reads only directory entries, names and skeleton headers. Keyframes
are skipped. The public table contains identifiers and categories only.
"""

import argparse
from collections import Counter
from pathlib import Path
import re
import struct


def require(condition, message):
    if not condition:
        raise ValueError(message)


def identifier(text):
    require(re.fullmatch(r"[A-Za-z0-9_-]+", text), "Invalid animation identifier")
    return text


def string(data):
    return data.partition(b"\0")[0].decode("ascii")


def read(stream, fmt):
    layout = struct.Struct("<" + fmt)
    return layout.unpack(stream.read(layout.size))


def images(path):
    with path.open("rb") as stream:
        magic, count = read(stream, "4sI")
        require(magic == b"VER2" and count <= path.stat().st_size // 32, "Invalid IMG")
        directory = [read(stream, "IHH24s") for _ in range(count)]
        for offset, sectors, packed, raw in directory:
            filename = string(raw).upper()
            if filename.endswith(".IFP"):
                stream.seek(offset * 2048)
                yield from block(stream, (packed or sectors) * 2048, filename[:-4])


def anp3(stream):
    raw, count = read(stream, "24sI")
    library = identifier(string(raw)).upper()
    for _ in range(count):
        raw, tracks, data_size, _flags = read(stream, "24sIII")
        end = stream.tell() + 36 * tracks + data_size
        bones = set()
        for _ in range(tracks):
            node, fmt, frames, _tag = read(stream, "24sIII")
            bones.add(string(node).strip().upper())
            require(1 <= fmt <= 4, "Unknown ANP3 keyframe type")
            stream.seek(frames * (20, 32, 10, 16)[fmt - 1], 1)
        require(stream.tell() == end, "Invalid ANP3 track size")
        # A partial ped track can animate just the face, phone arm or weapon arm.
        # Match whole bone names to exclude e.g. PARA_HARNESS_SPINE and GHANDS.
        human = bool(bones & {"PELVIS", "SPINE", "SPINE1", "SPINE 1", "SPINE 2",
                              "NORMAL SPINE", "NECK", "JAW", "R UPPERARM"})
        yield library, identifier(string(raw)), human


def chunk(stream, expected):
    label, size = read(stream, "4sI")
    require(label == expected, "Invalid ANPK chunk")
    return stream.tell() + ((size + 3) & ~3)


def anpk(stream):
    end = chunk(stream, b"INFO")
    count, = read(stream, "I")
    library = identifier(string(stream.read(end - stream.tell()))).upper()
    for _ in range(count):
        end = chunk(stream, b"NAME")
        name = identifier(string(stream.read(end - stream.tell())))
        end = chunk(stream, b"DGAN")
        info_end = chunk(stream, b"INFO")
        tracks, = read(stream, "I")
        stream.seek(info_end)
        tags = set()
        for _ in range(tracks):
            track_end = chunk(stream, b"CPAN")
            header_end = chunk(stream, b"ANIM")
            if header_end - stream.tell() == 44:
                tag, = read(stream, "40xI")
                tags.add(tag)
            stream.seek(track_end)
        require(stream.tell() == end, "Invalid ANPK track size")
        # Diagnostic only. A complete set of body tags doesn't imply playability.
        yield library, name, {1, 2, 3, 4, 5, 22, 32, 41, 51} <= tags


def block(stream, size, filename):
    magic, length = read(stream, "4sI")
    end = stream.tell() + length
    require(length + 8 <= size and magic in (b"ANP3", b"ANPK"), "Invalid IFP")
    reader = anp3 if magic == b"ANP3" else anpk
    for library, name, human in reader(stream):
        require(library == filename, "IFP library does not match filename")
        yield library, name, human
    require(stream.tell() == end, "Invalid IFP length")


def index(entries):
    result = {}
    for library, name, human in entries:
        key = library, name.upper()
        require(key not in result, f"Duplicate {key}")
        result[key] = name, human
    return result


def catalog(game, ids):
    anim = game / "anim"
    ped = anim / "ped.ifp"
    with ped.open("rb") as stream:
        base = index(block(stream, ped.stat().st_size, "PED"))
    # anim.img already contains the character libraries from gta3.img.
    base.update(index(images(anim / "anim.img")))
    require(len(base) == 1851, "Expected 1851 base identifiers")
    base["SAMP", "FISHINGIDLE"] = "FishingIdle", True
    rows = []
    for line in ids.read_text(encoding="utf-8-sig").splitlines():
        if not line.strip():
            continue
        number, library, name = line.split()
        library = identifier(library).upper()
        key = library, identifier(name).upper()
        require(key in base, f"Unknown or duplicate SA-MP pair {key}")
        _, human = base.pop(key)
        rows.append((int(number), library, name, "person" if human else "object"))
    rows.sort()
    require([r[0] for r in rows] == list(range(1, 1813)), "Expected SA-MP IDs 1..1812")
    require(Counter(lib for lib, _ in base) == {"BLOWJOBZ": 18, "SNM": 22},
            "Unexpected additional libraries")
    for number, ((lib, _), (name, human)) in enumerate(sorted(base.items()), 2001):
        rows.append((number, lib, name, "adult" if human else "object"))

    cuts = index(images(anim / "cuts.img"))
    require(len(cuts) == 974, "Expected 974 cinematic identifiers")
    for number, ((lib, _), (name, _human)) in enumerate(sorted(cuts.items()), 3001):
        rows.append((number, lib, name, "cinematic"))
    print("Cinematics with body tags:", sum(human for _, human in cuts.values()))
    print("Rows:", len(rows), dict(Counter(r[3] for r in rows)))
    return "".join(f'{{{i}, "{lib}", "{name}", Kind::{kind}}},\n'
                   for i, lib, name, kind in rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="GTA SA directory")
    parser.add_argument("ids", type=Path, help="SA-MP ID dump")
    parser.add_argument("-o", "--output", type=Path,
                        default=Path(__file__).resolve().parents[1] / "src/anim_catalog.inc")
    parser.add_argument("--check", action="store_true", help="Compare without writing")
    args = parser.parse_args()
    try:
        text = catalog(args.game, args.ids)
        if args.check:
            require(args.output.read_text(encoding="ascii") == text, "Catalog is out of date")
        else:
            args.output.write_text(text, encoding="ascii", newline="\n")
    except (OSError, ValueError, struct.error) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
