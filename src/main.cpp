#include <Arduino.h>
#include <Adafruit_GC9A01A.h>
#include <Adafruit_GFX.h>
#include <SPI.h>
#include <math.h>
#include "display_config.h"
#if __has_include("custom_image.h")
#include "custom_image.h"
#define HAS_CUSTOM_IMAGE 1
#endif

// The explicit SPI instance allows arbitrary routing on ESP32-S3.
Adafruit_GC9A01A display(&SPI, config::dc, config::cs, config::reset);
GFXcanvas16 canvas(config::width, config::height);

namespace {
constexpr float pi = 3.14159265359f;
constexpr uint16_t black = 0x0000;
constexpr uint16_t white = 0xffff;
constexpr uint16_t cyan = 0x07ff;
constexpr uint16_t orange = 0xfd20;
constexpr uint16_t dim = 0x2104;
constexpr uint8_t sceneCount = 12;
const char *const sceneNames[sceneCount] = {
    "Color calibration", "Spectrum wheel", "Lines and moire",
    "Shapes", "Typography", "Landscape image", "Planet image",
    "Analog clock", "Instrument gauge", "Radar", "Plasma", "Wireframe cube"
};

uint8_t scene = 0;
uint8_t rotation = config::rotation;
uint8_t brightness = config::brightness;
bool paused = false;
bool inverted = config::inverted;
bool dirty = true;
uint32_t sceneStarted = 0;
uint32_t pausedAt = 0;
uint32_t lastFrame = 0;
uint32_t statsAt = 0;
uint32_t frames = 0;
uint64_t renderUs = 0;
uint64_t transferUs = 0;
// A cached RGB565 image makes static images cheap to restore.
uint16_t *imageBuffer = nullptr;
int imageScene = -1;

uint16_t rgb(int r, int g, int b) {
  return display.color565(constrain(r, 0, 255), constrain(g, 0, 255),
                          constrain(b, 0, 255));
}

uint16_t hsv(float hue, float saturation = 1.0f, float value = 1.0f) {
  hue -= floorf(hue);
  float h = hue * 6.0f;
  int sector = static_cast<int>(h);
  float f = h - sector;
  float p = value * (1.0f - saturation);
  float q = value * (1.0f - saturation * f);
  float t = value * (1.0f - saturation * (1.0f - f));
  float r = 0, g = 0, b = 0;
  switch (sector % 6) {
    case 0: r = value; g = t; b = p; break;
    case 1: r = q; g = value; b = p; break;
    case 2: r = p; g = value; b = t; break;
    case 3: r = p; g = q; b = value; break;
    case 4: r = t; g = p; b = value; break;
    default: r = value; g = p; b = q; break;
  }
  return rgb(r * 255, g * 255, b * 255);
}

void text(const char *label, int y, uint8_t size = 1, uint16_t color = white) {
  canvas.setFont(nullptr);
  canvas.setTextSize(size);
  canvas.setTextColor(color);
  int16_t x1, y1;
  uint16_t w, h;
  canvas.getTextBounds(label, 0, y, &x1, &y1, &w, &h);
  canvas.setCursor((240 - static_cast<int>(w)) / 2 - x1, y);
  canvas.print(label);
}

void polarLine(float angle, float inner, float outer, uint16_t color,
               int cx = 120, int cy = 120) {
  float x = sinf(angle), y = -cosf(angle);
  canvas.drawLine(cx + x * inner, cy + y * inner,
                  cx + x * outer, cy + y * outer, color);
}

void footer(const char *label) {
  canvas.fillRoundRect(43, 194, 154, 24, 10, black);
  text(label, 202);
}

void colorCalibration(float time) {
  const uint16_t bars[] = {white, 0xffe0, cyan, 0x07e0, 0xf81f, 0xf800, 0x001f, black};
  for (int x = 0; x < 240; ++x) {
    canvas.drawFastVLine(x, 0, 115, bars[x / 30]);
    int v = x * 255 / 239;
    canvas.drawFastVLine(x, 115, 30, rgb(v, v, v));
    canvas.drawFastVLine(x, 145, 22, rgb(v, 0, 0));
    canvas.drawFastVLine(x, 167, 22, rgb(0, v, 0));
    canvas.drawFastVLine(x, 189, 51, rgb(0, 0, v));
  }
  canvas.fillRoundRect(48, 75, 144, 32, 6, black);
  text("RGB / GRAY", 85, 2);
  canvas.drawCircle(120, 120, 118, white);
  canvas.drawCircle(120, 120, 116, black);
  // Moving one-pixel crosshair for checking panel response.
  int x = 32 + static_cast<int>(time * 35) % 176;
  canvas.drawFastVLine(x, 112, 78, white);
}

void spectrum(float time) {
  uint16_t *pixels = canvas.getBuffer();
  for (int y = 0; y < 240; ++y) {
    for (int x = 0; x < 240; ++x) {
      float dx = x - 119.5f, dy = y - 119.5f;
      float radius = sqrtf(dx * dx + dy * dy);
      pixels[y * 240 + x] = radius < 119
          ? hsv(atan2f(dy, dx) / (2 * pi) + time * 0.04f,
                radius / 119, 1) : black;
    }
  }
  canvas.fillCircle(120, 120, 36, black);
  text("RGB565", 111, 1);
  text("65,536 colors", 125);
}

void lines(float time) {
  for (int i = 0; i < 120; ++i) {
    float a = i * 2 * pi / 120;
    float b = a + 1.6f + sinf(time * 0.4f);
    canvas.drawLine(120 + 116 * cosf(a), 120 + 116 * sinf(a),
                    120 + 116 * cosf(b), 120 + 116 * sinf(b),
                    hsv(i / 120.0f + time * 0.025f));
  }
  footer("LINES / MOIRE");
}

void shapes(float time) {
  int phase = static_cast<int>(time / 2.3f) % 4;
  for (int r = 112; r >= 8; r -= 9) {
    uint16_t color = hsv(r / 135.0f + time * 0.08f);
    if (phase == 0) {
      canvas.drawCircle(120, 120, r, color);
    } else if (phase == 1) {
      canvas.drawRoundRect(120 - r, 120 - r, 2 * r, 2 * r, r / 4, color);
    } else if (phase == 2) {
      canvas.fillTriangle(120, 120 - r, 120 - r, 120 + r / 2,
                          120 + r, 120 + r / 2, color);
    } else {
      canvas.fillRect(120 - r, 120 - r, 2 * r, 2 * r, color);
      canvas.drawRect(120 - r, 120 - r, 2 * r, 2 * r, white);
    }
  }
  footer("GEOMETRIC PRIMITIVES");
}

void typography(float time) {
  canvas.drawCircle(120, 120, 116, cyan);
  text("ESP32-S3", 35, 2, cyan);
  text("GC9A01", 67, 3);
  text("240 x 240", 104, 2, orange);
  text("Aa Bb Cc 0123456789", 139);
  text("! @ # $ % & * + -", 155, 1, 0x07e0);
  char number[20];
  snprintf(number, sizeof(number), "%05lu", static_cast<unsigned long>(time * 100));
  text(number, 176, 3, hsv(time * 0.1f));
}

void makeImage(bool planet) {
  // Procedural original artwork: full-resolution RGB565 raster images.
  for (int y = 0; y < 240; ++y) {
    for (int x = 0; x < 240; ++x) {
      uint16_t color;
      if (!planet) {
        color = rgb(28 + y / 3, 18 + y / 4, 85 + y / 3);
        int dx = x - 155, dy = y - 83;
        if (dx * dx + dy * dy < 30 * 30) color = rgb(255, 196 - y / 3, 88);
        float ridge = 126 + 24 * sinf(x * 0.025f) + 12 * sinf(x * 0.067f);
        if (y > ridge) color = rgb(49, 46, 94);
        ridge = 157 + 20 * sinf(x * 0.033f + 2);
        if (y > ridge) color = rgb(24, 34, 65);
        if (y > 181) {
          float glow = fmaxf(0, 1 - fabsf(x - 155.0f) / (12 + (y - 181) * 0.7f));
          color = rgb(15 + glow * 145, 40 + glow * 66, 69 + glow * 20);
          if ((y % 7) == 0) color = rgb(24 + glow * 200, 55 + glow * 90, 84);
        }
      } else {
        color = rgb(2, 3, 13);
        uint32_t noise = static_cast<uint32_t>(x * 374761393u) ^
                         static_cast<uint32_t>(y * 668265263u);
        noise = (noise ^ (noise >> 13)) * 1274126177u;
        if (noise % 157 == 0) color = rgb(130 + noise % 126, 160, 210);
        float nx = (x - 120) / 77.0f, ny = (y - 114) / 77.0f;
        float rr = nx * nx + ny * ny;
        if (rr <= 1) {
          float nz = sqrtf(1 - rr);
          float light = fmaxf(0.06f, -0.5f * nx - 0.4f * ny + 0.76f * nz);
          float bands = sinf(ny * 29 + 2 * sinf(nx * 5) + sinf(ny * 14 + nx * 3));
          color = rgb((174 + 45 * bands) * light,
                      (112 + 36 * bands) * light, (67 + 25 * bands) * light);
        }
        // A tilted elliptical ring, behind the upper half and in front below.
        float u = (x - 120) * 0.94f + (y - 114) * 0.342f;
        float v = -(x - 120) * 0.342f + (y - 114) * 0.94f;
        float ring = u * u / (111 * 111) + v * v / (34 * 34);
        if (ring > 0.62f && ring < 1 && (rr > 1 || v > 0)) {
          float shade = 0.65f + 0.3f * sinf(ring * 140);
          color = rgb(230 * shade, 195 * shade, 143 * shade);
        }
      }
      imageBuffer[y * 240 + x] = color;
    }
    yield();
  }
}

void image(bool planet) {
#ifdef HAS_CUSTOM_IMAGE
  if (!planet) {
    canvas.drawRGBBitmap((240 - custom_image::width) / 2,
                         (240 - custom_image::height) / 2,
                         custom_image::pixels, custom_image::width, custom_image::height);
    footer("CUSTOM RGB565 IMAGE");
    return;
  }
#endif
  if (imageScene != scene) {
    makeImage(planet);
    imageScene = scene;
  }
  canvas.drawRGBBitmap(0, 0, imageBuffer, 240, 240);
  footer(planet ? "RGB565 / GAS GIANT" : "RGB565 / SUNSET");
}

void clockFace(float time) {
  canvas.drawCircle(120, 120, 117, rgb(60, 85, 100));
  canvas.drawCircle(120, 120, 113, cyan);
  for (int i = 0; i < 60; ++i)
    polarLine(i * pi / 30, i % 5 == 0 ? 96 : 104, 109, i % 5 == 0 ? white : dim);
  text("12", 30, 2);
  text("6", 191, 2);
  canvas.setTextSize(2);
  canvas.setCursor(26, 112); canvas.print("9");
  canvas.setCursor(201, 112); canvas.print("3");
  text("DEMO CLOCK", 154, 1, cyan);
  float seconds = time + 10 * 3600 + 8 * 60;
  polarLine(seconds * 2 * pi / 43200, -10, 54, white);
  polarLine(seconds * 2 * pi / 43200 + 0.018f, 0, 54, white);
  polarLine(seconds * 2 * pi / 3600, -12, 83, cyan);
  polarLine(seconds * 2 * pi / 60, -18, 93, orange);
  canvas.fillCircle(120, 120, 5, orange);
}

void gauge(float time) {
  float value = (sinf(time * 0.8f) + 1) * 0.5f;
  for (int i = 0; i <= 100; ++i) {
    float angle = (-135 + i * 2.7f) * pi / 180;
    uint16_t color = i < 65 ? cyan : (i < 85 ? 0xffe0 : 0xf800);
    polarLine(angle, 100, 114, i <= value * 100 ? color : dim);
    if (i % 10 == 0) polarLine(angle, 89, 97, white);
  }
  float angle = (-135 + value * 270) * pi / 180;
  canvas.fillTriangle(120 + sinf(angle) * 83, 120 - cosf(angle) * 83,
                      120 + cosf(angle) * 5, 120 + sinf(angle) * 5,
                      120 - cosf(angle) * 5, 120 - sinf(angle) * 5, orange);
  canvas.fillCircle(120, 120, 8, white);
  char label[12];
  snprintf(label, sizeof(label), "%3d %%", static_cast<int>(value * 100));
  text(label, 157, 3);
  text("SIMULATED LOAD", 193, 1, cyan);
}

void radar(float time) {
  for (int r = 28; r < 118; r += 29) canvas.drawCircle(120, 120, r, 0x0220);
  canvas.drawFastHLine(3, 120, 234, 0x0220);
  canvas.drawFastVLine(120, 3, 234, 0x0220);
  float sweep = time * 1.1f;
  for (int i = 0; i < 40; ++i)
    polarLine(sweep - i * 0.015f, 0, 115, rgb(0, 155 - i * 3, 35));
  for (int i = 0; i < 8; ++i) {
    float angle = i * 2.39996f;
    int radius = 35 + (i * 29) % 73;
    float age = fmodf(sweep - angle + 100 * pi, 2 * pi);
    int strength = 35 + 220 * expf(-age);
    canvas.fillCircle(120 + radius * sinf(angle), 120 - radius * cosf(angle),
                      2, rgb(0, strength, strength / 3));
  }
  footer("RADAR / SIMULATED");
}

void plasma(float time) {
  uint16_t palette[256];
  for (int i = 0; i < 256; ++i) palette[i] = hsv(i / 256.0f + time * 0.07f);
  // 2x2 blocks trade spatial detail for interactive animation on CPU.
  for (int y = 0; y < 240; y += 2) {
    for (int x = 0; x < 240; x += 2) {
      float dx = x - 120, dy = y - 120;
      float v = sinf(x * 0.045f + time) + sinf(y * 0.05f - time * 1.3f) +
                sinf((x + y) * 0.035f + time * 0.7f) +
                sinf(sqrtf(dx * dx + dy * dy) * 0.07f - time * 1.7f);
      canvas.fillRect(x, y, 2, 2, palette[constrain(static_cast<int>((v + 4) * 31.8f), 0, 255)]);
    }
  }
  footer("ANIMATED PLASMA");
}

void cube(float time) {
  for (int r = 115; r >= 20; r -= 15) canvas.drawCircle(120, 120, r, dim);
  int px[8], py[8];
  for (int i = 0; i < 8; ++i) {
    float x = (i & 1) ? 1 : -1;
    float y = (i & 2) ? 1 : -1;
    float z = (i & 4) ? 1 : -1;
    float a = time * 0.65f, b = time * 0.43f;
    float xx = x * cosf(a) + z * sinf(a);
    float zz = -x * sinf(a) + z * cosf(a);
    float yy = y * cosf(b) - zz * sinf(b);
    zz = y * sinf(b) + zz * cosf(b);
    float scale = 145 / (zz + 3.8f);
    px[i] = 120 + xx * scale;
    py[i] = 115 + yy * scale;
  }
  for (int i = 0; i < 8; ++i) {
    for (int bit = 1; bit <= 4; bit <<= 1) {
      int j = i ^ bit;
      if (i < j) canvas.drawLine(px[i], py[i], px[j], py[j], hsv(i / 8.0f + time * 0.04f));
    }
    canvas.fillCircle(px[i], py[i], 3, white);
  }
  footer("3D / PERSPECTIVE");
}

void render(float time) {
  canvas.fillScreen(black);
  switch (scene) {
    case 0: colorCalibration(time); break;
    case 1: spectrum(time); break;
    case 2: lines(time); break;
    case 3: shapes(time); break;
    case 4: typography(time); break;
    case 5: image(false); break;
    case 6: image(true); break;
    case 7: clockFace(time); break;
    case 8: gauge(time); break;
    case 9: radar(time); break;
    case 10: plasma(time); break;
    case 11: cube(time); break;
  }
  if (paused) {
    canvas.fillRoundRect(91, 220, 58, 12, 4, black);
    text("PAUSED", 222, 1, orange);
  }
}

void setBrightness() {
  if (config::backlight < 0) return;
  uint8_t duty = config::backlightActiveHigh ? brightness : 255 - brightness;
  ledcWrite(0, duty);
}

void selectScene(int selected) {
  scene = (selected + sceneCount) % sceneCount;
  sceneStarted = millis();
  pausedAt = sceneStarted;
  dirty = true;
  Serial.printf("Scene %u/%u: %s\n", scene + 1, sceneCount, sceneNames[scene]);
}

void help() {
  Serial.println("\nGC9A01 showcase: n=next, p=previous, space=pause/resume");
  Serial.println("0..9=scene 1..10, a=plasma, b=cube, r=rotate, i=invert");
  Serial.println("+/-=backlight (requires BL control pin), h=help");
  Serial.println("Statistics report actual host-rendered frames, not panel refresh rate.");
}

void commands() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c >= '0' && c <= '9') selectScene(c - '0');
    else if (c == 'a') selectScene(10);
    else if (c == 'b') selectScene(11);
    else if (c == 'n') selectScene(scene + 1);
    else if (c == 'p') selectScene(scene - 1);
    else if (c == ' ') {
      if (paused) sceneStarted += millis() - pausedAt;
      else pausedAt = millis();
      paused = !paused;
      dirty = true;
    } else if (c == 'r') {
      rotation = (rotation + 1) % 4;
      display.setRotation(rotation);
      dirty = true;
    } else if (c == 'i') {
      inverted = !inverted;
      display.invertDisplay(inverted);
    } else if (c == '+' || c == '-') {
      brightness = constrain(static_cast<int>(brightness) + (c == '+' ? 16 : -16), 0, 255);
      setBrightness();
      if (config::backlight < 0) Serial.println("BL control disabled; set config::backlight first.");
      else Serial.printf("Backlight: %u/255\n", brightness);
    } else if (c == 'h' || c == '?') help();
  }
}
}  // namespace

void setup() {
  Serial.begin(115200);
  // Do not wait for a serial terminal: the showcase must run standalone.
  if (config::backlight >= 0) {
    pinMode(config::backlight, OUTPUT);
    digitalWrite(config::backlight, !config::backlightActiveHigh);
    ledcSetup(0, 5000, 8);
    ledcAttachPin(config::backlight, 0);
    ledcWrite(0, config::backlightActiveHigh ? 0 : 255);
  }
  SPI.begin(config::sclk, -1, config::mosi, config::cs);
  display.begin(config::spiFrequency);
  display.setRotation(rotation);
  display.invertDisplay(inverted);
  display.fillScreen(black);
  canvas.setTextWrap(false);
  imageBuffer = static_cast<uint16_t *>(malloc(240 * 240 * sizeof(uint16_t)));
  if (!canvas.getBuffer() || !imageBuffer) {
    Serial.println("ERROR: Not enough RAM for frame and image buffers.");
    display.setTextColor(white);
    display.setTextSize(2);
    display.setCursor(45, 100);
    display.println("RAM ERROR");
    setBrightness();
    while (true) delay(1000);
  }
  setBrightness();
  help();
  Serial.printf("Free heap: %u bytes; SPI: %lu Hz; framebuffer: 115200 bytes\n",
                ESP.getFreeHeap(), static_cast<unsigned long>(config::spiFrequency));
  selectScene(0);
  statsAt = millis();
}

void loop() {
  commands();
  uint32_t now = millis();
  if (!paused && now - sceneStarted >= config::sceneDurationMs) {
    selectScene(scene + 1);
    now = millis();
  }
  if ((paused && !dirty) || now - lastFrame < config::frameIntervalMs) {
    delay(1);
    return;
  }
  lastFrame = now;
  float time = static_cast<uint32_t>((paused ? pausedAt : now) - sceneStarted) / 1000.0f;
  uint32_t start = micros();
  render(time);
  uint32_t rendered = micros();
  display.drawRGBBitmap(0, 0, canvas.getBuffer(), 240, 240);
  uint32_t transferred = micros();
  renderUs += static_cast<uint32_t>(rendered - start);
  transferUs += static_cast<uint32_t>(transferred - rendered);
  ++frames;
  dirty = false;
  if (now - statsAt >= 3000) {
    Serial.printf("FPS %.1f | render %.2f ms | SPI %.2f ms | heap %u\n",
                  frames * 1000.0f / (now - statsAt),
                  renderUs / (frames * 1000.0), transferUs / (frames * 1000.0),
                  ESP.getFreeHeap());
    statsAt = now;
    frames = 0;
    renderUs = transferUs = 0;
  }
}
