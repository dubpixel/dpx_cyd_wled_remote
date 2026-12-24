// File: gfx.cpp -- see gfx.h. PROJECT: dpx_cyd_wled_remote
#include "gfx.h"
#include "fonts_data.h"
#include <math.h>
#include <string.h>

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }

Rect Rect::unite(const Rect &o) const {
  if (empty()) return o;
  if (o.empty()) return *this;
  int X = imin(x, o.x), Y = imin(y, o.y);
  return Rect(X, Y, imax(x + w, o.x + o.w) - X, imax(y + h, o.y + o.h) - Y);
}
Rect Rect::clip(const Rect &o) const {
  int X = imax(x, o.x), Y = imax(y, o.y);
  return Rect(X, Y, imax(0, imin(x + w, o.x + o.w) - X), imax(0, imin(y + h, o.y + o.h) - Y));
}

Rgb mix(Rgb a, Rgb b, int t) {
  int ar = a >> 16 & 255, ag = a >> 8 & 255, ab = a & 255;
  int br = b >> 16 & 255, bg = b >> 8 & 255, bb = b & 255;
  return rgb(ar + (((br - ar) * t) >> 8), ag + (((bg - ag) * t) >> 8), ab + (((bb - ab) * t) >> 8));
}

Rgb hsv(float h, float s, float v) {
  h = (h - floorf(h)) * 6.0f;
  int i = (int)h; float f = h - i;
  float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f)), r, g, b;
  switch (i % 6) {
    case 0: r = v; g = t; b = p; break;  case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;  case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;  default: r = v; g = p; b = q;
  }
  return rgb((int)(r * 255 + .5f), (int)(g * 255 + .5f), (int)(b * 255 + .5f));
}

void toHsv(Rgb c, float &h, float &s, float &v) {
  float r = (c >> 16 & 255) / 255.f, g = (c >> 8 & 255) / 255.f, b = (c & 255) / 255.f;
  float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn;
  v = mx; s = mx > 0 ? d / mx : 0;
  if (d <= 0) { h = 0; return; }
  if (mx == r) h = (g - b) / d; else if (mx == g) h = 2 + (b - r) / d; else h = 4 + (r - g) / d;
  h /= 6; if (h < 0) h += 1;
}

// ─── Text ───────────────────────────────────────────────────────────────────────
// Next drawable character of a UTF-8 string. The fonts are ASCII; Latin-1 accents
// fold to their base letter and anything else (emoji in preset names) is skipped.
static int nextChar(const char *&s) {
  static const char FOLD[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
  while (*s) {
    uint8_t c = *s++;
    if (c < 0x80) return c < 32 ? ' ' : c;
    int cp = c >= 0xF0 ? c & 7 : c >= 0xE0 ? c & 15 : c & 31;
    while ((*s & 0xC0) == 0x80) cp = cp << 6 | (*s++ & 0x3F);
    if (cp >= 0xC0 && cp <= 0xFF) return FOLD[cp - 0xC0];
  }
  return 0;
}
static const Glyph *glyph(const Font &f, int c) {
  if (f.count == 95) return c >= 32 && c < 127 ? &f.glyphs[c - 32] : &f.glyphs['?' - 32];
  for (int i = 0; i < f.count; i++) if (f.glyphs[i].ch == c) return &f.glyphs[i];
  return &f.glyphs[0];
}
int textWidth(const Font &f, const char *s) {
  int w = 0; while (int c = nextChar(s)) w += glyph(f, c)->adv;
  return w;
}
int Gfx::text(const Font &f, int x, int y, const char *s, Rgb c, Align al, int maxW, int a) {
  int full = textWidth(f, s), limit = 1 << 20;
  const int dots = 2 * glyph(f, '.')->adv;
  bool cut = maxW > 0 && full > maxW;
  if (cut) { limit = maxW - dots; full = maxW; }
  if (al == CENTER) x -= full / 2; else if (al == RIGHT) x -= full;
  const int x0 = x, end = x + full;
  if (y >= clip_.y + clip_.h || y + f.height <= clip_.y) return end;   // cheap strip reject
  int tail = cut ? 2 : 0;
  for (;;) {
    int ch = nextChar(s);
    const Glyph *g = ch ? glyph(f, ch) : 0;
    if (cut && (!g || x - x0 + g->adv > limit)) { if (!tail--) break; g = glyph(f, '.'); limit = 1 << 20; s = ""; }
    if (!g) break;
    Rect r = clipped(x + g->x, y + g->y, g->w, g->h);
    const int stride = (g->w + 1) / 2;
    for (int py = r.y; py < r.y + r.h; py++) {
      const uint8_t *row = f.bits + g->off + (py - y - g->y) * stride;
      for (int pxl = r.x; pxl < r.x + r.w; pxl++) {
        int gx = pxl - x - g->x, v = gx & 1 ? row[gx >> 1] & 15 : row[gx >> 1] >> 4;
        if (v) px(pxl, py, c, v * a / 15);
      }
    }
    x += g->adv;
  }
  return end;
}

// ─── Shapes ─────────────────────────────────────────────────────────────────────
void Gfx::clear(Rgb c) { rect(win.x, win.y, win.w, win.h, c); }

void Gfx::rect(int x, int y, int w, int h, Rgb c, int a) {
  Rect r = clipped(x, y, w, h);
  if (a >= 255) {
    uint16_t v = to565(c);
    for (int j = r.y; j < r.y + r.h; j++) {
      uint16_t *d = buf + (j - win.y) * win.w + (r.x - win.x);
      for (int i = 0; i < r.w; i++) d[i] = v;
    }
  } else for (int j = r.y; j < r.y + r.h; j++) for (int i = r.x; i < r.x + r.w; i++) px(i, j, c, a);
}

// Coverage of pixel (px,py) by a rounded rect, 0..255. Only corners cost a sqrt.
static inline int cover(int px, int py, int x, int y, int w, int h, int r) {
  int cx = px < x + r ? x + r : px >= x + w - r ? x + w - r : -9999;
  int cy = py < y + r ? y + r : py >= y + h - r ? y + h - r : -9999;
  if (cx == -9999 || cy == -9999) return 255;
  float dx = px + .5f - cx, dy = py + .5f - cy, d2 = dx * dx + dy * dy;
  if (d2 <= (r - .5f) * (r - .5f)) return 255;
  if (d2 >= (r + .5f) * (r + .5f)) return 0;
  return (int)((r + .5f - sqrtf(d2)) * 255);
}

void Gfx::round(int x, int y, int w, int h, int r, Rgb c, int a) {
  r = imin(r, imin(w, h) / 2);
  if (w <= 0 || h <= 0) return;
  Rect k = clipped(x, y, w, h);
  for (int j = k.y; j < k.y + k.h; j++) {
    if (j >= y + r && j < y + h - r) { rect(k.x, j, k.w, 1, c, a); continue; }
    for (int i = k.x; i < k.x + k.w; i++) { int v = cover(i, j, x, y, w, h, r); if (v) px(i, j, c, v * a / 255); }
  }
}

void Gfx::gradient(int x, int y, int w, int h, int r, const Rgb *st, int n, int a) {
  r = imin(r, imin(w, h) / 2);
  if (w <= 0 || h <= 0 || n < 1) return;
  Rect k = clipped(x, y, w, h);
  for (int i = k.x; i < k.x + k.w; i++) {
    int p = n > 1 ? (i - x) * (n - 1) * 256 / imax(1, w - 1) : 0, s = imin(p >> 8, n - 1);
    Rgb c = s >= n - 1 ? st[n - 1] : mix(st[s], st[s + 1], p & 255);
    for (int j = k.y; j < k.y + k.h; j++) {
      int v = cover(i, j, x, y, w, h, r) * a / 255;
      if (v >= 250) pxDither(i, j, c >> 16 & 255, c >> 8 & 255, c & 255); else if (v) px(i, j, c, v);
    }
  }
}

void Gfx::circle(float cx, float cy, float r, Rgb c, int a) {
  Rect k = clipped((int)(cx - r - 1), (int)(cy - r - 1), (int)(2 * r + 3), (int)(2 * r + 3));
  for (int j = k.y; j < k.y + k.h; j++) for (int i = k.x; i < k.x + k.w; i++) {
    float dx = i + .5f - cx, dy = j + .5f - cy, d2 = dx * dx + dy * dy;
    if (d2 >= (r + .5f) * (r + .5f)) continue;
    int v = r > .5f && d2 <= (r - .5f) * (r - .5f) ? 255 : (int)((r + .5f - sqrtf(d2)) * 255);
    px(i, j, c, imin(v, 255) * a / 255);
  }
}

void Gfx::ring(float cx, float cy, float r, float t, Rgb c, int a) {
  Rect k = clipped((int)(cx - r - 1), (int)(cy - r - 1), (int)(2 * r + 3), (int)(2 * r + 3));
  for (int j = k.y; j < k.y + k.h; j++) for (int i = k.x; i < k.x + k.w; i++) {
    float dx = i + .5f - cx, dy = j + .5f - cy, d2 = dx * dx + dy * dy, in = r - t;
    if (d2 >= (r + .5f) * (r + .5f) || (in > .5f && d2 <= (in - .5f) * (in - .5f))) continue;
    float d = sqrtf(d2), v = fminf(r + .5f - d, d - in + .5f);
    if (v > 0) px(i, j, c, (int)(fminf(v, 1) * a));
  }
}

void Gfx::ringGap(float cx, float cy, float r, float t, float gap, Rgb c) {
  Rect k = clipped((int)(cx - r - 1), (int)(cy - r - 1), (int)(2 * r + 3), (int)(2 * r + 3));
  for (int j = k.y; j < k.y + k.h; j++) for (int i = k.x; i < k.x + k.w; i++) {
    float dx = i + .5f - cx, dy = j + .5f - cy, d = sqrtf(dx * dx + dy * dy);
    float v = fminf(fminf(r + .5f - d, d - (r - t) + .5f), 1);
    if (dy < 0) v = fminf(v, fabsf(dx) + dy * gap / r * .55f - gap * .45f + .5f);
    if (v > 0) px(i, j, c, (int)(v * 255));
  }
}

void Gfx::line(float x0, float y0, float x1, float y1, float t, Rgb c, int a) {
  float h = t / 2, mnx = fminf(x0, x1) - h - 1, mny = fminf(y0, y1) - h - 1;
  Rect k = clipped((int)mnx, (int)mny, (int)(fabsf(x1 - x0) + t + 4), (int)(fabsf(y1 - y0) + t + 4));
  float vx = x1 - x0, vy = y1 - y0, L = vx * vx + vy * vy;
  for (int j = k.y; j < k.y + k.h; j++) for (int i = k.x; i < k.x + k.w; i++) {
    float wx = i + .5f - x0, wy = j + .5f - y0, u = L > 0 ? (wx * vx + wy * vy) / L : 0;
    u = u < 0 ? 0 : u > 1 ? 1 : u;
    float dx = wx - u * vx, dy = wy - u * vy, d2 = dx * dx + dy * dy;
    if (d2 >= (h + .5f) * (h + .5f)) continue;
    float v = h + .5f - sqrtf(d2);
    px(i, j, c, (int)(fminf(v, 1) * a));
  }
}

// atan2 good to ~0.005 turn: invisible on a colour wheel, ~10x cheaper than libm.
static inline float turn(float y, float x) {
  float ax = fabsf(x), ay = fabsf(y), m = fmaxf(ax, ay);
  if (m < 1e-6f) return 0;
  float q = fminf(ax, ay) / m, s = q * q;
  float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * q + q;
  if (ay > ax) r = 1.57079637f - r;
  if (x < 0) r = 3.14159274f - r;
  if (y < 0) r = -r;
  return r * 0.159154943f;
}

void Gfx::wheel(int cx, int cy, int r) {
  Rect k = clipped(cx - r - 1, cy - r - 1, 2 * r + 3, 2 * r + 3);
  for (int j = k.y; j < k.y + k.h; j++) for (int i = k.x; i < k.x + k.w; i++) {
    float dx = i + .5f - cx, dy = j + .5f - cy, d2 = dx * dx + dy * dy;
    if (d2 >= (r + .5f) * (r + .5f)) continue;
    float d = sqrtf(d2);
    Rgb c = hsv(turn(dy, dx), fminf(d / r, 1), 1);
    float v = r + .5f - d;
    if (v >= 1) pxDither(i, j, c >> 16 & 255, c >> 8 & 255, c & 255); else px(i, j, c, (int)(v * 255));
  }
}
