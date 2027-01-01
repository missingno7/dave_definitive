"""Reconstruct held keys and same-retrace taps from a DOS oracle capture."""
from itertools import groupby
from pathlib import Path


KEYS = ("space", "right", "pageup", "left", "up", "lalt", "lctrl", "down", "home", "end", "enter")


def samples(run, retraces):
    held = []
    for row in retraces:
        mask = 0
        for key in row["script_keys"]:
            try:
                mask |= 1 << KEYS.index(key)
            except ValueError as error:
                raise ValueError(f"Unmapped route key: {key}") from error
        held.append(mask)

    events = {}
    for line in (Path(run) / "script.txt").read_text().splitlines():
        item = line.split()
        if len(item) != 3 or item[1] not in ("keydown", "keyup"):
            continue
        try:
            key = KEYS.index(item[2])
        except ValueError as error:
            raise ValueError(f"Unmapped scripted key: {item[2]}") from error
        events.setdefault((int(item[0]), key), set()).add(item[1])

    taps = [0] * len(retraces)
    ordered = sorted((time, key) for time, key in events)
    previous_ms = 0.0
    next_event = 0
    for i, retrace in enumerate(retraces):
        current_ms = retrace["emulated_ms"]
        while next_event < len(ordered) and ordered[next_event][0] <= current_ms:
            time, key = ordered[next_event]
            if time > previous_ms and events[(time, key)] == {"keydown", "keyup"}:
                taps[i] |= 1 << key
            next_event += 1
        previous_ms = current_ms
    # Keep one integer per sample. Old held-only streams still work.
    return [0, *(down | (tap << 16) for down, tap in zip(held, taps, strict=True))]


def check_campaign(run, ticks, rows):
    # The bonus in level 5 reuses level 2. Require the complete detour,
    # every normal trophy, the win marker and a return to the title.
    groups = [(key, list(group)) for key, group in groupby(
        ticks, key=lambda t: (t["level"], t["in_warp_zone"]))]
    route = [(i, 0) for i in range(5)] + [(1, 1)] + [(i, 0) for i in range(4, 11)]
    if [key for key, _ in groups] != route or ticks[-1]["game_state"] != 3:
        raise ValueError("Incomplete campaign or missing return to title")
    for level in range(10):
        if not any(t["got_trophy"] for key, group in groups if key == (level, 0) for t in group):
            raise ValueError(f"No trophy on level {level + 1}")
    scores = [bytes(map(int, row[1:])) for row in rows if row[0] == "H"]
    if len(scores) != 1 or scores[0] != (run / "game" / "DSCORES.DAV").read_bytes():
        raise ValueError("Saved score table differs from DOS")
    print("All ten levels, level 5 warp and saved score table match")


if __name__ == "__main__":
    import json
    import subprocess
    import sys
    import tempfile

    exe, data, capture = sys.argv[1:]
    run = Path(capture)
    retraces = [json.loads(row) for row in (run / "retraces.jsonl").read_text().splitlines()]
    with tempfile.TemporaryDirectory(dir=Path.cwd(), prefix="independence-") as work:
        subprocess.run([exe, data, Path(work) / "pack"],
                       input="\n".join(map(str, samples(run, retraces))), text=True, check=True)
