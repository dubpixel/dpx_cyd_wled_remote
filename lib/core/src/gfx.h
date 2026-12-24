// ================================================================================
// CORE - Strip renderer
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// ================================================================================
//
// File:         gfx.h
// Purpose:      Tiny anti-aliased software renderer. Draws into an RGB565 window
//               that covers only part of the screen; the caller redraws the scene
//               once per horizontal strip. That buys flicker-free alpha blending
//               without the 150 KB framebuffer a CYD doesn't have.
// Dependencies: none. The SAME code runs on the ESP32 and in the desktop simulator,
//               so a simulator screenshot is what the panel is sent, pixel for pixel.
//
// Colours are 0xRRGGBB everywhere; only the buffer is 565 (native byte order).
// ================================================================================
#pragma once
#include <stdint.h>
#include <stddef.h>

typedef uint32_t Rgb;

struct Glyph { uint16_t ch; uint16_t off; uint8_t w, h; int8_t x; uint8_t y; uint8_t adv; };
struct Font  { const uint8_t *bits; const Glyph *glyphs; uint8_t count, ascent, height; };
extern const Font FONT_S, FONT_M, FONT_L, FONT_XL;

enum Align { LEFT, CENTER, RIGHT };

struct Rect {
  int x, y, w, h;
  Rect() : x(0), y(0), w(0), h(0) {}
  Rect(int X, int Y, int W, int H) : x(X), y(Y), w(W), h(H) {}
  bool has(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
  bool empty() const { return w <= 0 || h <= 0; }
  bool hits(const Rect &o) const { return x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h; }
  Rect unite(const Rect &o) const;
  Rect clip(const Rect &o) const;
};

inline Rgb rgb(int r, int g, int b) { return (Rgb)r << 16 | g << 8 | b; }
Rgb  mix(Rgb a, Rgb b, int t256);                  // t256 = 0 -> a, 256 -> b
Rgb  hsv(float h, float s, float v);               // h 0..1 (wraps), s,v 0..1
void toHsv(Rgb c, float &h, float &s, float &v);
inline uint16_t to565(Rgb c) { return (c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x1F); }

int         textWidth(const Font &f, const char *s);

class Gfx {
 public:
  uint16_t *buf; Rect win;                         // window this buffer covers, screen coords
  Gfx(uint16_t *b, const Rect &w) : buf(b), win(w), clip_(w) {}
  void setClip(const Rect &r) { clip_ = r.clip(win); }
  void noClip() { clip_ = win; }
  bool visible(const Rect &r) const { return r.hits(clip_); }

  void clear(Rgb c);
  void rect(int x, int y, int w, int h, Rgb c, int a = 255);
  void round(int x, int y, int w, int h, int r, Rgb c, int a = 255);
  // Left-to-right gradient through n evenly spaced stops, rounded, dithered.
  void gradient(int x, int y, int w, int h, int r, const Rgb *stops, int n, int a = 255);
  void circle(float cx, float cy, float r, Rgb c, int a = 255);
  void ring(float cx, float cy, float r, float thick, Rgb c, int a = 255);
  // Ring with a gap at the top, gap half-width in px at the outer edge (power icon).
  void ringGap(float cx, float cy, float r, float thick, float gap, Rgb c);
  void line(float x0, float y0, float x1, float y1, float thick, Rgb c, int a = 255);
  void wheel(int cx, int cy, int r);               // hue = angle, saturation = radius
  // Returns the pen x after the text. maxW > 0 truncates with "..".
  int  text(const Font &f, int x, int y, const char *s, Rgb c, Align al = LEFT, int maxW = 0, int a = 255);

  inline void px(int x, int y, Rgb c, int a) {     // unclipped blend; callers clip
    uint16_t &d = buf[(y - win.y) * win.w + (x - win.x)];
    if (a >= 255) { d = to565(c); return; }
    int dr = d >> 11, dg = d >> 5 & 63, db = d & 31;
    dr += (((int)(c >> 19 & 31) - dr) * a + 128) >> 8;
    dg += (((int)(c >> 10 & 63) - dg) * a + 128) >> 8;
    db += (((int)(c >> 3 & 31) - db) * a + 128) >> 8;
    d = dr << 11 | dg << 5 | db;
  }
  // 565 has 32 levels of red; without dithering every soft gradient bands.
  inline void pxDither(int x, int y, int r, int g, int b) {
    static const uint8_t M[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    int m = M[(y & 3) << 2 | (x & 3)];
    r += m >> 1; g += m >> 2; b += m >> 1;
    if (r > 255) r = 255; if (g > 255) g = 255; if (b > 255) b = 255;
    buf[(y - win.y) * win.w + (x - win.x)] = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3;
  }
  Rect clipped(int x, int y, int w, int h) const { return Rect(x, y, w, h).clip(clip_); }

 private:
  Rect clip_;
};
