#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "caligo/material.hpp"
#include "caligo/scene.hpp"

namespace caligo {

enum class PaintBlend : int {
  Mix = 0,
  Multiply = 1,
  Add = 2,
  Screen = 3,
  Overlay = 4,
  Subtract = 5,
  Darken = 6,
  Lighten = 7
};

inline constexpr int kMaxPaintBlend = 7;

enum class PaintTool : int {
  Brush = 0,
  Eraser = 1,
  Eyedropper = 2,
  Fill = 3,
  Filter = 4,
  Project = 5
};

enum class PaintDomain : int {
  Texture = 0,
  VertexCorner = 1,
  Vertex = 2
};

enum class BakeKind : int { Color = 0, Normal = 1, Occlusion = 2, Light = 3 };

inline constexpr int kPaintLayerSize = 512;

// Composes the visible layers of material into the raw RGBA image named
// prefix + "_paint". baseColor (or baseImage when valid) fills the area below
// the first layer. Returns the image index, or -1 when the material has no
// paint layers with a valid raw image.
int ComposePaintLayers(DocumentState& state, const Material& material, const std::string& prefix,
                       const Vec3& baseColor, int baseImage = -1, int* outWidth = nullptr,
                       int* outHeight = nullptr);

// Composes the layers over material.paintBaseColor and makes the result the
// effective base color map of a simple (non node) material.
bool ApplyPaintComposite(DocumentState& state, Material& material, const std::string& prefix);

}  // namespace caligo
