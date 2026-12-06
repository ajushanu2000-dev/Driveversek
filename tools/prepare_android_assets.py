#!/usr/bin/env python3
"""Prepare model packs for DriveVerse's Android asset bundle.

This script deliberately retains original packs and .dat files. Recognized GLB
and ZIP payloads are copied/extracted to usable model files alongside sources.
"""
from __future__ import annotations

import os
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import sys
import zipfile

MODEL_SUFFIXES = {".glb", ".gltf", ".obj", ".fbx"}
GLB_MAGIC = b"glTF"
ZIP_MAGIC = b"PK"


def safe_extract(archive: Path, destination: Path) -> list[Path]:
    """Extract a ZIP without allowing entries to escape the assets directory."""
    extracted: list[Path] = []
    root = destination.resolve()
    with zipfile.ZipFile(archive) as pack:
        for entry in pack.infolist():
            name = entry.filename.replace("\\", "/")
            relative = PurePosixPath(name)
            if relative.is_absolute() or ".." in relative.parts:
                print(f"Skipping unsafe ZIP entry: {archive.name}:{entry.filename}", file=sys.stderr)
                continue
            target = (destination / Path(*relative.parts)).resolve()
            if target != root and root not in target.parents:
                print(f"Skipping unsafe ZIP entry: {archive.name}:{entry.filename}", file=sys.stderr)
                continue
            if entry.is_dir():
                target.mkdir(parents=True, exist_ok=True)
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            with pack.open(entry) as source, target.open("wb") as output:
                shutil.copyfileobj(source, output)
            extracted.append(target)
    return extracted


def convert_model(source: Path) -> None:
    output = source.with_suffix(".glb")
    if output.exists() and output.stat().st_mtime >= source.stat().st_mtime:
        return
    if shutil.which("assimp"):
        result = subprocess.run(
            ["assimp", "export", str(source), str(output), "-f", "glb2"],
            check=False,
        )
        if result.returncode == 0 and output.is_file():
            print(f"Converted {source.relative_to(ASSETS_ROOT)} -> {output.relative_to(ASSETS_ROOT)}")
            return
        print(f"Assimp could not convert {source}; trying Blender if available", file=sys.stderr)
    blender = shutil.which("blender")
    if blender:
        script = (
            "import bpy, sys; "
            "src, dst = sys.argv[-2:]; "
            "bpy.ops.wm.read_factory_settings(use_empty=True); "
            "bpy.ops.import_scene.fbx(filepath=src) if src.lower().endswith('.fbx') "
            "else bpy.ops.wm.obj_import(filepath=src); "
            "bpy.ops.export_scene.gltf(filepath=dst, export_format='GLB')"
        )
        result = subprocess.run([blender, "--background", "--python-expr", script, "--", str(source), str(output)], check=False)
        if result.returncode == 0 and output.is_file():
            print(f"Converted {source.relative_to(ASSETS_ROOT)} -> {output.relative_to(ASSETS_ROOT)}")
            return
    print(f"No usable converter for {source}; retaining original model", file=sys.stderr)


def prepare(root: Path) -> None:
    global ASSETS_ROOT
    ASSETS_ROOT = root.resolve()
    if not ASSETS_ROOT.is_dir():
        raise SystemExit(f"Asset directory does not exist: {ASSETS_ROOT}")

    # Snapshot before extraction so newly extracted files are not treated as ZIP packs.
    packs = sorted(ASSETS_ROOT.rglob("*.zip"))
    for pack in packs:
        print(f"Extracting {pack.relative_to(ASSETS_ROOT)}")
        safe_extract(pack, pack.parent)

    # Detect actual content, not the extension. Keep every original .dat file;
    # stage GLB bytes as a sibling .glb for Android's model loader.
    for data_file in sorted(ASSETS_ROOT.rglob("*.dat")):
        try:
            with data_file.open("rb") as stream:
                magic = stream.read(4)
        except OSError as error:
            print(f"Cannot inspect {data_file}: {error}", file=sys.stderr)
            continue
        if magic == GLB_MAGIC:
            target = data_file.with_suffix(".glb")
            if not target.exists():
                shutil.copy2(data_file, target)
            print(f"Detected GLB payload: {data_file.name} -> {target.name}")
        elif magic[:2] == ZIP_MAGIC:
            print(f"Detected ZIP payload in {data_file.name}")
            safe_extract(data_file, data_file.parent)
            # Some packs are a single GLB with a .dat filename; preserve original and stage it.
            for candidate in data_file.parent.rglob("*.glb"):
                if candidate != data_file and candidate.exists():
                    continue
            # Extracted model file extension may be absent; inspect ZIP members for GLB.
            try:
                with zipfile.ZipFile(data_file) as pack:
                    for entry in pack.infolist():
                        if entry.is_dir():
                            continue
                        normalized = entry.filename.replace("\\", "/")
                        if ".." in PurePosixPath(normalized).parts:
                            continue
                        if Path(normalized).suffix.lower() in MODEL_SUFFIXES:
                            continue
                        with pack.open(entry) as payload:
                            if payload.read(4) == GLB_MAGIC:
                                destination = data_file.parent / (data_file.stem + ".glb")
                                with pack.open(entry) as payload, destination.open("wb") as output:
                                    shutil.copyfileobj(payload, output)
                                break
            except (OSError, zipfile.BadZipFile) as error:
                print(f"Invalid ZIP payload {data_file}: {error}", file=sys.stderr)
        else:
            print(f"Keeping non-GLB/non-ZIP data file: {data_file.relative_to(ASSETS_ROOT)}")

    for model in sorted(ASSETS_ROOT.rglob("*")):
        if model.is_file() and model.suffix.lower() in {".fbx", ".obj"}:
            convert_model(model)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: prepare_android_assets.py <assets-directory>")
    prepare(Path(sys.argv[1]))
