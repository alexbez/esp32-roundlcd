# ESP32-S3 / GC9A01 round LCD showcase

PlatformIO + Arduino project for an ESP32-S3-WROOM-1 module on a development
board and a 1.28-inch **240 × 240 GC9A01/GC9A01A SPI display**.
No Wi-Fi, SD card, external image downloads, or PSRAM required.

## Wiring

Disconnect power before wiring. GPIO numbers below are not header positions.
Change `include/display_config.h` to match your actual wiring.

| Display label | ESP32-S3 connection |
| --- | --- |
| VCC | 3V3, if supported by your display breakout |
| GND | GND |
| SCL / CLK / SCK | GPIO12 |
| SDA / DIN / MOSI | GPIO11 |
| CS | GPIO10 |
| DC / D-C | GPIO9 |
| RST / RES | GPIO8 |
| BL / BLK / LED | Follow the particular module's backlight specification |

SDA/SCL on these SPI modules are **not I²C**. No MISO connection is needed.
Use 3.3 V logic; do not apply 5 V to ESP32 GPIOs. These instructions assume a
display breakout with the necessary panel support circuitry, not bare LCD glass.
If using a bare WROOM module, you also need a suitable regulated supply,
boot/reset circuitry, and a programming connection; a development board supplies these.

Backlight GPIO control is disabled by default (`backlight = -1`).
For a breakout with an always-on backlight, no control signal is required.
If its datasheet specifies tying BL to 3.3 V, do so.
Only connect a GPIO to BL if the breakout provides a logic-level control input.
A raw backlight LED needs a suitable current-limited driver/transistor, not direct
GPIO power. For supported control inputs, set `backlight` to a free GPIO
(for example GPIO7), then configure `backlightActiveHigh`.

## Build, upload, and monitor

Install PlatformIO Core or the PlatformIO extension for VS Code. From this folder:

```sh
pio run
pio run --target upload
pio device monitor
```

If there are multiple serial devices, use `pio device list`, then pass
`--upload-port /dev/cu.YOUR_DEVICE` to the upload command and
`--port /dev/cu.YOUR_DEVICE` to the monitor command.
Upload only after checking your board and wiring.
If necessary, hold BOOT, tap RESET, release BOOT, then retry uploading.

The default target is `esp32-s3-devkitc-1`, overridden to a conservative 4 MB
partition/flash layout, with no PSRAM enabled. Check the complete module marking
and carrier board documentation; WROOM-1 alone does not specify its memory size.
A larger-flash module can run this smaller layout. Adapt the board/flash settings
if your board requires them; do not enable PSRAM without matching its actual
type and wiring.

The default serial console uses **native USB CDC**, on the S3's USB D-/D+ pins
(GPIO19/GPIO20), not a UART bridge. If using a USB-to-UART connector instead,
remove `-D ARDUINO_USB_CDC_ON_BOOT=1` from `platformio.ini` and rebuild to use UART0.
The demo starts without waiting for a computer or serial connection.

## Demonstrations

Scenes automatically cycle every nine seconds:

1. RGB color bars, grayscale/channel gradients, one-pixel moving line, edge rings.
2. Animated full-saturation color wheel.
3. Animated line chords and moiré patterns.
4. Circles, rounded rectangles, filled triangles, and nested filled rectangles.
5. Multiple bitmap text sizes, punctuation, colors, and changing numbers.
6. Full-resolution RGB565 sunset landscape, or your custom image.
7. Full-resolution RGB565 ringed planet against a starfield.
8. Analog clock with moving hands (demonstration time, not an RTC/network clock).
9. Animated circular instrument gauge with simulated values.
10. Radar sweep and fading simulated targets.
11. Animated plasma, calculated at 2 × 2 pixel resolution.
12. Rotating perspective wireframe cube.

The two built-in pictures are original procedurally generated raster artwork,
not JPEG/PNG decoders. All frames use a 115,200-byte RGB565 canvas and transfer
as a complete frame. A second 115,200-byte buffer caches the generated picture;
both are allocated in heap RAM and checked at startup.
The linker's static RAM percentage does not include these dynamic buffers.
Buffering prevents visible clear/redraw flicker but is not synchronized to the
panel's scanout, so tearing can still occur.

This is a broad graphics showcase, not an exhaustive controller register test.
RGB565 offers 65,536 addressable colors; the physical round aperture hides the
corners of the controller's square framebuffer. No touch hardware is assumed.

## Serial controls

Use a terminal that sends characters immediately (no line ending needed):

| Key | Action |
| --- | --- |
| `n` / `p` | Next / previous scene |
| Space | Freeze / resume animation and automatic cycling |
| `0`–`9` | Select scenes 1–10 |
| `a` / `b` | Plasma / cube |
| `r` | Rotate by 90 degrees |
| `i` | Toggle display inversion |
| `+` / `-` | Change backlight duty, if GPIO control is configured |
| `h` / `?` | Print help |

Serial output includes measured rendered FPS, average rendering and SPI-transfer
time, and free heap. The configured frame interval caps updates at about 30 FPS;
expensive scenes may run slower. This is not a measurement of LCD refresh rate.

## Display your own image

Export a PPM image (P3 ASCII or P6 binary, 8-bit samples), at most 240 × 240.
For example, with ImageMagick installed separately:

```sh
magick photo.jpg -auto-orient -resize '240x240^' -gravity center -extent 240x240 -depth 8 photo.ppm
python3 tools/image_to_header.py photo.ppm include/custom_image.h
pio run --target upload
```

The dependency-free converter writes a flash-resident RGB565 array. The firmware
automatically detects `include/custom_image.h` and replaces the landscape scene
with your image, centered on black. Smaller images are not scaled; corner content
outside the round aperture will be hidden. Remove that header to restore the
landscape. You do not need ImageMagick if your image editor can export PPM.

Host-side converter tests:

```sh
python3 -m unittest discover -s tests -v
```

## Troubleshooting

- **Blank screen:** verify common ground, power, backlight requirements, CS/DC/RST,
  and MOSI/SCK. Confirm the module really is GC9A01 and not an incompatible driver.
- **Unstable pixels:** shorten wires and lower `spiFrequency` from 40 MHz to
  20 MHz or 10 MHz in `include/display_config.h`.
- **Negative-looking colors:** toggle `i`, then save the correct `inverted` value.
- **Wrong orientation:** press `r`, then save the appropriate `rotation` (0–3).
- **No serial text:** check native USB versus UART configuration above. Press `h`
  after connecting because early boot messages can precede terminal attachment.
- **RAM ERROR:** the demo needs approximately 230 KB of contiguous heap allocations
  across its two buffers. Remove other memory-heavy features if integrating this
  demo into another application.

Compilation and host tests do not verify physical wiring, power, backlight
compatibility, signal integrity, or the actual panel's appearance.
