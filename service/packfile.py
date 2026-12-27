"""The .syncpack format and transactional installation of trusted data."""

import io
import math
import os
import re
import shutil
import stat
import struct
import tempfile
import zipfile
import zlib
from dataclasses import dataclass
from pathlib import Path

from common import (MAX_ARCHIVE, MAX_CONTENT, MAX_FILES, MAX_PREVIEW, MAX_RESOURCE,
                    SyncError, atomic_write, file_lock, is_link, json_bytes, parse_json,
                    read_bounded, read_json, safe_dir, sha256, validate_digest,
                    validate_name, validate_nick)


CATEGORIES = {"Skins", "Vehicles", "Weapons", "Accessories"}
MANIFEST = "manifest.json"
LOCAL_META = ".syncmp.json"
ANCHOR_KEYS = {"bone", "x", "y", "z", "rx", "ry", "rz", "sx", "sy", "sz"}
NUMBER = re.compile(r"[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?")


@dataclass
class Pack:
    manifest: dict
    files: dict
    digest: str


def display_text(value, maximum):
    if (not isinstance(value, str) or not value.strip() or len(value) > maximum
            or any(ord(char) < 32 or ord(char) == 127 for char in value)):
        raise SyncError("Nombre, autor o versión inválidos.")
    return value


def resource_path(path):
    if path in {"preview.png", "preview.jpg"}:
        return
    if not isinstance(path, str) or "\\" in path:
        raise SyncError("Ruta de recurso no permitida.")
    parts = path.split("/")
    if len(parts) != 2 or parts[0] not in CATEGORIES:
        raise SyncError(f"Ruta de recurso no permitida: {path}")
    name, sep, suffix = parts[1].rpartition(".")
    if not sep or suffix not in {"dff", "txd", "ini"}:
        raise SyncError(f"Extensión no permitida: {path}")
    validate_name(name)
    if suffix == "ini" and parts[0] != "Accessories":
        raise SyncError("Solo Accessories admite archivos INI de anclaje.")


def validate_anchor(data):
    if len(data) > 4096:
        raise SyncError("INI de anclaje demasiado grande.")
    try:
        lines = data.decode("utf-8-sig").splitlines()
    except UnicodeError as exc:
        raise SyncError("INI de anclaje no válido.") from exc
    seen = set()
    for line in lines:
        line = line.strip()
        if not line or line.startswith(("#", ";")):
            continue
        if re.fullmatch(r"\[[A-Za-z0-9_-]{1,32}\]", line):
            continue
        key, sep, value = line.partition("=")
        key = key.strip().lower()
        value = value.strip()
        if (not sep or key not in ANCHOR_KEYS or key in seen
                or not NUMBER.fullmatch(value) or not math.isfinite(float(value))):
            raise SyncError("INI de anclaje admite únicamente los campos numéricos definidos.")
        seen.add(key)
    if not seen:
        raise SyncError("INI de anclaje sin campos.")


def validate_resource(path, data):
    resource_path(path)
    if not data or len(data) > MAX_RESOURCE:
        raise SyncError(f"Tamaño de recurso no válido: {path}")
    if path.startswith("preview."):
        signature = b"\x89PNG\r\n\x1a\n" if path.endswith(".png") else b"\xff\xd8"
        if len(data) > MAX_PREVIEW or not data.startswith(signature):
            raise SyncError("Vista previa PNG/JPEG no válida.")
    elif path.endswith(".ini"):
        validate_anchor(data)
    else:
        expected = 0x10 if path.endswith(".dff") else 0x16
        if len(data) < 12:
            raise SyncError(f"Cabecera RenderWare incompleta: {path}")
        kind, length, _version = struct.unpack_from("<III", data)
        if kind != expected or length > len(data) - 12:
            raise SyncError(f"Cabecera RenderWare no válida: {path}")


def validate_pairs(files):
    by_stem = {}
    for path in files:
        if path.startswith("preview."):
            continue
        stem, ext = path.rsplit(".", 1)
        by_stem.setdefault(stem.casefold(), set()).add(ext)
    if not by_stem:
        raise SyncError("El pack no contiene recursos.")
    for stem, extensions in by_stem.items():
        if extensions == {"txd"} and stem.startswith("vehicles/"):
            continue
        if not {"dff", "txd"} <= extensions:
            raise SyncError(f"Falta el par DFF/TXD: {stem}")


def make_manifest(nick, name, author, version, files, preview):
    return {
        "format": 1, "nick": validate_nick(nick),
        "name": display_text(name, 120), "author": display_text(author, 120),
        "version": display_text(version, 64), "preview": preview,
        "files": [{"path": path, "size": len(data), "sha256": sha256(data)}
                  for path, data in sorted(files.items())],
    }


def validate_manifest(manifest, files):
    required = {"format", "nick", "name", "author", "version", "preview", "files"}
    if (not isinstance(manifest, dict) or set(manifest) != required
            or type(manifest["format"]) is not int or manifest["format"] != 1):
        raise SyncError("Versión o estructura del manifiesto no admitida.")
    if manifest["preview"] not in (None, "preview.png", "preview.jpg"):
        raise SyncError("Vista previa del manifiesto no válida.")
    if {path for path in files if path.startswith("preview.")} != (
            {manifest["preview"]} if manifest["preview"] else set()):
        raise SyncError("Vista previa inconsistente.")
    if not isinstance(manifest["files"], list) or len(manifest["files"]) != len(files):
        raise SyncError("Inventario del manifiesto incompleto.")
    for entry in manifest["files"]:
        if (not isinstance(entry, dict) or set(entry) != {"path", "size", "sha256"}
                or not isinstance(entry["path"], str)
                or type(entry["size"]) is not int):
            raise SyncError("Entrada del manifiesto no válida.")
        validate_digest(entry["sha256"])
    expected = make_manifest(manifest["nick"], manifest["name"], manifest["author"],
                             manifest["version"], files, manifest["preview"])
    if sorted(manifest["files"], key=lambda item: item["path"]) != expected["files"]:
        raise SyncError("Inventario o hashes SHA-256 inconsistentes.")
    validate_pairs(files)


def verify_archive(data, expected_digest=None):
    if len(data) > MAX_ARCHIVE:
        raise SyncError("El syncpack supera el límite de 80 MiB.")
    digest = sha256(data)
    if expected_digest is not None and digest != validate_digest(expected_digest):
        raise SyncError("El hash SHA-256 del syncpack no coincide.")
    files = {}
    seen = set()
    total = 0
    try:
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            entries = archive.infolist()
            if not 1 < len(entries) <= MAX_FILES + 1:
                raise SyncError("Número de entradas del ZIP inválido.")
            for entry in entries:
                path = entry.filename
                kind = stat.S_IFMT(entry.external_attr >> 16)
                if (entry.flag_bits & 1 or entry.is_dir() or entry.orig_filename != path
                        or kind not in (0, stat.S_IFREG) or path.casefold() in seen
                        or entry.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED)
                        or entry.file_size <= 0 or entry.file_size > MAX_RESOURCE):
                    raise SyncError("Entrada ZIP no admitida.")
                seen.add(path.casefold())
                total += entry.file_size
                if total > MAX_CONTENT:
                    raise SyncError("Contenido descomprimido supera 64 MiB.")
                if path == MANIFEST:
                    if entry.file_size > 128 * 1024:
                        raise SyncError("Manifiesto demasiado grande.")
                else:
                    resource_path(path)
                content = archive.read(entry)
                if len(content) != entry.file_size:
                    raise SyncError("Tamaño ZIP inconsistente.")
                if path == MANIFEST:
                    manifest = parse_json(content)
                else:
                    validate_resource(path, content)
                    files[path] = content
    except (zipfile.BadZipFile, NotImplementedError, RuntimeError, EOFError, OSError, zlib.error) as exc:
        raise SyncError("Archivo ZIP dañado o método de compresión no admitido.") from exc
    if MANIFEST.casefold() not in seen or MANIFEST not in [entry.filename for entry in entries]:
        raise SyncError("Falta manifest.json.")
    validate_manifest(manifest, files)
    return Pack(manifest, files, digest)


def source_files(folder):
    folder = Path(folder)
    if is_link(folder) or not folder.is_dir():
        raise SyncError("La carpeta de origen no es válida.")
    files = {}
    for category in sorted(folder.iterdir()):
        if is_link(category):
            raise SyncError(f"Enlace de origen no permitido: {category.name}")
        if category.name == LOCAL_META:
            continue
        if category.name in {"preview.png", "preview.jpg"} and category.is_file():
            files[category.name] = read_bounded(category, MAX_PREVIEW)
            continue
        if category.name not in CATEGORIES or not category.is_dir():
            raise SyncError(f"Elemento de origen no permitido: {category.name}")
        for child in sorted(category.iterdir()):
            path = f"{category.name}/{child.stem}{child.suffix.lower()}"
            resource_path(path)
            if path.casefold() in {item.casefold() for item in files}:
                raise SyncError("Nombres de recursos duplicados.")
            files[path] = read_bounded(child, MAX_RESOURCE)
            if len(files) > MAX_FILES or sum(map(len, files.values())) > MAX_CONTENT:
                raise SyncError("Límites de cantidad o tamaño superados.")
    return files


def create_archive(files, output, nick, name, author, version, preview=None, force=False):
    if preview:
        preview = Path(preview)
        ext = preview.suffix.lower()
        if ext not in {".png", ".jpg", ".jpeg"}:
            raise SyncError("La vista previa debe ser PNG o JPEG.")
        for path in ("preview.png", "preview.jpg"):
            files.pop(path, None)
        files["preview.png" if ext == ".png" else "preview.jpg"] = read_bounded(preview, MAX_PREVIEW)
    previews = [path for path in files if path.startswith("preview.")]
    if len(previews) > 1:
        raise SyncError("Solo se admite una vista previa.")
    for path, data in files.items():
        validate_resource(path, data)
    validate_pairs(files)
    if len(files) > MAX_FILES or sum(map(len, files.values())) > MAX_CONTENT:
        raise SyncError("Límites de cantidad o tamaño superados.")
    manifest = make_manifest(nick, name, author, version, files, previews[0] if previews else None)
    content = archive_bytes(manifest, files)
    pack = verify_archive(content)
    output = Path(output)
    if output.suffix.lower() != ".syncpack":
        raise SyncError("El archivo de salida debe terminar en .syncpack.")
    if output.exists() and not force:
        raise SyncError("El archivo ya existe. Usá --force para sustituirlo.")
    output.parent.mkdir(parents=True, exist_ok=True)
    atomic_write(output, content)
    return {"manifest": pack.manifest, "sha256": pack.digest}


def archive_bytes(manifest, files):
    """Reproduce the canonical ZIP byte-for-byte for incremental transfer."""
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for path, content in sorted({**files, MANIFEST: json_bytes(manifest)}.items()):
            info = zipfile.ZipInfo(path)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o100644 << 16
            archive.writestr(info, content)
    return buffer.getvalue()


def read_pack(path):
    return verify_archive(read_bounded(Path(path), MAX_ARCHIVE))


def find_target(packs, nick):
    validate_nick(nick)
    candidates = [path for path in packs.iterdir() if path.name.casefold() == nick.casefold()]
    if len(candidates) > 1:
        raise SyncError("Existen carpetas de Nick ambiguas.")
    return candidates[0] if candidates else packs / nick


def local_meta(path):
    if is_link(path):
        raise SyncError("Carpeta de pack insegura.")
    meta = read_json(path / LOCAL_META, None, 256 * 1024)
    if meta is None:
        return None
    if not isinstance(meta, dict) or set(meta) not in ({"manifest", "sha256"}, {"manifest", "sha256", "origin"}):
        raise SyncError("Metadatos de instalación inválidos.")
    if meta.get("origin") is not None and not isinstance(meta["origin"], str):
        raise SyncError("Origen de paquete inválido.")
    validate_digest(meta["sha256"])
    manifest = meta["manifest"]
    if (not isinstance(manifest, dict) or "nick" not in manifest
            or validate_nick(manifest["nick"]).casefold() != path.name.casefold()):
        raise SyncError("Identidad del pack instalado inválida.")
    return meta


def check_local(path, metadata):
    files = source_files(path)
    validate_manifest(metadata["manifest"], files)


def recover_install(workspace, packs):
    """Finish or roll back an interrupted rename without losing an old pack."""
    if is_link(workspace) or not workspace.is_dir():
        raise SyncError("Directorio de recuperación inseguro.")
    backup = workspace / "old"
    journal = read_json(workspace / "journal.json", None, 4096)
    if journal is None:
        if backup.exists() or is_link(backup):
            raise SyncError(f"Hay una copia de recuperación pendiente en {workspace}.")
        # Before the journal is written, only our newly staged files can exist.
        return
    if not isinstance(journal, dict) or set(journal) != {"nick", "new_sha256", "old_sha256"}:
        raise SyncError("Registro de recuperación inválido.")
    target = find_target(packs, validate_nick(journal["nick"]))
    new_hash = validate_digest(journal["new_sha256"])
    old_hash = journal["old_sha256"]
    if old_hash is not None:
        validate_digest(old_hash)
    if is_link(backup) or is_link(target):
        raise SyncError("Ruta de recuperación insegura.")
    if backup.exists():
        backup_meta = read_json(backup / LOCAL_META, None, 256 * 1024)
        if (not isinstance(backup_meta, dict) or backup_meta.get("origin") not in (None, "")
                or backup_meta.get("sha256") != old_hash
                or not isinstance(backup_meta.get("manifest"), dict)
                or backup_meta["manifest"].get("nick", "").casefold() != target.name.casefold()):
            raise SyncError(f"La copia de recuperación necesita revisión: {workspace}.")
        check_local(backup, backup_meta)
        if not target.exists():
            os.replace(backup, target)
        else:
            meta = local_meta(target)
            if not meta or meta.get("origin") or meta["sha256"] != new_hash:
                raise SyncError(f"Conservamos una copia de recuperación en {workspace}.")
            check_local(target, meta)
    elif old_hash and not target.exists():
        raise SyncError(f"Una instalación previa requiere revisión: {workspace}.")
    # The workspace is exclusively under the internal metadata directory.
    # Symlinks and junctions are forbidden in staged resources and in verified backups.
    shutil.rmtree(workspace)


def recover_pending(local, packs):
    for workspace in local.iterdir():
        if workspace.name.startswith("install-"):
            recover_install(workspace, packs)


def install(root, pack, update=False):
    local = safe_dir(root, ".syncmp")
    packs = safe_dir(root, "Packs")
    with file_lock(local / "install.lock"):
        recover_pending(local, packs)
        target = find_target(packs, pack.manifest["nick"])
        old = local_meta(target) if target.exists() else None
        if is_link(target) or (target.exists() and old is None):
            raise SyncError("La carpeta de destino ya existe y no está administrada por SyncMP.")
        if old:
            if old.get("origin"):
                raise SyncError("Retirá el paquete de otro origen antes de instalar la copia local.")
            check_local(target, old)
            if old["sha256"] == pack.digest:
                return {"status": "unchanged", "nick": target.name, "sha256": pack.digest}
            if not update:
                raise SyncError("Hay un pack instalado; usá --update para sustituirlo.")
        workspace = Path(tempfile.mkdtemp(prefix="install-", dir=local))
        try:
            staged = workspace / "new"
            staged.mkdir()
            for path, data in pack.files.items():
                destination = staged.joinpath(*path.split("/"))
                destination.parent.mkdir(exist_ok=True)
                destination.write_bytes(data)
            metadata = {"manifest": pack.manifest, "sha256": pack.digest}
            atomic_write(staged / LOCAL_META, json_bytes(metadata))
            check_local(staged, metadata)
            backup = workspace / "old"
            atomic_write(workspace / "journal.json", json_bytes({
                "nick": target.name, "new_sha256": pack.digest,
                "old_sha256": old["sha256"] if old else None,
            }))
            if old:
                os.replace(target, backup)
            os.replace(staged, target)
        finally:
            if (workspace / "journal.json").exists():
                recover_install(workspace, packs)
            else:
                # No installed folder has been moved at this point.
                shutil.rmtree(workspace)
        return {"status": "updated" if old else "installed", "nick": target.name, "sha256": pack.digest}


def remove(root, nick):
    local = safe_dir(root, ".syncmp")
    packs = safe_dir(root, "Packs")
    with file_lock(local / "install.lock"):
        recover_pending(local, packs)
        target = find_target(packs, nick)
        if not target.exists() or is_link(target):
            raise SyncError("El pack no está instalado.")
        metadata = local_meta(target)
        if not metadata:
            raise SyncError("La carpeta no está administrada por SyncMP.")
        check_local(target, metadata)
        with tempfile.TemporaryDirectory(prefix="remove-", dir=local) as workspace:
            os.replace(target, Path(workspace) / "removed")
        return {"status": "removed", "nick": target.name}


def installed(root):
    local = safe_dir(root, ".syncmp")
    packs = safe_dir(root, "Packs")
    result = []
    with file_lock(local / "install.lock"):
        recover_pending(local, packs)
        for folder in sorted(packs.iterdir()):
            try:
                validate_nick(folder.name)
                if not folder.is_dir() or is_link(folder):
                    continue
                meta = local_meta(folder)
                result.append({"nick": folder.name, "managed": bool(meta), **(meta or {})})
            except SyncError:
                result.append({"nick": folder.name, "managed": False, "invalid": True})
    return result


def has_alias(manifest, alias):
    target = f"skins/{alias.casefold()}.dff"
    return any(file["path"].casefold() == target for file in manifest["files"])
