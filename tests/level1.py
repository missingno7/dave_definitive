"""Compare a native SDL session to a locally captured VGA route."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from route_input import check_campaign, samples


def compare(exe, data, run, end_level=1, end_score=3200, pack=None):
    def records(name):
        return [json.loads(row) for row in (run / (name + ".jsonl")).read_text().splitlines()]

    retraces = records("retraces")
    ticks = records("ticks")
    sounds = records("sounds")
    expected = (run / "frames.txt").read_text().splitlines()
    fields = ("game_state score lives level player_x player_y view_column dave_state game_over "
              "has_gun got_trophy has_jetpack jetpack_fuel level_done death_timer input_dir dave_facing").split()
    summary = json.loads((run / "summary.json").read_text())
    for name in ("DAVE.EXE", "EGADAVE.DAV"):
        if hashlib.sha1((data / name).read_bytes()).hexdigest() != summary["files"][name]["sha1"]:
            raise ValueError(f"{name} differs from the DOS capture")
    if (summary["video"] != "vga" or len(ticks) != summary["ticks"] or
            len(sounds) != summary["sound_requests"] or len(retraces) != summary["retraces"]):
        raise ValueError("Incomplete or incompatible capture")
    if (not ticks or len(ticks) != len(expected) or ticks[-1]["level"] != end_level or
            ticks[-1]["score"] != end_score):
        raise ValueError(f"Expected complete VGA route ending at level index {end_level} with score exactly {end_score}")
    flags = samples(run, retraces)
    with tempfile.TemporaryDirectory() as work:
        log, pixels = Path(work) / "trace", Path(work) / "frames"
        if end_level == 10:
            # Like the DOS oracle, begin with a clean score table.
            for name in ("DAVE.EXE", "EGADAVE.DAV"):
                shutil.copyfile(data / name, Path(work) / name)
            data = Path(work)
        command = [exe, data, log, pixels]
        if pack:
            command.append(pack)
        subprocess.run(command, input="\n".join(map(str, flags)), text=True, check=True)
        if report := os.environ.get("DAVE_CATALOG_REPORT"):
            audit = json.loads(Path(report).read_text(encoding="utf-8"))
            if not audit["instances"] or audit["followedInstances"] != audit["instances"]:
                raise ValueError(f"Incomplete Dave catalog audit in {report}")
        rows = [line.split() for line in log.read_text().splitlines()]
        actual = [list(map(int, row[1:])) for row in rows if row[0] == "T"]
        waits = [int(row[1]) for row in rows if row[0] == "R"]
        sound = [list(map(int, row[1:])) for row in rows if row[0] == "S"]
        errors = []
        palette = bytes(map(int, next(row[1:] for row in rows if row[0] == "P")))
        snapshots = sorted(run.glob("tick*.png"))
        for snapshot in snapshots:
            png = snapshot.read_bytes()
            offset = 8
            while offset + 12 <= len(png):
                size = int.from_bytes(png[offset:offset+4], "big")
                if png[offset+4:offset+8] == b"PLTE":
                    if palette != png[offset+8:offset+8+size]:
                        errors.append(f"{snapshot.name}: display palette differs")
                    break
                offset += size + 12
            else:
                errors.append(f"{snapshot.name}: missing indexed palette")
        codes = {"DRAW_TILE": (1, 3), "DRAW_XOR_SPRITE": (2, 2), "DRAW_PIC": (20, 2),
                 "DRAW_ERASE_DAVE": (22, 0), "DRAW_DAVE": (23, 2), "DRAW_LEVEL_VIEW": (25, 2),
                 "DRAW_VIEW_BORDERS": (26, 0), "DRAW_SET_VIDEO_MODE": (27, 0), "DRAW_PRINT_STRING": (30, 0),
                 "DRAW_CENTERED_WINDOW": (31, 2), "draw_text_window": (32, 4), "DrawChar": (34, 3)}
        draws = [list(map(int, row[1:])) for row in rows if row[0] == "D"]
        # A logical score row is printed as four strings in the original:
        # digits, initials, level and line break. The final frame and all
        # 45 score bytes are compared independently below.
        draws = [op for draw in draws for op in ([[draw[0], 30]] * 4 if draw[1] == 33 else [draw])]
        commands = []
        exits = 0
        for d in records("draws"):
            if d["routine"] == "WaitVBL":
                exits += 1
            if d.get("top"):
                code, count = codes[d["op"] or d["routine"]]
                args = [d["x"], d["y"]] if code == 23 else [d["level"], d["scroll"]] if code == 25 else d["args"]
                if code == 34 and end_level == 10:
                    # The initials cursor uses the current text position.
                    if args[:2] != [19, 10]:
                        raise ValueError(f"Unexpected score cursor position {args}")
                    args = [-1, -1, args[2]]
                commands.append([exits, code] + args[:count])
        if not commands or exits != len(retraces) or len(draws) != len(commands):
            errors.append(f"Draw counts differ ({len(draws)}/{len(commands)})")
        for i, (draw, cmd) in enumerate(zip(draws, commands)):
            if cmd != draw[:len(cmd)]:
                errors.append(f"Draw {i+1}: {draw}, expected {cmd}")
        if waits[:-1] != [r["tick"] for r in retraces]:
            errors.append("WaitVBL tick assignments differ")
        if sound != [[s["tick"], s["sound"]] for s in sounds]:
            errors.append(f"Sound request order differs ({len(sound)}/{len(sounds)})")
        if len(actual) != len(ticks):
            errors.append(f"Tick count differs ({len(actual)}/{len(ticks)})")
        with pixels.open("rb") as file:
            previous = 0
            for i, (row, t) in enumerate(zip(actual, ticks)):
                while previous < len(retraces) and retraces[previous]["tick"] < i + 1:
                    previous += 1
                if row[0] != previous:
                    errors.append(f"Tick {i+1} at retrace {row[0]}, expected {previous}")
                for k, v in zip(fields, row[1:], strict=True):
                    if v != t[k]:
                        errors.append(f"Tick {i+1} {k} {v}, expected {t[k]}")
                frame = file.read(64000)
                if i == 0 and frame != bytes(64000):
                    errors.append("Native startup buffer is not clear")
                if i > 0 and hashlib.sha1(frame).hexdigest() != expected[i]:
                    errors.append(f"Tick {i+1} VGA mismatch")
        if errors:
            raise SystemExit(f"{len(errors)} mismatches\n" + "\n".join(errors[:12]))
        if end_level == 10:
            check_campaign(run, ticks, rows)
        print(f"Matched {len(actual)} tick heads ({len(fields)} fields), {len(expected)-1} VGA frames, {len(commands)} ordered draws, "
              f"{len(retraces)} waits, {len(sounds)} sound requests, {len(snapshots)} PNG palettes; "
              f"final level index {ticks[-1]['level']}, score {ticks[-1]['score']}")


if __name__ == "__main__":
    compare(Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]),
            *map(int, sys.argv[4:6]), *sys.argv[6:])
