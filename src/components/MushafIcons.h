#pragma once

#include <GfxRenderer.h>

#include <algorithm>
#include <cstdint>

namespace mushaficons {
inline int buttonCenter(const GfxRenderer& renderer, const int index) {
  constexpr int narrow[4] = {98, 186, 294, 382};
  constexpr int wide[4] = {105, 197, 331, 423};
  return std::min(renderer.getScreenWidth(), renderer.getScreenHeight()) >= 528 ? wide[index] : narrow[index];
}
inline uint8_t hintOrientation = 0;
enum Icon : uint8_t {
  IconNone,
  IconHome,
  IconBack,
  IconMenu,
  IconCheck,
  IconUp,
  IconDown,
  IconLeft,
  IconRight,
  IconSwap,
  IconFolder
};

inline void drawRihl(const GfxRenderer& renderer, const int cx, const int cy) {
  constexpr int bookHalf = 66;
  constexpr int standHalf = 46;
  constexpr int band = 54;
  constexpr int stroke = 8;
  const int top = cy - 22;
  const auto slab = [&](const int side, const int half, const int rise, const int inner, const int outer,
                        const int edge, const bool state) {
    const int x0 = cx + side * inner;
    const int x1 = cx + side * (half - outer);
    const int y0 = top + rise * inner / 2;
    const int y1 = top + rise * (half - outer) / 2;
    const int xs[4] = {x0, x1, x1, x0};
    const int ys[4] = {y0 + edge, y1 + edge, y1 + band - edge, y0 + band - edge};
    renderer.fillPolygon(xs, ys, 4, state);
  };
  slab(-1, standHalf, 1, 0, 0, 0, true);
  slab(-1, bookHalf, -1, 0, 0, 0, true);
  slab(-1, bookHalf, -1, stroke / 2, stroke, stroke + 1, false);
  slab(1, standHalf, 1, 0, 0, 0, true);
  slab(1, standHalf, 1, 0, stroke, stroke + 1, false);
  slab(1, bookHalf, -1, 0, 0, 0, true);
}

inline void drawIcon(const GfxRenderer& renderer, const uint8_t icon, const int cx, const int cy) {
  switch (icon) {
    case IconHome: {
      const int xs[3] = {cx - 10, cx, cx + 10};
      const int ys[3] = {cy - 1, cy - 10, cy - 1};
      renderer.fillPolygon(xs, ys, 3, true);
      renderer.fillRect(cx - 7, cy - 1, 15, 9, true);
      renderer.fillRect(cx - 2, cy + 2, 5, 6, false);
      break;
    }
    case IconBack:
      renderer.drawLine(cx - 7, cy - 7, cx + 7, cy + 7, 3, true);
      renderer.drawLine(cx - 7, cy + 7, cx + 7, cy - 7, 3, true);
      break;
    case IconMenu:
      for (int i = -1; i <= 1; i++) renderer.fillRect(cx - 8, cy + i * 6 - 1, 17, 3, true);
      break;
    case IconCheck:
      renderer.drawLine(cx - 8, cy, cx - 3, cy + 6, 3, true);
      renderer.drawLine(cx - 3, cy + 6, cx + 8, cy - 6, 3, true);
      break;
    case IconUp: {
      const int xs[3] = {cx - 8, cx, cx + 8};
      const int ys[3] = {cy + 5, cy - 6, cy + 5};
      renderer.fillPolygon(xs, ys, 3, true);
      break;
    }
    case IconDown: {
      const int xs[3] = {cx - 8, cx, cx + 8};
      const int ys[3] = {cy - 5, cy + 6, cy - 5};
      renderer.fillPolygon(xs, ys, 3, true);
      break;
    }
    case IconLeft: {
      const int xs[3] = {cx + 5, cx - 6, cx + 5};
      const int ys[3] = {cy - 8, cy, cy + 8};
      renderer.fillPolygon(xs, ys, 3, true);
      break;
    }
    case IconRight: {
      const int xs[3] = {cx - 5, cx + 6, cx - 5};
      const int ys[3] = {cy - 8, cy, cy + 8};
      renderer.fillPolygon(xs, ys, 3, true);
      break;
    }
    case IconSwap: {
      renderer.drawLine(cx - 8, cy - 4, cx + 4, cy - 4, 2, true);
      const int ax[3] = {cx + 3, cx + 9, cx + 3};
      const int ay[3] = {cy - 9, cy - 4, cy + 1};
      renderer.fillPolygon(ax, ay, 3, true);
      renderer.drawLine(cx - 4, cy + 5, cx + 8, cy + 5, 2, true);
      const int bx[3] = {cx - 3, cx - 9, cx - 3};
      const int by[3] = {cy, cy + 5, cy + 10};
      renderer.fillPolygon(bx, by, 3, true);
      break;
    }
    case IconFolder: {
      const int xs[7] = {cx - 10, cx - 10, cx - 3, cx, cx + 10, cx + 10, cx - 10};
      const int ys[7] = {cy + 8, cy - 8, cy - 8, cy - 4, cy - 4, cy + 8, cy + 8};
      for (int i = 0; i < 6; i++) renderer.drawLine(xs[i], ys[i], xs[i + 1], ys[i + 1], 2, true);
      break;
    }
    default:
      break;
  }
}

inline void drawBattery(const GfxRenderer& renderer, const int right, const int cy, const int percent) {
  constexpr int width = 20;
  constexpr int height = 10;
  const int x = right - width - 2;
  const int y = cy - height / 2;
  renderer.drawRect(x, y, width, height, true);
  renderer.fillRect(x + width, y + 3, 2, height - 6, true);
  const int fill = (width - 4) * (percent < 0 ? 0 : percent > 100 ? 100 : percent) / 100;
  if (fill > 0) renderer.fillRect(x + 2, y + 2, fill, height - 4, true);
}
}  // namespace mushaficons
