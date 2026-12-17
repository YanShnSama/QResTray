"""Generate the multi-resolution application/tray icon with Pillow.

Usage (from the QResTray directory):
    python resources/generate_icon.py
"""

from pathlib import Path

from PIL import Image, ImageDraw


S = 1024
ROOT = Path(__file__).resolve().parent


def draw_chevron(name: str, points: list[tuple[int, int]]) -> None:
    """Create a small anti-aliased chevron PNG used by the Qt stylesheet."""
    canvas = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    draw = ImageDraw.Draw(canvas)
    color = (103, 123, 143, 255)
    half_width = 4
    draw.line(points, fill=color, width=half_width * 2, joint="curve")
    for x, y in points:
        draw.ellipse((x - half_width, y - half_width, x + half_width, y + half_width), fill=color)

    ui_dir = ROOT / "ui"
    ui_dir.mkdir(exist_ok=True)
    canvas.resize((16, 16), Image.Resampling.LANCZOS).save(ui_dir / name)


def rounded_mask(size: int, radius: int) -> Image.Image:
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, size - 1, size - 1), radius=radius, fill=255)
    return mask


def mix(top: tuple[int, int, int], bottom: tuple[int, int, int], t: float) -> tuple[int, int, int]:
    return tuple(round(a + (b - a) * t) for a, b in zip(top, bottom))


def main() -> None:
    # A bold blue rounded tile stays readable on both dark and light Windows taskbars.
    gradient = Image.new("RGBA", (S, S))
    pixels = gradient.load()
    top = (30, 136, 225)
    bottom = (10, 57, 110)
    for y in range(S):
        for x in range(S):
            t = min(1.0, max(0.0, (0.72 * y + 0.28 * x) / (S - 1)))
            pixels[x, y] = (*mix(top, bottom, t), 255)
    tile = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    tile.paste(gradient, (0, 0), rounded_mask(S, 214))

    draw = ImageDraw.Draw(tile)
    white = (250, 253, 255, 255)
    cyan = (143, 234, 255, 255)

    # Monitor body: generous strokes keep it recognizable at 16x16.
    left, top_y, right, bottom_y = 150, 218, 874, 718
    draw.rounded_rectangle((left, top_y, right, bottom_y), radius=78, fill=(9, 39, 76, 245),
                           outline=white, width=62)
    # Stand and foot.
    draw.rounded_rectangle((448, 720, 576, 824), radius=22, fill=white)
    draw.rounded_rectangle((302, 802, 722, 874), radius=36, fill=white)

    # Opposing arrows: left/top and right/bottom, symbolizing switching between modes.
    arrow_y_top, arrow_y_bottom = 392, 540
    draw.line((322, arrow_y_top, 704, arrow_y_top), fill=cyan, width=54)
    draw.polygon([(306, arrow_y_top), (426, arrow_y_top - 92), (426, arrow_y_top + 92)], fill=cyan)
    draw.line((320, arrow_y_bottom, 702, arrow_y_bottom), fill=white, width=54)
    draw.polygon([(718, arrow_y_bottom), (598, arrow_y_bottom - 92), (598, arrow_y_bottom + 92)], fill=white)

    master = tile.resize((256, 256), Image.Resampling.LANCZOS)
    master.save(ROOT / "app_256.png")
    master.save(
        ROOT / "app.ico",
        format="ICO",
        sizes=[(16, 16), (20, 20), (24, 24), (32, 32), (40, 40), (48, 48), (64, 64), (128, 128), (256, 256)],
    )
    draw_chevron("chevron-down.png", [(14, 22), (32, 40), (50, 22)])
    draw_chevron("chevron-up.png", [(14, 42), (32, 24), (50, 42)])
    draw_chevron("chevron-right.png", [(22, 14), (40, 32), (22, 50)])
    print(f"Wrote {ROOT / 'app.ico'} and {ROOT / 'app_256.png'}")


if __name__ == "__main__":
    main()
