"""Pack the original transparent vehicle render into the cockpit framebuffer format."""

import argparse
from pathlib import Path
from struct import iter_unpack

from PIL import Image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    with Image.open(args.image) as source:
        sprite = source.convert("RGBA")
    bounds = sprite.getchannel("A").getbbox()
    if not bounds:
        raise ValueError("The vehicle image has no visible pixels")
    sprite = sprite.crop(bounds)
    sprite.thumbnail((165, 92), Image.Resampling.LANCZOS)
    packed = [
        (((alpha + 8) // 17) << 24) | (red << 16) | (green << 8) | blue
        if alpha >= 9 else 0
        for red, green, blue, alpha in iter_unpack("BBBB", sprite.tobytes())
    ]

    with args.output.open("w", encoding="utf-8", newline="\n") as out:
        print("/* Generated from assets/corex-vehicle-red.png. */", file=out)
        print(f"enum {{ VEHICLE_W = {sprite.width}, VEHICLE_H = {sprite.height} }};", file=out)
        print("static const uint32_t vehicle_pixels[] = {", file=out)
        for index in range(0, len(packed), 12):
            print("    " + ", ".join(f"0x{pixel:08x}" for pixel in packed[index:index + 12]) + ",", file=out)
        print("};", file=out)


if __name__ == "__main__":
    main()
