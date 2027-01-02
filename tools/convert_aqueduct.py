"""Convert the authored Aqueduct PNGs using names from a private export."""

import argparse
import json
import math
import shutil
from pathlib import Path

from PIL import Image, ImageDraw

from aqueduct_effects import STRIPS


def brick_edge(source, target, north, side):
    with Image.open(source) as png:
        tile = png.convert("RGBA")
    w, h = tile.size
    overlay = Image.new("RGBA", tile.size)
    draw = ImageDraw.Draw(overlay)
    if not north and not side:
        draw.rectangle((0, 0, w - 1, h - 1), fill=(19, 9, 29, 22))
    for i in range(10):
        alpha = round(100 * math.cos(i * math.pi / 20) ** 2)
        light = (255, 196, 128, alpha)
        shade = (30, 12, 38, alpha)
        if north:
            draw.line((0, i, w - 1, i), fill=light if i < 3 else shade)
        if side:
            x = i if side < 0 else w - 1 - i
            draw.line((x, 0, x, h - 1), fill=light if i < 3 else shade)
    Image.alpha_composite(tile, overlay).save(target)


def convert(reference, source, output):
    catalog = json.loads(reference.read_text(encoding="utf-8"))
    if catalog["game"] != "dave" or catalog["version"] != 1:
        raise ValueError("Expected a Dave faithful export")
    source = source.resolve(strict=True)
    output.mkdir()
    media = output / "media"
    media.mkdir()
    used = set()
    items = {}

    def item(name, legacy, frames=1):
        file = legacy + ".png"
        authored = (source / file).resolve(strict=True)
        authored.relative_to(source)
        used.add(file)
        target = media / file
        if not target.exists():
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(authored, target)
        meta = catalog["items"][name]
        geometry = {key: meta[key] for key in ("kind", "width", "height", "pivotX", "pivotY")}
        items[name] = {**geometry, "color": "painted", "file": "media/" + file, "frames": frames}

    for name, meta in catalog["items"].items():
        legacy = meta.get("legacy", "")
        if "\\" in legacy or ":" in legacy or ".." in legacy.split("/"):
            raise ValueError(f"Invalid source stem: {legacy}")
        if legacy.startswith("vga/") and (source / (legacy + ".png")).is_file():
            item(name, legacy, frames=12 if name == "vga/effect/explosion" else 1)

    for name, stem in (("landscape", "default"), ("panel", "panel"), ("trim", "trim")):
        item("vga/layer/" + name, "vga/backgrounds/" + stem)
    levels = (source / "vga/backgrounds/levels.txt").read_text(encoding="ascii").strip()
    for level, stem in enumerate(levels, 1):
        if stem != "0":
            item(f"vga/layer/landscape-level-{level}", "vga/backgrounds/" + stem)

    def variant(name, label, file, **selector):
        items[name].setdefault("variants", {})[label] = {"file": "media/" + file, **selector}

    def copy_variant(name, label, file, **selector):
        used.add(file)
        target = media / file
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source / file, target)
        variant(name, label, file, **selector)

    world = "vga/tile/"
    girder = world + "girder-post"
    copy_variant(girder, "both", "vga/both/29.png", west="beam", east="beam")
    copy_variant(girder, "left", "vga/left/29.png", west="beam", east="!beam")
    copy_variant(girder, "right", "vga/right/29.png", west="!beam", east="beam")
    water = {f"vga/hazard/water/{name}": True for name in ("first", "second", "third", "fourth", "fifth")}
    for index, name in enumerate(water, 36):
        copy_variant(name, "submerged", f"vga/submerged/{index}.png", north="water")

    for color in ("blue", "red"):
        crystal = items[f"vga/pickup/crystal-{color}"]
        path = output / crystal["file"]
        STRIPS["crystal-" + color]().save(path)
        crystal.update(frames=16, periodMs=1500, placePhase=True)
        crystal["glow"] = {"x": 8, "y": 7, "radius": 10, "rgb": "70dbff" if color == "blue" else "ff527f",
                           "opacity": 48}
        brick = world + "brick-" + color
        for label, north, side, selector in (
            ("upper-left", True, -1, {"north": "!brick", "west": "!brick"}),
            ("upper-right", True, 1, {"north": "!brick", "east": "!brick"}),
            ("top", True, 0, {"north": "!brick"}),
            ("left", False, -1, {"west": "!brick"}),
            ("right", False, 1, {"east": "!brick"}),
            ("inside-dark", False, 0, {"north": "brick", "east": "brick", "west": "brick",
                                       "repeatX": 2, "column": 1}),
        ):
            file = f"vga/brick-{color}-{label}.png"
            brick_edge(output / items[brick]["file"], media / file, north, side)
            variant(brick, label, file, **selector)

    # The game still steps through its four pictures of fire. Each of them shows the same running clip.
    STRIPS["fire"]().save(media / "fire.png")
    for step in ("low", "rising", "high", "falling"):
        items["vga/hazard/fire/" + step].update(file="media/fire.png", frames=24, periodMs=1150)

    def light(name, rgb, reach, opacity, **more):
        items[name]["light"] = {"rgb": rgb, "reach": reach, "opacity": opacity, **more}

    for step in ("low", "rising", "high", "falling"):
        light("vga/hazard/fire/" + step, "ff8a2c", 64, 170, y=6, flicker=45)
        light("vga/hazard/plasma/" + step, "c04bff", 52, 130, flicker=30)
    for pose in ("front", "left", "back", "right", "shine"):
        light("vga/pickup/trophy/" + pose, "ffc845", 40, 120)
    for pickup, rgb in (("crystal-blue", "49b8ff"), ("crystal-red", "ff3f62"), ("pearl", "d070ff"), ("crown", "ffc845"),
                        ("ring", "ffb060"), ("scepter", "46f08c"), ("pistol", "bcd4ff"), ("jetpack", "ffb060")):
        light("vga/pickup/" + pickup, rgb, 30, 90)
    light("vga/effect/explosion", "ffb050", 64, 255, flicker=20)
    light("vga/tile/moon", "cfe0ff", 64, 140)
    for name in items:
        if name.startswith("vga/dave/"):
            light(name, "d8dcff", 40, 40)
        # The light of a landscape is the light of the room before it.
        if name.startswith("vga/layer/landscape"):
            light(name, "a9b0d6", 1, 255)

    unused = {path.relative_to(source).as_posix() for path in (source / "vga").rglob("*.png")} - used
    if unused:
        raise ValueError("Artwork has no declaration: " + ", ".join(sorted(unused)))
    groups = {"beam": {world + name: True for name in ("girder-open", "girder-closed")},
              "brick": {world + name: True for name in ("brick-red", "brick-blue")},
              "water": water}
    manifest = {"version": 1, "game": "dave", "containsOriginalArt": False, "tileGroups": groups, "items": items}
    (output / "pack.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path, help="pack.json from --export-pack")
    parser.add_argument("source", type=Path, help="art/out with the authored vga/ PNGs")
    parser.add_argument("output", type=Path, help="new directory for the named pack")
    args = parser.parse_args()
    convert(args.reference, args.source, args.output)
