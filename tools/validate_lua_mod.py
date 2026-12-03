#!/usr/bin/env python3
"""Validate a LuaLoader 4 / luamod schema 2 source directory."""

from __future__ import annotations

import argparse
import json
import pathlib
import sys


ROOT_KEYS = {"schema_version", "entry", "api_version", "version", "multiplayer"}
VERSION_KEYS = {"name", "code"}
MULTIPLAYER_KEYS = {"safe"}


def fail(message: str) -> None:
    raise ValueError(message)


def load_object(path: pathlib.Path) -> dict:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        fail(f"missing {path.name}")
    except json.JSONDecodeError as exc:
        fail(f"{path.name}: invalid JSON: {exc}")
    if not isinstance(value, dict):
        fail(f"{path.name}: root must be an object")
    return value


def exact_keys(value: dict, expected: set[str], where: str) -> None:
    missing = expected - value.keys()
    unknown = value.keys() - expected
    if missing:
        fail(f"{where}: missing field(s): {', '.join(sorted(missing))}")
    if unknown:
        fail(f"{where}: unknown field(s): {', '.join(sorted(unknown))}")


def positive_int(value: object, where: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int) or value <= 0:
        fail(f"{where}: must be a positive integer")
    return value


def validate(root: pathlib.Path) -> None:
    info = load_object(root / "Info.json")
    package = load_object(root / "Manifest.json")
    runtime = load_object(root / "luamod.json")

    exact_keys(runtime, ROOT_KEYS, "luamod.json")
    if positive_int(runtime["schema_version"], "luamod.json.schema_version") != 2:
        fail("luamod.json.schema_version: expected 2")
    if positive_int(runtime["api_version"], "luamod.json.api_version") != 2:
        fail("luamod.json.api_version: expected 2")

    entry = runtime["entry"]
    if not isinstance(entry, str) or not entry or "\\" in entry or pathlib.PurePosixPath(entry).is_absolute():
        fail("luamod.json.entry: must be a non-empty relative path")
    entry_path = pathlib.PurePosixPath(entry)
    if entry_path.suffix != ".lua" or ".." in entry_path.parts:
        fail("luamod.json.entry: must be a relative .lua path without '..'")
    if not (root / "Resources" / "lib" / pathlib.Path(*entry_path.parts)).is_file():
        fail(f"entry does not exist: Resources/lib/{entry}")

    version = runtime["version"]
    if not isinstance(version, dict):
        fail("luamod.json.version: must be an object")
    exact_keys(version, VERSION_KEYS, "luamod.json.version")
    if not isinstance(version["name"], str) or not version["name"]:
        fail("luamod.json.version.name: must be a non-empty string")
    positive_int(version["code"], "luamod.json.version.code")

    multiplayer = runtime["multiplayer"]
    if not isinstance(multiplayer, dict):
        fail("luamod.json.multiplayer: must be an object")
    exact_keys(multiplayer, MULTIPLAYER_KEYS, "luamod.json.multiplayer")
    if not isinstance(multiplayer["safe"], bool):
        fail("luamod.json.multiplayer.safe: must be a boolean")

    if not isinstance(info.get("pkgId"), str) or not info["pkgId"]:
        fail("Info.json.pkgId: must be a non-empty string")
    if info.get("version") != version["name"]:
        fail("Info.json.version must equal luamod.json.version.name")
    if info.get("versionCode") != version["code"]:
        fail("Info.json.versionCode must equal luamod.json.version.code")

    if package.get("type") != "Mod":
        fail("Manifest.json.type: expected 'Mod'")
    if package.get("file") != "luamod.json":
        fail("Manifest.json.file: expected 'luamod.json'")
    if package.get("parentLoader") != "lzup333.lualoader":
        fail("Manifest.json.parentLoader: expected 'lzup333.lualoader'")
    if package.get("resources") != "Resources":
        fail("Manifest.json.resources: expected 'Resources'")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mod_dir", type=pathlib.Path, help="directory containing the three manifests")
    args = parser.parse_args()
    try:
        validate(args.mod_dir.resolve())
    except ValueError as exc:
        print(f"invalid Lua Mod: {exc}", file=sys.stderr)
        return 1
    print(f"valid Lua Mod: {args.mod_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
