"""Build a Windows x64 ZIP from a fresh install and test the extracted application."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import zipfile


ROOT = Path(__file__).resolve().parents[1]
APP = "dave_definitive.exe"


def run(app, *args, cwd, ok=True):
    env = dict(os.environ, SDL_VIDEO_DRIVER="dummy", SDL_AUDIO_DRIVER="dummy",
               SDL_RENDER_DRIVER="software", PATH=os.environ["SystemRoot"] + r"\System32")
    proc = subprocess.run([app, *args], cwd=cwd, env=env, text=True, capture_output=True,
                          timeout=120, creationflags=subprocess.CREATE_NO_WINDOW)
    if (proc.returncode == 0) != ok:
        raise RuntimeError(f"{app.name} {args} exited {proc.returncode}: {proc.stderr}")
    return proc


def collect(stage, args):
    version = run(stage / APP, "--version", cwd=stage).stdout.strip()
    match = re.fullmatch(r"Dave Definitive (\d+\.\d+\.\d+)", version)
    if not match:
        raise ValueError(f"Unknown client version: {version}")
    entries = {}
    for name in (APP, "SDL3.dll", "SDL3_ttf.dll", "BarlowCondensed-SemiBold.ttf", "Dave HD.cmd",
                 "LICENSE", "README.txt", "gamedata/README.txt"):
        entries[name] = stage / name
    for name in (APP, "SDL3.dll", "SDL3_ttf.dll"):
        data = entries[name].read_bytes()
        header = struct.unpack_from("<I", data, 60)[0]
        if data[header:header + 6] != b"PE\0\0\x64\x86":
            raise ValueError(f"Expected Windows x64: {name}")
    entries["licenses/Definitive-Engine.txt"] = stage / "ENGINE-LICENSE.txt"
    entries["licenses/NOTICE.txt"] = stage / "NOTICE.txt"
    entries["licenses/Barlow-OFL.txt"] = stage / "OFL.txt"
    for name, prefix in (("SDL3", args.sdl), ("SDL3_ttf", args.ttf)):
        entries[f"licenses/{name}.txt"] = prefix / "share/licenses" / name / "LICENSE.txt"
    for path in ("freetype/FTL.TXT", "harfbuzz/COPYING", "gcc-libs/COPYING.RUNTIME",
                 "gcc-libs/COPYING3", "crt/COPYING.MinGW-w64-runtime.txt"):
        entries["licenses/" + path] = args.mingw / "share/licenses" / path
    # Only the authored pack can supply assets. Ignore all local game and save files.
    hd = stage / "hd/vga"
    for asset in hd.rglob("*"):
        if asset.is_dir():
            continue
        key = asset.relative_to(hd).as_posix()
        if not re.fullmatch(r"(?:(?:hud|help|title|panel|warp|font/normal|font/inverse|left|right|both|submerged)/)?\d+\.png"
                            r"|hud/border\.png|clips/explosion\.png|backgrounds/(?:[45]|default|panel|trim)\.png"
                            r"|backgrounds/levels\.txt", key):
            raise ValueError(f"Unexpected art file: {key}")
        if asset.is_symlink() or asset.read_bytes() != (ROOT / "art/out/vga" / key).read_bytes():
            raise ValueError(f"Unverified art file: {key}")
        entries["hd/vga/" + key] = asset
    if sum(name.endswith(".png") for name in entries) != 384:
        raise ValueError("Unexpected Aqueduct HD image count")
    return match[1], entries


def verify(archive, path, data):
    with zipfile.ZipFile(archive) as z:
        if z.testzip():
            raise ValueError("Corrupt ZIP")
        z.extractall(path)
    client = path / "Dave Definitive" / APP
    # No game files yet. A missing-data failure should identify both files.
    result = run(client, "--headless", "--frames", "1", cwd=path, ok=False)
    if not all(name in result.stderr for name in ("DAVE.EXE", "EGADAVE.DAV")):
        raise RuntimeError("Missing or incomplete setup instructions: " + result.stderr)
    args = ["--data-dir", data, "--frames", "2400", "--video", "vga"]
    run(client, *args, "--headless", "--dump-frame", "classic.idx", cwd=path)
    run(client, *args, "--hd-dir", client.parent / "hd", "--interpolate", "--dump-frame", "hd.idx", cwd=path)
    pixels = (path / "classic.idx").read_bytes()
    if len(pixels) != 64000 or pixels != (path / "hd.idx").read_bytes():
        raise ValueError("Unexpected simulation output")
    print("Final indexed frame", hashlib.sha256(pixels).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("build", "data", "sdl", "ttf", "mingw"):
        parser.add_argument("--" + name, type=lambda s: Path(s).resolve(strict=True), required=True)
    args = parser.parse_args()
    output = ROOT / "dist"
    output.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="Dave package ", dir=output) as temp:
        path = Path(temp)
        stage = path / "stage"
        subprocess.run(["cmake", "--install", args.build, "--config", "Release", "--prefix", stage],
                       check=True, stdout=subprocess.DEVNULL)
        version, entries = collect(stage, args)
        archive = path / f"dave_definitive-{version}-windows-x64.zip"
        with zipfile.ZipFile(archive, "x", compression=zipfile.ZIP_DEFLATED) as z:
            for name, file in sorted(entries.items()):
                z.write(file, "Dave Definitive/" + name)
        verify(archive, path / "Extracted", args.data)
        package = archive.replace(output / archive.name)
        digest = hashlib.sha256(package.read_bytes()).hexdigest()
        package.with_suffix(".zip.sha256").write_text(f"{digest}  {package.name}\n", encoding="ascii")
        print(package, len(entries), "files", digest)


if __name__ == "__main__":
    main()
