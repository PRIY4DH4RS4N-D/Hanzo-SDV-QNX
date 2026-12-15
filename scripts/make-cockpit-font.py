"""Generate the cockpit's antialiased C font atlas using Pillow and Barlow."""

import argparse
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


def encode_runs(pixels):
    pixels = [min(15, (pixel + 8) // 17) for pixel in pixels]
    encoded = []
    cursor = 0
    while cursor < len(pixels):
        length = 1
        while (length < 16 and cursor + length < len(pixels)
               and pixels[cursor + length] == pixels[cursor]):
            length += 1
        encoded.append((length - 1) * 16 + pixels[cursor])
        cursor += length
    return encoded


def make_face(source, size, chars, data):
    font = ImageFont.truetype(source, size)
    glyphs = []
    for char in chars:
        left, top, right, bottom = font.getbbox(char, anchor="ls")
        width, height = right - left, bottom - top
        start = len(data)
        if width and height:
            image = Image.new("L", (width, height))
            ImageDraw.Draw(image).text((-left, -top), char, anchor="ls", font=font, fill=255)
            data.extend(encode_runs(image.tobytes()))
        glyphs.append((start, left, top, width, height, round(font.getlength(char))))
    return glyphs, font.getmetrics()[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("barlow", type=Path)
    parser.add_argument("condensed", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    data = []
    faces = []
    for size in (15, 20, 26, 34):
        faces.append(make_face(args.barlow, size, [chr(c) for c in range(32, 127)], data))
    faces.append(make_face(args.condensed, 118, "0123456789", data))
    faces.append(make_face(args.condensed, 103, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", data))

    with args.output.open("w", encoding="utf-8", newline="\n") as out:
        print("/* Generated using scripts/make-cockpit-font.py. See assets/Barlow-OFL.txt. */", file=out)
        print("static const unsigned char font_pixels[] = {", file=out)
        for offset in range(0, len(data), 24):
            print("    " + ",".join(str(value) for value in data[offset:offset + 24]) + ",", file=out)
        print("};", file=out)
        for index, (glyphs, _) in enumerate(faces):
            print(f"static const Glyph font_{index}[] = {{", file=out)
            for glyph in glyphs:
                print("    {" + ", ".join(map(str, glyph)) + "},", file=out)
            print("};", file=out)
        print("static const Font faces[] = {", file=out)
        for index, (glyphs, ascent) in enumerate(faces):
            first = (32, 32, 32, 32, ord("0"), ord("A"))[index]
            print(f"    {{font_{index}, {first}, {len(glyphs)}, {ascent}}},", file=out)
        print("};", file=out)


if __name__ == "__main__":
    main()
