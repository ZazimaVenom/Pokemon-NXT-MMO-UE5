#!/usr/bin/env python3
"""Rebuild foot alignment metadata if the catalogue sprite PNGs change.

Requires Pillow only on the art-authoring computer. The shipped JSON is read
on the client without touching source assets or the texture streaming system.
"""
from pathlib import Path
import json
from PIL import Image

root = Path(__file__).resolve().parents[1]
data = root / "Content/Data"
source = root / "SourceAssets/Assets"
species = json.loads((data / "world.json").read_text(encoding="utf-8"))["species"]
paths = {"items/kanto/4.png"}
for spec in species.values():
    for entry in (spec, *spec.get("varieties", {}).values()):
        for key in ("front", "back", "backShiny"):
            if entry.get(key):
                paths.add(entry[key])
bounds = {}
for path in sorted(paths):
    with Image.open(source / path) as image:
        box = image.convert("RGBA").getchannel("A").getbbox()
        bounds[path] = [*box, *image.size] if box else []
(data / "battle_sprite_bounds.json").write_text(
    json.dumps(bounds, sort_keys=True, separators=(",", ":")) + "\n", encoding="utf-8"
)
print(f"{len(bounds)} files measured, {sum(not b for b in bounds.values())} transparent")
