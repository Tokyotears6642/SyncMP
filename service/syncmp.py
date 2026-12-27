"""SyncMP by Tokyo command-line interface (Python 3.11, no dependencies)."""

import argparse
import sys
from pathlib import Path

from common import MAX_ARCHIVE, MAX_RESOURCE, SyncError, json_bytes, read_bounded
from packfile import create_archive, install, installed, read_pack, remove, source_files, verify_archive


def pack_options(parser):
    parser.add_argument("--nick", required=True, help="Nombre exacto del personaje.")
    parser.add_argument("--name", required=True)
    parser.add_argument("--author", required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--preview", type=Path)
    parser.add_argument("--force", action="store_true", help="Sustituir el syncpack de salida.")


def arguments():
    parser = argparse.ArgumentParser(description="SyncMP by Tokyo — paquetes locales .syncpack.")
    parser.add_argument("--root", type=Path, required=True, help="Directorio SyncMP de datos.")
    commands = parser.add_subparsers(dest="command", required=True)
    command = commands.add_parser("pack", help="Empaquetar la carpeta de recursos de un Nick.")
    command.add_argument("folder", type=Path)
    command.add_argument("output", type=Path)
    pack_options(command)
    command = commands.add_parser("pack-skin", help="Empaquetar una skin como Skins/default.")
    command.add_argument("dff", type=Path)
    command.add_argument("txd", type=Path)
    command.add_argument("output", type=Path)
    pack_options(command)
    command = commands.add_parser("inspect", help="Verificar y mostrar un manifiesto.")
    command.add_argument("package", type=Path)
    command = commands.add_parser("install", help="Instalar un syncpack local con consentimiento.")
    command.add_argument("package", type=Path)
    command.add_argument("--consent", action="store_true")
    command.add_argument("--update", action="store_true")
    command.add_argument("--sha256", help="Hash del paquete esperado de una fuente de confianza.")
    command = commands.add_parser("remove", help="Quitar un pack administrado por su Nick.")
    command.add_argument("nick")
    commands.add_parser("list", help="Listar carpetas de packs y sus manifiestos como JSON.")

    return parser.parse_args()


def handle(args):
    command = args.command
    root = args.root
    if command in {"pack", "pack-skin"}:
        if command == "pack":
            files = source_files(args.folder)
        else:
            files = {"Skins/default.dff": read_bounded(args.dff, MAX_RESOURCE),
                     "Skins/default.txd": read_bounded(args.txd, MAX_RESOURCE)}
        return create_archive(files, args.output, args.nick, args.name, args.author,
                              args.version, args.preview, args.force)
    if command == "inspect":
        pack = read_pack(args.package)
        return {"manifest": pack.manifest, "sha256": pack.digest}
    if command == "install":
        if not args.consent:
            raise SyncError("Confirmá el origen y usá --consent para instalar el pack.")
        pack = verify_archive(read_bounded(args.package, MAX_ARCHIVE), args.sha256)
        return install(root, pack, update=args.update)
    if command == "remove":
        return remove(root, args.nick)
    if command == "list":
        return installed(root)


def main():
    if sys.stdout is not None:
        sys.stdout.reconfigure(encoding="utf-8")
    if sys.stderr is not None:
        sys.stderr.reconfigure(encoding="utf-8")
    try:
        result = handle(arguments())
        if result is not None and sys.stdout is not None:
            print(json_bytes(result).decode())
    except KeyboardInterrupt:
        return 0
    except (SyncError, OSError, ValueError) as exc:
        if sys.stderr is not None:
            print(f"SyncMP: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
