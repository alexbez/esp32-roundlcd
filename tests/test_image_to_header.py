import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location(
    "image_to_header", Path(__file__).resolve().parents[1] / "tools/image_to_header.py"
)
converter = importlib.util.module_from_spec(spec)
spec.loader.exec_module(converter)


class ImageConversionTests(unittest.TestCase):
    def test_primary_colors(self):
        self.assertEqual(
            converter.read_ppm(b"P3\n3 1\n255\n255 0 0  0 255 0  0 0 255\n"),
            (3, 1, [0xF800, 0x07E0, 0x001F]),
        )

    def test_binary_whitespace_pixels_are_preserved(self):
        raster = bytes([10, 32, 35, 255, 255, 255])
        self.assertEqual(
            converter.read_ppm(b"P6\n2 1\n255\n" + raster),
            (2, 1, [0x0904, 0xFFFF]),
        )

    def test_comments_scaling_and_crlf(self):
        self.assertEqual(
            converter.read_ppm(b"P6\r\n# example\r\n1 1\r\n15\r\n\x0f\x00\x0f"),
            (1, 1, [0xF81F]),
        )

    def test_ascii_comments(self):
        self.assertEqual(
            converter.read_ppm(b"P3 # type\n1 1\n255\n255 # red\n0 0 # end"),
            (1, 1, [0xF800]),
        )

    def test_invalid_images(self):
        for data in (
            b"", b"P5\n1 1\n255\n\x00", b"P3\n241 1\n255\n",
            b"P3\n0 1\n255\n", b"P3\n1 1\n65535\n0 0 0",
            b"P3\n1 1\n255\n256 0 0", b"P3\n1 1\n255\n-1 0 0",
            b"P3\n1 1\n255\n0 0", b"P3\n1 1\n255\n0 0 0 1",
            b"P6\n1 1\n255\n\x00\x00", b"P6\n1 1\n15\n\xff\x00\x00",
        ):
            with self.subTest(data=data), self.assertRaises(ValueError):
                converter.read_ppm(data)

    def test_header(self):
        header = converter.make_header(1, 1, [0xF800])
        self.assertIn("namespace custom_image", header)
        self.assertIn("width = 1;", header)
        self.assertIn("pixels[] PROGMEM", header)
        self.assertIn("0xf800,", header)


if __name__ == "__main__":
    unittest.main()
