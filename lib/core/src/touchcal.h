// ================================================================================
// CORE - Touch calibration rules (pure, no Arduino)
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// File:         touchcal.h
// Purpose:      What a valid saved calibration looks like, and how the wizard turns four
//               raw readings into one. The XPT2046 stays in rotation 3 whatever the
//               picture does, so a valid calibration is always xmin<xmax and ymin<ymax.
//               A stored string that breaks this (issue #9) is ignored, not trusted.
// ================================================================================
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string>

namespace touchcal {

// Parse "xmin,xmax,ymin,ymax". True only for an ordered, in-range, wide-enough set.
inline bool parse(const std::string &s, int v[4]) {
  int a, b, c, d;
  if (sscanf(s.c_str(), "%d,%d,%d,%d", &a, &b, &c, &d) != 4) return false;
  const int all[4] = {a, b, c, d};
  for (int i = 0; i < 4; i++) if (all[i] < 0 || all[i] > 4095) return false;
  if (a >= b || c >= d || b - a < 1000 || d - c < 1000) return false;
  v[0] = a; v[1] = b; v[2] = c; v[3] = d; return true;
}

// raw[step] = {x, y} for the targets TL, TR, BL, BR, drawn `margin` px in from the corners of a
// w x h picture. Returns false if the readings are not a plausible set of four presses.
// On success out = xmin,xmax,ymin,ymax extrapolated to the panel edges.
inline bool fromRaw(const int raw[4][2], int w, int h, int margin, int out[4]) {
  const float l = (raw[0][0] + raw[2][0]) / 2.f, r = (raw[1][0] + raw[3][0]) / 2.f;
  const float u = (raw[0][1] + raw[1][1]) / 2.f, d = (raw[2][1] + raw[3][1]) / 2.f;
  if (l >= r || u >= d) return false;
  const float sx = r - l, sy = d - u;
  // Each pair of targets that should share an edge must agree to within 15% of the span.
  if (abs(raw[0][0] - raw[2][0]) > sx * .15f || abs(raw[1][0] - raw[3][0]) > sx * .15f) return false;
  if (abs(raw[0][1] - raw[1][1]) > sy * .15f || abs(raw[2][1] - raw[3][1]) > sy * .15f) return false;
  const float px = sx / (w - 2 * margin), py = sy / (h - 2 * margin);
  if (px < 4 || py < 5) return false;
  out[0] = (int)(l - margin * px); out[1] = (int)(r + margin * px); out[2] = (int)(u - margin * py); out[3] = (int)(d + margin * py);
  char b[48]; snprintf(b, sizeof b, "%d,%d,%d,%d", out[0], out[1], out[2], out[3]);
  int chk[4]; return parse(b, chk);                // the result must itself be storable
}

}  // namespace touchcal
