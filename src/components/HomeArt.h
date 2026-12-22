#pragma once

#include <cstdint>

class GfxRenderer;

namespace homeart {

constexpr int CARTOUCHE = 0;
constexpr int TILE = 115;
constexpr int BAND = 116;
constexpr int BAND_CORNER = 117;
constexpr int MEDALLION = 118;
constexpr int ROSETTE = 119;

constexpr int BAND_SIZE = 20;
constexpr int TILE_SIZE = 40;
constexpr int MEDALLION_RADIUS = 190;
constexpr int MEDALLION_INNER = 138;

constexpr uint8_t FLIP_X = 1;
constexpr uint8_t FLIP_Y = 2;
constexpr uint8_t TRANSPOSE = 4;

struct Image {
  uint32_t offset;
  uint16_t width;
  uint16_t height;
};

struct Rect {
  int x;
  int y;
  int w;
  int h;
};

const Image& image(int index);
const uint8_t* runs(const Image& image);

void draw(const GfxRenderer& renderer, const Image& image, int x, int y, uint8_t transform = 0);
void lattice(const GfxRenderer& renderer, int x, int y, int w, int h);
void border(const GfxRenderer& renderer, int x, int y, int w, int h);
Rect cover(const GfxRenderer& renderer);
void medallion(const GfxRenderer& renderer, int cx, int cy);

}  // namespace homeart
