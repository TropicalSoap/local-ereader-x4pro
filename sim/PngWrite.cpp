#include <zlib.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
uint32_t pngCrc(const uint8_t* data, size_t len) {
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1u));
  }
  return ~crc;
}

void putU32(uint8_t* out, uint32_t value) {
  out[0] = static_cast<uint8_t>((value >> 24) & 0xFF);
  out[1] = static_cast<uint8_t>((value >> 16) & 0xFF);
  out[2] = static_cast<uint8_t>((value >> 8) & 0xFF);
  out[3] = static_cast<uint8_t>(value & 0xFF);
}

void writeChunk(FILE* fp, const char type[4], const uint8_t* data, uint32_t len) {
  uint8_t lenBytes[4];
  putU32(lenBytes, len);
  std::fwrite(lenBytes, 1, 4, fp);
  std::fwrite(type, 1, 4, fp);
  if (len) std::fwrite(data, 1, len, fp);
  std::vector<uint8_t> crcBuf(4 + len);
  std::memcpy(crcBuf.data(), type, 4);
  if (len) std::memcpy(crcBuf.data() + 4, data, len);
  uint8_t crcBytes[4];
  putU32(crcBytes, pngCrc(crcBuf.data(), crcBuf.size()));
  std::fwrite(crcBytes, 1, 4, fp);
}

bool writeUnpackedGrayPng(const char* path, const uint8_t* pixels, int width, int height) {
  if (!path || !pixels || width <= 0 || height <= 0) return false;
  std::vector<uint8_t> raw(static_cast<size_t>(height) * static_cast<size_t>(width + 1));
  for (int y = 0; y < height; ++y) {
    uint8_t* dst = raw.data() + static_cast<size_t>(y) * static_cast<size_t>(width + 1);
    dst[0] = 0;
    std::memcpy(dst + 1, pixels + static_cast<size_t>(y) * static_cast<size_t>(width), static_cast<size_t>(width));
  }
  uLongf bound = compressBound(static_cast<uLong>(raw.size()));
  std::vector<uint8_t> compressed(bound);
  if (compress2(compressed.data(), &bound, raw.data(), static_cast<uLong>(raw.size()), Z_DEFAULT_COMPRESSION) != Z_OK) {
    return false;
  }
  FILE* fp = std::fopen(path, "wb");
  if (!fp) return false;
  static const uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  std::fwrite(kSig, 1, 8, fp);
  uint8_t ihdr[13];
  putU32(ihdr, static_cast<uint32_t>(width));
  putU32(ihdr + 4, static_cast<uint32_t>(height));
  ihdr[8] = 8;
  ihdr[9] = 0;
  ihdr[10] = 0;
  ihdr[11] = 0;
  ihdr[12] = 0;
  writeChunk(fp, "IHDR", ihdr, sizeof(ihdr));
  writeChunk(fp, "IDAT", compressed.data(), static_cast<uint32_t>(bound));
  writeChunk(fp, "IEND", nullptr, 0);
  std::fclose(fp);
  return true;
}

bool inkAt(const uint8_t* framebuffer, int phyX, int phyY) {
  constexpr int kRowBytes = 800 / 8;
  const uint8_t byte = framebuffer[static_cast<size_t>(phyY) * kRowBytes + static_cast<size_t>(phyX / 8)];
  const uint8_t bit = static_cast<uint8_t>(7 - (phyX & 7));
  return (byte & (1u << bit)) == 0;
}

// orientation matches GfxRenderer::Orientation.
void logicalToPhysical(int orientation, int x, int y, int& phyX, int& phyY) {
  constexpr int kPanelW = 800;
  constexpr int kPanelH = 480;
  switch (orientation) {
    case 0:  // Portrait, 90 degrees clockwise into the panel
      phyX = y;
      phyY = kPanelH - 1 - x;
      break;
    case 1:  // LandscapeClockwise, 180 degrees
      phyX = kPanelW - 1 - x;
      phyY = kPanelH - 1 - y;
      break;
    case 2:  // PortraitInverted, 90 degrees counter-clockwise
      phyX = kPanelW - 1 - y;
      phyY = x;
      break;
    default:  // LandscapeCounterClockwise, native panel orientation
      phyX = x;
      phyY = y;
      break;
  }
}
}  // namespace

bool aureliusWriteGrayPng(const char* path, const uint8_t* framebuffer, int width, int height) {
  if (!path || !framebuffer || width <= 0 || height <= 0) return false;
  std::vector<uint8_t> pixels(static_cast<size_t>(width) * static_cast<size_t>(height));
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      pixels[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)] =
          inkAt(framebuffer, x, y) ? 0 : 255;
    }
  }
  return writeUnpackedGrayPng(path, pixels.data(), width, height);
}

bool aureliusWriteLogicalPng(const char* path, const uint8_t* framebuffer, int orientation) {
  if (!path || !framebuffer) return false;
  const bool landscape = orientation == 1 || orientation == 3;
  const int width = landscape ? 800 : 480;
  const int height = landscape ? 480 : 800;
  std::vector<uint8_t> pixels(static_cast<size_t>(width) * static_cast<size_t>(height));
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      int phyX = 0;
      int phyY = 0;
      logicalToPhysical(orientation, x, y, phyX, phyY);
      pixels[static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)] =
          inkAt(framebuffer, phyX, phyY) ? 0 : 255;
    }
  }
  return writeUnpackedGrayPng(path, pixels.data(), width, height);
}
