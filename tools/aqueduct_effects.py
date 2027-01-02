"""Draw the moving parts of Aqueduct: cut gems that turn, and fire. Each strip loops without a seam."""

import math

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

SIDE = 128


def strip(frames):
    picture = Image.new("RGBA", (SIDE * len(frames), SIDE))
    for index, frame in enumerate(frames):
        picture.paste(frame, (SIDE * index, 0))
    return picture


def gem(dark, body, light, frames=16):
    """A brilliant cut with eight sides. An eighth of a turn brings it back to where it started."""
    scale, sides = 3, 8
    size = SIDE * scale
    ring = lambda radius, height, shift: [
        (radius * math.cos((i + shift) * math.tau / sides), height, radius * math.sin((i + shift) * math.tau / sides))
        for i in range(sides)]
    table, girdle, point = ring(.56, .44, 0), ring(1., .1, .5), (0., -.86, 0.)
    facets = [table]
    for i in range(sides):
        after = (i + 1) % sides
        facets += [[table[i], table[after], girdle[i]], [girdle[i - 1], table[i], girdle[i]], [girdle[i], girdle[after], point]]
    dark, body, light = (np.array(c, float) for c in (dark, body, light))
    tilt = math.radians(20)

    def turned(vertex, angle):
        x, y, z = vertex
        x, z = x * math.cos(angle) + z * math.sin(angle), z * math.cos(angle) - x * math.sin(angle)
        return np.array((x, y * math.cos(tilt) + z * math.sin(tilt), z * math.cos(tilt) - y * math.sin(tilt)))

    def place(vertex):
        return size / 2 + vertex[0] * size * .4, size * .47 - vertex[1] * size * .43

    lamp = np.array((-.45, .75, .5)) / np.linalg.norm((-.45, .75, .5))
    result = []
    for frame in range(frames):
        angle = frame / frames * math.tau / sides
        picture = Image.new("RGBA", (size, size))
        outline = Image.new("L", (size, size))
        draw, edge = ImageDraw.Draw(picture), ImageDraw.Draw(outline)
        shown = []
        for facet in facets:
            corners = [turned(v, angle) for v in facet]
            normal = np.cross(corners[1] - corners[0], corners[2] - corners[0])
            normal /= np.linalg.norm(normal)
            if np.dot(normal, np.mean(corners, axis=0)) < 0:
                normal = -normal
            if normal[2] > .01:
                shown.append((corners, normal))
        for corners, normal in shown:
            edge.polygon([place(v) for v in corners], fill=255)
        for corners, normal in shown:
            # What a facet mirrors changes fast as it turns. That is the fire of the stone.
            mirror = 2 * normal[2] * normal - np.array((0, 0, 1))
            glint = max(0., float(np.dot(mirror, lamp))) ** 7
            bands = .5 + .5 * math.sin(9. * mirror[0] + 6.5 * mirror[1] + 1.)
            value = .16 + .5 * bands + .24 * max(0., float(np.dot(normal, lamp)))
            color = dark + (body - dark) * min(1., value * 1.5) + (light - body) * max(0., value - .55) * 1.6
            color = np.clip(color + (255 - color) * min(1., glint * 1.15), 0, 255)
            points = [place(v) for v in corners]
            draw.polygon(points, fill=(*color.astype(int), 255))
            draw.line(points + points[:1], fill=(*np.clip(color * .6 + light * .4, 0, 255).astype(int), 255), width=scale)
        thick = outline.filter(ImageFilter.MaxFilter(6 * scale + 1))
        under = Image.new("RGBA", (size, size), (*(dark * .28).astype(int), 255))
        under.putalpha(thick)
        under.alpha_composite(picture)
        # Two glints that open and close once in the loop.
        sparks = Image.new("RGBA", (size, size))
        pen = ImageDraw.Draw(sparks)
        for x, y, phase, reach in ((.3, .3, .15, .13), (.66, .43, .65, .09)):
            power = max(0., math.cos((frame / frames - phase) * math.tau)) ** 3
            long, thin = size * reach * power, size * .016 * power
            if long < 2:
                continue
            x, y = x * size, y * size
            pen.polygon([(x, y - long), (x + thin, y - thin), (x + long, y), (x + thin, y + thin),
                         (x, y + long), (x - thin, y + thin), (x - long, y), (x - thin, y - thin)], fill=(255, 255, 255, 255))
        under.alpha_composite(sparks)
        result.append(under.resize((SIDE, SIDE), Image.Resampling.LANCZOS))
    return strip(result)


def noise(x, y, columns, rows, seed):
    """Smooth noise that repeats after so many columns and rows."""
    grid = np.random.default_rng(seed).random((rows, columns))
    left, top = np.floor(x).astype(int), np.floor(y).astype(int)
    u, v = x - left, y - top
    u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
    at = lambda dx, dy: grid[(top + dy) % rows, (left + dx) % columns]
    return (at(0, 0) * (1 - u) + at(1, 0) * u) * (1 - v) + (at(0, 1) * (1 - u) + at(1, 1) * u) * v


def fire(frames=24):
    """Flames that rise for the whole loop. The left side goes on where the right side ends."""
    scale = 2
    size = SIDE * scale
    rows, columns = np.mgrid[0:size, 0:size]
    x, up = (columns + .5) / size, 1 - (rows + .5) / size
    ramp = [(.0, (122, 14, 20)), (.16, (214, 36, 22)), (.34, (250, 104, 18)), (.55, (255, 180, 26)),
            (.78, (255, 232, 96)), (1., (255, 252, 222))]
    stops = np.array([s for s, _ in ramp])
    colors = np.array([c for _, c in ramp], float)
    result = []
    for frame in range(frames):
        time = frame / frames
        sway = .11 * (noise(x * 2, -up * 2 + time * 4, 2, 4, 3) - .5) * up * 2
        flow = x + sway
        # Each layer rises by whole repeats of itself in one loop.
        shape = (.5 * noise(flow * 3, -up * 2.2 + time * 6 + 50, 3, 6, 11)
                 + .32 * noise(flow * 6, -up * 4 + time * 12 + 50, 6, 12, 12)
                 + .18 * noise(flow * 12, -up * 7 + time * 24 + 50, 12, 24, 13))
        heat = 1.5 * shape + .3 - .95 * up ** 1.1
        heat += .18 * np.clip(.35 - up, 0, 1) / .35
        heat -= .9 * np.clip(up - .78, 0, 1) / .22  # no flame is cut off at the top
        value = np.clip((heat - .28) / .72, 0, 1)
        rgb = np.stack([np.interp(value, stops, colors[:, c]) for c in range(3)], axis=-1)
        alpha = np.clip((heat - .26) / .05, 0, 1)
        picture = np.dstack([rgb, alpha * 255]).astype(np.uint8)
        result.append(Image.fromarray(picture, "RGBA").resize((SIDE, SIDE), Image.Resampling.LANCZOS))
    return strip(result)


STRIPS = {
    "crystal-blue": lambda: gem((6, 42, 120), (28, 152, 236), (190, 246, 255)),
    "crystal-red": lambda: gem((104, 4, 34), (232, 32, 66), (255, 196, 200)),
    "fire": fire,
}
