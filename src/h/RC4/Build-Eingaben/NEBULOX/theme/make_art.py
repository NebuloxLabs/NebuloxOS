"""Generate the original NEBULØX backdrops and the background preview atlas."""

import argparse
from pathlib import Path
from zlib import crc32

import numpy as np
from PIL import Image


W, H = 960, 540
Y, X = np.mgrid[0:H, 0:W].astype(np.float32)
X /= W
Y /= H


def gaussian(value):
    return np.exp(-(value ** 2))


def paint(canvas, weight, rgb):
    canvas += np.broadcast_to(weight, X.shape)[..., None] * rgb


def starfield(canvas, seed, tint, density):
    rng = np.random.default_rng(seed)
    for _ in range(density):
        x = rng.integers(0, W)
        y = rng.integers(0, H)
        value = rng.uniform(0.05, 0.60) ** 2
        canvas[y, x] += np.asarray(tint) * value
        if value > 0.21 and 1 <= x < W - 1 and 1 <= y < H - 1:
            glow = np.asarray(tint) * value * 0.21
            canvas[y - 1:y + 2, x] += glow
            canvas[y, x - 1:x + 2] += glow


def haze(x, y):
    return (0.59 + 0.20 * np.sin(x * 31 + 2 * np.sin(y * 30)) +
            0.13 * np.sin(x * 97 - y * 29) + 0.08 * np.sin((x - y) * 226))


def eclipse():
    image = np.full((H, W, 3), [7., 7., 9.], dtype=np.float32)
    xx = (X - 0.597) * W / H
    yy = Y - 0.433
    radius = np.hypot(xx, yy)
    angle = np.arctan2(yy, xx)
    rim = radius - 0.287
    sun = 0.27 + 0.73 * gaussian((angle + 0.77) / 0.95)
    grain = 0.80 + 0.11 * np.sin(angle * 46) + 0.09 * np.sin(angle * 129 + radius * 100)
    paint(image, sun * gaussian(rim / 0.16), (22, 12, 7))
    paint(image, sun * grain * gaussian(rim / 0.038), (65, 37, 13))
    paint(image, sun * gaussian((rim - 0.004) / 0.007), (180, 128, 74))
    paint(image, (X > 0.60) * gaussian((Y - 0.223) / 0.008) * gaussian((X - 0.70) / 0.3), (46, 28, 15))
    starfield(image, 1961, (188, 171, 148), 950)
    disc = np.clip((rim + 0.007) / 0.011, 0, 1)
    image *= (0.34 + 0.66 * disc)[..., None]
    paint(image, gaussian((Y - .92) / .14) * gaussian((X - .52) / .52), (8, 3, 0))
    return image


def aurora():
    image = np.full((H, W, 3), [3., 11., 20.], dtype=np.float32)
    paint(image, gaussian((Y - .60) / .47) * gaussian((X - .61) / .62), (3, 21, 36))
    starfield(image, 1972, (155, 204, 246), 1550)
    for i, (offset, thick, color) in enumerate(((.06, .084, (13, 52, 73)),
                                                   (0., .052, (9, 116, 82)),
                                                   (-.014, .019, (18, 110, 75)),
                                                   (.115, .031, (20, 54, 98)))):
        path = .39 - .25 * (X - .53) + .088 * np.sin(7.8 * X + i * .48) + .034 * np.sin(18 * X)
        folds = .72 + .17 * np.sin(X * 108 + i) + .11 * np.sin(X * 275 + Y * 28)
        curve = Y - path - offset
        paint(image, gaussian(curve / thick) * gaussian((X - .59) / .52) * folds, color)
        paint(image, gaussian((curve + .02) / .006) * .34 * gaussian((X - .60) / .48), color)
    for i, (height, shade) in enumerate(((.795, (11, 27, 39)), (.858, (6, 18, 28)), (.927, (3, 10, 19)))):
        line = height - .069 * np.abs(np.sin(X * (13 + i * 3) + i)) - .042 * np.abs(np.sin(X * 31 + i))
        alpha = np.clip((Y - line) * 260, 0, 1)[..., None]
        image = image * (1 - alpha) + np.asarray(shade) * alpha
    return image


def crimson():
    image = np.full((H, W, 3), [10., 9., 13.], dtype=np.float32)
    angle = np.arctan2((Y - .49), (X - .58) * 1.77)
    radius = np.hypot((X - .58) * 1.77, Y - .49)
    tunnel = np.maximum(abs(np.cos(angle)), abs(np.sin(angle))) * radius
    ribs = .5 + .5 * np.cos(np.log1p(tunnel * 24) * 22)
    weave = (.5 + .5 * np.cos((X + .83 * Y) * 940)) * (.5 + .5 * np.sin((X - Y) * 822))
    paint(image, 0.7 * weave, (7, 6, 8))
    paint(image, gaussian(tunnel / .62) * (0.45 + 0.55 * haze(X, Y)), (37, 4, 11))
    paint(image, ribs ** 13 * np.clip(tunnel * 3, 0, 1) * .68, (58, 4, 9))
    lanes = gaussian((np.sin(angle * 4) - .52) / .035) * np.clip((tunnel - .08) * 2.6, 0, 1)
    paint(image, lanes * (0.75 + 0.25 * ribs), (113, 10, 23))
    paint(image, gaussian((Y - (.79 - .23 * X)) / .009) * gaussian((X - .62) / .50), (73, 8, 19))
    return image


def galaxy():
    image = np.full((H, W, 3), [7., 8., 25.], dtype=np.float32)
    xx, yy = (X - 0.55) * 1.77, Y - 0.47
    u, v = xx * .87 - yy * .49, xx * .49 + yy * .87
    radius = np.hypot(u, v * 3.0)
    angle = np.arctan2(v * 3, u)
    cloud = haze(X + .66 * Y, Y) * haze(X, Y + .3 * X)
    paint(image, gaussian(u / .81) * gaussian(v / .31) * cloud, (105, 52, 176))
    arms = .57 + .43 * np.sin(angle * 3 + radius * 10 + .55 * np.sin(radius * 16))
    paint(image, gaussian((radius - .20) / .63) * arms * cloud, (75, 63, 126))
    paint(image, gaussian(v / .035) * gaussian(u / .21), (122, 87, 127))
    for i, (ring, color) in enumerate(((.61, (91, 83, 174)), (.71, (52, 130, 168)), (.85, (77, 48, 158)))):
        phase = .4 + .6 * gaussian((angle + .5 - i * .51) / 1.25)
        paint(image, gaussian((radius - ring) / .018) * phase, color)
    starfield(image, 2026, (176, 183, 225), 2850)
    return image


def grade(image, seed):
    rng = np.random.default_rng(seed)
    edge = np.hypot((X - .52) * 1.12, (Y - .42) * 1.08)
    image *= (1 - .48 * edge ** 1.7)[..., None]
    image += rng.uniform(-1.65, 1.65, (H, W, 1))
    return Image.fromarray(np.clip(image, 0, 255).astype(np.uint8))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('blue', type=Path)
    parser.add_argument('destination', type=Path)
    parser.add_argument('--complete', action='store_true')
    args = parser.parse_args()
    args.destination.mkdir(exist_ok=True, parents=True)
    recipes = [eclipse, aurora]
    if args.complete:
        recipes.extend((crimson, galaxy))
    with Image.open(args.blue) as reference:
        previews = [reference.convert('RGB').resize((144, 81), Image.Resampling.LANCZOS)]
    for i, recipe in enumerate(recipes):
        bitmap = grade(recipe(), 10 + i)
        bitmap.save(args.destination / f'{recipe.__name__}.jpg', quality=88, optimize=True, subsampling=0)
        previews.append(bitmap.resize((144, 81), Image.Resampling.LANCZOS))
    atlas = Image.new('RGB', (144 * len(previews), 81))
    for column, preview in enumerate(previews):
        atlas.paste(preview, (144 * column, 0))
    atlas.save(args.destination / 'previews.jpg', quality=88, optimize=True, subsampling=0)
    rows = ['#pragma once', '#include <cstdint>', '', 'namespace themes::art {']
    for path in sorted(args.destination.glob('*.jpg')):
        rows.append(f'inline constexpr std::uint32_t {path.stem} = 0x{crc32(path.read_bytes()):08X}u;')
    rows.append('} // namespace themes::art')
    args.destination.parent.joinpath('theme_asset_checks.hpp').write_text('\n'.join(rows) + '\n', encoding='ascii', newline='\n')


if __name__ == '__main__':
    main()
