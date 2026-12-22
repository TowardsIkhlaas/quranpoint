#include <GfxRenderer.h>

#include "HomeArt.h"

namespace homeart {
namespace {
bool shaded(const int x, const int y) { return ((x + 2 * (y & 1)) & 3) == 0; }

void plot(const GfxRenderer& renderer, const uint8_t level, const int x, const int y) {
  if (level == 1) {
    renderer.drawPixel(x, y, shaded(x, y));
  } else if (level != 0) {
    renderer.drawPixel(x, y, level == 2);
  }
}
}  // namespace

void draw(const GfxRenderer& renderer, const Image& art, const int x, const int y, const uint8_t transform) {
  const uint8_t* run = runs(art);
  for (int row = 0; row < art.height; row++) {
    int col = 0;
    while (col < art.width) {
      const uint8_t level = *run >> 6;
      const int length = (*run & 63) + 1;
      run++;
      if (level != 0) {
        for (int i = 0; i < length; i++) {
          int u = col + i;
          int v = row;
          if (transform & FLIP_X) u = art.width - 1 - u;
          if (transform & FLIP_Y) v = art.height - 1 - v;
          if (transform & TRANSPOSE) {
            plot(renderer, level, x + v, y + u);
          } else {
            plot(renderer, level, x + u, y + v);
          }
        }
      }
      col += length;
    }
  }
}

void lattice(const GfxRenderer& renderer, const int x, const int y, const int w, const int h) {
  uint8_t cells[TILE_SIZE * TILE_SIZE];
  const Image& tile = image(TILE);
  const uint8_t* run = runs(tile);
  for (int filled = 0; filled < TILE_SIZE * TILE_SIZE; run++) {
    for (int i = (*run & 63) + 1; i > 0; i--) cells[filled++] = *run >> 6;
  }
  const int shiftX = TILE_SIZE * 64 + TILE_SIZE / 2 - w / 2;
  const int shiftY = TILE_SIZE * 64 + TILE_SIZE / 2 - h / 2;
  for (int row = 0; row < h; row++) {
    const uint8_t* line = cells + ((row + shiftY) % TILE_SIZE) * TILE_SIZE;
    for (int col = 0; col < w; col++) plot(renderer, line[(col + shiftX) % TILE_SIZE], x + col, y + row);
  }
}

void border(const GfxRenderer& renderer, const int x, const int y, const int w, const int h) {
  const Image& edge = image(BAND);
  const Image& corner = image(BAND_CORNER);
  const int right = x + w - BAND_SIZE;
  const int bottom = y + h - BAND_SIZE;
  for (int col = x + BAND_SIZE; col < right; col += BAND_SIZE) {
    draw(renderer, edge, col, y);
    draw(renderer, edge, col, bottom, FLIP_Y);
  }
  for (int row = y + BAND_SIZE; row < bottom; row += BAND_SIZE) {
    draw(renderer, edge, x, row, TRANSPOSE);
    draw(renderer, edge, right, row, TRANSPOSE | FLIP_Y);
  }
  draw(renderer, corner, x, y);
  draw(renderer, corner, right, y, FLIP_X);
  draw(renderer, corner, x, bottom, FLIP_Y);
  draw(renderer, corner, right, bottom, FLIP_X | FLIP_Y);
}

Rect cover(const GfxRenderer& renderer) {
  const int width = renderer.getScreenWidth();
  const int height = renderer.getScreenHeight();
  const bool wide = width > height;
  const int w = wide ? 640 : 480;
  const int h = wide ? 480 : 640;
  const int x = (width - w) / 2;
  const int y = (height - h) / 2;
  const Rect inner{x + BAND_SIZE, y + BAND_SIZE, w - 2 * BAND_SIZE, h - 2 * BAND_SIZE};
  lattice(renderer, inner.x, inner.y, inner.w, inner.h);
  border(renderer, x, y, w, h);
  const Image& rosette = image(ROSETTE);
  const int farX = inner.x + inner.w - rosette.width;
  const int farY = inner.y + inner.h - rosette.height;
  draw(renderer, rosette, inner.x, inner.y);
  draw(renderer, rosette, farX, inner.y, FLIP_X);
  draw(renderer, rosette, inner.x, farY, FLIP_Y);
  draw(renderer, rosette, farX, farY, FLIP_X | FLIP_Y);
  return inner;
}

void medallion(const GfxRenderer& renderer, const int cx, const int cy) {
  draw(renderer, image(MEDALLION), cx - MEDALLION_RADIUS, cy - MEDALLION_RADIUS);
}

}  // namespace homeart
