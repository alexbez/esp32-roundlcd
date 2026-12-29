#!/usr/bin/env python3
"""Convert an 8-bit P6 or P3 PPM image into an Adafruit GFX RGB565 header."""

import argparse
from pathlib import Path


def read_ppm(data):
    """Read PPM without treating binary pixel bytes as header whitespace."""
    position = 0

    def token():
        nonlocal position
        while position < len(data):
            if data[position] in b" \t\r\n\v\f":
                position += 1
            elif data[position] == ord("#"):
                while position < len(data) and data[position] not in b"\r\n":
                    position += 1
            else:
                break
        start = position
        while position < len(data) and data[position] not in b" \t\r\n\v\f#":
            position += 1
        if start == position:
            raise ValueError("Incomplete PPM header or pixel data")
        return data[start:position]

    magic = token()
    if magic not in (b"P3", b"P6"):
        raise ValueError("Expected a P3 or P6 PPM image")
    width, height, maximum = int(token()), int(token()), int(token())
    if not (1 <= width <= 240 and 1 <= height <= 240):
        raise ValueError("Resize the image to at most 240 x 240 before converting")
    if not 1 <= maximum <= 255:
        raise ValueError("Only 8-bit PPM samples (maxval 1..255) are supported")
    count = width * height * 3
    if magic == b"P6":
        if position >= len(data) or data[position] not in b" \t\r\n\v\f":
            raise ValueError("Missing separator before P6 raster")
        # Accept CRLF headers without consuming whitespace-valued pixel bytes.
        separator = 2 if data[position:position + 2] == b"\r\n" else 1
        samples = list(data[position + separator:])
        if len(samples) != count:
            raise ValueError("P6 raster size does not match image dimensions")
    else:
        samples = [int(token()) for _ in range(count)]
        try:
            token()
        except ValueError:
            pass
        else:
            raise ValueError("Extra samples after P3 raster")
    if any(sample < 0 or sample > maximum for sample in samples):
        raise ValueError("Pixel sample outside maxval range")
    samples = [sample * 255 // maximum for sample in samples]
    pixels = [
        ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
        for r, g, b in zip(samples[::3], samples[1::3], samples[2::3])
    ]
    return width, height, pixels


def make_header(width, height, pixels):
    rows = [
        "    " + ", ".join(f"0x{pixel:04x}" for pixel in pixels[i:i + 12]) + ","
        for i in range(0, len(pixels), 12)
    ]
    return "\n".join([
        "#pragma once",
        "#include <Arduino.h>",
        "",
        "namespace custom_image {",
        f"constexpr int16_t width = {width};",
        f"constexpr int16_t height = {height};",
        "const uint16_t pixels[] PROGMEM = {",
        *rows,
        "};",
        "}  // namespace custom_image",
        "",
    ])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="P3/P6 PPM, at most 240 x 240")
    parser.add_argument("output", type=Path, help="Usually include/custom_image.h")
    args = parser.parse_args()
    try:
        width, height, pixels = read_ppm(args.input.read_bytes())
        args.output.write_text(make_header(width, height, pixels))
    except (OSError, ValueError) as error:
        parser.exit(1, f"Conversion failed: {error}\n")
    print(f"Wrote {width} x {height} RGB565 image to {args.output}")


if __name__ == "__main__":
    main()
