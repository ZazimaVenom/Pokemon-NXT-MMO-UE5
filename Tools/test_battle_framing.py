#!/usr/bin/env python3
"""Check the shipped C++ battle geometry and pixel renderer without UE."""
import json
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
data = root / "Content/Data"
bounds = json.loads((data / "battle_sprite_bounds.json").read_text())
files = {row["source"] for row in json.loads((data / "import_manifest.json").read_text())["assets"] if row.get("package")}
assert set(bounds).issubset(files)
assert bounds["items/kanto/4.png"]
numbers = "".join(" ".join(map(str, box)) + "\n" for box in bounds.values() if box)
with tempfile.TemporaryDirectory() as temp:
    exe = Path(temp) / "framing"
    subprocess.run([
        "g++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Wshadow", "-pedantic",
        "-fsanitize=undefined", "-fno-sanitize-recover=all",
        "-I", str(root / "Source/PokemonNXTRuntime/Private"),
        str(root / "Tools/tests/test_battle_framing.cpp"), "-o", str(exe)
    ], check=True)
    subprocess.run([str(exe)], input=numbers, text=True, check=True)
