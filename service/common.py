"""Validation and atomic local file operations shared by SyncMP."""

import contextlib
import hashlib
import json
import os
import re
import stat
import tempfile
from pathlib import Path


class SyncError(Exception):
    """An input, policy or operation error safe to show to the user."""


MAX_ARCHIVE = 32 * 1024 * 1024
MAX_CONTENT = 64 * 1024 * 1024
MAX_RESOURCE = 16 * 1024 * 1024
MAX_PREVIEW = 2 * 1024 * 1024
MAX_FILES = 256
NICK_PATTERN = re.compile(r"[A-Za-z0-9_$@.\[\]()=\-]{1,24}")
NAME_PATTERN = re.compile(r"[A-Za-z0-9_-]{1,48}")
DIGEST_PATTERN = re.compile(r"[0-9a-f]{64}")
RESERVED = {"con", "prn", "aux", "nul", *(f"com{i}" for i in range(1, 10)),
            *(f"lpt{i}" for i in range(1, 10))}


def validate_nick(value):
    if (not isinstance(value, str) or not NICK_PATTERN.fullmatch(value)
            or value.endswith(".") or value.split(".")[0].lower() in RESERVED):
        raise SyncError("Nick no válido para SA-MP y Windows.")
    return value


def validate_name(value):
    if (not isinstance(value, str) or not NAME_PATTERN.fullmatch(value)
            or value.lower() in RESERVED):
        raise SyncError("Nombre de recurso no válido.")
    return value


def validate_digest(value):
    if not isinstance(value, str) or not DIGEST_PATTERN.fullmatch(value):
        raise SyncError("Hash SHA-256 no válido.")
    return value


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def json_bytes(value):
    return json.dumps(value, ensure_ascii=False, sort_keys=True, separators=(",", ":")).encode("utf-8")


def parse_json(data):
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise SyncError("Clave JSON duplicada.")
            result[key] = value
        return result

    try:
        return json.loads(data, object_pairs_hook=unique)
    except (ValueError, UnicodeError, RecursionError) as exc:
        raise SyncError("JSON no válido.") from exc


def is_link(path):
    try:
        attrs = path.lstat()
    except FileNotFoundError:
        return False
    return (stat.S_ISLNK(attrs.st_mode)
            or bool(getattr(attrs, "st_file_attributes", 0) & 0x400))


def safe_dir(root, *parts):
    root = Path(root)
    root.mkdir(parents=True, exist_ok=True)
    if is_link(root) or not root.is_dir():
        raise SyncError("Directorio raíz inseguro.")
    path = root
    for part in parts:
        path = path / part
        if is_link(path):
            raise SyncError(f"Enlace o junction no permitido: {path.name}")
        path.mkdir(exist_ok=True)
        if not path.is_dir():
            raise SyncError(f"No es un directorio: {path.name}")
    return path


def read_bounded(path, limit):
    if is_link(path) or not path.is_file():
        raise SyncError(f"Archivo ausente o inseguro: {path.name}")
    with path.open("rb") as stream:
        data = stream.read(limit + 1)
    if len(data) > limit:
        raise SyncError(f"Archivo demasiado grande: {path.name}")
    return data


def atomic_write(path, data):
    path = Path(path)
    if is_link(path) or is_link(path.parent):
        raise SyncError(f"Ruta de escritura insegura: {path.name}")
    fd, temp = tempfile.mkstemp(dir=path.parent, prefix=".syncmp-")
    try:
        with os.fdopen(fd, "wb") as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(temp, path)
    finally:
        with contextlib.suppress(FileNotFoundError):
            os.unlink(temp)


def read_json(path, default, limit=2 * 1024 * 1024):
    if not path.exists() and not is_link(path):
        return default
    return parse_json(read_bounded(path, limit))


@contextlib.contextmanager
def file_lock(path):
    """Serialize cooperating local package operations."""
    if is_link(path):
        raise SyncError("Archivo de bloqueo inseguro.")
    with path.open("a+b") as stream:
        if os.name == "nt":
            import msvcrt
            if stream.seek(0, os.SEEK_END) == 0:
                stream.write(b"0")
                stream.flush()
            stream.seek(0)
            msvcrt.locking(stream.fileno(), msvcrt.LK_LOCK, 1)
        else:
            import fcntl
            fcntl.flock(stream.fileno(), fcntl.LOCK_EX)
        try:
            yield
        finally:
            if os.name == "nt":
                stream.seek(0)
                msvcrt.locking(stream.fileno(), msvcrt.LK_UNLCK, 1)
            else:
                fcntl.flock(stream.fileno(), fcntl.LOCK_UN)
