#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace caligo {

// Raw RGBA assets used by procedural textures, imported images, painting and
// bake. Layout: uint32 width, uint32 height (little endian), then RGBA rows
// starting at v = 0 (the same orientation OpenGL expects when uploaded raw).
inline constexpr const char* kRawImageMime = "image/x-caligo-rgba";

inline void RawImageAppendU32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(static_cast<uint8_t>(v & 0xFFu));
  out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
  out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
  out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

inline uint32_t RawImageReadU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

inline std::vector<uint8_t> EncodeRawImage(int width, int height, const uint8_t* rgba) {
  std::vector<uint8_t> out;
  if (!rgba || width <= 0 || height <= 0) return out;
  const size_t pixelBytes = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
  out.reserve(8 + pixelBytes);
  RawImageAppendU32(out, static_cast<uint32_t>(width));
  RawImageAppendU32(out, static_cast<uint32_t>(height));
  out.insert(out.end(), rgba, rgba + pixelBytes);
  return out;
}

inline std::vector<uint8_t> EncodeRawImage(int width, int height, const std::vector<uint8_t>& rgba) {
  if (rgba.size() != static_cast<size_t>(width) * static_cast<size_t>(height) * 4) return {};
  return EncodeRawImage(width, height, rgba.data());
}

inline bool DecodeRawImage(const std::string& mime, const std::vector<uint8_t>& bytes, int* width, int* height,
                           const uint8_t** pixels) {
  if (mime != kRawImageMime || bytes.size() < 8) return false;
  const uint32_t w = RawImageReadU32(bytes.data());
  const uint32_t h = RawImageReadU32(bytes.data() + 4);
  if (w == 0 || h == 0 || w > 16384 || h > 16384) return false;
  const size_t expected = static_cast<size_t>(w) * static_cast<size_t>(h) * 4 + 8;
  if (bytes.size() != expected) return false;
  if (width) *width = static_cast<int>(w);
  if (height) *height = static_cast<int>(h);
  if (pixels) *pixels = bytes.data() + 8;
  return true;
}


// Minimal PNG writer using stored deflate blocks. Keeps the core free of external
// image libraries while producing files every editor and glTF viewer accepts.
inline uint32_t PngCrc32(const uint8_t* data, size_t size, uint32_t crc = 0xFFFFFFFFu) {
  static uint32_t table[256];
  static bool ready = false;
  if (!ready) {
    for (uint32_t n = 0; n < 256; ++n) {
      uint32_t c = n;
      for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      table[n] = c;
    }
    ready = true;
  }
  for (size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
  return crc;
}

inline void PngAppendU32(std::vector<uint8_t>& out, uint32_t v) {
  out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
  out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
  out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
  out.push_back(static_cast<uint8_t>(v & 0xFFu));
}

inline void PngAppendChunk(std::vector<uint8_t>& out, const char type[4], const std::vector<uint8_t>& data) {
  PngAppendU32(out, static_cast<uint32_t>(data.size()));
  const size_t start = out.size();
  out.insert(out.end(), type, type + 4);
  out.insert(out.end(), data.begin(), data.end());
  const uint32_t crc = PngCrc32(out.data() + start, out.size() - start) ^ 0xFFFFFFFFu;
  PngAppendU32(out, crc);
}

inline std::vector<uint8_t> EncodePngRgba(const uint8_t* rgba, int width, int height) {
  std::vector<uint8_t> out;
  if (!rgba || width <= 0 || height <= 0) return out;
  static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  out.insert(out.end(), signature, signature + 8);
  {
    std::vector<uint8_t> ihdr;
    PngAppendU32(ihdr, static_cast<uint32_t>(width));
    PngAppendU32(ihdr, static_cast<uint32_t>(height));
    ihdr.push_back(8);  // bit depth
    ihdr.push_back(6);  // RGBA
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    PngAppendChunk(out, "IHDR", ihdr);
  }
  // Raw scanlines with filter byte 0.
  std::vector<uint8_t> raw;
  raw.reserve(static_cast<size_t>(height) * (static_cast<size_t>(width) * 4 + 1));
  for (int y = 0; y < height; ++y) {
    raw.push_back(0);
    const uint8_t* row = rgba + static_cast<size_t>(y) * static_cast<size_t>(width) * 4;
    raw.insert(raw.end(), row, row + static_cast<size_t>(width) * 4);
  }
  std::vector<uint8_t> zlib;
  zlib.push_back(0x78);
  zlib.push_back(0x01);
  size_t offset = 0;
  while (offset < raw.size()) {
    const size_t maxBlock = 65535;
    const size_t len = std::min(maxBlock, raw.size() - offset);
    const bool last = offset + len >= raw.size();
    zlib.push_back(last ? 0x01 : 0x00);
    zlib.push_back(static_cast<uint8_t>(len & 0xFF));
    zlib.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
    const uint16_t nlen = static_cast<uint16_t>(~len);
    zlib.push_back(static_cast<uint8_t>(nlen & 0xFF));
    zlib.push_back(static_cast<uint8_t>((nlen >> 8) & 0xFF));
    zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset),
                raw.begin() + static_cast<std::ptrdiff_t>(offset + len));
    offset += len;
  }
  uint32_t a = 1;
  uint32_t b = 0;
  for (uint8_t v : raw) {
    a = (a + v) % 65521u;
    b = (b + a) % 65521u;
  }
  const uint32_t adler = (b << 16) | a;
  PngAppendU32(zlib, adler);
  PngAppendChunk(out, "IDAT", zlib);
  PngAppendChunk(out, "IEND", {});
  return out;
}

inline bool WritePngFile(const std::string& path, const uint8_t* rgba, int width, int height) {
  const std::vector<uint8_t> png = EncodePngRgba(rgba, width, height);
  if (png.empty()) return false;
  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
  return static_cast<bool>(out);
}

}  // namespace caligo
