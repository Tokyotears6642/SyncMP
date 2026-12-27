"""Generate small canonical and adversarial ZIP fixtures for packs_test.cpp."""
import hashlib
import json
import pathlib
import stat
import struct
import sys
import zipfile

folder = pathlib.Path(sys.argv[1])
folder.mkdir(parents=True, exist_ok=True)


def resource(kind, suffix=b""):
    return struct.pack("<III", kind, len(suffix), 0) + suffix


def digest(data):
    return hashlib.sha256(data).hexdigest()


def make(name, files, version="1", mutate=None, extra=None, duplicate=False):
    manifest = dict(format=1, nick="Test_Nick", name="Test", author="Test", version=version,
                    preview=None, files=[dict(path=k, size=len(v), sha256=digest(v))
                                         for k, v in sorted(files.items())])
    if mutate:
        mutate(manifest)
    text = json.dumps(manifest, separators=(",", ":")).encode()
    if duplicate:
        text = text.replace(b'"format":1', b'"format":1,"format":1')
    out = folder / (name + ".syncpack")
    with zipfile.ZipFile(out, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for path, data in {**files, "manifest.json": text}.items():
            archive.writestr(path, data)
        if extra:
            archive.writestr(*extra)
    return digest(out.read_bytes())


base = {"Skins/default.dff": resource(0x10, b"skin"),
        "Skins/default.txd": resource(0x16, b"texture")}
second = {**base, "Skins/default.dff": resource(0x10, b"updated")}
one = make("one", base)
two = make("two", second, version="2")
(folder / "hashes.txt").write_text(f"{one}\n{two}\n")
make("bad-pair", {"Skins/default.dff": base["Skins/default.dff"]})
make("bad-hash", base, mutate=lambda m: m["files"][0].update(sha256="0"*64))
make("bad-path", {**base, "Skins/../x.dff": resource(0x10)})
make("bad-duplicate", base, extra=("Skins/DEFAULT.dff", resource(0x10)))
make("bad-manifest", base, duplicate=True)
link = zipfile.ZipInfo("Vehicles/extra.txd")
link.create_system = 3
link.external_attr = (stat.S_IFLNK | 0o777) << 16
make("bad-symlink", base, extra=(link, b"some/link"))
make("bad-anchor", {**base, "Accessories/foo.dff": resource(0x10),
                    "Accessories/foo.txd": resource(0x16), "Accessories/foo.ini": b"bone=7\nexec=1"})
raw = bytearray((folder / "one.syncpack").read_bytes())
raw[14] ^= 1
(folder / "bad-crc.syncpack").write_bytes(raw)
