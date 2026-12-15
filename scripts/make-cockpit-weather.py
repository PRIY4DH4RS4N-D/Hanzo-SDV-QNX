"""Pack registered HANZO background plates into the native RGB565 atlas."""
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
PLATES = ("track-day", "test-track", "track-winter", "track-autumn", "track-rain")
WIDTH, HEIGHT = 768, 432

with (ROOT / "src" / "cockpit_weather_atlas.inc").open("w", encoding="ascii") as out:
    out.write(f"enum {{ WEATHER_W = {WIDTH}, WEATHER_H = {HEIGHT} }};\n")
    for i, name in enumerate(PLATES):
        image = Image.open(ROOT / "assets" / f"{name}.png").convert("RGB")
        image = image.resize((WIDTH, HEIGHT), Image.Resampling.LANCZOS)
        words = [(r >> 3) << 11 | (g >> 2) << 5 | (b >> 3) for r, g, b in image.getdata()]
        out.write(f"static const uint16_t weather_plate_{i}[] = {{\n")
        for offset in range(0, len(words), 20):
            out.write("    " + ",".join(f"0x{word:04x}" for word in words[offset:offset+20]) + ",\n")
        out.write("};\n")
