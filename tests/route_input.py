"""Reconstruct held keys and same-retrace taps from a DOS oracle capture."""
from pathlib import Path


KEYS = ("space", "right", "pageup", "left", "up", "lalt", "lctrl", "down", "home", "end")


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
