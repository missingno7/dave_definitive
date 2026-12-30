"""Verify game-only Dave simulation against a local DOS route capture."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from route_input import check_campaign, samples

FIELDS = ("game_state score lives level player_x player_y view_column dave_state game_over "
          "has_gun got_trophy has_jetpack jetpack_fuel level_done death_timer input_dir dave_facing").split()


def records(run, name):
    return [json.loads(row) for row in (run / (name + ".jsonl")).read_text().splitlines()]


def compare(exe, data, run, end_level=1, end_score=3200):
    summary = json.loads((run / "summary.json").read_text())
    ticks, retraces, sounds = (records(run, name) for name in ("ticks", "retraces", "sounds"))
    if hashlib.sha1((data / "DAVE.EXE").read_bytes()).hexdigest() != summary["files"]["DAVE.EXE"]["sha1"]:
        raise ValueError("DAVE.EXE differs from the DOS capture")
    if (summary["video"] != "vga" or len(ticks) != summary["ticks"] or not ticks or
            len(retraces) != summary["retraces"] or len(sounds) != summary["sound_requests"] or
            ticks[-1]["level"] != end_level or ticks[-1]["score"] != end_score):
        raise ValueError(f"Expected a complete VGA route ending at level index {end_level} with score exactly {end_score}")
    flags = samples(run, retraces)
    with tempfile.TemporaryDirectory() as work:
        trace = Path(work) / "trace"
        subprocess.run([exe, str(data / "DAVE.EXE"), str(trace)],
                       input="\n".join(map(str, flags)), text=True, check=True)
        rows = [line.split() for line in trace.read_text().splitlines()]
        state = [[int(v) for v in row[1:]] for row in rows if row[0] == "T"]
        waits = [int(row[1]) for row in rows if row[0] == "R"]
        audio = [[int(v) for v in row[1:]] for row in rows if row[0] == "S"]
        errors = []
        if waits[:-1] != [row["tick"] for row in retraces]:
            errors.append("WaitVBL positions differ")
        if audio != [[row["tick"], row["sound"]] for row in sounds]:
            errors.append(f"sound event order differs ({len(audio)}/{len(sounds)})")
        if len(state) != len(ticks):
            errors.append(f"tick heads differ ({len(state)}/{len(ticks)})")
        for i, (actual, expected) in enumerate(zip(state, ticks)):
            for field, value in zip(FIELDS, actual[1:], strict=True):
                if value != expected[field]:
                    errors.append(f"tick {i + 1} {field} differs")
                    break
        if errors:
            raise SystemExit("\n".join(errors[:12]))
        if end_level == 10:
            check_campaign(run, ticks, rows)
        print(f"Logic only: matched {len(state)} tick heads, {len(retraces)} waits, {len(sounds)} sounds; "
              f"final level index {ticks[-1]['level']}, score {ticks[-1]['score']}")


if __name__ == "__main__":
    compare(Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3]),
            *(map(int, sys.argv[4:]) if len(sys.argv) > 4 else ()))
